#pragma once
#include "ui_contract.hpp"
#include "matrix/satellite_map.hpp"

namespace datapump::gui::ui {
inline std::vector<Option> satellite_projections() {
    std::vector<Option> options{{"flat","2D map"},{"globe","3D globe"},{"sky","Planetarium"}};
    for(const auto bearing:matrix_ui::MapView::bearings)
        options.push_back({std::string(bearing),"2D zoom "+std::string(bearing)});
    return options;
}
inline bool rotatable_map(std::string_view id) {return id=="globe"||id=="sky";}
inline void satellite_rotation_choices(FieldState& rotate,std::string_view id) {
    if(id=="sky")rotate.options={{"rotate","Rotate"},{"follow","Follow satellite"},{"home","Face north"},
        {"east","Right 15°"},{"west","Left 15°"},{"opposite","Turn 180°"},
        {"up","Look up 15°"},{"down","Look down 15°"},{"zenith","Zenith"}};
    else rotate.options={{"rotate","Rotate"},{"home","Center station"},{"east","East 30°"},
        {"west","West 30°"},{"north","North 20°"},{"south","South 20°"},{"opposite","Other side"}};
    rotate.selected="rotate";rotate.enabled=rotatable_map(id);
}
}
