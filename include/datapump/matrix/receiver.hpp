#pragma once

#include "datapump/matrix/modem.hpp"

#include <memory>
#include <optional>
#include <stop_token>
#include <string>

namespace datapump::matrix {

enum class Compute { automatic, cpu, gpu };
enum class Decision { data, quiet, uncertain, complete };

struct Search {
    std::uint64_t first_ordinal = 0;
    unsigned ordinal_count = 8;
    // Acquisition examines overlapping possible starts on consecutive input.
    // This bounds the initial menu of keyed addresses, including quiet blocks
    // before the next menu. Set to one for a scheduled comparison.
    float carrier_radius_hz = 18.75f;
    unsigned workers = 0; // 0 resolves once to 2 × effective logical capacity.
    Compute compute = Compute::automatic;
    bool keep_detector = true;
    // Also evaluate a triangular energy aperture as well as one-bin energy.
    bool spread = true;
    unsigned spread_bins = 1; // 6.25 Hz bins on each side of the trial center.
    float energy_cutoff = 6.7f;
    float coherent_cutoff = 20.f;
    bool helper_assistance = false; // Additional measured carrier hypothesis only.
    bool configured_start = false;
    // Experimental sample-grid phase search for one-cell tones and a
    // declared arrival window. Cost grows with carrier radius and duration.
    bool fine_phase_search = false;
    // Inclusive local start bound relative to the start of acquisition.
    std::optional<unsigned> acquisition_window_samples;
    // Include the negative and positive values as well as the zero
    // hypothesis. These are discrete trial settings, in received units.
    float clock_trial_ppm = 0;
    float drift_trial_hz_per_second = 0;
    // Optional locally declared two-ray covariance, independent of the
    // receiver's per-tone and coherent searches.
    std::optional<float> diffuse_covariance_hz;
    float covariance_delay_ms = 0;
    void validate() const;
};

struct DetectorRow {
    std::array<float, grid_positions> power_db{};
    std::array<float, grid_positions> evidence{};
    int position = -1;
    float raw_phase = 0;
    float corrected_phase = 0;
};

struct DetectorTrack {
    std::vector<DetectorRow> rows;
    std::uint64_t first_sample = 0;
    double carrier_hz = 0;
    double clock_ppm = 0, drift_hz_per_second = 0;
    float score = 0, cutoff = 0;
    unsigned coherent_window = 0;
    bool statistical = false;
    bool helper_aided = false;
};

struct Receipt {
    Decision decision = Decision::quiet;
    std::optional<std::uint16_t> payload;
    std::uint64_t ordinal = 0;
    std::uint64_t first_sample = 0;
    std::uint64_t score_first_sample = 0;
    std::uint64_t scored_through = 0;
    double carrier_hz = 0;
    double clock_ppm = 0, drift_hz_per_second = 0;
    float score = 0;
    float cutoff = 0;
    bool spread = false;
    unsigned coherent_window = 0; // 0 identifies an energy decision.
    bool statistical = false;
    bool helper_aided = false;
    int nominal_shift_hz = 0;
    std::vector<DetectorRow> detector;
    std::optional<DetectorTrack> alternate;
    // A bounded contiguous excerpt of observed IQ at the native sample rate.
    std::uint64_t scope_first_sample = 0;
    std::vector<Sample> scope_iq;
};

struct Work {
    std::uint64_t assignments = 0, units = 0;
    double last_seconds = 0, total_seconds = 0;
};

struct Processing {
    Work schedule, projection, cpu, gpu, coherent, statistical, timing, helper;
    unsigned workers = 1;
    std::string route = "CPU";
    std::string device, device_status;
    std::optional<std::array<std::uint8_t, 16>> device_uuid;
    std::uint64_t row_bytes = 0, map_bytes = 0, result_bytes = 0;
    double upload_seconds = 0, command_seconds = 0, readback_seconds = 0;
    double refine_seconds = 0, elapsed_seconds = 0;
    std::optional<double> process_cpu_percent;
    std::optional<float> energy_maximum, coherent_maximum, statistical_maximum;
    std::optional<double> helper_carrier_hz;
    std::uint64_t helper_observed_through = 0;
    std::uint64_t received = 0, scored_through = 0;
    std::uint64_t input_gaps = 0;
    bool acquisition_exhausted = false;
    // Latest bounded search snapshot for inspection only. It is never
    // returned as a public slot receipt or consumed by the decision rule.
    std::shared_ptr<const Receipt> acquisition_observation;
};

class Receiver {
public:
    Receiver(Profile, const Crypto&, Search = {});
    ~Receiver();
    Receiver(const Receiver&) = delete;
    Receiver& operator=(const Receiver&) = delete;

    // Ingest contiguous IQ with the Matrix grid translated around zero. Calls
    // release scored receipts in order. EOF never acts as quiet.
    std::vector<Receipt> push(std::span<const Sample>, std::stop_token = {});
    // A physical input discontinuity drops uncommitted support and any
    // pending quiet count. A subsequent complete DATA block can reacquire.
    void discontinuity();
    Processing processing() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::matrix
