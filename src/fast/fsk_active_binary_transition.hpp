#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

namespace datapump::fast::fsk::active::calibration {

struct BinaryCalibrationGrid {
    long double first_pilot_tick{};
    long double samples_per_symbol{};
    std::uint32_t sample_rate{};
};

struct BinaryTransitionFit {
    BinaryCalibrationGrid grid;
    unsigned memory{}, samples_per_slot{}, fitted_slots{};
    std::vector<double> coefficients;
    double training_residual_l2{};
    std::array<double,3> holdout_residual_l2{},holdout_prediction_factors{};
    // Multiply by a separate, valid joint training disturbance L2 bound
    // on the aligned mesh. Then add bounds for phase, interpolation,
    // transfer motion, and the raw-to-probe mapping used by the caller.
    double signed_prediction_factor{}, legal_prediction_factor{};
};

// Borrowed real PCM uses absolute native ticks. The grid leads the physical
// onset and includes every retained causal path before the fit rows start.
// Source signal history before the known word never enters training.
std::optional<BinaryTransitionFit> fit_binary_transition(std::span<const float> pcm,std::uint64_t pcm_first,
    BinaryCalibrationGrid grid,unsigned memory,std::stop_token={});

// Output is raw real PCM on the native grid, including any halo needed by
// the same centered filter applied to the measured DATA veto. No terminal
// samples are fitted here. The initial transmitter crossfade, preterminal
// pilot ring, and the broadband marker are outside this model.
bool predict_binary_marker(const BinaryTransitionFit&,std::span<float> output,std::uint64_t first,
    std::int64_t first_terminal_slot,std::stop_token={});
// The whole requested interpolation halo stays in the known public word.
// Useful for projecting independent holdout errors in the terminal norm.
bool predict_binary_public(const BinaryTransitionFit&,std::span<float> output,std::uint64_t first,
    std::stop_token={});

}
