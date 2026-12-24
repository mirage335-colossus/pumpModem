#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

namespace datapump::legacy::detail {

// WWV USB, nominal 1 kHz beat. The difference of the two sideband
// phases cancels common carrier rotation, but not selective fading.
// This detector does not identify a station or produce a time cue.
class WwvSpacing {
    using C=std::complex<double>;
    static constexpr unsigned rate=8000,block=400,bins=24;
    static constexpr double tau=2*std::numbers::pi;
    static constexpr std::array<unsigned,4> tones{100,440,500,600};
    struct Accumulator {
        C phase{};
        double power=0,squared=0,low=0,high=0,energy=0;
        unsigned blocks=0;
        void add(C a,C b,double total) {
            ++blocks;
            phase+=b*std::conj(a);
            const double weight=std::abs(a)*std::abs(b);
            power+=weight;squared+=weight*weight;
            low+=std::norm(a);high+=std::norm(b);energy+=total;
        }
        std::optional<double> angle() const {
            // A short burst surrounded by silence or background noise
            // must not determine the phase of an entire half second.
            if(blocks<5||power*power<2.5*squared||energy<1e-9||std::min(low,high)<.00035*energy||
               std::max(low,high)>32*std::min(low,high)||
               std::abs(phase)<.85*power)return {};
            return std::arg(phase);
        }
    };
    struct Channel {
        Accumulator part;
        std::array<std::optional<double>,bins> angles{};
    };
    std::array<Channel,tones.size()> channels_{};
    std::array<float,block> pcm_{};
    unsigned used_=0,blocks_=0,count_=0;
    bool variable_=false;
    std::optional<int> sample_;
    unsigned error_=0;

    struct Fit {double slope,rms;};
    struct Point {double t,angle;};
    static Fit fit(std::span<const Point> points) {
        double sx=0,sy=0,sxx=0,sxy=0;
        for(auto [x,y]:points) {sx+=x;sy+=y;sxx+=x*x;sxy+=x*y;}
        const double slope=(sxy-sx*sy/points.size())/(sxx-sx*sx/points.size());
        const double intercept=(sy-sx*slope)/points.size();
        double power=0;
        for(auto [x,y]:points) {
            const double e=y-intercept-slope*x;
            power+=e*e;
        }
        return {slope,std::sqrt(power/points.size())};
    }
    void evaluate() {
        variable_=false;sample_.reset();error_=0;
        if(count_<20)return;
        bool varying_code=false,other_tone=false,varying_tone=false;
        for(unsigned j=0;j<tones.size();++j) {
            const auto& a=channels_[j].angles;
            std::array<Point,bins> points{};
            unsigned n=0,mid=0;
            double gap=0;
            for(unsigned i=bins-count_;i<bins;++i)if(a[i]) {
                const double t=.5*i;
                double y=*a[i];
                if(n) {
                    const auto prior=points[n-1];
                    gap=std::max(gap,t-prior.t);
                    y=prior.angle+std::remainder(y-prior.angle,tau);
                }
                points[n++]={t,y};
                if(i<bins-count_/2)++mid;
            }
            // The keyed code can be below threshold for one half of
            // every second. Only its variability is considered here.
            if(!j) {
                if(n*2<count_||mid<5||n-mid<5||(!a.back()&&!a[bins-2]))continue;
            } else if(n*4<count_*3||mid<7||n-mid<7||!a.back())continue;
            if(points[n-1].t-points[0].t<9.||gap>(j?1.:2.))continue;
            const auto all=std::span(points).first(n);
            const auto whole=fit(all),first=fit(all.first(mid)),last=fit(all.subspan(mid));
            const double scale=tau*2*tones[j];
            // Compare disjoint 1 s baselines. Large excursions in both
            // directions cannot be explained by one constant clock error.
            bool up=false,down=false;
            for(unsigned k=0;k+2<n;k+=3) {
                if(points[k+2].t-points[k].t>2.)continue;
                const double d=(points[k+2].angle-points[k].angle)/(points[k+2].t-points[k].t);
                up|=d>scale*50e-6;down|=d< -scale*50e-6;
            }
            const bool variable=up&&down&&whole.rms>.10;
            if(!j) {varying_code=variable;continue;} // keyed 100 Hz has its own estimator
            other_tone=true;
            // A slow swing may not reverse within one second. Require
            // corroboration by the code when using split-window disagreement.
            varying_tone|=variable||(varying_code&&whole.rms>.10&&
                std::abs(first.slope-last.slope)>scale*20e-6);
            if(whole.rms>.08||first.rms>.08||last.rms>.08)continue;
            const double ppb=-1e9*whole.slope/(scale+whole.slope);
            const double allowance=1e9*(std::abs(first.slope-last.slope)+
                2*whole.rms/(points[n-1].t-points[0].t))/scale+1000.;
            if(!std::isfinite(ppb)||std::abs(ppb)>200000||!(allowance<=10000.))continue;
            if(sample_&&std::abs(ppb-*sample_)>10000.) {sample_.reset();error_=0;return;}
            if(!sample_||allowance<error_) {
                sample_=int(std::lround(ppb));error_=unsigned(std::ceil(allowance));
            }
        }
        variable_=!sample_&&(other_tone?varying_tone:varying_code);
    }
    void process() {
        // Hann projections at the eight known sidebands, once per 50 ms.
        static const auto basis=[] {
            std::array<std::array<C,block>,2*tones.size()+1> out{};
            for(unsigned k=0;k<out.size();++k)for(unsigned i=0;i<block;++i) {
                const int f=k==2*tones.size()?1000:1000+(k%2?1:-1)*int(tones[k/2]);
                out[k][i]=std::polar(1.-std::cos(tau*i/block),-tau*f*i/rate);
            }
            return out;
        }();
        double power=0;
        C carrier{};
        for(unsigned i=0;i<block;++i) {
            power+=double(pcm_[i])*pcm_[i];
            carrier+=double(pcm_[i])*basis.back()[i];
        }
        for(unsigned j=0;j<channels_.size();++j) {
            if(power<1e-12||std::norm(carrier)<.003*block*.5*power)continue;
            C a{},b{};
            for(unsigned i=0;i<block;++i) {
                a+=double(pcm_[i])*basis[2*j][i];
                b+=double(pcm_[i])*basis[2*j+1][i];
            }
            channels_[j].part.add(a,b,block*.5*power);
        }
        if(++blocks_!=10)return;
        blocks_=0;
        for(auto& channel:channels_) {
            auto& a=channel.angles;
            std::move(a.begin()+1,a.end(),a.begin());
            a.back()=channel.part.angle();
            channel.part={};
        }
        count_=std::min(count_+1,bins);
        evaluate();
    }
public:
    void push(std::span<const float> pcm) {
        for(float sample:pcm) {
            if(!std::isfinite(sample)) {*this={};continue;}
            pcm_[used_++]=sample;
            if(used_==block) {used_=0;process();}
        }
    }
    bool variable() const {return variable_;}
    std::optional<int> sample_ppb() const {return sample_;}
    unsigned uncertainty_ppb() const {return error_;}
};
}
