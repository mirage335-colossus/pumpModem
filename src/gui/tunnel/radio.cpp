#include "../oscillator_access.hpp"
#include "../matrix/ic7100_mixer.hpp"
#include "radio.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/audio.hpp"
#include "datapump/satellite/uplink.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

namespace datapump::gui::tunnel_ui {
namespace {
using namespace std::chrono;
void check_stop(std::stop_token token) {
    if(token.stop_requested())throw std::runtime_error("Satellite Tunnel radio cancelled");
}
double dial(double hz) {
    if(!satellite::civ_dial_hz(hz))throw std::runtime_error("Invalid Satellite Tunnel radio dial");
    return std::round(hz);
}
RadioTuning tuning(RadioTuning value) {
    return {dial(value.rx_hz),dial(value.tx_hz),value.ssb_rx,value.scheduled_fm,value.allow_drive,value.echo_if};
}
double utc_now() {
    return virtual_radio::utc_now();
}
}

struct Radio::Impl {
    matrix_ui::SatelliteHardware hardware;
    TransportFactory transport;
    matrix_ui::Ic7100Usb usb;
    std::string manual_device;
    audio::ChannelMode capture_channel=audio::ChannelMode::left_mono;
    std::unique_ptr<satellite::Rig> rig;
    matrix_ui::Ic7100PcmLease drive_lease;
    std::optional<matrix_ui::Ic7100Playback> verified_playback;
    std::optional<unsigned> prepared_usb_mod;
    satellite::RigPlan plan;
    unsigned packet_norad=0;
    bool passive_page=false;
    bool configured=false;
    std::optional<bool> scheduled_fm;
    std::jthread capture;
    std::mutex mutex;
    std::condition_variable_any ready;
    std::deque<RadioBlock> queue;
    std::size_t queued=0;
    std::uint64_t capture_generation=0;
    bool buffer_search=false;
    RadioBlock::VirtualQueue practice;
    std::exception_ptr capture_error;
    bool capture_ready=false,capture_finished=false,suppress=false,pending_gap=true;
    double capture_dial=0;
    double capture_passband_hz=0;
    std::optional<bool> scheduled_echo_if;

    Impl(matrix_ui::SatelliteHardware hw,TransportFactory tf,matrix_ui::Ic7100Usb expected)
        :hardware(std::move(hw)),transport(std::move(tf)),usb(std::move(expected)) {
        hardware.use_local_defaults();
    }
    void paired() {
        if(!manual_device.empty())throw std::runtime_error("Stop manual audio before operating the radio");
        const auto current=hardware.discover(usb.port,usb.serial);
        if(!current||current.serial.empty())
            throw std::runtime_error(current.error.empty()?"Paired IC-7100 USB audio unavailable":current.error);
        if(usb&&current!=usb)throw std::runtime_error("IC-7100 USB station changed during Satellite Tunnel");
        // The capture provider borrows usb.pcm for its open lifetime. Never
        // rewrite even an equal endpoint string while that owner is running.
        if(!usb)usb=current;
        if(!rig)rig=transport?std::make_unique<satellite::Rig>(transport()):std::make_unique<satellite::Rig>(usb.port);
    }
    void clear_locked() {
        ++capture_generation;
        if(usb.pcm==virtual_radio::device_id)practice.cleared_blocks+=queue.size();
        queue.clear();queued=0;pending_gap=true;
        ready.notify_all();
    }
    void discard(bool value) {
        std::lock_guard lock(mutex);
        suppress=value;
        clear_locked();
    }
    void capture_ok() {
        std::lock_guard lock(mutex);
        if(capture_error)std::rethrow_exception(capture_error);
        if(capture_finished)throw std::runtime_error("Satellite Tunnel capture stopped unexpectedly");
    }
    void tune(satellite::RigPlan next,std::stop_token token) {
        check_stop(token);
        paired();
        const bool packet=usb.port==virtual_radio::device_id&&packet_norad&&
            (next.profile==satellite::RigProfile::tunnel_fm_data||
             next.profile==satellite::RigProfile::tunnel_if);
        next.tunnel_norad=packet?packet_norad:0;
        // Small same-mode Doppler steps preserve the AFSK audio stream.
        // Resetting the decoder at every correction would make a long
        // divided-rate block impossible to collect across a pass.
        const bool changed=!configured||next.profile!=plan.profile||next.wide_rx!=plan.wide_rx||
            next.tunnel_echo_if!=plan.tunnel_echo_if||
            next.tunnel_norad!=plan.tunnel_norad||
            ((next.wide_rx||next.profile==satellite::RigProfile::tunnel_if||
              next.tunnel_echo_if||
              next.profile==satellite::RigProfile::time_usb)&&
             next.rx_dial_hz!=plan.rx_dial_hz)||
            std::abs(next.rx_dial_hz-plan.rx_dial_hz)>=1000.;
        if(changed)discard(true);
        try {
            const auto error=rig->tune(next,false,false,token);
            if(!error.empty())throw std::runtime_error(error);
            plan=next;configured=true;
            std::lock_guard lock(mutex);
            capture_dial=next.rx_dial_hz;
            buffer_search=packet&&passive_page;
            suppress=false;
        } catch(...) {
            discard(true);
            throw;
        }
        check_stop(token);
    }
    void ensure_capture(std::stop_token token,bool if_rx=false) {
        check_stop(token);
        if(!capture.joinable()) {
            capture=std::jthread([this,if_rx](std::stop_token stop) {
                try {
                    audio::Options options;
                    options.exclusive=manual_device.empty();
                    if(options.exclusive||if_rx)options.minimum_hardware_rate=radio_sample_rate;
                    options.capture_channels=capture_channel;
                    options.request_capture_timing=true;
                    std::optional<audio::TimePrediction> timestamp;
                    options.capture_timing=[&](const auto& stamp){timestamp=stamp;};
                    options.capture_discontinuity=[this] {
                        std::lock_guard lock(mutex);
                        if(usb.pcm==virtual_radio::device_id)++practice.stream_breaks;
                        clear_locked();
                    };
                    const auto& device=manual_device.empty()?usb.pcm:manual_device;
                    audio::capture(radio_sample_rate,device,[&](std::span<const float> pcm) {
                        double first=utc_now()-double(pcm.size())/radio_sample_rate;
                        if(timestamp&&timestamp->quality!=audio::TimingQuality::unavailable&&
                           std::isfinite(double(timestamp->utc_seconds))&&
                           timestamp->utc_seconds>=first-2&&timestamp->utc_seconds<=first+.1)
                            first=double(timestamp->utc_seconds);
                        timestamp.reset();
                        std::unique_lock lock(mutex);
                        const auto captured_dial=capture_dial;
                        if(device==virtual_radio::device_id) {
                            // A cold page search can take several hundred ms.
                            // Let the existing capture thread fill one second
                            // of the FIFO during that burst, then slow the
                            // scene rather than dropping any receiver input.
                            const auto generation=capture_generation;
                            ready.wait(lock,stop,[&] {
                                return suppress||generation!=capture_generation||
                                    (buffer_search?queued+pcm.size()<=radio_sample_rate:
                                                   queued<2*virtual_radio::block_size);
                            });
                            // A retune, pause or PTT can clear the queue while
                            // this callback is waiting with pre-change audio.
                            if(generation!=capture_generation) {
                                ++practice.cleared_blocks;
                                return !stop.stop_requested();
                            }
                        }
                        if(stop.stop_requested())return false;
                        if(suppress||pcm.empty())return true;
                        if(pcm.size()>radio_queue_samples-queued)
                            throw std::runtime_error("Satellite Tunnel RX backlog exceeded four-second audio queue");
                        RadioBlock block{first,captured_dial,pending_gap,{pcm.begin(),pcm.end()}};
                        pending_gap=false;
                        queued+=pcm.size();queue.push_back(std::move(block));
                        if(device==virtual_radio::device_id)
                            practice.peak=std::max<std::uint64_t>(practice.peak,queued);
                        ready.notify_all();
                        return true;
                    },stop,[this,if_rx](const audio::StreamFormat& format) {
                        if(format.logical_rate!=radio_sample_rate||
                           ((manual_device.empty()||if_rx)&&format.hardware_rate<radio_sample_rate)||
                           !(format.usable_passband_hz>=2700))
                            throw std::runtime_error("Satellite Tunnel requires 48 kHz PCM with a 2.7 kHz audio passband");
                        std::lock_guard lock(mutex);
                        capture_passband_hz=format.usable_passband_hz;
                        capture_ready=true;ready.notify_all();
                    },options);
                } catch(...) {
                    std::lock_guard lock(mutex);
                    capture_error=std::current_exception();
                }
                std::lock_guard lock(mutex);
                capture_finished=true;ready.notify_all();
            });
        }
        const auto deadline=steady_clock::now()+seconds(7);
        std::unique_lock lock(mutex);
        ready.wait_until(lock,token,deadline,[this]{return capture_ready||capture_error||capture_finished;});
        check_stop(token);
        if(capture_error)std::rethrow_exception(capture_error);
        if(capture_finished)throw std::runtime_error("Satellite Tunnel capture stopped unexpectedly");
        if(!capture_ready)throw std::runtime_error("Satellite Tunnel USB capture startup timed out");
        if(if_rx&&capture_passband_hz<18000.)
            throw std::runtime_error("12 kHz IF needs a verified USB audio passband through 18 kHz");
    }
    RadioBlock receive(double hz,std::size_t max_samples,std::stop_token token,
                       satellite::RigProfile profile,bool wide_rx=false) {
        check_stop(token);
        if(!max_samples||max_samples>radio_max_receive_samples)
            throw std::runtime_error("Satellite Tunnel receive block must contain 1..48000 samples");
        const auto frequency=dial(hz);
        auto next=plan;
        const bool if_rx=profile==satellite::RigProfile::tunnel_if;
        if(!configured||profile!=satellite::RigProfile::tunnel_fm_data||plan.profile!=profile) {
            next={};
            next.profile=profile;
            next.receive_only=true;
        }
        next.wide_rx=wide_rx;
        next.rx_dial_hz=frequency;
        // Prove the existing 48 kHz path carries the complete 12 kHz IF
        // before changing the radio's shared USB output from AF to IF.
        if(if_rx) {
            paired();
            ensure_capture(token,true);
        }
        tune(next,token);
        ensure_capture(token,if_rx);
        return read(max_samples,token);
    }
    RadioBlock read(std::size_t max_samples,std::stop_token token) {
        std::unique_lock lock(mutex);
        ready.wait(lock,token,[this]{return !queue.empty()||capture_error||capture_finished;});
        check_stop(token);
        if(capture_error)std::rethrow_exception(capture_error);
        if(queue.empty())throw std::runtime_error("Satellite Tunnel capture stopped unexpectedly");
        auto& front=queue.front();
        const auto count=std::min(max_samples,front.pcm.size());
        RadioBlock result{front.start_utc,front.rx_hz,front.discontinuity,{front.pcm.begin(),front.pcm.begin()+count}};
        queued-=count;
        if(usb.pcm==virtual_radio::device_id) {
            result.practice=practice;
            result.practice.queued=queued;
        }
        ready.notify_all();
        if(count==front.pcm.size())queue.pop_front();
        else {
            front.pcm.erase(front.pcm.begin(),front.pcm.begin()+count);
            front.start_utc+=double(count)/radio_sample_rate;
            front.discontinuity=false;
        }
        return result;
    }
    void stop() {
        if(capture.joinable()) {
            capture.request_stop();ready.notify_all();capture.join();
        }
        std::string error;
        if(!drive_lease.restore())error="paired mixer restoration unconfirmed";
        if(rig) {
            try {
                const auto release=rig->release();
                if(!release.empty())
                    error=(error.empty()?std::string{}:error+" · ")+"radio restoration unconfirmed: "+release;
            } catch(const std::exception& e) {
                error=(error.empty()?std::string{}:error+" · ")+"radio restoration unconfirmed: "+e.what();
            }
            rig.reset();
        }
        configured=false;manual_device.clear();capture_channel=audio::ChannelMode::left_mono;
        scheduled_fm.reset();
        scheduled_echo_if.reset();
        verified_playback.reset();
        prepared_usb_mod.reset();
        {
            std::lock_guard lock(mutex);
            clear_locked();capture_error={};capture_ready=false;capture_finished=false;suppress=false;capture_passband_hz=0;
            practice={};buffer_search=false;
        }
        if(!error.empty())throw std::runtime_error("Check IC-7100. Satellite Tunnel cleanup: "+error);
    }
};

Radio::Radio(matrix_ui::SatelliteHardware hardware,TransportFactory transport,matrix_ui::Ic7100Usb expected):
    impl_(std::make_unique<Impl>(std::move(hardware),std::move(transport),std::move(expected))) {}
Radio::~Radio() {try {stop();}catch(...) {}}
void Radio::stop() {impl_->stop();}
void Radio::pause_receive() {impl_->discard(true);}
double Radio::queued_seconds() const {
    std::lock_guard lock(impl_->mutex);
    return double(impl_->queued)/radio_sample_rate;
}
void Radio::track_packet(unsigned norad,bool passive_page) {
    impl_->packet_norad=norad;
    impl_->passive_page=passive_page;
}
RadioBlock Radio::receive(double hz,std::size_t count,std::stop_token stop) {
    if(impl_->configured&&impl_->plan.tunnel_echo_if)
        throw std::runtime_error("Wide IF echo capture is selected; use receive_if for this radio session");
    return impl_->receive(hz,count,stop,satellite::RigProfile::tunnel_fm_data);
}
RadioBlock Radio::receive_ssb(double hz,std::size_t count,std::stop_token stop) {
    if(impl_->configured&&impl_->plan.tunnel_echo_if)
        throw std::runtime_error("Wide IF echo capture is selected; use receive_if for this radio session");
    return impl_->receive(hz,count,stop,satellite::RigProfile::tunnel_fm_data,true);
}
RadioBlock Radio::receive_usb(double hz,std::size_t count,std::stop_token stop) {
    if(!std::isfinite(hz)||hz<ic7100.direct_rx_floor_hz)throw std::runtime_error("IC-7100 USB-D receive dial is below its 30 kHz coverage");
    return impl_->receive(hz,count,stop,satellite::RigProfile::data,true);
}
RadioBlock Radio::receive_time(double hz,std::size_t count,std::stop_token stop) {
    if(!std::isfinite(hz)||hz<ic7100.direct_rx_floor_hz)throw std::runtime_error("IC-7100 time receive dial is below its 30 kHz coverage");
    return impl_->receive(hz,count,stop,satellite::RigProfile::time_usb);
}
RadioBlock Radio::receive_if(double hz,std::size_t count,std::stop_token stop) {
    if(!std::isfinite(hz)||hz<ic7100.direct_rx_floor_hz)throw std::runtime_error("IC-7100 IF receive dial is below its 30 kHz coverage");
    // Continue using the scheduled FM-D split after PTT. The
    // IF is selected by its persisted receive-output setting, so a normal
    // echo poll needs only a same-profile Doppler retune and raw IF read.
    const auto profile=impl_->configured&&impl_->plan.profile==satellite::RigProfile::tunnel_fm_data&&
        impl_->plan.tunnel_echo_if?satellite::RigProfile::tunnel_fm_data:
                                  satellite::RigProfile::tunnel_if;
    return impl_->receive(hz,count,stop,profile);
}
RadioBlock Radio::receive_manual(const std::string& device,std::string_view channels,
                                 bool if_rx,std::size_t count,std::stop_token stop) {
    check_stop(stop);
    if(!count||count>radio_max_receive_samples)
        throw std::runtime_error("Satellite Tunnel receive block must contain 1..48000 samples");
    if(device.empty()||(channels!="left"&&channels!="right"&&channels!="stereo"))
        throw std::runtime_error("Select a manual audio device and channel");
    const auto channel=channels=="stereo"?audio::ChannelMode::stereo:
        channels=="right"?audio::ChannelMode::right_mono:audio::ChannelMode::left_mono;
    auto& p=*impl_;
    if(p.rig||(p.capture.joinable()&&(p.manual_device!=device||p.capture_channel!=channel)))
        throw std::runtime_error("Stop capture before changing manual audio");
    if(!p.capture.joinable()) {
        p.manual_device=device;
        p.capture_channel=channel;
        p.capture_dial=0;
    }
    p.ensure_capture(stop,if_rx);
    return p.read(count,stop);
}

void Radio::transmit(RadioTuning requested,double requested_power_watts,std::span<const float> pcm,
                     bool approved,std::stop_token token,std::function<RadioTuning()> doppler,
                     std::function<bool()> still_authorized,
                     std::function<void(std::span<const float>)> on_transmit_samples,
                     const PacketTones& relay_tones,std::function<void()> playback_complete) {
    check_stop(token);
    if(!approved)throw std::runtime_error("Satellite Tunnel transmission requires explicit operator approval");
    requested=tuning(requested);
    if(!std::isfinite(requested_power_watts)||requested_power_watts<=0)
        throw std::runtime_error("Satellite Tunnel RF power must be positive finite watts");
    auto& s=*impl_;
    if(requested.scheduled_fm&&requested.ssb_rx)
        throw std::runtime_error("Scheduled SONATE-2 fields require FM-D transmit");
    if(requested.echo_if&&(!requested.scheduled_fm||requested.ssb_rx))
        throw std::runtime_error("Wide IF echo capture requires the scheduled FM-D split");
    if(requested.scheduled_fm&&s.scheduled_echo_if&&*s.scheduled_echo_if!=requested.echo_if)
        throw std::runtime_error("Satellite Tunnel echo profile changed during the scheduled pass");
    if(pcm.empty()||pcm.size()>radio_max_transmit_samples||
       std::ranges::any_of(pcm,[](float value){return !std::isfinite(value)||std::abs(value)>1;}))
        throw std::runtime_error("Invalid Satellite Tunnel 48 kHz transmit PCM block");
    if(s.scheduled_fm&&*s.scheduled_fm!=requested.scheduled_fm)
        throw std::runtime_error("Satellite Tunnel transmission profile changed during the scheduled pass");
    // Prove the paired capture device can carry the 12 kHz IF before changing
    // the shared ACC/USB output selection or starting the approved keying path.
    if(requested.echo_if) {
        s.paired();
        s.ensure_capture(token,true);
    }
    if(requested.scheduled_fm&&!s.scheduled_echo_if)s.scheduled_echo_if=requested.echo_if;
    const auto station=s.usb.port==virtual_radio::device_id?virtual_radio::endpoint():nullptr;
    const auto epoch=station?station->epoch():0;
    if(!s.scheduled_fm)s.scheduled_fm=requested.scheduled_fm;
    satellite::RigPlan plan;
    plan.profile=satellite::RigProfile::tunnel_fm_data;
    plan.wide_rx=requested.ssb_rx;
    plan.tunnel_echo_if=requested.echo_if;
    plan.rx_dial_hz=requested.rx_hz;plan.tx_dial_hz=requested.tx_hz;
    plan.tx_power_watts=satellite::ic7100_drive_watts(requested.tx_hz,requested_power_watts);
    // Construct the full split/power once. It remains in RX after this send,
    // so the delayed echo does not pay another mode/power setup or audio open.
    s.tune(plan,token);
    s.ensure_capture(token,requested.echo_if);
    s.discard(true);
    std::exception_ptr failure;
    std::string release_error;
    std::size_t position=0;
    bool keyed=false;
    try {
        auto playback=s.hardware.playback(s.usb);
        if(playback.muted)throw std::runtime_error("IC-7100 USB playback is muted");
        const bool native=s.hardware.native_mixer&&s.usb.port!=matrix_ui::virtual_ic7100_port;
        const auto usb_mod=s.rig->usb_mod_level();
        if(native) {
            s.paired();
            if(playback.description.empty()&&(requested.scheduled_fm||requested.allow_drive))
                throw std::runtime_error("Paired IC-7100 playback level is unknown for FM-D");
            if(s.verified_playback&&playback!=*s.verified_playback)
                throw std::runtime_error("Paired IC-7100 playback changed during FM-D operation");
            if(s.prepared_usb_mod&&!requested.allow_drive) {
                if(!s.drive_lease.restore())
                    throw std::runtime_error("Paired mixer restoration unconfirmed");
                s.prepared_usb_mod.reset();
                playback=s.hardware.playback(s.usb);
                if(playback.muted||playback.description.empty())
                    throw std::runtime_error("Paired IC-7100 playback readback failed after mixer restore");
            } else if(requested.allow_drive) {
                if(!usb_mod.value_or(0))throw std::runtime_error("IC-7100 USB MOD is muted or unavailable");
                if(s.prepared_usb_mod&&s.prepared_usb_mod!=usb_mod)
                    throw std::runtime_error("IC-7100 USB MOD changed during FM-D operation");
                if(!s.prepared_usb_mod) {
                    // The uplink is always FM-D, even for a USB-D reply.
                    // Use the deviation reference, never the linear drive.
                    playback=matrix_ui::ic7100_prepare_drive(s.usb,s.drive_lease,playback,
                        usb_mod,s.hardware.native_mixer,false);
                    s.prepared_usb_mod=usb_mod;
                }
            }
            s.verified_playback=playback;
        }
        audio::Options options;
        options.exclusive=true;
        options.minimum_hardware_rate=radio_sample_rate;
        options.interactive_playback=true;
        options.playback_discontinuity=[](const std::string& reason) {
            throw std::runtime_error("Satellite Tunnel playback discontinuity: "+reason);
        };
        audio::playback(radio_sample_rate,s.usb.pcm,[&](std::span<float> output) {
            check_stop(token);
            s.capture_ok();
            if(!keyed)throw std::runtime_error("Satellite Tunnel playback started before verified PTT");
            if(position==pcm.size())return std::size_t{0};
            const auto count=std::min(output.size(),pcm.size()-position);
            std::copy_n(pcm.begin()+position,count,output.begin());
            if(on_transmit_samples)on_transmit_samples(pcm.subspan(position,count));
            position+=count;
            return count;
        },token,[&](const audio::StreamFormat& format) {
            check_stop(token);
            if(format.logical_rate!=radio_sample_rate||format.hardware_rate<radio_sample_rate||
               !(format.usable_passband_hz>=2700)||keyed)
                throw std::runtime_error("Satellite Tunnel requires one paired 48 kHz USB playback stream");
            s.paired();
            if(doppler) {
                const auto corrected=tuning(doppler());
                if(corrected.scheduled_fm!=requested.scheduled_fm||
                   corrected.ssb_rx!=requested.ssb_rx||
                   corrected.allow_drive!=requested.allow_drive||corrected.echo_if!=requested.echo_if)
                    throw std::runtime_error("Satellite Tunnel Doppler callback changed the scheduled transmission profile");
                if(satellite::ic7100_power_group(corrected.rx_hz)!=satellite::ic7100_power_group(requested.rx_hz)||
                   satellite::ic7100_power_group(corrected.tx_hz)!=satellite::ic7100_power_group(requested.tx_hz))
                    throw std::runtime_error("Satellite Tunnel Doppler correction changed radio band");
                plan.rx_dial_hz=corrected.rx_hz;plan.tx_dial_hz=corrected.tx_hz;
                s.tune(plan,token);
                s.discard(true);
            }
            const auto error=s.rig->key_transmit([&] {
                if(token.stop_requested()||(still_authorized&&!still_authorized())||
                   (station&&station->epoch()!=epoch))return false;
                // Slot authorization can wait, and Doppler can retune. Check
                // the actual playback path after both, just before PTT.
                if(native) {
                    s.paired();
                    if(s.rig->usb_mod_level()!=usb_mod||s.hardware.playback(s.usb)!=playback)
                        throw std::runtime_error("Paired IC-7100 playback changed during FM-D preparation");
                }
                return !token.stop_requested();
            });
            if(!error.empty())throw std::runtime_error(error);
            keyed=true;
            if(station&&!relay_tones.down.empty())station->packet_waveform(relay_tones.up,relay_tones.down);
        },audio::ChannelMode::stereo,options);
        check_stop(token);
        if(!keyed||position!=pcm.size())throw std::runtime_error("Satellite Tunnel playback incomplete");
        if(station&&!relay_tones.down.empty()) {
            if(station->epoch()!=epoch)throw std::runtime_error("Virtual pass changed during transmission");
            station->packet_complete();
        }
        if(playback_complete)playback_complete();
    } catch(...) {failure=std::current_exception();}
    // The rig owns uncertain key attempts too. Always finish, including when
    // the output open, on_format, key acknowledgement or source callback fails.
    try {release_error=s.rig->finish_transmit();}
    catch(const std::exception& error) {release_error=error.what();}
    std::string mixer_error;
    if(failure||!release_error.empty()) {
        const bool restored=s.drive_lease.restore();
        s.verified_playback.reset();
        s.prepared_usb_mod.reset();
        if(!restored)mixer_error="paired mixer restoration unconfirmed";
    }
    if(release_error.empty())s.discard(false);
    if(!release_error.empty()||!mixer_error.empty()) {
        std::string message="Check IC-7100.";
        if(!release_error.empty())message+=" Satellite Tunnel PTT release unconfirmed: "+release_error+".";
        if(!mixer_error.empty())message+=" Satellite Tunnel "+mixer_error+".";
        if(failure)try {std::rethrow_exception(failure);}
            catch(const std::exception& error){message+=" Original operation error: "+std::string(error.what())+".";}
        throw std::runtime_error(std::move(message));
    }
    if(failure)std::rethrow_exception(failure);
}
}
