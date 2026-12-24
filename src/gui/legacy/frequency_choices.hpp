#pragma once
#include "../ui_contract.hpp"
#include "datapump/legacy/frequency_fit.hpp"
#include "datapump/legacy/frequencies.hpp"
#include "datapump/legacy/session.hpp"
#include "datapump/legacy/time_observation.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

namespace datapump::gui::legacy_ui {

// Measurements always use the original, uncompensated receiver coordinates.
// Selecting the same reading twice must never compound an earlier correction.
class FrequencyChoices {
    using Beat=legacy::detail::Beat;
    struct Entry {
        std::uint64_t id=0,rf=0;
        std::optional<Beat> beat;
        std::optional<double> sample;
        unsigned seconds=0;
        double km=0;
        bool selected=false;
    };
    std::array<Entry,16> entries_{};
    std::size_t size_=0;
    std::uint64_t serial_=0;
    double sample_=0,shift_=0;
    bool manual_=false;
    struct Plan {
        double sample=0,shift=0;
        unsigned scales=0,beats=0;
        double rms=0;
        bool valid=false;
    };
    unsigned selection() const {
        unsigned mask=0;
        for(std::size_t i=0;i<size_;++i)if(entries_[i].selected)mask|=1u<<i;
        return mask;
    }
    Plan plan(unsigned mask) const {
        Plan p;
        std::array<Beat,16> beats{};
        for(std::size_t i=0;i<size_;++i) {
            const auto& e=entries_[i];
            if(!(mask&(1u<<i)))continue;
            if(e.sample){p.sample+=*e.sample;++p.scales;}
            if(e.beat)beats[p.beats++]=*e.beat;
        }
        if(!p.scales) {
            const auto fit=legacy::detail::fit_frequencies({beats.data(),p.beats});
            if(!fit)return p;
            p.sample=fit->sample_ppm;p.shift=fit->shift_ppm;p.rms=fit->rms_hz;
        } else {
            p.sample/=p.scales;
            for(std::size_t i=0;i<size_;++i) {
                const auto& e=entries_[i];
                if((mask&(1u<<i))&&e.sample&&std::abs(*e.sample-p.sample)>25)return p;
            }
            // With independent audio scale measurements each USB carrier
            // gives its own fractional RF error. AM supplies no RF beat.
            for(unsigned i=0;i<p.beats;++i) {
                const auto b=beats[i];
                p.shift+=(b.nominal_hz-b.observed_hz*(1+p.sample*1e-6))*1e6/b.dial_hz;
            }
            p.shift=p.beats?p.shift/p.beats:shift_;
            for(unsigned i=0;i<p.beats;++i) {
                const auto b=beats[i];
                const auto error=b.observed_hz*(1+p.sample*1e-6)+b.dial_hz*p.shift*1e-6-b.nominal_hz;
                if(std::abs(error)>.030)return p;
                p.rms+=error*error;
            }
            if(p.beats) {
                p.rms=std::sqrt(p.rms/p.beats);
                if(p.rms>.015)return p;
                // A well-separated set of selected beats can check the
                // independent subcarrier estimate without using it in the fit.
                if(auto check=legacy::detail::fit_frequencies({beats.data(),p.beats});
                   check&&std::abs(check->sample_ppm-p.sample)>25.)return p;
            }
        }
        p.valid=std::abs(p.shift)<=20&&std::abs(p.sample)<=200;
        return p;
    }
    Plan plan() const {return plan(selection());}

    // Each RF frequency contributes at most one row per method. Do not let
    // a tie, repeated updates or two points fitting a line establish agreement.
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
    // Distance is only a preference within an already consistent group.
    // It must not rescue a tie or spoil the geometry of a carrier fit.
    unsigned nearby(unsigned mask,int minimum,unsigned base=0) const {
        double nearest=0;
        for(std::size_t i=0;i<size_;++i)if(mask&(1u<<i)) {
            const auto km=entries_[i].km;
            if(km>0&&(!nearest||km<nearest))nearest=km;
        }
        unsigned close=0;
        for(std::size_t i=0;i<size_;++i)if(mask&(1u<<i)) {
            const auto km=entries_[i].km;
            if(km>0&&km<=nearest+3000)close|=1u<<i;
        }
        return std::popcount(close)>=minimum&&plan(close|base).valid?close:mask;
    }
    unsigned defaults() const {
        unsigned audio=0,carriers=0;
        Majority scales;
        for(std::size_t i=0;i<size_;++i) {
            if(entries_[i].beat) {carriers|=1u<<i;continue;}
            audio|=1u<<i;
            const double low=*entries_[i].sample;
            unsigned group=0;
            for(std::size_t j=0;j<size_;++j) {
                const auto s=entries_[j].sample;
                if(s&&*s>=low&&*s<=low+10.)group|=1u<<j;
            }
            scales.consider(group);
        }
        const unsigned agreed=nearby(scales.accepted(audio,2),2);
        if(!agreed&&std::popcount(audio)>1)return 0;
        // Independent audio agreement fixes one unknown. Otherwise use
        // pairs only to propose a line and require a third carrier to agree.
        Majority rf;
        const int minimum=agreed?2:3;
        const auto propose=[&](unsigned seed) {
            const auto model=plan(seed);
            if(!model.valid)return;
            unsigned group=0;
            for(std::size_t i=0;i<size_;++i)if(auto b=entries_[i].beat) {
                const double residual=b->observed_hz*(1+model.sample*1e-6)
                                     +b->dial_hz*model.shift*1e-6-b->nominal_hz;
                if(std::abs(residual)<=.015)group|=1u<<i;
            }
            if(std::popcount(group)>=minimum&&plan(agreed|group).valid)rf.consider(group);
        };
        for(std::size_t i=0;i<size_;++i)if(entries_[i].beat) {
            if(agreed)propose(agreed|(1u<<i));
            else for(std::size_t j=0;j<i;++j)if(entries_[j].beat)propose((1u<<i)|(1u<<j));
        }
        const auto group=nearby(rf.accepted(carriers,minimum),minimum,agreed);
        // A lone subcarrier does not establish consensus. Where available,
        // require it to corroborate a three-carrier model before suggesting it.
        if(!agreed&&audio)return group&&plan(audio|group).valid?audio|group:0;
        return agreed|group;
    }
    static std::string number(double x) {
        char text[32];
        std::snprintf(text,sizeof text,"%+.4f",x);
        return text;
    }
    double translation(double dial,std::string_view mode) const {
        const double hz=shift_*1e-6*dial;
        if(std::abs(hz)>2000)return 0;
        if(mode=="USB"||mode=="USB-D")return hz;
        if(mode=="LSB"||mode=="LSB-D")return -hz;
        return 0;
    }
public:
    bool observe(const legacy::Frequency& f,const legacy::TimeProgress& status,double km=0) {
        if(!status.live||f.group!="Time"||!f.dial_hz||f.dial_hz>30000000)return false;
        const bool usb=f.radio_mode=="USB"&&f.audio_hz==1000;
        Entry e;
        e.rf=f.dial_hz+(usb?1000:0);
        if(std::isfinite(km)&&km>0&&km<=20100)e.km=km;
        if(status.sample_ppb&&(f.time_preset==legacy::TimePreset::wwv||f.time_preset==legacy::TimePreset::wwv_usb)) {
            const double scale=sample_+*status.sample_ppb*.001*(1+sample_*1e-6);
            if(std::abs(scale)<=200)e.sample=scale;
        }
        const auto c=status.carrier;
        if(usb&&c.seconds>=8&&c.seconds<=60&&std::abs(double(c.offset_microhz))<=25e6) {
            const double raw=(1000+c.offset_microhz*1e-6-translation(f.dial_hz,"USB"))/(1+sample_*1e-6);
            // RBU's nominal carrier is 200 kHz / 3. Its catalog dial is
            // rounded to integer Hz, so the expected beat is 999 2/3 Hz.
            const double nominal=f.time_preset==legacy::TimePreset::rbu&&f.dial_hz==65667?
                200000./3.-65667.:1000.;
            if(std::abs(raw-nominal)<=25)e.beat=Beat{double(f.dial_hz),nominal,raw};
            e.seconds=c.seconds;
        }
        // Review scale and beat separately. A stable subcarrier can be
        // useful even if the RF carrier itself is biased by propagation.
        bool changed=false;
        if(e.sample) {
            Entry audio;audio.rf=e.rf;audio.sample=e.sample;audio.km=e.km;
            changed=store(audio,status.seconds);
        }
        if(e.beat) {
            e.sample.reset();
            changed=store(e,status.seconds)||changed;
        }
        if(changed&&!manual_) {
            const auto mask=defaults();
            for(std::size_t i=0;i<size_;++i)entries_[i].selected=(mask&(1u<<i))!=0;
        }
        return changed;
    }
private:
    bool store(Entry e,std::uint64_t seconds) {
        // One best reading per RF and method. Manual selections are
        // immutable, including when the receiver retunes.
        for(std::size_t i=0;i<size_;++i) {
            auto& old=entries_[i];
            if(old.rf!=e.rf||old.beat.has_value()!=e.beat.has_value())continue;
            if(manual_&&old.selected)return false;
            if(e.seconds<old.seconds||(e.seconds==old.seconds&&seconds%30!=0))return false;
            if(old.seconds==e.seconds&&old.sample==e.sample&&old.km==e.km&&
               (!e.beat||old.beat->observed_hz==e.beat->observed_hz))return false;
            e.id=++serial_;old=e;return true;
        }
        auto at=size_;
        if(at==entries_.size()) {
            while(at&&manual_&&entries_[at-1].selected)--at;
            if(!at)return false;
            --at;
        } else ++size_;
        std::move_backward(entries_.begin(),entries_.begin()+at,entries_.begin()+at+1);
        e.id=++serial_;entries_[0]=e;return true;
    }
public:
    void configure(legacy::Settings& settings,std::string_view dial,std::string_view mode) const {
        settings.rx_sample_ppm=sample_;
        settings.rx_shift_hz=0;
        if(dial.empty()||shift_==0)return;
        std::uint64_t hz=0;
        auto [end,ec]=std::from_chars(dial.data(),dial.data()+dial.size(),hz);
        settings.rx_shift_hz=ec==std::errc{}&&end==dial.data()+dial.size()?translation(double(hz),mode):0.;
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
    bool agreed_since(std::uint64_t start) const {
        if(manual_)return false;
        unsigned mask=0;
        for(std::size_t i=0;i<size_;++i)
            if(entries_[i].id>start&&entries_[i].selected)mask|=1u<<i;
        const auto p=plan(mask);
        return p.valid&&(p.beats>=3||(p.scales>=2&&p.beats>=2));
    }
    void clear() {size_=0;manual_=false;}
    bool active() const {return sample_!=0||shift_!=0;}
    void reset() {sample_=shift_=0;}
    bool can_apply() const {return plan().valid;}
    bool apply() {
        const auto p=plan();
        if(!p.valid)return false;
        sample_=p.sample;shift_=p.shift;return true;
    }
    std::string preview() const {
        const auto p=plan();
        std::string text="Active · shift "+number(shift_)+" · baseband "+number(sample_)+"\n";
        if(!p.valid) {
            if(!p.scales&&p.beats<2)return text+"Select two separated USB frequencies\nor one WWV baseband estimate.\nUse the same radio and audio device.";
            return text+"Unstable fit or conflicting estimates.\nCheck signals and frequency separation.";
        }
        text+=manual_?"Selected":"Suggested";
        text+=" · shift "+(p.beats?number(p.shift):"unchanged")+" · baseband "+number(p.sample)+"\n";
        if(!p.scales)return text+"USB fit · "+std::to_string(p.beats)+" carriers\n"+
            (p.beats==2?"Two points · no consistency check":"Residual RMS "+number(p.rms*1000)+" mHz · verify source");
        return text+"Mean · "+std::to_string(p.scales)+" audio · "+std::to_string(p.beats)+" RF\nSession only · receive audio";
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
            if(e.km)line+=" · "+std::to_string(std::lround(e.km))+" km";
            r.cells.push_back({line,5,17,-5,16,11,ui::TextTone::muted});
            field.records.push_back(std::move(r));
        }
    }
};
}
