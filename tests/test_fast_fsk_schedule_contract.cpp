#include "fast/fsk_schedule.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace datapump;
using namespace datapump::fast;
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
void rejects(auto&& call,const char* message) {
    bool rejected=false;
    try {call();}catch(const Error&){rejected=true;}
    check(rejected,message);
}
void count_schedule(const Profile& p,std::size_t expected_data,std::size_t expected_interval) {
    const fsk::Schedule schedule(p);
    constexpr auto startup=750+18+12*44;
    check(schedule.preamble_symbols()==18,"FSK bounded acquisition word changed");
    check(schedule.data_symbols==expected_data&&schedule.interval_symbols()==expected_interval,
        "FSK fixed interval geometry changed");
    check(schedule.total_symbols(0)==0&&
          schedule.total_symbols(1)==startup+expected_interval&&
          schedule.total_symbols(2)==startup+2*expected_interval,
          "FSK source-independent totals changed");
    check(fsk::preamble_symbols(p)==startup&&
          schedule.initial_settling_symbols()==750&&
          fsk::symbol_tick(p.sample_rate,750)==24ULL*p.sample_rate,
          "FSK active settling or startup duration changed");
    std::size_t data=0,sync=0;
    const auto timing=fsk::active::public_word_for(p.fsk_tones);
    for(std::size_t k=0;k<schedule.interval_symbols();++k) {
        const auto current=schedule.position(0,k),later=schedule.position(19,k);
        check(current.kind==later.kind&&current.index==later.index&&current.tone==later.tone,
            "FSK ordinal unexpectedly changed physical geometry");
        check(!current.ramp_up&&!current.ramp_down,"FSK inserted an internal envelope gap");
        if(current.kind==fsk::Schedule::Kind::data) {
            check(current.index==data,"FSK data schedule skipped or duplicated a label");
            ++data;
        } else if(current.kind==fsk::Schedule::Kind::sync) {
            check(current.tone==timing[current.index],
                "FSK sync tone map changed");
            ++sync;
        } else throw std::runtime_error("FSK preamble appeared inside a body interval");
    }
    check(data==expected_data&&sync==28*schedule.groups_per_interval,
          "FSK group sync or DATA coverage changed");
    std::size_t group_end=0;
    for(std::size_t group=0;group<schedule.groups_per_interval;++group) {
        check(schedule.group_start(group)==group_end,"FSK group timing has a gap");
        const auto size=schedule.group_symbols(group);
        check(size==44,"FSK group exceeds its fixed public duration");
        group_end+=size;
    }
    check(group_end==expected_interval,"FSK last partial group lost symbols");
    const auto first_settling=schedule.settling_position(0);
    const auto last_settling=schedule.settling_position(schedule.initial_settling_symbols()-1);
    check(first_settling.kind==fsk::Schedule::Kind::settling&&first_settling.ramp_up&&
          first_settling.index==0&&last_settling.kind==fsk::Schedule::Kind::settling&&
          !last_settling.ramp_down&&last_settling.index==schedule.initial_settling_symbols()-1&&
          first_settling.tone==0&&last_settling.tone==0,
          "FSK settling waveform lost its first catalog tone or bounded start/end ramps");
    rejects([&]{(void)schedule.settling_position(schedule.initial_settling_symbols());},
        "FSK out-of-range settling symbol accepted");
    for(std::size_t k=0;k<schedule.preamble_symbols();++k) {
        const auto pos=schedule.preamble_position(k);
        check(pos.kind==fsk::Schedule::Kind::preamble&&
              pos.tone==fsk::active_opening_word(p.fsk_tones)[k]&&!pos.ramp_up&&!pos.ramp_down,
              "FSK preamble changed or acquired an amplitude gap");
    }
    check(schedule.tone_frequency(0)==p.carrier_hz-(p.fsk_tones-1)*p.fsk_spacing_hz/2&&
          schedule.tone_frequency(p.fsk_tones-1)==p.carrier_hz+(p.fsk_tones-1)*p.fsk_spacing_hz/2,
          "FSK tone bank was recentered or truncated");
    rejects([&]{(void)schedule.position(0,expected_interval);},"FSK out-of-range symbol accepted");
    rejects([&]{(void)schedule.group_start(schedule.groups_per_interval);},"FSK out-of-range group accepted");
    rejects([&]{(void)schedule.tone_frequency(p.fsk_tones);},"FSK out-of-range tone accepted");
    rejects([&]{(void)schedule.total_symbols(std::numeric_limits<std::size_t>::max());},
        "FSK symbol-count overflow accepted");
}
void envelope_geometry(const Profile& p) {
    const fsk::Schedule schedule(p);
    const auto count=fsk::symbol_tick(p.sample_rate,1);
    const auto rise=schedule.settling_position(0),flat=schedule.preamble_position(3);
    const fsk::Schedule::Position fall{fsk::Schedule::Kind::sync,0,0,false,true};
    const auto value=[&](const auto& position,std::uint64_t offset) {
        return fsk::amplitude_envelope(position,offset,count,p.sample_rate);
    };
    check(value(rise,0)==0.&&value(flat,0)==1.&&value(flat,count-1)==1.,
        "FSK first ON endpoint or interior ON amplitude changed");
    const auto ramp_end=static_cast<std::uint64_t>(std::ceil(p.sample_rate*fsk::ramp_seconds));
    check(value(rise,ramp_end)==1.&&value(fall,count-ramp_end)==1.,
        "FSK public ramp extends beyond its declared support");
    check(value(fall,count-1)>0.&&value(fall,count-1)<1.,
        "FSK last emitted sample exceeds terminal ramp bounds");
    auto previous=value(rise,0);
    for(std::uint64_t offset=1;offset<=ramp_end;++offset) {
        const auto rising=value(rise,offset),falling=value(fall,count-offset);
        check(std::isfinite(rising)&&rising>=previous&&rising<=1.&&rising==falling,
            "FSK ON/OFF edge envelopes lost bounded monotone symmetry");
        previous=rising;
    }
    const auto first_sync=schedule.position(0,0),last_sync=schedule.position(0,27);
    const auto last_data=schedule.position(0,schedule.group_symbols(0)-1);
    check(value(first_sync,0)==1.&&value(last_sync,count-1)==1.&&value(last_data,count-1)==1.,
        "FSK recurring symbols lost their continuous envelope");
    if(p.sample_rate==48000)check(std::abs(value(rise,ramp_end/2)-.5)<.08&&
        std::abs(value(fall,count-ramp_end/2)-.5)<.08,
        "FSK raised-cosine midpoint changed");
}
}
int main() try {
    check(fsk::active_group_symbols==44,"FSK recurring symbol count changed");
    for(const auto mode:fsk_modes()) {
        auto p=profile(Channel::ssb);apply_fsk_mode(p,mode.id);
        switch(p.fsk_tones) {
        case 4:count_schedule(p,1024,2816);break;
        case 2:count_schedule(p,2048,5632);break;
        default:throw std::runtime_error("Unexpected FSK tone count");
        }
        for(unsigned tone=0;tone<p.fsk_tones;++tone) {
            const auto label=fsk::tone_to_label(tone);
            check(fsk::label_to_tone(label)==tone,"FSK Gray mapping is not invertible");
            if(tone)check(std::popcount(label^fsk::tone_to_label(tone-1))==1,
                "Adjacent FSK tones are not Gray neighbors");
        }
        for(const auto rate:{44100U,48000U,192000U,48001U}) {
            p.sample_rate=rate;
            envelope_geometry(p);
            const fsk::Schedule schedule(p);
            check(fsk::transmission_samples(p,0)==0,"Empty FSK source acquired a preamble");
            check(fsk::transmission_samples(p,1)==fsk::symbol_tick(rate,schedule.total_symbols(1)+28+4*48),
                "FSK transmission estimate disagrees with absolute timing");
            for(const auto k:{0ULL,1ULL,124ULL,125ULL,1024ULL,1000000ULL}) {
                check(fsk::symbol_tick(rate,k+125)-fsk::symbol_tick(rate,k)==std::uint64_t{4}*rate,
                    "FSK absolute clock accumulates rounding drift");
                const auto tick=fsk::symbol_tick(rate,k);
                // For these bounded inputs, products fit and independently
                // check ceil(4*Fs*k/125), including fractional sample periods.
                check(tick==(std::uint64_t{4}*rate*k+124)/125,"FSK rational clock rounded incorrectly");
            }
        }
    }
    rejects([]{(void)fsk::symbol_tick(0,1);},"Zero FSK sample rate accepted");
    rejects([]{(void)fsk::symbol_tick(192000,std::numeric_limits<std::uint64_t>::max());},
        "FSK sample-count overflow accepted");
    const fsk::Schedule::Position on{fsk::Schedule::Kind::data,0,0,false,false};
    rejects([&]{(void)fsk::amplitude_envelope(on,0,7680,0);},"Zero envelope sample rate accepted");
    rejects([&]{(void)fsk::amplitude_envelope(on,7680,7680,48000);},"Past-symbol envelope sample accepted");
    std::cout<<"Fast FSK schedule arithmetic and label contracts passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
