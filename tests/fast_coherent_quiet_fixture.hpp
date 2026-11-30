#pragma once

#include "fast/coherent_quiet.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <stop_token>
#include <vector>

// Deterministic actual-helper fixtures shared by the standalone regression
// binary and the appraisal-only diagnostic probes. This header contains no
// hashing, logging, or research provenance code.
namespace datapump::fast::test {
using C = std::complex<double>;

struct Fixture {
    std::vector<C> ring = std::vector<C>(16384);
    std::uint64_t reference = 8192;
    std::uint64_t past_last = 16384;
    std::array<detail::CoherentQuietWord, detail::coherent_quiet_words> words{};
    detail::CoherentQuietCell cell{0., 0., 32., 32.};

    explicit Fixture(std::size_t count = 16) {
        for (std::size_t w = 0; w < words.size(); ++w) {
            words[w].first_symbol_offset = -128. + 32. * w;
            words[w].count = count;
            std::fill_n(words[w].known.begin(), count, C(1.));
        }
    }

    std::uint64_t tick(std::size_t w, std::size_t k, int phase = 0) const {
        const auto offset = static_cast<std::int64_t>(
            (words[w].first_symbol_offset + words[w].symbol_offsets[k]) * 32.) + phase;
        return offset < 0 ? reference - static_cast<std::uint64_t>(-offset)
                          : reference + static_cast<std::uint64_t>(offset);
    }

    void put(std::uint64_t at, C value) { ring[at % ring.size()] = value; }

    template<class Value> void points(Value value, int phase = 0) {
        for (std::size_t w = 0; w < words.size(); ++w)
            for (std::size_t k = 0; k < words[w].count; ++k)
                put(tick(w, k, phase), value(w, k));
    }

    detail::CoherentQuietEvidence score(detail::CoherentQuietLimits limits = {}, std::stop_token stop = {}) const {
        return detail::coherent_quiet_family({ring, past_last}, words, reference, cell, limits, stop);
    }
};

inline double alternating(std::size_t k) { return k & 1 ? -1. : 1.; }

inline Fixture off_center_signal() {
    Fixture f;
    f.cell.center_high = 7.;
    for (std::size_t w = 0; w < f.words.size(); ++w)
        for (std::size_t k = 0; k < f.words[w].count; ++k)
            for (int phase = -4; phase <= 12; ++phase)
                f.put(f.tick(w, k, phase), alternating(k) + (phase == 7 ? 4. : 0.));
    return f;
}

// Canonical seed431 component fixture. Keep geometry and RNG operation order
// stable because the appraisal-side hash binds the generated binary64 values.
struct FastCoherentQuietCostFixture {
    static constexpr std::uint64_t seed = 431;
    static constexpr double processing_hz = 48000.;
    static constexpr double baud = 18000. / 1.02;
    static constexpr double period = 2.72;
    static constexpr double clock_fraction = 300.e-6 / (1. - 300. * .5e-6);
    static constexpr double tube_seconds = 6.;
    static constexpr double anchor_halfwidth_symbols = .125;

    std::vector<std::complex<double>> ring = std::vector<std::complex<double>>(16384);
    std::uint64_t reference = 8192;
    std::uint64_t past_last = 16384;
    std::array<detail::CoherentQuietWord, detail::coherent_quiet_words> words{};
    detail::CoherentQuietCell cell{};
    detail::CoherentQuietLimits limits{1024, 24};

    detail::CoherentQuietHistory history() const { return {ring, past_last}; }
};

inline FastCoherentQuietCostFixture make_fast_coherent_quiet_cost_fixture() {
    using F = FastCoherentQuietCostFixture;
    using C = std::complex<double>;
    constexpr double center_halfwidth = F::tube_seconds * F::processing_hz * F::clock_fraction +
        F::anchor_halfwidth_symbols * F::period;
    constexpr double cfo_halfwidth = 2. * std::numbers::pi * (9300. * F::clock_fraction) / F::processing_hz;

    F f;
    f.cell = {-center_halfwidth, center_halfwidth,
        F::period / (1. + F::clock_fraction), F::period / (1. - F::clock_fraction),
        -cfo_halfwidth, cfo_halfwidth};
    // Fixed public mathematical template, not a native pilot/keyed trial.
    constexpr std::array<C, 4> alphabet{C(1.), C(0., 1.), C(-1.), C(0., -1.)};
    for (std::size_t w = 0; w < f.words.size(); ++w) {
        auto& word = f.words[w];
        word.first_symbol_offset = 110. * w - 392.;
        word.filter_taps = 21;
        word.weights.fill({});
        word.weights[10] = 1.;
        for (std::size_t k = 0; k < word.count; ++k)
            word.known[k] = alphabet[(k * k + 3 * k + 1) % alphabet.size()];
    }
    std::uint64_t state = F::seed;
    const auto next = [&]() {
        auto value = (state += 0x9e3779b97f4a7c15ULL);
        value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
        value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
        return value ^ (value >> 31);
    };
    for (auto& value : f.ring) {
        const auto u = std::ldexp(static_cast<double>((next() >> 12) + 1), -52);
        const auto angle = 2. * std::numbers::pi *
            std::ldexp(static_cast<double>(next() >> 11), -53);
        const auto magnitude = std::sqrt(-std::log(u));
        value = std::polar(magnitude, angle);
    }
    return f;
}

} // namespace datapump::fast::test
