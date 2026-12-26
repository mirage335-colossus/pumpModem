#include "../src/gui/legacy/satellite_map.hpp"
#include "../src/gui/matrix/satellite_globe.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace datapump;
using namespace datapump::gui;

namespace {
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}

void anonymous_predictions_are_mapped_and_selectable() {
    constexpr double utc=1798070400.;
    constexpr unsigned width=801,height=401;
    const satellite::Site home{30.503322,-97.801092,275};
    std::map<int,satellite::Orbit> unknown;
    unknown.emplace(7,satellite::Orbit::from_mean_elements(
        99007,utc,51.6,123.4,.001,42.,219.,15.2));
    double map_utc=utc;
    auto at=unknown.at(7).at(map_utc,home);
    for(unsigned i=0;i<1800&&(!at||at->elevation_deg<25.);++i) {
        map_utc+=30.;
        at=unknown.at(7).at(map_utc,home);
    }
    check(at&&at->elevation_deg>=25.,"Unknown orbit had no usable overhead map sample");

    legacy_ui::SatelliteMap map;
    map.update_unknown(map_utc,home,5,unknown,7);
    check(map.fresh(map.revision()),"Unknown map was not published");
    const auto viewport=legacy_ui::map_viewport(width,height);
    const auto x=unsigned(std::lround(viewport.x+(at->longitude_deg+180.)*(viewport.width-1)/360.));
    const auto y=unsigned(std::lround(viewport.y+(90.-at->latitude_deg)*(viewport.height-1)/180.));
    check(map.target(x,y,width,height)==7,"Flat map did not return its anonymous local ID");
    check(map.caption().find("Visibility ≥ 5°")!=std::string::npos,
          "Unknown track map omitted geometric coverage context");

    map.set_view("globe",home,unknown,{});
    matrix_ui::MapView view{true,home.latitude_deg,home.longitude_deg,1};
    const matrix_ui::SatelliteGlobe camera(width,height,view,{});
    const auto point=camera.project(camera.orbit,at->latitude_deg,at->longitude_deg,at->altitude_km);
    check(map.target(unsigned(std::lround(point.x)),unsigned(std::lround(point.y)),width,height)==7,
          "Globe did not retain anonymous track pin selection");

    // Changing to an empty standard catalog view must clear all anonymous pins
    // before ordinary catalog indices are interpreted again.
    map.update(utc,home,5,{}, {}, {}, {},false,false);
    check(!map.target(unsigned(std::lround(point.x)),unsigned(std::lround(point.y)),width,height),
          "Anonymous pin survived a switch to an empty standard map");
}
}

int main() try {
    anonymous_predictions_are_mapped_and_selectable();
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';return 1;
}
