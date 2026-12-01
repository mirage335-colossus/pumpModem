#include "fsk_schedule.hpp"
#include "fsk_active_word.hpp"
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
double symbol_rounding_samples(std::uint32_t sample_rate,std::uint64_t symbol) noexcept {
    const auto fraction=(symbol_period_numerator*sample_rate%symbol_period_denominator)*
        (symbol%symbol_period_denominator)%symbol_period_denominator;
    return static_cast<double>((symbol_period_denominator-fraction)%symbol_period_denominator)/
        symbol_period_denominator;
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
    tones_(p.fsk_tones),carrier_hz_(p.carrier_hz),spacing_hz_(p.fsk_spacing_hz),
    active_training_(uses_active_training(p)) {}

std::size_t Schedule::interval_symbols() const noexcept {
    const auto known=active_training_?active::public_word.size():group_off_symbols+sync_on_symbols;
    return data_symbols+groups_per_interval*known;
}
std::size_t Schedule::total_interval_symbols(std::size_t count) const {
    return checked_product(count,interval_symbols());
}
std::size_t Schedule::total_symbols(std::size_t intervals) const {
    if(!intervals)return 0;
    const auto body=total_interval_symbols(intervals);
    const auto startup=startup_symbols();
    if(body>std::numeric_limits<std::size_t>::max()-startup)
        throw Error("Fast FSK preamble length overflow");
    return body+startup;
}
std::size_t Schedule::initial_settling_symbols() const noexcept {
    return active_training_?active_settling_symbols:settling_symbols;
}
std::size_t Schedule::startup_symbols() const noexcept {
    const auto practice=active_training_?active_training_groups*(active::public_word.size()+data_per_group):0;
    return initial_settling_symbols()+preamble_symbols()+practice;
}
std::size_t Schedule::group_start(std::size_t group) const {
    if(group>=groups_per_interval)throw Error("Fast FSK group index is out of range");
    const auto width=active_training_?active::public_word.size()+data_per_group:maximum_group_symbols;
    return group*width;
}
std::size_t Schedule::group_symbols(std::size_t group) const {
    (void)group_start(group);
    return (active_training_?active::public_word.size():group_off_symbols+sync_on_symbols)+
        std::min(data_per_group,data_symbols-group*data_per_group);
}
Schedule::Position Schedule::position(std::size_t interval_ordinal,std::size_t symbol_within) const {
    // Ordinals select codec state, not a different public physical schedule.
    (void)interval_ordinal;
    if(symbol_within>=interval_symbols())throw Error("Fast FSK interval symbol is out of range");
    const auto known=active_training_?active::public_word.size():group_off_symbols+sync_on_symbols;
    const auto full_group=known+data_per_group;
    const auto group=symbol_within/full_group;
    const auto within=symbol_within%full_group;
    if(active_training_&&within<known)
        return {Kind::sync,within,active::map_public_tone(active::public_word[within],tones_),false,false};
    if(!active_training_&&within<group_off_symbols)return {Kind::off,0,0,false,false};
    if(within<known) {
        const auto index=within-group_off_symbols;
        return {Kind::sync,index,static_cast<unsigned>(sync_pattern[index])*tones_/256,
            index==0,false};
    }
    const auto data_index=group*data_per_group+within-known;
    return {Kind::data,data_index,0,false,!active_training_&&within+1==group_symbols(group)};
}
Schedule::Position Schedule::preamble_position(std::size_t symbol_within) const {
    if(symbol_within>=preamble_symbols())throw Error("Fast FSK preamble symbol is out of range");
    if(active_training_)return {Kind::preamble,
        symbol_within<leading_off_symbols?symbol_within:symbol_within-leading_off_symbols,
        active_opening_tone(symbol_within,tones_),false,false};
    if(symbol_within<leading_off_symbols)return {Kind::off,0,0,false,false};
    const auto index=symbol_within-leading_off_symbols;
    return {Kind::preamble,index,static_cast<unsigned>(preamble_pattern[index])*tones_/256,
        index==0,index+1==preamble_on_symbols};
}
Schedule::Position Schedule::settling_position(std::size_t symbol_within) const {
    if(symbol_within>=initial_settling_symbols())throw Error("Fast FSK settling symbol is out of range");
    return {Kind::settling,symbol_within,0,symbol_within==0,
        !active_training_&&symbol_within+1==settling_symbols};
}
Schedule::Position Schedule::training_position(std::size_t symbol_within) const {
    constexpr auto known=active::public_word.size();
    constexpr auto group_size=known+data_per_group;
    if(!active_training_||symbol_within>=active_training_groups*group_size)
        throw Error("Fast active FSK training symbol is out of range");
    if(symbol_within>=active_startup_tone_first&&symbol_within<active_startup_tone_past) {
        const auto tone=static_cast<unsigned>((symbol_within-active_startup_tone_first)/active_startup_tone_slots)%tones_;
        return {Kind::preamble,symbol_within,tone,false,false};
    }
    const auto slot=symbol_within%group_size;
    if(slot<known)return {Kind::sync,slot,active::map_public_tone(active::public_word[slot],tones_),false,false};
    // Fixed, source-independent transitions and plateaus supply known
    // observations at all positions later occupied by DATA.
    const auto group=symbol_within/group_size;
    const auto tone=(active_training_tones[(slot-known+group/4)%active_training_tones.size()]+group)%4;
    return {Kind::preamble,slot-known,active::map_public_tone(static_cast<unsigned>(tone),tones_),false,false};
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
    return Schedule(p).startup_symbols();
}
bool uses_active_training(const Profile& p) noexcept {
    return p.modulation==ModulationFamily::fsk&&(p.channel==Channel::acoustic||p.channel==Channel::acoustic_short)&&
        p.carrier_hz==active::acoustic_center_hz&&active::supported_tone_count(p.fsk_tones);
}
std::uint64_t data_transmission_samples(const Profile& p,std::size_t intervals) {
    return symbol_tick(p.sample_rate,Schedule(p).total_symbols(intervals));
}
std::uint64_t transmission_samples(const Profile& p,std::size_t intervals) {
    const Schedule schedule(p);
    const auto symbols=static_cast<std::uint64_t>(schedule.total_symbols(intervals));
    if(!symbols||!schedule.active_training())return symbol_tick(p.sample_rate,symbols);
    const auto terminal=active_terminal_symbol_count+active::public_word.size()+
        active_terminal_calibration_symbols(schedule.tones());
    if(symbols>std::numeric_limits<std::uint64_t>::max()-terminal)
        throw Error("Fast FSK terminal symbol count overflow");
    return symbol_tick(p.sample_rate,symbols+terminal);
}

} // namespace datapump::fast::fsk
