#pragma once

#include "datapump/if_projector.hpp"
#include "datapump/legacy/session.hpp"
#include "datapump/legacy/clock_pair.hpp"
#include "datapump/legacy/receive_calibration.hpp"

namespace datapump::legacy::detail {

// Capture owner only. Tuning is evaluated on the original physical clock.
// All monitor lanes and the selected decoder then share one 8 kHz calendar.
class SatelliteIfCapture {
    using Clock=std::chrono::steady_clock;
    const Settings& settings_;
    const double rate_;
    std::optional<audio::IfProjector<6>> bank_;
    std::vector<ReceiveCalibration> resamplers_;
    std::array<std::vector<float>,1+audio::IfSlice::max_adjacent> corrected_;
    std::uint64_t generation_=0,frames_=0,input_frames_=0;
    Clock::time_point origin_{};
    bool delivered_=false;

    static Clock::duration seconds(double seconds) {
        return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
    }
public:
    static constexpr unsigned rate=48000;
    explicit SatelliteIfCapture(const Settings& s):settings_(s),rate_(rate*(1+s.rx_sample_ppm*1e-6)) {}
    void reset() {
        bank_.reset();
        resamplers_.clear();
        delivered_=false;
        frames_=input_frames_=0;
    }
    template<class Deliver,class Gap>
    bool push(std::span<const float> samples,Clock::time_point end,CaptureTiming timing,
              const Deliver& deliver,const Gap& gap) {
        using namespace std::chrono;
        const auto pair=clock_pair();
        const auto start=end-seconds(samples.size()/rate_);
        // A provider timestamp dates the first physical ADC sample. Track
        // it across retunes and resampling, without imposing callback jitter
        // on a stream for which only the arrival time is known.
        using Source=CaptureTiming::Source;
        if(bank_&&timing.source==Source::provider) {
            const auto proposed=start-seconds((input_frames_+audio::IfProjector<6>::delay_frames)/rate_);
            if(abs(proposed-origin_)>milliseconds(50)) {
                if(delivered_)gap();
                reset();
            } else origin_=proposed;
        } else if(bank_&&timing.source==Source::arrival)timing.source=Source::extrapolated;
        const auto utc=duration<long double>(pair.wall.time_since_epoch()).count()+
                       duration<long double>(start-pair.steady).count();
        if(!pair.reliable)timing.source=CaptureTiming::Source::uncertain;
        for(std::size_t pos=0;pos<samples.size();) {
            const double first=double(utc+pos/rate_);
            const auto segment=settings_.satellite_if(first);
            const bool valid=segment&&segment->satellite_if&&std::isfinite(segment->until_utc)&&
                segment->until_utc>first&&std::isfinite(segment->offset_hz)&&std::isfinite(segment->rate_hz_s);
            if(bank_&&(!valid||generation_!=segment->generation)) {
                if(delivered_)gap();
                reset();
            }
            if(!valid) {
                // Drop unowned input, including the settle interval. Do not
                // let missing IF become audio or a scored interval of quiet.
                pos+=std::min<std::size_t>(480,samples.size()-pos);
                continue;
            }
            if(!bank_) {
                bank_.emplace(settings_.if_offsets,settings_.rx_sample_ppm,settings_.rx_shift_hz,segment->if_lsb);
                if(settings_.rx_sample_ppm!=0)
                    for(std::size_t i=0;i<settings_.if_offsets.size();++i)
                        resamplers_.emplace_back(settings_.rx_sample_ppm,0);
                generation_=segment->generation;
                origin_=start+seconds((double(pos)-audio::IfProjector<6>::delay_frames)/rate_);
            }
            const auto count=static_cast<std::size_t>(std::min<double>(
                std::min<std::size_t>(samples.size()-pos,6144),std::ceil((segment->until_utc-first)*rate_)));
            bank_->process(samples.subspan(pos,count),segment->offset_hz,segment->rate_hz_s);
            input_frames_+=count;
            pos+=count;
            const auto lane=[&](std::size_t i)->std::span<const float> {
                const auto raw=bank_->audio(i);
                if(resamplers_.empty()||raw.empty())return raw;
                corrected_[i]=resamplers_[i].process(raw);
                return corrected_[i];
            };
            const auto primary=lane(0);
            std::array<Monitor::IfSlice,audio::IfSlice::max_adjacent> others;
            for(std::size_t i=1;i<settings_.if_offsets.size();++i) {
                others[i-1]={settings_.if_offsets[i],lane(i),segment->if_lsb};
                if(others[i-1].pcm.size()!=primary.size())
                    throw std::runtime_error("Legacy IF channel clocks diverged");
            }
            if(primary.empty())continue;
            delivered_=true;
            frames_+=primary.size();
            if(!deliver(primary,std::span(others).first(settings_.if_offsets.size()-1),
                        origin_+seconds(double(frames_)/sample_rate),timing))return false;
        }
        return true;
    }
};
}
