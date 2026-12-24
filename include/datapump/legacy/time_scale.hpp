#pragma once

#include "datapump/legacy/time_carrier.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <optional>
#include <limits>
#include <span>

namespace datapump::legacy::detail {

// Estimates the audio sample scale from WWV's keyed 100 Hz subcarrier.
// USB uses the difference of the two sideband phases, which cancels a common
// receiver beat offset. AM uses the 100 Hz phase directly. Propagation and
// receiver processing can change phase, so this is a diagnostic estimate.
class TimeScale {
    using C=std::complex<double>;
    static constexpr unsigned rate=8000, block=80, bin_blocks=10;
    static constexpr unsigned capacity=600; // 60 seconds of 100 ms bins
    static constexpr double tau=2*std::numbers::pi;
    bool usb_;
    TimeCarrier carrier_{1000};
    std::array<C,block> nominal_{};
    std::array<C,capacity> bins_{};
    std::array<float,block> input_{};
    unsigned sample_=0,block_count_=0,write_=0,count_=0;
    C accumulated_{};
    bool valid_=true,pulses_=false;
    std::optional<int> estimate_;
    std::uint16_t uncertainty_ppb_=0;

    C at(unsigned i) const noexcept {
        return bins_[(write_+capacity-count_+i)%capacity];
    }
    void clear() noexcept {
        block_count_=write_=count_=0;
        accumulated_={};estimate_.reset();uncertainty_ppb_=0;pulses_=false;
    }
    struct Line {double slope=0.,intercept=0.,rms=0.;};
    struct Point {double t,phase,weight;};
    static std::optional<Line> line(std::span<const Point> points) noexcept {
        if(points.size()<15)return {};
        double sw=0.,st=0.,sy=0.,stt=0.,sty=0.;
        for(auto p:points) {
            sw+=p.weight;st+=p.weight*p.t;sy+=p.weight*p.phase;
            stt+=p.weight*p.t*p.t;sty+=p.weight*p.t*p.phase;
        }
        const double den=sw*stt-st*st;
        if(den<=0.)return {};
        Line l;
        l.slope=(sw*sty-st*sy)/den;
        l.intercept=(sy-l.slope*st)/sw;
        double e=0.;
        for(auto p:points) {
            const double r=p.phase-l.intercept-l.slope*p.t;
            e+=p.weight*r*r;
        }
        l.rms=std::sqrt(e/sw);
        return l;
    }
    void update() noexcept {
        estimate_.reset();
        pulses_=false;
        if(count_<120)return;
        // Find a repeating high/low pulse envelope. A steady carrier alone
        // cannot establish a scale. Each candidate compares the expected
        // early high and late low portions of a second.
        const unsigned n=count_/10*10,begin=count_-n;
        unsigned best=0;
        double best_score=-1e30,best_high=0.;
        for(unsigned phase=0;phase<10;++phase) {
            double score=0.,high=0.;
            for(unsigned j=0;j<n/10;++j) {
                const unsigned base=begin+j*10;
                const double h=std::abs(at(base+(phase+1)%10));
                const double l=std::abs(at(base+(phase+9)%10));
                score+=(h-l)/std::max(h+l,1e-14);
                high+=h;
            }
            if(score>best_score) {
                best_score=score;best=phase;best_high=high/(n/10);
            }
        }
        if(best_high<1e-9||best_score/(n/10)<.25)return;
        unsigned good=0;
        for(unsigned j=0;j<n/10;++j) {
            const unsigned base=begin+j*10;
            if(std::abs(at(base+(best+1)%10))>1.35*std::abs(at(base+(best+9)%10)))++good;
        }
        if(good*4<3*(n/10))return;
        // Do not keep publishing an old fit after the signal disappears.
        unsigned recent=0;
        for(unsigned j=n/10-3;j<n/10;++j) {
            const unsigned base=begin+j*10;
            const double h=std::abs(at(base+(best+1)%10));
            const double l=std::abs(at(base+(best+9)%10));
            if(h>.45*best_high&&h>1.35*l)++recent;
        }
        if(recent<2)return;
        // Scheduling hint only. Repeating modulation can justify staying
        // for WWV phase, but is neither a scale estimate nor a time fix.
        pulses_=true;
        if(count_<300)return;

        std::array<Point,capacity> points{};
        unsigned used=0;
        double previous=0.,previous_t=0.;
        // Only high-energy parts contribute phase. Keep the unwrap local
        // across fades, and reject gaps too long to resolve unambiguously.
        for(unsigned i=0;i<n;++i) {
            const auto z=at(begin+i);
            const double mag=std::abs(z);
            if(mag<.60*best_high||mag>5*best_high)continue;
            const double t=(static_cast<double>(i)-n*.5)*.1;
            double phase=std::arg(z);
            if(used) {
                if(t-previous_t>2.)return;
                phase=previous+std::remainder(phase-previous,tau);
            }
            points[used++]={t,phase,std::min(mag/best_high,1.5)};
            previous=phase;previous_t=t;
        }
        if(used<120||points[used-1].t-points[0].t<25.)return;
        const auto all=line(std::span(points).first(used));
        if(!all||all->rms>(usb_?.70:.45))return;
        unsigned mid=0;
        while(mid<used&&points[mid].t<0.)++mid;
        const auto first=line(std::span(points).first(mid));
        const auto last=line(std::span(points).subspan(mid,used-mid));
        if(!first||!last||first->rms>(usb_?.8:.55)||last->rms>(usb_?.8:.55))return;
        const double scale=usb_?2.:1.;
        const double df=all->slope/(tau*scale);
        if(std::abs(first->slope-last->slope)/(tau*scale)>100.*50e-6)return;
        const double ppb=-df/(100.+df)*1e9;
        if(!std::isfinite(ppb)||std::abs(ppb)>200000.)return;
        estimate_=static_cast<int>(std::llround(ppb));
        // A practical screening bound, not a confidence interval. Add the
        // first/last half-window slope disagreement, the full-fit phase
        // residual converted across the observed time span, and one ppb for
        // reported integer quantization. HF propagation and receiver errors
        // can be correlated across this whole observation and are not covered.
        const double span=points[used-1].t-points[0].t;
        const double split_ppb=std::abs(first->slope-last->slope)*1e9/(tau*scale*100.);
        const double residual_ppb=all->rms*1e9/(tau*scale*100.*span);
        const double bound=std::ceil(split_ppb+residual_ppb+1.);
        uncertainty_ppb_=bound>=std::numeric_limits<std::uint16_t>::max()?
            std::numeric_limits<std::uint16_t>::max():
            static_cast<std::uint16_t>(std::max(1.,bound));
    }
    void process() noexcept {
        if(usb_)carrier_.push(input_);
        C z{};
        if(usb_) {
            const auto carrier=carrier_.reading();
            if(carrier) {
                const double center=1000.+carrier->offset_microhz*1e-6;
                const C lo_step=std::polar(1.,-tau*(center-100.)/rate);
                const C hi_step=std::polar(1.,-tau*(center+100.)/rate);
                C lo{},hi{},lr{1.,0.},hr{1.,0.};
                for(float x:input_) {
                    lo+=static_cast<double>(x)*lr;hi+=static_cast<double>(x)*hr;
                    lr*=lo_step;hr*=hi_step;
                }
                z=(hi*std::conj(lo))*(4./(block*block));
            }
        } else {
            for(unsigned i=0;i<block;++i)z+=static_cast<double>(input_[i])*nominal_[i];
            z*=2./block;
        }
        accumulated_+=z;
        if(++block_count_!=bin_blocks)return;
        bins_[write_]=accumulated_/double(bin_blocks);
        accumulated_={};block_count_=0;
        write_=(write_+1)%capacity;count_=std::min(count_+1,capacity);
        if(write_%10==0)update();
    }
public:
    explicit TimeScale(bool usb):usb_(usb) {
        for(unsigned i=0;i<block;++i)
            nominal_[i]=std::polar(1.,-tau*100.*i/rate);
    }
    void push(std::span<const float> pcm) noexcept {
        for(float x:pcm) {
            if(!std::isfinite(x)) {valid_=false;x=0;}
            input_[sample_++]=x;
            if(sample_!=block)continue;
            sample_=0;
            if(valid_)process();
            else {clear();carrier_=TimeCarrier(1000);}
            valid_=true;
        }
    }
    bool pulses() const noexcept {return pulses_;}
    std::optional<int> sample_ppb() const noexcept {return estimate_;}
    std::uint16_t uncertainty_ppb() const noexcept {return estimate_?uncertainty_ppb_:0;}
};

} // namespace datapump::legacy::detail
