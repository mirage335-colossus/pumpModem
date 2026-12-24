#pragma once
#include "../ui_contract.hpp"
#include "datapump/legacy/monitor.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <optional>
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
        // True only for a decoder's live relative phase observation. The
        // nearest-cycle alternative derived from a dated calendar is a
        // speculative display choice and must not enter automatic consensus.
        bool relative=false;
    };
    std::array<Entry,16> entries_{};
    std::size_t size_=0;
    std::uint64_t serial_=0,scan_start_=0;
    bool manual_=false,frozen_=false;
    // Each RF gets a single vote. A dated reading wins over relative
    // phase, then prefer the longest resolved cycle on that frequency.
    // Never extend the range of a cluster by chaining short differences.
    void consensus() {
        if(manual_||frozen_)return;
        std::array<std::size_t,16> ids{};
        std::size_t count=0;
        for(std::size_t i=0;i<size_;++i) {
            auto& e=entries_[i];e.selected=false;
            if(e.id<=scan_start_||!e.frequency_hz||(e.period&&!e.relative))continue;
            std::size_t at=0;
            while(at<count&&entries_[ids[at]].frequency_hz!=e.frequency_hz)++at;
            if(at==count)ids[count++]=i;
            else {
                const auto old=entries_[ids[at]].period;
                if(old&&(!e.period||e.period>old))ids[at]=i;
            }
        }
        if(count<2)return;
        unsigned dated=0,all=0;
        for(std::size_t j=0;j<count;++j) {
            const auto bit=1u<<ids[j];all|=bit;
            if(!entries_[ids[j]].period)dated|=bit;
        }
        const auto nearby=[&](unsigned mask) {
            unsigned nearest=21000,local=0;
            for(std::size_t i=0;i<size_;++i)if(mask&(1u<<i))
                nearest=std::min(nearest,entries_[i].km);
            for(std::size_t i=0;i<size_;++i)if((mask&(1u<<i))&&entries_[i].km<=nearest+3000)
                local|=1u<<i;
            return std::popcount(local)>=2?local:mask;
        };
        // A required set keeps a dated consensus intact when looking
        // for compatible partial cues. No single phase cue can outvote it.
        const auto majority=[&](unsigned pool,unsigned required) {
            unsigned best=0;
            bool tied=false;
            for(std::size_t i=0;i<size_;++i)if(pool&(1u<<i)) {
                unsigned group=0;
                for(std::size_t j=0;j<size_;++j)if(pool&(1u<<j)) {
                    const auto delta=entries_[j].correction.delta_us-entries_[i].correction.delta_us;
                    if(delta>=0&&delta<=100000)group|=1u<<j;
                }
                if((group&required)!=required)continue;
                if(std::popcount(group)>std::popcount(best)){best=group;tied=false;}
                else if(group!=best&&std::popcount(group)==std::popcount(best))tied=true;
            }
            const auto n=std::popcount(best);
            return !tied&&n>=2&&2*n>std::popcount(pool)?best:0u;
        };
        const auto full=majority(nearby(dated),0);
        if(!full&&std::popcount(dated)>=2)return; // unresolved calendar split
        const auto combined=majority(nearby(all),full?full:dated);
        const auto mask=combined?combined:full;
        for(std::size_t i=0;i<size_;++i)entries_[i].selected=(mask&(1u<<i))!=0;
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
    bool append(Value value,legacy::TimeSource source,unsigned period,std::uint64_t hz=0,double km=0,
                bool relative=false) {
        // Newest first. Even at capacity, never replace a checked row.
        auto at=size_;
        if(hz)for(std::size_t i=0;i<size_;++i) {
            const auto& old=entries_[i];
            if(old.frequency_hz==hz&&old.period==period&&old.relative==relative&&
               (!old.selected||(!manual_&&!frozen_))) {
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
                     km>=0&&km<21000?static_cast<unsigned>(std::round(km)):0,relative};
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
    bool phase(const legacy::TimePhase& cue,std::uint64_t hz=0,double km=0) {
        const auto p=cue.period_s;
        if((p!=1&&p!=60&&p!=3600)||std::abs(std::int64_t(cue.correction_us))>=500000LL*p)return false;
        return append({cue.correction_us,cue.captured,cue.wall_us},legacy::TimeSource::wwv,p,hz,km,true);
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
    struct QuickTiming {
        unsigned dates=0,target=2;
        bool settled() const {return dates>=target;}
    };
    QuickTiming quick_timing(std::uint64_t start) const {
        QuickTiming result;
        if(manual_)return result;
        std::int64_t low=0,high=0,sum=0;
        for(std::size_t i=0;i<size_;++i) {
            const auto& e=entries_[i];
            // Automatic selection already permits one vote per physical RF.
            if(e.id<=start||!e.selected||e.period)continue;
            const auto x=e.correction.delta_us;
            low=result.dates?std::min(low,x):x;
            high=result.dates?std::max(high,x):x;
            sum+=x;++result.dates;
        }
        const std::int64_t n=result.dates;
        if(n<2)return result;
        // Dropping one date moves the mean by |n*x-sum| / (n*(n-1)),
        // at most span/n. Quick budgets two to four dates for 10 ms
        // repeatability. Shared propagation and clock biases can remain.
        constexpr std::int64_t tolerance=10000;
        result.target=std::clamp<unsigned>((high-low+tolerance-1)/tolerance,2,4);
        if(std::max(high*n-sum,sum-low*n)<=tolerance*n*(n-1))
            result.target=std::min(result.target,result.dates);
        return result;
    }
    bool agreed_since(std::uint64_t start) const {return quick_timing(start).dates>=2;}
    bool dated_since(std::uint64_t start,std::uint64_t hz) const {
        if(manual_||!hz)return false;
        return std::any_of(entries_.begin(),entries_.begin()+size_,[&](const auto& e) {
            return e.id>std::max(start,scan_start_)&&!e.period&&e.frequency_hz==hz;
        });
    }
    // Scheduling hint only. Project a received calendar from its original
    // sample boundary. The host clock can be hours or days wrong and is
    // checked only for a step since capture. A single date can guide tuning.
    std::optional<std::chrono::microseconds> until_minute(std::uint64_t start,Value now=local_pair()) const {
        using namespace std::chrono;
        if(manual_||now.wall_us<0||now.wall_us>253402300799999000LL)return {};
        constexpr std::int64_t minute=60000000,day=1440*minute;
        std::int64_t reference=0,low=0,high=0,wait=minute;
        bool found=false;
        for(std::size_t i=0;i<size_;++i) {
            const auto& e=entries_[i];
            if(e.id<=std::max(start,scan_start_)||e.period||!e.frequency_hz)continue;
            const auto& v=e.correction;
            if(now.observed<v.observed)return {};
            const auto age=duration_cast<microseconds>(now.observed-v.observed);
            if(age>minutes(5))continue;
            if(std::abs(now.wall_us-v.wall_us-age.count())>legacy::ClockReview::clock_step_tolerance_ms*1000)
                return {};
            const auto utc=v.wall_us+v.delta_us;
            // Avoid projecting through a possible leap second at midnight.
            if(utc%day+age.count()>=day-minute)return {};
            const auto phase=(utc+age.count())%minute;
            if(!found) {reference=phase;found=true;}
            const auto offset=(phase-reference+minute+minute/2)%minute-minute/2;
            low=std::min(low,offset);high=std::max(high,offset);
            if(high-low>250000)return {};
            wait=std::min(wait,minute-phase);
        }
        if(!found)return {};
        return microseconds(wait);
    }
    // A new explicit scan requests a fresh recommendation. Keep old rows
    // available for review without letting a previous manual override, or a
    // previous calendar on the same dial, suppress this sweep's evidence.
    void begin_scan() {
        if(frozen_)return;
        scan_start_=serial_;manual_=false;consensus();
    }
    void finish_scan(Value now=local_pair()) {
        expire(now);
        consensus(); // honors manual choices made during this scan
    }
    unsigned checked() const {
        return std::count_if(entries_.begin(),entries_.begin()+size_,[](const auto& e){return e.selected;});
    }
    void clear() {size_=0;manual_=false;scan_start_=0;}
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
        return checked()!=0;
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
            row.cells.push_back({std::string(stamp)+(e.id<=scan_start_?" · earlier · ":" · ")+(e.frequency_hz?std::to_string(e.frequency_hz)+" Hz · ":"")+
                                 (e.period?"nearest cycle":e.km?"~"+std::to_string(e.km)+" km":"dated"),
                                 5,17,-5,16,11,ui::TextTone::muted});
            field.records.push_back(std::move(row));
        }
    }
};
}
