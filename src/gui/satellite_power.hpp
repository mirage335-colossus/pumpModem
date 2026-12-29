#pragma once
#include "ui_contract.hpp"
#include "datapump/satellite/uplink.hpp"

#include <optional>
#include <string_view>

namespace datapump::gui::ui {
inline constexpr char satellite_auto_power_id[]="auto";
inline constexpr char satellite_geo_power_id[]="0.1";

struct SatellitePowerOption {
    const char* id;
    const char* label;
    satellite::TxPower power;
};

inline constexpr SatellitePowerOption satellite_power_menu[]={
    {satellite_auto_power_id,"Auto",{}},
    {"auto400","Auto 400%",{0,4}},{"auto200","Auto 200%",{0,2}},
    {"auto150","Auto 150%",{0,1.5}},{"auto125","Auto 125%",{0,1.25}},
    {"auto75","Auto 75%",{0,.75}},{"auto50","Auto 50%",{0,.5}},
    {"1500","1.5kW",{1500}},{"150","150W",{150}},{"50","50W",{50}},
    {"40","40W",{40}},{"35","35W",{35}},{"30","30W",{30}},
    {"25","25W",{25}},{"20","20W",{20}},{"15","15W",{15}},
    {"10","10W",{10}},{"4","4W",{4}},{"1","1W",{1}},
    {"0.5","500mW",{.5}},{"0.35","350mW",{.35}},
    {satellite_geo_power_id,"100mW",{satellite::geo_default_watts}},
    {"0.05","50mW",{.05}},{"0.01","10mW",{.01}},{"0.004","4mW",{.004}},
    {"0.002","2mW",{.002}},{"0.001","1mW",{.001}},
    {"0.00003","30uW",{30e-6}},{"0.000001","1uW",{1e-6}}
};

inline std::optional<satellite::TxPower> satellite_power_selection(std::string_view id) {
    for(const auto& entry:satellite_power_menu)
        if(id==entry.id)return entry.power;
    return {};
}

inline std::vector<Option> satellite_gain_options() {
    std::vector<Option> options;
    for(int db=-12;db<=40;++db)
        options.push_back({std::to_string(db),std::to_string(db)+" dBi"});
    return options;
}

inline std::vector<Option> satellite_power_options(bool geo=false) {
    std::vector<Option> options;
    for(const auto& entry:satellite_power_menu)
        if(!geo||!entry.power.automatic())options.push_back({entry.id,entry.label});
    return options;
}
} // namespace datapump::gui::ui
