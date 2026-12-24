#pragma once

#include "datapump/legacy/time_calibration.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

namespace datapump::legacy::detail {


class TimeCarrier {
    using Complex=std::complex<double>;
    static constexpr unsigned rate=8000, block=80, blocks_per_second=100;
    static constexpr unsigned capacity=60*blocks_per_second, segment=50;
    static constexpr unsigned acquisition=8*blocks_per_second;
    static constexpr double tau=2*std::numbers::pi;
    std::array<Complex,block> oscillator_{};
    std::array<Complex,capacity> history_{};
    std::array<Complex,capacity> first_half_{};
    std::array<Complex,capacity> middle_half_{};
    Complex sum_{},half_{},quarter_{},middle_{};
    unsigned sample_=0, count_=0, write_=0, seconds_=0, failures_=0;
    bool finite_=true, enabled_;
    std::optional<CarrierReading> reading_;

    // Index 0 is the oldest retained block.
    Complex at(unsigned i) const noexcept {
        return history_[(write_+capacity-count_+i)%capacity];
    }
    static Complex rotation(double cycles) noexcept {
        return std::polar(1.,tau*std::remainder(cycles,1.));
    }
    // Rank coarse frequencies using coherent 500 ms integrations. Summing
    // powers across intervals tolerates one-second phase reversals.
    double coarse(unsigned n) const noexcept {
        double best=-1.,frequency=0.;
        for(int q=-50;q<=50;++q) {
            const double f=q*.5;
            const Complex step=rotation(-f/blocks_per_second);
            Complex rot{1.,0.},z{};
            double score=0.;
            for(unsigned i=count_-n;i<count_;++i) {
                z+=at(i)*rot;
                rot*=step;
                if((i-(count_-n))%segment==segment-1) {score+=std::norm(z);z={};}
            }
            if(score>best) {best=score;frequency=f;}
        }
        return frequency;
    }
    struct Fit {
        double frequency=0., phase=0., coherence=0.;
        unsigned points=0, latest=0;
        double span=0.;
    };
    // Fit the phase of coherent 500 ms sums. Half-cycle unwrap allows
    // BPSK reversals. Weight by within-interval coherent SNR and cap
    // weights so a single strong transient cannot dominate the fit.
    std::optional<Fit> fit(double initial,unsigned blocks) const noexcept {
        struct Point {double t,phase,weight;};
        std::array<Point,capacity/segment> points{};
        std::array<Complex,capacity/segment> phasors{};
        unsigned used=0,latest=0;
        Complex half_evidence{},quarter_evidence{};
        const Complex step=rotation(-initial/blocks_per_second);
        const unsigned usable=blocks/segment*segment, begin=count_-usable;
        for(unsigned i=begin;i<count_;i+=segment) {
            // Times are relative to the latest block's midpoint.
            const double t=(static_cast<double>(i)+(segment-1)*.5-(count_-1))/
                           blocks_per_second;
            Complex r=rotation(-initial*(static_cast<double>(i)-(count_-1))/
                               blocks_per_second);
            Complex z{},first{},middle{};
            double energy=0.;
            for(unsigned j=0;j<segment;++j) {
                const auto x=at(i+j);
                z+=x*r;
                first+=first_half_[(write_+capacity-count_+i+j)%capacity]*r;
                middle+=middle_half_[(write_+capacity-count_+i+j)%capacity]*r;
                energy+=std::norm(x);
                r*=step;
            }
            const double p=std::norm(z);
            // Coherent power / residual incoherent power, corrected for
            // the expected noise energy of ten samples.
            const double residual=std::max(energy-p/segment,1e-24);
            const double snr=std::max(0.,p/(residual/(segment-1))-1.);
            if(snr<2.5||p<1e-16)continue;
            half_evidence+=first*std::conj(z-first);
            quarter_evidence+=middle*std::conj(first);
            points[used++]={t,std::arg(z),std::min(snr,40.)};
            phasors[(i-begin)/segment]=std::polar(std::min(snr,40.),2*std::arg(z));
            if(i+segment==count_)latest=1;
        }
        if(used<8||!latest)return {};
        // Resolve phase wraps using the entire observation rather than
        // unwrapping neighboring weak blocks. Doubling phase removes BPSK
        // reversals. The coarse estimate confines this fine search to the
        // unambiguous neighborhood of the 100 ms block rate.
        const double span=points[used-1].t-points[0].t;
        if(span<2.4)return {};
        const double spacing=1./(8*span);
        const int limit=static_cast<int>(std::floor(.45/spacing));
        double best=-1.,delta=0.;
        Complex best_sum{};
        const double first_t=((segment-1)*.5-(usable-1))/blocks_per_second;
        const unsigned groups=usable/segment;
        for(int k=-limit;k<=limit;++k) {
            const double df=k*spacing;
            Complex z{},rot=rotation(-2*df*first_t);
            const Complex increment=rotation(-2*df*segment/blocks_per_second);
            for(unsigned i=0;i<groups;++i) {
                z+=phasors[i]*rot;
                rot*=increment;
            }
            if(std::norm(z)>best) {best=std::norm(z);delta=df;best_sum=z;}
        }
        const double base=.5*std::arg(best_sum);
        // Pick the full-cycle sign from the first retained observation.
        const double first_prediction=base+tau*delta*points[0].t;
        const double initial_phase=std::remainder(points[0].phase-first_prediction,tau);
        const double sign=std::abs(initial_phase)>std::numbers::pi/2?
                          std::numbers::pi:0.;
        double sw=0.,st=0.,sp=0.,stt=0.,stp=0.;
        for(unsigned i=0;i<used;++i) {
            auto& p=points[i];
            const double predicted=base+tau*delta*p.t;
            // Use the full-cycle branch for the first point, then allow
            // half-cycle reversals in subsequent keyed intervals.
            p.phase=predicted+sign+std::remainder(p.phase-predicted-sign,std::numbers::pi);
            sw+=p.weight;st+=p.weight*p.t;sp+=p.weight*p.phase;
            stt+=p.weight*p.t*p.t;stp+=p.weight*p.t*p.phase;
        }
        const double denominator=sw*stt-st*st;
        if(denominator<1.)return {};
        const double slope=(sw*stp-st*sp)/denominator;
        const double phase=(sp-slope*st)/sw;
        Complex coherence{};
        double end_error=0.,end_weight=0.;
        for(unsigned i=0;i<used;++i) {
            const auto& p=points[i];
            const double e=p.phase-(phase+slope*p.t);
            coherence+=p.weight*rotation(e/std::numbers::pi);
            if(p.t>-.35) {end_error+=p.weight*(1-std::cos(2*e));end_weight+=p.weight;}
        }
        const double quality=std::abs(coherence)/sw;
        if(quality<.78||end_weight==0||end_error/end_weight>.35)return {};
        const double f=initial+slope/tau;
        if(std::abs(f)>25.)return {};
        // The 10 ms sequence alone aliases offsets separated by 100 Hz.
        // The phase difference between its two 5 ms halves distinguishes
        // the adjacent alias before accepting a measurement.
        const Complex halves=half_evidence*rotation(f*0.005);
        const Complex quarters=quarter_evidence*rotation(-f*0.0025);
        if(halves.real()<=0||halves.real()<.75*std::abs(halves)||
           quarters.real()<=0||quarters.real()<.75*std::abs(quarters))return {};
        return Fit{f,phase,quality,used,latest,points[used-1].t-points[0].t};
    }
    void update() noexcept {
        reading_.reset();
        if(count_<400)return;
        const auto initial=coarse(std::min(count_,acquisition));
        unsigned fitted=count_;
        auto result=fit(initial,fitted);
        // A changing path can spoil the long fit while the most recent
        // eight seconds are coherent. The coarse search already used this
        // suffix. Keep all phase, alias and end-of-window checks, and credit
        // only the shorter observation if it actually passes.
        if(!result) {
            if(count_>acquisition) {
                fitted=acquisition;
                result=fit(initial,fitted);
                // A newly dominant line can leak coherent energy into
                // the old carrier. Require the newest second to favor
                // this same fine-search neighborhood independently.
                if(result&&std::abs(coarse(blocks_per_second)-result->frequency)>.45)
                    result.reset();
            }
            // Keep the longer history through one miss. A marginal last
            // block need not erase a minute of coherent weak reception.
            if(++failures_>=2) {
                count_=result?fitted:blocks_per_second;
                failures_=0;
            }
            if(!result)return;
        } else failures_=0;
        const auto& r=*result;
        double phase=std::remainder(r.phase,tau);
        // Preserve the full-cycle phase of the first coherent interval.
        reading_=CarrierReading{
            static_cast<std::int32_t>(std::llround(r.frequency*1e6)),
            static_cast<std::int16_t>(std::llround(phase*18000./std::numbers::pi)),
            static_cast<std::uint16_t>(fitted/blocks_per_second)};
    }
public:
    // The selected presets use 100 Hz or 1000 Hz. Other values must contain
    // an integer number of cycles per 10 ms block.
    explicit TimeCarrier(unsigned nominal_hz) noexcept
        :enabled_(nominal_hz>=100&&nominal_hz<rate/2&&nominal_hz%100==0) {
        if(enabled_)for(unsigned i=0;i<block;++i)
            oscillator_[i]=rotation(-static_cast<double>(nominal_hz)*i/rate);
    }
    void push(std::span<const float> pcm) noexcept {
        if(!enabled_)return;
        for(float x:pcm) {
            if(std::isfinite(x))sum_+=static_cast<double>(x)*oscillator_[sample_];
            else finite_=false;
            if(sample_==block/4-1)quarter_=sum_;
            if(sample_==block/2-1)half_=sum_;
            if(sample_==3*block/4-1)middle_=sum_-quarter_;
            if(++sample_!=block)continue;
            sample_=0;
            if(!finite_) {
                count_=write_=seconds_=failures_=0;
                reading_.reset();
            } else {
                history_[write_]=sum_*(2./block);
                first_half_[write_]=half_*(2./block);
                middle_half_[write_]=middle_*(2./block);
                write_=(write_+1)%capacity;
                count_=std::min(count_+1,capacity);
                if(++seconds_==blocks_per_second) {seconds_=0;update();}
            }
            finite_=true;sum_={};half_={};quarter_={};middle_={};
        }
    }
    std::optional<CarrierReading> reading() const noexcept {return reading_;}
};

} // namespace datapump::legacy::detail
