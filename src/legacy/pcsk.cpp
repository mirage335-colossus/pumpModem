#include "datapump/legacy/pcsk.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <deque>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <utility>

namespace datapump::legacy {
namespace {
using Complex=std::complex<double>;
constexpr unsigned rate=8000,decimation=16,symbol=160;
constexpr double tau=2*std::numbers::pi;
using Packet=std::array<unsigned char,12>;
unsigned multiply(unsigned a,unsigned b) {
    unsigned out=0;
    for(;b;b>>=1) {if(b&1)out^=a;a<<=1;if(a&16)a^=0x13;}
    return out;
}
bool parity(const Packet& bytes) {
    // Cyclic RS(15,9), GF(16), x^4+x+1, roots alpha^1..alpha^6.
    // Thirty-six payload bits, starting at bit 27, precede six parity
    // nibbles. SK1 is outside this code and remains protected by CRC.
    std::array<unsigned,15> word{};
    for(unsigned i=0;i<36;++i) {
        const auto bit=27+i;
        word[i/4]=(word[i/4]<<1)|((bytes[bit/8]>>(7-bit%8))&1);
    }
    for(unsigned i=0;i<6;++i)word[9+i]=(bytes[8+i/2]>>(i%2?0:4))&15;
    unsigned root=1;
    for(unsigned i=1;i<=6;++i) {
        root=multiply(root,2);
        unsigned sum=0,power=1;
        for(const auto x:word) {sum^=multiply(x,power);power=multiply(power,root);}
        if(sum)return false;
    }
    return true;
}
std::optional<std::int64_t> time(const Packet& bytes) {
    if(bytes[0]!=0x55||bytes[1]!=0x55||bytes[2]!=0x60||(bytes[3]&0xe0)!=0xa0)return {};
    unsigned crc=0;
    for(unsigned i=3;i<8;++i) {
        crc^=bytes[i];
        for(unsigned j=0;j<8;++j)crc=(crc&128)?((crc<<1)^7)&255:(crc<<1)&255;
    }
    if(crc!=bytes[11]||!parity(bytes))return {};
    constexpr std::array<unsigned,5> mask{0x0a,0x47,0x55,0x4d,0x2b};
    std::array<unsigned,5> payload{};
    for(unsigned i=0;i<5;++i)payload[i]=bytes[i+3]^mask[i];
    std::uint64_t ticks=0;
    for(unsigned i=3;i<33;++i)ticks=(ticks<<1)|((payload[i/8]>>(7-i%8))&1);
    // PCSK225 transmits UTC seconds excluding leap seconds. TZ is metadata.
    return 946684800000LL+static_cast<std::int64_t>(ticks)*3000;
}
struct Candidate {std::int64_t utc=0;std::uint64_t sample=0;double quality=0;};
}
struct PcskDecoder::Impl {
    Callback callback;
    double carrier;
    Complex oscillator=1,step{},sum{};
    std::array<Complex,64> first{},second{};
    Complex first_sum{},second_sum{};
    unsigned filter_pos=0;
    unsigned block=0;
    std::uint64_t samples=0,pending_at=0;
    std::deque<Complex> history;
    std::optional<Candidate> pending,previous;
    explicit Impl(Callback announce,double hz):callback(std::move(announce)),carrier(hz),step(std::polar(1.,-tau*hz/rate)) {
        if(!std::isfinite(hz)||hz<150||hz>3700)throw std::invalid_argument("PCSK225 beat must be 150–3700 Hz");
    }
    std::optional<Candidate> decode() const {
        if(history.size()<951||samples<15360)return {};
        const auto at=history.size()-951;
        std::array<Complex,16> preamble{};
        for(unsigned i=0;i<16;++i) {
            const auto z=history[at+10*i];const auto amp=std::abs(z);
            if(amp<.005)return {};
            preamble[i]=z/amp;
        }
        Complex slope{};
        for(unsigned i=2;i<14;++i)slope+=preamble[i+2]*std::conj(preamble[i]);
        if(std::abs(slope)<11.8)return {};
        const double principal=std::arg(slope)/2;
        // The alternating preamble measures phase over two symbols, so
        // frequency aliases differ by 25 Hz. Try the physically nearby
        // alternatives and let the full header, CRC and parity disambiguate.
        for(double turn:{0.,-tau/2,tau/2}) {
            const double per_symbol=principal+turn;
            if(std::abs(per_symbol)>tau*20/50)continue;
            if(const auto result=decode_symbols(at,preamble,per_symbol))return result;
        }
        return {};
    }
    std::optional<Candidate> decode_symbols(std::size_t at,const std::array<Complex,16>& preamble,
                                             double per_symbol) const {
        const auto rotation=std::polar(1.,-per_symbol);
        Complex zero{},one{},phase=1;
        for(unsigned i=0;i<16;++i) {
            if(i>=2)(i%2?one:zero)+=preamble[i]*phase;
            phase*=rotation;
        }
        if(std::abs(zero)<6.9||std::abs(one)<6.9)return {};
        zero/=std::abs(zero);one/=std::abs(one);
        const double separation=std::abs(std::arg(one*std::conj(zero)));
        if(separation<.34||separation>1.15)return {};
        Packet bytes{};phase=1;double error=0;
        for(unsigned i=0;i<96;++i) {
            auto value=history[at+10*i];const auto amp=std::abs(value);
            if(amp<.005)return {};
            value=value/amp*phase;phase*=rotation;
            const double d0=std::norm(value-zero),d1=std::norm(value-one);
            const bool bit=d1<d0;
            if(std::min(d0,d1)>.06||std::abs(d0-d1)<.025)return {};
            error+=std::min(d0,d1);
            bytes[i/8]=static_cast<unsigned char>((bytes[i/8]<<1)|bit);
            // Cheap sync/header rejection before inspecting the full frame.
            if(i==15&&(bytes[0]!=0x55||bytes[1]!=0x55))return {};
            if(i==23&&bytes[2]!=0x60)return {};
        }
        const auto utc=time(bytes);if(!utc)return {};
        // Decimated bins are centered eight samples before their endpoint.
        // The maximum alternating-preamble excursion locates the end of
        // its 19 ms phase slew. The specified time marker follows at 500 ms.
        const auto anchor=samples-8-95*symbol-152-63+rate/2;
        return Candidate{*utc,anchor,separation-error/96};
    }
    void finish() {
        if(!pending||samples-pending_at<symbol*2)return;
        const auto current=*pending;pending.reset();
        if(previous&&current.sample<=previous->sample+rate)return;
        if(previous) {
            const auto elapsed=current.utc-previous->utc;
            const auto observed=static_cast<std::int64_t>(current.sample-previous->sample);
            if(elapsed>=3000&&elapsed<=120000&&elapsed%3000==0&&
               std::abs(observed-elapsed*8)<=240+elapsed/1000&&callback)
                callback(carrier,TimeSource::pcsk,current.utc,current.sample);
        }
        previous=current;
    }
    void input(float sample) {
        if(!std::isfinite(sample)) {
            history.clear();pending.reset();previous.reset();sum={};block=0;
            first={};second={};first_sum=second_sum={};filter_pos=0;
            ++samples;oscillator*=step;return;
        }
        const auto mixed=oscillator*static_cast<double>(sample);
        first_sum+=mixed-first[filter_pos];first[filter_pos]=mixed;
        const auto filtered=first_sum/64.;
        second_sum+=filtered-second[filter_pos];second[filter_pos]=filtered;
        filter_pos=(filter_pos+1)%first.size();
        sum+=second_sum/64.;oscillator*=step;++samples;
        if(++block!=decimation)return;
        block=0;oscillator/=std::abs(oscillator);
        history.push_back(sum);sum={};if(history.size()>1024)history.pop_front();
        if(const auto candidate=decode()) {
            if(!pending||pending->utc!=candidate->utc) {
                finish();pending=*candidate;pending_at=samples;
            } else if(candidate->quality>pending->quality)pending=*candidate;
        }
        finish();
    }
};
PcskDecoder::PcskDecoder(Callback announce,double carrier_hz):impl_(std::make_unique<Impl>(std::move(announce),carrier_hz)) {}
PcskDecoder::~PcskDecoder()=default;
void PcskDecoder::push(std::span<const float> pcm) {for(const auto value:pcm)impl_->input(value);}
}
