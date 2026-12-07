#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>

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
    double rms=0.,lag_correlation=0.;
    std::optional<double> unity_db{};
    bool acquired=false,fitting_opening=false;
    std::optional<double> preamble_seconds_remaining{},preamble_evm{};
    bool preamble_comparison_timed_out=false;
};

// Poll at the session's 100 ms monitor cadence. Every proposed change must be
// followed by applied(), including a hardware-quantized no-op. The capture
// provider owns the gain lease and restores its original value when it closes.
class CaptureGainPolicy {
public:
    std::optional<double> observe(const CaptureGainObservation& input,double current_db) {
        if(pending_!=Adjustment::none||!std::isfinite(current_db))return {};
        if(!acquired_&&(input.acquired||input.fresh_signal)) {
            acquired_=true;
            baseline_={};
        }
        const bool preamble=!acquired_&&!input.fitting_opening&&input.preamble_seconds_remaining.has_value();
        if(preamble&&!preamble_seen_) {
            preamble_seen_=true;
            startup_limited_=true;
            quiet_after_limit_=weak_slices_=0;
        }
        if(trial_&&trial_->preamble&&
            (!preamble||*input.preamble_seconds_remaining<minimum_reverse_seconds)) {
            // A late reversal would be another coarse hardware step in the
            // final fit or DATA. Preserve the current level for that fit.
            abandon_preamble_trial();
        }
        const bool receiver_errors=input.erased_intervals||input.failed_frames;
        const bool overload=input.samples>=256&&
            input.clipped_samples>=std::max<std::uint64_t>(3,input.samples/5000);
        if(settling_) {
            --settling_;
            if(trial_&&overload&&current_db<trial_->before_db) {
                // Preserve attenuation if the input still clips. Increasing
                // gain back to the reference would undo clipping protection.
                quality_status()="Gain trial ended by clipping";
                if(!trial_->preamble)trial_rejected_=true;
                trial_.reset();
            } else if(trial_&&(overload||receiver_errors))trial_->had_errors=true;
            return {};
        }

        const bool severe=overload&&input.clipped_samples>=input.samples/20;
        const bool high_level=input.samples>=256&&
            input.near_peak_samples>=std::max<std::uint64_t>(4,input.samples/100);
        high_slices_=high_level?std::min(2U,high_slices_+1):0;
        const unsigned protection=severe?3U:overload?2U:
            (high_slices_==2&&!acquired_&&!input.fitting_opening&&!preamble)?1U:0U;
        if(protection>limited_protection_) {
            const double step=severe?6.:overload?3.:1.5;
            auto target=current_db-step;
            // An overload during a trial overrides the previous experiment.
            if(trial_)target=std::min(target,trial_->before_db);
            pending_protection_=protection;
            startup_limited_=true;
            quiet_after_limit_=0;
            return request(Adjustment::protect,target);
        }
        if(!acquired_&&!preamble) {
            if(input.fitting_opening) {weak_slices_=0;return {};}
            return startup(input,current_db);
        }

        const double evm=preamble?input.preamble_evm.value_or(0.):input.fresh_signal?input.evm.value_or(0.):0.;
        const bool quality=input.samples&&evm>0.&&evm<=1.&&input.peak>0.&&input.peak<=1.;
        if(trial_) {
            ++trial_->slices;
            if(receiver_errors||trial_->had_errors) {
                quality_status()="Gain trial ended after reception degraded";
                return request(Adjustment::restore,trial_->before_db);
            }
            if(trial_->preamble?input.preamble_comparison_timed_out||trial_->slices>=8:trial_->slices>=25) {
                quality_status()="Insufficient comparable symbol-error samples";
                return request(Adjustment::restore,trial_->before_db);
            }
            if(quality) {
                const double gain_ratio=std::pow(10.,(current_db-trial_->before_db)/20.);
                const double equivalent_peak=input.peak/gain_ratio;
                if(equivalent_peak>=trial_->reference_peak*.80&&equivalent_peak<=trial_->reference_peak*1.25) {
                    trial_->result.add(evm,input.peak);
                    if(evm<trial_->reference_evm*(1.-trial_->margin/2.))++trial_->better;
                }
            }
            if(trial_->result.slices<quality_slices)return {};
            const double threshold=trial_->reference_evm*(1.-trial_->margin);
            // Short keyed training fits can vary more than an adjacent gain
            // step changes the residual. Require separation of the complete
            // sets, so one favorable fit cannot decide the hardware gain.
            const bool improved=trial_->preamble?
                std::ranges::max(trial_->result.errors)<threshold:
                trial_->better>=2&&trial_->result.mean_evm()<threshold;
            if(!improved) {
                quality_status()="No clear symbol-error improvement";
                return request(Adjustment::restore,trial_->before_db);
            }
            quality_status()="Gain step reduced symbol error";
            if(!trial_->preamble)probe_pause_=30;
            trial_.reset();
            return {};
        }

        if(preamble) {
            if(preamble_trial_spent_||*input.preamble_seconds_remaining<minimum_start_seconds) {
                baseline_={};
                return {};
            }
        } else {
            // A new, sustained loss of verified signal starts a fresh DATA
            // opportunity. Short holes must not cause gain pumping.
            unverified_slices_=input.fresh_signal?0U:std::min(20U,unverified_slices_+1);
            if(unverified_slices_==20)trial_rejected_=false;
            if(probe_pause_) {--probe_pause_;return {};}
        }
        // Three comparable observations must fit within 1.5 s, even if the
        // receiver still verifies data without reporting usable quality.
        if((baseline_.slices&&++baseline_.elapsed>=15)||receiver_errors)baseline_={};
        if(!quality||receiver_errors||(!preamble&&trial_rejected_)||high_level)return {};
        baseline_.add(evm,input.peak);
        if(baseline_.slices<quality_slices)return {};
        const auto baseline=baseline_;
        baseline_={};
        if(baseline.peak>.70)return {};

        // The low threshold leaves room for a quantized step and level
        // transients. At higher peaks, try less input gain to check distortion.
        const double reference=preamble?std::ranges::min(baseline.errors):baseline.median_evm();
        trial_=Trial{current_db,reference,baseline.peak};
        trial_->preamble=preamble;
        preamble_trial_spent_|=preamble;
        return request(Adjustment::trial,current_db+(baseline.peak<=.50?.75:-.75));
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
        if(adjustment==Adjustment::startup) {
            startup_limited_=!changed;
            if(!changed)quiet_after_limit_=0;
            if(!changed||actual_db-old_db<6.)level_before_rise_.reset();
            return;
        }
        if(adjustment==Adjustment::trial&&changed) {
            // The ideal converter-limited EVM changes by the inverse linear
            // gain. A trial need only resolve half that change, with a small
            // floor to keep very fine steps from chasing fit jitter.
            trial_->margin=std::max(.02,.5*(1.-std::pow(10.,-std::abs(old_db-actual_db)/20.)));
            return;
        }
        if(adjustment==Adjustment::protect) {
            if(!changed)limited_protection_=pending_protection_;
            if(trial_) {
                quality_status()="Gain trial ended by overload protection";
                if(!trial_->preamble)trial_rejected_=true;
            }
        } else {
            if(adjustment==Adjustment::trial)quality_status()="No safe hardware gain step";
            if(adjustment==Adjustment::restore&&!changed)quality_status()="Could not reverse gain trial";
            if(!trial_->preamble)trial_rejected_=true;
        }
        trial_.reset();
    }

    bool reducing_clipping() const noexcept {
        return pending_==Adjustment::protect&&pending_protection_>=2;
    }
    bool fine_adjustment() const noexcept {
        return pending_==Adjustment::trial||pending_==Adjustment::restore;
    }
    bool preamble_adjustment() const noexcept {return fine_adjustment()&&trial_&&trial_->preamble;}
    double required_preamble_seconds() const noexcept {
        return pending_==Adjustment::trial?minimum_start_seconds:minimum_reverse_seconds;
    }
    void abandon_preamble_trial() noexcept {
        if(!trial_||!trial_->preamble)return;
        if(preamble_adjustment())pending_=Adjustment::none;
        trial_.reset();
        baseline_={};
        startup_limited_=true;
        quiet_after_limit_=0;
        preamble_trial_status_="Gain held for final preamble fit";
    }
    std::optional<double> acquisition_limit_db() const noexcept {
        return pending_==Adjustment::startup?acquisition_limit_db_:std::nullopt;
    }
    std::string_view trial_status() const noexcept {return trial_status_;}
    std::string_view preamble_trial_status() const noexcept {return preamble_trial_status_;}

private:
    static constexpr unsigned quality_slices=3;
    // Allow one 1 s comparison and .35 s for a possible reversal/settling.
    static constexpr double minimum_reverse_seconds=.35;
    static constexpr double minimum_start_seconds=1.+minimum_reverse_seconds;
    enum class Adjustment { none, protect, startup, trial, restore };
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
        double margin=0.;
        Reference result{};
        unsigned slices=0,better=0;
        bool had_errors=false,preamble=false;
    };

    std::string_view& quality_status() noexcept {
        return trial_->preamble?preamble_trial_status_:trial_status_;
    }

    std::optional<double> startup(const CaptureGainObservation& input,double current_db) {
        if(input.samples<256)return {};
        if(!initial_db_)initial_db_=current_db;
        const double rms_floor=12./32768.;
        const double rms_db=20.*std::log10(std::max(input.rms,1./32768.))-current_db;
        // For uncorrelated noise, a normalized lag correlation has a
        // sampling error of order 1/sqrt(N). Either colored energy or a
        // rise over previously observed ambient can justify level recovery.
        const bool structured=input.lag_correlation>6./std::sqrt(static_cast<double>(input.samples));
        const bool above_ambient=ambient_db_&&rms_db>*ambient_db_+6.;
        if((!structured&&!above_ambient)||input.rms<rms_floor)
            ambient_db_=std::min(ambient_db_.value_or(rms_db),rms_db);
        const bool sustained=input.rms>=rms_floor&&input.peak<=8.*input.rms;
        const bool candidate=sustained&&(structured||above_ambient);
        if(startup_limited_) {
            // A loud sound before synchronization must not disable gain
            // recovery for the next opening. Require a separate quiet period
            // and a corroborated new signal, without raising during that gap.
            if(!candidate&&input.peak<=.20) {
                quiet_after_limit_=std::min(6U,quiet_after_limit_+1);
                return {};
            }
            if(quiet_after_limit_<6||!candidate||!structured||!above_ambient) {
                quiet_after_limit_=0;
                return {};
            }
            startup_limited_=false;
            tracks_gain_=false;
            level_before_rise_.reset();
        }
        if(level_before_rise_) {
            tracks_gain_=sustained&&structured&&std::abs(rms_db-*level_before_rise_)<=3.;
            level_before_rise_.reset();
        }
        if(!candidate)tracks_gain_=false;
        const auto unity=input.unity_db.value_or(*initial_db_);
        const auto cold_ceiling=std::max(*initial_db_,unity)+18.;
        // A settled increase of at least 6 dB that moves the observed level
        // with the hardware (within 3 dB) distinguishes scalable input from
        // a fixed converter floor even when we never sampled an idle gap.
        const bool confirmed_input=structured&&(above_ambient||tracks_gain_);
        const auto ceiling=candidate?(confirmed_input?current_db+12.:cold_ceiling):unity;
        if(input.peak>.20||current_db>=ceiling||(!candidate&&!input.unity_db)) {
            weak_slices_=0;
            return {};
        }
        if(++weak_slices_<2)return {};
        weak_slices_=0;
        if(candidate&&structured)level_before_rise_=rms_db;
        // Target .4 FS for the ordinary volume. If that stage has reached
        // its limit, a coarse preamp step on a confirmed input may use up
        // to .55 FS. That still leaves over 5 dB of absolute headroom.
        const auto peak=std::max(input.peak,1./32768.);
        const auto headroom=20.*std::log10(.40/peak);
        acquisition_limit_db_=confirmed_input?
            std::optional{current_db+std::min(12.,20.*std::log10(.55/peak))}:std::nullopt;
        return request(Adjustment::startup,std::min(ceiling,current_db+std::min(12.,headroom)));
    }

    double request(Adjustment adjustment,double target) {
        pending_=adjustment;
        return target;
    }

    Reference baseline_;
    std::optional<Trial> trial_;
    std::string_view trial_status_,preamble_trial_status_;
    std::optional<double> initial_db_,ambient_db_,level_before_rise_,acquisition_limit_db_;
    Adjustment pending_=Adjustment::none;
    unsigned settling_=0,high_slices_=0,unverified_slices_=0;
    unsigned limited_protection_=0,pending_protection_=0;
    unsigned weak_slices_=0,quiet_after_limit_=0,probe_pause_=0;
    bool trial_rejected_=false,acquired_=false,startup_limited_=false,tracks_gain_=false;
    bool preamble_seen_=false,preamble_trial_spent_=false;
};

} // namespace datapump::fast::detail
