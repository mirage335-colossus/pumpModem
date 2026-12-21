#include "../src/gui/matrix/controller.hpp"
#include "datapump/audio.hpp"
#include "../src/gui/matrix/satellite_panel.hpp"
#include "fixture_satellite_radio.hpp"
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
using datapump::satellite::fixture::FakeRadio;
using datapump::satellite::fixture::LocalRadio;
std::shared_ptr<FakeRadio> tx_radio;
bool reject_open=false;
unsigned nonzero_blocks=0;
bool keyed() {
    std::lock_guard lock(tx_radio->mutex);
    return tx_radio->keyed!=0;
}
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
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& next,std::stop_token,
              StreamFormatCallback on_format,double,ChannelMode) {
    ++output_attempts;
    if(!tx_radio||device!="fake-output")throw Error("Unexpected output in passive satellite test");
    check(!keyed(),"CI-V keyed before opening audio");
    if(reject_open)throw Error("Simulated playback failure");
    StreamFormat format;
    format.logical_rate=format.hardware_rate=rate;
    format.usable_passband_hz=rate/2.;
    on_format(format);
    check(keyed(),"CI-V did not wait for and key on format readiness");
    std::array<float,2048> samples{};
    for(unsigned i=0;i<4096;++i) {
        const auto n=next(samples);
        if(!n) {
            check(keyed(),"CI-V released before playback drain");
            return;
        }
        check(keyed()&&n<=samples.size(),"PCM escaped the verified TX interval");
        if(std::any_of(samples.begin(),samples.begin()+n,[](auto x){return x!=0;}))++nonzero_blocks;
    }
    throw Error("Unbounded satellite playback");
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

namespace {
void controlled_playback() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace datapump::satellite;
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<std::size_t>(f)];};
    tx_radio=std::make_shared<FakeRadio>();
    auto owner=std::make_shared<Monitor>([]{return std::make_unique<LocalRadio>(tx_radio);});
    gui::matrix_ui::SatellitePanel panel(fields,owner);
    get(F::matrix_source).selected="live";
    const auto elements=builtin_elements().at(44909);
    const auto epoch=Orbit(elements.line1,elements.line2).epoch_utc();
    const auto point=Orbit(elements.line1,elements.line2).at(epoch,{});
    check(point.has_value(),"missing test geometry");
    panel.poll(epoch,true,true,false);
    get(F::satellite_latitude).text=std::to_string(point->latitude_deg);
    get(F::satellite_longitude).text=std::to_string(point->longitude_deg);
    get(F::satellite_serial).text="test-memory-radio";
    check(panel.activate(C::satellite_set_site),"test radio not selected");
    panel.select(F::satellite_target,"mode-0");
    panel.select(F::satellite_operation,"track");
    panel.poll(epoch+1,true,true,false);
    check(panel.channel().has_value(),"missing test channel");
    panel.commit_link(panel.channel());
    panel.poll(epoch+2,true,true,false);
    check(panel.select(F::satellite_ptt,"civ")&&panel.effective_watts().has_value(),"CI-V choice unavailable");
    const Profile profile{.copies=1,.address_mode=AddressMode::ordinal,.waveform=Waveform::fast_62};
    constexpr std::array<std::uint16_t,1> words{713};
    for(bool denied:{true,false}) {
        reject_open=denied;
        check(panel.begin_transmit(*panel.effective_watts())&&!keyed(),"arming keyed radio prematurely");
        bool failed=false;
        try {
            transmit(profile,Crypto::temporary(),0,words,"fake-output",.22f,{}, {},{}, {},1.,0,{}, {},panel.transmit_power());
        } catch(const Error&) {failed=true;}
        check(failed==denied&&panel.end_transmit().empty()&&!keyed(),"playback completion or RX verification failed");
        check(tx_radio->key_entered==!denied&&(nonzero_blocks>0)==!denied,"failed open keyed or good playback emitted no PCM");
    }
    panel.stop();
    check(!keyed()&&tx_radio->split==0,"direct handoff left TX or split active");
    tx_radio.reset();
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
        controlled_playback();
        std::cout<<"Satellite passive and controlled playback integration passed\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';return 1;
    }
}
