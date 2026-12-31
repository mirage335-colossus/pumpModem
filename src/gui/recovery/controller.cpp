#include "controller.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "discovery_fit.hpp"
#include "outlook.hpp"
#include "simulation_store.hpp"
#include "../legacy/satellite_map.hpp"
#include "../satellite_power.hpp"
#include "datapump/execution.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/satellite/observation_exchange.hpp"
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
    std::array<ui::FieldState,index(F::recovery_width)+1> fields;
    ui::FieldState& f(F id) {return fields.at(index(id));}
    const std::string& choice(F id) const {return fields.at(index(id)).selected;}
    bool live() const {return choice(F::recovery_source)=="radio";}
    bool discovery() const {return choice(F::recovery_source).starts_with("discover_");}
    bool discovery_radio() const {return choice(F::recovery_source)=="discover_radio";}
    bool simulated() const {return !live()&&!discovery_radio();}
    bool cold() const {
        const auto& id=choice(F::recovery_scenario);
        return id=="cold"||id=="cold_random"||id=="cold_moved"||id=="cold_fixed"||solar();
    }
    bool solar() const {
        const auto& id=choice(F::recovery_scenario);
        return id=="solar"||id=="solar_gaps"||id=="solar_random";
    }
    bool armed() {return f(F::recovery_probe).checked;}
    Bands bands() const {
        const auto& id=choice(F::recovery_range);
        return id=="amateur"?Bands::amateur:id=="extended"?Bands::extended:Bands::microwave;
    }
    legacy_ui::SatelliteMap map;
    std::optional<ScanStation> chosen_station;
    std::chrono::steady_clock::time_point destination_chosen{};
    Sky sky;
    CatalogView catalog_view;
    const Sky& display() const {return live()?catalog_view.sky:sky;}
    std::filesystem::path root;
    std::shared_ptr<satellite::ObservationExchange> models;
    satellite::Predictions baseline,learned;
    std::uint64_t receiver=0;
    bool saveable=false;
    double last_prediction=0;
    std::string next_passes,progress,receipt;
    std::vector<DiscoveryOrbit> found,saved,unsaved_fits;
    DiscoverySession discovery_session;
    void restore_unsaved() {
        const double utc=wall_utc(hardware);
        std::erase_if(unsaved_fits,[&](const auto& f){
            return !unsaved(f)||f.orbit.epoch_utc()+28.*86400.<utc||f.verified_utc>utc;
        });
        for(const auto& f:unsaved_fits) {
            std::erase_if(found,[&](const auto& item){return f.id==item.id;});
            found.push_back(f);
        }
    }
    double discovery_time() const {
        return !discovery_radio()&&simulated_utc>0?simulated_utc:wall_utc(hardware);
    }
    bool unsaved(const DiscoveryOrbit& fit) const {
        if(!discovery_radio()||!fit.checks)return false;
        const auto prev=std::ranges::find(saved,fit.id,&DiscoveryOrbit::id);
        return prev==saved.end()||prev->verified_utc<fit.verified_utc;
    }
    void show_unknowns() {
        found.clear();saved.clear();cold_orbits.clear();simulated_utc=0.;
        if(discovery_radio()&&!directory.empty()) {
            saved=load_discoveries(satellite::prediction_directory(),wall_utc(hardware));
            found=saved;restore_unsaved();
        }
        focus.reset();progress.clear();receipt.clear();last_prediction=0;
    }
    std::vector<CheckedOrbit> checked_orbits;
    std::optional<TleFile> tle;
    std::string tle_key,tle_receipt;
    std::string directory;
    std::vector<SimulationSnapshot> history;
    std::vector<ExportChoice> saved_simulation;
    bool new_simulation=false;

    const SimulationSnapshot* reviewed() const {
        if(!simulated()||choice(F::recovery_prediction_view)=="current")return nullptr;
        const auto it=std::ranges::find(history,choice(F::recovery_prediction_view),&SimulationSnapshot::filename);
        return it==history.end()?nullptr:&*it;
    }
    void history_options() {
        auto& view=f(F::recovery_prediction_view);
        view.options={{"current","Current search"}};
        for(const auto& s:history) {
            const auto label=s.named.empty()?"Unknown transponder":std::string(satellite::catalog()[s.named.front().target].name);
            const auto count=s.named.size()+s.discoveries.size();
            view.options.push_back({s.filename,label+(count>1?" + "+std::to_string(count-1):"")+" · "+s.filename});
        }
        view.selected="current";
        view.enabled=simulated()&&!busy()&&!history.empty();
    }
    std::vector<ExportChoice> current_fits() const {
        const double utc=simulated()?simulated_utc:wall_utc(hardware);
        return discovery()?export_choices(found,{},simulated(),utc):
                           export_choices({},checked_orbits,simulated(),utc);
    }
    void save_checked_simulation() {
        SimulationSnapshot snapshot;
        snapshot.saved_utc=wall_utc(hardware);
        snapshot.simulated_utc=simulated_utc;
        snapshot.site=sky.site;
        if(discovery()) {
            for(const auto& fit:found)
                if(verified_discovery(fit,simulated_utc))snapshot.discoveries.push_back(fit);
        } else {
            for(const auto& fit:checked_orbits)if(fit.current(simulated_utc))snapshot.named.push_back(fit);
        }
        const auto path=save_simulation(satellite::prediction_directory(),snapshot);
        snapshot.filename=path.filename().string();
        receipt="Saved "+snapshot.filename+" + TLE/KVN · simulation only · temporary numbers";
        saved_simulation=current_fits();
        history.insert(history.begin(),std::move(snapshot));
        if(history.size()>32)history.pop_back();
        history_options();
    }

    // Rebuild only from the selected source, never from the map's full
    // catalog, a provisional fit, a local timing adjustment or an RF cue.
    void refresh_tle() {
        const bool simulation=simulated();
        const auto* review=reviewed();
        const double utc=review?review->simulated_utc:simulation?simulated_utc:wall_utc(hardware);
        const auto choices=review?export_choices(review->discoveries,review->named,true,utc):current_fits();
        // Advancing the simulation clock alone does not create new evidence.
        new_simulation=simulation&&!review&&std::ranges::any_of(choices,[&](const auto& c) {
            return std::ranges::none_of(saved_simulation,[&](const auto& s) {
                return c.key==s.key&&c.verified_utc==s.verified_utc&&c.checks==s.checks&&
                       c.orbit.same_propagator(s.orbit);
            });
        });
        auto& target=f(F::recovery_tle_target);
        auto& id=f(F::recovery_tle_number);
        auto& text=f(F::recovery_tle_text).text;
        auto& status=f(F::recovery_tle_status);
        status.text=directory.empty()?"TLE folder unavailable · check the local data directory.\n":
                    "TLE folder · "+directory+"/exports/\n";
        if(review)status.text+="Saved simulation · "+review->filename+"\n";
        target.options.clear();
        for(const auto& c:choices)target.options.push_back({c.key,(simulation?"Simulation · ":"")+c.label});
        target.enabled=id.enabled=!choices.empty();
        status.text_tone=Tone::caution;
        if(choices.empty()) {
            target.selected.clear();id.text.clear();tle_key.clear();tle_receipt.clear();
            text.clear();tle.reset();
            status.text+="No checked orbital fit for this search.\n"
                "A blind search or unknown downlink needs observations over several passes and a later check.\n"
                "Short RF forecasts and station timing corrections cannot supply new orbital elements.";
            return;
        }
        auto it=std::ranges::find(choices,target.selected,&ExportChoice::key);
        if(it==choices.end())it=choices.begin();
        target.selected=it->key;
        const auto key=(review?review->filename:simulation?"sim-":"live-")+it->key;
        if(key!=tle_key) {
            tle_key=key;
            tle_receipt.clear();
            id.text=std::to_string(it->suggested_number);
        }
        int value=0;
        const auto [end,error]=std::from_chars(id.text.data(),id.text.data()+id.text.size(),value);
        tle.reset();
        if(error!=std::errc{}||end!=id.text.data()+id.text.size()||id.text.size()>5||
           !local_number_available(value,choices,it->key)) {
            status.text+="Choose an unused local number from 1 to 99999. Data Pump catalog numbers are reserved.";
        } else {
            try {tle.emplace(it->orbit,value,simulation,it->label);}
            catch(const std::invalid_argument&) {
                status.text+="This fit cannot be represented in standard TLE fields. Keep the full precision prediction.";
            }
        }
        if(!tle||tle->text()!=text)tle_receipt.clear();
        text=tle?tle->text():"";
        if(!tle)return;
        std::ostringstream info;
        if(!tle_receipt.empty())info<<tle_receipt<<'\n';
        info<<(simulation?"Simulation only":"Local recovery")<<" · temporary number "<<value
            <<" · check for conflicts before importing.\n"
            <<"Epoch "<<recovery_utc(it->orbit.epoch_utc())<<" UTC · checked "<<recovery_utc(it->verified_utc)<<" UTC\n"
            <<(it->key.starts_with("unknown-")?"Observed reference ":"Nominal downlink ")<<std::llround(it->reference_hz)
            <<" Hz · fit RMS "<<std::fixed<<std::setprecision(1)<<it->rms_hz<<" Hz · worst check "
            <<it->worst_hz<<" Hz across "<<it->checks<<" slots\n";
        const bool aged=utc-it->verified_utc>86400.;
        if(aged)info<<"Last check over a day ago. Search a wider window until checked again.\n";
        if(it->separate)info<<"Independent mode fit · no shared orbit assumed.\n";
        info<<"Identity unconfirmed. SGP4 with zero drag. Verify the next pass before relying on this fit.\n"
            <<"Saving also writes the full-precision GP KVN companion.\n"
            <<"Set station and radio frequencies separately in the receiving software.\n";
        status.text+=info.str();
        status.text_tone=simulation||aged?Tone::caution:Tone::data;
    }

    void save_tle() {
        // Recheck age at the click, including after a suspended session.
        const auto preview=f(F::recovery_tle_text).text;
        refresh_tle();
        if(tle&&preview==tle->text()) {
            try {
                const auto path=tle->save(satellite::prediction_directory(),wall_utc(hardware));
                auto precise=path.filename().string();
                if(precise.ends_with("-TLE.tle"))
                    precise.replace(precise.size()-8,8,"-OMM.kvn");
                tle_receipt="Saved "+path.filename().string()+" + "+precise;
            } catch(const std::exception& e) {tle_receipt="Save failed · "+std::string(e.what());}
            refresh_tle();
        } else if(tle) {
            f(F::recovery_tle_status).text+="Selection changed. Review the new fit before saving.";
        }
        ++revision;
    }
    void predictions(bool force=false) {
        refresh_tle();
        std::string simulation_status;
        if(simulated()) {
            simulation_status=directory.empty()?"Prediction folder unavailable.\n":"Prediction folder · "+directory+"/simulation/\n";
            if(const auto* review=reviewed()) {
                f(F::recovery_predictions).text=simulation_status+simulation_outlook(*review);
                ++revision;
                return;
            }
            if(new_simulation)simulation_status+="Checked predictions ready to save · simulation only.\n";
            else if(discovery()||cold()) {
                if(f(F::recovery_tle_target).options.empty())
                    simulation_status+="Save needs an orbital fit checked on a later pass.\n";
                else simulation_status+="These checked predictions are already saved.\n";
            }
        }
        if(discovery()) {
            const double now=discovery_time();
            auto& text=f(F::recovery_predictions).text;
            text=discovery_radio()?"Local RX estimates · only later-checked solutions can be saved.\n":
                                   "Simulation · synthetic receive windows only.\n"+simulation_status;
            if(discovery_radio())text+=directory.empty()?"Prediction folder unavailable.\n":"Prediction folder · "+directory+"/discovery/\n";
            text+="Local IDs describe signals. Several can share an orbit. Uplink, inversion and identity remain unknown.\n";
            if(!receipt.empty())text+=receipt+"\n";
            if(!progress.empty())text+=progress.substr(0,progress.find("Unidentified moving signals"));
            if(discovery_radio())text+="Passes close after 20 min without motion. Resume with the same receiver, site and RX window.\n";
            if(found.empty())text+="Waiting for repeated moving downlinks. Keep the receiver stationary and its UTC clock stable.\n";
            if(force||std::abs(now-last_prediction)>60.) {
                next_passes.clear();
                for(const auto& fit:found) {
                    auto line=discovery_forecast(fit,sky.site,now);
                    if(discovery_radio())line+=discovery_neighbors(fit,sky.orbits);
                    if(focus==static_cast<unsigned>(fit.id))next_passes=line+next_passes;
                    else next_passes+=line;
                }
                last_prediction=now;
            }
            text+=next_passes;
            if(!progress.empty()) {
                const auto start=progress.find("Unidentified moving signals");
                if(start!=progress.npos)text+=progress.substr(start);
            }
            ++revision;
            return;
        }
        const double utc=wall_utc(hardware);
        if((!cold()||live())&&(force||std::abs(utc-last_prediction)>60.)) {
            last_prediction=utc;
            next_passes=live()?outlook(display(),targets,learned.radius_miles,utc,catalog_view.expires):
                               outlook(sky,targets,learned.radius_miles,utc);
        }
        auto& text=f(F::recovery_predictions).text;
        if(solar()&&!live())
            text="AO-7 degraded power simulation · observations may be separated by days. Follow simulated UTC and both mode logs. Silence does not reject an orbit.\n";
        else if(cold()&&!live())
            text="No-orbit simulation · local forecasts use receiver observations only.\n";
        else text=live()?"Local observations · checked orbits replace parent corrections while valid.\n":
                         "Simulation · forecast from local orbital files. Use No orbit to recover a prediction to save.\n";
        if(live()&&!receiver)text+="Start reception to identify the radio and check for matching local fits.\n";
        text+=simulation_status;
        if(live())text+=directory.empty()?"Prediction folder unavailable.\n":"Prediction folder · "+directory+"/\n";
        if(live())text+="FT relay measurements stay in memory for this session.\n";
        if(live()&&receiver&&baseline.receiver_tag&&receiver!=baseline.receiver_tag)
            text+="Different receiver · previous receiver measurements excluded.\n";
        if(live()&&saveable) {
            text+="Direct beacon changes ready to save for this station. ";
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
            if(simulated()) {
                save_checked_simulation();
                predictions(true);
                return;
            }
            if(discovery()) {
                unsigned count=0;
                const auto utc=wall_utc(hardware);
                const auto choices=export_choices(found,{},false,utc);
                for(const auto& fit:found)if(unsaved(fit)) {
                    const auto choice=std::ranges::find(choices,"unknown-"+std::to_string(fit.id),&ExportChoice::key);
                    if(choice==choices.end())throw std::invalid_argument("Discovery is no longer exportable");
                    save_discovery(satellite::prediction_directory(),fit,utc,choice->suggested_number);
                    std::erase_if(saved,[&](const auto& f){return f.id==fit.id;});
                    saved.push_back(fit);++count;
                }
                restore_unsaved();
                receipt="Saved "+std::to_string(count)+" checked predictions + TLE/KVN (temporary numbers) in "+satellite::display_prediction_directory()+"/discovery";
                predictions(true);
                return;
            }
            const auto path=satellite::save_prediction_changes(satellite::prediction_directory(),learned,baseline,wall_utc(hardware));
            receipt=path.empty()?"No changes to save.":"Saved to "+satellite::display_prediction_directory()+"/"+path.filename().string();
            saveable=false;
        } catch(const std::exception& e) {receipt="Save failed · "+std::string(e.what());}
        predictions();
    }
    std::optional<unsigned> focus;
    std::vector<unsigned> targets;
    std::vector<unsigned> targets_before_solar;
    std::vector<unsigned> targets_before_discovery;
    bool previous_radio=false;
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
    Maintenance maintenance,sim_maintenance;
    std::optional<Report> pending;
    bool finished=false;
    std::string failure;
    execution::Task worker;

    void options(F id,std::string selected,std::vector<ui::Option> items) {
        f(id).options=std::move(items);f(id).selected=std::move(selected);
    }
    void power_options() {
        options(F::recovery_power,live()?ui::satellite_auto_power_id:discovery_radio()?"4":"50",
                ui::satellite_power_options());
    }
    Impl(matrix_ui::SatelliteHardware input,bool allow_radio):hardware(std::move(input)) {
        f(F::recovery_warning).text_tone=Tone::caution;
        f(F::recovery_warning).text="Experimental · Each rescue is an untested live situation and may require further development.\nVerify authorization, relay rules, antenna and TX power. Supervise every probe.";
        options(F::recovery_source,"simulation",{{"simulation","Simulation"},
            {"discover_sim","Unknown transponder · simulation"}});
        if(allow_radio) {
            f(F::recovery_source).options.push_back({"radio","IC-7100 USB"});
            f(F::recovery_source).options.push_back({"discover_radio","Unknown transponder · IC-7100"});
        }
        options(F::recovery_range,"amateur",{{"amateur","Amateur HF/VHF/UHF"},{"extended","HF/VHF/UHF"},{"microwave","Incl. microwave"}});
        options(F::recovery_span,"25",{{"12","±12 km/s"},{"25","±25 km/s"},{"50","±50 km/s"},{"100","±100 km/s"}});
        options(F::recovery_projection,"flat",{{"flat","Map"},{"globe","Globe"}});
        options(F::recovery_duty,"1",{{"0.25","0.25%"},{"0.5","0.5%"},{"1","1%"},{"2","2%"},{"5","5%"}});
        options(F::recovery_scenario,"intermittent",{{"stable","Continuous"},{"displaced","Displaced orbit"},
            {"intermittent","Periodic gaps"},{"random","Random gaps"},{"silent","Silent relay"},
            {"interference","Collision"},{"cold","No orbit"},{"cold_random","No orbit · gaps"},
            {"cold_moved","No orbit · moved"},{"cold_fixed","No orbit · fixed TX"},
            {"solar","AO-7 sunlight"},{"solar_gaps","AO-7 · TO-108 gaps"},
            {"solar_random","AO-7 · irregular gaps"}});
        options(F::recovery_antenna,"omni",{{"omni","Omni"},{"fixed","Fixed beam"},{"random","Random aim"}});
        power_options();
        f(F::recovery_center).text="145825000";
        f(F::recovery_width).text="10000";
        f(F::recovery_no_hf).checked=true;
        for(unsigned i=0;i<satellite::catalog().size();++i)
            if(satellite::catalog()[i].name.starts_with("TO-108"))targets.push_back(i);
    }
    bool busy() const {return worker.joinable();}
    Settings settings() {
        auto ordinal=[&](F id) {
            const auto& opts=f(id).options;
            return std::ranges::find(opts,choice(id),&ui::Option::id)-opts.begin();
        };
        Settings result;
        result.sky=sky;result.targets=discovery()?std::vector<unsigned>{}:targets;result.bands=bands();
        result.scenario=live()?Scenario::intermittent:Scenario(ordinal(F::recovery_scenario));
        result.antenna=Antenna(ordinal(F::recovery_antenna));
        result.speed=number(choice(F::recovery_span));
        result.power=ui::satellite_power_selection(choice(F::recovery_power)).value_or(satellite::TxPower{50});
        // Recovery simulations model remote caller EIRP, not this station's
        // radio setting. Preserve their fixed reference even when Auto is selected.
        result.watts=result.power.automatic()?(live()?4.:50.):result.power.watts;
        result.duty=number(choice(F::recovery_duty));result.lo_hz=lo_hz;result.live=live()||discovery_radio();
        result.discovery_center_hz=discovery()?number(f(F::recovery_center).text):0.;
        result.discovery_width_hz=discovery()?number(f(F::recovery_width).text):10000.;
        result.maintain=!discovery()&&f(F::recovery_maintain).checked;
        result.maintenance=live()?&maintenance:&sim_maintenance;
        result.seed=learned;result.cq=armed()?cq:std::string{};
        if(discovery()) {
            result.sky.orbits.clear();result.sky.adjustments.clear();result.seed={};
            if(armed())result.discovery_tx=tx_window();
            if(discovery_radio()) {
                result.saved_discoveries=found;
                result.discovery_session=&discovery_session;
            }
        }
        if(!result.live&&no_orbit(result.scenario)) {
            result.sky.orbits.clear();
            result.sky.adjustments.clear();
            result.seed={};
            result.seed.site=result.sky.site;
            result.seed.radius_miles=learned.radius_miles;
        }
        return result;
    }
    ProbeWindow tx_window() {
        const auto hz=[&](F field) {
            const auto& text=f(field).text;
            return std::ranges::all_of(text,[](unsigned char c){return c>='0'&&c<='9';})?number(text):0.;
        };
        return {hz(F::recovery_tx_center),hz(F::recovery_tx_width),bands(),f(F::recovery_no_hf).checked};
    }
    std::string probe_issue() {
        const auto tx=tx_window();
        const auto w=probe_window(tx);
        if(!w)return "Optional FT4 probes need a valid TX center and width inside the selected range and HF policy.";
        if(cq.empty())return "To probe, set your callsign and grid in Legacy Templates.";
        const auto selected=ui::satellite_power_selection(choice(F::recovery_power));
        if(!selected)return "Select a supported probe power.";
        if(discovery_radio()&&selected->automatic())
            return "Unknown relay elevation is unavailable. Select an explicit TX power before arming a probe.";
        if(discovery_radio()&&satellite::ic7100_drive_watts(w->low_hz-1500.,selected->watts)<=0.)
            return "Selected probe power is below the IC-7100 setting floor.";
        return {};
    }
    bool can_probe() const {
        return !cq.empty()&&std::ranges::any_of(targets,[&](auto i){return probe_allowed(i,bands());});
    }
    void project_map() {
        if(discovery()||(cold()&&!live()))map.set_view(choice(F::recovery_projection),sky.site,cold_orbits,{});
        else map.set_view(choice(F::recovery_projection),sky.site,display().orbits,display().adjustments);
    }
    std::string problem() {
        if(!available)return "Waiting for the previous modem to release the station.";
        if(discovery()) {
            const auto center=number(f(F::recovery_center).text);
            const auto width=number(f(F::recovery_width).text);
            if(!std::ranges::all_of(f(F::recovery_center).text,[](unsigned char c){return c>='0'&&c<='9';})||center<=0.)
                return "Enter a positive center frequency in Hz.";
            if(!std::ranges::all_of(f(F::recovery_width).text,[](unsigned char c){return c>='0'&&c<='9';})||width<=0.)
                return "Enter a positive search width in Hz.";
            if(!discovery_window(center,width,bands()))
                return "Frequency window is outside the selected range or exceeds 2,000,000 Hz.";
            return armed()?probe_issue():std::string{};
        }
        if(targets.empty())return "Select a target in the list or on the map.";
        if(armed()&&!can_probe())return "Set your callsign and grid in Legacy Templates and select a probe-capable relay.";
        const auto selected=ui::satellite_power_selection(choice(F::recovery_power));
        if(!selected)return "Select a supported TX power.";
        if(live())for(auto i:targets) {
            const auto& m=satellite::catalog()[i];
            if(m.geostationary()) {
                auto w=window(i,bands(),number(choice(F::recovery_span)));
                if(lo_hz<=0||w.low_hz-lo_hz<1500.||w.high_hz-lo_hz>=1e9)
                    return "Set a low-side receive LO in Legacy Satellite for the QO-100 converter.";
            }
            if(armed()&&probe_allowed(i,bands())) {
                double watts=selected->watts;
                if(selected->automatic()) {
                    const auto position=display().at(i,wall_utc(hardware));
                    if(!position)return "Auto needs a current satellite position. Select an explicit TX power or wait for a valid prediction.";
                    watts=satellite::power_watts(*selected,m.uplink_hz,position->elevation_deg,satellite::PowerRamp::legacy);
                    if(!(watts>0))return "Auto TX power is unavailable at the current elevation. Select an explicit TX power.";
                }
                if(satellite::ic7100_planned_watts(m.uplink_hz,watts,*selected)<=0.)
                    return "Selected TX power is below the IC-7100 setting floor.";
            }
        }
        return {};
    }
    void controls() {
        const bool edit=!busy();
        auto& view=f(F::recovery_prediction_view);
        view.visible=simulated();
        view.enabled=edit&&view.visible&&!history.empty();
        for(auto id:{F::recovery_range,F::recovery_source,F::recovery_span,F::recovery_power,
                     F::recovery_duty,F::recovery_targets})f(id).enabled=edit;
        f(F::recovery_center).enabled=edit&&discovery();
        for(auto id:{F::recovery_width,F::recovery_tx_center,F::recovery_tx_width,F::recovery_no_hf})
            f(id).enabled=edit&&discovery();
        for(auto id:{F::recovery_antenna,F::recovery_scenario})f(id).enabled=edit&&!live();
        f(F::recovery_targets).enabled=edit;
        f(F::recovery_probe).enabled=edit?(discovery()?probe_issue().empty():!solar()&&can_probe()):armed();
        f(F::recovery_maintain).enabled=edit&&!discovery();
        ++revision;
    }
    void preview(bool clear=true) {
        controls();
        if(clear) {
            f(F::recovery_prediction_view).selected="current";
            if(simulated()&&!discovery()) {
                saved_simulation.clear();
                receipt.clear();
            }
        }
        const auto issue=problem();
        auto& status=f(F::recovery_status);
        status.text_tone=issue.empty()&&!armed()?Tone::data:Tone::caution;
        if(discovery()) {
            status.text=discovery_radio()?"IC-7100":"Simulation";
            status.text+=armed()?" · single FT4 probes enabled · shared duty · Stop disarms\n":" · receive-only unknown transponder search\n";
            status.text+="Downlink motion alone cannot identify a relay. Check Predictions after several passes.\n";
            if(!issue.empty())status.text+=issue+"\n";
            if(!armed())status.text+=probe_issue();
            else status.text+="Check TX interval and power. A simplex radio cannot monitor its own return.";
            if(clear) {
                progress.clear();
                rows.clear();
                f(F::recovery_survey).text="Unknown-frequency receive search · no catalog identity assigned.";
                f(F::recovery_results).text="No evidence yet. Downlink evidence cannot identify a relay.";
            }
            predictions(true);
            return;
        }
        status.text=live()?"IC-7100 USB · ":"Simulation · ";
        status.text+=armed()?"Single CQ probes enabled · shared duty\n":
                      f(F::recovery_maintain).checked?"Receive-only maintenance · until Stop\n":"Receive only\n";
        if(!issue.empty())status.text+=issue+"\n";
        if(!live())status.text+=cold()?"Synthetic no-orbit search · only RF band, site and clock are provided.\n":
                                          "Synthetic pass arcs · fixed power is remote EIRP.\n";
        if(!can_probe()&&!solar())status.text+=cq.empty()?"For probes, set callsign and grid in Legacy → Templates.\n":"No probe-capable target selected.\n";
        status.text+=solar()?"Testing AO-7 A/B across long silent intervals.":
                      f(F::recovery_maintain).checked?"Recovered tracks remain under observation until Stop.":"Search continues outside predicted passes.";
        if(clear) {
            checked_orbits.clear();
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
        if(discovery()) {
            const double t=discovery_time();
            if(!force&&std::floor(last_map)==std::floor(t))return;
            last_map=t;
            if(force)map.invalidate();
            cold_orbits.clear();
            auto& rows=f(F::recovery_targets).records;
            rows.clear();
            std::erase_if(found,[&](const auto& fit) {
                return t-fit.orbit.epoch_utc()>28.*86400.||(fit.checks&&t<fit.verified_utc);
            });
            for(const auto& fit:found) {
                cold_orbits.emplace(fit.id,fit.orbit);
                const auto pos=fit.orbit.at(t,sky.site);
                std::ostringstream title,detail;
                title<<(focus==unsigned(fit.id)?"→ ":"")<<"Unknown #"<<fit.id<<(fit.ft8?" FT8":" FT4")
                     <<(fit.checks?" · checked":" · provisional");
                detail<<std::fixed<<std::setprecision(0)<<fit.reference_hz<<" Hz · "<<std::setprecision(1)
                      <<fit.orbit.period_seconds()/60.<<" min";
                if(pos)detail<<" · "<<pos->elevation_deg<<"°";
                rows.push_back({std::to_string(fit.id),{{title.str(),5,0,-5,19,13,fit.checks?Tone::positive:Tone::caution},
                                                      {detail.str(),5,18,-5,20,12,Tone::muted}}});
            }
            map.update_unknown(t,sky.site,3.,cold_orbits,focus);
            ++revision;
            return;
        }
        const bool cold_sim=cold()&&!live();
        const double t=cold_sim?simulated_utc:wall_utc(hardware);
        if(!force&&std::floor(last_map)==std::floor(t))return;
        last_map=t;
        if(live()&&catalog_view.refresh(root,learned,baseline,receiver,t,models.get(),force)) {
            force=true;
            predictions(true);
        }
        const auto& shown=display();
        if(force)map.invalidate();
        std::vector<legacy_ui::SatelliteMap::Location> locations;
        auto& records=f(F::recovery_targets).records;
        records.clear();
        for(unsigned i=0;i<satellite::catalog().size();++i) {
            if(!eligible(i,bands())||(cold_sim&&satellite::catalog()[i].geostationary())||
               (cold_sim&&solar()&&satellite::catalog()[i].norad!=7530))continue;
            const auto& m=satellite::catalog()[i];
            const bool on=std::ranges::find(targets,i)!=targets.end();
            const auto orbit=cold_orbits.find(m.norad);
            const auto pos=cold_sim?
                (orbit==cold_orbits.end()?std::optional<satellite::Position>{}:orbit->second.at(t,sky.site)):
                shown.at(i,t);
            if(pos)locations.push_back({i,*pos,on});
            std::ostringstream line;
            line<<(on?"[x] ":"[ ] ")<<m.name;
            if(!probe_allowed(i,bands()))line<<"  RX only";
            std::ostringstream detail;
            detail<<std::fixed<<std::setprecision(3)<<m.downlink_hz/1.e6<<" MHz · ";
            if(pos) {
                detail<<std::setprecision(0)<<pos->elevation_deg<<"° · ";
                if(cold_sim)detail<<"fit · sim UTC";
                else detail<<(live()&&catalog_view.expires.contains(m.norad)?"checked ":"GP ")
                           <<std::setprecision(1)<<(t-shown.orbits.at(m.norad).epoch_utc())/86400<<" d";
            } else detail<<(cold_sim?"no recovered orbit":"no position");
            records.push_back({std::to_string(i),{{line.str(),5,0,-5,19,13,on?Tone::positive:Tone::normal},
                                                  {detail.str(),5,18,-5,20,12,Tone::muted}}});
        }
        if(cold_sim)map.update(t,sky.site,0.,locations,cold_orbits,{},focus,false,true);
        else map.update(t,sky.site,0.,locations,shown.orbits,shown.adjustments,focus,false,true);
        ++revision;
    }
    void change_target(unsigned id) {
        if(busy())return;
        if(discovery()) {
            const auto i=std::ranges::find(found,int(id),&DiscoveryOrbit::id);
            if(i==found.end())return;
            focus=id;
            f(F::recovery_tle_target).selected="unknown-"+std::to_string(id);
            f(F::recovery_probe).checked=false;
            if(discovery_radio())f(F::recovery_center).text=std::to_string(std::llround(i->reference_hz));
            preview(false);redraw(true);
            return;
        }
        if(!eligible(id,bands()))return;
        if(std::erase(targets,id))focus.reset();
        else {targets.push_back(id);focus=id;}
        f(F::recovery_probe).checked=false;
        preview();redraw(true);
    }
    void launch() {
        saved_simulation.clear();
        if(discovery()) {show_unknowns();redraw(true);}
        if(live()) {
            receiver=0;
            // Start every new search from the latest *published* parents.
            // The worker keeps its own unchanging fit reference for the run.
            if(!root.empty())try {
                satellite::PredictionWatcher watcher;
                for(int id:watcher.refresh(root,learned,baseline,true))
                    sky.orbits.insert_or_assign(id,learned.tracking_orbit(id));
                sky.adjustments=learned.adjustments;
            } catch(const std::exception&) {} // Missing files must not prevent blind search.
            redraw(true);
        }
        const auto config=settings();
        pending.reset();finished=false;failure.clear();
        preview();
        f(F::recovery_status).text=discovery()?
            (discovery_radio()?"Preparing IC-7100 discovery…":"Starting discovery simulation…"):
            live()?"Preparing IC-7100 USB…":
            config.maintain?"Starting maintenance simulation…":"Starting simulation…";
        worker=execution::Task([this,config](std::stop_token token) {
            std::string error;
            bool virtual_source=config.live&&virtual_radio::active();
            try {
                run(config,hardware,station,token,[&](const Report& report) {
                    virtual_source|=config.live&&virtual_radio::active();
                    std::lock_guard lock(mutex);pending=report;pending->virtual_source=virtual_source;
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
            if(discovery()) {
                auto& status=f(F::recovery_status).text;
                status=sample->status;
                const bool changed=!sample->virtual_source&&(found.size()!=sample->discoveries.size()||!std::ranges::equal(
                    found,sample->discoveries,[](const auto& a,const auto& b){
                        return a.id==b.id&&a.verified_utc==b.verified_utc&&a.orbit.same_propagator(b.orbit);
                    }));
                if(!sample->virtual_source)found=std::move(sample->discoveries);
                simulated_utc=sample->simulated_utc;
                if(discovery_radio()&&!sample->virtual_source) {
                    for(const auto& fit:found)if(unsaved(fit)) {
                        std::erase_if(unsaved_fits,[&](const auto& old){return old.id==fit.id;});
                        if(unsaved_fits.size()<32)unsaved_fits.push_back(fit);
                    }
                }
                if(changed)redraw(true);
                predictions(changed);
                if(!sample->events.empty())f(F::recovery_results).text=std::move(sample->events);
                else f(F::recovery_results).text="No evidence yet. Downlink evidence cannot identify a relay.";
                f(F::recovery_survey).text=sample->survey();
                rows=std::move(sample->rows);
                ++revision;
            } else {
                if(!sample->virtual_source)checked_orbits=std::move(sample->checked_orbits);
                if(cold()&&!live()) {
                    cold_orbits=std::move(sample->recovered);
                    simulated_utc=sample->simulated_utc;
                    redraw(true);
                }
                bool refreshed=false;
                if(!sample->virtual_source&&live()&&sample->learned&&
                   (receiver!=sample->learned->receiver_tag||session_learning_changed(*sample->learned,learned))) {
                    refreshed=receiver!=sample->learned->receiver_tag||sky.adjustments!=sample->learned->adjustments;
                    learned=*sample->learned;
                    receiver=learned.receiver_tag;
                    // Substituting a receiver or moving the station alone
                    // must never offer an erasure as a new measurement.
                    auto comparable=baseline;
                    comparable.bind_receiver(receiver);
                    if(learned.site!=baseline.site||learned.radius_miles!=baseline.radius_miles)
                        comparable={};
                    saveable=prediction_learning_changed(learned,comparable);
                    sky.adjustments=learned.adjustments;
                    if(refreshed)redraw(true);
                }
                predictions(refreshed);
                f(F::recovery_status).text=sample->status;
                if(!sample->events.empty())f(F::recovery_results).text=std::move(sample->events);
                f(F::recovery_survey).text=sample->survey();
                rows=std::move(sample->rows);++revision;
            }
        }
        return done;
    }
};

Controller::Controller(matrix_ui::SatelliteHardware h,bool allow):impl_(std::make_unique<Impl>(std::move(h),allow)) {}
Controller::~Controller() {stop();}
void Controller::exchange(std::shared_ptr<satellite::ObservationExchange> models) {
    impl_->models=std::move(models);
}
void Controller::set_cq(std::string cq,std::string rx_lo) {
    auto& p=*impl_;
    if(p.busy())return;
    p.cq=valid_cq(cq)?std::move(cq):"";
    p.f(F::recovery_cq).text=p.cq.empty()?"Set in Templates":p.cq;
    p.f(F::recovery_probe).checked=false;
    p.lo_hz=number(rx_lo)*1.e6;
    if(p.visible)p.preview(false);
}
void Controller::show(bool visible,std::optional<satellite::Site> site,std::optional<unsigned> radius) {
    auto& p=*impl_;
    stop();p.visible=visible;p.available=false;
    if(!visible)return;
    p.chosen_station.reset();
    satellite::Predictions loaded;
    p.directory.clear();
    p.root.clear();
    p.history.clear();
    p.saved_simulation.clear();
    try {
        p.directory=satellite::display_prediction_directory();
        p.root=satellite::prediction_directory();
        loaded=satellite::load_latest(p.root);
    }
    catch(const std::exception&) {loaded.elements=satellite::builtin_elements();}
    if(!p.directory.empty()) {
        try {p.history=load_simulations(satellite::prediction_directory());}
        catch(const std::filesystem::filesystem_error&) {} // An unreadable archive cannot block recovery.
    }
    p.history_options();
    p.sky={};
    p.receiver=0;
    p.baseline=std::move(loaded);
    p.station_site(site.value_or(p.baseline.site.value_or(satellite::Site{30.503322,-97.801092,275})),
                   site&&radius?*radius:p.baseline.radius_miles);
    for(const auto& [id,e]:p.baseline.elements) {
        try {p.sky.orbits.try_emplace(id,p.baseline.tracking_orbit(id));}
        catch(const std::invalid_argument&) {} // A missing orbit cannot disable blind search.
    }
    p.cold_orbits.clear();p.simulated_utc=0.;
    if(p.discovery())p.show_unknowns();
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
    if(p.reviewed())return; // A saved forecast has a fixed clock and station.
    if(p.discovery()&&std::abs(p.last_prediction-p.last_map)>60.)p.predictions(true);
    if(!p.discovery()&&(p.live()||!p.cold())&&std::abs(p.last_prediction-p.last_map)>60.)p.predictions(true);
}
bool Controller::running() const {return impl_->busy();}
void Controller::stop() {
    auto& p=*impl_;
    p.f(F::recovery_probe).checked=false;
    if(!p.busy())return;
    p.worker.request_stop();p.worker.join();p.collect();
    if(p.discovery_radio()) {
        p.restore_unsaved();p.redraw(true);p.predictions(true);
    }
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
    const bool was_discovery=p.discovery();
    const bool was_live=p.live();
    const bool was_solar=p.solar();
    if(id==F::recovery_source&&p.solar()) {
        p.f(F::recovery_scenario).selected="intermittent";
        if(!p.targets_before_solar.empty())p.targets=std::move(p.targets_before_solar);
        p.targets_before_solar.clear();
    }
    field.selected=std::move(value);
    if(id==F::recovery_prediction_view) {p.predictions(true);return;}
    if(id==F::recovery_tle_target) {p.refresh_tle();++p.revision;return;}
    if(id==F::recovery_projection) {
        p.project_map();
        ++p.revision;return;
    }
    if(id==F::recovery_source) {
        p.receiver=0;
        p.saved_simulation.clear();p.receipt.clear();
        const bool now_discovery=p.discovery();
        if(!was_discovery&&now_discovery) {
            p.previous_radio=was_live;
            p.targets_before_discovery=p.targets;
            p.targets.clear();
        } else if(was_discovery&&!now_discovery) {
            if(p.previous_radio==p.live())p.targets=std::move(p.targets_before_discovery);
            p.targets_before_discovery.clear();
            std::erase_if(p.targets,[&](unsigned target){return !eligible(target,p.bands());});
        } else if(!now_discovery)p.targets.clear();
        p.power_options();p.focus.reset();p.cold_orbits.clear();p.simulated_utc=0.;
        if(now_discovery) {
            if(p.discovery_radio()) {
                // Require a new live plan, even after a fully armed simulation.
                p.f(F::recovery_no_hf).checked=true;
                p.f(F::recovery_tx_center).text.clear();
                p.f(F::recovery_tx_width).text.clear();
            }
            p.show_unknowns();
            p.f(F::recovery_probe).checked=false;
            p.f(F::recovery_maintain).checked=false;
            p.receipt.clear();p.progress.clear();
        }
    }
    if(id==F::recovery_scenario) {
        p.cold_orbits.clear();p.simulated_utc=0.;p.progress.clear();p.receipt.clear();
        p.focus.reset();
        if(!was_solar&&p.solar()) {
            p.targets_before_solar=p.targets;
            p.targets.clear();
            for(unsigned i=0;i<satellite::catalog().size();++i)
                if(satellite::catalog()[i].norad==7530)p.targets.push_back(i);
        } else if(was_solar&&!p.solar()) {
            p.targets=p.targets_before_solar;
            p.targets_before_solar.clear();
            std::erase_if(p.targets,[&](unsigned i){return !eligible(i,p.bands());});
        }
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
void Controller::edit(F id,std::string value) {
    auto& p=*impl_;
    if(id==F::recovery_tle_number) {
        if(p.visible&&p.f(id).enabled&&value.size()<=5) {
            p.f(id).text=std::move(value);p.refresh_tle();++p.revision;
        }
        return;
    }
    if(!p.visible||p.busy()||!p.discovery()||
       (id!=F::recovery_center&&id!=F::recovery_width&&id!=F::recovery_tx_center&&id!=F::recovery_tx_width)||
       !p.f(id).enabled)return;
    if(p.f(id).text==value)return;
    p.f(F::recovery_probe).checked=false;
    p.f(id).text=std::move(value);
    p.preview(false);
}
void Controller::toggle(F id,bool checked) {
    auto& p=*impl_;
    if(!p.visible||(id!=F::recovery_probe&&id!=F::recovery_maintain&&id!=F::recovery_no_hf)||!p.f(id).enabled||
       p.f(id).checked==checked)return;
    if(p.busy()) {stop();return;}
    p.f(id).checked=checked;
    // Changing the run duration always requires an explicit re-arm.
    if(id!=F::recovery_probe)p.f(F::recovery_probe).checked=false;
    p.preview();
}
void Controller::activate(C c) {
    if(!enabled(c))return;
    if(c==C::recovery_export_tle)impl_->save_tle();
    else if(c==C::recovery_save)impl_->save();
    else if(c==C::recovery_discard) {
        impl_->station_site(impl_->sky.site,impl_->learned.radius_miles);
        impl_->receipt="Unsaved observations discarded. Saved files unchanged.";
        impl_->redraw(true);impl_->preview();
    }
    else if(c==C::recovery_clear) {
        if(impl_->simulated()&&impl_->discovery()) {
            impl_->show_unknowns();impl_->saved_simulation.clear();impl_->redraw(true);
        }
        impl_->preview();
    }
    else if(running())stop();
    else impl_->launch();
}
bool Controller::enabled(C c) const {
    const auto& p=*impl_;
    if(!p.visible)return false;
    if(c==C::recovery_export_tle)return !p.directory.empty()&&p.tle.has_value();
    if(c==C::recovery_save&&p.simulated())return !p.directory.empty()&&p.new_simulation;
    if(c==C::recovery_save&&p.discovery())return std::ranges::any_of(p.found,[&](const auto& f){return p.unsaved(f);});
    if(c==C::recovery_save)return p.live()&&p.saveable;
    if(c==C::recovery_discard)return p.live()&&p.saveable&&!running();
    if(c==C::recovery_clear)return !running();
    return c==C::recovery_start&&(running()||impl_->problem().empty());
}
std::string Controller::command_label(C c) const {
    if(c==C::recovery_export_tle)return "Save TLE";
    if(c==C::recovery_save)return "Save predictions";
    if(c==C::recovery_discard)return "Discard unsaved";
    if(c==C::recovery_clear)return "Clear evidence";
    return running()?"Stop · disarm":impl_->armed()&&(impl_->live()||impl_->discovery_radio())?"Start RX + TX":"Start search";
}
std::uint64_t Controller::revision() const {return impl_->revision;}
BitmapSource Controller::bitmap() const {return impl_->map.bitmap(false,impl_->learned.radius_miles);}
BitmapSource Controller::survey_plot() const {return plot(impl_->rows);}
std::string Controller::survey_caption() const {
    return "Low → high  ·  dark unvisited  ·  blue visited  ·  amber candidate  ·  green decoded  ·  white latest dial + 1.5 kHz";
}
void Controller::adopt_destination(const StationDestination& destination) {
    auto& p=*impl_;
    if(!destination.applied()||destination.chosen<=p.destination_chosen)return;
    p.destination_chosen=destination.chosen;
    const auto before=p.map.revision();
    std::optional<matrix_ui::MapReception> reception;
    if(destination.site)reception=matrix_ui::MapReception{*destination.site,destination.radius_miles};
    p.map.set_reception(std::move(reception));
    if(before!=p.map.revision())++p.revision;
}
std::optional<ScanStation> Controller::scan_station() const {
    const auto& p=*impl_;
    return p.visible?p.chosen_station:std::nullopt;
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
            p.station_site(*site,p.learned.radius_miles);
            p.chosen_station=ScanStation{*site,p.learned.radius_miles,std::chrono::steady_clock::now()};
            p.f(F::recovery_probe).checked=false;
            p.redraw(true);p.preview();
        }
    } else if(auto i=p.map.target(x,y,w,h))p.change_target(*i);
}
bool Controller::finish_rotation() {
    if(!impl_->map.finish_rotation())return false;
    ++impl_->revision;
    return true;
}
bool Controller::map_drag(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t rev,bool motion) {
    auto& p=*impl_;
    if(!p.visible||!p.map.drag(x,y,w,h,rev,motion,false))return false;
    ++p.revision;
    return true;
}
std::string Controller::caption() const {
    if(impl_->discovery())return "Anonymous orbit estimates · geometric visibility ≥3° · select a fit for Predictions";
    return "Current prediction only · click to select · right-click for local site · simulation uses independent arcs";
}
}
