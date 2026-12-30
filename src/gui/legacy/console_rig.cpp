#include "console_rig.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "../if_browser.hpp"
#include "../oscillator_access.hpp"
#include "datapump/satellite/uplink.hpp"
#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <stdexcept>

namespace datapump::gui::legacy_ui {
namespace {
std::size_t console_index() {return satellite::catalog().size()+1;}
std::optional<satellite::RigPlan> fixed_plan(std::string_view dial,std::string_view sideband,bool time=false) {
    std::uint64_t hz=0;
    const auto [end,ec]=std::from_chars(dial.data(),dial.data()+dial.size(),hz);
    if(ec!=std::errc{}||end!=dial.data()+dial.size()||!satellite::civ_dial_hz(double(hz)))return {};
    // RF Shift is the displayed VFO in whole Hz. The radio applies the
    // sideband and the modem supplies the audio carrier exactly once.
    using Profile=satellite::RigProfile;
    Profile profile;
    if(time&&sideband=="USB")profile=Profile::time_usb;
    else if(time&&sideband=="AM")profile=Profile::time_am;
    else if(sideband=="USB")profile=Profile::console_usb;
    else if(sideband=="LSB")profile=Profile::console_lsb;
    else if(sideband=="AM")profile=Profile::console_am;
    else if(sideband=="FM")profile=Profile::console_fm;
    else return {};
    const bool data=satellite::console_data(profile);
    return satellite::RigPlan{double(hz),data?double(hz):0,profile==Profile::console_lsb,!data,{},profile};
}
}

// A send can be waiting for an FT slot after the user leaves Console.
// Validate again on the serial owner immediately before writing PTT.
struct ConsoleRig::Playback {
    std::atomic<bool> valid{true},started{false};
    // Only the output worker writes this report. Publish peaks only
    // after PTT release. A quick send can finish before the first sample.
    enum class Report { none, muted, sent };
    std::atomic<Report> report{Report::none};
    bool keyed=false;
    satellite::TransmitMeters peaks;
    matrix_ui::Ic7100PcmLease mixer_lease;
    static double now() {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    std::atomic<double> last{now()};
    bool current() const {return valid.load()&&std::abs(now()-last.load())<3;}
};

ConsoleRig::ConsoleRig(std::span<ui::FieldState> fields,matrix_ui::SatelliteHardware hardware)
    :fields_(fields),hardware_(std::move(hardware)) {
    hardware_.use_local_defaults();
    auto& choice=f(F::legacy_rig);
    choice.options={{"manual","Manual"},{ic7100.control,ic7100.connection}};
    choice.selected="manual";
}
ConsoleRig::~ConsoleRig() {release();}
bool ConsoleRig::direct() const {return visible_&&(scanning_||f(F::legacy_rig).selected=="usb");}
bool ConsoleRig::time_selected() const {
    if(scanning_)return scan_time_;
    const auto& selected=f(F::legacy_time_preset).selected;
    return !selected.empty()&&selected!="auto";
}
void ConsoleRig::refresh(bool editable) {f(F::legacy_rig).enabled=editable;}
void ConsoleRig::receive_path(satellite::ReceivePath path) {
    const bool force=path==satellite::ReceivePath::wide_if;
    if(force==force_if_)return;
    const bool previous=wide();
    force_if_=force;
    if(wide()!=previous)invalidate();
}
audio::ReceiveTuning ConsoleRig::if_tuning() const {
    if(!if_dial())return {};
    return satellite::Monitor::legacy_if_tuning(hardware_.monitor);
}
void ConsoleRig::show(bool value) {
    if(value==visible_)return;
    if(!value)scan_finish();
    visible_=value;
    if(!value)release();
    if(direct())f(F::legacy_rig_status).text="Checking IC-7100…";
}
bool ConsoleRig::select(std::string_view mode) {
    auto& choice=f(F::legacy_rig);
    if(scanning_||!choice.enabled||choice.selected==mode||
       std::ranges::none_of(choice.options,[&](const auto& o){return o.enabled&&o.id==mode;}))return false;
    if(direct())release();
    choice.selected=mode;
    if(mode!="usb")serial_.clear();
    f(F::legacy_rig_status).text=direct()?"Checking IC-7100…":"";
    return true;
}
void ConsoleRig::disarm() {
    if(playback_)playback_->valid=false;
    playback_.reset();
    f(F::legacy_rig_status).text_tone=ui::TextTone::normal;
    ready_=false;
}
void ConsoleRig::invalidate() {
    if(!direct())return;
    disarm();edited_=true;
    f(F::legacy_rig_status).text="Waiting for RF Shift…";
}
satellite::RadioRelease ConsoleRig::release(bool restore) {
    disarm();
    const auto result=requested_?hardware_.monitor->stop(restore):satellite::RadioRelease::no_session;
    if(scanning_&&(result==satellite::RadioRelease::unknown||result==satellite::RadioRelease::released))
        scan_warning_=true;
    requested_=false;edited_=false;next_usb_=settle_until_=last_poll_=0;
    usb_={};dial_.clear();sideband_.clear();time_=false;
    return result;
}
bool ConsoleRig::scan_prepare(const legacy::Frequency& entry,std::string_view serial) {
    // The scan owns its preset independently of the saved Console dial.
    // Skip unsupported VLF entries before any radio or lease change.
    const bool time=entry.group=="Time";
    if(time&&(entry.dial_hz<ic7100.direct_rx_floor_hz||(entry.radio_mode!="USB"&&entry.radio_mode!="AM")))return false;
    if(!visible_||!entry.dial_hz||!fixed_plan(std::to_string(entry.dial_hz),entry.radio_mode,time))return false;
    // Copy the caller's view before assigning serial_, which may own it.
    const std::string pin(serial);
    if((usb_&&!pin.empty()&&usb_.serial!=pin)||
       (scanning_&&!serial_.empty()&&!pin.empty()&&serial_!=pin))return false;
    const auto dial=std::to_string(entry.dial_hz);
    const std::string side(entry.radio_mode);
    if(!pin.empty())serial_=pin;
    if(!scanning_||scan_dial_!=dial||scan_sideband_!=side||scan_time_!=time) {
        scanning_=true;scan_time_=time;
        scan_dial_=dial;scan_sideband_=side;
        disarm();edited_=true;
        f(F::legacy_rig_status).text="Preparing receive scan…";
    }
    return true;
}
void ConsoleRig::scan_finish() {
    if(!scanning_)return;
    const auto result=release();
    scanning_=scan_time_=false;scan_dial_.clear();scan_sideband_.clear();
    f(F::legacy_rig_status).text=result==satellite::RadioRelease::unknown?
        "Radio state unknown · check settings and PTT":direct()?"Checking IC-7100…":"";
}
bool ConsoleRig::scan_tuned() const {return scanning_&&current();}
bool ConsoleRig::scan_ptt() const {
    return scanning_&&hardware_.monitor&&hardware_.monitor->physical_ptt();
}
bool ConsoleRig::current(bool operator_ptt) const {
    // An external Console may need this exact PCM for operator-keyed
    // playback. Keep the verified route across physical PTT only. Editing
    // the VFO, losing the USB identity or changing epoch still revokes it.
    return direct()&&!edited_&&!settle_until_&&requested_&&usb_&&dial_==(scanning_?scan_dial_:f(F::legacy_dial).text)&&
        sideband_==(scanning_?scan_sideband_:f(F::legacy_sideband).selected)&&time_==time_selected()&&hardware_.monitor->tuned(console_index())&&
        (hardware_.monitor->physical_ptt()?operator_ptt&&!scanning_:ready_)&&
        hardware_.monitor->connection_epoch()==epoch_;
}
bool ConsoleRig::poll(double utc,bool sending) {
    if(!direct())return false;
    const bool was_ready=ready_;
    const bool time_jump=last_poll_!=0&&(utc<last_poll_||(!virtual_radio::active()&&utc-last_poll_>3));
    last_poll_=utc;
    auto& label=f(F::legacy_rig_status);
    label.text_tone=ui::TextTone::normal;
    auto& status=label.text;
    const auto& dial=scanning_?scan_dial_:f(F::legacy_dial).text;
    const auto& sideband=scanning_?scan_sideband_:f(F::legacy_sideband).selected;
    bool changed=false;
    if(edited_||dial_!=dial||sideband_!=sideband||time_!=time_selected()) {
        changed=edited_||requested_;
        disarm();
        // A preset may be applied as a single change. Avoid chasing digits
        // in an editor or ever arming the old VFO while input settles.
        dial_=dial;sideband_=sideband;time_=time_selected();
        settle_until_=changed?utc+.35:0;
        edited_=false;
    }
    if(utc<settle_until_&&!time_jump) {
        status="Waiting for RF Shift…";
        return changed;
    }
    const bool retune=settle_until_!=0;
    settle_until_=0;
    auto plan=fixed_plan(dial_,sideband_,time_);
    if(!plan) {
        if(requested_)release();
        status="Set RF Shift to a positive dial in whole Hz";
        return changed||was_ready;
    }
    // Below-range CI-V commands can leave a lease unable to restore
    // the original VFO. Only the built-in IC-7100 Time presets use this
    // check. External receivers, converters and manual dials remain usable.
    if(time_&&plan->rx_dial_hz<ic7100.direct_rx_floor_hz) {
        if(requested_)release();
        status="Below IC-7100 receive range · use a VLF receiver or converter";
        return changed||was_ready;
    }
    if(scanning_) {
        plan->receive_only=true;
        plan->tx_dial_hz=0;
    }
    if(wide()) {
        // The measured -3 dB shoulders are -8.7 / +6.8 kHz. Place
        // the middle of the audio band 950 Hz below the physical dial,
        // retaining the operator's exact DATA dial on the transmit VFO.
        plan->legacy_if_hz=browser_if_dial(plan->rx_dial_hz,plan->tx_lsb);
        if(!satellite::civ_dial_hz(plan->legacy_if_hz)) {
            if(requested_)release();
            status="WideIF receive dial outside IC-7100 range";
            return changed||was_ready;
        }
    }
    if(utc>=next_usb_||time_jump||changed) {
        auto next=hardware_.discover({},serial_);
        if(scanning_&&!serial_.empty()&&next&&next.serial!=serial_)
            next={{},{},{},{},"Waiting for the previous IC-7100"};
        if(next!=usb_) {
            disarm();changed=true;
            if(requested_) {
                if(scanning_)scan_warning_=true;
                hardware_.monitor->stop(false);
            }
            requested_=false;usb_=std::move(next);
            if(usb_)serial_=usb_.serial;
        }
        next_usb_=utc+1;
    }
    if(!usb_) {
        status=usb_.error.empty()?"Waiting for IC-7100 USB":usb_.error;
        return changed||was_ready;
    }
    auto& radio=hardware_.monitor;
    if(!radio)radio=std::make_shared<satellite::Monitor>();
    if(!requested_||retune) {
        if(!requested_)radio->set_auto_reconnect(true);
        radio->tune(console_index(),*plan,0,true,0,usb_.port);
        physical_if_hz_=std::llround(plan->legacy_if_hz);
        requested_=true;
    }
    // An identical USB identity can hide a complete serial-owner restart
    // between GUI polls. Reopen capture and discard the old send either way.
    const auto epoch=radio->connection_epoch();
    if(epoch!=epoch_) {
        disarm();changed=true;epoch_=epoch;
    }
    ready_=radio->tuned(console_index())&&!radio->physical_ptt();
    if(playback_) {
        if(time_jump||!ready_||!playback_->current())playback_->valid=false;
        else if(sending)playback_->last=Playback::now();
    }
    if(!ready_)status=radio->physical_ptt()?"PTT held · waiting for RX":radio->status();
    else {
        const auto mode=time_&&sideband_=="USB"?"USB-D":sideband_;
        status=mode+(plan->receive_only?" RX only ":"-D ")+dial_+" Hz · ";
        if(wide())status+="WideIF · FM RX "+std::to_string(std::llround(plan->legacy_if_hz))+" Hz · ";
        if(scanning_)status="Scan · "+status;
        const auto report=playback_?playback_->report.load():Playback::Report::none;
        // usb_mod_level reads the monitor's last CI-V snapshot. Never
        // poll the system mixer on a GUI tick or infer RF watts from it.
        if(radio->usb_mod_level()==0) {
            label.text_tone=ui::TextTone::alert;
            status+="USB MOD muted";
        } else if(report==Playback::Report::muted) {
            label.text_tone=ui::TextTone::alert;
            status+="USB muted at TX";
        } else if(report==Playback::Report::sent) {
            const auto& peaks=playback_->peaks;
            const auto raw=[](std::optional<unsigned> v){return v?std::to_string(*v):"—";};
            // Zero indicated PO is worth checking, including when ALC
            // moved. The meter can miss low output or a brief waveform.
            if(peaks.forward==0)label.text_tone=ui::TextTone::caution;
            status+="PO "+raw(peaks.forward)+(peaks.forward==0?"!":"")+" ALC "+raw(peaks.alc)+" raw";
        } else status+=usb_.port;
    }
    return changed||was_ready!=ready_||(time_jump&&sending);
}

bool ConsoleRig::can_send() const {
    return !scanning_&&!time_&&current()&&(sideband_=="USB"||sideband_=="LSB");
}
bool ConsoleRig::operator_audio_tx() const {
    return !scanning_&&!time_&&current(true)&&(sideband_=="USB"||sideband_=="LSB")&&
        hardware_.monitor->usb_mod_level().value_or(0)>0;
}
bool ConsoleRig::configure(legacy::Settings& settings,bool sending) {
    if(sending?!can_send():!current())return false;
    settings.device=usb_.pcm;
    settings.exclusive=true;
    settings.mono=!sending;
    settings.channel_mode=sending?audio::ChannelMode::stereo:audio::ChannelMode::left_mono;
    settings.minimum_hardware_rate=48000;
    settings.satellite_if={};
    settings.if_offsets.clear();
    if(!sending) {
        if(wide()) {
            settings.satellite_if=if_tuning();
            if(!settings.satellite_if)return false;
            // The primary channel retains ordinary Legacy audio. Four
            // overlapping channels cover the rest of the usable USB IF.
            settings.if_offsets=browser_if_offsets();
        }
        settings.playback_ready={};
        settings.playback_heartbeat={};
        settings.playback_finish={};
        return true;
    }
    if(playback_)playback_->valid=false;
    const auto playback=playback_=std::make_shared<Playback>();
    const auto radio=hardware_.monitor;
    const auto current=[playback,epoch=epoch_,owner=std::weak_ptr(radio)] {
        const auto radio=owner.lock();
        return radio&&radio->connection_epoch()==epoch&&playback->current();
    };
    settings.playback_ready=[radio,playback,current,usb=usb_,discover=hardware_.discover,mixer=hardware_.playback,
                             native=hardware_.native_mixer](std::stop_token stop) {
        if(!current()||stop.stop_requested()||discover(usb.port,usb.serial)!=usb)return false;
        const auto drive=mixer(usb);
        if(drive.muted) {
            playback->report=Playback::Report::muted;
            throw std::runtime_error("IC-7100 USB playback is muted");
        }
        if(!radio->begin_console_transmit(console_index()))return false;
        playback->started=true;
        matrix_ui::ic7100_prepare_drive(usb,playback->mixer_lease,drive,radio->usb_mod_level(),native);
        playback->keyed=current()&&!stop.stop_requested()&&
            radio->key_transmit(satellite::TransmitKeying::civ,stop,current);
        return playback->keyed;
    };
    settings.playback_heartbeat=[radio,current]{return current()&&radio->transmit_heartbeat();};
    settings.playback_finish=[radio,playback] {
        playback->valid=false;
        if(!playback->started.exchange(false))return;
        radio->transmitting(false);
        const bool restored=playback->mixer_lease.restore();
        if(const auto error=radio->transmit_error();!error.empty())throw std::runtime_error(error);
        if(!restored)throw std::runtime_error("Check IC-7100 PCM level. Mixer restoration failed.");
        if(playback->keyed) {
            playback->peaks=radio->meter_peaks();
            playback->report=Playback::Report::sent;
        }
    };
    return true;
}
}
