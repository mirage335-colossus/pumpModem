#pragma once
#include "time_scan.hpp"

namespace datapump::gui::legacy_ui {

// The ATS has no assumed control connection. The operator must confirm each
// new USB dial before any samples can be associated with that frequency.
struct AtsGuide {
    TimeScanGoal goal;
    TimeDwell dwell=TimeDwell::target("quick");
    std::array<unsigned,6> outlets{5000000,10000000,15000000,2500000,20000000,25000000};
    std::array<unsigned,6> rank{};
    unsigned cursor=0,round=0;
    std::uint64_t segment=0;
    bool listening=false;
    unsigned target() const {return outlets[cursor];}
    std::string prompt() const {
        return "ALL · USB · tune "+std::to_string(target()-1000)+" Hz · confirm when settled";
    }
    void confirm() {
        dwell=TimeDwell::target("quick",round>0);
        listening=true;segment=0;
    }
    void next() {
        rank[cursor]=dwell.cue_seen&&dwell.carrier_seen?0:dwell.code?1:dwell.signal?2:3;
        listening=false;
        if(++cursor!=outlets.size())return;
        // Favor useful dials on each retry, still giving every outlet a turn.
        for(unsigned i=1;i<outlets.size();++i)for(unsigned j=i;j&&rank[j]<rank[j-1];--j) {
            std::swap(rank[j],rank[j-1]);std::swap(outlets[j],outlets[j-1]);
        }
        cursor=0;++round;
    }
    bool next_due(const legacy::TimeProgress& s,bool need_audio,bool have_rf) const {
        if(!s.live)return false;
        if(dwell.screening()&&dwell.screen_complete&&s.seconds>=(round?8u:2u))return true;
        // The independent line check and the earliest WWV tone scale each
        // need ten seconds. Give a weak first cue a little longer to appear.
        // Once RF is supported, a longer observation of a good source
        // is cheaper than six retunes to find the next WWV tone scale.
        if(need_audio&&have_rf&&dwell.cue_seen&&!s.spacing_variable)return s.seconds>=50;
        if(dwell.cue_seen&&dwell.stable>=3&&s.line_seconds>=10&&
           (!need_audio||!round||s.spacing_variable))return true;
        // In a weak recording the first seconds cue arrived at 62 s.
        // A promising narrow beat can precede a recognizable envelope.
        if(round&&(dwell.carrier_seen||dwell.code))return s.seconds>=65;
        return s.seconds>=(dwell.code?25u:16u);
    }
};
}
