#include "datapump/satellite/monitor.hpp"
#include "../src/satellite/dial_history.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace datapump::satellite;
namespace {
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
void unavailable_radio() {
    Monitor monitor;
    monitor.tune(0,{435600000,0,true,true},0,true,0,"/tmp/not-a-radio");
    bool failed=false;
    for(int i=0;i<200&&!failed;++i) {
        failed=monitor.status().find("Radio control failed")!=std::string::npos;
        if(!failed)std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(failed,"invalid serial device was accepted");
    std::vector<float> samples(1024,.1f);
    monitor.audio(samples,8000);
    check(monitor.take().empty(),"audio accepted after radio failure");
    monitor.stop();
}
void ft_dial_history() {
    constexpr double center=145865000;
    for(double sign:{1.,-1.}) {
        // The virtual dial moves at 2 Hz/s for the first 5 seconds,
        // 6 Hz/s for three and then reverses. Physical steps are rounded.
        const std::deque<detail::Dial> history{
            {100,center,center,sign*2},
            {105,center+sign*9,center+sign*10,sign*6},
            {108,center+sign*27,center+sign*28,-sign*4},
            {113,center+sign*8,center+sign*8,sign*40}};
        for(const auto kind:{Detection::ft4,Detection::ft8}) {
            Detection d{kind,106,1300,0};
            d.track=FrequencyTrack{-.25,.06,20,4,42};
            const auto r=detail::associate(history,1,d,120,true);
            // FT4 endpoints 104/108 yield (28-8)/4. FT8 endpoints
            // 101/111 yield (16-2)/10. Neither uses the latest dial.
            const auto expected=sign*(kind==Detection::ft4?5.:1.4);
            check(r&&r->mode_index==1&&r->dial_hz==center+sign*9&&
                  r->detection.audio_hz==1300+sign*7&&r->virtual_rate_hz_s&&
                  std::abs(*r->virtual_rate_hz_s+r->detection.track->drift_hz_s-(expected-.25))<1.e-8,
                  "wrong FT midpoint, chord or signed RF slope");
            check(!detail::associate(history,1,d,120,false)->virtual_rate_hz_s&&
                  !detail::associate(history,1,d,107,true)->virtual_rate_hz_s,
                  "manual or incomplete FT history trained a slope");
            auto partial=history;
            partial.pop_front();
            check(!detail::associate(partial,1,d,120,true)->virtual_rate_hz_s&&
                  !detail::associate({},1,d,120,true),"missing acknowledged history trained a slope");
        }
    }
}
void stepped_dial() {
    Monitor monitor;
    constexpr int rate=8000,block=1024,blocks_per_step=4;
    constexpr double initial=435600000,slew=1000;
    std::vector<float> pcm(block);
    std::uint32_t random=441;
    double phase=0;
    monitor.tune(7,{initial,0,true,true},0,false,slew);
    for(int part=0;part<20;++part) {
        const int step=part/blocks_per_step;
        if(part&&part%blocks_per_step==0)
            monitor.tune(7,{initial+step*512.,0,true,true},0,false,slew);
        for(int i=0;i<block;++i) {
            // The RF signal moves continuously while the receiver moves in
            // 512 Hz steps every 0.512 s.
            const double t=double(part*block+i)/rate;
            const double f=1000+slew*t-step*512.;
            random=1664525u*random+1013904223u;
            pcm[i]=static_cast<float>(.3*std::sin(phase)+.03*(double(random)/4294967296.-.5));
            phase=std::remainder(phase+2*std::numbers::pi*f/rate,2*std::numbers::pi);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(128));
        monitor.audio(pcm,rate);
    }
    bool second_step=false;
    for(int i=0;i<30&&!second_step;++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        for(const auto& r:monitor.take()) {
            if(r.detection.kind==Detection::power&&r.dial_hz>=initial+512&&
               r.dial_hz<=initial+2048&&r.mode_index==7&&
               std::abs(r.detection.audio_hz-1452)<40)second_step=true;
        }
    }
    check(second_step,"stepped dial physical frequency mapping");
}
}
int main() {
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    try {
        Monitor monitor;
        check(monitor.status().find("off")!=std::string::npos,"initially off");
        monitor.tune(4,{435600000,0,true,true},0,false);
        check(monitor.status().find("operator")!=std::string::npos,"manual mode");
        // Real-time input is necessary because the capture timestamps describe
        // arrival. A deterministic weak noise floor avoids a zero-power FFT.
        constexpr int rate=8000,block=1024;
        std::vector<float> samples(block);
        std::uint32_t random=123;
        for(int part=0;part<8;++part) {
            for(int i=0;i<block;++i) {
                random=1664525u*random+1013904223u;
                const double noise=(double(random)/4294967296.-.5)*.1;
                const int n=part*block+i;
                samples[i]=static_cast<float>(.2*std::sin(2*std::numbers::pi*1000*n/rate)+noise);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(128));
            monitor.audio(samples,rate);
        }
        std::vector<Reception> events;
        for(int i=0;i<50&&events.empty();++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            events=monitor.take();
        }
        bool found=false;
        for(const auto& event:events) {
            if(event.detection.kind==Detection::power&&std::abs(event.detection.audio_hz-1000)<10) {
                check(event.mode_index==4&&event.dial_hz==435600000,"dial association");
                found=true;
            }
        }
        check(found,"passive tone detection");
        const auto rows=monitor.spectrum();
        check(!rows.empty()&&rows.size()<=spectrum_history_rows,"bounded spectrum snapshot");
        const auto& last=rows.back();
        const auto peak=std::max_element(last.begin(),last.end())-last.begin();
        check(std::abs(double(peak+39)*8000/1024-1000)<10,"spectrum frequency");
        monitor.tune(4,{435600020,0,true,true},0,false);
        check(monitor.spectrum()==rows,"normal Doppler step lost waterfall history");
        monitor.tune(5,{145800000,0,true,true},0,false);
        check(monitor.take().empty(),"window change clears old events");
        check(monitor.spectrum()==rows,"window change blanked the display");
        for(int part=0;part<4;++part) {
            std::this_thread::sleep_for(std::chrono::milliseconds(128));
            monitor.audio(samples,rate);
        }
        auto updated=monitor.spectrum();
        for(int i=0;i<100&&updated.size()<=rows.size()+1;++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            updated=monitor.spectrum();
        }
        SpectrumRow separator;
        separator.fill(160);
        check(updated.size()>rows.size()+1&&updated.size()<=spectrum_history_rows&&
              std::equal(rows.begin(),rows.end(),updated.begin())&&updated[rows.size()]==separator&&
              updated.back()!=separator,"missing old rows, retune marker or new rows");
        for(const auto& r:monitor.take())check(r.mode_index==5,"old detections crossed receive window");
        monitor.audio({},0);
        check(monitor.spectrum().empty(),"gap clears spectrum");
        monitor.stop();
        check(monitor.status().find("off")!=std::string::npos,"stop");
        monitor.tune(5,{0,0,true,true},0,false);
        check(monitor.status().find("Invalid")!=std::string::npos,"invalid plan");
        unavailable_radio();
        stepped_dial();
        ft_dial_history();
        std::cout<<"Satellite monitor passed\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';return 1;
    }
#endif
}
