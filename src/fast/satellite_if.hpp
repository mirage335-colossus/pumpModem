#pragma once

#include "ssb_carrier.hpp"
#include "datapump/receive_tuning.hpp"
#include "datapump/utc_timing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <numeric>

namespace datapump::fast::detail {

// Keep the entire translated satellite window at positive frequencies until
// the addressed Fast opening has selected a sideband. The observer receives
// the operator's nominal USB audio, never the IF or a decoder-selected signal.
class SatelliteIfCapture {
    static constexpr int radius=63, size=2*radius+1;
    static constexpr double rate=48000.,tau=2.*std::numbers::pi;
    using Complex=std::complex<double>;
    std::array<double,(radius+1)/2> taps_{};
    std::array<float,2*size> history_{};
    std::array<Complex,size> rotations_{};
    std::array<float,2048> output_{};
    std::optional<audio::IfProjector<6>> observer_;
    std::optional<std::uint64_t> generation_;
    std::size_t head_=0;
    std::uint64_t frames_=0;
    double center_,next_utc_=0;
    bool lsb_=false;
    Complex phase_{1,0};
public:
    explicit SatelliteIfCapture(const Profile& p)
        :center_(std::midpoint(occupied_lower_hz(p),occupied_upper_hz(p))) {
        // Odd Hilbert derivative for the fully separated 12 kHz real IF.
        // Delay the oscillator by the same number of frames as the signal.
        for(int i=0;i<=radius/2;++i) {
            const int lag=2*i+1;
            const double a=std::numbers::pi*lag/(radius+1);
            taps_[i]=2.*(.42+.5*std::cos(a)+.08*std::cos(2*a))/(std::numbers::pi*lag);
        }
    }

    template<class Observe,class Queue>
    bool push(std::span<const float> pcm,double arrival,const std::optional<audio::TimePrediction>& stamp,
              const audio::ReceiveTuning& tune,const Observe& observe,const Queue& enqueue) {
        const bool dated=stamp&&stamp->quality!=audio::TimingQuality::unavailable&&
            std::isfinite(stamp->utc_seconds)&&stamp->utc_seconds>0.&&
            std::abs(rate*stamp->seconds_per_frame-1.)<.005;
        const double dt=dated?stamp->seconds_per_frame:1./rate;
        double utc=dated?double(stamp->utc_seconds):next_utc_?next_utc_:arrival-pcm.size()/rate;
        if(dated&&generation_&&std::abs(utc-next_utc_)>.05)
            throw Error("Fast satellite IF capture clock discontinuity");
        while(!pcm.empty()) {
            const auto segment=tune(utc);
            if(!segment||!segment->satellite_if||!std::isfinite(segment->until_utc)||
               segment->until_utc<=utc) {
                // Startup settling can precede the first usable sample. Once
                // started, never concatenate two epochs or score gaps as quiet.
                if(generation_)throw Error("Fast satellite IF tuning changed during reception");
                const auto n=std::min<std::size_t>(480,pcm.size());
                pcm=pcm.subspan(n);
                utc+=dt*n;
                continue;
            }
            const auto& s=*segment;
            if(generation_&&(*generation_!=s.generation||lsb_!=s.if_lsb))
                throw Error("Fast satellite IF tuning changed during reception");
            if(!generation_) {
                generation_=s.generation;
                lsb_=s.if_lsb;
                constexpr std::array offsets{0};
                observer_.emplace(offsets,0.,0.,lsb_);
            }
            const auto n=std::size_t(std::min<double>(std::min(pcm.size(),output_.size()),
                                                   std::ceil((s.until_utc-utc)/dt)));
            const double side=lsb_?-1.:1.;
            const double reference=std::midpoint(s.if_band.low,s.if_band.high);
            const double physical=12000.+s.offset_hz+side*reference;
            const double normalized=ssb_carrier::satellite_if_shift_hz+center_;
            if(!std::isfinite(physical)||!std::isfinite(s.rate_hz_s)||std::abs(s.rate_hz_s)>2000.||
               !(s.if_band.low<s.if_band.high&&s.if_band.high-s.if_band.low<=12000.01)||
               physical<1500.||physical>22500.||std::abs(s.offset_hz)>24000.)
                throw Error("Invalid Fast satellite IF geometry");
            const double curve=-tau*side*s.rate_hz_s*dt*dt;
            auto step=std::polar(1.,tau*(normalized/rate-side*physical*dt)+.5*curve);
            const auto turn=std::polar(1.,curve);
            const auto block=pcm.first(n);
            observer_->process(block,s.offset_hz,s.rate_hz_s);
            if(const auto af=observer_->audio(0);!af.empty())observe(af,8000);
            std::size_t count=0;
            for(float x:block) {
                history_[head_]=history_[head_+size]=x;
                rotations_[head_]=phase_;
                phase_*=step;step*=turn;
                head_=(head_+1)%size;
                if((++frames_&4095)==0)phase_/=std::abs(phase_);
                if(frames_<=radius)continue;
                const auto mid=head_+radius;
                double q=0.;
                for(std::size_t i=0;i<taps_.size();++i)
                    q+=taps_[i]*(history_[mid-(2*i+1)]-history_[mid+(2*i+1)]);
                const auto rotation=rotations_[mid%size];
                output_[count++]=float(history_[mid]*rotation.real()-side*q*rotation.imag());
            }
            if(count&&!enqueue(std::span<const float>(output_).first(count),
                              utc+(double(n-count)-radius)*dt,dt,dated))return false;
            pcm=pcm.subspan(n);
            utc+=n*dt;
        }
        next_utc_=utc;
        return true;
    }
};
}
