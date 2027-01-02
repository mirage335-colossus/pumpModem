#include "../src/gui/virtual_pass.hpp"
#include "virtual_settings.hpp"
#include "fast/controller.hpp"
#include "legacy/controller.hpp"
#include "matrix/controller.hpp"
#include "tunnel/controller.hpp"
#include "transceiver.hpp"
#include "datapump/virtual_radio/station.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace datapump::satellite;
using namespace datapump::gui;
namespace vr=datapump::virtual_radio;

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
    // A fresh GUI has a usable Self location but no explicit edit to share
    // with the other modems. Never substitute the intended destination.
    const auto radio_plan=[&] {return virtual_settings(legacy,matrix,fast,tunnel,"tunnel",true,false);};
    const Site initial{30.503322,-97.801092,225.};
    tunnel.show(true,initial);
    const auto local=radio_plan();
    check(local.margin_db==6.&&local.required_cn0_db==0.,
          "Tunnel reserve was lost or applied as receiver gain");
    tunnel.select(F::tunnel_margin,"13");
    const auto reserved=radio_plan();
    check(reserved.margin_db==13.&&reserved.required_cn0_db==0.&&
          reserved.downlink_loss_db==local.downlink_loss_db,
          "Explicit Tunnel reserve changed the physical virtual link");
    check(!tunnel.scan_station()&&local.site_valid&&local.tx_site_valid&&
          local.latitude==initial.latitude_deg&&local.longitude==initial.longitude_deg&&
          local.altitude_m==initial.altitude_m&&local.tx_latitude==local.latitude&&
          local.tx_longitude==local.longitude&&local.tx_altitude_m==local.altitude_m,
          "Unedited Tunnel location was unavailable to the virtual radio or shared as an edit");
    tunnel.select(F::tunnel_peer,"Sydney");
    check(radio_plan().latitude==local.latitude&&radio_plan().tx_longitude==local.longitude,
          "Planning a remote reception moved the virtual station");
    tunnel.edit(F::tunnel_latitude,"-");
    check(!radio_plan().site_valid&&!radio_plan().tx_site_valid&&!tunnel.scan_station(),
          "Incomplete coordinate became a valid virtual station");
    tunnel.edit(F::tunnel_latitude,"29.25");
    const auto edited=radio_plan();
    check(tunnel.scan_station()&&tunnel.scan_station()->applied()&&edited.site_valid&&edited.tx_site_valid&&
          edited.latitude==29.25&&edited.tx_latitude==29.25&&edited.tx_longitude==local.longitude,
          "Virtual radio did not follow the edited Tunnel site");
    tunnel.select(F::tunnel_gain,"12");
    check(radio_plan().antenna_gain_dbi==12.,"Virtual Tunnel radio lost its own antenna gain");
    tunnel.show(false);
    const auto matrix_radio=[&] {
        return virtual_settings(legacy,matrix,fast,tunnel,"matrix",true,true);
    };
    const auto relay=[&] {return matrix_radio().norad;};
    const auto at_self=[&](Site self) {
        const auto radio=matrix_radio();
        return radio.site_valid&&radio.tx_site_valid&&
            radio.latitude==self.latitude_deg&&radio.longitude==self.longitude_deg&&
            radio.altitude_m==self.altitude_m&&radio.tx_latitude==radio.latitude&&
            radio.tx_longitude==radio.longitude&&radio.tx_altitude_m==radio.altitude_m;
    };
    matrix.selected(true);
    const auto accepted_matrix_link=matrix.virtual_link_budget();
    check(accepted_matrix_link&&accepted_matrix_link->second>2.,
          "Matrix console did not expose its accepted receiver budget");
    std::cout<<"Matrix console C/N0 "<<accepted_matrix_link->first<<" dB-Hz, margin "
             <<accepted_matrix_link->second<<" dB\n";
    matrix.satellite_page(true);
    check(matrix.field(F::satellite_margin).selected=="6"&&tunnel.field(F::tunnel_margin).selected=="13",
          "Virtual Matrix satellite reserve inherited the explicit Tunnel setting");
    matrix.select(F::satellite_rig,"manual");
    matrix.select(F::satellite_operation,"listen");
    const auto targets=matrix.virtual_pass_targets();
    check(!targets.empty()&&!matrix.scan_station()&&at_self(targets.front().site),
          "The unedited Matrix station did not use the local prediction site");
    matrix.select(F::satellite_peer,"Sydney");
    const auto other=matrix.station_destination();
    check(other.site&&other.applied()&&!matrix.scan_station()&&at_self(targets.front().site),
          "Planning for Other moved an unedited virtual Matrix station");
    matrix.select(F::satellite_peer_gain,"18");
    check(matrix.field(F::satellite_peer_gain).selected=="18"&&matrix_radio().antenna_gain_dbi==0.,
          "Virtual Matrix Auto inherited a peer or Tunnel gain");
    matrix.set_station_gain("-3");
    check(matrix_radio().antenna_gain_dbi==-3.,"Virtual Matrix lost its local vertical gain");
    matrix.set_station_gain("6");
    matrix.select(F::satellite_peer_gain,"-15");
    check(matrix_radio().antenna_gain_dbi==6.&&
          virtual_settings(legacy,matrix,fast,tunnel,"matrix",false,false).antenna_gain_dbi==0.,
          "Local directional gain followed the peer or leaked into a terrestrial radio");
    matrix.set_station_gain("auto");
    matrix.select(F::satellite_peer_gain,"same");
    matrix.edit(F::satellite_latitude,std::to_string(overhead->latitude_deg));
    matrix.edit(F::satellite_longitude,std::to_string(overhead->longitude_deg));
    matrix.activate(ui::Command::satellite_set_site);
    const auto self=matrix.scan_station();
    check(self&&self->applied()&&self->site!=*other.site&&at_self(self->site)&&
          matrix.station_destination().site==other.site,
          "Virtual Matrix radio did not follow the applied Self independently of Other");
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
    matrix.satellite_page(false);
    matrix.selected(false);
    legacy.selected(true);
    legacy.satellite_page(true);
    const ScanStation local_station{{32.74884,-105.9776,1100},5,std::chrono::steady_clock::now()};
    legacy.adopt_station(local_station);
    legacy.set_station_gain("6");
    legacy.set_satellite_tracking(true);
    check(legacy.satellite_tracking(),"Legacy satellite tracking did not start");
    const auto combined=virtual_settings(legacy,matrix,fast,tunnel,"matrix",true,false);
    check(combined.site_valid&&combined.tx_site_valid&&
          combined.latitude==local_station.site.latitude_deg&&combined.longitude==local_station.site.longitude_deg&&
          combined.antenna_gain_dbi==6.&&combined.cn0_valid&&combined.margin_db==accepted_matrix_link->second&&
          std::abs(combined.required_cn0_db-(accepted_matrix_link->first-accepted_matrix_link->second))<1e-9,
          "Matrix console lost its own sensitivity budget under Legacy satellite tracking");
    for(const auto& [profile,expected]:std::array{
            std::pair{"ft8",vr::Practice::ft8},
            std::pair{"ft4",vr::Practice::ft4},
            std::pair{"bpsk31",vr::Practice::psk31},
            std::pair{"qpsk63",vr::Practice::psk63},
            std::pair{"bpsk125",vr::Practice::psk125},
            std::pair{"olivia8-250",vr::Practice::mfsk_narrow},
            std::pair{"contestia16-500",vr::Practice::mfsk_medium},
            std::pair{"olivia4-2000",vr::Practice::mfsk_wide},
            std::pair{"morse",vr::Practice::morse}}) {
        legacy.select(F::legacy_profile,profile);
        const auto received=virtual_settings(legacy,matrix,fast,tunnel,"legacy",true,false);
        check(received.practice==expected&&!received.cn0_valid&&received.margin_db==0.&&received.required_cn0_db==0.,
              "Legacy profile did not select its ordinary-radio practice class independently");
    }
    legacy.select(F::legacy_profile,"ft8");
    const auto legacy_with_matrix_tracker=virtual_settings(legacy,matrix,fast,tunnel,"legacy",true,true);
    check(legacy_with_matrix_tracker.margin_db==0.&&legacy_with_matrix_tracker.required_cn0_db==0.&&
          legacy_with_matrix_tracker.practice==vr::Practice::ft8,
          "Matrix satellite tracking calibrated a Legacy receiver");
    for(const auto modem:{"legacy","fast"}) {
        const auto radio=virtual_settings(legacy,matrix,fast,tunnel,modem,true,false);
        check(radio.site_valid&&radio.tx_site_valid&&radio.latitude==local_station.site.latitude_deg&&
              radio.longitude==local_station.site.longitude_deg&&radio.altitude_m==local_station.site.altitude_m&&
              radio.tx_latitude==radio.latitude&&radio.tx_longitude==radio.longitude&&
              radio.tx_altitude_m==radio.altitude_m&&radio.antenna_gain_dbi==6.,
              "Legacy tracking did not supply its local site and gain to the virtual radio");
        check(virtual_settings(legacy,matrix,fast,tunnel,modem,false,false).antenna_gain_dbi==0.,
              "Legacy satellite antenna gain leaked into terrestrial operation");
    }
    legacy.satellite_page(false);
    legacy.selected(false);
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
    const double expiry=now+600.;
    const Adjustment correction{100.,0.,expiry-Adjustment::lifetime};
    const PassTarget handoff{44909,orbit,site,correction,5,true};
    const auto pieces=predict_passes(orbit,site,expiry-60.,86400.,correction);
    check(pieces.size()>=3&&pieces[0].start_utc<expiry-60.&&pieces[0].end_utc<expiry&&
          pieces[1].start_utc==expiry&&pieces[1].end_utc<pieces[2].start_utc,
          "Missing a mid-pass orbit correction handoff");
    const auto next=next_enabled_pass_start(std::span(&handoff,1),expiry-60.,86400.);
    check(next&&*next==pieces[2].start_utc,
          "Skip to satellite treated a prediction change as a new rise");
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
