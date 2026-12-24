#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <optional>
#include <span>

namespace datapump::legacy::detail {

// A one-shot spectral screen for a selected time preset. Activity only permits
// the full decoder to continue. It provides no station identity or time.
class TimeActivity {
    using C=std::complex<double>;
    static constexpr unsigned rate=8000, samples=4000, fft_size=4096;
    unsigned nominal_,used_=0;
    bool finite_=true;
    std::array<float,samples> pcm_{};
    std::optional<bool> result_;

    void evaluate() noexcept {
        if(!finite_||(nominal_!=100&&nominal_!=1000)) {result_=false;return;}
        // A Hann window limits leakage from nearby audio tones. Zero padding
        // gives a convenient frequency grid without changing the observation.
        std::array<C,fft_size> a{};
        double mean=0.;
        for(float x:pcm_)mean+=x;
        mean/=samples;
        for(unsigned i=0;i<samples;++i)
            a[i]=(pcm_[i]-mean)*(.5-.5*std::cos(2*std::numbers::pi*i/(samples-1)));
        for(unsigned i=1,j=0;i<fft_size;++i) {
            unsigned bit=fft_size>>1;
            for(;j&bit;bit>>=1)j^=bit;
            j^=bit;
            if(i<j)std::swap(a[i],a[j]);
        }
        for(unsigned len=2;len<=fft_size;len<<=1) {
            const C step=std::polar(1.,-2*std::numbers::pi/len);
            for(unsigned start=0;start<fft_size;start+=len) {
                C rot{1.,0.};
                for(unsigned j=0;j<len/2;++j) {
                    const C u=a[start+j],v=a[start+j+len/2]*rot;
                    a[start+j]=u+v;a[start+j+len/2]=u-v;rot*=step;
                }
            }
        }
        const auto bin=[](double hz) {
            return static_cast<unsigned>(std::llround(hz*fft_size/rate));
        };
        const auto power=[&](unsigned k) {return std::norm(a[k]);};
        // Estimate the local floor outside the acquisition range. A median
        // limits the influence of other narrow tones.
        const auto floor_at=[&](double hz,double guard) {
            std::array<double,64> p{};
            unsigned n=0;
            const unsigned lo=bin(std::max(1.,hz-guard-65.));
            const unsigned hi=bin(hz+guard+65.);
            for(unsigned k=lo;k<=hi&&n<p.size();++k)
                if(std::abs(double(k)*rate/fft_size-hz)>guard+8.)p[n++]=power(k);
            if(!n)return 1e-24;
            auto mid=p.begin()+n/2;
            std::nth_element(p.begin(),mid,p.begin()+n);
            return std::max(*mid/std::numbers::ln2,1e-24);
        };
        const double guard=nominal_==100?4.:27.;
        const auto line=[&](unsigned k,double floor) {
            return power(k)>20.*floor&&
                   power(k)>2.5*std::max(power(k-3),power(k+3));
        };
        const double center_floor=floor_at(nominal_,guard);
        const unsigned lo=bin(nominal_-guard),hi=bin(nominal_+guard);
        for(unsigned k=lo;k<=hi;++k)
            if(line(k,center_floor)) {result_=true;return;}
        if(nominal_==1000) {
            // An SSB recording can retain the two modulation sidebands even
            // when the carrier is weak. Require a common frequency offset.
            const double lower_floor=floor_at(900.,27.);
            const double upper_floor=floor_at(1100.,27.);
            for(unsigned k=bin(873.);k<=bin(927.);++k) {
                const unsigned u=bin(double(k)*rate/fft_size+200.);
                for(unsigned v=u-1;v<=u+1;++v)
                    if(line(k,lower_floor)&&line(v,upper_floor)&&
                       power(k)<16.*power(v)&&power(v)<16.*power(k)) {
                        result_=true;return;
                    }
            }
        }
        result_=false;
    }
public:
    explicit TimeActivity(unsigned nominal_hz) noexcept:nominal_(nominal_hz) {}
    void push(std::span<const float> pcm) noexcept {
        if(result_)return;
        for(float x:pcm) {
            if(!std::isfinite(x)) {finite_=false;x=0.f;}
            pcm_[used_++]=x;
            if(used_==samples) {evaluate();return;}
        }
    }
    std::optional<bool> active() const noexcept {return result_;}
};

} // namespace datapump::legacy::detail
