#include "../src/gui/recovery/controller.hpp"
#include "../src/gui/recovery/run.hpp"
#include "../src/gui/recovery/simulation_store.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <thread>

namespace {
using namespace datapump;
using namespace gui::recovery_ui;
using F=gui::ui::Field;
using C=gui::ui::Command;
void require(bool ok,const char* what) {if(!ok)throw std::runtime_error(what);}

void sweep() {
    unsigned count=0;
    for(unsigned id=0;id<satellite::catalog().size();++id) {
        const auto& m=satellite::catalog()[id];
        require(eligible(id,Bands::microwave)==!m.receive_only(),"Missing linear relay");
        if(m.fm_only)require(!eligible(id,Bands::amateur)&&!probe_allowed(id,Bands::microwave),
                             "Matrix FM opt-in leaked into Recovery FT4 probes");
        if(m.receive_only())continue;
        require(eligible(id,Bands::amateur)==!m.geostationary(),"Wrong amateur band filter");
        require(eligible(id,Bands::extended)==!m.geostationary(),"Wrong extended filter");
        ++count;
        const auto w=window(id,Bands::microwave,100.);
        const auto motion=(m.uplink_hz+m.downlink_hz)*100./299792.458;
        require(w.low_hz<m.downlink_hz-motion&&w.high_hz>m.downlink_hz+motion,"Narrow blind window");
        Search scan({id},Bands::microwave,100.,67);
        std::set<double> centers;
        unsigned steps=0;
        while(!scan.coverage(id).cycles) {
            auto v=scan.next(NAN,steps%3?std::optional<double>(ft_center(id)):std::nullopt);
            require(++steps<=4*w.tiles&&v.target==id,"Hit follow-up starved sweep");
            require(scan.next(NAN,steps%3?std::nullopt:std::optional<double>(ft_center(id))).target==id,
                    "Uncompleted visit advanced");
            if(v.kind==VisitKind::sweep)centers.insert(v.dial_hz+1500);
            scan.complete(v,true);
        }
        require(centers.size()==w.tiles&&*centers.begin()-w.low_hz<=801&&
                w.high_hz-*centers.rbegin()<=801,"Incomplete frequency coverage");
        double prev=w.low_hz;
        for(double f:centers) {require(f-prev<=1601.,"Gap between tiles");prev=f;}
    }
    require(count>=8,"Lost linear modes");
    Search s({0,1,0},Bands::amateur,25.,1);
    for(unsigned j=0;j<12;++j) {
        const auto v=s.next(6.,1.e20);
        require(v.target==j%2&&v.kind!=VisitKind::follow,"Unbounded hint or duplicate target");
        if(j==4)require(v.kind==VisitKind::predicted&&v.dial_hz+1500<ft_center(0),"Doppler sign");
        s.complete(v,false);
    }
}
void duty() {
    Probes p({0,1,6,2,8,1},Bands::microwave,20);
    Budget station;
    double previous[2]={};
    for(int n=0;n<100;++n) {
        const auto t=504.*n;
        require(station.remaining(t)==0,"Timing budget incorrectly blocked");
        const auto v=p.take();
        require(v&&v->target==unsigned(n%2),"Non-probe relay or unfair rotation");
        const auto& m=satellite::catalog()[v->target];
        require(std::abs(v->tone0_hz-m.uplink_hz)<=m.bandwidth_hz/2.-150&&
                v->tone0_hz!=previous[v->target],"Repeated or unguarded probe");
        previous[v->target]=v->tone0_hz;
        station.charge(t+5.04,5.04,1.);
        require(station.remaining(t+503.99)>0,"Duty was per relay");
    }
    Probes none({2,6},Bands::microwave,10);
    require(!none.take(),"Simplex or digital restriction bypassed");
    const auto next=station.next;
    station.charge(1.,0.,5.);
    require(station.next==next,"Restart shortened outstanding cooldown");
}
void actions() {
    Controller c({},true);c.set_cq("CQ MY_CALLSIGN GRID");c.show(true);c.poll(true);
    require(!c.field(F::recovery_probe).enabled,"Placeholder CQ armed");
    c.select(F::recovery_source,"radio");
    require(!c.enabled(C::recovery_start)&&c.field(F::recovery_power).selected=="auto","Radio Auto power or targets leaked");
    c.select(F::recovery_targets,"7");c.set_cq("CQ AB3PI EM10");
    c.select(F::recovery_span,"50");
    require(c.field(F::recovery_probe).enabled&&c.field(F::recovery_duty).selected=="1","No legacy CQ or wrong duty");
    c.select(F::recovery_power,"1500");
    require(c.field(F::recovery_power).selected=="1500","Standard fixed power selection was rejected");
    c.select(F::recovery_power,"auto");c.toggle(F::recovery_probe,true);
    require(c.field(F::recovery_probe).checked&&
            (c.enabled(C::recovery_start)||
             c.field(F::recovery_status).text.find("Auto needs a current satellite position")!=std::string::npos||
             c.field(F::recovery_status).text.find("Auto TX power is unavailable at the current elevation")!=std::string::npos),
            "Auto did not either schedule a known pass or explain its missing position");
    c.select(F::recovery_power,"10");require(!c.field(F::recovery_probe).checked,"Edit retained arm");
    c.toggle(F::recovery_probe,true);
    require(c.enabled(C::recovery_start),"Valid probe unavailable");
    c.select(F::recovery_source,"simulation");
    require(!c.field(F::recovery_probe).checked,"Source retained arm");
    c.show(false);
}

void discovery_controls() {
    Controller c({},true);c.show(true);c.poll(true);
    const auto& source=c.field(F::recovery_source);
    require(std::ranges::any_of(source.options,[](const auto& o){return o.id=="discover_sim";})&&
            std::ranges::any_of(source.options,[](const auto& o){return o.id=="discover_radio";}),
            "Unknown-transponder receive sources are missing when radio control is available");
    require(!c.field(F::recovery_targets).records.empty(),"Catalog target fixture missing");
    c.select(F::recovery_source,"discover_sim");
    require(c.field(F::recovery_center).text=="145825000"&&
            c.field(F::recovery_width).text=="10000"&&
            c.field(F::recovery_center).enabled&&c.field(F::recovery_width).enabled,
            "Discovery numeric fields did not initialize or enable");
    require(c.field(F::recovery_targets).records.empty()&&
            !c.field(F::recovery_probe).enabled&&!c.field(F::recovery_probe).checked&&
            !c.field(F::recovery_maintain).enabled&&!c.field(F::recovery_maintain).checked,
            "Discovery retained catalog targets, probes or maintenance");
    require(c.field(F::recovery_status).text.find("cannot identify a relay")!=std::string::npos,
            "Discovery status overstates what downlink evidence establishes");
    require(c.enabled(C::recovery_start),"Valid default discovery window cannot start");
    c.edit(F::recovery_center,"145825000x");
    require(!c.enabled(C::recovery_start),"Nonnumeric frequency fell back to a valid default");
    c.edit(F::recovery_center,"145825000");
    c.edit(F::recovery_width,"2000001");
    require(!c.enabled(C::recovery_start),"Out-of-range search width was accepted");
    c.edit(F::recovery_width,"10000");
    c.edit(F::recovery_center,"900000000");
    require(!c.enabled(C::recovery_start),"Center outside selected band was accepted");
    c.edit(F::recovery_center,"145825000");
    require(c.enabled(C::recovery_start),"Valid numeric window did not recover after invalid edits");
    c.set_cq("CQ AB3PI EM10");
    c.edit(F::recovery_tx_center,"14200000");
    c.edit(F::recovery_tx_width,"10000");
    c.toggle(F::recovery_no_hf,false);
    c.toggle(F::recovery_probe,true);
    require(c.field(F::recovery_probe).checked,"Simulation could not arm the test interval");
    c.select(F::recovery_source,"discover_radio");
    require(c.field(F::recovery_source).selected=="discover_radio"&&
            c.field(F::recovery_tx_center).text.empty()&&c.field(F::recovery_tx_width).text.empty()&&
            c.field(F::recovery_no_hf).checked&&!c.field(F::recovery_probe).checked&&
            c.field(F::recovery_status).text.find("receive-only")!=std::string::npos,
            "Live discovery did not select its receive-only path");
    c.set_cq("CQ AB3PI EM10");
    require(c.field(F::recovery_no_hf).checked&&!c.field(F::recovery_probe).enabled&&
            c.field(F::recovery_power).selected=="4","Unknown probes must require explicit TX frequencies");
    c.edit(F::recovery_tx_center,"14200000");
    c.edit(F::recovery_tx_width,"10000");
    require(!c.field(F::recovery_probe).enabled&&c.enabled(C::recovery_start),
            "Default HF exclusion must leave reception available");
    c.toggle(F::recovery_no_hf,false);
    require(c.field(F::recovery_probe).enabled,"Operator HF override did not enable a valid TX interval");
    c.select(F::recovery_power,"auto");
    require(c.enabled(C::recovery_start)&&!c.field(F::recovery_probe).enabled&&
            c.field(F::recovery_status).text.find("Unknown relay elevation is unavailable")!=std::string::npos,
            "Unknown-frequency Auto blocked reception or enabled an unidentifiable probe");
    c.select(F::recovery_power,"4");
    c.toggle(F::recovery_probe,true);
    require(c.field(F::recovery_probe).checked&&c.command_label(C::recovery_start)=="Start RX + TX",
            "Discovery failed to arm an explicit valid operator plan");
    c.toggle(F::recovery_no_hf,true);
    require(!c.field(F::recovery_probe).checked&&!c.field(F::recovery_probe).enabled,"HF exclusion did not disarm");
    c.edit(F::recovery_tx_center,"435105000");
    c.toggle(F::recovery_probe,true);
    require(c.field(F::recovery_probe).checked,"UHF probes failed with a VHF receive interval");
    c.edit(F::recovery_tx_width,"9000");
    require(!c.field(F::recovery_probe).checked,"Changing the probe width retained arming");
    c.toggle(F::recovery_probe,true);
    c.select(F::recovery_source,"simulation");
    require(!c.field(F::recovery_targets).records.empty()&&
            !c.field(F::recovery_probe).checked,
            "Leaving discovery did not restore catalog targets safely");
    c.select(F::recovery_source,"discover_sim");
    c.select(F::recovery_source,"radio");
    require(!c.enabled(C::recovery_start)&&!c.field(F::recovery_probe).checked,
            "A simulation target crossed into physical radio control through discovery");
    c.show(false);

    Controller sim_only({},false);sim_only.show(true);sim_only.poll(true);
    require(std::ranges::none_of(sim_only.field(F::recovery_source).options,
                                [](const auto& o){return o.id=="discover_radio";}),
            "Receive-only hardware discovery is offered without radio permission");
    sim_only.select(F::recovery_source,"discover_sim");
    require(sim_only.enabled(C::recovery_start),"Simulation discovery depends on radio permission");
    sim_only.show(false);
}

void maintenance_controls() {
    Controller c({},false);c.show(true);c.poll(true);
    require(!c.field(F::recovery_maintain).checked&&c.field(F::recovery_maintain).enabled,
            "Maintain after recovery should be available and off by default");
    c.set_cq("CQ AB3PI EM10");
    c.toggle(F::recovery_probe,true);
    require(c.field(F::recovery_probe).checked,"Probe setup failed before maintenance selection");
    c.toggle(F::recovery_maintain,true);
    require(c.field(F::recovery_maintain).checked&&!c.field(F::recovery_probe).checked&&
            c.field(F::recovery_probe).enabled,
            "Maintenance must disarm probes and allow a separate operator choice");
    require(c.field(F::recovery_status).text.find("until Stop")!=std::string::npos,
            "Maintenance status does not explain its stop condition");
    c.activate(C::recovery_start);
    require(c.running(),"Receive-only maintenance did not start");
    c.activate(C::recovery_start);
    require(!c.running(),"Receive-only maintenance did not stop on operator request");
    c.toggle(F::recovery_probe,true);
    require(c.field(F::recovery_probe).checked&&c.field(F::recovery_maintain).checked&&
            c.enabled(C::recovery_start),"Deliberate independent probe schedule unavailable");
    c.toggle(F::recovery_maintain,false);
    require(!c.field(F::recovery_probe).checked,"Changing the run duration retained an armed probe");
}

void cold_controller() {
    Controller c({},true);
    c.show(true);c.poll(true);
    const auto& scenarios=c.field(F::recovery_scenario).options;
    require(std::ranges::any_of(scenarios,[](const auto& o){return o.id=="cold"&&o.label=="No orbit";}),
            "No-orbit scenario is missing");
    require(std::ranges::any_of(scenarios,[](const auto& o){return o.id=="cold_random";}),
            "No-orbit gaps scenario is missing");
    for(const auto id:{"solar","solar_gaps","solar_random"})
        require(std::ranges::any_of(scenarios,[&](const auto& o){return o.id==id;}),
                "AO-7 degraded power scenario is missing");
    for(const auto id:{"solar","solar_gaps","solar_random"}) {
        const auto scenario=std::ranges::find(scenarios,id,&gui::ui::Option::id);
        require(scenario!=scenarios.end()&&no_orbit(Scenario(scenario-scenarios.begin())),
                "AO-7 scenario did not use the no-orbit recovery path");
    }

    c.select(F::recovery_range,"microwave");
    const auto geo=std::ranges::find_if(satellite::catalog(),[](const auto& m){return m.geostationary();});
    require(geo!=satellite::catalog().end(),"No GEO catalog entry for cold-mode boundary check");
    const auto geo_id=unsigned(geo-satellite::catalog().begin());
    require(std::ranges::any_of(c.field(F::recovery_targets).records,
                                [&](const auto& r){return r.id==std::to_string(geo_id);}),
            "Ordinary simulation unexpectedly hides GEO");

    c.select(F::recovery_scenario,"cold");
    const auto& cold_records=c.field(F::recovery_targets).records;
    require(std::ranges::none_of(cold_records,[&](const auto& r){return r.id==std::to_string(geo_id);}),
            "No-orbit scenario exposes GEO");
    require(!cold_records.empty(),"No-orbit scenario removed every LEO target");
    for(const auto& r:cold_records) {
        require(r.cells.size()>1&&r.cells[1].text.find("no recovered orbit")!=std::string::npos,
                "No-orbit forecast exposed a stale position or TLE");
        require(r.cells[1].text.find("TLE")==std::string::npos,
                "No-orbit forecast exposed TLE age");
    }
    require(c.field(F::recovery_predictions).text.find("No-orbit simulation")!=std::string::npos,
            "No-orbit forecast warning is missing");

    std::vector<std::string> prior_targets;
    for(const auto& r:c.field(F::recovery_targets).records)
        if(r.cells.size()>0&&r.cells[0].text.starts_with("[x] "))prior_targets.push_back(r.id);
    require(!prior_targets.empty(),"Cold scenario had no selected target to restore");
    c.set_cq("CQ AB3PI EM10");
    c.toggle(F::recovery_probe,true);
    require(c.field(F::recovery_probe).checked,"Probe arming setup failed");
    c.select(F::recovery_scenario,"solar");
    const auto ao_a=std::ranges::find(satellite::catalog(),"AO-7 A",&satellite::Mode::name);
    const auto ao_b=std::ranges::find(satellite::catalog(),"AO-7 B",&satellite::Mode::name);
    require(ao_a!=satellite::catalog().end()&&ao_b!=satellite::catalog().end(),"AO-7 modes absent");
    const auto a_id=unsigned(ao_a-satellite::catalog().begin());
    const auto b_id=unsigned(ao_b-satellite::catalog().begin());
    require(c.field(F::recovery_targets).records.size()==2&&
            std::ranges::any_of(c.field(F::recovery_targets).records,[&](const auto& r){return r.id==std::to_string(a_id);})&&
            std::ranges::any_of(c.field(F::recovery_targets).records,[&](const auto& r){return r.id==std::to_string(b_id);}),
            "AO-7 solar mode did not select exactly both transponders");
    require(!c.field(F::recovery_probe).enabled&&!c.field(F::recovery_probe).checked&&
            c.field(F::recovery_predictions).text.find("days")!=std::string::npos,
            "AO-7 simulation did not disarm probes or present long outage guidance");
    for(const auto& r:c.field(F::recovery_targets).records)
        require(r.cells.size()>1&&r.cells[1].text.find("no recovered orbit")!=std::string::npos,
                "AO-7 simulation exposed a stale position or prediction");
    c.select(F::recovery_targets,std::to_string(a_id));
    require(c.field(F::recovery_targets).records.size()==2&&
            std::ranges::none_of(c.field(F::recovery_targets).records,
                                 [&](const auto& r){return r.id==std::to_string(a_id)&&r.cells[0].text.starts_with("[x] ");}),
            "AO-7 transponder rows do not toggle independently");
    c.select(F::recovery_targets,std::to_string(a_id));
    c.select(F::recovery_scenario,"solar_gaps");
    require(c.field(F::recovery_targets).records.size()==2,"AO-7 mode selection changed between solar scenarios");
    c.select(F::recovery_scenario,"cold");
    require(std::ranges::all_of(prior_targets,[&](const auto& id){
                return std::ranges::any_of(c.field(F::recovery_targets).records,
                                           [&](const auto& r){return r.id==id&&r.cells[0].text.starts_with("[x] ");});}),
            "Returning from AO-7 did not restore prior target selection");

    c.select(F::recovery_scenario,"intermittent");
    require(std::ranges::any_of(c.field(F::recovery_targets).records,
                                [&](const auto& r){return r.id==std::to_string(geo_id);}),
            "Leaving no-orbit mode did not restore normal GEO forecasts");
    c.select(F::recovery_targets,std::to_string(geo_id));
    c.select(F::recovery_scenario,"solar");
    c.select(F::recovery_range,"amateur");
    c.select(F::recovery_scenario,"stable");
    require(std::ranges::none_of(c.field(F::recovery_targets).records,
                [&](const auto& r){return r.id==std::to_string(geo_id);}),
            "Restored a target outside the narrowed radio range");
    c.show(false);
}

void integrated(bool maintain) {
    Settings cfg;
    cfg.maintain=maintain;
    cfg.targets={0,1};
    cfg.scenario=Scenario::stable;
    cfg.cq="CQ AB3PI EM10";
    cfg.duty=5;
    Budget live{789.};
    std::stop_source stop;
    unsigned reports=0,probes=0;
    bool found=false,own=false;
    run(cfg,{},live,stop.get_token(),[&](const Report& r) {
        require(++reports<20,"Probe scheduler stalled");
        if(r.status.find("single CQ")!=std::string::npos) {
            require(r.status.find(cfg.cq)!=std::string::npos,"Probe inherited received data");
            require(r.status.find(!probes?"RS-44":"JO-97")!=std::string::npos,"Wrong probe target");
            if(++probes==2) {
                require(r.rows[0].visits+r.rows[1].visits>=8,"Too many probes");
                stop.request_stop();
            }
        }
        found|=r.events.find("CQ K1ABC FN42")!=std::string::npos;
        own|=r.events.find("decoded  CQ AB3PI")!=std::string::npos;
    });
    require(found&&!own&&probes==2&&live.next==789.,"Simulation echoed a probe, lost callers or touched station budget");
}
void cold_run_and_clear() {
    Controller c({},false);
    c.show(true,satellite::Site{30.503322,-97.801092,275},5);
    c.poll(true);
    c.select(F::recovery_scenario,"cold_fixed");
    c.select(F::recovery_power,"150");
    c.activate(C::recovery_start);
    require(c.running(),"No-orbit search failed to start");
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(265);
    while(c.running()&&std::chrono::steady_clock::now()<deadline) {
        c.poll(true);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    require(!c.running()&&c.enabled(C::recovery_save)&&
        c.field(F::recovery_predictions).text.find("Later reception verified")!=std::string::npos,
        "No-orbit controller did not stop with a saveable verified simulated forecast");
    require(c.enabled(C::recovery_export_tle)&&c.field(F::recovery_tle_text).text.starts_with("SIM TO-108")&&
            c.field(F::recovery_tle_status).text.find("Simulation only")!=std::string::npos,
            "Checked simulated orbit missing from separate TLE preview");
    const auto& records=c.field(F::recovery_targets).records;
    require(std::ranges::any_of(records,[](const auto& row) {
        return row.cells.at(1).text.find("fit · sim UTC")!=std::string::npos;
    }),"Cold map did not receive a fitted orbit");
    c.select(F::recovery_projection,"globe");
    c.activate(C::recovery_clear);
    require(!c.enabled(C::recovery_export_tle)&&!c.enabled(C::recovery_save)&&
            c.field(F::recovery_tle_text).text.empty(),
            "Cleared simulation retained a TLE or enabled stale prediction saving");
    c.select(F::recovery_projection,"flat");
    require(!records.empty()&&std::ranges::all_of(records,[](const auto& row) {
        return row.cells.at(1).text.find("no recovered orbit")!=std::string::npos;
    }),"Clearing the search retained a recovered position");
}

void simulation_save(bool unknown) {
    namespace fs=std::filesystem;
    const auto home=fs::absolute(fs::temp_directory_path())/
        (std::string("datapump-recovery-simulation-save-")+
         (unknown?"unknown-":"named-")+std::to_string(
             std::chrono::steady_clock::now().time_since_epoch().count()));
    require(fs::create_directories(home),"Could not prepare isolated simulation profile");
    struct Cleanup {
        fs::path home;
        ~Cleanup(){std::error_code ec;fs::remove_all(home,ec);}
    } cleanup{home};
#ifdef _WIN32
    require(!_wputenv_s(L"USERPROFILE",home.c_str())&&
            !_wputenv_s(L"LOCALAPPDATA",home.c_str()),
            "Could not isolate simulation prediction profile");
#else
    require(!setenv("HOME",home.c_str(),1)&&!setenv("XDG_DATA_HOME",home.c_str(),1),
            "Could not isolate simulation prediction profile");
#endif
    const auto root=satellite::prediction_directory();
    const auto relative=root.lexically_relative(home);
    require(!relative.empty()&&*relative.begin()!="..",
            "Simulation test prediction path escaped its isolated profile");

    Controller c({},false);
    c.show(true,satellite::Site{30.503322,-97.801092,275},5);
    c.poll(true);
    require(!c.enabled(C::recovery_save),"An unqualified simulation exposed Save predictions");
    c.set_cq("CQ AB3PI EM10");
    if(unknown) {
        c.select(F::recovery_source,"discover_sim");
        require(c.field(F::recovery_center).text=="145825000"&&
                c.enabled(C::recovery_start),"Unknown-transponder simulation did not use its default window");
    } else {
        c.select(F::recovery_scenario,"cold");
        c.toggle(F::recovery_probe,true);
        require(c.field(F::recovery_power).selected=="50"&&
                c.field(F::recovery_antenna).selected=="omni"&&
                c.field(F::recovery_probe).checked&&
                c.field(F::recovery_duty).selected=="1"&&c.enabled(C::recovery_start),
                "TO-108 no-orbit simulation defaults changed");
    }
    c.activate(C::recovery_start);
    require(c.running(),"Simulation controller did not start");
    bool enabled_seen=false;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(405);
    while(c.running()&&std::chrono::steady_clock::now()<deadline) {
        c.poll(true);
        if(c.enabled(C::recovery_save)) {
            const auto& forecast=c.field(F::recovery_predictions).text;
            const auto qualified=unknown?
                forecast.find("later pass checked")!=std::string::npos:
                forecast.find("Later reception verified")!=std::string::npos;
            require(qualified,"Save predictions enabled before a later-pass-checked fit");
            enabled_seen=true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    require(!c.running()&&enabled_seen&&c.enabled(C::recovery_save),
            "Simulation did not finish with a qualified save action");
    const auto& forecast=c.field(F::recovery_predictions).text;
    require(forecast.find("simulation/")!=std::string::npos,
            "Recovery predictions did not show the simulation save directory");
    const auto preview=c.field(F::recovery_tle_text).text;
    const bool peak_tone=!unknown&&forecast.find(" Hz at peak")!=forecast.npos;
    require(c.enabled(C::recovery_export_tle)&&preview.starts_with(unknown?"SIM UNKNOWN":"SIM TO-108"),
            "Enabling full-precision simulation saving removed the separate TLE export");

    fs::create_directories(root);
    const auto simdir=root/"simulation";
    {std::ofstream blocked(simdir);blocked<<"blocked";}
    c.activate(C::recovery_save);
    require(c.enabled(C::recovery_save)&&forecast.find("Save failed")!=std::string::npos,
            "Failed simulation save dropped the checked fits or disallowed retry");
    fs::remove(simdir);
    c.activate(C::recovery_save);
    require(!c.enabled(C::recovery_save)&&
            c.field(F::recovery_predictions).text.find("Saved simulation-")!=std::string::npos,
            "Simulation save did not mark the result saved or disable a duplicate save");
    c.activate(C::recovery_save);
    require(c.field(F::recovery_tle_text).text==preview,"Prediction save changed the TLE preview");
    const auto simulations=load_simulations(root);
    require(simulations.size()==1&&simulations.front().filename.starts_with("simulation-")&&
            fs::path(simulations.front().filename).extension()==".simorbit",
            "Simulation save did not create one timestamped native archive");
    require(simulations.front().named.empty()==unknown&&
            simulations.front().discoveries.empty()!=unknown,
            "Simulation archive did not preserve the selected fit type");
    if(unknown) {
        require(!simulations.front().discoveries.empty()&&
                std::ranges::all_of(simulations.front().discoveries,[](const auto& fit) {
                    return fit.checks>=discovery_min_slots&&fit.arcs>=discovery_min_arcs;
                }),"Unknown simulation archive contains an unqualified fit");
    } else {
        require(!simulations.front().named.empty()&&
                std::ranges::all_of(simulations.front().named,[](const auto& fit) {
                    return fit.checks>=2;
                }),"Named simulation archive contains an unqualified fit");
    }
    require(fs::is_regular_file(simdir/simulations.front().filename),
            "Timestamped simulation archive is not under prediction_directory()/simulation");
    for(const auto& entry:fs::directory_iterator(root))
        require(entry.path()==simdir,"Simulation save polluted the live prediction directory");
    const auto live=satellite::load_latest(root);
    require(live.elements.size()==satellite::builtin_elements().size(),
            "Simulation save changed the live satellite prediction catalog");
    c.activate(C::recovery_clear);
    require(!c.enabled(C::recovery_save)&&!c.enabled(C::recovery_export_tle),
            "Cleared simulation retained an enabled stale save action");
    c.show(false);

    // Open a fresh controller using a different station and clock. Replay
    // must use the archived station and synthetic UTC, without tuning.
    gui::matrix_ui::SatelliteHardware hardware;
    hardware.satellite_clock=[] {return 2000000000.;};
    Controller reopened(hardware,true);
    reopened.show(true,satellite::Site{0.,0.,0.},5);
    reopened.poll(true);
    const auto& view=reopened.field(F::recovery_prediction_view);
    const auto& text=reopened.field(F::recovery_predictions).text;
    require(view.enabled&&view.options.size()==2&&view.selected=="current"&&
            !reopened.enabled(C::recovery_export_tle),"Saved simulation overrode the current search");
    reopened.select(F::recovery_prediction_view,simulations.front().filename);
    require(text.find("Saved simulation")!=text.npos&&text.find("30.50332")!=text.npos&&
            text.find(unknown?"later pass checked":"Geometric RX")!=text.npos&&
            (!peak_tone||text.find("Fitted RX at peak")!=text.npos)&&
            !reopened.enabled(C::recovery_save)&&!reopened.running()&&
            !reopened.field(F::recovery_probe).checked&&reopened.enabled(C::recovery_export_tle)&&
            reopened.field(F::recovery_tle_text).text==preview,
            "Reopened simulation lost the checked pass forecast, changed the TLE or enabled radio operation");
    reopened.select(F::recovery_prediction_view,"current");
    require(!reopened.enabled(C::recovery_export_tle)&&text.find("Saved simulation")==text.npos,
            "Leaving a saved view retained the saved fit");
    reopened.select(F::recovery_prediction_view,simulations.front().filename);
    reopened.select(F::recovery_source,unknown?"discover_radio":"radio");
    require(!view.visible&&!view.enabled&&!reopened.enabled(C::recovery_export_tle)&&
            !reopened.enabled(C::recovery_save)&&text.find("Saved simulation")==text.npos,
            "Reopened simulation crossed into radio mode");
}
void displaced() {
    // No TLE or reference dial from the generator. Allow one complete
    // blind sweep, including the receiver's normal higher-priority visits.
    Settings cfg;
    cfg.targets={1};
    cfg.scenario=Scenario::displaced;
    cfg.watts=150;
    Budget live;
    std::stop_source stop;
    bool found=false;
    run(cfg,{},live,stop.get_token(),[&](const Report& report) {
        const auto& row=report.rows.front();
        require(!report.learned,"A synthetic arc became a prediction update");
        if(row.decodes) {
            found=report.events.find("CQ K1ABC FN42")!=std::string::npos||
                  report.events.find("CQ W2XYZ EM10")!=std::string::npos;
            std::cout<<"Displaced JO-97 acquired after "<<row.visits<<" visits, "
                     <<row.coverage.visited<<" blind tiles\n";
            stop.request_stop();
        } else if(row.coverage.cycles)stop.request_stop();
    });
    require(found,"Did not acquire displaced JO-97 in a blind sweep");
}
}
int main(int argc,char** argv) {
    try {
        if(argc==2&&std::string_view(argv[1])=="--cold-controller")cold_run_and_clear();
        else if(argc==2&&std::string_view(argv[1])=="--save-named")simulation_save(false);
        else if(argc==2&&std::string_view(argv[1])=="--save-unknown")simulation_save(true);
        else {sweep();duty();actions();discovery_controls();maintenance_controls();cold_controller();integrated(false);integrated(true);displaced();}
    }
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
