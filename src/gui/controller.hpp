#pragma once
#include "ui_contract.hpp"
#include "datapump/audio.hpp"
#include "datapump/crypto.hpp"
#include <memory>
#include <optional>

namespace datapump::gui {
// Shared keyfile services and audio-device discovery. Modem controllers own
// their receiver, transmitter and stream state independently.
class Controller {
public:
    explicit Controller(bool discover_devices=true);
    ~Controller();
    Controller(const Controller&) = delete;
    Controller& operator=(const Controller&) = delete;
    void start();
    // Screensaver releases pending audio work and defers device discovery.
    void suspend();
    void resume();
    bool suspending() const;
    // Entropy capture is admitted only while all modem audio is idle.
    void poll(bool keyfile_audio_idle=true,std::optional<std::string> radio_audio={});
    void close();
    bool closing() const;
    bool ready_to_close() const;
    bool can_start_audio() const;
    void select(ui::Field field, std::string option_id);
    void activate(ui::Command command);
    void complete_service(ui::ServiceResult result);
    std::vector<ui::ServiceRequest> take_services();
    std::vector<ui::ServiceCompletion> take_service_completions();
    const ui::FieldState& field(ui::Field field) const;
    bool enabled(ui::Command command) const;
    std::string command_label(ui::Command command) const;
    std::optional<Crypto> selected_matrix_key() const;
    bool matrix_key_ready() const;
    std::uint64_t matrix_key_revision() const;
    std::string_view matrix_key_security() const;
    const std::string& matrix_key_status() const;
    const std::vector<audio::Device>& audio_devices() const;
    std::uint64_t revision() const;
    void report_error(std::string message);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
