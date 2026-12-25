#include "datapump/satellite/relay_tracking.hpp"
#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/passive.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace datapump::satellite;
namespace {
constexpr double c=299792.458;
void check(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}

std::vector<double> peaks(const Orbit& orbit,Site site,unsigned count) {
    std::vector<double> result;
    double start=orbit.epoch_utc()+30*86400.;
    while(result.size()<count) {
        const auto visible=predict_passes(orbit,site,start,86400.);
        for(const auto& pass:visible)
            if(pass.peak_elevation_deg>=25&&
               (result.empty()||pass.peak_utc-result.back()>18*3600.))result.push_back(pass.peak_utc);
        start+=86400.;
        check(start-orbit.epoch_utc()<30*86400.+60*86400.,"did not find enough test passes");
    }
    return result;
}

void pass(RelayTracking& track,const Orbit& orbit,const Mode& mode,Site site,
          double peak,double shift,unsigned caller_base,bool one_sender=false,bool wrong=false) {
    for(int k=0;k<12;++k) {
        const double t=peak-90.+20*k;
        const Detection::Kind kind=k%2?Detection::ft4:Detection::ft8;
        const double half=RelayTracking::half_interval(kind);
        const auto slope=[&](double phase) {
            const Adjustment a{phase,0,t};
            const auto left=adjusted_position(orbit,t-half,site,a);
            const auto right=adjusted_position(orbit,t+half,site,a);
            check(left&&right,"synthetic phase propagation failed");
            return -mode.downlink_hz*(right->range_rate_km_s-left->range_rate_km_s)/(2*half*c);
        };
        const auto l=orbit.at(t-half,site),r=orbit.at(t+half,site),mid=orbit.at(t,site);
        check(l&&r&&mid,"synthetic receive pass disappeared");
        const double dial=-mode.downlink_hz*(r->range_rate_km_s-l->range_rate_km_s)/(2*half*c);
            const double expected=slope(wrong?shift+8:shift);
        Detection d{kind,t,1000.+k,0,site};
        const auto caller=one_sender?caller_base:caller_base+unsigned(k%3);
        d.track=FrequencyTrack{expected-dial+0.002*std::sin(t),.04,20.,2*half,caller};
        const Adjustment actual{shift,0,t};
        const auto relayed=adjusted_position(orbit,t,site,actual);
        check(bool(relayed),"synthetic relay carrier propagation failed");
        const double rf=mode.downlink_hz*(1-relayed->range_rate_km_s/c)+10.*(caller%7);
        track.observe(orbit,site,mode,5,d,dial,rf);
    }
    track.advance(peak+2400.);
}

// Inject only complete FT4 detections which fit the actual single-radio
// schedule. The survey has to find callers between telemetry and passband
// visits. It gets neither a beacon nor the transmitter's nominal tone.
void survey_without_beacon() {
    constexpr std::size_t index=1; // JO-97, with its optional telemetry silent.
    const auto& mode=catalog()[index];
    const Site site{30.5129,-97.8187,0};
    Predictions data;
    data.site=site;
    data.bind_receiver(45);
    data.elements=builtin_elements();
    const Orbit parent(data.elements.at(mode.norad));
    const std::map<int,Orbit> orbits{{mode.norad,parent}};
    const auto times=peaks(parent,site,9);
    PassiveSurvey survey;
    constexpr double shift=89.9,slot=7.5,clock=2.25;
    // One FT4 transmission at most per slot, three alternating callers
    // per pass and a receiver clock that runs 2.25 seconds behind UTC.
    unsigned traffic=0,received=0;
    bool telemetry=false,passband=false;
    for(unsigned i=0;i<8;++i) {
        const auto peak=times[i];
        double dial=0,held_since=0;
        for(double now=slot*std::floor((peak-360.)/slot);now<peak+360.;now+=.5) {
            const auto w=survey.step(data,orbits,site,std::array{index},now-clock,5.,45,clock);
            check(!w||(w->plan.receive_only&&!w->plan.tx_dial_hz&&!w->plan.tx_power_watts),
                  "passive FT survey enabled transmit");
            if(!w) {dial=0;continue;}
            telemetry|=w->source==PassiveSource::telemetry;
            passband|=w->source==PassiveSource::passband;
            if(w->plan.rx_dial_hz!=dial) {
                dial=w->plan.rx_dial_hz;
                held_since=now;
            }
            if(std::fmod(now,slot)!=6.)continue;
            const auto seq=static_cast<unsigned>(now/slot);
            if(seq%5==0)continue; // intermittent traffic
            const unsigned caller=seq%3;
            const double t=now-3.,tone=145857000.+180.*caller;
            const auto truth=[&](double dt) {
                return adjusted_position(parent,t+dt,site,{shift,0,t});
            };
            const auto mid=truth(0),left=truth(-2.),right=truth(2.),start=truth(-3.),finish=truth(3.);
            check(mid&&left&&right&&start&&finish,"FT survey truth propagation failed");
            if(std::min(start->elevation_deg,finish->elevation_deg)<5.)continue;
            ++traffic;
            // A held physical USB dial must pass the whole modulation
            // after settling. Disallow slots straddling a radio retune.
            const auto audio=[&](const Position& p){return tone*(1-p.range_rate_km_s/c)-dial;};
            if(now-held_since<6.||audio(*finish)<400.||audio(*start)>2515.)continue;
            const double measured=(audio(*right)-audio(*left))/4.+.02*std::sin(t);
            Detection d{Detection::ft4,t-clock,audio(*mid),0,Site{30.5,-97.,0}};
            d.track=FrequencyTrack{measured-w->slope_hz_s,.04,20.,4.,100+3*i+caller};
            survey.observe({index,dial,d,w->slope_hz_s},now-clock);
            ++received;
        }
        const auto end=peak+3000.;
        survey.step(data,orbits,site,std::array{index},end-clock,5.,45,clock);
        const auto fit=survey.receive_fit(mode.norad,end);
        if(i+1<RelayTracking::required_passes)
            check(!fit,"relay traffic was promoted before the validation passes");
    }
    check(telemetry&&passband&&received>0&&received<traffic,"fixture did not exercise competing survey visits");
    const auto t=times[8];
    const auto [orbit,fit]=survey.reception(data,parent,t);
    check(orbit.same_propagator(parent)&&std::abs(fit.shift_seconds-shift)<=.5,
          "scheduled FT4 alone did not correct a stale receive forecast");
    const auto raw=parent.at(t,site);
    const auto corrected=adjusted_position(orbit,t,site,fit);
    const auto actual=adjusted_position(parent,t,site,{shift,0,t});
    check(raw&&corrected&&actual,"held-out pass propagation failed");
    const auto error=[&](const Position& p) {
        return mode.downlink_hz*std::abs(p.range_rate_km_s-actual->range_rate_km_s)/c;
    };
    check(error(*raw)>100.&&error(*corrected)<10.,"FT4 survey failed to improve later Doppler");
    std::cout<<"Silent beacon · JO-97 · FT4 slots captured "<<received<<'/'<<traffic
             <<" · later Doppler error "<<error(*raw)<<" -> "<<error(*corrected)<<" Hz\n";
    check(data.adjustments.empty()&&data.observations.empty()&&!survey.take_changed()&&
          !survey.receive_orbit(mode.norad,t)&&survey.take_receive_change(),
          "FT-only forecast must change listening only");
}

void wide_and_renew() {
    const auto& mode=catalog()[1];
    const auto elements=builtin_elements();
    const auto& element=elements.at(mode.norad);
    const Orbit orbit(element.line1,element.line2);
    const Site site{30.5129,-97.8187,0};
    const auto times=peaks(orbit,site,16);
    RelayTracking narrow;
    for(unsigned i=0;i<5;++i)pass(narrow,orbit,mode,site,times[i],30.,100+i);
    check(!narrow.correction(times[5]),"ordinary listener exceeded its 12 s phase scope");

    RelayTracking maintenance;
    maintenance.maintenance(true);
    check(maintenance.maintenance(),"maintenance setting was not retained");
    for(unsigned i=0;i<5;++i)pass(maintenance,orbit,mode,site,times[i],30.,200+i);
    const auto initial=maintenance.correction(times[4]+2500);
    check(initial&&std::abs(initial->shift_seconds-30.)<=.25,
          "wide acquisition did not recover a phase outside the ordinary listen window");
    const double first_validation=initial->reference_utc;

    // The onboard beacon is treated as absent. Independent callers on later
    // passes validate and slowly re-center the receive-only trajectory for
    // more than a week. The accumulated phase movement crosses the original
    // narrow-listener range without any single jump exceeding the local bound.
    for(unsigned i=5;i<15;++i) {
        const double phase=30.+1.5*(i-4);
        pass(maintenance,orbit,mode,site,times[i],phase,300+i);
        const auto renewed=maintenance.correction(times[i]+2450);
        check(renewed&&std::abs(renewed->shift_seconds-phase)<=.25,
              "independent later relay pass failed to renew the receive correction");
    }
    const auto renewed=maintenance.correction(times[14]+2500);
    check(renewed&&std::abs(renewed->shift_seconds-45.)<=.25&&
          renewed->reference_utc>first_validation+RelayTracking::maintenance_lifetime,
          "rolling relay validation did not sustain the receive correction");
    maintenance.advance(renewed->reference_utc+RelayTracking::maintenance_lifetime);
    check(!maintenance.correction(renewed->reference_utc+RelayTracking::maintenance_lifetime),
          "unobserved relay correction exceeded its maintenance lifetime");
}

void reject_weak_evidence() {
    const auto& mode=catalog()[1];
    const auto elements=builtin_elements();
    const auto& element=elements.at(mode.norad);
    const Orbit orbit(element.line1,element.line2);
    const Site site{30.5129,-97.8187,0};
    const auto times=peaks(orbit,site,6);
    RelayTracking same_sender;
    same_sender.maintenance(true);
    for(unsigned i=0;i<5;++i)pass(same_sender,orbit,mode,site,times[i],35.,44,true);
    check(!same_sender.correction(times[5]),"same caller across passes renewed a relay correction");

    RelayTracking adverse;
    adverse.maintenance(true);
    for(unsigned i=0;i<4;++i)pass(adverse,orbit,mode,site,times[i],35.,500+i);
    pass(adverse,orbit,mode,site,times[4],35.,504,false,true);
    check(!adverse.correction(times[5]),"a changed held-out trajectory passed validation");

    RelayTracking ambiguous;
    ambiguous.maintenance(true);
    for(unsigned i=0;i<5;++i)pass(ambiguous,orbit,mode,site,times[i],35.,600+i);
    const auto accepted=ambiguous.correction(times[4]+2500);
    check(accepted&&std::abs(accepted->shift_seconds-35.)<=.25,
          "could not establish maintenance correction for ambiguous-pass check");
    // A single caller cannot independently validate a new phase. Retain the
    // old correction without moving or renewing it, then expire it at its
    // original horizon if no diverse relay evidence returns.
    pass(ambiguous,orbit,mode,site,times[5],43.,700,true);
    const auto unchanged=ambiguous.correction(times[5]+2450);
    check(unchanged&&std::abs(unchanged->shift_seconds-accepted->shift_seconds)<=.25&&
          unchanged->reference_utc==accepted->reference_utc,
          "ambiguous caller evidence moved or renewed the correction");
    const double expires=accepted->reference_utc+RelayTracking::maintenance_lifetime;
    ambiguous.advance(expires);
    check(!ambiguous.correction(expires),"ambiguous evidence extended the maintenance lifetime");
}
}
int main() try {
    wide_and_renew();
    survey_without_beacon();
    reject_weak_evidence();
    std::cout<<"Satellite relay maintenance checks passed\n";
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
