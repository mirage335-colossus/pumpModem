#pragma once

#include "fsk_active_binary_transition.hpp"
#include "fsk_active_word.hpp"

namespace datapump::fast::fsk::active {

// The extra closing word is independently excited and stays off the
// recurring DATA calendar. At the expected continuation phase its last
// twelve tones all differ from the mandatory next public word.
inline constexpr std::array<unsigned,28> quaternary_closing_word{
    2,2,2,2,1,1,2,2,0,1,1,2,3,2,2,1,2,1,1,2,1,1,1,3,0,3,3,0,
};
inline constexpr unsigned quaternary_closing_pilot_slots=public_word.size()+quaternary_closing_word.size();
inline constexpr unsigned quaternary_transition_memory=8;

namespace calibration {

struct QuaternaryTransitionFit {
    BinaryCalibrationGrid grid;
    unsigned samples_per_slot{}, fitted_slots{};
    std::vector<double> coefficients;
    double training_residual_l2{};
    std::array<double,word_holdouts> holdout_residual_l2{},holdout_prediction_factors{};
    // Multiply by an independent joint disturbance bound on the aligned
    // fit rows. Resampling, unknown transfer variation and coordinate
    // uncertainty remain separate terms in the native comparison.
    double signed_prediction_factor{}, legal_prediction_factor{};
    double normal_inverse_defect_upper{};
    double fit_prediction_roundoff_l2_upper{};
};

// The maximum absolute row sum of the eight-point interpolator is 381/256.
// On the admitted mesh at most nine output rows use each input sample,
// with every individual weight at most one. The corresponding L2 operator
// norm is bounded by sqrt(9 * 381/256), which is less than 3.661.
inline constexpr double quaternary_interpolation_row_gain=381./256.;
inline constexpr double quaternary_interpolation_l2_upper=3.661;

// Fit the current recurring word followed by the extra closing word.
// The first eight slots may contain preword DATA and the final three
// slots are withheld. All coordinates are absolute native PCM samples.
std::optional<QuaternaryTransitionFit> fit_quaternary_transition(std::span<const float> pcm,
    std::uint64_t pcm_first,BinaryCalibrationGrid grid,std::stop_token={});

// These write raw real PCM including the caller's centered-filter halo.
// An opposite-sign real Walsh product (+1,-1,-1,+1) is the transmitted
// signed marker. Its initial transmitter crossfade, closing-word ring
// and broadband component remain independent of this prediction.
bool predict_quaternary_marker(const QuaternaryTransitionFit&,std::span<float> output,std::uint64_t first,
    std::int64_t first_terminal_slot,std::stop_token={});
bool predict_quaternary_public(const QuaternaryTransitionFit&,std::span<float> output,std::uint64_t first,
    std::stop_token={});
// Hypothesize the regular legal continuation anchored to the original
// calendar. This does not admit any particular received timing cell.
bool predict_quaternary_guard(const QuaternaryTransitionFit&,std::span<float> output,std::uint64_t first,
    std::int64_t guard_relative_slot,std::stop_token={});

} // namespace calibration
} // namespace datapump::fast::fsk::active
