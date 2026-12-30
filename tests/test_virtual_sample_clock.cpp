#include "datapump/virtual_radio/audio.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/satellite/rig.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <vector>

using namespace datapump;
using namespace datapump::virtual_radio;
using namespace std::chrono_literals;

namespace {
void check(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}
class Fake final : public Endpoint {
public:
    double ppm=0;
    std::uint64_t generation=7;
    std::size_t read_limit=20000,read_count=0,write_count=0,write_frames=0;
    bool keyed_state=true;
    bool guest()const noexcept override{return false;}
    double utc()const noexcept override{return 1700000000.+read_count*.02;}
    unsigned speed()const noexcept override{return 1;}
    std::uint64_t epoch()const noexcept override{return generation;}
    double sample_clock_ppm()const noexcept override{return ppm;}
    void tune(const satellite::RigPlan&)override{}
    void key(bool on)override{keyed_state=on;}
    bool keyed()const override{return keyed_state;}
    bool begin_capture()override{read_count=0;return true;}
    void end_capture()override{}
    bool begin_playback()override{return keyed_state;}
    void end_playback()override{}
    bool read(Samples& out,double& time,std::uint64_t& epoch,std::stop_token stop)override {
        if(stop.stop_requested()||read_count>=read_limit)return false;
        for(std::size_t i=0;i<out.size();++i)
            out[i]=.25f*std::sin(2*std::numbers::pi*1000*(read_count*block_size+i)/sample_rate);
        time=utc();epoch=generation;++read_count;return true;
    }
    bool write(const Samples& block,std::stop_token stop)override {
        if(stop.stop_requested()||!keyed_state)return false;
        ++write_count;
        for(float value:block) {
            check(std::isfinite(value),"nonfinite playback sample");
            if(value==0.f)break;
            ++write_frames;
        }
        return true;
    }
};
std::size_t captured_count(double ppm,std::size_t target,
                           std::vector<double>* map_first=nullptr,
                           std::vector<audio::TimePrediction>* timing=nullptr) {
    auto device=std::make_shared<Fake>();
    device->ppm=ppm;
    device->read_limit=(target+block_size-1)/block_size;
    station.store(device);
    std::size_t total=0;
    audio::Options options;
    if(map_first)options.capture_sample_map=[&](const auto& m) {
        check(m.native_rate==sample_rate&&m.source_frame_offsets.size()>0,
              "capture sample map lost its native frame metadata");
        map_first->push_back(static_cast<double>(m.source_frame_origin)+
                             m.source_frame_offsets.front());
    };
    if(timing) {
        options.request_capture_timing=true;
        options.capture_timing=[&](const auto& t){timing->push_back(t);};
    }
    audio::capture(sample_rate,std::string(device_id),[&](std::span<const float> out) {
        total+=out.size();return true;
    },{},{},options);
    station.store({});
    return total;
}
std::size_t played_count(double ppm,bool force_epoch_change=false) {
    auto device=std::make_shared<Fake>();
    device->ppm=ppm;
    station.store(device);
    std::size_t generated=0;
    bool changed=false,failed=false;
    try {
        audio::playback(sample_rate,std::string(device_id),[&](std::span<float> out) {
            if(force_epoch_change&&!changed) {
                ++device->generation;changed=true;
            }
            if(generated>=sample_rate*20ULL)return std::size_t{0};
            const auto n=std::min(out.size(),static_cast<std::size_t>(sample_rate)*20-generated);
            std::fill_n(out.begin(),n,.25f);
            generated+=n;return n;
        });
    } catch(const Error&) {failed=true;}
    station.store({});
    if(force_epoch_change) {
        check(failed&&device->write_count==0,
              "playback crossed a station-clock epoch");
        return 0;
    }
    check(!failed,"finite virtual playback failed");
    return device->write_frames;
}
}

int main()try {
    const auto nominal=captured_count(0,240000);
    const auto fast=captured_count(50,240000);
    const auto slow=captured_count(-50,240000);
    check(fast>nominal&&nominal>slow,
          "RX sample-clock correction did not produce more samples for faster clocks");
    check(std::abs(static_cast<double>(fast-slow)-24.)<8.,
          "RX endpoint oscillator correction has the wrong ppm scale");

    std::vector<double> map;
    std::vector<audio::TimePrediction> times;
    captured_count(40,24000,&map,&times);
    check(!map.empty()&&map.size()==times.size(),"sample maps and timestamps lost block alignment");
    check(!map.empty(),"capture emitted no source coordinates");
    for(std::size_t i=0;i<map.size();++i) {
        if(i) {
            const double mapped=map[i]-map[i-1];
            const double timed=static_cast<double>(times[i].utc_seconds-times[i-1].utc_seconds)*sample_rate;
            check(std::abs(mapped-timed)<1e-5,
                  "capture source-map slope disagrees with station UTC timing");
            check(times[i].seconds_per_frame<1./sample_rate,
                  "fast RX oscillator did not appear in capture timing");
        }
    }

    const auto playback_nominal=played_count(0);
    const auto playback_fast=played_count(50);
    const auto playback_slow=played_count(-50);
    check(playback_fast<playback_nominal&&playback_nominal<playback_slow,
          "TX sample-clock correction did not consume logical samples at the oscillator rate");
    check(std::abs(static_cast<double>(playback_slow-playback_fast)-96.)<8.,
          "TX endpoint oscillator correction has the wrong ppm scale");
    played_count(0,true);
    auto invalid=std::make_shared<Fake>();
    invalid->ppm=1001;
    station.store(invalid);
    bool rejected=false;
    try {audio::capture(sample_rate,std::string(device_id),[](auto){return false;});}
    catch(const Error&){rejected=true;}
    station.store({});
    check(rejected,"out-of-range sample-clock declarations were accepted");
    std::cout<<"virtual sample-clock conversions passed\n";
    return 0;
}catch(const std::exception& error) {
    station.store({});
    std::cerr<<"virtual sample-clock check failed: "<<error.what()<<'\n';
    return 1;
}
