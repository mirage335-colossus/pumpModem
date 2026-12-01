#include "fsk_schedule.hpp"
#include "fsk_active_word.hpp"
#include "sync_keystream.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <tuple>
#include <type_traits>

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

using RunOrder=std::array<unsigned,4>;
RunOrder reference_order(unsigned tones,detail::FskReference domain,const RunOrder* excluded=nullptr) {
    const auto& bytes=detail::fsk_reference(domain);
    std::size_t at=0;
    do {
        RunOrder order{0,1,2,3};
        for(auto remaining=tones;remaining>1;--remaining) {
            // Reject the final incomplete residue class for exact uniformity
            // over the finite legal alphabet.
            const auto limit=256U-256U%remaining;
            unsigned choice;
            do {
                if(at==bytes.size())throw Error("Fast FSK reference exhausted its public AES budget");
                choice=bytes[at++];
            } while(choice>=limit);
            std::swap(order[remaining-1],order[choice%remaining]);
        }
        if(!excluded||order!=*excluded)return order;
    } while(at<bytes.size());
    throw Error("Fast FSK cannot distinguish its opening and terminal reference");
}

struct ToneRunReferences {
    RunOrder startup,terminal;
    explicit ToneRunReferences(unsigned tones)
        :startup(reference_order(tones,detail::FskReference::startup)),
         terminal(reference_order(tones,detail::FskReference::terminal,&startup)) {}
};

const ToneRunReferences& tone_runs(unsigned tones) {
    if(tones==2) {
        static const ToneRunReferences binary{2};
        return binary;
    }
    if(tones==4) {
        static const ToneRunReferences quaternary{4};
        return quaternary;
    }
    throw Error("Fast FSK reference requires a supported tone plan");
}
}

unsigned active_startup_tone(unsigned run,unsigned tones) {return tone_runs(tones).startup[run%tones];}
unsigned active_terminal_tone(unsigned run,unsigned tones) {return tone_runs(tones).terminal[run%tones];}

const std::array<unsigned,active_opening_symbols>& active_opening_word(unsigned tones) {
    const auto opening=[](detail::FskReference domain,std::size_t offset,unsigned shift) {
        const auto& bytes=detail::fsk_reference(domain);
        std::array<unsigned,active_opening_symbols> word{};
        for(std::size_t i=0;i<word.size();++i)word[i]=bytes[offset+i]>>shift;
        return word;
    };
    // Both words meet the shifted-distance contract next to the actual
    // AES-selected recurring pilot without changing the acquisition length.
    if(tones==2) {
        static const auto word=opening(detail::FskReference::opening_binary,2,7);
        return word;
    }
    if(tones==4) {
        static const auto word=opening(detail::FskReference::opening_four,288,6);
        return word;
    }
    throw Error("Fast FSK opening requires a supported tone plan");
}

unsigned active_practice_tone(std::size_t group,std::size_t slot,unsigned tones) {
    const auto& bytes=detail::fsk_reference(detail::FskReference::practice);
    static_assert(active_training_groups*data_per_group<=std::tuple_size_v<std::remove_cvref_t<decltype(bytes)>>);
    if(group>=active_training_groups||slot>=data_per_group||!active::supported_tone_count(tones))
        throw Error("Fast FSK practice tone is outside the public schedule");
    return active::map_public_tone(bytes[group*data_per_group+slot]>>6,tones);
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
    tones_(p.fsk_tones),carrier_hz_(p.carrier_hz),spacing_hz_(p.fsk_spacing_hz) {}

std::size_t Schedule::interval_symbols() const noexcept {
    return data_symbols+groups_per_interval*active::public_word.size();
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
    return initial_settling_symbols()+preamble_symbols()+active_training_groups*active_group_symbols;
}
std::size_t Schedule::group_start(std::size_t group) const {
    if(group>=groups_per_interval)throw Error("Fast FSK group index is out of range");
    return group*active_group_symbols;
}
std::size_t Schedule::group_symbols(std::size_t group) const {
    (void)group_start(group);
    return active::public_word.size()+std::min(data_per_group,data_symbols-group*data_per_group);
}
Schedule::Position Schedule::position(std::size_t interval_ordinal,std::size_t symbol_within) const {
    // Ordinals select codec state, not a different public physical schedule.
    (void)interval_ordinal;
    if(symbol_within>=interval_symbols())throw Error("Fast FSK interval symbol is out of range");
    const auto known=active::public_word.size();
    const auto group=symbol_within/active_group_symbols;
    const auto within=symbol_within%active_group_symbols;
    if(within<known)
        return {Kind::sync,within,active::public_word_for(tones_)[within],false,false};
    const auto data_index=group*data_per_group+within-known;
    return {Kind::data,data_index,0,false,false};
}
Schedule::Position Schedule::preamble_position(std::size_t symbol_within) const {
    if(symbol_within>=preamble_symbols())throw Error("Fast FSK preamble symbol is out of range");
    return {Kind::preamble,symbol_within,active_opening_word(tones_)[symbol_within],false,false};
}
Schedule::Position Schedule::settling_position(std::size_t symbol_within) const {
    if(symbol_within>=initial_settling_symbols())throw Error("Fast FSK settling symbol is out of range");
    return {Kind::settling,symbol_within,0,symbol_within==0,false};
}
Schedule::Position Schedule::training_position(std::size_t symbol_within) const {
    constexpr auto known=active::public_word.size();
    constexpr auto group_size=known+data_per_group;
    if(symbol_within>=active_training_groups*group_size)
        throw Error("Fast active FSK training symbol is out of range");
    if(symbol_within>=active_startup_tone_first&&symbol_within<active_startup_tone_past) {
        const auto run=static_cast<unsigned>((symbol_within-active_startup_tone_first)/active_startup_tone_slots);
        const auto tone=active_startup_tone(run,tones_);
        return {Kind::preamble,symbol_within,tone,false,false};
    }
    const auto slot=symbol_within%group_size;
    if(slot<known)return {Kind::sync,slot,active::public_word_for(tones_)[slot],false,false};
    // Source-independent legal tones occupy the practice DATA positions.
    const auto group=symbol_within/group_size;
    return {Kind::preamble,slot-known,active_practice_tone(group,slot-known,tones_),false,false};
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
    return p.modulation==ModulationFamily::fsk&&active::supported_tone_count(p.fsk_tones);
}
std::uint64_t data_transmission_samples(const Profile& p,std::size_t intervals) {
    return symbol_tick(p.sample_rate,Schedule(p).total_symbols(intervals));
}
std::uint64_t transmission_samples(const Profile& p,std::size_t intervals) {
    const Schedule schedule(p);
    const auto symbols=static_cast<std::uint64_t>(schedule.total_symbols(intervals));
    if(!symbols)return 0;
    const auto terminal=active_terminal_tone_symbols+active::public_word.size();
    if(symbols>std::numeric_limits<std::uint64_t>::max()-terminal)
        throw Error("Fast FSK terminal symbol count overflow");
    return symbol_tick(p.sample_rate,symbols+terminal);
}

} // namespace datapump::fast::fsk
