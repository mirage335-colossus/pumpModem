#include "../src/gui/recovery/controller.hpp"
#include "../src/gui/recovery/discovery_fit.hpp"
#include "../src/gui/recovery/discovery_store.hpp"
#include "datapump/satellite/storage.hpp"
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace datapump;
using namespace datapump::gui::recovery_ui;
void check(bool b,const char* message) {if(!b)throw std::runtime_error(message);}
double distance(satellite::Site a,satellite::Site b) {
    return std::hypot(a.latitude_deg-b.latitude_deg,a.longitude_deg-b.longitude_deg);
}
DiscoveryOrbit candidate(int id,double verified,double anomaly=143.7) {
    return {id,satellite::Orbit::from_mean_elements(id,verified,89.1,219.3,.0012,77.1,anomaly,15.18),
        {30.503322,-97.801092,275},145825000.,verified,4.8,16.,4,4,true};
}
void follow_up(const DiscoveryOrbit& fit,double now) {
    using F=gui::ui::Field;
    using C=gui::ui::Command;
    gui::matrix_ui::SatelliteHardware hardware;
    hardware.satellite_clock=[&]{return now;};
    // Inspect the idle radio view only. No search, capture or TX is started.
    Controller controller(hardware,true);
    controller.show(true,fit.site);
    controller.poll(true);
    controller.select(F::recovery_source,"discover_radio");
    const auto id=std::to_string(fit.id);
    const auto& rows=controller.field(F::recovery_targets).records;
    const auto& forecast=controller.field(F::recovery_predictions).text;
    check(rows.size()==1&&rows.front().id==id&&forecast.find("Unknown #"+id)!=forecast.npos&&
          forecast.find("later pass checked")!=forecast.npos&&forecast.find("UTC · RX Hz")!=forecast.npos&&
          !controller.enabled(C::recovery_save),"Saved fit missing from target list or pass forecast");
    controller.select(F::recovery_projection,"globe");
    controller.edit(F::recovery_center,"145826000");
    controller.select(F::recovery_targets,id);
    check(controller.field(F::recovery_center).text=="145825000"&&
          controller.field(F::recovery_tx_center).text.empty()&&
          !controller.field(F::recovery_probe).checked&&!controller.running(),
          "Selecting a saved discovery must retarget RX only");
    controller.select(F::recovery_source,"discover_sim");
    check(rows.empty()&&forecast.find("Unknown #"+id)==forecast.npos&&!controller.enabled(C::recovery_save),
          "Simulation inherited a saved live discovery");
    controller.select(F::recovery_source,"discover_radio");
    check(rows.size()==1&&rows.front().id==id,"Saved fit failed to reload after simulation");
    now+=29.*86400.;
    controller.poll(true);
    check(rows.empty()&&forecast.find("Unknown #"+id)==forecast.npos,"Expired discovery stayed in the forecast");
}
}
int main() try {
    const double now=1798156800.;
    const auto home=std::filesystem::absolute(std::filesystem::temp_directory_path())/
        ("datapump-discovery-store-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(std::filesystem::create_directory(home),"Could not prepare isolated discovery profile");
    struct Cleanup {
        std::filesystem::path home;
        ~Cleanup(){std::error_code ec;std::filesystem::remove_all(home,ec);}
    } cleanup{home};
#ifdef _WIN32
    check(!_wputenv_s(L"USERPROFILE",home.c_str())&&!_wputenv_s(L"LOCALAPPDATA",home.c_str()),
          "Could not isolate discovery profile");
#else
    check(!setenv("HOME",home.c_str(),1)&&!setenv("XDG_DATA_HOME",home.c_str(),1),
          "Could not isolate discovery profile");
#endif
    const auto root=satellite::prediction_directory();
    const auto relative=root.lexically_relative(home);
    check(!relative.empty()&&*relative.begin()!="..","Unexpected discovery profile path");
    const auto c=candidate(99001,now-120.);
    const std::map<int,satellite::Orbit> compare{
        {44909,candidate(44909,c.verified_utc).orbit},
        {99002,candidate(99002,c.verified_utc,323.7).orbit},
        {99003,candidate(99003,c.verified_utc-20.*86400.).orbit}};
    auto provisional=c;provisional.checks=0;
    const auto hints=discovery_neighbors(c,compare);
    check(hints.find("NORAD 44909")!=hints.npos&&hints.find("99002")==hints.npos&&
          hints.find("99003")==hints.npos&&hints.find("outside nominal downlink")!=hints.npos&&
          discovery_neighbors(provisional,compare).empty(),"Nearby-object hints promoted a period, stale or provisional fit");
    const auto first=save_discovery(root,c,now);
    check(std::filesystem::exists(first)&&first.parent_path().filename()=="discovery",
          "unknown prediction was not isolated in the discovery subdirectory");
    const auto loaded=load_discoveries(root,now);
    check(loaded.size()==1&&loaded.front().id==c.id&&loaded.front().ft8&&
          loaded.front().arcs==4&&loaded.front().checks==4&&
          std::abs(loaded.front().orbit.mean_elements().revs_per_day-15.18)<1.e-12,
          "verified discovery did not round trip at full precision");
    for(double dt:{0.,600.,3600.}) {
        const auto a=c.orbit.at(now+dt,c.site),b=loaded.front().orbit.at(now+dt,c.site);
        check(a&&b&&distance({a->latitude_deg,a->longitude_deg,0},{b->latitude_deg,b->longitude_deg,0})<1.e-9&&
              std::abs(a->altitude_km-b->altitude_km)<1.e-8,
              "reloaded candidate changed a later propagated position");
    }
    // Newest file for one local key wins; old files remain append-only.
    auto later=candidate(c.id,now,144.1);
    save_discovery(root,later,now);
    auto newest=load_discoveries(root,now);
    check(newest.size()==1&&std::abs(newest.front().orbit.mean_elements().mean_anomaly_deg-144.1)<1.e-12,
          "newer local candidate did not supersede its prior version");
    auto invalid_id=candidate(c.id,now);invalid_id.id=0;
    auto stale=candidate(99002,now-29.*86400.);
    auto weak=candidate(99003,now);weak.checks=3;
    auto poor_fit=candidate(99004,now);poor_fit.rms_hz=35.1;
    auto poor_check=candidate(99005,now);poor_check.worst_hz=100.1;
    for(auto bad:{invalid_id,stale,weak,poor_fit,poor_check}) {
        bool rejected=false;try {save_discovery(root,bad,now);}catch(const std::invalid_argument&) {rejected=true;}
        check(rejected,"unverified or out-of-policy orbit was stored");
    }
    auto malformed=root/"discovery"/"unknown-2026-12-24-00_00_00-99004-0.orbit";
    const auto other=save_discovery(home/"other",candidate(99004,now),now);
    std::error_code ec;
    std::filesystem::create_symlink(other,malformed,ec);
    if(ec)std::cout<<"Symlink fixture unavailable: "<<ec.message()<<'\n';
    {std::ofstream out(root/"discovery"/"unknown-broken.orbit");out<<"truncated record";}
    auto bounded=load_discoveries(root,now);
    check(bounded.size()==1,"symlink or malformed discovery record was loaded");
    auto ordinary=satellite::load_latest(root);
    check(!ordinary.elements.contains(c.id),"anonymous discovery polluted ordinary catalog predictions");
    follow_up(later,now);
    std::cout<<"verified unknown prediction store passed\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
