#pragma once

#include "blind-helper.hpp"
#include "replay.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace matrix_detector_mockup {

struct BlindReceiverConfig {
    BlindHelperConfig helper;
    BlindCompute compute{BlindCompute::Automatic};
    bool enable_helper_assistance{true};
    RadioCoverBand band{shared_radio_cover_band};
    std::uint64_t key{0xaa6218f2};
    std::uint64_t lowest_first_ordinal{};
    unsigned first_ordinal_hypotheses{8};
    double maximum_data_start_seconds{20.};
    double maximum_data_carrier_hz{18.75};
    double assumed_delay_seconds{.001};
    double assumed_diffuse_width_hz{.5};
    double cutoff_multiple{1.15};
};

struct BlindReceipt {
    std::size_t slot{};
    std::optional<std::uint64_t> ordinal;
    Decision decision{Decision::Unscored};
    int word{-1};
    double score_ratio{};
    std::size_t sample_ready{};
    bool completed{};
};

struct BlindReception {
    std::optional<BlindHelperAcquisition> helper;
    std::optional<double> data_onset_samples;
    std::size_t data_ready_sample{};
    std::optional<std::uint64_t> first_ordinal;
    std::vector<BlindReceipt> receipts;
    std::size_t ordinal_trials{};
    std::size_t pilot_apertures{};
    std::size_t assisted_trials{};
    std::optional<double> maximum_acquisition_score;
    double maximum_score_ratio{};
    double processing_seconds{};
};

// The receiver takes only measured composite IQ and local public settings.
// Capture exhaustion and failure to acquire are ordinary receiver outcomes.
bool receive_blind_fsk(std::span<const IqSample>, const BlindReceiverConfig&, BlindReception&,
                       Trace* display = nullptr, std::string* error = nullptr, ProcessingTelemetry* processing = nullptr);

bool simulate_blind_fsk(SimulationProfile, const SimulationSettings&, Trace&, std::string* error = nullptr,
                        ProcessingTelemetry* processing = nullptr);

} // namespace matrix_detector_mockup
