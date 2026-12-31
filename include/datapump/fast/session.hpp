#pragma once
#include "datapump/audio.hpp"
#include "datapump/receive_tuning.hpp"
#include "datapump/fast/profile.hpp"
#include "datapump/fast/simulation.hpp"
#include "datapump/fast/telemetry.hpp"
#include "datapump/fast/amateur_key.hpp"
#include "datapump/crypto.hpp"
#include <cstddef>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace datapump::fast {
class ReceivedFile;
struct TransmitEstimate;
inline constexpr unsigned max_loopback_audio_seconds=1200;
struct LoopbackBudget {
    std::uint64_t audio_limit_samples=0;
    double wall_limit_seconds=0;
    double estimated_seconds=0;
    // Local monotonic request deadline, including GUI source preparation.
    // Zero retains the session-relative budget for existing callers.
    std::chrono::steady_clock::time_point deadline{};
};
// Uses a local prepared-source estimate, including the waveform's terminal audio.
// The session independently recomputes this budget before transmitting.
LoopbackBudget loopback_budget(const Profile&,const SimulationSettings&,const TransmitEstimate&,bool mark_tape=false);
struct Settings {
    Profile profile;
    // Local choice: no private key selects the public zero-key cipher. Peers
    // must select the same mode. Receivers never fall back between modes.
    std::optional<Crypto> key;
    // Independent authentication credential for public zero-key operation.
    // Transmitters need private signing material. Public credentials verify asymmetric signatures.
    std::optional<AmateurKey> amateur_key;
    std::string device="default";
    // Mono selects the same device channel for capture and playback. Stereo
    // transmits on both outputs and retains first-channel capture.
    bool mono=true;
    audio::ChannelMode channel_mode=audio::ChannelMode::left_mono;
    std::uint64_t quota_bytes=256ULL*1024*1024;
    double transmit_gain=1.0;
    bool exclusive=false;
    std::optional<SimulationSettings> simulation;
    std::optional<ChannelAssumptions> receiver_assumptions;
    // SNR in the original profile reference band. Empty means unknown.
    std::optional<double> expected_snr_db;
    bool shellcode_mode=false;
    // Local acquisition hint for recorded audio replay. Empty uses live UTC.
    std::optional<std::uint64_t> receive_epoch;
    // Explicitly permit the public UTC tape timestamp opening.
    bool mark_tape=false;
    // Capture timing from a physically complete receive. Public timing also
    // requires Shellcode mode and a checksum-verified AMATEUR zeros stream.
    bool receive_time=false;
    // An independently generated signing bundle in a confidential Fast keyring.
    std::optional<AmateurKey> private_signing_key;
    // Independent suite cases can share the CPU budget across simulations.
    // Empty keeps the decoder's normal automatic worker selection.
    std::optional<unsigned> simulation_decode_threads;
    // Bound file content to the size budgeted by a local simulation suite.
    // The decoder retains its separate storage quota.
    std::optional<std::uint64_t> simulation_file_max_bytes;
    // Optional device-clock ceiling for native audio. The waveform rate is unchanged.
    std::uint32_t maximum_hardware_rate=0;
    // Explicit System default split route. Keep exclusive capture and its
    // hardware gain control while allowing other clients on the output.
    bool shared_playback=false;
    // Local capture route. The callback dates each block against the acknowledged
    // physical dial. The search radius is frozen for this receive epoch.
    audio::ReceiveTuning satellite_if{};
    double satellite_if_radius_hz=6000.;
    bool exclusive_playback() const noexcept {return exclusive&&!shared_playback;}
    const std::optional<AmateurKey>& source_signing_key() const noexcept {
        return key?private_signing_key:amateur_key;
    }
    bool permits_public_attachments() const noexcept {
        return shellcode_mode && public_audio_transfer_profile(profile.channel);
    }
};
enum class CaptureGainSeverity { none, inconclusive, failure };
struct CaptureGainReview {
    CaptureGainSeverity severity=CaptureGainSeverity::none;
    std::string_view reason;
    bool preamble=false;
};
struct ClockCorrection {
    static constexpr double application_allowance_seconds=.05;
    std::int64_t utc_microseconds;
    std::chrono::steady_clock::time_point reference;
    double uncertainty_seconds;
    bool authenticated=false;
};
struct Snapshot {
    bool active=false,transmitting=false,listening=false;
    bool physical_complete=false,complete=false,cancelled=false;
    // Local finite playback returned normally after the terminal waveform.
    // Independent of receive completion and any later worker shutdown.
    bool playback_complete=false;
    // Latched for this transfer even if the latest receiver frame lost lock.
    bool receiver_acquired=false;
    bool encrypted=false,authenticated=false,simulated=false;
    // Local generated transmission state. Ordinary receivers never set these flags.
    bool noise=false,finishing_noise=false,force_stopping_noise=false;
    // Encoded source bits submitted for playback, estimated inside a block.
    std::uint64_t noise_transmitted_bits=0;
    bool noise_first_block_complete=false;
    bool loopback_test=false;
    std::string loopback_stage;
    double loopback_audio_limit_seconds=0,loopback_wall_limit_seconds=0;
    std::uint64_t transmitted_samples=0,captured_samples=0;
    std::uint32_t capture_sample_rate=0;
    double satellite_if_radius_hz=0.;
    std::uint32_t capture_hardware_sample_rate=0,playback_hardware_sample_rate=0;
    bool decoding_stopped=false;
    std::uint64_t revision=0,source_bytes=0,intervals=0,authenticated_groups=0;
    std::uint64_t checksum_groups=0;
    std::uint64_t corrected_bytes=0,erased_bytes=0;
    std::uint64_t ldpc_frames=0,ldpc_failed_frames=0,ldpc_iterations=0,ldpc_changed_bits=0;
    std::uint64_t coding_cycles=0,failed_cycles=0,verified_bytes=0;
    std::size_t capture_queue_capacity_samples=0,peak_capture_backlog_samples=0,capture_queue_workspace_bytes=0;
    double estimated_seconds=0,transmit_fraction=0;
    double elapsed_seconds=0,goodput_bps=0,evm=0,carrier_error_hz=0,clock_error_ppm=0;
    // Public waveform acquisition epoch, including the live TX value for tape replay.
    std::optional<std::uint64_t> waveform_epoch;
    // Untrusted public tape time, released only with the complete source.
    std::optional<std::uint64_t> marked_tape_epoch;
    std::string_view receiver_backend;
    std::optional<std::uint64_t> physical_completion_input_tick;
    std::optional<ClockCorrection> clock_correction;
    std::string receive_time_status;
    std::string status="Fast mode ready",error;
    // Supplementary receive evidence captured at the failed bootstrap.
    std::string timing_diagnostic;
    std::shared_ptr<const ReceivedFile> file;
    std::shared_ptr<const ReceivedFile> sent_file;
    std::shared_ptr<const Diagnostics> diagnostics;
    std::optional<SimulationReport> simulation;
    // These record this session, including the last observed gain before the
    // provider releases its temporary hardware control.
    std::optional<double> capture_gain_db;
    std::optional<double> capture_gain_start_db;
    std::uint64_t capture_gain_adjustments=0;
    bool capture_gain_requested=false,capture_gain_active=false;
    // Keep the most serious finding even if a later gain trial succeeds.
    CaptureGainReview capture_gain_review;
    std::string_view capture_gain_trial_status;
    std::string_view capture_preamble_gain_trial_status;
    std::string_view capture_gain_startup_status;
};
// Fast owns its local audio and simulation sessions independently of other modems.
class Session {
public:
    Session();
    ~Session();
    Session(const Session&)=delete;
    Session& operator=(const Session&)=delete;
    void configure(const Settings& settings);
    // Passive ordinary-live-capture observer. Native-rate selected mono PCM
    // is borrowed until return. Empty PCM with a positive rate starts a new
    // continuous segment; empty PCM with rate zero ends capture. Keep this
    // callback bounded. Exceptions do not interrupt the foreground receiver.
    // Replacing an observer while receiving ends its previous subscription.
    void set_capture_observer(audio::CaptureMonitor observer);
    void transmit(const std::filesystem::path& source);
    // Exact UTF-8 bytes use the same source stream as files, with no type header.
    void transmit_text(const std::string& text);
    void transmit_noise();
    void listen();
    // Tests the selected source on the configured device in both directions.
    // Selected waveform impairments are applied before playback; physical
    // loss/noise and selected audio gain replace the simulated link budget.
    // Only exact, physically
    // complete reception is reported and exposed in Snapshot::file.
    void test_loopback_text(const SimulationSettings& channel,const std::string& text,
        std::optional<LoopbackBudget> budget={});
    void test_loopback_file(const SimulationSettings& channel,const std::filesystem::path& source,
        std::optional<LoopbackBudget> budget={});
    void test_loopback_noise(const SimulationSettings& channel);
    // Noise ends at source EOF and drains its terminal. Other transfers abort.
    void cancel();
    void force_stop_noise();
    Snapshot poll() const;
    void save(const std::filesystem::path& destination) const;
    // Release the session's completed file handle; history may own other copies.
    void clear_received();
    bool active() const;
    bool using_device() const;
    void close();
    bool ready_to_close() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
