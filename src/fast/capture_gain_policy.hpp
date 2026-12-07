#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

namespace datapump::fast::detail {

// One new provider-rate PCM slice and the receiver evidence available in it.
// Level counts use |PCM| >= .70 and >= .998 respectively. EVM is a linear
// amplitude ratio from a new, verified observation at the current gain.
struct CaptureGainObservation {
    std::uint64_t samples=0,near_peak_samples=0,clipped_samples=0;
    double peak=0.;
    bool fresh_signal=false;
    std::optional<double> evm{};
    std::uint64_t erased_intervals=0,failed_frames=0;
};

// Poll at the session's 100 ms monitor cadence. Every proposed change must be
// followed by applied(), including a hardware-quantized no-op. The capture
// provider owns the gain lease and restores its original value when it closes.
class CaptureGainPolicy {
public:
    std::optional<double> observe(const CaptureGainObservation& input,double current_db) {
        if(pending_!=Adjustment::none||!std::isfinite(current_db))return {};
        const bool receiver_errors=input.erased_intervals||input.failed_frames;
        const bool overload=input.samples>=256&&
            input.clipped_samples>=std::max<std::uint64_t>(3,input.samples/5000);
        if(settling_) {
            --settling_;
            if(trial_&&overload&&current_db<trial_->before_db) {
                // Preserve attenuation if the input still clips. Increasing
                // gain back to the reference would undo clipping protection.
                trial_.reset();
                trial_rejected_=true;
            } else if(trial_&&(overload||receiver_errors))trial_->had_errors=true;
            return {};
        }

        const bool severe=overload&&input.clipped_samples>=input.samples/20;
        const bool high_level=input.samples>=256&&
            input.near_peak_samples>=std::max<std::uint64_t>(4,input.samples/100);
        high_slices_=high_level?std::min(2U,high_slices_+1):0;
        const unsigned protection=severe?3U:overload?2U:high_slices_==2?1U:0U;
        if(protection>limited_protection_) {
            const double step=severe?6.:overload?3.:1.5;
            auto target=current_db-step;
            // An overload during a trial overrides the previous experiment.
            if(trial_)target=std::min(target,trial_->before_db);
            pending_protection_=protection;
            return request(Adjustment::protect,target);
        }

        const bool quality=input.samples&&input.fresh_signal&&input.evm&&
            *input.evm>0.&&*input.evm<=1.&&input.peak>0.&&input.peak<=1.;
        if(trial_) {
            ++trial_->slices;
            if(receiver_errors||trial_->had_errors||trial_->slices>=25)
                return request(Adjustment::restore,trial_->before_db);
            if(quality) {
                const double gain_ratio=std::pow(10.,(current_db-trial_->before_db)/20.);
                const double equivalent_peak=input.peak/gain_ratio;
                if(equivalent_peak>=trial_->reference_peak*.80&&equivalent_peak<=trial_->reference_peak*1.25) {
                    trial_->result.add(*input.evm,input.peak);
                    if(*input.evm<trial_->reference_evm*.93)++trial_->better;
                }
            }
            if(trial_->result.slices<quality_slices)return {};
            if(trial_->better<2||trial_->result.mean_evm()>=trial_->reference_evm*.90)
                return request(Adjustment::restore,trial_->before_db);
            trial_.reset();
            return {};
        }

        // A new, sustained loss of verified signal starts a fresh opportunity.
        // Short holes leave a rejected trial latched to avoid gain pumping.
        unverified_slices_=input.fresh_signal?0U:std::min(20U,unverified_slices_+1);
        if(unverified_slices_==20)trial_rejected_=false;
        // Three comparable observations must fit within 1.5 s, even if the
        // receiver still verifies data without reporting usable quality.
        if((baseline_.slices&&++baseline_.elapsed>=15)||receiver_errors)baseline_={};
        if(!quality||receiver_errors||trial_rejected_||high_level)return {};
        baseline_.add(*input.evm,input.peak);
        if(baseline_.slices<quality_slices)return {};
        const double step=baseline_.peak<=.40?1.5:
            baseline_.peak>=.55&&baseline_.peak<=.70?-1.5:0.;
        const auto baseline=baseline_;
        baseline_={};
        if(step==0.)return {};

        // The low threshold leaves room for a quantized step and level
        // transients. At higher peaks, try less input gain to check distortion.
        trial_=Trial{current_db,baseline.median_evm(),baseline.peak};
        return request(Adjustment::trial,current_db+step);
    }

    void applied(double old_db,double actual_db) {
        const auto adjustment=pending_;
        pending_=Adjustment::none;
        if(adjustment==Adjustment::none)return;
        const bool changed=std::isfinite(actual_db)&&std::abs(old_db-actual_db)>.01;

        if(changed) {
            settling_=3;
            high_slices_=0;
            limited_protection_=0;
            baseline_={};
        }
        if(adjustment==Adjustment::trial&&changed)return;
        if(adjustment==Adjustment::protect) {
            if(!changed)limited_protection_=pending_protection_;
            trial_rejected_=trial_rejected_||bool(trial_);
        } else {
            trial_rejected_=true;
        }
        trial_.reset();
    }

    bool reducing_clipping() const noexcept {
        return pending_==Adjustment::protect&&pending_protection_>=2;
    }

private:
    static constexpr unsigned quality_slices=3;
    enum class Adjustment { none, protect, trial, restore };
    struct Reference {
        std::array<double,quality_slices> errors{};
        double peak=0.;
        unsigned slices=0,elapsed=0;

        void add(double error,double observed_peak) {
            errors[slices++]=error;
            peak=std::max(peak,observed_peak);
        }
        double median_evm() const {
            auto ordered=errors;
            std::ranges::sort(ordered);
            return ordered[quality_slices/2];
        }
        double mean_evm() const {
            double sum=0.;
            for(const auto error:errors)sum+=error;
            return sum/quality_slices;
        }
    };
    struct Trial {
        double before_db,reference_evm,reference_peak;
        Reference result{};
        unsigned slices=0,better=0;
        bool had_errors=false;
    };

    double request(Adjustment adjustment,double target) {
        pending_=adjustment;
        return target;
    }

    Reference baseline_;
    std::optional<Trial> trial_;
    Adjustment pending_=Adjustment::none;
    unsigned settling_=0,high_slices_=0,unverified_slices_=0;
    unsigned limited_protection_=0,pending_protection_=0;
    bool trial_rejected_=false;
};

} // namespace datapump::fast::detail
