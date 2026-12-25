#include "datapump/satellite/relay_tracking.hpp"
#include "datapump/satellite/passes.hpp"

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
    reject_weak_evidence();
    std::cout<<"Satellite relay maintenance checks passed\n";
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
