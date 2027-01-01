#include "datapump/virtual_radio/audio.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/satellite/rig.hpp"
#include "datapump/tunnel/sonate_receiver.hpp"
#include "tunnel/packet_listen.hpp"
#include "tunnel/radio.hpp"
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>

using namespace datapump;

namespace {
namespace tunnel_ui=gui::tunnel_ui;
class Fake final : public virtual_radio::Endpoint {
public:
    bool transmit=false;
    std::atomic_uint reads{0},timeline{1};
    unsigned writes=0,opened=0,closed=0,norad=0;
    double start_utc=1700000000.;
    bool guest() const noexcept override {return false;}
    double utc() const noexcept override {return start_utc+reads.load()*.02;}
    unsigned speed() const noexcept override {return 1;}
    std::uint64_t epoch() const noexcept override {return timeline.load();}
    void tune(const satellite::RigPlan& p) override {norad=p.tunnel_norad;}
    void key(bool value) override {transmit=value;}
    bool keyed() const override {return transmit;}
    bool begin_capture() override {++opened;return true;}
    void end_capture() override {++closed;}
    bool read(virtual_radio::Samples& block,double& time,std::uint64_t& generation,std::stop_token) override {
        block.fill(.25f);time=start_utc+reads.fetch_add(1)*.02;
        generation=epoch();return true;
    }
    bool write(const virtual_radio::Samples& block,std::stop_token) override {
        for(float value:block) assert(std::isfinite(value));
        ++writes;return true;
    }
};

void wait_for_buffer(tunnel_ui::Radio& radio,double seconds) {
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while(std::chrono::steady_clock::now()<deadline) {
        if(radio.queued_seconds()>=seconds)return;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(false&&"virtual Tunnel capture did not reach its bounded look-ahead");
}

void check_virtual_tunnel_capture_lookahead() {
    using namespace std::chrono_literals;
    auto station=std::make_shared<Fake>();
    virtual_radio::station.store(station);
    gui::matrix_ui::SatelliteHardware hardware;
    hardware.discover=[](std::string_view,std::string_view){return gui::matrix_ui::virtual_ic7100_usb();};
    tunnel_ui::Radio radio(hardware);
    constexpr double first_dial=435825000., second_dial=435827000.;

    radio.track_packet(59112,true);
    auto block=radio.receive_if(first_dial,12000);
    assert(block.rx_hz==first_dial&&block.discontinuity&&!block.pcm.empty()&&block.pcm.size()<=12000);
    assert(station->norad==59112);
    wait_for_buffer(radio,.98);
    assert(radio.queued_seconds()<=1.);
    const auto frames_at_limit=station->reads.load();
    std::this_thread::sleep_for(25ms);
    assert(radio.queued_seconds()<=1.&&station->reads.load()-frames_at_limit<=2);

    double previous_end=block.start_utc+double(block.pcm.size())/tunnel_ui::radio_sample_rate;
    for(unsigned i=0;i<32;++i) {
        block=radio.receive_if(first_dial,12000);
        assert(block.rx_hz==first_dial&&!block.pcm.empty()&&block.pcm.size()<=12000);
        assert(std::abs(block.start_utc-previous_end)<.0001);
        previous_end=block.start_utc+double(block.pcm.size())/tunnel_ui::radio_sample_rate;
    }

    wait_for_buffer(radio,.98);
    block=radio.receive_if(second_dial,12000);
    assert(block.discontinuity&&block.rx_hz==second_dial&&!block.pcm.empty());
    previous_end=block.start_utc+double(block.pcm.size())/tunnel_ui::radio_sample_rate;
    block=radio.receive_if(second_dial,12000);
    assert(block.rx_hz==second_dial&&!block.pcm.empty()&&std::abs(block.start_utc-previous_end)<.0001);

    // A time skip invalidates all the queued PCM from the previous
    // timeline. A blocked producer observes the new epoch on its next read.
    wait_for_buffer(radio,.98);
    const auto before_skip=station->utc();
    ++station->timeline;
    for(unsigned i=0;i<55&&!block.practice.stream_breaks;++i)
        block=radio.receive_if(second_dial,12000);
    assert(block.practice.stream_breaks==1&&block.discontinuity);
    assert(block.start_utc>=before_skip-.021);

    radio.pause_receive();
    block=radio.receive_if(second_dial,12000);
    assert(block.discontinuity&&block.rx_hz==second_dial&&!block.pcm.empty());
    block=radio.receive_if(second_dial,12000);
    assert(block.rx_hz==second_dial&&!block.pcm.empty());

    wait_for_buffer(radio,.90);
    const auto stopped=std::chrono::steady_clock::now();
    radio.stop();
    assert(station->closed==1);
    assert(std::chrono::steady_clock::now()-stopped<std::chrono::seconds(1));

    // Ordinary tracking and keyed/probe paths retain their short FIFO.
    tunnel_ui::Radio ordinary(hardware);
    ordinary.track_packet(59112);
    block=ordinary.receive_if(second_dial,12000);
    assert(block.rx_hz==second_dial&&!block.pcm.empty());
    wait_for_buffer(ordinary,.025);
    assert(ordinary.queued_seconds()<.08);
    ordinary.stop();
    virtual_radio::station.store({});
}

void check_page_if_retune_window() {
    namespace sonate=tunnel::sonate;
    constexpr double key=1798714094.,rf=145825000.,held=rf-tunnel::ssb_carrier_hz;
    gui::matrix_ui::SatelliteHardware hardware;
    hardware.discover=[](std::string_view,std::string_view){return gui::matrix_ui::virtual_ic7100_usb();};
    // Pass constant samples through the native capture and field assembly.
    // Completion here means a detector decision, never a decoded message.
    for(bool protect:{false,true}) {
        auto station=std::make_shared<Fake>();
        station->start_utc=key+.5;
        virtual_radio::station.store(station);
        tunnel_ui::Radio radio(hardware);
        radio.track_packet(59112,true);
        unsigned losses=0,decisions=0;
        sonate::PageReceiver receiver({},"0",{},true,
            [&](sonate::Slot slot,sonate::PageReceiver::CaptureLoss why,unsigned n) {
                if(why==sonate::PageReceiver::CaptureLoss::discontinuity) {
                    assert(slot.utc==key&&n>=17000&&n<23000);
                    ++losses;
                }
            },sonate::Profile::balanced);
        double consumed=0;
        const auto read=[&](double dial) {
            auto block=radio.receive_if(dial+tunnel::ssb_carrier_hz,12000);
            consumed=block.start_utc+double(block.pcm.size())/48000.;
            if(auto hit=receiver.consume(block.start_utc,block.pcm,block.discontinuity,sonate::Input::usb)) {
                assert(hit->slot.utc==key&&!hit->quiet&&!hit->message);
                ++decisions;
            }
            return block.discontinuity;
        };
        while(consumed<key+1.40)read(held);
        wait_for_buffer(radio,.98);
        const auto utc=station->utc();
        assert(utc>=key+2.35&&utc<key+2.56);
        const auto next=protect?tunnel_ui::page_if_dial(utc,consumed,rf+245.,rf+260.,held):
                                tunnel::sideband_dial(rf+245.,rf+260.,held);
        assert(read(next)==!protect);
        while(consumed<key+2.60)read(next);
        assert(losses==unsigned(!protect)&&decisions==unsigned(protect));
        if(protect) {
            // Preserve both the queued reply and the late matched control.
            assert(tunnel_ui::page_if_dial(key+4.1,key+2.5,rf+245.,rf+260.,held)==held);
            assert(tunnel_ui::page_if_dial(key+4.1,key+3.2,rf+245.,rf+260.,held)==held);
            while(consumed<key+sonate::end_background)read(held);
            const auto correction=tunnel_ui::page_if_dial(key+4.1,consumed,rf+220.,rf+260.,held);
            assert(correction!=held&&read(correction));
            assert(radio.receive(rf,12000).discontinuity);
            const auto urgent=tunnel_ui::page_if_dial(key+1.3,key+1.3,rf+180.,rf+520.,held);
            assert(urgent!=held);
        }
        radio.stop();
        virtual_radio::station.store({});
    }
}
}

int main() {
    auto fake=std::make_shared<Fake>();
    virtual_radio::station.store(fake);
    bool physical_capture_rejected=false,physical_playback_rejected=false,alias_monitor_rejected=false;
    try {audio::capture(48000,"default",[](std::span<const float>){return false;});}
    catch(const Error&) {physical_capture_rejected=true;}
    try {audio::playback(48000,"default",[](std::span<float>){return std::size_t{0};});}
    catch(const Error&) {physical_playback_rejected=true;}
    audio::Options monitor_options;monitor_options.virtual_monitor=true;
    try {audio::playback(48000,"virtual-radio-output-not-available",
        [](std::span<float>){return std::size_t{0};},{},{},audio::ChannelMode::left_mono,monitor_options);}
    catch(const Error&) {alias_monitor_rejected=true;}
    assert(physical_capture_rejected&&physical_playback_rejected&&alias_monitor_rejected);
    unsigned callbacks=0;
    audio::StreamFormat announced;
    audio::capture(8000,std::string(virtual_radio::device_id),[&](std::span<const float> samples) {
        assert(!samples.empty());
        double mean=0;
        for(float sample:samples) {assert(std::isfinite(sample)&&std::abs(sample)<1.f);mean+=sample;}
        assert(std::abs(mean/samples.size()-.25)<.08);
        ++callbacks;return false;
    },{},[&](const auto& value){announced=value;});
    assert(callbacks==1&&fake->opened==1&&fake->closed==1);
    assert(announced.capture_callback_may_block&&announced.hardware_rate==48000&&announced.logical_rate==8000);

    audio::Options timing_options;
    timing_options.request_capture_timing=true;
    std::vector<audio::TimePrediction> predictions;
    std::vector<std::uint64_t> frame_starts;
    timing_options.capture_timing=[&](const auto& value){predictions.push_back(value);};
    timing_options.capture_sample_map=[&](const auto& value){frame_starts.push_back(value.first_output_frame);};
    unsigned long_capture_blocks=0;
    audio::capture(48000,std::string(virtual_radio::device_id),[&](std::span<const float>) {
        return ++long_capture_blocks<3;
    },{}, {},timing_options);
    assert(predictions.size()==3&&frame_starts.size()==3);
    for(std::size_t i=0;i<predictions.size();++i)
        assert(std::abs(static_cast<double>(predictions[i].utc_seconds-predictions[0].utc_seconds)-
                        static_cast<double>(frame_starts[i]-frame_starts[0])/48000.)<1e-9);

    unsigned consumed=0;
    bool unkeyed_rejected=false;
    try {
        audio::playback(48000,std::string(virtual_radio::device_id),[&](std::span<float> out) {
            ++consumed;std::fill(out.begin(),out.end(),.125f);return out.size();
        },{}, {},true);
    } catch(const Error&) {unkeyed_rejected=true;}
    assert(unkeyed_rejected&&consumed==0&&fake->writes==0);
    fake->key(true);
    audio::playback(48000,std::string(virtual_radio::device_id),[&](std::span<float> out) {
        if(consumed>=2) return std::size_t{0};
        const auto count=consumed==0?std::size_t{317}:std::size_t{521};
        std::fill_n(out.begin(),count,.125f);++consumed;return count;
    },{}, {},true);
    assert(fake->writes==1&&consumed==2);
    virtual_radio::station.store({});
    check_virtual_tunnel_capture_lookahead();
    check_page_if_retune_window();
    std::cout<<"virtual audio routing ok\n";
}
