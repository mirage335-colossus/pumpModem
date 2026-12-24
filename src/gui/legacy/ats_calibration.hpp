#pragma once
#include "rf_cross_check.hpp"

namespace datapump::gui::legacy_ui {

// An operator-tuned receiver with an independent ADC. A stable beat seen
// through an unknown skywave path measures neither clock in isolation.
// Preserve every selected band's full error interval, even on exact fits.
struct AtsCalibration {
    using Time=FrequencyHistory::TimePoint;
    static constexpr auto lifetime=std::chrono::minutes(5);
    // Repeated visits matter only if WWV itself was observed each time.
    // Several fits from one capture still count as one visit.
    struct Confirmation {
        std::uint64_t visit=0;
        std::optional<Time> latest,previous;
        void observe(std::uint64_t current,Time now) {
            if(visit==current)return;
            visit=current;previous=latest;latest=now;
        }
        void expire(Time cutoff) {
            if(previous&&*previous<cutoff)previous.reset();
            if(latest&&*latest<cutoff)*this={};
        }
    };
    unsigned mask=0,low=0,high=0;
    double shift=0,error=0;
    bool checked=false,spacing_limited=false;
    Time measured{};

    bool covers(std::uint64_t dial) const {
        return checked&&dial>=low&&dial<=high;
    }
    static AtsCalibration assess(const RfCrossCheck& checks,
            const std::array<RfCrossCheck::Witness,RfCrossCheck::capacity>& witnesses,
            double current) {
        AtsCalibration best;
        bool tie=false;
        int votes=0;
        for(unsigned mask=1;mask<(1u<<checks.count);++mask) {
            const int n=std::popcount(mask);
            if(n<2||n<votes||n*2<=int(checks.count))continue;
            double left=100,right=-100,common_left=-100,common_right=100;
            unsigned supported=0,repeated=0,varying=0;
            AtsCalibration result;
            result.low=30000000;result.measured=Time::max();
            std::array<int,RfCrossCheck::capacity> phases{};
            for(unsigned i=0;i<checks.count;++i)if(mask&(1u<<i)) {
                const auto& row=checks.rows[i];
                const auto& s=row.lock;
                if(!s.stable||!s.measured||s.seconds<8)break;
                const auto w=std::ranges::find(witnesses,row.hz,&RfCrossCheck::Witness::hz);
                if(w==witnesses.end()||!w->phase_us||w->segment!=row.segment||
                   w->error<=0||w->error>.4||std::abs(s.value-1000-w->offset)>w->error)break;
                bool compatible=true;
                for(unsigned j=0;j<supported;++j)
                    if(std::abs(std::remainder(double(*w->phase_us)-phases[j],1e6))>50000)
                        compatible=false;
                if(!compatible)break;
                const unsigned dial=row.hz-1000;
                const double center=(1000.-s.value)*1e6/dial;
                // 0.5 Hz path stress, full individual free-running ADC
                // allowance and the scatter seen on this receiver's visits.
                const double radius=(.5+s.spread+std::abs(s.value)*50e-6)*1e6/dial;
                if(!std::isfinite(center)||std::abs(center)>20.+radius)break;
                common_left=std::max(common_left,center-radius);
                common_right=std::min(common_right,center+radius);
                left=std::min(left,center-radius);
                right=std::max(right,center+radius);
                result.low=std::min(result.low,dial);
                result.high=std::max(result.high,dial);
                result.mask|=row.bit;
                result.measured=std::min({result.measured,*s.measured,w->measured});
                repeated+=s.visits>=2;
                varying+=w->variable&&w->line_variable;
                phases[supported++]=*w->phase_us;
            }
            if(int(supported)!=n||common_left>common_right||common_left>20||common_right< -20||
               result.high-result.low<2500000)continue;
            // Don't move if the present setting can already explain any
            // band. Otherwise limit the step so both extremes improve.
            const double edge=std::clamp(current,left,right);
            const double limit=current+1.5*(edge-current);
            result.shift=std::clamp(std::clamp((left+right)*.5,std::min(limit,current),
                std::max(limit,current)),-20.,20.);
            // Keep 0.1 ppm for unobserved drift. This is a short-lived
            // engineering screen, not a hardware or propagation guarantee.
            result.error=std::max(right-result.shift,result.shift-left)+.1;
            result.checked=(n>=3||repeated>=2)&&result.error<=.5;
            result.spacing_limited=varying>=2;
            if(n==votes)tie=true;
            else {best=result;votes=n;tie=false;}
        }
        return tie?AtsCalibration{}:best;
    }
};
}
