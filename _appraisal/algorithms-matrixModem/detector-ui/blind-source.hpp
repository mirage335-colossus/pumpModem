#pragma once

#include "noise-cover.hpp"
#include "radio-power.hpp"
#include "replay.hpp"

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace matrix_detector_mockup {

inline constexpr std::size_t blind_record_samples = 7 * sample_count;

enum class BlindEmission { Data, BeaconOnly, SinglePilot, Silent, PairOnly, DataWithoutHelper };

struct BlindInterferer {
    double frequency_hz{}; // Complex baseband receive frequency.
    double power_over_noise{}; // Relative to complex sample noise power, before clipping.
};

// Only the simulator/evaluator owns these values. A blind receive entry gets
// the capture's IQ and its independently declared radio/search profile.
struct BlindScenario {
    SimulationSettings channel = [] {
        SimulationSettings settings{};
        settings.block_energy_over_noise_db = 26.;
        settings.noise_variance_per_complex_sample = .02;
        return settings;
    }();
    RadioPowerSettings radio{.beacon = BeaconMode::WithFsk};
    std::uint64_t seed{}, key{0xaa6218f2}, first_ordinal{};
    std::array<int, 2> words{173, 347};
    double onset_samples{}; // DATA reference start in capture coordinates, before channel arrival error.
    BlindEmission emission{BlindEmission::Data};
    double helper_lead_seconds{.45}; // Bounded to one block and rounded to the transmitter sample grid.
    double adc_clip{}; // Individual I/Q rail amplitude. Zero selects the linear front end.
    double noise_correlation{}; // Stationary complex AR(1) coefficient. Zero gives white noise.
    std::optional<BlindInterferer> interferer;
};

struct BlindCapture {
    std::vector<IqSample> iq;
    double actual_onset_samples{}; // Direct-path DATA reference start with arrival and sample-clock errors.
    std::optional<double> helper_onset_samples; // Direct-path Helper schedule start, when enabled.
    double nominal_end_samples{}; // Direct-path nominal endpoint.
    double signal_end_samples{}; // Conservative endpoint including multipath and source interpolator support.
    std::size_t clip_count{}; // Complex samples with either rail clipped.
    RadioPowerPlan power;
    RadioCoverBand band{shared_radio_cover_band};
    bool helper_placement_ok{};
    double mean_mw{}, peak_mw{};
    std::optional<RadioDrivePlan> radio_drive;
    double high_pilot_mw{}, low_pilot_mw{}, auxiliary_mean_mw{};
};

bool render_blind_capture(const BlindScenario&, BlindCapture&, std::string* error = nullptr);

// The compiled Matrix transmitter and sampled waveform interpolator.
void render_blind_fsk_block(std::uint64_t ordinal, std::uint64_t key, int word,
                            std::span<IqSample>, const RadioCoverBand&);
std::complex<double> sample_blind_waveform(std::span<const IqSample>, double relative_sample);

} // namespace matrix_detector_mockup
