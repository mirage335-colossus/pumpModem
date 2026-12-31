#include "radio.hpp"
#include "plan.hpp"
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/audio.hpp"
#include "datapump/execution.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/legacy/session.hpp"
#include "datapump/virtual_radio/device.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace datapump::gui::recovery_ui {
namespace {
using namespace std::chrono;
constexpr auto ft=legacy::Mode::ft4;
constexpr double audio_hz=1500.;
constexpr auto length=15*legacy::sample_rate;
static_assert(legacy::sample_rate==8000);
void check_stop(std::stop_token stop) {
    if(stop.stop_requested())throw std::runtime_error("Recovery cancelled");
}
}

Radio::Radio(matrix_ui::SatelliteHardware hardware):hardware_(std::move(hardware)) {
    hardware_.use_local_defaults();
}
std::uint64_t Radio::receiver_tag() const {return satellite::beacon_receiver_tag(usb_.serial);}
Radio::~Radio() {
    try {stop();} catch(...) {} // Explicit stop reports an unconfirmed restore.
}
void Radio::stop() {
    if(!target_)return;
    target_.reset();
    if(hardware_.monitor->stop()==satellite::RadioRelease::unknown)
        throw std::runtime_error("Check IC-7100. Recovery could not confirm radio restoration.");
}

std::uint64_t Radio::tune(unsigned target,satellite::RigPlan plan,std::stop_token stop_token,bool discovery_probe) {
    check_stop(stop_token);
    const bool survey=target==discovery_target&&plan.receive_only&&!plan.tx_power_watts;
    const bool probe=discovery_probe&&target==discovery_target&&!plan.receive_only&&plan.tx_power_watts.has_value();
    if((!survey&&!probe&&target>=satellite::catalog().size())||!satellite::civ_dial_hz(plan.rx_dial_hz))
        throw std::runtime_error("Invalid recovery target or IC-7100 receive dial");
    const auto device=hardware_.discover(usb_.port,usb_.serial);
    if(!device||device.serial.empty())
        throw std::runtime_error(device.error.empty()?"Paired IC-7100 USB audio unavailable":device.error);
    if(usb_&&device!=usb_)throw std::runtime_error("IC-7100 USB station changed during recovery");
    usb_=device;
    if(!hardware_.monitor)hardware_.monitor=std::make_shared<satellite::Monitor>();
    auto& radio=*hardware_.monitor;
    // Monitor normally permits sub-kHz Doppler updates within a window.
    // Here a new tile must be acknowledged before dating its first sample.
    if(target_==target&&plan.receive_only&&previous_.receive_only&&
       plan.rx_dial_hz!=previous_.rx_dial_hz&&std::abs(plan.rx_dial_hz-previous_.rx_dial_hz)<1000.)
        stop();
    check_stop(stop_token);
    if(!target_)radio.set_auto_reconnect(false);
    target_=target;
    previous_=plan;
    radio.tune(target,plan,0,true,0,usb_.port);
    const auto deadline=steady_clock::now()+seconds(7);
    while(!radio.tuned(target)||(plan.tx_power_watts&&!radio.power_ready(target,*plan.tx_power_watts))) {
        check_stop(stop_token);
        if(steady_clock::now()>=deadline)throw std::runtime_error("Recovery tuning failed · "+radio.status());
        execution::sleep_for(milliseconds(10));
    }
    const auto epoch=radio.connection_epoch();
    for(int i=0;i<15;++i) {
        check_stop(stop_token);
        execution::sleep_for(milliseconds(10));
    }
    if(radio.connection_epoch()!=epoch||!radio.tuned(target)||radio.physical_ptt()||
       hardware_.discover(usb_.port,usb_.serial)!=usb_)
        throw std::runtime_error("Recovery lost paired IC-7100 receive window");
    check_stop(stop_token);
    return epoch;
}

Recording Radio::capture(unsigned target,double dial,std::stop_token token) {
    satellite::RigPlan plan;
    plan.rx_dial_hz=std::round(dial);
    plan.receive_only=true;
    plan.wide_rx=true;
    const auto epoch=tune(target,plan,token);
    auto& radio=*hardware_.monitor;
    Recording recording;
    recording.usb_dial_hz=plan.rx_dial_hz;
    recording.pcm.reserve(length);
    audio::Options options;
    options.exclusive=true;
    options.minimum_hardware_rate=48000;
    options.capture_channels=audio::ChannelMode::left_mono;
    options.request_capture_timing=true;
    std::optional<audio::TimePrediction> stamp;
    options.capture_timing=[&](const audio::TimePrediction& t){stamp=t;};
    options.capture_discontinuity=[] {throw std::runtime_error("Recovery audio gap. Discarding tile.");};
    audio::capture(legacy::sample_rate,usb_.pcm,[&](std::span<const float> block) {
        if(token.stop_requested()||epoch!=radio.connection_epoch())return false;
        if(recording.pcm.empty()&&!block.empty()) {
            const auto now=virtual_radio::utc_now();
            const auto first=now-double(block.size())/legacy::sample_rate;
            recording.start_utc=first;
            if(stamp&&stamp->quality!=audio::TimingQuality::unavailable&&
               stamp->utc_seconds>=first-2&&stamp->utc_seconds<=first+.01)
                recording.start_utc=static_cast<double>(stamp->utc_seconds);
        }
        stamp.reset();
        const auto n=std::min(block.size(),length-recording.pcm.size());
        recording.pcm.insert(recording.pcm.end(),block.begin(),block.begin()+n);
        return recording.pcm.size()<length;
    },token,[](const audio::StreamFormat& format) {
        if(!(format.usable_passband_hz>=2700))
            throw std::runtime_error("Recovery needs a wide USB-D audio passband");
    },options);
    check_stop(token);
    if(recording.pcm.size()!=length||epoch!=radio.connection_epoch()||!radio.tuned(target)||
       hardware_.discover(usb_.port,usb_.serial)!=usb_)
        throw std::runtime_error("Incomplete recovery capture or changed IC-7100 station");
    return recording;
}

void Radio::transmit(unsigned target,double tone0,double watts,std::string_view message,std::stop_token token,
                     bool automatic) {
    last_keyed_=0;last_drive_.clear();
    check_stop(token);
    // The controller already checked the operator's band selection. Recheck
    // relay restrictions independently before touching the station.
    if(!probe_allowed(target,Bands::microwave))throw std::runtime_error("Recovery FT4 probing unavailable for target");
    const auto& mode=satellite::catalog()[target];
    const double offset=std::round(tone0)-mode.uplink_hz;
    if(!(std::abs(offset)<=mode.bandwidth_hz/2-150.))
        throw std::runtime_error("Recovery FT4 probe outside guarded uplink");
    satellite::RigPlan plan;
    plan.tx_lsb=mode.inverting;
    plan.tx_dial_hz=std::round(tone0)+(mode.inverting?audio_hz:-audio_hz);
    plan.rx_dial_hz=std::round(mode.downlink_hz+(mode.inverting?-offset:offset)-audio_hz);
    if(!(watts>0&&watts<=satellite::ic7100_power_scale_watts(plan.tx_dial_hz)))
        throw std::runtime_error("Recovery power outside IC-7100 RF control range");
    plan.tx_power_watts=watts;
    plan.wide_rx=true;
    transmit_plan(target,plan,message,token,automatic);
}

void Radio::transmit_discovery(ProbeWindow request,double tone0,double watts,std::string_view message,
                               std::stop_token token) {
    last_keyed_=0;last_drive_.clear();
    check_stop(token);
    const auto bounded=probe_window(request);
    if(!bounded||!std::isfinite(tone0)||tone0<bounded->low_hz||tone0>bounded->high_hz)
        throw std::runtime_error("Unknown-frequency FT4 probe outside guarded operator window");
    satellite::RigPlan plan;
    // Unknown relay inversion makes its return frequency unknowable. Put
    // the ground transmission itself on USB-D at the requested tone-zero.
    plan.tx_lsb=false;
    plan.tx_dial_hz=std::round(tone0)-audio_hz;
    plan.rx_dial_hz=plan.tx_dial_hz;
    if(!(watts>0&&watts<=satellite::ic7100_power_scale_watts(plan.tx_dial_hz)))
        throw std::runtime_error("Unknown-frequency probe power outside IC-7100 RF control range");
    plan.tx_power_watts=watts;
    plan.wide_rx=true;
    transmit_plan(discovery_target,plan,message,token,false);
}

void Radio::transmit_plan(unsigned target,satellite::RigPlan plan,std::string_view message,
                          std::stop_token token,bool automatic) {
    last_keyed_=0;
    check_stop(token);
    legacy::Settings settings;
    settings.config={ft,audio_hz};
    if(!message.starts_with("CQ ")||message.size()>35||message.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 /")!=message.npos||
       legacy::transmit_samples(settings.config,message)!=legacy::ftx_waveform_samples(ft))
        throw std::runtime_error("Expected one operator FT4 CQ");
    const auto epoch=tune(target,plan,token,target==discovery_target&&!plan.receive_only);
    auto& radio=*hardware_.monitor;
    matrix_ui::Ic7100PcmLease mixer;
    matrix_ui::Ic7100TransmitSnapshot tx;
    tx.opening_watts=*plan.tx_power_watts;
    tx.station=automatic?"Recovery FT4 Auto":"Recovery FT4 fixed";
    std::optional<steady_clock::time_point> requested;
    settings.device=usb_.pcm;
    settings.minimum_hardware_rate=48000;
    settings.exclusive=true;
    settings.mono=false;
    settings.channel_mode=audio::ChannelMode::stereo;
    const auto slot=legacy::FtSlot::next(ft,virtual_radio::now(),steady_clock::now());
    settings.ft_slot=slot;
    const auto current=[token,epoch,monitor=&radio] {
        return !token.stop_requested()&&monitor->connection_epoch()==epoch;
    };
    settings.playback_ready=[&](std::stop_token internal) {
        if(!current()||internal.stop_requested()||hardware_.discover(usb_.port,usb_.serial)!=usb_)return false;
        const auto original=hardware_.playback(usb_);
        if(original.muted)throw std::runtime_error("IC-7100 USB playback is muted");
        if(!radio.begin_transmit(target,*plan.tx_power_watts))return false;
        const bool native=hardware_.native_mixer&&usb_.port!=matrix_ui::virtual_ic7100_port;
        const bool linear_auto=matrix_ui::ic7100_satellite_drive_allowed(automatic,settings.transmit_gain);
        tx.usb_mod=radio.usb_mod_level();
        tx.rf_power=radio.rf_power_level();
        const auto reference=matrix_ui::ic7100_drive_target(original,tx.usb_mod,native,linear_auto);
        tx.playback=matrix_ui::ic7100_prepare_drive(usb_,mixer,original,tx.usb_mod,native,linear_auto);
        tx.reference=reference==matrix_ui::Ic7100DriveTarget::none?"unchanged playback":
            matrix_ui::ic7100_drive_reference(original,tx.playback,reference);
        // An edit during preparation should fail before asking for PTT.
        // Repeat the same check at the monitor's final authorization point,
        // under its lock, without calling back into the monitor.
        const auto prepared=[device=usb_,expected=tx.playback,discover=hardware_.discover,read=hardware_.playback] {
            const auto paired=discover(device.port,device.serial);
            return paired==device&&matrix_ui::ic7100_playback_matches(device,expected,paired,read(paired));
        };
        if(!current()||internal.stop_requested())return false;
        if(!prepared())throw std::runtime_error("Paired IC-7100 playback changed during FT4 preparation");
        requested=steady_clock::now();
        tx.keyed=radio.key_transmit(satellite::TransmitKeying::civ,internal,[current,slot,prepared] {
            if(!current()||!prepared())return false;
            const auto now=virtual_radio::now();
            return current()&&now<slot.utc&&slot.clock_valid(now,steady_clock::now());
        });
        return tx.keyed;
    };
    settings.playback_heartbeat=[&] {return current()&&radio.transmit_heartbeat();};
    settings.playback_finish=[&] {
        radio.transmitting(false);
        if(requested)last_keyed_=duration<double>(steady_clock::now()-*requested).count();
        const auto restored=mixer.restore();
        if(tx.keyed) {
            tx.meters=radio.meter_status();
            last_drive_=matrix_ui::ic7100_transmit_summary(tx);
        }
        if(const auto error=radio.transmit_error();!error.empty())throw std::runtime_error(error);
        if(!restored)throw std::runtime_error("Check IC-7100 PCM level. Mixer restoration failed.");
    };
    // Legacy owns one reserved slot, refuses late playback, and calls the
    // finish hook even on cancellation, device-open failure or an underrun.
    legacy::Session session;
    session.configure(settings);
    session.transmit_text(std::string(message));
    std::stop_callback cancel(token,[&]{session.cancel();});
    while(session.active())execution::sleep_for(milliseconds(10));
    const auto done=session.poll();
    if(!done.error.empty())throw std::runtime_error(done.error);
    check_stop(token);
    if(!requested||done.sent_bytes!=message.size()||done.tx_samples!=legacy::ftx_waveform_samples(ft)||
       done.generated_samples!=done.tx_samples)
        throw std::runtime_error("Recovery FT4 playback incomplete");
}
}
