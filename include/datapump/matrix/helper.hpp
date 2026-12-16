#pragma once

#include "datapump/matrix/modem.hpp"

#include <optional>
#include <stop_token>

namespace datapump::matrix {

// Experimental guarded HF waveform. Powers are steady-carrier references
// relative to the unit mean-square DATA IQ of the Matrix simulator.
struct HelperTransmit {
    double lead_seconds = .64;
    double tail_seconds = 0;
    double high_pilot_to_data_db = 20;
    std::optional<double> auxiliary_to_data_db{0.0};

    void validate() const;
    std::size_t lead_samples() const;
    std::size_t tail_samples() const;
};

// The caller allocates and populates the complete baseband composite, with
// the designated DATA interval [data_start, data_end) and room on both sides
// for the Helper lead and tail. DATA and cover amplitudes are preserved.
void mix_helper(std::span<Sample> composite, const Profile&, std::size_t data_start,
                std::size_t data_end, const HelperTransmit&, std::stop_token = {});

// The sample clock starts at the beginning of the single Helper lead.
// Consecutive playback slabs have no end taper or repeated start ramp.
void mix_streaming_helper(std::span<Sample> composite, const Profile&, std::uint64_t first_sample,
                          const HelperTransmit&, std::stop_token = {});

inline constexpr double helper_high_audio_hz = 2800;
inline constexpr std::size_t helper_observation_samples = 2048;

struct HelperEstimate {
    double carrier_hz = 0;
    double pilot_disagreement_hz = 0;
    double low_contrast = 0;
    double high_contrast = 0;
};

// Examines the final 0.64 s of observed Matrix IQ. A returned fit is only a
// carrier hint. It conveys no DATA timing, ordinal, clock, or authentication.
std::optional<HelperEstimate> estimate_helper(std::span<const Sample> observed,
                                              float carrier_radius_hz, std::stop_token = {});

} // namespace datapump::matrix
