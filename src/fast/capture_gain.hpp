#pragma once
#include "capture_gain_policy.hpp"
#include "datapump/audio.hpp"
#include "datapump/execution.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>

namespace datapump::fast::detail {

// The capture and receiver workers publish bounded observations. The display
// worker owns the policy and all hardware requests. The audio stream owns the
// control, including restoration, and may revoke it during a device failure.
class CaptureGainFeedback {
    struct RepeatedPeak {
        float level=0;
        std::uint64_t count=0;
        void include(float candidate,std::uint64_t hits=1) {
            if(candidate>level){level=candidate;count=hits;}
            else if(candidate==level)count+=hits;
        }
    };
public:
    CaptureGainFeedback(std::weak_ptr<audio::CaptureGain> control,std::uint32_t rate,bool coherent)
        :control_(std::move(control)),rate_(rate),coherent_(coherent) {}

    void record_input(std::span<const float> samples) {
        CaptureGainObservation block;
        std::array<RepeatedPeak,2> rails{};
        for(float sample:samples) {
            const auto level=std::abs(sample);
            if(!std::isfinite(level))continue;
            ++block.samples;
            block.near_peak_samples+=level>=.70F;
            block.clipped_samples+=level>=.998F;
            block.peak=std::max(block.peak,static_cast<double>(level));
            rails[sample<0].include(level);
        }
        std::lock_guard guard(mutex_);
        input_.samples+=block.samples;
        input_.near_peak_samples+=block.near_peak_samples;
        input_.clipped_samples+=block.clipped_samples;
        input_.peak=std::max(input_.peak,block.peak);
        for(std::size_t i=0;i<rails.size();++i)rails_[i].include(rails[i].level,rails[i].count);
    }

    void record_queued(std::size_t count) {
        std::lock_guard guard(mutex_);
        queued_+=count;
    }

    void record_receiver(std::size_t count,const ModemProgress& dsp,const DecodeSnapshot& coding) {
        std::lock_guard guard(mutex_);
        processed_+=count;
        if(dsp.last_present_signal&&dsp.last_present_signal->past_last>support_.past_last) {
            // Some receivers extend a contiguous range instead of emitting
            // a new one for each group. Only the new support belongs here.
            support_={std::max(support_.past_last,dsp.last_present_signal->first),
                dsp.last_present_signal->past_last};
            support_evm_=coherent_&&dsp.evm_revision!=evm_revision_&&std::isfinite(dsp.evm)&&dsp.evm>0.?
                std::optional<double>{dsp.evm}:std::nullopt;
        }
        evm_revision_=dsp.evm_revision;
        erased_=dsp.erased_intervals;
        failed_=coding.ldpc_failed_frames;
    }

    std::optional<double> check() {
        if(released_)return {};
        const auto control=control_.lock();
        if(!control)return {};
        try {
            const auto before=control->gain_db();
            if(!before||!std::isfinite(*before)) {released_=true;return {};}
            if(!initial_db_)initial_db_=before;
            const auto observation=take(control->attenuated_clip_level());
            if(const auto target=policy_.observe(observation,*before)) {
                const auto after=policy_.reducing_clipping()?
                    control->reduce_overload_db(*target):control->set_gain_db(*target);
                if(!after||!std::isfinite(*after)) {released_=true;return {};}
                policy_.applied(*before,*after);
                if(*after!=*before) {
                    ++adjustments_;
                    std::lock_guard guard(mutex_);
                    // Exclude queued or device-buffered pre-change observations.
                    // Receiver data keep their original physical coordinates.
                    settle_until_=queued_+rate_/4;
                    input_={};
                    rails_={};
                }
                return after;
            }
            return before;
        } catch(const std::exception&) {
            released_=true;
            return {};
        }
    }

    // Read on the control worker that polls the hardware.
    std::optional<double> initial_db() const noexcept {return initial_db_;}
    std::uint64_t adjustments() const noexcept {return adjustments_;}

private:
    CaptureGainObservation take(std::optional<double> clip_level) {
        std::lock_guard guard(mutex_);
        auto value=input_;
        input_={};
        if(clip_level&&std::isfinite(*clip_level)&&*clip_level>0.&&*clip_level<1.) {
            // A clip pins the extreme codes. Allow calibration and integer
            // sample scaling error. A larger extremum vetoes the inference.
            const auto predicted=*clip_level;
            const auto tolerance=std::max(2./32768.,.005*predicted);
            if(value.peak<=predicted+tolerance) {
                const auto hits=[&](const RepeatedPeak& rail) {
                    return std::abs(rail.level-predicted)<=tolerance?rail.count:0;
                };
                const auto positive=hits(rails_[0]),negative=hits(rails_[1]);
                const auto one_sided=std::max<std::uint64_t>(8,value.samples/500);
                // Require more repeated codes for a one-sided rail, and
                // substantial excursions of the opposite polarity.
                if((positive>=3&&negative>=3)||
                   (positive>=one_sided&&rails_[1].level>=.7*predicted)||
                   (negative>=one_sided&&rails_[0].level>=.7*predicted))
                    value.clipped_samples=std::max(value.clipped_samples,positive+negative);
            }
        }
        rails_={};
        // Preserve error evidence during backlog and gain transitions. It
        // can invalidate a trial but cannot establish a quality improvement.
        value.erased_intervals=erased_>previous_erased_?erased_-previous_erased_:0;
        value.failed_frames=failed_>previous_failed_?failed_-previous_failed_:0;
        if(processed_>=settle_until_&&processed_+rate_/4>=queued_) {
            // Reusing the last displayed EVM would turn one observation into
            // arbitrarily many measurements and hide loss of the live lock.
            if(support_.past_last>reported_support_&&support_.first>=settle_until_&&
               support_.past_last+rate_>=processed_) {
                value.fresh_signal=true;
                if(support_.past_last+rate_/4>=processed_)value.evm=support_evm_;
                reported_support_=support_.past_last;
            }
        }
        previous_erased_=erased_;
        previous_failed_=failed_;
        return value;
    }

    std::weak_ptr<audio::CaptureGain> control_;
    const std::uint32_t rate_;
    const bool coherent_;
    bool released_=false;
    std::optional<double> initial_db_;
    std::uint64_t adjustments_=0;
    CaptureGainPolicy policy_;
    execution::Mutex mutex_;
    CaptureGainObservation input_;
    std::array<RepeatedPeak,2> rails_{};
    std::uint64_t queued_=0,processed_=0,settle_until_=0,reported_support_=0;
    std::uint64_t evm_revision_=0;
    std::uint64_t erased_=0,failed_=0,previous_erased_=0,previous_failed_=0;
    ReceivedSignalRange support_{0,0};
    std::optional<double> support_evm_;
};

} // namespace datapump::fast::detail
