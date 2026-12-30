#pragma once

#include "datapump/matrix/receiver.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>

namespace datapump::matrix::detail {

// A fixed calendar can use the scheduled quarter-turns when the declared
// oscillator and path remain coherent over a whole singleton word. The
// ordinary power score remains available on every eligible word.
struct MfskPhase {
    static constexpr unsigned max_tones = 256;
    static constexpr unsigned angles = 16;

    static bool eligible(const Profile& p, const Search& s) {
        const double seconds = p.max_word_samples() / p.iq_rate_hz();
        return p.coded_mfsk && p.mfsk_looks >= 2 && p.mfsk_looks <= Profile::mfsk_regular_looks &&
            p.tone_count() <= max_tones && p.mfsk_layout_count() == 1 && p.mfsk_interleave_depth() == 1 &&
            !p.fhss.enabled() && !p.guarded_hops() && !p.satellite_channel && !p.so131_narrow &&
            s.configured_start && s.mfsk_coherent_symbol && !s.spread && s.mfsk_windows() == 1 &&
            !s.helper_assistance && !s.satellite_carrier_tracking && !s.clock_trial_ppm &&
            !s.carrier_slew_hz_per_second && !s.wide_offset_guard_hz &&
            s.mfsk_section_phase_rad_sqrt_s && *s.mfsk_section_phase_rad_sqrt_s * std::sqrt(seconds) <= .2 &&
            s.mfsk_section_slew_hz_per_second * seconds * seconds <= .125 &&
            (s.carrier_radius_hz + s.mfsk_section_doppler_hz) * seconds <= .125;
    }

    struct Result { unsigned word = 0; float score = 0; std::size_t work = 0; };

    static std::complex<double> rotate(std::complex<double> z, unsigned quarters) {
        switch (quarters & 3) {
        case 0: return z;
        case 1: return {z.imag(), -z.real()};
        case 2: return -z;
        default: return {-z.imag(), z.real()};
        }
    }

    template<class Rows>
    static Result score(const MfskCode& code, unsigned positions, float cutoff, const Rows& row) {
        const auto n = code.tones.size();
        if (!positions || positions > 64 || n < symbols || n > max_tones || code.layout_width != 1)
            return {};
        std::array<std::array<std::complex<double>,64>,symbols> sums{};
        std::array<double,max_tones> scales{};
        unsigned active = 0;
        for (unsigned t=0; t<n; ++t) {
            const auto& tone = code.tones[t];
            const auto& values = row(tone);
            double power = 0;
            for (unsigned i=0; i<positions; ++i) power += std::norm(values[i]);
            if (!(power > 0)) continue;
            // A physical row supplies its own scale, independent of the
            // candidate word, keyed position map and scheduled phase.
            const double gain = scales[t] = std::sqrt(positions / power);
            ++active;
            auto& sum = sums[tone.symbol];
            for (unsigned i=0; i<positions; ++i)
                sum[i] += rotate(std::complex<double>(values[tone.position[i]]) * gain,
                                 tone.phase_quarters);
        }
        if (!active) return {};
        std::array<std::complex<double>,words> totals{};
        unsigned winner = 0;
        for (unsigned w=0; w<words; ++w) {
            for (unsigned i=0; i<symbols; ++i) totals[w] += sums[i][code.labels[i][w]];
            if (std::norm(totals[w]) > std::norm(totals[winner])) winner = w;
        }
        unsigned direction = 0;
        double projection = 0;
        for (unsigned a=0; a<angles; ++a) {
            const auto axis = std::polar(1., -2*std::numbers::pi*a/angles);
            const auto value = (totals[winner] * axis).real();
            if (value > projection) { projection = value; direction = a; }
        }
        const auto axis = std::polar(1., -2*std::numbers::pi*direction/angles);
        // The tilt uses only public geometry and cutoff. Every physical
        // position and all four independent keyed phases enter the null
        // distribution. A finite direction menu covers unknown common
        // phase and is charged together with the complete word alphabet.
        const double tilt = cutoff / std::sqrt(.5 * active);
        double log_mgf = 0;
        for (unsigned t=0; t<n; ++t) {
            if (!scales[t]) continue;
            const auto& values = row(code.tones[t]);
            double peak = 0;
            for (unsigned i=0; i<positions; ++i) {
                const auto z = std::complex<double>(values[i]) * (scales[t] * axis);
                peak = std::max({peak, std::abs(z.real()), std::abs(z.imag())});
            }
            double sum = 0;
            for (unsigned i=0; i<positions; ++i) {
                const auto z = std::complex<double>(values[i]) * (scales[t] * axis);
                for (double x : {z.real(), -z.real(), z.imag(), -z.imag()})
                    sum += std::exp(tilt * (x-peak));
            }
            log_mgf += tilt*peak + std::log(sum/(4*positions));
        }
        const double exponent = tilt*projection - log_mgf - std::log(double(words*angles));
        // Other coherent scorers also report one unit per word scored.
        return {winner, float(std::sqrt(2 * std::max(0., exponent))), words};
    }
};

} // namespace datapump::matrix::detail
