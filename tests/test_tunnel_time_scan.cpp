#include "../src/gui/tunnel/time_scan.hpp"
#include "legacy_recordings.hpp"
#include "legacy_lf_fixture.hpp"

#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
using namespace std::chrono_literals;
using namespace datapump::gui::tunnel_ui;

void require(bool value,const char* why) {if(!value)throw std::runtime_error(why);}

std::vector<float> recording_48k(std::string_view name) {
    auto pcm=legacy_test::fixture("ic7100-time/"+std::string(name),32768.0);
    if(pcm.empty()||pcm.size()%48000)throw std::runtime_error("bad 48 kHz fixture length");
    return pcm;
}

void pace(TimeScan& scan,std::size_t samples) {
    const auto until=std::chrono::steady_clock::now()+3s;
    while(scan.processed_seconds()+.75 < double(samples)/48000.) {
        require(std::chrono::steady_clock::now()<until,"decoder fell behind replay");
        std::this_thread::sleep_for(1ms);
    }
}

void scheduling() {
    TimeScan scan;
    const datapump::satellite::Site colorado{40.683,-105.050,0};
    require(!scan.dial(1798070308.0,159.0,colorado),"scan started without a complete WWV dwell");
    const auto first=scan.dial(1798070308.0,240.0,colorado);
    require(first&&std::abs(*first-2499000.0)<.1,"scanner did not select regional USB time preset");
    scan.pause();
    require(!scan.dial(1798070308.0,159.0,colorado),"paused scan ignored an insufficient idle interval");
    require(scan.dial(1798070308.0,240.0,colorado).has_value(),"scan did not resume after a protected window");
    require(!scan.dial(std::numeric_limits<double>::quiet_NaN(),240,colorado),"accepted invalid host time");
}

void real_decoder() {
    // This is a committed receive-only IC-7100 USB-D fixture. The file's
    // capture label pins sample zero; decoder output must retain its UTC.
    auto pcm=recording_48k("20261223T235828Z-2500kHz.s16le");
    TimeScan scan;
    const datapump::satellite::Site colorado{40.683,-105.050,0};
    constexpr double first_utc=1798070308.0;
    const auto dial=scan.dial(first_utc,240,colorado);
    require(dial&&std::abs(*dial-2499000.0)<.1,"fixture did not select its WWV/WWVH USB dial");
    std::optional<TimeFix> fix;
    constexpr std::size_t block=24000; // 500 ms, keep the asynchronous DSP queue bounded.
    for(std::size_t at=0;at<pcm.size()&&!fix;at+=block) {
        const auto count=std::min(block,pcm.size()-at);
        fix=scan.consume(first_utc+static_cast<double>(at)/48000.0,
                         std::span(pcm).subspan(at,count),false);
        require(fix||scan.dial(first_utc+double(at)/48000.,240.-double(at)/48000.,colorado)==dial,
                "scheduler abandoned active WWV before UTC decode");
        pace(scan,at+count);
    }
    if(!fix)throw std::runtime_error("native Legacy calendar decoder did not return the known WWV UTC: "+scan.status());
    require(fix->source==1&&fix->frequency_hz==2500000,"unexpected canonical transmitter or RF frequency");
    require(std::abs(fix->utc-1798070459.0)<1.0,"full UTC was shifted or rounded incorrectly");
    const auto next=scan.dial(first_utc+scan.processed_seconds(),240.,colorado);
    require(next&&*next==59000.,"WWV success did not release the receiver for nearby independent WWVB");

    // A capture gap invalidates the accumulated time code. The suffix alone
    // must never be promoted to a dated correction.
    scan.reset();
    require(scan.dial(first_utc,240,colorado).has_value(),"reset lost the supported dial");
    fix.reset();
    const auto split=pcm.size()/2;
    for(std::size_t at=0;at<split;at+=block) {
        const auto count=std::min(block,split-at);
        if(scan.consume(first_utc+static_cast<double>(at)/48000.0,
                        std::span(pcm).subspan(at,count),false))
            throw std::runtime_error("decoded a UTC before the capture gap");
        pace(scan,at+count);
    }
    for(std::size_t at=split;at<pcm.size();at+=block) {
        const auto count=std::min(block,pcm.size()-at);
        if(scan.consume(first_utc+static_cast<double>(at)/48000.0,
                        std::span(pcm).subspan(at,count),at==split))
            throw std::runtime_error("published a UTC assembled across an audio gap");
        pace(scan,at+count-split);
    }
}

std::vector<float> vlf_ticks(unsigned seconds) {
    constexpr unsigned rate=48000;
    std::vector<float> pcm(std::size_t(seconds)*rate,0.f);
    for(unsigned second=0;second<seconds;++second) {
        const unsigned length=second==10?300:10;
        const std::size_t begin=std::size_t(second)*rate;
        for(unsigned i=0;i<length*rate/1000;++i)
            pcm[begin+i]=static_cast<float>(.6*std::sin(2*std::numbers::pi*1000.0*i/rate));
    }
    return pcm;
}

void lf_calendar() {
    using namespace legacy_lf_fixture;
    TimeScan scan;
    const datapump::satellite::Site site{40.68,-105.05,0};
    const auto utc=epoch(2026,12,24,0,0);
    const double host=utc*.001-1.5;
    for(int i=0;i<30;++i) {
        const auto dial=scan.dial(host,240.,site);
        require(dial.has_value(),"no terrestrial time service");
        if(*dial==59000.)break;
        scan.pause();
    }
    require(scan.dial(host,240.,site)==59000.,"60 kHz time preset missing");
    const auto pcm=audio(Station::wwvb,utc,4);
    std::optional<TimeFix> fix;
    std::array<float,24000> block{};
    for(unsigned half=0;half<380&&!fix;++half) {
        for(unsigned i=0;i<block.size();++i)block[i]=pcm[half*4000+i/6];
        const double t=half*.5;
        require(scan.dial(host+t,240.-t,site)==59000.,"scanner abandoned WWVB before a complete date");
        fix=scan.consume(host+t,block,!half);
        pace(scan,(half+1)*block.size());
    }
    require(fix&&fix->source==2&&fix->frequency_hz==60000&&std::abs(fix->ms-1500)<25,
            "LF calendar did not recover injected clock error");
    const auto next=scan.dial(host+scan.processed_seconds(),240.,site);
    require(next&&*next!=59000.,"WWVB repeatedly occupied the remaining time scan");
}

void vlf_phase_only() {
    TimeScan scan;
    const datapump::satellite::Site site{43.05,73.617,0};
    constexpr double host=1798070308.250;
    require(!scan.dial(host,120,site),"VLF was scanned without an explicit converter");
    scan.vlf_converter(10000000);
    const auto dial=scan.dial(host,120,site);
    require(dial&&*dial>=10019500&&*dial<10030000,"10 MHz converter did not map a known VLF station");
    const auto pcm=vlf_ticks(44);
    std::optional<VlfTick> tick;
    constexpr std::size_t block=24000;
    for(std::size_t at=0;at<pcm.size()&&!tick;at+=block) {
        const auto count=std::min(block,pcm.size()-at);
        scan.consume(host+static_cast<double>(at)/48000.0,std::span(pcm).subspan(at,count),false);
        tick=scan.take_vlf_tick();
        require(tick||scan.dial(host+double(at)/48000.,120.-double(at)/48000.,site)==dial,
                "scheduler abandoned marked VLF ticks");
        pace(scan,at+count);
    }
    require(tick.has_value(),"consistent marked VLF ticks were not emitted");
    require(tick->converter_id==1&&tick->frequency_hz>=20000&&tick->frequency_hz<30000,
            "VLF result lost converter or original RF frequency");
    require(std::abs(tick->phase_ms+250)<10,"VLF phase escaped one-second bound");
    require(std::abs(tick->host_utc-host)<45.0,"VLF edge timestamp used delivery time instead of sample position");
    scan.vlf_converter(0);
    require(!scan.take_vlf_tick(),"disabling VLF converter retained a pending observation");
}
}

int main() {
    try {
        scheduling();
        real_decoder();
        lf_calendar();
        vlf_phase_only();
        std::cout<<"Tunnel terrestrial time scan: native UTC, scheduling, discontinuity, VLF phase passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<"Tunnel terrestrial time scan: "<<error.what()<<'\n';
        return 1;
    }
}
