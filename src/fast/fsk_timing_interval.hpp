#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace datapump::fast::detail {

// Absolute input-tick bounds at the named NOMINAL public reference tick.
// A qualified result below certifies only the stated arithmetic/reference law;
// it does not establish a physical diffuse-channel model or production coverage.
struct FskTimingInterval {
    long double lo=0,hi=0;
    std::uint64_t reference_tick=0;
};
struct FskTimingIntervalResult {
    bool qualified=false,empty=false;
    FskTimingInterval interval;
    std::string reason;
};

// clock_ppm is already converted to an input-relative Lipschitz bound, e.g.
// compatibility.clock_ppm. It is not converted a second time. Clock error may
// vary arbitrarily within that bound; no constant-rate fit is assumed.
FskTimingIntervalResult fsk_timing_predict(const FskTimingInterval&,
    std::uint64_t target_reference_tick,long double clock_ppm);
FskTimingIntervalResult fsk_timing_intersect(const FskTimingInterval&,
    const FskTimingInterval&);

inline constexpr std::uint64_t fsk_timing_max_decisions=201;
// Existing public proposal/CFO/timing Cartesian upper bound, before dedup.
inline constexpr std::size_t fsk_timing_max_cells=4096ULL*54*19;

enum class FskTimingScaleScope {
    independent_decisions,
    simultaneous_contiguous_intervals
};
struct FskTimingWhiteScale {
    bool qualified=false;
    std::string reason;
    long double sigma2_upper=0,lower_chi_square=0,h_upper=0;
    long double tail_alpha=0,per_decision_alpha=0;
    std::uint64_t sample_count=0,max_decisions=0;
    FskTimingScaleScope scope=FskTimingScaleScope::independent_decisions;
    std::uint64_t block_sample_count_upper=0,hypothesis_count_upper=0;
};

// Q is an outward UPPER bound on the sum of squares of sample_count IID real
// Gaussian N(0,sigma²) OFF samples, with the SAME variance as the scored word.
// Independence and whiteness without Gaussianity do not imply this law.
// No projector rank, trimming, sample-mean fit or filtering dof is substituted.
// The OFF vector must be independent of the score vector/selection under the
// declared reference law. Shared OFF receipts may be reused, but the caller
// must charge every possible scale decision in its predeclared <=32s block.
// Uses chi-square lower bound n-2*sqrt(n*log(max_decisions/tail_alpha)).
FskTimingWhiteScale fsk_timing_white_scale(long double squared_sum_upper,
    std::uint64_t sample_count,long double tail_alpha=.0025L,
    std::uint64_t max_decisions=fsk_timing_max_decisions);

// One simultaneous Gaussian reference event for ALL contiguous integer-sample
// intervals in a PREDETERMINED block of at most N=block_sample_count_upper
// samples. Charges H=(N+1)^2 once, h=log(H/tail_alpha), with no additional 201
// factor. The block's raw noise is IID N(0,sigma²); each queried OFF sum has
// zero signal mean and that same variance as the scored vector. As above,
// independence/whiteness alone is insufficient. Q remains an outward upper.
// The same event covers adaptive interval selection and repeated scale
// queries WITHIN THAT BLOCK; independent selection is not required. Choosing a
// block adaptively, crossing its boundary, changing its variance, or reusing the
// receipt for another block needs a separate caller-level probability argument.
// Caller binds the block identity and verifies every queried interval belongs
// to it; this math helper receives only N and cannot check those identities.
// per_decision_alpha here means the allocated tail per interval in that family.
FskTimingWhiteScale fsk_timing_simultaneous_white_scale(long double squared_sum_upper,
    std::uint64_t sample_count,std::uint64_t block_sample_count_upper,
    long double tail_alpha=.0025L);

struct FskTimingWhiteEnergyUpper {
    bool qualified=false;
    std::string reason;
    long double sigma2_upper=0,energy_upper=0,chi_square_upper=0,h_upper=0;
    long double tail_alpha=0,per_interval_alpha=0;
    std::uint64_t sample_count=0,block_sample_count_upper=0,hypothesis_count_upper=0;
};

// A separate simultaneous upper-energy event for IID Gaussian N(0,sigma²)
// raw OFF samples, conditional on the supplied sigma2_upper >= sigma²:
// sigma2_upper*(n+2*sqrt(n*h)+2*h), h=log((N+1)^2/tail_alpha).
// Every queried interval (short edge or whole gap) must lie in the SAME
// predetermined block of at most N samples. The caller pins its identity and
// verifies N<=33*Fs for the operating timing use. H covers all contiguous
// integer intervals, so no extra factor for lengths, queries or 201 decisions
// is charged. The event permits adaptive queries/reuse within that block.
// Sigma's scale-event budget is SEPARATE and must be added by a union bound;
// independence between calibration and the queried OFF interval is not needed
// if both simultaneous events apply to that fixed block. No Gaussian law,
// block identity or scale validity follows merely from finite numeric inputs.
// This is timing evidence only: it NEVER supplies physical-quiet evidence.
FskTimingWhiteEnergyUpper fsk_timing_simultaneous_white_energy_upper(
    long double sigma2_upper,std::uint64_t sample_count,
    std::uint64_t block_sample_count_upper,long double tail_alpha=.0025L);

// Exact chi-square(2) upper tail for fixed real quadrature subspaces (rank
// at most 2). The caller counts every predetermined length, frequency and
// start in the pinned white-Gaussian block, including unqueried choices.
std::optional<long double> fsk_timing_white_quadrature_upper(long double sigma2_upper,
    std::uint64_t hypothesis_count_upper,long double tail_alpha);

struct FskTimingScoreCell {
    long double lo=0,hi=0; // Absolute input ticks at the supplied reference.
    // Lower bound at the cell's fixed representative, and an upper bound on
    // every continuous parameter in the cell, in raw projection-energy units.
    long double score_lower=0,score_upper=0;
};
struct FskTimingWhiteHull {
    bool qualified=false;
    std::string reason;
    FskTimingInterval interval;
    long double best_score_lower=0,score_gap_upper=0;
    long double standardized_gap_upper=0,h_upper=0;
    long double model_gap_energy=0,tail_alpha=0,per_comparison_alpha=0;
    std::size_t hypothesis_count=0,survivor_count=0;
    std::uint64_t max_decisions=0,hypothesis_count_upper=0;
    unsigned projection_rank=0;
};

// Gaussian reference: y=s+n, n~N(0,sigma² I), and the fixed true continuous
// rank-r real orthogonal projector P has Ps=s before bounded model discrepancy.
// Every candidate uses that SAME observation vector and equal rank. Each cell j
// has a fixed representative P_j: L_j<=y'P_j y and U_j>=sup_theta y'P_theta y
// over its continuous cell. L_j need not lower-bound EVERY score in the cell.
// The finite union compares every fixed representative against the fixed true
// P. For the cell containing truth, U_j>=y'P y, so max L_j-U_j obeys that union.
// hypothesis_count_upper=0 uses cells.size(); otherwise it bounds the ENTIRE
// predeclared representative family, including possible adaptively selected
// points not supplied in this span. It must be >=cells.size(). A mere upper
// bound on the number of queried data-dependent points is insufficient; the
// fixed containing family and the true cell's inclusion need caller proof.
// All surviving supplied cells contribute to the hull; no argmax collapse.
// Conditional on the caller's explicit signal/model allowance, the white-law
// threshold is sigma2_upper*(2*sqrt(2*rank*h)+2*h)+model_gap_energy,
// h=log(H*max_decisions/tail_alpha). The separate provisional model budget
// .005 per <=32s block requires an EXTERNAL receipt; this function never
// derives it from finite model_gap_energy, mean retention or a channel label.
// model_gap_energy must bound the COMPLETE score-gap contamination, including
// signal/noise cross terms. A residual norm squared alone is not this bound.
// The comparison split (.005 model/.0025 scale/.0025 score) is not a production
// reliability promise. Successive/adaptively selected laws need caller proof.
// Adding the separate .0025 OFF-energy event makes that four-event allocation
// .0125, not .01. Callers must explicitly sum every event actually used or
// predeclare a different split; this helper does not silently reallocate it.
// Constant helper storage; caller owns and charges its bounded cell span.
FskTimingWhiteHull fsk_timing_white_hull(std::span<const FskTimingScoreCell>,
    unsigned projection_rank,const FskTimingWhiteScale&,long double model_gap_energy,
    std::uint64_t reference_tick,long double tail_alpha=.0025L,
    std::uint64_t max_decisions=fsk_timing_max_decisions,
    std::uint64_t hypothesis_count_upper=0);

} // namespace datapump::fast::detail
