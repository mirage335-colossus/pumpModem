#include "ssb_carrier.hpp"

#include "search_fft.hpp"
#include "single_carrier_waveform.hpp"
#include "sync_keystream.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>

namespace datapump::fast::detail::ssb_carrier {
namespace {
using Complex = std::complex<float>;
namespace fft = datapump::modem::detail::search_fft;
constexpr double tau = 2. * std::numbers::pi;
constexpr std::size_t pairs = 2;
constexpr std::size_t tiles = 2 * pairs;
constexpr std::size_t filter_radius = 32;
constexpr std::size_t max_time_candidates = 25;
constexpr std::array fractional_bins{0., -1. / 3., 1. / 3.};

struct Geometry {
    std::size_t length = 0, first = 0, last = 0;
    double spacing = 0., step = 0., rate = 0.;

    Geometry(const Profile& p, std::uint32_t input_rate, double bound_hz) {
        if (!p.acoustic_ofdm || !p.sample_rate || !input_rate || !std::has_single_bit(p.ofdm_fft_size))
            return;
        const auto highest = p.ofdm_high_hz + bound_hz;
        if (!std::isfinite(highest) || highest >= .5 * input_rate) return;
        std::size_t factor = 1;
        while (factor < 8 && highest < .35 * p.sample_rate / (2 * factor)) factor *= 2;
        length = p.ofdm_fft_size / factor;
        if (length < 32) { length = 0; return; }
        spacing = double(p.sample_rate) / p.ofdm_fft_size;
        first = static_cast<std::size_t>(std::ceil(p.ofdm_low_hz / spacing));
        last = static_cast<std::size_t>(std::floor(p.ofdm_high_hz / spacing));
        if (!first || first >= last || last >= length / 2) { length = 0; return; }
        rate = double(p.sample_rate) / factor;
        step = input_rate / rate;
    }
};

// A single short bounded projection services all opening times and carrier
// hypotheses in the region. Moving the analytic carrier is unnecessary here:
// only its positive-frequency coefficient is read, with image separation.
std::vector<float> project(const Search& search, const Geometry& g, std::size_t wanted) {
    std::vector<float> result(wanted);
    if (g.step == 1.) {
        std::ranges::copy(search.pcm.first(wanted), result.begin());
        return result;
    }
    const auto cutoff = .40 * std::min(1., 1. / g.step);
    std::array<double, filter_radius + 1> taps{};
    taps.front() = 2. * cutoff;
    double gain = taps.front();
    for (std::size_t i = 1; i <= filter_radius; ++i) {
        const auto angle = std::numbers::pi * i / filter_radius;
        const auto window = .42 + .5 * std::cos(angle) + .08 * std::cos(2. * angle);
        taps[i] = window * std::sin(tau * cutoff * i) / (std::numbers::pi * i);
        gain += 2. * taps[i];
    }
    for (auto& tap : taps) tap /= gain;
    const auto last = static_cast<std::int64_t>(search.pcm.size() - 1);
    const auto sample = [&](std::int64_t at) -> float {
        if (at < 0 || at > last) return 0.F;
        return search.pcm[static_cast<std::size_t>(at)];
    };
    for (std::size_t i = 0; i < wanted; ++i) {
        if ((i & 255) == 0 && search.stop.stop_requested()) return {};
        const auto position = i * g.step;
        const auto center = static_cast<std::int64_t>(position);
        const auto fraction = position - center;
        const auto at = [&](std::int64_t x) -> double {
            return std::lerp(double(sample(x)), double(sample(x + 1)), fraction);
        };
        auto value = taps.front() * at(center);
        for (std::size_t k = 1; k <= filter_radius; ++k) {
            const auto delta = static_cast<std::int64_t>(k);
            value += taps[k] * (at(center - delta) + at(center + delta));
        }
        result[i] = static_cast<float>(value);
    }
    return result;
}

using TilePairs = std::array<std::vector<Complex>, pairs>;
struct Reference {
    std::uint64_t epoch;
    TilePairs ratio;
};

std::vector<Reference> references(const Search& search, const Geometry& g) {
    std::vector<Reference> result;
    result.reserve(search.epochs.size());
    const auto order = search.profile.constellation;
    const auto bits = std::countr_zero(order);
    for (const auto epoch : search.epochs) {
        const WaveformContext context(search.profile, search.waveform, epoch);
        auto& result_epoch = result.emplace_back(Reference{epoch, {}});
        for (std::size_t pair = 0; pair < pairs; ++pair) {
            auto& ref = result_epoch.ratio[pair];
            ref.reserve(g.last - g.first + 1);
            for (std::size_t k = g.first; k <= g.last; ++k) {
                const auto x = square_qam_point(order, context.label(WaveformDomain::opening, 2 * pair, k, bits));
                const auto y = square_qam_point(order, context.label(WaveformDomain::opening, 2 * pair + 1, k, bits));
                const auto ratio = x * std::conj(y);
                ref.push_back(static_cast<Complex>(ratio / std::abs(ratio)));
            }
        }
    }
    return result;
}

struct SpectralProducts {
    std::vector<Complex> first, second, phase;
    TilePairs product;
    std::array<std::vector<float>, pairs> weights;
    std::array<double, pairs> total_weight{}, effective_count{};
    std::size_t low, high;

    SpectralProducts(std::size_t length, std::size_t begin, std::size_t end)
        : first(length), second(length), phase(length), low(begin), high(end) {
        for (auto& p : product) p.resize(high - low + 1);
        for (auto& w : weights) w.resize(high - low + 1);
    }

    void fractional(double residual) {
        const auto step = std::polar(1.F, static_cast<float>(-tau * residual / phase.size()));
        phase.front() = 1.F;
        for (std::size_t i = 1; i < phase.size(); ++i) phase[i] = phase[i - 1] * step;
    }

    bool read(std::span<const float> pcm, std::size_t start, const fft::FloatPlan& plan, std::stop_token stop) {
        const auto length = phase.size();
        for (std::size_t pair = 0; pair < pairs; ++pair) {
            if (stop.stop_requested()) return false;
            const auto begin = start + pair * 2 * length;
            for (std::size_t i = 0; i < length; ++i) {
                first[i] = phase[i] * pcm[begin + i];
                second[i] = phase[i] * pcm[begin + length + i];
            }
            fft::fft(first, false, plan, stop);
            fft::fft(second, false, plan, stop);
            double mean = 0.;
            for (std::size_t k = low; k <= high; ++k) {
                const auto lane = k - low;
                const auto a = first[k], b = second[k];
                auto& value = product[pair][lane];
                value = b * std::conj(a);
                // A small gain floor suppresses intersecting notches only.
                const auto square_power = std::norm(a) + std::norm(b);
                if (square_power > 1e-30F) value /= std::sqrt(square_power);
                const auto magnitude = std::abs(value);
                weights[pair][lane] = magnitude;
                mean += magnitude;
            }
            const auto limit = static_cast<float>(4. * mean / product[pair].size());
            double weight = 0., squares = 0.;
            for (std::size_t i = 0; i < product[pair].size(); ++i) {
                auto& magnitude = weights[pair][i];
                if (magnitude > limit) {
                    product[pair][i] *= limit / magnitude;
                    magnitude = limit;
                }
                weight += magnitude;
                squares += double(magnitude) * magnitude;
            }
            total_weight[pair] = weight;
            effective_count[pair] = squares > 1e-30 ? weight * weight / squares : 0.;
        }
        return !stop.stop_requested();
    }
};

struct PairFit {
    double score = 0., clock_ratio = 0., phase = 0.;
};

PairFit compare(const Geometry& g, const SpectralProducts& data, const Reference& ref,
                std::size_t pair, int shift, double clock_limit, bool refine) {
    const auto count = ref.ratio[pair].size();
    const auto offset = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(g.first) + shift - data.low);
    const auto observations = std::span(data.product[pair]).subspan(offset, count);
    const auto weights = std::span(data.weights[pair]).subspan(offset, count);
    const auto& known = ref.ratio[pair];
    if (data.effective_count[pair] < std::max(25., .10 * count)) return {};
    std::array<Complex, 2> sum{};
    for (std::size_t i = 0; i < count / 2; ++i) sum[0] += observations[i] * known[i];
    for (std::size_t i = count / 2; i < count; ++i) sum[1] += observations[i] * known[i];
    const auto aggregate = sum[0] + sum[1];
    // Whole-bank normalization retains the spectral-support veto even for a
    // translated narrow interferer. Each pair uses independently addressed
    // opening tiles. The receiver still verifies held coordinates.
    auto result = PairFit{std::abs(aggregate) / std::max(1.e-30, data.total_weight[pair]), 0., std::arg(aggregate)};
    if (!refine || std::norm(sum[0]) < 1e-18F || std::norm(sum[1]) < 1e-18F) return result;
    std::array<double, 2> w{}, wk{};
    for (std::size_t i = 0; i < count; ++i) {
        const auto side = static_cast<unsigned>(i >= count / 2);
        w[side] += weights[i];
        wk[side] += weights[i] * (g.first + i);
    }
    if (w[0] <= 1e-30 || w[1] <= 1e-30) return result;
    const auto centers = wk[1] / w[1] - wk[0] / w[0];
    const auto fit = std::arg(sum[1] * std::conj(sum[0])) / (tau * centers);
    result.clock_ratio = std::clamp(fit, -clock_limit, clock_limit);
    auto rotation = std::polar(1.F, static_cast<float>(-tau * result.clock_ratio * g.first));
    const auto advance = std::polar(1.F, static_cast<float>(-tau * result.clock_ratio));
    Complex fine{};
    for (std::size_t i = 0; i < count; ++i) {
        fine += rotation * observations[i] * known[i];
        rotation *= advance;
    }
    result.phase = std::arg(fine);
    return result;
}

struct Selection {
    std::size_t start = 0, address = 0;
    int shift = 0;
    double fraction = 0., score = 0.;
};
}

std::size_t ofdm_search_samples(const Profile& p, std::uint32_t input_rate) {
    if (!p.sample_rate || !input_rate) return 0;
    return static_cast<std::size_t>(std::ceil(double(tiles * p.ofdm_fft_size) * input_rate / p.sample_rate)) +
        filter_radius + 2;
}

std::optional<Proposal> find_ofdm(const Search& search) {
    const auto& p = search.profile;
    const Geometry g(p, search.input_rate, search.bound_hz);
    if (!g.length || search.first_origin > search.last_origin || search.last_origin >= search.pcm.size() ||
        search.epochs.empty() || search.epochs.size() > 3 || !std::isfinite(search.bound_hz) ||
        search.bound_hz < 0. || search.stop.stop_requested()) return {};
    if (search.pcm.size() - search.last_origin < ofdm_search_samples(p, search.input_rate)) return {};
    const auto limit = std::min({static_cast<double>(g.first - 1), double(g.length / 2 - 1 - g.last),
        std::ceil(search.bound_hz / g.spacing + .4)});
    const auto shifts = static_cast<int>(limit);
    const auto first = static_cast<std::size_t>(std::llround(search.first_origin / g.step));
    const auto last = static_cast<std::size_t>(std::llround(search.last_origin / g.step));
    if (first > last) return {};
    const auto stride = std::max({std::size_t{1}, g.length / 8, (last - first) / (max_time_candidates - 1) + 1});
    const auto pcm = project(search, g, last + tiles * g.length);
    if (pcm.empty()) return {};
    const auto bank = references(search, g);
    fft::FloatPlan plan(g.length, search.stop);
    SpectralProducts data(g.length, g.first - shifts, g.last + shifts);
    Selection best;
    for (auto start = first;; start = std::min(last, start + stride)) {
        for (const auto fraction : fractional_bins) {
            data.fractional(fraction);
            if (!data.read(pcm, start, plan, search.stop)) return {};
            for (int shift = -shifts; shift <= shifts; ++shift) {
                const auto coarse_hz = (shift + fraction) * g.spacing;
                if (std::abs(coarse_hz) > search.bound_hz + .55 * g.spacing) continue;
                for (std::size_t address = 0; address < bank.size(); ++address) {
                    std::array<double, pairs> scores{};
                    for (std::size_t pair = 0; pair < pairs; ++pair)
                        scores[pair] = compare(g, data, bank[address], pair, shift, 0., false).score;
                    const auto hi = std::max(scores[0], scores[1]);
                    const auto lo = std::min(scores[0], scores[1]);
                    // Two disjoint addressed pairs admit weaker joint peaks;
                    // a strong single pair allows an opening-time fade.
                    if (hi < .20 || (lo < .14 && hi < .34)) continue;
                    const auto score = hi + .65 * lo;
                    if (score > best.score) best = {start,address,shift,fraction,score};
                }
            }
        }
        if (start == last) break;
    }
    if (best.score == 0. || search.stop.stop_requested()) return {};

    data.fractional(best.fraction);
    if (!data.read(pcm, best.start, plan, search.stop)) return {};
    const auto clock_limit = std::min(.001, search.assumptions.baseband_ppm * search.assumptions.margin * 1e-6);
    const auto coarse = best.shift + best.fraction;
    double estimate = 0., weight = 0.;
    for (std::size_t pair = 0; pair < pairs; ++pair) {
        const auto fit = compare(g, data, bank[best.address], pair, best.shift, clock_limit, true);
        if (fit.score < .14) continue;
        const auto frequency = coarse + std::remainder(fit.phase / tau - coarse, 1.);
        const auto confidence = fit.score * fit.score;
        estimate += confidence * frequency;
        weight += confidence;
    }
    if (weight <= 0.) return {};
    const auto hz = estimate / weight * g.spacing;
    if (!std::isfinite(hz) || std::abs(hz) > search.bound_hz + .55 * g.spacing) return {};
    const auto origin = std::clamp(static_cast<std::size_t>(std::llround(best.start * g.step)),
        search.first_origin, search.last_origin);
    return Proposal{bank[best.address].epoch, origin,
                    std::clamp(hz, -search.bound_hz, search.bound_hz), best.score};
}
}
