#include "datapump/tunnel/tracking.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace {
constexpr double pi=std::numbers::pi;
constexpr double fs=48000;
void check(bool value,const char* why) {
    if(!value)throw std::runtime_error(why);
}
std::vector<float> chirp(double carrier,double first,double last,std::size_t count) {
    std::vector<float> result(count);
    double phase=0;
    for(std::size_t i=0;i<count;++i) {
        const double f=carrier+first+(last-first)*static_cast<double>(i)/count;
        result[i]=static_cast<float>(std::cos(phase));
        phase+=2*pi*f/fs;
    }
    return result;
}
std::complex<double> projection(std::span<const float> samples,double hz) {
    std::complex<double> sum{};
    for(std::size_t i=31;i<samples.size();++i) {
        const double phase=2*pi*hz*i/fs;
        sum+=double(samples[i])*std::complex<double>(std::cos(phase),-std::sin(phase));
    }
    return sum/double(samples.size()-31);
}
void zero_is_passthrough() {
    datapump::tunnel::SidebandTracker tracker;
    auto samples=chirp(2100,0,0,8192);
    const auto source=samples;
    tracker.correct(samples,0,0);
    double delayed=0;
    for(std::size_t i=2000;i<samples.size();++i) {
        delayed+=double(samples[i])*source[i-127];
    }
    check(delayed>double(samples.size()-2000)*.2,
          "zero correction did not retain a stable group delay");
}
void chunks_preserve_phase_and_tracking() {
    const auto source=chirp(1800,95,315,24000);
    auto whole=source,chunked=source;
    datapump::tunnel::SidebandTracker one,split;
    one.correct(whole,95,315);
    const std::array<std::size_t,7> bounds{0,103,1901,4002,9600,17333,24000};
    for(std::size_t i=1;i<bounds.size();++i) {
        const auto begin=bounds[i-1],end=bounds[i];
        const auto f0=95+220.*static_cast<double>(begin)/source.size();
        const auto f1=95+220.*static_cast<double>(end)/source.size();
        split.correct(std::span(chunked).subspan(begin,end-begin),f0,f1);
    }
    for(std::size_t i=40;i<whole.size();++i)
        check(std::abs(whole[i]-chunked[i])<2e-5f,"chunk boundaries changed tracker phase");
    const auto before=std::abs(projection(source,1800));
    const auto after=std::abs(projection(whole,1800));
    check(after>before*8,"positive residual chirp was not removed");
}
void negative_chirp_and_reset() {
    datapump::tunnel::SidebandTracker tracker;
    auto samples=chirp(2300,-420,-95,16000);
    const auto before=std::abs(projection(samples,2300));
    tracker.correct(samples,-420,-95);
    check(std::abs(projection(samples,2300))>before*8,"negative residual chirp was not removed");
    tracker.reset();
    auto next=chirp(2300,0,0,4096);
    const auto expected=next;
    tracker.correct(next,0,0);
    double reset_correlation=0;
    for(std::size_t i=512;i<next.size();++i)reset_correlation+=double(next[i])*expected[i-127];
    check(reset_correlation>double(next.size()-512)*.2,"reset retained a previous correction");
}
void low_frequency_passband_and_zero_start() {
    datapump::tunnel::SidebandTracker tracker;
    auto samples=chirp(600,40,120,12000);
    const auto before=std::abs(projection(samples,600));
    tracker.correct(samples,40,120);
    check(std::abs(projection(samples,600))>before*8,
          "low USB-D carrier residual was not removed");

    std::vector<float> startup(8192);
    double phase=0;
    for(std::size_t i=0;i<startup.size();++i) {
        const double residual=i<2048?0:90.*double(i-2048)/(startup.size()-2048);
        startup[i]=static_cast<float>(std::cos(phase));
        phase+=2*pi*(720+residual)/fs;
    }
    datapump::tunnel::SidebandTracker split;
    split.correct(std::span(startup).first(2048),0,0);
    split.correct(std::span(startup).subspan(2048),0,90);
    const auto startup_score=std::abs(projection(std::span(startup).subspan(4000),720));
    check(startup_score>.30,
          "a zero-offset block shifted the delayed correction phase");
}
void dial_holds_and_recenters() {
    using datapump::tunnel::sideband_dial;
    check(sideband_dial(145000000,145000100,0)==144999500,
          "initial dial did not place the carrier at 550 Hz");
    check(sideband_dial(145000260,145000310,144999500)==144999500,
          "dial stepped inside the full-stripe hold range");
    check(sideband_dial(145000300,145000300,144999500)==144999750,
          "dial did not recenter at the forecast midpoint");
    check(sideband_dial(144999000,144999000,144999500)==144998450,
          "dial did not immediately recenter after a satellite change");
}
void reject_bad_forecasts() {
    datapump::tunnel::SidebandTracker tracker;
    auto samples=chirp(1500,0,0,1024);
    bool rejected=false;
    try {tracker.correct(samples,501,0);}catch(const std::invalid_argument&){rejected=true;}
    check(rejected,"out-of-bound tracking correction was accepted");
    rejected=false;
    try {(void)datapump::tunnel::sideband_dial(0,1,0);}catch(const std::invalid_argument&){rejected=true;}
    check(rejected,"invalid SSB dial forecast was accepted");
}
}

int main() {
    try {
        zero_is_passthrough();
        chunks_preserve_phase_and_tracking();
        negative_chirp_and_reset();
        low_frequency_passband_and_zero_start();
        dial_holds_and_recenters();
        reject_bad_forecasts();
        std::cout<<"Tunnel USB-D tracker tests passed\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
