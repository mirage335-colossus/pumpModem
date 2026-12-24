#pragma once
#include "frequency_choices.hpp"
#include "time_choices.hpp"
#include "datapump/legacy/time_geography.hpp"
#include "datapump/legacy/time_observation.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <span>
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
        if(f.group!="Time"||f.dial_hz<30000||!legacy::detail::time_preset_enabled(f.time_preset))continue;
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

// Snapshot only local generation counters. Existing proposals stay visible,
// but cannot decide that a new sweep has found its references.
struct TimeScanGoal {
    std::uint64_t first_clock=0,first_frequency=0;
    bool clock_ready(const TimeChoices& clocks,bool deep) const {
        return deep?clocks.agreed_since(first_clock):clocks.quick_timing(first_clock).settled();
    }
    bool reached(const TimeChoices& clocks,const FrequencyChoices& frequencies,bool deep=false) const {
        return clock_ready(clocks,deep)&&frequencies.agreed_since(first_frequency);
    }
    bool revisit(bool deep,bool pending,const TimeChoices& clocks,const FrequencyChoices& frequencies) const {
        // Wider scatter can justify another first-pass date. Never start a
        // deep sweep solely to refine a pair that already agrees.
        return pending&&!deep&&!reached(clocks,frequencies,true);
    }
};

// Only schedule between visits. The next unvisited dial stays at the
// queue head, so no partial frame or phase fit has to survive a retune.
struct QuickCarrierGap {
    using Time=std::chrono::steady_clock::time_point;
    static constexpr auto handover=std::chrono::seconds(12);
    static constexpr auto lead=std::chrono::seconds(4);
    static constexpr unsigned beat_seconds=20;
    std::size_t index;
    Time leave;

    static std::optional<QuickCarrierGap> plan(Time now,std::span<const std::size_t> pending,
            std::span<const std::size_t> tried,const TimeScanGoal& goal,
            const TimeChoices& clocks,const FrequencyChoices& frequencies,
            legacy::TimeCorrection sample=TimeChoices::local_pair()) {
        using T=legacy::TimePreset;
        if(pending.size()<2||goal.clock_ready(clocks,false)||frequencies.agreed_since(goal.first_frequency))return {};
        const auto catalog=legacy::frequencies();
        const auto& next=catalog[pending.front()];
        const auto p=next.time_preset;
        if(p!=T::wwv_usb&&p!=T::wwv&&p!=T::lf60&&p!=T::jjy&&p!=T::dcf)return {};
        const auto reserved=time_rf(next);
        if(clocks.dated_since(goal.first_clock,reserved))return {};
        const auto wait=clocks.until_minute(goal.first_clock,sample);
        if(!wait||*wait<2*handover+lead+std::chrono::seconds(beat_seconds))return {};
        std::optional<QuickCarrierGap> best;
        std::uint64_t separation=0;
        for(auto index:pending.subspan(1)) {
            const auto& f=catalog[index];
            if(f.radio_mode!="USB"||f.audio_hz!=1000||std::ranges::find(tried,index)!=tried.end())continue;
            const auto span=frequencies.carrier_separation(goal.first_frequency,time_rf(f),reserved);
            if(span<=separation)continue;
            best=QuickCarrierGap{index,now+std::chrono::duration_cast<Time::duration>(*wait-handover-lead)};
            separation=span;
        }
        return best;
    }
};

// Listening budgets aim for repeatability. They cannot bound the systematic
// component of path delay or guarantee even one decoded frame.
struct TimeDwell {
    unsigned minimum,maximum,frames;
    double time_ms,beat_hz;
    bool retry=false;
    static TimeDwell target(std::string_view id,bool deeper=false) {
        if(id=="quick")return {QuickCarrierGap::beat_seconds,deeper?300u:210u,1,100,.015,deeper};
        if(id=="fine")return {365,540,4,10,.005};
        return {245,300,2,50,.010};
    }
    unsigned count=0,stable=0;
    std::optional<legacy::TimeFix> last;
    std::optional<int> beat;
    std::uint64_t last_s=0;
    bool signal=false,screen_complete=false,code=false,carrier_seen=false,scale_seen=false;
    bool quick() const {return frames==1;}
    bool screening() const {return quick()&&!signal;}
    void observe_phase() {signal=code=true;}
    bool qualified() const {return count>=frames&&stable>=10;}
    void observe(const legacy::TimeFix& fix) {
        if(!fix.live)return;
        signal=code=true;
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
        scale_seen|=s.sample_ppb.has_value();
        code|=scale_seen;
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
    bool ready(double elapsed,legacy::TimePreset preset=legacy::TimePreset::automatic,
               bool need_clock=true,bool need_frequency=true) const {
        if(elapsed>=maximum)return true;
        if(!quick())return elapsed>=minimum&&qualified();
        // A delayed GUI poll cannot substitute for actual audio. The
        // half-second result comes from the detector's first 4,000 samples.
        const auto heard=[&](unsigned seconds){return elapsed>=seconds&&last_s>=seconds;};
        if(screening())return screen_complete&&(retry?heard(8):elapsed>=.5);
        // A newly admitted eight-second beat can complete a fit but
        // still be transient. Let the current carrier settle before leaving.
        if(!need_clock&&!need_frequency&&(count||scale_seen))return true;

        using T=legacy::TimePreset;
        const bool wwv=preset==T::wwv||preset==T::wwv_usb;
        const bool seek_date=need_clock&&calendar_preset(preset)&&!count;
        // A first WWV phase can appear just after a minute. Other decoders
        // can produce their first visible indication only at a frame edge.
        if(seek_date) {
            if(code)return false;
            if(retry&&carrier_seen)return false;
            if(wwv&&!heard(65))return false;
        }
        // In AM, a 100 Hz line alone is not an RF calibration. Give
        // the sideband phase fit its 30–60 s acquisition window.
        if(preset==T::wwv&&need_frequency&&!scale_seen&&!heard(65))return false;
        if(count&&(!need_frequency||stable>=10||preset==T::wwv))return true;
        if(heard(minimum)&&stable>=10)return true;
        if(!carrier_seen&&!code)return heard(retry?60:10);
        // Unstable or missing carrier. Keep a chance to measure the WWV
        // audio scale, then try another dial instead of waiting for a date
        // that is already known or cannot be provided on this service.
        return heard(retry?90:wwv?65:45);
    }
    unsigned priority() const {
        if(code&&!count)return 0;
        if(carrier_seen||count)return 1;
        return signal?2:3;
    }
};
}
