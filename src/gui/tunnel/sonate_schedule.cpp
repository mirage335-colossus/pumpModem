#include "session.hpp"

#include <algorithm>
#include <cmath>

namespace datapump::gui::tunnel_ui {
namespace {
using namespace tunnel;
constexpr double eps=1e-6;

struct Candidate {
    Schedule plan;
    unsigned fresh=0;
    bool continuation=false;
    double edge_slack=0, peak_distance=0;
};

bool better(const Candidate& a,const Candidate& b) {
    if(a.continuation&&a.fresh!=b.fresh)return a.fresh>b.fresh;
    if(a.plan.exchanges()!=b.plan.exchanges())return a.plan.exchanges()>b.plan.exchanges();
    if(std::abs(a.edge_slack-b.edge_slack)>eps)return a.edge_slack>b.edge_slack;
    return a.peak_distance<b.peak_distance;
}

bool usable_pass(const satellite::Pass& p) {
    return std::isfinite(p.start_utc)&&std::isfinite(p.end_utc)&&
           std::isfinite(p.peak_utc)&&p.start_utc>=0&&p.end_utc>p.start_utc&&
           p.end_utc<=253402300799.&&p.end_utc-p.start_utc<=satellite::pass_forecast_seconds;
}

unsigned fresh_count(const Outgoing* resume,double first,unsigned count) {
    if(!resume)return count;
    unsigned fresh=0;
    for(unsigned i=0;i<count;++i) {
        const auto slot=sonate::slot_at(first+i*sonate::spacing);
        if(!resume->attempted.test(slot.position))++fresh;
    }
    return fresh;
}

std::optional<Candidate> best_in_pass(const Settings& settings,const Relay& relay,
        const satellite::Pass& pass,double ready,unsigned required,const Outgoing* resume,
        const Mission* predictions,std::span<const satellite::Pass> unmasked) {
    if(!usable_pass(pass))return {};
    double open=pass.start_utc;
    double close=pass.end_utc;
    if(settings.live&&predictions) {
        const double guard=predictions->page_guard_seconds(relay.norad,pass.end_utc);
        if(!std::isfinite(guard)||guard<0||2*guard>=close-open)return {};
        open+=guard;
        close-=guard;
    }
    open=std::max(open,ready);
    if(!(close>open))return {};
    const double raw_budget=settings.pass_percent?
        (pass.end_utc-pass.start_utc)*settings.pass_percent*.01:
        pass.end_utc-pass.start_utc;
    if(!std::isfinite(raw_budget)||raw_budget<sonate::spacing)return {};
    const unsigned budget_slots=static_cast<unsigned>(std::min<double>(sonate::max_pass_slots,
        std::floor((raw_budget+eps)/sonate::spacing)));
    if(!budget_slots)return {};

    const double grid_origin=sonate::phase;
    const auto first_i=sonate::slot_after(std::max(0.,open-eps)).index;
    const auto end_i=static_cast<std::int64_t>(std::floor((close-grid_origin+eps)/sonate::spacing));
    if(end_i<=first_i)return {};
    const auto maximum=std::min<std::int64_t>(sonate::max_pass_slots,
        std::min<std::int64_t>(budget_slots,end_i-first_i));
    if(maximum<=0)return {};

    std::optional<Candidate> best_complete,best_partial;
    for(std::int64_t index=first_i;index<end_i;++index) {
        const double key=grid_origin+index*sonate::spacing;
        if(key+eps<open||key<ready-eps)continue;
        const auto available=static_cast<unsigned>(std::min<std::int64_t>(maximum,end_i-index));
        if(!available)continue;
        // Prefixes are nested. At a fixed start, length and the number
        // of fresh positions never decrease. Prediction validity through
        // a later end implies validity through every earlier end.
        unsigned count=available;
        if(predictions&&settings.live) {
            auto valid=[&](unsigned n) {
                return predictions->prediction_valid(relay.norad,key,key+n*sonate::spacing);
            };
            if(!valid(count)) {
                unsigned lo=0,hi=count;
                while(hi-lo>1) {
                    const auto mid=lo+(hi-lo)/2;
                    if(valid(mid))lo=mid;
                    else hi=mid;
                }
                count=lo;
            }
        }
        if(!count)continue;
        const double end=key+count*sonate::spacing;
        const auto fresh=fresh_count(resume,key,count);
        Candidate c;
        c.plan.divider=100; // Compatibility label. The slot waveform fixes its rate.
        c.plan.train={sonate::max_pass_slots,1,sonate::spacing,true,required};
        c.plan.window={key,end,1,count};
        c.plan.single_pass=settings.sweep_policy==SweepPolicy::page;
        c.plan.extra_repair=count>required;
        c.plan.limited_repair=count<=required;
        c.plan.predicted_overlap_seconds=pass.end_utc-pass.start_utc;
        c.plan.edge_obstructed_seconds=masked_seconds(pass,unmasked);
        c.plan.predicted_pass_start_utc=pass.start_utc;
        c.plan.predicted_peak_deg=pass.peak_elevation_deg;
        c.plan.predicted_geometry=!settings.live&&!settings.simulation_seconds&&predictions;
        c.plan.sonate_required=required;
        c.plan.fresh_positions=fresh;
        c.plan.partial=count<required;
        const double left=key-pass.start_utc;
        const double right=pass.end_utc-end;
        c.fresh=fresh;
        c.continuation=resume!=nullptr;
        c.edge_slack=std::min(left,right);
        c.peak_distance=std::abs(.5*(key+end)-pass.peak_utc);
        auto& best=count>=required?best_complete:best_partial;
        if(!best||better(c,*best))best=std::move(c);
    }
    return best_complete?best_complete:best_partial;
}
}

Schedule schedule_sonate(const Settings& settings,const Relay& relay,
        std::span<const satellite::Pass> passes,double ready,std::size_t planned_bytes,
        const Outgoing* resume,const Mission* predictions,
        std::span<const satellite::Pass> unmasked) {
    if(relay.id!="sonate-2")throw Error("Scheduled analog fields require SONATE-2.");
    if(!std::isfinite(ready)||ready<0||settings.pass_percent>100)
        throw Error("Invalid SONATE-2 schedule bounds.");
    if(resume&&std::isfinite(resume->last_key)&&resume->last_key>0)
        ready=std::max(ready,resume->last_key+sonate::spacing);
    if(resume&&resume->sonate_required&&resume->sonate_required!=sonate::required_positions(planned_bytes))
        throw Error("Pending SONATE-2 page protection changed. Discard the pending send first.");
    const unsigned required=resume&&resume->sonate_required?resume->sonate_required:
        sonate::required_positions(planned_bytes);
    Schedule empty;
    empty.divider=100;
    empty.train={sonate::max_pass_slots,1,sonate::spacing,true,required};
    empty.sonate_required=required;
    empty.single_pass=settings.sweep_policy==SweepPolicy::page;
    // Prefer any complete fit to a partial one. Explicit one-pass mode
    // declines partial work, even when there are no complete passes.
    std::optional<Candidate> partial;
    for(const auto& pass:passes) {
        auto candidate=best_in_pass(settings,relay,pass,ready,required,resume,predictions,unmasked);
        if(!candidate)continue;
        if(!candidate->plan.partial)return candidate->plan;
        if(!empty.single_pass&&(!partial||better(*candidate,*partial)))partial=std::move(candidate);
    }
    return partial?partial->plan:empty;
}
} // namespace datapump::gui::tunnel_ui
