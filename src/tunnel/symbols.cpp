#include "datapump/tunnel/symbols.hpp"
#include "page_modulation.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace datapump::tunnel {
namespace {
constexpr double tau=2.*std::numbers::pi;
constexpr bool admissible(unsigned c) {
    if(c<33||c>126||std::popcount(c)%2)return false;
    unsigned ones=0;
    for(unsigned bit=0;bit<8;++bit) {
        if((c>>bit)&1u) {if(++ones==5)return false;}
        else ones=0;
    }
    return true;
}
constexpr auto alphabet=[] {
    std::array<std::uint8_t,32> result{};
    unsigned n=0;
    for(unsigned c=33;c<127&&n<result.size();++c)
        if(admissible(c))result[n++]=static_cast<std::uint8_t>(c);
    return result;
}();
constexpr auto sync=[] {
    std::array<std::uint8_t,sync_length(100)> result{'{','{','D'};
    constexpr std::array<unsigned,45> sequence{17,3,28,9,0,21,14,30,6,25,1,19,11,
        5,25,28,16,12,29,15,7,19,11,10,20,23,24,31,18,4,27,9,3,26,14,1,21,6,0,8,13,17,30,22,2};
    for(unsigned i=0;i<sequence.size();++i)result[i+3]=alphabet[sequence[i]];
    return result;
}();
static_assert([]{for(auto c:sync)if(!admissible(c))return false;return true;}());

template<class Callback> void samples(std::span<const std::uint8_t> payload,bool initial_mark,Callback add) {
    bool mark=initial_mark;
    double phase=0.;
    for(const auto character:payload) {
        if(!admissible(character))throw std::invalid_argument("Tunnel payload character outside fixed alphabet geometry");
        for(unsigned bit=0;bit<8;++bit) {
            if(!((character>>bit)&1u))mark=!mark;
            const double step=tau*(mark?1200.:2200.)/sample_rate;
            for(unsigned n=0;n<samples_per_bit;++n) {
                add(std::complex<float>{static_cast<float>(std::cos(phase)),static_cast<float>(std::sin(phase))});
                phase+=step;
            }
            phase=std::remainder(phase,tau);
        }
    }
}
}

std::size_t stripe_bytes(unsigned divider,bool page) {
    if(page) switch(divider) {
    case 1:return 80; case 2:case 3:return 40; case 5:return 20;
    case 10:return 10; case 25:return 8; case 50:return 4; case 100:return 2;
    default:throw std::invalid_argument("Unsupported Tunnel rate divider");
    }
    switch(divider) {
    case 1:return 150;
    case 2:return 60;
    case 3:return 40;
    case 5:return 24;
    case 10:return 12;
    case 25:return 8;
    case 50:return 4;
    case 100:return 1;
    default:throw std::invalid_argument("Unsupported Tunnel rate divider");
    }
}
std::size_t data_characters(unsigned divider,bool page) {
    const auto width=stripe_bytes(divider,page);
    if(coded_page(divider,page))return maximum_payload_bytes-payload_header_characters(divider,true);
    return divider>=5?8*width:(8*width+4)/5;
}
unsigned data_repetitions(unsigned divider,bool page) {
    (void)stripe_bytes(divider,page);
    if(coded_page(divider,page))return 1;
    // At 100x trade five repeated rows for a second half of the identity
    // code. Fifteen rows still put 120 native symbols behind each data bit.
    if(divider==100)return 15;
    if(divider==25)return 3;
    if(divider==50)return 6;
    return divider>=5?divider/5:divider;
}
std::size_t payload_bytes(unsigned divider,bool page) {
    const auto bytes=payload_header_characters(divider,page)+data_characters(divider,page)*data_repetitions(divider,page);
    if(bytes>maximum_payload_bytes)throw std::length_error("Tunnel payload exceeds public geometry");
    return bytes;
}
std::span<const std::uint8_t,32> payload_alphabet(){return alphabet;}
std::span<const std::uint8_t,2> binary_alphabet(){
    // Both bytes return NRZI to its incoming state and avoid bit stuffing.
    // They produce opposite-tone holds of five native symbol intervals.
    static constexpr std::array<std::uint8_t,2> binary{'<','{'};
    return binary;
}
std::span<const std::uint8_t> payload_sync(unsigned divider,bool page) {
    if(!page)return std::span(sync).first(sync_length(divider,page));
    // Reorder the established safe-symbol sequence while preserving its
    // three-character introducer. Page frames therefore have a distinct
    // acquisition signature without adding symbols or stuffing risk.
    static constexpr auto page_sync=[] {
        auto result=sync;
        std::reverse(result.begin()+3,result.end());
        return result;
    }();
    // Distinguish the two Auto rates even when only the pilot survives.
    static constexpr auto repair_sync=[] {
        auto result=page_sync;
        for(unsigned i=0;i<45;++i)result[3+i]=page_sync[3+(17*i+8)%45];
        return result;
    }();
    static constexpr auto slow_sync=[] {
        std::array<std::uint8_t,sync_length(100,true)> result{};
        std::copy(page_sync.begin(),page_sync.end(),result.begin());
        for(unsigned i=page_sync.size();i<result.size();++i)result[i]=alphabet[(13*i+7)%32];
        return result;
    }();
    if(divider==100)return slow_sync;
    return std::span(divider==50?repair_sync:page_sync).first(sync_length(divider,true));
}
std::array<std::uint8_t,identity_length(100)> ordinal_symbols(unsigned ordinal,unsigned record_slot,unsigned page_divider) {
    if(ordinal>maximum_ordinal||record_slot>3)throw std::invalid_argument("Tunnel stripe identity outside public bounds");
    // A fixed public code, unrelated to encryption. The complete bounded
    // family is scored by the receiver instead of interpreting received fields.
    // Distinct identities as well as pilots for the two simultaneous
    // Auto page banks. A shifted bulk pilot can otherwise align with the
    // real page identity and admit a false stripe in the bulk decoder.
    const auto bank=page_divider==100?5u:page_divider==50?4u:record_slot;
    std::uint32_t state=(ordinal+1+600*bank)*0x9e3779b9u^0x6d2b79f5u;
    std::array<std::uint8_t,identity_length(100)> result{};
    for(unsigned i=0;i<result.size();++i) {
        state^=state<<13;state^=state>>17;state^=state<<5;
        result[i]=alphabet[(state>>12)&31u];
    }
    return result;
}
std::vector<std::uint8_t> encode_payload(unsigned divider,unsigned ordinal,
        std::span<const std::uint8_t> data,unsigned record_slot,bool half_shift,bool page) {
    const auto width=stripe_bytes(divider,page);
    const unsigned extent=identity_extent(divider,page);
    if(data.size()!=width||ordinal>=extent/width||(half_shift&&divider!=5)||(page&&record_slot!=0))
        throw std::invalid_argument("Tunnel stripe does not match fixed record geometry");
    std::vector<std::uint8_t> result;
    result.reserve(payload_bytes(divider,page));
    const auto training=payload_sync(divider,page);
    result.insert(result.end(),training.begin(),training.end());
    const auto identity=ordinal_symbols(ordinal+(half_shift?extent/width:0),record_slot,page?divider:0);
    result.insert(result.end(),identity.begin(),identity.begin()+identity_length(divider,page));
    if(coded_page(divider,page)) {
        // The two long-hold characters differ by pi in terminal phase.
        // Send the difference between consecutive desired phase signs.
        const auto binary=binary_alphabet();
        unsigned previous=0;
        const auto count=data_characters(divider,page);
        for(unsigned i=0;i<count;++i) {
            const auto next=page_modulation::sign(data,i);
            result.push_back(binary[previous^next]);
            previous=next;
        }
        return result;
    }
    std::vector<std::uint8_t> packed;
    if(divider>=5) {
        const auto binary=binary_alphabet();
        for(std::size_t i=0;i<data.size();++i) {
            const auto byte=data[(i+(half_shift?width/2:0))%width];
            for(unsigned bit=0;bit<8;++bit)packed.push_back(binary[(byte>>bit)&1u]);
        }
    } else {
        unsigned bits=0,word=0;
        for(const auto byte:data)for(unsigned i=0;i<8;++i) {
            word|=((byte>>i)&1u)<<bits;
            if(++bits==5) {packed.push_back(alphabet[word]);word=bits=0;}
        }
        if(bits)packed.push_back(alphabet[word]);
    }
    for(unsigned repeat=0;repeat<data_repetitions(divider,page);++repeat)
        result.insert(result.end(),packed.begin(),packed.end());
    return result;
}
std::array<std::complex<float>,samples_per_character> character_baseband(std::uint8_t c,bool mark) {
    std::array<std::complex<float>,samples_per_character> result{};
    unsigned count=0;
    samples(std::span(&c,1),mark,[&](auto x){result[count++]=x;});
    return result;
}
std::array<float,samples_per_character> character_audio(std::uint8_t c,bool mark) {
    const auto source=character_baseband(c,mark);
    std::array<float,samples_per_character> result{};
    for(unsigned i=0;i<source.size();++i)result[i]=source[i].real();
    return result;
}
std::vector<float> synthesize_payload(std::span<const std::uint8_t> payload,bool mark,float amplitude) {
    if(payload.empty()||payload.size()>maximum_payload_bytes||!(amplitude>0&&amplitude<=1))
        throw std::invalid_argument("Tunnel payload waveform outside fixed bounds");
    std::vector<float> result;
    result.reserve(payload.size()*samples_per_character);
    samples(payload,mark,[&](auto x){result.push_back(x.real()*amplitude);});
    return result;
}
} // namespace datapump::tunnel
