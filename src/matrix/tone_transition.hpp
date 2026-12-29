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
// Even the fastest tones can need a longer turn near a filter skirt.
inline constexpr unsigned mfsk_transition_samples = 6;
inline constexpr unsigned mfsk_max_transition_samples = 24;
inline constexpr unsigned mfsk_edge_samples = 32;
namespace mfsk_glide {
inline constexpr unsigned long_samples = 512, medium_samples = 256;
inline constexpr int large_step = 64, edge_step = 32, medium_step = 16, edge_bin = 48;
} // namespace mfsk_glide

inline constexpr int shortest_turn(int quarters) {
    return quarters > 2 ? quarters - 4 : quarters < -2 ? quarters + 4 : quarters;
}

// Compare physical durations and frequencies on the 8 kHz DATA grid.
// Manual profiles use other sample rates, including 3.2, 16 and 32 kHz.
inline constexpr unsigned frequency_half(double step, double edge, double samples) {
    using namespace mfsk_glide;
    if (samples >= long_samples && (step >= large_step || (step >= edge_step && edge >= edge_bin)))
        return mfsk_max_transition_samples;
    return samples >= medium_samples && step >= medium_step ? 2 * mfsk_transition_samples : mfsk_transition_samples;
}

inline constexpr unsigned mfsk_transition_half(int before, int after, std::size_t tone_samples, int quarters = 0) {
    const int step = std::max(before, after) - std::min(before, after);
    const int edge = std::max(std::max(before, after) + first_bin, -std::min(before, after) - first_bin);
    unsigned half = frequency_half(step, edge, tone_samples);
    const int turn = shortest_turn(quarters);
    if (turn) {
        // Round the directional band guard up to a cached width. Even
        // at -1 kHz the largest half-turn needs only 20 IQ samples.
        const double midpoint = (.5 * (before + after) + first_bin) * (8000. / cell_samples);
        const double guard = 1400. - (turn > 0 ? midpoint : -midpoint);
        const double needed = (turn == 1 || turn == -1) ? 6000. : 8000.;
        while (half < mfsk_max_transition_samples && half * guard < needed) half *= 2;
    }
    return half;
}

// A phase rotation adds a signed frequency offset centered on the
// midpoint between the two tones. Allow 1.5 cycles for a quarter-turn
// and two for a half-turn at the remaining distance to that band edge.
// The largest extra slope (a half-turn)
// then uses less than half that distance at the midpoint.
struct ToneGlide {
    double width;
    int quarters;

    ToneGlide(const Profile& p, int before, int after, int turn, unsigned rate)
        : quarters(shortest_turn(turn)) {
        if (p.coded_mfsk) {
            width = 2. * mfsk_transition_half(before, after, p.tone_samples(), turn) * rate / 8000.;
            return;
        }
        const double scale = p.iq_rate_hz() / 8000.;
        const double edge = std::max(std::abs(before + first_bin), std::abs(after + first_bin));
        const auto half = frequency_half(std::abs(before - after) * scale, edge * scale, p.tone_samples() / scale);
        width = 2. * half * rate / 8000.;
        if (quarters) {
            const auto midpoint = (.5 * (before + after) + first_bin) * p.bin_spacing_hz();
            const auto guard = 1400. - (quarters > 0 ? midpoint : -midpoint);
            const double rotation = (std::abs(quarters) == 1 ? 1.5 : 2.) * rate / guard;
            // Keep short turns on the fastest coherent grids. Longer
            // filter-sensitive jumps must satisfy both width requirements.
            width = half == mfsk_transition_samples ? rotation : std::max(rotation, width);
        }
    }
};

inline unsigned transition_support(const Profile& profile) {
    if (!profile.smooth_tones()) return 0;
    if (profile.coded_mfsk) return mfsk_max_transition_samples;
    const auto edge = std::max(std::abs(profile.position_hz(profile.position_begin())),
                               std::abs(profile.position_hz(profile.position_begin() + profile.position_extent() - 1)));
    const auto half = frequency_half(2. * edge / 15.625, edge / 15.625,
                                     profile.tone_samples() * 8000. / profile.iq_rate_hz());
    return static_cast<unsigned>(std::ceil(std::max(profile.iq_rate() / (1400. - edge),
                                                    half * profile.iq_rate_hz() / 8000.)));
}

inline unsigned train_edge_samples(const Profile& profile, unsigned rate) {
    // Rolling cells keep their original RF envelope. Only a boundary
    // between two physical DATA tones receives a phase correction.
    if (profile.long_tone_energy()) return 0;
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

// The repeating interior cell remains unmodified. Only callers near
// a join need the two selected neighboring tones, even on a long seek.
inline std::complex<double> rolling_rotation(const Profile& p, DataTone before, DataTone after,
                                             bool following, unsigned distance) {
    if (!p.smooth_tones() || !p.contains_position(before.position) || !p.contains_position(after.position))
        return {1., 0.};
    const int delta = int(after.position) - before.position;
    const int turn = int(after.phase_quarters) - before.phase_quarters;
    if (!delta && !turn) return {1., 0.};
    const ToneGlide glide(p, before.position, after.position, turn, p.iq_rate());
    return std::polar(1., glide_phase(delta, glide, following, distance, p.bin_spacing_hz(), p.iq_rate()));
}

// Keep the frequency and rotation tables separable. No per-sample
// trigonometry or per-schedule allocation in the simulation hot path.
inline std::complex<double> mfsk_rotation(int before, int after, std::size_t tone_samples, int quarters,
                                          bool following, unsigned distance) {
    const auto half = mfsk_transition_half(before, after, tone_samples, quarters);
    const int delta = after - before;
    if ((!delta && !quarters) || distance >= half) return {1., 0.};
    static const auto table = [] {
        using Row = std::array<std::complex<double>, mfsk_max_transition_samples>;
        struct Rotations { std::array<Row, 64> frequency; std::array<Row, 2> phase; };
        std::array<Rotations, 3> values{};
        for (unsigned k = 0; k < values.size(); ++k) {
            const unsigned radius = mfsk_transition_samples << k;
            const double width = 2. * radius;
            for (unsigned d = 0; d < radius; ++d) {
                const double u = (radius - d) / width;
                for (unsigned i = 0; i < values[k].frequency.size(); ++i)
                    values[k].frequency[i][d] = std::polar(1., 2. * std::numbers::pi * 2. * i * width / cell_samples *
                        glide_area(u));
                for (unsigned q = 1; q <= 2; ++q)
                    values[k].phase[q - 1][d] = std::polar(1., .5 * std::numbers::pi * q *
                        u * u * u * (10. + u * (6. * u - 15.)));
            }
        }
        return values;
    }();
    const auto& rotations = table[half / (2 * mfsk_transition_samples)];
    auto value = rotations.frequency[std::abs(delta) / 2][distance];
    if (delta < 0) value = std::conj(value);
    const int turn = shortest_turn(quarters);
    if (turn) {
        const auto phase = rotations.phase[std::abs(turn) - 1][distance];
        value *= (turn > 0) != following ? phase : std::conj(phase);
    }
    return value;
}

// Mean in-phase projection for independent neighbors and keyed phases.
// The 16 phase pairs give weights 4,4,4,2,2 to 0,+1,-1,+2,-2.
// Count the boundary once. Do not assume symmetric loss across the join.
inline double mfsk_glide_power(const Profile& profile) {
    if (!profile.coded_mfsk || !profile.smooth_tones()) return 1.;
    static const auto loss = [] {
        std::array<std::array<double, 3>, 6> values{};
        for (unsigned grid = 0; grid < values.size(); ++grid) {
            const int stride = grid == 5 ? 2 : 2 << (grid % 3);
            const int span = grid < 3 ? 128 : (grid == 3 || grid == 5) ? 32 : 64;
            const int count = span / stride;
            const int start = -first_bin - (grid < 3 ? 64 : grid == 5 ? 16 : 32);
            for (unsigned k = 0; k < values[grid].size(); ++k) {
                const auto n = 128u << k;
                double sum = 0.;
                for (int a = start; a < start + span; a += stride)
                    for (int b = start; b < start + span; b += stride)
                        for (int q = -2; q <= 2; ++q) {
                            const double weight = std::abs(q) == 2 ? .125 : .25;
                            const auto half = mfsk_transition_half(a,b,n,q);
                            for (unsigned d = 0; d < half; ++d) {
                                sum += weight * (1. - mfsk_rotation(a,b,n,q,true,d).real());
                                if (d) sum += weight * (1. - mfsk_rotation(a,b,n,q,false,d).real());
                            }
                        }
                values[grid][k] = sum / (count * count);
            }
        }
        return values;
    }();
    const auto n = profile.tone_samples();
    const auto grid = profile.position_stride() == 2 ? 0 : profile.position_stride() == 4 ? 1 : 2;
    const auto k = n >= mfsk_glide::long_samples ? 2 : n >= mfsk_glide::medium_samples ? 1 : 0;
    const auto loss_grid = profile.so131_narrow && grid == 0 ? 5u :
        grid + (profile.fm_compact || profile.so131_narrow ? 3u : 0u);
    const auto amplitude = 1. - loss[loss_grid][k] / n;
    return amplitude * amplitude;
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
