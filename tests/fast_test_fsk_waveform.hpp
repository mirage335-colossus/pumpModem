#pragma once

#include "fast/fsk_schedule.hpp"
#include "fast/sync_keystream.hpp"

namespace fast_test {

inline datapump::fast::WaveformSettings fsk_waveform_fixture() {
    using namespace datapump::fast;
    WaveformSettings settings;
    settings.epoch=4148210;
    settings.nonce=detail::WireNonce{11,45,66,81,99};
    return settings;
}

inline unsigned expected_fsk_tone(const datapump::fast::fsk::Schedule& schedule,
        const datapump::fast::detail::WaveformContext& opening,
        const datapump::fast::detail::WaveformContext& stream,
        std::span<const std::uint8_t> nonce_bits,std::span<const std::uint8_t> data_bits,
        const datapump::fast::fsk::Schedule::Position& position,std::uint64_t symbol) {
    using namespace datapump::fast;
    using Domain=detail::WaveformDomain;
    using Kind=fsk::Schedule::Kind;
    const unsigned width=schedule.bits_per_symbol;
    const auto practice=fsk::active_settling_symbols+fsk::active_opening_symbols;
    if(symbol<practice)
        return fsk::label_to_tone(opening.label(Domain::opening,0,symbol,width));
    const auto group=(symbol-practice)/fsk::active_group_symbols;
    const auto first_data=(schedule.startup_symbols()-practice)/fsk::active_group_symbols;
    if(position.kind==Kind::sync)
        return fsk::label_to_tone((group<=first_data?opening:stream).label(Domain::timing,group,position.index,width));
    if(position.kind==Kind::preamble)
        return fsk::label_to_tone(opening.label(Domain::opening,0,symbol,width));
    const bool nonce=position.kind==Kind::nonce;
    const auto bits=nonce?nonce_bits:data_bits;
    unsigned label=0;
    for(unsigned i=0;i<width;++i)label=(label<<1)|bits[position.index*width+i];
    const auto& context=nonce?opening:stream;
    return fsk::label_to_tone(label^context.label(nonce?Domain::nonce:Domain::data,0,position.index,width));
}

} // namespace fast_test
