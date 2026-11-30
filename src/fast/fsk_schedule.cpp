#include "fsk_schedule.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace datapump::fast::fsk {
namespace {
unsigned checked_bits(const Profile& p) {
    validate(p);
    if(p.modulation!=ModulationFamily::fsk)
        throw Error("Fast FSK schedule requires an FSK profile");
    return modulation_bits_per_symbol(p);
}
std::size_t checked_product(std::size_t a,std::size_t b) {
    if(b&&a>std::numeric_limits<std::size_t>::max()/b)
        throw Error("Fast FSK symbol count overflow");
    return a*b;
}
}

std::uint64_t symbol_tick(std::uint32_t sample_rate,std::uint64_t symbol) {
    if(!sample_rate)throw Error("Fast FSK sample rate is zero");
    const auto numerator=symbol_period_numerator*sample_rate;
    const auto whole=symbol/symbol_period_denominator;
    const auto remainder=((symbol%symbol_period_denominator)*numerator+
        symbol_period_denominator-1)/symbol_period_denominator;
    const auto maximum=std::numeric_limits<std::uint64_t>::max();
    if(whole>(maximum-remainder)/numerator)
        throw Error("Fast FSK sample count overflow");
    return whole*numerator+remainder;
}
unsigned tone_to_label(unsigned tone) noexcept {return tone^(tone>>1);}
unsigned label_to_tone(unsigned label) noexcept {
    unsigned tone=0;
    for(;label;label>>=1)tone^=label;
    return tone;
}

Schedule::Schedule(const Profile& p):
    bits_per_symbol(checked_bits(p)),
    data_symbols((physical_interval_bits+bits_per_symbol-1)/bits_per_symbol),
    groups_per_interval((data_symbols+data_per_group-1)/data_per_group),
    tones_(p.fsk_tones),carrier_hz_(p.carrier_hz),spacing_hz_(p.fsk_spacing_hz) {}

std::size_t Schedule::interval_symbols() const noexcept {
    return data_symbols+groups_per_interval*(group_off_symbols+sync_on_symbols);
}
std::size_t Schedule::total_interval_symbols(std::size_t count) const {
    return checked_product(count,interval_symbols());
}
std::size_t Schedule::total_symbols(std::size_t intervals) const {
    if(!intervals)return 0;
    const auto body=total_interval_symbols(intervals);
    const auto startup_symbols=settling_symbols+preamble_symbols();
    if(body>std::numeric_limits<std::size_t>::max()-startup_symbols)
        throw Error("Fast FSK preamble length overflow");
    return body+startup_symbols;
}
std::size_t Schedule::group_start(std::size_t group) const {
    if(group>=groups_per_interval)throw Error("Fast FSK group index is out of range");
    return group*maximum_group_symbols;
}
std::size_t Schedule::group_symbols(std::size_t group) const {
    (void)group_start(group);
    return group_off_symbols+sync_on_symbols+
        std::min(data_per_group,data_symbols-group*data_per_group);
}
Schedule::Position Schedule::position(std::size_t interval_ordinal,std::size_t symbol_within) const {
    // Ordinals select codec state, not a different public physical schedule.
    (void)interval_ordinal;
    if(symbol_within>=interval_symbols())throw Error("Fast FSK interval symbol is out of range");
    constexpr auto full_group=maximum_group_symbols;
    const auto group=symbol_within/full_group;
    const auto within=symbol_within%full_group;
    if(within<group_off_symbols)return {Kind::off,0,0,false,false};
    if(within<group_off_symbols+sync_on_symbols) {
        const auto index=within-group_off_symbols;
        return {Kind::sync,index,static_cast<unsigned>(sync_pattern[index])*tones_/256,
            index==0,false};
    }
    const auto data_index=group*data_per_group+within-group_off_symbols-sync_on_symbols;
    return {Kind::data,data_index,0,false,within+1==group_symbols(group)};
}
Schedule::Position Schedule::preamble_position(std::size_t symbol_within) const {
    if(symbol_within>=preamble_symbols())throw Error("Fast FSK preamble symbol is out of range");
    if(symbol_within<leading_off_symbols)return {Kind::off,0,0,false,false};
    const auto index=symbol_within-leading_off_symbols;
    return {Kind::preamble,index,static_cast<unsigned>(preamble_pattern[index])*tones_/256,
        index==0,index+1==preamble_on_symbols};
}
Schedule::Position Schedule::settling_position(std::size_t symbol_within) const {
    if(symbol_within>=settling_symbols)throw Error("Fast FSK settling symbol is out of range");
    return {Kind::settling,symbol_within,0,symbol_within==0,
        symbol_within+1==settling_symbols};
}
double Schedule::tone_frequency(unsigned tone) const {
    if(tone>=tones_)throw Error("Fast FSK tone is out of range");
    return carrier_hz_+(static_cast<double>(tone)-(tones_-1)*.5)*spacing_hz_;
}
double amplitude_envelope(const Schedule::Position& position,std::uint64_t offset,
    std::uint64_t symbol_sample_count,std::uint32_t sample_rate) {
    if(!sample_rate||offset>=symbol_sample_count)
        throw Error("Fast FSK envelope sample is outside its symbol geometry");
    double envelope=position.kind==Schedule::Kind::off?0.:1.;
    const auto ramp=sample_rate*ramp_seconds;
    if(envelope&&position.ramp_up&&offset<ramp)
        envelope*=.5-.5*std::cos(std::numbers::pi*static_cast<double>(offset)/ramp);
    const auto remaining=symbol_sample_count-offset;
    if(envelope&&position.ramp_down&&remaining<ramp)
        envelope*=.5-.5*std::cos(std::numbers::pi*static_cast<double>(remaining)/ramp);
    return envelope;
}
std::size_t interval_symbols(const Profile& p,std::size_t) {return Schedule(p).interval_symbols();}
std::size_t preamble_symbols(const Profile& p) {
    return settling_symbols+Schedule(p).preamble_symbols();
}
bool uses_terminal_noise(const Profile& p) noexcept {
    return p.modulation==ModulationFamily::fsk&&(p.channel==Channel::acoustic||p.channel==Channel::acoustic_short)&&
        p.carrier_hz==4000.&&(p.fsk_tones==2||p.fsk_tones==4);
}
std::uint64_t data_transmission_samples(const Profile& p,std::size_t intervals) {
    return symbol_tick(p.sample_rate,Schedule(p).total_symbols(intervals));
}
std::uint64_t transmission_samples(const Profile& p,std::size_t intervals) {
    const auto symbols=static_cast<std::uint64_t>(Schedule(p).total_symbols(intervals));
    if(!symbols||!uses_terminal_noise(p))return symbol_tick(p.sample_rate,symbols);
    if(symbols>std::numeric_limits<std::uint64_t>::max()-terminal_noise_symbol_count)
        throw Error("Fast FSK terminal symbol count overflow");
    return symbol_tick(p.sample_rate,symbols+terminal_noise_symbol_count);
}

} // namespace datapump::fast::fsk
