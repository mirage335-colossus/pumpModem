#include "legacy_recordings.hpp"
#include "datapump/legacy/lf_time.hpp"
#include "datapump/legacy/wwv.hpp"
#include "datapump/legacy/wwv_spacing.hpp"
#include "datapump/legacy/wwv_wide.hpp"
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
               unsigned rf,int injection_hz,unsigned spacing_start=0) {
    const auto pcm=recording(name,seconds);
    bool dated=false;
    std::uint64_t edge=0,first_phase=0;
    WwvDecoder decoder([&](double,TimeSource source,std::int64_t utc,std::uint64_t sample) {
        if(!expected_ms||source!=TimeSource::wwv||utc!=expected_ms||sample>=pcm.size())
            throw std::runtime_error("Unexpected dated fix in "+name);
        dated=true;edge=sample;
    },{},true,{},[&](unsigned period,unsigned,std::uint64_t sample) {
        if(period==1&&sample<pcm.size()&&!first_phase)first_phase=sample;
    });
    decoder.push(pcm);
    if(expected_ms&&!dated)throw std::runtime_error("Missing dated fix in "+name);
    if(!first_phase)throw std::runtime_error("Missing second phase in "+name);
    // Compare each cold start to the later dated edge, or the full
    // recording's first long fold on 10 MHz. Only relative phase is known.
    const auto reference=dated?edge:first_phase;
    for(const unsigned start:{0u,12u,30u,47u,66u,83u,108u,123u}) {
        std::uint64_t first=0;
        WwvDecoder quick({}, {},true,{},[&](unsigned period,unsigned,std::uint64_t sample) {
            if(period==1&&!first)first=start*rate+sample;
        });
        const auto limit=start+(dated?20u:62u);
        for(auto i=start;!first&&i<limit;++i)
            quick.push(std::span(pcm).subspan(i*rate,rate));
        const auto distance=(std::max(first,reference)-std::min(first,reference))%rate;
        if(!first||std::min(distance,rate-distance)>rate/100)
            throw std::runtime_error("Quick phase absent or over 10 ms from reference in "+name+
                                     " at "+std::to_string(start)+" s");
    }
    // Translate the original field recording without stretching its
    // sample clock. Only the injected offset and known FIR delay change.
    ReceiveCalibration inject(0.,injection_hz);
    const auto shifted=inject.process(pcm);
    detail::WwvWide wide(rf);
    std::vector<float> restored;
    wide.push(std::span(shifted).subspan(inject.delay()),[&](std::span<const float> samples) {
        restored.insert(restored.end(),samples.begin(),samples.end());
    });
    if(!wide.coarse_hz()||std::abs(*wide.coarse_hz()-injection_hz)>1)
        throw std::runtime_error("Wide acquisition missed the shifted carrier in "+name);
    bool recovered=false;
    WwvDecoder replay([&](double,TimeSource source,std::int64_t utc,std::uint64_t sample) {
        if(!expected_ms||source!=TimeSource::wwv||utc!=expected_ms||sample+wide.skipped()!=edge)
            throw std::runtime_error("Wide translation changed the date or sample index in "+name);
        recovered=true;
    },{},true,{},[&](unsigned period,unsigned,std::uint64_t sample) {
        if(!expected_ms&&period==1&&sample<restored.size())recovered=true;
    });
    replay.push(restored);
    if(!recovered)throw std::runtime_error("Wide translation lost the time observation in "+name);
    if(spacing_start) {
        if(wide.skipped()>spacing_start*rate||restored.size()<(spacing_start+10)*rate-wide.skipped())
            throw std::runtime_error("Wide translation lost the recorded spacing interval");
        detail::WwvSpacing translated;
        translated.push(std::span(restored).subspan(spacing_start*rate-wide.skipped(),10*rate));
        if(!translated.sample_ppb()||*translated.sample_ppb() < -10000||*translated.sample_ppb() > -2000)
            throw std::runtime_error("Wide translation lost the recorded audio spacing");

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
    check_wwv("20261223T235443Z-5000kHz.s16le",224,1798070279000LL,5000000,+100); // 23:57:59 UTC
    check_wwv("20261223T235828Z-2500kHz.s16le",210,1798070459000LL,2500000,-50,159); // 00:00:59 UTC
    check_wwv("20261224T000159Z-10000kHz.s16le",190,0,10000000,-200);
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
