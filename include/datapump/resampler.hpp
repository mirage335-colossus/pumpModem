#pragma once
#include "datapump/types.hpp"
#include "datapump/capture_transport.hpp"
#include <memory>
#include <functional>
#include <span>

namespace datapump::audio {
enum class ResamplingBand { standard, wide_audio };
inline constexpr double wide_audio_passband_fraction = .45;

// Streaming rational-rate conversion. Samples keep their original timestamps;
// the finite stream has ceil(input_count * output_rate / input_rate) samples.
// A symmetric band-limited filter needs a short lookahead; stream boundaries are
// zero extended. Rates span64 Hz..120 MHz; multistage filtering bounds memory
// even when a low-bandwidth modem clock is far below an audio hardware clock.
// Neither latency nor memory grows with recording duration.
class Resampler {
public:
    struct Progress { std::size_t consumed=0, produced=0; };
    Resampler(std::uint32_t input_rate, std::uint32_t output_rate, bool adjustable=false,
        ResamplingBand band=ResamplingBand::standard);
    // Optional continuous presentation-clock correction. A positive correction
    // consumes logical PCM faster. Neither phase nor input history is reset.
    // Limits are fractions (100 ppm = .0001), with slew measured per second of
    // output. The fixed-rate default retains its exact integer timestamp path.
    void set_rate_correction(double correction, double maximum_slew_per_second);
    // Before the first process call only: align the first output to a fractional
    // input sample, and apply a rate measured during silent device preroll.
    void initialize_timing(double fractional_sample, double correction=0);
    // Optional final-output safety envelope, evaluated at the exact continuous
    // source coordinate AFTER interpolation. It never changes sample timing.
    // Applied only by the final stage; no callback for capture unless requested.
    void set_output_gain(std::function<double(long double)> gain);
    // Optional final hardware-rate composition after the output safety gain.
    // Receives payload PCM, continuous logical source seconds, and output rate.
    // Set before processing; multistage conversion invokes only at its output.
    void set_output_transform(std::function<float(float,long double,std::uint32_t)> transform);
    long double source_seconds() const noexcept;
    double rate_correction() const noexcept;
    // Original affine reference and actual generated-frame extrema. The map is
    // immutable; begin_timing_block only clears the observation summary.
    void observe_affine_timing(long double origin,double initial_rate);
    void begin_timing_block();
    struct TimingBlock {std::uint64_t frames=0;long double minimum=0,maximum=0;};
    TimingBlock timing_block() const noexcept;
    // Half support around the mapped source time, excluding buffering latency.
    static double source_support_seconds(std::uint32_t input_rate, std::uint32_t output_rate, bool adjustable,
        ResamplingBand band=ResamplingBand::standard);
    static constexpr double maximum_rate_correction = .001;
    double source_lookahead_seconds() const noexcept;
    // Repeat with the unconsumed input and a fresh output span. end=true marks
    // the final input; subsequently call with empty input to drain the filter.
    Progress process(std::span<const float> input, std::span<float> output, bool end=false);
    bool finished() const noexcept;
    std::size_t workspace_bytes() const noexcept;
    // Approximately flat passband; the transition rolls off before Nyquist.
    double passband_hz() const noexcept;
    // Read-only certificate of the actual stored interpolation kernels. G(f)
    // is normalized to an ideal tone at the ACTUAL mapped source coordinate,
    // not the nominal output calendar. The bounds hold for every table blend:
    // |G| <= K, |G-1| <= e0 on [low_hz,high_hz], and |dG/df| <= L globally.
    // For an input spectrum with RMS offset sigma, interpolation RMS error is
    // at most e0+L*sigma. This does not qualify a changing clock trajectory,
    // boundary zero extension, PCM quantization, or an attached output callback.
    // The default target frequency step is 2 Hz. The analytic remainder
    // follows the actual step, which may increase to keep all stages within
    // 10^9 coefficient terms. No input samples are processed.
    struct ResponseBound {
        bool bounded=false;
        double support_seconds=0;
        double l1_gain_bound=1;
        double ideal_error_bound=0;
        // Uniform sum |h(tap)|*|tap_source_time-mapped_source_time|.
        // Keep this absolute moment distinct from derivative bounds, which a
        // future implementation could tighten using signed cancellation.
        double absolute_lag_moment_seconds=0;
        double frequency_lipschitz_per_hz=0;
        double frequency_curvature_per_hz2=0;
        double frequency_grid_step_hz=0;
        double frequency_grid_remainder=0;
        double phase_interpolation_remainder=0;
        double arithmetic_allowance=0;
        std::uint64_t coefficient_terms=0,frequency_grid_points=0;
        std::size_t filter_taps=0,phase_rows=0,stages=0;
        std::string reason;
    };
    ResponseBound response_bound(double low_hz,double high_hz,double target_grid_step_hz=2.) const;
    // Immutable construction/history evidence, not rate_correction()==0.
    // An initially adjustable or ever transformed/enveloped converter remains
    // unknown, even after its current correction/callback returns to zero.
    CaptureTransportRecipe capture_transport() const noexcept;
private:
    static constexpr unsigned phases=256;
    std::uint32_t input_rate_, output_rate_;
    ResamplingBand band_;
    std::size_t radius_=0, taps_=0, head_=0, size_=0;
    std::uint64_t first_=0, received_=0, source_=0, produced_=0;
    std::uint32_t remainder_=0;
    std::function<double(long double)> output_gain_;
    std::function<float(float,long double,std::uint32_t)> output_transform_;
    bool ending_=false;
    bool adjustable_=false, started_=false,capture_nominal_unshifted_=true;
    double fraction_=0, correction_=0, target_correction_=0, correction_step_=0;
    double correction_roundoff_=0;
    bool observe_timing_=false;
    long double timing_origin_=0,timing_rate_=0,timing_min_=0,timing_max_=0;
    std::vector<float> ring_, coefficients_;
    // Factor large downsampling ratios into stages of at most four. All
    // intermediate rates are output_rate * 4^n, so nested finite-stream
    // rounding preserves the exact original source/output duration.
    std::unique_ptr<Resampler> first_stage_, last_stage_;
    std::vector<float> intermediate_;
    std::size_t intermediate_position_=0, intermediate_count_=0;
    Progress process_stages(std::span<const float> input,std::span<float> output,bool end);
    std::uint64_t final_count() const;
    float interpolate() const;
    void discard_history();
    ResponseBound response_bound_grid(double low_hz,double high_hz,std::uint64_t segments) const;
};
}
