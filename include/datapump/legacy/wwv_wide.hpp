#pragma once
#include "datapump/legacy/time_admission.hpp"
#include "datapump/legacy/receive_calibration.hpp"
#include "datapump/legacy/time_spectrum.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

namespace datapump::legacy::detail {

// A coarse translation, never station identity or clock authority. Keep it
// fixed until retune or loss of continuity. A jump to another carrier must
// not splice together two independent clocks.
class WwvWide {
    static constexpr unsigned rate=8000,fft_size=8192;
    const int limit_;
    std::array<float,rate> input_{};
    std::array<std::complex<double>,fft_size> spectrum_{};
    unsigned used_=0;
    std::uint64_t skipped_=0;
    std::optional<std::int16_t> shift_;
    std::optional<ReceiveCalibration> translator_;

    std::optional<std::int16_t> acquire() {
        double energy=0;
        for(unsigned i=0;i<rate;++i) {
            const double x=input_[i];
            energy+=x*x;
            spectrum_[i]=x*(.5-.5*std::cos(2*std::numbers::pi*i/rate));
        }
        if(!limit_||!std::isfinite(energy)||energy<1e-12)return {};
        std::fill(spectrum_.begin()+rate,spectrum_.end(),0.);
        time_spectrum(spectrum_);
        const auto power=[&](int k){return std::norm(spectrum_[k]);};
        const auto bin=[](double hz){return int(std::lround(hz*fft_size/rate));};
        const auto floor=[&](int k) {
            std::array<double,48> p{};
            for(int j=0;j<24;++j) {p[j]=power(k-5-j);p[j+24]=power(k+5+j);}
            std::nth_element(p.begin(),p.begin()+24,p.end());
            return std::max(1e-24,p[24]/std::numbers::ln2);
        };
        // A pair symmetric about the beat is stronger evidence than a
        // single dominant tone. Allow one FFT bin for sample rate error,
        // window rounding and keying. No pair is expected below audio DC.
        const auto pair=[&](int k,int hz) {
            const auto d=bin(hz);
            if(k-d<32)return false;
            const auto line=[&](int at) {
                return std::max({power(at-1),power(at),power(at+1)});
            };
            const auto a=line(k-d),b=line(k+d);
            return std::min(a,b)*32>=std::max(a,b)&&
                   a>12*floor(k-d)&&b>12*floor(k+d);
        };
        double best=0,second=0;
        bool supported=false;
        int peak=0;
        for(int k=bin(1000-limit_)-1;k<=bin(1000+limit_)+1;++k) {
            const double p=power(k);
            // A Hann-windowed sinusoid contributes N/8 times its energy
            // at its central bin. Ignore weak leakage and isolated noise.
            if(p<.003*(rate/8)*energy||p<=power(k-1)||p<power(k+1)||p<32*floor(k))continue;
            const bool paired=pair(k,100)||pair(k,440)||pair(k,500)||pair(k,600);
            if(paired&&!supported) {best=second=0;supported=true;}
            if(supported&&!paired)continue;
            if(p>best) {second=best;best=p;peak=k;}
            else second=std::max(second,p);
        }
        if(!peak||best<4*second)return {};
        // The existing fine search can follow any line within 25 Hz.
        // Even a well-identified triplet cannot safely steer it through
        // another resolved line of comparable strength in that interval.
        for(int k=peak-27;k<=peak+27;++k)
            if(std::abs(k-peak)>1&&4*power(k)>=best&&
               power(k)>power(k-1)&&power(k)>=power(k+1))return {};
        // Three-bin Hann interpolation leaves the narrow estimators with
        // a sub-Hz residual, even near a half-bin boundary.
        const double a=std::sqrt(power(peak-1)),b=std::sqrt(best),c=std::sqrt(power(peak+1));
        const double fraction=2*(c-a)/(a+2*b+c);
        const int hz=int(std::lround((peak+fraction)*rate/fft_size))-1000;
        if(std::abs(hz)>limit_)return {};
        return static_cast<std::int16_t>(hz);
    }
public:
    explicit WwvWide(unsigned rf_hz):limit_(wwv_search_limit(rf_hz)) {}
    std::optional<std::int16_t> coarse_hz() const {return shift_;}
    std::uint64_t skipped() const {return skipped_;}
    template<class Sink>
    void push(std::span<const float> pcm,const Sink& sink) {
        while(!shift_) {
            const auto n=std::min<std::size_t>(rate-used_,pcm.size());
            std::copy_n(pcm.begin(),n,input_.begin()+used_);
            used_+=n;
            pcm=pcm.subspan(n);
            if(used_!=rate)return;
            used_=0;
            shift_=acquire();
            if(!shift_) {skipped_+=rate;continue;}
            // Replay the complete successful acquisition interval. Remove
            // the analytic filter's delay exactly once, so output sample 0
            // represents input sample skipped(), even on fragmented reads.
            if(*shift_) {
                translator_.emplace(0.,-*shift_);
                const auto initial=translator_->process(input_);
                sink(std::span<const float>(initial).subspan(translator_->delay()));
            } else sink(std::span<const float>(input_));
        }
        if(pcm.empty())return;
        if(translator_)sink(std::span<const float>(translator_->process(pcm)));
        else sink(pcm);
    }
};
}
