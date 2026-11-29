#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace datapump::fast::detail {

// Gram blocks of the eight actual normalized public-sync quadratic scores.
// Repeated tones are folded with sqrt(multiplicity). The operator error bounds
// cover finite-kernel assembly and factorization of the stored inverse Gram.
struct FskQuietGramBlock {
    std::size_t dimension=0;
    std::vector<double> values;
    double operator_error_bound=0;
};
struct FskQuietGram {
    std::array<FskQuietGramBlock,2> blocks; // Centered cosine and sine blocks.
    double numerator_norm_upper=1;
    double denominator_scale_lower=1;
};
struct FskQuietThresholdOptions {
    // A smaller diagnostic budget may fail closed; it cannot change a cutoff.
    unsigned jacobi_sweep_limit=32;
};
struct FskQuietThreshold {
    bool bounded=false;
    std::string reason;
    double ratio_cutoff=0;
    double white_tail_upper=1;
    double eigenvalue_error_bound=0;
    double numerator_norm_upper=1;
    double denominator_scale_lower=1;
    std::size_t reference_dimension=0;
    std::size_t jacobi_sweeps=0,jacobi_rotations=0,tail_evaluations=0;
    std::size_t workspace_bytes_upper=0;
    std::vector<double> denominator_eigenvalues_lower;
};

// Fixed public experiment: two groups, eight sync symbols per group, eight
// prior OFF cores, and a one-percent white-noise false-presence reference tail.
// This is not a colored-noise CFAR rule or a false-completion probability.
// The caller caches the immutable result for its actual projection geometry.
FskQuietThreshold fsk_quiet_threshold(const FskQuietGram&,unsigned projection_rank,
    FskQuietThresholdOptions={});

struct FskQuietTailBound {
    bool bounded=false;
    double upper=1;
};
// Pure quadratic-form calculation used by the threshold and its appraisal.
// N ~ chi-square(16*rank), R=(1/4)*sum(lambda_j*chi-square(8)).
// Positive lower eigenvalue bounds give a conservative upper tail for N/R.
FskQuietTailBound fsk_quiet_white_tail_upper(std::span<const double> eigenvalues_lower,
    unsigned projection_rank,double ratio);

struct FskReferenceAlarmBounds {
    bool bounded=false;
    std::string reason;
    double lower_ratio=0,upper_ratio=0;
    double per_tail_budget=0;
    double lower_tail_squared_upper=1,upper_tail_squared_upper=1;
    double raw_lower_tail_squared_upper=1,raw_upper_tail_squared_upper=1;
    double eigenvalue_error_bound=0;
    std::size_t maximum_checks_per_nominal_public_hour=0,raw_core_count=0;
    std::size_t reference_dimension=0,jacobi_sweeps=0,jacobi_rotations=0;
    std::size_t chernoff_evaluations=0,workspace_bytes_upper=0;
};

// A separate reference-change alarm, not the two-group quiet decision above.
// X is the current OFF core's sum of all eight public sync-position scores;
// Y is the arithmetic mean of that same sum over eight prior OFF cores.
// Under stationary white noise with fixed geometry, each spectral tail and
// each unchanged raw-power tail (.5,2) receives 1e-3/(4*maximum_checks).
// The union budget concerns one NOMINAL PUBLIC-CALENDAR hour. No independence
// between successive alarms is required; adaptive/colored laws remain outside
// this reference calculation. The caller supplies its public calendar bound
// and caches the result for the actual acquired geometry.
FskReferenceAlarmBounds fsk_reference_alarm_bounds(const FskQuietGram&,
    std::size_t maximum_checks_per_nominal_public_hour,std::size_t raw_core_count,
    FskQuietThresholdOptions={});

} // namespace datapump::fast::detail
