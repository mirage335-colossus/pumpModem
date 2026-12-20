#include "../src/gui/matrix/controller.hpp"
#include "datapump/audio.hpp"
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
using namespace std::chrono_literals;
namespace ui=datapump::gui::ui;
using F=ui::Field;
using C=ui::Command;
std::atomic<unsigned> opens{},active{},output_attempts{},unexpected_capture{};
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
template<class Predicate>
void wait_for(datapump::gui::matrix_ui::Controller& controller,Predicate predicate,const char* message) {
    const auto deadline=std::chrono::steady_clock::now()+12s;
    while(std::chrono::steady_clock::now()<deadline) {
        controller.poll(true);
        if(predicate())return;
        std::this_thread::sleep_for(20ms);
    }
    throw std::runtime_error(message);
}
}

namespace datapump::audio {
// This test never opens a real audio endpoint. An unexpected operating
// capture or playback is an error, including during a mode handoff.
void playback(std::uint32_t,const std::string&,const PlaybackCallback&,std::stop_token,
              StreamFormatCallback,double,ChannelMode) {
    ++output_attempts;
    throw Error("Unexpected output in passive satellite test");
}
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& source,
              std::stop_token stop,StreamFormatCallback format,ChannelMode channels,Options) {
    playback(rate,device,source,stop,std::move(format),1.0,channels);
}
void capture(std::uint32_t requested,const std::string&,const CaptureCallback& chunk,
             std::stop_token stop,StreamFormatCallback on_format,Options options) {
    ++opens;++active;
    struct Close {~Close(){--active;}} close;
    if(requested!=48000||options.capture_rate_mode!=CaptureRateMode::native) {
        ++unexpected_capture;
        throw Error("Unexpected non-native satellite capture");
    }
    StreamFormat format;
    format.logical_rate=format.hardware_rate=8000;
    format.usable_passband_hz=4000;
    if(on_format)on_format(format);
    constexpr int rate=8000,block=256;
    std::array<float,block> pcm{};
    std::uint32_t random=427;
    std::uint64_t cursor=0;
    const auto start=std::chrono::steady_clock::now();
    while(!stop.stop_requested()) {
        for(auto& x:pcm) {
            random=1664525u*random+1013904223u;
            const double noise=(double(random)/4294967296.-.5)*.08;
            x=static_cast<float>(.25*std::sin(2*std::numbers::pi*1550*double(cursor++)/rate)+noise);
        }
        std::this_thread::sleep_until(start+std::chrono::nanoseconds(cursor*125000));
        if(stop.stop_requested()||!chunk(pcm))return;
    }
}
}

int main() {
    try {
        // Avoid reading an operator's saved prediction files during the test.
        const auto root=(std::filesystem::temp_directory_path()/
            ("datapump-test-satellite-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))).string();
#ifdef _WIN32
        _putenv_s("LOCALAPPDATA",root.c_str());
#elif defined(__APPLE__)
        setenv("HOME",root.c_str(),1);
#else
        setenv("XDG_DATA_HOME",root.c_str(),1);
#endif
        datapump::gui::matrix_ui::Controller controller([]{return true;});
        controller.selected(true);
        // Manual must be selected before any satellite operation is enabled.
        controller.select(F::satellite_rig,"manual");
        check(controller.field(F::satellite_rig).selected=="manual","manual control unavailable");
        controller.edit(F::satellite_latitude,"40");
        controller.edit(F::satellite_longitude,"-90");
        controller.edit(F::satellite_altitude,"0");
        controller.activate(C::satellite_set_site);
        controller.select(F::satellite_target,"mode-0");
        controller.activate(C::satellite_listen);
        check(controller.field(F::satellite_operation).selected=="listen","listen button did not start survey");
        wait_for(controller,[]{return active.load()==1;},"passive capture did not start");
        wait_for(controller,[&] {
            const auto& rows=controller.field(F::satellite_list).records;
            return !rows.empty()&&!rows.front().cells.empty()&&
                rows.front().cells.front().text=="+"&&rows.front().cells.front().tone==ui::TextTone::caution;
        },"synthetic tone did not produce yellow power evidence");
        {
            using namespace datapump::gui;
            constexpr auto waterfall=ui::Bitmap::matrix_waterfall;
            check(controller.bitmap_title(waterfall)=="Passive survey waterfall","wrong survey display");
            BitmapImage image(314,96,PixelFormat::gray8);
            controller.bitmap(waterfall).paint(full_bitmap_request(314,96),
                [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
            // 1550 Hz is bin 198, offset 159 from the first displayed bin.
            check(image.pixels()[159]>200&&image.pixels()[159]>image.pixels()[120]+80,
                  "passive waterfall missed the current 1550 Hz tone");
        }
        check(opens==1&&unexpected_capture==0&&output_attempts==0,"unexpected audio ownership");
        controller.select(F::satellite_operation,"beacon");
        check(controller.field(F::satellite_operation).selected=="beacon"&&active==1&&opens==1,
              "switching between passive modes reopened audio");
        controller.select(F::matrix_source,"simulation");
        wait_for(controller,[&]{return active==0&&!controller.using_device();},"simulation retained capture");
        check(controller.field(F::satellite_operation).selected=="preview"&&
              controller.field(F::satellite_list).records.front().cells.front().text=="X",
              "live tuning or evidence persisted in simulation");
        controller.activate(C::satellite_listen);
        check(controller.bitmap_title(ui::Bitmap::matrix_waterfall)=="Simulated survey waterfall"&&
              opens==1&&active==0&&output_attempts==0,"simulated listening accessed hardware");
        controller.activate(C::satellite_listen);
        check(controller.field(F::satellite_operation).selected=="preview","listen button did not stop");
        controller.select(F::satellite_list,"mode-0");
        const auto& rows=controller.field(F::satellite_list).records;
        check(!rows.empty()&&rows.front().cells.size()>1&&
              rows.front().cells[1].text.find("OFF")!=std::string::npos,"mode did not disable");
        controller.select(F::satellite_operation,"preview");
        controller.selected(false);
        wait_for(controller,[&]{return !controller.using_device()&&active==0;},"deselection retained audio");
        controller.close();
        check(controller.ready_to_close()&&active==0&&output_attempts==0&&unexpected_capture==0,
              "passive survey did not close cleanly");
        std::cout<<"Satellite passive controller integration passed\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';return 1;
    }
}
