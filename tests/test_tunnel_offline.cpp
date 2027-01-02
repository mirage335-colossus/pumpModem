// Chronological, observation-free packet relay publication replay.
// See the ISS and SONATE-2 aging studies in _ref/satellite/Astra-6.3/.
#include "gui/tunnel/coverage.hpp"
#include "datapump/tunnel/symbols.hpp"
#include "datapump/virtual_radio/station.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/region.hpp"
#include "orbit_residual.hpp"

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

std::vector<Publication> iss_archive() {
    std::ifstream file(TUNNEL_ARCHIVE);
    std::vector<Publication> data;
    for(std::string a,b;std::getline(file,a);) {
        check(bool(std::getline(file,b)),"truncated forecast archive");
        if(!a.starts_with("1 25544"))continue;
        Orbit o(a,b);
        check(o.norad()==25544&&(data.empty()||o.epoch_utc()>data.back().orbit.epoch_utc()),
              "wrong object or out of order ISS epoch");
        data.push_back({{a,b},o});
    }
    check(data.size()==77,"incomplete ISS archive");
    return data;
}

// The built-in GP may be years newer. Stage just the frozen publication
// through the same local import boundary as the Predictions editor.
tunnel::Mission freeze(const Publication& parent) {
    auto exchange=std::make_shared<satellite::ObservationExchange>();
    satellite::Predictions selected;
    const auto norad=parent.orbit.norad();
    selected.elements.emplace(norad,parent.tle);
    exchange->publish_imports(selected,{});
    tunnel::Mission mission;
    mission.station(site);
    mission.radius_miles(5);
    mission.exchange(exchange);
    mission.reload("absent-tunnel-replay-directory",parent.orbit.epoch_utc());
    check(mission.orbit(norad)->gp()==parent.orbit.gp(),"failed to freeze historical parent");
    return mission;
}

struct Score {
    unsigned pairs=0,inside=0,passes=0,offered=0,consistent=0,enough=0,partial=0;
    unsigned screened=0,screened_enough=0;
    unsigned whole_partial=0,partial_positions=0,usable_partial_positions=0;
    int previous_bucket=-1;
    double transverse=0.,velocity=0.;
    std::vector<double> separation;
};

// Audit every second and both ends of the entire offered interval using
// the later publication. Include site, oscillator and dial hold allowances.
// No simulated fades, demodulation, verifier or inference of delivery.
bool usable_at(double utc,const Orbit& first,const Orbit& later,const Schedule& plan,
            const Settings& settings,const tunnel::Relay& relay) {
    const double scale=relay.uplink_hz/299792.458;
    const double radius=settings.radius_miles*1.609344*1.007;
    const auto p=first.at(utc,site),q=later.at(utc,site);
    if(!p||!q||q->range_km<=radius)return false;
    const double angle=std::asin(radius/q->range_km)+radius/6334.;
    if(q->elevation_deg-angle*180./std::numbers::pi<5.)return false;
    const double slope=(q->fixed_speed_km_s*q->fixed_speed_km_s/(q->range_km-radius)+.012)*scale;
    const auto rate=std::abs(q->range_rate_km_s-p->range_rate_km_s)+satellite::sight_rate_error_km_s(*q,radius);
    const double hz=rate*scale+relay.uplink_hz*settings.shift_ppm*1.e-6;
    if(hz+1.+1.25*slope>tunnel::packet_capture_hz)return false;
    if(plan.sonate_required)return hz+2.<=4000.;
    return tunnel::sideband_reception(plan.divider)?hz+2.<=450.:
        hz+50.+.25*slope<=tunnel::packet_capture_hz;
}

unsigned positions(const Orbit& first,const Orbit& later,const Schedule& plan,
            const Settings& settings,const tunnel::Relay& relay) {
    const auto usable=[&](double utc) {
        return usable_at(utc,first,later,plan,settings,relay);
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
    const auto residual=orbit_study::residual(first,later);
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
    // Preserve this study's deliberate partial-window comparison. The
    // operating Auto choice now requires a complete one-pass source.
    s.sweep_policy=SweepPolicy::pass_budget;s.pass_percent=100;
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
        if(const auto station=virtual_radio::endpoint()) {
            // Give the scheduler the parent only. Audit its chosen window
            // against the independently withheld later publication.
            auto practice=s;
            practice.virtual_station=station;
            practice.sweep_policy=SweepPolicy::automatic;
            practice.pass_percent=0;
            auto offer=schedule(practice,relay,{&pass,1},begin+preparation_seconds(practice,relay),
                                5,false,nullptr,false,&mission);
            if(offer.window.repetitions) {
                check(offer.practice_positions&&*offer.practice_positions>=offer.sonate_required+4,
                      "practice approval omitted the whole-page check");
                ++score.screened;
                if(positions(first,later,offer,practice,relay)>=offer.sonate_required)++score.screened_enough;
            }
        }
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
          !mission.probe_prediction_valid(id,t,t+6.)&&!mission.reference_current(id,t,t+6.),
          "forecast extension leaked into other time ranges or probes");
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

void iss_limits(const Publication& parent) {
    const auto mission=freeze(parent);
    const auto& orbit=parent.orbit;
    constexpr int iss=25544;
    const auto at=orbit.epoch_utc()+14*day;
    const auto model=mission.prediction_envelope(iss,at,at).value();
    check(model.sphere_km==100.&&std::abs(model.phase_s-491./7.5)<1.e-6&&
          model.residual_km==8.&&std::abs(model.residual_km_s-.009)<1.e-9&&
          !mission.reference_current(iss,at,at+5.)&&!mission.probe_prediction_valid(iss,at,at+5.),
          "ISS directional planning changed the maintenance or probe lifetime");
    const auto estimate=[](const Orbit& o,double days) {
        return tunnel::PredictionEnvelope::publication(o,days*day);
    };
    const auto old=estimate(orbit,24);
    const auto prior=estimate(orbit.with_disagreement(50.),14);
    check(!estimate(orbit,9).phase_s&&!estimate(orbit,-14).phase_s&&
          estimate(orbit,23).phase_s>170.&&!old.phase_s&&old.sphere_km==1441.&&
          prior.sphere_km==701.&&prior.displacement_km()==701.,
          "ISS prediction lost age, search or publication disagreement guard");
    auto gp=orbit.gp();
    gp.bstar=-.00002;gp.half_ndot=-.00001;
    check(estimate(Orbit(gp),14).phase_s>0.,"signed ISS drag excluded");
    const auto outside=[&](satellite::GeneralPerturbations changed) {
        const auto b=estimate(Orbit(changed),14);
        check(!b.phase_s&&b.sphere_km==197.,"unqualified orbit given ISS phase credit");
    };
    auto changed=gp;changed.bstar=-.005;outside(changed);
    changed=gp;changed.half_ndot=.001;outside(changed);
    changed=gp;changed.inclination_deg=52.;outside(changed);
    changed=gp;changed.revs_per_day=15.4;outside(changed);
    changed=gp;changed.eccentricity=.002;outside(changed);
    changed=gp;changed.norad=101101;
    check(!estimate(Orbit(changed),14).phase_s,"non-packet spacecraft received ISS phase credit");
    const auto local=Orbit::from_observed_elements(iss,orbit.epoch_utc(),orbit.mean_elements(),.0001);
    check(!estimate(local,14).phase_s,"local orbit treated as a publication");

    Settings s;
    s.live=s.wide_if=s.if_capacity=true;
    s.site=site;s.divider=1;s.sweep_policy=SweepPolicy::page;
    const double start=at-.5*day;
    check(!s.schedules("iss-vhf")&&!s.schedules("iss-uhf"),"ISS enabled by default");
    s.auto_relays={"iss-vhf"};
    const auto offer=offer_pass(mission,s,start,5,false);
    check(offer&&offer->relay_id=="iss-vhf"&&!offer->plan.partial&&
          offer->orbit.gp()==orbit.gp()&&!offer->correction,
          "opted-in ISS page lost published prediction or complete window");
    s.destination=site;s.destination_radius_miles=500;
    check(!offer_pass(mission,s,start,5,false),"ISS ignored destination uncertainty");
    s.destination.reset();s.shift_ppm=12.;
    check(!offer_pass(mission,s,start,5,false),"ISS ignored excessive oscillator error");
}

// Score the actual first approved train, not the whole visible pass.
// A match at the later epoch alone need not protect a fast overhead arc.
void iss_study(const std::vector<Publication>& data) {
    constexpr double split=1672531200.; // 2023-01-01
    for(int days:{7,14,21,28}) {
        std::vector<double> raw,shifts;
        double worst_aligned=0.;
        for(bool recent:{false,true}) {
            struct Counts { unsigned offers=0,consistent=0; };
            Counts counts[4]{};
            unsigned pairs=0,inside=0,zero_gain_uhf_fm=0;
            double cross=0.,speed=0.;
            for(const auto& parent:data) {
                const auto& first=parent.orbit;
                const double epoch=first.epoch_utc();
                if((epoch>=split)!=recent)continue;
                const auto it=std::ranges::find_if(data,[&](const Publication& p) {
                    return std::abs(p.orbit.epoch_utc()-epoch-days*day)<=.75*day;
                });
                if(it==data.end())continue;
                const auto& later=it->orbit;
                ++pairs;
                const auto delta=orbit_study::residual(first,later);
                raw.push_back(delta.separation_km);
                shifts.push_back(std::abs(delta.shift_s));
                if(shifts.back()<=tunnel::packet_phase_limit_s)
                    worst_aligned=std::max(worst_aligned,delta.transverse_km);
                const auto model=tunnel::PredictionEnvelope::publication(first,later.epoch_utc()-epoch);
                if(model.phase_s>0.&&std::abs(delta.shift_s)<=model.phase_s) {
                    ++inside;
                    cross=std::max(cross,delta.transverse_km);
                    speed=std::max(speed,delta.velocity_km_s);
                    check(delta.transverse_km<=model.residual_km&&delta.velocity_km_s<=model.residual_km_s,
                          "ISS phase-aligned residual outside the modeled arc");
                }
                const auto mission=freeze(parent);
                const double begin=epoch+(days-.5)*day;
                unsigned index=0;
                for(const auto name:{"iss-vhf","iss-uhf"})for(unsigned divider:{0u,1u}) {
                    auto& score=counts[index++];
                    const auto& relay=*tunnel::relay(name);
                    Settings s;
                    s.live=s.wide_if=s.if_capacity=true;
                    s.site=site;s.target=name;s.sweep_policy=SweepPolicy::page;s.divider=divider;
                    // Preserve this historical reference sweep's original 6 dB
                    // acceptance margin after the production default changed.
                    s.downlink.margin_db=6.;
                    // The historical timing study assumed sufficient RF.
                    // Keep that comparison with a tracked 12 dBi station
                    // while also exercising the 0 dBi UHF FM-D case.
                    auto ordinary=s;
                    ordinary.downlink.antenna_gain_db=0.;
                    const bool uhf_fm=relay.id=="iss-uhf"&&divider==1;
                    if(uhf_fm&&days<=14&&offer_pass(mission,ordinary,begin,5,false))
                        ++zero_gain_uhf_fm;
                    s.downlink.antenna_gain_db=12.;
                    const auto offer=offer_pass(mission,s,begin,5,false);
                    if(!offer)continue;
                    const auto& plan=offer->plan;
                    const double start=plan.window.open,end=offer->end();
                    const auto bound=coverage(s,mission,relay,plan.divider,false,start,end);
                    check(offer->relay_id==name&&plan.train.page&&!plan.sonate_required&&!plan.partial&&
                          plan.exchanges()>0&&plan.rf&&plan.rf->fits()&&
                          bound.fits()&&bound.receiver_hz==(divider?1500.:450.),
                          "unexpected ISS packet mode, duration or radio limit");
                    if(days==14&&uhf_fm) {
                        // On this exact train the uplink has room at 0 dBi.
                        // It is the regenerated reply that loses the page.
                        const auto weak=broadcast_budget(ordinary,mission,relay,plan,5);
                        check(weak.required==1&&!weak.viable&&weak.uplink_margin_db>0&&
                              weak.downlink_margin_db<0&&plan.rf->downlink_margin_db>0&&
                              std::abs(plan.rf->downlink_margin_db-weak.downlink_margin_db-12.)<1.e-6,
                              "ISS UHF replay failed to isolate the reply budget");
                    }
                    ++score.offers;
                    bool good=true;
                    for(double t=start;;t=std::min(t+1.,end)) {
                        if(!usable_at(t,first,later,plan,s,relay)) {good=false;break;}
                        if(t>=end)break;
                    }
                    if(good)++score.consistent;
                    if(days==14&&good&&score.consistent==1)
                        std::cout<<std::fixed<<name<<" divider "<<plan.divider<<" epoch "<<epoch<<" open "<<start
                                 <<" close "<<end<<" floor "<<bound.elevation_floor_deg<<" phase "<<bound.phase_s
                                 <<" TX "<<bound.uplink_hz<<" RX "<<bound.downlink_hz<<" frames "<<plan.exchanges()
                                 <<" shift "<<delta.shift_s<<std::defaultfloat<<'\n';
                }
                check(!mission.last_observation(25544)&&mission.orbit(25544)->gp()==first.gp(),
                      "ISS forecast changed its parent or created an observation");
            }
            std::cout<<"ISS "<<(recent?"2023-24":"2020")<<" age "<<days<<" pairs "<<pairs
                     <<" inside "<<inside<<" max cross km "<<cross<<" speed m/s "<<speed*1000
                     <<" 12 dBi consistent/offered VHF Auto, FM, UHF Auto, FM";
            for(auto score:counts)std::cout<<' '<<score.consistent<<'/'<<score.offers;
            if(days<=14)std::cout<<" 0 dBi UHF FM offers "<<zero_gain_uhf_fm;
            std::cout<<std::endl;
            check(pairs>0,"ISS replay missing archive coverage");
            if(days==7)check(zero_gain_uhf_fm>0&&zero_gain_uhf_fm<counts[3].offers,
                             "ISS UHF RF screening lost useful windows or admitted every weak one");
            if(days==14) {
                check(!zero_gain_uhf_fm,"ISS admitted a low-elevation UHF page without reply margin");
                check(inside>0&&inside<pairs,"missing ISS timing misses or in-range controls");
                for(unsigned band:{1u,3u})
                    check(counts[band].consistent>0&&counts[band].consistent<counts[band].offers,
                          "ISS FM replay lost later opportunities or hid stale-orbit failures");
                check(!counts[0].offers&&!counts[2].offers,"narrow ISS page inherited wide IF field reach");
            }
            if(days>=21)for(auto score:counts)check(!score.offers,"excessively stale ISS page admitted");
        }
        std::ranges::sort(raw);
        std::ranges::sort(shifts);
        const auto median=(raw.size()-1)/2,p90=(raw.size()-1)*9/10;
        std::cout<<"ISS combined age "<<days<<" pairs "<<raw.size()
                 <<" separation median/p90 km "<<raw[median]<<'/'<<raw[p90]
                 <<" phase median/p90 s "<<shifts[median]<<'/'<<shifts[p90]
                 <<" worst aligned km in search "<<worst_aligned<<std::endl;
        if(days==28)check(worst_aligned>100.,"lost large transverse miss within the phase search");
    }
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
        if(virtual_radio::endpoint()&&days<=10) {
            std::cout<<"Virtual Auto age "<<days<<" d, enough later positions "
                     <<score.screened_enough<<'/'<<score.screened<<" vs "
                     <<score.enough<<'/'<<score.offered<<std::endl;
            if(days==3)check(score.screened_enough>0,"no useful aged practice opportunities retained");
            if(days==10)check(score.offered>score.enough&&score.screened==score.screened_enough,
                              "adverse aged-orbit opportunities passed the virtual screen");
        }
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
        const auto iss=iss_archive();
        iss_limits(iss.front());
        iss_study(iss);
        const auto data=archive(SONATE_ARCHIVE,503);
        check_envelope(data.front());
        december_example();
        study(data,"Development");
        if(virtual_radio::supported())virtual_radio::start_host(holdout);
        study(data,"September–December",true);
        virtual_radio::stop();
        study(archive(SONATE_WINTER,303),"Winter control");
        return 0;
    } catch(const std::exception& e) {
        virtual_radio::stop();
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
