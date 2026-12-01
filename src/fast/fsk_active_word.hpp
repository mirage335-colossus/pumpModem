#pragma once

#include "fsk_active_geometry.hpp"

#include <array>
#include <complex>
#include <cstddef>
#include <span>
#include <vector>

namespace datapump::fast::fsk::active {

using Sample = std::complex<double>;

inline constexpr std::size_t pilot_word_size=28;
inline constexpr std::size_t maximum_fitted_word_size=48;
inline constexpr unsigned word_holdouts = 3;
inline constexpr unsigned maximum_word_memory = 4;
inline constexpr double required_multiple = 4.;

struct WordGeometry {
    unsigned memory{}, tone_count{};
    std::size_t rank{}, training_slots{}, holdout_slots{}, branch_count{};
    std::vector<unsigned> tones,context;
    std::vector<double> amplification;
    // Parameter-major left inverse of the integer pilot design, with an
    // independently evaluated outward bound on its inverse residual.
    std::vector<long double> weights;
    long double weight_l1_upper{},weight_correction_bound{};
};

struct FittedWord {
    std::size_t samples_per_symbol{};
    // Complete phase-normalized received slots, indexed by previous tone
    // labels (oldest first in the selected tone radix) followed by the current tone.
    std::vector<Sample> templates;
    std::vector<double> holdout_residual_l2;
    double train_residual_l2{}, roundoff_l2{};
};

WordGeometry make_geometry(std::span<const unsigned> tones, unsigned memory,
                           unsigned holdout_slots = word_holdouts, unsigned tone_count = 4);

// Each observation is a complete slot. The caller aligns the samples and
// removes the nominal CPFSK boundary phase and candidate CFO. The first
// `memory` slots can overlap unknown DATA and are excluded. The additive
// model allows arbitrary dense causal response over that memory with fixed
// coefficients. Clock, gain, path variation, and sample errors belong in
// externally justified disturbance bounds.
FittedWord fit_word(const WordGeometry&, std::span<const Sample> captured, std::size_t samples_per_symbol);
std::span<const Sample> branch(const FittedWord&, std::size_t context);

struct PredictionCertificate {
    // Per context. Includes training uncertainty, arithmetic and supplied
    // variation. Current DATA observation uncertainty is additional.
    std::vector<double> radius_l2;
    bool training_consistent{}, holdouts_consistent{};
    bool same_history_separated{}, all_histories_separated{};
    double minimum_same_history_l2{}, minimum_all_histories_l2{};
    double minimum_same_history_ratio{}, minimum_all_histories_ratio{};
};

// Conditional deterministic four-times-disturbance test. Training error is a
// joint L2 budget over fitted slots, including variation within the fit.
// Holdout and DATA errors are per observed slot, with `variation_l2` the
// additional change each response may have relative to the fitted model.
// Residuals are consistency checks. They supply no noise scale, support
// bound, timing proof, or physical completion evidence on their own.
PredictionCertificate certify_word(const WordGeometry&, const FittedWord&, double training_error_l2,
    double holdout_noise_l2, double data_noise_l2, double variation_l2);

} // namespace datapump::fast::fsk::active
