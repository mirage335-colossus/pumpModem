// Chronological, observation-free SONATE-2 publication replay.
// See _ref/satellite/Astra-6.3/sonate-aging.md for scope and provenance.
#include "gui/tunnel/coverage.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/region.hpp"
#include "sonate_residual.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {
using namespace datapump;
using namespace gui::tunnel_ui;
using satellite::Orbit;
constexpr double day=86400.,holdout=1788220800.; // 2026-09-01 UTC
constexpr satellite::Site site{30.5052,-97.8203,240.};
constexpr int id=59112;

void check(bool ok,const char* why) { if(!ok)throw std::runtime_error(why); }

struct Publication {
    satellite::Elements tle;
    Orbit orbit;
};

std::vector<Publication> archive(const char* path,std::size_t count) {
    std::ifstream file(path);
    std::vector<Publication> data;
    for(std::string label,a,b;std::getline(file,label);) {
        check(bool(std::getline(file,a)&&std::getline(file,b)),"truncated SONATE archive");
        Orbit o(a,b);
        check(o.norad()==id&&(data.empty()||o.epoch_utc()>data.back().orbit.epoch_utc()),
              "wrong object or out of order SONATE epoch");
        data.push_back({{a,b},o});
    }
    check(data.size()==count,"incomplete SONATE archive");
    return data;
}

// The built-in GP may be years newer. Stage just the frozen publication
// through the same local import boundary as the Predictions editor.
tunnel::Mission freeze(const Publication& parent) {
    auto exchange=std::make_shared<satellite::ObservationExchange>();
    satellite::Predictions selected;
    selected.elements.emplace(id,parent.tle);
    exchange->publish_imports(selected,{});
    tunnel::Mission mission;
    mission.station(site);
    mission.radius_miles(5);
    mission.exchange(exchange);
    mission.reload("absent-sonate-replay-directory",parent.orbit.epoch_utc());
    check(mission.orbit(id)->gp()==parent.orbit.gp(),"failed to freeze historical parent");
    return mission;
}

struct Score {
    unsigned pairs=0,inside=0,passes=0,offered=0,consistent=0,enough=0,partial=0;
    unsigned whole_partial=0,partial_positions=0,usable_partial_positions=0;
    int previous_bucket=-1;
    double transverse=0.,velocity=0.;
    std::vector<double> separation;
};

// Audit every second and both ends of the entire offered interval using
// the later publication. Include site, oscillator and dial hold allowances.
// No simulated fades, demodulation, verifier or inference of delivery.
unsigned positions(const Orbit& first,const Orbit& later,const Schedule& plan,
            const Settings& settings,const tunnel::Relay& relay) {
    const double scale=relay.uplink_hz/299792.458;
    const double radius=settings.radius_miles*1.609344*1.007;
    const auto usable=[&](double utc) {
        const auto p=first.at(utc,site),q=later.at(utc,site);
        if(!p||!q||q->range_km<=radius)return false;
        const double angle=std::asin(radius/q->range_km)+radius/6334.;
        if(q->elevation_deg-angle*180./std::numbers::pi<5.)return false;
        const double slope=(q->fixed_speed_km_s*q->fixed_speed_km_s/(q->range_km-radius)+.012)*scale;
        const auto rate=std::abs(q->range_rate_km_s-p->range_rate_km_s)+satellite::sight_rate_error_km_s(*q,radius);
        const double hz=rate*scale+relay.uplink_hz*settings.shift_ppm*1.e-6;
        return hz+1.+1.25*slope<=tunnel::packet_capture_hz&&hz+2.<=4000.;
    };
    unsigned count=0;
    bool previous=usable(plan.window.open);
    for(double t=plan.window.open;t<plan.window.close;t+=4.) {
        const bool end=usable(t+4.);
        if(previous&&end&&usable(t+1.)&&usable(t+2.)&&usable(t+3.))++count;
        previous=end;
    }
    return count;
}

void replay(Score& score,const Publication& parent,const Orbit& later,int days) {
    const auto& first=parent.orbit;
    const auto residual=sonate_study::residual(first,later);
    ++score.pairs;
    score.separation.push_back(residual.separation_km);
    const double age=(later.epoch_utc()-first.epoch_utc())/day;
    if(std::abs(residual.shift_s)*7.5<=1.+2.5*age*age)++score.inside;
    score.transverse=std::max(score.transverse,residual.transverse_km);
    score.velocity=std::max(score.velocity,residual.velocity_km_s);
    // Sample one cutoff per three UTC days. Choose the station and the
    // forecast day from the parent alone, independent of the withheld TLE.
    const auto bucket=static_cast<int>(first.epoch_utc()/day)/3;
    if(bucket==score.previous_bucket)return;
    score.previous_bucket=bucket;
    const auto mission=freeze(parent);
    const auto& relay=*tunnel::relay("sonate-2");
    Settings s;
    s.live=s.wide_if=s.if_capacity=true;
    s.site=site;s.target=relay.id;
    const double begin=first.epoch_utc()+(days-.5)*day;
    for(const auto& pass:mission.forecast(relay.id,begin,5.,day).passes) {
        if(pass.peak_utc<begin||pass.peak_utc>=begin+day)continue;
        ++score.passes;
        const auto plan=schedule(s,relay,{&pass,1},begin+preparation_seconds(s,relay),5,false,nullptr,false,&mission);
        if(!plan.window.repetitions)continue;
        check(plan.sonate_required==58&&plan.partial==(plan.exchanges()<58),
              "incorrect SONATE page class or partial flag");
        check(coverage(s,mission,relay,100,true,plan.window.open,plan.window.close).fits(),
              "scheduled window failed independent preparation check");
        const unsigned good=positions(first,later,plan,s,relay);
        if(plan.partial) {
            ++score.partial;
            if(good==plan.exchanges())++score.whole_partial;
            score.partial_positions+=plan.exchanges();
            score.usable_partial_positions+=good;
            continue;
        }
        ++score.offered;
        if(good==plan.exchanges())++score.consistent;
        if(good>=plan.sonate_required)++score.enough;
        if(days==10&&score.offered==1) {
            const auto limit=coverage(s,mission,relay,100,true,plan.window.open,plan.window.close);
            std::cout<<std::fixed<<"Example epoch "<<first.epoch_utc()<<" open "<<plan.window.open
                     <<" close "<<plan.window.close<<" peak "<<pass.peak_elevation_deg
                     <<" elevation floor "<<limit.elevation_floor_deg<<" phase "<<limit.phase_s
                     <<" TX "<<limit.uplink_hz<<" RX "<<limit.downlink_hz<<" fields "<<plan.exchanges()<<" in bounds "<<good
                     <<std::defaultfloat<<'\n';
        }
    }
}

void check_envelope(const Publication& publication) {
    const auto mission=freeze(publication);
    const auto& orbit=publication.orbit;
    const auto& relay=*tunnel::relay("sonate-2");
    const double t=orbit.epoch_utc()+10*day;
    const auto bounds=mission.prediction_envelope(id,t,t).value();
    check(std::abs(bounds.phase_s-251./7.5)<1.e-6&&bounds.sphere_km==100.&&
          bounds.residual_km==6.&&std::abs(bounds.residual_km_s-.007)<1.e-10,
          "ten-day scenario lost timing, spatial or velocity allowance");
    const auto prior=tunnel::PredictionEnvelope::publication(orbit.with_disagreement(35.),10*day);
    check(prior.sphere_km==351.&&prior.displacement_km()==351.,"disagreement guard narrowed");
    auto unusual=orbit.gp();
    unusual.bstar=0.;
    const auto fallback=tunnel::PredictionEnvelope::publication(Orbit(unusual),10*day);
    check(!fallback.phase_s&&fallback.sphere_km==191.,"unsupported drag received phase credit");
    const auto before=orbit.epoch_utc()-10*day;
    check(!mission.prediction_envelope(id,before,before)->phase_s&&
          mission.prediction_envelope(id,t+4*day,t+4*day)->phase_s>60.&&
          !mission.prediction_envelope(id,t+14*day,t+14*day)->phase_s&&
          !mission.prediction_envelope(25544,t,t)->phase_s&&
          !mission.probe_prediction_valid(id,t,t+6.)&&!mission.reference_current(id,t,t+6.),
          "forecast extension leaked into other time ranges, spacecraft or probes");
    Settings s;
    s.site=site;s.live=s.wide_if=s.if_capacity=true;s.shift_ppm=0.;s.radius_miles=0;
    const auto passes=mission.forecast(relay.id,t,5.,day).passes;
    check(!passes.empty(),"absent ten-day replay pass");
    // Over-sample the interior as well as both ends, independently of
    // the production cell grid. No observer or oscillator padding here.
    for(const auto& pass:passes)for(double at:{pass.start_utc,pass.peak_utc,pass.end_utc}) {
        const auto limit=coverage(s,mission,relay,100,true,at,at);
        const auto center=orbit.at(at,site).value();
        check(limit.available&&limit.phase_s>0.,"missing directional geometry");
        for(int i=-128;i<=128;++i) {
            const auto trial=satellite::adjusted_position(orbit,at,site,{i*limit.phase_s/128.,0.,at}).value();
            const auto hz=std::abs(trial.range_rate_km_s-center.range_rate_km_s)*relay.downlink_hz/299792.458;
            check(limit.elevation_floor_deg<=trial.elevation_deg&&
                  hz<=limit.uplink_hz&&hz<=limit.downlink_hz,"phase arc under-covered");
        }
    }
}

// Archived 28 December GP, frozen even when the built-ins are refreshed.
// Near the limit a shorter page can fit where a longer one cannot.
void december_example() {
    const satellite::GeneralPerturbations gp{id,1798478776.650240,97.5603,168.1240,.00035823,
        199.5554,160.5577,15.81430933,.00041026367,.00081472,0};
    const auto mission=freeze({satellite::parse_gp_kvn(satellite::gp_kvn(gp)).at(id),Orbit(gp)});
    Settings s;
    s.live=s.wide_if=s.if_capacity=true;
    s.site=site;s.target="sonate-2";s.sweep_policy=SweepPolicy::page;
    auto offer=[&](unsigned bytes){return offer_pass(mission,s,gp.epoch_utc+10*day,bytes,false);};
    const auto compact=offer(4);
    check(compact&&compact->plan.exchanges()>=56&&!compact->plan.partial&&!offer(5),
          "late pass lost compact message or credited unavailable equations");
    check(!mission.last_observation(id)&&mission.orbit(id)->gp()==gp,"forecast renewed its own orbit");
    s.if_capacity=false;
    check(!offer(4),"overloaded IF credited with late-pass search capacity");
    s.sonate_fm=true;
    check(offer(4).has_value(),"FM lost an in-band late pass");
    s.destination=site;s.destination_radius_miles=500;
    check(!offer(4),"remote station uncertainty lost in phase search");
}

void study(const std::vector<Publication>& data,std::string_view name,bool test=false) {
    std::cout<<name<<" · age pairs median_km p90_km max_cross_km max_dv_m/s "
               "phase_inside passes complete consistent enough partial whole_partial usable_partial_positions/positions\n";
    for(int days:{3,7,10,13,14,21,30,45}) {
        Score score;
        for(const auto& parent:data) {
            const double epoch=parent.orbit.epoch_utc();
            if((epoch>=holdout)!=test)continue;
            const Orbit* later=nullptr;
            double distance=.75*day;
            for(const auto& candidate:data) {
                const double t=candidate.orbit.epoch_utc();
                if((t>=holdout)!=test)continue;
                if(const double delta=std::abs(t-(epoch+days*day));delta<=distance) {
                    distance=delta;later=&candidate.orbit;
                }
            }
            if(later)replay(score,parent,*later,days);
        }
        check(score.pairs&&score.passes,"missing offline cases");
        check(score.consistent<=score.enough&&score.enough<=score.offered,"inconsistent coverage counts");
        if(days==10) {
            check(score.consistent>0&&score.consistent<score.offered&&score.partial>0,
                  "ten-day study lost useful windows or hid stale-orbit failures");
            check(score.transverse<6.&&score.velocity<.007,"excessive phase-aligned residual");
        }
        if(days==13&&!test)check(score.consistent>0,"lost later complete opportunities");
        if(days==14)check(score.partial>score.whole_partial&&score.whole_partial>0,
                         "two-week replay did not distinguish usable and failed partial plans");
        if(days>=14)check(score.offered==0,"unexpected distant complete plan");
        if(days>=21)check(score.partial==0,"unexpected distant partial plan");
        std::ranges::sort(score.separation);
        std::cout<<days<<' '<<score.pairs<<' '<<score.separation[score.pairs/2]<<' '
                 <<score.separation[score.pairs*9/10]<<' '<<score.transverse<<' '<<score.velocity*1000
                 <<' '<<score.inside<<' '<<score.passes<<' '<<score.offered<<' '<<score.consistent<<' '<<score.enough
                 <<' '<<score.partial<<' '<<score.whole_partial<<' '<<score.usable_partial_positions
                 <<'/'<<score.partial_positions<<std::endl;
    }
}
}

int main() {
    try {
        const auto data=archive(SONATE_ARCHIVE,503);
        check_envelope(data.front());
        december_example();
        study(data,"Development");
        study(data,"September–December",true);
        study(archive(SONATE_WINTER,303),"Winter control");
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
