#include "fsk_schedule.hpp"
#include "fsk_parallel.hpp"
#include "fsk_active_word.hpp"
#include "sync_keystream.hpp"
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

unsigned active_practice_groups(const Profile& p) noexcept {
    const auto bits_per_group=active::tone_bits(p.fsk_tones)*data_per_group;
    const auto nonce_groups=detail::waveform_nonce_bits/bits_per_group;
    const auto base=active_settling_symbols+active_opening_symbols+
        (active_training_groups+nonce_groups)*active_group_symbols;
    const auto extra=with_preamble_reserve(p,base)-base;
    // Every added group provides a fresh addressed pilot to the timing
    // servo. Keep the initial fit and the protected nonce intact.
    return active_training_groups+(extra+active_group_symbols-1)/active_group_symbols;
}

std::array<unsigned,active_opening_symbols> active_opening_word(const detail::WaveformContext& waveform,
        unsigned tones) {
    std::array<unsigned,active_opening_symbols> word{};
    for(std::size_t i=0;i<word.size();++i)
        word[i]=label_to_tone(waveform.label(detail::WaveformDomain::opening,0,active_settling_symbols+i,
            active::tone_bits(tones)));
    return word;
}

std::array<unsigned,active::pilot_word_size> active_pilot_word(const detail::WaveformContext& waveform,
        std::uint64_t group,unsigned tones) {
    std::array<unsigned,active::pilot_word_size> word{};
    for(std::size_t i=0;i<word.size();++i)
        word[i]=label_to_tone(waveform.label(detail::WaveformDomain::timing,group,i,active::tone_bits(tones)));
    return word;
}

std::array<unsigned,active_terminal_tone_symbols> active_terminal_word(const detail::WaveformContext& waveform,
        std::uint64_t closing_group,unsigned tones) {
    std::array<unsigned,active_terminal_tone_symbols> word{};
    for(std::size_t i=0;i<word.size();++i)
        word[i]=label_to_tone(waveform.label(detail::WaveformDomain::terminal,closing_group,i,
            active::tone_bits(tones)));
    return word;
}

unsigned active_training_tone(const detail::WaveformContext& waveform,std::uint64_t slot,unsigned tones) {
    const auto within=slot%active_group_symbols;
    const auto group=slot/active_group_symbols;
    const auto width=active::tone_bits(tones);
    if(within<active::pilot_word_size)
        return label_to_tone(waveform.label(detail::WaveformDomain::timing,group,within,width));
    return label_to_tone(waveform.label(detail::WaveformDomain::opening,0,
        active_settling_symbols+active_opening_symbols+slot,width));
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
    tones_(p.fsk_tones),practice_groups_(active_practice_groups(p)),carrier_hz_(p.carrier_hz),spacing_hz_(p.fsk_spacing_hz) {}

std::size_t Schedule::interval_symbols() const noexcept {
    return data_symbols+groups_per_interval*active::pilot_word_size;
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
    return active_settling_symbols;
}
std::size_t Schedule::startup_symbols() const noexcept {
    return initial_settling_symbols()+preamble_symbols()+(practice_groups_+nonce_groups())*active_group_symbols;
}
std::size_t Schedule::nonce_groups() const noexcept {
    static_assert(detail::waveform_nonce_bits%(2*data_per_group)==0);
    return detail::waveform_nonce_bits/(bits_per_symbol*data_per_group);
}
std::size_t Schedule::group_start(std::size_t group) const {
    if(group>=groups_per_interval)throw Error("Fast FSK group index is out of range");
    return group*active_group_symbols;
}
std::size_t Schedule::group_symbols(std::size_t group) const {
    (void)group_start(group);
    return active::pilot_word_size+std::min(data_per_group,data_symbols-group*data_per_group);
}
Schedule::Position Schedule::position(std::size_t interval_ordinal,std::size_t symbol_within) const {
    // Ordinals select codec state, not a different public physical schedule.
    (void)interval_ordinal;
    if(symbol_within>=interval_symbols())throw Error("Fast FSK interval symbol is out of range");
    const auto known=active::pilot_word_size;
    const auto group=symbol_within/active_group_symbols;
    const auto within=symbol_within%active_group_symbols;
    if(within<known)
        return {Kind::sync,within,0,false,false};
    const auto data_index=group*data_per_group+within-known;
    return {Kind::data,data_index,0,false,false};
}
Schedule::Position Schedule::preamble_position(std::size_t symbol_within) const {
    if(symbol_within>=preamble_symbols())throw Error("Fast FSK preamble symbol is out of range");
    return {Kind::preamble,symbol_within,0,false,false};
}
Schedule::Position Schedule::settling_position(std::size_t symbol_within) const {
    if(symbol_within>=initial_settling_symbols())throw Error("Fast FSK settling symbol is out of range");
    return {Kind::settling,symbol_within,0,symbol_within==0,false};
}
Schedule::Position Schedule::training_position(std::size_t symbol_within) const {
    constexpr auto known=active::pilot_word_size;
    constexpr auto group_size=known+data_per_group;
    if(symbol_within>=(practice_groups_+nonce_groups())*group_size)
        throw Error("Fast active FSK training symbol is out of range");
    const auto slot=symbol_within%group_size;
    if(slot<known)return {Kind::sync,slot,0,false,false};
    const auto group=symbol_within/group_size;
    if(group>=practice_groups_)
        return {Kind::nonce,(group-practice_groups_)*data_per_group+slot-known,0,false,false};
    return {Kind::preamble,slot-known,0,false,false};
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
std::size_t interval_symbols(const Profile& p,std::size_t) {
    return parallel::uses_bank(p)?parallel::Schedule(p).interval_size():Schedule(p).interval_symbols();
}
std::size_t preamble_symbols(const Profile& p) {
    return parallel::uses_bank(p)?parallel::Schedule(p).first_data():Schedule(p).startup_symbols();
}
bool uses_active_training(const Profile& p) noexcept {
    return p.modulation==ModulationFamily::fsk&&active::supported_tone_count(p.fsk_tones);
}
std::uint64_t data_transmission_samples(const Profile& p,std::size_t intervals) {
    if(parallel::uses_bank(p)) {
        if(!intervals)return 0;
        const parallel::Schedule schedule(p);
        const auto overhead=parallel::leading_samples+schedule.first_data()*parallel::cell_samples;
        const auto interval_samples=schedule.interval_size()*parallel::cell_samples;
        if(intervals>(std::numeric_limits<std::uint64_t>::max()-overhead)/interval_samples)
            throw Error("Fast parallel FSK transmission sample count overflow");
        return overhead+static_cast<std::uint64_t>(intervals)*interval_samples;
    }
    return symbol_tick(p.sample_rate,Schedule(p).total_symbols(intervals));
}
std::uint64_t transmission_samples(const Profile& p,std::size_t intervals) {
    if(parallel::uses_bank(p)) {
        const auto data_samples=data_transmission_samples(p,intervals);
        if(!data_samples)return 0;
        const auto terminal=parallel::Schedule(p).marker_size()*parallel::cell_samples;
        if(data_samples>std::numeric_limits<std::uint64_t>::max()-terminal)
            throw Error("Fast parallel FSK transmission sample count overflow");
        return data_samples+terminal;
    }
    const Schedule schedule(p);
    const auto symbols=static_cast<std::uint64_t>(schedule.total_symbols(intervals));
    if(!symbols)return 0;
    const auto terminal=active_terminal_tone_symbols+active::pilot_word_size;
    if(symbols>std::numeric_limits<std::uint64_t>::max()-terminal)
        throw Error("Fast FSK terminal symbol count overflow");
    return symbol_tick(p.sample_rate,symbols+terminal);
}

} // namespace datapump::fast::fsk
