#include "session.hpp"
#include "coverage.hpp"
#include "datapump/tunnel/bell202.hpp"
#include "datapump/tunnel/sonate.hpp"
#include "datapump/virtual_radio/satellite.hpp"

#include <algorithm>
#include <cmath>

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
        unsigned result=count;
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
                         double first,unsigned slots) {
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
                    if(!(cn0>=sonate::planning_cn0+s.downlink.margin_db)){audible=false;break;}
                }
                if(audible)++totals[t*poses+j];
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
        std::span<const satellite::Pass> unmasked,const Mission* practice,Schedule& declined) {
    if(!usable_pass(pass))return {};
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
    if(maximum<=0)return {};
    std::optional<Practice> screen;
    if(practice) {
        if(maximum<required)return {};
        screen=practice_screen(settings,*practice,relay,grid_origin+first_i*sonate::spacing,
                               unsigned(end_i-first_i));
    }

    std::optional<Candidate> best_complete,best_partial;
    for(std::int64_t index=first_i;index<end_i;++index) {
        const double key=grid_origin+index*sonate::spacing;
        if(key+eps<open||key<ready-eps)continue;
        const auto available=static_cast<unsigned>(std::min<std::int64_t>(maximum,end_i-index));
        if(!available)continue;
        const unsigned count=available;
        if(!count)continue;
        const double end=key+count*sonate::spacing;
        const auto fresh=fresh_count(resume,key,count);
        Candidate c;
        if(screen) {
            if(count<required)break;
            const auto usable=screen->positions(unsigned(index-first_i),count);
            if(usable<required+practice_repair_reserve) {
                declined.practice_positions=std::max(declined.practice_positions.value_or(0),usable);
                continue;
            }
            c.plan.practice_positions=usable;
        }
        c.plan.divider=100; // Compatibility label. The slot waveform fixes its rate.
        c.plan.train={sonate::max_pass_slots,1,sonate::spacing,true,required};
        c.plan.window={key,end,1,count};
        c.plan.single_pass=settings.sweep_policy==SweepPolicy::page||
            (!resume&&settings.sweep_policy==SweepPolicy::automatic&&!settings.pass_percent);
        c.plan.extra_repair=count>required;
        c.plan.limited_repair=count<=required;
        c.plan.predicted_overlap_seconds=pass.end_utc-pass.start_utc;
        c.plan.edge_obstructed_seconds=masked_seconds(pass,unmasked);
        c.plan.predicted_pass_start_utc=pass.start_utc;
        c.plan.predicted_peak_deg=pass.peak_elevation_deg;
        c.plan.predicted_geometry=!settings.live&&!settings.simulation_seconds;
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
    empty.single_pass=settings.sweep_policy==SweepPolicy::page||
        (!resume&&settings.sweep_policy==SweepPolicy::automatic&&!settings.pass_percent);
    // Auto and Page require a complete source in one pass. An operator's
    // explicit percentage limit can still select partial progress.
    std::vector<satellite::Pass> usable;
    if(settings.live&&predictions) {
        usable=usable_windows(settings,*predictions,relay,100,true,passes);
        passes=usable;
    }
    std::optional<Candidate> partial;
    const auto practice=settings.live&&settings.virtual_station&&!resume&&
        settings.sweep_policy==SweepPolicy::automatic&&!settings.pass_percent?predictions:nullptr;
    for(const auto& pass:passes) {
        auto candidate=best_in_pass(settings,relay,pass,ready,required,resume,unmasked,practice,empty);
        if(!candidate)continue;
        if(!candidate->plan.partial)return candidate->plan;
        if(!empty.single_pass&&(!partial||better(*candidate,*partial)))partial=std::move(candidate);
    }
    return partial?partial->plan:empty;
}
} // namespace datapump::gui::tunnel_ui
