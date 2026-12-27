#pragma once

#include "datapump/matrix/receiver.hpp"
#include "datapump/matrix/radio.hpp"
#include "datapump/matrix/helper.hpp"
#include "datapump/matrix/carrier.hpp"
#include "datapump/matrix/observation.hpp"
#include "datapump/matrix/ssb_filter.hpp"
#include "datapump/types.hpp"
#include "datapump/audio.hpp"
#include "datapump/receive_tuning.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <string_view>
#include <utility>
#include <vector>

namespace datapump::matrix {

enum class Channel { flat, two_ray, diffuse, bounded_rays };

// Transmit-side mean power relative to normal Matrix drive. The receiver
// has no such setting.
enum class AveragePower : unsigned { tenth=10, voice=20, half=50, full=100 };

constexpr double average_fraction(AveragePower power) {
    switch (power) {
    case AveragePower::tenth: return .1;
    case AveragePower::voice: return .2;
    case AveragePower::half: return .5;
    case AveragePower::full: return 1.;
    }
    throw std::invalid_argument("Invalid Matrix average power");
}

// Settled power ripple around the active-word mean. Transitions to
// full drive can reach unity and must be budgeted separately.
inline constexpr double courtesy_ripple = .02;
constexpr double peak_fraction(AveragePower power) {
    return power == AveragePower::full ? 1. : average_fraction(power) * (1. + courtesy_ripple);
}

// Optional bounds for a single committed transmission, in absolute UTC.
struct TransmitWindow {
    UtcTime earliest, latest_end;
    // Optional silent reservation following playback. Satellite reserves
    // only RF time here and enforces its five-slot holdoff after unkeying.
    unsigned quiet_slots = 0;
    // Optional physical TX audio translation, relative to the ordinary
    // keyed carrier. Knots are evenly spaced from earliest to latest_end,
    // including the launch allowance. Never changes the public channel.
    std::vector<double> audio_offsets_hz{};
};
// The GUI updates the optional live power setting from geometry. Audio
// never owns an orbit or UI.
struct TransmitPower {
    AveragePower fixed;
    std::shared_ptr<const std::atomic<AveragePower>> automatic;
    // Optional raised-cosine amplitude ramp at the first and last active
    // sample of one finite transmission. Satellite AO-7 uses this only on
    // keyed live messages. Zero leaves the ordinary waveform unchanged.
    double edge_ramp_seconds = 0;
    // Optional physical-output interlock. Supply all three or none. The
    // playback worker requests readiness once after opening the device and
    // before committing a UTC start. Every nonempty PCM delivery must pass
    // heartbeat. False aborts playback. finish must not throw and is called
    // exactly once on drain, cancellation or failure, even before readiness.
    std::function<bool(std::stop_token)> ready;
    std::function<bool()> heartbeat;
    std::function<void()> finish;
    std::optional<TransmitWindow> window;
    // Optional local pulse preference for a verified peak-limited drive.
    // Called at most once, after ready and before preparing any UTC DATA.
    // The argument in dB is the extra projected tone loss at equal input.
    // This does not revise admission, RF power or the receiver calendar.
    std::function<bool(const Profile&, double)> prefer_peak_limited_glide;
    TransmitPower(AveragePower level = AveragePower::full) : fixed(level) {}
    explicit TransmitPower(std::shared_ptr<const std::atomic<AveragePower>> live)
        : fixed(AveragePower::full), automatic(std::move(live)) {}
    bool enabled() const { return automatic || fixed != AveragePower::full; }
    AveragePower current() const { return automatic ? automatic->load(std::memory_order_relaxed) : fixed; }
    AveragePower envelope() const { return automatic ? AveragePower::voice : fixed; }
};

struct SimulationAdapter {
    std::array<std::uint8_t, 16> uuid{};
    std::optional<execution::PciAddress> pci;
    bool integrated = false;
    bool renders = false;
};

// Detect physical devices for native Matrix simulation or receive processing
// without creating a DSP workspace. Per-case geometry and workspace checks
// still determine whether the simulator can dispatch a given job.
std::vector<SimulationAdapter> simulation_adapters();

struct SimulationOscillators {
    // Pairwise TX/RX frequency limits. A shared RF reference uses clock_bound_ppm.
    double clock_bound_ppm = 0, rf_bound_ppm = 0, shift_hz = 0, phase_rad_sqrt_s = 0;
    bool shared_reference = false, wander = true;
    // When wandering, a declared ceiling selects an aperiodic stress in
    // received Hz/s. An empty ceiling selects the legacy daily fixture.
    std::optional<double> carrier_slew_hz_per_second;
    // Independent environment-derived rates. A shared RF reference uses
    // the baseband curve. An explicit combined-rate override omits these.
    std::optional<double> clock_slew_ppm_per_second, rf_slew_ppm_per_second;
    // External hardware keeps independent RF error within this bound over
    // the capture. The receiver still has the declared oscillator slew budget.
    std::optional<double> tuned_rf_error_hz;
    // For FHSS, shift_hz sizes the combined RF envelope. Only the
    // converter follows the signed, corrected dial. The IF stays fixed.
    double fhss_correction_hz = 0, fhss_if_hz = 0, fhss_if_error_hz = 0;
};

struct SimulationRadioRestart {
    // Transmitter time relative to the first DATA sample. Capture continues.
    double start_seconds = 0, duration_seconds = 0;
    // Signed fractions of the declared pairwise RF tolerance. Use zero for
    // both to restart output phase while retaining a shared RF reference.
    double before_fraction = -.9, after_fraction = .9;
};

struct SimulationRadioRestartReport {
    double start_seconds = 0, duration_seconds = 0;
    // The independent RF contribution at the edges of the outage. Shared
    // reference restarts keep the original common frequency curve.
    std::optional<double> rf_before_hz, rf_after_hz;
};

struct SimulationOscillatorReport {
    double clock_bound_ppm = 0, rf_bound_ppm = 0, shift_hz = 0, phase_rad_sqrt_s = 0;
    bool shared_reference = false, wander = true;
    // Excursions over the processed capture. Carrier includes the audio-clock
    // contribution at the band center, excluding propagation and phase diffusion.
    double minimum_clock_ppm = 0, maximum_clock_ppm = 0;
    double minimum_rf_hz = 0, maximum_rf_hz = 0;
    double minimum_carrier_hz = 0, maximum_carrier_hz = 0;
    std::uint64_t observed_samples = 0;
    std::optional<double> carrier_slew_hz_per_second;
    double minimum_carrier_slew_hz_per_second = 0, maximum_carrier_slew_hz_per_second = 0;
    std::optional<SimulationRadioRestartReport> radio_restart = {};
    // Independent RF returns may report conservative combined-carrier bounds.
    bool carrier_ranges_are_bounds = false;
    std::optional<double> tuned_rf_error_hz;
    // Actual dial changes in the processed DATA calendar, excluding initial tune.
    std::uint64_t fhss_retunes = 0;
};

// The simulated tuner scans overlapping views of the wide EME IF. A
// command takes one analysis interval to settle before two spectral looks.
inline constexpr double simulation_tuning_step_hz = 4000.;
inline constexpr double simulation_tuning_look_seconds = .128;
inline constexpr double simulation_tuning_settle_seconds = simulation_tuning_look_seconds;
inline constexpr double simulation_tuning_dwell_seconds =
    simulation_tuning_settle_seconds + 2 * simulation_tuning_look_seconds;
inline constexpr double simulation_tuning_peak_to_floor = 24.;

struct SimulationTuningReport {
    unsigned commands = 0;
    unsigned recenter_commands = 0;
    double offset_hz = 0.;
    bool confirmed = false;
    // Sample through which the most recent keyed confirmation was observed.
    std::uint64_t confirmed_sample = 0;
    std::uint64_t skipped_samples = 0;
    unsigned input_gaps = 0;
};

struct SimulationInterval {
    // Nominal receive time from the first IQ sample, unless the enclosing
    // setting explicitly chooses the first DATA arrival as its origin.
    double start_seconds = 0, duration_seconds = 0;
};

struct SimulationPathGain {
    SimulationInterval interval;
    std::optional<double> gain_db; // An empty value is a complete RF blackout.
};

struct SimulationRelayCycle {
    double period_seconds = 0, on_seconds = 0, phase_seconds = 0;
};

struct SimulationFrequency {
    // Emitted time relative to the first DATA sample. Linear interpolation
    // between knots, constant endpoint extrapolation, continuous phase.
    double seconds = 0, hz = 0;
};

struct SimulationImpulse {
    SimulationInterval interval;
    double excess_db = 0; // Added broadband power relative to the background.
};

enum class FalseAdmissionStimulus { background, wrong_key };
enum class FalseAdmissionInterference { none, few, many };

struct FalseAdmissionSimulation {
    FalseAdmissionStimulus stimulus;
    double seconds;
    bool lead_in = false;
    // Elapsed time in this simulation, excluding any wait in the suite queue.
    // Zero leaves direct probes unrestricted. A partial capture cannot pass.
    std::chrono::milliseconds compute_limit{};
};

struct FalseAdmissionReport {
    FalseAdmissionInterference interference = FalseAdmissionInterference::none;
    unsigned impulses = 0;
    std::uint64_t required_samples = 0, scored_samples = 0, scanned_samples = 0, settling_samples = 0;
    std::uint64_t transmitted_words = 0, in_band_words = 0;
    bool completed = false, compute_limit_reached = false;
};

// Counts physical DATA dwells, including repeated visits to the same RF
// channel. Quiet slots and padding outside the DATA words are excluded.
struct SimulationFhssLossReport {
    std::uint64_t transmitted_dwells = 0, attenuated_dwells = 0, noisy_dwells = 0;
};

struct SimulationDataOutage {
    // Zero-based DATA word and physical tone visit. The outage ends after
    // tone_count visits. The receiver's capture and transmitter's sample
    // clock keep advancing throughout.
    std::size_t word_index = 0;
    unsigned first_tone = 0, tone_count = 0;
    // An RF fraction resets output phase and restarts the independent RF
    // curve at that fraction of its capture envelope. A shared reference
    // uses zero and keeps its common frequency curve.
    std::optional<double> return_rf_fraction{};
    // With no RF fraction, reset only the output phase on return.
    bool reset_rf_phase = false;

    bool phase_resets_on_return() const { return reset_rf_phase || return_rf_fraction.has_value(); }
};

constexpr std::size_t simulation_interval_limit = 64;

inline constexpr double max_simulation_arrival_seconds = 60.;

struct Simulation {
    Channel channel = Channel::diffuse;
    double block_en0_db = 32;
    std::uint64_t seed = 1; // Channel and oscillator realization. Background noise is always fresh.
    unsigned source_ordinal_offset = 0;
    double carrier_hz = 0.7;
    double drift_hz_per_second = 0.0002;
    double clock_ppm = 30;
    double arrival_seconds = 0.37;
    double delay_ms = 1;
    double spread_hz = 0.5;
    // Integrated shaped cover power relative to the unit-mean DATA waveform.
    // Zero preserves the baseline source exactly. Fixture seed is for repeatable
    // simulation tests only; normal simulations use an independent fresh root.
    double cover_power_ratio = 0;
    std::optional<std::uint64_t> cover_fixture_seed;
    // Optional independently transmitted Helper component. It does not grant
    // source timing, ordinal or payload truth to the receiver.
    std::optional<HelperTransmit> helper;
    // Headless calibration control: render with a fixed unrelated sender
    // fixture while the receiver continues to use its configured key.
    bool wrong_key_control = false;
    // UTC mode rounds first DATA up to a legal launch for the waveform profile.
    // Without a requested start it uses a fixed synthetic date. Helper may begin earlier.
    std::optional<UtcTime> scheduled_data_utc;
    // Positive values make the receiver's capture clock read later.
    std::chrono::nanoseconds capture_clock_offset{};
    // A declared oscillator model replaces carrier_hz, drift_hz_per_second
    // and clock_ppm. A declared slew selects the aperiodic oscillator stress.
    std::optional<SimulationOscillators> oscillators;
    // Optional capture-domain stress controls, independent of the modem search.
    std::vector<SimulationPathGain> path_gains = {};
    // Additional transmitter/translator error before propagation. Independent
    // of receiver search declarations and the capture-domain path gain origin.
    std::vector<SimulationFrequency> path_frequencies = {};
    std::vector<SimulationImpulse> impulses = {};
    double common_doppler_hz = 0; // Separate constant propagation offset, in received Hz.
    std::optional<SimulationRadioRestart> radio_restart = {};
    // Source-domain loss on constant-power DATA, before the propagation
    // paths. At most one interval per word and at most one third of its tones.
    std::vector<SimulationDataOutage> data_outages = {};
    unsigned inter_message_quiet_slots = 0;
    // Make tuning decisions from the sampled IF, with a physical settling gap.
    // The simulated RF reference continues across its full declared envelope.
    bool automatic_tuning = false;
    // Blind UTC flat-channel endurance simulation. Supply an empty payload
    // span. The source, when present, uses an independent temporary key.
    std::optional<FalseAdmissionSimulation> false_admission{};
    // Continuous unrelated UTC DATA. Received power in dB relative to the
    // nominal wanted signal, before either channel fades or the TX drops out.
    std::optional<double> wrong_key_overlap_db{};
    // Independently select each transmitted RF dwell with this probability
    // (0 disables). Selected dwells lose the wanted signal or receive a
    // +90 dB noise floor, with equal probability.
    unsigned fhss_loss_percent = 0;
    // Deterministic test fixture only. Normal simulations use fresh OS entropy.
    std::optional<std::uint64_t> fhss_loss_fixture_seed{};
    std::optional<CarrierSettings> carrier{};
    SsbFilter ssb_filter = SsbFilter::off;
    // Offset path_gains (only) from nominal first DATA arrival. This includes
    // any Helper lead and propagation delay already in the capture timeline.
    bool path_gains_from_data = false;
    // Optional periodic capture-domain RF gate, multiplied by path_gains.
    // Phase is measured at nominal first DATA arrival. Time values are
    // rounded to the nearest IQ sample and must retain distinct on/off
    // intervals after rounding. The gate also applies before DATA.
    std::optional<SimulationRelayCycle> relay_cycle{};
    // Source waveform. block_en0_db already includes the mean uplink cost.
    AveragePower courtesy = AveragePower::full;
    // Satellite Auto only. Clear intervals in an otherwise voice-level
    // train, in emitted seconds from the first DATA sample.
    std::vector<SimulationInterval> full_drive_intervals{};
};

struct SessionUpdate {
    std::vector<Receipt> receipts;
    Processing processing;
    std::uint64_t input_frames_processed=0, input_frames_total=0;
    // Present on the first and last update for declared-oscillator simulations.
    std::optional<SimulationOscillatorReport> oscillators = {};
    std::optional<SimulationTuningReport> tuning = {};
    // The larger fraction of the occupied PCM or IQ receive queue. Both
    // packet count and sample storage can limit a queue.
    double live_capture_queue_load = 0.;
    std::optional<FalseAdmissionReport> false_admission{};
    std::optional<SimulationFhssLossReport> fhss_loss{};
    // Local capture provenance only. A late DATA decision must not hold
    // the dial of a different receiver window.
    std::optional<std::uint64_t> capture_tuning_generation{};
    // Local receiver identity for a bank's tracked or closing update.
    // Zero is the primary profile. Acquisition alone selects no calendar.
    std::optional<std::size_t> receive_calendar{};
};

class CaptureOverflow : public Error {
public:
    using Error::Error;
};

using Update = std::function<void(SessionUpdate)>;
using AudioReady = std::function<void()>;
using Observe = std::function<void(CaptureRow)>;
using ObserveTone = std::function<void(ScopeTone)>;
using PlaybackProgress = std::function<void(std::uint64_t supplied_frames,
                                           std::uint64_t total_frames)>;
// Published after the actual transmit opening has been chosen. Offsets use
// logical PCM frames supplied to the playback provider.
struct PlaybackFhssSchedule {
    std::uint64_t ordinal = 0;
    std::optional<std::uint64_t> utc_opening{};
    std::uint64_t first_frame = 0;
    std::uint64_t leading_frames = 0;
    std::size_t words = 0;
};
using ObservePlaybackFhss = std::function<void(const Crypto&, const PlaybackFhssSchedule&)>;
struct PlaybackFhssPosition {
    std::size_t word = 0, hop = 0;
    bool operator==(const PlaybackFhssPosition&) const = default;
};
// Reports the tuned dwell through its muted guards and padding. Returns no
// position before DATA, in explicit quiet slots, or after the schedule.
// Empty payloads denote continuously generated noise.
std::optional<PlaybackFhssPosition> playback_fhss_position(const Profile&, const PlaybackFhssSchedule&,
    std::span<const std::uint16_t> payloads, std::uint64_t supplied_frame);
double playback_fhss_shift(const Profile&, const Crypto&, const PlaybackFhssSchedule&, PlaybackFhssPosition);

// A compact simulation materializes its DATA and optional Helper, while
// rolling holds stream the samples from a bounded tone representation.
std::uint64_t simulation_source_workspace_bytes(const Profile&, std::size_t payload_count,
                                                const std::optional<HelperTransmit>& = {}, bool overlap = false,
                                                bool fhss_loss = false, SsbFilter = SsbFilter::off);
// Add the carrier generator, quiet intervals, optional device staging and
// optional receive monitor to a source workspace estimate.
std::uint64_t simulation_carrier_workspace_bytes(std::uint64_t source_bytes, std::uint64_t quiet_count,
                                                 bool declared_oscillators, bool hopping,
                                                 bool monitor_auxiliary, double carrier_radius_hz);
std::uint64_t simulation_false_admission_source_workspace_bytes(const Profile&, SsbFilter = SsbFilter::off);

// Transmit observers see the bounded pre-channel display. The final observer
// receives measured post-channel IQ and FFT rows for paced replay, sampled
// across long simulations to bound display storage independently of the receiver.
Processing simulate(const Profile&, const Crypto&, const Search&, std::span<const std::uint16_t>,
                    const Simulation&, const Update&, std::stop_token = {}, const Observe& = {},
                    const ObserveTone& = {}, const Observe& = {});
// Receive-only corrections for the selected radio and capture device. A
// faster sample clock consumes more input per IQ sample. Positive shift adds
// to the measured audio frequency (reverse the RF sign for lower sideband).
struct ReceiveCalibration {
    double sample_ppm = 0;
    double shift_hz = 0;
    double source_step() const { return 1. + sample_ppm * 1.e-6; }
    double raw_hz(double corrected_hz) const { return (corrected_hz - shift_hz) / source_step(); }
};

struct ReceiveAlternative {
    Profile profile;
    Search search;
};

// One IQ stream. Alternative satellite calendars compete only until the
// first DATA admission. That receiver owns all decisions through the last
// physical quiet slot. A gap abandons the lock without emitting completion.
class ReceiveBank {
public:
    static constexpr std::size_t max_alternatives = satellite_calendar_limit - 1;
    // Shared IQ and capture dates, in addition to each receiver's workspace.
    static std::uint64_t replay_workspace_bytes(const Profile&, std::span<const ReceiveAlternative>);
    ReceiveBank(const Profile&, const Crypto&, const Search&,
                std::span<const ReceiveAlternative> alternatives = {}, std::uint64_t monitor_bytes = 0);
    ~ReceiveBank();
    ReceiveBank(const ReceiveBank&) = delete;
    ReceiveBank& operator=(const ReceiveBank&) = delete;
    std::vector<Receipt> push(std::span<const Sample>, std::stop_token = {},
                              std::size_t pending_capture_samples = 0);
    // A push can close one calendar and acquire another. Publish each
    // batch with its own update_index(), even without further live input.
    void push_batches(std::span<const Sample>, std::stop_token, std::size_t pending_capture_samples,
                      const std::function<void(std::vector<Receipt>)>& emit);
    void set_capture_utc(UtcTime, std::optional<double> capture_uncertainty_seconds = {});
    void discontinuity();
    Processing processing() const;
    // Per-calendar progress for diagnosing a slow search. After admission,
    // only the winning calendar advances until the quiet boundary.
    Processing calendar_processing(std::size_t index) const;
    // Zero denotes the primary calendar. No index while acquiring.
    std::optional<std::size_t> active_index() const;
    // Includes the calendar which just delivered a physical completion.
    std::optional<std::size_t> update_index() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Blocking session calls, intended for a native background worker.
// exclusive_audio selects the raw hardware route for a paired USB radio.
// Console capture retains its shared policy. Playback already opens the
// supplied endpoint directly, including explicit ALSA hardware IDs.
// The last observer borrows selected mono native-rate capture PCM. Empty PCM
// with a positive rate starts or resets a continuous segment; rate zero ends
// capture. Keep it bounded. Observer exceptions leave reception running.
void listen(const Profile&, const Crypto&, const Search&, std::string_view device,
            const Update&, const AudioReady& = {}, std::stop_token = {}, const Observe& = {},
            const audio::CaptureMonitor& = {}, bool exclusive_audio = false,
            const audio::ReceiveTuning& tuning = {},
            audio::ChannelMode channels = audio::ChannelMode::left_mono,
            ReceiveCalibration calibration = {},
            std::span<const ReceiveAlternative> alternatives = {});
// Consecutive Matrix words form one scheduled audio transmission. Payloads
// are 10-bit values. A wide EME train may also pass quiet_transmit_slot for
// exactly inter_message_quiet_slots between bursts. UTC and PCM progress
// advance across both DATA and quiet slots. The optional
// observers measure the generated logical playback stream before device buffering.
// The tone observer uses scheduled flat intervals and needs no receiver search.
// Progress counts logical PCM frames supplied to the playback provider. Its
// callback runs in the playback loop and should return promptly. Completion
// of playback, including provider drain, is indicated by the session return.
// Playback gain adjusts device output after the logical PCM observations.
void transmit(const Profile&, const Crypto&, std::uint64_t ordinal,
              std::span<const std::uint16_t> payloads, std::string_view device,
              float amplitude, std::stop_token = {}, const Observe& = {}, const ObserveTone& = {},
              const PlaybackProgress& = {}, double playback_gain = 1.0,
              unsigned inter_message_quiet_slots = 0, const ObservePlaybackFhss& = {},
              const std::optional<CarrierSettings>& carrier = {},
              TransmitPower courtesy = {}, audio::ChannelMode channels = audio::ChannelMode::left_mono);
void transmit(const Profile&, const Crypto&, std::uint64_t ordinal, std::uint16_t payload,
              std::string_view device, float amplitude, std::stop_token = {}, const Observe& = {},
              const ObserveTone& = {}, const PlaybackProgress& = {}, double playback_gain = 1.0);
// Calibrated transmission. The report describes the requested
// component powers and full-drive waveform before any courtesy attenuation.
void transmit(const Profile&, const Crypto&, std::uint64_t ordinal,
              std::span<const std::uint16_t> payloads, std::string_view device,
              const RadioPower&, RadioDriveReport&, std::stop_token = {}, const Observe& = {},
              const ObserveTone& = {}, const PlaybackProgress& = {}, double playback_gain = 1.0,
              unsigned inter_message_quiet_slots = 0, const ObservePlaybackFhss& = {},
              TransmitPower courtesy = {}, audio::ChannelMode channels = audio::ChannelMode::left_mono);
void transmit(const Profile&, const Crypto&, std::uint64_t ordinal, std::uint16_t payload,
              std::string_view device, const RadioPower&, RadioDriveReport&,
              std::stop_token = {}, const Observe& = {}, const ObserveTone& = {},
              const PlaybackProgress& = {}, double playback_gain = 1.0);

// Live random Matrix DATA until stopped. A fresh disposable key supplies
// the waveform and the random words. The independent Console Auxiliary
// always uses the public Amateur key in this mode.
// Progress is cumulative, with zero for the unknown total.
void transmit_noise(const Profile&, std::string_view device, float amplitude,
                    const std::optional<RadioPower>&, RadioDriveReport&, std::stop_token,
                    const Observe& = {}, const ObserveTone& = {}, const PlaybackProgress& = {},
                    double playback_gain = 1.0, const ObservePlaybackFhss& = {},
                    const std::optional<CarrierSettings>& carrier = {},
                    TransmitPower courtesy = {}, audio::ChannelMode channels = audio::ChannelMode::left_mono);

} // namespace datapump::matrix
