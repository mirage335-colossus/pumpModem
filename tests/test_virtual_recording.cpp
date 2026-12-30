#include "virtual_recording.hpp"
#include "ui_contract.hpp"
#include "datapump/virtual_radio/device.hpp"
#include <atomic>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace datapump::gui;
namespace virtual_radio=datapump::virtual_radio;
namespace {
void check(bool good,const char* message){if(!good)throw std::runtime_error(message);}
struct ActiveEndpoint final:virtual_radio::Endpoint {
    bool guest()const noexcept override{return false;}
    double utc()const noexcept override{return 0;}
    unsigned speed()const noexcept override{return 1;}
    std::uint64_t epoch()const noexcept override{return 1;}
    void tune(const datapump::satellite::RigPlan&)override{}
    void key(bool)override{}
    bool keyed()const override{return false;}
    bool begin_capture()override{return false;}
    void end_capture()override{}
    bool read(virtual_radio::Samples&,double&,std::uint64_t&,std::stop_token)override{return false;}
    bool write(const virtual_radio::Samples&,std::stop_token)override{return false;}
};
void wait_done(VirtualRecording& recorder) {
    for(int i=0;i<500&&recorder.running();++i)std::this_thread::sleep_for(std::chrono::milliseconds(2));
    recorder.tick();
    check(!recorder.running(),"bounded recording worker did not finish");
}
}
int main() {
    try {
        VirtualRecording denied({});
        denied.view(false,false);
        check(!denied.running(),"recording starts without page selection");
        denied.select(ui::Field::virtual_recording_consent,"on");
        check(!denied.running()&&!denied.state(ui::Field::virtual_recording_consent).checked,
              "recording starts without explicit page and radio eligibility");
        denied.view(true,false);
        denied.select(ui::Field::virtual_recording_consent,"on");
        check(!denied.running()&&!denied.state(ui::Field::virtual_recording_consent).checked,
              "recording starts without physical IC-7100");
        auto virtual_endpoint=std::make_shared<ActiveEndpoint>();
        virtual_radio::station.store(virtual_endpoint);
        denied.view(true,true);
        denied.select(ui::Field::virtual_recording_consent,"on");
        check(!denied.running()&&!denied.state(ui::Field::virtual_recording_consent).checked,
              "recording starts during virtual radio operation");
        virtual_radio::station.store({});

        std::atomic<unsigned> captures=0,appends=0;
        VirtualRecording::Hooks hooks;
        hooks.capture_samples=[&](const virtual_radio::Entry&,std::stop_token stop) {
            ++captures;
            if(stop.stop_requested())return std::vector<std::int16_t>{};
            return std::vector<std::int16_t>(30u*48000u,0);
        };
        hooks.append=[&](const virtual_radio::Clip& clip,std::span<const std::int16_t> pcm) {
            check(clip.samples==30u*48000u&&pcm.size()==clip.samples,"append did not retain exact bounded PCM length");
            check(clip.if_hz==12000&&clip.low_offset_hz==-10000&&clip.high_offset_hz==10000,
                  "recorded IF reference or band limits are wrong");
            ++appends;
        };
        VirtualRecording recorder({},std::move(hooks));
        recorder.view(true,true);
        const std::string duplicates="frequency_hz,low_hz,high_hz\n14074000,14074000,14074000\n14074000,14074000,14074000\n";
        recorder.select(ui::Field::virtual_recording_csv,duplicates);
        recorder.select(ui::Field::virtual_recording_consent,"on");
        wait_done(recorder);
        check(captures==2&&appends==2,"duplicate rows were dropped or captured without consent");
        check(!recorder.state(ui::Field::virtual_recording_consent).checked,
              "completed recording retained its consent state");
        recorder.select(ui::Field::virtual_recording_consent,"on");
        wait_done(recorder);
        check(captures==4&&appends==4,"explicit consent could not arm a later recording");
        recorder.select(ui::Field::virtual_recording_csv,"frequency_hz,low_hz,high_hz\n10489750000,10489750000,10489750000\n");
        recorder.select(ui::Field::virtual_recording_consent,"on");
        check(!recorder.running()&&captures==4,"unrepresentable CI-V dial started recording");
        recorder.select(ui::Field::virtual_recording_csv,duplicates);
        recorder.select(ui::Field::virtual_recording_csv,std::string(8193,'1'));
        recorder.select(ui::Field::virtual_recording_consent,"on");
        check(!recorder.running()&&captures==4&&!recorder.state(ui::Field::virtual_recording_consent).checked,
              "oversized replacement reused a previously valid recording list");
        recorder.select(ui::Field::virtual_recording_csv,"frequency_hz,low_hz,high_hz\ninvalid\n");
        recorder.select(ui::Field::virtual_recording_consent,"on");
        check(!recorder.running()&&!recorder.state(ui::Field::virtual_recording_consent).checked,
              "invalid source rows started a recording");
        std::atomic<bool> entered=false;
        std::atomic<unsigned> cancelled_appends=0;
        VirtualRecording::Hooks cancel_hooks;
        cancel_hooks.capture_samples=[&](const virtual_radio::Entry&,std::stop_token stop) {
            entered.store(true);
            while(!stop.stop_requested())std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return std::vector<std::int16_t>(30u*48000u,0);
        };
        cancel_hooks.append=[&](const virtual_radio::Clip&,std::span<const std::int16_t>){++cancelled_appends;};
        VirtualRecording cancelled({},std::move(cancel_hooks));
        cancelled.view(true,true);
        cancelled.select(ui::Field::virtual_recording_consent,"on");
        for(int i=0;i<500&&!entered.load();++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));
        check(entered.load(),"consented capture hook did not start");
        cancelled.view(false,false);
        check(cancelled_appends==0&&!cancelled.running()&&
              !cancelled.state(ui::Field::virtual_recording_consent).checked&&
              !cancelled.state(ui::Field::virtual_recording_consent).enabled,
              "Leaving the page retained consent or appended samples after consent ended");
        recorder.select(ui::Field::virtual_recording_stop,"on");
        check(!recorder.running(),"stop control leaves a recording worker active");
        const auto& controls=ui::virtual_recording_screen();
        bool csv=false,consent=false,status=false,stop=false;
        for(const auto& control:controls) {
            if(control.page!=ui::Page::virtual_recording)throw std::runtime_error("recorder control escaped its page");
            csv|=control.field==ui::Field::virtual_recording_csv&&control.multiline;
            consent|=control.field==ui::Field::virtual_recording_consent&&control.kind==ui::Kind::toggle;
            status|=control.field==ui::Field::virtual_recording_status&&control.read_only;
            stop|=control.field==ui::Field::virtual_recording_stop&&control.kind==ui::Kind::action&&
                control.command==ui::Command::virtual_recording_stop;
        }
        check(csv&&consent&&status&&stop,"recording page is missing its supervised workflow controls");
        recorder.stop();
        std::cout<<"virtual recording supervision contracts passed\n";
    } catch(const std::exception& error) {
        virtual_radio::station.store({});
        std::cerr<<error.what()<<'\n';return 1;
    }
}
