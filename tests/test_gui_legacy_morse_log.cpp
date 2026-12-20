#include "../src/gui/legacy/morse_suite.hpp"

#include <array>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

using namespace datapump;
using namespace std::chrono_literals;

namespace {
using Log=gui::legacy_ui::MorseSuiteLog;
using Window=legacy::MorseAlphabetWindow;
using Snapshot=legacy::MonitorSnapshot;
using Mode=legacy::Mode;
constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZ";
const auto origin=Log::Clock::time_point{100s};

void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
bool contains(const std::string& text,std::string_view part) {
    return text.find(part)!=std::string::npos;
}
Snapshot capture(std::uint64_t end) {
    Snapshot result;
    result.active=true;
    result.segment=result.capture_segment=3;
    result.sample_origin=origin;
    result.sample_end=end;
    return result;
}
void detection(Snapshot& snapshot,std::string text,std::uint64_t end,double hz=800,
               Mode mode=Mode::morse,bool observation=false) {
    legacy::Config config;
    config.mode=mode;config.carrier_hz=hz;
    snapshot.detections.push_back({config,std::move(text),observation,{},end});
}
void delayed_and_overlapping() {
    Log log;
    const std::array windows{Window{60,8000,64000},Window{30,80000,128000}};
    log.start(800,false,"scripted microphone");
    log.begin_round(windows);

    // The previous audio and unrelated labels cannot contribute to this run.
    auto first=capture(72000);
    detection(first,"stale",4000);
    detection(first,"observation",16000,800,Mode::morse,true);
    detection(first,"other mode",16000,800,Mode::bpsk31);
    detection(first,"other frequency",16000,950);
    detection(first,"SOS",16000);
    first.detections.back().sos=legacy::SosMatch{9000,16000,800,-7};
    detection(first,std::string(alphabet.substr(0,25)),63000);
    log.observe(first,origin);
    check(!log.complete()&&!log.error(),"A delayed last letter was scored early");

    // The next rate has begun while the previous decoder is finishing.
    auto second=capture(96000);
    detection(second,"Z",64000);
    detection(second,"A B C D E F G H I J K L M ",94000,803);
    log.observe(second,origin);
    check(!log.complete()&&!log.error(),"Second rate was scored before its end");

    auto last=capture(144001);
    detection(last,"NOPQRSTUVWXYZ",128000,803);
    log.observe(last,origin);
    const auto text=log.text();
    check(log.complete()&&!log.error(),"Delayed alphabet did not complete");
    check(contains(text,"PASS")&&contains(text,"Expected")&&contains(text,"Received")&&
          contains(text,"Round 1")&&contains(text,"60 WPM")&&contains(text,"30 WPM")&&
          contains(text,alphabet)&&!contains(text,"FAIL"),"Correct alphabets were not logged");
    check(!contains(text,"stale")&&!contains(text,"observation")&&!contains(text,"other mode")&&
          !contains(text,"other frequency"),"Unrelated detections leaked into the log");
    const auto revision=log.revision();
    log.observe(capture(160000),origin);
    check(log.text()==text&&log.revision()==revision,"Completed run was scored twice");
}
void mismatches() {
    Log log;
    const std::array windows{Window{60,8000,64000}};
    for(const auto received:{"ABCDEFGHIJKLMNOPQRSTUVWXY","ABXDEFGHIJKLMNOPQRSTUVWXYZ",
                             "ABCDEFGHIJKLMNOPQRSTUVWXYZQ","ABC\x1b[31mDEF"}) {
        log.start(800,false,"scripted mismatch");
        log.begin_round(windows);
        auto snapshot=capture(80000);
        detection(snapshot,received,63000);
        log.observe(snapshot,origin);
        const auto text=log.text();
        check(log.complete()&&contains(text,"FAIL")&&contains(text,"Expected")&&contains(text,"Received"),
              "A mismatch was not logged");
        check(!contains(text,"\x1b"),"Control bytes escaped the receive filter");
    }
    log.start(800,false,"two carriers");
    log.begin_round(windows);
    auto snapshot=capture(80000);
    detection(snapshot,std::string(alphabet),63000,800);
    detection(snapshot,"E",63000,820);
    log.observe(snapshot,origin);
    check(log.complete()&&contains(log.text(),"FAIL"),"A second nearby track was overlooked");
}
void capture_failures() {
    const std::array windows{Window{60,8000,64000}};
    Log recovered;
    recovered.start(800,false,"recovered microphone",3);
    recovered.begin_round(windows);
    auto block=capture(80000);
    block.loss=true;
    detection(block,std::string(alphabet),64000);
    recovered.observe(block,origin);
    check(!recovered.error()&&contains(recovered.text(),"PASS")&&contains(recovered.text(),"before this test"),
          "A previous capture warning aborted a healthy run");
    recovered.begin_round(windows);
    block.segment=block.capture_segment=4;
    recovered.observe(block,origin);
    check(recovered.error(),"A previous warning masked a new loss");
    Log late;
    late.start(800,false,"late microphone");
    late.begin_round(windows);
    auto delayed=capture(80000);
    delayed.sample_origin=origin+1100ms;
    late.observe(delayed,origin);
    check(late.error()&&contains(late.text(),"after the first mark"),"Late microphone start scored a test");
    for(bool loss:{false,true}) {
        Log log;
        log.start(800,false,"interrupted capture");
        log.begin_round(windows);
        log.observe(capture(10000),origin);
        auto snapshot=capture(80000);
        if(loss)snapshot.loss=true;
        else snapshot.segment=snapshot.capture_segment=4;
        log.observe(snapshot,origin);
        check(log.error(),"A capture discontinuity did not invalidate the test");
    }
    Log stopped;
    stopped.start(800,false,"cancelled");
    stopped.begin_round(windows);
    auto partial=capture(20000);
    detection(partial,"ABC",19000);
    stopped.observe(partial,origin);
    stopped.interrupt("Operator stopped",true);
    check(!contains(stopped.text(),"PASS"),"A partial run passed on cancellation");
    check(!stopped.error(),"Operator cancellation was reported as an error");
}
void repeated_failures() {
    Log log;
    const std::array windows{Window{60,8000,64000}};
    log.start(800,true,"repeat");
    log.begin_round(windows);
    auto good=capture(80000);
    detection(good,std::string(alphabet),63000);
    log.observe(good,origin);
    check(log.complete()&&!contains(log.text(),"PASS"),"Test to Fail retained a successful case");
    for(unsigned i=0;i<1000;++i) {
        log.begin_round(windows);
        auto bad=capture(80000);
        detection(bad,std::string(500,'E'),63000);
        log.observe(bad,origin);
        check(log.complete(),"A repeated trial did not finish");
    }
    const auto text=log.text();
    check(log.repeat()&&log.round()>=1000&&contains(text,"FAIL"),"Repeated failures were not retained");
    check(text.size()<=256*1024,"Repeated failures exceeded the log limit");
    check(contains(text,"omitted")||contains(text,"Omitted"),"Discarded failures were not counted");
}
}

int main() {
    try {
        delayed_and_overlapping();mismatches();capture_failures();repeated_failures();
        std::cout<<"Legacy Morse suite log checks passed\n";
    }catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';return 1;
    }
}
