#pragma once
#include "../ui_contract.hpp"
#include "../oscillator_access.hpp"
#include "rf_cross_check.hpp"
#include "reference_sweep.hpp"
#include "ats_calibration.hpp"
#include "datapump/legacy/frequency_fit.hpp"
#include "datapump/legacy/frequencies.hpp"
#include "datapump/legacy/session.hpp"
#include "datapump/legacy/time_observation.hpp"
#include "datapump/legacy/time_admission.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <limits>
#include <optional>
#include <string>

namespace datapump::gui::legacy_ui {

// Measurements always use the original, uncompensated receiver coordinates.
// Selecting the same reading twice must never compound an earlier correction.
class FrequencyChoices {
public:
    using TimePoint=std::chrono::steady_clock::time_point;
private:
    using Beat=legacy::detail::Beat;
    using AudioScale=legacy::detail::AudioScale;
    static constexpr double scale_tolerance=FrequencyHistory::scale_tolerance;
    static constexpr auto capacity=legacy::detail::frequency_reference_limit;
    static_assert(capacity<=std::numeric_limits<unsigned>::digits);
    struct Entry {
        std::uint64_t id=0,rf=0,segment=0,visit=0;
        std::optional<Beat> beat;
        std::optional<double> sample;
        unsigned seconds=0;
        double km=0;
        bool selected=false,stable=false,wwv_usb=false;
        TimePoint measured{};
        double uncertainty=0;
        FrequencyHistory history;
        AtsCalibration::Confirmation confirmation;
        bool direct() const {return sample&&uncertainty>0&&uncertainty<=scale_tolerance;}
    };
    std::array<Entry,capacity> entries_{};
    std::size_t size_=0;
    std::uint64_t serial_=0,scan_start_=0;
    double sample_=0,shift_=0;
    double sample_error_=0,shift_error_=0;
    std::string source_,applied_source_;
    // Recommendation limits only. Preserve the wider measurement and
    // explicit review range for diagnosing actual hardware faults.
    double sample_limit_=OscillatorAccess::local_ppm("crystal"),shift_limit_=20.;
    std::optional<TimePoint> sample_measured_,shift_measured_;
    bool manual_=false,quick_=false;
    std::array<RfCrossCheck::Witness,RfCrossCheck::capacity> witnesses_{};
    std::optional<RfCrossCheck::Result> rf_check_;
    bool ats_=false,applied_ats_=false;
    std::uint64_t ats_last_hz_=0,ats_visit_=0;
    AtsCalibration ats_fit_{},ats_applied_{};
    unsigned separate_audio_=0;
    // The five positions of one local standard never become five RF votes.
    std::optional<ReferenceSweep::Measurement> local_;
    std::uint64_t local_id_=0;
    bool local_selected_=false,local_prior_=false;
    void forget_local() {local_.reset();local_id_=0;local_selected_=local_prior_=false;}
    struct ShiftOnly {
        double estimate;
        legacy::detail::ShiftRange range;
        TimePoint measured;
        bool partial=false;
        bool improves(double current) const {
            // Absolute RF error must shrink at both ends, hence everywhere
            // in the interval, relative to the current correction.
            for(const double end:{range.low_ppm,range.high_ppm})
                if(std::abs(estimate-end)>=std::abs(current-end))return false;
            return true;
        }
    };
    std::optional<ShiftOnly> shift_only_;
    struct Plan {
        double sample=0,shift=0;
        unsigned scales=0,beats=0,pairs=0;
        double rms=0;
        bool valid=false,anchored=false;
        std::optional<TimePoint> measured;
        double sample_sensitivity=0,shift_sensitivity=0,shift_scale_error=0;
        double scale_error=0,beat_error=.005,max_scale=0;
        legacy::detail::FitDiagnostic diagnostic;
    };
    unsigned selection() const {
        unsigned mask=0;
        for(std::size_t i=0;i<size_;++i)if(entries_[i].selected)mask|=1u<<i;
        return mask;
    }
    Plan plan(unsigned mask) const {
        Plan p;
        std::array<Beat,capacity> beats{};
        std::array<AudioScale,capacity> audio{};
        double nearest=21000;
        for(std::size_t i=0;i<size_;++i)
            if((mask&(1u<<i))&&entries_[i].km>0)nearest=std::min(nearest,entries_[i].km);
        double weights=0.;
        bool direct=true;
        for(std::size_t i=0;i<size_;++i) {
            const auto& e=entries_[i];
            if(!(mask&(1u<<i)))continue;
            if(!e.stable)return {};
            if(!p.measured||e.measured<*p.measured)p.measured=e.measured;
            // Retain distant corroboration. A longer lock gets no further
            // leverage after 30 s, since propagation errors can persist.
            const double weight=std::min(1.,e.seconds/30.)*(e.km>nearest+3000?.25:1.);
            if(e.sample) {
                direct&=e.direct();
                p.max_scale=std::max(p.max_scale,std::abs(*e.sample));
                audio[p.scales++]={*e.sample,weight};
                p.sample+=weight * *e.sample;weights+=weight;
            } else if(e.beat) {
                p.beat_error=std::max(p.beat_error,e.uncertainty);
                beats[p.beats]=*e.beat;
                beats[p.beats++].weight=weight;
            }
        }
        if(p.scales) {
            p.sample/=weights;
            p.anchored=direct;
            for(std::size_t i=0;i<size_;++i)if((mask&(1u<<i))&&entries_[i].sample)
                p.scale_error=std::max(p.scale_error,entries_[i].uncertainty+std::abs(*entries_[i].sample-p.sample));
            for(unsigned i=0;i<p.scales;++i)
                if(std::abs(audio[i].sample_ppm-p.sample)>25.) {
                    p.diagnostic.issue=legacy::detail::FitIssue::scale_conflict;return p;
                }
            if(!p.beats) {
                p.shift=source_==applied_source_?shift_:0;p.valid=true;
                return p;
            }
        }
        const std::span<const Beat> carriers(beats.data(),p.beats);
        // WWV's sideband separation cancels a common tuning offset. Once
        // measured well, keep it fixed while checking the individual RF
        // carriers. Their extrapolated intercept can be badly biased.
        const auto fit=p.anchored?
            legacy::detail::fit_with_scale(carriers,p.sample,p.scale_error,&p.diagnostic):
            legacy::detail::fit_frequencies(carriers,{audio.data(),p.scales},&p.diagnostic);
        if(!fit)return p;
        // Compare separate estimates before accepting their compromise.
        if(p.scales&&!p.anchored&&p.beats>=2) {
            const auto check=legacy::detail::fit_frequencies(carriers);
            if(check&&std::abs(check->sample_ppm-p.sample)>25.) {
                p.diagnostic.issue=legacy::detail::FitIssue::scale_conflict;return p;
            }
        }
        p.sample=fit->sample_ppm;p.shift=fit->shift_ppm;
        p.rms=fit->rms_hz;p.pairs=fit->pairs;p.valid=true;
        p.sample_sensitivity=fit->sample_ppm_per_hz;p.shift_sensitivity=fit->shift_ppm_per_hz;
        p.shift_scale_error=fit->shift_scale_error_ppm;
        p.beat_error=std::max(p.beat_error,p.rms);
        return p;
    }
    Plan plan() const {return plan(selection());}
    bool plausible(const Plan& p) const {
        if(!p.valid||std::max(p.max_scale,std::abs(p.sample))>sample_limit_||
           (p.beats&&std::abs(p.shift)>shift_limit_))
            return false;
        // Even a near-perfect line can have very little leverage on the
        // audio intercept. Apply the same sensitivity screen as Apply.
        return p.scales||2*p.sample_sensitivity*p.beat_error<=sample_limit_;
    }

    // One vote per RF per method. Pair counts describe the calculation,
    // never the amount of independent corroboration.
    struct Majority {
        unsigned mask=0;
        bool tied=false;
        void consider(unsigned group) {
            if(std::popcount(group)>std::popcount(mask)) {mask=group;tied=false;}
            else if(group!=mask&&std::popcount(group)==std::popcount(mask))tied=true;
        }
        unsigned accepted(unsigned pool,int minimum) const {
            const auto n=std::popcount(mask);
            return !tied&&n>=minimum&&2*n>std::popcount(pool)?mask:0;
        }
    };
    unsigned scale_group(unsigned audio) const {
        Majority scales;
        for(std::size_t i=0;i<size_;++i)if(audio&(1u<<i)) {
            const double low=*entries_[i].sample;
            unsigned group=0;
            for(std::size_t j=0;j<size_;++j)if(audio&(1u<<j)) {
                const auto s=*entries_[j].sample;
                if(s>=low&&s<=low+scale_tolerance)group|=1u<<j;
            }
            scales.consider(group);
        }
        return scales.accepted(audio,1);
    }
    unsigned carrier_group(unsigned carriers,unsigned scale_rows) const {
        const int minimum=scale_rows?2:3;
        const auto scale=plan(scale_rows);
        Majority rf;
        const auto propose=[&](unsigned seed) {
            const auto model=plan(seed);
            if(!model.valid||!model.beats)return;
            unsigned group=0;
            for(std::size_t i=0;i<size_;++i)if(carriers&(1u<<i)) {
                const auto& b=*entries_[i].beat;
                const double residual=b.observed_hz*(1+model.sample*1e-6)
                                     +b.dial_hz*model.shift*1e-6-b.nominal_hz;
                if(std::abs(residual)<=.015)group|=1u<<i;
            }
            if(std::popcount(group)<minimum||!plausible(plan(group|scale_rows)))return;
            // Without a low-uncertainty phase measurement a single WWV
            // scale still needs independent support from separated beats.
            if(!scale.anchored&&std::popcount(scale_rows)==1) {
                const auto check=plan(group);
                if(!plausible(check)||std::abs(check.sample-scale.sample)>scale_tolerance)return;
            }
            rf.consider(group);
        };
        // Try all carriers together, each carrier pair and each WWV/beat
        // combination. A poor seed must not preclude a better consensus.
        propose(carriers|scale_rows);
        for(std::size_t i=0;i<size_;++i)if(carriers&(1u<<i)) {
            if(std::popcount(scale_rows)>1)propose(scale_rows|(1u<<i));
            for(std::size_t j=0;j<size_;++j) {
                const unsigned bit=1u<<j;
                if(j<i&&(bit&carriers))propose((1u<<i)|bit|(scale.anchored?scale_rows:0));
                if(bit&scale_rows)propose((1u<<i)|bit);
            }
        }
        return rf.accepted(carriers,minimum);
    }
    unsigned defaults(unsigned pool) const {
        unsigned audio=0,carriers=0,direct=0;
        for(std::size_t i=0;i<size_;++i)if((pool&(1u<<i))&&entries_[i].stable) {
            const auto& e=entries_[i];
            (e.beat?carriers:audio)|=1u<<i;
            if(e.direct()&&std::abs(*e.sample)<=sample_limit_)direct|=1u<<i;
        }
        // Low-quality phase fits cannot outvote a clear modulation scale.
        // A split between clear measurements needs another observation.
        unsigned scales=scale_group(direct?direct:audio);
        if(direct&&!scales)return 0;
        if(!scales&&audio) {
            // Split scale votes can be resolved by a separate, already
            // corroborated carrier fit. Never use one pair to break a tie.
            const auto independent=carrier_group(carriers,0);
            if(!independent)return 0;
            const auto check=plan(independent);
            unsigned compatible=0;
            for(std::size_t i=0;i<size_;++i)if((audio&(1u<<i))&&
               std::abs(*entries_[i].sample-check.sample)<=scale_tolerance)compatible|=1u<<i;
            scales=scale_group(compatible);
            if(!scales)return 0;
        }
        const auto group=carrier_group(carriers,scales);
        if(group)return group|scales;
        return (direct||std::popcount(scales)>=2)&&plausible(plan(scales))?scales:0;
    }
    unsigned recent(std::uint64_t start) const {
        unsigned mask=0;
        for(std::size_t i=0;i<size_;++i)if(entries_[i].id>start)mask|=1u<<i;
        return mask;
    }
    // A short HF sweep can resolve a useful RF error without separating
    // the baseband error from propagation. Never discard a conflicting
    // row to manufacture this fallback, or end a scan early on its strength.
    std::optional<ShiftOnly> coarse_shift(unsigned pool) const {
        std::array<Beat,capacity> beats{};
        unsigned count=0,wwv=0,longest=0;
        double low=30e6,high=0;
        auto oldest=TimePoint::max();
        for(std::size_t i=0;i<size_;++i)if(pool&(1u<<i)) {
            const auto& e=entries_[i];
            if(!e.stable||!e.beat)return {};
            oldest=std::min(oldest,e.measured);
            beats[count++]=*e.beat;
            longest=std::max(longest,e.seconds);
            if(e.wwv_usb) {
                ++wwv;
                low=std::min(low,e.beat->dial_hz);
                high=std::max(high,e.beat->dial_hz);
            }
        }
        const bool partial=count==2;
        // A pair needs two WWV USB beats and at least one lock lasting
        // twice the eight-second admission threshold. Never drop a third
        // observation to meet the weaker evidence requirement.
        if(high-low<5e6||(partial?(wwv!=2||longest<16):wwv<3))return {};
        const std::span<const Beat> rows(beats.data(),count);
        // Require a common in-class solution for two carriers. Stress the
        // step over the full supported audio range, including model error.
        const auto fit=legacy::detail::shift_range(rows,.15,partial?sample_limit_:200.);
        if(!fit)return {};
        const auto stress=legacy::detail::shift_range(rows,.50);
        if(!stress||stress->low_ppm<=-20.||stress->high_ppm>=20.)return {};
        const double current=applied(source_).shift_ppm;
        const auto estimate=partial?std::clamp(current,stress->low_ppm,stress->high_ppm):
                                    (fit->low_ppm+fit->high_ppm)*.5;
        if(partial) {
            if(stress->low_ppm<=-shift_limit_||stress->high_ppm>=shift_limit_)return {};
            if(std::abs(estimate-current)<.0001)return {}; // below one displayed step
            // Move no farther than either beat supports on its own at
            // both ends of the declared capture-clock range.
            for(const auto& b:rows)for(const double sample:{-sample_limit_,sample_limit_}) {
                const double ideal=1e6*(b.nominal_hz-b.observed_hz*(1.+sample*1e-6))/b.dial_hz;
                if(!std::isfinite(ideal)||estimate!=std::clamp(estimate,
                        std::min(current,ideal),std::max(current,ideal)))return {};
            }
        }
        const ShiftOnly result{estimate,*stress,oldest,partial};
        if(std::abs(estimate)>shift_limit_||!result.improves(current))return {};
        return result;
    }
    unsigned ats_review(unsigned pool) {
        RfCrossCheck checks;
        unsigned audio=0;
        for(std::size_t i=0;i<size_;++i)if(pool&(1u<<i)) {
            auto& e=entries_[i];
            if(e.beat&&e.wwv_usb) {
                const auto w=std::ranges::find(witnesses_,e.rf,&RfCrossCheck::Witness::hz);
                if(w!=witnesses_.end()&&w->segment==e.segment&&w->phase_us&&w->error>0&&
                   checks.count<checks.capacity) {
                    checks.add(1u<<i,e.rf,e.history,e.segment);
                    auto& lock=checks.rows[checks.count-1].lock;
                    if(lock.stable&&std::abs(lock.value-1000-w->offset)<=w->error)
                        e.confirmation.observe(e.visit,w->measured);
                    if(!e.confirmation.previous)lock.visits=1;
                    else if(lock.measured)lock.measured=std::min(*lock.measured,*e.confirmation.previous);
                }
            }
            if(e.stable&&e.direct()&&std::abs(*e.sample)<=sample_limit_)audio|=1u<<i;
        }
        separate_audio_=scale_group(audio);
        if(separate_audio_&&plan(separate_audio_).scale_error>scale_tolerance)separate_audio_=0;
        ats_fit_=AtsCalibration::assess(checks,witnesses_,applied(source_).shift_ppm);
        // A manually selected subset or a split between identified bands
        // can inform a correction, never a narrower receiver declaration.
        if(manual_||unsigned(std::popcount(ats_fit_.mask))<checks.count)ats_fit_.checked=false;
        if(!manual_&&checks.count>=2&&ats_applied_.checked&&source_==applied_source_) {
            // A band-dependent offset or changed tuning invalidates an old
            // accuracy claim. Only the operator can replace the stored step.
            if(unsigned(std::popcount(ats_fit_.mask))<checks.count||
               std::abs(ats_fit_.shift-shift_)+ats_fit_.error>.5)ats_applied_.checked=false;
        }
        if(audio&&!separate_audio_)ats_fit_.spacing_limited=false;
        return ats_fit_.mask|separate_audio_;
    }
    std::optional<ReferenceSweep::Estimate> local_solution() const {
        if(!local_selected_||!local_)return {};
        const auto mask=selection();
        if(!mask) {
            if(local_prior_)return local_->solve(ReferenceSweep::Scale{sample_,sample_error_});
            return local_->solve();
        }
        const auto a=plan(mask);
        if(!a.valid||!a.anchored||a.beats||!a.scales||!plausible(a))return {};
        return local_->solve(ReferenceSweep::Scale{a.sample,a.scale_error});
    }
    bool local_audio_step() const {
        const auto fit=local_solution();
        return fit&&fit->audio&&std::abs(fit->audio->ppm-applied(source_).sample_ppm)>fit->audio->error;
    }
    bool local_rf_step() const {
        const auto fit=local_solution();
        return fit&&std::abs(fit->shift-applied(source_).shift_ppm)>fit->shift_error;
    }
    // Applying a newer confirmation can renew a previous calibration
    // without chasing jitter. Keep the oldest contributing observation,
    // including the age of an audio scale borrowed from an earlier scan.
    struct LocalUpdate {
        TimePoint measured;
        bool audio,rf;
    };
    std::optional<LocalUpdate> local_update() const {
        const auto fit=local_solution();
        if(!fit)return {};
        const auto scale_time=local_prior_&&!selection()?sample_measured_:plan().measured;
        const auto oldest=std::min(local_->measured,scale_time.value_or(local_->measured));
        const auto confirms=[&](const auto& prior) {
            return source_==applied_source_&&prior&&*prior<oldest;
        };
        const bool audio=fit->audio&&(local_audio_step()||confirms(sample_measured_));
        const bool rf=local_rf_step()||confirms(shift_measured_);
        if(!audio&&!rf)return {};
        return LocalUpdate{oldest,audio,rf};
    }
    void suggest() {
        shift_only_.reset();rf_check_.reset();separate_audio_=0;
        if(manual_) {
            if(ats_)ats_review(selection()&recent(scan_start_));
            return;
        }
        const auto pool=recent(scan_start_);
        if(ats_) {
            const auto mask=ats_review(pool);
            for(std::size_t i=0;i<size_;++i)entries_[i].selected=(mask&(1u<<i))!=0;
            return;
        }
        if(local_) {
            local_selected_=true;
            unsigned audio=0;
            for(std::size_t i=0;i<size_;++i) {
                const auto& e=entries_[i];
                if((pool&(1u<<i))&&e.stable&&e.direct()&&std::abs(*e.sample)<=sample_limit_)
                    audio|=1u<<i;
            }
            auto mask=scale_group(audio);
            if(mask) {
                const auto a=plan(mask);
                // A less precise or inconsistent broadcast scale may still
                // be reviewed manually. It cannot drag the local estimate.
                if(!a.anchored||!a.valid||(local_->audio&&a.scale_error>=local_->audio->error)||
                   !local_->solve(ReferenceSweep::Scale{a.sample,a.scale_error}))mask=0;
            }
            for(std::size_t i=0;i<size_;++i)entries_[i].selected=(mask&(1u<<i))!=0;
            return;
        }
        auto mask=defaults(pool);
        if(quick_) {
            RfCrossCheck checks;
            unsigned audio=0;
            bool direct=false;
            for(std::size_t i=0;i<size_;++i)if(pool&(1u<<i)) {
                const auto& e=entries_[i];
                if(e.wwv_usb)checks.add(1u<<i,e.rf,e.history,e.segment);
                if(e.sample) {
                    audio|=mask&(1u<<i);
                    direct|=e.direct()&&std::abs(*e.sample)<=sample_limit_;
                }
            }
            rf_check_=checks.resolve(witnesses_,sample_limit_,shift_limit_,applied(source_).shift_ppm);
            // Don't bypass conflicting direct measurements, or demote a
            // qualified joint fit unless its RF step is unresolved.
            if((direct&&!audio)||(rf_check_&&plan(mask).beats&&
               (!rf_check_->rf_limited||(!audio&&!rf_check_->spacing_limited)||
                (mask&~audio&~rf_check_->selected))))
                rf_check_.reset();
            if(rf_check_) {
                // Keep a separately qualified WWV modulation scale. The RF
                // projection cannot estimate, change or corroborate it.
                separate_audio_=audio&&plan(audio).anchored?audio:0;
                mask=rf_check_->selected|separate_audio_;
            }
        }
        for(std::size_t i=0;i<size_;++i)entries_[i].selected=(mask&(1u<<i))!=0;
    }
    static std::string number(double x) {
        char text[32];
        std::snprintf(text,sizeof text,"%+.4f",x);
        return text;
    }
    RfCrossCheck::Witness* witness(unsigned hz,std::uint64_t segment,TimePoint now) {
        RfCrossCheck::Witness* empty=nullptr;
        for(auto& w:witnesses_) {
            if(!w.hz)empty=&w;
            if(w.hz!=hz)continue;
            if(w.segment!=segment)w={hz,0,0,now,segment,{}};
            return &w;
        }
        if(empty)*empty={hz,0,0,now,segment,{}};
        return empty;
    }
public:
    bool reference(const ReferenceSweep::Measurement& value,std::string_view source) {
        if(source.empty()||manual_||!value.solve())return false;
        profile(false,source);
        sample_limit_=OscillatorAccess::local_ppm(ic7100.baseband);
        shift_limit_=OscillatorAccess::local_ppm(ic7100.shift);
        local_=value;local_id_=++serial_;
        local_prior_=!value.audio&&source==applied_source_&&OscillatorAccess::recent(sample_measured_,value.measured)&&
            value.solve(ReferenceSweep::Scale{sample_,sample_error_}).has_value();
        suggest();return true;
    }
    bool has_reference() const {return local_.has_value();}
    bool identify(unsigned hz,std::uint64_t segment,int us,TimePoint now,std::string_view source) {
        if((!quick_&&!ats_)||manual_||std::abs(double(us))>=500000)return false;
        // A ten-second cue can precede the first usable RF line. Bind
        // it to this receiver without carrying evidence across devices.
        if(source!=source_) {
            if(serial_!=scan_start_)return false;
            clear();source_=source;
        }
        auto* w=witness(hz,segment,now);
        if(!w)return false;
        w->phase_us=us;suggest();return true;
    }
    bool observe(const legacy::Frequency& f,const legacy::TimeProgress& status,double km=0,
                 std::uint64_t segment=0,TimePoint now=std::chrono::steady_clock::now(),
                 std::string_view source={},const RadioClass* radio=nullptr,
                 std::optional<ReceiverCorrection> captured_with={}) {
        if(!status.live||f.group!="Time"||f.dial_hz<10000||f.dial_hz>30000000||
           !legacy::detail::time_preset_enabled(f.time_preset))return false;
        const bool usb=f.radio_mode=="USB"&&f.audio_hz==1000;
        const bool ats=radio&&std::string_view(radio->id)==ats_mini.id;
        // ATS calibration visits use uncorrected input, including a
        // recheck after Apply. Only these six USB settings admit a wide beat.
        const auto correction=ats?ReceiverCorrection{}:captured_with.value_or(applied(source));
        Entry e;
        e.wwv_usb=usb&&f.time_preset==legacy::TimePreset::wwv_usb;
        e.rf=f.dial_hz+(usb?1000:0);
        const bool wide=ats&&e.wwv_usb;
        if(ats&&f.dial_hz<150000)return false;
        const double limit=wide?legacy::detail::wwv_search_limit(e.rf):25.;
        if(!limit)return false;
        if((!wide&&status.coarse_hz)||std::abs(int(status.coarse_hz))>limit)return false;
        const double center=1000.+status.coarse_hz;
        e.measured=now;e.segment=segment;
        if(std::isfinite(km)&&km>0&&km<=20100)e.km=km;
        if(status.sample_ppb&&std::abs(double(*status.sample_ppb))<=200000&&
           ((f.time_preset==legacy::TimePreset::wwv&&f.radio_mode=="AM")||
            (f.time_preset==legacy::TimePreset::wwv_usb&&usb))) {
            const double scale=correction.sample_ppm+*status.sample_ppb*.001*(1+correction.sample_ppm*1e-6);
            if(std::abs(scale)<=200)e.sample=scale;
        }
        const auto c=status.carrier;
        if(usb&&c.seconds>=8&&c.seconds<=60&&std::abs(double(c.offset_microhz))<=25e6) {
            const double raw=(center+c.offset_microhz*1e-6-correction.translation(f.dial_hz,"USB"))/(1+correction.sample_ppm*1e-6);
            // RBU's nominal carrier is 200 kHz / 3. Its catalog dial is
            // rounded to integer Hz, so the expected beat is 999 2/3 Hz.
            const double nominal=f.time_preset==legacy::TimePreset::rbu&&f.dial_hz==65667?
                200000./3.-65667.:1000.;
            if(std::abs(raw-nominal)<=limit&&(!ats||(wide&&status.seconds>=c.seconds)))
                e.beat=Beat{double(f.dial_hz),nominal,raw};
            e.seconds=c.seconds;
        }
        // Review scale and beat separately. A stable subcarrier can be
        // useful even if the RF carrier itself is biased by propagation.
        // A different receiver starts a separate set of candidates. Keep
        // the previous applied correction parked for its original device.
        const bool line=(quick_||wide)&&e.wwv_usb&&status.line_seconds>=10&&status.line_seconds<=16&&
            status.seconds>=status.line_seconds&&status.line_error_millihz>=150&&status.line_error_millihz<=400&&
            std::abs(int(status.line_millihz))<=25000;
        const bool variation=(quick_||wide)&&e.wwv_usb&&status.seconds>=10&&status.spacing_variable;
        const bool partial=quick_&&e.wwv_usb&&c.seconds>=5&&c.seconds<8&&
            status.seconds>=c.seconds&&status.seconds<=16&&std::abs(double(c.offset_microhz))<=25e6;
        if(!e.sample&&!e.beat&&!line&&!variation&&!partial)return false;
        profile(ats,source);
        sample_limit_=OscillatorAccess::local_ppm(radio?radio->baseband:"crystal");
        shift_limit_=radio?OscillatorAccess::local_ppm(radio->shift):20.;
        bool changed=false;
        if(partial&&!manual_)if(auto* w=witness(e.rf,segment,now);w&&w->short_seconds<=c.seconds) {
            w->short_seconds=c.seconds;
            w->short_offset=(center+c.offset_microhz*1e-6-correction.translation(f.dial_hz,"USB"))/
                (1+correction.sample_ppm*1e-6)-1000;
            changed=true;
        }
        if(variation&&!manual_)if(auto* w=witness(e.rf,segment,now);w&&!w->variable) {
            w->variable=true;changed=true;
        }
        if(line&&!manual_) {
            const double raw=(center+status.line_millihz*.001-correction.translation(f.dial_hz,"USB"))/
                             (1+correction.sample_ppm*1e-6)-1000;
            if(std::abs(raw)<=limit)if(auto* w=witness(e.rf,segment,now)) {
                const double error=.001*status.line_error_millihz;
                if(status.line_variable&&!w->line_variable) {w->line_variable=true;changed=true;}
                // At the 150 mHz floor prefer the most recent, usually
                // longer, observation. The first ten seconds can fade.
                if(!w->error||error<w->error||(error==w->error&&w->offset!=raw)) {
                    w->offset=raw;w->error=error;changed=true;
                }
            }
        }
        if(e.sample) {
            Entry audio;audio.rf=e.rf;audio.sample=e.sample;audio.km=e.km;audio.measured=now;
            audio.seconds=status.tone_scale?10:30;
            audio.uncertainty=status.sample_uncertainty_ppb?status.sample_uncertainty_ppb*.001:50.;
            changed=store(audio,status.seconds,segment)||changed;
        }
        if(e.beat) {
            e.sample.reset();
            changed=store(e,status.seconds,segment)||changed;
        }
        if(changed)suggest();
        return changed;
    }
private:
    bool store(Entry e,std::uint64_t seconds,std::uint64_t segment) {
        std::size_t at=0;
        while(at<size_&&(entries_[at].rf!=e.rf||bool(entries_[at].beat)!=bool(e.beat)))++at;
        if(at<size_) {
            if(manual_&&entries_[at].selected)return false;
            if(entries_[at].id>scan_start_) {
                e.history=entries_[at].history;
                e.confirmation=entries_[at].confirmation;
            }
        } else {
            if(at==entries_.size()) {
                while(at&&manual_&&entries_[at-1].selected)--at;
                if(!at)return false;
                --at;
            } else ++size_;
            std::move_backward(entries_.begin(),entries_.begin()+at,entries_.begin()+at+1);
            at=0;
        }
        const auto value=e.beat?e.beat->observed_hz:*e.sample;
        if(ats_&&e.beat) {
            // Restarting capture on the same dial isn't an independent retune.
            if(ats_last_hz_!=e.rf) {ats_last_hz_=e.rf;++ats_visit_;}
            if(at<size_&&entries_[at].rf==e.rf&&entries_[at].segment!=segment&&
               entries_[at].visit==ats_visit_) {
                e.history={};e.confirmation={};
            }
            e.visit=ats_visit_;
        }
        if(!e.history.add(value,e.seconds,segment,seconds,e.measured,e.uncertainty))return false;
        summarize(e);
        e.id=++serial_;entries_[at]=e;
        return true;
    }
    static void summarize(Entry& e) {
        const auto summary=e.history.summarize(e.beat?.015:scale_tolerance);
        if(e.beat)e.beat->observed_hz=summary.value;
        else e.sample=summary.value;
        e.seconds=summary.seconds;e.stable=summary.stable;e.measured=summary.measured.value_or(e.measured);
        e.uncertainty=summary.spread+summary.uncertainty;
    }
public:
    // Retries can run much longer than one calibration lifetime. Retire
    // old votes inside each row, even when a new visit refreshed its ID.
    // Leave the operator's stored corrections and manual review alone.
    bool expire_scan(TimePoint now) {
        const bool expired=local_&&!OscillatorAccess::recent(local_->measured,now);
        const bool prior_expired=local_prior_&&!OscillatorAccess::recent(sample_measured_,now);
        if(prior_expired)local_prior_=false;
        if(expired)forget_local();
        if(manual_&&!ats_)return expired||prior_expired;
        const auto cutoff=ats_?now-AtsCalibration::lifetime+TimePoint::duration{1}:now-OscillatorAccess::lifetime;
        bool changed=expired||prior_expired;
        for(auto& w:witnesses_)if(w.hz&&w.measured<cutoff) {
            w={};changed=true;
        }
        for(std::size_t i=0;i<size_;) {
            auto& e=entries_[i];
            if(ats_) {
                const bool repeated=e.confirmation.previous.has_value();
                e.confirmation.expire(cutoff);
                changed|=repeated&&!e.confirmation.previous;
            }
            if(e.id<=scan_start_||!e.history.expire(cutoff)) {
                ++i;continue;
            }
            changed=true;
            if(!e.history.empty()) {summarize(e);++i;continue;}
            std::move(entries_.begin()+i+1,entries_.begin()+size_,entries_.begin()+i);
            --size_;
        }
        if(changed)suggest();
        return changed;
    }
    void begin_scan(bool quick=false) {
        forget_local();witnesses_={};quick_=quick;
        scan_start_=serial_;manual_=false;
        suggest();
    }
    void finish_scan() {
        suggest();quick_=false;
        if(local_selected_||ats_||manual_||selection())return;
        const auto pool=recent(scan_start_);
        shift_only_=coarse_shift(pool);
        if(shift_only_)
            for(std::size_t i=0;i<size_;++i)entries_[i].selected=(pool&(1u<<i))!=0;
    }
    bool ats_checked() const {return ats_&&ats_fit_.checked;}
    bool ats_rf() const {return ats_&&ats_fit_.mask;}
    bool cross_checked() const {return local_selected_||rf_check_.has_value()||ats_checked();}
    bool rf_limited() const {return rf_check_&&rf_check_->rf_limited;}
    bool audio_step() const {
        if(!separate_audio_)return false;
        const auto audio=plan(separate_audio_);
        return audio.anchored&&std::abs(audio.sample-applied(source_).sample_ppm)>audio.scale_error;
    }
    // At most one early revisit per Quick scan. Do not wait through
    // unrelated LF calendars to recheck an identified WWV modulation.
    unsigned missing_spacing() const {
        if(!quick_||!rf_limited()||separate_audio_||rf_check_->spacing_limited)return 0;
        for(const auto& w:witnesses_)if(w.hz&&w.phase_us&&w.error&&(!w.variable||!w.line_variable)) {
            if(rf_check_->witness==w.hz)return w.hz;
            for(std::size_t i=0;i<size_;++i)if((rf_check_->selected&(1u<<i))&&
                entries_[i].rf==w.hz&&entries_[i].segment==w.segment)return w.hz;
        }
        return 0;
    }
    bool shift_only() const {
        if(local_selected_)return local_rf_step()&&!local_audio_step();
        if(ats_)return ats_rf()&&!audio_step()&&!ats_checked();
        return shift_only_.has_value()||(rf_check_&&!rf_limited()&&!audio_step());
    }
    bool audio_only() const {
        if(local_selected_)return !local_rf_step()&&local_audio_step();
        if(ats_)return !ats_rf()&&audio_step();
        if(rf_limited())return audio_step();
        if(shift_only_||rf_check_)return false;
        const auto p=plan();
        return p.valid&&p.scales&&!p.beats;
    }
    unsigned checked() const {return std::popcount(selection())+unsigned(local_selected_);}
    ReceiverCorrection applied(std::string_view source) const {
        if(source!=applied_source_)return {};
        return {sample_,shift_,ats_applied_.low,ats_applied_.high};
    }
    // Center later time-station captures with the local fit. This is
    // transient scan processing only. Freeze the transform per capture
    // so new observations can be mapped back to raw coordinates exactly.
    ReceiverCorrection for_survey(std::string_view source) const {
        auto correction=applied(source);
        if(source==source_&&!manual_)if(const auto fit=local_solution()) {
            if(fit->audio&&local_audio_step())correction.sample_ppm=fit->audio->ppm;
            if(local_rf_step())correction.shift_ppm=fit->shift;
        }
        return correction;
    }
    void configure(legacy::Settings& settings,std::string_view dial,std::string_view mode,
                   std::string_view source={},std::optional<ReceiverCorrection> survey={}) const {
        const auto correction=survey.value_or(applied(source));
        settings.rx_sample_ppm=correction.sample_ppm;
        settings.rx_shift_hz=0;
        if(dial.empty()||correction.shift_ppm==0)return;
        std::uint64_t hz=0;
        auto [end,ec]=std::from_chars(dial.data(),dial.data()+dial.size(),hz);
        settings.rx_shift_hz=ec==std::errc{}&&end==dial.data()+dial.size()?correction.translation(double(hz),mode):0.;
    }
    bool toggle(std::string_view id) {
        if(local_&&id==std::to_string(local_id_)) {
            manual_=true;local_selected_=!local_selected_;
            if(local_selected_)for(std::size_t i=0;i<size_;++i)
                if(entries_[i].beat)entries_[i].selected=false;
            return true;
        }
        for(std::size_t i=0;i<size_;++i)if(id==std::to_string(entries_[i].id)) {
            shift_only_.reset();rf_check_.reset();separate_audio_=0;
            manual_=true;
            entries_[i].selected=!entries_[i].selected;
            if(entries_[i].selected&&entries_[i].beat)local_selected_=false;
            if(ats_)ats_review(selection()&recent(scan_start_));
            return true;
        }
        return false;
    }
    std::uint64_t generation() const {return serial_;}
    bool has_scale_since(std::uint64_t start) const {
        if(!manual_&&local_selected_&&local_id_>start) {
            const auto fit=local_solution();
            return fit&&fit->audio;
        }
        if(manual_||shift_only_)return false;
        for(std::size_t i=0;i<size_;++i) {
            const auto& e=entries_[i];
            if(e.id>start&&e.selected&&e.direct()&&std::abs(*e.sample)<=sample_limit_)return true;
        }
        return false;
    }
    bool agreed_since(std::uint64_t start) const {
        if(manual_||shift_only_)return false;
        if(local_selected_)return local_id_>start&&has_scale_since(start);
        if(ats_)return start<=scan_start_&&ats_checked()&&(separate_audio_||ats_fit_.spacing_limited);
        if(rf_check_)return start<=scan_start_&&(selection()&recent(start))==selection()&&
            (!rf_limited()||separate_audio_||rf_check_->spacing_limited);
        const auto mask=selection()&recent(start);
        // Outside manual review, suggest() already computed the current
        // sweep's consensus. Avoid repeating the pair search on every tick.
        if(!mask||(start!=scan_start_&&defaults(recent(start))!=mask))return false;
        const auto p=plan(mask);
        return plausible(p)&&p.beats>=2&&(p.beats>=3||p.scales>0);
    }
    void profile(bool ats,std::string_view source) {
        if(ats==ats_&&source==source_)return;
        clear();ats_=ats;source_=source;
    }
    void clear() {
        forget_local();ats_last_hz_=ats_visit_=0;
        size_=0;manual_=false;scan_start_=serial_;shift_only_.reset();rf_check_.reset();
        witnesses_={};separate_audio_=0;ats_fit_={};
    }
    auto validity() const {return applied_ats_?AtsCalibration::lifetime:OscillatorAccess::lifetime;}
    bool active() const {return sample_measured_.has_value()||shift_measured_.has_value();}
private:
    void reset_applied() {
        ats_applied_={};applied_ats_=local_prior_=false;
        sample_=shift_=sample_error_=shift_error_=0;
        sample_measured_.reset();shift_measured_.reset();applied_source_.clear();
    }
public:
    void reset() {
        reset_applied();
        if(ats_||rf_check_||(shift_only_&&(shift_only_->partial||!shift_only_->improves(0.))))finish_scan();
    }
    double sample_ppm() const {return sample_;}
    double shift_ppm() const {return shift_;}
    std::optional<TimePoint> sample_measured() const {return sample_measured_;}
    std::optional<TimePoint> shift_measured() const {return shift_measured_;}
    void allow(OscillatorAccess& access,std::string_view source,TimePoint now,std::uint64_t usb_dial=0) const {
        if(applied_source_!=source)return;
        if(ats_applied_.mask) {
            if(ats_applied_.covers(usb_dial)&&now>=ats_applied_.measured&&
               now-ats_applied_.measured<AtsCalibration::lifetime)
                access.improve(false,ats_applied_.error);
            return;
        }
        if(OscillatorAccess::recent(sample_measured_,now))access.improve(true,sample_error_);
        if(OscillatorAccess::recent(shift_measured_,now))access.improve(false,shift_error_);
    }
    // FT waveform spacing identifies only the receive sample scale. Keep
    // an independently established RF correction and its original age.
    bool accepts_ft(std::string_view source,double sample,double error,TimePoint measured,TimePoint now) const {
        if(source.empty()||!std::isfinite(sample)||std::abs(sample)>50||
           !std::isfinite(error)||error<=0||error>=50||!OscillatorAccess::recent(measured,now)||
           std::abs(sample-applied(source).sample_ppm)<=error)return false;
        return applied_source_!=source||!OscillatorAccess::recent(sample_measured_,now)||
               (sample_error_>error&&measured>*sample_measured_);
    }
    bool apply_ft(std::string_view source,double sample,double error,TimePoint measured,TimePoint now) {
        if(!accepts_ft(source,sample,error,measured,now))return false;
        if(source!=applied_source_)reset_applied();
        applied_source_=source;sample_=sample;sample_error_=error;sample_measured_=measured;
        local_prior_=false;
        return true;
    }
    bool can_apply() const {
        if(local_selected_)return local_update().has_value();
        if(ats_)return audio_step()||(ats_rf()&&applied(source_).shift_ppm!=ats_fit_.shift)||
            (ats_checked()&&(!ats_applied_.checked||applied_source_!=source_||
                ats_applied_.measured!=ats_fit_.measured||ats_applied_.low!=ats_fit_.low||
                ats_applied_.high!=ats_fit_.high));
        if(rf_check_) {
            const auto current=applied(source_);
            return current.shift_ppm!=rf_check_->shift||audio_step();
        }
        return shift_only_?applied(source_).shift_ppm!=shift_only_->estimate:plan().valid;
    }
    bool apply() {
        if(local_selected_) {
            const auto fit=local_solution();
            const auto update=local_update();
            if(!fit||!update)return false;
            const bool audio_step=local_audio_step(),rf_step=local_rf_step();
            if(applied_source_!=source_)reset_applied();
            applied_source_=source_;
            if(update->audio) {
                if(audio_step)sample_=fit->audio->ppm;
                sample_error_=fit->audio->error+std::abs(sample_-fit->audio->ppm);
                sample_measured_=update->measured;
            }
            if(update->rf) {
                if(rf_step)shift_=fit->shift;
                shift_error_=fit->shift_error+std::abs(shift_-fit->shift);
                shift_measured_=update->measured;
            }
            return true;
        }
        if(ats_) {
            if(!can_apply())return false;
            const bool audio=audio_step();
            if(applied_source_!=source_)reset_applied();
            applied_source_=source_;applied_ats_=true;
            if(ats_rf()) {
                shift_=ats_fit_.shift;shift_measured_=ats_fit_.measured;
                shift_error_=0;ats_applied_=ats_fit_;
            }
            if(audio) {
                const auto a=plan(separate_audio_);
                sample_=a.sample;sample_measured_=a.measured;sample_error_=a.scale_error;
            }
            return true;
        }
        if(rf_check_) {
            if(!can_apply())return false;
            const auto proposal=*rf_check_;
            const auto audio=plan(separate_audio_);
            const bool update_audio=audio_step();
            if(applied_source_!=source_)reset_applied();
            applied_source_=source_;
            if(!proposal.rf_limited) {
                shift_=proposal.shift;shift_measured_=proposal.measured;shift_error_=0;
            }
            if(update_audio) {
                sample_=audio.sample;sample_measured_=audio.measured;sample_error_=0;
            }
            return true;
        }
        if(shift_only_) {
            if(!can_apply())return false;
            const auto proposal=*shift_only_;
            if(applied_source_!=source_)reset_applied();
            applied_source_=source_;
            shift_=proposal.estimate;shift_measured_=proposal.measured;
            shift_error_=0; // No oscillator declaration upgrade from a coarse fit.
            return true;
        }
        const auto p=plan();
        if(!p.valid||!p.measured)return false;
        if(applied_source_!=source_)reset_applied();
        applied_source_=source_;
        sample_=p.sample;sample_measured_=p.measured;
        // Correction and permission are separate. Two points determine
        // a line exactly and give no independent check of its accuracy.
        // Engineering allowances, not confidence intervals. The propagation
        // floor remains even for a perfect fit to the same transmitter.
        const bool checked=p.beats>=2&&p.beats+p.scales>=3;
        sample_error_=checked?std::max(.1,2*p.sample_sensitivity*p.beat_error):0;
        if(p.scales>=2)sample_error_=std::max(.1,p.scale_error);
        else if(p.scales&&checked)sample_error_=std::max(sample_error_,p.scale_error);
        if(p.beats) {
            shift_=p.shift;shift_measured_=p.measured;
            shift_error_=checked?std::max(.1,2*p.shift_sensitivity*p.beat_error+p.shift_scale_error):0;
        }
        return true;
    }
    static std::string explanation(const Plan& p) {
        using Issue=legacy::detail::FitIssue;
        const auto v=p.diagnostic.value;
        switch(p.diagnostic.issue) {
        case Issue::geometry:return "Frequencies too close to separate both clocks.";
        case Issue::sample_limit:return "Fit requires baseband "+number(v)+" ppm (limit ±200).";
        case Issue::shift_limit:return "Fit requires RF "+number(v)+" ppm (limit ±20).";
        case Issue::scale_conflict:return "WWV audio and carrier estimates conflict.";
        case Issue::scatter:return "Carrier mismatch "+number(1000*v)+" mHz exceeds fit tolerance.";
        default:return "No unique agreement across stable references.";
        }
    }
    std::string preview() const {
        const auto p=plan();
        std::string text=active()?"Stored for receiver · RF "+(shift_measured_?number(shift_):"off")+
            " · baseband "+(sample_measured_?number(sample_):"off")+"\n":"No calibration applied.\n";
        if(local_selected_) {
            const auto fit=local_solution();
            if(!fit)return text+"10 MHz · incompatible audio selection.\nReview the checked references.";
            text+="10 MHz · RF "+number(fit->shift)+" ±"+number(fit->shift_error).substr(1)+" ppm";
            if(!fit->audio)return text+"\nRF only · still need audio spacing.";
            text+="\nBaseband "+number(fit->audio->ppm)+" ±"+number(fit->audio->error).substr(1)+" ppm";
            return text+(!can_apply()?"\nCurrent settings within measured bounds.":
                !local_audio_step()&&!local_rf_step()?"\nApply to renew unchanged calibration.":
                selection()?"\nUsing WWV modulation for baseband.":
                local_prior_?"\nUsing recent baseband calibration.":"\nOne local source · check reference lock.");
        }
        if(ats_) {
            if(ats_rf()) {
                text+="ATS RF "+number(ats_fit_.shift)+" ppm · bound ±"+number(ats_fit_.error).substr(1)+" ppm\n";
                text+=(ats_checked()?"IC-7100 class":"Provisional RF")+std::string(" · ALL USB ")+
                    std::to_string(ats_fit_.low/1000)+"–"+std::to_string(ats_fit_.high/1000)+" kHz\n";
            } else text+="ATS · need agreeing WWV USB beats and seconds\n";
            if(separate_audio_) {
                const auto a=plan(separate_audio_);
                return text+(audio_step()?"Audio ":"Audio unchanged · measured ")+number(a.sample)+
                    " ±"+number(a.scale_error).substr(1)+" ppm";
            }
            return text+(ats_fit_.spacing_limited?"Audio reference limited · keep Free-run":"Seeking WWV audio spacing");
        }
        if(rf_check_) {
            const auto& r=*rf_check_;
            return text+(!r.rf_limited&&can_apply()?"Suggested RF ":"RF unchanged at ")+number(r.shift)+" · baseband "+
                (audio_step()?number(plan(separate_audio_).sample):"unchanged")+"\n"+
                "RF range "+number(r.range.low_ppm)+" to "+number(r.range.high_ppm)+" ppm"+
                (r.rf_limited&&r.witness?" · "+std::to_string(r.witness/1000)+" kHz check":" · path model")+"\n"+
                (r.rf_limited?(separate_audio_?(audio_step()?"RF reference limited · WWV audio measured separately.":
                    "Both current settings fit the measured ranges."):
                    r.spacing_limited?"Reference limited · WWV spacing varies on both bands.":
                    "RF reference limited · still need baseband evidence."):
                 r.phase_pair?"Two WWV phase cues · verify path error.":r.witness?
                 std::to_string(r.witness/1000)+" kHz line "+number(r.witness_offset)+" ±"+
                    number(r.witness_error).substr(1)+" Hz":"Cross-checked WWV beats · verify path error.");
        }
        if(shift_only_) {
            const auto& s=*shift_only_;
            return text+(can_apply()?"Suggested RF only ":"Applied RF only ")+number(s.estimate)+" · baseband unchanged\n"+
                "RF range "+number(s.range.low_ppm)+" to "+number(s.range.high_ppm)+" ppm at ±0.5 Hz\n"+
                (s.partial?"2-carrier partial · manual apply · verify path error.":
                           "Coarse estimate · verify HF propagation and sources.");
        }
        if(!p.valid) {
            if(!manual_&&size_) {
                const auto fresh=recent(scan_start_);
                const auto n=std::popcount(fresh);
                if(!n)return text+"Waiting for fresh references from this scan.";
                const auto all=plan(fresh);
                if(all.valid&&!plausible(all)) {
                    if(std::abs(all.sample)>sample_limit_)
                        return text+"Baseband "+number(all.sample)+" ppm outside receiver model.\nCheck WWV modulation or another frequency.";
                    if(all.max_scale>sample_limit_)return text+"WWV audio estimate outside receiver model.";
                    if(all.beats&&std::abs(all.shift)>shift_limit_)
                        return text+"RF "+number(all.shift)+" ppm outside receiver model.\nCheck tuning and station identity.";
                    return text+"Carrier fit too sensitive to frequency error.\nTry a wider span or a WWV audio scale.";
                }
                if(n==1)return text+"1 reference · waiting for corroboration.\n"
                    "A steady carrier alone gives no time code.";
                if(n==2) {
                    if(all.valid&&all.beats)return text+"Provisional · shift "+number(all.shift)+
                        " · baseband "+number(all.sample)+"\n1 pair · needs a third reference.\n"
                        "Auto checks readings when they agree.";
                }
                return text+std::to_string(n)+" references · "+explanation(all)+
                    "\nTry Regional or a longer scan to cross-check.";
            }
            if(!selection()||(!p.scales&&p.beats==1))return text+
                "Select two separated USB frequencies\nor one WWV baseband estimate.\nUse the same radio and audio device.";
            return text+explanation(p)+"\nCheck signals and frequency separation.";
        }
        text+=manual_?"Selected":"Suggested";
        text+=" · shift "+(p.beats?number(p.shift):"unchanged")+" · baseband "+number(p.sample)+"\n";
        if(p.anchored) {
            text+=std::to_string(p.scales)+" WWV scale"+(p.scales==1?" · single source":"s")+
                " · estimated ±"+number(p.scale_error).substr(1)+" ppm\n";
            if(!p.beats)return text+"Audio only · RF shift unchanged";
            if(p.beats==1)return text+"One RF carrier · unconfirmed";
            return text+std::to_string(p.beats)+" RF · residual RMS "+number(p.rms*1000)+" mHz";
        }
        text+=std::to_string(p.beats)+" RF · "+std::to_string(p.scales)+" WWV scales · "+
              std::to_string(p.pairs)+" pairs\n";
        if(!p.beats)return text+"Audio only · RF shift unchanged";
        if(p.pairs==1)return text+"Two points · no consistency check";
        return text+"RF residual RMS "+number(p.rms*1000)+" mHz · verify sources";
    }
    void publish(ui::FieldState& field) const {
        field.records.clear();field.selected.clear();
        if(local_) {
            ui::Record r;
            r.id=std::to_string(local_id_);
            r.cells.push_back({std::string(local_selected_?"[x] ":"[ ] ")+"10 MHz local ref · "+
                std::to_string(local_->seconds)+" s USB"+(local_->high_observed?"":" · 2 beats"),5,0,-5,17,12,
                local_selected_?ui::TextTone::positive:ui::TextTone::normal});
            r.cells.push_back({number(local_->center)+" Hz at 1500 Hz · "+
                (local_->audio?"audio "+number(local_->audio->ppm)+" ppm":"RF only"),5,17,-5,16,11,ui::TextTone::muted});
            field.records.push_back(std::move(r));
        }
        for(std::size_t i=0;i<size_;++i) {
            const auto& e=entries_[i];
            ui::Record r;
            r.id=std::to_string(e.id);
            const bool rf=(rf_check_&&(rf_check_->selected&(1u<<i)))||(ats_fit_.mask&(1u<<i));
            const auto check=rf?e.history.summarize(.015+e.rf*2e-8,true):FrequencyHistory::Summary{};
            const auto hz=e.beat&&e.rf==66667?"66666.667":std::to_string(e.rf);
            r.cells.push_back({std::string(e.selected?"[x] ":"[ ] ")+hz+" Hz"+
                (e.beat?(!rf&&!e.seconds?" · USB":" · "+std::to_string(rf?check.seconds:e.seconds)+" s USB"):""),5,0,-5,17,12,
                e.selected?ui::TextTone::positive:ui::TextTone::normal});
            std::string line=e.beat?number((rf?check.value:e.beat->observed_hz)-e.beat->nominal_hz)+" Hz · ":"";
            line+=e.sample?"audio "+number(*e.sample)+" ppm":"unverified carrier";
            if(rf)line+=" · RF only";
            else if(!e.stable)line+=" · unstable";
            else if(e.id<=scan_start_)line+=" · earlier";
            else if(e.sample&&std::abs(*e.sample)>sample_limit_)line+=" · outside model";
            else if(e.sample&&!e.direct())line+=" · needs cross-check";
            else if(e.km)line+=" · "+std::to_string(std::lround(e.km))+" km";
            r.cells.push_back({line,5,17,-5,16,11,ui::TextTone::muted});
            field.records.push_back(std::move(r));
        }
    }
};
}
