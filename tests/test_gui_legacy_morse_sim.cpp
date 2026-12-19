#include "legacy/controller.hpp"
#include "fast/controller.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

namespace {
using namespace datapump::gui;
using F=ui::Field;
using C=ui::Command;
using namespace std::chrono_literals;
using Clock=std::chrono::steady_clock;
constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZ";

void check(bool condition,std::string_view message) {
    if(!condition)throw std::runtime_error(std::string(message));
}

template<class Predicate>
void wait_for(legacy_ui::Controller& controller,Predicate done,std::chrono::seconds timeout,
              std::string_view stage) {
    const auto deadline=Clock::now()+timeout;
    do {
        controller.poll();
        if(done())return;
        std::this_thread::sleep_for(5ms);
    } while(Clock::now()<deadline);
    throw std::runtime_error(std::string(stage)+" timed out: "+
        controller.field(F::legacy_suite_status).text);
}

void choose(legacy_ui::Controller& controller,F field,std::string value) {
    const auto& options=controller.field(field).options;
    check(std::ranges::any_of(options,[&](const auto& option){return option.id==value&&option.enabled;}),
          "Requested setting is unavailable");
    controller.select(field,value);
    check(controller.field(field).selected==value,"Setting was not selected");
}

void completed(legacy_ui::Controller& controller,std::chrono::seconds timeout) {
    wait_for(controller,[&]{return !controller.enabled(C::legacy_suite_stop);},timeout,"Simulation");
    const auto& status=controller.field(F::legacy_suite_status).text;
    if(!status.starts_with("Completed"))throw std::runtime_error("Unexpected status: "+status);
}

void run() {
    // No audio device can be acquired. The simulation must operate without
    // starting the application's audio session or the practice speaker.
    unsigned attempts=0;
    legacy_ui::Controller controller([&]{++attempts;return false;});
    controller.selected(true);
    controller.suite_page(true);
    check(controller.field(F::legacy_suite_mode).selected=="simulation","Simulation is not the default");
    {
        fast_ui::Controller fast([] {return false;});
        fast.select(F::fast_profile,"acoustic");
        const auto& expected=fast.field(F::fast_sim_spread).options;
        const auto& actual=controller.field(F::legacy_suite_spread).options;
        check(expected.size()==actual.size()&&expected.size()>=13,
              "Morse spread list does not cover the full Fast acoustic list");
        for(std::size_t i=0;i<expected.size();++i) {
            check(actual[i].id==expected[i].id&&actual[i].label==expected[i].label&&
                  actual[i].enabled==expected[i].enabled,"Morse spread option differs from Fast");
        }
        for(const auto* id:{"none","acoustic-worst","sub9-best","hf-midlatitude-moderate",
                            "ft8-disturbed","aurora-worst","eme-focused"}) {
            check(std::ranges::any_of(actual,[&](const auto& option){return option.id==id&&option.enabled;}),
                  "A Fast spread declaration is missing or disabled");
        }
        fast.close();
    }
    choose(controller,F::legacy_practice_pitch,"800");
    choose(controller,F::legacy_suite_preset,"audio-cable");
    choose(controller,F::legacy_suite_spread,"none");
    check(controller.enabled(C::legacy_suite_all),"All-rates simulation cannot start");
    const auto start=Clock::now();
    controller.activate(C::legacy_suite_all);
    check(controller.enabled(C::legacy_suite_stop),"Simulation did not start");
    check(!controller.field(F::legacy_suite_preset).enabled&&
          !controller.field(F::legacy_suite_power).enabled&&
          !controller.field(F::legacy_suite_mode).enabled,"Settings are editable during the test");
    completed(controller,300s);
    const auto elapsed=std::chrono::duration<double>(Clock::now()-start).count();
    const auto log=controller.field(F::legacy_suite_log).text;
    check(log.find("Morse Simulation")!=log.npos&&log.find("Audio cable")!=log.npos,
          "Simulation report lacks mode or link budget");
    check(log.find("16-bit DAC / ADC")!=log.npos&&log.find("2.16 equivalent W")!=log.npos&&
          log.find("-94.91 dBm/Hz")!=log.npos&&log.find("s simulated in")!=log.npos,
          "Cable calibration or processing time was omitted");
    check(log.find("15 passed")!=log.npos&&log.find("0 failed")!=log.npos,
          "All-rates simulation did not decode every alphabet");
    constexpr unsigned rates[]{5,8,10,12,15,18,20,22,25,30,35,40,45,50,60};
    for(const auto rate:rates) {
        check(log.find("Round 1 | "+std::to_string(rate)+" WPM | PASS")!=log.npos,
              "An individual speed was missing or failed");
    }
    check(log.find("Received  "+std::string(alphabet))!=log.npos,"Report lacks received alphabet");
    check(controller.field(F::legacy_suite_received).text.find(alphabet)!=std::string::npos,
          "Decoded reception does not show the received alphabet");
    check(elapsed<350.0,"Simulation took as long as real-time playback");
    std::cout<<"All speeds simulated in "<<elapsed<<" s\n";

    // Every button starts a separate event, including another All run.
    controller.activate(C::legacy_suite_all);
    const auto fresh=controller.field(F::legacy_suite_log).text;
    check(fresh.find("Round 1 | 5 WPM | PASS")==fresh.npos&&
          fresh.find("15 passed")==fresh.npos,"New All run retained old results");
    controller.suite_page(false);
    check(!controller.enabled(C::legacy_suite_stop),"Leaving the page did not stop simulation");
    controller.suite_page(true);

    // At this loss the digitized source falls below a signed 16-bit step.
    choose(controller,F::legacy_suite_loss,"130");
    choose(controller,F::legacy_suite_noise,"off");
    controller.activate(C::legacy_suite_60);
    const auto new_log=controller.field(F::legacy_suite_log).text;
    check(new_log.find("Round 1 | 5 WPM | PASS")==new_log.npos&&
          new_log.find("15 passed")==new_log.npos,"Single run retained earlier results");
    completed(controller,60s);
    const auto failed=controller.field(F::legacy_suite_log).text;
    check(failed.find("60 WPM | FAIL")!=failed.npos&&failed.find("Received  (none)")!=failed.npos&&
          failed.find("130 dB")!=failed.npos&&failed.find("Noise Off")!=failed.npos&&
          controller.field(F::legacy_suite_received).text=="No Morse decoded",
          "A silent channel produced a false success or omitted its failure");

    controller.toggle(F::legacy_suite_test_to_fail,true);
    controller.activate(C::legacy_suite_60);
    wait_for(controller,[&] {
        const auto& text=controller.field(F::legacy_suite_log).text;
        const auto first=text.find("60 WPM | FAIL");
        return first!=text.npos&&text.find("60 WPM | FAIL",first+1)!=text.npos;
    },60s,"Repeated failures");
    check(controller.enabled(C::legacy_suite_stop),"Test to Fail stopped at the first failure");
    controller.activate(C::legacy_suite_stop);
    const auto stopped=controller.field(F::legacy_suite_log).text;
    check(stopped.find("60 WPM | FAIL")!=stopped.npos,"Stop discarded recorded failures");
    controller.toggle(F::legacy_suite_test_to_fail,false);

    choose(controller,F::legacy_suite_preset,"speakers-mic");
    check(controller.field(F::legacy_suite_power).selected=="1"&&controller.field(F::legacy_suite_loss).selected=="4.21"&&
          controller.field(F::legacy_suite_noise).selected=="-73.5"&&controller.field(F::legacy_suite_spread).selected=="none",
          "Room preset did not restore the measured channel");
    choose(controller,F::legacy_suite_power,"0.5");
    choose(controller,F::legacy_suite_spread,"acoustic-worst");
    check(controller.field(F::legacy_suite_preset).selected=="custom","Edited path still claims a calibrated preset");
    choose(controller,F::legacy_suite_preset,"acoustic-worst");
    check(controller.field(F::legacy_suite_spread).selected=="acoustic-worst","Acoustic Worst did not set spread");
    controller.activate(C::legacy_suite_60);
    completed(controller,60s);
    const auto room=controller.field(F::legacy_suite_log).text;
    check(room.find("Speakers / mic")!=room.npos&&room.find("Acoustic worst")!=room.npos,
          "Measured room and spread are missing from the report");
    check(room.find("Round 1 | 60 WPM | ")!=room.npos&&room.find("60 WPM | ERROR")==room.npos,
          "Measured room did not produce a scored result");

    // Test both ends of the nonzero Doppler range. Reception under these
    // channels may fail. Each run must still be scored and identify its path.
    choose(controller,F::legacy_suite_preset,"audio-cable");
    for(const auto& [id,label]:{
            std::pair{"sub9-best","Sub9 best 0.001Hz 0.005ms"},
            std::pair{"aurora-worst","Aurora worst 55Hz 11ms"}}) {
        choose(controller,F::legacy_suite_spread,id);
        check(controller.field(F::legacy_suite_preset).selected=="custom",
              "Spread edit still claims a calibrated preset");
        choose(controller,F::legacy_suite_power,"0.5");
        check(controller.field(F::legacy_suite_spread).selected==id,
              "Changing power erased the chosen spread");
        controller.activate(C::legacy_suite_60);
        completed(controller,60s);
        const auto result=controller.field(F::legacy_suite_log).text;
        check(result.find(std::string("Doppler / delay ")+label)!=result.npos,
              "Report does not identify the selected spread");
        check((result.find("Round 1 | 60 WPM | PASS")!=result.npos||
               result.find("Round 1 | 60 WPM | FAIL")!=result.npos)&&
              result.find("60 WPM | ERROR")==result.npos,"Spread simulation was not scored");
        choose(controller,F::legacy_suite_preset,"audio-cable");
        check(controller.field(F::legacy_suite_spread).selected=="none",
              "Cable preset did not restore zero spread");
    }

    check(!attempts&&!controller.using_device(),"Simulation attempted to use a live audio device");
    choose(controller,F::legacy_suite_mode,"live");
    check(!controller.field(F::legacy_suite_preset).enabled&&
          controller.field(F::legacy_practice_device).enabled,"Live controls do not match the selected mode");
    controller.close();
    wait_for(controller,[&]{return controller.ready_to_close();},10s,"Closing");
}
}

int main() {
    try {run();}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
