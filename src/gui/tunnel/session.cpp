#include "session.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"
#include "coverage.hpp"
#include "field_search.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "radio.hpp"
#include "observation.hpp"
#include "packet_listen.hpp"
#include "pass_recording.hpp"
#include "packet_carrier.hpp"
#include "datapump/execution.hpp"
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/station_time.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "datapump/tunnel/tracking.hpp"
#include "datapump/tunnel/sonate.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <thread>

namespace datapump::gui::tunnel_ui {
tunnel::Mission& Memory::model(const Settings& s) {
    // Compare ownership even if the old endpoint has already closed.
    // Never complete a physical page with positions heard in practice,
    // or use practice quiet passes to authorize a physical probe.
    if(receiver_station.owner_before(s.virtual_station)||s.virtual_station.owner_before(receiver_station)) {
        clear_listeners();
        watch.clear();
        receiver_station=s.virtual_station;
    }
    if(!s.virtual_station)return mission;
    if(!practice||practice_station.lock()!=s.virtual_station||
       (s.simulation_imports&&practice_imports->pending_imports()!=s.simulation_imports->pending_imports())) {
        practice.emplace();
        practice_station=s.virtual_station;
        practice_imports=s.simulation_imports?s.simulation_imports->imports_only():
            satellite::ObservationExchange{}.imports_only();
        practice->exchange(practice_imports);
    }
    return *practice;
}

CaptureClock::Change CaptureClock::advance(tunnel::Mission& mission,Time mono,double host,
        int desired_ms,unsigned token,bool applying,bool new_segment,std::optional<bool> virtual_jump) {
    // Keep both baselines from the last unpaused iteration. Otherwise we
    // can consume the OS step here and see only the offset removal later.
    if(applying) {interrupted=true;return {.paused=true};}
    const double jump=host-last_host-std::chrono::duration<double>(mono-last_mono).count();
    // Sample UTC can legitimately outrun or lag the wall clock. Only a
    // change of virtual epoch breaks continuity, including Reset to UTC.
    const bool host_step=!virtual_jump&&std::abs(jump)>.075;
    if(virtual_jump.value_or(false)) {
        // Forward skips leave dated measurements usable on independent
        // later passes. Retire partial capture and all in-flight fits.
        if(host>last_host) {
            mission.suspend_observation_clock();
            mission.finish_observation_gap(true);
        } else mission.reset_observation_clock();
        *this=CaptureClock(mono,host,desired_ms,token);
        return {.reset=true,.rebase=true};
    }
    const bool reset=token!=generation||host_step||interrupted;
    const bool rebase=reset||std::abs(desired_ms-applied_ms)>75;
    // Drift at 50 ppm crosses 75 ms in only 25 minutes. Restart the DSP
    // segment without losing prior passes in the same corrected UTC frame.
    const bool discontinuous=rebase&&std::abs(jump+.001*(desired_ms-previous_ms))>.25;
    bool resumed=false;
    if(gap) {
        const auto seconds=std::chrono::duration<double>(mono-gap->start).count();
        if(reset||desired_ms||seconds>3600.||seconds<0.) {
            // Match the old corrected frame conservatively. Allow the
            // segment tolerance plus free-running drift, capped at 200 ms.
            resumed=!reset&&seconds>=0.&&seconds<=3600.&&desired_ms&&
                std::abs(desired_ms-gap->previous_ms)<=std::min(200.,75.+.050*seconds);
            resumed=mission.finish_observation_gap(resumed);
            gap.reset();
        }
    }
    if(discontinuous&&!resumed) {
        if(!reset&&!desired_ms) {
            gap=Gap{mono,previous_ms};
            mission.suspend_observation_clock();
        } else mission.reset_observation_clock();
    }
    if(rebase||new_segment)applied_ms=desired_ms;
    last_host=host;last_mono=mono;previous_ms=desired_ms;generation=token;interrupted=false;
    return {.host_step=host_step,.reset=reset,.rebase=rebase};
}

namespace {
using namespace std::chrono_literals;
using namespace tunnel;
constexpr double forecast_seconds=86400;
constexpr std::array auto_dividers{100u,50u};
double clock_now() {
    return virtual_radio::utc_now();
}
void pause(std::stop_token stop,double seconds) {
    const auto until=execution::Clock::now()+std::chrono::duration<double>(seconds);
    while(!stop.stop_requested()&&execution::Clock::now()<until)execution::sleep_for(20ms);
}

}
std::string time_label(double utc) {
    const auto when=static_cast<std::time_t>(utc);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm,&when);
#else
    gmtime_r(&when,&tm);
#endif
    std::ostringstream out;
    out<<std::put_time(&tm,"%m-%d %H:%M:%S UTC");
    return out.str();
}
std::string schedule_time_label(satellite::Site site,double utc) {
    return satellite::station_time(site,utc,true)+" · "+time_label(utc);
}
std::string schedule_window_label(satellite::Site site,double start,double end) {
    // Keep both local endpoints together. Collapse only identical dates
    // and zones, so midnight and offset transitions remain explicit.
    const auto range=[](const std::string& a,const std::string& b) {
        const auto date=a.find(' ');
        const auto zone=a.find(' ',date+1);
        if(zone!=std::string::npos&&zone==date+9&&b.size()>=zone&&
           a.compare(0,date+1,b,0,date+1)==0&&a.compare(zone,a.npos,b,zone)==0)
            return a.substr(0,zone)+"–"+b.substr(date+1);
        return a+" to "+b;
    };
    return range(satellite::station_time(site,start,true),satellite::station_time(site,end,true))+
        " · "+range(time_label(start),time_label(end));
}
bool observation_edge(const satellite::Pass& pass,double utc,bool armed,double last_activity) {
    const double duration=pass.end_utc-pass.start_utc;
    if(armed||pass.continuous||duration<300.||utc<pass.start_utc||utc>=pass.end_utc||
       (last_activity>=pass.start_utc&&last_activity<=utc))return false;
    return utc<pass.start_utc+24.||utc>=pass.end_utc-24.;
}
double survey_offset(double into_pass,bool stale,bool protected_rx,double held_hz,double reach_hz) {
    if(!stale||!std::isfinite(into_pass)||into_pass<0.)return 0.;
    if(protected_rx)return held_hz;
    // A physical visit lasts long enough for independent packet centers.
    // Revisit nominal between pairs of outer tiles. Do not digitally
    // remove these offsets from observations submitted to orbit fitting.
    constexpr std::array tiles{0.,900.,-900.,0.,1800.,-1800.,0.,2700.,-2700.,0.,3600.,-3600.};
    const auto pairs=std::clamp(std::ceil(reach_hz/900.),1.,4.);
    return tiles[static_cast<unsigned>(std::fmod(into_pass/12.,3.*pairs))];
}
bool exchange_fits(const Window& plan,double utc,double duration) {
    return plan.repetitions>0&&utc>=plan.open&&duration>0&&utc+duration<=plan.close;
}
Window window(const satellite::Pass& pass,double now,unsigned percent,double train) {
    if(!std::isfinite(train)||train<.001||train>7*86400||!std::isfinite(now)||percent>100||
       !(pass.end_utc>pass.start_utc)||now>=pass.end_utc)return {};
    // Choose complete extra sweeps, never a partial last record.
    const double duration=pass.end_utc-pass.start_utc;
    // Subtracting two Unix timestamps can shorten an exact boundary
    // by a fraction of a microsecond. Never move the actual horizon.
    if(train>duration+1e-6||train>pass.end_utc-now+1e-6)return {};
    const double budget=tunnel::pass_budget(tunnel::pass_use(percent),duration,train).usable_seconds;
    const double start=std::max(now,std::clamp(pass.peak_utc-budget/2,pass.start_utc,pass.end_utc-budget));
    const auto count=std::size_t(std::min(1024.,std::floor((std::min(budget,pass.end_utc-start)+1e-6)/train)));
    return {start,std::min(pass.end_utc,start+budget),count};
}
tunnel::DownlinkConfig budget(const Settings& s,const tunnel::Relay& r) {
    auto result=s.downlink;
    // Explicit scenario values, independent of local TX power and RF path.
    tunnel::configure_relay_channel(result,r.id);
    return result;
}
std::string sonate_budget_label(const tunnel::LinkBudget& link,tunnel::sonate::Profile profile) {
    // The 500 mW model can give 23.99 dB-Hz. Don't round a rejected
    // estimate up to the displayed admission threshold.
    const auto threshold=tunnel::sonate::planning_threshold(profile);
    const int digits=std::abs(link.planning_cn0_db_hz-threshold)<.05?2:1;
    std::ostringstream text;
    text<<std::fixed<<std::setprecision(digits)<<"modeled C/N₀ "<<link.planning_cn0_db_hz
        <<" dB-Hz after margin ("<<std::setprecision(1)<<threshold<<" dB-Hz required for live TX)";
    if(profile!=tunnel::sonate::Profile::sensitive)
        text<<" · Experimental USB-D estimate only · multi-byte acquisition may need more signal";
    return text.str();
}
const tunnel::Relay* choose(const tunnel::Mission& mission,const Settings& s,double utc,
                            std::size_t bytes,bool file,bool noise) {
    if(s.target!="auto")return tunnel::relay(s.target);
    const tunnel::Relay* selected=nullptr;
    double best=1e30;
    for(const auto& r:tunnel::relays()) {
        if(!s.live&&!s.schedules(r.id))continue;
        if(!tunnel::available(r,s.divider?s.divider:auto_dividers.front()))continue;
        double score=1e20;
        if(!s.live&&!s.simulation_seconds) {
            // Compare complete simulated opportunities, not just the first rise.
            // Keep a relay for the no-fit diagnostic if none of them can carry it.
            const auto plan=schedule(s,r,{},utc+3,bytes,file,nullptr,noise,&mission);
            if(plan.window.repetitions)score=plan.window.open-utc+(plan.partial?forecast_seconds:0.);
        } else {
            // Passive tracking is local and independent of TX preferences.
            // Live transmission screens Other only after selecting a broadcast.
            const auto f=mission.forecast(r.id,utc,5,forecast_seconds);
            score=f.current?-f.current->peak_elevation_deg:f.next?f.next->start_utc-utc:1e20;
        }
        if(score<best){selected=&r;best=score;}
    }
    return selected;
}

double masked_seconds(const satellite::Pass& visible,std::span<const satellite::Pass> baseline) {
    for(const auto& pass:baseline) {
        if(pass.end_utc<=visible.start_utc||pass.start_utc>=visible.end_utc)continue;
        return std::max(0.,visible.start_utc-pass.start_utc)+std::max(0.,pass.end_utc-visible.end_utc);
    }
    return 0;
}

std::vector<satellite::Pass> pass_geometry(const Settings& s,const tunnel::Mission& mission,
        const tunnel::Relay& relay,double ready,double horizon,double minimum) {
    // Apply the same model handoff as Mission::forecast. A checked
    // trajectory can expire before a later broadcast opportunity.
    const auto predict=[&](double at,double span) {
        auto orbit=mission.tracking_orbit(relay.norad,at);
        if(!orbit)return std::vector<satellite::Pass>{};
        const auto adjustment=mission.correction(relay.norad,at).value_or(satellite::Adjustment{});
        return satellite::predict_passes(*orbit,s.site,at,span,adjustment,minimum);
    };
    const auto checked=mission.tracking_orbit(relay.norad,ready);
    const auto parent=mission.orbit(relay.norad);
    if(checked&&parent&&(checked->gp()!=parent->gp()||mission.correction(relay.norad,ready))) {
        const auto f=mission.forecast(relay.id,ready,minimum,horizon);
        const auto until=f.valid_until_utc;
        if(f.corrected&&until>ready&&until<ready+horizon) {
            auto passes=predict(ready,until-ready);
            for(auto& pass:passes)pass.end_utc=std::min(pass.end_utc,until);
            for(auto pass:predict(until,ready+horizon-until)) {
                pass.start_utc=std::max(pass.start_utc,until);
                passes.push_back(pass);
            }
            return passes;
        }
    }
    return predict(ready,horizon);
}

static bool prefer_page(const Settings& s,unsigned divider) {
    return (!divider||divider>=5)&&(s.sweep_policy==SweepPolicy::automatic||
           (s.sweep_policy==SweepPolicy::pass_budget&&s.pass_percent));
}

std::size_t planning_bytes(const Settings& s,std::span<const std::uint8_t> text,bool file) {
    const bool page=s.sweep_policy==SweepPolicy::page||
        prefer_page(s,s.divider);
    if(file)return text.size();
    const auto layout=tunnel::text_layout(text);
    // Round a partial byte up to its actual protection class. Keep the
    // literal bulk size intact when no unsigned page will be sent.
    if(!s.keys.signing&&page&&layout.bytes) {
        if(layout.nano())return layout.bytes;
        if(layout.micro())return std::max<std::size_t>(3,layout.bytes);
        if(layout.tiny())return tunnel::tiny_page_source_bytes;
        if(layout.compact())return std::max(tunnel::tiny_page_source_bytes+1,layout.bytes);
        return std::max(tunnel::short_page_source_bytes+1,layout.bytes);
    }
    return layout.bytes;
}

Train train_for(const Settings& s,unsigned divider,std::size_t bytes,bool file) {
    using namespace tunnel;
    const bool compact=!file&&!s.keys.signing&&bytes<=page_source_bytes;
    const bool page=s.sweep_policy==SweepPolicy::page||(prefer_page(s,divider)&&compact);
    if(page&&!compact)throw Error("Page requires unsigned text up to 16 bytes or a compact 50-bit message. Choose Auto or a bulk sweep policy.");
    const auto cell=source_cell_size(divider);
    const auto records=page?1:(std::max<std::size_t>(1,bytes)+(s.keys.signing?200:0)+cell-1)/cell;
    unsigned sweeps=0;
    switch(s.sweep_policy) {
    case SweepPolicy::page:
    case SweepPolicy::automatic:
        if(page)sweeps=divider==100?1:divider<=5?3:2;
        else sweeps=divider==1||divider>=25?1:2;
        break;
    case SweepPolicy::pass_budget:
        if(page)sweeps=divider==100?1:2;
        break;
    case SweepPolicy::twice:sweeps=2;break;
    case SweepPolicy::three_times:sweeps=3;break;
    }
    const auto stripes=records*stripes_per_record(divider,page);
    const auto minimum=page&&divider==100?minimum_slow_page_exchanges:page&&divider==50?stripes:0;
    return {stripes,sweeps,exchange_seconds(divider,.35,page),page,minimum};
}

double minimum_auto_span(const Settings& s,const satellite::Pass& local) {
    if(s.sweep_policy!=SweepPolicy::automatic||s.pass_percent)return 0.;
    return auto_pass_fraction*(local.end_utc-local.start_utc);
}

Window complete_window(std::span<const satellite::Pass> passes,double now,unsigned percent,const Train& t,
                       double minimum_span_seconds) {
    if(!(t.exchange>0.)||!t.stripes||!(minimum_span_seconds>=0.)||
       minimum_span_seconds>satellite::pass_forecast_seconds)return {};
    const auto minimum_exchanges=std::ceil(std::max(0.,minimum_span_seconds-1.e-6)/t.exchange);
    if(minimum_exchanges>tunnel::maximum_projected_exchanges)return {};
    const auto needed=static_cast<std::size_t>(minimum_exchanges);
    for(const auto& pass:passes) {
        const double duration=pass.end_utc-pass.start_utc;
        if(!std::isfinite(duration)||duration<=0||percent>100)continue;
        const double allowance=percent?duration*percent*.01:duration;
        if(t.minimum_stripes) {
            // Fit whole exchanges, including a partial incremental sweep.
            const auto lower=std::max(needed,t.minimum_stripes);
            for(auto count=std::max(needed,t.stripes*t.sweeps);count>=lower;--count) {
                if(t.exchange*count>allowance+1e-6)continue;
                auto plan=window(pass,now,0,t.exchange*count);
                if(plan.repetitions) {
                    plan.repetitions=(count+t.stripes-1)/t.stripes;
                    plan.page_exchanges=count;
                    return plan;
                }
            }
            continue;
        }
        // Keep every page in the first usable pass. Spend spare time on
        // whole additional sweeps, never sacrifice a complete first sweep.
        const auto minimum_sweeps=std::max<std::size_t>(1,needed/t.stripes+(needed%t.stripes!=0));
        if(minimum_sweeps>1024)return {};
        for(auto n=std::max<std::size_t>(minimum_sweeps,t.sweeps);n>=minimum_sweeps;--n) {
            if(t.page&&t.seconds(n)>allowance+1e-6)continue;
            auto plan=window(pass,now,percent,t.seconds(n));
            if(plan.repetitions) {
                if(t.sweeps)plan.repetitions=n;
                return plan;
            }
            if(!t.page)break;
        }
    }
    return {};
}

// Spend an interruption reserve only to choose between eligible page
// profiles. Neither a simulation mask nor this stress case mutes live RX.
static bool page_recovery_margin(const Schedule& candidate,const satellite::Pass& pass,
                                 unsigned blocked_percent,std::size_t planned_bytes) {
    using namespace tunnel;
    const auto count=candidate.window.page_exchanges;
    if(!count||count>maximum_projected_exchanges)return false;
    std::vector<std::uint8_t> available(count,1);
    const double span=pass.end_utc-pass.start_utc;
    for(std::size_t i=0;i<count;++i) {
        const double middle=candidate.exchange_start(i)+candidate.train.exchange*.5;
        available[i]=!pass_edge_blocked(span,middle-pass.start_utc,blocked_percent);
    }
    // Test every placement of a contiguous 17% blackout on top of the
    // horizon loss. Keep two surplus initialization rows and six spare
    // inner symbols (three unknown errors).
    const auto parity=planned_bytes&&planned_bytes<=2?nano_page_parity_symbols:
        planned_bytes&&planned_bytes<tiny_page_source_bytes?micro_page_parity_symbols:
        planned_bytes<=tiny_page_source_bytes?tiny_page_parity_symbols:
        planned_bytes<=short_page_source_bytes?short_page_parity_symbols:page_parity_symbols;
    const auto needed=page_body_symbols-parity;
    const auto gap=(17*count+99)/100;
    auto interrupted=available;
    for(std::size_t start=0;start+gap<=count;++start) {
        interrupted=available;
        std::fill_n(interrupted.begin()+start,gap,0);
        const auto evidence=project_record_erasures(candidate.divider,interrupted,true);
        const auto received_body=evidence.observed_record_bytes/2-evidence.observed_initialization_symbols;
        if(evidence.missing_initialization_coordinates||evidence.observed_initialization_symbols<10||
           received_body<needed+6)return false;
    }
    return true;
}

std::size_t Schedule::exchanges() const {
    if(window.page_exchanges)return window.page_exchanges;
    if(train.minimum_stripes)return train.minimum_stripes;
    return train.stripes*(window.repetitions?window.repetitions:std::max(1u,train.sweeps));
}

Schedule schedule(const Settings& s,const tunnel::Relay& relay,std::span<const satellite::Pass> passes,
                  double ready,std::size_t bytes,bool file,const Outgoing* resume,bool noise,
                  const tunnel::Mission* predictions) {
    using namespace tunnel;
    std::vector<satellite::Pass> geometry, unmasked_geometry;
    satellite::Pass simulated{};
    const bool predicted=!s.live&&s.simulation_seconds==0;
    if(!s.live&&s.simulation_seconds>0) {
        const double duration=s.simulation_seconds;
        simulated={0,duration,duration/2,90};
        passes=std::span(&simulated,1);ready=0;
    } else if(predicted) {
        // Ten degrees represents a routine low-elevation vegetation/roof mask.
        // The 5 degree live threshold remains a geometry floor and is not a TX grant.
        if(predictions) {
            unmasked_geometry=pass_geometry(s,*predictions,relay,ready,forecast_seconds,5);
            geometry=s.simulation_clear_horizon?unmasked_geometry:
                pass_geometry(s,*predictions,relay,ready,forecast_seconds,10);
        }
        passes=geometry;
    }
    const bool scheduled=relay.id=="sonate-2"&&!noise&&!s.divider&&!file&&
        !s.keys.signing&&bytes<=page_source_bytes&&
        (s.sweep_policy==SweepPolicy::page||prefer_page(s,0))&&(!resume||resume->sonate_required);
    if(resume&&resume->sonate_required&&!scheduled)
        throw Error("SONATE-2 pending page profile changed. Discard the pending send first.");
    if(scheduled) {
        if(!resume&&ready>=137438953472.-forecast_seconds)bytes=std::max<std::size_t>(5,bytes);
        return schedule_sonate(s,relay,passes,ready,bytes,resume,predictions,unmasked_geometry);
    }
    const auto fixed=resume?resume->divider:s.divider;
    if(resume&&s.divider&&s.divider!=fixed)throw Error("Divider changed. Discard the pending send first.");
    const bool screen=screen_broadcast(s,predictions);
    const auto rates=fixed?std::span(&fixed,1):std::span<const unsigned>(auto_dividers);
    std::array<Schedule,2> candidates{};
    std::size_t count=0;
    for(const auto d:rates) {
        if(!available(relay,d))continue;
        if(!screen&&!s.divider&&s.live&&planning_margin_db(budget(s,relay),d)<0)continue;
        auto& candidate=candidates[count++];
        candidate.divider=d;
        if(resume)candidate.train={resume->total()-resume->next,1,exchange_seconds(d),false};
        else if(noise)candidate.train={1,1,exchange_seconds(d),false};
        else candidate.train=train_for(s,d,bytes,file);
        candidate.single_pass=noise||candidate.train.page||
            (!resume&&s.sweep_policy==SweepPolicy::automatic);
    }
    if(!count) {
        const auto reason=unavailable_reason(relay,rates.front());
        if(!reason.empty())throw Error(std::string(reason));
        throw Error("Auto below downlink reserve. Check loss, gain and margin.");
    }
    auto empty=candidates[count-1];
    const auto viable=[&](Schedule& plan) {
        if(!screen)return true;
        plan.rf=broadcast_budget(s,*predictions,relay,plan,bytes,false,resume);
        if(plan.rf->fits())return true;
        if(!empty.receiver_excluded)empty.rf=plan.rf;
        return false;
    };
    const auto complete=[&](const satellite::Pass& pass,double minimum,bool& fits_time)->std::optional<Schedule> {
        std::optional<Schedule> page_fallback;
        for(std::size_t i=0;i<count;++i) {
            auto c=candidates[i];
            c.predicted_geometry=predicted;
            c.predicted_overlap_seconds=pass.end_utc-pass.start_utc;
            c.predicted_pass_start_utc=pass.start_utc;
            c.predicted_peak_deg=pass.peak_elevation_deg;
            c.edge_obstructed_seconds=masked_seconds(pass,unmasked_geometry);
            c.minimum_span_seconds=minimum;
            c.window=complete_window(std::span(&pass,1),ready,noise||resume?0:s.pass_percent,c.train,minimum);
            if(!c.window.repetitions)continue;
            fits_time=true;
            if(!viable(c))continue;
            // A live window starts at a 5-degree horizon. Reserve the outer
            // tenth at each end for possible local obstructions. Simulations
            // use their own horizon and explicit additional occlusion.
            if(!fixed&&c.train.page) {
                c.extra_repair=page_fallback.has_value();
                c.limited_repair=!page_recovery_margin(c,pass,s.live?10:s.blocked_percent,bytes);
                if(c.limited_repair) {
                    page_fallback=c;
                    continue;
                }
            }
            return c;
        }
        // If this is the only fitting rate, keep it schedulable. When both
        // rates fit but miss the worst-case screen, choose 50x for its
        // additional repair symbols. Both must meet the live link budget.
        return page_fallback;
    };
    std::optional<Schedule> partial;
    while(!passes.empty()) {
        const auto local=take_local_pass(passes);
        // Local Doppler holes can produce several fragments. Choose just one
        // plan for this parent before Other is allowed to exclude the pass.
        const auto windows=broadcast_windows(s,predictions,relay,candidates[0].divider,false,local);
        const double minimum=resume||noise?0.:minimum_auto_span(s,local.extent);
        if(!empty.minimum_span_seconds)empty.minimum_span_seconds=minimum;
        std::optional<Schedule> selected;
        bool fits_time=false;
        for(const auto& pass:windows) {
            selected=complete(pass,minimum,fits_time);
            if(selected)break;
        }
        if(selected) {
            if(receiver_accepts(s,predictions,relay,local,*selected,empty,bytes,resume))return *selected;
            continue;
        }
        // Only explicit bulk policies may split work across approvals.
        // A vetoed complete train must never turn into a shorter approval.
        if(fits_time||empty.single_pass||!s.live||partial)continue;
        auto tail=candidates[count-1];
        for(const auto& pass:windows) {
            tail.window=partial_window(pass,ready,s.pass_percent,tail.train.exchange,tail.exchanges());
            if(!tail.window.repetitions)continue;
            tail.window.repetitions=std::max(1u,tail.train.sweeps);
            if(!viable(tail))continue;
            if(receiver_accepts(s,predictions,relay,local,tail,empty,bytes,resume))partial=tail;
            break;
        }
    }
    return partial.value_or(empty);
}

bool blocked_in_simulation(const Settings& s,const Schedule& plan,std::size_t index) {
    if(s.live||!s.blocked_percent||!plan.window.repetitions)return false;
    const double duration=plan.predicted_geometry?plan.predicted_overlap_seconds:s.simulation_seconds;
    const double start=plan.predicted_geometry?plan.predicted_pass_start_utc:0.;
    return tunnel::pass_edge_blocked(duration,
        plan.exchange_start(index)+plan.train.exchange/2-start,s.blocked_percent);
}

std::optional<ApprovedPass> offer_pass(const Mission& mission,const Settings& settings,double utc,
                                      std::size_t bytes,bool file,const Outgoing* resume,bool noise) {
    if(!settings.live||settings.manual||(noise&&settings.target=="auto")||
       settings.virtual_station!=virtual_radio::endpoint())return {};
    std::optional<ApprovedPass> best;
    for(const auto& r:relays()) {
        if(!settings.schedules(r.id))continue;
        if(resume&&!resume->relay_id.empty()&&resume->relay_id!=r.id)continue;
        if(!available(r,settings.divider?settings.divider:auto_dividers.front()))continue;
        const auto fc=mission.forecast(r.id,utc,5,forecast_seconds);
        Schedule plan;
        try {
            plan=schedule(settings,r,fc.passes,utc+preparation_seconds(settings,r,noise),
                          bytes,file,resume,noise,&mission);
        } catch(const Error&) {
            // The selected reserve or format may exclude only this service.
            if(settings.target!="auto")throw;
            continue;
        }
        if(!plan.window.repetitions)continue;
        const double open=plan.window.open;
        auto orbit=mission.tracking_orbit(r.norad,open);
        if(!orbit)continue;
        ApprovedPass candidate{std::string(r.id),plan,*orbit,mission.correction(r.norad,open),mission.receiver()};
        candidate.site=settings.site;
        candidate.virtual_station=settings.virtual_station;
        if(!coverage(settings,mission,r,plan.divider,plan.sonate_required!=0,open,candidate.end()).fits())continue;
        const bool partial=plan.partial||candidate.end()+1.e-6<open+plan.exchanges()*plan.train.exchange;
        candidate.plan.partial=partial;
        if(!best||(partial!=best->plan.partial?!partial:open<best->plan.window.open))
            best=std::move(candidate);
    }
    return best;
}

matrix_ui::Ic7100Usb await_station(const ApprovedPass& approval,const matrix_ui::SatelliteHardware& hw,
                                   const Memory& memory,const Events& events,std::stop_token stop) {
    const auto* relay=tunnel::relay(approval.relay_id);
    const auto& plan=approval.plan;
    if(!relay||!plan.window.repetitions||!plan.exchanges())throw Error("No approved Tunnel window.");
    // Work backwards to find the latest key that still leaves enough
    // distinct coordinates. Quiet keys and repeated positions add none.
    std::bitset<tunnel::sonate::coordinates> available;
    double deadline=plan.window.open;
    const auto required=plan.single_pass&&plan.sonate_required?plan.sonate_required:1u;
    if(plan.sonate_required) {
        bool reached=false;
        for(std::size_t i=plan.exchanges();i-- > 0;) {
            const auto fp=tunnel::sonate::field_plan(
                tunnel::sonate::slot_at(plan.exchange_start(i)),plan.sonate_profile);
            for(unsigned n=0;n<fp.count;++n)available.set(fp.positions[n]);
            if(available.count()>=required&&
               (plan.exchanges()-i)*plan.train.exchange+1.e-6>=plan.minimum_span_seconds) {
                deadline=plan.exchange_start(i)-.95;
                reached=true;
                break;
            }
        }
        if(!reached)throw Error("Incomplete one-pass approval.");
    } else deadline=plan.window.open;
    const auto& station=approval.virtual_station;
    if(station!=virtual_radio::endpoint())throw Error("Approved station changed. Review and re-arm.");
    const auto read_clock=[&]{return station?station->utc():hw.satellite_clock?hw.satellite_clock():clock_now();};
    const auto monotonic=[&]{return hw.elapsed_clock?hw.elapsed_clock():ProbeMonoClock::now();};
    auto last_mono=monotonic();
    double last=read_clock();
    const auto check_time=[&] {
        const auto tick=monotonic();
        const auto utc=read_clock();
        if(!std::isfinite(utc)||utc>deadline)
            throw Error("Approved pass expired before radio preparation. No transmission. Review a new pass.");
        if(memory.clock.applying||station!=virtual_radio::endpoint()||
           (station?utc<last:std::abs(utc-last-std::chrono::duration<double>(tick-last_mono).count())>.075))
            throw Error("Clock changed while waiting for the IC-7100. Review and re-arm.");
        last=utc;last_mono=tick;
    };
    std::string previous;
    while(!stop.stop_requested()) {
        check_time();
        std::string reason="station release";
        if(memory.station_available) {
            auto usb=hw.discover({},{});
            if(usb&&!usb.serial.empty()) {
                if(station&&(usb.port!=virtual_radio::device_id||usb.pcm!=virtual_radio::device_id))
                    throw Error("Virtual station unavailable. Review and re-arm.");
                if(approval.receiver&&satellite::beacon_receiver_tag(usb.serial)!=approval.receiver)
                    throw Error("IC-7100 identity changed. Check the station and re-arm.");
                check_time();
                if(!stop.stop_requested()&&memory.station_available)return usb;
            }
            reason="IC-7100 USB";
            if(!usb.error.empty())reason+=" · "+usb.error;
        }
        if(reason!=previous&&events.status) {
            events.status("Waiting for "+reason+" · "+std::string(relay->name)+
                          (plan.sonate_required?" · "+std::string(sonate::profile_name(plan.sonate_profile)):"")+" · armed "+
                          schedule_window_label(approval.site,plan.window.open,approval.end())+" · Cancel disarms");
            previous=reason;
        }
        pause(stop,.25);
    }
    return {};
}

Window partial_window(const satellite::Pass& pass,double now,unsigned percent,
                      double exchange,std::size_t remaining) {
    if(!remaining||!(exchange>=.001)||!std::isfinite(exchange)||!std::isfinite(now)||
       !std::isfinite(pass.end_utc)||!std::isfinite(pass.start_utc)||!std::isfinite(pass.peak_utc)||
       !(pass.end_utc>pass.start_utc)||percent>100)return {};
    const auto span=pass.end_utc-pass.start_utc;
    // Long trains use one explicitly approved pass at a time. Center the
    // work, leaving both edges free for acquisition. Never stretch a pass.
    const double budget=std::min({span,std::max(exchange,span*(percent?percent:75)*.01),remaining*exchange});
    const double opening=std::max(now,std::clamp(pass.peak_utc-budget*.5,pass.start_utc,pass.end_utc-budget));
    const double close=std::min(pass.end_utc,opening+budget);
    return close-opening+1e-6>=exchange?Window{opening,close,1}:Window{};
}
std::size_t Outgoing::total() const {
    if(records.empty())return 0;
    if(page&&page_exchanges)return page_exchanges;
    return records.size()*tunnel::stripes_per_record(divider,page)*repetitions;
}
RecordStep record_step(std::size_t next,std::size_t records,std::size_t per) {
    // Four public slots allow neighboring source cells to alternate. Finish
    // every sweep of a group before recycling those slots for a larger file.
    const auto base=4*(next/(4*per));
    const auto active=std::min<std::size_t>(4,records-base);
    const auto index=next-base*per;
    const auto cycle=index/active;
    // Deterministically dephase record slots at each stripe/repetition cycle.
    // A fixed round-robin order can make a periodic outage erase one slot
    // forever; a mixed cycle hash spreads such erasures without adding a
    // periodic slot pattern. Keep each record's cycle/ordinal unchanged, and
    // also handle the final group with fewer than four records.
    auto rotation=static_cast<std::uint64_t>(cycle)+0x9e3779b97f4a7c15ULL;
    rotation=(rotation^(rotation>>30))*0xbf58476d1ce4e5b9ULL;
    rotation=(rotation^(rotation>>27))*0x94d049bb133111ebULL;
    rotation^=rotation>>31;
    const unsigned slot=static_cast<unsigned>((index%active+rotation%active)%active);
    return {base+slot,cycle,slot};
}
Bytes Outgoing::payload() const {
    if(sonate_required)throw Error("Scheduled fields require an absolute UTC position.");
    if(!pending())throw Error("No pending Tunnel payload.");
    const auto at=record_step(next,records.size(),tunnel::stripes_per_record(divider,page)*repetitions);
    return tunnel::Sender(records[at.record],divider,repetitions,at.slot,page).payload_at(at.cycle);
}
tunnel::Receiver& Memory::listen_to(const Settings& s,const tunnel::Relay& relay,unsigned d,bool page) {
    auto& rx=listeners[std::string(relay.id)+"/"+std::to_string(d)+(page?"/page":"/bulk")];
    if(!rx)rx=std::make_unique<tunnel::Receiver>(s.keys,s.channel,d,
        tunnel::Search{.intensive=true,.page=page,.ssb=sideband_reception(d)});
    rx->discontinuity();
    return *rx;
}
Memory::Listeners Memory::listen_live(const Settings& s,const tunnel::Relay& relay) {
    Listeners listeners{};
    std::size_t n=0;
    const auto rates=s.divider?std::span(&s.divider,1):std::span<const unsigned>(auto_dividers);
    for(auto d:rates)if(tunnel::available(relay,d)) {
        listeners[n++]=&listen_to(s,relay,d,true);
        listeners[n++]=&listen_to(s,relay,d,false);
    }
    return listeners;
}

namespace {
sonate::Input page_input(bool ssb,bool wide,bool inverted) {
    if(wide)return inverted?sonate::Input::if12_inverted:sonate::Input::if12;
    return ssb?sonate::Input::usb:sonate::Input::fm;
}

// Only give up analysis to protect the actual four-second FIFO. A virtual
// producer waits at one second or two blocks, so its normal acceleration
// backpressure must never be mistaken for lost physical input.
sonate::PageReceiver::Pressure capture_pressure(Radio& radio,std::stop_token stop) {
    return [&radio,stop] {
        return stop.stop_requested()||radio.queued_seconds()>=radio_refinement_limit;
    };
}

std::string candidate_counts(const sonate::ProfileReceiver& profiles,bool last=false) {
    std::string out;
    bool limited=false;
    for(unsigned i=0;i<profiles.size();++i) {
        const auto& rx=profiles.at(i);
        limited|=(last?rx.last_pass():rx.pass()).refinement_limited;
        if(i)out+=" / ";
        out+=sonate::profile_name(rx.profile());
        out+=" "+std::to_string(last?rx.last_pass_strong():rx.pass_strong());
    }
    return out+(last?" strong positions last pass":" strong positions")+
        " · page needs "+std::to_string(sonate::source_count)+
        "+ candidates in one profile, including weak"+
        (limited?" · analysis limited to protect live audio":"");
}

// One writer for the selected pass. A monitor can wait many hours before
// the first sample and can stay open afterwards. Do not grow an unattended
// collection of pass folders, or save unrelated between-pass reception.
class PassLog {
    std::shared_ptr<PassRecording> writer;
    std::string outcome;
public:
    void begin(sonate::ProfileReceiver& rx,const Settings& s,double utc) {
        if(!s.record_pass||!s.live||writer||!outcome.empty())return;
        try {
            writer=std::make_shared<PassRecording>();
            event("start",utc,"profile",rx.size()>1?"Auto":sonate::profile_name(rx.at(0).profile()),"echo",s.echo,
                  "usable_percent",s.usable_reply_percent,"station",
                  s.manual?"manual":s.virtual_station?"virtual":"IC-7100");
            attach_trace(rx);
        } catch(const std::exception& e) {
            writer.reset();
            outcome=" · Recording unavailable · "+std::string(e.what());
        }
    }
    void attach_trace(sonate::ProfileReceiver& profiles) noexcept {
        for(unsigned i=0;i<profiles.size();++i)attach_branch(profiles.at(i));
    }
    void attach_branch(sonate::PageReceiver& rx) noexcept {
        if(!writer)return;
        try {
            // Memory can retain the receiver after this job. Never retain
            // the previous pass's writer, GUI or callback frame with it.
            rx.trace([weak=std::weak_ptr(writer),profile=rx.profile()](
                    sonate::Slot slot,std::string_view stage,unsigned lane,const sonate::Decision& d) {
                if(auto file=weak.lock()) {
                    const auto field=sonate::field_plan(slot,profile);
                    const int position=lane<field.count?int(field.positions[lane]):-1;
                    std::ostringstream row;
                    row<<std::setprecision(17)<<stage<<'\t'<<slot.utc<<'\t'<<slot.pilot<<'\t'<<lane
                       <<'\t'<<position<<'\t'<<d.value<<'\t'<<d.vote<<'\t'<<d.ratio<<'\t'<<d.delay
                       <<'\t'<<d.hz<<'\t'<<d.tracked<<'\t'<<d.strong()<<'\t'<<d.polarity<<'\t'<<d.seconds
                       <<'\t'<<d.pilot_ratio<<'\t'<<d.pilot_score<<'\t'<<sonate::profile_name(profile);
                    file->event(row.str());
                }
            });
        } catch(...) {event("trace_unavailable");}
    }
    template<class... Args> void event(std::string_view type,const Args&... fields) const noexcept {
        if(!writer)return;
        try {
            std::ostringstream line;
            line<<std::setprecision(17)<<type;
            ((line<<'\t'<<fields),...);
            writer->event(line.str());
        } catch(...) {} // Logging cannot change radio authorization or playback.
    }
    void audio(const RadioBlock& block,std::string_view mode,PassRecording::Correction correction={},
               std::optional<FieldSearch::Projection> view={}) const noexcept {
        if(writer&&!block.pcm.empty())
            writer->audio(block.start_utc,block.rx_hz,mode,block.discontinuity,block.pcm,correction,view);
    }
    std::string status() const {return writer?" · "+writer->status():outcome;}
    std::string finish() {
        if(writer) {
            try {outcome=" · "+writer->finish();}
            catch(const std::exception& e) {outcome=" · Recording incomplete · "+std::string(e.what());}
            writer.reset();
        }
        return outcome;
    }
    bool active() const noexcept {return bool(writer);}
    std::string interrupted(std::string_view why) noexcept {
        try {
            if(writer)event("interrupted",why);
            if(outcome.empty()&&!writer)return {};
            return " · Interrupted session"+finish();
        } catch(...) {return {};}
    }
    ~PassLog() {
        if(writer)event("interrupted");
    }
};

void listen_manual(const Settings& s,Memory& local,Memory& shared,
                   matrix_ui::SatelliteHardware hw,const Events& events,std::stop_token stop,
                   PassLog& recording) {
    // The relay selects compatible decoder geometry only. No pass, clock,
    // pointing or Doppler prediction gates audio from the operator's radio.
    const auto divider=s.divider?s.divider:auto_dividers.front();
    const Relay* relay=nullptr;
    for(const auto& candidate:relays()) {
        if((s.target=="auto"||candidate.id==s.target)&&available(candidate,divider)) {
            relay=&candidate;
            break;
        }
    }
    if(!relay)throw Error("No compatible Tunnel relay for manual reception.");
    // Keep untracked stripes out of all spacecraft-specific live assemblies.
    const bool scheduled=!s.divider&&(s.target=="auto"||s.target=="sonate-2");
    const bool ssb=sideband_reception(divider)&&!(scheduled&&s.sonate_fm);
    auto listeners=scheduled&&!ssb?Memory::Listeners{}:local.listen_live(s,*relay);
    const auto reset_page=[&] {
        if(scheduled)local.sonate_rx=std::make_unique<sonate::ProfileReceiver>(
            s.keys,s.channel,false,s.sonate_profile,s.sonate_auto);
    };
    reset_page();
    const bool wide=ssb&&s.wide_if;
    Radio radio(std::move(hw));
    const auto pressure=capture_pressure(radio,stop);
    IfAudioProjector projector;
    if(events.tuning)events.tuning(wide?"IF 12 kHz":ssb?"USB-D":"FM-D",s.shift_hz,s.input_device);
    if(events.status)events.status(wide&&scheduled?"Manual RX · 12 kHz IF · SONATE-2 carrier tracking · tune near IF center.":
        wide?"Manual RX · free-running 12 kHz IF · tune the relay to IF center.":
        ssb?"Manual RX · free-running USB-D · tune the relay carrier to 550 Hz audio.":
            "Manual RX · free-running FM-D · tune the relay manually.");
    while(!stop.stop_requested()) {
        auto block=radio.receive_manual(s.input_device,s.input_channels,wide,12000,stop);
        if(shared.clear_rx.exchange(false)) {
            shared.sonate_rx.reset();
            reset_page();
            if(scheduled)recording.attach_trace(*local.sonate_rx);
            recording.event("clear");
            for(auto& [id,rx]:shared.listeners)rx->reset();
            for(auto* rx:listeners)if(rx)rx->reset();
            projector.reset();
            continue;
        }
        if(block.discontinuity)for(auto* rx:listeners)if(rx)rx->discontinuity();
        if(scheduled&&s.record_pass) {
            recording.begin(*local.sonate_rx,s,block.start_utc);
            block.rx_hz=double(s.shift_hz);
            recording.audio(block,wide?(s.if_inverted?"IF-inverted":"IF"):ssb?"USB-D":"FM-D");
        }
        // The display and stripe receivers use USB audio. The scheduled
        // detector must still see the original carrier and both IF sides.
        std::vector<float> projected;
        std::span<const float> audio=block.pcm;
        if(wide) {
            projected=projector.process(block.pcm,block.discontinuity,s.if_inverted);
            audio=projected;
        }
        if(audio.empty())continue;
        if(events.samples)events.samples(audio,ssb);
        if(scheduled) {
            auto r=local.sonate_rx->consume(block.start_utc,block.pcm,block.discontinuity,
                                            page_input(ssb,wide,s.if_inverted),{},pressure);
            if((r[0]||r[1]||r[2])&&events.status)
                events.status("Manual SONATE-2 · "+candidate_counts(*local.sonate_rx)+recording.status());
            for(unsigned i=0;i<local.sonate_rx->size();++i)if(r[i]&&r[i]->message) {
                const auto profile=sonate::profile_name(local.sonate_rx->at(i).profile());
                recording.event("verified",r[i]->slot.utc,profile);
                if(events.status)events.status(std::string("Manual SONATE-2 · verified ")+profile+recording.status());
                if(events.received)events.received(std::move(*r[i]->message));
            }
            if(!ssb)continue;
        }
        Receiver::consume_group(listeners,audio);
        for(auto* rx:listeners)if(rx)for(auto& message:rx->take_messages())
            if(events.received)events.received(std::move(message));
    }
    if(scheduled&&s.record_pass) {
        recording.event("stop",candidate_counts(*local.sonate_rx));
        if(events.status)events.status("Manual RX stopped"+recording.finish());
    }
}
}

static void run_session(Job job,Memory& memory,matrix_ui::SatelliteHardware hw,const Events& events,
                        std::stop_token stop,std::optional<Radio>& radio,Radio::TransportFactory transport,
                        bool& played_all,PassLog& recording) {
    using namespace tunnel;
    const auto& s=job.settings;
    const bool sending=job.action!=Action::monitor;
    const bool noise=job.action==Action::noise;
    Memory local;
    if(s.live&&s.manual) {
        if(sending||s.probes)throw Error("Manual Satellite Tunnel is receive only.");
        listen_manual(s,local,memory,std::move(hw),events,stop,recording);
        return;
    }
    const auto station=s.live?s.virtual_station:nullptr;
    using virtual_radio::Modem;
    using virtual_radio::Outcome;
    if(s.live&&(station!=virtual_radio::endpoint()||(job.pass&&job.pass->virtual_station!=station)))
        throw Error("Tunnel station changed. Review and re-arm.");
    auto epoch=station?station->epoch():0;
    const auto now=[&] {
        if(station) {
            if(station!=virtual_radio::endpoint())throw Error("Virtual station changed. Review the pass.");
            return station->utc();
        }
        return hw.satellite_clock?hw.satellite_clock():clock_now();
    };
    const bool probing=s.live&&!sending&&s.probes;
    if(sending||probing) {
        if(!valid_station_callsign(s.callsign))
            throw Error("Enter the station callsign for the AX.25 source address.");
        if(s.live&&(!s.approved||s.target=="auto"))
            throw Error("Choose a specific active relay and start the transmission.");
        if(s.live&&sending&&(!job.pass||job.pass->relay_id!=s.target))
            throw Error("No matching approved Tunnel pass. Review the relay and UTC window.");
    }
    auto& state=s.live?memory:local;
    auto& mission=state.model(s);
    const auto publish=[&] {
        if(s.live&&events.prediction)events.prediction(mission.snapshot());
    };
    const auto previous_site=mission.station();
    mission.station(s.site);
    if(!s.live&&sending&&s.simulation_seconds==0) {
        mission.exchange(s.simulation_imports);
        mission.reload(satellite::prediction_directory(),now());
    }
    std::filesystem::path folder;
    std::string codec;
    const auto report_tuning=[&](std::string_view mode,double dial) {
        if(events.tuning)events.tuning(mode,dial,codec);
    };
    if(s.live) {
        folder=satellite::prediction_directory();
        hw.use_local_defaults();
        const auto usb=sending?await_station(*job.pass,hw,memory,events,stop):hw.discover({},{});
        if(stop.stop_requested())return;
        if(!usb||usb.serial.empty())throw Error(usb.error.empty()?"IC-7100 USB is unavailable.":usb.error);
        if(bool(station)!=(usb.port==virtual_radio::device_id))
            throw Error("Tunnel station changed before preparation. Review the pass.");
        codec=usb.pcm;
        const auto tag=satellite::beacon_receiver_tag(usb.serial);
        const bool restore=previous_site!=s.site||mission.receiver()!=tag||mission.radius_miles()!=s.radius_miles;
        if(restore)for(auto& [id,watch]:state.watch)watch.change_station();
        mission.radius_miles(s.radius_miles);
        mission.receiver(tag);
        mission.reload(folder,now(),sending);
        if(restore&&!station)mission.load_learning_directory(folder,now());
        publish();
        if(!memory.station_available)throw Error("Station ownership changed. Review and re-arm.");
        radio.emplace(hw,std::move(transport),usb);
    }
    const auto start=now();
    const auto bytes=planning_bytes(s,job.data,job.file);
    const auto source_bits=static_cast<std::uint64_t>(job.data.size())*8;
    auto relay=choose(mission,s,start,bytes,job.file,noise);
    if(!relay)throw Error("No compatible Tunnel relay.");
    const bool continuing=s.live&&sending&&!noise&&memory.tx.pending();
    auto divider=s.divider?s.divider:auto_dividers.front();
    if(!available(*relay,divider))throw Error(std::string(unavailable_reason(*relay,divider)));
    Schedule selected;
    if(sending) {
        if(s.live) {
            selected=job.pass->plan;
            if(continuing&&!state.tx.relay_id.empty()&&state.tx.relay_id!=relay->id)
                throw Error("Pending page belongs to another relay. Review the original pass.");
        } else selected=schedule(s,*relay,{},start+preparation_seconds(s,*relay,noise),bytes,job.file,
                                 nullptr,noise,&mission);
        divider=selected.divider;
        if(!selected.window.repetitions) {
            if(selected.rf&&!selected.rf->fits())
                throw Error(std::string(selected.receiver_excluded?"Other":"Local")+
                    " RF budget insufficient · "+broadcast_budget_label(selected));
            if(selected.receiver_excluded)
                throw Error("Other cannot cover the planned broadcast. Check the destination or clear Other.");
            if(s.live)throw Error("No usable fit in 24 h. Choose a faster divider or explicit multi-pass sweeps.");
            throw Error("No fit in the simulated pass. Choose a longer pass or a faster divider.");
        }
    }
    const auto& train=selected.train;
    const auto& plan=selected.window;
    const auto exchange=train.exchange;
    const auto planned_end=std::min(plan.close,plan.open+selected.exchanges()*exchange);
    const auto planned_orbit=job.pass?std::optional{job.pass->orbit}:mission.tracking_orbit(relay->norad,plan.open);
    const auto planned_phase=job.pass?job.pass->correction:mission.correction(relay->norad,plan.open);
    // A different publication or independent fit changes the geometry the
    // operator approved. Reconfirmation of an identical trajectory does not.
    const auto recheck=[&] {
        if(!s.live||!sending)return;
        if(!memory.station_available)throw Error("Station ownership changed. Review and re-arm.");
        const double at=std::max(plan.open,now());
        if(at>=planned_end)throw Error("Approved pass expired. No further transmissions.");
        const auto active=mission.tracking_orbit(relay->norad,at);
        if(!planned_orbit||!active||active->gp()!=planned_orbit->gp()||
           mission.correction(relay->norad,at)!=planned_phase||
           !mission.displacement_km(relay->norad,at,planned_end))
            throw Error("Relay prediction changed or expires during the send. Review and re-arm the pass.");
    };
    recheck();
    if(s.live&&sending&&!coverage(s,mission,*relay,divider,selected.sonate_required!=0,
                                  plan.open,planned_end).fits())
        throw Error("Pass no longer fits the visibility or Doppler allowance. Review and re-arm.");
    if(s.live&&sending) {
        // Recheck this exact offer after station acquisition. If preparation
        // missed UTC keys they cannot contribute to a one-pass RF budget.
        auto remaining=selected;
        if(remaining.sonate_required) {
            const auto ready=now()+.95;
            auto count=remaining.exchanges();
            while(count&&remaining.window.open<ready) {
                remaining.window.open+=remaining.train.exchange;
                --count;
            }
            if(!count)throw Error("Approved pass expired. Review and re-arm.");
            remaining.window.page_exchanges=count;
        }
        for(bool other:{false,true}) {
            if(other&&!s.destination)break;
            remaining.rf=broadcast_budget(s,mission,*relay,remaining,bytes,other,continuing?&state.tx:nullptr);
            if(!remaining.rf->fits())
                throw Error(std::string("Approved pass no longer meets the RF budget · ")+
                    (other?"Other · ":"Self · ")+broadcast_budget_label(remaining)+". Review and re-arm.");
        }
        selected.rf=remaining.rf;
    }
    auto channel=budget(s,*relay);
    const bool scheduled=selected.sonate_required!=0;
    if(scheduled) {
        // Auto is only a planning preference. Freeze the concrete, approved
        // calendar for playback, echo reception, late keys and continuation.
        if(s.sonate_auto) {
            if(selected.sonate_profile!=sonate::Profile::sensitive&&selected.sonate_profile!=sonate::Profile::balanced&&
               selected.sonate_profile!=sonate::Profile::rapid)
                throw Error("Invalid automatic SONATE-2 profile. Review and re-arm.");
            job.settings.sonate_profile=selected.sonate_profile;
        } else if(selected.sonate_profile!=s.sonate_profile)
            throw Error("The SONATE-2 profile changed. Review and re-arm.");
        if(s.live&&link_budget(channel).planning_cn0_db_hz<sonate::planning_threshold(s.sonate_profile))
            throw Error("Approved SONATE-2 profile no longer meets the link reserve. Review and re-arm.");
    }
    if(station&&sending&&!noise)virtual_radio::record(station,{
        .modem=Modem::tunnel,.outcome=Outcome::scheduled,.bits=source_bits,
        .norad=unsigned(relay->norad),.required=selected.sonate_required,
        .fields=scheduled?selected.active_fields:unsigned(selected.exchanges()),
        .elevation_deg=scheduled?selected.predicted_peak_deg:virtual_radio::unmeasured,
        .screened=selected.practice_positions.value_or(0),
        .reserve_db=selected.rf?std::min(selected.rf->uplink_margin_db,selected.rf->downlink_margin_db):
            virtual_radio::unmeasured,
        .planned_watts=s.planned_radio_watts(relay->uplink_hz),
        .age_days=planned_orbit?(plan.open-planned_orbit->epoch_utc())/86400.:virtual_radio::unmeasured,
        .drive_percent=int(std::round(100*s.volume))});
    bool ssb=false,listen_page=false,edge_mode=false;
    const bool echo_if=scheduled&&s.live&&sending&&s.echo;
    const bool auto_receive=s.sonate_auto&&s.live;
    const unsigned echo_branch=!auto_receive||!sending?0:
        s.sonate_profile==sonate::Profile::rapid?2:s.sonate_profile==sonate::Profile::balanced?1:0;
    const auto capture_notice=[station,norad=unsigned(relay->norad),
            profile=auto_receive&&!sending?sonate::Profile::sensitive:s.sonate_profile](
            sonate::Slot slot,sonate::PageReceiver::CaptureLoss loss,unsigned samples) {
        const auto field=sonate::field_plan(slot,profile);
        if(!field.active)return;
        using Loss=sonate::PageReceiver::CaptureLoss;
        const auto reason=loss==Loss::short_capture?virtual_radio::Missing::short_capture:
            loss==Loss::timeline?virtual_radio::Missing::timeline:
            loss==Loss::format_change?virtual_radio::Missing::retune:virtual_radio::Missing::discontinuity;
        virtual_radio::record(station,{.modem=Modem::tunnel,.outcome=Outcome::interrupted,
            .norad=norad,.position=int(field.positions[0]),.utc=slot.utc,.missing=reason,.samples=samples,.field_profile=profile});
    };
    const auto plot_transmit=[&](std::span<const float> pcm) {
        // Keep the same FFT grid as the surrounding RX rows. Changing the
        // frequency scale would clear SpectrumHistory at every PTT edge.
        if(events.transmit_samples)events.transmit_samples(pcm,ssb);
    };
    Memory::Listeners listeners{};
    // Keep all passive histories when the same station briefly becomes
    // the transmitter. Its own echo uses only the approved profile.
    const auto new_receiver=[&] {
        auto rx=std::make_unique<sonate::ProfileReceiver>(
            s.keys,s.channel,bool(station),s.sonate_profile,auto_receive);
        if(station)rx->report_losses_on(echo_branch,capture_notice);
        return rx;
    };
    const auto configure_rx=[&] {
        listen_page=scheduled||(!sending&&!s.divider&&relay->id=="sonate-2");
        // Echo capture is independent of the passive listening preference.
        // The transmit VFO remains FM-D throughout the split.
        ssb=echo_if||(sideband_reception(divider)&&!(listen_page&&(s.sonate_fm||(s.live&&sending))));
        edge_mode=packet_edge_mode(*relay,divider,ssb,s.wide_if||echo_if,listen_page);
        if(listen_page) {
            if(!state.sonate_rx||!state.sonate_rx->matches(s.sonate_profile,auto_receive))
                state.sonate_rx=new_receiver();
            else if(station) {
                state.sonate_rx->rebase(now());
                state.sonate_rx->report_losses_on(echo_branch,capture_notice);
            }
        }
        if(scheduled||(listen_page&&!ssb))listeners={};
        else if(s.live)listeners=state.listen_live(s,*relay);
        else listeners={&state.listen_to(s,*relay,divider,train.page)};
    };
    configure_rx();
    if(ssb)channel.front_end=FrontEnd::usb;
    else if(scheduled)channel.front_end=FrontEnd::fm;
    if(probing&&!ssb)throw Error("Probes require Auto or a sideband receive rate.");
    // An idle grant is revoked on every exit, including rig failure.
    auto& clock=state.clock;
    struct IdleRelease {
        ClockLink& link;
        tunnel::Mission& mission;
        ~IdleRelease(){link.idle=false;mission.finish_observation_gap(false);}
    } release{clock,mission};
    clock.idle=false;
    CaptureClock timeline(ProbeMonoClock::now(),now(),!sending&&clock.enabled?clock.receive_ms.load():0,
                          clock.generation.load());
    const auto& generation=timeline.generation;
    const auto& applied_ms=timeline.applied_ms;
    double survey_hz=0.,probe_shift=0.;
    double last_external_rf=0.,probe_return_until=0.;
    SidebandTracker tracker;
    IfAudioProjector projector;
    PacketCarrier carrier;
    FieldSearch field_search;
    SearchBudget search_budget;
    sonate::PageReceiver::AlternateProjection alternate;
    if(!station&&!sending)state.if_capacity=false;
    double last_activity=0.,last_rx=0.;
    double held_dial=0,consumed_until=0;
    double reply_dial=0.,reply_key=-1.;
    double next_tx=echo_if?selected.exchange_start(0):0.;
    PacketListenExtension packet_listen_extension;
    unsigned reviewed_fields=0,reviewed_strong=0;
    std::string verified_profile;
    RadioBlock::VirtualQueue queue;
    double outside_search_key=-1.;
    bool heard_message=false;
    auto clear_requested=[&] {
        if(memory.clear_rx.exchange(false)) {
            for(auto& [id,rx]:state.listeners)rx->reset();
            state.sonate_rx.reset();
            if(listen_page)state.sonate_rx=new_receiver();
            if(listen_page)recording.attach_trace(*state.sonate_rx);
            recording.event("clear");
            reviewed_fields=reviewed_strong=0;heard_message=false;
            verified_profile.clear();
        }
    };
    const auto progress=[&] {
        std::pair<std::size_t,std::size_t> counts{};
        for(auto* rx:listeners)if(rx) {
            counts.first+=rx->stripes_received();
            counts.second+=rx->blocks_received();
        }
        return counts;
    };
    std::size_t simulated_deliveries=0;
    const auto page_result=[&](std::optional<sonate::Reception> result,sonate::Profile profile,
                               bool final=false,double profiles_s=virtual_radio::unmeasured) {
        if(!result||memory.clear_rx||stop.stop_requested())return;
        if(station&&!final&&!result->quiet) {
            if(!auto_receive||sending||profile==sonate::Profile::sensitive)++reviewed_fields;
            const auto field=sonate::field_plan(result->slot,profile);
            const auto after=std::isfinite(profiles_s)?
                std::uint64_t(std::llround(radio->queued_seconds()*radio_sample_rate)):0;
            for(unsigned lane=0;lane<field.count;++lane) {
                const auto& d=lane==0?result->decision:lane==1?result->second:
                              lane==2?result->third:result->fourth;
                if(d.strong())++reviewed_strong;
                virtual_radio::record(station,{.modem=Modem::tunnel,
                    .outcome=d.strong()?Outcome::strong:d.weak()?Outcome::weak:Outcome::erasure,
                    .norad=unsigned(relay->norad),.position=int(field.positions[lane]),
                    .utc=result->slot.utc,.error_hz=d.weak()?d.hz:virtual_radio::unmeasured,
                    .backlog_samples=queue.queued,.peak_backlog_samples=queue.peak,
                    .vote=d.vote,.ratio=d.ratio,.timing_s=d.delay,.processing_s=d.seconds,.tracking=d.tracked,
                    .cleared_blocks=queue.cleared_blocks,.stream_breaks=queue.stream_breaks,
                    .field_profile=profile,.marker_ratio=d.paired?d.pilot_ratio:virtual_radio::unmeasured,
                    .marker_accepted=d.marker_ok(),.strong_positions=lane?-1:int(result->strong),
                    .candidate_positions=lane?-1:int(result->review.candidates),
                    .profiles_s=lane?virtual_radio::unmeasured:profiles_s,.after_profiles_samples=after});
            }
        }
        if(s.live&&((!result->quiet&&(result->decision.strong()||result->second.strong()||
                                     result->third.strong()||result->fourth.strong()))||result->message)) {
            last_activity=now();
            state.watch[relay->norad].received(ProbeMonoClock::now(),result->message.has_value());
        }
        if(!result->message)return;
        verified_profile=sonate::profile_name(profile);
        recording.event("verified",result->slot.utc,result->ranked,result->continuation,result->refined,verified_profile);
        if(station) {
            heard_message=true;
            const auto& review=result->review;
            virtual_radio::record(station,{.modem=Modem::tunnel,
                .outcome=result->refined?Outcome::refined:Outcome::verified,
                .bits=result->message->bytes.size()*8,.norad=unsigned(relay->norad),
                .required=review.required,.correct=review.correct,.wrong=review.wrong,.field_profile=profile});
        }
        if(!s.live&&result->message->bytes==job.data)++simulated_deliveries;
        if(events.received)events.received(std::move(*result->message));
    };
    // Synchronous callbacks only. The session owns the optional radio and
    // cannot reset it while consume or finish_pass is joining its workers.
    // Simulation and the final post-stop echo have no capture to protect.
    sonate::PageReceiver::Pressure pressure;
    auto echo_deadline=ProbeMonoClock::time_point::max();
    if(radio) {
        pressure=capture_pressure(*radio,stop);
        // FIFO headroom alone says nothing about the next PTT. Stop
        // admitting optional refinements ahead of the key-.95 s cutoff.
        // The primary field and the original PCM still go to the receiver.
        if(echo_if)pressure=[&,fifo=pressure] {
            return fifo()||ProbeMonoClock::now()>=echo_deadline;
        };
    }
    const auto end_page=[&] {
        clear_requested();
        if(listen_page&&!stop.stop_requested()) {
            for(unsigned i=0;i<state.sonate_rx->size();++i) {
                if(sending&&i!=echo_branch)continue;
                auto& branch=state.sonate_rx->at(i);
                page_result(radio?branch.finish_pass(pressure):branch.finish_pass(),branch.profile(),true);
                const auto& summary=branch.last_pass();
                recording.event("pass_end",summary.fields,summary.strong(),summary.quiet,
                                summary.controls,summary.control_hits,summary.rejected,
                                sonate::profile_name(branch.profile()));
            }
            if(!sending)recording.finish();
        }
        if(station&&reviewed_fields&&!stop.stop_requested()) {
            virtual_radio::record(station,{.modem=Modem::tunnel,
                .outcome=heard_message||!reviewed_strong?Outcome::pass_end:Outcome::incomplete,
                .norad=unsigned(relay->norad),.fields=reviewed_fields});
        }
        reviewed_fields=reviewed_strong=0;heard_message=false;
    };
    const auto drain=[&](auto before) {
        if(s.live&&before!=progress()) {
            last_activity=now();
            state.watch[relay->norad].received(ProbeMonoClock::now(),false);
        }
        for(auto* rx:listeners)if(rx)for(auto& message:rx->take_messages()) {
            if(station)virtual_radio::record(station,{.modem=Modem::tunnel,.outcome=Outcome::received,
                .bits=message.bytes.size()*8,.norad=unsigned(relay->norad)});
            if(s.live)state.watch[relay->norad].received(ProbeMonoClock::now(),true);
            else if(!noise&&message.bytes==job.data)++simulated_deliveries;
            if(events.received)events.received(std::move(message));
        }
    };
    auto gap=[&](bool interrupted=false,bool retuned=false) {
        consumed_until=0;
        recording.event("gap",interrupted);
        if(events.plot_gap)events.plot_gap();
        projector.reset();
        tracker.reset();
        carrier.reset();
        field_search.reset();
        clear_requested();
        using Loss=sonate::PageReceiver::CaptureLoss;
        if(listen_page)state.sonate_rx->discontinuity(interrupted?Loss::timeline:
            retuned?Loss::format_change:Loss::discontinuity);
        const auto before=progress();
        for(auto* rx:listeners)if(rx) {
            if(interrupted||stop.stop_requested())rx->discontinuity();
            else rx->finish_capture();
        }
        if(!interrupted&&!stop.stop_requested())drain(before);
    };
    auto stripes_seen=[&] {return progress().first;};
    enum class TuningLeg { receive, transmit, page_if };
    auto tuning_at=[&](double utc,TuningLeg leg=TuningLeg::receive) {
        const bool transmitting=leg==TuningLeg::transmit;
        const bool search=!transmitting&&!sending;
        auto orbit=search?mission.search_orbit(relay->norad,utc):mission.tracking_orbit(relay->norad,utc);
        if(!orbit)throw Error("No elements for this relay.");
        auto look=satellite::adjusted_position(*orbit,utc,s.site,mission.correction(relay->norad,utc).value_or(satellite::Adjustment{}));
        if(!look||(transmitting&&look->elevation_deg<5))throw Error("Relay left the usable pass. TX disarmed.");
        const auto t=doppler_tuning(*relay,look->range_rate_km_s);
        // Keep the wide page dial on the orbital curve. The field FFT
        // handles any residual, including an observed carrier bias.
        if(leg==TuningLeg::page_if)return RadioTuning{t.downlink_hz,t.uplink_hz};
        const auto bias=search?mission.search_bias(relay->id,utc):mission.receive_bias(relay->id,utc);
        return RadioTuning{t.downlink_hz+bias,t.uplink_hz};
    };
    auto receive=[&](std::span<const float> pcm,bool decode,double utc=0.,
                     std::span<const float> raw_if={}) {
        if(events.samples)events.samples(pcm,ssb);
        if(!decode)return;
        clear_requested();
        const auto before=progress();
        if(listen_page) {
            const auto input=page_input(ssb,!raw_if.empty(),s.if_inverted);
            const auto page_pcm=raw_if.empty()?pcm:raw_if;
            const auto started=ProbeMonoClock::now();
            const auto elapsed=[&]{return std::chrono::duration<double>(ProbeMonoClock::now()-started).count();};
            if(sending) {
                auto& branch=state.sonate_rx->at(echo_branch);
                // A reply ending at +2.56 leaves only 490 ms before the
                // following key's preparation deadline. A real quiet key
                // ahead gives the preceding field another four seconds.
                using PilotWork=sonate::PageReceiver::PilotWork;
                const auto pilots=echo_if&&next_tx>0.&&next_tx<=utc+2.?
                    PilotWork::defer:PilotWork::immediate;
                auto result=branch.consume(utc,page_pcm,false,input,alternate,pressure,pilots);
                if(echo_if&&result&&result->slot.utc==reply_key&&result->if_offset_hz) {
                    const auto offset=*result->if_offset_hz;
                    recording.event("echo_center",reply_key,reply_dial,offset);
                    if(const auto m=carrier.last_measurement();m&&m->utc>=reply_key+1.33&&
                       m->utc<=reply_key+sonate::end_audio&&
                       std::abs(m->absolute_rf_hz-reply_dial-offset)<=100.)
                        recording.event("echo_carrier",reply_key,m->utc,m->absolute_rf_hz,offset);
                }
                page_result(std::move(result),branch.profile(),false,elapsed());
            } else {
                auto results=state.sonate_rx->consume(utc,page_pcm,false,input,alternate,pressure);
                // One duration for the whole scheduled call, including
                // all projections, detectors, quiet controls and verification.
                double duration=elapsed();
                for(unsigned i=0;i<state.sonate_rx->size();++i) {
                    const bool reported=results[i]&&!results[i]->quiet;
                    page_result(std::move(results[i]),state.sonate_rx->at(i).profile(),false,duration);
                    if(reported)duration=virtual_radio::unmeasured;
                }
            }
            if(scheduled||!ssb)return;
        }
        tunnel::Receiver::consume_group(listeners,pcm);
        drain(before);
    };
    // Both shift oscillators use identical held dials. The virtual scene
    // independently evaluates propagation at the actual time of each block.
    const auto return_tones=[&](std::string_view call,std::string_view via,const Bytes& payload) {
        if(!station)return Radio::PacketTones{};
        return Radio::PacketTones{transmit_tones(call,via,payload,{}),
                                  transmit_tones(call,via,payload,{true,18,4})};
    };
    auto transmit_tuning=[&](double midpoint) {
        const auto time=now();
        auto result=tuning_at(time+midpoint,TuningLeg::transmit);
        s.prepare_fm(result);
        if(station)radio->track_packet(relay->norad);
        if(ssb) {
            // Prepare the receive VFO for the delayed reply. Only the
            // receive VFO has an SSB dial offset. Uplink stays FM-D.
            const double reply=time+2*midpoint+.35;
            held_dial=sideband_dial(tuning_at(reply).rx_hz+probe_shift,
                                     tuning_at(reply+2.5).rx_hz+probe_shift,0);
            result.rx_hz=held_dial;
            result.ssb_rx=true;
        }
        return result;
    };
    auto radio_rx=[&](bool decode,bool probe_reply=false,bool tracked=true,
                      const satellite::Pass* nominal_pass=nullptr) {
        const bool wide=echo_if||(ssb&&s.wide_if&&!sending&&!probe_reply);
        const double delta=probe_reply?probe_shift:survey_hz;
        const double utc=now()+.001*applied_ms;
        const bool wide_page=wide&&listen_page&&!probe_reply;
        const auto rx_frequency=[&](double at) {
            if(!tracked)return double(relay->downlink_hz);
            return tuning_at(at,wide_page?TuningLeg::page_if:TuningLeg::receive).rx_hz;
        };
        const auto rf=rx_frequency(utc);
        if(station)radio->track_packet(relay->norad,listen_page&&!sending&&!probing);
        const auto previous_dial=held_dial;
        const bool page_if=wide&&tracked&&decode&&listen_page&&!probing;
        // Prepare the echo center before PTT and leave it untouched until
        // the reply is consumed. Passive Doppler steps must also protect
        // the queued reply and the matched late control.
        if(echo_if&&reply_dial)held_dial=reply_dial-ssb_carrier_hz;
        else if(page_if)held_dial=page_if_dial(utc,consumed_until,rf,
            rx_frequency(page_if_window_end(utc)),held_dial);
        else if(ssb)held_dial=sideband_dial(rf+delta,rx_frequency(utc+2.5)+delta,held_dial);
        auto block=wide?radio->receive_if(held_dial+ssb_carrier_hz,12000,stop):
                   ssb?radio->receive_ssb(held_dial,12000,stop):
                       radio->receive(reply_dial?reply_dial:std::round(rf/100.)*100.,12000,stop);
        const auto work_start=ProbeMonoClock::now();
        if(echo_if) {
            // Sample the station clock on the owner thread only. A
            // backpressured virtual clock may pause while the DSP runs.
            echo_deadline=next_tx>0.?work_start+std::chrono::duration_cast<ProbeMonoClock::duration>(
                std::chrono::duration<double>(std::clamp(next_tx-1.15-now(),0.,86400.))):
                ProbeMonoClock::time_point::max();
        }
        if(station)queue=block.practice;
        if(station&&station->epoch()!=epoch) {
            gap(true);
            return;
        }
        report_tuning(wide?"IF 12 kHz":ssb?"USB-D":"FM-D",block.rx_hz);
        if(block.discontinuity)gap(false,wide&&previous_dial>0&&held_dial!=previous_dial);
        // An empty or muted stream cannot establish a quiet channel. Date
        // the last usable audio at capture, never when a backlog is read.
        const double captured_begin=block.start_utc+.001*applied_ms;
        const bool edge_audio=!sending&&!probe_reply&&edge_mode&&
            !PacketListenExtension::in_pass(
                nominal_pass,captured_begin,double(block.pcm.size())/sample_rate);
        last_rx=tracked&&!edge_audio&&
            std::ranges::any_of(block.pcm,[](float v){return std::isfinite(v)&&std::abs(v)>1.e-7f;})
            ?block.start_utc+double(block.pcm.size())/sample_rate:0.;
        // Use the real dial and physical sample time before any dechirp.
        // The keyed interval is excluded by Radio, even for echo review.
        block.start_utc+=.001*applied_ms;
        const auto mode=wide?(s.if_inverted?"IF-inverted":"IF"):ssb?"USB-D":"FM-D";
        // Keep the original dial and radio samples until the actual
        // tracker ramp for this block is known. Projection is out-of-place.
        std::vector<float> projected;
        std::span<float> input=block.pcm;
        std::optional<FieldSearch::Projection> view;
        PassRecording::Correction ramp;
        const auto dial=block.rx_hz-(wide?ssb_carrier_hz:0.);
        const auto offset=[&](double at){return rx_frequency(at)+(probe_reply?0.:delta)-dial-ssb_carrier_hz;};
        double mixer=0.;
        if(ssb&&decode&&!input.empty()) {
            const auto first=offset(block.start_utc);
            const auto last=offset(block.start_utc+double(block.pcm.size())/sample_rate);
            if(valid_audio_ramp(wide,first,last)) {
                ramp=std::pair{first,last};
                if(wide)mixer=if_mixer_hz(first,last);
            }
        }
        alternate={};
        const bool search_field=wide&&tracked&&listen_page&&decode;
        if(ssb&&!block.pcm.empty()) {
            if(wide) {
                if(tracked)carrier.consume_if(mission,*relay,block.start_utc,block.rx_hz,block.pcm,
                    block.discontinuity,s.if_inverted,echo_if?PacketCarrierPurpose::echo:edge_audio?
                        PacketCarrierPurpose::measurement_only:PacketCarrierPurpose::learn_orbit);
                if(search_field) {
                    field_search.capture(block.start_utc,block.rx_hz,block.pcm,carrier.last_measurement());
                    alternate=[&](double first,std::size_t count) {
                        if(!ramp||(echo_if&&pressure())||
                           (!station&&!search_budget.available(radio->queued_seconds())))
                            return std::vector<float>{};
                        FieldSearch::Projection applied{};
                        auto result=field_search.project(first,count,s.if_inverted,rx_frequency,&applied);
                        if(!result.empty())view=applied;
                        return result;
                    };
                } else field_search.reset();
                projected=projector.process(block.pcm,block.discontinuity,s.if_inverted,mixer);
                input=projected;
            } else if(tracked)carrier.consume(mission,*relay,block.start_utc,block.rx_hz,block.pcm,block.discontinuity);
            if(auto m=carrier.last_measurement();tracked&&m&&m->utc>probe_return_until)
                last_external_rf=std::max(last_external_rf,m->utc);
        }
        if(ssb&&decode&&!input.empty()) {
            if(!ramp&&!wide_page) {
                if(listen_page)recording.audio(block,mode);
                if(station&&listen_page) {
                    const auto slot=sonate::slot_at(block.start_utc);
                    const auto field=sonate::field_plan(slot,s.sonate_profile);
                    if(field.active&&slot.utc!=outside_search_key&&block.start_utc>=slot.utc+1.&&
                       block.start_utc<slot.utc+2.56) {
                        outside_search_key=slot.utc;
                        virtual_radio::record(station,{.modem=Modem::tunnel,.outcome=Outcome::interrupted,
                            .norad=unsigned(relay->norad),.position=int(field.positions[0]),.utc=slot.utc,
                            .backlog_samples=queue.queued,.peak_backlog_samples=queue.peak,
                            .missing=virtual_radio::Missing::outside_search,.samples=unsigned(block.pcm.size())});
                    }
                }
                gap();return;
            }
            // The narrow display projection must not veto a raw IF field.
            if(ramp) {
                if(listen_page&&!wide)recording.audio(block,mode,ramp);
                tracker.correct(input,ramp->first-mixer,ramp->second-mixer);
            }
        } else if(listen_page&&!wide)recording.audio(block,mode);
        // IF input is still raw. The optional recentered view is selected
        // while completing this field, so store its geometry with the block
        // that supplied the last samples. Never record the detector output
        // as an input to replay.
        try {
            if(!input.empty())receive(input,decode,block.start_utc,
                wide?std::span<const float>(block.pcm):std::span<const float>{});
        } catch(...) {
            if(listen_page&&wide)recording.audio(block,mode,ramp,view);
            throw;
        }
        if(listen_page&&wide)recording.audio(block,mode,ramp,view);
        if(page_if)consumed_until=block.start_utc+double(block.pcm.size())/sample_rate;
        alternate={};
        if(!station&&wide&&decode&&edge_mode) {
            const auto elapsed=std::chrono::duration<double>(ProbeMonoClock::now()-work_start).count();
            const auto queued=radio->queued_seconds();
            search_budget.account(block.pcm.size()/double(sample_rate),elapsed,queued);
            // Only the scheduled field workload can demonstrate headroom
            // for SONATE-2 recentering. ISS uses this budget locally.
            if(listen_page&&!sending)state.if_capacity=search_budget.available(queued);
        }
    };
    if(!s.live&&!sending)throw Error("Choose IC-7100 for listening or Transmit to run a local simulation.");
    if(s.live&&sending) {
        events.status(std::string(relay->name)+(scheduled?" · scheduled 96 · "+std::string(sonate::profile_name(s.sonate_profile)):
                      " · "+std::to_string(divider)+"×")+" · armed "+
            schedule_window_label(s.site,plan.open,planned_end)+" · "+
            std::to_string(selected.exchanges())+" exchanges remaining"+
            (echo_if?" · Wide IF echoes":"")+" · Cancel disarms");
    }

    bool virtual_source=bool(station);
    double next_reload=now()+2,next_save=now()+60;
    const auto save=[&] {
        virtual_source|=s.live&&virtual_radio::active();
        if(!virtual_source&&s.save_predictions&&mission.learning_changed())mission.save_learning(folder,now());
    };
    const auto refresh=[&](double utc,bool force=false) {
        virtual_source|=s.live&&virtual_radio::active();
        if(virtual_source) {
            if(mission.poll_learning())publish();
            recheck();
            return;
        }
        bool changed=mission.poll_learning();
        if(force||utc>=next_reload) {
            mission.reload(folder,utc,force);
            next_reload=utc+2;
            changed=mission.poll_learning()||changed;
        }
        if(changed)publish();
        recheck();
    };
    const auto finish=[&] {
        mission.finish_learning();
        save();
        publish();
    };
    if(s.live) {
        Observation observe;
        observe.wide_if(s.wide_if,s.if_inverted);
        std::unique_ptr<TimeScan> times;
        double next_report=0;
        bool on_beacon=false,on_time=false,nominal=false,in_pass=false;
        std::uint64_t pass_id=0;
        ProbeHistory history;
        while(!stop.stop_requested()&&(!sending||now()<plan.open-(scheduled?3.20:0.))) {
            std::unique_lock handoff(clock.handoff);
            const auto current_epoch=station?station->epoch():0;
            const bool jumped=epoch!=current_epoch;
            const double host=now();
            if(sending&&jumped&&host<timeline.last_host)
                throw Error("Virtual time moved backwards. Review and re-arm.");
            epoch=current_epoch;
            const auto mono=ProbeMonoClock::now();
            const auto change=timeline.advance(mission,mono,host,
                !sending&&clock.enabled?clock.receive_ms.load():0,clock.generation.load(),
                !sending&&clock.applying,!last_rx,station?std::optional{jumped}:std::nullopt);
            if(!change.paused)clock.idle=false;
            handoff.unlock();
            if(change.paused) {
                // No probing, terrestrial votes, RF sampling or tuning across a step.
                if(on_time){times->pause();on_time=false;}
                radio->pause_receive();
                pause(stop,.1);
                continue;
            }
            const bool reset=change.reset;
            if(change.rebase) {
                packet_listen_extension.reset();
                if(sending&&change.host_step)throw Error("Clock changed during preparation. Review and re-arm.");
                if(times) {if(reset)times->reset();else times->pause();}
                if(reset){memory.probes.disarm();history={};}
                radio->pause_receive();observe.reset();gap(jumped);
                if(jumped) {
                    if(station&&reviewed_fields)virtual_radio::record(station,{.modem=Modem::tunnel,
                        .outcome=Outcome::interrupted,.norad=unsigned(relay->norad),.fields=reviewed_fields});
                    reviewed_fields=reviewed_strong=0;heard_message=false;
                    if(state.sonate_rx)state.sonate_rx->rebase(host);
                    in_pass=false;pass_id=0;nominal=false;
                    survey_hz=last_activity=last_external_rf=probe_return_until=0.;
                    recheck();
                }
                last_rx=0;held_dial=0;next_report=0;on_time=on_beacon=false;
            }
            const double utc=host+.001*applied_ms;
            if(utc>=next_save){save();next_save=utc+60;}
            refresh(utc);
            if(!sending&&s.target=="auto") {
                auto selected=choose(mission,s,utc);
                if(selected&&selected!=relay) {
                    gap();
                    packet_listen_extension.reset();
                    search_budget={};
                    if(!station)state.if_capacity=false;
                    if(in_pass)end_page();
                    in_pass=false;
                    relay=selected;
                    last_activity=last_external_rf=0.;
                    survey_hz=held_dial=0.;last_rx=0.;
                    configure_rx();
                }
            }
            const auto f=mission.forecast(relay->id,utc,5,forecast_seconds);
            // Lend receive-only edge time to packet services. A scheduled
            // send, probes, an active survey or a competing pass takes priority.
            const bool extension_ready=!sending&&!probing&&edge_mode&&
                !s.manual&&!s.probes&&!on_beacon&&!on_time&&
                (!ssb||station||search_budget.available(radio->queued_seconds()));
            auto extension=packet_listen_extension.update(mission,f,*relay,utc,extension_ready);
            if(extension) {
                const auto other=mission.acquisition(utc,5.,90.);
                if(std::ranges::any_of(other,[&](const auto& candidate) {
                    return candidate.target.norad!=relay->norad;
                }))extension.reset();
            }
            const bool extended_listening=extension.has_value();
            const bool prepare=sending&&host>=plan.open-7;
            const bool nominal_or_extended_pass=f.current.has_value()||extended_listening;
            if(in_pass!=nominal_or_extended_pass)end_page();
            in_pass=nominal_or_extended_pass;
            if(!sending&&listen_page&&in_pass&&s.record_pass)
                recording.begin(*state.sonate_rx,s,utc);
            // A silent, uncertain SONATE shoulder outside our guarded data
            // window can contribute CW. Never leave active traffic or an arm.
            const auto reserve=f.current&&listen_page?mission.page_guard_seconds(relay->norad,f.current->end_utc):0.;
            const bool protect=listen_page&&f.current&&
                ((utc>=f.current->start_utc+reserve&&utc<f.current->end_utc-reserve)||
                 last_external_rf>=f.current->start_utc||reserve<12.);
            const bool edge=f.current&&observation_edge(*f.current,utc,sending||protect,last_activity);
            if(!f.current) {pass_id=0;last_rx=0;survey_hz=0;}
            if(!prepare&&!extended_listening&&(!f.current||edge)) {
                if(auto dial=observe.dial(mission,utc,edge?relay->norad:0,edge?relay->id:"")) {
                    if(station)radio->track_packet(0);
                    if(on_time){times->pause();on_time=false;}
                    auto block=observe.using_if()?radio->receive_if(*dial,12000,stop):
                                                  radio->receive_usb(*dial,12000,stop);
                    report_tuning(observe.using_if()?"IF 12 kHz":"USB-D",block.rx_hz);
                    if(!on_beacon)gap();
                    on_beacon=true;
                    observe.consume(mission,block.start_utc+.001*applied_ms,block.pcm,block.discontinuity);
                    if(!sending&&utc>=next_report) {
                        events.status(std::string(observe.using_if()?"IF 12 kHz · ":"USB-D · ")+observe.status());
                        next_report=utc+3;
                    }
                    continue;
                }
            }
            if(on_beacon){observe.pause();on_beacon=false;held_dial=0.;gap();}
            if(!sending&&!f.current&&!extended_listening&&clock.enabled) {
                const double idle=(f.next?f.next->start_utc-utc:forecast_seconds)-15.;
                clock.idle=idle>0.;
                if(!times)times=std::make_unique<TimeScan>();
                if(auto dial=times->dial(host,idle,s.site)) {
                    auto block=radio->receive_time(*dial,12000,stop);
                    report_tuning("USB-D",block.rx_hz);
                    if(!on_time)gap();
                    on_time=true;
                    if(auto fix=times->consume(block.start_utc,block.pcm,block.discontinuity);
                       fix&&events.time_fix)events.time_fix(*fix,generation);
                    if(utc>=next_report) {
                        events.status("Auto clock · "+times->status()+
                            (f.next?" · next relay "+schedule_time_label(s.site,f.next->start_utc):""));
                        next_report=utc+3;
                    }
                    continue;
                }
            }
            if(on_time){times->pause();on_time=false;held_dial=0.;gap();}
            // Between passes, use spare time for the nominal downlink when
            // neither a reference nor a clock station is being surveyed.
            // No orbital evidence or proof of quiet can come from that dial.
            const bool standby=!f.current&&!prepare&&!extended_listening;
            if(nominal!=standby) {
                gap();held_dial=last_rx=0.;nominal=standby;
            }
            std::string probe_status;
            const bool fresh_audio=last_rx>=host-1.&&last_rx<=host+.25&&!reset;
            if(!sending&&f.current&&ssb)
                state.watch[relay->norad].monitor_pass(f.current->peak_utc,mono,fresh_audio,last_external_rf);
            if(probing&&f.current) {
                // Only the host clock may open a TX window. The receive-only
                // correction is not a source of authorization or TX timing.
                const auto& pass=*f.current;
                if(!pass_id)pass_id=std::uint64_t(std::round(pass.peak_utc));
                ProbeContext c;
                c.mono_now=mono;c.utc_now=host;
                c.pass_id=pass_id;c.pass_start_utc=pass.start_utc;
                c.pass_peak_utc=pass.peak_utc;c.pass_end_utc=pass.end_utc;
                c.maintenance_window(f);
                c.relay_id=relay->id;c.callsign=s.callsign;
                c.useful_passive_rf_age_seconds=history.age(utc,mission.last_observation(relay->norad));
                auto& watch=state.watch[relay->norad];
                c.prior_quiet=s.prior_quiet;
                watch.apply(c);
                c.live_probe_enabled=s.live&&s.probes;c.operator_approval=s.approved;
                c.pinned_supported_target=s.target==relay->id;
                c.operator_monitoring=!stop.stop_requested();
                c.prediction_valid=mission.probe_prediction_valid(relay->norad,host,host+6.);
                c.active_user_job=sending;c.scheduled_user_job=memory.tx.pending();
                c.other_station_activity=last_external_rf>utc-2.||last_activity>=pass.start_utc||
                    !fresh_audio;
                const auto status=memory.probes.update(c);
                probe_status=(status.preventive?" · Preventive probes · ":" · Probes · ")+
                    std::string(probe_block_text(status.block));
                if(status.block==ProbeBlock::insufficient_monitor_history||status.block==ProbeBlock::recent_traffic)
                    probe_status+=" · "+std::to_string(c.quiet_passes)+"/"+
                        std::to_string(MaintenanceProbe::quiet_passes_required);
                if(status.planned&&status.next_slot<status.planned_utc.size())
                    probe_status+=" · "+std::to_string(status.next_slot+1)+"/"+
                        std::to_string(status.planned_utc.size())+" · "+
                        schedule_time_label(s.site,status.planned_utc[status.next_slot]);
                if(status.block==ProbeBlock::none) {
                    const auto frame=memory.probes.prepare(c,status.next_slot);
                    if(frame) {
                        const Bytes text(frame->status_text.begin(),frame->status_text.end());
                        auto up=transmit(frame->callsign,frame->via,text);
                        const double duration=double(up.size())/sample_rate;
                        const auto orbit=mission.tracking_orbit(relay->norad,host);
                        const auto phase=mission.correction(relay->norad,host);
                        if(orbit&&memory.probes.reserve(c,frame->slot,frame->sequence,duration)) {
                            for(auto& sample:up)sample=float(std::clamp(sample*s.volume,-1.,1.));
                            const double slot=status.planned_utc[frame->slot];
                            events.status("Active probe · one public packet · "+std::string(relay->name));
                            gap();
                            const auto allowed=[&] {
                                // A probe is independently armed, so the user
                                // train's recheck does not cover this handoff.
                                refresh(now(),true);
                                const auto t=now();
                                const auto current=mission.tracking_orbit(relay->norad,t);
                                // Finishing capture just before PTT can itself
                                // release a valid stripe or complete message.
                                return !watch.protected_rx(ProbeMonoClock::now())&&
                                    current&&current->gp()==orbit->gp()&&
                                    current->published()==orbit->published()&&
                                    mission.correction(relay->norad,t)==phase&&
                                    !stop.stop_requested()&&!clock.applying&&generation==clock.generation&&
                                    std::abs(t-slot)<=5.&&t>=pass.start_utc&&t+duration+2.<pass.end_utc&&
                                    mission.probe_prediction_valid(relay->norad,t,t+duration+2.);
                            };
                            if(!allowed())continue;
                            probe_shift=probe_rx_offset(frame->slot);
                            const auto tune=[&]{return transmit_tuning(.5*duration);};
                            const auto initial=tune();
                            report_tuning("FM-D TX",initial.tx_hz);
                            radio->transmit(initial,s.planned_radio_watts(initial.tx_hz),up,s.approved,stop,tune,allowed,
                                plot_transmit,return_tones(frame->callsign,frame->via,text));
                            // The pre-tuned USB-D VFO listens immediately after
                            // release, before any return to an IF capture.
                            probe_return_until=now()+duration+2.+.001*applied_ms;
                            history.expect_return(utc,probe_return_until);
                            const auto until=ProbeMonoClock::now()+std::chrono::duration<double>(duration+2.);
                            while(!stop.stop_requested()&&(station?station->epoch()==epoch&&now()<probe_return_until:
                                  ProbeMonoClock::now()<until))radio_rx(true,true);
                            next_report=0;
                            continue;
                        }
                    }
                }
            }
            // Freeze the actual tile that produced an acquisition. Returning
            // to nominal here loses the next burst before a fit can mature.
            survey_hz=f.current?survey_offset(utc-f.current->start_utc,
                !sending&&ssb&&!s.wide_if&&f.receive_search_hz>0,
                last_external_rf>utc-30.||last_activity>=f.current->start_utc,survey_hz,f.receive_search_hz):0.;
            if(!sending&&utc>=next_report) {
                events.status(std::string(relay->name)+(f.current?" · listening":extended_listening?
                    " · listening at pass edge":" · listening on nominal downlink")+
                    (ssb?(s.wide_if?" · 12 kHz IF + USB search":" · USB-D historical search"):" · FM-D")+
                    (listen_page&&ssb&&s.wide_if?(station||state.if_capacity.load()?
                     " · IF carrier tracking + alternate view available":
                     " · IF carrier tracking · checking headroom for alternate view"):"")+
                    (listen_page?" · scheduled 96 · "+candidate_counts(*state.sonate_rx,!in_pass)+
                        (verified_profile.empty()?"":" · last verified "+verified_profile)+recording.status():"")+
                    (s.divider||(listen_page&&!ssb)?"":" · RX 100× + 50×")+" · "+std::to_string(stripes_seen())+" stripes"+
                    " · "+std::to_string(mission.observation_count(relay->id))+" RF samples"+
                    (f.observed?" · checked orbit":f.corrected?" · checked phase":
                     f.receive_hint?" · RX-only orbit hint":" · catalog")+
                    (f.historical_guard?" · widened for published disagreement":"")+
                    (f.next?" · next "+schedule_time_label(s.site,f.next->start_utc):"")+probe_status);
                next_report=utc+3;
            }
            radio_rx(true,false,!standby,f.current?&*f.current:nullptr);
        }
        if(stop.stop_requested()||!sending){
            radio->stop();radio.reset();finish();
            if(listen_page&&s.record_pass) {
                recording.event("stopped",candidate_counts(*state.sonate_rx));
                events.status("Listening stopped"+recording.finish());
            }
            return;
        }
        refresh(now(),true);
        save();
    }
    if(stop.stop_requested())return;
    // A forward skip can land at the original opening while a receive
    // callback is in flight. It grants no later window or new relay.
    if(station) {
        if(now()<timeline.last_host)throw Error("Virtual time moved backwards. Review and re-arm.");
        recheck();
        epoch=station->epoch();
    }
    const auto& call=s.callsign;
    if(echo_if) {
        // Start the 96-pilot buffer on the approved grid. Otherwise even
        // two fields heard while waiting can force a full rollover search
        // in the preparation interval of the final transmission. Preserve
        // qualified earlier evidence through ordinary pass archival.
        clear_requested();
        auto& prior=state.sonate_rx->at(echo_branch);
        if(prior.pass().fields||prior.pass().quiet) {
            const auto until=ProbeMonoClock::now()+100ms;
            page_result(prior.finish_pass([&] {
                return pressure()||ProbeMonoClock::now()>=until;
            }),prior.profile(),true);
            reviewed_fields=reviewed_strong=0;heard_message=false;
        }
    }
    if(scheduled&&s.live&&s.record_pass) {
        recording.begin(*state.sonate_rx,s,now());
        recording.event("window",plan.open,planned_end,selected.exchanges(),selected.active_fields,
                        selected.sonate_required,selected.expected_positions,
                        planned_orbit?planned_orbit->epoch_utc():0.,s.volume,sonate::profile_name(s.sonate_profile));
        events.status("SONATE-2 armed"+recording.status());
    }
    // Only a percentage-limited or explicitly retained page can continue.
    // Its sealed record and cursor depend solely on local transmissions.
    Outgoing page_tx;
    const bool retain=scheduled&&s.live&&
        (s.multipass||(!selected.single_pass&&
         (continuing||s.sweep_policy==SweepPolicy::pass_budget||s.pass_percent)));
    auto& tx=train.page&&!retain?page_tx:state.tx;
    if(!noise&&!continuing) {
        const auto sealed_at=static_cast<std::int64_t>(now());
        auto records=train.page?std::vector<Record>{seal_page(s.keys,s.channel,job.data,sealed_at)}:
            seal_message(s.keys,s.channel,job.data,job.file,sealed_at,divider);
        tx={std::move(records),divider,plan.repetitions,0,train.page,plan.page_exchanges};
        tx.relay_id=relay->id;
        tx.sonate_profile=s.sonate_profile;
    }
    if(s.live)job.data.clear();
    Bytes code;
    if(scheduled) {
        if(continuing&&tx.sonate_profile!=s.sonate_profile)
            throw Error("Pending SONATE-2 page uses a different field profile. Review or discard it first.");
        tx.sonate_required=selected.sonate_required;
        tx.next=0; // playback count for this approval only
        tx.page_exchanges=selected.exchanges();
        code=sonate::encode(tx.records.at(0),tx.sonate_required);
    }
    const auto total=scheduled?selected.exchanges():noise?1:tx.total();
    auto last_active=total;
    if(scheduled) {
        while(last_active&&!sonate::field_plan(sonate::slot_at(selected.exchange_start(last_active-1)),
                                                s.sonate_profile).active)--last_active;
        if(!last_active)throw Error("The approved SONATE-2 calendar contains no active transmit keys.");
    }
    // Only future active keys have a preparation deadline. Use real
    // quiet slots for receiver work and release the limit after the last TX.
    const auto next_active_key=[&](std::size_t i) {
        for(;i<last_active;++i) {
            const auto at=selected.exchange_start(i);
            if(sonate::field_plan(sonate::slot_at(at),s.sonate_profile).active)return at;
        }
        return 0.;
    };
    std::size_t sent=noise||scheduled?0:tx.next,blocked=0,late=0,quiet=0,active=0;
    const auto complete_playback=[&] {
        if(played_all||noise||(scheduled&&
           (tx.attempted.count()<tx.sonate_required||s.multipass)))return;
        played_all=true;
        if(station)virtual_radio::record(station,{virtual_radio::Modem::tunnel,virtual_radio::Outcome::played,source_bits});
        if(events.playback_complete)events.playback_complete();
    };
    const auto played=[&] {if(sent+1==last_active)complete_playback();};
    // During an armed grid an OS clock step invalidates the entire approval.
    // A slow rig may miss an individual key. It must never move the grid.
    const auto grid_origin=timeline.last_mono;
    const double grid_utc=timeline.last_host;
    const auto checked_now=[&] {
        const double utc=now();
        const double elapsed=std::chrono::duration<double>(ProbeMonoClock::now()-grid_origin).count();
        if(!std::isfinite(utc)||(station?station->epoch()!=epoch:std::abs(utc-grid_utc-elapsed)>.075)||
           clock.applying)
            throw Error("Clock changed during the scheduled pass. Review and re-arm.");
        return utc;
    };
    const auto wait_key=[&](double target) {
        while(!stop.stop_requested()&&checked_now()<target) {
            if(station)std::this_thread::sleep_for(100us);
            else execution::sleep_for(1ms);
        }
    };
    std::array<std::size_t,6> sonate_skips{};
    const bool sonate_geometry=!s.live&&!noise&&selected.predicted_geometry&&relay->id=="sonate-2";
    std::vector<ExchangeMargins> packet_path;
    std::size_t weak_uplinks=0;
    double weakest=1e6,strongest=-1e6;
    SonateScenario scenario;
    if(sonate_geometry) {
        scenario.seed=s.downlink.seed;
        scenario.spin_deg_s=s.simulation_sonate_tumble?5.:0.;
        scenario.tx_watts=s.planned_radio_watts(relay->uplink_hz);
        scenario.tx_gain_dbi=s.downlink.antenna_gain_db;
    } else if(!s.live&&!noise&&selected.predicted_geometry) {
        // Simulate the actual endpoints. The surrounding disk was a bound
        // on the offer, not an extra fade or a second receiving station.
        auto points=s;
        points.radius_miles=points.destination_radius_miles=0;
        packet_path=exchange_margins(points,mission,*relay,selected,s.destination.has_value());
        if(packet_path.size()!=total)throw Error("Packet simulation geometry unavailable.");
    }
    while(!stop.stop_requested()&&sent<total) {
        if(station)checked_now();
        const auto key=selected.exchange_start(sent);
        const auto slot=scheduled?sonate::slot_at(key):sonate::Slot{};
        const auto fp=scheduled?sonate::field_plan(slot,selected.sonate_profile):sonate::FieldPlan{};
        if(echo_if)next_tx=next_active_key(sent);
        if(scheduled&&s.live) {
            if(fp.count==4)recording.event("scheduled",key,slot.pilot,fp.positions[0],
                                           fp.positions[1],fp.positions[2],fp.positions[3]);
            else recording.event(fp.active?"scheduled":"quiet",key,slot.pilot,
                                 fp.count?fp.positions[0]:0,fp.count>1?fp.positions[1]:0);
        }
        if(scheduled&&!fp.active) {
            ++quiet;
            if(s.live) {
                refresh(checked_now(),true);
                // This can be the first key, including while still in the
                // preparation interval. Listen through the detector window
                // without scheduling playback or moving the next key.
                const auto until=key+2.58;
                while(!stop.stop_requested()&&checked_now()<until)radio_rx(s.echo);
            }
            ++sent;
            continue;
        }
        if(scheduled)++active;
        if(s.live&&scheduled) {
            while(!stop.stop_requested()&&checked_now()<key-(sent?1.37:3.2))radio_rx(s.echo);
            if(stop.stop_requested())break;
            if(checked_now()>key-.95) {
                if(station)virtual_radio::record(station,{.modem=Modem::tunnel,.outcome=Outcome::missed_key,
                    .norad=unsigned(relay->norad),.position=int(fp.positions[0]),.utc=key});
                recording.event("missed_key",key,checked_now(),"preparation-deadline",fp.count);
                ++late;++sent;continue;
            }
        } else if(s.live&&(plan.page_exchanges||selected.minimum_span_seconds>0.)) {
            // Early rig turnaround must not squeeze the whole train into
            // the rising edge. Leave surplus time in RX, without advancing
            // any later exchange or extending the end of the armed pass.
            const auto slot=selected.exchange_start(sent);
            while(!stop.stop_requested()) {
                const auto utc=now();
                if(utc>=slot)break;
                if(!std::isfinite(utc)||utc<plan.open||slot-utc>exchange)
                    throw Error("Clock moved outside the armed pass. TX disarmed.");
                radio_rx(s.echo);
            }
            if(stop.stop_requested())break;
        }
        const auto payload=[&] {
            if(!scheduled)return noise?noise_payload(divider):tx.payload();
            const auto byte=[&](unsigned lane){return code.at(fp.positions[lane]);};
            if(fp.count==4)return sonate::rapid_field(slot.pilot,{byte(0),byte(1),byte(2),byte(3)});
            if(fp.count==2)return sonate::paired_field(slot.pilot,byte(0),byte(1));
            return sonate::field(slot.pilot,byte(0));
        }();
        auto up=transmit(call,relay->digipeater_path,payload);
        // Simulation uses packet duration at nominal deviation. The
        // radio-specific relationship between drive and deviation is unknown.
        if(s.live)for(auto& sample:up)sample=float(std::clamp(sample*s.volume,-1.,1.));
        events.status(std::string(s.live?"Live":"Simulation")+" · "+std::string(relay->name)+
            " · "+std::to_string(sent+1)+"/"+std::to_string(total)+" · "+
            (scheduled?"96-character scheduled field":std::to_string(divider)+"×")+" · simplex");
        // Neither decoder can join the ends of audio separated by our PTT.
        gap();
        if(s.live&&scheduled) {
            refresh(checked_now(),true);
            const double duration=double(up.size())/sample_rate;
            const double down=double(transmit(call,relay->digipeater_path,payload,{true,18,4}).size())/sample_rate;
            auto dial=tuning_at(key+.5*duration,TuningLeg::transmit);
            if(station)radio->track_packet(relay->norad);
            // TX and RX have different midpoint times and opposite
            // Doppler directions. Program both before keying the split.
            dial.rx_hz=tuning_at(key+duration+.35+.5*down,
                echo_if?TuningLeg::page_if:TuningLeg::receive).rx_hz;
            s.prepare_fm(dial,true);
            if(echo_if) {
                dial.rx_hz=std::round(dial.rx_hz);
                dial.echo_if=true;
            }
            if(checked_now()>key-.95) {
                if(station)virtual_radio::record(station,{.modem=Modem::tunnel,.outcome=Outcome::missed_key,
                    .norad=unsigned(relay->norad),.position=int(fp.positions[0]),.utc=key});
                recording.event("missed_key",key,checked_now(),"prepared-late",fp.count);
                ++late;++sent;continue;
            }
            report_tuning("FM-D TX",dial.tx_hz);
            bool recorded_tx_start=false;
            const auto tx_audio=[&](std::span<const float> pcm) {
                plot_transmit(pcm);
                if(!recorded_tx_start) {
                    recorded_tx_start=true;
                    recording.event("tx_audio",now(),key,pcm.size(),dial.tx_hz);
                }
            };
            try {
                radio->transmit(dial,s.planned_radio_watts(dial.tx_hz),up,s.approved,stop,[&] {
                        wait_key(key-1.);
                        return dial;
                    },[&] {
                        // Keep disk reload out of the 110 ms PTT budget.
                        wait_key(key-.15);
                        if(stop.stop_requested())return false;
                        refresh(checked_now(),true);
                        wait_key(key);
                        if(stop.stop_requested())return false;
                        recheck();
                        const auto at=checked_now();
                        if(at<key||!exchange_fits(plan,at,duration+down+.85)||
                           !coverage(s,mission,*relay,divider,true,at,at+duration+down+.85).fits())return false;
                        tuning_at(at,TuningLeg::transmit);
                        tuning_at(at+duration,TuningLeg::transmit);
                        if(checked_now()>key+.11)throw MissedSlot("SONATE-2 UTC key expired");
                        return !stop.stop_requested();
                    },tx_audio,return_tones(call,relay->digipeater_path,payload),[&] {
                        ++tx.next;
                        tx.last_key=key;
                        for(unsigned n=0;n<fp.count;++n)tx.attempted.set(fp.positions[n]);
                        if(fp.count==4)recording.event("played",now(),key,fp.positions[0],
                            fp.positions[1],dial.tx_hz,fp.positions[2],fp.positions[3]);
                        else recording.event("played",now(),key,fp.count?fp.positions[0]:0,
                                             fp.count>1?fp.positions[1]:0,dial.tx_hz);
                        if(echo_if)recording.event("echo_if",key,dial.rx_hz,0,
                                                   sonate::profile_name(s.sonate_profile),"doppler");
                        played();
                    });
            } catch(const MissedSlot&) {
                if(station)virtual_radio::record(station,{.modem=Modem::tunnel,.outcome=Outcome::missed_key,
                    .norad=unsigned(relay->norad),.position=int(fp.positions[0]),.utc=key});
                recording.event("missed_key",key,checked_now(),"ptt-deadline",fp.count);
                ++sent;++late;continue;
            }
            reply_dial=dial.rx_hz;
            reply_key=key;
            if(echo_if)next_tx=next_active_key(sent+1);
            while(!stop.stop_requested()) {
                const auto utc=checked_now();
                // A full block can still be queued at wall-clock +2.58.
                // Finish that field against its actual dial and time. Do
                // not wait for new audio or spend the next key's setup.
                if(utc>=key+2.58&&(!echo_if||consumed_until>=key+sonate::end_audio||
                   utc>=key+2.70||radio->queued_seconds()<=0.))break;
                radio_rx(s.echo);
            }
            reply_key=-1.;
            reply_dial=0.;
        } else if(s.live) {
            refresh(now());
            if(now()<plan.open)throw Error("Clock moved outside the armed pass. TX disarmed.");
            if(!exchange_fits(plan,now(),exchange-1.))break;
            const double midpoint=up.size()/96000.;
            const auto t=transmit_tuning(midpoint);
            report_tuning("FM-D TX",t.tx_hz);
            radio->transmit(t,s.planned_radio_watts(t.tx_hz),up,s.approved,stop,[&]{return transmit_tuning(midpoint);},[&] {
                // Radio preparation can span seconds. Recheck with the
                // actual clock after VFO and power verification, at PTT.
                refresh(now(),sent==0);
                const auto key_time=now();
                return exchange_fits(plan,key_time,exchange-1.)&&
                    coverage(s,mission,*relay,divider,false,key_time,key_time+exchange-1.).fits();
            },plot_transmit,return_tones(call,relay->digipeater_path,payload),[&] {
                if(!noise)++tx.next;
                played();
            });
            // Fixed turnaround, never an acknowledgement or an input to
            // retransmission. No outgoing-content cache for echo matching.
            const auto turnaround=up.size()/48000.+1.2;
            const auto until=execution::Clock::now()+std::chrono::duration<double>(turnaround);
            const auto virtual_until=station?checked_now()+turnaround:0.;
            while(!stop.stop_requested()&&(station?checked_now()<virtual_until:execution::Clock::now()<until))
                radio_rx(s.echo);
        } else if(!noise&&blocked_in_simulation(s,selected,sent)) {
            plot_transmit(up);
            // A ground obstruction removes the entire reply. The next
            // surviving reply still uses its original scenario time.
            ++blocked;
            if(scheduled)for(unsigned n=0;n<fp.count;++n)tx.attempted.set(fp.positions[n]);
            ++tx.next;
        } else {
            // The relay regenerates the waveform. Alter the path bit and
            // flag padding on the return. Only a captured packet gets a reply.
            plot_transmit(up);
            if(scheduled)for(unsigned n=0;n<fp.count;++n)tx.attempted.set(fp.positions[n]);
            auto down=transmit(call,relay->digipeater_path,payload,{true,18,4});
            auto reply=channel;
            bool repeated=true;
            if(sonate_geometry) {
                const auto at=key+(scheduled?0.:1.);
                auto orbit=mission.tracking_orbit(relay->norad,at);
                if(!orbit)orbit=mission.orbit(relay->norad);
                if(!orbit)throw Error("No local SONATE-2 orbit for the predicted simulation.");
                const auto adjustment=mission.correction(relay->norad,at).value_or(satellite::Adjustment{});
                const auto geometry=tunnel::sonate_geometry(*orbit,adjustment,s.site,s.destination.value_or(s.site),
                    at,double(up.size())/sample_rate,double(down.size())/sample_rate,reply.reply_delay_seconds);
                const auto result=sonate_exchange(geometry,scenario,channel);
                repeated=result.status==SonateStatus::repeated;
                if(repeated) {
                    reply=result.channel;
                    weakest=std::min(weakest,result.cn0_db_hz);
                    strongest=std::max(strongest,result.cn0_db_hz);
                } else ++sonate_skips.at(static_cast<std::size_t>(result.status));
            } else {
                // Synthetic outage phases start at time zero.
                reply.scenario_time_seconds=17.+sent*exchange+up.size()/48000.;
                if(!packet_path.empty()) {
                    const auto& path=packet_path.at(sent);
                    repeated=path.up>=0;
                    if(!repeated)++weak_uplinks;
                    // Model the RF level, not the scheduler's reserve. The
                    // native receiver still sees all selected impairments.
                    reply.loss_db=path.reply_loss_db;
                    if(!std::isfinite(reply.loss_db))repeated=false;
                }
            }
            if(repeated) {
                auto output=simulate_downlink(down,reply,stop);
                if(stop.stop_requested())break;
                if(scheduled) {
                    // Regenerated audio starts after the uplink. Preserve its
                    // modeled turnaround, channel tail and public UTC epoch.
                    const double origin=key+double(up.size())/sample_rate;
                    const auto limit=std::size_t(std::llround((key+2.60-origin)*sample_rate));
                    output.samples.resize(limit,0);
                    for(std::size_t start=0;start<limit&&!stop.stop_requested();start+=960)
                        receive(std::span(output.samples).subspan(start,std::min<std::size_t>(960,limit-start)),
                                true,origin+double(start)/sample_rate);
                } else receive(output.samples,true);
                gap();
            }
            if(!noise)++tx.next;
        }
        ++sent;
    }
    const bool partial=scheduled&&tx.attempted.count()<tx.sonate_required;
    // The final key may have expired after sufficient earlier positions
    // actually drained. No received evidence is involved in this decision.
    if(s.live&&scheduled&&sent==total&&active>late&&!stop.stop_requested()) {
        if(!partial&&!s.multipass)complete_playback();
        else if(station)virtual_radio::record(station,{.modem=Modem::tunnel,.outcome=Outcome::partial,
            .bits=source_bits,.norad=unsigned(relay->norad),.required=tx.sonate_required,.fields=unsigned(active-late)});
    }
    if(radio) {radio->stop();radio.reset();gap();finish();}
    if(scheduled)end_page();
    const auto transmitted_coordinates=tx.attempted.count();
    if(stop.stop_requested())return;
    if(s.live&&sent<total) {
        if(noise)throw Error("Pass window closed before the noise transmission.");
        if(train.page&&!s.multipass)
            throw Error("Page window closed early. Delivery unconfirmed. No follow-up armed.");
        events.status("Paused · "+std::to_string(sent)+"/"+std::to_string(total)+
            " scheduled keys elapsed. Review and press Transmit to resume, or Cancel to discard."+
            recording.finish());
        return;
    }
    // A local send is finished once we have played enough distinct public
    // positions. Remote reception, including our own echo, has no say here.
    if(!noise&&(!retain||(!partial&&!s.multipass)||!tx.pending()))tx={};
    if(s.live&&scheduled&&active==late)
        throw Error("All scheduled UTC keys expired. No field transmitted. Review and re-arm.");
    auto summary=std::string(s.live?(partial?"Partial page sent":"Transmission complete"):
        noise?"Simulation complete":simulated_deliveries?"Simulation complete · peer decoded":"Simulation complete · no peer decode");
    if(scheduled) {
        summary+=" · "+std::to_string(active-late)+" scheduled 96-character fields";
        summary+=" · "+std::to_string(quiet)+" quiet slots";
        if(late)summary+=" · "+std::to_string(late)+" missed UTC keys";
        if(!s.live||s.echo) {
            if(echo_if)summary+=" · Wide IF echoes · RX Doppler tracking";
            const auto& pass=state.sonate_rx->at(echo_branch).last_pass();
            summary+=" · "+std::to_string(pass.strong())+" strong positions (candidates)";
            if(pass.controls)summary+=" · "+std::to_string(pass.control_hits)+"/"+
                std::to_string(pass.controls)+" strong off-time or quiet controls";
        } else summary+=" · Echo decoding off";
        summary+=" · "+std::to_string(transmitted_coordinates)+" distinct coordinates transmitted";
        if(retain&&tx.pending())summary+=" · Transmit to resume, edit for a new message or Cancel to discard";
        if(blocked)summary+=" · "+std::to_string(blocked)+" blocked";
    } else summary+=" · "+std::to_string(divider)+"× · "+std::to_string(sent)+" exchanges · "+
        (blocked?std::to_string(blocked)+" blocked · ":"")+std::to_string(stripes_seen())+" stripes observed";
    if(sonate_geometry) {
        const auto skips=[&](SonateStatus status){return std::to_string(sonate_skips.at(static_cast<std::size_t>(status)));};
        summary+=" · SONATE-2 losses · "+skips(SonateStatus::greeting)+" greeting, "+
            skips(SonateStatus::busy)+" busy, "+skips(SonateStatus::weak_uplink)+" weak uplink, "+
            skips(SonateStatus::horizon)+" below horizon";
        if(weakest<=strongest)summary+=" · reply C/N₀ "+std::to_string(std::lround(weakest))+
            " to "+std::to_string(std::lround(strongest))+" dB-Hz";
    } else if(!packet_path.empty())summary+=" · "+std::to_string(weak_uplinks)+" weak uplinks";
    if(scheduled&&s.live)summary+=recording.finish();
    events.status(std::move(summary));
}

void run(Job job,Memory& memory,matrix_ui::SatelliteHardware hw,const Events& events,std::stop_token stop,
         Radio::TransportFactory transport) {
    // Release the station before waiting on an interrupted capture writer.
    // Keep any restoration failure visible to the GUI's release interlock.
    PassLog recording;
    std::optional<Radio> radio;
    const auto station=job.settings.live?job.settings.virtual_station:nullptr;
    const bool sending=job.action==Action::send;
    bool played_all=false;
    try {
        run_session(std::move(job),memory,std::move(hw),events,stop,radio,std::move(transport),
                    played_all,recording);
        if(station&&sending&&!played_all&&stop.stop_requested())
            virtual_radio::record(station,{virtual_radio::Modem::tunnel,virtual_radio::Outcome::cancelled});
    } catch(const std::exception& cause) {
        if(station&&!played_all)virtual_radio::record(station,{virtual_radio::Modem::tunnel,
            stop.stop_requested()?virtual_radio::Outcome::cancelled:
            sending?virtual_radio::Outcome::tx_failed:virtual_radio::Outcome::rx_failed});
        // A cancelled wait or audio exception must still surface a failed
        // physical restoration to the controller's release interlock.
        if(radio)try {radio->stop();}
        catch(const std::exception& release) {
            throw Error(std::string(cause.what())+" · "+release.what()+recording.interrupted("release"));
        }
        const auto saved=recording.interrupted(stop.stop_requested()?"cancelled":"error");
        if(!saved.empty())throw Error(std::string(cause.what())+saved);
        throw;
    }
    if(radio)try {radio->stop();}
    catch(const std::exception& release) {
        throw Error(std::string(release.what())+recording.interrupted("release"));
    }
    if(recording.active()) {
        const auto saved=recording.interrupted("cancelled");
        if(events.status)events.status("Cancelled"+saved);
    }
}
}
