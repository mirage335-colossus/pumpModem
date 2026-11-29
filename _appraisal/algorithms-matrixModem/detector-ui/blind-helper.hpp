#pragma once

#include <complex>
#include <cstddef>
#include <optional>
#include <span>

namespace matrix_detector_mockup {

struct BlindHelperConfig {
    double maximum_carrier_hz{20.};
    double maximum_clock_ppm{300.};
};

struct BlindHelperAcquisition {
    // Reference for carrier and drift. This is a Helper edge only when
    // onset_observed is true. DATA timing is determined independently.
    double onset_samples{};
    double clock_ppm{};
    // Carrier offset at the reference, then drift per nominal capture second.
    double carrier_hz{};
    double drift_hz_per_s{};
    // Exclusive capture indices. Ready bounds all support used for the fit.
    // The monitor can continue observing the pair after that initial fit.
    std::size_t ready_sample{};
    std::size_t observations{};
    std::size_t track_end_sample{};
    // Differential pilot phase must support a constant rate before correcting it.
    bool clock_reliable{};
    // Median absolute differential-frequency spread expressed as ppm. A
    // channel phase slope can also bias the estimate without revealing itself here.
    double clock_scatter_ppm{};
    bool onset_observed{};
};

// The 3200 Hz complex input may begin before the Helper or during an ongoing
// transmission. The search uses both nominal pilots and the supplied error bounds.
// A positive clock estimate means more capture samples per waveform sample.
std::optional<BlindHelperAcquisition> acquire_blind_helper(
    std::span<const std::complex<float>> iq, const BlindHelperConfig& config = {});

} // namespace matrix_detector_mockup
