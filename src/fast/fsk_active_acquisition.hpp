#pragma once

#include "fsk_active_geometry.hpp"

#include <complex>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>

namespace datapump::fast::fsk::active {

inline constexpr unsigned acquisition_analysis_rate=2000;

// A continuous capture-local 2 kHz analysis grid. Raw input consumption
// stops after the bundle that an observer declines, preserving coordinates
// and mixer phase when the next reader resumes the unused raw span.
class FskAnalysisStream {
public:
    using Observe=std::function<bool(std::uint64_t,std::complex<double>)>;

    explicit FskAnalysisStream(unsigned sample_rate,double center_hz=acoustic_center_hz);
    std::size_t consume(std::span<const float>,const Observe&,std::stop_token={});
    std::uint64_t raw_samples_consumed() const noexcept {return raw_count_;}
    std::uint64_t baseband_count() const noexcept {return ticks_;}

private:
    std::uint64_t next_boundary() const;
    unsigned rate_;
    double center_hz_;
    std::uint64_t raw_count_=0,ticks_=0,boundary_=0,previous_boundary_=0;
    std::complex<double> mixer_{1.},mixer_step_{},sum_{};
};

struct AcquisitionConfig {
    std::uint32_t sample_rate=48000;
    double delay_support_ms=24.;
    double carrier_half_span_hz=.5;
    double clock_bound_ppm=100.;
    unsigned tone_count=4;
    // Additional known preamble slots after the first full public word.
    // The receiver still references the first word's emitted epoch.
    unsigned following_symbols=0;
    double center_hz=acoustic_center_hz;
    // Radio nomination can tolerate unclassified apertures from diffuse
    // fades. Native startup confirmation still checks independent tones.
    bool binary_settling_with_gaps=false;
};

// Positive lowest-tone settling observation before the opening word. This
// is a frequency nomination, independent of later pilots and DATA. The
// sample ratio assumes frequency and clock move together in acoustic PCM.
// The time coordinates identify the earlier positive aperture, which can
// precede the short sample span supplied with the acquisition candidate.
struct StartupCarrierEstimate {
    double carrier_hz;
    double sample_ratio;
    double positive_coherence;
    std::uint64_t first_tick;
    std::uint64_t past_tick;
};

// Observed samples on the 2 kHz analysis grid. Coordinates are local
// capture ticks, with no assumption about when recording or transmission
// began. The support span is borrowed for the duration of the callback.
// The start range is an inclusive bounded proposal. The scalar timing and
// carrier suggestions do not exclude any other cell in that range and are
// not a timing certificate. A verifier has to check positive evidence
// independently, using complete channel and observation allowances.
struct AcquisitionCandidate {
    std::uint64_t hint_preamble_tick;
    std::uint64_t hint_public_tick;
    std::uint64_t first_support_tick;
    std::uint64_t public_first_min;
    std::uint64_t public_first_max;
    std::span<const std::complex<double>> support;
    double suggested_carrier_hz;
    double carrier_half_span_hz;
    double coarse_strength;
    double coarse_contrast;
    std::optional<StartupCarrierEstimate> startup_carrier;
};

struct AnalysisSupport {
    std::uint64_t first_tick;
    std::span<const std::complex<double>> samples;
};

// Positive startup proposal and external verification. Timing and strength
// measurements use only transmitted tone sequences. This component neither
// certifies DATA nor scores physical absence.
class PositiveFskAcquisition {
public:
    using Verify=std::function<bool(const AcquisitionCandidate&)>;

    PositiveFskAcquisition(AcquisitionConfig,Verify);
    ~PositiveFskAcquisition();
    PositiveFskAcquisition(PositiveFskAcquisition&&) noexcept;
    PositiveFskAcquisition& operator=(PositiveFskAcquisition&&) noexcept;
    PositiveFskAcquisition(const PositiveFskAcquisition&)=delete;
    PositiveFskAcquisition& operator=(const PositiveFskAcquisition&)=delete;

    // Stop after the verified proposal and report exactly the input consumed.
    // The caller can hand the unused part of this same block to tracking.
    std::size_t consume(std::span<const float>,std::stop_token={});
    // The entire retained sample span is contiguous through baseband_count()
    // at lock. It is stable across consume_tracking calls.
    std::optional<AnalysisSupport> retained_support() const noexcept;
    std::size_t consume_tracking(std::span<const float>,const FskAnalysisStream::Observe&,std::stop_token={});
    bool acquired() const noexcept;
    std::uint64_t raw_samples_consumed() const noexcept;
    std::uint64_t baseband_count() const noexcept;
    std::uint64_t proposals_tested() const noexcept;
    std::size_t workspace_bytes() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

struct TrackingRange {
    std::uint64_t lower;
    std::uint64_t upper;
};

struct PositivePilotConfig {
    unsigned maximum_path_ticks=48;
    double carrier_half_span_hz=.5;
    double suggested_carrier_hz=0.;
    double clock_bound_ppm=100.;
    // Absolute admission center expressed in the analysis grid's coordinates.
    double carrier_search_center_hz=0.;
    unsigned tone_count=4;
    double center_hz=acoustic_center_hz;
};

struct PositivePilotProposal {
    TrackingRange searched_starts;
    TrackingRange local_starts;
    // Apparent time of the nominated arrival. A stronger delayed path can
    // put this later than the upper bound on the first physical arrival.
    std::uint64_t hint_tick;
    double suggested_carrier_hz;
    double suggested_sample_ratio;
    double tone_strength;
    double tone_contrast;
    // Actually observed, common positive-word aperture scored for every
    // timing/causal hypothesis. Borrowed from the input samples.
    AnalysisSupport observed;
};

// Nominate a recurring active word over the complete carried start range
// and its causal path support. Only samples guaranteed to be in that word
// under every start/path hypothesis are eligible. Every witnessed local
// arrival contributes to local_starts. Neither this hull nor the carrier
// estimate authorizes independent timing exclusion or physical absence.
std::optional<PositivePilotProposal> propose_positive_pilot(AnalysisSupport observed,
    TrackingRange possible_starts,const PositivePilotConfig& = {},std::stop_token={});

// Nominate the local residual of already startup-derotated IQ from two
// adjacent, positively verified public words. Common steady multipath
// cancels at the repeated-word lag. Retain earlier frequency aliases and
// timing bounds independently; this point estimate is never a proof of
// absence. Prior-relative motion must stay within one quarter cycle per lag.
std::optional<double> recurring_carrier_hz(AnalysisSupport,TrackingRange previous,
    TrackingRange current,double clock_ppm,double previous_offset_hz,std::stop_token={});

// Predict a new bounded center family from the last independently verified
// range. Allowance grows with the actual elapsed nominal samples and the
// given possible path displacement. A positive nomination alone cannot
// narrow the last verified range.
std::optional<TrackingRange> positive_tracking_range(std::uint64_t lock_lower,std::uint64_t lock_upper,
    std::uint64_t elapsed_analysis_ticks,double declared_clock_ppm,std::uint64_t path_displacement_ticks);

}
