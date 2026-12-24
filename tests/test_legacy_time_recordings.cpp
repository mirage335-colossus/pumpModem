#include "legacy_recordings.hpp"
#include "datapump/legacy/lf_time.hpp"
#include "datapump/legacy/wwv.hpp"
#include "datapump/legacy/wwv_spacing.hpp"
#include "datapump/resampler.hpp"
#include <cstdint>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace datapump::legacy;
constexpr unsigned rate=8000;

std::vector<float> recording(const std::string& name,unsigned seconds) {
    const auto input=legacy_test::fixture("ic7100-time/"+name,32768.);
    if(input.size()!=48000*seconds)throw std::runtime_error("Unexpected recording length for "+name);
    datapump::audio::Resampler resampler(48000,rate);
    std::vector<float> pcm(seconds*rate);
    const auto progress=resampler.process(input,pcm,true);
    if(progress.consumed!=input.size()||progress.produced!=pcm.size())
        throw std::runtime_error("Incomplete resampling of "+name);
    return pcm;
}

void check_wwv(const std::string& name,unsigned seconds,std::int64_t expected_ms,
               unsigned spacing_start=0) {
    const auto pcm=recording(name,seconds);
    bool dated=false,second_phase=false;
    WwvDecoder decoder([&](double,TimeSource source,std::int64_t utc,std::uint64_t sample) {
        if(!expected_ms||source!=TimeSource::wwv||utc!=expected_ms||sample>=pcm.size())
            throw std::runtime_error("Unexpected dated fix in "+name);
        dated=true;
    },{},true,{},[&](unsigned period,unsigned,std::uint64_t sample) {
        if(period==1&&sample<pcm.size())second_phase=true;
    });
    decoder.push(pcm);
    if(expected_ms&&!dated)throw std::runtime_error("Missing dated fix in "+name);
    if(!expected_ms&&!second_phase)throw std::runtime_error("Missing second phase in "+name);
    if(spacing_start) {
        // This interval has paired modulation tones, independent of the RF carrier fit.
        detail::WwvSpacing spacing;
        spacing.push(std::span<const float>(pcm).subspan(spacing_start*rate,10*rate));
        const auto ppb=spacing.sample_ppb();
        if(!ppb||*ppb < -10000||*ppb > -2000)
            throw std::runtime_error("Lost 2.5 MHz audio-clock spacing measurement");
    }
}

void check_lf() {
    const auto pcm=recording("20261223T234829Z-60kHz.s16le",188);
    LfTimeDecoder decoder([](double,TimeSource,std::int64_t,std::uint64_t) {
        throw std::runtime_error("Steady 60 kHz beat produced a false date");
    },1000.,LfTimeDecoder::Channel::shared60);
    decoder.push(pcm);
    const auto status=decoder.status();
    if(status.beat_hz!=1000||
       (status.state!=LfProgress::State::steady&&status.state!=LfProgress::State::no_contrast))
        throw std::runtime_error("Expected a 1 kHz beat without usable LF modulation");
}
}

int main() try {
    check_lf();
    check_wwv("20261223T235443Z-5000kHz.s16le",224,1798070279000LL); // 23:57:59 UTC
    check_wwv("20261223T235828Z-2500kHz.s16le",210,1798070459000LL,159); // 00:00:59 UTC
    check_wwv("20261224T000159Z-10000kHz.s16le",190,0);
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
