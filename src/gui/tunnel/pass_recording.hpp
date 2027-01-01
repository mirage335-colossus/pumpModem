#pragma once

#include "field_search.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace datapump::gui::tunnel_ui {

// Bounded, opt-in evidence capture for one Satellite Tunnel pass. Audio is
// the exact mono 48 kHz float stream delivered by Radio before demodulation.
// Disk writes happen on the owned worker, never on the receiver or PTT path.
class PassRecording {
public:
    // A full Rapid echo pass can report thousands of scheduled, fitted
    // and control decisions in addition to the transmission journal.
    static constexpr std::size_t event_limit=16'384;
    // An explicit path is created as a new run directory for tests/operators.
    // An empty path chooses an exclusive directory under the normal user data.
    explicit PassRecording(std::filesystem::path directory={});
    ~PassRecording();
    PassRecording(const PassRecording&)=delete;
    PassRecording& operator=(const PassRecording&)=delete;

    // One raw radio block, at most one second. Contention/queue loss is
    // counted and causes an explicit discontinuity on the next saved block.
    // A view describes the additional IF projection completed on this block.
    using Correction=std::optional<std::pair<double,double>>;
    void audio(double utc,double dial_hz,std::string_view mode,bool discontinuity,
               std::span<const float> pcm,Correction correction={},
               std::optional<FieldSearch::Projection> view={}) noexcept;
    // One bounded UTF-8 status row. Control characters are escaped and
    // overflow is reported at finish and in events.log.
    void event(std::string_view text) noexcept;
    // Preserve the corrected UTC associated with the originating session
    // event, even when the disk writer drains the FIFO later.
    void event(double utc,std::string_view text) noexcept;
    [[nodiscard]] std::string status() const;
    // Drain and close once. Returns directory and any missing audio/events.
    [[nodiscard]] std::string finish();
    [[nodiscard]] const std::filesystem::path& directory() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::gui::tunnel_ui
