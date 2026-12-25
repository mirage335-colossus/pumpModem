#include "datapump/satellite/passive.hpp"
#include "datapump/satellite/downlink.hpp"
#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/illumination.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace datapump::satellite;
namespace {
constexpr double day=86400., light=299792.458;
void check(bool x,const char* why){if(!x)throw std::runtime_error(why);}
struct Station {
    Predictions data;
    std::map<int,Orbit> orbits;
    PassiveSurvey scan;
    Site site{30.5,-97.8,275};
    Station() {
        data.site=site;
        data.elements=builtin_elements();
        data.bind_receiver(45);
        for(auto& [id,el]:data.elements)orbits.emplace(id,Orbit(el));
    }
    auto step(double t,std::span<const std::size_t> allow,double correction=0.) {
        auto w=scan.step(data,orbits,site,allow,t,5.,45,correction);
        if(w)check(w->plan.receive_only&&!w->plan.tx_dial_hz&&!w->plan.tx_power_watts&&
                   w->plan.profile==RigProfile::data&&w->plan.wide_rx,"maintenance configured a transmit path");
        return w;
    }
};
void survey() {
    for(std::size_t i=0;i<catalog().size();++i) {
        Station s;
        const auto& m=catalog()[i];
        const auto& orbit=s.orbits.at(m.norad);
        const double start=orbit.epoch_utc()+100.;
        const auto p=orbit.at(start,s.site).value();
        s.data.site=s.site={p.latitude_deg,p.longitude_deg,0};
        std::set<double> refs;
        std::set<PassiveSource> types;
        for(double t=start;t<start+600;t+=5.) {
            const auto w=s.step(t,std::array{i});
            if(!w)continue;
            check(!m.geostationary()&&w->index==i,"wrong object");
            refs.insert(w->reference_hz);types.insert(w->source);
            if(w->source==PassiveSource::telemetry)check(w->probe==CenterProbe::bpsk,"no BPSK measurement");
            if(m.fm_only)check(w->probe==CenterProbe::fm,"no FM measurement");
        }
        if(m.geostationary()) {check(refs.empty(),"automatic GEO survey");continue;}
        if(m.norad==7530&&sunlight_fraction(p,start)==0)continue;
        if(m.beacon_hz)check(refs.contains(m.beacon_hz),"primary skipped");
        if(m.auxiliary_beacon_hz)check(refs.contains(m.auxiliary_beacon_hz),"auxiliary skipped");
        if(m.norad==27607)check(refs.contains(m.downlink_hz+5000),"FM alternate skipped");
        if(!m.receive_only())check(types.contains(PassiveSource::ft)&&types.contains(PassiveSource::passband),
                                  "traffic starved when beacon silent");
        check(s.data.adjustments.empty()&&s.data.observations.empty(),"silence generated orbital evidence");
    }
}
std::size_t index_of(int norad) {
    const auto modes=catalog();
    const auto it=std::ranges::find(modes,norad,&Mode::norad);
    check(it!=modes.end(),"missing test satellite");
    return static_cast<std::size_t>(it-modes.begin());
}
void overlap() {
    Station s;
    // Give the two receivers' targets almost identical high-elevation
    // geometry so the regression does not depend on a particular TLE date.
    const std::array allowed{index_of(44909),index_of(24278)};
    const double t=s.orbits.at(44909).epoch_utc();
    for(int id:{44909,24278}) {
        auto orbit=Orbit::from_mean_elements(id,t,82.,180.,.002,70.,id==44909?290.:292.,12.8);
        s.data.elements[id]=orbit.tle(id);
        s.orbits.insert_or_assign(id,Orbit(s.data.elements.at(id)));
    }
    auto center=s.orbits.at(44909).at(t+150.,s.site).value();
    s.data.site=s.site={center.latitude_deg,center.longitude_deg,0};
    std::set<std::size_t> seen;
    std::set<std::pair<std::size_t,PassiveSource>> visits;
    for(int elapsed=0;elapsed<=300;++elapsed) {
        auto window=s.step(t+elapsed,allowed);
        check(window&&!window->blind&&window->position.elevation_deg>=5.,"missed visible overlap");
        seen.insert(window->index);
        visits.emplace(window->index,window->source);
        if(elapsed==90)check(seen.size()==2,"a quiet LEO monopolized the overlapping pass");
    }
    for(auto i:allowed)check(visits.contains({i,PassiveSource::cw})&&visits.contains({i,PassiveSource::ft}),
                              "overlapping targets did not each get beacon and FT opportunities");
}
void crowded_blind_sweep() {
    Station s;
    std::vector<std::size_t> allowed;
    const double epoch=s.orbits.at(44909).epoch_utc(),t=epoch+90*day;
    // All LEOs are on the far side of the Earth with stale elements. One
    // turn through the sources takes longer than the old nine-minute cap.
    for(std::size_t i=0;i<catalog().size();++i) {
        const auto& mode=catalog()[i];
        if(mode.geostationary())continue;
        allowed.push_back(i);
        const int id=mode.norad;
        const auto orbit=Orbit::from_mean_elements(id,epoch,82.,180.,.002,70.,290.,14.2);
        s.data.elements[id]=orbit.tle(id);
        s.orbits.insert_or_assign(id,Orbit(s.data.elements.at(id)));
    }
    const auto p=s.orbits.at(44909).at(t+1000.,s.site).value();
    s.data.site=s.site={-p.latitude_deg,std::remainder(p.longitude_deg+180.,360.),0};
    std::set<std::pair<std::size_t,PassiveSource>> revisited;
    for(int dt=0;dt<2100;dt+=2) {
        const auto w=s.step(t+dt,allowed);
        check(w&&w->blind,"crowded blind fixture lost its geometry");
        if(dt>=950)revisited.emplace(w->index,w->source);
    }
    for(auto i:allowed) {
        const auto& mode=catalog()[i];
        if(!mode.receive_only())check(revisited.contains({i,PassiveSource::passband})&&
            revisited.contains({i,PassiveSource::ft}),"overdue FT or passband window starved");
        else check(std::ranges::any_of(revisited,[&](auto v){return v.first==i;}),
                   "receive-only satellite starved");
    }
}
void full_band() {
    Station s;
    const std::array allowed{index_of(44909)};
    const auto& mode=catalog()[allowed[0]];
    const auto& orbit=s.orbits.at(mode.norad);
    const auto band=blind_downlink(mode,500.);
    std::set<double> centers;
    // One complete stale-orbit sweep, interrupted by predicted passes.
    const auto start=orbit.epoch_utc()+90*day;
    for(double utc=start;utc<start+6*3600.;utc+=35.) {
        const auto w=s.step(utc,allowed);
        if(w&&w->blind&&w->source==PassiveSource::passband)
            centers.insert(w->plan.rx_dial_hz+1550.);
    }
    check(!centers.empty()&&*centers.begin()<=band.low+1.&&*centers.rbegin()>=band.high-1.,
          "absolute passband sweep omitted a shifted edge");
    for(auto it=std::next(centers.begin());it!=centers.end();++it)
        check(*it-*std::prev(it)<=1801.,"gap in overlapping absolute receiver windows");
}
void preempt_blind() {
    Station s;
    s.data.radius_miles=0;
    const auto& orbit=s.orbits.at(44909);
    const auto passes=predict_passes(orbit,s.site,orbit.epoch_utc()+60*day,2*day);
    const auto pass=std::ranges::find_if(passes,[](const Pass& p){return p.peak_elevation_deg>20.;});
    check(pass!=passes.end(),"missing rising test pass");
    const std::array allowed{index_of(44909)};
    auto w=s.step(pass->start_utc-10.,allowed);
    check(w&&w->blind,"blind preemption fixture did not start out of view");
    for(int dt=-9;dt<=8;++dt)w=s.step(pass->start_utc+dt,allowed);
    check(w&&!w->blind&&w->position.elevation_deg>=5.,"blind dwell blocked a rising satellite");
}
void eligibility() {
    std::vector<BeaconSample> reference;
    for(bool removed:{false,true})for(double correction:{0.,-4.,4.}) {
        Station s;
        const auto& orbit=s.orbits.at(44909);
        const double t=orbit.epoch_utc()+100.;
        const auto p=orbit.at(t,s.site).value();
        s.data.site=s.site={p.latitude_deg,p.longitude_deg,0};
        const std::array allowed{index_of(44909)};
        const auto w=s.step(t-correction,allowed,correction);
        check(w&&w->source==PassiveSource::cw,"missing eligibility-test beacon");
        check(std::abs(w->position.range_rate_km_s-orbit.at(t,s.site)->range_rate_km_s)<1e-6,
              "passive geometry used the host timestamp");
        // The same coherent arc is queued in both cases. In one case the
        // operator disables the source before the next control tick.
        for(int dt=1;dt<=8;++dt) {
            const auto pos=orbit.at(t+dt,s.site).value();
            const double rf=w->reference_hz*(1.-pos.range_rate_km_s/light)-2600.;
            const double audio=rf-w->plan.rx_dial_hz;
            check(audio>180.&&audio<3150.,"eligibility test arc outside physical filter");
            const double host=t+dt-correction;
            s.scan.observe({w->index,w->plan.rx_dial_hz,{Detection::power,host,audio,35.}},host);
        }
        if(removed)check(!s.step(t+9.-correction,{},correction),"removed target remained active");
        s.step(t+10.-correction,allowed,correction);
        check(s.data.observations.contains(44909)!=removed,
              "pre-removal observations reused or eligible control lost");
        if(!removed) {
            const auto& arc=s.data.observations.at(44909);
            if(!correction)reference=arc;
            check(!arc.empty()&&reference==arc,"clock error leaked into the stored beacon arc");
            if(correction) {
                s.step(t+11.-correction,allowed);
                check(!s.data.observations.contains(44909),"lost phase left incompatible beacon dates");
            }
        }
    }
}
void clock_transition() {
    constexpr int id=44909;
    constexpr double start=1800000000.;
    const auto elements=Orbit::from_mean_elements(id,start,97.7,152.,.0037,75.,260.,14.8).tle(id);
    const std::array allowed{index_of(id)};
    const Adjustment truth{3.,0,start};
    for(double correction:{-2.5,2.5}) {
        Station s;
        s.data.elements[id]=elements;
        s.orbits.insert_or_assign(id,Orbit(elements));
        const auto& orbit=s.orbits.at(id);
        auto passes=predict_passes(orbit,s.site,start,7*day);
        std::erase_if(passes,[](const Pass& p){return p.peak_elevation_deg<18.;});
        check(passes.size()>=8,"missing clock transition passes");
        // Learn two arcs on a biased host, acquire FT phase, then get
        // five fresh passes without feeding the eighth to the fitter.
        for(int i=0;i<7;++i) {
            const auto& arc=passes[i];
            for(double t=arc.start_utc+4.;t<arc.end_utc-4.;t+=1.) {
                const double host=t-correction;
                const auto w=s.step(host,allowed,i<2?0.:correction);
                if(!w||w->source!=PassiveSource::cw)continue;
                const auto pos=adjusted_position(orbit,t,s.site,truth).value();
                const double rf=w->reference_hz*(1.-pos.range_rate_km_s/light)-2600.;
                const double audio=rf-w->plan.rx_dial_hz;
                if(audio<180||audio>3150)continue;
                s.scan.observe({w->index,w->plan.rx_dial_hz,{Detection::power,host,audio,35.}},host);
            }
            s.scan.finish(s.data);
            check(s.data.observations.contains(id),"clock transition did not collect a direct arc");
            if(i>=2)check(s.data.observations.at(id).front().utc>=passes[2].start_utc,
                          "mixed pre- and post-calibration beacon samples");
        }
        const auto peak=passes[7].peak_utc;
        const auto [model,fit]=s.scan.reception(s.data,orbit,peak);
        const auto expected=adjusted_position(orbit,peak,s.site,truth)->range_rate_km_s;
        const auto measured=adjusted_position(model,peak,s.site,fit)->range_rate_km_s;
        check(std::abs(measured-expected)<.25*std::abs(orbit.at(peak,s.site)->range_rate_km_s-expected),
              "clock transition did not recover held-out Doppler");
        const auto records=s.data.observations.at(id);
        s.step(peak-correction,allowed,correction);
        s.step(peak,allowed); // OS applies the estimate. Observation time stays continuous.
        check(s.data.observations.at(id)==records,"equivalent host step erased a valid orbit history");
        s.step(peak+2.,allowed,correction); // New evidence without a corresponding OS step.
        check(!s.data.observations.contains(id)&&s.data.elements.at(id)==elements,
              "changed time basis retained old arcs or changed the publication");
    }
}
void telemetry() {
    // Hold geometry and the displaced transmitter clock fixed independent
    // of catalog refreshes. The receiver sees the parent and measured RF,
    // not the phase used to generate it. No ground transmissions are sent.
    constexpr int id=39444;
    constexpr double start=1800000000.;
    const auto elements=Orbit::from_mean_elements(id,start,97.7,152.,.0037,75.,260.,14.8).tle(id);
    const std::array allowed{index_of(id)};
    const double ref=catalog()[allowed.front()].beacon_hz;
    const Adjustment truth{3.,0,start};
    for(bool tagged:{false,true}) {
        Station s;
        s.data.elements[id]=elements;
        s.orbits.insert_or_assign(id,Orbit(elements));
        const auto& orbit=s.orbits.at(id);
        auto passes=predict_passes(orbit,s.site,start,7*day);
        std::erase_if(passes,[](const Pass& p){return p.peak_elevation_deg<18.;});
        check(passes.size()>=6,"missing telemetry pass geometry");
        for(unsigned i=0;i<5;++i) {
            const auto& arc=passes[i];
            unsigned observations=0;
            for(double utc=arc.start_utc+4.;utc<arc.end_utc-4.;utc+=1.) {
                const auto w=s.step(utc,allowed);
                if(!w||w->source!=PassiveSource::telemetry)continue;
                const auto p=adjusted_position(orbit,utc,s.site,truth).value();
                const auto rf=ref*(1.-p.range_rate_km_s/light)+45.+.2*std::sin(utc);
                const double audio=rf-w->plan.rx_dial_hz;
                if(audio<700||audio>2300)continue;
                Detection d{Detection::power,utc,audio,0.};
                d.center_probe=tagged?CenterProbe::bpsk:CenterProbe::off;
                s.scan.observe({w->index,w->plan.rx_dial_hz,d},utc);
                ++observations;
            }
            s.scan.finish(s.data);
            check(observations>15,"no in-filter telemetry arc");
            check(!s.scan.take_changed()&&s.data.observations.empty()&&s.data.adjustments.empty()&&
                  s.data.elements.at(id)==elements,"telemetry entered persistent beacon or TX predictions");
            if(!tagged||i<4) {
                const auto [model,fit]=s.scan.reception(s.data,orbit,arc.end_utc);
                check(model.same_propagator(orbit)&&fit==Adjustment{},"unverified telemetry changed the RX orbit");
            }
        }
        if(!tagged)continue;
        // Forecast the sixth pass before feeding any of its observations.
        const auto t=passes[5].peak_utc;
        const auto [model,fit]=s.scan.reception(s.data,orbit,t);
        const auto expected=adjusted_position(orbit,t,s.site,truth).value().range_rate_km_s;
        const auto measured=adjusted_position(model,t,s.site,fit).value().range_rate_km_s;
        const auto original=orbit.at(t,s.site).value().range_rate_km_s;
        check(std::abs(measured-expected)<.25*std::abs(original-expected),
              "tagged telemetry failed to improve later receive Doppler");
        const auto [expired,old]=s.scan.reception(s.data,orbit,t+3*day);
        check(expired.same_propagator(orbit)&&old==Adjustment{},"stale telemetry displaced the published orbit");
    }
}
void reacquire() {
    Station s;
    const auto& orbit=s.orbits.at(44909);
    const std::array<std::size_t,1> allowed{0};
    const double t=orbit.epoch_utc()+60*day;
    auto p=orbit.at(t,s.site).value();
    s.data.site=s.site={-p.latitude_deg,std::remainder(180+p.longitude_deg,360.),0};
    const auto w=s.step(t,allowed);
    check(w&&w->blind&&w->slope_hz_s==0,"stale horizon prevented blind reacquisition");
    std::set<double> dial;
    for(double now=t;now<t+1200;now+=5)if(auto current=s.step(now,allowed)) {
        dial.insert(current->plan.rx_dial_hz);
        const double local=435602400.-current->plan.rx_dial_hz;
        s.scan.observe({0,current->plan.rx_dial_hz,{Detection::power,now,local,35}},now);
    }
    check(dial.size()>5&&s.data.observations.empty(),"static RF spur passed or blind search stalled");
    check(!s.step(t+1200,{}),"disabled target still listening");
    check(!s.scan.step(s.data,s.orbits,s.site,allowed,t+1201,5,999),"unbound receiver was used");
}
}
int main() try {survey();reacquire();overlap();crowded_blind_sweep();full_band();eligibility();preempt_blind();telemetry();clock_transition();}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
