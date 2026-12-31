#include "satellite_panel.hpp"
#include "datapump/station_clock.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "../satellite_views.hpp"
#include "ft_calibration_quality.hpp"
#include "ft_region.hpp"
#include "ft_scan.hpp"
#include "../satellite_power.hpp"
#include "../satellite_locations.hpp"
#include "../satellite_ft.hpp"
#include "../satellite_ft_activity.hpp"
#include "../satellite_clock_evidence.hpp"
#include "datapump/satellite/station_time.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/legacy/clock_pair.hpp"
#include "datapump/satellite/ao73.hpp"
#include "datapump/satellite/if_acquisition.hpp"
#include "datapump/satellite/beacon_acquisition.hpp"
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/downlink.hpp"
#include "datapump/satellite/simulation.hpp"
#include "datapump/satellite/geoid.hpp"
#include "datapump/satellite/frequency_reference.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/qo100_bandplan.hpp"
#include "datapump/satellite/recovery.hpp"
#include "datapump/satellite/region.hpp"
#include "datapump/satellite/terrain.hpp"
#include "datapump/satellite/uplink.hpp"
#include "datapump/tunnel/mission.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <chrono>
#include <mutex>
#include <stdexcept>

namespace datapump::gui::legacy_ui {
using namespace satellite;
using F=ui::Field;
namespace {
using Profile=legacy::Mode;
std::string fixed(double value,int digits=0) {
    char s[64];
    const auto [end,ec]=std::to_chars(s,s+sizeof s,value,std::chars_format::fixed,digits);
    return ec==std::errc{}?std::string(s,end):"?";
}
std::string mhz(double value) {return fixed(value*1e-6,6);}
std::string release_note(RadioRelease result) {
    switch(result) {
    case RadioRelease::no_session:return "No radio session to restore";
    case RadioRelease::restored:return "Radio settings restored";
    case RadioRelease::released:return "USB control released · settings not restored";
    case RadioRelease::unknown:break;
    }
    return "Radio state unknown · check radio settings and PTT";
}
std::string raw(std::optional<unsigned> level) {
    return level?std::to_string(*level)+"/255":"unavailable";
}
std::string playback_level(const matrix_ui::Ic7100Playback& mixer) {
    return std::string(mixer.muted?"Muted · ":"")+(mixer.description.empty()?"mixer unavailable":mixer.description);
}
std::optional<double> parse(std::string_view s,double limit) {
    if(s.starts_with('+'))s.remove_prefix(1);
    double v=0;
    const auto [end,ec]=std::from_chars(s.data(),s.data()+s.size(),v);
    if(ec!=std::errc{}||end!=s.data()+s.size()||!std::isfinite(v)||std::abs(v)>limit)return {};
    return v;
}
bool voice(std::string_view op) {return op=="voice"||op=="ssb"||op=="fm"||op=="so50-tone";}
// Legacy's virtual dial is the lower edge of USB audio. Keep the operator's
// selected channel first, with adjacent, overlapping 8 kHz decoder inputs.
// The 400–3400 Hz interiors tile continuously even at the filter shoulders.
std::vector<int> if_offsets(const RigPlan& p,bool probe) {
    if(!p.legacy_if_hz)return {};
    std::vector<int> offsets{0};
    if(probe) {
        // The narrowest center detector accepts 700–2300 Hz. Fill
        // the gaps between browser channels for numeric evidence.
        const auto radius=(p.if_band.high-p.if_band.low)*.5;
        constexpr int step=audio::IfSlice::probe_step;
        for(int hz=step;hz-step<radius;hz+=step) {
            offsets.push_back(-hz);
            offsets.push_back(hz);
        }
        return offsets;
    }
    for(int hz=-12000;hz<=15000;hz+=audio::IfSlice::browser_step)
        if(hz&&hz+3400>p.if_band.low-p.if_band.half_span&&
               hz+400<p.if_band.high+p.if_band.half_span)offsets.push_back(hz);
    return offsets;
}
// Keep the scale and the physical dials in the same spacecraft frame.
// Tuning an audio carrier in the waterfall moves the indicated signal
// and the reciprocal uplink, while the nominal receive dial stays put.
struct LinearChannel {
    double down,audio;
    const legacy::Frequency* preset;
};
LinearChannel linear_channel(const Mode& m,std::string_view op,const legacy::Config& config) {
    const bool mic=voice(op);
    const auto* preset=op=="ft8"||op=="ft4"?satellite_ft_preset(m,config.mode):nullptr;
    const double audio=mic?1500.:config.carrier_hz;
    const double reference=!mic&&config.mode==Profile::morse?700.:1500.;
    // The QO-100 envelope midpoint is the BPSK beacon. Use a separate
    // starting channel for each operation, even at explicit offset zero.
    const double center=m.geostationary()?
        (mic?10489700000.:config.mode==Profile::morse?10489520000.:10489600000.):m.downlink_hz;
    const double dial=preset?double(preset->dial_hz):center-reference;
    return {dial+audio,audio,preset};
}
std::optional<std::size_t> preset_target(const legacy::Frequency& entry) {
    if(!entry.profile||!entry.satellite_norad)return {};
    for(std::size_t i=0;i<catalog().size();++i) {
        const auto& m=catalog()[i];
        if(m.norad!=entry.satellite_norad)continue;
        const auto* preset=satellite_ft_preset(m,*entry.profile);
        if(preset&&entry.dial_hz==preset->dial_hz&&entry.audio_hz==preset->audio_hz)return i;
    }
    return {};
}
bool compatible(const Mode& m,std::string_view op) {
    if(op=="so50-tone")return m.norad==27607&&m.fm_only;
    if(op=="beacon")return m.selected_beacon_hz()>0;
    if(op=="maintain")return !m.geostationary();
    if(m.beacon_only)return false;
    // Legacy can transmit only on the two conventional FM voice repeaters.
    // SO-131 is represented as an FM repeater in the shared catalog for
    // Matrix's experimental path, but its non-regenerative FSK/SSB modes do
    // not have a Legacy voice uplink plan.
    if(m.fm_only)return (m.norad==101101||m.norad==25544||m.norad==27607)&&
        (op=="voice"||op=="fm");
    if(op=="ft8"||op=="ft4")return satellite_ft_preset(m,op=="ft8"?Profile::ft8:Profile::ft4);
    return op=="voice"||op=="ssb"||op=="data";
}
std::string notes(const Mode& m) {
    if(m.norad==27607)return "SO-50 · 145.850 MHz, 67 Hz. Manual 2 s at 74.4 Hz arms the 10-minute timer. Try +5 kHz RX if the signal steps up.";
    if(m.norad==25544)return "ISS · 145.990 MHz uplink, 67 Hz. Check ARISS mode and crew operations before calling.";
    if(m.norad==101101)return "SO-131 / UNNE-1B · Legacy monitor only; Matrix handles its experimental SSB/FSK path.";
    return std::string(m.advisory);
}
bool on_receive_shoulder(const Mode& m,double hz) {
    const auto channel=satellite_scale_at(m,hz,{.wide_if=true});
    return channel&&channel->mark==ScaleMark::receive;
}
// The downlink displacement drives the uplink until a split is selected.
// Apply receiver calibration only on the RX branch of the radio plan.
double channel_offset(const Mode& m,std::string_view op,std::optional<double> manual) {
    return manual.value_or(op=="ft4"||op=="ft8"?satellite_ft_offset_hz(m):0.);
}
double paired_uplink(const Mode& m,double downlink_hz) {
    const double delta=downlink_hz-m.downlink_hz;
    if(m.receive_only()||m.geostationary()||std::abs(delta)>m.bandwidth_hz/2)return 0.;
    return m.uplink_hz+(m.inverting?-delta:delta);
}
double receive_offset(const Mode& m,std::string_view op,std::optional<double> manual,
                      FrequencyTrim trim) {
    const double reference=!manual&&m.norad==44909&&!virtual_radio::active()?rs44_reference_rx_trim_hz:0.;
    if(op=="beacon") {
        if(!manual&&m.beacon_only&&trim.rx_hz)return *trim.rx_hz;
        return manual.value_or(reference);
    }
    return channel_offset(m,op,manual)+trim.rx_hz.value_or(reference);
}
std::string power_target(double watts,double dial) {
    // Below the first hardware step the operator declares the effective
    // station output. The transceiver itself is still commanded to 1%.
    if(watts<ic7100_power_scale_watts(dial)/100.) {
        const auto level=watts<.001?fixed(watts*1e6)+" µW":fixed(watts*1e3)+" mW";
        return level+" declared · RF 1%";
    }
    return fixed(watts,2)+" W target · RF "+std::to_string(ic7100_power_percent(dial,watts))+"%";
}
void sync_power_menu(ui::FieldState& field,const Mode* target,bool previous_geo,std::string& leo_selection) {
    const bool geo=target&&target->geostationary();
    field.options=ui::satellite_power_options(geo);
    if(geo&&!previous_geo) {
        leo_selection=field.selected;
        field.selected=ui::satellite_geo_power_id;
    }
    if(!geo&&previous_geo)field.selected=leo_selection;
    const bool available=std::ranges::any_of(field.options,[&](const auto& option) {
        return option.enabled&&option.id==field.selected;
    });
    if(!available)
        field.selected=geo?ui::satellite_geo_power_id:ui::satellite_auto_power_id;
    if(!geo)leo_selection=field.selected;
}

RigPlan park() {return {440000000,0,false,true,{},RigProfile::quiet,2541};}
}

std::optional<RigPlan> radio_plan(const Mode& m,const Position& p,std::string_view op,
        const legacy::Config& config,std::optional<double> manual,TxPower power,double tx_gain_dbi,
        FrequencyTrim trim,std::optional<double> utc,GeoConverters geo,bool operator_audio,bool receive_shoulder,
        std::optional<double> pinned_uplink_hz) {
    (void)tx_gain_dbi; // Antenna gain remains link information, never a TX guard.
    if(!m.geostationary())geo={};
    else if(m.norad!=43700||!(geo.rx_lo_hz>0))return {};
    if((trim.rx_hz&&!std::isfinite(*trim.rx_hz))||!std::isfinite(trim.tx_hz))return {};
    if(pinned_uplink_hz&&(!std::isfinite(*pinned_uplink_hz)||m.receive_only()||m.geostationary()||
       op=="beacon"||op=="maintain"||(*pinned_uplink_hz&&std::abs(*pinned_uplink_hz-m.uplink_hz)>m.bandwidth_hz/2)))return {};
    // Preserve the nominal pairing independently of a receive calibration.
    const double offset=receive_offset(m,op,manual,trim);
    if(!compatible(m,op)||!std::isfinite(p.range_rate_km_s)||std::abs(p.range_rate_km_s)>15||
       !std::isfinite(offset))return {};
    const double q=1-p.range_rate_km_s/299792.458;
    if(receive_shoulder) {
        // An IF acquisition extension is a place to listen, never evidence of
        // additional uplink bandwidth. Revalidate the uncalibrated needle
        // separately from a pinned linear uplink.
        if(!manual||op=="maintain"||op=="so50-tone")return {};
        auto [nominal,pitch,preset]=linear_channel(m,op,config);
        if(m.fm_only)nominal=m.downlink_hz;
        if(op=="beacon") {nominal=m.selected_beacon_hz();pitch=700.;}
        if(!on_receive_shoulder(m,nominal+*manual))return {};
        if(!pinned_uplink_hz.value_or(0.)) {
            const double rx=(nominal+offset)*q-pitch-geo.rx_lo_hz;
            if(!civ_dial_hz(rx))return {};
            RigPlan listen{rx,0,false,true};
            listen.wide_rx=op=="ft4"||op=="ft8";
            return listen;
        }
    }
    if(op=="beacon") {
        // The alternating TO-108 carriers are separate telemetry frequencies.
        // A numeric offset deliberately holds a primary-based manual search.
        const double reference=!manual&&utc&&std::isfinite(*utc)?follow_beacon_hz(m,*utc):m.selected_beacon_hz();
        // Center telemetry in the available USB bandwidth. The 4k8
        // TO-108 channel can be surveyed here, not decoded in full.
        const bool telemetry=m.norad==39444||m.norad==43803||
            (m.norad==44881&&std::abs(reference+offset-m.auxiliary_beacon_hz)<5000);
        RigPlan plan{(reference+offset)*q-(telemetry?1550.:700.)-geo.rx_lo_hz,0,false,true};
        if(!civ_dial_hz(plan.rx_dial_hz))return {};
        plan.wide_rx=telemetry;
        return plan;
    }
    if(!power.automatic()&&(!std::isfinite(power.watts)||power.watts<=0))return {};
    if(!std::isfinite(power.scale)||power.scale<=0||power.scale>4)return {};
    if(m.fm_only) {
        // ARISS cross-band voice and SO-50. Their access tones are TX only.
        // SO-131 is monitor-only here: its Matrix-specific SSB/FSK operation
        // must never be inferred from the shared catalog's nonzero uplink.
        if(op=="maintain")
            return RigPlan{(m.downlink_hz+offset)*q,0,false,true,{},RigProfile::fm_voice};
        const double up=m.norad==25544?145990000.:m.norad==27607?145850000.:0.;
        if(std::abs(offset)>5000)return {};
        if(!up) {
            if(m.norad!=101101)return {};
            return RigPlan{(m.downlink_hz+offset)*q,0,false,true,{},RigProfile::fm_voice};
        }
        const double requested=power_watts(power,up/q,p.elevation_deg,PowerRamp::flat50);
        const double watts=ic7100_planned_watts(up/q,requested,power);
        if(!(watts>0))return {};
        return RigPlan{(m.downlink_hz+offset)*q,up/q,false,false,watts,RigProfile::fm_voice,
                       op=="so50-tone"&&!operator_audio?744u:670u};
    }
    // A borrowed split keeps the operator's paired frequencies (including
    // the 1500 Hz voice reference) but takes audio from USB, never the mic.
    // Its caller cannot claim an exemption based on Legacy's Morse profile.
    const bool mic=voice(op)&&!operator_audio;
    if((op=="ft8"&&config.mode!=Profile::ft8)||(op=="ft4"&&config.mode!=Profile::ft4))return {};
    const auto [nominal,audio,preset]=linear_channel(m,op,config);
    const double down=nominal+offset;
    const double pair_delta=nominal+channel_offset(m,op,manual)-m.downlink_hz;
    if(!std::isfinite(pair_delta)||(!receive_shoulder&&std::abs(pair_delta)>m.bandwidth_hz/2))return {};
    const double rx=down*q-audio-geo.rx_lo_hz;
    if(!civ_dial_hz(rx))return {};
    // FT survey searches can reach the edge of the ordinary SSB-D filter.
    // Request the wider receive filter even when the paired uplink is not
    // available. This changes RX only, independently of the FT dial.
    const bool ft_search=op=="ft4"||op=="ft8";
    RigPlan listen{rx,0,false,true,{},mic?RigProfile::ssb_voice:RigProfile::data};
    listen.wide_rx=ft_search;
    if((preset&&preset->receive_only)||pinned_uplink_hz==0.)return listen;
    // The IC-7100 panel supports QO-100 reception only. Keep its configured
    // receive converter path, but never construct a GEO uplink plan.
    if(m.geostationary())return listen;
    const double up_delta=(pinned_uplink_hz?*pinned_uplink_hz-m.uplink_hz:
                           m.inverting?-pair_delta:pair_delta)+trim.tx_hz;
    if(up_delta < -m.bandwidth_hz/2||up_delta > m.bandwidth_hz/2+cold_uplink_shift_hz(m.norad)) {
        // A bad TX calibration must leave the acquired receive window
        // intact, without preparing an uplink outside this transponder.
        if(trim.tx_hz!=0||trim.rx_hz)
            return listen;
        return {};
    }
    const double up=m.uplink_hz+up_delta;
    RigPlan result{rx,up/q+(m.inverting?audio:-audio)-geo.tx_lo_hz,m.inverting,false,{},
                   mic?RigProfile::ssb_voice:RigProfile::data};
    result.wide_rx=ft_search;
    if(!civ_dial_hz(result.tx_dial_hz))return listen;
    // Use the same nominal, full-drive RF policy as Matrix. Legacy modes
    // retain their native envelopes and have no scheduled peer link budget.
    const double requested=power_watts(power,up/q,p.elevation_deg,PowerRamp::legacy);
    const double watts=ic7100_planned_watts(result.tx_dial_hz,requested,power);
    if(mic&&watts<=0&&!m.geostationary())return {}; // Never invite microphone PTT on a simplex downlink.
    if(watts>0&&(m.norad!=24278||mic||(!operator_audio&&config.mode==Profile::morse))) {
        result.tx_power_watts=watts;
        // Auto linear power follows the current pass elevation while keyed.
        // The rig monitor independently verifies ownership before applying
        // any live RF power step.
        result.track_tx_power=power.automatic()&&!mic&&!operator_audio&&
                              result.profile==RigProfile::data;
    }
    else {result.receive_only=true;result.tx_dial_hz=0;}
    return result;
}

std::optional<FtUplink> ft_uplink(const Orbit& orbit,Site site,Adjustment fit,
        const RigPlan& nominal,const legacy::Config& config,double audio_utc,double tx_lo_hz) {
    if(!legacy::is_ft(config.mode)||nominal.profile!=RigProfile::data||nominal.receive_only||
       !nominal.tx_power_watts||!std::isfinite(audio_utc)||!civ_dial_hz(nominal.tx_dial_hz)||
       !std::isfinite(config.carrier_hz)||!std::isfinite(tx_lo_hz)||tx_lo_hz<0||
       (orbit.norad()==43700)!=(tx_lo_hz>0))return {};
    // Hold one integer TX dial. The selected tone is fixed in spacecraft
    // coordinates, even when it came from a low or high waterfall cursor.
    const double sign=nominal.tx_lsb?-1.:1.;
    const double target=nominal.tx_dial_hz+sign*config.carrier_hz+tx_lo_hz;
    const auto samples=legacy::ftx_waveform_samples(config.mode);
    const auto intervals=samples/(legacy::sample_rate/25); // 40 ms, divides both FT waveforms
    const double duration=double(samples)/legacy::sample_rate;
    if(fit!=Adjustment{}&&(!fit.current(audio_utc)||!fit.current(audio_utc+duration)))return {};
    FtUplink result{};
    result.tone_hz.reserve(intervals+1);
    for(std::size_t i=0;i<=intervals;++i) {
        const auto p=adjusted_position(orbit,audio_utc+duration*i/intervals,site,fit);
        if(!p||!std::isfinite(p->range_rate_km_s)||std::abs(p->range_rate_km_s)>15)return {};
        result.tone_hz.push_back(target/(1-p->range_rate_km_s/299792.458)-tx_lo_hz);
    }
    // Center the entire occupied signal in a conservative SSB audio
    // interval. In LSB the tone-zero audio must fall as the RF rises.
    const auto [lo,hi]=std::ranges::minmax(result.tone_hz);
    const double width=legacy::upper_edge_hz(config)-config.carrier_hz;
    result.dial_hz=std::round(.5*(lo+hi)-sign*(1500.-width*.5));
    if(!civ_dial_hz(result.dial_hz)||
       ic7100_power_group(result.dial_hz)!=ic7100_power_group(nominal.tx_dial_hz))return {};
    for(auto& rf:result.tone_hz) {
        rf=sign*(rf-result.dial_hz);
        if(!(rf>=400&&rf+width<=2600))return {};
    }
    return result;
}

// The playback worker may be waiting for a UTC slot. Losing the pass,
// changing devices, a suspended GUI or a clock step must not turn that
// immediate send into a later transmission.
struct SatellitePanel::LivePass {
    explicit LivePass(const Monitor& radio):connection(radio.connection_epoch()) {}
    static double now() {
        return virtual_radio::utc_now();
    }
    const std::uint64_t connection;
    std::atomic<double> last{now()};
    std::atomic<bool> valid{true};
    // These observations belong to the playback worker alone, from its
    // preflight to the end of the same physical send.
    matrix_ui::Ic7100Playback playback;
    matrix_ui::Ic7100PcmLease mixer_lease;
    std::optional<unsigned> usb_mod;
    // Set by the GUI before publishing the session. Polling still checks
    // the pass and the USB connection during a fixed-dial transmission.
    std::optional<RigPlan> fixed_split;
    std::string tracking;
    bool keyed=false;
    bool current(const Monitor& radio) const {
        return valid.load()&&connection==radio.connection_epoch()&&std::abs(now()-last.load())<3;
    }
    void refresh(const Monitor& radio) {
        if(current(radio))last.store(now());
        else valid.store(false);
    }
};
// A different USB device, new tuning window, or failed preflight must not
// turn a previous reading into a claim about the current radio output.
struct SatellitePanel::TxHistory {
    std::mutex mutex;
    std::string detail,serial;
    std::optional<std::size_t> zero_po_target;
};
SatellitePanel::SatellitePanel(std::span<ui::FieldState> fields,matrix_ui::SatelliteHardware hardware)
    :fields_(fields),hardware_(std::move(hardware)),history_(std::make_shared<TxHistory>()) {
    auto& op=f(F::legacy_sat_operation);
    op.options={{"voice","Voice · FM / SSB"},{"fm","FM voice"},{"ssb","SSB voice"},
        {"data","Morse / data"},{"ft8","FT8 search"},{"ft4","FT4 search"},{"beacon","Beacon · RX only"},
        {"maintain","Maintain predictions · RX only"},
        {"so50-tone","SO-50 · arm tone 74.4 Hz"}};
    op.selected="voice";
    auto& target=f(F::legacy_sat_target);
    target.options={{"auto","Auto · visible passes"}};
    for(std::size_t i=0;i<catalog().size();++i)
        target.options.push_back({std::to_string(i),std::string(catalog()[i].name)});
    target.selected="auto";
    auto& orbit=f(F::legacy_sat_orbit);
    orbit.options={{"leo","LEO"},{"geo","GEO"}};
    orbit.selected="leo";
    initialize_site_radius(f(F::legacy_sat_radius));
    auto& scope=f(F::legacy_sat_pass_scope);
    scope.options={{"all","All passes"},{"radio","Match radio"}};
    scope.selected="all";
    show_offset();
    auto& el=f(F::legacy_sat_minimum);
    for(auto s:{"-5","0","5","10","20","30","45"})el.options.push_back({s,std::string(s)+"°"});
    el.selected="5";
    auto& power=f(F::legacy_sat_power);
    power.options=ui::satellite_power_options(false);
    power.selected=ui::satellite_auto_power_id;
    auto& monitor=f(F::legacy_sat_qo_monitor);
    monitor.options={{"rx","RX only"},{"duplex","Full duplex"}};
    monitor.selected="rx";
    auto& gain=f(F::legacy_sat_gain);
    auto& trim_target=f(F::legacy_sat_trim_target);
    for(std::size_t i=0;i<catalog().size();++i) {
        trim_target.options.push_back({std::to_string(i),std::string(catalog()[i].name)});
        if(catalog()[i].norad==43803)trim_target.selected=std::to_string(i);
    }
    show_trim(std::stoul(trim_target.selected));
    gain.options=ui::satellite_gain_options();
    gain.selected="0";
    auto& projection=f(F::legacy_sat_projection);
    projection.options=ui::satellite_projections();
    projection.selected="flat";
    ui::satellite_rotation_choices(f(F::legacy_sat_rotation),projection.selected);
    f(F::legacy_sat_history).scroll=map_time_.scroll();
    hardware_.use_local_defaults();
    setup_visibility();
}

void SatellitePanel::set_automatic_file_saving(bool enabled) {
    if(virtual_radio::active())enabled=false;
    if(automatic_file_saving_==enabled)return;
    automatic_file_saving_=enabled;
    save_validated_learning();
}

void SatellitePanel::save_validated_learning() {
    if(virtual_radio::active())return;
    if(!automatic_file_saving_||!baseline_valid_||predictions_.validations.empty())return;
    try {
        const double utc=virtual_radio::utc_now();
        const auto path=save_validated_prediction_learning(prediction_directory(),predictions_,baseline_,utc);
        survey_.persisted_phases(baseline_);
        if(!path.empty())error_="Validated satellite prediction saved · "+path.filename().string();
    } catch(const std::exception& e) {
        error_=std::string("Automatic prediction save failed · ")+e.what();
    }
}

GeoConverters SatellitePanel::station_converters() const {
    auto converters=geo_;
    if(!converters.tx_gain_db)converters.tx_gain_db=std::stod(f(F::legacy_sat_gain).selected);
    return converters;
}
bool SatellitePanel::geo_selected() const {
    const auto& target=f(F::legacy_sat_target).selected;
    return target!="auto"&&catalog()[std::stoul(target)].geostationary();
}
void SatellitePanel::setup_visibility() {
    f(F::legacy_sat_list).visible=tab_==ui::Command::legacy_sat_satellites;
    f(F::legacy_sat_passes).visible=tab_==ui::Command::legacy_sat_passes;
    f(F::legacy_sat_pass_scope).visible=!screensaver_&&tab_==ui::Command::legacy_sat_passes;
    for(auto id:{F::legacy_sat_latitude,F::legacy_sat_longitude,F::legacy_sat_port,
                  F::legacy_sat_minimum,F::legacy_sat_trim_target,
                  F::legacy_sat_rx_trim,F::legacy_sat_tx_trim,
                  F::legacy_sat_detail})f(id).visible=setup();
    const bool geo=geo_selected();
    for(auto id:{F::legacy_sat_qo_rx_lo,F::legacy_sat_qo_tx_lo,F::legacy_sat_qo_gain,
                 F::legacy_sat_qo_monitor})f(id).visible=setup()&&geo;
    if(!geo||!visible_) {
        f(F::legacy_sat_qo_monitor).selected="rx";
        geo_.monitor=false;
    }
}
void SatellitePanel::show_trim(std::size_t i) {
    if(i>=catalog().size())return;
    const auto trim=trims_.get(catalog()[i]);
    f(F::legacy_sat_rx_trim).text=trim.rx_hz?fixed(*trim.rx_hz,1):"Auto";
    f(F::legacy_sat_tx_trim).text=fixed(trim.tx_hz,1);
    f(F::legacy_sat_tx_trim).enabled=!catalog()[i].receive_only();
}
void SatellitePanel::show_tab(ui::Command tab) {
    if(screensaver_)return;
    if(!visible_||tab==tab_||tab<ui::Command::legacy_sat_satellites||tab>ui::Command::legacy_sat_setup)return;
    tab_=tab;
    if(setup())next_usb_=0;
    setup_visibility();
    if(map_now_&&map_.fresh(map_.revision()))update_passes();
}
bool SatellitePanel::map_click(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool right,bool expanded) {
    if(screensaver_) {
        if(!visible_||right||!map_.fresh(revision)||x>=w||y>=h||w>16384||h>16384)return false;
        const auto target=map_.target(x,y,w,h,expanded);
        if(!target)return false;
        const auto chosen=(pass_focus_?pass_focus_:map_selected_)==target?"auto":std::to_string(*target);
        return select(F::legacy_sat_list,chosen);
    }
    if(!visible_||map_time_.selection()||dirty_||!f(F::legacy_sat_target).enabled||!map_.fresh(revision)||
       x>=w||y>=h||w>16384||h>16384)return false;
    if(right) {
        const auto point=map_.location(x,y,w,h,expanded);
        if(!point)return false;
        location_edited_=true;
        f(F::legacy_sat_latitude).text=fixed(point->latitude_deg,6);
        f(F::legacy_sat_longitude).text=fixed(point->longitude_deg,6);
        apply();
        return true;
    }
    const auto target=map_.target(x,y,w,h,expanded);
    if(!target)return false;
    const bool deselect=f(F::legacy_sat_target).selected==std::to_string(*target);
    const auto chosen=deselect?std::string("auto"):std::to_string(*target);
    const auto changed=select(F::legacy_sat_target,chosen);
    if(changed)suppressed_map_selection_=deselect?target:std::nullopt;
    return changed;
}

void SatellitePanel::reload() {
    survey_.reset();
    forecast_.reset();
    if(pass_focus_)map_time_.follow();
    pass_focus_.reset();
    f(F::legacy_sat_passes).records.clear();
    f(F::legacy_sat_passes).selected.clear();
    auto old=std::move(predictions_);
    predictions_={};
    baseline_valid_=false;
    try {predictions_=load_latest(prediction_directory());baseline_valid_=true;}
    catch(const std::exception&) {predictions_.warnings.push_back("Could not load local predictions.");}
    predictions_.elements.merge(builtin_elements());
    // Preserve the actual disk state before applying this panel's station.
    // Saving later must append only local changes, including a changed site.
    const auto previous=std::move(baseline_);
    baseline_=predictions_;
    // An import is valid for this session immediately. The baseline still
    // identifies the disk parents, including for automatic validation saves.
    pending_imports_=models_?models_->pending_imports():nullptr;
    if(pending_imports_)predictions_.apply_imports(*pending_imports_);
    const auto saved_radius=predictions_.radius_miles;
    if(station_radius_miles_)predictions_.radius_miles=*station_radius_miles_;
    f(F::legacy_sat_radius).selected=std::to_string(predictions_.radius_miles);
    // Follow an updated shared station when the operator has no local edit.
    const bool using_saved_site=previous.site?previous.site==site_:
        (site_.latitude_deg==default_site.latitude_deg&&site_.longitude_deg==default_site.longitude_deg);
    if(!initialized_||(!screensaver_&&!dirty_&&site_chosen_==std::chrono::steady_clock::time_point{}&&
                       using_saved_site&&old.site==site_&&
                       previous.site!=predictions_.site)) {
        initialized_=true;
        site_chosen_={};
        site_=predictions_.site.value_or(default_site);
        if(!predictions_.site)site_.altitude_m=terrain_height_m(site_.latitude_deg,site_.longitude_deg)+geoid_undulation_m(site_);
        f(F::legacy_sat_latitude).text=fixed(site_.latitude_deg,6);
        f(F::legacy_sat_longitude).text=fixed(site_.longitude_deg,6);
    }
    if(saved_radius!=predictions_.radius_miles||!predictions_.site||std::abs(site_.latitude_deg-predictions_.site->latitude_deg)>1e-6||
       std::abs(site_.longitude_deg-predictions_.site->longitude_deg)>1e-6||
       std::abs(site_.altitude_m-predictions_.site->altitude_m)>.01) {
        predictions_.adjustments.clear();
        predictions_.validations.clear();
        predictions_.observations.clear();
        predictions_.relay_observations.clear();
    }
    predictions_.site=site_;
    // Preserve unrelated live samples even when another orbit changed.
    // Reset any pending fit that might reference superseded data.
    predictions_.retain_session_learning(old,previous);
    if(old.site!=predictions_.site||old.radius_miles!=predictions_.radius_miles||
       old.elements!=predictions_.elements||old.observations!=predictions_.observations||
       old.adjustments!=predictions_.adjustments||
       (predictions_.receiver_tag&&old.receiver_tag!=predictions_.receiver_tag)) {
        recovery_.reset();
        references_.clear();
    }
    parents_.clear();
    for(const auto& m:catalog()) {
        const auto it=predictions_.elements.find(m.norad);
        if(it==predictions_.elements.end())continue;
        try {parents_.try_emplace(m.norad,predictions_.tracking_orbit(m.norad));}
        catch(const std::exception&) {predictions_.warnings.push_back("Invalid elements for "+std::string(m.name));}
    }
    // Keep the read-only Screensaver's Tunnel orbit filter complete. These
    // IDs share the offline element store but do not become Legacy radio modes.
    if(screensaver_)for(const auto& relay:tunnel::relays()) {
        if(parents_.contains(relay.norad))continue;
        const auto it=predictions_.elements.find(relay.norad);
        if(it==predictions_.elements.end())continue;
        try {parents_.try_emplace(relay.norad,predictions_.tracking_orbit(relay.norad));}
        catch(const std::exception&) {predictions_.warnings.push_back("Invalid elements for "+std::string(relay.name));}
    }
    orbits_=parents_;
}
bool SatellitePanel::refresh_predictions(double utc,bool force) {
    if(!initialized_||!std::isfinite(utc)||utc<=0)return false;
    if(hardware_.monitor&&!observing_&&
       (hardware_.monitor->physical_ptt()||hardware_.monitor->transmit_ready()))return false;
    if(models_&&models_->pending_imports()!=pending_imports_) {
        reload();
        invalidate();
        return true;
    }
    const auto tag=beacon_receiver_tag(usb_.serial);
    if(tag&&predictions_.receiver_tag!=tag) {
        predictions_.bind_receiver(tag);
        recovery_.reset();
        survey_.reset();
        references_.clear();
        forecast_.reset();
    }
    const auto id=target_?catalog()[*target_].norad:0;
    const auto before=orbits_.find(id);
    const auto prior=before==orbits_.end()?std::nullopt:std::optional{before->second};
    const auto prior_fit=tracking_fit(id,utc);
    bool changed=false;
    try {
        const auto root=baseline_valid_?prediction_directory():std::filesystem::path{};
        if(baseline_valid_) {
            const auto updates=prediction_watcher_.refresh(root,predictions_,baseline_,force,pending_imports_.get());
            if(!updates.empty()) {
                // A pending worker may have trained on superseded data.
                // Unaffected histories stay in predictions_ and seed the
                // next fit. Keep their motion detectors and survey visits.
                recovery_.reset();
                changed=true;
                for(int norad:updates) {
                    const auto parent=predictions_.tracking_orbit(norad);
                    const auto old=parents_.find(norad);
                    if(old==parents_.end()||old->second.gp()!=parent.gp()||
                       old->second.tle(norad)!=parent.tle(norad)||
                       old->second.disagreement_km_day()!=parent.disagreement_km_day())
                        parents_.insert_or_assign(norad,parent);
                    std::erase_if(references_,[=](const auto& item){return catalog()[item.first].norad==norad;});
                }
            }
        }
        const bool write=!virtual_radio::active()&&automatic_file_saving_&&baseline_valid_&&visible_&&!observing_&&
            !screensaver_&&!dirty_&&!ft_station_&&!scan_&&tracking()&&usb_;
        if(baseline_valid_)survey_.persisted_phases(baseline_);
        if(!virtual_radio::active())changed|=survey_.schedule(root,predictions_,parents_,orbits_,utc,write,force);
    } catch(const std::exception& e) {
        error_=std::string("Prediction refresh failed · ")+e.what();
        // Never use an expired local fit just because its file is unavailable.
        changed|=survey_.schedule({},predictions_,parents_,orbits_,utc,false);
    }
    if(changed) {
        forecast_.reset();
        map_.invalidate();
    }
    const auto after=orbits_.find(id);
    if(prior&&(after==orbits_.end()||!prior->same_propagator(after->second)||prior_fit!=tracking_fit(id,utc))) {
        forecast_.reset();
        invalidate();
        return true;
    }
    return false;
}
void SatellitePanel::invalidate() {
    if(lease_)lease_->valid.store(false);
    plan_.operator_console_if=false;
    ready_=false;next_update_=0;map_.invalidate();
}
void SatellitePanel::release(bool restore) {
    invalidate();
    survey_.reset();
    if(hardware_.monitor&&usb_) {
        release_result_=hardware_.monitor->stop(restore);
        if(scan_&&(release_result_==RadioRelease::unknown||release_result_==RadioRelease::released))
            scan_warning_=true;
        // Retain the warning even if this release is due to leaving the page.
        if(!restore||release_result_==RadioRelease::unknown)
            f(F::legacy_sat_status).text=release_note(*release_result_);
    }
    usb_={};mixer_={};next_usb_=0;target_.reset();
}
void SatellitePanel::show(bool value,bool observe) {
    if(screensaver_)return;
    observe=value&&observe;
    if(value==visible_&&observing_==observe)return;
    const bool entering=value&&!visible_;
    if(visible_&&(!value||observe)) {
        release();scan_finish();
        // Never resume the timer tone or duplex authorization after a handoff.
        if(f(F::legacy_sat_operation).selected=="so50-tone")f(F::legacy_sat_operation).selected="fm";
        f(F::legacy_sat_qo_monitor).selected="rx";geo_.monitor=false;
    }
    visible_=value;
    observing_=observe;
    if(entering) {
        map_time_.follow();map_now_=0;map_positions_.clear();
        if(!ft_station_)reload();
    }
    if(value) {
        invalidate();
        f(F::legacy_sat_status).text=observe?"Map only · Matrix controls tuning":"Checking local USB and pass geometry…";
    }
    setup_visibility();
}
void SatellitePanel::external_operator(bool external,bool if_consumer) {
    if_consumer=external&&if_consumer;
    if(external_operator_==external&&external_if_consumer_==if_consumer)return;
    external_operator_=external;
    external_if_consumer_=if_consumer;
    if(external)next_usb_=0;
    // Never expose a previous external IF route while ownership or the
    // consumer type is changing; the next poll must confirm the new plan.
    invalidate();
}
std::optional<int> SatellitePanel::satellite_norad() const {
    // Manual radio control still has an explicit spacecraft selection.
    // An idle Auto tracker has no authority to reuse its previous pass.
    if(!tracking()&&f(F::legacy_sat_target).selected=="auto")return {};
    const auto index=scale_index();
    if(!index||*index>=catalog().size())return {};
    return catalog()[*index].norad;
}
std::uint64_t SatellitePanel::external_if_dial() const {
    if(!external_operator_||!external_if_consumer_||
       !plan_.operator_console_if||
       !(plan_.legacy_if_hz>0)||!radio_confirmed(true))return 0;
    return static_cast<std::uint64_t>(std::llround(plan_.legacy_if_hz));
}
std::uint64_t SatellitePanel::external_if_epoch() const {
    return external_if_dial()&&hardware_.monitor?hardware_.monitor->connection_epoch():0;
}
audio::ReceiveTuning SatellitePanel::external_if_tuning() const {
    if(!external_if_dial())return {};
    return Monitor::legacy_if_tuning(hardware_.monitor);
}
void SatellitePanel::show_screensaver(bool value,std::optional<Site> station,
                                      std::optional<unsigned> radius,std::uint64_t receiver) {
    if(value==screensaver_)return;
    // This entry point is for a dedicated visualization panel. Never inherit
    // a live radio session or call release on an unrelated controller.
    if(value&&visible_)return;
    screensaver_=value;
    visible_=value;
    observing_=value;
    tracking_=!value;
    if(value) {
        tab_=ui::Command::legacy_sat_passes;
        auto& terrain=f(F::screensaver_terrain);
        terrain.options={{"1","Terrain 1×"},{"10","Terrain 10×"},{"25","Terrain 25×"},{"50","Terrain 50×"}};
        if(terrain.selected.empty())terrain.selected="10";
        terrain.visible=f(F::legacy_sat_projection).selected=="globe";
        auto& orbit=f(F::satellite_orbit);
        orbit.options={{"leo","LEO"},{"geo","GEO"},{"leo-tunnel","LEO Tunnel"}};
        if(orbit.selected!="geo"&&orbit.selected!="leo-tunnel")orbit.selected="leo";
        map_time_.follow();map_now_=0;map_positions_.clear();
        map_selected_.reset();pass_focus_.reset();suppressed_map_selection_.reset();
        const auto previous_target=f(F::legacy_sat_target).selected;
        const bool previous_geo=previous_target!="auto"&&catalog()[std::stoul(previous_target)].geostationary();
        f(F::legacy_sat_target).selected="auto";
        sync_power_menu(f(F::legacy_sat_power),nullptr,previous_geo,leo_power_selection_);
        f(F::legacy_sat_list).selected.clear();
        // Respect the station applied in Legacy, including edits that have
        // not been saved. On a fresh launch reload the locally saved site.
        const auto previous=site_;
        initialized_=station.has_value();
        site_=station.value_or(default_site);
        reload();
        if(radius&&predictions_.radius_miles!=*radius) {
            predictions_.radius_miles=*radius;
            predictions_.adjustments.clear();
            predictions_.validations.clear();
            predictions_.observations.clear();
            predictions_.relay_observations.clear();
            predictions_.receiver_tag=0;
        }
        f(F::legacy_sat_radius).selected=std::to_string(predictions_.radius_miles);
        if(receiver&&station&&*station==site_)predictions_.bind_receiver(receiver);
        if(previous.latitude_deg!=site_.latitude_deg||previous.longitude_deg!=site_.longitude_deg)
            map_.rotate("home",site_);
        setup_visibility();
        poll_screensaver();
    } else {
        map_.invalidate();
        setup_visibility();
    }
}
double SatellitePanel::observation_utc() const {
    return hardware_.satellite_clock?hardware_.satellite_clock():
        virtual_radio::utc_now();
}
void SatellitePanel::poll_screensaver() {
    if(!screensaver_||!visible_)return;
    const double utc=observation_utc();
    if(!std::isfinite(utc)||utc<=0)return;
    if(map_now_==utc&&map_.fresh(map_.revision())) {
        if(map_time_.advance()) {
            f(F::legacy_sat_history).scroll=map_time_.scroll();
            render_map();
        }
        return;
    }
    refresh_predictions(utc);
    map_now_=utc;
    map_minimum_=std::stod(f(F::legacy_sat_minimum).selected);
    map_positions_.clear();
    const auto orbit_filter=f(F::satellite_orbit).selected;
    // The renderer and pass list group by NORAD. Keep all mode entries
    // for the larger A/B Doppler bound, preferring the packet label for ISS
    // when Tunnel is included.
    const auto add=[&](std::size_t index,int norad,std::string_view name) {
        if(const auto orbit=orbits_.find(norad);orbit!=orbits_.end())
            if(auto p=adjusted_position(orbit->second,utc,site_,tracking_fit(norad,utc)))
                map_positions_.push_back({index,*p,true,norad,name});
    };
    if(orbit_filter=="leo-tunnel") {
        const auto relays=tunnel::relays();
        for(std::size_t i=0;i<relays.size();++i)
            add(catalog().size()+i,relays[i].norad,relays[i].name);
    }
    for(std::size_t i=0;i<catalog().size();++i) {
        const auto& mode=catalog()[i];
        if(mode.geostationary()==(orbit_filter=="geo"))add(i,mode.norad,mode.name);
    }
    const bool previewing=map_time_.selection().has_value();
    map_time_.update(utc,utc,std::chrono::steady_clock::now(),virtual_radio::active());
    if(previewing&&!map_time_.selection()) {
        pass_focus_.reset();
        f(F::legacy_sat_passes).selected.clear();
    }
    update_passes();
    f(F::legacy_sat_history).scroll=map_time_.scroll();
    render_map();
}
bool SatellitePanel::radio_confirmed(bool external) const {
    if(!visible_||!tracking()||!usb_||!hardware_.monitor||
       hardware_.monitor->connection_epoch()!=radio_epoch_||
       !hardware_.monitor->tuned(target_.value_or(catalog().size())))return false;
    // A manual transmission borrowing the Legacy split can hold PTT.
    // Legacy receive and playback preflight still require PTT released.
    return hardware_.monitor->physical_ptt()?external&&!dirty_:ready_;
}
std::string SatellitePanel::radio_dial() const {
    return radio_confirmed(external_operator_)?std::to_string(std::llround(plan_.rx_dial_hz)):"";
}
std::string SatellitePanel::radio_mode() const {
    if(!radio_confirmed(external_operator_))return {};
    if(plan_.profile==RigProfile::fm_voice||plan_.profile==RigProfile::quiet)return "FM";
    return plan_.profile==RigProfile::data?"USB-D":"USB";
}
std::string SatellitePanel::radio_audio(bool external) const {
    // A borrowing Console can consume the station audio only after its current
    // radio plan has been confirmed. During a path/consumer handoff, an old
    // 12 kHz IF stream must not be presented as ordinary AF.
    if(external&&plan_.legacy_if_hz&&!external_if_dial())return {};
    return target_&&radio_confirmed(external&&external_operator_)?usb_.pcm:"";
}
bool SatellitePanel::operator_audio_tx() const {
    return f(F::legacy_sat_operation).selected!="maintain"&&external_operator_&&!scan_&&!dirty_&&target_&&plan_.operator_ptt&&
        plan_.profile==RigProfile::data&&!plan_.receive_only&&plan_.tx_power_watts&&
        !(hardware_.native_mixer&&mixer_.muted)&&
        radio_confirmed(true)&&hardware_.monitor->usb_mod_level().value_or(0)>0;
}
std::optional<matrix_ui::Ic7100BorrowedDrive> SatellitePanel::borrowed_auto_linear() const {
    const auto selected=ui::satellite_power_selection(f(F::legacy_sat_power).selected);
    if(!selected||!selected->automatic()||!hardware_.native_mixer||virtual_source_||
       usb_.port==matrix_ui::virtual_ic7100_port||mixer_.muted||mixer_.description.empty()||
       !operator_audio_tx()||catalog()[*target_].fm_only||catalog()[*target_].geostationary())return {};
    const auto mod=hardware_.monitor->usb_mod_level();
    if(!mod.value_or(0))return {};
    return matrix_ui::Ic7100BorrowedDrive{usb_,mixer_,mod};
}
void SatellitePanel::render_map() {
    const auto preview=map_time_.selection();
    // Keep the radio's live positions intact. A view change must be immediate
    // even during a preview and must never change the tracked target.
    std::span<const SatelliteMap::Location> pins=map_positions_;
    std::vector<SatelliteMap::Location> filtered;
    if(!screensaver_) {
        const bool geo=f(F::legacy_sat_orbit).selected=="geo";
        for(const auto& item:pins)
            if(catalog()[item.index].geostationary()==geo)filtered.push_back(item);
        pins=filtered;
    }
    if(f(F::legacy_sat_operation).selected!="maintain") {
        map_.update(preview.value_or(map_now_),site_,map_minimum_,pins,orbits_,
                    map_adjustments(),pass_focus_?pass_focus_:map_selected_,preview.has_value(),screensaver_);
        return;
    }
    auto receive_orbits=orbits_;
    auto receive_adjustments=predictions_.adjustments;
    for(auto& [norad,orbit]:receive_orbits) {
        const auto [model,fit]=survey_.reception(predictions_,orbit,preview.value_or(map_now_));
        orbit=model;
        if(fit==Adjustment{})receive_adjustments.erase(norad);
        else receive_adjustments[norad]=fit;
    }
    map_.update(preview.value_or(map_now_),site_,map_minimum_,pins,receive_orbits,
                receive_adjustments,pass_focus_?pass_focus_:map_selected_,preview.has_value(),screensaver_);
}
void SatellitePanel::seek_map(int position,bool dragging) {
    if(!visible_||!map_now_)return;
    f(F::legacy_sat_passes).selected.clear();
    const bool focused=pass_focus_.has_value();
    pass_focus_.reset();
    const auto previous=map_time_.selection();
    map_time_.seek(position,dragging);
    auto& field=f(F::legacy_sat_history);
    field.scroll=map_time_.scroll();
    if(focused||previous!=map_time_.selection()) {
        map_.invalidate();
        render_map();
    }
}
std::string SatellitePanel::map_caption() const {
    const auto selection=map_time_.selection();
    const double instant=selection.value_or(map_now_);
    if(!instant)return "Waiting for local predictions";
    const auto stamp=station_time(site_,instant);
    if(pass_focus_) {
        const auto pin=std::ranges::find(map_positions_,*pass_focus_,&SatelliteMap::Location::index);
        const bool physical=*pass_focus_<catalog().size();
        const auto name=physical?catalog()[*pass_focus_].norad==7530&&group_pass_modes()?
            std::string("AO-7"):std::string(catalog()[*pass_focus_].name):
            pin!=map_positions_.end()&&!pin->name.empty()?std::string(pin->name):"Tunnel relay";
        return (selection?"Preview ":"Live ")+name+" · "+stamp;
    }
    if(screensaver_&&map_selected_) {
        const auto pin=std::ranges::find(map_positions_,*map_selected_,&SatelliteMap::Location::index);
        const auto name=*map_selected_<catalog().size()?std::string(catalog()[*map_selected_].name):
            pin!=map_positions_.end()&&!pin->name.empty()?std::string(pin->name):"Tunnel relay";
        return (selection?"Preview ":"Live ")+name+" · "+stamp;
    }
    if(screensaver_)return (selection?"Preview ":"Live ")+stamp+" · Map only · No audio or radio control";
    return selection?"Preview "+stamp+" · left edge for live":"Live "+stamp+" · "+map_.caption();
}
void SatellitePanel::toggle_tracking() {
    if(!visible_||observing_||screensaver_)return;
    if(tracking_) {tracking_=false;release();}
    else {apply();tracking_=!dirty_;if(tracking_)release_result_.reset();}
}
void SatellitePanel::show_offset() {
    // Keep the automatic readout out of the edit buffer so typing a signed
    // channel doesn't append to "Auto". Zero is an explicit channel choice.
    auto& field=f(F::legacy_sat_offset);
    field.transient_text=field.text.empty()?(offset_?"Auto · Apply":"Auto"):"";
    field.disabled_text=field.transient_text;
}
void SatellitePanel::clear_scale_offset() {
    pinned_uplink_hz_.reset();
    if(offset_source_==OffsetSource::field)return;
    offset_.reset();offset_source_=OffsetSource::field;
    f(F::legacy_sat_offset).text.clear();show_offset();
}
std::optional<std::size_t> SatellitePanel::scale_index() const {
    const auto& selected=f(F::legacy_sat_target).selected;
    if(selected=="auto")return target_;
    std::size_t index=0;
    const auto [end,error]=std::from_chars(selected.data(),selected.data()+selected.size(),index);
    if(error!=std::errc{}||end!=selected.data()+selected.size()||index>=catalog().size())return {};
    return index;
}
double SatellitePanel::scale_hz() const {
    const auto index=scale_index();
    if(!index)return 0;
    const auto& m=catalog()[*index];
    const auto& op=f(F::legacy_sat_operation).selected;
    if(!compatible(m,op))return 0;
    if(op=="beacon")return offset_?m.selected_beacon_hz()+*offset_:follow_beacon_hz(m,last_utc_);
    if(m.fm_only)return m.downlink_hz+offset_.value_or(0.);
    // Show the nominal downlink. Receiver-only corrections, including
    // RS-44's oscillator bias, do not move the nominal scale or its needle.
    return linear_channel(m,op,scale_config_).down+channel_offset(m,op,offset_);
}
double SatellitePanel::scale_uplink_hz() const {
    const auto index=scale_index();
    if(!index)return 0.;
    const auto& m=catalog()[*index];
    const auto& op=f(F::legacy_sat_operation).selected;
    if(!compatible(m,op)||op=="beacon"||op=="maintain"||m.geostationary())return 0.;
    if(m.fm_only)return receive_shoulder()||m.norad==101101?0.:m.uplink_hz;
    if(const auto* preset=linear_channel(m,op,scale_config_).preset;preset&&preset->receive_only)return 0.;
    return pinned_uplink_hz_.value_or(paired_uplink(m,scale_hz()));
}
std::optional<double> SatellitePanel::scale_ft_dial_hz() const {
    const auto& op=f(F::legacy_sat_operation).selected;
    if(op!="ft4"&&op!="ft8")return {};
    const double hz=scale_hz();
    if(!hz)return {};
    return hz-scale_config_.carrier_hz;
}
std::optional<std::pair<double,double>> SatellitePanel::scale_if_search_hz() const {
    const auto& op=f(F::legacy_sat_operation).selected;
    if(!plan_.legacy_if_hz||!tracking()||!ready_||target_!=scale_index()||op=="maintain")return {};
    // Stay in the nominal spacecraft frame. A beacon's pitch can move
    // during a physical dial hold. Its centered IF prior tracks that pitch.
    const auto pitch=op=="beacon"?plan_.if_band.prior:voice(op)?1500.:scale_config_.carrier_hz;
    const auto needle=scale_hz();
    return std::pair{needle+std::round(plan_.if_band.low-pitch),
                     needle+std::round(plan_.if_band.high-pitch)};
}
void SatellitePanel::recall_ft(Profile mode) {
    // A deliberate FT search recalls its automatic channel. Keep unapplied
    // station edits intact until the operator applies or discards them.
    if(!dirty_) {
        offset_.reset();
        pinned_uplink_hz_.reset();
        offset_source_=OffsetSource::field;
        f(F::legacy_sat_offset).text.clear();
        show_offset();
    }
    scale_config_={mode,legacy::satellite_ft_audio_hz};
}
bool SatellitePanel::tune_scale(const ScalePoint& point) {
    if(screensaver_)return false;
    const auto index=scale_index();
    if(!visible_||observing_||dirty_||scan_||!index||!f(F::legacy_sat_target).enabled||
       !f(F::legacy_sat_operation).enabled||!std::isfinite(point.downlink_hz)||
       (hardware_.monitor&&(hardware_.monitor->physical_ptt()||(lease_&&lease_->current(*hardware_.monitor)))))
        return false;
    const auto& m=catalog()[*index];
    if(point.path==ScalePath::reset) {
        offset_.reset();
        pinned_uplink_hz_.reset();
        offset_source_=OffsetSource::field;
        f(F::legacy_sat_offset).text.clear();
        show_offset();
        invalidate();
        return true;
    }
    const auto hz=point.downlink_hz;
    auto op=f(F::legacy_sat_operation).selected;
    auto config=scale_config_;
    std::optional<double> offset;
    std::optional<double> uplink;
    const bool linear=!m.receive_only()&&op!="beacon"&&op!="maintain"&&compatible(m,op);
    const auto channel=linear_channel(m,op,config);
    const bool split=linear&&!m.geostationary()&&!(channel.preset&&channel.preset->receive_only);
    const bool together=point.path==ScalePath::together;
    const bool move_rx=point.path==ScalePath::downlink||together;
    bool shoulder=point.mark==ScaleMark::receive;
    if(point.path==ScalePath::uplink) {
        if(!split||!(point.uplink_hz>0)||point.uplink_hz!=paired_uplink(m,hz)||
           (point.mark!=ScaleMark::tuning&&point.mark!=ScaleMark::ft&&point.mark!=ScaleMark::matrix))return false;
        uplink=point.uplink_hz;
    } else if(move_rx&&linear) {
        // A snap is a coordinate during a sweep. Keep the current operation
        // and audio reference, including the absence of a live uplink.
        const auto selected=satellite_scale_at(m,hz,{.wide_if=true});
        if(!selected)return false;
        shoulder=selected->mark==ScaleMark::receive;
        offset=hz-channel.down;
        if(split) {
            uplink=scale_uplink_hz();
            if(together) {
                uplink=satellite_scale_together_uplink(m,scale_hz(),*uplink,hz);
                if(!uplink)return false;
            }
        }
    } else if(move_rx&&
              (op=="maintain"||(!shoulder&&point.mark!=ScaleMark::fm&&
               point.mark!=ScaleMark::beacon&&point.mark!=ScaleMark::auxiliary)))return false;
    else if(shoulder) {
        if(!on_receive_shoulder(m,hz))return false;
        if(m.beacon_only||(move_rx&&op=="beacon")) {
            op="beacon";config={Profile::morse,700.};
            offset=hz-m.selected_beacon_hz();
        } else if(m.fm_only) {
            op="fm";offset=hz-m.downlink_hz;
        } else {
            if(op=="beacon"||op=="maintain")op="data";
            offset=hz-linear_channel(m,op,config).down;
        }
        if(!compatible(m,op))return false;
    } else if(point.mark==ScaleMark::beacon||point.mark==ScaleMark::auxiliary) {
        if(hz<=0||(hz!=m.beacon_hz&&hz!=m.auxiliary_beacon_hz&&
           !(m.norad==43700&&(hz==10489750000.||hz==10490000000.))))return false;
        op="beacon";
        config={Profile::morse,700.};
        // Keep direct CW references in automatic acquisition. Hold a
        // chosen TO-108 carrier instead of alternating away after 30 s.
        if(hz!=m.selected_beacon_hz()||(m.beacon_hz&&m.auxiliary_beacon_hz))
            offset=hz-m.selected_beacon_hz();
    } else if(point.mark==ScaleMark::fm) {
        if(!m.fm_only||(hz!=m.downlink_hz&&hz!=m.downlink_hz+alternate_fm_shift_hz(m)))return false;
        op="fm"; // A scale click never arms the SO-50 timer tone.
        if(hz!=m.downlink_hz)offset=hz-m.downlink_hz;
    } else {
        if(m.receive_only()||std::abs(hz-m.downlink_hz)>m.bandwidth_hz/2)return false;
        if(point.mark==ScaleMark::ft) {
            if(op!="ft8")op="ft4";
            config.mode=op=="ft8"?Profile::ft8:Profile::ft4;
            const auto* preset=satellite_ft_preset(m,config.mode);
            if(!preset||hz!=satellite_ft_marker_hz(m,*preset))return false;
        } else if(op=="beacon")op="data";
        if(!compatible(m,op))return false;
        // Derive the paired uplink again in radio_plan. A scale position
        // never supplies a raw hardware dial, power, or transmit command.
        if(point.mark!=ScaleMark::ft)offset=hz-linear_channel(m,op,config).down;
    }
    // Pin a live Auto selection before changing mode. A scanner or a
    // subsequent pass must not inherit a click meant for another relay.
    const auto previous_target=f(F::legacy_sat_target).selected;
    const bool previous_geo=previous_target!="auto"&&catalog()[std::stoul(previous_target)].geostationary();
    f(F::legacy_sat_target).selected=f(F::legacy_sat_list).selected=std::to_string(*index);
    sync_power_menu(f(F::legacy_sat_power),&catalog()[*index],previous_geo,leo_power_selection_);
    f(F::legacy_sat_operation).selected=op;
    if(point.mark==ScaleMark::ft&&point.path==ScalePath::paired)recall_ft(config.mode);
    else if(point.path!=ScalePath::uplink) {
        const bool manual=(point.relative||move_rx)&&offset_&&!scale_calibrated();
        if(shoulder)
            offset_source_=manual?OffsetSource::manual_shoulder:OffsetSource::shoulder;
        else offset_source_=!offset?OffsetSource::field:manual?OffsetSource::manual_step:OffsetSource::scale;
        scale_config_=config;offset_=offset;
        f(F::legacy_sat_offset).text=offset?fixed(*offset,*offset==std::round(*offset)?0:1):"";
        show_offset();
    }
    // Snapping back to the same transponder channel restores ordinary
    // pairing, including subsequent waterfall audio cursor adjustments.
    if(uplink&&*uplink==paired_uplink(m,scale_hz()))uplink.reset();
    pinned_uplink_hz_=uplink;
    setup_visibility();invalidate();
    return true;
}
void SatellitePanel::apply() {
    if(screensaver_)return;
    const auto lat=parse(f(F::legacy_sat_latitude).text,90),lon=parse(f(F::legacy_sat_longitude).text,180);
    auto& channel=f(F::legacy_sat_offset).text;
    const bool automatic=channel.empty()||channel=="Auto"||channel=="auto";
    const auto offset=automatic?std::nullopt:parse(channel,geo_selected()?500000:100000);
    const auto& tx_text=f(F::legacy_sat_tx_trim).text;
    const auto tx=tx_text.empty()?std::optional(0.):parse(tx_text,20000);
    const auto& rx_text=f(F::legacy_sat_rx_trim).text;
    const bool auto_rx=rx_text.empty()||rx_text=="Auto"||rx_text=="auto";
    const auto rx=auto_rx?std::optional<double>{}:parse(rx_text,100000);
    const auto trim_target=std::stoul(f(F::legacy_sat_trim_target).selected);
    const auto& port=f(F::legacy_sat_port).text;
    invalidate();
    if(!tx||(!auto_rx&&!rx)||trim_target>=catalog().size()) {
        dirty_=true;error_="Check RX trim (±100000 Hz) and TX trim (±20000 Hz).";return;
    }
    if(!lat||!lon||(!automatic&&!offset)||(!port.empty()&&!port.starts_with("/dev/ttyUSB"))) {
        dirty_=true;error_="Check latitude, longitude, offset and local USB port.";return;
    }
    if(geo_selected()) {
        const auto oscillator=[&](F field,double ceiling) {
            const auto& text=f(field).text;
            if(text.empty())return std::optional(0.);
            const auto mhz=parse(text,ceiling);
            return mhz&&*mhz>0?std::optional(*mhz*1e6):std::nullopt;
        };
        const auto receive=oscillator(F::legacy_sat_qo_rx_lo,10489.5);
        const auto transmit=oscillator(F::legacy_sat_qo_tx_lo,2400.);
        const auto& gain_text=f(F::legacy_sat_qo_gain).text;
        const auto gain=parse(gain_text,100.);
        const bool duplex=f(F::legacy_sat_qo_monitor).selected=="duplex";
        if(!receive||!transmit||(!gain_text.empty()&&!gain)||
           (duplex&&(!*receive||!*transmit))) {
            dirty_=true;error_="Check optional TX gain and low-side LOs in MHz. Full duplex needs both LOs.";
            return;
        }
        geo_={*receive,*transmit,gain,duplex};
    }
    if(port_!=port) {release();serial_.clear();port_=port;}
    if(location_edited_)site_chosen_=std::chrono::steady_clock::now();
    location_edited_=false;
    if(std::abs(site_.latitude_deg-*lat)>1e-6||std::abs(site_.longitude_deg-*lon)>1e-6) {
        references_.clear();
        site_={*lat,*lon};
        site_.altitude_m=terrain_height_m(*lat,*lon)+geoid_undulation_m(site_);
    }
    const auto& mode=catalog()[trim_target];
    trims_.set(mode,{rx,mode.receive_only()?0.:*tx});
    if(automatic)channel.clear();
    offset_=offset;show_offset();dirty_=false;error_.clear();reload();
}
bool SatellitePanel::can_use_gnss_site() const {
    return !screensaver_&&!scan_&&!location_edited_&&
        (!hardware_.monitor||(!hardware_.monitor->physical_ptt()&&
                              !hardware_.monitor->transmit_ready()));
}
void SatellitePanel::apply_station(const ScanStation& station) {
    if(!initialized_)reload();
    if(site_==station.site&&predictions_.radius_miles==station.radius_miles) {
        site_chosen_=station.chosen==std::chrono::steady_clock::time_point{}?
            std::chrono::steady_clock::now():station.chosen;
        return;
    }
    // reload() compares the old prediction site and radius with the
    // applied station before deciding whether to retain learned fits.
    site_=station.site;
    station_radius_miles_=station.radius_miles;
    site_chosen_=station.chosen==std::chrono::steady_clock::time_point{}?
        std::chrono::steady_clock::now():station.chosen;
    location_edited_=false;
    ft_station_.reset();ft_conflict_=false;ft_estimated_=false;
    f(F::legacy_sat_latitude).text=fixed(site_.latitude_deg,6);
    f(F::legacy_sat_longitude).text=fixed(site_.longitude_deg,6);
    f(F::legacy_sat_radius).selected=std::to_string(station.radius_miles);
    reload();invalidate();
    if(map_now_){update_passes();render_map();}
}
void SatellitePanel::use_gnss_site(ScanStation station) {
    if(!can_use_gnss_site()||!std::isfinite(station.site.latitude_deg)||
       !std::isfinite(station.site.longitude_deg)||!std::isfinite(station.site.altitude_m)||
       std::abs(station.site.latitude_deg)>90||std::abs(station.site.longitude_deg)>180||
       station.radius_miles<5||station.radius_miles>satellite::region_miles.back())return;
    const auto radius=std::find_if(satellite::region_miles.begin(),satellite::region_miles.end(),
        [&](unsigned miles){return miles>=station.radius_miles;});
    if(radius==satellite::region_miles.end())return;
    station.radius_miles=*radius;
    apply_station(station);
}
bool SatellitePanel::edit(F field,std::string_view value) {
    if(screensaver_)return false;
    if(!visible_||(field!=F::legacy_sat_tx_trim&&field!=F::legacy_sat_rx_trim&&
                   (field<F::legacy_sat_qo_rx_lo||field>F::legacy_sat_qo_gain)&&
                   (field<F::legacy_sat_latitude||field>F::legacy_sat_offset)))return false;
    f(field).text=value;
    if(field==F::legacy_sat_latitude||field==F::legacy_sat_longitude)location_edited_=true;
    if(field==F::legacy_sat_offset) {
        pinned_uplink_hz_.reset();offset_source_=OffsetSource::field;show_offset();
    }
    dirty_=true;error_="Pending edits · click Apply";invalidate();return true;
}
std::vector<PassTarget> SatellitePanel::virtual_pass_targets() {
    if(!initialized_)reload();
    std::vector<PassTarget> out;
    const auto& selected=f(F::legacy_sat_target).selected;
    const auto& operation=f(F::legacy_sat_operation).selected;
    const auto& models=tracking_orbits();
    const auto site=tracking_site();
    const double utc=station_clock::utc_now();
    const double minimum=std::stod(f(F::legacy_sat_minimum).selected);
    for(std::size_t i=0;i<catalog().size();++i) {
        const auto& mode=catalog()[i];
        if(selected=="auto") {
            if(!compatible(mode,operation)||
               mode.geostationary()!=(f(F::legacy_sat_orbit).selected=="geo"))continue;
        } else if(selected!=std::to_string(i))continue;
        const auto orbit=models.find(mode.norad);
        if(orbit==models.end()||std::ranges::find(out,mode.norad,&PassTarget::norad)!=out.end())continue;
        auto model=orbit->second;
        auto fit=tracking_fit(mode.norad,utc);
        if(operation=="maintain")std::tie(model,fit)=survey_.reception(predictions_,model,utc);
        out.push_back({mode.norad,std::move(model),site,fit,minimum,true});
    }
    return out;
}
void SatellitePanel::profile(Profile mode) {
    if(screensaver_)return;
    auto& op=f(F::legacy_sat_operation).selected;
    if(op=="beacon"&&mode==Profile::morse)return;
    clear_scale_offset();
    op=mode==Profile::ft8?"ft8":mode==Profile::ft4?"ft4":"data";
    auto& target=f(F::legacy_sat_target).selected;
    if(target!="auto"&&!compatible(catalog()[std::stoul(target)],op)) {
        target="auto";
        f(F::legacy_sat_list).selected.clear();
    }
    setup_visibility();
    invalidate();
}
void SatellitePanel::preset(const legacy::Frequency& entry) {
    if(screensaver_)return;
    if(const auto i=preset_target(entry)) {
        const auto previous=f(F::legacy_sat_target).selected;
        const bool previous_geo=previous!="auto"&&catalog()[std::stoul(previous)].geostationary();
        profile(*entry.profile);
        recall_ft(*entry.profile);
        f(F::legacy_sat_target).selected=f(F::legacy_sat_list).selected=std::to_string(*i);
        sync_power_menu(f(F::legacy_sat_power),&catalog()[*i],previous_geo,leo_power_selection_);
        setup_visibility();
    }
}
std::optional<ScanStation> SatellitePanel::scan_station() const {
    // A new editor draft does not revoke the last applied position.
    // Read only the applied prediction snapshot, never the text fields.
    if(screensaver_||site_chosen_==std::chrono::steady_clock::time_point{}||!predictions_.site)return {};
    return ScanStation{*predictions_.site,predictions_.radius_miles,site_chosen_};
}
void SatellitePanel::adopt_station(const ScanStation& station) {
    if(!station.applied()||station.chosen<=site_chosen_||dirty_||ft_station_||!can_use_gnss_site())return;
    apply_station(station);
}
void SatellitePanel::adopt_destination(const StationDestination& destination) {
    if(!destination.applied()||destination.chosen<=destination_chosen_)return;
    destination_chosen_=destination.chosen;
    std::optional<matrix_ui::MapReception> reception;
    if(destination.site)reception=matrix_ui::MapReception{*destination.site,destination.radius_miles};
    map_.set_reception(std::move(reception));
}
ScanStation SatellitePanel::configured_station(std::optional<ScanStation> matrix) const {
    if(matrix&&matrix->chosen>site_chosen_)return *matrix;
    return {site_,predictions_.radius_miles,site_chosen_};
}
void SatellitePanel::begin_ft_scan(std::optional<ScanStation> matrix) {
    if(visible_||screensaver_||observing_)return;
    reload();
    ft_configured_=configured_station(matrix);
    ft_origin_=ft_configured_.chosen>site_chosen_?Origin::matrix:
        site_chosen_!=std::chrono::steady_clock::time_point{}?Origin::legacy:
        baseline_.site?Origin::saved:Origin::fallback;
    ft_station_=ft_configured_;
    ft_estimated_=ft_conflict_=false;
}
void SatellitePanel::end_ft_scan() {
    if(!ft_station_)return;
    ft_station_.reset();ft_origin_=Origin::fallback;
    invalidate();
}
void SatellitePanel::ft_region(std::optional<ScanStation> hint,bool corroborated) {
    // A declared site can be a guess, even with a small selected radius.
    // Change the receive hypothesis only between captures. Retain the
    // declaration separately for expiry, ordinary tracking and transmission.
    if(!ft_station_||scan_)return;
    ft_estimated_=ft_conflict_=false;
    ft_station_=ft_configured_;
    if(!hint)return;
    if(ft_origin_!=Origin::fallback) {
        if(!corroborated)return;
        const double miles=FtRegion::distance_km(hint->site,ft_configured_.site)/1.609344;
        ft_conflict_=miles>ft_configured_.radius_miles+hint->radius_miles;
        if(!ft_conflict_&&hint->radius_miles>=ft_configured_.radius_miles)return;
    }
    ft_estimated_=true;ft_station_=hint;
}
std::string SatellitePanel::ft_station_label() const {
    if(!ft_station_)return {};
    const auto origin=ft_origin_==Origin::legacy?"Legacy":
        ft_origin_==Origin::matrix?"Matrix":ft_origin_==Origin::saved?"Saved":"Default";
    const auto site=ft_station_->site;
    std::string label=ft_estimated_?"VHF estimate":origin;
    if(ft_estimated_&&ft_origin_!=Origin::fallback) {
        label+=ft_conflict_?" overrides ":" refines ";
        label+=origin;
    }
    return label+" "+fixed(site.latitude_deg,2)+","+fixed(site.longitude_deg,2)+
        " ±"+std::to_string(ft_station_->radius_miles)+" mi";
}
std::map<int,Adjustment> SatellitePanel::map_adjustments() const {
    auto fits=survey_.phases(predictions_);
    for(const auto& [id,orbit]:orbits_)if(!orbit.published())fits.erase(id);
    return fits;
}
Adjustment SatellitePanel::tracking_fit(int norad,double utc) const {
    const auto parent=orbits_.find(norad);
    if(local_fit()&&parent!=orbits_.end()&&parent->second.published()) {
        const auto& phases=survey_.phases(predictions_);
        const auto it=phases.find(norad);
        if(it!=phases.end()&&it->second.current(utc))return it->second;
    }
    return {};
}
bool SatellitePanel::scan_pin(std::string_view paired) {
    if(screensaver_)return false;
    if(paired.empty())return true;
    if((!serial_.empty()&&serial_!=paired)||(usb_&&usb_.serial!=paired))return false;
    if(serial_.empty())serial_=paired;
    return true;
}
namespace {
bool scan_signal(const legacy::Frequency& entry,const Mode& mode,const Position& position,
                 double minimum,double utc) {
    if(!receive_elevation_allowed(position.elevation_deg,minimum)||
       (mode.norad==7530&&sunlight_fraction(position,utc)==0))return false;
    const auto op=*entry.profile==Profile::ft4?"ft4":"ft8";
    return radio_plan(mode, position, op, {*entry.profile,double(entry.audio_hz)}, std::nullopt, satellite::TxPower{1}).has_value();
}
}
bool SatellitePanel::scan_available(const legacy::Frequency& entry,double utc) {
    if(!scan_ready()||!std::isfinite(utc))return false;
    const auto index=preset_target(entry);
    if(!index||catalog()[*index].geostationary())return false;
    if(!initialized_)reload();
    refresh_predictions(utc);
    const auto& m=catalog()[*index];
    const auto orbit=tracking_orbits().find(m.norad);
    if(orbit==tracking_orbits().end())return false;
    const auto p=adjusted_position(orbit->second,utc,tracking_site(),tracking_fit(m.norad,utc));
    return p&&scan_signal(entry,m,*p,std::stod(f(F::legacy_sat_minimum).selected),utc);
}
bool SatellitePanel::ft_calibration_available(const legacy::Frequency& entry,double utc) {
    if(!scan_ready())return false;
    if(!initialized_)reload();
    refresh_predictions(utc);
    const auto candidate=ft_candidate(entry,utc,ft_station_.value_or(configured_station({})),
                                      ft_station_&&ft_estimated_);
    return candidate&&candidate->compatible;
}
// No location means the scanner cannot use this preset or prediction.
// An incompatible location is still a target, but cannot supply a frame now.
std::optional<SatelliteMap::Location> SatellitePanel::ft_candidate(const legacy::Frequency& entry,
        double utc,const ScanStation& station,bool estimated) const {
    if(!FtScan::satellite_preset(entry)||!std::isfinite(utc))return {};
    const auto index=preset_target(entry);
    if(!index||catalog()[*index].geostationary())return {};
    const auto& mode=catalog()[*index];
    const bool local=local_fit(station,estimated);
    const auto& models=local?orbits_:parents_;
    const auto orbit=models.find(mode.norad);
    if(orbit==models.end()||!predictions_.elements.contains(mode.norad))return {};
    const bool full=!orbit->second.published();
    const auto& phases=survey_.phases(predictions_);
    const auto fit=local&&!full?phases.find(mode.norad):phases.end();
    constexpr double ft4_seconds=7.5;
    if(full&&!survey_.receive_orbit(mode.norad,utc+ft4_seconds))return {};
    const bool measured=full||(fit!=phases.end()&&fit->second.current(utc)&&
        fit->second.current(utc+ft4_seconds));
    if(fit!=phases.end()&&fit->second.current(utc)&&!measured)return {};
    const double age=utc-orbit->second.epoch_utc();
    if(!detail::ft4_prediction_age(orbit->second,age,measured)||
       !detail::ft4_prediction_age(orbit->second,age+ft4_seconds,measured))return {};
    const auto adjustment=measured&&!full?fit->second:Adjustment{};
    const auto minimum=std::stod(f(F::legacy_sat_minimum).selected);
    const auto start=adjusted_position(orbit->second,utc,station.site,adjustment);
    if(!start)return {};
    SatelliteMap::Location result{*index,*start,false};
    if(!scan_signal(entry,mode,*start,minimum,utc))return result;
    const auto end=adjusted_position(orbit->second,utc+ft4_seconds,station.site,adjustment);
    if(!end||!receive_elevation_allowed(end->elevation_deg,minimum)||
       (mode.norad==7530&&sunlight_fraction(*end,utc+ft4_seconds)==0))return result;
    const auto spread=measured?measured_spread(predictions_,orbit->second,utc,adjustment):
        std::optional<Recovery::Spread>{};
    double max_error=0;
    for(double t:{utc,utc+ft4_seconds}) {
        const auto uncertainty=pass_uncertainty(orbit->second,station.site,t,std::nullopt,
            minimum,station.radius_miles,adjustment,spread,
            estimated?AreaVelocity::projected_terrain:AreaVelocity::conservative);
        if(!uncertainty.rate_km_s)return result;
        const double error=mode.downlink_hz/299792.458 * *uncertainty.rate_km_s;
        if(!std::isfinite(error)||error<0)return result;
        max_error=std::max(max_error,error);
    }
    result.compatible=detail::ft4_prediction_quality(orbit->second,age,measured,minimum,start->elevation_deg,
                                                     end->elevation_deg,max_error);
    return result;
}
void SatellitePanel::update_ft_map(FtMap& view,double utc,std::optional<ScanStation> matrix,
        std::optional<std::size_t> listening,const FtScan* search,std::chrono::steady_clock::time_point now) {
    // Recheck publications during a long scan, retaining its chosen site.
    if(!initialized_||(view.caption.empty()&&!visible_&&!ft_station_))reload();
    refresh_predictions(utc);
    const auto station=ft_station_.value_or(configured_station(matrix));
    const bool estimated=ft_station_&&ft_estimated_;
    if(view.receiver.site!=station.site||view.receiver.radius_miles!=station.radius_miles)
        view.sky.invalidate();
    view.utc=utc;view.receiver=station;view.listening=listening;
    view.sky.set_reception(map_.reception());
    std::vector<SatelliteMap::Location> positions;
    const auto rows=legacy::frequencies();
    std::optional<std::size_t> active;
    for(std::size_t i=0;i<rows.size();++i) {
        auto pin=ft_candidate(rows[i],utc,station,estimated);
        if(!pin)continue;
        if(search&&!search->available(i,now))pin->compatible=false;
        if(listening==i)active=pin->index;
        // Both AO-7 modes must be tested. A usable second dial must not
        // disappear behind an ineligible first one on the same spacecraft.
        auto prior=std::ranges::find_if(positions,[&](const auto& other) {
            return catalog()[other.index].norad==rows[i].satellite_norad;
        });
        if(prior==positions.end())positions.push_back(*pin);
        else {
            prior->compatible|=pin->compatible;
            if(listening==i)prior->index=pin->index;
        }
    }
    view.targets=positions.size();
    if(positions.empty()) {
        view.sky.invalidate();
        view.caption="Satellite FT4 · no usable predictions · check local elements and clock";
        return;
    }
    const auto minimum=std::stod(f(F::legacy_sat_minimum).selected);
    static const std::map<int,Adjustment> no_fits;
    const bool local=local_fit(station,estimated);
    view.sky.update(utc,station.site,minimum,positions,local?orbits_:parents_,
        local?map_adjustments():no_fits,active,false,true);
    std::string eligible;
    for(const auto& pin:positions)if(pin.compatible&&pin.index!=active) {
        const auto name=catalog()[pin.index].name;
        if(!eligible.empty())eligible+=", ";
        eligible+=name.substr(0,name.find(' '));
    }
    view.caption="FT4 · ";
    if(active)view.caption+="RX "+std::string(catalog()[*active].name)+" · ";
    if(!eligible.empty())view.caption+="eligible now "+eligible+" · ";
    else if(!active)view.caption+="none eligible now · ";
    view.caption+=std::to_string(view.targets)+(view.targets==1?" target":" targets")+
                  " · visibility ≥ "+fixed(minimum)+"°";
}
std::optional<Position> SatellitePanel::ft_position(const legacy::Frequency& entry,double utc) {
    if(!ft_calibration_available(entry,utc))return {};
    const auto index=preset_target(entry);
    if(!index)return {};
    const auto& mode=catalog()[*index];
    const auto orbit=tracking_orbits().find(mode.norad);
    if(orbit==tracking_orbits().end())return {};
    // Use the middle of the 105-symbol burst for duration stretch.
    return adjusted_position(orbit->second,utc+2.52,tracking_site(),tracking_fit(mode.norad,utc));
}
const legacy::Frequency* SatellitePanel::live_ft_preset() const {
    // Also admit a deliberate FT search on the Legacy Satellite page.
    // A map preview, manual offset, stale dial or microphone TX is not evidence.
    const auto profile=requested_profile();
    if(!visible_||scan_||!tracking()||dirty_||offset_||!ready_||!usb_||!target_||
       !profile||!legacy::is_ft(*profile)||plan_.profile!=RigProfile::data||!hardware_.monitor||
       !hardware_.monitor->tuned(*target_)||hardware_.monitor->physical_ptt()||
       hardware_.monitor->connection_epoch()!=radio_epoch_)return nullptr;
    return satellite_ft_preset(catalog()[*target_],*profile);
}
void SatellitePanel::observe_ft_clock(const legacy::Frequency& row,const legacy::Detection& hit,double utc) const {
    if(!clock_||!target_||!row.satellite_norad||offset_||dirty_||!legacy::is_ft(hit.config.mode)||
       hit.config.mode!=row.profile||hit.observation||hit.config.historical_search||!hit.ft_start_utc||
       !hit.ft_calibration||(!scan_tuned(row)&&live_ft_preset()!=&row))return;
    const auto& fit=*hit.ft_calibration;
    const bool ft4=hit.config.mode==Profile::ft4;
    const auto duration=legacy::ftx_waveform_samples(hit.config.mode);
    if(fit.catalog_ineligible||!fit.satellite_caller||hit.sample_end<duration||
       !std::isfinite(fit.start_samples)||fit.start_samples<0)return;
    const double fine=fit.start_samples-double(hit.sample_end-duration);
    if(std::abs(fine)>(ft4?384.:1280.))return;
    const double start=std::chrono::duration<double>(hit.ft_start_utc->time_since_epoch()).count()+
        fine/legacy::sample_rate;
    if(start<target_since_||utc-start<(ft4?4.:11.)||utc-start>45.)return;
    const double middle=start+.5*duration/legacy::sample_rate;
    const auto& mode=catalog()[*target_];
    const auto orbit=tracking_orbits().find(mode.norad);
    if(orbit==tracking_orbits().end())return;
    const auto p=adjusted_position(orbit->second,middle,tracking_site(),tracking_fit(mode.norad,middle));
    if(!p||p->elevation_deg<0)return;
    clock_->observe_legacy(ft4,fit.satellite_caller,middle,fit.timing_error_samples,p->range_km,utc);
}
bool SatellitePanel::scan_prepare(const legacy::Frequency& entry) {
    if(!visible_||!scan_ready())return false;
    const auto index=preset_target(entry);
    if(!index||catalog()[*index].geostationary())return false;
    if(scan_&&f(F::legacy_sat_target).selected==std::to_string(*index)&&
       requested_profile()==entry.profile&&!offset_)return true;
    if(!scan_)scan_=ScanRestore{f(F::legacy_sat_operation).selected,f(F::legacy_sat_target).selected,
                               f(F::legacy_sat_list).selected,f(F::legacy_sat_offset).text,offset_,offset_source_,pinned_uplink_hz_};
    if(ft_station_) {offset_.reset();offset_source_=OffsetSource::field;}
    preset(entry);
    return true;
}
bool SatellitePanel::scan_tuned(const legacy::Frequency& entry) const {
    return scan_&&visible_&&scan_ready()&&ready_&&usb_&&target_&&target_==preset_target(entry)&&
           requested_profile()==entry.profile&&plan_.receive_only&&plan_.profile==RigProfile::data&&
           hardware_.monitor&&hardware_.monitor->tuned(*target_)&&!hardware_.monitor->physical_ptt()&&
           hardware_.monitor->connection_epoch()==radio_epoch_;
}
bool SatellitePanel::scan_ptt() const {
    return scan_&&hardware_.monitor&&hardware_.monitor->physical_ptt();
}
void SatellitePanel::scan_finish() {
    if(!scan_)return;
    const auto previous=f(F::legacy_sat_target).selected;
    const bool previous_geo=previous!="auto"&&catalog()[std::stoul(previous)].geostationary();
    f(F::legacy_sat_operation).selected=scan_->operation;
    f(F::legacy_sat_target).selected=scan_->target;
    sync_power_menu(f(F::legacy_sat_power),scan_->target=="auto"?nullptr:
                    &catalog()[std::stoul(scan_->target)],previous_geo,leo_power_selection_);
    f(F::legacy_sat_list).selected=scan_->list;
    f(F::legacy_sat_offset).text=scan_->trim;
    offset_=scan_->offset;offset_source_=scan_->offset_source;pinned_uplink_hz_=scan_->pinned_uplink_hz;
    show_offset();scan_.reset();setup_visibility();invalidate();
}
bool SatellitePanel::select(F field,std::string_view value) {
    if(!visible_)return false;
    if(screensaver_&&field==F::screensaver_terrain) {
        auto& terrain=f(field);
        if(!terrain.visible||terrain.selected==value)return false;
        const auto choice=std::ranges::find(terrain.options,value,&ui::Option::id);
        if(choice==terrain.options.end())return false;
        terrain.selected=value;
        map_.terrain(std::stod(choice->id));
        return true;
    }
    if(screensaver_&&field==F::satellite_orbit) {
        auto& orbit=f(field);
        if((value!="leo"&&value!="geo"&&value!="leo-tunnel")||orbit.selected==value)return false;
        orbit.selected=value;
        if(pass_focus_)map_time_.follow();
        pass_focus_.reset();map_selected_.reset();
        f(F::legacy_sat_list).selected.clear();
        f(F::legacy_sat_passes).selected.clear();
        // A change at the same clock instant still needs new pins and rows.
        map_.invalidate();
        poll_screensaver();
        return true;
    }
    if(!screensaver_&&field==F::legacy_sat_orbit) {
        auto& orbit=f(field);
        if((value!="leo"&&value!="geo")||orbit.selected==value||
           !std::ranges::any_of(orbit.options,[&](const auto& option){return option.id==value&&option.enabled;}))return false;
        orbit.selected=value;
        if(pass_focus_)map_time_.follow();
        pass_focus_.reset();f(F::legacy_sat_passes).selected.clear();
        f(F::legacy_sat_history).scroll=map_time_.scroll();
        map_.invalidate();
        if(map_now_) {update_passes();render_map();}
        return true;
    }
    if(!screensaver_&&field==F::legacy_sat_radius) {
        auto& radius=f(field);
        if(!radius.enabled||!can_use_gnss_site())return false;
        const auto option=std::ranges::find(radius.options,value,&ui::Option::id);
        if(option==radius.options.end()||!option->enabled||radius.selected==value)return false;
        // The uncertainty disk is an operator choice. Keep the on-disk
        // baseline unchanged and re-evaluate fits for this station context.
        station_radius_miles_=static_cast<unsigned>(std::stoul(option->id));
        site_chosen_=std::chrono::steady_clock::now();
        reload();invalidate();
        if(map_now_) {update_passes();render_map();}
        return true;
    }
    if(screensaver_&&field!=F::legacy_sat_passes&&field!=F::legacy_sat_target&&
       field!=F::legacy_sat_list&&!view_control(field))return false;
    if(field==F::legacy_sat_passes)return preview_pass(value);
    if(field==F::legacy_sat_pass_scope) {
        auto& scope=f(field);
        if(!scope.visible||!scope.enabled||(value!="all"&&value!="radio")||scope.selected==value)return false;
        scope.selected=value;
        if(map_now_&&map_.fresh(map_.revision())) {
            update_passes();
            f(F::legacy_sat_history).scroll=map_time_.scroll();
            render_map();
        }
        return true;
    }
    if(field==F::legacy_sat_qo_monitor) {
        auto& state=f(field);
        if(!state.visible||!state.enabled||(value!="rx"&&value!="duplex")||state.selected==value)return false;
        state.selected=value;
        geo_.monitor=false;
        dirty_=true;error_="Apply the QO-100 station settings.";invalidate();return true;
    }
    if(field==F::legacy_sat_trim_target) {
        auto& state=f(field);
        if(!state.enabled||state.selected==value||std::ranges::none_of(state.options,
           [&](const auto& option){return option.enabled&&option.id==value;}))return false;
        if(dirty_) {error_="Apply pending settings before changing the trim target.";return false;}
        state.selected=value;
        show_trim(std::stoul(state.selected));
        return true;
    }
    if(screensaver_&&!view_control(field)) {
        if(value=="auto")map_selected_.reset();
        else {
            std::size_t index=0;
            const auto [end,ec]=std::from_chars(value.data(),value.data()+value.size(),index);
            if(ec!=std::errc{}||end!=value.data()+value.size()||
               std::ranges::none_of(map_positions_,[&](const auto& item){return item.index==index;}))return false;
            map_selected_=index;
        }
        pass_focus_.reset();f(F::legacy_sat_passes).selected.clear();
        f(F::legacy_sat_list).selected=map_selected_?std::to_string(*map_selected_):"";
        render_map();
        return true;
    }
    if(view_control(field)) {
        auto& state=f(field);
        if(!state.enabled||state.selected==value||std::ranges::none_of(state.options,
            [&](const auto& option){return option.enabled&&option.id==value;}))return false;
        if(field==F::legacy_sat_projection) {
            state.selected=value;
            map_.set_view(value,site_,orbits_,map_adjustments());
            ui::satellite_rotation_choices(f(F::legacy_sat_rotation),value);
            if(screensaver_)f(F::screensaver_terrain).visible=value=="globe";
            if(screensaver_&&map_now_)update_passes();
        } else map_.rotate(value,site_);
        return true;
    }
    if(field==F::legacy_sat_list)field=F::legacy_sat_target;
    if(field!=F::legacy_sat_target&&field!=F::legacy_sat_operation&&field!=F::legacy_sat_power&&
        field!=F::legacy_sat_gain&&field!=F::legacy_sat_minimum)return false;
    auto& state=f(field);
    if(!state.enabled||!std::ranges::any_of(state.options,[&](const auto& choice){return choice.id==value;}))return true;
    const auto previous_target=f(F::legacy_sat_target).selected;
    const bool previous_geo=previous_target!="auto"&&catalog()[std::stoul(previous_target)].geostationary();
    if((field==F::legacy_sat_target||field==F::legacy_sat_operation)&&value!=state.selected)
        clear_scale_offset();
    if(field==F::legacy_sat_target&&value!=state.selected)suppressed_map_selection_.reset();
    state.selected=value;
    auto& target=f(F::legacy_sat_target).selected;
    auto& op=f(F::legacy_sat_operation).selected;
    if(field==F::legacy_sat_power&&
       (target=="auto"||!catalog()[std::stoul(target)].geostationary()))
        leo_power_selection_=std::string(value);
    if(field==F::legacy_sat_target)
        sync_power_menu(f(F::legacy_sat_power),target=="auto"?nullptr:&catalog()[std::stoul(target)],
                        previous_geo,leo_power_selection_);
    if(field==F::legacy_sat_operation&&(op=="ft4"||op=="ft8"))
        recall_ft(op=="ft4"?Profile::ft4:Profile::ft8);
    if(op=="so50-tone") {
        // A tone setup for physical PTT only. Never arm another target,
        // inherit this operation in Auto, or send a timed carrier.
        if(field==F::legacy_sat_operation) {
            const auto modes=catalog();
            const auto it=std::ranges::find(modes,27607,&Mode::norad);
            if(it!=modes.end())target=std::to_string(it-modes.begin());
            else op="fm";
        } else if(field==F::legacy_sat_target)op="fm";
    }
    if(target!="auto") {
        const auto& mode=catalog()[std::stoul(target)];
        // The next radio poll supplies the live plan. Never leave another
        // satellite's operating advice on screen while waiting for it.
        f(F::legacy_sat_detail).text=notes(mode);
        if(field==F::legacy_sat_target)f(F::legacy_sat_orbit).selected=mode.geostationary()?"geo":"leo";
        if(!compatible(mode,op)) {
            if(field==F::legacy_sat_target)op=mode.beacon_only?"beacon":mode.fm_only?"fm":"ssb";
            else if(field==F::legacy_sat_operation)target="auto";
        }
    } else f(F::legacy_sat_detail).text.clear();
    if(field!=F::legacy_sat_target&&target!=previous_target)
        sync_power_menu(f(F::legacy_sat_power),target=="auto"?nullptr:&catalog()[std::stoul(target)],
                        previous_geo,leo_power_selection_);
    f(F::legacy_sat_list).selected=target=="auto"?"":target;
    setup_visibility();
    invalidate();return true;
}
std::optional<Profile> SatellitePanel::requested_profile() const {
    const auto& op=f(F::legacy_sat_operation).selected;
    if(op=="beacon"||op=="data")return Profile::morse;
    if(op=="ft4")return Profile::ft4;
    if(op=="ft8")return Profile::ft8;
    return {};
}
void SatellitePanel::refresh(bool edit) {
    for(auto field:{F::legacy_sat_operation,F::legacy_sat_target,F::legacy_sat_list,F::legacy_sat_power,
                    F::legacy_sat_minimum,F::legacy_sat_radius,F::legacy_sat_latitude,F::legacy_sat_longitude,F::legacy_sat_offset,
                    F::legacy_sat_gain,F::legacy_sat_trim_target,F::legacy_sat_rx_trim,F::legacy_sat_tx_trim,
                    F::legacy_sat_qo_rx_lo,F::legacy_sat_qo_tx_lo,F::legacy_sat_qo_gain,
                    F::legacy_sat_qo_monitor,F::legacy_sat_port})f(field).enabled=edit;
    if(catalog()[std::stoul(f(F::legacy_sat_trim_target).selected)].receive_only())
        f(F::legacy_sat_tx_trim).enabled=false;
}

bool SatellitePanel::poll(double utc,const legacy::Config& config,bool sending) {
    if(screensaver_)return false;
    scale_config_=config;
    if(!visible_||(utc<next_update_&&utc>next_update_-1))return false;
    const bool time_jump=sending&&(utc<last_utc_||utc-last_utc_>3);
    last_utc_=utc;
    next_update_=utc+0.25;
    const auto old=target_;
    const auto generation=usb_;
    const auto was_ready=ready_;
    const auto old_plan=plan_;
    const auto old_offsets=if_offsets_;
    if(tracking()&&(utc>=next_usb_||utc<next_usb_-2)) {
        auto device=hardware_.discover(port_,serial_);
        // Pin the first physical station across USB re-enumeration. A
        // different rig must never inherit the selected pass or a send.
        if(device&&!serial_.empty()&&device.serial!=serial_)
            device={{},{},{},{},"Waiting for the previous IC-7100"};
        if(device!=usb_) {
            if(usb_)release(false);
            usb_=std::move(device);
            if(usb_)serial_=usb_.serial;
        }
        if(usb_&&(setup()||(external_operator_&&hardware_.native_mixer)))mixer_=hardware_.playback(usb_);
        next_usb_=utc+1;
    }
    update(utc,config,sending);
    // A short CI-V outage can fit entirely between consecutive GUI polls.
    // Renew the capture and its time/offset history even at the same port.
    const auto epoch=!observing_&&hardware_.monitor?hardware_.monitor->connection_epoch():0;
    const bool change=radio_epoch_!=epoch||old!=target_||generation!=usb_||old_plan.profile!=plan_.profile||
        old_plan.receive_only!=plan_.receive_only;
    radio_epoch_=epoch;
    if(lease_) {
        if(change||time_jump||!ready_)lease_->valid.store(false);
        else if(sending)lease_->refresh(*hardware_.monitor);
    }
    return change||was_ready!=ready_||time_jump||(!sending&&old_offsets!=if_offsets_);
}

void SatellitePanel::update_references(double utc,bool observe,bool sending) {
    const bool virtual_source=virtual_radio::active();
    if(virtual_source_!=virtual_source) {
        source_changed();
        virtual_source_=virtual_source;
    }
    if(virtual_source) {
        if(hardware_.monitor)(void)hardware_.monitor->take();
        return;
    }
    const bool maintaining=f(F::legacy_sat_operation).selected=="maintain";
    const double observed=clock_&&maintaining?clock_->observation_utc(utc):utc;
    // Monitor epochs also change on every deliberate retune. Its audio
    // queue is already fenced at that boundary. Keep independent pass
    // evidence for the same receiver, station and parent across visits.
    const auto tag=beacon_receiver_tag(usb_.serial);
    // A snapshot can come from a station with a clock ahead of ours.
    // Never activate future validation data as the local clock catches up.
    if(!forecast_||utc<map_now_) {
        bool removed=std::erase_if(predictions_.adjustments,[&](const auto& item) {
            return item.second.reference_utc>observed;
        })!=0;
        for(auto& [id,history]:predictions_.observations)
            removed|=std::erase_if(history,[&](const auto& s){return s.utc>observed;})!=0;
        if(removed) {
            recovery_.reset();
            survey_.reset();
            references_.clear();
            forecast_.reset();
        }
    }
    if(!sending&&(!hardware_.monitor||!hardware_.monitor->physical_ptt())) {
        try {
            if(recovery_.collect(predictions_,&survey_)) {
                forecast_.reset();
                map_.invalidate();
                save_validated_learning();
            }
        } catch(const std::exception& e) {
            error_=std::string("Passive fit failed · ")+e.what();
        }
    }
    if(!tag) {references_.clear();return;}
    for(std::size_t i=0;i<catalog().size();++i) {
        const auto& m=catalog()[i];
        if(!direct_carrier(m)||!parents_.contains(m.norad))continue;
        const auto fit=predictions_.adjustments.find(m.norad);
        const auto parent=fit!=predictions_.adjustments.end()&&fit->second.current(utc)?fit->second:Adjustment{};
        auto& ref=references_[i];
        if(ref.receiver==tag&&ref.parent==parent)continue;
        ref={BeaconTrack(m.norad,m.beacon_hz),parent,tag};
        const auto history=predictions_.observations.find(m.norad);
        if(history!=predictions_.observations.end())
            ref.track=restore_beacon_track(parents_.at(m.norad),site_,m,predictions_.radius_miles,
                                           history->second,tag,parent,utc);
    }
    if(!hardware_.monitor||(maintaining&&(!observe||sending)))return;
    for(const auto& r:hardware_.monitor->take()) {
        if(maintaining) {
            survey_.observe(r,utc);
            const auto& d=r.detection;
            if(clock_&&target_&&r.mode_index==*target_&&radio_confirmed()&&r.virtual_rate_hz_s&&
               (d.kind==Detection::ft4||d.kind==Detection::ft8)&&d.track&&
               d.utc>=target_since_&&d.utc<=utc&&utc-d.utc<=90.) {
                const auto& mode=catalog()[*target_];
                const auto [model,fit]=survey_.reception(predictions_,orbits_.at(mode.norad),d.utc);
                const auto pos=adjusted_position(model,d.utc,site_,fit);
                if(!model.receive_only()&&pos&&pos->elevation_deg>=0&&downlink_candidate(mode,r.dial_hz+d.audio_hz,
                   1.-pos->range_rate_km_s/299792.458,false))
                    clock_->observe(d,pos->range_km,utc);
            }
            continue;
        }
        const auto& d=r.detection;
        if(!observe||!ready_||r.mode_index!=target_||!references_.contains(r.mode_index)||
           d.kind!=Detection::power||!std::isfinite(d.utc)||d.utc>utc||utc-d.utc>90)continue;
        const auto& m=catalog()[r.mode_index];
        auto& ref=references_.at(r.mode_index);
        if(ref.parent!=Adjustment{}&&!ref.parent.current(d.utc))continue;
        const auto p=adjusted_position(parents_.at(m.norad),d.utc,site_,ref.parent);
        if(!p||p->elevation_deg<=0)continue;
        const double q=1-p->range_rate_km_s/299792.458,rf=r.dial_hz+d.audio_hz;
        if(offset_||(m.beacon_only&&trims_.get(m).rx_hz)||!beacon_candidate(m.norad,m.beacon_hz,rf,q,false))continue;
        const auto motion=ref.track.observe(d.utc,rf,m.beacon_hz*q,false,d.audio_hz,d.snr_db);
        if(motion!=BeaconTrack::Motion::moving||ref.track.disputed(d.utc))continue;
        try {
            recovery_.observe(predictions_,parents_.at(m.norad),site_,m,ref.track,d.utc,rf,tag);
        } catch(const std::exception& e) {
            error_=std::string("Cannot start passive fit · ")+e.what();
        }
    }
}
void SatellitePanel::source_changed() {
    if(hardware_.monitor)(void)hardware_.monitor->take();
    survey_.reset();
    recovery_.reset();
    references_.clear();
    forecast_.reset();
}
FrequencyTrim SatellitePanel::calibration(std::size_t index,double utc,double q) const {
    const auto& m=catalog()[index];
    auto trim=trims_.get(m);
    const auto it=references_.find(index);
    const bool calibrated=scale_calibrated();
    if(local_fit()&&(!offset_||calibrated)&&!trim.rx_hz&&predictions_.radius_miles<=5&&it!=references_.end())
        if(const auto b=relay_receive_bias(it->second.track,m.norad,m.beacon_hz,utc))
            trim.rx_hz=*b/q;
    // A selected channel fixes the nominal pair but retains the measured
    // receiver correction. A typed numeric offset keeps its manual meaning.
    if(calibrated&&!virtual_source_&&m.norad==44909&&!trim.rx_hz)trim.rx_hz=rs44_reference_rx_trim_hz;
    return trim;
}
void SatellitePanel::update(double utc,const legacy::Config& config,bool sending) {
    const auto& op=f(F::legacy_sat_operation).selected;
    const bool maintaining=op=="maintain";
    if(!sending)refresh_predictions(utc);
    if(!observing_)update_references(utc,(op=="beacon"||maintaining)&&!sending&&tracking_&&!dirty_,sending);
    const auto& wanted=f(F::legacy_sat_target).selected;
    const auto minimum=std::stod(f(F::legacy_sat_minimum).selected);
    const auto power=ui::satellite_power_selection(f(F::legacy_sat_power).selected).value_or(TxPower{});
    auto geo=station_converters();
    if(dirty_)geo.monitor=false;
    const double station_gain=std::stod(f(F::legacy_sat_gain).selected);
    const double gain=geo_selected()?*geo.tx_gain_db:station_gain;
    auto& rows=f(F::legacy_sat_list).records;rows.clear();
    std::optional<std::size_t> best,pinned;
    std::vector<SatelliteMap::Location> positions;
    positions.reserve(catalog().size());
    double best_score=-1000,age=0,beacon_rf=0;
    Position position{};
    RigPlan plan=park();
    std::optional<PassiveWindow> passive_window;
    std::string detail;
    for(std::size_t i=0;i<catalog().size();++i) {
        const auto& m=catalog()[i];
        const auto id=std::to_string(i);
        if(id==wanted) {detail=notes(m);pinned=i;}
        std::optional<Position> p;
        const auto orbit=tracking_orbits().find(m.norad);
        if(orbit!=tracking_orbits().end()) {
            if(maintaining) {
                const auto [model,fit]=survey_.reception(predictions_,orbit->second,utc);
                p=adjusted_position(model,utc,tracking_site(),fit);
            } else p=adjusted_position(orbit->second,utc,tracking_site(),tracking_fit(m.norad,utc));
        }
        const bool automatic=wanted=="auto";
        const bool geo_idle=m.geostationary()&&id!=wanted;
        if(p)positions.push_back({i,*p,compatible(m,op),m.norad,m.name});
        const bool dark=p&&m.norad==7530&&sunlight_fraction(*p,utc)==0;
        const double q=p?1-p->range_rate_km_s/299792.458:1.;
        const auto channel=offset_source_!=OffsetSource::field&&id!=wanted?std::nullopt:offset_;
        auto candidate=p&&!geo_idle?radio_plan(m,*p,op,config,channel,power,station_gain,
            calibration(i,utc,q),utc,geo,external_operator_,id==wanted&&receive_shoulder(),
            id==wanted?pinned_uplink_hz_:std::nullopt):std::nullopt;
        const bool below_horizon=p&&!transmit_elevation_allowed(p->elevation_deg);
        if(candidate&&below_horizon) {
            // The Legacy receive window can extend below the geometric
            // horizon. Keep its downlink dial and disarm all transmit fields.
            candidate->receive_only=true;
            candidate->tx_dial_hz=0.;
            candidate->tx_power_watts.reset();
            candidate->track_tx_power=false;
        }
        double carrier=candidate&&op=="beacon"&&direct_carrier(m)?candidate->rx_dial_hz+700.:0.;
        if(candidate&&op=="beacon"&&!channel&&references_.contains(i)&&
           !(m.beacon_only&&trims_.get(m).rx_hz)) {
            const auto& ref=references_.at(i);
            const double bias=beacon_tuning_bias(ref.track,m.norad,m.beacon_hz,utc);
            // Cold acquisition needs room on both sides. Once identified,
            // move the measured line onto the usual Morse pitch.
            carrier=m.beacon_hz*q+bias;
            if(ref.track.recent(utc))candidate->rx_dial_hz=carrier-700.;
            else {
                // A short physical hold separates a moving line from a
                // fixed audio spur. The monitor follows continuous Doppler.
                const double error=m.beacon_hz*rx_region_bounds(*p,predictions_.radius_miles).rate_error_km_s/299792.458;
                const auto held=beacon_receive_center(orbit->second,site_,utc,m.beacon_hz,error,tracking_fit(m.norad,utc));
                candidate->rx_dial_hz=held.value_or(m.beacon_hz*q)+bias-1550.;
            }
        }
        const bool borrowed_voice=external_operator_&&automatic&&(op=="voice"||op=="ssb");
        const std::string reason=!p?"No TLE":geo_idle?"Manual":m.geostationary()&&!candidate?"Check Setup":
            !compatible(m,op)?(m.fm_only?"FM":m.beacon_only?"Beacon":"Other"):
            automatic&&op=="beacon"&&!m.beacon_hz?"Manual":
            borrowed_voice&&candidate&&(candidate->receive_only||m.fm_only)?"RX only":
            !candidate?"No split":dark?"Eclipse":p->elevation_deg<minimum?"Low":"";
        if(reason.empty()&&(automatic||wanted==id)&&(!sending||target_==i)) {
            // Keep a usable pass through culmination and overlapping passes.
            // AO-7 A and B share an orbit, but the spacecraft can change
            // mode while illuminated. Probe the other usable mode after a
            // dwell rather than letting the equal elevation favor A forever.
            const bool probe=automatic&&!scan_&&!sending&&target_&&*target_!=i&&
                catalog()[*target_].norad==7530&&m.norad==7530&&
                utc>=target_since_+120&&
                (observing_||!hardware_.monitor||!hardware_.monitor->physical_ptt());
            const double score=p->elevation_deg+(target_==i?180:probe?181:0);
            if(score>best_score) {
                best_score=score;best=i;plan=*candidate;position=*p;beacon_rf=carrier;
                age=(utc-orbit->second.epoch_utc())/86400.;
            }
        }
        ui::Record row;row.id=id;
        row.cells={{std::string(m.name),5,0,101,20,12},{p?fixed(p->elevation_deg,1)+"°":"—",108,0,54,20,12},
            {candidate?mhz(candidate->rx_dial_hz):"—",164,0,116,20,12},
            {reason.empty()?(below_horizon?"RX only":"Visible"):reason,282,0,109,20,12,reason.empty()?ui::TextTone::positive:ui::TextTone::muted},
            {std::string(public_ft_activity(m.norad).rating),394,0,75,20,12,ui::TextTone::data,true}};
        rows.push_back(std::move(row));
    }
    if(maintaining&&tracking()&&usb_&&!sending&&!dirty_&&!observing_) {
        // The survey scheduler only returns receive plans. The operation is
        // deliberately unable to enqueue audio or request PTT.
        std::vector<std::size_t> allowed;
        if(wanted=="auto") {
            for(std::size_t i=0;i<catalog().size();++i)
                if(!catalog()[i].geostationary())allowed.push_back(i);
        } else if(pinned&&!catalog()[*pinned].geostationary())allowed.push_back(*pinned);
        const double observed=clock_?clock_->observation_utc(utc):utc;
        passive_window=survey_.step(predictions_,parents_,tracking_site(),allowed,utc,minimum,
                                    beacon_receiver_tag(usb_.serial),observed-utc);
        if(survey_.take_receive_change()){forecast_.reset();map_.invalidate();}
        if(survey_.take_changed()) {
            forecast_.reset();map_.invalidate();save_validated_learning();
        }
        if(passive_window) {
            best=passive_window->index;position=passive_window->position;plan=passive_window->plan;
            plan.receive_only=true;plan.tx_power_watts.reset();
            beacon_rf=passive_window->beacon_hz;
            // Blind and held carrier visits still need numeric peak
            // tracking on every slice. A nominal audio center selects
            // the beacon detector without asserting a measured RF fix.
            if(!beacon_rf&&(passive_window->source==PassiveSource::cw||
                            passive_window->source==PassiveSource::carrier))
                beacon_rf=plan.rx_dial_hz+1550.;
            if(const auto it=orbits_.find(catalog()[*best].norad);it!=orbits_.end())
                age=(utc-it->second.epoch_utc())/86400.;
        } else {
            best.reset();plan=park();position={};beacon_rf=0;
        }
    } else if(maintaining) {
        best.reset();plan=park();position={};beacon_rf=0;
    }
    // Retain the requested RF channel even when fixed-dial FT playback
    // temporarily moves the VFO and carries Doppler in the audio.
    const double requested_audio=voice(op)?1500.:config.carrier_hz;
    const double tx_lo=best&&catalog()[*best].geostationary()?geo.tx_lo_hz:0.;
    const double requested_rf=(tx_lo+plan.tx_dial_hz+(plan.tx_lsb?-requested_audio:requested_audio))*
                              (1-position.range_rate_km_s/299792.458);
    const bool hold_split=sending&&best&&best==target_&&lease_&&lease_->valid.load()&&lease_->fixed_split;
    if(scan_&&best) {
        // A receive scan never configures the second VFO or an RF power
        // target. Only the same Doppler-corrected receive dial is needed.
        const bool wide_rx=plan.wide_rx;
        plan={plan.rx_dial_hz,0,false,true};
        plan.wide_rx=wide_rx;
    } else if(best&&plan.tx_power_watts) {
        const auto& m=catalog()[*best];
        if(sending&&best==target_) {
            // This is simplex. Avoid a moving inactive VFO racing the
            // final split readback. Resume live tuning as soon as released.
            if(hold_split) {
                const auto live_power=plan.tx_power_watts;
                const auto live_track=plan.track_tx_power;
                plan=*lease_->fixed_split;
                if(live_track) {
                    plan.tx_power_watts=live_power;
                    plan.track_tx_power=true;
                }
            }
        }
    }
    if(target_!=best||utc<target_since_)target_since_=utc;
    // When a digital Console borrows a receive-only survey, keep its physical PTT
    // guard and IF ownership. The survey still has no TX dial or power.
    plan.operator_ptt=external_operator_&&plan.profile==RigProfile::data&&(!maintaining||external_if_consumer_);
    if(plan.operator_ptt||plan.receive_only||plan.profile!=RigProfile::data)plan.track_tx_power=false;
    // A borrowed linear split is DATA even when the retained Legacy
    // preset says voice. Actual microphone and FM profiles stay on AF.
    const bool external_if=plan.operator_ptt&&external_if_consumer_&&!scan_&&!dirty_;
    // A Fast AF listener tunes the selected frequency directly. Keep the
    // ordinary SSB filter even if Legacy left an FT survey preset selected.
    if(external_operator_&&!external_if_consumer_&&plan.profile==RigProfile::data)
        plan.wide_rx=false;
    if(best&&tracking()&&usb_&&!hold_split&&
       (!external_operator_||external_if)&&plan.profile==RigProfile::data) {
        const auto& mode=catalog()[*best];
        auto orbit=tracking_orbits().at(mode.norad);
        auto fit=tracking_fit(mode.norad,utc);
        if(maintaining)std::tie(orbit,fit)=survey_.reception(predictions_,orbit,utc);
        double allowance=0;
        if(!mode.geostationary()) {
            const auto spread=fit!=Adjustment{}?measured_spread(predictions_,orbit,utc,fit):
                std::optional<Recovery::Spread>{};
            const auto radius=ft_station_?ft_station_->radius_miles:predictions_.radius_miles;
            const auto uncertainty=pass_uncertainty(orbit,tracking_site(),utc,{},0,radius,fit,spread);
            allowance=uncertainty.rate_km_s?mode.downlink_hz* *uncertainty.rate_km_s/299792.458:6000.;
        }
        const bool beacon=op=="beacon"||(passive_window&&
            (beacon_rf>0||passive_window->probe!=CenterProbe::off));
        // The operator has explicitly moved to the displaced signal. Keep
        // the IF aperture around it, without adding the relay shift again.
        // The virtual relay models its own small residual. Center its IF
        // without the much larger physical-spacecraft translation priors.
        const bool centered=(virtual_source_&&!mode.receive_only())||receive_shoulder()||
            calibration(*best,utc,1-position.range_rate_km_s/299792.458).rx_hz.has_value();
        const double thermal=mode.norad==39444?ao73_acquisition_prior_hz(orbit,utc,fit):0.;
        const auto acquisition=if_acquisition(mode,thermal,allowance,centered,beacon);
        const double pitch=beacon_rf>0?beacon_rf-plan.rx_dial_hz:
            maintaining?1550.:beacon?(plan.wide_rx?1550.:700.):requested_audio;
        const double center=pitch+acquisition.shift_hz;
        // Only the physical RX VFO moves. Preserve the virtual dial for
        // the waterfall, FT timing, orbital evidence and reciprocal split.
        plan.legacy_if_hz=plan.rx_dial_hz+center+acquisition.dial_bias_hz();
        plan.if_band=acquisition.band;
        plan.if_band.low+=center;
        plan.if_band.high+=center;
        plan.if_band.prior+=center;
    }
    plan.operator_console_if=external_if&&plan.legacy_if_hz>0;
    if_offsets_=if_offsets(plan,beacon_rf>0||(passive_window&&passive_window->probe!=CenterProbe::off));
    target_=best;plan_=plan;
    ready_=false;
    const auto index=best.value_or(catalog().size());
    if(tracking()&&usb_) {
        auto& monitor=hardware_.monitor;
        if(!monitor)monitor=std::make_shared<Monitor>();
        monitor->set_auto_reconnect(true);
        double dial_rate=0;
        if(!hold_split&&best&&(!catalog()[index].fm_only||plan.legacy_if_hz)) {
            // Compare the same corrected orbit on both sides of this instant.
            // The auxiliary FT path removes *steps* around this trajectory.
            const auto& mode=catalog()[index];
            const auto& orbit=tracking_orbits().at(mode.norad);
            const auto fit=tracking_fit(mode.norad,utc);
            const auto before=adjusted_position(orbit,utc-.5,tracking_site(),fit);
            const auto after=adjusted_position(orbit,utc+.5,tracking_site(),fit);
            const double rf=op=="beacon"?
                (offset_?mode.selected_beacon_hz():follow_beacon_hz(mode,utc)):mode.downlink_hz;
            if(before&&after)dial_rate=-rf*(after->range_rate_km_s-before->range_rate_km_s)/299792.458;
        }
        if(maintaining&&passive_window) {
            // Use the scheduler's exact Doppler slope and detector probe.
            dial_rate=passive_window->slope_hz_s;
            monitor->tune(index,plan,0,true,dial_rate,usb_.port,beacon_rf,utc,{},passive_window->probe);
        } else {
            monitor->tune(index,plan,0,true,dial_rate,usb_.port,beacon_rf,utc);
        }
        ready_=monitor->tuned(index)&&!monitor->physical_ptt();
    }
    // Cache the same instant and positions that were painted. The radio
    // advances several times per frame and must never drive a preview seek.
    auto selected=pinned?pinned:best;
    if(wanted=="auto"&&selected&&suppressed_map_selection_==selected)selected.reset();
    else if(suppressed_map_selection_&&selected!=suppressed_map_selection_)suppressed_map_selection_.reset();
    if(!ft_station_&&(!forecast_||utc>=forecast_->refresh||!map_.fresh(map_.revision())||
       map_selected_!=selected||utc<map_now_||std::floor(utc)!=std::floor(map_now_))) {
        map_now_=utc;map_minimum_=minimum;map_positions_=std::move(positions);map_selected_=selected;
        const bool previewing=map_time_.selection().has_value();
        map_time_.update(utc,utc,std::chrono::steady_clock::now(),virtual_radio::active());
        if(previewing&&!map_time_.selection()) {
            pass_focus_.reset();
            f(F::legacy_sat_passes).selected.clear();
        }
        update_passes();
        f(F::legacy_sat_history).scroll=map_time_.scroll();
        render_map();
    }

    if(!ft_station_)annotate_satellites();
    auto& status=f(F::legacy_sat_status).text;
    if(best) {
        const auto& m=catalog()[*best];
        for(auto& row:rows)if(row.id==std::to_string(*best)) {
            row.cells.front().bold=true;row.cells[3].text=ready_?"Tuned":"Selected";
        }
        detail=notes(m);
        status=std::string(m.name)+" · El "+fixed(position.elevation_deg,1)+"° · Az "+fixed(position.azimuth_deg)+"°";
        if(maintaining)status+=" · Maintain predictions · RX only";
        if(std::abs(age)>7)status+=" · update TLE ("+fixed(age,1)+" d)";
        const bool fm=plan.profile==RigProfile::fm_voice;
        if(!plan.receive_only)status+=" · TX gain "+fixed(gain)+(m.geostationary()?" dB":" dBi");
        status+="\nRX "+mhz(plan.rx_dial_hz)+(fm?" FM":plan.profile==RigProfile::ssb_voice?" USB":" USB-D");
        if(plan.legacy_if_hz)status+=" · 12 kHz IF · VFO "+mhz(plan.legacy_if_hz)+
            " · search "+fixed(plan.if_band.low)+"…"+fixed(plan.if_band.high)+" Hz";
        if(!plan.receive_only) {
            status+="   TX "+mhz(plan.tx_dial_hz)+(fm?(plan.tone_tenths_hz==744?" FM · 74.4 Hz":" FM · 67 Hz"):
                                                  plan.tx_lsb?" LSB":" USB");
            if(plan.profile==RigProfile::data)status+="-D";
            status+=" · "+power_target(*plan.tx_power_watts,plan.tx_dial_hz);
            if(plan.track_tx_power)status+=" · Auto elevation tracking";
        } else status+=maintaining?" · "+survey_.status():scan_?" · scan RX only":
            receive_shoulder()?" · RX only · acquisition edge":op=="beacon"?" · beacon RX only":
            !transmit_elevation_allowed(position.elevation_deg)?" · RX only below horizon":
            m.geostationary()?" · RX only · QO-100 TX unavailable on IC-7100":
                " · RX only (operation or target)";
        if(!fm&&!plan.receive_only) {
            // Approximate occupied audio about the cursor. FT marks tone
            // zero. An LSB uplink reflects the asymmetric interval.
            const double hi=voice(op)?1350.:legacy::upper_edge_hz(config)-requested_audio;
            const double lo=!voice(op)&&legacy::is_ft(config.mode)?50.:hi;
            const double low=requested_rf-(plan.tx_lsb?hi:lo),high=requested_rf+(plan.tx_lsb?lo:hi);
            if(m.geostationary()) {
                status+=" · Full duplex · below beacon";
                const auto emission=external_operator_?Qo100Emission::digital:voice(op)?Qo100Emission::voice:
                    config.mode==Profile::morse?Qo100Emission::cw:Qo100Emission::digital;
                if(qo100_window(low,high,emission)==Qo100Window::outside) {
                    status+=" · Check segment";
                    detail="Check QO-100 segment and signal width before PTT. "+detail;
                }
            } else {
                const double shift=std::max(0.,high-m.uplink_hz-.5*m.bandwidth_hz);
                if(shift>cold_uplink_shift_hz(m.norad)||low<m.uplink_hz-.5*m.bandwidth_hz+shift) {
                    status+=" · Check TX edge";
                    detail="Estimated signal crosses a transponder edge. Check channel and width. "+detail;
                } else if(shift>0) {
                    status+=" · Check cold passband";
                    detail="TX above nominal band · verify the cold passband. "+detail;
                }
            }
        }
        const auto calibration=this->calibration(*best,utc,1-position.range_rate_km_s/299792.458);
        if(op=="ft4"||op=="ft8") {
            const auto shift=pinned_uplink_hz_?
                (*pinned_uplink_hz_-m.uplink_hz)*(m.inverting?-1.:1.)-
                    (linear_channel(m,op,config).down-m.downlink_hz):
                channel_offset(m,op,offset_);
            auto trim=fixed(receive_offset(m,op,offset_,calibration))+" Hz";
            if(!plan.receive_only&&(shift||calibration.tx_hz!=0||calibration.rx_hz))
                trim+=" RX · "+fixed((m.inverting?-shift:shift)+calibration.tx_hz)+" Hz TX";
            if(!offset_)status+=" · Auto "+trim;
            if(const auto* preset=satellite_ft_preset(m,config.mode);preset&&preset->receive_only)
                detail=std::string(preset->note)+" "+detail;
            detail="FT offset "+trim+". "+detail;
            if(sending&&lease_&&lease_->valid.load()&&!lease_->tracking.empty())
                detail=lease_->tracking+"\n"+detail;
        } else if(op=="beacon"&&!offset_&&references_.contains(*best)) {
            const auto& track=references_.at(*best).track;
            if(const auto b=track.stable_bias(utc))status+=" · multi-pass "+fixed(*b)+" ±"+fixed(*track.stable_radius_hz(utc))+" Hz";
            else if(const auto b=track.bias(utc))status+=" · arc "+fixed(*b)+" Hz";
            else status+=" · acquiring";
            if(const auto count=recovery_.ready_passes(m))
                detail="Beacon passes "+std::to_string(count)+" · need at least "+
                    std::to_string(Recovery::required_passes(predictions_.radius_miles))+
                    " for validation. "+detail;
        }
        if(!scan_&&op!="beacon"&&(calibration.rx_hz||calibration.tx_hz!=0)) {
            const bool reference=m.norad==44909&&scale_calibrated()&&!trims_.get(m).rx_hz&&
                calibration.rx_hz==rs44_reference_rx_trim_hz;
            const auto note=std::string(reference?"Reference RX ":
                calibration.rx_hz&&!trims_.get(m).rx_hz?"Multi-pass RX ":"RX trim ")+
                (calibration.rx_hz?fixed(*calibration.rx_hz,1):"Auto")+
                " · TX trim "+fixed(calibration.tx_hz,1)+" Hz"+
                (plan.receive_only&&calibration.tx_hz!=0?" · check uplink range":"");
            status+=" · "+note;
            detail=note+". "+detail;
        }
        detail+=std::string(tracking_orbits().at(m.norad).published()?"\nTLE ":"\nChecked local orbit ")+
            fixed(age,1)+" d · "+fixed(position.range_km)+" km";
    } else {
        status="Waiting for "+(pinned?std::string(catalog()[*pinned].name):"a visible pass")+" above "+fixed(minimum)+"°";
        if(maintaining)status="Maintain predictions · RX only · "+survey_.status();
        if(geo_selected()&&!geo.rx_lo_hz)status="QO-100 · enter RX LO in Satellite Setup and Apply";
        detail+="\nIdle plan · 440.000 MHz FM simplex · TSQL 254.1 Hz";
    }
    std::string readings;
    bool zero_po=false;
    {
        std::lock_guard lock(history_->mutex);
        readings=history_->detail;
        zero_po=best&&history_->zero_po_target==best&&history_->serial==usb_.serial;
    }
    if(observing_)status+="\nMap only · Matrix controls tuning";
    else if(!tracking())status+="\nTracking stopped"+(release_result_?" · "+release_note(*release_result_):std::string{});
    else if(!usb_)status+="\n"+usb_.error;
    else {
        const auto& monitor=*hardware_.monitor;
        const bool held=monitor.physical_ptt();
        if(held)status+="\nMicrophone PTT · holding dials and power until release";
        else if(!ready_)status+="\nWait before PTT · "+monitor.status();
        else if(!best)status+="\nParked · 440.000 MHz FM · TSQL";
        else if(plan.receive_only)status+="\nRX only · keep PTT released";
        else if(op=="so50-tone"&&!external_operator_)status+="\nManual PTT 2 s if needed · then select FM voice";
        else if(plan.profile==RigProfile::ssb_voice||plan.profile==RigProfile::fm_voice)
            status+="\nIC-7100 tuned · radio mic and PTT";
        else if(!plan.receive_only&&monitor.usb_mod_level()==0)status+="\nUSB MOD muted · RX only";
        else if(plan.operator_ptt)status+="\nUSB audio · manual PTT";
        else if(!sending&&zero_po&&!plan.receive_only)status+="\nRX · last TX PO 0/255 · verify RF separately";
        else status+="\n"+monitor.status();
        detail+="\n"+usb_.port+" · "+usb_.pcm;
        if(setup()) {
            std::string live;
            if(sending&&monitor.transmit_ready()) {
                if(const auto meters=monitor.meter_status();!meters.empty())live+=meters+"\n";
            }
            if(best&&plan.profile==RigProfile::data&&!plan.receive_only)live+="USB MOD "+raw(monitor.usb_mod_level())+" · ";
            readings=live+playback_level(mixer_)+"\n"+readings;
        }
    }
    if(tracking_&&release_result_==RadioRelease::unknown)status+="\n"+release_note(*release_result_);
    else if(tracking_&&!usb_&&release_result_==RadioRelease::released)status+="\n"+release_note(*release_result_);
    if(!error_.empty())status+=" · "+error_;
    if(!screensaver_&&!observing_)status+=survey_.export_summary(predictions_,utc);
    if(!best||plan.receive_only)detail="Keep physical PTT released. "+detail;
    if(!predictions_.warnings.empty())detail="Check saved predictions. "+detail;
    f(F::legacy_sat_detail).text=readings+detail;
}

bool SatellitePanel::can_send() const {
    return send_disabled_reason().empty();
}
std::string_view SatellitePanel::send_disabled_reason() const {
    const auto& operation=f(F::legacy_sat_operation).selected;
    if(operation=="maintain")return "Maintaining predictions is receive-only.";
    if(external_operator_)return "Another modem controls the satellite radio.";
    if(scan_)return "Stop the receive scan before transmitting.";
    if(!visible_)return "Open the Satellite tab to use satellite tracking.";
    if(!tracking()||dirty_||!ready_||!target_||!usb_||plan_.profile!=RigProfile::data) {
        if(operation=="voice"||operation=="fm"||operation=="ssb")
            return "Satellite operation is set to Voice. Select Morse / data to transmit text.";
        if(operation=="beacon")return "Beacon monitoring is receive-only.";
        if(operation=="so50-tone")return "The SO-50 arm tone uses manual PTT. Select Morse / data to transmit text.";
        if(!tracking())return "Start satellite tracking before transmitting.";
        if(dirty_)return "Wait for satellite tuning to update.";
        if(!usb_)return "Waiting for the radio audio device.";
        if(!target_)return "Waiting for an eligible satellite pass.";
        if(!ready_)return "Waiting for the radio to confirm satellite tuning.";
        return "The current satellite mode does not support data transmission.";
    }
    if(plan_.receive_only)return "The current satellite path is receive-only.";
    if(!plan_.tx_power_watts)return "No transmit power is available for this satellite path.";
    if(!hardware_.monitor->tuned(*target_))return "Waiting for the radio to confirm satellite tuning.";
    if(!hardware_.monitor->usb_mod_level().value_or(0))return "Check the radio's USB MOD level. It is muted or unconfirmed.";
    return {};
}
std::string SatellitePanel::receive_wait_reason() const {
    if(observing_)return "Map only · Matrix controls tuning";
    if(!tracking_)return "Tracking stopped · Start tracking to resume RX";
    if(!usb_)return usb_.error.empty()?"Looking for the IC-7100 USB audio device…":usb_.error;
    if(hardware_.monitor&&hardware_.monitor->physical_ptt())return "Microphone PTT held · RX paused";
    if(!target_)return "No eligible pass · RX idle";
    return "Waiting for IC-7100 tuning confirmation…";
}
Monitor::FtCorrector SatellitePanel::ft_corrector() const {
    if(!ready_||!target_||plan_.legacy_if_hz||plan_.profile==RigProfile::fm_voice||
       f(F::legacy_sat_operation).selected=="beacon")return {};
    return Monitor::ft_corrector(hardware_.monitor,*target_);
}
bool SatellitePanel::configure(legacy::Settings& settings,bool sending) {
    if((f(F::legacy_sat_operation).selected=="maintain"&&sending)||!tracking()||!usb_||!target_||!ready_||!hardware_.monitor||
       hardware_.monitor->connection_epoch()!=radio_epoch_||(sending&&!can_send()))return false;
    if(sending) {
        const auto& mode=catalog()[*target_];
        const auto orbit=orbits_.find(mode.norad);
        if(orbit==orbits_.end())return false;
        const auto position=adjusted_position(orbit->second,last_utc_,site_,tracking_fit(mode.norad,last_utc_));
        if(!position||!transmit_elevation_allowed(position->elevation_deg)) {
            error_="Transmission requires the satellite at or above the geometric horizon";
            return false;
        }
    }
    if(sending&&refresh_predictions(last_utc_,true)) {
        error_="Prediction changed · wait for updated tuning before transmitting";
        return false;
    }
    settings.device=usb_.pcm;settings.exclusive=true;settings.minimum_hardware_rate=48000;
    settings.ft_tone_hz.clear();
    settings.satellite_if={};
    settings.if_offsets.clear();
    settings.mono=!sending;
    settings.channel_mode=sending?audio::ChannelMode::stereo:audio::ChannelMode::left_mono;
    if(!sending) {
        const auto& op=f(F::legacy_sat_operation).selected;
        const bool passive=op=="maintain"||(op=="beacon"&&direct_carrier(catalog()[*target_]));
        if(plan_.legacy_if_hz) {
            settings.satellite_if=Monitor::legacy_if_tuning(hardware_.monitor,passive);
            settings.if_offsets=if_offsets_;
        }
        if(passive) {
            // Session prioritizes a dated capture observer over its older
            // timed callback. Tap the one it will actually invoke, keeping
            // the waterfall observer and its original timestamps intact.
            if(settings.satellite_if)settings.observer=
                [radio=hardware_.monitor,prior=std::move(settings.observer)]
                    (std::span<const float> samples,std::uint32_t rate) {
                // Session delivers discontinuities through the basic observer
                // even when the dated IF callback owns all sample blocks.
                if(samples.empty())radio->audio({},rate);
                if(prior)prior(samples,rate);
            };
            if(settings.satellite_if&&settings.if_observer)settings.if_observer=
                [radio=hardware_.monitor,prior=std::move(settings.if_observer)]
                    (std::span<const float> samples,auto slices,auto end,auto timing) {
                const auto pair=legacy::detail::clock_pair();
                if(pair.reliable)radio->audio(samples,legacy::sample_rate,
                    std::chrono::duration<double>(pair.wall.time_since_epoch()+(end-pair.steady)).count(),slices);
                else radio->audio({},legacy::sample_rate);
                // Only the narrower numeric detectors need the half steps.
                // Avoid duplicating the full set of live text decoders.
                std::array<audio::IfSlice,audio::IfSlice::max_adjacent> browser{};
                const auto last=std::copy_if(slices.begin(),slices.end(),browser.begin(),
                    [](const auto& slice){return slice.offset_hz%audio::IfSlice::browser_step==0;});
                prior(samples,std::span(browser.begin(),last),end,timing);
            };
            else if(settings.capture_observer)settings.capture_observer=
                [radio=hardware_.monitor,prior=std::move(settings.capture_observer)]
                    (std::span<const float> samples,std::uint32_t rate,auto end,auto timing) {
                radio->audio(samples,rate);
                prior(samples,rate,end,timing);
            };
            else settings.timed_observer=[radio=hardware_.monitor,prior=std::move(settings.timed_observer)]
                    (std::span<const float> samples,std::uint32_t rate,auto end) {
                radio->audio(samples,rate);
                if(prior)prior(samples,rate,end);
            };
        }
        return true;
    }
    // A queued UTC slot may outlive the pass or the plugged-in USB device.
    // Keep callback ownership independent of the panel and recheck after open.
    const auto radio=hardware_.monitor;
    auto lease=lease_=std::make_shared<LivePass>(*radio);
    if(!radio->tuned(*target_))return false;
    const auto& op=f(F::legacy_sat_operation).selected;
    if(settings.ft_slot&&(op=="ft4"||op=="ft8")) {
        const auto& m=catalog()[*target_];
        const auto& orbit=orbits_.at(m.norad);
        const auto start=std::chrono::duration<double>(settings.ft_slot->utc.time_since_epoch()).count();
        const auto fit=tracking_fit(m.norad,last_utc_);
        const double end=start+std::chrono::duration<double>(legacy::FtSlot::period(settings.config.mode)).count();
        const auto slot_start=adjusted_position(orbit,start,site_,fit);
        if(!slot_start||!transmit_elevation_allowed(slot_start->elevation_deg)) {
            error_="FT transmission must start at or above the geometric horizon";
            return false;
        }
        if(!orbit.published()&&!survey_.receive_orbit(m.norad,end)) {
            error_="Checked prediction expires during this slot · wait for updated tuning";
            return false;
        }
        auto pos=adjusted_position(orbit,last_utc_,site_,fit);
        if(!pos)return false;
        // Undo only Doppler. Preserve the selected cursor, translator trim
        // and sideband. The RF step already covers the complete reservation.
        const auto trim=calibration(*target_,last_utc_,1-pos->range_rate_km_s/299792.458);
        pos->range_rate_km_s=0;
        const double tx_lo=m.geostationary()?geo_.tx_lo_hz:0.;
        const auto nominal=radio_plan(m,*pos,op,settings.config,offset_,
            ui::satellite_power_selection(f(F::legacy_sat_power).selected).value_or(TxPower{}),std::stod(f(F::legacy_sat_gain).selected),
            trim,{},station_converters(),false,receive_shoulder(),pinned_uplink_hz_);
        if(!nominal||nominal->receive_only||nominal->tx_lsb!=plan_.tx_lsb)return false;
        if(auto path=ft_uplink(orbit,site_,fit,*nominal,settings.config,start,tx_lo)) {
            settings.ft_tone_hz=std::move(path->tone_hz);
            plan_.tx_dial_hz=path->dial_hz;
            lease->fixed_split=plan_;
            const auto [low,high]=std::ranges::minmax(settings.ft_tone_hz);
            lease->tracking="TX Doppler · fixed "+mhz(path->dial_hz)+" MHz · tone 0 "+
                fixed(low)+"–"+fixed(high)+" Hz";
            // The next ordinary poll may be after the playback preflight.
            // Publish this paired dial first. begin_transmit then verifies
            // the applied split before keying the rig.
            radio->tune(*target_,plan_,0,true,0,usb_.port);
        } else {
            // A very fast FT8 pass can exceed the useful SSB passband.
            // Never clip the sweep or apply it on top of a moving TX dial.
            lease->tracking="TX Doppler · stepped radio tuning (audio sweep unavailable)";
        }
        const auto tone=settings.config.carrier_hz;
        lease->tracking+="\nTone 0 targets at relay · up "+mhz(tx_lo+nominal->tx_dial_hz+(nominal->tx_lsb?-tone:tone))+
                         " · down "+mhz((m.geostationary()?geo_.rx_lo_hz:0.)+nominal->rx_dial_hz+tone)+" MHz";
    }
    double permitted_watts=*plan_.tx_power_watts;
    if(plan_.track_tx_power) {
        const auto selected=ui::satellite_power_selection(f(F::legacy_sat_power).selected).value_or(TxPower{});
        const auto& mode=catalog()[*target_];
        permitted_watts=ic7100_planned_watts(plan_.tx_dial_hz,
            power_watts(selected,mode.uplink_hz,90.,PowerRamp::legacy),selected);
    }
    // All software-keyed Legacy sends here are linear DATA. Keep a
    // selected digital boost separate from a physical mixer increase.
    const auto volume=settings.transmit_gain;
    const bool native=hardware_.native_mixer&&usb_.port!=matrix_ui::virtual_ic7100_port&&
        !virtual_source_&&volume>0&&volume<=1.;
    const bool linear_auto=native&&matrix_ui::ic7100_satellite_drive_allowed(plan_.track_tx_power,volume);
    // The two complementary Olivia/Contestia windows sum to .5. Bring
    // their peak bound to the same .8 as Morse, PSK and FT in this one
    // playback settings copy. Never compound an operator boost.
    const bool normalize=linear_auto&&legacy::is_mfsk(settings.config.mode);
    if(normalize)settings.transmit_gain=volume*(.8/.5);
    settings.playback_ready=[radio,lease,device=usb_,discover=hardware_.discover,playback=hardware_.playback,
                             native,linear_auto,mode=*target_,watts=permitted_watts](std::stop_token stop) {
        if(stop.stop_requested()||!lease->current(*radio)||discover(device.port,device.serial)!=device)return false;
        lease->playback=playback(device);
        if(lease->playback.muted)throw std::runtime_error("IC-7100 USB playback is muted");
        if(!radio->begin_transmit(mode,watts))return false;
        lease->usb_mod=radio->usb_mod_level();
        lease->playback=matrix_ui::ic7100_prepare_drive(device,lease->mixer_lease,lease->playback,lease->usb_mod,
                                                       native,linear_auto);
        // The monitor owns the last pre-key check. Avoid self-ownership
        // and reject even a brief reconnect between two GUI polls.
        lease->keyed=lease->current(*radio)&&!stop.stop_requested()&&radio->key_transmit(
            TransmitKeying::civ,stop,[lease,monitor=radio.get(),device,discover,playback] {
                if(!lease->current(*monitor)||discover(device.port,device.serial)!=device)return false;
                const auto actual=playback(device);
                return matrix_ui::ic7100_playback_matches(device,lease->playback,
                    discover(device.port,device.serial),actual);
            });
        return lease->keyed;
    };
    settings.playback_heartbeat=[radio,lease]{return lease->current(*radio)&&radio->transmit_heartbeat();};
    settings.playback_finish=[radio,lease,history=history_,mode=*target_,serial=usb_.serial,
                              power=power_target(*plan_.tx_power_watts,plan_.tx_dial_hz),volume,normalize] {
        radio->transmitting(false);
        lease->valid.store(false);
        const bool restored=lease->mixer_lease.restore();
        if(lease->keyed) {
            const auto peaks=radio->meter_peaks();
            const auto text="Last TX · "+std::string(catalog()[mode].name)+" · "+power+" · audio "+
                fixed(100*volume,volume<.01?2:0)+"%"+(normalize?" · MFSK ×1.6":"")+"\n"+
                "Raw peaks · PO "+raw(peaks.forward)+" · ALC "+raw(peaks.alc)+" · uncalibrated\n"+
                "TX USB MOD "+raw(lease->usb_mod)+" · "+playback_level(lease->playback)+"\n"+
                (lease->tracking.empty()?std::string{}:lease->tracking+"\n");
            std::lock_guard lock(history->mutex);
            history->detail=text;history->serial=serial;
            history->zero_po_target=peaks.forward==0?std::optional(mode):std::nullopt;
        }
        if(const auto error=radio->transmit_error();!error.empty())throw std::runtime_error(error);
        if(!restored)throw std::runtime_error("Check IC-7100 PCM level. Mixer restoration failed.");
    };
    return true;
}
}
