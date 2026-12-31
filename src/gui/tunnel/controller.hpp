#pragma once
#include "../bitmap.hpp"
#include "../matrix/ic7100_hardware.hpp"
#include "../scan_station.hpp"
#include "../virtual_pass.hpp"
#include "../ui_contract.hpp"
#include <chrono>
#include <memory>
#include <optional>

namespace datapump::satellite {class ObservationExchange;}
namespace datapump::tunnel {class Mission;}
namespace datapump::gui {class SatelliteClock;}
namespace datapump::gui::tunnel_ui {
class Controller {
public:
    explicit Controller(matrix_ui::SatelliteHardware hardware={}, bool allow_radio=false);
    ~Controller();
    void exchange(std::shared_ptr<satellite::ObservationExchange>);
    void show(bool visible, std::optional<satellite::Site> site={}, std::string callsign={},
              bool save_predictions=false,unsigned radius_miles=5,
              std::chrono::steady_clock::time_point chosen={},bool managing=false);
    void poll(bool station_available);
    void station_callsign(std::string_view);
    // A valid default Self location works for RF even without a user edit.
    std::optional<satellite::Site> radio_site() const;
    std::optional<ScanStation> scan_station() const;
    std::vector<PassTarget> virtual_pass_targets() const;
    StationDestination station_destination() const;
    void adopt_destination(const StationDestination&);
    void radio_input(bool manual,std::string device,std::string channels,std::uint64_t shift_hz,double shift_ppm=.5);
    bool passive() const;
    const char* listen_label() const;
    void service_clock(SatelliteClock&,bool armed,bool visible,double host_utc);
    void stop();
    bool running() const;
    // Borrowed only for the synchronous Files review or save.
    tunnel::Mission* prediction_draft();
    const ui::FieldState& field(ui::Field) const;
    void select(ui::Field,std::string);
    void edit(ui::Field,std::string);
    void toggle(ui::Field,bool);
    void activate(ui::Command);
    bool enabled(ui::Command) const;
    std::string transmit_disabled_reason(ui::Command) const;
    std::string clipboard_text(std::string_view id) const;
    void report_error(std::string message);
    std::vector<ui::ServiceRequest> take_services();
    std::vector<ui::ServiceCompletion> take_service_completions();
    void complete_service(ui::ServiceResult);
    std::uint64_t revision() const;
    std::uint64_t bitmap_revision(ui::Bitmap) const;
    bool seek(int position,bool dragging);
    BitmapSource bitmap(ui::Bitmap,bool expanded=false) const;
    void dismiss_map();
    bool map_drag(unsigned x,unsigned y,unsigned width,unsigned height,bool motion);
    bool finish_rotation();
    void map_click(unsigned x,unsigned y,unsigned width,unsigned height,
                   std::uint64_t revision,bool expanded,bool right);
    struct Profile {std::string mode,dial,device;};
    Profile profile() const;
    std::string caption(ui::Bitmap) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
