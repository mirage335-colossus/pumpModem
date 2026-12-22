#pragma once
#include "../matrix/ic7100_hardware.hpp"
#include "../ui_contract.hpp"
#include "datapump/legacy/session.hpp"
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace datapump::gui::legacy_ui {

// Console owns a fixed, operator-supplied VFO. No satellite offsets, drive
// selection or pending pass can carry over to this owner.
class ConsoleRig {
public:
    explicit ConsoleRig(std::span<ui::FieldState>,matrix_ui::SatelliteHardware = {});
    ~ConsoleRig();
    ConsoleRig(const ConsoleRig&)=delete;
    ConsoleRig& operator=(const ConsoleRig&)=delete;
    void show(bool);
    bool select(std::string_view mode);
    bool direct() const;
    void refresh(bool editable);
    void invalidate();
    // True when the caller must end the old stream, including device loss.
    bool poll(double utc,bool sending);
    bool can_send() const;
    bool configure(legacy::Settings&,bool sending);

private:
    using F=ui::Field;
    std::span<ui::FieldState> fields_;
    ui::FieldState& f(F id) const {return fields_[static_cast<std::size_t>(id)];}
    matrix_ui::SatelliteHardware hardware_;
    matrix_ui::Ic7100Usb usb_;
    std::uint64_t epoch_=0;
    std::string dial_,sideband_,serial_;
    double next_usb_=0,settle_until_=0,last_poll_=0;
    bool visible_=false,ready_=false,requested_=false,edited_=false;
    struct Playback;
    std::shared_ptr<Playback> playback_;
    void disarm();
    void release(bool restore=true);
    bool current() const;
};
}
