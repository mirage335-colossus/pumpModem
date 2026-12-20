#include "satellite_panel.hpp"
#include "../legacy/world_map.hpp"
#include "datapump/matrix/modem.hpp"
#include "datapump/satellite/region.hpp"
#include "datapump/satellite/traffic.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace datapump::gui::matrix_ui {
namespace {
using namespace satellite;
using F=ui::Field;
using C=ui::Command;
using Tone=ui::TextTone;
constexpr double c=299792.458; // km/s
constexpr double day=86400;
constexpr double audio_hz=matrix::grid_center_hz;
std::string number(double x,int digits=0) {
    std::ostringstream s;s.imbue(std::locale::classic());
    s<<std::fixed<<std::setprecision(digits)<<x;
    return s.str();
}
double parse(std::string_view text,double limit,const char* label) {
    if(text.starts_with('+'))text.remove_prefix(1);
    double value{};
    const auto [p,ec]=std::from_chars(text.data(),text.data()+text.size(),value);
    if(ec!=std::errc{}||p!=text.data()+text.size()||!std::isfinite(value)||std::abs(value)>limit)
        throw std::invalid_argument(std::string("Check ")+label);
    return value;
}
std::string clock_text(double utc) {
    const int t=static_cast<int>(std::fmod(utc,86400));
    std::ostringstream s;s<<std::setfill('0')<<std::setw(2)<<t/3600<<':'<<std::setw(2)<<t/60%60
                          <<':'<<std::setw(2)<<t%60<<" UTC";
    return s.str();
}
std::string key(std::size_t i) {return "mode-"+std::to_string(i);}
}

double SatellitePanel::now() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}
SatellitePanel::SatellitePanel(std::span<ui::FieldState> fields):fields_(fields),entries_(catalog().size()) {
    auto& operation=field(F::satellite_operation);
    operation.options={{"preview","Map only"},{"track","Track Matrix"},{"listen","Listen only"},
                       {"scan","Search bands"},{"beacon","Follow beacon"}};
    operation.selected="preview";
    auto& radius=field(F::satellite_radius);
    for(auto mi:region_miles)radius.options.push_back({std::to_string(mi),std::to_string(mi)+" mi"});
    radius.selected="5";
    auto& speed=field(F::satellite_speed);
    for(int n:{1,5,10,25,50,100,250,500,1000})
        speed.options.push_back({std::to_string(n),std::to_string(n)+"×"});
    speed.selected=std::to_string(speed_);
    auto& rig=field(F::satellite_rig);
    rig.options={{"auto","IC-7100 USB"},{"manual","Manual dials"}};
    rig.selected="auto";
    auto& target=field(F::satellite_target);
    target.options={{"auto","Auto · enabled"}};
    target.selected="auto";
    for(std::size_t i=0;i<entries_.size();++i)
        target.options.push_back({key(i),std::string(catalog()[i].name)});
    auto& gain=field(F::satellite_gain);
    for(int db:{-12,-9,-6,-3,0,1,2,3,4,5,6,7,8,9,10,12,15,18,20,24,30,36,40})
        gain.options.push_back({std::to_string(db),std::to_string(db)+" dB"});
    gain.selected="0";
    auto& power=field(F::satellite_power);
    power.options={{"0.000001","1 µW"},{"0.00003","30 µW"},{"0.001","1 mW"},{"0.002","2 mW"},
        {"0.01","10 mW"},{"0.05","50 mW"},{"0.1","100 mW"},{"0.5","500 mW"},{"1","1 W"},
        {"2","2 W"},{"4","4 W"},{"5","5 W"},{"10","10 W"},{"15","15 W"},{"20","20 W"},
        {"25","25 W"},{"30","30 W"},{"35","35 W"},{"40","40 W"},{"50","50 W"},{"75","75 W"},{"100","100 W"}};
    power.selected="40";
    auto& margin=field(F::satellite_margin);
    for(int db=0;db<=30;++db)
        margin.options.push_back({std::to_string(db),std::to_string(db)+" dB"});
    margin.selected="13";
    for(auto f:{F::satellite_directory,F::satellite_import,F::satellite_feedback})field(f).visible=false;
    field(F::satellite_altitude).text="0";
    field(F::satellite_rx_lo).text="0";
    field(F::satellite_tx_lo).text="0";
    field(F::satellite_offset).text="Auto";
    field(F::satellite_status).text="Right-click the map or enter your station coordinates.";
}
void SatellitePanel::initialize() {
    if(initialized_)return;
    predictions_.elements=builtin_elements();
#ifndef __EMSCRIPTEN__
    field(F::satellite_directory).text="Local directory unavailable";
    try {
        field(F::satellite_directory).text=display_prediction_directory();
        predictions_=load_latest(prediction_directory());
        if(!predictions_.warnings.empty())notice_=predictions_.warnings.front();
    } catch(const std::filesystem::filesystem_error& e) {notice_=e.code().message();}
      catch(const std::exception& e) {notice_=e.what();}
#else
    field(F::satellite_directory).text="Native app only";
#endif
    // A snapshot from an older release may predate a new catalog member.
    predictions_.elements.merge(builtin_elements());
    field(F::satellite_radius).selected=std::to_string(predictions_.radius_miles);
    if(predictions_.site)set_site(*predictions_.site);
    rebuild();
    initialized_=true;
}
void SatellitePanel::rebuild() {
    std::map<int,Orbit> next;
    for(const auto& [id,el]:predictions_.elements)next.try_emplace(id,el.line1,el.line2);
    orbits_=std::move(next);
    reset_observations();
    if(predictions_.site)for(std::size_t i=0;i<entries_.size();++i) {
        const auto& mode=catalog()[i];
        const auto found=predictions_.observations.find(mode.norad);
        if(found==predictions_.observations.end())continue;
        for(const auto& sample:found->second)if(sample.beacon_hz==mode.beacon_hz)
            entries_[i].recovery.seed(orbits_.at(mode.norad),*predictions_.site,sample.beacon_hz,
                                      sample.utc,sample.received_rf_hz);
    }
}
void SatellitePanel::commit_link(std::optional<double> accepted,std::string error) {
    if(accepted_channel_==accepted&&link_error_==error)return;
    accepted_channel_=accepted;
    link_error_=std::move(error);
    if(!accepted&&field(F::satellite_operation).selected=="track")release();
    dirty_=true;
}
std::string SatellitePanel::console_notice() const {
    if(!link_error_.empty())return link_error_;
    if(monitoring_) {
        const auto& operation=field(F::satellite_operation).selected;
        if(operation=="scan"||operation=="beacon"||operation=="listen")return "Satellite survey · verify TX dial and split";
        if(field(F::satellite_rig).selected=="auto")return monitor_->status();
    }
    if(radio_was_set_)return "Satellite tuning stopped · verify radio dials and split";
    if(channel_&&field(F::satellite_rig).selected=="auto"&&device_.empty())return "No USB port · set dials manually";
    return {};
}
void SatellitePanel::release() {
    if(monitoring_) {
        tap_.set({});
        monitor_->stop();
        monitoring_=false;
    }
}
void SatellitePanel::stop() {
    release();
    simulation_.reset();
    simulated_={};
    active_.reset();channel_.reset();dirty_=true;
    field(F::satellite_operation).selected="preview";
}
void SatellitePanel::source_changed() {
    // Neither a simulated tune request nor its diagnostic marks can cross
    // the boundary to the real serial port or prediction history.
    stop();
    for(auto& e:entries_){e.evidence=0;e.observed=0;e.source.clear();e.last_use=0;}
    simulating_=false;simulated_utc_=wall_utc_=rate_start_=0;achieved_=0;
    last_tick_=last_map_=0;
}
void SatellitePanel::reset_observations() {
    ++context_revision_;
    simulation_.reset();
    simulated_={};
    release();
    for(auto& e:entries_) {
        e.evidence=0;e.observed=0;e.source.clear();e.recovery.reset();
        e.last_use=0;
    }
    active_.reset();dirty_=true;
}
void SatellitePanel::set_radius(unsigned miles) {
    predictions_.radius_miles=miles;
    field(F::satellite_radius).selected=std::to_string(miles);
    simulation_.reset();
    release();
    error("Station radius "+std::to_string(miles)+" mi · center unchanged.");
}
void SatellitePanel::set_site(Site site) {
    const auto previous=predictions_.site;
    if(previous&&std::abs(previous->latitude_deg-site.latitude_deg)<=5.1e-8&&
       std::abs(previous->longitude_deg-site.longitude_deg)<=5.1e-8&&
       std::abs(previous->altitude_m-site.altitude_m)<=.0051) {
        site=*previous; // Re-applying rounded editor values preserves the saved fit's exact site.
    } else {
        predictions_.adjustments.clear();predictions_.observations.clear();
        reset_observations();
    }
    predictions_.site=site;
    field(F::satellite_latitude).text=number(site.latitude_deg,7);
    field(F::satellite_longitude).text=number(site.longitude_deg,7);
    field(F::satellite_altitude).text=number(site.altitude_m,2);
}
void SatellitePanel::error(std::string message) {
    notice_=std::move(message);
    field(F::satellite_feedback).text=notice_;
    dirty_=true;
}
void SatellitePanel::import(std::string_view text) {
    initialize();
    auto revised=predictions_;
    const int count=import_elements(revised,text);
    predictions_=std::move(revised);
    rebuild();
    error("Imported "+std::to_string(count)+" orbit(s). Save to keep them.");
}
void SatellitePanel::activate(C command) {
    try {
        initialize();
        if(command==C::satellite_show_pass||command==C::satellite_show_gpredict) {
            const bool files=command==C::satellite_show_gpredict;
            for(auto f:{F::satellite_directory,F::satellite_import,F::satellite_feedback})field(f).visible=files;
            field(F::satellite_status).visible=!files;
            if(field(F::satellite_feedback).text.empty())
                field(F::satellite_feedback).text=notice_.empty()?"Open or paste elements. Save to keep changes.":notice_;
            return;
        }
        if(command==C::satellite_set_site) {
            const Site site{parse(field(F::satellite_latitude).text,90,"latitude"),
                parse(field(F::satellite_longitude).text,180,"longitude"),
                parse(field(F::satellite_altitude).text,10000,"height in metres")};
            if(site.altitude_m < -500)throw std::invalid_argument("Height must be at least -500 m");
            const auto& offset=field(F::satellite_offset).text;
            std::optional<double> value;
            if(offset!="Auto"&&offset!="auto"&&!offset.empty())value=parse(offset,250000,"uplink offset in Hz");
            const auto rx=parse(field(F::satellite_rx_lo).text,10489000000.,"QO-100 receive LO");
            const auto tx=parse(field(F::satellite_tx_lo).text,2399000000.,"QO-100 transmit LO");
            if(rx<0||tx<0)throw std::invalid_argument("Use positive low-side converter frequencies");
            const auto& port=field(F::satellite_serial).text;
            if(port!=device_||rx!=rx_lo_||tx!=tx_lo_)release();
            device_=port;
            rx_lo_=rx;tx_lo_=tx;
            set_site(site);custom_offset_=value;
            if(!value)field(F::satellite_offset).text="Auto";
            error("Station set. Save predictions to remember this location.");
        } else if(command==C::satellite_save) {
            const auto path=save_predictions(prediction_directory(),predictions_,now());
            error("Saved "+path.filename().string());
        } else if(command==C::satellite_load)import(field(F::satellite_import).text);
    } catch(const std::filesystem::filesystem_error& e) {error("Prediction file error · "+e.code().message());}
      catch(const std::exception& e) {error(e.what());}
}
bool SatellitePanel::select(F f,std::string_view id) {
    if(f==F::satellite_list) {
        for(std::size_t i=0;i<entries_.size();++i)if(id==key(i)) {
            simulation_.reset();
            auto& e=entries_[i];e.enabled=!e.enabled;
            if(!e.enabled&&field(F::satellite_target).selected==id)field(F::satellite_target).selected="auto";
            error(std::string(catalog()[i].name)+(e.enabled?" enabled":" disabled"));
            return true;
        }
        return false;
    }
    auto& state=field(f);
    if(std::ranges::none_of(state.options,[&](const auto& o){return o.enabled&&o.id==id;}))return false;
    if(f==F::satellite_target)
        for(std::size_t i=0;i<entries_.size();++i)if(id==key(i))entries_[i].enabled=true;
    if(state.selected==id)return false;
    state.selected=id;
    if(f==F::satellite_radius) {
        set_radius(static_cast<unsigned>(std::stoul(state.selected)));
        return true;
    }
    if(f==F::satellite_speed) {
        speed_=static_cast<unsigned>(std::stoul(state.selected));
        wall_utc_=rate_start_=0;achieved_=0;dirty_=true;
        return true;
    }
    if(f==F::satellite_gain||f==F::satellite_power||f==F::satellite_margin) {
        accepted_channel_.reset();
        dirty_=true;
        return true;
    }
    simulation_.reset();simulated_={};rate_start_=0;
    release();active_.reset();notice_.clear();dirty_=true;
    return true;
}
void SatellitePanel::click(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool right) {
    if(revision!=revision_||dirty_||!initialized_)return;
    if(right) {
        if(auto site=satellite_site(x,y,w,h)) {
            const auto viewport=legacy_ui::map_viewport(w,h);
            if(predictions_.site&&same_region_click(*predictions_.site,*site,viewport.width,viewport.height)) {
                auto it=std::ranges::find(region_miles,predictions_.radius_miles);
                if(it==region_miles.end()||++it==region_miles.end())it=region_miles.begin();
                set_radius(*it);
                return;
            }
            site->altitude_m=predictions_.site.value_or(Site{}).altitude_m;
            set_site(*site);
            set_radius(region_miles.front());
            error("Map position applied. Refine coordinates and height for tracking.");
        }
    } else if(auto pin=satellite_hit(pins_,x,y,w,h))select(F::satellite_list,key(pin_indices_.at(*pin)));
}
BitmapSource SatellitePanel::map() const {return satellite_map(pins_,predictions_.site,predictions_.radius_miles);}
Adjustment SatellitePanel::correction(int id,double utc) const {
    auto it=predictions_.adjustments.find(id);
    // Limit station-fit extrapolation and never rewrite its parent orbit epoch.
    if(it!=predictions_.adjustments.end()&&std::abs(utc-it->second.reference_utc)<=7*day)return it->second;
    return {};
}
std::optional<Position> SatellitePanel::position(std::size_t i,double utc) const {
    const int id=catalog()[i].norad;
    return adjusted_position(orbits_.at(id),utc,predictions_.site.value_or(Site{}),correction(id,utc));
}
double SatellitePanel::offset(std::size_t i) const {
    return custom_offset_.value_or(catalog()[i].norad==43700?-150000.:0.);
}
void SatellitePanel::choose(double utc,bool transmitting,bool automatic_usb) {
    // Never hand a queued or in-progress Matrix transmission to a different relay.
    if(transmitting)return;
    const auto& operation=field(F::satellite_operation).selected;
    const auto& target=field(F::satellite_target).selected;
    const bool survey=operation=="scan",beacon=operation=="beacon",listen=operation=="listen";
    needs_converter_=false;
    std::vector<Candidate> candidates;
    if(predictions_.site)for(std::size_t i=0;i<entries_.size();++i) {
        const auto& e=entries_[i];
        if(!e.enabled||!e.position||(target!="auto"&&key(i)!=target))continue;
        if(beacon&&catalog()[i].beacon_hz==0)continue;
        const auto bounds=region_bounds(*e.position,predictions_.radius_miles);
        const double allowance=(listen||beacon)?bounds.elevation_error_deg:0.;
        if(!survey&&target=="auto"&&e.position->elevation_deg+allowance<0)continue;
        // Direct microwave dials cannot be commanded on this radio. Leave
        // manual and explicitly pinned choices to the operator.
        const auto& m=catalog()[i];
        if(automatic_usb&&target=="auto"&&m.norad==43700) {
            const auto covered=[](double hz) {
                return (hz>=30000&&hz<200000000)||(hz>=400000000&&hz<=470000000);
            };
            const double rx=(listen?listening_center_hz(m):beacon?m.beacon_hz:m.downlink_hz+(survey?0:offset(i)))-rx_lo_;
            if(!covered(rx)||(!listen&&!beacon&&!survey&&!covered(m.uplink_hz+offset(i)-tx_lo_))) {
                needs_converter_=true;continue;
            }
        }
        candidates.push_back({i,e.position->elevation_deg,e.last_use});
    }
    const auto choice=select_window(candidates,utc,survey,active_,since_);
    const auto next=choice.index;
    if(survey&&next&&(scan_time_!=choice.tile_time||active_!=next||dirty_||beacon_tile_!=choice.beacon_tile)) {
        beacon_tile_=choice.beacon_tile;
        scan_time_=choice.tile_time;scan_slope_=0;
        const auto after=position(*next,utc+1);
        if(after)scan_slope_=-catalog()[*next].downlink_hz*
            (after->range_rate_km_s-entries_[*next].position->range_rate_km_s)/c;
    }
    if(next!=active_) {
        release();active_=next;since_=utc;last_map_=0;
    }
    if(active_)entries_[*active_].last_use=utc;
}
void SatellitePanel::collect_fit() {
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    using namespace std::chrono_literals;
    if(!fit_.valid()||fit_.wait_for(0s)!=std::future_status::ready)return;
    const bool current=fit_revision_==context_revision_;
    try {
        const auto result=fit_.get();
        if(current&&fit_mode_<entries_.size()&&catalog()[fit_mode_].norad==fit_norad_&&
           predictions_.finish_validation(fit_norad_,result)) {
            error(std::string(catalog()[fit_mode_].name)+(result?
                " · later pass supports a local correction. Save to keep it.":
                " · later fit rejected. Reverted to original elements. Save to keep this change."));
        }
    } catch(const std::exception& e) {
        if(current)error(std::string("Passive fit failed · ")+e.what());
    }
#endif
}
void SatellitePanel::observe(double utc) {
    if(!monitoring_||!predictions_.site)return;
    for(const auto& r:monitor_->take()) {
        if(r.mode_index>=entries_.size()||r.mode_index!=active_)continue;
        const auto& d=r.detection;
        if(!std::isfinite(d.utc)||d.utc>utc+1||utc-d.utc>90||!std::isfinite(d.audio_hz))continue;
        const auto& m=catalog()[r.mode_index];
        const double rf=r.dial_hz+d.audio_hz+(m.norad==43700?rx_lo_:0.);
        auto& e=entries_[r.mode_index];
        const auto p=position(r.mode_index,d.utc);
        if(!p)continue;
        const double q=1-p->range_rate_km_s/c;
        const bool scan=field(F::satellite_operation).selected=="scan";
        const bool beacon=field(F::satellite_operation).selected=="beacon";
        const double center=scan?m.downlink_hz:m.downlink_hz*q;
        const double guard=scan?m.downlink_hz*30e-6:500.;
        const bool relay=std::abs(rf-center)<=m.bandwidth_hz*.5+guard;
        const bool reference=m.beacon_hz>0&&d.kind==Detection::power&&
            std::abs(rf-(scan?m.beacon_hz:m.beacon_hz*q))<=(scan?m.beacon_hz*30e-6+500:500.);
        if(!reference&&!relay)continue;
        const int level=d.kind==Detection::power?1:2;
        if(level>=e.evidence||d.utc-e.observed>900) {
            e.evidence=level;e.observed=d.utc;
            e.source=d.kind==Detection::ft8?"FT8":d.kind==Detection::ft4?"FT4":"Power "+number(d.snr_db)+" dB";
        }
        // A relayed FT signal has an unknown transmitting station, its own
        // Doppler and possibly active compensation. Never fit its RF as CW.
        if(reference&&(beacon||(scan&&beacon_tile_))&&m.norad!=43700) {
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
            auto fit=e.recovery.prepare(orbits_.at(m.norad),*predictions_.site,m.beacon_hz,d.utc,rf);
            if(fit&&!fit_.valid()) {
                fit_revision_=context_revision_;fit_norad_=m.norad;fit_mode_=r.mode_index;
                try {
                    fit_=std::async(std::launch::async,std::move(fit));
                } catch(const std::exception& ex) {
                    error(std::string("Cannot start passive fit · ")+ex.what());
                }
            }
#else
            // Browser and fiber builds have no independent worker for this fit.
            e.recovery.seed(orbits_.at(m.norad),*predictions_.site,m.beacon_hz,d.utc,rf);
#endif
            auto& records=predictions_.observations[m.norad];
            // AO-7 modes share an orbit but use different beacon frequencies.
            std::erase_if(records,[&](const auto& sample){return sample.beacon_hz==m.beacon_hz;});
            for(const auto& [t,f]:e.recovery.samples())records.push_back({m.beacon_hz,t,f});
            std::ranges::sort(records,{},&BeaconSample::utc);
            const auto duplicates=std::ranges::unique(records,{},&BeaconSample::utc);
            records.erase(duplicates.begin(),duplicates.end());
            if(records.size()>96)records.erase(records.begin(),records.end()-96);
            if(records.empty())predictions_.observations.erase(m.norad);
        }
    }
}
void SatellitePanel::refresh_map(double utc) {
    pins_.clear();pin_indices_.clear();
    auto& list=field(F::satellite_list);list.records.clear();list.selected.clear();
    for(std::size_t i=0;i<entries_.size();++i) {
        auto& e=entries_[i];const auto& m=catalog()[i];
        if(e.observed>utc+1||utc-e.observed>900)e.evidence=0;
        if(e.position) {
            const auto& p=*e.position;
            MapSatellite pin{std::string(m.name),p.latitude_deg,p.longitude_deg,p.altitude_km,
                             e.enabled,i==active_,e.evidence,{}};
            const double dt=std::min(7200.,orbits_.at(m.norad).period_seconds())/120;
            for(int j=-30;j<=90;++j)
                if(auto pos=position(i,utc+j*dt))pin.track.push_back({pos->latitude_deg,pos->longitude_deg,0});
            pins_.push_back(std::move(pin));pin_indices_.push_back(i);
        }
        ui::Record row;row.id=key(i);
        row.cells.push_back({e.evidence?"+":"X",7,0,18,33,18,
            e.evidence==2?Tone::positive:e.evidence==1?Tone::caution:Tone::alert,true});
        const std::string title=(i==active_?"> ":"")+std::string(m.name)+(e.enabled?"   ON":"   OFF");
        row.cells.push_back({title,30,0,158,20,13,e.enabled?Tone::normal:Tone::muted,true});
        row.cells.push_back({e.evidence?e.source+" "+clock_text(e.observed):"Unconfirmed",195,0,-5,20,12});
        std::string line="Orbit unavailable";
        if(e.position) {
            auto& p=*e.position;
            line=predictions_.site?"Az "+number(p.azimuth_deg)+"°   El "+number(p.elevation_deg,1)+"°   "+
                number(p.range_km)+" km":"Set station for az/el";
        }
        const double age=(utc-orbits_.at(m.norad).epoch_utc())/day;
        line+="   ·   TLE "+number(age,1)+" d";
        row.cells.push_back({line,30,16,-6,17,12,age<0||age>7?Tone::caution:Tone::muted});
        list.records.push_back(std::move(row));
    }
    ++revision_;last_map_=utc;
}
void SatellitePanel::advance_simulation(double wall) {
    // Map playback is free-running. When receiving, the DSP worker owns
    // elapsed simulated time and cannot be outrun by display refreshes.
    if(!simulated_utc_)simulated_utc_=wall;
    const double elapsed=wall_utc_?std::clamp(wall-wall_utc_,0.,1.):0.;
    wall_utc_=wall;
    const auto& operation=field(F::satellite_operation).selected;
    const bool survey=operation=="listen"||operation=="scan"||operation=="beacon";
    if(survey&&predictions_.site) {
        if(!simulation_) {
            SurveySetup setup;
            setup.site=*predictions_.site;
            setup.radius_miles=predictions_.radius_miles;
            setup.operation=operation;
            setup.orbits=orbits_;
            setup.adjustments=predictions_.adjustments;
            for(std::size_t i=0;i<entries_.size();++i) {
                setup.enabled.push_back(entries_[i].enabled);
                if(field(F::satellite_target).selected==key(i))setup.target=i;
            }
            simulation_=std::make_unique<SurveySimulation>(std::move(setup),simulated_utc_);
            rate_start_=0;
        }
        simulated_=simulation_->advance(elapsed,speed_);
        if(simulated_.utc>0)simulated_utc_=simulated_.utc;
        active_=simulated_.selection.index;
        scan_time_=simulated_.selection.tile_time;
        beacon_tile_=simulated_.selection.beacon_tile;
        for(std::size_t i=0;i<simulated_.evidence.size();++i) {
            const auto& d=simulated_.evidence[i];
            auto& e=entries_[i];
            if(!d)continue;
            // A decode arrives after its burst midpoint. A newer power hit
            // from the same burst must not mask that stronger evidence.
            const int level=d->kind==Detection::power?1:2;
            if(level<=e.evidence&&d->utc<=e.observed)continue;
            if(level<e.evidence&&d->utc-e.observed<=900)continue;
            e.evidence=level;e.observed=d->utc;
            e.source=d->kind==Detection::ft4?"Sim FT4":d->kind==Detection::ft8?"Sim FT8":"Sim "+number(d->snr_db)+" dB";
        }
    } else simulated_utc_+=elapsed*speed_;
    if(!rate_start_||wall<rate_start_) {
        rate_start_=wall;rate_origin_=simulated_utc_;achieved_=0;
    } else if(wall-rate_start_>=1.) {
        achieved_=(simulated_utc_-rate_origin_)/(wall-rate_start_);
        rate_start_=wall;rate_origin_=simulated_utc_;
    }
}
bool SatellitePanel::poll(double utc,bool visible,bool live,bool transmitting,
                          std::optional<double> matrix_radius_hz) {
    collect_fit();
    const auto& operation=field(F::satellite_operation).selected;
    const bool preview=operation=="preview";
    const bool simulate=field(F::matrix_source).selected=="simulation";
    if(simulate)live=false;
    field(F::satellite_speed).enabled=simulate;
    if(!visible&&preview&&!monitoring_&&!channel_) {wall_utc_=rate_start_=0;return false;}
    if(!dirty_&&simulate==simulating_&&utc>=last_tick_&&utc-last_tick_<(simulate?.08:preview?1.:.20))return false;
    last_tick_=utc;
    try {
        initialize();
        simulating_=simulate;
        if(simulate) {
            release();
            advance_simulation(utc);
            utc=simulated_utc_;
        } else observe(utc);
        bool stale=false;
        for(std::size_t i=0;i<entries_.size();++i) {
            entries_[i].position=position(i,utc);
            const double age=utc-orbits_.at(catalog()[i].norad).epoch_utc();
            if(entries_[i].enabled&&(age<0||age>7*day))stale=true;
        }
        if(!simulation_)choose(utc,transmitting,live&&field(F::satellite_rig).selected=="auto");
        channel_.reset();
        std::ostringstream s;s.imbue(std::locale::classic());
        if(simulate) {
            s<<"Simulation · target "<<speed_<<"×";
            if(achieved_>0)s<<" · actual "<<number(achieved_,1)<<"×";
            s<<'\n';
            const auto date=std::chrono::year_month_day{std::chrono::floor<std::chrono::days>(
                std::chrono::sys_seconds{std::chrono::seconds{static_cast<long long>(utc)}})};
            s<<int(date.year())<<'-'<<std::setfill('0')<<std::setw(2)<<unsigned(date.month())
             <<'-'<<std::setw(2)<<unsigned(date.day())<<" · simulated UTC\n";
            if(simulation_)s<<"Decoded FT4 "<<simulated_.ft4<<" · FT8 "<<simulated_.ft8<<" · power "<<simulated_.power<<'\n';
            if(!simulated_.error.empty())s<<simulated_.error<<'\n';
        }
        if(!notice_.empty())s<<notice_<<'\n';
        if(!link_error_.empty())s<<link_error_<<'\n';
        if(needs_converter_)s<<"Auto skips QO-100 · set compatible converter LOs or choose Manual dials.\n";
        if(stale)s<<"Old or future elements · import a new Gpredict file or use Search bands.\n";
        if(active_&&entries_[*active_].position) {
            const auto i=*active_;
            const auto& m=catalog()[i];const auto& p=*entries_[i].position;
            const bool scan=operation=="scan",beacon=operation=="beacon",listen=operation=="listen";
            const double q=1-p.range_rate_km_s/c;
            const double x=offset(i);
            const double down=listen?listening_center_hz(m):beacon?m.beacon_hz:m.downlink_hz+(m.inverting?-x:x);
            const double up=m.uplink_hz+x;
            const double rx_lo=m.norad==43700?rx_lo_:0.;
            const double tx_lo=m.norad==43700?tx_lo_:0.;
            const double scan_rf=scan&&beacon_tile_?scan_beacon_hz(m,scan_time_):scan_center_hz(m,scan_time_);
            const auto bounds=region_bounds(p,predictions_.radius_miles);
            const double guard=down*bounds.rate_error_km_s/c;
            const auto anchor=listen?position(i,40*std::floor(utc/40)):std::nullopt;
            const double window_guard=anchor?down*region_bounds(*anchor,predictions_.radius_miles).rate_error_km_s/c:guard;
            const double extra=listen?listening_offset(window_guard,utc):0;
            const double dial=simulation_&&simulated_.rx_hz>0?simulated_.rx_hz:
                              scan?scan_rf-1500:down*q-audio_hz+extra;
            const RigPlan plan{std::round(dial-rx_lo),
                               std::round(up/q+(m.inverting?audio_hz:-audio_hz)-tx_lo),m.inverting,scan||beacon||listen};
            if(operation=="track")channel_=up;
            s<<clock_text(utc)<<"   "<<m.name<<"   "<<number(p.range_rate_km_s,3)<<" km/s   "
                <<number(p.elevation_deg,1)<<"° elevation\nUSB RX "<<number(plan.rx_dial_hz)<<" Hz";
            if(!plan.receive_only)s<<"   "<<(m.inverting?"LSB":"USB")<<" TX "<<number(plan.tx_dial_hz)
                <<" Hz   ·   Matrix "<<number(up)<<" Hz";
            else s<<(listen?"   ·   listening":beacon||(scan&&beacon_tile_)?"   ·   beacon search":"   ·   passband search");
            const double up_error=up*bounds.rate_error_km_s/c/(q*(q-bounds.rate_error_km_s/c));
            s<<'\n'<<predictions_.radius_miles<<" mi · site Doppler RX ±"<<number(std::ceil(guard))<<" Hz";
            if(!plan.receive_only)s<<" · TX ±"<<number(std::ceil(up_error))<<" Hz";
            if(p.elevation_deg<bounds.elevation_error_deg)s<<" · horizon varies";
            if(listen&&window_guard>1000)s<<" · sweep "<<number(extra)<<" Hz";
            if(operation=="track"&&accepted_channel_==channel_&&matrix_radius_hz) {
                s<<"\nMatrix carrier search ±"<<number(*matrix_radius_hz,2)<<" Hz";
                if(guard>*matrix_radius_hz)s<<" · site error alone may exceed search";
            }
            if(auto it=predictions_.observations.find(m.norad);it!=predictions_.observations.end())
                s<<"   ·   "<<it->second.size()<<" reference samples";
            s<<'\n';
            if(!plan.receive_only&&std::abs(x)+1200>m.bandwidth_hz/2)
                s<<"Check offset and occupied bandwidth against the passband.\n";
            if(!plan.receive_only&&up>=400e6&&up<470e6&&
               parse(field(F::satellite_power).selected,100,"power")>35)
                s<<"Check actual output · IC-7100 rated up to 35 W on 430 MHz.\n";
            if(transmitting&&plan.receive_only) {
                release();s<<"Survey paused during Matrix TX. Check the radio dials and split.\n";
            } else if(simulate&&simulation_) {
                s<<"Synthetic receive audio · no radio I/O\n";
                if(m.norad==24278&&listen&&field(F::satellite_target).selected!="auto")
                    s<<"FO-29 · historical FT4/FT8 test only.\n";
            } else if(live&&channel_&&accepted_channel_!=channel_) {
                release();s<<"Automatic tuning paused until Matrix accepts this channel and budget.\n";
            } else if(!preview&&live&&field(F::satellite_rig).selected=="auto"&&device_.empty()) {
                release();s<<"Enter the IC-7100 USB serial port and Apply, or select Manual dials.\n";
            } else if(!preview&&live) {
                if(!monitor_)monitor_=std::make_shared<Monitor>();
                if(!monitoring_) {
                    tap_.set([listener=monitor_](std::span<const float> pcm,std::uint32_t rate){listener->audio(pcm,rate);});
                    monitoring_=true;
                }
                const auto next=position(i,utc+1.);
                const double slope=next?-down*(next->range_rate_km_s-p.range_rate_km_s)/c:0;
                if(field(F::satellite_rig).selected=="auto")radio_was_set_=true;
                monitor_->tune(i,plan,scan?scan_slope_:0,field(F::satellite_rig).selected=="auto",scan?0:slope,device_);
                s<<monitor_->status()<<'\n';
            } else {
                release();
                s<<(preview?"Map only · no radio commands":"Simulation · select Live audio to tune")<<'\n';
            }
            if(auto it=predictions_.adjustments.find(m.norad);it!=predictions_.adjustments.end()) {
                const auto& a=it->second;
                s<<(std::abs(utc-a.reference_utc)>7*day?"Expired":"Local")<<" phase correction "
                    <<number(a.shift_seconds+a.rate*(utc-a.reference_utc),2)<<" s · frequency bias excluded\n";
            }
            s<<m.advisory;
        } else {
            release();
            s<<clock_text(utc)<<"   ";
            if(!predictions_.site)s<<"Right-click the map or enter station coordinates and apply.";
            else s<<"No eligible pass. Select a target or search beyond predicted visibility.";
        }
        s<<"\nSignals can match multiple satellites. Verify mode, permissions and actual tuning.";
        field(F::satellite_status).text=s.str();
        if(visible&&(dirty_||utc<last_map_||utc-last_map_>=1.))refresh_map(utc);
        dirty_=false;
    } catch(const std::exception& e) {
        release();channel_.reset();dirty_=false;field(F::satellite_status).text=e.what();
    }
    return true;
}
}
