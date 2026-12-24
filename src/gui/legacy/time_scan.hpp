#pragma once
#include "frequency_choices.hpp"
#include "time_choices.hpp"
#include "datapump/legacy/time_geography.hpp"
#include "datapump/legacy/time_observation.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <string_view>
#include <vector>

namespace datapump::gui::legacy_ui {
inline std::uint64_t time_rf(const legacy::Frequency& row) {
    return row.dial_hz+(row.radio_mode=="USB"?row.audio_hz:0);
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
            if(f.time_preset==T::wwv||f.time_preset==T::hla||f.time_preset==T::bpm||
               f.time_preset==T::lol||f.time_preset==T::rwm||f.time_preset==T::bpl)continue;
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
    bool reached(const TimeChoices& clocks,const FrequencyChoices& frequencies) const {
        return clocks.agreed_since(first_clock)&&frequencies.agreed_since(first_frequency);
    }
    bool revisit(bool deep,bool pending,const TimeChoices& clocks,const FrequencyChoices& frequencies) const {
        return pending&&!deep&&!reached(clocks,frequencies);
    }
};

// Listening budgets aim for repeatability. They cannot bound the systematic
// component of path delay or guarantee even one decoded frame.
struct TimeDwell {
    unsigned minimum,maximum,frames;
    double time_ms,beat_hz;
    static TimeDwell target(std::string_view id) {
        if(id=="quick")return {180,210,1,100,.050};
        if(id=="fine")return {365,540,4,10,.005};
        return {245,300,2,50,.010};
    }
    unsigned count=0,stable=0;
    std::optional<legacy::TimeFix> last;
    std::optional<int> beat;
    std::uint64_t last_s=0;
    bool signal=false,screen_complete=false;
    bool screening() const {return frames==1&&!signal;}
    bool qualified() const {return count>=frames&&stable>=10;}
    void observe(const legacy::TimeFix& fix) {
        if(!fix.live)return;
        signal=true;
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
        // Preserve weak candidates even when the carrier estimate has
        // temporarily dropped out. Isolated spectrum power is insufficient.
        const auto& evidence=s.notice.evidence;
        if(const auto* lf=std::get_if<legacy::LfProgress>(&evidence))
            signal|=lf->pulses>=3||lf->frames>0;
        else if(const auto* indicator=std::get_if<legacy::TimeIndicator>(&evidence))
            signal|=*indicator!=legacy::TimeIndicator::searching&&*indicator!=legacy::TimeIndicator::silent;
        else signal=true;
        signal|=s.carrier.seconds>=4||s.sample_ppb.has_value();
        if(s.seconds<=last_s)return;
        if(s.carrier.seconds<8||last_s+2<s.seconds) {stable=0;beat.reset();}
        last_s=s.seconds;
        if(s.carrier.seconds<8)return;
        if(!beat||std::abs(double(*beat)-s.carrier.offset_microhz)>beat_hz*1e6) {
            stable=0;beat=s.carrier.offset_microhz;
        }
        ++stable;
    }
    bool ready(double elapsed) const {
        // A slow poll or stale UI timer cannot stand in for actual audio.
        if(screening()&&screen_complete&&elapsed>=.5)return true;
        return elapsed>=maximum||(elapsed>=minimum&&qualified());
    }
};
}
