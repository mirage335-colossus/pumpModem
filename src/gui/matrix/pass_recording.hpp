#pragma once

#include "datapump/matrix/session.hpp"

#include <filesystem>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace datapump::gui::matrix_ui {

struct RecordingConfiguration {
    matrix::ReceiveCalibration calibration;
    std::vector<matrix::ReceiveAlternative> alternatives;
    audio::ChannelMode channels=audio::ChannelMode::left_mono;
    bool exclusive_audio=false;
};

// Safe, bounded receiver-session termination labels. Provider error strings
// are deliberately excluded because they can contain device or user data.
enum class ReceiveEndReason : std::uint8_t {
    completed,
    cancelled,
    receive_error,
    capture_overflow,
    cancelled_with_receive_error,
    cancelled_with_capture_overflow
};

// Reserves a private session directory under matrix-passes. TX journals use a
// separate prefix so that receive and transmit evidence cannot collide.
[[nodiscard]] std::filesystem::path reserve_recording_directory(std::filesystem::path path,
                                                                 bool transmit=false);

// One operator-approved, bounded receive session. The converter worker only
// copies into a bounded queue. The owned writer performs all filesystem I/O.
class PassRecording {
public:
    explicit PassRecording(const matrix::Profile&, const matrix::Search&,
                           std::filesystem::path directory = {}, RecordingConfiguration = {});
    ~PassRecording();
    PassRecording(const PassRecording&) = delete;
    PassRecording& operator=(const PassRecording&) = delete;
    void audio(const matrix::RecordedCapture&) noexcept;
    // Numeric receiver provenance only. Never stores text, DATA values or keys.
    void update(const matrix::SessionUpdate&) noexcept;
    void ending(ReceiveEndReason,matrix::ReceiveStage stage=matrix::ReceiveStage::unknown) noexcept;
    // Nonblocking. The writer drains its queue and publishes the final state.
    void request_finish() noexcept;
    // Progress of the writer. Only finish() confirms a saved recording.
    [[nodiscard]] std::uint64_t written_samples() const noexcept;
    [[nodiscard]] std::string status() const;
    [[nodiscard]] std::string finish();
    [[nodiscard]] const std::filesystem::path& directory() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Attached to one public receive session even while recording is off. Starting
// and stopping a writer never changes the receiver's audio, clocks or lock.
class ReceiveRecording {
public:
    ReceiveRecording(const matrix::Profile&,const matrix::Search&,
                     std::filesystem::path test_directory = {}, RecordingConfiguration = {});
    ~ReceiveRecording();
    ReceiveRecording(const ReceiveRecording&)=delete;
    ReceiveRecording& operator=(const ReceiveRecording&)=delete;
    bool request(bool enabled) noexcept;
    void audio(const matrix::RecordedCapture&) noexcept;
    void update(const matrix::SessionUpdate&) noexcept;
    void ending(ReceiveEndReason,matrix::ReceiveStage stage=matrix::ReceiveStage::unknown) noexcept;
    [[nodiscard]] std::string status() const;
    void request_finish() noexcept;
    [[nodiscard]] bool finished() const noexcept;
    [[nodiscard]] std::string finish();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::gui::matrix_ui
