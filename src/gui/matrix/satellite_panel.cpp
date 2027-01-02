#include "datapump/station_clock.hpp"
#include "../satellite_clock_evidence.hpp"
#include "../audio_controls.hpp"
#include "satellite_panel.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "../if_browser.hpp"
#include "satellite_if_plan.hpp"
#include "datapump/satellite/ao73.hpp"
#include "datapump/satellite/pass_group.hpp"
#include "datapump/satellite/so131.hpp"
#include "datapump/matrix/fm.hpp"
#include "ao7_diversity.hpp"
#include "../satellite_ft_activity.hpp"
#include "../satellite_views.hpp"
#include "../satellite_power.hpp"
#include "../satellite_ft.hpp"
#include "pointing.hpp"
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/beacon_acquisition.hpp"
#include "datapump/satellite/downlink.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/geoid.hpp"
#include "../satellite_locations.hpp"
#include "datapump/satellite/station_time.hpp"
#include "datapump/satellite/station_loss.hpp"
#include "datapump/satellite/terrain.hpp"
#include "datapump/satellite/uplink.hpp"
#include "datapump/satellite/orbit_error.hpp"
#include "datapump/satellite/passes.hpp"
#include "../legacy/world_map.hpp"
#include "datapump/matrix/modem.hpp"
#include "datapump/satellite/region.hpp"
#include "datapump/satellite/traffic.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <set>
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
using legacy::satellite_ft_audio_hz;
double matrix_downlink_center(const Mode& mode,double offset) {
    if(mode.matrix_fm_audio())return mode.downlink_hz+matrix::fm::sideband_center_hz;
    return mode.downlink_hz+(mode.inverting?-offset:offset);
}
MatrixScaleSearch search_bounds(double center,double radius,const matrix::Profile* profile,bool forecast) {
    MatrixScaleSearch band{center,radius,center-radius,center+radius,forecast};
    if(profile) {
        // The receive side is USB even for inverting relays. The LSB
        // uplink has already reversed the tone order at the transmitter.
        const auto tones=satellite_tone_range(*profile);
        band.low_hz+=tones.low_hz;
        band.high_hz+=tones.high_hz;
    }
    return band;
}
bool direct_radio(const Mode& mode) {
    return satellite_dials(mode,0,{}).supported;
}
struct LaunchTiming {double earliest,slack;};
LaunchTiming launch_timing(double utc,bool live,bool controlled,bool automatic_ptt,
                           bool prefer_current,double remaining_quiet_seconds=0.) {
    // Allow settling before a scheduled live opening, then UTC alignment
    // and up to 45 extra seconds for manual keying on a controlled radio.
    // A previous message may still owe several word periods of silence.
    return {utc+std::max(remaining_quiet_seconds,live&&!prefer_current?30.:0.),
            !live?0.:controlled&&!automatic_ptt?60.:15.};
}
bool survey_radio(const Mode& mode,std::string_view operation,double rx_lo) {
    const double rf=operation=="listen"?listening_center_hz(mode):
                    operation=="beacon"?mode.selected_beacon_hz():mode.downlink_hz;
    const double center=rf-(mode.norad==43700?rx_lo:0.);
    return civ_dial_hz(center-audio_hz);
}
double passband_offset(const Mode& mode,std::optional<double> custom) {
    return custom.value_or(matrix_channel(mode).offset_hz);
}
double map_range(const Mode& mode,double altitude_km,SatelliteSettings budget,bool auto_courtesy,
                 double offset,bool enabled) {
    // Keep compatible, disabled LEO modes visible as faint alternatives.
    if(!enabled&&(mode.geostationary()||!direct_radio(mode)))return 0;
    // A potential service area should not vanish in a simulated spin
    // null, low battery state or outage. Keep the configured relay model,
    // equipment and target's own courtesy rule, independent of location.
    budget.health={};
    // Allow a labelled stability example only for an equipped station.
    // Live planning never upgrades a preview to a verified declaration.
    if(mode.norad==43700&&budget.qo100&&budget.qo100->reference==Qo100Reference::preview)
        budget.qo100->reference=Qo100Reference::stable;
    if(auto_courtesy&&power_sensitive(mode))budget.courtesy=matrix::AveragePower::voice;
    return satellite_coverage_rad(mode,altitude_km,budget,offset);
}
constexpr std::array qo_controls{F::satellite_qo_reference,F::satellite_qo_tx_gain,F::satellite_qo_rx_gain};
constexpr std::array relay_controls{F::satellite_relay_gain,F::satellite_relay_noise,
    F::satellite_relay_output,F::satellite_relay_load,F::satellite_ft_uplink,F::satellite_orbit_scenario};
bool relay_control(F field) {return std::ranges::find(relay_controls,field)!=relay_controls.end();}
std::string number(double x,int digits=0) {
    std::ostringstream s;s.imbue(std::locale::classic());
    s<<std::fixed<<std::setprecision(digits)<<x;
    return s.str();
}
std::string transmit_meter_summary(const Monitor& monitor) {
    auto text=monitor.meter_status();
    const auto peaks=monitor.meter_peaks();
    for(const auto& [name,present]:std::array<std::pair<const char*,bool>,4>{{
        {"PO",peaks.forward.has_value()},{"ALC",peaks.alc.has_value()},
        {"SWR",peaks.swr.has_value()},{"Vd",peaks.vd.has_value()}}}) {
        if(present)continue;
        if(!text.empty())text+=" · ";
        text+=std::string(name)+" unavailable";
    }
    return text;
}
std::string decoded_text(const std::string& source,const Detection& detection) {
    std::string text=source+" "+detection.text;
    if(detection.level) {
        const auto& v=*detection.level;
        text+="\nAudio S/N ≈ "+number(v.snr_2500_db,1)+" dB / 2500 Hz\n  Estimate range "+
              number(v.lower_db,1)+" to "+number(v.upper_db,1)+" dB";
    }
    return text;
}
std::string compact(double x) {
    if(x==0.)return "0"; // An inverting channel maps its center to negative zero.
    auto text=number(x,3);
    while(text.ends_with('0'))text.pop_back();
    if(text.ends_with('.'))text.pop_back();
    return text;
}
void show_interleave_fallback(std::ostream& out,const SatelliteLink& link) {
    const auto& p=link.plan.profile;
    if(link.plan.fits&&link.inputs.mfsk_min_depth>1&&
       (!p.coded_mfsk||p.mfsk_interleave_depth()<link.inputs.mfsk_min_depth))
        out<<link.plan.preferred_rate_note<<'\n';
}
std::string drive_text(double watts) {
    if(watts>0&&watts<.001)return compact(watts*1e6)+" µW";
    if(watts>0&&watts<1)return compact(watts*1e3)+" mW";
    return compact(watts)+" W";
}
std::string demand_percent(double x) {
    return x>0&&x<.0005?std::string("<0.05%"):number(x*100,1)+"%";
}
// Public comparison only. The reference relay model does not set transmitter
// power or include installation, elevation pattern or selected relay conditions.
std::string demand_text(const Mode& m,double range,double gain,double watts,
                        matrix::AveragePower level,bool automatic) {
    const double fraction=nominal_demand_fraction(m,range,gain,watts);
    if(!std::isfinite(fraction)||!(watts>0))return {};
    const double mean=fraction*matrix::average_fraction(level);
    const double peak=fraction*matrix::peak_fraction(level);
    auto text="Est. relay demand "+demand_percent(mean)+" mean · "+demand_percent(peak)+" peak · public reference at current range";
    if(automatic)text+="\nAuto · elevation PEP";
    return text+"\n";
}
void show_station_budget(std::ostream& out,const Mode& mode,const SatelliteSettings& budget,
                         const RelayBudget& legs) {
    if(mode.geostationary())return;
    if(budget.automatic_tx_antenna||budget.automatic_rx_antenna)
        out<<"Vertical · "<<(budget.automatic_tx_antenna?
            (budget.automatic_rx_antenna?"TX + RX":"TX"):"RX")
           <<" · includes "<<number(installation_allowance_db,1)<<" dB installation per vertical\n";
    out<<"Station loss · TX "<<number(legs.uplink_station_loss_db,1)<<" dB · RX "
       <<number(legs.downlink_station_loss_db,1)<<" dB · included in totals\n";
    if(!mode.matrix_fm()&&std::isfinite(legs.demand_eirp_dbw)) {
        const double nominal=transponder(mode).shared_eirp_watts();
        if(nominal>0)out<<"Modeled demand "<<demand_percent(std::pow(10.,legs.demand_eirp_dbw/10.)/nominal)
                         <<" of nominal output · before limiting\n";
    }
}
double parse(std::string_view text,double limit,const char* label) {
    if(text.starts_with('+'))text.remove_prefix(1);
    double value{};
    const auto [p,ec]=std::from_chars(text.data(),text.data()+text.size(),value);
    if(ec!=std::errc{}||p!=text.data()+text.size()||!std::isfinite(value)||std::abs(value)>limit)
        throw std::invalid_argument(std::string("Check ")+label);
    return value;
}
Site at_ground(Site site) {
    site.altitude_m=terrain_height_m(site.latitude_deg,site.longitude_deg)+geoid_undulation_m(site);
    return site;
}
bool same_coordinates(Site a,Site b) {
    // The coordinate editors display seven decimal places.
    return std::abs(a.latitude_deg-b.latitude_deg)<=5.1e-8&&
           std::abs(a.longitude_deg-b.longitude_deg)<=5.1e-8;
}
// Compact labels fit beside both clocks. The pass pane gives the full
// numeric offset and explains any fallback for an unresolved location.
std::string local_label(Site site,double utc,bool date) {
    auto text=station_time(site,utc,date);
    if(auto pos=text.find(" (UTC");pos!=std::string::npos)text.resize(pos);
    return text;
}
std::string channel_pair(const Mode& m,double offset,double down) {
    return "UL "+number((m.uplink_hz+offset)/1e6,6)+" / DL "+number(down/1e6,6)+" MHz";
}
auto relay_key(const Mode& mode) {
    return std::pair<int,std::int64_t>{mode.norad,std::llround(mode.downlink_hz)};
}
// Match complete words only. Never supply an expected string to the decoder.
bool identified_cw(const Mode& m,const Detection& d) {
    if(d.kind!=Detection::cw)return false;
    const std::string_view id=m.norad==62391?"OK0LSR":m.norad==44909?"RS44":m.norad==24278?"8J1JCS":"";
    if(id.empty())return false;
    for(std::string_view words=d.text;!words.empty();) {
        auto end=words.find(' ');
        if(words.substr(0,end)==id)return true;
        if(end==words.npos)break;
        words.remove_prefix(end+1);
    }
    return false;
}
std::string key(std::size_t i) {return "mode-"+std::to_string(i);}
}

std::string satellite_tx_plan_text(const SatelliteTransfer& t,Site station,double utc) {
    // Display the actual composed train. The launch allowance belongs to
    // the latest permissible finish, never to the message's airtime.
    const bool live=t.schedule==SatelliteSchedule::conditional;
    const bool activation=live&&t.usb_power&&catalog()[t.index].norad==27607;
    const auto start=local_label(station,t.start_utc,true);
    const auto finish=activation?t.latest_end_utc:t.end_utc+t.estimated_launch_delay();
    const auto end=local_label(station,finish,true);
    std::string text=live?"Live TX":"Sim TX";
    text+=utc<t.start_utc?" scheduled":" plan";
    text+=" · "+std::string(catalog()[t.index].name)+" · "+start;
    if(utc<t.start_utc) {
        const auto seconds=static_cast<int>(std::ceil(t.start_utc-utc));
        text+=" · in ";
        if(seconds>=3600)text+=std::to_string(seconds/3600)+"h ";
        if(seconds>=60)text+=std::to_string(seconds/60%60)+"m ";
        text+=std::to_string(seconds%60)+"s";
    } else if(!live)text+=utc<t.end_utc?" · simulating":" · train elapsed";
    text+=" · duration "+number(t.end_utc-t.start_utc,1)+(activation?
        " s · DATA after activation · finish by ":" s · est. end ");
    // The opening already carries the year. Keep month-day on rollover
    // and resolve the time zone independently on both sides of DST.
    if(start.substr(0,10)==end.substr(0,10))text+=local_label(station,finish,false);
    else text+=end.size()>10&&end[4]=='-'?end.substr(5):end;
    return text;
}

double SatellitePanel::now() {
    return virtual_radio::utc_now();
}
SatellitePanel::SatellitePanel(std::span<ui::FieldState> fields,SatelliteHardware hardware):
    fields_(fields),entries_(catalog().size()),
    // Application supplies its station clock even on a physical desktop.
    // Only endpoint substitutions change mixer ownership. A virtual radio
    // also has its own port and never passes the physical preflight.
    native_mixer_(!hardware.monitor&&!hardware.discover&&!hardware.playback),
    monitor_(std::move(hardware.monitor)),
    discover_(std::move(hardware.discover)),playback_(std::move(hardware.playback)) {
    auto& operation=field(F::satellite_operation);
    operation.options={{"preview","Map only"},{"track","Track Matrix"},{"listen","Listen only"},
                       {"scan","Search bands"},{"beacon","Follow beacon"},{"maintain","Maintain orbits"}};
    operation.selected="preview";
    initialize_site_radius(field(F::satellite_radius));
    auto& speed=field(F::satellite_speed);
    for(int n:{1,10,100,1000})
        speed.options.push_back({std::to_string(n),std::to_string(n)+"×"});
    speed.selected=std::to_string(speed_);
    initialize_place_areas(field(F::satellite_area));
    field(F::satellite_place).selected="custom";
    field(F::satellite_peer).selected="nearby";
    auto& rx_radius=field(F::satellite_rx_radius);
    rx_radius.options={{"0","RX point"}};
    for(const auto mi:StationDestination::radii)
        rx_radius.options.push_back({std::to_string(mi),"RX radius "+std::to_string(mi)+" mi"});
    rx_radius.selected="0";rx_radius.enabled=false;
    field(F::satellite_rx_status).text="Optional destination";
    place_options(F::satellite_area);
    reset_history();
    auto& rig=field(F::satellite_rig);
    rig.options={{"auto","IC-7100 USB"},{"manual","Manual dials"}};
    rig.selected="auto";
    auto& range=field(F::satellite_bands);
    range.options={{"amateur","Amateur HF/VHF/UHF"},{"extended","HF/VHF/UHF"},
                   {"microwave","Incl. microwave"}};
    range.selected="amateur";
    auto& orbit=field(F::satellite_orbit);
    orbit.options={{"leo","LEO only"},{"geo","GEO only"}};
    orbit.selected="leo";
    for(std::size_t i=0;i<entries_.size();++i) {
        const auto& mode=catalog()[i];
        // QO-100 requires attended full-duplex operation below beacon level.
        // FO-29's published SSB/CW notice also warrants an initial opt-in.
        entries_[i].enabled=!mode.geostationary()&&!mode.matrix_fm()&&mode.norad!=24278&&direct_radio(mode);
    }
    target_options();
    auto& filter=field(F::satellite_map_filter);
    filter.options={{"linear","Matrix relays"},{"all","All satellites"}};
    filter.selected="linear";
    auto& projection=field(F::satellite_projection);
    projection.options=ui::satellite_projections();
    projection.selected="flat";
    ui::satellite_rotation_choices(field(F::satellite_rotation),projection.selected);
    auto& gain=field(F::satellite_gain);
    gain.options=ui::satellite_gain_options();
    gain.selected="auto";
    auto& peer_gain=field(F::satellite_peer_gain);
    // Allow a separate adverse receive path comparable to the 17.7 dB
    // Highland discrepancy without changing the local antenna or relay.
    peer_gain.options={{"same","Same"},{"auto","Auto · vertical"},{"-18","-18 dBi"},{"-15","-15 dBi"}};
    peer_gain.options.insert(peer_gain.options.end(),gain.options.begin(),gain.options.end());
    gain.options.insert(gain.options.begin(),ui::Option{"auto","Auto"});
    peer_gain.selected="same";
    auto& shared_cn0=field(F::satellite_shared_cn0);
    shared_cn0.options={{"auto","Auto"}};
    for(int db=20;db<=55;++db)shared_cn0.options.push_back({std::to_string(db),std::to_string(db)+" dB-Hz"});
    shared_cn0.selected="auto";
    auto& indoor=field(F::satellite_indoor_loss);
    for(int db:{0,3,6,10,15,20,25,30,35,40,45,50,55,60,65,70})
        indoor.options.push_back({std::to_string(db),std::to_string(db)+" dB"});
    indoor.selected="0";
    auto& gaps=field(F::satellite_relay_gaps);
    gaps.options={{"auto","Auto"},{"off","Off"}};
    for(int seconds:{1,5,10,20})
        gaps.options.push_back({std::to_string(seconds),std::to_string(seconds)+" s"});
    gaps.selected="auto";
    auto& pass_use=field(F::satellite_pass_use);
    pass_use.options={{"auto","Auto · 50%"},{"shortest","Shortest"}};
    for(const auto seconds:pass_word_floors)
        pass_use.options.push_back({std::to_string(seconds),std::to_string(seconds)+
            (seconds==so131_sensitive_floor?" s · SO-131 sensitivity (both stations)":" s")});
    pass_use.selected="auto";
    field(F::satellite_power).selected=ui::satellite_auto_power_id;
    power_options();
    auto& courtesy=field(F::satellite_courtesy);
    courtesy.options={{"avoid","Auto (Avoid Fragile)"},{"auto","Auto"},{"10","10%"},{"50","50%"},{"100","100%"}};
    courtesy.selected="avoid";
    auto& ptt=field(F::satellite_ptt);
    ptt.options={{"auto","Auto"},{"manual","Manual"},{"civ","CI-V"}};
    ptt.selected="auto";ptt.enabled=false;
    auto& margin=field(F::satellite_margin);
    for(int db=0;db<=30;++db)
        margin.options.push_back({std::to_string(db),std::to_string(db)+" dB"});
    margin.selected=std::to_string(SatelliteSettings::default_margin_db);
    auto& noise=field(F::satellite_noise);
    noise.options={{"quiet","Quiet"},{"typical","Typical"},{"noisy","Noisy"}};
    noise.selected="typical";
    auto& health=field(F::satellite_health);
    health.options={{"reference","Reference"},{"typical","Variable"},{"stressed","Stressed"}};
    health.selected="typical";
    auto& callers=field(F::satellite_ft4_callers);
    callers.options={{"mixed","FT4 · Mixed"},{"reference","FT4 · Reference"},
                     {"field","FT4 · Field"},{"strong","FT4 · Strong"},
                     {"four_watts","FT4 · 4 W EIRP"}};
    callers.selected="mixed";callers.enabled=false;
    auto& uplink=field(F::satellite_ft_uplink);
    uplink.options={{"mixed","Mixed compensation"},{"compensated","Fully compensated"},
                    {"fixed","Fixed ground frequency"},{"stepped","Retune every 30 s"}};
    uplink.selected="mixed";
    auto& aging=field(F::satellite_orbit_scenario);
    aging.options={{"standard","Standard aging"},{"exact","No aging"},{"early","Early pass"},{"late","Late pass"}};
    aging.selected="standard";
    auto& relay_gain=field(F::satellite_relay_gain);
    for(int db:{-14,-10,-6,-3,0,3,6,7,10,13})
        relay_gain.options.push_back({std::to_string(db),(db>0?"+":"")+std::to_string(db)+" dB"});
    relay_gain.options.push_back({"idle20","Idle noise −20 dB"});
    relay_gain.options.push_back({"idle12","Idle noise −12 dB"});
    relay_gain.options.push_back({"idle0","Idle noise 0 dB (stress)"});
    relay_gain.selected="0";
    auto& relay_noise=field(F::satellite_relay_noise);
    for(int db:{-3,0,3,6,10,14})
        relay_noise.options.push_back({std::to_string(db),(db>0?"+":"")+std::to_string(db)+" dB"});
    relay_noise.selected="0";
    auto& relay_output=field(F::satellite_relay_output);
    for(int percent:{100,75,50,25,10})
        relay_output.options.push_back({std::to_string(percent),std::to_string(percent)+"%"});
    relay_output.selected="100";
    auto& relay_load=field(F::satellite_relay_load);
    relay_load.options={{"auto","Auto"},{"0","0%"},{"25","25%"},{"50","50%"},{"90","90%"},{"100","100%"}};
    relay_load.selected="auto";
    auto& reference=field(F::satellite_qo_reference);
    reference.options={{"model","Model only"},{"stable","Verified ±100 Hz"},
                       {"tracked","Verified ±250 Hz"},{"unverified","Unverified"}};
    reference.selected="model";
    for(auto f:{F::satellite_qo_tx_gain,F::satellite_qo_rx_gain}) {
        auto& gain=field(f);
        gain.options={{"same","Same"}};
        for(int db=-12;db<=40;++db)
            gain.options.push_back({std::to_string(db),std::to_string(db)+(f==F::satellite_qo_tx_gain?" dB":" dBi")});
        gain.selected="same";
    }
    for(auto f:relay_controls) {field(f).visible=false;field(f).enabled=false;}
    field(F::satellite_relay_status).visible=false;
    model_controls();
    for(auto f:{F::satellite_trim_target,F::satellite_rx_trim,F::satellite_tx_trim,F::satellite_calibration_status})
        field(f).visible=false;
    field(F::satellite_calibration_status).text=
        "Optional calibration. Automatic RX uses the satellite profile and validated observations. "
        "TX defaults to zero. Enter measured corrections and Apply radio, or Reset to Auto for this satellite. "
        "Doppler tracking remains automatic.";
    for(auto f:{F::satellite_directory,F::satellite_import,F::satellite_feedback})field(f).visible=false;
    field(F::satellite_altitude).text="Auto";
    field(F::satellite_rx_lo).text="0";
    field(F::satellite_tx_lo).text="0";
    auto& trims=field(F::satellite_trim_target);
    for(std::size_t i=0;i<catalog().size();++i) {
        const auto& mode=catalog()[i];
        if(mode.geostationary())continue;
        trims.options.push_back({key(i),"Trim "+std::string(mode.name)});
        if(mode.norad==44909)trim_index_=i;
    }
    show_trim();
    field(F::satellite_rx_lo).visible=field(F::satellite_tx_lo).visible=false;
    field(F::satellite_offset).text="Auto";
    field(F::satellite_status).text="Open Full Map and Coordinates to enter your station coordinates.";
}
void SatellitePanel::show_trim() {
    const auto& mode=catalog()[trim_index_];
    const auto trim=trims_.get(mode);
    field(F::satellite_trim_target).selected=key(trim_index_);
    field(F::satellite_rx_trim).text=trim.rx_hz?compact(*trim.rx_hz):"Auto";
    field(F::satellite_tx_trim).text=compact(trim.tx_hz);
    field(F::satellite_tx_trim).enabled=!mode.receive_only();
}
void SatellitePanel::filter_places(std::string text) {
    field(F::satellite_place_filter).text=std::move(text);
    place_options();
}
void SatellitePanel::place_options(F changed) {
    update_place_choices({field(F::satellite_area),field(F::satellite_country),field(F::satellite_region),
        field(F::satellite_place_filter),field(F::satellite_matches),field(F::satellite_place),field(F::satellite_peer)},
        changed==F::satellite_area,changed==F::satellite_country,reception_?reception_label():"");
}
void SatellitePanel::set_automatic_file_saving(bool enabled) {
    if(automatic_file_saving_==enabled)return;
    automatic_file_saving_=enabled;
    if(!enabled||simulation_||!baseline_valid_||predictions_.validations.empty())return;
    try {
        const auto path=save_validated_prediction_learning(
            prediction_directory(),predictions_,prediction_baseline_,now());
        passive_.persisted_phases(prediction_baseline_);
        if(!path.empty())error("Validated satellite prediction saved · "+path.filename().string());
    } catch(const std::exception& e) {
        error(std::string("Automatic prediction save failed · ")+e.what());
    }
}
void SatellitePanel::initialize() {
    if(initialized_)return;
    predictions_.elements=builtin_elements();
#ifndef __EMSCRIPTEN__
    field(F::satellite_directory).text="Local directory unavailable";
    try {
        field(F::satellite_directory).text=display_prediction_directory();
        predictions_=load_latest(prediction_directory());
        baseline_valid_=true;
        if(!predictions_.warnings.empty())notice_=predictions_.warnings.front();
    } catch(const std::filesystem::filesystem_error& e) {notice_=e.code().message();}
      catch(const std::exception& e) {notice_=e.what();}
#else
    field(F::satellite_directory).text="Native app only";
#endif
    // A snapshot from an older release may predate a new catalog member.
    predictions_.elements.merge(builtin_elements());
    prediction_baseline_=predictions_;
    site_chosen_.reset(); // Legacy reloads the current saved station at scan start.
    field(F::satellite_radius).selected=std::to_string(predictions_.radius_miles);
    if(predictions_.site)set_site(*predictions_.site);
    else for(const auto& place:satellite_places)if(place.name=="Cedar Park TX") {
        set_site(at_ground(place.site));break;
    }
    rebuild();
    initialized_=true;
}
void SatellitePanel::rebuild() {
    std::map<int,Orbit> next;
    for(const auto& [id,el]:predictions_.elements)next.try_emplace(id,predictions_.tracking_orbit(id));
    parents_=std::move(next);
    orbits_=parents_;
    restore_history(now());
}
void SatellitePanel::predictions_page(bool shown) {
    for(auto f:{F::satellite_directory,F::satellite_import,F::satellite_feedback})field(f).visible=shown;
    if(!shown)return;
    // A cold visit from Screensaver needs the shared catalog, but must
    // never start Matrix reception or issue a radio-control command.
    if(initialized_)refresh_predictions(now(),true,false);
    else initialize();
    auto& feedback=field(F::satellite_feedback).text;
    if(feedback.empty())feedback=notice_.empty()?
        "Open or paste elements. Save predictions to keep changes.":notice_;
}
bool SatellitePanel::refresh_predictions(double utc,bool force,bool replan) {
    if(simulating_||!predictions_.site)return false;
    try {
        const auto root=baseline_valid_?prediction_directory():std::filesystem::path{};
        const auto changed=root.empty()?std::vector<int>{}:
            watcher_.refresh(root,predictions_,prediction_baseline_,force);
        for(const int id:changed) {
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
            if(fit_norad_==id)++context_revision_;
#endif
            auto parent=predictions_.tracking_orbit(id);
            const auto& old=parents_.at(id);
            const bool replaced=parent.gp()!=old.gp()||parent.disagreement_km_day()!=old.disagreement_km_day();
            if(replaced)parents_.insert_or_assign(id,std::move(parent));
            if(auto a=predictions_.adjustments.find(id);a!=predictions_.adjustments.end()&&
               a->second.reference_utc>utc)predictions_.adjustments.erase(a);
            if(auto h=predictions_.observations.find(id);h!=predictions_.observations.end())
                std::erase_if(h->second,[&](const auto& sample){return sample.utc>utc;});
            for(std::size_t i=0;i<entries_.size();++i)if(catalog()[i].norad==id) {
                auto& e=entries_[i];
                if(replaced)e.relay_track={};
                e.recovery.reset();e.assessed_fit={};e.beacon.reset();e.auxiliary.reset();e.matrix_reference.reset();
                e.beacon_slot=-1;e.restored_center=false;e.beacon_parent={};
                e.fit_result=ReferenceProgress::collecting;
                if(direct_carrier(catalog()[i]))synchronize_beacon_history(e.recovery,predictions_,
                    parents_.at(id),*predictions_.site,catalog()[i],utc,beacon_receiver_tag(receiver_serial_));
            }
        }
        bool updated=false;
        if(!virtual_radio::active()) {
            if(baseline_valid_&&!simulation_)passive_.persisted_phases(prediction_baseline_);
            updated=passive_.schedule(root,predictions_,parents_,orbits_,utc,
                automatic_file_saving_&&baseline_valid_&&!simulation_&&!field(F::satellite_import).visible,force);
        }
        if(!changed.empty()||updated) {
            forecasts_.clear();protected_passes_.clear();last_map_=0;history_.clear();
            acquisition_.reset();
        }
        // Replan only an already armed message with its original operator
        // choices. Never slide a launch during radio setup or after opening.
        if(replan&&live_transfer()&&live_context_&&utc<transfer_->start_utc-30.) {
            const auto id=catalog()[transfer_->index].norad;
            const auto& orbit=orbits_.at(id);
            const auto& c=*live_context_;
            if((c.orbit.gp()!=orbit.gp()||c.orbit.published()!=orbit.published()||
                c.correction!=correction(id,transfer_->start_utc))&&c.choices==live_choices()&&
                c.site==*predictions_.site&&c.radius==predictions_.radius_miles&&
                c.destination==destination()&&c.offset==offset(transfer_->index)) {
                // Updated predictions must never cause a completed A to replay.
                if(field(F::satellite_target).selected=="ao7-pair"&&!second_mode_) {
                    finish_transfer("AO-7 B cancelled · predictions changed.");return false;
                }
                const auto context=c;
                clear_reservation();
                if(!schedule(SatelliteSchedule::conditional,utc,context.words,context.repeats,false,
                             std::max(0.,context.earliest-utc)))return false;
                notice_="Scheduled TX recalculated with updated predictions.";
            }
        }
        return true;
    } catch(const std::exception& e) {
        error(std::string("Prediction refresh failed · ")+e.what());
        return false;
    }
}
void SatellitePanel::restore_history(double utc) {
    reset_observations();
    // The computer may have been powered down or its UTC clock corrected.
    // Never train on a future arc or let it block the arriving observations.
    bool removed=std::erase_if(predictions_.adjustments,[&](const auto& p){
        return p.second.reference_utc>utc;
    })!=0;
    const auto discard_future=[&](auto& histories) {
        for(auto& [id,records]:histories)
            removed|=std::erase_if(records,[&](const auto& s){return s.utc>utc;})!=0;
        std::erase_if(histories,[](const auto& item){return item.second.empty();});
    };
    discard_future(predictions_.observations);
    discard_future(predictions_.relay_observations);
    if(removed)error("Future satellite observations skipped · check UTC before saving.");
    if(predictions_.site)for(std::size_t i=0;i<entries_.size();++i) {
        const auto& mode=catalog()[i];
        if(const auto saved=predictions_.relay_observations.find(relay_key(mode));
           saved!=predictions_.relay_observations.end())
            entries_[i].relay_track.seed(parents_.at(mode.norad),*predictions_.site,mode,
                                         predictions_.radius_miles,saved->second,utc);
        entries_[i].assessed_fit={};
        const auto found=predictions_.observations.find(mode.norad);
        if(found==predictions_.observations.end())continue;
        for(const auto& sample:found->second)if(sample.beacon_hz==mode.beacon_hz)
            entries_[i].recovery.seed(parents_.at(mode.norad),*predictions_.site,sample.beacon_hz,
                                      sample.utc,sample.received_rf_hz);
    }
    restore_centers(utc);
}
void SatellitePanel::commit_link(std::optional<double> accepted,std::string error) {
    if(accepted_channel_==accepted&&link_error_==error)return;
    accepted_channel_=accepted;
    link_error_=std::move(error);
    if(!accepted&&!maintaining_&&field(F::satellite_operation).selected=="track")release();
    dirty_=true;
}
std::string SatellitePanel::console_notice() const {
    if(!handoff_warning_.empty()) {
        // A previous release can have failed even though the new DATA
        // split passed verification. Never let that history mask a live
        // fault or the current monitor's actual PTT state.
        if(monitoring_&&transmitting_watts_&&monitor_) {
            auto current=monitor_->transmit_error();
            if(current.empty()&&monitor_->transmit_ready())current=monitor_->status();
            if(!current.empty())return current+" · Previous handoff · "+handoff_warning_;
        }
        return handoff_warning_;
    }
    if(!link_error_.empty())return link_error_;
    if(monitoring_) {
        const auto& operation=field(F::satellite_operation).selected;
        if(maintaining_||operation=="maintain"||operation=="scan"||operation=="beacon"||operation=="listen")return "Satellite survey · verify TX dial and split";
        if(field(F::satellite_rig).selected=="auto")return monitor_->status();
    }
    if(radio_was_set_)return "Satellite tuning stopped · verify radio dials and split";
    if(usb_&&!*usb_)return usb_->error;
    if(channel_&&field(F::satellite_rig).selected=="auto"&&device_.empty())return "No USB port · set dials manually";
    return {};
}
Ic7100Playback SatellitePanel::read_playback(const Ic7100Usb& usb) const {
    return playback_?playback_(usb):ic7100_playback(usb);
}
bool SatellitePanel::usb_current() const {
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
    return usb_&&*usb_&&(discover_?discover_(usb_->port,usb_->serial):ic7100_usb(usb_->port,usb_->serial))==*usb_;
#else
    return true;
#endif
}
bool SatellitePanel::refresh_usb(bool direct) {
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
    std::optional<Ic7100Usb> next;
    if(direct) {
        const auto now=std::chrono::steady_clock::now();
        if(usb_&&now<usb_check_)return false;
        next=discover_?discover_(requested_device_,usb_serial_):ic7100_usb(requested_device_,usb_serial_);
        if(*next)usb_serial_=next->serial;
        usb_check_=now+std::chrono::seconds(1);
    } // Keep the verified serial across Map only and console handoffs.
    // A borrowed level is scoped to playback. Keep the operator's original
    // level as the comparison baseline until the lease has been released.
    const auto mixer=drive_&&next==usb_?usb_mixer_:
        next&&*next?read_playback(*next):Ic7100Playback{};
    if(mixer!=usb_mixer_) {
        usb_mixer_=mixer;
        dirty_=true; // A gain change does not require reopening the receiver.
    }
    if(next==usb_)return false;
    release();
    if(next&&*next) {
        const bool changed=receiver_serial_!=next->serial;
        if(changed&&next->serial.empty())reset_receiver();
        receiver_serial_=next->serial;
        if(changed)restore_centers(now());
    }
    usb_=std::move(next);
    device_=usb_?usb_->port:requested_device_;
    dirty_=true;
    return true;
#else
    (void)direct;
    return false;
#endif
}
void SatellitePanel::retain_if_pep(bool confirmed) {
    // Only the controller knows whether the entire PEP binding (including
    // the operator's reference and playback device) is still current.
    const bool required=if_split_for_pep();
    if(!confirmed||!monitor_)if_pep_mod_.reset();
    else if(!if_split_)if_pep_mod_=monitor_->usb_mod_level();
    if(required!=if_split_for_pep())dirty_=true;
}
bool SatellitePanel::if_split_for_pep() const {
    return field(F::matrix_radio_mode).selected=="calibrated"&&!fm_audio()&&
           !if_pep_mod_.value_or(0);
}
std::optional<std::string> SatellitePanel::calibration_context(bool require_verified) const {
    if(!channel_||!watts_||!active_||field(F::satellite_rig).selected!="auto"||
       !transmit_configured(*watts_)||(require_verified&&(if_split_||!monitor_->power_ready(*active_,*watts_))))return {};
    const int percent=ic7100_power_percent(tx_dial_,*watts_);
    if(!percent)return {};
    const auto control=std::to_string(percent);
    const auto band=std::to_string(ic7100_power_group(tx_dial_));
    // IF carries no TX readback. Retain an existing measurement for comparison
    // only. Confirmation and final preflight always read the actual AF split.
    const auto level=if_split_?if_pep_mod_:monitor_->usb_mod_level();
    if(!level.value_or(0)||usb_mixer_.muted)return {};
    // A failed mixer read must not match a prior failure and thereby
    // "verify" the gain of the direct Linux playback path.
    if(usb_&&(!*usb_||usb_mixer_.description.empty()))return {};
    const auto gain=catalog()[*active_].norad==43700?
        station_gain(F::satellite_qo_tx_gain)+"/"+number(tx_lo_):field(F::satellite_gain).selected;
    return key(*active_)+"/"+band+"/"+control+"/"+gain+
           "/"+device_+"/"+usb_serial_+"/"+std::to_string(*level)+"/"+usb_mixer_.description;
}
bool SatellitePanel::fm_audio() const {
    const auto index=transfer_?std::optional{transfer_->index}:active_;
    return index&&catalog()[*index].matrix_fm_audio();
}
bool SatellitePanel::transmit_configured(double applied_watts) const {
    if(field(F::satellite_operation).selected=="so50-tone")return false;
    if(active_&&catalog()[*active_].norad==39444&&
       !ao73_thermal_eligible(orbits_.at(39444),last_tick_,correction(39444,last_tick_)))return false;
    if(active_&&catalog()[*active_].matrix_fm()&&
       (!eligible(*active_)||field(F::satellite_operation).selected!="track"))return false;
    if(maintaining_||interim_rx_||field(F::satellite_operation).selected=="maintain"||
       (active_&&catalog()[*active_].matrix_receive_only()))return false;
    if(live_context_&&live_context_->uplink.fixed_dial_hz&&tx_dial_!=*live_context_->uplink.fixed_dial_hz)
        return false;
    return field(F::satellite_rig).selected!="auto"||
        (monitoring_&&channel_&&accepted_channel_==channel_&&active_&&watts_&&
         *watts_>0&&std::isfinite(applied_watts)&&std::abs(*watts_-applied_watts)<*watts_*1.e-6);
}
bool SatellitePanel::transmit_ready(double applied_watts) const {
    return transmit_configured(applied_watts)&&(field(F::satellite_rig).selected!="auto"||
        (monitor_&&monitor_->can_prepare_transmit(*active_,*watts_)));
}
bool SatellitePanel::automatic_courtesy() const {
    return field(F::satellite_courtesy).selected=="auto";
}
bool SatellitePanel::avoid_fragile() const {
    return field(F::satellite_courtesy).selected=="avoid";
}
matrix::AveragePower SatellitePanel::manual_courtesy() const {
    const auto& choice=field(F::satellite_courtesy).selected;
    if(choice=="avoid"&&active_&&catalog()[*active_].norad==24278&&
       (channel_||(transfer_&&transfer_->index==*active_)))return matrix::AveragePower::voice;
    if(choice=="10")return matrix::AveragePower::tenth;
    if(choice=="50")return matrix::AveragePower::half;
    return matrix::AveragePower::full;
}
bool SatellitePanel::automatic_ptt(bool noise) const {
    const auto& choice=field(F::satellite_ptt).selected;
    return field(F::satellite_rig).selected=="auto"&&
           (choice=="civ"||(!noise&&choice=="auto"));
}
matrix::TransmitPower SatellitePanel::transmit_power(bool noise,bool allow_drive) {
    auto power=live_courtesy_?matrix::TransmitPower(live_courtesy_->level):matrix::TransmitPower(manual_courtesy());
    if(active_&&catalog()[*active_].matrix_fm()) {
        power=matrix::TransmitPower{};
        power.fm_audio=fm_audio();
        power.so131_compensation=!noise&&catalog()[*active_].norad==101101;
    }
    if(!noise&&active_&&*active_<catalog().size()&&catalog()[*active_].norad==7530)
        power.edge_ramp_seconds=.1;
    if(transmitting_watts_&&monitor_) {
        // These callbacks belong to this one physical playback, never to
        // a receiver, simulation, preview, manual-dials or Console stream.
        const auto key=automatic_ptt(noise)?TransmitKeying::civ:TransmitKeying::manual;
        const auto drive=drive_;
        const auto observed=[owner=monitor_,drive] {
            const auto mod=owner->usb_mod_level(),rf=owner->rf_power_level();
            std::lock_guard lock(drive->mutex);
            drive->observation.keyed=true;
            drive->observation.keyed_utc=SatellitePanel::now();
            drive->observation.usb_mod=mod;
            drive->observation.rf_power=rf;
        };
        std::optional<So50Activation> activation;
        if(!noise&&key==TransmitKeying::civ&&active_&&catalog()[*active_].norad==27607) {
            if(const auto* pass=live_transfer();pass&&pass->index==*active_) {
                const double cadence=pass->grid_seconds();
                const double slack=pass->latest_end_utc-pass->end_utc;
                const double final_opening=pass->start_utc+std::floor(slack/cadence)*cadence;
                activation=So50Activation{pass->start_utc,final_opening,pass->latest_end_utc,
                    pass->link.plan.profile.mfsk_sparse_utc?cadence:0.};
                power.so50_activation=true;
            }
        }
        const bool prepare_drive=allow_drive&&drive_eligible_&&usb_&&*usb_&&
           (usb_mixer_.weak_drive||(strong_drive_eligible_&&usb_mixer_.strong_drive))&&
           !usb_mixer_.muted;
        {
            std::lock_guard lock(drive->mutex);
            if(!drive->finished)drive->observation.prepare_reference(prepare_drive);
        }
        if(prepare_drive) {
            const auto device=*usb_;
            const auto original=usb_mixer_;
            const bool strong_eligible=strong_drive_eligible_;
            const auto expected_mod=monitor_->usb_mod_level();
            power.ready=[owner=monitor_,key,drive,device,original,strong_eligible,activation,expected_mod,observed](std::stop_token stop) {
                if(stop.stop_requested()||!ic7100_playback_current(device,original))return false;
                Ic7100Playback actual;
                {
                    std::lock_guard lock(drive->mutex);
                    if(drive->finished)return false;
                    const auto usb_mod=owner->usb_mod_level();
                    if(!usb_mod.value_or(0)||usb_mod!=expected_mod)return false;
                    actual=ic7100_prepare_drive(device,drive->lease,original,usb_mod,true,strong_eligible);
                    drive->target=ic7100_drive_target(original,usb_mod,true,strong_eligible);
                    if(drive->target!=Ic7100DriveTarget::none) {
                        drive->prepared=actual;
                        drive->observation.playback=actual;
                    }
                    drive->observation.reference=ic7100_drive_reference(original,actual,drive->target);
                }
                // The native mixer read verifies the USB generation before
                // and after access. Recheck at the serial worker's last PTT
                // gate, without taking the lease or monitor lock again.
                auto access=activation;
                if(access)access->latest_ready_utc-=audio::minimum_lead_seconds()+.05;
                const bool keyed=owner->key_transmit(key,stop,[device,actual] {
                    return ic7100_playback_current(device,actual);
                },access);
                if(keyed)observed();
                return keyed;
            };
        } else {
            std::function<bool()> current;
            if(native_mixer_&&usb_&&*usb_&&
               usb_->port!=virtual_ic7100_port) {
                // Scheduled preflight can own the output several seconds
                // before PTT. Recheck an unchanged native mixer too, without
                // borrowing its control or replacing the original readback.
                current=[device=*usb_,original=usb_mixer_] {
                    return ic7100_playback_current(device,original);
                };
            }
            power.ready=[owner=monitor_,key,activation,observed,current=std::move(current)](std::stop_token stop) {
                if(stop.stop_requested()||(current&&!current()))return false;
                auto access=activation;
                if(access)access->latest_ready_utc-=audio::minimum_lead_seconds()+.05;
                const bool keyed=owner->key_transmit(key,stop,current,access);
                if(keyed)observed();
                return keyed;
            };
        }
        power.finish=[owner=monitor_,drive]() noexcept {
            try {
                owner->transmitting(false);
                const bool has_meters=!owner->meter_status().empty();
                const auto meters=transmit_meter_summary(*owner);
                std::lock_guard lock(drive->mutex);
                if(has_meters||drive->observation.meters.empty())drive->observation.meters=meters;
                if(!drive->finished) {
                    if(!drive->lease.restore())drive->fault="Check IC-7100 PCM level. Mixer restoration failed.";
                    drive->finished=true;
                }
            } catch(...) {
                // The panel retains the lease and reports the fault on
                // completion. Never throw from the playback cleanup.
                try {
                    std::lock_guard lock(drive->mutex);
                    drive->fault="Check IC-7100 radio and PCM level. Playback cleanup failed.";
                } catch(...) {}
            }
        };
        power.heartbeat=[owner=monitor_] {return owner->transmit_heartbeat();};
    }
    return power;
}
std::optional<CourtesyOverlap> SatellitePanel::exposure(std::optional<std::size_t> target,
    double offset_hz,Site site,unsigned radius,double utc,CourtesySpectrum spectrum) const {
    if(target)return courtesy_overlap(*target,offset_hz+trims_.get(catalog()[*target]).tx_hz,orbits_,site,radius,utc,utc+.5,
                                      correction(catalog()[*target].norad,utc),&adjustments(),spectrum);
    // No tracked uplink on a manually tuned rig. A listening target does
    // not establish the TX frequency. Check each sensitive input in view.
    for(std::size_t i=0;i<catalog().size();++i) {
        if(!power_sensitive(catalog()[i]))continue;
        if(auto hit=courtesy_overlap(i,0,orbits_,site,radius,utc,utc+.5,correction(catalog()[i].norad,utc),&adjustments()))
            return CourtesyOverlap{hit->index,true};
    }
    return {};
}
void SatellitePanel::update_transmit_power(double utc) {
    if(!live_courtesy_)return;
    auto& tx=*live_courtesy_;
    if(utc>=tx.updated&&utc-tx.updated<.2)return;
    const auto affected=exposure(tx.target,tx.offset,tx.site,tx.radius,utc,tx.spectrum);
    // An elevated RF setting for a sensitive target must never run at
    // full audio during a transient loss of the overlap prediction.
    tx.level->store((tx.hold_reduced||affected)?matrix::AveragePower::voice:matrix::AveragePower::full,std::memory_order_relaxed);
    tx.updated=utc;
}
bool SatellitePanel::begin_transmit(double applied_watts,const matrix::Profile& profile,
        std::shared_ptr<satellite::TransmitMeterLog> meters) {
    drive_eligible_=false;
    strong_drive_eligible_=false;
    drive_notice_.clear();
    if(!transmit_configured(applied_watts))return false;
    if(avoid_fragile()&&active_&&(channel_||live_transfer())) {
        const auto& mode=catalog()[*active_];
        const auto budget=settings();
        if(!predictions_.site||fragile_overlap(*active_,offset(*active_)+matrix_tx_trim_hz(mode,budget),
            orbits_,*predictions_.site,predictions_.radius_miles,last_tick_,
            live_transfer()?std::max(last_tick_,transfer_->latest_end_utc):last_tick_+.5,
            correction(mode.norad,last_tick_),&adjustments(),
            matrix_courtesy_spectrum(mode,offset(*active_),budget,profile)))return false;
    }
    if(usb_&&*usb_&&(usb_mixer_.muted||read_playback(*usb_)!=usb_mixer_))return false;
    if(automatic_courtesy()&&predictions_.site&&(!active_||!catalog()[*active_].matrix_fm())) {
        // The in-flight control survives hiding the tab. A later Console
        // transmission never inherits it, even on the same audio device.
        const bool compensating=field(F::satellite_rig).selected=="auto"&&channel_&&
                                active_&&power_sensitive(catalog()[*active_]);
        const auto spectrum=active_&&channel_?
            matrix_courtesy_spectrum(catalog()[*active_],offset(*active_),settings(),profile):CourtesySpectrum{};
        live_courtesy_=LiveCourtesy{channel_?active_:std::nullopt,active_?offset(*active_):0.,spectrum,
            *predictions_.site,predictions_.radius_miles,
            std::make_shared<std::atomic<matrix::AveragePower>>(matrix::AveragePower::full),-1e20,compensating};
        update_transmit_power(last_tick_);
    }
    if(field(F::satellite_rig).selected=="auto") {
        if(if_split_) {
            // An unscheduled request (e.g. Transmit noise) can arrive while
            // listening to IF. Restore only this channel's current AF plan.
            // begin_transmit waits for a fresh CI-V readback before playback.
            const auto& split=*if_split_;
            if(split.mode!=*active_||split.plan.receive_only||split.plan.operator_ptt||
               split.plan.tx_dial_hz!=tx_dial_||split.plan.tx_power_watts!=watts_) {
                live_courtesy_.reset();return false;
            }
            monitor_->tune(split.mode,split.plan,0,true,split.slope,device_);
            if_split_.reset();
        }
        if(!monitor_->begin_transmit(*active_,*watts_,true,std::move(meters))) {live_courtesy_.reset();return false;}
        transmitting_watts_=watts_;
    }
    // The radio owner has now verified this physical DATA split. The RF
    // target may change during playback. Keep its audio reference constant
    // across all elevations, scales, payloads and intentional envelope changes.
    if(active_&&native_mixer_&&monitor_&&transmitting_watts_&&usb_&&*usb_&&
       usb_->port!=virtual_ic7100_port&&settings().watts==0.) {
        drive_eligible_=true;
        // SO-131 uses an SSB exciter even though the satellite relays FM.
        strong_drive_eligible_=!catalog()[*active_].matrix_fm_audio();
    }
    if(transmitting_watts_&&monitor_) {
        drive_=std::make_shared<DrivePlayback>();
        drive_->observation={.station=(active_?std::string(catalog()[*active_].name):std::string{})+
                (usb_&&*usb_?" · "+usb_->port+" · "+usb_->pcm:std::string{}),
            .opening_watts=applied_watts,.rf_power=monitor_->rf_power_level(),
            .usb_mod=monitor_->usb_mod_level(),.playback=usb_mixer_,
            .reference=drive_eligible_?"automatic reference pending":"unchanged playback · automatic reference unavailable for this setup"};
    }
    return true;
}
std::string SatellitePanel::end_transmit(Ic7100TransmitSnapshot* snapshot) {
    live_courtesy_.reset();
    std::string fault;
    if(transmitting_watts_&&monitor_) {
        // Also cover errors before the audio provider took ownership.
        if(monitoring_)monitor_->transmitting(false);
        fault=monitor_->transmit_error();
        if(drive_) {
            const auto meters=transmit_meter_summary(*monitor_);
            std::lock_guard lock(drive_->mutex);
            if(drive_->prepared)drive_notice_="Prepared TX USB playback · "+drive_->prepared->description+
                " · RF watts unmeasured";
            if(!drive_->finished) {
                if(!drive_->lease.restore())drive_->fault="Check IC-7100 PCM level. Mixer restoration failed.";
                drive_->finished=true;
            }
            if(drive_->observation.meters.empty())drive_->observation.meters=meters;
            last_tx_notice_=ic7100_transmit_summary(drive_->observation);
            if(snapshot)*snapshot=std::move(drive_->observation);
            if(!drive_->fault.empty()) {
                if(!fault.empty())fault+=" · ";
                fault+=drive_->fault;
            }
        }
        if(!fault.empty())handoff_warning_=fault;
    }
    drive_.reset();drive_eligible_=false;strong_drive_eligible_=false;usb_check_={};
    transmitting_watts_.reset();
    dirty_=true;
    return fault;
}
std::shared_ptr<Monitor> SatellitePanel::survey_monitor() {
    if(!monitor_)monitor_=std::make_shared<Monitor>();
    return monitor_;
}
audio::ReceiveTuning SatellitePanel::matrix_tuning() {
    if(field(F::satellite_operation).selected!="track"||field(F::satellite_rig).selected!="auto")return {};
    if(!monitor_)monitor_=std::make_shared<Monitor>();
    // A listener can span several passes. Publish just a numeric phase.
    // The audio worker latches it only when a new tuning stream begins.
    return [tune=Monitor::matrix_tuning(monitor_),phase=capture_correction_,boundary=receive_pass_end_](double utc) {
        auto segment=tune(utc);
        if(segment) {
            segment->capture_correction_ms=phase->load(std::memory_order_relaxed);
            std::lock_guard lock(boundary->mutex);
            if(boundary->generation==segment->generation&&boundary->utc>0)
                segment->satellite_pass_end_utc=boundary->utc;
        }
        return segment;
    };
}
std::optional<double> matrix_receive_pass_end(const Orbit& orbit,Site site,double utc,
                                             unsigned radius,Adjustment fit) {
    for(const auto& pass:predict_passes(orbit,site,utc-2400.,4800.,fit,0.)) {
        if(pass.continuous||pass.start_utc>utc||pass.end_utc<utc-180.)continue;
        const auto guard=pass_uncertainty(orbit,site,utc,pass,0.,radius,fit);
        if(guard.end_seconds&&std::isfinite(*guard.end_seconds)&&*guard.end_seconds<=180.)
            return pass.end_utc+*guard.end_seconds+3.;
        break;
    }
    return {};
}
std::optional<double> SatellitePanel::live_pass_end() const {
    if(!live_context_||!live_transfer()||catalog()[transfer_->index].geostationary())return {};
    const auto& context=*live_context_;
    // The frozen reservation identifies this pass even if Auto is now
    // listening elsewhere or the operator is previewing another date.
    return matrix_receive_pass_end(context.orbit,context.site,transfer_->start_utc,
                                   context.radius,context.correction);
}
bool SatellitePanel::receiving_pass_tail(double utc) const {
    std::lock_guard lock(receive_pass_end_->mutex);
    return active_&&channel_&&accepted_channel_==channel_&&
        catalog()[*active_].norad==receive_pass_end_->norad&&
        *channel_==receive_pass_end_->channel&&receive_pass_end_->utc>0&&
        utc<=receive_pass_end_->utc+3.;
}
void SatellitePanel::matrix_data(double utc,std::uint64_t generation) {
    if(!monitoring_||!monitor_)return;
    const auto current=Monitor::matrix_tuning(monitor_)(utc);
    if(!current||current->generation!=generation)return;
    acquisition_.data(utc);
    if(!active_||!channel_||!predictions_.site||catalog()[*active_].geostationary())return;
    const auto& mode=catalog()[*active_];
    std::lock_guard lock(receive_pass_end_->mutex);
    if(receive_pass_end_->generation==generation&&receive_pass_end_->utc>utc-180.&&
       receive_pass_end_->norad==mode.norad&&receive_pass_end_->channel==*channel_)return;
    receive_pass_end_->generation=generation;
    receive_pass_end_->utc=0;
    receive_pass_end_->norad=mode.norad;
    receive_pass_end_->channel=*channel_;
    auto orbit=orbits_.at(mode.norad);
    auto fit=correction(mode.norad,utc);
    std::tie(orbit,fit)=passive_.reception(predictions_,orbit,utc);
    // The five-degree planning edge is not a physical end. Preserve the
    // assigned relay through the geometric horizon, its orbit/site bound
    // and three seconds for RF propagation and receive filter support.
    receive_pass_end_->utc=matrix_receive_pass_end(orbit,*predictions_.site,utc,
        predictions_.radius_miles,fit).value_or(0.);
}
void SatellitePanel::start_monitor() {
    if(!monitor_)monitor_=std::make_shared<Monitor>();
    if(monitoring_)return;
    monitor_->set_ft_intensive(field(F::satellite_ft_intensive).checked);
    tap_.set([listener=monitor_](std::span<const float> pcm,std::uint32_t rate){listener->audio(pcm,rate);});
    monitoring_=true;
}

bool SatellitePanel::protect_matrix(std::size_t i,double utc) {
    const auto& mode=catalog()[i];
    const auto& p=entries_[i].position;
    if(!p||p->elevation_deg<0||mode.matrix_receive_only()||!satellite_in_bands(mode,bands()))return false;
    if(mode.norad==7530&&sunlight_fraction(*p,utc)==0)return false;
    if(mode.norad==39444&&!ao73_thermal_eligible(orbits_.at(mode.norad),utc,correction(mode.norad,utc)))return false;
    const bool paired=field(F::satellite_target).selected=="ao7-pair";
    if(!paired&&(field(F::satellite_pass_use).selected!="auto"||field(F::satellite_relay_gaps).selected=="off"))
        return true; // No shared central DATA calendar was selected.
    auto orbit=orbits_.at(mode.norad);
    const auto site=*predictions_.site;
    const auto radius=predictions_.radius_miles;
    auto fit=correction(mode.norad,utc);
    std::tie(orbit,fit)=passive_.reception(predictions_,orbit,utc);
    auto it=protected_passes_.find(mode.norad);
    if(it==protected_passes_.end()||it->second.site!=site||it->second.radius!=radius||
       it->second.fit!=fit||!it->second.orbit.same_propagator(orbit)||
       utc<it->second.checked||utc-it->second.checked>1800) {
        // The TX forecast starts now and clips an ongoing pass. Recover its
        // true rise even when the operator first opens this page near LOS.
        ProtectedPass next{orbit,fit,site,radius,utc,{}};
        for(const auto& pass:predict_passes(orbit,site,utc-2400.,4800.,fit)) {
            if(pass.end_utc<utc-600.||pass.start_utc>utc+1800.)continue;
            next.pass=pass;
            next.guard=pass_uncertainty(orbit,site,utc,pass,5.,radius,fit).start_seconds.value_or(
                pass.end_utc-pass.start_utc);
            next.guard+=matrix_peer_guard_seconds(parents_.at(mode.norad),p->altitude_km);
            break;
        }
        it=protected_passes_.insert_or_assign(mode.norad,std::move(next)).first;
    }
    const auto& slot=it->second;
    // Both modes have identical sky positions. A simple elevation
    // tie-break would never visit B. An admitted word retains RX priority.
    if(paired)return slot.pass&&mode.inverting==(utc>=slot.pass->peak_utc);
    return slot.pass&&matrix_receive_window(*slot.pass,mode,utc,slot.guard);
}
void SatellitePanel::release(bool restore) {
    {
        // No visibility boundary survives a stopped/reopened radio or a
        // transition between real and virtual station ownership.
        std::lock_guard lock(receive_pass_end_->mutex);
        receive_pass_end_->generation=0;
        receive_pass_end_->utc=receive_pass_end_->channel=0;
        receive_pass_end_->norad=0;
    }
    if_split_.reset();
    if_pep_mod_.reset();
    acquisition_.reset();
    // stop() serializes RX verification ahead of restoration. An unverified
    // physical PTT or a lost link prevents the rig from restoring over TX.
    if(monitoring_) {
        dwell_={}; // No listening-window evidence survives release of the radio.
        tap_.set({});
        const bool controlled=radio_was_set_;
        if(drive_) {
            const auto meters=transmit_meter_summary(*monitor_);
            std::lock_guard lock(drive_->mutex);
            if(drive_->observation.meters.empty())drive_->observation.meters=meters;
        }
        monitor_->stop(restore);
        if(controlled) {
            const auto outcome=monitor_->status();
            handoff_warning_=!restore?"Satellite tuning stopped during TX · verify dials and split":
                outcome=="Satellite listening is off"?std::string{}:outcome;
        }
        radio_was_set_=false;
        monitoring_=false;
    }
}
void SatellitePanel::stop() {
    maintaining_=interim_rx_=false;
    picking_rx_=picking_tx_=false;
    clear_scale();
    release();
    reset_history();
    clear_reservation();path_loss_.reset();watts_.reset();link_summary_.clear();link_margin_.reset();cn0_.reset();
    accepted_channel_.reset();link_error_.clear();
    radio_was_set_=false;wall_utc_=rate_start_=0;
    last_tick_=0;
    simulation_.reset();
    simulating_=false;
    simulated_={};
    active_.reset();channel_.reset();dirty_=true;
    field(F::satellite_operation).selected="preview";
    if(field(F::satellite_ptt).selected=="civ")field(F::satellite_ptt).selected="auto";
}
void SatellitePanel::set_ft_intensive(bool enabled) {
    // Keep the same audio stream, tune, simulation clock and pass evidence.
    field(F::satellite_ft_intensive).checked=enabled;
    if(monitoring_)monitor_->set_ft_intensive(enabled);
    if(simulation_)simulation_->set_ft_intensive(enabled);
}
void SatellitePanel::source_changed() {
    // Neither a simulated tune request nor its diagnostic marks can cross
    // the boundary to the real serial port or prediction history.
    stop();
    virtual_source_=virtual_radio::active();
    reset_observations();
    clear_diagnostics();
    live_spots_cleared_utc_.reset();
    simulating_=false;simulated_utc_=wall_utc_=rate_start_=0;achieved_=0;
    last_tick_=last_map_=0;
}
void SatellitePanel::clear_diagnostics() {
    fixes_.clear();forecasts_.clear();
    grid_history_={};grids_changed_=true;
    for(auto& e:entries_) {
        e.evidence=0;e.observed=0;e.source.clear();e.last_use=0;
        e.decoded.clear();e.decoded_utc=e.fixed_utc=e.moving_utc=0;
    }
    dirty_=true;
}
void SatellitePanel::clear_map_spots() {
    // The monitor may still return a decode whose burst predates this action.
    // The simulator also retains its own reports across display updates.
    if(last_live_utc_>0)live_spots_cleared_utc_=last_live_utc_;
    if(simulation_)simulation_->clear_map_spots();
    simulated_.locations.clear();simulated_.grids={};
    fixes_.clear();map_grids_.clear();grid_history_={};
    grids_changed_=true;dirty_=true;
    ++revision_;
}
bool SatellitePanel::has_map_spots() const {
    return !fixes_.empty()||!map_grids_.empty()||!grid_history_.empty();
}
void SatellitePanel::restore_centers(double utc) {
    const auto tag=beacon_receiver_tag(receiver_serial_);
    if(!predictions_.site||!tag)return;
    // A validated fit clears center eligibility but must not erase the
    // provenance of the original orbit observations or relay slopes.
    if(predictions_.bind_receiver(tag)) {
        reset_receiver();
        error("Different USB receiver · cleared prior learned corrections and observations.");
        return;
    }
    for(std::size_t i=0;i<entries_.size();++i) {
        const auto& m=catalog()[i];
        auto& e=entries_[i];
        const auto history=predictions_.observations.find(m.norad);
        if(!direct_carrier(m)||history==predictions_.observations.end()||!orbits_.contains(m.norad))continue;
        const auto saved=predictions_.adjustments.find(m.norad);
        e.beacon_parent=saved!=predictions_.adjustments.end()&&saved->second.current(utc)?
            saved->second:Adjustment{};
        e.matrix_reference.reset();
        e.beacon=restore_beacon_track(parents_.at(m.norad),*predictions_.site,m,
            predictions_.radius_miles,history->second,tag,e.beacon_parent,utc);
        e.restored_center=e.beacon.bias(utc).has_value();
    }
}
void SatellitePanel::bind_beacon(std::size_t i,double utc) {
    auto& e=entries_[i];
    const auto parent=correction(catalog()[i].norad,utc);
    if(e.beacon_parent!=parent) {
        // Also catches expiry without a new validation result.
        e.beacon.reset();e.auxiliary.reset();e.matrix_reference.reset();
        e.beacon_parent=parent;e.restored_center=false;e.beacon_slot=-1;
    }
}
void SatellitePanel::reset_receiver(bool hardware_changed) {
    passive_.reset();protected_passes_.clear();orbits_=parents_;forecasts_.clear();
    acquisition_.reset();
    ++context_revision_;
    predictions_.relay_observations.clear();
    predictions_.adjustments.clear();
    if(hardware_changed) {
        forecasts_.clear();
        predictions_.observations.clear();
        if(!simulating_)clear_diagnostics();
    } else {
        // Changing only the TX uncertainty radius leaves both pass centers
        // and the RX disk unchanged. Drop the radius-dependent assessments.
        // forecast() rechecks the orbit corrections before reusing geometry.
        for(auto& [id,f]:forecasts_)f.rows.clear();
        for(auto& [id,history]:predictions_.observations)
            for(auto& sample:history)sample.receiver_tag=0;
    }
    for(auto& e:entries_) {
        if(hardware_changed)e.recovery.reset();
        e.assessed_fit={};
        e.fit_result=ReferenceProgress::collecting;
        e.beacon_parent={};
        e.relay_track={};
        e.beacon.reset();e.auxiliary.reset();e.matrix_reference.reset();e.restored_center=false;
        e.fixed_utc=e.moving_utc=0;e.beacon_slot=-1;
    }
}
void SatellitePanel::store_relay(std::size_t i) {
    const auto key=relay_key(catalog()[i]);
    auto records=entries_[i].relay_track.observations();
    if(records.empty())predictions_.relay_observations.erase(key);
    else predictions_.relay_observations.insert_or_assign(key,std::move(records));
}
void SatellitePanel::reset_observations() {
    passive_.reset();protected_passes_.clear();orbits_=parents_;forecasts_.clear();
    ++context_revision_;
    dwell_={};
    reset_history();
    clear_diagnostics();clear_reservation();
    simulation_.reset();
    simulated_={};
    release();
    for(auto& e:entries_) {
        e.recovery.reset();e.assessed_fit={};e.beacon_slot=-1;
        e.relay_track={};e.beacon.reset();e.auxiliary.reset();e.matrix_reference.reset();e.restored_center=false;e.beacon_parent={};
        e.fit_result=ReferenceProgress::collecting;
    }
    active_.reset();dirty_=true;
}
void SatellitePanel::restart_survey() {
    // A gain, mode or relay change starts new traffic counters, but the
    // receiver is still at the same station using the same parent elements.
    simulation_.reset();
    SurveyState next;
    next.references=std::move(simulated_.references);
    next.relay_tracks=std::move(simulated_.relay_tracks);
    next.adjustments=std::move(simulated_.adjustments);
    simulated_=std::move(next);
    rate_start_=0;
}
void SatellitePanel::set_radius(unsigned miles) {
    if(predictions_.radius_miles!=miles) {
        // The simulated listener moves inside the disk. Its old measurements
        // cannot be reused. The real station's nominal coordinates did not move.
        simulation_.reset();
        simulated_={};
        reset_receiver(false);
    }
    predictions_.radius_miles=miles;
    site_chosen_=std::chrono::steady_clock::now();
    field(F::satellite_radius).selected=std::to_string(miles);
    release();
    error(miles?"Station radius "+std::to_string(miles)+" mi · center unchanged.":
        "Exact site assumed · verify coordinates and height.");
}
bool SatellitePanel::can_use_gnss_site() const {
    return !transfer_&&!transmitting_watts_&&!monitoring_&&!location_edited_&&!height_edited_;
}
void SatellitePanel::use_gnss_site(ScanStation station) {
    if(!can_use_gnss_site()||!std::isfinite(station.site.latitude_deg)||
       !std::isfinite(station.site.longitude_deg)||!std::isfinite(station.site.altitude_m)||
       std::abs(station.site.latitude_deg)>90||std::abs(station.site.longitude_deg)>180||
       station.radius_miles<5||station.radius_miles>satellite::region_miles.back())return;
    const auto radius=std::find_if(satellite::region_miles.begin(),satellite::region_miles.end(),
        [&](unsigned miles){return miles>=station.radius_miles;});
    if(radius==satellite::region_miles.end())return;
    initialize();
    set_site(station.site);
    set_radius(*radius);
    if(station.chosen!=std::chrono::steady_clock::time_point{})site_chosen_=station.chosen;
    error("Community GNSS · approximate station · "+std::to_string(*radius)+" mi radius.");
}
void SatellitePanel::dismiss_map() {
    rotation_.reset();
    // Apply radio must never commit an abandoned, now hidden location edit.
    if(location_edited_&&predictions_.site)set_site(*predictions_.site);
    if(picking_rx_) {
        picking_rx_=false;
        if(rx_draft_)field(F::satellite_rx_status).text="Apply RX or choose a destination.";
        else reception_changed();
    }
    if(picking_tx_) {
        picking_tx_=false;
        field(F::satellite_tx_status).text=location_edited_?"Apply station to use edits.":"";
    }
}
void SatellitePanel::edit_position(F f,std::string text) {
    if(f!=F::satellite_latitude&&f!=F::satellite_longitude&&f!=F::satellite_altitude)return;
    location_edited_=true;
    picking_tx_=false;
    field(F::satellite_tx_status).text="Apply station to use edits.";
    field(f).text=std::move(text);
    auto& height=field(F::satellite_altitude).text;
    if(f==F::satellite_altitude) {
        height_edited_=!height.empty()&&height!="Auto"&&height!="auto";
        return;
    }
    // Keep an explicit height entered during the same edit, whichever
    // field was filled first. Only Apply changes the tracking geometry.
    if(height_edited_)return;
    try {
        const Site site{parse(field(F::satellite_latitude).text,90,"latitude"),
                        parse(field(F::satellite_longitude).text,180,"longitude")};
        if(predictions_.site&&same_coordinates(site,*predictions_.site))
            height=number(predictions_.site->altitude_m-geoid_undulation_m(*predictions_.site),2);
        else
            height=number(terrain_height_m(site.latitude_deg,site.longitude_deg),2);
    } catch(const std::invalid_argument&) {
        // A draft such as "-" is incomplete. Validate with feedback on Apply.
        height="Auto";
    }
}
void SatellitePanel::edit_reception(F f,std::string text) {
    if(transfer_||transmitting_watts_||(f!=F::satellite_rx_latitude&&f!=F::satellite_rx_longitude))return;
    field(f).text=std::move(text);
    rx_draft_=true;picking_rx_=picking_tx_=false;
    field(F::satellite_rx_status).text="Apply RX or choose a destination.";
}
std::string SatellitePanel::reception_label() const {
    if(!reception_)return simulating_?"Nearby (≈330 km)":"Local return";
    const auto& id=field(F::satellite_peer).selected;
    const auto& site=reception_->center;
    return id=="map"?number(site.latitude_deg,4)+"°, "+number(site.longitude_deg,4)+"°":id;
}
void SatellitePanel::reception_changed() {
    // Moving Other can filter offers, never regenerate a different Self pass.
    for(auto& [id,f]:forecasts_) {
        f.offers_valid=false;
        f.rows.clear();
    }
    ++revision_;dirty_=true;
    if(!rx_draft_&&!picking_rx_)
        field(F::satellite_rx_status).text=reception_?
            reception_label()+(rx_miles()?" · "+std::to_string(rx_miles())+" mi":" · point"):
            "Optional destination";
}
void SatellitePanel::set_reception(std::optional<Site> site,std::string_view name) {
    if(site)*site=at_ground(*site);
    apply_reception({site,site?rx_miles():0,std::chrono::steady_clock::now()},name);
}
void SatellitePanel::apply_reception(const StationDestination& other,std::string_view name) {
    const auto& site=other.site;
    picking_rx_=picking_tx_=rx_draft_=false;
    field(F::satellite_peer).selected=site?name:"nearby";
    if(site)reception_=MapReception{*site,other.radius_miles};
    else reception_.reset();
    destination_chosen_=other.chosen;
    field(F::satellite_rx_latitude).text=site?number(site->latitude_deg,7):"";
    field(F::satellite_rx_longitude).text=site?number(site->longitude_deg,7):"";
    field(F::satellite_rx_radius).enabled=site.has_value();
    field(F::satellite_rx_radius).selected=std::to_string(rx_miles());
    place_options();
    reception_changed();
    error({});
}
void SatellitePanel::adopt_station(const ScanStation& station) {
    if(!station.applied()||(site_chosen_&&station.chosen<=*site_chosen_)||!can_use_gnss_site())return;
    initialize();
    if(predictions_.site!=station.site)set_site(station.site,false);
    if(predictions_.radius_miles!=station.radius_miles)set_radius(station.radius_miles);
    site_chosen_=station.chosen;
    ++revision_;
}
void SatellitePanel::adopt_destination(const StationDestination& station) {
    if(!station.applied()||station.chosen<=destination_chosen_||
       transfer_||transmitting_watts_||monitoring_||rx_draft_)return;
    initialize();
    std::string_view name="map";
    if(station.site)for(const auto& city:satellite_places)
        if(same_coordinates(city.site,*station.site)) {name=city.name;break;}
    apply_reception(station,name);
}
void SatellitePanel::set_site(Site site,bool preserve_rounded) {
    const auto previous=predictions_.site;
    if(preserve_rounded&&previous&&same_coordinates(*previous,site)&&
       std::abs(previous->altitude_m-site.altitude_m)<=.0051) {
        site=*previous; // Re-applying rounded editor values preserves the saved fit's exact site.
    } else {
        predictions_.adjustments.clear();predictions_.observations.clear();predictions_.relay_observations.clear();
        reset_observations();
    }
    predictions_.site=site;
    picking_tx_=false;
    field(F::satellite_tx_status).text="Station set.";
    auto& place=field(F::satellite_place);
    place.selected="custom";
    for(const auto& v:satellite_places)
        if(std::abs(v.site.latitude_deg-site.latitude_deg)<1e-6&&
           std::abs(v.site.longitude_deg-site.longitude_deg)<1e-6)place.selected=v.name;
    place_options();
    field(F::satellite_latitude).text=number(site.latitude_deg,7);
    field(F::satellite_longitude).text=number(site.longitude_deg,7);
    field(F::satellite_altitude).text=number(site.altitude_m-geoid_undulation_m(site),2);
    height_edited_=location_edited_=false;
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
    if(models_)models_->publish_imports(predictions_,prediction_baseline_);
    error("Imported "+std::to_string(count)+" orbit(s). Save to keep them.");
}
bool SatellitePanel::activate(C command) {
    try {
        if(command==C::satellite_follow) {
            if(history_.empty())return false;
            timeline_.follow();
            render_cursor();
            return true;
        }
        if(command!=C::satellite_set_site&&command!=C::satellite_apply_tx)initialize();
        if(command==C::satellite_pick_tx) {
            if(transfer_||transmitting_watts_||rx_draft_)return false;
            picking_tx_=!picking_tx_;
            if(picking_tx_) {
                picking_rx_=false;
                timeline_.follow();last_map_=0;
                reception_changed();
                field(F::satellite_tx_status).text="Click the map to place Self.";
            } else field(F::satellite_tx_status).text=location_edited_?"Apply station to use edits.":"Placement cancelled.";
            dirty_=true;
            return true;
        }
        if(command==C::satellite_pick_rx||command==C::satellite_apply_rx) {
            if(transfer_||transmitting_watts_)return false;
            auto& hint=field(F::satellite_rx_status).text;
            if(command==C::satellite_pick_rx) {
                picking_rx_=!picking_rx_;
                if(picking_rx_) {
                    if(picking_tx_)field(F::satellite_tx_status).text=location_edited_?"Apply station to use edits.":"";
                    picking_tx_=false;
                    timeline_.follow();last_map_=0;
                    hint="Left-click the map to place RX.";
                } else hint=rx_draft_?"Apply RX or choose a destination.":"RX placement cancelled.";
                dirty_=true;
            } else {
                try {
                    set_reception(Site{parse(field(F::satellite_rx_latitude).text,90,"RX latitude"),
                                       parse(field(F::satellite_rx_longitude).text,180,"RX longitude")});
                } catch(const std::invalid_argument& e) {hint=e.what();return false;}
            }
            return true;
        }
        if(command==C::satellite_show_pass||command==C::satellite_show_model||
           command==C::satellite_show_calibration) {
            const bool model=command==C::satellite_show_model;
            const bool calibration=command==C::satellite_show_calibration;
            if(calibration&&(geo_only()||transfer_||transmitting_watts_))return false;
            if(calibration) {
                const auto saved=trims_.get(catalog()[trim_index_]);
                const bool draft=field(F::satellite_rx_trim).text!=(saved.rx_hz?compact(*saved.rx_hz):"Auto")||
                    field(F::satellite_tx_trim).text!=compact(saved.tx_hz);
                if(!draft) {
                    const auto& target=field(F::satellite_target).selected;
                    bool matched=false;
                    for(std::size_t i=0;i<catalog().size();++i) {
                        if(!catalog()[i].geostationary()&&target==key(i)) {
                            trim_index_=i;matched=true;break;
                        }
                    }
                    if(!matched&&active_&&!catalog()[*active_].geostationary())trim_index_=*active_;
                    show_trim();
                }
            }
            field(F::satellite_status).visible=!model&&!calibration;
            for(auto f:{F::satellite_trim_target,F::satellite_rx_trim,F::satellite_tx_trim,F::satellite_calibration_status})
                field(f).visible=calibration;
            for(auto f:relay_controls)field(f).visible=model;
            field(F::satellite_relay_status).visible=model;
            model_controls();
            if(model) {dirty_=true;update_relay_model(simulating_?simulated_utc_:now());}
            return true;
        }
        if(command==C::satellite_reset_calibration) {
            if(geo_only()||transfer_||transmitting_watts_||!field(F::satellite_trim_target).visible)return false;
            const auto& mode=catalog()[trim_index_];
            if(trims_.get(mode).rx_hz)restart_survey();
            trims_.set(mode,{});
            show_trim();dirty_=true;
            error("Automatic receive and nominal transmit restored for this satellite.");
            return true;
        }
        if(command==C::satellite_set_site||command==C::satellite_apply_tx) {
            if(transfer_||transmitting_watts_)return false;
            Site site{parse(field(F::satellite_latitude).text,90,"latitude"),
                      parse(field(F::satellite_longitude).text,180,"longitude")};
            const auto& height=field(F::satellite_altitude).text;
            const double msl=height.empty()||height=="Auto"||height=="auto"?
                terrain_height_m(site.latitude_deg,site.longitude_deg):parse(height,10000,"height in metres");
            if(msl < -500)throw std::invalid_argument("Height must be at least -500 m MSL");
            site.altitude_m=msl+geoid_undulation_m(site);
            if(!std::isfinite(site.altitude_m)||site.altitude_m>10000)
                throw std::invalid_argument("Check height (maximum 10000 m above WGS-84 ellipsoid)");
            initialize();
            if(command==C::satellite_apply_tx) {
                // The map applies the station alone. It cannot confirm PEP
                // or commit off-screen serial, converter or calibration edits.
                site_chosen_=std::chrono::steady_clock::now();
                set_site(site);
                error("Station coordinates applied.");
                return true;
            }
            const auto& offset=field(F::satellite_offset).text;
            std::optional<double> value;
            if(offset!="Auto"&&offset!="auto"&&!offset.empty())value=parse(offset,250000,"uplink offset in Hz");
            // A draft left in the hidden pane is not an instruction to
            // change either dial when applying station coordinates.
            const bool calibrating=!geo_only()&&field(F::satellite_trim_target).visible;
            const auto& trimmed=catalog()[trim_index_];
            std::optional<double> rx_trim;
            double tx_trim=0;
            if(calibrating) {
                const auto& trim=field(F::satellite_rx_trim).text;
                if(trim!="Auto"&&trim!="auto"&&!trim.empty())rx_trim=parse(trim,20000,"receive correction in Hz");
                const auto& tx_text=field(F::satellite_tx_trim).text;
                if(!tx_text.empty()&&!trimmed.receive_only())tx_trim=parse(tx_text,20000,"transmit correction in Hz");
            }
            const auto rx=parse(field(F::satellite_rx_lo).text,10489000000.,"QO-100 receive LO");
            const auto tx=parse(field(F::satellite_tx_lo).text,2399000000.,"QO-100 transmit LO");
            if(rx<0||tx<0)throw std::invalid_argument("Use positive low-side converter frequencies");
            const auto& port=field(F::satellite_serial).text;
            if(port!=requested_device_||rx!=rx_lo_||tx!=tx_lo_)release();
            // These converter controls apply only to QO-100. A TX change
            // there cannot invalidate another satellite's receive evidence.
            if(port!=requested_device_) {
                reset_receiver();
                requested_device_=port;
                usb_serial_.clear();usb_check_={};
                if(!usb_)device_=port;
            }
            if(rx!=rx_lo_)restart_survey();
            if(rx!=rx_lo_||tx!=tx_lo_)accepted_channel_.reset();
            rx_lo_=rx;tx_lo_=tx;
            if(location_edited_||!predictions_.site||!same_coordinates(*predictions_.site,site))
                site_chosen_=std::chrono::steady_clock::now();
            set_site(site);
            // Applying new coordinates or a calibration must not copy a
            // temporary bar offset to every other satellite.
            if(!scale_offset_||value!=scale_offset_) {
                if(scale_offset_||value!=custom_offset_)scale_rx_hz_.reset();
                scale_offset_.reset();
                custom_offset_=value;
            }
            if(calibrating) {
                if(trims_.get(trimmed).rx_hz!=rx_trim)restart_survey();
                trims_.set(trimmed,{rx_trim,tx_trim});
                show_trim();
            }
            if(!value)field(F::satellite_offset).text="Auto";
            else if(*value==0.)field(F::satellite_offset).text="0";
            error("Station set. Save predictions to remember this location.");
        } else if(command==C::satellite_reset_learning) {
            if(transfer_) {error("Finish the pending transfer before resetting learning.");return false;}
            if(field(F::matrix_source).selected=="simulation") {
                simulation_.reset();simulated_={};
                reset_history();clear_diagnostics();rate_start_=0;
                error("Simulation learning reset · live history and files unchanged.");
            } else {
                if(models_)models_->discard_phases(predictions_);
                predictions_.validations.clear();
                reset_receiver();
                reset_observations();
                error("Live learning reset · station and elements kept. Save predictions to keep this reset.");
            }
        } else if(command==C::satellite_reload) {
            if(transfer_||transmitting_watts_)return false;
#ifndef __EMSCRIPTEN__
            // Load before changing the current session so an I/O failure
            // leaves the operator's unsaved work intact.
            auto loaded=load_latest(prediction_directory());
            if(models_)models_->discard_phases(predictions_);
            reset_observations();
            predictions_=std::move(loaded);
            predictions_.elements.merge(builtin_elements());
            prediction_baseline_=predictions_;baseline_valid_=true;
            site_chosen_=std::chrono::steady_clock::now();
            field(F::satellite_radius).selected=std::to_string(predictions_.radius_miles);
            if(predictions_.site)set_site(*predictions_.site);
            else for(const auto& place:satellite_places)if(place.name=="Cedar Park TX") {
                set_site(at_ground(place.site));break;
            }
            rebuild();
            if(models_)models_->clear_imports();
            error(predictions_.warnings.empty()?"Reloaded local predictions.":
                  "Reloaded local predictions · "+predictions_.warnings.front());
#else
            return false;
#endif
        } else if(command==C::satellite_save) {
            // Live observations are persisted in predictions_ when accepted.
            // Do not replace them with a partially seeded or simulated survey.
            const auto root=prediction_directory();
            const double utc=now();
            if(!simulating_)passive_.schedule(root,predictions_,parents_,orbits_,utc,false,true);
            const auto path=save_prediction_changes(root,predictions_,prediction_baseline_,utc);
            if(models_)models_->clear_imports();
            passive_.persisted_phases(prediction_baseline_);
            const auto local=simulating_?std::filesystem::path{}:passive_.export_checked(root,predictions_,utc);
            std::string receipt=path.empty()?"":"Saved "+path.filename().string()+
                (path.extension()==".tle"?" + matching KVN":"");
            if(!local.empty())receipt+=(receipt.empty()?"":" · ")+std::string("Checked orbit · ")+
                display_prediction_directory()+"/observed/"+local.parent_path().filename().string()+"/"+local.filename().string()+" + matching KVN";
            if(receipt.empty())receipt="No prediction changes to save.";
            error(receipt+(simulating_?" · simulated observations excluded":""));
        } else if(command==C::satellite_load)import(field(F::satellite_import).text);
        return true;
    } catch(const std::filesystem::filesystem_error& e) {error("Prediction file error · "+e.code().message());}
      catch(const std::exception& e) {
          if(command==C::satellite_apply_tx)field(F::satellite_tx_status).text=e.what();
          error(e.what());
      }
    return false;
}
bool SatellitePanel::geo_only() const {
    return field(F::satellite_orbit).selected=="geo";
}
void SatellitePanel::power_options() {
    auto& power=field(F::satellite_power);
    power.options=ui::satellite_power_options(geo_only());
    const auto& saved=geo_only()?geo_power_:leo_power_;
    power.selected=!saved.empty()?saved:geo_only()?ui::satellite_geo_power_id:ui::satellite_auto_power_id;
}
void SatellitePanel::target_options() {
    auto& target=field(F::satellite_target);
    target.options={{"auto",geo_only()?"Select GEO":"Auto"}};
    target.selected=geo_only()?"auto":leo_target_;
    if(!geo_only())target.options.push_back({"ao7-pair","AO-7 A then B · two TX"});
    // FM repeaters occupy one shared channel. Surface only entries the
    // operator individually enabled in the satellite list.
    for(std::size_t i=0;i<entries_.size();++i) {
        const auto& m=catalog()[i];
        if(m.geostationary()!=geo_only()||!m.matrix_fm()||!entries_[i].enabled)continue;
        target.options.push_back({key(i),std::string(m.name)+" · FM single channel"});
    }
    for(bool receive_only:{false,true})for(std::size_t i=0;i<entries_.size();++i) {
        const auto& m=catalog()[i];
        if(m.geostationary()!=geo_only()||m.matrix_fm()||m.receive_only()!=receive_only)continue;
        target.options.push_back({key(i),std::string(m.name)+(receive_only?" · RX only":"")});
    }
    if(!geo_only()&&!std::ranges::any_of(target.options,[&](const auto& o) {
        return o.enabled&&o.id==target.selected;
    }))target.selected="auto";
    access_options();
}
void SatellitePanel::access_options() {
    // The timer command is a manual microphone PTT operation. Never offer
    // it on Auto, for a disabled row, or as part of scheduled DATA.
    auto& operation=field(F::satellite_operation);
    const auto& target=field(F::satellite_target).selected;
    const auto index=scale_index();
    const bool offer=index&&target==key(*index)&&eligible(*index)&&catalog()[*index].norad==27607;
    std::erase_if(operation.options,[](const auto& o){return o.id=="so50-tone";});
    if(offer)operation.options.push_back({"so50-tone","SO-50 · arm tone 74.4 Hz"});
    else if(operation.selected=="so50-tone")operation.selected="preview";
}
bool SatellitePanel::eligible(std::size_t i) const {
    const auto& target=field(F::satellite_target).selected;
    return entries_[i].enabled&&catalog()[i].geostationary()==geo_only()&&
        (target=="auto"?!geo_only():target=="ao7-pair"?catalog()[i].norad==7530:target==key(i));
}
void SatellitePanel::model_controls() {
    const bool show=field(F::satellite_status).visible||field(F::satellite_relay_status).visible;
    for(auto f:qo_controls)field(f).visible=show&&geo_only();
    for(auto f:{F::satellite_shared_cn0,F::satellite_indoor_loss,F::satellite_relay_gaps,F::satellite_pass_use})
        field(f).visible=show&&!geo_only();
}
bool SatellitePanel::select(F f,std::string_view id) {
    // Entering Satellite requests Track before the first poll. Retire
    // the old radio's state first, or that poll cancels the new choice.
    if(f==F::satellite_operation&&virtual_source_!=virtual_radio::active())source_changed();
    const bool leo_budget=f==F::satellite_shared_cn0||f==F::satellite_indoor_loss||
        f==F::satellite_relay_gaps||f==F::satellite_pass_use;
    if(leo_budget&&geo_only())return false;
    if((f==F::satellite_peer||f==F::satellite_rx_radius||f==F::satellite_gain||f==F::satellite_peer_gain||leo_budget)&&
       (transfer_||transmitting_watts_))return false;
    const bool converter=std::ranges::find(qo_controls,f)!=qo_controls.end();
    if((converter||f==F::satellite_bands||f==F::satellite_orbit)&&(transfer_||transmitting_watts_))return false;
    if(f==F::satellite_ptt&&!field(f).enabled)return false;
    if(f==F::satellite_operation&&id=="so50-tone"&&(transfer_||transmitting_watts_))return false;
    if(relay_control(f)&&(field(F::matrix_source).selected!="simulation"||transfer_))return false;
    if(f==F::satellite_ft4_callers&&(field(F::matrix_source).selected!="simulation"||transfer_))return false;
    if(f==F::satellite_list) {
        for(std::size_t i=0;i<entries_.size();++i)if(id==key(i)) {
            if(catalog()[i].geostationary()!=geo_only())return false;
            if(geo_only())return select(F::satellite_target,entries_[i].enabled?"auto":id);
            restart_survey();
            auto& e=entries_[i];e.enabled=!e.enabled;
            if(!e.enabled&&(field(F::satellite_target).selected==id||
                (field(F::satellite_target).selected=="ao7-pair"&&catalog()[i].norad==7530))) {
                clear_scale();
                field(F::satellite_target).selected="auto";
            }
            leo_target_=field(F::satellite_target).selected;
            target_options();
            error(std::string(catalog()[i].name)+(e.enabled?" enabled":" disabled"));
            return true;
        }
        return false;
    }
    auto& state=field(f);
    if(std::ranges::none_of(state.options,[&](const auto& o){return o.enabled&&o.id==id;}))return false;
    if(state.selected==id&&f!=F::satellite_place&&f!=F::satellite_peer)return false;
    if(f==F::satellite_trim_target) {
        if(geo_only()||transfer_||transmitting_watts_||!state.enabled||!state.visible)return false;
        const auto trim=trims_.get(catalog()[trim_index_]);
        if(field(F::satellite_rx_trim).text!=(trim.rx_hz?compact(*trim.rx_hz):"Auto")||
           field(F::satellite_tx_trim).text!=compact(trim.tx_hz)) {
            error("Apply radio before editing a different satellite trim.");
            return false;
        }
        for(std::size_t i=0;i<catalog().size();++i)if(id==key(i)) {
            trim_index_=i;show_trim();return true;
        }
        return false;
    }
    if(view_control(f)) {
        if(!state.enabled)return false;
        rotation_.reset();
        if(f==F::satellite_projection) {
            state.selected=id;
            view_.projection(id);
            for(std::size_t i=0;i<pins_.size();++i)pins_[i].track=track_sources_[i].sample(view_);
            ui::satellite_rotation_choices(field(F::satellite_rotation),id);
        } else if(view_.sky) {
            view_=Pointing::facing(view_,pins_);
            view_.rotate_sky(id);
        } else {
            // A momentary choice also works on hosts without pointer drag.
            if(id=="east")view_.longitude_deg+=30;
            if(id=="west")view_.longitude_deg-=30;
            if(id=="north")view_.latitude_deg+=20;
            if(id=="south")view_.latitude_deg-=20;
            if(id=="opposite") {
                view_.longitude_deg+=180;view_.latitude_deg=-view_.latitude_deg;
            }
            view_.latitude_deg=std::clamp(view_.latitude_deg,-90.,90.);
            view_.longitude_deg=std::remainder(view_.longitude_deg,360.);
        }
        if(view_.globe&&(!oriented_||id=="home")) {
            const auto site=predictions_.site.value_or(Site{});
            view_.latitude_deg=site.latitude_deg;view_.longitude_deg=site.longitude_deg;
            oriented_=true;
        }
        ++revision_;
        return true;
    }
    if(f==F::satellite_peer) {
        if(id=="nearby")set_reception({});
        else if(id=="map"&&reception_)set_reception(reception_->center);
        else {
            const auto city=std::ranges::find(satellite_places,id,&SatellitePlace::name);
            if(city==std::end(satellite_places))return false;
            set_reception(city->site,city->name);
        }
        return true;
    }
    if(f==F::satellite_rx_radius) {
        if(!reception_)return false;
        state.selected=id;
        reception_->radius_miles=static_cast<unsigned>(std::stoul(state.selected));
        destination_chosen_=std::chrono::steady_clock::now();
        reception_changed();
        return true;
    }
    if(f==F::satellite_orbit) {
        // Keep the moving-pass work list. Each visit to GEO needs a fresh,
        // explicit station choice, even if the equipment supports microwave.
        (geo_only()?geo_power_:leo_power_)=field(F::satellite_power).selected;
        if(!geo_only())leo_target_=field(F::satellite_target).selected;
        for(std::size_t i=0;i<entries_.size();++i)
            if(catalog()[i].geostationary())entries_[i].enabled=false;
        timeline_.follow();
    }
    // Preview and Track address the same Matrix pair. Transmit now also
    // passes through this transition before it reserves a live opening.
    const bool same_pair=f==F::satellite_operation&&
        (state.selected=="preview"||state.selected=="track")&&(id=="preview"||id=="track");
    if(f==F::satellite_target||(f==F::satellite_operation&&!same_pair)||f==F::satellite_orbit||
       (f==F::satellite_rig&&id!="auto"&&survey_side_))clear_scale();
    if(same_pair) {
        matrix_search_.reset();
        needle_hz_=rx_dial_=0;
    }
    if(f==F::satellite_rig&&id!="auto"&&scale_rx_hz_) {
        const auto i=scale_index();
        if(!i||!satellite_scale_at(catalog()[*i],*scale_rx_hz_))scale_rx_hz_.reset();
    }
    state.selected=id;
    if(f==F::satellite_orbit) {
        field(F::satellite_rx_lo).visible=field(F::satellite_tx_lo).visible=geo_only();
        field(F::satellite_peer_gain).visible=!geo_only();
        // With calibration open, switch to the converter/reference controls
        // that take its place on GEO.
        if(geo_only()&&field(F::satellite_trim_target).visible)activate(C::satellite_show_model);
        model_controls();
    }
    if(f==F::satellite_orbit) {power_options();target_options();}
    if(f==F::satellite_target) {
        for(std::size_t i=0;i<entries_.size();++i) {
            if((id==key(i)&&!catalog()[i].matrix_fm())||
               (id=="ao7-pair"&&catalog()[i].norad==7530))entries_[i].enabled=true;
            else if(geo_only()&&catalog()[i].geostationary())entries_[i].enabled=false;
        }
    }
    if(f==F::satellite_target)access_options();
    if(f==F::satellite_orbit||f==F::satellite_target) {
        accepted_channel_.reset();channel_.reset();watts_.reset();needs_converter_=false;
    }
    if(((f==F::satellite_operation&&id!="track")||(f==F::satellite_rig&&id!="auto"))&&
       field(F::satellite_ptt).selected=="civ")
        field(F::satellite_ptt).selected="auto";
    if(f==F::satellite_bands) {
        accepted_channel_.reset();
        dirty_=true;
        return true;
    }
    if(f==F::satellite_map_filter) {
        // Visibility belongs to the viewer. Preserve the playback cursor
        // and all live observations, including those for hidden beacons.
        if(timeline_.selection())render_cursor();
        else dirty_=true;
        return true;
    }
    if(f==F::satellite_area||f==F::satellite_country||f==F::satellite_region) {
        place_options(f);
        dirty_=true;return true;
    }
    if(f==F::satellite_place) {
        initialize();
        for(const auto& v:satellite_places)if(id==v.name) {
            set_site(at_ground(v.site));set_radius(5);
            error(std::string(v.name)+" · approximate centre and terrain height. Check antenna height.");
            break;
        }
        dirty_=true;return true;
    }
    if(f==F::satellite_radius) {
        set_radius(static_cast<unsigned>(std::stoul(state.selected)));
        return true;
    }
    if(f==F::satellite_health||f==F::satellite_ft4_callers||relay_control(f)) {
        // Changing the physical world invalidates its diagnostic history.
        rebuild();
        rate_start_=0;
        return true;
    }
    if(converter) {
        if(f==F::satellite_qo_rx_gain&&simulating_)restart_survey();
        if(active_&&catalog()[*active_].norad==43700)accepted_channel_.reset();
        dirty_=true;
        return true;
    }
    if(f==F::satellite_ptt) {dirty_=true;return true;}
    if(f==F::satellite_courtesy) {
        // Recheck pass eligibility and the modeled mean power.
        if(field(F::satellite_rig).selected=="auto")accepted_channel_.reset();
        for(auto& [id,forecast]:forecasts_)forecast.rows.clear();
        dirty_=true;
        return true;
    }
    if(f==F::satellite_speed) {
        speed_=static_cast<unsigned>(std::stoul(state.selected));
        wall_utc_=rate_start_=0;achieved_=0;dirty_=true;
        return true;
    }
    if(f==F::satellite_gain||f==F::satellite_power||f==F::satellite_margin||f==F::satellite_noise) {
        accepted_channel_.reset();
        if(f==F::satellite_gain||f==F::satellite_noise)restart_survey();
        dirty_=true;
        return true;
    }
    if(f==F::satellite_peer_gain||leo_budget) {
        accepted_channel_.reset();
        for(auto& [id,forecast]:forecasts_)forecast.rows.clear();
        dirty_=true;
        return true;
    }
    restart_survey();
    release();active_.reset();notice_.clear();dirty_=true;
    return true;
}
bool SatellitePanel::drag(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool motion,bool expanded) {
    if(!view_.rotatable()||!initialized_||x>=w||y>=h||w>16384||h>16384)return false;
    if(!motion) {
        rotation_.reset();
        const SatelliteGlobe camera(w,h,view_,pins_);
        // One diameter sweeps a hemisphere, even when the fitted Earth in
        // the orbital view is smaller than a pixel.
        rotation_=Rotation{x,y,w,h,expanded,Pointing::facing(view_,pins_,w,h),view_.sky?Pointing::drag_step(w,h):90./std::max(1.,camera.surface.radius),picking_rx_,picking_tx_,
                           revision==revision_&&!dirty_&&!timeline_.selection()&&!transfer_&&!transmitting_watts_,{}};
        if(rotation_->editable&&!picking_rx_&&!picking_tx_)
            if(const auto pin=satellite_hit(pins_,x,y,w,h,expanded,view_))rotation_->target=track_sources_.at(*pin).index;
        return false;
    }
    if(!rotation_||rotation_->w!=w||rotation_->h!=h||rotation_->expanded!=expanded)return false;
    rotation_->editable=false;
    const auto& a=*rotation_;
    view_.drag_from(a.start,double(x)-a.x,double(y)-a.y,a.degrees_per_pixel);
    ++revision_;
    return true;
}
void SatellitePanel::click(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool right,bool expanded) {
    if(revision!=revision_||dirty_||!initialized_||timeline_.selection()||transfer_||transmitting_watts_)return;
    // A quick press and release can span several simulated frames. Require
    // the same target under both painted points. Direct clicks from hosts
    // without drag support still use the single displayed revision above.
    if(view_.rotatable()&&!right&&rotation_) {
        const auto a=*rotation_;
        rotation_.reset();
        if(!a.editable||a.pick_rx!=picking_rx_||a.pick_tx!=picking_tx_||x!=a.x||y!=a.y||w!=a.w||h!=a.h||expanded!=a.expanded)return;
        if(!picking_rx_&&!picking_tx_) {
            const auto pin=satellite_hit(pins_,x,y,w,h,expanded,view_);
            if(!pin||a.target!=track_sources_.at(*pin).index)return;
        }
    }
    if(picking_rx_&&!right) {
        if(const auto site=satellite_site(x,y,w,h,expanded,view_,pins_))set_reception(*site);
    } else if(right||picking_tx_) {
        if(auto site=satellite_site(x,y,w,h,expanded,view_,pins_)) {
            const auto viewport=legacy_ui::map_viewport(w,h,expanded);
            const auto near_station=[&](Site previous) {
                if(view_.compass>=0) {
                    const Pointing camera(w,h,view_,pins_);
                    const auto p=camera.project(previous.latitude_deg,previous.longitude_deg);
                    return std::hypot(p.x-x,p.y-y)<=std::max(4.,5*1.609344*camera.scale/6371.);
                }
                if(!view_.globe)return same_region_click(previous,*site,viewport.width,viewport.height);
                const SatelliteGlobe camera(w,h,view_,pins_);
                const auto p=camera.project(camera.surface,previous.latitude_deg,previous.longitude_deg);
                const auto q=camera.project(camera.surface,site->latitude_deg,site->longitude_deg);
                const double five_miles=5*1.609344;
                const double chord=2*camera.surface.radius*std::sin(five_miles/(2*SatelliteGlobe::earth_km));
                return p.z>=0&&(std::hypot(p.x-x,p.y-y)<=4.||std::hypot(p.x-q.x,p.y-q.y,p.z-q.z)<=chord);
            };
            if(right&&!picking_tx_&&predictions_.site&&near_station(*predictions_.site)) {
                auto it=std::ranges::find(region_miles,predictions_.radius_miles);
                if(it==region_miles.end()||++it==region_miles.end())it=region_miles.begin();
                set_radius(*it);
                return;
            }
            set_site(at_ground(*site));
            set_radius(region_miles.front());
            error("Map position applied. Refine coordinates and height for tracking.");
        }
    } else if(auto pin=satellite_hit(pins_,x,y,w,h,expanded,view_))select(F::satellite_list,key(track_sources_.at(*pin).index));
}
BitmapSource SatellitePanel::map(bool expanded) const {
    return satellite_map(pins_,predictions_.site,map_radius_,map_grids_,expanded,reception_,view_,timeline_.utc());
}
void SatellitePanel::remember(const Detection& d) {
    if(!d.qth||d.kind==Detection::power)return;
    if(!simulating_&&live_spots_cleared_utc_&&d.utc<=*live_spots_cleared_utc_)return;
    const auto same=[&](const Detection& prev) {
        return prev.qth->latitude_deg==d.qth->latitude_deg&&prev.qth->longitude_deg==d.qth->longitude_deg;
    };
    auto it=std::ranges::find_if(fixes_,same);
    if(it!=fixes_.end()&&it->utc>=d.utc)return;
    if(it!=fixes_.end())fixes_.erase(it);
    if(fixes_.size()>=256)fixes_.erase(fixes_.begin());
    fixes_.push_back(d);
}
const std::map<int,Adjustment>& SatellitePanel::adjustments() const {
    if(simulating_&&!simulated_.references.empty())return simulated_.adjustments;
    const auto& base=simulating_?predictions_.adjustments:passive_.phases(predictions_);
    if(std::ranges::none_of(base,[&](const auto& a){return !orbits_.at(a.first).published();}))return base;
    scoped_adjustments_=base;
    std::erase_if(scoped_adjustments_,[&](const auto& a){return !orbits_.at(a.first).published();});
    return scoped_adjustments_;
}
std::vector<PassTarget> SatellitePanel::virtual_pass_targets() {
    initialize();
    std::vector<PassTarget> out;
    if(!predictions_.site)return out;
    const auto utc=station_clock::utc_now();
    for(std::size_t i=0;i<entries_.size()&&i<catalog().size();++i) {
        if(!eligible(i))continue;
        const auto norad=catalog()[i].norad;
        const auto orbit=orbits_.find(norad);
        if(orbit==orbits_.end()||std::ranges::find(out,norad,&PassTarget::norad)!=out.end())continue;
        out.push_back({norad,orbit->second,*predictions_.site,correction(norad,utc),5.,true});
    }
    return out;
}
Adjustment SatellitePanel::correction(int id,double utc) const {
    const auto& current=adjustments();
    auto it=current.find(id);
    // Limit station-fit extrapolation and never rewrite its parent orbit epoch.
    if(it!=current.end()&&it->second.current(utc))return it->second;
    return {};
}
std::optional<Position> SatellitePanel::position(std::size_t i,double utc) const {
    const int id=catalog()[i].norad;
    return adjusted_position(orbits_.at(id),utc,predictions_.site.value_or(Site{}),correction(id,utc));
}
double SatellitePanel::offset(std::size_t i) const {
    if(catalog()[i].matrix_fm())return 0.;
    if(scale_offset_&&field(F::satellite_target).selected==key(i))return *scale_offset_;
    return passband_offset(catalog()[i],custom_offset_);
}
double SatellitePanel::downlink(std::size_t i) const {
    if(scale_rx_hz_&&field(F::satellite_target).selected==key(i))return *scale_rx_hz_;
    return matrix_downlink_center(catalog()[i],offset(i));
}
std::optional<std::size_t> SatellitePanel::scale_index() const {
    if(transfer_)return transfer_->index;
    const auto& target=field(F::satellite_target).selected;
    if(target=="auto"||target=="ao7-pair")return active_&&eligible(*active_)?active_:std::nullopt;
    for(std::size_t i=0;i<entries_.size();++i)if(target==key(i))return i;
    return {};
}
bool SatellitePanel::tracking_reference() const {
    if(transfer_||field(F::satellite_operation).selected!="track"||
       field(F::satellite_target).selected=="auto")return false;
    const auto index=scale_index();
    return index&&catalog()[*index].matrix_receive_only();
}
double SatellitePanel::scale_hz() const {
    const auto i=scale_index();
    if(!i)return 0;
    const auto& m=catalog()[*i];
    const auto& operation=field(F::satellite_operation).selected;
    if(!transfer_) {
        if(survey_hz_)return *survey_hz_;
        if(needle_hz_&&i==active_)return needle_hz_;
        if(operation=="beacon")return m.selected_beacon_hz();
        if(operation=="listen")return listening_center_hz(m)-lower_relay_shift_hz(m);
    }
    if(m.matrix_fm_audio()&&(transfer_||operation=="track"))return matrix_downlink_center(m,0.);
    return m.receive_only()?m.downlink_hz:downlink(*i);
}
double SatellitePanel::scale_uplink_hz() const {
    const auto i=scale_index();
    if(!i||catalog()[*i].matrix_receive_only())return 0.;
    const auto& op=field(F::satellite_operation).selected;
    if(!transfer_&&(maintaining_||(op!="track"&&op!="preview")))return 0.;
    return catalog()[*i].uplink_hz+offset(*i);
}
std::optional<MatrixScaleSearch> SatellitePanel::scale_forecast(std::size_t i) const {
    if(i>=catalog().size())return {};
    const auto& m=catalog()[i];
    if(m.matrix_receive_only()||m.matrix_fm())return {};
    // Legacy has no committed Matrix profile or live acquisition step. Show
    // the Auto rendezvous and the actual IF plan's nominal acquisition and
    // tone envelopes, without an extra allowance for a particular pass.
    const auto placement=matrix_if_plan(m,0.,0.,trims_.get(m).rx_hz.has_value()||virtual_radio::active());
    const double center=matrix_downlink_center(m,matrix_channel(m).offset_hz)+placement.shift_hz;
    const auto& band=placement.band;
    return MatrixScaleSearch{center,band.high,center+band.low-band.half_span,
                             center+band.high+band.half_span,true};
}
ScaleWindows SatellitePanel::scale_windows() const {
    ScaleWindows view;
    const auto& op=field(F::satellite_operation).selected;
    if(!transfer_&&!beacon_tile_) {
        if(op=="scan"&&needle_hz_&&scale_index()==active_)
            view.ft_dial_hz=needle_hz_-satellite_ft_audio_hz;
        if(op=="listen") {
            const double hz=scale_hz();
            if(hz>0)view.ft_dial_hz=hz-(survey_ft_?satellite_ft_audio_hz:audio_hz);
        }
    }
    if(monitoring_&&radio_was_set_&&active_&&scale_index()==active_&&!transfer_&&
       (view.ft_dial_hz||op=="beacon"||beacon_tile_||tracking_reference())) {
        // Show the covered channel centers in nominal downlink Hz. Neither
        // the physical placement bias nor Doppler moves the operator's pin.
        if(const double center=scale_hz();center>0)
            view.ft_search_hz=std::pair{center-browser_if_radius,center+browser_if_radius};
    }
    if(matrix_search_&&active_&&scale_index()==active_&&
       (matrix_search_->forecast||(channel_&&channel_==accepted_channel_)))
        view.matrix=matrix_search_;
    return view;
}
void SatellitePanel::clear_scale() {
    auto& draft=field(F::satellite_offset).text;
    if(scale_offset_&&draft==compact(*scale_offset_))draft=offset_draft_;
    scale_offset_.reset();
    scale_rx_hz_.reset();
    survey_hz_.reset();
    survey_ft_=false;
    survey_side_=false;
    matrix_search_.reset();
    needle_hz_=rx_dial_=0;
}
bool SatellitePanel::tune_scale(const ScalePoint& point) {
    const auto i=scale_index();
    if(!i||transfer_||transmitting_watts_||(monitoring_&&monitor_->physical_ptt()))return false;
    const auto& m=catalog()[*i];
    auto& draft=field(F::satellite_offset).text;
    const bool same_station=active_==i||(!active_&&field(F::satellite_target).selected==key(*i));
    const auto accepted=same_station&&!maintaining_&&field(F::satellite_operation).selected=="track"?
        accepted_channel_:std::nullopt;
    const auto retune=[&] {
        if(simulation_)restart_survey();
        acquisition_.reset();
        // A drag can pin Auto, clear active_ and move both halves repeatedly
        // before the next poll. Keep the last accepted carrier, never grant
        // the new one. The radio and search require an exact channel match
        // after poll has recomputed it, even if the drag returns to its start.
        accepted_channel_=field(F::satellite_operation).selected=="track"?accepted:std::nullopt;
        channel_.reset();watts_.reset();
        dirty_=true;
        return true;
    };
    if(point.path==ScalePath::reset) {
        clear_scale();
        if(!m.matrix_receive_only()&&!m.matrix_fm()) {
            custom_offset_.reset();
            draft="Auto";
        }
        return retune();
    }
    if(!std::isfinite(point.downlink_hz)||!std::isfinite(point.uplink_hz)||point.downlink_hz<=0)return false;
    const bool beacon=point.mark==ScaleMark::beacon||point.mark==ScaleMark::auxiliary;
    const bool matrix=point.mark==ScaleMark::matrix;
    const double delta=(point.downlink_hz-m.downlink_hz)*(m.inverting?-1.:1.);
    // Reject stale clicks from another relay. A beacon or FM activity
    // marker never selects a Matrix uplink, even for an FM voice pair.
    if(beacon) {
        if(point.uplink_hz!=0||!(point.downlink_hz==m.beacon_hz||point.downlink_hz==m.auxiliary_beacon_hz||
            (m.norad==43700&&(point.downlink_hz==m.downlink_hz||point.downlink_hz==10490000000.))))return false;
    } else if(point.mark==ScaleMark::receive) {
        // Only the IC-7100 acquisition envelope extends the tuneable axis.
        // Revalidate here too, after any target or radio change during a drag.
        const auto rx=satellite_scale_at(m,point.downlink_hz,{.wide_if=true});
        if(field(F::satellite_rig).selected!="auto"||point.uplink_hz!=0||
           !rx||rx->mark!=ScaleMark::receive)return false;
    } else if(point.mark==ScaleMark::fm) {
        if(!m.fm_only||(delta!=0&&delta!=alternate_fm_shift_hz(m)))return false;
    } else if(m.receive_only()||std::abs(delta)>m.bandwidth_hz/2||
              point.uplink_hz!=m.uplink_hz+delta||(matrix&&delta!=matrix_channel(m).offset_hz))return false;
    if(point.mark==ScaleMark::ft) {
        const auto* preset=satellite_ft_preset(m);
        if(!preset||point.downlink_hz!=satellite_ft_marker_hz(m,*preset))return false;
    }

    const auto& current=field(F::satellite_operation).selected;
    const bool uplink=point.path==ScalePath::uplink;
    const bool together=point.path==ScalePath::together;
    const bool sweep=uplink||point.path==ScalePath::downlink||together;
    const bool linear=!m.matrix_receive_only()&&!m.matrix_fm();
    const bool tracking=linear&&(current=="track"||current=="preview");
    if(uplink&&(!tracking||beacon||point.mark==ScaleMark::receive||
       !satellite_channel_in_passband(m,delta,settings())))return false;
    const auto target=key(*i);
    if(sweep&&tracking) {
        // A snapped frequency is just a coordinate during a split gesture.
        // Do not recall an FT survey or disarm a valid Matrix uplink when
        // correcting the downlink into the receive-only shoulder.
        if(beacon)return false;
        double tx=uplink?delta:offset(*i);
        if(together) {
            const auto shifted=satellite_scale_together_uplink(m,scale_hz(),scale_uplink_hz(),point.downlink_hz);
            if(!shifted||!*shifted)return false;
            tx=*shifted-m.uplink_hz;
            if(!satellite_channel_in_passband(m,tx,settings()))return false;
        }
        const double rx=uplink?downlink(*i):point.downlink_hz;
        if(field(F::satellite_target).selected!=target&&!select(F::satellite_target,target))return false;
        clear_scale();
        if(tx!=passband_offset(m,custom_offset_)) {
            offset_draft_=draft;
            scale_offset_=tx;
            draft=compact(tx);
        }
        if(rx!=matrix_downlink_center(m,tx))scale_rx_hz_=rx;
        return retune();
    }
    // Plain clicks sweep the receiver. Only a deliberate change during
    // Track Matrix edits the paired channel, and leave the outer ~1.1 kHz
    // of each edge for listening. The actual waveform is checked separately.
    const bool paired=point.mark==ScaleMark::tuning&&field(F::satellite_operation).selected=="track"&&
        std::abs(delta)+1100<=m.bandwidth_hz/2&&satellite_channel_in_passband(m,delta,settings());
    const auto operation=beacon?"beacon":!sweep&&(matrix||paired)?"track":"listen";
    // Retain the FT audio reference across relative moves. Switching to
    // the normal survey reference would shift the USB dial by another 50 Hz.
    const bool ft=(!together&&point.mark==ScaleMark::ft)||((sweep||point.relative)&&survey_ft_);
    if(field(F::satellite_target).selected!=target&&!select(F::satellite_target,target))return false;
    if(field(F::satellite_operation).selected!=operation&&!select(F::satellite_operation,operation))return false;
    clear_scale();
    if(matrix&&!sweep) {
        custom_offset_.reset();
        draft="Auto";
    } else if(paired&&!sweep) {
        offset_draft_=draft;
        scale_offset_=delta;
        draft=compact(delta);
    } else {
        survey_hz_=point.downlink_hz;
        survey_ft_=ft;
        survey_side_=point.mark==ScaleMark::receive;
    }
    return retune();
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
        if(!eligible(i)||!e.position)continue;
        const auto& m=catalog()[i];
        if(operation=="so50-tone"&&(target!=key(i)||m.norad!=27607||e.position->elevation_deg<=0))continue;
        if(operation=="track"&&target=="auto"&&m.norad==39444&&
           !ao73_thermal_eligible(orbits_.at(m.norad),utc,correction(m.norad,utc)))continue;
        if(operation=="track"&&m.geostationary()&&e.position->elevation_deg<5.)continue;
        if(operation=="track"&&target=="ao7-pair"&&!protect_matrix(i,utc))continue;
        // Keep a deliberate listen and a blind search possible with stale
        // elements. Only Auto following spends this time on another mode.
        if(!survey&&target=="auto"&&m.norad==7530&&sunlight_fraction(*e.position,utc)==0)continue;
        if(beacon&&!(target=="auto"?m.beacon_hz:m.selected_beacon_hz()))continue;
        if(operation=="track"&&target=="auto"&&m.matrix_receive_only())continue;
        if(!listen&&!survey&&!beacon&&!m.matrix_receive_only()&&!satellite_in_bands(m,bands()))continue;
        const auto bounds=region_bounds(*e.position,predictions_.radius_miles);
        const double allowance=(listen||beacon)?bounds.elevation_error_deg:0.;
        if(!survey&&target=="auto"&&e.position->elevation_deg+allowance<0)continue;
        if(automatic_usb) {
            const bool valid=listen||beacon||survey?survey_radio(m,operation,rx_lo_):
                satellite_dials(m,offset(i),settings(),e.position->range_rate_km_s).supported;
            if(!valid) {
                needs_converter_=true;
                continue;
            }
        }
        candidates.push_back({i,e.position->elevation_deg,e.last_use});
    }
    const auto choice=select_window(candidates,utc,survey,active_,since_);
    const auto next=choice.index;
    if(listen) {
        beacon_tile_=false;
        if(automatic_usb&&next&&!simulating_&&!survey_hz_) {
            const auto& m=catalog()[*next];
            beacon_tile_=m.beacon_only||dwell_.visit(m,orbits_.at(m.norad),*predictions_.site,utc,correction(m.norad,utc));
        }
    }
    if(survey&&next&&(scan_time_!=choice.tile_time||active_!=next||dirty_||beacon_tile_!=choice.beacon_tile)) {
        beacon_tile_=choice.beacon_tile;
        scan_time_=choice.tile_time;scan_slope_=0;
        const auto after=position(*next,utc+1);
        if(after)scan_slope_=-catalog()[*next].downlink_hz*
            (after->range_rate_km_s-entries_[*next].position->range_rate_km_s)/c;
    }
    if(next!=active_) {
        if(!next)release();
        active_=next;since_=utc;last_map_=0;
    }
    if(active_)entries_[*active_].last_use=utc;
}
void SatellitePanel::collect_fit() {
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    using namespace std::chrono_literals;
    if(!fit_.valid()||fit_.wait_for(0s)!=std::future_status::ready)return;
    const bool current=fit_revision_==context_revision_&&!virtual_radio::active();
    try {
        const auto result=fit_.get();
        if(current&&fit_mode_<entries_.size()&&catalog()[fit_mode_].norad==fit_norad_) {
            const auto old=predictions_.adjustments.find(fit_norad_);
            auto& status=entries_[fit_mode_].fit_result;
            if(result&&old!=predictions_.adjustments.end()&&old->second.reference_utc==result->reference_utc) {
                status=ReferenceProgress::retained;
                return;
            }
            status=result?ReferenceProgress::accepted:ReferenceProgress::rejected;
            if(!simulation_&&!simulating_)passive_.phase_result(predictions_,fit_norad_,result);
            if(!predictions_.finish_validation(fit_norad_,result))return;
            if(auto history=predictions_.observations.find(fit_norad_);history!=predictions_.observations.end())
                for(auto& sample:history->second)sample.receiver_tag=0;
            for(std::size_t i=0;i<entries_.size();++i)
                if(catalog()[i].norad==fit_norad_) {
                    entries_[i].beacon.reset();entries_[i].auxiliary.reset();entries_[i].restored_center=false;
                    entries_[i].beacon_slot=-1;
                }
            forecasts_.clear();
            std::string message=std::string(catalog()[fit_mode_].name)+(result?
                " · later pass supports a local correction":
                " · later fit rejected. Reverted to original elements");
            if(automatic_file_saving_&&!simulation_&&baseline_valid_) {
                try {
                    const auto path=save_validated_prediction_learning(
                        prediction_directory(),predictions_,prediction_baseline_,now());
                    passive_.persisted_phases(prediction_baseline_);
                    message+=path.empty()?" · no eligible prediction changes":" · auto-saved "+path.filename().string();
                } catch(const std::exception& e) {
                    message+=" · automatic save failed: "+std::string(e.what());
                }
            } else message+=". Save to keep it.";
            error(std::move(message));
        }
    } catch(const std::exception& e) {
        if(current)error(std::string("Passive fit failed · ")+e.what());
    }
#endif
}
void SatellitePanel::observe(double utc) {
    if(virtual_radio::active()) {
        if(monitor_) (void)monitor_->take();
        return;
    }
    for(auto& e:entries_)e.relay_track.advance(utc);
    if(!monitoring_||!predictions_.site)return;
    for(const auto& r:monitor_->take()) {
        if(maintaining_) {
            passive_.observe(r,utc);
            // Surface decoded activity in the ordinary list and map. Only
            // the survey may interpret a power hit as a moving reference.
            if(r.detection.kind==Detection::power)continue;
        }
        if(r.detection.center_probe!=CenterProbe::off)continue;
        if(r.mode_index>=entries_.size()||(!maintaining_&&r.mode_index!=active_))continue;
        const auto& d=r.detection;
        if(!std::isfinite(d.utc)||d.utc>utc+1||utc-d.utc>90||!std::isfinite(d.audio_hz))continue;
        const auto& m=catalog()[r.mode_index];
        const double rf=r.dial_hz+d.audio_hz+(m.norad==43700?rx_lo_:0.);
        auto& e=entries_[r.mode_index];
        const auto p=position(r.mode_index,d.utc);
        if(!p)continue;
        const double q=1-p->range_rate_km_s/c;
        const bool scan=maintaining_||field(F::satellite_operation).selected=="scan";
        const bool beacon=field(F::satellite_operation).selected=="beacon";
        const auto rx_trim=trims_.get(m).rx_hz;
        const bool in_band=downlink_candidate(m,rf,q,scan,rx_trim);
        const bool relay=!m.receive_only()&&in_band;
        if(clock_evidence_&&relay&&!simulating_&&p->elevation_deg>=0&&
           (d.kind==Detection::ft4||d.kind==Detection::ft8))
            clock_evidence_->observe(d,p->range_km,utc);
        const double reference_hz=nearest_beacon_hz(m,rf);
        const bool raw_reference=beacon_candidate(m.norad,reference_hz,rf,q,scan);
        const bool reference=(d.kind==Detection::power||d.kind==Detection::cw)&&
            (raw_reference||trimmed_beacon_activity(m,reference_hz,rf,q,scan,rx_trim));
        // A narrow SSB slice of FM can indicate activity. Do not treat
        // modulation peaks as a known-frequency reference or an FT caller.
        const bool fm=m.fm_only&&d.kind==Detection::power&&in_band;
        if(!reference&&!relay&&!fm)continue;
        remember(d);
        const bool automatic=field(F::satellite_rig).selected=="auto";
        const bool listening_beacon=m.beacon_only||beacon||beacon_tile_;
        const bool power=d.kind==Detection::power;
        const bool morse=d.kind==Detection::cw;
        const bool identified=reference&&identified_cw(m,d);
        // Compare absolute RF before accepting an orbit measurement. A manual
        // dial is a suggestion, not a CI-V readback. Never train on it.
        const bool compare=power&&raw_reference&&listening_beacon&&automatic&&
            !(m.beacon_only&&rx_trim&&!scan)&&
            !passive_.ambiguous(predictions_,parents_,*predictions_.site,m.norad,reference_hz,d.utc,rf);
        // Switching between two different carriers must not count as
        // spacecraft motion, even when their local offsets happen to agree.
        if(compare)bind_beacon(r.mode_index,d.utc);
        auto& trajectory=reference_hz==m.beacon_hz?e.beacon:e.auxiliary;
        if(compare)trajectory.reference(m.norad,reference_hz);
        const auto motion=compare?trajectory.observe(d.utc,rf,reference_hz*q,scan,d.audio_hz,d.snr_db):BeaconTrack::Motion::provisional;
        if(motion==BeaconTrack::Motion::stationary) {
            e.fixed_utc=d.utc;
            if(e.evidence==1&&e.moving_utc+90<d.utc) {
                e.evidence=0;e.observed=0;e.source.clear();
            }
            continue;
        }
        if(motion==BeaconTrack::Motion::moving)e.moving_utc=d.utc;
        if(compare&&motion==BeaconTrack::Motion::provisional&&d.utc-e.fixed_utc<30)continue;
        const int level=power||(morse&&!identified)?1:2;
        // A historical decode can upgrade a newer power hit, but must not
        // replace a more recent decode of the same quality.
        if(level>e.evidence||(level==e.evidence&&d.utc>e.observed)||d.utc-e.observed>day) {
            e.evidence=level;e.observed=d.utc;
            e.source=d.kind==Detection::ft8?"FT8":d.kind==Detection::ft4?"FT4":
                morse?(identified?"CW ID":"CW ?"):motion==BeaconTrack::Motion::moving?"Doppler":"Power "+number(d.snr_db)+" dB";
            if(d.ft_intensive)e.source+=" deep";
            if(!d.text.empty()&&!power&&d.utc>=e.decoded_utc) {
                e.decoded=decoded_text(e.source,d);e.decoded_utc=d.utc;
            }
        }
        if(maintaining_)continue;
        // A relayed FT signal has an unknown transmitting station, its own
        // Doppler and possibly active compensation. Never fit its RF as CW.
        const bool listen=field(F::satellite_operation).selected=="listen";
        if(listen&&automatic&&relay&&!beacon_tile_)dwell_.observe_ft(m,d);
        if(listen&&automatic&&relay&&!beacon_tile_&&d.track&&r.virtual_rate_hz_s) {
            e.relay_track.observe(parents_.at(m.norad),*predictions_.site,m,predictions_.radius_miles,
                                  d,*r.virtual_rate_hz_s,rf);
            store_relay(r.mode_index);
        }
        if(motion==BeaconTrack::Motion::moving&&reference_hz==m.beacon_hz&&direct_carrier(m)) {
            if(!scan&&e.beacon.bias(d.utc))e.restored_center=false;
            e.assessed_fit={};
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
            auto fit=submit_beacon_measurement(e.recovery,predictions_,parents_.at(m.norad),
                *predictions_.site,m,trajectory,d.utc,rf,beacon_receiver_tag(receiver_serial_),scan,!fit_.valid());
            if(fit) {
                fit_revision_=context_revision_;fit_norad_=m.norad;fit_mode_=r.mode_index;
                try {
                    fit_=std::async(std::launch::async,std::move(fit));
                } catch(const std::exception& ex) {
                    error(std::string("Cannot start passive fit · ")+ex.what());
                }
            }
#else
            // Browser and fiber builds have no independent worker for this fit.
            submit_beacon_measurement(e.recovery,predictions_,parents_.at(m.norad),
                *predictions_.site,m,trajectory,d.utc,rf,beacon_receiver_tag(receiver_serial_),scan,false);
#endif
        }
    }
}
Site SatellitePanel::peer() const {
    if(simulating_&&reception_)return reception_->center;
    // With no explicit destination, live tracking estimates the local return.
    auto site=*predictions_.site;
    if(simulating_) {
        site.latitude_deg+=site.latitude_deg>=0?-3.:3.;
        return at_ground(site);
    }
    return site;
}
RelayModel SatellitePanel::relay_model() const {
    if(field(F::matrix_source).selected!="simulation")return {};
    RelayModel model;
    const auto& gain=field(F::satellite_relay_gain).selected;
    if(gain=="idle20")model.gain_basis=RelayGainBasis::idle_minus20;
    else if(gain=="idle12")model.gain_basis=RelayGainBasis::idle_minus12;
    else if(gain=="idle0")model.gain_basis=RelayGainBasis::noise_limit;
    else model.gain_delta_db=parse(gain,14,"relay gain change");
    model.noise_delta_db=parse(field(F::satellite_relay_noise).selected,14,"satellite noise change");
    model.output_fraction=parse(field(F::satellite_relay_output).selected,100,"shared output")/100.;
    const auto& load=field(F::satellite_relay_load).selected;
    if(load!="auto")model.background=parse(load,100,"other users' demand")/100.;
    return model;
}
void SatellitePanel::update_relay_model(double utc) {
    auto& text=field(F::satellite_relay_status).text;
    std::ostringstream out;out.imbue(std::locale::classic());
    const bool simulate=field(F::matrix_source).selected=="simulation";
    const auto& ref=field(F::satellite_qo_reference).selected;
    if(geo_only()) {
        out<<"QO-100 · ";
        if(ref=="unverified")out<<"unverified converter · no Matrix fit";
        else if(ref=="model")out<<"model only · ±100 Hz, 0.5 Hz/s";
        else if(ref=="stable")out<<"verified ±100 Hz, 0.5 Hz/s";
        else out<<"verified ±250 Hz, 1.5 Hz/s";
    } else {
        const auto& shared=field(F::satellite_shared_cn0).selected;
        const auto& choice=field(F::satellite_pass_use).selected;
        out<<"LEO waveform · ";
        if(shared=="auto")out<<((choice=="shortest"||(choice=="auto"&&field(F::satellite_relay_gaps).selected=="off"))?
            "Auto from estimated link":"Auto · public word durations");
        else out<<"shared "<<shared<<" dB-Hz · Margin "<<field(F::satellite_margin).selected<<" dB\n"
                <<"Match the satellite, shared level and Margin at both stations.";
        out<<"\nPeer indoor loss "<<field(F::satellite_indoor_loss).selected<<" dB · assumed";
        out<<"\nRelay gaps "<<field(F::satellite_relay_gaps).selected
           <<" · match at both stations";
        out<<"\nPass use · ";
        if(choice=="shortest")out<<"Shortest";
        else if(choice=="auto")out<<(field(F::satellite_relay_gaps).selected=="off"?
            "Shortest (relay gaps off)":"Auto · 50% of typical pass");
        else out<<choice<<" s minimum per DATA word";
    }
    out<<"\n"<<(simulate?"Simulation assumptions":"Spacecraft simulation controls inactive in live audio")<<'\n';
    std::optional<std::size_t> selected=active_;
    const auto& target=field(F::satellite_target).selected;
    if(target!="auto")for(std::size_t i=0;i<entries_.size();++i)
        if(target==key(i)) {selected=i;break;}
    if(!selected||*selected>=entries_.size()) {
        out<<"Select a relay or wait for a pass to compare its local Matrix budget.\n"
           <<"Gain, spacecraft RX noise, available RF and other demand are independent.\n"
           <<"The choices affect simulation. Radio power limits and courtesy have their own controls.";
        text=out.str();return;
    }
    const auto i=*selected;
    const auto& mode=catalog()[i];
    out<<mode.name<<'\n';
    if(mode.matrix_fm()) {
        out<<"Single channel · capture required. Extra uplink power cannot raise the fixed downlink.\n"
           <<"See Pass and radio for the capture and useful signal estimates. Linear gain controls do not apply.";
        text=out.str();return;
    }
    if(mode.receive_only()) {
        out<<"Receive-only target. No linear transponder, Matrix uplink or relay gain comparison.";
        text=out.str();return;
    }
    const auto payload=transponder(mode);
    out<<"Reference gain to EIRP "<<number(payload.gain_db(),1)<<" dB\n";
    out<<"Chosen gain to EIRP "<<number(relay_gain_db(mode,payload,relay_model()),1)<<" dB\n";
    std::ostringstream evidence;evidence.imbue(std::locale::classic());
    evidence<<"Idle levels use nominal amplified passband noise relative to shared output. "
            <<"Cross-relay examples are hypothetical.\n";
    if(mode.norad==7530)
        evidence<<"AO-7 historical transfer point. Present gain and solar supply remain uncertain.\n";
    else if(mode.norad==43700)
        evidence<<"QO-100 station study. Gain includes the spacecraft transmit beam.\n";
    else evidence<<"Gain is provisional. Shared output ratings alone do not measure amplification.\n";
    if(payload.shared_watts>0)
        evidence<<"Design or reported shared RF "<<compact(payload.shared_watts)<<" W\n";
    else evidence<<"Shared RF uses a scenario with no published total here.\n";
    if(payload.historical_pep_watts>0)
        evidence<<"Historical PEP "<<compact(payload.historical_pep_watts)<<" W · "
                <<(mode.inverting?"average reference 1.6 W":"ratings differ by source")<<"\n";
    if(mode.norad==7530&&!mode.inverting)
        evidence<<"Historical reduced sensitivity · compare −14 dB gain and 0 or +14 dB RX noise. Current state unknown.\n";
    evidence<<"Reference satellite input at 20% modeled demand "<<number(target_input_dbm(mode),1)<<" dBm\n";
    if(!predictions_.site) {out<<evidence.str();text=out.str();return;}
    const auto up=position(i,utc);
    const auto down=adjusted_position(orbits_.at(mode.norad),utc,destination(),correction(mode.norad,utc));
    if(!up||!down||up->elevation_deg<=0||down->elevation_deg<=0) {
        out<<"No shared path now. A comparison needs both ends above the horizon.\n"<<evidence.str();
        text=out.str();return;
    }
    auto budget=settings();
    if(simulate) {
        budget.health=planning_health(orbits_.at(mode.norad),mode,utc,budget);
        if(matrix_interruption(mode,budget.gap_seconds).gap_seconds)
            out<<"On-state link estimate · gap allowance in waveform margin\n";
    }
    if(automatic_courtesy()&&exposure(i,offset(i),*predictions_.site,predictions_.radius_miles,utc))
        budget.courtesy=matrix::AveragePower::voice;
    const bool automatic=budget.watts==0;
    if(transfer_&&transfer_->index==i&&utc<transfer_->start_utc) {
        budget.watts=transfer_->link.effective_watts;
        budget.automatic_power=false;
        budget.courtesy=transfer_->link.courtesy;
    } else if(active_==i&&channel_&&watts_) {
        budget.watts=*watts_;
        budget.automatic_power=false;
    }
    if(live_courtesy_&&active_==i)budget.courtesy=live_courtesy_->level->load(std::memory_order_relaxed);
    const auto quote=satellite_link(mode,*up,*down,budget,offset(i));
    // Hold the very same local drive for the comparison. A better gain
    // hypothesis cannot improve the estimate by commanding more watts.
    auto reference=budget;
    reference.watts=quote.effective_watts;reference.automatic_power=false;
    reference.relay_model={};
    const auto base=satellite_link(mode,*up,*down,reference,offset(i));
    out<<"RF setting "<<drive_text(quote.effective_watts)<<" · "<<drive_text(quote.mean_watts())
       <<" mean · "<<drive_text(quote.peak_watts())<<" peak\n"
       <<demand_text(mode,up->range_km,budget.gain_db,quote.effective_watts,quote.courtesy,automatic);
    if(!std::isfinite(quote.cn0_db_hz)||!std::isfinite(base.cn0_db_hz)) {
        out<<"No usable modeled relay path or output at this instant.\n"<<evidence.str();
        text=out.str();return;
    }
    const auto& legs=quote.relay;
    show_station_budget(out,mode,budget,legs);
    if(simulate) {
        auto comparison=budget;
        comparison.watts=quote.effective_watts;
        comparison.automatic_power=false;
        comparison.relay_model.gain_delta_db=0;
        out<<"At fixed drive · C/N₀ (dB-Hz)\n";
        for(const auto& [basis,label]:{
            std::pair{RelayGainBasis::profile,"Profile"},
            std::pair{RelayGainBasis::idle_minus20,"Idle −20"},
            std::pair{RelayGainBasis::idle_minus12,"Idle −12"},
            std::pair{RelayGainBasis::noise_limit,"Idle 0"}}) {
            comparison.relay_model.gain_basis=basis;
            const auto estimate=satellite_budget(mode,*up,*down,comparison);
            out<<label<<" ";
            if(std::isfinite(estimate.cn0_db_hz))out<<number(estimate.cn0_db_hz,1);
            else out<<"unavailable";
            out<<'\n';
        }
    }
    out<<"Operating gain before compression "<<number(legs.linear_gain_db,1)<<" dB\n"
       <<"Combined C/N₀ reference "<<number(base.cn0_db_hz,1)<<" dB-Hz\n"
       <<"Selected model "<<number(quote.cn0_db_hz,1)<<" dB-Hz\n"
       <<"Spacecraft RX noise "<<number(legs.noise.spacecraft_system_kelvin)<<" K\n"
       <<"Available shared output "<<compact(legs.available_eirp_watts)<<" W EIRP\n"
       <<"Wanted "<<compact(std::pow(10.,legs.carrier_eirp_dbw/10.))
       <<" W · other "<<compact(legs.other_eirp_watts)<<" W\n"
       <<"Forwarded noise "<<compact(legs.noise_eirp_watts)<<" W EIRP\n"
       <<"Shared gain reduction "<<number(legs.compression_db,1)<<" dB\n"
       <<"Ideal single-user ceiling "<<number(legs.solo_ceiling_cn0_db_hz,1)<<" dB-Hz\n"
       <<"Ceiling carrier "<<compact(legs.solo_ceiling_eirp_watts)
       <<" W EIRP · enough gain, translated noise, no background or companion\n";
    if(quote.plan.fits)out<<"10 bits "<<number(quote.ten_seconds,1)<<" s · margin "
        <<number(quote.plan.margin_db+(quote.shared_cn0_db_hz?quote.cn0_db_hz-quote.plan.cn0_db_hz:0.),1)<<" dB\n";
    else out<<"Matrix no fit · "<<quote.plan.limit<<'\n';
    show_interleave_fallback(out,quote);
    out<<evidence.str()<<"Conditional estimates. Local FT4 receptions do not determine absolute relay gain.";
    text=out.str();
}
std::optional<matrix::SatelliteChannel> SatellitePanel::tracking_channel() const {
    if(!channel_||!active_)return {};
    return matrix::SatelliteChannel::scheduled(catalog()[*active_].norad);
}
std::optional<Qo100Station> SatellitePanel::tracking_converter() const {
    if(!channel_||!active_||catalog()[*active_].norad!=43700)return {};
    return settings().qo100;
}
bool SatellitePanel::tracking_so131() const {
    const auto index=transfer_&&!interim_rx_?std::optional{transfer_->index}:active_;
    return index&&catalog()[*index].norad==101101;
}
bool SatellitePanel::tracking_so131_narrow() const {
    // The narrower direct-FSK alphabet is selected only for the SO-131
    // channel. It is independent of the FM-D audio grid.
    return channel_&&tracking_so131();
}
bool SatellitePanel::tracking_fm_audio() const {
    return channel_&&active_&&catalog()[*active_].matrix_fm_audio();
}
bool SatellitePanel::automatic_pass_rx() const {
    return channel_&&active_&&(!transfer_||interim_rx_)&&!simulating_&&!geo_only()&&
        field(F::satellite_operation).selected=="track"&&field(F::satellite_pass_use).selected=="auto"&&
        field(F::satellite_relay_gaps).selected!="off"&&pass_data_target(catalog()[*active_])>0;
}
bool SatellitePanel::automatic_pass_profile() const {
    // Once a train is reserved, keep quoting its public calendar. Only
    // idle tracking should start all the parallel receive calendars.
    return automatic_pass_rx()||(transfer_&&!interim_rx_&&active_==transfer_->index&&
                                 transfer_->pass_target_seconds>0.);
}
std::vector<matrix::LinkPlan> SatellitePanel::receive_plans() const {
    if(!automatic_pass_rx())return {};
    return pass_receive_plans(catalog()[*active_],*channel_,settings());
}
matrix::Interruption SatellitePanel::tracking_interruption() const {
    if(!channel_||!active_)return {};
    if(transfer_&&!interim_rx_&&transfer_->index==*active_)return transfer_->link.inputs.interruption;
    const auto budget=settings();
    auto gap=matrix_interruption(catalog()[*active_],budget.gap_seconds);
    gap.minimum_word_seconds=budget.minimum_word_seconds;
    if(automatic_pass_rx()) {
        const auto floors=pass_word_options(catalog()[*active_],*channel_,budget);
        if(!floors.empty())gap.minimum_word_seconds=floors.front();
    }
    return gap;
}
SatelliteBands SatellitePanel::bands() const {
    const auto& choice=field(F::satellite_bands).selected;
    return choice=="microwave"?SatelliteBands::microwave:
           choice=="extended"?SatelliteBands::extended:SatelliteBands::amateur;
}
std::string SatellitePanel::station_gain(F override_field) const {
    const auto& value=field(override_field).selected;
    if(value!="same")return value;
    // QO-100 has separate calibrated converter and dish controls. The
    // terrestrial Auto vertical pattern has no meaning in that chain.
    const auto& local=field(F::satellite_gain).selected;
    return local=="auto"?"0":local;
}
SatelliteSettings SatellitePanel::settings() const {
    const auto& pass_use=field(F::satellite_pass_use).selected;
    const auto& age=field(F::satellite_orbit_scenario).selected;
    const auto aging=!simulating_?OrbitScenario::standard:age=="early"?OrbitScenario::early:
        age=="late"?OrbitScenario::late:age=="exact"?OrbitScenario::exact:OrbitScenario::standard;
    const auto& noise=field(F::satellite_noise).selected;
    const auto& health=field(F::satellite_health).selected;
    const auto& ref=field(F::satellite_qo_reference).selected;
    const auto reference=ref=="stable"||(ref=="model"&&simulating_)?Qo100Reference::stable:
        ref=="tracked"?Qo100Reference::tracked:ref=="model"?Qo100Reference::preview:Qo100Reference::unverified;
    const Qo100Station chain{reference,parse(station_gain(F::satellite_qo_tx_gain),40,"QO TX gain"),
        parse(station_gain(F::satellite_qo_rx_gain),40,"QO RX gain"),tx_lo_,rx_lo_};
    const auto power=ui::satellite_power_selection(field(F::satellite_power).selected);
    if(!power||(geo_only()&&power->automatic()))throw std::invalid_argument("Check satellite TX power");
    const auto& tx_gain=field(F::satellite_gain).selected;
    const auto& rx_gain=field(F::satellite_peer_gain).selected;
    SatelliteSettings budget{power->watts,
        tx_gain=="auto"?0.:parse(tx_gain,40,"gain"),
        parse(field(F::satellite_margin).selected,30,"margin"),
        noise=="quiet"?NoiseEnvironment::quiet:noise=="noisy"?NoiseEnvironment::noisy:NoiseEnvironment::typical,
        field(F::satellite_rig).selected=="auto",
        !simulating_||health=="reference"?SpacecraftScenario::reference:
        health=="stressed"?SpacecraftScenario::stressed:SpacecraftScenario::typical,{},manual_courtesy(),relay_model(),aging,chain,bands(),automatic_courtesy(),
        rx_gain=="same"?std::optional<double>{}:
            rx_gain=="auto"?0.:parse(rx_gain,40,"peer receive gain"),
        geo_only()||field(F::satellite_shared_cn0).selected=="auto"?std::optional<double>{}:
            parse(field(F::satellite_shared_cn0).selected,55,"shared C/N0"),
        geo_only()?0.:parse(field(F::satellite_indoor_loss).selected,70,"peer indoor loss"),trims_,
        geo_only()||field(F::satellite_relay_gaps).selected=="auto"?std::optional<double>{}:
            field(F::satellite_relay_gaps).selected=="off"?0.:
            parse(field(F::satellite_relay_gaps).selected,20,"relay gap"),
        geo_only()||pass_use=="auto"||pass_use=="shortest"?0.:
            parse(pass_use,pass_word_floors.back(),"seconds per word"),
        !geo_only()&&pass_use=="auto"&&field(F::satellite_relay_gaps).selected!="off",
        power->scale,avoid_fragile()};
    budget.automatic_tx_antenna=!geo_only()&&uses_vertical_antenna(budget.gain_db);
    budget.automatic_rx_antenna=!geo_only()&&uses_vertical_antenna(budget.peer_gain_db.value_or(budget.gain_db));
    // A live virtual relay has its own small translation error. Suppress
    // only the automatic RS-44 correction for the measured physical pass.
    if(virtual_source_&&field(F::matrix_source).selected!="simulation") {
        const auto modes=catalog();
        const auto rs44=std::ranges::find(modes,44909,&Mode::norad);
        if(rs44!=modes.end()&&!trims_.get(*rs44).rx_hz)
            budget.trims.set(*rs44,{0.,trims_.get(*rs44).tx_hz});
    }
    // A displaced receive dial is a local correction, never a second
    // change to the public Matrix carrier or the scheduled uplink. Apply
    // it in the spacecraft frame so both AF and IF get the same Doppler.
    if(scale_rx_hz_)if(const auto i=scale_index()) {
        const auto& m=catalog()[*i];
        const double delta=downlink(*i)-matrix_downlink_center(m,offset(*i));
        if(delta)budget.trims.set(m,{matrix_rx_trim_hz(m,budget)+delta,matrix_tx_trim_hz(m,budget)});
    }
    return budget;
}
void SatellitePanel::forecast(double utc) {
    if(!predictions_.site)return;
    if(forecasts_.empty()||utc<forecast_utc_||utc-forecast_utc_>=day) {
        forecasts_.clear();forecast_utc_=utc;
    }
    bool exposure_changed=false;
    for(const auto& m:catalog()) {
        auto& f=forecasts_[m.norad];
        const auto correction_now=correction(m.norad,utc);
        if(f.reference==correction_now&&f.offers_valid)continue;
        const auto& orbit=orbits_.at(m.norad);
        if(f.reference!=correction_now) {
            exposure_changed|=power_sensitive(m);
            f.rows.clear();
            f.local_from=utc;
            f.local=predict_passes(orbit,*predictions_.site,utc,pass_forecast_seconds,correction_now);
            f.reference=correction_now;
        }
        f.offers.clear();
        const bool filter=(reception_||(simulating_&&m.geostationary()))&&!m.matrix_receive_only();
        std::vector<Pass> common;
        if(filter)common=predict_common_passes(orbit,*predictions_.site,destination(),f.local_from,
                                               pass_forecast_seconds,correction_now,5.,rx_miles());
        std::span<const Pass> rest=filter&&m.geostationary()?common:f.local;
        while(!rest.empty()) {
            const auto group=rest.first(pass_group_size(rest));
            rest=rest.subspan(group.size());
            // A correction can expire mid-pass. Only prefilter a whole
            // disjoint overflight, never an individual prediction segment.
            if(filter&&!m.geostationary()&&std::ranges::none_of(common,[&](const Pass& overlap) {
                return overlap.start_utc<group.back().end_utc&&group.front().start_utc<overlap.end_utc;
            }))continue;
            for(const auto& w:group)f.offers.push_back({w,group.front().start_utc});
        }
        f.offers_valid=true;
    }
    // A fit for a disabled input can change the budget of a different target.
    if(exposure_changed&&(automatic_courtesy()||avoid_fragile()))
        for(auto& [id,forecast]:forecasts_)forecast.rows.clear();
}
bool SatellitePanel::queue_transfer(std::size_t words,std::optional<unsigned> repeats) {
    if(!simulating_||field(F::matrix_source).selected!="simulation")return false;
    return schedule(SatelliteSchedule::simulated,simulated_utc_,words,repeats,true);
}
std::vector<std::string> SatellitePanel::live_choices() const {
    std::vector<std::string> result;
    for(auto f:{F::matrix_source,F::satellite_operation,F::satellite_target,F::satellite_rig,F::satellite_orbit,F::satellite_bands,
                F::satellite_ptt,F::satellite_power,F::satellite_gain,F::satellite_margin,
                F::satellite_noise,F::satellite_courtesy,F::satellite_peer,F::satellite_rx_radius,F::satellite_peer_gain,
                F::satellite_shared_cn0,F::satellite_indoor_loss,F::satellite_relay_gaps,F::satellite_pass_use,F::matrix_radio_mode})
        result.push_back(field(f).selected);
    result.push_back(field(F::satellite_rx_trim).text);
    result.push_back(field(F::satellite_tx_trim).text);
    result.push_back(field(F::satellite_trim_target).selected);
    for(auto f:qo_controls)result.push_back(field(f).selected);
    return result;
}
bool SatellitePanel::queue_live(double utc,std::size_t words,std::optional<unsigned> repeats,
                                bool prefer_current,double remaining_quiet_seconds) {
    const auto& source=field(F::matrix_source).selected;
    if(transfer_||simulating_||!std::isfinite(utc)||(source!="live"&&source!="duplex")||
       field(F::satellite_operation).selected!="track")return false;
    initialize();
    if(!refresh_predictions(utc,true,false))return false;
    return schedule(SatelliteSchedule::conditional,utc,words,repeats,prefer_current,remaining_quiet_seconds);
}
bool SatellitePanel::prediction_covers(const SatelliteOpportunity& op,double start_utc,double latest_end_utc) const {
    const auto id=catalog()[op.index].norad;
    return (orbits_.at(id).published()||passive_.receive_orbit(id,latest_end_utc))&&
           correction(id,start_utc)==op.correction&&correction(id,latest_end_utc)==op.correction;
}
bool SatellitePanel::schedule(SatelliteSchedule kind,double utc,std::size_t words,
                              std::optional<unsigned> repeats,bool prefer_current,double remaining_quiet_seconds) {
    if(transfer_||field(F::satellite_operation).selected=="so50-tone"||!std::isfinite(remaining_quiet_seconds)||remaining_quiet_seconds<0)return false;
    if(geo_only()&&remaining_quiet_seconds>0) {
        error("Wait for the TX quiet interval before starting an attended GEO contact.");return false;
    }
    if(!predictions_.site) {error("Apply your station location before scheduling a pass.");return false;}
    if(picking_rx_||picking_tx_||rx_draft_) {
        error(picking_rx_?"Pick the RX center on the map or cancel RX placement.":
              picking_tx_?"Pick your station on the map or cancel station placement.":
                          "Apply RX coordinates on the full map or select an RX destination.");
        return false;
    }
    const bool live=kind==SatelliteSchedule::conditional;
    if(geo_only()&&!prefer_current) {
        error("Use Transmit now for attended GEO operation.");return false;
    }
    if(geo_only()&&field(F::satellite_target).selected=="auto") {
        error("Select a GEO target for an attended contact.");return false;
    }
    const auto budget=settings();
    const bool controlled=budget.automatic_power;
    if(geo_only()&&controlled) {
        error("QO-100 TX unsupported by the IC-7100. Select a suitable manual station.");return false;
    }
    const auto [earliest,slack]=launch_timing(utc,live,controlled,automatic_ptt(),prefer_current,remaining_quiet_seconds);
    forecast(utc);
    struct Candidate : SatelliteOpportunity { double rise; };
    std::vector<Candidate> opportunities;
    const auto& target=field(F::satellite_target).selected;
    const bool paired=target=="ao7-pair"&&live;
    std::size_t in_band_targets=0,ci_v_dial_targets=0;
    bool local_geometry_exists=false;
    bool stale_elements=false,future_elements=false;
    for(std::size_t i=0;i<entries_.size();++i) {
        if(!eligible(i))continue;
        const auto& mode=catalog()[i];
        if(budget.avoid_fragile&&mode.norad==7530) {
            if(target!="auto") {error("Auto (Avoid Fragile) excludes both AO-7 uplinks.");return false;}
            continue;
        }
        if(live&&controlled&&mode.matrix_fm_audio()&&!automatic_ptt()) {
            if(target!="auto") {error("FM-D uplink requires Auto or CI-V PTT.");return false;}
            continue;
        }
        if(paired&&offset(i)!=matrix_channel(mode).offset_hz) {
            error("AO-7 A then B requires the standard Matrix channels.");return false;
        }
        if(mode.matrix_receive_only()) {
            if(target!="auto") {error("Receive-only target · select a Matrix relay for a transfer.");return false;}
            continue;
        }
        const double x=offset(i);
        if(!satellite_in_bands(mode,budget.bands)) {
            if(target!="auto") {
                error(std::string(mode.name)+" is outside the selected frequency range.");
                return false;
            }
            continue;
        }
        ++in_band_targets;
        const double element_age=utc-orbits_.at(mode.norad).epoch_utc();
        if(element_age<0)future_elements=true;
        else if(element_age>7*day)stale_elements=true;
        if(controlled&&!satellite_dials(mode,x,budget).supported) {
            if(paired) {error("AO-7 A then B needs both radio paths.");return false;}
            if(mode.norad==43700&&target!="auto") {
                error("QO-100 dial cannot be encoded for CI-V. Check converter LOs and Apply radio.");
                return false;
            }
            if(target!="auto") {
                error(std::string(mode.name)+" dial is outside the IC-7100 CI-V range with the current radio setup. "
                      "Check converter LOs and Apply radio, or select Manual dials.");
                return false;
            }
            continue;
        }
        if(controlled)++ci_v_dial_targets;
        if(mode.norad==43700&&!qo100_limits(budget.qo100->reference)) {
            if(target!="auto") {
                error("QO-100 needs a verified frequency reference in Pass and radio. Check both converters and monitor the downlink.");
                return false;
            }
            continue;
        }
        const auto& f=forecasts_.at(mode.norad);
        if(std::ranges::any_of(f.local,[&](const Pass& pass){return pass.end_utc>earliest;}))
            local_geometry_exists=true;
        for(const auto& [w,rise]:f.offers) {
            if(w.end_utc<=earliest||(mode.geostationary()&&w.start_utc>utc))continue;
            const double setup=live&&controlled&&automatic_ptt()&&mode.norad==27607?
                std::max(slack,so50_launch_slack_seconds):slack;
            opportunities.push_back({{i,w,x,correction(mode.norad,w.peak_utc),predictions_.radius_miles,
                                     (automatic_courtesy()||avoid_fragile())?&orbits_:nullptr,&adjustments(),
                                     setup,prefer_current,rx_miles(),mode.geostationary()||reception_.has_value()},rise});
        }
    }
    std::ranges::sort(opportunities,{},[](const auto& op){return op.window.start_utc;});
    std::optional<SatelliteTransfer> best;
    Adjustment planned_correction{};
    bool prediction_rejected=false,receiver_rejected=false;
    std::vector<std::optional<double>> excluded(entries_.size());
    for(const auto& op:opportunities) {
        if(best&&op.window.start_utc>=best->end_utc)break;
        if(excluded[op.index]==op.rise)continue;
        const auto& mode=catalog()[op.index];
        const auto& orbit=orbits_.at(mode.norad);
        bool rejected=false;
        if(paired) {
            if(mode.inverting)continue;
            auto pair=plan_ao7_mode_diversity(orbit,op,*predictions_.site,destination(),budget,
                earliest,words,matrix::satellite_quiet_slots,30.,repeats,&rejected);
            if(rejected){excluded[op.index]=op.rise;receiver_rejected=true;}
            if(!pair||!eligible(pair->mode_b.index))continue;
            if(!prediction_covers(op,pair->mode_a.start_utc,pair->mode_b.latest_end_utc)) {
                prediction_rejected=true;
                continue;
            }
            planned_correction=op.correction;
            best=std::move(pair->mode_a);
            second_mode_=std::move(pair->mode_b);
            break;
        }
        auto offer=plan_transfer(orbit,op,*predictions_.site,destination(),
                                 budget,earliest,words,matrix::satellite_quiet_slots,repeats,kind,&rejected);
        if(rejected){excluded[op.index]=op.rise;receiver_rejected=true;}
        if(!offer||(best&&offer->end_utc>=best->end_utc))continue;
        if(live&&!prediction_covers(op,offer->start_utc,offer->latest_end_utc)) {
            prediction_rejected=true;
            continue;
        }
        planned_correction=op.correction;
        best=std::move(offer);
    }
    if(!best) {
        if(prediction_rejected) {
            error("A pass fits, but its orbit or correction does not cover the full TX window. "
                  "Refresh satellite predictions and check the correction expiry before scheduling.");
            return false;
        }
        if(opportunities.empty()&&controlled&&in_band_targets&&!ci_v_dial_targets) {
            error("No enabled in-band Matrix relay has an IC-7100 CI-V-compatible dial. "
                  "Check converter LOs and Apply radio, or select Manual dials.");
            return false;
        }
        const auto selected=target!="auto"&&target!="ao7-pair"?scale_index():std::nullopt;
        if(opportunities.empty()&&target!="auto"&&target!="ao7-pair") {
            if(!selected) {
                error("No supported target. Enable a Matrix relay in Target / tracking.");
                return false;
            }
            if(!entries_[*selected].enabled) {
                error(std::string(catalog()[*selected].name)+" is disabled. Enable it or select another relay.");
                return false;
            }
        }
        if(!geo_only()&&reception_&&(receiver_rejected||(opportunities.empty()&&local_geometry_exists))) {
            const auto relay=selected?std::string(catalog()[*selected].name):"the enabled relays";
            error("No shared pass for "+relay+" covers the fixed broadcast at Other. "
                  "Check the RX center, radius and margin. Other can skip a pass but cannot move the broadcast.");
            return false;
        }
        // The deeper SO-131 calendar may not fit alongside the ordinary
        // Auto bank. Show an independently checked option without silently
        // reserving a waveform the remote receiver may not be searching.
        if(!paired&&budget.fill_pass&&!budget.minimum_word_seconds&&budget.gap_seconds!=0.) {
            auto coordinated=budget;
            coordinated.fill_pass=false;
            coordinated.minimum_word_seconds=so131_sensitive_floor;
            for(const auto& op:opportunities) {
                const auto& mode=catalog()[op.index];
                if(mode.norad!=101101||excluded[op.index]==op.rise)continue;
                bool rejected=false;
                const auto offer=plan_transfer(orbits_.at(mode.norad),op,*predictions_.site,destination(),
                    coordinated,earliest,words,matrix::satellite_quiet_slots,repeats,kind,&rejected);
                if(rejected)excluded[op.index]=op.rise;
                if(!offer||!offer->link.plan.profile.mfsk_sparse_utc||
                   (live&&!prediction_covers(op,offer->start_utc,offer->latest_end_utc)))continue;
                error("No Auto pass fits. SO-131 meets the reserve with Pass use set to 24 s at both stations. "
                      "Match this setting with the peer before scheduling.");
                return false;
            }
        }
        if(paired)error("No pass fits both AO-7 trains and quiet. Select A or B for a single mode.");
        else if(geo_only())error(opportunities.empty()?
            "No current GEO path. Check station and destination coverage above 5°.":
            "No GEO link fits now. Check the station, reference, offset and reserve.");
        else if(opportunities.empty()&&selected) {
            const auto& mode=catalog()[*selected];
            const double age=utc-orbits_.at(mode.norad).epoch_utc();
            if(age<0||age>7*day)
                error(std::string(mode.name)+" elements are "+(age<0?"from the future":"over seven days old")+
                      ". Refresh satellite predictions and verify the system clock.");
            else
                error(std::string(mode.name)+" has no local 5° pass in the seven-day forecast. "
                      "Check system UTC, station coordinates and current satellite predictions.");
        } else if(opportunities.empty()) {
            if(future_elements)
                error("Enabled in-band Matrix predictions include future element epochs. Verify system UTC and refresh satellite predictions.");
            else if(stale_elements)
                error("Enabled in-band Matrix predictions include elements over seven days old. Refresh satellite predictions and verify system UTC.");
            else if(in_band_targets)
                error("No enabled in-band Matrix relay has a local 5° pass in the seven-day forecast. Check system UTC, station coordinates and current satellite predictions.");
            else
                error("No enabled Matrix relay is in the selected frequency range. Enable a relay or change Bands.");
        } else if(reception_)error("No complete broadcast fits. Check margin, power and draft length.");
        else if(live)error("No live pass fits the forecast. Check enabled linear relays, radio bands, power, reserve and draft length.");
        else error("No continuous pass fits. Check draft length, relay schedule, offset and reserve.");
        return false;
    }
    transfer_=std::move(best);
    field(F::satellite_tx_plan).text=tx_banner(*predictions_.site,utc);
    for(const auto f:{F::satellite_trim_target,F::satellite_rx_trim,F::satellite_tx_trim})
        field(f).enabled=false;
    if(live) {
        const auto i=transfer_->index;
        live_context_=LiveTransferContext{*predictions_.site,planned_correction,
            predictions_.radius_miles,offset(i),rx_lo_,tx_lo_,orbits_.at(catalog()[i].norad),
            transfer_->latest_end_utc-transfer_->end_utc,live_choices(),destination()};
        live_context_->words=words;
        live_context_->repeats=repeats;
        live_context_->earliest=earliest;
        if(budget.automatic_power&&automatic_ptt()&&field(F::matrix_radio_mode).selected!="calibrated") {
            const auto& mode=catalog()[i];
            live_context_->uplink=matrix_uplink(orbits_.at(mode.norad),*predictions_.site,planned_correction,
                                                *transfer_,matrix_tx_trim_hz(mode,budget));
        }
        if(!channel_||!active_||utc>=transfer_->start_utc-30.)active_=i;
        last_map_=0;
    } else {
        // Reserve the virtual radio. No stale survey audio advances past DATA.
        restart_survey();wall_utc_=0;
    }
    notice_.clear();dirty_=true;
    return true;
}
bool SatellitePanel::live_transfer_valid(double utc,bool force_refresh,bool preparing) {
    const auto* t=live_transfer();
    if(!t||!live_context_||!predictions_.site||!std::isfinite(utc)||(!preparing&&utc<t->start_utc)||
       utc>t->start_utc+live_context_->launch_slack||utc>t->latest_end_utc)return false;
    if(!refresh_predictions(utc,force_refresh,false))return false;
    // Preparing hardware never moves the reserved RF interval earlier.
    const double launch_utc=std::max(utc,t->start_utc);
    const auto& context=*live_context_;
    const auto& site=*predictions_.site;
    if(site.latitude_deg!=context.site.latitude_deg||site.longitude_deg!=context.site.longitude_deg||
       site.altitude_m!=context.site.altitude_m||predictions_.radius_miles!=context.radius||
       rx_lo_!=context.rx_lo||tx_lo_!=context.tx_lo||live_choices()!=context.choices||
       t->index>=entries_.size()||!eligible(t->index)||active_!=t->index||offset(t->index)!=context.offset)
        return false;
    const auto& mode=catalog()[t->index];
    const auto& orbit=orbits_.at(mode.norad);
    if(orbit.gp()!=context.orbit.gp()||orbit.published()!=context.orbit.published()||
       (!orbit.published()&&!passive_.receive_orbit(mode.norad,t->latest_end_utc))||
       correction(mode.norad,launch_utc)!=context.correction||
       correction(mode.norad,t->latest_end_utc)!=context.correction)return false;
    const auto current_destination=destination();
    if(!same_coordinates(current_destination,context.destination)||
       current_destination.altitude_m!=context.destination.altitude_m)return false;
    if(avoid_fragile()&&fragile_overlap(t->index,context.offset+trims_.get(mode).tx_hz,orbits_,site,
            context.radius,launch_utc,t->latest_end_utc,context.correction,&adjustments(),
            matrix_courtesy_spectrum(mode,context.offset,settings(),t->link.plan.profile)))return false;
    return live_path_fits(orbit,*t,context.correction,site,context.destination,rx_miles(),settings(),launch_utc);
}
std::string SatellitePanel::tx_banner(Site station,double utc) const {
    if(!transfer_)return "No TX scheduled";
    auto text=satellite_tx_plan_text(*transfer_,station,utc);
    if(live_transfer()&&catalog()[transfer_->index].norad==27607&&automatic_ptt())
        text+=" · 74.4 Hz for 2 s → RX → 67 Hz DATA";
    if(second_mode_)text+=" · then B "+local_label(station,second_mode_->start_utc,false)+
        " for "+number(second_mode_->end_utc-second_mode_->start_utc,1)+" s";
    return text;
}
bool SatellitePanel::advance_ao7(double utc) {
    if(!second_mode_||!live_context_||!live_transfer()||!std::isfinite(utc)||
       utc<transfer_->start_utc||utc>=second_mode_->start_utc||live_context_->choices!=live_choices())return false;
    transfer_=std::exchange(second_mode_,std::nullopt);
    auto& context=*live_context_;
    const auto i=transfer_->index;
    context.offset=offset(i);
    context.uplink={};
    const auto budget=settings();
    if(budget.automatic_power&&automatic_ptt()&&field(F::matrix_radio_mode).selected!="calibrated")
        context.uplink=matrix_uplink(context.orbit,context.site,context.correction,*transfer_,
                                     matrix_tx_trim_hz(catalog()[i],budget));
    active_=i;
    last_map_=0;
    dirty_=true;
    notice_="AO-7 A playback complete · B armed · Cancel disarms";
    field(F::satellite_tx_plan).text=tx_banner(context.site,utc);
    return true;
}
void SatellitePanel::clear_reservation() {
    transfer_.reset();second_mode_.reset();live_context_.reset();
    field(F::satellite_tx_plan).text="No TX scheduled";
}
void SatellitePanel::finish_transfer(std::string message) {
    clear_reservation();active_.reset();wall_utc_=rate_start_=0;dirty_=true;
    for(const auto f:{F::satellite_trim_target,F::satellite_rx_trim,F::satellite_tx_trim})
        field(f).enabled=!geo_only()&&!transmitting_watts_&&
            (f!=F::satellite_tx_trim||!catalog()[trim_index_].receive_only());
    error(std::move(message));
}
void SatellitePanel::refresh_map(double utc) {
    forecast(utc);
    auto& list=field(F::satellite_list);list.records.clear();list.selected.clear();
    const auto budget=settings();
    // The footprint describes potential RF range at this altitude. The
    // one-word list quote, in contrast, must fit a real scheduled window.
    auto reference=budget;
    reference.fill_pass=false;
    reference.minimum_word_seconds=0.;
    const bool prefer_current=simulating_||geo_only();
    const auto [earliest,slack]=launch_timing(utc,!simulating_,budget.automatic_power,automatic_ptt(),prefer_current);
    auto append_mode=[&](std::size_t i) {
        auto& e=entries_[i];const auto& m=catalog()[i];
        if(e.observed>utc+1||utc-e.observed>day)e.evidence=0;
        ui::Record row;row.id=key(i);
        row.cells.push_back({e.evidence?"+":"X",7,0,18,33,18,
            e.evidence==2?Tone::positive:e.evidence==1?Tone::caution:Tone::alert,true});
        const std::string title=(i==active_?"> ":"")+std::string(m.name)+(e.enabled?"  ON":"  OFF");
        row.cells.push_back({title,30,0,129,20,13,e.enabled?Tone::normal:Tone::muted,true});
        std::string detail=e.evidence?e.source+" "+local_label(*predictions_.site,e.observed,false):"Unverified";
        const bool excluded=!m.matrix_receive_only()&&!satellite_in_bands(m,reference.bands);
        const bool unsupported=reference.automatic_power&&!satellite_dials(m,offset(i),reference).supported;
        const bool opt_in=!e.enabled&&(m.geostationary()||m.matrix_fm()||!direct_radio(m));
        if(!m.matrix_receive_only()&&e.position) {
            e.coverage_rad=map_range(m,e.position->altitude_km,reference,automatic_courtesy(),offset(i),e.enabled);
            const auto km=6371.*e.coverage_rad;
            const auto range=km>0?"R "+(km<1?std::string("<1"):number(km))+" km":
                opt_in?"Select for attended use":excluded?"Outside range":unsupported?"Needs converter":
                !satellite_channel_in_passband(m,offset(i),reference)?"Off band":
                m.norad==43700&&reference.qo100->reference==Qo100Reference::unverified?"Check reference":"No FSK fit";
            const bool model=km>0&&m.norad==43700&&field(F::satellite_qo_reference).selected=="model";
            detail=range+(model?" model · ":" · ")+detail;
        }
        row.cells.push_back({detail,223,0,-5,20,11});
        std::string line=predictions_.site?"Orbit unavailable":"Set station for High and 10b";
        if(e.position&&predictions_.site) {
            auto& f=forecasts_.at(m.norad);
            const auto high=next_excellent_pass(f.local,utc,excellent_);
            const std::string countdown=high?(high->continuous?"always":number(
                std::max(0.,high->peak_utc-utc)/3600.,2)+"h"):"none";
            const auto& orbit=orbits_.at(m.norad);
            const bool needs_ptt=!simulating_&&budget.automatic_power&&m.matrix_fm_audio()&&!automatic_ptt();
            const bool off=!e.enabled||excluded;
            std::string duration=off?"off":unsupported?"no IF":needs_ptt?"CI-V PTT":"no path";
            double when=utc;
            if(!m.geostationary())for(const auto& pass:f.local)if(pass.peak_utc>=utc&&!pass.continuous) {
                when=pass.peak_utc;break;
            }
            std::optional<double> excluded_rise;
            if(!m.matrix_receive_only()&&!off&&!unsupported&&!needs_ptt)for(const auto& [pass,rise]:f.offers) {
                if(excluded_rise==rise)continue;
                if(pass.end_utc<=earliest||(m.geostationary()&&pass.start_utc>utc))continue;
                when=m.geostationary()||pass.continuous?utc:std::max(utc,pass.peak_utc);
                // Forecast owns the station pair, elements and phase fit.
                // Two AO-7 modes share geometry but have different RF budgets.
                auto& row=f.rows[{i,pass.start_utc}];
                const auto time_bin=earliest<pass.start_utc?0.:std::floor(earliest/10.);
                const double setup=!simulating_&&budget.automatic_power&&automatic_ptt()&&m.norad==27607?
                    std::max(slack,so50_launch_slack_seconds):slack;
                const Forecast::Row::Key inputs{time_bin,offset(i),setup,predictions_.radius_miles,
                    budget.watts,budget.gain_db,budget.margin_db,budget.noise,budget.automatic_power,
                    budget.scenario,budget.relay_model,budget.qo100,budget.bands,budget.peer_gain_db,
                    budget.trims.get(m),budget.shared_cn0_db_hz,budget.indoor_loss_db,budget.auto_scale,
                    budget.courtesy,budget.automatic_courtesy,budget.avoid_fragile,
                    budget.gap_seconds,budget.minimum_word_seconds,budget.fill_pass,
                    budget.automatic_tx_antenna,budget.automatic_rx_antenna};
                if(row.duration.empty()||inputs!=row.key) {
                    const SatelliteOpportunity op{i,pass,offset(i),correction(m.norad,pass.peak_utc),
                                                  predictions_.radius_miles,(automatic_courtesy()||avoid_fragile())?&orbits_:nullptr,&adjustments(),
                                                  setup,prefer_current,rx_miles(),m.geostationary()||reception_.has_value()};
                    const auto result=assess_transfer(orbit,op,*predictions_.site,destination(),budget,earliest,
                                                      1,matrix::satellite_quiet_slots,{},simulating_?SatelliteSchedule::simulated:SatelliteSchedule::conditional);
                    const bool rejected=result.failure==SatellitePassAssessment::receiver_unreachable;
                    if(rejected)duration="no path";
                    else if(result.transfer&&!simulating_&&!prediction_covers(op,result.transfer->start_utc,
                                                                        result.transfer->latest_end_utc))
                        duration="check orbit";
                    else if(result.transfer) {
                        const double t=result.transfer->end_utc-result.transfer->start_utc;
                        duration=t>=60?number(t/60,1)+"min":number(t,1)+"s";
                    } else if(result.sensitivity_deficit_db)
                        duration="-"+compact(*result.sensitivity_deficit_db)+" dB";
                    else if(result.failure==SatellitePassAssessment::off_band)duration="off band";
                    else if(result.failure!=SatellitePassAssessment::no_path)duration="no fit";
                    row={inputs,duration,rejected};
                } else duration=row.duration;
                if(row.receiver_rejected){excluded_rise=rise;continue;}
                break;
            }
            const auto error=orbit_error(orbit,*predictions_.site,when,m.downlink_hz,correction(m.norad,when));
            std::string orbit_text="Orb n/a";
            if(error)orbit_text=std::string(error->from_fit?"Fit ":"Orb ")+
                (error->hz<1?"<1":(error->from_fit?"":"~")+number(error->hz))+"Hz";
            const std::string visibility=m.geostationary()?
                (e.position->elevation_deg>=5.?"In view":"Below 5°"):"High "+countdown;
            line="El "+number(e.position->elevation_deg)+"°   "+visibility+"   "+orbit_text+
                (m.matrix_receive_only()?"   RX only":m.matrix_fm()?"   FM · 10b "+duration:"   10b "+duration);
        }
        const double age=(utc-orbits_.at(m.norad).epoch_utc())/day;
        row.cells.push_back({line,30,16,-6,17,12,age<0||age>7?Tone::caution:Tone::muted});
        row.cells.push_back({std::string(public_ft_activity(m.norad).rating),161,0,60,20,11,Tone::data,true});
        list.records.push_back(std::move(row));
    };
    for(std::size_t i=0;i<entries_.size();++i)
        if(catalog()[i].geostationary()==geo_only()&&!catalog()[i].receive_only())append_mode(i);
    bool first_fm=true;
    for(std::size_t i=0;i<entries_.size();++i)if(catalog()[i].geostationary()==geo_only()&&catalog()[i].matrix_fm()) {
        if(first_fm) {
            list.records.push_back({"fm-repeaters",{{"FM repeaters · single shared channel · individual opt-in",7,4,-5,26,13,Tone::caution,true}},false});
            first_fm=false;
        }
        append_mode(i);
    }
    bool first=true;
    for(std::size_t i=0;i<entries_.size();++i)
        if(catalog()[i].geostationary()==geo_only()&&catalog()[i].receive_only()&&!catalog()[i].matrix_fm()) {
        if(first) {
            list.records.push_back({"receive-only",{{"Receive only",7,4,-5,26,13,Tone::muted,true}},false});
            first=false;
        }
        append_mode(i);
    }
    update_history(utc);
}
bool SatellitePanel::MapState::same_as(const MapState& b) const {
    const auto inputs=[](const MapState& s) {
        const auto& x=s.budget;
        return std::tie(s.radius,s.auto_courtesy,
                        x.watts,x.auto_scale,x.avoid_fragile,x.gain_db,x.margin_db,x.noise,x.automatic_power,x.scenario,x.courtesy,x.relay_model,x.qo100,x.bands,
                        x.peer_gain_db,x.trims,x.shared_cn0_db_hz,x.indoor_loss_db,x.gap_seconds,
                        x.automatic_tx_antenna,x.automatic_rx_antenna);
    };
    return inputs(*this)==inputs(b)&&modes==b.modes&&adjustments==b.adjustments;
}
void SatellitePanel::reset_history() {
    history_.clear();timeline_={};
    auto& control=field(F::satellite_history);
    control.enabled=true;control.scroll=timeline_.scroll();
}
std::optional<Position> SatellitePanel::TrackSource::at(double when) const {
    return adjusted_position(orbit,when,site,fit.current(when)?fit:Adjustment{});
}
std::vector<Site> SatellitePanel::TrackSource::sample(MapView view) const {
    return future_track(utc,orbit.period_seconds(),[this](double when){return at(when);},view);
}
void SatellitePanel::render_map(double utc,const MapState& state) {
    const bool expired=simulating_&&utc<state.utc;
    if(expired)map_grids_.clear();
    else if(simulating_)map_grids_=grid_history_.at(utc);
    else {
        map_grids_.clear();
        for(const auto& fix:fixes_)if(fix.utc<=utc&&utc-fix.utc<=day)map_grids_.push_back(*fix.qth);
    }
    map_radius_=expired?0:state.radius;
    view_.observer=predictions_.site.value_or(MapView{}.observer);
    pins_.clear();track_sources_.clear();
    for(std::size_t i=0;i<state.modes.size();++i) {
        const auto& m=catalog()[i];
        if(m.geostationary()!=geo_only())continue;
        if(m.matrix_receive_only()&&field(F::satellite_map_filter).selected!="all")continue;
        const auto a=state.adjustments.find(m.norad);
        const auto& orbit=orbits_.at(m.norad);
        TrackSource source{i,utc,orbit,predictions_.site.value_or(Site{}),
                           !expired&&a!=state.adjustments.end()?a->second:Adjustment{}};
        if(!simulating_&&!transfer_&&!geo_only()&&field(F::satellite_rig).selected=="auto"&&
           (field(F::satellite_operation).selected=="track"||field(F::satellite_operation).selected=="maintain"))
            std::tie(source.orbit,source.fit)=passive_.reception(predictions_,orbit,utc);
        const auto p=timeline_.selection()?source.at(utc):entries_[i].position;
        if(!p)continue;
        const auto& marker=state.modes[i];
        const bool recent=marker.observed<=utc&&utc-marker.observed<=day;
        MapSatellite pin{std::string(m.name),p->latitude_deg,p->longitude_deg,p->altitude_km,
                         expired||marker.enabled,!expired&&marker.active,expired?-1:recent?marker.evidence:0,{}};
        if(!expired&&!m.matrix_receive_only()) {
            // Show the geographic service area even with no usable converter
            // or station. Keep the list's RF estimate and TX checks separate.
            pin.coverage_rad=m.geostationary()?visibility_radius(p->altitude_km,5.):
                timeline_.selection()?map_range(m,p->altitude_km,state.budget,state.auto_courtesy,
                                                marker.offset,marker.enabled):entries_[i].coverage_rad;
            if(simulating_)
                pin.relay_off=!matrix_spacecraft_state(orbit,m,utc,state.budget.scenario).relay;
        }
        pin.track=source.sample(view_);
        pins_.push_back(std::move(pin));track_sources_.push_back(std::move(source));
    }
    ++revision_;
}
void SatellitePanel::render_cursor() {
    field(F::satellite_history).scroll=timeline_.scroll();
    const double utc=timeline_.utc();
    // Only settings and actual observations are historical. The orbit, link
    // footprint and sunlight are computed at the cursor, even beyond the DSP.
    const auto next=std::ranges::upper_bound(history_,utc,{},&MapState::utc);
    render_map(utc,next==history_.begin()?history_.front():*std::prev(next));
}
void SatellitePanel::update_history(double utc) {
    MapState state{utc,predictions_.radius_miles,{},adjustments(),settings(),automatic_courtesy()};
    state.budget.fill_pass=false;
    state.budget.minimum_word_seconds=0.;
    for(std::size_t i=0;i<entries_.size();++i) {
        const auto& e=entries_[i];
        state.modes.push_back({e.enabled,i==active_,e.evidence,e.observed,offset(i)});
    }
    const double previous=last_map_;
    const auto held=timeline_.selection();
    const bool was_retained=held&&!history_.empty()&&*held>=history_.front().utc;
    last_map_=utc;
    // Live preview needs only the latest settings. In simulation timestamp
    // each change at the completed step, never before the decoder result.
    if(!simulating_)history_.clear();
    while(!history_.empty()&&history_.back().utc>=utc)history_.pop_back();
    const bool changed=history_.empty()||!history_.back().same_as(state);
    if(changed)history_.push_back(std::move(state));
    const double cutoff=utc-7*day;
    while(history_.size()>32768||(history_.size()>1&&history_[1].utc<=cutoff))history_.pop_front();
    history_.front().utc=std::max(cutoff,history_.front().utc);
    grid_history_.discard_before(history_.front().utc);
    const bool just_expired=simulating_&&was_retained&&*held<history_.front().utc;
    timeline_.update(utc,history_.front().utc,std::chrono::steady_clock::now(),virtual_radio::active()&&!simulating_);
    // Late decodes can add a dot to a preview at the time of
    // the burst. Later bursts must never change an earlier map.
    if(!held||grids_changed_||held!=timeline_.selection()||just_expired||
       (*held>=previous&&(*held<utc||changed)))
        render_cursor();
    else field(F::satellite_history).scroll=timeline_.scroll();
    grids_changed_=false;
}
bool SatellitePanel::seek(int position,bool dragging) {
    if(history_.empty())return false;
    timeline_.seek(position,dragging);
    render_cursor();
    return true;
}
std::string SatellitePanel::map_caption() const {
    if(const auto utc=timeline_.selection()) {
        const auto label=*utc>last_map_?"Preview · ":"Map history · ";
        const std::string title=std::string(label)+(timeline_.playing()?
            virtual_radio::active()&&!simulating_?"station time · ":"1× · ":"")+
            local_label(*predictions_.site,*utc,true);
        if(simulating_&&!history_.empty()&&*utc<history_.front().utc)return title+" · Geometry only";
        return title+" · "+std::to_string(map_grids_.size())+
            (map_grids_.size()==1?" grid":" grids");
    }
    if(simulating_)return "Following latest · nominal FSK range · dashed = relay off · dots = grids";
    return "Rings = predicted FSK range · X none · + power / FT · dots = grids (24 h)";
}
void SatellitePanel::advance_simulation(double wall) {
    // Map playback is free-running. When receiving, the DSP worker owns
    // elapsed simulated time and cannot be outrun by display refreshes.
    if(!simulated_utc_)simulated_utc_=wall;
    const double elapsed=wall_utc_?std::clamp(wall-wall_utc_,0.,1.):0.;
    wall_utc_=wall;
    const auto& operation=field(F::satellite_operation).selected;
    const bool survey=operation=="listen"||operation=="scan"||operation=="beacon";
    if(transfer_) {
        simulated_utc_=std::min(transfer_->end_utc,simulated_utc_+elapsed*speed_);
        active_=transfer_->index;
    } else if(survey&&predictions_.site) {
        if(!simulation_) {
            SurveySetup setup;
            setup.site=*predictions_.site;
            setup.trims=trims_;
            setup.ft_intensive=field(F::satellite_ft_intensive).checked;
            needs_converter_=false;
            const bool automatic=field(F::satellite_rig).selected=="auto";
            setup.gain_db=settings().gain_db;
            setup.qo100_rx_gain_db=settings().qo100->rx_gain_db;
            setup.noise=settings().noise;
            setup.scenario=settings().scenario;
            setup.relay_model=settings().relay_model;
            setup.orbit_scenario=settings().orbit_scenario;
            const auto& tuning=field(F::satellite_ft_uplink).selected;
            setup.ft_uplink=tuning=="compensated"?FtUplink::compensated:tuning=="fixed"?
                FtUplink::fixed:tuning=="stepped"?FtUplink::stepped:FtUplink::mixed;
            const auto& callers=field(F::satellite_ft4_callers).selected;
            setup.ft4_callers=callers=="four_watts"?Ft4Callers::four_watts:
                              callers=="strong"?Ft4Callers::strong:
                              callers=="field"?Ft4Callers::field:
                              callers=="reference"?Ft4Callers::reference:Ft4Callers::mixed;
            setup.radius_miles=predictions_.radius_miles;
            setup.operation=operation;
            setup.monitor_hz=survey_hz_;
            setup.monitor_ft=survey_ft_;
            setup.orbits=orbits_;
            setup.adjustments=adjustments();
            setup.references=simulated_.references;
            setup.relay_tracks=simulated_.relay_tracks;
            for(std::size_t i=0;i<entries_.size();++i) {
                const bool pinned=field(F::satellite_target).selected==key(i);
                const bool usable=!automatic||survey_radio(catalog()[i],operation,rx_lo_);
                const bool selected=eligible(i);
                if(!usable&&selected)needs_converter_=true;
                setup.enabled.push_back(selected&&usable);
                if(pinned)setup.target=i;
            }
            simulation_=std::make_unique<SurveySimulation>(std::move(setup),simulated_utc_);
            rate_start_=0;
        }
        const auto decoded=simulated_.ft4+simulated_.ft8;
        simulated_=simulation_->advance(elapsed,speed_);
        if(simulated_.ft4+simulated_.ft8!=decoded)grids_changed_|=grid_history_.merge(simulated_.grids);
        if(simulated_.utc>0)simulated_utc_=simulated_.utc;
        for(const auto& fix:simulated_.locations)remember(fix);
        active_=simulated_.selection.index;
        scan_time_=simulated_.selection.tile_time;
        beacon_tile_=simulated_.selection.beacon_tile;
        for(std::size_t i=0;i<simulated_.evidence.size();++i) {
            const auto& d=simulated_.evidence[i];
            auto& e=entries_[i];
            if(!d)continue;
            // A decode arrives after its burst midpoint. A newer power hit
            // from the same burst must not mask that stronger evidence.
            const bool cw=d->kind==Detection::cw;
            const bool id=identified_cw(catalog()[i],*d);
            const int level=d->kind==Detection::power||(cw&&!id)?1:2;
            if(level<=e.evidence&&d->utc<=e.observed)continue;
            if(level<e.evidence&&d->utc-e.observed<=day)continue;
            e.evidence=level;e.observed=d->utc;
            e.source=d->kind==Detection::ft4?"Sim FT4":d->kind==Detection::ft8?"Sim FT8":
                cw?(id?"Sim CW ID":"Sim CW ?"):"Sim "+number(d->snr_db)+" dB";
            if(d->ft_intensive)e.source+=" deep";
            if(!d->text.empty()&&d->utc>=e.decoded_utc) {e.decoded=decoded_text(e.source,*d);e.decoded_utc=d->utc;}
        }
    } else simulated_utc_+=elapsed*speed_;
    if(!rate_start_||wall<rate_start_) {
        rate_start_=wall;rate_origin_=simulated_utc_;achieved_=0;
    } else if(wall-rate_start_>=1.) {
        achieved_=(simulated_utc_-rate_origin_)/(wall-rate_start_);
        rate_start_=wall;rate_origin_=simulated_utc_;
    }
}
std::string SatellitePanel::channel_summary(SatellitePlacement placement) {
    // Show the reserved or pinned Matrix pair even outside a pass. A survey
    // may be listening elsewhere and uses its own dial in the radio report.
    const auto selected=scale_index();
    auto& banner=field(F::satellite_tx_plan).text;
    if(!selected) {
        banner+=" · Select a linear target to preview its Matrix channel";
        return {};
    }
    const auto& m=catalog()[*selected];
    if(m.matrix_receive_only()) {
        banner+=" · "+std::string(m.name)+" · receive only";
        return {};
    }
    const auto x=offset(*selected);
    const auto pair=channel_pair(m,x,scale_rx_hz_.value_or(m.downlink_hz+(m.inverting?-x:x)));
    const bool manual=!m.matrix_fm()&&(custom_offset_||scale_offset_||scale_rx_hz_);
    const auto label=std::string(m.name)+(manual?" · Matrix manual":" · Matrix Auto");
    std::ostringstream info;
    const auto& op=field(F::satellite_operation).selected;
    if(op=="track"&&!simulating_&&native_mixer_&&monitoring_&&monitor_&&usb_&&*usb_&&
       usb_->port!=virtual_ic7100_port&&active_==selected&&field(F::satellite_rig).selected=="auto"&&
       settings().watts==0.&&!drive_) {
        const auto& volume=field(F::matrix_volume).selected;
        const bool calibrated=field(F::matrix_radio_mode).selected=="calibrated"&&!m.matrix_fm_audio();
        const auto mod=monitor_->usb_mod_level();
        const auto target=ic7100_drive_target(usb_mixer_,mod,true,!m.matrix_fm_audio());
        info<<"Auto drive · TX Volume "<<volume<<"% · ";
        if(usb_mixer_.muted||mod==0)info<<"muted";
        else if(calibrated)info<<"calibrated playback";
        else if(volume.empty()||!ic7100_satellite_drive_allowed(true,audio_controls::volume_gain(volume)))
            info<<"manual volume · mixer unchanged";
        else if(target!=Ic7100DriveTarget::none)
            info<<ic7100_drive_target_db(target)<<" dB paired PCM reference";
        else info<<"mixer unchanged · verify drive";
        if(!calibrated&&mod!=44)info<<" · check USB MOD (reference 44/255)";
        if(!calibrated&&volume!="100")info<<" · reference volume 100%";
        info<<'\n';
    }
    const bool preview=!transfer_&&(op!="track"||maintaining_);
    if(!transfer_) {
        // Keep the survey needle distinct from the prospective Matrix pair,
        // including a pinned target waiting for the next pass.
        if(op=="listen") {
            const bool beacon=selected==active_&&beacon_tile_;
            const auto survey=beacon?"Beacon survey":survey_hz_&&!survey_ft_?"Manual RX":"FT4/FT8 survey";
            banner+=" · "+std::string(survey)+" · Matrix preview";
            info<<"Listen only · "<<survey;
            if(selected==active_&&needle_hz_>0)info<<" · "<<number(needle_hz_/1e6,6)<<" MHz nominal";
            info<<"\nChoose Track Matrix for FSK.\n";
        } else if(preview)banner+=" · Matrix preview";
        banner+=" · "+label+" · nominal "+pair;
    }
    info<<label<<" · Δ "<<(x>0?"+":"")<<compact(x)<<" Hz\n"<<"Nominal "<<pair<<"\n"
        <<"Channel "<<matrix::SatelliteChannel::scheduled(m.norad).text()
        <<" · FEC "<<field(F::matrix_fec_channel).text<<"\n";
    if(m.matrix_fm()) {
        info<<"Single user · verify current mode, permission and clear channel before TX.\n";
        if(m.matrix_fm_audio()) {
            info<<"FM-D + 67.0 Hz CTCSS up · upper sideband down.\n"
                <<matrix::fm::sideband_center_hz<<" Hz reference · manual USB dial "<<-matrix::fm::translation_hz
                <<" Hz below carrier · "<<matrix::fm::audio_center_hz<<" Hz audio · 2.2 kHz SSB.\n";
            if(m.norad==27607)
                info<<"SO-50 timer · scheduled Auto/CI-V sends 74.4 Hz for 2 s, then 67 Hz DATA.\n"
                    <<"Auto · match Pass use, Shared C/N₀ and Relay gaps at both stations.\n"
                    <<"Public Auto · at least "<<so50_auto_minimum_seconds<<" s of DATA per message.\n"
                    <<"Check DATA duration · a weak path can take 147.456 s per word.\n"
                    <<"Manual station · activate its ten-minute timer before DATA.\n"
                    <<"250 mW nominal TX · attitude fades and vertical antenna nulls can interrupt a pass.\n";
        } else info<<"Experimental USB-D TX · transparent Mode 1 only, no regeneration.\n";
        if(placement.kind!=SatellitePlacementKind::invalid)
            info<<"RX tone span estimate "<<number(std::ceil(placement.high_hz-placement.low_hz))<<" Hz\n";
        return info.str();
    }
    if(!manual||m.norad==24278)info<<matrix_channel(m).reason<<'\n';
    else info<<"Offset from uplink center. Keep the signal inside the receiver search.\n";
    if(!transfer_&&m.norad==24278)banner+=" · SSB/CW only";
    if(selected!=active_)placement={};
    const double trim=trims_.get(m).tx_hz;
    if(placement.kind!=SatellitePlacementKind::invalid) {
        info<<"Est. DATA width "<<number(std::ceil(placement.high_hz-placement.low_hz))<<" Hz\n";
    } else {
        // Without a fitted profile, preview the same conservative guard as
        // the passband-edge advisory. Do not claim a measured bandwidth.
        const auto center=m.uplink_hz+x+trim;
        placement={SatellitePlacementKind::inside,center-1200,center+1200};
    }
    if(overlaps_ft_window(m,placement,trim))info<<"Check channel · possible FT4/FT8 overlap.\n";
    if(!m.geostationary())info<<"Shared band · listen for weak traffic.\n";
    if(preview&&op!="listen")info<<"Matrix preview only.\n";
    return info.str();
}
bool SatellitePanel::poll(double utc,bool visible,bool live,bool transmitting,
                          std::optional<double> matrix_radius_hz,double receiving_word_seconds,
                          const matrix::Profile* applied_profile,bool completing_rx) {
    const bool virtual_source=virtual_radio::active();
    if(virtual_source_!=virtual_source)source_changed();
    collect_fit();
    const auto& operation=field(F::satellite_operation).selected;
    const bool preview=operation=="preview";
    const bool simulate=field(F::matrix_source).selected=="simulation";
    if(simulate)live=false;
    field(F::satellite_speed).enabled=simulate;
    field(F::satellite_health).enabled=simulate&&!transfer_;
    field(F::satellite_ft4_callers).enabled=simulate&&!transfer_;
    for(auto f:relay_controls)field(f).enabled=simulate&&!transfer_;
    for(auto f:qo_controls)field(f).enabled=!transfer_&&!transmitting;
    field(F::satellite_bands).enabled=!transfer_&&!transmitting;
    field(F::satellite_orbit).enabled=!transfer_&&!transmitting;
    for(auto f:{F::satellite_rx_trim,F::satellite_trim_target,F::satellite_peer_gain})
        field(f).enabled=!transfer_&&!transmitting&&!geo_only();
    field(F::satellite_tx_trim).enabled=field(F::satellite_rx_trim).enabled&&!catalog()[trim_index_].receive_only();
    for(auto f:{F::satellite_shared_cn0,F::satellite_indoor_loss,F::satellite_relay_gaps,F::satellite_pass_use})
        field(f).enabled=!geo_only()&&!transfer_&&!transmitting;
    field(F::satellite_courtesy).enabled=!transmitting&&!transfer_;
    auto& ptt=field(F::satellite_ptt);
    const bool controlled_track=live&&visible&&operation=="track"&&field(F::satellite_rig).selected=="auto";
    ptt.enabled=controlled_track&&!transmitting;
    if(!controlled_track&&!transmitting&&ptt.selected=="civ")ptt.selected="auto";
    for(auto f:{F::satellite_peer,F::satellite_rx_latitude,F::satellite_rx_longitude})
        field(f).enabled=!transmitting&&!transfer_;
    field(F::satellite_rx_radius).enabled=reception_&&!transmitting&&!transfer_;
    if(!visible&&preview&&!monitoring_&&!channel_) {wall_utc_=rate_start_=0;return false;}
    // Repeatedly waiting a full second from the previous poll accumulates
    // the UI's scheduling jitter and eventually skips a displayed second.
    if(!dirty_&&simulate==simulating_&&utc>=last_tick_&&
       (preview&&!simulate?std::floor(utc)==std::floor(last_tick_):
        utc-last_tick_<(simulate?.08:satellite_tracking_seconds)))return false;
    last_tick_=utc;
    try {
        initialize();
        if(simulating_!=simulate) {
            forecasts_.clear();
            if(simulate)orbits_=parents_;
        }
        simulating_=simulate;
        if(simulate) {
            release();
            advance_simulation(utc);
            utc=simulated_utc_;
        } else {
            if(!transmitting) {
                const double measured=clock_evidence_?clock_evidence_->observation_utc(utc):utc;
                capture_correction_->store(int(std::lround((measured-utc)*1000)),std::memory_order_relaxed);
                if(last_live_utc_>utc+2.&&last_observed_utc_>measured+2.) {
                    live_spots_cleared_utc_.reset();
                    restore_history(utc);
                    error("UTC moved backward · listening history rechecked. Verify clock and tuning.");
                }
                last_live_utc_=utc;last_observed_utc_=measured;
                refresh_predictions(utc,false,true);
            }
            observe(utc);
        }
        const auto station=predictions_.site.value();
        const auto clock_text=[&](double t){return local_label(station,t,false);};
        const auto timestamp=[&](double t){return local_label(station,t,true);};
        auto& clocks=field(F::satellite_utc).text;
        clocks="Now "+timestamp(last_tick_);
        if(simulate)clocks+="  ·  Sim "+timestamp(utc);
        bool stale=false,future_elements=false;
        const bool spare=!transfer_||(live_transfer()&&utc<transfer_->start_utc-30.);
        const bool local_rx=live&&visible&&spare&&!transmitting&&!geo_only()&&
            (controlled_track||operation=="maintain")&&field(F::satellite_rig).selected=="auto";
        const double rx_utc=local_rx?last_observed_utc_:utc;
        for(std::size_t i=0;i<entries_.size();++i) {
            entries_[i].position=position(i,utc);
            if(local_rx) {
                const auto& parent=orbits_.at(catalog()[i].norad);
                const auto [orbit,fit]=passive_.reception(predictions_,parent,rx_utc);
                if(rx_utc!=utc||!parent.same_propagator(orbit)||fit!=correction(parent.norad(),utc))
                    entries_[i].position=adjusted_position(orbit,rx_utc,station,fit);
            }
            const auto& mode=catalog()[i];
            const double age=utc-orbits_.at(mode.norad).epoch_utc();
            if(eligible(i)&&!mode.matrix_receive_only()&&satellite_in_bands(mode,bands())) {
                if(age<0)future_elements=true;
                else if(age>7*day)stale=true;
            }
        }
        const bool hold_rx=completing_rx&&live&&visible&&!transmitting&&spare&&operation=="track"&&
            active_&&eligible(*active_)&&entries_[*active_].position&&channel_&&accepted_channel_==channel_;
        const bool dedicated=operation=="maintain"&&!transfer_;
        const bool controls=live&&visible&&!transmitting&&!geo_only()&&
            field(F::satellite_rig).selected=="auto"&&usb_&&*usb_&&!device_.empty()&&
            beacon_receiver_tag(receiver_serial_)!=0;
        std::optional<PassiveWindow> watch;
        std::optional<std::size_t> priority;
        // The scheduled relay owns every launch check. Before preflight,
        // the receiver may survey other enabled spacecraft without moving
        // that reservation or changing its validated geometry.
        const bool free=controls&&!hold_rx&&spare;
        if(free&&controlled_track) {
            for(std::size_t i=0;i<entries_.size();++i) {
                if(!eligible(i)||!protect_matrix(i,rx_utc))continue;
                if(!priority||entries_[i].position->elevation_deg>entries_[*priority].position->elevation_deg)
                    priority=i;
                if(active_==i&&!maintaining_) {priority=i;break;}
            }
        }
        // A pinned receive-only reference has no DATA window. Honor its
        // own dial rather than handing every second to unrelated surveys.
        if(!virtual_radio::active()&&free&&(dedicated||(controlled_track&&!priority&&!tracking_reference()))) {
            std::vector<std::size_t> allowed;
            for(std::size_t i=0;i<entries_.size();++i) {
                const auto& mode=catalog()[i];
                if((dedicated?eligible(i):entries_[i].enabled)&&!mode.geostationary()&&
                   survey_radio(mode,"listen",rx_lo_))allowed.push_back(i);
            }
            watch=passive_.step(predictions_,parents_,station,allowed,utc,0.,
                beacon_receiver_tag(receiver_serial_),rx_utc-utc);
            if(passive_.take_receive_change()) {
                protected_passes_.clear();forecasts_.clear();last_map_=0;
            }
            if(passive_.take_changed()) {
                forecasts_.clear();
                if(automatic_file_saving_&&baseline_valid_&&!simulation_)try {
                    save_validated_prediction_learning(prediction_directory(),predictions_,prediction_baseline_,now());
                    passive_.persisted_phases(prediction_baseline_);
                } catch(const std::exception& e) {
                    error(std::string("Automatic prediction save failed · ")+e.what());
                }
            }
        }
        // While the launch is still distant a central window (including
        // another relay's) uses the public RX hypotheses, not the TX plan.
        interim_rx_=live_transfer()&&(hold_rx||priority.has_value());
        if(maintaining_&&!watch) {
            const auto tag=beacon_receiver_tag(receiver_serial_);
            for(std::size_t j=0;j<entries_.size();++j) {
                const auto& mode=catalog()[j];
                auto& entry=entries_[j];
                if(direct_carrier(mode)&&synchronize_beacon_history(entry.recovery,predictions_,
                    parents_.at(mode.norad),station,mode,utc,tag))entry.assessed_fit={};
            }
            restore_centers(utc);
        }
        maintaining_=watch.has_value();
        if(watch) {
            if(!transfer_)active_=watch->index;
            entries_[watch->index].position=watch->position;
            acquisition_.reset();
        } else if(dedicated)active_.reset();
        else if(live_transfer()&&!interim_rx_) {
            if(active_!=transfer_->index){active_=transfer_->index;last_map_=0;acquisition_.reset();}
        } else if(!simulation_&&!hold_rx) {
            if(priority) {
                if(active_!=priority){active_=priority;since_=utc;last_map_=0;acquisition_.reset();}
                entries_[*active_].last_use=utc;
            } else choose(utc,transmitting,field(F::satellite_rig).selected=="auto");
        }
        channel_.reset();path_loss_.reset();cn0_.reset();link_margin_.reset();watts_.reset();
        matrix_search_.reset();
        needle_hz_=rx_dial_=0;
        link_summary_=predictions_.site?"No shared path now · awaiting a satellite":"Set a station on the map to plan a link";
        std::ostringstream s;s.imbue(std::locale::classic());
        field(F::satellite_tx_plan).text=tx_banner(station,utc);
        SatellitePlacement placement;
        if(simulate) {
            s<<"Simulation · target "<<speed_<<"×";
            if(achieved_>0)s<<" · actual "<<number(achieved_,1)<<"×";
            s<<'\n';
            s<<station_time(station,utc)<<'\n';
            if(transfer_) {
                const auto& t=*transfer_;
                const bool waiting=utc<t.start_utc;
                s<<(waiting?(geo_only()?"Aligning GEO transmission":"Waiting for broadcast pass"):
                   utc<t.end_utc?"Simulating on air":"Simulated train elapsed")<<" · "<<catalog()[t.index].name
                 <<" → "<<reception_label()<<" · "<<number((waiting?t.start_utc:t.end_utc)-utc,1)
                 <<" s remaining\n"<<timestamp(t.start_utc)<<" · "<<number(t.end_utc-t.start_utc,1)<<" s train\n"
                 <<"Est. end "<<timestamp(t.end_utc)<<'\n';
            }
            if(simulation_) {
                s<<"Run · decoded FT4 "<<simulated_.ft4<<" · FT8 "<<simulated_.ft8<<" · power hits "<<simulated_.power<<'\n'
                 <<"Sim FT in band "<<simulated_.complete_in_band<<" / "<<simulated_.complete_visible<<" on path\n";
                if(simulated_.complete_in_band||simulated_.ft4||simulated_.ft8) {
                    std::uint64_t weak=0;
                    s<<"By relay · decoded / in band\n";
                    for(std::size_t i=0;i<simulated_.activity.size();++i) {
                        const auto& r=simulated_.activity[i];
                        if(!r.in_band_ft4&&!r.in_band_ft8&&!r.decoded_ft4&&!r.decoded_ft8)continue;
                        weak+=r.below_minus20_db;
                        s<<catalog()[i].name<<" · FT4 "<<r.decoded_ft4<<"/"<<r.in_band_ft4
                         <<" · FT8 "<<r.decoded_ft8<<"/"<<r.in_band_ft8<<'\n';
                        if(r.peak_ft4_db)s<<"  Modeled max FT4 · "<<number(*r.peak_ft4_db,1)<<" dB / 2500 Hz\n";
                    }
                    s<<"In band below −20 dB (2500 Hz) · "<<weak<<'\n';
                }
                if(active_&&!simulated_.receiver_visible)s<<"Sim receiver below horizon · relay unavailable\n";
            }
            if(simulation_&&active_)s<<"Sim downlink drift after tuning "<<number(simulated_.residual_hz_s,2)<<" Hz/s\n";
            if(!simulated_.error.empty())s<<simulated_.error<<'\n';
        }
        if(field(F::satellite_ft_intensive).checked&&(simulation_||monitoring_))
            s<<"FT4/FT8 Intensive · CPU\n";
        if(transfer_&&!geo_only()) {
            const auto& t=*transfer_;
            const auto floor=t.link.inputs.interruption.minimum_word_seconds;
            if(t.pass_target_seconds>0||floor>0) {
                s<<"Pass use · ";
                if(t.pass_target_seconds>0)s<<"target "<<number(t.pass_target_seconds,1)<<" s · ";
                s<<number(t.payload_words*t.link.plan.word_seconds,1)<<" s planned DATA\n";
                if(floor>0) {
                    s<<"Peer RX · ";
                    if(t.link.plan.profile.mfsk_sparse_utc&&t.link.plan.profile.so131_narrow)
                        s<<(t.pass_target_seconds>0?"Auto or ":"")<<compact(floor)
                         <<" s/word at both stations · "<<compact(t.grid_seconds())<<" s UTC grid · ";
                    else if(t.link.plan.profile.mfsk_sparse_utc)
                        s<<"Auto · "<<compact(t.grid_seconds())<<" s UTC grid · ";
                    else s<<(t.pass_target_seconds>0?"Auto or ":"")<<compact(floor)<<" s/word · ";
                    s<<(t.link.shared_cn0_db_hz?compact(*t.link.shared_cn0_db_hz)+" dB-Hz":"Auto")
                     <<" C/N₀ · "<<compact(t.link.inputs.reserve_db)<<" dB reserve\n";
                    const auto& gaps=field(F::satellite_relay_gaps).selected;
                    s<<"Match relay gaps · "<<(gaps=="auto"?"Auto":gaps=="off"?"Off":gaps+" s")<<'\n';
                } else s<<"Shortest waveform · no extra word duration\n";
            }
            if(t.broadcast) {
                if(t.coverage_fraction>0.) {
                    s<<"Broadcast · "<<compact(100*t.coverage_fraction)<<"% area reference";
                    if(t.coverage_fraction<.5)s<<" · reduced coverage";
                    s<<"\nBased on each predicted 5° footprint\n";
                } else s<<"Broadcast · Self return fallback · no area estimate\n";
            }
            s<<"Planned RF "<<drive_text(t.link.effective_watts)<<" · min RX margin "
             <<number(t.min_margin_db,1)<<" dB\n";
            if(t.weakest_sample_margin_db)
                s<<"Word energy · lowest margin across words and UTC starts\n"
                 <<"Weakest sample "<<number(*t.weakest_sample_margin_db,1)<<" dB · diagnostic only\n";
            if(std::isfinite(t.downlink_headroom_db))
                s<<"Extra RX loss after reserve "<<number(t.downlink_headroom_db,1)
                 <<" dB est. · instantaneous minimum\n";
            else s<<"Instantaneous reserve limited by uplink\n";
            if(t.receiver_margin_db)
                s<<"Other · min margin "<<number(*t.receiver_margin_db,1)<<" dB est. · same TX window\n";
            s<<"Weakest modeled path in reservation\n";
            show_station_budget(s,catalog()[t.index],settings(),t.link.relay);
            if((catalog()[t.index].norad==27607||catalog()[t.index].norad==101101)&&
               t.link.plan.profile.mfsk_sparse_utc) {
                const auto slots=t.link.plan.profile.receive_tail_slots(t.payload_words,t.quiet);
                s<<"Peer RX · listen for up to "<<number(t.link.plan.word_seconds*slots,1)
                 <<" s after DATA · "<<slots<<" quiet slots or pass end\n";
            }
            if(catalog()[t.index].matrix_fm()) {
                s<<"Single-user repeater · requires capture and active access\n";
            } else {
                s<<"Min relay demand "<<demand_percent(t.min_demand_fraction)<<" · min carrier "
                 <<drive_text(t.min_carrier_eirp_watts)<<" EIRP est.\n"
                 <<"Required carrier up to "<<drive_text(t.required_carrier_eirp_watts)
                 <<" EIRP at modeled input\n"
                 <<"TX loss room "<<number(std::max(0.,t.drive_headroom_db),1)
                 <<" dB est. · separate from RX loss\n";
                if(settings().watts==0)s<<"Auto · elevation PEP · opening setting shown\n";
            }
        }
        if(transfer_&&transfer_->payload_words>1) {
            const auto& profile=transfer_->link.plan.profile;
            const auto words=transfer_->payload_words;
            const auto first=profile.mfsk_group(words,0);
            if(first.depth>1) {
                // Bound display work even for very long messages. Show the
                // leading group and both groups affected by tail balancing.
                const auto last=profile.mfsk_group(words,words-1);
                s<<"Interleaved groups · ";
                if(last.first) {
                    const auto previous=profile.mfsk_group(words,last.first-1);
                    if(previous.first) {
                        s<<first.depth<<" + ";
                        if(previous.first>first.depth)s<<"… + ";
                    }
                    s<<previous.depth<<" + ";
                }
                const auto slots=profile.receive_tail_slots(words,transfer_->quiet);
                s<<last.depth<<" words · listen for "
                 <<number(profile.mean_word_seconds()*slots,1)<<" s after DATA";
                if(!catalog()[transfer_->index].geostationary())s<<" or until pass end";
                s<<'\n';
            }
        }
        if(const auto* t=live_transfer()) {
            const bool waiting=utc<t->start_utc;
            s<<(geo_only()?"Attended GEO TX":waiting?"Live TX scheduled":"Live TX window")<<" · "<<catalog()[t->index].name
             <<" · "<<number(std::max(0.,t->start_utc-utc),1)<<" s to opening\n"
             <<"Opens "<<timestamp(t->start_utc);
            const double delay=t->estimated_launch_delay();
            const bool activation=catalog()[t->index].norad==27607&&automatic_ptt();
            if(activation)s<<"\nDATA after activation on the next UTC opening · finish by "<<timestamp(t->latest_end_utc);
            else {
                if(delay>0.)s<<" · first DATA "<<timestamp(t->start_utc+delay);
                s<<"\nEst. end "<<timestamp(t->end_utc+delay)<<" · finish by "<<timestamp(t->latest_end_utc);
            }
            s<<'\n'<<number(t->end_utc-t->start_utc,1)<<" s planned train · "
             <<(automatic_ptt()?"CI-V PTT":"Manual PTT")
             <<" · Cancel disarms\n"
             <<"After TX · "<<t->quiet<<" quiet slots for RX completion, outside the RF window\n";
            if(catalog()[t->index].norad==27607&&automatic_ptt())
                s<<"SO-50 · automatic 74.4 Hz activation for 2 s · verified RX · 67 Hz throughout DATA\n";
            const auto& profile=t->link.plan.profile;
            s<<"Matrix FSK "<<compact(profile.fsk_rate_hz())<<" Hz rate / "<<compact(profile.tone_spacing_hz())
             <<" Hz spacing · "<<profile.copies<<(profile.copies==1?" copy × ":" copies × ")
             <<profile.cells_per_tone<<(profile.cells_per_tone==1?" cell":" cells");
            if(profile.coded_mfsk)s<<" · MFSK "<<profile.mfsk_looks<<(profile.mfsk_looks==1?" look":" looks");
            if(profile.coded_mfsk)s<<" · span up to "<<profile.mfsk_interleave_depth()<<" words";
            if(profile.fm_compact) {
                const auto tones=satellite_tone_range(profile);
                s<<"\nFM-D · "<<profile.position_count()<<" tones · carrier +"
                 <<compact(matrix::fm::sideband_center_hz+tones.low_hz)<<" to +"
                 <<compact(matrix::fm::sideband_center_hz+tones.high_hz)<<" Hz";
            } else if(profile.so131_narrow) {
                s<<"\nSO-131 USB-D · "<<profile.position_count()<<" tones / "
                 <<compact(profile.tone_spacing_hz())<<" Hz · bounded correction "
                 <<compact(satellite::so131_low_hz)<<" to +"
                 <<compact(satellite::so131_high_hz)<<" Hz";
            }
            if(t->link.shared_cn0_db_hz)s<<" · shared "<<compact(*t->link.shared_cn0_db_hz)<<" dB-Hz";
            s<<'\n';
            show_interleave_fallback(s,t->link);
            if(live_context_&&!live_context_->uplink.audio_offsets_hz.empty()) {
                const auto& path=live_context_->uplink;
                const auto [lo,hi]=std::ranges::minmax(path.audio_offsets_hz);
                const auto center=profile.transmit_audio_center_hz();
                s<<"TX Doppler · "<<(path.fixed_dial_hz?"continuous audio · fixed split":"stepped radio")
                 <<" · audio center "<<number(center+lo);
                if(hi>lo)s<<"–"<<number(center+hi);
                s<<" Hz\n";
            }
            if(!geo_only()&&!t->link.shared_cn0_db_hz&&!t->link.inputs.interruption.minimum_word_seconds)
                s<<"Auto waveform is local · match rate and copies or use Shared C/N₀.\n";
            if(t->broadcast)s<<"Forecast only · reception and relay availability unknown.\n";
            else s<<"Shared path forecast · actual reception and relay availability unknown.\n";
            if(field(F::satellite_rig).selected=="manual")
                s<<"Manual dials · verify split, Doppler and PTT before sending.\n";
        }
        if(!geo_only()&&field(F::satellite_shared_cn0).selected!="auto") {
            s<<"Shared C/N₀ "<<field(F::satellite_shared_cn0).selected<<" dB-Hz · Margin "
             <<field(F::satellite_margin).selected<<" dB";
            if(active_)s<<" · "<<catalog()[*active_].name;
            s<<"\nMatch satellite, shared C/N₀ and Margin at both stations.\n";
        }
        if(!geo_only()&&field(F::satellite_indoor_loss).selected!="0")
            s<<"Peer indoor loss "<<field(F::satellite_indoor_loss).selected<<" dB · assumed\n";
        if(!geo_only()&&field(F::satellite_relay_gaps).selected!="auto")
            s<<"Relay gap setting · "<<field(F::satellite_relay_gaps).selected
             <<" · match both stations\n";
        if(picking_rx_)s<<"Left-click the map to set the RX center.\n";
        else if(rx_draft_)s<<"RX coordinates pending · Apply RX on the full map.\n";
        else if(reception_)s<<(geo_only()?"Schedule RX · ":"Other filter · ")<<reception_label()
            <<(rx_miles()?" · "+std::to_string(rx_miles())+" mi radius":" · point")<<"\n";
        std::erase_if(fixes_,[&](const Detection& d){return d.utc>utc+1||utc-d.utc>day;});
        if(simulation_||monitoring_||!fixes_.empty())
            s<<fixes_.size()<<" distinct grids / 24 h · one dot per grid\n";
        if(!fixes_.empty()) {
            s<<"Recent";
            for(std::size_t n=0;n<std::min<std::size_t>(6,fixes_.size());++n)
                s<<' '<<maidenhead4(*fixes_[fixes_.size()-1-n].qth);
            s<<'\n';
        }
        for(std::size_t i=0;i<entries_.size();++i) {
            const auto& e=entries_[i];
            if(!e.decoded.empty()&&utc>=e.decoded_utc&&utc-e.decoded_utc<day)
                s<<catalog()[i].name<<" · "<<local_label(station,e.decoded_utc,false)<<" · "<<e.decoded<<'\n';
            if(!simulate&&e.fixed_utc>0&&utc-e.fixed_utc<90&&e.fixed_utc>=e.moving_utc)
                s<<catalog()[i].name<<" · fixed RF rejected as a beacon\n";
        }
        const auto& applied=adjustments();
        const auto required=Recovery::required_passes(predictions_.radius_miles);
        const auto corrected=std::ranges::count_if(applied,[&](const auto& a) {
            return a.second.current(utc);
        });
        if(simulation_||monitoring_||!applied.empty())
            s<<(simulate?"Sim":"Live")<<" beacon corrections · "<<corrected<<" active\n";
        if(simulation_||monitoring_) {
            for(std::size_t j=0;j<entries_.size();++j) {
                if(simulate&&j>=simulated_.relay_tracks.size())continue;
                const auto& track=simulate?simulated_.relay_tracks[j]:entries_[j].relay_track;
                const auto motion=track.motion_summary();
                if(track.samples()||motion.downlink||motion.fixed_uplink||motion.ambiguous||motion.inconsistent||motion.pending) {
                    s<<catalog()[j].name<<" · "<<track.samples()<<" FT tracks · "<<track.passes()<<" passes";
                    if(const auto fit=track.correction(utc)) {
                        s<<" · RX only "<<compact(fit->shift_seconds)<<" s";
                        if(correction(catalog()[j].norad,utc)!=Adjustment{})s<<" (beacon preferred)";
                    } else if(track.result()==RelayTracking::rejected)s<<" · fit rejected";
                    else if(track.passes()<RelayTracking::required_passes)s<<" (need "<<RelayTracking::required_passes<<")";
                    else s<<" · awaiting fresh validation";
                    if(motion.downlink||motion.fixed_uplink||motion.ambiguous||motion.inconsistent||motion.pending)
                        s<<"\nCaller motion · downlink "<<motion.downlink<<" · fixed uplink "<<motion.fixed_uplink
                         <<" · ambiguous "<<motion.ambiguous<<" · inconsistent "<<motion.inconsistent
                         <<" · pending "<<motion.pending;
                    s<<'\n';
                }
                if(j==active_||!direct_carrier(catalog()[j]))continue;
                const auto* sim=simulate&&j<simulated_.references.size()?&simulated_.references[j]:nullptr;
                const auto ready=sim?sim->passes:simulate?0:entries_[j].recovery.ready_passes();
                if(!ready)continue;
                const auto fit=applied.find(catalog()[j].norad);
                s<<catalog()[j].name<<" · "<<ready<<" beacon passes";
                if(fit!=applied.end()&&fit->second.current(utc))s<<" · fit active";
                else if(ready<required)s<<" (need "<<required<<")";
                else s<<" · no valid fit";
                s<<'\n';
            }
        }
        if(field(F::satellite_rig).selected=="auto"&&operation=="track") {
            const auto power=settings();
            if(power.watts==0)s<<"USB Auto · "<<number(power.auto_scale*100)<<"% of profile · hardware limited\n";
            else s<<"USB station limit "<<drive_text(power.watts)<<"\n";
        }
        if(geo_only())s<<"QO-100 · monitor your own downlink in full duplex\nStay below beacon level. No unattended TX.\n";
        if(field(F::satellite_target).selected=="ao7-pair")
            s<<(live?"AO-7 · A before peak, B after · two live trains · verify both paths":
                     "AO-7 · simulation follows the modeled active mode")<<'\n';
        if(!notice_.empty())s<<notice_<<'\n';
        if(!handoff_warning_.empty()) {
            if(monitoring_&&transmitting_watts_)s<<"Previous handoff · ";
            s<<handoff_warning_<<'\n';
        }
        if(!link_error_.empty())s<<link_error_<<'\n';
        if(operation=="track"&&field(F::satellite_target).selected!="auto"&&!active_) {
            for(std::size_t i=0;i<entries_.size();++i)
                if(key(i)==field(F::satellite_target).selected&&!catalog()[i].matrix_receive_only()&&
                   !satellite_in_bands(catalog()[i],bands()))
                    s<<catalog()[i].name<<" · outside the selected frequency range.\n";
        }
        if(needs_converter_)s<<"Check converter LOs for USB control or choose Manual dials.\n";
        if(active_&&field(F::satellite_target).selected!="auto") {
            const auto& mode=catalog()[*active_];
            const auto age=utc-orbits_.at(mode.norad).epoch_utc();
            if(age<0||age>7*day)
                s<<mode.name<<" elements are "<<(age<0?"from the future":"over seven days old")
                 <<". Verify UTC and refresh satellite predictions.\n";
        } else if(stale||future_elements)
            s<<"Some enabled in-band predictions have old or future elements. Check UTC and refresh satellite predictions.\n";
        if(watch) {
            const auto& w=*watch;
            if(!transfer_&&scale_index()==w.index)needle_hz_=w.reference_hz;
            auto plan=w.plan;
            plan.legacy_if_hz=browser_if_dial(plan.rx_dial_hz);
            rx_dial_=plan.legacy_if_hz;
            link_summary_=passive_.status();
            if(!dedicated)s<<"Track Matrix · between DATA windows · automatic survey\n";
            s<<link_summary_<<"\n12 kHz IF · VFO "<<number(rx_dial_)<<" Hz\n";
            start_monitor();
            radio_was_set_=true;
            // A blind carrier visit has no trusted frequency yet. As in
            // Legacy, enable the numeric peak search on every probe slice.
            const double beacon=!w.beacon_hz&&(w.source==PassiveSource::cw||w.source==PassiveSource::carrier)?
                plan.rx_dial_hz+1550.:w.beacon_hz;
            monitor_->tune(w.index,plan,0,true,w.slope_hz_s,device_,beacon,utc,{},w.probe);
            s<<monitor_->status();
        } else if(dedicated) {
            release();
            if(geo_only())s<<"Select LEO for prediction maintenance.";
            else if(!controls)s<<"Maintain orbits requires Live audio and a paired IC-7100 USB receiver.";
            else s<<passive_.status();
        } else if(active_&&entries_[*active_].position) {
            const auto i=*active_;
            const auto& m=catalog()[i];
            const auto& receive_position=*entries_[i].position;
            const auto physical=local_rx?position(i,utc):std::nullopt;
            const auto& p=physical?*physical:receive_position;
            if(local_rx) {
                const auto [orbit,fit]=passive_.reception(predictions_,orbits_.at(m.norad),utc);
                if(!orbit.same_propagator(orbits_.at(m.norad))||fit!=correction(m.norad,utc))
                    s<<"Local RX estimate · uplink uses published elements and direct beacon corrections\n";
            }
            const auto* scheduled=transfer_&&!interim_rx_?&*transfer_:nullptr;
            const bool scan=!scheduled&&operation=="scan",listen=!scheduled&&operation=="listen",
                       beacon=(m.beacon_only&&!(listen&&survey_side_))||
                              (!scheduled&&operation=="beacon")||(listen&&beacon_tile_);
            const double q=1-p.range_rate_km_s/c;
            const double x=m.matrix_receive_only()?0.:offset(i);
            auto budget=settings();
            const auto configured=trims_.get(m);
            const double split=downlink(i)-matrix_downlink_center(m,offset(i));
            const bool virtual_relay=virtual_source&&!simulate;
            const bool controlled=live&&field(F::satellite_rig).selected=="auto";
            std::optional<double> learned;
            bool current_reference=false;
            auto& reference=entries_[i].matrix_reference;
            if(controlled&&(operation=="track"||listen)&&!beacon&&!configured.rx_hz&&direct_carrier(m)&&
               predictions_.radius_miles<=5&&!receiver_serial_.empty()) {
                bind_beacon(i,utc);
                learned=relay_receive_bias(entries_[i].beacon,m.norad,m.beacon_hz,utc);
                if(!learned&&operation=="track"&&!listen&&!scan&&!transmitting&&
                   (p.elevation_deg>=0||hold_rx)) {
                    const auto* survey=local_rx?passive_.receive_beacon(predictions_,i,parents_.at(m.norad),rx_utc):nullptr;
                    learned=reference.center(entries_[i].beacon,m,rx_utc,survey);
                    current_reference=learned.has_value();
                }
                if(learned)budget.trims.set(m,{*learned/q+split,configured.tx_hz});
            }
            if(!current_reference)reference.reset();
            const double rx_trim=matrix_rx_trim_hz(m,budget)-split;
            // The measured FT search window already includes the local
            // starting estimate. Apply only the change from that reference.
            const double center=survey_hz_.value_or(listening_center_hz(m)-lower_relay_shift_hz(m));
            const double down=beacon?survey_hz_.value_or(follow_beacon_hz(m,utc)):listen?center+rx_trim:
                m.downlink_hz+(m.inverting?-x:x)+split+rx_trim;
            const double up=m.uplink_hz+x;
            const double rx_lo=m.norad==43700?rx_lo_:0.;
            const double tx_lo=m.norad==43700?tx_lo_:0.;
            const double scan_rf=scan?(beacon_tile_||m.beacon_only?scan_beacon_hz(m,scan_time_):scan_center_hz(m,scan_time_)):0.;
            const auto bounds=region_bounds(p,predictions_.radius_miles);
            const double guard=down*rx_region_bounds(p,predictions_.radius_miles).rate_error_km_s/c;
            PassUncertainty uncertainty;
            if(!scan&&!simulate&&!m.geostationary()) {
                auto orbit=orbits_.at(m.norad);
                auto fit=correction(m.norad,utc);
                if(local_rx)std::tie(orbit,fit)=passive_.reception(predictions_,orbit,utc);
                auto& entry=entries_[i];
                if(fit!=Adjustment{}&&fit!=entry.assessed_fit) {
                    entry.residual=entry.recovery.spread(orbit,fit,predictions_.radius_miles);
                    entry.assessed_fit=fit;
                }
                uncertainty=pass_uncertainty(orbit,station,utc,{},0,predictions_.radius_miles,fit,
                    fit!=Adjustment{}?entry.residual:std::nullopt);
            }
            const auto anchor=listen&&!beacon?position(i,listening_anchor(utc)):std::nullopt;
            const double window_guard=anchor?down*rx_region_bounds(*anchor,predictions_.radius_miles).rate_error_km_s/c:guard;
            double extra=0;
            if(listen&&!beacon&&!survey_hz_) {
                if(simulation_)extra=simulated_.listening_offset_hz;
                else if(controlled)extra=dwell_.offset(m,window_guard,utc,field(F::satellite_ft_intensive).checked);
                else extra=listening_offset(window_guard,utc);
            }
            // A relayed FT fit affects only the automatic listening dial.
            // Never feed it into either Matrix leg or into the map.
            const auto local=controlled&&listen&&!m.receive_only()&&!beacon&&
                correction(m.norad,utc)==Adjustment{}?entries_[i].relay_track.correction(utc):std::nullopt;
            const auto tracked=local?adjusted_position(orbits_.at(m.norad),utc,*predictions_.site,*local):std::nullopt;
            const double rx_q=tracked?1-tracked->range_rate_km_s/c:q;
            auto held=controlled&&listen&&!beacon&&!m.receive_only()&&(!survey_hz_||survey_ft_)?
                ft_receive_center(orbits_.at(m.norad),station,utc,down,window_guard,
                                  local.value_or(correction(m.norad,utc))):std::nullopt;
            // Center a future receive window on a robust residual. Do not
            // remove it from the observed RF or apply it to either Matrix leg.
            std::optional<double> bias;
            if(controlled&&beacon&&!scan&&direct_carrier(m)) {
                bind_beacon(i,utc);
                auto& e=entries_[i];
                const double slot=std::floor(utc/beacon_dwell_seconds);
                held=beacon_receive_center(orbits_.at(m.norad),station,utc,down,guard,e.beacon_parent);
                if(slot!=e.beacon_slot||!held||e.beacon.disputed(utc)) {
                    e.held_bias=beacon_tuning_bias(e.beacon,m.norad,down,utc);
                    e.beacon_slot=held?slot:-1;
                }
                bias=e.held_bias;
            }
            if(!controlled&&!simulation_&&!virtual_relay&&beacon&&!scan&&rs44_beacon(m.norad,down))
                bias=rs44_reference_rx_trim_hz*q;
            // A transponder calibration says nothing about a separate CW
            // oscillator. A beacon-only row has no other RX to adjust.
            if(beacon&&!scan&&m.beacon_only&&configured.rx_hz)bias=*configured.rx_hz*q;
            const double audio=listen&&survey_ft_?satellite_ft_audio_hz:audio_hz;
            const double dial=simulation_&&simulated_.rx_hz>0?simulated_.rx_hz:
                              scan?scan_rf-satellite_ft_audio_hz:held.value_or(down*rx_q)-audio+extra+bias.value_or(0);
            // Local receive evidence can steer the listening dial. The
            // inactive split and every TX plan use only the original parent
            // and approved direct corrections, even while observing.
            const auto matrix_dials=satellite_dials(m,x,budget,p.range_rate_km_s);
            RigPlan plan{std::round(dial-rx_lo),matrix_dials.tx_hz,m.inverting,m.matrix_receive_only()||scan||beacon||listen};
            plan.wide_rx=listen&&!beacon&&!m.receive_only()&&(!survey_hz_||survey_ft_);
            std::optional<double> matrix_dial;
            std::optional<MatrixIfPlan::Tuning> if_tuning;
            MatrixIfPlan acquisition;
            const bool wide_matrix=controlled&&!preview&&!scheduled&&!transmitting_watts_&&
                operation=="track"&&!m.matrix_receive_only()&&!if_split_for_pep();
            SatelliteAcquisition::Window window{};
            double rx_shift=0;
            if(operation=="track"&&!m.matrix_receive_only()) {
                if(!plan.receive_only&&m.matrix_fm_audio()) {
                    plan.profile=RigProfile::matrix_fm_data;
                    plan.tone_tenths_hz=670;
                    plan.tx_lsb=false;
                }
                // The narrow preflight sweep visits historical RS-44 and
                // cold translator offsets absent from the virtual relay.
                if(!wide_matrix&&controlled&&!virtual_relay&&!transmitting&&!scheduled&&!configured.rx_hz&&!m.geostationary()&&
                   accepted_channel_==up&&matrix_radius_hz&&receiving_word_seconds>0&&(p.elevation_deg>=0||hold_rx)) {
                    // Compare residual uncertainty around the tuned trajectory
                    // with the waveform aperture. If phase is ambiguous, use
                    // the full bounded sweep rather than assuming zero error.
                    const double allowance=uncertainty.rate_km_s?
                        down* *uncertainty.rate_km_s/c:18.* *matrix_radius_hz;
                    const double excess=.5e-6*(down+up)+allowance-*matrix_radius_hz;
                    window=acquisition_.window(i,up,rx_trim,learned.has_value(),*matrix_radius_hz,
                                               receiving_word_seconds,excess,utc,
                                               applied_profile?applied_profile->mfsk_interleave_depth():1,hold_rx);
                } else acquisition_.reset();
                const auto rx_dials=local_rx?satellite_dials(m,x,budget,receive_position.range_rate_km_s):matrix_dials;
                const double predicted=rx_dials.continuous_rx_hz+window.offset_hz;
                // Apply the paired receiver correction once, at this actual
                // VFO frequency, even across band changes in one listener.
                const auto tuned=MatrixReceiveReference::tune(predicted,learned,controlled,receiver_shift_,receiver_serial_);
                matrix_dial=tuned.continuous;
                if(wide_matrix) {
                    const double thermal=m.norad==39444?
                        ao73_acquisition_prior_hz(orbits_.at(m.norad),rx_utc,correction(m.norad,rx_utc)):0;
                    const auto allowance=m.geostationary()?0.:uncertainty.rate_km_s?
                        down* *uncertainty.rate_km_s/c:6000.;
                    acquisition=matrix_if_plan(m,thermal,allowance,
                                               configured.rx_hz.has_value()||learned.has_value()||virtual_relay);
                    if_tuning=acquisition.tune(predicted+satellite_audio_hz(up),learned,receiver_shift_,receiver_serial_);
                }
                rx_shift=*matrix_dial-predicted;
                plan.rx_dial_hz=tuned.radio;
                plan.wide_rx=!m.geostationary();
                if(controlled&&live_context_&&scheduled&&live_transfer()&&scheduled->index==i) {
                    auto& context=*live_context_;
                    const auto& path=context.uplink;
                    if(path.fixed_dial_hz) {
                        // Keep tracking the current pass until preflight.
                        if(utc>=scheduled->start_utc-3.)plan.tx_dial_hz=*path.fixed_dial_hz;
                    } else if(!path.audio_offsets_hz.empty())
                        plan.tx_dial_hz=stepped_tx_dial(path,orbits_.at(m.norad),context.site,
                            context.correction,m,x,budget,utc,plan.tx_dial_hz);
                }
            } else acquisition_.reset();
            const bool arm=operation=="so50-tone";
            if(arm) {
                if(m.norad!=27607||!eligible(i)||field(F::satellite_target).selected!=key(i)||
                   scheduled||transmitting||p.elevation_deg<=0||!matrix_dials.supported) {
                    release();throw std::invalid_argument("SO-50 arm tone requires a visible, individually selected pass.");
                }
                const double watts=satellite_drive_watts(m,p,budget,0.);
                if(!(watts>0)) {release();throw std::invalid_argument("SO-50 arm tone needs a valid power setting.");}
                plan=RigPlan{matrix_dials.rx_hz,matrix_dials.tx_hz,false,false,watts,RigProfile::fm_voice,744};
            }
            // The bar is in the catalog frame. Keep its needle on the
            // selected carrier through Doppler, IF conversion and trim.
            needle_hz_=scan?scan_rf/q-(beacon_tile_||m.beacon_only?0.:rx_trim):
                beacon?down:listen?center+extra:
                operation=="track"&&m.matrix_fm_audio()?matrix_downlink_center(m,x):down-rx_trim;
            // A survey owns the 12 kHz IF as well. Keep its logical USB
            // dial and slope for the detector's dated RF reconstruction.
            if(controlled&&!preview&&!scheduled&&(listen||scan||operation=="beacon"||
                                                    (operation=="track"&&m.matrix_receive_only())))
                plan.legacy_if_hz=browser_if_dial(plan.rx_dial_hz);
            const double physical_rx=if_tuning?if_tuning->radio_hz:
                plan.legacy_if_hz?plan.legacy_if_hz:plan.rx_dial_hz;
            if(!preview)rx_dial_=physical_rx;
            if(matrix_dial) {
                s<<m.name<<" RX "
                 <<(configured.rx_hz?"trim ":current_reference?"Auto · live beacon ":
                    learned?"Auto · multi-pass ":"Auto · ")<<number(rx_trim)<<" Hz";
                if(std::abs(rx_shift)>=.05)s<<" · local LO correction "<<number(rx_shift,1)<<" Hz";
                if(window.count>1)s<<" · window "<<number(window.offset_hz)<<" Hz";
                if(hold_rx) {
                    s<<" · waiting for DATA or five quiet slots";
                    if(!m.geostationary())s<<" or pass end";
                }
                else if(window.holding)s<<" · holding DATA";
                if(configured.tx_hz)s<<" · TX trim "<<compact(configured.tx_hz)<<" Hz";
                s<<'\n';
            }
            bool power_unavailable=false;
            if(arm) {
                link_summary_="SO-50 · manual timer activation only";
                s<<link_summary_<<" · no software PTT\n"
                 <<"Check clear channel and permission. Manual PTT for 2 s at 74.4 Hz if needed.\n"
                 <<"Release PTT, then select Track Matrix for 67.0 Hz DATA. Timer lasts 10 minutes.\n";
            } else if(m.matrix_receive_only()||(m.matrix_fm()&&plan.receive_only)) {
                link_summary_=std::string(m.name)+" · RX only";
                s<<link_summary_<<" · "<<number(m.downlink_hz)<<" Hz";
                if(m.fm_only) {
                    s<<" FM\nActivity check only · no FM voice decoding or orbit fit\n";
                    if(simulate)s<<"Illustrative FM traffic and power\n";
                } else {
                    s<<" reference\n";
                    if(simulate)s<<"Illustrative CW beacon timing and power\n";
                }
            } else {
                if(operation=="track"&&(!scheduled||live_transfer()))channel_=up;
                if(automatic_pass_rx()) {
                    const auto floors=pass_word_options(m,up,budget);
                    if(floors.empty())s<<"Pass use · no eligible Auto RX profile\n";
                    else {
                        budget.minimum_word_seconds=floors.front();
                        s<<"Auto RX · "<<floors.size()<<" word duration"<<(floors.size()==1?"":"s")
                         <<" · match satellite, gaps, C/N₀ and reserve\n";
                    }
                }
                if(m.norad==43700) {
                    const auto& chain=*budget.qo100;
                    const auto limits=qo100_limits(chain.reference);
                    s<<"QO-100 · TX net "<<compact(chain.tx_gain_db)<<" dB · RX "<<compact(chain.rx_gain_db)<<" dBi\n";
                    if(limits)s<<(simulate?"Model":"Declared")<<" ±"<<number(limits->residual_hz)
                               <<" Hz · "<<compact(limits->slew_hz_s)<<" Hz/s whole link\n";
                    else s<<"No verified reference · see Pass and radio\n";
                }
                const auto rx=adjusted_position(orbits_.at(m.norad),utc,destination(),correction(m.norad,utc));
                const bool unknown_rf=!simulate&&!channel_&&field(F::satellite_rig).selected=="manual";
                // Show the reserved interval during the wait. Once playback
                // starts, show and apply the current overlap independently.
                const bool planned=scheduled&&utc<scheduled->start_utc;
                if(m.matrix_fm()) {
                    budget.courtesy=matrix::AveragePower::full;
                    s<<"FM category · one channel · verify access and permission\n";
                    if(m.norad==101101)
                        s<<"SO-131 · experimental direct FSK · Mode 1 phase transfer unverified\n"
                         <<"Spacecraft attitude can cause additional fades\n";
                } else {
                    auto affected=scheduled&&(planned||simulate)?scheduled->affected:automatic_courtesy()?
                        exposure(unknown_rf?std::nullopt:active_,x,station,predictions_.radius_miles,utc):
                        std::optional<CourtesyOverlap>{};
                    if(simulate&&scheduled&&affected) {
                        const double elapsed=utc-scheduled->start_utc;
                        for(auto w:scheduled->full_drive_intervals)
                            if(elapsed>=w.start_seconds&&elapsed<w.start_seconds+w.duration_seconds)affected.reset();
                    }
                    if(affected||(avoid_fragile()&&m.norad==24278))budget.courtesy=matrix::AveragePower::voice;
                    if(live_courtesy_)budget.courtesy=live_courtesy_->level->load(std::memory_order_relaxed);
                    s<<(planned?"Planned TX courtesy ":"TX courtesy ")
                     <<(avoid_fragile()?"Auto (Avoid Fragile) · ":automatic_courtesy()?"Auto · ":"")<<static_cast<unsigned>(budget.courtesy)<<"%";
                    if(affected)s<<" · "<<catalog()[affected->index].name<<(affected->uncertain?" possible":"");
                    else if(automatic_courtesy())s<<" · no at-risk uplink";
                    if(unknown_rf&&automatic_courtesy())s<<" · manual TX frequency unknown";
                    s<<'\n';
                }
                if(simulate) {
                    const auto h=matrix_spacecraft_state(orbits_.at(m.norad),m,utc,budget.scenario);
                    budget.health=planning_health(orbits_.at(m.norad),m,utc,budget);
                    s<<"Sim "<<m.name<<" · "<<service_description(h.service)<<'\n'
                     <<"Sun "<<number(100*h.sunlight)<<"%";
                    if(h.charge<0)s<<" · solar only";
                    else if(h.dynamic)s<<" · battery "<<number(100*h.charge)<<"%";
                    if(h.beacon&&!h.relay)s<<" · beacon on";
                    s<<'\n';
                    if(h.relay&&!m.matrix_fm())
                        s<<"Output available "<<number(100*h.available*budget.relay_model.output_fraction)
                         <<"% · other demand "<<number(100*budget.relay_model.background.value_or(h.background))<<"%\n";
                    if(h.dynamic&&h.relay) {
                        s<<"Relay shift "<<number(h.frequency_hz,1)<<" Hz · "<<number(h.frequency_rate_hz_s,2)<<" Hz/s\n";
                        if(h.fade_db<-.1)s<<"Pattern fade "<<number(h.fade_db,1)<<" dB\n";
                    }
                    if(budget.health.relay&&(!h.relay||h.fade_db!=budget.health.fade_db))
                        s<<"Forecast uses the on-state link. Simulation retains the fade or gap.\n";
                }
                const bool automatic=budget.watts==0;
                const bool track=automatic&&!m.matrix_fm()&&!m.geostationary();
                // Prepare the opening step until launch. During the train
                // use the same instantaneous curve as the path samples.
                const bool opening=scheduled&&(planned||(live_transfer()&&!transmitting&&!transmitting_watts_));
                const double watts=opening?scheduled->link.effective_watts:satellite_drive_watts(m,p,budget,x);
                if(channel_&&budget.automatic_power&&watts>0) {
                    plan.tx_power_watts=watts;
                    plan.track_tx_power=track&&!plan.receive_only&&!plan.operator_ptt;
                }
                budget.watts=watts;
                budget.automatic_power=false;
                if(interim_rx_) {
                    plan.profile=RigProfile::data;
                    plan.tone_tenths_hz=0;
                    plan.receive_only=true;
                    plan.tx_dial_hz=0;
                    plan.tx_power_watts.reset();
                    plan.track_tx_power=false;
                }
                if(channel_) {
                    watts_=budget.watts;tx_dial_=plan.tx_dial_hz;
                }
                power_unavailable=channel_&&!(budget.watts>0);
                if(plan.tx_power_watts) {
                    const auto percent=ic7100_power_percent(plan.tx_dial_hz,budget.watts);
                    s<<"USB target "<<percent<<"% · "<<drive_text(budget.watts);
                    const auto minimum=ic7100_power_scale_watts(plan.tx_dial_hz)/100.;
                    if(budget.watts<minimum) {
                        s<<" declared · "<<drive_text(minimum)<<" nominal at 1%\nVerify station output after attenuation.\n";
                    } else s<<" nominal · verify output\n";
                    if(!m.matrix_fm()&&p.elevation_deg>0)
                        s<<demand_text(m,p.range_km,budget.gain_db,budget.watts,budget.courtesy,automatic);
                    if(!amateur_rf_hz(plan.tx_dial_hz))s<<"Extended dial · nominal scale only. Measure RF output.\n";
                    if(tx_lo!=0)s<<"External converter · check gain and actual uplink power.\n";
                } else if(track&&watts>0) {
                    s<<(simulate?"Simulated PEP ":"Manual PEP setting ")<<drive_text(watts)<<'\n';
                } else if(power_unavailable)
                    s<<(m.geostationary()?"QO-100 TX unsupported by the IC-7100.\n":"No drive available for this uplink or elevation.\n");
                const auto noise=noise_budget(m,p.elevation_deg,p.altitude_km,budget.noise,budget.relay_model.noise_delta_db);
                if(!m.geostationary()&&budget.peer_gain_db)
                    s<<"Peer RX gain "<<number(*budget.peer_gain_db,1)<<" dBi · local TX "
                     <<(field(F::satellite_gain).selected=="auto"?"Auto":number(budget.gain_db,1)+" dBi")<<"\n";
                s<<"Est. Tsys · local "<<number(noise.ground_system_kelvin)<<" K · satellite "
                 <<number(m.matrix_fm()?noise_detail::spacecraft_kelvin(m,p.altitude_km):noise.spacecraft_system_kelvin)<<" K\n";
                if(scheduled||(budget.health.relay&&budget.watts>0&&rx&&p.elevation_deg>0&&rx->elevation_deg>0)) {
                    const auto quote=scheduled?scheduled->link:satellite_link(m,p,*rx,budget,x);
                    path_loss_=quote.path_loss_db;cn0_=quote.cn0_db_hz;
                    link_margin_=quote.plan.margin_db+
                        (quote.shared_cn0_db_hz?quote.cn0_db_hz-quote.plan.cn0_db_hz:0.);
                    const double display_margin=scheduled?scheduled->min_margin_db:*link_margin_;
                    if(live&&channel_&&rx&&!quote.shared_cn0_db_hz&&budget.courtesy!=matrix::AveragePower::full&&!quote.plan.fits) {
                        // Losing the requested margin is not a TX prohibition.
                        // Keep a viable nominal tuning declaration, but publish
                        // the reduced forecast and send only the reduced drive.
                        auto nominal=budget;
                        nominal.automatic_courtesy=false;
                        nominal.avoid_fragile=false;
                        nominal.courtesy=matrix::AveragePower::full;
                        const auto tuning=satellite_link(m,p,*rx,nominal,x);
                        if(tuning.plan.fits) {
                            path_loss_=tuning.path_loss_db;
                            s<<"Nominal tuning retained · reduced margin insufficient\n";
                        }
                    }
                    const auto& profile=quote.plan.profile;
                    if(quote.plan.fits&&!plan.receive_only)
                        placement=satellite_placement(m,x,budget,profile);
                    const auto& legs=quote.relay;
                    const bool integrated=scheduled&&scheduled->weakest_sample_margin_db;
                    if(!scheduled)show_station_budget(s,m,budget,legs);
                    if(integrated)s<<"Leg estimates at weakest sample\n";
                    if(m.matrix_fm()) {
                        if(legs.fm_repeater) {
                            s<<(scheduled?"Opening · ":"")<<"Uplink "<<drive_text(quote.effective_watts)<<" · capture margin "
                             <<number(legs.fm_capture_margin_db,1)<<" dB est.\n"
                             <<"On capture · "<<drive_text(legs.fm_downlink_eirp_watts)
                             <<(m.norad==27607?" reference EIRP · ":" EIRP assumed · ")
                             <<number(legs.downlink_loss_db,1)<<" dB downlink loss\n"
                             <<"RX allowance "<<number(legs.fm_loss_db,1)<<" dB"
                             <<(integrated?"\nLimiting word ":" · useful ")
                             <<number(quote.cn0_db_hz,1)<<" dB-Hz est.\n";
                        } else s<<"No modeled FM relay path at this instant.\n";
                    } else {
                        const auto relay=transponder(m);
                        const auto eirp_mw=1000*std::pow(10.,legs.carrier_eirp_dbw/10.);
                        if(!plan.tx_power_watts&&p.elevation_deg>0)
                            s<<demand_text(m,p.range_km,budget.gain_db,quote.effective_watts,budget.courtesy,automatic);
                        if(quote.courtesy!=matrix::AveragePower::full)
                            s<<"Full drive "<<drive_text(quote.effective_watts)
                             <<(scheduled?" · plan avg ":" · avg ")<<drive_text(quote.mean_watts())<<"\n";
                        if(m.norad==43700)
                            s<<"Est. uplink EIRP "<<drive_text(quote.mean_watts()*std::pow(10.,budget.qo100->tx_gain_db/10.))<<"\n";
                        s<<(scheduled?"Planned train · opening power · ":"")<<(m.norad==43700?"Exciter ":"Est. uplink ")<<drive_text(quote.mean_watts())
                         <<" · loss "<<number(legs.uplink_loss_db,1)<<" dB\n"
                         <<"Sat RX "<<number(legs.spacecraft_input_dbm,1)<<" dBm · "
                         <<number(legs.uplink_cn0_db_hz,1)<<" dB-Hz\n"
                         <<"Sat S/N "<<number(legs.uplink_cn0_db_hz-10*std::log10(2500.),1)<<" dB in 2.5 kHz\n"
                         <<"Linear gain to EIRP "<<number(legs.linear_gain_db,1)<<" dB est\n";
                        if(std::abs(legs.pulling_hz)>.01)s<<"Own load shift "<<number(legs.pulling_hz,2)<<" Hz\n";
                        if(legs.compression_db>.01)s<<"Shared gain reduction "<<number(legs.compression_db,1)<<" dB\n";
                        s
                         <<"Carrier "<<compact(eirp_mw)<<" mW EIRP";
                        if(relay.shared_watts>0)s<<" · "<<compact(relay.shared_watts)<<" W shared*";
                        s<<"\nDownlink loss "<<number(legs.downlink_loss_db,1)<<" dB · "
                         <<number(legs.downlink_cn0_db_hz,1)<<" dB-Hz\n"
                         <<(scheduled&&scheduled->broadcast?
                              (scheduled->coverage_fraction>0.?"Broadcast RX estimate ":"Self return estimate "):
                              reception_?"Destination RX ":"Ground RX ")
                         <<number(legs.ground_input_dbm,1)<<" dBm\n"
                         <<(scheduled?"Equivalent loss at opening drive ":"Net RF loss ")
                         <<number(30+10*std::log10(quote.mean_watts())-legs.ground_input_dbm,1)<<" dB\n"
                         <<(integrated?"Limiting word ":"Combined ")<<number(quote.cn0_db_hz,1)<<" dB-Hz\n";
                        if(relay.shared_watts>0)s<<"* Design or reported total · shared limiting\n";
                        s<<"Available "<<compact(legs.available_eirp_watts)<<" W EIRP · other "
                         <<compact(legs.other_eirp_watts)<<" W\nForwarded passband noise "
                         <<compact(legs.noise_eirp_watts)<<" W EIRP\n";
                        const auto input_target=target_input_dbm(m);
                        if(legs.spacecraft_input_dbm>input_target+.1)
                            s<<"Above 20% demand reference by "<<number(legs.spacecraft_input_dbm-input_target,1)
                             <<" dB · check return level\n";
                    }
                    link_summary_=std::string(m.name)+(scheduled&&scheduled->broadcast?" · broadcast ":scheduled?" · planned ":" · forecast ");
                    if(quote.plan.fits) {
                        const auto& gap=quote.inputs.interruption;
                        if(gap.gap_seconds>0&&quote.plan.uninterrupted_margin_db) {
                            s<<"Relay gap "<<number(gap.gap_seconds,1)<<" s";
                            if(gap.period_seconds>0)s<<" / "<<number(gap.period_seconds,1)<<" s cycle";
                            s<<" · word "<<number(quote.plan.word_seconds,2)<<" s · "
                             <<number(100*quote.plan.modeled_outage_fraction,1)<<"% tone loss budget"
                             <<" · margin "<<number(display_margin,1)<<" dB ("
                             <<number(*quote.plan.uninterrupted_margin_db+display_margin-quote.plan.margin_db,1)
                             <<" dB clear)\n";
                        }
                        matrix_search_=search_bounds(downlink(i),
                            quote.plan.search.carrier_radius_hz,&profile,true);
                        if(simulate&&budget.health.relay&&
                           std::abs(budget.health.frequency_hz+legs.pulling_hz)>quote.plan.search.carrier_radius_hz)
                            s<<"Sim relay shift exceeds carrier search · decode at risk\n";
                        const auto spacing=compact(profile.tone_spacing_hz());
                        const auto rate=compact(profile.fsk_rate_hz());
                        link_summary_+=rate+" Bd · "+spacing+" Hz spacing · ";
                        if(plan.receive_only&&!scheduled) {
                            s<<"Matrix forecast · "<<(profile.coded_mfsk?"coded MFSK":"FSK")<<" · "<<rate<<" Bd\n"
                             <<profile.position_count()<<" tones · "<<spacing<<" Hz spacing · "
                             <<compact((profile.position_count()-1)*profile.tone_spacing_hz())<<" Hz span\n"
                             <<"Carrier search ±"<<number(quote.plan.search.carrier_radius_hz,1)<<" Hz · 10b "
                             <<number(quote.ten_seconds,1)<<" s\n";
                            if(profile.coded_mfsk)s<<"Interleaving · up to "
                                <<profile.mfsk_interleave_depth()<<" words\n";
                            show_interleave_fallback(s,quote);
                            if(const auto other=satellite_15hz_seconds(quote))
                                s<<"15.625 Hz alternative · 10b "<<number(*other,1)<<" s\n";
                        }
                    }
                    if(!quote.plan.fits&&!quote.plan.limit.empty())s<<"Matrix limit · "<<quote.plan.limit<<'\n';
                    link_summary_+="C/N₀ "+number(quote.cn0_db_hz,1)+" dB-Hz";
                    link_summary_+=quote.plan.fits?" · margin "+number(display_margin,1)+" dB est":
                        " · no fit · see Pass and radio";
                } else if(!m.matrix_receive_only()&&!budget.health.relay) {
                    link_summary_=std::string(m.name)+" · simulated "+service_description(budget.health.service);
                } else if(power_unavailable) {
                    link_summary_=m.geostationary()?"QO-100 TX unsupported by the IC-7100":"No drive available at this elevation";
                    channel_.reset();watts_.reset();
                } else if(channel_) {
                    // A manually pinned, below-horizon dial remains usable. It has
                    // no current link estimate. Keep the nominal channel distinct.
                    link_summary_="No shared path now · manual channel selected";
                }
            }
            s<<"Az "<<number(p.azimuth_deg)<<"° · "<<number(p.range_km)<<" km · TLE "
                <<number((utc-orbits_.at(m.norad).epoch_utc())/day,1)<<" d\n";
            const bool data_mode=live&&field(F::satellite_rig).selected=="auto";
            s<<clock_text(utc)<<"   "<<m.name<<"   "<<number(p.range_rate_km_s,3)<<" km/s   "
                <<number(p.elevation_deg,1)<<"° elevation\n"<<(if_tuning||plan.legacy_if_hz?"12 kHz IF":arm?"FM":data_mode?"USB-D":"USB")
                <<" RX "<<number(physical_rx)<<" Hz";
            if(plan.legacy_if_hz)s<<" · USB dial "<<number(plan.rx_dial_hz)<<" Hz";
            if(arm)s<<"   FM TX "<<number(plan.tx_dial_hz)<<" Hz · 74.4 Hz · "<<drive_text(*plan.tx_power_watts);
            else if(interim_rx_)s<<" · Matrix RX until TX preflight";
            else if(!plan.receive_only)s<<"   "<<(m.matrix_fm_audio()?"FM":m.inverting?"LSB":"USB")<<(data_mode?"-D TX ":" TX ")<<number(plan.tx_dial_hz)
                <<" Hz   ·   Matrix "<<number(up)<<" Hz";
            else s<<(beacon||(scan&&beacon_tile_)?"   ·   beacon search":listen?"   ·   listening":"   ·   passband search");
            if(held)s<<(beacon?" · 3 s dial hold":" · 15 s dial hold");
            const auto display_bias=simulate?simulated_.beacon_center_hz:bias;
            if(display_bias)s<<" · RX center "<<(*display_bias>=0?"+":"")<<number(*display_bias)<<" Hz"
                             <<(!simulate&&entries_[i].restored_center?" (restored)":"");
            if(controlled&&beacon&&!scan&&direct_carrier(m)) {
                if(auto radius=entries_[i].beacon.stable_radius_hz(utc))
                    s<<" · multi-pass ±"<<number(*radius,1)<<" Hz";
                if(auto innovation=entries_[i].beacon.previous_error(utc))
                    s<<" · previous center error "<<number(*innovation,1)<<" Hz";
                if(entries_[i].beacon.disputed(utc))s<<" · conflicting peaks, reacquiring";
            }
            const double up_error=up*bounds.rate_error_km_s/c/(q*(q-bounds.rate_error_km_s/c));
            s<<'\n'<<predictions_.radius_miles<<" mi · site Doppler RX ±"<<number(std::ceil(guard))<<" Hz";
            if(!plan.receive_only)s<<" · TX ±"<<number(std::ceil(up_error))<<" Hz";
            if(uncertainty.orbit_rate_km_s)
                s<<" · orbit RX ±"<<number(std::ceil(down* *uncertainty.orbit_rate_km_s/c))
                 <<" Hz "<<(uncertainty.source==PassUncertainty::measured?"fit":
                            uncertainty.historical?"historical":"est.");
            else if(!scan&&!simulate&&!m.geostationary())s<<" · orbit RX uncertain";
            if(p.elevation_deg<bounds.elevation_error_deg)s<<" · horizon varies";
            if(survey_hz_)s<<" · pinned "<<number(*survey_hz_)<<" Hz nominal";
            else if(listen&&!beacon&&window_guard>1000)s<<" · sweep "<<number(extra)<<" Hz";
            else if(listen&&!beacon&&extra!=0)s<<" · FT window "<<number(extra)<<" Hz";
            if(channel_&&operation=="track"&&accepted_channel_==channel_&&matrix_radius_hz) {
                matrix_search_=search_bounds(downlink(i)+window.offset_hz,
                                             *matrix_radius_hz,applied_profile,false);
                if(if_tuning) {
                    const auto& band=acquisition.band;
                    matrix_search_=search_bounds(downlink(i)+acquisition.shift_hz,
                                                 band.high,applied_profile,false);
                    s<<"\nIF acquisition "<<number(acquisition.shift_hz+band.low)<<" to "
                     <<number(acquisition.shift_hz+band.high)<<" Hz · prior "
                     <<number(acquisition.shift_hz+band.prior)<<" Hz";
                    s<<" · digital center "<<number(12000.+if_tuning->model_hz-if_tuning->radio_hz)<<" Hz";
                }
                s<<"\nMatrix carrier search ±"<<number(*matrix_radius_hz,2)<<" Hz";
                if(guard>*matrix_radius_hz)s<<" · site error alone may exceed search";
            }
            s<<'\n';
            if(direct_carrier(m)) {
                const auto& e=entries_[i];
                const auto* sim=simulating_&&i<simulated_.references.size()?&simulated_.references[i]:nullptr;
                const auto samples=sim?sim->samples.size():simulate?0:e.recovery.samples().size();
                const auto passes=sim?sim->passes:simulate?0:e.recovery.ready_passes();
                const auto status=sim?sim->result:simulate?ReferenceProgress::collecting:e.fit_result;
                s<<"Beacon · "<<samples<<" samples · "<<passes<<" usable passes";
                if(passes<required)s<<" (need "<<required<<")";
                if(status==ReferenceProgress::rejected)s<<" · fit rejected";
                if(status==ReferenceProgress::retained)s<<" · prior fit kept";
                s<<'\n';
            } else if(plan.receive_only)s<<"No direct CW reference for automatic fitting\n";
            if(listen&&!m.receive_only()&&m.norad!=43700) {
                if(predictions_.radius_miles>5)s<<"FT tracking needs a site within 5 mi\n";
                else if(live&&field(F::satellite_rig).selected!="auto")s<<"FT tracking needs USB dial history\n";
                else s<<"FT tracking · Listen RX only · 3 training + 2 later passes\n";
            }
            if(!plan.receive_only) {
                using K=SatellitePlacementKind;
                if(placement.kind==K::qo100_narrow||placement.kind==K::qo100_wide) {
                    s<<"QO-100 · estimated DATA span "<<number(placement.high_hz-placement.low_hz)
                     <<" Hz · verify emissions within "<<(placement.kind==K::qo100_narrow?500:2700)<<" Hz\n";
                } else if(placement.kind==K::qo100_outside)
                    s<<"Check QO-100 digital segment · estimated DATA span crosses a limit. Auto uses 2400.100 MHz.\n";
                else if(placement.kind==K::thermal_only)
                    s<<"TX needs a shifted cold passband · verify AO-73 uplink trim.\n";
                else if(placement.kind==K::relay_edge)
                    s<<"Estimated DATA span crosses the relay edge · check channel and TX trim.\n";
                else if(placement.kind==K::invalid&&m.geostationary())
                    s<<"Verify QO-100 digital segment and bandwidth · no DATA span estimate.\n";
                else if(placement.kind==K::invalid&&!m.matrix_fm()&&
                        std::max(std::abs(x),std::abs(x+configured.tx_hz))+1200>m.bandwidth_hz/2)
                    s<<"Check offset and occupied bandwidth against the passband.\n";
            }
            if(!plan.receive_only&&field(F::satellite_rig).selected=="manual"&&up>=400e6&&up<470e6&&
               watts_.value_or(0)>35)
                s<<"Check actual output · IC-7100 rated up to 35 W on 430 MHz.\n";
            if(transmitting&&plan.receive_only) {
                release(false);s<<"Survey paused during Matrix TX. Check the radio dials and split.\n";
            } else if(scheduled&&!live_transfer()) {
                s<<(scheduled->broadcast?"Predicted broadcast · simulated destination\n":
                                         "Predicted GEO window · synthetic link\n")
                 <<"Sim midpoint residual "<<number(scheduled->residual_hz,2)<<" Hz";
                if(std::abs(scheduled->residual_hz)>scheduled->link.plan.search.carrier_radius_hz)
                    s<<" · beyond RX search";
                s<<'\n';
                const auto& path=scheduled->fm_path;
                if((m.norad==27607||m.norad==101101)&&path.samples.size()>1) {
                    unsigned missing=0,longest=0,run=0;
                    for(std::size_t j=0;j+1<path.samples.size();++j) {
                        const auto& sample=path.samples[j];
                        const bool renewing=m.norad==101101&&
                            std::fmod(scheduled->start_utc+j*path.interval,60.)<matrix::fm::renewal_seconds;
                        if(renewing||sample.uplink_cn0_db_hz<matrix::fm::capture_cn0_db_hz||!sample.downlink_amplitude) {
                            ++missing;
                            longest=std::max(longest,++run);
                        } else run=0;
                    }
                    if(m.norad==101101) {
                        const auto c=So131Conditions::rotating(scheduled->start_utc,
                            budget.scenario==SpacecraftScenario::stressed);
                        s<<"SO-131 model · "<<drive_text(c.output_watts)<<" PA · "
                         <<drive_text(c.output_watts*1.5*std::pow(10.,-.1*c.loss_db))<<" peak EIRP · "
                         <<number(c.turn_seconds)<<" s rotation\n";
                    }
                    s<<"Simulated whip rotation · TX "
                     <<(budget.automatic_tx_antenna?"vertical":"directional")<<" · RX "
                     <<(budget.automatic_rx_antenna?"vertical":"directional")<<"\n"
                     <<"Relay loss "<<number(missing*path.interval,1)<<" s · longest gap "
                     <<number(longest*path.interval,1)<<" s · RX fades additional\n";
                }
            } else if(simulate&&simulation_) {
                s<<"Synthetic receive audio · no radio I/O\n";
                if(m.norad==24278&&listen&&field(F::satellite_target).selected!="auto")
                    s<<"FO-29 · historical FT4/FT8 test only.\n";
            } else if(!m.matrix_receive_only()&&!budget.health.relay) {
                link_summary_=std::string(m.name)+" · simulated "+service_description(budget.health.service);
            } else if(controlled&&(!civ_dial_hz(physical_rx)||(!plan.receive_only&&!matrix_dials.supported))) {
                release();channel_.reset();watts_.reset();
                s<<"Dial cannot be encoded for CI-V · check converter LOs and Apply radio.\n";
            } else if(power_unavailable) {
                release();
            } else if(live&&channel_&&accepted_channel_!=channel_) {
                release();s<<"Automatic tuning paused until Matrix accepts this channel and budget.\n";
            } else if(!preview&&live&&field(F::satellite_rig).selected=="auto"&&device_.empty()) {
                release();
                if(!usb_)s<<"Enter the IC-7100 USB serial port and Apply, or select Manual dials.\n";
            } else if(!preview&&live) {
                start_monitor();
                const auto at=[&](double t) {
                    if(local_rx) {
                        const auto [orbit,fit]=passive_.reception(predictions_,orbits_.at(m.norad),t);
                        return adjusted_position(orbit,t,station,fit);
                    }
                    return tracked?adjusted_position(orbits_.at(m.norad),t,station,*local):position(i,t);
                };
                const auto before=at(rx_utc-.5),after=at(rx_utc+.5);
                const double slope=before&&after?-down*(after->range_rate_km_s-before->range_rate_km_s)/c:0;
                if(controlled)radio_was_set_=true;
                if_split_.reset();
                if(if_tuning) {
                    // A single receive VFO cannot authorize PTT. Preserve the
                    // separate AF plan for fresh split verification at launch.
                    if_split_=IfSplit{i,plan,slope};
                    plan=RigPlan{if_tuning->radio_hz,0,false,true,{},RigProfile::tunnel_if};
                    plan.if_band=acquisition.band;
                    matrix_dial=if_tuning->model_hz;
                }
                monitor_->tune(i,plan,scan?scan_slope_:0,controlled,scan?0:slope,device_,
                               !scan&&beacon&&direct_carrier(m)?m.beacon_hz*q-rx_lo+bias.value_or(0.):0.,utc,
                               controlled?matrix_dial:std::nullopt);
                s<<monitor_->status()<<'\n';
                if(controlled_track)if(auto meters=monitor_->meter_status();!meters.empty())
                    s<<meters<<'\n';
                if(controlled_track&&!plan.receive_only) {
                    if(m.matrix_fm_audio())s<<"FM-D · CI-V PTT for messages · supervise the radio\n";
                    else if(ptt.selected=="auto")
                        s<<"Auto · CI-V for messages, manual PTT for noise · supervise the radio\n";
                    else if(ptt.selected=="civ")
                        s<<"CI-V PTT on Transmit, scheduled TX or noise · supervise the radio\n";
                    else s<<"Manual PTT · press only when prompted, release at playback end\n";
                }
            } else {
                release();
                s<<(preview?"Map only · no radio commands":"Simulation · select Live audio to tune")<<'\n';
            }
            if(auto it=applied.find(m.norad);it!=applied.end()) {
                const auto& a=it->second;
                s<<(a.current(utc)?"Local":"Expired")<<" phase correction "
                    <<number(a.shift_seconds+a.rate*(utc-a.reference_utc),2)<<" s · frequency bias excluded\n";
            }
            if(m.norad==7530&&sunlight_fraction(p,utc)==0)s<<"Predicted full eclipse · no solar power.\n";
            if(m.norad==39444&&!ao73_thermal_eligible(orbits_.at(m.norad),utc,correction(m.norad,utc)))
                s<<"AO-73 cold · deep eclipse or warming · Auto TX unavailable.\n";
            s<<m.advisory;
        } else {
            release();
            s<<clock_text(utc)<<"   ";
            if(!predictions_.site)s<<"Open Full Map and Coordinates to enter station coordinates and apply.";
            else if(geo_only()&&field(F::satellite_target).selected=="auto")s<<"Select a GEO target for an attended contact.";
            else if(geo_only())s<<"No current GEO path. Check elevation (5° minimum) and station setup.";
            else if(operation=="track"&&field(F::satellite_target).selected=="auto"&&!transfer_) {
                // Auto can be waiting below the horizon while the scheduler
                // already has a useful future pass. Report geometry only.
                forecast(utc);
                const Pass* next=nullptr;
                std::string_view name;
                unsigned enabled_in_band=0;
                for(std::size_t i=0;i<entries_.size();++i) {
                    const auto& m=catalog()[i];
                    if(!eligible(i)||m.matrix_receive_only()||!satellite_in_bands(m,bands()))continue;
                    ++enabled_in_band;
                    for(const auto& pass:forecasts_.at(m.norad).local) {
                        if(pass.start_utc<=utc)continue;
                        if(!next||pass.start_utc<next->start_utc) {next=&pass;name=m.name;}
                        break;
                    }
                }
                s<<"Track Matrix · waiting for a pass.";
                if(next)s<<"\nNext local 5° crossing · "<<name<<" · "<<timestamp(next->start_utc)
                         <<"\nPeak "<<number(next->peak_elevation_deg,1)<<"° · geometry only";
                else if(!enabled_in_band)
                    s<<" No enabled Matrix relay is in the selected frequency range. Enable a relay or change Bands.";
                else if(field(F::satellite_rig).selected=="auto"&&needs_converter_)
                    s<<" CI-V cannot represent an eligible dial with these converter LO settings. Check Apply radio or select Manual dials.";
                else if(future_elements)
                    s<<" No local 5° pass found. At least one enabled in-band prediction has an epoch in the future. Verify UTC and refresh satellite predictions.";
                else if(stale)
                    s<<" No local 5° pass found. At least one enabled in-band prediction is over seven days old. Refresh satellite predictions and verify UTC.";
                else
                    s<<" No local 5° pass in the seven-day forecast. Check UTC, station coordinates and refreshed satellite predictions.";
            }
            else if(operation=="track"&&field(F::satellite_target).selected!="ao7-pair"&&!transfer_) {
                const auto selected=scale_index();
                const auto* mode=selected?&catalog()[*selected]:nullptr;
                s<<"Track Matrix · ";
                if(mode)s<<mode->name;
                else s<<"selected target";
                s<<" has no current local path.";
                if(!mode)s<<" Select an enabled target.";
                else if(!entries_[*selected].enabled)
                    s<<" This target is disabled. Enable it or select another relay.";
                else if(!satellite_in_bands(*mode,bands()))
                    s<<" It is outside the selected frequency range. Change Bands or select another relay.";
                else if(field(F::satellite_rig).selected=="auto"&&needs_converter_)
                    s<<" CI-V cannot represent the required dial with these converter LO settings. Check Apply radio or select Manual dials.";
                else {
                    forecast(utc);
                    const auto& passes=forecasts_.at(mode->norad).local;
                    const auto next=std::ranges::find_if(passes,[&](const Pass& pass){return pass.start_utc>utc;});
                    const double age=utc-orbits_.at(mode->norad).epoch_utc();
                    if(age<0||age>7*day)
                        s<<" Its orbital elements are "<<(age<0?"from the future":"over seven days old")
                         <<". Refresh satellite predictions and verify UTC.";
                    if(next!=passes.end())
                        s<<"\nNext local 5° crossing · "<<timestamp(next->start_utc)
                         <<"\nPeak "<<number(next->peak_elevation_deg,1)<<"° · geometry only";
                    else
                        s<<" No local 5° pass in the seven-day forecast. Check UTC, station coordinates and refreshed satellite predictions.";
                }
            }
            else s<<"No eligible pass. Select a target or search beyond predicted visibility.";
            if(!simulate&&predictions_.site&&field(F::satellite_rig).selected=="manual") {
                s<<"\nTX courtesy ";
                if(automatic_courtesy()) {
                    const auto affected=exposure({},0.,station,predictions_.radius_miles,utc);
                    s<<"Auto · "<<(affected?"20%":"100%")<<" · manual TX frequency unknown";
                    if(affected)s<<" · "<<catalog()[affected->index].name<<" possible";
                } else s<<static_cast<unsigned>(manual_courtesy())<<"%";
            }
        }
        if(!simulate)s<<passive_.export_summary(predictions_,utc);
        if(!simulate&&usb_) {
            if(*usb_) {
                s<<"\nIC-7100 · "<<usb_->port<<" · RX/TX "<<usb_->pcm;
                if(monitoring_)if(auto level=monitor_->usb_mod_level())
                    s<<"\nDATA MOD USB · USB MOD "<<*level<<"/255";
                s<<(usb_mixer_.muted?"\nPlayback muted · ":"\nPlayback · ")<<(usb_mixer_.description.empty()?"mixer level unavailable":usb_mixer_.description);
                if(drive_) {
                    std::lock_guard lock(drive_->mutex);
                    s<<"\nTX USB playback · "<<drive_->observation.playback.description
                     <<" · "<<drive_->observation.reference;
                } else if(!drive_notice_.empty())s<<'\n'<<drive_notice_;
            }
            else s<<'\n'<<usb_->error;
        }
        if(!simulate&&!last_tx_notice_.empty())s<<'\n'<<last_tx_notice_;
        if(!simulate&&!tx_log_notice_.empty())s<<'\n'<<tx_log_notice_;
        if(!simulate)s<<"\nStation · "<<station_time(station,utc);
        if(simulate&&predictions_.site&&!reception_)s<<"\nSimulation destination · "<<reception_label()<<" (full map)";
        s<<"\nSignals can match multiple satellites. Verify mode, permissions and actual tuning.";
        field(F::satellite_status).text=channel_summary(placement)+s.str();
        if(field(F::satellite_relay_status).visible)update_relay_model(utc);
        if(visible&&(dirty_||utc<last_map_||std::floor(utc)!=std::floor(last_map_)))refresh_map(utc);
        // A stalled simulation still has an independent orbit viewer.
        else if(visible&&!history_.empty()&&timeline_.advance())render_cursor();
        dirty_=false;
    } catch(const std::exception& e) {
        release();channel_.reset();matrix_search_.reset();dirty_=false;field(F::satellite_status).text=e.what();
    }
    return true;
}
}
