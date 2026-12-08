#pragma once

#include "datapump/audio.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/session.hpp"
#include <cmath>
#include <limits>
#include <utility>

namespace datapump::fast::detail {

using TimeClock=std::chrono::steady_clock;
inline constexpr double time_playback_allowance=.12;
inline constexpr double time_maximum_uncertainty=.75;

// Capture timing describes the first sample of the immediately following PCM
// callback. Keep that coordinate and translate UTC to the local steady clock
// at the observation, so processing, authentication and teardown are excluded.
class ReceiveTimeCapture {
public:
    void stamp(const audio::TimePrediction& prediction) {
        const auto begin=TimeClock::now();
        const std::chrono::duration<long double> utc=std::chrono::system_clock::now().time_since_epoch();
        const auto end=TimeClock::now();
        const std::chrono::duration<long double> local=(begin+(end-begin)/2).time_since_epoch();
        pending_=Stamp{samples_,prediction,local.count()+prediction.utc_seconds-utc.count(),
            std::chrono::duration<double>(end-begin).count()/2};
    }

    void pcm(std::size_t count) {
        if(!count)return;
        if(pending_)last_=std::exchange(pending_,std::nullopt);
        else last_.reset();
        samples_+=count;
    }

    std::optional<ClockCorrection> correction(const WaveformTiming& timing,
        std::int64_t start_microseconds,TimeClock::time_point now,double spread_seconds) const {
        if(!last_||!std::isfinite(timing.input_origin)||timing.input_origin<0||
           !std::isfinite(timing.origin_uncertainty_samples)||timing.origin_uncertainty_samples<0||
           timing.input_origin>=samples_)return {};
        const auto& stamp=*last_;
        const auto& prediction=stamp.prediction;
        if(prediction.quality==audio::TimingQuality::unavailable||
           !std::isfinite(prediction.seconds_per_frame)||prediction.seconds_per_frame<=0||
           !std::isfinite(prediction.uncertainty_seconds)||prediction.uncertainty_seconds<0||
           !std::isfinite(prediction.rate_uncertainty_fraction)||prediction.rate_uncertainty_fraction<0)return {};
        const auto age=static_cast<long double>(stamp.sample)-timing.input_origin;
        const auto capture_origin=stamp.steady_seconds-age*prediction.seconds_per_frame;
        const std::chrono::duration<long double> current=now.time_since_epoch();
        const auto elapsed=current.count()-capture_origin;
        const auto uncertainty=prediction.uncertainty_seconds+stamp.read_uncertainty+
            std::abs(age*prediction.seconds_per_frame)*prediction.rate_uncertainty_fraction+
            std::max(2.,timing.origin_uncertainty_samples)*prediction.seconds_per_frame+
            spread_seconds+time_playback_allowance+
            ClockCorrection::application_allowance_seconds;
        if(!std::isfinite(elapsed)||elapsed<0||uncertainty>time_maximum_uncertainty)return {};
        const auto target=std::round(start_microseconds+elapsed*1000000.L);
        if(target<=0||target>=std::numeric_limits<std::int64_t>::max())return {};
        return ClockCorrection{static_cast<std::int64_t>(target),now,static_cast<double>(uncertainty)};
    }

private:
    struct Stamp {
        std::uint64_t sample;
        audio::TimePrediction prediction;
        long double steady_seconds;
        double read_uncertainty;
    };
    std::uint64_t samples_=0;
    std::optional<Stamp> pending_,last_;
};

inline void evaluate_receive_time(Snapshot& out,const StreamDecoder& decoder,const ModemProgress& progress,
    const ReceiveTimeCapture& capture,std::uint32_t rate,const Settings& settings) {
    const auto file=decoder.result();
    const bool authenticated=file&&file->authenticated();
    if(!authenticated&&(!settings.shellcode_mode||settings.key||settings.amateur_key))return;
    const auto& timing=progress.waveform_timing;
    if(!timing||!rate) {
        out.receive_time_status="The receiver did not establish a verified waveform timing origin.";
        return;
    }
    if(timing->locked_samples<5ULL*rate) {
        out.receive_time_status="Receive time needs five continuous seconds of verified servo lock. Observed "+
            std::to_string(timing->locked_samples*1000ULL/rate)+" ms.";
        return;
    }
    const auto start=authenticated?file->waveform_start_microseconds(timing->epoch,timing->nonce):
        decoder.public_waveform_start_microseconds(timing->epoch,timing->nonce);
    if(!start) {
        out.receive_time_status=authenticated?"The authenticated transfer has no matching waveform time reference.":
            "The public transfer has no matching waveform time reference from complete checked coding.";
        return;
    }
    const auto assumptions=settings.receiver_assumptions.value_or(ChannelAssumptions{});
    out.clock_correction=capture.correction(*timing,*start,TimeClock::now(),
        assumptions.delay_ms*assumptions.margin*.001);
    if(out.clock_correction)
        out.clock_correction->authenticated=authenticated;
    else
        out.receive_time_status="Audio timing could not establish a clock correction within 0.75 s.";
}

} // namespace datapump::fast::detail
