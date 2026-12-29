#pragma once

#include "datapump/fast/codec.hpp"
#include "datapump/fast/channel_assumptions.hpp"
#include "datapump/fast/profile.hpp"
#include "datapump/capture_transport.hpp"
#include <atomic>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>
#include <string_view>
#include <vector>

namespace datapump::fast {
namespace acoustic_ofdm { class Transmitter; class Receiver; }
namespace fsk { class Transmitter; class Receiver; }
namespace detail { struct ReceiverDiagnostics; }

// Local PCM evidence from the independent tape timestamp correlator. The
// suggested tick is relative to the ordinary receiver's first input sample.
struct TapeHandoff {
    std::uint64_t opening_input_tick;
    std::vector<float> ambient_pcm;
};

// An explicitly supplied epoch is a local acquisition hint for paired
// simulations and waveform files. Live audio uses a bounded wall-clock search.
struct WaveformSettings {
    std::optional<Crypto> key;
    std::optional<std::uint64_t> epoch;
    // UTC of the newest sample in the current capture batch, supplied by
    // the receiver owner so queued processing does not move the search.
    std::shared_ptr<const std::atomic<double>> capture_clock{};
    // Deterministic paired fixtures can supply the normally random field.
    std::optional<std::array<std::uint8_t,16>> nonce{};
    // Add or acquire the separate public timestamp mark before keyed training.
    bool mark_tape = false;
    std::shared_ptr<const TapeHandoff> tape_handoff{};
};

inline constexpr std::size_t sync_symbols = 64;

// Both callbacks always receive exactly physical_interval_bits elements. Bits
// are MSB-first within a constellation label. Soft evidence is positive for one;
// zero is an erasure. There are no received lengths or modulation headers.
using IntervalReader = std::function<bool(std::span<std::uint8_t>)>;
using IntervalSink = std::function<void(std::span<const float>)>;
// A request permits a fixed, integrity-checked cycle receipt from the decoder.
// It never changes interval timing, physical completion or the wire format.
using ValidatedIntervalSink = std::function<std::optional<ValidatedCapacityCycle>(std::span<const float>,bool request)>;
// Optional display-only payload-symbol observation. Receiver values are actual
// normalized/equalized points before slicing; transmitter values are mapper
// outputs. Observer exceptions are ignored and cannot change transport results.
using SymbolObserver = std::function<void(std::complex<float>)>;

struct ReceivedSignalRange {
    std::uint64_t first,past_last;
};
enum class OpeningStage { searching, timing_candidate, tracking };
// Current display evidence during opening verification. A fit can expire or
// fail verification without the receiver ever setting acquired.
struct OpeningProgress {
    OpeningStage stage=OpeningStage::searching;
    std::optional<double> carrier_error_hz,clock_error_ppm;
};
struct PreambleGainEvidence {
    ReceivedSignalRange support;
    std::uint64_t trial_end_sample;
    double evm;
};
struct DataGainEvidence {
    ReceivedSignalRange support;
    double evm;
};
struct WaveformTiming {
    std::uint64_t epoch=0;
    std::array<std::uint8_t,16> nonce{};
    // Input PCM coordinate of the primary (non-tape) waveform start.
    double input_origin=0;
    std::uint64_t locked_samples=0;
    double origin_uncertainty_samples=0;
};
struct ModemProgress {
    bool acquired = false;
    bool physical_complete = false;
    std::uint64_t symbols = 0;
    std::uint64_t intervals = 0;
    std::uint64_t erased_intervals = 0;
    double evm = 0;
    double carrier_error_hz = 0;
    double clock_error_ppm = 0;
    OpeningProgress opening;
    // Display-only support of the last present payload, in input PCM samples.
    // Filter lookahead and the callback's delivery time are outside this range.
    std::optional<ReceivedSignalRange> last_present_signal;
    // Static diagnostic for a receiver that cannot consume more of the burst.
    // End of input, cancellation and physical completion leave this empty.
    std::string_view failure;
    std::optional<std::uint64_t> marked_tape_epoch;
    // Advances only when the receiver has a new error measurement.
    std::uint64_t evm_revision=0;
    // Receiver-local evidence from independently checked early training.
    // Neither this evidence nor its expiration admits payload reception.
    std::optional<PreambleGainEvidence> preamble_gain;
    // A held-out DATA measurement with its full input PCM support.
    // Independent of the displayed payload constellation and its EVM.
    std::optional<DataGainEvidence> data_gain;
    std::optional<WaveformTiming> waveform_timing;
};

// Local input provenance, never part of the wire profile or codec identity.
// A native input supplies provider-rate selected mono PCM without application
// resampling. Counters use the delivered capture-format rate, not a measured
// crystal clock. This witness does not establish ambient/driver noise color.
struct NativeReceiverInput {
    audio::CaptureTransportRecipe transport;
};
// Source compatibility for former research-only opt-ins. Operating Fast uses
// one synchronous receiver and rejects every value other than unknown before
// allocating a backend. Ideal ON timing remains an isolated math component.
enum class ReceiverInputModel {
    unknown,ideal_unfiltered_fsk_awgn_reference
};

// Cartesian Gray-labelled QAM with unit average symbol energy.
std::vector<std::complex<double>> square_qam_constellation(unsigned order);
// Exact max-log squared-distance differences, positive for label bit one.
// Metrics has log2(order) elements; returns the closest Gray constellation label.
unsigned square_qam_soft_demodulate(unsigned order,std::complex<double> value,std::span<double> metrics);
double root_raised_cosine(double symbol_time, double rolloff);
std::size_t interval_symbols(const Profile& profile, std::size_t interval_index=0);
std::size_t total_interval_symbols(const Profile& profile, std::size_t interval_count);
std::size_t pulse_tail_symbols(const Profile& profile);
std::size_t preamble_symbols(const Profile& profile);
// Exact transmit waveform length from local geometry, including any active
// terminal waveform and excluding the subsequent silence.
std::uint64_t transmission_samples(const Profile& profile, std::size_t interval_count);
std::uint64_t tape_mark_samples(const Profile& profile);
// Nominal trailing silence included by waveform and transport adapters.
// A verified terminal can complete before this silence. Loss-of-lock fallback
// uses the receiver's observed samples, independently of this duration.
std::uint64_t end_silence_samples(const Profile& profile);

class Transmitter {
public:
    Transmitter(Profile profile, IntervalReader source, SymbolObserver observer={},WaveformSettings waveform={});
    ~Transmitter();
    Transmitter(Transmitter&&) noexcept;
    Transmitter& operator=(Transmitter&&) noexcept;
    Transmitter(const Transmitter&) = delete;
    Transmitter& operator=(const Transmitter&) = delete;
    // Includes pulse-shaping and any active terminal waveform. The channel
    // supplies subsequent receive samples independently of transmitter EOF.
    std::size_t read(std::span<float> output);
    // The analytic audio waveform has the same real projection as read().
    // Choose one output method for the lifetime of a transmitter.
    std::size_t read_analytic(std::span<std::complex<float>> output);
    bool finished() const;
    std::uint64_t samples_generated() const;
    std::uint64_t waveform_epoch() const noexcept {return epoch_;}
    std::size_t workspace_bytes() const;
private:
    struct Pending;
    struct Impl;
    void initialize();
    std::unique_ptr<Pending> pending_;
    std::unique_ptr<Impl> impl_;
    std::unique_ptr<acoustic_ofdm::Transmitter> acoustic_;
    std::unique_ptr<fsk::Transmitter> fsk_;
    std::vector<std::complex<float>> tape_mark_;
    std::size_t tape_mark_read_=0;
    enum class Output { unset, pcm, analytic };
    Output output_ = Output::unset;
    std::uint64_t epoch_ = 0;
};

class Receiver {
public:
    // input_observer receives actual receive-filter I/Q at approximately two
    // samples per nominal symbol, on a free-running display-only cadence. It
    // has no acquired timing, gain or carrier correction and is not evidence
    // of payload symbols. Its exceptions cannot change receiver decisions.
    // The raw-PCM FSK receiver reports (actual PCM,0) on that display
    // cadence. The parallel FSK backend retains its signed tone-score tap.
    // preamble_observer receives bounded samples from an opening candidate.
    // QAM reports fitted I/Q. FSK reports normalized tone measurements.
    // The separate fsk_scatter tap uses the same coordinates during DATA,
    // leaving the original FSK symbol observer's decided tone index intact.
    // Capacity SC rates below 1000 baud may decimate internally before the
    // matched filter; callers still supply PCM and count time at
    // profile.sample_rate.
    // All callbacks use the same receiver dispatch and resilience. A plain
    // interval sink cannot provide the optional validated coding-cycle receipt.
    Receiver(Profile profile, IntervalSink sink, SymbolObserver observer={},SymbolObserver input_observer={},
             std::optional<NativeReceiverInput> native_input={},ReceiverInputModel input_model=ReceiverInputModel::unknown,
             WaveformSettings waveform={},SymbolObserver preamble_observer={},SymbolObserver fsk_scatter={});
    // Supplies validated coding-cycle feedback to the same receiver when the
    // local profile supports it.
    Receiver(Profile profile, ValidatedIntervalSink sink, SymbolObserver observer,SymbolObserver input_observer,
             std::stop_token stop,std::optional<ChannelAssumptions> assumptions={},
             std::optional<NativeReceiverInput> native_input={},ReceiverInputModel input_model=ReceiverInputModel::unknown,
             WaveformSettings waveform={},SymbolObserver preamble_observer={},SymbolObserver fsk_scatter={},
             bool preamble_gain_feedback=false,
             // Only for Doppler-stabilized satellite IF at 48 kHz. Zero selects ordinary audio.
             double satellite_if_radius_hz=0.);
    ~Receiver();
    Receiver(Receiver&&) noexcept;
    Receiver& operator=(Receiver&&) noexcept;
    Receiver(const Receiver&) = delete;
    Receiver& operator=(const Receiver&) = delete;
    void push(std::span<const float> samples);
    std::size_t consume(std::span<const float> samples);
    // Marks an input EOF only. No missing samples, absent symbols, final
    // interval or physical completion are fabricated.
    void finish();
    const ModemProgress& progress() const;
    std::size_t workspace_bytes() const;
    std::string_view backend_name() const noexcept;
    std::uint32_t input_sample_rate() const noexcept;
    ReceiverInputModel input_model() const noexcept;
    std::optional<std::uint64_t> physical_completion_input_tick() const noexcept;
private:
    friend struct detail::ReceiverDiagnostics;
    struct Impl;
    struct Tape;
    struct Carrier;
    void initialize_standard(Profile,IntervalSink,SymbolObserver,SymbolObserver,SymbolObserver,const ReceiverAssumptionBounds&,
                             WaveformSettings,bool track_channel);
    std::unique_ptr<Impl> impl_;
    std::unique_ptr<acoustic_ofdm::Receiver> acoustic_;
    std::unique_ptr<fsk::Receiver> fsk_;
    std::unique_ptr<Tape> tape_;
    std::unique_ptr<Carrier> carrier_;
    std::stop_token stop_;
    bool standard_ssb_ = false;
    std::uint32_t input_sample_rate_ = 0;
    ReceiverInputModel input_model_ = ReceiverInputModel::unknown;
};

} // namespace datapump::fast
