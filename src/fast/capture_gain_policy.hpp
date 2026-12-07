#pragma once

#include "datapump/fast/session.hpp"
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
    // First-difference power relative to AC power, in units of a 180 Hz tone.
    std::optional<double> band_motion{};
    // First-difference RMS, normalized to the 48 kHz reference sample rate.
    std::optional<double> band_motion_rms{};
    // DC-removed RMS over the input support that produced the DATA EVM.
    std::optional<double> quality_rms{};
};

// Poll at the session's 100 ms monitor cadence. Every proposed change must be
// followed by applied(), including a hardware-quantized no-op. The capture
// provider owns the gain lease and restores its original value when it closes.
class CaptureGainPolicy {
public:
    explicit CaptureGainPolicy(bool high_start=false,std::optional<double> ambient_target_dbfs={})
        :ambient_target_dbfs_(ambient_target_dbfs),high_start_(high_start) {}

    void enable_high_start() noexcept {high_start_=true;}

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
            reset_ambient_observations();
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
                report_trial("Gain trial ended by clipping",CaptureGainSeverity::inconclusive);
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
            reset_ambient_observations();
            waiting_for_band_motion_=false;
            return request(Adjustment::protect,target);
        }
        if(!acquired_&&!preamble) {
            if(input.fitting_opening) {weak_slices_=0;reset_ambient_observations();return {};}
            return startup(input,current_db);
        }

        const double evm=preamble?input.preamble_evm.value_or(0.):input.fresh_signal?input.evm.value_or(0.):0.;
        const bool quality=input.samples&&evm>0.&&evm<=1.&&input.peak>0.&&input.peak<=1.;
        const double rms=input.quality_rms.value_or(0.);
        const bool matched_rms=!preamble&&rms>0.&&rms<=1.;
        const double level=matched_rms?rms:input.peak;
        if(trial_) {
            ++trial_->slices;
            if(receiver_errors||trial_->had_errors) {
                return restore_trial("Previous gain restored (reception degraded during gain trial)",
                    CaptureGainSeverity::inconclusive);
            }
            if(trial_->preamble?input.preamble_comparison_timed_out||trial_->slices>=8:trial_->slices>=25) {
                return restore_trial("Previous gain restored (too few comparable symbol-error samples)",
                    CaptureGainSeverity::inconclusive);
            }
            if(quality&&matched_rms==trial_->uses_matched_rms) {
                const double gain_ratio=std::pow(10.,(current_db-trial_->before_db)/20.);
                const double equivalent_level=level/gain_ratio;
                if(equivalent_level>=trial_->reference_level*.80&&equivalent_level<=trial_->reference_level*1.25) {
                    trial_->result.add(evm,level,input.peak);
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
                return restore_trial("Previous gain restored (no clear symbol-error improvement)");
            }
            report_trial("Gain step reduced symbol error");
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
        // A peak can authorize headroom but is not comparable to an RMS.
        // Once matched measurements arrive, keep the entire baseline in RMS.
        if(baseline_.uses_matched_rms&&!matched_rms)return {};
        if(matched_rms&&!baseline_.uses_matched_rms) {
            baseline_={};
            baseline_.uses_matched_rms=true;
        }
        baseline_.add(evm,level,input.peak);
        if(baseline_.slices<quality_slices)return {};
        const auto baseline=baseline_;
        baseline_={};
        if(baseline.peak>.70)return {};

        // The low threshold leaves room for a quantized step and level
        // transients. At higher peaks, try less input gain to check distortion.
        const double reference=preamble?std::ranges::min(baseline.errors):median(baseline.errors);
        const double reference_level=preamble?baseline.peak:median(baseline.levels);
        trial_=Trial{current_db,reference,reference_level};
        trial_->uses_matched_rms=baseline.uses_matched_rms;
        trial_->preamble=preamble;
        preamble_trial_spent_|=preamble;
        return request(Adjustment::trial,current_db+(baseline.peak<=.50?.75:-.75));
    }

    void applied(double old_db,double actual_db) {
        const auto adjustment=pending_;
        pending_=Adjustment::none;
        if(adjustment==Adjustment::none)return;
        const bool changed=std::isfinite(actual_db)&&std::abs(old_db-actual_db)>gain_readback_tolerance_db;

        if(changed) {
            settling_=3;
            high_slices_=0;
            limited_protection_=0;
            baseline_={};
            ambient_trim_limited_target_.reset();
            reset_ambient_observations();
            waiting_for_band_motion_=false;
        }
        if(adjustment==Adjustment::ambient_trim) {
            if(changed) {
                startup_status_="Lowered idle gain";
                idle_input_ceiling_dbfs_=ambient_trim_upper_dbfs_;
            }
            else ambient_trim_limited_target_=ambient_trim_target_;
            return;
        }
        if(adjustment==Adjustment::startup||adjustment==Adjustment::startup_needs_band_motion) {
            waiting_for_band_motion_=!changed&&adjustment==Adjustment::startup_needs_band_motion;
            startup_limited_=!changed&&!waiting_for_band_motion_;
            if(!changed)quiet_after_limit_=0;
            if(!changed||actual_db-old_db<6.)level_before_rise_.reset();
            if(changed&&actual_db>old_db)idle_input_ceiling_dbfs_.reset();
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
            if(!changed&&pending_protection_>=2)
                note_review("Input gain could not reduce clipping",CaptureGainSeverity::failure);
            if(trial_) {
                report_trial("Gain trial ended by overload protection",CaptureGainSeverity::inconclusive);
                if(!trial_->preamble)trial_rejected_=true;
            }
        } else {
            if(adjustment==Adjustment::trial)
                report_trial("Gain held at hardware limit",CaptureGainSeverity::inconclusive);
            if(adjustment==Adjustment::restore) {
                if(at_gain(actual_db,trial_->before_db))report_trial(trial_->restored_status,trial_->restored_severity);
                else report_trial("Could not restore previous input gain",CaptureGainSeverity::failure);
            }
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
    bool restoration_already_at_target(double actual_db) const noexcept {
        return pending_==Adjustment::restore&&at_gain(actual_db,trial_->before_db);
    }
    void control_lost() noexcept {
        if(trial_)
            report_trial(pending_==Adjustment::restore?"Previous input gain could not be verified":
                "Gain trial ended when input control became unavailable",CaptureGainSeverity::failure);
        else note_review("Automatic input gain control became unavailable",CaptureGainSeverity::failure);
        trial_.reset();
        pending_=Adjustment::none;
    }
    bool preamble_adjustment() const noexcept {return fine_adjustment()&&trial_&&trial_->preamble;}
    double required_preamble_seconds() const noexcept {
        return pending_==Adjustment::trial?minimum_start_seconds:minimum_reverse_seconds;
    }
    void abandon_preamble_trial() noexcept {
        if(!trial_||!trial_->preamble)return;
        if(preamble_adjustment())pending_=Adjustment::none;
        report_trial("Gain held for final preamble fit",CaptureGainSeverity::inconclusive);
        trial_.reset();
        baseline_={};
        startup_limited_=true;
        quiet_after_limit_=0;
    }
    std::optional<double> acquisition_limit_db() const noexcept {
        return pending_==Adjustment::startup?acquisition_limit_db_:std::nullopt;
    }
    std::string_view trial_status() const noexcept {return trial_status_;}
    std::string_view preamble_trial_status() const noexcept {return preamble_trial_status_;}
    std::string_view startup_status() const noexcept {return startup_status_;}
    CaptureGainReview review() const noexcept {return review_;}

private:
    static constexpr unsigned quality_slices=3;
    static constexpr double gain_readback_tolerance_db=.01;
    static constexpr double idle_gain_cap_db=26.;
    static constexpr double idle_gain_deadband_db=1.;
    // Allow one 1 s comparison and .35 s for a possible reversal/settling.
    static constexpr double minimum_reverse_seconds=.35;
    static constexpr double minimum_start_seconds=1.+minimum_reverse_seconds;
    enum class Adjustment { none, protect, ambient_trim, startup, startup_needs_band_motion, trial, restore };
    static bool at_gain(double actual_db,double target_db) noexcept {
        return std::abs(actual_db-target_db)<=gain_readback_tolerance_db;
    }
    static double median(std::array<double,quality_slices> values) {
        std::ranges::sort(values);
        return values[quality_slices/2];
    }
    struct Reference {
        std::array<double,quality_slices> errors{},levels{};
        double peak=0.;
        unsigned slices=0,elapsed=0;
        bool uses_matched_rms=false;

        void add(double error,double level,double observed_peak) {
            errors[slices]=error;
            levels[slices++]=level;
            peak=std::max(peak,observed_peak);
        }
        double mean_evm() const {
            double sum=0.;
            for(const auto error:errors)sum+=error;
            return sum/quality_slices;
        }
    };
    struct Trial {
        double before_db,reference_evm,reference_level;
        double margin=0.;
        Reference result{};
        std::string_view restored_status{};
        CaptureGainSeverity restored_severity=CaptureGainSeverity::none;
        unsigned slices=0,better=0;
        bool had_errors=false,preamble=false,uses_matched_rms=false;
    };

    void note_review(std::string_view reason,CaptureGainSeverity severity,bool preamble=false) noexcept {
        if(severity>review_.severity)review_={severity,reason,preamble};
    }

    void report_trial(std::string_view status,CaptureGainSeverity severity=CaptureGainSeverity::none) noexcept {
        (trial_->preamble?preamble_trial_status_:trial_status_)=status;
        note_review(status,severity,trial_->preamble);
    }

    std::optional<double> restore_trial(std::string_view restored_status,
                                       CaptureGainSeverity severity=CaptureGainSeverity::none) noexcept {
        trial_->restored_status=restored_status;
        trial_->restored_severity=severity;
        return request(Adjustment::restore,trial_->before_db);
    }

    void reset_ambient_observations() {
        ambient_trim_slices_=0;
        idle_cap_levels_={};
        idle_cap_next_=0;
    }

    std::optional<double> trim_ambient(const CaptureGainObservation& input,double current_db,
                                       double level_dbfs,bool clear_idle,bool very_low_colored_floor) {
        if(!input.unity_db||!std::isfinite(*input.unity_db)) {
            reset_ambient_observations();
            return {};
        }
        const auto input_level=level_dbfs-current_db;
        idle_cap_levels_[idle_cap_next_]=clear_idle||very_low_colored_floor?std::optional{input_level}:std::nullopt;
        idle_cap_next_=(idle_cap_next_+1)%idle_cap_levels_.size();
        double upper=input_level;
        if(clear_idle) {
            if(!ambient_trim_slices_||std::abs(input_level-ambient_trim_reference_)>3.) {
                ambient_trim_reference_=ambient_trim_upper_=input_level;
                ambient_trim_slices_=1;
            } else {
                ambient_trim_upper_=std::max(ambient_trim_upper_,input_level);
                ambient_trim_slices_=std::min(6U,ambient_trim_slices_+1);
            }
            if(ambient_trim_slices_<6)return {};
            upper=ambient_trim_upper_;
        } else {
            ambient_trim_slices_=0;
            if(!very_low_colored_floor)return {};
            // This only qualifies the relative cap. Allow two brief idle
            // fluctuations while requiring the current level to agree.
            unsigned observations=0;
            for(const auto& level:idle_cap_levels_) {
                if(!level||std::abs(*level-input_level)>3.)continue;
                ++observations;
                upper=std::max(upper,*level);
            }
            if(observations<6)return {};
        }

        // At fixed upstream boost, +26 dB ordinary gain allows at most
        // that increase over the local unity noise on a linear path. For
        // profiles with an observed reference, also limit settled PCM RMS.
        const auto unity=*input.unity_db;
        auto floor=unity;
        auto target=unity+idle_gain_cap_db;
        if(clear_idle&&ambient_target_dbfs_) {
            target=std::min(target,current_db+*ambient_target_dbfs_-level_dbfs);
            // Some hardware exposes attenuation only, with its maximum at
            // unity. Allow a small backoff for genuinely excessive idle RMS.
            if(level_dbfs+unity-current_db>*ambient_target_dbfs_+6.)floor-=6.;
        }
        target=std::max({target,floor,current_db-6.});
        const auto settled_upper_dbfs=upper+current_db;
        if(current_db-target<idle_gain_deadband_db||
           (ambient_trim_limited_target_&&std::abs(target-*ambient_trim_limited_target_)<idle_gain_deadband_db)) {
            // A settled floor can fall even when the mixer is already at the
            // right step. Renew the hold only after another qualified group.
            if(idle_input_ceiling_dbfs_&&
               std::abs(settled_upper_dbfs-*idle_input_ceiling_dbfs_)>=idle_gain_deadband_db) {
                idle_input_ceiling_dbfs_=settled_upper_dbfs;
                reset_ambient_observations();
            }
            return {};
        }
        ambient_trim_upper_dbfs_=settled_upper_dbfs;
        ambient_trim_target_=target;
        return request(Adjustment::ambient_trim,target);
    }

    std::optional<double> startup(const CaptureGainObservation& input,double current_db) {
        if(input.samples<256) {
            reset_ambient_observations();
            return {};
        }
        if(!initial_db_)initial_db_=current_db;
        const double rms_floor=12./32768.;
        const double level_dbfs=20.*std::log10(std::max(input.rms,1./32768.));
        const double rms_db=level_dbfs-current_db;
        // For uncorrelated noise, a normalized lag correlation has a
        // sampling error of order 1/sqrt(N). Either colored energy or a
        // rise over previously observed ambient can justify level recovery.
        const bool structured=input.lag_correlation>6./std::sqrt(static_cast<double>(input.samples));
        // Low-frequency input startup bias can be both strong and highly
        // correlated. Its level alone doesn't corroborate a weak opening.
        const bool has_band_motion=!high_start_||!input.band_motion||*input.band_motion>=1.;
        const bool low_motion=high_start_&&input.band_motion&&*input.band_motion<=.25;
        const bool normalized_rise=has_band_motion&&ambient_db_&&rms_db>*ambient_db_+6.;
        // After an idle reduction the preceding upper raw level still
        // bounds both input-referred noise and a downstream converter floor.
        const bool above_ambient=has_band_motion&&(idle_input_ceiling_dbfs_?
            level_dbfs>*idle_input_ceiling_dbfs_+6.:normalized_rise);
        const bool idle_candidate=high_start_&&!preamble_seen_&&!above_ambient&&input.peak<=.20&&
            input.peak<=8.*input.rms;
        // A normalized rise can mean that attenuation failed to lower the
        // converter floor. Stop absolute trim even if the raw RMS still
        // gives no reason to raise gain again.
        const bool clear_idle=idle_candidate&&!normalized_rise&&
            (low_motion||input.lag_correlation<=3./std::sqrt(static_cast<double>(input.samples)));
        // Very quiet broadband hardware noise can still have significant lag.
        // Limit this weaker evidence to the unity-relative cap, at levels
        // within 12 dB of the acquisition floor. Also require less than half
        // the profile ambient amplitude when a reference is available.
        // For a single tone, max(|r1|, |r2|) >= .5.
        const bool near_idle_gain_cap=input.unity_db&&std::isfinite(*input.unity_db)&&
            current_db>=*input.unity_db+idle_gain_cap_db-idle_gain_deadband_db;
        const bool very_low_colored_floor=idle_candidate&&!clear_idle&&near_idle_gain_cap&&
            input.band_motion&&input.rms<=4.*rms_floor&&
            (!ambient_target_dbfs_||level_dbfs<=*ambient_target_dbfs_-6.)&&input.lag_correlation<.45;
        if(((!structured||low_motion||very_low_colored_floor)&&!above_ambient)||input.rms<rms_floor)
            ambient_db_=std::min(ambient_db_.value_or(rms_db),rms_db);
        const bool sustained=input.rms>=rms_floor&&input.peak<=8.*input.rms;
        // An ADC noise floor downstream of the gain can look louder after
        // gain normalization when we trim. High-start recovery needs the
        // timing evidence of a structured signal as well as useful level.
        const bool candidate=sustained&&((structured&&has_band_motion)||(!high_start_&&above_ambient));
        if(high_start_&&!preamble_seen_) {
            if(const auto trim=trim_ambient(input,current_db,level_dbfs,clear_idle,very_low_colored_floor))return trim;
        }
        const bool idle_hold=very_low_colored_floor||(idle_input_ceiling_dbfs_&&!above_ambient);
        const bool measured_band_motion=high_start_&&ambient_target_dbfs_&&input.band_motion_rms;
        const bool strong_band_motion=measured_band_motion&&*input.band_motion_rms>=
            std::pow(10.,(*ambient_target_dbfs_+(above_ambient?0.:6.))/20.);
        if(startup_limited_) {
            // A loud sound before synchronization must not disable gain
            // recovery for the next opening. Require a separate quiet period
            // and a corroborated new signal, without raising during that gap.
            if((!candidate||idle_hold)&&input.peak<=.20) {
                quiet_after_limit_=std::min(6U,quiet_after_limit_+1);
                weak_slices_=0;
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
        if(idle_hold) {weak_slices_=0;return {};}
        if(level_before_rise_) {
            tracks_gain_=sustained&&structured&&std::abs(rms_db-*level_before_rise_)<=3.;
            level_before_rise_.reset();
        }
        if(!candidate)tracks_gain_=false;
        if(high_start_&&!candidate) {weak_slices_=0;return {};}
        const auto unity=input.unity_db.value_or(*initial_db_);
        const auto cold_ceiling=std::max(*initial_db_,unity)+18.;
        // A settled increase of at least 6 dB that moves the observed level
        // with the hardware (within 3 dB) distinguishes scalable input from
        // a fixed converter floor even when we never sampled an idle gap.
        // Starting high may leave no usable lower-gain observation. A
        // structured input above a profile's generous ambient allowance
        // can still use the existing headroom-bounded upstream rescue.
        const bool above_profile_noise=high_start_&&ambient_target_dbfs_&&level_dbfs>*ambient_target_dbfs_+6.;
        const bool confirmed_input=structured&&(above_ambient||tracks_gain_||above_profile_noise||strong_band_motion);
        // Broadband ADC noise can make the relative motion test pass.
        // Where a calibrated profile is available, require sufficient
        // absolute motion before adding coarse upstream boost as well.
        const bool allow_boost=confirmed_input&&(!measured_band_motion||strong_band_motion);
        if(waiting_for_band_motion_) {
            if(!allow_boost) {weak_slices_=0;return {};}
            waiting_for_band_motion_=false;
        }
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
        acquisition_limit_db_=allow_boost?
            std::optional{current_db+std::min(12.,20.*std::log10(.55/peak))}:std::nullopt;
        const auto adjustment=high_start_&&!allow_boost?
            Adjustment::startup_needs_band_motion:Adjustment::startup;
        return request(adjustment,std::min(ceiling,current_db+std::min(12.,headroom)));
    }

    double request(Adjustment adjustment,double target) {
        pending_=adjustment;
        return target;
    }

    Reference baseline_;
    std::optional<Trial> trial_;
    std::string_view trial_status_,preamble_trial_status_,startup_status_;
    CaptureGainReview review_;
    std::optional<double> initial_db_,ambient_db_,level_before_rise_,acquisition_limit_db_;
    const std::optional<double> ambient_target_dbfs_;
    std::optional<double> ambient_trim_limited_target_;
    std::optional<double> idle_input_ceiling_dbfs_;
    std::array<std::optional<double>,8> idle_cap_levels_{};
    std::size_t idle_cap_next_=0;
    double ambient_trim_reference_=0.,ambient_trim_upper_=0.,ambient_trim_upper_dbfs_=0.,ambient_trim_target_=0.;
    Adjustment pending_=Adjustment::none;
    unsigned settling_=0,high_slices_=0,unverified_slices_=0;
    unsigned limited_protection_=0,pending_protection_=0;
    unsigned weak_slices_=0,quiet_after_limit_=0,probe_pause_=0;
    unsigned ambient_trim_slices_=0;
    bool trial_rejected_=false,acquired_=false,startup_limited_=false,tracks_gain_=false;
    bool preamble_seen_=false,preamble_trial_spent_=false;
    bool high_start_=false,waiting_for_band_motion_=false;
};

} // namespace datapump::fast::detail
