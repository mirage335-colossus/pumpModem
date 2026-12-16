#pragma once

#include "datapump/matrix/modem.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>

namespace datapump::matrix::detail {

// Coded MFSK uses 8 kHz IQ. The glide spans 0.75 ms on either side
// of the existing boundary. Finite unguarded DATA trains taper for 4 ms.
inline constexpr unsigned mfsk_transition_samples = 6;
inline constexpr unsigned mfsk_edge_samples = 32;

// A phase rotation adds a signed frequency offset centered on the
// midpoint between the two tones. Allow 1.5 cycles for a quarter-turn
// and two for a half-turn at the remaining distance to that band edge.
// The largest extra slope (a half-turn)
// then uses less than half that distance at the midpoint.
struct ToneGlide {
    double width;
    int quarters;

    ToneGlide(int before, int after, int turn, double bin_hz, unsigned rate)
        : width(2. * mfsk_transition_samples * rate / 8000.), quarters(turn) {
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
    if (profile.coded_mfsk) return mfsk_transition_samples;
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

inline std::complex<double> mfsk_rotation(int position_delta, unsigned distance) {
    if (!position_delta || distance >= mfsk_transition_samples) return {1., 0.};
    // Both coded grids span at most 124 bins in steps of four or eight.
    static const auto table = [] {
        std::array<std::array<std::complex<double>, mfsk_transition_samples>, 32> values{};
        constexpr auto width = 2. * mfsk_transition_samples;
        for (unsigned i = 0; i < values.size(); ++i)
            for (unsigned d = 0; d < mfsk_transition_samples; ++d)
                values[i][d] = std::polar(1., 2. * std::numbers::pi * 4. * i * width / cell_samples *
                    glide_area((mfsk_transition_samples - d) / width));
        return values;
    }();
    const auto value = table[std::abs(position_delta) / 4][distance];
    return position_delta > 0 ? value : std::conj(value);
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
