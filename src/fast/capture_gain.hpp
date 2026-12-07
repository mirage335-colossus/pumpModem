#pragma once
#include "capture_gain_policy.hpp"
#include "datapump/audio.hpp"
#include "datapump/execution.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <mutex>
#include <numbers>
#include <vector>

namespace datapump::fast::detail {

// The capture and receiver workers publish bounded observations. The display
// worker owns the policy and all hardware requests. The audio stream owns the
// control, including restoration, and may revoke it during a device failure.
class CaptureGainFeedback {
    using Clock=std::chrono::steady_clock;

    struct RepeatedPeak {
        float level=0;
        std::uint64_t count=0;
        void include(float candidate,std::uint64_t hits=1) {
            if(candidate>level){level=candidate;count=hits;}
            else if(candidate==level)count+=hits;
        }
    };
    struct Energy {
        double sum=0.,squares=0.,lag1=0.,lag2=0.;
        double reference_motion=0.,motion_at_48khz=0.;
    };
    // Keep the moments of short, fixed PCM intervals. EVM can refer to an
    // earlier interval than the monitor's newest ADC peak window.
    static constexpr std::size_t rms_interval=64;
    struct SignalEnergy {
        double sum=0.,squares=0.;
        std::size_t count=0;
    };
public:
    CaptureGainFeedback(std::weak_ptr<audio::CaptureGain> control,std::uint32_t rate,bool coherent,
                        double fine_limit_db=.75,std::optional<double> ambient_target_dbfs={},
                        std::optional<double> capture_gain_buffer_seconds=0.,bool dedicated_data_gain=false)
        :control_(std::move(control)),rate_(rate),coherent_(coherent),fine_limit_db_(fine_limit_db),
        gain_buffer_seconds_(capture_gain_buffer_seconds),dedicated_data_gain_(dedicated_data_gain),
        policy_(false,ambient_target_dbfs),
        signal_energy_(coherent?2ull*rate/rms_interval+2:0) {}

    void record_input(std::span<const float> samples,std::uint32_t hardware_rate=0) {
        CaptureGainObservation block;
        Energy energy;
        double previous=0.,previous2=0.;
        double motion=0.;
        std::array<RepeatedPeak,2> rails{};
        for(float sample:samples) {
            const auto level=std::abs(sample);
            if(!std::isfinite(level))continue;
            ++block.samples;
            block.near_peak_samples+=level>=.70F;
            block.clipped_samples+=level>=.998F;
            block.peak=std::max(block.peak,static_cast<double>(level));
            rails[sample<0].include(level);
            const double x=sample;
            if(block.samples>1)motion+=(x-previous)*(x-previous);
            energy.sum+=x;
            energy.squares+=x*x;
            energy.lag1+=x*previous;
            energy.lag2+=x*previous2;
            previous2=previous;
            previous=x;
        }
        const auto raw_rate=hardware_rate?hardware_rate:rate_;
        // The first difference rejects DC. Compare its power against the
        // response of a 180 Hz sinusoid, below Fast's audio passbands.
        const auto reference=2.*std::sin(std::numbers::pi*180./raw_rate);
        const auto rate_scale=raw_rate/48000.;
        energy.reference_motion=motion/(reference*reference);
        energy.motion_at_48khz=motion*rate_scale*rate_scale;
        std::lock_guard guard(mutex_);
        input_.samples+=block.samples;
        input_.near_peak_samples+=block.near_peak_samples;
        input_.clipped_samples+=block.clipped_samples;
        input_.peak=std::max(input_.peak,block.peak);
        energy_.sum+=energy.sum;
        energy_.squares+=energy.squares;
        energy_.lag1+=energy.lag1;
        energy_.lag2+=energy.lag2;
        energy_.reference_motion+=energy.reference_motion;
        energy_.motion_at_48khz+=energy.motion_at_48khz;
        for(std::size_t i=0;i<rails.size();++i)rails_[i].include(rails[i].level,rails[i].count);
    }

    void record_queued(std::size_t count) {
        std::lock_guard guard(mutex_);
        queued_+=count;
        if(count)queued_at_=Clock::now();
    }

    void record_receiver(std::size_t count,const ModemProgress& dsp,const DecodeSnapshot& coding,
                         std::span<const float> pcm={}) {
        std::lock_guard guard(mutex_);
        const bool measure=coherent_&&!pcm.empty();
        if(measure)record_signal_energy(pcm);
        processed_+=count;
        acquired_=acquired_||dsp.acquired;
        fitting_opening_=dsp.opening.stage!=OpeningStage::searching;
        if(coherent_&&dsp.preamble_gain&&
           dsp.preamble_gain->support.first<dsp.preamble_gain->support.past_last&&
           dsp.preamble_gain->support.past_last<dsp.preamble_gain->trial_end_sample&&
           (!preamble_gain_||dsp.preamble_gain->support.past_last>preamble_gain_->support.past_last))
            preamble_gain_=dsp.preamble_gain;
        if(dsp.last_present_signal&&dsp.last_present_signal->past_last>support_.past_last) {
            // Some receivers extend a contiguous range instead of emitting
            // a new one for each group. Only the new support belongs here.
            support_={std::max(support_.past_last,dsp.last_present_signal->first),
                dsp.last_present_signal->past_last};
            if(coherent_&&!dedicated_data_gain_&&dsp.evm_revision!=evm_revision_)
                record_quality(support_,dsp.evm,measure);
        }
        if(measure&&dedicated_data_gain_&&dsp.data_gain)
            record_quality(dsp.data_gain->support,dsp.data_gain->evm,true);
        evm_revision_=dsp.evm_revision;
        erased_=dsp.erased_intervals;
        failed_=coding.ldpc_failed_frames;
    }

    std::optional<double> check() {
        if(released_)return {};
        const auto control=control_.lock();
        if(!control)return release_control();
        try {
            const auto before=control->gain_db();
            if(!before||!std::isfinite(*before))return release_control();
            if(!initial_db_)initial_db_=before;
            auto observation=take(control->attenuated_clip_level());
            if(!observation.acquired)observation.unity_db=control->capture_unity_gain_db();
            std::optional<double> initial_target;
            std::optional<double> maximum;
            const bool opening=observation.acquired||observation.fresh_signal||observation.fitting_opening||
                observation.preamble_seconds_remaining.has_value();
            if(!startup_checked_&&(opening||observation.samples>=256)) {
                startup_checked_=true;
                if(const auto limit=control->capture_maximum_gain_db();
                   !opening&&limit&&std::isfinite(*limit)&&*limit>=*before) {
                    maximum=limit;
                    policy_.enable_high_start();
                    // Project the measured peak to the proposed gain. Leave
                    // about 1.5 dB below the near-rail threshold for mixer
                    // rounding. Direct overload evidence takes precedence.
                    if(observation.peak<.60&&!observation.clipped_samples) {
                        const double safe=observation.peak>0.?
                            *before+20.*std::log10(.60/observation.peak):*limit;
                        initial_target=std::min(*limit,safe);
                    }
                }
            }
            const auto target=initial_target?initial_target:policy_.observe(observation,*before);
            if(target) {
                const bool preamble=!initial_target&&policy_.preamble_adjustment();
                if(preamble) {
                    // Loading the mixer state can wait in a driver. Recheck
                    // the capture frontier just before attempting a write.
                    std::lock_guard guard(mutex_);
                    if(preamble_seconds_left(Clock::now()).value_or(0.)<policy_.required_preamble_seconds()) {
                        policy_.abandon_preamble_trial();
                        return before;
                    }
                }
                auto after=std::optional<double>{};
                if(initial_target)after=control->set_gain_db(*target);
                else if(policy_.reducing_clipping())after=control->reduce_overload_db(*target);
                else if(policy_.restoration_already_at_target(*before))after=before;
                else if(policy_.fine_adjustment())
                    after=control->step_fine_gain_db(*target>*before?1:-1,preamble?.75:fine_limit_db_);
                else if(const auto limit=policy_.acquisition_limit_db())after=control->raise_acquisition_gain_db(*target,*limit);
                else after=control->set_gain_db(*target);
                if(!after||!std::isfinite(*after))return release_control();
                if(initial_target)started_high_=*after>=*maximum-.01;
                else policy_.applied(*before,*after);
                const bool changed=*after!=*before;
                if(changed)++adjustments_;
                if(changed||initial_target) {
                    std::lock_guard guard(mutex_);
                    // Exclude queued or device-buffered pre-change observations.
                    // The initial write can align the other channel without
                    // changing the first channel's reported dB.
                    // Receiver data keep their original physical coordinates.
                    const auto settle_seconds=std::max(preamble?.5:.25,gain_buffer_seconds_.value_or(0.));
                    settle_until_=queued_+static_cast<std::uint64_t>(std::ceil(settle_seconds*rate_));
                    if(preamble)preamble_changed_at_=Clock::now();
                    input_={};
                    energy_={};
                    rails_={};
                }
                return after;
            }
            return before;
        } catch(const std::exception&) {
            return release_control();
        }
    }

    // Read on the control worker that polls the hardware.
    std::optional<double> initial_db() const noexcept {return initial_db_;}
    std::uint64_t adjustments() const noexcept {return adjustments_;}
    CaptureGainReview review() const noexcept {return policy_.review();}
    std::string_view trial_status() const noexcept {
        return coherent_?policy_.trial_status():std::string_view{};
    }
    std::string_view preamble_trial_status() const noexcept {return policy_.preamble_trial_status();}
    std::string_view startup_status() const noexcept {
        const auto status=policy_.startup_status();
        return status.empty()&&started_high_?"Started at maximum capture volume":status;
    }

private:
    std::optional<double> release_control() noexcept {
        released_=true;
        policy_.control_lost();
        return {};
    }

    void record_quality(ReceivedSignalRange support,double evm,bool measure) {
        if(support.first>=support.past_last||support.past_last>processed_||
           support.past_last<=quality_support_.past_last||!std::isfinite(evm)||evm<=0.)return;
        quality_support_=support;
        // Delayed verification ages from publication. Level and gain
        // settling still refer to the waveform's physical PCM support.
        quality_published_at_=processed_;
        quality_rms_=measure?signal_rms(support):std::nullopt;
        quality_evm_=!measure||quality_rms_?std::optional{evm}:std::nullopt;
    }

    void record_signal_energy(std::span<const float> pcm) {
        auto tick=processed_;
        while(!pcm.empty()) {
            const auto offset=static_cast<std::size_t>(tick%rms_interval);
            auto& energy=signal_energy_[(tick/rms_interval)%signal_energy_.size()];
            if(!offset)energy={};
            const auto count=std::min(pcm.size(),rms_interval-offset);
            for(float sample:pcm.first(count)) {
                if(!std::isfinite(sample))continue;
                const double value=sample;
                energy.sum+=value;
                energy.squares+=value*value;
                ++energy.count;
            }
            tick+=count;
            pcm=pcm.subspan(count);
        }
    }

    std::optional<double> signal_rms(ReceivedSignalRange support) const {
        const auto first=(support.first+rms_interval-1)/rms_interval;
        const auto end=support.past_last/rms_interval;
        if(end<=first||support.past_last>processed_||processed_/rms_interval-first>=signal_energy_.size())
            return {};
        SignalEnergy total;
        for(auto i=first;i<end;++i) {
            const auto& part=signal_energy_[i%signal_energy_.size()];
            total.sum+=part.sum;
            total.squares+=part.squares;
            total.count+=part.count;
        }
        if(total.count<(support.past_last-support.first)/2)return {};
        const auto variance=(total.squares-total.sum*total.sum/total.count)/total.count;
        return variance>0.?std::optional{std::sqrt(variance)}:std::nullopt;
    }

    // Call under mutex_. Charge the latest delivered PCM, delivery age and
    // the provider's capture buffer with at least half a second of reserve.
    std::optional<double> preamble_seconds_left(Clock::time_point now) const {
        if(!gain_buffer_seconds_||!preamble_gain_||acquired_||fitting_opening_)return {};
        const auto frontier=std::max(queued_,processed_);
        const auto deadline=preamble_gain_->trial_end_sample;
        const auto age=std::chrono::duration<double>(now-queued_at_).count();
        if(frontier>=deadline)return {};
        if(age>.25||frontier-processed_>rate_/4)return 0.;
        return std::max(0.,static_cast<double>(deadline-frontier)/rate_-std::max(.5,*gain_buffer_seconds_)-age);
    }

    CaptureGainObservation take(std::optional<double> clip_level) {
        std::lock_guard guard(mutex_);
        auto value=input_;
        input_={};
        if(value.samples) {
            const auto dc=energy_.sum*energy_.sum/value.samples;
            const auto variance=energy_.squares-dc;
            if(variance>0.) {
                value.rms=std::sqrt(variance/value.samples);
                value.lag_correlation=std::max(std::abs(energy_.lag1-dc),std::abs(energy_.lag2-dc))/variance;
                value.band_motion=energy_.reference_motion/variance;
                value.band_motion_rms=std::sqrt(energy_.motion_at_48khz/value.samples);
            }
        }
        energy_={};
        value.acquired=acquired_;
        value.fitting_opening=fitting_opening_;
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
        const auto now=Clock::now();
        value.preamble_seconds_remaining=preamble_seconds_left(now);
        value.preamble_comparison_timed_out=preamble_changed_at_&&now-*preamble_changed_at_>=std::chrono::seconds(1);
        if(previous_monitor_frontier_>=settle_until_&&value.preamble_seconds_remaining.value_or(0.)>0.&&
           preamble_gain_->support.past_last>reported_preamble_&&
           preamble_gain_->support.first>=reported_preamble_&&
           preamble_gain_->support.first>=settle_until_&&
           preamble_gain_->support.past_last<=processed_&&
           processed_-preamble_gain_->support.past_last<=rate_/4) {
            value.preamble_evm=preamble_gain_->evm;
            reported_preamble_=preamble_gain_->support.past_last;
        }
        previous_monitor_frontier_=queued_;
        if(processed_>=settle_until_&&processed_+rate_/4>=queued_) {
            // Reusing the last displayed EVM would turn one observation into
            // arbitrarily many measurements and hide loss of the live lock.
            if(support_.past_last>reported_support_&&support_.first>=settle_until_&&
               support_.past_last+rate_>=processed_) {
                value.fresh_signal=true;
                reported_support_=support_.past_last;
            }
            if(gain_buffer_seconds_&&quality_support_.past_last>reported_quality_&&
               quality_support_.first>=settle_until_&&quality_support_.past_last+rate_>=processed_&&
               processed_-quality_published_at_<=rate_/4) {
                value.fresh_signal=true;
                value.evm=quality_evm_;
                value.quality_rms=quality_rms_;
                reported_quality_=quality_support_.past_last;
            }
        }
        previous_erased_=erased_;
        previous_failed_=failed_;
        return value;
    }

    std::weak_ptr<audio::CaptureGain> control_;
    const std::uint32_t rate_;
    const bool coherent_;
    const double fine_limit_db_;
    const std::optional<double> gain_buffer_seconds_;
    const bool dedicated_data_gain_;
    bool released_=false,started_high_=false,startup_checked_=false;
    std::optional<double> initial_db_;
    std::uint64_t adjustments_=0;
    CaptureGainPolicy policy_;
    execution::Mutex mutex_;
    CaptureGainObservation input_;
    Energy energy_;
    bool acquired_=false,fitting_opening_=false;
    std::array<RepeatedPeak,2> rails_{};
    std::uint64_t queued_=0,processed_=0,settle_until_=0,reported_support_=0,reported_quality_=0,quality_published_at_=0;
    Clock::time_point queued_at_{};
    std::optional<Clock::time_point> preamble_changed_at_;
    std::optional<PreambleGainEvidence> preamble_gain_;
    std::uint64_t reported_preamble_=0,previous_monitor_frontier_=0;
    std::uint64_t evm_revision_=0;
    std::uint64_t erased_=0,failed_=0,previous_erased_=0,previous_failed_=0;
    ReceivedSignalRange support_{0,0},quality_support_{0,0};
    std::optional<double> quality_evm_,quality_rms_;
    std::vector<SignalEnergy> signal_energy_;
};

} // namespace datapump::fast::detail
