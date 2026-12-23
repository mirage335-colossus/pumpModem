#pragma once
#include "ui_contract.hpp"
#include "datapump/satellite/uplink.hpp"

namespace datapump::gui::ui {
// Keep the numeric ID used by Matrix planning and calibration. With USB
// control it selects Auto regardless of band. On manual dials it means 40 W.
inline constexpr char satellite_auto_power_id[]="40";

inline std::vector<Option> satellite_gain_options() {
    std::vector<Option> options;
    for(int db=-12;db<=40;++db)
        options.push_back({std::to_string(db),std::to_string(db)+" dBi"});
    return options;
}

inline std::vector<Option> satellite_power_options(bool usb_control) {
    std::vector<Option> options={{"0.000001","1 µW"},{"0.00003","30 µW"},{"0.001","1 mW"},{"0.002","2 mW"},
        {"0.01","10 mW"},{"0.05","50 mW"},{"0.1","100 mW"},{"0.35","350 mW"},{"0.5","500 mW"}};
    if(usb_control)options.insert(options.begin(),Option{satellite_auto_power_id,"Auto"});
    for(int watts:{1,2,3,4,5,10,15,20,25,30,35,40,50,75,100}) {
        if(usb_control&&watts>satellite::satellite_power_limit_threshold_watts)break;
        const auto id=std::to_string(watts);
        options.push_back({id,id+" W"});
    }
    return options;
}
} // namespace datapump::gui::ui
