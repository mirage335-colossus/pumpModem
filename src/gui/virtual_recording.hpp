#pragma once

#include "matrix/ic7100_hardware.hpp"
#include "datapump/virtual_radio/archive.hpp"
#include "ui_contract.hpp"
#include <array>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

namespace datapump::gui {

// The recorder is deliberately a separate page owner. It can only start an
// explicitly bounded receive capture after the page and physical radio are
// both selected. Its worker joins before the owner releases the radio.
class VirtualRecording {
public:
    struct Hooks {
        std::function<std::vector<std::int16_t>(const virtual_radio::Entry&,std::stop_token)> capture_samples;
        std::function<void(const virtual_radio::Clip&,std::span<const std::int16_t>)> append;
    };
    explicit VirtualRecording(matrix_ui::SatelliteHardware hardware,Hooks hooks={});
    ~VirtualRecording();
    VirtualRecording(const VirtualRecording&) = delete;
    VirtualRecording& operator=(const VirtualRecording&) = delete;

    void view(bool selected, bool physical_ic7100);
    void select(ui::Field field, std::string value);
    const ui::FieldState& state(ui::Field field) const;
    void tick();
    void stop() noexcept;
    bool running() const noexcept;

private:
    using F=ui::Field;
    matrix_ui::SatelliteHardware hardware_;
    Hooks hooks_;
    mutable std::mutex mutex_;
    std::array<ui::FieldState,4> fields_;
    std::jthread worker_;
    std::atomic<bool> active_{false};
    bool selected_=false, physical_=false, consent_=false;
    std::string csv_;
    std::string status_;
    ui::TextTone status_tone_=ui::TextTone::normal;
    static constexpr std::size_t first=static_cast<std::size_t>(F::virtual_recording_csv);
    ui::FieldState& f(F field);
    const ui::FieldState& f(F field) const;
    void start();
    void capture(std::stop_token);
    void publish(std::string status,ui::TextTone tone=ui::TextTone::normal);
};

}
