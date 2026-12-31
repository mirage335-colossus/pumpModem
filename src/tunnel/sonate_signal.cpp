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
constexpr unsigned pair_body = body / 2;
static_assert(body == 2 * pair_body);
constexpr std::size_t maximum_window = extent + 2 * sample_rate;

// Dedicated balanced seven-chip pair markers. The fixed permutation gives
// each slot a marker at Hamming distance >=4 from its legacy marker, >=3
// from legacy markers in the adjacent two slots, and >=3 from adjacent pair
// markers. This is protocol data, not generated from runtime state.
constexpr std::array<unsigned char, slots> pair_markers{
 111,37,8,108,122,103,30,52,46,59,4,101,20,1,110,63,2,107,16,58,31,44,21,24,
 112,119,42,123,48,118,28,47,56,19,43,25,0,95,13,72,70,75,69,9,76,67,22,3,
  14,49,10,85,26,93,6,91,23,11,88,50,29,7,86,57,82,35,66,127,92,15,73,120,
 71,41,80,34,124,87,78,121,126,83,40,115,116,89,84,125,104,55,114,81,99,54,94,60
};

unsigned pair_whitening(unsigned pilot, unsigned lane, unsigned character) {
    // A public lane-specific sequence decorrelates both pair halves from the
    // existing single-byte mapping and from each other.
    std::uint32_t state = 0xa341316cu ^ ((pilot + 1u) * 0x9e3779b9u) ^
                          ((lane + 1u) * 0xc8013ea4u) ^
                          ((character + 1u) * 0xad90777du);
    state ^= state >> 16;
    state *= 0x7feb352du;
    state ^= state >> 15;
    state *= 0x846ca68bu;
    state ^= state >> 16;
    return state >> 31;
}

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

Bytes paired_field(unsigned slot, unsigned first, unsigned second) {
    if (slot >= slots || first >= choices || second >= choices)
        throw std::out_of_range("scheduled SONATE pair");
    const auto alphabet = binary_alphabet();
    Bytes out{'{', '{', 'D'};
    unsigned last = 0;
    for (unsigned i = 0; i < 7; ++i) {
        const unsigned sign = (pair_markers[slot] >> i) & 1u;
        out.push_back(alphabet[sign ^ last]);
        last = sign;
    }

    for (unsigned lane = 0; lane < 2; ++lane) {
        if (lane) last = 0;
        unsigned mask = 1;
        const unsigned value = lane ? second : first;
        for (unsigned j = 0; j < pair_body; ++j) {
            const unsigned sign = (std::popcount(mask & value) ^
                                   int(pair_whitening(slot, lane, j))) & 1u;
            out.push_back(alphabet[sign ^ last]);
            last = sign;
            mask = (mask << 1) ^ ((mask & 128) ? 0x11d : 0);
        }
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
    // A paired pilot competes with the preceding and following pair
    // markers and the single-byte marker. Keep the four correlations
    // together so each input sample is fetched once, in capture order.
    struct Markers {
        std::array<float,4> re{},im{};
        void set(unsigned j,Complex v) {re[j]=v.real();im[j]=v.imag();}
        void accumulate(Complex x,const Markers& row) {
            for(unsigned j=0;j<4;++j) {
                re[j]+=x.real()*row.re[j]-x.imag()*row.im[j];
                im[j]+=x.real()*row.im[j]+x.imag()*row.re[j];
            }
        }
        Complex at(unsigned j) const {return {re[j],im[j]};}
    };
    struct Basis {
        Row sum, diff;
        std::array<Complex, training> pilot{};
        std::array<Markers,training> markers{};
        std::array<Complex, body> rotation{};
        std::array<Complex, body> pair_rotation{};
    };
    struct Index { unsigned prev, next; float a, b; };
    struct PairIndex { unsigned prev, next, lane; float a, b; };
    struct Pair { Complex sum, diff; };
    unsigned slot;
    std::array<Basis, 2> basis{};
    std::array<Index, body> indices{};
    std::array<PairIndex, body> pair_indices{};
    // Retain work buffers across the frequency hypotheses for this field.
    mutable std::vector<Complex> audio;
    mutable std::vector<double> power;
    mutable std::vector<Pair> letters;

    explicit Impl(unsigned slot) : slot(slot) {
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

        const auto paired_zero = paired_field(slot, 0, 0);
        prev = mask = 0;
        sign = 1;
        for (unsigned j = 0; j < body; ++j) {
            if (j == pair_body) {
                prev = 0;
                mask = 1;
                sign = 1;
            }
            const unsigned lane = j / pair_body;
            if (!mask) mask = 1;
            const auto next_mask = mask;
            const float after = paired_zero[j + 10] == alphabet[1] ? -sign : sign;
            pair_indices[j] = {prev, next_mask, lane, sign, after};
            prev = next_mask;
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
            auto make_pilot = [&](const Bytes& chars, unsigned marker) {
                Complex p = 1;
                for (unsigned i = 0; i < 10; ++i) {
                    const auto c = character_baseband(chars[i], state);
                    for (unsigned k = i ? 0 : skip; k < width; ++k)
                        b.markers[i * width + k - skip].set(marker,std::conj(p * c[k * 4]));
                    p *= advance(c);
                }
            };
            make_pilot(paired_zero,0);
            make_pilot(paired_field((slot + slots - 1) % slots,0,0),1);
            make_pilot(paired_field((slot + 1) % slots,0,0),2);
            for(unsigned k=0;k<training;++k)b.markers[k].set(3,b.pilot[k]);
            const auto a = character_baseband(alphabet[0], state);
            const auto d = character_baseband(alphabet[1], state);
            if(std::abs(advance(a) + advance(d)) > .0001)
                throw std::logic_error("SONATE character endpoints");
            for(unsigned k = 0; k < width; ++k) {
                b.sum[k] = .5f * std::conj(a[k * 4] + d[k * 4]);
                b.diff[k] = .5f * std::conj(a[k * 4] - d[k * 4]);
            }
            const Complex pilot_phase = phase;
            for(unsigned j = 0; j < b.rotation.size(); ++j) {
                b.rotation[j] = std::conj(phase);
                phase *= advance(a);
            }
            phase = 1;
            for (unsigned i = 0; i < 10; ++i)
                phase *= advance(character_baseband(paired_zero[i], state));
            for(unsigned j = 0; j < b.pair_rotation.size(); ++j) {
                if (j == pair_body) phase = 1.f;
                b.pair_rotation[j] = std::conj(phase);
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

    void search_pair(std::span<const float> samples,
                     std::array<Ranked, 2>& out, float hz,
                     unsigned stride, Hit* shared_timing,
                     float* strongest_competitor, bool pilot_only) const {
        if(samples.size() < extent || samples.size() > maximum_window ||
           !stride || width % stride || !std::isfinite(hz) || std::abs(hz) > 100)
            throw std::invalid_argument("SONATE pair search window");
        audio.resize(samples.size());
        power.resize(audio.size() + 1);
        letters.resize(audio.size());
        for(std::size_t i = 0; i < audio.size(); ++i) {
            if(!std::isfinite(samples[i]) || std::abs(samples[i]) > 1.e6f)
                throw std::invalid_argument("invalid SONATE pair audio sample");
            audio[i] = samples[i] * std::polar(1.f, float(-tau * hz * i / sample_rate));
            power[i + 1] = power[i] + std::norm(audio[i]);
        }
        const unsigned starts = unsigned(audio.size()) - extent + 1;
        float best_competitor = 0;
        for(unsigned state = 0; state < 2; ++state) {
            const auto& b = basis[state];
            if (!pilot_only) {
                for(unsigned at = training; at + width <= audio.size(); at += stride) {
                    Complex sum{}, diff{};
                    for(unsigned k = 0; k < width; ++k) {
                        sum += audio[at + k] * b.sum[k];
                        diff += audio[at + k] * b.diff[k];
                    }
                    letters[at] = {sum, diff};
                }
            }
            for(unsigned i = 0; i < starts; i += stride) {
                const auto split = i + training + pair_body * width;
                const double p0 = power[split] - power[i];
                const double p1 = power[i + extent] - power[split];
                if(p0 < 1.e-14 && p1 < 1.e-14) continue;
                Markers sums;
                for(unsigned k = 0; k < training; ++k)
                    sums.accumulate(audio[i+k],b.markers[k]);
                const auto expected=sums.at(0);
                if (shared_timing) {
                    const double pilot_power = power[i + training] - power[i];
                    if (pilot_power >= 1.e-14) {
                        const auto score = float(2. * std::norm(expected) / pilot_power);
                        if (score > shared_timing->vote) {
                            *shared_timing = {score, i, state, hz};
                        }
                        if (strongest_competitor) {
                            for (unsigned j=1;j<4;++j) {
                                best_competitor = std::max(best_competitor,
                                    float(2. * std::norm(sums.at(j)) / pilot_power));
                            }
                        }
                    }
                }
                if (pilot_only) continue;
                std::array<Table, 2> z{};
                z[0][0] = expected;
                for(unsigned j = 0; j < body; ++j) {
                    const auto [m, n, lane, a, d] = pair_indices[j];
                    const auto& l = letters[i + training + width * j];
                    auto& word = z[lane];
                    word[m] += l.sum * b.pair_rotation[j] * a;
                    word[n] += l.diff * b.pair_rotation[j] * d;
                }
                hadamard(z[0]);
                hadamard(z[1]);
                const std::array<float, 2> scale{
                    p0 >= 1.e-14 ? float(2. / p0) : 0.f,
                    p1 >= 1.e-14 ? float(2. / p1) : 0.f};
                for(unsigned lane = 0; lane < 2; ++lane)
                    for(unsigned v = 0; v < choices; ++v) {
                        const auto vote = std::norm(z[lane][v]) * scale[lane];
                        if(vote > out[lane].hits[v].vote)
                            out[lane].hits[v] = {vote, i, state, hz};
                    }
            }
        }
        if (strongest_competitor) *strongest_competitor = best_competitor;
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
void Bank::search_pair(std::span<const float> samples,
                       std::array<Ranked, 2>& out, float hz,
                       unsigned stride, Hit* shared_timing,
                       float* strongest_competitor, bool pilot_only) const {
    if(!impl_) throw std::logic_error("moved SONATE bank");
    if (shared_timing) *shared_timing = {};
    if (strongest_competitor) *strongest_competitor = 0;
    impl_->search_pair(samples, out, hz, stride, shared_timing,
                       strongest_competitor, pilot_only);
}
bool Decision::strong() const {
    return vote > 65 && ratio > 1.055 && marker_ok();
}
bool Decision::weak() const {
    return vote > 24 && ratio > 1.002 && marker_ok();
}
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

std::array<Decision, 2> Detector::decide_pair(
        unsigned i, std::span<const float> x, double relative_start,
        double center, double half, double nominal, bool track,
        double score_scale) {
    using namespace std::chrono;
    if (!impl_) throw std::logic_error("moved SONATE detector");
    const auto started = steady_clock::now();
    if (!(score_scale > 0 && score_scale <= 1.) || i >= slots ||
        !std::isfinite(relative_start) || std::abs(relative_start) > 60 ||
        !std::isfinite(center) || std::abs(center) > 4 ||
        !std::isfinite(half) || half < 0 || half > .9 ||
        !std::isfinite(nominal) || std::abs(nominal) > 100 ||
        x.size() > 4 * sample_rate)
        throw std::invalid_argument("SONATE pair calendar search");

    std::array<Decision, 2> result{};
    for (auto& d : result) d.slot = i;
    if (x.size() < extent) {
        if (track && impl_->locks.size() >= 3 && impl_->misses < 3)
            impl_->missed();
        for (auto& d : result)
            d.seconds = duration<double>(steady_clock::now() - started).count();
        return result;
    }

    const bool locked = track && impl_->locks.size() >= 3 && impl_->misses < 3;
    if (locked) {
        std::array<double, 9> delays{}, tones{};
        const auto size = impl_->locks.size();
        std::size_t j = 0;
        for (const auto& a : impl_->locks) {
            delays[j] = a.delay;
            tones[j++] = a.hz;
        }
        center = median(delays, size);
        nominal = median(tones, size);
        half = .060;
    }
    const double diff = relative_start;
    if (diff > center + half ||
        diff + x.size() / double(sample_rate) <
            center - half + extent / double(sample_rate)) {
        if (locked) impl_->missed();
        for (auto& d : result)
            d.seconds = duration<double>(steady_clock::now() - started).count();
        return result;
    }
    const auto lo = std::max(0LL, std::llround((center - half - diff) * sample_rate));
    const auto hi = std::min((long long)x.size() - extent,
                             std::llround((center + half - diff) * sample_rate));
    if (hi < lo) {
        if (locked) impl_->missed();
        for (auto& d : result)
            d.seconds = duration<double>(steady_clock::now() - started).count();
        return result;
    }
    const auto window = x.subspan(std::size_t(lo), std::size_t(hi - lo + extent));
    Hit peak;
    double marker_ratio = 0;
    const auto sweep = [&](std::span<const float> offsets, unsigned stride) {
        if (offsets.size() > 14)
            throw std::invalid_argument("SONATE pair frequency sweep exceeds its fixed bound");
        std::array<std::array<Ranked, 2>, 14> trials{};
        std::array<Hit, 14> pilots{};
        std::array<float, 14> competitors{};
        detail::search_tasks<7>(unsigned(offsets.size()),
            [&](unsigned start, unsigned lanes) {
                Bank bank(i);
                for (unsigned j = start; j < offsets.size(); j += lanes)
                    bank.search_pair(window, trials[j], offsets[j], stride,
                                     &pilots[j], &competitors[j], true);
            });
        Hit global;
        float global_competitor = 0;
        for (std::size_t j = 0; j < offsets.size(); ++j) {
            global_competitor = std::max(global_competitor, competitors[j]);
            if (pilots[j].vote > global.vote) {
                global = pilots[j];
            }
        }
        if (!(global.vote > 0)) {
            peak = {};
            return;
        }
        // The common known pilot establishes time and tone independently
        // from either byte's data. Rescore both lanes on that one interval.
        const auto at = std::size_t(global.start);
        if (at + extent > window.size())
            throw std::logic_error("SONATE pair peak exceeded its search interval");
        std::array<Ranked, 2> shared{};
        Bank bank(i);
        bank.search_pair(window.subspan(at, extent), shared, global.hz, 1);
        peak = global;
        marker_ratio = global.vote / std::max(1.e-12f, global_competitor);
        for (unsigned lane = 0; lane < 2; ++lane) {
            const unsigned v = shared[lane].best();
            const auto h = shared[lane].hits[v];
            auto& d = result[lane];
            d.value = v;
            d.vote = h.vote * score_scale;
            d.ratio = shared[lane].ratio();
            d.delay = diff + double(lo + at) / sample_rate;
            d.hz = peak.hz;
            d.polarity = int(h.polarity);
            d.tracked = locked;
            d.paired = true;
            d.pilot_ratio = marker_ratio;
            d.pilot_score = peak.vote;
        }
    };

    float best = float(nominal);
    if (!locked) {
        std::array<float, 14> coarse{};
        for (int delta = -6; delta <= 6; ++delta)
            coarse[delta + 6] = float(nominal + delta);
        sweep(coarse, 4);
        best = float(peak.hz);
    }
    peak = {};
    sweep(std::array{best - .5f, best, best + .5f}, 2);
    if (!(peak.vote > 0)) {
        if (locked) impl_->missed();
        for (auto& d : result)
            d.seconds = duration<double>(steady_clock::now() - started).count();
        return result;
    }

    // One independent timing anchor per field avoids treating the two
    // correlated bytes as two acquisition confirmations.
    Decision anchor = result[0].vote >= result[1].vote ? result[0] : result[1];
    if (track) {
        bool good = anchor.weak() && anchor.strong() &&
                    anchor.vote > 92 && anchor.ratio > 1.1;
        if (!locked && anchor.weak() && anchor.vote > 38 && anchor.ratio > 1.045) {
            impl_->candidates.push_back(anchor);
            if (impl_->candidates.size() > 12) impl_->candidates.pop_front();
            std::array<Decision, 9> cluster{};
            std::size_t cluster_size = 0;
            for (const auto& c : impl_->candidates) {
                if (std::abs(c.delay - anchor.delay) >= .057 ||
                    std::abs(c.hz - anchor.hz) > 1.0)
                    continue;
                if (cluster_size < cluster.size()) cluster[cluster_size++] = c;
                else {
                    std::move(cluster.begin() + 1, cluster.end(), cluster.begin());
                    cluster.back() = c;
                }
            }
            if (cluster_size >= 3) {
                impl_->locks.clear();
                for (std::size_t n = 0; n < cluster_size; ++n)
                    impl_->locks.push_back(cluster[n]);
                impl_->misses = 0;
                good = false;
            }
        }
        if (good || (locked && anchor.weak() &&
                     anchor.vote > 35 && anchor.ratio > 1.08)) {
            impl_->locks.push_back(anchor);
            if (impl_->locks.size() > 9) impl_->locks.pop_front();
            impl_->misses = 0;
        } else if (locked) {
            impl_->missed();
        }
        for (auto& d : result) d.tracked = locked;
    }
    for (auto& d : result)
        d.seconds = duration<double>(steady_clock::now() - started).count();
    return result;
}

} // namespace datapump::tunnel::sonate
