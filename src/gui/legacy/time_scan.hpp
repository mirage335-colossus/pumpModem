#pragma once
#include "../oscillator_access.hpp"
#include "frequency_choices.hpp"
#include "time_choices.hpp"
#include "datapump/legacy/time_geography.hpp"
#include "datapump/legacy/time_observation.hpp"
#include <algorithm>
#include <chrono>
#include <string_view>
#include <optional>
#include <vector>

namespace datapump::gui::legacy_ui {
inline std::uint64_t time_rf(const legacy::Frequency& row) {
    return row.dial_hz+(row.radio_mode=="USB"?row.audio_hz:0);
}

inline bool calendar_preset(legacy::TimePreset preset) {
    using T=legacy::TimePreset;
    switch(preset) {
    case T::wwv:case T::wwv_usb:case T::mikes:case T::lf60:case T::jjy:
    case T::dcf:case T::bpc:case T::als:case T::pcsk:case T::rbu:return true;
    default:return false;
    }
}

// Only local catalog and station data enter the scan. Each physical setting
// is visited once, including shared services with several catalog labels.
inline std::vector<std::size_t> time_queue(std::string_view scope,double lat,double lon) {
    using T=legacy::TimePreset;
    const auto catalog=legacy::frequencies();
    const auto distance=[&](const legacy::Frequency& f) {
        return legacy::detail::time_distance_km(f.time_preset,legacy::TimeSource::unknown,lat,lon,time_rf(f)).value_or(21000);
    };
    std::vector<std::size_t> result;
    for(std::size_t i=0;i<catalog.size();++i) {
        const auto& f=catalog[i];
        if(f.group!="Time"||f.dial_hz<ic7100.direct_rx_floor_hz||!legacy::detail::time_preset_enabled(f.time_preset))continue;
        if(scope=="hf"&&f.time_preset!=T::wwv_usb)continue;
        if(scope=="regional") {
            // Prefer off-carrier USB over filtered AM. Leave services
            // without a supported calendar to the all-dials survey.
            if(f.time_preset==T::wwv||!calendar_preset(f.time_preset))continue;
        }
        auto duplicate=std::find_if(result.begin(),result.end(),[&](auto j) {
            return f.radio_mode==catalog[j].radio_mode&&f.dial_hz==catalog[j].dial_hz;
        });
        if(duplicate==result.end())result.push_back(i);
        else if(distance(f)<distance(catalog[*duplicate]))*duplicate=i;
    }
    if(scope!="hf")std::stable_sort(result.begin(),result.end(),[&](auto a,auto b) {
        const auto left=distance(catalog[a]),right=distance(catalog[b]);
        if(left!=right)return left<right;
        // Visit a local LF standard as well as the HF outlets of the
        // same facility before truncating the regional shortlist.
        return catalog[a].dial_hz<catalog[b].dial_hz;
    });
    if(scope=="regional"&&!result.empty()) {
        const auto limit=distance(catalog[result.front()])+3000;
        while(result.size()>3&&(result.size()>6||distance(catalog[result.back()])>limit))result.pop_back();
    }
    return result;
}

enum class QuickAim { carrier,scale,time };

// A deadline belongs to one visit. Only fresh evidence can finish a scan.
// Preserve both kinds of evidence while searching for the missing one.
struct TimeScanGoal {
    std::uint64_t first_clock=0,first_frequency=0;
    bool wait_for_time=false,full_survey=false;

    TimeChoices::Cue cue(const TimeChoices& clocks) const {
        return clocks.reviewable_since(first_clock,!full_survey);
    }
    QuickAim aim(const TimeChoices& clocks,const FrequencyChoices& frequencies) const {
        if(wait_for_time&&cue(clocks)==TimeChoices::Cue::none)return QuickAim::time;
        return frequencies.has_scale_since(first_frequency)?QuickAim::carrier:QuickAim::scale;
    }
    bool done(const FrequencyChoices& frequencies,const TimeChoices& clocks) const {
        return frequencies.agreed_since(first_frequency)&&
               (!wait_for_time||cue(clocks)!=TimeChoices::Cue::none);
    }
};

// Listening budgets aim for repeatability. They cannot bound the systematic
// component of path delay or guarantee even one decoded frame.
struct TimeDwell {
    unsigned minimum,maximum,frames;
    double time_ms,beat_hz;
    bool retry=false;
    static TimeDwell target(std::string_view id,bool deeper=false) {
        if(id=="quick"||id=="quick-time")return {17,25,1,100,.015,deeper};
        if(id=="fine")return {365,540,4,10,.005};
        return {245,300,2,50,.010};
    }
    unsigned count=0,stable=0,latest_lock=0;
    std::optional<legacy::TimeFix> last;
    std::optional<int> beat;
    std::uint64_t last_s=0;
    bool signal=false,screen_complete=false,code=false,carrier_seen=false,scale_seen=false,cue_seen=false;
    bool quick() const {return frames==1;}
    bool screening() const {return !signal;}
    void observe_phase() {signal=code=cue_seen=true;}
    bool qualified() const {return count>=frames&&stable>=10;}
    void observe(const legacy::TimeFix& fix) {
        if(!fix.live)return;
        signal=code=cue_seen=true;
        const auto step=last?fix.utc_ms-last->utc_ms:0;
        if(!last||last->source!=fix.source||step<=0||step>60000||
           std::abs(std::chrono::duration<double,std::milli>(fix.observed-last->observed).count()-step)>time_ms)
            count=0;
        last=fix;++count;
    }
    void observe(const legacy::TimeProgress& s) {
        if(!s.live)return;
        if(s.activity) {
            screen_complete=true;
            signal|=*s.activity;
        }
        // A narrow line alone is no reason to wait several minutes. Keep
        // actual code and partial phase evidence across short fades.
        const auto& evidence=s.notice.evidence;
        if(const auto* lf=std::get_if<legacy::LfProgress>(&evidence))
            code|=lf->pulses>=3||lf->frames>0;
        else if(const auto* indicator=std::get_if<legacy::TimeIndicator>(&evidence)) {
            code|=*indicator!=legacy::TimeIndicator::searching&&*indicator!=legacy::TimeIndicator::silent;
            if(*indicator==legacy::TimeIndicator::silent&&s.seconds>=1)screen_complete=true;
        } else code=true;
        carrier_seen|=s.carrier.seconds>=4;
        latest_lock=s.carrier.seconds;
        scale_seen|=s.sample_ppb.has_value();
        code|=scale_seen||s.modulation;
        signal|=code||carrier_seen;
        if(s.seconds<=last_s)return;
        if(s.carrier.seconds<8||last_s+2<s.seconds) {stable=0;beat.reset();}
        last_s=s.seconds;
        if(s.carrier.seconds<8)return;
        if(!beat||std::abs(double(*beat)-s.carrier.offset_microhz)>beat_hz*1e6) {
            stable=0;beat=s.carrier.offset_microhz;
        }
        ++stable;
    }
    bool timing_window(legacy::TimePreset preset,QuickAim aim) const {
        // More frames on this same dial cannot break a split across RFs.
        if(!quick()||cue_seen||aim!=QuickAim::time||!calendar_preset(preset))return false;
        // Prefer evidence of actual modulation. Weak WWV may yield a
        // folded phase without a clean carrier or an early envelope.
        return code||(retry&&signal&&preset==legacy::TimePreset::wwv_usb);
    }
    bool scale_window(legacy::TimePreset preset,QuickAim aim) const {
        return quick()&&aim==QuickAim::scale&&code&&preset==legacy::TimePreset::wwv_usb;
    }
    unsigned limit(legacy::TimePreset preset,QuickAim aim) const {
        if(!quick())return maximum;
        if(timing_window(preset,aim)) {
            // WWV can report seconds after 62 s. LF calendars can
            // require two complete minutes after finding the boundary.
            if(preset==legacy::TimePreset::wwv_usb||preset==legacy::TimePreset::wwv)return 65;
            return 190;
        }
        if(scale_window(preset,aim))return 50;
        // On weak WWV revisits an intermittent lock can first reach the
        // eight-second fit threshold well after the ordinary 25 s visit.
        if(retry&&preset==legacy::TimePreset::wwv_usb&&carrier_seen&&!settled())return 45;
        if(preset==legacy::TimePreset::wwv)return 32; // AM audio scale starts at 30 s.
        return maximum;
    }
    bool settled() const {return stable>=10&&last_s>=minimum;}
    bool ready(double elapsed,legacy::TimePreset preset=legacy::TimePreset::automatic,
               QuickAim aim=QuickAim::carrier,bool need_frequency=true) const {
        if(elapsed>=limit(preset,aim))return true;
        if(!quick()) {
            // A full survey already covered these dials. Spend the longer
            // refresh windows on actual signals while rechecking quiet ones.
            if(retry&&screening()&&screen_complete&&elapsed>=8&&last_s>=8)return true;
            return elapsed>=minimum&&qualified();
        }
        // A delayed GUI poll cannot substitute for actual audio. The
        // half-second result comes from the detector's first 4,000 samples.
        const auto heard=[&](unsigned seconds){return elapsed>=seconds&&last_s>=seconds;};
        if(screening())return screen_complete&&(retry?heard(8):elapsed>=.5);
        if(timing_window(preset,aim))return false;
        // Do not retune one second before a recovering carrier can
        // qualify. Give an actual late 5–7 s lock up to three more
        // seconds and, for Quick + time, one more cue opportunity.
        if(!retry&&preset==legacy::TimePreset::wwv_usb&&need_frequency&&
           heard(16)&&!heard(19)&&((latest_lock>=5&&latest_lock<8)||
             (aim==QuickAim::time&&latest_lock>=8&&!cue_seen)))return false;
        // First sweep: two seconds of consistent estimates after the
        // eight-second lock are enough to look for independent evidence.
        // Let weak, fading lines reach the noncoherent support window.
        // A second sweep retains the full scale and weak-lock budgets.
        if(!retry&&preset==legacy::TimePreset::wwv_usb&&need_frequency&&
           ((heard(10)&&stable>=3)||(heard(16)&&carrier_seen)))return true;
        if(retry&&need_frequency&&preset==legacy::TimePreset::wwv_usb&&
           aim==QuickAim::scale&&carrier_seen&&!code)return false;
        if(!need_frequency&&(scale_seen||cue_seen))return true;
        if(!carrier_seen&&!code)return heard(preset==legacy::TimePreset::wwv_usb?(retry?22:16):10);
        // Stay through the bounded WWV scale window until the scan goal can
        // confirm a sufficiently qualified estimate. A low quality fit is a
        // reason to keep listening, since additional phase can improve it.
        if(need_frequency&&scale_window(preset,aim))return false;
        if(preset==legacy::TimePreset::wwv)return scale_seen;
        return elapsed>=minimum&&settled();
    }
    unsigned priority() const {
        // A repeating WWV envelope or code markers can produce information
        // about the audio clock. An unmodulated carrier cannot.
        // A failed scale estimate is only another sign of modulation.
        // Its size or apparent strength cannot earn a higher priority.
        if(code)return 1;
        if(carrier_seen)return 2;
        return signal?3:4;
    }
};
}
