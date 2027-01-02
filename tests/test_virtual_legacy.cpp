#include "datapump/audio.hpp"
#include "datapump/legacy/browser.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/satellite/rig.hpp"
#include "datapump/virtual_radio/replay.hpp"
#include "datapump/virtual_radio/station.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {
namespace legacy=datapump::legacy;
namespace vr=datapump::virtual_radio;
using namespace std::chrono_literals;
constexpr auto rate=legacy::sample_rate;

void check(bool okay,const char* message) {
    if(!okay)throw std::runtime_error(message);
}

struct Case {
    const char* id;
    legacy::Mode mode;
    vr::Practice practice;
    unsigned frequency;
    double start;
    std::string_view message;
    bool noisy=false,archive_only=false;
};
constexpr auto psk="CQ de W9XYZ virtual PSK31 7314";
constexpr Case cases[]={
    {"psk31",legacy::Mode::bpsk31,vr::Practice::psk31,1'853'500,0.,psk},
    {"noise",legacy::Mode::bpsk31,vr::Practice::psk31,1'853'500,0.,psk,true},
    {"ft8",legacy::Mode::ft8,vr::Practice::ft8,7'074'000,.5,"CQ K1QZX FN42"},
    {"ft4",legacy::Mode::ft4,vr::Practice::ft4,10'140'000,.452,"CQ K1QZX FN42"},
    {"preset",legacy::Mode::bpsk31,vr::Practice::psk31,7'070'000,0.,psk,false,true},
    {"preset_noise",legacy::Mode::bpsk31,vr::Practice::psk31,7'070'000,0.,psk,true,true},
    {"ft8_noise",legacy::Mode::ft8,vr::Practice::ft8,7'074'000,.5,"CQ K1QZX FN42",true,true},
    {"ft4_noise",legacy::Mode::ft4,vr::Practice::ft4,10'140'000,.452,"CQ K1QZX FN42",true,true}
};

void configure(const Case& c) {
    // Leave both independently drawn IC-7100 clock errors in place.
    vr::Radio radio;
    radio.practice=c.practice;
    vr::configure(radio);
    if(c.noisy&&vr::guest())vr::set_noise_db(30);
    datapump::satellite::RigPlan rig;
    rig.profile=datapump::satellite::RigProfile::console_usb;
    rig.tx_lsb=false;
    rig.rx_dial_hz=rig.tx_dial_hz=c.frequency;
    vr::endpoint()->tune(rig);
}

void receive(const Case& c) {
    vr::start_guest();
    configure(c);
    // Fixed observation window. No transmitter length, tuned decoder,
    // artificial quiet, flush or end-of-transmission hint.
    std::vector<float> pcm;
    constexpr std::size_t frames=18*rate;
    pcm.reserve(frames);
    datapump::audio::capture(rate,std::string(vr::device_id),[&](std::span<const float> input) {
        const auto chunk=input.first(std::min(input.size(),frames-pcm.size()));
        pcm.insert(pcm.end(),chunk.begin(),chunk.end());
        return pcm.size()<frames;
    });
    check(pcm.size()==frames,"guest capture ended early");
    std::map<double,std::string> tracks;
    bool heard=false;
    legacy::SignalBrowser browser(1,[&](auto config,std::string_view text) {
        if(config.mode==c.mode&&std::abs(config.carrier_hz-1500.)<80.)
            tracks[config.carrier_hz]+=text;
    });
    legacy::FtxBrowser ft(false,[&](auto config,std::string_view text) {
        if(config.mode==c.mode&&std::abs(config.carrier_hz-1500.)<80.&&
           text.find(c.message)!=text.npos)heard=true;
    });
    for(std::size_t offset=0;offset<frames;offset+=160) {
        const auto chunk=std::span(pcm).subspan(offset,160);
        if(c.mode==legacy::Mode::bpsk31)browser.push(chunk);
        else ft.push(chunk);
    }
    for(const auto& [frequency,text]:tracks)
        if(text.find(c.message)!=text.npos)heard=true;
    check(heard!=c.noisy,"unexpected automatic waterfall result");
    std::cerr<<"Legacy guest "<<c.id<<(heard?" decoded":" rejected")<<std::endl;
}

void transmit(const Case& c,bool archive) {
    check(::setenv("DATAPUMP_TEST_LEGACY_CASE",c.id,1)==0,"cannot select guest mode");
    // The pair's usual FT level is -5 dB, PSK31 +4 dB in 2,500 Hz.
    constexpr double slot=1.8e9+1320.;
    if(archive&&c.frequency!=vr::default_dial_hz) {
        vr::Replay replay;
        vr::Input input;
        input.listening=1;
        input.radio.rx_hz=c.frequency;
        vr::Output out;
        replay.render(input,slot,out);
        check(out.source==vr::Source::recording,"missing staged RF capture");
    }
    vr::start_host(slot-2.);
    configure(c);
    vr::launch_guest(false);
    const auto connected=std::chrono::steady_clock::now()+5s;
    while(!vr::guests()&&std::chrono::steady_clock::now()<connected)std::this_thread::sleep_for(2ms);
    check(vr::guests()==1,"guest did not join");
    vr::set_speed(6);
    auto host=vr::endpoint();
    while(host->utc()<slot+c.start&&vr::guests())std::this_thread::sleep_for(1ms);
    check(vr::guests()==1,"guest dropped before TX");
    const legacy::Config config{c.mode,1500.};
    legacy::Transmitter tx(config,std::string(c.message));
    std::size_t played=0;
    host->key(true);
    datapump::audio::playback(rate,std::string(vr::device_id),[&](std::span<float> output) {
        const auto count=tx.read(output);
        played+=count;
        return count;
    });
    host->key(false);
    check(played==legacy::transmit_samples(config,c.message),"incomplete playback");
    const auto exited=std::chrono::steady_clock::now()+30s;
    while(vr::guests()&&std::chrono::steady_clock::now()<exited)std::this_thread::sleep_for(5ms);
    check(!vr::guests()&&!vr::disconnected(),"guest did not finish");
    vr::stop();
}
}

int main(int argc,char** argv) {
    if(!vr::supported())return 77;
    try {
        if(argc==2&&std::string_view(argv[1])=="--virtual-guest") {
            const auto* id=std::getenv("DATAPUMP_TEST_LEGACY_CASE");
            const auto* match=std::ranges::find_if(cases,[&](const auto& c){
                return id&&std::string_view(id)==c.id;
            });
            check(match!=std::end(cases),"unknown guest mode");
            receive(*match);
            vr::stop();
        } else {
            const bool archive=std::getenv("DATAPUMP_TEST_LEGACY_ARCHIVE")!=nullptr;
            for(const auto& c:cases)if(!c.archive_only||archive)transmit(c,archive);
            std::cerr<<"Legacy host played"<<std::endl;
        }
    } catch(const std::exception& e) {
        std::cerr<<"Legacy virtual failure: "<<e.what()<<std::endl;
        vr::stop();
        return 1;
    }
}
