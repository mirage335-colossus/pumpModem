#include "transceiver.hpp"
#include "audio_controls.hpp"
#include "fast/controller.hpp"
#include "legacy/controller.hpp"
#include "matrix/controller.hpp"
#include "launch_command.hpp"
#include "satellite_scale.hpp"
#include "fhss_profile.hpp"
#include "spread_presets.hpp"
#include "../frequency_parse.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/virtual_radio/station.hpp"
#include "datapump/virtual_radio/speaker.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace datapump::gui {
namespace {
constexpr std::array station_profiles{ic7100,ats_mini};
const satellite::Mode* tunable_target(const Transceiver::ScaleFrame& frame) {
    const auto modes=satellite::catalog();
    if(!frame.index||*frame.index>=modes.size())return nullptr;
    const auto& m=modes[*frame.index];
    return frame.windows.wide_if||(!m.receive_only()&&m.bandwidth_hz>0)?&m:nullptr;
}
std::optional<std::string> plain_hz(const std::string& value) {
    try {
        const auto number=launch_command::parse_matrix_rf_shift(value);
        char text[64];
        const auto result=std::to_chars(text,text+sizeof(text),number,std::chars_format::fixed);
        if(result.ec==std::errc{})return std::string(text,result.ptr);
    } catch(const std::invalid_argument&) {
        // A partial editor value must not continue to authorize the old VFO.
    }
    return {};
}
std::uint64_t whole_hz(std::string_view dial) {
    std::uint64_t hz=0;
    const auto [end,error]=std::from_chars(dial.data(),dial.data()+dial.size(),hz);
    return error==std::errc{}&&end==dial.data()+dial.size()?hz:0;
}
std::string ats_input(const legacy_ui::Controller& legacy,const matrix_ui::Controller& matrix) {
    using F=ui::Field;
    if(!matrix.manual_input(legacy.field(F::legacy_device).selected,legacy.field(F::legacy_mono).selected))return {};
    return legacy.ats_source();
}
}
Transceiver::Transceiver(fast_ui::Controller& f,legacy_ui::Controller& l,matrix_ui::Controller& m,bool simulation_only,
                         bool native_stations,bool separate_windows,std::string speaker)
    :fast(f),legacy(l),matrix(m),initial_monitor(speaker.empty()?"disabled":std::move(speaker)),lab(simulation_only) {
    offer_virtual=native_stations&&virtual_radio::supported()&&!lab;
    offer_guests=offer_virtual&&separate_windows;
    matrix.set_console_if_source([&l]{return l.console_if_tuning();});
    matrix.set_receive_calibration([&l,&m] {
        const auto serial=m.radio_serial();
        const bool satellite=m.radio_mode()=="usb-d";
        const auto correction=l.receiver_correction(satellite?serial:l.radio_serial());
        // Satellite Matrix already offsets its physical dial and continuous
        // trajectory together. Keep the audio sample-rate correction here.
        // IF conversion is RF-oriented up to the final LSB conjugation.
        const auto physical=l.console_if_dial();
        const auto shift=satellite?0.:physical?correction.translation(double(physical),"USB-D"):
            correction.translation(double(whole_hz(l.radio_dial())),l.radio_mode());
        return matrix::ReceiveCalibration{correction.sample_ppm,shift};
    },[&l](std::string_view serial,double dial) {
        return l.receiver_correction(serial).translation(dial,"USB-D");
    });
    if(!lab)matrix.set_manual_receive_calibration([&l,&m](std::uint64_t dial,std::string_view base,
            std::string_view shift,matrix::ReceiveCalibration& calibration) {
        if(l.field(F::legacy_rig).selected!=ats_mini.control)return true;
        const auto source=ats_input(l,m);
        const auto access=source.empty()?OscillatorAccess(ats_mini):l.oscillator_access(source,dial);
        if(!access.permits(true,base)||!access.permits(false,shift))return false;
        const auto correction=l.receiver_correction(source);
        calibration={correction.sample_ppm,correction.translation(double(dial),l.field(F::legacy_sideband).selected)};
        return true;
    });
    // A child process establishes its isolated endpoint before constructing
    // the GUI. Acquire the synthetic USB rig through the normal controller.
    if(virtual_radio::guest())attach_virtual();
}
void Transceiver::attach_virtual() {
    legacy.select(F::legacy_rig,"usb");
    if(!matrix_satellite()) {
        fast.set_station_field(F::fast_sim_baseband_oscillator,ic7100.baseband);
        fast.set_station_field(F::fast_sim_shift_oscillator,ic7100.shift);
        matrix.select(F::matrix_link_baseband,ic7100.baseband);
        matrix.select(F::matrix_link_shift_oscillator,ic7100.shift);
    }
    // Initialize the shared terrestrial dial once per host or guest.
    // Tracking supplies its own live dial while a satellite owns the row.
    if(!satellite())set_dial(std::to_string(virtual_radio::default_dial_hz));
    spread_index=0;
    pass_message({});
    suspended_monitor=initial_monitor;
    monitor_outputs.clear();
}
void Transceiver::enable_monitor(bool operating) {
    if(!virtual_radio::active()||lab)return;
    if(!operating) {
        if(suspended_monitor)return;
        suspended_monitor=virtual_radio::monitor_device();
        // Join the playback worker, including any pending reopen, and
        // withdraw its request for simulated reception before returning.
        virtual_radio::monitor("disabled");
        return;
    }
    if(!suspended_monitor)return;
    // Even device discovery is deferred on a guest's initial Screensaver.
    ui::FieldState outputs;
    audio_controls::set_device_options(outputs,virtual_radio::speaker_devices());
    monitor_outputs=std::move(outputs.options);
    monitor_outputs.insert(monitor_outputs.begin(),{"disabled","DISABLED"});
    if(*suspended_monitor!="disabled")virtual_radio::monitor(*suspended_monitor);
    suspended_monitor.reset();
}
void Transceiver::configure_virtual(virtual_radio::Radio radio) const {
    const auto& base=field(F::transceiver_baseband).selected;
    const auto& shift=field(F::transceiver_shift).selected;
    virtual_radio::declare_oscillators(base,shift);
    radio.spread=satellite()?0:spread_index;
    virtual_radio::configure(radio);
}
bool Transceiver::legacy_satellite() const {
    return modem!="tunnel"&&(force=="legacy"||(force=="auto"&&modem=="legacy"&&page==P::legacy_satellite));
}
bool Transceiver::legacy_if_consumer() const {
    // Matrix accepts tracked IF regardless of its fixed-dial preference.
    // Fast normally follows the demodulated satellite dial and opts into IF.
    return modem=="matrix"||(modem=="fast"&&legacy_satellite()&&
                             receive_path_==satellite::ReceivePath::wide_if);
}
void Transceiver::tunnel_profile(std::string mode,std::string dial,std::string device,bool locked,bool live) {
    if(tunnel_mode!=mode||tunnel_dial!=dial||tunnel_device!=device||tunnel_locked!=locked||tunnel_live!=live) {
        tunnel_mode=std::move(mode);
        tunnel_dial=std::move(dial);
        tunnel_device=std::move(device);
        tunnel_locked=locked;
        tunnel_live=live;
        offset_edit.reset();
        offset_target={};
        ++offset_revision;
    }
}
void Transceiver::set_tunnel_devices(const std::vector<audio::Device>& devices) {
    audio_controls::set_device_options(tunnel_inputs,devices);
}
std::uint64_t Transceiver::tunnel_shift() const {
    return whole_hz(plain_hz(tunnel_fixed_dial).value_or(""));
}
bool Transceiver::observing_tx() const {return observing()&&matrix.station_armed();}
bool Transceiver::virtual_controls() const {return virtual_radio::active();}
bool Transceiver::locked() const {
    return matrix.station_armed()||legacy.transmitting()||legacy.scanning()||fast.transmitting();
}
bool Transceiver::direct() const {
    if(modem=="tunnel")return false;
    if(matrix_satellite())return matrix.field(F::satellite_rig).selected=="auto";
    if(legacy_satellite())return legacy.satellite_tracking();
    return legacy.scanning()||legacy.field(F::legacy_rig).selected=="usb";
}
bool Transceiver::ats() const {
    return !lab&&!satellite()&&!legacy.scanning()&&legacy.field(F::legacy_rig).selected==ats_mini.control;
}
std::uint64_t Transceiver::matrix_dial() const {
    return whole_hz(plain_hz(matrix.field(F::matrix_link_rf_shift).text).value_or(""));
}
void Transceiver::view(const std::string& selected,P visible,bool live) {
    // Templates edits the current Legacy draft. Keep the originating
    // station context, including a stopped satellite tracker.
    if(selected=="legacy"&&visible==P::legacy_templates)
        visible=modem=="legacy"&&page==P::legacy_satellite?P::legacy_satellite:P::console;
    if(modem!=selected||page!=visible)offset_edit.reset();
    modem=selected;page=visible;running=live&&modem!="screensaver";
    if(modem=="screensaver"||modem=="tunnel")force="auto";
    else if(!simple_mode&&modem=="matrix"&&page==P::matrix_satellite)force="matrix";
    else if(modem!="legacy"&&force=="matrix")force="auto";
    reconcile();
}
void Transceiver::reconcile() {
    const bool external=running&&!lab&&modem!="legacy"&&!matrix_satellite();
    // Relinquish the previous owner before asking the next owner to tune.
    // Idempotent selected/page calls are essential to preserve the armed pass.
    if(!matrix_satellite())matrix.satellite_page(false);
    if(modem!="matrix"&&!observing())matrix.selected(false);
    legacy.receive_path(receive_path_,external&&legacy_if_consumer());
    legacy.station_role(observing(),external&&!legacy_satellite()&&direct(),external&&legacy_satellite());
    if(modem=="legacy") {
        legacy.selected(true);
        legacy.satellite_page(page==P::legacy_satellite||legacy_satellite());
    }
    route_audio();
    if(running&&(modem=="matrix"||observing())) {
        matrix.selected(true);
        matrix.satellite_page(matrix_satellite());
    }
}
std::optional<std::string> Transceiver::radio_audio() const {
    if(matrix_satellite())return matrix.radio_audio();
    return legacy.radio_audio();
}
void Transceiver::route_audio() {
    check_oscillators();
    std::optional<std::string> paired;
    if(running&&!lab&&!matrix_satellite()&&modem!="legacy"&&direct()) {
        paired=legacy.radio_audio().value_or("");
        if(!legacy_satellite()&&!paired->empty()) {
            const auto dial=plain_hz(modem=="fast"?fast.field(F::fast_sim_shift_hz).text:
                                                  matrix.field(F::matrix_link_rf_shift).text);
            if(!dial||*dial!=legacy.field(F::legacy_dial).text)paired->clear();
        }
    }
    const bool playback=!paired||legacy.operator_audio_tx();
    const auto dial=paired&&!paired->empty()?legacy.console_if_dial():0;
    const auto epoch=dial?legacy.console_if_epoch():0;
    audio::ReceiveTuning fast_if;
    double radius=0.;
    if(paired&&!paired->empty()&&legacy_satellite()) {
        // A brief disconnect between the pairing and dial queries must
        // not expose raw satellite IF to a receiver expecting ordinary AF.
        const auto mode=legacy.radio_mode();
        if(mode.empty()||(mode=="USB-D"&&legacy_if_consumer()!=bool(dial)))paired->clear();
        else if(modem=="fast"&&dial) {
            fast_if=legacy.console_if_tuning();
            radius=std::min(6000.,legacy.console_if_radius());
            if(!fast_if||!(radius>0.))paired->clear();
        }
    }
    fast.set_radio_audio(modem=="fast"?paired:std::nullopt,modem!="fast"||playback,
                         std::move(fast_if),epoch,radius);
    const bool follows_legacy=modem=="matrix"&&legacy_satellite();
    matrix.set_radio_audio(modem=="matrix"?paired:std::nullopt,follows_legacy,
                           modem!="matrix"||playback,dial,epoch,
                           follows_legacy?legacy.satellite_norad():std::nullopt);
    const auto drive=paired&&!paired->empty()&&playback&&legacy_satellite()?
        legacy.borrowed_auto_linear():std::nullopt;
    fast.set_satellite_drive(modem=="fast"?drive:std::nullopt);
    matrix.set_satellite_drive(modem=="matrix"?drive:std::nullopt);
}
OscillatorAccess Transceiver::oscillator_access() const {
    if(ats()) {
        if(modem=="legacy")return legacy.oscillator_access(legacy.ats_source());
        const auto source=ats_input(legacy,matrix);
        if(source.empty())return OscillatorAccess(ats_mini);
        return legacy.oscillator_access(source,matrix_dial());
    }
    return legacy.oscillator_access(matrix_satellite()?matrix.radio_serial():legacy.radio_serial());
}
void Transceiver::check_oscillators() {
    if((!direct()&&!ats())||modem=="screensaver"||modem=="tunnel"||matrix.station_armed()||legacy.transmitting()||fast.transmitting())return;
    // A temporary scanner may borrow USB from a manual station.
    if(legacy.scanning()&&legacy.field(F::legacy_rig).selected!="usb")return;
    // Revalidate restored drafts and presets as well as direct edits. The
    // radio can change while a target owns the controls. Never replace a
    // deliberately wider peer allowance or rewrite a running transmission.
    const auto access=oscillator_access();
    const auto& radio=ats()?ats_mini:ic7100;
    // Fast has no live sample/LO correction. Never narrow its declaration
    // on the strength of another receiver's calibrated audio.
    const auto fast_access=ats()?OscillatorAccess(ats_mini):access;
    for(const bool base:{true,false}) {
        const auto mf=base?F::matrix_link_baseband:F::matrix_link_shift_oscillator;
        const auto ff=base?F::fast_sim_baseband_oscillator:F::fast_sim_shift_oscillator;
        const auto fallback=base?radio.baseband:radio.shift;
        if(!matrix.satellite_owns(mf)&&!access.permits(base,matrix.field(mf).selected))
            matrix.select(mf,fallback);
        if(!fast_access.permits(base,fast.field(ff).selected))fast.set_station_field(ff,fallback);
    }
}
const ui::FieldState& Transceiver::field(F id) const {
    auto& state=(id>=F::transceiver_time_acceleration&&id<=F::transceiver_spread)?
        virtual_states[static_cast<unsigned>(id)-static_cast<unsigned>(F::transceiver_time_acceleration)]:
        states[static_cast<unsigned>(id)-first];
    state={};
    const bool editable=!locked()&&!(modem=="tunnel"&&tunnel_locked);
    const bool automatic=satellite()||legacy.scanning();
    const bool in_fast=modem=="fast";
    const bool in_legacy=modem=="legacy"&&!observing();
    const bool in_tunnel=modem=="tunnel";
    const bool manual_input=in_tunnel&&tunnel_live&&tunnel_manual();
    const bool virtual_active=virtual_radio::active();
    const auto paired=radio_audio();
    switch(id) {
    case F::transceiver_time_acceleration:
        state.options={{"reset","Reset",!virtual_radio::guest(),ui::TextTone::normal,false},
                       {"1","1×"},{"2","2 s / 1 s (2×)"},{"6","6 s / 1 s (6×)"},
                       {"60","1 h / 1 min (60×)"},{"1440","1 day / 1 min (1,440×)"},
                       {"skip","Skip to satellite",!virtual_radio::guest(),ui::TextTone::normal,false}};
        state.selected=std::to_string(virtual_radio::speed());
        state.display_text=state.selected+"×";
        if(!pass_status.empty()) {
            state.display_text=pass_status;
            state.text=pass_detail;
            state.options.back().label+=" · "+pass_detail;
        } else if(state.selected=="1"&&virtual_radio::time_shifted())state.display_text+="*";
        state.visible=virtual_active;
        // The host owns time even while a modem owns tuning and PTT.
        state.enabled=virtual_active&&!virtual_radio::guest();
        return state;
    case F::transceiver_added_noise:
        state.options={{"0","0 dB"},{"3","+3 dB"},{"6","+6 dB"},{"10","+10 dB"},
                       {"20","+20 dB"},{"30","+30 dB"},{"-3","−3 dB"},{"-10","−10 dB"},
                       {"-30","−30 dB"},{"-60","−60 dB"}};
        state.selected=std::to_string(virtual_radio::noise_db());
        state.display_text=(virtual_radio::noise_db()>0?"+":"")+state.selected;
        state.visible=virtual_active;
        state.enabled=virtual_active&&editable;
        return state;
    case F::transceiver_spread: {
        const auto presets=fast_spread_presets();
        for(const auto& p:presets)state.options.push_back({std::string(p.id),std::string(p.name)});
        const auto& preset=presets[spread_index];
        state.selected=preset.id;
        // The shared titles end in "<Doppler>Hz <delay>ms". Only shorten
        // the closed choice, keeping every menu label and selection intact.
        const auto name=preset.name.substr(0,preset.name.rfind(' ',preset.name.find("Hz")));
        state.display_text=name.size()>11?std::string(name.substr(0,10))+"…":std::string(name);
        state.visible=virtual_active&&!satellite();
        state.enabled=state.visible&&editable;
        return state;
    }
    case F::transceiver_receive_path:
        state.options={{"auto","Auto"},{"wide","Force WideIF"}};
        state.selected=receive_path_==satellite::ReceivePath::wide_if?"wide":"auto";
        if(state.selected=="wide")state.display_text="WideIF";
        state.visible=receive_path_visible();
        state.enabled=state.visible&&editable&&!observing();
        return state;
    case F::transceiver_gain:
        // Legacy accepts a numeric net gain only. Its 0 dBi shadow must
        // leave the installed vertical model selected in Matrix and Tunnel.
        state=legacy_satellite()?legacy.field(F::legacy_sat_gain):matrix.field(F::satellite_gain);
        state.visible=satellite();
        state.enabled=state.visible&&editable&&!matrix.satellite_owns(F::satellite_gain);
        return state;
    case F::transceiver_tuning: {
        if(in_tunnel) {
            state.options={{"tunnel","Tunnel"}};
            state.selected="tunnel";
            state.text="Tunnel";
            state.enabled=false;
            break;
        }
        const bool pinned=modem=="matrix"&&page==P::matrix_satellite;
        const auto frame=scale();
        const auto* m=tunable_target(frame);
        state.options={{"auto","Auto",!pinned},{"matrix","FORCE: Matrix Modem",modem!="fast"&&modem!="matrix"},
                       {"legacy","FORCE: Legacy Modem",!lab&&!pinned}};
        if(simple_mode)std::erase_if(state.options,[](const auto& option){return option.id=="matrix";});
        state.selected=force;
        state.enabled=editable&&(!pinned||m);
        state.text_history_revision=offset_revision;
        const auto owner=std::ranges::find(state.options,force,&ui::Option::id)->label;
        std::string current;
        if(m) {
            if(const auto point=satellite_scale_at(*m,frame.frequency,frame.windows))
                current=std::to_string(std::llround(point->downlink_hz-m->downlink_hz));
            state.transient_text=state.disabled_text=owner;
            state.text=offset_edit.value_or(current);
        } else state.text=owner;
        state.options.push_back({"offset","Offset frequency "+(current.empty()?"—":current+" Hz"),false});
        break;
    }
    case F::transceiver_radio: {
        if(virtual_radio::guest()) {
            state.options={{"manual","Manual",false},{ic7100.control,ic7100.name,false},
                           {"virtual-host","Virtual (host)",false},{"virtual-guest","Virtual (guest)"}};
            state.selected="virtual-guest";
            state.display_text="Virtual (guest) · "+virtual_radio::status();
            state.enabled=false;
            break;
        }
        if(in_tunnel)state.options={{"manual","Manual"},{ic7100.control,ic7100.name}};
        else for(auto option:legacy.field(F::legacy_rig).options) {
            if(option.id==ats_mini.control&&(automatic||lab))continue;
            if(option.id==ic7100.control)option.enabled=!lab||matrix_satellite();
            state.options.push_back(std::move(option));
        }
        // Starting an additional pipe guest does not change station ownership.
        // Keep only that action available while a modem has locked the radio.
        const bool can_launch_guest=offer_virtual&&offer_guests&&virtual_active&&!virtual_radio::guest();
        const bool can_edit=editable&&(in_tunnel?tunnel_live&&!lab:!observing()&&(!lab||matrix_satellite()));
        if(!can_edit&&can_launch_guest)
            for(auto& option:state.options)option.enabled=false;
        if(offer_virtual) {
            state.options.push_back({"virtual-host","Virtual (host)",can_edit});
            state.options.push_back({"virtual-guest","Virtual (guest)",can_launch_guest});
        }
        state.selected=virtual_active?"virtual-host":in_tunnel?(manual_input?"manual":ic7100.control):
            ats()?ats_mini.control:direct()?"usb":"manual";
        if(virtual_active)state.display_text="Virtual (host) · "+(virtual_notice.empty()?virtual_radio::status():virtual_notice);
        state.enabled=can_edit||can_launch_guest;
        break;
    }
    case F::transceiver_mode:
        if(in_tunnel) {
            const auto mode=tunnel_mode.empty()?std::string("USB"):tunnel_mode;
            state.options={{mode,mode}};
            state.selected=mode;
            state.enabled=false;
            break;
        }
        state=legacy.field(F::legacy_sideband);
        if(automatic) {
            auto mode=matrix_satellite()?matrix.radio_mode():legacy.radio_mode();
            if(mode=="usb")mode="USB";
            if(mode=="usb-d")mode="USB-D";
            if(mode.empty())mode="Auto";
            state.options={{mode,mode}};state.selected=mode;
        }
        state.enabled=editable&&!automatic;
        break;
    case F::transceiver_device:
        if(virtual_active) {
            state.options=monitor_outputs;
            if(!suspended_monitor)state.options.push_back({"bug","Bug",true,ui::TextTone::normal,false});
            state.selected=suspended_monitor?*suspended_monitor:virtual_radio::monitor_device();
            const auto speed=virtual_radio::speed();
            if(speed>6&&state.selected!="disabled")state.display_text="Muted "+std::to_string(speed)+"×";
            else if(state.selected=="default")state.display_text="Default";
            state.enabled=!suspended_monitor;
            break;
        }
        if(manual_input) {
            state=tunnel_inputs;
            state.enabled=editable;
            if(state.selected=="default")state.display_text="Default";
            break;
        }
        if(in_tunnel) {
            state.selected=tunnel_device;
            state.options={{tunnel_device,tunnel_device.empty()?"Waiting for USB":tunnel_device}};
            state.enabled=false;
            break;
        }
        if(paired) {
            state.selected=*paired;
            state.options={{*paired,paired->empty()?"Waiting for USB":*paired}};
            state.enabled=false;
        } else {
            state=in_fast?fast.field(F::fast_device):legacy.field(F::legacy_device);
            state.enabled=editable&&!observing()&&state.enabled;
            if(state.selected=="default")state.display_text="Default";
        }
        break;
    case F::transceiver_channels:
        if(manual_input) {
            state.options={{"left","Left"},{"right","Right"},{"stereo","Stereo"}};
            state.selected=tunnel_channel;
            state.enabled=editable;
            break;
        }
        if(in_tunnel) {
            state.options={{"stereo","L / ST"}};
            state.selected="stereo";
            state.enabled=false;
            break;
        }
        state.options={{"left","Left"},{"right","Right"},{"stereo","Stereo"}};
        state.selected=paired?"stereo":in_fast?fast.field(F::fast_mono).selected:legacy.field(F::legacy_mono).selected;
        if(paired)state.options={{"stereo","L / ST"}};
        state.enabled=editable&&!paired&&!observing()&&(in_fast?fast.field(F::fast_mono):legacy.field(F::legacy_mono)).enabled;
        break;
    case F::transceiver_rf_shift:
        if(manual_input) {
            state.text=tunnel_fixed_dial;
            state.enabled=editable;
            break;
        }
        if(in_tunnel) {
            state.text=tunnel_dial.empty()?"—":tunnel_dial;
            state.enabled=false;
            break;
        }
        state=in_fast?fast.field(F::fast_sim_shift_hz):in_legacy?legacy.field(F::legacy_dial):matrix.field(F::matrix_link_rf_shift);
        if(in_legacy) {
            state.options=legacy.field(F::legacy_shift_oscillator).options;
            std::erase_if(state.options,[](const auto& option){return option.id=="custom";});
        }
        if(automatic) {
            auto dial=matrix_satellite()?matrix.radio_dial():legacy.radio_dial();
            state.text=dial.empty()?"—":dial;
            state.disabled_text=state.transient_text={};
            state.options.clear();
        }
        state.enabled=editable&&!automatic&&state.enabled;
        break;
    case F::transceiver_baseband:
    case F::transceiver_shift: {
        const bool base=id==F::transceiver_baseband;
        if(in_tunnel) {
            const auto selected=base||manual_input?"crystal":"ic-7100";
            const auto label=base||manual_input?"Free-run":"IC-7100";
            state.options={{selected,label}};
            state.selected=selected;
            state.display_text=label;
            state.enabled=false;
            break;
        }
        state=in_fast?fast.field(base?F::fast_sim_baseband_oscillator:F::fast_sim_shift_oscillator):
            matrix.field(base?F::matrix_link_baseband:F::matrix_link_shift_oscillator);
        if(direct()||ats()) {
            const auto access=in_fast&&ats()?OscillatorAccess(ats_mini):oscillator_access();
            for(auto& option:state.options)option.enabled&=access.permits(base,option.id);
        }
        if(state.selected=="crystal")state.display_text="Free-run";
        else if(state.selected=="ic-7100")state.display_text="IC-7100";
        else if(state.selected=="cb-ssb")state.display_text="ATS / CB";
        else if(state.selected=="baseband-clock")state.display_text="Shared";
        else if(state.selected=="off")state.display_text="Off";
        state.enabled=editable&&state.enabled&&!legacy.scanning()&&
            (!matrix_satellite()||!matrix.satellite_owns(base?F::matrix_link_baseband:F::matrix_link_shift_oscillator));
        break;
    }
    case F::transceiver_fhss_lower:case F::transceiver_fhss_upper:
        state=matrix.field(id);
        if(id==F::transceiver_fhss_upper)state.options={{"Auto","Auto"},{"0","0"}};
        else state.options={{"0","0"}};
        state.enabled=state.enabled&&editable&&(!satellite()||fhss::satellite_available());
        break;
    default:break;
    }
    state.visible=!satellite()||(id!=F::transceiver_fhss_lower&&id!=F::transceiver_fhss_upper);
    return state;
}
void Transceiver::set_dial(const std::string& value) {
    // Fast accepts plain Hz. The VFO needs a whole dial, whereas a Matrix
    // simulation may include negative or fractional frequency translation.
    const auto hz=plain_hz(value).value_or(value);
    const auto dial=hz.size()<=20?hz:std::string{};
    if(legacy.field(F::legacy_dial).text!=dial)legacy.edit(F::legacy_dial,dial);
    fast.set_station_field(F::fast_sim_shift_hz,hz);
    if(matrix.field(F::matrix_link_rf_shift).text!=value)matrix.edit(F::matrix_link_rf_shift,value);
    route_audio();
}
void Transceiver::legacy_preset() {
    if(modem=="legacy"&&!satellite()&&!locked())set_dial(legacy.field(F::legacy_dial).text);
}
void Transceiver::matrix_preset() {
    if(matrix_satellite()||locked())return;
    set_dial(matrix.field(F::matrix_link_rf_shift).text);
    fast.set_station_field(F::fast_sim_baseband_oscillator,matrix.field(F::matrix_link_baseband).selected);
    const auto& shift=matrix.field(F::matrix_link_shift_oscillator).selected;
    if(!ats()||OscillatorAccess(ats_mini).permits(false,shift))
        fast.set_station_field(F::fast_sim_shift_oscillator,shift);
}
void Transceiver::edit(F id,const std::string& value) {
    if(value.size()>32||!field(id).enabled)return;
    if(id==F::transceiver_tuning) {
        const auto frame=scale();
        if(tunable_target(frame))offset_edit=value;
    }
    else if(id==F::transceiver_rf_shift) {
        if(modem=="tunnel")tunnel_fixed_dial=value;
        else set_dial(value);
    }
    else if(id==F::transceiver_fhss_lower||id==F::transceiver_fhss_upper)matrix.edit(id,value);
}
void Transceiver::select(F id,const std::string& value) {
    const auto& current=field(id);
    if(!current.enabled||!std::ranges::any_of(current.options,[&](const auto& item){return item.enabled&&item.id==value;}))return;
    if(id==F::transceiver_time_acceleration) {
        pass_message({});
        if(value=="reset") {virtual_radio::reset_time();return;}
        unsigned speed=0;
        const auto [end,error]=std::from_chars(value.data(),value.data()+value.size(),speed);
        if(error==std::errc{}&&end==value.data()+value.size()&&
           (speed==1||speed==2||speed==6||speed==60||speed==1440))virtual_radio::set_speed(speed);
        return;
    }
    if(id==F::transceiver_spread) {
        const auto presets=fast_spread_presets();
        const auto selected=std::ranges::find(presets,value,&tuning::SpreadPreset::id);
        if(selected!=presets.end())spread_index=static_cast<std::uint32_t>(selected-presets.begin());
        return;
    }
    if(id==F::transceiver_device&&virtual_radio::active()) {
        if(value!="bug")virtual_radio::monitor(value);
        return;
    }
    if(id==F::transceiver_added_noise) {
        int db=0;
        const auto [end,error]=std::from_chars(value.data(),value.data()+value.size(),db);
        if(error==std::errc{}&&end==value.data()+value.size()&&
           (db==0||db==3||db==6||db==10||db==20||db==30||db==-3||db==-10||db==-30||db==-60))
            virtual_radio::set_noise_db(db);
        return;
    }
    if(id==F::transceiver_radio&&value=="virtual-guest") {
        if(virtual_radio::active()&&!virtual_radio::guest())try {
            virtual_radio::launch_guest(true);virtual_notice.clear();
        } catch(const std::exception& error) {virtual_notice=error.what();}
        return;
    }
    if(id==F::transceiver_radio&&value=="virtual-host") {
        if(virtual_radio::guest())return;
        if(!virtual_radio::active()) {
            // Release the selected physical rig before attaching the virtual
            // one, then let the ordinary controller reacquire its USB route.
            legacy.select(F::legacy_rig,"manual");
            try {
                virtual_radio::start_host();
                virtual_notice.clear();
                if(modem=="tunnel")tunnel_manual_selected=false;
                if(matrix_satellite())matrix.select(F::satellite_rig,"auto");
                else if(legacy_satellite())legacy.set_satellite_tracking(true);
                attach_virtual();
            } catch(const std::exception& error) {virtual_notice=error.what();}
        }
        reconcile();
        return;
    }
    if(modem=="tunnel") {
        // The Tunnel session alone owns capture. Never activate the Legacy
        // console rig or propagate a fixed receive dial to another modem.
        if(id==F::transceiver_radio) {
            if(virtual_radio::active()) {
                legacy.select(F::legacy_rig,"manual");
                virtual_radio::stop();
                virtual_notice.clear();
            }
            tunnel_manual_selected=value=="manual";
            if(value=="usb")legacy.select(F::legacy_rig,"usb");
            reconcile();
            return;
        }
        if(id==F::transceiver_device) {tunnel_inputs.text=tunnel_inputs.selected=value;return;}
        if(id==F::transceiver_channels) {tunnel_channel=value;return;}
    }
    switch(id) {
    case F::transceiver_receive_path:
        if(value==current.selected)return;
        receive_path_=value=="wide"?satellite::ReceivePath::wide_if:satellite::ReceivePath::automatic;
        // Switch the radio output and the Fast listener together. Legacy
        // and Matrix satellite sessions keep their mandatory tracked IF.
        if(!satellite()||modem=="fast")reconcile();
        return;
    case F::transceiver_gain:
        if(value==current.selected)return;
        matrix.set_station_gain(value);
        legacy.set_station_gain(value=="auto"?"0":value);
        return;
    case F::transceiver_tuning:offset_edit.reset();force=value;reconcile();break;
    case F::transceiver_radio:
        // Apply the profile once on an explicit change. A looser peer model
        // chosen afterwards must survive polling and reconnects.
        if(value!=current.selected&&!matrix_satellite())
            for(const auto& radio:station_profiles)if(value==radio.control) {
                fast.set_station_field(F::fast_sim_baseband_oscillator,radio.baseband);
                fast.set_station_field(F::fast_sim_shift_oscillator,radio.shift);
                matrix.select(F::matrix_link_baseband,radio.baseband);
                matrix.select(F::matrix_link_shift_oscillator,radio.shift);
            }
        if(virtual_radio::active()) {
            legacy.select(F::legacy_rig,"manual");
            virtual_radio::stop();
            virtual_notice.clear();
        }
        if(matrix_satellite())matrix.select(F::satellite_rig,value=="usb"?"auto":"manual");
        else if(legacy_satellite())legacy.set_satellite_tracking(value=="usb");
        else {
            if(value=="usb"||value==ats_mini.control)set_dial(field(F::transceiver_rf_shift).text);
            legacy.select(F::legacy_rig,value);
        }
        reconcile();break;
    case F::transceiver_mode:legacy.select(F::legacy_sideband,value);break;
    case F::transceiver_device:
        fast.set_station_field(F::fast_device,value);
        if(value!="default-shared-tx") {
            legacy.edit(F::legacy_device,value);
            matrix.select(F::matrix_device,value=="default"?"":value);
        }
        break;
    case F::transceiver_channels:
        fast.set_station_field(F::fast_mono,value);
        matrix.set_station_channels(value);legacy.select(F::legacy_mono,value);break;
    case F::transceiver_baseband:case F::transceiver_shift: {
        const bool base=id==F::transceiver_baseband;
        if(!ats()||OscillatorAccess(ats_mini).permits(base,value))
            fast.set_station_field(base?F::fast_sim_baseband_oscillator:F::fast_sim_shift_oscillator,value);
        matrix.select(base?F::matrix_link_baseband:F::matrix_link_shift_oscillator,value);break;
    }
    default:break;
    }
    route_audio();
}
Transceiver::ScaleFrame Transceiver::scale() const {
    ScaleFrame frame{{{},matrix_satellite(),page,locked(),direct()}};
    if(frame.matrix) {
        frame.index=matrix.scale_index();frame.frequency=matrix.scale_hz();
        frame.windows=matrix.scale_windows();
        frame.windows.uplink_hz=matrix.scale_uplink_hz();
    } else if(legacy_satellite()) {
        frame.index=legacy.scale_index();frame.frequency=legacy.scale_hz();
        frame.windows.uplink_hz=legacy.scale_uplink_hz();
        const auto window=legacy.scale_if_search_hz();
        if(modem=="fast") {
            // The axis includes every tunable shoulder. Shade only a live,
            // searching Fast receiver, in the nominal satellite frame.
            const auto radius=fast.satellite_search_radius();
            if(legacy_if_consumer()&&window&&radius>0.) {
                const double center=(window->first+window->second)*.5;
                frame.windows.ft_search_hz=std::pair{center-radius,center+radius};
                frame.windows.fast_search=true;
            }
        } else {
            frame.windows.ft_dial_hz=legacy.scale_ft_dial_hz();
            frame.windows.ft_search_hz=window;
            if(frame.index)frame.windows.matrix=matrix.scale_forecast(*frame.index);
        }
    }
    // Compute the axis from the selected radio even before a capture is
    // ready. Legacy keeps its IC-7100 preview when tracking is paused.
    frame.wide_if=frame.index&&(frame.controlled||legacy_satellite());
    frame.windows.wide_if=frame.wide_if;
    if(offset_target!=frame) {
        offset_target=frame;
        offset_edit.reset();
        ++offset_revision;
    }
    return frame;
}
std::string Transceiver::commit_offset() {
    const auto frame=scale();
    const auto* m=tunable_target(frame);
    if(frame.locked||!m||!offset_edit)return {};
    const auto delta=frequency_input::parse(*offset_edit);
    if(!delta||std::round(*delta)!=*delta)return "Enter a signed whole number of Hz from the satellite downlink center.";
    // The bar runs in downlink order. The scale pairs the uplink, including inversion.
    const auto point=satellite_scale_at(*m,m->downlink_hz+*delta,frame.windows);
    if(!point)return "Offset is outside the satellite's tunable range.";
    if(!tune(*point))return "Satellite tuning is busy. Check the active target and station settings.";
    return {};
}
bool Transceiver::tune(const ScalePoint& point) {
    if(locked()||modem=="tunnel"||!satellite())return false;
    if(matrix_satellite()) {
        if(!matrix.tune_scale(point))return false;
    } else {
        if(!legacy.tune_scale(point))return false;
        route_audio();
    }
    offset_edit.reset();
    return true;
}
}
