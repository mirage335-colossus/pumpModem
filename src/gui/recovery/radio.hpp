#pragma once
#include "../matrix/ic7100_hardware.hpp"
#include "plan.hpp"
#include <cstdint>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::gui::recovery_ui {
struct Recording {
    double start_utc=0,usb_dial_hz=0;
    std::vector<float> pcm;
};

// One worker owns a paired serial port and codec. Calls are serialized.
// Neither capture nor a reconnect can initiate or repeat a transmission.
class Radio {
public:
    explicit Radio(matrix_ui::SatelliteHardware hardware);
    ~Radio();
    Radio(const Radio&)=delete;
    Radio& operator=(const Radio&)=delete;
    Recording capture(unsigned target,double usb_dial_hz,std::stop_token);
    // Keep the Auto selection separate from its already quantized opening
    // watts. A fixed and an automatic probe can request the same RF setting.
    void transmit(unsigned target,double uplink_tone0_hz,double watts,std::string_view message,std::stop_token,
                  bool automatic=false);
    // One explicitly scheduled unknown-frequency FT4 CQ. The tone-zero RF
    // must be chosen from the bounded window; this does not infer an orbit.
    void transmit_discovery(ProbeWindow,double tone0_hz,double watts,std::string_view message,std::stop_token);
    // Conservative elapsed interval from requesting PTT through returning
    // to RX, including a failed handoff. Read after transmit, even on error.
    double last_keyed_seconds() const noexcept {return last_keyed_;}
    const std::string& last_drive() const noexcept {return last_drive_;}
    std::uint64_t receiver_tag() const;
    void stop();
private:
    std::uint64_t tune(unsigned target,satellite::RigPlan,std::stop_token,bool discovery_probe=false);
    void transmit_plan(unsigned target,satellite::RigPlan,std::string_view,std::stop_token,bool automatic);
    matrix_ui::SatelliteHardware hardware_;
    matrix_ui::Ic7100Usb usb_;
    std::optional<unsigned> target_;
    satellite::RigPlan previous_;
    double last_keyed_=0;
    std::string last_drive_;
};
}
