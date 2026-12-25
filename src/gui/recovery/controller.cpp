#include "controller.hpp"
#include "outlook.hpp"
#include "../legacy/satellite_map.hpp"
#include "datapump/execution.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/satellite/uplink.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <mutex>
#include <sstream>

namespace datapump::gui::recovery_ui {
namespace {
using F=ui::Field;
using C=ui::Command;
using Tone=ui::TextTone;
constexpr auto index(F f) {return int(f)-int(F::recovery_warning);}
double number(std::string_view s) {
    double x=0;
    auto [end,ec]=std::from_chars(s.data(),s.data()+s.size(),x);
    return ec==std::errc{}&&end==s.data()+s.size()&&std::isfinite(x)?x:0.;
}
bool valid_cq(const std::string& cq) {
    if(!cq.starts_with("CQ ")||cq.size()<11||cq.size()>35||
       cq.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 /")!=cq.npos||
       cq.find(' ',3)!=cq.size()-5)return false;
    const auto grid=cq.substr(cq.size()-4);
    if(grid[0]<'A'||grid[0]>'R'||grid[1]<'A'||grid[1]>'R'||
       grid[2]<'0'||grid[2]>'9'||grid[3]<'0'||grid[3]>'9')return false;
    try {
        return legacy::transmit_samples({.mode=legacy::Mode::ft4},cq)==legacy::ftx_waveform_samples(legacy::Mode::ft4);
    } catch(const std::invalid_argument&) {return false;}
}
}

struct Controller::Impl {
    matrix_ui::SatelliteHardware hardware;
    std::array<ui::FieldState,index(F::recovery_projection)+1> fields;
    ui::FieldState& f(F id) {return fields.at(index(id));}
    const std::string& choice(F id) const {return fields.at(index(id)).selected;}
    bool live() const {return choice(F::recovery_source)=="radio";}
    bool cold() const {
        const auto& id=choice(F::recovery_scenario);
        return id=="cold"||id=="cold_random"||id=="cold_moved"||id=="cold_fixed";
    }
    bool armed() {return f(F::recovery_probe).checked;}
    Bands bands() const {
        const auto& id=choice(F::recovery_range);
        return id=="amateur"?Bands::amateur:id=="extended"?Bands::extended:Bands::microwave;
    }
    legacy_ui::SatelliteMap map;
    Sky sky;
    satellite::Predictions baseline,learned;
    std::uint64_t receiver=0;
    bool saveable=false;
    double last_prediction=0;
    std::string next_passes,progress,receipt;
    void predictions(bool force=false) {
        const double utc=wall_utc(hardware);
        if((!cold()||live())&&(force||std::abs(utc-last_prediction)>60.)) {
            last_prediction=utc;
            next_passes=outlook(sky,targets,learned.radius_miles,utc);
        }
        auto& text=f(F::recovery_predictions).text;
        if(cold()&&!live())
            text="No-orbit simulation · local forecasts use receiver observations only.\n";
        else text=live()?"Local observations · only validated direct beacon corrections change pass geometry.\n":
                         "Simulation · no observations are saved. Forecast below uses the actual station and local orbital files.\n";
        if(live()&&receiver&&baseline.receiver_tag&&receiver!=baseline.receiver_tag)
            text+="Different receiver · previous receiver measurements excluded.\n";
        if(live()&&saveable) {
            text+="New observations ready to save for this station. ";
            if(learned.site!=baseline.site||learned.radius_miles!=baseline.radius_miles)
                text+="Saving also updates the shared site and retires observations from the old site. ";
            if(baseline.receiver_tag&&learned.receiver_tag!=baseline.receiver_tag)
                text+="Different receiver · saving replaces prior receiver history. ";
            text+="\n";
        }
        if(!receipt.empty())text+=receipt+"\n";
        if(!progress.empty())text+=progress+"\n";
        else if(live())text+="Start search to collect FT4 and direct carrier measurements across passes.\n";
        if(!cold()||live())text+=next_passes;
        ++revision;
    }
    void station_site(satellite::Site site,unsigned radius) {
        sky.site=site;
        learned=baseline;
        if(receiver)learned.bind_receiver(receiver);
        if(learned.site!=site||radius!=learned.radius_miles) {
            learned.site=site;learned.radius_miles=radius;
            learned.adjustments.clear();learned.relay_observations.clear();learned.observations.clear();
        }
        sky.adjustments=learned.adjustments;
        saveable=false;receipt.clear();progress.clear();
    }
    void save() {
        try {
            const auto path=satellite::save_prediction_changes(satellite::prediction_directory(),learned,baseline,wall_utc(hardware));
            receipt=path.empty()?"No changes to save.":"Saved to "+satellite::display_prediction_directory()+"/"+path.filename().string();
            saveable=false;
        } catch(const std::exception& e) {receipt="Save failed · "+std::string(e.what());}
        predictions();
    }
    std::optional<unsigned> focus;
    std::vector<unsigned> targets;
    std::vector<SweepRow> rows;
    std::map<int,satellite::Orbit> cold_orbits;
    double simulated_utc=0;
    std::string cq;
    double lo_hz=0,last_map=0;
    bool visible=false,available=false;
    std::uint64_t revision=0;
    // Only one worker touches the serial port, receiver state and aggregate
    // budget. The budget survives a stop, new targets and a new mode.
    Budget station;
    std::mutex mutex;
    std::optional<Report> pending;
    bool finished=false;
    std::string failure;
    execution::Task worker;

    void options(F id,std::string selected,std::vector<ui::Option> items) {
        f(id).options=std::move(items);f(id).selected=std::move(selected);
    }
    void power_options() {
        if(live())options(F::recovery_power,"5",{{"0.5","0.5 W"},{"1","1 W"},{"2","2 W"},{"5","5 W"},
            {"10","10 W"},{"20","20 W"},{"25","25 W"},{"35","35 W"},{"50","50 W"}});
        else options(F::recovery_power,"50",{{"50","50 W"},{"150","150 W"},{"1500","1.5 kW"}});
    }
    Impl(matrix_ui::SatelliteHardware input,bool allow_radio):hardware(std::move(input)) {
        f(F::recovery_warning).text_tone=Tone::caution;
        f(F::recovery_warning).text="Experimental · Each rescue is an untested live situation and may require further development.\nVerify authorization, relay rules, antenna and fixed power. Supervise every probe.";
        options(F::recovery_source,"simulation",{{"simulation","Simulation"}});
        if(allow_radio)f(F::recovery_source).options.push_back({"radio","IC-7100 USB"});
        options(F::recovery_range,"amateur",{{"amateur","Amateur HF/VHF/UHF"},{"extended","HF/VHF/UHF"},{"microwave","Incl. microwave"}});
        options(F::recovery_span,"25",{{"12","±12 km/s"},{"25","±25 km/s"},{"50","±50 km/s"},{"100","±100 km/s"}});
        options(F::recovery_projection,"flat",{{"flat","Map"},{"globe","Globe"}});
        options(F::recovery_duty,"1",{{"0.25","0.25%"},{"0.5","0.5%"},{"1","1%"},{"2","2%"},{"5","5%"}});
        options(F::recovery_scenario,"intermittent",{{"stable","Continuous"},{"displaced","Displaced orbit"},
            {"intermittent","Periodic gaps"},{"random","Random gaps"},{"silent","Silent relay"},
            {"interference","Collision"},{"cold","No orbit"},{"cold_random","No orbit · gaps"},
            {"cold_moved","No orbit · moved"},{"cold_fixed","No orbit · fixed TX"}});
        options(F::recovery_antenna,"omni",{{"omni","Omni"},{"fixed","Fixed beam"},{"random","Random aim"}});
        power_options();
        for(unsigned i=0;i<satellite::catalog().size();++i)
            if(satellite::catalog()[i].name.starts_with("TO-108"))targets.push_back(i);
    }
    bool busy() const {return worker.joinable();}
    Settings settings() {
        auto ordinal=[&](F id) {
            const auto& opts=f(id).options;
            return std::ranges::find(opts,choice(id),&ui::Option::id)-opts.begin();
        };
        Settings result{sky,targets,bands(),live()?Scenario::intermittent:Scenario(ordinal(F::recovery_scenario)),
            Antenna(ordinal(F::recovery_antenna)),
            number(choice(F::recovery_span)),number(choice(F::recovery_power)),number(choice(F::recovery_duty)),
            lo_hz,live(),learned,armed()?cq:std::string{}};
        if(!result.live&&no_orbit(result.scenario)) {
            result.sky.orbits.clear();
            result.sky.adjustments.clear();
            result.seed={};
            result.seed.site=result.sky.site;
            result.seed.radius_miles=learned.radius_miles;
        }
        return result;
    }
    bool can_probe() const {
        return !cq.empty()&&std::ranges::any_of(targets,[&](auto i){return probe_allowed(i,bands());});
    }
    void project_map() {
        if(cold()&&!live())map.projection(choice(F::recovery_projection)=="globe",sky.site,cold_orbits,{});
        else map.projection(choice(F::recovery_projection)=="globe",sky.site,sky.orbits,sky.adjustments);
    }
    std::string problem() {
        if(!available)return "Waiting for the previous modem to release the station.";
        if(targets.empty())return "Select a target in the list or on the map.";
        if(armed()&&!can_probe())return "Set your callsign and grid in Legacy Templates and select a probe-capable relay.";
        if(live())for(auto i:targets) {
            const auto& m=satellite::catalog()[i];
            if(m.geostationary()) {
                auto w=window(i,bands(),number(choice(F::recovery_span)));
                if(lo_hz<=0||w.low_hz-lo_hz<1500.||w.high_hz-lo_hz>=1e9)
                    return "Set a low-side receive LO in Legacy Satellite for the QO-100 converter.";
            }
            if(armed()&&probe_allowed(i,bands())&&number(choice(F::recovery_power))>satellite::ic7100_power_scale_watts(m.uplink_hz))
                return "Reduce fixed TX power for "+std::string(m.name)+" or deselect this target.";
        }
        return {};
    }
    void controls() {
        const bool edit=!busy();
        for(auto id:{F::recovery_range,F::recovery_source,F::recovery_span,F::recovery_power,
                     F::recovery_duty,F::recovery_targets})f(id).enabled=edit;
        for(auto id:{F::recovery_antenna,F::recovery_scenario})f(id).enabled=edit&&!live();
        f(F::recovery_probe).enabled=edit?can_probe():armed();
        ++revision;
    }
    void preview(bool clear=true) {
        controls();
        const auto issue=problem();
        auto& status=f(F::recovery_status);
        status.text_tone=issue.empty()&&!armed()?Tone::data:Tone::caution;
        status.text=live()?"IC-7100 USB · ":"Simulation · ";
        status.text+=armed()?"Single CQ probes enabled · shared duty\n":"Receive only\n";
        if(!issue.empty())status.text+=issue+"\n";
        if(!live())status.text+=cold()?"Synthetic no-orbit search · only RF band, site and clock are provided.\n":
                                          "Synthetic pass arcs · fixed power is remote EIRP.\n";
        if(!can_probe())status.text+=cq.empty()?"For probes, set callsign and grid in Legacy → Templates.\n":"No probe-capable target selected.\n";
        status.text+="Search continues outside predicted passes.";
        if(clear) {
            if(cold()&&!live()&&!cold_orbits.empty()) {
                // Invalidate the old pins before sampling tracks from
                // the now-empty orbit set. The projection hasn't changed.
                cold_orbits.clear();simulated_utc=0.;
                redraw(true);
            }
            progress.clear();
            predictions(true);
            const Report r(settings());
            rows=r.rows;f(F::recovery_survey).text=r.survey();
            f(F::recovery_results).text="No evidence yet. A decode alone cannot identify the relay.";
        }
    }
    void redraw(bool force) {
        const bool cold_sim=cold()&&!live();
        const double t=cold_sim?simulated_utc:wall_utc(hardware);
        if(!force&&std::abs(last_map-t)<3.)return;
        last_map=t;
        if(force)map.invalidate();
        std::vector<legacy_ui::SatelliteMap::Location> locations;
        auto& records=f(F::recovery_targets).records;
        records.clear();
        for(unsigned i=0;i<satellite::catalog().size();++i) {
            if(!eligible(i,bands())||(cold_sim&&satellite::catalog()[i].geostationary()))continue;
            const auto& m=satellite::catalog()[i];
            const bool on=std::ranges::find(targets,i)!=targets.end();
            const auto orbit=cold_orbits.find(m.norad);
            const auto pos=cold_sim?
                (orbit==cold_orbits.end()?std::optional<satellite::Position>{}:orbit->second.at(t,sky.site)):
                sky.at(i,t);
            if(pos)locations.push_back({i,*pos,on});
            std::ostringstream line;
            line<<(on?"[x] ":"[ ] ")<<m.name;
            if(!probe_allowed(i,bands()))line<<"  RX only";
            std::ostringstream detail;
            detail<<std::fixed<<std::setprecision(3)<<m.downlink_hz/1.e6<<" MHz · ";
            if(pos) {
                detail<<std::setprecision(0)<<pos->elevation_deg<<"° · ";
                if(cold_sim)detail<<"fit · sim UTC";
                else detail<<"TLE "<<std::setprecision(1)<<(t-sky.orbits.at(m.norad).epoch_utc())/86400<<" d";
            } else detail<<(cold_sim?"no recovered orbit":"no position");
            records.push_back({std::to_string(i),{{line.str(),5,0,-5,19,13,on?Tone::positive:Tone::normal},
                                                  {detail.str(),5,18,-5,20,12,Tone::muted}}});
        }
        if(cold_sim)map.update(t,sky.site,0.,locations,cold_orbits,{},focus,false,true);
        else map.update(t,sky.site,0.,locations,sky.orbits,sky.adjustments,focus,false,true);
        ++revision;
    }
    void change_target(unsigned id) {
        if(busy()||!eligible(id,bands()))return;
        if(std::erase(targets,id))focus.reset();
        else {targets.push_back(id);focus=id;}
        f(F::recovery_probe).checked=false;
        preview();redraw(true);
    }
    void launch() {
        const auto config=settings();
        pending.reset();finished=false;failure.clear();
        preview();
        f(F::recovery_status).text=live()?"Preparing IC-7100 USB…":"Starting simulation…";
        worker=execution::Task([this,config](std::stop_token token) {
            std::string error;
            try {
                run(config,hardware,station,token,[&](const Report& report) {
                    std::lock_guard lock(mutex);pending=report;
                });
            } catch(const std::exception& e) {error=e.what();}
            catch(...) {error="Unexpected recovery error";}
            std::lock_guard lock(mutex);
            finished=true;failure=std::move(error);
        });
        controls();
    }
    bool collect() {
        std::optional<Report> sample;
        bool done;
        {
            std::lock_guard lock(mutex);
            done=finished;
            sample.swap(pending);
        }
        if(sample) {
            progress=std::move(sample->progress);
            if(cold()&&!live()) {
                cold_orbits=std::move(sample->recovered);
                simulated_utc=sample->simulated_utc;
                redraw(true);
            }
            bool refreshed=false;
            if(live()&&sample->learned&&(sample->learned->receiver_tag!=learned.receiver_tag||
                                         learning_changed(*sample->learned,learned))) {
                refreshed=sky.adjustments!=sample->learned->adjustments;
                learned=*sample->learned;
                receiver=learned.receiver_tag;
                // Substituting a receiver or moving the station alone
                // must never offer an erasure as a new measurement.
                auto comparable=baseline;
                comparable.bind_receiver(receiver);
                if(learned.site!=baseline.site||learned.radius_miles!=baseline.radius_miles)
                    comparable={};
                saveable=learning_changed(learned,comparable);
                sky.adjustments=learned.adjustments;
                if(refreshed)redraw(true);
            }
            predictions(refreshed);
            f(F::recovery_status).text=sample->status;
            if(!sample->events.empty())f(F::recovery_results).text=std::move(sample->events);
            f(F::recovery_survey).text=sample->survey();
            rows=std::move(sample->rows);++revision;
        }
        return done;
    }
};

Controller::Controller(matrix_ui::SatelliteHardware h,bool allow):impl_(std::make_unique<Impl>(std::move(h),allow)) {}
Controller::~Controller() {stop();}
void Controller::set_cq(std::string cq,std::string rx_lo) {
    auto& p=*impl_;
    if(p.busy())return;
    p.cq=valid_cq(cq)?std::move(cq):"";
    p.f(F::recovery_cq).text=p.cq.empty()?"Set in Templates":p.cq;
    p.f(F::recovery_probe).checked=false;
    p.lo_hz=number(rx_lo)*1.e6;
}
void Controller::show(bool visible,std::optional<satellite::Site> site,std::optional<unsigned> radius) {
    auto& p=*impl_;
    stop();p.visible=visible;p.available=false;
    if(!visible)return;
    satellite::Predictions loaded;
    try {loaded=satellite::load_latest(satellite::prediction_directory());}
    catch(const std::exception&) {loaded.elements=satellite::builtin_elements();}
    p.sky={};
    p.receiver=0;
    p.baseline=std::move(loaded);
    p.station_site(site.value_or(p.baseline.site.value_or(satellite::Site{30.503322,-97.801092,275})),
                   site&&radius?*radius:p.baseline.radius_miles);
    for(const auto& [id,e]:p.baseline.elements) {
        try {p.sky.orbits.try_emplace(id,e.line1,e.line2);}
        catch(const std::invalid_argument&) {} // A missing orbit cannot disable blind search.
    }
    p.cold_orbits.clear();p.simulated_utc=0.;
    if(p.cold()&&!p.live())
        std::erase_if(p.targets,[](unsigned target){return satellite::catalog()[target].geostationary();});
    p.map.invalidate();
    p.project_map();
    p.redraw(true);p.preview();
}
void Controller::poll(bool available) {
    auto& p=*impl_;
    if(!p.visible)return;
    if(p.available!=available) {
        p.available=available;
        if(p.busy()&&!available)stop();
        else if(!p.busy())p.preview(false);
    }
    if(p.busy()&&p.collect())stop();
    p.redraw(false);
    if((p.live()||!p.cold())&&std::abs(p.last_prediction-p.last_map)>60.)p.predictions(true);
}
bool Controller::running() const {return impl_->busy();}
void Controller::stop() {
    auto& p=*impl_;
    p.f(F::recovery_probe).checked=false;
    if(!p.busy())return;
    p.worker.request_stop();p.worker.join();p.collect();
    p.controls();
    auto& status=p.f(F::recovery_status);
    status.text_tone=p.failure.empty()?Tone::data:Tone::alert;
    status.text="Stopped · probes disarmed\n"+(p.failure.empty()?status.text:p.failure);
}
const ui::FieldState& Controller::field(F id) const {return impl_->fields.at(index(id));}
void Controller::select(F id,std::string value) {
    auto& p=*impl_;
    if(!p.visible||!p.f(id).enabled)return;
    if(id==F::recovery_targets) {
        for(const auto& r:p.f(id).records)if(r.id==value) {p.change_target(static_cast<unsigned>(number(value)));return;}
        return;
    }
    auto& field=p.f(id);
    if(value==field.selected||!std::ranges::any_of(field.options,[&](auto& x){return x.enabled&&value==x.id;}))return;
    field.selected=std::move(value);
    if(id==F::recovery_projection) {
        p.project_map();
        ++p.revision;return;
    }
    if(id==F::recovery_source) {
        p.power_options();p.targets.clear();p.focus.reset();p.cold_orbits.clear();p.simulated_utc=0.;
    }
    if(id==F::recovery_scenario) {
        p.cold_orbits.clear();p.simulated_utc=0.;p.progress.clear();p.receipt.clear();
        p.focus.reset();
        if(p.cold()&&!p.live())
            std::erase_if(p.targets,[](unsigned target){return satellite::catalog()[target].geostationary();});
    }
    if(id==F::recovery_range) {
        std::erase_if(p.targets,[&](unsigned id){return !eligible(id,p.bands());});
        p.focus.reset();
    }
    p.f(F::recovery_probe).checked=false;
    if(id==F::recovery_source||id==F::recovery_scenario) {
        p.map.invalidate();p.project_map();
    }
    p.preview();p.redraw(true);
}
void Controller::edit(F,std::string) {} // No free-form transmitter input.
void Controller::toggle(F id,bool checked) {
    auto& p=*impl_;
    if(!p.visible||id!=F::recovery_probe||!p.f(id).enabled||p.armed()==checked)return;
    if(p.busy()) {stop();return;}
    p.f(id).checked=checked;p.preview();
}
void Controller::activate(C c) {
    if(!enabled(c))return;
    if(c==C::recovery_save)impl_->save();
    else if(c==C::recovery_discard) {
        impl_->station_site(impl_->sky.site,impl_->learned.radius_miles);
        impl_->receipt="Unsaved observations discarded. Saved files unchanged.";
        impl_->redraw(true);impl_->preview();
    }
    else if(c==C::recovery_clear)impl_->preview();
    else if(running())stop();
    else impl_->launch();
}
bool Controller::enabled(C c) const {
    const auto& p=*impl_;
    if(!p.visible)return false;
    if(c==C::recovery_save)return p.live()&&p.saveable;
    if(c==C::recovery_discard)return p.live()&&p.saveable&&!running();
    if(c==C::recovery_clear)return !running();
    return c==C::recovery_start&&(running()||impl_->problem().empty());
}
std::string Controller::command_label(C c) const {
    if(c==C::recovery_save)return "Save predictions";
    if(c==C::recovery_discard)return "Discard unsaved";
    if(c==C::recovery_clear)return "Clear evidence";
    return running()?"Stop · disarm":impl_->armed()&&impl_->live()?"Start RX + TX":"Start search";
}
std::uint64_t Controller::revision() const {return impl_->revision;}
BitmapSource Controller::bitmap() const {return impl_->map.bitmap(false,impl_->learned.radius_miles);}
BitmapSource Controller::survey_plot() const {return plot(impl_->rows);}
std::string Controller::survey_caption() const {
    return "Low → high  ·  dark unvisited  ·  blue visited  ·  amber candidate  ·  green decoded  ·  white latest dial + 1.5 kHz";
}
std::uint64_t Controller::map_revision() const {return impl_->map.revision();}
void Controller::map_click(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t rev,bool right) {
    auto& p=*impl_;
    if(!p.visible||p.busy()||!p.map.fresh(rev))return;
    if(right) {
        if(p.saveable) {
            p.receipt="Open Predictions to save or discard unsaved observations before changing station.";
            p.f(F::recovery_status).text=p.receipt;
            p.predictions();return;
        }
        if(auto site=p.map.location(x,y,w,h)) {
            p.station_site(*site,p.learned.radius_miles);p.f(F::recovery_probe).checked=false;
            p.redraw(true);p.preview();
        }
    } else if(auto i=p.map.target(x,y,w,h))p.change_target(*i);
}
void Controller::map_drag(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t rev,bool motion) {
    auto& p=*impl_;
    if(p.visible&&p.map.drag(x,y,w,h,rev,motion,false))++p.revision;
}
std::string Controller::caption() const {
    return "Current prediction only · click to select · right-click for local site · simulation uses independent arcs";
}
}
