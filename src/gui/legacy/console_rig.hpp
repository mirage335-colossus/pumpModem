#pragma once
#include "../matrix/ic7100_hardware.hpp"
#include "../ui_contract.hpp"
#include "datapump/legacy/session.hpp"
#include "datapump/legacy/frequencies.hpp"
#include "datapump/satellite/receive_path.hpp"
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
    void receive_path(satellite::ReceivePath);
    std::uint64_t if_dial() const {return wide()&&current(true)?physical_if_hz_:0;}
    std::uint64_t if_epoch() const {return if_dial()&&hardware_.monitor?hardware_.monitor->connection_epoch():0;}
    audio::ReceiveTuning if_tuning() const;
    bool direct() const;
    std::string radio_audio(bool operator_ptt) const {return current(operator_ptt)?usb_.pcm:std::string{};}
    bool operator_audio_tx() const;
    std::string radio_dial() const {return scanning_?scan_dial_:f(F::legacy_dial).text;}
    std::string radio_mode() const {return scanning_?scan_sideband_:f(F::legacy_sideband).selected;}
    void refresh(bool editable);
    void invalidate();
    // True when the caller must end the old stream, including device loss.
    bool poll(double utc,bool sending);
    bool can_send() const;
    bool configure(legacy::Settings&,bool sending);
    // Receive-only scanning borrows the same serial and USB audio owner.
    // The caller stops the previous capture before changing the preset.
    bool scan_prepare(const legacy::Frequency&,std::string_view serial);
    void scan_finish();
    bool take_scan_warning() {const bool result=scan_warning_;scan_warning_=false;return result;}
    bool scan_tuned() const;
    std::string_view scan_serial() const {return serial_;}
    bool scan_ptt() const;

private:
    using F=ui::Field;
    std::span<ui::FieldState> fields_;
    ui::FieldState& f(F id) const {return fields_[static_cast<std::size_t>(id)];}
    matrix_ui::SatelliteHardware hardware_;
    matrix_ui::Ic7100Usb usb_;
    std::uint64_t epoch_=0,physical_if_hz_=0;
    std::string dial_,sideband_,serial_;
    std::string scan_dial_,scan_sideband_;
    double next_usb_=0,settle_until_=0,last_poll_=0;
    bool visible_=false,ready_=false,requested_=false,edited_=false,scanning_=false,scan_warning_=false;
    bool time_=false,scan_time_=false,force_if_=false;
    bool wide() const {return force_if_&&!time_&&(sideband_=="USB"||sideband_=="LSB");}
    struct Playback;
    std::shared_ptr<Playback> playback_;
    void disarm();
    satellite::RadioRelease release(bool restore=true);
    bool current(bool operator_ptt=false) const;
    bool time_selected() const;
};
}
