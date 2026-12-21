#include "../src/gui/matrix/satellite_capture.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
enum class Scenario { normal, failure, invalid_format };
Scenario scenario=Scenario::normal;
void check(bool ok,const char* text) {
    if(!ok)throw std::runtime_error(text);
}
}

// Exercise the real helper without opening an audio device.
namespace datapump::audio {
void capture(std::uint32_t requested,const std::string& device,const CaptureCallback& chunk,
             std::stop_token stop,StreamFormatCallback format,Options options) {
    check(requested==48000&&!stop.stop_requested(),"capture arguments");
    check(device==(options.exclusive?"hw:CARD=CODEC,DEV=0":"test"),"wrong direct/shared capture policy");
    check(options.capture_rate_mode==CaptureRateMode::native,"native capture");
    check(options.minimum_hardware_rate==8000&&options.maximum_hardware_rate==192000,"rate bounds");
    check(bool(options.capture_discontinuity),"gap callback");
    StreamFormat f;
    f.hardware_rate=48000;
    f.logical_rate=scenario==Scenario::invalid_format?44100:48000;
    format(f);
    const std::array<float,3> pcm{1,2,3};
    check(chunk(pcm),"first block");
    if(scenario==Scenario::failure)throw Error("simulated capture failure");
    options.capture_discontinuity();
    check(chunk(pcm),"resumed block");
    f.hardware_rate=f.logical_rate=44100;
    format(f);
    check(chunk(pcm),"new rate block");
}
}

int main() {
    using namespace datapump;
    using gui::matrix_ui::capture_satellite;
    try {
        std::vector<std::string> events;
        auto observer=[&](std::span<const float> pcm,std::uint32_t rate) {
            events.push_back((pcm.empty()?"segment ":"pcm ")+std::to_string(rate));
        };
        auto ready=[&]{events.push_back("ready");};
        capture_satellite("test",observer,ready,{});
        const std::vector<std::string> expected{
            "segment 0","segment 48000","ready","pcm 48000","segment 0",
            "segment 48000","pcm 48000","segment 0","segment 44100","pcm 44100","segment 0"
        };
        check(events==expected,"segment lifecycle");
        events.clear();
        capture_satellite("hw:CARD=CODEC,DEV=0",observer,ready,{},true);
        check(events==expected,"paired USB capture changed segment lifecycle");
        events.clear();scenario=Scenario::failure;
        try {capture_satellite("test",observer,ready,{});throw std::logic_error("expected failure");}
        catch(const Error&) {}
        check(events==std::vector<std::string>{"segment 0","segment 48000","ready","pcm 48000","segment 0"},
              "failure cleanup");
        events.clear();scenario=Scenario::invalid_format;
        try {capture_satellite("test",observer,ready,{});throw std::logic_error("expected invalid rate");}
        catch(const Error&) {}
        check(events==std::vector<std::string>{"segment 0"},"reject resampled format");
        std::cout<<"Satellite capture helper passed\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';return 1;
    }
}
