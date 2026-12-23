#include "datapump/legacy/bpl.hpp"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>
#include <complex>
#include <deque>
#include <optional>
#include <chrono>
#include <cstdio>

namespace datapump::legacy {
// ITU-R M.589-3, Annex 2, Table 4. Index is the transmitted 7-bit value.
namespace bpl_detail {
constexpr std::array<std::string_view,128> patterns{
    "--00++","--0+0+","--0++0","--+00+","--+0+0","--++00","-0-0++","-0-+0+",
    "-0-++0","-00-++","-00+-+","-00++-","-0+-0+","-0+-+0","-0+0-+","-0+0+-",
    "-0++-0","-0++0-","-+-00+","-+-0+0","-+-+00","-+0-0+","-+0-+0","-+00-+",
    "-+00+-","-+0+-0","-+0+0-","-++-00","-++0-0","-++00-","0--0++","0--+0+",
    "0--++0","0-0-++","0-0+-+","0-0++-","0-+-0+","0-+-+0","0-+0-+","0-+0+-",
    "0-++-0","0-++0-","00--++","00-+-+","00-++-","00+--+","00+-+-","00++--",
    "0+--0+","0+--+0","0+-0-+","0+-0+-","0+-+-0","0+-+0-","0+0--+","0+0-+-",
    "0+0+--","0++--0","0++-0-","0++0--","+--00+","+--0+0","+--+00","+-0-0+",
    "+-0-+0","+-00-+","+-00+-","+-0+-0","+-0+0-","+-+-00","+-+0-0","+-+00-",
    "+0--0+","+0--+0","+0-0-+","+0-0+-","+0-+-0","+0-+0-","+00--+","+00-+-",
    "+00+--","+0+--0","+0+-0-","+0+0--","++--00","++-0-0","++-00-","++0--0",
    "++0-0-","++00--","-0000+","-000+0","-00+00","-0+000","-+0000","0-000+",
    "0-00+0","0-0+00","0-+000","00-00+","00-0+0","00-+00","000-0+","000-+0",
    "0000-+","0000+-","000+-0","000+0-","00+-00","00+0-0","00+00-","0+-000",
    "0+0-00","0+00-0","0+000-","+-0000","+0-000","+00-00","+000-0","+-+-+-",
    "-+-+-+","+-+--+","-+-++-","+--+-+","-++-+-","+--++-","-++--+","+0000-"
};
// The ITU symbol alphabet is not a lexicographic enumeration of balanced
// patterns. Reject unused patterns and the all-prompt no-data pattern.
int symbol(const std::array<int,6>& shifts) {
    std::array<char,6> key{};
    for (unsigned i=0;i<6;++i) key[i]=shifts[i]<0?'-':shifts[i]>0?'+':'0';
    for (unsigned i=0;i<patterns.size();++i)
        if (std::equal(key.begin(),key.end(),patterns[i].begin())) return int(i);
    return -1;
}
// Binary values in M.589-3 §3.1 are exponents of alpha, with 127
// representing the zero field element. The first transmitted symbol is x^0.
unsigned field(unsigned value) {
    if(value==127) return 0;
    unsigned v=1;
    for(unsigned i=0;i<value;++i) {
        v<<=1;
        if(v&128) v^=0x89; // x^7 + x^3 + 1
    }
    return v;
}
unsigned multiply(unsigned a,unsigned b) {
    unsigned result=0;
    while(b) {
        if(b&1) result^=a;
        b>>=1; a<<=1;
        if(a&128) a^=0x89;
    }
    return result;
}
bool valid_frame(const std::array<int,30>& symbols) {
    for(int v:symbols) if(v<0 || v>127) return false;
    for(unsigned root=1;root<=20;++root) {
        unsigned sum=0, x=field(root);
        for(int i=29;i>=0;--i) sum=multiply(sum,x)^field(unsigned(symbols[i]));
        if(sum) return false;
    }
    return true;
}
bool valid_crc(const std::array<int,30>& symbols) {
    unsigned remainder=0;
    auto add=[&](int bit) {
        const unsigned value=(unsigned(symbols[20+bit/7])>>(bit%7))&1;
        remainder=(remainder<<1)|value;
        if(remainder&0x4000) remainder^=0x60b1;
    };
    // Information polynomial is multiplied by x^14 before appending
    // the transmitted CRC remainder.
    for(int bit=55;bit>=0;--bit) add(bit);
    for(int bit=69;bit>=56;--bit) add(bit);
    return remainder==0;
}
// TF.2487-0 tables 18 and 19. Bit 1 is the low bit of the first
// information symbol, following M.589-3 table 11. The broadcast time
// is a candidate only; frame-to-second alignment is not established here.
std::optional<BplObservation> timing(const std::array<int,30>& symbols) {
    auto bits=[&](int first,int count) {
        unsigned value=0;
        for(int j=0;j<count;++j) {
            int bit=first-1+j;
            value|=((unsigned(symbols[20+bit/7])>>(bit%7))&1u)<<j;
        }
        return value;
    };
    if(bits(1,4)!=4) return {};
    unsigned subtype=bits(5,2), status=bits(7,2);
    unsigned hour=bits(9,5), minute=bits(14,6), second=bits(20,6);
    if(hour>23 || minute>59 || second>60) return {};
    BplObservation result;
    result.hour=hour; result.minute=minute; result.second=second; result.status=status;
    if(subtype==1) {
        unsigned year=2000+bits(26,6), month=bits(32,4), day=bits(36,5);
        using namespace std::chrono;
        if(!year_month_day{std::chrono::year{int(year)},std::chrono::month{month},std::chrono::day{day}}.ok()) return {};
        unsigned deviation=bits(48,9);
        result.kind=BplObservation::Kind::type_i;
        result.year=year; result.month=month; result.day=day;
        result.tai_utc=bits(41,7);
        result.deviation=(deviation&256)?-int(deviation&255):int(deviation);
    } else if(subtype==2) {
        unsigned ms=bits(26,10), us=bits(36,10), ns10=bits(46,7);
        if(ms>999 || us>999 || ns10>99) return {};
        result.kind=BplObservation::Kind::type_ii;
        result.millisecond=ms; result.microsecond=us; result.ten_nanoseconds=ns10;
        result.logo=bits(53,4);
    } else return {};
    return result;
}
}
std::string bpl_description(const BplObservation& value,bool compact) {
    using Kind=BplObservation::Kind;
    char out[180]{};
    switch(value.kind) {
    case Kind::group:
        return compact?"60 ms pulse groups · station unverified":
            "100 kHz Loran/Eurofix 60 ms group candidate; UTC and station unverified";
    case Kind::type_i:
        std::snprintf(out,sizeof(out),"BPL type I candidate %04u-%02u-%02u %02u:%02u:%02u",
            unsigned(value.year),unsigned(value.month),unsigned(value.day),
            unsigned(value.hour),unsigned(value.minute),unsigned(value.second));
        break;
    case Kind::type_ii:
        std::snprintf(out,sizeof(out),"BPL type II candidate %02u:%02u:%02u.%03u%03u%02u",
            unsigned(value.hour),unsigned(value.minute),unsigned(value.second),
            unsigned(value.millisecond),unsigned(value.microsecond),unsigned(value.ten_nanoseconds));
        break;
    default:return {};
    }
    std::string description(out);
    if(!compact) {
        if(value.kind==Kind::type_i)
            std::snprintf(out,sizeof(out)," status %u TAI-UTC %u s deviation %d × 10 ns; timing unverified",
                unsigned(value.status),unsigned(value.tai_utc),int(value.deviation));
        else
            std::snprintf(out,sizeof(out)," status %u station logo %u; timing unverified",
                unsigned(value.status),unsigned(value.logo));
        description+=out;
    }
    return description;
}
struct BplDecoder::Impl {
    static constexpr int period=480; // 60 ms at 8 kHz
    Callback announce;
    std::array<double,period> fold{};
    std::array<double,period> current{};
    std::array<std::array<double,period>,8> frames{};
    std::array<std::array<std::complex<double>,period>,8> phases{};
    std::array<std::complex<double>,period> current_phase{};
    std::deque<int> symbols;
    std::array<std::complex<double>,period> pending{};
    int pending_time=-1;
    std::uint64_t batches=0, last_group_report=0;
    std::array<double,8> history{};
    int pos=0, hp=0, groups=0;
    double ci=0,cq=0;
    explicit Impl(Callback cb):announce(std::move(cb)) {}
    void sample(float x) {
        // Sliding one-cycle quadrature detector suppresses the 2 kHz term.
        const int phase=pos%8;
        constexpr double k=0.7071067811865476;
        constexpr std::array<double,8> c{1,k,0,-k,-1,-k,0,k};
        constexpr std::array<double,8> s{0,k,1,k,0,-k,-1,-k};
        const double delta=double(x)-history[hp];
        history[hp]=x; hp=(hp+1)%8;
        ci+=delta*c[phase]; cq+=delta*s[phase];
        current[pos]=ci*ci+cq*cq;
        current_phase[pos]={ci,cq};
        fold[pos]+=current[pos];
        if(++pos!=period)return;
        pos=0;
        frames[groups]=current;
        phases[groups]=current_phase;
        if(++groups<8)return;
        groups=0;
        // Pulse centers occur at 0..7 ms and 9 ms; 8 ms is absent.
        // Compare with the missing pulse and inter-group quiet interval.
        constexpr std::array<int,9> pulses{0,1,2,3,4,5,6,7,9};
        double total=0;
        for(double v:fold)total+=v;
        double best=0;
        int best_time=0;
        if(total>1e-12) for(int t=0;t<period;++t) {
            auto energy=[&](int offset) {
                return (fold[(t+offset+period)%period]+fold[(t+offset+1+period)%period]+fold[(t+offset+2+period)%period])/3;
            };
            double signal=0;
            for(int p:pulses)signal+=energy(8*p);
            signal/=9;
            int supported=0;
            for(int p:pulses) if(energy(8*p)>signal*0.42)++supported;
            const double gap=energy(64);
            const double quiet=(energy(96)+energy(160)+energy(240)+energy(320))/4;
            int persistent=0;
            for(const auto& frame:frames) {
                double e=0;
                for(int p:pulses) e+=frame[(t+8*p+1)%period];
                if(e>signal*9*0.35/8) ++persistent;
            }
            if(persistent>=6 && supported>=8 && gap<signal*0.65 && quiet<signal*0.45)
            {
                const double score=(signal-std::max(gap,quiet))/(total/period);
                if(score>best) {best=score;best_time=t;}
            }
        }
        ++batches;
        if(best>1.7 && announce && (!last_group_report || batches-last_group_report>=63)) {
            announce(1000.,BplObservation{});
            last_group_report=batches; // 63 batches × 480 ms is at least 30 seconds.
        }
        // Squaring removes the 180-degree Loran phase code. The first
        // unmodulated pulse is the reference for the six position shifts.
        auto consume=[&](const std::array<std::complex<double>,8>& z) {
            auto squared=[](std::complex<double> v){return v*v;};
            const auto ref=squared(z[0]);
            if(std::abs(ref)<1e-12) {symbols.clear();return;}
            std::array<int,6> shifts{};
            for(int p=2;p<8;++p) {
                if(std::abs(z[p])<1e-6) {symbols.clear();return;}
                // Positive delay increases the +sin mixer phase.
                const double angle=std::arg(squared(z[p])*std::conj(ref))/2;
                constexpr double step=std::numbers::pi/5;
                const int shift=angle>step/2 ? 1 : angle< -step/2 ? -1 : 0;
                if(std::abs(angle-shift*step)>step*0.35) {symbols.clear();return;}
                shifts[p-2]=shift;
            }
            const int value=bpl_detail::symbol(shifts);
            if(value<0) {symbols.clear();return;}
            symbols.push_back(value);
            if(symbols.size()>30) symbols.pop_front();
            if(symbols.size()==30) {
                std::array<int,30> frame{};
                std::copy(symbols.begin(),symbols.end(),frame.begin());
                if(bpl_detail::valid_frame(frame) && bpl_detail::valid_crc(frame)) {
                    const auto report=bpl_detail::timing(frame);
                    if(announce && report) announce(1000.,*report);
                    symbols.clear();
                }
            }
        };
        if(best<=1.7) {symbols.clear();pending_time=-1;}
        else {
            // Complete the previous batch's last group before the new ones.
            const int phase_time=(best_time+1)%period;
            if(pending_time>=0 && std::abs(pending_time-phase_time)<=2) {
                std::array<std::complex<double>,8> z{};
                for(int p=0;p<8;++p) {
                    int i=pending_time+8*p;
                    z[p]=i<period ? pending[i] : phases[0][i-period];
                }
                consume(z);
            } else if(pending_time>=0) symbols.clear();
            pending_time=-1;
            for(int f=0;f<8;++f) {
                if(f==7 && phase_time+56>=period) {
                    pending=phases[f]; pending_time=phase_time; break;
                }
                std::array<std::complex<double>,8> z{};
                for(int p=0;p<8;++p) {
                    int i=phase_time+8*p;
                    z[p]=phases[f+i/period][i%period];
                }
                consume(z);
            }
        }
        fold.fill(0);
    }
};
BplDecoder::BplDecoder(Callback cb):impl_(std::make_unique<Impl>(std::move(cb))) {}
BplDecoder::~BplDecoder()=default;
void BplDecoder::push(std::span<const float> pcm){for(float x:pcm)impl_->sample(x);}
}
