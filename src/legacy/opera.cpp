#include "datapump/legacy/opera.hpp"
#include <bit>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace datapump::legacy {
namespace {
constexpr double chip=8.192;
// Half a hop of margin beyond three 128 ms hops covers FFT edge uncertainty
// and a partially observed first window. Reset the phase at every transition.
constexpr double allowance=.448;

// Reflected CRC-16 over the ASCII binary digits, sent high bit first.
// Opera substitutes nonzero octets for zero CRC bytes, then swaps the bytes.
unsigned checksum(std::uint64_t data,unsigned bits) {
    unsigned crc=0;
    while(bits) {
        crc^=0x30u+static_cast<unsigned>((data>>--bits)&1);
        for(int i=0;i<8;++i)crc=(crc>>1)^((crc&1)?0xa001u:0u);
    }
    const auto low=crc&255,high=crc>>8;
    return ((low?low:0x1b)<<8)|(high?high:0x2b);
}

std::string callsign(std::uint64_t message) {
    const auto packed=message>>19;
    if(packed>=37u*36*10*27*27*27||
       ((message>>3)&65535)!=checksum(packed,28)||
       (message&7)!=(checksum(message>>3,44)&7))return {};
    constexpr std::string_view alphabet=" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    auto number=static_cast<unsigned>(packed);
    std::string call(6,' ');
    for(unsigned i=5;i>=3;--i) {call[i]=alphabet[number%27];number/=27;}
    call[2]=static_cast<char>('0'+number%10);number/=10;
    call[1]=alphabet[1+number%36];call[0]=alphabet[number/36];
    while(call.back()==' ')call.pop_back();
    if(call.front()==' ')call.erase(0,1);
    if(call.back()<'A'||call.find(' ')!=std::string::npos)return {};
    return "Opera-32 "+call;
}

std::string decode(const std::bitset<239>& symbols) {
    // Oldest chip in the high position. Two initial marks precede 119
    // complementary pairs, with the final chip of the last pair omitted.
    if(!symbols[238]||!symbols[237]||symbols[236])return {};
    std::uint64_t payload=0;
    unsigned corrections=0;
    for(unsigned group=0;group<17;++group) {
        unsigned word=0;
        for(unsigned row=0;row<7;++row) {
            const auto position=236-2*(row*17+group);
            if(position&&symbols[position]==symbols[position-1])return {};
            word|=static_cast<unsigned>(!symbols[position])<<row;
        }
        // The seven nonzero columns of the order-eight Hadamard matrix
        // give distance four. Permit one reversed pair in the entire frame.
        unsigned best=8,value=0;
        for(unsigned bits=0;bits<8;++bits) {
            unsigned distance=0;
            for(unsigned column=1;column<=7;++column)
                distance+=((word>>(column-1))^static_cast<unsigned>(std::popcount(bits&column)))&1;
            if(distance<best) {best=distance;value=bits;}
        }
        corrections+=best;
        if(corrections>1)return {};
        payload=(payload<<3)|value;
    }
    return callsign(payload^0x70abf3680c8abULL);
}
}

std::string OperaDecoder::observe(double seconds,bool keyed) {
    if(!std::isfinite(seconds)||seconds<0) {started_=false;return {};}
    if(!started_||seconds<previous_||seconds-previous_>.2) {
        started_=true;keyed_=keyed;edge_=seconds;count_=run_=0;
    }
    previous_=seconds;
    if(keyed!=keyed_) {
        const auto length=seconds-edge_;
        if(keyed_&&length>2*chip+allowance) {
            // A continuous carrier can hide the start of the 11 header.
            // At its falling edge the last two full chips were observed
            // high. Discard all other history and require a complete body.
            symbols_.set(0).set(1);count_=2;
        } else if(!run_||std::abs(length-run_*chip)>allowance)count_=0;
        keyed_=keyed;edge_=seconds;run_=0;
    }
    const auto elapsed=seconds-edge_;
    if(run_>=2) {
        if(elapsed>2*chip+allowance)count_=0;
        return {};
    }
    if(elapsed<(run_+1)*chip-allowance)return {};
    ++run_;
    if(!count_&&!keyed_)return {};
    symbols_<<=1;
    symbols_[0]=keyed_;
    if(count_<symbols_.size())++count_;
    if(count_!=symbols_.size())return {};
    auto result=decode(symbols_);
    if(!result.empty())count_=0;
    return result;
}
}
