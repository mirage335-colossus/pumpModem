#pragma once

#include "ic7100_mixer.hpp"
#include "datapump/matrix/modem.hpp"
#include "datapump/satellite/monitor.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace datapump::gui::matrix_ui {

enum class TxStopReason : std::uint8_t {
    none,operator_cancel,station_changed,clock_changed,pair_timeout,missed_opening,
    launch_expired,tracking_changed,link_blocked,predictions_changed,preflight_failed,closed
};

// The final observed prerequisite, independent of why a launch was stopped.
// This closed set is safe to persist. Never copy arbitrary radio status text.
enum class TxWait : std::uint8_t {
    none, pairing, quiet, receiver_shutdown, duplex_capture, pep, channel_power,
    split_drive, capture_shutdown, preparation
};
std::string_view tx_wait_label(TxWait) noexcept;

// Numeric and bounded category evidence for one scheduled TX. Snapshot display
// strings are intentionally not part of the serialized contract.
struct TransmitRecording {
    unsigned norad=0;
    double queued_utc=0,planned_end_utc=0,latest_end_utc=0;
    matrix::UtcTime opening{};
    std::optional<double> prepared_utc,authorized_utc;
    std::optional<double> playback_gain,grid_seconds;
    std::optional<unsigned> courtesy_percent;
    std::optional<bool> automatic_courtesy,automatic_power;
    std::optional<matrix::UtcTime> data_start;
    std::optional<std::uint64_t> data_ordinal;
    bool waveform_complete=false,cancelled=false,playback_error=false,station_fault=false;
    TxStopReason stop_reason=TxStopReason::none;
    TxWait waiting_at_stop=TxWait::none;
    std::uint64_t frames=0;
    Ic7100TransmitSnapshot observation;
    std::shared_ptr<satellite::TransmitMeterLog> meters=std::make_shared<satellite::TransmitMeterLog>();
};

// Writes one bounded numeric TX journal after unkey. Returns a concise status
// with the reserved path; failures are categorized without exposing exception
// text, device paths, snapshot strings, profile contents, or message data.
[[nodiscard]] std::string save_transmit_recording(const TransmitRecording&,
                                                   std::filesystem::path directory={});

} // namespace datapump::gui::matrix_ui
