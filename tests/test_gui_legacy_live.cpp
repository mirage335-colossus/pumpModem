#include "datapump/received_text.hpp"
#include "application.hpp"
#include "theme.hpp"
#include "legacy/controller.hpp"
#include "legacy/world_map.hpp"
#include "legacy/morse_suite.hpp"
#include "legacy/practice_display.hpp"
#include "../src/gui/matrix/ic7100_hardware.hpp"
#include "fixture_satellite_radio.hpp"
#include "legacy_pcsk_fixture.hpp"
#include "datapump/legacy/modem.hpp"
#include "datapump/legacy/frequencies.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/legacy/session.hpp"
#include "datapump/legacy/practice.hpp"
#include "datapump/legacy/auth.hpp"
#include "datapump/legacy/fec.hpp"
#include "datapump/legacy/browser.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/audio.hpp"
#include "datapump/resampler.hpp"
#include <atomic>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <numbers>
#include <optional>
#include <ranges>
#include <sstream>
#include <thread>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
using namespace std::chrono_literals;
static bool unsigned_label(const unsigned char* rgb) {
    using namespace datapump::gui;
    return theme::Rgb{rgb[0],rgb[1],rgb[2]}==theme::unsigned_text;
}
namespace fixture {
std::mutex mutex;
std::vector<float> input,output;
std::size_t position=0;
std::atomic<int> inputs=0,outputs=0,capture_starts=0,default_captures=0;
std::atomic<unsigned> playback_starts=0;
std::atomic<bool> playback_had_input=false;
// Optional wall-clock observation of the first generated playback block.
std::atomic<bool> timestamp_playback=false;
std::atomic<std::int64_t> first_playback_us=0;
std::atomic<bool> overlap=false;
std::atomic<datapump::audio::ChannelMode> channels=datapump::audio::ChannelMode::stereo;
std::atomic<datapump::audio::ChannelMode> input_channels=datapump::audio::ChannelMode::stereo;
std::atomic<double> gain=1.0;
std::atomic<bool> exclusive=false;
std::atomic<bool> accelerated=false,interactive=false;
std::atomic<bool> pause_sidetone=false,sidetone_paused=false;
std::atomic<bool> suite_fast=false,suite_pause=false,suite_blocked=false;
std::atomic<bool> pause_after_block=false,fail_after_block=false;
std::atomic<bool> suite_capture=false;
// 0 uses the ordinary fixture, 1 loops practice playback into a real-time
// microphone, 2 supplies continuous silence to that microphone.
std::atomic<int> suite_loopback=0;
std::size_t loopback_position=0;
std::vector<float> loopback_audio;
std::atomic<unsigned> sidetone_frames=40;
std::atomic<bool> signed_modes=false;
std::string device,capture_device,playback_device;
// Simulated manual ALL/USB receiver. The controller receives only ordinary
// live-paced audio. Neither RF nor the injected errors reach its estimators.
std::atomic<unsigned> ats_rf=0;
// Local 10 MHz frequency-reference fixture. A separate thread follows the
// mocked radio VFO while this source emits the corresponding USB beat.
std::atomic<std::uint64_t> reference_dial_hz=0;
// Optional paced FT8 station for the opt-in scan review fixture. The signal
// is synthesized only from public standard messages and never enters TX.
std::atomic<bool> ft_cal_scan_stream=false;
std::atomic<bool> ft_cal_scan_ft4=false;
std::array<std::vector<std::complex<float>>,3> ft_cal_frames;
std::array<std::vector<std::complex<float>>,3> ft_cal_ft4_frames,ft_other_slot;
void ats_input(unsigned rf,unsigned rate,const datapump::audio::CaptureCallback& consume,std::stop_token stop,
               double shift_ppm=12.,double sample_ppm=30.,
               const std::function<bool()>& keep_going=[]{return true;}) {
    using namespace std::chrono;
    constexpr double tau=2*std::numbers::pi;
    const double beat=1000.-(rf-1000.)*shift_ppm*1e-6;
    const auto start=steady_clock::now();
    // Align the simulated WWV envelope with the same second boundary on
    // each retune, independently of when the capture thread starts.
    const double origin=duration_cast<microseconds>(system_clock::now().time_since_epoch()).count()%1000000*1e-6;
    std::array<float,400> block;
    std::size_t i=0;
    while(!stop.stop_requested()) {
        for(auto& x:block) {
            const double t=origin+double(i++)/(rate*(1.+sample_ppm*1e-6));
            const auto second=static_cast<unsigned>(t);
            const double within=t-second;
            const double end=second%10==9?.8:second%3==0?.5:.2;
            const double envelope=within>=.03&&within<.99?(within<end?1.:.3):0.;
            x=float((.5+.18*envelope*std::cos(tau*100*t+.4)+.18*std::cos(tau*600*t))*
                    std::cos(tau*beat*t+.7));
        }
        std::this_thread::sleep_until(start+duration<double>(double(i)/rate));
        if(!consume(block)||!keep_going())break;
    }
}
}
namespace datapump::audio {
std::vector<Device> devices() {return {{"fixture","Test input"}};}
void capture(std::uint32_t rate,const std::string& device,const CaptureCallback& consume,std::stop_token stop,StreamFormatCallback format) {
    if(device=="default")++fixture::default_captures;
    ++fixture::capture_starts;++fixture::inputs;if(fixture::outputs||fixture::inputs>1)fixture::overlap=true;
    if(format)format({rate,rate,rate==48000?22000.:3900.,4096});
    if(const auto rf=fixture::ats_rf.load()) {
        fixture::ats_input(rf,rate,consume,stop);--fixture::inputs;return;
    }
    if(fixture::ft_cal_scan_stream&&rate==48000) {
        // Quiet USB IF during the satellite leg. Keep the same 50 ms
        // cadence as terrestrial audio, on the actual ADC sample clock.
        const auto start=std::chrono::steady_clock::now();
        std::array<float,2400> block{};
        for(unsigned n=1;!stop.stop_requested();++n) {
            std::this_thread::sleep_until(start+50ms*n);
            if(!consume(block))break;
        }
        --fixture::inputs;return;
    }
    if(fixture::ft_cal_scan_stream&&rate==legacy::sample_rate) {
        using namespace std::chrono;
        constexpr std::array<double,3> audio{700.,1450.,2250.};
        constexpr std::array<double,3> scale{19.,17.,18.};
        const auto steady=steady_clock::now();
        const auto wall=system_clock::now();
        std::uint64_t samples=0;
        while(!stop.stop_requested()) {
            std::array<float,400> block{};
            for(std::size_t i=0;i<block.size();++i) {
                const auto instant=wall+duration_cast<system_clock::duration>(duration<double>(double(samples+i)/rate));
                const auto mode=fixture::ft_cal_scan_ft4?legacy::Mode::ft4:legacy::Mode::ft8;
                const auto slot=legacy::FtSlot::boundary_at(mode,instant);
                const double within=duration<double>(instant-slot).count();
                const double frame=within-duration<double>(legacy::FtSlot::offset(mode)).count();
                if(frame>=0) {
                    for(unsigned station=0;station<fixture::ft_cal_frames.size();++station) {
                        const double index=frame*rate/(1.+scale[station]*1e-6);
                        const auto position=static_cast<std::size_t>(index);
                        const bool alternate=mode==legacy::Mode::ft4&&!fixture::ft_other_slot[station].empty()&&
                            legacy::FtSlot::parity(mode,slot)==legacy::FtParity::odd;
                        const auto& waveform=alternate?fixture::ft_other_slot[station]:
                            mode==legacy::Mode::ft4?fixture::ft_cal_ft4_frames[station]:fixture::ft_cal_frames[station];
                        if(position+1<waveform.size()) {
                            const auto z=waveform[position]+float(index-position)*(waveform[position+1]-waveform[position]);
                            const double phase=2*std::numbers::pi*audio[station]*frame;
                            block[i]+=.19f*(z.real()*std::cos(phase)-z.imag()*std::sin(phase));
                        }
                    }
                }
            }
            samples+=block.size();
            std::this_thread::sleep_until(steady+duration<double>(double(samples)/rate));
            if(!consume(block))break;
        }
        --fixture::inputs;return;
    }
    double reference_phase=0;
    const auto first_reference=std::chrono::steady_clock::now();
    unsigned reference_samples=0;
    while(!stop.stop_requested()) {
        std::vector<float> block;
        const int loopback=fixture::suite_loopback.load();
        if(const auto dial=fixture::reference_dial_hz.load();dial>=9997000&&dial<=9999500) {
            block.resize(400);
            // Model a local 10 MHz source through independent RF and sample
            // clock errors. The generated input follows each physical VFO
            // readback rather than the controller's requested dial.
            const double tone=(10000000.-double(dial)*(1.+.12e-6))/(1.-6e-6);
            const double step=2*std::numbers::pi*tone/rate;
            for(auto& x:block) {
                x=float(.45*std::cos(reference_phase));
                reference_phase=std::remainder(reference_phase+step,2*std::numbers::pi);
            }
            reference_samples+=block.size();
            std::this_thread::sleep_until(first_reference+std::chrono::duration<double>(double(reference_samples)/rate));
        } else if(fixture::reference_dial_hz.load()==2499000) {
            fixture::ats_input(2500000,rate,consume,stop,.12,-6,
                []{return fixture::reference_dial_hz.load()==2499000;});
        } else if(loopback) {
            block.resize(400);
            // Consume the contiguous stream as a device would. Scheduling
            // jitter may delay a block, but cannot skip samples inside a mark.
            std::lock_guard lock(fixture::mutex);
            if(loopback==1) {
                auto& position=fixture::loopback_position;
                const auto n=std::min(block.size(),fixture::loopback_audio.size()-position);
                std::copy_n(fixture::loopback_audio.begin()+position,n,block.begin());
                position+=n;
            }
        } else {
            std::lock_guard lock(fixture::mutex);const auto count=std::min<std::size_t>(400,fixture::input.size()-fixture::position);
            block.assign(fixture::input.begin()+static_cast<std::ptrdiff_t>(fixture::position),fixture::input.begin()+static_cast<std::ptrdiff_t>(fixture::position+count));fixture::position+=count;}
        // Hold the final captured position for inspection after the suite
        // fixture has supplied its real trailing silence.
        if(block.empty()&&fixture::suite_capture) {
            std::this_thread::sleep_for(2ms);continue;
        }
        if(block.empty())block.resize(400);
        if(!consume(block))break;
        // Feed 50 ms blocks at 10x for the signed test, including silence.
        // Accelerating the trailing silence to 25x can evict the last
        // message samples before the browser reaches the line delimiter.
        // The waterfall test checks live capture, including the bounded
        // monitor queue. Pace its short excerpt at the microphone rate.
        if(reference_samples)continue;
        if(loopback||fixture::suite_capture)std::this_thread::sleep_for(std::chrono::duration<double>(double(block.size())/rate));
        else std::this_thread::sleep_for(fixture::signed_modes?5ms:fixture::accelerated?20ms:2ms);
    }
    --fixture::inputs;
}
void playback(std::uint32_t rate,const std::string&,const PlaybackCallback& source,std::stop_token stop,StreamFormatCallback format,ChannelMode channels) {
    ++fixture::playback_starts;
    fixture::playback_had_input=fixture::inputs.load()>0;
    fixture::channels=channels;
    ++fixture::outputs;if(fixture::inputs)fixture::overlap=true;
    const bool local_key=fixture::interactive;
    const bool loopback=fixture::suite_loopback==1;
    std::vector<float> rendered;
    if(loopback) {
        std::lock_guard lock(fixture::mutex);
        fixture::loopback_position=0;
        fixture::loopback_audio.clear();
    }
    if(format)format({rate,rate,3900,4096});std::vector<float> block(fixture::suite_fast?400:local_key?fixture::sidetone_frames.load():137);
    while(!stop.stop_requested()) {
        if(fixture::suite_pause) {
            fixture::suite_blocked=true;
            while(fixture::suite_pause&&!stop.stop_requested())std::this_thread::sleep_for(1ms);
            fixture::suite_blocked=false;
            if(stop.stop_requested())break;
        }
        if(local_key&&fixture::pause_sidetone) {
            fixture::sidetone_paused=true;
            while(fixture::pause_sidetone&&!stop.stop_requested())std::this_thread::sleep_for(1ms);
            fixture::sidetone_paused=false;
        }
        const auto n=source(block);if(!n)break;
        if(fixture::timestamp_playback) {
            std::int64_t empty=0;
            const auto now=std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            fixture::first_playback_us.compare_exchange_strong(empty,now);
        }
        if(loopback)rendered.insert(rendered.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(n));
        {std::lock_guard lock(fixture::mutex);fixture::output.insert(fixture::output.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(n));}
        if(fixture::fail_after_block.exchange(false)) {
            --fixture::outputs;
            throw std::runtime_error("Fixture playback failure");
        }
        if(fixture::pause_after_block.exchange(false))fixture::suite_pause=true;
        if(fixture::suite_fast)continue;
        if(local_key)std::this_thread::sleep_for(5ms);
        else if(!fixture::accelerated)std::this_thread::sleep_for(1ms);
    }
    if(loopback) {
        std::lock_guard lock(fixture::mutex);
        fixture::loopback_audio=std::move(rendered);
    }
    --fixture::outputs;
}
void capture(std::uint32_t rate,const std::string& device,const CaptureCallback& consume,std::stop_token stop,StreamFormatCallback format,Options options) {
    validate_options(options);
    fixture::input_channels=options.capture_channels;
    fixture::gain=options.transmit_gain;fixture::exclusive=options.exclusive;
    {std::lock_guard lock(fixture::mutex);fixture::device=fixture::capture_device=device;}
    capture(rate,device,consume,stop,std::move(format));
}
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& source,std::stop_token stop,StreamFormatCallback format,ChannelMode channels,Options options) {
    validate_options(options);
    fixture::interactive=options.interactive_playback;
    fixture::gain=options.transmit_gain;fixture::exclusive=options.exclusive;
    {std::lock_guard lock(fixture::mutex);fixture::device=fixture::playback_device=device;}
    try {playback(rate,device,source,stop,std::move(format),channels);}
    catch(...) {fixture::interactive=false;throw;}
    fixture::interactive=false;
}
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& source,
              std::stop_token stop,StreamFormatCallback format,double gain,ChannelMode channels) {
    Options options;options.transmit_gain=gain;
    playback(rate,device,source,stop,std::move(format),channels,options);
}
}
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
// Locate the small outlined verification check in the actual painted bitmap.
// A full blue text glyph can occur anywhere, so require the square border
// and the check's interior stroke as well.
std::optional<std::pair<unsigned,unsigned>> checkmark_at(const datapump::gui::BitmapImage& image) {
    const auto& pixels=image.pixels();
    const auto pixel=[&](unsigned x,unsigned y) {return pixels.data()+3*(y*image.width()+x);};
    const auto white=[&](unsigned x,unsigned y) {
        const auto* p=pixel(x,y);return p[0]==255&&p[1]==255&&p[2]==255;
    };
    for(unsigned y=9;y+22<=image.height();++y)for(unsigned x=0;x+22<=image.width();++x) {
        if(!white(x,y)||!white(x+21,y)||!white(x,y+21)||!white(x+21,y+21))continue;
        const auto* center=pixel(x+9,y+15);
        if(center[0]>20||center[1]<65||center[2]<110||center[2]<=center[1])continue;
        bool border=true;
        for(unsigned i=1;i<21&&border;++i)
            border=white(x+i,y)&&white(x+i,y+21)&&white(x,y+i)&&white(x+21,y+i);
        if(border)return std::pair{x+9,y+15};
    }
    return {};
}
struct TemporaryKeys {
    std::filesystem::path path=std::filesystem::temp_directory_path()/
        ("datapump-legacy-live-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TemporaryKeys() {check(std::filesystem::create_directory(path),"Could not create temporary key directory");}
    ~TemporaryKeys() {std::error_code ignored;std::filesystem::remove_all(path,ignored);}
};
std::vector<float> waveform(datapump::legacy::Config config,const std::string& text) {
    datapump::legacy::Transmitter tx(config,text);
    std::vector<float> result,block(400);
    while(const auto n=tx.read(block))result.insert(result.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(n));
    return result;
}
std::string recover_frame(const std::vector<float>& pcm,datapump::legacy::Config config,
                          std::string_view plaintext,std::string_view label) {
    std::string decoded;
    datapump::legacy::Receiver rx(config,[&](std::string_view text){decoded+=text;});
    for(std::size_t at=0;at<pcm.size();at+=400)
        rx.push(std::span(pcm).subspan(at,std::min<std::size_t>(400,pcm.size()-at)));
    const auto begin=decoded.find("DPF1.");
    check(begin!=std::string::npos,"Transmitted audio did not decode to a protected frame");
    const auto first=decoded.find(label,begin);
    check(decoded.substr(0,begin).find(plaintext)!=std::string::npos&&first!=decoded.npos&&
          decoded.find(label,first+label.size())!=decoded.npos,"Conventional RX lost the plaintext or periodic labels");
    const auto end=decoded.find('\n',begin);
    check(end!=std::string::npos,"Transmitted protected frame lacks its delimiter");
    return datapump::legacy::auth::recover(std::string_view(decoded).substr(begin,end-begin));
}
void replace_input(std::vector<float> pcm) {
    std::lock_guard lock(fixture::mutex);
    fixture::input=std::move(pcm);fixture::position=0;
}
std::vector<float> recorded_output() {
    std::lock_guard lock(fixture::mutex);return fixture::output;
}
void clear_output() {
    std::lock_guard lock(fixture::mutex);fixture::output.clear();
}
template<class F> void until(datapump::gui::legacy_ui::Controller& controller,const char* stage,F done,
                            std::chrono::seconds timeout=10s) {
    const auto deadline=std::chrono::steady_clock::now()+timeout;
    while(!done()) {
        controller.poll();
        if(std::chrono::steady_clock::now()>deadline) {
            std::lock_guard lock(fixture::mutex);
            std::ostringstream message;
            message<<"Legacy GUI live test timeout while "<<stage
                   <<"; input="<<fixture::position<<'/'<<fixture::input.size()
                   <<"; output="<<fixture::output.size()
                   <<"; capture starts="<<fixture::capture_starts.load()
                   <<"; active capture="<<fixture::inputs.load()
                   <<"; active playback="<<fixture::outputs.load()
                   <<"; button="<<controller.command_label()
                   <<"; status="<<controller.field(datapump::gui::ui::Field::legacy_status).text
                   <<"; scan="<<controller.field(datapump::gui::ui::Field::legacy_time_scan_status).text
                   <<"; keys="<<controller.field(datapump::gui::ui::Field::legacy_key_notice).text
                   <<"; monitor="<<controller.bitmap_caption();
            throw std::runtime_error(message.str());
        }
        std::this_thread::sleep_for(2ms);
    }
    controller.poll();
}
std::vector<float> distress_audio() {
    // Input-only fixture. No transmit path, Morse text or carrier hint
    // reaches the receiver. Key one continuous prosign over a weaker tone.
    constexpr unsigned rate=8000,hz=700,unit=480;
    std::vector<float> pcm(3*rate);
    for(std::size_t i=0;i<pcm.size();++i)
        pcm[i]=float(.02*std::sin(2*std::numbers::pi*2310*i/rate));
    std::size_t at=3200;
    for(char mark:std::string_view("...---...")) {
        const auto end=at+(mark=='.'?unit:3*unit);
        for(;at<end;++at)pcm[at]+=float(.27*std::sin(2*std::numbers::pi*hz*at/rate));
        at+=unit;
    }
    return pcm;
}
void practice_during_distress_replay(datapump::gui::legacy_ui::Controller& rx) {
    using namespace datapump::gui;
    using F=ui::Field;using C=ui::Command;
    // Exercise the same controller and live capture that produced the SOS.
    // The practice output is a mock speaker and is never sent to a radio.
    const auto starts=fixture::capture_starts.load();
    rx.console_page(false);rx.practice_page(true);
    rx.set_devices({{"speakers","Practice speakers"}});
    rx.select(F::legacy_practice_device,"speakers");
    rx.select(F::legacy_practice_wpm,"20");
    clear_output();
    rx.toggle(F::legacy_practice_audio,true);
    until(rx,"opening practice output during SOS replay",[&] {
        return fixture::outputs==1&&recorded_output().size()>=160;
    });
    // Three quick clicks queue three full dashes. Wait for their audible
    // output and additional silence before starting a fresh straight key.
    for(int i=0;i<3;++i)rx.activate(C::legacy_practice_dash);
    until(rx,"draining queued practice dashes",[]{return recorded_output().size()>=8000;});
    const auto queued=recorded_output();
    auto audible=[](float sample) {return std::abs(sample)>.04f;};
    unsigned runs=0;
    bool sounding=false;
    for(std::size_t i=0;i+40<=queued.size();i+=40) {
        const bool tone=std::ranges::any_of(std::span(queued).subspan(i,40),audible);
        if(tone&&!sounding)++runs;
        sounding=tone;
    }
    check(runs==3&&std::ranges::none_of(std::span(queued).last(800),audible),
          "Queued dashes were erased or did not finish before the new key");
    const auto down=recorded_output().size();
    rx.practice_key({ui::Key::down},true,false);
    until(rx,"recording the fresh straight key",[&] {return recorded_output().size()>=down+1000;});
    const auto held=recorded_output();
    check(std::ranges::any_of(std::span(held).subspan(down,640),audible),
          "Fresh practice key waited behind completed dashes");
    const auto up=recorded_output().size();
    rx.practice_key({ui::Key::down},false,false);
    until(rx,"recording straight key release",[&] {return recorded_output().size()>=up+800;});
    const auto released=recorded_output();
    check(std::ranges::none_of(std::span(released).subspan(up+160),audible),
          "Straight key release continued beyond 20 ms of mock output");
    check(rx.sos_alert()&&rx.replaying()&&fixture::inputs==1&&fixture::capture_starts==starts,
          "Practice disrupted the received SOS or capture");
    rx.practice_page(false);rx.console_page(true);
}

void morse_sos_history(bool detached) {
    using namespace datapump;using namespace gui;using F=ui::Field;using C=ui::Command;
    constexpr unsigned rate=8000,hz=700;
    auto pcm=distress_audio();
    constexpr unsigned width=530,height=320;
    legacy_ui::Controller rx([&]{return !detached;});
    rx.selected(true);
    check(rx.field(F::legacy_sos_notifications).checked&&!rx.field(F::legacy_sos_search).checked&&
          !rx.sos_alert(),"Alerts must start armed independently of historical search");
    rx.activate(C::legacy_block_unsigned);
    const auto opens=fixture::capture_starts.load();
    if(detached) {
        // An armed search continues when another modem owns the device.
        rx.toggle(F::legacy_sos_search,true);
        rx.activate(C::legacy_monitor);rx.selected(false);
        const auto observe=rx.observer();
        observe({},rate);
        rx.bitmap(10,true);
        for(std::size_t pos=0;pos<pcm.size();pos+=2048) {
            const auto block=std::span(pcm).subspan(pos,std::min<std::size_t>(2048,pcm.size()-pos));
            observe(block,rate);
            // Wait for each block on the actual display clock to avoid
            // overflowing the bounded real-time input queue.
            until(rx,"feeding detached Morse capture",[&] {
                return rx.field(F::legacy_history_scroll).scroll.maximum>=int((pos+block.size())/256)-2;
            });
        }
    } else {
        // Hold the microphone open after delivering all audio. No extra
        // samples are available to kick off retrospective decoding.
        fixture::suite_capture=true;
        replace_input(std::move(pcm));
        until(rx,"capturing off-channel Morse with default notifications",[&] {
            std::lock_guard lock(fixture::mutex);
            return fixture::position==fixture::input.size();
        });
    }
    const auto& chat=rx.field(F::legacy_transcript);
    until(rx,"finding untuned SOS through Block Unsigned",[&] {
        return std::ranges::any_of(chat.spans,&ui::TextSpan::sos);
    });
    const auto span=std::ranges::find(chat.spans,true,&ui::TextSpan::sos);
    const auto words=chat.text.find("SOS +");
    check(rx.sos_alert()&&rx.replaying()&&rx.field(F::legacy_sos_search).checked==detached&&
          chat.text.find("ms",words)<span->end,"A received call did not trigger a dated alert and automatic replay");
    check(span->key.empty()&&!span->transmitted&&words!=chat.text.npos&&words>=span->begin&&
          chat.text.find("dB",words)<span->end&&!rx.enabled(C::legacy_find_verified)&&
          rx.field(F::legacy_profile).selected=="bpsk31"&&rx.field(F::legacy_carrier).text=="1500"&&
          fixture::capture_starts==opens+(detached?0:1)&&!fixture::outputs,
          "SOS lost its SNR, claimed verification, retuned, or changed capture ownership");
    rx.text_hover(words,chat.text_cursor_end_revision+1);
    check(rx.field(F::legacy_hovered_key).text.empty(),"Stale transcript hover selected SOS");
    if(detached) {
        rx.seek_history(0);
        check(!rx.replaying(),"Scrolling to live did not cancel automatic distress replay");
        rx.bitmap(height,true);
        const auto revision=rx.bitmap_revision();
        constexpr unsigned x=unsigned(hz*(width-1)/4000.);
        unsigned top=9;
        for(;top<height;++top) {
            rx.pointer(x,top,width,height,false,revision);
            if(rx.field(F::legacy_hovered_key).text=="SOS")break;
        }
        check(top+40<height&&!rx.enabled(C::legacy_quarantine_key),"Detached SOS label did not hover safely");
        // The SNR follows the three glyphs on the same strip.
        rx.pointer(x,top+40,width,height,true,revision);
        check(rx.replaying()&&rx.field(F::legacy_profile).selected=="bpsk31"&&
              rx.field(F::legacy_carrier).text=="1500","Clicking SOS SNR failed to replay without tuning");
        rx.seek_history(0);
        rx.pointer(x,top+5,width,height,true,revision);
        check(rx.field(F::legacy_profile).selected=="morse"&&
              std::abs(std::stod(rx.field(F::legacy_carrier).text)-hz)<10,
              "Clicking the SOS body failed to tune the originating Morse signal");
        rx.selected(true);
    } else {
        practice_during_distress_replay(rx);
        rx.activate(C::legacy_live);
        check(!rx.replaying(),"Live did not cancel automatic distress replay");
        rx.text_hover(words,chat.text_cursor_end_revision);
        check(rx.field(F::legacy_hovered_key).text=="SOS"&&!rx.enabled(C::legacy_quarantine_key),
              "SOS transcript hover did not clear the quarantine target");
        rx.activate(C::legacy_read_labels);
        const auto& labels=rx.field(F::legacy_labels);
        const auto entry=std::ranges::find(labels.spans,true,&ui::TextSpan::sos);
        check(entry!=labels.spans.end()&&entry->key.empty()&&
              labels.text.find("SOS +",entry->begin)<entry->end&&labels.text.find("dB",entry->begin)<entry->end,
              "Read labels lost the unverified SOS or the sign of its SNR");
        rx.text_hover(entry->begin,labels.text_cursor_end_revision,F::legacy_labels);
        check(rx.field(F::legacy_hovered_key).text=="SOS"&&!rx.enabled(C::legacy_quarantine_key),
              "Reading a possible SOS enabled key quarantine");
        rx.toggle(F::legacy_sos_search,true);
        rx.toggle(F::legacy_sos_notifications,false);
        check(rx.sos_alert(),"Changing notification settings erased a received alert");
    }
    rx.activate(C::legacy_clear_received);
    check(rx.field(F::legacy_hovered_key).text.empty()&&chat.text.empty()&&!rx.sos_alert()&&!rx.replaying()&&
          rx.field(F::legacy_sos_search).checked,"Clear received retained SOS or disabled future searches");
    rx.close();
    until(rx,"closing Morse SOS receiver",[&]{return rx.ready_to_close();});
    fixture::suite_capture=false;
}
void background_distress() {
    using namespace datapump;using namespace gui;using F=ui::Field;using C=ui::Command;
    const auto opens=fixture::capture_starts.load();
    legacy_ui::Controller rx([]{return false;});
    auto observe=rx.observer();
    const auto pcm=distress_audio();
    observe({},8000);
    rx.bitmap(10,true);
    for(std::size_t at=0;at<pcm.size();at+=2048) {
        const auto part=std::span(pcm).subspan(at,std::min<std::size_t>(2048,pcm.size()-at));
        observe(part,8000);
        until(rx,"watching another modem's input",[&] {
            return rx.field(F::legacy_history_scroll).scroll.maximum>=int((at+part.size())/256)-2;
        });
    }
    until(rx,"notifying with no Legacy window",[&]{return rx.sos_alert();});
    check(!rx.replaying()&&!rx.monitor_open()&&fixture::capture_starts==opens,
          "Background SOS opened a device or ran a hidden replay");
    rx.selected(true);rx.console_page(false);rx.poll();
    check(rx.sos_alert()&&!rx.replaying(),"A hidden Legacy tab consumed the replay");
    rx.console_page(true);rx.poll();
    check(rx.sos_alert()&&rx.replaying(),"Opening Legacy lost the pending SOS replay");
    rx.activate(C::legacy_clear_received);
    check(!rx.sos_alert()&&!rx.replaying(),"Clearing the background call left a status or replay");
    rx.close();until(rx,"closing background monitor",[&]{return rx.ready_to_close();});
}
void satellite_navigation() {
    using namespace datapump;using namespace gui;
    using F=ui::Field;using C=ui::Command;using P=ui::Page;
    const auto playbacks=fixture::playback_starts.load();
    const auto captures=fixture::capture_starts.load();
    // Never enumerate or tune a host radio. Even a mistaken attempt to
    // control the disconnected station lands on the in-memory transport.
    std::atomic<unsigned> discoveries{},mixers{};
    auto radio=std::make_shared<satellite::fixture::FakeRadio>();
    matrix_ui::SatelliteHardware station;
    station.monitor=std::make_shared<satellite::Monitor>([radio]{
        return std::make_unique<satellite::fixture::LocalRadio>(radio);
    });
    station.discover=[&](std::string_view,std::string_view){
        ++discoveries;
        return matrix_ui::Ic7100Usb{.error="Fixture USB is disconnected"};
    };
    station.playback=[&](const matrix_ui::Ic7100Usb&){
        ++mixers;
        return matrix_ui::Ic7100Playback{.description="Fixture USB mixer"};
    };
    Application app({.simulation=true},std::move(station));
    const auto wait=[&](auto done,const char* why) {
        const auto deadline=std::chrono::steady_clock::now()+5s;
        do {
            app.tick();
            if(done())return;
            check(std::chrono::steady_clock::now()<deadline,why);
            std::this_thread::sleep_for(5ms);
        } while(true);
    };
    app.select(F::fast_mode,"legacy");
    check(app.page()==P::console&&app.page_visible(P::legacy_satellite)&&!app.page_visible(P::matrix_satellite),
          "Legacy needs its own Satellite tab");
    const auto field_control=[&](P page,F field)->const ui::Control& {
        const auto& screen=ui::console_screen();
        const auto item=std::ranges::find_if(screen,[&](const auto& c){return c.page==page&&c.field==field;});
        check(item!=screen.end()&&app.control(*item).visible,"Missing Legacy satellite control");
        return *item;
    };
    const auto target=[](int norad) {
        const auto modes=satellite::catalog();
        const auto mode=std::ranges::find(modes,norad,&satellite::Mode::norad);
        check(mode!=modes.end(),"Missing Legacy satellite preset target");
        return std::to_string(mode-modes.begin());
    };
    // Browsing the frequency list only prepares the tracker. The Satellite
    // page starts passive tracking and must not fall back to the microphone.
    app.navigate(P::legacy_radio);
    app.select(field_control(P::legacy_radio,F::legacy_frequency_group),"FT8");
    const auto& rows=app.field(F::legacy_frequencies).records;
    const auto rs44=std::ranges::find_if(rows,[](const auto& row) {
        return !row.cells.empty()&&row.cells.front().text.find("RS-44")!=std::string::npos;
    });
    check(rs44!=rows.end(),"FT8 frequency list has no RS-44 search preset");
    app.select(field_control(P::legacy_radio,F::legacy_frequencies),rs44->id);
    check(!discoveries&&app.page()==P::legacy_radio&&app.field(F::legacy_dial).text=="435612000"&&
          app.field(F::legacy_profile).selected=="ft8"&&app.field(F::legacy_sideband).selected=="USB"&&
          app.field(F::legacy_carrier).text=="1500","RS-44 preset lost the nominal USB dial or first tone");
    app.navigate(P::legacy_satellite);
    app.start();
    wait([&]{return discoveries.load()>0;},"Opening Satellite did not start USB discovery");
    check(app.page()==P::legacy_satellite&&app.field(F::legacy_sat_operation).selected=="ft8"&&
          app.field(F::legacy_sat_target).selected==target(44909),"FT8 preset did not prepare RS-44 tracking");
    const auto sat=[&](F field)->const ui::Control& {return field_control(P::legacy_satellite,field);};
    check(!app.field(F::legacy_sat_detail).visible&&app.field(F::legacy_sat_list).visible,
          "Setup displaced the operational satellite list");
    check(!app.field(F::legacy_sat_passes).visible&&
          app.command_label(C::legacy_sat_satellites)=="[Satellites]",
          "Legacy Satellite did not start on Satellites");
    const auto& gpu=field_control(P::console,F::legacy_ft_gpu);
    app.toggle(gpu,true);
    check(app.field(F::legacy_ft_gpu).checked,"Legacy Satellite cannot request GPU FT searches");
    app.toggle(gpu,false);
    app.activate(C::legacy_sat_full_map);
    const auto overlay=app.overlay();
    check(bool(overlay),"Legacy full map did not open");
    const auto overlay_control=[&](F field)->const ui::Control& {
        const auto it=std::ranges::find(overlay->controls,field,&ui::Control::field);
        check(it!=overlay->controls.end(),"Legacy full map lacks globe controls");return *it;
    };
    const auto map=std::ranges::find(overlay->controls,ui::Bitmap::legacy_sat_map,&ui::Control::bitmap);
    check(map!=overlay->controls.end()&&!app.bitmap(*map).pannable,"Legacy full map did not start flat");
    app.select(overlay_control(F::legacy_sat_projection),"globe");
    check(app.field(F::legacy_sat_projection).selected=="globe"&&app.bitmap(*map).pannable&&
          app.field(F::legacy_sat_rotation).enabled,
          "Legacy full map did not enable globe controls");
    const auto globe_revision=app.bitmap(*map).revision;
    app.bitmap_pointer(*map,400,220,802,441,false,globe_revision,false,true);
    app.bitmap_pointer(*map,480,240,802,441,true,globe_revision,false,true);
    check(app.bitmap(*map).revision>globe_revision,"Legacy full map globe did not rotate");
    const auto& timeline=overlay_control(F::legacy_sat_history);
    const auto radio_status=app.field(F::legacy_sat_status).text;
    app.scroll(timeline,86400,false);
    check(app.bitmap(*map).caption.starts_with("Preview")&&app.field(timeline.field).scroll.position==86400&&
          app.field(F::legacy_sat_status).text==radio_status,"Legacy preview changed the station or missed the next day");
    app.select(overlay_control(F::legacy_sat_projection),"flat");
    check(!app.bitmap(*map).pannable&&app.overlay()==overlay,"Legacy full map failed to switch back to flat");
    check(app.overlay_key({ui::Key::escape})&&!app.overlay()&&app.page()==P::legacy_satellite,
          "Escape did not return from Legacy full map");
    check(app.field(F::legacy_sat_history).scroll.position==86400,"Legacy map lost its cursor on return");
    app.scroll(sat(F::legacy_sat_history),0,false);
    check(app.field(F::legacy_sat_history).scroll.position==0,"inline Legacy map did not resume tracking");
    check(app.field(F::legacy_ft_slot).enabled&&app.field(F::legacy_ft_slot).selected=="any",
          "FT8 satellite preset needs a next-available UTC slot by default");
    app.select(sat(F::legacy_ft_slot),"even");
    app.select(sat(F::legacy_ft_slot),"invalid");
    check(app.field(F::legacy_ft_slot).selected=="even"&&
          app.field(F::legacy_duration).text.find("Z even")!=std::string::npos,
          "FT8 parity preview failed or accepted an unknown value");
    const auto initial_target=app.field(F::legacy_sat_target).selected;
    const auto initial_operation=app.field(F::legacy_sat_operation).selected;
    app.dispatch(C::legacy_sat_passes);
    app.dispatch(C::legacy_sat_passes); // Selecting the active sub-tab is idempotent.
    check(!app.field(F::legacy_sat_list).visible&&app.field(F::legacy_sat_passes).visible&&
          !app.field(F::legacy_sat_detail).visible&&app.command_label(C::legacy_sat_passes)=="[Passes]",
          "Passes did not replace the satellite list");
    wait([&]{
        return std::ranges::any_of(app.field(F::legacy_sat_passes).records,[](const auto& row) {
            return row.id.starts_with("pass-");
        });
    },"Legacy Satellite did not forecast any passes");
    const auto& passes=app.field(F::legacy_sat_passes).records;
    // The first window may already be underway or past its peak.
    const auto pass=std::find_if(passes.rbegin(),passes.rend(),[](const auto& row){return row.id.starts_with("pass-");});
    const auto pass_id=pass->id; // Polling may replace the records.
    app.select(sat(F::legacy_sat_passes),pass_id);
    check(app.field(F::legacy_sat_history).scroll.position>0&&
          app.field(F::legacy_sat_target).selected==initial_target&&
          app.field(F::legacy_sat_operation).selected==initial_operation&&
          app.command_label(C::legacy_sat_listen)=="Stop tracking"&&
          !app.enabled(C::legacy_transmit),
          "Forecast selection did not preview independently of live tracking");
    app.dispatch(C::legacy_sat_satellites);
    check(app.field(F::legacy_sat_list).visible&&!app.field(F::legacy_sat_passes).visible&&
          app.command_label(C::legacy_sat_satellites)=="[Satellites]",
          "Satellites did not restore the operational list");
    app.dispatch(C::legacy_sat_setup);
    app.dispatch(C::legacy_sat_setup);
    check(!app.field(F::legacy_sat_list).visible&&sat(F::legacy_sat_status).read_only&&app.field(F::legacy_sat_status).text.find(
              "Fixture USB is disconnected")!=std::string::npos&&sat(F::legacy_sat_detail).read_only&&
          !app.field(F::legacy_sat_detail).text.empty()&&!app.enabled(C::legacy_transmit)&&fixture::capture_starts==captures,
          "Satellite needs a pass and radio readout with transmission disabled while disconnected");
    app.select(sat(F::legacy_sat_target),target(43700));
    check(app.field(F::legacy_sat_qo_monitor).visible&&app.field(F::legacy_sat_qo_monitor).selected=="rx"&&
          app.field(F::legacy_sat_qo_rx_lo).visible&&app.field(F::transceiver_gain).visible,
          "QO-100 Setup did not expose the separate converter chain");
    app.edit(F::legacy_sat_qo_rx_lo,"10050");
    app.edit(F::legacy_sat_qo_tx_lo,"2256");
    app.edit(F::legacy_sat_qo_gain,"10");
    app.edit(F::legacy_sat_latitude,"30.50");
    app.edit(F::legacy_sat_longitude,"-97.80");
    app.select(sat(F::legacy_sat_qo_monitor),"duplex");
    app.dispatch(C::legacy_sat_apply);
    check(app.field(F::legacy_sat_qo_monitor).selected=="duplex"&&
          app.field(F::legacy_sat_qo_rx_lo).text=="10050"&&app.field(F::legacy_sat_qo_tx_lo).text=="2256"&&
          app.field(F::legacy_sat_qo_gain).text=="10"&&!app.enabled(C::legacy_transmit),
          "failed to route GEO converter settings or allowed disconnected TX");
    app.select(sat(F::legacy_sat_operation),"so50-tone");
    check(app.field(F::legacy_sat_target).selected==target(27607)&&
          app.field(F::legacy_sat_operation).selected=="so50-tone"&&!app.enabled(C::legacy_transmit)&&
          !app.field(F::legacy_sat_qo_monitor).visible&&app.field(F::legacy_sat_qo_monitor).selected=="rx",
          "manual SO-50 tone did not pin the target and release GEO ownership");
    app.select(sat(F::legacy_sat_target),"auto");
    check(app.field(F::legacy_sat_operation).selected=="fm","SO-50 timer tone leaked into automatic FM");
    app.select(sat(F::legacy_sat_target),target(101101));
    check(app.field(F::legacy_sat_operation).selected=="fm"&&
          app.field(F::legacy_sat_detail).text.find("Legacy monitor only")!=std::string::npos&&
          !app.enabled(C::legacy_transmit),
          "SO-131 was not presented as receive-only in Legacy");
    app.select(sat(F::legacy_sat_target),"auto");
    check(app.field(F::legacy_sat_target).selected=="auto","Could not switch from a preset to automatic passes");
    app.select(sat(F::legacy_sat_minimum),"20");
    app.select(sat(F::legacy_sat_power),"0.5");
    check(app.field(F::legacy_sat_minimum).selected=="20"&&app.field(F::legacy_sat_power).selected=="0.5",
          "Legacy's elevation or power selector failed to apply");
    app.dispatch(C::legacy_sat_satellites);
    for(auto mode:{"voice","fm","ssb","data","beacon","ft4","ft8"}) {
        app.select(sat(F::legacy_sat_operation),mode);
        check(app.field(F::legacy_sat_operation).selected==mode&&!app.enabled(C::legacy_transmit),
              "A Legacy satellite operation is unavailable or enabled disconnected transmission");
        if(std::string_view(mode)=="ft4"||std::string_view(mode)=="ft8")
            check(app.field(F::legacy_profile).selected==mode,"FT satellite operation did not select the matching decoder");
    }
    const auto jo97=target(43803);
    const auto& satellites=app.field(F::legacy_sat_list).records;
    check(std::ranges::find(satellites,jo97,&ui::Record::id)!=satellites.end(),"Satellite list omits JO-97");
    app.select(sat(F::legacy_sat_list),jo97);
    check(app.field(F::legacy_sat_target).selected==jo97,"Clicking a satellite did not select its target");
    // Templates is a drafting aid. Visiting it from Satellite must leave the
    // current receiver and tracking context alone, and must never key TX.
    app.select(sat(F::legacy_ft_slot),"odd");
    app.edit(F::legacy_text,"DRAFT");
    const auto discoveries_before_templates=discoveries.load();
    const auto captures_before_templates=fixture::capture_starts.load();
    app.navigate(P::legacy_templates);
    check(app.page()==P::legacy_templates&&app.page_visible(P::legacy_templates)&&
          app.field(F::legacy_template_context).text.find("Satellite")!=std::string::npos&&
          app.field(F::legacy_sat_target).selected==jo97&&app.field(F::legacy_sat_operation).selected=="ft8"&&
          !app.enabled(C::legacy_transmit),"Templates lost the Legacy Satellite context or enabled TX");
    check(app.field(F::legacy_text).text=="DRAFT","Opening Templates changed the draft");
    app.edit(F::legacy_callsign,"AB3PI");
    check(app.field(F::legacy_template_grid).text.empty()&&app.field(F::legacy_template_cq).text=="CQ AB3PI EM10",
          "Blank template grid did not follow the applied station");
    app.edit(F::legacy_template_other,"K1ABC");
    app.dispatch(C::legacy_use_cq);
    check(app.field(F::legacy_text).text=="CQ AB3PI EM10","CQ template did not replace the draft");
    app.dispatch(C::legacy_use_73);
    check(app.field(F::legacy_text).text=="K1ABC AB3PI 73","73 template did not replace the draft");
    app.navigate(P::legacy_satellite);
    check(app.page()==P::legacy_satellite&&app.field(F::legacy_sat_target).selected==jo97&&
          app.field(F::legacy_sat_operation).selected=="ft8"&&app.field(F::legacy_ft_slot).selected=="odd"&&
          discoveries==discoveries_before_templates&&fixture::capture_starts==captures_before_templates&&
          fixture::playback_starts==playbacks,"Returning from Templates changed tracking or restarted audio");
    const auto tracking=app.command_label(C::legacy_sat_listen);
    app.dispatch(C::legacy_sat_listen);
    const auto stopped=app.command_label(C::legacy_sat_listen);
    check(!tracking.empty()&&!stopped.empty()&&tracking!=stopped,"Could not stop Legacy satellite tracking");
    app.navigate(P::console);
    check(app.page()==P::console&&app.control(field_control(P::console,F::legacy_profile)).enabled&&
          fixture::playback_starts==playbacks,"Satellite browsing interfered with Legacy Console or started playback");
    app.navigate(P::legacy_satellite);
    check(app.command_label(C::legacy_sat_listen)==stopped,"Reopening Satellite undid an explicit tracking stop");
    app.dispatch(C::legacy_sat_setup);
    app.edit(F::legacy_sat_latitude,"35.25");app.edit(F::legacy_sat_longitude,"-109.5");
    app.dispatch(C::legacy_sat_apply);
    app.edit(F::legacy_sat_latitude,"-");
    check(app.field(F::legacy_sat_latitude).text=="-","Legacy did not accept the new coordinate draft");
    app.select(F::fast_mode,"tunnel");
    check(app.page()==P::tunnel_satellite&&app.field(F::tunnel_latitude).text=="35.25"&&
          app.field(F::tunnel_longitude).text=="-109.5"&&app.field(F::tunnel_callsign).text=="AB3PI",
          "The pending Legacy draft hid the applied station or explicitly edited callsign from Tunnel");
    app.select(F::fast_mode,"fast");
    check(!app.page_visible(P::legacy_satellite),"Legacy Satellite leaked into Fast");
    app.close();
    wait([&]{return app.finished()&&!fixture::inputs;},"Timed out closing the offline satellite fixture");
    std::lock_guard guard(radio->mutex);
    check(!mixers&&radio->commands.empty()&&fixture::playback_starts==playbacks,
          "Disconnected satellite tracking issued a radio command or tried to play audio");
}
void legacy_scan_audio(bool check_calibration=false) {
    using namespace datapump;using namespace gui;
    using F=ui::Field;using C=ui::Command;
    auto radio=std::make_shared<satellite::fixture::FakeRadio>();
    matrix_ui::SatelliteHardware station;
    station.monitor=std::make_shared<satellite::Monitor>([radio]{
        return std::make_unique<satellite::fixture::LocalRadio>(radio);
    });
    const std::string pcm="hw:CARD=VIRTUAL,DEV=0";
    station.discover=[&](auto,auto){return matrix_ui::Ic7100Usb{"/dev/ttyUSB4",pcm,"A","1",{}};};
    station.playback=[](auto const&){return matrix_ui::Ic7100Playback{"Fixture playback",false};};
    const auto origin=std::chrono::steady_clock::now();
    std::atomic<int> seconds=0;
    legacy_ui::Controller ctrl([]{return true;},{},std::move(station),[&]{return origin+std::chrono::seconds(seconds.load());});
    const auto original_freq=radio->frequency, original_mode=radio->mode, original_power=radio->power;
    ctrl.selected(true);ctrl.console_page(false);
    // Make the third entry usable regardless of today's actual passes.
    const auto e=satellite::builtin_elements().at(44909);
    satellite::Orbit orbit(e.line1,e.line2);
    const auto subpoint=orbit.at(std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(),{});
    check(bool(subpoint),"Missing test pass for receiver handoff");
    ctrl.satellite_page(true);
    ctrl.edit(F::legacy_sat_latitude,std::to_string(subpoint->latitude_deg));
    ctrl.edit(F::legacy_sat_longitude,std::to_string(subpoint->longitude_deg));
    ctrl.activate(C::legacy_sat_apply);
    ctrl.satellite_page(false);ctrl.radio_page(true);
    ctrl.select(F::legacy_frequency_group,"FT8");
    const auto& rows=ctrl.field(F::legacy_frequencies).records;
    const auto row_id=[&](std::string_view label) {
        const auto it=std::ranges::find_if(rows,[&](const auto& row){return !row.cells.empty()&&row.cells[0].text==label;});
        check(it!=rows.end(),"Missing terrestrial scan preset");return it->id;
    };
    // Copy IDs before selection updates the displayed records.
    const auto first=row_id("FT8 20 m"),second=row_id("FT8 40 m");
    ctrl.select(F::legacy_frequencies,first);ctrl.activate(C::legacy_scan_add);
    ctrl.select(F::legacy_frequencies,second);ctrl.activate(C::legacy_scan_add);
    check(ctrl.field(F::legacy_scan_list).records.size()==2,"Could not add two scan entries");
    ctrl.select(F::legacy_frequency_group,"FT4 satellite");
    ctrl.select(F::legacy_frequencies,row_id("FT4 RS-44 search"));
    ctrl.activate(C::legacy_scan_add);
    ctrl.edit(F::legacy_text,"UNSENT");
    check(ctrl.field(F::legacy_scan_list).records.size()==3,"Could not add the satellite scan entry");
    const auto playbacks=fixture::playback_starts.load();
    auto dial=[&] {
        std::lock_guard lock(radio->mutex);
        std::uint64_t hz=0,scale=1;
        for(auto b:radio->frequency[0]) {hz+=((b>>4)*10+(b&15))*scale;scale*=100;}
        return hz;
    };
    ctrl.activate(C::legacy_scan_start);
    until(ctrl,"tuning first receive-only scan entry",[&]{
        std::lock_guard lock(fixture::mutex);
        return dial()==14074000&&fixture::inputs==1&&fixture::capture_device==pcm&&
               ctrl.field(F::legacy_scan_status).text.find("Listening")!=std::string::npos;
    });
    check(!ctrl.enabled(C::legacy_transmit)&&!ctrl.field(F::legacy_scan_status).text.empty(),
          "Scan allowed transmission or omitted status");
    seconds=31;
    const auto settle=std::chrono::steady_clock::now()+150ms;
    until(ctrl,"checking scan dwell grace",[&]{return std::chrono::steady_clock::now()>=settle;});
    check(dial()==14074000,"Scan advanced before a full FT8 dwell and grace");
    {std::lock_guard lock(radio->mutex);radio->held_ptt=true;radio->keyed=1;}
    until(ctrl,"observing physical PTT before advancing the scan clock",[&]{
        return ctrl.field(F::legacy_scan_status).text.find("PTT held")!=std::string::npos;
    });
    seconds=40;
    const auto held=std::chrono::steady_clock::now()+250ms;
    until(ctrl,"holding physical PTT during scan",[&]{return std::chrono::steady_clock::now()>=held;});
    check(dial()==14074000,"Scan retuned while physical PTT was held");
    {std::lock_guard lock(radio->mutex);radio->held_ptt=false;radio->keyed=0;}
    until(ctrl,"resuming receive scan after physical PTT",[&]{
        return ctrl.field(F::legacy_scan_status).text.find("Listening")!=std::string::npos;
    });
    seconds=115;
    until(ctrl,"advancing to second receive-only scan entry",[&]{
        return dial()==7074000&&fixture::inputs==1&&ctrl.field(F::legacy_scan_status).text.find("Listening")!=std::string::npos;
    });
    seconds=150;
    until(ctrl,"handing fixed scan to RS-44 downlink",[&]{
        const auto& status=ctrl.field(F::legacy_scan_status).text;
        return std::abs(double(dial())-435610300)<12000&&status.find("RS-44")!=std::string::npos&&
               status.find("Listening")!=std::string::npos&&fixture::inputs==1;
    });
    check(!ctrl.enabled(C::legacy_transmit)&&ctrl.field(F::legacy_text).text=="UNSENT",
          "Satellite scan armed or consumed a draft");
    seconds=170;
    until(ctrl,"returning to terrestrial scan with the same USB interface",[&]{
        return dial()==14074000&&fixture::inputs==1&&ctrl.field(F::legacy_scan_status).text.find("Listening")!=std::string::npos;
    });
    ctrl.radio_page(false);ctrl.console_page(true);
    until(ctrl,"restoring the original radio after leaving scan",[&]{
        std::lock_guard lock(radio->mutex);return radio->frequency==original_freq&&radio->mode==original_mode;
    });
    check(ctrl.field(F::legacy_profile).selected=="ft4"&&ctrl.field(F::legacy_dial).text=="435612000"&&
          ctrl.field(F::legacy_text).text=="UNSENT","Leaving the scan changed the operator configuration");
    // The map owns a separate, receive-only time scan. Advance only the
    // injected dwell clock, leaving the USB and CI-V handovers asynchronous.
    const auto queue_ids=[&] {
        std::vector<std::string> result;
        for(const auto& row:ctrl.field(F::legacy_scan_list).records)result.push_back(row.id);
        return result;
    };
    const auto saved_queue=queue_ids();
    ctrl.console_page(false);ctrl.radio_page(false,true);
    ctrl.select(F::legacy_time_scan_scope,"hf");
    ctrl.select(F::legacy_time_precision,"quick");
    check(ctrl.field(F::legacy_time_scan_scope).selected=="hf"&&
          ctrl.field(F::legacy_time_precision).selected=="quick"&&ctrl.enabled(C::legacy_time_scan),
          "Time scan choices unavailable on World map");
    fixture::suite_capture=true;
    replace_input(std::vector<float>(20*legacy::sample_rate));
    ctrl.activate(C::legacy_time_scan);
    std::array<std::uint64_t,6> expected{2499000,4999000,9999000,14999000,19999000,24999000};
    auto deeper=expected;
    auto listening=[&] {
        std::lock_guard lock(fixture::mutex);
        return fixture::inputs==1&&fixture::capture_device==pcm&&
               ctrl.field(F::legacy_time_scan_status).text.find("Listening")!=std::string::npos;
    };
    for(unsigned i=0;i<expected.size();++i) {
        until(ctrl,"waiting for each distinct time reference",[&]{
            return listening()&&std::ranges::find(expected,dial())!=expected.end();
        });
        const auto current=dial();
        if(i==0)for(auto panel:{C::legacy_map_time,C::legacy_map_frequency,C::legacy_map_reports}) {
            ctrl.activate(panel);
            check(ctrl.scanning()&&ctrl.enabled(C::legacy_time_scan)&&dial()==current&&
                  ctrl.command_label(panel).starts_with("["),
                  "Switching the World map panel interrupted an active time scan");
        }
        const auto found=std::ranges::find(expected,current);
        check(found!=expected.end()&&!ctrl.enabled(C::legacy_transmit)&&
              !ctrl.enabled(C::legacy_sync_clock)&&!ctrl.enabled(C::legacy_scan_start),
              "Time scan reused a dial or enabled a conflicting action");
        *found=0;
        if(!i) {
            // No elapsed dwell, even if the fake PCM source is faster.
            ctrl.poll();
            check(listening()&&dial()==current,"Quick scan left without a half-second dwell");
        }
        seconds+=1;ctrl.poll();
    }
    // Real silence should reach the weaker second look after six brief
    // screens. Advance beyond the former deadline and exhaust another round.
    until(ctrl,"rechecking quiet time references",[&]{
        return listening()&&ctrl.field(F::legacy_time_scan_status).text.starts_with("Retry ")&&
               std::ranges::find(deeper,dial())!=deeper.end();
    });
    const auto retry_dial=dial();
    seconds+=1;ctrl.poll();
    check(listening()&&dial()==retry_dial,"Retry reused the short screening deadline");
    auto last_dial=retry_dial;
    for(unsigned i=0;i<deeper.size();++i) {
        seconds+=250;ctrl.poll();
        until(ctrl,"continuing a quiet scan beyond the first retry",[&] {
            return listening()&&dial()!=last_dial&&ctrl.field(F::legacy_time_scan_status).text.starts_with("Retry ");
        });
        last_dial=dial();
    }
    check(ctrl.scanning()&&last_dial==retry_dial&&!ctrl.enabled(C::legacy_apply_calibration),
          "A silent retry exhausted the search or enabled a calibration");
    ctrl.activate(C::legacy_time_scan);
    const auto restored=[&] {
        std::lock_guard lock(radio->mutex);
        return radio->frequency==original_freq&&radio->mode==original_mode&&
               ctrl.field(F::legacy_time_precision).enabled;
    };
    until(ctrl,"stopping repeated HF time scans",restored);
    check(!ctrl.scanning()&&ctrl.field(F::legacy_time_scan_status).text.starts_with("Stopped"),
          "Stop claimed a completed calibration or left the scan running");
    fixture::suite_capture=false;
    replace_input({});
    if(check_calibration) {
        // Exercise the real monitor, radio handoff and GUI selection with
        // live-paced audio. Only the dwell clock is advanced between dials.
        // The same 1 kHz beat + 20 mHz represents a common sample clock
        // offset on all three RFs. There is no modulated time code.
        std::vector<float> tone(64*legacy::sample_rate);
        for(std::size_t i=0;i<tone.size();++i)
            tone[i]=.15f*std::cos(2*std::numbers::pi*1000.02*i/legacy::sample_rate);
        fixture::suite_capture=true;
        replace_input(tone);
        const auto& references=ctrl.field(F::legacy_frequency_choices).records;
        const auto checked=[&] {
            return std::ranges::count_if(references,[](const auto& row) {
                return row.cells.front().text.starts_with("[x]");
            });
        };
        const auto reference=[&](std::uint64_t rf,std::string_view previous={}) {
            until(ctrl,"collecting a live time-station carrier",[&] {
                return listening()&&dial()==rf-1000&&std::ranges::any_of(references,[&](const auto& row){
                    return row.id!=previous&&row.cells.front().text.find(std::to_string(rf)+" Hz")!=std::string::npos;
                });
            },15s);
        };
        ctrl.activate(C::legacy_time_scan);
        reference(2500000);
        check(references.size()==1&&!checked(),"A single beat was suggested for two oscillators");
        const auto previous=references.front().id;
        ctrl.select(F::legacy_frequency_choices,previous);
        ctrl.activate(C::legacy_time_scan);
        until(ctrl,"stopping during a manually reviewed time reference",restored);
        check(!ctrl.scanning()&&checked()==1&&!ctrl.enabled(C::legacy_apply_calibration),
              "Early Stop lost a deliberate check or made one carrier sufficient");
        // Conditions improve only after the first complete, empty sweep.
        // The unsuccessful round must not need a second Start, and the
        // manual selection from the earlier scan must not count as a vote.
        replace_input(std::vector<float>(3*legacy::sample_rate));
        ctrl.activate(C::legacy_time_scan);
        for(const auto hz:deeper) {
            until(ctrl,"scanning an empty band before recovery",[&]{return listening()&&dial()==hz;});
            seconds+=26;ctrl.poll();
        }
        replace_input(std::move(tone));
        reference(2500000,previous);
        check(ctrl.field(F::legacy_time_scan_status).text.starts_with("Retry ")&&!checked(),
              "No fresh retry after a complete quiet pass");
        const auto& copy=ctrl.field(F::legacy_frequency_snapshot);
        const auto first_text=references.front().cells[0].text+"\n"+references.front().cells[1].text;
        const auto verify_copy=[&](const std::string& expected) {
            auto requests=ctrl.take_services();
            check(requests.size()==1&&requests.front().kind==ui::ServiceKind::clipboard&&
                  requests.front().value==expected,"Copy did not preserve frequency rows as of the click");
            ctrl.complete_service({requests.front().id,false,{},{}});
        };
        ctrl.activate(C::legacy_copy_frequency);
        check(ctrl.scanning()&&!ctrl.enabled(C::legacy_copy_time)&&!copy.visible,
              "Live copy interrupted the scan, enabled an empty time list or froze the view");
        ctrl.toggle(F::legacy_correction_text,true);
        check(copy.visible&&copy.enabled&&copy.text==first_text&&!ctrl.field(F::legacy_frequency_choices).visible,
              "Copy view omitted the current carrier or exposed the live checklist");
        seconds+=46;ctrl.poll();
        reference(5000000);
        verify_copy(first_text);
        ctrl.activate(C::legacy_copy_frequency);
        verify_copy(first_text);
        seconds+=46;ctrl.poll();
        reference(10000000);
        seconds+=46;ctrl.poll();
        until(ctrl,"automatically finishing on three carriers without a date",restored);
        check(ctrl.field(F::legacy_time_scan_status).text.starts_with("Frequency ready · no time cue"),
              "Quick waited for a date after meeting the frequency goal");
        check(copy.text==first_text&&checked()==3&&!ctrl.enabled(C::legacy_apply_calibration),
              "Scan completion rewrote a snapshot, blocked consensus or allowed stale calibration");
        ctrl.toggle(F::legacy_correction_text,false);
        ctrl.toggle(F::legacy_correction_text,true);
        std::string expected;
        for(const auto& row:references)expected+=row.cells[0].text+"\n"+row.cells[1].text+"\n";
        check(copy.text+"\n"==expected,"Copy view did not include all checked frequency rows in order");
        ctrl.toggle(F::legacy_correction_text,false);
        check(!ctrl.scanning()&&references.size()==3&&checked()==3&&
              ctrl.enabled(C::legacy_apply_calibration)&&!ctrl.enabled(C::legacy_reset_calibration)&&
              !ctrl.enabled(C::legacy_sync_clock)&&ctrl.field(F::legacy_time_choices).records.empty(),
              "Quick failed to propose three agreeing carriers, applied them or invented a clock correction");

        // Two offsets from the reported WWV scan and one synthetic
        // compatible 2.5 MHz reading. The 5 MHz dial is quiet.
        const auto wwv=[&](double offset) {
            std::vector<float> samples(15*legacy::sample_rate);
            for(std::size_t i=0;i<samples.size();++i)
                samples[i]=.15f*std::cos(2*std::numbers::pi*(1000.+offset)*i/legacy::sample_rate);
            replace_input(std::move(samples));
        };
        ctrl.activate(C::legacy_clear_received);
        wwv(-.3000);
        ctrl.activate(C::legacy_time_scan);
        reference(2500000);
        replace_input(std::vector<float>(3*legacy::sample_rate));
        seconds+=26;ctrl.poll();
        until(ctrl,"screening a quiet 5 MHz dial",[&] {return listening()&&dial()==4999000;});
        ++seconds;
        until(ctrl,"moving past 5 MHz",[&] {return !listening()||dial()!=4999000;});
        wwv(-1.2656);
        reference(10000000);
        wwv(-1.7928);
        seconds+=26;ctrl.poll();
        reference(15000000);
        check(!checked()&&!ctrl.enabled(C::legacy_apply_calibration),"Coarse fit ended the scan early");
        seconds+=120;ctrl.poll();
        check(ctrl.scanning(),"A timed-out partial RF estimate bypassed automatic cross-checks");
        ctrl.activate(C::legacy_time_scan);
        until(ctrl,"restoring the radio before RF-only review",restored);
        check(references.size()==3&&checked()==3&&ctrl.enabled(C::legacy_apply_calibration)&&
              ctrl.command_label(C::legacy_apply_calibration)=="Apply RF only"&&
              ctrl.field(F::legacy_time_scan_status).text.starts_with("Stopped · RF only")&&
              ctrl.field(F::legacy_frequency_review).text.starts_with("No calibration applied")&&
              !ctrl.enabled(C::legacy_reset_calibration),"RF-only suggestion missing or applied without review");
        ctrl.activate(C::legacy_apply_calibration);
        const auto correction=ctrl.receiver_correction("A");
        check(correction.shift_ppm>.10&&correction.shift_ppm<.14&&correction.sample_ppm==0&&
              ctrl.receiver_correction("B").shift_ppm==0&&ctrl.enabled(C::legacy_reset_calibration)&&
              !ctrl.enabled(C::legacy_sync_clock),"RF-only correction affected timing, audio or another receiver");
        ctrl.activate(C::legacy_reset_calibration);
        check(ctrl.receiver_correction("A").shift_ppm==0,"RF-only correction survived Reset");

        // A Polish regional sweep starts at PCSK225, then DCF77. The two
        // three-second packets establish the minute even with a wrong host
        // date. Supply them only to the newly tuned 8 kHz capture.
        replace_input({});
        ctrl.activate(C::legacy_clear_received);
        ctrl.radio_page(false);ctrl.satellite_page(true);
        ctrl.edit(F::legacy_sat_latitude,"53.017");
        ctrl.edit(F::legacy_sat_longitude,"18.267");
        ctrl.activate(C::legacy_sat_apply);
        ctrl.satellite_page(false);ctrl.radio_page(false,true);
        ctrl.select(F::legacy_time_scan_scope,"regional");
        ctrl.select(F::legacy_time_precision,"quick-time");
        const auto before_pcsk=fixture::capture_starts.load();
        ctrl.activate(C::legacy_time_scan);
        until(ctrl,"opening the PCSK225 capture",[&] {
            return dial()==224000&&fixture::inputs==1&&fixture::capture_starts>before_pcsk;
        });
        replace_input(pcsk_fixture::signal(1000,1.871,std::numbers::pi/5,false,false,false,false,2));
        const auto& clocks=ctrl.field(F::legacy_time_choices).records;
        until(ctrl,"decoding a paced PCSK225 date",[&] {
            return listening()&&dial()==224000&&!clocks.empty()&&
                   clocks.front().cells.front().text.find("PCSK225")!=std::string::npos;
        },12s);
        const auto date_id=clocks.front().id;
        std::vector<float> carrier(20*legacy::sample_rate);
        for(std::size_t i=0;i<carrier.size();++i)
            carrier[i]=.15f*std::cos(2*std::numbers::pi*1000.02*i/legacy::sample_rate);
        replace_input(std::move(carrier));
        seconds+=26;ctrl.poll();
        until(ctrl,"measuring the next USB carrier after one date",[&] {
            return listening()&&dial()==76500&&ctrl.field(F::legacy_time_scan_status).text.find("time needs cross-check")!=std::string::npos;
        });
        reference(77500);
        check(!clocks.empty()&&clocks.front().id==date_id&&!ctrl.enabled(C::legacy_sync_clock)&&
              !ctrl.enabled(C::legacy_transmit),"Frequency work discarded the dated evidence or enabled a write");
        ctrl.activate(C::legacy_time_scan);
        until(ctrl,"restoring the radio after the first calendar",restored);
        fixture::suite_capture=false;
        replace_input({});
    }
    ctrl.activate(C::legacy_time_scan);
    until(ctrl,"restarting a time scan",listening);
    ctrl.radio_page(true);
    until(ctrl,"leaving World map during a time scan",restored);
    check(queue_ids()==saved_queue&&ctrl.field(F::legacy_profile).selected=="ft4"&&
          ctrl.field(F::legacy_dial).text=="435612000"&&ctrl.field(F::legacy_text).text=="UNSENT",
          "Time scan replaced the ordinary scan queue, dial, mode or draft");
    {std::lock_guard lock(radio->mutex);
        check(radio->power==original_power&&!radio->key_entered&&fixture::playback_starts==playbacks&&
              std::ranges::none_of(radio->commands,[](const auto& c){
                  return c==std::vector<std::uint8_t>{0x1c,0,1}||(!c.empty()&&c[0]==0x14);
              }),"Receive-only scan keyed or changed RF power");
    }
    ctrl.close();until(ctrl,"closing receive-only scanner",[&]{return ctrl.ready_to_close();});
}
void satellite_audio() {
    using namespace datapump;using namespace gui;
    using F=ui::Field;using C=ui::Command;
    // Put a virtual observer under RS-44. Neither UTC nor the station
    // used by the operator needs to fall in an actual pass for this test.
    auto e=satellite::builtin_elements().at(44909);
    satellite::Orbit orbit(e.line1,e.line2);
    auto subpoint=orbit.at(std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(),{});
    check(bool(subpoint),"No virtual station");
    auto radio=std::make_shared<satellite::fixture::FakeRadio>();
    const std::string pcm="hw:CARD=VIRTUAL,DEV=0";
    matrix_ui::SatelliteHardware station;
    station.monitor=std::make_shared<satellite::Monitor>([radio]{
        return std::make_unique<satellite::fixture::LocalRadio>(radio);
    });
    station.discover=[&](auto,auto){return matrix_ui::Ic7100Usb{"/dev/ttyUSB4",pcm,"A","1",{}};};
    station.playback=[](auto const&){return matrix_ui::Ic7100Playback{"Test hardware",false};};
    legacy_ui::Controller ctrl([]{return true;},{},std::move(station));
    ctrl.selected(true);ctrl.satellite_page(true);
    ctrl.edit(F::legacy_sat_latitude,std::to_string(subpoint->latitude_deg));
    ctrl.edit(F::legacy_sat_longitude,std::to_string(subpoint->longitude_deg));
    ctrl.activate(C::legacy_sat_apply);
    ctrl.select(F::legacy_sat_target,"0");ctrl.select(F::legacy_sat_operation,"data");
    ctrl.edit(F::legacy_text,"TEST");
    until(ctrl,"acquiring satellite audio",[&]{return fixture::inputs==1&&ctrl.enabled(C::legacy_transmit);});
    check(fixture::exclusive&&!radio->key_entered&&ctrl.field(F::legacy_profile).selected=="morse",
          "Not listening to the attached satellite in CW");
    {std::lock_guard lock(fixture::mutex);check(fixture::capture_device==pcm,"Wrong satellite capture endpoint");}
    const auto count=fixture::capture_starts.load();
    fixture::fail_after_block=true;
    ctrl.transmit();
    until(ctrl,"resuming RX after a failed send",[&]{return fixture::capture_starts>count&&fixture::inputs==1;});
    check(radio->key_entered&&ctrl.field(F::legacy_text).text=="TEST"&&
        ctrl.field(F::legacy_status).text.find("Fixture playback failure")!=std::string::npos,
        "Failed live send lost draft or diagnostic");
    {std::lock_guard lock(radio->mutex);check(!radio->keyed,"Legacy failure left PTT asserted");}
    radio->key_entered=false;
    ctrl.transmit();
    until(ctrl,"sending live CW",[&]{return radio->key_entered&&ctrl.field(F::legacy_text).text.empty()&&fixture::inputs==1;});
    check(!fixture::playback_had_input&&fixture::exclusive,"Legacy satellite operation must stay simplex");
    {std::lock_guard lock(fixture::mutex);check(fixture::playback_device==pcm,"Wrong satellite playback endpoint");}
    {std::lock_guard lock(radio->mutex);check(!radio->keyed,"Legacy CW left PTT asserted");}
    radio->key_entered=false;
    ctrl.select(F::legacy_sat_operation,"ft4");
    ctrl.edit(F::legacy_text,"CQ AB3PI EM10");
    until(ctrl,"listening ahead of an FT4 slot",[&]{
        const auto now=std::chrono::system_clock::now();
        const auto slot=legacy::FtSlot::next(legacy::Mode::ft4,now,std::chrono::steady_clock::now());
        return ctrl.field(F::legacy_profile).selected=="ft4"&&fixture::inputs==1&&
               ctrl.enabled(C::legacy_transmit)&&slot.utc-now>3s;
    });
    const auto listening=fixture::capture_starts.load();
    const auto playbacks=fixture::playback_starts.load();
    ctrl.edit(F::legacy_text,"CQ AB3PI\nEM10");
    ctrl.transmit();
    check(ctrl.command_label()=="Transmit"&&ctrl.field(F::legacy_status).text.find("without line breaks")!=std::string::npos&&
          ctrl.field(F::legacy_text).text=="CQ AB3PI\nEM10"&&fixture::inputs==1&&
          fixture::capture_starts==listening&&!radio->key_entered,"Invalid FT4 reserved a slot or disturbed reception");
    ctrl.edit(F::legacy_text,"CQ AB3PI EM10");
    // Deliberately skip the earliest feasible period. Changing parity must
    // neither retune nor interrupt an in-progress receive segment.
    const auto earliest=legacy::FtSlot::next(legacy::Mode::ft4,std::chrono::system_clock::now(),
                                              std::chrono::steady_clock::now());
    const bool even=legacy::FtSlot::parity(legacy::Mode::ft4,earliest.boundary(legacy::Mode::ft4))==legacy::FtParity::even;
    const std::string wanted=even?"odd":"even";
    ctrl.select(F::legacy_ft_slot,wanted);
    check(ctrl.field(F::legacy_duration).text.find("Z "+wanted+" · 5.04 s")!=std::string::npos,
          "Next FT4 slot preview did not follow the operator");
    ctrl.transmit();
    const auto reserved=ctrl.field(F::legacy_duration).text;
    ctrl.select(F::legacy_ft_slot,"any");
    check(reserved.starts_with("Reserved ")&&reserved.ends_with("Z "+wanted)&&
          !ctrl.field(F::legacy_ft_slot).enabled&&ctrl.field(F::legacy_ft_slot).selected==wanted,
          "Manual FT4 parity lost or changed after reservation");
    const auto observe_until=std::chrono::steady_clock::now()+50ms;
    until(ctrl,"keeping RX until the FT4 handoff",[&]{return std::chrono::steady_clock::now()>=observe_until;});
    check(ctrl.command_label()=="Cancel"&&fixture::inputs==1&&fixture::capture_starts==listening,
          "Waiting for FT4 prematurely discarded live satellite reception");
    ctrl.edit(F::legacy_text,"CQ AB3PI EM11");
    check(ctrl.field(F::legacy_duration).text==reserved,"An edit moved a reserved satellite slot");
    ctrl.activate(C::legacy_transmit);
    ctrl.poll();
    check(ctrl.command_label()=="Transmit"&&ctrl.field(F::legacy_text).text=="CQ AB3PI EM11"&&
          !radio->key_entered&&fixture::playback_starts==playbacks&&fixture::inputs==1&&
          fixture::capture_starts==listening,"Cancelling a queued FT4 send interrupted RX, keyed or lost edits");
    check(ctrl.field(F::legacy_transcript).text.find("Local FT4 playback")==std::string::npos,
          "Cancelled reservation produced a false local playback record");
    clear_output();
    ctrl.transmit();
    const auto committed=ctrl.field(F::legacy_duration).text;
    check(committed.starts_with("Reserved ")&&committed.ends_with("Z "+wanted),
          "Explicitly resubmitted FT4 request lost selected parity");
    until(ctrl,"playing FT4 into the virtual radio and returning to RX",[&]{
        return fixture::inputs==1&&ctrl.field(F::legacy_text).text.empty()&&
               ctrl.field(F::legacy_transcript).text.find("Local FT4 playback · "+committed.substr(9))!=std::string::npos;
    },21s);
    check(radio->key_entered&&fixture::playback_starts==playbacks+1&&!fixture::playback_had_input,
          "One FT4 reservation did not produce exactly one simplex playback");
    until(ctrl,"reporting continuous FT4 uplink correction",[&]{
        return ctrl.field(F::legacy_sat_detail).text.find("TX Doppler · fixed")!=std::string::npos;
    });
    // Inspect the samples delivered by Session to the virtual USB device.
    // Subtract the known GFSK cycles from each second of real audio.
    // Near culmination the approaching-to-receding LSB tone must fall.
    const auto played=recorded_output();
    const auto symbols=legacy::ftx_baseband(legacy::Mode::ft4,"CQ AB3PI EM11");
    check(played.size()==symbols.size(),"Satellite handoff changed FT4 playback length");
    const auto carrier=[&](std::size_t first) {
        double cycles=0;
        for(auto i=first;i<first+legacy::sample_rate;++i) {
            if(played[i]<=0&&played[i+1]>0)++cycles;
            cycles-=std::arg(symbols[i+1]*std::conj(symbols[i]))/(2*std::numbers::pi);
        }
        return cycles;
    };
    check(carrier(800)-carrier(31200)>20,"Satellite audio reached USB without the expected Doppler sweep");
    {std::lock_guard lock(radio->mutex);check(!radio->keyed,"Legacy FT4 left virtual PTT asserted");}
    ctrl.select(F::legacy_sat_operation,"ssb");
    ctrl.edit(F::legacy_text,"CQ");
    check(!ctrl.enabled(C::legacy_transmit)&&!ctrl.field(F::legacy_ft_slot).enabled&&
          ctrl.field(F::legacy_ft_slot).selected=="any","Software PTT or a stale FT slot in microphone mode");
    ctrl.satellite_page(false);
    until(ctrl,"returning capture to Console",[&]{
        std::lock_guard lock(fixture::mutex);return fixture::inputs==1&&fixture::capture_device=="default";
    });
    ctrl.edit(F::legacy_dial,"14074000");
    ctrl.select(F::legacy_sideband,"USB");
    ctrl.select(F::legacy_rig,"usb");
    until(ctrl,"acquiring IC-7100 audio from Console",[&]{
        std::lock_guard lock(fixture::mutex);
        return fixture::inputs==1&&fixture::capture_device==pcm&&ctrl.enabled(C::legacy_transmit);
    });
    ctrl.select(F::legacy_profile,"ft8");
    ctrl.edit(F::legacy_text,"K4YYL AB3PI 73");
    until(ctrl,"preparing Console FT8",[&]{return ctrl.enabled(C::legacy_transmit)&&fixture::inputs==1;});
    const auto before_console=fixture::playback_starts.load();
    ctrl.select(F::legacy_ft_slot,"odd");
    ctrl.transmit();
    check(ctrl.field(F::legacy_duration).text.starts_with("Reserved ")&&
          ctrl.field(F::legacy_duration).text.ends_with("Z odd")&&!ctrl.field(F::legacy_ft_slot).enabled,
          "Direct Console FT8 failed to freeze the chosen period");
    ctrl.activate(C::legacy_transmit);
    check(ctrl.field(F::legacy_text).text=="K4YYL AB3PI 73"&&fixture::playback_starts==before_console,
          "Cancelled Console FT8 reservation played or erased the draft");
    ctrl.edit(F::legacy_dial,"144100000");
    check(!ctrl.enabled(C::legacy_transmit),"RF Shift left a stale dial armed");
    until(ctrl,"following RF Shift in Console",[&]{return ctrl.enabled(C::legacy_transmit)&&
         ctrl.field(F::legacy_rig_status).text.find("144100000")!=std::string::npos;});
    ctrl.satellite_page(true);
    until(ctrl,"handing Console ownership to Satellite",[&]{
        return fixture::inputs==1&&ctrl.field(F::legacy_sat_status).text.find("RS-44")!=std::string::npos;
    });
    ctrl.satellite_page(false);
    until(ctrl,"reacquiring Console dial",[&]{return fixture::inputs==1&&ctrl.enabled(C::legacy_transmit)&&
         ctrl.field(F::legacy_rig_status).text.find("144100000")!=std::string::npos;});
    ctrl.close();until(ctrl,"releasing satellite audio",[&]{return ctrl.ready_to_close();});
}
void shared_station_ownership() {
    using namespace datapump;using namespace gui;using F=ui::Field;using C=ui::Command;
    const auto rig=std::make_shared<satellite::fixture::FakeRadio>();
    matrix_ui::SatelliteHardware station;
    station.monitor=std::make_shared<satellite::Monitor>([rig] {
        return std::make_unique<satellite::fixture::LocalRadio>(rig);
    });
    const std::string pcm="hw:CARD=VIRTUAL,DEV=0";
    bool connected=true;
    unsigned discoveries=0,requests=0;
    station.discover=[&](auto,auto) {
        ++discoveries;
        if(!connected)return matrix_ui::Ic7100Usb{.error="Disconnected fixture"};
        return matrix_ui::Ic7100Usb{"/dev/ttyUSB4",pcm,"A","1",{}};
    };
    station.playback=[](auto const&){return matrix_ui::Ic7100Playback{"Fixture playback",false};};
    const auto monitor=station.monitor;
    legacy_ui::Controller ctrl([&]{++requests;return false;},{},std::move(station));
    ctrl.edit(F::legacy_dial,"14074000");
    ctrl.select(F::legacy_rig,"usb");
    ctrl.open_monitor();
    ctrl.station_role(false,true,false);
    check(ctrl.radio_audio()==std::optional<std::string>(""),"Borrowed USB fell back before confirmation");
    until(ctrl,"lending the fixed dial to another modem",[&]{return ctrl.radio_audio()==pcm;});
    check(ctrl.radio_dial()=="14074000"&&ctrl.radio_mode()=="USB"&&ctrl.operator_audio_tx()&&!requests,
          "Borrowed console opened a second receiver or lost the VFO");
    // The GUI may switch radios without changing the borrower.
    ctrl.suspend();
    check(!ctrl.radio_audio()&&!ctrl.operator_audio_tx(),
          "Suspending the shared console left its radio route available");
    ctrl.resume();
    ctrl.station_role(false,true,false);
    check(ctrl.radio_audio()==std::optional<std::string>(""),
          "Resuming did not reserve the shared console for re-verification");
    until(ctrl,"restoring the shared console after a station switch",[&]{return ctrl.radio_audio()==pcm;});
    check(ctrl.operator_audio_tx()&&requests==0,
          "Resuming the shared console did not restore operator audio without opening a second receiver");
    {std::lock_guard lock(rig->mutex);rig->held_ptt=true;rig->keyed=1;}
    until(ctrl,"holding the operator's VFO",[&]{return ctrl.field(F::legacy_rig_status).text.find("PTT held")!=std::string::npos;});
    check(ctrl.radio_audio()==pcm&&ctrl.operator_audio_tx(),"Physical PTT interrupted operator-keyed Console audio");
    ctrl.edit(F::legacy_dial,"7074000");
    ctrl.poll();
    check(ctrl.radio_audio()==std::optional<std::string>(""),"An edited dial left the previous stream authorized");
    {std::lock_guard lock(rig->mutex);rig->held_ptt=false;rig->keyed=0;}
    until(ctrl,"retuning the borrowed dial",[&]{return ctrl.radio_audio()==pcm;});
    ctrl.select(F::legacy_sideband,"AM");
    until(ctrl,"borrowing a receive-only Console profile",[&]{return ctrl.radio_audio()==pcm;});
    check(!ctrl.operator_audio_tx(),"Console AM authorized data playback");
    connected=false;
    until(ctrl,"withholding lost radio audio",[&]{return ctrl.radio_audio()==std::optional<std::string>("");});
    connected=true;
    ctrl.station_role(true,false,false);
    const auto before=discoveries;
    ctrl.selected(true);ctrl.satellite_page(true);
    ctrl.edit(F::legacy_text,"TEST");
    ctrl.transmit();
    ctrl.poll();
    check(!ctrl.enabled(C::legacy_transmit)&&!ctrl.transmitting()&&!ctrl.enabled(C::legacy_sat_listen)&&
          !ctrl.radio_audio()&&before==discoveries&&!requests&&!rig->key_entered,
          "Matrix observer opened hardware or accepted a Legacy send");
    const auto observe=ctrl.observer();
    ctrl.bitmap(10);
    observe({},8000);observe(std::vector<float>(4096,.1f),8000);
    until(ctrl,"plotting the Matrix observer stream",[&]{return ctrl.field(F::legacy_history_scroll).scroll.maximum>0;});
    observe({},0);
    ctrl.station_role(false,false,false);
    const auto tle=satellite::builtin_elements().at(44909);
    const auto point=satellite::Orbit(tle.line1,tle.line2).at(
        std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(),{});
    check(bool(point),"Missing borrowed radio subpoint");
    ctrl.edit(F::legacy_sat_latitude,std::to_string(point->latitude_deg));
    ctrl.edit(F::legacy_sat_longitude,std::to_string(point->longitude_deg));
    ctrl.activate(C::legacy_sat_apply);
    const auto modes=satellite::catalog();
    const auto index=std::size_t(std::ranges::find(modes,44909,&satellite::Mode::norad)-modes.begin());
    ctrl.select(F::legacy_sat_target,std::to_string(index));
    ctrl.select(F::legacy_sat_operation,"ssb");
    ctrl.selected(false);
    ctrl.station_role(false,false,true);
    until(ctrl,"lending satellite tuning",[&]{return ctrl.radio_audio()==pcm;});
    check(ctrl.radio_mode()=="USB-D"&&ctrl.radio_dial().starts_with("435")&&
          ctrl.field(F::legacy_sat_operation).selected=="ssb"&&ctrl.operator_audio_tx()&&!requests&&!rig->key_entered,
          "Borrowed satellite tuning lost the split, opened audio or keyed");
    {std::lock_guard lock(rig->mutex);
     check(rig->mode[0][1]==1&&rig->mode[1][1]==1,"A borrowed SSB split left the radio in microphone mode");}
    check(!monitor->begin_transmit(index,100),"Borrowed split accepted an automatic send");
    {std::lock_guard lock(rig->mutex);rig->held_ptt=true;rig->keyed=1;}
    until(ctrl,"detecting physical PTT on a borrowed split",[&]{return monitor->physical_ptt();});
    const auto held=[&]{std::lock_guard lock(rig->mutex);return rig->frequency;};
    const auto original=held();
    const auto dwell=std::chrono::steady_clock::now()+500ms;
    until(ctrl,"holding a manually keyed satellite split",[&]{return std::chrono::steady_clock::now()>=dwell;});
    check(held()==original&&ctrl.radio_audio()==pcm&&ctrl.operator_audio_tx()&&!rig->key_entered,
          "Doppler tuning moved the operator's keyed split or lost the audio route");
    {std::lock_guard lock(rig->mutex);rig->held_ptt=false;rig->keyed=0;}
    until(ctrl,"returning the borrowed satellite to RX",[&]{return !monitor->physical_ptt()&&ctrl.radio_audio()==pcm;});
    ctrl.set_satellite_tracking(false);ctrl.poll();
    check(!ctrl.radio_audio()&&!ctrl.operator_audio_tx()&&!ctrl.satellite_tracking()&&!requests,
          "Map only retained the station");
    ctrl.station_role(false,false,false);ctrl.selected(true);ctrl.satellite_page(true);
    ctrl.set_satellite_tracking(true);
    until(ctrl,"restoring Legacy voice routing",[&]{return ctrl.radio_audio()==pcm;});
    check(ctrl.radio_mode()=="USB"&&!ctrl.operator_audio_tx()&&!rig->key_entered,
          "Borrowing the split changed ordinary Legacy voice routing");
    ctrl.close();until(ctrl,"closing borrowed station",[&]{return ctrl.ready_to_close();});
}
void ats_guide() {
    using namespace datapump;using namespace gui;using F=ui::Field;using C=ui::Command;
    fixture::suite_capture=true;
    replace_input({});
    std::atomic<bool> clock_write=false;
    legacy_ui::Controller ctrl([]{return true;},[&](auto,auto,auto){clock_write=true;});
    ctrl.selected(true);ctrl.radio_page(false,true);
    ctrl.set_devices({{"fixture","Simulated line input"}});
    ctrl.select(F::legacy_device,"fixture");
    ctrl.set_developer_mode(true);
    ctrl.select(F::legacy_rig,"ats");
    ctrl.select(F::legacy_time_precision,"quick-time");
    const auto key=ctrl.ats_source();
    const auto label=[&]{return ctrl.command_label(C::legacy_time_scan);};
    const auto& status=ctrl.field(F::legacy_time_scan_status).text;
    const auto& review=ctrl.field(F::legacy_frequency_review).text;
    check(!key.empty()&&label()=="Guide WWV"&&!ctrl.oscillator_access(key,14074000).permits(false,"ic-7100"),
          "ATS started with a narrower RF declaration or no guide");
    ctrl.activate(C::legacy_time_scan);
    const auto start=std::chrono::steady_clock::now();
    for(const auto rf:{5000000u,10000000u,15000000u}) {
        check(label()=="Tuned · listen"&&status.find(std::to_string(rf-1000))!=std::string::npos,
              "Guide failed to request the next manual USB dial");
        fixture::ats_rf=rf;
        ctrl.activate(C::legacy_time_scan);
        check(label()=="Skip dial"&&ctrl.radio_dial()==std::to_string(rf-1000)&&ctrl.radio_mode()=="USB",
              "Guide did not accept the expected manual USB dial");
        until(ctrl,"receiving ATS WWV evidence",[&]{return label()!="Skip dial";},20s);
        if(ctrl.field(F::legacy_time_choices).records.empty()||
           (rf==15000000u&&label()!="Guide WWV"))
            throw std::runtime_error("ATS failed to converge on three clear WWV signals · "+status+" / "+review);
    }
    fixture::ats_rf=0;
    const double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    const auto& clocks=ctrl.field(F::legacy_time_choices).records;
    check(status.find("phase only")!=std::string::npos&&clocks.size()==3&&
          std::ranges::all_of(clocks,[](const auto& row){return row.cells.front().text.starts_with("[x]");})&&
          ctrl.enabled(C::legacy_hold_time)&&!ctrl.enabled(C::legacy_sync_clock)&&
          ctrl.enabled(C::legacy_apply_calibration)&&!ctrl.enabled(C::legacy_reset_calibration)&&
          ctrl.receiver_correction(key).shift_ppm==0&&!ctrl.oscillator_access(key,14074000).permits(false,"ic-7100"),
          "ATS guide lost WWV evidence, applied it automatically or enabled a clock write");
    ctrl.activate(C::legacy_apply_calibration);
    const auto result=ctrl.receiver_correction(key);
    check(std::abs(result.shift_ppm-12.)<.1&&std::abs(result.sample_ppm-30.)<1.&&
          ctrl.oscillator_access(key,14074000).permits(false,"ic-7100")&&
          !ctrl.oscillator_access(key,0).permits(false,"ic-7100")&&
          !ctrl.oscillator_access(key,28074000).permits(false,"ic-7100"),
          "ATS guide missed an injected clock error or misapplied the measured RF span");
    ctrl.activate(C::legacy_reset_calibration);
    check(!ctrl.oscillator_access(key,14074000).permits(false,"ic-7100")&&
          !ctrl.receiver_correction(key).shift_ppm&&!ctrl.receiver_correction(key).sample_ppm,
          "ATS Reset retained a correction or a narrower declaration");
    ctrl.close();until(ctrl,"closing manual ATS capture",[&]{return ctrl.ready_to_close();});
    check(!clock_write&&!fixture::playback_starts,"ATS calibration set the clock or opened playback");
    fixture::suite_capture=false;
    std::cout<<"ATS synthetic WWV · "<<elapsed<<" s · RF "<<result.shift_ppm<<" ppm · ADC "
             <<result.sample_ppm<<" ppm · "<<clocks.size()<<" phase cues\n";
}
void time_radio_profiles() {
    using namespace datapump;using namespace gui;using F=ui::Field;
    const auto radio=std::make_shared<satellite::fixture::FakeRadio>();
    radio->receive_dsp[0x12]=1;
    radio->receive_dsp[0x22]=radio->receive_dsp[0x40]=1;
    radio->receive_dsp[0x41]=radio->receive_dsp[0x48]=1;
    const auto original=radio->receive_dsp;
    matrix_ui::SatelliteHardware station;
    station.monitor=std::make_shared<satellite::Monitor>([radio] {
        return std::make_unique<satellite::fixture::LocalRadio>(radio);
    });
    const std::string pcm="hw:CARD=VIRTUAL,DEV=0";
    station.discover=[&](auto,auto) {return matrix_ui::Ic7100Usb{"/dev/ttyUSB4",pcm,"A","1",{}};};
    station.playback=[](auto const&){return matrix_ui::Ic7100Playback{"Fixture playback",false};};
    legacy_ui::Controller ctrl([]{return false;},{},std::move(station));
    ctrl.selected(true);ctrl.radio_page(true);
    const auto frequencies=legacy::frequencies();
    const auto select_time=[&](std::string_view name) {
        const auto found=std::find_if(frequencies.begin(),frequencies.end(),
            [&](const auto& entry){return entry.group=="Time"&&entry.label==name;});
        check(found!=frequencies.end(),"Missing time preset");
        ctrl.select(F::legacy_time_preset,std::to_string(found-frequencies.begin()+1));
    };
    select_time("WWVB / MSF / JJY 60 kHz");
    ctrl.select(F::legacy_rig,"usb");ctrl.open_monitor();
    ctrl.station_role(false,true,false); // Exercise the shared operator audio route too.
    until(ctrl,"tuning the 60 kHz time receiver",[&]{return ctrl.radio_audio()==pcm;});
    check(ctrl.radio_dial()=="59000"&&ctrl.radio_mode()=="USB"&&!ctrl.operator_audio_tx(),
          "Time preset exposed a TX route or selected the wrong dial");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->mode[0]==satellite::fixture::FakeRadio::Bytes({1,1,1})&&
              radio->receive_dsp[0x12]==3&&radio->receive_dsp[0x22]==0&&
              radio->receive_dsp[0x40]==0&&radio->receive_dsp[0x41]==0&&radio->receive_dsp[0x48]==0,
              "Time USB did not configure slow AGC and preserve modulation");
    }
    select_time("WWV / WWVH 5 MHz");
    until(ctrl,"switching to the AM time receiver",[&] {
        if(ctrl.radio_audio()!=pcm)return false;
        std::lock_guard lock(radio->mutex);
        return radio->mode[0]==satellite::fixture::FakeRadio::Bytes({2,0,1});
    });
    check(ctrl.radio_dial()=="5000000"&&!ctrl.operator_audio_tx(),"AM time route was writable");
    ctrl.select(F::legacy_time_preset,"auto");
    ctrl.edit(F::legacy_dial,"59000");ctrl.select(F::legacy_sideband,"USB");
    until(ctrl,"returning to ordinary Console audio",[&] {
        if(ctrl.radio_audio()!=pcm)return false;
        std::lock_guard lock(radio->mutex);
        // Ordinary USB-D also borrows the noise filters. It must immediately
        // return the AGC speed, and release the remaining filters on close.
        return radio->mode[0]==satellite::fixture::FakeRadio::Bytes({1,1,1})&&
               radio->receive_dsp[0x12]==original.at(0x12);
    });
    check(ctrl.operator_audio_tx(),"Ordinary Console TX permission did not return");
    ctrl.close();until(ctrl,"restoring time receiver settings",[&]{return ctrl.ready_to_close();});
    std::lock_guard lock(radio->mutex);
    check(radio->receive_dsp==original&&!radio->key_entered,"Time receiver failed to restore or keyed");
}
// Real FT decoder, paced sample clock, virtual hardware. Exercise both
// controllers through the public application command and isolate file output.
void gnss_scan() {
    using namespace datapump;using namespace gui;
    using F=ui::Field;using C=ui::Command;using P=ui::Page;
    // This case runs in its own process. Never let a GUI export test
    // replace an operator's file, even when invoked outside CTest.
    TemporaryKeys profile;
#ifdef _WIN32
    check(!_wputenv_s(L"LOCALAPPDATA",profile.path.c_str()),"Could not isolate satellite station");
    check(SetEnvironmentVariableW(L"USERPROFILE",profile.path.c_str())!=0,"Could not isolate GNSS profile");
#else
    check(!setenv("HOME",profile.path.c_str(),1)&&!setenv("XDG_DATA_HOME",profile.path.c_str(),1),
          "Could not isolate GNSS test home");
#endif
    const auto path=profile.path/"GNSS-community";
    auto read=[&] {
        std::ifstream input(path,std::ios::binary);
        std::string line;
        std::getline(input,line);
        return line;
    };
    const std::array<std::string_view,6> calls{
        "CQ K1ABC EM10","CQ W1XYZ EM11","CQ K7XYZ EM20",
        "CQ W2ABC EM21","CQ N4XYZ EM10","CQ K5ABC EM11"};
    for(unsigned i=0;i<3;++i) {
        fixture::ft_cal_ft4_frames[i]=legacy::ftx_baseband(legacy::Mode::ft4,calls[i]);
        fixture::ft_other_slot[i]=legacy::ftx_baseband(legacy::Mode::ft4,calls[i+3]);
    }
    const auto radio=std::make_shared<satellite::fixture::FakeRadio>();
    matrix_ui::SatelliteHardware hw;
    hw.monitor=std::make_shared<satellite::Monitor>([radio]{
        return std::make_unique<satellite::fixture::LocalRadio>(radio);
    });
    hw.discover=[](auto,auto){return matrix_ui::Ic7100Usb{"/dev/ttyUSB4","hw:CARD=VIRTUAL,DEV=0","A","1",{}};};
    hw.playback=[](auto const&){return matrix_ui::Ic7100Playback{"Fixture playback",false};};
    Application app({.simulation=true},std::move(hw));
    app.select(F::fast_mode,"legacy");app.navigate(P::legacy_radio);
    app.select(F::legacy_frequency_group,"FT4");
    const auto& rows=app.field(F::legacy_frequencies).records;
    const auto it=std::ranges::find_if(rows,[](const auto& r){return !r.cells.empty()&&r.cells[0].text=="FT4 2 m";});
    check(it!=rows.end(),"No local FT4 preset");
    app.select(F::legacy_frequencies,it->id);app.activate(C::legacy_scan_add);
    check(app.enabled(C::legacy_scan_start),"No frequency-list scan");
    const auto before=fixture::playback_starts.load();
    fixture::ft_cal_scan_ft4=true;fixture::ft_cal_scan_stream=true;
    app.start();app.activate(C::legacy_scan_start);
    const auto wait=[&](auto done,auto limit) {
        const auto deadline=std::chrono::steady_clock::now()+limit;
        do {
            app.tick();
            if(done())return;
            if(std::chrono::steady_clock::now()>deadline)
                throw std::runtime_error("Community FT4 fixture timed out · "+app.field(F::legacy_scan_status).text+
                    " / "+app.field(F::legacy_status).text);
            std::this_thread::sleep_for(10ms);
        } while(true);
    };
    wait([&]{return app.field(F::legacy_scan_status).text.find("Listening")!=std::string::npos;},10s);
    const auto finish=std::chrono::steady_clock::now()+25s;
    wait([&]{return std::chrono::steady_clock::now()>finish;},27s);
    app.activate(C::legacy_scan_start);
    app.navigate(P::legacy_map);app.activate(C::legacy_map_gnss);
    const auto& text=app.field(F::legacy_gnss_status).text;
    if(!app.enabled(C::legacy_gnss_apply)||text.find("Local VHF/UHF")==text.npos||
       text.find("FT slot")==text.npos||app.field(F::legacy_gnss_write).checked)
        throw std::runtime_error("Paced FT4 did not produce a reviewable area and phase · "+text);
    check(!std::filesystem::exists(path),"GNSS wrote without consent");
    app.toggle(F::legacy_gnss_write,true);
    const auto record=read();
    check(record.find("\"position\":{\"source\":\"local_vhf_uhf\"")!=record.npos&&
          record.find("\"ft_slot_time\":{")!=record.npos&&record.find("K1ABC")==record.npos,
          "GNSS checkbox failed to publish the reviewed numeric snapshot");
    app.activate(C::legacy_gnss_apply);
    const auto lat=std::stod(app.field(F::legacy_sat_latitude).text);
    const auto lon=std::stod(app.field(F::legacy_sat_longitude).text);
    check(std::abs(lat-31)<1&&std::abs(lon+96)<1&&
          std::abs(lat-std::stod(app.field(F::satellite_latitude).text))<.00001&&
          std::abs(lon-std::stod(app.field(F::satellite_longitude).text))<.00001&&
          app.field(F::satellite_radius).selected=="250",
          "GNSS button did not transfer the coarse region to both modems");
    app.activate(C::legacy_clear_received);
    check(!app.enabled(C::legacy_gnss_apply)&&text.find("No receiver position")!=text.npos,
          "Clear received retained an applicable GNSS estimate");
    check(read().find("\"position\":null,\"ft_slot_time\":null")!=std::string::npos,
          "Clear received left an active GNSS export in place");
    app.toggle(F::legacy_gnss_write,false);
    app.close();wait([&]{return app.finished()&&!fixture::inputs;},10s);
    std::lock_guard lock(radio->mutex);
    check(!radio->key_entered&&fixture::playback_starts==before,"GNSS scan transmitted");
}

void gnss_parked_motion_scan() {
    using namespace datapump;using namespace gui;
    using F=ui::Field;using C=ui::Command;using S=ui::Slot;
    const std::string pcm="hw:CARD=VIRTUAL,DEV=0";
    auto radio=std::make_shared<satellite::fixture::FakeRadio>();
    matrix_ui::SatelliteHardware hw;
    hw.monitor=std::make_shared<satellite::Monitor>([radio] {
        return std::make_unique<satellite::fixture::LocalRadio>(radio);
    });
    hw.discover=[&](auto,auto) {return matrix_ui::Ic7100Usb{"/dev/ttyUSB4",pcm,"A","1",{}};};
    hw.playback=[](auto const&) {return matrix_ui::Ic7100Playback{"Fixture playback",false};};
    const auto origin=std::chrono::steady_clock::now();
    auto now=origin;
    legacy_ui::Controller ctrl([]{return true;},{},std::move(hw),[&] {
        return now+(std::chrono::steady_clock::now()-origin);
    });
    ctrl.selected(true);ctrl.console_page(false);ctrl.radio_page(false,true);
    ctrl.set_scan_station(ScanStation{{30.503322,-97.801092,0},5,now});
    ctrl.activate(C::legacy_map_gnss);
    check(ctrl.map_slot_visible(S::legacy_gnss_park)&&ctrl.enabled(C::legacy_gnss_park)&&
          ctrl.command_label(C::legacy_gnss_park)=="Record parked",
          "Parked motion-reference action was unavailable in the GNSS panel");
    fixture::ft_cal_scan_stream=false;
    ctrl.activate(C::legacy_gnss_park);
    until(ctrl,"starting the receive-only parked-reference scan",[&] {
        return ctrl.scanning()&&ctrl.command_label(C::legacy_gnss_park)=="Cancel parked"&&
               fixture::inputs==1&&ctrl.radio_dial()=="144174000";
    },15s);
    check(ctrl.command_label(C::legacy_ft_cal_scan).find("Stop")!=std::string::npos&&
          ctrl.enabled(C::legacy_ft_cal_scan),
          "Parked reference did not leave the ordinary receive-only scan available");
    now+=180s;
    ctrl.poll();
    check(ctrl.command_label(C::legacy_gnss_park)=="Record parked"&&
          ctrl.field(F::legacy_gnss_status).text.find("timed out")!=std::string::npos,
          "Parked reference exceeded three minutes or required manual cancellation");
    check(ctrl.scanning(),"Parked measurement timeout unexpectedly stopped the FT scan");
    ctrl.activate(C::legacy_gnss_park);
    check(ctrl.command_label(C::legacy_gnss_park)=="Cancel parked"&&!ctrl.enabled(C::legacy_transmit),
          "Restarting during a running scan failed or enabled transmit");
    ctrl.activate(C::legacy_gnss_park);
    check(ctrl.scanning()&&ctrl.command_label(C::legacy_gnss_park)=="Record parked"&&
          ctrl.field(F::legacy_gnss_status).text.find("Stay parked")==std::string::npos,
          "Cancel did not release the parked measurement independently");
    ctrl.activate(C::legacy_ft_cal_scan);
    until(ctrl,"stopping the independent FT receive scan",[&] {return !ctrl.scanning();},12s);
    {std::lock_guard lock(radio->mutex);
        check(!radio->key_entered,"Parked motion calibration keyed the radio");}
    ctrl.close();until(ctrl,"releasing parked-reference receiver resources",[&] {return ctrl.ready_to_close();});
}
void ft_calibration_scan() {
    using namespace datapump;using namespace gui;
    using F=ui::Field;using C=ui::Command;using S=ui::Slot;
    const std::string pcm="hw:CARD=VIRTUAL,DEV=0";
    const std::array<std::string_view,3> messages{
        "CQ K1ABC EM10","CQ W1XYZ FN31","CQ K7XYZ EM12"};
    for(unsigned i=0;i<messages.size();++i)
        fixture::ft_cal_frames[i]=legacy::ftx_baseband(legacy::Mode::ft8,messages[i]);
    const auto radio=std::make_shared<satellite::fixture::FakeRadio>();
    const auto original_frequency=radio->frequency,original_mode=radio->mode;
    matrix_ui::SatelliteHardware hardware;
    hardware.monitor=std::make_shared<satellite::Monitor>([radio] {
        return std::make_unique<satellite::fixture::LocalRadio>(radio);
    });
    hardware.discover=[&](auto,auto) {return matrix_ui::Ic7100Usb{"/dev/ttyUSB4",pcm,"A","1",{}};};
    hardware.playback=[](auto const&) {return matrix_ui::Ic7100Playback{"Fixture playback",false};};
    legacy_ui::Controller ctrl([]{return true;},{},std::move(hardware));
    ctrl.selected(true);ctrl.console_page(false);ctrl.radio_page(false,true);
    ctrl.select(F::legacy_rig,"usb");
    check(!ctrl.field(F::legacy_ft_satellites).checked,
          "Satellite FT4 unexpectedly enabled for the terrestrial FT8 scan");
    fixture::ft_cal_scan_stream=true;
    const auto started=std::chrono::steady_clock::now();
    check(ctrl.enabled(C::legacy_ft_cal_scan),"Receive-only FT8 scan was unavailable");
    ctrl.activate(C::legacy_ft_cal_scan);
    until(ctrl,"opening the paced FT8 calibration scan",[&] {
        return ctrl.scanning()&&fixture::inputs==1&&ctrl.radio_dial()=="14074000";
    },15s);
    check(ctrl.command_label(C::legacy_ft_cal_scan).find("Stop")!=std::string::npos&&
          !ctrl.enabled(C::legacy_transmit),"FT calibration scan enabled transmission or lacks Stop");
    // The aggregate should use three distinct standard-message senders heard
    // in at least two fresh FT8 periods. Each generated CQ has its own audio
    // offset and a small independently simulated sample-clock difference.
    until(ctrl,"accumulating agreeing FT8 timing and frequency observations",[&] {
        const auto& timing=ctrl.field(F::legacy_time_choices).records;
        const auto& frequency=ctrl.field(F::legacy_frequency_choices).records;
        const auto found=[](const auto& rows) {
            return std::ranges::count_if(rows,[](const auto& row) {
                return !row.cells.empty()&&row.cells.front().text.starts_with("[x] FT8");
            });
        };
        return found(timing)>=3&&found(frequency)>=3;
    },57s);
    check(std::chrono::steady_clock::now()-started<60s,
          "FT calibration did not accumulate useful agreement within one busy scan interval");
    for(const auto* list:{&ctrl.field(F::legacy_time_choices).records,
                          &ctrl.field(F::legacy_frequency_choices).records}) {
        unsigned checked=0,seen=0;
        for(const auto& row:*list)if(!row.cells.empty()&&row.cells.front().text.find("FT8")!=std::string::npos) {
            ++seen;
            checked+=row.cells.front().text.starts_with("[x]");
        }
        check(seen>=3&&checked>=2,"Normative FT8 rows were not selected by default");
    }
    const auto correction=ctrl.receiver_correction(ctrl.radio_serial());
    check(correction.sample_ppm==0&&correction.shift_ppm==0,
          "Passive FT calibration automatically altered the active receiver");
    {std::lock_guard lock(radio->mutex);
        check(!radio->key_entered,"Receive-only FT calibration scan keyed the radio");}
    ctrl.activate(C::legacy_map_gnss);
    const auto& region=ctrl.field(F::legacy_gnss_status).text;
    check(ctrl.scanning()&&!ctrl.enabled(C::legacy_gnss_apply)&&
          region.find("No receiver position")!=region.npos&&region.find("FT slot")!=region.npos&&
          !ctrl.field(F::legacy_gnss_write).checked,
          "Live HF consensus did not supply relative time independently of receiver location");
    for(const auto panel:{C::legacy_map_ft_time,C::legacy_map_ft_frequency,C::legacy_map_reports}) {
        ctrl.activate(panel);
        check(ctrl.scanning()&&ctrl.enabled(C::legacy_ft_cal_scan)&&
              ctrl.command_label(panel).starts_with("[")&&
              (panel==C::legacy_map_reports||(ctrl.field(F::legacy_time_choices).records.size()>=3&&
                                              ctrl.field(F::legacy_frequency_choices).records.size()>=3)),
              "Changing map review tabs interrupted scanning or discarded accumulated rows");
    }
    ctrl.activate(C::legacy_map_ft_time);
    check(ctrl.map_slot_visible(S::legacy_time_choices)&&
          !ctrl.map_slot_visible(S::legacy_frequency_choices),
          "FT time review tab did not show its own correction list");
    ctrl.activate(C::legacy_map_ft_frequency);
    check(!ctrl.map_slot_visible(S::legacy_time_choices)&&
          ctrl.map_slot_visible(S::legacy_frequency_choices),
          "FT frequency review tab did not show its own correction list");
    ctrl.activate(C::legacy_ft_cal_scan);
    until(ctrl,"stopping the FT calibration scan and restoring the radio",[&] {
        if(ctrl.scanning())return false;
        std::lock_guard lock(radio->mutex);
        return radio->frequency==original_frequency&&radio->mode==original_mode;
    },12s);
    check(!ctrl.field(F::legacy_time_choices).records.empty()&&
          !ctrl.field(F::legacy_frequency_choices).records.empty()&&
          ctrl.receiver_correction(ctrl.radio_serial()).sample_ppm==0,
          "Stopping the scan lost its operator review or applied calibration");
    check(ctrl.enabled(C::legacy_apply_calibration),"A clear FT baseband improvement was unavailable for review");
    ctrl.activate(C::legacy_apply_calibration);
    const auto applied=ctrl.receiver_correction("A");
    check(std::abs(applied.sample_ppm-18.)<2&&applied.shift_ppm==0,
          "Explicit FT calibration missed the sample-clock error or invented an RF correction");
    ctrl.activate(C::legacy_clear_received);
    check(ctrl.field(F::legacy_time_choices).records.empty()&&
          ctrl.field(F::legacy_frequency_choices).records.empty(),
          "Clear received retained the FT calibration observations");
    {std::lock_guard lock(radio->mutex);
        check(!radio->key_entered,"FT scan cleanup keyed the radio");}
    fixture::ft_cal_scan_stream=false;
    ctrl.close();until(ctrl,"releasing the FT scan receiver",[&] {return ctrl.ready_to_close();});
}
void ft_pass_scan() {
    using namespace datapump;using namespace gui;
    using F=ui::Field;using C=ui::Command;
    // The IF history accepts current UTC samples only. Re-epoch the
    // synthetic sky in a private test profile, leaving the actual clock,
    // production freshness checks and the operator's data untouched.
    TemporaryKeys profile;
#ifdef _WIN32
    check(!_wputenv_s(L"LOCALAPPDATA",profile.path.c_str()),"Could not isolate satellite scan");
#else
    check(!setenv("HOME",profile.path.c_str(),1)&&!setenv("XDG_DATA_HOME",profile.path.c_str(),1),
          "Could not isolate satellite scan");
#endif
    const auto wall=[] {return std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();};
    const auto epoch=std::floor(wall());
    satellite::Predictions sky;
    const auto published=satellite::builtin_elements();
    for(const auto& row:legacy::frequencies()) {
        const auto id=row.satellite_norad;
        if(!id||id==43700||row.profile!=legacy::Mode::ft4||sky.elements.contains(id))continue;
        auto gp=satellite::Orbit(published.at(id)).gp();
        gp.epoch_utc=epoch;
        sky.elements.emplace(id,satellite::Orbit(gp).tle(id));
    }
    satellite::save_predictions(satellite::prediction_directory(),sky,epoch);
    const satellite::Orbit orbit(sky.elements.at(44909));
    const auto overhead=orbit.at(epoch,{});
    check(bool(overhead),"Missing FT scan handoff orbit");
    auto radio=std::make_shared<satellite::fixture::FakeRadio>();
    const auto frequency=radio->frequency,mode=radio->mode,power=radio->power;
    const std::string pcm="hw:CARD=VIRTUAL,DEV=0";
    matrix_ui::SatelliteHardware hw;
    hw.monitor=std::make_shared<satellite::Monitor>([radio] {
        return std::make_unique<satellite::fixture::LocalRadio>(radio);
    });
    hw.discover=[&](auto,auto) {return matrix_ui::Ic7100Usb{"/dev/ttyUSB4",pcm,"A","1",{}};};
    hw.playback=[](auto const&){return matrix_ui::Ic7100Playback{"Fixture playback",false};};
    // Move the simulated sky in and out of a qualified pass while the
    // terrestrial dwell clock advances by just one second.
    double offset=0;
    auto origin=std::chrono::steady_clock::now();
    hw.satellite_clock=[&]{return offset==0?wall():epoch+offset+std::chrono::duration<double>(
        std::chrono::steady_clock::now()-origin).count();};
    auto now=origin;
    legacy_ui::Controller ctrl([]{return true;},{},std::move(hw),[&]{
        return now+(std::chrono::steady_clock::now()-origin);
    });
    ctrl.selected(true);ctrl.console_page(false);ctrl.radio_page(false,true);
    ctrl.set_scan_station(ScanStation{{overhead->latitude_deg,overhead->longitude_deg,0},5,now});
    const auto render=[](const BitmapSource& map) {
        BitmapImage image(640,340);
        map.paint(full_bitmap_request(640,340,false,true),
            [&](unsigned x,unsigned y,PixelBlock b){image.blit(x,y,b);});
        return image.pixels();
    };
    ctrl.activate(C::legacy_map_gnss);
    const auto plain=render(ctrl.map_bitmap());
    const auto first=ctrl.map_revision();
    ctrl.toggle(F::legacy_ft_satellites,true);
    const auto preview=ctrl.map_bitmap();
    const auto preview_pixels=render(preview);
    check(ctrl.map_revision()>first&&!ctrl.scanning()&&!ctrl.using_device()&&
          ctrl.map_caption().find("RS-44")!=std::string::npos&&
          ctrl.map_caption().find("RX ")==std::string::npos&&preview_pixels!=plain,
          "Checking Satellite FT4 failed to preview an eligible orbit without acquiring the radio");
    ctrl.toggle(F::legacy_ft_satellites,false);
    check(render(ctrl.map_bitmap())==plain&&render(preview)==preview_pixels&&
          ctrl.map_caption().find("RS-44")==std::string::npos,
          "Disabling Satellite FT4 leaked the sky or mutated an earlier map frame");
    offset=std::floor(epoch/15.)*15.+2.-epoch-30.*86400;
    origin=std::chrono::steady_clock::now();
    ctrl.toggle(F::legacy_ft_satellites,true);
    check(ctrl.map_caption().find("no usable predictions")!=std::string::npos&&
          render(ctrl.map_bitmap())==plain,"Future-dated elements left false targets on the World map");
    const auto status=[&]() -> const auto& {return ctrl.field(F::legacy_time_scan_status).text;};
    const auto playbacks=fixture::playback_starts.load();
    fixture::ft_cal_scan_stream=true;
    ctrl.activate(C::legacy_ft_cal_scan);
    until(ctrl,"checking another frequency during a missed 20 m FT8 slot",[&] {
        return status().find("Activity check")!=std::string::npos&&ctrl.radio_dial()!="14074000";
    });
    check(ctrl.command_label(C::legacy_map_gnss)=="[GNSS]"&&!ctrl.enabled(C::legacy_gnss_apply),
          "FT scan left GNSS or applied a position from a satellite preview");
    const auto first_check=ctrl.radio_dial();
    until(ctrl,"making a second short check within the same slot gap",[&] {
        return status().find("Activity check")!=std::string::npos&&ctrl.radio_dial()!=first_check;
    });
    check(ctrl.field(F::legacy_time_choices).records.empty()&&
          ctrl.field(F::legacy_frequency_choices).records.empty(),
          "An activity check generated a calibration measurement");
    // Skip to the return guard. Wall and dwell clocks advance together.
    now+=10s;offset+=10.;
    until(ctrl,"waiting for terrestrial audio while orbital data is ineligible",[&] {
        return ctrl.radio_dial()=="14074000"&&status().find("watching passes")!=std::string::npos;
    });
    offset=0;now+=1s;
    until(ctrl,"preempting a terrestrial FT8 dwell with a fresh RS-44 pass",[&] {
        return status().starts_with("FT4 RS-44")&&status().find("Matrix ")!=std::string::npos&&
               ctrl.radio_dial().starts_with("435")&&fixture::inputs==1;
    });
    check(ctrl.scanning()&&!ctrl.enabled(C::legacy_transmit),"FT4 scan enabled satellite transmission");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->if_output&&radio->mode[0]==satellite::fixture::FakeRadio::Bytes{5,0,1},
              "Satellite FT4 scan did not acquire the wide IF receiver");
    }
    check(ctrl.map_caption().find("RX RS-44")!=std::string::npos&&render(ctrl.map_bitmap())!=plain,
          "The World map did not follow the verified satellite audio handoff");
    offset=30.*86400;now+=25s;
    until(ctrl,"resuming the terrestrial search when predictions no longer qualify",[&] {
        return status().find("watching passes")!=std::string::npos&&ctrl.radio_dial()=="14080000";
    });
    check(ctrl.map_caption().find("no usable predictions")!=std::string::npos&&
          render(ctrl.map_bitmap())==plain,"A stale satellite remained highlighted after handoff");
    ctrl.activate(C::legacy_ft_cal_scan);
    until(ctrl,"restoring after terrestrial to satellite to terrestrial handoff",[&] {
        std::lock_guard lock(radio->mutex);
        return !ctrl.scanning()&&radio->frequency==frequency&&radio->mode==mode;
    });
    ctrl.close();until(ctrl,"closing the FT handoff test",[&]{return ctrl.ready_to_close();});
    fixture::ft_cal_scan_stream=false;
    std::lock_guard lock(radio->mutex);
    check(!radio->key_entered&&radio->power==power&&fixture::playback_starts==playbacks&&!fixture::overlap,
          "FT handoff changed power, transmitted or overlapped captures");
}
void ft4_calibration_scan() {
    using namespace datapump;using namespace gui;
    using F=ui::Field;using C=ui::Command;
    const std::string pcm="hw:CARD=VIRTUAL,DEV=0";
    const std::array<std::string_view,3> messages{
        "CQ K1ABC EM10","CQ W1XYZ FN31","CQ K7XYZ EM12"};
    for(unsigned i=0;i<messages.size();++i)
        fixture::ft_cal_ft4_frames[i]=legacy::ftx_baseband(legacy::Mode::ft4,messages[i]);
    const auto radio=std::make_shared<satellite::fixture::FakeRadio>();
    const auto original_frequency=radio->frequency,original_mode=radio->mode;
    matrix_ui::SatelliteHardware hardware;
    hardware.monitor=std::make_shared<satellite::Monitor>([radio] {
        return std::make_unique<satellite::fixture::LocalRadio>(radio);
    });
    hardware.discover=[&](auto,auto) {return matrix_ui::Ic7100Usb{"/dev/ttyUSB4",pcm,"A","1",{}};};
    hardware.playback=[](auto const&) {return matrix_ui::Ic7100Playback{"Fixture playback",false};};
    legacy_ui::Controller ctrl([]{return true;},{},std::move(hardware));
    ctrl.selected(true);ctrl.console_page(false);ctrl.radio_page(false,true);
    check(ctrl.field(F::legacy_rig).selected=="manual",
          "FT4 scan fixture must exercise default Manual radio control");
    fixture::ft_cal_scan_ft4=false;
    fixture::ft_cal_scan_stream=true;
    check(ctrl.enabled(C::legacy_ft_cal_scan),"Receive-only FT scan was unavailable from Manual control");
    ctrl.activate(C::legacy_ft_cal_scan);
    until(ctrl,"acquiring the IC-7100 for a default-start FT scan",[&] {
        return ctrl.scanning()&&fixture::inputs==1&&ctrl.radio_dial()=="14074000";
    },20s);
    check(ctrl.field(F::legacy_rig).selected=="manual"&&
          !ctrl.enabled(C::legacy_transmit),
          "FT scan altered the configured radio mode or enabled transmission");
    // Wait for the first tuned slot and for the adaptive scan to move to the
    // neighboring terrestrial FT4 channel. The deterministic input generator
    // switches waveform family only after the physical dial is verified.
    until(ctrl,"finishing the quiet FT8 check and visiting terrestrial FT4",[&] {
        return ctrl.radio_dial()=="14080000";
    },75s);
    fixture::ft_cal_scan_ft4=true;
    until(ctrl,"accumulating FT4 timing consensus across two slots",[&] {
        const auto& rows=ctrl.field(F::legacy_time_choices).records;
        return std::ranges::count_if(rows,[](const auto& row) {
            return !row.cells.empty()&&row.cells.front().text.starts_with("[x] FT4");
        })>=3;
    },40s);
    check(ctrl.field(F::legacy_rig).selected=="manual"&&ctrl.scanning()&&
          !ctrl.enabled(C::legacy_transmit),
          "FT4 scan lost Manual selection, stopped unexpectedly, or allowed transmit");
    {std::lock_guard lock(radio->mutex);
        check(!radio->key_entered,"FT4 calibration scan keyed the radio");}
    ctrl.activate(C::legacy_ft_cal_scan);
    until(ctrl,"stopping the FT4 scan and restoring the IC-7100",[&] {
        if(ctrl.scanning())return false;
        std::lock_guard lock(radio->mutex);
        return radio->frequency==original_frequency&&radio->mode==original_mode;
    },15s);
    check(!ctrl.field(F::legacy_time_choices).records.empty()&&
          ctrl.field(F::legacy_rig).selected=="manual",
          "Stopping the FT4 scan discarded timing results or changed radio selection");
    {std::lock_guard lock(radio->mutex);
        check(!radio->key_entered,"FT4 scan cleanup keyed the radio");}
    fixture::ft_cal_scan_ft4=false;
    fixture::ft_cal_scan_stream=false;
    ctrl.close();until(ctrl,"releasing the FT4 scan receiver",[&] {return ctrl.ready_to_close();});
}
void local_reference_scan() {
    using namespace datapump;using namespace gui;
    using F=ui::Field;using C=ui::Command;
    const std::string pcm="hw:CARD=VIRTUAL,DEV=0";
    const auto make_radio=[] {
        return std::make_shared<satellite::fixture::FakeRadio>();
    };
    const auto dial_hz=[](const auto& radio) {
        std::lock_guard lock(radio->mutex);
        std::uint64_t hz=0,scale=1;
        for(auto b:radio->frequency[0]) {hz+=((b>>4)*10+(b&15))*scale;scale*=100;}
        return hz;
    };
    const auto run=[&](bool reference_present,bool quick_time=false) {
        const auto radio=make_radio();
        const auto original_frequency=radio->frequency,original_mode=radio->mode;
        matrix_ui::SatelliteHardware hardware;
        hardware.monitor=std::make_shared<satellite::Monitor>([radio] {
            return std::make_unique<satellite::fixture::LocalRadio>(radio);
        });
        hardware.discover=[&](auto,auto) {return matrix_ui::Ic7100Usb{"/dev/ttyUSB4",pcm,"A","1",{}};};
        hardware.playback=[](auto const&) {return matrix_ui::Ic7100Playback{"Fixture playback",false};};
        legacy_ui::Controller ctrl([]{return true;},{},std::move(hardware));
        ctrl.selected(true);ctrl.console_page(false);ctrl.radio_page(false,true);
        ctrl.select(F::legacy_rig,"usb");
        ctrl.select(F::legacy_time_scan_scope,"hf");
        ctrl.select(F::legacy_time_precision,quick_time?"quick-time":"quick");
        check(!ctrl.field(F::legacy_ten_mhz_reference).checked,"10 MHz bypassed operator opt-in");
        ctrl.toggle(F::legacy_ten_mhz_reference,true);
        check(ctrl.field(F::legacy_ten_mhz_reference).checked,
              "Could not enable the local 10 MHz reference");
        fixture::reference_dial_hz=0;
        std::mutex seen_mutex;
        std::vector<std::uint64_t> seen;
        std::jthread follow([&](std::stop_token stop) {
            std::uint64_t previous=0;
            while(!stop.stop_requested()) {
                const auto rf=dial_hz(radio);
                if(rf!=previous) {
                    previous=rf;
                    if(rf>=9997000&&rf<=9999500) {
                        std::lock_guard lock(seen_mutex);seen.push_back(rf);
                    }
                }
                fixture::reference_dial_hz=reference_present?rf:0;
                std::this_thread::sleep_for(1ms);
            }
        });
        const auto started=std::chrono::steady_clock::now();
        ctrl.activate(C::legacy_time_scan);
        check(!ctrl.field(F::legacy_ten_mhz_reference).enabled,"Reference setting can change during a scan");
        if(reference_present) {
            if(quick_time)until(ctrl,"handing the local reference result to WWV",[&] {
                return ctrl.scanning()&&dial_hz(radio)==2499000&&
                    ctrl.field(F::legacy_time_scan_status).text.find("Listening")!=std::string::npos;
            },55s);
            else until(ctrl,"acquiring the local 10 MHz tones",[&] {
                return !ctrl.scanning()&&ctrl.field(F::legacy_time_scan_status).text.find("Frequency ready")!=std::string::npos;
            },45s);
            const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
            std::cout<<"Paced 10 MHz sweep "<<elapsed<<" s\n";
            if(quick_time)check(elapsed>=21&&elapsed<45,
                                "Strong reference dwell did not use the short balanced sweep");
            else check(elapsed>=21&&elapsed<40,"Strong reference dwell did not use the short balanced sweep");
            {
                std::lock_guard lock(seen_mutex);
                for(auto rf:{9998500ull,9999500ull,9997500ull})
                    check(std::ranges::find(seen,rf)!=seen.end(),
                          "10 MHz scan did not visit all three audio positions");
                check(std::ranges::count(seen,9998500ull)>=2&&
                      std::ranges::count(seen,9999500ull)>=2,
                      "10 MHz scan did not revisit center and lower audio for drift cross-check");
            }
            const auto& rows=ctrl.field(F::legacy_frequency_choices).records;
            check(std::ranges::any_of(rows,[](const auto& row) {
                    return std::ranges::any_of(row.cells,[](const auto& cell) {
                        return cell.text.find("10 MHz")!=std::string::npos;
                    });
                  })&&ctrl.field(F::legacy_frequency_review).text.find("10 MHz")!=std::string::npos,
                  "A qualified 10 MHz estimate was not shown in frequency review");
            if(quick_time) {
                check(!ctrl.enabled(C::legacy_apply_calibration)&&
                      ctrl.receiver_correction(ctrl.radio_serial()).shift_ppm==0&&
                      ctrl.receiver_correction(ctrl.radio_serial()).sample_ppm==0,
                      "Quick + time applied a temporary reference before the scan finished");
                until(ctrl,"receiving the first WWV time cue",[&] {
                    return !ctrl.scanning()&&!ctrl.field(F::legacy_time_choices).records.empty()&&
                        ctrl.field(F::legacy_time_scan_status).text.find("phase only")!=std::string::npos;
                },75s);
                const auto& time_rows=ctrl.field(F::legacy_time_choices).records;
                check(std::ranges::any_of(time_rows,[](const auto& row) {
                    return std::ranges::any_of(row.cells,[](const auto& cell) {
                        return cell.text.find("WWV")!=std::string::npos;
                    });
                }),"Quick + time did not retain a WWV timing cue");
            }
            bool keyed=false;
            {std::lock_guard lock(radio->mutex);keyed=radio->key_entered;}
            if(!quick_time)check(ctrl.field(F::legacy_time_choices).records.empty()&&
                  ctrl.field(F::legacy_time_scan_status).text.find("0 time")!=std::string::npos&&
                  !keyed,"A pure 10 MHz carrier produced a clock cue or PTT");
            else check(!ctrl.field(F::legacy_time_choices).records.empty()&&!keyed,
                  "WWV did not produce the requested phase cue or the scan keyed PTT");
            const auto before=ctrl.receiver_correction(ctrl.radio_serial());
            check(ctrl.enabled(C::legacy_apply_calibration),"Qualified reference could not be applied");
            ctrl.activate(C::legacy_apply_calibration);
            const auto after=ctrl.receiver_correction(ctrl.radio_serial());
            check(before.shift_ppm==0&&before.sample_ppm==0&&
                  std::abs(after.shift_ppm-.12)<.001&&std::abs(after.sample_ppm+6)<.1,
                  "Explicit Apply did not recover both injected oscillator errors");
        } else {
            until(ctrl,"skipping a missing local reference and reaching WWV",[&] {
                return ctrl.scanning()&&dial_hz(radio)==2499000&&
                    ctrl.field(F::legacy_time_scan_status).text.find("Listening")!=std::string::npos;
            },20s);
            ctrl.activate(C::legacy_time_scan);
            until(ctrl,"stopping after a quiet reference check",[&] {
                if(ctrl.scanning())return false;
                std::lock_guard lock(radio->mutex);
                return radio->frequency==original_frequency&&radio->mode==original_mode;
            });
            bool keyed=false;
            {std::lock_guard lock(radio->mutex);keyed=radio->key_entered;}
            check(ctrl.field(F::legacy_frequency_choices).records.empty()&&
                  !ctrl.enabled(C::legacy_apply_calibration)&&!keyed,
                  "A missing 10 MHz tone fabricated calibration or keyed PTT");
        }
        follow.request_stop();follow.join();
        fixture::reference_dial_hz=0;
        ctrl.close();
        until(ctrl,"closing local 10 MHz reference receiver",[&] {return ctrl.ready_to_close();});
    };
    run(true);run(true,true);run(false);
    fixture::reference_dial_hz=0;
}
void satellite_modem_handoff() {
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
    using namespace datapump;using namespace gui;using F=ui::Field;using C=ui::Command;using P=ui::Page;
    const auto tle=satellite::builtin_elements().at(44909);
    const auto point=satellite::Orbit(tle.line1,tle.line2).at(
        std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(),{});
    check(bool(point),"Missing virtual station for satellite handoff");
    const auto radio=std::make_shared<satellite::fixture::FakeRadio>();
    const std::string pcm="hw:CARD=VIRTUAL,DEV=0";
    std::atomic<bool> connected=true;
    matrix_ui::SatelliteHardware station;
    station.monitor=std::make_shared<satellite::Monitor>([radio] {
        return std::make_unique<satellite::fixture::LocalRadio>(radio);
    });
    station.discover=[&](auto,auto) {
        if(connected)return matrix_ui::Ic7100Usb{"/dev/ttyUSB4",pcm,"A","1",{}};
        return matrix_ui::Ic7100Usb{.error="Fixture IC-7100 disconnected"};
    };
    station.playback=[](auto const&) {return matrix_ui::Ic7100Playback{"Test hardware",false};};
    const auto outputs=fixture::playback_starts.load();
    const auto defaults=fixture::default_captures.load();
    fixture::overlap=false;fixture::suite_capture=true;replace_input({});
    // Use the live listener with the injected radio and audio fixtures.
    // Launch::simulation suppresses Fast audio when switching modems.
    Application app({},std::move(station));
    app.start();
    const auto wait=[&](auto done,const char* why) {
        const auto deadline=std::chrono::steady_clock::now()+8s;
        do {
            app.tick();
            if(done())return;
            if(std::chrono::steady_clock::now()>=deadline)
                throw std::runtime_error(std::string(why)+" · "+app.field(F::legacy_status).text+
                    " / "+app.field(F::legacy_sat_status).text+" / "+app.field(F::matrix_status).text+
                    " / "+app.field(F::satellite_status).text+" / "+app.field(F::fast_status).text+" / history "+
                    std::to_string(app.field(F::legacy_history_scroll).scroll.maximum));
            std::this_thread::sleep_for(5ms);
        } while(true);
    };
    const auto paired=[&] {
        if(fixture::inputs!=1)return false;
        std::lock_guard lock(fixture::mutex);return fixture::capture_device==pcm;
    };
    const auto feed=[] {replace_input(std::vector<float>(48000,0.05f));};
    const auto set_site=[&](double lat,double lon) {
        app.dispatch(C::legacy_sat_setup);
        app.edit(F::legacy_sat_latitude,std::to_string(lat));
        app.edit(F::legacy_sat_longitude,std::to_string(lon));
        app.activate(C::legacy_sat_apply);
        app.dispatch(C::legacy_sat_satellites);
    };
    app.select(F::fast_mode,"legacy");app.navigate(P::legacy_satellite);
    const auto modes=satellite::catalog();
    const auto rs=std::ranges::find(modes,44909,&satellite::Mode::norad);
    app.select(F::legacy_sat_target,std::to_string(rs-modes.begin()));app.select(F::legacy_sat_operation,"data");
    set_site(-point->latitude_deg,std::remainder(point->longitude_deg+180,360));
    wait([&]{return !fixture::inputs&&app.field(F::legacy_status).text.starts_with("No eligible pass");},
         "Parked satellite receiver reported a sound card wait");
    set_site(point->latitude_deg,point->longitude_deg);
    feed();
    const auto& screen=ui::console_screen();
    const auto waterfall=std::ranges::find(screen,ui::Bitmap::legacy_waterfall,&ui::Control::bitmap);
    check(waterfall!=screen.end(),"Missing Legacy waterfall");
    app.bitmap(*waterfall,640,10);
    wait([&]{return paired()&&app.field(F::legacy_history_scroll).scroll.maximum>0;},
         "Legacy did not receive satellite audio");
    wait([] {
        std::lock_guard lock(fixture::mutex);return fixture::position==fixture::input.size();
    },"Legacy did not consume the supplied audio");
    // The device stays open but provides no more callbacks. It should recover
    // on its own, and resume rendering once samples become available.
    const int before_stall=fixture::capture_starts.load();
    wait([&]{return fixture::capture_starts>before_stall&&paired();},
         "Stalled satellite capture was never reopened");
    const auto old_scroll=app.field(F::legacy_history_scroll).scroll.maximum;
    feed();
    wait([&]{return app.field(F::legacy_history_scroll).scroll.maximum>old_scroll;},
         "Waterfall did not resume after stalled capture");
    // Continuous silent blocks are valid audio and must not trigger recovery.
    fixture::suite_loopback=2;
    const int working=fixture::capture_starts.load();
    const auto steady_until=std::chrono::steady_clock::now()+2500ms;
    wait([&]{return std::chrono::steady_clock::now()>=steady_until;},
         "Timed out checking continuous audio");
    check(fixture::capture_starts==working&&paired(),"Valid silent audio caused a restart");
    fixture::suite_loopback=0;replace_input({});
    app.select(F::fast_mode,"satellite");
    app.select(F::matrix_source,"live");
    check(app.field(F::transceiver_tuning).selected=="matrix"&&app.field(F::satellite_operation).selected=="track",
          "Matrix Satellite did not take over the Legacy station for Matrix reception");
    // Give Matrix the same overhead pass. Its Auto survey can legitimately
    // have no target at the default site, leaving no owned IF to observe.
    app.edit(F::satellite_latitude,std::to_string(point->latitude_deg));
    app.edit(F::satellite_longitude,std::to_string(point->longitude_deg));
    app.activate(C::satellite_set_site);
    app.select(F::satellite_target,"mode-"+std::to_string(rs-modes.begin()));
    app.select(F::satellite_operation,"listen");
    wait([&]{return paired()&&fixture::capture_starts>working&&app.field(F::satellite_operation).selected=="listen";},
         "Matrix did not acquire the paired satellite input");
    feed();
    wait([&]{return app.field(F::matrix_status).text.starts_with("Passive satellite survey");},
         "Matrix did not receive live satellite samples");
    // Switch back while the device is stalled. The next Legacy capture
    // receives no first block, so a live status would be misleading.
    replace_input({});
    const int matrix=fixture::capture_starts.load();
    app.select(F::fast_mode,"legacy");app.navigate(P::legacy_satellite);
    check(app.field(F::transceiver_tuning).selected=="matrix"&&!app.enabled(C::legacy_sat_listen),
          "Legacy took over a forced Matrix station");
    const auto observed=app.field(F::legacy_history_scroll).scroll.maximum;
    // The survey capture can open before the first physical IF dial has
    // settled. Keep delivering blocks across that interval, as a real card
    // would. Only audio projected from an acknowledged dial can advance RX.
    fixture::suite_loopback=2;
    wait([&]{return app.field(F::legacy_history_scroll).scroll.maximum>observed;},
         "Matrix observation did not advance the Legacy waterfall");
    fixture::suite_loopback=0;
    check(paired()&&fixture::capture_starts==matrix,"Legacy observation reopened the Matrix input");
    replace_input({});
    app.select(F::transceiver_tuning,"auto");
    wait([&]{return paired()&&fixture::capture_starts>matrix;},"Legacy did not reacquire satellite audio");
    const int reopened=fixture::capture_starts.load();
    check(app.field(F::legacy_status).text.starts_with("Opening IC-7100"),"Reported RX before the first sample");
    wait([&]{return paired()&&fixture::capture_starts>reopened;},"Missing first sample after Matrix stranded RX");
    const auto before=app.field(F::legacy_history_scroll).scroll.maximum;
    app.bitmap(*waterfall,640,10);feed();
    wait([&]{return paired()&&app.field(F::legacy_history_scroll).scroll.maximum>before&&
                    app.field(F::legacy_status).text.starts_with("Listening");},
         "Legacy waterfall did not resume after Matrix");
    app.dispatch(C::legacy_sat_listen);app.navigate(P::console);app.navigate(P::legacy_satellite);
    wait([&]{return !fixture::inputs&&app.field(F::legacy_status).text.find("Tracking stopped")!=std::string::npos;},
         "Stopped tracking still reports an audio wait");
    check(app.command_label(C::legacy_sat_listen)=="Start tracking","Reopening restarted stopped tracking");
    connected=false;app.dispatch(C::legacy_sat_listen);
    wait([&]{return app.field(F::legacy_status).text.find("Fixture IC-7100 disconnected")!=std::string::npos;},
         "Disconnected satellite station did not report its error");
    check(!fixture::inputs,"Disconnected station retained an audio input");
    connected=true;feed();
    const auto last=app.field(F::legacy_history_scroll).scroll.maximum;
    wait([&]{return paired()&&app.field(F::legacy_history_scroll).scroll.maximum>last;},
         "Reconnecting the paired radio did not restore the Legacy waterfall");
    // Fast borrowing the Legacy satellite route follows the Satellite RX
    // selection. Auto must feed the ordinary USB-D audio path, while Force
    // WideIF selects the same satellite-specific tracked IF used by Matrix.
    fixture::suite_loopback=2;replace_input({});
    const auto starts_before_fast=fixture::capture_starts.load();
    app.select(F::transceiver_tuning,"legacy");
    app.select(F::fast_mode,"fast");
    wait([&] {
        if(app.field(F::fast_profile).selected!="ssb")app.select(F::fast_profile,"ssb");
        return app.field(F::fast_profile).selected=="ssb";
    },"Fast SSB profile unavailable after Legacy release");
    const auto& fast_screen=ui::console_screen();
    const auto fast_receive_path=std::ranges::find(fast_screen,F::transceiver_receive_path,&ui::Control::field);
    check(fast_receive_path!=fast_screen.end()&&app.control(*fast_receive_path).visible&&
          app.control(*fast_receive_path).enabled&&
          app.field(F::transceiver_receive_path).selected=="auto",
          "Fast could not select Auto for Legacy satellite reception");
    const auto radio_route=[&] {
        std::lock_guard lock(radio->mutex);
        return std::tuple{radio->if_output,radio->mode[0],radio->filter_width};
    };
    wait([&] {
        const auto [wide_if,mode,width]=radio_route();
        return paired()&&fixture::capture_starts>starts_before_fast&&wide_if==0&&
            mode==satellite::fixture::FakeRadio::Bytes{1,1,1}&&width==0x34;
    },"Fast Auto did not restore ordinary USB-D satellite audio");
    const auto starts_before_if=fixture::capture_starts.load();
    app.select(F::transceiver_receive_path,"wide");
    wait([&] {
        const auto [wide_if,mode,width]=radio_route();
        return paired()&&fixture::capture_starts>starts_before_if&&wide_if==1&&
            mode==satellite::fixture::FakeRadio::Bytes{5,0,1}&&
            app.field(F::fast_status).text.find("Satellite WideIF ±")!=std::string::npos;
    },"Fast Force WideIF did not activate tracked satellite acquisition");
    const auto starts_before_restore=fixture::capture_starts.load();
    app.select(F::transceiver_receive_path,"auto");
    wait([&] {
        const auto [wide_if,mode,width]=radio_route();
        return paired()&&fixture::capture_starts>starts_before_restore&&wide_if==0&&
            mode==satellite::fixture::FakeRadio::Bytes{1,1,1}&&width==0x34&&
            app.field(F::fast_status).text.find("Satellite WideIF")==std::string::npos;
    },"Fast Auto did not return from WideIF to ordinary satellite audio");
    check(!fixture::overlap&&!radio->key_entered,
          "Fast receive-mode switching overlapped capture or keyed the radio");
    fixture::suite_loopback=0;replace_input({});
    app.select(F::fast_mode,"legacy-monitor");
    app.select(F::fast_mode,"screensaver");
    wait([&]{return app.idle_view()&&!fixture::inputs&&!fixture::outputs;},
         "Screensaver did not release an active USB input");
    check(!app.detached_monitor()&&!app.audio_allowed(),"Screensaver retained the detached monitor");
    const int stopped=fixture::capture_starts.load();
    app.select(F::legacy_sat_projection,"globe");
    for(int i=0;i<5;++i) {app.tick();std::this_thread::sleep_for(45ms);}
    check(!fixture::inputs&&fixture::capture_starts==stopped,"Screensaver reopened USB audio");
    app.select(F::fast_mode,"legacy-satellite");
    feed();
    wait([&]{return app.audio_allowed()&&paired()&&fixture::capture_starts>stopped;},
         "Satellite Radiotellegraphy did not resume the paired input");
    app.close();wait([&]{return app.finished()&&!fixture::inputs;},"Satellite handoff did not close");
    check(!fixture::overlap&&fixture::default_captures==defaults&&fixture::playback_starts==outputs&&!radio->key_entered,
          "Satellite handoff overlapped input, used a default microphone, or transmitted");
    fixture::suite_capture=false;
#endif
}
void detached_radio_handoff() {
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
    using namespace datapump;using namespace gui;using F=ui::Field;using C=ui::Command;
    Application app({.simulation=true});
    app.start();
    app.select(F::fast_mode,"satellite");
    // Use a nonexistent port even on hosts with a real, connected station.
    app.edit(F::satellite_serial,"/dev/ttyUSB9999");
    app.activate(C::satellite_set_site);
    app.select(F::fast_mode,"legacy-monitor");
    const auto wait=[&](auto done) {
        const auto deadline=std::chrono::steady_clock::now()+8s;
        while(!done()) {
            app.tick();
            check(std::chrono::steady_clock::now()<deadline,"Timeout in detached radio handoff");
            std::this_thread::sleep_for(5ms);
        }
    };
    wait([]{return fixture::inputs==1;});
    const int starts=fixture::capture_starts;
    app.select(F::matrix_source,"live");
    wait([&]{return !fixture::inputs&&app.field(F::satellite_status).text.find(
        "IC-7100 A port unavailable")!=std::string::npos;});
    // Outlast both the Legacy yield period and a USB discovery retry.
    const auto deadline=std::chrono::steady_clock::now()+1200ms;
    wait([&]{return std::chrono::steady_clock::now()>=deadline;});
    check(app.detached_monitor()&&fixture::capture_starts==starts&&!fixture::inputs,
          "Detached Legacy Monitor opened another audio input during radio loss");
    app.select(F::matrix_source,"simulation");
    wait([&]{return fixture::capture_starts>starts&&fixture::inputs==1;});
    app.close();
    wait([&]{return app.finished()&&!fixture::inputs;});
#endif
}
void cross_modem_clear_spots() {
    using namespace datapump;using namespace gui;using F=ui::Field;using C=ui::Command;
    fixture::accelerated=true;
    replace_input(waveform({legacy::Mode::bpsk125,1500},"DE W1ABC QTH FN42\n"));
    Application app({.simulation=true});
    app.select(F::fast_mode,"legacy");
    app.select(F::legacy_profile,"bpsk125");
    app.start();
    const auto wait=[&](auto done) {
        const auto deadline=std::chrono::steady_clock::now()+15s;
        while(!done()) {
            app.tick();
            check(std::chrono::steady_clock::now()<deadline,"Timeout waiting for cross-modem map test");
            std::this_thread::sleep_for(5ms);
        }
    };
    wait([&]{return app.field(F::legacy_map_list).records.size()==1&&
        app.field(F::legacy_transcript).text.find("FN42")!=std::string::npos;});
    check(app.field(F::legacy_map_detail).text.find("FN42")!=std::string::npos,
          "Legacy did not publish the received grid");
    app.navigate(ui::Page::legacy_map);
    const auto visible=[&](F field) {
        const auto& controls=ui::console_screen();
        const auto found=std::ranges::find(controls,field,&ui::Control::field);
        return found!=controls.end()&&app.control(*found).visible;
    };
    check(visible(F::legacy_map_list)&&!visible(F::legacy_time_choices)&&
          app.field(F::legacy_map_list).records.size()==1,
          "Live reports should remain visible on the default Reports subtab");
    app.activate(C::legacy_map_time);
    check(visible(F::legacy_time_choices)&&!visible(F::legacy_map_list)&&
          app.field(F::legacy_map_list).records.size()==1&&
          app.field(F::legacy_transcript).text.find("FN42")!=std::string::npos,
          "Opening Time hid or cleared a live report");
    app.activate(C::legacy_map_frequency);
    check(visible(F::legacy_frequency_choices)&&!visible(F::legacy_time_choices)&&
          app.field(F::legacy_map_list).records.size()==1,
          "Opening Frequency changed hidden time or report data");
    const auto map_control=std::ranges::find(ui::console_screen(),ui::Bitmap::legacy_map,
                                              &ui::Control::bitmap);
    check(map_control!=ui::console_screen().end()&&app.control(*map_control).visible,
          "The map disappeared while a correction subtab was open");
    constexpr unsigned map_width=800,map_height=400;
    const auto viewport=legacy_ui::map_viewport(map_width,map_height);
    const auto marker_x=static_cast<unsigned>(std::lround(viewport.x+(-71.+180.)*(viewport.width-1)/360.));
    const auto marker_y=static_cast<unsigned>(std::lround(viewport.y+(90.-42.5)*(viewport.height-1)/180.));
    const auto earlier=app.bitmap(*map_control,map_width,map_height);
    app.toggle(F::legacy_ft_satellites,true);
    const auto rendered=app.bitmap(*map_control,map_width,map_height);
    check(rendered.revision>earlier.revision&&rendered.title.find("FT4")!=std::string::npos&&
          app.field(F::legacy_map_list).records.size()==1,
          "World map satellite toggle failed to retain the station report and refresh the map");
    app.bitmap_pointer(*map_control,marker_x,marker_y,map_width,map_height,true,earlier.revision);
    check(!app.overlay(),"World map accepted a stale display revision");
    app.bitmap_pointer(*map_control,marker_x,marker_y,map_width,map_height,true,rendered.revision);
    const auto overlay=app.overlay();
    check(bool(overlay),"Could not expand the report map");
    const auto expanded=std::ranges::find(overlay->controls,ui::Bitmap::legacy_map,&ui::Control::bitmap);
    check(expanded!=overlay->controls.end()&&app.bitmap(*expanded).caption.find("FT4")!=std::string::npos&&
          app.overlay_key({ui::Key::escape}),"Expanded World map lost the FT4 preview or could not exit");
    const auto reports_tab=std::ranges::find_if(ui::console_screen(),[](const auto& item) {
        return item.page==ui::Page::legacy_map&&item.command==C::legacy_map_reports;
    });
    check(reports_tab!=ui::console_screen().end()&&app.control(*reports_tab).label=="[Reports]",
          "Selecting a map marker did not open the Reports subtab");
    check(visible(F::legacy_map_list)&&visible(F::legacy_map_detail)&&
          app.field(F::legacy_map_list).records.size()==1,
          "Returning to Reports lost the live map observation");
    app.select(F::fast_mode,"matrix");app.tick();
    const auto history=app.field(F::legacy_transcript).text;
    check(history.find("FN42")!=std::string::npos,"Switching modems lost Legacy history");
    check(app.enabled(C::matrix_clear_received),"Matrix clear was disabled with a Legacy map spot present");
    app.activate(C::matrix_clear_received);
    check(app.field(F::legacy_map_list).records.empty(),"Matrix clear left a Legacy map spot");
    check(app.field(F::legacy_transcript).text==history,"Matrix clear removed unrelated Legacy history");
    app.close();wait([&]{return app.finished();});
    fixture::accelerated=false;
}
void distress_header() {
    using namespace datapump;using namespace gui;using F=ui::Field;using C=ui::Command;
    fixture::suite_capture=true;
    replace_input(distress_audio());
    Application app({.simulation=true});
    const auto& screen=ui::console_screen();
    const auto header=std::ranges::find(screen,F::matrix_header_status,&ui::Control::field);
    const auto airtime=std::ranges::find(screen,F::fast_airtime,&ui::Control::field);
    const auto profile=std::ranges::find(screen,F::fast_profile,&ui::Control::field);
    check(header!=screen.end()&&airtime!=screen.end()&&profile!=screen.end(),"Missing modem controls");
    app.select(F::fast_mode,"fast");
    const auto original=app.control(*airtime).label;
    check(app.control(*airtime).visible&&!original.empty(),"Missing ordinary Fast airtime");
    std::string updated;
    app.select(F::fast_mode,"legacy");
    app.start();
    const auto wait=[&](auto done) {
        const auto deadline=std::chrono::steady_clock::now()+8s;
        while(!done()) {
            app.tick();
            check(std::chrono::steady_clock::now()<deadline,"Timeout waiting for shared distress header or shutdown");
            std::this_thread::sleep_for(5ms);
        }
    };
    wait([&]{return std::ranges::any_of(app.field(F::legacy_transcript).spans,&ui::TextSpan::sos);});
    for(const auto* modem:{"legacy","fast","matrix","legacy"}) {
        app.select(F::fast_mode,modem);app.tick();
        if(std::string_view(modem)=="fast") {
            wait([&]{return app.control(*profile).enabled;});
            app.activate(C::fast_clear_received);
            app.select(F::fast_profile,"wire");
            updated=app.field(F::fast_airtime).text;
            check(!updated.empty()&&updated!=original,"Fast airtime stopped updating during the alert");
            check(!app.control(*airtime).visible,"Fast airtime overlaps the SOS alert");
        }
        if(std::string_view(modem)=="matrix")app.activate(C::matrix_clear_received);
        const auto view=app.control(*header);
        const auto& state=app.field(F::matrix_header_status);
        check(app.field(F::fast_mode).selected==modem&&view.visible&&view.label=="Legacy SOS Distress Received"&&
              state.text_bold&&state.text_tone==ui::TextTone::alert,"Lost the bold red SOS status on a modem switch");
    }
    app.activate(C::legacy_clear_received);
    check(app.field(F::legacy_transcript).text.empty()&&app.control(*header).label.empty(),
          "Clearing Legacy text left the shared distress header");
    app.select(F::fast_mode,"fast");
    check(app.control(*airtime).visible&&app.control(*airtime).label==updated&&
          app.control(*header).label.empty(),"Clearing the alert did not restore current Fast airtime");
    app.select(F::fast_mode,"matrix");
    check(!app.control(*header).label.empty()&&app.control(*header).label!="Legacy SOS Distress Received",
          "Clearing the alert did not restore Matrix status");
    app.close();wait([&]{return app.finished();});
    fixture::suite_capture=false;
}
void distress_transmit_confirmation() {
    using namespace datapump;using namespace gui;using F=ui::Field;using C=ui::Command;
    fixture::suite_capture=true;
    replace_input({});clear_output();
    const auto starts=fixture::playback_starts.load();
    Application app({.simulation=true});
    app.select(F::fast_mode,"legacy");
    app.start();
    const auto wait=[&](auto done) {
        const auto deadline=std::chrono::steady_clock::now()+8s;
        while(!done()) {
            app.tick();
            check(std::chrono::steady_clock::now()<deadline,"Timeout in mocked distress transmission");
            std::this_thread::sleep_for(5ms);
        }
    };
    const std::string draft="SOS TEST MESSAGE";
    app.edit(F::legacy_text,draft);
    app.activate(C::legacy_transmit);
    auto first=app.overlay();
    check(first&&app.field(F::legacy_text).text==draft,"Distress request did not preserve the draft for review");
    const auto find_field=[](const ui::OverlayDefinition& view,F field)->const ui::Control& {
        const auto found=std::ranges::find(view.controls,field,&ui::Control::field);
        check(found!=view.controls.end(),"Missing distress confirmation checkbox");
        return *found;
    };
    const auto find_action=[](const ui::OverlayDefinition& view,C command)->const ui::Control& {
        const auto found=std::ranges::find(view.controls,command,&ui::Control::command);
        check(found!=view.controls.end(),"Missing distress confirmation action");
        return *found;
    };
    const auto& first_send=find_action(*first,C::legacy_confirm_distress);
    check(!app.control(first_send).enabled,"Unchecked distress request could be transmitted");
    app.activate(first_send);
    app.toggle(find_field(*first,F::legacy_distress_danger),true);
    check(!app.control(first_send).enabled,"Partly confirmed distress request could be transmitted");
    check(app.overlay_key({ui::Key::escape})&&!app.overlay()&&app.field(F::legacy_text).text==draft,
          "Escape did not return the unchanged draft for editing");

    const auto& screen=ui::console_screen();
    const auto editor=std::ranges::find(screen,F::legacy_text,&ui::Control::field);
    check(editor!=screen.end()&&app.submit(*editor,true,false),"Ctrl+Enter did not request confirmation");
    const auto review=app.overlay();
    check(review&&review->generation!=first->generation&&
          !app.field(F::legacy_distress_danger).checked,"Reopened review kept old confirmation");
    const auto& send=find_action(*review,C::legacy_confirm_distress);
    for(const auto field:{F::legacy_distress_danger,F::legacy_distress_help,F::legacy_distress_truth}) {
        app.toggle(find_field(*review,field),true);
        if(field!=F::legacy_distress_truth)
            check(!app.control(send).enabled,"Partial confirmation enabled transmission");
    }
    check(app.control(send).enabled,"All confirmations did not enable transmission");
    app.activate(first_send); // A callback from the previous review is stale.
    for(unsigned i=0;i<20;++i) {app.tick();std::this_thread::sleep_for(5ms);}
    check(app.overlay()==review&&fixture::playback_starts==starts&&recorded_output().empty(),
          "Playback began before the current review was confirmed");
    app.activate(send);
    app.activate(send); // Duplicate callbacks from the dismissed review are inert.
    check(!app.overlay(),"Confirmed review did not close");
    wait([&]{return app.field(F::legacy_text).text.empty()&&fixture::outputs==0&&fixture::playback_starts>starts;});
    check(fixture::playback_starts==starts+1&&!recorded_output().empty(),"Expected exactly one mocked playback");
    check(app.field(F::legacy_transcript).text.find("\n\n\n"+draft+"\n")!=std::string::npos,
          "Mocked playback did not echo the original draft");
    app.close();wait([&]{return app.finished();});
    fixture::suite_capture=false;
}
// Exercise the actual suite controls and playback device boundary. The
// browser receives only PCM and no rate, character, or timing hints.
void morse_suite_live() {
    using namespace datapump;
    using F=gui::ui::Field;using C=gui::ui::Command;
    constexpr std::array commands{C::legacy_suite_5,C::legacy_suite_8,C::legacy_suite_10,
        C::legacy_suite_12,C::legacy_suite_15,C::legacy_suite_18,C::legacy_suite_20,C::legacy_suite_22,
        C::legacy_suite_25,C::legacy_suite_30,C::legacy_suite_35,C::legacy_suite_40,
        C::legacy_suite_45,C::legacy_suite_50,C::legacy_suite_60};
    gui::legacy_ui::Controller controller([]{return true;});
    controller.selected(true);
    controller.set_devices({{"speakers","Practice speakers"}});
    controller.select(F::legacy_device,"speakers");
    controller.select(F::legacy_mono,"right");
    check(controller.field(F::legacy_practice_device).selected=="follow-audio",
          "Morse loopback did not default to the shared audio device");
    controller.select(F::legacy_practice_pitch,"800");
    check(!controller.enabled(C::legacy_suite_5),"A suite started outside its page");
    controller.suite_page(true);
    controller.select(F::legacy_suite_mode,"live");
    fixture::suite_pause=true;
    for(std::size_t i=0;i<commands.size();++i) {
        check(controller.enabled(commands[i])&&!controller.enabled(C::legacy_suite_stop),"Suite controls not ready");
        controller.activate(commands[i]);
        until(controller,"opening paused suite playback",[]{return fixture::suite_blocked.load();});
        const auto status=controller.field(F::legacy_suite_status).text;
        check(status.starts_with("Running")&&status.find(std::to_string(legacy::morse_practice_rates[i])+" WPM")!=status.npos&&
              controller.enabled(C::legacy_suite_stop)&&!controller.enabled(C::legacy_suite_all),
              "Speed button did not start the selected rate or disable other starts");
        {
            std::lock_guard lock(fixture::mutex);
            check(fixture::playback_device==(i==1?"default":"speakers")&&
                  fixture::channels==audio::ChannelMode::right_mono,
                  "Morse suite lost the selected output or shared channel");
        }
        controller.activate(C::legacy_suite_stop);
        if(i==0)controller.select(F::legacy_practice_device,"default");
        if(i==1)controller.select(F::legacy_practice_device,"follow-audio");
        check(controller.field(F::legacy_suite_status).text.starts_with("Stopped")&&
              !controller.enabled(C::legacy_suite_stop)&&!fixture::outputs,"Suite stop did not release playback");
    }
    controller.activate(C::legacy_suite_all);
    until(controller,"pausing all-rate suite",[]{return fixture::suite_blocked.load();});
    controller.suite_page(false);
    check(!fixture::outputs&&!controller.enabled(C::legacy_suite_all)&&
          controller.field(F::legacy_suite_status).text.starts_with("Stopped"),"Leaving suite did not stop playback");
    controller.suite_page(true);
    controller.activate(C::legacy_suite_all);
    until(controller,"pausing suite before modem deselection",[]{return fixture::suite_blocked.load();});
    controller.selected(false);
    check(!fixture::outputs&&!controller.enabled(C::legacy_suite_all)&&
          controller.field(F::legacy_suite_status).text.starts_with("Stopped"),"Leaving Legacy did not stop suite");
    controller.selected(true);controller.suite_page(true);
    controller.activate(C::legacy_suite_5);
    until(controller,"pausing suite before close",[]{return fixture::suite_blocked.load();});
    controller.close();
    check(!fixture::outputs,"Closing Legacy did not release suite playback");
    fixture::suite_pause=false;
    until(controller,"closing suite controller",[&]{return controller.ready_to_close();});

    gui::legacy_ui::Controller run([]{return true;});
    run.selected(true);run.select(F::legacy_practice_pitch,"800");run.suite_page(true);
    run.select(F::legacy_suite_mode,"live");
    clear_output();fixture::suite_fast=true;
    run.activate(C::legacy_suite_all);
    until(run,"rendering all Morse practice rates",[&]{
        return run.field(F::legacy_suite_status).text.starts_with("Completed");
    },60s);
    fixture::suite_fast=false;
    const auto pcm=recorded_output();
    check(!pcm.empty()&&!fixture::outputs&&run.enabled(C::legacy_suite_all),"All-rate suite did not complete");
    const auto rendered=legacy::render_morse_alphabet(0,800);
    check(rendered.pcm==pcm&&rendered.windows.size()==legacy::morse_practice_rates.size(),
          "Simulation differs from all-rate live practice output");
    std::stop_source cancelled;
    cancelled.request_stop();
    check(legacy::render_morse_alphabet(0,800,cancelled.get_token()).pcm.empty(),
          "Cancelled simulation rendered a new alphabet");
    check(run.field(F::legacy_transcript).text.empty(),"Local sidetone wrote into chat");
    run.close();until(run,"closing completed suite",[&]{return run.ready_to_close();});

    // Locate physical tone runs from the rendered audio. The independent
    // Morse table checks timing, letter order and rate changes.
    constexpr std::array<std::string_view,26> codes{".-","-...","-.-.","-..",".","..-.","--.","....","..",
        ".---","-.-",".-..","--","-.","---",".--.","--.-",".-.","...","-","..-","...-",".--","-..-","-.--","--.."};
    struct Run {std::size_t first,last;};
    std::vector<Run> marks;
    for(std::size_t i=0;i<pcm.size();++i)if(std::abs(pcm[i])>.01f) {
        if(marks.empty()||i-marks.back().last>40)marks.push_back({i,i});
        else marks.back().last=i;
    }
    std::size_t mark=0;
    std::vector<std::array<std::size_t,26>> letter_ends;
    std::vector<legacy::MorseAlphabetWindow> windows;
    for(const auto rate:legacy::morse_practice_rates) {
        const auto first_mark=mark;
        const auto dot=static_cast<std::size_t>(std::lround(9600./rate));
        std::array<std::size_t,26> ends{};
        for(std::size_t letter=0;letter<codes.size();++letter) {
            const auto code=codes[letter];
            for(std::size_t element=0;element<code.size();++element) {
                check(mark<marks.size(),"Suite omitted a Morse mark");
                const auto current=marks[mark++];
                const auto expected=dot*(code[element]=='-'?3:1);
                check(std::abs(static_cast<long long>(current.last-current.first+1)-static_cast<long long>(expected))<80,
                      "Suite generated an incorrect dot or dash duration");
                if(element>0||letter>0) {
                    const auto gap=current.first-marks[mark-2].last-1;
                    const auto expected_gap=dot*(element?1:3);
                    check(std::abs(static_cast<long long>(gap)-static_cast<long long>(expected_gap))<80,
                          "Suite generated an incorrect element or letter gap");
                } else if(!letter_ends.empty()) {
                    check(current.first-marks[mark-2].last>7200,"Suite omitted rate separation");
                }
                ends[letter]=current.last;
            }
        }
        letter_ends.push_back(ends);
        windows.push_back({rate,marks.at(first_mark).first,ends.back()+1});
    }
    check(mark==marks.size(),"Suite generated extra marks");
    struct Decoded {char letter;std::uint64_t sample;double carrier;};
    std::vector<Decoded> decoded;
    // Score the actual timed emissions as each block is processed, using
    // the independently measured tone boundaries. Never prime the browser.
    gui::legacy_ui::MorseSuiteLog report;
    report.start(800,false,"Rendered sidetone");
    report.begin_round(windows);
    legacy::MonitorSnapshot observed;
    observed.segment=observed.capture_segment=1;
    observed.sample_origin=legacy::MorsePractice::Clock::now();
    legacy::SignalBrowser browser(1,{},[&](legacy::Config config,std::string_view text,std::uint64_t sample) {
        observed.detections.push_back({config,std::string(text),false,sample});
        if(config.mode!=legacy::Mode::morse)return;
        for(char ch:text)if(ch!=' '&&ch!='\n'&&ch!='\r')decoded.push_back({ch,sample,config.carrier_hz});
    });
    auto feed=[&](std::span<const float> block) {
        browser.push(block);
        observed.sample_end+=block.size();
        report.observe(observed,*observed.sample_origin);
        observed.detections.clear();
    };
    for(std::size_t at=0;at<pcm.size();at+=400)
        feed(std::span(pcm).subspan(at,std::min<std::size_t>(400,pcm.size()-at)));
    const std::array<float,400> quiet{};
    for(int i=0;i<20;++i)feed(quiet);
    if(!report.complete()||report.error()||report.totals()!="15 passed · 0 failed")
        throw std::runtime_error("Incorrect all-rate Morse report\n"+report.text());
    const auto log=report.text();
    for(const auto rate:legacy::morse_practice_rates)
        check(log.find("Round 1 | "+std::to_string(rate)+" WPM | PASS | segment 1\n"
                       "Expected  ABCDEFGHIJKLMNOPQRSTUVWXYZ\nReceived  ABCDEFGHIJKLMNOPQRSTUVWXYZ\n")!=log.npos,
              "All-rate Morse log omitted a received alphabet");
    browser.flush();
    check(!browser.overloaded(),"Blind Morse suite exhausted signal search capacity");
    check(decoded.size()==26*letter_ends.size(),"Blind Morse suite lost or duplicated letters");
    std::size_t n=0;
    for(const auto& ends:letter_ends)for(std::size_t letter=0;letter<ends.size();++letter,++n) {
        const auto& got=decoded[n];
        if(got.letter!=char('A'+letter)||std::abs(got.carrier-800)>15||
           std::abs(static_cast<long long>(got.sample)-static_cast<long long>(ends[letter]))>400) {
            std::ostringstream error;
            error<<"Blind Morse suite rate="<<legacy::morse_practice_rates[n/26]<<" letter="<<char('A'+letter)
                 <<" got="<<got.letter<<" carrier="<<got.carrier<<" sample="<<got.sample<<" expected="<<ends[letter];
            throw std::runtime_error(error.str());
        }
    }
    // Feed the final real 60 WPM playback into an independent, untuned
    // Live RX controller. The input includes the preceding inter-rate
    // quiet and the final tail. No decoder configuration is passed to RX.
    const auto begin=letter_ends[letter_ends.size()-2].back()+1;
    std::vector<float> off_channel(pcm.begin()+static_cast<std::ptrdiff_t>(begin),pcm.end());
    replace_input({});
    fixture::suite_capture=true;
    gui::legacy_ui::Controller rx([]{return true;});
    rx.select(F::legacy_profile,"bpsk31");
    const auto profile=rx.field(F::legacy_profile).selected;
    const auto carrier=rx.field(F::legacy_carrier).text;
    check(profile=="bpsk31"&&carrier=="1500","Unexpected off-channel receiver tuning");
    constexpr unsigned width=530,height=322;
    rx.bitmap(height);rx.selected(true);
    until(rx,"opening off-channel Live RX",[]{return fixture::inputs==1;});
    replace_input(std::move(off_channel));
    bool found=false;
    auto next_snapshot=std::chrono::steady_clock::now();
    until(rx,"reading off-channel Morse waterfall labels",[&] {
        const auto now=std::chrono::steady_clock::now();
        if(now<next_snapshot)return false;
        next_snapshot=now+100ms;
        rx.activate(C::legacy_read_labels);
        const auto& labels=rx.field(F::legacy_labels);
        constexpr std::string_view header="Morse | 800 Hz | Unverified\n";
        for(const auto& span:labels.spans) {
            if(span.begin<header.size()||span.end>labels.text.size()||
               std::string_view(labels.text).substr(span.begin-header.size(),header.size())!=header)continue;
            std::string letters;
            for(char ch:std::string_view(labels.text).substr(span.begin,span.end-span.begin))
                if(ch!=' '&&ch!='\n'&&ch!='\r')letters+=ch;
            if(letters=="ABCDEFGHIJKLMNOPQRSTUVWXYZ")found=true;
        }
        rx.activate(C::legacy_read_labels);
        return found;
    },60s);
    check(rx.field(F::legacy_profile).selected==profile&&rx.field(F::legacy_carrier).text==carrier,
          "Blind off-channel decoding retuned Live RX");
    gui::BitmapImage image(width,height);
    rx.bitmap(height).paint(gui::full_bitmap_request(width,height,false,true),
        [&](unsigned x,unsigned y,gui::PixelBlock block){image.blit(x,y,block);});
    const auto& pixels=image.pixels();
    const int x800=int(std::lround(800.*(width-1)/4000));
    bool orange=false;
    for(unsigned y=9;y<height&&!orange;++y)for(int x=x800-12;x<=x800+12&&!orange;++x) {
        const auto p=3*(std::size_t(y)*width+unsigned(x));
        orange=unsigned_label(&pixels[p]);
    }
    check(orange,"Off-channel Morse annotation was absent from the Live RX bitmap");
    rx.close();until(rx,"closing off-channel receiver",[&]{return rx.ready_to_close();});
    fixture::suite_capture=false;
    clear_output();
}

// The mock routes actual playback PCM into a separate capture stream.
// With mode 2 it instead returns silence, so TX echo cannot stand in for RX.
void console_ft_slots() {
    using namespace datapump;using namespace gui;
    using F=ui::Field;using C=ui::Command;
    struct Reset {
        ~Reset() {
            fixture::timestamp_playback=false;fixture::first_playback_us=0;
            fixture::suite_loopback=0;fixture::suite_fast=false;
        }
    } reset;
    replace_input({});clear_output();
    fixture::suite_loopback=2;
    fixture::suite_fast=true;
    legacy_ui::Controller controller([]{return true;});
    controller.select(F::legacy_profile,"ft4");
    controller.selected(true);
    until(controller,"opening manual Console capture",[]{return fixture::inputs==1;});
    controller.edit(F::legacy_text,"CQ AB3PI EM10");
    const auto before=fixture::playback_starts.load();
    const auto pick_later_slot=[&] {
        const auto first=legacy::FtSlot::next(legacy::Mode::ft4,std::chrono::system_clock::now(),
            std::chrono::steady_clock::now(),legacy::FtParity::any,legacy::FtSlot::audio_lead);
        const auto parity=legacy::FtSlot::parity(legacy::Mode::ft4,first.boundary(legacy::Mode::ft4));
        const std::string wanted=parity==legacy::FtParity::even?"odd":"even";
        controller.select(F::legacy_ft_slot,wanted);
        check(controller.field(F::legacy_ft_slot).enabled&&controller.field(F::legacy_ft_slot).selected==wanted,
              "Console did not accept FT4 parity");
        return wanted;
    };
    // Cancelling a reservation should leave the same draft ready to retry.
    const auto wanted=pick_later_slot();
    controller.transmit();
    check(controller.field(F::legacy_duration).text.starts_with("Reserved ")&&
          controller.field(F::legacy_duration).text.ends_with("Z "+wanted),
          "Simplex Console ignored the selected FT4 period");
    controller.activate(C::legacy_transmit);
    check(controller.field(F::legacy_text).text=="CQ AB3PI EM10"&&fixture::playback_starts==before,
          "Cancelling a Console FT reservation played audio or removed the draft");
    const auto play_slot=[&](bool loopback) {
        const auto parity=pick_later_slot();
        fixture::first_playback_us=0;fixture::timestamp_playback=true;
        const auto starts=fixture::playback_starts.load();
        const auto captures=fixture::capture_starts.load();
        controller.transmit();
        const auto reserved=controller.field(F::legacy_duration).text;
        check(reserved.starts_with("Reserved ")&&reserved.ends_with("Z "+parity),
              "Console did not reserve the chosen FT4 period");
        until(controller,"playing the selected manual FT4 slot and resuming RX",[&] {
            return fixture::playback_starts>starts&&fixture::outputs==0&&fixture::inputs==1&&
                   controller.field(F::legacy_text).text.empty();
        },25s);
        const auto stamp=fixture::first_playback_us.load();
        check(stamp>0&&fixture::playback_starts==starts+1&&fixture::playback_had_input==loopback,
              "Console FT4 did not play once with the expected capture ownership");
        check(loopback||fixture::capture_starts>captures,
              "Simplex FT4 did not reopen capture after playback");
        const auto actual=std::chrono::system_clock::time_point{std::chrono::microseconds(stamp)};
        const auto boundary=legacy::FtSlot::boundary_at(legacy::Mode::ft4,actual);
        const auto actual_parity=legacy::FtSlot::parity(legacy::Mode::ft4,boundary);
        check(actual_parity==(parity=="even"?legacy::FtParity::even:legacy::FtParity::odd)&&
              std::chrono::abs(actual-boundary-legacy::FtSlot::offset(legacy::Mode::ft4))<750ms,
              "Console FT4 audio missed the chosen UTC period");
    };
    play_slot(false);
    controller.edit(F::legacy_text,"CQ AB3PI EM10");
    controller.suite_page(true);
    controller.select(F::legacy_suite_mode,"live");
    controller.suite_page(false);
    until(controller,"opening live loopback capture",[]{return fixture::inputs==1;});
    play_slot(true);
    controller.close();
    until(controller,"closing FT slot controller",[&]{return controller.ready_to_close();});
}

void console_loopback() {
    using namespace datapump::gui;
    using F=ui::Field;using C=ui::Command;
    struct Reset {
        ~Reset() {
            fixture::suite_loopback=0;fixture::suite_fast=false;fixture::suite_pause=false;
            fixture::pause_after_block=false;fixture::fail_after_block=false;
            std::lock_guard lock(fixture::mutex);
            fixture::loopback_position=0;fixture::loopback_audio.clear();
        }
    } reset;
    clear_output();replace_input({});
    fixture::suite_loopback=1;
    legacy_ui::Controller controller([]{return true;});
    controller.set_devices({{"mic","Console microphone"},{"speakers","Console speakers"}});
    controller.select(F::legacy_device,"mic");
    controller.select(F::legacy_practice_device,"speakers");
    controller.select(F::legacy_profile,"bpsk125");
    controller.select(F::legacy_mono,"right");
    controller.select(F::legacy_volume,"175");
    controller.suite_page(true);
    controller.select(F::legacy_suite_mode,"live");
    controller.suite_page(false);
    controller.selected(true);
    until(controller,"opening Console loopback capture",[]{return fixture::inputs==1;});
    const auto capture_starts=fixture::capture_starts.load();
    const auto playback_starts=fixture::playback_starts.load();
    constexpr std::string_view message="CQ TEST";
    controller.edit(F::legacy_text,std::string(message));controller.transmit();
    const auto has_message=[&](bool transmitted) {
        const auto& transcript=controller.field(F::legacy_transcript);
        return std::ranges::any_of(transcript.spans,[&](const auto& span) {
            return span.transmitted==transmitted&&span.end<=transcript.text.size()&&
                std::string_view(transcript.text).substr(span.begin,span.end-span.begin).find(message)!=std::string_view::npos;
        });
    };
    until(controller,"decoding Console playback through capture",[&]{
        return fixture::playback_starts>playback_starts&&fixture::outputs==0&&
            has_message(true)&&has_message(false)&&controller.command_label()=="Run loopback";
    },25s);
    check(fixture::playback_had_input&&fixture::inputs==1&&fixture::capture_starts==capture_starts,
          "Console loopback did not retain the capture stream through playback");
    check(fixture::gain==1.75&&fixture::channels==datapump::audio::ChannelMode::right_mono,
          "Console loopback lost the selected gain or channel");
    {
        std::lock_guard lock(fixture::mutex);
        check(fixture::capture_device=="mic"&&fixture::playback_device=="speakers",
              "Console loopback used the wrong audio devices");
    }
    check(controller.field(F::legacy_text).text.empty(),"Completed loopback did not clear the sent draft");

    // A microphone returning silence must not generate an RX copy of the
    // transmitted text. Keep the input running and inspect direction spans.
    controller.activate(C::legacy_clear_received);
    controller.select(F::legacy_practice_device,"follow-audio");
    fixture::suite_loopback=2;
    const auto silent_start=fixture::playback_starts.load();
    controller.edit(F::legacy_text,std::string(message));controller.transmit();
    until(controller,"completing silent Console loopback",[&] {
        return fixture::playback_starts>silent_start&&fixture::outputs==0&&
            has_message(true)&&controller.command_label()=="Run loopback";
    },25s);
    {
        std::lock_guard lock(fixture::mutex);
        check(fixture::playback_device=="mic"&&fixture::channels==datapump::audio::ChannelMode::right_mono,
              "Console loopback did not return to the shared device and channel");
    }
    const auto settle=std::chrono::steady_clock::now()+500ms;
    until(controller,"checking silent loopback",[&]{return std::chrono::steady_clock::now()>=settle;});
    check(!has_message(false)&&fixture::inputs==1,
          "Silent Console input was reported as decoded reception");

    // Pause after a real block has been generated, then cancel while output
    // is still open. The submitted draft must survive the interrupted send.
    controller.activate(C::legacy_clear_received);
    fixture::pause_after_block=true;
    controller.edit(F::legacy_text,std::string(message));controller.transmit();
    until(controller,"pausing a partially generated loopback",[]{return fixture::suite_blocked.load();});
    check(fixture::playback_had_input&&controller.command_label()=="Cancel",
          "Cancelled loopback did not start with live capture");
    controller.activate(C::legacy_transmit);
    until(controller,"cancelling Console loopback",[&] {
        return fixture::outputs==0&&fixture::inputs==1&&controller.command_label()=="Run loopback";
    });
    fixture::suite_pause=false;
    check(controller.field(F::legacy_text).text==message&&!has_message(false),
          "Cancelled loopback committed the draft or fabricated reception");

    // Fail after the first generated block. A completed TX summary or draft
    // removal would falsely imply that the playback device drained.
    fixture::fail_after_block=true;
    const auto failed_start=fixture::playback_starts.load();
    controller.edit(F::legacy_text,std::string(message));controller.transmit();
    until(controller,"reporting a Console playback failure",[&] {
        return fixture::playback_starts>failed_start&&fixture::outputs==0&&
            controller.field(F::legacy_status).text.find("Fixture playback failure")!=std::string::npos;
    });
    check(controller.field(F::legacy_text).text==message&&!has_message(false),
          "Failed loopback committed the draft or fabricated reception");

    // Switching back to Simulation restores ordinary simplex transmission.
    controller.suite_page(true);
    controller.select(F::legacy_suite_mode,"simulation");
    controller.suite_page(false);
    const auto simplex_start=fixture::playback_starts.load();
    controller.transmit();
    until(controller,"recovering to simplex after output failure",[&] {
        return fixture::playback_starts>simplex_start&&fixture::outputs==0&&
            fixture::inputs==1&&controller.field(F::legacy_text).text.empty()&&
            controller.command_label()=="Transmit";
    });
    check(!fixture::playback_had_input,"Recovered simplex transmission kept capture open during playback");

    controller.close();
    until(controller,"closing Console loopback",[&]{return controller.ready_to_close();});
    check(!fixture::inputs&&!fixture::outputs,"Console loopback left audio open");
}

// Exercise the same controller's untuned Live RX input while the practice
// output runs. The microphone supplies actual PCM in real-time blocks.
void morse_suite_reporting() {
    using namespace datapump::gui;
    using F=ui::Field;using C=ui::Command;
    TemporaryKeys directory;
    struct Reset {
        ~Reset() {
            fixture::suite_loopback=0;fixture::suite_fast=false;
            std::lock_guard lock(fixture::mutex);
            fixture::loopback_position=0;fixture::loopback_audio.clear();
        }
    } reset;
    clear_output();replace_input({});
    fixture::suite_loopback=1;fixture::suite_fast=true;
    {
        std::lock_guard lock(fixture::mutex);
        fixture::loopback_position=0;fixture::loopback_audio.clear();
    }
    legacy_ui::Controller controller([]{return true;});
    controller.selected(true);controller.suite_page(true);
    controller.select(F::legacy_suite_mode,"live");
    controller.select(F::legacy_practice_pitch,"800");
    until(controller,"starting Morse suite microphone",[]{return fixture::inputs==1;});
    controller.activate(C::legacy_suite_60);
    until(controller,"scoring a looped-back Morse alphabet",[&] {
        return controller.field(F::legacy_suite_status).text.starts_with("Completed");
    },25s);
    const auto log=controller.field(F::legacy_suite_log).text;
    constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    const auto first=log.find(alphabet);
    check(controller.field(F::legacy_suite_received).text.find(alphabet)!=std::string::npos,
          "Live loopback did not display actual decoded reception");
    if(!(log.find("PASS")!=log.npos&&log.find("60 WPM")!=log.npos&&
          log.find("Expected")!=log.npos&&log.find("Received")!=log.npos&&
          first!=log.npos&&log.find(alphabet,first+alphabet.size())!=log.npos))
        throw std::runtime_error("Incorrect Morse receive report\n"+log);
    const auto settle=std::chrono::steady_clock::now()+300ms;
    until(controller,"checking stable Morse report",[&]{return std::chrono::steady_clock::now()>=settle;});
    check(controller.field(F::legacy_suite_log).text==log,"Completed Morse log changed after polling");

    const auto request_save=[&] {
        controller.activate(C::legacy_suite_save);
        const auto services=controller.take_services();
        const auto found=std::ranges::find(services,ui::ServiceKind::save_file,&ui::ServiceRequest::kind);
        check(found!=services.end(),"Morse log did not request a save destination");
        return found->id;
    };
    const auto path=directory.path/"morse-report.txt";
    const auto read=[&] {
        std::ifstream file(path,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file),{});
    };
    auto id=request_save();
    controller.complete_service({id,false,path.string(),{},true});
    const auto completions=controller.take_service_completions();
    check(completions.size()==1&&completions[0].id==id&&completions[0].error.empty(),
          "Morse export did not acknowledge the write");
    const auto saved=read();
    check(saved==log,"Saved Morse report omitted the displayed log");
    // Distinguish an exclusive-create failure from rewriting identical bytes.
    {std::ofstream file(path,std::ios::binary|std::ios::app);file<<"existing file marker\n";}
    const auto existing=read();
    id=request_save();
    controller.complete_service({id,false,path.string(),{}});
    check(read()==existing,"Saving the Morse log overwrote an existing file");
    id=request_save();
    controller.complete_service({id,true,{},{}});
    check(read()==existing,"Cancelling Morse log save changed the file");
    // Changing conditions must not append a new event to the last report.
    controller.select(F::legacy_suite_mode,"simulation");
    controller.activate(C::legacy_suite_all);
    const auto& simulation_log=controller.field(F::legacy_suite_log).text;
    check(simulation_log.find("Morse Simulation")!=simulation_log.npos&&
          simulation_log.find("Live RX")==simulation_log.npos&&simulation_log.find(alphabet)==simulation_log.npos&&
          controller.field(F::legacy_suite_received).text.empty(),"All retained a previous live test");
    controller.activate(C::legacy_suite_stop);
    controller.select(F::legacy_suite_mode,"live");
    controller.activate(C::legacy_suite_60);
    const auto& live_log=controller.field(F::legacy_suite_log).text;
    check(live_log.find("Morse Live RX")!=live_log.npos&&live_log.find("Simulation")==live_log.npos&&
          live_log.find("Audio cable")==live_log.npos,"A live test retained simulated conditions");
    controller.activate(C::legacy_suite_stop);
    controller.close();
    until(controller,"closing Morse report controller",[&]{return controller.ready_to_close();});

    // Silence is a genuine captured signal with no decoded letters. A failed
    // round must be logged and the next round must start until Stop is used.
    fixture::suite_loopback=2;clear_output();
    legacy_ui::Controller repeat([]{return true;});
    repeat.selected(true);repeat.suite_page(true);
    repeat.select(F::legacy_suite_mode,"live");
    until(repeat,"starting silent suite microphone",[]{return fixture::inputs==1;});
    repeat.toggle(F::legacy_suite_test_to_fail,true);
    repeat.activate(C::legacy_suite_60);
    until(repeat,"waiting for two failed Morse rounds",[&] {
        const auto& text=repeat.field(F::legacy_suite_log).text;
        const auto failure=text.find("FAIL");
        return failure!=text.npos&&text.find("FAIL",failure+4)!=text.npos;
    },35s);
    check(repeat.enabled(C::legacy_suite_stop),"Test to Fail stopped on its first failure");
    repeat.activate(C::legacy_suite_stop);
    const auto stopped=repeat.field(F::legacy_suite_log).text;
    check(repeat.field(F::legacy_suite_status).text.starts_with("Stopped")&&
          stopped.find("FAIL")!=stopped.npos&&stopped.find("60 WPM")!=stopped.npos,
          "Stopping Test to Fail discarded its failed rounds");
    const auto stopped_at=std::chrono::steady_clock::now()+300ms;
    until(repeat,"checking stopped Morse suite",[&]{return std::chrono::steady_clock::now()>=stopped_at;});
    check(repeat.field(F::legacy_suite_log).text==stopped&&!fixture::outputs,
          "Morse Test to Fail restarted after Stop");
    repeat.close();
    until(repeat,"closing repeated Morse report",[&]{return repeat.ready_to_close();});
    clear_output();
}
void exercise_verified_replay(datapump::gui::legacy_ui::Controller& rx,std::string_view expected_profile) {
    using namespace datapump::gui;
    using F=ui::Field;using C=ui::Command;
    const auto profile=rx.field(F::legacy_profile).selected;
    const auto carrier=rx.field(F::legacy_carrier).text;
    check(rx.field(F::legacy_history_scroll).scroll.position>0&&
          rx.bitmap_caption().find("Replay 1.5")!=std::string::npos,
          "Verification did not start replay at the original words");
    check(profile==expected_profile&&std::abs(std::stod(carrier)-1500)<1,
          "Automatic replay retuned the receiver");
    rx.seek_history(5);
    check(rx.field(F::legacy_history_scroll).scroll.position==5&&
          rx.bitmap_caption().find("Replay 1.5")==std::string::npos,
          "Manual scrolling did not cancel replay");
    rx.activate(C::legacy_live);
    check(rx.field(F::legacy_history_scroll).scroll.position==0,"Live did not cancel replay");

    // Capture can advance between polls, so search the painted check at its
    // current position. The position depends on decoder and input timing.
    constexpr unsigned width=530,height=322;
    std::optional<std::pair<unsigned,unsigned>> target;
    std::uint64_t revision=0;
    until(rx,"finding the blue verification check",[&] {
        BitmapImage image(width,height);
        rx.bitmap(height).paint(full_bitmap_request(width,height,false,true),
            [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        target=checkmark_at(image);
        revision=rx.bitmap_revision();
        return target.has_value();
    },5s);
    rx.pointer(target->first,target->second,width,height,true,revision);
    check(rx.field(F::legacy_history_scroll).scroll.position>0&&
          rx.bitmap_caption().find("Replay 1.5")!=std::string::npos,
          "Clicking the verification check did not replay its message");
    check(rx.field(F::legacy_profile).selected==profile&&rx.field(F::legacy_carrier).text==carrier,
          "Clicking the verification check retuned the receiver");
    rx.bitmap(height);
    rx.pointer(100,120,width,height,true,rx.bitmap_revision(),true);
    check(rx.field(F::legacy_profile).selected==profile&&rx.field(F::legacy_carrier).text==carrier&&
          rx.bitmap_caption().find("Replay 1.5")!=std::string::npos,
          "Moving the pressed check dragged the carrier on the replay frame");
    rx.activate(C::legacy_live);
    check(rx.field(F::legacy_history_scroll).scroll.position==0&&
          rx.bitmap_caption().find("Replay 1.5")==std::string::npos,
          "Live did not cancel the repeated replay");
}

void buffered_practice(datapump::gui::legacy_ui::Controller& controller) {
    using datapump::legacy::MorsePractice;
    // Both edges of each tap are queued before the first request. A release
    // must not cancel a tap that hasn't started to sound. Check the nominal
    // 5 ms callback and a device that requests 64 ms at once.
    for(const auto frames:{40u,512u}) {
        clear_output();fixture::pause_sidetone=true;fixture::sidetone_frames=frames;
        MorsePractice practice;practice.configure(20,800);practice.start_audio("speakers");
        until(controller,"pausing practice before playback",[&]{return fixture::sidetone_paused.load();});
        const auto at=MorsePractice::Clock::now()-1s;
        practice.key(true,at);practice.key(false,at+60ms);
        practice.key(true,at+120ms);practice.key(false,at+300ms);
        practice.element(false,at+360ms);practice.element(true,at+360ms);
        // The pair above sounds through 660 ms. Preserve the deliberate
        // pause until 900 ms even though the whole batch arrives late.
        practice.element(false,at+900ms);
        fixture::pause_sidetone=false;
        until(controller,"playing queued practice marks",[&]{return recorded_output().size()>=8000;});
        practice.stop_audio();
        const auto audio=recorded_output();
        const auto tone=[&](unsigned begin,unsigned end) {
            const auto samples=std::span(audio).subspan(begin,end-begin);
            return std::ranges::any_of(samples,[](float v){return std::abs(v)>.04f;});
        };
        check(tone(40,440)&&!tone(520,920)&&tone(1000,2360)&&!tone(2440,2840)&&
              tone(2920,3320)&&!tone(3400,3800)&&tone(3880,5240)&&!tone(5320,7160)&&
              tone(7240,7640)&&!tone(7720,8000),
              "Buffered practice lost a tap, an explicit element or its inter-element gap");
        // At 60 WPM the squeeze has already entered its dash when the
        // operator lets go, even if the device has not requested PCM yet.
        clear_output();fixture::pause_sidetone=true;
        practice.clear();practice.configure(60,800);
        practice.select_keyer(datapump::legacy::MorseKeyer::iambic_a);
        practice.start_audio("speakers");
        until(controller,"buffering a squeeze",[&]{return fixture::sidetone_paused.load();});
        const auto squeeze=MorsePractice::Clock::now()-200ms;
        practice.paddle(false,true,squeeze);practice.paddle(true,true,squeeze);
        practice.paddle(false,false,squeeze+50ms);practice.paddle(true,false,squeeze+50ms);
        fixture::pause_sidetone=false;
        until(controller,"playing the squeeze",[&]{return recorded_output().size()>=1440;});
        practice.tick();
        practice.stop_audio();
        const auto keyed=recorded_output();
        auto sounding=[&](unsigned begin,unsigned end) {
            return std::ranges::any_of(std::span(keyed).subspan(begin,end-begin),
                                       [](float v){return std::abs(v)>.04f;});
        };
        check(sounding(32,144)&&!sounding(200,320)&&sounding(352,480)&&sounding(680,800)&&
              !sounding(840,1440),"Delayed playback collapsed a 60 WPM squeeze");
        if(practice.text()!="A")throw std::runtime_error("Buffered squeeze readout at "+
            std::to_string(frames)+" frames was ["+practice.text()+"] marks ["+practice.marks()+"]");
    }
    fixture::sidetone_frames=40;clear_output();
    // A late playback callback during a word space must remain in the
    // elapsed time. Counting generated samples alone would erase this gap.
    MorsePractice practice;
    practice.configure(20,800);practice.start_audio("speakers");
    practice.start_sending_check("E E "+std::string(1500,'T'));
    practice.element(false);
    until(controller,"scoring the first practice dot",[&] {
        practice.tick();return practice.sending_check().next==2;
    });
    fixture::pause_sidetone=true;
    until(controller,"pausing the sending clock",[&]{return fixture::sidetone_paused.load();});
    std::this_thread::sleep_for(230ms);
    practice.element(false);
    fixture::pause_sidetone=false;
    until(controller,"including the paused callback in the score",[&] {
        practice.tick();return practice.sending_check().next==4;
    });
    const auto report=practice.sending_check();
    check(report.elapsed_samples>=3600&&!report.errors&&!report.passed,"A delayed device inflated sending speed");
    practice.stop_audio();
    check(practice.sending_check().interrupted,"Closing the sidetone device preserved an active check");
    clear_output();
}
void automatic_practice_display() {
    using namespace datapump::gui;
    using datapump::legacy::MorsePractice;
    struct Symbol {char letter;std::string_view marks;};
    constexpr Symbol alphabet[]={{'C',"-.-."},{'Q',"--.-"},{'S',"..."},{'O',"---"},{'E',"."},{'T',"-"}};
    struct Exercise {std::string_view message;int wpm;bool hesitant=false;};
    for(const auto& [message,wpm,hesitant]:{Exercise{"CQ",12},Exercise{"SOS",40},
            Exercise{"S",8,true},Exercise{"CQ S EEE",12,true},Exercise{"CQ TEST S",12,true},
            Exercise{"CQSSSEEE",12,true},Exercise{"CQ SSS EEE SSS",15,true}}) {
        // Render real straight-key events on a virtual clock. Feed the
        // resulting PCM to the same monitor and waterfall used by practice.
        MorsePractice key;key.configure_auto(700);
        const auto start=MorsePractice::Clock::time_point{1s};
        const auto dot=std::chrono::microseconds(1200000/wpm);
        std::vector<float> pcm;
        std::vector<std::size_t> ends;
        key.observe([&](std::span<const float> block,std::uint32_t rate,auto) {
            if(block.empty())return;
            check(rate==8000,"Practice generated an unexpected sample rate");
            pcm.insert(pcm.end(),block.begin(),block.end());
        },start);
        auto at=start+500ms;
        const auto wait=[&](auto duration) {
            const auto end=at+duration;
            while(at<end) {at=std::min(at+10ms,end);key.tick(at);}
        };
        for(char ch:message) {
            if(ch==' ') {wait(4*dot);continue;} // Three dots already elapsed.
            const auto symbol=std::ranges::find(alphabet,ch,&Symbol::letter);
            check(symbol!=std::end(alphabet),"Unknown practice test symbol");
            for(std::size_t i=0;i<symbol->marks.size();++i) {
                key.key(true,at);
                wait(dot*(symbol->marks[i]=='-'?3:1));
                key.key(false,at);
                // Only the S is hesitant. Test both a cold start and
                // continuous practice after the clock has learned CQ.
                if(i+1<symbol->marks.size())wait(hesitant&&ch=='S'?dot*(i?21:18)/10:dot);
            }
            ends.push_back(static_cast<std::size_t>(
                std::chrono::duration_cast<std::chrono::microseconds>(at-start).count()*8000/1000000));
            wait(3*dot);
        }
        // Continuous silent practice renders every poll. One call after
        // a stall of more than two seconds intentionally resets the audio.
        for(int i=0;i<=20;++i)key.tick(at+i*100ms);
        check(key.text()==message,"Automatic practice lost straight-key text");
        check(key.estimated_wpm()>0&&std::abs(key.estimated_wpm()-wpm)<2,
              "Automatic practice failed to learn the operator speed");

        legacy_ui::PracticeDisplay display;
        display.start(700,1);
        display.plot.viewport(384);
        const auto send=display.monitor.timed_observer();
        send({},8000,start);
        constexpr std::size_t block_size=400;
        const auto deadline=std::chrono::steady_clock::now()+20s;
        for(std::size_t pos=0;pos<pcm.size();) {
            const auto count=std::min(block_size,pcm.size()-pos);
            pos+=count;
            send(std::span(pcm).subspan(pos-count,count),8000,start+std::chrono::microseconds(pos*125));
            // Keep the virtual producer within half a second of the native
            // worker so a busy test host cannot overflow its capture queue.
            while(display.plot.history_size()*legacy_ui::Waterfall::row_samples+4000<pos) {
                display.poll();
                check(std::chrono::steady_clock::now()<deadline,"Practice monitor failed to drain");
                std::this_thread::sleep_for(1ms);
            }
            display.poll();
        }
        // A live cable retains the right halves of both converter filters.
        // Count only rows whose entire FFT and lookahead have arrived.
        using datapump::audio::Resampler;
        const auto lookahead=static_cast<std::size_t>(std::ceil(8000*(
            Resampler::source_support_seconds(8000,48000,false)+
            Resampler::source_support_seconds(48000,8000,false))));
        const auto rows=(pcm.size()-lookahead)/legacy_ui::Waterfall::row_samples-1;
        while(display.decoded!=message||display.plot.history_size()<rows) {
            display.poll();
            if(std::chrono::steady_clock::now()>=deadline)
                throw std::runtime_error("Practice waterfall expected ["+std::string(message)+"] at "+
                    std::to_string(wpm)+" WPM, got ["+display.decoded+"] after "+
                    std::to_string(display.plot.history_size())+" rows from "+std::to_string(pcm.size())+
                    " samples, "+display.caption());
            std::this_thread::sleep_for(1ms);
        }
        constexpr unsigned width=800,height=384;
        BitmapImage image(width,height);
        display.plot.source().paint(full_bitmap_request(width,height,false,true),
            [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        // Each decoded character is attached to its original mark end.
        // Allow a few spectrum hops for the detector's edge estimate.
        for(const auto end:ends) {
            const int expected=9+int((pcm.size()-end)/legacy_ui::Waterfall::row_samples);
            bool found=false;
            for(int y=std::max(9,expected-16);y<std::min(int(height),expected+17)&&!found;++y)
                for(unsigned x=130;x<=152&&!found;++x) {
                    const auto hit=display.plot.hit(x,y,width,height);
                    if(!hit||hit->text!=message||hit->config.mode!=datapump::legacy::Mode::morse)continue;
                    const auto& pixels=image.pixels();
                    // The hit can be on the black backing between glyphs.
                    // Check the nearby strip for the actual orange lettering.
                    for(unsigned yy=std::max(9,y-12);yy<std::min(height,unsigned(y+13))&&!found;++yy)
                        for(unsigned xx=130;xx<=152&&!found;++xx) {
                            const auto p=3*(std::size_t(yy)*width+xx);
                            found=unsigned_label(&pixels[p]);
                        }
                }
            check(found,"Practice label was missing from its original audio");
        }
        send({},0,start+std::chrono::microseconds(pcm.size()*125));
        display.stop();
    }
}
void paddle_practice_display() {
    using namespace datapump::gui;
    using datapump::legacy::MorseKeyer;
    using datapump::legacy::MorsePractice;
    MorsePractice key;
    key.configure(12,700);
    key.select_keyer(MorseKeyer::iambic_a);
    const auto start=MorsePractice::Clock::time_point{1s};
    constexpr auto dot=100ms;
    auto now=start;
    std::vector<float> pcm;
    key.observe([&](std::span<const float> block,std::uint32_t rate,auto) {
        if(block.empty())return;
        check(rate==8000,"Paddle practice generated an unexpected sample rate");
        pcm.insert(pcm.end(),block.begin(),block.end());
    },start);
    const auto wait=[&](auto duration) {
        const auto end=now+duration;
        while(now<end) {now=std::min(now+10ms,end);key.tick(now);}
    };
    wait(500ms);
    struct Symbol {char letter;std::string_view marks;};
    constexpr Symbol alphabet[]={{'C',"-.-."},{'Q',"--.-"},{'T',"-"},{'E',"."},{'S',"..."}};
    constexpr std::string_view message="CQ TEST";
    for(const char ch:message) {
        if(ch==' ') {wait(4*dot);continue;}
        const auto symbol=std::ranges::find(alphabet,ch,&Symbol::letter);
        check(symbol!=std::end(alphabet),"Unknown paddle practice symbol");
        if(ch=='S') {
            // One held dot paddle produces the three elements.
            key.paddle(false,true,now);
            wait(4*dot+dot/2);
            key.paddle(false,false,now);
            wait(dot/2);
        } else {
            for(std::size_t i=0;i<symbol->marks.size();++i) {
                const bool dash=symbol->marks[i]=='-';
                key.paddle(dash,true,now);
                wait(10ms);
                key.paddle(dash,false,now);
                wait(dot*(dash?3:1)-10ms);
                if(i+1<symbol->marks.size())wait(dot);
            }
        }
        wait(3*dot);
    }
    wait(2s);
    check(key.text()==message,"Paddle timing readout did not complete the practice phrase");

    legacy_ui::PracticeDisplay display;
    display.start(700,1);
    display.plot.viewport(384);
    const auto send=display.monitor.timed_observer();
    send({},8000,start);
    const auto deadline=std::chrono::steady_clock::now()+20s;
    for(std::size_t pos=0;pos<pcm.size();) {
        const auto count=std::min<std::size_t>(400,pcm.size()-pos);
        pos+=count;
        send(std::span(pcm).subspan(pos-count,count),8000,start+std::chrono::microseconds(pos*125));
        while(display.plot.history_size()*legacy_ui::Waterfall::row_samples+4000<pos) {
            display.poll();
            check(std::chrono::steady_clock::now()<deadline,"Paddle monitor failed to drain");
            std::this_thread::sleep_for(1ms);
        }
        display.poll();
    }
    while(display.decoded!=message) {
        display.poll();
        if(std::chrono::steady_clock::now()>=deadline)
            throw std::runtime_error("Paddle cable monitor expected ["+std::string(message)+"] got ["+
                                     display.decoded+"], "+display.caption());
        std::this_thread::sleep_for(1ms);
    }
    send({},0,start+std::chrono::microseconds(pcm.size()*125));
    display.stop();
}
void sidetone_device() {
    using namespace datapump::gui;
    using F=ui::Field;using C=ui::Command;
    clear_output();fixture::accelerated=false;
    // The mock capture lease is unavailable. Practice uses only the local
    // playback route that the operator explicitly selects.
    legacy_ui::Controller controller([]{return false;});
    controller.selected(true);buffered_practice(controller);
    const auto& speeds=controller.field(F::legacy_practice_wpm);
    check(speeds.selected=="auto"&&!speeds.options.empty()&&speeds.options.front().id=="auto",
          "Morse practice did not default to Auto");
    automatic_practice_display();
    paddle_practice_display();
    controller.practice_page(true);
    controller.set_devices({{"speakers","Practice speakers"}});
    controller.select(F::legacy_device,"speakers");
    controller.select(F::legacy_mono,"right");
    controller.set_devices({{"speakers","Practice speakers"}});
    const auto& route=controller.field(F::legacy_practice_device);
    check(route.selected=="follow-audio"&&std::ranges::count(route.options,"follow-audio",&ui::Option::id)==1,
          "Device enumeration dropped or duplicated the practice follow option");
    controller.select(F::legacy_practice_pitch,"800");
    controller.select(F::legacy_practice_wpm,"20");
    // Exercise the real monitor, including its acquisition threshold. No
    // playback or microphone is needed to see and decode the practice tone.
    auto wait=[&](auto duration) {
        const auto end=std::chrono::steady_clock::now()+duration;
        until(controller,"advancing practice",[&]{return std::chrono::steady_clock::now()>=end;});
    };
    auto send_sos=[&] {
        wait(300ms);
        for(const std::string marks:{"...","---","..."}) {
            for(char mark:marks) {
                controller.activate(C::legacy_practice_key);
                wait(mark=='-'?180ms:60ms);
                controller.activate(C::legacy_practice_release);
                wait(60ms);
            }
            wait(120ms);
        }
        until(controller,"decoding practice through the browser",[&]{
            return controller.field(F::legacy_practice_decoded).text.find("SOS")!=std::string::npos;
        });
    };
    send_sos();
    check(controller.field(F::legacy_practice_text).text=="SOS"&&
          controller.field(F::legacy_transcript).text.empty()&&!fixture::outputs&&!fixture::inputs,
          "Practice used physical audio or leaked into radio traffic");
    BitmapImage image(800,384);
    controller.practice_bitmap().paint(full_bitmap_request(800,384,false,true),
        [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
    const auto& rgb=image.pixels();
    bool label=false;
    for(std::size_t i=0;i<rgb.size();i+=3) {
        const auto x=i/3%800;
        if(x>=140&&x<=180&&unsigned_label(&rgb[i]))label=true;
    }
    check(label,"No decoded CW label near the practice tone");
    controller.activate(C::legacy_practice_clear);
    wait(200ms);
    check(controller.field(F::legacy_practice_decoded).text.empty()&&
          controller.field(F::legacy_practice_text).text.empty()&&!controller.field(F::legacy_practice_scroll).scroll.maximum,
          "Clear practice retained old audio or a decoded message");
    const auto example=[&](bool sound) {
        controller.edit(F::legacy_practice_example,"Cq test");
        check(controller.field(F::legacy_practice_preview).text=="-.-. --.- / - . ... -"&&
              controller.enabled(C::legacy_practice_transmit),"Practice example preview or availability");
        const auto before=recorded_output().size();
        controller.activate(C::legacy_practice_transmit);
        check(controller.command_label(C::legacy_practice_transmit)=="Stop"&&
              controller.field(F::legacy_practice_decoded).text.empty(),"Practice copied the example into reception");
        until(controller,"decoding the typed practice example",[&] {
            return controller.field(F::legacy_practice_decoded).text=="CQ TEST"&&
                   controller.command_label(C::legacy_practice_transmit)=="Transmit";
        });
        check(controller.field(F::legacy_practice_text).text=="CQ TEST"&&
              controller.command_label(C::legacy_practice_transmit)=="Transmit"&&
              controller.field(F::legacy_practice_example).text=="Cq test"&&
              controller.field(F::legacy_transcript).text.empty()&&!fixture::inputs,
              "Practice lost its draft or crossed into chat");
        const auto output=recorded_output();
        if(sound)check(output.size()>before+16000&&
              std::ranges::count_if(std::span(output).subspan(before),[](float x){return std::abs(x)>.04f;})>4000,
              "The example did not reach the selected sidetone output");
        else check(output.size()==before&&!fixture::outputs,"Silent example opened an output");
    };
    example(false);
    controller.activate(C::legacy_practice_clear);
    controller.toggle(F::legacy_practice_audio,true);
    until(controller,"opening the practice output",[&]{return fixture::outputs==1;});
    {std::lock_guard lock(fixture::mutex);check(fixture::device=="speakers","Practice opened the wrong output");}
    check(fixture::interactive&&fixture::channels==datapump::audio::ChannelMode::right_mono,
          "Practice lost the shared playback channel or interactive key feedback");
    controller.activate(C::legacy_practice_key);
    const auto pressed=recorded_output().size();
    until(controller,"generating local sidetone",[&] {
        const auto audio=recorded_output();
        return std::ranges::count_if(audio,[](auto v){return std::abs(v)>.04;})>=600;
    });
    // Simulate an output callback that is late while the key is held.
    // Once the tone is already sounding, release must not replay the stall.
    fixture::pause_sidetone=true;
    until(controller,"holding a sidetone callback",[&]{return fixture::sidetone_paused.load();});
    wait(35ms);
    controller.activate(C::legacy_practice_release);
    const auto released=recorded_output().size();
    fixture::pause_sidetone=false;
    until(controller,"silencing the local key",[&] {
        const auto audio=recorded_output();
        return audio.size()>released+800&&std::ranges::all_of(std::span(audio).last(400),[](auto v){return v==0;});
    });
    controller.practice_page(false);
    check(fixture::outputs==0&&!fixture::inputs&&!controller.field(F::legacy_practice_audio).checked&&
          controller.field(F::legacy_transcript).text.empty(),"A practice mark entered chat or outlived its page");
    const auto audio=recorded_output();
    // Count generated PCM, independently of how long this machine takes to
    // service each 5 ms mock callback. Allow an in-flight block and the ramp.
    const auto audible=[](float value){return std::abs(value)>.003f;};
    const auto first=std::ranges::find_if(audio,audible);
    const auto last=std::ranges::find_if(audio|std::views::reverse,audible);
    check(first!=audio.end()&&std::size_t(first-audio.begin())<=pressed+80,
          "Practice added more than 10 ms of queued audio at key down");
    const auto last_sample=std::size_t(last.base()-audio.begin());
    if(last_sample>released+80)
        throw std::runtime_error("Practice exceeded the 80 sample key-up allowance with "+
                                 std::to_string(last_sample-released)+" queued samples");
    double tone=0,quadrature=0;
    for(std::size_t i=0;i<audio.size();++i) {
        const auto angle=i*2*std::numbers::pi/10.;
        tone+=audio[i]*std::cos(angle);quadrature+=audio[i]*std::sin(angle);
    }
    check(std::hypot(tone,quadrature)>20,"Practice playback did not use the selected pitch");
    controller.practice_page(true);controller.activate(C::legacy_practice_clear);
    controller.toggle(F::legacy_practice_audio,true);
    until(controller,"reopening practice with sidetone",[&]{return fixture::outputs==1;});
    // Check the output callback itself. The status field alone cannot prove
    // that a held or released arrow made it through the sidetone queue.
    auto expect_sound=[&](bool sounding) {
        const auto start=recorded_output().size();
        until(controller,"waiting for practice arrow audio",[&]{return recorded_output().size()>=start+480;});
        const auto samples=recorded_output();
        const auto tail=std::span(samples).last(240);
        const auto loud=std::ranges::count_if(tail,[](float v){return std::abs(v)>.04f;});
        check(sounding?loud>100:loud==0,"Practice arrow did not control the local sidetone");
    };
    auto up=[&](bool pressed) {check(controller.practice_key({ui::Key::up},pressed,false),"Up was not consumed");};
    up(true);expect_sound(false);
    up(false);expect_sound(true);
    up(true);expect_sound(false);
    up(false);expect_sound(true);
    controller.release_practice_keys();expect_sound(false);
    controller.select(F::legacy_practice_keyer,"iambic-a");
    controller.activate(C::legacy_practice_clear);
    const auto paddle_start=recorded_output().size();
    check(controller.practice_key({ui::Key::left},true,false),"Left paddle was not consumed");
    until(controller,"repeating the local dot paddle",[&]{return recorded_output().size()>=paddle_start+4000;});
    const auto paddle_audio=recorded_output();
    // Count distinct audible marks in the actual playback samples. A
    // continuously held paddle must alternate sound and gaps on its own.
    unsigned marks=0;bool sounding=false;
    for(std::size_t i=paddle_start;i+40<=paddle_audio.size();i+=40) {
        const auto frame=std::span(paddle_audio).subspan(i,40);
        const bool tone=std::ranges::any_of(frame,[](float sample){return std::abs(sample)>.04f;});
        if(tone&&!sounding)++marks;
        sounding=tone;
    }
    check(marks>=3,"Held automatic paddle did not repeat through local sidetone");
    check(controller.practice_key({ui::Key::left},false,false),"Left paddle release was not consumed");
    const auto paddle_release=recorded_output().size();
    until(controller,"finishing the last automatic element",[&]{return recorded_output().size()>=paddle_release+1200;});
    expect_sound(false);
    controller.select(F::legacy_practice_keyer,"classic");
    controller.activate(C::legacy_practice_clear);
    example(true);
    controller.activate(C::legacy_practice_clear);
    controller.edit(F::legacy_practice_example,"OOOOO");
    controller.activate(C::legacy_practice_transmit);expect_sound(true);
    controller.activate(C::legacy_practice_transmit);expect_sound(false);
    check(fixture::outputs==1&&controller.command_label(C::legacy_practice_transmit)=="Transmit",
          "Stop closed local sidetone or left the example running");
    controller.activate(C::legacy_practice_clear);
    send_sos();
    check(fixture::outputs==1&&!fixture::inputs&&controller.field(F::legacy_transcript).text.empty(),
          "Practice sidetone crossed into radio capture or chat");
    controller.close();until(controller,"closing sidetone controller",[&]{return controller.ready_to_close();});
    clear_output();
}
void screensaver_key_saving() {
    using namespace datapump;using namespace gui;using F=ui::Field;using C=ui::Command;
    namespace fs=std::filesystem;
    TemporaryKeys temporary;
    legacy::auth::Keyring sender(temporary.path/"sender");
    const auto peer=sender.generate("W1SAVE");
    const auto destination=temporary.path/"receiver";
    const auto file=destination/(peer.id+".SQIsign-I--v3.0_2026.pub");
    // The synthetic announcement is signed at injection time. Use the
    // signed-mode fixture's 10x capture pace to finish within 30 seconds.
    replace_input({});fixture::signed_modes=true;
    Application app({});
    const auto wait=[&](auto done,const char* issue) {
        const auto deadline=std::chrono::steady_clock::now()+20s;
        while(!done()) {
            app.tick();
            if(std::chrono::steady_clock::now()>=deadline) {
                std::lock_guard lock(fixture::mutex);
                throw std::runtime_error(std::string(issue)+" input="+std::to_string(fixture::position)+
                    "/"+std::to_string(fixture::input.size())+" "+app.field(F::legacy_verification).text+
                    " "+app.field(F::legacy_key_notice).text);
            }
            std::this_thread::sleep_for(5ms);
        }
    };
    app.start();
    check(app.field(F::automatic_file_saving).checked,"Expected checked Screensaver preference");
    app.toggle(F::automatic_file_saving,false);
    app.select(F::fast_mode,"legacy");
    app.select(F::legacy_profile,"bpsk125");
    const auto utf8=destination.u8string();
    const std::string folder(utf8.begin(),utf8.end());
    app.edit(F::legacy_keys_directory,folder);
    check(app.field(F::legacy_keys_directory).text==folder,"Mock key store was not selected");
    app.toggle(F::legacy_receive_keys,true);
    wait([]{return fixture::inputs==1;},"No mock receiver for the saving check");
    const auto wire=legacy::auth::on_air(sender.sign_public_key(peer.id,peer.id));
    auto samples=waveform({legacy::Mode::bpsk125,1500},"\n\n\n"+wire+"\n\n\n");
    samples.resize(samples.size()+8000);
    replace_input(std::move(samples));
    wait([&]{return app.enabled(C::legacy_approve_key);},"No offer from the simulated public-key transmission");
    app.activate(C::legacy_approve_key);
    wait([&]{return !app.field(F::legacy_key_list).records.empty();},"Public key was not admitted");
    check(!fs::exists(destination),"Opting out before departure created a key directory");
    app.select(F::fast_mode,"screensaver");
    app.toggle(F::automatic_file_saving,true);
    app.select(F::fast_mode,"unavailable");
    wait([]{return !fixture::inputs;},"Screensaver did not release mock capture");
    app.tick();
    check(app.page()==ui::Page::screensaver&&!fs::exists(destination),
          "Checking the preference on Screensaver wrote a pending public key");
    app.select(F::fast_mode,"legacy");
    check(fs::is_regular_file(file)&&fs::file_size(file)==166,
          "Leaving Screensaver missed an eligible key received earlier in the session");
    app.close();
    wait([&]{return app.finished()&&!fixture::inputs;},"Closing key saving workflow");
    fixture::signed_modes=false;replace_input({});
}
void signed_live() {
    using namespace datapump;using namespace gui;using F=ui::Field;using C=ui::Command;
    TemporaryKeys temporary;
    const auto local_dir=temporary.path/"local",remote_dir=temporary.path/"remote";
    legacy::auth::Keyring local(local_dir),remote(remote_dir);
    const auto own=local.generate("K1LOCAL","2026-12-18");
    const auto peer=remote.generate("W2REMOTE","2026-12-18");
    // A manually installed, independently generated public file is a local
    // trust root. No private material crosses between the two stations.
    std::filesystem::copy_file(remote_dir/peer.filename,local_dir/peer.filename);
    remote.reload();
    std::filesystem::copy_file(local_dir/own.filename,remote_dir/own.filename);
    remote.reload();
    replace_input({});clear_output();fixture::accelerated=true;
    bool acquire=true;
    legacy_ui::Controller controller([&]{return acquire;});
    controller.select(F::legacy_profile,"bpsk125");
    controller.edit(F::legacy_keys_directory,local_dir.string());
    controller.selected(true);controller.activate(C::legacy_open_keys);
    until(controller,"opening ephemeral Legacy keys",[&] {
        return controller.field(F::legacy_identity).selected==own.id&&fixture::inputs==1;
    },60s);
    check(controller.field(F::legacy_key_duration).text.starts_with("Est. own key "), "Signed key airtime is absent");
    controller.activate(C::legacy_check_all);
    check(controller.field(F::legacy_key_duration).text.find("Selected (2)")!=std::string::npos,
          "Selected key airtime did not include all signed announcements");
    controller.activate(C::legacy_uncheck_all);
    check(controller.field(F::legacy_callsign).text==own.callsign,"Private key did not infer the callsign");
    check(controller.field(F::legacy_cipher).text==legacy::auth::scheme,"Loaded key cipher was not shown");
    controller.edit(F::legacy_cipher,"other cipher");
    check(controller.field(F::legacy_cipher).text==legacy::auth::scheme,"Legacy cipher field was editable");
    controller.toggle(F::legacy_signature,true);
    controller.select(F::legacy_profile,"contestia8-250");
    controller.edit(F::legacy_text,"Signed only");
    controller.transmit();
    check(controller.field(F::legacy_signature).checked&&!controller.enabled(C::legacy_send_key)&&
          controller.command_label()=="Transmit"&&controller.field(F::legacy_text).text=="Signed only"&&
          recorded_output().empty(),"Contestia silently downgraded a signing request");
    controller.select(F::legacy_profile,"olivia8-250");
    check(controller.enabled(C::legacy_send_key),"New Olivia profile cannot announce a signed key");
    controller.select(F::legacy_profile,"bpsk125");
    fixture::accelerated=false;
    const std::string interrupted="CQ cancelled";
    controller.edit(F::legacy_text,interrupted);controller.transmit();
    until(controller,"showing a signed wire prefix",[&] {
        return controller.field(F::legacy_transcript).text.find("DPF1.-signature-.")!=std::string::npos;
    });
    controller.activate(C::legacy_transmit);
    until(controller,"cancelling signed playback",[&]{return fixture::inputs==1&&controller.command_label()=="Transmit";});
    const auto& partial=controller.field(F::legacy_transcript);
    check(controller.field(F::legacy_text).text==interrupted&&partial.text.find("-signature-")!=partial.text.npos&&
          std::ranges::none_of(partial.spans,[](const auto& span){return !span.key.empty();}),
          "Cancelled signed playback lost its prefix, cleared the draft or claimed verified completion");
    const auto start=partial.text.size();
    fixture::accelerated=true;clear_output();
    const std::string signed_text="CQ signed 42";
    controller.edit(F::legacy_text,signed_text);
    const auto chat_requested=std::chrono::system_clock::now();
    controller.transmit();
    until(controller,"sending signed chat",[&] {
        return controller.field(F::legacy_text).text.empty()&&fixture::inputs==1&&controller.command_label()=="Transmit";
    },60s);
    const auto sent=controller.field(F::legacy_transcript).text.substr(start);
    check(sent.find("-signed- SQIsign\n"+signed_text+"\nDPF1.-signature-.")!=sent.npos&&
          sent.find("-signature-")!=sent.rfind("-signature-"),"Encoded chat signature was hidden on transmit");
    auto pcm=recorded_output();
    check(!pcm.empty(),"Signed chat produced no audio");
    // The initially selected receiver and browser run side by side. Exercise
    // actual nonce/signature bytes as well as the repeatable alias vectors.
    std::string wrong_rate,browser_chat;
    legacy::Receiver wrong_tuned({legacy::Mode::bpsk31,1500},[&](std::string_view text){wrong_rate+=text;});
    legacy::SignalBrowser browser(1,[&](legacy::Config config,std::string_view text) {
        if(config.mode==legacy::Mode::bpsk31)wrong_rate+=text;
        if(config.mode==legacy::Mode::bpsk125)browser_chat+=text;
    });
    for(std::size_t at=0;at<pcm.size();at+=400) {
        auto chunk=std::span(pcm).subspan(at,std::min<std::size_t>(400,pcm.size()-at));
        wrong_tuned.push(chunk);browser.push(chunk);
    }
    browser.flush();
    check(wrong_rate.empty()&&browser_chat.find(signed_text)!=browser_chat.npos&&
          browser_chat.find("DPF1.-signature-.")!=browser_chat.npos,
          "Signed BPSK125 was missed or also printed as BPSK31");
    const auto signed_canonical=recover_frame(pcm,{legacy::Mode::bpsk125,1500},signed_text,"-signature-");
    // Mock playback is accelerated. Use the independently projected wall time
    // from request time and actual PCM sample count for this crypto round trip.
    // Never use the timestamp recovered from the frame as the validation clock.
    const auto chat_received=std::chrono::floor<std::chrono::seconds>(chat_requested+
        std::chrono::duration<double>(double(pcm.size())/legacy::sample_rate));
    const auto chat_signed_at=legacy::auth::completion_utc(signed_canonical);
    check(std::chrono::abs(chat_signed_at-chat_received)<=10s,
          "Signed UTC was more than ten seconds from independently measured playback completion");
    auto verified=remote.receive(signed_canonical,false,chat_received);
    check(verified.authenticated&&verified.key_id==own.id&&verified.text==signed_text,
          "Actual transmitted signed chat did not verify");
    clear_output();
    controller.edit(F::legacy_text,"unrelated draft");
    check(controller.enabled(C::legacy_send_key),"Signed public-key send was unavailable");
    const auto starts=fixture::capture_starts.load();
    const auto key_requested=std::chrono::system_clock::now();
    controller.activate(C::legacy_send_key);
    until(controller,"sending signed public key",[&] {
        return fixture::capture_starts>starts&&fixture::inputs==1&&!recorded_output().empty();
    },60s);
    check(controller.field(F::legacy_text).text=="unrelated draft","Sending a key erased an unrelated draft");
    const auto keys_sent=controller.field(F::legacy_transcript).text;
    check(keys_sent.find("-pubkey- "+own.filename+"\nDPF1.-pubkey-.")!=keys_sent.npos&&
          keys_sent.rfind("-pubkey-")>keys_sent.find("DPF1.-pubkey-")+5,"Encoded public key was hidden on transmit");
    const auto key_pcm=recorded_output();
    const auto key_canonical=recover_frame(key_pcm,{legacy::Mode::bpsk125,1500},own.filename,"-pubkey-");
    const auto key_received=std::chrono::floor<std::chrono::seconds>(key_requested+
        std::chrono::duration<double>(double(key_pcm.size())/legacy::sample_rate));
    check(std::chrono::abs(legacy::auth::completion_utc(key_canonical)-key_received)<=10s,
          "Public-key signed UTC was more than ten seconds from independent playback completion");
    auto announcement=remote.receive(key_canonical,true,key_received);
    check(announcement.protocol&&announcement.authenticated&&announcement.offer&&announcement.offer->id==own.id,
          "Actual transmitted public-key announcement did not verify");

    // Feed a real signed PSK signal far from the selected carrier. The
    // session's single mock capture owner passes the same PCM to the browser.
    const legacy::Config off{legacy::Mode::bpsk125,2731.4};
    const auto received_wire=legacy::auth::on_air(remote.sign_text(peer.id,"CQ remote signed 73 QTH FN42"));
    auto incoming=waveform(off,"\n\n\n"+received_wire+"\n");
    incoming.resize(incoming.size()+8000);
    replace_input(std::move(incoming));
    until(controller,"decoding off-tuned signed PSK",[&] {
        const auto& transcript=controller.field(F::legacy_transcript);
        return std::ranges::any_of(transcript.spans,[&](const auto& span){return span.key==peer.id&&!span.transmitted;});
    },90s);
    const auto& received=controller.field(F::legacy_transcript).text;
    const auto filtered=received_text(received_wire);
    check(received.find(filtered)!=received.npos&&received.find(filtered)==received.rfind(filtered),
          "Off-tuned labelled attachment was hidden or duplicated");
    check(controller.field(F::legacy_transcript).text.find("CQ remote signed 73")!=std::string::npos,
          "Off-tuned signed text was not authenticated in chat");
    check(controller.field(F::legacy_map_list).records.size()==1&&
          controller.field(F::legacy_map_detail).text.find("FN42")!=std::string::npos&&
          controller.field(F::legacy_map_detail).text.find(peer.filename)!=std::string::npos,
          "Off-tuned signed coordinates were missing, duplicated or attributed to the wrong key");
    const auto history=controller.field(F::legacy_history_scroll).scroll;
    check(history.maximum>=5&&history.page==96,
          "Received audio did not advance the history thumb");
    exercise_verified_replay(controller,"bpsk125");
    controller.seek_history(5);
    check(controller.field(F::legacy_history_scroll).scroll.position==5&&
          controller.enabled(C::legacy_live)&&controller.bitmap_title().starts_with("History"),
          "A row-level history seek was rounded to a page");
    controller.activate(C::legacy_live);
    check(controller.field(F::legacy_history_scroll).scroll.position==0&&!controller.enabled(C::legacy_live),
          "Live did not restore the scrollbar position");
    // The plotted annotation must carry the discovered physical frequency,
    // and clicking it must select that mode and carrier.
    constexpr unsigned width=1024,height=1024;
    controller.bitmap(height);
    check(controller.enabled(C::legacy_find_verified),"Received signed label had no navigation target");
    controller.activate(C::legacy_find_verified);
    BitmapImage words(width,height);
    controller.bitmap(height).paint(full_bitmap_request(width,height,false,true),
        [&](unsigned x,unsigned y,PixelBlock block){words.blit(x,y,block);});
    const auto revision=controller.bitmap_revision();
    const unsigned x=static_cast<unsigned>(std::lround(off.carrier_hz*(width-1)/4000));
    bool found=false;
    for(unsigned y=9;y<height&&!found;++y) {
        // The last hovered key persists after the checkmark click. Locate
        // the actual signed text before exercising ordinary click-to-tune.
        const auto* ink=words.pixels().data()+3*(y*width+x);
        if(ink[0]!=0||ink[1]<55||ink[2]<=ink[1])continue;
        controller.pointer(x,y,width,height,false,revision);
        if(controller.field(F::legacy_hovered_key).text==peer.filename) {
            controller.pointer(x,y,width,height,true,revision);found=true;
        }
    }
    check(found,"Authenticated waterfall text was not hoverable on the discovered carrier");
    check(controller.field(F::legacy_profile).selected=="bpsk125"&&
          std::abs(std::stod(controller.field(F::legacy_carrier).text)-off.carrier_hz)<5,
          "Clicking the signed label did not tune its physical carrier");
    controller.activate(C::legacy_live);
    check(controller.field(F::legacy_history_scroll).scroll.position==0,
          "Returning from the signed words did not resume live labels");
    const auto& transcript=controller.field(F::legacy_transcript);
    const auto span=std::ranges::find(transcript.spans,peer.id,&ui::TextSpan::key);
    check(span!=transcript.spans.end(),"Signed chat lost its key span");
    controller.text_hover(span->begin,transcript.text_cursor_end_revision);
    check(controller.field(F::legacy_hovered_key).text==peer.filename,"Chat hover did not expose the public filename");
    controller.activate(C::legacy_read_labels);
    const auto label_snapshot=controller.field(F::legacy_labels);
    check(label_snapshot.visible&&!controller.field(F::legacy_transcript).visible&&
          label_snapshot.text.find("CQ remote signed 73")!=std::string::npos&&
          label_snapshot.text.find(peer.filename)!=std::string::npos,
          "Read labels did not show the retained signed message and its filename");
    const auto label_span=std::ranges::find(label_snapshot.spans,peer.id,&ui::TextSpan::key);
    check(label_span!=label_snapshot.spans.end(),"Label snapshot lost the signer");
    controller.text_hover(label_span->begin,label_snapshot.text_cursor_end_revision,F::legacy_labels);
    check(controller.field(F::legacy_hovered_key).text==peer.filename,"Label snapshot hover lost the public filename");

    until(controller,"resuming tuned capture",[&]{return fixture::inputs==1;},60s);
    const double tuned=std::stod(controller.field(F::legacy_carrier).text);
    auto unsigned_pcm=waveform({legacy::Mode::bpsk125,tuned},"CQ unsigned 42\n");
    unsigned_pcm.resize(unsigned_pcm.size()+4000);
    replace_input(std::move(unsigned_pcm));
    until(controller,"receiving unsigned chat",[&] {
        return controller.field(F::legacy_transcript).text.find("CQ unsigned 42")!=std::string::npos;
    },60s);
    check(controller.field(F::legacy_labels).text==label_snapshot.text,
          "Incoming traffic changed an open label snapshot");
    controller.activate(C::legacy_read_labels);
    check(!controller.field(F::legacy_labels).visible&&controller.field(F::legacy_labels).text.empty()&&
          controller.field(F::legacy_transcript).visible,"Returning to chat retained the label snapshot");
    {
        const auto& value=controller.field(F::legacy_transcript);
        const auto offset=value.text.find("CQ unsigned 42");
        check(std::ranges::any_of(value.spans,[&](const auto& item) {
            return item.begin<=offset&&offset<item.end&&item.key.empty()&&!item.transmitted;
        }),"Unsigned chat was presented as authenticated");
    }
    controller.activate(C::legacy_read_labels);
    check(controller.field(F::legacy_labels).text.find("CQ unsigned 42")!=std::string::npos,
          "Refreshing labels omitted the new unsigned message");
    controller.activate(C::legacy_block_unsigned);
    check(!controller.field(F::legacy_labels).visible&&controller.field(F::legacy_labels).text.empty(),
          "Blocking unsigned messages left a stale label snapshot");
    controller.activate(C::legacy_read_labels);
    check(controller.field(F::legacy_labels).text.find("CQ unsigned 42")==std::string::npos&&
          controller.field(F::legacy_labels).text.find("CQ remote signed 73")!=std::string::npos,
          "Filtered label snapshot did not preserve only signed text");
    controller.activate(C::legacy_read_labels);
    check(controller.field(F::legacy_transcript).text.find("CQ unsigned 42")==std::string::npos&&
          controller.field(F::legacy_transcript).text.find("CQ remote signed 73")!=std::string::npos,
          "Blocking unsigned chat hid authenticated text or retained unsigned text");
    controller.activate(C::legacy_block_unsigned);
    check(controller.field(F::legacy_transcript).text.find("CQ unsigned 42")!=std::string::npos,
          "Allowing unsigned chat did not restore its presentation");

    const auto& before=controller.field(F::legacy_transcript);
    const auto signed_span=std::ranges::find(before.spans,peer.id,&ui::TextSpan::key);
    check(signed_span!=before.spans.end(),"Signed span disappeared before quarantine");
    controller.text_hover(signed_span->begin,before.text_cursor_end_revision);
    check(controller.enabled(C::legacy_quarantine_key),"Remote key cannot be quarantined");
    controller.activate(C::legacy_quarantine_key);
    check(std::filesystem::exists(local_dir/peer.filename),"Quarantine bypassed confirmation");
    controller.activate(C::legacy_quarantine_key);
    controller.activate(C::legacy_read_labels);
    until(controller,"quarantining remote key",[&] {
        const auto& value=controller.field(F::legacy_transcript);
        return std::filesystem::exists(local_dir/".quarantine"/peer.filename)&&
            std::none_of(value.spans.begin(),value.spans.end(),[&](const auto& item){return item.key==peer.id;});
    },60s);
    check(std::filesystem::exists(local_dir/own.filename)&&
          controller.field(F::legacy_transcript).text.find("CQ remote signed 73")!=std::string::npos,
          "Quarantine removed the local key or lost the downgraded message");
    check(!controller.field(F::legacy_labels).visible&&controller.field(F::legacy_labels).text.empty(),
          "Quarantine left a stale trusted label snapshot");
    check(controller.field(F::legacy_map_detail).text.find("Unsigned")!=std::string::npos,
          "Map report still trusted a quarantined sender");

    const auto previous_map=controller.map_revision();
    controller.bitmap();
    const auto previous_plot=controller.bitmap_revision();
    const auto previous_carrier=controller.field(F::legacy_carrier).text;
    controller.activate(C::legacy_read_labels);
    controller.activate(C::legacy_clear_received);
    check(!controller.field(F::legacy_labels).visible&&controller.field(F::legacy_labels).text.empty(),
          "Clear received retained the label snapshot");
    controller.pointer(12,15,width,height,true,previous_plot);
    check(controller.field(F::legacy_carrier).text==previous_carrier,"A stale plot click retuned after Clear received");
    const auto& cleared=controller.field(F::legacy_transcript);
    check(cleared.text.empty()&&cleared.spans.empty()&&
          controller.field(F::legacy_hovered_key).text.empty()&&!controller.enabled(C::legacy_quarantine_key)&&
          controller.map_revision()>previous_map&&!controller.has_map_spots()&&
          controller.field(F::legacy_map_list).records.empty()&&!controller.enabled(C::legacy_older),
          "Clear received retained chat, hover, waterfall history or station reports");

    controller.activate(C::legacy_monitor);
    check(controller.monitor_open(),"Detached monitor did not open");
    acquire=false;controller.selected(false);
    until(controller,"releasing the sole capture owner",[&]{return !controller.using_device()&&fixture::inputs==0;},60s);
    const auto capture_count=fixture::capture_starts.load();
    auto observer=controller.observer();
    observer({},legacy::sample_rate);
    auto detached=waveform({legacy::Mode::bpsk63,832.5},"CQ detached signal 123\n");
    for(std::size_t at=0;at<detached.size();at+=400) {
        observer(std::span(detached).subspan(at,std::min<std::size_t>(400,detached.size()-at)),legacy::sample_rate);
        if(at%3200==0)controller.poll();
        std::this_thread::sleep_for(20ms);
    }
    // The detached browser plots an off-tuned signal. Find its label and
    // select it without allowing Legacy to open another audio device.
    bool tuned_detached=false;
    const auto deadline=std::chrono::steady_clock::now()+10s;
    while(!tuned_detached&&std::chrono::steady_clock::now()<deadline) {
        controller.poll();controller.bitmap();
        const auto view=controller.bitmap_revision();
        constexpr unsigned detached_x=static_cast<unsigned>(832.5*(width-1)/4000);
        for(unsigned y=9;y<height;y+=8) {
            controller.pointer(detached_x,y,width,height,true,view);
            if(controller.field(F::legacy_profile).selected=="bpsk63") {tuned_detached=true;break;}
        }
        if(!tuned_detached)std::this_thread::sleep_for(10ms);
    }
    check(tuned_detached,"Detached monitor did not decode the externally supplied PSK signal");
    observer({},0);
    // Exercise the browser's own sample clock independently of the tuned
    // Session. Send only the start of a real attachment so no validated
    // copy or other traffic can supply these orange pixels.
    const auto prefix=received_wire.substr(received_wire.find("DPF1."),128);
    auto fragment=waveform({legacy::Mode::qpsk63,1840},"\n\n\n"+prefix);
    observer({},legacy::sample_rate);
    for(std::size_t at=0;at<fragment.size();at+=400) {
        observer(std::span(fragment).subspan(at,std::min<std::size_t>(400,fragment.size()-at)),legacy::sample_rate);
        controller.poll();
        std::this_thread::sleep_for(20ms);
    }
    until(controller,"placing a detached QPSK63 attachment",[&] {
        return controller.field(F::legacy_transcript).text.find(received_text(prefix))!=std::string::npos;
    });
    BitmapImage page(800,480);
    controller.bitmap().paint(full_bitmap_request(800,480,false,true),
        [&](unsigned px,unsigned py,PixelBlock block){page.blit(px,py,block);});
    std::array<bool,4> bands{};
    for(unsigned py=9;py<480;++py)for(unsigned px=270;px<470;++px) {
        const auto i=(py*800+px)*3;
        const auto& rgb=page.pixels();
        if(unsigned_label(&rgb[i]))bands[py/120]=true;
    }
    check(std::ranges::all_of(bands,[](bool present){return present;}),
          "Detached attachment did not follow its audio through all four quarters of the plot");
    check(fixture::capture_starts==capture_count&&fixture::inputs==0,"Detached monitor opened a second audio device");
    observer({},0);controller.close_monitor();controller.close();
    until(controller,"closing signed Legacy controller",[&]{return controller.ready_to_close();},60s);
    check(!fixture::overlap,"Signed Legacy traffic overlapped capture and playback");
    fixture::accelerated=false;
}
void signed_mode_roundtrips() {
    using namespace datapump;using namespace gui;using F=ui::Field;using C=ui::Command;
    TemporaryKeys temporary;
    const auto sender_dir=temporary.path/"sender",receiver_dir=temporary.path/"receiver";
    legacy::auth::Keyring sender_keys(sender_dir),receiver_keys(receiver_dir);
    const auto sender=sender_keys.generate("K1SENDER","2026-12-18");
    receiver_keys.generate("W2RECEIVER","2026-12-18");
    std::filesystem::copy_file(sender_dir/sender.filename,receiver_dir/sender.filename);
    std::string failures;
    fixture::signed_modes=true;
    for(const auto* profile:std::array{"qpsk63","olivia4-2000"}) {
        const std::string body="CQ K1SENDER signed "+std::string(profile)+" 73";
        replace_input({});clear_output();fixture::accelerated=true;
        legacy_ui::Controller tx([]{return true;});
        tx.select(F::legacy_profile,profile);
        tx.edit(F::legacy_keys_directory,sender_dir.string());
        tx.selected(true);tx.activate(C::legacy_open_keys);
        until(tx,"loading sender signing key",[&]{return tx.field(F::legacy_identity).selected==sender.id&&fixture::inputs==1;},60s);
        tx.toggle(F::legacy_signature,true);
        check(tx.field(F::legacy_signature).checked,"Signed mode could not enable the sender key");
        tx.edit(F::legacy_text,body);
        const auto requested=std::chrono::system_clock::now();
        tx.transmit();
        until(tx,"transmitting signed mode",[&]{
            return tx.field(F::legacy_text).text.empty()&&fixture::inputs==1&&tx.command_label()=="Transmit";
        },60s);
        auto pcm=recorded_output();
        check(!pcm.empty(),"Signed mode generated no PCM");
        const auto& outgoing=tx.field(F::legacy_transcript).text;
        const auto header=outgoing.find("DPF1.-signature-.");
        check(header!=outgoing.npos,"TX had no signature attachment");
        const legacy::Config config{std::string_view(profile)=="qpsk63"?
            legacy::Mode::qpsk63:legacy::Mode::olivia4_2000,1500};
        const auto received=std::chrono::floor<std::chrono::seconds>(requested+
            std::chrono::duration<double>(double(pcm.size())/legacy::sample_rate));
        pcm.resize(pcm.size()+24000);
        const auto canonical=recover_frame(pcm,config,body,"-signature-");
        const auto checked=receiver_keys.receive(canonical,false,received);
        check(checked.authenticated&&checked.text==body&&checked.key_id==sender.id&&
              std::chrono::abs(legacy::auth::completion_utc(canonical)-received)<=10s,
              "Signed GUI PCM failed authentication at its measured on-air completion");
        tx.close();until(tx,"closing signed sender",[&]{return tx.ready_to_close();},60s);

        // The simulated microphone runs at 10x. Re-sign the same payload for
        // its accelerated local receipt, keeping the real GUI UTC gate intact.
        const auto live_frame=legacy::auth::on_air(sender_keys.sign_text(sender.id,body));
        const auto wire=received_row_text(live_frame.substr(live_frame.find("DPF1.")));
        pcm=waveform(config,"\n\n\n"+live_frame+"\n\n\n");

        // Begin between callback boundaries. Include enough quiet audio for
        // both the tuned decoder and the independent signal browser to drain.
        pcm.insert(pcm.begin(),173,0.f);pcm.resize(pcm.size()+24000);
        replace_input({});fixture::accelerated=false;
        legacy_ui::Controller rx([]{return true;});
        rx.select(F::legacy_profile,profile);
        constexpr unsigned width=530,height=322;
        rx.bitmap(height);
        rx.edit(F::legacy_keys_directory,receiver_dir.string());
        rx.selected(true);rx.activate(C::legacy_open_keys);
        until(rx,"loading receiver trust root",[&]{
            const auto& records=rx.field(F::legacy_key_list).records;
            return std::ranges::any_of(records,[&](const auto& record) {
                return record.id==sender.filename;
            })&&fixture::inputs==1;
        },60s);
        replace_input(std::move(pcm));
        const auto deadline=std::chrono::steady_clock::now()+120s;
        std::optional<std::chrono::steady_clock::time_point> drained;
        bool verified=false,complete_wire=false,saw_progress=false,checked_ribbon=false,checked_replay=false;
        std::size_t plotted=0,checks=0;
        auto next_check=std::chrono::steady_clock::now();
        while(std::chrono::steady_clock::now()<deadline) {
            rx.poll();
            const auto& transcript=rx.field(F::legacy_transcript);
            const auto& progress=rx.field(F::legacy_verification).text;
            saw_progress|=progress.starts_with("Receiving signature")&&progress.ends_with("unverified");
            verified=std::ranges::any_of(transcript.spans,[&](const auto& span) {
                return !span.transmitted&&span.key==sender.id&&
                    transcript.text.substr(span.begin,span.end-span.begin).find(body)!=std::string::npos;
            });
            if(verified&&!checked_replay) {
                exercise_verified_replay(rx,profile);
                checked_replay=true;
            }
            if(!complete_wire&&std::chrono::steady_clock::now()>=next_check) {
                next_check=std::chrono::steady_clock::now()+100ms;
                rx.activate(C::legacy_read_labels);
                const auto& labels=rx.field(F::legacy_labels);
                for(const auto& span:labels.spans) {
                    const auto line=std::string_view(labels.text).substr(span.begin,span.end-span.begin);
                    if(!line.starts_with("DPF1.-signature-."))continue;
                    check(span.key.empty(),"A wire label acquired the verified body's style");
                    if(line.size()>plotted&&wire.starts_with(line)) {
                        ++checks;plotted=line.size();complete_wire=line==wire;
                    }
                }
                rx.activate(C::legacy_read_labels);
                if(!checked_ribbon&&plotted>150&&plotted+64<wire.size()) {
                    // Exercise the actual Console-size receiving bitmap, not
                    // just the list of retained messages.
                    BitmapImage image(width,height);
                    rx.bitmap(height).paint(full_bitmap_request(width,height,false,true),
                        [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
                    const int carrier=int(std::lround(1500.*(width-1)/4000));
                    std::array<bool,4> occupied{};
                    for(unsigned y=9;y<height;++y)for(unsigned x=0;x<width;++x) {
                        const auto* p=image.pixels().data()+3*(y*width+x);
                        if(!unsigned_label(p))continue;
                        check(std::abs(int(x)-carrier)<=11,"One live wire spread across several waterfall lanes");
                        occupied[y*4/height]=true;
                    }
                    check(std::ranges::all_of(occupied,[](bool b){return b;}),
                          "The receiving waterfall did not follow the long transmission");
                    checked_ribbon=true;
                }
            }
            if(verified&&complete_wire)break;
            bool done;
            {std::lock_guard lock(fixture::mutex);done=fixture::position==fixture::input.size();}
            if(done&&!drained)drained=std::chrono::steady_clock::now();
            if(drained&&std::chrono::steady_clock::now()-*drained>5s)break;
            std::this_thread::sleep_for(2ms);
        }
        const auto& transcript=rx.field(F::legacy_transcript);
        if(verified)check(rx.field(F::legacy_verification).text.find("Verified")!=std::string::npos&&
                          rx.field(F::legacy_verification).text.find(sender.filename)!=std::string::npos,
                          "Last signature check omitted the verified sender");
        const auto preview=std::ranges::any_of(transcript.spans,[&](const auto& span) {
            return !span.transmitted&&span.key.empty()&&
                transcript.text.substr(span.begin,span.end-span.begin).find(body)!=std::string::npos;
        });
        const auto header_at=transcript.text.find("DPF1.-signature-.");
        const bool single=header_at!=transcript.text.npos&&header_at==transcript.text.rfind("DPF1.-signature-.");
        if(verified&&preview&&complete_wire) {
            check(rx.enabled(C::legacy_find_verified),"Verified body had no waterfall target");
            rx.activate(C::legacy_find_verified);
            // A complete signature took tens of seconds to transmit. A
            // label placed at packet completion would still be near Live.
            const int position=rx.field(F::legacy_history_scroll).scroll.position;
            if(position<800)throw std::runtime_error(std::string(profile)+
                " did not return to the original signed words, rows back="+std::to_string(position));
            BitmapImage image(width,height);
            rx.bitmap(height).paint(full_bitmap_request(width,height,false,true),
                [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
            const int carrier=int(std::lround(1500.*(width-1)/4000));
            unsigned blue=0,outline=0;
            for(unsigned y=9;y<height;++y)for(unsigned x=0;x<width;++x) {
                const auto* p=image.pixels().data()+3*(y*width+x);
                if(p[0]==255&&p[1]==255&&p[2]==255&&int(x)==carrier-11)++outline;
                if(p[0]!=0||p[1]!=114||p[2]!=178)continue;
                check(std::abs(int(x)-carrier)<=11,"Verified text moved away from its carrier");
                ++blue;
            }
            check(blue>40&&outline>=body.size()*7,"Verified history omitted the signed column");
            rx.pointer(carrier,height/2,width,height,false,rx.bitmap_revision());
            check(rx.field(F::legacy_hovered_key).text==sender.filename,"Signed history hover lost the sender");
            rx.activate(C::legacy_live);
            check(rx.field(F::legacy_history_scroll).scroll.position==0,"Live failed after finding verified text");
        }
        if(!verified||!preview||!complete_wire||checks<4||!single||!saw_progress||!checked_ribbon) {
            std::ostringstream out;
            out<<profile<<" waterfall bytes="<<plotted<<'/'<<wire.size()<<" updates="<<checks<<" verified="<<verified<<" unsigned_preview="<<preview
               <<" one_wire="<<single<<" receiving="<<saw_progress<<" single_lane="<<checked_ribbon
               <<" attachment="<<(transcript.text.find("DPF1.-signature-.")!=std::string::npos)
               <<" delimiter="<<(transcript.text.find('\n',transcript.text.find("DPF1."))!=std::string::npos)
               <<" status="<<rx.field(F::legacy_status).text
               <<" keys="<<rx.field(F::legacy_key_notice).text
               <<" monitor="<<rx.bitmap_caption()<<" text_bytes="<<transcript.text.size();
            {std::lock_guard lock(fixture::mutex);out<<" input="<<fixture::position<<'/'<<fixture::input.size();}
            failures+=out.str()+"\n";
        }
        rx.close();until(rx,"closing signed receiver",[&]{return rx.ready_to_close();},60s);
    }
    fixture::signed_modes=false;fixture::accelerated=false;
    if(!failures.empty())throw std::runtime_error(failures);
}
int main(int argc,char** argv) {
    try {
        using namespace datapump;using namespace gui;using F=ui::Field;using C=ui::Command;
        if(argc==1||(argc==2&&std::string_view(argv[1])=="--saving")) {
            screensaver_key_saving();
            if(argc==2)return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--cross-modem-clear") {
            cross_modem_clear_spots();
            std::cout<<"Cross-modem map clearing checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--satellite") {
            shared_station_ownership();satellite_modem_handoff();satellite_navigation();legacy_scan_audio();satellite_audio();
            std::cout<<"Legacy satellite navigation and audio checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--ats-guide") {
            ats_guide();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--time-radio") {
            time_radio_profiles();
            std::cout<<"Legacy time radio profile checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--time-scan") {
            legacy_scan_audio(true);
            std::cout<<"Legacy time scan stop and selection checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--reference-scan") {
            local_reference_scan();
            std::cout<<"Legacy local 10 MHz reference scan checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--gnss-scan") {
            gnss_scan();std::cout<<"Community FT4 scan and satellite station application passed\n";return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--gnss-park") {
            gnss_parked_motion_scan();std::cout<<"Parked GNSS reference timing and scan controls passed\n";return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--ft-cal-scan") {
            ft_calibration_scan();
            std::cout<<"Legacy FT calibration scan checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--ft4-scan-run") {
            ft4_calibration_scan();
            std::cout<<"Legacy terrestrial FT4 scan checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--ft-pass-scan") {
            ft_pass_scan();
            std::cout<<"Legacy FT pass preemption and handoff checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--console-loopback") {
            console_loopback();
            std::cout<<"Legacy Console live loopback checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--console-ft-slot") {
            console_ft_slots();
            std::cout<<"Legacy Console FT slot checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--practice") {
            sidetone_device();
            std::cout<<"Legacy Morse practice display and sidetone checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--morse-sos") {
            detached_radio_handoff();
            morse_sos_history(false);morse_sos_history(true);background_distress();distress_header();
            distress_transmit_confirmation();
            std::cout<<"Legacy microphone and detached SOS history checks passed\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--morse-suite") {
            replace_input({});fixture::accelerated=true;
            morse_suite_live();fixture::accelerated=false;
            morse_suite_reporting();
            std::cout<<"Legacy Morse suite and off-channel waterfall checks passed\n";
            return 0;
        }
        if(argc!=1)throw std::invalid_argument("Unknown Legacy live test argument");
        cross_modem_clear_spots();
        const std::string received="RX: CQ TEST\n",sent="TX: café 123\n",later="next draft";
        const std::string displayed_received="RX_ CQ TEST\n";
        legacy::Transmitter transmitter({legacy::Mode::bpsk125,1500},received);std::vector<float> block(400);
        for(auto n=transmitter.read(block);n;n=transmitter.read(block))fixture::input.insert(fixture::input.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(n));
        bool acquired=false;
        legacy_ui::Controller controller([&]{return acquired;});controller.select(F::legacy_profile,"bpsk125");controller.selected(true);controller.poll();
        check(!controller.active()&&!fixture::inputs,"Legacy ignored denied audio ownership");acquired=true;
        until(controller,"receiving scripted text",[&]{return controller.field(F::legacy_transcript).text==displayed_received;});
        controller.set_shellcode_mode(true);
        check(controller.field(F::legacy_transcript).text=="RX: CQ TEST\n","Legacy shellcode mode lost printable ASCII or LF");
        controller.set_shellcode_mode(false);
        check(controller.field(F::legacy_transcript).text==displayed_received,"Legacy controller retained shellcode after disabling it");
        check(controller.bitmap_revision()>1,"Sampled RX did not update waterfall");
        check(fixture::gain==1.0&&!fixture::exclusive,"Legacy GUI defaults changed volume or required exclusive audio");
        auto opens=fixture::capture_starts.load();
        controller.select(F::legacy_volume,"175");
        for(unsigned i=0;i<5;++i) {controller.poll();std::this_thread::sleep_for(2ms);}
        check(fixture::capture_starts==opens&&fixture::inputs==1,"Changing Legacy transmit volume restarted reception");
        controller.set_devices({{"second","Second interface"}});controller.select(F::legacy_device,"second");
        until(controller,"switching capture devices",[&]{return fixture::capture_starts==opens+1&&fixture::inputs==1;});
        {std::lock_guard lock(fixture::mutex);check(fixture::device=="second","Legacy selected device did not reach capture");}
        if(audio::exclusive_supported()) {
            ++opens;controller.toggle(F::legacy_exclusive,true);
            until(controller,"changing exclusive access",[&]{return fixture::capture_starts==opens+1&&fixture::inputs==1;});
            check(fixture::exclusive,"Legacy exclusive override did not reach capture");
        }
        controller.edit(F::legacy_text,sent);controller.activate(C::legacy_transmit);
        check(controller.command_label()=="Cancel"&&controller.enabled(C::legacy_transmit),"Queued TX cannot be cancelled");
        bool partial=false,appended=false;
        until(controller,"completing transmission and resuming capture",[&]{
            const auto& draft=controller.field(F::legacy_text).text;
            if(!appended&&fixture::outputs==1&&controller.field(F::legacy_transcript).text.size()>received.size()) {
                check(draft==sent,"Legacy cleared draft before successful playback");
                partial=true;controller.edit(F::legacy_text,draft+later);appended=true;
            }
            return appended&&controller.field(F::legacy_text).text==later&&fixture::outputs==0&&fixture::inputs==1;
        });
        check(partial,"Legacy did not expose TX characters during playback");
        check(fixture::gain==1.75&&fixture::exclusive==audio::exclusive_supported(),"Legacy selected volume/access did not reach playback");
        check(controller.field(F::legacy_transcript).text==displayed_received+"\n\n\n"+sent+"\n","Live RX/TX transcript lost safe received text or local transmission separators");
        check(controller.command_label()=="Transmit","Completed TX retained Cancel button");
        check(!fixture::overlap,"Legacy GUI overlapped TX and RX");
        check(!fixture::output.empty(),"Legacy GUI transmitted no sampled audio");
        check(controller.field(F::legacy_mono).selected=="left"&&fixture::channels==audio::ChannelMode::left_mono,
              "Legacy default left channel did not reach playback");
        const auto capture_starts=fixture::capture_starts.load();
        controller.select(F::legacy_mono,"right");
        until(controller,"switching the selected input channel",[&]{
            return fixture::capture_starts>capture_starts&&fixture::inputs==1;
        });
        check(fixture::capture_starts==capture_starts+1&&fixture::input_channels==audio::ChannelMode::right_mono,
              "Legacy channel choice did not switch the active capture exactly once");
        const auto before_cancel=controller.field(F::legacy_transcript).text;
        const std::string cancelled(1024,'x');controller.edit(F::legacy_text,cancelled);controller.transmit();
        until(controller,"exposing the cancellable transmission prefix",[&]{return controller.field(F::legacy_transcript).text.size()>before_cancel.size()+3;});
        check(controller.command_label()=="Cancel"&&controller.enabled(C::legacy_transmit),"Active TX cannot be cancelled");
        check(fixture::channels==audio::ChannelMode::right_mono,"Legacy selected right channel did not reach playback");
        controller.transmit();
        check(controller.command_label()=="Cancel","Repeated start request cancelled active TX");
        controller.edit(F::legacy_text,cancelled+" edited");
        controller.activate(C::legacy_transmit);
        check(controller.command_label()=="Cancelling…"&&!controller.enabled(C::legacy_transmit),"Cancel did not await audio closure");
        controller.transmit();controller.activate(C::legacy_transmit);
        until(controller,"resuming capture after cancellation",[&]{return fixture::outputs==0&&fixture::inputs==1&&controller.command_label()=="Transmit";});
        check(controller.field(F::legacy_text).text==cancelled+" edited","Cancellation cleared an uncommitted or newly edited draft");
        const auto partial_text=controller.field(F::legacy_transcript).text.substr(before_cancel.size());
        check(partial_text.starts_with("\n\n\nx")&&partial_text.size()<cancelled.size()&&!partial_text.ends_with('\n'),
            "Cancellation fabricated an unsent suffix or lost emitted prefix");
        check(!fixture::overlap,"Cancellation resumed reception before playback closed");
        controller.select(F::legacy_mono,"stereo");controller.edit(F::legacy_text,"stereo");controller.transmit();
        until(controller,"starting stereo transmission",[&]{return fixture::outputs==1;});
        check(fixture::channels==audio::ChannelMode::stereo,"Legacy stereo selection did not reach playback");
        controller.activate(C::legacy_transmit);
        until(controller,"closing stereo playback",[&]{return fixture::outputs==0&&controller.command_label()=="Transmit";});
        const auto prior=fixture::capture_starts.load();
        fixture::accelerated=true;
        controller.select(F::legacy_profile,"morse");
        until(controller,"opening Morse receiver",[&]{return fixture::capture_starts>prior&&fixture::inputs==1;});
        const legacy::Config cw{legacy::Mode::morse,1500};
        auto messages=waveform(cw,"CQ TEST");
        const auto second=waveform(cw,"DE K1ABC");
        messages.insert(messages.end(),second.begin(),second.end());
        replace_input(std::move(messages));
        until(controller,"separating consecutive CW sends in the transcript",[&]{
            return controller.field(F::legacy_transcript).text.find("CQ TEST\nDE K1ABC")!=std::string::npos;
        });
        controller.edit(F::legacy_text,"next draft");
        const auto captures=fixture::capture_starts.load();
        controller.activate(C::legacy_clear_received);
        const auto& cleared=controller.field(F::legacy_transcript);
        check(cleared.text.empty()&&cleared.spans.empty()&&
              controller.field(F::legacy_text).text=="next draft"&&controller.field(F::legacy_profile).selected=="morse",
              "Clear received retained chat or lost draft or tuning");
        replace_input(waveform(cw,"CQ AGAIN"));
        until(controller,"receiving after Clear received",[&]{
            return controller.field(F::legacy_transcript).text.find("CQ AGAIN")!=std::string::npos;
        });
        check(fixture::capture_starts==captures&&fixture::inputs==1,"Clear received restarted audio");
        controller.selected(false);until(controller,"leaving Legacy",[&]{return !controller.active();});
        check(!fixture::inputs&&!fixture::outputs,"Leaving Legacy did not close audio");
        controller.close();until(controller,"closing the controller",[&]{return controller.ready_to_close();});
        sidetone_device();signed_live();signed_mode_roundtrips();console_loopback();console_ft_slots();
        std::cout<<"Legacy GUI RX/TX, signed traffic, trust, waterfall and detached monitor checks passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
