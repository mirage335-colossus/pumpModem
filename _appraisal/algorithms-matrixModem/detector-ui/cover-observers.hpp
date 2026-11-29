#pragma once

#include <complex>
#include <string>
#include <span>

namespace matrix_detector_mockup {

struct CoverSpectrum {
    // Central 99% of measured Welch power, using equal lower/upper tails.
    double occupied_99_hz{};
    // Largest single Welch bin outside +/-1400 Hz, relative to the mean
    // in-band bin power inside +/-1100 Hz. This is an engineering comparison,
    // not a regulatory emissions measurement.
    double peak_oob_db{};
    bool pass_2800_26{};
};

struct CoverObserverPoint {
    // Integrated signal waveform energy / complex-sample AWGN variance.
    double block_e_over_n0_db{};
    // Independent paired signal/noise draws at this point.
    unsigned trials{};
    unsigned energy_reference_hits{};
    unsigned energy_cover_hits{};
    unsigned tone_reference_hits{};
    unsigned tone_cover_hits{};
    // Paired change in blind per-slot in-band floor estimate after excluding
    // each slot's strongest bin. This is not a psychoacoustic measure.
    double mean_floor_rise_db{};
    // Mean per-slot dB visibility: strongest in-band bin vs the mean of all
    // other in-band bins. This is a tone-to-cover proxy, not perception.
    double tone_prominence_reference_db{};
    double tone_prominence_cover_db{};
};

struct CoverObservers {
    CoverSpectrum reference_spectrum;
    CoverSpectrum covered_spectrum;
    double configured_block_e_over_n0_db{};
    double strong_block_e_over_n0_db{62.0};
    unsigned calibration_streams{127};
    unsigned quiet_holdout_streams{128};
    unsigned observer_exposure_samples{32768};
    unsigned tone_slots{64};
    double energy_threshold{};
    double tone_threshold{};
    unsigned energy_null_hits{};
    unsigned tone_null_hits{};
    CoverObserverPoint configured;
    CoverObserverPoint strong;
    std::string method;
};

// Compares the first 10.24 seconds (64 nominal 512-sample slots at 3200 Hz)
// for observer scores and the entire paired spans for Welch diagnostics.
// Quiet thresholds are maxima of 127 calibration streams; the 128 independent
// quiet streams are reported as holdout false-alarm counts. Active reference
// and covered samples use common AWGN within each pair. No key or acoustic,
// RF, human-perception, or field-observer model is used.
bool measure_cover_observers(std::span<const std::complex<float>> reference,
                             std::span<const std::complex<float>> cover_combined,
                             double configured_block_e_over_n0_db,
                             CoverObservers& result,
                             std::string* error = nullptr);

} // namespace matrix_detector_mockup
