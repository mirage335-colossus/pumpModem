#pragma once
#include "datapump/types.hpp"
#include "datapump/capture_transport.hpp"
#include "datapump/utc_timing.hpp"
#include "datapump/audio_provider_timing.hpp"
#include "datapump/background_noise.hpp"
#include "datapump/continuous_clock.hpp"
#include "datapump/resampler.hpp"
#include <span>
#include <stop_token>
#include <functional>
#include <cmath>
#include <optional>
#include <memory>
namespace datapump::audio {
namespace detail {class EntropyCaptureOwner;}
struct Device {std::string id,description;};
std::vector<Device> devices();
// Largest combined digital playback and capture FIR half support, in logical
// PCM rows. Endpoints may negotiate different native rates independently.
// A nonzero minimum selects the same native-rate candidate set as Options;
// zero preserves the unrestricted bound. Callers must enforce any chosen floor.
std::uint64_t native_roundtrip_filter_halo_samples(std::uint32_t logical_rate,
    std::uint32_t minimum_hardware_rate=0,ResamplingBand band=ResamplingBand::standard);
// Independent endpoint floors; a local capture floor must not implicitly
// restrict the remote transmitter's permitted hardware rates.
std::uint64_t native_roundtrip_filter_halo_samples(std::uint32_t logical_rate,
    std::uint32_t tx_minimum_hardware_rate,std::uint32_t rx_minimum_hardware_rate,
    ResamplingBand band=ResamplingBand::standard);
// An optional hardware capture control owned by the open input stream.
// Call from a control worker. Nullopt indicates that control is unavailable
// or has been relinquished. A write returns the actual quantized gain.
class CaptureGain {
public:
    virtual ~CaptureGain()=default;
    virtual std::optional<double> gain_db()=0;
    virtual std::optional<double> set_gain_db(double target)=0;
    // Clipping can precede the ordinary volume control. Providers with a
    // verified input boost stage can use it to reduce this overload.
    virtual std::optional<double> reduce_overload_db(double target) {return set_gain_db(target);}
    // Possible PCM magnitude of an upstream clip after the provider's
    // capture attenuation. Consumers must still verify a clipping rail.
    virtual std::optional<double> attenuated_clip_level() {return {};}
    // Nominal unity at the ordinary capture volume, on the combined gain
    // scale if the provider also controls a preceding input stage.
    virtual std::optional<double> capture_unity_gain_db() {return {};}
    // Maximum calibrated gain of the ordinary capture volume on the same
    // combined scale. The preceding input stage stays at its current gain.
    virtual std::optional<double> capture_maximum_gain_db() {return {};}
    // A confirmed weak opening can use a mapped input boost if ordinary
    // capture volume has reached its ceiling. The boost must fit the limit.
    virtual std::optional<double> raise_acquisition_gain_db(double target,double) {return set_gain_db(target);}
    // Try the next hardware step without exceeding the receiver's allowed
    // level change. Unqualified or coarser hardware leaves the gain steady.
    virtual std::optional<double> step_fine_gain_db(int,double) {return gain_db();}
};
// Modem callbacks and supplied/returned PCM use logical_rate. The sound card
// may run at another supported rate; conversion is automatic and bounded.
// usable_passband_hz describes the converter's flat passband, not a promise
// about a particular microphone/speaker or recoverable energy above Nyquist.
struct StreamFormat {
    std::uint32_t logical_rate=0, hardware_rate=0;
    double usable_passband_hz=0;
    // Conservative converter/table and PCM-buffer workspace; duration does not
    // affect this number. Excludes device-driver and callback-owned memory.
    std::size_t workspace_bytes=0;
    TimingQuality timing_quality=TimingQuality::unavailable;
    double timing_uncertainty_seconds=0;
    // Capture only, published from the actual converter before its first PCM.
    // Playback and unsupported providers retain unknown. Any capture gap
    // revokes this witness until a fresh capture/format constructs a new map.
    CaptureTransportRecipe capture_transport={};
    // Hardware layout is zero when a provider cannot report it. The modem's
    // logical PCM remains mono; selected_capture_channel records its index in
    // an interleaved hardware capture stream when known.
    std::uint32_t hardware_channels=0, logical_channels=1;
    std::optional<std::uint32_t> selected_capture_channel;
    // Capture-only provider guarantee: the PCM callback may wait for receiver
    // capacity without losing or replacing samples. The provider must own and
    // bound pending input, include its memory in workspace_bytes, preserve
    // sample dates and ordering, and honor cancellation. Physical-device
    // providers leave this false: blocking their callback risks an input gap.
    // Publish before the first PCM callback and keep fixed for that capture.
    bool capture_callback_may_block=false;
    // Optional finite-duplex provider contract. The consumer supplies an
    // exclusive logical capture-frame endpoint derived from its locally
    // configured transmit calendar and receive geometry. Return only after
    // the physical capture owner has accepted that endpoint within its own
    // byte/frame limit; throw on refusal, cancellation or a stale stream.
    // The endpoint ends input, never establishes receiver completion.
    std::function<void(std::uint64_t,std::stop_token)> capture_stop_at={};
    std::weak_ptr<CaptureGain> capture_gain={};
    // Capture PCM still in the device, provider or conversion filter can
    // straddle a gain write. Report its conservative duration for comparisons,
    // or nullopt if a gain-capable provider cannot bound its buffered PCM.
    std::optional<double> capture_gain_buffer_seconds=0.;
};
using StreamFormatCallback = std::function<void(const StreamFormat&)>;
enum class ChannelMode { left_mono, right_mono, stereo };
enum class AudioOutputSampleFormat { S16, Float32 };
struct BackgroundNoiseReport {
    bool enabled = false;
    std::uint32_t sample_rate_hz = 0;
    AudioOutputSampleFormat sample_format = AudioOutputSampleFormat::S16;
    std::uint64_t active_samples = 0;
    double expected_variance = 0;
    double measured_mean = 0;
    double measured_variance = 0;
    double peak = 0;
};
// Applied only at the final hardware PCM boundary, after rate conversion.
// Unity gain preserves the original conversion exactly; capture is not scaled.
// Optional read-only capture observation before resampling. The borrowed PCM
// is the selected mono input at provider rate (channel zero for a multichannel
// native stream), independently of the modem clock. It is not interleaved raw
// device PCM and does not change receiver samples.
// Keep this callback bounded; it cannot consume samples or finish reception.
using CaptureMonitor = std::function<void(std::span<const float>,std::uint32_t)>;
// Exact mono signed-16 PCM at providers that expose native S16 frames. This
// observation runs before float conversion and resampling. Other providers
// leave it unused.
using CaptureMonitorS16 = std::function<void(std::span<const std::int16_t>,std::uint32_t)>;
// Exact coordinates used by the native converter for the immediately following
// logical PCM callback. Offsets are relative to an integer native-frame origin
// so multi-day coordinates do not discard fractional timing in a large double.
// The borrowed offsets have exactly one entry per PCM sample and expire when
// the callback returns. A real capture discontinuity starts a new coordinate
// segment under the existing explicit discontinuity contract.
struct CaptureSampleMap {
    std::uint64_t first_output_frame=0, source_frame_origin=0;
    std::uint32_t native_rate=0;
    std::span<const double> source_frame_offsets;
};
// Report known or uncertain loss of capture continuity before any later PCM.
// A recoverable device interruption is not observed silence. Never flush the
// old resampler tail into the next continuous segment. Without an observer,
// capture fails on such a gap: a flat recording cannot represent lost time.
using CaptureDiscontinuity = std::function<void()>;
// Report a recovered output underrun/suspend gap. Its duration is unknown;
// recovery does not make transmitted PCM continuous. An observer may throw to
// stop the source. Timed output never recovers/replays and fails before this.
using PlaybackDiscontinuity = std::function<void(const std::string&)>;
// Preflight outcome, reported before scheduling or requesting private PCM.
// Accepted estimated timing remains an engineering assumption, not certification.
struct TimingStatus {
    bool following_system_clock=false;
    double requested_error_seconds=0;
    double modeled_uncertainty_seconds=0;
    std::string reason;
};
enum class CaptureRateMode { logical, native };
struct Options {
    double transmit_gain=1.0;
    bool exclusive=false;
    // Explicit local speaker monitoring for a virtual station. Accepted only
    // by playback with the system default or an enumerated safe ALSA output.
    bool virtual_monitor=false;
    CaptureMonitor capture_monitor={};
    CaptureMonitorS16 capture_monitor_s16={};
    CaptureDiscontinuity capture_discontinuity={};
    // Internal, unforgeable ownership token for the short keyfile input capture.
    // A normal capture leaves this empty. It does not grant a source of entropy.
    std::shared_ptr<const detail::EntropyCaptureOwner> entropy_capture_owner;
    std::function<void(const CaptureSampleMap&)> capture_sample_map={};
    // Follow adjusted system seconds without changing the logical PCM/cipher
    // sequence. A provider must report its timing quality separately; estimated
    // timestamps never authorize a GPS-only narrow acquisition window; an
    // explicitly assumed backend/propagation allowance remains necessary.
    bool follow_system_clock=false;
    // Explicit best-effort full-PCM discipline, separate from the strict
    // affine/scheduled policy above. Repeated UTC steps and continuous device
    // drift steer one stateful resampler; historical phase correction has no
    // lifetime budget. Timing remains estimated, and adjustable capture has
    // no fixed/white-noise transport witness. The observer is mandatory.
    std::optional<ContinuousClockOptions> continuous_clock;
    std::function<void(const ClockDisciplineReport&)> continuous_clock_report={};
    // Residual UTC presentation-error radius, after compensating known queued
    // audio (half the GUI/CLI total Audio error lag interval). It cannot reduce a provider's reported uncertainty.
    // Zero is a valid requested hard bound, but native audio cannot establish
    // it. Visible pre-source fallback or strict failure retains actual error.
    double maximum_utc_error_seconds=.03;
    // Optional fixed presentation offset from the immutable cryptographic epoch.
    // GUI/CLI Audio error A uses offset=A/2 and maximum error=A/2, bounding
    // actual lag to [0,A]. This never advances the logical source coordinate.
    double presentation_lag_seconds=0;
    double maximum_timing_slew_per_second=1e-5;
    // Zero requests timestamped scheduling only. A nonzero domain bounds the
    // entire software source-rate correction admitted by the receiver bank.
    // Native PipeWire estimates an initial correction during public silence,
    // clipping it and every subsequent correction to this absolute domain.
    // The original affine baseline never resets. A noisy fit must not inject
    // an uncovered device-clock error; hardware still must match its model.
    // Neither fit nor EstimatedDeviceTiming is GPSDO metrology.
    double maximum_timing_rate_correction=0;
    // Maximum remaining logical duration after a protected stop. Independent
    // of final message/noise length. The backend adds prefetch/filter/queue
    // allowance; the affine reference itself NEVER has a resettable horizon.
    double timing_stop_duration_seconds=0;
    // Absolute logical PCM endpoint, including committed suppression/shaping.
    // Playback-thread only; unknown/open-ended sources may return nullopt.
    // Once known it may only decrease, never below already supplied PCM. This
    // caps runtime frontiers near drain; it does not alter rate preparation.
    std::function<std::optional<std::uint64_t>()> timing_source_end={};
    // Opt-in engineering model for generic native timestamps. Quality remains
    // estimated; the caller must cover maximum_timing_rate_correction in its
    // receiver bank. Preparation emits only silence until its protected-stop horizon
    // is supported, and remains cancellable.
    std::optional<EstimatedDeviceTiming> estimated_timing;
    // Provider integration seam for a device with an independently validated
    // frame clock. The returned frame is an observed device position, not the
    // supplied accepted/read count. Absence uses the native driver estimator.
    // This is not a GUI accuracy override; a caller must establish the claimed
    // quality and continuity (including analog/radio latency where relevant).
    std::function<FrameTimestamp(std::uint64_t,bool)> frame_timestamp={};
    // Ordinary playback is allowed when UTC preflight cannot satisfy the
    // selected allowance. An observer is mandatory so this cannot be silent.
    // Fallback never occurs after source scheduling/private generation begins.
    bool allow_timing_fallback=false;
    std::function<void(const TimingStatus&)> timing_status={};
    // First output sample's UTC coordinate after capture rate conversion.
    std::function<void(const TimePrediction&)> capture_timing={};
    PlaybackDiscontinuity playback_discontinuity={};
    // Final-rate amplitude safety mask. Logical source seconds include the
    // actual resampler clock correction; timestamp/source coordinates are not
    // reset at blocks or source stop. Used for FHSS zeros after FIR ringing.
    std::function<double(long double)> playback_output_gain={};
    // Anticipated loss of UTC headroom, while protection still fits. Called
    // once before further source generation; abrupt discontinuities still abort.
    std::function<void(const std::string&)> timing_protected_stop={};
    // The source's independent final cover, included in timing_stop_duration
    // and timing_source_end. Native playback forecasts strict payload timing
    // only through the last committed valid pulse; every cover/output block
    // still passes the original UTC/affine/FHSS checks. Zero preserves the
    // generic diagnostic full-tail forecast. This never shortens emitted PCM.
    double timing_independent_cover_seconds=0;
    // Permit bounded graph reports and forward removal of expired queued PCM
    // on a same-clock native PipeWire interruption. Original time/address maps
    // must validate after repair; no replay or history reset. Budget the entire
    // affected interval, including ramps and uncertainty. This is an operational limit,
    // including bounded confirmation of counter-free presentation dates; it is
    // not proof of downstream erasure length or detector sensitivity. Zero is
    // strict. Reports use timing_status; no source/timestamp state is restarted.
    double reported_xrun_budget_seconds=0;
    double reported_xrun_window_seconds=0;
    // Optional declared continuous ADC/DAC rate envelope, independent of the
    // transport, queues, timestamp radii and bounded software-event policy.
    // Native providers retain estimated quality. A declaration is checked for
    // consistency; it is not a measurement or hardware discipline command.
    // Absence preserves the generic diagnostic timing envelope.
    std::optional<ClockTimingPolicy> clock_timing={};
    // Independently date existing capture samples without enabling UTC rate
    // steering or qualifying maximum_utc_error_seconds. The fixed converter,
    // PCM and full provider uncertainty are unchanged, even for Audio error=0.
    // Capture timestamps may therefore exceed the requested Audio allowance;
    // they are evidence, not permission to prune to that smaller allowance.
    // Unsupported providers continue ordinary capture with unavailable format
    // quality and no dated callbacks. Loss of published timing calls the
    // capture_discontinuity observer before any later undated/new-generation
    // PCM; without that observer capture stops. An explicit timestamp provider
    // stays undated after device recovery until a new capture call establishes
    // its stream-coordinate binding. Playback ignores this request.
    bool request_capture_timing=false;
    // Optional hardware-rate composition, after playback_output_gain and before
    // transmit_gain/channel mapping. Receives payload PCM, continuous logical
    // source seconds (including clock correction), and the hardware sample rate.
    // It cannot change source timing or extend playback beyond its source end.
    std::function<float(float,long double,std::uint32_t)> playback_output_transform={};
    // Optional provider-clock floor for playback and capture. Zero preserves
    // the existing candidate ordering; a nonzero floor excludes slower device
    // formats without changing logical PCM, symbol timing, or callback rates.
    // Providers with an already configured clock reject an insufficient rate.
    std::uint32_t minimum_hardware_rate=0;
    // A fresh cryptographic source is created per playback/transmission, after
    // final-rate composition and before provider-specific sample delivery.
    // Relative-watt reference_mean_square is already expressed at final DAC
    // gain/headroom; the output stage does not infer or rescale it.
    background_noise::Config background_noise{};
    std::function<void(const BackgroundNoiseReport&)> background_noise_report={};
    // Native capture delivers the selected mono hardware samples unchanged;
    // its operating callback and StreamFormat.logical_rate use hardware_rate.
    // CaptureMonitor remains a separate observer. Playback ignores this mode.
    CaptureRateMode capture_rate_mode=CaptureRateMode::logical;
    // Zero leaves the native provider rate uncapped. Both bounds apply before
    // opening a candidate; an already configured host rejects an invalid rate.
    std::uint32_t maximum_hardware_rate=0;
    // The wider anti-alias filter is for locally qualified cable transports.
    // Same-rate PCM bypasses conversion in either fixed-rate mode.
    ResamplingBand resampling_band=ResamplingBand::standard;
    // Opt-in for exclusive capture. Providers without a suitable input
    // control publish an empty capability and continue ordinary capture.
    bool request_capture_gain=false;
    // Fast's dated playback permits 48 kHz source PCM on a 44.1 kHz device.
    // A sub-frame start adjustment still counts against the UTC error budget.
    bool allow_timed_44100_playback=false;
    // Fast commits UTC for the waveform origin. A provider may qualify that
    // scheduled start without offering subsequent UTC steering.
    bool allow_start_only_timing=false;
    // Accept estimated UTC from a browser host with dated capture packets.
    // The estimate is independent of native provider-clock admission.
    bool request_host_capture_timing=false;
    // Local key feedback requests small playback quanta. Actual device and
    // mixer latency depend on the selected route. No effect on capture.
    bool interactive_playback=false;
    // Capture remains one logical PCM stream. Right selects input 1 on
    // stereo devices, preferring stereo negotiation. Left and stereo keep
    // the original first/sole input. CaptureMonitor sees the same selection.
    ChannelMode capture_channels=ChannelMode::left_mono;
};
// Capabilities belong to the selected audio provider, not the UI or target OS.
bool exclusive_supported();
bool utc_follow_supported();
inline bool utc_playback_start_supported([[maybe_unused]] bool exclusive) {
#ifdef _WIN32
    return exclusive&&exclusive_supported();
#else
    return utc_follow_supported();
#endif
}
std::string default_device_description();
// Delivery time required before a scheduled first output sample. Native output
// waits locally; a buffered provider can schedule early and enforce that exact
// presentation time at its device. Call only from the active playback callback.
double minimum_lead_seconds();
void schedule_output(double epoch_seconds,std::stop_token stop={});
namespace detail {
template<bool CheckProvider>
inline void validate_options_impl(const Options& options) {
    try {
        const auto level=background_noise::resolve(options.background_noise);
        if(options.background_noise.full_scale!=1.)
            throw Error("full-rate audio background noise requires normalized DAC full scale 1");
        if(level.enabled && options.background_noise.mode==background_noise::Mode::RelativeWatts &&
           options.background_noise.reference_mean_square>1.)
            throw Error("background-noise reference mean-square power exceeds normalized full scale");
    } catch(const Error&) { throw; }
      catch(const std::exception& error) { throw Error(std::string("invalid audio background-noise settings: ")+error.what()); }
    if(options.minimum_hardware_rate!=0 &&
       (options.minimum_hardware_rate<64 || options.minimum_hardware_rate>120000000))
        throw Error("minimum hardware audio rate must be zero or 64..120000000 Hz");
    if(options.maximum_hardware_rate!=0 &&
       (options.maximum_hardware_rate<64 || options.maximum_hardware_rate>120000000 ||
        options.maximum_hardware_rate<options.minimum_hardware_rate))
        throw Error("maximum hardware audio rate must be zero or 64..120000000 Hz and at least the minimum");
    if(options.capture_rate_mode!=CaptureRateMode::logical && options.capture_rate_mode!=CaptureRateMode::native)
        throw Error("invalid audio capture rate mode");
    if(options.resampling_band!=ResamplingBand::standard && options.resampling_band!=ResamplingBand::wide_audio)
        throw Error("invalid audio resampling band");
    if(options.clock_timing)options.clock_timing->validate();
    if constexpr(CheckProvider) {
        if(options.capture_sample_map && !utc_follow_supported())
            throw Error("exact capture sample mapping is unavailable with the selected audio provider");
    }
    if(options.continuous_clock) {
        options.continuous_clock->validate();
        if(options.follow_system_clock || options.request_capture_timing || options.estimated_timing)
            throw Error("continuous clock discipline cannot use strict or fixed-PCM timing policy");
        if(!options.continuous_clock_report)
            throw Error("continuous clock discipline requires a visible mapping observer");
        if constexpr(CheckProvider) {
            if(!utc_follow_supported())
                throw Error("continuous clock discipline is unavailable with the selected audio provider");
        }
    }
    if(options.allow_timing_fallback && !options.timing_status)
        throw Error("audio timing fallback requires a visible status observer");
    if(!std::isfinite(options.presentation_lag_seconds)||options.presentation_lag_seconds<0||
       options.presentation_lag_seconds>30)throw Error("invalid audio presentation lag");
    if(!std::isfinite(options.maximum_utc_error_seconds) || options.maximum_utc_error_seconds<0 ||
       options.maximum_utc_error_seconds>60)
        throw Error("Audio error must be nonnegative and at most 60 seconds");
    if(!std::isfinite(options.transmit_gain) || options.transmit_gain<0.0001 || options.transmit_gain>1.75)
        throw Error("transmit volume must be between 0.01% and 175%");
    if constexpr(CheckProvider) {
        if(options.exclusive && !exclusive_supported())
            throw Error("exclusive audio is unavailable with the selected audio provider");
    }
    if(!std::isfinite(options.maximum_timing_slew_per_second) ||
       options.maximum_timing_slew_per_second<=0 || options.maximum_timing_slew_per_second>1e-3)
        throw Error("invalid audio timing slew allowance");
    if(!std::isfinite(options.maximum_timing_rate_correction) ||
       options.maximum_timing_rate_correction<0 || options.maximum_timing_rate_correction>.001)
        throw Error("invalid audio timing rate allowance");
    if(!std::isfinite(options.timing_stop_duration_seconds) || options.timing_stop_duration_seconds<0 ||
       (options.maximum_timing_rate_correction>0 && options.timing_stop_duration_seconds==0))
        throw Error("audio timing correction requires a protected stop duration");
    if(!std::isfinite(options.timing_independent_cover_seconds) || options.timing_independent_cover_seconds<0 ||
       options.timing_independent_cover_seconds>options.timing_stop_duration_seconds)
        throw Error("invalid independent cover timing duration");
    if(!std::isfinite(options.reported_xrun_budget_seconds) || options.reported_xrun_budget_seconds<0 ||
       !std::isfinite(options.reported_xrun_window_seconds) || options.reported_xrun_window_seconds<0 ||
       (options.reported_xrun_budget_seconds>0 &&
        (options.reported_xrun_window_seconds<=0 || !options.timing_status || !options.follow_system_clock)))
        throw Error("xrun continuation requires a bounded window and visible UTC status");
    if(options.estimated_timing) {
        options.estimated_timing->validate();
        if(!options.follow_system_clock || options.maximum_timing_rate_correction<=0)
            throw Error("estimated timing requires an explicit correction domain");
    }
}
} // namespace detail
// Pure allocation/value checks cannot establish selected-provider capability.
inline void validate_option_values(const Options& options) {detail::validate_options_impl<false>(options);}
inline void validate_options(const Options& options) {detail::validate_options_impl<true>(options);}
// The native identity restriction belongs to capture. Playback may reuse the
// same Options while applying its own clocked output policy.
inline void validate_capture_options(const Options& options) {
    validate_options(options);
    if(options.capture_rate_mode==CaptureRateMode::native &&
       (options.continuous_clock || options.follow_system_clock || options.maximum_timing_rate_correction>0))
        throw Error("native-rate capture cannot use adjustable sample-clock conversion");
}
// Compatibility callers can still disable mono with the existing boolean.
constexpr ChannelMode output_channels(bool mono, ChannelMode selected=ChannelMode::left_mono) {
    return mono ? selected : ChannelMode::stereo;
}
// Mono defaults to the left output; right mono is selectable explicitly.
// Stereo sends the same signal to both outputs. Mono-only devices
// always use their sole channel; supplied PCM remains a single logical stream.
void play(std::span<const float> samples,std::uint32_t rate,const std::string& device="default",
          std::stop_token stop={}, StreamFormatCallback on_format={}, bool mono=true);
void play(std::span<const float> samples,std::uint32_t rate,const std::string& device,
          std::stop_token stop, StreamFormatCallback on_format, ChannelMode channels);
void play(std::span<const float> samples,std::uint32_t rate,const std::string& device,
          std::stop_token stop, StreamFormatCallback on_format, ChannelMode channels, Options options);
std::vector<float> record(double seconds,std::uint32_t rate,const std::string& device="default",
                          std::size_t memory_limit=default_memory_limit,std::stop_token stop={}, StreamFormatCallback on_format={});
std::vector<float> record(double seconds,std::uint32_t rate,const std::string& device,
                          std::size_t memory_limit,std::stop_token stop, StreamFormatCallback on_format, Options options);
// A single open capture device supplies consecutive chunks of at most 50 ms.
// Return false from the callback to finish normally; stop requests cancel with
// Error, as for record/play. The callback must not perform slow decoding work;
// only a provider that publishes capture_callback_may_block may wait for
// bounded downstream capacity instead of reporting an overrun.
using CaptureCallback = std::function<bool(std::span<const float>)>;
void capture(std::uint32_t rate, const std::string& device,
             const CaptureCallback& on_chunk, std::stop_token stop = {}, StreamFormatCallback on_format = {});
void capture(std::uint32_t rate, const std::string& device,
             const CaptureCallback& on_chunk, std::stop_token stop, StreamFormatCallback on_format, Options options);
// Generate bounded PCM chunks while keeping one output device open. A zero
// count finishes playback; counts must not exceed the supplied span. Channel
// routing follows play's mono option; callback spans contain logical mono PCM.
using PlaybackCallback = std::function<std::size_t(std::span<float>)>;
void playback(std::uint32_t rate, const std::string& device,
              const PlaybackCallback& next_samples, std::stop_token stop = {}, StreamFormatCallback on_format = {}, bool mono = true);
void playback(std::uint32_t rate, const std::string& device,
              const PlaybackCallback& next_samples, std::stop_token stop, StreamFormatCallback on_format, ChannelMode channels);
// Apply fixed output gain while retaining the explicitly selected endpoint behavior.
void playback(std::uint32_t rate, const std::string& device,
              const PlaybackCallback& next_samples, std::stop_token stop, StreamFormatCallback on_format,
              double transmit_gain, ChannelMode channels);
// Options overloads prefer shared ALSA routes for explicit hardware/card IDs;
// exclusive opts into the same card's raw hw endpoint. Named custom/default
// routes use their system configuration. On Linux, only a failed default route
// may try advertised shared pipewire/pulse aliases, in that order. Explicit
// selections never fall back to another endpoint or raw hardware.
// The original overloads retain explicitly selected endpoint behavior.
void playback(std::uint32_t rate, const std::string& device,
              const PlaybackCallback& next_samples, std::stop_token stop, StreamFormatCallback on_format, ChannelMode channels, Options options);
}
