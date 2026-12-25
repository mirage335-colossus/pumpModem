#include "../src/gui/recovery/controller.hpp"
#include "../src/gui/recovery/discovery_fit.hpp"
#include "../src/gui/recovery/discovery_store.hpp"
#include "../src/gui/recovery/orbit_export.hpp"
#include "../src/gui/recovery/simulation_store.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/satellite/gp.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#if defined(__linux__) || defined(__APPLE__)
#include <csignal>
#include <sys/resource.h>
#endif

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
void simulation_pair(const std::filesystem::path& file,const SimulationSnapshot& original) {
    const auto stem=file.stem().string();
    std::ifstream kvn(file.parent_path()/(stem+"-OMM.kvn"));
    std::ifstream tle(file.parent_path()/(stem+"-TLE.tle"));
    check(kvn&&tle,"Missing simulation TLE or KVN companion");
    auto records=satellite::parse_gp_kvn(std::string(std::istreambuf_iterator<char>(kvn),{}));
    check(records.size()==original.discoveries.size()+original.named.size(),"Missing or merged simulated orbits");
    std::string label,line1,line2;
    auto verify=[&](const satellite::Orbit& orbit) {
        check(std::getline(tle,label)&&std::getline(tle,line1)&&std::getline(tle,line2)&&label.starts_with("SIM "),
              "Incomplete or unmarked simulated TLE");
        const auto id=satellite::Orbit(line1,line2).norad();
        const auto it=records.find(id);
        check(id>=95000&&id<=99999&&it!=records.end()&&it->second.line1==line1&&it->second.line2==line2&&
              satellite::Orbit(it->second).gp().mean_anomaly_deg==orbit.gp().mean_anomaly_deg,
              "Simulation exports have different or ambiguous numbers, geometry or precision");
        records.erase(it);
    };
    for(const auto& fit:original.discoveries)verify(fit.orbit);
    for(const auto& fit:original.named)verify(fit.orbit);
    check(records.empty()&&!std::getline(tle,label),"Extra data in simulated orbit exports");
}
void simulation_history(const std::filesystem::path& root,double now) {
    // A simulated check can be in the future relative to the computer, or
    // weeks in the past when the operator reopens the result.
    const double simulated=now+86400.;
    const auto fit=candidate(73,simulated-1.,143.71234567891234);
    SimulationSnapshot snapshot{now,simulated,fit.site,{fit},{},{}};
    const auto first=save_simulation(root,snapshot);
    const auto second=save_simulation(root,snapshot);
    simulation_pair(first,snapshot);
    simulation_pair(second,snapshot);
    auto history=load_simulations(root);
    check(first!=second&&history.size()==2&&history.front().saved_utc==now&&
          history.front().simulated_utc==simulated&&history.front().site==fit.site&&
          history.front().discoveries.at(0).orbit.mean_elements().mean_anomaly_deg==
              fit.orbit.mean_elements().mean_anomaly_deg&&
          load_discoveries(root,simulated).empty(),"Simulation precision, clock or isolation failure");
    auto reject=[&](const SimulationSnapshot& bad) {
        try {save_simulation(root,bad);}catch(const std::invalid_argument&) {return;}
        throw std::runtime_error("An unverified simulation was saved");
    };
    auto weak=snapshot;weak.discoveries.front().checks=3;reject(weak);
    auto stale=snapshot;stale.simulated_utc+=29.*86400.;reject(stale);
    auto future=snapshot;future.simulated_utc-=2.;reject(future);
    snapshot.discoveries.clear();reject(snapshot);
    snapshot.saved_utc+=1.;
    for(unsigned i=0;i<satellite::catalog().size();++i)if(satellite::catalog()[i].norad==7530) {
        const auto orbit=candidate(7530,simulated-10000.,140.+i);
        snapshot.named.push_back({i,orbit.orbit,simulated,21.,75.2,2,true,
                                 simulated+5000.,satellite::catalog()[i].downlink_hz+51.234567});
    }
    check(snapshot.named.size()==2,"Missing A/B modes in simulation test");
    auto rejected=snapshot;rejected.named.front().checks=0;reject(rejected);
    rejected=snapshot;rejected.named.front().worst_hz=351.;reject(rejected);
    const auto split=save_simulation(root,snapshot);
    simulation_pair(split,snapshot);
    history=load_simulations(root);
    check(history.size()==3&&history.front().filename==split.filename().string()&&
          history.front().named.size()==2,"Missing independent AO-7 mode fits");
    for(unsigned i:{0u,1u}) {
        const auto& saved=history.front().named[i];
        check(saved.target==snapshot.named[i].target&&saved.separate&&saved.checks==2&&
              saved.peak_hz==snapshot.named[i].peak_hz&&saved.peak_utc==snapshot.named[i].peak_utc&&
              saved.orbit.mean_elements().mean_anomaly_deg==snapshot.named[i].orbit.mean_elements().mean_anomaly_deg,
              "AO-7 modes merged or changed during simulation replay");
    }
    // The filenames are valid but the contents are not complete snapshots.
    {std::ofstream out(first,std::ios::app);out<<"extra";}
    {std::ofstream out(second);out<<"DATAPUMP-SIMULATION 1\n"<<std::string(40000,'0');}
    std::error_code ec;
    std::filesystem::create_symlink(split,split.parent_path()/"simulation-2026-12-24-00_00_00-0-999.simorbit",ec);
    check(load_simulations(root).size()==1,"Malformed or linked simulation file accepted");
    for(unsigned i=0;i<34;++i) {
        snapshot.saved_utc=now+100.+i;
        save_simulation(root,snapshot);
    }
    history=load_simulations(root);
    check(history.size()==32&&history.front().saved_utc==now+133.&&history.back().saved_utc==now+102.,
          "Simulation review did not retain the latest 32 valid entries");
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
    const auto root=satellite::prediction_directory();
    const auto directory=satellite::display_prediction_directory();
    const auto& status=controller.field(F::recovery_tle_status).text;
    const auto& preview=controller.field(F::recovery_tle_text).text;
    check(directory.starts_with("~/")&&status.find(directory+"/exports/")!=status.npos&&
          !controller.enabled(C::recovery_export_tle)&&preview.empty(),
          "No export folder before a checked fit, leaked home path or exported seed");
    controller.select(F::recovery_source,"radio");
    check(controller.field(F::recovery_predictions).text.find(directory+"/")!=status.npos&&
          !controller.enabled(C::recovery_export_tle),"Missing live folder or ordinary TLE offered as a new fit");
    controller.select(F::recovery_source,"discover_radio");
    const auto id=std::to_string(fit.id);
    const auto& rows=controller.field(F::recovery_targets).records;
    const auto& forecast=controller.field(F::recovery_predictions).text;
    check(rows.size()==1&&rows.front().id==id&&forecast.find("Unknown #"+id)!=forecast.npos&&
          forecast.find("later pass checked")!=forecast.npos&&forecast.find("UTC · RX Hz")!=forecast.npos&&
          !controller.enabled(C::recovery_save),"Saved fit missing from target list or pass forecast");
    check(forecast.find(directory+"/discovery/")!=forecast.npos&&preview.starts_with("LOCAL UNKNOWN "+id+" FT8\n")&&
          controller.enabled(C::recovery_export_tle),"Missing checked fit or private prediction folder");
    for(auto bad:{"","12.34","44909","-12","0"}) {
        controller.edit(F::recovery_tle_number,bad);
        check(!controller.enabled(C::recovery_export_tle)&&preview.empty()&&
              status.find(directory+"/exports/")!=status.npos,"Bad/colliding ID still offered for export");
    }
    controller.edit(F::recovery_tle_number,"93210");
    check(controller.enabled(C::recovery_export_tle)&&preview.find("1 93210U")!=preview.npos&&
          preview.find("2 93210 ")!=preview.npos,"Unable to renumber a local fit");
    std::istringstream input(preview);
    std::string title,line1,line2,extra;
    std::getline(input,title);std::getline(input,line1);std::getline(input,line2);
    const satellite::Orbit imported(line1,line2);
    check(!std::getline(input,extra)&&title.size()<=24&&line1.size()==69&&line2.size()==69&&
          imported.norad()==93210&&std::abs(imported.epoch_utc()-fit.orbit.epoch_utc())<.000433,
          "Export contains non-TLE metadata or wrong epoch");
    const auto dir=root/"exports";
    {std::ofstream blocker(dir);blocker<<"file instead of directory";}
    controller.activate(C::recovery_export_tle);
    check(status.find("Save failed")!=status.npos&&controller.enabled(C::recovery_export_tle),
          "Failed write was reported as saved or destroyed the checked solution");
    std::filesystem::remove(dir);
    controller.activate(C::recovery_export_tle);
#if defined(__linux__) || defined(__APPLE__)
    // At 32 bytes the TLE fails. At 256 it fits and only the KVN fails,
    // exercising rollback of the first member without filling a disk.
    for(const rlim_t bytes:{32,256}) {
        struct Limit {
            rlimit saved{};
            using Handler=void(*)(int);
            Handler handler;
            explicit Limit(rlim_t bytes) {
                check(getrlimit(RLIMIT_FSIZE,&saved)==0,"Cannot read test file limit");
                handler=std::signal(SIGXFSZ,SIG_IGN);
                rlimit small{bytes,saved.rlim_max};
                check(handler!=SIG_ERR&&setrlimit(RLIMIT_FSIZE,&small)==0,"Cannot inject partial write");
            }
            ~Limit() {
                if(setrlimit(RLIMIT_FSIZE,&saved)!=0)std::abort();
                std::signal(SIGXFSZ,handler);
            }
        } limit(bytes);
        const auto old=preview;
        controller.activate(C::recovery_export_tle);
        check(status.find("Save failed")!=status.npos&&controller.enabled(C::recovery_export_tle)&&
              old==preview,"Short TLE write reported success or changed the preview");
        bool rejected=false;
        try {save_discovery(root,candidate(77,now),now);}catch(const std::runtime_error&){rejected=true;}
        check(rejected,"Short discovery write reported success");
        rejected=false;
        try {save_simulation(root,{now,now,fit.site,{fit},{},{}});}catch(const std::runtime_error&){rejected=true;}
        check(rejected&&std::filesystem::is_empty(root/"simulation"),
              "Short simulation write reported success or left a partial record");
    }
    for(const auto& file:std::filesystem::directory_iterator(root/"discovery"))
        check((file.path().extension()==".orbit"||file.path().extension()==".tle"||
               file.path().extension()==".kvn")&&file.path().filename().string().find("-77-")==std::string::npos,
              "Short discovery write left a partial record");
#endif
    controller.activate(C::recovery_export_tle);
    check(status.find("Saved recovered-")!=status.npos&&status.find(directory+"/exports/")!=status.npos,
          "Missing paired orbit filenames or output directory after save");
    unsigned tle_count=0,omm_count=0;
    std::vector<std::string> tle_stems,omm_stems;
    for(const auto& file:std::filesystem::directory_iterator(dir)) {
        std::ifstream data(file.path(),std::ios::binary);
        const std::string contents((std::istreambuf_iterator<char>(data)),{});
        if(file.path().extension()==".tle") {
            check(contents==preview&&file.path().filename().string().ends_with("-TLE.tle"),
                  "Saved TLE differs from preview or has no format suffix");
            tle_stems.push_back(file.path().filename().string().substr(0,file.path().filename().string().size()-8));
            ++tle_count;
        } else if(file.path().extension()==".kvn") {
            const auto parsed=satellite::parse_gp_kvn(contents);
            check(file.path().filename().string().ends_with("-OMM.kvn")&&parsed.size()==1&&
                  parsed.begin()->first==93210&&
                  satellite::Orbit(parsed.begin()->second).gp().mean_anomaly_deg==fit.orbit.mean_elements().mean_anomaly_deg,
                  "Saved full precision companion is malformed or rounded");
            omm_stems.push_back(file.path().filename().string().substr(0,file.path().filename().string().size()-8));
            ++omm_count;
        } else check(false,"Unexpected recovery export file");
    }
    std::ranges::sort(tle_stems);std::ranges::sort(omm_stems);
    check(tle_count==2&&omm_count==2&&tle_stems==omm_stems&&
          !satellite::load_latest(root).elements.contains(93210)&&load_discoveries(root,now).size()==1,
          "Export overwrote another file or affected the active predictions");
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
    check(preview.empty()&&!controller.enabled(C::recovery_export_tle),"Simulation inherited a live TLE");
    save_discovery(root,candidate(1,now-60),now);
    controller.select(F::recovery_source,"discover_radio");
    check(rows.size()==2&&controller.field(F::recovery_tle_target).options.size()==2,"Missing export choices");
    controller.select(F::recovery_targets,"1");
    check(preview.starts_with("LOCAL UNKNOWN 1 "),"Selecting a discovery did not focus its TLE");
    controller.select(F::recovery_tle_target,"unknown-"+id);
    check(preview.starts_with("LOCAL UNKNOWN "+id+" ")&&!controller.running()&&
          !controller.field(F::recovery_probe).checked,"TLE selection changed the radio or selected the wrong fit");
    now+=29.*86400.;
    controller.activate(C::recovery_export_tle);
    check(preview.empty()&&!controller.enabled(C::recovery_export_tle)&&
          std::distance(std::filesystem::directory_iterator(dir),std::filesystem::directory_iterator{})==4,
          "Click after expiry exported an obsolete prediction");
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
    const auto stem=first.stem().string();
    std::ifstream kvn(first.parent_path()/(stem+"-OMM.kvn"));
    const auto records=satellite::parse_gp_kvn(std::string(std::istreambuf_iterator<char>(kvn),{}));
    std::ifstream tle(first.parent_path()/(stem+"-TLE.tle"));
    std::string name,l1,l2;
    std::getline(tle,name);std::getline(tle,l1);std::getline(tle,l2);
    check(name.starts_with("LOCAL UNKNOWN ")&&records.size()==1&&
          records.begin()->second.line1==l1&&records.begin()->second.line2==l2&&
          satellite::Orbit(records.begin()->second).gp().mean_anomaly_deg==c.orbit.gp().mean_anomaly_deg,
          "Discovery save omitted the paired portable orbit or changed its fit");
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
        check(export_choices({&bad,1},{},false,now).empty(),"Rejected discovery available for export");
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
    simulation_history(home/"sim-tests",now);
    std::cout<<"verified unknown prediction store passed\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
