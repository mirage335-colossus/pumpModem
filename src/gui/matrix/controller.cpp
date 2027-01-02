#include "controller.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"
#include "datapump/capture_observer.hpp"
#include "datapump/matrix/console_if.hpp"
#include "datapump/satellite/uplink.hpp"

#include "../audio_controls.hpp"
#include "../if_browser.hpp"
#include "datapump/legacy/clock_pair.hpp"
#include "datapump/legacy/if_capture.hpp"
#include "../oscillator_access.hpp"
#include "../fhss_profile.hpp"
#include "../launch_command.hpp"
#include "../plot_render.hpp"
#include "../service_queue.hpp"
#include "../satellite_scale.hpp"
#include "../satellite_power.hpp"
#include "activity_window.hpp"
#include "message_history.hpp"
#include "pending_updates.hpp"
#include "pass_recording.hpp"
#include "transmit_recording.hpp"
#include "saved_pass.hpp"
#include "screen.hpp"
#include "satellite_panel.hpp"
#include "satellite_calibration.hpp"
#include "satellite_capture.hpp"
#include "transmit_quiet.hpp"
#include "transmit_timing.hpp"
#include "test_suite_batch.hpp"
#include "test_suite_failures.hpp"
#include "waterfall.hpp"
#include "tone_scope.hpp"
#include "datapump/attachment.hpp"
#include "datapump/compression.hpp"
#include "datapump/crypto.hpp"
#include "datapump/runtime.hpp"
#include "datapump/clock_sync.hpp"
#include "datapump/qr.hpp"
#include "datapump/execution.hpp"
#include "datapump/helper_carrier.hpp"
#include "datapump/matrix/fm.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/radio.hpp"
#include "datapump/matrix/preview.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/matrix/workspace.hpp"
#include "datapump/resampler.hpp"
#include "datapump/tuning.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cstddef>
#include <cmath>
#include <deque>
#include <fstream>
#include <iomanip>
#include <locale>
#include <limits>
#include <mutex>
#include <numbers>
#include <random>
#include <sstream>
#include <utility>

namespace datapump::gui::matrix_ui {
namespace {
using namespace ui;
using datapump::matrix::Compute;
using datapump::matrix::OscillatorEnvironment;
using datapump::matrix::Waveform;
// Listen on the Matrix channel on entry. The FT survey is an explicit
// diagnostic operation, and neither operation arms a message.
constexpr char satellite_entry_operation[]="track";
constexpr std::size_t field_count=static_cast<std::size_t>(Field::count);
constexpr std::string_view live_status_prefix="Live - ";
std::string_view compute_name(Compute compute) {
    switch(compute) {
    case Compute::cpu:return "CPU only";
    case Compute::gpu:return "GPU only";
    case Compute::automatic:return "Automatic";
    }
    return "Automatic";
}
unsigned workspace_percent(std::string_view selected) {
    if(selected=="ram-25")return 25;
    if(selected=="ram-50")return 50;
    if(selected=="ram-75")return 75;
    return 0; // Auto uses the shared default reservation.
}
std::string workspace_size_text(std::uint64_t bytes) {
    constexpr double mib=1024.*1024.;
    const bool gib=bytes>=1024ULL*1024ULL*1024ULL;
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text<<std::fixed<<std::setprecision(gib?1:0)
        <<(static_cast<double>(bytes)/(gib?mib*1024.:mib))<<(gib?" GiB":" MiB");
    return text.str();
}
std::optional<SpreadTestSuite> selected_suite(Command command) {
    constexpr auto first_false=static_cast<std::size_t>(Command::matrix_run_false_hf);
    constexpr auto all_false=static_cast<std::size_t>(Command::matrix_run_false_all_suites);
    static_assert(all_false-first_false==spread_test_suites.size());
    if(command>=Command::matrix_run_false_hf&&command<Command::matrix_run_false_all_suites)
        return spread_test_suites[static_cast<std::size_t>(command)-first_false];
    if(command==Command::matrix_run_false_all_suites)return SpreadTestSuite::all;
    switch(command) {
    case Command::matrix_run_hf_suite:return SpreadTestSuite::hf;
    case Command::matrix_run_suite:return SpreadTestSuite::hf_gpsdo;
    case Command::matrix_run_hf_mediocre_suite:return SpreadTestSuite::hf_mediocre;
    case Command::matrix_run_clock_suite:return SpreadTestSuite::hf_mediocre;
    case Command::matrix_run_hf_crystal_suite:return SpreadTestSuite::hf_crystal;
    case Command::matrix_run_hf_all_suites:return SpreadTestSuite::hf_all;
    case Command::matrix_run_sub9_tcxo_suite:return SpreadTestSuite::sub9_tcxo;
    case Command::matrix_run_sub9_ocxo_suite:return SpreadTestSuite::sub9_ocxo;
    case Command::matrix_run_eme_ocxo_suite:return SpreadTestSuite::eme_ocxo;
    case Command::matrix_run_eme_xo_suite:return SpreadTestSuite::eme_xo;
    case Command::matrix_run_eme_ic7100_if_suite:return SpreadTestSuite::eme_ic7100_if;
    case Command::matrix_run_eme_cb_lead_in_suite:return SpreadTestSuite::eme_cb_lead_in;
    case Command::matrix_run_eme_ic_lead_in_suite:return SpreadTestSuite::eme_ic_lead_in;
    case Command::matrix_run_acoustic_suite:return SpreadTestSuite::acoustic;
    case Command::matrix_run_eme_all_suites:return SpreadTestSuite::eme_all;
    case Command::matrix_run_acoustic_all_suites:return SpreadTestSuite::acoustic_all;
    case Command::matrix_run_sub9_all_suites:return SpreadTestSuite::sub9_all;
    case Command::matrix_run_vhf_cb_suite:return SpreadTestSuite::vhf_cb;
    case Command::matrix_run_vhf_ic_suite:return SpreadTestSuite::vhf_ic;
    case Command::matrix_run_vhf_gpsdo_suite:return SpreadTestSuite::vhf_gpsdo;
    case Command::matrix_run_uhf_ic_suite:return SpreadTestSuite::uhf_ic;
    case Command::matrix_run_uhf_gpsdo_suite:return SpreadTestSuite::uhf_gpsdo;
    case Command::matrix_run_vhf_uhf_all_suites:return SpreadTestSuite::vhf_uhf_all;
    case Command::matrix_run_all_suites:return SpreadTestSuite::all;
    default:return std::nullopt;
    }
}
std::size_t index(Field field) { return static_cast<std::size_t>(field); }
struct PowerPreset {
    std::string_view id, value, unit, label;
};
constexpr PowerPreset power_presets[]{
    {"100W","100","w","100 W"},{"4W","4","w","4 W"},{"1W","1","w","1 W"},
    {"100mW","100","mw","100 mW"},{"2mW","2","mw","2 mW"},{"1mW","1","mw","1 mW"},
    {"30uW","30","uw","30 uW"},{"1uW","1","uw","1 uW"},
    {"50","50","mw","Sub9kHz 50mW"},{"1500","1500","w","EME 1.5 kW"}
};
constexpr std::string_view zero_doppler="0.000000c";
constexpr std::string_view fixed_doppler_presets[]{zero_doppler,"100 knots","-100 knots",
    "100 mph","-100 mph","100 kph","-100 kph"};
bool fixed_doppler_available(const launch_command::MatrixLinkPatch& settings) {
    return settings.shift_hz.value_or(0.)!=0.&&settings.waveform!="sub9"&&
        (!settings.carrier||!settings.carrier->hz||*settings.carrier->hz>=9000.);
}
double effective_rf_shift(const launch_command::MatrixLinkPatch& settings) {
    const auto nominal=*settings.shift_hz;
    if(!settings.doppler||!fixed_doppler_available(settings))return nominal;
    return std::copysign(tuning::doppler_carrier_hz(std::abs(nominal),tuning::parse_doppler(*settings.doppler)),nominal);
}
std::string fixed_doppler_text(const launch_command::MatrixLinkPatch& settings) {
    if(!settings.doppler||!fixed_doppler_available(settings))return std::string(zero_doppler);
    for(const auto preset:fixed_doppler_presets)
        if(tuning::parse_doppler(preset).canonical==*settings.doppler)return std::string(preset);
    return *settings.doppler;
}
std::string_view observer_method_name(datapump::matrix::ObserverMethod method) {
    using Method=datapump::matrix::ObserverMethod;
    switch(method) {
    case Method::first_tone:return "first-tone search";
    case Method::tone_power:return "tone power search";
    case Method::tone_grid:return "tone grid power";
    case Method::channel_power:return "channel radiometer";
    case Method::wideband:return "wideband radiometer";
    }
    return "observer estimate";
}
std::string observer_duration(double seconds) {
    std::ostringstream out;
    out<<std::defaultfloat<<std::setprecision(4)
        <<(seconds>=1.?seconds:seconds*1000.)<<(seconds>=1.?" s":" ms");
    return out.str();
}
const char* fhss_mode_name(datapump::matrix::FhssMode mode) {
    using Mode=datapump::matrix::FhssMode;
    switch(mode) {
    case Mode::fcc:return "Fake: FCC";
    case Mode::eu:return "Fake: EU";
    case Mode::list:return "Fake: List";
    case Mode::off:return "FHSS off";
    }
    throw std::invalid_argument("Unknown Matrix FHSS mode");
}
struct SuiteHopFields { Field mode, dwell, loss; };
constexpr std::array suite_hop_fields{
    SuiteHopFields{Field::matrix_suite_fhss_4,Field::matrix_suite_dwell_4,Field::matrix_suite_loss_4},
    SuiteHopFields{Field::matrix_suite_fhss_5,Field::matrix_suite_dwell_5,Field::matrix_suite_loss_5},
    SuiteHopFields{Field::matrix_suite_fhss_6,Field::matrix_suite_dwell_6,Field::matrix_suite_loss_6},
    SuiteHopFields{Field::matrix_suite_fhss_7,Field::matrix_suite_dwell_7,Field::matrix_suite_loss_7}};
static_assert(suite_hop_fields.size()==std::tuple_size_v<SuiteFhssRuns>);
bool suite_run_control(Field field) {
    return (field>=Field::matrix_suite_overlap_1&&field<=Field::matrix_suite_overlap_3)||
           field==Field::matrix_suite_ssb_filter||
           (field>=Field::matrix_suite_fhss_4&&field<=Field::matrix_suite_loss_6)||
           (field>=Field::matrix_suite_carrier_1&&field<=Field::matrix_suite_loss_7)||
           (field>=Field::matrix_suite_interference_8&&field<=Field::matrix_suite_interference_family);
}
std::string fhss_description(const datapump::matrix::Profile& p) {
    const auto mode=fhss_mode_name(p.fhss.mode);
    if(!p.fhss.enabled())return mode;
    const auto count=1+(p.block_samples()-1)/p.dwell_samples();
    const auto cadence=p.fractional_dwell()?
        std::to_string(p.groups_per_dwell())+" DATA words per "+std::to_string(p.groups_per_word())+" dwells":
        p.words_per_dwell()>1?std::to_string(p.words_per_dwell())+" DATA words per dwell":
        std::to_string(count)+(count==1?" dwell":" dwells")+" per DATA word";
    auto description=std::string(mode)+" · "+std::to_string(p.fhss.shifts_hz.size())+" RF channels · "+
        launch_command::format_number(p.fhss.dwell_ms/1000.)+" s dwell · "+cadence;
    if(!p.fhss.shifts_hz.empty()) {
        const auto [lo,hi]=std::minmax_element(p.fhss.shifts_hz.begin(),p.fhss.shifts_hz.end());
        description+=p.fhss.range.relative?"\nRelative to RF shift":"\nOriginal dial placement";
        description+=" · "+launch_command::format_number(*lo)+"–"+launch_command::format_number(*hi)+" Hz";
        const auto begin=p.position_begin();
        const auto first=p.transmit_audio_center_hz()+p.position_hz(begin);
        const auto last=p.transmit_audio_center_hz()+p.position_hz(begin+p.position_extent()-1);
        description+="\nNominal RF tone centers "+launch_command::format_number(*lo+first)+"–"+
            launch_command::format_number(*hi+last)+" Hz · "+launch_command::format_number(last-first)+
            " Hz span per hop";
    }
    return description;
}
struct LinkPreset {
    std::string_view id, label, command;
};
constexpr LinkPreset link_presets[]{
    {"acoustic","Acoustic","--tx-power 1W --path-loss-db 4.21 --noise-dbm-hz -73.5 --extra-margin-db 60 "
        "--oscillator crystal --rf-oscillator crystal --spread-preset none "
        "--waveform auto --shift 0 --carrier auto --oscillator-environment auto"},
    {"sub9","Sub9","--tx-power 50mW --path-loss-db 109 --noise-dbm-hz -89 --extra-margin-db 3 "
        "--oscillator gpsdo-xo --rf-oscillator baseband-clock --spread-preset sub9-best "
        "--waveform auto --shift 0 --carrier 8125 --oscillator-environment verified-lock"},
    {"eme","EME","--tx-power 1500W --path-loss-db 186 --noise-dbm-hz -178 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator gpsdo-xo --spread-preset eme-focused "
        "--waveform auto --shift 5.8e+09 --carrier auto --oscillator-environment verified-lock"},
    {"hf","HF","--tx-power 2mW --path-loss-db 140 --noise-dbm-hz -146 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-worst "
        "--waveform auto --shift 3e+07 --carrier auto --oscillator-environment auto"},
    {"vhf","VHF","--tx-power 40W --path-loss-db 200 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-best "
        "--waveform auto --shift 1.44e+08 --carrier auto --oscillator-environment auto"},
    {"uhf","UHF","--tx-power 40W --path-loss-db 200 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-best "
        "--waveform auto --shift 4.5e+08 --carrier auto --oscillator-environment auto"}
};
void choice(FieldState& state,std::string selected,std::initializer_list<std::pair<const char*,const char*>> options) {
    state.selected=std::move(selected);
    for(const auto& [id,label]:options)state.options.push_back({id,label,true});
}
constexpr std::pair<OscillatorEnvironment,std::string_view> oscillator_environments[]{
    {OscillatorEnvironment::automatic,"Auto"},
    {OscillatorEnvironment::steady_room,"Steady room"},
    {OscillatorEnvironment::indoor_hvac,"Indoor HVAC"},
    {OscillatorEnvironment::rapid_thermal,"Rapid thermal change"},
    {OscillatorEnvironment::verified_lock,"Verified GPSDO lock"},
    {OscillatorEnvironment::offset_only,"Offset only"},
};
std::string environment_interval(double seconds) {
    if(seconds>=60.&&std::fmod(seconds,60.)==0.)
        return launch_command::format_number(seconds/60.)+" min";
    return launch_command::format_number(seconds)+" s";
}
bool hop_bound(Field f) {
    return f==Field::transceiver_fhss_lower||f==Field::transceiver_fhss_upper;
}
bool hop_control(Field f) {
    return hop_bound(f)||f==Field::matrix_fhss||f==Field::matrix_fhss_dwell||f==Field::matrix_fhss_list;
}
bool link_declaration(Field field) {
    return hop_bound(field)||field==Field::matrix_profile||field==Field::matrix_fhss||field==Field::matrix_fhss_dwell||
        (field>=Field::matrix_clock_accuracy&&field<=Field::matrix_audio_error)||
        (field>=Field::matrix_link_loss&&field<=Field::matrix_link_carrier_slew)||
        field==Field::matrix_link_tuned_rf_error||field==Field::matrix_link_if_frequency||
        field==Field::matrix_link_if_oscillator||field==Field::matrix_link_capture||field==Field::matrix_link_doppler||
        field==Field::matrix_mfsk_message_words;
}
bool conditional_carrier_motion(const datapump::matrix::LinkPlan& plan) {
    return plan.search.long_carrier_wander_hz>0.f&&!plan.search.carrier_slew_hz_per_second;
}
bool manual_link_geometry(Field field) {
    return field==Field::matrix_copies||field==Field::matrix_hold||field==Field::matrix_hopping||
        field==Field::matrix_position_pool||field==Field::matrix_shift;
}
bool satellite_link_field(Field f) {
    if(manual_link_geometry(f)||hop_bound(f))return true;
    switch(f) {
    case Field::matrix_radio_fsk:case Field::matrix_radio_fsk_unit:
    case Field::matrix_link_loss:case Field::matrix_link_reserve:
    case Field::matrix_link_noise:case Field::matrix_link_baseband:
    case Field::matrix_link_shift_oscillator:case Field::matrix_link_spread:
    case Field::matrix_link_rf_shift:case Field::matrix_link_doppler:
    case Field::matrix_link_carrier:case Field::matrix_fhss:case Field::matrix_fhss_dwell:
    case Field::matrix_link_capture:case Field::matrix_link_if_frequency:
    case Field::matrix_link_preset:case Field::matrix_link_command:
    case Field::matrix_link_environment:case Field::matrix_link_rf_environment:
    case Field::matrix_link_carrier_slew:case Field::matrix_link_tuned_rf_error:
    case Field::matrix_profile:case Field::matrix_mfsk_message_words:return true;
    default:return false;
    }
}
bool manual_simulation_parameter(Field field) {
    return field==Field::matrix_carrier||field==Field::matrix_drift||field==Field::matrix_clock||
        field==Field::matrix_spread||field==Field::matrix_delay;
}
bool manual_simulation_search_parameter(Field field) {
    return field==Field::matrix_carrier_radius||field==Field::matrix_energy_aperture||
        field==Field::matrix_clock_trial||field==Field::matrix_drift_trial;
}
constexpr std::array manual_search_controls{Field::matrix_carrier_radius,Field::matrix_energy_aperture,
    Field::matrix_clock_trial,Field::matrix_drift_trial,Field::matrix_start_mode,Field::matrix_search_kind,
    Field::matrix_start_window,Field::matrix_covariance_mode,Field::matrix_covariance_width,
    Field::matrix_covariance_delay};
bool manual_search_control(Field field) {
    return std::ranges::find(manual_search_controls,field)!=manual_search_controls.end();
}
std::string_view channel_id(datapump::matrix::Channel channel) {
    using datapump::matrix::Channel;
    switch(channel) {
        case Channel::flat:return "flat";
        case Channel::two_ray:return "two-ray";
        case Channel::diffuse:return "diffuse";
        case Channel::bounded_rays:return "bounded";
    }
    return "flat";
}
std::string simulation_description(const datapump::matrix::Simulation& simulation,
                                   const datapump::matrix::Search& search,std::string_view acquisition,
                                   bool receiver_overrides) {
    const auto law=simulation.channel==datapump::matrix::Channel::flat?"flat":
        simulation.channel==datapump::matrix::Channel::diffuse?"Gaussian rays":
        simulation.channel==datapump::matrix::Channel::bounded_rays?"bounded rays":"two-ray";
    const auto number=[](double value) {
        std::ostringstream text;
        text<<std::setprecision(6)<<(value==0.?0.:value);
        return text.str();
    };
    std::string text=simulation.oscillators?(simulation.oscillators->wander?"Declared":"Stationary control"):"Manual";
    if(simulation.automatic_tuning)text+=" · Automatic receiver tuning";
    if(simulation.radio_restart)
        text+=" · RF restart after "+number(simulation.radio_restart->duration_seconds)+" s off";
    text+=" · ";text+=law;
    text+=" · "+number(simulation.spread_hz)+" Hz / "+number(simulation.delay_ms)+" ms";
    text+=" · E/N₀ "+number(simulation.block_en0_db)+" dB";
    if(search.configured_start)text+=" · Aligned diagnostic";
    if(acquisition=="coarse")text+=" · Coarse acquisition diagnostic";
    if(search.fine_phase_search)text+=" · Fine-phase acquisition diagnostic";
    if(search.long_diffuse_projection)text+=" · Doppler-weighted FFT";
    if(search.long_diffuse_translations)text+=" · 3 carrier trials";
    if(search.carrier_slew_hz_per_second) {
        text+=" · Bounded carrier slew ≤"+number(*search.carrier_slew_hz_per_second)+" Hz/s";
    } else if(search.long_carrier_wander_hz>0) {
        text+=(acquisition=="trajectories"?" · Diagnostic carrier trajectories ±":" · Automatic carrier trajectories ±")+
            number(search.long_carrier_wander_hz)+" Hz";
    }
    if(receiver_overrides)text+=" · Receiver overrides active";
    text+=" · ";text+=compute_name(search.compute);
    if(const auto& model=simulation.oscillators) {
        const auto phase=model->phase_rad_sqrt_s*180./std::numbers::pi;
        text+="\nClock ±"+number(model->clock_bound_ppm)+" ppm";
        text+=" · RF shift "+launch_command::format_matrix_rf_shift(model->shift_hz);
        if(model->shift_hz!=0.) {
            const auto ppm=model->shared_reference?model->clock_bound_ppm:model->rf_bound_ppm;
            text+=" ±"+number(ppm)+" ppm";
            text+=model->shared_reference?" shared":" independent";
        }
        if(model->tuned_rf_error_hz)
            text+=(simulation.automatic_tuning?" · Post-tune search ±":" · External RX tuning ±")+
                number(*model->tuned_rf_error_hz)+" Hz";
        text+=" · Phase diffusion "+number(phase)+"°/√s";
        if(model->wander)text+=model->carrier_slew_hz_per_second?" · Aperiodic oscillator stress":" · Daily oscillator stress";
    } else {
        text+="\nCarrier "+number(simulation.carrier_hz)+" Hz";
        text+=" · Drift "+number(simulation.drift_hz_per_second)+" Hz/s";
        text+=" · Clock "+number(simulation.clock_ppm)+" ppm";
    }
    return text;
}
std::optional<Waveform> waveform_choice(std::string_view id) {
    if(id=="auto")return {};
    return datapump::matrix::parse_waveform(id);
}
std::string waveform_description(const datapump::matrix::Profile& profile) {
    auto description=launch_command::format_number(profile.fsk_rate_hz())+" Hz rate / "+
        launch_command::format_number(profile.tone_spacing_hz())+" Hz spacing";
    if(profile.coded_mfsk)
        description+=" · independently keyed MFSK · "+launch_command::format_number(profile.tone_samples()/profile.iq_rate_hz())+
            " s per tone";
    return description;
}
void write_airtime(std::ostream& output,double seconds) {
    if(seconds>=86400.)output<<seconds/86400.<<" d";
    else if(seconds>=3600.)output<<seconds/3600.<<" h";
    else output<<seconds<<" s";
}
std::optional<double> unit_value_to_watts(std::string_view text,std::string_view unit,bool allow_zero) {
    try {
        std::size_t used=0;
        const auto value=std::stod(std::string(text),&used);
        if(used!=text.size())return {};
        if(unit=="w")return value;
        if(unit=="mw")return value/1000.;
        if(unit=="uw")return value/1'000'000.;
        if(unit=="dbm") {
            if(allow_zero&&value==-std::numeric_limits<double>::infinity())return 0.;
            return std::pow(10.,(value-30.)/10.);
        }
    } catch(const std::exception&) {}
    return {};
}
std::string watts_to_unit(double watts,std::string_view unit) {
    if(unit=="dbm") {
        if(watts==0)return "-inf";
        if(watts>0&&std::isfinite(watts))return launch_command::format_number(10.*std::log10(watts)+30.);
        return std::to_string(10.*std::log10(watts)+30.);
    }
    const auto value=unit=="uw"?watts*1'000'000.:unit=="mw"?watts*1000.:watts;
    return std::isfinite(value)?launch_command::format_number(value):std::to_string(value);
}
std::string power_triplet(double watts) {
    std::ostringstream text;
    if(watts==0)return "0 W / 0 mW / -inf dBm";
    text<<std::setprecision(6)<<watts<<" W / "<<watts*1000<<" mW / "
        <<10.*std::log10(watts)+30<<" dBm";
    return text.str();
}
std::string radio_report_text(const datapump::matrix::RadioPower& power,
                              const datapump::matrix::RadioDriveReport& report) {
    std::ostringstream text;
    text<<(power.carrier?"Console carrier calibrated transmit estimate\n":
        power.helper?"Helper calibrated transmit estimate\n":"Helper-off calibrated transmit estimate\n")
        <<"Requested FSK: "<<power_triplet(power.fsk_watts)<<"\n"
        <<"Requested shaped cover: "<<power_triplet(power.cover_watts)<<"\n"
        <<"Composite mean: "<<power_triplet(report.composite_mean_watts)<<"\n";
    if(power.carrier) {
        if(report.helper_mean_watts)text<<"Estimated carrier mean: "<<power_triplet(*report.helper_mean_watts)<<"\n";
        text<<"Composite PEP upper bound: "<<power_triplet(report.reconstructed_pep_watts)<<"\n";
    } else {
        text<<"Sampled composite peak: "<<power_triplet(report.sampled_peak_watts)<<"\n"
            <<"Reconstructed PEP: "<<power_triplet(report.reconstructed_pep_watts)<<"\n";
    }
    text<<"Calibrated radio PEP reference: "<<power_triplet(report.calibrated_pep_watts)<<"\n";
    if(power.helper) {
        text<<"Requested Helper: high pilot "<<power.helper->high_pilot_to_data_db
            <<" dB / DATA · auxiliary ";
        if(power.helper->auxiliary_to_data_db)
            text<<*power.helper->auxiliary_to_data_db<<" dB / DATA";
        else text<<"Off";
        text<<" · lead "<<power.helper->lead_seconds<<" s · tail "<<power.helper->tail_seconds<<" s\n"
            <<"Protected-band stray limit: "<<power.helper_stray_limit_db<<" dB / DATA\n";
        if(report.helper_mean_watts)
            text<<"Modeled Helper mean: "<<power_triplet(*report.helper_mean_watts)<<"\n";
        else text<<"Modeled Helper mean: unavailable\n";
        if(report.helper_stray_db)
            text<<"Modeled protected-band stray: "<<*report.helper_stray_db<<" dB / DATA\n";
        else text<<"Modeled protected-band stray: unavailable\n";
    }
    if(report.supported)
        text<<"Nominal full-scale peak drive at 100% TX Volume: "<<std::setprecision(4)
            <<100.*report.full_scale_peak_fraction<<"%\n";
    else
        text<<"Required full-scale peak drive: unavailable\n";
    text<<(report.supported?"Supported": "Unsupported")<<" · "<<report.status;
    return text.str();
}
}

struct Controller::Impl {
    using ReplayClock=std::chrono::steady_clock;
    explicit Impl(std::function<bool()> acquire,bool simulationOnly,SuiteResources resources,
                  const std::shared_ptr<const SatelliteHardware>& station):
        acquire_audio(std::move(acquire)),resource_history(std::move(resources)),simulation_only(simulationOnly),
        satellites(fields,station?*station:SatelliteHardware{}) {
        auto& queued=fields[index(Field::satellite_queued_message)];
        queued.visible=false;
        queued.text_tone=ui::TextTone::muted;
        auto& operation=fields[index(Field::matrix_source)];
        choice(operation,simulationOnly?"simulation":"live",
            {{"simulation","Simulation"},{"live","Live audio"},{"duplex","Live duplex audio"}});
        if(simulationOnly)for(auto& option:operation.options)option.enabled=option.id=="simulation";
        choice(fields[index(Field::matrix_editor_mode)],"text",{{"text","Text"},{"bits","Raw bits"},{"file","File"}});
        choice(fields[index(Field::matrix_qr_brightness)],"dark",{{"normal","Normal"},{"dim","Dim"},
            {"dark","Dark"},{"off","Off"}});
        auto& preset=fields[index(Field::matrix_link_preset)];
        choice(preset,"select",{{"select","Select preset"}});
        for(const auto& option:link_presets)
            preset.options.push_back({std::string(option.id),std::string(option.label)});
        fields[index(Field::matrix_header_status)].text=simulationOnly?"Matrix simulation ready":"Matrix idle";
        choice(fields[index(Field::matrix_scope_view)],"auto",{{"auto","Auto"},{"input","Captured I/Q"},
               {"tones","Decoded tones"},{"transmit","Transmit output"}});
        transmit_waterfall.set_view(WaterfallView::fft_power);
        choice(fields[index(Field::matrix_quiet_slots)],std::to_string(datapump::matrix::default_quiet_slots),
               {{"1","1"},{"2","2"}});
        fields[index(Field::matrix_mfsk_message_words)].text="Auto";
        auto& lead_in=fields[index(Field::matrix_preamble_repeats)];
        choice(lead_in,"auto",{{"auto","Auto"},{"0","Off"}});
        lead_in.display_text="Auto · Off";
        for(unsigned i=1;i<=datapump::matrix::max_acquisition_repeats;++i) {
            auto value=std::to_string(i);
            lead_in.options.push_back({value,value});
        }
        lead_in.enabled=false;
        fields[index(Field::matrix_gpu)].checked=true;
        choice(fields[index(Field::matrix_start_mode)],"blind",{{"blind","Blind UTC acquisition"},{"aligned","Aligned diagnostic"}});
        choice(fields[index(Field::matrix_hopping)],"off",{{"off","Off"},{"hop04","0.4 s two-tone hopping"}});
        choice(fields[index(Field::matrix_search_kind)],"automatic",{{"automatic","Automatic"},{"coarse","Coarse"},
            {"fine","Fine phase acquire"},{"trajectories","Carrier trajectories"}});
        choice(fields[index(Field::matrix_covariance_mode)],"off",{{"off","Off"},{"on","On"}});
        choice(fields[index(Field::matrix_radio_mode)],"off",{{"off","Off · existing 0.7 transmit path"},{"calibrated","Radio calibrated"}});
        choice(fields[index(Field::matrix_radio_fsk_unit)],"mw",{{"w","W"},{"mw","mW"},{"uw","uW"},{"dbm","dBm"}});
        choice(fields[index(Field::matrix_radio_cover_unit)],"mw",{{"w","W"},{"mw","mW"},{"dbm","dBm"}});
        choice(fields[index(Field::matrix_radio_reference_unit)],"w",{{"w","W"},{"mw","mW"},{"dbm","dBm"}});
        choice(fields[index(Field::matrix_carrier_power)],"0",{{"0","Off"},{"1500","1.5 kW"},{"100","100 W"},
            {"40","40 W"},{"10","10 W"},{"4","4 W"},{"1","1 W"},{"0.1","100 mW"},{"0.002","2 mW"},{"0.001","1 mW"}});
        choice(fields[index(Field::matrix_carrier_ratio)],"90",{{"10","10 dB"},{"20","20 dB"},{"40","40 dB"},
            {"60","60 dB"},{"80","80 dB"},{"90","90 dB"}});
        choice(fields[index(Field::matrix_aux_only)],"Off",{{"Off","Off"},{"+3dB","+3dB"},{"-3dB","-3dB"},
            {"-20dB","-20dB"},{"40W","40W"},{"4W","4W"},{"100mW","100mW"},{"2mW","2mW"}});
        choice(fields[index(Field::matrix_helper_tx)],"off",{{"off","Off"},{"on","On · experimental Helper waveform"}});
        choice(fields[index(Field::matrix_helper_aux_mode)],"off",{{"off","Off"},{"on","On"}});
        choice(fields[index(Field::matrix_helper_live_assist)],"off",{{"off","Off"},{"on","On · guarded receiver assistance"}});
        choice(fields[index(Field::matrix_helper_sim_assist)],"off",{{"off","Off"},{"on","On · guarded receiver assistance"}});
        choice(fields[index(Field::matrix_helper_live_tx)],"off",{{"off","Off"},{"on","On · calibrated Helper composite"}});
        auto& waveform=fields[index(Field::matrix_profile)];
        choice(waveform,"auto",{{"auto","Auto"}});
        for(const auto variant:datapump::matrix::supported_waveforms)
            waveform.options.push_back({std::string(datapump::matrix::waveform_id(variant)),
                                        std::string(datapump::matrix::waveform_label(variant))});
        choice(fields[index(Field::matrix_position_pool)],"wide",{{"wide","Standard position pool"},{"guarded","HF guarded · 128 positions"}});
        choice(fields[index(Field::matrix_compute)],"automatic",{{"automatic","Default (fastest)"},{"cpu","CPU only"},{"gpu","GPU only"}});
        choice(fields[index(Field::matrix_workspace)],"auto",{{"auto","Auto · 75% available"},
            {"ram-25","25% available"},{"ram-50","50% available"},{"ram-75","75% available"}});
        choice(fields[index(Field::matrix_device)],"",{{"","System default"}});
        fields[index(Field::transceiver_fhss_lower)].text="0";
        fields[index(Field::transceiver_fhss_upper)].text="Auto";
        auto& volume=fields[index(Field::matrix_volume)];
        volume.options=audio_controls::volume_options();
        volume.selected="100";
        choice(fields[index(Field::matrix_simulation_model)],"declared",
            {{"declared","Declared"},{"restart","Declared · Radio restart"},
                {"stationary","Stationary control"},{"manual","Manual"}});
        choice(fields[index(Field::matrix_channel)],"diffuse",{{"flat","Flat"},{"two-ray","Two-ray"},
            {"diffuse","Gaussian rays"},{"bounded","Bounded rays"}});
        choice(fields[index(Field::matrix_copies)],"2",{{"1","1"},{"2","2"},{"4","4"},{"8","8"},{"16","16"},{"32","32"},{"64","64"}});
        choice(fields[index(Field::matrix_hold)],"1",{{"1","1 cell"},{"2","2 cells"},{"4","4 cells"},
            {"8","8 cells"},{"16","16 cells"},{"32","32 cells"},{"64","64 cells"}});
        fields[index(Field::matrix_hold)].options.push_back({"20","20 cells · Sub9",false});
        std::vector<unsigned> long_visits;
        for(const auto total:datapump::matrix::long_tone_holds) {
            for(const auto visits:{1U,2U,4U}) {
                const auto cells=total/visits;
                if(total%visits==0&&datapump::matrix::valid_long_tone_hold(visits,cells))
                    long_visits.push_back(cells);
            }
        }
        std::sort(long_visits.begin(),long_visits.end());
        long_visits.erase(std::unique(long_visits.begin(),long_visits.end()),long_visits.end());
        for(const auto cells:long_visits) {
            const auto count=std::to_string(cells);
            fields[index(Field::matrix_hold)].options.push_back({count,count+" cells"});
        }
        choice(fields[index(Field::matrix_key)],"amateur",{{"amateur","Public Amateur"}});
        fields[index(Field::matrix_shift)].text="0";
        fields[index(Field::matrix_epoch)].text="0";
        fields[index(Field::matrix_arrival)].text="0.37";
        fields[index(Field::matrix_carrier)].text="0";
        fields[index(Field::matrix_drift)].text="0";
        fields[index(Field::matrix_spread)].text="0.5";
        fields[index(Field::matrix_en0)].text="32";
        fields[index(Field::matrix_delay)].text="1";
        fields[index(Field::matrix_clock)].text="0";
        for(const auto field:{Field::matrix_clock_accuracy,Field::matrix_clock_region,
                              Field::matrix_clock_offset,Field::matrix_audio_error}) {
            auto& state=fields[index(field)];
            state.text="Default";
            state.options={{"Default","Default"}};
            state.enabled=true;
        }
        const auto timing_options=[&](Field field,std::initializer_list<const char*> values) {
            for(const auto* value:values)fields[index(field)].options.push_back({value,value});
        };
        timing_options(Field::matrix_clock_accuracy,{"0.1ms","1ms","10ms"});
        timing_options(Field::matrix_clock_region,{"1ms","10ms","20ms","75ms","150ms","400ms"});
        timing_options(Field::matrix_clock_offset,{"0ms","1ms","2ms","3ms","4ms","5ms","2564ms"});
        timing_options(Field::matrix_audio_error,{"0ms","1ms","3ms","10ms","20ms","30ms","50ms","70ms","100ms","200ms","500ms"});
        fields[index(Field::matrix_seed)].text="1";
        fields[index(Field::matrix_carrier_radius)].text="18.75";
        fields[index(Field::matrix_start_window)].text="10";
        fields[index(Field::matrix_clock_trial)].text="0";
        fields[index(Field::matrix_drift_trial)].text="0";
        fields[index(Field::matrix_covariance_width)].text="0";
        fields[index(Field::matrix_covariance_delay)].text="0";
        fields[index(Field::matrix_cover_ratio)].text="0";
        fields[index(Field::matrix_energy_aperture)].text="1";
        fields[index(Field::matrix_radio_fsk)].text="2";
        for(const auto& preset:power_presets)
            fields[index(Field::matrix_radio_fsk)].options.push_back({std::string(preset.id),std::string(preset.label)});
        fields[index(Field::matrix_radio_cover)].text="0";
        fields[index(Field::matrix_radio_reference)].text="100";
        fields[index(Field::matrix_link_loss)].text="130";
        auto& loss_options=fields[index(Field::matrix_link_loss)].options;
        for(const auto loss:{60,90,120,130,140,150,170,180,200,220,250,270}) {
            const auto value=std::to_string(loss);
            loss_options.push_back({value,value+" dB"});
        }
        loss_options.insert(loss_options.end(),{
            {"109","Sub9kHz Night 109dB"},{"117","Sub9kHz Day 117dB"},{"186","EME 186 dB"}});
        fields[index(Field::matrix_link_noise)].text="-137";
        fields[index(Field::matrix_link_noise)].options={
            {"-108","HF 1.8MHz -108 dBm/Hz"},
            {"-118","HF 3.5MHz -118 dBm/Hz"},
            {"-124","HF 5.3MHz -124 dBm/Hz"},
            {"-127","HF 7.0MHz -127 dBm/Hz"},
            {"-132","HF 10.1MHz -132 dBm/Hz"},
            {"-137","HF 14.0MHz -137 dBm/Hz"},
            {"-140","HF 18.0MHz -140 dBm/Hz"},
            {"-143","HF 21.0MHz -143 dBm/Hz"},
            {"-144","HF 24.0MHz -144 dBm/Hz"},
            {"-146","HF 28.0MHz -146 dBm/Hz"},
            {"-153","HF 50.0MHz -153 dBm/Hz"},
            {"-165","VHF 144.0MHz -165 dBm/Hz"},
            {"-173","UHF 420.0MHz -173 dBm/Hz"},
            {"-89","Sub9kHz Night -89dBm/Hz"},{"-94","Sub9kHz Day -94dBm/Hz"},{"-178","EME -178 dBm/Hz"}};
        fields[index(Field::matrix_link_reserve)].text="10";
        auto& rf_shift=fields[index(Field::matrix_link_rf_shift)];
        rf_shift.text=launch_command::format_matrix_rf_shift(14'000'000.);
        for(const auto hz:{0,1'000'000,3'500'000,7'000'000,10'000'000,14'000'000,28'000'000})
            rf_shift.options.push_back({std::to_string(hz),launch_command::format_matrix_rf_shift(hz)});
        rf_shift.options.insert(rf_shift.options.end(),{
            {"164000","LowFER 164 kHz"},{"169000","LowFER 169 kHz"},{"172000","LowFER 172 kHz"},
            {"175000","LowFER 175 kHz"},{"177000","LowFER 177 kHz"},{"525000","MedFER 525 kHz"},
            {"13553500","HiFER ISM 13,553.5 kHz"},{"13563500","HiFER ISM 13,563.5 kHz"},
            {"32000","Limited ISM 32 kHz"},{"6766500","ISM 6,766.5 kHz"},{"6790500","ISM 6,790.5 kHz"},
            {"13560000","ISM 13,560 kHz"},{"26968500","ISM 26,968.5 kHz"},{"27268500","ISM 27,268.5 kHz"},
            {"40664500","ISM 40,664.5 kHz"},{"40692500","ISM 40,692.5 kHz"},
            {"169423500","EU ISM 169,423.5 kHz"},{"169448500","EU ISM 169,448.5 kHz"},
            {"30000000","HF 30 MHz"},{"144000000","VHF 144 MHz"},
            {"450000000","UHF 450 MHz"},{"5800000000","EME 5.8 GHz"}});
        auto& fec_channel=fields[index(Field::matrix_fec_channel)];
        choice(fields[index(Field::matrix_fhss)],"off",{{"off","Off"},{"fake-fcc","Fake: FCC"},
            {"fake-eu","Fake: EU"},{"fake-list","Fake: List"}});
        auto& dwell=fields[index(Field::matrix_fhss_dwell)];
        choice(dwell,"auto",{{"auto","Auto"}});
        for(const auto ms:datapump::matrix::fhss_dwells_ms) {
            const auto seconds=launch_command::format_number(ms/1000.);
            dwell.options.push_back({seconds,seconds+" s"});
        }
        fec_channel.text="0";
        for(unsigned i=0;i<=datapump::matrix::max_fec_channel;++i) {
            const auto id=std::to_string(i);
            fec_channel.options.push_back({id,i?id:"0 (default)"});
        }
        fec_channel.options.push_back({"suggest","Suggest"});
        auto& doppler=fields[index(Field::matrix_link_doppler)];
        doppler.text=zero_doppler;
        doppler.enabled=false;
        for(const auto value:fixed_doppler_presets)
            doppler.options.push_back({std::string(value),std::string(value)});
        auto& if_frequency=fields[index(Field::matrix_link_if_frequency)];
        if_frequency.text="Off";
        if_frequency.options={{"Off","Off"},{"27000000","27 MHz"},{"144000000","144 MHz"},{"432000000","432 MHz"}};
        auto& tuned_error=fields[index(Field::matrix_link_tuned_rf_error)];
        tuned_error.text="Auto";
        tuned_error.options={{"Auto","Auto"},{"15","±15 Hz"},{"30","±30 Hz"},{"100","±100 Hz"}};
        choice(fields[index(Field::matrix_link_capture)],"auto",
            {{"auto","Auto"},{"ordinary","Ordinary IF"},{"wide-eme","Wide IF (12 kHz center)"},
             {"wide-eme-coarse","Wide EME · coarse tune"}});
        auto& carrier=fields[index(Field::matrix_link_carrier)];
        carrier.text="Auto";
        carrier.options.push_back({"Auto","Auto"});
        for(unsigned channel=0;channel<datapump::matrix::sub9_carrier_preset_count;++channel) {
            const auto hz=datapump::matrix::sub9_default_carrier_hz+channel*datapump::matrix::sub9_carrier_preset_step_hz;
            std::ostringstream value,label;
            value.imbue(std::locale::classic());
            label.imbue(std::locale::classic());
            value<<std::fixed<<std::setprecision(2)<<hz;
            label<<"Sub9kHz "<<std::fixed<<std::setprecision(5)<<hz/1000.<<" kHz";
            carrier.options.push_back({value.str(),label.str()});
        }
        fields[index(Field::matrix_link_carrier_slew)].text="preset";
        fields[index(Field::matrix_link_environment)].selected="auto";
        fields[index(Field::matrix_link_rf_environment)].selected="inherit";
        refresh_oscillator_options();
        auto& baseband=fields[index(Field::matrix_link_baseband)];
        auto& shift=fields[index(Field::matrix_link_shift_oscillator)];
        auto& if_oscillator=fields[index(Field::matrix_link_if_oscillator)];
        auto& spread=fields[index(Field::matrix_link_spread)];
        choice(baseband,"crystal",{{"off","Off · no oscillator error"}});
        choice(shift,"ic-7100",{{"baseband-clock","Same Baseband reference"},
            {"off","Off · no oscillator error"}});
        for(const auto& preset:tuning::oscillator_presets()) {
            const Option option{std::string(preset.id),std::string(preset.name)};
            if(preset.baseband_supported)baseband.options.push_back(option);
            shift.options.push_back(option);
            if_oscillator.options.push_back(option);
        }
        if_oscillator.selected="ic-7100";
        spread.selected="ft8-disturbed";
        for(const auto& preset:fast_spread_presets())
            spread.options.push_back({std::string(preset.id),std::string(preset.name)});
        fields[index(Field::matrix_helper_lead)].text="0.64";
        fields[index(Field::matrix_helper_tail)].text="0";
        fields[index(Field::matrix_helper_high_db)].text="20";
        fields[index(Field::matrix_helper_aux_db)].text="0";
        fields[index(Field::matrix_helper_stray_limit)].text="-30";
        choice(fields[index(Field::matrix_view)],"spectrum",{{"spectrum","Receive spectrum"},
               {"detector","Receiver detector"},{"fft","Captured FFT"},{"evidence","Per-tone evidence"}});
        waterfall.set_view(WaterfallView::receive_spectrum);
        choice(fields[index(Field::matrix_track)],"automatic",{{"automatic","Automatic"},{"energy","Per-tone maximum"},{"coherent","Coherent maximum"}});
        choice(fields[index(Field::matrix_phase)],"corrected",{{"corrected","Corrected"},{"raw","Raw projection"}});
        choice(fields[index(Field::matrix_playback)],"fit3",{{"fit3","3 s"},{"fit30","30 s"},{"0.2","0.20×"},{"1","1×"},{"5","5×"}});
        for(std::size_t i=0;i<default_wrong_key_overlap_choices.size();++i) {
            auto& field=fields[index(Field::matrix_suite_overlap_1)+i];
            field.selected=std::string(default_wrong_key_overlap_choices[i]);
            for(const auto& option:wrong_key_overlap_choices)
                field.options.push_back({std::string(option.name),std::string(option.name),true});
        }
        {
            auto& field=fields[index(Field::matrix_suite_ssb_filter)];
            for(const auto& option:suite_ssb_filter_choices) {
                if(option.filter==default_suite_ssb_filter)field.selected=option.id;
                field.options.push_back({std::string(option.id),std::string(option.label)});
            }
        }
        for(std::size_t i=0;i<default_suite_carriers.size();++i) {
            auto& field=fields[index(Field::matrix_suite_carrier_1)+i];
            field.selected=default_suite_carriers[i];
            for(const auto& option:suite_carrier_choices)
                field.options.push_back({std::string(option.name),std::string(option.name)});
        }
        for(std::size_t i=0;i<default_suite_interference.size();++i) {
            auto& field=fields[index(Field::matrix_suite_interference_8)+i];
            field.selected=default_suite_interference[i];
            for(const auto option:suite_interference_choices)
                field.options.push_back({std::string(option),option=="skip"?"Skip":std::string(option)});
        }
        {
            auto& field=fields[index(Field::matrix_suite_interference_family)];
            field.selected="mixed";
            constexpr std::array<std::pair<std::string_view,std::string_view>,6> labels{{
                {"mixed","Mixed"},{"whistle","Swept whistle"},{"am_harmonics","AM harmonics"},
                {"comb","Dense comb"},{"lightning","Lightning"},{"ignition","Ignition"}}};
            for(const auto& [id,label]:labels)field.options.push_back({std::string(id),std::string(label)});
        }
        const auto default_hops=default_suite_fhss_runs();
        for(std::size_t i=0;i<default_hops.size();++i) {
            const auto& controls=suite_hop_fields[i];
            auto& mode=fields[index(controls.mode)];
            mode.options=fields[index(Field::matrix_fhss)].options;
            mode.options.front()={"skip","Skip"};
            mode.selected="fake-fcc";
            auto& duration=fields[index(controls.dwell)];
            duration.options=dwell.options;
            duration.selected=launch_command::format_number(default_hops[i].channels.dwell_ms/1000.);
            auto& loss=fields[index(controls.loss)];
            loss.selected=std::to_string(default_hops[i].loss_percent);
            for(const auto percent:suite_loss_percentages)
                loss.options.push_back({std::to_string(percent),std::to_string(percent)+"%"});
        }
        fields[index(Field::matrix_history_scroll)].scroll.page=Waterfall::live_viewport_rows;
        for(const auto field:{Field::matrix_source,Field::matrix_profile,Field::matrix_position_pool,Field::matrix_compute,Field::matrix_channel,Field::matrix_device,
            Field::matrix_start_mode,Field::matrix_hopping,Field::matrix_search_kind,Field::matrix_covariance_mode,
            Field::matrix_copies,Field::matrix_hold,Field::matrix_key,Field::matrix_view,Field::matrix_track,
            Field::matrix_phase}) fields[index(field)].enabled=true;
        fields[index(Field::matrix_status)].text="Ready";
        fields[index(Field::matrix_suite_status)].text="Ready";
        fields[index(Field::matrix_decision)].text="Waiting for a scored Matrix receipt";
        fields[index(Field::matrix_processing)].text="No Matrix assignments yet";
        fields[index(Field::matrix_results)].text="No recovered words or completion receipts";
        fields[index(Field::matrix_radio_readout)].text="Radio calibration Off · live transmit uses the existing 0.7 amplitude path";
        update_radio_fields();
        update_helper_fields();
        refresh_qr();
        accepted_link_settings=link_settings();
        refresh_link_plan();
        if(draft_link&&draft_link->fits)apply_link_plan();
    }
    std::function<bool()> acquire_audio;
    std::function<std::optional<datapump::Crypto>()> selected_key;
    SuiteResources resource_history;
    bool simulation_only=false;
    std::array<FieldState,field_count> fields{};
    SatellitePanel satellites;
    std::function<double()> satellite_clock=SatellitePanel::now;
    bool on_satellite=false,pass_launched=false,track_after_tx=false;
    std::vector<std::uint16_t> pass_words;
    bool pass_private=false;
    // Only a mode entered automatically is restored on completion.
    std::string before_pass_operation;
    // Session-only authorization for one frozen live message. The ordinary
    // half-duplex queue may own the RX handoff, never a second copy of it.
    struct ScheduledTx {
        datapump::Crypto key;
        std::optional<std::string> device;
        double previous_tick, pair_until;
        bool opening_seen=false,cancel_requested=false;
        TxWait waiting_for=TxWait::none;
        std::shared_ptr<virtual_radio::Endpoint> station;
        std::uint64_t bits=0;
        std::shared_ptr<std::atomic<bool>> launch_authorized;
    };
    std::optional<ScheduledTx> scheduled_tx;
    void show_queued_message() {
        // Keep the editor untouched until playback succeeds. A file
        // reservation must never show the unrelated saved text draft.
        auto& preview=fields[index(Field::satellite_queued_message)];
        preview.text=editor_mode()=="file"?
            "File · "+received_text(attached.filename)+"\n"+std::to_string(original_file_bytes)+" bytes":
            fields[index(Field::matrix_message_text)].text;
        ++preview.text_history_revision;
        preview.visible=true;
    }
    void consume_scheduled_draft() {
        if(editor_mode()=="file") {
            remove_file();
            return;
        }
        auto& text=fields[index(Field::matrix_message_text)];
        if(!pending_playback_has_text||text.text!=pending_playback_text)return;
        text.text.clear();
        ++text.text_history_revision;
        refresh_draft();
        refresh_operation_status();
    }
    void clear_pass(std::string message={},TxStopReason reason=TxStopReason::station_changed) {
        auto& preview=fields[index(Field::satellite_queued_message)];
        if(preview.visible) {
            preview.visible=false;
            preview.text.clear();
            ++preview.text_history_revision;
        }
        if(scheduled_tx) {
            if(tx_log)tx_log->waiting_at_stop=queued_transmit?TxWait::capture_shutdown:
                !scheduled_tx->device?TxWait::pairing:scheduled_tx->waiting_for;
            if(scheduled_tx->launch_authorized)
                scheduled_tx->launch_authorized->store(false,std::memory_order_release);
            if(queued_transmit) {
                queued_transmit.reset();
                queued_words.clear();
                live_start_pending=selected&&live_selected()&&!closing;
                retry_live_at=ReplayClock::now();
            }
            if(transmit_worker)stop_playback();
            // A stop before playback has no completion callback. Once the
            // worker exists, only its post-unkey result can finish the log.
            if(tx_log) {
                tx_log->cancelled=true;
                tx_log->stop_reason=reason;
                if(!transmit_worker)finish_tx_log();
            }
            scheduled_tx.reset();
            satellite_attempt.reset();
        }
        if(satellites.pending())satellites.finish_transfer(std::move(message));
        pass_words.clear();pass_launched=false;
    }
    struct ManualConsole {
        Waveform waveform;
        bool command_edited;
        struct Setting {Field field;std::string text,selected;};
        std::vector<Setting> controls;
    };
    struct ConsoleSnapshot {
        launch_command::MatrixLinkPatch link;
        // The editor may contain a recently typed or incomplete power.
        // It must survive even when the accepted plan uses another value.
        std::string power_text,power_unit;
        std::optional<ManualConsole> manual;
    };
    std::optional<ConsoleSnapshot> before_satellite;
    struct SatelliteLink {
        datapump::matrix::SatelliteChannel channel;
        double carrier;
        std::string gain; // Auto and a calibrated 0 dBi are distinct requests.
        double watts, margin;
        satellite::TxPower power;
        bool usb_control;
        std::optional<double> loss;
        std::string noise,courtesy,peer_gain;
        std::optional<Qo100Station> converter;
        std::optional<double> shared_cn0;
        double indoor_loss_db;
        datapump::matrix::Interruption interruption;
        bool automatic_pass_profile;
        bool fm_compact;
        bool so131_narrow;
        bool operator==(const SatelliteLink&) const = default;
    };
    std::optional<SatelliteLink> satellite_attempt;
    std::optional<double> satellite_carrier;
    SatelliteCalibrationBinding satellite_calibration;
    std::optional<std::string> station_device;
    std::uint64_t console_if_dial=0;
    std::uint64_t console_if_epoch=0;
    std::function<audio::ReceiveTuning()> console_if_source;
    std::function<datapump::matrix::ReceiveCalibration()> receive_calibration;
    ManualCalibration manual_receiver;
    datapump::matrix::ReceiveCalibration manual_calibration;
    bool manual_supported=true;
    bool refresh_manual_calibration() {
        if(!manual_receiver||on_satellite||external_satellite||station_device)return false;
        const auto& link=accepted_link_settings;
        const auto hz=link.shift_hz.value_or(0.);
        // Accepted RF shifts are bounded by the Matrix link parser.
        const std::uint64_t dial=hz>0&&std::floor(hz)==hz?std::uint64_t(hz):0;
        datapump::matrix::ReceiveCalibration next;
        const bool supported=manual_receiver(dial,link.baseband_oscillator.value_or(""),
                                              link.shift_oscillator.value_or(""),next);
        if(manual_supported==supported&&manual_calibration.sample_ppm==next.sample_ppm&&
           manual_calibration.shift_hz==next.shift_hz)return false;
        manual_calibration=next;
        manual_supported=supported;
        return true;
    }
    audio::ChannelMode station_channels=audio::ChannelMode::left_mono;
    bool external_satellite=false,station_can_play=true;
    std::optional<Ic7100BorrowedDrive> satellite_drive;
    std::optional<datapump::matrix::SatelliteChannel> external_channel;
    bool waiting_for_target() const {return !on_satellite&&external_satellite&&!external_channel;}
    bool scheduled_channel_required() const {
        // Map only releases satellite tuning and resumes ordinary Console audio.
        return on_satellite&&fields[index(Field::satellite_operation)].selected!="preview";
    }
    static constexpr auto station_rx_only="USB TX unavailable · microphone or receive-only mode";
    bool borrowed_usb() const {
        return !on_satellite&&live_selected()&&station_device.has_value();
    }
    bool satellite_no_hops() const {
        return (on_satellite||external_satellite)&&!fhss::satellite_available();
    }
    bool direct_usb() const {
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
        // FM-D and SSB share the radio's paired PCM and identity checks.
        // Only the linear PEP calibration below depends on modulation.
        return on_satellite&&live_selected()&&fields[index(Field::satellite_rig)].selected=="auto"&&
            fields[index(Field::satellite_operation)].selected!="preview";
#else
        return false;
#endif
    }
    std::string audio_device() const {
        if(direct_usb())return satellites.usb()?satellites.usb()->pcm:std::string{};
        if(borrowed_usb())return *station_device;
        return fields[index(Field::matrix_device)].selected;
    }
    bool automatic_satellite_calibration() const {
        return on_satellite&&live_selected()&&!satellites.fm_audio()&&
            fields[index(Field::satellite_rig)].selected=="auto"&&fields[index(Field::satellite_operation)].selected=="track"&&
            fields[index(Field::matrix_radio_mode)].selected=="calibrated";
    }
    std::optional<SatelliteCalibration> satellite_calibration_key(bool verified=false) const {
        if(!automatic_satellite_calibration())return {};
        const auto context=satellites.calibration_context(verified);
        const auto pep=unit_value_to_watts(fields[index(Field::matrix_radio_reference)].text,
            fields[index(Field::matrix_radio_reference_unit)].selected,false);
        if(!context||!pep||!std::isfinite(*pep)||*pep<=0)return {};
        return SatelliteCalibration{*context,audio_device(),
            fields[index(Field::satellite_gain)].selected,fields[index(Field::satellite_power)].selected,*pep};
    }
    bool satellite_calibration_current() const {
        const auto current=satellite_calibration_key();
        return satellite_calibration.matches(current);
    }
    void satellite_receiver_details(std::ostream& text) const {
        if(const auto& carrier=processing.carrier_acquisition)
            text<<"\nSatellite IF · "<<(carrier->supported?"tracking":"searching")
                <<" · "<<carrier->offset_hz<<" Hz from search centre · prior "<<carrier->prior_hz<<" Hz";
        if(const auto& search=processing.interrupted_search)
            text<<"\nLast interrupted search · calendar "<<search->calendar+1
                <<" · "<<search->candidates<<" candidates · peak "<<search->score
                <<" / cutoff "<<search->cutoff<<" · "<<search->missing_suffix_samples
                <<" IQ samples missing · "<<(search->admitted?"DATA":"no DATA");
    }
    void satellite_calibration_notice() {
        auto& text=fields[index(Field::satellite_status)].text;
        for(const auto marker:{"\nRadio PEP ","\nSatellite IF · ","\nLast interrupted search · "})
            if(const auto at=text.find(marker);at!=std::string::npos)text.erase(at);
        if(live_selected()&&!survey_selected()&&(processing.carrier_acquisition||processing.interrupted_search)) {
            std::ostringstream details;
            details<<std::fixed<<std::setprecision(3);
            satellite_receiver_details(details);
            text+=details.str();
        }
        if(!automatic_satellite_calibration())return;
        if(satellite_calibration_current())
            text+="\nRadio PEP confirmed for this RF setting and audio device.";
        else text+="\nRadio PEP unconfirmed. Measure the Transmission PEP reference at this RF setting, then Apply + PEP. Manual dials or calibration Off are available.";
    }
    bool managing_predictions=false;
    std::uint64_t satellite_open_id=0;
    std::atomic<std::uint64_t> audio_generation=0;
    audio::CaptureMonitor capture_stream(bool share=true,bool survey=true) {
        return [this,generation=audio_generation.load(),shared=share?capture_observer.stream():audio::CaptureMonitor{},
                passive=survey?satellites.stream():audio::CaptureMonitor{}]
            (std::span<const float> samples,std::uint32_t rate) mutable {
                // End the old observer segment even if its capture is still
                // draining when a different physical input takes ownership.
                if(generation!=audio_generation.load()) {
                    if(shared)shared({},0);
                    return;
                }
                if(shared)shared(samples,rate);
                if(passive)passive(samples,rate);
            };
    }
    // Keep the single paired input open across survey tiles. Project the
    // held USB dial for the shared audio observer and supply dated adjacent
    // channels only to the satellite detector. Raw IF is never ordinary AF.
    void capture_survey_if(const std::shared_ptr<satellite::Monitor>& radio,
                           const std::string& device,audio::ChannelMode channels,double ppm,
                           const audio::CaptureMonitor& shared,std::uint64_t generation,
                           std::stop_token stop,const std::function<void()>& ready) {
        const auto current=[&]{return !stop.stop_requested()&&generation==audio_generation.load();};
        legacy::Settings settings;
        settings.device=device;
        settings.exclusive=true;
        settings.minimum_hardware_rate=48000;
        settings.channel_mode=channels;
        settings.rx_sample_ppm=ppm;
        settings.if_offsets=browser_if_offsets(true);
        // A tuning callback is valid for one connection only. A new pass,
        // target or owner needs a fresh, independently acknowledged dial.
        settings.satellite_if=[&,epoch=std::uint64_t{},tune=audio::ReceiveTuning{}]
            (double utc) mutable -> std::optional<audio::TuningSegment> {
            if(!current())return {};
            const auto next=radio->connection_epoch();
            if(!tune||epoch!=next) {
                epoch=next;
                tune=satellite::Monitor::legacy_if_tuning(radio,true);
            }
            return tune(utc);
        };
        settings.observer=[&](std::span<const float>,std::uint32_t rate) {
            if(generation==audio_generation.load())radio->audio({},rate);
            if(shared)shared({},rate);
        };
        settings.if_observer=[&](std::span<const float> samples,auto lanes,auto end,auto) {
            if(!current())return;
            const auto pair=legacy::detail::clock_pair();
            if(pair.reliable)radio->audio(samples,legacy::sample_rate,
                std::chrono::duration<double>(pair.wall.time_since_epoch()+(end-pair.steady)).count(),lanes);
            else radio->audio({},legacy::sample_rate);
            if(shared)shared(samples,legacy::sample_rate);
        };
        legacy::capture_if(settings,stop,ready);
    }
    ActivityWindow assignment_activity, suite_assignment_activity;
    std::optional<datapump::matrix::LinkPlan> draft_link, applied_link;
    std::optional<double> applied_fsk_watts;
    std::optional<double> observer_time_ratio;
    std::string applied_fhss_list;
    // An unedited historical list contains absolute dials. Explicit 0/Auto
    // anchors that same list at RF Shift, retaining its relative intervals.
    bool explicit_hop_range=false;
    struct ConsoleLink {
        datapump::matrix::Profile profile;
        std::optional<double> margin_db;
        bool pass_minimum=false;
    };
    std::optional<ConsoleLink> operation_console_link, replay_console_link, transmit_console_link;
    Waveform effective_waveform=Waveform::standard;
    launch_command::MatrixLinkPatch accepted_link_settings;
    // Acoustic simulations run at baseband. Keep the station tuning apart
    // from the transient preset menu until the operator returns to live audio.
    struct AcousticTuning {
        std::weak_ptr<virtual_radio::Endpoint> station;
        double dial;
        std::string baseband,shift;
    };
    std::optional<AcousticTuning> acoustic_tuning;
    std::optional<ReplayClock::time_point> channel_restart_at;
    std::optional<ReplayClock::time_point> link_apply_at;
    std::optional<ReplayClock::time_point> link_feedback_until;
    std::string link_feedback_result;
    std::string link_error;
    bool link_draft_changed=true, link_command_edited=false;
    // Rejected commands and list applications leave the last accepted link
    // intact. Keep an independent latch so it cannot be transmitted by mistake.
    enum class TransmitBlock { none, list, command, link, waveform };
    TransmitBlock transmit_block=TransmitBlock::none;
    bool resolve_list_on_apply=false;
    void block_transmit(TransmitBlock reason,std::string feedback) {
        acoustic_tuning.reset();
        transmit_block=reason;
        resolve_list_on_apply=false;
        link_apply_at.reset();
        link_feedback_until.reset();
        link_feedback_result.clear();
        fields[index(Field::matrix_link_status)].text=std::move(feedback);
    }
    bool channel_ready() const {
        return datapump::matrix::FecChannel::valid(fields[index(Field::matrix_fec_channel)].text);
    }
    bool needs_fhss_list() const {
        return fields[index(Field::matrix_fhss)].selected=="fake-list"&&applied_fhss_list.empty();
    }
    static constexpr std::string_view invalid_channel="Use 1–5 lowercase letters or 1–5 digits for the FEC channel.";
    std::string_view link_transmit_blocker() const {
        if(!channel_ready())return invalid_channel;
        if(needs_fhss_list()||transmit_block==TransmitBlock::list)
            return "Apply a valid FHSS list or select a different hopping mode.";
        if(transmit_block==TransmitBlock::command)return "Correct and apply the rejected Matrix link command.";
        if(transmit_block==TransmitBlock::waveform)return "Correct the rejected waveform settings.";
        if(transmit_block==TransmitBlock::link||(link_draft_changed&&(!draft_link||!draft_link->fits)))
            return "Adjust the Matrix link settings until the link fits.";
        return {};
    }
    bool transmit_blocked() const {return !link_transmit_blocker().empty();}
    std::string_view draft_blocker() const {
        if(draft_count)return {};
        if(preparing_file)return "Wait for the file to finish compressing.";
        if(editor_mode()=="file")return "Attach a valid file with a private keyfile selected.";
        if(editor_mode()=="bits")return "Enter a valid message in bits.";
        if(!draft_error.empty())return "Correct the message error shown in the editor.";
        return "Enter a message before transmitting.";
    }
    bool simulation_search_edited=false;
    bool report_pending_link_result=true;
    std::string applied_simulation_description;
    std::vector<audio::Device> devices;
    mutable datapump::execution::Mutex mutex;
    audio::CaptureObserver capture_observer;
    datapump::execution::Task worker;
    // Live playback owns only the output. Its completion must never end a
    // capture, acknowledge a quiet slot or reset the receiver's sample clock.
    datapump::execution::Task playback;
    struct PlaybackResult {
        bool cancelled=false;
        std::string error;
        bool waveform_complete=false;
    };
    std::optional<PlaybackResult> pending_playback;
    std::optional<datapump::matrix::UtcTime> pending_data_start;
    std::string scheduled_data_receipt;
    std::optional<TransmitRecording> tx_log;
    std::optional<datapump::matrix::Profile> scheduled_profile;
    std::string tx_log_status;
    std::atomic<bool> tx_log_written=false;
    datapump::execution::Task tx_writer;

    bool may_log_tx() const {
        return on_satellite&&live_selected()&&!pass_replay_mode&&!closing&&!private_ready()&&!private_draft()&&
            !scheduled_tx&&!transmit_worker&&!queued_transmit&&!tx_log&&!tx_writer.joinable()&&
            !virtual_radio::active();
    }
    void observe_data_start() {
        const auto start=std::exchange(pending_data_start,std::nullopt);
        if(!start||!scheduled_profile)return;
        std::optional<std::uint64_t> ordinal;
        // Reconstruct the first DATA address on the GUI thread. A receipt
        // must never delay playback or make an unavailable address fatal.
        try {ordinal=datapump::matrix::utc_transmit_word_address(*scheduled_profile,*start,0);}
        catch(const std::exception&) {}
        if(tx_log) {
            tx_log->data_start=start;
            tx_log->data_ordinal=ordinal;
        }
        if(scheduled_tx)if(const auto* pass=satellites.live_transfer()) {
            if(!scheduled_data_receipt.empty())scheduled_data_receipt+=" · ";
            scheduled_data_receipt+=scheduled_data_start_text(pass->opening,*start);
            if(ordinal)scheduled_data_receipt+=" · DATA address "+std::to_string(*ordinal);
            ++revision;
        }
    }
    void finish_tx_log(const PlaybackResult* result=nullptr,bool station_fault=false) {
        if(!tx_log)return;
        if(result) {
            tx_log->frames=transmit_frames.load(std::memory_order_relaxed);
            tx_log->waveform_complete=result->waveform_complete;
            tx_log->cancelled|=result->cancelled||(scheduled_tx&&scheduled_tx->cancel_requested);
            tx_log->playback_error=!result->error.empty();
        }
        tx_log->station_fault|=station_fault;
        // Polling has stopped before this handoff. One writer at a time,
        // no controller/radio locks on the filesystem thread, and close
        // joins the writer even when the GUI never polls another frame.
        auto record=std::exchange(tx_log,std::nullopt);
        try {
            tx_writer=datapump::execution::Task([this,record=std::move(*record)] {
                tx_log_status=save_transmit_recording(record);
                tx_log_written.store(true,std::memory_order_release);
            });
            satellites.tx_log_notice("Saving TX log…");
        } catch(const std::exception&) {
            satellites.tx_log_notice("TX log unavailable · could not start writer");
        }
    }
    std::string pending_playback_text;
    bool pending_playback_has_text=false;
    bool pending_virtual_send=false;
    std::uint64_t pending_playback_bits=0;
    std::shared_ptr<datapump::virtual_radio::Endpoint> pending_virtual_endpoint;
    bool selected=false, closing=false, suspended=false;
    std::atomic_bool running=false;
    struct SuiteRequest {
        SpreadTestSuite suite;
        Compute compute;
        unsigned workspace_percent;
        bool test_to_fail;
        bool false_admissions;
        bool clock_sync_stress;
        std::array<std::string,3> overlap_choices;
        SuiteFhssRuns fhss_runs;
        SuiteCarrierRuns carriers;
        SuiteInterferenceRuns interference;
        std::string interference_family;
        matrix::SsbFilter ssb_filter;
    };
    std::optional<SuiteRequest> requested_suite;
    bool suite_running=false, suite_cancelling=false;
    // Fixed declarations and platform limits give one immutable plan per suite.
    // Only the joined suite worker reads or fills this cache.
    std::array<std::vector<SuiteCase>,spread_test_suites.size()> suite_plans;
    std::array<std::vector<SuiteCase>,spread_test_suites.size()> false_admission_plans;
    std::optional<std::string> pending_suite_status, pending_suite_results;
    std::optional<std::string> pending_operation_workspace;
    std::string operation_workspace;
    ActivityWindow::Counts suite_work_total{};
    bool live_listener=false, live_start_pending=false, live_ready=false;
    std::shared_ptr<datapump::virtual_radio::Endpoint> virtual_rx_endpoint;
    std::uint64_t virtual_rx_words=0,virtual_rx_cpu_seen=0,virtual_rx_gpu_seen=0;
    unsigned virtual_rx_norad=0;
    bool virtual_rx_satellite=false,virtual_rx_reported=false;
    void begin_virtual_rx_evidence() {
        virtual_rx_endpoint=live_listener&&!survey_listener?datapump::virtual_radio::endpoint():nullptr;
        // A pending receipt may outlive the tuning that captured it.
        virtual_rx_satellite=on_satellite;
        virtual_rx_reported=false;
        virtual_rx_norad=0;
        if(virtual_rx_endpoint&&virtual_rx_satellite)
            if(const auto target=satellites.radio_index())
                virtual_rx_norad=satellite::catalog()[*target].norad;
        virtual_rx_words=0;
        virtual_rx_cpu_seen=processing.cpu_assignments();
        virtual_rx_gpu_seen=processing.gpu_assignments();
    }
    void record_virtual_rx(datapump::virtual_radio::Outcome outcome) {
        if(!virtual_rx_endpoint)return;
        using namespace datapump::virtual_radio;
        const auto cpu=processing.cpu_assignments(),gpu=processing.gpu_assignments();
        const auto cpu_delta=cpu>=virtual_rx_cpu_seen?cpu-virtual_rx_cpu_seen:cpu;
        const auto gpu_delta=gpu>=virtual_rx_gpu_seen?gpu-virtual_rx_gpu_seen:gpu;
        virtual_rx_cpu_seen=cpu;virtual_rx_gpu_seen=gpu;
        const auto backend=cpu_delta&&gpu_delta?Backend::mixed:
            gpu_delta?Backend::gpu:cpu_delta?Backend::cpu:Backend::unknown;
        record(virtual_rx_endpoint,{.modem=virtual_rx_satellite?Modem::matrix_satellite:Modem::matrix,
            .outcome=outcome,.bits=virtual_rx_words*10,.backend=backend,
            .cpu_jobs=cpu_delta,.gpu_jobs=gpu_delta,.norad=virtual_rx_norad,.workers=processing.workers,
            .backlog_samples=processing.backlog_samples,.peak_backlog_samples=processing.peak_backlog_samples,
            .samples=static_cast<unsigned>(std::min<std::uint64_t>(
                processing.scored_through,std::numeric_limits<unsigned>::max())),
            .stream_breaks=processing.input_gaps});
        virtual_rx_reported=true;
        virtual_rx_words=0;
    }
    void finish_virtual_rx_evidence(std::string_view terminal) {
        if(!virtual_rx_endpoint)return;
        using datapump::virtual_radio::Outcome;
        // Consume the category while the terminal result and all final
        // receipts still belong to this capture. Never retain driver text.
        const bool cancelled=terminal=="Cancelled";
        if(!cancelled&&terminal!="Matrix operation completed"&&terminal!="Satellite input ended")
            record_virtual_rx(Outcome::rx_failed);
        else if(virtual_rx_words)
            record_virtual_rx(cancelled?Outcome::cancelled:Outcome::incomplete);
        else if(virtual_rx_satellite&&!virtual_rx_reported&&processing.scored_through)
            record_virtual_rx(Outcome::observation);
        virtual_rx_endpoint.reset();
    }
    bool survey_listener=false;
    bool survey_selected() const {
        const auto& operation=fields[index(Field::satellite_operation)].selected;
        return operation=="scan"||operation=="beacon"||operation=="listen"||operation=="maintain"||
               (direct_usb()&&satellites.tracking_reference());
    }
    bool transmit_worker=false, noise_worker=false;
    bool restart_after_playback=false;
    bool live_ready_event=false;
    bool discard_receive_output=false;
    bool preserve_history_next_start=false;
    std::optional<Command> queued_transmit;
    bool stop_for_restart=false;

    bool noise_active() const {
        return noise_worker||queued_transmit==Command::matrix_transmit_noise;
    }
    std::chrono::steady_clock::time_point retry_live_at{};
    std::optional<ReplayClock::time_point> preset_reset_at;
    TransmitQuiet transmit_quiet;
    std::weak_ptr<virtual_radio::Endpoint> quiet_station;
    bool quiet_virtual=false;
    std::uint64_t quiet_epoch=0;
    ReplayClock::time_point quiet_cancel_at{};
    std::optional<std::chrono::seconds> shown_quiet_cancel_delay;
    std::chrono::steady_clock::time_point notice_until{};
    std::chrono::steady_clock::duration transmit_quiet_duration{};
    std::atomic<std::uint64_t> transmit_frames=0, transmit_total_frames=0;
    std::optional<datapump::Crypto> transmit_fhss_key;
    std::optional<datapump::matrix::PlaybackFhssSchedule> transmit_fhss_schedule;
    std::optional<datapump::matrix::PlaybackFhssPosition> transmit_fhss_position;
    std::vector<std::uint16_t> transmit_fhss_words;
    ReplayClock::time_point transmit_fhss_started{};
    bool transmit_fhss_active=false;
    std::uint64_t simulated_frames=0, simulation_total_frames=0;
    ReplayClock::time_point operation_started{};
    std::optional<double> last_simulation_seconds;
    std::vector<std::uint16_t> queued_words;
    unsigned queued_inter_message_quiet_slots=0;
    std::string error;
    std::uint64_t revision=0, bitmap_revision=0;
    plots::PlotSnapshot qr;
    std::string qr_text,qr_brightness,qr_error;
    std::uint64_t qr_revision=0;
    bool qr_drawable=false;
    std::uint64_t decision_bitmap_revision=std::numeric_limits<std::uint64_t>::max();
    Waterfall waterfall;
    Waterfall transmit_waterfall;
    MessageHistory messages;
    std::deque<datapump::matrix::CaptureRow> pending_capture;
    std::deque<datapump::matrix::CaptureRow> pending_transmit;
    std::deque<datapump::matrix::ScopeTone> pending_transmit_tones;
    std::deque<std::shared_ptr<const datapump::matrix::ScopeTone>> transmit_tones;
    std::size_t transmit_tone_limit=0;
    std::string receive_scope_view="auto";
    bool transmit_is_simulated=false;
    bool simulation_output_active=false;
    std::uint64_t captured_through=0;
    double live_capture_queue_load=0.;
    std::optional<ReplayClock::time_point> backlog_since;
    bool receive_backlog_warning=false, receive_overflow=false, pending_receive_overflow=false;
    std::shared_ptr<const datapump::matrix::TransmitPreview> pending_preview;
    std::shared_ptr<const datapump::matrix::Receipt> computed_search_observation;
    std::deque<std::shared_ptr<const datapump::matrix::Receipt>> computed_receipts;
    std::deque<MessageHistory::Observation> replay_prefix;
    std::size_t prefix_index=0;
    bool replay_full=false;
    struct ExpectedSimulationWord {
        std::uint64_t address;
        std::uint16_t payload;
    };
    std::vector<ExpectedSimulationWord> simulation_words;
    std::vector<std::uint64_t> simulation_closing_addresses;
    unsigned simulation_quiet_address_tolerance=0;
    bool simulation_automatic_tuning=false;
    std::optional<datapump::matrix::SimulationTuningReport> simulation_tuning;
    std::string simulation_outcome;
    struct ResultEvent {
        std::weak_ptr<const datapump::matrix::Receipt> receipt;
        std::string text;
    };
    std::deque<ResultEvent> result_events;
    std::string unavailable_message;
    std::uint64_t receive_generation=0;
    std::optional<std::uint64_t> open_message_ordinal;
    ReplayClock::time_point last_satellite_data{};
    // The capture has one time line. Its detector overlays must use the
    // geometry of the calendar that actually returned the scored words.
    std::vector<datapump::matrix::ReceiveAlternative> live_calendars;
    std::size_t display_calendar=0;
    std::size_t completed_messages=0;
    std::size_t pass_end_completed_messages=0;
    struct PendingRadioReport {
        datapump::matrix::RadioPower power;
        datapump::matrix::RadioDriveReport report;
        bool courtesy=false;
    };
    std::optional<PendingRadioReport> pending_radio_report;
    datapump::matrix::Processing processing;
    PendingUpdates pending;
    std::string terminal_status;
    std::uint64_t recording_id=0;
    std::uint64_t recording_status_owner=0;
    std::optional<std::pair<std::uint64_t,std::string>> pending_recording_status;
    bool recording_requested=false;
    std::shared_ptr<ReceiveRecording> receive_recording;
    std::vector<std::pair<std::uint64_t,std::shared_ptr<ReceiveRecording>>> retiring_recordings;
    std::vector<std::shared_ptr<const datapump::matrix::CaptureRow>> replay_captures;
    std::size_t replay_index=0,replay_capture_index=0;
    std::uint64_t replay_end_sample=0;
    double replay_position_seconds=0;
    double replay_duration_seconds=0;
    ReplayClock::time_point replay_tick{},next_replay_frame{};
    bool simulation_ready=false,replay_playing=false;
    bool simulation_run=false,preview_run=false;
    std::string nonflat_delay="1",nonflat_spread="0.5";
    std::optional<std::string> raw_draft;
    bool shellcode = false;
    datapump::matrix::PrivateMessage attached;
    std::size_t original_file_bytes=0;
    struct PreparingFile {
        Bytes input;
        compression::XzEncoder encoder;
        explicit PreparingFile(Bytes bytes):input(std::move(bytes)),
            encoder(input.size(),datapump::matrix::private_xz_limit) {}
    };
    std::optional<PreparingFile> preparing_file;
    std::uint64_t next_service = 0;
    std::optional<ui::ServiceRequest> pending_file;
    std::uint64_t pass_replay_open_id=0;
    // A saved pass owns no live audio or tuning. It remains an explicit
    // offline mode after EOF until the operator returns to Live receive.
    bool pass_replay_mode=false;
    std::optional<std::filesystem::path> pending_pass_replay;
    std::atomic_uint64_t pass_replay_generation{};
    std::atomic_bool pass_replay_prepared{};
    std::optional<std::pair<std::uint64_t,std::shared_ptr<SavedPass>>> prepared_pass_replay;
    std::string save_row;
    std::vector<ui::ServiceRequest> file_requests;
    std::vector<ui::ServiceCompletion> file_completions;
    std::vector<std::uint16_t> draft_words;
    std::size_t draft_count=0;
    std::string draft_error;
    bool history_dragging=false;
    std::optional<ReplayClock::time_point> follow_after;
    static constexpr auto history_idle=std::chrono::seconds(3);
    static constexpr auto quiet_cancel_lockout=std::chrono::seconds(5);

    bool tx_quiet_wait(ReplayClock::time_point now) const {
        return tx_quiet_remaining(now)>0.;
    }
    double tx_quiet_remaining(ReplayClock::time_point now) const {
        const auto station=quiet_station.lock();
        const bool same=!quiet_virtual||(station&&station==virtual_radio::endpoint()&&quiet_epoch==station->epoch());
        const double utc=station?station->utc():satellite_clock();
        return transmit_quiet.remaining(now,utc,same);
    }

    // An active operation keeps its own Cancel action. A live listener
    // can continue receiving while the operator skips the transmit wait.
    std::optional<std::chrono::seconds> quiet_cancel_delay(ReplayClock::time_point now) const {
        if(!tx_quiet_wait(now)||suite_active()||queued_transmit||transmit_worker||
           replay_playing||(running&&!live_listener))return {};
        const auto lockout=std::max(0.,std::chrono::duration<double>(quiet_cancel_at-now).count());
        return std::chrono::ceil<std::chrono::seconds>(
            std::chrono::duration<double>(std::min(tx_quiet_remaining(now),lockout)));
    }

    std::string_view editor_mode() const { return fields[index(Field::matrix_editor_mode)].selected; }
    bool private_ready() const {
        const auto key=selected_key?selected_key():std::nullopt;
        return key&&key->has_private_confidentiality();
    }
    void disarm_recording() {
        recording_requested=false;
        fields[index(Field::matrix_record_tx)].checked=false;
        fields[index(Field::matrix_record_pass)].checked=false;
        if(receive_recording)receive_recording->request(false);
    }
    void leave_saved_pass() {
        pass_replay_generation.fetch_add(1,std::memory_order_relaxed);
        pending_pass_replay.reset();
        pass_replay_prepared=false;
        {
            std::lock_guard lock(mutex);
            prepared_pass_replay.reset();
        }
        if(pass_replay_open_id) {
            if(pending_file&&pending_file->id==pass_replay_open_id)pending_file.reset();
            std::erase_if(file_requests,[&](const auto& request){return request.id==pass_replay_open_id;});
            pass_replay_open_id=0;
        }
        if(!std::exchange(pass_replay_mode,false))return;
        fields[index(Field::satellite_status)].text.clear();
        live_ready=false;
        request_stop(false);
    }
    bool private_draft() const {
        return editor_mode()=="file" || (editor_mode()=="text" &&
            fields[index(Field::matrix_message_text)].text.size()>datapump::matrix::message_text_limit);
    }
    void remove_file() {
        preparing_file.reset();
        attached={};
        original_file_bytes=0;
        if(editor_mode()=="file")fields[index(Field::matrix_editor_mode)].selected="text";
        refresh_draft();
        refresh_operation_status();
        ++revision;
    }
    void advance_file_preparation() {
        if(!preparing_file)return;
        // Spend a short slice on compression between display updates. Each
        // liblzma call also has a fixed input limit on cooperative hosts.
        const auto until=ReplayClock::now()+std::chrono::milliseconds(4);
        do {
            auto result=preparing_file->encoder.advance(preparing_file->input);
            if(result) {
                attached.xz_file=std::move(*result);
                preparing_file.reset();
                if(editor_mode()=="file") {
                    refresh_draft();
                    refresh_operation_status();
                }
                ++revision;
                return;
            }
        } while(ReplayClock::now()<until);
    }
    std::vector<std::uint16_t> private_words() const {
        const auto key=selected_key?selected_key():std::nullopt;
        if(!key||!key->has_private_confidentiality())throw Error("Private keyfile required above 64 bytes or for files");
        if(editor_mode()=="file"&&preparing_file)throw Error("Compressing attachment…");
        if(editor_mode()=="file")
            return datapump::matrix::encode_private_message(attached,*key);
        const auto& text=fields[index(Field::matrix_message_text)].text;
        return datapump::matrix::encode_private_message({Bytes(text.begin(),text.end()),{},{}},*key);
    }
    void refresh_draft() {
        refresh_qr();
        auto& editor=fields[index(Field::matrix_message_bits)];
        draft_words.clear();
        draft_count=0;
        draft_error.clear();
        editor.display_text.clear();
        try {
            if(editor_mode()!="bits") {
                editor.text.clear();
                if(editor_mode()=="file") {
                    if(!private_ready())throw Error("Private keyfile required for files");
                    if(preparing_file) {
                        editor.display_text="Compressing…";
                        return;
                    }
                    draft_count=datapump::matrix::private_message_word_count({},attached.filename,attached.xz_file.size());
                    editor.display_text=std::to_string(draft_count*10)+" bits";
                    return;
                }
                const auto& text=fields[index(Field::matrix_message_text)].text;
                if(text.empty())return;
                const std::span data{reinterpret_cast<const std::uint8_t*>(text.data()),text.size()};
                if(private_ready()) {
                    draft_count=datapump::matrix::private_message_word_count(data,{},0);
                    editor.display_text=std::to_string(draft_count*10)+" bits";
                    if(draft_count*11>2048)return;
                    draft_words=private_words();
                } else {
                    if(private_draft())throw Error("Private keyfile required above 64 bytes");
                    draft_words=datapump::matrix::encode_message(datapump::matrix::MessageKind::text,data);
                    draft_count=draft_words.size();
                    editor.display_text=std::to_string(draft_count*10)+" bits";
                }
                for(const auto word:draft_words) {
                    if(!editor.text.empty())editor.text+=' ';
                    for(int bit=9;bit>=0;--bit)editor.text+=(word&(1U<<bit))?'1':'0';
                }
            } else {
                datapump::Bytes bits;
                for(const auto byte:editor.text) {
                    if(std::isspace(static_cast<unsigned char>(byte)))continue;
                    if(byte!='0'&&byte!='1')throw datapump::Error("Use 0 or 1");
                    if(bits.size()==datapump::matrix::message_raw_bit_limit())
                        throw datapump::Error("Maximum "+std::to_string(datapump::matrix::message_raw_bit_limit())+" bits");
                    bits.push_back(static_cast<std::uint8_t>(byte-'0'));
                }
                if(bits.empty())return;
                draft_words=datapump::matrix::encode_message(datapump::matrix::MessageKind::raw_bits,bits);
                draft_count=draft_words.size();
                const auto wire_bits=draft_words.size()*10;
                editor.display_text=std::to_string(wire_bits)+" bits";
                if(wire_bits!=bits.size())editor.display_text+=" incl. "+std::to_string(wire_bits-bits.size())+" pad";
            }
        } catch(const std::exception& error) {
            draft_count=0;
            draft_error=error.what();
            editor.display_text=draft_error;
        }
    }
    void refresh_qr() {
        const auto text=editor_mode()=="text"?
            std::string_view(fields[index(Field::matrix_message_text)].text):std::string_view{};
        const auto& brightness=fields[index(Field::matrix_qr_brightness)].selected;
        if(text==qr_text&&brightness==qr_brightness)return;
        qr_text=text;
        qr_brightness=brightness;
        qr_error.clear();
        const auto mode=brightness=="normal"?plots::QrBrightness::normal:
            brightness=="dim"?plots::QrBrightness::dim:
            brightness=="off"?plots::QrBrightness::off:plots::QrBrightness::dark;
        std::optional<QrCode> code;
        try {if(!text.empty()&&mode!=plots::QrBrightness::off)code=encode_qr(text);}
        catch(const Error& error) {qr_error=error.what();}
        qr_drawable=code.has_value();
        qr=plots::PlotSnapshot::qr(std::move(code),mode);
        ++qr_revision;
    }
    std::vector<std::uint16_t> compose_message() const {
        if(private_draft())return private_words();
        if(!draft_error.empty())throw datapump::Error(draft_error);
        if(draft_words.empty())throw datapump::Error("Enter message text or transmit bits on Console");
        return draft_words;
    }
    unsigned preamble_repeats() const {
        if(!applied_link||!applied_link->profile.wide_eme_capture||!applied_link->profile.eme_rolling_waveform())return 0;
        const auto& selection=fields[index(Field::matrix_preamble_repeats)].selected;
        if(selection=="auto")return applied_link->recommended_lead_in_repeats;
        return static_cast<unsigned>(selection.front()-'0');
    }
    void update_preamble_readout() {
        auto& field=fields[index(Field::matrix_preamble_repeats)];
        field.enabled=applied_link&&applied_link->profile.wide_eme_capture&&applied_link->profile.eme_rolling_waveform();
        const auto repeats=preamble_repeats();
        field.display_text=field.selected=="auto"?
            (repeats?"Auto · "+std::to_string(repeats):"Auto · Off"):"";
    }
    unsigned quiet_slots() const {
        if(on_satellite)return datapump::matrix::satellite_quiet_slots;
        return fields[index(Field::matrix_quiet_slots)].selected=="2"?2U:1U;
    }
    std::vector<std::uint16_t> compose_transmission(unsigned& inter_message_quiet_slots) const {
        const auto message=compose_message();
        const auto repeats=preamble_repeats();
        inter_message_quiet_slots=repeats?quiet_slots():0;
        if(!repeats)return message;
        return datapump::matrix::acquisition_train(message,repeats,inter_message_quiet_slots,private_draft());
    }
    ui::FieldState& signals() {return fields[index(Field::matrix_signals)];}
    ui::FieldState& signal_detail() {return fields[index(Field::matrix_signal_detail)];}

    bool transmitting_plots() const {return (transmit_worker&&live_selected()&&!duplex_selected())||
        (!discard_receive_output&&simulation_output_active);}
    bool showing_transmit() const {
        return transmitting_plots()||fields[index(Field::matrix_scope_view)].selected=="transmit";
    }
    const Waterfall& plot_history() const {return showing_transmit()?transmit_waterfall:waterfall;}
    Waterfall& plot_history() {return showing_transmit()?transmit_waterfall:waterfall;}
    const char* transmit_caption() const {return transmit_is_simulated?"Simulated TX source · before channel":"TX output";}

    auto visible_transmit_tones() const {
        const auto end=transmit_waterfall.selected_capture_end();
        const auto duration=transmit_waterfall.scope_window_samples();
        const auto first=end>duration?end-duration:0;
        const auto onset=[](const auto& tone){return tone->first_sample;};
        const auto finish=[](const auto& tone){return tone->end_sample;};
        const auto begin=std::ranges::upper_bound(transmit_tones,first,{},finish);
        const auto last=transmit_waterfall.zoom()?
            std::ranges::lower_bound(begin,transmit_tones.end(),end,{},onset):
            std::ranges::upper_bound(begin,transmit_tones.end(),end,{},finish);
        return std::ranges::subrange(begin,last);
    }

    BitmapSource transmit_scope() const {
        const auto tones=visible_transmit_tones();
        return transmit_tone_scope_source(std::vector(tones.begin(),tones.end()),
            transmit_waterfall.selected_capture_end(),transmit_waterfall.scope_window_samples(),
            640,112,transmit_waterfall.zoom()!=0,transmit_waterfall.zoom());
    }

    std::string transmit_scope_caption() const {
        const auto end=transmit_waterfall.selected_capture_end();
        const auto tones=visible_transmit_tones();
        const auto timebase=tones.empty()?transmit_waterfall.scope_timebase():tones.back()->if_timebase;
        std::ostringstream text;
        text<<transmit_caption()<<" · ";
        if(!tones.empty()) {
            const auto& tone=*tones.back();
            if(tone.hop_shift_hz)text<<"FHSS start shift "<<launch_command::format_number(*tone.hop_shift_hz)<<" Hz · ";
            text<<"Tone "<<tone.slot+1<<" · coherence ";
            if(std::isfinite(tone.coherence))text<<std::fixed<<std::setprecision(0)<<tone.coherence*100<<'%';
            else text<<"unavailable";
            if(tone.sampled_excerpt)text<<" · "<<scope_duration_caption(
                (tone.end_sample-tone.first_sample)/tone.if_timebase.iq_rate,tone.if_timebase)<<" sampled I/Q per tone";
        } else text<<"Waiting for a full output tone in view";
        text<<" · ending at sample "<<end<<" · "
            <<scope_duration_caption(transmit_waterfall.scope_window_samples()/transmit_waterfall.iq_rate(),timebase)
            <<" window · "<<scope_downmix_caption(timebase);
        if(!tones.empty())text<<" · Blue reference · red measured · impulse spikes";
        return text.str();
    }

    void move_history(std::size_t age,bool dragging=false) {
        history_dragging=dragging;
        auto& plots=plot_history();
        const auto count=plots.history_size();
        age=count?std::min(age,count-1):0;
        const bool follow=age==0;
        if(follow) {
            waterfall.set_zoom(0);
            transmit_waterfall.set_zoom(0);
            plots.set_follow(true);
        } else plots.select_row(age);
        resume_history_after_idle(!follow);
        publish_history_change();
    }
    void resume_history_after_idle(bool inspecting=true) {
        follow_after=inspecting&&!history_dragging?std::optional{ReplayClock::now()+history_idle}:std::nullopt;
    }
    void zoom_history(bool zoom_in) {
        auto& plots=plot_history();
        const auto previous=plots.zoom();
        if(!plots.history_size()||(!zoom_in&&!previous))return;
        plots.set_zoom(zoom_in?previous+1:previous-1);
        if(!previous&&!plots.zoom())return;
        plots.set_follow(false);
        resume_history_after_idle();
        publish_history_change();
    }
    void publish_history_change() {
        unavailable_message.clear();
        ++bitmap_revision;
        refresh_decision();
        ++revision;
    }
    void select_message(std::string_view id) {
        const auto anchor=messages.latest_data(id);
        if(!anchor) {
            if(messages.is_auxiliary(id)) {
                messages.select(id,signals(),signal_detail());
                unavailable_message=id;
                history_dragging=false;
                resume_history_after_idle();
                ++revision;
            }
            return;
        }
        if(!transmitting_plots()&&anchor->generation==receive_generation&&
           waterfall.seek_data(anchor->sample,anchor->ordinal)) {
            fields[index(Field::matrix_scope_view)].selected=receive_scope_view;
            history_dragging=false;
            resume_history_after_idle();
            publish_history_change();
        } else {
            messages.select(id,signals(),signal_detail());
            unavailable_message=id;
            history_dragging=false;
            resume_history_after_idle();
            show_unavailable_message();
            ++revision;
        }
    }
    void show_unavailable_message() {
        if(signals().selected!=unavailable_message||unavailable_message.empty()||messages.is_auxiliary(unavailable_message))return;
        const std::string_view notice=transmitting_plots()?"\nPlots are showing transmit output.":
            "\nPlot samples for this message are outside the current receive history.";
        auto& text=signal_detail().text;
        if(!text.ends_with(notice))text+=notice;
    }
    bool refresh_decision() {
        if(decision_bitmap_revision==bitmap_revision)return false;
        decision_bitmap_revision=bitmap_revision;
        auto& scroll=fields[index(Field::matrix_history_scroll)].scroll;
        const auto& plots=plot_history();
        const auto count=plots.history_size();
        const auto max=count?static_cast<int>(count-1):0;
        const ui::ScrollPosition current_scroll{max-static_cast<int>(plots.selected_row()),max,
            static_cast<int>(plots.history_viewport_rows())};
        bool changed=scroll!=current_scroll;
        scroll=current_scroll;
        const auto cursor=plots.cursor();
        const auto update=[&](Field field,std::string current) {
            auto& text=fields[index(field)].text;
            if(text==current)return;
            text=std::move(current);
            changed=true;
        };
        if(showing_transmit()) {
            update(Field::matrix_decision,std::string(transmit_caption())+
                "\nEnding at sample "+std::to_string(cursor.end));
            update(Field::matrix_results,"Viewing transmit output");
            return changed;
        }
        const auto previous_selection=signals().selected;
        if(unavailable_message.empty()) {
            if(plots.follow())messages.follow_latest(signals(),signal_detail());
            else if(cursor.receipt)messages.select_event(receive_generation,cursor.receipt->ordinal,
                cursor.receipt->first_sample,signals(),signal_detail());
            else messages.select_event(receive_generation,{},cursor.end?
                std::optional{cursor.end-1}:std::nullopt,signals(),signal_detail());
        } else show_unavailable_message();
        changed|=previous_selection!=signals().selected;
        auto decision=waterfall.decision_text(pass_replay_mode);
        if(cursor.receipt&&cursor.receipt->decision==datapump::matrix::Decision::data&&
           cursor.receipt->receive_audio_center_hz==datapump::matrix::wide_eme_audio_center_hz) {
            std::ostringstream offset;
            offset<<" · RX offset "<<std::showpos<<std::fixed<<std::setprecision(1)
                <<cursor.receipt->carrier_hz<<" Hz";
            const auto first_line=decision.find('\n');
            decision.insert(first_line==std::string::npos?decision.size():first_line,offset.str());
        }
        update(Field::matrix_decision,std::move(decision));
        if(cursor.receipt) {
            auto event=std::ranges::find_if(result_events,[&](const ResultEvent& item) {
                return item.receipt.lock()==cursor.receipt;
            });
            if(event!=result_events.end()) {
                std::ostringstream history;
                history<<std::fixed<<std::setprecision(2)
                    <<static_cast<double>(cursor.end)/waterfall.iq_rate()<<" s in view";
                for(unsigned count=0;count<8;++count) {
                    history<<'\n'<<event->text;
                    if(event==result_events.begin())break;
                    --event;
                }
                update(Field::matrix_results,history.str());
                return changed;
            }
        }
        update(Field::matrix_results,cursor.end?"Awaiting scored word at this time":
            "No recovered words or completion receipts");
        return changed;
    }

    void update_radio_fields() {
        const bool enabled=!simulation_only&&fields[index(Field::matrix_radio_mode)].selected=="calibrated";
        for(const auto field:{Field::matrix_radio_cover,Field::matrix_radio_cover_unit,
            Field::matrix_radio_reference,Field::matrix_radio_reference_unit})
            fields[index(field)].enabled=enabled;
        fields[index(Field::matrix_radio_mode)].enabled=!simulation_only;
        update_helper_fields();
    }

    bool wide_offset_active() const { return applied_link&&applied_link->profile.wide_offset_pool(); }
    bool sub9_active() const { return applied_link&&applied_link->profile.sub9(); }

    void update_search_fields() {
        for(const auto field:manual_search_controls)
            fields[index(field)].enabled=!wide_offset_active()&&!sub9_active();
        update_preamble_readout();
    }

    void show_effective_geometry() {
        const bool coded=applied_link&&applied_link->profile.coded_mfsk;
        const bool extra_visits=applied_link&&applied_link->profile.long_tone_energy()&&applied_link->profile.copies>4;
        const auto automatic=wide_offset_active()||sub9_active()||coded||extra_visits;
        for(const auto field:{Field::matrix_hold,Field::matrix_copies,Field::matrix_position_pool,Field::matrix_hopping})
            fields[index(field)].enabled=!sub9_active();
        // Auto can choose visit counts and divisions outside the manual menus.
        // Keep only the current extra value, plus the permanent Sub9 entry.
        for(const auto field:{Field::matrix_copies,Field::matrix_hold}) {
            auto& state=fields[index(field)];
            std::erase_if(state.options,[&](const auto& option) {
                return !option.enabled&&!(field==Field::matrix_hold&&option.id=="20");
            });
            if(std::ranges::none_of(state.options,[&](const auto& option){return option.id==state.selected;}))
                state.options.push_back({state.selected,state.selected+(field==Field::matrix_hold?" cells (Auto)":" (Auto)"),false});
        }
        fields[index(Field::matrix_hold)].display_text=coded?
            launch_command::format_number(applied_link->profile.tone_samples()/applied_link->profile.iq_rate_hz())+
                " s MFSK tone (Auto)":automatic?
                    std::to_string(applied_link->profile.cells_per_tone)+" cells (Auto)":std::string{};
        fields[index(Field::matrix_copies)].display_text=automatic?
            std::to_string(applied_link->profile.copies)+" (Auto)":std::string{};
        fields[index(Field::matrix_position_pool)].display_text=automatic?
            std::to_string(applied_link->profile.position_count())+" positions (Auto)":std::string{};
        fields[index(Field::matrix_hopping)].display_text=automatic?"Off (Auto)":"";
    }

    void store_carrier(launch_command::MatrixLinkPatch& settings) const {
        const auto& power=fields[index(Field::matrix_carrier_power)].selected;
        const auto& ratio=fields[index(Field::matrix_carrier_ratio)].selected;
        const auto& call=fields[index(Field::matrix_carrier_callsign)].text;
        const auto& aux=fields[index(Field::matrix_aux_only)].selected;
        settings.helper_power_w=power=="0"?std::nullopt:std::optional{std::stod(power)};
        settings.helper_ratio_limit_db=ratio=="90"?std::nullopt:std::optional{std::stod(ratio)};
        settings.helper_callsign=call.empty()&&power=="0"&&aux=="Off"?std::nullopt:std::optional{call};
        settings.aux_only=aux=="Off"?std::nullopt:std::optional{aux};
    }

    std::optional<datapump::matrix::CarrierSettings> console_carrier() const {
        // The satellite quote assigns the entire drive to Matrix DATA.
        // Keep the Console beacon and its public callsign on the Console.
        if(on_satellite)return {};
        const auto& aux=fields[index(Field::matrix_aux_only)].selected;
        const auto power=std::stod(fields[index(Field::matrix_carrier_power)].selected);
        if(!power&&aux=="Off")return {};
        return datapump::matrix::CarrierSettings{
            .data_watts=declared_fsk_watts().value_or(0.),.helper_watts=power,
            .ratio_limit_db=std::stod(fields[index(Field::matrix_carrier_ratio)].selected),
            .callsign=fields[index(Field::matrix_carrier_callsign)].text,.aux_only=aux};
    }

    void carrier_changed() {
        store_carrier(accepted_link_settings);
        if(!link_command_edited)
            fields[index(Field::matrix_link_command)].text=launch_command::format_matrix_link(accepted_link_settings);
        update_helper_fields();
        ++revision;
    }

    void update_helper_fields() {
        const bool aux_only=fields[index(Field::matrix_aux_only)].selected!="Off";
        fields[index(Field::matrix_carrier_power)].enabled=!aux_only;
        fields[index(Field::matrix_carrier_ratio)].enabled=!aux_only;
        auto& status=fields[index(Field::matrix_carrier_status)];
        status.text.clear();
        const auto carrier=console_carrier();
        if(carrier) {
            fields[index(Field::matrix_helper_tx)].selected="off";
            fields[index(Field::matrix_helper_live_tx)].selected="off";
            try {
                const auto p=profile();
                const datapump::matrix::CarrierWaveform source(p,*carrier,0,p.block_samples());
                std::ostringstream text;
                text<<std::setprecision(4);
                if(!source.peak_amplitude())text<<"No power left after FSK";
                else {
                    if(!aux_only) {
                        const auto high=source.pilot_watts()/(1+datapump::helper::low_pilot_relative_power);
                        text<<"High "<<high<<" W · Low "<<source.pilot_watts()-high<<" W · ";
                    }
                    text<<"Aux "<<source.auxiliary_watts()<<" W";
                }
                status.text=text.str();
            } catch(const std::exception& e) {status.text=e.what();}
        } else if(!fields[index(Field::matrix_carrier_callsign)].text.empty())
            status.text="Beacon off · callsign will not be transmitted";
        bool zero_shift=false;
        try {zero_shift=std::stod(fields[index(Field::matrix_shift)].text)==0.;}
        catch(const std::exception&) {}
        const bool guarded=!on_satellite&&fields[index(Field::matrix_position_pool)].selected=="guarded"&&zero_shift&&
            !accepted_link_settings.fhss.has_value()&&
            !wide_offset_active()&&!sub9_active()&&
            !(applied_link&&applied_link->profile.audio_carrier_hz&&
              applied_link->profile.transmit_audio_center_hz()!=datapump::matrix::grid_center_hz);
        const bool sim_helper=guarded&&fields[index(Field::matrix_helper_tx)].selected=="on";
        const bool live_helper=guarded&&!simulation_only&&
            fields[index(Field::matrix_radio_mode)].selected=="calibrated"&&
            fields[index(Field::matrix_helper_live_tx)].selected=="on";
        const bool shared_helper_settings=sim_helper||live_helper;
        for(const auto field:{Field::matrix_helper_lead,Field::matrix_helper_tail,
            Field::matrix_helper_high_db,Field::matrix_helper_aux_mode})
            fields[index(field)].enabled=shared_helper_settings;
        fields[index(Field::matrix_helper_aux_db)].enabled=shared_helper_settings&&
            fields[index(Field::matrix_helper_aux_mode)].selected=="on";
        fields[index(Field::matrix_helper_tx)].enabled=guarded&&!carrier;
        fields[index(Field::matrix_helper_live_assist)].enabled=guarded&&live_selected();
        fields[index(Field::matrix_helper_sim_assist)].enabled=guarded&&
            fields[index(Field::matrix_source)].selected=="simulation";
        fields[index(Field::matrix_helper_live_tx)].enabled=!carrier&&(live_helper||
            (guarded&&!simulation_only&&fields[index(Field::matrix_radio_mode)].selected=="calibrated"));
        fields[index(Field::matrix_helper_stray_limit)].enabled=live_helper;
        const auto selected_helper=[&](Field field) {
            const auto& state=fields[index(field)];
            return state.enabled&&state.selected=="on";
        };
        const bool show_carriers=carrier.has_value()||selected_helper(Field::matrix_helper_tx)||
            selected_helper(Field::matrix_helper_live_tx)||selected_helper(Field::matrix_helper_live_assist)||
            selected_helper(Field::matrix_helper_sim_assist);
        const bool receive_band_changed=waterfall.set_carrier_band_visible(show_carriers);
        const bool transmit_band_changed=transmit_waterfall.set_carrier_band_visible(show_carriers);
        if(receive_band_changed||transmit_band_changed)++bitmap_revision;
    }

    datapump::matrix::Profile configured_waveform() const {
        datapump::matrix::Profile result;
        result.waveform=effective_waveform;
        result.cells_per_tone=static_cast<unsigned>(std::stoul(fields[index(Field::matrix_hold)].selected));
        return result;
    }

    unsigned mfsk_message_words() const {
        const auto& value=fields[index(Field::matrix_mfsk_message_words)].text;
        if(value.empty()||value=="Auto"||value=="auto"||value=="0")return 0;
        unsigned words=0;
        const auto parsed=std::from_chars(value.data(),value.data()+value.size(),words);
        if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||words<2||
           words>datapump::matrix::Profile::mfsk_max_message_words)
            throw std::invalid_argument("MFSK span must be Auto or an integer from 2 to "+
                std::to_string(datapump::matrix::Profile::mfsk_max_message_words));
        return words;
    }

    datapump::matrix::Profile configured_profile() const {
        auto result=configured_waveform();
        result.address_mode=datapump::matrix::AddressMode::utc;
        result.copies=static_cast<unsigned>(std::stoul(fields[index(Field::matrix_copies)].selected));
        result.position_pool=fields[index(Field::matrix_position_pool)].selected=="guarded"?
            datapump::matrix::PositionPool::hf_guarded_128:datapump::matrix::PositionPool::hf_wide_352;
        result.nominal_shift_hz=std::stoi(fields[index(Field::matrix_shift)].text);
        result.hopping=fields[index(Field::matrix_hopping)].selected=="hop04";
        const auto& epoch_text=fields[index(Field::matrix_epoch)].text;
        const auto epoch_parse=std::from_chars(epoch_text.data(),epoch_text.data()+epoch_text.size(),result.epoch);
        if(epoch_parse.ec!=std::errc{}||epoch_parse.ptr!=epoch_text.data()+epoch_text.size())
            throw std::invalid_argument("Address epoch must be a nonnegative integer");
        return result;
    }
    datapump::matrix::Profile profile() const {
        auto result=console_profile();
        // Bind after restoring the waveform. The cached Console plan may
        // predate the current satellite, or a return to terrestrial tuning.
        result.satellite_channel=on_satellite?satellites.tracking_channel():external_channel;
        // The Console's stored profile may contain a terrestrial list even
        // when Legacy supplies satellite tuning. Keep that list off the air.
        if(satellite_no_hops())result.fhss={};
        return result;
    }
    datapump::matrix::Profile console_profile() const {
        auto configured=configured_profile();
        if(applied_link&&satellite_attempt&&
           applied_link->profile.absolute_carrier_hz==satellite_attempt->carrier&&
           applied_link->profile.fm_compact==satellite_attempt->fm_compact&&
           applied_link->profile.so131_narrow==satellite_attempt->so131_narrow) {
            // Use the whole tracking profile, including the MFSK alphabet,
            // even when the Console previously used guarded HF positions.
            auto p=applied_link->profile;
            p.epoch=configured.epoch;
            return p;
        }
        if(!wide_offset_active()&&!sub9_active()) {
            if(applied_link) {
                const auto& applied=applied_link->profile;
                if(applied.coded_mfsk&&!applied.fm_compact&&!applied.so131_narrow&&configured.waveform==applied.waveform&&
                    configured.copies==applied.copies&&configured.cells_per_tone==applied.cells_per_tone&&
                    configured.position_pool==applied.position_pool&&configured.hopping==applied.hopping) {
                    // The fields do not describe the whole coded geometry.
                    // Retain the planned transition and interleave limits together.
                    auto p=applied;
                    p.epoch=configured.epoch;
                    return p;
                }
                configured.audio_carrier_hz=applied.audio_carrier_hz;
                configured.rf_shift_hz=applied.rf_shift_hz;
                configured.absolute_carrier_hz=applied.absolute_carrier_hz;
                configured.fec_channel=applied.fec_channel;
                configured.fhss=applied.fhss;
            } else {
                const auto inputs=link_inputs(accepted_link_settings);
                inputs.apply_channel(configured);
                datapump::matrix::configure_fhss(configured,inputs.fhss,
                    inputs.transmit_dbm-inputs.path_loss_db-inputs.noise_dbm_hz,inputs.spread);
            }
            return configured;
        }
        auto effective=applied_link->profile;
        effective.epoch=configured.epoch;
        return effective;
    }
    std::optional<double> declared_fsk_watts() const {
        return unit_value_to_watts(fields[index(Field::matrix_radio_fsk)].text,
            fields[index(Field::matrix_radio_fsk_unit)].selected,false);
    }
    std::optional<clock_sync::Policy> clock_policy() const {
        const auto& accuracy=fields[index(Field::matrix_clock_accuracy)].text;
        const auto& region=fields[index(Field::matrix_clock_region)].text;
        const auto& offset=fields[index(Field::matrix_clock_offset)].text;
        if(clock_sync::is_default(accuracy)&&clock_sync::is_default(region)&&clock_sync::is_default(offset))return {};
        const auto duration_or=[&](const std::string& value,double fallback) {
            return clock_sync::is_default(value)?fallback:clock_sync::duration(value);
        };
        clock_sync::Policy policy{duration_or(accuracy,.001),duration_or(region,.001),duration_or(offset,0.)};
        clock_sync::validate(policy);
        return policy;
    }
    void clock_fields(const std::optional<clock_sync::Policy>& policy) {
        fields[index(Field::matrix_clock_accuracy)].text=policy?clock_sync::duration_text(policy->accuracy_seconds):"Default";
        fields[index(Field::matrix_clock_region)].text=policy?clock_sync::duration_text(policy->region_seconds):"Default";
        fields[index(Field::matrix_clock_offset)].text=policy?clock_sync::duration_text(policy->offset_seconds):"Default";
    }
    bool simple_mode=false;
    bool clock_default_explicit=false, audio_default_explicit=false;
    launch_command::MatrixLinkPatch link_settings() const {
        const auto number=[&](Field field,const char* label) {
            const auto& text=fields[index(field)].text;
            double value=0;
            const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
            if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||!std::isfinite(value))
                throw std::invalid_argument(std::string(label)+" must be finite and numeric");
            return value;
        };
        const auto& environment=fields[index(Field::matrix_link_environment)].selected;
        launch_command::MatrixCarrierMotion motion;
        if(environment=="daily")motion.experimental_daily=true;
        else if(environment=="custom")motion.slew_hz_per_second=number(Field::matrix_link_carrier_slew,
            "Measured carrier slew");
        else {
            motion.environment=environment;
            const auto& rf_environment=fields[index(Field::matrix_link_rf_environment)].selected;
            if(environment!="offset-only"&&rf_environment!="inherit")motion.rf_environment=rf_environment;
        }
        const auto optional_number=[&](Field field,std::string_view automatic,const char* label) -> std::optional<double> {
            const auto& value=fields[index(field)].text;
            if(value==automatic)return {};
            return number(field,label);
        };
        const auto if_frequency=optional_number(Field::matrix_link_if_frequency,"Off","Radio IF");
        const auto mfsk_words=mfsk_message_words();
        const auto& capture=fields[index(Field::matrix_link_capture)].selected;
        launch_command::MatrixLinkPatch settings{.transmit_power=launch_command::MatrixPower{number(Field::matrix_radio_fsk,"TX power"),
                fields[index(Field::matrix_radio_fsk_unit)].selected},
            .path_loss_db=number(Field::matrix_link_loss,"Path loss"),
            .noise_dbm_hz=number(Field::matrix_link_noise,"Receiver noise density"),
            .reserve_db=number(Field::matrix_link_reserve,"Extra margin"),
            .shift_hz=launch_command::parse_matrix_rf_shift(fields[index(Field::matrix_link_rf_shift)].text),
            .baseband_oscillator=fields[index(Field::matrix_link_baseband)].selected,
            .shift_oscillator=fields[index(Field::matrix_link_shift_oscillator)].selected,
            .spread=fields[index(Field::matrix_link_spread)].selected,
            .waveform=fields[index(Field::matrix_profile)].selected,
            .mfsk_message_words=mfsk_words?std::optional{mfsk_words}:std::nullopt,
            .carrier_motion=motion,
            .carrier=launch_command::parse_matrix_carrier(fields[index(Field::matrix_link_carrier)].text),
            .receive_tuned_rf_error_hz=optional_number(Field::matrix_link_tuned_rf_error,"Auto","Tuned RX error"),
            .if_frequency_hz=if_frequency,
            .if_oscillator=if_frequency&&*if_frequency!=0.?
                std::optional{fields[index(Field::matrix_link_if_oscillator)].selected}:std::nullopt,
            .wide_eme_capture=capture=="wide-eme"||capture=="wide-eme-coarse"?std::optional{true}:std::nullopt,
            .wide_eme_coarse=capture=="wide-eme-coarse"?std::optional{true}:std::nullopt,
            .ordinary_eme_capture=capture=="ordinary"?std::optional{true}:std::nullopt,.doppler={},.fec_channel={}};
        store_carrier(settings);
        const auto& channel=fields[index(Field::matrix_fec_channel)].text;
        // An incomplete name must not rekey a pending change to another setting.
        if(!channel_ready())settings.fec_channel=accepted_link_settings.fec_channel;
        else if(channel!="0")settings.fec_channel=channel;
        // Selecting List opens its editor. Until Apply succeeds, other link
        // edits must continue to use the accepted receive schedule.
        const auto mode=needs_fhss_list()?accepted_link_settings.fhss.value_or("off"):
            fields[index(Field::matrix_fhss)].selected;
        const auto& dwell=fields[index(Field::matrix_fhss_dwell)].selected;
        if(mode!="off")settings.fhss=mode;
        if(dwell!="auto")settings.fhss_dwell=dwell;
        if(mode=="fake-list")settings.fhss_list=applied_fhss_list;
        if(explicit_hop_range) {
            const auto range=fhss::parse_range(fields[index(Field::transceiver_fhss_lower)].text,
                                               fields[index(Field::transceiver_fhss_upper)].text);
            settings.fhss_lower=launch_command::format_number(range.lower_hz);
            settings.fhss_upper=range.upper_hz?launch_command::format_number(*range.upper_hz):"Auto";
        }
        if(fixed_doppler_available(settings)) {
            const auto doppler=tuning::parse_doppler(fields[index(Field::matrix_link_doppler)].text);
            if(doppler.velocity_c!=0.)settings.doppler=doppler.canonical;
        }
        const auto policy=clock_policy();
        if(policy||clock_default_explicit)settings.clock_sync=clock_sync::format(policy);
        const auto& audio=fields[index(Field::matrix_audio_error)].text;
        const auto audio_seconds=clock_sync::parse_audio_error(audio);
        if(!clock_sync::is_default(audio))settings.audio_error=clock_sync::duration_text(audio_seconds);
        else if(audio_default_explicit)settings.audio_error="default";
        return settings;
    }
    static datapump::matrix::Fhss hop_settings(std::string_view mode,std::string_view dwell,std::string_view list) {
        using datapump::matrix::FhssMode;
        datapump::matrix::Fhss hops;
        switch(fhss::parse(mode)) {
        case fhss::Preference::off:break;
        case fhss::Preference::fcc:hops.mode=FhssMode::fcc;break;
        case fhss::Preference::eu:hops.mode=FhssMode::eu;break;
        case fhss::Preference::list:
            hops.mode=FhssMode::list;
            if(!list.empty())hops.shifts_hz=fhss::parse_matrix_list(list);
            break;
        }
        if(dwell!="auto") {
            for(const auto ms:datapump::matrix::fhss_dwells_ms)
                if(dwell==launch_command::format_number(ms/1000.))hops.dwell_ms=ms;
            if(!hops.dwell_ms)throw std::invalid_argument("Unsupported Matrix FHSS dwell.");
        }
        return hops;
    }
    SuiteFhssRuns suite_hop_settings() const {
        SuiteFhssRuns runs{};
        for(std::size_t i=0;i<runs.size();++i) {
            const auto& controls=suite_hop_fields[i];
            const auto& mode=fields[index(controls.mode)].selected;
            if(mode=="skip")continue;
            runs[i].channels=hop_settings(mode,fields[index(controls.dwell)].selected,applied_fhss_list);
            runs[i].loss_percent=static_cast<unsigned>(std::stoul(fields[index(controls.loss)].selected));
        }
        return runs;
    }
    SuiteInterferenceRuns suite_interference_settings() const {
        SuiteInterferenceRuns runs=default_suite_interference;
        for(std::size_t i=0;i<runs.size();++i)
            runs[i]=fields[index(Field::matrix_suite_interference_8)+i].selected;
        return runs;
    }
    std::string suite_interference_family_setting() const {
        return fields[index(Field::matrix_suite_interference_family)].selected;
    }
    datapump::matrix::LinkInputs link_inputs(const launch_command::MatrixLinkPatch& settings) const {
        if(!settings.transmit_power||!settings.path_loss_db||!settings.noise_dbm_hz||!settings.reserve_db||
           !settings.shift_hz||!settings.baseband_oscillator||!settings.shift_oscillator||!settings.spread)
            throw std::invalid_argument("Matrix link declaration is incomplete");
        const auto& power=*settings.transmit_power;
        const auto watts=unit_value_to_watts(launch_command::format_number(power.value),power.unit,false);
        if(!watts||!std::isfinite(*watts)||*watts<=0)
            throw std::invalid_argument("TX power must be positive in W, mW, uW or dBm");
        datapump::matrix::LinkInputs inputs{.transmit_dbm=10.*std::log10(*watts)+30.,.path_loss_db=*settings.path_loss_db,
            .noise_dbm_hz=*settings.noise_dbm_hz,.reserve_db=*settings.reserve_db,.shift_hz=effective_rf_shift(settings),
            .baseband_oscillator=*settings.baseband_oscillator,.shift_oscillator=*settings.shift_oscillator,
            .spread=*settings.spread};
        inputs.mfsk_message_words=settings.mfsk_message_words.value_or(0);
        inputs.nominal_rf_shift_hz=settings.shift_hz;
        inputs.fec_channel=datapump::matrix::FecChannel::parse(settings.fec_channel.value_or("0"));
        inputs.fhss=hop_settings(settings.fhss.value_or("off"),settings.fhss_dwell.value_or("auto"),
                                 settings.fhss_list.value_or(""));
        if(settings.fhss_lower||settings.fhss_upper)
            inputs.fhss.range=fhss::parse_range(settings.fhss_lower.value_or("0"),settings.fhss_upper.value_or("Auto"));
        if(inputs.fhss.mode==datapump::matrix::FhssMode::list&&inputs.fhss.shifts_hz.empty())
            throw std::invalid_argument("Enter RF Shift frequencies on the FHSS tab and choose Apply list.");
        if(settings.carrier)inputs.carrier_hz=settings.carrier->hz;
        // The active radio and the pass forecast must compare the same
        // alphabet choices. Do not change restored Console declarations.
        inputs.allow_dense_mfsk=satellite_attempt&&satellite_attempt->loss&&
            inputs.carrier_hz==satellite_attempt->carrier;
        if(settings.receive_tuned_rf_error_hz&&*settings.receive_tuned_rf_error_hz!=0.)
            inputs.receive_tuned_rf_error_hz=settings.receive_tuned_rf_error_hz;
        if(settings.if_frequency_hz&&*settings.if_frequency_hz!=0.) {
            if(!settings.if_oscillator)throw std::invalid_argument("Select the IF radio oscillator.");
            inputs.if_radio=datapump::matrix::IfRadio{*settings.if_frequency_hz,*settings.if_oscillator};
        }
        inputs.wide_eme_capture=settings.wide_eme_capture.value_or(false);
        inputs.wide_eme_coarse=settings.wide_eme_coarse.value_or(false);
        inputs.allow_automatic_eme_capture=!settings.ordinary_eme_capture.value_or(false);
        if(settings.carrier_motion) {
            const auto& motion=*settings.carrier_motion;
            inputs.carrier_slew_hz_per_second=motion.slew_hz_per_second;
            inputs.experimental_daily_carrier=motion.experimental_daily;
            using datapump::matrix::parse_oscillator_environment;
            inputs.oscillator_environment=parse_oscillator_environment(motion.environment);
            if(motion.baseband_environment)inputs.baseband_oscillator_environment=parse_oscillator_environment(*motion.baseband_environment);
            if(motion.rf_environment)inputs.rf_oscillator_environment=parse_oscillator_environment(*motion.rf_environment);
        }
        if(satellite_attempt&&!satellite_attempt->converter&&
           inputs.carrier_hz==satellite_attempt->carrier) {
            apply_satellite_rf_reference(inputs);
            inputs.interruption=satellite_attempt->interruption;
            inputs.fm_compact=satellite_attempt->fm_compact;
        }
        return inputs;
    }
    void refresh_oscillator_options(const datapump::matrix::LinkInputs* inputs=nullptr) {
        auto& baseband=fields[index(Field::matrix_link_environment)];
        auto& rf=fields[index(Field::matrix_link_rf_environment)];
        const auto& shift=fields[index(Field::matrix_link_shift_oscillator)].selected;
        const bool whole_link=baseband.selected=="offset-only"||baseband.selected=="custom"||baseband.selected=="daily";
        rf.enabled=!whole_link&&shift!="baseband-clock"&&shift!="off";
        rf.display_text=whole_link?"Whole-link mode":shift=="baseband-clock"?"Shared reference":shift=="off"?"Off":"";
        for(const bool independent_rf:{false,true}) {
            auto& state=independent_rf?rf:baseband;
            state.options.clear();
            if(independent_rf)state.options.push_back({"inherit","Match baseband"});
            for(const auto& [environment,label]:oscillator_environments) {
                if(independent_rf&&environment==OscillatorEnvironment::offset_only)continue;
                std::string text(label);
                if(inputs&&environment!=OscillatorEnvironment::automatic&&environment!=OscillatorEnvironment::offset_only&&
                   (!independent_rf||rf.enabled)) {
                    auto scenario=*inputs;
                    scenario.oscillator_environment=OscillatorEnvironment::automatic;
                    scenario.carrier_slew_hz_per_second.reset();
                    scenario.experimental_daily_carrier=false;
                    (independent_rf?scenario.rf_oscillator_environment:scenario.baseband_oscillator_environment)=environment;
                    const auto estimate=datapump::matrix::estimate_oscillator_motion(scenario);
                    const auto& component=independent_rf?estimate.rf:estimate.baseband;
                    if(component.ppm>0.)text+=" · "+launch_command::format_number(component.percent)+"%/"+
                        launch_command::format_number(component.ppm)+" ppm/"+environment_interval(component.seconds);
                }
                state.options.push_back({std::string(datapump::matrix::oscillator_environment_id(environment)),std::move(text)});
            }
        }
        if(baseband.selected=="custom")baseband.options.push_back({"custom","Measured override"});
        if(baseband.selected=="daily")baseband.options.push_back({"daily","Daily experiment"});
    }
    static void describe_oscillator_environment(std::ostream& display,const datapump::matrix::LinkInputs& inputs,
                                                 const datapump::matrix::Profile& profile) {
        if(inputs.experimental_daily_carrier||inputs.carrier_slew_hz_per_second)return;
        if(inputs.oscillator_environment==OscillatorEnvironment::offset_only) {
            display<<"Oscillator environment · Offset only\n";
            return;
        }
        const auto estimate=datapump::matrix::estimate_oscillator_motion(inputs);
        const auto baseband_environment=estimate.baseband.environment;
        const auto rf_environment=estimate.rf.environment;
        const auto is_verified=[](OscillatorEnvironment environment) {return environment==OscillatorEnvironment::verified_lock;};
        const bool gpsdo_baseband=inputs.baseband_oscillator.starts_with("gpsdo-");
        const bool gpsdo_rf=inputs.shift_hz!=0.&&inputs.shift_oscillator.starts_with("gpsdo-");
        if(is_verified(baseband_environment)||(inputs.shift_hz!=0.&&is_verified(rf_environment))||
           (estimate.if_radio&&is_verified(estimate.if_radio->environment)))
            display<<"Verified GPSDO lock requires ±0.1 ppb pairwise offset · Establish lock at both stations before DATA and after a loss of lock\n";
        if((gpsdo_baseband&&!is_verified(baseband_environment))||(gpsdo_rf&&!is_verified(rf_environment)))
            display<<"GPSDO limits apply to the usable output. Verify cold start and holdover separately.\n";
        const auto describe=[&](std::string_view label,OscillatorEnvironment environment,
                                const auto& component,double frequency,std::string_view at) {
            if(component.ppm==0.)return;
            const auto option=std::ranges::find(oscillator_environments,environment,
                &std::pair<OscillatorEnvironment,std::string_view>::first);
            display<<label<<" · "<<option->second;
            if(environment==OscillatorEnvironment::automatic)display<<" (Indoor operation)";
            display<<" · "<<launch_command::format_number(component.percent)<<"% of "
                <<launch_command::format_number(component.ppm)<<" ppm / "<<environment_interval(component.seconds)
                <<" ("<<launch_command::format_number(component.percent*component.ppm/100.)<<" ppm change)"
                <<" · ±"<<std::setprecision(4)<<component.ppm*frequency*1.e-6<<" Hz "<<at<<'\n'<<std::setprecision(2);
        };
        const bool shared=estimate.shared_reference&&inputs.shift_hz!=0.;
        const auto center=profile.receive_audio_center_hz();
        const auto first=profile.position_begin();
        const auto audio_edge=std::max(std::abs(center+profile.position_hz(first)),
            std::abs(center+profile.position_hz(first+profile.position_extent()-1)));
        describe(shared?"Shared baseband and RF clock":"Baseband clock",baseband_environment,estimate.baseband,
            audio_edge,"at the audio-band edge");
        if(inputs.if_radio&&estimate.if_radio) {
            describe("Converter oscillator",rf_environment,estimate.rf,
                inputs.shift_hz-inputs.if_radio->frequency_hz,"at the converter LO");
            describe("IF radio oscillator",estimate.if_radio->environment,*estimate.if_radio,
                inputs.if_radio->frequency_hz,"at the radio IF");
        } else if(inputs.shift_hz!=0.)describe(shared?"Shared clock at RF":"RF oscillator",rf_environment,estimate.rf,
            std::max(std::abs(inputs.shift_hz),inputs.rf_reference_hz.value_or(0.)),
            inputs.rf_reference_hz?"at the relay frequency reference":"at the RF shift");
    }
    void begin_link_feedback() {
        link_feedback_until=ReplayClock::now()+std::chrono::milliseconds(450);
        link_feedback_result.clear();
        fields[index(Field::matrix_link_status)].text="Applying…";
    }
    void finish_link_feedback(std::string result) {
        // A valid edit to another field cannot resolve a missing hop list.
        if(transmit_block==TransmitBlock::list||needs_fhss_list())result="Apply a list";
        if(link_feedback_until)link_feedback_result=std::move(result);
        else fields[index(Field::matrix_link_status)].text=std::move(result);
    }
    void refresh_link_feedback() {
        if(!link_feedback_until||ReplayClock::now()<*link_feedback_until)return;
        link_feedback_until.reset();
        if(link_feedback_result.empty())return;
        fields[index(Field::matrix_link_status)].text=std::move(link_feedback_result);
        ++revision;
    }
    datapump::matrix::LinkPlan plan_from_inputs(const datapump::matrix::LinkInputs& inputs,
                    const launch_command::MatrixLinkPatch& settings,datapump::matrix::Profile profile) const {
        if(inputs.mfsk_message_words) {
            if(satellite_attempt&&inputs.carrier_hz==satellite_attempt->carrier)
                throw std::invalid_argument("Manual MFSK spans are not available for Satellite scheduling");
            if(settings.waveform&&*settings.waveform!="auto")
                throw std::invalid_argument("Manual MFSK spans require the Auto waveform choice");
        }
        if(satellite_attempt&&inputs.carrier_hz==satellite_attempt->carrier) {
            const unsigned minimum_depth=satellite_attempt->automatic_pass_profile||
                (satellite_attempt->converter&&(!settings.waveform||*settings.waveform=="auto"))?
                    satellite_page_depth:inputs.mfsk_min_depth;
            // Start with the same UTC geometry as the satellite planner.
            // Console pool, hold and hopping settings can exclude MFSK.
            datapump::matrix::Profile base;
            base.address_mode=datapump::matrix::AddressMode::utc;
            base.epoch=profile.epoch;
            base.fec_channel=inputs.fec_channel.value_or(profile.fec_channel);
            base.satellite_channel=satellite_attempt->channel;
            if(!satellite_attempt->shared_cn0&&inputs.interruption.minimum_word_seconds==0.) {
                auto automatic=inputs;
                automatic.mfsk_min_depth=minimum_depth;
                return automatic.fm_compact||minimum_depth>inputs.mfsk_min_depth?
                    satellite_profile_plan(automatic,base):datapump::matrix::plan_link(automatic,base);
            }
            // A shared C/N₀ or an agreed word duration defines a public
            // waveform independent of the receiver's own path estimate.
            auto plan=satellite_attempt->shared_cn0?
                shared_satellite_plan(satellite_attempt->channel,*inputs.carrier_hz,*satellite_attempt->shared_cn0,inputs.reserve_db,
                                      inputs.interruption,minimum_depth,inputs.fm_compact):
                pass_word_plan(satellite_attempt->channel,*inputs.carrier_hz,inputs.interruption,minimum_depth,inputs.fm_compact);
            plan.profile.epoch=base.epoch;
            plan.profile.fec_channel=base.fec_channel;
            return plan;
        }
        return datapump::matrix::plan_link(inputs,profile,
            waveform_choice(settings.waveform.value_or("auto")));
    }
    datapump::matrix::LinkPlan plan_for(const launch_command::MatrixLinkPatch& settings,
                                        datapump::matrix::Profile profile) const {
        return plan_from_inputs(link_inputs(settings),settings,profile);
    }
    static std::optional<datapump::matrix::ClockSync> arrival_guidance(const launch_command::MatrixLinkPatch& settings) {
        const auto policy=clock_sync::parse(settings.clock_sync.value_or("default"));
        if(!policy)return {};
        return datapump::matrix::ClockSync{*policy,clock_sync::parse_audio_error(settings.audio_error.value_or("default"))};
    }
    bool track_console_pilots() const {
        if(on_satellite)return false;
        const auto& power=fields[index(Field::matrix_carrier_power)].selected;
        return fields[index(Field::matrix_aux_only)].selected=="Off"&&power!="0"&&
            std::stod(power)>declared_fsk_watts().value_or(0.);
    }
    datapump::matrix::Search link_search(const datapump::matrix::Profile& waveform) const {
        const bool suspended=satellite_no_hops()&&accepted_link_settings.fhss.has_value();
        auto search=applied_link&&!suspended?applied_link->search:[&] {
            auto inputs=link_inputs(accepted_link_settings);
            if(suspended)inputs.fhss={};
            return datapump::matrix::plan_search_for_profile(inputs,waveform);
        }();
        search.clock_sync=arrival_guidance(accepted_link_settings);
        search.track_helper=track_console_pilots();
        return search;
    }
    void show_list_feedback(std::string message) {
        if(applied_link)message+="\nActive · "+fhss_description(applied_link->profile);
        fields[index(Field::matrix_fhss_status)].text=std::move(message);
    }
    void show_fhss(const datapump::matrix::Profile& p,const datapump::Crypto* key=nullptr,
                   std::optional<datapump::matrix::UtcTime> simulation_start={}) {
        auto& dwell=fields[index(Field::matrix_fhss_dwell)];
        const auto ms=p.fhss.enabled()?p.fhss.dwell_ms:
            (p.nominal_carrier_hz()>=datapump::matrix::fhss_boundary_hz?400u:40000u);
        const auto seconds=launch_command::format_number(ms/1000.)+" s";
        dwell.display_text=dwell.selected=="auto"?"Auto "+seconds:"";
        std::ostringstream detail;
        detail<<"Enter 2–"<<fhss::matrix_list_limit<<" RF Shift frequencies, one per line or separated by commas.\n"
            <<"Bare values are Hz. Units such as kHz and MHz are accepted.\n"
            <<"Apply list selects Fake: List. Use the same order at both ends.\n\n";
        detail<<fhss_description(p);
        if(p.fhss.enabled()) {
            if(p.guarded_hops()) {
                const auto layout=p.dwell_layout();
                const auto active_seconds=p.mean_tx_active_samples()*layout.slots/(layout.groups*p.iq_rate_hz());
                detail<<"\nScheduled audio including ramps · "
                      <<launch_command::format_number(std::round(active_seconds*1.e6)/1.e6)
                      <<" s active per "<<seconds<<" dwell (stream average)";
            }
            if(p.fhss.mode==datapump::matrix::FhssMode::list&&
               fields[index(Field::matrix_fhss_list)].text!=fhss::list_text(fhss::parse_matrix_list(applied_fhss_list),'\n'))
                detail<<"\nUsing the last applied list. Editor changes are still a draft.";
            detail<<"\nFixed audio IF "<<launch_command::format_number(p.transmit_audio_center_hz())
                <<" Hz. Illustrated RF tuning only.\n"
                <<"Observer/RX assumes continuous capture of all RF channels.\n\n";
            if(key&&simulation_start) {
                const auto address=datapump::matrix::utc_transmit_word_address(p,*simulation_start,0);
                const auto opening=datapump::matrix::utc_opening_address(*simulation_start,p);
                const auto phase=p.dwell_phase(address);
                const auto count=1+(phase+p.word_samples(address)-1)/p.dwell_samples();
                const auto preview=datapump::matrix::fhss_shifts(p,*key,address,opening,0,std::min<std::size_t>(count,12));
                detail<<"Simulation · opening DATA address "<<address<<" · first "<<preview.size()<<" RF shifts in Hz\n";
                for(std::size_t i=0;i<preview.size();++i)
                    detail<<"+"<<launch_command::format_number(i?i*ms/1000.-phase/p.iq_rate_hz():0.)<<" s   "
                          <<launch_command::format_number(preview[i])<<'\n';
                detail<<'\n';
            }
            detail<<"RF Shift channels in Hz\n";
            const auto shown=p.fhss.mode==datapump::matrix::FhssMode::list&&p.fhss.shifts_hz.size()>200?
                std::size_t{20}:p.fhss.shifts_hz.size();
            for(std::size_t i=0;i<shown;++i)detail<<launch_command::format_number(p.fhss.shifts_hz[i])<<'\n';
            if(shown<p.fhss.shifts_hz.size())
                detail<<"… "<<p.fhss.shifts_hz.size()-shown<<" more · full list in the editor and link command\n";
        }
        fields[index(Field::matrix_fhss_status)].text=detail.str();
    }
    void refresh_link_plan() {
        std::ostringstream display;
        display<<std::fixed<<std::setprecision(2);
        if(applied_link)display<<(link_draft_changed?"Previous link settings active\n":
            conditional_carrier_motion(*applied_link)?"Link settings conditional on daily carrier motion\n":
            "Link settings accepted\n");
        else display<<"Manual waveform settings\n";
        draft_link.reset();
        link_error.clear();
        try {
            const auto settings=link_settings();
            fields[index(Field::matrix_link_doppler)].enabled=fixed_doppler_available(settings);
            const auto inputs=link_inputs(settings);
            refresh_oscillator_options(&inputs);
            const auto active=profile();
            draft_link=plan_from_inputs(inputs,settings,configured_profile());
            const auto& plan=*draft_link;
            if(plan.fits)show_fhss(plan.profile);
            else fields[index(Field::matrix_fhss_status)].text="Link rejected · "+plan.limit;
            if(!applied_link||link_draft_changed) {
                display<<"Active waveform · "<<waveform_description(active);
                if(active.long_tone_energy())
                    display<<" · "<<active.copies<<(active.copies==1?" visit":" visits")
                        <<" per tone · "
                        <<active.cells_per_tone<<" cells per visit";
                display<<'\n';
            }
            const auto channel=active.channel_address();
            display<<"Active channel ";
            if(channel.satellite_channel)display<<channel.satellite_channel->text();
            else if(scheduled_channel_required()||waiting_for_target())display<<"waiting for satellite";
            else display<<std::setprecision(3)<<channel.center_millihz/1000.
                        <<" Hz · "<<channel.interval_millihz/1000.<<" Hz grid";
            display<<" · FEC channel "<<channel.fec_channel.text()<<'\n'<<std::setprecision(2);
            display<<"Received "<<plan.received_dbm<<" dBm · C/N₀ "<<plan.cn0_db_hz<<" dB-Hz\n";
            if(const auto clock=arrival_guidance(settings)) {
                const auto window=clock->window();
                display<<"UTC arrival at audio ingress "<<std::chrono::duration<double,std::milli>(window.earliest).count()
                      <<" to "<<std::chrono::duration<double,std::milli>(window.latest).count()<<" ms";
                if(clock->policy.half_window_seconds()+clock->audio_error_seconds>datapump::matrix::utc_search_radius.count())
                    display<<" · Capped at 12 s, some declared arrivals are outside coverage";
                display<<"\n";
            }
            if(inputs.shift_hz!=*settings.shift_hz) {
                display<<"Adjusted RF shift "<<launch_command::format_matrix_rf_shift(inputs.shift_hz);
                if(inputs.if_radio)
                    display<<" · set converter oscillator to "<<launch_command::format_matrix_rf_shift(
                        inputs.shift_hz-inputs.if_radio->frequency_hz);
                else display<<" · set on external oscillator";
                display<<'\n';
            }
            describe_oscillator_environment(display,inputs,plan.profile);
            if(plan.requires_automatic_tuning)
                display<<"Receiver tuning required · modeled acquisition "<<plan.estimated_tuning_seconds<<" s · "
                    <<plan.recommended_lead_in_repeats<<" automatic lead-in repeat(s)\n";
            if(plan.declared_oscillators.tuned_rf_error_hz)
                display<<"External RX tuning · ±"<<*plan.declared_oscillators.tuned_rf_error_hz
                    <<" Hz residual · ±"<<plan.uncompensated_rf_error_hz<<" Hz before tuning\n";
            if(inputs.spread=="eme-focused")display<<"Compensate bulk lunar Doppler at the station.\n";
            if(!plan.fits) {link_error=plan.limit;display<<link_error<<'\n';}
            if(!plan.preferred_rate_note.empty())display<<plan.preferred_rate_note<<'\n';
            if(plan.carrier_error_hz>31.25)
                display<<"Declared oscillator allowance ±"<<plan.carrier_error_hz<<" Hz\n";
            if(plan.word_seconds>0) {
                display<<waveform_description(plan.profile)<<'\n';
                if(plan.fits && !satellite_attempt) {
                    const auto depth=plan.profile.mfsk_interleave_depth();
                    if(inputs.hf_console() && depth<5)
                        display<<"HF · 50-bit pages span multiple groups · "
                               <<(plan.profile.fhss.enabled()||plan.profile.hopping?"hopping enabled":
                                  plan.profile.mfsk_message_words?"manual span":
                                  settings.waveform.value_or("auto")!="auto"?"manual waveform":"limited interleaving")<<'\n';
                    if(plan.profile.mfsk_spectral_history())
                        display<<"Long HF hold · spectral detector · raw IQ and phase display off\n";
                }
                if(plan.profile.wide_offset_pool()||plan.search.wide_offset_guard_hz>0) {
                    const bool wide_capture=plan.profile.wide_if_capture||plan.profile.wide_eme_capture;
                    const auto tx_center=plan.profile.transmit_audio_center_hz();
                    const auto rx_center=plan.profile.receive_audio_center_hz();
                    display<<plan.profile.position_count()<<" tone positions · "<<launch_command::format_number(tx_center)
                        <<(wide_capture?" Hz TX audio center\n":" Hz audio center\n")
                        <<"Required receive audio "<<static_cast<int>(std::floor(plan.minimum_capture_audio_hz))
                        <<"–"<<static_cast<int>(std::ceil(plan.maximum_capture_audio_hz))<<" Hz\n";
                    if(wide_capture) {
                        const auto usb_retune=tx_center-rx_center;
                        display<<launch_command::format_number(rx_center)<<" Hz receive mixer · ";
                        if(plan.profile.wide_eme_capture) {
                            display<<(inputs.spread=="eme-focused"?"custom wide EME IF":"custom wide IF")
                                <<" · "<<(plan.maximum_capture_audio_hz<=44100*audio::wide_audio_passband_fraction?
                                    "44.1 kHz audio with the stated passband\n":"48 kHz audio with the stated passband\n");
                        } else display<<"wide IF required\n";
                        if(usb_retune==0.)display<<"For USB, use the same external receive and transmit dial.\n";
                        else display<<"For USB, set the external receive dial "
                            <<launch_command::format_number(std::abs(usb_retune))
                            <<(usb_retune<0.?" Hz below ":" Hz above ")<<"the transmit dial.\n";
                        display<<"Verify the radio passes the full receive band. The sound-card format only describes the audio device.\n";
                    }
                }
                if(plan.profile.sub9()||inputs.carrier_hz||plan.profile.nominal_shift_hz<0) {
                    const auto audio=plan.profile.transmit_audio_center_hz();
                    display<<"Carrier "<<launch_command::format_number(audio+inputs.shift_hz)<<" Hz · "
                        <<launch_command::format_number(audio)<<" Hz audio\n";
                }
                if(plan.profile.sub9())
                    display<<"25 mHz nominal bandwidth · five tones · "
                        <<launch_command::format_number(plan.profile.tone_samples()/plan.profile.iq_rate_hz())
                        <<" s per tone\n";
                if(plan.profile.coded_mfsk) {
                    const auto symbol_ms=1000.*plan.profile.tone_samples()/plan.profile.iq_rate_hz();
                    const auto look_ms=1000.*plan.profile.mfsk_base_look_samples()/
                        plan.profile.iq_rate_hz();
                    display<<plan.profile.tone_count()<<" symbols · "
                        <<launch_command::format_number(symbol_ms)<<" ms each · ";
                    if(const auto depth=plan.profile.mfsk_interleave_depth();depth>1)
                        display<<(plan.profile.mfsk_message_words?"Agreed ":"up to ")<<depth<<"-word interleaving · ";
                    if(const auto section=plan.search.mfsk_section_looks(plan.profile)) {
                        display<<plan.profile.mfsk_looks/section<<" × "
                            <<launch_command::format_number(section*look_ms)
                            <<" ms coherent sections combined by power";
                        if(plan.search.mfsk_coherent_symbol && section<plan.profile.mfsk_looks)
                            display<<" + full-symbol phase";
                        display<<" · ";
                    } else if(plan.search.mfsk_coherent_symbol)
                        display<<launch_command::format_number(symbol_ms)<<" ms full-symbol coherent integration · ";
                    else if(plan.profile.mfsk_looks==1)
                        display<<launch_command::format_number(look_ms)<<" ms coherent integration · ";
                    else
                        display<<plan.profile.mfsk_looks<<" × "<<launch_command::format_number(look_ms)
                            <<" ms coherent looks combined by power · ";
                }
                else if(plan.profile.long_tone_energy())
                    display<<plan.profile.copies<<(plan.profile.copies==1?" visit":" visits")
                        <<" per tone · "
                        <<plan.profile.cells_per_tone<<" cells per visit · "
                        <<launch_command::format_number(plan.profile.tone_samples()/plan.profile.iq_rate_hz())
                        <<" s per visit · ";
                else
                    display<<plan.profile.copies<<" copies · "<<plan.profile.cells_per_tone<<" cells per tone · ";
                write_airtime(display,plan.word_seconds);
                display<<" per 10-bit word · ";
                write_airtime(display,plan.word_seconds/10.);
                display<<" per bit · "<<std::scientific<<plan.tx_joules_per_bit
                    <<" J/bit at transmitter\n"<<std::fixed
                    <<(plan.profile.packed()?"UTC start spacing up to ":"UTC start grid ")
                    <<launch_command::format_number(std::chrono::duration<double>(plan.profile.utc_opening_period()).count())
                    <<" s · Receive work "<<std::defaultfloat<<std::setprecision(3)<<plan.estimated_receiver_work
                    <<"× reference\n"<<std::fixed<<std::setprecision(2)
                    <<"Block E/N₀ "<<plan.block_en0_db<<" dB · provisional target "<<plan.required_en0_db
                    <<" dB · estimated margin "<<plan.margin_db<<" dB · requested "<<*settings.reserve_db<<" dB\n";
                if(plan.fits) {
                    if(plan.profile.fhss.enabled())display<<fhss_description(plan.profile)<<'\n';
                    const auto observer=datapump::matrix::estimate_data_observer(plan);
                    if(observer) {
                        display<<"Observer · "<<observer_method_name(observer->method)<<" · modeled 90% detection by "
                            <<observer_duration(observer->time_ratio*plan.word_seconds)<<" from DATA start";
                        if(plan.profile.fhss.enabled()) {
                            display<<" · "<<observer_duration(observer->seconds_from_emission)<<" from RF onset";
                            // A packed opening can start partway through a dwell.
                            // Only label a detection as in the first dwell when
                            // it fits for every legal opening phase.
                            const auto& profile=plan.profile;
                            const auto layout=profile.dwell_layout();
                            const auto first_samples=profile.dwell_samples()-layout.slot_start(layout.slots-1);
                            const auto first_dwell=profile.packed()?first_samples/profile.iq_rate_hz():
                                std::min(plan.word_seconds,first_samples/profile.iq_rate_hz());
                            if(observer->time_ratio*plan.word_seconds<=first_dwell)
                                display<<" · within the first dwell";
                        }
                        display<<" · ≤1% false alarm across search";
                        if(observer->resolution_limited)display<<" · per-channel IQ interval limit";
                        display<<"\nObserver/RX uses one mean 10-bit DATA word · same site, known onset, grid and noise";
                        if(observer->time_ratio>1.)display<<" · assumes continued DATA";
                        if(const auto bank=datapump::matrix::estimate_data_observer(plan,{},100))
                            display<<"\n100 possible onset/grid alignments · "
                                   <<observer_duration(bank->time_ratio*plan.word_seconds)
                                   <<" from DATA start · "<<observer_method_name(bank->method);
                        display<<"\n"<<std::fixed<<std::setprecision(2);
                    } else display<<"Observer · no supported 90% detection estimate\n";
                }
                if(plan.uninterrupted_margin_db) {
                    display<<plan.profile.tone_count()<<" tone visits in two independently keyed rounds · ";
                    display<<"contrast modeled with "<<100.*plan.modeled_outage_fraction<<"% tone loss\n"
                        <<"Uninterrupted margin "<<*plan.uninterrupted_margin_db<<" dB\n";
                }
                if(plan.search.long_diffuse_projection) {
                    const bool millihertz=plan.search.carrier_radius_hz<1.f;
                    display<<"Doppler-weighted FFT · "<<launch_command::format_number(plan.doppler_hz)
                        <<" Hz Doppler · ±"<<std::setprecision(1)
                        <<(millihertz?1000.:1.)*plan.search.carrier_radius_hz
                        <<(millihertz?" mHz":" Hz")<<" declared carrier envelope\n"<<std::setprecision(2);
                    if(plan.search.long_diffuse_translations)
                        display<<"Common Doppler search · 3 carrier trials\n";
                } else if(plan.profile.coded_mfsk) {
                    display<<"Carrier coverage ±"<<plan.search.carrier_radius_hz<<" Hz · ±"
                        <<plan.search.clock_trial_ppm<<" ppm clock · "
                        <<(plan.search.spread?"center and "+std::to_string(2*plan.search.spread_bins)+" side bins":"center bin")<<"\n";
                } else if(plan.profile.sub9()) {
                    display<<"Search ±"<<launch_command::format_number(1000. * plan.search.carrier_radius_hz)
                        <<" mHz · 200 s FFT power looks\n";
                } else
                    display<<"Search ±"<<plan.search.carrier_radius_hz<<" Hz · ±"<<plan.search.clock_trial_ppm
                        <<" ppm clock · ±"<<plan.search.spread_bins<<" spread bins\n";
                if(plan.search.clock_tolerance_ppm>0.)
                    display<<"Held-tone power search · ±"<<plan.search.clock_tolerance_ppm
                        <<" ppm sample-clock allowance\n";
                else if(!plan.search.clock_trial_ppm&&plan.declared_clock_error_ppm>0.)
                    display<<"Nominal clock trial · ±"<<plan.declared_clock_error_ppm<<" ppm budgeted for flat tones\n";
                if(plan.block_en0_db>100)display<<"Simulated block E/N₀ caps at 100 dB. "
                    <<"Margin at this cap is "<<std::fixed<<std::setprecision(2)<<100.-plan.required_en0_db<<" dB.\n";
                if(plan.profile.long_tone_energy()||plan.profile.coded_mfsk) {
                    display<<(plan.profile.coded_mfsk?"Independent MFSK · ":"Long-tone rolling power search · ")
                        <<launch_command::format_number(plan.profile.acquisition_step_samples()/
                            plan.profile.iq_rate_hz())<<" s acquisition step\n";
                    if(!plan.search.carrier_slew_hz_per_second&&plan.search.long_carrier_wander_hz>0)
                        display<<"Automatic carrier trajectories ±"<<plan.search.long_carrier_wander_hz<<" Hz"
                            <<(conditional_carrier_motion(plan)?" · Daily engineering stress":"")<<'\n';
                }
                if(const auto slew=plan.declared_oscillators.carrier_slew_hz_per_second)
                    display<<"Declared carrier slew ≤"<<std::defaultfloat<<std::setprecision(6)
                        <<*slew<<" Hz/s · arbitrary direction\n"<<std::fixed<<std::setprecision(2);
                if(plan.oscillator_motion_loss_db>0.)
                    display<<"Oscillator motion adds "<<plan.oscillator_motion_loss_db<<" dB to the receiver target\n";
                if(plan.search.carrier_restart_bins)
                    display<<"One RF restart search across the declared carrier range\n";
            }
            display<<"Planning estimate · clock trials are discrete\n";
            if(fields[index(Field::matrix_radio_mode)].selected!="calibrated")
                display<<"TX power is a link declaration. Audio drive uses the current radio settings.";
        } catch(const std::exception& error) {
            refresh_oscillator_options();
            link_error=error.what();display<<link_error;
            fields[index(Field::matrix_fhss_status)].text=link_error;
        }
        fields[index(Field::matrix_link_plan)].text=display.str();
    }
    void prepare_long_tone_fields() {
        if(!on_satellite) {
            for(const auto field:{Field::matrix_helper_tx,Field::matrix_helper_live_tx,
                Field::matrix_helper_sim_assist,Field::matrix_helper_live_assist})
                fields[index(field)].selected="off";
            fields[index(Field::matrix_cover_ratio)].text="0";
            fields[index(Field::matrix_radio_cover)].text="0";
            fields[index(Field::matrix_radio_cover_unit)].selected="w";
        }
        fields[index(Field::matrix_covariance_mode)].selected="off";
        fields[index(Field::matrix_clock_trial)].text="0";
        fields[index(Field::matrix_drift_trial)].text="0";
        fields[index(Field::matrix_start_mode)].selected="blind";
        fields[index(Field::matrix_search_kind)].selected="automatic";
    }
    void show_automatic_search(const datapump::matrix::Search& search) {
        fields[index(Field::matrix_carrier_radius)].text=std::to_string(search.carrier_radius_hz);
        fields[index(Field::matrix_clock_trial)].text=std::to_string(search.clock_trial_ppm);
        fields[index(Field::matrix_drift_trial)].text=std::to_string(search.drift_trial_hz_per_second);
        fields[index(Field::matrix_energy_aperture)].text=std::to_string(search.spread_bins);
        fields[index(Field::matrix_covariance_mode)].selected="off";
        simulation_search_edited=false;
    }
    void apply_link_plan() {
        const auto& plan=*draft_link;
        if(!plan.profile.wide_offset_pool()) {
            effective_waveform=plan.profile.waveform;
            fields[index(Field::matrix_copies)].selected=std::to_string(plan.profile.copies);
            fields[index(Field::matrix_hold)].selected=std::to_string(plan.profile.cells_per_tone);
            fields[index(Field::matrix_hopping)].selected="off";
        }
        if(plan.profile.long_tone_energy()||plan.profile.sub9()||plan.profile.coded_mfsk)prepare_long_tone_fields();
        else if(plan.profile.fhss.enabled()) {
            for(const auto field:{Field::matrix_helper_tx,Field::matrix_helper_live_tx,
                Field::matrix_helper_sim_assist,Field::matrix_helper_live_assist})
                fields[index(field)].selected="off";
        }
        fields[index(Field::matrix_start_mode)].selected="blind";
        fields[index(Field::matrix_search_kind)].selected="automatic";
        show_automatic_search(plan.search);
        fields[index(Field::matrix_en0)].text=std::to_string(std::min(plan.block_en0_db,100.));
        if(fields[index(Field::matrix_simulation_model)].selected!="manual") {
            fields[index(Field::matrix_channel)].selected=channel_id(plan.simulation_channel);
            fields[index(Field::matrix_delay)].text=launch_command::format_number(plan.delay_ms);
            fields[index(Field::matrix_spread)].text=launch_command::format_number(plan.doppler_hz);
            if(plan.simulation_channel!=datapump::matrix::Channel::flat) {
                nonflat_delay=fields[index(Field::matrix_delay)].text;
                nonflat_spread=fields[index(Field::matrix_spread)].text;
            }
        }
        applied_link=plan;
        applied_fsk_watts=declared_fsk_watts();
        observer_time_ratio=datapump::matrix::radiometer_data_time_ratio(plan);
        accepted_link_settings=link_settings();
        if(!explicit_hop_range) {
            // Older saved commands omit the range. Preserve the peer's
            // original dials, while displaying their actual lower offset.
            const auto& hops=plan.profile.fhss;
            const double lower=hops.enabled()&&!hops.shifts_hz.empty()?
                std::ranges::min(hops.shifts_hz)-plan.profile.rf_shift_hz:0.;
            fields[index(Field::transceiver_fhss_lower)].text=launch_command::format_number(lower);
        }
        if(!satellite_carrier&&!on_satellite)satellite_attempt.reset();
        if(report_pending_link_result&&(transmit_block!=TransmitBlock::list||resolve_list_on_apply))
            transmit_block=TransmitBlock::none;
        resolve_list_on_apply=false;
        fields[index(Field::matrix_link_rf_shift)].text=launch_command::format_matrix_rf_shift(*accepted_link_settings.shift_hz);
        fields[index(Field::matrix_link_doppler)].text=fixed_doppler_text(accepted_link_settings);
        link_draft_changed=false;
        link_apply_at.reset();
        std::string feedback=conditional_carrier_motion(plan)?"Daily model only":"Accepted";
        const auto rf_shift=effective_rf_shift(accepted_link_settings);
        if(rf_shift!=*accepted_link_settings.shift_hz) {
            const auto external=rf_shift-accepted_link_settings.if_frequency_hz.value_or(0.);
            feedback+=" · Set RF "+launch_command::format_matrix_rf_shift(std::round(external*1000.)/1000.);
        }
        if(plan.profile.wide_if_capture||plan.profile.wide_eme_capture) {
            const auto usb_retune=plan.profile.transmit_audio_center_hz()-
                plan.profile.receive_audio_center_hz();
            feedback+=plan.profile.wide_eme_capture&&accepted_link_settings.spread=="eme-focused"?
                " · Wide EME IF · USB RX ":" · Wide IF · USB RX ";
            if(usb_retune>0.)feedback+='+';
            feedback+=launch_command::format_number(usb_retune)+" Hz";
            if(plan.requires_automatic_tuning)feedback+=" · tune required";
        }
        if(report_pending_link_result)finish_link_feedback(std::move(feedback));
        else if(transmit_block==TransmitBlock::none&&feedback!="Accepted")
            fields[index(Field::matrix_link_status)].text=std::move(feedback);
        if(!link_command_edited)
            fields[index(Field::matrix_link_command)].text=launch_command::format_matrix_link(accepted_link_settings);
        update_helper_fields();
        update_search_fields();
        show_effective_geometry();
        refresh_link_plan();
    }
    void refresh_link_draft(Field field,bool typing) {
        if(manual_link_geometry(field)) {
            acoustic_tuning.reset();
            begin_link_feedback();
            applied_link.reset();
            applied_fsk_watts.reset();
            observer_time_ratio.reset();
            link_apply_at.reset();
            link_draft_changed=false;
            // An explicit, validated manual waveform replaces a rejected link
            // command. A missing/invalid RF list still needs an FHSS choice.
            if(transmit_block!=TransmitBlock::list)transmit_block=TransmitBlock::none;
            update_helper_fields();
            update_search_fields();
            show_effective_geometry();
            finish_link_feedback("Manual waveform");
            refresh_link_plan();
        }
        if(link_declaration(field)||field==Field::matrix_radio_fsk||
           field==Field::matrix_radio_fsk_unit) {
            acoustic_tuning.reset();
            begin_link_feedback();
            link_draft_changed=true;
            refresh_link_plan();
            report_pending_link_result=true;
            link_apply_at=ReplayClock::now()+std::chrono::milliseconds(typing?350:0);
        } else if(field==Field::matrix_radio_mode||field==Field::matrix_epoch) {
            refresh_link_plan();
        }
    }

    ConsoleLink console_link(const datapump::matrix::Profile& profile,const SatelliteTransfer* pass=nullptr) const {
        // The public calendar can use a reference C/N₀ solely to choose a
        // waveform. Use the reservation's limiting word or shared floor.
        if(pass)return {profile,pass->min_margin_db,true};
        if(scheduled_channel_required())return {profile,{}};
        return {profile, applied_link ? std::optional(applied_link->margin_db) : std::nullopt};
    }

    void refresh_console_status() {
        const bool simulation=fields[index(Field::matrix_source)].selected=="simulation";
        const auto& operation=fields[index(Field::matrix_status)].text;
        const bool replay_result=operation.starts_with("Simulation replay ")||
            operation=="Simulation completed without scored receiver receipts";
        std::string_view status=simulation&&replay_result&&!simulation_outcome.empty()?simulation_outcome:operation;
        if(on_satellite&&!transmit_console_link) {
            auto& text=fields[index(Field::matrix_console_status)].text;
            text=satellites.link_summary();
            if(!satellites.tracking_error().empty()&&!satellites.pending()) {
                text="Tracking paused · "+satellites.tracking_error();
            } else if(!simulation&&satellite_carrier&&applied_link&&satellites.cn0()) {
                std::ostringstream actual;
                const auto& plan=*applied_link;
                const auto margin=plan.margin_db+*satellites.cn0()-plan.cn0_db_hz;
                actual<<"Tracking · FSK "<<waveform_description(plan.profile)<<" · C/N₀ "
                      <<std::fixed<<std::setprecision(1)<<*satellites.cn0()<<" dB-Hz · margin "<<margin<<" dB est";
                text=actual.str();
            }
            if(simulation&&satellites.pending()) {
                text+=pass_launched?" · decoding recorded pass":satellites.ready()?" · starting receiver":" · scheduled";
            } else if(!status.empty()&&!status.starts_with(live_status_prefix)&&
                      !status.starts_with("Passive satellite survey"))text+=" · "+std::string(status);
            return;
        }
        const auto link=[&] {
            if(transmit_console_link)return *transmit_console_link;
            if(operation_console_link)return *operation_console_link;
            if(simulation&&replay_console_link&&(replay_result||replay_playing))return *replay_console_link;
            return console_link(applied_link?applied_link->profile:configured_waveform());
        }();
        if(simulation&&status=="Matrix simulation running"&&link.profile.long_tone_energy()&&
           processing.projection.assignments&&!processing.scored_through)
            status="Sim · RX accumulating";

        // Put both frequencies ahead of details that may clip on narrow consoles.
        std::ostringstream console;
        const bool live_progress=status.starts_with(live_status_prefix);
        const auto separator=live_progress?" - ":" · ";
        if(waiting_for_target())console<<"Waiting for Legacy satellite"<<separator;
        else if(external_channel)console<<external_channel->text()<<" · FEC "
                                       <<fields[index(Field::matrix_fec_channel)].text<<separator;
        if(live_progress) {
            status.remove_prefix(live_status_prefix.size());
            console<<live_status_prefix<<"FSK "<<launch_command::format_number(link.profile.fsk_rate_hz())
                <<"Hz/"<<launch_command::format_number(link.profile.tone_spacing_hz())<<"Hz rate/spacing";
            if(link.profile.coded_mfsk)
                console<<separator<<launch_command::format_number(link.profile.tone_samples()/link.profile.iq_rate_hz())
                    <<" s per keyed tone";
        } else {
            console<<"FSK "<<waveform_description(link.profile);
        }
        if(datapump::matrix::LinkInputs::hf_frequency(
               link.profile.absolute_carrier_hz.value_or(link.profile.rf_shift_hz)) &&
           link.profile.mfsk_interleave_depth()<5)
            console<<separator<<"Reduced HF interleaving ("<<link.profile.mfsk_interleave_depth()<<"/5 words)";
        const bool suspended=satellite_no_hops()&&accepted_link_settings.fhss.has_value();
        if(suspended)console<<separator<<"FHSS off for satellite";
        else if(link.profile.fhss.enabled())console<<separator<<link.profile.fhss.shifts_hz.size()<<" RF channels";
        if(!status.empty())console<<separator<<status;
        if(simulation&&replay_result) {
            const auto gpu_work=processing_job_counts(processing)[1];
            if(gpu_work)console<<separator<<gpu_work<<" GPU jobs";
        }
        if(link.margin_db&&link.pass_minimum) {
            console<<separator<<"min RX margin "<<std::fixed<<std::setprecision(1)<<*link.margin_db<<" dB est";
        } else if(link.margin_db&&!suspended) {
            console<<separator;
            if(simulation)console<<"Link ";
            console<<std::fixed<<std::showpos<<std::setprecision(1)<<*link.margin_db
                <<(live_progress?"dB":" dB est");
        }
        if(link_apply_at)console<<separator<<"applying";
        if(borrowed_usb()&&console_if_dial)console<<separator<<"WideIF 12 kHz";
        const auto satellite_notice=satellites.console_notice();
        fields[index(Field::matrix_console_status)].text=
            satellite_notice.empty()?console.str():satellite_notice+" · "+console.str();
        if(borrowed_usb()&&!station_can_play&&!station_device->empty())
            fields[index(Field::matrix_console_status)].text=std::string(station_rx_only)+" · "+console.str();
    }

    void refresh_transmit_fhss() {
        auto& display=fields[index(Field::matrix_link_rf_shift)].transient_text;
        const auto clear=[&] {
            if(!display.empty()) {display.clear();++revision;}
            transmit_fhss_position.reset();
        };
        if(!transmit_worker||!transmit_fhss_active||!transmit_console_link||
           !transmit_fhss_key||!transmit_fhss_schedule) {
            clear();
            return;
        }
        const auto& profile=transmit_console_link->profile;
        const auto& schedule=*transmit_fhss_schedule;
        const auto supplied=transmit_frames.load(std::memory_order_relaxed);
        if(!supplied||supplied<=schedule.first_frame) {clear();return;}
        double elapsed;
        if(schedule.utc_opening) {
            const auto onset=datapump::matrix::utc_opening_time(*schedule.utc_opening,profile);
            elapsed=std::chrono::duration<double>(virtual_radio::now()-onset).count()+
                static_cast<double>(schedule.leading_frames)/datapump::matrix::audio_rate;
        } else elapsed=std::chrono::duration<double>(ReplayClock::now()-transmit_fhss_started).count();
        if(!(elapsed>=0.)) {clear();return;}
        const auto available=supplied-schedule.first_frame;
        const auto elapsed_frames=std::min(static_cast<double>(available-1),
            elapsed*datapump::matrix::audio_rate);
        const auto frame=schedule.first_frame+static_cast<std::uint64_t>(elapsed_frames);
        const auto position=datapump::matrix::playback_fhss_position(profile,schedule,transmit_fhss_words,frame);
        if(!position) {clear();return;}
        if(position==transmit_fhss_position)return;
        const auto shift=datapump::matrix::playback_fhss_shift(profile,*transmit_fhss_key,schedule,*position);
        transmit_fhss_position=position;
        const auto text=launch_command::format_matrix_rf_shift(shift);
        if(display!=text) {display=text;++revision;}
    }

    void refresh_operation_status() {
        if(pass_replay_mode) {
            fields[index(Field::matrix_operation_status)].text="Recorded audio · RX replay only";
            return;
        }
        if(scheduled_tx&&transmit_worker&&scheduled_tx->launch_authorized&&
           !scheduled_tx->launch_authorized->load(std::memory_order_acquire)) {
            fields[index(Field::matrix_operation_status)].text=satellites.automatic_ptt()?
                "Preparing scheduled TX · waiting for opening":"Preparing scheduled TX · manual PTT · wait for opening";
            return;
        }
        if(scheduled_tx&&!transmit_worker) {
            auto& status=fields[index(Field::matrix_operation_status)].text;
            if(!scheduled_tx->device)status="Waiting for IC-7100 USB";
            else if(queued_transmit)status=satellites.automatic_ptt()?
                "Preparing TX · pausing RX":"Preparing TX · pausing RX · manual PTT";
            else if(automatic_satellite_calibration()&&!satellite_calibration_current())
                status="Preparing TX · Apply + PEP needed";
            else if(scheduled_tx->waiting_for!=TxWait::none)
                status="Preparing TX · "+std::string(tx_wait_label(scheduled_tx->waiting_for));
            else if(satellites.geo_only())status=satellites.automatic_ptt()?
                "GEO · CI-V TX armed · Cancel disarms":"GEO · manual PTT";
            else status=satellites.automatic_ptt()?
                "CI-V TX scheduled · Cancel disarms":"TX scheduled · manual PTT";
            return;
        }
        if(on_satellite&&!live_selected()&&!running) {
            auto& text=fields[index(Field::matrix_operation_status)].text;
            if(const auto* t=satellites.pending()) {
                text=std::string(satellites.geo_only()?"GEO · ":"Scheduled · ")+launch_command::format_number(std::round(10*(t->end_utc-t->start_utc))/10)+" s";
            } else text="10b time or sensitivity gap";
            return;
        }
        std::ostringstream label;
        label<<std::fixed<<std::setprecision(1);
        const auto quiet_slots=this->quiet_slots();
        const auto repeats=preamble_repeats();
        const auto lead_in_slots=repeats?repeats*(datapump::matrix::acquisition_words().size()+quiet_slots):0;
        const auto draft_observation=[&] {
            if(!on_satellite&&!link_draft_changed&&observer_time_ratio&&*observer_time_ratio>draft_count)
                label<<" · Observer bound exceeds mean draft DATA time";
        };
        if(transmit_worker) {
            const auto total=transmit_total_frames.load(std::memory_order_acquire);
            const auto supplied=transmit_frames.load(std::memory_order_relaxed);
            if(noise_worker) {
                if(!supplied)label<<"Preparing noise…";
                else label<<"Noise · "<<static_cast<double>(supplied)/datapump::matrix::audio_rate<<" s sent";
            } else if(!total)label<<"TX preparing…";
            else label<<"TX "<<std::min<std::uint64_t>(99,supplied*100/total)<<"% · "
                <<static_cast<double>(total)/datapump::matrix::audio_rate<<" s total";
        } else if(running&&preview_run&&!discard_receive_output) {
            label<<"Preparing TX preview…";
        } else if(running&&!suite_running&&simulation_run&&!discard_receive_output) {
            if(!simulation_total_frames||!simulated_frames)label<<"Sim 0% · estimating…";
            else {
                const auto fraction=std::min(1.,static_cast<double>(simulated_frames)/simulation_total_frames);
                label<<"Sim "<<std::min(99,static_cast<int>(fraction*100))<<"%";
                if(fraction>=.05) {
                    const auto elapsed=std::chrono::duration<double>(ReplayClock::now()-operation_started).count();
                    label<<" · ~"<<elapsed*(1/fraction-1)<<" s left";
                }
            }
        } else if(replay_playing&&replay_duration_seconds>0.) {
            const auto fraction=std::clamp(replay_position_seconds/replay_duration_seconds,0.,1.);
            label<<"Replay "<<static_cast<int>(fraction*100)<<"% · "
                <<(1-fraction)*replay_duration_seconds/playback_rate()<<" s left";
        } else if(simulation_ready) {
            label<<"Sim 100%";
            if(last_simulation_seconds)label<<" · "<<*last_simulation_seconds<<" s compute";
        } else if(!live_selected()) {
            try {
                if(draft_count) {
                    const auto geometry=profile();
                    const auto signal=geometry.mean_word_seconds()*(draft_count+lead_in_slots+
                        geometry.receive_tail_slots(draft_count,quiet_slots));
                    label<<"Sim ~";
                    write_airtime(label,signal);
                    label<<" signal";
                    draft_observation();
                    if(repeats) {
                        label<<" · lead-in ";
                        write_airtime(label,static_cast<double>(lead_in_slots)*geometry.mean_word_seconds());
                    }
                } else if(draft_error.empty())label<<"Enter message text or transmit bits";
                if(last_simulation_seconds)label<<" · last "<<*last_simulation_seconds<<" s compute";
            } catch(const std::exception&) {} // The operation reports invalid input when invoked.
        } else if(draft_count) {
            try {
                const auto geometry=profile();
                const auto word_seconds=geometry.mean_word_seconds();
                const auto data_words=draft_count;
                const auto signal=word_seconds*(data_words+lead_in_slots);
                const bool helper=!on_satellite&&fields[index(Field::matrix_helper_live_tx)].selected=="on";
                const auto lead=helper?std::stod(fields[index(Field::matrix_helper_lead)].text):0.;
                const auto tail=helper?std::stod(fields[index(Field::matrix_helper_tail)].text):0.;
                if(std::isfinite(lead)&&std::isfinite(tail)&&lead>=0&&tail>=0) {
                    label<<"TX ~";
                    write_airtime(label,signal+lead+tail);
                    draft_observation();
                    if(geometry.mfsk_message_words) {
                        label<<" · "<<geometry.mfsk_message_words<<"-word span";
                        if(draft_count<geometry.mfsk_message_words)
                            label<<" (short draft · use Auto or a smaller span)";
                    }
                    label<<" · quiet ";
                    write_airtime(label,word_seconds*quiet_slots);
                    const auto listen=geometry.receive_tail_slots(data_words,quiet_slots);
                    if(listen>quiet_slots) {
                        label<<" · RX check ";
                        write_airtime(label,word_seconds*listen);
                    }
                    if(repeats) {
                        label<<" · lead-in ";
                        write_airtime(label,word_seconds*lead_in_slots);
                    }
                }
            } catch(const std::exception&) {} // The operation reports invalid input when invoked.
        }
        if(!transmit_worker&&fields[index(Field::matrix_status)].text=="Transmission completed")
            label<<" · TX 100%";
        if(transmit_worker&&scheduled_tx&&!scheduled_data_receipt.empty())
            label<<" · "<<scheduled_data_receipt;
        if(!operation_workspace.empty())label<<" · DSP "<<operation_workspace;
        if(simulation_automatic_tuning&&simulation_tuning&&(running||simulation_ready)) {
            if(simulation_tuning->confirmed)
                label<<" · tuned "<<std::showpos<<std::setprecision(0)<<simulation_tuning->offset_hz
                    <<" Hz · "<<std::noshowpos;
            else label<<" · tuning ";
            label<<simulation_tuning->commands<<(simulation_tuning->commands==1?" step":" steps");
            if(simulation_tuning->recenter_commands)
                label<<" · "<<simulation_tuning->recenter_commands<<" recentered";
        }
        auto& status=fields[index(Field::matrix_operation_status)].text;
        const auto updated=label.str();
        if(status!=updated) {status=updated;++revision;}
    }

    void summarize_simulation() {
        using datapump::matrix::Decision;
        std::vector<bool> matched(simulation_words.size());
        std::vector<bool> closed(simulation_closing_addresses.size());
        std::size_t unexpected=0, completions=0;
        bool has_unexpected_closure=false;
        const auto match=[&](const auto& receipt) {
            // A blind tuning run is expected to miss an initial portion of the
            // lead-in. Only the following payload and its scored quiet decide success.
            if(simulation_automatic_tuning&&!simulation_words.empty()&&
               receipt.ordinal<simulation_words.front().address)return;
            if(receipt.decision==Decision::data) {
                const auto expected=std::ranges::lower_bound(simulation_words,receipt.ordinal,{},
                    &ExpectedSimulationWord::address);
                if(expected==simulation_words.end()||expected->address!=receipt.ordinal) {
                    ++unexpected;
                    return;
                }
                const auto offset=static_cast<std::size_t>(expected-simulation_words.begin());
                if(!matched[offset]&&receipt.payload==expected->payload)matched[offset]=true;
                else ++unexpected;
            } else if(receipt.decision==Decision::complete) {
                const auto minimum_address=receipt.ordinal>=simulation_quiet_address_tolerance?
                    receipt.ordinal-simulation_quiet_address_tolerance:0;
                const auto expected=std::ranges::lower_bound(simulation_closing_addresses,minimum_address);
                if(expected==simulation_closing_addresses.end()) {
                    has_unexpected_closure=true;
                    return;
                }
                const auto address=*expected;
                const auto distance=std::max(receipt.ordinal,address)-std::min(receipt.ordinal,address);
                const auto offset=static_cast<std::size_t>(expected-simulation_closing_addresses.begin());
                if(distance<=simulation_quiet_address_tolerance&&!closed[offset]) {
                    closed[offset]=true;
                    ++completions;
                } else has_unexpected_closure=true;
            }
        };
        for(const auto& decision:replay_prefix)match(decision);
        for(const auto& observed:computed_receipts)match(*observed);
        const auto correct=static_cast<std::size_t>(std::ranges::count(matched,true));
        const bool expected_closure=completions==simulation_closing_addresses.size()&&!has_unexpected_closure;
        const bool tuned=simulation_tuning&&simulation_tuning->confirmed_sample!=0;
        const bool tuning_ok=!simulation_automatic_tuning||
            (tuned&&processing.input_gaps==simulation_tuning->input_gaps);
        const bool complete=correct==matched.size()&&!unexpected&&expected_closure&&tuning_ok;
        std::ostringstream result;
        result<<"Sim "<<correct<<'/'<<matched.size()<<" words · ";
        if(complete)result<<"closed";
        else if(unexpected)result<<unexpected<<" unexpected";
        else if(!correct)result<<"no DATA";
        else if(!expected_closure)result<<"no expected closure";
        else result<<"incomplete";
        if(simulation_automatic_tuning&&!tuned)
            result<<" · tuning unconfirmed";
        else if(simulation_automatic_tuning&&!tuning_ok)result<<" · unexpected input gap";
        simulation_outcome=result.str();
    }
    void stop() {
        channel_restart_at.reset();
        if(playback.joinable())playback.request_stop();
        if(worker.joinable())worker.request_stop();
        if(playback.joinable())playback.join();
        if(worker.joinable())worker.join();
        transmit_worker=noise_worker=false;
        running.store(false);
        live_listener=false;
    }
    void stop_playback() {
        // The audio thread can have already posted a successful drain.
        // Cancellation still disarms any remaining AO-7 leg before poll.
        if(scheduled_tx&&transmit_worker) {
            scheduled_tx->cancel_requested=true;
            if(tx_log&&tx_log->stop_reason==TxStopReason::none)tx_log->stop_reason=TxStopReason::operator_cancel;
        }
        if(playback.joinable())playback.request_stop();
        transmit_fhss_active=false;
        auto& display=fields[index(Field::matrix_link_rf_shift)].transient_text;
        if(!display.empty()) {display.clear();++revision;}
    }
    void request_stop(bool restart) {
        // A channel edit only applies to the listener that was active while
        // typing. Cancel, a replacement operation or a restart supersedes it.
        channel_restart_at.reset();
        stop_for_restart=restart;
        if(worker.joinable())worker.request_stop();
    }
    bool suite_active() const { return requested_suite.has_value()||suite_running; }
    bool preset_available() const {
        return selected&&!closing&&!suite_active()&&!transmit_worker&&!queued_transmit&&(!running||live_listener);
    }
    Compute configured_compute() const {
        if(!fields[index(Field::matrix_gpu)].checked)return Compute::cpu;
        const auto& route=fields[index(Field::matrix_compute)].selected;
        return route=="gpu"?Compute::gpu:route=="cpu"?Compute::cpu:Compute::automatic;
    }
    unsigned configured_workspace_percent() const {
        return workspace_percent(fields[index(Field::matrix_workspace)].selected);
    }
    static std::string_view suite_carrier_plan(const datapump::matrix::Search& search) {
        if(search.long_diffuse_projection)
            return search.long_diffuse_translations?"centered diffuse with translations":"centered diffuse";
        if(search.carrier_slew_hz_per_second)return "bounded slew";
        if(search.long_carrier_wander_hz>0.)return "daily trajectory";
        return "fixed carrier bank";
    }
    static std::string_view suite_score_family(const SuiteDataEvidence& data) {
        if(data.keyed_placement)return "keyed placement";
        if(data.statistical)return "statistical";
        if(data.coherent_window)return "coherent";
        return "energy";
    }
    static void write_suite_rf_setup(std::ostream& out,const SuiteCase& test,const SuiteRow& row) {
        const auto& plan=test.plan;
        const auto& profile=plan.profile;
        out<<(row.receive_service?" · RF setup used":" · RF setup planned")<<" · Wide IF ";
        if(profile.wide_audio_capture()) {
            out<<"on ("<<launch_command::format_number(profile.receive_audio_center_hz())<<" Hz center";
            if(plan.maximum_capture_audio_hz>plan.minimum_capture_audio_hz)
                out<<", "<<static_cast<int>(std::floor(plan.minimum_capture_audio_hz))<<"–"
                    <<static_cast<int>(std::ceil(plan.maximum_capture_audio_hz))<<" Hz receive audio";
            out<<')';
        } else out<<"off";
        out<<" · Preamble ";
        if(test.admission_test) {
            out<<(*test.admission_test==AdmissionTest::wrong_key&&is_eme_acquisition_spread_test_suite(test.suite)?
                "unrelated-key lead-in":"off");
        } else if(const auto words=eme_suite_late_entry_word_count(test))
            out<<words<<" of "<<datapump::matrix::acquisition_words().size()<<" words (late-entry suffix)";
        else out<<"off";

        const bool automatic=test.admission_test?plan.requires_automatic_tuning:test.suite==SpreadTestSuite::eme_cb_lead_in;
        const auto residual=plan.declared_oscillators.tuned_rf_error_hz;
        const auto dial_offset=profile.transmit_audio_center_hz()-profile.receive_audio_center_hz();
        out<<" · Shift tuning ";
        if(automatic) {
            out<<"automatic RX sweep";
            if(residual)out<<" to ±"<<launch_command::format_number(*residual)<<" Hz residual";
        } else if(residual)out<<"assumed external tuning to ±"<<launch_command::format_number(*residual)<<" Hz residual";
        if(dial_offset!=0.) {
            if(automatic||residual)out<<", ";
            out<<"fixed USB RX "<<(dial_offset>0.?"+":"")<<launch_command::format_number(dial_offset)<<" Hz";
        } else if(!automatic&&!residual)out<<"off";
    }
    static void write_suite_row(std::ostream& out,const SuiteCase& test,const SuiteRow& row) {
        out<<'\n';
        if(test.run) {
            out<<"Run "<<test.run<<" · ";
            if(test.interference) {
                switch(test.interference->kind) {
                case matrix::InterferenceKind::carriers:out<<"steady carriers";break;
                case matrix::InterferenceKind::mixed:out<<"mixed interference";break;
                case matrix::InterferenceKind::whistle:out<<"swept whistle";break;
                case matrix::InterferenceKind::am_harmonics:out<<"AM harmonics";break;
                case matrix::InterferenceKind::comb:out<<"dense comb";break;
                case matrix::InterferenceKind::lightning:out<<"lightning";break;
                case matrix::InterferenceKind::ignition:out<<"ignition";break;
                }
                out<<" +"<<launch_command::format_number(test.interference->power_db)<<" dB vs DATA";
            } else if(test.fhss.channels.enabled()) {
                const auto ms=test.fhss.channels.dwell_ms;
                out<<fhss_mode_name(test.fhss.channels.mode)<<" · ";
                if(ms)out<<launch_command::format_number(ms/1000.)<<" s dwell";
                else out<<"Auto dwell";
                out<<" · "<<test.fhss.loss_percent<<"% FHSS loss";
            } else if(test.overlap_db) {
                out<<"wrong key "<<(*test.overlap_db>0.?"+":"")
                    <<launch_command::format_number(*test.overlap_db)<<"dB";
            } else out<<"no overlap";
            out<<" · ";
            if(!test.carrier_label.empty())out<<test.carrier_label<<" · ";
        }
        out<<test.label;
        if(const auto& clock=test.plan.search.clock_sync) {
            out<<" · Clock sync "<<launch_command::format_number(clock->policy.accuracy_seconds*1000.)
                <<" ms · Region "<<launch_command::format_number(clock->policy.region_seconds*1000.)
                <<" ms · Offset "<<launch_command::format_number(clock->policy.offset_seconds*1000.)
                <<" ms · Audio error "<<launch_command::format_number(clock->audio_error_seconds*1000.)<<" ms";
            if(row.propagation_seed) {
                const auto bias=clock->simulated_offset(*row.propagation_seed);
                out<<" · Simulated arrival bias "<<std::fixed<<std::setprecision(6)<<std::showpos
                    <<static_cast<double>(bias.count())/1.e6<<std::noshowpos<<" ms";
            }
        }
        if(test.admission_test&&test.plan.fits) {
            out<<" · Target "<<std::defaultfloat<<std::setprecision(6);
            write_airtime(out,false_admission_duration(test.plan.profile));
            if(row.phase==SuitePhase::running) {
                out<<" · Running · ";
                if(row.percent<=0.)out<<"filling receiver";
                else {
                    out<<std::fixed<<std::setprecision(2)<<row.percent<<"% · ";
                    write_airtime(out,false_admission_duration(test.plan.profile)*row.percent/100.);
                    out<<" searched";
                    if(row.progress_seconds>=5.&&row.percent>=1.&&row.percent<99.99) {
                        const auto remaining=row.progress_seconds*(100.-row.percent)/row.percent;
                        out<<" · ~";
                        write_airtime(out<<std::setprecision(1),remaining);
                        out<<" to full coverage";
                        if(std::chrono::duration<double>(row.progress_seconds+remaining)>false_admission_compute_limit)
                            out<<" (beyond compute limit)";
                    }
                }
            }
        }
        if(test.plan.fits) {
            out<<" · planned "<<std::fixed<<std::setprecision(test.suite==SpreadTestSuite::acoustic?2:1)
                <<test.path_loss_db<<" dB loss · DATA ";
            write_airtime(out,test.plan.word_seconds);
            if(test.plan.profile.sub9()||test.plan.profile.coded_mfsk)
                out<<" · "<<launch_command::format_number(test.plan.profile.fsk_rate_hz())<<" Hz rate";
            out<<" · "<<launch_command::format_number(test.plan.profile.tone_spacing_hz())<<" Hz spacing · ";
            if(test.plan.profile.coded_mfsk)
                out<<launch_command::format_number(test.plan.profile.tone_samples()/test.plan.profile.iq_rate_hz())
                    <<" s per coded tone";
            else out<<test.plan.profile.cells_per_tone<<" cells per tone";
            if(test.plan.profile.copies!=1)out<<" × "<<test.plan.profile.copies<<" copies";
            if(test.fhss.channels.enabled()) {
                const auto& hops=test.plan.profile.fhss;
                out<<" · "<<hops.shifts_hz.size()<<" RF channels";
                if(!test.fhss.channels.dwell_ms)out<<" · "<<launch_command::format_number(hops.dwell_ms/1000.)<<" s dwell";
            }
            const auto settings=suite_case_link_inputs(test);
            out<<" · modeled margin "<<std::setprecision(2)<<test.plan.margin_db<<" dB · requested reserve "
                <<launch_command::format_number(settings.reserve_db)<<" dB";
            if(suite_uses_ssb_filter(test)&&test.ssb_filter!=matrix::SsbFilter::off)
                out<<" · margin before SSB filtering";
            if(settings.if_radio)
                out<<" · IF "<<launch_command::format_number(settings.if_radio->frequency_hz/1.e6)<<" MHz";
            if(is_eme_extended_spread_test_suite(test.suite))
                out<<" · 2.56 s lunar delay (--utc-clock-offset 2.56)";
            if(test.plan.uninterrupted_margin_db)
                out<<" · contrast modeled with "<<100.*test.plan.modeled_outage_fraction<<"% tone loss"
                    <<" · uninterrupted margin "<<*test.plan.uninterrupted_margin_db<<" dB";
            write_suite_rf_setup(out,test,row);
            out<<" · RX plan "<<suite_carrier_plan(test.plan.search)<<std::defaultfloat<<std::setprecision(6)
                <<" · "<<test.plan.profile.iq_rate_hz()<<" Hz IQ"
                <<" · ±"<<test.plan.search.carrier_radius_hz<<" Hz RX carrier"
                <<" · ±"<<test.plan.uncompensated_rf_error_hz<<" Hz RF envelope"
                <<" · ±"<<test.plan.declared_clock_error_ppm<<" ppm clock"
                <<std::fixed<<std::setprecision(2);
        } else out<<" · RF setup unavailable";
        if(test.attenuation_db>0.)
            out<<" · "<<launch_command::format_number(test.attenuation_db)<<" dB simulated attenuation";
        if(test.plan.fits&&test.replay_cn0_db_hz()!=test.plan.cn0_db_hz)
            out<<" · "<<std::fixed<<std::setprecision(2)<<test.replay_cn0_db_hz()<<" dB-Hz replay C/N₀";
        if(test.observer) {
            out<<" · Modeled Observer/RX ≈"<<std::defaultfloat<<std::setprecision(observer_ratio_digits)
                <<test.observer->time_ratio<<"×"<<std::fixed<<std::setprecision(2);
            out<<" ("<<observer_method_name(test.observer->method)<<", "
                <<observer_duration(test.observer->time_ratio*test.plan.word_seconds)<<" from DATA start";
            if(test.plan.profile.fhss.enabled())
                out<<", "<<observer_duration(test.observer->seconds_from_emission)<<" from RF onset";
            if(test.observer->resolution_limited)out<<", per-channel IQ interval limit";
            out<<", per 10-bit word, known onset/grid/noise";
            if(test.observer->time_ratio>1.)out<<", assumes continued DATA";
            out<<")";
        } else if(test.plan.fits)out<<" · Observer/RX unavailable";
        if(const auto slew=test.plan.declared_oscillators.carrier_slew_hz_per_second)
            out<<" · slew ≤"<<launch_command::format_number(*slew)<<" Hz/s";
        out<<" · ";
        if(!suite_uses_ssb_filter(test))out<<"SSB filter n/a";
        else switch(test.ssb_filter) {
        case matrix::SsbFilter::off: out<<"SSB filter off"; break;
        case matrix::SsbFilter::wide_sharp_3000: out<<"SSB filter 3.0 kHz Wide Sharp"; break;
        case matrix::SsbFilter::sharp_2400: out<<"SSB filter 2.4 kHz Sharp"; break;
        case matrix::SsbFilter::wide_soft_3000: out<<"SSB filter 3.0 kHz Wide Soft"; break;
        case matrix::SsbFilter::soft_2400: out<<"SSB filter 2.4 kHz Soft"; break;
        }
        if(row.phase==SuitePhase::running) {
            if(!test.admission_test)out<<" · Running · "<<unsigned(row.percent)<<'%';
        } else if(row.phase==SuitePhase::queued)out<<" · Queued";
        else out<<" · "<<row.detail;
        if(row.wall_seconds)out<<" · "<<std::fixed<<std::setprecision(2)<<*row.wall_seconds<<" s case wall";
        if(row.worker_lanes)out<<" · "<<row.worker_lanes<<" worker lanes · launch +"
            <<std::fixed<<std::setprecision(2)<<row.launch_offset_seconds<<" s";
        if(row.workspace_leased_bytes)out<<" · "<<workspace_size_text(row.workspace_leased_bytes)<<" DSP lease";
        if(row.scheduled_data_utc)
            out<<" · DATA opening Unix ns "<<row.scheduled_data_utc->time_since_epoch().count();
        if(row.data) {
            out<<" · DATA UTC address "<<row.data->address<<" · score "<<std::setprecision(3)
                <<row.data->score<<" / cutoff "<<row.data->cutoff<<" ("<<suite_score_family(*row.data)<<')';
            if(row.data->carrier_restart_tone)
                out<<" · split carrier at tone boundary "<<row.data->carrier_restart_tone;
            else out<<" · continuous carrier fit";
        }
        if(row.propagation_seed)out<<" · propagation seed "<<*row.propagation_seed;
        const auto lead_in_words=test.admission_test?0:eme_suite_late_entry_word_count(test);
        for(const auto& outage:row.data_outages) {
            const auto energy=suite_outage_energy(test.plan,outage);
            const auto data_word=outage.word_index+1-
                (lead_in_words&&outage.word_index>lead_in_words?1:0);
            out<<"\n  Scheduled RF interruption · DATA word "<<data_word
                <<" · tones "<<outage.first_tone+1<<"–"<<outage.first_tone+outage.tone_count
                <<" of "<<test.plan.profile.tone_count()
                <<" · --data-outage "<<outage.first_tone<<':'<<outage.tone_count;
            if(outage.return_rf_fraction)out<<':'<<launch_command::format_number(*outage.return_rf_fraction);
            else if(outage.reset_rf_phase)out<<":phase";
            out<<" · starts at +"<<std::fixed<<std::setprecision(3);
            write_airtime(out,energy.start_seconds);
            out<<" · duration ";
            write_airtime(out,energy.duration_seconds);
            out<<" · "<<std::setprecision(2)<<100.*energy.lost_fraction<<"% nominal TX energy lost ("
                <<std::scientific<<std::setprecision(3)<<energy.lost_joules<<" J)"
                <<" · energy penalty "<<std::fixed<<std::setprecision(2)<<energy.penalty_db<<" dB"
                <<" · effective loss "<<test.path_loss_db+test.attenuation_db+energy.penalty_db<<" dB"
                <<" · energy-only margin "
                <<test.plan.uninterrupted_margin_db.value_or(test.plan.margin_db)-test.attenuation_db-energy.penalty_db<<" dB"
                <<" · energy-loss limit "<<100.*suite_outage_energy_limit(test.plan,test.attenuation_db)
                <<"% of nominal TX energy";
            if(outage.return_rf_fraction) {
                const auto& oscillator=test.plan.declared_oscillators;
                if(suite_has_independent_rf_reference(oscillator)) {
                    const auto rf_hz=*outage.return_rf_fraction*oscillator.rf_bound_ppm*(oscillator.shift_hz*1.e-6);
                    out<<" · RF return offset "<<std::showpos<<std::setprecision(6)<<rf_hz<<std::noshowpos
                        <<" Hz · phase reset";
                } else if(oscillator.shared_reference)out<<" · phase reset · shared reference";
                else if(oscillator.shift_hz==0.)out<<" · phase reset · no RF shift";
                else out<<" · phase reset · RF reference stays on";
            } else if(outage.reset_rf_phase)out<<" · phase reset · RF reference stays on";
        }
        if(const auto& model=row.oscillators) {
            out<<"\n  Simulated oscillators · Clock "<<std::defaultfloat<<std::setprecision(5)
                <<model->minimum_clock_ppm<<" to "<<model->maximum_clock_ppm<<" ppm · RF "
                <<(model->carrier_ranges_are_bounds?"bounds ":"")
                <<model->minimum_rf_hz<<" to "<<model->maximum_rf_hz<<" Hz";
            if(test.plan.profile.fhss.enabled())
                out<<" · "<<model->fhss_retunes<<" RF retunes · randomized TX/RX phase";
            if(model->carrier_slew_hz_per_second)
                out<<" · Carrier slew "<<(model->carrier_ranges_are_bounds?"bounds ":"")
                    <<model->minimum_carrier_slew_hz_per_second<<" to "
                    <<model->maximum_carrier_slew_hz_per_second<<" Hz/s";
            out<<std::fixed<<std::setprecision(2);
        }
        if(row.channel_center_fading_db)
            out<<"\n  Sampled channel-center fading · "<<std::fixed<<std::setprecision(2)<<std::showpos
                <<*row.channel_center_fading_db<<std::noshowpos<<" dB over unmuted final DATA";
        if(row.receive_assignments[0]||row.receive_assignments[1]||!row.projection_route.empty()) {
            out<<"\n  RX batches CPU "<<row.receive_assignments[0]<<" / GPU "<<row.receive_assignments[1];
            if(row.energy_hypotheses[0]||row.energy_hypotheses[1])
                out<<" · energy evaluations CPU "<<row.energy_hypotheses[0]<<" / GPU "<<row.energy_hypotheses[1];
            if(row.rolling_cells[0]||row.rolling_cells[1])
                out<<" · rolling cells CPU "<<row.rolling_cells[0]<<" / GPU "<<row.rolling_cells[1];
            if(row.admission_certificates)out<<" · "<<row.admission_certificates<<" ruled out by bound";
            if(!row.projection_route.empty())out<<" · recent projection "<<row.projection_route;
            if(!row.projection_status.empty())out<<" · "<<row.projection_status;
        }
        if(row.carrier_restart.assignments||row.carrier_restart_quiet_bounds) {
            out<<"\n  RF restart scoring on CPU";
            if(row.carrier_restart.assignments)
                out<<" · "<<row.carrier_restart.assignments<<" batches · "<<row.carrier_restart.units
                    <<" search units · "<<std::fixed<<std::setprecision(3)<<row.carrier_restart.total_seconds
                    <<" s restart scoring · "<<row.carrier_restart_words<<" recovered words";
            if(row.carrier_restart_quiet_bounds)
                out<<" · "<<row.carrier_restart_quiet_bounds<<" ruled out by restart bound";
            if(row.carrier_restart_maximum&&row.carrier_restart_maximum_cutoff)
                out<<" · best fully scored candidate "<<std::fixed<<std::setprecision(3)
                    <<*row.carrier_restart_maximum<<" / cutoff "<<*row.carrier_restart_maximum_cutoff;
        }
        if(row.rendered_samples[0]||row.rendered_samples[1]) {
            out<<"\n  Rendered IQ samples CPU "<<row.rendered_samples[0]<<" / GPU "<<row.rendered_samples[1]
                <<" · batches CPU "<<row.render_assignments[0]<<" / GPU "<<row.render_assignments[1];
        }
        if(!row.render_status.empty())out<<" · "<<row.render_status;
        if(row.overlap_mix.assignments)
            out<<"\n  Wrong-key mixing on CPU · "<<row.overlap_mix.units<<" IQ samples · "
                <<row.overlap_mix.assignments<<" batches · "<<std::fixed<<std::setprecision(3)
                <<row.overlap_mix.total_seconds<<" s within render";
        constexpr double mib=1024.*1024.;
        if(row.stages) {
            const auto& time=*row.stages;
            out<<"\n  Stage wall times in s · RX "<<std::fixed<<std::setprecision(2)<<time.receiver
                <<" · render/setup "<<time.render<<" · phase outside render "<<time.phase
                <<" · callbacks "<<time.observer;
            if(time.projection>0)out<<" · RX projection "<<time.projection;
            if(time.carrier_search>0)out<<" · RX carrier search "<<time.carrier_search;
            if(time.phase_overlap>0)out<<" · phase within render "<<time.phase_overlap<<" (overlap)";
            if(time.phase_increments)out<<" · "<<time.phase_increments<<" Gaussian phase increments";
            if(time.vulkan_setup>0)out<<" · Vulkan setup within render "<<time.vulkan_setup;
            out<<" · "<<time.peak_host_render_buffers/mib<<" MiB peak host render buffers";
        }
        if(row.receive_service) {
            const auto& rx=*row.receive_service;
            out<<"\n  ";
            const auto rate=rx.estimated_ceiling();
            if(rate)
                out<<"Estimated processing ceiling "<<std::defaultfloat<<std::setprecision(4)<<*rate<<"× real time under replay load";
            else if(const auto partial_rate=rx.observed_partial_rate()) {
                out<<"Partial RX rate "<<std::defaultfloat<<std::setprecision(4)<<*partial_rate
                   <<"× real time · estimated processing ceiling unavailable";
            } else out<<"Estimated processing ceiling unavailable";
            if(rx.input_gaps==rx.tuning_gaps&&rx.tuning_gaps)
                out<<" · "<<rx.tuning_gaps<<" simulated tuning gap"<<(rx.tuning_gaps==1?"":"s");
            else if(rx.input_gaps)out<<" · "<<rx.input_gaps<<" input gaps";
            else if(rx.acquisition_exhausted)out<<" · bounded acquisition stopped scoring";
            else if(rx.partial)out<<" · observation ended before full exposure";
            else if(!rate)out<<" · insufficient receiver timing";
            out<<" · "<<std::fixed<<std::setprecision(3)<<rx.capture_seconds
                <<(rx.partial?" s scored / ":" s capture / ")
                <<rx.service_seconds<<" s RX service (including "<<rx.setup_seconds<<" s setup)";
            if(row.peak_concurrent_cases)
                out<<" · peak "<<row.peak_concurrent_cases<<" cases in flight · "
                    <<row.overlapping_case_seconds<<" s overlap";
            const auto& scoring=rx.scoring_contention;
            out<<"\n  Scoring contention";
            if(scoring.rounds) {
                out<<" · "<<scoring.rounds<<" rounds completed in "<<scoring.completion_seconds<<" s"
                    <<" · "<<scoring.host_pause_seconds<<" s detected host pauses";
                if(scoring.quota_observed_rounds)
                    out<<" · "<<scoring.quota_throttled_rounds<<'/'<<scoring.quota_observed_rounds
                        <<" measured rounds overlapped CPU cgroup throttling";
                else out<<" · CPU quota telemetry unavailable";
                out<<" · "<<scoring.gpu_busy_sessions<<" busy GPU attempts (shared receiver scorer)";
            } else out<<" · no scoring rounds measured";
            if(rx.projection_prefetch_wait_seconds>0.)
                out<<" · "<<rx.projection_prefetch_wait_seconds<<" s projection prefetch start delay (may overlap)";
        } else if(row.phase==SuitePhase::failed&&row.wall_seconds) {
            out<<"\n  Estimated processing ceiling unavailable · replay did not complete";
        }
        const auto& mapped=row.vulkan_memory;
        if(mapped.adapters_opened||row.render_workspace_deferrals||row.render_workspace_recoveries) {
            out<<"\n  Vulkan render workspace";
            if(mapped.adapters_opened)
                out<<" · "<<mapped.adapters_used<<'/'<<mapped.adapters_opened<<" adapters used/opened";
            if(mapped.used_buffer_bytes) {
                out<<" · "<<std::fixed<<std::setprecision(2)<<mapped.used_buffer_bytes/mib
                    <<" MiB mapped buffers on used adapters ("<<mapped.used_device_local_bytes/mib<<" MiB device-local)";
            }
            if(mapped.allocation_retries||mapped.mapping_retries)
                out<<" · opened-adapter retries "<<mapped.allocation_retries<<" allocation / "
                    <<mapped.mapping_retries<<" mapping · fallback buffers "
                    <<mapped.device_local_fallback_buffers<<" device-local / "<<mapped.host_fallback_buffers<<" host memory";
            if(row.render_workspace_deferrals||row.render_workspace_recoveries)
                out<<" · "<<row.render_workspace_deferrals<<" setup deferrals / "
                    <<row.render_workspace_recoveries<<" recoveries";
        }
        const auto adapter_id=[&](const auto& uuid) {
            constexpr std::string_view digits="0123456789abcdef";
            for(const auto byte:std::span(uuid).first(6))
                out<<digits[byte>>4]<<digits[byte&15];
        };
        for(const auto& adapter:row.render_adapters) {
            out<<"\n  Render adapter ";
            adapter_id(adapter.uuid);
            out<<" · "<<adapter.render.units<<" IQ samples";
            const auto& memory=adapter.memory;
            if(memory.allocation_retries||memory.mapping_retries) {
                out<<" · "<<memory.allocation_retries<<" allocation / "<<memory.mapping_retries<<" mapping retries"
                    <<" · "<<memory.host_fallback_buffers<<" host fallback buffers";
                if(memory.allocation_retries)
                    out<<" · allocation heap mask 0x"<<std::hex<<memory.allocation_rejected.heap_mask
                        <<" / result mask 0x"<<memory.allocation_rejected.result_mask<<std::dec;
                if(memory.mapping_retries)
                    out<<" · mapping heap mask 0x"<<std::hex<<memory.mapping_rejected.heap_mask
                        <<" / result mask 0x"<<memory.mapping_rejected.result_mask<<std::dec;
            }
        }
        for(const auto& adapter:row.receiver_adapters) {
            out<<"\n  RX adapter ";
            adapter_id(adapter.uuid);
            if(adapter.energy.assignments)out<<" · energy "<<adapter.energy.assignments<<" / "<<adapter.energy.units;
            if(adapter.projection.assignments)out<<" · projection "<<adapter.projection.assignments<<" / "<<adapter.projection.units;
            if(adapter.coherent.assignments)out<<" · coherent "<<adapter.coherent.assignments<<" / "<<adapter.coherent.units;
            if(adapter.tensor.assignments)out<<" · tensor "<<adapter.tensor.assignments<<" / "<<adapter.tensor.units;
        }
        const auto& timing=row.vulkan_timing;
        if(timing.submissions) {
            out<<"\n  Vulkan render timings (overlapping per-adapter sums) · "<<std::fixed<<std::setprecision(2)
                <<timing.submit_fence_seconds<<" s host submit/fence · ";
            if(timing.timed_submissions)out<<timing.device_command_seconds<<" s GPU commands";
            else out<<"GPU command time unavailable";
            out<<" · "<<timing.timed_submissions<<'/'<<timing.submissions<<" timed submissions";
            if(timing.ray_seconds>0)out<<" · "<<timing.ray_seconds<<" s ray knots";
            if(timing.entropy_seconds>0)out<<" · "<<timing.entropy_seconds<<" s AES entropy";
            if(timing.mapped_input_bytes)out<<" · "<<timing.mapped_input_seconds<<" s mapped input ("
                <<workspace_size_text(timing.mapped_input_bytes)<<')';
            if(timing.mapped_output_bytes)out<<" · "<<timing.mapped_output_seconds<<" s mapped output ("
                <<workspace_size_text(timing.mapped_output_bytes)<<')';
        }
    }

    static std::string suite_report(std::span<const SuiteCase> cases,std::span<const SuiteRow> rows,
        Compute compute,const SuiteBatchStatus& batch,bool finished,double elapsed,
        bool includes_hf,bool includes_sub9,bool includes_eme,bool includes_acoustic,bool includes_vhf_uhf) {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        const bool false_admissions=!cases.empty()&&cases.front().admission_test.has_value();
        if(false_admissions)out<<"False Admissions · None spread · 20 min or 5 DATA intervals per case, whichever is longer"
            <<" · "<<false_admission_compute_limit.count()<<" min compute limit after 2 intervals";
        else {
            out<<"One replay per case";
            if(!includes_acoustic)out<<" at nominal link SNR";
            out<<" · DATA 0101010101 · 1 scored quiet slot";
        }
        out<<" · "<<compute_name(compute);
        if(batch.workspace_budget_bytes) {
            out<<" · DSP "<<workspace_size_text(batch.workspace_budget_bytes);
            if(batch.workspace_leased_bytes)
                out<<" ("<<workspace_size_text(batch.workspace_leased_bytes)<<" leased)";
            if(finished&&batch.peak_workspace_leased_bytes)
                out<<" · "<<workspace_size_text(batch.peak_workspace_leased_bytes)<<" peak DSP leases";
        }
        if(compute!=Compute::cpu&&batch.worker_budget) {
            if(batch.accelerators)out<<" · "<<batch.accelerators<<" compatible GPU "
                <<(batch.accelerators==1?"device":"devices")<<" · Vulkan renderer-capable devices "
                <<batch.renderer_adapters;
            else out<<" · No compatible Matrix GPU";
        }
        if(!finished)out<<" · "<<batch.workers_leased<<'/'<<batch.worker_budget<<" worker lanes leased";
        else {
            out<<" · "<<std::fixed<<std::setprecision(1)<<elapsed<<" s suite wall";
            if(batch.worker_budget)out<<" · "<<batch.worker_budget<<" worker lane budget";
        }
        if(false_admissions)
            out<<"\nBackground noise alone and repeated wrong-key DATA · Fresh noise and randomized impulses per case";
        if(!cases.empty()&&cases.front().plan.search.clock_sync)
            out<<"\nClock sync · 10 ms accuracy · 10 ms region · 0 ms offset · 70 ms audio error per station";
        if(includes_hf&&!false_admissions)
            out<<"\nHF · Highest planned loss on a 0.1 dB grid up to "
                <<launch_command::format_number(hf_suite_loss_ceiling_db)<<" dB";
        if(includes_vhf_uhf&&!false_admissions)
            out<<"\nVHF/UHF · "<<launch_command::format_number(vhf_uhf_suite_power_watts)
                <<" W TX · 144/450 MHz RF shift · Highest planned loss on a 0.1 dB grid up to "
                <<launch_command::format_number(vhf_uhf_suite_loss_ceiling_db)<<" dB";
        if(includes_sub9)
            out<<"\nSub-9kHz · 50 mW TX · "<<launch_command::format_number(sub9_suite_loss_db)
                <<" dB loss · −89 dBm/Hz noise · 8125.00 Hz carrier · 0 Hz shift";
        if(includes_hf||includes_sub9||includes_vhf_uhf)
            out<<"\nOscillator environment · Auto (verified GPSDO lock, indoor operation otherwise)";
        if(includes_eme)
            out<<"\nEME · 1.5 kW TX · "<<launch_command::format_number(eme_suite_loss_db)
                <<" dB loss · −178 dBm/Hz noise · 5.8 GHz RF shift";
        if(includes_acoustic&&!false_admissions) {
            out<<"\nAcoustic · 1 W TX · "<<launch_command::format_number(acoustic_suite_loss_db)
                <<" dB loss · −73.5 dBm/Hz noise · "<<launch_command::format_number(acoustic_suite_margin_ceiling_db)
                <<" dB sensitivity ceiling applied as attenuation";
            if(includes_hf||includes_sub9||includes_eme||includes_vhf_uhf)out<<" · Other suites use nominal link SNR";
        }
        out<<"\nAssignment counts describe batches · case wall times can overlap"
            <<" · launch offsets from start of simulation batch\n";
        if(std::ranges::any_of(cases,[](const auto& c){return c.run>=1&&c.run<=3;}))
            out<<"Runs 1–3 · Wrong-key overlap is relative to intended received power before fading and interruption\n"
                <<"One scheduled RF interruption per DATA word · up to one third of modeled TX energy headroom · radio restarts on return\n"
                <<"Energy-only margin accounts for remaining energy. Decoding also depends on which tones survive and on fading.\n";
        if(std::ranges::any_of(cases,[](const auto& c){return c.fhss.channels.enabled();}))
            out<<"Runs 4–7 · Independent loss per transmitted dwell · Equal chances of complete attenuation or +90 dB noise"
                <<" · No wrong-key overlap or scheduled tone outage · Observer/RX before obstruction\n";
        for(std::size_t i=0;i<cases.size();++i) {
            const auto& test=cases[i];
            if(i==0||test.suite!=cases[i-1].suite)
                out<<'\n'<<(false_admissions?false_admission_suite_name(test.suite):spread_test_suite_name(test.suite));
            write_suite_row(out,test,rows[i]);
        }
        return std::move(out).str();
    }

    void run_suite(SuiteRequest request,std::stop_token stop) {
        const auto suite_started=ReplayClock::now();
        std::vector<SuiteCase> combined;
        std::span<const SuiteCase> cases;
        for(std::size_t i=0;i<spread_test_suites.size();++i) {
            const auto suite=spread_test_suites[i];
            if(!includes_spread_test_suite(request.suite,suite))continue;
            auto& cached=request.false_admissions?false_admission_plans[i]:suite_plans[i];
            if(cached.empty()) {
                auto planned=request.false_admissions?plan_false_admission_suite(suite,stop):plan_spread_test_suite(suite,stop);
                if(stop.stop_requested()) {
                    std::lock_guard lock(mutex);
                    pending_suite_status="Cancelled";
                    if(!request.test_to_fail)pending_suite_results="Cancelled before simulation started";
                    running.store(false);
                    return;
                }
                cached=std::move(planned);
            }
            if(request.suite==suite)cases=cached;
            else combined.insert(combined.end(),cached.begin(),cached.end());
        }
        if(!combined.empty())cases=combined;
        std::vector<SuiteCase> expanded_cases;
        if(!request.false_admissions) {
            expanded_cases=expand_suite_runs(cases,request.overlap_choices,request.fhss_runs,request.carriers,
                                             stop,request.interference,request.interference_family);
            if(stop.stop_requested()) {
                std::lock_guard lock(mutex);
                pending_suite_status="Cancelled";
                if(!request.test_to_fail)pending_suite_results="Cancelled before simulation started";
                running.store(false);
                return;
            }
            if(request.clock_sync_stress)apply_suite_clock_sync(expanded_cases);
        } else expanded_cases.assign(cases.begin(),cases.end());
        for(auto& test:expanded_cases)test.ssb_filter=request.ssb_filter;
        cases=expanded_cases;
        const bool includes_hf=std::ranges::any_of(cases,[](const auto& test) {
            return is_hf_spread_test_suite(test.suite);
        });
        const bool includes_sub9=std::ranges::any_of(cases,[](const auto& test) {
            return is_sub9_spread_test_suite(test.suite);
        });
        const bool includes_eme=std::ranges::any_of(cases,[](const auto& test) {
            return is_eme_spread_test_suite(test.suite);
        });
        const bool includes_acoustic=std::ranges::any_of(cases,[](const auto& test) {
            return test.suite==SpreadTestSuite::acoustic;
        });
        const bool includes_vhf_uhf=std::ranges::any_of(cases,[](const auto& test) {
            return is_vhf_uhf_spread_test_suite(test.suite);
        });
        SuiteFailureLog failures;
        ActivityWindow::Counts completed_work{};
        std::uint64_t round=0;
        std::uint64_t completed_rounds=0;
        unsigned skipped=0;
        const auto totals=[&] {
            std::string text=std::to_string(failures.failures())+" failed";
            if(skipped)text+=" · "+std::to_string(skipped)+" skipped";
            if(failures.omitted())text+=" · "+std::to_string(failures.omitted())+" failures omitted";
            return text;
        };
        do {
            ++round;
            if(request.test_to_fail)failures.begin_round(cases.size());
            auto assignments=completed_work;
            bool launched=false;
            bool round_completed=false;
            run_suite_batch(cases,request.compute,resource_history,[&](std::span<const SuiteRow> rows,bool finished,
                                                                      const SuiteBatchStatus& batch) {
                assignments=completed_work;
                for(const auto& row:rows)
                    for(std::size_t processor=0;processor<assignments.size();++processor)
                        assignments[processor]+=row.receive_assignments[processor]+row.render_assignments[processor];
                const auto count=[&](SuitePhase phase) {
                    return static_cast<unsigned>(std::ranges::count(rows,phase,&SuiteRow::phase));
                };
                const auto running_count=count(SuitePhase::running);
                const auto queued=count(SuitePhase::queued);
                skipped=count(SuitePhase::skipped);
                const auto cancelled=count(SuitePhase::cancelled);
                std::optional<std::string> text;
                std::string status;
                if(request.test_to_fail) {
                    if(failures.observe(rows,[&](std::size_t i) {
                        std::ostringstream entry;
                        entry.imbue(std::locale::classic());
                        entry<<"Round "<<round<<" · "<<(request.false_admissions?
                            false_admission_suite_name(cases[i].suite):spread_test_suite_name(cases[i].suite));
                        write_suite_row(entry,cases[i],rows[i]);
                        return std::move(entry).str();
                    }))text=failures.text();
                    if(finished) {
                        launched=std::ranges::any_of(rows,[](const SuiteRow& row) {
                            return row.propagation_seed.has_value();
                        });
                        round_completed=launched&&cancelled==0;
                    }
                    status="Round "+std::to_string(round);
                    if(!finished)status+=" · "+std::to_string(running_count)+" running · "+std::to_string(queued)+" queued";
                    else status+=launched?" complete":" · waiting to retry";
                } else {
                    status=finished?(stop.stop_requested()||cancelled?"Cancelled":"Finished"):
                        std::to_string(running_count)+" running · "+std::to_string(queued)+" queued";
                    text=suite_report(cases,rows,request.compute,batch,finished,
                        std::chrono::duration<double>(ReplayClock::now()-suite_started).count(),
                        includes_hf,includes_sub9,includes_eme,includes_acoustic,includes_vhf_uhf);
                }
                if(request.false_admissions&&!finished&&!rows.empty()) {
                    double progress=0.;
                    for(const auto& row:rows)
                        progress+=row.phase==SuitePhase::queued?0.:row.phase==SuitePhase::running?row.percent:100.;
                    std::ostringstream fraction;
                    fraction.imbue(std::locale::classic());
                    fraction<<" · "<<std::fixed<<std::setprecision(2)<<std::min(99.99,progress/rows.size())<<"% of round";
                    status+=fraction.str();
                }
                switch(batch.wait_reason) {
                case SuiteWaitReason::none:break;
                case SuiteWaitReason::browser:status+=" · Browser runs one case at a time";break;
                case SuiteWaitReason::cpu_workers:status+=" · Waiting for CPU workers";break;
                case SuiteWaitReason::ram:status+=" · Waiting for RAM headroom";break;
                case SuiteWaitReason::vram:status+=" · Waiting for GPU memory";break;
                case SuiteWaitReason::utilization:status+=" · Balancing load";break;
                }
                if(request.test_to_fail)status+=" · "+totals();
                else {
                    status+=" · "+std::to_string(count(SuitePhase::passed))+" passed · "+
                        std::to_string(count(SuitePhase::failed))+" failed · "+std::to_string(skipped)+" skipped";
                    if(cancelled)status+=" · "+std::to_string(cancelled)+" cancelled";
                }
                std::lock_guard lock(mutex);
                suite_work_total=assignments;
                pending_suite_status=std::move(status);
                if(text)pending_suite_results=std::move(text);
            },stop,request.workspace_percent);
            if(round_completed)++completed_rounds;
            if(!request.test_to_fail||stop.stop_requested())break;
            const auto progressed=assignments!=completed_work;
            completed_work=assignments;
            if(!progressed) {
                // Unsupported plans and admission failures can finish without
                // a scheduler wait. Retry with fresh resources without spinning.
                execution::Mutex retry_mutex;
                execution::StopCondition retry;
                std::unique_lock lock(retry_mutex);
                retry.wait_for(lock,stop,std::chrono::seconds(1),[] { return false; });
            }
            execution::checkpoint();
        } while(!stop.stop_requested());

        std::lock_guard lock(mutex);
        if(request.test_to_fail)
            pending_suite_status="Cancelled · "+std::to_string(completed_rounds)+" rounds complete · "+totals();
        running.store(false);
    }
    void start_suite(SuiteRequest request) {
        suite_running=true;
        running.store(true);
        try {
            worker=datapump::execution::Task([this,request](std::stop_token stop) {
                try {
                    run_suite(request,stop);
                } catch(const std::exception& error) {
                    std::lock_guard lock(mutex);
                    pending_suite_status=stop.stop_requested()?"Cancelled":std::string("Test suite failed · ")+error.what();
                    running.store(false);
                }
            });
        } catch(const std::exception& error) {
            running.store(false);
            fields[index(Field::matrix_suite_status)].text=std::string("Could not start test suite · ")+error.what();
            ++revision;
        }
    }
    bool live_selected() const {
        return !simulation_only&&(fields[index(Field::matrix_source)].selected=="live"||duplex_selected());
    }
    bool duplex_selected() const {
        return !simulation_only&&fields[index(Field::matrix_source)].selected=="duplex";
    }
    bool receiving() const {
        return live_listener&&live_ready&&running&&!worker.get_stop_token().stop_requested();
    }
    Command console_operation() const {
        return live_selected()?Command::matrix_transmit:Command::matrix_start;
    }
    void begin_processing(Compute compute,bool rolling_projection,bool simulation=false) {
        if(processing.compute!=compute||processing.rolling_projection!=rolling_projection||
           (rolling_projection && processing.simulation_work.has_value()!=simulation))
            assignment_activity.reset();
        else assignment_activity.begin_session();
        processing={};
        processing.compute=compute;
        processing.rolling_projection=rolling_projection;
        if(simulation)processing.simulation_work.emplace();
        live_capture_queue_load=0.;
        backlog_since.reset();
        receive_backlog_warning=false;
        receive_overflow=false;
        pending_receive_overflow=false;
    }
    void refresh_header_status(ReplayClock::time_point now) {
        const bool receiving=this->receiving();
        // The converter can publish observations while the scorer is still
        // busy. Keep checking that lag even between scoring updates.
        const auto converted_ahead=captured_through-std::min(captured_through,processing.received);
        const double scorer_lag=receiving?double(converted_ahead)/waterfall.iq_rate():0.;
        // Queue fill counts only samples waiting for processing. Normal
        // accumulation of the first complete DATA aperture is separate.
        if(!receiving||(live_capture_queue_load<.4&&scorer_lag<2.)) {
            backlog_since.reset();
            receive_backlog_warning=false;
        } else if(live_capture_queue_load>=.5||scorer_lag>=5.) {
            if(!backlog_since)backlog_since=now;
            if(live_capture_queue_load>=.8||scorer_lag>=15.||now-*backlog_since>=std::chrono::seconds(2))
                receive_backlog_warning=true;
        } else if(!receive_backlog_warning) {
            backlog_since.reset();
        }

        std::string text;
        auto tone=TextTone::normal;
        if(pass_replay_mode) {
            text=running?"Matrix replaying pass":"Matrix offline replay";
        } else if(receive_overflow&&live_selected()) {
            text="Matrix RX overflow · capture stopped";
            if(transmit_worker)text+=" · TX active";
            tone=TextTone::negative;
        } else if(receiving&&receive_backlog_warning) {
            text=transmit_worker?"Matrix TX + RX":"Matrix receiving";
            if(live_capture_queue_load>=.4) {
                const auto percent=static_cast<int>(std::lround(100.*live_capture_queue_load));
                text+=" · backlog "+std::to_string(percent)+"%";
            } else text+=" · backlog "+std::to_string(static_cast<std::uint64_t>(scorer_lag))+"s";
            tone=TextTone::negative;
        } else if(transmit_worker||queued_transmit) {
            const bool sending=transmit_worker&&transmit_frames.load(std::memory_order_relaxed);
            if(noise_active())text=sending?"Matrix transmitting noise":"Matrix preparing noise";
            else text=sending?"Matrix transmitting":"Matrix preparing TX";
            if(duplex_selected()) {
                if(receiving)text+=" and receiving";
                else if(running||live_start_pending)text+=" · RX opening";
                else {text+=" · RX stopped";tone=TextTone::negative;}
            }
        } else if(suite_active()) {
            text="Matrix testing";
        } else if(receiving) {
            text="Matrix receiving";
            if(tx_quiet_wait(now))text+=" · TX quiet";
        } else if(tx_quiet_wait(now)&&live_selected()) {
            text="Matrix TX quiet";
        } else if(running&&live_listener) {
            text="Matrix opening audio";
        } else if(running&&preview_run) {
            text="Matrix preparing preview";
        } else if(running&&simulation_run) {
            text="Matrix simulating";
        } else if(replay_playing) {
            text="Matrix simulation replay";
        } else {
            text=live_selected()?"Matrix idle":"Matrix simulation ready";
        }
        auto& header=fields[index(Field::matrix_header_status)];
        if(header.text!=text||header.text_tone!=tone) {
            header.text=std::move(text);
            header.text_tone=tone;
            ++revision;
        }
    }
    void refresh_processing() {
        std::ostringstream text;
        text<<compute_name(processing.compute)<<" · "<<processing.workers<<" workers · "<<processing.received<<" samples · "
            <<std::fixed<<std::setprecision(3)<<processing.elapsed_seconds<<" s";
        if(processing.process_cpu_percent)
            text<<" · process CPU avg "<<std::setprecision(1)<<*processing.process_cpu_percent<<'%'<<std::setprecision(3);
        satellite_receiver_details(text);
        if(const auto& tune=processing.helper_tuning) {
            text<<"\nHelper "<<(processing.simulation_work?"RX tuning":"audio tuning")<<" · "
                <<(tune->tracking?"tracking":tune->locks?"last lock":"searching")<<" · "
                <<tune->offset_hz<<" Hz · "<<tune->scans<<" scan steps · "<<tune->locks<<" locks · "
                <<tune->predictions<<" hop predictions · "<<tune->recenters<<" corrections";
            if(tune->locks)text<<" · last residual "<<tune->last_residual_hz<<" Hz";
        }
        if(processing.rolling_projection) {
            const auto [cpu,gpu]=rolling_cell_counts(processing);
            text<<"\nRolling cells · CPU "<<cpu<<" / GPU "<<gpu;
            if(processing.rolling_pending_samples)
                text<<" · "<<processing.rolling_pending_samples<<" IQ samples awaiting a checkpoint";
        }
        if(const auto& work=processing.simulation_work) {
            text<<"\nSimulation wall time · phase "<<work->phase_seconds<<" s · channel and noise "
                <<work->render_seconds<<" s · receiver "<<work->receiver_seconds<<" s · display callbacks "
                <<work->observer_seconds<<" s · "<<work->render_lanes<<" render lanes · "
                <<static_cast<double>(work->peak_buffer_bytes)/(1024*1024)<<" MiB buffered";
            if(work->phase_overlap_seconds>0)
                text<<" · "<<work->phase_overlap_seconds<<" s phase/render overlap";
            text<<"\nSimulation rendered samples · CPU "<<work->render_cpu.units<<" / GPU "<<work->render_vulkan.units;
            if(!work->render_status.empty())text<<" · "<<work->render_status;
            unsigned renderer=0;
            for(const auto& adapter:work->render_adapters)
                text<<"\nSimulation GPU "<<++renderer<<" · "<<adapter.name<<" · "
                    <<adapter.render.assignments<<" assignments / "<<adapter.render.units<<" samples";
        }
        text<<"\nEnergy scoring: "<<processing.cpu.assignments<<" CPU / "
            <<processing.gpu.assignments<<" GPU assignments · "<<processing.cpu.units<<" CPU / "
            <<processing.gpu.units<<" GPU assigned hypotheses · CPU "<<processing.cpu.total_seconds
            <<" s · GPU "<<processing.gpu.total_seconds<<" s";
        text<<" · coherent "<<processing.coherent.assignments<<" assignments / "
            <<processing.coherent.units<<" units / "<<processing.coherent.total_seconds<<" s";
        if(processing.timing.assignments)
            text<<" · affine timing "<<processing.timing.assignments<<" assignments / "
                <<processing.timing.total_seconds<<" s";
        if(processing.opening_verification.assignments)
            text<<"\nOpening placement · "<<processing.opening_verification.assignments<<" checked · "
                <<processing.opening_rejections<<" rejected · "<<processing.opening_verification.total_seconds<<" s";
        if(processing.coherent_opening_verification.assignments)
            text<<"\nCoherent openings · "<<processing.coherent_opening_verification.assignments<<" checked · "
                <<processing.coherent_opening_rejections<<" rejected · "<<processing.coherent_opening_verification.total_seconds<<" s";
        if(processing.long_wander.assignments)
            text<<"\nCarrier trajectories: "<<processing.long_wander.units<<" hypotheses · "
                <<processing.long_wander_vulkan.units<<" on Vulkan · "<<processing.long_wander.total_seconds<<" s";
        if(processing.long_wander_admission_certified)
            text<<" · "<<processing.long_wander_admission_certified<<" below admission by bound";
        if(processing.long_wander_support_pruned)
            text<<" · "<<processing.long_wander_support_pruned<<" below an exact score";
        if(processing.statistical.assignments)
            text<<" · diffuse covariance "<<processing.statistical.assignments<<" assignments / "
                <<processing.statistical.total_seconds<<" s";
        if(processing.helper.assignments)
            text<<" · Helper "<<processing.helper.assignments<<" assignments / "
                <<processing.helper.units<<" observations / "<<processing.helper.total_seconds<<" s";
        text<<"\nSchedule "<<processing.schedule.total_seconds<<" s · projection "
            <<processing.projection.total_seconds<<" s · arrival fit "<<processing.timing.total_seconds<<" s";
        text<<"\nProjection: "<<(processing.projection_route.empty()?"unreported":processing.projection_route);
        if(!processing.rolling_projection)
            text<<" · "<<processing.projection.assignments<<" assignments / "<<processing.projection.units<<" units";
        if(processing.projection_vulkan.assignments)
            text<<" · Vulkan "<<processing.projection_vulkan.assignments<<" assignments / "
                <<processing.projection_vulkan.units<<" units";
        if(processing.projection_cuda_fft.assignments)
            text<<" · CUDA FFT "<<processing.projection_cuda_fft.assignments<<" assignments / "
                <<processing.projection_cuda_fft.units<<" units";
        if(processing.projection_matrix_dft.assignments)
            text<<" · Matrix DFT "<<processing.projection_matrix_dft.assignments<<" assignments / "
                <<processing.projection_matrix_dft.units<<" units"
                <<" ("<<processing.projection_matrix_fft_fallbacks<<" FFT fallback, "
                <<processing.projection_matrix_confirmations<<" confirmed)";
        if(processing.rolling_projection_reference_batches)
            text<<" · "<<processing.rolling_projection_reference_batches<<" rolling CPU reference batches";
        if(processing.projection_prefetch.assignments||processing.projection_prefetch_hits||
           processing.projection_prefetch_unused)
            text<<" · queue "<<processing.projection_prefetch_hits<<" hits / "
                <<processing.projection_prefetch_unused<<" unused · wait "
                <<processing.projection_queue_wait_seconds<<" s";
        if(processing.projection_clock.assignments||processing.projection_clock_reused_cells)
            text<<" · clock cache "<<processing.projection_clock_reused_cells<<" reused cells";
        if(!processing.projection_device.empty())text<<" · "<<processing.projection_device;
        if(!processing.projection_status.empty())text<<" · "<<processing.projection_status;
        text<<"\nCoherent: "<<(processing.coherent_route.empty()?"unreported":processing.coherent_route)
            <<" · "<<processing.coherent.assignments<<" assignments / "<<processing.coherent.units<<" units";
        if(processing.coherent_vulkan.assignments)
            text<<" · Vulkan "<<processing.coherent_vulkan.assignments<<" assignments / "
                <<processing.coherent_vulkan.units<<" units";
        if(!processing.coherent_status.empty())text<<" · "<<processing.coherent_status;
        if(processing.scoring_overlap.assignments)
            text<<" · "<<processing.scoring_overlap.assignments<<" scoring rounds shared by CPU and GPU";
        if(processing.scoring_audits)
            text<<" · "<<processing.scoring_audits<<" GPU results checked on the CPU"
                <<(processing.scoring_audit_failures?" ("+std::to_string(processing.scoring_audit_failures)+" withdrawn)":"");
        text<<"\nFine search: "<<(processing.tensor_route.empty()?"unreported":processing.tensor_route);
        if(processing.coherent_tensor.assignments)
            text<<" · Tensor Core "<<processing.coherent_tensor.assignments<<" assignments / "
                <<processing.coherent_tensor.units<<" units";
        if(!processing.tensor_device.empty())text<<" · "<<processing.tensor_device;
        if(!processing.tensor_status.empty())text<<" · "<<processing.tensor_status;
        text<<" · backlog "<<processing.backlog_samples<<" samples (peak "
            <<processing.peak_backlog_samples<<")";
        const auto rate=static_cast<double>(waterfall.iq_rate());
        if(processing.interference.lookahead_samples)
            text<<"\nInterference lookahead · "<<processing.interference.pending_samples
                <<" / "<<processing.interference.lookahead_samples<<" IQ samples held · "
                <<processing.interference.retrospective_samples<<" early samples filtered";
        if(processing.interference.max_lines||processing.interference.swept_samples||processing.interference.transient_samples)
            text<<"\nInterference · up to "<<processing.interference.max_lines
                <<" persistent lines · "<<processing.interference.conditioned_samples<<" IQ samples filtered"
                <<" · "<<processing.interference.swept_samples<<" swept samples"
                <<" · "<<processing.interference.transient_samples<<" transient samples (counts may overlap)";
        text<<"\nScored "<<static_cast<double>(processing.scored_through)/rate
            <<" s · "<<processing.input_gaps<<" input gaps";
        if(captured_through)
            text<<" · captured "<<static_cast<double>(captured_through)/rate
                <<" s · delivered to detector "<<static_cast<double>(processing.received)/rate<<" s";
        if(processing.capture_utc_source==datapump::matrix::CaptureUtcSource::provider_timestamp)
            text<<" · UTC from audio provider";
        else if(processing.capture_utc_source==datapump::matrix::CaptureUtcSource::ingress_estimate)
            text<<" · UTC estimated at audio ingress";
        if(processing.command_seconds>0)text<<" · device "<<processing.command_seconds<<" s";
        if(processing.upload_seconds+processing.readback_seconds>0)
            text<<" · transfer "<<processing.upload_seconds+processing.readback_seconds<<" s";
        if(processing.acquisition_exhausted)text<<" · acquisition exhausted: no candidate within the start window";
        if(processing.helper_carrier_hz)
            text<<" · measured Helper carrier "<<*processing.helper_carrier_hz<<" Hz through "
                <<static_cast<double>(processing.helper_observed_through)/rate<<" s";
        if(processing.carrier_restart.assignments||processing.carrier_restart_quiet_bounds)
            text<<"\nRF restart search · "<<processing.carrier_restart.assignments<<" CPU batches · "
                <<processing.carrier_restart_words<<" recovered words";
        if(!processing.device.empty())text<<" · "<<processing.device;
        if(!processing.device_status.empty())text<<" · "<<processing.device_status;
        unsigned adapter_number=0;
        for(const auto& adapter:processing.adapters)
            text<<"\nGPU adapter "<<++adapter_number<<" · "<<adapter.name<<" · "
                <<adapter.energy.assignments<<" energy / "<<adapter.coherent.assignments<<" coherent / "
                <<adapter.projection.assignments<<" projection / "<<adapter.tensor.assignments<<" tensor assignments";
        fields[index(Field::matrix_processing)].text=text.str();
    }
    void accept_receipt(const std::shared_ptr<const datapump::matrix::Receipt>& observed) {
        const auto& receipt=*observed;
        messages.accept(receipt,signals(),signal_detail(),receive_generation,waterfall.iq_rate());
        const auto completion=messages.take_completion();
        if(virtual_rx_endpoint) {
            using namespace datapump::virtual_radio;
            if(receipt.decision==datapump::matrix::Decision::data&&receipt.payload)++virtual_rx_words;
            if(completion!=MessageHistory::Completion::none) {
                const auto outcome=completion==MessageHistory::Completion::pass_end?Outcome::pass_end:
                    completion==MessageHistory::Completion::incomplete?Outcome::incomplete:Outcome::received;
                record_virtual_rx(outcome);
            } else if(receipt.satellite_pass_end) {
                record_virtual_rx(Outcome::pass_end);
            }
        }
        const auto address_label=receipt.address_mode==datapump::matrix::AddressMode::utc?"UTC address ":"ordinal ";
        const auto scored=static_cast<double>(receipt.scored_through)/waterfall.iq_rate();
        std::ostringstream line;
        line<<std::fixed<<std::setprecision(3)<<scored<<" s · ";
        if(receipt.decision==datapump::matrix::Decision::data&&receipt.payload) {
            if(receipt.missing_suffix_samples)open_message_ordinal.reset();
            else open_message_ordinal=receipt.ordinal;
            line<<"DATA "<<address_label<<receipt.ordinal<<" · word "<<*receipt.payload;
            if(receipt.missing_suffix_samples)
                line<<" · interrupted · missing final "
                    <<static_cast<double>(receipt.missing_suffix_samples)/waterfall.iq_rate()<<" s";
            if(receipt.receive_audio_center_hz==datapump::matrix::wide_eme_audio_center_hz)
                line<<" · RX offset "<<std::showpos<<std::setprecision(1)<<receipt.carrier_hz
                    <<" Hz"<<std::noshowpos;
            if(receipt.carrier_restart_tone)line<<" · RF carrier change "<<receipt.carrier_hz<<" to "
                <<receipt.carrier_after_restart_hz<<" Hz";
            if(receipt.helper_aided)line<<" · Helper-aided carrier hypothesis";
            if(receipt.fhss_tracking_bins)line<<" · FHSS frequency tracking · "<<receipt.fhss_tracking_bins<<" bins";
            if(receipt.clock_ppm!=0||receipt.drift_hz_per_second!=0)
                line<<std::showpos<<std::setprecision(2)<<" · clock "<<receipt.clock_ppm
                    <<" ppm · drift "<<std::setprecision(6)<<receipt.drift_hz_per_second
                    <<" Hz/s"<<std::noshowpos;
        } else if(receipt.decision==datapump::matrix::Decision::complete) {
            if(completion==MessageHistory::Completion::received||
               completion==MessageHistory::Completion::pass_end_complete)++completed_messages;
            if(completion==MessageHistory::Completion::pass_end_complete)++pass_end_completed_messages;
            line<<(completion==MessageHistory::Completion::pass_end_complete?
                    "MESSAGE COMPLETE · no room for another 10-bit interval at pass end":
                  receipt.satellite_pass_end?"PASS ENDED · reception may be partial":
                  completion==MessageHistory::Completion::received?"MESSAGE COMPLETE":
                  completion==MessageHistory::Completion::incomplete?"MESSAGE INCOMPLETE":"Quiet interval ended");
            if(open_message_ordinal)line<<" · "<<address_label<<*open_message_ordinal;
            if(!receipt.satellite_pass_end) {
                const auto quiet=messages.quiet_target();
                line<<" · "<<quiet<<" scored quiet "<<(quiet==1?"slot":"blocks");
            }
            open_message_ordinal.reset();
        } else if(receipt.decision==datapump::matrix::Decision::uncertain) {
            line<<"Uncertain observation · "<<address_label<<receipt.ordinal;
        } else {
            line<<"Quiet observation · "<<address_label<<receipt.ordinal;
        }
        result_events.push_back({observed,line.str()});
        if(result_events.size()>Waterfall::history_capacity)result_events.pop_front();
    }
    double playback_rate() const {
        const auto& mode=fields[index(Field::matrix_playback)].selected;
        if(mode=="0.2")return .2;
        if(mode=="5")return 5.;
        if(mode=="fit3")return replay_duration_seconds/3.;
        if(mode=="fit30")return replay_duration_seconds/30.;
        return 1.;
    }
    void remember_older(const MessageHistory::Observation& decision) {
        if(replay_full)return;
        if(replay_prefix.size()==decision_limit) {
            replay_full=true;
            replay_prefix.clear();
        } else replay_prefix.push_back(decision);
    }
    void retire_plot() {
        remember_older(MessageHistory::Observation(*computed_receipts.front()));
        computed_receipts.pop_front();
    }
    void accept_older(const MessageHistory::Observation& decision) {
        messages.accept(decision,signals(),signal_detail(),receive_generation,waterfall.iq_rate());
        const auto completion=messages.take_completion();
        if(decision.decision==datapump::matrix::Decision::data) {
            if(decision.missing_suffix_samples)open_message_ordinal.reset();
            else open_message_ordinal=decision.ordinal;
        }
        if(decision.decision==datapump::matrix::Decision::complete) {
            if(completion==MessageHistory::Completion::received||
               completion==MessageHistory::Completion::pass_end_complete)++completed_messages;
            if(completion==MessageHistory::Completion::pass_end_complete)++pass_end_completed_messages;
            open_message_ordinal.reset();
        }
    }
    void release_expectations() {
        std::vector<ExpectedSimulationWord>().swap(simulation_words);
        std::vector<std::uint64_t>().swap(simulation_closing_addresses);
    }
    void clear_replay() {
        release_expectations();
        computed_receipts.clear();
        replay_prefix.clear();
        replay_full=false;
        computed_search_observation.reset();
        replay_captures.clear();
        prefix_index=replay_index=replay_capture_index=0;
        replay_end_sample=0;
        replay_position_seconds=replay_duration_seconds=0;
        simulation_ready=replay_playing=false;
        simulation_automatic_tuning=false;
        simulation_tuning.reset();
        replay_console_link.reset();
    }
    enum class ReceiveReset {clear,simulation,key,clock};
    void reset_receive_display(ReceiveReset reason) {
        const bool entering_simulation=reason==ReceiveReset::simulation;
        const bool changing_key=reason==ReceiveReset::key;
        const bool timing_reset=reason==ReceiveReset::clock;
        if(entering_simulation||changing_key) {
            stop_playback();
            restart_after_playback=false;
        }
        std::unique_lock lock(mutex);
        const bool keep_transmit_plots=transmit_worker&&!entering_simulation&&!changing_key;
        if(worker.joinable()&&!suite_running&&
           (entering_simulation||live_listener||simulation_run||preview_run))
            discard_receive_output=true;
        const bool stop_operation=discard_receive_output&&running&&!suite_running;
        if(stop_operation) {
            live_ready=false;
            live_ready_event=false;
        }
        if(entering_simulation) {
            queued_transmit.reset();
            queued_words.clear();
            live_start_pending=false;
            stop_for_restart=false;
        }
        if(entering_simulation||timing_reset)messages.reset_pending(signals(),signal_detail());
        else messages.reset_history(signals(),signal_detail());
        preserve_history_next_start=timing_reset;
        unavailable_message.clear();
        ++receive_generation;
        pending.clear();
        pending_capture.clear();
        pending_preview.reset();
        begin_processing(processing.compute,processing.rolling_projection);
        captured_through=0;
        refresh_processing();
        open_message_ordinal.reset();
        completed_messages=pass_end_completed_messages=0;
        result_events.clear();
        simulation_outcome.clear();
        applied_simulation_description.clear();
        fields[index(Field::matrix_simulation_applied)].text.clear();
        clear_replay();
        waterfall.clear();
        waterfall.set_transmit_preview({});
        if(!keep_transmit_plots) {
            pending_transmit.clear();
            pending_transmit_tones.clear();
            transmit_tones.clear();
            transmit_waterfall.clear();
            fields[index(Field::matrix_status)].text=entering_simulation?"Simulation ready":
                timing_reset?"Restarting satellite reception on system time":"Received data cleared";
        }
        if(entering_simulation||changing_key) {
            auto& scope_view=fields[index(Field::matrix_scope_view)];
            scope_view.selected=receive_scope_view;
            scope_view.enabled=true;
        }
        fields[index(Field::matrix_results)].text="No recovered words or completion receipts";
        move_history(0);
        ++bitmap_revision;
        refresh_decision();
        refresh_operation_status();
        ++revision;
        lock.unlock();
        if(stop_operation)request_stop(live_listener&&selected&&live_selected());
    }
    void start_playback() {
        if(!simulation_ready||running)return;
        replay_position_seconds=0;
        prefix_index=replay_index=replay_capture_index=0;
        waterfall.begin_replay(replay_captures);
        waterfall.set_follow(true);
        auto& scope=fields[index(Field::matrix_scope_view)].selected;
        if(scope=="transmit")scope=receive_scope_view;
        move_history(0);
        result_events.clear();
        ++receive_generation;
        open_message_ordinal.reset();
        completed_messages=pass_end_completed_messages=0;
        fields[index(Field::matrix_results)].text="No recovered words or completion receipts";
        messages.reset_history(signals(),signal_detail());
        ++bitmap_revision;
        refresh_decision();
        replay_playing=true;
        fields[index(Field::matrix_status)].text="Simulation replay playing";
        next_replay_frame=replay_tick=ReplayClock::now();
    }
    void prepare_playback() {
        replay_end_sample=computed_receipts.empty()?0:computed_receipts.back()->scored_through;
        if(!replay_captures.empty()) {
            const auto& row=*replay_captures.back();
            replay_end_sample=std::max(replay_end_sample,row.first_sample+row.sample_count);
        }
        replay_duration_seconds=static_cast<double>(replay_end_sample)/waterfall.iq_rate();
        simulation_ready=replay_end_sample!=0;
        if(simulation_ready)replay_console_link=operation_console_link;
        start_playback();
    }
    void cancel_replay() {
        if(!std::exchange(replay_playing,false))return;
        waterfall.interrupt();
        ++bitmap_revision;
        fields[index(Field::matrix_status)].text="Simulation playback cancelled";
    }
    bool display_captures(std::uint64_t through) {
        bool updated=false;
        while(replay_capture_index<replay_captures.size()) {
            const auto& row=replay_captures[replay_capture_index];
            if(row->first_sample+row->sample_count>through)break;
            if(row->auxiliary)messages.accept_auxiliary(*row->auxiliary,signals(),signal_detail(),receive_generation,waterfall.iq_rate());
            waterfall.push_live(row);
            ++replay_capture_index;
            updated=true;
        }
        return updated;
    }
    void advance_playback() {
        const auto now=ReplayClock::now();
        replay_position_seconds=std::min(replay_duration_seconds,replay_position_seconds+
            std::chrono::duration<double>(now-replay_tick).count()*playback_rate());
        replay_tick=now;
        const bool ended=replay_position_seconds>=replay_duration_seconds;
        if(now<next_replay_frame&&!ended)return;
        next_replay_frame=now+std::chrono::milliseconds(33);
        const auto through=ended?replay_end_sample:static_cast<std::uint64_t>(
            replay_position_seconds*waterfall.iq_rate());
        bool updated=display_captures(through);
        while(prefix_index<replay_prefix.size()&&replay_prefix[prefix_index].scored_through<=through) {
            accept_older(replay_prefix[prefix_index++]);
            updated=true;
        }
        while(replay_index<computed_receipts.size()&&computed_receipts[replay_index]->scored_through<=through) {
            const auto& receipt=computed_receipts[replay_index++];
            waterfall.push(receipt);
            accept_receipt(receipt);
            updated=true;
        }
        waterfall.set_replay_position(through);
        if(ended) {
            replay_playing=false;
            if(fields[index(Field::matrix_status)].text.starts_with("Simulation replay "))
                fields[index(Field::matrix_status)].text=pass_end_completed_messages?
                    "Simulation replay ended after message completion at satellite pass end":
                    completed_messages?
                    "Simulation replay ended after scored Matrix message completion":
                    "Simulation replay ended without Matrix message completion";
            if(computed_receipts.empty())waterfall.set_search_observation(computed_search_observation);
        }
        if(updated||ended||(waterfall.follow()&&waterfall.history_size())) {
            ++bitmap_revision;
            ++revision;
        }
    }
};

Controller::Controller(std::function<bool()> acquire,
                       std::function<std::optional<datapump::Crypto>()> selected_key,
                       bool simulation_only,SuiteResources resources,std::function<double()> satellite_clock,
                       std::shared_ptr<const SatelliteHardware> station)
    :impl_(std::make_unique<Impl>(std::move(acquire),simulation_only,std::move(resources),station)) {
    impl_->selected_key=std::move(selected_key);
    if(satellite_clock)impl_->satellite_clock=std::move(satellite_clock);
}
Controller::~Controller() { close(); }
bool Controller::private_ready() const { return impl_->private_ready(); }
void Controller::set_simple_mode(bool simple) {
    auto& p=*impl_;
    p.simple_mode=simple;
    if(!simple)return;
    // The passive viewer has released the station. Clear the operating
    // settings as well as the editors, even if a draft is incomplete.
    p.clock_fields({});
    p.fields[index(Field::matrix_audio_error)].text="Default";
    p.clock_default_explicit=p.audio_default_explicit=false;
    p.accepted_link_settings.clock_sync.reset();
    p.accepted_link_settings.audio_error.reset();
    for(auto f:{Field::matrix_helper_tx,Field::matrix_helper_live_tx,
                Field::matrix_helper_live_assist,Field::matrix_helper_sim_assist,
                Field::matrix_helper_aux_mode})p.fields[index(f)].selected="off";
    p.fields[index(Field::matrix_carrier_power)].selected="0";
    p.fields[index(Field::matrix_carrier_ratio)].selected="90";
    p.fields[index(Field::matrix_carrier_callsign)].text.clear();
    p.fields[index(Field::matrix_aux_only)].selected="Off";
    p.carrier_changed();
    p.refresh_link_plan();
    if(p.applied_link)p.applied_link->search.clock_sync.reset();
}
void Controller::set_shellcode_mode(bool value) {
    impl_->shellcode=value&&private_ready();
    impl_->messages.set_shellcode(impl_->shellcode,impl_->signals(),impl_->signal_detail());
    ++impl_->revision;
}
void Controller::key_changed(bool was_private) {
    impl_->leave_saved_pass();
    impl_->disarm_recording();
    impl_->clear_pass();
    // Never let a pending dialog, late receipt, replay, or queued TX cross
    // a credential boundary, even if the replacement key has the same name.
    impl_->shellcode=false;
    impl_->pending_file.reset();
    impl_->file_requests.clear();
    impl_->save_row.clear();
    impl_->queued_words.clear();
    impl_->queued_transmit.reset();
    impl_->preparing_file.reset();
    if(was_private||!impl_->attached.filename.empty()) {
        impl_->fields[index(Field::matrix_message_text)].text.clear();
        impl_->fields[index(Field::matrix_message_bits)].text.clear();
        impl_->raw_draft.reset();
        impl_->fields[index(Field::matrix_editor_mode)].selected="text";
        ++impl_->fields[index(Field::matrix_message_text)].text_history_revision;
        ++impl_->fields[index(Field::matrix_message_bits)].text_history_revision;
        impl_->attached={};
        impl_->original_file_bytes=0;
    }
    impl_->refresh_draft();
    impl_->reset_receive_display(Impl::ReceiveReset::key);
    impl_->messages=MessageHistory{};
    restart_live();
}
bool Controller::has_attachment() const {return !impl_->attached.filename.empty();}
std::string Controller::attachment_label() const {
    if(impl_->attached.filename.empty())return {};
    const auto safe=received_text(impl_->attached.filename);
    return (safe.size()>15?safe.substr(0,12)+"…":safe)+" · "+std::to_string(impl_->original_file_bytes)+" B";
}
std::string Controller::clipboard_text(std::string_view id) const {
    return impl_->messages.clipboard_text(id);
}
std::vector<ui::ServiceRequest> Controller::take_services() {return std::exchange(impl_->file_requests,{});}
std::vector<ui::ServiceCompletion> Controller::take_service_completions() {return std::exchange(impl_->file_completions,{});}
void Controller::complete_service(ui::ServiceResult result) {
    if(result.id&&result.id==impl_->pass_replay_open_id) {
        impl_->pass_replay_open_id=0;
        const auto request=impl_->pending_file&&impl_->pending_file->id==result.id?
            std::exchange(impl_->pending_file,std::nullopt):std::optional<ui::ServiceRequest>{};
        std::string failure;
        try {
            if(!request||
               !impl_->selected||!impl_->on_satellite||impl_->closing||
               station_armed()||impl_->private_ready())
                throw Error("Recorded pass request expired");
            if(!result.cancelled) {
                if(!result.error.empty())throw Error("Select a saved public Matrix pass");
                if(const auto error=ui::service_input_error(*request,result.value);!error.empty())throw Error(error);
                const auto path=std::filesystem::path(std::u8string(result.value.begin(),result.value.end()));
                if(!satellite::local_path(path)||path.filename()!="capture.tsv")
                    throw Error("Select capture.tsv inside a saved public Matrix pass");
                impl_->pass_replay_mode=true;
                impl_->pass_replay_generation.fetch_add(1,std::memory_order_relaxed);
                impl_->pending_pass_replay=path.parent_path();
                impl_->live_start_pending=impl_->stop_for_restart=false;
                impl_->discard_receive_output=true;
                impl_->channel_restart_at.reset();
                impl_->disarm_recording();
                impl_->request_stop(false);
                impl_->satellites.stop();
                impl_->fields[index(Field::satellite_status)].text=
                    "Offline replay · radio released\nChoose Live receive to resume tracking.";
                impl_->fields[index(Field::matrix_status)].text="Opening recorded pass · waiting for receiver shutdown";
            }
        } catch(const std::exception& error) {
            failure=error.what();
            report_error(failure);
        }
        if(result.track_completion)impl_->file_completions.push_back({result.id,std::move(failure)});
        ++impl_->revision;
        return;
    }
    if(result.id&&result.id==impl_->satellite_open_id) {
        impl_->satellite_open_id=0;
        std::string failure;
        try {
            if(!impl_->pending_file||impl_->pending_file->id!=result.id||!impl_->managing_predictions||impl_->closing)
                throw Error("Satellite file request expired");
            const auto request=std::exchange(impl_->pending_file,std::nullopt);
            if(!result.cancelled) {
                if(!result.error.empty())throw Error("Select a local satellite file that can be opened");
                if(const auto e=ui::service_input_error(*request,result.value);!e.empty())throw Error(e);
                const auto path=std::filesystem::path(std::u8string(result.value.begin(),result.value.end()));
                if(!satellite::local_path(path))throw Error("Select a local satellite file");
                constexpr auto limit=4u*1024u*1024u;
                if(!std::filesystem::is_regular_file(path)||std::filesystem::file_size(path)>limit)
                    throw Error("Select a local Gpredict, TLE or GP KVN file up to 4 MiB");
                std::ifstream file(path,std::ios::binary);
                if(!file)throw Error("Cannot read satellite elements");
                const auto bytes=read_bounded(file,limit);
                impl_->satellites.import(std::string_view(reinterpret_cast<const char*>(bytes.data()),bytes.size()));
            }
        } catch(const std::filesystem::filesystem_error& e) {
            failure="Cannot read satellite file · "+e.code().message();impl_->satellites.error(failure);
        } catch(const std::exception& e) {failure=e.what();impl_->satellites.error(failure);}
        if(result.track_completion)impl_->file_completions.push_back({result.id,std::move(failure)});
        ++impl_->revision;
        return;
    }
    std::string failure;
    try {
        if(!impl_->pending_file||impl_->pending_file->id!=result.id)throw Error("Matrix file request expired");
        const auto request=std::exchange(impl_->pending_file,std::nullopt);
        ++impl_->revision;
        if(result.cancelled)return;
        if(!result.error.empty())throw Error(result.error);
        if(!impl_->selected||impl_->closing||!private_ready())throw Error("Matrix private key is unavailable");
        if(const auto error=ui::service_input_error(*request,result.value);!error.empty())throw Error(error);
        if(request->kind==ui::ServiceKind::open_file) {
            const auto path=std::filesystem::path(std::u8string(result.value.begin(),result.value.end()));
            const auto basename=path.filename().u8string();
            auto name=safe_attachment_name({reinterpret_cast<const char*>(basename.data()),basename.size()});
            if(!std::filesystem::is_regular_file(path)||std::filesystem::file_size(path)>datapump::matrix::private_file_limit)
                throw Error("Select a regular file of at most 4 MiB");
            std::ifstream input(path,std::ios::binary);
            if(!input)throw Error("Cannot read Matrix attachment");
            auto original=read_bounded(input,datapump::matrix::private_file_limit);
            const auto size=original.size();
            if(size<=8192) {
                impl_->attached=datapump::matrix::prepare_private_file(std::move(name),original);
            } else {
                (void)attachment::marker(name);
                impl_->preparing_file.emplace(std::move(original));
                impl_->attached.filename=std::move(name);
            }
            impl_->original_file_bytes=size;
            impl_->fields[index(Field::matrix_editor_mode)].selected="file";
            impl_->refresh_draft();
            impl_->refresh_operation_status();
        } else {
            const auto* selected=impl_->messages.selected_file();
            if(!selected||impl_->save_row!=impl_->signals().selected)throw Error("Selected Matrix attachment changed");
            // Decode and recheck completely before opening the local destination.
            const auto original=datapump::matrix::restore_private_file(*selected);
            write_new_file(result.value,original);
            impl_->fields[index(Field::matrix_status)].text="Saved Matrix attachment";
        }
    } catch(const std::exception& error) {
        failure=error.what();
        if(!result.cancelled)report_error(failure);
    }
    if(result.track_completion)impl_->file_completions.push_back({result.id,std::move(failure)});
}
const datapump::matrix::Processing& Controller::processing() const { return impl_->processing; }
const std::array<std::uint64_t, 2>& Controller::recent_processing_work() const { return impl_->assignment_activity.recent(); }
std::uint64_t Controller::activity_revision() const { return impl_->assignment_activity.revision(); }
const std::array<std::uint64_t, 2>& Controller::recent_suite_work() const { return impl_->suite_assignment_activity.recent(); }
std::uint64_t Controller::suite_activity_revision() const { return impl_->suite_assignment_activity.revision(); }
void Controller::selected(bool value) {
    if(impl_->selected==value)return;
    if(!value)impl_->leave_saved_pass();
    if(!value)satellite_page(false);
    impl_->selected=value;
    if(!value) {
        impl_->disarm_recording();
        impl_->satellites.source_changed();
        if(impl_->preparing_file)impl_->remove_file();
        impl_->pending_file.reset();
        impl_->file_requests.clear();
        impl_->save_row.clear();
        impl_->move_history(0);
        impl_->live_start_pending=false;
        if(std::exchange(impl_->requested_suite,std::nullopt))
            impl_->fields[index(Field::matrix_suite_status)].text="Cancelled";
        impl_->suite_cancelling=impl_->suite_running;
        impl_->queued_transmit.reset();
        impl_->queued_words.clear();
        impl_->stop_playback();
        impl_->restart_after_playback=false;
        impl_->request_stop(false);
        impl_->cancel_replay();
    } else if(impl_->live_selected()) {
        impl_->live_start_pending=true;
        impl_->retry_live_at=std::chrono::steady_clock::now();
    }
    ++impl_->revision;
}
void Controller::suspend() {
    auto& p=*impl_;
    if(p.closing||p.suspended)return;
    selected(false);
    p.suspended=true;
    p.clear_pass();
    p.requested_suite.reset();
    p.suite_cancelling=p.suite_running;
    p.queued_transmit.reset();
    p.queued_words.clear();
    p.live_start_pending=false;
    p.restart_after_playback=false;
    p.link_apply_at.reset();
    p.stop_playback();
    p.request_stop(false);
    p.cancel_replay();
    ++p.revision;
}
void Controller::resume() {
    auto& p=*impl_;
    if(p.closing||!p.suspended)return;
    p.suspended=false;
    ++p.revision;
}
bool Controller::suspending() const {
    const auto& p=*impl_;
    return p.suspended&&(p.running.load()||p.transmit_worker||p.worker.joinable()||
        p.playback.joinable()||p.suite_running);
}
void Controller::restart_live() {
    impl_->channel_restart_at.reset();
    if(impl_->pass_replay_mode)return;
    if(!impl_->selected||!impl_->live_selected()||impl_->closing)return;
    if(impl_->transmit_worker) {
        impl_->restart_after_playback=true;
        return;
    }
    impl_->preserve_history_next_start=true;
    impl_->live_start_pending=true;
    impl_->retry_live_at=std::chrono::steady_clock::now();
    if(impl_->live_listener&&impl_->running) {
        impl_->live_ready=false;
        impl_->request_stop(true);
    }
    ++impl_->revision;
}
void Controller::apply_pending_link(bool immediate,bool keep_receiver) {
    if(!impl_->link_apply_at||(!immediate&&Impl::ReplayClock::now()<*impl_->link_apply_at))return;
    if(!impl_->draft_link||!impl_->draft_link->fits) {
        impl_->link_apply_at.reset();
        if(impl_->report_pending_link_result) {
            std::ostringstream feedback;
            feedback<<"Rejected";
            const auto shortfall=impl_->draft_link?impl_->draft_link->margin_shortfall_db:0.;
            if(shortfall>0.) {
                feedback<<" · ";
                if(shortfall<0.1)feedback<<"<0.1";
                else feedback<<std::fixed<<std::setprecision(1)<<shortfall;
                feedback<<" dB short";
            }
            impl_->block_transmit(Impl::TransmitBlock::link,feedback.str());
        }
        ++impl_->revision;
        return;
    }
    if(transmitting()||impl_->suite_active()||(impl_->running&&!impl_->live_listener))return;
    impl_->apply_link_plan();
    if(!keep_receiver)restart_live();
    ++impl_->revision;
}
void Controller::apply_link_command(std::string_view command) {
    impl_->acoustic_tuning.reset();
    impl_->begin_link_feedback();
    try {
        load_link_settings(launch_command::parse_matrix_link(command));
    } catch(const std::exception& error) {
        // A previous valid edit may settle, but must never clear this rejection.
        impl_->report_pending_link_result=false;
        impl_->transmit_block=Impl::TransmitBlock::command;
        impl_->resolve_list_on_apply=false;
        impl_->finish_link_feedback("Rejected command");
        impl_->fields[index(Field::matrix_status)].text=std::string("Link command rejected: ")+error.what();
    }
    ++impl_->revision;
}
void Controller::load_link_settings(const launch_command::MatrixLinkPatch& patch) {
    load_link_draft(patch);
    apply_pending_link();
    ++impl_->revision;
}
void Controller::load_link_draft(const launch_command::MatrixLinkPatch& patch) {
    auto settings=impl_->accepted_link_settings;
    const auto merge=[&](auto member) {
        if(patch.*member)settings.*member=patch.*member;
    };
    using Patch=launch_command::MatrixLinkPatch;
    const bool complete=patch.transmit_power&&patch.path_loss_db&&patch.noise_dbm_hz&&patch.reserve_db&&patch.shift_hz&&
        patch.baseband_oscillator&&patch.shift_oscillator&&patch.spread&&patch.waveform;
    if(complete) {
        // A complete link command starts with the default receive chain.
        // Partial edits below preserve the other settings.
        settings.carrier.reset();
        settings.mfsk_message_words.reset();
        settings.carrier_motion.reset();
        settings.doppler.reset();
        settings.clock_sync.reset();
        settings.audio_error.reset();
        settings.fec_channel.reset();
        settings.helper_power_w.reset();
        settings.helper_ratio_limit_db.reset();
        settings.helper_callsign.reset();
        settings.aux_only.reset();
        settings.fhss.reset();
        settings.fhss_dwell.reset();
        settings.fhss_list.reset();
        settings.fhss_lower.reset();
        settings.fhss_upper.reset();
        settings.receive_tuned_rf_error_hz.reset();
        settings.if_frequency_hz.reset();
        settings.if_oscillator.reset();
        settings.wide_eme_capture.reset();
        settings.wide_eme_coarse.reset();
        settings.ordinary_eme_capture.reset();
    }
    merge(&Patch::transmit_power);
    merge(&Patch::path_loss_db);
    merge(&Patch::noise_dbm_hz);
    merge(&Patch::reserve_db);
    merge(&Patch::shift_hz);
    merge(&Patch::baseband_oscillator);
    merge(&Patch::shift_oscillator);
    merge(&Patch::spread);
    merge(&Patch::waveform);
    merge(&Patch::mfsk_message_words);
    merge(&Patch::carrier_motion);
    merge(&Patch::carrier);
    merge(&Patch::doppler);
    merge(&Patch::clock_sync);
    merge(&Patch::audio_error);
    merge(&Patch::fec_channel);
    merge(&Patch::helper_power_w);
    merge(&Patch::helper_ratio_limit_db);
    merge(&Patch::helper_callsign);
    merge(&Patch::aux_only);
    if(impl_->simple_mode) {
        settings.clock_sync.reset();
        settings.audio_error.reset();
        settings.helper_power_w.reset();
        settings.helper_ratio_limit_db.reset();
        settings.helper_callsign.reset();
        settings.aux_only.reset();
    }
    merge(&Patch::fhss);
    merge(&Patch::fhss_dwell);
    merge(&Patch::fhss_list);
    merge(&Patch::fhss_lower);
    merge(&Patch::fhss_upper);
    if(settings.fhss=="fake-list"&&!settings.fhss_list&&!impl_->applied_fhss_list.empty())
        settings.fhss_list=impl_->applied_fhss_list;
    merge(&Patch::receive_tuned_rf_error_hz);
    merge(&Patch::if_frequency_hz);
    merge(&Patch::if_oscillator);
    merge(&Patch::wide_eme_capture);
    if(patch.wide_eme_capture) {
        settings.wide_eme_coarse=patch.wide_eme_coarse;
        settings.ordinary_eme_capture=patch.ordinary_eme_capture;
    }
    if(settings.if_frequency_hz&&*settings.if_frequency_hz!=0.&&!settings.if_oscillator)
        settings.if_oscillator=impl_->fields[index(Field::matrix_link_if_oscillator)].selected;
    const auto shifts=settings.fhss_list?fhss::parse_matrix_list(*settings.fhss_list):std::vector<double>{};
    const auto plan=impl_->plan_for(settings,impl_->configured_profile());
    if(!plan.fits)throw std::invalid_argument(plan.limit);
    const auto imported_clock=clock_sync::parse(settings.clock_sync.value_or("default"));
    const auto imported_audio=settings.audio_error.value_or("default");
    const auto imported_audio_seconds=clock_sync::parse_audio_error(imported_audio);
    const auto set_number=[&](Field field,double number) {
        impl_->fields[index(field)].text=launch_command::format_number(number);
    };
    auto& carrier_power=impl_->fields[index(Field::matrix_carrier_power)];
    carrier_power.selected=launch_command::format_number(settings.helper_power_w.value_or(0.));
    if(std::ranges::none_of(carrier_power.options,[&](const auto& option){return option.id==carrier_power.selected;}))
        carrier_power.options.push_back({carrier_power.selected,carrier_power.selected+" W"});
    impl_->fields[index(Field::matrix_carrier_ratio)].selected=launch_command::format_number(settings.helper_ratio_limit_db.value_or(90.));
    impl_->fields[index(Field::matrix_carrier_callsign)].text=settings.helper_callsign.value_or("");
    impl_->fields[index(Field::matrix_aux_only)].selected=settings.aux_only.value_or("Off");
    set_number(Field::matrix_radio_fsk,settings.transmit_power->value);
    impl_->fields[index(Field::matrix_radio_fsk_unit)].selected=settings.transmit_power->unit;
    set_number(Field::matrix_link_loss,*settings.path_loss_db);
    set_number(Field::matrix_link_noise,*settings.noise_dbm_hz);
    set_number(Field::matrix_link_reserve,*settings.reserve_db);
    impl_->clock_fields(imported_clock);
    impl_->clock_default_explicit=settings.clock_sync&&clock_sync::is_default(*settings.clock_sync);
    impl_->audio_default_explicit=settings.audio_error&&clock_sync::is_default(*settings.audio_error);
    impl_->fields[index(Field::matrix_audio_error)].text=clock_sync::is_default(imported_audio)?"Default":
        clock_sync::duration_text(imported_audio_seconds);
    impl_->fields[index(Field::matrix_link_rf_shift)].text=launch_command::format_matrix_rf_shift(*settings.shift_hz);
    impl_->fields[index(Field::matrix_link_doppler)].text=fixed_doppler_text(settings);
    impl_->fields[index(Field::matrix_fec_channel)].text=settings.fec_channel.value_or("0");
    if(complete||patch.fhss||!impl_->needs_fhss_list())
        impl_->fields[index(Field::matrix_fhss)].selected=settings.fhss.value_or("off");
    impl_->fields[index(Field::matrix_fhss_dwell)].selected=settings.fhss_dwell.value_or("auto");
    impl_->explicit_hop_range=settings.fhss_lower||settings.fhss_upper;
    impl_->fields[index(Field::transceiver_fhss_lower)].text=settings.fhss_lower.value_or("0");
    impl_->fields[index(Field::transceiver_fhss_upper)].text=settings.fhss_upper.value_or("Auto");
    if(settings.fhss_list) {
        impl_->applied_fhss_list=fhss::list_text(shifts);
        impl_->fields[index(Field::matrix_fhss_list)].text=fhss::list_text(shifts,'\n');
    }
    impl_->fields[index(Field::matrix_link_tuned_rf_error)].text=settings.receive_tuned_rf_error_hz.value_or(0.)==0.?
        "Auto":launch_command::format_number(*settings.receive_tuned_rf_error_hz);
    impl_->fields[index(Field::matrix_link_if_frequency)].text=settings.if_frequency_hz.value_or(0.)==0.?
        "Off":launch_command::format_number(*settings.if_frequency_hz);
    if(settings.if_oscillator)impl_->fields[index(Field::matrix_link_if_oscillator)].selected=*settings.if_oscillator;
    impl_->fields[index(Field::matrix_link_capture)].selected=settings.ordinary_eme_capture.value_or(false)?
        "ordinary":settings.wide_eme_coarse.value_or(false)?
        "wide-eme-coarse":settings.wide_eme_capture.value_or(false)?"wide-eme":"auto";
    if(settings.carrier&&settings.carrier->hz)set_number(Field::matrix_link_carrier,*settings.carrier->hz);
    else impl_->fields[index(Field::matrix_link_carrier)].text="Auto";
    const auto motion=settings.carrier_motion.value_or(launch_command::MatrixCarrierMotion{});
    auto& environment=impl_->fields[index(Field::matrix_link_environment)].selected;
    auto& rf_environment=impl_->fields[index(Field::matrix_link_rf_environment)].selected;
    auto& override=impl_->fields[index(Field::matrix_link_carrier_slew)].text;
    rf_environment=motion.rf_environment.value_or(motion.baseband_environment?motion.environment:"inherit");
    if(motion.slew_hz_per_second) {
        environment="custom";
        set_number(Field::matrix_link_carrier_slew,*motion.slew_hz_per_second);
    } else if(motion.experimental_daily) {
        environment="daily";
        override="daily";
    } else {
        environment=motion.baseband_environment.value_or(motion.environment);
        override=environment=="offset-only"?"unknown":"preset";
    }
    impl_->fields[index(Field::matrix_link_baseband)].selected=*settings.baseband_oscillator;
    impl_->fields[index(Field::matrix_link_shift_oscillator)].selected=*settings.shift_oscillator;
    impl_->fields[index(Field::matrix_link_spread)].selected=*settings.spread;
    impl_->fields[index(Field::matrix_profile)].selected=settings.waveform.value_or("auto");
    impl_->fields[index(Field::matrix_mfsk_message_words)].text=settings.mfsk_message_words.value_or(0)?
        std::to_string(*settings.mfsk_message_words):"Auto";
    impl_->link_command_edited=false;
    // An explicit validated FHSS choice (including a successful Apply list)
    // resolves a previously rejected list selection when the plan is applied.
    impl_->resolve_list_on_apply=complete||patch.fhss.has_value();
    impl_->refresh_link_draft(Field::matrix_link_loss,false);
}
bool Controller::listening() const {return impl_->receiving();}
bool Controller::transmitting() const {return impl_->transmit_worker||impl_->queued_transmit.has_value();}
bool Controller::station_armed() const {return impl_->satellites.pending()||impl_->scheduled_tx.has_value()||transmitting();}
std::optional<satellite::Site> Controller::radio_site() const {return impl_->satellites.radio_site();}
std::optional<ScanStation> Controller::scan_station() const {return impl_->satellites.scan_station();}
std::vector<PassTarget> Controller::virtual_pass_targets() const {
    return impl_->satellites.virtual_pass_targets();
}
StationDestination Controller::station_destination() const {
    return impl_->satellites.station_destination();
}
void Controller::adopt_station(const ScanStation& station) {
    if(impl_->closing||impl_->suite_active()||station_armed())return;
    const auto before=impl_->satellites.scan_station();
    impl_->satellites.adopt_station(station);
    if(before!=impl_->satellites.scan_station())++impl_->revision;
}
void Controller::adopt_destination(const StationDestination& station) {
    if(impl_->closing||impl_->suite_active()||station_armed())return;
    const auto before=impl_->satellites.station_destination();
    impl_->satellites.adopt_destination(station);
    if(before!=impl_->satellites.station_destination())++impl_->revision;
}
bool Controller::can_use_gnss_site() const {
    return !impl_->closing&&!impl_->suite_active()&&!station_armed()&&
        impl_->satellites.can_use_gnss_site();
}
void Controller::use_gnss_site(ScanStation station) {
    if(!can_use_gnss_site())return;
    impl_->satellites.use_gnss_site(station);++impl_->revision;
}
std::optional<std::size_t> Controller::scale_index() const {return impl_->satellites.scale_index();}
double Controller::scale_hz() const {return impl_->satellites.scale_hz();}
double Controller::scale_uplink_hz() const {return impl_->satellites.scale_uplink_hz();}
std::optional<MatrixScaleSearch> Controller::scale_forecast(std::size_t index) const {
    return impl_->satellites.scale_forecast(index);
}
ScaleWindows Controller::scale_windows() const {return impl_->satellites.scale_windows();}
bool Controller::tune_scale(const ScalePoint& point) {
    auto& p=*impl_;
    if(!p.selected||!p.on_satellite||p.closing||station_armed()||
       p.suite_active()||(p.running&&!p.live_listener))return false;
    const bool survey=p.survey_selected();
    if(!p.satellites.tune_scale(point))return false;
    update_satellite(true);
    if(survey!=p.survey_selected()&&p.live_selected())restart_live();
    ++p.bitmap_revision;
    ++p.revision;
    return true;
}
std::string Controller::radio_dial() const {
    const auto hz=impl_->satellites.radio_dial();
    return impl_->on_satellite&&hz>0?std::to_string(std::llround(hz)):std::string{};
}
std::optional<std::size_t> Controller::radio_index() const {
    return impl_->on_satellite?impl_->satellites.radio_index():std::nullopt;
}
std::string Controller::radio_mode() const {
    if(!impl_->on_satellite)return {};
    return impl_->fields[index(Field::satellite_rig)].selected=="auto"?"usb-d":"usb";
}
std::string_view Controller::radio_serial() const {
    const auto& usb=impl_->satellites.usb();
    if(impl_->direct_usb()&&usb&&*usb)return usb->serial;
    return {};
}
void Controller::set_receive_calibration(std::function<datapump::matrix::ReceiveCalibration()> fn,
        SatellitePanel::ReceiverShift satellite_shift) {
    impl_->receive_calibration=std::move(fn);
    impl_->satellites.set_receiver_shift(std::move(satellite_shift));
}
bool Controller::manual_input(std::string_view device,std::string_view channel) const {
    const auto& p=*impl_;
    if(device=="default")device={};
    return p.fields[index(Field::matrix_device)].selected==device&&
        channel==(p.station_channels==audio::ChannelMode::right_mono?"right":
                  p.station_channels==audio::ChannelMode::stereo?"stereo":"left");
}
void Controller::set_manual_receive_calibration(ManualCalibration fn) {
    impl_->manual_receiver=std::move(fn);
}
void Controller::set_console_if_source(std::function<audio::ReceiveTuning()> source) {
    impl_->console_if_source=std::move(source);
}
void Controller::set_satellite_drive(std::optional<Ic7100BorrowedDrive> drive) {
    impl_->satellite_drive=std::move(drive);
}
void Controller::set_radio_audio(std::optional<std::string> device,bool external_satellite,bool can_play,
                                 std::uint64_t console_if_dial,std::uint64_t console_if_epoch,
                                 std::optional<int> satellite_norad) {
    auto& p=*impl_;
    const auto channel=external_satellite&&satellite_norad?
        std::optional{datapump::matrix::SatelliteChannel::console(*satellite_norad)}:std::nullopt;
    const bool address_changed=p.external_satellite!=external_satellite||p.external_channel!=channel;
    if(!device||device->empty())console_if_dial=console_if_epoch=0;
    // While following Legacy the tuning callback carries the changing
    // physical dial. Do not restart the worker on every Doppler step.
    const bool if_changed=external_satellite?bool(p.console_if_dial)!=bool(console_if_dial):
                                            p.console_if_dial!=console_if_dial;
    // AF and IF can be carried by the exact same PCM device. A change in the
    // physical input must end the old history before starting its replacement.
    const bool route_changed=p.station_device!=device||address_changed||
                             if_changed||p.console_if_epoch!=console_if_epoch;
    if(!device)can_play=true;
    if(!route_changed&&p.station_can_play==can_play)return;
    p.station_can_play=can_play;
    p.station_device=std::move(device);
    p.console_if_dial=console_if_dial;
    p.console_if_epoch=console_if_epoch;
    p.external_satellite=external_satellite;
    p.external_channel=channel;
    if(address_changed&&!p.on_satellite)p.refresh_link_plan();
    ++p.revision;
    if(p.on_satellite||!p.selected||!p.live_selected())return;
    if(!route_changed) {
        // A change to the output source does not invalidate this input.
        // A cancelled half-duplex handoff must still resume its listener.
        if(!can_play) {
            if(p.queued_transmit) {
                p.queued_transmit.reset();
                p.queued_words.clear();
                p.live_start_pending=true;
                p.retry_live_at=Impl::ReplayClock::now();
            }
            if(p.transmit_worker)p.stop_playback();
        }
        return;
    }
    // Never carry playback queued on an old endpoint onto its replacement.
    ++p.audio_generation;
    p.queued_transmit.reset();
    p.queued_words.clear();
    if(p.transmit_worker)p.stop_playback();
    restart_live();
}
void Controller::set_station_gain(const std::string& gain) {
    // The bar remains live when Legacy owns the rig. Invalidate stale
    // forecasts without activating an idle Matrix receiver.
    if(impl_->closing||station_armed()||satellite_owns(Field::satellite_gain))return;
    if(impl_->satellites.select(Field::satellite_gain,gain)) {
        if(impl_->on_satellite)update_satellite(true);
        ++impl_->revision;
    }
}
void Controller::set_station_channels(std::string id) {
    auto& p=*impl_;
    if(station_armed()||(id!="left"&&id!="right"&&id!="stereo"))return;
    const auto channels=id=="left"?audio::ChannelMode::left_mono:
        id=="right"?audio::ChannelMode::right_mono:audio::ChannelMode::stereo;
    if(channels==p.station_channels)return;
    p.station_channels=channels;
    ++p.revision;
    if(!p.direct_usb()&&!p.borrowed_usb())restart_live();
}
void Controller::set_devices(const std::vector<audio::Device>& devices) {
    impl_->devices=devices;
    auto& state=impl_->fields[index(Field::matrix_device)];
    const auto selected=state.selected;
    state.options.clear();
    state.options.push_back({"","System default"});
    for(const auto& device:devices)state.options.push_back({device.id,device.description});
    const auto found=std::find_if(state.options.begin(),state.options.end(),[&](const auto& option){return option.id==selected;});
    if(found==state.options.end())state.options.push_back({selected,selected+" (unavailable)"});
}
void Controller::set_capture_observer(audio::CaptureMonitor observer) {
    impl_->capture_observer.set(std::move(observer));
}
void Controller::exchange(std::shared_ptr<satellite::ObservationExchange> models) {
    impl_->satellites.exchange(std::move(models));
}
void Controller::set_automatic_file_saving(bool enabled) {
    impl_->satellites.set_automatic_file_saving(enabled);
}
void Controller::set_satellite_clock(SatelliteClockEvidence* p) {
    impl_->satellites.set_satellite_clock(p);
}
void Controller::reset_satellite_capture() {
    // Legacy can be observing an active Matrix receiver. Its stream latched
    // the old UTC correction at acquisition. Start a new sample timeline
    // without clearing completed Matrix messages or disturbing scheduled TX.
    if(impl_->on_satellite&&impl_->live_listener&&!impl_->survey_listener&&!impl_->closing)
        impl_->reset_receive_display(Impl::ReceiveReset::clock);
}
bool Controller::clock_change_safe() const {
    const auto& p=*impl_;
    return !p.pass_replay_mode&&!station_armed()&&!p.messages.awaiting_completion()&&
        (!p.on_satellite||p.satellites.maintaining()||!p.satellites.channel());
}
void Controller::set_ft_intensive(bool enabled) {
    if(impl_->fields[index(Field::satellite_ft_intensive)].checked==enabled)return;
    impl_->satellites.set_ft_intensive(enabled);
    ++impl_->revision;
}
void Controller::predictions_page(bool shown) {
    auto& p=*impl_;
    if(p.managing_predictions==shown)return;
    p.managing_predictions=shown;
    // The file picker may outlive its page. Never let a late selection
    // replace orbits under a subsequent operating modem or new dialog.
    if(!shown&&p.satellite_open_id) {
        if(p.pending_file&&p.pending_file->id==p.satellite_open_id)p.pending_file.reset();
        std::erase_if(p.file_requests,[&](const auto& r){return r.id==p.satellite_open_id;});
        p.satellite_open_id=0;
    }
    p.satellites.predictions_page(shown);
    ++p.revision;
}
void Controller::survey_sources(satellite::SurveySources sources) {
    impl_->satellites.survey_sources(sources);
}
satellite::PredictionDraft Controller::prediction_draft() {
    return impl_->satellites.prediction_draft();
}
void Controller::prediction_receipt(std::string receipt) {
    impl_->fields[index(Field::satellite_feedback)].text=std::move(receipt);
    ++impl_->revision;
}
bool Controller::has_map_spots() const {return impl_->satellites.has_map_spots();}
void Controller::clear_map_spots() {
    impl_->satellites.clear_map_spots();
    ++impl_->revision;
}
bool Controller::satellite_owns(Field f) const {
    if(f==Field::satellite_queued_message)return false; // Read-only and scrollable.
    if(impl_->pass_replay_mode&&satellite_field(f)&&f!=Field::satellite_status&&
       f!=Field::satellite_utc&&f!=Field::satellite_history&&f!=Field::satellite_tx_plan)
        return true;
    if(impl_->satellite_no_hops()&&hop_control(f))return true;
    if(f==Field::satellite_ft_intensive||SatellitePanel::view_control(f))return false;
    if(impl_->satellites.pending()) {
        if(satellite_field(f))
            return f!=Field::satellite_speed&&f!=Field::satellite_status&&
                   f!=Field::satellite_history&&f!=Field::satellite_utc&&f!=Field::satellite_tx_plan&&
                   f!=Field::satellite_map_filter;
        if(f==Field::matrix_fec_channel||f==Field::matrix_message_text||f==Field::matrix_editor_mode)return true;
        if(impl_->scheduled_tx) {
            if((f>=Field::matrix_source&&f<=Field::matrix_helper_stray_limit)||
               (f>=Field::matrix_carrier_power&&f<=Field::matrix_aux_only)||
               (f>=Field::matrix_clock_accuracy&&f<=Field::matrix_audio_error))return true;
            switch(f) {
            case Field::matrix_security:case Field::matrix_volume:case Field::matrix_message_bits:
            case Field::matrix_quiet_slots:case Field::matrix_preamble_repeats:case Field::matrix_gpu:
            case Field::matrix_fhss_list:case Field::matrix_observer_ratio:return true;
            default:break;
            }
        }
    }
    return impl_->satellite_carrier&&satellite_link_field(f);
}
void Controller::satellite_page(bool shown) {
    auto& p=*impl_;
    if(p.on_satellite==shown)return;
    if(!shown)p.leave_saved_pass();
    p.on_satellite=shown;
    p.update_helper_fields();
    p.track_after_tx=shown&&transmitting();
    if(shown) {
        if(!p.track_after_tx)select(Field::satellite_operation,satellite_entry_operation);
    } else {
        p.disarm_recording();
        const bool passive=p.survey_selected()||p.satellites.maintaining();
        // A pending audio handoff must not outlive the rig that authorized it.
        if(p.queued_transmit) {
            p.queued_transmit.reset();p.queued_words.clear();
            p.live_start_pending=p.live_selected();
        }
        if(p.pass_launched)p.request_stop(false);
        p.before_pass_operation.clear();
        p.clear_pass();
        if(p.satellites.radio_transmission())p.stop_playback();
        p.satellites.stop();
        update_satellite(false);
        ++p.bitmap_revision;
        if(passive&&p.live_selected())restart_live();
    }
    ++p.revision;
}
bool Controller::finish_rotation() {
    if(!impl_->satellites.finish_rotation())return false;
    ++impl_->revision;
    return true;
}
bool Controller::satellite_drag(unsigned x,unsigned y,unsigned width,unsigned height,std::uint64_t rev,bool motion,bool expanded) {
    auto& p=*impl_;
    if(!p.selected||p.closing||!p.on_satellite||!p.satellites.drag(x,y,width,height,rev,motion,expanded))return false;
    ++p.revision;
    return true;
}
void Controller::satellite_click(unsigned x,unsigned y,unsigned width,unsigned height,std::uint64_t rev,bool right,bool expanded) {
    if(!impl_->selected||impl_->closing||transmitting()||impl_->satellites.pending())return;
    impl_->satellites.click(x,y,width,height,rev,right,expanded);
    update_satellite(true);
}
void Controller::dismiss_satellite_map() {
    impl_->satellites.dismiss_map();
    ++impl_->revision;
}
void Controller::dismiss_satellite_tools() {
    // Developer mode can change while another modem owns the window.
    if(impl_->fields[index(Field::satellite_relay_status)].visible||
       impl_->fields[index(Field::satellite_calibration_status)].visible) {
        impl_->satellites.activate(Command::satellite_show_pass);
        ++impl_->revision;
    }
}
void Controller::satellite_history(int position,bool dragging) {
    if(!impl_->selected||impl_->closing||!impl_->on_satellite)return;
    if(impl_->satellites.seek(position,dragging))++impl_->revision;
}
void Controller::update_satellite(bool visible) {
    auto& p=*impl_;
    if(p.closing||p.pass_replay_mode)return;
    if(p.transmit_worker)p.satellites.update_transmit_power(p.satellite_clock());
    if(!p.selected) {
        if(visible&&p.satellites.poll(p.satellite_clock(),true,false,false))++p.revision;
        return;
    }
    if(!transmitting()&&!p.suite_active()&&p.satellites.refresh_usb(p.direct_usb())) {
        ++p.audio_generation;
        // An already paired rig must never be silently replaced. A fresh
        // one-click request can still be waiting for its first discovery.
        if(p.scheduled_tx&&p.scheduled_tx->device)
            p.clear_pass("Scheduled TX cancelled · IC-7100 USB connection changed.");
        p.satellite_calibration={};
        restart_live();
    }
    const auto radius=p.satellite_carrier&&p.applied_link?
        std::optional<double>{p.applied_link->search.carrier_radius_hz}:std::nullopt;
    const auto word_seconds=radius&&p.live_listener&&p.running&&!p.survey_listener?
        p.applied_link->profile.max_word_samples()/p.applied_link->profile.iq_rate_hz():0.;
    // Keep the primary acquisition geometry fixed during tracking. Once a
    // calendar wins, bound the horizon hold by that calendar's quiet span.
    const auto* closing_profile=p.display_calendar<p.live_calendars.size()?
        &p.live_calendars[p.display_calendar].profile:p.applied_link?&p.applied_link->profile:nullptr;
    // Leave the same live listener running through the last scored quiet
    // opportunity even if Auto would switch relays at the horizon. A stalled
    // capture cannot monopolize tracking. This timer never scores silence.
    const bool completing=word_seconds>0&&closing_profile&&p.messages.awaiting_completion()&&
        p.messages.quiet_target()==datapump::matrix::satellite_quiet_slots&&
        (p.satellites.receiving_pass_tail(p.satellite_clock())||
         Impl::ReplayClock::now()-p.last_satellite_data<std::chrono::duration<double>(
            closing_profile->max_word_samples()/closing_profile->iq_rate_hz()*
            closing_profile->receive_quiet_span(datapump::matrix::satellite_quiet_slots)+3.));
    const bool was_maintaining=p.satellites.maintaining();
    p.satellites.retain_if_pep(p.automatic_satellite_calibration()&&p.satellite_calibration_current());
    if(p.satellites.poll(p.satellite_clock(),visible,p.live_selected()&&!p.suite_active(),transmitting(),
                         radius,word_seconds,radius?&p.applied_link->profile:nullptr,completing)) {
        ++p.revision;
        if(p.survey_listener||p.satellites.simulated_survey())++p.bitmap_revision;
    }
    // Cross the survey / Matrix boundary through the audio owner. A
    // survey must not score quiet slots or feed the Matrix message stream.
    // Explicit Listen, Beacon, Search and Maintain share one input. Only
    // automatic handoff between the Matrix scorer and a survey needs a
    // new worker. Explicit mode changes are handled by select/tune_scale.
    if(!p.survey_selected()&&was_maintaining!=p.satellites.maintaining()&&
       p.live_selected()&&!transmitting())restart_live();
    p.satellite_calibration_notice();
    if(p.satellites.pending()&&!p.satellites.live_transfer()) {
        if(p.satellites.ready()&&!p.pass_launched&&p.on_satellite&&!p.live_selected()) {
            p.pass_launched=true;
            activate(Command::matrix_start);
            if(!p.worker.joinable()&&!p.running) {
                p.clear_pass(p.fields[index(Field::matrix_status)].text);
                ++p.revision;
            }
        }
        return;
    }
    if(transmitting()||p.suite_active()||(p.running&&!p.live_listener))return;
    const auto tracked=p.satellites.tracking_channel();
    const auto desired=tracked?p.satellites.channel():std::nullopt;
    // Only a changed nominal channel or budget needs a replan. Repeated
    // physical Doppler steps must not rekey Matrix or restart reception.
    std::optional<Impl::SatelliteLink> request;
    if(desired) {
        const auto choice=[&](Field f) {
            const auto& id=p.fields[index(f)].selected;
            double value{};
            std::from_chars(id.data(),id.data()+id.size(),value); // Validated option IDs only.
            return value;
        };
        const auto power=ui::satellite_power_selection(p.fields[index(Field::satellite_power)].selected);
        if(!power)throw std::invalid_argument("Check satellite TX power");
        request=Impl::SatelliteLink{*tracked,*desired,p.fields[index(Field::satellite_gain)].selected,
            p.satellites.effective_watts().value_or(power->watts),choice(Field::satellite_margin),
            *power,p.fields[index(Field::satellite_rig)].selected=="auto",p.satellites.path_loss(),
            p.fields[index(Field::satellite_noise)].selected,p.fields[index(Field::satellite_courtesy)].selected,
            p.fields[index(Field::satellite_peer_gain)].selected,
            p.satellites.tracking_converter(),
            p.fields[index(Field::satellite_orbit)].selected=="geo"||
            p.fields[index(Field::satellite_shared_cn0)].selected=="auto"?std::optional<double>{}:
                choice(Field::satellite_shared_cn0),
            p.fields[index(Field::satellite_orbit)].selected=="geo"?0.:choice(Field::satellite_indoor_loss),
            p.satellites.tracking_interruption(),p.satellites.automatic_pass_profile(),
            p.satellites.tracking_fm_audio(),p.satellites.tracking_so131_narrow()};
    }
    if(request==p.satellite_attempt&&(!p.satellite_carrier||desired))return;
    // Preserve continuous live acquisition. A changing slant range still
    // changes the displayed margin, but cannot restart an in-progress RX
    // train every dB. New relays and explicit operator changes replan.
    const bool rx_available=!p.satellites.pending()||p.satellites.receiving_before_preflight();
    bool keep_receiver=false;
    if(request&&p.satellite_attempt&&p.live_selected()&&p.satellite_carrier==desired&&
       p.satellites.tracking_error().empty()&&p.satellite_attempt->loss&&
       (request->loss||(completing&&rx_available))) {
        auto changing=*p.satellite_attempt;changing.loss=request->loss;
        if(changing==*request)return;
        // During a ramp, Auto can change the RF command at
        // every quantized step. Refresh the complete power declaration,
        // calibration and readback without losing the accepted RX
        // train. Explicit configuration changes still restart acquisition.
        changing.watts=request->watts;
        if(!request->loss&&changing==*request)return; // Stay in RX through horizon loss.
        keep_receiver=changing==*request&&request->power.automatic()&&
            p.applied_link&&p.applied_link->profile.absolute_carrier_hz==desired&&
            p.live_listener&&p.running&&rx_available&&
            !p.link_apply_at&&!p.link_draft_changed;
    }
    // A switch to tracking can beat the normal 350 ms typing delay.
    // Commit a valid Console edit before borrowing its link controls.
    if(desired&&!p.satellite_carrier)apply_pending_link(true);
    p.satellite_attempt=request;
    if(!request&&!p.satellite_carrier) {
        p.before_satellite.reset();p.satellites.commit_link({});return;
    }
    auto next=p.accepted_link_settings;
    if(desired) {
        if(!p.satellite_carrier) {
            p.before_satellite=Impl::ConsoleSnapshot{next,p.fields[index(Field::matrix_radio_fsk)].text,
                p.fields[index(Field::matrix_radio_fsk_unit)].selected,{}};
            // A validated manual waveform need not meet Auto's reserve.
            // Remember only its borrowed controls, never an unaccepted draft.
            if(!p.applied_link&&!p.link_draft_changed&&!p.transmit_blocked()) {
                auto& manual=p.before_satellite->manual.emplace(Impl::ManualConsole{
                    p.effective_waveform,p.link_command_edited,{}});
                for(std::size_t i=0;i<p.fields.size();++i) {
                    const auto field=static_cast<Field>(i);
                    if(satellite_link_field(field))
                        manual.controls.push_back({field,p.fields[i].text,p.fields[i].selected});
                }
            }
        }
        next.transmit_power=launch_command::MatrixPower{request->watts,"w"};
        // No predicted path may still be an operator-pinned dial. Retain
        // manual control there, without publishing a fictitious link margin.
        if(request->loss) {
            next.path_loss_db=request->loss;next.noise_dbm_hz=-174.;
            next.baseband_oscillator=ic7100.baseband;
        } else {
            next.path_loss_db=p.before_satellite->link.path_loss_db;
            next.noise_dbm_hz=p.before_satellite->link.noise_dbm_hz;
            next.baseband_oscillator=p.direct_usb()?ic7100.baseband:p.before_satellite->link.baseband_oscillator;
        }
        next.reserve_db=request->margin;
        next.shift_hz=*desired-satellite_audio_hz(*desired);
        next.carrier=launch_command::MatrixCarrier{*desired};
        next.spread="hf-best";next.shift_oscillator=ic7100.shift;
        next.waveform="auto";next.carrier_motion=launch_command::MatrixCarrierMotion{};
        next.mfsk_message_words=0;
        next.doppler.reset();next.fhss.reset();next.fhss_list.reset();next.fhss_dwell.reset();
        next.fhss_lower.reset();next.fhss_upper.reset();
        next.receive_tuned_rf_error_hz.reset();next.if_frequency_hz.reset();next.if_oscillator.reset();
        if(request->converter) {
            if(const auto bounds=qo100_limits(request->converter->reference)) {
                next.receive_tuned_rf_error_hz=bounds->residual_hz;
                next.carrier_motion->slew_hz_per_second=bounds->slew_hz_s;
            }
        }
        next.wide_eme_capture.reset();next.wide_eme_coarse.reset();next.ordinary_eme_capture.reset();
    } else if(p.before_satellite) {
        // Restore tracking declarations. Keep the operator’s FEC and timing.
        const auto& saved=p.before_satellite->link;
        next.transmit_power=saved.transmit_power;next.path_loss_db=saved.path_loss_db;
        next.noise_dbm_hz=saved.noise_dbm_hz;next.baseband_oscillator=saved.baseband_oscillator;
        next.reserve_db=saved.reserve_db;
        next.shift_hz=saved.shift_hz;next.carrier=saved.carrier;next.spread=saved.spread;
        next.shift_oscillator=saved.shift_oscillator;next.waveform=saved.waveform;next.doppler=saved.doppler;
        next.carrier_motion=saved.carrier_motion;next.fhss=saved.fhss;next.fhss_list=saved.fhss_list;
        next.fhss_lower=saved.fhss_lower;next.fhss_upper=saved.fhss_upper;
        next.fhss_dwell=saved.fhss_dwell;next.receive_tuned_rf_error_hz=saved.receive_tuned_rf_error_hz;
        next.if_frequency_hz=saved.if_frequency_hz;next.if_oscillator=saved.if_oscillator;
        next.wide_eme_capture=saved.wide_eme_capture;next.wide_eme_coarse=saved.wide_eme_coarse;
        next.ordinary_eme_capture=saved.ordinary_eme_capture;
    }
    try {
        if(keep_receiver&&!request->shared_cn0) {
            // Loss-only motion already holds this receive waveform. A new
            // RF percentage must follow the same rule even if Auto would
            // now prefer a faster or slower waveform. Future messages use
            // their independently checked, complete-window pass plan.
            const bool pilots=p.track_console_pilots();
            p.fields[index(Field::matrix_radio_fsk)].text=launch_command::format_number(request->watts);
            p.fields[index(Field::matrix_radio_fsk_unit)].selected="w";
            if(pilots==p.track_console_pilots()) {
                p.fields[index(Field::matrix_link_loss)].text=launch_command::format_number(*request->loss);
                p.accepted_link_settings.transmit_power=next.transmit_power;
                p.accepted_link_settings.path_loss_db=next.path_loss_db;
                p.applied_fsk_watts=request->watts;
                if(!p.link_command_edited)
                    p.fields[index(Field::matrix_link_command)].text=
                        launch_command::format_matrix_link(p.accepted_link_settings);
                // Keep the old plan's reference C/N0 and margin together.
                // The footer adds the current physical C/N0 difference.
                p.refresh_link_plan();
                p.satellite_carrier=desired;p.satellite_attempt=request;
                p.satellites.commit_link(desired);
                ++p.revision;
                return;
            }
            keep_receiver=false;
        }
        if(!desired&&p.before_satellite&&p.before_satellite->manual) {
            const auto& manual=*p.before_satellite->manual;
            p.accepted_link_settings=next;
            p.explicit_hop_range=next.fhss_lower||next.fhss_upper;
            p.effective_waveform=manual.waveform;
            for(const auto& control:manual.controls) {
                auto& field=p.fields[index(control.field)];
                field.text=control.text;
                field.selected=control.selected;
            }
            p.link_command_edited=manual.command_edited;
            if(!p.link_command_edited)
                p.fields[index(Field::matrix_link_command)].text=launch_command::format_matrix_link(next);
            p.refresh_link_draft(Field::matrix_position_pool,false);
            restart_live();
        } else {
            const bool pilots=keep_receiver&&p.track_console_pilots();
            load_link_draft(next);
            apply_pending_link(true,keep_receiver&&pilots==p.track_console_pilots());
        }
        ++p.revision;
        if(p.link_apply_at||p.accepted_link_settings.shift_hz!=next.shift_hz||
           (desired&&(!p.applied_link||p.applied_link->profile.absolute_carrier_hz!=desired)))
            throw std::invalid_argument("Check the Console link budget and active waveform");
        p.satellite_carrier=desired;p.satellite_attempt=request;
        p.satellites.commit_link(desired);
    } catch(const std::exception& e) {
        p.satellites.commit_link({},std::string("Matrix link unchanged · ")+e.what());
        if(!desired)p.satellite_carrier.reset();
    }
    if(!desired&&p.before_satellite) {
        auto& text=p.fields[index(Field::matrix_radio_fsk)].text;
        auto& unit=p.fields[index(Field::matrix_radio_fsk_unit)].selected;
        const auto& saved=*p.before_satellite;
        if(text!=saved.power_text||unit!=saved.power_unit) {
            text=saved.power_text;unit=saved.power_unit;
            // Revalidate the exact draft with the normal Console rules.
            // An invalid edit must remain visible and unable to authorize TX.
            p.refresh_link_draft(Field::matrix_radio_fsk,false);
            apply_pending_link(true);
        }
        p.before_satellite.reset();
    }
}
void Controller::restore_pass_operation() {
    auto& p=*impl_;
    if(p.before_pass_operation.empty()||p.satellites.pending()||transmitting())return;
    auto prior=std::exchange(p.before_pass_operation,{});
    if(!p.selected||!p.on_satellite||p.closing)return;
    // Release and restart the same survey owners used by an operator edit.
    // Preserve the result across the operation change that clears the panel.
    auto outcome=p.satellites.notice();
    select(Field::satellite_operation,std::move(prior));
    if(!outcome.empty())p.satellites.error(std::move(outcome));
    update_satellite(true);
}
void Controller::poll_live_pass() {
    auto& p=*impl_;
    if(!p.scheduled_tx)return;
    // After the audio owner has received final authorization its native
    // heartbeat and UTC guards own playback. Before that, keep validating
    // the frozen station and the predictions while hardware opens unkeyed.
    if(p.transmit_worker&&(!p.scheduled_tx->launch_authorized||
       p.scheduled_tx->launch_authorized->load(std::memory_order_acquire)))return;
    const auto* pass=p.satellites.live_transfer();
    const double now=p.satellite_clock();
    const double previous=std::exchange(p.scheduled_tx->previous_tick,now);
    const auto station=virtual_radio::endpoint();
    const auto cancel=[&](TxStopReason code,std::string reason) {
        const auto message="Scheduled TX cancelled · "+reason;
        p.clear_pass(message,code);
        report_error(message);
    };
    if(!pass||!p.selected||p.closing||!p.on_satellite||!p.live_selected()||
       (p.scheduled_tx->device&&p.audio_device()!=*p.scheduled_tx->device)) {
        cancel(TxStopReason::station_changed,"station or audio connection changed.");return;
    }
    if(!std::isfinite(now)||now<previous-.5) {
        cancel(TxStopReason::clock_changed,"check the station clock.");return;
    }
    if(!p.scheduled_tx->device) {
        if(!p.direct_usb()||now>p.scheduled_tx->pair_until) {
            cancel(TxStopReason::pair_timeout,"IC-7100 USB pairing timed out. Check the radio and USB cable.");return;
        }
        if(p.satellites.usb()&&*p.satellites.usb())p.scheduled_tx->device=p.audio_device();
    }
    const bool preparing=now<pass->start_utc;
    if(preparing&&now<pass->start_utc-scheduled_preparation_seconds(bool(station)))return;
    // Virtual acceleration and a host-directed jump can advance UTC much
    // faster than this GUI poll interval. The pass opening and expiry checks
    // still use the original approved UTC window. Preserve the
    // wall-clock polling guard for physical radios.
    if(!preparing&&scheduled_poll_interval_missed(bool(station),now,previous)) {
        cancel(TxStopReason::missed_opening,"missed the pass opening.");return;
    }
    // A timely opening can use the original launch allowance for hardware
    // setup and capture shutdown. Never catch up a missed opening on resume.
    if(!preparing&&!p.scheduled_tx->opening_seen&&now-pass->start_utc>5.) {
        cancel(TxStopReason::missed_opening,"missed the pass opening.");return;
    }
    if(!preparing)p.scheduled_tx->opening_seen=true;
    if(now>pass->start_utc+(pass->latest_end_utc-pass->end_utc)) {
        if(p.automatic_satellite_calibration()&&!p.satellite_calibration_current()) {
            p.scheduled_tx->waiting_for=TxWait::pep;
            cancel(TxStopReason::preflight_failed,"radio PEP unconfirmed. Check Apply + PEP.");
        } else {
            auto& stage=p.scheduled_tx->waiting_for;
            if(p.queued_transmit)stage=TxWait::capture_shutdown;
            else if(!p.scheduled_tx->device)stage=TxWait::pairing;
            else if(stage==TxWait::none)stage=TxWait::preparation;
            cancel(TxStopReason::launch_expired,"launch window expired waiting for "+
                std::string(tx_wait_label(stage))+".");
        }
        return;
    }
    if(p.queued_transmit||!p.scheduled_tx->device)return;
    if(!p.satellites.live_transfer_valid(now,false,preparing)||p.satellite_carrier!=p.satellites.channel()||
       !p.satellite_carrier||!p.satellites.tracking_error().empty()) {
        cancel(TxStopReason::tracking_changed,"pass geometry or tracking changed. Check Pass and radio.");return;
    }
    if(p.transmit_blocked()) {
        cancel(TxStopReason::link_blocked,"Matrix link is not ready.");return;
    }
    if(p.transmit_worker) {
        if(preparing)return;
        // The output is already open. Publish permission only after a
        // fresh opening-time geometry and prediction check. The worker
        // still verifies the actual split, power and USB drive before PTT.
        if(!p.satellites.live_transfer_valid(now,true)) {
            cancel(TxStopReason::predictions_changed,"predictions changed during preflight. Recheck the pass.");return;
        }
        if(p.tx_log)p.tx_log->authorized_utc=p.satellite_clock();
        p.scheduled_tx->launch_authorized->store(true,std::memory_order_release);
        return;
    }
    // This runs both before and after half-duplex capture shutdown. A
    // Doppler step can be in flight here. begin_transmit serializes and
    // verifies the latest split before handing off to playback.
    auto& wait=p.scheduled_tx->waiting_for;
    if(p.tx_quiet_wait(Impl::ReplayClock::now()))wait=TxWait::quiet;
    else if(p.worker.joinable()&&(!p.running||p.worker.get_stop_token().stop_requested()))wait=TxWait::receiver_shutdown;
    else if(p.duplex_selected()&&!listening())wait=TxWait::duplex_capture;
    else if(p.automatic_satellite_calibration()&&!p.satellite_calibration_current())wait=TxWait::pep;
    else if(!p.satellites.transmit_configured(p.applied_fsk_watts.value_or(0)))wait=TxWait::channel_power;
    else if(!p.satellites.transmit_ready(p.applied_fsk_watts.value_or(0)))wait=TxWait::split_drive;
    else wait={};
    if(wait!=TxWait::none)return;
    if(!p.satellites.live_transfer_valid(now,true,preparing)) {
        cancel(TxStopReason::predictions_changed,"predictions changed during preflight. Recheck the pass.");return;
    }
    p.fields[index(Field::matrix_status)].text.clear();
    activate_impl(Command::matrix_transmit,true);
    if(!p.transmit_worker&&!p.queued_transmit) {
        auto error=p.fields[index(Field::matrix_status)].text;
        cancel(TxStopReason::preflight_failed,error.empty()?"live transmitter unavailable.":std::move(error));
    }
}
void Controller::poll(bool satellite_visible) {
    if(impl_->suspended)satellite_visible=false;
    update_satellite(satellite_visible);
    poll_live_pass();
    std::unique_lock lock(impl_->mutex);
    auto& recording_control=impl_->fields[index(Field::matrix_record_pass)];
    if(impl_->tx_log_written.exchange(false,std::memory_order_acquire)) {
        impl_->tx_writer.join();
        impl_->satellites.tx_log_notice(std::move(impl_->tx_log_status));
        ++impl_->revision;
    }
    auto& log_tx=impl_->fields[index(Field::matrix_record_tx)];
    log_tx.enabled=impl_->may_log_tx();
    if(!log_tx.enabled)log_tx.checked=false;
    recording_control.enabled=impl_->on_satellite&&impl_->live_selected()&&!impl_->private_ready()&&!impl_->pass_replay_mode;
    if(!recording_control.enabled)impl_->disarm_recording();
    for(auto it=impl_->retiring_recordings.begin();it!=impl_->retiring_recordings.end();) {
        if(!it->second->finished()) {++it;continue;}
        if(it->first==impl_->recording_status_owner)
            impl_->pending_recording_status=std::pair{it->first,it->second->status()};
        it=impl_->retiring_recordings.erase(it);
    }
    if(impl_->receive_recording) {
        const auto status=impl_->receive_recording->status();
        if(!status.empty())impl_->pending_recording_status=std::pair{impl_->recording_id,status};
    }
    if(impl_->pending_recording_status) {
        auto [id,status]=std::move(*impl_->pending_recording_status);
        impl_->pending_recording_status.reset();
        if(id==impl_->recording_status_owner) {
            if(status.starts_with("Pass recording saved")||status.starts_with("Pass recording failed")||
               status.starts_with("Pass recording unavailable")) {
                if(id==impl_->recording_id&&impl_->receive_recording)impl_->receive_recording->request(false);
                if(!impl_->recording_requested)recording_control.checked=false;
            }
            auto& current=impl_->fields[index(Field::matrix_recording_status)].text;
            if(current!=status) {current=std::move(status);++impl_->revision;}
        }
    }
    if(std::exchange(impl_->pending_receive_overflow,false))impl_->receive_overflow=true;
    if(impl_->preset_reset_at&&Impl::ReplayClock::now()>=*impl_->preset_reset_at) {
        impl_->preset_reset_at.reset();
        impl_->fields[index(Field::matrix_link_preset)].selected="select";
        ++impl_->revision;
    }
    if(impl_->pending_operation_workspace) {
        impl_->operation_workspace=std::move(*impl_->pending_operation_workspace);
        impl_->pending_operation_workspace.reset();
        ++impl_->revision;
    }
    impl_->observe_data_start();
    const auto publish_suite_field=[&](Field field,std::optional<std::string>& pending) {
        if(!pending)return;
        auto& text=impl_->fields[index(field)].text;
        if(text!=*pending) {
            text=std::move(*pending);
            ++impl_->revision;
        }
        pending.reset();
    };
    if(!impl_->suite_cancelling||!impl_->running)
        publish_suite_field(Field::matrix_suite_status,impl_->pending_suite_status);
    publish_suite_field(Field::matrix_suite_results,impl_->pending_suite_results);
    if(impl_->follow_after&&Impl::ReplayClock::now()>=*impl_->follow_after)impl_->move_history(0);
    if(impl_->pending_preview) {
        impl_->waterfall.set_transmit_preview(std::move(impl_->pending_preview));
        ++impl_->bitmap_revision;
        ++impl_->revision;
    }
    if(impl_->pending_radio_report) {
        impl_->fields[index(Field::matrix_radio_readout)].text=
            std::string(impl_->pending_radio_report->courtesy?"Full drive before satellite courtesy\n":"")+radio_report_text(
            impl_->pending_radio_report->power,impl_->pending_radio_report->report);
        impl_->pending_radio_report.reset();
        ++impl_->revision;
    }
    if(impl_->live_ready_event) {
        impl_->live_ready_event=false;
        if(impl_->live_listener&&impl_->running) {
            impl_->live_ready=true;
            if(Impl::ReplayClock::now()>=impl_->notice_until)
                impl_->fields[index(Field::matrix_status)].text="Receiving live audio";
            ++impl_->revision;
        }
    }
    if(!impl_->pending_capture.empty()) {
        for(auto& row:impl_->pending_capture) {
            impl_->captured_through=row.first_sample+row.sample_count;
            if(row.auxiliary)impl_->messages.accept_auxiliary(*row.auxiliary,impl_->signals(),impl_->signal_detail(),
                impl_->receive_generation,impl_->waterfall.iq_rate());
            impl_->waterfall.push_live(std::move(row));
        }
        impl_->pending_capture.clear();
        ++impl_->bitmap_revision;
        ++impl_->revision;
    }
    if(!impl_->pending_transmit.empty()) {
        for(auto& row:impl_->pending_transmit)impl_->transmit_waterfall.push_live(std::move(row));
        impl_->pending_transmit.clear();
        ++impl_->bitmap_revision;
        ++impl_->revision;
    }
    if(!impl_->pending_transmit_tones.empty()) {
        for(auto& tone:impl_->pending_transmit_tones) {
            if(impl_->transmit_tones.size()==impl_->transmit_tone_limit)impl_->transmit_tones.pop_front();
            impl_->transmit_tones.push_back(std::make_shared<const datapump::matrix::ScopeTone>(std::move(tone)));
        }
        impl_->pending_transmit_tones.clear();
        ++impl_->bitmap_revision;
        ++impl_->revision;
    }
    // Show the generated TX trace until measured channel output arrives.
    // The running simulation and the paced replay share immutable captures,
    // but disclose them at their respective capture cursors.
    const bool simulation_interrupted=impl_->simulation_run&&!impl_->preview_run&&!impl_->discard_receive_output&&
        !impl_->terminal_status.empty()&&impl_->terminal_status!="Matrix operation completed";
    if(impl_->simulation_run&&(impl_->running||simulation_interrupted)&&!impl_->discard_receive_output&&!impl_->replay_captures.empty()) {
        const auto& last=*impl_->replay_captures.back();
        const auto through=last.first_sample+last.sample_count;
        if(impl_->simulation_output_active) {
            impl_->simulation_output_active=false;
            auto& scope=impl_->fields[index(Field::matrix_scope_view)];
            scope.selected=impl_->receive_scope_view;
            scope.enabled=true;
            impl_->move_history(0);
        }
        if(impl_->display_captures(through)) {
            impl_->waterfall.set_replay_position(through);
            ++impl_->bitmap_revision;
            ++impl_->revision;
        }
    }
    if(!impl_->pending.older.empty()) {
        // Pending projections follow the previously consumed full receipts.
        // Keep both in receiver order even when a GUI poll arrives late.
        if(impl_->simulation_run)while(!impl_->computed_receipts.empty())impl_->retire_plot();
        for(const auto& [decision,gaps]:impl_->pending.older) {
            if(impl_->simulation_run)impl_->remember_older(decision);
            else if(gaps>impl_->processing.input_gaps) {
                impl_->messages.gap(impl_->signals(),impl_->signal_detail());
                impl_->processing.input_gaps=gaps;
            }
            impl_->accept_older(decision);
        }
        ++impl_->revision;
    }
    for(auto& update:impl_->pending.updates) {
        if(impl_->live_listener)impl_->live_capture_queue_load=update.live_capture_queue_load;
        if(update.tuning)impl_->simulation_tuning=std::move(update.tuning);
        if(update.input_frames_total) {
            impl_->simulated_frames=update.input_frames_processed;
            impl_->simulation_total_frames=update.input_frames_total;
        }
        if(const auto& model=update.oscillators;model&&model->observed_samples) {
            const auto normalized=[](double value) {return value==0.?0.:value;};
            std::ostringstream report;
            report<<impl_->applied_simulation_description<<std::setprecision(5)
                  <<(model->carrier_ranges_are_bounds?"\nSimulated carrier bounds ":"\nObserved carrier center ")
                  <<normalized(model->minimum_carrier_hz)<<" to "
                  <<normalized(model->maximum_carrier_hz)<<" Hz"
                  <<" · RF "<<(model->carrier_ranges_are_bounds?"bounds ":"")
                  <<normalized(model->minimum_rf_hz)<<" to "<<normalized(model->maximum_rf_hz)<<" Hz"
                  <<" · Clock "<<normalized(model->minimum_clock_ppm)<<" to "<<normalized(model->maximum_clock_ppm)<<" ppm";
            if(model->fhss_retunes)
                report<<" · "<<model->fhss_retunes<<" RF retunes · randomized TX/RX phase";
            if(model->carrier_slew_hz_per_second)
                report<<(model->carrier_ranges_are_bounds?"\nSimulated carrier slew bounds ":"\nSimulated carrier slew ")
                      <<normalized(model->minimum_carrier_slew_hz_per_second)<<" to "
                      <<normalized(model->maximum_carrier_slew_hz_per_second)<<" Hz/s";
            if(const auto& restart=model->radio_restart;restart&&restart->rf_before_hz&&restart->rf_after_hz)
                report<<"\nRF offset at interruption "<<*restart->rf_before_hz<<" Hz · at return "
                      <<*restart->rf_after_hz<<" Hz";
            impl_->fields[index(Field::matrix_simulation_applied)].text=report.str();
            ++impl_->revision;
        }
        if(!impl_->simulation_run&&update.processing.input_gaps>impl_->processing.input_gaps)
            impl_->messages.gap(impl_->signals(),impl_->signal_detail());
        // The first simulation update can contain only expected capture length.
        // Keep the active policy and activity unit from the operation start.
        if(!update.processing.received&&update.processing.elapsed_seconds==0.) {
            update.processing.compute=impl_->processing.compute;
            update.processing.rolling_projection=impl_->processing.rolling_projection;
        }
        impl_->processing=update.processing;
        // The bank reports the primary acquisition search again as soon as
        // the winning calendar closes or loses its lock.
        const auto current_calendar=update.receive_calendar.value_or(0);
        if(current_calendar<impl_->live_calendars.size()&&current_calendar!=impl_->display_calendar) {
            impl_->display_calendar=current_calendar;
            const auto& calendar=impl_->live_calendars[impl_->display_calendar];
            impl_->waterfall.configure_profile(calendar.profile,
                double(calendar.search.carrier_radius_hz)+calendar.search.wide_offset_guard_hz);
        }
        if(impl_->simulation_run)
            impl_->computed_search_observation=update.processing.acquisition_observation;
        else {
            impl_->waterfall.set_search_observation(update.processing.acquisition_observation);
            ++impl_->bitmap_revision;
        }
        for(auto& receipt:update.receipts) {
            if(impl_->on_satellite&&impl_->live_listener&&!impl_->survey_listener&&
               receipt.decision==datapump::matrix::Decision::data&&!receipt.missing_suffix_samples) {
                impl_->last_satellite_data=Impl::ReplayClock::now();
                if(update.capture_tuning_generation)
                    impl_->satellites.matrix_data(impl_->satellite_clock(),*update.capture_tuning_generation);
            }
            auto immutable=std::make_shared<const datapump::matrix::Receipt>(std::move(receipt));
            if(impl_->simulation_run) {
                if(impl_->computed_receipts.size()==plot_receipt_limit)impl_->retire_plot();
                impl_->computed_receipts.push_back(immutable);
            }
            impl_->waterfall.push(immutable);
            impl_->accept_receipt(immutable);
            ++impl_->bitmap_revision;
        }
    }
    impl_->pending.clear();
    const auto activity_revision=impl_->assignment_activity.revision();
    const auto& processing=impl_->processing;
    const auto counts=processing.rolling_projection&&!processing.simulation_work?
        rolling_cell_counts(processing):processing_job_counts(processing);
    impl_->assignment_activity.update(counts,Impl::ReplayClock::now());
    if(impl_->assignment_activity.revision()!=activity_revision)++impl_->revision;
    const auto suite_activity_revision=impl_->suite_assignment_activity.revision();
    impl_->suite_assignment_activity.update(impl_->suite_work_total,Impl::ReplayClock::now());
    if(impl_->suite_assignment_activity.revision()!=suite_activity_revision)++impl_->revision;
    const auto restore_receive_view=[&] {
        auto& scope_view=impl_->fields[index(Field::matrix_scope_view)];
        scope_view.selected=impl_->receive_scope_view;
        scope_view.enabled=true;
        impl_->move_history(0);
        ++impl_->bitmap_revision;
    };
    const bool playback_finished=impl_->pending_playback.has_value();
    if(playback_finished) {
        const bool was_scheduled=impl_->scheduled_tx.has_value();
        const auto completed_station=was_scheduled?impl_->scheduled_tx->station:nullptr;
        const auto completed_pass_end=was_scheduled?impl_->satellites.live_pass_end():std::nullopt;
        auto result=std::move(*impl_->pending_playback);
        const bool waveform_played=result.waveform_complete;
        // A drained PCM stream alone cannot establish a safe return to RX.
        // Preserve that fault even if the operator cancelled during cleanup.
        auto fault=impl_->satellites.end_transmit(impl_->tx_log?&impl_->tx_log->observation:nullptr);
        impl_->finish_tx_log(&result,!fault.empty());
        impl_->scheduled_profile.reset();
        if(!fault.empty()) {
            if(!result.error.empty())result.error+=" · ";
            result.error+=fault;
        }
        if(result.cancelled||!result.error.empty()) {
            impl_->transmit_waterfall.interrupt();
            ++impl_->bitmap_revision;
        }
        impl_->pending_playback.reset();
        impl_->transmit_worker=false;
        if(impl_->scheduled_tx) {
            const bool cancelled=result.cancelled||impl_->scheduled_tx->cancel_requested;
            const bool played=waveform_played;
            const auto* leg=impl_->satellites.live_transfer();
            virtual_radio::record(impl_->scheduled_tx->station,
                {.modem=virtual_radio::Modem::matrix_satellite,
                 .outcome=played?virtual_radio::Outcome::played:cancelled?virtual_radio::Outcome::cancelled:
                     virtual_radio::Outcome::tx_failed,.bits=impl_->scheduled_tx->bits,.backend=virtual_radio::Backend::cpu,
                 .norad=leg?unsigned(satellite::catalog()[leg->index].norad):0u});
            const bool paired=impl_->satellites.paired_next();
            if(played&&!cancelled&&paired&&impl_->satellites.advance_ao7(impl_->satellite_clock())) {
                // Only an explicitly queued pair can reach this transition.
                // B gets a fresh launch check and its own UTC addresses.
                impl_->scheduled_tx->opening_seen=false;
                impl_->scheduled_tx->waiting_for={};
                if(impl_->scheduled_tx->launch_authorized)
                    impl_->scheduled_tx->launch_authorized->store(false,std::memory_order_release);
                impl_->satellite_attempt.reset();
            } else {
                if(played&&!paired)impl_->consume_scheduled_draft();
                auto receipt=!result.error.empty()?(played?"Scheduled TX played · station fault · ":"Scheduled TX failed · ")+result.error:
                    !played&&cancelled?"Scheduled TX cancelled.":paired?"AO-7 A played · B cancelled.":
                    "Scheduled TX playback complete · delivery unconfirmed.";
                if(!impl_->scheduled_data_receipt.empty())receipt+=" · "+impl_->scheduled_data_receipt;
                impl_->clear_pass(std::move(receipt));
            }
        } else if(waveform_played&&impl_->pending_playback_has_text) {
            impl_->consume_scheduled_draft();
        }
        if(!was_scheduled&&impl_->pending_virtual_send&&impl_->pending_virtual_endpoint) {
            namespace vr=datapump::virtual_radio;
            const auto outcome=waveform_played?vr::Outcome::played:
                result.cancelled?vr::Outcome::cancelled:vr::Outcome::tx_failed;
            vr::record(impl_->pending_virtual_endpoint,{vr::Modem::matrix,outcome,
                impl_->pending_playback_bits,vr::Backend::cpu});
        }
        const bool was_noise=std::exchange(impl_->noise_worker,false);
        impl_->transmit_console_link.reset();
        impl_->transmit_fhss_key.reset();
        impl_->transmit_fhss_schedule.reset();
        impl_->transmit_fhss_words.clear();
        restore_receive_view();
        const auto now=Impl::ReplayClock::now();
        // A failed open never put DATA on the air. A partially sent message
        // still needs silence, regardless of whether its playback completed.
        if(!was_noise&&((!result.cancelled&&result.error.empty())||impl_->transmit_frames.load())) {
            impl_->quiet_station=completed_station;
            impl_->quiet_virtual=bool(completed_station);
            impl_->quiet_epoch=completed_station?completed_station->epoch():0;
            impl_->transmit_quiet.start(now,impl_->transmit_quiet_duration,
                completed_station?completed_station->utc():impl_->satellite_clock(),
                bool(completed_station),completed_pass_end);
            impl_->quiet_cancel_at=now+Impl::quiet_cancel_lockout;
        }
        if(impl_->live_selected()) {
            auto& status=impl_->fields[index(Field::matrix_status)].text;
            if(!result.error.empty()) {
                status=waveform_played?"Transmission played · station fault: "+result.error:
                    (was_noise?"Noise failed: ":"Transmission failed: ")+result.error;
                impl_->notice_until=now+std::chrono::seconds(5);
            } else if(!impl_->duplex_selected()||impl_->running) {
                const bool cancelled=result.cancelled&&!waveform_played;
                status=cancelled?(was_noise?"Noise stopped":"Transmission cancelled"):"Transmission completed";
                impl_->notice_until=now+std::chrono::seconds(cancelled?2:1);
            }
        }
        impl_->pending_playback_has_text=false;
        impl_->pending_virtual_send=false;
        impl_->pending_playback_text.clear();
        impl_->pending_playback_bits=0;
        impl_->pending_virtual_endpoint.reset();
        ++impl_->revision;
    }
    if(!impl_->terminal_status.empty()) {
        const auto terminal=std::move(impl_->terminal_status);
        impl_->finish_virtual_rx_evidence(terminal);
        if(impl_->survey_listener&&terminal!="Cancelled") {
            impl_->satellites.error("Satellite input · "+terminal);
            if(impl_->selected&&impl_->live_selected()&&!impl_->closing) {
                impl_->live_start_pending=true;
                impl_->retry_live_at=Impl::ReplayClock::now()+std::chrono::seconds(5);
            }
        }
        if(simulation_interrupted) {
            impl_->waterfall.interrupt();
            impl_->transmit_waterfall.interrupt();
            ++impl_->bitmap_revision;
        }
        if(impl_->simulation_run&&!impl_->discard_receive_output&&terminal=="Matrix operation completed")
            impl_->last_simulation_seconds=std::chrono::duration<double>(Impl::ReplayClock::now()-impl_->operation_started).count();
        if(std::exchange(impl_->simulation_output_active,false))restore_receive_view();
        if(impl_->discard_receive_output) {
            impl_->simulation_run=false;
            impl_->preview_run=false;
        } else if(impl_->preview_run&&terminal.starts_with("Expected TX preview generated")) {
            impl_->fields[index(Field::matrix_status)].text=terminal;
            impl_->preview_run=false;
        } else if(impl_->preview_run) {
            impl_->fields[index(Field::matrix_status)].text="TX preview failed: "+terminal;
            impl_->preview_run=false;
        } else if(impl_->simulation_run&&terminal=="Matrix operation completed") {
            if(impl_->replay_full) {
                impl_->fields[index(Field::matrix_status)].text="Simulation completed · replay storage full";
            } else {
                impl_->summarize_simulation();
                impl_->fields[index(Field::matrix_status)].text="Simulation completed without scored receiver receipts";
                impl_->prepare_playback();
            }
        } else if(impl_->simulation_run&&terminal=="Cancelled")
            impl_->fields[index(Field::matrix_status)].text="Simulation cancelled; message completion not inferred";
        else if(impl_->simulation_run)
            impl_->fields[index(Field::matrix_status)].text="Simulation failed: "+terminal;
        else if(impl_->pass_replay_mode) {
            // All accepted samples, including any real pass-end event,
            // have been drained. EOF alone leaves an unconfirmed prefix.
            const bool partial=impl_->messages.end_replay(impl_->signals(),impl_->signal_detail(),
                                                           impl_->receive_generation);
            impl_->open_message_ordinal.reset();
            impl_->fields[index(Field::matrix_status)].text=terminal=="Matrix operation completed"?
                (partial?"Recorded pass ended with possibly partial DATA · replay only":
                 impl_->pass_end_completed_messages?"Message complete at recorded pass end · replay only":
                 impl_->completed_messages?"Recorded pass ended after scored message completion · replay only":
                 "Recorded pass ended without scored message completion · replay only"):
                terminal=="Cancelled"?"Recorded pass replay cancelled · replay only":
                "Recorded pass replay failed · "+terminal;
        } else if(terminal=="Matrix operation completed")
            impl_->fields[index(Field::matrix_status)].text=impl_->pass_end_completed_messages?
                "Capture ended after message completion at satellite pass end":
                impl_->completed_messages?
                "Capture ended after scored Matrix message completion":"Capture ended without Matrix message completion";
        else if(terminal=="Cancelled")
            impl_->fields[index(Field::matrix_status)].text="Capture cancelled; message completion not inferred";
        else
            impl_->fields[index(Field::matrix_status)].text="Capture ended without completion: "+terminal;
        if(impl_->pass_launched) {
            const auto& result=impl_->simulation_outcome;
            impl_->clear_pass("Recorded pass · "+(terminal=="Matrix operation completed"&&!result.empty()?
                result:impl_->fields[index(Field::matrix_status)].text));
        }
        impl_->terminal_status.clear();
        impl_->release_expectations();
        impl_->operation_console_link.reset();
        if(impl_->simulation_run&&impl_->computed_receipts.empty()&&!impl_->replay_playing) {
            impl_->waterfall.set_search_observation(impl_->computed_search_observation);
            ++impl_->bitmap_revision;
        }
        ++impl_->revision;
    }
    if(impl_->running&&impl_->live_ready&&!impl_->queued_transmit&&
       Impl::ReplayClock::now()>=impl_->notice_until) {
        const auto rate=impl_->waterfall.iq_rate();
        // The receiver may see samples before the waterfall publishes a full row.
        const auto captured=std::max(impl_->captured_through,impl_->processing.received);
        std::ostringstream progress;
        progress<<(impl_->pass_replay_mode?"Recorded pass replay · ":live_status_prefix)
            <<static_cast<std::uint64_t>(impl_->processing.scored_through/rate)
            <<"s/"<<static_cast<std::uint64_t>(captured/rate)<<"s scored";
        const auto now=Impl::ReplayClock::now();
        if(impl_->tx_quiet_wait(now))
            progress<<" - TX quiet "<<std::chrono::ceil<std::chrono::seconds>(
                std::chrono::duration<double>(impl_->tx_quiet_remaining(now))).count()<<"s";
        auto& status=impl_->fields[index(Field::matrix_status)].text;
        const auto text=impl_->survey_listener?std::string("Passive satellite survey · Matrix decoding paused"):progress.str();
        if(status!=text){status=text;++impl_->revision;}
    }
    if(impl_->replay_playing)impl_->advance_playback();
    const auto quiet_cancel_delay=impl_->quiet_cancel_delay(Impl::ReplayClock::now());
    if(std::exchange(impl_->shown_quiet_cancel_delay,quiet_cancel_delay)!=quiet_cancel_delay)
        ++impl_->revision;
    impl_->refresh_processing();
    impl_->refresh_transmit_fhss();
    impl_->refresh_operation_status();
    impl_->refresh_header_status(Impl::ReplayClock::now());
    if(impl_->refresh_decision())++impl_->revision;
    const bool worker_finished=!impl_->running.load();
    lock.unlock();
    if(playback_finished) {
        if(impl_->playback.joinable())impl_->playback.join();
        if(std::exchange(impl_->restart_after_playback,false)||!impl_->duplex_selected())
            restart_live();
    }
    restore_pass_operation();
    // A Console transmission owns its dials and audio through the last
    // sample. Apply the Satellite entry default once the output releases.
    if(impl_->track_after_tx&&!transmitting()&&!impl_->closing) {
        impl_->track_after_tx=false;
        if(impl_->on_satellite)select(Field::satellite_operation,satellite_entry_operation);
    }
    if(impl_->preparing_file) {
        try { impl_->advance_file_preparation(); }
        catch(const std::exception& error) {
            impl_->remove_file();
            report_error(error.what());
        }
    }
    if(impl_->messages.advance_file_check(impl_->signals(),impl_->signal_detail()))++impl_->revision;
    apply_pending_link();
    if(impl_->selected&&impl_->live_selected()&&!impl_->closing&&!station_armed()&&
       impl_->refresh_manual_calibration())restart_live();
    if(worker_finished)impl_->channel_restart_at.reset();
    else if(impl_->channel_restart_at&&Impl::ReplayClock::now()>=*impl_->channel_restart_at)restart_live();
    impl_->refresh_link_feedback();
    if(worker_finished) {
        if(impl_->worker.joinable())impl_->worker.join();
        // All queued capture rows are committed now. Both a requested
        // stop and a device failure interrupt a continuous listener.
        if(impl_->live_listener) {
            if(impl_->on_satellite&&!impl_->survey_listener&&!impl_->discard_receive_output) {
                impl_->messages.reset_pending(impl_->signals(),impl_->signal_detail());
                impl_->open_message_ordinal.reset();
                ++impl_->revision;
            }
            impl_->waterfall.interrupt();
            ++impl_->bitmap_revision;
        }
        impl_->live_listener=false;
        impl_->survey_listener=false;
        impl_->live_ready=false;
        if(std::exchange(impl_->suite_running,false)) {
            impl_->suite_cancelling=false;
            if(impl_->selected&&impl_->live_selected()&&!impl_->closing) {
                impl_->preserve_history_next_start=true;
                impl_->live_start_pending=true;
                impl_->retry_live_at=Impl::ReplayClock::now();
            }
            ++impl_->revision;
        }
        if(const auto request=std::exchange(impl_->requested_suite,std::nullopt)) {
            impl_->start_suite(*request);
            return;
        }
        if(impl_->queued_transmit) {
            const auto transmission=*impl_->queued_transmit;
            impl_->queued_transmit.reset();
            impl_->preserve_history_next_start=true;
            if(impl_->scheduled_tx)poll_live_pass();
            else activate(transmission);
            if(!impl_->transmit_worker&&impl_->selected&&impl_->live_selected()) {
                impl_->live_start_pending=true;
                impl_->retry_live_at=std::chrono::steady_clock::now()+std::chrono::seconds(2);
            }
        } else if(impl_->stop_for_restart&&impl_->selected&&impl_->live_selected()) {
            impl_->stop_for_restart=false;
            impl_->live_start_pending=true;
            impl_->retry_live_at=std::chrono::steady_clock::now();
        }
        if(impl_->live_start_pending&&impl_->selected&&impl_->live_selected()&&!impl_->pass_replay_mode&&
           (!impl_->transmit_worker||impl_->duplex_selected())&&
           std::chrono::steady_clock::now()>=impl_->retry_live_at) {
            impl_->live_start_pending=false;
            activate(Command::matrix_start);
        }
    }
    if(impl_->pass_replay_mode&&!impl_->running&&!impl_->worker.joinable())
        start_saved_pass();
}
void Controller::start_saved_pass() {
    auto& p=*impl_;
    if(!p.pass_replay_mode||p.running||p.worker.joinable()||
       p.closing||!p.selected||!p.on_satellite||station_armed())return;
    const auto generation=p.pass_replay_generation.load(std::memory_order_relaxed);
    std::shared_ptr<SavedPass> saved;
    {
        std::lock_guard lock(p.mutex);
        if(p.prepared_pass_replay) {
            if(p.prepared_pass_replay->first==generation)saved=std::move(p.prepared_pass_replay->second);
            p.prepared_pass_replay.reset();
            p.pass_replay_prepared=false;
        }
    }
    if(!saved) {
        if(!p.pending_pass_replay)return;
        const auto path=std::exchange(p.pending_pass_replay,std::nullopt);
        p.running=true;
        // Shutdown has joined the old listener. Errors from this point
        // belong to the new recording (including manifest/open failures).
        p.discard_receive_output=false;
        p.live_listener=p.survey_listener=p.live_start_pending=p.stop_for_restart=false;
        p.live_ready=false;
        p.terminal_status.clear();
        p.simulation_run=p.preview_run=false;
        p.fields[index(Field::matrix_status)].text="Opening recorded public Matrix pass · replay only";
        try {
            p.worker=datapump::execution::Task([state=impl_.get(),path=*path,generation](std::stop_token stop) {
                std::shared_ptr<SavedPass> prepared;
                std::string failure;
                try {prepared=std::make_shared<SavedPass>(saved_public_pass(path));}
                catch(const std::filesystem::filesystem_error&) {failure="Cannot open recorded Matrix pass files";}
                catch(const std::exception& error) {failure=error.what();}
                std::lock_guard lock(state->mutex);
                if(generation==state->pass_replay_generation.load(std::memory_order_relaxed)) {
                    if(!stop.stop_requested()&&prepared) {
                        state->prepared_pass_replay=std::pair{generation,std::move(prepared)};
                        state->pass_replay_prepared=true;
                    } else state->terminal_status=stop.stop_requested()?"Cancelled":std::move(failure);
                }
                state->running=false;
            });
        } catch(const std::exception& error) {
            p.running=false;
            p.fields[index(Field::matrix_status)].text="Recorded pass replay unavailable · "+std::string(error.what());
        }
        ++p.revision;
        return;
    }
    const auto key=p.selected_key?p.selected_key():std::nullopt;
    if(!key||key->has_private_confidentiality()) {
        p.fields[index(Field::matrix_status)].text="Recorded pass requires the public Amateur key";
        ++p.revision;
        return;
    }
    const auto compute=p.configured_compute();
    const auto workspace=datapump::matrix::workspace_budget_bytes(p.configured_workspace_percent());
    for(auto& calendar:saved->calendars) {
        calendar.search.compute=compute;
        calendar.search.workspace_bytes=workspace;
        calendar.search.keep_detector=true;
        calendar.search.keep_tone_scope=true;
    }
    const auto& profile=saved->calendars.front().profile;
    const auto& search=saved->calendars.front().search;
    p.running=true;
    p.live_listener=p.survey_listener=p.live_start_pending=p.stop_for_restart=false;
    p.live_ready=false;
    p.discard_receive_output=false;
    p.operation_started=Impl::ReplayClock::now();
    p.terminal_status.clear();
    p.simulation_run=p.preview_run=false;
    p.clear_replay();
    p.completed_messages=p.pass_end_completed_messages=0;
    p.pending.clear();
    p.pending_capture.clear();
    p.result_events.clear();
    p.open_message_ordinal.reset();
    p.captured_through=0;
    ++p.receive_generation;
    p.operation_workspace=workspace_size_text(workspace);
    p.operation_console_link=Impl::ConsoleLink{profile,{}};
    p.live_calendars=saved->calendars;
    p.display_calendar=0;
    // The panel no longer polls the station. Replace its last live USB
    // and predicted-pass readouts with the validated recording geometry.
    std::ostringstream source;
    source<<"Offline replay · "<<profile.satellite_channel->text()<<"\n48 kHz mono · recorded UTC and tuning"
          <<"\nDATA duration per word (s) · "<<std::fixed<<std::setprecision(3);
    for(std::size_t i=0;i<saved->calendars.size();++i) {
        if(i)source<<", ";
        source<<saved->calendars[i].profile.mean_word_seconds();
    }
    source<<"\nRadio released · TX disabled\n"
          <<(p.live_selected()?"Choose Live receive to resume tracking.":"Choose Exit replay to return to simulation.");
    p.fields[index(Field::satellite_status)].text=source.str();
    p.begin_processing(compute,profile.long_tone_energy(),false);
    p.begin_virtual_rx_evidence();
    p.waterfall.clear(true);
    p.waterfall.configure_profile(profile,double(search.carrier_radius_hz)+search.wide_offset_guard_hz);
    p.waterfall.set_follow(true);
    p.messages.reset_history(p.signals(),p.signal_detail());
    p.messages.set_capture_key(*key,search.quiet_slots);
    p.messages.set_shellcode(false,p.signals(),p.signal_detail());
    p.fields[index(Field::matrix_results)].text="Recorded audio · receiver decisions recomputed";
    p.fields[index(Field::matrix_status)].text="Recorded pass replay · decoding saved audio";
    p.live_ready=true;
    ++p.bitmap_revision;
    ++p.revision;
    try {
        p.worker=datapump::execution::Task([state=impl_.get(),saved=std::move(saved),key=*key,generation](std::stop_token stop) {
            std::string outcome;
            try {
                const auto& profile=saved->calendars.front().profile;
                const auto& search=saved->calendars.front().search;
                const auto alternatives=std::span<const datapump::matrix::ReceiveAlternative>(saved->calendars).subspan(1);
                datapump::matrix::listen(profile,key,search,{},[state,generation](datapump::matrix::SessionUpdate update) {
                    std::lock_guard lock(state->mutex);
                    if(!state->discard_receive_output&&generation==state->pass_replay_generation.load(std::memory_order_relaxed))
                        state->pending.push(std::move(update));
                },{},stop,[state,generation](datapump::matrix::CaptureRow row) {
                    std::lock_guard lock(state->mutex);
                    if(state->discard_receive_output||generation!=state->pass_replay_generation.load(std::memory_order_relaxed))return;
                    constexpr std::size_t maximum=32;
                    if(state->pending_capture.size()==maximum) {
                        state->pending_capture.pop_front();
                        state->pending_capture.front().gap_before=true;
                    }
                    state->pending_capture.push_back(std::move(row));
                },{},false,{},audio::ChannelMode::left_mono,saved->calibration,alternatives,{},{},&saved->source);
                outcome=stop.stop_requested()?"Cancelled":"Matrix operation completed";
            } catch(const std::exception& error) {
                outcome=stop.stop_requested()?"Cancelled":error.what();
            }
            std::lock_guard lock(state->mutex);
            if(generation==state->pass_replay_generation.load(std::memory_order_relaxed))
                state->terminal_status=std::move(outcome);
            state->running=false;
        });
    } catch(const std::exception& error) {
        p.running=false;
        p.fields[index(Field::matrix_status)].text="Recorded pass replay unavailable · "+std::string(error.what());
    }
}
void Controller::close() {
    if(!impl_||impl_->closing)return;
    impl_->closing=true;
    impl_->leave_saved_pass();
    impl_->clear_pass({},TxStopReason::closed);
    if(impl_->satellites.radio_transmission())impl_->stop_playback();
    impl_->satellites.stop();
    impl_->live_start_pending=false;
    impl_->queued_transmit.reset();
    impl_->queued_words.clear();
    impl_->preparing_file.reset();
    impl_->requested_suite.reset();
    impl_->stop();
    if(impl_->tx_log) {
        impl_->observe_data_start();
        const auto fault=impl_->satellites.end_transmit(&impl_->tx_log->observation);
        impl_->finish_tx_log(impl_->pending_playback?&*impl_->pending_playback:nullptr,!fault.empty());
    }
    if(impl_->tx_writer.joinable())impl_->tx_writer.join();
    impl_->tx_log_written=false;
}
bool Controller::ready_to_close() const { return !impl_->running&&!impl_->transmit_worker; }
bool Controller::active() const { return impl_->satellites.pending()||impl_->running||transmitting()||impl_->requested_suite.has_value(); }
std::optional<std::string> Controller::radio_audio() const {
    if(impl_->closing||impl_->pass_replay_mode||!impl_->selected||(!impl_->direct_usb()&&!impl_->borrowed_usb()))return {};
    return impl_->audio_device();
}
bool Controller::using_device() const {
    const auto& p=*impl_;
    if(p.pass_replay_mode)return p.live_listener&&(p.running||p.worker.joinable());
    // A failed open, hotplug or retry gap must not turn the detached
    // monitor into a second capture owner on the system microphone.
    return (!p.closing&&p.selected&&(p.direct_usb()||p.borrowed_usb()))||
        p.transmit_worker||p.queued_transmit.has_value()||
        (p.live_listener&&(p.running||p.worker.joinable()))||
        (!p.closing&&p.selected&&p.live_selected()&&p.live_start_pending&&!p.suite_active());
}
ui::SimulationStartup Controller::simulation_startup() const {
    if(active())return {};
    return {true,{}};
}
void Controller::suggest_fec_channel() {
    if(!impl_->preset_available())return;
    // Use five spoken digits without leading zeros, separate from the numbered presets.
    std::string name;
    try {
        std::random_device random;
        std::uniform_int_distribution<unsigned> pick(10'000,99'999);
        do {
            name=std::to_string(pick(random));
        } while(name==impl_->fields[index(Field::matrix_fec_channel)].text);
    } catch(const std::exception&) {
        report_error("Could not generate a random FEC channel");
        return;
    }
    edit(Field::matrix_fec_channel,std::move(name));
}
void Controller::edit(Field field,std::string value) {
    if(impl_->simple_mode&&advanced_link_control(field))return;
    if(field==Field::satellite_import&&(!impl_->managing_predictions||impl_->closing))return;
    if(satellite_owns(field))return;
    if(satellite_field(field)) {
        if(field==Field::satellite_rx_latitude||field==Field::satellite_rx_longitude) {
            if(transmitting()||value.size()>32)return;
            impl_->satellites.edit_reception(field,std::move(value));
            ++impl_->revision;
        } else if(field==Field::satellite_place_filter) {
            if(value.size()>128)return;
            impl_->satellites.filter_places(std::move(value));
            ++impl_->revision;
        } else if(field==Field::satellite_import||field==Field::satellite_rx_trim||field==Field::satellite_tx_trim||
                  (field>=Field::satellite_latitude&&field<=Field::satellite_tx_lo)) {
            if(value.size()>(field==Field::satellite_import?1024u*1024u:32u))return;
            if(field==Field::satellite_latitude||field==Field::satellite_longitude||field==Field::satellite_altitude)
                impl_->satellites.edit_position(field,std::move(value));
            else impl_->fields[index(field)].text=std::move(value);
            ++impl_->revision;
        }
        return;
    }
    if(hop_bound(field)) {
        if(value.size()>48||impl_->closing||transmitting()||impl_->suite_active())return;
        auto& bound=impl_->fields[index(field)];
        if(impl_->explicit_hop_range&&bound.text==value)return;
        impl_->explicit_hop_range=true;
        bound.text=std::move(value);
        impl_->refresh_link_draft(field,true);
        ++impl_->revision;
        return;
    }
    if(!owns(field)||field==Field::matrix_suite_status||field==Field::matrix_suite_results)return;
    if(field==Field::matrix_message_text&&value.size()>datapump::matrix::private_text_limit) {
        report_error("Text exceeds the application editor limit");return;
    }
    if((impl_->wide_offset_active()||impl_->sub9_active())&&manual_search_control(field))return;
    if(impl_->sub9_active()&&manual_link_geometry(field))return;
    auto& state=impl_->fields[index(field)];
    if(field==Field::matrix_link_doppler&&!state.enabled)return;
    if(field>=Field::matrix_clock_accuracy&&field<=Field::matrix_audio_error) {
        if(clock_sync::is_default(value)) {
            impl_->clock_fields({});
            impl_->fields[index(Field::matrix_audio_error)].text="Default";
            impl_->clock_default_explicit=true;
            impl_->audio_default_explicit=true;
        } else {
            if(state.text==value)return;
            state.text=std::move(value);
            if(field==Field::matrix_audio_error)impl_->audio_default_explicit=false;
            else {
                impl_->clock_default_explicit=false;
                // Show the companion defaults without rewriting an in-progress
                // edit. The same draft validation as other link fields follows.
                const clock_sync::Policy defaults;
                for(const auto& [f,seconds]:std::array<std::pair<Field,double>,3>{{
                    {Field::matrix_clock_accuracy,defaults.accuracy_seconds},
                    {Field::matrix_clock_region,defaults.region_seconds},
                    {Field::matrix_clock_offset,defaults.offset_seconds}}})
                    if(clock_sync::is_default(impl_->fields[index(f)].text))
                        impl_->fields[index(f)].text=clock_sync::duration_text(seconds);
            }
        }
        ++impl_->revision;
        impl_->refresh_link_draft(field,true);
        return;
    }
    if(state.text==value)return;
    if(field==Field::matrix_fec_channel) {
        // Rekey without replacing manual waveform or receiver search settings.
        using datapump::matrix::FecChannel;
        if(!impl_->preset_available()||value.size()>FecChannel::max_length)return;
        state.text=std::move(value);
        ++impl_->revision;
        if(!impl_->channel_ready())return;
        const auto channel=FecChannel::parse(state.text);
        impl_->accepted_link_settings.fec_channel=state.text=="0"?std::nullopt:std::optional{state.text};
        if(impl_->applied_link)impl_->applied_link->profile.fec_channel=channel;
        if(!impl_->link_command_edited)
            impl_->fields[index(Field::matrix_link_command)].text=launch_command::format_matrix_link(impl_->accepted_link_settings);
        impl_->refresh_link_plan();
        if(!impl_->link_draft_changed) {
            const auto feedback=impl_->link_feedback_until?impl_->link_feedback_result:
                impl_->fields[index(Field::matrix_link_status)].text;
            impl_->begin_link_feedback();
            impl_->finish_link_feedback(feedback);
        }
        // Coalesce typing into one audio restart. Transmit and simulation
        // already see the accepted channel, even before the next poll.
        if(impl_->live_listener&&!impl_->worker.get_stop_token().stop_requested())
            impl_->channel_restart_at=Impl::ReplayClock::now()+std::chrono::milliseconds(350);
        return;
    }
    if(field==Field::matrix_carrier_callsign) {
        if(value.size()>16||std::ranges::any_of(value,[](unsigned char c){return c<32||c>126;})) {
            impl_->fields[index(Field::matrix_carrier_status)].text="Use up to 16 printable ASCII characters";
            ++impl_->revision;return;
        }
        state.text=std::move(value);
        impl_->carrier_changed();
        return;
    }
    state.text=std::move(value);++impl_->revision;
    if(field==Field::matrix_fhss_list) {
        impl_->acoustic_tuning.reset();
        impl_->show_list_feedback(
            "Draft RF Shift list · Apply list to validate and use these frequencies.\n"
            "Enter 2–512 distinct frequencies. Bare numbers are Hz. Use commas, semicolons or newlines.");
        return;
    }
    if(field==Field::matrix_link_command) {
        impl_->acoustic_tuning.reset();
        impl_->link_command_edited=true;
        return;
    }
    if(field==Field::matrix_link_carrier_slew) {
        auto& environment=impl_->fields[index(Field::matrix_link_environment)].selected;
        if(state.text=="daily")environment="daily";
        else if(state.text=="unknown")environment="offset-only";
        else if(state.text=="preset"||state.text=="auto")environment="auto";
        else environment="custom";
    }
    if(manual_simulation_parameter(field))impl_->fields[index(Field::matrix_simulation_model)].selected="manual";
    if(manual_simulation_search_parameter(field))impl_->simulation_search_edited=true;
    if(field==Field::matrix_message_text||field==Field::matrix_message_bits) {
        const bool editing_bits=field==Field::matrix_message_bits;
        impl_->fields[index(Field::matrix_editor_mode)].selected=editing_bits?"bits":"text";
        if(editing_bits)impl_->raw_draft=state.text;
        impl_->refresh_draft();
    }
    impl_->refresh_link_draft(field,true);
    if(field==Field::matrix_shift)impl_->update_helper_fields();
    if(field==Field::matrix_mfsk_message_words)impl_->refresh_operation_status();
    if(field==Field::matrix_shift||field==Field::matrix_epoch)restart_live();
}
void Controller::preset_transmit_power(std::string value) {
    if(satellite_owns(Field::matrix_radio_fsk))return;
    const auto preset=std::ranges::find(power_presets,value,&PowerPreset::id);
    if(preset==std::end(power_presets))return;
    auto& power=impl_->fields[index(Field::matrix_radio_fsk)].text;
    auto& unit=impl_->fields[index(Field::matrix_radio_fsk_unit)].selected;
    if(power==preset->value&&unit==preset->unit)return;
    power=preset->value;
    unit=preset->unit;
    impl_->refresh_link_draft(Field::matrix_radio_fsk,false);
    apply_pending_link();
    ++impl_->revision;
}
void Controller::select(Field field,std::string value) {
    if(impl_->simple_mode&&advanced_link_control(field))return;
    if(satellite_owns(field))return;
    if(satellite_field(field)) {
        if(!impl_->selected||impl_->closing)return;
        if(SatellitePanel::view_control(field)) {
            if(impl_->satellites.select(field,value))++impl_->revision;
            return;
        }
        if(field==Field::satellite_operation&&impl_->track_after_tx&&value!=satellite_entry_operation&&
           std::ranges::any_of(impl_->fields[index(field)].options,[&](const auto& opt){return opt.enabled&&opt.id==value;}))
            impl_->track_after_tx=false;
        if(transmitting())return;
        if(field==Field::satellite_operation)impl_->track_after_tx=false;
        const bool old_survey=impl_->survey_selected();
        if(impl_->satellites.select(field,value)) {
            update_satellite(true);
            if(old_survey!=impl_->survey_selected()) {
                ++impl_->bitmap_revision;
                if(impl_->live_selected())restart_live();
            }
        }
        return;
    }
    if(!owns(field))return;
    if(suite_run_control(field)&&impl_->suite_active())return;
    if((impl_->wide_offset_active()||impl_->sub9_active())&&manual_search_control(field))return;
    if(impl_->sub9_active()&&manual_link_geometry(field))return;
    if(field==Field::matrix_scope_view&&impl_->transmitting_plots())return;
    if(field==Field::matrix_editor_mode&&value=="file"&&impl_->attached.filename.empty())return;
    if(field==Field::matrix_signals) {
        impl_->select_message(value);
        return;
    }
    if(field==Field::matrix_link_preset) {
        if(!impl_->preset_available())return;
        auto& selection=impl_->fields[index(field)].selected;
        if(value=="select") {
            impl_->preset_reset_at.reset();
            if(selection!=value) {
                selection=std::move(value);
                ++impl_->revision;
            }
            return;
        }
        const auto preset=std::ranges::find(link_presets,value,&LinkPreset::id);
        if(preset==std::end(link_presets))return;
        selection=std::move(value);
        impl_->preset_reset_at=Impl::ReplayClock::now()+std::chrono::seconds(1);
        auto command=std::string(preset->command)+" --fec-channel "+
            impl_->accepted_link_settings.fec_channel.value_or("0");
        std::optional<Impl::AcousticTuning> tuning;
        if(const auto station=virtual_radio::endpoint();
           station&&preset->id=="acoustic"&&!impl_->on_satellite&&!impl_->external_satellite) {
            // Acoustic describes a zero-shift baseband link. Over a virtual
            // IC-7100 it still needs a real VFO. Plan for the same frequency
            // and oscillator tolerances the two radios will actually use.
            tuning=impl_->acoustic_tuning;
            if(!tuning||tuning->station.lock()!=station) {
                double dial=0;
                try {
                    dial=launch_command::parse_matrix_rf_shift(impl_->fields[index(Field::matrix_link_rf_shift)].text);
                } catch(const std::invalid_argument&) {} // an incomplete draft has no usable dial
                tuning=Impl::AcousticTuning{station,
                    satellite::civ_dial_hz(dial)&&dial==std::round(dial)?dial:virtual_radio::default_dial_hz,
                    impl_->fields[index(Field::matrix_link_baseband)].selected,
                    impl_->fields[index(Field::matrix_link_shift_oscillator)].selected};
            }
            if(impl_->live_selected()) {
                auto link=launch_command::parse_matrix_link(command);
                link.shift_hz=tuning->dial;
                link.baseband_oscillator=tuning->baseband;
                link.shift_oscillator=tuning->shift;
                command=launch_command::format_matrix_link(link);
            }
        }
        apply_link_command(command);
        if(!impl_->live_selected()&&impl_->transmit_block==Impl::TransmitBlock::none)
            impl_->acoustic_tuning=std::move(tuning);
        return;
    }
    if((field==Field::matrix_fhss||field==Field::matrix_fhss_dwell)&&
       !impl_->preset_available())return;
    auto& state=impl_->fields[index(field)];
    const bool carrier_control=field==Field::matrix_carrier_power||field==Field::matrix_carrier_ratio||field==Field::matrix_aux_only;
    if((carrier_control||field==Field::matrix_helper_tx||field==Field::matrix_helper_live_tx||
        field==Field::matrix_link_rf_environment||field==Field::matrix_preamble_repeats)&&!state.enabled)return;
    const auto found=std::find_if(state.options.begin(),state.options.end(),[&](const auto& option){return option.id==value&&option.enabled;});
    if(found==state.options.end())return;
    if(field==Field::matrix_source&&value!=state.selected) {
        impl_->leave_saved_pass();
        impl_->disarm_recording();
    }
    if(field==Field::matrix_fhss&&value=="fake-list"&&impl_->applied_fhss_list.empty()) {
        state.selected=std::move(value);
        impl_->block_transmit(Impl::TransmitBlock::list,"Apply a list");
        impl_->show_list_feedback("Fake: List needs 2–512 distinct RF shifts. Enter them here and choose Apply list.");
        ++impl_->revision;
        return;
    }
    if(field==Field::matrix_fhss) {
        // Choosing a new plan in the GUI always uses the displayed offsets.
        // Only imported commands with no declared bounds use absolute dials.
        if(value!="off"&&value!=state.selected&&!impl_->explicit_hop_range) {
            impl_->fields[index(Field::transceiver_fhss_lower)].text="0";
            impl_->explicit_hop_range=true;
        }
        if(state.selected==value&&impl_->link_draft_changed&&impl_->draft_link&&impl_->draft_link->fits) {
            // A rejected list/command can leave an earlier valid edit pending.
            // Explicitly choosing the current mode authorizes that valid draft.
            impl_->resolve_list_on_apply=true;
            impl_->report_pending_link_result=true;
            impl_->link_apply_at=Impl::ReplayClock::now();
            apply_pending_link(true);
        } else if(state.selected==value&&!impl_->link_draft_changed) {
            // Reselecting the accepted mode is an explicit recovery action.
            if(impl_->transmit_block!=Impl::TransmitBlock::none) {
                impl_->transmit_block=Impl::TransmitBlock::none;
                impl_->begin_link_feedback();
                impl_->finish_link_feedback("Accepted");
                ++impl_->revision;
            }
        } else {
            impl_->resolve_list_on_apply=true;
        }
    }
    auto& simulation_model=impl_->fields[index(Field::matrix_simulation_model)].selected;
    if(field==Field::matrix_channel&&simulation_model!="manual") {
        simulation_model="manual";
        ++impl_->revision;
    }
    if(state.selected==value)return;
    const auto previous=state.selected;
    const bool had_pilots=carrier_control&&impl_->track_console_pilots();
    state.selected=std::move(value);
    if(suite_run_control(field)) {
        ++impl_->revision;
        return;
    }
    if(carrier_control) {
        impl_->carrier_changed();
        if(had_pilots!=impl_->track_console_pilots())restart_live();
        return;
    }
    if(field==Field::matrix_preamble_repeats) {
        impl_->update_preamble_readout();
        impl_->refresh_operation_status();
        ++impl_->revision;
        return;
    }
    if(field==Field::matrix_qr_brightness) {
        impl_->refresh_qr();
        ++impl_->revision;
        return;
    }
    if(field==Field::matrix_link_environment)
        impl_->fields[index(Field::matrix_link_carrier_slew)].text=state.selected=="offset-only"?"unknown":"preset";
    if(field==Field::matrix_start_mode&&state.selected=="aligned")simulation_model="manual";
    if(field==Field::matrix_simulation_model&&state.selected!="manual")
        impl_->fields[index(Field::matrix_start_mode)].selected="blind";
    if(field==Field::matrix_search_kind&&state.selected=="automatic") {
        try {
            impl_->show_automatic_search(impl_->link_search(impl_->profile()));
        } catch(const std::exception& error) {
            report_error(error.what());
            return;
        }
    }
    if(manual_link_geometry(field)) {
        const auto previous_waveform=impl_->effective_waveform;
        auto& copies=impl_->fields[index(Field::matrix_copies)].selected;
        const auto previous_copies=field==Field::matrix_copies?previous:copies;
        try {
            const bool guarded=impl_->fields[index(Field::matrix_position_pool)].selected=="guarded";
            const bool hopping=impl_->fields[index(Field::matrix_hopping)].selected=="hop04";
            if(guarded||hopping) {
                const auto declared=waveform_choice(impl_->fields[index(Field::matrix_profile)].selected);
                if(declared&&*declared!=Waveform::standard)
                    throw std::invalid_argument("HF guarded and hopping require 6.25 Hz rate / 6.25 Hz spacing. Choose Auto or select that waveform first.");
                impl_->effective_waveform=Waveform::standard;
                if(guarded&&field==Field::matrix_position_pool&&copies=="1")copies="2";
            }
            auto proposed=impl_->configured_profile();
            if(proposed.long_tone_energy()&&proposed.copies>4)
                throw std::invalid_argument("More than four visits per long tone require Auto. Select one, two or four visits for a manual hold.");
            const bool split_hold=field==Field::matrix_copies&&proposed.long_tone_energy();
            if(split_hold) {
                const auto total=proposed.cells_per_tone*static_cast<unsigned>(std::stoul(previous_copies));
                proposed.cells_per_tone=total/proposed.copies;
                if(total%proposed.copies||!datapump::matrix::valid_long_tone_hold(
                    proposed.copies,proposed.cells_per_tone,proposed.iq_rate()))
                    throw std::invalid_argument("The current long-tone hold cannot be divided into that many supported visits. Change the cells per tone visit first.");
            }
            if(impl_->accepted_link_settings.fhss) {
                const auto inputs=impl_->link_inputs(impl_->accepted_link_settings);
                inputs.apply_channel(proposed);
                datapump::matrix::configure_fhss(proposed,inputs.fhss,
                    inputs.transmit_dbm-inputs.path_loss_db-inputs.noise_dbm_hz,inputs.spread);
            }
            proposed.validate();
            if(!datapump::matrix::spread_compatible(proposed,impl_->accepted_link_settings.spread.value_or("none")))
                throw std::invalid_argument("Waveform is incompatible with the accepted Doppler / delay declaration.");
            if(split_hold)impl_->fields[index(Field::matrix_hold)].selected=std::to_string(proposed.cells_per_tone);
            if(field==Field::matrix_hold&&proposed.long_tone_energy())impl_->prepare_long_tone_fields();
        } catch(const std::exception& error) {
            state.selected=previous;
            copies=previous_copies;
            impl_->effective_waveform=previous_waveform;
            impl_->block_transmit(Impl::TransmitBlock::waveform,"Rejected");
            impl_->fields[index(Field::matrix_link_plan)].text=error.what();
            report_error(error.what());
            ++impl_->revision;
            return;
        }
    }
    if(field==Field::matrix_volume) {
        ++impl_->revision;
        return;
    }
    if(field==Field::matrix_editor_mode) {
        auto& bits=impl_->fields[index(Field::matrix_message_bits)].text;
        if(state.selected=="bits"&&impl_->raw_draft)bits=*impl_->raw_draft;
        impl_->refresh_draft();
    }
    if(field==Field::matrix_scope_view) {
        if(state.selected!="transmit")impl_->receive_scope_view=state.selected;
        if(previous=="transmit"||state.selected=="transmit")impl_->move_history(0);
    }
    if(field==Field::matrix_radio_mode)impl_->update_radio_fields();
    if(field==Field::matrix_helper_tx||field==Field::matrix_helper_live_tx||field==Field::matrix_helper_aux_mode||field==Field::matrix_source||
       field==Field::matrix_position_pool)impl_->update_helper_fields();
    const auto convert_radio_unit=[&](Field unit_field,Field value_field,bool allow_zero) {
        if(field!=unit_field)return;
        const auto watts=unit_value_to_watts(impl_->fields[index(value_field)].text,previous,allow_zero);
        if(watts)impl_->fields[index(value_field)].text=watts_to_unit(*watts,state.selected);
    };
    convert_radio_unit(Field::matrix_radio_fsk_unit,Field::matrix_radio_fsk,false);
    convert_radio_unit(Field::matrix_radio_cover_unit,Field::matrix_radio_cover,true);
    convert_radio_unit(Field::matrix_radio_reference_unit,Field::matrix_radio_reference,false);
    if(field==Field::matrix_source&&previous=="simulation"&&impl_->live_selected()) {
        const auto tuning=std::exchange(impl_->acoustic_tuning,std::nullopt);
        if(const auto station=virtual_radio::endpoint();
           tuning&&station&&!impl_->on_satellite&&!impl_->external_satellite&&tuning->station.lock()==station) {
            // Replan the current draft. Reloading the preset here would
            // replace later edits, including a partially entered FEC channel.
            impl_->fields[index(Field::matrix_link_rf_shift)].text=launch_command::format_matrix_rf_shift(tuning->dial);
            impl_->fields[index(Field::matrix_link_baseband)].selected=tuning->baseband;
            impl_->fields[index(Field::matrix_link_shift_oscillator)].selected=tuning->shift;
            impl_->refresh_link_draft(Field::matrix_link_rf_shift,false);
        }
    }
    impl_->refresh_link_draft(field,false);
    apply_pending_link();
    if(field==Field::matrix_channel) {
        auto& delay=impl_->fields[index(Field::matrix_delay)].text;
        auto& spread=impl_->fields[index(Field::matrix_spread)].text;
        if(state.selected=="flat"&&previous!="flat") {
            impl_->nonflat_delay=delay=="0"?impl_->nonflat_delay:delay;
            impl_->nonflat_spread=spread=="0"?impl_->nonflat_spread:spread;
            delay="0";
            spread="0";
        } else if(previous=="flat"&&state.selected!="flat") {
            // Preserve named non-flat channel settings when returning from the
            // Flat preset, which has no excess delay or Doppler spread.
            delay=impl_->nonflat_delay;
            spread=impl_->nonflat_spread;
        }
    }
    if(field==Field::matrix_view) {
        const auto view=state.selected=="fft"?WaterfallView::fft_power:
            state.selected=="evidence"?WaterfallView::evidence:
            state.selected=="detector"?WaterfallView::detector:WaterfallView::receive_spectrum;
        impl_->waterfall.set_view(view);
    }
    else if(field==Field::matrix_track)impl_->waterfall.set_track(state.selected=="energy"?WaterfallTrack::per_tone_maximum:
        state.selected=="coherent"?WaterfallTrack::coherent_maximum:WaterfallTrack::automatic);
    else if(field==Field::matrix_phase)impl_->waterfall.set_phase(state.selected=="raw"?WaterfallPhase::raw:WaterfallPhase::corrected);
    if(field==Field::matrix_view||field==Field::matrix_track||field==Field::matrix_phase||field==Field::matrix_scope_view)
        ++impl_->bitmap_revision;
    if(field==Field::matrix_track||field==Field::matrix_phase||field==Field::matrix_scope_view)
        impl_->refresh_decision();
    if(field==Field::matrix_source&&previous!=state.selected&&
       (previous=="simulation"||state.selected=="simulation")) {
        impl_->clear_pass();impl_->track_after_tx=false;
        impl_->satellites.source_changed();
        if(impl_->on_satellite)impl_->satellites.select(Field::satellite_operation,satellite_entry_operation);
        ++impl_->bitmap_revision;
    }
    const bool restarts_capture=(field==Field::matrix_source&&previous=="simulation")||
        field==Field::matrix_position_pool||field==Field::matrix_compute||field==Field::matrix_device||
        field==Field::matrix_hopping||
        field==Field::matrix_copies||field==Field::matrix_hold||field==Field::matrix_key||
        field==Field::matrix_quiet_slots||field==Field::matrix_helper_live_assist;
    if(field==Field::matrix_source&&state.selected=="simulation")impl_->reset_receive_display(Impl::ReceiveReset::simulation);
    else if(field==Field::matrix_source&&previous!=state.selected&&transmitting()) {
        // Switching the playback policy cannot convert an in-flight or
        // already queued transmission into the newly selected policy.
        impl_->queued_transmit.reset();
        impl_->queued_words.clear();
        impl_->stop_playback();
        if(!listening())restart_live();
    }
    else if(field==Field::matrix_source&&impl_->live_selected()&&!impl_->running)restart_live();
    else if(restarts_capture&&impl_->live_selected())restart_live();
    ++impl_->revision;
}
void Controller::toggle(Field field,bool value) {
    if(impl_->pass_replay_mode&&(field==Field::matrix_record_pass||field==Field::matrix_record_tx))return;
    if(field==Field::matrix_record_tx) {
        if(value&&!impl_->may_log_tx())return;
        impl_->fields[index(field)].checked=value;
        ++impl_->revision;
        return;
    }
    if(field==Field::matrix_record_pass) {
        auto& control=impl_->fields[index(field)];
        if(value&&(!impl_->on_satellite||!impl_->live_selected()||impl_->private_ready()||transmitting()))return;
        if(control.checked==value)return;
        control.checked=value;
        impl_->recording_requested=value;
        if(impl_->receive_recording) {
            if(impl_->receive_recording->request(value)&&value) {
                impl_->recording_requested=false;
                impl_->recording_status_owner=impl_->recording_id;
            }
        }
        impl_->fields[index(Field::matrix_recording_status)].text=value?
            "Recording requested for the next public Satellite receive session":"Recording request cleared";
        ++impl_->revision;
        return;
    }
    if(field==Field::satellite_ft_intensive) {set_ft_intensive(value);return;}
    if(satellite_owns(field))return;
    if(field==Field::matrix_suite_test_to_fail) {
        auto& checked=impl_->fields[index(field)].checked;
        if(impl_->suite_active()||checked==value)return;
        checked=value;
        ++impl_->revision;
        return;
    }
    if(field==Field::matrix_gpu) {
        auto& checked=impl_->fields[index(field)].checked;
        if(checked==value)return;
        checked=value;
        impl_->fields[index(Field::matrix_compute)].enabled=checked;
        restart_live();
        ++impl_->revision;
        return;
    }
}
void Controller::scroll_history(int position,bool dragging) {
    const auto max=impl_->fields[index(Field::matrix_history_scroll)].scroll.maximum;
    impl_->move_history(static_cast<std::size_t>(max-std::clamp(position,0,max)),dragging);
}
void Controller::end_history_drag() {
    if(impl_->history_dragging)impl_->move_history(impl_->plot_history().selected_row());
}
void Controller::activate(Command command) {
    activate_impl(command,false);
}
void Controller::activate_impl(Command command,bool scheduled) {
    if(impl_->pass_replay_mode&&!enabled(command))return;
    if(impl_->pass_replay_mode&&command==Command::matrix_cancel) {
        impl_->pass_replay_generation.fetch_add(1,std::memory_order_relaxed);
        impl_->pending_pass_replay.reset();
        impl_->pass_replay_prepared=false;
        {
            std::lock_guard lock(impl_->mutex);
            impl_->prepared_pass_replay.reset();
        }
        impl_->live_start_pending=impl_->stop_for_restart=false;
        impl_->request_stop(false);
        impl_->fields[index(Field::matrix_status)].text="Recorded pass replay cancelled · replay only";
        ++impl_->revision;
        return;
    }
    if(command==Command::matrix_replay_pass) {
        if(!enabled(command))return;
        if(impl_->pass_replay_mode) {
            impl_->leave_saved_pass();
            impl_->reset_receive_display(Impl::ReceiveReset::clear);
            select(Field::satellite_operation,satellite_entry_operation);
            restart_live();
        } else {
            impl_->pass_replay_open_id=++impl_->next_service;
            impl_->pending_file=ui::ServiceRequest{impl_->pass_replay_open_id,ui::ServiceKind::open_file,
                "Replay a public Matrix pass · select capture.tsv",{}};
            impl_->file_requests.push_back(*impl_->pending_file);
        }
        ++impl_->revision;
        return;
    }
    if(impl_->scheduled_tx&&!scheduled&&!enabled(command))return;
    if(command==Command::satellite_pick_tx||command==Command::satellite_apply_tx||
       command==Command::satellite_pick_rx||command==Command::satellite_apply_rx) {
        if(enabled(command)) {
            impl_->satellites.activate(command);
            update_satellite(true);
            ++impl_->revision;
        }
        return;
    }
    if(command==Command::satellite_listen) {
        if(enabled(command))select(Field::satellite_operation,impl_->survey_selected()?"preview":"listen");
        return;
    }
    if(command==Command::satellite_follow||command==Command::satellite_show_pass||command==Command::satellite_show_model||
       command==Command::satellite_show_calibration||command==Command::satellite_reset_calibration) {
        if(enabled(command)) {impl_->satellites.activate(command);++impl_->revision;}
        return;
    }
    if(command>=Command::satellite_set_site&&command<=Command::satellite_save) {
        if(!enabled(command))return;
        if(command==Command::satellite_open) {
            impl_->satellite_open_id=++impl_->next_service;
            impl_->pending_file=ui::ServiceRequest{impl_->satellite_open_id,ui::ServiceKind::open_file,
                "Open local Gpredict .sat, TLE or GP KVN file (up to 4 MiB)",{}};
            impl_->file_requests.push_back(*impl_->pending_file);
        } else if(command!=Command::satellite_set_site) {
            // File management never invokes the live transceiver path.
            impl_->satellites.activate(command);
        } else {
            const auto confirmation=impl_->satellite_calibration_key(true);
            // With the pass armed, Apply + PEP can only attest to the
            // already verified, frozen hardware context. Never reapply edits.
            const bool applied=impl_->scheduled_tx?confirmation.has_value():impl_->satellites.activate(command);
            update_satellite(true);
            if(impl_->automatic_satellite_calibration()) {
                const auto after=impl_->satellite_calibration_key();
                impl_->satellite_calibration.confirm(applied,confirmation,after);
                impl_->satellite_calibration_notice();
            }
        }
        ++impl_->revision;
        return;
    }
    if(command==Command::matrix_toggle_signal_text) {
        impl_->messages.toggle_text(impl_->signals(),impl_->signal_detail());
        ++impl_->revision;
        return;
    }
    if(command==Command::matrix_previous_text_page||command==Command::matrix_next_text_page) {
        impl_->messages.text_page(command==Command::matrix_next_text_page,impl_->signals(),impl_->signal_detail());
        ++impl_->revision;
        return;
    }
    if(command==Command::matrix_file_draft) {
        if(!enabled(command))return;
        if(impl_->editor_mode()=="file")impl_->remove_file();
        else select(Field::matrix_editor_mode,"file");
        return;
    }
    if(command==Command::matrix_attach_file||command==Command::matrix_save_file) {
        if(!enabled(command))return;
        const bool save=command==Command::matrix_save_file;
        impl_->save_row=save?impl_->signals().selected:std::string{};
        impl_->pending_file=ui::ServiceRequest{++impl_->next_service,
            save?ui::ServiceKind::save_file:ui::ServiceKind::open_file,
            save?"Save Matrix attachment":"Attach Matrix file (up to 4 MiB)",
            save?impl_->messages.suggested_filename():""};
        impl_->file_requests.push_back(*impl_->pending_file);
        ++impl_->revision;
        return;
    }
    if(command==Command::matrix_transmit_noise) {
        if(!enabled(command))return;
        if(impl_->noise_active())command=Command::matrix_cancel;
    }
    if(const auto suite=selected_suite(command)) {
        if(!enabled(command))return;
        const bool false_admissions=command>=Command::matrix_run_false_hf&&command<=Command::matrix_run_false_all_suites;
        const auto hops=false_admissions?SuiteFhssRuns{}:impl_->suite_hop_settings();
        const auto interference=false_admissions?default_suite_interference:impl_->suite_interference_settings();
        const auto interference_family=impl_->suite_interference_family_setting();
        if(!false_admissions&&std::ranges::none_of(hops,[](const auto& r){return r.channels.enabled();})&&
           impl_->fields[index(Field::matrix_suite_overlap_1)].selected=="skip"&&
           impl_->fields[index(Field::matrix_suite_overlap_2)].selected=="skip"&&
           impl_->fields[index(Field::matrix_suite_overlap_3)].selected=="skip"&&
           std::ranges::all_of(interference,[](const auto& run){return run=="skip";})) {
            impl_->fields[index(Field::matrix_suite_status)].text="No regular reception runs selected";
            impl_->fields[index(Field::matrix_suite_results)].text=
                "No regular reception runs selected. All configured runs are set to skip. False Admissions runs separately.";
            ++impl_->revision;
            return;
        }
        SuiteCarrierRuns carriers{};
        if(!false_admissions)
            for(std::size_t i=0;i<carriers.size();++i)
                carriers[i]=impl_->fields[index(Field::matrix_suite_carrier_1)+i].selected;
        impl_->requested_suite=Impl::SuiteRequest{*suite,impl_->configured_compute(),
            impl_->configured_workspace_percent(),impl_->fields[index(Field::matrix_suite_test_to_fail)].checked,false_admissions,
            command==Command::matrix_run_clock_suite,
            {impl_->fields[index(Field::matrix_suite_overlap_1)].selected,
             impl_->fields[index(Field::matrix_suite_overlap_2)].selected,
             impl_->fields[index(Field::matrix_suite_overlap_3)].selected},hops,std::move(carriers),interference,interference_family,
             suite_ssb_filter_from_id(impl_->fields[index(Field::matrix_suite_ssb_filter)].selected)};
        impl_->suite_assignment_activity.reset();
        impl_->suite_work_total={};
        impl_->fields[index(Field::matrix_suite_status)].text=false_admissions?
            "Preparing false admission tests…":"Preparing spread tests…";
        impl_->fields[index(Field::matrix_suite_results)].text.clear();
        if(impl_->live_listener) {
            impl_->live_start_pending=true;
            impl_->preserve_history_next_start=true;
            impl_->retry_live_at=Impl::ReplayClock::now();
            impl_->request_stop(false);
        }
        ++impl_->revision;
        return;
    }
    if(command==Command::matrix_cancel_suite) {
        if(!enabled(command))return;
        auto& status=impl_->fields[index(Field::matrix_suite_status)].text;
        if(std::exchange(impl_->requested_suite,std::nullopt))status="Cancelled";
        else {
            impl_->suite_cancelling=true;
            impl_->request_stop(false);
            status="Cancelling…";
        }
        ++impl_->revision;
        return;
    }
    if(impl_->suite_active()&&(command==Command::matrix_start||command==Command::matrix_transmit||
       command==Command::matrix_preview||command==Command::matrix_replay||command==Command::matrix_cancel))return;
    const bool primary=command==Command::matrix_run_operation&&impl_->on_satellite;
    if(command==Command::matrix_run_operation) {
        if(!enabled(command))return;
        command=impl_->console_operation();
    }
    const bool live_message=command==Command::satellite_schedule||
        (primary&&command==Command::matrix_transmit);
    const bool simulate_message=command==Command::matrix_start&&impl_->on_satellite&&
        !impl_->live_selected()&&!impl_->pass_launched;
    if(live_message||simulate_message) {
        auto& p=*impl_;
        if((!primary&&!enabled(command))||p.editor_mode()=="bits")return;
        try {
            // Compose before changing receiver ownership. A bad draft or
            // unavailable key must not disturb the listening operation.
            auto payload=p.compose_message();
            auto key=live_message&&p.selected_key?p.selected_key():std::nullopt;
            if(live_message&&!key)throw std::invalid_argument("Select a loaded waveform key before transmitting.");
            const auto& lead=p.fields[index(Field::matrix_preamble_repeats)].selected;
            const auto repeats=lead=="auto"?std::optional<unsigned>{}:std::optional<unsigned>{unsigned(lead.front()-'0')};
            p.cancel_replay();
            p.fields[index(Field::matrix_status)].text.clear();
            const auto operation=p.fields[index(Field::satellite_operation)].selected;
            if(operation!="track") {
                p.before_pass_operation=operation;
                select(Field::satellite_operation,"track");
            }
            update_satellite(true);
            p.satellites.activate(Command::satellite_show_pass);
            if(live_message) {
                const auto now=p.satellite_clock();
                const auto remaining=p.tx_quiet_remaining(Impl::ReplayClock::now());
                if(p.satellites.queue_live(now,payload.size(),repeats,primary,remaining)) {
                    std::optional<std::string> device;
                    if(!p.direct_usb()||(p.satellites.usb()&&*p.satellites.usb()))device=p.audio_device();
                    p.scheduled_tx.emplace(Impl::ScheduledTx{*key,std::move(device),now,now+10.});
                    p.scheduled_tx->station=virtual_radio::endpoint();
                    p.scheduled_tx->bits=payload.size()*10;
                    if(p.scheduled_tx->station) {
                        if(const auto* leg=p.satellites.live_transfer())
                            virtual_radio::record(p.scheduled_tx->station,{
                                .modem=virtual_radio::Modem::matrix_satellite,.outcome=virtual_radio::Outcome::scheduled,
                                .bits=p.scheduled_tx->bits,.norad=unsigned(satellite::catalog()[leg->index].norad),
                                .reserve_db=leg->min_margin_db-leg->link.inputs.reserve_db,
                                .planned_watts=leg->link.effective_watts});
                    }
                    p.scheduled_data_receipt.clear();
                    if(!p.scheduled_tx->station)
                        p.scheduled_tx->launch_authorized=std::make_shared<std::atomic<bool>>(false);
                    if(std::exchange(p.fields[index(Field::matrix_record_tx)].checked,false)&&
                       !p.scheduled_tx->station&&!key->has_private_confidentiality()&&!p.private_draft()) {
                        if(const auto* leg=p.satellites.live_transfer()) {
                            try {
                                auto& log=p.tx_log.emplace();
                                log.norad=satellite::catalog()[leg->index].norad;
                                log.queued_utc=now;
                                log.opening=leg->opening;
                                log.planned_end_utc=leg->end_utc;
                                log.latest_end_utc=leg->latest_end_utc;
                                p.satellites.tx_log_notice("TX log armed for this scheduled leg");
                            } catch(const std::exception&) {
                                p.tx_log.reset();
                                p.satellites.tx_log_notice("TX log unavailable · could not allocate meter buffer");
                            }
                        }
                    }
                    p.satellite_attempt.reset();
                }
            } else p.satellites.queue_transfer(payload.size(),repeats);
            if(p.satellites.pending()) {
                p.pass_words=std::move(payload);p.pass_private=p.private_draft();
                p.show_queued_message();
            }
        } catch(const std::exception& e) {
            p.clear_pass();p.satellites.error(e.what());
        }
        restore_pass_operation();
        update_satellite(true);++p.revision;
        return;
    }
    if(command==Command::matrix_use_text_draft||command==Command::matrix_use_bits_draft) {
        if(enabled(command))select(Field::matrix_editor_mode,command==Command::matrix_use_bits_draft?"bits":"text");
        return;
    }
    if(command==Command::matrix_clear_received) {
        clear_map_spots();
        impl_->reset_receive_display(Impl::ReceiveReset::clear);
        return;
    }
    if(command==Command::matrix_delete_signal) {
        impl_->unavailable_message.clear();
        impl_->messages.erase_selected(impl_->signals(),impl_->signal_detail());
        ++impl_->revision;
        return;
    }
    if(command==Command::matrix_cancel) {
        if(impl_->satellites.pending()&&!impl_->pass_launched) {
            if(impl_->scheduled_tx&&impl_->transmit_worker) {
                impl_->stop_playback();
            } else impl_->clear_pass(impl_->scheduled_tx?"Scheduled TX cancelled.":"Scheduled simulation cancelled.",
                                       TxStopReason::operator_cancel);
            restore_pass_operation();
            update_satellite(true);++impl_->revision;return;
        }
        const auto now=Impl::ReplayClock::now();
        if(const auto delay=impl_->quiet_cancel_delay(now)) {
            if(delay->count()!=0)return;
            impl_->transmit_quiet.clear();
            impl_->quiet_station.reset();
            impl_->quiet_virtual=false;
            impl_->quiet_epoch=0;
            impl_->quiet_cancel_at={};
            impl_->shown_quiet_cancel_delay.reset();
            impl_->fields[index(Field::matrix_status)].text="TX quiet wait skipped";
            impl_->notice_until=now+std::chrono::seconds(3);
            ++impl_->revision;
            apply_pending_link(true);
            return;
        }
        if(impl_->queued_transmit) {
            impl_->queued_transmit.reset();
            impl_->queued_words.clear();
            impl_->live_start_pending=true;
            impl_->retry_live_at=Impl::ReplayClock::now();
            ++impl_->revision;
            return;
        }
        if(impl_->transmit_worker) {
            impl_->stop_playback();
        } else if(impl_->running) {
            if(impl_->live_listener) {
                impl_->live_start_pending=false;
                impl_->stop_for_restart=false;
            }
            impl_->request_stop(false);
        } else if(impl_->replay_playing) {
            impl_->cancel_replay();
        }
        ++impl_->revision;return;
    }
    if(command==Command::matrix_replay) {impl_->start_playback();++impl_->revision;return;}
    if(command==Command::matrix_follow) {
        impl_->move_history(0);
        return;
    }
    if(command==Command::matrix_zoom_in||command==Command::matrix_zoom_out) {
        impl_->zoom_history(command==Command::matrix_zoom_in);
        return;
    }
    if(command==Command::matrix_previous||command==Command::matrix_next) {
        const auto current=impl_->plot_history().selected_row();
        impl_->move_history(command==Command::matrix_previous?current+1:(current?current-1:0));
        return;
    }
    if(command==Command::matrix_fhss_apply) {
        if(!enabled(command))return;
        try {
            auto settings=impl_->link_settings();
            settings.fhss="fake-list";
            settings.fhss_list=fhss::list_text(fhss::parse_matrix_list(impl_->fields[index(Field::matrix_fhss_list)].text));
            if(!impl_->explicit_hop_range&&settings.fhss_list!=impl_->accepted_link_settings.fhss_list) {
                settings.fhss_lower="0";
                settings.fhss_upper="Auto";
            }
            load_link_settings(settings);
        } catch(const std::exception& error) {
            impl_->block_transmit(Impl::TransmitBlock::list,"Apply a list");
            impl_->show_list_feedback(std::string("List rejected · ")+error.what());
        }
        ++impl_->revision;
        return;
    }
    if(command==Command::matrix_load_link_command) {
        if(!enabled(command))return;
        apply_link_command(impl_->fields[index(Field::matrix_link_command)].text);
        return;
    }
    const bool noise=command==Command::matrix_transmit_noise;
    const bool transmit=noise||command==Command::matrix_transmit;
    if(command!=Command::matrix_start&&!transmit&&command!=Command::matrix_preview)return;
    if(!impl_->selected||impl_->closing||impl_->suite_active())return;
    if(impl_->waiting_for_target()) {
        report_error("Waiting for Legacy satellite selection or an eligible Auto target.");
        return;
    }
    // Clear received may need to reopen only the input during duplex TX.
    if(impl_->transmit_worker&&!(command==Command::matrix_start&&impl_->duplex_selected()))return;
    if(noise&&impl_->on_satellite&&impl_->satellites.fm_audio()) {
        report_error("FM-D repeater operation requires a Matrix message.");
        return;
    }
    if(transmit&&impl_->automatic_satellite_calibration()&&!impl_->satellite_calibration_current()) {
        const std::string message="Radio PEP reference is unconfirmed for this satellite RF setting. Measure it at the displayed power and choose Apply + PEP, or use Manual dials or calibration Off.";
        impl_->satellites.error(message);report_error(message);
        return;
    }
    if(command!=Command::matrix_preview&&(!impl_->live_selected()||transmit))
        apply_pending_link(true);
    // Also guard direct dispatch and queued operations, independently of the
    // widget's enabled state. Stopping noise was converted to Cancel above.
    if((command==Command::matrix_preview||!impl_->live_selected())&&!impl_->channel_ready())return;
    if(transmit&&impl_->transmit_blocked())return;
    if(transmit&&impl_->tx_quiet_wait(Impl::ReplayClock::now()))return;
    // Reject an unconfigured automatic handoff before pausing passive RX.
    // The radio owner must still verify the actual setting before playback.
    if(transmit&&impl_->on_satellite&&impl_->live_selected()&&
       !impl_->satellites.transmit_configured(impl_->applied_fsk_watts.value_or(0))) {
        const std::string message="Select Track Matrix and configure IC-7100 USB, or set power with Manual dials.";
        impl_->satellites.error(message);report_error(message);
        return;
    }
    const bool exclusive_audio=impl_->direct_usb()||impl_->borrowed_usb();
    const auto channels=exclusive_audio?(transmit?audio::ChannelMode::stereo:audio::ChannelMode::left_mono):
        impl_->station_channels;
    const auto device=impl_->audio_device();
    if(transmit&&impl_->borrowed_usb()&&!impl_->station_can_play) {
        report_error(Impl::station_rx_only);
        return;
    }
    if(impl_->borrowed_usb()&&device.empty()&&(transmit||command==Command::matrix_start)) {
        report_error("Waiting for the shared radio's USB audio.");
        return;
    }
    if(impl_->direct_usb()&&(transmit||command==Command::matrix_start)) {
        const auto& usb=impl_->satellites.usb();
        if(!usb||!*usb) {
            // The next hotplug discovery will schedule a fresh live start.
            // Do not interpret an absent paired endpoint as "system default".
            report_error(usb?usb->error:"Waiting for IC-7100 USB discovery.");
            return;
        }
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
        if(transmit&&!impl_->satellites.usb_current()) {
            report_error("IC-7100 USB connection changed. Wait for fresh verification before transmitting.");
            return;
        }
#endif
    }
    const bool duplex_tx=transmit&&impl_->duplex_selected();
    if(duplex_tx&&!listening()) {
        report_error("Wait for live duplex reception before transmitting");
        return;
    }
    if(transmit&&!duplex_tx&&impl_->running&&impl_->live_listener) {
        if(impl_->queued_transmit)return;
        try {
            if(!noise&&!scheduled)impl_->queued_words=impl_->compose_transmission(impl_->queued_inter_message_quiet_slots);
        }
        catch(const std::exception& error) {report_error(error.what());return;}
        impl_->queued_transmit=command;
        impl_->live_start_pending=false;
        impl_->request_stop(false);
        impl_->fields[index(Field::matrix_status)].text="Pausing receive before transmission";
        ++impl_->revision;return;
    }
    if(!duplex_tx&&(impl_->worker.joinable()||impl_->running))return;
    audio::ReceiveTuning console_if;
    if(command==Command::matrix_start&&impl_->borrowed_usb()&&impl_->console_if_dial) {
        if(impl_->console_if_source)console_if=impl_->console_if_source();
        if(!console_if) {
            report_error("Waiting for a verified IC-7100 IF dial.");
            return;
        }
    }
    if(command==Command::matrix_start&&impl_->live_selected()&&!exclusive_audio&&
       !impl_->on_satellite&&!impl_->external_satellite) {
        impl_->refresh_manual_calibration();
        if(!impl_->manual_supported) {
            report_error("ATS Mini V4 reception paused. Accept a link with supported oscillator settings.");
            return;
        }
    }
    const auto* pass=scheduled?impl_->satellites.live_transfer():
        command==Command::matrix_start&&impl_->pass_launched&&!impl_->live_selected()?impl_->satellites.pending():nullptr;
    if(!pass&&command==Command::matrix_start&&!impl_->live_selected()&&impl_->link_draft_changed&&
       (!impl_->draft_link||!impl_->draft_link->fits)) {
        report_error("Simulation requires an accepted link or a manual waveform. "+impl_->link_error);
        return;
    }
    if(command==Command::matrix_start&&impl_->live_selected()&&
       (impl_->survey_selected()||impl_->satellites.maintaining())) {
        // A receive-only survey needs neither a waveform key nor a running
        // Matrix scorer. Join it through the ordinary audio ownership path.
        if(!impl_->acquire_audio||!impl_->acquire_audio()) {
            impl_->live_start_pending=true;
            impl_->retry_live_at=Impl::ReplayClock::now()+std::chrono::seconds(1);
            return;
        }
        impl_->survey_listener=impl_->live_listener=true;
        impl_->begin_virtual_rx_evidence();
        impl_->live_ready=impl_->discard_receive_output=impl_->simulation_run=impl_->preview_run=false;
        impl_->terminal_status.clear();
        impl_->running=true;
        try {
            const auto survey=impl_->direct_usb()?impl_->satellites.survey_monitor():nullptr;
            const double ppm=survey&&impl_->receive_calibration?impl_->receive_calibration().sample_ppm:0.;
            impl_->worker=datapump::execution::Task([state=impl_.get(),device,exclusive_audio,channels,
                    survey,ppm,generation=impl_->audio_generation.load(),
                    stream=impl_->capture_stream(true,!survey)](std::stop_token stop) {
                std::string result;
                try {
                    const auto ready=[state]{
                        std::lock_guard lock(state->mutex);
                        if(!state->discard_receive_output)state->live_ready_event=true;
                    };
                    if(survey)state->capture_survey_if(survey,device,channels,ppm,stream,generation,stop,ready);
                    else capture_satellite(device,stream,ready,stop,exclusive_audio,channels);
                } catch(const std::exception& e) {result=e.what();}
                std::lock_guard lock(state->mutex);
                state->terminal_status=stop.stop_requested()?"Cancelled":result.empty()?"Satellite input ended":result;
                state->running=false;
            });
        } catch(const std::exception& e) {
            impl_->running=impl_->survey_listener=impl_->live_listener=false;report_error(e.what());
        }
        ++impl_->revision;return;
    }
    if(command==Command::matrix_start)impl_->simulation_outcome.clear();
    datapump::matrix::Profile profile;
    datapump::matrix::Search search;
    std::vector<datapump::matrix::ReceiveAlternative> alternatives;
    try {
        const bool automatic_pass_rx=!pass&&command==Command::matrix_start&&impl_->on_satellite&&
            impl_->live_selected()&&impl_->satellites.automatic_pass_rx();
        if(automatic_pass_rx) {
            auto plans=impl_->satellites.receive_plans();
            if(plans.empty())throw std::invalid_argument("No eligible Auto RX waveform for this pass. Check the shared C/N₀ and Margin.");
            const auto epoch=impl_->configured_profile().epoch;
            const auto fec=datapump::matrix::FecChannel::parse(impl_->fields[index(Field::matrix_fec_channel)].text);
            const auto clock=Impl::arrival_guidance(impl_->accepted_link_settings);
            for(auto& plan:plans) {
                plan.profile.epoch=epoch;
                plan.profile.fec_channel=fec;
                plan.profile.validate();
                plan.search.clock_sync=clock;
                plan.search.track_helper=false;
            }
            profile=std::move(plans.front().profile);
            search=std::move(plans.front().search);
            alternatives.reserve(plans.size()-1);
            for(std::size_t i=1;i<plans.size();++i)
                alternatives.push_back({std::move(plans[i].profile),std::move(plans[i].search)});
        } else if(pass) {
            profile=pass->link.plan.profile;
            if(pass->index>=satellite::catalog().size()||
               profile.satellite_channel!=datapump::matrix::SatelliteChannel::scheduled(satellite::catalog()[pass->index].norad))
                throw std::invalid_argument("Matrix channel does not match the reserved satellite.");
            profile.epoch=impl_->configured_profile().epoch;
            profile.fec_channel=datapump::matrix::FecChannel::parse(impl_->fields[index(Field::matrix_fec_channel)].text);
            search=pass->link.plan.search;
            search.clock_sync=Impl::arrival_guidance(impl_->accepted_link_settings);
        } else profile=impl_->profile();
        if(!pass&&impl_->scheduled_channel_required()&&
           (!profile.satellite_channel||profile.satellite_channel!=impl_->satellites.tracking_channel()))
            throw std::invalid_argument("Waiting for the tracked Matrix satellite channel.");
        const bool compact=pass?impl_->satellites.fm_audio():
            impl_->on_satellite&&impl_->satellites.tracking_fm_audio();
        if(profile.fm_compact!=compact)
            throw std::invalid_argument("Matrix profile does not match the active satellite receive grid.");
        const bool narrow=pass?satellite::catalog()[pass->index].norad==101101:
            impl_->on_satellite&&impl_->satellites.tracking_so131_narrow();
        if(profile.so131_narrow!=narrow)
            throw std::invalid_argument("Matrix profile does not match the active SO-131 FSK alphabet.");
        profile.validate();
        if(!pass&&!datapump::matrix::spread_compatible(profile,impl_->accepted_link_settings.spread.value_or("none")))
            throw std::invalid_argument("Active Matrix waveform is incompatible with the accepted Doppler / delay declaration.");
        if(!pass&&!automatic_pass_rx&&command==Command::matrix_start)
            search=impl_->link_search(profile);
    } catch(const std::exception& error) {
        impl_->fields[index(Field::matrix_status)].text=error.what();++impl_->revision;return;
    }
    // Both live policies use the same native profile, clock and radio rules.
    const auto source=impl_->duplex_selected()?std::string("live"):impl_->fields[index(Field::matrix_source)].selected;
    const bool long_tone=profile.long_tone_energy();
    search.satellite_carrier_tracking=impl_->on_satellite&&!profile.fhss.enabled();
    search.so131_jump_recovery=profile.so131_narrow||(impl_->on_satellite&&impl_->satellites.tracking_so131());
    search.compute=impl_->configured_compute();
    search.quiet_slots=pass?pass->quiet:impl_->quiet_slots();
    for(auto& alternative:alternatives) {
        alternative.search.satellite_carrier_tracking=search.satellite_carrier_tracking;
        alternative.search.so131_jump_recovery=search.so131_jump_recovery;
        alternative.search.compute=search.compute;
        alternative.search.workers=search.workers;
        alternative.search.quiet_slots=search.quiet_slots;
    }
    const bool preview=command==Command::matrix_preview;
    if(impl_->simulation_only&&source=="live"&&!preview) {
        impl_->fields[index(Field::matrix_status)].text="Live audio is unavailable in simulation-only mode";
        ++impl_->revision;return;
    }
    if(!preview&&!pass&&!impl_->on_satellite) {
        search.helper_assistance=impl_->fields[index(source=="simulation"?
            Field::matrix_helper_sim_assist:Field::matrix_helper_live_assist)].selected=="on";
        if(search.helper_assistance&&
           (profile.position_pool!=datapump::matrix::PositionPool::hf_guarded_128||profile.nominal_shift_hz!=0)) {
            impl_->fields[index(Field::matrix_status)].text=
                "Matrix Helper receiver assistance requires the guarded HF pool and zero nominal shift";
            ++impl_->revision;return;
        }
    }
    const bool aligned=!pass&&source=="simulation"&&impl_->fields[index(Field::matrix_start_mode)].selected=="aligned";
    search.configured_start=aligned;
    if(aligned) {
        search.ordinal_count=1;
        search.carrier_restart_bins.reset();
    }
    const auto& acquisition=impl_->fields[index(Field::matrix_search_kind)].selected;
    const bool automatic_acquisition=acquisition=="automatic"&&!aligned;
    if(!pass&&source=="simulation"&&!preview&&(!automatic_acquisition||impl_->simulation_search_edited||
        impl_->fields[index(Field::matrix_covariance_mode)].selected=="on")) {
        search.carrier_restart_bins.reset();
        try {
            search.carrier_radius_hz=static_cast<float>(std::stod(
                impl_->fields[index(Field::matrix_carrier_radius)].text));
        } catch(const std::exception&) {
            impl_->fields[index(Field::matrix_status)].text="Carrier search radius must be numeric";
            ++impl_->revision;return;
        }
        if(!automatic_acquisition) {
            search.fine_phase_search=acquisition=="fine";
            search.long_carrier_wander_hz=0.;
        }
        const auto maximum_radius=profile.coded_mfsk&&search.wide_offset_guard_hz>0?
            profile.mfsk_frequency_bin_hz()*datapump::matrix::Profile::mfsk_max_side_bins:31.25;
        if(!std::isfinite(search.carrier_radius_hz)||search.carrier_radius_hz<0||search.carrier_radius_hz>maximum_radius) {
            impl_->fields[index(Field::matrix_status)].text="Carrier search radius must be from 0 through "+
                launch_command::format_number(maximum_radius)+" Hz";
            ++impl_->revision;return;
        }
        if(search.fine_phase_search&&profile.cells_per_tone!=1) {
            impl_->fields[index(Field::matrix_status)].text="Fine phase acquire currently supports one-cell tone geometry only";
            ++impl_->revision;return;
        }
        if(acquisition=="trajectories") {
            if(!long_tone) {
                report_error("Carrier trajectories require an extended tone hold. Select Coarse for this waveform.");
                return;
            }
            if(search.carrier_radius_hz==0) {
                report_error("Carrier trajectories require a carrier radius greater than 0 Hz.");
                return;
            }
            search.long_carrier_wander_hz=search.carrier_radius_hz;
        }
        if(search.long_carrier_wander_hz>search.carrier_radius_hz) {
            report_error("Carrier radius is below the automatic trajectory allowance. Restore the planned radius or choose a diagnostic acquisition mode.");
            return;
        }
        if(search.long_diffuse_projection&&(acquisition=="trajectories"||
           !datapump::matrix::long_diffuse_envelope(profile.iq_rate(),search.long_diffuse_doppler_hz,
               search.carrier_radius_hz,search.clock_tolerance_ppm))) {
            search.long_diffuse_projection=false;
            search.long_diffuse_translations=false;
            search.spread=true;
        }
        {
            const auto& aperture=impl_->fields[index(Field::matrix_energy_aperture)].text;
            const auto parsed=std::from_chars(aperture.data(),aperture.data()+aperture.size(),search.spread_bins);
            const auto limit=profile.coded_mfsk?datapump::matrix::Profile::mfsk_max_side_bins:16u;
            if(parsed.ec!=std::errc{}||parsed.ptr!=aperture.data()+aperture.size()||search.spread_bins<1||search.spread_bins>limit) {
                impl_->fields[index(Field::matrix_status)].text="Energy aperture must be from 1 through "+
                    std::to_string(limit)+" bins per side";
                ++impl_->revision;return;
            }
        }
        if(search.fine_phase_search) {
            double window_ms=0;
            try {window_ms=std::stod(impl_->fields[index(Field::matrix_start_window)].text);}
            catch(const std::exception&) {
                impl_->fields[index(Field::matrix_status)].text="Start search window must be numeric";
                ++impl_->revision;return;
            }
            if(!std::isfinite(window_ms)||window_ms<0||window_ms>20000) {
                impl_->fields[index(Field::matrix_status)].text="Start search window must be from 0 through 20000 ms";
                ++impl_->revision;return;
            }
            search.acquisition_window_samples=static_cast<unsigned>(std::llround(
                window_ms*profile.iq_rate_hz()/1000.));
        }
        try {
            search.clock_trial_ppm=static_cast<float>(std::stod(impl_->fields[index(Field::matrix_clock_trial)].text));
            search.drift_trial_hz_per_second=static_cast<float>(std::stod(impl_->fields[index(Field::matrix_drift_trial)].text));
        } catch(const std::exception&) {
            impl_->fields[index(Field::matrix_status)].text="Clock and drift trial limits must be numeric";
            ++impl_->revision;return;
        }
        if(!std::isfinite(search.clock_trial_ppm)||search.clock_trial_ppm<0||search.clock_trial_ppm>1000||
           !std::isfinite(search.drift_trial_hz_per_second)||search.drift_trial_hz_per_second<0||search.drift_trial_hz_per_second>1) {
            impl_->fields[index(Field::matrix_status)].text="Clock trial must be 0–1000 ppm and drift trial 0–1 Hz/s";
            ++impl_->revision;return;
        }
        if(aligned&&search.clock_trial_ppm>0) {
            impl_->fields[index(Field::matrix_status)].text="Clock trials require Blind UTC acquisition";
            ++impl_->revision;return;
        }
        if(aligned||search.fine_phase_search||search.clock_trial_ppm||search.drift_trial_hz_per_second)
            search.clock_tolerance_ppm=0;
        if(impl_->fields[index(Field::matrix_covariance_mode)].selected=="on") {
            try {
                search.diffuse_covariance_hz=static_cast<float>(std::stod(
                    impl_->fields[index(Field::matrix_covariance_width)].text));
                search.covariance_delay_ms=static_cast<float>(std::stod(
                    impl_->fields[index(Field::matrix_covariance_delay)].text));
            } catch(const std::exception&) {
                impl_->fields[index(Field::matrix_status)].text="Diffuse covariance width and delay must be numeric";
                ++impl_->revision;return;
            }
            if(!std::isfinite(*search.diffuse_covariance_hz)||*search.diffuse_covariance_hz<0||
               *search.diffuse_covariance_hz>100||!std::isfinite(search.covariance_delay_ms)||
               search.covariance_delay_ms<0||search.covariance_delay_ms>500) {
                impl_->fields[index(Field::matrix_status)].text="Diffuse covariance width must be 0–100 Hz and delay 0–500 ms";
                ++impl_->revision;return;
            }
        }
    }
    const auto channel=impl_->fields[index(Field::matrix_channel)].selected;
    const auto& model=impl_->fields[index(Field::matrix_simulation_model)].selected;
    const bool declared=pass||(source=="simulation"&&!preview&&!aligned&&model!="manual");
    datapump::matrix::Simulation simulation;
    std::uint64_t scheduled_address=0;
    simulation.channel=channel=="flat"?datapump::matrix::Channel::flat:
        channel=="two-ray"?datapump::matrix::Channel::two_ray:
        channel=="bounded"?datapump::matrix::Channel::bounded_rays:datapump::matrix::Channel::diffuse;
    if(source=="simulation"||preview) {
        try {
            if(!pass)simulation.block_en0_db=std::stod(impl_->fields[index(Field::matrix_en0)].text);
            simulation.cover_power_ratio=pass||impl_->on_satellite?0:
                std::stod(impl_->fields[index(Field::matrix_cover_ratio)].text);
            if(!preview)simulation.arrival_seconds=std::stod(impl_->fields[index(Field::matrix_arrival)].text);
            if(!preview&&!declared) {
                simulation.carrier_hz=std::stod(impl_->fields[index(Field::matrix_carrier)].text);
                simulation.drift_hz_per_second=std::stod(impl_->fields[index(Field::matrix_drift)].text);
                simulation.spread_hz=std::stod(impl_->fields[index(Field::matrix_spread)].text);
                simulation.delay_ms=std::stod(impl_->fields[index(Field::matrix_delay)].text);
                simulation.clock_ppm=std::stod(impl_->fields[index(Field::matrix_clock)].text);
            }
        } catch(const std::exception&) {
            impl_->fields[index(Field::matrix_status)].text="Simulation channel settings must be numeric";
            ++impl_->revision;return;
        }
        if(declared) {
            try {
                const auto plan=pass?pass->link.plan:impl_->applied_link?*impl_->applied_link:
                    impl_->plan_for(impl_->accepted_link_settings,profile);
                datapump::matrix::apply_declared_simulation(simulation,plan,pass||model!="stationary");
                simulation.automatic_tuning=plan.requires_automatic_tuning;
                if(!pass&&model=="restart") {
                    const auto word=profile.mean_word_seconds();
                    const auto& oscillator=*simulation.oscillators;
                    if(oscillator.tuned_rf_error_hz)
                        throw std::invalid_argument("A full radio restart can invalidate the declared RX tuning. Use Declared or select Auto tuned RX error.");
                    const bool independent=!oscillator.shared_reference&&oscillator.rf_bound_ppm>0.&&oscillator.shift_hz!=0.;
                    simulation.radio_restart=datapump::matrix::SimulationRadioRestart{
                        3.*word/8.,word/4.,independent?-.95:0.,independent?.95:0.};
                }
            } catch(const std::exception& error) {
                report_error(std::string("Cannot use the declared simulation model: ")+error.what());
                return;
            }
        }
        const auto& seed_text=impl_->fields[index(Field::matrix_seed)].text;
        const auto seed_parse=std::from_chars(seed_text.data(),seed_text.data()+seed_text.size(),simulation.seed);
        if(!preview&&(seed_parse.ec!=std::errc{}||seed_parse.ptr!=seed_text.data()+seed_text.size())) {
            impl_->fields[index(Field::matrix_status)].text="Propagation seed must be a nonnegative integer";
            ++impl_->revision;return;
        }
        if(!preview&&!aligned&&search.clock_sync)
            simulation.capture_clock_offset=search.clock_sync->simulated_offset(simulation.seed);
        if(!preview&&simulation.channel==datapump::matrix::Channel::flat&&(simulation.delay_ms!=0||simulation.spread_hz!=0)) {
            impl_->fields[index(Field::matrix_status)].text="Flat channel requires 0 ms excess delay and 0 Hz Doppler width";
            ++impl_->revision;return;
        }
        if(!preview&&aligned&&(simulation.arrival_seconds!=0||simulation.carrier_hz!=0||
                     simulation.drift_hz_per_second!=0||simulation.clock_ppm!=0)) {
            impl_->fields[index(Field::matrix_status)].text=
                "Aligned diagnostic requires zero arrival, carrier, drift, and clock errors";
            ++impl_->revision;return;
        }
        if(!std::isfinite(simulation.cover_power_ratio)||simulation.cover_power_ratio<0||simulation.cover_power_ratio>16) {
            impl_->fields[index(Field::matrix_status)].text=
                "Simulation cover power ratio must be from 0 through 16 (linear); 0 is Off";
            ++impl_->revision;return;
        }
        if((long_tone||profile.coded_mfsk)&&simulation.cover_power_ratio>0) {
            report_error(profile.coded_mfsk?"Coded MFSK simulation requires zero cover power.":
                                   "Long-tone simulation requires zero cover power.");
            return;
        }
        if(!pass&&!impl_->on_satellite&&impl_->fields[index(Field::matrix_helper_tx)].selected=="on") {
            if(profile.position_pool!=datapump::matrix::PositionPool::hf_guarded_128||
               profile.nominal_shift_hz!=0||profile.hopping) {
                impl_->fields[index(Field::matrix_status)].text=
                    "Experimental Helper transmission requires the unshifted, non-hopping guarded pool";
                ++impl_->revision;return;
            }
            try {
                datapump::matrix::HelperTransmit helper;
                helper.lead_seconds=std::stod(impl_->fields[index(Field::matrix_helper_lead)].text);
                helper.tail_seconds=std::stod(impl_->fields[index(Field::matrix_helper_tail)].text);
                helper.high_pilot_to_data_db=std::stod(impl_->fields[index(Field::matrix_helper_high_db)].text);
                if(impl_->fields[index(Field::matrix_helper_aux_mode)].selected=="on")
                    helper.auxiliary_to_data_db=std::stod(impl_->fields[index(Field::matrix_helper_aux_db)].text);
                else helper.auxiliary_to_data_db.reset();
                helper.validate();
                if(!preview&&aligned&&helper.lead_seconds!=0)
                    throw std::invalid_argument("Aligned diagnostic requires zero Helper lead");
                simulation.helper=helper;
            } catch(const std::exception& error) {
                impl_->fields[index(Field::matrix_status)].text=std::string("Invalid Matrix Helper settings: ")+error.what();
                ++impl_->revision;return;
            }
        }
        try {
            if(pass)apply_transfer(simulation,*pass);
            else simulation.scheduled_data_utc=datapump::matrix::utc_data_start_at_or_after(
                std::chrono::time_point_cast<std::chrono::nanoseconds>(virtual_radio::now()),
                profile);
            scheduled_address=datapump::matrix::utc_transmit_word_address(profile,*simulation.scheduled_data_utc,0);
        } catch(const std::exception& error) {report_error(error.what());return;}
    }
    std::optional<datapump::matrix::RadioPower> radio_power;
    const bool live_helper_selected=!impl_->on_satellite&&impl_->fields[index(Field::matrix_helper_live_tx)].selected=="on";
    if(transmit&&source=="live"&&live_helper_selected) {
        if(impl_->fields[index(Field::matrix_radio_mode)].selected!="calibrated") {
            impl_->fields[index(Field::matrix_status)].text=
                "Live Helper transmission requires Radio calibration On; the existing amplitude path cannot transmit Helper";
            ++impl_->revision;return;
        }
        if(profile.position_pool!=datapump::matrix::PositionPool::hf_guarded_128||profile.nominal_shift_hz!=0) {
            impl_->fields[index(Field::matrix_status)].text=
                "Live Helper transmission requires the HF guarded pool and zero nominal shift";
            ++impl_->revision;return;
        }
    }
    if(transmit&&source=="live"&&!(impl_->on_satellite&&impl_->satellites.fm_audio())&&
       impl_->fields[index(Field::matrix_radio_mode)].selected=="calibrated") {
        const auto fsk=impl_->applied_fsk_watts?impl_->applied_fsk_watts:impl_->declared_fsk_watts();
        const auto cover=impl_->on_satellite?std::optional{0.}:unit_value_to_watts(impl_->fields[index(Field::matrix_radio_cover)].text,
            impl_->fields[index(Field::matrix_radio_cover_unit)].selected,true);
        const auto reference=unit_value_to_watts(impl_->fields[index(Field::matrix_radio_reference)].text,
            impl_->fields[index(Field::matrix_radio_reference_unit)].selected,false);
        if(!fsk||!cover||!reference||!std::isfinite(*fsk)||!std::isfinite(*cover)||
           !std::isfinite(*reference)||*fsk<=0||*cover<0||*reference<=0) {
            impl_->fields[index(Field::matrix_radio_readout)].text=
                "Enter positive FSK power and radio PEP reference, and nonnegative cover power in W, mW, or dBm.";
            impl_->fields[index(Field::matrix_status)].text="Radio calibration inputs are invalid";
            ++impl_->revision;return;
        }
        if((long_tone||profile.coded_mfsk)&&*cover>0) {
            report_error(profile.coded_mfsk?"Coded MFSK transmission requires zero cover power.":
                                   "Long-tone transmission requires zero cover power.");
            return;
        }
        datapump::matrix::RadioPower power{*fsk,*cover,*reference};
        if(live_helper_selected) {
            try {
                datapump::matrix::HelperTransmit helper;
                helper.lead_seconds=std::stod(impl_->fields[index(Field::matrix_helper_lead)].text);
                helper.tail_seconds=std::stod(impl_->fields[index(Field::matrix_helper_tail)].text);
                helper.high_pilot_to_data_db=std::stod(impl_->fields[index(Field::matrix_helper_high_db)].text);
                if(impl_->fields[index(Field::matrix_helper_aux_mode)].selected=="on")
                    helper.auxiliary_to_data_db=std::stod(impl_->fields[index(Field::matrix_helper_aux_db)].text);
                else helper.auxiliary_to_data_db.reset();
                helper.validate();
                power.helper=helper;
                power.helper_stray_limit_db=std::stod(impl_->fields[index(Field::matrix_helper_stray_limit)].text);
                if(!std::isfinite(power.helper_stray_limit_db))throw std::invalid_argument("stray limit must be finite");
            } catch(const std::exception& error) {
                impl_->fields[index(Field::matrix_radio_readout)].text=
                    std::string("Invalid Live Helper calibration settings: ")+error.what();
                impl_->fields[index(Field::matrix_status)].text="Live Helper settings are invalid";
                ++impl_->revision;return;
            }
        }
        radio_power=std::move(power);
    }
    if(transmit||source=="simulation"||preview) {
        simulation.carrier=impl_->console_carrier();
        if(radio_power)radio_power->carrier=simulation.carrier;
    }
    auto words=std::vector<std::uint16_t>{};
    unsigned inter_message_quiet_slots=0;
    try {
        if(pass) {
            inter_message_quiet_slots=pass->repeats?pass->quiet:0;
            words=pass->repeats?datapump::matrix::acquisition_train(impl_->pass_words,pass->repeats,
                inter_message_quiet_slots,impl_->pass_private):
                impl_->satellites.paired_next()?impl_->pass_words:std::move(impl_->pass_words);
        } else if(command==Command::matrix_transmit&&!impl_->queued_words.empty()) {
            words=std::exchange(impl_->queued_words,{});
            inter_message_quiet_slots=std::exchange(impl_->queued_inter_message_quiet_slots,0);
        } else if(preview) {
            words=impl_->compose_message();
        } else if(command==Command::matrix_transmit||source=="simulation") {
            words=impl_->compose_transmission(inter_message_quiet_slots);
        }
    } catch(const std::exception& error) {report_error(error.what());return;}
    if(profile.mfsk_message_words) {
        if(!profile.coded_mfsk||profile.fhss.enabled()) {
            report_error("Agreed MFSK spans require fixed-frequency coded MFSK");return;
        }
        if(noise) {report_error("Agreed MFSK spans cannot be used for noise transmission");return;}
        if(!pass&&impl_->preamble_repeats()) {
            report_error("Agreed MFSK spans require Lead-in repeats Off");return;
        }
        const auto data_words=static_cast<unsigned>(words.size()-
            std::ranges::count(words,datapump::matrix::quiet_transmit_slot));
        if((transmit||source=="simulation")&&data_words<profile.mfsk_message_words) {
            report_error("Draft has "+std::to_string(data_words)+" DATA words. Fill the first "+
                std::to_string(profile.mfsk_message_words)+"-word span or agree on Auto or a shorter span.");return;
        }
    }
    std::vector<Impl::ExpectedSimulationWord> expected_words;
    std::vector<std::uint64_t> expected_closures;
    if(source=="simulation"&&command==Command::matrix_start) {
        simulation.inter_message_quiet_slots=inter_message_quiet_slots;
        try {
            const auto address_at=[&](std::size_t word) {
                return datapump::matrix::utc_transmit_word_address(profile,*simulation.scheduled_data_utc,word);
            };
            std::size_t payload_begin=0;
            if(simulation.automatic_tuning) {
                const auto last_quiet=std::find(words.rbegin(),words.rend(),datapump::matrix::quiet_transmit_slot);
                if(last_quiet!=words.rend())payload_begin=static_cast<std::size_t>(last_quiet.base()-words.begin());
            }
            expected_words.reserve(words.size());
            for(std::size_t i=payload_begin;i<words.size();++i) {
                if(words[i]!=datapump::matrix::quiet_transmit_slot)
                    expected_words.push_back({address_at(i),words[i]});
                else if(i+1<words.size()&&words[i+1]!=datapump::matrix::quiet_transmit_slot)
                    expected_closures.push_back(address_at(i));
            }
            expected_closures.push_back(address_at(words.size()+search.quiet_slots-1));
        } catch(const std::exception& error) {report_error(error.what());return;}
    }
    const auto playback_gain=transmit?
        audio_controls::volume_gain(impl_->fields[index(Field::matrix_volume)].selected):1.0;
    const auto selected_workspace_percent=impl_->configured_workspace_percent();
    std::optional<datapump::Crypto> key;
    if(scheduled)key=impl_->scheduled_tx->key;
    else if(!noise&&impl_->selected_key)key=impl_->selected_key();
    if(!noise&&!key) {
        impl_->fields[index(Field::matrix_status)].text="Select a loaded waveform key before starting Matrix";
        ++impl_->revision;return;
    }
    if(profile.fhss.enabled()&&key&&simulation.scheduled_data_utc&&!preview&&source=="simulation")
        impl_->show_fhss(profile,&*key,simulation.scheduled_data_utc);
    if(transmit&&source=="simulation") {
        impl_->fields[index(Field::matrix_status)].text="Transmit is available in Live audio mode";
        ++impl_->revision;return;
    }
    if(!duplex_tx&&!impl_->transmit_worker&&((source=="live"&&command==Command::matrix_start)||transmit)) {
        if(!impl_->acquire_audio||!impl_->acquire_audio()) {
            impl_->fields[index(Field::matrix_status)].text="Waiting for the audio device to become available";
            if(command==Command::matrix_start) {
                impl_->live_start_pending=true;
                impl_->retry_live_at=std::chrono::steady_clock::now()+std::chrono::seconds(1);
            }
            ++impl_->revision;return;
        }
    }
    if(transmit&&impl_->on_satellite&&source=="live"&&
       !impl_->satellites.begin_transmit(impl_->applied_fsk_watts.value_or(0),profile,
            scheduled&&impl_->tx_log?impl_->tx_log->meters:nullptr)) {
        const std::string message="IC-7100 TX power or USB drive could not be verified. Check the radio and playback level.";
        impl_->satellites.error(message);report_error(message);
        return;
    }
    // A retained PEP reference can get us as far as restoring AF from USB IF.
    // Before creating a playback worker, compare the new hardware readback.
    if(transmit&&impl_->automatic_satellite_calibration()&&!impl_->satellite_calibration_current()) {
        impl_->satellites.end_transmit(impl_->tx_log?&impl_->tx_log->observation:nullptr);
        if(impl_->tx_log)impl_->tx_log->station_fault=true;
        const std::string message="Radio PEP setting changed at preflight. Verify the reference and choose Apply + PEP.";
        impl_->satellites.error(message);report_error(message);
        return;
    }
    impl_->error.clear();
    if(transmit) {
        impl_->pending_playback_has_text=!noise&&impl_->editor_mode()=="text";
        impl_->pending_virtual_send=!noise&&!scheduled&&impl_->live_selected();
        impl_->pending_playback_text=impl_->pending_playback_has_text?
            impl_->fields[index(Field::matrix_message_text)].text:std::string{};
        impl_->pending_playback_bits=!noise?
            static_cast<std::uint64_t>(words.size()-std::ranges::count(words,datapump::matrix::quiet_transmit_slot))*10:0;
        impl_->pending_virtual_endpoint=impl_->pending_virtual_send?
            datapump::virtual_radio::endpoint():std::shared_ptr<datapump::virtual_radio::Endpoint>{};
        impl_->transmit_console_link=impl_->console_link(profile,pass);
        impl_->transmit_frames.store(0,std::memory_order_relaxed);
        impl_->transmit_total_frames.store(0,std::memory_order_release);
        impl_->transmit_fhss_active=profile.fhss.enabled();
        impl_->transmit_fhss_position.reset();
        if(impl_->transmit_fhss_active&&std::ranges::find(words,datapump::matrix::quiet_transmit_slot)!=words.end())
            impl_->transmit_fhss_words=words;
        impl_->transmit_worker=true;
        impl_->noise_worker=noise;
    } else {
        impl_->operation_console_link=impl_->console_link(profile,pass);
        if(command==Command::matrix_start)impl_->operation_workspace.clear();
        impl_->running=true;
        impl_->discard_receive_output=false;
        impl_->operation_started=Impl::ReplayClock::now();
        impl_->simulated_frames=impl_->simulation_total_frames=0;
        impl_->preview_run=command==Command::matrix_preview;
        impl_->terminal_status.clear();
        impl_->live_listener=command==Command::matrix_start&&source=="live";
        impl_->live_ready=false;
    }
    if(command==Command::matrix_start) {
        impl_->clear_replay();
        impl_->simulation_run=source=="simulation";
        if(impl_->simulation_run) {
            impl_->applied_simulation_description=simulation_description(simulation,search,acquisition,
                impl_->simulation_search_edited||impl_->fields[index(Field::matrix_covariance_mode)].selected=="on");
            impl_->fields[index(Field::matrix_simulation_applied)].text=impl_->applied_simulation_description;
            impl_->simulation_words=std::move(expected_words);
            impl_->simulation_closing_addresses=std::move(expected_closures);
            impl_->simulation_automatic_tuning=simulation.automatic_tuning;
            impl_->simulation_tuning.reset();
            // The fallback estimates the next key bucket from the previous
            // DATA. Exact calendars identify quiet on a single address.
            impl_->simulation_quiet_address_tolerance=
                profile.utc_uniform_calendar()&&!profile.utc_exact_calendar()?1u:0u;
        }
        if(!impl_->preserve_history_next_start) {
            impl_->completed_messages=impl_->pass_end_completed_messages=0;
            impl_->pending.clear();
            impl_->fields[index(Field::matrix_results)].text="No recovered words or completion receipts";
        }
        impl_->preserve_history_next_start=false;
        // Each new capture has a fresh sample origin. Retain message records
        // across half-duplex pauses without reusing a stale diagnostic timeline.
        ++impl_->receive_generation;
        impl_->result_events.clear();
        impl_->open_message_ordinal.reset();
        impl_->pending_capture.clear();
        impl_->captured_through=0;
        impl_->begin_processing(search.compute,long_tone,impl_->simulation_run);
        impl_->begin_virtual_rx_evidence();
        impl_->waterfall.clear(impl_->live_selected());
        impl_->live_calendars.clear();
        impl_->display_calendar=0;
        if(!alternatives.empty()) {
            impl_->live_calendars.push_back({profile,search});
            impl_->live_calendars.insert(impl_->live_calendars.end(),alternatives.begin(),alternatives.end());
        }
        impl_->waterfall.set_follow(true);
        impl_->move_history(0);
        const auto guard_hz=double(search.carrier_radius_hz)+search.wide_offset_guard_hz+
            (profile.hopping?6*profile.bin_spacing_hz():0.);
        const auto declared_slew=impl_->applied_link?
            impl_->applied_link->declared_oscillators.carrier_slew_hz_per_second.value_or(0.):0.;
        const auto search_slew=std::max(double(search.drift_trial_hz_per_second),
            double(search.carrier_slew_hz_per_second.value_or(0.f)));
        impl_->waterfall.configure_profile(profile,guard_hz,source=="simulation"&&(long_tone||profile.sub9()||profile.coded_mfsk),
                                           std::max(declared_slew,search_slew));
        if(impl_->simulation_run)impl_->waterfall.begin_replay({});
        impl_->refresh_processing();
        ++impl_->bitmap_revision;
        if(source=="simulation") {
            impl_->messages.reset_history(impl_->signals(),impl_->signal_detail());
        } else impl_->messages.reset_pending(impl_->signals(),impl_->signal_detail());
        impl_->messages.set_capture_key(*key,search.quiet_slots);
        impl_->messages.set_shellcode(impl_->shellcode,impl_->signals(),impl_->signal_detail());
        impl_->refresh_decision();
    }
    if(transmit||(command==Command::matrix_start&&impl_->simulation_run)) {
        impl_->transmit_is_simulated=!transmit;
        impl_->simulation_output_active=!transmit;
        auto& scope_view=impl_->fields[index(Field::matrix_scope_view)];
        scope_view.selected=duplex_tx?"transmit":"tones";
        scope_view.enabled=duplex_tx;
        impl_->pending_transmit.clear();
        impl_->pending_transmit_tones.clear();
        impl_->transmit_tones.clear();
        impl_->transmit_tone_limit=profile.tone_count()*6/5+Waterfall::history_capacity+2;
        impl_->transmit_waterfall.clear(true);
        auto transmit_plot_profile=profile;
        transmit_plot_profile.wide_if_capture=false;
        transmit_plot_profile.wide_eme_capture=false;
        impl_->transmit_waterfall.configure_profile(transmit_plot_profile);
        impl_->move_history(0);
        ++impl_->bitmap_revision;
        impl_->refresh_decision();
    }
    if(transmit) {
        const auto seconds=static_cast<double>(profile.max_word_samples())*search.quiet_slots/profile.iq_rate_hz();
        impl_->transmit_quiet_duration=std::chrono::ceil<Impl::ReplayClock::duration>(std::chrono::duration<double>(seconds));
        if(!duplex_tx)impl_->messages.reset_pending(impl_->signals(),impl_->signal_detail());
    }
    // An automatic half-duplex reopen must leave the playback result visible.
    if(!impl_->live_listener||transmit||Impl::ReplayClock::now()>=impl_->notice_until)
        impl_->fields[index(Field::matrix_status)].text=noise?
            (simulation.carrier?"Transmitting noise · public Amateur beacon":
             radio_power?"Transmitting calibrated random DATA":"Transmitting noise"):transmit?
            "Transmitting "+std::to_string(words.size()-std::ranges::count(words,datapump::matrix::quiet_transmit_slot))+
            " ten-bit words":command==Command::matrix_preview?
            "Generating expected emitted TX composite preview":source=="simulation"?
            "Matrix simulation running":"Opening live audio";
    if(transmit&&radio_power)
        impl_->fields[index(Field::matrix_radio_readout)].text=noise?
            "Checking and transmitting calibrated random DATA…":"Checking and transmitting the calibrated composite…";
    auto courtesy=transmit&&impl_->on_satellite?
        impl_->satellites.transmit_power(noise,
            ic7100_satellite_drive_allowed(true,playback_gain,radio_power.has_value())):
        datapump::matrix::TransmitPower{};
    if(scheduled) {
        impl_->scheduled_profile=profile;
        if(impl_->tx_log) {
            auto& log=*impl_->tx_log;
            log.prepared_utc=impl_->satellite_clock();
            log.grid_seconds=pass->grid_seconds();
            log.playback_gain=playback_gain;
            log.courtesy_percent=static_cast<unsigned>(courtesy.current());
            log.automatic_courtesy=bool(courtesy.automatic);
            if(const auto power=ui::satellite_power_selection(impl_->fields[index(Field::satellite_power)].selected))
                log.automatic_power=power->automatic();
        }
        const auto deadline=datapump::matrix::UtcTime{std::chrono::floor<std::chrono::nanoseconds>(
            std::chrono::duration<double>(pass->latest_end_utc))};
        courtesy.window=datapump::matrix::TransmitWindow{pass->opening,deadline,0,
            impl_->satellites.tx_audio_offsets(),impl_->scheduled_tx->launch_authorized};
        courtesy.observe_data_start=[state=impl_.get()](datapump::matrix::UtcTime when) {
            std::lock_guard lock(state->mutex);
            state->pending_data_start=when;
        };
    }
    datapump::matrix::ReceiveCalibration calibration;
    if(command==Command::matrix_start&&source=="live") {
        if(exclusive_audio&&impl_->receive_calibration)calibration=impl_->receive_calibration();
        else if(!exclusive_audio&&!impl_->on_satellite&&!impl_->external_satellite)
            calibration=impl_->manual_calibration;
    }
    auto receive_tuning=impl_->on_satellite&&source=="live"&&!transmit?
        impl_->satellites.matrix_tuning():audio::ReceiveTuning{};
    if(console_if)
        receive_tuning=datapump::matrix::console_if_tuning(std::move(console_if),profile);
    const bool record_eligible=!transmit&&!preview&&source=="live"&&impl_->on_satellite&&
        profile.satellite_channel&&key&&!key->has_private_confidentiality();
    std::shared_ptr<ReceiveRecording> recording_session;
    std::uint64_t record_id=0;
    if(record_eligible)try {
        if(impl_->receive_recording) {
            const auto previous=impl_->receive_recording->status();
            if(!previous.empty())impl_->fields[index(Field::matrix_recording_status)].text=previous;
            if(!impl_->receive_recording->finished()) {
                if(impl_->retiring_recordings.size()>=2)
                    throw std::runtime_error("Previous pass recordings are still saving");
                impl_->retiring_recordings.emplace_back(impl_->recording_id,impl_->receive_recording);
            }
        }
        recording_session=std::make_shared<ReceiveRecording>(profile,search,std::filesystem::path{},
            RecordingConfiguration{calibration,alternatives,channels,exclusive_audio});
        impl_->receive_recording=recording_session;
        record_id=++impl_->recording_id;
        if(std::exchange(impl_->recording_requested,false)) {
            impl_->recording_status_owner=record_id;
            recording_session->request(true);
        } else impl_->fields[index(Field::matrix_record_pass)].checked=false;
    } catch(const std::exception& error) {
        impl_->disarm_recording();
        impl_->fields[index(Field::matrix_recording_status)].text=std::string("Pass recording unavailable · ")+error.what();
    }
    auto operation=[state=impl_.get(),profile,search,alternatives=std::move(alternatives),
        source,simulation,words=std::move(words),device,command,calibration,
        exclusive_audio,channels,stream=impl_->capture_stream(!receive_tuning),
        sideband=receive_tuning?impl_->capture_stream(true,false):audio::CaptureMonitor{},
        tuning=std::move(receive_tuning),
        courtesy=std::move(courtesy),
        workspace_percent=selected_workspace_percent,
        radio_power,playback_gain,inter_message_quiet_slots,scheduled_address,noise,transmit,
        recording_session,record_id,
        borrowed_drive=impl_->borrowed_usb()&&impl_->external_satellite?impl_->satellite_drive:std::nullopt,
        key=std::move(key)](std::stop_token stop) mutable {
        datapump::matrix::RadioDriveReport radio_report;
        const auto observe_transmit=[state,transmit,stop,limit=source=="simulation"?Waterfall::history_capacity:std::size_t{32}]
                (datapump::matrix::CaptureRow row) {
            std::lock_guard lock(state->mutex);
            if(transmit?stop.stop_requested():state->discard_receive_output)return;
            if(state->pending_transmit.size()==limit) {
                state->pending_transmit.pop_front();
                state->pending_transmit.front().gap_before=true;
            }
            state->pending_transmit.push_back(std::move(row));
        };
        const auto observe_tones=[state,transmit,stop](datapump::matrix::ScopeTone tone) {
            std::lock_guard lock(state->mutex);
            if(transmit?stop.stop_requested():state->discard_receive_output)return;
            if(state->pending_transmit_tones.size()==state->transmit_tone_limit)
                state->pending_transmit_tones.pop_front();
            state->pending_transmit_tones.push_back(std::move(tone));
        };
        const auto observe_playback=[state](std::uint64_t supplied,std::uint64_t total) {
            state->transmit_frames.store(supplied,std::memory_order_relaxed);
            state->transmit_total_frames.store(total,std::memory_order_release);
        };
        const datapump::matrix::ObservePlaybackFhss observe_fhss=[state](const datapump::Crypto& key,
                const datapump::matrix::PlaybackFhssSchedule& schedule) {
            std::lock_guard lock(state->mutex);
            state->transmit_fhss_key=key;
            state->transmit_fhss_schedule=schedule;
            state->transmit_fhss_started=Impl::ReplayClock::now();
            state->transmit_fhss_position.reset();
        };
        if(radio_power)radio_report.calibrated_pep_watts=radio_power->calibrated_pep_watts;
        bool waveform_complete=false;
        std::shared_ptr<Ic7100PcmLease> borrowed_lease;
        const auto release_drive=[&](std::string error={}) {
            if(borrowed_lease&&!borrowed_lease->restore()) {
                if(!error.empty())error+=" · ";
                error+="Check IC-7100 PCM level. Mixer restoration failed.";
            }
            return error;
        };
        try {
            if(command==Command::matrix_start) {
                search.workspace_bytes=datapump::matrix::workspace_budget_bytes(workspace_percent);
                for(auto& alternative:alternatives)alternative.search.workspace_bytes=search.workspace_bytes;
                std::lock_guard lock(state->mutex);
                state->pending_operation_workspace=workspace_size_text(*search.workspace_bytes);
            }
            if(command==Command::matrix_preview) {
                datapump::matrix::TransmitPreviewOptions options;
                options.cover_ratio=simulation.cover_power_ratio;
                options.helper=simulation.helper;
                options.carrier=simulation.carrier;
                options.block_en0_db=simulation.block_en0_db;
                if(simulation.scheduled_data_utc)
                    options.utc_opening=datapump::matrix::utc_opening_address(*simulation.scheduled_data_utc,
                        profile);
                auto preview=std::make_shared<const datapump::matrix::TransmitPreview>(
                    datapump::matrix::preview_transmission(profile,*key,scheduled_address,words.front(),options,stop));
                std::lock_guard lock(state->mutex);
                if(!state->discard_receive_output)state->pending_preview=std::move(preview);
            } else if(transmit) {
                borrowed_lease=borrowed_drive?
                    borrowed_drive->prepare(device,playback_gain,radio_power.has_value()):nullptr;
                if(noise) {
                    datapump::matrix::transmit_noise(profile,device,.7f,radio_power,radio_report,stop,
                        observe_transmit,observe_tones,observe_playback,playback_gain,observe_fhss,
                        simulation.carrier,courtesy,channels);
                } else if(radio_power) {
                    datapump::matrix::transmit(profile,*key,0,words,device,*radio_power,
                        radio_report,stop,observe_transmit,observe_tones,observe_playback,playback_gain,
                        inter_message_quiet_slots,observe_fhss,courtesy,channels);
                } else {
                    datapump::matrix::transmit(profile,*key,0,words,device,
                        courtesy.fm_audio?datapump::matrix::fm::playback_amplitude:.7f,stop,
                        observe_transmit,observe_tones,observe_playback,playback_gain,inter_message_quiet_slots,observe_fhss,simulation.carrier,courtesy,channels);
                }
                // The provider must have returned normally, including drain.
                // A cancelled provider can also return after consuming only a
                // prefix. Progress alone never certifies successful playback.
                const auto total=state->transmit_total_frames.load(std::memory_order_acquire);
                waveform_complete=!noise&&total&&state->transmit_frames.load(std::memory_order_relaxed)==total;
                if(!noise&&!waveform_complete&&!stop.stop_requested())
                    throw std::runtime_error("Matrix audio stopped before the complete waveform was played.");
                if(radio_power) {
                    std::lock_guard lock(state->mutex);
                    state->pending_radio_report=Impl::PendingRadioReport{*radio_power,radio_report,courtesy.enabled()};
                }
            } else if(source=="simulation") {
                datapump::matrix::simulate(profile,*key,search,words,simulation,[state](datapump::matrix::SessionUpdate update) {
                    std::lock_guard lock(state->mutex);
                    if(!state->discard_receive_output)state->pending.push(std::move(update));
                },stop,observe_transmit,observe_tones,[state](datapump::matrix::CaptureRow row) {
                    std::lock_guard lock(state->mutex);
                    if(!state->discard_receive_output)
                        state->replay_captures.push_back(std::make_shared<const datapump::matrix::CaptureRow>(std::move(row)));
                });
            } else {
                const auto record_status=[&](std::string status) {
                    if(status.empty())return;
                    std::lock_guard lock(state->mutex);
                    state->pending_recording_status=std::pair{record_id,std::move(status)};
                };
                const auto finish_recording=[&] {
                    if(recording_session) {
                        recording_session->request_finish();
                        record_status(recording_session->status());
                    }
                };
                auto end_stage=datapump::matrix::ReceiveStage::unknown;
                try {
                datapump::matrix::listen(profile,*key,search,device,[state,recording_session,record_id](datapump::matrix::SessionUpdate update) {
                    if(recording_session)recording_session->update(update);
                    const auto status=recording_session?recording_session->status():std::string{};
                    std::lock_guard lock(state->mutex);
                    if(!status.empty())state->pending_recording_status=std::pair{record_id,status};
                    if(!state->discard_receive_output)state->pending.push(std::move(update));
                },[state] {
                    std::lock_guard lock(state->mutex);
                    if(!state->discard_receive_output)state->live_ready_event=true;
                },stop,[state](datapump::matrix::CaptureRow row) {
                    std::lock_guard lock(state->mutex);
                    if(state->discard_receive_output)return;
                    constexpr std::size_t max_pending_rows=32;
                    if(state->pending_capture.size()==max_pending_rows) {
                        state->pending_capture.pop_front();
                        state->pending_capture.front().gap_before=true;
                    }
                    state->pending_capture.push_back(std::move(row));
                },stream,exclusive_audio,tuning,channels,calibration,alternatives,sideband,
                recording_session?datapump::matrix::RecordCapture{[recording_session](const datapump::matrix::RecordedCapture& block) {
                    recording_session->audio(block);
                }}:datapump::matrix::RecordCapture{},nullptr,recording_session?&end_stage:nullptr);
                } catch(const datapump::matrix::CaptureOverflow&) {
                    if(recording_session)recording_session->ending(stop.stop_requested()?
                        ReceiveEndReason::cancelled_with_capture_overflow:ReceiveEndReason::capture_overflow,end_stage);
                    finish_recording();throw;
                } catch(...) {
                    if(recording_session)recording_session->ending(
                        end_stage==datapump::matrix::ReceiveStage::stopped?ReceiveEndReason::cancelled:
                        stop.stop_requested()?ReceiveEndReason::cancelled_with_receive_error:
                            ReceiveEndReason::receive_error,end_stage);
                    finish_recording();throw;
                }
                if(recording_session)recording_session->ending(stop.stop_requested()?
                    ReceiveEndReason::cancelled:ReceiveEndReason::completed,end_stage);
                finish_recording();
            }
            const auto drive_error=release_drive();
            std::lock_guard lock(state->mutex);
            if(transmit)state->pending_playback=Impl::PlaybackResult{
                stop.stop_requested(),drive_error,waveform_complete};
            else {
                state->terminal_status=stop.stop_requested()?"Cancelled":
                    command==Command::matrix_preview?"Expected TX preview generated · no propagation or receiver decision":"Matrix operation completed";
                state->running.store(false);
            }
        } catch(const std::exception& error) {
            if(recording_session)recording_session->request_finish();
            const auto message=release_drive(stop.stop_requested()?"":error.what());
            std::lock_guard lock(state->mutex);
            if(!stop.stop_requested()&&dynamic_cast<const datapump::matrix::CaptureOverflow*>(&error))
                state->pending_receive_overflow=true;
            if(radio_power) {
                if(radio_report.status.empty())radio_report.status=error.what();
                state->pending_radio_report=Impl::PendingRadioReport{*radio_power,std::move(radio_report),courtesy.enabled()};
            }
            if(transmit)state->pending_playback=Impl::PlaybackResult{
                stop.stop_requested(),message,waveform_complete};
            else {
                state->terminal_status=stop.stop_requested()?"Cancelled":error.what();
                state->running.store(false);
            }
        }
    };
    try {
        auto& task=transmit?impl_->playback:impl_->worker;
        task=datapump::execution::Task(std::move(operation));
    } catch(const std::exception& error) {
        if(recording_session)recording_session->request_finish();
        std::lock_guard lock(impl_->mutex);
        if(transmit)impl_->pending_playback=Impl::PlaybackResult{false,error.what()};
        else {impl_->terminal_status=error.what();impl_->running=false;}
    }
    ++impl_->revision;
}
std::optional<std::string_view> Controller::transmit_blocker(Command command) const {
    const auto& p=*impl_;
    const bool primary=command==Command::matrix_run_operation&&p.live_selected();
    const bool schedule=command==Command::satellite_schedule;
    const bool noise=command==Command::matrix_transmit_noise;
    if(!primary&&!schedule&&!noise&&command!=Command::matrix_transmit)return std::nullopt;
    if(p.pass_replay_mode)return "Recorded pass replay is active. Choose Live receive to return to the station.";

    const auto& operation=p.fields[index(Field::satellite_operation)].selected;
    if(p.on_satellite&&operation=="so50-tone")return "Switch from SO-50 arm tone to Track Matrix to send data.";
    if((primary||schedule)&&p.satellites.placement_pending())
        return "Finish placing the station on the map and apply its location.";
    if(schedule&&p.satellites.geo_only())return "GEO has no upcoming pass to schedule. Use Transmit for live operation.";
    if(p.satellites.pending()&&(schedule||primary||p.scheduled_tx))
        return "A satellite operation is scheduled. Wait for it to finish or cancel it.";

    // A live satellite action plans its own link instead of using the Console link draft.
    if(schedule||(primary&&p.on_satellite)) {
        if(!p.on_satellite)return "Open the Satellite tab to schedule transmission.";
        if(!p.live_selected())return "Select Live audio to schedule a satellite transmission.";
        if(operation=="maintain"||(schedule&&operation!="track"))
            return "Select Track Matrix to schedule a satellite transmission.";
        if(!p.preset_available()) {
            if(!p.selected||p.closing)return "Select Matrix Modem to transmit.";
            if(p.suite_active())return "Wait for the Matrix test suite to finish.";
            if(transmitting())return "Wait for the current transmission to finish.";
            return "Wait for the active Matrix operation to finish.";
        }
        if(p.pending_file||p.preparing_file)return "Wait for the file operation to finish.";
        if(p.editor_mode()=="bits")return "Select a text or file message for satellite transmission.";
        if(!p.channel_ready())return Impl::invalid_channel;
        return p.draft_blocker();
    }

    if(p.waiting_for_target())return "Wait for the satellite target to become available.";
    // The noise button doubles as Stop. It must remain available during playback.
    if(noise&&p.noise_active())
        return enabled(Command::matrix_cancel)?"":"Wait until the noise transmission can be stopped.";
    if(p.borrowed_usb()) {
        if(p.station_device->empty())return "Select a connected USB audio device for transmission.";
        if(!p.station_can_play)return Impl::station_rx_only;
    }
    if(!p.live_selected())return p.simulation_only?"Live transmission is unavailable in this simulation-only session.":
        "Select Live audio or Live duplex audio to transmit.";
    if(p.suite_active())return "Wait for the Matrix test suite to finish.";
    if(transmitting())return "Wait for the current transmission to finish.";
    if(p.running?!p.live_listener:p.worker.joinable())return "Wait for the current Matrix operation to finish.";
    if(p.duplex_selected()&&!listening())return "Start the duplex receiver before transmitting.";
    if(const auto reason=p.link_transmit_blocker();!reason.empty())return reason;
    if(!noise) {
        if(const auto reason=p.draft_blocker();!reason.empty())return reason;
    }
    if(p.tx_quiet_wait(Impl::ReplayClock::now()))return "Wait for the transmit quiet interval to end.";
    return std::string_view{};
}
std::string Controller::transmit_disabled_reason(Command command) const {
    return std::string(transmit_blocker(command).value_or(std::string_view{}));
}
bool Controller::enabled(Command command) const {
    if(command==Command::matrix_replay_pass) {
#ifdef __EMSCRIPTEN__
        return false;
#else
        return impl_->selected&&impl_->on_satellite&&!impl_->closing&&!impl_->suite_active()&&
            !station_armed()&&!impl_->pending_file&&!impl_->private_ready()&&
            (impl_->pass_replay_mode||!impl_->running||impl_->live_listener);
#endif
    }
    if(impl_->pass_replay_mode) {
        if(command==Command::matrix_cancel)return impl_->running||impl_->pending_pass_replay.has_value()||impl_->pass_replay_prepared.load();
        if(command!=Command::matrix_previous&&command!=Command::matrix_next&&command!=Command::matrix_follow&&
           command!=Command::matrix_zoom_in&&command!=Command::matrix_zoom_out&&
           command!=Command::matrix_toggle_signal_text&&command!=Command::matrix_previous_text_page&&
           command!=Command::matrix_next_text_page&&command!=Command::matrix_delete_signal)
            return false;
    }
    if(const auto reason=transmit_blocker(command))return reason->empty();
    if(impl_->on_satellite&&impl_->fields[index(Field::satellite_operation)].selected=="so50-tone"&&
       (command==Command::matrix_run_operation||command==Command::matrix_start))return false;
    if(command==Command::satellite_follow)return impl_->on_satellite&&!impl_->closing;
    if(command==Command::matrix_run_operation&&impl_->satellites.placement_pending())return false;
    if(command==Command::satellite_pick_tx)
        return impl_->on_satellite&&!impl_->closing&&!impl_->satellites.pending()&&!transmitting()&&
            impl_->satellites.can_pick_tx();
    if(command==Command::satellite_apply_tx||command==Command::satellite_pick_rx||command==Command::satellite_apply_rx)
        return impl_->on_satellite&&!impl_->closing&&!impl_->satellites.pending()&&!transmitting();
    if(impl_->satellites.pending()) {
        if(command==Command::matrix_cancel)return true;
        if(impl_->scheduled_tx) {
            if(command==Command::satellite_set_site)return !transmitting()&&impl_->automatic_satellite_calibration();
            if(command==Command::matrix_start)return !impl_->running&&!impl_->worker.joinable()&&!impl_->queued_transmit&&
                (!impl_->transmit_worker||impl_->duplex_selected());
            if(command==Command::matrix_preview||command==Command::matrix_replay||
               command==Command::matrix_use_text_draft||command==Command::matrix_use_bits_draft||
               command==Command::matrix_fhss_apply||command==Command::matrix_load_link_command||
               selected_suite(command))return false;
        }
        if(command==Command::matrix_run_operation||command==Command::matrix_start||
           command==Command::matrix_attach_file||command==Command::matrix_file_draft||
           command==Command::satellite_listen||
           (command>=Command::satellite_set_site&&command<=Command::satellite_save))return false;
    }
    if(command==Command::satellite_listen)
        return impl_->selected&&!impl_->closing&&!transmitting()&&!impl_->suite_active();
    if(command==Command::satellite_show_pass||command==Command::satellite_show_model)
        return impl_->selected&&!impl_->closing;
    if(command==Command::satellite_show_calibration||command==Command::satellite_reset_calibration)
        return impl_->selected&&!impl_->closing&&!transmitting()&&!impl_->satellites.pending()&&
            impl_->fields[index(Field::satellite_orbit)].selected!="geo"&&
            (command!=Command::satellite_reset_calibration||impl_->fields[index(Field::satellite_trim_target)].visible);
    if(command==Command::satellite_set_site)return impl_->selected&&!impl_->closing&&!transmitting();
    if(command>=Command::satellite_open&&command<=Command::satellite_save) {
#ifdef __EMSCRIPTEN__
        if(command==Command::satellite_save||command==Command::satellite_reload)return false;
#endif
        return impl_->managing_predictions&&!impl_->closing&&!transmitting()&&
               !suspending()&&!impl_->pending_file;
    }
    if((command==Command::matrix_load_link_command||command==Command::matrix_fhss_apply)&&impl_->satellite_carrier)return false;
    if(command==Command::matrix_toggle_signal_text)return impl_->messages.has_text();
    if(command==Command::matrix_previous_text_page||command==Command::matrix_next_text_page)
        return impl_->messages.can_page(command==Command::matrix_next_text_page);
    if(command==Command::matrix_attach_file||command==Command::matrix_file_draft||command==Command::matrix_save_file) {
        if(!impl_->selected||impl_->closing||!private_ready()||impl_->pending_file)return false;
        if(command==Command::matrix_save_file)return impl_->messages.selected_file()!=nullptr;
        return impl_->preset_available()&&(command==Command::matrix_file_draft?has_attachment():!has_attachment());
    }
    if(command==Command::matrix_run_operation)return enabled(impl_->console_operation());
    if(impl_->preparing_file&&impl_->editor_mode()=="file"&&
       (command==Command::matrix_preview||(command==Command::matrix_start&&!impl_->live_selected())))return false;
    if(selected_suite(command))return impl_->preset_available();
    if(command==Command::matrix_cancel_suite)return impl_->requested_suite.has_value()||
        (impl_->suite_running&&impl_->running&&!impl_->suite_cancelling);
    if(command==Command::matrix_fhss_apply)return impl_->preset_available()&&!impl_->satellite_no_hops();
    if(command==Command::matrix_load_link_command)
        return !transmitting()&&!impl_->fields[index(Field::matrix_link_command)].text.empty();
    if(command==Command::matrix_delete_signal)return !impl_->fields[index(Field::matrix_signals)].selected.empty();
    if(command==Command::matrix_clear_received)return has_map_spots()||impl_->receive_overflow||
        !impl_->fields[index(Field::matrix_signals)].records.empty()||
        impl_->waterfall.history_size()||impl_->simulation_ready||
        (impl_->running&&!impl_->suite_running&&(impl_->live_listener||impl_->simulation_run)&&!impl_->discard_receive_output);
    if(command==Command::matrix_use_text_draft)return impl_->editor_mode()!="text"&&
        !impl_->fields[index(Field::matrix_message_text)].text.empty();
    if(command==Command::matrix_use_bits_draft)return impl_->editor_mode()!="bits"&&
        impl_->raw_draft&&!impl_->raw_draft->empty();
    if(command==Command::matrix_cancel) {
        if(const auto delay=impl_->quiet_cancel_delay(Impl::ReplayClock::now()))return delay->count()==0;
        return !impl_->suite_active()&&(transmitting()||impl_->replay_playing||
            (impl_->running&&!impl_->live_listener));
    }
    const bool idle=!impl_->running&&!impl_->worker.joinable()&&!impl_->suite_active()&&!transmitting();
    if(impl_->waiting_for_target()&&(command==Command::matrix_start||command==Command::matrix_preview))return false;
    if(command==Command::matrix_start)return idle&&(impl_->live_selected()||impl_->channel_ready());
    if(command==Command::matrix_preview)return idle&&impl_->channel_ready();
    if(command==Command::matrix_replay)return impl_->simulation_ready&&idle;
    if(command==Command::matrix_zoom_in||command==Command::matrix_zoom_out)
        return impl_->plot_history().history_size()>0;
    return command==Command::matrix_follow||command==Command::matrix_previous||command==Command::matrix_next;
}
bool Controller::qr_available() const { return impl_->qr_drawable; }
std::string Controller::command_label(Command command) const {
    if(command==Command::matrix_replay_pass&&impl_->pass_replay_mode)
        return impl_->live_selected()?"Live receive":"Exit replay";
    if(command==Command::satellite_pick_rx&&impl_->satellites.picking_rx())return "Cancel RX pick";
    if(command==Command::satellite_pick_tx&&impl_->satellites.picking_tx())return "Cancel uplink";
    if(command==Command::satellite_set_site&&impl_->automatic_satellite_calibration())return "Apply + PEP";
    if(command==Command::satellite_listen)return impl_->survey_selected()?"Stop listening":"Listen only";
    if(command==Command::satellite_show_pass&&impl_->fields[index(Field::satellite_status)].visible)return "[Pass and radio]";
    if(command==Command::satellite_show_model&&impl_->fields[index(Field::satellite_relay_status)].visible)return "[Relay model]";
    if(command==Command::satellite_show_calibration&&impl_->fields[index(Field::satellite_calibration_status)].visible)return "[Calibration]";
    if(command==Command::matrix_toggle_signal_text)return impl_->messages.showing_text()?"Info":"Text";
    if(command==Command::matrix_use_text_draft&&impl_->editor_mode()=="text")return "Use text  +";
    if(command==Command::matrix_use_bits_draft&&impl_->editor_mode()=="bits")return "Use bits  +";
    if(command==Command::matrix_file_draft)return impl_->editor_mode()=="file"?"Remove file":"Use file";
    if(command==Command::matrix_transmit_noise)return impl_->noise_active()?"Stop noise":"Transmit noise";
    if(command==Command::matrix_cancel&&impl_->scheduled_tx)return "Cancel";
    if(command==Command::matrix_run_operation&&impl_->satellites.pending())
        return impl_->pass_launched?"Decoding pass":impl_->satellites.geo_only()?"GEO contact":"Scheduled";
    if(command==Command::matrix_run_operation)
        return impl_->console_operation()==Command::matrix_transmit?"Transmit":"Run simulation";
    if(command==Command::matrix_cancel) {
        if(const auto delay=impl_->quiet_cancel_delay(Impl::ReplayClock::now())) {
            if(impl_->on_satellite)return delay->count()==0?"Cancel":"Wait "+std::to_string(delay->count())+"s";
            if(delay->count()==0)return "Cancel quiet wait";
            return "Cancel ("+std::to_string(delay->count())+")";
        }
    }
    return {};
}
std::optional<std::pair<double,double>> Controller::virtual_link_budget() const {
    if(impl_->on_satellite)return impl_->satellites.virtual_link_budget();
    if(const auto& plan=impl_->applied_link)
        return std::pair{plan->cn0_db_hz,plan->margin_db};
    return {};
}
std::optional<double> Controller::observer_time_ratio() const {
    // Keep reporting the accepted link during ordinary edits, but never
    // put its number beside a different, unaccepted hopping selection.
    if(impl_->satellite_no_hops()&&impl_->accepted_link_settings.fhss)return {};
    if(impl_->link_draft_changed&&
       (impl_->fields[index(Field::matrix_fhss)].selected!=impl_->accepted_link_settings.fhss.value_or("off")||
        impl_->fields[index(Field::matrix_fhss_dwell)].selected!=impl_->accepted_link_settings.fhss_dwell.value_or("auto")))
        return {};
    return impl_->observer_time_ratio;
}
const FieldState& Controller::field(Field field) const {
    static const FieldState empty;
    if(!owns(field)&&!hop_bound(field))return empty;
    if(impl_->satellite_no_hops()&&field==Field::matrix_fhss) {
        static const FieldState off{.selected="off",.enabled=false,.options={{"off","Off · satellite tuning"}}};
        return off;
    }
    if(hop_bound(field)||field==Field::matrix_fhss_list)
        impl_->fields[index(field)].enabled=!impl_->satellite_no_hops()&&!transmitting()&&!impl_->suite_active();
    if(field==Field::matrix_console_status)impl_->refresh_console_status();
    if(field==Field::matrix_link_status&&!impl_->channel_ready()) {
        static const FieldState invalid{.text="1–5 letters (a–z)\nor 1–5 digits",.text_tone=TextTone::alert};
        return invalid;
    }
    if(field==Field::matrix_link_status)
        impl_->fields[index(field)].text_tone=impl_->transmit_blocked()?TextTone::alert:TextTone::normal;
    if(field==Field::matrix_fhss_status)
        impl_->fields[index(field)].text_tone=impl_->transmit_block==Impl::TransmitBlock::list?
            TextTone::alert:TextTone::normal;
    if(field==Field::matrix_suite_test_to_fail)impl_->fields[index(field)].enabled=!impl_->suite_active();
    if(suite_run_control(field))
        impl_->fields[index(field)].enabled=!impl_->suite_active();
    if(field==Field::matrix_link_preset||field==Field::matrix_fec_channel||
       field==Field::matrix_fhss||field==Field::matrix_fhss_dwell)
        impl_->fields[index(field)].enabled=impl_->preset_available()&&!(hop_control(field)&&impl_->satellite_no_hops());
    return impl_->fields[index(field)];
}
void Controller::report_error(std::string error) {
    impl_->notice_until=Impl::ReplayClock::now()+std::chrono::seconds(3);
    impl_->error=error;impl_->fields[index(Field::matrix_status)].text=std::move(error);++impl_->revision;
}
std::uint64_t Controller::revision() const {return impl_->revision;}
BitmapSource Controller::bitmap(Bitmap bitmap,bool expanded) const {
    if(bitmap==Bitmap::matrix_satellite_map)return impl_->satellites.map(expanded);
    if(bitmap==Bitmap::matrix_qr)return BitmapSource(impl_->qr);
    if(bitmap==Bitmap::matrix_waterfall&&(impl_->survey_listener||impl_->satellites.simulated_survey())&&!impl_->showing_transmit())
        return Waterfall::survey_source(impl_->satellites.spectrum());
    if(bitmap==Bitmap::matrix_waterfall)return impl_->plot_history().source();
    if(bitmap==Bitmap::matrix_detector_phase)return impl_->plot_history().phase_source();
    if(bitmap==Bitmap::matrix_tx_preview)return impl_->waterfall.transmit_preview_source();
    if(bitmap==Bitmap::matrix_scope) {
        if(impl_->showing_transmit())return impl_->transmit_scope();
        const auto& mode=impl_->fields[index(Field::matrix_scope_view)].selected;
        return mode=="input"?impl_->waterfall.scope_source():impl_->waterfall.tone_source(640,112,mode=="auto");
    }
    if(bitmap==Bitmap::matrix_search_observation)return impl_->waterfall.search_observation_source();
    return {};
}
std::uint64_t Controller::bitmap_revision(Bitmap bitmap) const {
    if(bitmap==Bitmap::matrix_satellite_map)return impl_->satellites.revision();
    if(bitmap==Bitmap::matrix_qr)return impl_->qr_revision;
    return bitmap==Bitmap::matrix_waterfall||bitmap==Bitmap::matrix_scope||
        bitmap==Bitmap::matrix_search_observation||bitmap==Bitmap::matrix_tx_preview||
        bitmap==Bitmap::matrix_detector_phase?impl_->bitmap_revision:0;
}
std::string Controller::bitmap_caption(Bitmap bitmap,unsigned) const {
    if(bitmap==Bitmap::matrix_satellite_map)return impl_->satellites.map_caption();
    if(bitmap==Bitmap::matrix_qr)return impl_->qr_error;
    if(impl_->showing_transmit()) {
        const auto prefix=std::string(impl_->transmit_caption())+" · ";
        if(bitmap==Bitmap::matrix_scope)return impl_->transmit_scope_caption();
        if(bitmap==Bitmap::matrix_waterfall)return prefix+impl_->transmit_waterfall.band_caption()+" · FFT bin power";
        if(bitmap==Bitmap::matrix_detector_phase)return "Receive phase available while viewing receive history";
    }
    if(bitmap==Bitmap::matrix_waterfall&&(impl_->survey_listener||impl_->satellites.simulated_survey()))
        return "305–2750 Hz · 128 ms/row · peak relative to band median · newest at top";
    if(bitmap==Bitmap::matrix_waterfall)return impl_->waterfall.band_caption()+" · "+
        (impl_->live_selected()||impl_->pass_replay_mode?
            impl_->waterfall.live_caption(impl_->pass_replay_mode):impl_->waterfall.inspector_text());
    if(bitmap==Bitmap::matrix_detector_phase)return impl_->waterfall.phase_caption();
    if(bitmap==Bitmap::matrix_tx_preview)return impl_->waterfall.transmit_preview_caption();
    if(bitmap==Bitmap::matrix_scope) {
        const auto& mode=impl_->fields[index(Field::matrix_scope_view)].selected;
        return mode=="input"?impl_->waterfall.scope_caption():impl_->waterfall.tone_caption(mode=="auto");
    }
    if(bitmap==Bitmap::matrix_search_observation)return impl_->waterfall.search_observation_caption();
    return {};
}
std::string Controller::bitmap_title(Bitmap bitmap) const {
    if(bitmap==Bitmap::matrix_qr)return "Message QR code";
    if(bitmap==Bitmap::matrix_waterfall&&(impl_->survey_listener||impl_->satellites.simulated_survey())&&!impl_->showing_transmit())
        return impl_->satellites.simulated_survey()?"Simulated survey waterfall":"Passive survey waterfall";
    if(bitmap==Bitmap::matrix_waterfall)
        return impl_->showing_transmit()?"TX waterfall":std::string(impl_->waterfall.view_title());
    if(bitmap==Bitmap::matrix_detector_phase)
        return impl_->fields[index(Field::matrix_phase)].selected=="raw"?"Raw tone phase":"Corrected tone phase";
    if(bitmap==Bitmap::matrix_tx_preview)return "Expected emitted composite · TX preview only";
    if(bitmap==Bitmap::matrix_scope)return impl_->showing_transmit()?"TX tone trace":"Observed IQ trace";
    if(bitmap==Bitmap::matrix_search_observation)return "Raw acquisition observation";
    return {};
}
}
