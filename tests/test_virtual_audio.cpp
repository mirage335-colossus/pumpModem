#include "datapump/virtual_radio/audio.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/satellite/rig.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace datapump;

namespace {
class Fake final : public virtual_radio::Endpoint {
public:
    bool transmit=false;
    unsigned reads=0,writes=0,opened=0,closed=0;
    bool guest() const noexcept override {return false;}
    double utc() const noexcept override {return 1700000000.;}
    unsigned speed() const noexcept override {return 1;}
    std::uint64_t epoch() const noexcept override {return 1;}
    void tune(const satellite::RigPlan&) override {}
    void key(bool value) override {transmit=value;}
    bool keyed() const override {return transmit;}
    bool begin_capture() override {++opened;return true;}
    void end_capture() override {++closed;}
    bool read(virtual_radio::Samples& block,double& time,std::uint64_t& generation,std::stop_token) override {
        block.fill(.25f);time=1700000000.+reads*.02;generation=1;++reads;return true;
    }
    bool write(const virtual_radio::Samples& block,std::stop_token) override {
        for(float value:block) assert(std::isfinite(value));
        ++writes;return true;
    }
};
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
    std::cout<<"virtual audio routing ok\n";
}
