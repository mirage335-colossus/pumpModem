#include "datapump/legacy/wwvb_phase.hpp"
#include "datapump/legacy/wwvb_extended.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <utility>

namespace datapump::legacy {
namespace {
using Complex=std::complex<double>;
constexpr double pi=std::numbers::pi;
constexpr unsigned block=80; // 10 ms, retaining phase through arbitrary push boundaries
constexpr unsigned frame=6000; // blocks
constexpr unsigned stride=5;
constexpr std::array<int,13> sync{0,0,1,1,1,0,1,1,0,1,0,0,0};
// NIST Enhanced WWVB Broadcast Format, section 4.3, time_par[0..4].
constexpr std::array<std::array<int,15>,5> checks{{
    {{23,21,20,17,16,15,14,13,9,8,6,5,4,2,0}},
    {{24,22,21,18,17,16,15,14,10,9,7,6,5,3,1}},
    {{25,23,22,19,18,17,16,15,11,10,8,7,6,4,2}},
    {{24,21,19,18,15,14,13,12,11,7,6,4,3,2,0}},
    {{25,22,20,19,16,15,14,13,12,8,7,5,4,3,1}}
}};
int parity(std::uint32_t word,unsigned which) {
    int p=0;
    for(int bit:checks[which])p^=(word>>bit)&1;
    return p;
}
std::optional<std::int64_t> decode(const std::array<int,60>& bits) {
    // Locations 29 and 39 are unassigned (NIST rev 1.01, section 6).
    if(bits[59])return {};
    std::uint32_t counter=bits[18];
    unsigned pos=20;
    for(unsigned i=0;i<25;++i) {
        while(pos==29||pos==39)++pos;
        counter=(counter<<1)|bits[pos++];
    }
    if(bits[19]!=int(counter&1))return {};
    for(unsigned i=0;i<5;++i)if(parity(counter,i)!=bits[17-i])return {};
    const int dst=(bits[47]<<4)|(bits[48]<<3)|(bits[50]<<2)|(bits[51]<<1)|bits[52];
    // NIST Table 4, in published row order. 00011 is ordinary summer time.
    constexpr std::array<int,12> allowed{8,22,3,21,4,16,13,14,25,26,31,28};
    const auto status=std::find(allowed.begin(),allowed.end(),dst);
    if(status==allowed.end())return {};
    // Century counter is defined from 2000-01-01 through 2099-12-31.
    if(counter>=52596000u)return {};
    const auto utc=946684800000LL+std::int64_t(counter)*60000;
    // A warned month can end with 59 or 61 seconds. Do not let PM
    // project ordinary elapsed time through an exceptional minute.
    if(status>=allowed.begin()+4&&counter%1440==1439) {
        using namespace std::chrono;
        const auto next=floor<days>(sys_time<milliseconds>{milliseconds{utc}})+days{1};
        if(year_month_day{next}.day()==day{1})return {};
    }
    return utc;
}
}
struct WwvbPhaseDecoder::Impl {
    Callback announce;
    std::optional<WwvbExtendedDecoder> extended;
    Complex mixer=1.,step{},sum{};
    unsigned samples=0;
    bool valid=true;
    std::uint64_t blocks=0;
    // Corrected phasors and their amplitude, with enough history for a frame.
    std::array<Complex,frame+128> history{};
    Complex previous{},frequency_vector{};
    bool have_previous=false;
    double frequency=0,phase=0,peak=0;
    struct Candidate {std::int64_t utc=0;std::uint64_t start=0;};
    std::array<Candidate,frame/stride> candidates{};
    std::int64_t last_utc=0;
    std::uint64_t awaiting_until=0;
    double carrier;
    Impl(Callback cb,double hz):announce(std::move(cb)),carrier(hz) {
        if(!std::isfinite(hz)||hz<100||hz>3500)throw std::invalid_argument("WWVB beat outside audio range");
        step=std::polar(1.,-2*pi*hz/8000.);
    }
    void examine(std::uint64_t start) {
        // A phase symbol begins 100 ms after the legacy AM drop. Sample
        // 730-850 ms later, where even the 800 ms AM symbol is at high power.
        if(start<18)return;
        // The PM word starts 100 ms after the AM drop. Confirm that
        // boundary independently: a sync word alone can also decode at
        // other offsets within the same one-second symbols.
        double before=0,after=0;
        for(unsigned s=0;s<60;++s) {
            const auto base=start+s*100;
            for(unsigned k=13;k<=17;++k)before+=std::abs(history[(base-k)%history.size()]);
            for(unsigned k=3;k<=7;++k)after+=std::abs(history[(base-k)%history.size()]);
        }
        const bool am_boundary=before>=1e-8&&after<=.80*before;
        std::array<Complex,60> symbols{};
        for(unsigned s=0;s<60;++s)
            for(unsigned k=73;k<86;++k)
                symbols[s]+=history[(start+s*100+k)%history.size()];
        Complex reference{};
        double energy=0;
        for(unsigned i=0;i<13;++i) {
            reference+=symbols[i]*(sync[i]?-1.:1.);
            energy+=std::abs(symbols[i]);
        }
        if(energy<1e-8||std::abs(reference)<.84*energy)return;
        const auto unit=reference/std::abs(reference);
        unsigned match=0;
        for(unsigned i=0;i<13;++i)match+=(std::real(symbols[i]*std::conj(unit))<0)==bool(sync[i]);
        if(match<12)return;
        if(!am_boundary) {
            // AGC can remove the AM contrast. In that case require the
            // polarity transitions in the sync word to coincide with the
            // proposed symbol boundary. Normalize blocks so a single loud
            // sample cannot dominate this test.
            double edge=0;
            unsigned count=0;
            for(unsigned s=1;s<13;++s)if(sync[s]!=sync[s-1]) {
                const auto at=start+s*100;
                for(unsigned k=3;k<=6;++k) {
                    const auto a=history[(at-k)%history.size()];
                    const auto b=history[(at+k)%history.size()];
                    if(std::abs(a)>1e-10)edge+=(sync[s-1]?-1.:1.)*std::real(a/std::abs(a)*std::conj(unit));
                    if(std::abs(b)>1e-10)edge+=(sync[s]?-1.:1.)*std::real(b/std::abs(b)*std::conj(unit));
                    count+=2;
                }
            }
            if(!count||edge<.40*count)return;
        }
        std::array<int,60> bits{};
        double coherent=0,total=0;
        for(unsigned i=0;i<60;++i) {
            const auto projected=symbols[i]*std::conj(unit);
            bits[i]=std::real(projected)<0;
            coherent+=std::abs(std::real(projected));
            total+=std::abs(projected);
        }
        if(total<1e-8||coherent<.85*total)return;
        auto utc=decode(bits);
        if(!utc)return;
        auto& old=candidates[(start/stride)%candidates.size()];
        if(old.utc&&*utc==old.utc+60000&&start==old.start+frame&&*utc>last_utc) {
            // start is the first PM bit, 100 ms after the UTC minute boundary.
            if(announce)announce(carrier,TimeSource::wwvb_pm,*utc,(start-10)*block);
            last_utc=*utc;
            awaiting_until=0;
        } else if(*utc>last_utc)awaiting_until=blocks+frame+100;
        old={*utc,start};
    }
    void finish_block() {
        Complex raw=2.*sum/double(block);
        sum={};
        if(!valid)raw={};
        valid=true;
        const double amp=std::abs(raw);
        peak=std::max(amp,peak*.9995);
        // Squaring removes BPSK data sign. Adjacent blocks give a
        // frequency estimate unambiguous over +/-25 Hz at 10 ms spacing.
        if(amp>1e-10&&amp>peak*.12) {
            const auto unit=raw/amp;
            const auto squared=unit*unit;
            if(have_previous) {
                auto delta=squared*std::conj(previous);
                frequency_vector=.96*frequency_vector+.04*delta;
                if(std::abs(frequency_vector)>.18)
                    frequency=std::arg(frequency_vector)/(4*pi*.01);
            }
            previous=squared;
            have_previous=true;
        } else have_previous=false;
        Complex corrected=raw*std::polar(1.,-phase);
        phase=std::remainder(phase+2*pi*frequency*.01,2*pi);
        if(amp>peak*.12&&amp>1e-10) {
            // Slow data-independent carrier phase correction.
            auto unit=corrected/amp;
            phase=std::remainder(phase+.01*.5*std::arg(unit*unit),2*pi);
        }
        if(extended)extended->push(corrected);
        history[blocks%history.size()]=corrected;
        ++blocks;
        if(blocks>=frame+10&&blocks%stride==0)examine(blocks-frame);
    }
    void push(std::span<const float> pcm) {
        for(float x:pcm) {
            if(!std::isfinite(x))valid=false;
            else sum+=double(x)*mixer;
            mixer*=step;
            if(++samples==block) {
                // Bound accumulated oscillator roundoff over long captures.
                const double mag=std::abs(mixer);
                if(mag>0)mixer/=mag;
                samples=0;
                finish_block();
            }
        }
    }
};
WwvbPhaseDecoder::WwvbPhaseDecoder(Callback cb,double hz,Partial partial):impl_(std::make_unique<Impl>(std::move(cb),hz)) {
    if(partial)impl_->extended.emplace(std::move(partial));
}
WwvbPhaseDecoder::~WwvbPhaseDecoder()=default;
void WwvbPhaseDecoder::push(std::span<const float> pcm){impl_->push(pcm);}
bool WwvbPhaseDecoder::awaiting_confirmation() const {return impl_->blocks<impl_->awaiting_until;}
}
