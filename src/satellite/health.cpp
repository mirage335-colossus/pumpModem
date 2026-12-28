#include "datapump/satellite/health.hpp"
#include "datapump/satellite/ao73.hpp"
#include "datapump/satellite/so131.hpp"
#include "datapump/satellite/frequency_reference.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/traffic.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

namespace datapump::satellite {
namespace {
enum class Ao73Thermal { unknown, warm, cooling, cold };

Ao73Thermal ao73_thermal(const Orbit& orbit,double utc,Adjustment a) {
    if(orbit.norad()!=39444||!std::isfinite(utc)||utc< -2208987600.||utc>=4133980800.)
        return Ao73Thermal::unknown;
    // Engineering guards, not measured thermal coefficients. At 15 min
    // the illustrative 12 min time constant reaches 71% of the reported
    // 15 kHz extreme, near the 10.9 kHz of clear uplink at 435.142 MHz.
    // Both verified Dec 28 openings were <11 min into the eclipse.
    constexpr double deep=15*60.,recovery=5*60.;
    const auto shadow=[&](double at)->std::optional<bool> {
        const auto p=adjusted_position(orbit,at,{},a);
        if(!p)return {};
        return sunlight_fraction(*p,at)<.5;
    };
    // In AO-73's orbit the sunlit arc is much longer than this entire
    // lookback. Two shadowed endpoints belong to the same eclipse.
    const auto now=shadow(utc);
    if(!now)return Ao73Thermal::unknown;
    double end=utc;
    if(!*now) {
        const auto recent=shadow(utc-recovery);
        if(!recent)return Ao73Thermal::unknown;
        if(!*recent)return Ao73Thermal::warm;
        // Check the length of the eclipse that just ended. A grazing
        // transit must not become a deep eclipse after reillumination.
        double lo=utc-recovery;
        for(unsigned i=0;i<10;++i) {
            const double mid=(lo+end)*.5;
            const auto dark=shadow(mid);
            if(!dark)return Ao73Thermal::unknown;
            if(*dark)lo=mid;
            else end=mid;
        }
    }
    const auto early=shadow(end-deep);
    if(!early)return Ao73Thermal::unknown;
    return *early?Ao73Thermal::cold:Ao73Thermal::cooling;
}
}

bool ao73_thermal_eligible(const Orbit& orbit,double utc,Adjustment a) {
    const auto state=ao73_thermal(orbit,utc,a);
    return state==Ao73Thermal::warm||state==Ao73Thermal::cooling;
}
double ao73_acquisition_prior_hz(const Orbit& orbit,double utc,Adjustment a) {
    const auto state=ao73_thermal(orbit,utc,a);
    return state==Ao73Thermal::cooling||state==Ao73Thermal::cold?1000.:0.;
}

namespace {
// Engineering scenarios, not measured present-day state or life forecasts.
// Array and battery units are relative to one hour at mean bus demand.
// See _ref/satellite/Astra-6.3/spacecraft-health.md.
struct Bus {
    double array,capacity,thermal_minutes,output,gain,background;
};
Bus parameters(int id,bool stressed) {
    switch(id) {
    case 44909:return stressed?Bus{1.55,.40,15,.53,-2,.96}:Bus{2.0,1.4,15,.94,0,.62};
    case 43803:return stressed?Bus{1.45,.22,9,.42,-3,1.1}:Bus{1.93,.86,9,.82,-.6,.7};
    case 43700:return stressed?Bus{1.55,1.8,38,.72,-3,1.25}:Bus{2.1,2.4,38,1,0,.82};
    case 7530:return stressed?Bus{.78,0,18,.29,4,1.15}:Bus{1.,0,18,.58,1.8,.79};
    case 39444:return stressed?Bus{1.42,.28,12,.42,-2,1.05}:Bus{1.87,.62,12,.77,-.4,.74};
    case 24278:return stressed?Bus{.70,.10,17,.19,-3,1.05}:Bus{1.44,.28,17,.48,-1,.72};
    case 44881:return stressed?Bus{1.18,.14,8,.29,-4,1.2}:Bus{1.69,.52,8,.66,-1,.82};
    default:return {};
    }
}
constexpr double step=spacecraft_step_seconds,day=86400;
constexpr int block=720;
constexpr double tau=2*std::numbers::pi;
double within(double utc,double interval) {return utc-interval*std::floor(utc/interval);}
bool awaiting_command(double t,bool stress) {
    return within(t,stress?21600.:43200.)<(stress?18000.:3600.);
}
bool maintenance(double t,bool stress) {
    return within(t,stress?day:7*day)<(stress?14400.:3600.);
}
struct Sample {
    double sun=0,warm=0,charge=1;
    bool powered=true,valid=false,reset=false;
};
struct History {
    Orbit orbit;
    SpacecraftScenario scenario;
    double begin;
    std::array<Sample,block+1> rows{};
    History(const Orbit& o,const Mode& mode,SpacecraftScenario s,double first)
        :orbit(o),scenario(s),begin(first) {
        // Replay on an absolute UTC grid. Bound initialization and storage
        // even after a jump of several years or a backwards history query.
        const bool stress=s==SpacecraftScenario::stressed;
        const auto bus=parameters(mode.norad,stress);
        const double memory=std::exp(-step/(bus.thermal_minutes*60));
        double dark=first-2*day;
        Sample v;
        const int prior=mode.norad==7530?2880:2*block;
        for(int i=-prior;i<=block;++i) {
            const double t=first+step*i;
            const auto p=o.at(t,{});
            v.valid=p.has_value();
            v.sun=p?sunlight_fraction(*p,t):0;
            if(v.sun<.15)dark=t;
            v.reset=t-dark<day;
            if(i>=0)rows[i]=v;
            const bool idle=mode.norad==24278&&awaiting_command(t,stress);
            const bool telemetry=mode.norad==39444&&maintenance(t,stress);
            const double load=idle?0:telemetry?1.:traffic_demand(mode,t);
            if(bus.capacity>0) {
                // Unloaded bus remains alive after the RF undervoltage trip.
                // Resume only after material recharge. This is hysteretic.
                const double demand=!v.powered||idle?.24:.84+.35*load;
                v.charge=std::clamp(v.charge+(v.sun*bus.array-demand)*step/(3600*bus.capacity),0.,1.);
                if(v.charge<=.08)v.powered=false;
                else if(v.charge>=.43)v.powered=true;
            } else v.charge=-1;
            const double equilibrium=.88*v.sun+(v.powered?.12*load:0);
            v.warm=memory*v.warm+(1-memory)*equilibrium;
        }
    }
};
const History& history(const Orbit& o,const Mode& mode,double t,SpacecraftScenario s) {
    // At most one six-hour tile per spacecraft per thread. Sharing by
    // NORAD alone would accidentally retain a replaced element set.
    static thread_local std::array<std::optional<History>,8> cache;
    const auto modes=catalog();
    const auto i=std::ranges::find(modes,o.norad(),&Mode::norad)-modes.begin();
    auto& item=cache.at(i);
    const double first=t-within(t,step*block);
    if(!item||item->begin!=first||!item->orbit.same_propagator(o)||item->scenario!=s)
        item.emplace(o,mode,s,first);
    return *item;
}
SpacecraftState at(const Orbit& orbit,const Mode& mode,double t,SpacecraftScenario scenario,RelayView view) {
    SpacecraftState h;
    const auto stop=[&](Service why,bool beacon=false) {
        h.service=why;h.relay=false;h.beacon=beacon&&mode.beacon_hz>0;
        return h;
    };
    if(!std::isfinite(t)||t< -2208988800.||t>=4133980800.||orbit.norad()!=mode.norad)
        return stop(Service::unknown);
    // A direct beacon has no linear transponder or modeled relay bus.
    if(mode.beacon_only)return orbit.at(t,{})?stop(Service::telemetry,true):stop(Service::unknown);
    // A voice repeater can be quiet or unavailable even during a pass.
    // There is no linear payload or continuously keyed frequency reference.
    if(mode.fm_only)return orbit.at(t,{})?stop(Service::intermittent):stop(Service::unknown);
    if(!parameters(mode.norad,false).array)return stop(Service::unknown);
    const auto& tile=history(orbit,mode,t,scenario);
    const double row=(t-tile.begin)/step;
    const auto i=std::min(int(row),block-1);
    const auto& v=tile.rows[i];
    const auto& next=tile.rows[i+1];
    if(!v.valid)return stop(Service::unknown);
    h.sunlight=v.sun;
    h.warmth=std::lerp(v.warm,next.warm,row-i);
    h.charge=std::lerp(v.charge,next.charge,row-i);
    h.beacon=mode.beacon_hz>0;
    const bool stress=scenario==SpacecraftScenario::stressed;
    const bool dynamic=scenario!=SpacecraftScenario::reference;
    h.dynamic=dynamic;
    if(mode.norad==7530) {
        if(v.sun<.15)return stop(Service::eclipse);
        // Unobserved timer phase. During eclipse seasons assume the
        // historically favoured B reset, otherwise a daily A/B clock.
        const bool b=v.reset||within(t,2*day)>=day;
        if(b!=mode.inverting)return stop(Service::other_mode);
    }
    if(dynamic&&!v.powered)return stop(Service::undervoltage);
    const auto cycle=relay_cycle(mode);
    if(view==RelayView::instantaneous&&cycle.period_seconds&&
       within(t,cycle.period_seconds)>=cycle.on_seconds)return stop(Service::intermittent);
    if(!dynamic)return h;

    const auto bus=parameters(mode.norad,stress);
    const double load=traffic_demand(mode,t);
    const double cold=1-h.warmth;
    const double low=h.charge<0?0:std::max(0.,1-h.charge/.5);
    h.available=bus.output*(1-.45*low);
    h.background=bus.background*load;
    h.gain_db=bus.gain;
    switch(mode.norad) {
    case 7530: {
        // A single unbuffered bus powers the selected converter. An
        // increase in small-signal gain can accompany a lower output limit.
        const double spin=.89+.11*std::sin(tau*t/48);
        h.available*=v.sun*bus.array*spin;
        if(!mode.inverting)h.gain_db=stress?-1.:0.;
        const double sag=std::min(2.,h.background/std::max(.02,h.available));
        const double key=.5+.5*std::sin(tau*t/2.4);
        h.load_response_hz=(mode.inverting?1.:.24)*(stress?13.:3.)*key;
        h.frequency_hz=h.load_response_hz*sag+(mode.inverting?1.:.24)*1.3*cold;
        break;
    }
    case 44909: {
        // Occasional deep pattern nulls, independent of an energy trip.
        const double spin=.5+.5*std::sin(tau*t/83.);
        h.fade_db=-(stress?23.:12.)*std::pow(spin,18);
        h.frequency_hz=(stress?6.:1.2)*cold;
        break;
    }
    case 43803:
        // The telemetry failure alone gives no reason to silence the relay.
        h.beacon=false;
        h.frequency_hz=(stress?24.:2.)*cold+(stress&&low>.35?90.:0.);
        break;
    case 43700:
        // Buffered commercial host. Earth shadow changes temperature,
        // without imposing a solar-only outage or a LEO attitude fade.
        // Hotter gives a positive residual in the cited LO hypothesis.
        h.frequency_hz=(stress?10.:5.)*h.warmth+(stress?4.:1.5)*std::sin(tau*t/1080.);
        break;
    case 39444:
        // Short illustrative maintenance windows, not a UTC command plan.
        if(maintenance(t,stress))
            return stop(Service::telemetry,true);
        // Higher cold uplink centre on an inverting relay shifts a fixed
        // uplink higher at the output. Direct telemetry is independent.
        h.frequency_hz=(stress?cold_uplink_shift_hz(mode.norad):1800.)*cold;
        break;
    case 24278:
        // A powered bus alone does not assert an enabling command.
        if(awaiting_command(t,stress))
            return stop(Service::uncommanded);
        h.frequency_hz=(stress?42.:7.)*cold+(stress?15.:3.)*low*load;
        break;
    case 44881:
        h.frequency_hz=(stress?60.:9.)*cold+low*12;
        break;
    }
    return h;
}
}
SpacecraftState spacecraft_state(const Orbit& o,const Mode& m,double t,SpacecraftScenario s,RelayView view) {
    auto h=at(o,m,t,s,view);
    if(h.dynamic&&h.relay) {
        const auto next=at(o,m,t+.125,s,view);
        if(next.relay) {
            h.frequency_rate_hz_s=8*(next.frequency_hz-h.frequency_hz);
            h.load_response_hz_s=8*(next.load_response_hz-h.load_response_hz);
        }
    }
    return h;
}
namespace {
// A stable, short-period occupancy pattern is a controlled simulation stressor
// for a single-channel FM repeater. It avoids mistaking a random draw for
// satellite knowledge, while ensuring repeated fixture runs reproduce the
// same service interruption geometry.
std::uint64_t fm_mix(std::uint64_t x) {
    x+=0x9e3779b97f4a7c15ULL;
    x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;
    x=(x^(x>>27))*0x94d049bb133111ebULL;
    return x^(x>>31);
}
bool fm_occupied(const Mode& m,double t,SpacecraftScenario s) {
    if(s==SpacecraftScenario::reference)return false;
    // Ten-second slots represent other single-channel users. Occupancy shares
    // are synthetic test controls, not measured statistics for a satellite.
    const auto slot=static_cast<std::int64_t>(std::floor(t/10.));
    const auto sample=fm_mix(static_cast<std::uint64_t>(slot)^(
        static_cast<std::uint64_t>(static_cast<unsigned>(m.norad))*0x632be59bd9b4e019ULL));
    const auto occupied=s==SpacecraftScenario::typical?12u:38u;
    return sample%100<occupied;
}
bool fm_telemetry(const Mode& m,double t,SpacecraftScenario s) {
    if(m.norad!=101101||s==SpacecraftScenario::reference)return false;
    // Model a telemetry collision, with an assumed slot phase independent
    // of squelch renewal. A real busy slot may instead defer the packet.
    const bool stress=s==SpacecraftScenario::stressed;
    const double slot=so131_slot_start(t,stress);
    return t<slot+so131_telemetry_duration(slot,stress);
}
}
SpacecraftState matrix_spacecraft_state(const Orbit& o,const Mode& m,double t,
                                        SpacecraftScenario scenario,RelayView view) {
    if(!m.matrix_fm())return spacecraft_state(o,m,t,scenario,view);
    SpacecraftState h;
    if(!std::isfinite(t)||t< -2208988800.||t>=4133980800.||o.norad()!=m.norad) {
        h.relay=false;h.beacon=false;h.service=Service::unknown;return h;
    }
    const auto position=o.at(t,{});
    if(!position) {h.relay=false;h.beacon=false;h.service=Service::unknown;return h;}
    h.beacon=false;
    h.sunlight=sunlight_fraction(*position,t);
    h.dynamic=scenario!=SpacecraftScenario::reference;
    h.available=1.;
    // SO-50 and SO-131 have a two-leg antenna model at the actual sites in the
    // sampled FM path. Do not additionally charge a generic fade here.
    if(h.dynamic&&m.norad!=27607&&m.norad!=101101) {
        // This models receive-path variation and satellite orientation as a
        // broad envelope only. No entry has a measured fade curve here.
        const double phase=2.*std::numbers::pi*(t/83. + double(m.norad%97)/97.);
        const double slow=2.*std::numbers::pi*(t/337. + double(m.norad%53)/53.);
        const double crest=.5+.5*std::sin(phase);
        const double drift=.35+.65*(.5+.5*std::sin(slow));
        const double maximum=scenario==SpacecraftScenario::typical?8.:20.;
        h.fade_db=-maximum*std::pow(crest,6.)*drift;
    }
    h.service=Service::active;
    if(view==RelayView::instantaneous) {
        if(fm_telemetry(m,t,scenario)) {
            h.relay=false;h.service=Service::telemetry;
        } else if(fm_occupied(m,t,scenario)) {
            h.relay=false;h.service=Service::intermittent;
        }
    }
    return h;
}
bool matrix_spacecraft_covers(const Orbit& o,const Mode& m,double t,double duration,
                              SpacecraftScenario scenario,RelayView view) {
    if(!m.matrix_fm())return spacecraft_covers(o,m,t,duration,scenario,view);
    if(!(duration>0&&duration<=day&&std::isfinite(t))||
       !matrix_spacecraft_state(o,m,t,scenario,view).relay)return false;
    // Check the start of any telemetry outage, each occupancy boundary
    // and the final instant. Power alone does not promise open squelch.
    if(view==RelayView::powered)
        return matrix_spacecraft_state(o,m,t+duration,scenario,RelayView::powered).relay;
    const double end=t+duration;
    if(m.norad==101101&&scenario!=SpacecraftScenario::reference) {
        const bool stress=scenario==SpacecraftScenario::stressed;
        if(so131_slot_start(t,stress)+so131_telemetry_period(stress)<=end)return false;
    }
    for(double edge=(std::floor(t/10.)+1.)*10.;edge<end;edge+=10.)
        if(!matrix_spacecraft_state(o,m,edge,scenario,view).relay)return false;
    return matrix_spacecraft_state(o,m,end,scenario,view).relay;
}
bool spacecraft_covers(const Orbit& o,const Mode& m,double t,double duration,SpacecraftScenario s,RelayView view) {
    if(!(duration>0&&duration<=day&&std::isfinite(t))||!at(o,m,t,s,view).relay)return false;
    // Test every discontinuity of the bus and command schedule. The fast
    // repeating mode must never be checked only at equally spaced samples.
    const auto cycle=relay_cycle(m);
    if(view==RelayView::instantaneous&&cycle.period_seconds&&
       duration>cycle.on_seconds-within(t,cycle.period_seconds))return false;
    for(double next=t-within(t,step)+step;next<t+duration;next+=step)
        if(!at(o,m,next,s,view).relay)return false;
    return true;
}
const char* service_description(Service reason) {
    switch(reason) {
    case Service::active:return "relay on";
    case Service::eclipse:return "eclipse · solar only";
    case Service::undervoltage:return "low voltage · RF off";
    case Service::other_mode:return "other mode active";
    case Service::telemetry:return "telemetry only";
    case Service::uncommanded:return "waiting for command";
    case Service::intermittent:return "duty cycle off";
    default:return "state unavailable";
    }
}
}
