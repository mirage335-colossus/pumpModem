#include "datapump/satellite/station_time.hpp"
#include "datapump/matrix/fm.hpp"
#include "datapump/satellite/geoid.hpp"
#include "datapump/satellite/courtesy.hpp"
#include "datapump/satellite/terrain.hpp"
#include "../src/gui/application.hpp"
#include "../src/gui/satellite_power.hpp"
#include "fixture_keyfile.hpp"
#include "fixture_satellite_radio.hpp"
#include <chrono>
#include <fstream>
#include <thread>
#include "../src/gui/matrix/satellite_panel.hpp"
#include "../src/gui/matrix/satellite_if_plan.hpp"
#include "../src/gui/matrix/transmit_quiet.hpp"
#include "../src/gui/matrix/transmit_timing.hpp"
#include "datapump/satellite/places.hpp"
#include "../src/gui/matrix/controller.hpp"
#include "../src/gui/legacy/world_map.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <set>
#include <stdexcept>

using namespace datapump;
using namespace datapump::gui;
using namespace datapump::satellite;
using namespace datapump::gui::matrix_ui;
using F=ui::Field;
using C=ui::Command;
using P=ui::Page;
namespace datapump::gui::matrix_ui {
struct SatellitePanelTestAccess {
    static bool native_mixer(const SatellitePanel& panel) {return panel.native_mixer_;}
    static void bind_reservation(SatellitePanel& panel,const satellite::Orbit& orbit,
                                  satellite::Site site,double start,unsigned radius) {
        const auto modes=satellite::catalog();
        const auto it=std::ranges::find(modes,orbit.norad(),&satellite::Mode::norad);
        panel.transfer_=SatelliteTransfer{};
        panel.transfer_->index=it-modes.begin();
        panel.transfer_->schedule=SatelliteSchedule::conditional;
        panel.transfer_->start_utc=start;
        panel.live_context_=SatellitePanel::LiveTransferContext{
            site,{},radius,0,0,0,orbit,0,{},site};
    }
    static void bind_pass(SatellitePanel& panel,int norad,double channel,double until) {
        const auto modes=satellite::catalog();
        const auto it=std::ranges::find(modes,norad,&satellite::Mode::norad);
        panel.active_=it-modes.begin();
        panel.channel_=panel.accepted_channel_=channel;
        std::lock_guard lock(panel.receive_pass_end_->mutex);
        panel.receive_pass_end_->generation=41;
        panel.receive_pass_end_->norad=norad;
        panel.receive_pass_end_->channel=channel;
        panel.receive_pass_end_->utc=until;
    }
    static bool cleared(const SatellitePanel& panel) {
        std::lock_guard lock(panel.receive_pass_end_->mutex);
        return panel.receive_pass_end_->generation==0&&panel.receive_pass_end_->utc==0&&
            panel.receive_pass_end_->norad==0&&panel.receive_pass_end_->channel==0;
    }
    static bool protects_matrix(SatellitePanel& panel,const satellite::Orbit& orbit,
                                satellite::Site site,double utc) {
        const auto modes=satellite::catalog();
        const auto it=std::ranges::find(modes,orbit.norad(),&satellite::Mode::norad);
        const auto i=static_cast<std::size_t>(it-modes.begin());
        panel.predictions_.site=site;
        panel.orbits_.insert_or_assign(orbit.norad(),orbit);
        panel.parents_.insert_or_assign(orbit.norad(),orbit);
        panel.entries_[i].position=orbit.at(utc,site);
        return panel.eligible(i)&&panel.protect_matrix(i,utc);
    }
};
}
namespace {
void check(bool ok,std::string message) {if(!ok)throw std::runtime_error(message);}

void wide_if_tracking() {
    // The same whole search remains inside the physical IF across the
    // full changing Doppler trajectory, independent of any coarse peak.
    for(const auto& mode:catalog())if(!mode.matrix_receive_only()) {
        for(double extra:{0.,42.5,6000.}) {
            const auto plan=matrix_if_plan(mode,0.,extra,false);
            std::optional<double> first_dial;
            for(int j=0;j<=400;++j) {
                const auto predicted=mode.downlink_hz+10000.375-50.*j;
                const auto tune=plan.tune(predicted,{}, {}, {});
                const auto offset=tune.model_hz-tune.radio_hz;
                check(tune.radio_hz==std::round(tune.radio_hz)&&
                      IfAcquisition::covers(plan.band,offset),
                      "Matrix Doppler tuning lost an edge of the guarded search");
                check(std::abs(offset+plan.dial_bias_hz())<=1.,
                      "Matrix Doppler tuning spent residual range on orbital motion");
                if(!first_dial)first_dial=tune.radio_hz;
                check(tune.radio_hz==*first_dial-50.*j,
                      "Matrix downlink VFO stopped following predicted Doppler");
            }
        }
    }
    const MatrixIfPlan rs44{0.,{-3000.,3000.,0.,1000.}};
    const auto first=rs44.tune(435635355.967968,{}, {}, {});
    const auto last=rs44.tune(435625241.021837,{}, {}, {});
    check(first.radio_hz==435635356.&&last.radio_hz==435625241.&&
          std::abs(first.model_hz-first.radio_hz)<.5&&
          std::abs(last.model_hz-last.radio_hz)<.5,
          "RS-44 fixed IF placement did not track the archived Doppler endpoints");
    // The widest search reaches an asymmetric shoulder. Ordinary rounding
    // must still leave every possible tone and its guard inside the IF.
    const MatrixIfPlan widest{0.,{-6000.,6000.,0.,1000.}};
    const auto edge=widest.tune(435635356.375,{}, {}, {});
    check(edge.radio_hz==435636057.&&IfAcquisition::covers(widest.band,edge.model_hz-edge.radio_hz),
          "Fractional prediction clipped the widest search at the upper shoulder");
    const auto corrected=rs44.tune(435635355.967968,{},
        [](std::string_view,double){return 17.25;},"test");
    check(std::abs(corrected.model_hz-first.model_hz+17.25)<1.e-6&&
          corrected.radio_hz==435635339.,"Receiver correction was lost or applied twice in IF tracking");
}
void receive_pass_boundary() {
    const auto el=builtin_elements().at(44909);
    const Orbit orbit(el.line1,el.line2);
    const auto now=orbit.epoch_utc()+360;
    const auto overhead=orbit.at(now,{});
    check(overhead.has_value(),"Missing receive-boundary geometry");
    const Site site{overhead->latitude_deg,overhead->longitude_deg,0};
    const auto visible=predict_passes(orbit,site,now-600.,1800.,{},0.);
    const auto pass=std::ranges::find_if(visible,[&](const auto& p) {
        return p.start_utc<=now&&p.end_utc>=now;
    });
    check(pass!=visible.end(),"No zero-degree pass for receive boundary");
    const auto guard=pass_uncertainty(orbit,site,now,*pass,0.,5);
    const auto end=matrix_receive_pass_end(orbit,site,now,5);
    check(guard.end_seconds&&end&&std::abs(*end-pass->end_utc-*guard.end_seconds-3.)<.01,
          "Matrix closure did not use the setting-crossing uncertainty");
    const auto planned=predict_passes(orbit,site,now-600.,1800.,{},5.);
    check(!planned.empty()&&*end>planned.front().end_utc+3.,
          "Matrix closure used the five-degree planner edge");
    check(matrix_receive_pass_end(orbit,site,pass->end_utc+90.,5).has_value(),
          "Delayed same-pass DATA could not establish its visibility boundary");
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    SatellitePanel panel(fields);
    SatellitePanelTestAccess::bind_reservation(panel,orbit,site,now,5);
    check(panel.live_pass_end()==end,"TX quiet did not use its frozen reservation geometry");
    SatellitePanelTestAccess::bind_pass(panel,43803,435104000.,*end+600.);
    check(panel.live_pass_end()==end,"An unrelated current relay moved the TX quiet horizon");
    panel.finish_transfer();
    check(!panel.live_pass_end(),"A discarded reservation retained a TX quiet horizon");
    SatellitePanelTestAccess::bind_pass(panel,44909,145965000.,*end);
    check(panel.receiving_pass_tail(now),"Assigned receive pass did not retain its tail");
    panel.commit_link(145966000.);
    check(!panel.receiving_pass_tail(now),"Receive pass tail retained an unrelated channel");
    SatellitePanelTestAccess::bind_pass(panel,44909,145965000.,*end);
    panel.stop();
    check(SatellitePanelTestAccess::cleared(panel),"Stopped panel retained a prior pass generation");
    SatellitePanelTestAccess::bind_pass(panel,44909,145965000.,*end);
    panel.source_changed();
    check(SatellitePanelTestAccess::cleared(panel),"Changed station source retained a prior pass boundary");
}
void automatic_receive_visibility() {
    // The remote sender's word finishes later than the central part of the
    // Loveland pass. There is no received DATA yet to hold the dial.
    const GeneralPerturbations gp{44909,1798724104.507296,82.5193,208.5442,.021816,
        43.0585,318.7355,12.79751122,.0000077568,.00000014,0.};
    const Orbit orbit(gp);
    const Site site{40.42,-105.06,1520.};
    constexpr double first=1798767108.096,last=first+491.52;
    const auto passes=predict_passes(orbit,site,first-1200.,2400.,{},5.);
    check(passes.size()==1,"No Loveland pass for automatic receive protection");
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    SatellitePanel panel(fields);
    auto& target=fields[static_cast<unsigned>(F::satellite_target)];
    check(fields[static_cast<unsigned>(F::satellite_pass_use)].selected=="auto"&&
          fields[static_cast<unsigned>(F::satellite_relay_gaps)].selected=="auto",
          "Automatic receive test does not exercise the default public calendars");
    for(const char* selection:{"auto","mode-0"}) {
        target.selected=selection;
        for(double utc:{first,1798767483.,last,last+1.})
            check(SatellitePanelTestAccess::protects_matrix(panel,orbit,site,utc),
                  "An eligible automatic or pinned RS-44 receiver abandoned its first word");
        // Lack of DATA cannot extend this reservation into another pass.
        check(!SatellitePanelTestAccess::protects_matrix(panel,orbit,site,passes.front().end_utc+45.),
              "An idle Matrix receiver prevented observation after its guarded visibility");
    }
    target.selected="mode-1";
    check(!SatellitePanelTestAccess::protects_matrix(panel,orbit,site,first),
          "A different selected satellite retained RS-44 receive ownership");
    target.selected="auto";
    check(panel.select(F::satellite_list,"mode-0")&&
          !SatellitePanelTestAccess::protects_matrix(panel,orbit,site,first),
          "A disabled satellite displaced background observation");
    panel.stop();
}
void transmit_quiet_clock() {
    using namespace std::chrono;
    const auto now=TransmitQuiet::Clock::time_point{seconds(100)};
    TransmitQuiet quiet;
    quiet.start(now,seconds(120),1000.);
    check(quiet.remaining(now+seconds(3),5000.)==117.,
          "Console quiet wait changed with the station timeline");
    quiet.start(now,seconds(120),1000.,true,1080.);
    check(quiet.remaining(now,1000.)==80.&&quiet.remaining(now+seconds(1),1060.)==20.&&
          quiet.remaining(now+seconds(2),1081.)==0.,
          "Virtual scheduled TX quiet did not advance and end with the same pass");
    quiet.start(now,seconds(120),1000.,true);
    check(quiet.remaining(now+seconds(1),1060.)==60.&&quiet.remaining(now+seconds(1),1060.,false)==0.,
          "Virtual quiet used wall seconds or survived a replacement station epoch");
    quiet.start(now,seconds(120),1000.,false,1080.);
    check(quiet.remaining(now+seconds(5),1079.)==1.&&quiet.remaining(now+seconds(5),1081.)==0.,
          "Qualified setting did not cap the physical scheduled TX wait");
    quiet.clear();
    check(quiet.remaining(now,1000.)==0.,"Cancelled TX quiet retained a deadline");
}
void plan_rollover() {
    SatelliteTransfer t{};
    t.schedule=SatelliteSchedule::conditional;
    t.index=0;
    t.start_utc=1798091970.; // 23:59:30 at Cedar Park on 23 December 2026
    t.end_utc=t.start_utc+823.2;
    t.latest_end_utc=t.end_utc+60;
    const auto plan=satellite_tx_plan_text(t,{30.5,-97.8},t.start_utc-165*3600-3599);
    check(plan=="Live TX scheduled · RS-44 V/u · 2026-12-23 23:59:30 CST · in 165h 59m 59s · "
                "duration 823.2 s · est. end 12-24 00:13:13 CST","midnight reservation "+plan);
}
const ui::Record& mode_row(const std::vector<ui::Record>& rows,std::size_t index) {
    const auto id="mode-"+std::to_string(index);
    const auto it=std::ranges::find(rows,id,&ui::Record::id);
    if(it==rows.end())throw std::runtime_error("Missing satellite row "+id);
    return *it;
}
void places() {
    std::set<std::string_view> names,countries,areas,states,provinces;
    std::set<std::pair<double,double>> coordinates;
    for(const auto& city:satellite_places) {
        const auto& site=city.site;
        check(!city.name.empty()&&!city.area.empty()&&!city.country.empty()&&!city.region.empty()&&
              std::abs(site.latitude_deg)<=90&&std::abs(site.longitude_deg)<=180&&site.altitude_m==0&&
              names.insert(city.name).second&&coordinates.emplace(site.latitude_deg,site.longitude_deg).second,
              "invalid or ambiguous city preset: "+std::string(city.name));
        areas.insert(city.area);countries.insert(city.country);
        if(city.country=="United States")states.insert(city.region);
        if(city.country=="Canada")provinces.insert(city.region);
    }
    check(areas.size()==6&&countries.size()>=200&&states.size()==51&&provinces.size()==13,
          "incomplete geographical coverage");
}
void station_height() {
    check(geoid_undulation_m({30.5,-97.5})==-27.25&&geoid_undulation_m({0,0})==17&&
          geoid_undulation_m({0,179.5})==21.5&&geoid_undulation_m({0,180})==geoid_undulation_m({0,-180})&&
          geoid_undulation_m({90,174})==15&&geoid_undulation_m({-90,-180})==-30&&
          !std::isfinite(geoid_undulation_m({91,0})),"EGM2008 grid orientation, interpolation or bounds");
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="simulation";
    constexpr double t=1800000000.;
    panel.poll(t,true,false,false);
    panel.poll(t+.5,true,false,false);
    const auto& history=get(F::satellite_history);
    const auto& height=get(F::satellite_altitude).text;
    check(history.enabled,"missing initial station history");
    for(const auto* bad:{"nan","inf","-501","10001","2.5 km"}) {
        panel.edit_position(F::satellite_altitude,bad);
        check(!panel.activate(C::satellite_set_site)&&history.enabled,"invalid station height was applied");
    }
    panel.edit_position(F::satellite_altitude,"1234.56");
    check(panel.activate(C::satellite_set_site)&&height=="1234.56"&&history.enabled&&
          history.scroll.maximum==86400&&history.scroll.position==0,
          "changing only elevation did not reset the observation context");
    panel.edit_position(F::satellite_latitude,"-");
    check(!panel.activate(C::satellite_set_site),"invalid latitude accepted");
    panel.edit_position(F::satellite_latitude,"40");
    panel.edit_position(F::satellite_longitude,"-105");
    check(std::abs(std::stod(height)-terrain_height_m(40,-105))<.006&&std::stod(height)>1000,
          "coordinate draft failed to refresh terrain height");
    panel.edit_position(F::satellite_altitude,"-20.5");
    panel.edit_position(F::satellite_latitude,"31");
    panel.edit_position(F::satellite_longitude,"35");
    check(panel.activate(C::satellite_set_site)&&height=="-20.50","explicit negative MSL height lost");
    for(const auto* automatic:{"","Auto"}) {
        panel.edit_position(F::satellite_altitude,automatic);
        check(panel.activate(C::satellite_set_site)&&std::abs(std::stod(height)-terrain_height_m(31,35))<.006,
              "auto height did not restore the ground estimate");
    }
}
void gnss_station_application() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    SatellitePanel panel(fields);
    check(panel.can_use_gnss_site(),"fresh Matrix station should accept a GNSS estimate");
    const auto chosen=std::chrono::steady_clock::now();
    panel.use_gnss_site(ScanStation{{35.123456,-105.654321,1600},26,chosen});
    const auto applied=panel.scan_station();
    check(applied&&std::abs(applied->site.latitude_deg-35.123456)<1e-9&&
          std::abs(applied->site.longitude_deg+105.654321)<1e-9&&applied->radius_miles==50,
          "Matrix GNSS station or upward-rounded radius was not applied");
    panel.edit_position(F::satellite_latitude,"40");
    check(!panel.can_use_gnss_site(),"Matrix GNSS application ignored a pending station edit");
    const auto previous=panel.scan_station();
    panel.use_gnss_site(ScanStation{{10,20,0},5,chosen});
    check(panel.scan_station()->site==previous->site,
          "GNSS application overwrote an uncommitted station draft");
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> invalid_fields{};
    SatellitePanel invalid(invalid_fields);
    invalid.use_gnss_site(ScanStation{{10,20,0},501,chosen});
    check(!invalid.scan_station(),
          "GNSS application accepted a radius beyond supported satellite regions");
}
// Run last. Point persistence at a private directory for the remaining lifetime
// of this process, including when the test is run directly outside CTest.
void saved_height() {
    const auto root=std::filesystem::temp_directory_path()/("dp-satellite-height-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    check(std::filesystem::create_directory(root),"temporary station directory");
    struct Cleanup {
        std::filesystem::path root;
        ~Cleanup(){std::error_code e;std::filesystem::remove_all(root,e);}
    } cleanup{root};
#ifdef _WIN32
    check(!_wputenv_s(L"LOCALAPPDATA",root.c_str()),"set station directory");
#elif defined(__APPLE__)
    check(!setenv("HOME",root.c_str(),1),"set station directory");
#else
    check(!setenv("XDG_DATA_HOME",root.c_str(),1),"set station directory");
#endif
    const auto dir=prediction_directory();
    Predictions prior;
    prior.elements=builtin_elements();
    prior.site=Site{30.5,-97.5,272.754};
    const auto& mode=catalog().front();
    prior.adjustments[mode.norad]={1,0,1700000000};
    prior.observations[mode.norad]={{mode.beacon_hz,1700000000,mode.beacon_hz}};
    save_predictions(dir,prior,1600000000);
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> shared_fields{};
    SatellitePanel shared(shared_fields);
    const auto chosen=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    const Site shared_self{33.25,-111.75,510};
    shared.adopt_station(ScanStation{shared_self,0,chosen});
    const auto exported_self=shared.scan_station();
    check(exported_self&&exported_self->site==shared_self&&exported_self->radius_miles==0&&
          exported_self->chosen==chosen&&shared_fields[static_cast<unsigned>(F::satellite_radius)].selected=="0",
          "Shared Matrix Self did not retain its applied point radius and timestamp");
    shared.adopt_station(ScanStation{Site{10,20,0},25,chosen-std::chrono::seconds(1)});
    check(shared.scan_station()->site==shared_self,
          "An older shared Self position replaced the current Matrix choice");
    const Site shared_other{44.5,-73.25,312};
    const auto rx_time=chosen+std::chrono::seconds(1);
    shared.adopt_destination(StationDestination{shared_other,5000,rx_time});
    const auto exported_other=shared.station_destination();
    check(exported_other.site==shared_other&&exported_other.radius_miles==5000&&
          exported_other.chosen==rx_time,
          "Shared Matrix Other did not retain its applied position and radius");
    shared.adopt_destination(StationDestination{shared_other,25,rx_time-std::chrono::seconds(1)});
    check(shared.station_destination().radius_miles==5000,
          "An older shared Other radius replaced the current Matrix choice");
    const auto cleared_at=rx_time+std::chrono::seconds(1);
    shared.adopt_destination(StationDestination{std::nullopt,0,cleared_at});
    check(!shared.station_destination().site&&shared.station_destination().radius_miles==0&&
          shared.station_destination().chosen==cleared_at&&
          shared_fields[static_cast<unsigned>(F::satellite_rx_latitude)].text.empty(),
          "An explicitly cleared shared Other did not clear Matrix reception");
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    SatellitePanel panel(fields);
    check(panel.activate(C::satellite_show_pass)&&fields[static_cast<unsigned>(F::satellite_altitude)].text=="300.00",
          "ellipsoid height was displayed as MSL or replaced by terrain");
    auto apply=[&] {
        check(panel.activate(C::satellite_set_site)&&panel.activate(C::satellite_save),"height snapshot save");
        return load_latest(dir);
    };
    const auto unchanged=apply();
    check(unchanged.site&&unchanged.site->altitude_m==prior.site->altitude_m&&
          !unchanged.adjustments.empty()&&!unchanged.observations.empty(),"rounded height invalidated saved fit");
    // Resetting a synthetic survey must never erase the live snapshot.
    fields[static_cast<unsigned>(F::matrix_source)].selected="simulation";
    check(panel.activate(C::satellite_reset_learning)&&panel.activate(C::satellite_save)&&
          !load_latest(dir).observations.empty(),"simulation reset erased live training");
    fields[static_cast<unsigned>(F::matrix_source)].selected="live";
    check(panel.activate(C::satellite_reset_learning)&&!load_latest(dir).observations.empty(),
          "reset deleted a prior snapshot");
    check(panel.activate(C::satellite_save),"save clean receiver context");
    const auto cleared=load_latest(dir);
    check(cleared.observations.empty()&&cleared.adjustments.empty()&&cleared.site&&
          cleared.elements.at(mode.norad).line1==prior.elements.at(mode.norad).line1&&
          cleared.site->altitude_m==prior.site->altitude_m,"reset lost orbital elements or kept previous fit");
    // Repopulate before exercising both a real clock rollback and a site change.
    save_predictions(dir,prior,SatellitePanel::now());
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> other{};
    SatellitePanel rewound(other);
    other[static_cast<unsigned>(F::matrix_source)].selected="live";
    rewound.poll(1700000100.,true,false,false);
    rewound.poll(1699999900.,true,false,false);
    check(other[static_cast<unsigned>(F::satellite_feedback)].text.find("backward")!=std::string::npos,
          "UTC rollback did not recheck learned observations");
    check(rewound.activate(C::satellite_save)&&load_latest(dir).adjustments.empty()&&
          load_latest(dir).observations.empty(),"retained future samples or adjustment after rewind");
    save_predictions(dir,prior,SatellitePanel::now());
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> original{};
    SatellitePanel resized(original);
    check(resized.activate(C::satellite_show_pass),"restore prior height");
    resized.edit_position(F::satellite_altitude,"301.50");
    check(resized.activate(C::satellite_set_site)&&resized.activate(C::satellite_save),"edit restored height");
    const auto changed=load_latest(dir);
    check(changed.site&&changed.site->altitude_m==274.25&&changed.adjustments.empty()&&changed.observations.empty(),
          "height override lost geoid conversion or reused old beacon context");
}
void prediction_controls(const std::filesystem::path& root);
void prediction_events() {
    const auto root=std::filesystem::temp_directory_path()/("dp-satellite-events-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    check(std::filesystem::create_directory(root),"temporary prediction directory");
    struct Cleanup {
        std::filesystem::path root;
        ~Cleanup(){std::error_code e;std::filesystem::remove_all(root,e);}
    } cleanup{root};
#ifdef _WIN32
    check(!_wputenv_s(L"LOCALAPPDATA",root.c_str()),"set prediction directory");
#elif defined(__APPLE__)
    check(!setenv("HOME",root.c_str(),1),"set prediction directory");
#else
    check(!setenv("XDG_DATA_HOME",root.c_str(),1),"set prediction directory");
#endif
    const auto dir=prediction_directory();
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    SatellitePanel panel(fields);
    const std::string rs=
        "1 44909U 19096E   20121.19801016  .00000010  00000-0  00000+0 0  9993\n"
        "2 44909  82.5240  27.3787 0217431 339.6534  19.6000 12.79706684 16018";
    fields[static_cast<unsigned>(F::satellite_import)].text=rs;
    check(panel.activate(C::satellite_load),"import one satellite");
    Predictions external;
    external.elements[43803]={
        "1 43803U 18099AX  26354.41881063  .00007959  00000-0  20451-3 0  9991",
        "2 43803  97.3908  58.4078 0004220 336.2762  23.8289 15.39557772442222"};
    save_predictions(dir,external,1800000000.);
    check(panel.activate(C::satellite_save),"save local changes after external update");
    auto combined=load_latest(dir);
    check(combined.elements.at(44909).line1==rs.substr(0,rs.find('\n'))&&
          combined.elements.at(43803).line1==external.elements.at(43803).line1,
          "saving one satellite overwrote another update");
    fields[static_cast<unsigned>(F::satellite_import)].text=rs;
    check(panel.activate(C::satellite_load),"repeat import");
    // A local unsaved station edit must be discarded on explicit reload.
    panel.edit_position(F::satellite_latitude,"41");
    check(panel.activate(C::satellite_set_site),"edit station");
    check(panel.activate(C::satellite_reload),"reload shared predictions");
    check(combined.site&&std::abs(std::stod(fields[static_cast<unsigned>(F::satellite_latitude)].text)-
          combined.site->latitude_deg)<1e-6,"reload did not restore saved station");
    check(panel.activate(C::satellite_save)&&
          fields[static_cast<unsigned>(F::satellite_feedback)].text.find("No prediction changes")!=std::string::npos,
          "reload created spurious changes");
    prediction_controls(root);
}
const ui::Control& control(F f,P page=P::matrix_satellite) {
    for(const auto& c:ui::console_screen())if(c.field==f&&c.page==page)return c;
    throw std::runtime_error("control not found");
}
void power_menu() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    SatellitePanel panel(fields);
    const auto& power=fields[static_cast<unsigned>(F::satellite_power)];
    const auto check_menu=[&](bool geo) {
        const auto shared=ui::satellite_power_options(geo);
        check(power.options.size()==shared.size(),"unexpected satellite TX power option count");
        for(std::size_t i=0;i<power.options.size();++i) {
            const auto& o=power.options[i];
            check(o.enabled&&o.label==shared[i].label&&o.id==shared[i].id,
                  "missing or reordered shared satellite power choice "+o.label);
        }
    };
    check_menu(false);
    check(power.selected=="auto"&&power.options.front().id=="auto","missing default Auto");
    for(auto obsolete:{"2","3","5","75","100","2000","auto300"})
        check(!panel.select(F::satellite_power,obsolete)&&power.selected=="auto",
              "unlisted TX power selected");
    for(auto setting:{"auto400","auto200","auto150","auto125","auto75","auto50","1500","40","4","0.002","auto"}) {
        check(panel.select(F::satellite_power,setting)&&panel.select(F::satellite_rig,"manual")&&
              power.selected==setting&&panel.select(F::satellite_rig,"auto")&&power.selected==setting,
              "radio change altered explicit station power or automatic multiplier");
        check_menu(false);
    }
    check(panel.select(F::satellite_power,"auto125")&&panel.select(F::satellite_orbit,"geo")&&
          power.selected=="0.1"&&!panel.select(F::satellite_power,"auto")&&
          !panel.select(F::satellite_power,"auto125"),"GEO inherited automatic LEO drive");
    check_menu(true);
    check(panel.select(F::satellite_power,"0.002")&&panel.select(F::satellite_orbit,"leo")&&
          power.selected=="auto125","GEO power leaked into LEO");
    check_menu(false);
}
void moving_globe() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    const auto el=builtin_elements().at(44909);
    Orbit orbit(el.line1,el.line2);
    const double utc=orbit.epoch_utc()+360;
    panel.poll(utc,true,false,false);
    const auto station=orbit.at(utc,{}).value();
    panel.edit_position(F::satellite_latitude,std::to_string(station.latitude_deg));
    panel.edit_position(F::satellite_longitude,std::to_string(station.longitude_deg));
    check(panel.activate(C::satellite_set_site),"globe test station");
    panel.poll(utc,true,false,false);
    const auto old_rx=get(F::satellite_rx_latitude).text;
    check(mode_row(get(F::satellite_list).records,0).cells.back().text=="FT High",
          "Matrix satellite list omitted the historical public FT activity marker");
    check(panel.activate(C::satellite_pick_tx)&&panel.picking_tx(),"could not arm 2D station placement");
    panel.poll(utc,true,false,false);
    const auto before_toggle=mode_row(get(F::satellite_list).records,0).cells[1].text;
    const auto map=legacy_ui::map_viewport(801,401);
    const auto px=unsigned(std::lround(map.x+(station.longitude_deg+180)*(map.width-1)/360.));
    const auto py=unsigned(std::lround(map.y+(90-station.latitude_deg)*(map.height-1)/180.));
    panel.click(px,py,801,401,panel.revision(),false);
    check(!panel.picking_tx()&&get(F::satellite_place).selected=="custom"&&
          std::abs(std::stod(get(F::satellite_latitude).text)-station.latitude_deg)<.3&&
          get(F::satellite_rx_latitude).text==old_rx&&
          mode_row(get(F::satellite_list).records,0).cells[1].text==before_toggle,
          "2D TX pick did not place only the local station");
    panel.edit_position(F::satellite_latitude,std::to_string(station.latitude_deg));
    panel.edit_position(F::satellite_longitude,std::to_string(station.longitude_deg));
    check(panel.activate(C::satellite_set_site),"could not restore globe test station");
    panel.poll(utc,true,false,false);
    check(panel.select(F::satellite_projection,"sky")&&get(F::satellite_rotation).enabled&&
          !panel.drag(400,200,801,401,panel.revision(),false,false)&&
          panel.drag(420,200,801,401,panel.revision(),true,false)&&panel.select(F::satellite_rotation,"home"),
          "Matrix local sky did not rotate");
    check(panel.select(F::satellite_projection,"SE")&&!get(F::satellite_rotation).enabled&&
          mode_row(get(F::satellite_list).records,0).cells[1].text==before_toggle,
          "Matrix regional view did not lock the bearing or changed the mode");
    panel.select(F::satellite_projection,"globe");
    const auto off=[&] {return mode_row(get(F::satellite_list).records,0).cells[1].text.ends_with("OFF");};
    const auto center=[&](bool press) {
        if(press)panel.drag(400,200,801,401,panel.revision(),false,false);
        else panel.click(400,200,801,401,panel.revision(),false);
    };
    // A release on the same satellite remains valid after a map update.
    center(true);
    panel.poll(utc+2,true,false,false);
    center(false);
    panel.poll(utc+2,true,false,false);
    check(off(),"a moving globe dropped a valid click");
    // A long press in empty space must not select a spacecraft that moves
    // under the pointer between the two paints.
    panel.poll(utc-300,true,false,false);
    center(true);
    panel.poll(utc,true,false,false);
    center(false);
    panel.poll(utc,true,false,false);
    check(off(),"a moving globe selected a different target");
    // Only actual high orbits use the split view at physical altitude.
    check(panel.select(F::satellite_orbit,"geo"),"could not open GEO for split globe placement");
    panel.poll(utc,true,false,false);
    check(panel.activate(C::satellite_pick_rx),"could not arm globe RX placement");
    panel.poll(utc,true,false,false);
    panel.drag(600,200,800,400,panel.revision(),false,false);
    panel.drag(640,200,800,400,panel.revision(),true,false);
    check(panel.picking_rx(),"rotating the globe placed an RX target");
    panel.drag(200,200,800,400,panel.revision(),false,false);
    panel.click(200,200,800,400,panel.revision(),false);
    check(panel.picking_rx(),"orbit inset accepted RX placement");
    panel.select(F::satellite_rotation,"home");
    panel.drag(600,200,800,400,panel.revision(),false,false);
    panel.click(600,200,800,400,panel.revision(),false);
    check(!panel.picking_rx()&&get(F::satellite_peer).selected=="map"&&
          std::abs(std::stod(get(F::satellite_rx_latitude).text)-station.latitude_deg)<.3,
          "split globe did not accept the RX surface point");
    const auto rx_after=get(F::satellite_rx_latitude).text;
    const auto tx_before=get(F::satellite_longitude).text;
    check(panel.activate(C::satellite_pick_tx)&&panel.picking_tx(),"could not arm globe TX placement");
    panel.poll(utc,true,false,false);
    check(panel.activate(C::satellite_pick_tx)&&!panel.picking_tx(),"station placement did not cancel");
    panel.poll(utc,true,false,false);
    check(panel.activate(C::satellite_pick_tx)&&panel.picking_tx(),"could not re-arm globe TX placement");
    panel.poll(utc,true,false,false);
    panel.drag(530,200,800,400,panel.revision(),false,false);
    panel.click(530,200,800,400,panel.revision(),false);
    check(!panel.picking_tx()&&get(F::satellite_rx_latitude).text==rx_after&&
          get(F::satellite_peer).selected=="map"&&
          std::abs(std::stod(get(F::satellite_longitude).text)-std::stod(tx_before))>1.,
          "globe TX pick changed RX or failed to place the local station");
}
void model() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    auto radio=std::make_shared<satellite::fixture::FakeRadio>();
    SatelliteHardware hardware;
    hardware.monitor=std::make_shared<satellite::Monitor>([radio] {
        return std::make_unique<satellite::fixture::LocalRadio>(radio);
    });
    SatellitePanel panel(fields,hardware);
    const auto el=builtin_elements().at(44909);
    Orbit orbit(el.line1,el.line2);
    const auto utc=orbit.epoch_utc()+360;
    panel.poll(utc,true,false,false);
    auto& rows=get(F::satellite_list).records;
    const auto section=std::ranges::find(rows,"receive-only",&ui::Record::id);
    const auto fm=std::ranges::find(rows,"fm-repeaters",&ui::Record::id);
    check(rows.size()==catalog().size()+1&&section!=rows.end()&&!section->enabled&&
          fm!=rows.end()&&!fm->enabled&&fm->cells.front().text.find("single shared channel")!=std::string::npos&&
          mode_row(rows,8).cells[1].text.find("LASARsat")!=std::string::npos&&
          !panel.select(F::satellite_list,"receive-only")&&
          !panel.select(F::satellite_list,"fm-repeaters")&&
          std::ranges::find(rows,"mode-2",&ui::Record::id)==rows.end(),
          "LEO scope, receive-only section or individual FM section missing or interactive");
    const auto& targets=get(F::satellite_target).options;
    check(std::ranges::none_of(targets,[](const auto& o){return o.id=="mode-9"||o.id=="mode-10"||o.id=="mode-11";})&&
          !panel.select(F::satellite_target,"mode-9")&&!panel.select(F::satellite_target,"mode-10")&&
          !panel.select(F::satellite_target,"mode-11"),
          "FM repeaters were preselected or target selection silently opted one in");
    check(panel.select(F::satellite_list,"mode-9")&&
          std::ranges::any_of(get(F::satellite_target).options,[](const auto& o){return o.id=="mode-9";})&&
          panel.select(F::satellite_target,"mode-9")&&get(F::satellite_target).selected=="mode-9",
          "SO-50 did not require an individual opt-in before targeting");
    check(panel.select(F::satellite_list,"mode-10")&&panel.select(F::satellite_target,"mode-10")&&
          panel.select(F::satellite_list,"mode-11")&&panel.select(F::satellite_target,"mode-11"),
          "ISS / SO-131 did not expose one individually opted-in target each");
    check(panel.select(F::satellite_list,"mode-11")&&get(F::satellite_target).selected=="auto"&&
          std::ranges::none_of(get(F::satellite_target).options,[](const auto& o){return o.id=="mode-11";}),
          "disabling SO-131 left a selectable or scheduled target");
    const auto beacon=builtin_elements().at(62391);
    const auto reference=Orbit(beacon.line1,beacon.line2).at(utc,{});
    const auto frame=legacy_ui::map_viewport(2400,1200);
    const auto bx=unsigned(std::lround(frame.x+(reference->longitude_deg+180)*(frame.width-1)/360));
    const auto by=unsigned(std::lround(frame.y+(90-reference->latitude_deg)*(frame.height-1)/180));
    const auto hidden=panel.revision();
    panel.click(bx,by,2400,1200,hidden,false);
    panel.poll(utc,true,false,false);
    check(mode_row(rows,8).cells[1].text.ends_with("ON"),"hidden beacon responded to pointer");
    panel.select(F::satellite_map_filter,"all");
    panel.poll(utc,true,false,false);
    panel.click(bx,by,2400,1200,hidden,false);
    panel.poll(utc,true,false,false);
    check(mode_row(rows,8).cells[1].text.ends_with("ON"),"stale click toggled revealed beacon");
    panel.click(bx,by,2400,1200,panel.revision(),false);
    panel.poll(utc,true,false,false);
    check(mode_row(rows,8).cells[1].text.ends_with("OFF"),"revealed beacon marker did not match its row");
    panel.select(F::satellite_map_filter,"linear");
    panel.poll(utc,true,false,false);
    check(mode_row(rows,8).cells[1].text.ends_with("OFF"),"map scope changed beacon enablement");
    const auto p=orbit.at(utc,{});
    const auto rect=legacy_ui::map_viewport(800,400);
    const auto x=unsigned(std::lround(rect.x+(p->longitude_deg+180)*(rect.width-1)/360.));
    const auto y=unsigned(std::lround(rect.y+(90-p->latitude_deg)*(rect.height-1)/180.));
    panel.click(x,y,800,400,panel.revision(),false);
    panel.poll(utc,true,false,false);
    check(mode_row(rows,0).cells[1].text.find("OFF")!=std::string::npos,"left click did not disable RS-44");
    panel.select(F::satellite_list,"mode-0");
    panel.poll(utc,true,false,false);
    panel.click(x,y,800,400,panel.revision(),true);
    panel.select(F::satellite_operation,"track");
    panel.poll(utc,true,false,false);
    check(panel.channel()==145969000.,"auto selection did not choose overhead RS-44");
    auto location=satellite_site(x,y,800,400);
    location->altitude_m=terrain_height_m(location->latitude_deg,location->longitude_deg)+geoid_undulation_m(*location);
    const auto q=1-orbit.at(utc,*location)->range_rate_km_s/299792.458;
    auto& status=get(F::satellite_status).text;
    check(status.find("LSB TX "+std::to_string(std::llround(145969000/q+1650)))!=std::string::npos,
          "wrong inverting TX "+status);
    check(status.find("USB RX "+std::to_string(std::llround(435633400*q-1650)))!=std::string::npos,
          "wrong downlink "+status);
    check(get(F::satellite_tx_plan).text.starts_with("No TX scheduled")&&
          get(F::satellite_tx_plan).text.find("UL 145.969000 / DL 435.636000")!=status.npos&&
          status.find("Matrix Auto · Δ +4000 Hz")!=status.npos&&status.find("435.612 FT")!=status.npos,
          "nominal Matrix channel or frequency choice missing from idle display");
    panel.poll(utc+1,true,true,false);
    check(status.find("Automatic tuning paused")!=std::string::npos,"tuned before Matrix accepted the link");
    // Both 15 dB station allowances still apply. The 4.3 dB zenith
    // quote fits at 3 dB and fails at 6 dB with exactly the same C/N0.
    const auto installed=panel.cn0();
    check(installed&&panel.scale_windows().matrix&&status.find("margin 4.3 dB")!=status.npos,
          "the 3 dB reserve lost a usable zenith quote "+status);
    check(panel.select(F::satellite_margin,"6"),"missing 6 dB reference reserve");
    panel.poll(utc+1,true,true,false);
    check(panel.cn0()==installed&&panel.effective_watts()==50.&&!panel.scale_windows().matrix&&
          status.find("Matrix limit · Pass duration profile falls below the requested reserve")!=status.npos,
          "an uncalibrated vertical claimed a fitted zenith profile "+status);
    // A 6 dBi directional on each leg also contributes 12 dB of gain.
    check(panel.select(F::satellite_gain,"6"),"missing directional search fixture");
    panel.poll(utc+1,true,true,false);
    check(panel.cn0()&&*panel.cn0()-*installed>41.&&*panel.cn0()-*installed<=42.+1.e-8&&
          panel.effective_watts()==50.,"unexpected directional zenith budget "+status);
    const auto forecast=panel.scale_windows().matrix;
    check(forecast&&forecast->forecast&&forecast->center_hz==435636000.&&forecast->radius_hz>0&&
          forecast->low_hz<forecast->center_hz-forecast->radius_hz&&
          forecast->high_hz>forecast->center_hz+forecast->radius_hz,
          "pending Matrix search did not preview the fitted profile");
    check(get(F::satellite_ptt).enabled&&get(F::satellite_ptt).selected=="auto"&&
          panel.automatic_ptt()&&!panel.automatic_ptt(true)&&
          panel.select(F::satellite_ptt,"civ")&&panel.automatic_ptt()&&panel.automatic_ptt(true)&&
          !panel.transmit_power().ready,"incorrect Auto or CI-V keying policy before radio verification");
    panel.commit_link(panel.channel());
    matrix::Profile applied;
    applied.waveform=matrix::Waveform::fast_62;
    get(F::matrix_radio_mode).selected="calibrated"; // Examine the AF preflight filter.
    panel.poll(utc+2,true,true,false,18.75,0,&applied);
    const auto search=panel.scale_windows().matrix;
    check(search&&!search->forecast&&search->center_hz==435636000.&&search->radius_hz==18.75&&
          search->low_hz==435636000.-1000.-18.75&&search->high_hz==435636000.+937.5+18.75,
          "Matrix bounds lost the applied radius, included RX trim or reversed the USB tones");
    check(status.find("site error alone may exceed search")!=std::string::npos,
          "regional risk not reported against the Matrix search");
    check(status.find("Enter the IC-7100")!=std::string::npos,"accepted link did not advance to USB setup");
    check(panel.effective_watts()&&*panel.effective_watts()==50.&&
          status.find("Est. relay demand ")!=std::string::npos&&
          status.find("Auto · elevation PEP")!=std::string::npos&&
          status.find("Auto target")==std::string::npos&&
          status.find("USB target "+std::to_string(int(2*panel.effective_watts().value()))+"%")!=std::string::npos&&
          !panel.begin_transmit(*panel.effective_watts()),"unverified automatic output or wrong VHF power "+status);
    get(F::matrix_radio_mode).selected="off";
    check(panel.select(F::satellite_power,"4"),"could not switch from Auto to a station limit");
    check(!panel.scale_windows().matrix,"stale Matrix search after uncommitting the link");
    panel.poll(utc+3,true,true,false);
    check(status.find("Automatic tuning paused")!=std::string::npos,"changed budget used old approval");
    panel.commit_link({},"Rejected test budget");
    panel.poll(utc+4,true,true,false);
    check(status.find("Rejected test budget")!=std::string::npos&&panel.console_notice()=="Rejected test budget",
          "rejected plan not reported");
    // The missing-port case above releases the receiver on each poll.
    // Give acquisition a continuous dwell on an in-memory radio.
    get(F::satellite_serial).text="fixture";
    check(panel.activate(C::satellite_set_site),"Could not apply fixture radio port");
    panel.commit_link(panel.channel());
    // Normal controlled reception sees the entire IF at once. It must not
    // wander from the nominal RS-44 channel on the old AF dwell timer.
    for(int seconds:{5,20,35,46})panel.poll(utc+seconds,true,true,false,300.,1.,&applied);
    const auto wide=panel.scale_windows().matrix;
    check(wide&&!wide->forecast&&wide->center_hz==435636000.&&wide->radius_hz>=3000.&&wide->radius_hz<=6000.&&
          wide->low_hz==435636000.-1000.-wide->radius_hz&&wide->high_hz==435636000.+937.5+wide->radius_hz&&
          status.find("IF acquisition")!=status.npos&&
          panel.scale_hz()==435636000.&&panel.channel()==145969000.,
          "wide IF receiver inherited a serial AF acquisition step");
    check(panel.tune_scale({435636200.,145968800.,ScaleMark::tuning,true,ScalePath::downlink})&&
          panel.tune_scale({435636100.,145968900.,ScaleMark::tuning,true,ScalePath::downlink}),
          "live IF receive drag failed");
    panel.poll(utc+46,true,true,false,300.,1.,&applied);
    const auto adjusted=panel.scale_windows().matrix;
    check(adjusted&&!adjusted->forecast&&adjusted->center_hz==435636100.&&
          panel.channel()==145969000.&&status.find("Automatic tuning paused")==status.npos,
          "RX-only tuning lost the accepted Matrix profile or left the IF receiver paused");
    const ScalePoint away{435636200.,145968800.,ScaleMark::tuning,true,ScalePath::uplink};
    const ScalePoint back{435636000.,145969000.,ScaleMark::matrix,false,ScalePath::uplink};
    check(panel.tune_scale(away)&&panel.tune_scale(back),"live IF transmit drag failed");
    panel.poll(utc+46,true,true,false,300.,1.,&applied);
    check(panel.scale_windows().matrix&&!panel.scale_windows().matrix->forecast&&
          panel.scale_windows().matrix->center_hz==435636100.&&panel.channel()==145969000.&&
          status.find("Automatic tuning paused")==status.npos,
          "returning to an accepted uplink before poll lost live reception");
    check(panel.tune_scale({.path=ScalePath::reset}),"cannot reset live IF tuning");
    panel.poll(utc+46,true,true,false,300.,1.,&applied);
    check(panel.scale_windows().matrix&&!panel.scale_windows().matrix->forecast&&
          panel.scale_windows().matrix->center_hz==435636000.,"RX reset lost Matrix acceptance");
    check(panel.tune_scale(away),"cannot select an unapproved uplink");
    panel.poll(utc+46,true,true,false,300.,1.,&applied);
    check(panel.channel()==away.uplink_hz&&status.find("Automatic tuning paused")!=status.npos&&
          (!panel.scale_windows().matrix||panel.scale_windows().matrix->forecast),
          "a new uplink inherited approval from the previous Matrix carrier");
    check(panel.tune_scale(back),"cannot restore Matrix uplink");
    panel.commit_link(back.uplink_hz);
    // An unconfirmed PEP reference deliberately keeps the narrow AF split.
    // It must retain timed stepping and hold the current window during DATA.
    get(F::matrix_radio_mode).selected="calibrated";
    for(int seconds:{47,62,77,88})panel.poll(utc+seconds,true,true,false,300.,1.,&applied);
    const auto stepped=panel.scale_windows().matrix;
    check(stepped&&!stepped->forecast&&stepped->center_hz==435636700.&&stepped->radius_hz==300.&&
          panel.scale_hz()==435636000.&&panel.channel()==145969000.,
          "RS-44 acquisition step failed to move only the receiver search");
    for(int seconds:{102,116,129})panel.poll(utc+seconds,true,true,false,300.,1.,&applied,true);
    const auto held=panel.scale_windows().matrix;
    check(held&&held->center_hz==stepped->center_hz&&
          status.find("waiting for DATA or five quiet slots")!=status.npos,
          "admitted DATA lost its dial before scoring closing silence");
    get(F::matrix_radio_mode).selected="off";
    panel.poll(utc+189,true,false,true);
    check(panel.channel()==145969000.,"changed during TX");
    check(!panel.select(F::satellite_target,"mode-2"),
          "GEO target was offered in LEO scope");
    panel.select(F::satellite_orbit,"geo");
    panel.select(F::satellite_target,"mode-2");
    panel.select(F::satellite_bands,"microwave");
    get(F::satellite_rx_lo).text="0";get(F::satellite_tx_lo).text="2256000000";
    panel.activate(C::satellite_set_site);
    panel.poll(utc+86400*31,true,false,false);
    check(!panel.channel()&&mode_row(rows,2).cells[2].text.starts_with("Needs converter"),
          "QO-100 downlink exceeded the CI-V frequency representation "+status);
    get(F::satellite_rx_lo).text="9750000000";
    panel.activate(C::satellite_set_site);
    panel.poll(utc+86400*31,true,false,false);
    check(!mode_row(rows,2).cells[2].text.starts_with("Needs converter"),
          "739 MHz receive IF was rejected by a stock tuning table "+status);
    // A selected GEO target can be outside the local footprint. In that
    // case the panel reports the in-band prediction warning collectively.
    check((status.find("over seven days old")!=status.npos||status.find("old or future elements")!=status.npos)&&
          status.find("UTC and refresh satellite predictions")!=status.npos,
          "missing stale warning or refresh guidance "+status);
    panel.select(F::satellite_operation,"scan");
    panel.poll(utc+86400*31,true,false,false);
    check(!panel.channel()&&status.find("Check converter LOs")==std::string::npos,
          "representable 739 MHz IF was rejected during survey "+status);
    panel.select(F::satellite_target,"auto");
    panel.poll(utc+86400*31+40,true,true,false);
    check(!panel.channel()&&status.find("Select a GEO target")!=std::string::npos&&
          status.find("Check converter LOs")==std::string::npos,"unselected GEO target used automatically");
    panel.stop();
}
void tuning_scale() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="live";
    panel.select(F::satellite_rig,"manual");
    const auto elements=builtin_elements().at(44909);
    const double utc=Orbit(elements.line1,elements.line2).epoch_utc();
    const auto tick=[&] {panel.poll(utc,true,false,false);}; // No audio or radio.
    tick();
    panel.select(F::satellite_target,"mode-0");
    panel.select(F::satellite_radius,"0");
    const ScalePoint automatic{435636000.,145969000.,ScaleMark::matrix};
    check(panel.scale_index()==0&&panel.tune_scale(automatic),"cannot select pinned Matrix channel");
    tick();
    const double dial=panel.radio_dial();
    check(panel.radio_index()==0&&panel.scale_hz()==automatic.downlink_hz&&panel.channel()==automatic.uplink_hz&&
          dial>435590000.&&dial<435650000.&&!panel.radio_transmission(),"bad Matrix RF or radio dial");
    const auto shifted=satellite_scale_step(catalog()[0],panel.scale_hz(),5);
    const auto forecast=panel.scale_forecast(0);
    check(forecast&&forecast->forecast&&forecast->center_hz==automatic.downlink_hz&&
          forecast->radius_hz==3000.&&forecast->low_hz==435632000.&&forecast->high_hz==435640000.&&
          !panel.scale_forecast(catalog().size()),"inactive Matrix forecast lost RS-44 acquisition or tone bounds");
    check(shifted.has_value(),"no split tuning step");
    auto split=*shifted;
    split.path=ScalePath::downlink;
    check(panel.tune_scale(split),"inverting relay RX step failed");
    tick();
    check(panel.channel()==automatic.uplink_hz&&panel.scale_uplink_hz()==automatic.uplink_hz&&
          panel.scale_hz()==split.downlink_hz&&std::abs(panel.radio_dial()-dial-500.)<=1.&&
          get(F::satellite_offset).text=="Auto","RX step moved TX or failed to steer the physical dial");
    const auto split_dial=panel.radio_dial();
    panel.commit_link(panel.channel());
    panel.poll(utc,true,false,false,301.);
    check(panel.scale_windows().matrix&&panel.scale_windows().matrix->center_hz==split.downlink_hz&&
          panel.scale_windows().matrix->radius_hz==301.,"RX adjustment did not steer Matrix search");
    split.path=ScalePath::uplink;
    check(panel.tune_scale(split),"inverting relay TX step failed");
    tick();
    check(panel.channel()==split.uplink_hz&&panel.scale_uplink_hz()==145968500.&&
          panel.scale_hz()==split.downlink_hz&&panel.radio_dial()==split_dial&&
          get(F::satellite_offset).text=="3500","TX step moved RX or lost inversion");
    auto snap=automatic;
    snap.path=ScalePath::uplink;
    check(panel.tune_scale(snap),"TX snap to Matrix failed");
    tick();
    check(panel.channel()==automatic.uplink_hz&&panel.radio_dial()==split_dial&&
          panel.scale_hz()==split.downlink_hz,"TX snap recalled both sides");
    auto together=satellite_scale_step(catalog()[0],panel.scale_hz(),1);
    check(together.has_value(),"no coordinated Matrix tuning step");
    together->path=ScalePath::together;
    check(panel.tune_scale(*together),"coordinated Matrix tuning failed");
    tick();
    check(panel.scale_hz()==split.downlink_hz+100.&&panel.scale_uplink_hz()==automatic.uplink_hz-100.&&
          panel.channel()==automatic.uplink_hz-100.&&get(F::satellite_offset).text=="3900",
          "coordinated Matrix tuning changed the existing RX/TX split");
    auto lower_edge=satellite_scale_at(catalog()[0],catalog()[0].downlink_hz-catalog()[0].bandwidth_hz/2);
    check(lower_edge.has_value(),"missing lower RS-44 passband edge");
    lower_edge->path=ScalePath::together;
    check(!panel.tune_scale(*lower_edge)&&panel.scale_hz()==split.downlink_hz+100.&&
          panel.channel()==automatic.uplink_hz-100.&&get(F::satellite_offset).text=="3900",
          "center gesture moved one half when the split uplink would leave the passband");
    check(panel.tune_scale({.path=ScalePath::reset}),"cannot reset split tuning");
    tick();
    check(panel.channel()==automatic.uplink_hz&&panel.scale_hz()==automatic.downlink_hz&&panel.radio_dial()==dial,
          "reset did not restore paired Matrix tuning");
    check(panel.tune_scale({435640000.,145965000.,ScaleMark::tuning})&&get(F::satellite_offset).text=="0"&&
          panel.tune_scale(automatic),"inverting transponder center showed a signed zero");
    panel.select(F::satellite_rig,"auto");
    auto shoulder=satellite_scale_at(catalog()[0],catalog()[0].downlink_hz+catalog()[0].bandwidth_hz/2+100,
                                     {.wide_if=true});
    check(shoulder&&shoulder->mark==ScaleMark::receive,"no wide IF shoulder");
    shoulder->path=ScalePath::downlink;
    check(panel.tune_scale(*shoulder),"cannot move Matrix RX into the IF shoulder");
    tick();
    shoulder->path=ScalePath::uplink;
    check(!panel.tune_scale(*shoulder)&&panel.channel()==automatic.uplink_hz&&
          panel.scale_hz()==shoulder->downlink_hz&&get(F::satellite_operation).selected=="track",
          "RX shoulder changed Matrix operation or allowed out-of-band TX");
    check(panel.tune_scale({.path=ScalePath::reset}),"cannot reset shoulder tuning");
    panel.select(F::satellite_rig,"manual");
    check(shifted&&panel.tune_scale(*shifted),"inverting relay step failed");
    tick();
    check(panel.channel()==145968500.&&panel.scale_hz()==435636500.&&
          std::abs(panel.radio_dial()-dial-500.)<=1.&&get(F::satellite_offset).text=="3500",
          "step lost Doppler or used the wrong side of an inverting transponder");
    panel.commit_link(panel.channel());
    panel.poll(utc,true,false,false,301.);
    check(panel.scale_windows().matrix&&panel.scale_windows().matrix->center_hz==435636500.&&
          panel.scale_windows().matrix->radius_hz==301.,"Matrix search did not follow the manual channel");
    check(panel.tune_scale(automatic)&&get(F::satellite_offset).text=="Auto","Matrix mark did not restore Auto");
    check(!panel.scale_windows().matrix,"automatic channel inherited a manual search window");
    tick();
    check(panel.radio_dial()==dial&&panel.tune_scale({435605000.,0,ScaleMark::beacon}),"cannot follow RS-44 beacon");
    tick();
    check(!panel.channel()&&panel.scale_hz()==435605000.&&get(F::satellite_operation).selected=="beacon",
          "reference selected a transmit channel");
    check(!panel.tune_scale({435613500.,145991500.,ScaleMark::ft}),"stale catalog FT marker accepted");
    std::optional<ScalePoint> ft;
    for(unsigned x=0;x<640;++x) {
        ft=satellite_scale_pick(catalog()[0],x,640);
        if(ft&&ft->mark==ScaleMark::ft)break;
    }
    check(ft&&ft->mark==ScaleMark::ft&&panel.tune_scale(automatic),"missing FT snap or Matrix channel");
    split=*ft;
    split.path=ScalePath::downlink;
    check(panel.tune_scale(split),"RX snap to FT failed");
    tick();
    check(panel.scale_hz()==ft->downlink_hz&&panel.channel()==automatic.uplink_hz&&
          get(F::satellite_operation).selected=="track","FT snap disabled the Matrix uplink");
    split.path=ScalePath::uplink;
    check(panel.tune_scale(split),"TX snap to FT failed");
    tick();
    check(panel.scale_hz()==ft->downlink_hz&&panel.channel()==ft->uplink_hz&&
          get(F::satellite_operation).selected=="track","matching FT snaps did not rejoin the two halves");
    check(panel.tune_scale(*ft),"FT center not selectable");
    tick();
    const auto ft_dial=panel.radio_dial();
    check(!panel.channel()&&!panel.scale_uplink_hz()&&!panel.tune_scale(split)&&
          panel.scale_hz()==435614400.&&panel.scale_windows().ft_dial_hz==435612900.&&
          get(F::satellite_operation).selected=="listen"&&
          get(F::satellite_offset).text=="Auto","FT preset changed the shared Matrix channel");
    for(int steps:{1,-2,1}) {
        const auto before=panel.radio_dial();
        const auto next=satellite_scale_step(catalog()[0],panel.scale_hz(),steps,4000);
        check(next&&panel.tune_scale(*next),"Matrix FT wheel step rejected");
        tick();
        check(!panel.channel()&&get(F::satellite_operation).selected=="listen"&&
              panel.scale_windows().ft_dial_hz==panel.scale_hz()-1500.&&
              std::abs(panel.radio_dial()-before-100.*steps)<=1.,
              "Matrix FT wheel changed the audio reference or receiver step");
    }
    check(panel.radio_dial()==ft_dial,"Matrix FT wheel did not return to the same dial");
    check(panel.tune_scale({435615400.,145989600.,ScaleMark::tuning}),"listen-only sweep failed");
    tick();
    check(!panel.channel()&&panel.scale_windows().ft_dial_hz==435613850.&&std::abs(panel.radio_dial()-ft_dial-950.)<=1.,
          "listen sweep lost the FT 1500 Hz or normal 1550 Hz audio reference");
    check(get(F::satellite_status).text.starts_with("Listen only · Manual RX"),
          "manual survey was labeled as the FT preset");
    panel.select(F::satellite_operation,"scan");
    bool saw_tile=false;
    for(int t=0;t<80&&!saw_tile;t+=8) {
        panel.poll(utc+t,true,false,false);
        if(get(F::satellite_status).text.find("passband search")==std::string::npos)continue;
        check(panel.scale_windows().ft_dial_hz==panel.scale_hz()-1500.,
              "Matrix Search bands did not shade the selected receiver tile");
        saw_tile=true;
    }
    check(saw_tile,"no Matrix passband tile available for the search display");
    check(panel.tune_scale(automatic)&&panel.tune_scale(*shifted),"second channel selection failed");
    panel.select(F::satellite_target,"mode-3");
    check(panel.scale_index()==3&&get(F::satellite_offset).text=="Auto"&&!panel.tune_scale(*shifted),
          "satellite switch reused a stale inverting relay channel");
    check(panel.tune_scale({29455000.,145905000.,ScaleMark::tuning}),"non-inverting tuning failed");
    tick();
    check(panel.channel()==145905000.&&panel.scale_hz()==29455000.,"non-inverting channel reversed");
    const auto ao7=panel.radio_dial();
    check(panel.tune_scale({29455100.,145905100.,ScaleMark::tuning,true,ScalePath::uplink}),
          "non-inverting TX step failed");
    tick();
    check(panel.channel()==145905100.&&panel.scale_hz()==29455000.&&panel.radio_dial()==ao7,
          "non-inverting TX step displaced RX");
    panel.select(F::satellite_target,"mode-7");
    check(panel.tune_scale({145890000.,0,ScaleMark::auxiliary}),"TO-108 auxiliary reference missing");
    tick();
    check(panel.scale_hz()==145890000.&&!panel.channel(),"auxiliary reference left an uplink active");
    check(panel.select(F::satellite_list,"mode-9"),"SO-50 could not be individually enabled for its tuning preset");
    panel.select(F::satellite_target,"mode-9");
    check(panel.tune_scale({436800000.,145850000.,ScaleMark::fm}),"SO-50 stepped receiver missing");
    tick();
    check(panel.scale_hz()==436800000.&&!panel.channel(),"FM voice link became a Matrix link");
    panel.select(F::satellite_orbit,"geo");
    panel.select(F::satellite_target,"mode-2");
    for(double hz:{10489500000.,10489750000.,10490000000.}) {
        check(panel.tune_scale({hz,0,ScaleMark::beacon}),"QO-100 beacon missing");
        tick();
        check(panel.scale_hz()==hz&&!panel.channel(),"QO-100 beacon created a transmit channel");
    }
    panel.stop();
    check(!panel.radio_dial()&&!panel.radio_index(),"satellite dial still active after stop");

    SurveySetup survey;
    survey.enabled.resize(catalog().size());
    survey.enabled[0]=true;
    survey.target=0;
    survey.operation="listen";
    survey.site={30.5,-97.8,0};
    survey.orbits.try_emplace(44909,elements.line1,elements.line2);
    survey.monitor_hz=ft->downlink_hz;
    survey.monitor_ft=true;
    survey.trims.set(catalog()[0],{-1200.,0.});
    SurveyScene scene(survey,utc);
    const auto t=scene.state().utc;
    const auto position=survey.orbits.at(44909).at(t,survey.site).value();
    scene.step();
    const auto expected=(ft->downlink_hz-1200.)*(1-position.range_rate_km_s/299792.458)-1500.;
    check(scene.state().selection.index==0&&!scene.state().selection.beacon_tile&&
          std::abs(scene.state().rx_hz-expected)<.01,
          "simulated FT preset lost its receive trim, Doppler or audio center");
}
void virtual_relay_tuning() {
    // Set the station identity without starting audio, pipes or radio control.
    struct Radio final:virtual_radio::Endpoint {
        bool guest() const noexcept override {return false;}
        double utc() const noexcept override {return 0;}
        unsigned speed() const noexcept override {return 1;}
        std::uint64_t epoch() const noexcept override {return 1;}
        void tune(const RigPlan&) override {}
        void key(bool) override {}
        bool keyed() const override {return false;}
        bool begin_capture() override {return false;}
        void end_capture() override {}
        bool read(virtual_radio::Samples&,double&,std::uint64_t&,std::stop_token) override {return false;}
        bool write(const virtual_radio::Samples&,std::stop_token) override {return false;}
    };
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="live";
    panel.select(F::satellite_rig,"manual");
    const auto elements=builtin_elements().at(44909);
    const double utc=Orbit(elements.line1,elements.line2).epoch_utc();
    auto tick=[&] {panel.poll(utc,true,false,false);};
    tick();
    panel.select(F::satellite_target,"mode-0");
    panel.select(F::satellite_operation,"track");
    tick();
    const double physical=panel.radio_dial();
    virtual_radio::station.store(std::make_shared<Radio>());
    tick();
    panel.select(F::satellite_operation,"track"); // A new source starts in Map only.
    tick();
    const double nominal=panel.radio_dial();
    check(std::abs(nominal-physical-2600.)<=1.&&panel.scale_hz()==435636000.,
          "live virtual RS-44 inherited the physical relay bias");
    check(panel.activate(C::satellite_show_calibration),"cannot open virtual calibration");
    get(F::satellite_rx_trim).text="125";
    check(panel.activate(C::satellite_set_site),"virtual RX correction rejected");
    tick();
    check(std::abs(panel.radio_dial()-nominal-125.)<=1.,"virtual station ignored explicit RX trim");
    virtual_radio::station.store({});
    panel.stop();
}
void receiver_controls() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="live";
    const auto elements=builtin_elements().at(44909);
    const Orbit orbit(elements.line1,elements.line2);
    const double utc=orbit.epoch_utc();
    panel.poll(utc,true,false,false);
    const auto point=orbit.at(utc,{}).value();
    get(F::satellite_latitude).text=std::to_string(point.latitude_deg);
    get(F::satellite_longitude).text=std::to_string(point.longitude_deg);
    check(panel.activate(C::satellite_set_site),"receive control station failed");
    panel.select(F::satellite_target,"mode-0");
    panel.select(F::satellite_operation,"track");
    panel.poll(utc,true,false,false);
    check(!get(F::satellite_rx_trim).visible&&!get(F::satellite_trim_target).visible&&get(F::satellite_peer_gain).visible&&
          !get(F::satellite_rx_lo).visible&&!get(F::satellite_tx_lo).visible&&
          get(F::satellite_rx_trim).text=="Auto"&&get(F::satellite_peer_gain).selected=="same",
          "LEO receive controls missing or obscured by microwave fields");
    check(panel.activate(C::satellite_show_calibration)&&get(F::satellite_rx_trim).visible&&
          get(F::satellite_trim_target).visible&&get(F::satellite_calibration_status).visible,
          "manual calibration did not open");
    check(get(F::satellite_shared_cn0).selected=="auto"&&get(F::satellite_shared_cn0).options.size()==37&&
          get(F::satellite_shared_cn0).options[1].id=="20"&&get(F::satellite_shared_cn0).options.back().id=="55",
          "shared waveform choice has incorrect defaults or range");
    check(panel.activate(C::satellite_show_model)&&get(F::satellite_shared_cn0).visible&&
          get(F::satellite_shared_cn0).enabled&&!get(F::satellite_qo_reference).visible,
          "live shared waveform choice is missing from Relay model");
    const auto& indoor=get(F::satellite_indoor_loss);
    check(indoor.visible&&indoor.enabled&&indoor.selected=="0"&&indoor.options.size()==16&&
          indoor.options.back().id=="70"&&!panel.select(F::satellite_indoor_loss,"-10"),
          "invalid default, visibility or range for peer indoor loss");
    const auto& gaps=get(F::satellite_relay_gaps);
    check(gaps.visible&&gaps.enabled&&gaps.selected=="auto"&&gaps.options.size()==6&&
          gaps.options[1].id=="off"&&gaps.options.back().id=="20"&&
          !panel.select(F::satellite_relay_gaps,"2"),"invalid relay gap defaults or choices");
    const auto status=[&]()->const std::string& {return get(F::satellite_status).text;};
    const auto tx_line=[&] {
        const auto start=status().find("LSB TX ");
        check(start!=status().npos,"missing paired transmit dial");
        return status().substr(start,status().find('\n',start)-start);
    };
    const auto expected_tx=tx_line();
    check(status().find("RS-44 V/u RX Auto · -2600 Hz")!=status().npos,"missing independent receive estimate");
    const auto power=panel.effective_watts();
    // At zenith every gain through 5 dBi pays the full 12 dB pattern
    // allowance plus 3 dB station loss. Test each leg independently.
    check(get(F::satellite_gain).selected=="auto"&&
          std::ranges::any_of(get(F::satellite_peer_gain).options,[](const auto& option) {
              return option.id=="auto"&&option.label=="Auto · vertical";
          })&&panel.cn0()&&status().find("Vertical · TX + RX · includes 3.0 dB installation per vertical")!=status().npos&&
          status().find(" · public reference")!=status().npos&&
          status().find("Modeled demand ")!=status().npos&&
          status().find("% of nominal output · before limiting")!=status().npos&&
          status().find("Station loss · TX 15.0 dB · RX 15.0 dB")!=status().npos,
          "default zenith station budget omitted automatic losses "+status());
    const auto both=*panel.cn0();
    const auto gain_case=[&](const char* station,const char* peer) {
        check((get(F::satellite_gain).selected==station||panel.select(F::satellite_gain,station))&&
              (get(F::satellite_peer_gain).selected==peer||panel.select(F::satellite_peer_gain,peer)),
              "could not set the station and receiver gains");
        panel.poll(utc,true,false,false);
        check(panel.cn0()&&panel.effective_watts()==power&&tx_line()==expected_tx,
              "a station loss changed the drive or dial "+status());
        return *panel.cn0();
    };
    check(gain_case("0","same")==both&&gain_case("0","0")==both&&gain_case("auto","0")==both,
          "Auto and explicit 0 dBi forecast different vertical paths");
    const auto low=gain_case("-3","same");
    check(low<both&&gain_case("-3","-3")==low&&status().find("Vertical · TX + RX")!=status().npos&&
          status().find("Peer RX gain -3.0 dBi · local TX -3.0 dBi")!=status().npos&&
          status().find("Station loss · TX 15.0 dB · RX 15.0 dB")!=status().npos,
          "negative station gain bypassed its vertical losses "+status());
    const auto high=gain_case("5","same");
    check(high>both&&gain_case("5","5")==high&&status().find("Vertical · TX + RX")!=status().npos&&
          status().find("Peer RX gain 5.0 dBi · local TX 5.0 dBi")!=status().npos&&
          status().find("Station loss · TX 15.0 dB · RX 15.0 dB")!=status().npos,
          "5 dBi station omitted its vertical pattern or its positive gain "+status());
    const auto tx_only=gain_case("5","6");
    check(tx_only>high&&status().find("Vertical · TX")!=status().npos&&
          status().find("Station loss · TX 15.0 dB · RX 0.0 dB")!=status().npos,
          "directional receiver still paid the vertical loss "+status());
    const auto rx_only=gain_case("6","5");
    check(rx_only>high&&status().find("Vertical · RX")!=status().npos&&
          status().find("Station loss · TX 0.0 dB · RX 15.0 dB")!=status().npos,
          "vertical receiver inherited the directional transmitter "+status());
    const auto explicit_auto=gain_case("6","auto");
    check(explicit_auto<rx_only&&gain_case("6","0")==explicit_auto,
          "explicit Auto receiver failed to retain its 0 dBi vertical");
    const auto directional=gain_case("6","same");
    check(directional>tx_only&&directional>rx_only&&status().find("Vertical ·")==status().npos&&
          gain_case("6","6")==directional&&gain_case("auto","same")==both,
          "directional gain, same-as-station or automatic budget restoration failed");
    check(power==50.&&panel.select(F::satellite_power,"auto50"),"overhead VHF Auto is not 50 W");
    panel.poll(utc,true,false,false);
    check(panel.effective_watts()==25.&&panel.select(F::satellite_power,"40"),
          "Auto 50% did not scale the overhead VHF setting");
    panel.poll(utc,true,false,false);
    check(panel.effective_watts()==40.&&panel.select(F::satellite_power,"auto"),
          "fixed 40 W still selected Auto");
    panel.poll(utc,true,false,false);
    check(panel.effective_watts()==power,"restoring Auto lost overhead VHF drive");
    const auto loss=panel.path_loss();
    const auto coverage=mode_row(get(F::satellite_list).records,0).cells[2].text;
    check(panel.activate(C::satellite_show_calibration),"could not reopen calibration");
    get(F::satellite_rx_trim).text="0";
    check(panel.activate(C::satellite_set_site),"explicit nominal receive trim rejected");
    panel.poll(utc,true,false,false);
    check(status().find("RS-44 V/u RX trim 0 Hz")!=status().npos&&tx_line()==expected_tx&&
          panel.channel()==145969000.&&panel.path_loss()==loss,
          "receive trim altered the uplink channel, power model or public Matrix carrier");
    const auto initial_target=get(F::satellite_trim_target).selected;
    get(F::satellite_tx_trim).text="125";
    check(panel.activate(C::satellite_show_pass)&&panel.activate(C::satellite_set_site),
          "could not apply station with an independent calibration draft");
    panel.poll(utc,true,false,false);
    check(tx_line()==expected_tx&&panel.activate(C::satellite_show_calibration)&&
          get(F::satellite_tx_trim).text=="125"&&get(F::satellite_trim_target).selected==initial_target,
          "hidden calibration was applied or discarded");
    check(!panel.select(F::satellite_trim_target,"mode-1"),
          "switching trim targets discarded an unapplied correction");
    check(panel.activate(C::satellite_set_site),"independent transmit trim rejected");
    panel.poll(utc,true,false,false);
    check(tx_line()!=expected_tx&&panel.channel()==145969000.&&
          status().find("TX trim 125 Hz")!=status().npos,
          "transmit trim did not change the radio dial independently of the Matrix carrier");
    check(panel.select(F::satellite_trim_target,"mode-1")&&
          get(F::satellite_rx_trim).text=="Auto"&&get(F::satellite_tx_trim).text=="0",
          "a second satellite inherited the first satellite's corrections");
    get(F::satellite_rx_trim).text="-1200";
    get(F::satellite_tx_trim).text="-75";
    check(panel.activate(C::satellite_set_site)&&panel.select(F::satellite_trim_target,initial_target)&&
          get(F::satellite_rx_trim).text=="0"&&get(F::satellite_tx_trim).text=="125",
          "per-satellite corrections were not retained across target changes");
    get(F::satellite_rx_trim).text="Auto";
    get(F::satellite_tx_trim).text="0";
    check(panel.activate(C::satellite_set_site),"could not restore automatic receive and nominal transmit");
    panel.poll(utc,true,false,false);
    check(status().find("RS-44 V/u RX Auto · -2600 Hz")!=status().npos&&tx_line()==expected_tx,
          "automatic receive and explicit nominal receive were conflated");
    check(panel.select(F::satellite_trim_target,"mode-1")&&get(F::satellite_rx_trim).text=="-1200"&&
          get(F::satellite_tx_trim).text=="-75"&&panel.select(F::satellite_trim_target,initial_target),
          "switching targets overwrote the other satellite's corrections");
    check(panel.select(F::satellite_trim_target,"mode-1")&&panel.activate(C::satellite_reset_calibration)&&
          get(F::satellite_rx_trim).text=="Auto"&&get(F::satellite_tx_trim).text=="0"&&
          panel.select(F::satellite_trim_target,initial_target),"per-satellite reset failed");
    check(panel.select(F::satellite_peer_gain,"12"),"destination gain not selectable");
    panel.poll(utc,true,false,false);
    check(panel.effective_watts()==power&&panel.path_loss()&&loss&&*panel.path_loss()<*loss&&
          mode_row(get(F::satellite_list).records,0).cells[2].text==coverage&&
          status().find("Peer RX gain 12.0 dBi")!=status().npos,
          "destination receive gain failed to improve the path independently of power and map coverage");
    const auto physical_cn0=panel.cn0();
    check(panel.select(F::satellite_shared_cn0,"35"),"live shared waveform selection rejected");
    panel.poll(utc,true,false,false);
    check(panel.effective_watts()==power&&panel.cn0()==physical_cn0&&
          status().find("Shared C/N₀ 35 dB-Hz · Margin 3 dB · RS-44")!=status().npos&&
          status().find("Match satellite, shared C/N₀ and Margin at both stations")!=status().npos,
          "shared waveform changed physical power or omitted coordination settings");
    check(panel.select(F::satellite_indoor_loss,"15"),"receiver loss setting rejected");
    panel.poll(utc,true,false,false);
    check(panel.cn0()&&physical_cn0&&*panel.cn0()<*physical_cn0-10&&panel.effective_watts()==power&&
          tx_line()==expected_tx&&get(F::satellite_shared_cn0).selected=="35"&&get(F::satellite_margin).selected=="3"&&
          status().find("Peer indoor loss 15 dB")!=status().npos,
          "building loss failed to reach the peer or changed the transmitting station");
    check(panel.select(F::satellite_indoor_loss,"0"),"could not restore unobstructed receiver");
    panel.poll(utc,true,false,false);
    check(panel.cn0()==physical_cn0,"indoor loss remained after clearing it");
    check(panel.select(F::satellite_relay_gaps,"5"),"relay gap choice rejected");
    panel.poll(utc,true,false,false);
    check(status().find("Relay gap setting · 5")!=status().npos&&
          panel.tracking_interruption().gap_seconds==5&&panel.cn0()==physical_cn0,
          "relay gap choice changed physical signal strength or did not reach tracking");
    check(panel.select(F::satellite_relay_gaps,"off")&&panel.tracking_interruption().gap_seconds==0&&
          panel.select(F::satellite_relay_gaps,"auto")&&panel.tracking_interruption().gap_seconds==10,
          "relay gap choice did not restore the satellite default");
    check(panel.select(F::satellite_shared_cn0,"auto"),"could not return to automatic link selection");
    get(F::satellite_rx_trim).text="nan";
    check(!panel.activate(C::satellite_set_site),"invalid receive correction applied");
    get(F::satellite_rx_trim).text="Auto";
    check(panel.activate(C::satellite_set_site),"Auto receive correction failed to restore");
    panel.poll(utc,true,false,false);
    const auto original_rx=panel.radio_dial();
    const ScalePoint rx{435636100.,145968900.,ScaleMark::tuning,true,ScalePath::downlink};
    const ScalePoint tx{435635900.,145969100.,ScaleMark::tuning,true,ScalePath::uplink};
    check(panel.tune_scale(rx),"live downlink offset failed");
    panel.poll(utc,true,false,false);
    check(tx_line()==expected_tx&&std::abs(panel.radio_dial()-original_rx-100.)<=1.,
          "downlink offset changed the physical TX dial");
    const auto adjusted_rx=panel.radio_dial();
    check(panel.select(F::satellite_operation,"preview"),"cannot preview the split");
    check(panel.tune_scale(tx),"live uplink offset failed");
    panel.poll(utc,true,false,false);
    check(panel.scale_uplink_hz()==tx.uplink_hz&&panel.scale_hz()==rx.downlink_hz&&
          panel.select(F::satellite_operation,"track"),"Map only lost the split or could not enter Track");
    panel.poll(utc,true,false,false);
    check(tx_line()!=expected_tx&&panel.radio_dial()==adjusted_rx,
          "uplink offset did not change only the physical TX dial");
    check(panel.queue_live(utc,1,0,true,102.4)&&panel.pending()->start_utc>=utc+102.4,
          "next live opening failed to leave five 20.48 s quiet slots");
    check(panel.pending()->link.inputs.carrier_hz==tx.uplink_hz&&panel.scale_hz()==rx.downlink_hz&&
          panel.scale_uplink_hz()==tx.uplink_hz&&!panel.tune_scale(rx)&&!panel.tune_scale(tx)&&
          !panel.tune_scale({.path=ScalePath::reset}),"queued transfer lost or unlocked the split frequencies");
    check(!panel.select(F::satellite_trim_target,"mode-1")&&
          !get(F::satellite_rx_trim).enabled&&!get(F::satellite_tx_trim).enabled&&
          !panel.select(F::satellite_peer_gain,"same")&&!panel.select(F::satellite_shared_cn0,"35")&&
          !panel.select(F::satellite_indoor_loss,"10")&&!panel.select(F::satellite_relay_gaps,"5")&&
          !panel.activate(C::satellite_set_site)&&
          !panel.activate(C::satellite_reset_calibration),
          "queued message allowed destination gain or receive calibration changes");
    panel.finish_transfer();
    check(panel.select(F::satellite_orbit,"geo")&&!get(F::satellite_rx_trim).visible&&
          !get(F::satellite_peer_gain).visible&&get(F::satellite_rx_lo).visible&&get(F::satellite_tx_lo).visible,
          "GEO controls overlap LEO receiver settings");
    check(!get(F::satellite_shared_cn0).visible&&!indoor.visible&&!gaps.visible&&
          !panel.select(F::satellite_relay_gaps,"5")&&!panel.select(F::satellite_indoor_loss,"10")&&
          get(F::satellite_qo_reference).visible&&
          get(F::satellite_qo_tx_gain).visible&&get(F::satellite_qo_rx_gain).visible&&
          !panel.select(F::satellite_shared_cn0,"35"),"LEO shared profile obscured GEO station controls");
    panel.stop();
}
auto map_pixels(const SatellitePanel& panel) {
    BitmapImage image(440,220,PixelFormat::rgb24);
    panel.map().paint(full_bitmap_request(440,220,false,true),
        [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
    return image.pixels();
}
void map_coverage_history() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="simulation";
    const auto elements=builtin_elements().at(44909);
    const Orbit orbit(elements.line1,elements.line2);
    const double utc=orbit.epoch_utc();
    const auto overhead=orbit.at(utc,{});
    check(overhead.has_value(),"missing map coverage test geometry");
    panel.poll(utc,true,false,false);
    get(F::satellite_latitude).text=std::to_string(overhead->latitude_deg);
    get(F::satellite_longitude).text=std::to_string(overhead->longitude_deg);
    check(panel.activate(C::satellite_set_site),"map station was not applied");
    panel.select(F::satellite_health,"reference");
    panel.select(F::satellite_margin,"8");
    panel.select(F::satellite_speed,"10");
    panel.select(F::satellite_target,"mode-0");
    panel.poll(utc,true,false,false);
    const auto first=map_pixels(panel);
    check(panel.select(F::satellite_projection,"globe"),"cannot switch to globe");
    const auto globe=map_pixels(panel);
    // An ordinary refresh must match an immediate projection switch, even
    // when the first view already had a shorter map track in its snapshot.
    panel.select(F::satellite_map_filter,"all");
    panel.select(F::satellite_map_filter,"linear");
    panel.poll(utc,true,false,false);
    check(map_pixels(panel)==globe,"globe track changed on refresh at the same UTC");
    check(panel.select(F::satellite_projection,"flat")&&map_pixels(panel)==first,
          "switching back extended the flat map track");
    // Changing only drive below the minimum IC-7100 step must remove
    // coverage. Retain the earlier settings when reviewing the same pass.
    check(panel.select(F::satellite_power,"0.000001"),"missing low drive");
    panel.poll(utc+1,true,false,false);
    const auto low=map_pixels(panel);
    auto& bar=get(F::satellite_history);
    check(bar.enabled&&panel.seek(0,false)&&map_pixels(panel)==first,
          "map rewind used the newer uplink power");
    check(panel.select(F::satellite_projection,"globe")&&bar.scroll.position==0&&map_pixels(panel)==globe,
          "globe switch did not use the reviewed orbit and displayed UTC");
    check(panel.select(F::satellite_projection,"flat")&&map_pixels(panel)==first,
          "history retained the extended globe track on the flat map");
    check(panel.activate(C::satellite_follow)&&map_pixels(panel)==low,"map lost the latest budget");
    check(panel.select(F::satellite_power,"40"),"missing normal drive");
    panel.poll(utc+1,true,false,false);
    check(map_pixels(panel)!=low,"map ignored the uplink power limit at unchanged geometry");
}
void global_map_coverage() {
    const auto elements=builtin_elements().at(44909);
    const Orbit orbit(elements.line1,elements.line2);
    const double utc=orbit.epoch_utc();
    const auto sub=orbit.at(utc,{});
    check(sub.has_value(),"missing global coverage geometry");
    const Site near{sub->latitude_deg,sub->longitude_deg,0};
    const Site far{-near.latitude_deg,std::remainder(near.longitude_deg+180.,360.),0};
    const auto near_pass=orbit.at(utc,near),far_pass=orbit.at(utc,far);
    check(near_pass&&near_pass->elevation_deg>5&&far_pass&&far_pass->elevation_deg<0,
          "global coverage fixture does not span the horizon");
    constexpr unsigned width=800,height=400;
    const auto pixels=[](const SatellitePanel& panel,bool expanded) {
        BitmapImage image(width,height,PixelFormat::rgb24);
        panel.map(expanded).paint(full_bitmap_request(width,height,false,true),
            [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        return image.pixels();
    };
    const auto coverage_mask=[&](Site site,bool expanded) {
        std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
        auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
        SatellitePanel panel(fields);
        get(F::matrix_source).selected="simulation";
        panel.poll(utc,true,false,false);
        get(F::satellite_latitude).text=std::to_string(site.latitude_deg);
        get(F::satellite_longitude).text=std::to_string(site.longitude_deg);
        check(panel.activate(C::satellite_set_site),"global coverage station rejected");
        panel.select(F::satellite_health,"reference");
        panel.select(F::satellite_margin,"8");
        panel.select(F::satellite_gain,"0");
        panel.select(F::satellite_target,"mode-0");
        check(panel.select(F::satellite_power,"0.000001"),"global coverage low power");
        panel.poll(utc,true,false,false);
        const auto low=pixels(panel,expanded);
        check(panel.select(F::satellite_power,"40"),"global coverage normal power");
        panel.poll(utc,true,false,false);
        const auto high=pixels(panel,expanded);
        std::vector<unsigned char> mask(width*height);
        const auto viewport=legacy_ui::map_viewport(width,height,expanded);
        // Exclude station symbols and labels, which deliberately move with
        // the station. Isolate pixels affected by the power-dependent rings.
        const auto near_symbol=[&](Site s,unsigned x,unsigned y) {
            const double px=viewport.x+(s.longitude_deg+180)*(viewport.width-1)/360.;
            const double py=viewport.y+(90-s.latitude_deg)*(viewport.height-1)/180.;
            double dx=std::abs(double(x)-px);
            dx=std::min(dx,std::abs(double(viewport.width-1)-dx));
            return dx<90&&std::abs(double(y)-py)<30;
        };
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x) {
            if(near_symbol(near,x,y)||near_symbol(far,x,y))continue;
            const auto p=(y*width+x)*3;
            mask[y*width+x]=low[p]!=high[p]||low[p+1]!=high[p+1]||low[p+2]!=high[p+2];
        }
        return mask;
    };
    for(bool expanded:{false,true}) {
        const auto near_mask=coverage_mask(near,expanded),far_mask=coverage_mask(far,expanded);
        const auto changed=std::count(near_mask.begin(),near_mask.end(),1);
        check(changed>100,"global coverage rings absent");
        check(near_mask==far_mask,"coverage changed with the user's visibility");
    }
}
void transient_map_coverage() {
    // Compare the power-dependent outline against the same orbit with its
    // reference health. The stressed RS-44 fade and TO-108 low output used
    // to erase otherwise useful potential coverage.
    for(const auto [id,utc]:std::array<std::pair<int,double>,2>{{
            {44909,1797850155.},{44881,1797850062.}}}) {
        const auto elements=builtin_elements().at(id);
        const Orbit orbit(elements.line1,elements.line2);
        const auto pos=orbit.at(utc,{});
        check(pos.has_value(),"missing transient coverage geometry");
        const auto modes=catalog();
        const auto it=std::find_if(modes.begin(),modes.end(),[&](const auto& m){return m.norad==id;});
        check(it!=modes.end(),"missing transient coverage mode");
        SatelliteSettings settings;
        settings.automatic_power=true;
        // Directional station pair with a high reserve so the modeled
        // fade still separates the 40 W and 4 W cases.
        settings.gain_db=6;
        settings.margin_db=25;
        const double radius=satellite_coverage_rad(*it,pos->altitude_km,settings);
        check(radius>0,"missing reference FSK range");
        settings.health=spacecraft_state(orbit,*it,utc,SpacecraftScenario::stressed);
        const double faded=satellite_coverage_rad(*it,pos->altitude_km,settings);
        check(settings.health.relay&&faded>0&&faded<radius,
              "full-range fixture must exercise reduced coverage on a powered relay");
        settings.watts=4;
        check(satellite_coverage_rad(*it,pos->altitude_km,settings)==0,
              "station limit did not expose the faded outage");
        settings.health={};
        check(satellite_coverage_rad(*it,pos->altitude_km,settings)>0,
              "station limit alone removed the reference footprint");
        const auto range="R "+std::to_string(std::lround(6371*radius))+" km";
        for(bool expanded:{false,true}) {
            constexpr unsigned width=545,height=249;
            std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
            auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
            SatellitePanel panel(fields);
            get(F::matrix_source).selected="simulation";
            check(panel.select(F::satellite_gain,"6")&&panel.select(F::satellite_margin,"25"),
                  "missing directional map reference");
            panel.poll(utc,true,false,false);
            panel.select(F::satellite_speed,"1");
            auto image=[&] {
                BitmapImage out(width,height,PixelFormat::rgb24);
                panel.map(expanded).paint(full_bitmap_request(width,height,false,true),
                    [&](unsigned x,unsigned y,PixelBlock block){out.blit(x,y,block);});
                return out.pixels();
            };
            auto detail=[&]() -> const std::string& {
                return mode_row(get(F::satellite_list).records,it-modes.begin()).cells[2].text;
            };
            const auto viewport=legacy_ui::map_viewport(width,height,expanded);
            auto outline_count=[&](const auto& low,const auto& high) {
                constexpr double rad=std::numbers::pi/180.;
                const double lat=pos->latitude_deg*rad,lon=pos->longitude_deg*rad;
                const double cl=std::cos(lat),sl=std::sin(lat),co=std::cos(lon),so=std::sin(lon);
                unsigned visible=0;
                for(unsigned n=0;n<32;++n) {
                    const double bearing=n*2*std::numbers::pi/32;
                    const double north=std::cos(bearing)*std::sin(radius);
                    const double east=std::sin(bearing)*std::sin(radius);
                    const double x=cl*co*std::cos(radius)-sl*co*north-so*east;
                    const double y=cl*so*std::cos(radius)-sl*so*north+co*east;
                    const double z=sl*std::cos(radius)+cl*north;
                    const double plat=std::atan2(z,std::hypot(x,y))/rad;
                    const double plon=std::atan2(y,x)/rad;
                    const int px=std::lround(viewport.x+(plon+180)*(viewport.width-1)/360.);
                    const int py=std::lround(viewport.y+(90-plat)*(viewport.height-1)/180.);
                    bool found=false;
                    for(int dy=-2;dy<=2&&!found;++dy)for(int dx=-2;dx<=2&&!found;++dx) {
                        const int xx=px+dx,yy=py+dy;
                        if(xx<0||yy<0||xx>=int(width)||yy>=int(height))continue;
                        const auto index=(yy*width+xx)*3;
                        for(int c=0;c<3;++c)if(std::abs(int(low[index+c])-int(high[index+c]))>24)found=true;
                    }
                    visible+=found;
                }
                return visible;
            };
            for(const auto* scenario:{"reference","stressed"}) {
                check(panel.select(F::satellite_health,scenario),"missing coverage scenario");
                check(panel.select(F::satellite_power,"0.000001"),"missing low drive");
                panel.poll(utc,true,false,false);
                const auto low=image();
                check(detail().starts_with("No FSK fit"),"low drive reported coverage "+detail());
                check(panel.select(F::satellite_power,"40"),"missing normal drive");
                panel.poll(utc,true,false,false);
                const auto high=image();
                check(detail().starts_with(range),"wrong nominal range "+detail()+" vs "+range);
                check(outline_count(low,high)>=16,std::string("missing potential outline for ")+
                      std::string(it->name)+" in "+scenario+(expanded?" expanded":" inline"));
            }
        }
    }
}
void row_calendar() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="live";
    const auto elements=builtin_elements().at(43803);
    const Orbit orbit(elements.line1,elements.line2);
    const auto passes=predict_passes(orbit,{30.503322,-97.801092,280},orbit.epoch_utc(),5*86400.);
    const auto pass=std::ranges::find_if(passes,[&](const auto& p) {
        return p.start_utc>orbit.epoch_utc()+120.&&p.peak_elevation_deg>=35.;
    });
    check(pass!=passes.end(),"No high JO-97 pass in the list fixture");
    const double now=pass->start_utc-120.;
    panel.select(F::satellite_place,"Cedar Park TX");
    panel.select(F::satellite_operation,"track");
    panel.select(F::satellite_target,"mode-1");
    panel.select(F::satellite_gain,"13");
    panel.select(F::satellite_margin,"0");
    panel.select(F::satellite_courtesy,"100");
    const auto line=[&]{return mode_row(get(F::satellite_list).records,1).cells[3].text;};
    panel.poll(now,true,false,false); // Quote and queue only, without controlling a radio.
    const auto automatic=line();
    check(panel.queue_live(now,1)&&panel.pending()->index==1&&panel.pending()->latest_end_utc<pass->end_utc+5.,
          "No matching JO-97 reservation for "+automatic);
    const double data=panel.pending()->end_utc-panel.pending()->start_utc;
    char expected[40];
    std::snprintf(expected,sizeof expected,"10b %.1f%s",data>=60.?data/60.:data,data>=60.?"min":"s");
    check(automatic.ends_with(expected)&&data>60.,"List omitted the Auto calendar "+automatic+" vs "+expected);
    panel.poll(panel.pending()->start_utc-10.,true,false,false);
    check(panel.automatic_pass_profile()&&!panel.automatic_pass_rx()&&
          panel.tracking_interruption()==panel.pending()->link.inputs.interruption,
          "Scheduled preflight lost the public pass profile");
    panel.finish_transfer();
    check(panel.select(F::satellite_pass_use,"900"),"Missing long pass floor");
    panel.poll(now,true,false,false);
    check(line().ends_with("10b no fit"),"An impossible 900 s calendar got a short link quote "+line());
    check(panel.select(F::satellite_pass_use,"shortest"),"Missing unrestricted link choice");
    panel.poll(now,true,false,false);
    check(line().ends_with("s")&&line()!=automatic,"The calendar quote survived switching to Shortest "+line());
    check(panel.select(F::satellite_pass_use,"auto"),"Cannot restore public pass bank");
    panel.poll(now,true,false,false);
    check(line()==automatic,"Auto did not restore the scheduled one-word estimate "+line());
}
void row_diagnostics() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="simulation";
    // Compare the earliest local waveform independently of Auto pass use.
    check(panel.select(F::satellite_pass_use,"shortest")&&panel.select(F::satellite_margin,"13"),
          "Cannot compare unrestricted link budgets at the 13 dB reference");
    constexpr double t=1797777780.;
    panel.poll(t,true,false,false);
    const auto& rows=get(F::satellite_list).records;
    for(const auto& row:rows) {
        if(!row.enabled)continue;
        const auto& text=row.cells[3].text;
        check(text.find("Orb ")!=std::string::npos&&text.find("Hz")!=std::string::npos,
              "missing raw Doppler comparison "+text);
    }
    const auto line=[&](std::size_t i){return mode_row(rows,i).cells[3].text;};
    check(line(0).ends_with("10b 7.0min")&&line(1).ends_with("10b 4.3min"),
          "default vertical station forecasts lost their installation losses "+line(0)+" / "+line(1));
    const auto automatic_rs44=line(0),automatic_jo97=line(1);
    // The near-zenith dip is below reserve, but the complete word still
    // has enough energy. Both vertical losses must remain in this quote.
    check(panel.select(F::satellite_target,"mode-0")&&panel.queue_transfer(1)&&
          panel.pending()&&panel.pending()->index==0,"missing vertical RS-44 reservation");
    const auto& vertical=*panel.pending();
    check(vertical.coverage_fraction==.5&&std::abs(vertical.end_utc-vertical.start_utc-419.84)<1.e-5&&
          vertical.link.relay.uplink_station_loss_db>14.&&vertical.link.relay.downlink_station_loss_db>=3.&&
          vertical.weakest_sample_margin_db&&*vertical.weakest_sample_margin_db<13.&&
          vertical.min_margin_db>=13.&&vertical.link.inputs.reserve_db==13.,
          "RS-44 lost the distinction between a vertical fade and complete DATA energy");
    panel.finish_transfer();
    check(panel.select(F::satellite_target,"auto"),"could not restore automatic target selection");
    check(panel.select(F::satellite_gain,"0"),"missing numeric zero gain");
    panel.poll(t,true,false,false);
    check(line(0)==automatic_rs44&&line(1)==automatic_jo97,
          "numeric 0 dBi changed the automatic vertical forecasts");
    // Raise the reserve by the two directional gains to retain the
    // marginal relay-gap and drive comparisons on these same passes.
    check(panel.select(F::satellite_gain,"6")&&panel.select(F::satellite_margin,"25"),
          "missing directional relay-gap fixture");
    panel.poll(t,true,false,false);
    check(line(0).ends_with("10b 20.5s")&&line(1).ends_with("10b 2.0s"),
          "RS-44 fade allowance missing or leaked to JO-97 "+line(0)+" / "+line(1));
    check(panel.select(F::satellite_relay_gaps,"off"),"cannot compare uninterrupted service");
    panel.poll(t,true,false,false);
    check(line(0).ends_with("10b 2.0s")&&line(1).ends_with("10b 2.0s"),
          "Auto failed to use the full radio range "+line(0)+" / "+line(1));
    // 4 W PEP at half drive preserves the 2 W VHF mean reference and
    // gives 1.925 W mean on the IC-7100's 3.85 W UHF step.
    check(panel.select(F::satellite_power,"4")&&panel.select(F::satellite_courtesy,"50"),
          "missing low mean drive fixture");
    panel.poll(t,true,false,false);
    check(line(0).ends_with("10b 1.9min")&&line(1).ends_with("10b 53.2s"),
          "low station cap lost the slower complete trains "+line(0)+" / "+line(1));
    panel.select(F::satellite_health,"reference");panel.poll(t,true,false,false);
    check(line(0).ends_with("10b 1.9min")&&line(1).ends_with("10b 38.9s"),
          "wrong automatic duration or sensitivity shortfall "+line(0)+" / "+line(1));
    // The quarter-dB grid includes the blind layout search.
    check(line(7).ends_with("10b -17.25 dB"),"wrong TO-108 continuous shortfall "+line(7));
    // More mean power lets the same local pass serve a wider reference
    // area. The weaker signal there needs a longer public waveform.
    const auto check_jo97=[&](double fraction,double duration) {
        check(panel.queue_transfer(1)&&panel.pending()&&panel.pending()->index==1,
              "missing JO-97 broadcast reservation "+line(1));
        const auto& transfer=*panel.pending();
        check(transfer.coverage_fraction==fraction&&
              std::abs(transfer.end_utc-transfer.start_utc-duration)<1.e-5&&
              transfer.min_margin_db>=transfer.link.inputs.reserve_db,
              "JO-97 quote disagrees with reserved area, duration or margin "+line(1));
        panel.finish_transfer();
    };
    check(panel.select(F::satellite_target,"mode-1"),"could not select JO-97");
    check_jo97(.25,38.912);
    check(panel.select(F::satellite_courtesy,"100"),"could not restore full drive");
    panel.poll(t,true,false,false);
    check(line(1).ends_with("10b 53.2s"),"a usable JO-97 train was discarded at 4 W "+line(1));
    check_jo97(.5,53.248);
    check(panel.select(F::satellite_target,"auto"),"could not restore automatic relay selection");
    panel.select(F::satellite_power,"40");
    panel.select(F::satellite_rig,"manual");panel.poll(t,true,false,false);
    check(line(1).ends_with("10b 1.5s"),"stale automatic budget "+line(1));
    panel.select(F::satellite_margin,"22");panel.poll(t,true,false,false);
    check(!line(0).ends_with("dB")&&!line(0).ends_with("fit"),
          "manual drive retained the former individual carrier clamp "+line(0));
    panel.select(F::satellite_power,"0.05");panel.poll(t,true,false,false);
    check(line(0).find("10b -")!=std::string::npos&&line(0).ends_with("dB"),
          "missing low-drive reserve shortfall "+line(0));
    panel.select(F::satellite_margin,"0");panel.poll(t,true,false,false);
    check(!line(0).ends_with("dB")&&!line(0).ends_with("fit"),"row did not update after reserve changed");
    panel.select(F::satellite_power,"40");
    check(panel.select(F::satellite_courtesy,"avoid"),"could not restore the default courtesy policy");
    // This simulated station has enough link margin for FO-29. Leave
    // receive-only plans enabled to check they cannot take a message.
    for(std::size_t i=0;i<catalog().size();++i)
        if(!catalog()[i].receive_only()&&!catalog()[i].matrix_fm()&&i!=6&&i!=2)
            panel.select(F::satellite_list,"mode-"+std::to_string(i));
    check(!panel.queue_transfer(1),"simulation used an unselected or receive-only mode");
    panel.select(F::satellite_list,"mode-6");
    check(panel.queue_transfer(1)&&panel.pending()->index==6&&panel.pending()->quiet==5&&
          panel.pending()->link.courtesy==matrix::AveragePower::voice,
          "Auto simulation did not schedule selected FO-29 with courtesy");
    check(panel.scale_index()==6&&!panel.tune_scale({435795000.,0,ScaleMark::beacon})&&
          !panel.tune_scale({.path=ScalePath::reset})&&
          panel.pending()->index==6,"a tuning gesture changed the scheduled relay");
    panel.finish_transfer();
    panel.select(F::satellite_place,"London");panel.poll(t,true,false,false);
    const auto london=panel.scan_station();
    check(london&&london->site.latitude_deg>51&&london->site.latitude_deg<52&&london->radius_miles==5,
          "Matrix local place did not reach the FT scan snapshot");
    panel.edit_position(F::satellite_latitude,"-16");
    check(panel.scan_station()->site==london->site&&panel.scan_station()->chosen==london->chosen,
          "Unapplied Matrix coordinates changed the FT receiver");
    check(get(F::satellite_utc).text.find(" GMT")!=std::string::npos,"station time did not follow location");
    panel.select(F::satellite_rig,"auto");panel.select(F::satellite_power,"0.1");
    panel.select(F::satellite_target,"mode-0");panel.select(F::satellite_operation,"track");
    panel.poll(t,true,false,false);
    check(panel.channel()&&panel.effective_watts()==.1&&!panel.begin_transmit(.1)&&
          get(F::satellite_status).text.find("USB target 1% · 100 mW declared · 500 mW nominal")!=std::string::npos,
          "low declared power lost tracking, omitted the minimum or keyed without verification");
    panel.select(F::satellite_power,"0.000001");panel.poll(t,true,false,false);
    check(panel.effective_watts()==1.e-6&&
          get(F::satellite_status).text.find("USB target 1% · 1 µW declared")!=std::string::npos,
          "microwatt declaration displayed as zero or replaced by the nominal 1% power");
    panel.select(F::satellite_place,"Cedar Park TX");
    panel.select(F::satellite_power,"40");
    panel.select(F::satellite_target,"mode-8");
    panel.poll(t+1,true,false,false);
    check(!panel.channel()&&!panel.effective_watts()&&!panel.begin_transmit(.5)&&!panel.queue_transfer(1)&&
          get(F::satellite_status).text.find("LASARsat CW · RX only")!=std::string::npos&&
          mode_row(rows,8).cells[3].text.ends_with("RX only")&&!mode_row(rows,8).cells[2].text.starts_with("R "),
          "direct beacon offered a relay path");
    for(unsigned i:{9u,10u,11u}) {
        check(panel.select(F::satellite_list,"mode-"+std::to_string(i))&&
              panel.select(F::satellite_target,"mode-"+std::to_string(i)),"FM target did not opt in");
        panel.poll(t+i,true,false,false);
        const auto& status=get(F::satellite_status).text;
        check(mode_row(get(F::satellite_list).records,i).cells[1].text.find(catalog()[i].name)!=std::string::npos&&
              mode_row(get(F::satellite_list).records,i).cells[3].text.find("FM · 10b ")!=std::string::npos&&
              status.find("Single user · verify current mode")!=std::string::npos&&
              status.find("FM category · one channel")!=std::string::npos,
              "FM target lost its status or channel notes "+status);
        if(i<11) {
            check(status.find("FM-D + 67.0 Hz CTCSS up · upper sideband down")!=std::string::npos,
                  "FM-D audio channel instructions missing "+status);
            check(status.find("900 Hz reference · manual USB dial 750 Hz below carrier · 1650 Hz audio · 2.2 kHz SSB")!=std::string::npos,
                  "FM-D did not explain the translated return placement "+status);
        } else {
            check(status.find("Experimental USB-D TX · transparent Mode 1 only")!=std::string::npos,
                  "SO-131 Mode 1 instructions missing "+status);
        }
        panel.select(F::satellite_list,"mode-"+std::to_string(i));
        check(get(F::satellite_target).selected=="auto"&&
              std::ranges::none_of(get(F::satellite_target).options,[&](const auto& o){return o.id=="mode-"+std::to_string(i);}),
              "disabling an FM relay left it selectable or scheduled");
    }
}
void accelerated_map() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="simulation";
    constexpr double t=1800000000.;
    SatelliteTimeline timeline;
    using namespace std::chrono_literals;
    const auto start=std::chrono::steady_clock::time_point{};
    timeline.update(t,t,start);
    timeline.seek(3600,true,start);
    for(double elapsed:{.125,.5,.875,1.,199.25,3600.375,3601.}) {
        timeline.update(t+elapsed,t,start+4s);
        check(!timeline.playing()&&timeline.scroll().position==3600&&timeline.utc()==t+3600,
              "fractional simulation steps moved the dragged cursor");
    }
    timeline.seek(3600,false,start+4s);
    timeline.update(t+4601,t,start+5050ms);
    check(timeline.playing()&&timeline.utc()==t+3601&&timeline.scroll().position==3601,
          "Released history cursor ran at simulation speed or included drag time");
    check(!timeline.advance(start+5999ms)&&timeline.advance(start+6s)&&timeline.utc()==t+3602,
          "A stalled decoder stalled the preview or dropped fractional wall time");
    timeline.seek(timeline.scroll().maximum,false,start+6s);
    timeline.update(t+4604,t,start+9s);
    check(timeline.utc()==t+4604+86400,"Released future preview did not advance in real time");
    timeline.follow();
    check(!timeline.advance(start+15s)&&timeline.utc()==t+4604,"Follow kept playing a preview");
    timeline.seek(4604,false,start+15s);
    timeline.update(t+5604,t,start+16s);
    check(!timeline.playing()&&timeline.utc()==t+5604,"Release at the pivot did not follow simulation");
    timeline.seek(6300,false,start+16s);
    timeline.update(t+6604,t,start+17s);
    check(timeline.playing()&&timeline.utc()==t+6301,"Simulation caught and accelerated a preview");
    timeline.update(t+8*86400,t+86400,start+702s);
    check(timeline.utc()==t+6986&&timeline.scroll().position==0&&timeline.scroll().maximum==8*86400,
          "Evicting old spots pulled the map along at simulation speed");
    timeline.update(t+8*86400+1000,t+86400+1000,start+703s);
    check(timeline.utc()==t+6987,"Expired history stopped playing at 1x");
    SatelliteTimeline virtual_time;
    virtual_time.update(t,t,start,true);
    virtual_time.seek(3600,false,start);
    virtual_time.update(t+6,t+6,start+1s,true);
    check(virtual_time.utc()==t+3606&&virtual_time.scroll().position==3600,
          "Virtual preview did not retain its offset at the achieved clock rate");
    check(!virtual_time.advance(start+5s)&&virtual_time.utc()==t+3606,
          "A paused virtual station was advanced by wall time");
    virtual_time.seek(7200,true,start+5s);
    virtual_time.update(t+60,t+60,start+6s,true);
    check(virtual_time.utc()==t+7206,"Virtual acceleration moved a dragged cursor");
    virtual_time.seek(7200,false,start+6s);
    virtual_time.update(t+120,t+120,start+7s,true);
    check(virtual_time.utc()==t+7266,"Released virtual preview lost station time");
    virtual_time.update(t-20,t-20,start+8s,true);
    check(!virtual_time.selection()&&virtual_time.utc()==t-20,
          "Virtual rewind retained a future preview");
    check(get(F::satellite_speed).selected=="1000","wrong startup speed");
    panel.poll(t,true,false,false);
    check(get(F::satellite_place).selected=="Cedar Park TX"&&get(F::satellite_latitude).text=="30.5129000"&&
          get(F::satellite_longitude).text=="-97.8187000","wrong default station");
    check(std::abs(std::stod(get(F::satellite_altitude).text)-terrain_height_m(30.5129,-97.8187))<.006,
          "startup omitted approximate ground height");
    const auto first=map_pixels(panel);
    auto& status=get(F::satellite_status).text;
    check(status.find("02:00:00 CST")!=std::string::npos,"wrong initial simulated clock "+status);
    auto& bar=get(F::satellite_history);
    const auto initial_status=status;
    check(bar.enabled&&bar.scroll.maximum==86400&&bar.scroll.position==0&&
          panel.seek(86400,false)&&panel.map_caption().find("2027-01-16 02:00:00 CST")!=std::string::npos&&
          map_pixels(panel)!=first&&status==initial_status&&!panel.simulated_survey(),
          "day-ahead preview required elapsed simulation or changed the receiver");
    check(panel.seek(500,false),"cannot preview the next pass");
    const auto ahead=map_pixels(panel);
    check(panel.activate(C::satellite_follow)&&map_pixels(panel)==first,"preview moved the simulation clock");
    panel.poll(t+.5,true,false,false);
    check(map_pixels(panel)==ahead,"preview disagrees with the subsequent orbit at the same UTC");
    check(status.find("02:08:20 CST")!=std::string::npos,"map clock missed 1000× step "+status);
    const auto& clocks=get(F::satellite_utc).text;
    check(clocks.find("2027-01-15 02:00:00 CST")!=std::string::npos&&
          clocks.find("2027-01-15 02:08:20 CST")!=std::string::npos&&
          bar.enabled&&bar.scroll.maximum==86400+500&&bar.scroll.position==500,"wrong clocks or playback bounds");
    check(first!=map_pixels(panel)&&panel.seek(0,true)&&first==map_pixels(panel),"map did not rewind");
    check(get(F::satellite_map_filter).selected=="linear"&&panel.select(F::satellite_map_filter,"all")&&
          map_pixels(panel)!=first&&bar.scroll.position==0,"beacon did not appear on held map");
    check(panel.select(F::satellite_map_filter,"linear")&&map_pixels(panel)==first&&bar.scroll.position==0,
          "switching back failed to remove the complete beacon overlay");
    panel.click(170,80,440,220,panel.revision(),true);
    check(get(F::satellite_latitude).text=="30.5129000","historical map edited the station");
    panel.poll(t+.75,true,false,false);
    check(panel.map_caption().find("02:00:00 CST")!=std::string::npos&&
          clocks.find("02:12:30 CST")!=std::string::npos&&map_pixels(panel)==first&&bar.scroll.maximum==86400+500,
          "held map advanced, stopped processing or changed drag range");
    check(panel.seek(250,false)&&panel.map_caption().find("02:04:10 CST")!=std::string::npos&&
          bar.scroll.maximum==86400+750&&bar.scroll.position==250,"intermediate map selection");
    check(panel.activate(C::satellite_follow)&&panel.map_caption().starts_with("Following latest")&&
          bar.scroll.position==750&&first!=map_pixels(panel),"could not resume follow");
    panel.select(F::satellite_speed,"1");
    panel.poll(t+.75,true,false,false);
    panel.poll(t+1.75,true,false,false);
    check(status.find("02:12:31 CST")!=std::string::npos,"speed change lost clock "+status);
    panel.source_changed();
    get(F::matrix_source).selected="live";
    panel.poll(t+2,true,false,false);
    check(status.find("02:00:02 CST")!=std::string::npos&&!get(F::satellite_speed).enabled&&
          bar.enabled&&bar.scroll.maximum==86400&&!bar.scroll.position&&clocks.find("Sim")==std::string::npos,
          "simulated clock carried over to live");
    const auto live=map_pixels(panel);
    const auto live_status=status;
    check(panel.seek(43200,true)&&panel.map_caption().find("14:00:02 CST")!=std::string::npos&&
          map_pixels(panel)!=live&&status==live_status,"live preview advanced radio time");
    panel.poll(t+4,true,false,false);
    check(panel.seek(43200,false)&&panel.map_caption().find("14:00:02 CST")!=std::string::npos&&
          bar.scroll.position==43198,"moving live range changed the instant on release");
    check(panel.seek(0,false)&&!panel.map_caption().starts_with("Preview"),"live edge failed to follow");
    panel.source_changed();
    get(F::matrix_source).selected="simulation";
    panel.select(F::satellite_speed,"1000");
    panel.poll(t+79190,true,false,false);
    panel.poll(t+79190.5,true,false,false);
    check(clocks.find("2027-01-15 23:59:50 CST")!=std::string::npos&&
          clocks.find("2027-01-16 00:08:10 CST")!=std::string::npos,"local date rollover");
    check(panel.seek(0,true),"cannot hold oldest map");
    for(int second=1;second<=605;++second)panel.poll(t+79190.5+second,true,false,false);
    check(bar.enabled&&bar.scroll.maximum==8*86400&&bar.scroll.position==0&&
          panel.map_caption().find("2027-01-16 00:11:30 CST")!=std::string::npos,
          "expired drag range blocked review or exceeded the seven-day window");
    check(panel.seek(0,false),"Could not play oldest retained map");
    panel.poll(t+79190.5+606,true,false,false);
    check(panel.map_caption().ends_with("Geometry only")&&bar.scroll.position==0,
          "Expired preview inherited later observations or jumped to the oldest history");
    check(panel.activate(C::satellite_follow)&&panel.map_caption().starts_with("Following latest"),
          "cannot resume after seven-day window rollover");
}
void simulated_reception() {
    using namespace std::chrono_literals;
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="simulation";
    constexpr double t=1800000000.;
    const auto el=builtin_elements().at(43700);
    const auto satellite=Orbit(el.line1,el.line2).at(t,{});
    panel.poll(t,true,false,false);
    get(F::satellite_latitude).text=std::to_string(satellite->latitude_deg);
    get(F::satellite_longitude).text=std::to_string(satellite->longitude_deg);
    get(F::satellite_rx_lo).text="10345000000"; // A receive-only station needs no upconverter.
    panel.activate(C::satellite_set_site);
    panel.select(F::satellite_orbit,"geo");
    panel.select(F::satellite_target,"mode-2");
    panel.select(F::satellite_qo_rx_gain,"36");
    panel.select(F::satellite_operation,"listen");
    panel.poll(t,true,true,false); // Simulation takes precedence over a stale live request.
    const auto no_reports=map_pixels(panel);
    check(panel.seek(3600,false)&&panel.map_caption().ends_with(" · 0 grids")&&panel.spectrum().empty(),
          "preview fabricated future receiver activity");
    const auto held_preview=map_pixels(panel);
    const auto& rows=get(F::satellite_list).records;
    const auto deadline=std::chrono::steady_clock::now()+8s;
    double wall=t;
    while(std::chrono::steady_clock::now()<deadline&&mode_row(rows,2).cells[0].tone!=ui::TextTone::positive) {
        std::this_thread::sleep_for(5ms);
        panel.poll(wall+=.1,true,true,false);
    }
    check(mode_row(rows,2).cells[0].tone==ui::TextTone::positive&&
          mode_row(rows,2).cells[2].text.find("Sim FT4")!=std::string::npos&&
          !panel.spectrum().empty()&&!panel.channel(),"no green FT4 evidence from simulated audio");
    check(panel.map_caption().starts_with("Preview")&&!panel.map_caption().ends_with(" · 0 grids")&&
          map_pixels(panel)!=held_preview,"missing held preview update: "+panel.map_caption());
    const auto cursor=get(F::satellite_history).scroll.position;
    check(cursor>=3600&&cursor<=3608,"Preview ran ahead of elapsed wall time");
    const auto& report=get(F::satellite_status).text;
    check(report.find("By relay · decoded / in band")!=std::string::npos&&
          report.find(std::string(catalog()[2].name)+" · FT4 ")!=std::string::npos&&
          report.find("In band below −20 dB (2500 Hz)")!=std::string::npos&&
          report.find("Modeled max FT4 · ")!=std::string::npos&&
          report.find("Audio S/N ≈ ")!=std::string::npos&&
          report.find("distinct grids / 24 h · one dot per grid")!=std::string::npos&&
          report.find("Recent ")!=std::string::npos&&
          report.find("No direct CW reference")!=std::string::npos,
          "missing relay opportunities and weak-burst count");
    check(panel.seek(0,false)&&map_pixels(panel)==no_reports,"later grids leaked into an earlier map");
    const int end=get(F::satellite_history).scroll.maximum;
    check(panel.seek(end-86400+60,false)&&panel.map_caption().find(" · 0 grids")==std::string::npos&&
          panel.seek(end,false)&&panel.map_caption().ends_with(" · 0 grids")&&
          panel.activate(C::satellite_follow),"future map lost a real simulated report or kept it past expiry");
    const auto before=get(F::satellite_history).scroll.maximum;
    panel.set_ft_intensive(true);
    panel.poll(wall+=.1,true,true,false);
    check(panel.simulated_survey()&&get(F::satellite_ft_intensive).checked&&
          report.find("FT4/FT8 Intensive · CPU")!=std::string::npos&&
          get(F::satellite_history).scroll.maximum>=before&&
          mode_row(rows,2).cells[0].tone==ui::TextTone::positive&&!panel.spectrum().empty(),
          "enabling intensive FT search restarted the survey or lost its evidence");
    panel.set_ft_intensive(false);
    panel.poll(wall+=.1,true,true,false);
    check(panel.simulated_survey()&&!get(F::satellite_ft_intensive).checked&&
          report.find("FT4/FT8 Intensive")==std::string::npos&&report.find("Audio S/N ≈ ")!=std::string::npos,
          "disabling intensive FT search lost existing FT reports");
    check(panel.seek(end-86400+60,false)&&panel.has_map_spots(),"missing spot before clear");
    const auto map_revision=panel.revision();
    panel.clear_map_spots();
    check(!panel.has_map_spots()&&panel.revision()>map_revision&&
          panel.map_caption().ends_with(" · 0 grids")&&
          panel.seek(end-86400+60,false)&&panel.map_caption().ends_with(" · 0 grids")&&
          panel.seek(end,false)&&panel.map_caption().ends_with(" · 0 grids")&&
          panel.activate(C::satellite_follow),"cleared spots reappeared in map history");
    check(panel.simulated_survey()&&!panel.spectrum().empty(),"clearing spots stopped the receiver");
    panel.select(F::satellite_operation,"preview");
    panel.select(F::satellite_speed,"1000");
    panel.poll(wall,true,false,false);
    panel.poll(wall+1,true,false,false);
    check(mode_row(rows,2).cells[0].text=="+"&&panel.spectrum().empty(),"recent evidence vanished");
    for(int s=2;s<=88;++s)panel.poll(wall+s,true,false,false);
    check(mode_row(rows,2).cells[0].text=="X"&&report.find("Recent ")==std::string::npos,"simulation evidence did not expire");
    panel.select(F::satellite_operation,"listen");
    wall+=89;
    const auto next_spot=std::chrono::steady_clock::now()+8s;
    while(!panel.has_map_spots()&&std::chrono::steady_clock::now()<next_spot) {
        std::this_thread::sleep_for(5ms);
        panel.poll(wall+=.1,true,true,false);
    }
    check(panel.has_map_spots(),"new simulated reception did not restore spots after clear");
}
void relay_hypotheses() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="simulation";
    constexpr double utc=1797778980.;
    panel.poll(utc,true,false,false);
    panel.select(F::satellite_place,"Cedar Park TX");
    panel.select(F::satellite_health,"reference");
    panel.select(F::satellite_courtesy,"100");
    panel.select(F::satellite_rig,"auto");
    panel.select(F::satellite_target,"mode-0");
    panel.select(F::satellite_operation,"track");
    panel.activate(C::satellite_show_model);
    panel.poll(utc,true,false,false);
    check(panel.cn0()&&panel.effective_watts(),"missing baseline local relay comparison");
    const double baseline=*panel.cn0(),watts=*panel.effective_watts();
    const auto& report=get(F::satellite_relay_status).text;
    check(report.find("Gain is provisional")!=std::string::npos&&
          report.find("Reference gain to EIRP")!=std::string::npos&&
          report.find("Chosen gain to EIRP")!=std::string::npos&&
          report.find("Combined C/N₀ reference")!=std::string::npos&&
          report.find("Ideal single-user ceiling")!=std::string::npos&&
          report.find("no background or companion")!=std::string::npos&&
          report.find("nominal amplified passband noise")!=std::string::npos&&
          report.find("At fixed drive · C/N₀ (dB-Hz)")!=std::string::npos&&
          report.find("Idle −20 ")!=std::string::npos&&
          report.find("Idle −12 ")!=std::string::npos&&
          report.find("Idle 0 ")!=std::string::npos,
          "relay model omitted provenance or actual Matrix comparison");
    for(const auto id:{"idle20","idle12","idle0"}) {
        check(panel.select(F::satellite_relay_gain,id),"idle noise hypothesis unavailable");
        panel.poll(utc,true,false,false);
        check(panel.cn0()&&panel.effective_watts()==watts&&
              report.find("Chosen gain to EIRP")!=std::string::npos,
              "idle noise hypothesis changed drive or omitted chosen gain");
        if(std::string_view(id)=="idle12")
            check(*panel.cn0()>baseline+6,"idle noise hypothesis did not reach the Matrix budget");
    }
    panel.select(F::satellite_relay_gain,"0");panel.poll(utc,true,false,false);
    check(panel.cn0()&&std::abs(*panel.cn0()-baseline)<1e-8&&panel.effective_watts()==watts,
          "numeric reference failed to restore the original budget");
    panel.select(F::satellite_relay_gain,"10");panel.poll(utc,true,false,false);
    check(panel.cn0()&&*panel.cn0()>baseline+6&&panel.effective_watts()==watts&&
          get(F::satellite_power).selected=="auto","relay gain hypothesis changed drive or missed Matrix");
    panel.select(F::satellite_relay_gain,"0");
    panel.select(F::satellite_relay_noise,"10");panel.poll(utc,true,false,false);
    check(panel.cn0()&&*panel.cn0()<baseline&&panel.effective_watts()==watts&&
          report.find("Spacecraft RX noise")!=std::string::npos,"spacecraft noise did not reach Matrix");
    panel.select(F::satellite_relay_noise,"0");
    panel.select(F::satellite_relay_output,"10");
    panel.select(F::satellite_relay_load,"100");panel.poll(utc,true,false,false);
    check(panel.cn0()&&*panel.cn0()<baseline-5&&panel.effective_watts()==watts&&
          report.find("Shared gain reduction")!=std::string::npos&&
          get(F::satellite_status).text.find("Output available 10% · other demand 100%")!=std::string::npos,
          "independent shared capacity and other demand did not reach Matrix");
    panel.select(F::satellite_target,"mode-8");panel.poll(utc,true,false,false);
    check(report.find("Receive-only target")!=std::string::npos,"receive-only relay comparison invented");
    panel.select(F::satellite_target,"mode-3");panel.poll(utc,true,false,false);
    check(report.find("AO-7 historical transfer point")!=std::string::npos&&
          report.find("reduced sensitivity")!=std::string::npos,"AO-7 evidence omitted");
    panel.select(F::satellite_relay_gain,"-14");panel.select(F::satellite_relay_noise,"14");
    panel.poll(utc,true,false,false);
    check(get(F::satellite_relay_gain).selected=="-14"&&get(F::satellite_relay_noise).selected=="14",
          "AO-7 sensitivity alternatives unavailable");
    panel.select(F::satellite_relay_gain,"idle12");
    panel.select(F::satellite_relay_noise,"0");
    panel.select(F::satellite_relay_output,"100");
    panel.select(F::satellite_relay_load,"auto");
    panel.source_changed();get(F::matrix_source).selected="live";
    panel.select(F::satellite_target,"mode-0");panel.select(F::satellite_operation,"track");
    panel.poll(utc,true,false,false);
    for(const auto f:{F::satellite_relay_gain,F::satellite_relay_noise,F::satellite_relay_output,F::satellite_relay_load,
                      F::satellite_ft_uplink,F::satellite_orbit_scenario})
        check(!get(f).enabled&&!panel.select(f,"0"),"live receiver accepted a relay hypothesis");
    check(panel.cn0()&&report.find("controls inactive in live audio")!=std::string::npos&&
          report.find("At fixed drive")==std::string::npos,
          "live comparison omitted its inactive simulation state");
    const double live_cn0=*panel.cn0();
    get(F::satellite_relay_gain).selected="0";get(F::satellite_relay_noise).selected="0";
    get(F::satellite_relay_output).selected="100";get(F::satellite_relay_load).selected="auto";
    panel.select(F::satellite_margin,"12");panel.select(F::satellite_margin,"13");
    panel.poll(utc,true,false,false);
    check(panel.cn0()&&std::abs(*panel.cn0()-live_cn0)<1e-8&&panel.effective_watts()==watts,
          "simulation relay hypothesis changed the live Matrix budget");
    panel.stop();
}
void listening_forecast() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="simulation";
    panel.select(F::satellite_rig,"manual");
    panel.select(F::satellite_power,"40"); // Exercise the fixed 40 W forecast.
    check(panel.select(F::satellite_gain,"6"),"missing directional forecast gain");
    panel.select(F::satellite_margin,"22");
    panel.select(F::satellite_relay_gaps,"off"); // Historical continuous waveform comparison.
    panel.select(F::satellite_health,"reference");
    constexpr double t=1797778980;
    panel.poll(t,true,false,false);
    panel.select(F::satellite_place,"Cedar Park TX");
    panel.select(F::satellite_speed,"1");
    panel.select(F::satellite_target,"mode-0");
    panel.select(F::satellite_operation,"listen");
    panel.poll(t,true,false,false);
    auto& status=get(F::satellite_status).text;
    const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    for(int i=1;i<=100&&status.find("Matrix forecast")==std::string::npos&&
        std::chrono::steady_clock::now()<limit;++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        panel.poll(t+i*.1,true,false,false);
    }
    const auto carrier_at=status.find("\nCarrier ");
    double carrier_mw=0;
    // The DSP worker can advance a fraction of a second before this
    // snapshot. With a linear transfer, output follows that range change.
    check(carrier_at!=std::string::npos&&
          std::sscanf(status.c_str()+carrier_at,"\nCarrier %lf mW EIRP",&carrier_mw)==1&&
          carrier_mw>2500&&carrier_mw<2800,"wrong local linear output "+status);
    // Three copies of 32 tones at 62.5 Bd give 1.536 s on air.
    check(!panel.channel()&&status.find("Matrix forecast · coded MFSK · 62.5 Bd")!=std::string::npos&&
          status.find("32 tones · 62.5 Hz spacing · 1937.5 Hz span")!=std::string::npos&&
          status.find("Carrier search ±291.2 Hz · 10b 1.5 s")!=std::string::npos&&
          status.find("15.625 Hz alternative · 10b 131.1 s")!=std::string::npos&&
          status.find("Est. Tsys · local 890 K · satellite 834 K")!=std::string::npos&&
          status.find("Est. uplink 40 W")!=std::string::npos&&status.find("Sat RX ")!=std::string::npos&&
          status.find("Available 5 W EIRP")!=std::string::npos&&status.find("Downlink loss ")!=std::string::npos&&
          status.find("FT tracking · Listen RX only")!=std::string::npos&&
          status.find("0 usable passes (need 5)")!=std::string::npos,"missing waveform or fit explanation "+status);
    panel.source_changed();
    get(F::matrix_source).selected="live";
    panel.select(F::satellite_rig,"auto");
    panel.select(F::satellite_operation,"listen");
    check(panel.select(F::satellite_radius,"0"),"missing precise coordinates option");
    // No port is configured. Exercise the dial plan without opening hardware.
    panel.poll(1797821610,true,true,false);
    check(!panel.channel()&&status.find("beacon search")!=std::string::npos&&
          status.find("0 usable passes (need 4)")!=std::string::npos&&
          status.find("site Doppler RX ±0 Hz")!=std::string::npos&&
          status.find("Enter the IC-7100")!=std::string::npos,"missing automatic reference visit "+status);
    panel.poll(1797821640,true,true,false);
    check(status.find("listening")!=std::string::npos,"did not return to FT after beacon");
    check(!get(F::satellite_ft4_callers).enabled&&!panel.select(F::satellite_ft4_callers,"strong"),
          "live radio accepted a synthetic caller change");
    check(!get(F::satellite_ptt).enabled&&!panel.select(F::satellite_ptt,"civ")&&
          !panel.transmit_power().ready,"passive survey armed PTT");
    panel.select(F::satellite_operation,"track");
    double sampled_dial=0;
    panel.set_receiver_shift([&](std::string_view,double hz) {
        sampled_dial=hz;
        return hz*.4e-6;
    });
    panel.poll(1797821641,true,true,false);
    check(sampled_dial>435e6&&sampled_dial<436e6&&status.find("12 kHz IF RX")!=status.npos&&
          panel.radio_dial()==std::round(sampled_dial*(1.-.4e-6))&&
          status.find("local LO correction")!=status.npos,
          "RS-44 controlled receiver omitted the per-dial correction "+status);
    check(panel.select(F::satellite_ptt,"manual")&&!panel.automatic_ptt()&&!panel.automatic_ptt(true),"manual PTT not selected");
    panel.select(F::satellite_operation,"listen");
    panel.poll(1797821642,true,true,false);
    panel.select(F::satellite_operation,"track");
    panel.poll(1797821643,true,true,false);
    check(get(F::satellite_ptt).selected=="manual"&&!panel.automatic_ptt(),"manual PTT lost on Track transition");
    panel.stop();
    check(get(F::satellite_ptt).selected=="manual","manual PTT lost on handoff");
    panel.select(F::satellite_operation,"track");
    panel.poll(1797821644,true,true,false);
    check(panel.select(F::satellite_ptt,"civ"),"missing opt-in PTT for controlled TX");
    panel.stop();
    check(get(F::satellite_ptt).selected=="auto","noise PTT opt-in survived radio handoff");
    panel.select(F::satellite_target,"mode-1");
    panel.select(F::satellite_operation,"beacon");
    panel.poll(1797821645,true,true,false);
    check(!panel.channel()&&status.find("JO-97")!=status.npos&&status.find("145.840")!=status.npos&&
          status.find("No direct CW reference")!=status.npos&&status.find("beacon search")!=status.npos,
          "explicit JO-97 telemetry is not a receive-only diagnostic "+status);
    panel.select(F::satellite_operation,"listen");
    panel.poll(1797821646,true,true,false);
    const auto& banner=get(F::satellite_tx_plan).text;
    const auto survey_dial=panel.radio_dial();
    check(!panel.channel()&&panel.scale_hz()<145860000.&&
          banner.find("FT4/FT8 survey · Matrix preview")!=banner.npos&&
          status.starts_with("Listen only · FT4/FT8 survey")&&
          status.find("Track Matrix for FSK")!=status.npos,
          "JO-97 survey confused with its prospective Matrix pair "+status);
    check(panel.tune_scale({145871000.,435104000.,ScaleMark::matrix}),"JO-97 marker rejected");
    panel.poll(1797821647,true,true,false);
    check(sampled_dial>145e6&&sampled_dial<146e6&&status.find("12 kHz IF RX")!=status.npos&&
          panel.radio_dial()==std::round(sampled_dial*(1.-.4e-6)),
          "JO-97 inherited the previous band's receiver correction "+status);
    panel.set_receiver_shift({});
    check(panel.scale_hz()==145871000.&&panel.channel()==435104000.&&
          panel.radio_dial()>survey_dial+10000.&&get(F::satellite_operation).selected=="track"&&
          banner.find("Matrix preview")==banner.npos&&banner.find("UL 435.104000 / DL 145.871000")!=banner.npos&&
          status.find("Track Matrix for FSK")==status.npos,
          "JO-97 stayed on the survey dial or retained its preview after selecting Matrix "+status);
    panel.select(F::satellite_target,"auto");
    // Leave JO-97 as the only enabled linear target and use its own
    // orbital elements to find a time just before it rises.
    for(std::size_t i=0;i<catalog().size();++i) {
        const auto& mode=catalog()[i];
        if(i!=1&&!mode.geostationary()&&!mode.receive_only()&&
           !mode_row(get(F::satellite_list).records,i).cells[1].text.ends_with("OFF"))
            panel.select(F::satellite_list,"mode-"+std::to_string(i));
    }
    const auto jo=builtin_elements().at(43803);
    const Orbit orbit(jo.line1,jo.line2);
    const auto passes=predict_passes(orbit,{30.503322,-97.801092,280},orbit.epoch_utc());
    const auto next=std::ranges::find_if(passes,[&](const auto& pass) {
        return pass.start_utc>orbit.epoch_utc()+300;
    });
    check(next!=passes.end(),"missing future JO-97 pass");
    panel.poll(next->start_utc-240,true,true,false);
    check(!panel.channel()&&banner.starts_with("No TX scheduled")&&
          status.find("Next local 5° crossing · JO-97")!=status.npos,
          "between passes, Auto did not distinguish the next local pass from scheduled TX "+status);
    panel.poll(next->peak_utc,true,true,false);
    check(panel.channel()==435104000.,"missing JO-97 tracking for closure test");
    panel.commit_link(panel.channel());
    const double below=next->end_utc+240;
    check(orbit.at(below,{30.503322,-97.801092,280})->elevation_deg<0,"fixture pass still visible");
    panel.poll(below,true,true,false,300.,1.,nullptr,true);
    check(panel.channel()==435104000.&&status.find("waiting for DATA or five quiet slots")!=status.npos,
          "Auto abandoned a pending reception at the horizon "+status);
    panel.poll(below+1,true,true,false,300.,1.,nullptr,false);
    check(!panel.channel(),"Auto retained the old receiver after completion");
    panel.stop();
}
const ui::Control& action(C command,P page=P::matrix_satellite) {
    for(const auto& c:ui::console_screen())if(c.command==command&&c.page==page)return c;
    throw std::runtime_error("action not found");
}
void courtesy() {
    using Power=matrix::AveragePower;
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    const auto elements=builtin_elements().at(44909);
    const double t=Orbit(elements.line1,elements.line2).epoch_utc()+50;
    get(F::matrix_source).selected="live";
    panel.poll(t,true,false,false);
    panel.select(F::satellite_place,"Cedar Park TX");
    panel.select(F::satellite_rig,"manual");
    panel.select(F::satellite_power,"40");
    panel.select(F::satellite_target,"mode-0");
    panel.select(F::satellite_operation,"track");
    panel.select(F::satellite_list,"mode-3"); // AO-7 A disabled as a target
    check(mode_row(get(F::satellite_list).records,6).cells[1].text.ends_with("OFF"),
          "FO-29 must start unselected");
    auto& status=get(F::satellite_status).text;
    panel.poll(t,true,false,false);
    check(get(F::satellite_courtesy).selected=="avoid"&&panel.transmit_power().current()==Power::full,
          "default attenuated unrelated RF "+status);
    get(F::satellite_offset).text="26500";
    check(panel.activate(C::satellite_set_site),"numeric uplink offset unavailable");
    panel.poll(t,true,false,false);
    check(panel.channel()==145991500.&&status.find("possible FT4/FT8 overlap")!=status.npos,
          "manual channel at the FT4 search frequency did not warn");
    get(F::satellite_offset).text="0";
    check(panel.activate(C::satellite_set_site),"explicit center unavailable");
    panel.poll(t,true,false,false);
    check(panel.channel()==145965000.&&status.find("Matrix manual · Δ 0 Hz")!=status.npos&&
          status.find("UL 145.965000 / DL 435.640000")!=status.npos&&status.find("435.612 FT")==status.npos&&
          status.find("possible FT4/FT8 overlap")==status.npos,
          "numeric 0 did not restore the original rendezvous channel");
    get(F::satellite_offset).text="-15000";
    panel.activate(C::satellite_set_site);
    panel.poll(t,true,false,false);
    check(mode_row(get(F::satellite_list).records,7).cells[2].text.starts_with("Off band"),
          "TO-108 advertised coverage outside its passband");
    check(!panel.begin_transmit(40),"default admitted an overlapping disabled AO-7 uplink");
    // A different opening after AO-7 sets is allowed. A request for the
    // current pass must never reserve the occupied interval.
    if(panel.queue_live(t,1,{},true)) {
        const auto* slot=panel.pending();
        std::map<int,Orbit> orbits;
        for(const auto& [id,e]:builtin_elements())orbits.try_emplace(id,e.line1,e.line2);
        check(slot&&slot->index==0&&slot->start_utc>t&&
              !fragile_overlap(0,-15000,orbits,{30.503322,-97.801092,280},5,
                               slot->start_utc,slot->latest_end_utc),
              "deferred RS-44 reservation still overlapped the AO-7 uplink");
        panel.finish_transfer();
    }
    check(panel.select(F::satellite_courtesy,"auto"),"historical Auto is unavailable");
    panel.poll(t,true,false,false);
    check(status.find("Auto · 20% · AO-7 A")!=std::string::npos&&panel.begin_transmit(40),
          "disabled overlapping uplink missed or blocked "+status);
    const auto stream=panel.transmit_power();
    check(stream.current()==Power::voice,"missing live courtesy");
    check(!stream.ready&&!stream.heartbeat&&!stream.finish,"manual dials acquired CI-V keying");
    panel.stop(); // A still-playing satellite stream can outlive the visible tab.
    panel.update_transmit_power(t+4950);
    check(stream.current()==Power::full,"courtesy did not clear after setting");
    panel.update_transmit_power(1797730500.); // both AO-7 and FO-29 visible
    check(stream.current()==Power::voice,"multiple sensitive satellites compounded reduction");
    panel.end_transmit();
    check(!panel.transmit_power().enabled()&&stream.current()==Power::voice,"control leaked or reset prematurely");
    panel.select(F::satellite_operation,"preview");
    panel.poll(t,true,false,false);
    check(!panel.channel()&&status.find("manual TX frequency unknown")!=std::string::npos&&
          panel.begin_transmit(40)&&panel.transmit_power().current()==Power::voice,
          "untracked manual TX ignored a sensitive satellite in view "+status);
    panel.update_transmit_power(t+4950);
    check(panel.transmit_power().current()==Power::full,"manual TX reduced with no sensitive satellite in view");
    panel.end_transmit();
    for(const auto& [value,level]:{std::pair{"10",Power::tenth},{"50",Power::half},{"100",Power::full}}) {
        check(panel.select(F::satellite_courtesy,value)&&panel.transmit_power().current()==level,
              "manual courtesy not respected");
    }
    // RS-44 and FO-29 are both visible over Cedar Park. A 145.969 MHz
    // uplink reaches FO-29's input and clears AO-7 A's upper band edge.
    const double pass=1797902710.;
    panel.select(F::satellite_courtesy,"avoid");
    panel.select(F::satellite_operation,"track");
    get(F::satellite_offset).text="Auto";
    panel.activate(C::satellite_set_site);
    panel.poll(pass,true,false,false);
    check(panel.channel()==145969000.&&panel.begin_transmit(40)&&
          panel.transmit_power().current()==Power::full,
          "Avoid Fragile attenuated an incidental FO-29 overlap "+status);
    panel.end_transmit();
    panel.select(F::satellite_courtesy,"auto");
    panel.poll(pass,true,false,false);
    check(panel.channel()==145969000.&&status.find("Auto · 20% · FO-29")!=std::string::npos&&
          panel.begin_transmit(40)&&panel.transmit_power().current()==Power::voice,
          "disabled FO-29 lost overlap courtesy "+status);
    panel.end_transmit();

    // The same list switch as every other relay must admit FO-29 to
    // Auto, retain courtesy and remove it again on demand.
    for(std::size_t i=0;i<catalog().size();++i)
        if(i!=3&&i!=6&&i!=2)panel.select(F::satellite_list,"mode-"+std::to_string(i));
    panel.select(F::satellite_target,"auto");
    panel.poll(pass,true,false,false);
    check(!panel.channel(),"Auto targeted an unselected relay "+status);
    check(panel.select(F::satellite_list,"mode-6"),"could not enable FO-29");
    panel.poll(pass,true,false,false);
    check(panel.channel()==145928000.&&status.find("No digital operation")!=status.npos&&
          get(F::satellite_tx_plan).text.find("SSB/CW only")!=status.npos&&
          status.find("Auto · 20%")!=std::string::npos,"Auto did not track FO-29 with courtesy "+status);
    panel.select(F::satellite_operation,"listen");
    panel.poll(pass,true,false,false);
    check(status.find("FO-29 V/u")!=std::string::npos,"FO-29 missing from passive survey "+status);
    panel.select(F::satellite_operation,"track");
    panel.select(F::satellite_list,"mode-6");
    panel.poll(pass,true,false,false);
    check(!panel.channel(),"disabled FO-29 retained automatic channel "+status);
    panel.select(F::satellite_target,"mode-6");
    panel.poll(pass,true,false,false);
    check(panel.channel().has_value()&&status.find("FO-29 V/u")!=std::string::npos,
          "explicit operator selection unavailable "+status);
    panel.select(F::satellite_courtesy,"avoid");
    panel.poll(pass,true,false,false);
    check(panel.transmit_power().current()==Power::voice&&!panel.begin_transmit(40),
          "FO-29 courtesy displaced AO-7 protection");
    // At the next clear FO-29 opening the directed signal still uses
    // the voice envelope, independently of AO-7's visibility.
    constexpr double clear=1797945130.;
    const Site site{30.503322,-97.801092,280};
    check(Orbit(builtin_elements().at(24278)).at(clear,site)->elevation_deg>15&&
          Orbit(builtin_elements().at(7530)).at(clear,site)->elevation_deg< -15,
          "missing AO-7-clear FO-29 fixture");
    panel.poll(clear,true,false,false);
    check(panel.begin_transmit(40)&&panel.transmit_power().current()==Power::voice,
          "Avoid Fragile did not reduce a deliberate FO-29 uplink");
    panel.end_transmit();
    panel.select(F::satellite_courtesy,"auto");
    panel.poll(pass,true,false,false);
    check(panel.begin_transmit(40)&&panel.transmit_power().current()==Power::voice,
          "manual radio did not reduce drive on FO-29");
    panel.update_transmit_power(pass+3600);
    check(panel.transmit_power().current()==Power::full,
          "uncompensated manual radio kept courtesy after the sensitive relay set");
    panel.end_transmit();
    panel.select(F::satellite_target,"auto");
    panel.poll(pass,true,false,false);
    check(panel.channel()&&status.find("FO-29 V/u")!=std::string::npos,
          "FO-29 selection lost after returning to Auto "+status);
}
void geo_availability() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="simulation";
    constexpr double t=1797778800.;
    panel.select(F::satellite_operation,"track");
    panel.select(F::satellite_place,"London");
    panel.select(F::satellite_peer,"Amsterdam");
    panel.select(F::satellite_health,"reference");
    panel.poll(t,true,false,false);
    const auto& rows=get(F::satellite_list).records;
    const auto& target=get(F::satellite_target);
    const auto& orbit=get(F::satellite_orbit);
    check(orbit.selected=="leo"&&orbit.options.size()==2&&
          get(F::satellite_bands).selected=="amateur"&&get(F::satellite_bands).options.size()==3&&
          std::ranges::find(rows,"mode-2",&ui::Record::id)==rows.end()&&
          std::ranges::find(target.options,"mode-2",&ui::Option::id)==target.options.end()&&
          !panel.select(F::satellite_target,"mode-2")&&!panel.select(F::satellite_list,"mode-2"),
          "default LEO scope includes GEO");
    panel.select(F::satellite_target,"mode-0");
    check(panel.select(F::satellite_orbit,"geo"),"GEO scope not selectable");
    panel.select(F::satellite_qo_tx_gain,"28");
    panel.select(F::satellite_qo_rx_gain,"35");
    panel.poll(t,true,false,false);
    const auto ring=[&]{return mode_row(rows,2).cells[2].text.starts_with("R ");};
    check(mode_row(rows,2).cells[1].text.ends_with("OFF")&&!ring()&&
          mode_row(rows,2).cells[3].text.ends_with("10b off")&&
          mode_row(rows,2).cells[2].text.find("Select for attended use")!=std::string::npos&&
          std::ranges::find(rows,"mode-0",&ui::Record::id)==rows.end()&&
          !panel.channel()&&!panel.queue_transfer(1),"GEO was automatically selected");
    const auto initial=map_pixels(panel);
    // The western limb of the QO-100 footprint is far from both European
    // station marks and the orbital trace. Compare it with the same bare map.
    const auto elements=builtin_elements().at(43700);
    const auto p=Orbit(elements.line1,elements.line2).at(t,{});
    check(bool(p),"Missing GEO position");
    const auto check_footprint=[&] {
        BitmapImage blank(440,220,PixelFormat::rgb24);
        satellite_map({},std::nullopt,5,{},false,{},{},t).paint(full_bitmap_request(440,220,false,true),
            [&](unsigned x,unsigned y,PixelBlock b){blank.blit(x,y,b);});
        const auto rect=legacy_ui::map_viewport(440,220);
        const auto west=p->longitude_deg-visibility_radius(p->altitude_km,5)*180./std::numbers::pi;
        const int x=std::lround(rect.x+(west+180)*(rect.width-1)/360.);
        const int y=std::lround(rect.y+(90-p->latitude_deg)*(rect.height-1)/180.);
        int changed=0;
        for(int j=y-4;j<=y+4;++j)for(int i=x-4;i<=x+4;++i) {
            const auto off=(j*440+i)*3;
            if(initial[off]!=blank.pixels()[off]||initial[off+1]!=blank.pixels()[off+1])++changed;
        }
        check(changed>=6,"QO-100 visibility ring missing before any converter is configured");
    };
    check_footprint();
    panel.select(F::satellite_target,"mode-2");
    panel.poll(t+.2,true,false,false);
    check(!ring()&&!panel.channel()&&!panel.queue_transfer(1),
          "pinning QO-100 bypassed an unavailable radio path");
    panel.select(F::satellite_bands,"microwave");
    panel.poll(t+.25,true,false,false);
    check(!panel.channel()&&!panel.queue_transfer(1)&&!ring()&&
          mode_row(rows,2).cells[2].text.starts_with("Needs converter")&&mode_row(rows,2).cells[3].text.ends_with("no IF"),
          "microwave selection bypassed CI-V encoding");
    get(F::satellite_rx_lo).text="10345000000";
    panel.activate(C::satellite_set_site);
    panel.poll(t+.3,true,false,false);
    check(!panel.queue_transfer(1)&&!panel.pending(),
          "a representable uplink incorrectly equipped the IC-7100 for QO-100");
    panel.select(F::satellite_list,"mode-2");
    get(F::satellite_tx_lo).text="2256000000";
    panel.activate(C::satellite_set_site);
    panel.poll(t+.4,true,false,false);
    check(mode_row(rows,2).cells[1].text.ends_with("OFF")&&!ring(),"converter edits enabled a disabled relay");
    panel.select(F::satellite_target,"mode-2");
    panel.poll(t+.5,true,false,false);
    check(!panel.queue_transfer(1)&&!panel.pending(),
          "converter settings incorrectly enabled QO-100 on the IC-7100");
    panel.select(F::satellite_rig,"manual");
    panel.poll(t+.5,true,false,false);
    check(ring()&&panel.channel()==2400100000.&&panel.effective_watts()==.1&&panel.queue_transfer(1),
          "manually equipped station lost the 100 mW GEO default");
    panel.finish_transfer();
    panel.select(F::satellite_bands,"extended");
    panel.poll(t+.6,true,false,false);
    check(!ring()&&!panel.channel()&&!panel.queue_transfer(1),
          "HF/VHF/UHF allowed microwave operation through a converter");
    panel.select(F::satellite_bands,"microwave");
    panel.poll(t+.6,true,false,false);
    check(ring(),"microwave re-selection did not restore the footprint");
    const auto converted=map_pixels(panel);
    const auto& bar=get(F::satellite_history);
    check(panel.seek(0,false)&&map_pixels(panel)==initial&&
          panel.activate(C::satellite_follow)&&map_pixels(panel)==converted,
          "history projected the current converter setup onto the original map");
    panel.select(F::satellite_rig,"auto");
    get(F::satellite_tx_lo).text="0";
    get(F::satellite_rx_lo).text="0";
    panel.activate(C::satellite_set_site);
    panel.poll(t+.6,true,false,false);
    check(!ring()&&!panel.channel(),"cached microwave footprint or channel survived converter removal");
    panel.select(F::satellite_rig,"manual");
    panel.select(F::satellite_power,"1");
    panel.poll(t+.6,true,false,false);
    check(ring()&&panel.channel()==2400100000.,"Manual dials ignored explicitly selected external hardware");
    panel.select(F::satellite_place,"Cedar Park TX");
    panel.poll(t+.65,true,false,false);
    check(ring()&&!panel.channel()&&!panel.queue_transfer(1)&&
          mode_row(rows,2).cells[3].text.find("Below 5°")!=std::string::npos,
          "out-of-coverage station lost the global GEO ring or obtained a local path");
    check(panel.select(F::satellite_orbit,"leo")&&target.selected=="mode-0",
          "LEO selection was not restored after GEO");
    check(panel.select(F::satellite_orbit,"geo"),"cannot return to GEO");
    panel.poll(t+.7,true,false,false);
    check(target.selected=="auto"&&!panel.channel()&&mode_row(rows,2).cells[1].text.ends_with("OFF"),
          "GEO was automatically reselected after returning");
}
void geo_equipment() {
    // Exercise the conditional schedule only. No audio, USB or PTT is opened.
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="live";
    constexpr double t=1797850000.;
    panel.poll(t,true,false,false);
    panel.select(F::satellite_place,"London");
    panel.select(F::satellite_orbit,"geo");
    panel.select(F::satellite_target,"mode-2");
    panel.select(F::satellite_operation,"track");
    get(F::satellite_rx_lo).text="10345000000";
    get(F::satellite_tx_lo).text="2256000000";
    panel.select(F::satellite_bands,"microwave");
    check(panel.activate(C::satellite_set_site),"QO-100 station");
    check(get(F::satellite_qo_tx_gain).selected=="same"&&get(F::satellite_qo_rx_gain).selected=="same",
          "Converter gains should default to the station antenna");
    check(get(F::satellite_power).selected=="0.1"&&!panel.select(F::satellite_power,"auto400"),
          "GEO offered an automatic uplink multiplier");
    panel.select(F::satellite_qo_reference,"stable");
    panel.poll(t,true,false,false);
    check(!panel.queue_live(t,1,{},true)&&!panel.pending()&&!panel.transmit_configured(.1),
          "a verified converter reference admitted QO-100 on the IC-7100");
    panel.select(F::satellite_rig,"manual");
    panel.select(F::satellite_qo_reference,"model");
    panel.select(F::satellite_power,"4");
    panel.select(F::satellite_gain,"30");
    panel.poll(t,true,false,false);
    const auto& status=get(F::satellite_status).text;
    check(status.find("TX net 30 dB · RX 30 dBi")!=std::string::npos,
          "QO-100 did not follow the common station gain on both legs "+status);
    panel.select(F::satellite_qo_rx_gain,"35");
    panel.select(F::satellite_qo_tx_gain,"12");
    panel.select(F::satellite_gain,"16");
    panel.poll(t,true,false,false);
    const auto& rows=get(F::satellite_list).records;
    check(mode_row(rows,2).cells[2].text.starts_with("R ")&&mode_row(rows,2).cells[2].text.find("model")!=std::string::npos&&
          !panel.queue_live(t,1,{},true),"preview qualified live transmission");
    panel.select(F::satellite_qo_reference,"stable");
    panel.poll(t,true,false,false);
    const auto measured=panel.tracking_converter();
    check(measured&&measured->tx_gain_db==12&&measured->rx_gain_db==35,
          "QO-100 added antenna gain to a calibrated total "+status);
    check(status.find("full duplex")!=std::string::npos&&status.find("below beacon")!=std::string::npos&&
          status.find("verify emissions within 2700 Hz")!=std::string::npos&&
          status.find("No unattended TX")!=std::string::npos,"missing QO-100 operating guidance");
    check(panel.channel()==2400100000.&&panel.effective_watts()==4.&&
          status.find("USB target")==std::string::npos&&
          panel.queue_live(t,1,{},true)&&panel.pending()->link.inputs.receive_tuned_rf_error_hz==100.,
          "QO-100 calibrated IF forecast "+status);
    check(!panel.select(F::satellite_orbit,"leo")&&!panel.select(F::satellite_bands,"amateur")&&
          !panel.select(F::satellite_qo_tx_gain,"20")&&!panel.select(F::satellite_qo_reference,"tracked"),
          "calibration changed under pending forecast");
    panel.finish_transfer();
    check(!panel.queue_live(t,1,{},false)&&
          get(F::satellite_feedback).text.find("Use Transmit now for attended GEO operation")!=std::string::npos,
          "QO-100 was admitted to future scheduling");
    check(!panel.queue_live(t,1,{},true,10.)&&!panel.pending(),"GEO booked a delayed opening during TX quiet");
    check(panel.queue_live(t,1,{},true),"attended QO-100 transmission refused");
    panel.finish_transfer();
    // A calibrated external station may declare its actual output.
    // The same values cannot equip an IC-7100 for a microwave uplink.
    panel.select(F::satellite_power,"0.002");
    panel.select(F::satellite_qo_tx_gain,"40");
    panel.select(F::satellite_margin,"0");
    panel.poll(t+.5,true,false,false);
    check(panel.effective_watts()==.002&&panel.queue_live(t+.5,1,{},true)&&
          panel.pending()->link.effective_watts==.002,"manual station power declaration changed "+status);
    panel.finish_transfer();
    panel.select(F::satellite_rig,"auto");
    get(F::satellite_tx_lo).text="2230000000";
    get(F::satellite_rx_lo).text="9750000000";
    panel.activate(C::satellite_set_site);
    panel.poll(t+1,true,false,false);
    check(!panel.queue_live(t+1,1,{},true)&&!panel.pending()&&!panel.transmit_configured(.002),
          "extended dials bypassed the IC-7100 QO-100 exclusion");
}
void console_power_handoff() {
    double wall=1797778800.;
    matrix_ui::Controller session([]{return false;},[]{return std::optional{Crypto::amateur()};},
                                  true,{},[&]{return wall;});
    session.selected(true);
    const auto& text=session.field(F::matrix_radio_fsk).text;
    const auto& unit=session.field(F::matrix_radio_fsk_unit).selected;
    const auto& command=session.field(F::matrix_link_command).text;
    const auto trip=[&](std::string value) {
        session.edit(F::matrix_radio_fsk,value);
        // No poll or wait between typing and taking over the link.
        session.satellite_page(true);
        session.select(F::satellite_target,"mode-0");
        session.select(F::satellite_rig,"manual");
        session.select(F::satellite_power,"40");
        session.select(F::satellite_operation,"track");
        check(unit=="w"&&text=="40","Satellite did not take over the test link");
        session.satellite_page(false);
        check(unit=="mw"&&text==value,"Satellite replaced a Console power draft");
    };
    trip("17.00");
    check(command.find("--tx-power 17mW")!=std::string::npos,"restored the previous accepted power");
    trip("");
    check(command.find("--tx-power 17mW")!=std::string::npos&&
          session.field(F::matrix_link_status).text.starts_with("Rejected"),
          "incomplete Console power authorized a satellite setting");
    trip("1.7");
    check(command.find("--tx-power 1.7mW")!=std::string::npos,"new fixed power did not replace prior draft");
    session.close();
}
void geo_contact(bool minimum_power) {
    using namespace std::chrono_literals;
    double wall=1797778800.;
    unsigned devices=0;
    matrix_ui::Controller session([&]{++devices;return false;},[]{return std::optional{Crypto::amateur()};},
                                  true,{},[&]{return wall;});
    session.selected(true);
    session.edit(F::matrix_radio_fsk,"13");
    session.satellite_page(true);
    session.select(F::satellite_operation,"preview");
    session.select(F::satellite_bands,"microwave");
    session.select(F::satellite_orbit,"geo");
    session.select(F::satellite_rig,"manual");
    session.select(F::satellite_target,"mode-2");
    session.select(F::satellite_place,"London");
    session.select(F::satellite_peer,"Amsterdam");
    session.edit(F::satellite_rx_lo,"10345000000");
    session.edit(F::satellite_tx_lo,"2256000000");
    if(minimum_power) {
        // This converted station has enough modeled gain for 2 mW.
        session.select(F::satellite_qo_tx_gain,"40");
        session.select(F::satellite_qo_rx_gain,"40");
        session.select(F::satellite_power,"0.002");
    } else {
        session.select(F::satellite_qo_tx_gain,"28");
        session.select(F::satellite_qo_rx_gain,"35");
    }
    session.activate(C::satellite_set_site);
    session.select(F::satellite_operation,"track");
    const auto& error=session.field(F::matrix_link_tuned_rf_error).text;
    const auto& slew=session.field(F::matrix_link_carrier_slew).text;
    const auto& status=session.field(F::satellite_status).text;
    check(std::stod(session.field(F::matrix_link_carrier).text)==2400100000.&&
          error=="100"&&slew=="0.5"&&status.find("USB target 0%")==std::string::npos,
          "QO-100 carrier or combined motion declaration "+status);
    check(session.field(F::matrix_radio_fsk_unit).selected=="w"&&
          std::stod(session.field(F::matrix_radio_fsk).text)==(minimum_power?.002:.1),
          "manual GEO power changed on the way to Matrix "+status);
    session.select(F::satellite_qo_reference,"tracked");
    check(error=="250"&&slew=="1.5","stale QO-100 controller profile");
    session.select(F::satellite_qo_reference,"model");
    session.edit(F::matrix_message_text,"Hi");
    session.activate(C::matrix_run_operation);
    check(session.active()&&status.find("QO-100")!=std::string::npos&&
          status.find("Waiting for shared pass")==std::string::npos&&
          status.find("Waiting for broadcast pass")==std::string::npos&&
          status.find("Vertical ·")==std::string::npos&&status.find("Station loss")==std::string::npos&&
          status.find("50% area reference")==std::string::npos,
          "QO-100 attended transmission did not start immediately "+status);
    const auto deadline=std::chrono::steady_clock::now()+20s;
    while(session.active()&&std::chrono::steady_clock::now()<deadline) {
        wall+=.25;session.poll(true);std::this_thread::sleep_for(10ms);
    }
    wall+=.2;session.poll(true);
    // "Hi" uses a 16-bit literal and a 6-bit token, spanning three 10-bit DATA words.
    check(!session.active()&&!devices&&session.field(F::matrix_console_status).text.find(
          "Sim 3/3 words · closed")!=std::string::npos,"QO-100 DATA or closure failed "+status);
    session.satellite_page(false);
    check(error=="Auto"&&slew=="preset","QO-100 calibration leaked into the Console");
    check(session.field(F::matrix_radio_fsk).text=="13"&&
          session.field(F::matrix_radio_fsk_unit).selected=="mw"&&
          session.field(F::matrix_link_command).text.find("--tx-power 13mW")!=std::string::npos,
          "satellite transfer changed the fixed Console power");
    session.close();
}
void ao7_paired_schedule() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
    SatellitePanel panel(fields);
    get(F::matrix_source).selected="live";
    panel.select(F::satellite_place,"Cedar Park TX");
    panel.select(F::satellite_orbit,"leo");
    check(panel.select(F::satellite_gain,"6"),"missing directional AO-7 gain");

    const auto elements=builtin_elements().at(7530);
    const Orbit orbit(elements.line1,elements.line2);
    const Site station{30.503322,-97.801092,280};
    const auto passes=predict_common_passes(orbit,station,station,orbit.epoch_utc(),5*86400.);
    const auto pass=std::ranges::find_if(passes,[](const Pass& p) {
        return p.peak_elevation_deg>=35&&p.end_utc-p.start_utc>=180.;
    });
    check(pass!=passes.end(),"AO-7 paired schedule has no long predicted pass");
    const double now=pass->start_utc+5.;
    panel.poll(now,true,false,false);
    const auto& target=get(F::satellite_target);
    check(std::ranges::any_of(target.options,[](const ui::Option& option) {
        return option.id=="ao7-pair"&&option.enabled;
    }),"AO-7 paired target option missing");
    check(panel.select(F::satellite_target,"ao7-pair")&&
          panel.select(F::satellite_operation,"track"),"AO-7 paired target was not selectable");
    check(get(F::satellite_courtesy).selected=="avoid"&&!panel.queue_live(now,1,{},true)&&
          !panel.pending()&&!panel.paired_next(),"Avoid Fragile scheduled AO-7 itself");
    check(panel.select(F::satellite_courtesy,"auto"),"manual AO-7 policy override unavailable");
    panel.poll(now,true,false,false);
    check(panel.queue_live(now,1,{},true),"AO-7 paired live schedule did not fit");
    const auto* first=panel.pending();
    check(first&&first->index<catalog().size()&&catalog()[first->index].norad==7530&&
          first->link.plan.profile.satellite_channel==matrix::SatelliteChannel::scheduled(7530)&&
          !catalog()[first->index].inverting&&first->quiet==matrix::satellite_quiet_slots&&
          first->latest_end_utc>=first->end_utc&&
          get(F::satellite_tx_plan).text.find("then B")!=std::string::npos,
          "AO-7 A leg or queued B summary missing");
    const auto first_carrier=first->link.inputs.carrier_hz;
    const auto first_channel=first->link.plan.profile.channel_address();
    const auto first_start=first->start_utc;
    const auto first_end=first->end_utc;
    const auto first_latest_end=first->latest_end_utc;
    const auto first_quiet=first->quiet*double(first->link.plan.profile.max_word_samples())/
        first->link.plan.profile.iq_rate_hz();
    check(panel.paired_next(),"AO-7 B was not retained with the queued A leg");
    check(panel.advance_ao7(first_end+.01),
          "AO-7 B did not arm after A playback completed");
    const auto* second=panel.pending();
    check(second&&catalog()[second->index].norad==7530&&catalog()[second->index].inverting&&
          second->link.plan.profile.satellite_channel==matrix::SatelliteChannel::scheduled(7530)&&
          second->link.plan.profile.channel_address()==first_channel&&
          second->link.inputs.carrier_hz&&first_carrier&&
          *second->link.inputs.carrier_hz>*first_carrier&&
          second->start_utc>=first_latest_end+first_quiet+30.-1.e-5&&
          second->quiet==matrix::satellite_quiet_slots&&
          second->start_utc>=first_start,
          "AO-7 B did not use its independent channel after the first reservation");
    check(!panel.paired_next()&&!panel.advance_ao7(second->start_utc),
          "AO-7 paired transition armed more than one B leg");
    panel.finish_transfer();

    check(target.selected=="ao7-pair"&&panel.queue_live(now,1,{},true)&&
          panel.paired_next(),"AO-7 pair could not be requeued for cancellation check");
    panel.finish_transfer("operator cancelled");
    check(!panel.pending()&&!panel.paired_next()&&!panel.advance_ao7(now),
          "cancelling AO-7 A left the B transmission armed");
}
void scheduled_contact(bool automatic,bool reduced=false) {
    using namespace std::chrono_literals;
    // Keep this clock independent of the host date, USB and wall-clock jitter.
    double wall=1797778800;
    unsigned device_requests=0;
    matrix_ui::Controller session([&]{++device_requests;return false;},[]{return std::optional{Crypto::amateur()};},
                       true,{},[&]{return wall;});
    session.selected(true);
    session.satellite_page(true);
    session.select(F::satellite_operation,"preview");
    session.select(F::satellite_rig,automatic?"auto":"manual");
    session.select(F::satellite_place,automatic?"Cedar Park TX":"Austin TX");
    session.select(F::satellite_target,"mode-0");
    session.select(F::satellite_gain,automatic?"6":"18");
    session.select(F::satellite_margin,automatic?"13":"8");
    // Keep the full three-word transfer and scored quiet tail affordable
    // here. The transfer suite separately checks Auto's long pass fill.
    session.select(F::satellite_pass_use,"shortest");
    check(session.field(F::satellite_pass_use).selected=="shortest","missing shortest pass setting");
    if(reduced)session.select(F::satellite_courtesy,"10");
    session.select(F::satellite_speed,"1000");
    session.edit(F::matrix_message_text,"Hi");
    session.select(F::satellite_operation,"listen");
    session.select(F::satellite_peer,"Sydney");
    session.activate(C::matrix_run_operation);
    const auto report=[&]{return session.field(F::satellite_status).text+" "+session.field(F::matrix_status).text;};
    const auto& plan=session.field(F::satellite_tx_plan).text;
    check(report().find("No shared pass")!=std::string::npos&&!session.active()&&
          plan.starts_with("No TX scheduled")&&session.field(F::satellite_operation).selected=="listen",
          "impossible path ran or lost Listen "+report());
    if(reduced) {
        session.select(F::satellite_peer,"Cedar Park TX");
        session.select(F::satellite_rx_radius,"25");
    } else session.select(F::satellite_peer,"nearby");
    session.activate(C::matrix_run_operation);
    check(session.field(F::satellite_operation).selected=="track"&&
          session.enabled(C::matrix_cancel)&&!session.enabled(C::matrix_run_operation)&&
          report().find("Waiting for broadcast pass")!=std::string::npos,"no wait "+report());
    check(plan.starts_with("Sim TX scheduled · RS-44")&&plan.find(" · in ")!=plan.npos&&
          plan.find("duration ")!=plan.npos&&plan.find("s · est. end ")!=plan.npos&&
          report().find("UL 145.969000 / DL 435.636000")!=plan.npos&&
          report().find("Est. DATA width ")!=plan.npos,"wrong simulation plan "+plan);
    for(const auto& [field,value]:{std::pair{F::satellite_relay_gain,"10"},
          {F::satellite_relay_noise,"6"},{F::satellite_relay_output,"25"},{F::satellite_relay_load,"90"},
          {F::satellite_ft_uplink,"stepped"},{F::satellite_orbit_scenario,"late"},{F::satellite_shared_cn0,"35"}}) {
        const auto before=session.field(field).selected;
        session.select(field,value);
        check(session.field(field).selected==before,"queued transfer accepted a relay model change");
    }
    session.activate(C::matrix_cancel);
    check(!session.active()&&plan.starts_with("No TX scheduled")&&
          !session.enabled(C::matrix_cancel)&&session.field(F::satellite_operation).selected=="listen",
          "Cancel did not return to Listen");
    session.activate(C::matrix_run_operation);
    session.satellite_page(false);
    check(!session.active()&&!session.enabled(C::matrix_cancel),"switching page left a pending simulation");
    session.satellite_page(true);
    check(session.field(F::satellite_operation).selected=="track","re-entry did not restore Matrix tracking");
    if(!automatic)session.select(F::satellite_operation,"listen");
    session.activate(C::matrix_run_operation);
    check(session.field(F::satellite_operation).selected=="track","Run did not track the simulated pass");
    check(report().find("Waiting for broadcast pass")!=std::string::npos,"no second wait "+report());
    if(reduced)check(report().find("TX courtesy 10%")!=std::string::npos&&
                     report().find("25 mi radius")!=std::string::npos,
                     "queued TX lost courtesy or reception area "+report());
    for(int tick=0;tick<120&&session.command_label(C::matrix_run_operation)=="Scheduled";++tick) {
        wall+=.25;session.poll(true);
    }
    const auto deadline=std::chrono::steady_clock::now()+20s;
    while(session.active()&&std::chrono::steady_clock::now()<deadline) {
        wall+=.1;session.poll(true);std::this_thread::sleep_for(10ms);
    }
    wall+=.2;session.poll(true);
    check(!session.active()&&device_requests==0,"scheduled run timed out or acquired audio "+report());
    check(!session.field(F::satellite_queued_message).visible&&session.field(F::matrix_message_text).text=="Hi"&&
          !session.satellite_owns(F::matrix_message_text),"Simulated playback consumed or locked the draft");
    check(session.field(F::satellite_operation).selected==(automatic?"track":"listen"),"lost prior satellite mode after simulation");
    check(report().find("Recorded pass")!=std::string::npos&&report().find("failed")==std::string::npos&&
          report().find("cancelled")==std::string::npos,"native path failed "+report());
    check(session.field(F::matrix_console_status).text.find("Sim 3/3 words · closed")!=std::string::npos,
          "broadcast pass did not yield scored DATA and closure "+report());
    session.close();
}

double next_fm_peak(std::size_t index) {
    const auto& mode=catalog()[index];
    const auto elements=builtin_elements().at(mode.norad);
    const Orbit orbit(elements.line1,elements.line2);
    const Site site{30.5129,-97.8187,0};
    double from=std::max(1797777780.,orbit.epoch_utc());
    for(unsigned week=0;week<4;++week) {
        const auto passes=predict_common_passes(orbit,site,site,from,pass_forecast_seconds,{},5.,0);
        if(!passes.empty())return passes.front().peak_utc;
        from+=pass_forecast_seconds;
    }
    throw std::runtime_error("No fixture pass for FM satellite");
}

void panel_fm_schedule() {
    auto disable_linear=[&](SatellitePanel& panel,
                            std::array<ui::FieldState,static_cast<std::size_t>(F::count)>& fields) {
        const auto& rows=fields[static_cast<unsigned>(F::satellite_list)].records;
        for(std::size_t i=0;i<catalog().size();++i) {
            const auto& mode=catalog()[i];
            if(mode.geostationary()||mode.matrix_fm()||mode.matrix_receive_only())continue;
            if(mode_row(rows,i).cells[1].text.ends_with("ON"))
                check(panel.select(F::satellite_list,"mode-"+std::to_string(i)),
                      "Could not isolate the selected FM repeater");
        }
    };

    // With every linear relay disabled, an FM repeater that has not been
    // explicitly enabled cannot be targeted by name or selected by Auto.
    {
        std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
        auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
        get(F::matrix_source).selected="simulation";
        SatellitePanel panel(fields);
        check(panel.select(F::satellite_place,"Cedar Park TX")&&
              panel.select(F::satellite_peer,"Cedar Park TX"),"Could not set the FM fixture endpoints");
        const double utc=next_fm_peak(9);
        panel.poll(utc,true,false,false);
        disable_linear(panel,fields);
        check(get(F::satellite_target).selected=="auto"&&
              std::ranges::none_of(get(F::satellite_target).options,[](const auto& option) {
                  return option.id=="mode-9"||option.id=="mode-10"||option.id=="mode-11";
              })&&!panel.select(F::satellite_target,"mode-9")&&!panel.queue_transfer(5)&&!panel.pending(),
              "Disabled FM repeater could still be scheduled");
    }

    // Exercise controlled Track through the in-memory CI-V transport.
    // One VFO follows Doppler while the acquisition window covers both
    // historical SO-50 centers. The channel and tuning needle stay put.
    {
        std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
        auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
        auto radio=std::make_shared<satellite::fixture::FakeRadio>();
        SatelliteHardware hardware;
        hardware.monitor=std::make_shared<satellite::Monitor>([radio] {
            return std::make_unique<satellite::fixture::LocalRadio>(radio);
        });
        SatellitePanel panel(fields,hardware);
        const double peak=next_fm_peak(9);
        panel.poll(peak,true,false,false);
        const auto el=builtin_elements().at(27607);
        get(F::satellite_import).text=el.line1+"\n"+el.line2;
        check(panel.activate(C::satellite_load),"Could not freeze SO-50 geometry fixture elements");
        get(F::satellite_serial).text="fixture";
        check(panel.select(F::satellite_place,"Cedar Park TX")&&panel.activate(C::satellite_set_site)&&
              panel.activate(C::satellite_apply_tx)&&panel.select(F::satellite_list,"mode-9")&&
              panel.select(F::satellite_target,"mode-9")&&panel.select(F::satellite_operation,"track"),
              "Could not select SO-50 Track on the fixture radio");
        panel.poll(peak,true,true,false);
        panel.commit_link(panel.channel());
        const Orbit orbit(el.line1,el.line2);
        const auto applied_site=panel.scan_station();
        check(applied_site.has_value(),"SO-50 fixture has no applied station");
        const Site site=applied_site->site;
        const matrix::Profile applied{.copies=1,.address_mode=matrix::AddressMode::utc,
            .waveform=matrix::Waveform::mid_15_62,.audio_carrier_hz=matrix::fm::audio_center_hz,
            .coded_mfsk=true,.mfsk_looks=4,.fm_compact=true};
        for(double utc:{peak+1.,peak+16.}) {
            panel.poll(utc,true,true,false,290.,1.,&applied);
            const auto wide=panel.scale_windows().matrix;
            const double predicted=436795000.*(1.-orbit.at(utc,site)->range_rate_km_s/299792.458);
            // The uppermost tone plus its 500 Hz guard meets the +6800 Hz
            // IF shoulder here. Rounding down would clip that guard.
            const double expected_dial=std::ceil(predicted+900.-1000.+6500.+500.+500.-6800.);
            check(wide&&!wide->forecast&&wide->center_hz==436794900.&&wide->radius_hz==6500.&&
                  panel.radio_dial()==expected_dial&&panel.scale_hz()==436795900.&&
                  panel.channel()==145850000.&&!radio->key_entered,
                  "SO-50 controlled WideIF placement failed, search "+(wide?std::to_string(wide->center_hz)+
                  " / "+std::to_string(wide->radius_hz)+" forecast "+std::to_string(wide->forecast):"missing")+
                  " dial "+std::to_string(panel.radio_dial())+" expected "+std::to_string(expected_dial)+
                  " needle "+std::to_string(panel.scale_hz())+" "+get(F::satellite_status).text);
        }
        panel.stop();
    }

    // The live GUI route must pass its accepted SO-50 window to the serial
    // activation interlock. Historical UTC intentionally expires here. A
    // callback that omitted the activation policy would key the fake radio.
    {
        std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
        auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
        get(F::matrix_source).selected="live";
        auto radio=std::make_shared<satellite::fixture::FakeRadio>();
        SatelliteHardware hardware;
        hardware.monitor=std::make_shared<satellite::Monitor>([radio] {
            return std::make_unique<satellite::fixture::LocalRadio>(radio);
        });
        hardware.discover=[](std::string_view,std::string_view) {
            return Ic7100Usb{"fake-local","fixture-pcm","fixture-serial","fixture-generation",{}};
        };
        hardware.playback=[](const Ic7100Usb&) {return Ic7100Playback{"fixture unchanged"};};
        SatellitePanel panel(fields,hardware);
        // The controller discovers the USB pair before polling the panel.
        get(F::satellite_serial).text="fake-local";
        check(panel.select(F::satellite_place,"Cedar Park TX")&&
              panel.activate(C::satellite_set_site)&&panel.activate(C::satellite_apply_tx)&&
              panel.select(F::satellite_peer,"Cedar Park TX")&&
              panel.select(F::satellite_gain,"6")&&panel.select(F::satellite_indoor_loss,"6")&&
              panel.select(F::satellite_margin,"13")&&
              panel.select(F::satellite_courtesy,"100"),"Could not configure live SO-50 fixture");
        panel.refresh_usb(true);
        const double utc=next_fm_peak(9)-60.;
        panel.poll(utc,true,true,false);
        const auto el=builtin_elements().at(27607);
        get(F::satellite_import).text=el.line1+"\n"+el.line2;
        check(panel.activate(C::satellite_load),"Could not freeze live SO-50 fixture elements");
        disable_linear(panel,fields);
        check(panel.select(F::satellite_list,"mode-9")&&panel.select(F::satellite_target,"mode-9")&&
              panel.select(F::satellite_operation,"track"),"Could not select live SO-50 target");
        panel.poll(utc+.2,true,true,false);
        panel.commit_link(panel.channel());
        const auto receive=panel.receive_plans();
        check(panel.queue_live(utc+.2,1,{},true),"Could not reserve live SO-50 activation");
        const auto* transfer=panel.live_transfer();
        // The two-opening half-grid meets the same 13 dB requirement.
        check(transfer&&transfer->link.plan.profile.fm_compact&&
              transfer->link.plan.profile.mfsk_sparse_utc&&
              transfer->link.plan.profile.utc_opening_period()==std::chrono::milliseconds(12288)&&
              transfer->link.plan.profile.fm_half_khz()&&transfer->link.plan.profile.address_step()==2&&
              std::abs(transfer->link.plan.word_seconds-24.576)<.001&&
              transfer->broadcast&&transfer->coverage_fraction==.25&&
              transfer->min_margin_db>=13.&&transfer->receiver_margin_db&&*transfer->receiver_margin_db>=13.&&
              transfer->latest_end_utc-transfer->end_utc>=so50_launch_slack_seconds-.001&&
              transfer->latest_end_utc-transfer->start_utc<=so50_timer_seconds&&
              std::abs(transfer->end_utc-transfer->start_utc-24.576)<.001&&
              get(F::satellite_tx_plan).text.find("74.4 Hz for 2 s")!=std::string::npos&&
              get(F::satellite_tx_plan).text.find("DATA after activation")!=std::string::npos&&
              get(F::satellite_tx_plan).text.find("duration 24.6 s")!=std::string::npos,
              "Live SO-50 plan missed the 13 dB calendar or its activation allowance: "+get(F::satellite_tx_plan).text);
        check(std::ranges::any_of(receive,[&](const matrix::LinkPlan& plan) {
                  const auto& sent=transfer->link.plan.profile;
                  const auto& heard=plan.profile;
                  return heard.mfsk_sparse_utc&&heard.fm_compact&&
                         heard.utc_opening_period()==sent.utc_opening_period()&&
                         heard.waveform==sent.waveform&&heard.mfsk_looks==sent.mfsk_looks&&
                         heard.copies==sent.copies&&
                         heard.mfsk_interleave_depth()==sent.mfsk_interleave_depth();
              }),"Live SO-50 receiver did not load the public sparse waveform");
        panel.poll(transfer->start_utc+.2,true,true,false);
        panel.commit_link(panel.channel());
        panel.poll(transfer->start_utc+.4,true,true,false);
        check(panel.transmit_configured(50.),"Live SO-50 GUI did not configure 50 W playback: "+
              get(F::satellite_status).text);
        bool prepared=false;
        for(unsigned n=0;n<250&&!prepared;++n) {
            prepared=panel.begin_transmit(50.,transfer->link.plan.profile);
            if(!prepared)std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        check(prepared,"Live SO-50 GUI did not prepare fake playback: "+panel.console_notice());
        auto power=panel.transmit_power();
        check(power.so50_activation&&power.ready&&power.heartbeat&&power.finish&&!power.ready({})&&!radio->key_entered,
              "Live SO-50 playback omitted or bypassed its activation timing interlock");
        power.finish();panel.end_transmit();panel.stop();
        check(!radio->keyed,"Expired SO-50 GUI operation left PTT active");
    }

    // Each FM repeater is enabled independently. The same 50-bit request
    // must produce a full five-word, five-quiet-slot Matrix reservation at
    // the station's maximum supported IC-7100 uplink setting.
    for(const std::size_t i:{9u,10u,11u}) {
        std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
        auto get=[&](F f)->ui::FieldState& {return fields[static_cast<unsigned>(f)];};
        get(F::matrix_source).selected="simulation";
        SatellitePanel panel(fields);
        check(panel.select(F::satellite_place,"Cedar Park TX")&&
              panel.select(F::satellite_peer,"Cedar Park TX")&&
              panel.select(F::satellite_gain,"13")&&
              panel.select(F::satellite_margin,"0"),"Could not configure the simulated FM link");
        // Isolate the FM waveform from AO-7 visibility. The SO-131
        // fixture postdates the AO-7 elements by more than a week.
        check(panel.select(F::satellite_courtesy,"100"),"FM fixture could not select full drive");
        const double utc=next_fm_peak(i);
        panel.poll(utc,true,false,false);
        disable_linear(panel,fields);
        check(panel.select(F::satellite_list,"mode-"+std::to_string(i))&&
              panel.select(F::satellite_target,"mode-"+std::to_string(i))&&
              panel.select(F::satellite_operation,"track"),
              "Could not select the individual FM repeater");
        check(panel.select(F::satellite_orbit,"geo")&&get(F::satellite_target).selected=="auto"&&
              panel.select(F::satellite_orbit,"leo")&&get(F::satellite_target).selected=="mode-"+std::to_string(i),
              "Visiting GEO changed the operator's enabled LEO repeater");
        if(catalog()[i].norad==27607) {
            check(panel.select(F::satellite_operation,"so50-tone"),"Missing manual SO-50 timer operation");
            panel.poll(utc,true,false,false);
            const auto& arm=get(F::satellite_status).text;
            check(arm.find("Manual PTT for 2 s at 74.4 Hz")!=arm.npos&&
                  arm.find("FM TX ")!=arm.npos&&!panel.transmit_configured(50.)&&!panel.channel()&&
                  !panel.queue_transfer(5)&&panel.select(F::satellite_operation,"track"),
                  "SO-50 activation did not isolate manual PTT from Matrix DATA "+arm);
        } else check(!panel.select(F::satellite_operation,"so50-tone"),"SO-50 tone leaked to another relay");
        panel.poll(utc,true,false,false);
        check(panel.queue_transfer(5),"FM repeater could not schedule the 50-bit Matrix message");
        panel.poll(utc+.1,true,false,false);
        check(panel.pending()&&panel.pending()->index==i&&panel.pending()->payload_words==5&&
              panel.pending()->quiet==matrix::satellite_quiet_slots&&
              panel.pending()->link.plan.profile.coded_mfsk&&
              panel.pending()->link.plan.profile.fm_compact==catalog()[i].matrix_fm_audio()&&
              panel.pending()->link.plan.profile.so131_narrow==(catalog()[i].norad==101101)&&
              panel.pending()->link.plan.profile.mfsk_interleave_depth()>=satellite_page_depth&&
              panel.pending()->link.effective_watts==50.&&
              get(F::satellite_tx_plan).text.starts_with("Sim TX "),
              "FM reservation lost the 50-bit waveform or full station power "+get(F::satellite_tx_plan).text+" "+get(F::satellite_status).text);
        if(catalog()[i].matrix_fm_audio()) {
            const auto windows=panel.scale_windows();
            const double expected=catalog()[i].downlink_hz+satellite_audio_hz(catalog()[i].uplink_hz)+
                                  matrix::fm::translation_hz;
            check(windows.matrix&&std::abs(windows.matrix->center_hz-expected)<1.&&
                  std::abs(panel.scale_hz()-expected)<1.&&windows.matrix->low_hz>=expected-1100.&&
                  windows.matrix->high_hz<=expected+1100.,
                  "FM-D Matrix needle or compact search overlay missed the translated RF sideband");
        }
        const auto& status=get(F::satellite_status).text;
        check(status.find("Single user · verify current mode, permission and clear channel before TX.")!=std::string::npos&&
              status.find("FM category · one channel · verify access and permission")!=std::string::npos&&
              status.find("Uplink 50 W · capture margin ")!=std::string::npos,
              "FM status omitted its single-user, access or uplink-power guidance "+status);
        if(catalog()[i].matrix_fm_audio())
            check(status.find("FM-D + 67.0 Hz CTCSS up · upper sideband down.")!=std::string::npos,
                  "FM audio mode instructions missing");
        else
            check(status.find("Experimental USB-D TX · transparent Mode 1 only, no regeneration.")!=std::string::npos,
                  "SO-131 transparent Mode 1 instructions missing");
        panel.finish_transfer();
        if(catalog()[i].norad==101101) {
            // The fixed Cedar Park fixture fits Auto at 16 dB reserve.
            // At 17 dB, suggest the coordinated calendar without booking it.
            check(panel.select(F::satellite_indoor_loss,"20")&&
                  panel.select(F::satellite_margin,"16")&&panel.queue_transfer(1),
                  "SO-131 Auto lost a feasible pass");
            panel.finish_transfer();
            check(panel.select(F::satellite_margin,"17"),"Could not set SO-131 cutoff");
            const bool queued=panel.queue_transfer(1);
            check(!queued&&!panel.pending()&&
                  get(F::satellite_feedback).text.find("24 s at both stations")!=std::string::npos,
                  "Missing verified SO-131 sensitivity suggestion or unexpected reservation: "+
                  get(F::satellite_feedback).text);
            check(panel.select(F::satellite_pass_use,"24"),"Missing coordinated SO-131 sensitivity choice");
            panel.poll(utc+.2,true,false,false);
            check(!panel.automatic_pass_rx()&&panel.tracking_interruption().minimum_word_seconds==24.&&
                  panel.queue_transfer(1),"SO-131 sensitivity choice did not reach scheduled TX and RX");
            panel.poll(utc+.3,true,false,false);
            check(panel.pending()&&panel.pending()->link.plan.profile.mfsk_sparse_utc&&
                  panel.pending()->link.plan.profile.so131_narrow&&
                  panel.pending()->link.plan.word_seconds==24.576&&
                  get(F::satellite_status).text.find("24 s/word at both stations")!=std::string::npos,
                  "SO-131 sensitivity reservation omitted its waveform or matching peer setting");
            panel.finish_transfer();
            check(panel.select(F::satellite_pass_use,"auto"),"Could not restore SO-131 automatic calendars");
        }
    }
}
void private_file() {
    using namespace std::chrono_literals;
    const auto root=std::filesystem::temp_directory_path()/("dp-satellite-file-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    check(std::filesystem::create_directory(root),"temporary attachment directory");
    struct Cleanup {
        std::filesystem::path root;
        ~Cleanup(){std::error_code ec;std::filesystem::remove_all(root,ec);}
    } cleanup{root};
    const auto key=root/"test.key",note=root/"note.txt";
    check(create_keyring(key,{"Satellite test"},std::nullopt,fixture_keyfile::generation()).audio_used,"fixture key");
    std::ofstream(note)<<"Test file contents";
    matrix_ui::SatelliteHardware hardware;
    hardware.satellite_clock=[]{return 1798044024.;};
    Application app({.simulation=true,.page=P::matrix_satellite},std::move(hardware));
    app.start();app.tick();
    auto supply=[&](const auto& path) {
        auto requests=app.take_services();
        check(requests.size()==1&&requests.front().kind==ui::ServiceKind::open_file,"missing local file picker");
        app.complete_service({.id=requests.front().id,.value=path.string()});
    };
    app.select(control(F::matrix_security),"private");
    supply(key);
    const auto deadline=std::chrono::steady_clock::now()+8s;
    while(app.field(F::matrix_security).selected!="private"&&std::chrono::steady_clock::now()<deadline) {
        std::this_thread::sleep_for(10ms);app.tick();
    }
    const auto& attach=action(C::matrix_attach_file);
    check(app.control(attach).visible&&app.control(attach).enabled,"private file control not ready");
    app.activate(attach);
    const auto rejected=app.take_services();
    check(rejected.size()==1,"missing attachment request");
    app.select_page(P::console);
    app.complete_service({.id=rejected[0].id,.value="//example.invalid/share/note.txt"});
    check(app.field(F::matrix_status).text.find("Select a local")!=std::string::npos,
          "switching tabs bypassed the satellite attachment path check");
    app.select_page(P::matrix_satellite);
    app.select(F::satellite_place,"Cedar Park TX");
    app.select(F::satellite_target,"mode-1");
    app.select(control(F::transceiver_gain,P::console),"18");
    app.select(F::satellite_margin,"8");
    app.edit(control(F::matrix_message_text),"Back to text");
    app.activate(attach);supply(note);
    check(app.field(F::matrix_editor_mode).selected=="file"&&
          app.control(control(F::matrix_message_text)).label.find("note.txt")!=std::string::npos,"file draft missing");
    const auto ready=std::chrono::steady_clock::now()+5s;
    while(!app.enabled(C::matrix_run_operation)&&std::chrono::steady_clock::now()<ready) {
        app.tick();std::this_thread::sleep_for(5ms);
    }
    app.dispatch(C::matrix_run_operation);
    const auto& preview=app.field(F::satellite_queued_message);
    check(preview.visible&&preview.text=="File · note.txt\n18 bytes"&&
          !app.control(control(F::matrix_message_text)).visible,
          "File reservation did not identify the attachment · "+preview.text+" / "+app.field(F::satellite_status).text);
    app.dispatch(C::matrix_cancel);
    check(!preview.visible&&preview.text.empty()&&app.field(F::matrix_editor_mode).selected=="file",
          "Cancelling a reservation lost the attachment or kept its preview");
    app.activate(action(C::matrix_file_draft));
    check(app.field(F::matrix_editor_mode).selected=="text"&&app.field(F::matrix_message_text).text=="Back to text",
          "removing file discarded text");
    app.select_page(P::console);
    check(app.field(F::matrix_message_text).text=="Back to text","Console lost shared draft");
    app.select_page(P::matrix_satellite);
    app.close();
}
void satellite_subtabs() {
    Application app({.simulation=true,.page=P::matrix_satellite,.simulation_only=true});
    app.start();app.tick();
    const auto& controls=ui::console_screen();
    const auto bar=ui::Bitmap::satellite_tuning_bar;
    const auto scale=std::ranges::find(controls,bar,&ui::Control::bitmap);
    check(std::ranges::count(controls,bar,&ui::Control::bitmap)==1&&scale->persistent&&
          scale->scope==ui::ScreenScope::shared&&scale->slot==ui::Slot::transceiver_scale&&
          scale->pointer_coordinates&&scale->bitmap_wheel&&scale->wide_bitmap&&scale->hide_label&&
          app.control(*scale).visible,"missing shared transceiver tuning bar or pointer handling");
    for(const int width:{1194,ui::default_width,1920}) {
        const int height=ui::matrix_default_height;
        const auto layout=app.control_layout(*scale,width,height);
        const auto header=app.control_layout(control(F::fast_mode,P::console),width,height).frame;
        const auto tabs=app.tabs_bounds(width,height);
        check(layout.widget.w>=320&&layout.widget.h>=28&&
              layout.frame.y>=header.y+header.h&&layout.frame.y+layout.frame.h<=tabs.y&&
              layout.frame.x>=0&&layout.frame.x+layout.frame.w<=width,
              "tuning bar clipped or outside the transceiver row");
    }
    const auto& fec=control(F::matrix_fec_channel);
    const auto caption=app.control_layout(fec,1194,800).label;
    const auto run=app.control_layout(action(C::matrix_run_operation),1194,800).frame;
    check(app.control(fec).label=="FEC channels"&&caption.w>=12*7&&
          caption.x+caption.w<=run.x&&run.w>=14*7+10,
          "Satellite FEC channels caption or Run simulation button does not fit");
    const auto tabs=std::array{C::satellite_show_pass,C::satellite_show_model,C::satellite_show_calibration};
    const auto geometry=[&](std::size_t count) {
        for(std::size_t i=0;i<count;++i) {
            const auto& tab=action(tabs[i]);
            app.activate(tab);
            const auto view=app.control(tab);
            check(view.visible&&view.label.starts_with("["),"active satellite subtab not indicated");
            for(const auto width:{1194,1244,1920}) {
                const auto frame=app.control_layout(tab,width,840).frame;
                const auto previous=app.control_layout(action(i?tabs[i-1]:C::matrix_cancel),width,840).frame;
                check(frame.y==previous.y&&frame.x>=previous.x+previous.w&&frame.h>0&&frame.x+frame.w<=width,
                      "satellite subtabs do not share a non-overlapping row");
                // Native 12 px monospace uses 7 px per ASCII character. Include
                // both brackets and space for the focus border on each side.
                check(frame.w>=7*int(view.label.size())+10,"selected satellite tab label does not fit");
            }
        }
        app.activate(action(C::satellite_show_pass));
    };
    for(auto cmd:{C::satellite_show_model,C::satellite_show_calibration,C::satellite_reset_calibration}) {
        check(!app.control(action(cmd)).visible&&!app.enabled(cmd),"developer satellite action exposed");
        app.activate(cmd);
        check(app.field(F::satellite_status).visible,"direct command opened a hidden developer pane");
    }
    check(app.control(control(F::satellite_indoor_loss)).visible,"ordinary LEO indoor loss hidden");
    for(auto f:{F::satellite_shared_cn0,F::satellite_relay_gaps,F::satellite_courtesy,F::satellite_pass_use})
        check(!app.control(control(f)).visible,"advanced LEO setting on ordinary view");
    geometry(1);
    app.toggle(F::developer_mode,true);
    geometry(3);
    for(auto cmd:{C::satellite_show_model,C::satellite_show_calibration}) {
        app.activate(action(cmd));
        if(cmd==C::satellite_show_calibration)app.edit(control(F::satellite_rx_trim),"321");
        app.toggle(F::developer_mode,false);
        check(app.control(control(F::satellite_status)).visible&&
              !app.control(control(F::satellite_relay_status)).visible&&
              !app.control(control(F::satellite_rx_trim)).visible,"advanced subtab remained open");
        app.toggle(F::developer_mode,true);
    }
    app.activate(action(C::satellite_show_calibration));
    check(app.field(F::satellite_rx_trim).text=="321","closing developer tools discarded a calibration draft");
    app.toggle(F::developer_mode,false);
    app.activate(action(C::satellite_show_pass));
    app.select(control(F::satellite_orbit),"geo");
    for(auto f:{F::satellite_qo_reference,F::satellite_qo_tx_gain,F::satellite_qo_rx_gain})
        check(app.control(control(f)).visible,"ordinary QO-100 setting hidden");
    app.toggle(F::developer_mode,true);
    app.activate(action(C::satellite_show_model));
    for(auto f:{F::satellite_qo_reference,F::satellite_qo_tx_gain,F::satellite_qo_rx_gain})
        check(app.control(control(f)).visible,"QO-100 setting hidden in relay model");
    app.close();
}
void prediction_controls(const std::filesystem::path& root) {
    Application app({.simulation=true,.page=P::matrix_satellite,.simulation_only=true});
    app.start();app.tick();
    const auto& paste=control(F::satellite_import,P::predictions_files);
    const auto& open=action(C::satellite_open,P::predictions_files);
    const auto& load=action(C::satellite_load,P::predictions_files);
    const auto& reset=action(C::satellite_reset_learning,P::predictions_matrix);
    check(std::ranges::none_of(ui::console_screen(),[](const auto& c) {
        return c.page==P::matrix_satellite&&
            (c.field==F::satellite_directory||c.field==F::satellite_import||c.field==F::satellite_feedback||
             (c.command>=C::satellite_open&&c.command<=C::satellite_save));
    }),"prediction management still appears beside the Matrix operating controls");
    app.edit(control(F::matrix_message_text),"Orbital test");
    const auto enter=[&] {
        app.select(F::fast_mode,"predictions");
        check(app.page()==P::predictions_files&&app.page_visible(P::predictions_matrix)&&
              app.page_visible(P::predictions_tunnel)&&!app.page_visible(P::matrix_satellite)&&
              !app.audio_allowed(),"prediction management did not open its radio-free Files view");
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        while(!app.enabled(C::satellite_open)&&std::chrono::steady_clock::now()<deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));app.tick();
        }
        check(app.control(paste).visible&&app.control(paste).enabled&&
              app.control(control(F::satellite_directory,P::predictions_files)).visible&&
              app.control(control(F::satellite_feedback,P::predictions_files)).visible,
              "missing shared prediction directory, import or feedback");
        for(const auto cmd:{C::satellite_open,C::satellite_load,C::satellite_reload,C::satellite_save})
            check(app.control(action(cmd,P::predictions_files)).visible&&app.enabled(cmd),"prediction file action unavailable");
    };
    enter();
    const auto& feedback=app.field(F::satellite_feedback).text;
    const auto directory=app.field(F::satellite_directory).text;
    check(control(F::satellite_directory,P::predictions_files).read_only&&directory==display_prediction_directory()&&
          directory.ends_with("/satellites-predictions"),"predictions directory missing");
    app.edit(F::satellite_directory,"replace");
    check(app.field(F::satellite_directory).text==directory,"predictions directory edit affected path");
    app.edit(paste,"pending elements");
    app.select_page(P::predictions_matrix);
    check(app.page()==P::predictions_matrix&&app.control(reset).visible&&app.enabled(reset.command),
          "missing Matrix prediction controls");
    app.select_page(P::predictions_tunnel);
    check(app.page()==P::predictions_tunnel,"missing Tunnel prediction controls");
    app.edit(paste,"hidden edit");
    const auto prior=feedback;
    app.activate(load);
    app.activate(reset);
    check(feedback==prior&&app.field(F::satellite_import).text=="pending elements",
          "other prediction controls active on Tunnel");
    app.select_page(P::predictions_files);
    app.toggle(F::developer_mode,true);
    app.toggle(F::developer_mode,false);
    check(app.control(paste).visible&&app.control(paste).enabled&&app.field(F::satellite_import).text=="pending elements",
          "subtab or Developer mode change discarded the prediction draft");
    app.select(F::fast_mode,"satellite");
    check(app.page()==P::matrix_satellite&&app.control(control(F::satellite_status)).visible&&
          !app.control(paste).visible&&!app.control(load).visible&&
          app.field(F::matrix_message_text).text=="Orbital test","manager switch lost Matrix context or exposed Files");
    enter();
    check(app.field(F::satellite_import).text=="pending elements","leaving Predictions discarded the import draft");
    app.edit(paste,"not an orbit");
    const auto initial=feedback;
    app.activate(load);
    check(!feedback.empty()&&feedback!=initial&&feedback.find("Imported")==std::string::npos,
          "malformed paste had no visible import diagnosis");
    const auto picker=[&] {
        app.activate(open);
        const auto requests=app.take_services();
        check(requests.size()==1&&requests.front().kind==ui::ServiceKind::open_file,"missing prediction file picker");
        return requests.front().id;
    };
    app.complete_service({.id=picker(),.cancelled=true});
    check(app.control(open).enabled,"cancelled file picker left the next import blocked");
    app.complete_service({.id=picker(),.value="//example.invalid/share/filename"});
    check(feedback.find("Select a local")!=std::string::npos,"remote prediction picker path not rejected");
    const auto elements=builtin_elements().at(44909);
    const auto path=root/"one-craft.tle";
    std::ofstream(path)<<elements.line1<<'\n'<<elements.line2<<'\n';
    const auto late=picker();
    app.select(F::fast_mode,"satellite");
    app.complete_service({.id=late,.value=path.string()});
    enter();
    app.complete_service({.id=picker(),.value=path.string()});
    check(feedback.find("Imported 1 orbit")!=std::string::npos,
          "late response changed the orbit or local file import failed · "+feedback);
    check(load_latest(prediction_directory()).elements.at(44909).line1!=elements.line1,
          "a file preview wrote an unsaved satellite update");
    app.activate(action(C::satellite_reload,P::predictions_files));
    check(feedback.find("Reloaded")!=std::string::npos,"shared prediction reload failed · "+feedback);
    const auto& summary=app.field(F::prediction_summary).text;
    const auto& review=app.field(F::prediction_save_status).text;
    check(summary.find("ISS")!=std::string::npos&&summary.find("RS-44")!=std::string::npos&&
          summary.find("Validated UTC")!=std::string::npos&&summary.find("Est km")!=std::string::npos&&
          summary.find("Beacons   Tunnel")!=std::string::npos&&review.find("Tunnel")!=std::string::npos,
          "Shared review omitted evidence or a modem · "+review);
    app.edit(paste,elements.line1+"\n"+elements.line2);
    app.activate(load);
    check(summary.find("import")!=std::string::npos&&
          review.find("Unsaved changes for 1 satellite")!=std::string::npos,
          "Staged import missing from shared review · "+review);
    const auto& save=action(C::satellite_save,P::predictions_files);
    check(std::ranges::count_if(ui::console_screen(),[](const auto& c) {
        return c.page==P::predictions_files&&c.kind==ui::Kind::action&&std::string_view(c.label).starts_with("Save");
    })==1,"Files must have exactly one save action");
    app.activate(save);
    check(feedback.find("Saved predictions")!=std::string::npos&&review.find("No pending")!=std::string::npos&&
          summary.find("import")==std::string::npos&&load_latest(prediction_directory()).elements.at(44909).line1==elements.line1,
          "Unified action failed to commit and refresh · "+feedback+" / "+review);
    app.activate(save);
    check(feedback.find("No new")!=std::string::npos,"Unchanged save was not a no-op · "+feedback);
    app.close();
}
void application() {
    std::optional<double> budget_time;
    SatelliteHardware hardware;
    hardware.satellite_clock=[&]{return budget_time?*budget_time:SatellitePanel::now();};
    Application app({.simulation=true,.page=P::matrix_satellite,.simulation_only=true},std::move(hardware));
    app.start();app.tick();
    check(app.page()==P::matrix_satellite&&app.page_visible(P::matrix_satellite),"missing page");
    check(app.field(F::satellite_operation).selected=="track"&&!app.enabled(C::matrix_cancel),
          "Satellite should open in Matrix tracking without a pending send");
    app.select(control(F::satellite_operation),"listen");
    check(app.field(F::satellite_speed).selected=="1000"&&
          control(F::satellite_history).horizontal_scrollbar&&
          !app.control(control(F::satellite_utc)).label.empty(),"missing accelerated map controls");
    check(app.control(control(F::satellite_tx_plan)).visible&&
          app.control(control(F::satellite_tx_plan)).label.starts_with("No TX scheduled"),
          "Matrix Satellite missing its permanent plan display");
    const auto& reset=action(C::satellite_reset_calibration);
    check(app.control(control(F::satellite_status)).visible&&!app.control(control(F::satellite_import,P::predictions_files)).visible&&
          !app.control(control(F::satellite_directory,P::predictions_files)).visible&&
          !app.control(control(F::satellite_relay_status)).visible,"wrong default subtab");
    check(!app.control(control(F::satellite_rx_trim)).visible&&!app.control(reset).visible,
          "manual calibration overlapped the default pass view");
    for(auto f:{F::satellite_courtesy,F::satellite_shared_cn0,F::satellite_relay_gaps,F::satellite_pass_use})
        check(!app.control(control(f)).visible,"Advanced relay settings on the ordinary pass view");
    app.activate(action(C::satellite_full_map));
    const auto ordinary=app.overlay();
    check(bool(ordinary),"Missing non-developer full map");
    for(auto f:{F::satellite_latitude,F::satellite_longitude,F::satellite_altitude,
                F::satellite_rx_latitude,F::satellite_rx_longitude,F::satellite_radius,F::satellite_place}) {
        const auto c=std::ranges::find(ordinary->controls,f,&ui::Control::field);
        check(c!=ordinary->controls.end()&&app.control(*c).visible&&app.control(*c).enabled,
              "Matrix full map coordinate controls must remain editable in ordinary mode");
    }
    check(app.overlay_key({ui::Key::escape}),"Cannot exit ordinary full map");
    app.toggle(F::developer_mode,true);
    app.activate(action(C::satellite_show_calibration));
    check(app.control(reset).visible&&app.control(reset).enabled,"calibration reset is unavailable");
    app.edit(control(F::satellite_rx_trim),"0");
    app.select(control(F::satellite_peer_gain),"6");
    check(app.field(F::satellite_rx_trim).text=="0"&&app.field(F::satellite_peer_gain).selected=="6"&&
          app.control(control(F::satellite_rx_trim)).visible&&app.control(control(F::satellite_peer_gain)).visible&&
          !app.control(control(F::satellite_rx_lo)).visible,
          "application did not route independent LEO receiver controls");
    app.edit(control(F::satellite_rx_trim),"Auto");
    app.activate(action(C::satellite_show_pass));
    check(app.control(control(F::satellite_status)).visible&&!app.control(reset).visible,
          "calibration actions overlapped the restored pass view");
    app.select(control(F::satellite_peer_gain),"same");
    const auto bitmap=std::ranges::find(ui::console_screen(),ui::Bitmap::matrix_satellite_map,&ui::Control::bitmap);
    check(bitmap!=ui::console_screen().end()&&!bitmap->secondary_pointer,"small map exposes station placement");
    const auto view=app.bitmap(*bitmap,800);
    check(view.revision!=0,"map did not initialize");
    const auto initial_lat=app.field(F::satellite_latitude).text;
    const auto initial_lon=app.field(F::satellite_longitude).text;
    const auto initial_radius=app.field(F::satellite_radius).selected;
    app.bitmap_pointer(*bitmap,200,100,800,400,true,view.revision,false,false,true);
    check(app.field(F::satellite_latitude).text==initial_lat&&app.field(F::satellite_longitude).text==initial_lon&&
          app.field(F::satellite_radius).selected==initial_radius,
          "small map right-click edited station or radius");
    const auto& map_button=action(C::satellite_full_map);
    check(app.control(map_button).visible&&app.control(map_button).enabled,"missing full map button");
    check(app.field(F::satellite_map_filter).selected=="linear","wrong default map scope");
    app.select(control(F::satellite_map_filter),"all");
    app.activate(map_button);
    auto overlay=app.overlay();
    check(overlay&&overlay->generation,"missing satellite map view");
    auto back=std::ranges::find(overlay->controls,C::dismiss_overlay,&ui::Control::command);
    check(back!=overlay->controls.end()&&app.control(*back).enabled,"no accessible Back button");
    auto map=std::ranges::find(overlay->controls,ui::Bitmap::matrix_satellite_map,&ui::Control::bitmap);
    check(map!=overlay->controls.end()&&map->secondary_pointer,"expanded map lost pointer controls");
    auto city=std::ranges::find(overlay->controls,F::satellite_place,&ui::Control::field);
    auto scope=std::ranges::find(overlay->controls,F::satellite_map_filter,&ui::Control::field);
    check(scope!=overlay->controls.end()&&app.field(scope->field).selected=="all","expanded map lost inline filter");
    app.select(*scope,"linear");
    check(app.field(F::satellite_map_filter).selected=="linear","expanded filter did not update inline map");
    auto peer=std::ranges::find(overlay->controls,F::satellite_peer,&ui::Control::field);
    check(city!=overlay->controls.end()&&peer!=overlay->controls.end(),"expanded place controls");
    const auto inline_pick_tx=std::ranges::find(ui::console_screen(),C::satellite_pick_tx,&ui::Control::command);
    const auto inline_pick_rx=std::ranges::find(ui::console_screen(),C::satellite_pick_rx,&ui::Control::command);
    check(inline_pick_tx==ui::console_screen().end()&&inline_pick_rx==ui::console_screen().end()&&
          std::ranges::find(ui::console_screen(),F::satellite_place,&ui::Control::field)==ui::console_screen().end()&&
          std::ranges::find(ui::console_screen(),F::satellite_peer,&ui::Control::field)==ui::console_screen().end()&&
          std::ranges::find(ui::console_screen(),F::satellite_radius,&ui::Control::field)==ui::console_screen().end()&&
          std::ranges::find(ui::console_screen(),F::satellite_rx_radius,&ui::Control::field)==ui::console_screen().end(),
          "inline map retained station or radius controls");
    const auto expanded=[&](F field)->const ui::Control& {
        auto c=std::ranges::find(overlay->controls,field,&ui::Control::field);
        check(c!=overlay->controls.end(),"missing expanded control");
        return *c;
    };
    const auto apply_site=std::ranges::find(overlay->controls,C::satellite_apply_tx,&ui::Control::command);
    check(apply_site!=overlay->controls.end(),"Missing Self apply");
    app.edit(expanded(F::satellite_latitude),"40");
    app.edit(expanded(F::satellite_longitude),"-105");
    check(app.control(*apply_site).enabled,"Self coordinate draft cannot be applied");
    check(std::abs(std::stod(app.field(F::satellite_altitude).text)-terrain_height_m(40,-105))<.006,
          "full map coordinate edit did not update the height field");
    app.edit(expanded(F::satellite_altitude),"1024.25");
    app.activate(*apply_site);
    check(app.field(F::satellite_altitude).text=="1024.25","full map rejected height override");
    const auto& station_lat_ctrl=expanded(F::satellite_latitude);
    const auto& station_lon_ctrl=expanded(F::satellite_longitude);
    const auto& station_height_ctrl=expanded(F::satellite_altitude);
    const auto& radius=expanded(F::satellite_radius);
    const auto& rx_radius=expanded(F::satellite_rx_radius);
    const auto& full_pick_tx=std::ranges::find(overlay->controls,C::satellite_pick_tx,&ui::Control::command);
    check(full_pick_tx!=overlay->controls.end()&&app.control(*full_pick_tx).enabled,
          "full map lost TX placement");
    app.activate(*full_pick_tx);
    app.bitmap_pointer(*map,200,100,1200,640,true,app.bitmap(*map,1200).revision,false,false,false);
    const auto point=satellite_site(200,100,1200,640,true).value();
    const auto placed_lat=app.field(F::satellite_latitude).text;
    const auto placed_lon=app.field(F::satellite_longitude).text;
    const auto placed_height=app.field(F::satellite_altitude).text;
    check(std::abs(std::stod(placed_height)-terrain_height_m(point.latitude_deg,point.longitude_deg))<.006&&
          app.field(F::satellite_radius).selected=="5",
          "full map pick reused the previous station height or radius");
    for(auto next:{"10","25","50","100","250","500","5"}) {
        app.bitmap_pointer(*map,201,101,1200,640,true,app.bitmap(*map,1200).revision,false,false,true);
        check(app.field(F::satellite_radius).selected==next&&app.field(F::satellite_latitude).text==placed_lat&&
              app.field(F::satellite_longitude).text==placed_lon&&app.field(F::satellite_altitude).text==placed_height,
              "full map radius click changed center or skipped a radius");
    }
    app.select(radius,"250");
    const auto pick_rx=std::ranges::find(overlay->controls,C::satellite_pick_rx,&ui::Control::command);
    const auto apply_rx=std::ranges::find(overlay->controls,C::satellite_apply_rx,&ui::Control::command);
    check(pick_rx!=overlay->controls.end()&&apply_rx!=overlay->controls.end(),"full map lost reception controls");
    app.activate(*pick_rx);
    app.bitmap_pointer(*map,615,320,1200,640,true,app.bitmap(*map,1200).revision,false,false,false);
    app.select(rx_radius,"100");
    check(app.field(F::satellite_rx_radius).selected=="100","full map lost the reception target");
    const auto center=satellite_site(615,320,1200,640,true).value();
    check(std::abs(std::stod(app.field(F::satellite_rx_longitude).text)-center.longitude_deg)<.001&&
          app.field(F::satellite_latitude).text==placed_lat&&app.field(F::satellite_longitude).text==placed_lon&&
          app.field(F::satellite_radius).selected=="250","wrong full map RX coordinates");
    app.select(*city,"Austin TX");
    app.select(*peer,"London");
    check(std::abs(std::stod(app.field(F::satellite_altitude).text)-terrain_height_m(30.2672,-97.7431))<.006,
          "city height missing or replaced by destination");
    check(std::abs(std::stod(app.field(F::satellite_latitude).text)-30.2672)<.001&&
          app.field(F::satellite_peer).selected=="London","place selection failed");
    for(auto id:{F::satellite_latitude,F::satellite_longitude,F::satellite_altitude,
                 F::satellite_rx_latitude,F::satellite_rx_longitude})
        check(std::ranges::find(ui::console_screen(),id,&ui::Control::field)==ui::console_screen().end()&&
              app.control(expanded(id)).visible&&app.control(expanded(id)).enabled,
              "Matrix coordinates must be editable only on the full map");
    app.edit(station_lat_ctrl,"91");
    app.activate(*apply_site);
    check(!app.field(F::satellite_tx_status).text.empty()&&app.field(F::satellite_place).selected=="Austin TX",
          "Invalid station coordinates silently replaced a preset");
    app.edit(station_lat_ctrl,"31.125");
    app.edit(station_lon_ctrl,"-97.25");
    app.edit(station_height_ctrl,"240.25");
    app.activate(*apply_site);
    check(std::abs(std::stod(app.field(F::satellite_altitude).text)-240.25)<.01,"Map height edit ignored");
    check(std::abs(std::stod(app.field(F::satellite_latitude).text)-31.125)<.001&&
          std::abs(std::stod(app.field(F::satellite_longitude).text)+97.25)<.001&&
          app.field(F::satellite_place).selected=="custom"&&app.field(F::satellite_peer).selected=="London",
          "Matrix full map Self coordinates changed Other or retained a stale preset");
    app.select(*city,"Austin TX");
    check(peer->placement.left==city->placement.left&&
          rx_radius.placement.left==expanded(F::satellite_radius).placement.left&&
          peer->hide_label&&pick_rx<peer&&peer<apply_rx,"Self and Other pickers must align on the full map");
    for(const auto width:{1194,1244,1920}) {
        const auto layout=[&](const ui::Control& c){return app.control_layout(c,width,920,overlay->controls).frame;};
        const auto row=layout(*pick_rx);
        int right=row.x+row.w;
        for(const auto* c:{&*peer,&rx_radius,&expanded(F::satellite_rx_latitude),&expanded(F::satellite_rx_longitude),
                           &*apply_rx,&expanded(F::satellite_rx_status)}) {
            const auto r=layout(*c);
            check(r.y==row.y&&r.x>=right&&r.w>0&&r.x+r.w<=width&&r.y+r.h<=layout(*map).y,
                  "expanded RX controls overlap or leave the row above the map");
            right=r.x+r.w;
        }
    }
    auto offered=[&](F field,std::string_view name) {
        const auto& options=app.field(field).options;
        return std::ranges::find(options,name,&ui::Option::id)!=options.end();
    };
    const auto lat=app.field(F::satellite_latitude).text,lon=app.field(F::satellite_longitude).text;
    app.select(radius,"250");
    const auto& full_projection=expanded(F::satellite_projection);
    const auto& full_rotate=expanded(F::satellite_rotation);
    app.select(full_projection,"globe");
    app.select(full_projection,"flat");
    app.select(full_projection,"globe");
    check(app.bitmap(*map,800).pannable&&std::ranges::none_of(overlay->controls,[](const auto& c) {
        return c.label=="Altitude exaggeration";
    }),"full map retained the removed altitude exaggeration control");
    const auto prior_rotation=app.bitmap(*map,800).revision;
    app.select(full_rotate,"east");app.select(full_rotate,"east");
    check(app.bitmap(*map,800).revision>=prior_rotation+2,"repeated rotation did not turn globe");
    const auto before_drag=app.bitmap(*map,801).revision;
    app.bitmap_pointer(*map,400,200,801,401,false,before_drag,false,true);
    app.bitmap_pointer(*map,480,228,801,401,true,before_drag,false,true);
    const auto after_drag=app.bitmap(*map,801).revision;
    check(after_drag>before_drag&&app.field(F::satellite_latitude).text==lat&&
          app.field(F::satellite_longitude).text==lon&&app.field(F::satellite_radius).selected=="250",
          "full map globe drag edited station or radius");
    app.bitmap_pointer(*map,400,200,801,401,true,before_drag,false,false,true);
    check(app.field(F::satellite_longitude).text==lon,"pre-rotation frame moved station");
    app.select(full_projection,"flat");
    app.bitmap_pointer(*map,300,110,800,400,true,before_drag,false,false,true);
    check(app.field(F::satellite_latitude).text==lat,"stale full map frame changed station");
    const auto& orbit=expanded(F::satellite_orbit);
    check(app.field(orbit.field).selected=="leo","expanded map lost default orbit");
    app.select(orbit,"geo");
    check(app.field(F::satellite_list).records.size()==1&&
          app.field(F::satellite_list).records.front().id=="mode-2"&&
          app.field(F::satellite_list).records.front().cells.size()>2&&
          app.field(F::satellite_list).records.front().cells[2].text.starts_with("Select for attended use"),
          "GEO map preview activated QO-100");
    app.select(orbit,"leo");
    check(app.field(F::satellite_orbit).selected=="leo"&&app.field(F::satellite_list).records.size()>1,
          "expanded map did not restore LEO");
    const auto& filter=expanded(F::satellite_place_filter);
    check(filter.kind==ui::Kind::text&&!filter.read_only&&filter.byte_limit==128,"city filter input");
    app.edit(filter,"  ONTario   waterl");
    check(app.field(F::satellite_matches).text.starts_with("1 match ")&&
          offered(F::satellite_place,"Waterloo")&&offered(F::satellite_peer,"Waterloo")&&
          !offered(F::satellite_place,"Sydney")&&app.overlay()==overlay,"worldwide city search failed");
    app.edit(filter,"SAO pAu");
    check(offered(F::satellite_peer,"São Paulo")&&!offered(F::satellite_peer,"Waterloo"),
          "city search lost accented names or left a stale option");
    app.edit(filter,"NoSuchLocation");
    check(app.field(F::satellite_matches).text.starts_with("0 matches")&&
          app.field(F::satellite_place).selected=="Austin TX"&&offered(F::satellite_place,"Austin TX")&&
          app.field(F::satellite_peer).selected=="London"&&offered(F::satellite_peer,"London"),
          "empty filter result dropped an endpoint");
    app.edit(filter,"");
    app.select(expanded(F::satellite_area),"North America");
    app.select(expanded(F::satellite_country),"United States");
    app.select(expanded(F::satellite_region),"Virginia");
    app.edit(filter,"winch");
    check(!offered(F::satellite_place,"Purcellville VA")&&offered(F::satellite_peer,"Winchester VA"),
          "filter did not narrow the state");
    app.edit(filter,"Cedar Park");
    check(!offered(F::satellite_peer,"Cedar Park TX"),"filter escaped the selected state");
    app.edit(filter,"");
    check(offered(F::satellite_place,"Purcellville VA")&&offered(F::satellite_peer,"Winchester VA")&&
          !offered(F::satellite_place,"Cedar Park TX")&&!offered(F::satellite_country,"United Kingdom")&&
          app.field(F::satellite_place).selected=="Austin TX"&&app.field(F::satellite_peer).selected=="London",
          "browsing a state changed an endpoint or leaked another state");
    app.select(*city,"Purcellville VA");
    app.select(expanded(F::satellite_country),"Canada");
    check(app.field(F::satellite_region).selected=="all"&&offered(F::satellite_place,"Purcellville VA")&&
          !offered(F::satellite_place,"Austin TX"),"country switch lost the station or retained a stale city");
    app.select(expanded(F::satellite_region),"Ontario");
    app.select(*peer,"Waterloo");
    app.select(expanded(F::satellite_area),"quick");
    check(app.field(F::satellite_peer).selected=="Waterloo"&&offered(F::satellite_peer,"Waterloo")&&
          std::abs(std::stod(app.field(F::satellite_latitude).text)-39.1368)<.001&&
          offered(F::satellite_place,"Sydney")&&!offered(F::satellite_peer,"Toronto"),
          "quick picks lost independent endpoints");
    app.edit(expanded(F::satellite_rx_latitude),"91");
    app.edit(expanded(F::satellite_rx_longitude),"-179.99");
    app.activate(*apply_rx);
    check(app.field(F::satellite_peer).selected=="Waterloo"&&
          app.field(F::satellite_rx_status).text.find("latitude")!=std::string::npos,
          "invalid RX coordinates changed the destination");
    app.edit(expanded(F::satellite_rx_latitude),"35.25");
    app.activate(*apply_rx);
    check(app.field(F::satellite_peer).selected=="map"&&
          app.field(F::satellite_rx_status).text.find("-179.99")!=std::string::npos,
          "Apply RX missed valid coordinates");
    app.select(*peer,"nearby");
    check(app.field(F::satellite_rx_radius).selected=="0"&&app.field(F::satellite_rx_latitude).text.empty(),
          "default destination retained an RX constraint");
    const auto revision=app.bitmap(*map,1200).revision;
    app.bitmap_pointer(*map,620,327,1200,640,true,revision,false,false,true);
    check(app.field(F::satellite_latitude).text!=lat&&app.overlay()==overlay,"expanded map did not set site");
    check(app.field(F::satellite_radius).selected=="5","new station did not reset radius");
    app.bitmap_pointer(*map,619,327,1200,640,true,app.bitmap(*map,1200).revision,false,false,true);
    check(app.field(F::satellite_radius).selected=="10","expanded map did not cycle radius");
    const auto after=app.field(F::satellite_latitude).text;
    app.bitmap_pointer(*map,460,430,1200,640,true,revision,false,false,true);
    check(app.field(F::satellite_latitude).text==after,"expanded map accepted stale click");
    app.edit(station_lat_ctrl,"-78.5");
    check(app.field(F::satellite_latitude).text=="-78.5","map draft missing");
    app.activate(*back);
    check(!app.overlay()&&app.field(F::satellite_latitude).text==after,
          "Back left a hidden station change for Apply radio");
    app.activate(map_button);
    check(app.overlay_key({ui::Key::escape})&&!app.overlay(),"Escape did not restore panel");

    for(auto f:{F::matrix_message_text,F::matrix_signals,F::matrix_signal_detail,F::matrix_source,F::matrix_security})
        check(app.control(control(f)).visible,"missing inline transfer or setup control");
    auto waterfall=std::ranges::find_if(ui::console_screen(),[](const auto& c) {
        return c.page==P::matrix_satellite&&c.bitmap==ui::Bitmap::matrix_waterfall;
    });
    check(waterfall!=ui::console_screen().end()&&app.control(*waterfall).visible,"missing inline waterfall");
    const auto& schedule=action(C::satellite_schedule);
    check(app.control(schedule).visible&&!app.control(schedule).enabled&&app.control(schedule).label=="Schedule TX",
          "live pass scheduling should be visible and disarmed in simulation");
    const auto& survey=action(C::satellite_listen);
    check(app.control(survey).visible&&app.control(survey).enabled&&app.control(survey).label=="Stop listening"&&
          app.field(F::satellite_operation).selected=="listen"&&app.control(control(F::satellite_speed)).enabled,"missing passive simulation controls");
    const auto& speed_options=app.field(F::satellite_speed).options;
    check(speed_options.size()==4&&speed_options[0].id=="1"&&speed_options[1].id=="10"&&
          speed_options[2].id=="100"&&speed_options[3].id=="1000","unexpected speeds");
    check(std::ranges::none_of(ui::console_screen(),[](const auto& c) {
        return c.page==P::matrix_satellite&&c.label=="High pass";
    }),"obsolete High pass dropdown remains on the Matrix satellite page");
    for(const auto& r:app.field(F::satellite_list).records) {
        if(!r.enabled)continue;
        check(r.cells.size()==5&&r.cells.back().text.starts_with("FT "),"missing FT rating");
        const auto& text=r.cells[3].text;
        const auto& mode=catalog()[std::stoul(r.id.substr(5))];
        const auto expected=mode.matrix_receive_only()?"RX only":mode.matrix_fm()?"FM · 10b ":"10b ";
        check(text.find("High ")!=std::string::npos&&text.find(expected)!=std::string::npos,
              "incomplete prediction row");
    }
    app.select(control(F::satellite_speed),"1000");
    // Accelerated maps can advance faster than the normal presentation
    // cadence. A new revision must be offered to the adapter on the same
    // poll, otherwise clicks on its still-displayed frame will be rejected.
    auto prior=app.bitmap(*bitmap,800).revision;
    unsigned changes=0;
    for(int i=0;i<9;++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(42));
        const bool present=app.tick();
        const auto current=app.bitmap(*bitmap,800).revision;
        if(current!=prior) {
            check(present,"new simulation map hidden behind presentation throttle");
            ++changes;prior=current;
        }
    }
    check(changes>0,"no playback frames received");
    app.scroll(control(F::satellite_history),0,false);
    check(app.bitmap(*bitmap,800).caption.starts_with("Map history"),"inline history did not seek");
    app.activate(map_button);
    overlay=app.overlay();
    const auto& slider=expanded(F::satellite_history);
    check(slider.horizontal_scrollbar&&app.control(slider).enabled&&
          app.field(F::satellite_history).scroll.position==0,"expanded history did not share cursor");
    app.select(expanded(F::satellite_projection),"globe");
    app.select(expanded(F::satellite_rotation),"west");
    check(app.field(F::satellite_history).scroll.position==0&&app.field(F::satellite_operation).selected=="listen"&&
          std::ranges::none_of(overlay->controls,[](const auto& c) {return c.label=="Altitude exaggeration";}),
          "camera movement or obsolete altitude control interrupted the map");
    app.scroll(slider,app.field(F::satellite_history).scroll.maximum,false);
    check(app.bitmap(*bitmap,800).caption.starts_with("Preview")&&
          app.field(F::satellite_operation).selected=="listen","expanded globe did not preview while listening");
    const auto follow=std::ranges::find(overlay->controls,C::satellite_follow,&ui::Control::command);
    check(follow!=overlay->controls.end()&&app.control(*follow).enabled,"missing expanded Follow receiver");
    app.activate(*follow);
    check(app.overlay_key({ui::Key::escape})&&app.bitmap(*bitmap,800).caption.starts_with("Following latest"),
          "expanded map did not return inline map to latest");
    check(app.field(F::satellite_operation).selected=="listen"&&
          app.field(F::satellite_status).text.find("1000×")!=std::string::npos&&
          app.control(survey).label=="Stop listening","passive simulation failed to start");
    const auto& intensive=control(F::satellite_ft_intensive,P::console);
    const bool gpu=app.field(F::matrix_gpu).checked;
    check(intensive.persistent&&intensive.slot==ui::Slot::ft_intensive&&
          app.control(intensive).visible&&app.control(intensive).enabled&&
          app.control(intensive).label=="FT4/FT8 Intensive"&&!app.field(intensive.field).checked,
          "missing optional Matrix satellite intensive search checkbox");
    app.toggle(intensive,true);
    check(app.field(intensive.field).checked&&app.field(F::matrix_gpu).checked==gpu&&
          app.control(survey).label=="Stop listening"&&app.field(F::satellite_history).scroll.maximum>0,
          "intensive FT search changed Matrix GPU or restarted satellite reception");
    app.toggle(intensive,false);
    check(!app.field(intensive.field).checked&&app.field(F::matrix_gpu).checked==gpu,
          "intensive FT search did not turn off independently");
    app.activate(survey);
    check(app.field(F::satellite_operation).selected=="preview"&&
          app.control(survey).label=="Listen only","passive simulation failed to stop");
    // The moving history tests above need a running clock. Compare noise
    // and gain at one geometry, independent of GUI refresh costs.
    budget_time=SatellitePanel::now();
    app.select(control(F::satellite_speed),"10");
    for(auto cmd:{C::matrix_attach_file,C::matrix_save_file,C::matrix_run_operation,C::matrix_cancel})
        check(app.control(action(cmd)).visible,"missing inline transfer action");
    const auto& noise=action(C::matrix_transmit_noise);
    check(app.control(noise).visible&&!app.control(noise).enabled&&app.control(noise).label=="Transmit noise",
          "missing noise control or playback allowed in simulation");
    check(!app.enabled(C::matrix_attach_file),"file attachment bypassed private mode");
    check(app.control(control(F::satellite_status)).visible&&!app.control(control(F::satellite_import,P::predictions_files)).visible&&
          !app.control(control(F::satellite_directory,P::predictions_files)).visible&&
          !app.control(control(F::satellite_relay_status)).visible,"changing orbit or listening replaced the pass view");
    app.edit(control(F::satellite_import,P::predictions_files),"hidden edit");
    check(app.field(F::satellite_import).text.empty(),"hidden import accepted edit");
    app.activate(action(C::satellite_show_model));
    check(app.control(control(F::satellite_relay_status)).visible&&
          !app.control(control(F::satellite_import,P::predictions_files)).visible&&
          !app.control(control(F::satellite_status)).visible&&
          app.control(action(C::satellite_show_model)).label=="[Relay model]",
          "relay subtab did not isolate its controls");
    for(auto f:{F::satellite_relay_gain,F::satellite_relay_noise,F::satellite_relay_output,F::satellite_relay_load,
                      F::satellite_ft_uplink,F::satellite_orbit_scenario,F::satellite_shared_cn0})
        check(app.control(control(f)).visible&&app.control(control(f)).enabled&&
              !app.field(f).options.empty(),"missing independent relay choice");
    for(auto f:{F::satellite_qo_reference,F::satellite_qo_tx_gain,F::satellite_qo_rx_gain})
        check(!app.control(control(f)).visible,"microwave controls obscured LEO shared waveform choice");
    check(app.field(F::satellite_shared_cn0).selected=="auto","shared waveform is not opt-in");
    app.select(control(F::satellite_shared_cn0),"35");
    check(app.field(F::satellite_shared_cn0).selected=="35","shared waveform application route failed");
    app.select(control(F::satellite_shared_cn0),"auto");
    check(app.field(F::satellite_relay_gaps).selected=="auto","relay gaps are not automatic");
    app.select(control(F::satellite_relay_gaps),"10");
    check(app.field(F::satellite_relay_gaps).selected=="10","relay gap application route failed");
    app.select(control(F::satellite_relay_gaps),"auto");
    check(app.field(F::satellite_relay_gain).selected=="0"&&
          app.field(F::satellite_relay_noise).selected=="0"&&
          app.field(F::satellite_relay_output).selected=="100"&&
          app.field(F::satellite_relay_load).selected=="auto"&&
          app.field(F::satellite_ft_uplink).selected=="mixed"&&
          app.field(F::satellite_orbit_scenario).selected=="standard","non-neutral relay defaults");
    for(const auto& [field,value]:{std::pair{F::satellite_ft_uplink,"fixed"},
          {F::satellite_ft_uplink,"stepped"},{F::satellite_ft_uplink,"compensated"},{F::satellite_ft_uplink,"mixed"},
          {F::satellite_orbit_scenario,"early"},{F::satellite_orbit_scenario,"late"},
          {F::satellite_orbit_scenario,"exact"},{F::satellite_orbit_scenario,"standard"}}) {
        app.select(control(field),value);
        check(app.field(field).selected==value,"simulation comparison control not routed");
    }
    app.activate(action(C::satellite_show_pass));
    check(!app.control(control(F::satellite_relay_status)).visible&&
          !app.control(control(F::satellite_relay_gain)).visible&&
          app.control(control(F::satellite_shared_cn0)).visible&&
          app.control(control(F::satellite_indoor_loss)).visible&&
          app.control(control(F::satellite_relay_gaps)).visible,"wrong controls in Pass");
    check(std::ranges::none_of(ui::console_screen(),[](const auto& c) {
        return c.page==P::matrix_satellite&&(c.field==F::matrix_message_bits||c.command==C::matrix_use_bits_draft);
    }),"binary editor exposed");
    app.select_page(P::console);
    app.select(control(F::matrix_radio_fsk_unit,P::console),"w");
    app.edit(control(F::matrix_radio_fsk,P::console),"17");
    check(app.field(F::matrix_radio_fsk).text=="17"&&app.field(F::matrix_radio_fsk_unit).selected=="w",
          "non-default Console power fixture not set");
    app.edit(control(F::matrix_message_bits,P::console),"0101010101");
    check(app.field(F::matrix_editor_mode).selected=="bits","Console bit fixture not selected");
    // Snapshot the actual Console. Track Matrix can replace these values
    // on entry whenever any enabled relay is already in view.
    const auto old=app.field(F::matrix_link_rf_shift).text;
    const auto old_loss=std::stod(app.field(F::matrix_link_loss).text);
    const auto old_power=app.field(F::matrix_radio_fsk).text;
    const auto old_unit=app.field(F::matrix_radio_fsk_unit).selected;
    const auto old_margin=app.field(F::matrix_link_reserve).text;
    app.select_page(P::matrix_satellite);
    check(!app.control(action(C::matrix_run_operation)).enabled,"raw bit draft can run from Satellite");
    app.edit(control(F::matrix_message_text),"Orbital test 2");
    check(app.field(F::matrix_message_text).text=="Orbital test 2"&&
          app.field(F::matrix_editor_mode).selected=="text","satellite draft inaccessible");
    auto& list=control(F::satellite_list);
    app.select(list,"mode-0");
    check(mode_row(app.field(F::satellite_list).records,0).cells[1].text.find("OFF")!=std::string::npos,"list click ignored");
    check(app.field(F::satellite_health).selected=="typical"&&app.field(F::satellite_health).options.size()==3,
          "missing independent spacecraft scenarios");
    app.select(control(F::satellite_health),"stressed");
    check(app.field(F::satellite_health).selected=="stressed","spacecraft scenario change failed");
    app.select(control(F::satellite_health),"reference");
    check(app.control(control(F::satellite_orbit)).visible&&app.control(control(F::satellite_orbit)).enabled&&
          app.field(F::satellite_orbit).selected=="leo","missing default orbit choice");
    check(app.control(control(F::satellite_bands)).visible&&app.control(control(F::satellite_bands)).enabled&&
          app.field(F::satellite_bands).selected=="amateur"&&app.field(F::satellite_bands).options.size()==3,
          "missing satellite frequency range");
    for(const auto& option:app.field(F::satellite_bands).options)
        check(option.label.find("7100")==std::string::npos,"radio-specific frequency range label");
    check(app.field(F::satellite_ft4_callers).selected=="mixed"&&
          app.field(F::satellite_ft4_callers).options.size()==5&&
          app.control(control(F::satellite_ft4_callers)).enabled,"missing FT4 caller scenarios");
    for(const auto id:{"four_watts","strong","field","reference","mixed"}) {
        app.select(control(F::satellite_ft4_callers),id);
        check(app.field(F::satellite_ft4_callers).selected==id&&
              app.field(F::satellite_health).selected=="reference"&&
              app.field(F::satellite_power).selected=="auto","caller level changed spacecraft or local power");
    }
    check(control(F::transceiver_gain,P::console).kind==ui::Kind::choice&&
          app.field(F::transceiver_gain).selected=="auto"&&
          std::ranges::any_of(app.field(F::transceiver_gain).options,[](const auto& option) {
              return option.id=="auto"&&option.label=="Auto";
          }),"missing automatic station antenna gain");
    for(auto f:{F::satellite_power,F::satellite_margin,F::satellite_noise,F::satellite_courtesy})
        check(control(f).kind==ui::Kind::choice&&!app.field(f).options.empty(),"missing satellite dropdown");
    check(app.field(F::satellite_gain).selected=="auto"&&app.field(F::satellite_power).selected=="auto"&&
          app.field(F::satellite_margin).selected=="3"&&app.field(F::satellite_noise).selected=="typical",
          "wrong satellite link defaults");
    const auto& courtesy=app.field(F::satellite_courtesy);
    check(courtesy.selected=="avoid"&&courtesy.options.size()==5&&
          courtesy.options.front().id=="avoid"&&courtesy.options.front().label=="Auto (Avoid Fragile)"&&
          std::ranges::find(courtesy.options,"auto",&ui::Option::id)!=courtesy.options.end(),
          "missing Avoid Fragile default or historical average-power presets");
    app.edit(F::matrix_fec_channel,"01");
    app.select(control(F::satellite_target),"mode-0");
    // Two verticals at culmination can lose the public waveform entirely.
    // Keep the default TX and give the noise comparison a directional RX.
    app.select(control(F::satellite_peer_gain),"6");
    check(app.field(F::satellite_peer_gain).selected=="6"&&app.field(F::satellite_gain).selected=="auto",
          "could not separate the directional receiver from the vertical transmitter");
    const auto elements=builtin_elements().at(44909);
    app.select(control(F::transceiver_radio,P::console),"manual");
    // The simulator may have progressed well beyond wall UTC by now.
    const auto& times=app.field(F::satellite_utc).text;
    int year,month,day,hour,minute,second;
    const auto at=times.find("Sim ");
    check(at!=std::string::npos&&std::sscanf(times.c_str()+at,"Sim %d-%d-%d %d:%d:%d",
        &year,&month,&day,&hour,&minute,&second)==6,"missing processed time");
    const auto instant=std::chrono::sys_days{std::chrono::year{year}/month/day}+
        std::chrono::hours{hour}+std::chrono::minutes{minute}+std::chrono::seconds{second};
    const Site station{std::stod(app.field(F::satellite_latitude).text),std::stod(app.field(F::satellite_longitude).text)};
    const auto local=instant.time_since_epoch().count();
    const auto above=Orbit(elements.line1,elements.line2).at(local-satellite::station_clock(station,local).offset_seconds,{});
    app.edit(F::satellite_latitude,std::to_string(above->latitude_deg));
    app.edit(F::satellite_longitude,std::to_string(above->longitude_deg));
    app.activate(C::satellite_set_site);
    app.select(control(F::satellite_operation),"track");
    const auto carrier=app.field(F::matrix_link_carrier).text;
    check(carrier!="Auto"&&std::stod(carrier)==145969000.,"no nominal channel: "+carrier+" "+app.field(F::satellite_status).text);
    check(app.field(F::matrix_link_spread).selected=="hf-best","wrong spread");
    check(std::stod(app.field(F::matrix_radio_fsk).text)==50&&app.field(F::matrix_radio_fsk_unit).selected=="w"&&
          std::stod(app.field(F::matrix_link_loss).text)!=old_loss&&std::stod(app.field(F::matrix_link_reserve).text)==3,
          "satellite defaults not transferred to Matrix");
    const double sat_loss=std::stod(app.field(F::matrix_link_loss).text);
    app.select(control(F::satellite_noise),"noisy");
    check(std::stod(app.field(F::matrix_link_loss).text)>sat_loss&&
          app.field(F::satellite_status).text.find("local 1788 K")!=std::string::npos,
          "ground noise setting did not reach the Matrix plan and temperature readout");
    app.select(control(F::satellite_noise),"quiet");
    check(std::stod(app.field(F::matrix_link_loss).text)<=sat_loss&&
          app.field(F::satellite_status).text.find("local 800 K")!=std::string::npos,
          "quiet ground noise setting did not update the plan");
    app.select(control(F::satellite_noise),"typical");
    app.select(control(F::transceiver_gain,P::console),"3");
    app.select(control(F::transceiver_gain,P::console),"6");
    app.select(control(F::satellite_margin),"9");
    app.select(control(F::satellite_power),"4");
    check(std::stod(app.field(F::matrix_link_loss).text)<sat_loss&&
          std::stod(app.field(F::matrix_link_reserve).text)==9&&std::stod(app.field(F::matrix_radio_fsk).text)==4,
          "gain credited repeatedly or changed budget not applied");
    app.select(control(F::satellite_power),"2000");
    check(app.field(F::satellite_power).selected=="4","unknown TX power accepted");
    check(app.field(F::matrix_fec_channel).text=="01","FEC channel spelling changed");
    app.select_page(P::console);
    check(app.control(control(F::transceiver_rf_shift,P::console)).enabled,"shift remained locked");
    for(auto f:{F::matrix_link_loss,F::matrix_radio_fsk,F::matrix_radio_fsk_unit,F::matrix_link_reserve})
        check(app.control(control(f,P::console)).enabled,"satellite budget remained locked");
    check(app.field(F::matrix_link_rf_shift).text==old,"operator shift not restored");
    check(std::stod(app.field(F::matrix_link_loss).text)==old_loss&&app.field(F::matrix_radio_fsk).text==old_power&&
          app.field(F::matrix_radio_fsk_unit).selected==old_unit&&app.field(F::matrix_link_reserve).text==old_margin,
          "operator budget not restored");
    app.select_page(P::matrix_satellite);
    check(app.field(F::satellite_operation).selected=="track","return did not resume Matrix tracking");
    check(app.field(F::satellite_margin).selected=="9"&&std::stod(app.field(F::matrix_link_reserve).text)==9,
          "return to satellite tracking replaced the operator's selected margin");
    app.close();
}
}
void scheduled_poll_clock() {
    using matrix_ui::scheduled_poll_interval_missed;
    check(matrix_ui::scheduled_preparation_seconds(false)==10.&&
          matrix_ui::scheduled_preparation_seconds(true)==0.,
          "scheduled hardware preparation lost its bounded physical lead");
    using namespace std::chrono;
    const auto plan=datapump::matrix::UtcTime{seconds(1798715523)};
    check(matrix_ui::scheduled_data_start_text(plan,plan+milliseconds(4163))==
          "Window opens 2026-12-31 11:12:03.000 UTC · Audio DATA committed 2026-12-31 11:12:07.163 UTC · delay +4.163 s",
          "scheduled playback receipt lost the actual audio opening or its delay");
    const auto midnight=datapump::matrix::UtcTime{sys_days{year{2027}/January/1}};
    check(matrix_ui::scheduled_data_start_text(midnight-milliseconds(100),midnight+milliseconds(25))==
          "Window opens 2026-12-31 23:59:59.900 UTC · Audio DATA committed 2027-01-01 00:00:00.025 UTC · delay +0.125 s",
          "scheduled playback receipt lost its date across midnight");
    check(!scheduled_poll_interval_missed(false,105.0,100.0),
          "physical five-second poll boundary was rejected");
    check(scheduled_poll_interval_missed(false,105.001,100.0),
          "physical scheduler stall did not remain guarded");
    check(!scheduled_poll_interval_missed(true,10000.0,100.0),
          "virtual acceleration was mistaken for a physical scheduler stall");
}

int main(int argc,char** argv) {
    try {
        const std::string_view group=argc==2?argv[1]:"";
        const bool all=argc==1;
        if(!all&&group!="--fm"&&group!="--radio"&&group!="--passes"&&group!="--maps"&&group!="--application")
            throw std::invalid_argument("Unknown satellite panel test group");
        if(all||group=="--radio") {
            wide_if_tracking();
            // Mirror Application's normal station_hardware clock wrapper
            // without opening audio, enumerating USB, or enabling a split.
            SatelliteHardware desktop;
            desktop.satellite_clock=[] {return virtual_radio::utc_now();};
            desktop.elapsed_clock=[] {return std::chrono::steady_clock::now();};
            const auto owns_mixer=[](SatelliteHardware hardware) {
                std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
                SatellitePanel panel(fields,std::move(hardware));
                return SatellitePanelTestAccess::native_mixer(panel);
            };
            check(owns_mixer({})&&owns_mixer(desktop),
                  "desktop station clock disabled native IC-7100 drive");
            desktop.native_mixer=true;
            auto injected=desktop;
            injected.playback=[](const Ic7100Usb&){return Ic7100Playback{};};
            check(!owns_mixer(injected),"injected playback granted native mixer access");
            injected=desktop;
            injected.discover=[](std::string_view,std::string_view){return Ic7100Usb{};};
            check(!owns_mixer(injected),"injected discovery granted native mixer access");
            desktop.monitor=std::make_shared<Monitor>();
            check(!owns_mixer(desktop),"injected monitor granted native mixer access");
            receive_pass_boundary();
            transmit_quiet_clock();
            plan_rollover();power_menu();tuning_scale();virtual_relay_tuning();receiver_controls();courtesy();ao7_paired_schedule();scheduled_contact(false,true);console_power_handoff();scheduled_poll_clock();
            places();station_height();gnss_station_application();geo_availability();geo_equipment();geo_contact(false);
            geo_contact(true);
        }
        if(all||group=="--passes") {automatic_receive_visibility();scheduled_contact(false);scheduled_contact(true);}
        if(all||group=="--fm")panel_fm_schedule();
        if(all||group=="--maps") {
            moving_globe();model();row_calendar();row_diagnostics();map_coverage_history();global_map_coverage();
            transient_map_coverage();accelerated_map();
        }
        if(all||group=="--application") {
            simulated_reception();relay_hypotheses();listening_forecast();
            satellite_subtabs();application();private_file();saved_height();prediction_events();
        }
        std::cout<<"Satellite panel checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
