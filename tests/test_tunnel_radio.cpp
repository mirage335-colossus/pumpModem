#include "../src/gui/tunnel/controller.hpp"
#include "../src/gui/tunnel/radio.hpp"
#include "../src/gui/tunnel/session.hpp"
#include "../src/gui/tunnel/pass_recording.hpp"
#include "fixture_satellite_radio.hpp"
#include "datapump/audio.hpp"
#include "datapump/tunnel/sonate_signal.hpp"
#include "datapump/tunnel/transmit.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <iostream>
#include <limits>
#include <deque>
#include <filesystem>
#include <fstream>
#include <bit>
#include <algorithm>
#include <stdexcept>
#include <thread>

namespace {
using namespace datapump;
using Fake=satellite::fixture::FakeRadio;
const auto rig=std::make_shared<Fake>();
const std::string codec="hw:CARD=TUNNEL_FIXTURE,DEV=0";
const std::string manual_device="Tunnel manual fixture";
std::vector<float> manual_pcm;
std::span<const float> expected_field_pcm;
using Steady=std::chrono::steady_clock;
std::vector<Steady::time_point>* paced_keys=nullptr;
std::atomic<unsigned> capture_opens=0;
std::atomic<unsigned> capture_passband_hz=20000;
unsigned playback_opens=0,keyed_frames=0;
double expected_power_watts=10.;
bool expected_ssb_rx=false;
bool expected_echo_if=false;
std::atomic<bool> gap=false,capture_error=false,overflow=false;
std::atomic<unsigned> serial_delay_ms=0;
thread_local bool filling_audio=false;
bool muted=false,fail_playback=false,fail_open=false,lose_key_ack=false;
bool playback_returned=false;
class Transport;
Transport* active_transport=nullptr;
std::uint8_t released_output=0;
std::stop_source* cancel=nullptr;
std::string generation="1";
void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
void rejects(const auto& call,std::string_view expected) {
    try {call();}
    catch(const std::exception& error) {
        if(std::string_view(error.what()).find(expected)!=std::string_view::npos)return;
        throw;
    }
    throw std::runtime_error("Invalid or interrupted tunnel operation succeeded");
}
unsigned hz(const Fake::Bytes& bytes) {
    unsigned value=0;
    for(auto i=bytes.rbegin();i!=bytes.rend();++i)value=value*100+(*i>>4)*10+(*i&15);
    return value;
}
unsigned key_count() {
    std::lock_guard lock(rig->mutex);
    return unsigned(std::count(rig->commands.begin(),rig->commands.end(),Fake::Bytes{0x1c,0,1}));
}
void unkeyed() {
    std::lock_guard lock(rig->mutex);
    check(!rig->keyed,"Tunnel left the physical radio keyed");
}
class Transport final:public satellite::CivTransport {
    satellite::fixture::LocalRadio local{rig};
    bool dropped=false;
    std::deque<std::uint8_t> if_reply;
    std::uint8_t if_output=0;
public:
    ~Transport() override {
        released_output=if_output;
        active_transport=nullptr;
    }
    bool open(std::string& error) override {return local.open(error);}
    void close() noexcept override {local.close();}
    bool write(std::span<const std::uint8_t> frame,Deadline deadline) override {
        check(!filling_audio,"Audio source callback performed blocking CI-V work");
        if(playback_returned)
            check(frame[4]==0x1c&&frame[5]==0,"Radio retuned or delayed RX cleanup after PCM drained");
        if(const auto delay=serial_delay_ms.load())std::this_thread::sleep_for(std::chrono::milliseconds(delay));
        if(frame.size()>=9&&frame[4]==0x1a&&frame[5]==0x05&&frame[6]==0&&frame[7]==0x84) {
            if(frame.size()==10) {
                if_output=frame[8];
                for(auto b:{0xfe,0xfe,0xe0,0x88,0xfb,0xfd})if_reply.push_back(std::uint8_t(b));
            } else {
                for(auto b:{0xfe,0xfe,0xe0,0x88,0x1a,0x05,0,0x84,int(if_output),0xfd})
                    if_reply.push_back(std::uint8_t(b));
            }
            return true;
        }
        if(frame.size()==9&&frame[4]==0x1a&&frame[5]==0x05&&frame[6]==0&&frame[7]==0x86) {
            for(auto b:{0xfe,0xfe,0xe0,0x88,0x1a,0x05,0,0x86,0,0x50,0xfd})
                if_reply.push_back(std::uint8_t(b));
            return true;
        }
        dropped=false;
        const bool sent=local.write(frame,deadline);
        if(paced_keys&&sent&&frame.size()==8&&frame[4]==0x1c&&frame[5]==0&&frame[6]==1)
            paced_keys->push_back(Steady::now());
        if(playback_returned&&frame[4]==0x1c&&frame[5]==0&&frame.size()==7) {
            std::lock_guard lock(rig->mutex);
            if(!rig->keyed)playback_returned=false;
        }
        if(lose_key_ack&&frame.size()==8&&frame[4]==0x1c&&frame[5]==0&&frame[6]==1) {
            lose_key_ack=false;dropped=true;
            std::uint8_t byte;
            while(local.read(byte,deadline)){}
        }
        return sent;
    }
    bool read(std::uint8_t& value,Deadline deadline) override {
        if(!if_reply.empty()){value=if_reply.front();if_reply.pop_front();return true;}
        return !dropped&&local.read(value,deadline);
    }
    std::uint8_t output_select() const {return if_output;}
};
}

namespace datapump::audio {
// Replace only audio device I/O and the CI-V byte transport. Production
// profile setup, power mapping, interlocks, queue and PTT cleanup are used.
void capture(std::uint32_t rate,const std::string& device,const CaptureCallback& consume,
             std::stop_token stop,StreamFormatCallback format,Options options) {
    if(device==manual_device) {
        check(rate==48000&&!options.exclusive&&options.capture_channels==ChannelMode::right_mono,
              "Manual RX did not use shared right-channel capture");
        ++capture_opens;
        format({rate,options.minimum_hardware_rate?48000u:44100u,double(capture_passband_hz.load()),4096});
        auto remaining=std::span<const float>(manual_pcm);
        while(!remaining.empty()&&!stop.stop_requested()) {
            const auto n=std::min<std::size_t>(remaining.size(),2400);
            if(!consume(remaining.first(n)))return;
            remaining=remaining.subspan(n);
        }
        // An ordinary receiver has no EOF. Do not flush a partial decode
        // by signaling a gap after the last fixture sample.
        while(!stop.stop_requested())std::this_thread::sleep_for(std::chrono::milliseconds(1));
        return;
    }
    check(rate==48000&&device==codec&&options.exclusive&&options.minimum_hardware_rate==48000&&
          options.capture_channels==ChannelMode::left_mono&&options.request_capture_timing,"Wrong tunnel RX route");
    ++capture_opens;
    format({rate,48000,double(capture_passband_hz.load()),4096});
    std::array<float,480> pcm;
    pcm.fill(.125f);
    while(!stop.stop_requested()) {
        if(capture_error.exchange(false))throw std::runtime_error("Injected capture failure");
        if(gap.exchange(false))options.capture_discontinuity();
        if(overflow.exchange(false)) {
            std::vector<float> excessive(4*48000+1,.125f);
            if(!consume(excessive))break;
        }
        if(!consume(pcm))break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& next,
              std::stop_token stop,StreamFormatCallback format,ChannelMode channels,Options options) {
    check(rate==48000&&device==codec&&channels==ChannelMode::stereo&&options.exclusive&&
          options.minimum_hardware_rate==48000&&options.interactive_playback&&options.transmit_gain==1.,
          "Wrong tunnel TX route, rate or PCM gain");
    ++playback_opens;
    playback_returned=false;
    if(fail_open)throw std::runtime_error("Injected output open failure");
    format({rate,48000,3900,4096});
    {
        std::lock_guard lock(rig->mutex);
        check(!active_transport||active_transport->output_select()==(expected_echo_if?1:0),
              "Transmit did not retain the selected receive audio output");
        check(rig->keyed,"Tunnel playback opened without verified PTT");
        check(rig->split==1,"Tunnel did not retain split operation");
        const auto expected_rx_mode=expected_echo_if?Fake::Bytes{5,0,1}:
            expected_ssb_rx?Fake::Bytes{1,1,1}:Fake::Bytes{5,1,1};
        check(rig->mode[0]==expected_rx_mode,
              "Tunnel did not retain the expected receive mode");
        check(rig->mode[1]==Fake::Bytes{5,1,1},"Tunnel did not retain FM-D transmit mode");
        check(rig->filter_width==(expected_ssb_rx?0x40:0x34),"Tunnel did not retain the expected FM-D filter");
        const auto requested=datapump::satellite::ic7100_drive_watts(
            hz(rig->frequency[1]),expected_power_watts);
        const auto limit=datapump::satellite::ic7100_power_scale_watts(hz(rig->frequency[1]));
        const auto percent=unsigned(std::lround(100.*requested/limit));
        const auto raw=(percent*255+50)/100;
        const Fake::Bytes expected{std::uint8_t(raw/100),std::uint8_t((raw/10%10)*16+raw%10)};
        check(rig->power[hz(rig->frequency[1])>=400000000?1:0]==expected,
          "Tunnel did not set the requested station watts on its TX band");
    }
    if(cancel) {cancel->request_stop();playback_returned=true;return;}
    std::array<float,480> pcm;
    std::size_t samples=0;
    while(!stop.stop_requested()) {
        std::size_t count=0;
        {
            struct Filling {
                Filling(){filling_audio=true;}
                ~Filling(){filling_audio=false;}
            } filling;
            count=next(pcm);
        }
        if(!count)break;
        check(count<=pcm.size(),"Unbounded tunnel playback copy");
        for(std::size_t i=0;i<count;++i) {
            if(paced_keys)check(std::isfinite(pcm[i])&&std::abs(pcm[i])<=1.f,"Invalid Auto PCM");
            else if(expected_field_pcm.empty())check(pcm[i]==.25f,"Tunnel altered the supplied transmit PCM");
            else check(samples+i<expected_field_pcm.size()&&pcm[i]==expected_field_pcm[samples+i],
                       "Tunnel altered the scheduled DP0SNX waveform");
        }
        samples+=count;
        if(fail_playback)throw std::runtime_error("Injected output underrun");
        if(!paced_keys)std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(paced_keys?samples>0:samples==(expected_field_pcm.empty()?1440:expected_field_pcm.size()),
          "Tunnel did not emit exactly one supplied PCM block");
    ++keyed_frames;
    playback_returned=true;
}

void recording_roundtrip() {
    using gui::tunnel_ui::PassRecording;
    using gui::tunnel_ui::FieldSearch;
    const auto dir=std::filesystem::temp_directory_path()/
        ("datapump-tunnel-recording-"+std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    std::array<float,1440> first{}, second{};
    for(std::size_t i=0;i<first.size();++i) {
        first[i]=float(int(i%601)-300)/997.f;
        second[i]=float(int(i%389)-194)/701.f;
    }
    std::string finished;
    {
        PassRecording recording(dir);
        recording.event("pass-start profile=legacy");
        recording.audio(1798714094.,145825000.,"FM-D",false,first);
        recording.event("slot key=1798714094 playback=complete");
        recording.event("escaped\tfield\nend");
        const auto bad=std::numeric_limits<float>::quiet_NaN();
        const std::array<float,1> invalid{bad};
        recording.audio(1798714098.,145825000.,"FM-D",false,invalid);
        recording.audio(1798714102.,145814750.,"USB-D",true,second,std::pair{-32.5,16.25});
        recording.audio(1798714106.125,145825000.,"IF-inverted",true,first,std::pair{0.,.25},
                        FieldSearch::Projection{1798714106.125,1440,-1234.5,1.25,-2.125});
        recording.event("slot position=145 value=177");
        finished=recording.finish();
        check(finished.find("saved")!=std::string::npos&&
              finished.find("1 audio blocks missing")!=std::string::npos&&
              finished.find("event rows missing")==std::string::npos,
              "Pass recording status did not report only the missing block");
    }
    std::ifstream in(dir/"capture.f32le",std::ios::binary);
    std::vector<float> stored(first.size()+second.size()+first.size());
    std::array<char,4> raw{};
    for(auto& value:stored) {
        in.read(raw.data(),4);
        check(in.gcount()==4,"Pass recording PCM file was truncated");
        std::uint32_t bits=0;
        for(unsigned b=0;b<4;++b)bits|=std::uint32_t(static_cast<unsigned char>(raw[b]))<<(b*8);
        value=std::bit_cast<float>(bits);
    }
    check(std::equal(first.begin(),first.end(),stored.begin())&&
          std::equal(second.begin(),second.end(),stored.begin()+first.size())&&
          std::equal(first.begin(),first.end(),stored.begin()+first.size()+second.size()),
          "Pass recording changed an original float sample");
    std::ifstream map(dir/"capture.tsv");
    std::string header,a,b,c;
    std::getline(map,header);std::getline(map,a);std::getline(map,b);std::getline(map,c);
    check(header=="seq\tutc\tdial_hz\tmode\tdiscontinuity\tsample_offset\tsamples\tstart_hz\tend_hz"
                  "\tview_utc\tview_samples\tview_offset_hz\tview_start_hz\tview_end_hz"&&
          a.find("1798714094")!=std::string::npos&&a.find("FM-D")!=std::string::npos&&
          a.ends_with("\t0\t1440\t-\t-\t-\t-\t-\t-\t-")&&b.find("1798714102")!=std::string::npos&&
          b.ends_with("\tUSB-D\t1\t1440\t1440\t-32.5\t16.25\t-\t-\t-\t-\t-")&&
          c.ends_with("\tIF-inverted\t1\t2880\t1440\t0\t0.25\t1798714106.125\t1440\t-1234.5\t1.25\t-2.125"),
          "Pass recording map lost UTC, tuning, format or discontinuity");
    std::ifstream events(dir/"events.log");
    std::string all((std::istreambuf_iterator<char>(events)),{});
    check(all.find("capture_summary dropped_audio_blocks=1 dropped_audio_samples=1 dropped_events=0")!=std::string::npos&&
          all.find("escaped\\tfield\\nend")!=std::string::npos&&
          all.find("pass-start profile=legacy")!=std::string::npos&&
          all.find("value=177")!=std::string::npos,
          "Pass recording did not preserve operator events and explicit capture loss");
    rejects([&]{PassRecording duplicate(dir);},"already exists");
    std::filesystem::remove_all(dir);

    const auto event_dir=dir.string()+"-events";
    {
        PassRecording events_only(event_dir);
        for(unsigned i=0;i<2048;++i)events_only.event(1798714094.5,"operator event-"+std::to_string(i));
        const auto summary=events_only.finish();
        check(summary.find("event rows missing")==std::string::npos,
              "Event-only 2048-row burst lost evidence");
    }
    std::ifstream persisted(std::filesystem::path(event_dir)/"events.log");
    const std::string event_log((std::istreambuf_iterator<char>(persisted)),{});
    std::size_t rows=0;for(char c:event_log)if(c=='\n')++rows;
    check(rows==2049&&event_log.find("\t1798714094.5\toperator event-0\n")!=std::string::npos&&
          event_log.find("\t1798714094.5\toperator event-2047\n")!=std::string::npos,
          "Event-only 2048-row burst lost records or submit-time timestamps");
    std::filesystem::remove_all(event_dir);

    const auto overflow_dir=dir.string()+"-overflow";
    {
        PassRecording events_only(overflow_dir);
        static_assert(PassRecording::event_limit>=4096);
        for(unsigned i=0;i<PassRecording::event_limit+2;++i)events_only.event(1798714094.5,"operator event");
        check(events_only.finish().find("2 event rows missing")!=std::string::npos,
              "Pass recording event ceiling did not expose overflow");
    }
    std::ifstream overflow_events(std::filesystem::path(overflow_dir)/"events.log");
    const std::string overflow_log((std::istreambuf_iterator<char>(overflow_events)),{});
    check(overflow_log.find("capture_summary dropped_audio_blocks=0 dropped_audio_samples=0 dropped_events=2")
              !=std::string::npos,
          "Event-only overflow count was not persisted");
    std::filesystem::remove_all(overflow_dir);
}
}

int main() try {
    using namespace datapump::gui;
    datapump::audio::recording_roundtrip();
    matrix_ui::SatelliteHardware hardware;
    hardware.discover=[](auto,auto) {return matrix_ui::Ic7100Usb{"/dev/ttyUSB4",codec,"TEST",generation,{}};};
    hardware.playback=[](const auto&) {return matrix_ui::Ic7100Playback{"Fixture playback",muted};};
    const auto original_frequency=rig->frequency,original_modes=rig->mode,original_power=rig->power;
    tunnel_ui::Radio radio(hardware,[]{auto result=std::make_unique<Transport>();active_transport=result.get();return result;});
    const tunnel_ui::RadioTuning dials{145825000,145825000};
    std::array<float,1440> pcm;pcm.fill(.25f);
    {
        auto expected=matrix_ui::Ic7100Usb{"/dev/ttyUSB4",codec,"TEST","different-generation",{}};
        tunnel_ui::Radio bound(hardware,tunnel_ui::Radio::TransportFactory{},expected);
        const auto before=key_count();
        rejects([&]{bound.transmit(dials,10,pcm,true);},"station changed");
        check(key_count()==before&&!capture_opens,"Mismatched prebound USB device reached capture or PTT");
        bound.stop();
    }
    const auto send=[&] {radio.transmit(dials,10,pcm,true);};
    rejects([&]{radio.transmit(dials,10,pcm,false);},"approval");
    rejects([&]{radio.transmit(dials,0,pcm,true);},"watts");
    rejects([&]{radio.transmit(dials,std::numeric_limits<double>::infinity(),pcm,true);},"watts");
    rejects([&]{radio.receive(145825000,0);},"samples");
    rejects([&]{radio.receive(145825000,48001);},"samples");
    rejects([&]{radio.receive_ssb(145825000,0);},"samples");
    rejects([&]{radio.receive_ssb(145825000,48001);},"samples");
    rejects([&]{radio.receive(std::numeric_limits<double>::quiet_NaN(),480);},"dial");
    pcm[0]=std::numeric_limits<float>::infinity();
    rejects(send,"PCM");pcm[0]=.25f;
    const std::vector<float> too_long(tunnel_ui::radio_max_transmit_samples+1,.25f);
    rejects([&]{radio.transmit(dials,10,too_long,true);},"PCM");
    std::stop_source already_cancelled;already_cancelled.request_stop();
    rejects([&]{radio.transmit(dials,10,pcm,true,already_cancelled.get_token());},"cancel");
    check(rig->commands.empty()&&!capture_opens&&!playback_opens,"Invalid tunnel operation touched hardware");

    const auto first=radio.receive(dials.rx_hz,240);
    const auto suffix=radio.receive(dials.rx_hz,480);
    check(first.pcm.size()==240&&suffix.pcm.size()==240&&first.discontinuity&&!suffix.discontinuity&&
          first.start_utc>0&&std::abs(suffix.start_utc-first.start_utc-.005)<1e-6&&
          first.pcm.front()==.125f&&first.rx_hz==dials.rx_hz,"Tunnel bounded RX prefix or timestamp lost");
    const auto doppler_rx=radio.receive(dials.rx_hz+100,480);
    check(!doppler_rx.discontinuity&&key_count()==0&&capture_opens==1,"RX Doppler reset capture or requested PTT");
    {
        std::lock_guard lock(rig->mutex);
        for(const auto& command:rig->commands)
            check(command!=Fake::Bytes{0x16,0x22}&&command!=Fake::Bytes{0x16,0x48}&&command!=Fake::Bytes{0x1a,3},
                  "FM-D queried an unavailable SSB-only noise blanker, manual notch or IF-width setting");
    }
    radio.pause_receive();overflow=true;
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    check(radio.receive(dials.rx_hz+100,480).discontinuity&&capture_opens==1,
          "Explicit idle discard retained audio backlog or reopened capture");
    const auto beacon=radio.receive_usb(145824000,480);
    {
        std::lock_guard lock(rig->mutex);
        check(beacon.discontinuity&&!rig->keyed&&rig->mode[0]==Fake::Bytes{1,1,1}&&rig->split==0,
              "Passive beacon observation did not use receive-only USB-D");
    }
    rejects([&]{radio.receive_usb(29999,480);},"30 kHz");
    rejects([&]{radio.receive_time(29999,480);},"30 kHz");
    const auto low_time=radio.receive_time(30000,480);
    check(low_time.rx_hz==30000&&low_time.discontinuity&&rig->receive_dsp[0x12]==3&&
          rig->mode[0]==Fake::Bytes{1,1,1}&&rig->split==0&&rig->filter_width==0x34,
          "Time receiver did not use slow-AGC USB-D at the IC-7100's 30 kHz low edge");
    check(!radio.receive_time(30000,480).discontinuity&&radio.receive_time(30100,480).discontinuity,
          "Time receiver did not delimit captures at a small dial change");
    const auto if_block=radio.receive_if(145825000,480);
    {
        std::lock_guard lock(rig->mutex);
        check(if_block.rx_hz==145825000&&if_block.discontinuity&&active_transport&&
              active_transport->output_select()==1&&!rig->keyed&&rig->receive_dsp[0x12]==1&&
              rig->mode[0]==Fake::Bytes{5,0,1}&&rig->split==0,
              "12 kHz IF API did not select receive-only wide FM at commanded center");
    }
    check(radio.receive_if(145825100,480).discontinuity,
          "IF RF retune was not marked as a receive discontinuity");
    rejects([&]{radio.receive_if(29999,480);},"30 kHz");
    const auto af_time=radio.receive_time(59000,480);
    check(af_time.discontinuity&&active_transport->output_select()==0&&
          rig->mode[0]==Fake::Bytes{1,1,1}&&rig->receive_dsp[0x12]==3,
          "IF to USB-D time reception did not restore demodulated AF with slow AGC");
    const auto fm=radio.receive(dials.rx_hz,480);
    check(fm.discontinuity&&key_count()==0&&capture_opens==1&&rig->receive_dsp[0x12]==1,
          "Returning to FM keyed, reopened capture or retained borrowed slow AGC");
    {
        std::lock_guard lock(rig->mutex);
        rig->receive_dsp[0x22]=rig->receive_dsp[0x48]=1;
    }
    expected_ssb_rx=true;
    const tunnel_ui::RadioTuning slow_dials{dials.rx_hz,dials.tx_hz,true};
    const auto ssb=radio.receive_ssb(slow_dials.rx_hz,480);
    {
        std::lock_guard lock(rig->mutex);
        check(ssb.discontinuity&&!rig->keyed&&rig->mode[0]==Fake::Bytes{1,1,1}&&
              rig->split==0&&rig->filter_width==0x40&&
              !rig->receive_dsp[0x22]&&!rig->receive_dsp[0x48],
              "Slow page receive did not configure wide USB-D");
    }
    std::size_t emitted=0;
    radio.transmit(slow_dials,10,pcm,true,{}, {}, {},[&](std::span<const float> block) {
        {std::lock_guard lock(rig->mutex);check(rig->keyed,"Tunnel exposed uplink audio before PTT was verified");}
        emitted+=block.size();
    });
    unkeyed();
    check(emitted==pcm.size(),"Tunnel waterfall source omitted keyed uplink samples");
    {
        std::lock_guard lock(rig->mutex);
        check(rig->mode[0]==Fake::Bytes{1,1,1}&&rig->mode[1]==Fake::Bytes{5,1,1}&&rig->split==1,
              "PTT release lost USB-D receive or FM-D uplink");
    }
    const auto retuned=radio.receive_ssb(slow_dials.rx_hz+100,480);
    check(retuned.discontinuity&&key_count()==1,
          "SSB tuning change was not marked as a coherent receive discontinuity");
    expected_ssb_rx=false;
    check(radio.receive(dials.rx_hz,480).discontinuity,"Returning to FM did not report a discontinuity");
    {
        std::lock_guard lock(rig->mutex);
        check(rig->receive_dsp[0x22]&&rig->receive_dsp[0x48],
              "Tunnel did not restore the USB-D noise blanker and notch settings");
    }
    const auto before_muted=key_count();
    muted=true;rejects(send,"muted");muted=false;unkeyed();
    check(key_count()==before_muted,"Muted playback requested PTT");
    const auto before_open_failure=key_count();
    fail_open=true;rejects(send,"open failure");fail_open=false;unkeyed();
    check(key_count()==before_open_failure,"Output-open failure requested PTT");
    send();unkeyed();
    const auto echo=radio.receive(dials.rx_hz,480);
    check(echo.discontinuity&&echo.pcm.front()==.125f&&capture_opens==1&&keyed_frames==2,
          "Delayed simplex echo reopened capture or retained keyed samples");
    const auto before_doppler=key_count();
    bool prepared=false,checked=false;
    rejects([&]{radio.transmit(dials,10,pcm,true,{},[&]{prepared=true;return dials;},
            [&]{checked=prepared;return false;});},"cancelled before PTT");
    check(checked&&key_count()==before_doppler,"An expired window allowed PTT after slow preparation");
    unkeyed();
    serial_delay_ms=2;
    radio.transmit(dials,10,pcm,true,{},[]{return tunnel_ui::RadioTuning{145825150,145824850};});
    serial_delay_ms=0;
    unkeyed();
    {
        std::lock_guard lock(rig->mutex);
        check(hz(rig->frequency[0])==145825150&&hz(rig->frequency[1])==145824850,
              "Pre-key Doppler update did not reach both VFOs");
    }
    check(key_count()==before_doppler+1,"Doppler update retried PTT");
    radio.transmit({435825000,145825000},10,pcm,true);unkeyed();
    expected_power_watts=1.;radio.transmit({145825000,435825000},1,pcm,true);unkeyed();
    expected_power_watts=50.;radio.transmit({145825000,435825000},50,pcm,true);unkeyed();
    expected_power_watts=10.;
    const auto before_error=key_count();
    bool incomplete_reported=false;
    fail_playback=true;
    rejects([&]{radio.transmit(dials,10,pcm,true,{},{},{},{},{},[&]{incomplete_reported=true;});},"underrun");
    fail_playback=false;unkeyed();
    check(!incomplete_reported,"An underrun reported the complete source as played");
    check(key_count()==before_error+1,"Failed TX retried PTT");
    std::stop_source interrupted;cancel=&interrupted;
    rejects([&]{radio.transmit(dials,10,pcm,true,interrupted.get_token());},"cancel");
    cancel=nullptr;unkeyed();
    rejects([&]{radio.transmit(dials,10,pcm,true,{},[]{return tunnel_ui::RadioTuning{435825000,145825000};});},"band");
    unkeyed();
    const auto before_ack=key_count();lose_key_ack=true;
    rejects(send,"reply");unkeyed();
    check(key_count()==before_ack+1,"Lost TX acknowledgement repeated the key request");
    radio.stop();
    {
        std::lock_guard lock(rig->mutex);
        check(!rig->keyed&&rig->frequency==original_frequency&&rig->mode==original_modes&&rig->power==original_power,
              "Tunnel did not restore borrowed radio controls");
    }
    {
        tunnel_ui::Radio narrow_capture(hardware,[]{auto result=std::make_unique<Transport>();active_transport=result.get();return result;});
        auto narrow_dials=tunnel_ui::RadioTuning{145825000,145825000,false,true};
        narrow_dials.echo_if=true;
        const auto unchanged=key_count();
        capture_passband_hz=3900;
        rejects([&]{narrow_capture.transmit(narrow_dials,10,pcm,true);},"18 kHz");
        check(key_count()==unchanged&&active_transport->output_select()==0,
              "Narrow capture changed IF output or reached PTT");
        narrow_capture.stop();
        capture_passband_hz=20000;
    }
    {
        tunnel_ui::Radio scheduled(hardware,[]{auto result=std::make_unique<Transport>();active_transport=result.get();return result;});
        auto field_dials=tunnel_ui::RadioTuning{145825000,145825000,false,true};
        field_dials.echo_if=true;
        auto quiet_field=field_dials;quiet_field.allow_drive=false;
        const auto unchanged=key_count();
        auto non_scheduled=quiet_field;non_scheduled.scheduled_fm=false;
        rejects([&]{scheduled.transmit(non_scheduled,10,pcm,true);},"Wide IF echo capture");
        check(key_count()==unchanged,"Invalid Wide IF echo route reached PTT");
        expected_echo_if=true;
        const auto up=tunnel::transmit("AB3PI","DP0SNX",tunnel::sonate::field(0,166));
        expected_field_pcm=up;
        scheduled.transmit(quiet_field,10,up,true,{},[&]{return quiet_field;});
        expected_field_pcm={};
        unkeyed();
        check(active_transport->output_select()==1,
              "Echo IF output was changed to audio at the PTT edge");
        const auto echo=scheduled.receive_if(145825000,480);
        check(echo.discontinuity&&echo.rx_hz==145825000&&echo.pcm.front()==.125f&&
              active_transport->output_select()==1,
              "Scheduled Wide IF echo did not preserve the powered split and raw IF");
        check(!scheduled.receive_if(145825000,480).discontinuity,
              "Unchanged Wide IF echo polling lost capture continuity");
        rejects([&]{scheduled.receive(145825000,480);},"use receive_if");
        check(active_transport->output_select()==1,
              "Non-IF receive path touched a selected Wide IF echo stream");
        const auto after_scheduled=key_count();
        rejects([&]{scheduled.transmit(quiet_field,10,pcm,true,{},[&]{
            auto changed=quiet_field;changed.ssb_rx=true;return changed;
        });},"profile");
        check(key_count()==after_scheduled,"Doppler callback changed the receive profile before PTT");
        rejects([&]{auto changed=quiet_field;changed.echo_if=false;
                    scheduled.transmit(changed,10,pcm,true);},"profile changed");
        check(key_count()==after_scheduled,"Changed scheduled FM-D profile reached PTT");
        scheduled.stop();
        expected_echo_if=false;
    }
    {
        auto unknown=hardware;
        unknown.native_mixer=true;
        unknown.playback=[](const auto&) {return matrix_ui::Ic7100Playback{};};
        tunnel_ui::Radio scheduled(unknown,[]{auto result=std::make_unique<Transport>();active_transport=result.get();return result;});
        const tunnel_ui::RadioTuning field_dials{145825000,145825000,false,true};
        const auto before=key_count();
        rejects([&]{scheduled.transmit(field_dials,10,pcm,true);},"playback level is unknown");
        check(key_count()==before,"Unknown paired codec metadata reached PTT");
        scheduled.stop();
        tunnel_ui::Settings settings;
        auto ordinary=dials;
        settings.prepare_fm(ordinary);
        rejects([&]{scheduled.transmit(ordinary,10,pcm,true);},"playback level is unknown");
        check(key_count()==before,"Unknown Auto packet playback reached PTT");
        scheduled.stop();
    }
    {
        // Exercise the same Auto policy for ordinary packets, noise and
        // USB-D return probes. No system mixer is opened by this fixture.
        tunnel_ui::Settings settings;
        settings.tx_power={0,.5};
        auto ordinary=dials;
        settings.prepare_fm(ordinary);
        check(!ordinary.scheduled_fm&&ordinary.allow_drive&&
              settings.planned_radio_watts(145825000)==25.&&
              settings.planned_radio_watts(435825000)==25.2,
              "Tunnel scaled Auto missed the next available RF step or codec reference");
        auto probe=slow_dials;
        settings.prepare_fm(probe);
        check(probe.ssb_rx&&probe.allow_drive,"USB-D reply disabled the FM-D uplink reference");
        for(double gain:{0.,1.01,1.75}) {
            settings.volume=gain;
            auto option=dials;
            settings.prepare_fm(option);
            check(!option.allow_drive,"Auto changed the codec with zero or boosted TX Volume");
            settings.prepare_fm(option,true);
            check(!option.allow_drive,"Scheduled FM-D compounded digital gain");
        }
        settings.volume=.75;
        settings.tx_power={25.};
        auto fixed=dials;
        settings.prepare_fm(fixed);
        check(!fixed.allow_drive&&settings.planned_radio_watts(435825000)==24.85,
              "Fixed Tunnel power changed the mixer or exceeded its ceiling");
        settings.prepare_fm(fixed,true);
        check(fixed.allow_drive,"Manual scheduled FM-D lost its paired drive reference");
        auto paired=hardware;
        paired.native_mixer=true;
        bool edited=false;
        paired.playback=[&](const auto&) {
            return matrix_ui::Ic7100Playback{edited?"Operator edit":"Paired FM reference",false,false,true};
        };
        tunnel_ui::Radio auto_radio(paired,[]{auto result=std::make_unique<Transport>();active_transport=result.get();return result;});
        const auto before=key_count();
        rejects([&]{auto_radio.transmit(probe,10,pcm,true,{},[&]{return probe;},[&] {
            edited=true;return true;
        });},"playback changed");
        edited=false;
        rejects([&]{auto_radio.transmit(ordinary,10,pcm,true,{},[&]{return dials;});},"profile");
        check(key_count()==before,"Changed Auto drive or callback profile reached PTT");
        ordinary.tx_hz=435825000;
        expected_power_watts=25.2;
        settings.tx_power={0,.5};
        auto_radio.transmit(ordinary,settings.planned_radio_watts(ordinary.tx_hz),pcm,true);
        unkeyed();
        edited=true;
        rejects([&]{auto_radio.transmit(ordinary,25.2,pcm,true);},"playback changed");
        check(key_count()==before+1,"A stale paired playback setting triggered another TX");
        auto_radio.stop();
        expected_power_watts=10.;
    }
    {
        tunnel_ui::Radio scheduled(hardware,[]{auto result=std::make_unique<Transport>();active_transport=result.get();return result;});
        const tunnel_ui::RadioTuning field_dials{145825000,145825000,false,true};
        const auto before_missed=key_count();
        bool typed=false;
        try {
            scheduled.transmit(field_dials,10,pcm,true,{},[&]{return field_dials;},[]()->bool {
                throw tunnel_ui::MissedSlot("scheduled slot expired before PTT");
            });
        } catch(const tunnel_ui::MissedSlot& error) {
            typed=std::string_view(error.what())=="scheduled slot expired before PTT";
        }
        check(typed&&key_count()==before_missed,"Missed slot lost its type or reached PTT");
        scheduled.stop();
    }
    radio.receive(dials.rx_hz,480);
    generation="2";rejects([&]{radio.receive(dials.rx_hz,480);},"changed");generation="1";
    radio.stop();
    radio.receive(dials.rx_hz,480);gap=true;
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    check(radio.receive(dials.rx_hz,480).discontinuity,"Capture gap became continuous received silence");
    capture_error=true;
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    rejects([&]{radio.receive(dials.rx_hz,480);},"capture failure");radio.stop();
    radio.receive(dials.rx_hz,480);overflow=true;
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    rejects([&]{radio.receive(dials.rx_hz,480);},"backlog");radio.stop();
    unkeyed();
    // Physical/external PTT can defeat an RX command. Preserve the failure
    // explicitly; never report a successful handoff or retry the send.
    radio.receive(dials.rx_hz,480);
    {
        std::lock_guard lock(rig->mutex);rig->held_ptt=true;
    }
    const auto before_held=key_count();
    bool fully_played=false;
    rejects([&]{radio.transmit(dials,10,pcm,true,{},{},{},{},{},[&]{fully_played=true;});},
            "PTT release unconfirmed");
    check(fully_played&&key_count()==before_held+1,
          "Unconfirmed PTT release hid completed audio or repeated TX");
    {
        std::lock_guard lock(rig->mutex);rig->held_ptt=false;rig->keyed=0;playback_returned=false;
    }
    rejects([&]{radio.stop();},"restoration unconfirmed");
    const auto final_if=radio.receive_if(60000,480);
    check(final_if.rx_hz==60000&&active_transport&&active_transport->output_select()==1,
          "IF was not reacquired after a failed session cleanup");
    radio.transmit(dials,10,pcm,true);unkeyed();
    check(active_transport->output_select()==0,
          "Transmit did not switch from IF to ordinary USB AF");
    radio.receive_if(60000,480);
    radio.stop();
    check(!active_transport&&released_output==0,
          "Stopping the IF session did not restore the prior AF output selection");
    capture_passband_hz=3900;
    const auto before_narrow_path=rig->commands.size();
    rejects([&]{radio.receive_if(60000,480);},"18 kHz");
    check(rig->commands.size()==before_narrow_path,
          "IF passband failure changed the radio output before verification");
    radio.stop();capture_passband_hz=20000;
    {
        const auto keys_before=key_count(),capture_before=capture_opens.load(),played=playback_opens;
        matrix_ui::SatelliteHardware manual;
        manual.discover=[](auto,auto)->matrix_ui::Ic7100Usb {
            throw std::runtime_error("Manual reception searched for the IC-7100");
        };
        manual.satellite_clock=[]()->double {throw std::runtime_error("Manual RX consulted a predicted pass");};
        tunnel_ui::Job job;
        auto& s=job.settings;
        s.live=s.manual=true;s.input_device=manual_device;s.input_channels="right";
        s.divider=1;s.shift_hz=145825000;
        tunnel_ui::Memory memory;
        tunnel_ui::Events events;
        job.action=tunnel_ui::Action::send;
        rejects([&]{tunnel_ui::run(job,memory,manual,events,{});},"receive only");
        job.action=tunnel_ui::Action::monitor;s.probes=true;
        rejects([&]{tunnel_ui::run(job,memory,manual,events,{});},"receive only");
        check(capture_before==capture_opens,"Rejected Manual TX opened audio");
        s.probes=false;
        const Bytes source{'r','x'};
        const auto sealed=tunnel::seal_page(s.keys,s.channel,source,1766700000);
        tunnel::Sender sender(sealed,s.divider,1,0,true);
        while(auto payload=sender.next_payload()) {
            const auto frame=tunnel::transmit("AB3PI","ARISS",*payload,
                {.path_repeated=true,.opening_flags=5,.closing_flags=3});
            manual_pcm.insert(manual_pcm.end(),frame.begin(),frame.end());
            manual_pcm.resize(manual_pcm.size()+12000);
        }
        check(manual_pcm.size()<4*tunnel_ui::radio_sample_rate,"Manual fixture exceeds the capture queue");
        std::stop_source finish;
        std::size_t observed=0,recovered=0;
        events.samples=[&](std::span<const float> pcm,bool ssb) {
            check(!ssb,"Manual FM audio entered USB-D");
            observed+=pcm.size();
            if(observed>=manual_pcm.size())finish.request_stop();
        };
        events.received=[&](tunnel::Message message) {
            check(message.bytes==source,"Manual receiver returned the wrong page");
            ++recovered;
        };
        capture_passband_hz=3900;
        tunnel_ui::run(job,memory,manual,events,finish.get_token());
        check(observed==manual_pcm.size()&&recovered==1&&memory.listeners.empty(),
              "Free-running manual receiver lost the page or used the tracked relay history");
        s.divider=0;s.wide_if=true;
        rejects([&]{tunnel_ui::run(job,memory,manual,events,{});},"18 kHz");
        check(capture_opens==capture_before+2&&key_count()==keys_before&&played==playback_opens,
              "Manual RX touched PTT or playback or reopened capture");

        // Exercise the same automatic startup and teardown as the GUI. The
        // invalid map draft should have no bearing on the manual decoder.
        using F=ui::Field;
        using C=ui::Command;
        manual.satellite_clock={};
        tunnel_ui::Controller panel(manual,true);
        panel.radio_input(true,manual_device,"right",145825000);
        panel.show(true);
        panel.edit(F::tunnel_latitude,"-");
        panel.select(F::tunnel_divider,"1");
        const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(panel.field(F::tunnel_received).records.empty()&&std::chrono::steady_clock::now()<limit) {
            panel.poll(true);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        check(panel.passive()&&panel.field(F::tunnel_received).records.size()==1,
              "Automatic Manual RX failed to present the page");
        panel.edit(F::tunnel_message,"draft");
        panel.poll(true);
        check(panel.passive()&&!panel.enabled(C::tunnel_transmit)&&!panel.enabled(C::tunnel_transmit_noise)&&
              capture_opens==capture_before+3,"Composing a message interrupted Manual RX or enabled TX");
        panel.show(true,{}, {},false,5,{},true);
        panel.poll(true);
        check(!panel.running()&&key_count()==keys_before&&played==playback_opens,
              "Prediction settings left the Manual stream running or keyed the radio");
    }
    {
        // The same sealed page is too late for Auto, but the operator
        // may instead approve a percentage-limited partial continuation.
        using namespace tunnel_ui;
        Memory memory;
        Job job;
        auto& settings=job.settings;
        settings.site={30.5052,-97.8203,240};
        settings.live=settings.approved=true;
        settings.target="sonate-2";settings.callsign="AB3PI";settings.tx_power.watts=10;
        job.action=Action::send;job.data={'a','b','3','p','i'};
        memory.mission.station(settings.site);
        const auto epoch=memory.mission.orbit(59112)->epoch_utc();
        const auto record=tunnel::seal_page({},"0",job.data,static_cast<std::int64_t>(epoch));
        auto& prior=memory.tx;
        prior.records.push_back(record);prior.divider=100;prior.page=true;
        prior.sonate_required=54;prior.attempted.set(0);prior.relay_id=settings.target;
        const auto automatic=offer_pass(memory.mission,settings,epoch,2,false,&prior);
        check(automatic&&automatic->plan.minimum_span_seconds>8.,"Missing Auto continuation fixture");
        settings.sweep_policy=SweepPolicy::pass_budget;
        settings.pass_percent=25;
        job.pass=offer_pass(memory.mission,settings,epoch,2,false,&prior);
        check(job.pass&&job.pass->plan.exchanges()>3,"Missing late-attachment fixture pass");
        const auto& plan=job.pass->plan;
        const auto last=tunnel::sonate::slot_at(plan.exchange_start(plan.exchanges()-1));
        const auto code=tunnel::sonate::encode(record);
        const auto up=tunnel::transmit("AB3PI","DP0SNX",tunnel::sonate::field(last.pilot,code.at(last.position)));
        const auto before=key_count();
        auto station=hardware;
        auto start=std::chrono::steady_clock::now();
        station.satellite_clock=[&] {
            return last.utc-2.85+std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        };
        const auto transport=[] {
            auto result=std::make_unique<Transport>();active_transport=result.get();return result;
        };
        std::string status;
        bool waiting=false;
        Events events;
        events.status=[&](std::string message) {
            if(message.starts_with("Waiting for IC-7100 USB"))waiting=true;
            status=std::move(message);
        };
        auto late=job;
        late.settings.sweep_policy=SweepPolicy::automatic;
        late.settings.pass_percent=0;
        late.pass=automatic;
        auto late_station=station;
        late_station.satellite_clock=[&]{return automatic->end()-6.;};
        rejects([&]{run(late,memory,late_station,events,{},transport);},"expired before radio preparation");
        check(key_count()==before&&!active_transport&&prior.attempted.count()==1,
              "A late Auto continuation reached PTT or altered sealed progress");
        auto stale=job;
        stale.pass->correction=satellite::Adjustment{1.,0.,epoch};
        rejects([&]{run(stale,memory,station,events,{},transport);},"prediction changed");
        check(key_count()==before&&!active_transport,"Changed prediction reached physical setup");
        // Interrupt a real session after the capture opens, before the
        // fixture's last key. Both exits must release the radio first,
        // retain the primary error, and drain the journal with its path.
        for(bool fail:{false,true}) {
            auto interrupted=job;
            interrupted.settings.record_pass=true;
            std::stop_source cancel;
            Events notify;
            std::string final;
            notify.status=[&](std::string message) {
                if(message.starts_with("SONATE-2 armed · Pass recording active")) {
                    if(fail)throw std::runtime_error("Injected session failure");
                    cancel.request_stop();
                }
                final=std::move(message);
            };
            start=std::chrono::steady_clock::now();
            try {run(interrupted,memory,station,notify,cancel.get_token(),transport);}
            catch(const std::exception& e) {
                if(!fail)throw;
                final=e.what();
            }
            constexpr std::string_view prefix="Pass recording saved · ";
            const auto at=final.find(prefix);
            check(final.starts_with(fail?"Injected session failure":"Cancelled")&&at!=final.npos&&
                  key_count()==before&&!active_transport,
                  "Interrupted session lost its primary error, capture path or radio release");
            const auto first=at+prefix.size();
            const std::filesystem::path dir=final.substr(first,final.find(" · ",first)-first);
            std::ifstream journal(dir/"events.log");
            const std::string rows{std::istreambuf_iterator<char>(journal),{}};
            check(rows.find(fail?"interrupted\\terror":"interrupted\\tcancelled")!=rows.npos&&
                  rows.find("\tverified\\t")==rows.npos,"Interrupted session did not drain its journal");
            journal.close();
            for(const char* name:{"capture.f32le","capture.tsv","events.log"})
                std::filesystem::remove(dir/name);
            std::filesystem::remove(dir);
        }
        start=std::chrono::steady_clock::now();
        unsigned discovers=0;
        station.discover=[&](auto port,auto serial) {
            if(!discovers++)return matrix_ui::Ic7100Usb{.error="Disconnected"};
            return hardware.discover(port,serial);
        };
        expected_field_pcm=up;
        run(job,memory,station,events,{},transport);
        expected_field_pcm={};
        check(waiting&&key_count()==before+1&&prior.last_key==last.utc&&prior.next==1&&
              prior.pending()&&status.starts_with("Partial page sent")&&status.find("resume")!=std::string::npos&&
              prior.attempted.test(last.position)&&status.find("1 scheduled 96-character field")!=std::string::npos&&
              status.find(std::to_string(plan.exchanges()-1)+" missed UTC keys")!=std::string::npos,
              "Late attachment moved a key, lost the remaining slot or sent a catch-up burst");
        unkeyed();
    }
    {
        // A fast playback device returns well before the approved second
        // exchange. Keep receiving until that key, then cancel after RX resumes.
        using namespace tunnel_ui;
        Memory memory;
        Job job;
        auto& settings=job.settings;
        settings.site={30.5052,-97.8203,240};
        settings.live=settings.approved=true;
        settings.target="sonate-2";settings.callsign="AB3PI";settings.tx_power.watts=10;
        settings.divider=5;
        job.action=Action::send;job.data={'a','b','3','p','i'};
        memory.mission.station(settings.site);
        const auto epoch=memory.mission.orbit(59112)->epoch_utc();
        job.pass=offer_pass(memory.mission,settings,epoch,job.data.size(),false);
        check(job.pass&&job.pass->plan.minimum_span_seconds>0&&!job.pass->plan.sonate_required&&
              !job.pass->plan.window.page_exchanges&&job.pass->plan.exchanges()>2,
              "Missing ordinary Auto pacing fixture");
        auto station=hardware;
        const auto start=Steady::now();
        const auto first=job.pass->plan.exchange_start(0);
        const auto interval=job.pass->plan.exchange_start(1)-first;
        station.satellite_clock=[=] {
            return first-.5+std::chrono::duration<double>(Steady::now()-start).count();
        };
        std::vector<Steady::time_point> keys;
        std::stop_source finish;
        Events events;
        events.status=[](std::string){};
        events.samples=[&](auto,bool) {if(keys.size()>=2)finish.request_stop();};
        bool completed=false;
        events.playback_complete=[&] {completed=true;};
        expected_ssb_rx=true;
        paced_keys=&keys;
        run(job,memory,station,events,finish.get_token(),[] {
            auto result=std::make_unique<Transport>();active_transport=result.get();return result;
        });
        paced_keys=nullptr;
        expected_ssb_rx=false;
        check(keys.size()==2&&std::chrono::duration<double>(keys[1]-start).count()>=.5+interval-.001&&
              finish.stop_requested()&&!completed&&!active_transport,
              "Auto advanced a key after early turnaround or failed to release on cancellation");
        unkeyed();
    }
    std::cout<<"Tunnel FM-D radio fixture passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
