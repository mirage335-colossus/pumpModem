#pragma once
#include "../ui_contract.hpp"
#include "datapump/legacy/monitor.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>

namespace datapump::gui::legacy_ui {
// Local review history. Do not use chat, station names, or any other
// received string to construct a choice. Selection never authorizes a write.
class TimeChoices {
    using Steady=std::chrono::steady_clock;
    using Wall=std::chrono::system_clock;
    using Value=legacy::TimeCorrection;
    struct Entry {
        Value correction;
        std::uint64_t id=0;
        legacy::TimeSource source{};
        std::uint16_t period=0;
        bool selected=false;
        std::uint64_t frequency_hz=0;
        unsigned km=0;
    };
    std::array<Entry,16> entries_{};
    std::size_t size_=0;
    std::uint64_t serial_=0;
    bool manual_=false,frozen_=false;
    // Use the newest full calendar per distinct RF frequency. Require a
    // strict majority in a 100 ms window. Repeated frames, a second mode
    // on the same carrier and relative phase cannot manufacture a quorum.
    void consensus() {
        if(manual_||frozen_)return;
        std::array<std::size_t,16> ids{};
        unsigned count=0;
        for(std::size_t i=0;i<size_;++i) {
            auto& e=entries_[i];e.selected=false;
            if(e.period||!e.frequency_hz)continue;
            bool known=false;
            for(unsigned j=0;j<count;++j)known|=entries_[ids[j]].frequency_hz==e.frequency_hz;
            if(!known)ids[count++]=i;
        }
        if(count<2)return;
        // A distant path may share the same RF service and can have
        // substantial extra delay. When there are enough regional peers,
        // leave farther measurements for explicit review.
        unsigned nearest=21000,regional=0;
        for(unsigned i=0;i<count;++i)nearest=std::min(nearest,entries_[ids[i]].km);
        for(unsigned i=0;i<count;++i)
            if(entries_[ids[i]].km<=nearest+3000)++regional;
        if(regional>=2) {
            const auto end=std::remove_if(ids.begin(),ids.begin()+count,[&](auto i) {
                return entries_[i].km>nearest+3000;
            });
            count=static_cast<unsigned>(end-ids.begin());
        }
        const auto value=[&](std::size_t i){return entries_[i].correction.delta_us;};
        std::sort(ids.begin(),ids.begin()+count,[&](auto i,auto j){return value(i)<value(j);});
        unsigned best=0,first=0;
        bool tied=false;
        for(unsigned i=0;i<count;++i) {
            unsigned end=i+1;
            while(end<count&&value(ids[end])-value(ids[i])<=100000)++end;
            if(end-i>best){first=i;best=end-i;tied=false;}
            else if(end-i==best)tied=true;
        }
        if(!tied&&best>count/2)
            for(unsigned i=first;i<first+best;++i)entries_[ids[i]].selected=true;
    }

    static std::string amount(std::int64_t us) {
        char text[48];
        std::snprintf(text,sizeof text,"%+.3f ms",double(us)/1000.);
        return text;
    }
    static std::string label(const Entry& item) {
        switch(item.period) {
        case 1:return "WWV · 1 s";
        case 15:return "FT8 · 15 s";
        case 60:return "WWV · 1 min";
        case 3600:return std::string(legacy::time_source_name(item.source))+" · 1 h";
        default:return std::string(legacy::time_source_name(item.source));
        }
    }
    bool append(Value value,legacy::TimeSource source,unsigned period,std::uint64_t hz=0,double km=0) {
        // Newest first. Even at capacity, never replace a checked row.
        auto at=size_;
        if(hz)for(std::size_t i=0;i<size_;++i) {
            const auto& old=entries_[i];
            if(old.frequency_hz==hz&&old.period==period&&(!old.selected||(!manual_&&!frozen_))) {
                at=i;break;
            }
        }
        if(at==entries_.size()) {
            while(at&&entries_[at-1].selected)--at;
            if(!at)return false;
            --at;
        } else if(at==size_)++size_;
        std::move_backward(entries_.begin(),entries_.begin()+at,entries_.begin()+at+1);
        entries_[0]={value,++serial_,source,static_cast<std::uint16_t>(period),false,hz,
                     km>=0&&km<21000?static_cast<unsigned>(std::round(km)):0};
        consensus();
        return true;
    }
public:
    static Value local_pair() {
        using namespace std::chrono;
        const auto start=Steady::now();
        const auto wall=duration_cast<microseconds>(Wall::now().time_since_epoch()).count();
        return {0,start+(Steady::now()-start)/2,wall};
    }
    bool calendar(const legacy::TimeFix& fix,Value now=local_pair(),std::uint64_t hz=0,double km=0) {
        using namespace std::chrono;
        if(!fix.live||!legacy::valid_radio_frame(fix.source,fix.utc_ms)||fix.observed>now.observed||
           now.wall_us<0||now.wall_us>253402300799999000LL||
           fix.observed<now.observed-legacy::ClockReview::maximum_age)return false;
        const auto age=duration_cast<microseconds>(now.observed-fix.observed).count();
        Value v{fix.utc_ms*1000+age-now.wall_us,fix.observed,now.wall_us-age};
        // A wrong date or zone can leave useful clock phase. Do not fold
        // the dated estimate itself or include the alternative in consensus.
        constexpr std::int64_t hour=3600000000LL;
        if(std::abs(v.delta_us)>hour/2) {
            auto nearest=v;
            nearest.delta_us%=hour;
            if(nearest.delta_us>hour/2)nearest.delta_us-=hour;
            if(nearest.delta_us< -hour/2)nearest.delta_us+=hour;
            if(std::abs(nearest.delta_us)<hour/2)append(nearest,fix.source,3600,hz,km);
        }
        return append(v,fix.source,0,hz,km);
    }
    bool phase(const legacy::TimePhase& cue,std::uint64_t hz=0) {
        const auto p=cue.period_s;
        if((p!=1&&p!=60&&p!=3600)||std::abs(std::int64_t(cue.correction_us))>=500000LL*p)return false;
        return append({cue.correction_us,cue.captured,cue.wall_us},legacy::TimeSource::wwv,p,hz);
    }
    bool ft8(int us,Value now=local_pair()) {
        if(us < -1000000||us>1000000)return false;
        now.delta_us=us;
        return append(now,legacy::TimeSource::unknown,15);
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
        unsigned n=0;
        for(std::size_t i=0;i<size_;++i) {
            const auto& e=entries_[i];
            if(e.id>start&&e.selected&&!e.period)++n;
        }
        return n>=2;
    }
    void clear() {size_=0;manual_=false;}
    void freeze(bool held) {
        frozen_=held;
        if(!held)consensus();
    }
    bool expire(Value now=local_pair()) {
        if(frozen_)return false;
        const auto end=std::remove_if(entries_.begin(),entries_.begin()+size_,[&](const auto& e) {
            const auto& v=e.correction;
            const auto age=now.observed-v.observed;
            if(age<Steady::duration::zero()||age>legacy::ClockReview::maximum_age)return true;
            const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(age).count();
            return std::abs(now.wall_us-v.wall_us-elapsed)>50000;
        });
        const auto kept=static_cast<std::size_t>(end-entries_.begin());
        if(kept==size_)return false;
        size_=kept;consensus();return true;
    }
    bool selected() const {
        for(std::size_t i=0;i<size_;++i)if(entries_[i].selected)return true;
        return false;
    }
    std::span<const Value> selection(std::array<Value,16>& out) const {
        std::size_t n=0;
        for(std::size_t i=0;i<size_;++i)if(entries_[i].selected)out[n++]=entries_[i].correction;
        return {out.data(),n};
    }
    std::string preview() const {
        std::int64_t sum=0,low=0,high=0;
        unsigned count=0;
        bool partial=false;
        for(std::size_t i=0;i<size_;++i)if(entries_[i].selected) {
            const auto x=entries_[i].correction.delta_us;
            low=count?std::min(low,x):x;high=count?std::max(high,x):x;
            ++count;sum+=x;
            partial|=entries_[i].period!=0;
        }
        if(!count)return {};
        return amount(std::llround(double(sum)/count))+" · mean of "+std::to_string(count)+
            " · range "+amount(high-low)+"\n"+
            (partial?"Includes phase only · check nearest cycle and local time":"Full UTC · receive delay uncalibrated")+
            (manual_?"\nManual selection · Hold average to review.":"\nAgreement across frequencies · Hold average to review.");
    }
    void publish(ui::FieldState& field) const {
        field.records.clear();field.selected.clear();
        for(std::size_t i=0;i<size_;++i) {
            const auto& e=entries_[i];
            const auto s=static_cast<unsigned>(e.correction.wall_us/1000000%86400);
            char stamp[20];
            std::snprintf(stamp,sizeof stamp,"%02u:%02u:%02u",s/3600,s/60%60,s%60);
            ui::Record row;
            row.id=std::to_string(e.id);
            row.cells.push_back({std::string(e.selected?"[x] ":"[ ] ")+label(e)+"  "+amount(e.correction.delta_us),
                                 5,0,-5,17,12,e.selected?ui::TextTone::positive:ui::TextTone::normal});
            row.cells.push_back({std::string(stamp)+" · "+(e.frequency_hz?std::to_string(e.frequency_hz)+" Hz · ":"")+
                                 (e.period?"nearest cycle":e.km?"~"+std::to_string(e.km)+" km":"dated"),
                                 5,17,-5,16,11,ui::TextTone::muted});
            field.records.push_back(std::move(row));
        }
    }
};
}
