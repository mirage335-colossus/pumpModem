#pragma once

#include "datapump/fast/codec.hpp"
#include "datapump/fast/channel_assumptions.hpp"
#include "datapump/fast/profile.hpp"
#include "datapump/capture_transport.hpp"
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
namespace detail { class SsbReceiver; class DenseAcousticReceiver; struct ReceiverDiagnostics; }

inline constexpr std::size_t sync_symbols = 64;
inline constexpr std::size_t training_symbols = 128;
inline constexpr std::size_t pilot_spacing = 32;
inline constexpr std::size_t pilot_symbols = 4;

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
struct ModemProgress {
    bool acquired = false;
    bool physical_complete = false;
    std::uint64_t symbols = 0;
    std::uint64_t intervals = 0;
    std::uint64_t erased_intervals = 0;
    double evm = 0;
    double carrier_error_hz = 0;
    double clock_error_ppm = 0;
    // Display-only support of the last present payload, in input PCM samples.
    // Filter lookahead and the callback's delivery time are outside this range.
    std::optional<ReceivedSignalRange> last_present_signal;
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

// Public wire primitives make independent constellation/filter vectors possible.
std::vector<std::complex<double>> constellation(unsigned order);
// Cartesian Gray-labelled QAM with unit average symbol energy.
std::vector<std::complex<double>> square_qam_constellation(unsigned order);
// Exact max-log squared-distance differences, positive for label bit one.
// Metrics has log2(order) elements; returns the closest Gray constellation label.
unsigned square_qam_soft_demodulate(unsigned order,std::complex<double> value,std::span<double> metrics);
double root_raised_cosine(double symbol_time, double rolloff);
std::complex<double> sync_symbol(std::size_t index);
std::size_t interval_symbols(const Profile& profile, std::size_t interval_index=0);
std::size_t total_interval_symbols(const Profile& profile, std::size_t interval_count);
std::size_t pulse_tail_symbols(const Profile& profile);
std::size_t preamble_symbols(const Profile& profile);
// Exact waveform length before physical-end silence, from local geometry only.
std::uint64_t transmission_samples(const Profile& profile, std::size_t interval_count);
// Real transmitted silence sufficient for whole-symbol absence scoring. Slow
// single-carrier groups also cover the complete marker/pilot recovery windows;
// their required tail can therefore exceed six seconds by many symbol times.
std::uint64_t end_silence_samples(const Profile& profile);

class Transmitter {
public:
    Transmitter(Profile profile, IntervalReader source, SymbolObserver observer={});
    ~Transmitter();
    Transmitter(Transmitter&&) noexcept;
    Transmitter& operator=(Transmitter&&) noexcept;
    Transmitter(const Transmitter&) = delete;
    Transmitter& operator=(const Transmitter&) = delete;
    // Ends after the pulse-shaping tail. The physical channel must subsequently
    // supply silence; TX EOF is never forwarded as receiver completion.
    std::size_t read(std::span<float> output);
    // The analytic audio waveform has the same real projection as read().
    // Choose one output method for the lifetime of a transmitter.
    std::size_t read_analytic(std::span<std::complex<float>> output);
    bool finished() const;
    std::uint64_t samples_generated() const;
    std::size_t workspace_bytes() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::unique_ptr<acoustic_ofdm::Transmitter> acoustic_;
    std::unique_ptr<fsk::Transmitter> fsk_;
    enum class Output { unset, pcm, analytic };
    Output output_ = Output::unset;
};

class Receiver {
public:
    // input_observer receives actual receive-filter I/Q at approximately two
    // samples per nominal symbol, on a free-running display-only cadence. It
    // has no acquired timing, gain or carrier correction and is not evidence
    // of payload symbols. Its exceptions cannot change receiver decisions.
    // The raw-PCM FSK receiver instead reports (actual PCM,0) on that same
    // display cadence; it has no separate receive-filter I/Q plane.
    // Capacity SC rates below 1000 baud may decimate internally before the
    // matched filter; callers still supply PCM and count time at
    // profile.sample_rate.
    // Both callbacks use the same receiver dispatch and resilience. A plain
    // interval sink cannot provide the optional validated coding-cycle receipt.
    Receiver(Profile profile, IntervalSink sink, SymbolObserver observer={},SymbolObserver input_observer={},
             std::optional<NativeReceiverInput> native_input={},ReceiverInputModel input_model=ReceiverInputModel::unknown);
    // Supplies validated coding-cycle feedback to the same receiver when the
    // local profile supports it.
    Receiver(Profile profile, ValidatedIntervalSink sink, SymbolObserver observer,SymbolObserver input_observer,
             std::stop_token stop,std::optional<ChannelAssumptions> assumptions={},
             std::optional<NativeReceiverInput> native_input={},ReceiverInputModel input_model=ReceiverInputModel::unknown);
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
    bool uses_delay_doppler() const noexcept;
    bool uses_resilient_ssb() const noexcept;
    std::string_view backend_name() const noexcept;
    std::uint32_t input_sample_rate() const noexcept;
    ReceiverInputModel input_model() const noexcept;
    std::optional<std::uint64_t> physical_completion_input_tick() const noexcept;
private:
    friend struct detail::ReceiverDiagnostics;
    struct Impl;
    struct DenseArbiter;
    void initialize_standard(Profile,IntervalSink,SymbolObserver,SymbolObserver,ChannelBounds);
    std::size_t acquire_single_carrier(std::span<const float> samples);
    std::unique_ptr<Impl> impl_;
    std::unique_ptr<acoustic_ofdm::Receiver> acoustic_;
    std::unique_ptr<fsk::Receiver> fsk_;
    std::unique_ptr<detail::SsbReceiver> ssb_;
    std::unique_ptr<DenseArbiter> dense_acoustic_;
    std::stop_token stop_;
    SymbolObserver delayed_input_observer_;
    std::size_t coherent_acquisition_grace_ = 0;
    std::size_t acquisition_workspace_ = 0;
    bool standard_ssb_ = false;
    bool modeled_ssb_ = false;
    std::uint32_t input_sample_rate_ = 0;
    ReceiverInputModel input_model_ = ReceiverInputModel::unknown;
};

} // namespace datapump::fast
