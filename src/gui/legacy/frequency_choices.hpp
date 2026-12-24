#pragma once
#include "../ui_contract.hpp"
#include "../oscillator_access.hpp"
#include "frequency_history.hpp"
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
    static constexpr auto capacity=legacy::detail::frequency_reference_limit;
    static_assert(capacity<=std::numeric_limits<unsigned>::digits);
    struct Entry {
        std::uint64_t id=0,rf=0;
        std::optional<Beat> beat;
        std::optional<double> sample;
        unsigned seconds=0;
        double km=0;
        bool selected=false,stable=false;
        TimePoint measured{};
        double uncertainty=0;
        FrequencyHistory history;
    };
    std::array<Entry,capacity> entries_{};
    std::size_t size_=0;
    std::uint64_t serial_=0,scan_start_=0;
    double sample_=0,shift_=0;
    double sample_error_=0,shift_error_=0;
    std::string source_,applied_source_;
    std::optional<TimePoint> sample_measured_,shift_measured_;
    bool manual_=false;
    struct Plan {
        double sample=0,shift=0;
        unsigned scales=0,beats=0,pairs=0;
        double rms=0;
        bool valid=false;
        std::optional<TimePoint> measured;
        double sample_sensitivity=0,shift_sensitivity=0;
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
        for(std::size_t i=0;i<size_;++i) {
            const auto& e=entries_[i];
            if(!(mask&(1u<<i)))continue;
            if(!e.stable)return {};
            if(!p.measured||e.measured<*p.measured)p.measured=e.measured;
            // Retain distant corroboration. A longer lock gets no further
            // leverage after 30 s, since propagation errors can persist.
            const double weight=std::min(1.,e.seconds/30.)*(e.km>nearest+3000?.25:1.);
            if(e.sample) {
                audio[p.scales++]={*e.sample,weight};
                p.sample+=weight * *e.sample;weights+=weight;
            } else if(e.beat) {
                beats[p.beats]=*e.beat;
                beats[p.beats++].weight=weight;
            }
        }
        if(p.scales) {
            p.sample/=weights;
            for(unsigned i=0;i<p.scales;++i)
                if(std::abs(audio[i].sample_ppm-p.sample)>25.)return p;
            if(!p.beats) {
                p.shift=source_==applied_source_?shift_:0;p.valid=true;
                return p;
            }
        }
        const std::span<const Beat> carriers(beats.data(),p.beats);
        const auto fit=legacy::detail::fit_frequencies(carriers,{audio.data(),p.scales});
        if(!fit)return p;
        // Compare separate estimates before accepting their compromise.
        if(p.scales&&p.beats>=2) {
            const auto check=legacy::detail::fit_frequencies(carriers);
            if(check&&std::abs(check->sample_ppm-p.sample)>25.)return p;
        }
        p.sample=fit->sample_ppm;p.shift=fit->shift_ppm;
        p.rms=fit->rms_hz;p.pairs=fit->pairs;p.valid=true;
        p.sample_sensitivity=fit->sample_ppm_per_hz;p.shift_sensitivity=fit->shift_ppm_per_hz;
        return p;
    }
    Plan plan() const {return plan(selection());}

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
                if(s>=low&&s<=low+10.)group|=1u<<j;
            }
            scales.consider(group);
        }
        return scales.accepted(audio,1);
    }
    unsigned carrier_group(unsigned carriers,unsigned scale_rows) const {
        const int minimum=scale_rows?2:3;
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
            if(std::popcount(group)<minimum||!plan(group|scale_rows).valid)return;
            // A single WWV scale can check two separated beats, but
            // cannot substitute for their missing frequency separation.
            if(std::popcount(scale_rows)==1) {
                const auto check=plan(group);
                if(!check.valid||std::abs(check.sample-plan(scale_rows).sample)>10.)return;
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
                if((j<i&&(bit&carriers))||(bit&scale_rows))propose((1u<<i)|bit);
            }
        }
        return rf.accepted(carriers,minimum);
    }
    unsigned defaults(unsigned pool) const {
        unsigned audio=0,carriers=0;
        for(std::size_t i=0;i<size_;++i)if((pool&(1u<<i))&&entries_[i].stable)
            (entries_[i].beat?carriers:audio)|=1u<<i;
        unsigned scales=scale_group(audio);
        if(!scales&&audio) {
            // Split scale votes can be resolved by a separate, already
            // corroborated carrier fit. Never use one pair to break a tie.
            const auto independent=carrier_group(carriers,0);
            if(!independent)return 0;
            const auto check=plan(independent);
            unsigned compatible=0;
            for(std::size_t i=0;i<size_;++i)if((audio&(1u<<i))&&
               std::abs(*entries_[i].sample-check.sample)<=10.)compatible|=1u<<i;
            scales=scale_group(compatible);
            if(!scales)return 0;
        }
        const auto group=carrier_group(carriers,scales);
        if(group)return group|scales;
        return std::popcount(scales)>=2?scales:0;
    }
    unsigned recent(std::uint64_t start) const {
        unsigned mask=0;
        for(std::size_t i=0;i<size_;++i)if(entries_[i].id>start)mask|=1u<<i;
        return mask;
    }
    void suggest() {
        if(manual_)return;
        const auto mask=defaults(recent(scan_start_));
        for(std::size_t i=0;i<size_;++i)entries_[i].selected=(mask&(1u<<i))!=0;
    }
    static std::string number(double x) {
        char text[32];
        std::snprintf(text,sizeof text,"%+.4f",x);
        return text;
    }
public:
    bool observe(const legacy::Frequency& f,const legacy::TimeProgress& status,double km=0,
                 std::uint64_t segment=0,TimePoint now=std::chrono::steady_clock::now(),
                 std::string_view source={}) {
        if(!status.live||f.group!="Time"||f.dial_hz<10000||f.dial_hz>30000000||
           !legacy::detail::time_preset_enabled(f.time_preset))return false;
        const bool usb=f.radio_mode=="USB"&&f.audio_hz==1000;
        const auto correction=applied(source);
        Entry e;
        e.rf=f.dial_hz+(usb?1000:0);
        e.measured=now;
        if(std::isfinite(km)&&km>0&&km<=20100)e.km=km;
        if(status.sample_ppb&&std::abs(double(*status.sample_ppb))<=200000&&
           ((f.time_preset==legacy::TimePreset::wwv&&f.radio_mode=="AM")||
            (f.time_preset==legacy::TimePreset::wwv_usb&&usb))) {
            const double scale=correction.sample_ppm+*status.sample_ppb*.001*(1+correction.sample_ppm*1e-6);
            if(std::abs(scale)<=200)e.sample=scale;
        }
        const auto c=status.carrier;
        if(usb&&c.seconds>=8&&c.seconds<=60&&std::abs(double(c.offset_microhz))<=25e6) {
            const double raw=(1000+c.offset_microhz*1e-6-correction.translation(f.dial_hz,"USB"))/(1+correction.sample_ppm*1e-6);
            // RBU's nominal carrier is 200 kHz / 3. Its catalog dial is
            // rounded to integer Hz, so the expected beat is 999 2/3 Hz.
            const double nominal=f.time_preset==legacy::TimePreset::rbu&&f.dial_hz==65667?
                200000./3.-65667.:1000.;
            if(std::abs(raw-nominal)<=25)e.beat=Beat{double(f.dial_hz),nominal,raw};
            e.seconds=c.seconds;
        }
        // Review scale and beat separately. A stable subcarrier can be
        // useful even if the RF carrier itself is biased by propagation.
        // A different receiver starts a separate set of candidates. Keep
        // the previous applied correction parked for its original device.
        if(!e.sample&&!e.beat)return false;
        if(source!=source_) {clear();source_=source;}
        bool changed=false;
        if(e.sample) {
            Entry audio;audio.rf=e.rf;audio.sample=e.sample;audio.km=e.km;audio.measured=now;
            audio.seconds=30; // Minimum accepted WWV phase window.
            audio.uncertainty=status.sample_uncertainty_ppb?status.sample_uncertainty_ppb*.001:50.;
            changed=store(audio,status.seconds,segment);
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
            if(entries_[at].id>scan_start_)e.history=entries_[at].history;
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
        if(!e.history.add(value,e.seconds,segment,seconds,e.measured,e.uncertainty))return false;
        const auto summary=e.history.summarize(e.beat?.015:10.);
        if(e.beat)e.beat->observed_hz=summary.value;
        else e.sample=summary.value;
        e.seconds=summary.seconds;e.stable=summary.stable;e.measured=summary.measured.value_or(e.measured);
        e.uncertainty=summary.spread+summary.uncertainty;
        e.id=++serial_;entries_[at]=e;
        return true;
    }
public:
    void begin_scan() {
        scan_start_=serial_;manual_=false;
        suggest();
    }
    void finish_scan() {suggest();}
    unsigned checked() const {return std::popcount(selection());}
    ReceiverCorrection applied(std::string_view source) const {
        return source==applied_source_?ReceiverCorrection{sample_,shift_}:ReceiverCorrection{};
    }
    void configure(legacy::Settings& settings,std::string_view dial,std::string_view mode,
                   std::string_view source={}) const {
        const auto correction=applied(source);
        settings.rx_sample_ppm=correction.sample_ppm;
        settings.rx_shift_hz=0;
        if(dial.empty()||correction.shift_ppm==0)return;
        std::uint64_t hz=0;
        auto [end,ec]=std::from_chars(dial.data(),dial.data()+dial.size(),hz);
        settings.rx_shift_hz=ec==std::errc{}&&end==dial.data()+dial.size()?correction.translation(double(hz),mode):0.;
    }
    bool toggle(std::string_view id) {
        for(std::size_t i=0;i<size_;++i)if(id==std::to_string(entries_[i].id)) {
            manual_=true;
            entries_[i].selected=!entries_[i].selected;
            return true;
        }
        return false;
    }
    std::uint64_t generation() const {return serial_;}
    // A new USB beat far from the other RFs helps separate tuning and
    // sampling errors. This ranks short visits only, never the actual fit.
    std::uint64_t carrier_separation(std::uint64_t start,std::uint64_t hz,std::uint64_t reserved) const {
        if(manual_)return 0;
        const auto distance=[hz](std::uint64_t rf){return rf>hz?rf-hz:hz-rf;};
        auto separation=distance(reserved);
        for(std::size_t i=0;i<size_;++i)
            if(entries_[i].id>start&&entries_[i].beat)
                separation=std::min(separation,distance(entries_[i].rf));
        return separation;
    }
    bool agreed_since(std::uint64_t start) const {
        if(manual_)return false;
        const auto mask=selection()&recent(start);
        // Outside manual review, suggest() already computed the current
        // sweep's consensus. Avoid repeating the pair search on every tick.
        if(!mask||(start!=scan_start_&&defaults(recent(start))!=mask))return false;
        const auto p=plan(mask);
        return p.valid&&p.beats>=2&&(p.beats>=3||p.scales>0);
    }
    void clear() {size_=0;manual_=false;scan_start_=0;}
    bool active() const {return sample_measured_.has_value()||shift_measured_.has_value();}
    void reset() {
        sample_=shift_=sample_error_=shift_error_=0;
        sample_measured_.reset();shift_measured_.reset();applied_source_.clear();
    }
    double sample_ppm() const {return sample_;}
    double shift_ppm() const {return shift_;}
    std::optional<TimePoint> sample_measured() const {return sample_measured_;}
    std::optional<TimePoint> shift_measured() const {return shift_measured_;}
    void allow(OscillatorAccess& access,std::string_view source,TimePoint now) const {
        if(applied_source_!=source)return;
        if(OscillatorAccess::recent(sample_measured_,now))access.improve(true,sample_error_);
        if(OscillatorAccess::recent(shift_measured_,now))access.improve(false,shift_error_);
    }
    bool can_apply() const {return plan().valid;}
    bool apply() {
        const auto p=plan();
        if(!p.valid||!p.measured)return false;
        if(applied_source_!=source_)reset();
        applied_source_=source_;
        sample_=p.sample;sample_measured_=p.measured;
        // Correction and permission are separate. Two points determine
        // a line exactly and give no independent check of its accuracy.
        double beat_error=std::max(.005,p.rms),scale_error=0;
        for(std::size_t i=0;i<size_;++i)if(entries_[i].selected) {
            const auto& e=entries_[i];
            if(e.sample)scale_error=std::max(scale_error,e.uncertainty+std::abs(*e.sample-p.sample));
            else beat_error=std::max(beat_error,e.uncertainty);
        }
        // Engineering allowances, not confidence intervals. The propagation
        // floor remains even for a perfect fit to the same transmitter.
        const bool checked=p.beats>=2&&p.beats+p.scales>=3;
        sample_error_=checked?std::max(.1,2*p.sample_sensitivity*beat_error):0;
        if(p.scales>=2)sample_error_=std::max(.1,scale_error);
        else if(p.scales&&checked)sample_error_=std::max(sample_error_,scale_error);
        if(p.beats) {
            shift_=p.shift;shift_measured_=p.measured;
            shift_error_=checked?std::max(.1,2*p.shift_sensitivity*beat_error):0;
        }
        return true;
    }
    std::string preview() const {
        const auto p=plan();
        std::string text="Active · shift "+number(shift_)+" · baseband "+number(sample_)+"\n";
        if(!p.valid) {
            if(!manual_&&size_) {
                const auto fresh=recent(scan_start_);
                const auto n=std::popcount(fresh);
                if(!n)return text+"Waiting for fresh references from this scan.";
                if(n==1)return text+"1 reference · waiting for corroboration.\n"
                    "A steady carrier alone gives no time code.";
                if(n==2) {
                    const auto pair=plan(fresh);
                    if(pair.valid&&pair.beats)return text+"Provisional · shift "+number(pair.shift)+
                        " · baseband "+number(pair.sample)+"\n1 pair · needs a third reference.\n"
                        "Auto checks readings when they agree.";
                }
                return text+std::to_string(n)+" references · no clear agreement.\n"
                    "Review readings or wait for more signals.";
            }
            if(!selection()||(!p.scales&&p.beats==1))return text+
                "Select two separated USB frequencies\nor one WWV baseband estimate.\nUse the same radio and audio device.";
            return text+"Unstable fit or conflicting estimates.\nCheck signals and frequency separation.";
        }
        text+=manual_?"Selected":"Suggested";
        text+=" · shift "+(p.beats?number(p.shift):"unchanged")+" · baseband "+number(p.sample)+"\n";
        text+=std::to_string(p.beats)+" RF · "+std::to_string(p.scales)+" WWV scales · "+
              std::to_string(p.pairs)+" pairs\n";
        if(!p.beats)return text+"Audio only · RF shift unchanged";
        if(p.pairs==1)return text+"Two points · no consistency check";
        return text+"RF residual RMS "+number(p.rms*1000)+" mHz · verify sources";
    }
    void publish(ui::FieldState& field) const {
        field.records.clear();field.selected.clear();
        for(std::size_t i=0;i<size_;++i) {
            const auto& e=entries_[i];
            ui::Record r;
            r.id=std::to_string(e.id);
            const auto hz=e.beat&&e.rf==66667?"66666.667":std::to_string(e.rf);
            r.cells.push_back({std::string(e.selected?"[x] ":"[ ] ")+hz+" Hz"+
                (e.beat?" · "+std::to_string(e.seconds)+" s USB":""),5,0,-5,17,12,
                e.selected?ui::TextTone::positive:ui::TextTone::normal});
            std::string line=e.beat?number(e.beat->observed_hz-e.beat->nominal_hz)+" Hz · ":"";
            line+=e.sample?"audio "+number(*e.sample)+" ppm":"unverified carrier";
            if(!e.stable)line+=" · unstable";
            else if(e.id<=scan_start_)line+=" · earlier";
            else if(e.km)line+=" · "+std::to_string(std::lround(e.km))+" km";
            r.cells.push_back({line,5,17,-5,16,11,ui::TextTone::muted});
            field.records.push_back(std::move(r));
        }
    }
};
}
