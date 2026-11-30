#pragma once
#include "datapump/fast/channel_assumptions.hpp"
#include "datapump/fast/profile.hpp"
#include "fsk_quiet_threshold.hpp"
#include "fsk_schedule.hpp"
#include <array>
#include <complex>
#include <cstddef>
#include <span>
#include <optional>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

namespace datapump::fast::detail {
class SsbWorkPool;
struct FskReceiveGeometry {
    std::uint32_t sample_rate=0;
    bool unconverted_input=false;
    bool operator==(const FskReceiveGeometry&) const=default;
};
// A public-geometry engineering certificate. It concerns expected bucket
// energy under arbitrary diffuse Doppler spectra with the declared second
// moment. It is neither a BER bound nor permission to score physical absence.
// Competing energy is the bound for any single wrong-tone projection.
struct FskCompatibility {
    bool admitted=false;
    std::string reason;
    // Prevent accidental reuse with another mode or local sample geometry.
    Channel channel=Channel::wire;
    std::uint32_t sample_rate=0;
    std::uint32_t wire_sample_rate=0;
    bool unconverted_input=false;
    unsigned fsk_tones=0;
    double fsk_spacing_hz=0,carrier_hz=0;
    unsigned bucket_half_width=0,bins_per_tone=1,projection_rank=2;
    std::size_t full_count=0,core_first=0,core_count=0,guard_samples=0;
    double core_seconds=0,timing_base_seconds=0,timing_error_seconds=0;
    std::uint32_t minimum_hardware_rate=0;
    std::uint32_t requested_hardware_rate=0;
    // Remote playback is constrained only by the identity-bound PUBLIC floor;
    // a locally raised capture floor cannot narrow that remote route set.
    std::uint32_t transmit_hardware_rate_floor=0,geometry_hardware_rate_floor=0;
    std::uint64_t native_filter_halo_samples=0;
    std::size_t transmit_boundary_samples=0;
    double transmit_ramp_support_seconds=0;
    double input_support_seconds=0,input_perturbation_rms=0;
    double input_filter_gain_upper=1,input_filter_lipschitz_per_hz=0;
    double input_filter_error_upper=0,input_filter_post_support_seconds=0;
    double input_filter_absolute_lag_moment_seconds=0;
    double gaussian_filter_perturbation_rms=0,rounding_perturbation_rms=0;
    double stationary_filter_perturbation_rms=0,clock_core_perturbation_rms=0,clock_lag_perturbation_rms=0;
    double clock_warp_hz=0,warped_correct_energy_lower=0,warped_competing_energy_upper=0;
    double stationary_correct_energy_lower_before_phase=0,stationary_competing_energy_upper_before_phase=0;
    // Covariance bounds for the SAME ideal Gaussian reference used by Auto's
    // engineering screen, normalized by unfiltered expected core energy N/2.
    // These are not laws for the stored finite-arithmetic receiver scores.
    double gaussian_input_covariance_eigenvalue_upper=1;
    double gaussian_reference_covariance_eigenvalue_upper=1;
    double ideal_correct_energy_lower=0,ideal_competing_energy_upper=0;
    double total_perturbation_energy_upper=0;
    double clock_ppm=0,requested_clock_ppm=0,common_frequency_hz=0;
    double delay_ms=0,doppler_hz=0,phase_variance_rate=0,residual_frequency_hz=0;
    double correct_energy_lower=0,retained_energy_lower=0,competing_energy_upper=0;
    double correct_energy_before_phase=0,phase_error_energy=0;
    double correct_energy_lower_before_phase=0,phase_perturbation_energy_upper=0;
    double competing_energy_upper_before_phase=0;
    // Complete-bank operator bound, including real-input negative images.
    double bank_operator_upper=0;
    // This DATA aperture has a separately certified quiet projection.
    bool clock_tracked_data=false;
};
// Prefer the largest independently certified timing reserve. The existing
// combined bank stays preferred when admitted. With larger clock uncertainty
// the receiver can certify separate DATA and quiet apertures.
inline constexpr std::array<double,5> fsk_timing_base_candidates{
    fsk::symbol_period/8,7*fsk::symbol_period/64,
    fsk::symbol_period/16,fsk::symbol_period/32,fsk::symbol_period/256};
// Four-tone spacing needs a more conservative finite-window timing reserve
// to retain a full core over the public HF Common spread bound. Two-tone
// geometry deliberately keeps its existing candidate order and ceiling.
inline constexpr std::array<double,10> fsk_four_tone_timing_base_candidates{
    21*fsk::symbol_period/128,5*fsk::symbol_period/32,
    19*fsk::symbol_period/128,9*fsk::symbol_period/64,
    17*fsk::symbol_period/128,fsk::symbol_period/8,
    7*fsk::symbol_period/64,fsk::symbol_period/16,
    fsk::symbol_period/32,fsk::symbol_period/256};
inline constexpr double fsk_bucket_bin_hz=6.25;
FskCompatibility fsk_compatibility(const Profile&,const ChannelAssumptions&);
// Explicit combined-bank calculation for prospective timing reserves.
// This overload never selects a reserve or changes waveform geometry.
// Require finite 0 <= timing_base_seconds < T/2.
FskCompatibility fsk_compatibility(const Profile&,const ChannelAssumptions&,double timing_base_seconds);
// Wire Fs remains peer identity and TX/source geometry. The descriptor supplies
// an exact local working rate; unconverted input has no application RX filter.
// Raw input requires an explicit actual rate in44100..192000. Numerical
// projectors receive a private processing-profile copy at receipt.sample_rate;
// codecs and remote TX calculations always retain the original wire profile.
FskCompatibility fsk_compatibility(const Profile& wire,const ChannelAssumptions&,FskReceiveGeometry);
FskCompatibility fsk_compatibility(const Profile& wire,const ChannelAssumptions&,FskReceiveGeometry,
                                 double timing_base_seconds);
std::optional<FskCompatibility> fsk_clock_holdover_quiet(const Profile& wire,
    const ChannelAssumptions&,const FskCompatibility& data);
// A receive-only, same-frequency-bank candidate for a direct acoustic
// declaration contradicted by the observed OFF timing. The candidate
// meets the physical energy and synchronous work bounds. The receiver
// must qualify timing and quiet from incoming samples to use it.
std::optional<FskCompatibility> fsk_acoustic_echo_recovery(const Profile& wire,
    const ChannelAssumptions&,const FskCompatibility& nominal);
// The 10 ms recovery uses separate projected apertures. The DATA bank keeps
// pairwise tone separation and covers the measured timing interval at more
// than one alignment if necessary. The quiet bank retains wanted energy over
// a wider timing interval for OFF/noise and presence scoring only.
std::optional<FskCompatibility> fsk_acoustic_echo_tiled_data(const Profile& wire,
    const ChannelAssumptions&,const FskCompatibility& nominal);
std::optional<FskCompatibility> fsk_acoustic_echo_wide_quiet(const Profile& wire,
    const ChannelAssumptions&,const FskCompatibility& nominal);
// The 16 ms four-tone candidate is receive-only. A finite DATA projection
// with positive expected separation is usable only when the current noise
// reference and every covering tile resolve the same bit. The independent
// quiet bank retains wanted energy and cannot supply DATA signs.
std::optional<FskCompatibility> fsk_acoustic_echo_resolved_data(const Profile& wire,
    const ChannelAssumptions&,const FskCompatibility& nominal);
std::optional<FskCompatibility> fsk_acoustic_echo_resolved_quiet(const Profile& wire,
    const ChannelAssumptions&,const FskCompatibility& nominal);
// Shared configured-waveform reference for Auto and generic waveform checks.
// Uses unconverted input at the identity-bound WIRE rate, irrespective of the
// eventual local device. Clears only the local hardware-rate hint. This is
// never an actual-input receipt: the input boundary must recertify its exact
// geometry and enforce the original local hint before accepting samples.
FskCompatibility fsk_waveform_reference(const Profile& wire,const ChannelAssumptions&);
// Conservative supported-service policy, SEPARATE from physical compatibility.
// One initial fine-acquisition proposal neighborhood retains every hypothesis.
// The48k-reference ceiling is an engineering support limit, not a universal
// CPU theorem. Broad30MHz RF searches exceed the supported synchronous class.
inline constexpr std::uint64_t fsk_initial_work_limit=1ULL<<17;
inline constexpr std::uint32_t fsk_initial_work_reference_rate=48000;
// Weight raw tone-bin/fine-pair count by working Fs and public query width.
// Actual runtime counts use this SAME rule before constructing search plans.
std::uint64_t fsk_initial_reference_work_units(std::uint64_t raw_tone_bin_pairs,std::uint32_t working_rate,unsigned tones);
void validate_fsk_initial_work(std::uint64_t raw_tone_bin_pairs,std::uint32_t working_rate,unsigned tones);
struct FskOperationalWork {
    bool admitted=false;
    std::string reason;
    std::uint64_t timing_hypotheses_upper=0,frequency_hypotheses_upper=0;
    std::uint64_t fine_pairs_upper=0,tone_bin_pair_evaluations_upper=0;
    std::uint64_t reference_work_units_upper=0;
    std::size_t transform_size=0;
    double fft_bin_hz=0;
};
FskOperationalWork fsk_operational_work(const Profile& wire,const FskCompatibility&);
void validate_fsk_minimum_reference_work(const Profile& wire,const ChannelAssumptions&);
void validate_fsk_operational_work(const Profile& wire,const FskCompatibility&);
// Shared FSK-only evidence boundary in C/N0. It does not establish sensitivity
// below or above the supported point. Unknown live/manual SNR is not measured
// or fabricated by these helpers; callers invoke them only with known settings.
double fsk_supported_cn0_floor_db_hz() noexcept;
void validate_fsk_supported_cn0(double cn0_db_hz);
void validate_fsk_supported_expected_snr(double expected_snr_db,double reference_bandwidth_hz);
// This is the selected compatible native-device floor, including response
// coupling. It may be higher than the elementary tone/passband floor.
std::uint32_t fsk_minimum_hardware_rate(const Profile&,const ChannelAssumptions&);

// Shared bounded coefficient recipe for retained and productive-prefix timing
// scores. The coordinate is relative, never an unbounded absolute epoch:
// |relative_centered_tick| <= 33*Fs and |frequency_hz| <= .45*Fs.
std::complex<double> fsk_bounded_rotation(std::uint32_t sample_rate,double frequency_hz,
                                        double relative_centered_tick);
// Uniform absolute error of EACH returned real/imaginary coefficient.
double fsk_bounded_rotation_coefficient_error_upper() noexcept;
// Tighter component error for ONLY the one-tick step returned by
// fsk_bounded_rotation(Fs,frequency,1). Never use for a general center phase.
double fsk_bounded_step_coefficient_error_upper();
// Uniform complex-norm (and hence each-component) error after at most steps
// ordinary FP64 complex multiplies from exact(1,0), using that one-tick step.
// Requires round-to-nearest, standard finite arithmetic and steps<=33*Fs.
// This does not include a dot product, prefix sum, or a separate phase seed.
double fsk_bounded_recurrence_coefficient_error_upper(std::uint32_t sample_rate,std::size_t steps);
// Sufficient ideal-reference energy fraction, retaining the existing rank-one
// bound whenever a two-eigenvalue certificate is unavailable or weaker.
// Phase/rounding Markov and noise-family budgets remain caller-owned.
double fsk_reference_signal_fraction(const FskCompatibility&,double signal_tail);

// Exact finite real-sample projectors used by the operating receiver. The
// centered window makes cosine/sine cross blocks zero; a selected wide bucket
// uses complete b-by-b cosine and sine blocks, up to real rank eighteen.
class FskProjectionBank {
public:
    FskProjectionBank(const Profile&,const FskCompatibility&,double common_offset_hz=0);
    std::size_t tones() const noexcept {return buckets_.size();}
    std::size_t bins_per_tone() const noexcept {return bins_;}
    std::size_t core_count() const noexcept {return count_;}
    unsigned rank() const noexcept {return static_cast<unsigned>(2*bins_);}
    std::span<const double> frequencies_hz(std::size_t tone) const;
    // Correlations are sums against cos/sin at sample times centered on the
    // core midpoint. The result is the squared norm of the real projection.
    double score(std::size_t tone,std::span<const double> cosine,
                 std::span<const double> sine) const;
    double score(std::size_t tone,std::span<const std::complex<double>>) const;
    std::optional<double> score_tone(std::span<const float> full_window,std::size_t tone,
                                     std::stop_token stop={}) const;
    std::optional<std::vector<double>> score(std::span<const float> full_window,
        std::stop_token stop={},SsbWorkPool* workers=nullptr) const;
    // Lazy acquired-bank calculation, never part of a CFO proposal. The eight
    // public sync tone indices include repetitions; returned blocks describe
    // the actual stored inverse scores with explicit finite-operator errors.
    FskQuietGram projector_sum_gram(std::span<const unsigned> sync_tones) const;
    std::size_t workspace_bytes() const noexcept;
private:
    struct Bucket {std::vector<double> frequencies,cosine_inverse,sine_inverse;};
    std::vector<Bucket> buckets_;
    std::size_t bins_=0,count_=0,full_count_=0,core_first_=0;
    double sample_rate_=0;
};

// Acquisition/tracking primitive only. Public full-symbol windows retain the
// canonical ON/OFF amplitude ramp and use the SAME weight for every tone.
// DATA and physical-null scoring continue through FskProjectionBank above.
class FskTimingBank {
public:
    FskTimingBank(const Profile&,const FskCompatibility&,std::size_t actual_symbol_sample_count,
                  bool ramp_up,bool ramp_down,double common_offset_hz=0);
    std::size_t sample_count() const noexcept {return count_;}
    std::uint32_t sample_rate() const noexcept {return static_cast<std::uint32_t>(sample_rate_);}
    std::size_t tones() const noexcept {return buckets_.size();}
    std::size_t bins_per_tone() const noexcept {return bins_;}
    unsigned rank() const noexcept {return static_cast<unsigned>(2*bins_);}
    std::span<const double> frequencies_hz(std::size_t tone) const;
    std::span<const double> amplitude_weights() const noexcept;
    // RAW weighted cos/sin sums, using the SAME full real stored quadratic
    // operator as score_tone. Caller owns coefficient/dot/prefix error bounds.
    double score_correlations(std::size_t tone,std::span<const double> cosine,
                              std::span<const double> sine) const;
    // Physical normalization2/N is included. Covers stored symmetric inverse
    // and the ideal finite weighted trigonometric Gram inverse.
    double inverse_operator_norm_upper(std::size_t tone) const;
    // |ideal-basis stored score - exact ideal projection| <= bound*||input||².
    // Gram/inverse error ONLY: excludes oscillator, dot and score arithmetic,
    // and does not certify the legacy std::polar raw-score implementation.
    double gram_projector_error_upper(std::size_t tone) const;
    std::optional<double> score_tone(std::span<const float>,std::size_t tone,
                                     std::stop_token stop={}) const;
    std::optional<std::vector<double>> score(std::span<const float>,
        std::stop_token stop={},SsbWorkPool* workers=nullptr) const;
    std::size_t workspace_bytes() const noexcept;
    std::size_t owned_workspace_bytes() const noexcept;
    std::size_t shared_weights_workspace_bytes() const noexcept;
    const void* shared_weights_identity() const noexcept {return weights_.get();}
    static std::size_t owned_workspace_upper_bound(const Profile&,const FskCompatibility&);
    static std::size_t shared_weights_upper_bound(std::uint32_t,std::size_t);
    static std::size_t construction_workspace_upper_bound(const FskCompatibility&) noexcept;
private:
    friend class FskTimingProjector;
    struct Weights;
    struct Bucket {
        std::vector<double> frequencies,inverse;
        double inverse_operator_norm_upper=0,gram_projector_error_upper=0;
    };
    static std::shared_ptr<const Weights> make_weights(std::uint32_t,std::size_t,bool,bool);
    std::optional<double> score_tone_unchecked(std::span<const float>,std::size_t,std::stop_token) const;
    std::shared_ptr<const Weights> weights_;
    std::vector<Bucket> buckets_;
    std::size_t count_=0,bins_=0;
    double sample_rate_=0;
};

// One public tone on an explicitly retained subset of its actual symbol.
// Input is ONLY [retained_first,retained_past); unobserved following DATA is
// neither allocated nor filled. Singular clipped geometries throw Error.
class FskTimingProjector {
public:
    FskTimingProjector(const Profile&,const FskCompatibility&,std::size_t actual_symbol_sample_count,
        bool ramp_up,bool ramp_down,std::size_t tone,std::size_t retained_first,
        std::size_t retained_past,double common_offset_hz=0,
        const FskTimingProjector* weights_owner=nullptr);
    // An optional owner shares ONLY immutable canonical ramp values, after
    // exact Fs/count/up/down validation. The new projector retains its own
    // shared ownership; the original owner may then be destroyed. Frequencies,
    // Gram, inverse and retained indices are never inherited from that owner.
    std::optional<double> score(std::span<const float> retained_window,std::stop_token stop={}) const;
    std::span<const double> frequencies_hz() const noexcept {return frequencies_;}
    // RAW, unnormalized sums against the weighted cos/sin columns. Prefix
    // construction/subtraction/phase-rotation errors belong to the caller.
    double score_correlations(std::span<const double> cosine,std::span<const double> sine) const;
    // Covers both stored symmetric score inverse and exact physical Gram
    // inverse: the factor 2/retained_count is ALREADY included.
    double inverse_operator_norm_upper() const noexcept {return inverse_operator_norm_upper_;}
    std::size_t sample_count() const noexcept {return count_;}
    std::size_t retained_first() const noexcept {return first_;}
    std::size_t retained_past() const noexcept {return past_;}
    std::size_t retained_count() const noexcept {return past_-first_;}
    unsigned rank() const noexcept {return static_cast<unsigned>(2*bins_);}
    double condition_upper() const noexcept {return condition_upper_;}
    // Absolute score error <= this value times input squared norm, relative
    // to the exact finite weighted trigonometric projector. Includes the
    // stored inverse, oscillator coefficients and finite score arithmetic.
    double projector_error_upper() const noexcept {return projector_error_upper_;}
    std::size_t workspace_bytes() const noexcept;
    std::size_t owned_workspace_bytes() const noexcept;
    std::size_t shared_weights_workspace_bytes() const noexcept;
    const void* shared_weights_identity() const noexcept {return weights_.get();}
    static std::size_t owned_workspace_upper_bound(const Profile&,const FskCompatibility&);
    static std::size_t shared_weights_upper_bound(std::uint32_t,std::size_t);
    static std::size_t construction_workspace_upper_bound(const FskCompatibility&) noexcept;
private:
    std::shared_ptr<const FskTimingBank::Weights> weights_;
    std::vector<double> frequencies_,inverse_;
    std::size_t count_=0,first_=0,past_=0,bins_=0;
    double sample_rate_=0,condition_upper_=0,projector_error_upper_=0,inverse_operator_norm_upper_=0;
};
} // namespace datapump::fast::detail
