#pragma once
#include "../ui_contract.hpp"
#include "../bitmap.hpp"
#include "../matrix/ic7100_mixer.hpp"
#include "clock_control.hpp"
#include "datapump/audio.hpp"
#include "datapump/receive_tuning.hpp"
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>
#include <utility>
namespace datapump::gui::fast_ui {
// Owns fast settings, key loading, file selections and the independent session.
// The mode host supplies exclusive audio acquisition; no toolkit enters here.
class Controller {
public:
    explicit Controller(std::function<bool()> acquire_audio,bool simulation_only=false,
                        std::optional<ClockControl> clock_control=std::nullopt);
    ~Controller();
    void poll();
    void suspend();
    void resume();
    bool suspending() const;
    // Selected Fast mode keeps receiving until explicitly paused.
    void set_selected(bool selected);
    void set_developer_mode(bool enabled);
    void set_shellcode_mode(bool enabled);
    void set_devices(const std::vector<audio::Device>& devices);
    // A radio owns both directions while paired. An empty device means the
    // radio is still connecting. Only nullopt allows the ordinary audio route.
    // A paired radio may still receive while using its mic or an RX-only pass.
    void set_radio_audio(std::optional<std::string> device,bool can_play=true,
                         audio::ReceiveTuning tuning={},std::uint64_t epoch=0,double radius_hz=0.);
    // A borrowed satellite route leaves PTT with the operator. Only its
    // paired playback reference may be held during a live send.
    void set_satellite_drive(std::optional<matrix_ui::Ic7100BorrowedDrive>);
    double satellite_search_radius() const;
    // Declared C/N0 (dB-Hz) and reserve over Fast's admitted preset (dB).
    std::optional<std::pair<double,double>> virtual_link_budget() const;
    // Explicit station choices override per-profile defaults across changes.
    void set_station_field(ui::Field fast_field,std::string value);
    // Passive native-rate live input; see fast::Session's segment events.
    void set_capture_observer(audio::CaptureMonitor observer);
    void close();
    bool ready_to_close() const;
    bool active() const;
    bool transmitting() const;
    // Physical audio ownership or a queued live-audio reservation, including
    // capture shutdown and short key-entropy capture. Simulations return false.
    bool using_device() const;
    ui::SimulationStartup simulation_startup() const;
    void edit(ui::Field,std::string);
    void select(ui::Field,std::string);
    void toggle(ui::Field,bool);
    void activate(ui::Command);
    bool enabled(ui::Command) const;
    std::string transmit_disabled_reason(ui::Command) const;
    std::string command_label(ui::Command,bool include_suite_estimate=true) const;
    const ui::FieldState& field(ui::Field) const;
    void complete_service(ui::ServiceResult);
    std::vector<ui::ServiceRequest> take_services();
    std::vector<ui::ServiceCompletion> take_service_completions();
    void report_error(std::string);
    std::uint64_t revision() const;
    BitmapSource bitmap(ui::Bitmap) const;
    std::uint64_t bitmap_revision(ui::Bitmap) const;
    std::string bitmap_caption(ui::Bitmap,unsigned width=640) const;
    std::string bitmap_title(ui::Bitmap) const;
private:
    struct Impl;
    explicit Controller(const Impl& draft);
    void advance_suite();
    void advance_simulation_suite();
    void calculate_suite_estimates(std::stop_token);
    void poll_suite_estimates();
    std::unique_ptr<Impl> impl_;
};
}
