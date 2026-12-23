#include "datapump/legacy/dcf_phase.hpp"
#include "datapump/legacy/lf_time.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <deque>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

namespace datapump::legacy {
namespace {
constexpr int rate=8000, second=rate, margin=32;
using Complex=std::complex<double>;
constexpr auto sequence() {
    std::array<int,512> result{};
    unsigned reg=0;
    // Galois representation of the PTB nine-stage sequence, started at zero.
    // See PTB-Mitteilungen 114 (2004), fig. 8 and section 5.1.
    for(auto& chip:result) {
        const unsigned bit=reg&1;
        chip=bit ? -1 : 1;
        reg>>=1;
        if(bit ^ unsigned(!reg))reg^=0x110;
    }
    return result;
}
constexpr auto chips=sequence();
constexpr double chip_samples=double(rate)*120/77500;
constexpr int chip_start=rate/5;
}
struct DcfPhaseDecoder::Impl {
    Callback callback;
    std::vector<float> pcm;
    std::vector<Complex> mixed, prefix;
    std::uint64_t base=0;
    bool locked=false;
    struct Frame {std::int64_t utc=0; std::uint64_t sample=0;};
    std::array<std::optional<Frame>,2> previous{};
    std::deque<int> bits;
    explicit Impl(Callback cb):callback(std::move(cb)) {
        pcm.reserve(3*second); mixed.reserve(3*second); prefix.reserve(3*second+1);
    }
    void prepare() {
        mixed.resize(pcm.size());
        // Four-sample boxcar removes the 2 kHz image at the nominal beat.
        Complex sum{};
        std::array<Complex,4> ring{};
        for(std::size_t i=0;i<pcm.size();++i) {
            const auto osc=std::polar(1.,-2*std::numbers::pi*double(i%8)/8);
            const auto v=double(pcm[i])*osc;
            sum+=v-ring[i%4];ring[i%4]=v;
            mixed[i]=sum*.25;
        }
        // Estimate residual beat frequency from the phase change at 10 ms lag.
        // A 10 ms lag is unambiguous within +/-50 Hz. PRN phase changes average
        // out over the interval; substantial drift or loss of coherence fails
        // the subsequent correlation checks.
        Complex lag{};
        for(std::size_t i=84;i<mixed.size();++i)lag+=mixed[i]*std::conj(mixed[i-80]);
        const double df=std::arg(lag)*rate/(2*std::numbers::pi*80);
        const Complex step=std::polar(1.,-2*std::numbers::pi*df/rate);
        Complex rot{1,0};
        prefix.resize(pcm.size()+1);prefix[0]={};
        for(std::size_t i=0;i<pcm.size();++i) {
            prefix[i+1]=prefix[i]+mixed[i]*rot;
            rot*=step;
        }
    }
    Complex integral(double at) const {
        const auto i=static_cast<std::size_t>(at);
        const double f=at-double(i);
        return prefix[i]+(prefix[i+1]-prefix[i])*f;
    }
    double score(int start) const {
        const double begin=start+chip_start, end=begin+512*chip_samples;
        if(start<4||end+1>=double(prefix.size()-1))return 0;
        const Complex mean=(integral(end)-integral(begin))/(end-begin);
        if(std::norm(mean)<1e-14)return 0;
        Complex corr{};
        double code_sum=0;
        Complex last=integral(begin);
        for(int j=0;j<512;++j) {
            const Complex next=integral(begin+(j+1)*chip_samples);
            corr+=double(chips[j])*(next-last);
            code_sum+=chips[j];
            last=next;
        }
        // Remove the carrier mean before projecting the PRN onto quadrature.
        corr-=mean*(code_sum*chip_samples);
        return std::imag(corr*std::conj(mean))/(std::norm(mean)*512*chip_samples);
    }
    void accept(int bit,std::uint64_t start) {
        bits.push_back(bit);
        if(bits.size()>60)bits.pop_front();
        if(bits.size()!=60)return;
        for(unsigned polarity=0;polarity<2;++polarity) {
            bool marker=true;
            for(unsigned i=0;i<10;++i)if((bits[i]^int(polarity))!=1)marker=false;
            if(!marker||(bits[59]^int(polarity))!=0)continue;
            std::array<int,59> frame{};
            for(unsigned i=0;i<59;++i)frame[i]=bits[i]^int(polarity);
            // PM uses ten ones for its minute identification, including bit 0.
            frame[0]=0;
            auto utc=detail::decode_dcf_time(frame);
            if(!utc)continue;
            const auto edge=start+second;
            auto& prev=previous[polarity];
            if(prev && *utc==prev->utc+60000 && edge>prev->sample &&
               std::abs(double(edge-prev->sample)-60*second)<=80) {
                if(callback)callback(1000,TimeSource::dcf_pm,*utc,edge);
            }
            prev=Frame{*utc,edge};
        }
    }
    void consume(std::size_t n) {
        pcm.erase(pcm.begin(),pcm.begin()+static_cast<std::ptrdiff_t>(n));base+=n;
    }
    void run() {
        while(pcm.size()>=2*second+margin) {
            prepare();
            int best=-1;double strength=0, chosen=0;
            auto try_at=[&](int n) {
                const double s=score(n), a=std::abs(s);
                if(a>strength&&a<0.7) {best=n;strength=a;chosen=s;}
            };
            if(locked) {
                for(int n=margin-12;n<=margin+12;++n)try_at(n);
            } else {
                for(int n=4;n<second;n+=4)try_at(n);
                if(best>=0) {
                    const int coarse=best;
                    for(int n=std::max(4,coarse-4);n<=std::min(second-1,coarse+4);++n)try_at(n);
                }
            }
            if(best<0||strength<0.075) {
                locked=false;bits.clear();previous={};
                consume(second);
                continue;
            }
            locked=true;
            accept(chosen<0?1:0,base+best);
            // Keep a small pre-roll for the next second's clock drift.
            consume(static_cast<std::size_t>(best+second-margin));
        }
    }
    void push(std::span<const float> input) {
        // Bound storage even when the caller supplies a very large buffer.
        while(!input.empty()) {
            const auto n=std::min<std::size_t>(second,input.size());
            pcm.insert(pcm.end(),input.begin(),input.begin()+static_cast<std::ptrdiff_t>(n));
            input=input.subspan(n);run();
        }
    }
};
DcfPhaseDecoder::DcfPhaseDecoder(Callback cb):impl_(std::make_unique<Impl>(std::move(cb))) {}
DcfPhaseDecoder::~DcfPhaseDecoder()=default;
void DcfPhaseDecoder::push(std::span<const float> pcm) {impl_->push(pcm);}
}
