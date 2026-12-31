#include "session.hpp"
#include "coverage.hpp"
#include "datapump/tunnel/bell202.hpp"
#include "datapump/tunnel/sonate.hpp"
#include "datapump/virtual_radio/satellite.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace datapump::gui::tunnel_ui {
namespace {
using namespace tunnel;
constexpr double eps=1e-6;

// Virtual Auto only. Test a complete pass under each fixed orientation,
// traffic phase and trajectory. A separate draw per field would smooth
// out long fades. This is a screening rule, not a delivery probability.
constexpr unsigned poses=8, trajectories=3;
using Totals=std::array<unsigned,poses*trajectories>;
struct Practice {
    std::vector<Totals> prefix;
    unsigned positions(unsigned start,unsigned count) const {
        if(prefix.empty())return 0;
        unsigned result=std::numeric_limits<unsigned>::max();
        for(unsigned t=0;t<trajectories;++t) {
            std::array<unsigned,poses> useful;
            for(unsigned j=0;j<poses;++j) {
                const auto i=t*poses+j;
                useful[j]=prefix[start+count][i]-prefix[start][i];
            }
            // Require a strict majority for each orbit, including both
            // extremes. Never pool spare positions across different paths.
            std::ranges::sort(useful);
            result=std::min(result,useful[poses/2-1]);
        }
        return result;
    }
};

Practice practice_screen(const Settings& s,const Mission& mission,const Relay& relay,
                         double first,unsigned slots,sonate::Profile profile) {
    Practice result;
    const auto end=first+slots*sonate::spacing;
    const auto envelope=mission.prediction_envelope(relay.norad,first,end);
    const auto orbit=mission.tracking_orbit(relay.norad,first);
    const auto correction=mission.correction(relay.norad,first);
    if(!orbit||!envelope)return result;
    double drift=envelope->displacement_km();
    if(orbit->published()&&!correction) {
        const double days=std::max(std::abs(first-orbit->epoch_utc()),std::abs(end-orbit->epoch_utc()))/86400.;
        drift=std::max(drift,1.+virtual_radio::sonate_drift_km_day2*days*days);
    }
    const auto phase=correction.value_or(satellite::Adjustment{});
    const auto destination=s.destination.value_or(s.site);
    const double watts=satellite::ic7100_drive_watts(relay.uplink_hz,
        satellite::power_watts(s.tx_power,relay.uplink_hz,0.,satellite::PowerRamp::flat50));
    const auto drive=Bell202::amplitude*s.volume;
    if(!(watts>0&&drive>virtual_radio::packet_min_amplitude&&drive<virtual_radio::packet_clip_amplitude))
        return result;
    const double rx_radius=receive_radius(s,100,true);
    const double gain=s.downlink.antenna_gain_db-s.downlink.indoor_loss_db;
    // Plan for a receiver with the local noise selection. A guest's
    // actual station, archive and demodulator state are private.
    const double floor=s.downlink.noise_density_dbm_hz+
        10*std::log10(1.+std::pow(10.,s.practice_noise_db/10.));
    const auto residual=[&](double predicted,double actual) {
        return sonate_frequency_hz*(std::abs(predicted-actual)/299792.458+s.shift_ppm*1.e-6);
    };
    // Conservative stuffed lengths for a 96-character AX.25 field, with
    // 45+3 flags up and 18+4 down. Include turnaround and flight time.
    constexpr double up=1.30,down=1.13,delay=.36;
    const auto geometry=[&](double utc,satellite::Adjustment adjustment) {
        return sonate_geometry(*orbit,adjustment,s.site,destination,utc,up,down,delay);
    };
    result.prefix.resize(slots+1);
    for(unsigned k=0;k<slots;++k) {
        const double utc=first+k*sonate::spacing;
        auto& totals=result.prefix[k+1];
        totals=result.prefix[k];
        const auto field_plan=sonate::field_plan(sonate::slot_at(utc),profile);
        if(!field_plan.active)continue;
        const auto nominal=geometry(utc,phase);
        for(unsigned t=0;t<trajectories;++t) {
            auto offset=phase;
            offset.shift_seconds+=(int(t)-1)*drift/7.5;
            const auto path=t==1?nominal:geometry(utc,offset);
            double shadow=0;
            bool fits=true;
            for(unsigned i=0;i<3;++i) {
                const auto& a=path.up[i];
                const auto& b=path.down[i];
                // The uplink dial is held at its predicted midpoint.
                if(a.elevation_deg<5||b.elevation_deg<5||
                   residual(nominal.up[1].range_rate_km_s,a.range_rate_km_s)+1>packet_capture_hz||
                   residual(nominal.down[i].range_rate_km_s,b.range_rate_km_s)+(s.sonate_fm?50.:2.)>rx_radius)
                    fits=false;
                shadow=std::max(shadow,virtual_radio::installed_site_loss_db(s.site,a));
            }
            if(!fits)continue;
            const double required_cn0=sonate::planning_threshold(profile)+s.downlink.margin_db;
            SonateScenario scenario;
            scenario.tx_watts=watts;
            scenario.tx_gain_dbi=gain-shadow;
            for(unsigned j=0;j<poses;++j) {
                scenario.seed=0x53554e00u+j;
                double level=0;
                if(sonate_capture(path,scenario,level)!=SonateStatus::repeated)continue;
                bool audible=true;
                for(unsigned i=0;i<3;++i) {
                    const auto& p=path.down[i];
                    const auto field=sonate_downlink_field(destination,p,utc+up+delay+i*.5*down,scenario);
                    const double cn0=sonate_output_dbm+gain+20*std::log10(std::abs(field))-
                        virtual_radio::installed_site_loss_db(destination,p)-floor;
                    if(!(cn0>=required_cn0)){audible=false;break;}
                }
                if(audible)totals[t*poses+j]+=field_plan.count;
            }
        }
    }
    return result;
}

struct Candidate {
    Schedule plan;
    unsigned fresh=0;
    bool continuation=false;
    double edge_slack=0, peak_distance=0;
};

bool better(const Candidate& a,const Candidate& b) {
    // Physical Auto treats useful-reply rate as a separate observation
    // assumption. It prefers a window clearing the assumption and explicit
    // recorded-gap stress, while retaining the best nominal complete window
    // with reply_risk set when no candidate clears them.
    if(a.plan.reply_risk!=b.plan.reply_risk)return !a.plan.reply_risk;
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

struct Availability {
    unsigned fields=0,positions=0,fresh=0;
};
Availability availability(const Outgoing* resume,double first,unsigned count,sonate::Profile profile) {
    Availability result;
    for(unsigned i=0;i<count;++i) {
        const auto plan=sonate::field_plan(sonate::slot_at(first+i*sonate::spacing),profile);
        if(!plan.active)continue;
        ++result.fields;
        result.positions+=plan.count;
        for(unsigned p=0;p<plan.count;++p)
            if(!resume||!resume->attempted.test(plan.positions[p]))++result.fresh;
    }
    return result;
}

unsigned interrupted_active_fields(double first,unsigned count,sonate::Profile profile,unsigned length) {
    // The two spans are the observed 14 and 23 consecutive missing-decision
    // slot intervals. Treat them as full reply outages only for a transparent
    // deterministic stress bound. This assigns no probability or cause.
    unsigned worst=0;
    const unsigned gap=std::min(count,length);
    unsigned active=0;
    for(unsigned i=0;i<gap;++i)
        active+=sonate::field_plan(sonate::slot_at(first+i*sonate::spacing),profile).active;
    worst=std::max(worst,active);
    for(unsigned begin=1;begin+gap<=count;++begin) {
        active-=sonate::field_plan(sonate::slot_at(first+(begin-1)*sonate::spacing),profile).active;
        active+=sonate::field_plan(sonate::slot_at(first+(begin+gap-1)*sonate::spacing),profile).active;
        worst=std::max(worst,active);
    }
    return worst;
}

bool physical_auto(const Settings& s) {
    // Virtual-radio planning uses its own per-pose simulated receive path.
    // Keep its previous one-pass decision and do not apply the field-rate
    // assumption or physical-gap stress model to a fixture.
    return s.live&&!s.virtual_station&&s.sweep_policy==SweepPolicy::automatic&&!s.pass_percent;
}

Train field_train(unsigned required,sonate::Profile profile) {
    const auto bytes=sonate::bytes_per_field(profile);
    return {sonate::max_pass_slots,1,sonate::spacing,true,(required+bytes-1)/bytes};
}

std::optional<Candidate> best_in_pass(const Settings& settings,const Relay& relay,
        const satellite::Pass& pass,double ready,unsigned required,const Outgoing* resume,
        sonate::Profile profile,std::span<const satellite::Pass> unmasked,const Mission* practice,
        Schedule& declined,double minimum_span) {
    double open=pass.start_utc;
    double close=pass.end_utc;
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
    if(maximum<=0||maximum*sonate::spacing+eps<minimum_span)return {};
    std::optional<Practice> screen;
    if(practice) {
        // A later window may begin on an active key even if the first
        // begins in a quiet interval. Screen all phases independently.
        if(!settings.multipass&&maximum*sonate::bytes_per_field(profile)<required)return {};
        screen=practice_screen(settings,*practice,relay,grid_origin+first_i*sonate::spacing,
                               unsigned(end_i-first_i),profile);
    }

    std::optional<Candidate> best_complete,best_partial;
    for(std::int64_t index=first_i;index<end_i;++index) {
        const double key=grid_origin+index*sonate::spacing;
        if(key+eps<open||key<ready-eps)continue;
        const auto count=static_cast<unsigned>(std::min<std::int64_t>(maximum,end_i-index));
        if(count*sonate::spacing+eps<minimum_span)break;
        const double end=key+count*sonate::spacing;
        const auto available=availability(resume,key,count,profile);
        if(!available.fields)continue;
        Candidate c;
        if(screen) {
            if(!settings.multipass&&available.positions<required)continue;
            const auto usable=screen->positions(unsigned(index-first_i),count);
            if(!usable||(!settings.multipass&&usable<required+practice_repair_reserve)) {
                if(!declined.practice_positions||usable>*declined.practice_positions) {
                    declined.practice_positions=usable;
                    declined.sonate_profile=profile;
                    declined.train=field_train(required,profile);
                }
                continue;
            }
            c.plan.practice_positions=usable;
            c.plan.reply_risk=usable<required+practice_repair_reserve;
        }
        c.plan.divider=100; // Compatibility label. The slot waveform fixes its rate.
        c.plan.train=field_train(required,profile);
        c.plan.window={key,end,1,count};
        c.plan.single_pass=settings.sweep_policy==SweepPolicy::page||
            (!resume&&settings.sweep_policy==SweepPolicy::automatic&&
             !settings.pass_percent&&!settings.multipass);
        c.plan.extra_repair=available.positions>required;
        c.plan.limited_repair=available.positions<=required;
        c.plan.predicted_overlap_seconds=pass.end_utc-pass.start_utc;
        c.plan.minimum_span_seconds=minimum_span;
        c.plan.edge_obstructed_seconds=masked_seconds(pass,unmasked);
        c.plan.predicted_pass_start_utc=pass.start_utc;
        c.plan.predicted_peak_deg=pass.peak_elevation_deg;
        c.plan.predicted_geometry=!settings.live&&!settings.simulation_seconds;
        c.plan.sonate_required=required;
        c.plan.sonate_profile=profile;
        c.plan.active_fields=available.fields;
        c.plan.available_positions=available.positions;
        c.plan.fresh_positions=available.fresh;
        c.plan.partial=available.positions<required;
        if(physical_auto(settings)) {
            if(settings.usable_reply_percent<1||settings.usable_reply_percent>100)
                throw Error("Expected usable SONATE-2 reply percent must be between 1 and 100.");
            // This integer expected count is a planning scenario, independent
            // of the C/N0 calculation. A trial is one spacecraft field and
            // yields the profile's fixed number of positions if usable.
            const auto expected=[&](unsigned lost) {
                return (available.fields-lost)*settings.usable_reply_percent/100*sonate::bytes_per_field(profile);
            };
            const auto lost14=interrupted_active_fields(key,count,profile,14);
            const auto lost23=interrupted_active_fields(key,count,profile,23);
            c.plan.expected_positions=expected(0);
            c.plan.interruption_positions=lost23*sonate::bytes_per_field(profile);
            c.plan.expected_after_14=expected(lost14);
            c.plan.expected_after_23=expected(lost23);
            // Keep a four-position repair reserve for the full-pass scenario.
            // Separately stress one contiguous observed-length outage. These
            // criteria select/relabel Auto offers only. They never authorize
            // receiving changes to an approved transmission schedule.
            c.plan.reply_risk=c.plan.expected_positions<required+practice_repair_reserve||
                c.plan.expected_after_23<required;
        } else {
            c.plan.expected_positions=available.positions;
        }
        const double left=key-pass.start_utc;
        const double right=pass.end_utc-end;
        c.fresh=available.fresh;
        c.continuation=resume!=nullptr;
        c.edge_slack=std::min(left,right);
        c.peak_distance=std::abs(.5*(key+end)-pass.peak_utc);
        auto& best=available.positions>=required?best_complete:best_partial;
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
    using sonate::Profile;
    const bool pending=resume&&resume->sonate_required;
    const auto required=sonate::required_positions(planned_bytes);
    if(pending&&(resume->sonate_required!=required||
                 (!settings.sonate_auto&&resume->sonate_profile!=settings.sonate_profile)))
        throw Error("Pending SONATE-2 page protection or field profile changed. Discard the pending send first.");
    // A pending page keeps its approved calendar, even after a change in
    // modeled loss. Never reinterpret its attempted coordinates as another
    // waveform or silently spend the operator's requested reserve.
    auto profile=pending?resume->sonate_profile:settings.sonate_profile;
    const bool choose_profile=settings.sonate_auto&&!pending;
    if(settings.live||choose_profile) {
        const auto link=link_budget(budget(settings,relay));
        if(choose_profile)
            profile=link.planning_cn0_db_hz>=sonate::planning_threshold(Profile::balanced)?
                Profile::balanced:Profile::sensitive;
        // USB-D planning reference only. Simulations can exercise weaker
        // links, and the FM discriminator has its own acquisition limits.
        if(settings.live&&link.planning_cn0_db_hz<sonate::planning_threshold(profile))
            throw Error("SONATE-2 below the scheduled USB-D planning reserve · "+sonate_budget_label(link,profile)+
                        ". Check loss, gain and margin.");
    }
    Schedule empty;
    empty.divider=100;
    empty.train=field_train(required,profile);
    empty.sonate_required=required;
    empty.sonate_profile=profile;
    empty.single_pass=settings.sweep_policy==SweepPolicy::page||
        (!resume&&settings.sweep_policy==SweepPolicy::automatic&&
         !settings.pass_percent&&!settings.multipass);
    // Page and ordinary Auto require a complete source in one pass.
    // An explicit continuation or percentage can select partial progress.
    const auto shared=passes;
    std::vector<satellite::Pass> usable;
    if(settings.live&&predictions) {
        usable=usable_windows(settings,*predictions,relay,100,true,passes);
        passes=usable;
    }
    std::optional<Candidate> partial,complete;
    const auto practice=settings.live&&settings.virtual_station&&!resume&&
        settings.sweep_policy==SweepPolicy::automatic&&!settings.pass_percent?predictions:nullptr;
    for(const auto& pass:passes) {
        if(!usable_pass(pass))continue;
        const auto minimum=minimum_auto_span(settings,pass,shared);
        if(!empty.minimum_span_seconds)empty.minimum_span_seconds=minimum;
        const auto attempt=[&](Profile p) {
            return best_in_pass(settings,relay,pass,ready,required,resume,p,unmasked,practice,empty,minimum);
        };
        auto candidate=attempt(profile);
        // Try the lower-threshold calendar on this same pass before
        // looking ahead. A virtual pose screen can reject Balanced even
        // when the nominal link budget admits it.
        if(choose_profile&&profile==Profile::balanced&&(!candidate||candidate->plan.partial)) {
            auto backup=attempt(Profile::sensitive);
            if(backup&&(!candidate||!backup->plan.partial||better(*backup,*candidate)))
                candidate=std::move(backup);
        }
        if(!candidate)continue;
        if(!candidate->plan.partial) {
            if(!physical_auto(settings))return candidate->plan;
            if(!complete||(!candidate->plan.reply_risk&&complete->plan.reply_risk))
                complete=std::move(candidate);
            if(complete&&!complete->plan.reply_risk)return complete->plan;
            continue;
        }
        if(!empty.single_pass&&(!partial||better(*candidate,*partial)))partial=std::move(candidate);
    }
    if(complete)return complete->plan;
    return partial?partial->plan:empty;
}
} // namespace datapump::gui::tunnel_ui
