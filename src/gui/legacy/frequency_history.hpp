#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>

namespace datapump::gui::legacy_ui {

// One representative per minute of capture. Reports arrive twice a second
// from overlapping fits of up to 60 seconds. Neither extra polls nor another
// visit to this RF frequency may create an additional vote.
class FrequencyHistory {
public:
    using TimePoint=std::chrono::steady_clock::time_point;
    // Phase-fit error plus retained scatter must fit the same 10 ppm
    // agreement window used between independent WWV scale estimates.
    static constexpr double scale_tolerance=10.;
    struct Summary {
        double value=0;
        unsigned seconds=0;
        bool stable=false;
        std::optional<TimePoint> measured;
        double spread=0,uncertainty=0;
        unsigned visits=0;
    };
private:
    struct Reading {
        double value;
        unsigned seconds;
        TimePoint measured;
        double uncertainty;
        std::uint64_t segment,minute;
    };
    std::array<Reading,24> readings_{};
    unsigned count_=0;
public:
    bool empty() const {return count_==0;}
    bool add(double value,unsigned seconds,std::uint64_t segment,std::uint64_t elapsed,
             TimePoint measured=std::chrono::steady_clock::now(),double uncertainty=0) {
        const auto minute=elapsed?(elapsed-1)/60:0;
        if(!count_||segment!=readings_[count_-1].segment||minute!=readings_[count_-1].minute) {
            if(count_==readings_.size()) {
                std::move(readings_.begin()+1,readings_.end(),readings_.begin());
                --count_;
            }
            ++count_;
        } else {
            const auto& last=readings_[count_-1];
            // Scale updates overlap. Don't let a fade at the end of the
            // minute replace a qualified phase fit with a poor one.
            if(last.uncertainty>0&&last.uncertainty<=scale_tolerance&&uncertainty>scale_tolerance)
                return false;
            if(last.seconds>seconds||(last.seconds==seconds&&last.value==value&&last.uncertainty==uncertainty))return false;
        }
        readings_[count_-1]={value,seconds,measured,uncertainty,segment,minute};
        return true;
    }
    // Drop old representatives before a fresh scan evaluates consensus. Keep
    // the bucket identity with each reading so the next update can still
    // replace the latest retained minute when only part of history survives.
    bool expire(TimePoint cutoff) {
        const auto end=std::remove_if(readings_.begin(),readings_.begin()+count_,
            [cutoff](const auto& r){return r.measured<cutoff;});
        if(end==readings_.begin()+count_)return false;
        count_=static_cast<unsigned>(end-readings_.begin());
        return true;
    }
    Summary summarize(double tolerance,bool require_recent=false) const {
        if(!count_)return {};
        auto sorted=readings_;
        // A moving receiver can become stationary again. Three consecutive
        // consistent, separate visits can establish a new RF regime. A
        // single long observation split across minute buckets cannot.
        unsigned first=0;
        if(require_recent&&count_>3) {
            const auto& a=readings_[count_-3];
            const auto& b=readings_[count_-2];
            const auto& c=readings_[count_-1];
            if(a.segment!=b.segment&&a.segment!=c.segment&&b.segment!=c.segment&&
               std::max({a.value,b.value,c.value})-std::min({a.value,b.value,c.value})<=tolerance)
                first=count_-3;
        }
        std::sort(sorted.begin()+first,sorted.begin()+count_,[](auto a,auto b){return a.value<b.value;});
        const double median=.5*(sorted[(count_+first)/2].value+sorted[(count_+first-1)/2].value);
        Summary s;
        unsigned kept=0;
        std::optional<std::uint64_t> visit;
        double weight=0,low=median,high=median;
        for(unsigned i=first;i<count_;++i) {
            const auto r=readings_[i];
            if(std::abs(r.value-median)>tolerance)continue;
            if(visit!=r.segment) {++s.visits;visit=r.segment;}
            const auto w=std::min(r.seconds,30u);
            s.value+=w*r.value;weight+=w;
            s.seconds=std::max(s.seconds,r.seconds);
            low=std::min(low,r.value);high=std::max(high,r.value);
            s.uncertainty=std::max(s.uncertainty,r.uncertainty);
            if(!s.measured||r.measured<*s.measured)s.measured=r.measured;
            ++kept;
        }
        s.stable=2*kept>count_-first&&
            (!require_recent||std::abs(readings_[count_-1].value-median)<=tolerance);
        s.value=weight?s.value/weight:median;
        s.spread=std::max(s.value-low,high-s.value);
        return s;
    }
};
}
