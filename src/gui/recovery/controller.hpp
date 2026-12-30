#pragma once
#include "../bitmap.hpp"
#include "../matrix/ic7100_hardware.hpp"
#include "../ui_contract.hpp"
#include "../scan_station.hpp"
#include "datapump/satellite/orbit.hpp"
#include <memory>

namespace datapump::satellite {class ObservationExchange;}
namespace datapump::gui::recovery_ui {
class Controller {
public:
    Controller(matrix_ui::SatelliteHardware hardware,bool allow_radio);
    ~Controller();
    void exchange(std::shared_ptr<satellite::ObservationExchange>);
    void set_cq(std::string cq,std::string rx_lo_mhz={});
    void show(bool visible,std::optional<satellite::Site> site={},std::optional<unsigned> radius={});
    void adopt_destination(const StationDestination&);
    std::optional<ScanStation> scan_station() const;
    void poll(bool station_available);
    bool running() const;
    void stop();
    const ui::FieldState& field(ui::Field) const;
    void select(ui::Field,std::string);
    void edit(ui::Field,std::string);
    void toggle(ui::Field,bool);
    void activate(ui::Command);
    bool enabled(ui::Command) const;
    std::string command_label(ui::Command) const;
    std::uint64_t revision() const;
    BitmapSource survey_plot() const;
    std::string survey_caption() const;
    BitmapSource bitmap() const;
    std::uint64_t map_revision() const;
    void map_click(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool right=false);
    bool finish_rotation();
    bool map_drag(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool motion);
    std::string caption() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
