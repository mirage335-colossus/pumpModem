#include "../src/gui/virtual_pass.hpp"
#include "virtual_settings.hpp"
#include "fast/controller.hpp"
#include "legacy/controller.hpp"
#include "matrix/controller.hpp"
#include "tunnel/controller.hpp"
#include "transceiver.hpp"
#include "datapump/virtual_radio/station.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace datapump::satellite;
using namespace datapump::gui;

void check(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}
void matrix_relay_identity() {
    using F=ui::Field;
    const auto elements=builtin_elements().at(39444);
    const Orbit orbit(elements.line1,elements.line2);
    const auto utc=orbit.epoch_utc();
    const auto overhead=orbit.at(utc,{});
    check(overhead.has_value(),"missing AO-73 geometry");
    const auto no_audio=[] {return false;};
    auto hardware=std::make_shared<matrix_ui::SatelliteHardware>();
    hardware->discover=[](auto,auto){return matrix_ui::Ic7100Usb{};};
    legacy_ui::Controller legacy(no_audio,{},*hardware);
    fast_ui::Controller fast(no_audio);
    tunnel_ui::Controller tunnel(*hardware);
    matrix_ui::Controller matrix(no_audio,{},false,{},[&]{return utc;},hardware);
    const auto relay=[&] {
        return virtual_settings(legacy,matrix,fast,tunnel,"matrix",true,true).norad;
    };
    matrix.selected(true);
    matrix.satellite_page(true);
    matrix.select(F::satellite_rig,"manual");
    matrix.select(F::satellite_operation,"listen");
    matrix.edit(F::satellite_latitude,std::to_string(overhead->latitude_deg));
    matrix.edit(F::satellite_longitude,std::to_string(overhead->longitude_deg));
    matrix.activate(ui::Command::satellite_set_site);
    const auto modes=catalog();
    const auto ao73=std::ranges::find(modes,39444,&Mode::norad)-modes.begin();
    matrix.select(F::satellite_target,"mode-"+std::to_string(ao73));
    check(relay()==39444,"explicit Matrix selection lost AO-73");
    matrix.select(F::satellite_target,"auto");
    check(matrix.radio_index()==ao73&&relay()==39444,
          "Auto lost AO-73 where the receiver dial also falls in AO-7 B");
    matrix.select(F::satellite_target,"ao7-pair");
    check(matrix.radio_index()&&relay()==7530,"AO-7 dual-mode selection lost its relay identity");
    matrix.select(F::satellite_operation,"preview");
    matrix.select(F::satellite_target,"auto");
    check(!matrix.radio_index()&&!relay(),"Auto retained a stale relay with no active tuning");
    matrix.selected(false);
    namespace vr=datapump::virtual_radio;
    vr::start_host();
    struct Stop {~Stop(){vr::stop();}} stop;
    Transceiver station(fast,legacy,matrix,false,true,true);
    station.view("tunnel",ui::Page::tunnel_satellite,true);
    station.tunnel_profile("FM-D TX","145825000",std::string(vr::device_id),true);
    const auto acc=station.field(F::transceiver_time_acceleration);
    check(!acc.options.empty()&&acc.options.front().id=="reset"&&
          acc.options.front().label=="Reset","Clock reset is not the first acceleration action");
    check(acc.visible&&acc.enabled&&std::ranges::any_of(acc.options,[](const auto& item) {
        return item.id=="skip"&&item.enabled;
    }),"Tunnel disabled the host clock while armed or keyed");
    const auto radio=station.field(F::transceiver_radio);
    const auto offered=[&](std::string_view id) {
        const auto option=std::ranges::find(radio.options,id,&ui::Option::id);
        return option!=radio.options.end()&&option->enabled;
    };
    check(radio.enabled&&offered("virtual-guest")&&!offered("manual")&&!offered("virtual-host")&&
          !station.field(F::transceiver_added_noise).enabled,
          "Keyed host did not offer only the safe extra guest action");
    matrix.close();
}
int main() try {
    matrix_relay_identity();
    const auto elements=builtin_elements().at(44909);
    const Orbit orbit(elements.line1,elements.line2);
    constexpr double now=1800000000.;
    const auto future=orbit.at(now+600.,{});
    check(future.has_value(),"missing deterministic fixture position");
    const Site site{future->latitude_deg,future->longitude_deg,0};
    const std::vector<PassTarget> targets{{44909,orbit,site,{},5,true}};
    const auto first=next_enabled_pass_start(targets,now,7200);
    check(first&&*first>now,"enabled target produced no future pass rise");
    const std::vector<PassTarget> subset{{44909,orbit,site,{},5,false},
                                         {44909,orbit,site,{},5,true}};
    const auto selected=next_enabled_pass_start(subset,now,7200);
    check(selected&&std::abs(*selected-*first)<1e-3,
          "disabled target changed the next enabled subset's pass");
    const auto later_position=orbit.at(now+1800.,{});
    check(later_position.has_value(),"missing second fixture position");
    PassTarget later{44909,orbit,{later_position->latitude_deg,later_position->longitude_deg,0},{},5,true};
    const auto second=next_enabled_pass_start(std::span(&later,1),now,7200);
    check(second&&*second>*first+100,"second rise is not distinct");
    std::vector<PassTarget> candidates{later,targets.front()};
    check(next_enabled_pass_start(candidates,now,7200)==first,"search stopped at first listed satellite");
    candidates.back().enabled=false;
    check(next_enabled_pass_start(candidates,now,7200)==second,"disabled earlier rise was selected");
    std::vector<PassTarget> below_horizon{later};
    below_horizon.front().minimum_elevation_deg=-5;
    const auto low=next_enabled_pass_start(below_horizon,now,7200);
    check(low&&*low<*second,"Legacy negative elevation cutoff was ignored");
    const auto repeated=next_enabled_pass_start(targets,*first);
    check(repeated&&*repeated>*first+1.,"immediate repeat selected the same crossing");
    const auto active_start=next_enabled_pass_start(targets,*first+1,7*86400.);
    check(active_start&&*active_start>*first+1,
          "automatic selection during an active pass did not advance to another rise");
    const auto geo_elements=builtin_elements().at(43700);
    const Orbit geo(geo_elements.line1,geo_elements.line2);
    const std::vector<PassTarget> continuous{{43700,geo,{0,26,0},{},5,true}};
    check(!next_enabled_pass_start(continuous,now,86400),"continuous GEO acquired a fictitious rise");
    const std::vector<PassTarget> no_enabled_modes;
    check(!next_enabled_pass_start(no_enabled_modes,now,7200),
          "Matrix tab with no enabled satellite selected a pass");
    auto disabled=targets;
    disabled.front().enabled=false;
    check(!next_enabled_pass_start(disabled,now,7200),"disabled satellite was selected");
    check(!next_enabled_pass_start(targets,now,-1),"invalid horizon was accepted");
    std::cout<<"virtual pass selection checks passed\n";
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
