#include "datapump/tunnel/sonate_signal.hpp"

#include "datapump/tunnel/symbols.hpp"
#include "search_tasks.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <complex>
#include <deque>
#include <iomanip>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace datapump::tunnel::sonate {
namespace {
using Complex = std::complex<float>;
using Table = std::array<Complex, choices>;
using Row = std::array<Complex, width>;
constexpr double tau = 2 * std::numbers::pi;
constexpr unsigned body = field_size - 10;
constexpr std::size_t maximum_window = extent + 2 * sample_rate;

void hadamard(Table& x) {
    for(unsigned w = 1; w < choices; w *= 2)
        for(unsigned k = 0; k < choices; k += 2 * w)
            for(unsigned j = 0; j < w; ++j) {
                auto a = x[k + j], b = x[k + j + w];
                x[k + j] = a + b;
                x[k + j + w] = a - b;
            }
}

template<std::size_t N>
double median(std::array<double, N>& values, std::size_t size) {
    std::sort(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(size));
    return values[size / 2];
}
} // namespace

Bytes field(unsigned slot, unsigned value) {
    if(slot >= slots || value >= choices)
        throw std::out_of_range("scheduled SONATE symbol");
    const auto alphabet = binary_alphabet();
    Bytes out{'{', '{', 'D'};
    unsigned last = 0;
    auto put = [&](unsigned sign) {
        out.push_back(alphabet[sign ^ last]);
        last = sign;
    };
    for(unsigned i = 0; i < 7; ++i) put(((slot ^ 0x55u) >> i) & 1u);
    std::uint32_t state = 10511;
    unsigned mask = 1;
    while(out.size() < field_size) {
        state = 1664525u * state + 1013904223u;
        put((std::popcount(mask & value) ^ int(state >> 31)) & 1);
        mask = (mask << 1) ^ ((mask & 128) ? 0x11d : 0);
    }
    return out;
}

unsigned Ranked::best() const {
    return unsigned(std::max_element(hits.begin(), hits.end(),
        [](const auto& a, const auto& b) { return a.vote < b.vote; }) - hits.begin());
}

float Ranked::ratio() const {
    const unsigned v = best();
    float other = 0;
    for(unsigned i = 0; i < choices; ++i)
        if(i != v) other = std::max(other, hits[i].vote);
    return hits[v].vote / std::max(1.e-15f, other);
}

struct Bank::Impl {
    struct Basis {
        Row sum, diff;
        std::array<Complex, training> pilot{};
        std::array<Complex, body> rotation{};
    };
    struct Index { unsigned prev, next; float a, b; };
    struct Pair { Complex sum, diff; };
    std::array<Basis, 2> basis{};
    std::array<Index, body> indices{};
    // Retain work buffers across the frequency hypotheses for this field.
    mutable std::vector<Complex> audio;
    mutable std::vector<double> power;
    mutable std::vector<Pair> letters;

    explicit Impl(unsigned slot) {
        const auto alphabet = binary_alphabet();
        const auto zero = field(slot, 0);
        unsigned prev = 0, mask = 1;
        float sign = 1;
        auto advance = [](const auto& a) {
            return a.back() * a.back() * std::conj(a[a.size() - 2]);
        };
        for(unsigned j = 0; j < body; ++j) {
            const float after = zero[j + 10] == alphabet[1] ? -sign : sign;
            indices[j] = {prev, mask, sign, after};
            prev = mask;
            sign = after;
            mask = (mask << 1) ^ ((mask & 128) ? 0x11d : 0);
        }
        for(unsigned state = 0; state < 2; ++state) {
            auto& b = basis[state];
            Complex phase = 1;
            for(unsigned i = 0; i < 10; ++i) {
                const auto a = character_baseband(zero[i], state);
                for(unsigned k = i ? 0 : skip; k < width; ++k)
                    b.pilot[i * width + k - skip] = std::conj(phase * a[k * 4]);
                phase *= advance(a);
            }
            const auto a = character_baseband(alphabet[0], state);
            const auto d = character_baseband(alphabet[1], state);
            if(std::abs(advance(a) + advance(d)) > .0001)
                throw std::logic_error("SONATE character endpoints");
            for(unsigned k = 0; k < width; ++k) {
                b.sum[k] = .5f * std::conj(a[k * 4] + d[k * 4]);
                b.diff[k] = .5f * std::conj(a[k * 4] - d[k * 4]);
            }
            for(auto& r : b.rotation) {
                r = std::conj(phase);
                phase *= advance(a);
            }
        }
        audio.reserve(maximum_window);
        power.reserve(maximum_window + 1);
        letters.reserve(maximum_window);
    }

    void search(std::span<const float> samples, Ranked& out, float hz,
                unsigned stride) const {
        if(samples.size() < extent || samples.size() > maximum_window ||
           !stride || width % stride || !std::isfinite(hz) || std::abs(hz) > 100)
            throw std::invalid_argument("SONATE search window");
        audio.resize(samples.size());
        power.resize(audio.size() + 1);
        letters.resize(audio.size());
        for(std::size_t i = 0; i < audio.size(); ++i) {
            if(!std::isfinite(samples[i]) || std::abs(samples[i]) > 1.e6f)
                throw std::invalid_argument("invalid SONATE audio sample");
            audio[i] = samples[i] * std::polar(1.f, float(-tau * hz * i / sample_rate));
            power[i + 1] = power[i] + std::norm(audio[i]);
        }
        const unsigned starts = unsigned(audio.size()) - extent + 1;
        for(unsigned state = 0; state < 2; ++state) {
            const auto& b = basis[state];
            for(unsigned at = training; at + width <= audio.size(); at += stride) {
                Complex sum{}, diff{};
                for(unsigned k = 0; k < width; ++k) {
                    sum += audio[at + k] * b.sum[k];
                    diff += audio[at + k] * b.diff[k];
                }
                letters[at] = {sum, diff};
            }
            for(unsigned i = 0; i < starts; i += stride) {
                const double p = power[i + extent] - power[i];
                if(p < 1.e-14) continue;
                Table z{};
                for(unsigned k = 0; k < training; ++k)
                    z[0] += audio[i + k] * b.pilot[k];
                for(unsigned j = 0; j < body; ++j) {
                    const auto [m, n, a, d] = indices[j];
                    const auto& l = letters[i + training + width * j];
                    z[m] += l.sum * b.rotation[j] * a;
                    z[n] += l.diff * b.rotation[j] * d;
                }
                hadamard(z);
                const float scale = float(2. / p);
                for(unsigned v = 0; v < choices; ++v) {
                    const auto vote = std::norm(z[v]) * scale;
                    if(vote > out.hits[v].vote)
                        out.hits[v] = {vote, i, state, hz};
                }
            }
        }
    }
};

Bank::Bank(unsigned slot) : impl_(std::make_unique<Impl>(slot)) {
    if(slot >= slots) throw std::out_of_range("SONATE calendar slot");
}
Bank::~Bank() = default;
Bank::Bank(Bank&&) noexcept = default;
Bank& Bank::operator=(Bank&&) noexcept = default;
void Bank::search(std::span<const float> samples, Ranked& out, float hz,
                  unsigned stride) const {
    if(!impl_) throw std::logic_error("moved SONATE bank");
    impl_->search(samples, out, hz, stride);
}

bool Decision::strong() const { return vote > 65 && ratio > 1.055; }
bool Decision::weak() const { return vote > 24 && ratio > 1.002; }
double Decision::merit() const {
    return vote * (1. - 1. / std::max(1., ratio));
}
void Decision::heading(std::ostream& o) {
    o << "slot,value,vote,ratio,delay,hz,polarity,tracked,seconds\n" << std::setprecision(9);
}
void Decision::print(std::ostream& o) const {
    o << slot << ',' << value << ',' << vote << ',' << ratio << ',' << delay << ','
      << hz << ',' << polarity << ',' << tracked << ',' << seconds << std::endl;
}

struct Detector::Impl {
    std::deque<Decision> locks;
    unsigned misses = 0;
    std::deque<Decision> candidates;

    void missed() {
        if(locks.empty()) return;
        if(++misses >= 3) {
            locks.clear();
            candidates.clear();
            misses = 0;
        }
    }
};

Detector::Detector() : impl_(std::make_unique<Impl>()) {}
Detector::~Detector() = default;
Detector::Detector(Detector&&) noexcept = default;
Detector& Detector::operator=(Detector&&) noexcept = default;
void Detector::reset() {
    if(!impl_) return;
    impl_->locks.clear();
    impl_->candidates.clear();
    impl_->misses = 0;
}

Decision Detector::decide(unsigned i, std::span<const float> x, double relative_start,
                          double center, double half, double nominal, bool track, double score_scale) {
    using namespace std::chrono;
    if(!impl_) throw std::logic_error("moved SONATE detector");
    const auto started = steady_clock::now();
    if(!(score_scale > 0 && score_scale <= 1.) || i >= slots || !std::isfinite(relative_start) || std::abs(relative_start) > 60 ||
       !std::isfinite(center) || std::abs(center) > 4 ||
       !std::isfinite(half) || half < 0 || half > .9 ||
       !std::isfinite(nominal) || std::abs(nominal) > 100 ||
       x.size() > 4 * sample_rate)
        throw std::invalid_argument("SONATE calendar search");
    Decision r{};
    r.slot = i;
    const bool locked = track && impl_->locks.size() >= 3 && impl_->misses < 3;
    if(x.size() < extent) {
        if(locked) impl_->missed();
        r.seconds = duration<double>(steady_clock::now() - started).count();
        return r;
    }
    if(locked) {
        std::array<double, 9> d{}, h{};
        const auto size = impl_->locks.size();
        std::size_t j = 0;
        for(const auto& a : impl_->locks) { d[j] = a.delay; h[j++] = a.hz; }
        center = median(d, size);
        nominal = median(h, size);
        half = .060;
        r.tracked = 1;
    }
    const double diff = relative_start;
    if(diff > center + half ||
       diff + x.size() / double(sample_rate) < center - half + extent / double(sample_rate)) {
        if(locked) impl_->missed();
        r.seconds = duration<double>(steady_clock::now() - started).count();
        return r;
    }
    const auto lo = std::max(0LL, std::llround((center - half - diff) * sample_rate));
    const auto hi = std::min((long long)x.size() - extent,
                             std::llround((center + half - diff) * sample_rate));
    if(hi < lo) {
        if(locked) impl_->missed();
        r.seconds = duration<double>(steady_clock::now() - started).count();
        return r;
    }
    const auto window = x.subspan(std::size_t(lo), std::size_t(hi - lo + extent));
    // A cold field has fourteen independent coarse frequency trials.
    // Retain one result per frequency and reduce in the original order,
    // including ties. The fine grid still depends on that exact winner.
    Ranked ranked;
    const auto sweep=[&](std::span<const float> offsets,unsigned stride) {
        std::array<Ranked,14> trials{};
        detail::search_tasks<7>(offsets.size(),[&](unsigned start,unsigned lanes) {
            Bank bank(i);
            for(unsigned j=start;j<offsets.size();j+=lanes)
                bank.search(window,trials[j],offsets[j],stride);
        });
        for(unsigned j=0;j<offsets.size();++j)
            for(unsigned v=0;v<choices;++v)
                if(trials[j].hits[v].vote>ranked.hits[v].vote)ranked.hits[v]=trials[j].hits[v];
    };
    float best=float(nominal);
    if(!locked) {
        std::array<float,14> coarse{};
        for(int delta=-6;delta<=6;++delta)coarse[delta+6]=float(nominal+delta);
        sweep(coarse,4); // The final trial is the unshifted carrier.
        best=ranked.hits[ranked.best()].hz;
    }
    sweep(std::array{best-.5f,best,best+.5f},2);
    const auto v = ranked.best();
    const auto a = ranked.hits[v];
    r.value = v;
    // Normalize the retained noise bandwidth before testing lock quality.
    r.vote = a.vote * score_scale;
    r.ratio = ranked.ratio();
    r.hz = a.hz;
    r.delay = diff + (lo + a.start) / double(sample_rate);
    r.polarity = int(a.polarity);
    if(!track) {
        r.seconds = duration<double>(steady_clock::now() - started).count();
        return r;
    }
    bool good = r.strong() && r.vote > 92 && r.ratio > 1.1;
    if(!locked && r.vote > 38 && r.ratio > 1.045) {
        impl_->candidates.push_back(r);
        if(impl_->candidates.size() > 12) impl_->candidates.pop_front();
        std::array<Decision, 9> cluster{};
        std::size_t cluster_size = 0;
        for(const auto& c : impl_->candidates) {
            if(std::abs(c.delay - r.delay) >= .057 || std::abs(c.hz - r.hz) > 1.0)
                continue;
            if(cluster_size < cluster.size()) cluster[cluster_size++] = c;
            else {
                std::move(cluster.begin() + 1, cluster.end(), cluster.begin());
                cluster.back() = c;
            }
        }
        if(cluster_size >= 3) {
            impl_->locks.clear();
            for(std::size_t n = 0; n < cluster_size; ++n)
                impl_->locks.push_back(cluster[n]);
            impl_->misses = 0;
            good = false;
        }
    }
    if(good || (locked && r.vote > 35 && r.ratio > 1.08)) {
        impl_->locks.push_back(r);
        if(impl_->locks.size() > 9) impl_->locks.pop_front();
        impl_->misses = 0;
    } else if(locked) impl_->missed();
    r.seconds = duration<double>(steady_clock::now() - started).count();
    return r;
}

} // namespace datapump::tunnel::sonate
