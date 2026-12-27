#pragma once

#include "datapump/matrix/modem.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>

namespace datapump::matrix::detail {

// Half-widths in 8 kHz IQ samples. Reserve longer glides for jumps
// likely to excite the transmitter filter, especially near its skirts.
// The fastest supported tones keep their original 1.5 ms transition.
inline constexpr unsigned mfsk_transition_samples = 6;
inline constexpr unsigned mfsk_max_transition_samples = 24;
inline constexpr unsigned mfsk_edge_samples = 32;
namespace mfsk_glide {
inline constexpr unsigned long_samples = 512, medium_samples = 256;
inline constexpr int large_step = 64, edge_step = 32, medium_step = 16, edge_bin = 48;
} // namespace mfsk_glide

inline constexpr unsigned mfsk_transition_half(int before, int after, std::size_t tone_samples) {
    using namespace mfsk_glide;
    const int step = std::max(before, after) - std::min(before, after);
    const int edge = std::max(std::max(before, after) + first_bin, -std::min(before, after) - first_bin);
    if (tone_samples >= long_samples && (step >= large_step || (step >= edge_step && edge >= edge_bin)))
        return mfsk_max_transition_samples;
    if (tone_samples >= medium_samples && step >= medium_step) return 2 * mfsk_transition_samples;
    return mfsk_transition_samples;
}

// A phase rotation adds a signed frequency offset centered on the
// midpoint between the two tones. Allow 1.5 cycles for a quarter-turn
// and two for a half-turn at the remaining distance to that band edge.
// The largest extra slope (a half-turn)
// then uses less than half that distance at the midpoint.
struct ToneGlide {
    double width;
    int quarters;

    ToneGlide(int before, int after, int turn, double bin_hz, unsigned rate,
              std::size_t coded_tone_samples = 0)
        : width(2. * mfsk_transition_half(before, after, coded_tone_samples) * rate / 8000.), quarters(turn) {
        if (quarters > 2) quarters -= 4;
        if (quarters < -2) quarters += 4;
        if (quarters) {
            const auto midpoint = (.5 * (before + after) + first_bin) * bin_hz;
            const auto guard = 1400. - (quarters > 0 ? midpoint : -midpoint);
            width = (std::abs(quarters) == 1 ? 1.5 : 2.) * rate / guard;
        }
    }
};

inline unsigned transition_support(const Profile& profile) {
    if (!profile.smooth_tones()) return 0;
    if (profile.coded_mfsk) {
        const int first = int(profile.position_begin());
        return mfsk_transition_half(first, first + int(profile.position_extent()) - 1, profile.adaptive_glide_samples());
    }
    const auto edge = std::max(std::abs(profile.position_hz(profile.position_begin())),
                               std::abs(profile.position_hz(profile.position_begin() + profile.position_extent() - 1)));
    return static_cast<unsigned>(std::ceil(profile.iq_rate() / (1400. - edge)));
}

inline unsigned train_edge_samples(const Profile& profile, unsigned rate) {
    // Preserve the short manual coherent aperture on rapid keying.
    const auto seconds = profile.coded_mfsk ? double(mfsk_edge_samples) / 8000. :
        std::min(.004, 1. / (16. * profile.fsk_rate_hz()));
    return static_cast<unsigned>(std::lround(seconds * rate));
}

// Integral of the quintic smoothstep frequency law. Relative to either
// flat tone, the phase correction is even about the boundary. It is zero
// at both ends and does not accumulate over a word or a random-access seek.
inline constexpr double glide_area(double u) {
    return u * u * u * u * (2.5 + u * (u - 3.));
}

inline double glide_phase(int position_delta, const ToneGlide& glide, bool after, unsigned distance,
                          double bin_hz, unsigned rate) {
    const auto width = glide.width;
    const double u = .5 - distance / width;
    if (u <= 0.) return 0.;
    const auto turn = u * u * u * (10. + u * (6. * u - 15.));
    return 2. * std::numbers::pi * (position_delta * bin_hz * width / rate * glide_area(u) +
                                    (after ? -.25 : .25) * glide.quarters * turn);
}

inline std::complex<double> mfsk_rotation(int before, int after, std::size_t tone_samples, unsigned distance) {
    const auto half = mfsk_transition_half(before, after, tone_samples);
    const int delta = after - before;
    if (!delta || distance >= half) return {1., 0.};
    // Include the dense grid's two-bin steps all the way to 126 bins.
    static const auto table = [] {
        using Rotations = std::array<std::array<std::complex<double>, mfsk_max_transition_samples>, 64>;
        std::array<Rotations, 3> values{};
        for (unsigned k = 0; k < values.size(); ++k) {
            const unsigned radius = mfsk_transition_samples << k;
            const double width = 2. * radius;
            for (unsigned i = 0; i < values[k].size(); ++i)
                for (unsigned d = 0; d < radius; ++d)
                    values[k][i][d] = std::polar(1., 2. * std::numbers::pi * 2. * i * width / cell_samples *
                        glide_area((radius - d) / width));
        }
        return values;
    }();
    const auto value = table[half / (2 * mfsk_transition_samples)][std::abs(delta) / 2][distance];
    return delta > 0 ? value : std::conj(value);
}

// Expected in-phase projection for independent uniform neighbours. Count
// the boundary once and the other samples on both sides. Squaring the
// mean amplitude conservatively prices the mean on-bin power, including
// when a receiver sums powers of shorter looks. No credit for RF drive.
inline double mfsk_glide_power(const Profile& profile) {
    if (!profile.coded_mfsk || !profile.smooth_tones()) return 1.;
    // The total deficit in samples depends only on grid and width class.
    // Cache this small table once, outside the planner's candidate loops.
    static const auto loss = [] {
        std::array<std::array<double, 3>, 3> values{};
        for (unsigned grid = 0; grid < values.size(); ++grid) {
            const int stride = 2 << grid;
            const int count = 128 / stride;
            constexpr int start = -first_bin - 64;
            for (unsigned k = 0; k < values[grid].size(); ++k) {
                const auto n = 128u << k;
                double sum = 0.;
                for (int a = start; a < start + 128; a += stride)
                    for (int b = start; b < start + 128; b += stride)
                        for (unsigned d = 0; d < mfsk_transition_half(a,b,n); ++d)
                            sum += (d ? 2. : 1.) * (1. - mfsk_rotation(a,b,n,d).real());
                values[grid][k] = sum / (count * count);
            }
        }
        return values;
    }();
    const auto n = profile.tone_samples();
    const auto grid = profile.position_stride() == 2 ? 0 : profile.position_stride() == 4 ? 1 : 2;
    const auto adaptive = profile.adaptive_glide_samples();
    const auto k = adaptive >= mfsk_glide::long_samples ? 2 : adaptive >= mfsk_glide::medium_samples ? 1 : 0;
    const auto amplitude = 1. - loss[grid][k] / n;
    return amplitude * amplitude;
}

// Keep the reference calendar and detector intact even at a marginal
// link. Pay only the incremental cost over the established 1.5 ms pulse.
inline double choose_mfsk_glide(Profile& p, double spare_db) {
    if (!p.adaptive_glide_samples()) return 0.;
    const double shaped = mfsk_glide_power(p);
    p.mfsk_adaptive_glide = false;
    const double cost = 10. * std::log10(mfsk_glide_power(p) / shaped);
    if (!(spare_db >= cost)) return 0.;
    p.mfsk_adaptive_glide = true;
    return cost;
}

inline double mfsk_edge_gain(unsigned distance) {
    if (distance >= mfsk_edge_samples) return 1.;
    static const auto gains = [] {
        std::array<double, mfsk_edge_samples> values{};
        for (unsigned d = 0; d < values.size(); ++d)
            values[d] = .5 - .5 * std::cos(std::numbers::pi * d / (mfsk_edge_samples - 1));
        return values;
    }();
    return gains[distance];
}

} // namespace datapump::matrix::detail
