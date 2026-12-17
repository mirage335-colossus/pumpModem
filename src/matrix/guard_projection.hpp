#pragma once

#include "datapump/matrix/modem.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <span>

namespace datapump::matrix::detail {

// Orthonormal cubic complex envelopes for the known carrier regions.
template<unsigned N>
std::array<std::array<Sample, N>, 12> make_carrier_guard_basis(std::array<double, 3> cycles_per_sample) {
    std::array<std::array<Sample, N>, 12> rows{};
    std::array<std::array<std::complex<double>, N>, 12> precise{};
    unsigned used = 0;
    for (auto frequency : cycles_per_sample) for (unsigned degree = 0; degree < 4; ++degree) {
        auto& v = precise[used];
        for (unsigned i = 0; i < N; ++i)
            v[i] = std::pow((2. * i + 1 - N) / N, degree) *
                std::polar(1., 2 * std::numbers::pi * frequency * i);
        for (unsigned j = 0; j < used; ++j) {
            std::complex<double> projection{};
            for (unsigned i = 0; i < N; ++i) projection += v[i] * std::conj(precise[j][i]);
            for (unsigned i = 0; i < N; ++i) v[i] -= projection * precise[j][i];
        }
        double power = 0.;
        for (auto z : v) power += std::norm(z);
        const auto length = std::sqrt(power);
        for (unsigned i = 0; i < N; ++i) {
            v[i] /= length;
            rows[used][i] = Sample(v[i]);
        }
        ++used;
    }
    return rows;
}

// The 32 kHz short manual profiles use the same physical pilot spacing as
// the 8 kHz coded profile. Work on the receiver's normalized 3.2 kHz clock.
// Each look independently fits slowly varying complex pilot envelopes.
struct ManualGuardProjection {
    static constexpr unsigned n = cell_samples;
    using Row = std::array<Sample, n>;
    using Basis = std::array<Row, 12>;
    static constexpr unsigned probe_stride = 4, probe_size = n / probe_stride;
    using Guards = std::array<Row, 3>;

    static const Guards& guards() {
        static const auto result = [] {
            Guards rows{};
            constexpr std::array<double, 3> hz{-125., 125., 150.};
            for (unsigned j = 0; j < rows.size(); ++j)
                for (unsigned i = 0; i < n; ++i)
                    rows[j][i] = Sample(std::polar(1., 2 * std::numbers::pi * hz[j] * i / sample_rate));
            return rows;
        }();
        return result;
    }

    static const Basis& basis() {
        static const auto result = make_carrier_guard_basis<n>({-125. / sample_rate, 125. / sample_rate,
                                                                 150. / sample_rate});
        return result;
    }

    static bool supports(const Profile& p) {
        return !p.coded_mfsk && p.iq_rate() == 32000 && !p.long_tone_energy() &&
               !p.hopping && p.position_pool == PositionPool::hf_wide_352 &&
               // DATA and its timing margin fit clear of the retune. Each
               // 16 ms look estimates a fresh envelope, even within a word.
               (!p.fhss.enabled() || p.flat_offset() >= 2 * n);
    }

    static float strength(std::span<const Sample, n> samples) {
        double energy = 0., peak = 0.;
        for (unsigned i = 0; i < probe_size; ++i) energy += std::norm(samples[i * probe_stride]);
        if (!(energy > 0.) || !std::isfinite(energy)) return 0.f;
        for (const auto& guard : guards()) {
            Sample projection{};
            for (unsigned i = 0; i < probe_size; ++i)
                projection += samples[i * probe_stride] * std::conj(guard[i * probe_stride]);
            peak = std::max(peak, double(std::norm(projection)));
        }
        // A cheap screen avoids a full projection on ordinary DATA. The
        // full aperture always confirms the gate before any subtraction.
        if (32. * peak <= probe_size * energy) return 0.f;
        energy = peak = 0.;
        for (auto z : samples) energy += std::norm(z);
        for (const auto& guard : guards()) {
            Sample projection{};
            for (unsigned i = 0; i < n; ++i) projection += samples[i] * std::conj(guard[i]);
            peak = std::max(peak, double(std::norm(projection)));
        }
        // Match the coded receiver's smooth 1/16 to 1/8 guard-power gate.
        const auto fraction = std::clamp(16. * peak / (n * energy) - 1., 0., 1.);
        return float(fraction * fraction * (3. - 2. * fraction));
    }

    static void subtract(std::span<Sample, n> samples, float blend) {
        if (!(blend > 0.f)) return;
        for (const auto& row : basis()) {
            Sample projection{};
            for (unsigned i = 0; i < n; ++i) projection += samples[i] * std::conj(row[i]);
            for (unsigned i = 0; i < n; ++i) samples[i] -= blend * projection * row[i];
        }
    }
};

} // namespace datapump::matrix::detail
