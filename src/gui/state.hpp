#pragma once

#include "datapump/stream_codec.hpp"
#include "datapump/recovery.hpp"
#include "datapump/wrong_key_admission.hpp"
#include "utf8_policy.hpp"
#include <chrono>
#include <deque>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace datapump::live { struct PatternStep; struct Snapshot; enum class SimulationInputResult : std::uint8_t; }
namespace datapump::gui {
// Each returned byte is one exact bit, in entry order. Whitespace separates
// groups but never pads, truncates or removes leading zero bits.
Bytes parse_binary_bits(std::string_view text);

// The UI inserts only successfully decoded streams. Diagnostic sample buffers
// are displayed separately and are never retained for every received message.
class Inbox {
public:
    struct ReceptionIdentity {
        std::uint64_t signal_id=0, revision=0;
        triad::v3::WrongKeyAdmissionEvidence wrong_key_evidence;
        bool robust_reception=false;
    };
    explicit Inbox(std::size_t capacity = default_memory_limit);
    void put(StreamContent stream, std::optional<ReceptionIdentity> identity = {});
    void erase(std::string_view reception_id);
    std::vector<std::string> erase_signal(std::uint64_t signal_id);
    std::optional<std::uint64_t> revision(std::uint64_t signal_id) const;
    void clear() noexcept;
    const std::deque<StreamContent>& items() const noexcept { return items_; }
    std::vector<const StreamContent*> file_items() const;
    std::size_t size_bytes() const noexcept { return used_; }
    std::size_t capacity() const noexcept { return capacity_; }
    // Conservative retained-content charge, including capacity and metadata.
    // apply_receptions shares this budget with Signals; standalone put keeps
    // its historical payload-capacity contract.
    std::size_t retained_bytes() const noexcept;
    bool discard_oldest() noexcept;
    const ReceptionIdentity* identity(const Message&) const noexcept;
private:
    std::size_t capacity_;
    std::size_t used_ = 0;
    std::deque<StreamContent> items_;
    // Ownership lives as long as the cached source, independently of the
    // shorter visible row history, and shares the cache's item bound.
    std::map<std::array<std::uint8_t,16>,ReceptionIdentity> identities_;
};

// Every hardware transmission shares the six-second symbol-absence separation.
// Simulation supplies its separation as actual sampled silence.
class TransmissionPolicy {
public:
    using Clock = std::chrono::steady_clock;
    void started(bool simulation, bool encrypted, Clock::time_point now = Clock::now(), bool force = false);
    void finished(Clock::time_point now = Clock::now()) noexcept;
    void abort_start() noexcept;
    std::chrono::milliseconds remaining(bool simulation, bool encrypted,
                                         Clock::time_point now = Clock::now()) const noexcept;
private:
    bool active_ = false;
    bool active_hardware_output_ = false;
    Clock::time_point next_hardware_{};
};

struct PlotUpdate {
    bool update_plots = false;
    bool append_waterfall = false;
    bool clear_waterfall = false;
};
// Each chronological replay frame is displayed once. Repeated UI polls do not
// append duplicate spectrum rows, and a new replay starts a fresh waterfall.
class PlotReplayPolicy {
public:
    PlotUpdate observe(std::uint64_t sequence, std::uint64_t transmission_id,
                       bool replay, std::size_t replay_frame = 0);
    void reset() noexcept { *this = {}; }
private:
    std::optional<std::uint64_t> sequence_, transmission_;
    std::optional<std::size_t> replay_frame_;
    bool replaying_ = false;
};
std::string format_bit_rate(double bits_per_second);
// Names are comma-separated in the generation dialog. The keyfile codec
// validates printable UTF-8, uniqueness and its production format limits.
std::vector<std::string> key_entry_names(std::string_view text);
// Numbered labels identify named entries in the loaded keyfile.
// Labels are literal UTF-8. Native menu escaping belongs in the adapter.
std::vector<std::string> key_choice_labels(std::span<const std::string> names);
// An absolute, percent-encoded file URI for the native directory launcher.
// No command string is constructed and no keyfile content is exposed.
std::string folder_uri(const std::filesystem::path& directory);

struct SignalLine {
    std::uint64_t id = 0;
    double frequency_hz = 0;
    std::string text;
    bool validated = false;
    std::string reception_id;
    bool text_message = true;
    std::optional<double> preamble_received_percent = std::nullopt;
    std::optional<StreamBitAccuracy> pre_fec_accuracy = std::nullopt;
    bool binary = false;
    bool complete = false;
    std::size_t received_bits = 0;
    std::size_t expected_bits = 0;
    std::optional<double> pattern_score;
    // Exact retained transport bits for decoded pattern text, independently
    // of its message bytes. Empty means the original bits are unavailable.
    std::string raw_bits;
    std::size_t missing_symbols = 0;
    StreamFecStats fec_stats;
    // A stronger competing receive profile may replace even a completed
    // interpretation while retaining this reception's row identity.
    std::uint64_t revision = 0;
    transfer::RecoveryProgress recovery_progress;
    bool helper_carrier = false;
    triad::v3::WrongKeyAdmissionEvidence wrong_key_evidence;
    bool robust_reception = false;
    live::SimulationInputResult simulation_input_result{};
    bool simulation_raw_input = false;
};
using WrongKeyAdmission = triad::v3::WrongKeyAdmission;
std::optional<bool> pattern_browser_pass(const live::PatternStep&, WrongKeyAdmission);
std::string admission_filter_label(WrongKeyAdmission);
bool admission_visible(const triad::v3::WrongKeyAdmissionEvidence&, WrongKeyAdmission);
std::string admission_label(const triad::v3::WrongKeyAdmissionEvidence&, WrongKeyAdmission);
bool signal_visible(const SignalLine&, WrongKeyAdmission);
bool file_visible(const Inbox&, const Message&, WrongKeyAdmission);
bool signal_byte_aligned(const SignalLine& line);
std::string signal_display_text(const SignalLine& line, bool shellcode = false);
// Single-line browser preview. Full text and clipboard retain permitted LF.
std::string signal_display_row_text(const SignalLine& line, bool shellcode = false);
std::string signal_status_label(const SignalLine& line);
std::string signal_gap_label(const SignalLine& line);
std::string signal_repair_label(const SignalLine& line);
std::string signal_recovery_label(const SignalLine& line);
std::string signal_preamble_label(const SignalLine& line);
std::string signal_data_label(const SignalLine& line);
// Pending decoder observations can be replaced as more symbols/parity arrive.
// Verified streams have clipboard lookup identities. Complete raw binary
// observations use a text/byte view when byte-aligned and an exact bit-string
// path otherwise. Neither raw view has a stream/authentication ID. Helper
// diagnostics may be copied as displayed text, even while pending.
class Signals {
public:
    static constexpr std::size_t maximum_records = 4096;
    bool update(SignalLine line);
    // Merged row identities stay retired within the bounded display history.
    void erase(std::uint64_t id);
    bool retired(std::uint64_t id) const noexcept;
    void clear() noexcept { lines_.clear(); retired_ids_.clear(); }
    const std::deque<SignalLine>& lines() const noexcept { return lines_; }
    std::size_t retained_bytes() const noexcept;
    bool discard_oldest() noexcept;
    std::optional<std::string> copy_id(std::size_t index) const;
    std::optional<std::string> copy_bits(std::size_t index) const;
    std::optional<std::string> copy_raw_bits(std::size_t index) const;
    std::optional<std::string> copy_text(std::size_t index, bool shellcode = false) const;
    std::optional<Bytes> copy_bytes(std::size_t index) const;
private:
    std::deque<SignalLine> lines_;
    std::deque<std::uint64_t> retired_ids_;
};

// Apply one receiver poll on the UI thread: retract superseded content before
// adding completed sources. Update touched rows in place; a pending bit does
// not copy the full retained reception history.
void apply_receptions(Inbox& inbox, Signals& signals, live::Snapshot& snapshot);

std::string id_label(const Message& message);
std::string display_label(std::string_view text);
}
