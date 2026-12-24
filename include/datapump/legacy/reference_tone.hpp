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

// Short coherent measurement for a declared local 10 MHz standard. The caller
// selects USB dial positions that put its audio beat at 500, 1500, or 2500 Hz.
// This reports only the observed audio carrier. It makes no claim that an
// audible line is the declared standard, so the UI must retain the operator's
// explicit source declaration and require cross-position consistency.
class ReferenceTone {
    // Two millisecond phases keep a 100 Hz out-of-band spur from aliasing
    // onto the requested beat as it would in 10 ms integrations.
    static constexpr unsigned rate=8000, block=16, per_second=rate/block;
    static constexpr double tau=2*std::numbers::pi;
    static constexpr unsigned history_size=10*per_second;
    struct Point {
        std::complex<double> value{};
        double power=0;
    };
    std::array<Point,history_size> history_{};
    std::array<std::complex<double>,block> oscillator_{};
    unsigned nominal_=0, sample_=0, write_=0, count_=0, since_reset_=0;
    std::complex<double> sum_{};
    double energy_=0;
    unsigned skip_=250u*rate/1000u;
    std::optional<CarrierReading> reading_;
    double uncertainty_hz_=25.;
    bool quiet_=false,valid_=true;

    static std::complex<double> rotation(double cycles) noexcept {
        return std::polar(1.,tau*std::remainder(cycles,1.));
    }
    const Point& at(unsigned i) const noexcept {
        return history_[(write_+history_size-count_+i)%history_size];
    }

    struct Fit {
        double frequency=0, phase=0, error=0;
    };

    std::optional<Fit> fit(unsigned wanted) const noexcept {
        if(count_<wanted)return {};
        const unsigned begin=count_-wanted;
        // Search the requested +/-25 Hz audio window instead of trusting one
        // phase track. This selects the dominant nearby tone and avoids
        // treating a distinct stronger line as noise around the desired one.
        constexpr double step=.25;
        constexpr unsigned candidates=201;
        std::array<double,candidates> power{};
        // Coherently sum for at most two seconds. Longer integrations
        // on this same grid create nulls at ordinary off-grid frequencies.
        const auto interval=std::min(wanted,2*per_second);
        for(unsigned c=0;c<candidates;++c) {
            const auto rot=rotation(-(-25.+step*c)/per_second);
            std::complex<double> phase{1.,0.},coherent{};
            for(unsigned i=0;i<wanted;++i) {
                coherent+=at(begin+i).value*phase;
                phase*=rot;
                if((i+1)%interval==0||i+1==wanted) {
                    power[c]+=std::norm(coherent);
                    coherent={};
                }
            }
        }
        const auto strongest=static_cast<unsigned>(std::max_element(power.begin(),power.end())-power.begin());
        const double seed=-25.+step*strongest;
        double second=0;
        for(unsigned c=0;c<candidates;++c)
            if(std::abs((-25.+step*c)-seed)>.75)second=std::max(second,power[c]);
        if(power[strongest]<=0||second/power[strongest]>.36)return {};

        // Estimate residual phase in coherent 100 ms intervals. This
        // suppresses receiver noise before unwrapping and leaves ample
        // margin for the remaining fraction of a search bin.
        constexpr unsigned segment=per_second/10;
        std::array<double,history_size/segment> phases{};
        const unsigned n=wanted/segment;
        double min_a=1e30,max_a=0,sum_a2=0,energy=0;
        double stp=0,stt=0,mean=0,prev=0;
        std::complex<double> rot{1.,0.};
        const auto step_rot=rotation(-seed/per_second);
        for(unsigned i=0;i<n;++i) {
            std::complex<double> z{};
            for(unsigned j=0;j<segment;++j) {
                const auto& p=at(begin+i*segment+j);
                z+=p.value*rot;energy+=p.power;rot*=step_rot;
            }
            const double amp=std::abs(z)/segment;
            min_a=std::min(min_a,amp);max_a=std::max(max_a,amp);sum_a2+=amp*amp;
            const double a=std::arg(z);
            phases[i]=i?phases[i-1]+std::remainder(a-prev,tau):a;
            prev=a;
            const double t=(i-.5*(n-1))*.1;
            mean+=phases[i];stp+=t*phases[i];stt+=t*t;
        }
        if(min_a<=1e-8||min_a<.16*max_a||sum_a2<.01*energy/segment)return {};
        mean/=n;
        const double slope=stp/stt,hz=seed+slope/tau;
        if(!std::isfinite(hz)||std::abs(hz)>25.)return {};
        double errors=0,late=0,late_t2=0;
        for(unsigned i=0;i<n;++i) {
            const double t=(i-.5*(n-1))*.1;
            const double residual=phases[i]-mean-slope*t;
            errors+=residual*residual;
            if(i>=n/2) {
                const double dt=(i-.5*(n/2+n-1))*.1;
                late+=dt*residual;late_t2+=dt*dt;
            }
        }
        const double rms=std::sqrt(errors/n);
        if(!std::isfinite(rms)||rms>.32)return {};
        // Diagnostic envelope, including independently changing phase in
        // the later half. Repeated overlapping fits do not add votes.
        const double error=std::max({.0002,2*rms/(tau*std::sqrt(stt)),std::abs(late)/(tau*late_t2)});
        return Fit{hz,mean+slope*(n-1)*.05+tau*(seed*(wanted-1)*.002+(hz-seed)*.049),error};
    }

    void update() noexcept {
        reading_.reset();quiet_=false;
        if(count_>=per_second) {
            double power=0;
            for(unsigned i=count_-per_second;i<count_;++i)power+=at(i).power;
            power/=per_second;
            // Ambiguous or weak audio is "unknown", not silence. Only let
            // an evidently empty input short-circuit the operator's dwell.
            quiet_=power<1e-8&&!fit(per_second);
        }
        if(count_<4*per_second)return;
        const auto f=fit(std::min(count_,10*per_second));
        if(!f)return;
        const double phase=std::remainder(f->phase,tau);
        reading_=CarrierReading{
            static_cast<std::int32_t>(std::llround(f->frequency*1e6)),
            static_cast<std::int16_t>(std::llround(phase*18000./std::numbers::pi)),
            static_cast<std::uint16_t>(std::min(count_/per_second,65535u))};
        uncertainty_hz_=f->error;
    }

public:
    explicit ReferenceTone(unsigned audio_hz) noexcept :nominal_(audio_hz) {
        if(audio_hz!=500&&audio_hz!=1500&&audio_hz!=2500)valid_=false;
        if(valid_)for(unsigned i=0;i<block;++i)
            oscillator_[i]=rotation(-static_cast<double>(audio_hz)*i/rate);
    }

    void push(std::span<const float> pcm) noexcept {
        if(!valid_)return;
        for(float sample:pcm) {
            if(skip_) {--skip_;continue;}
            if(!std::isfinite(sample)||std::abs(sample)>=.999f) {
                reading_.reset();quiet_=false;count_=write_=sample_=since_reset_=0;sum_={};energy_=0;
                continue;
            }
            const double x=sample;
            sum_+=x*oscillator_[sample_];energy_+=x*x;
            if(++sample_!=block)continue;
            sample_=0;
            history_[write_]={sum_*(2./block),energy_/block};
            write_=(write_+1)%history_size;count_=std::min(count_+1,history_size);
            ++since_reset_;sum_={};energy_=0;
            if(since_reset_%per_second==0)update();
        }
    }

    std::optional<CarrierReading> reading() const noexcept {return reading_;}
    unsigned samples_since_fit() const noexcept {return since_reset_%per_second*block+sample_;}
    double uncertainty_hz() const noexcept {return uncertainty_hz_;}
    bool quiet() const noexcept {return quiet_;}
    unsigned audio_hz() const noexcept {return nominal_;}
};

} // namespace datapump::legacy::detail
