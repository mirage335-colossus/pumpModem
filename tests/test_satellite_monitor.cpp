#include "fixture_satellite_radio.hpp"
#include "datapump/satellite/monitor.hpp"
#include "../src/satellite/dial_history.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

using namespace datapump::satellite;
namespace {
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
using fixture::FakeRadio;
using fixture::LocalRadio;
template<class Test> void await(Test test,const char* message,int limit=250) {
    for(int i=0;i<limit;++i) {
        if(test())return;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(false,message);
}
void explicit_transmission() {
    using Bytes=FakeRadio::Bytes;
    const RigPlan plan{435612123,145965123,true,false,.5};
    const auto count_tx=[](const std::shared_ptr<FakeRadio>& r) {
        std::lock_guard lock(r->mutex);
        return std::count(r->commands.begin(),r->commands.end(),Bytes{0x1c,0,1});
    };
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5)&&monitor.key_transmit(TransmitKeying::civ),"meter preflight");
        await([&]{monitor.transmit_heartbeat();return !monitor.meter_status().empty();},"raw meters unavailable");
        check(monitor.meter_status().find("PO 0/255")!=std::string::npos&&
              monitor.meter_status().find("ALC 38/255")!=std::string::npos,"raw meter readout");
        {
            std::lock_guard lock(radio->mutex);
            radio->po_meter={0,5};radio->unsupported_alc=true;
        }
        await([&]{monitor.transmit_heartbeat();return monitor.meter_status().find("PO 5/255")!=std::string::npos;},
              "independent raw meter peak not updated",400);
        monitor.transmitting(false);
        check(monitor.transmit_error().empty()&&monitor.meter_status().find("ALC 38/255")!=std::string::npos,
              "normal finish lost raw peaks or reported fault");
        check(monitor.begin_transmit(0,.5)&&monitor.meter_status().empty(),"new preflight retained prior raw peaks");
        monitor.transmitting(false);
    }
    for(bool release:{true,false}) {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"manual drain preflight");
        std::atomic<int> outcome=-1;
        std::jthread output([&](std::stop_token stop){outcome=monitor.key_transmit(TransmitKeying::manual,stop);});
        await([&]{return monitor.status().find("waiting for manual")!=std::string::npos;},"manual drain wait");
        {std::lock_guard lock(radio->mutex);radio->keyed=1;radio->held_ptt=true;}
        await([&]{return outcome!=-1;},"manual drain key not observed");
        check(outcome==1&&monitor.transmit_heartbeat(),"manual drain source not ready");
        std::atomic<bool> drained=false;
        std::jthread drain([&]{monitor.transmitting(false);drained=true;});
        await([&]{return monitor.status().find("Release manual PTT now")!=std::string::npos;},"manual release prompt missing");
        if(release) {
            std::lock_guard lock(radio->mutex);radio->held_ptt=false;radio->keyed=0;
        }
        await([&]{return drained.load();},"manual release did not finish within its bound",650);
        drain.join();output.join();
        check(monitor.transmit_error().empty()==release,"manual RX fault not retained correctly");
        {std::lock_guard lock(radio->mutex);radio->held_ptt=false;radio->keyed=0;}
        const auto error=monitor.transmit_error();
        monitor.stop(false);
        check(monitor.transmit_error()==error,"handoff erased an unconfirmed manual RX fault");
    }
    for(int ending=0;ending<4;++ending) {
        const auto radio=std::make_shared<FakeRadio>();
        {
            Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
            monitor.tune(0,plan,0,true,0,"fake-local");
            check(!monitor.key_transmit(TransmitKeying::civ),"PTT without logical approval");
            check(monitor.begin_transmit(0,.5)&&count_tx(radio)==0,"preflight keyed output");
            check(monitor.key_transmit(TransmitKeying::civ)&&monitor.transmit_heartbeat()&&count_tx(radio)==1,
                  "ready output could not key");
            if(ending==0)monitor.transmitting(false);
            if(ending==1)monitor.stop(false);
            if(ending==2) {
                std::this_thread::sleep_for(std::chrono::milliseconds(3150));
                await([&]{return !monitor.transmit_ready();},"stalled output retained control");
                check(!monitor.transmit_heartbeat(),"heartbeat revived expired transmission");
            }
            // ending==3 destroys an active session.
        }
        std::lock_guard lock(radio->mutex);
        check(!radio->keyed,"end, stop, timeout or shutdown left PTT keyed");
    }
    for(bool manual:{false,true}) {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"throwing transport preflight");
        std::atomic<int> outcome=-1;
        std::jthread output([&](std::stop_token stop){
            outcome=monitor.key_transmit(manual?TransmitKeying::manual:TransmitKeying::civ,stop);
        });
        if(manual) {
            await([&]{return monitor.status().find("waiting for manual")!=std::string::npos;},"throwing manual wait");
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            std::lock_guard lock(radio->mutex);radio->keyed=1;
        }
        await([&]{return outcome!=-1;},"throwing transport did not key");
        check(outcome==1&&monitor.transmit_heartbeat(),"throwing fixture not ready");
        radio->throw_vox=true;
        await([&]{return monitor.status().find("injected local transport")!=std::string::npos;},
              "transport exception not reported");
        check(!monitor.transmit_heartbeat(),"exception retained logical TX control");
        monitor.transmitting(false);output.join();
        std::lock_guard lock(radio->mutex);
        check(!radio->keyed,"exception unwind left opted-in physical PTT active");
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"early manual exception preflight");
        {
            std::lock_guard lock(radio->mutex);
            radio->throw_vox_query=radio->vox_queries+2;
        }
        check(!monitor.key_transmit(TransmitKeying::manual),"exception during manual preflight accepted output");
        monitor.transmitting(false);
        std::lock_guard lock(radio->mutex);
        check(!radio->keyed,"early manual exception left external PTT active");
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"final power cancellation preflight");
        const auto configured=radio->frequency;
        radio->pause_power=true;
        std::atomic<int> outcome=-1;
        std::jthread output([&](std::stop_token stop){outcome=monitor.key_transmit(TransmitKeying::civ,stop);});
        await([&]{return radio->power_waiting.load();},"keying did not reach its final power read");
        output.request_stop();
        await([&]{return outcome!=-1;},"cancel blocked behind final power read");
        check(outcome==0&&!radio->key_entered,"cancelled preflight started TX before readback resumed");
        radio->pause_power=false;
        output.join();monitor.transmitting(false);
        std::lock_guard lock(radio->mutex);
        check(!radio->keyed&&!radio->key_entered&&radio->frequency==configured,
              "cancelled final power read keyed or left VFOs exchanged");
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        radio->key_delay_ms=100;
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"delayed key preflight");
        std::atomic<int> outcome=-1;
        std::jthread output([&](std::stop_token stop){outcome=monitor.key_transmit(TransmitKeying::civ,stop);});
        await([&]{return radio->key_entered.load();},"delayed key did not reach the serial owner");
        output.request_stop();output.join();monitor.transmitting(false);
        std::lock_guard lock(radio->mutex);
        check(outcome==0&&!radio->keyed,"cancellation during key acknowledgement retained PTT");
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"manual preflight");
        std::atomic<int> outcome=-1;
        std::jthread output([&](std::stop_token stop){outcome=monitor.key_transmit(TransmitKeying::manual,stop);});
        await([&]{return monitor.status().find("waiting for manual")!=std::string::npos;},"manual wait unavailable");
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        check(outcome==-1&&count_tx(radio)==0,"manual mode started before external key");
        {std::lock_guard lock(radio->mutex);radio->keyed=1;}
        await([&]{return outcome!=-1;},"manual key not observed");
        check(outcome==1&&monitor.transmit_heartbeat()&&count_tx(radio)==0,"manual key became automatic PTT");
        monitor.transmitting(false);output.join();
        {std::lock_guard lock(radio->mutex);check(!radio->keyed,"manual session did not request RX");}
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"cancelled manual preflight");
        std::atomic<int> outcome=-1;
        std::jthread output([&](std::stop_token stop){outcome=monitor.key_transmit(TransmitKeying::manual,stop);});
        await([&]{return monitor.status().find("waiting for manual")!=std::string::npos;},"cancel manual wait unavailable");
        output.request_stop();output.join();monitor.transmitting(false);
        check(outcome==0&&count_tx(radio)==0,"cancelled wait keyed");
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"VOX preflight");
        {std::lock_guard lock(radio->mutex);radio->vox=1;}
        check(!monitor.key_transmit(TransmitKeying::civ)&&count_tx(radio)==0,"VOX enabled during direct keying");
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5)&&monitor.key_transmit(TransmitKeying::civ),"fault fixture");
        {std::lock_guard lock(radio->mutex);radio->split=0;}
        auto moving=plan;moving.rx_dial_hz+=20;
        monitor.tune(0,moving,0,true,0,"fake-local");
        await([&]{return !monitor.transmit_ready();},"lost split retained TX control");
        check(!monitor.transmit_heartbeat(),"lost control accepted audio heartbeat");
        monitor.stop(false);
        std::lock_guard lock(radio->mutex);
        check(!radio->keyed&&std::count(radio->commands.begin(),radio->commands.end(),Bytes{0x1c,0,1})==1,
              "fault left TX active or retried keying");
    }
}
void extended_power_monitor() {
    const auto radio=std::make_shared<FakeRadio>();
    const auto original_power=radio->power;
    Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
    const RigPlan plan{145965000,170100000,false,false,2.};
    monitor.tune(2,plan,0,true,0,"fake-local");
    check(monitor.begin_transmit(2,2.)&&monitor.power_ready(2,2.)&&
          monitor.rf_power_level().has_value(),"extended TX failed automatic power setup");
    check(monitor.key_transmit(TransmitKeying::civ),"extended frequency failed final radio preflight");
    monitor.transmitting(false);
    monitor.stop();
    check(!monitor.rf_power_level(),"released monitor retained RF setting");
    std::lock_guard lock(radio->mutex);
    check(radio->power==original_power,"extended power setting was not restored");
    check(std::any_of(radio->commands.begin(),radio->commands.end(),[](const auto& c){
        return c.size()==4&&c[0]==0x14&&c[1]==0x0a;
    }),"extended power was never set");
}
void minimum_power_monitor() {
    using Bytes=FakeRadio::Bytes;
    for(double watts:{.000001,.002}) {
        const auto radio=std::make_shared<FakeRadio>();
        const auto original_power=radio->power;
        const auto original_frequency=radio->frequency;
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        RigPlan plan{435612123,145965123,true,false,watts};
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,watts)&&monitor.power_ready(0,watts)&&
              monitor.rf_power_level()==3,"minimum setting did not retain the station power declaration");
        check(!monitor.power_ready(0,watts/2),"minimum setting exceeded the declared planning limit");
        {
            std::lock_guard lock(radio->mutex);
            check(std::find(radio->commands.begin(),radio->commands.end(),Bytes{0x14,0x0a,0,3})!=radio->commands.end(),
                  "minimum RF POWER was not written");
        }
        check(monitor.key_transmit(TransmitKeying::civ),"verified minimum setting could not key");
        monitor.transmitting(false);
        plan.tx_power_watts=1.;
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,1.)&&monitor.power_ready(0,1.)&&monitor.rf_power_level()==5,
              "higher power did not replace the minimum setting");
        monitor.transmitting(false);
        monitor.stop();
        std::lock_guard lock(radio->mutex);
        check(radio->power==original_power&&radio->frequency==original_frequency,
              "minimum setting did not restore original radio state");
    }
}
void full_power_monitor() {
    const auto radio=std::make_shared<FakeRadio>();
    const auto original_power=radio->power;
    const auto original_frequency=radio->frequency;
    Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
    RigPlan plan{435612123,145965123,true,false,5.};
    for(const auto& [watts,raw]:std::vector<std::pair<double,int>>{
            {5.,26},{6.,31},{40.,204},{50.,255}}) {
        plan.tx_power_watts=watts;
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,watts)&&monitor.power_ready(0,watts)&&
              monitor.rf_power_level()==raw,"planned high power was not verified literally");
        check(!monitor.power_ready(0,watts/2),"high power passed a lower planning limit");
        check(monitor.key_transmit(TransmitKeying::civ),"verified high power could not key");
        monitor.transmitting(false);
    }
    {
        std::lock_guard lock(radio->mutex);
        check(std::find(radio->commands.begin(),radio->commands.end(),
                        FakeRadio::Bytes{0x14,0x0a,2,0x55})!=radio->commands.end(),
              "100 percent RF POWER was not written");
    }
    monitor.stop();
    {
        std::lock_guard lock(radio->mutex);
        check(radio->power==original_power&&radio->frequency==original_frequency,
              "high power session did not restore radio state");
    }
    Monitor guarded([radio]{return std::make_unique<LocalRadio>(radio);});
    guarded.tune(0,plan,0,true,0,"fake-local");
    check(guarded.begin_transmit(0,50.),"full-power guard setup failed");
    {
        std::lock_guard lock(radio->mutex);
        radio->power[0]={2,0x54};
    }
    check(!guarded.key_transmit(TransmitKeying::civ),
          "changed full-power control passed preflight");
    guarded.stop();
    std::lock_guard lock(radio->mutex);
    check(radio->power[0]==FakeRadio::Bytes({2,0x54}),
          "operator power change was overwritten");
}
void powered_monitor() {
    const auto radio=std::make_shared<FakeRadio>();
    const auto original_power=radio->power;
    const auto original_frequency=radio->frequency;
    Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
    RigPlan plan{435612123,145965123,true,false,.5};
    monitor.tune(0,plan,0,true,0,"fake-local");
    check(monitor.begin_transmit(0,.5)&&monitor.power_ready(0,.5),"fresh powered monitor failed to arm");
    check(monitor.usb_mod_level()==128,"missing decoded USB MOD readback");
    {
        std::lock_guard lock(radio->mutex);radio->keyed=1;radio->commands.clear();
    }
    plan.rx_dial_hz+=50;plan.tx_dial_hz-=20;
    monitor.tune(0,plan,0,true,0,"fake-local");
    bool followed=false;
    for(int i=0;i<200&&!followed;++i) {
        {std::lock_guard lock(radio->mutex);followed=radio->frequency[1][0]==3;}
        if(!followed)std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(followed,"powered monitor stopped TX Doppler tracking");
    {
        std::lock_guard lock(radio->mutex);
        for(const auto& c:radio->commands)check(c[0]!=7&&c[0]!=0x14,"powered TX exchanged VFOs or touched drive");
        radio->keyed=0;
    }
    monitor.transmitting(false);
    {
        std::lock_guard lock(radio->mutex);radio->power[0]={0,4};radio->commands.clear();
    }
    check(!monitor.begin_transmit(0,.5),"fresh begin ignored an operator power increase");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->power[0]==FakeRadio::Bytes({0,4}),"operator power was overwritten while arming");
    }
    monitor.stop();
    // A clean independent session keeps the original snapshot through TX.
    radio->power=original_power;radio->frequency=original_frequency;radio->split=0;
    Monitor clean([radio]{return std::make_unique<LocalRadio>(radio);});
    clean.tune(0,{435612123,145965123,true,false,.5},0,true,0,"fake-local");
    check(clean.begin_transmit(0,.5),"second powered monitor failed to arm");
    clean.transmitting(false);clean.stop();
    check(radio->power==original_power&&radio->frequency==original_frequency,"TX interval lost original power snapshot");
}
void unavailable_radio() {
    Monitor monitor;
    check(!monitor.begin_transmit(0,.5)&&!monitor.power_ready(0,.5),"unconfigured radio accepted TX ownership");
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
    check(!monitor.begin_transmit(0,.5)&&!monitor.power_ready(0,.5),"failed radio accepted power readiness");
    monitor.transmitting(false);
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
    check(!monitor.begin_transmit(7,.5)&&!monitor.power_ready(7,.5),"manual receive dial authorized automatic TX");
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
        monitor.tune(2,{10489598450.,2400098450.,false,false},0,false);
        check(monitor.status().find("operator")!=std::string::npos,"manual RF inherited the CI-V encoding limit");
        monitor.stop();
        monitor.tune(5,{0,0,true,true},0,false);
        check(monitor.status().find("Invalid")!=std::string::npos,"invalid plan");
        unavailable_radio();
        powered_monitor();
        extended_power_monitor();
        minimum_power_monitor();
        full_power_monitor();
        explicit_transmission();
        stepped_dial();
        ft_dial_history();
        std::cout<<"Satellite monitor passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';return 1;
    }
#endif
}
