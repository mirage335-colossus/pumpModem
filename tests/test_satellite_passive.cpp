#include "datapump/satellite/passive.hpp"
#include "datapump/satellite/beacon_track.hpp"
#include "datapump/satellite/downlink.hpp"
#include "datapump/satellite/frequency_reference.hpp"
#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/observed.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <set>
#include <stdexcept>
#include <utility>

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
            if(w->source==PassiveSource::fm)check(w->probe==CenterProbe::fm,"no FM measurement");
        }
        if(m.geostationary()) {check(refs.empty(),"automatic GEO survey");continue;}
        if(m.norad==7530&&sunlight_fraction(p,start)==0)continue;
        if(m.beacon_hz)check(refs.contains(m.beacon_hz),"primary skipped");
        if(m.auxiliary_beacon_hz)check(refs.contains(m.auxiliary_beacon_hz),"auxiliary skipped");
        if(m.norad==27607)check(refs.contains(m.downlink_hz+5000),"FM alternate skipped");
        if(m.norad==25544)
            check(refs==std::set<double>{145800000.,145825000.,437550000.,437800000.,437825000.}&&
                  types==std::set{PassiveSource::fm},"incomplete or unsafe ISS survey");
        if(m.norad==59112)
            check(refs==std::set<double>{145825000.,145840000.}&&
                  types==std::set{PassiveSource::cw,PassiveSource::fm},
                  "SONATE survey omitted a receive reference or added relay traffic");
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
void live_reference() {
    Station s;
    const auto rs=index_of(44909);
    const auto& orbit=s.orbits.at(44909);
    const auto t=orbit.epoch_utc()+100.;
    const auto p=orbit.at(t,s.site).value();
    s.data.site=s.site={p.latitude_deg,p.longitude_deg,0};
    s.data.radius_miles=5;
    s.scan.sources(SurveySources::direct);
    const std::array allowed{rs};
    const auto w=s.step(t,allowed);
    check(w&&w->source==PassiveSource::cw,"missing direct approach dwell");
    for(int i=1;i<=21;++i) {
        const auto position=orbit.at(t+i,s.site).value();
        const auto rf=w->reference_hz*(1.-position.range_rate_km_s/light)-2200.;
        // A fixed audio spur must not stand in for an RF arc. Model the
        // actual radio stepping only occasionally, so the beat moves.
        const auto dial=std::round(rf/500.)*500.-1500.;
        s.scan.observe({rs,dial,{Detection::power,t+i,rf-dial,35.}},t+i);
        s.step(t+i,allowed);
    }
    auto* measured=s.scan.receive_beacon(s.data,rs,orbit,t+22);
    check(measured&&measured->current_pass_bias(t+22)&&
          std::abs(*measured->current_pass_bias(t+22)+2200.)<1.,"live survey did not supply receiver reference");
    check(!s.scan.receive_beacon(s.data,index_of(43803),orbit,t+22),"reference crossed spacecraft");
    s.data.bind_receiver(81);
    check(!s.scan.receive_beacon(s.data,rs,orbit,t+22),"reference crossed radio change");
}
void source_selection() {
    Station s;
    const auto rs=index_of(44909),iss=index_of(25544);
    const auto& orbit=s.orbits.at(44909);
    const double t=orbit.epoch_utc();
    auto center=orbit.at(t+80.,s.site).value();
    s.data.site=s.site={center.latitude_deg,center.longitude_deg,0};
    const std::array allowed{rs};
    s.scan.sources(SurveySources::direct);
    auto w=s.step(t,allowed);
    check(w&&w->source==PassiveSource::cw,"spacecraft survey missed RS-44 beacon");
    s.scan.sources(SurveySources::traffic);
    std::set<PassiveSource> seen;
    for(int elapsed=1;elapsed<95;++elapsed) {
        w=s.step(t+elapsed,allowed);
        check(w.has_value(),"traffic survey unexpectedly idle");
        seen.insert(w->source);
    }
    check(seen==std::set{PassiveSource::ft,PassiveSource::passband},
          "traffic survey retained beacon dwell or omitted a relay channel");
    s.scan.sources(SurveySources::direct);
    w=s.step(t+95,allowed);
    check(w&&w->source==PassiveSource::cw,"direct survey retained traffic dwell");

    const auto& fm=s.orbits.at(25544);
    const auto start=fm.epoch_utc();
    center=fm.at(start,s.site).value();
    s.data.site=s.site={center.latitude_deg,center.longitude_deg,0};
    s.scan.reset();
    w=s.step(start,std::array{iss});
    check(w&&w->source==PassiveSource::fm,"FM center excluded from spacecraft references");
    s.scan.sources(SurveySources::traffic);
    s.scan.reset();
    check(!s.step(start+1,std::array{iss}),"traffic selection lost on survey reset");
    s.scan.sources(SurveySources::all);
    check(s.step(start+2,std::array{iss}).has_value(),"restoring all signals did not resume FM");

    const auto sonate=index_of(59112);
    const auto& sonate_orbit=s.orbits.at(59112);
    const auto sonate_start=sonate_orbit.epoch_utc();
    center=sonate_orbit.at(sonate_start,s.site).value();
    s.data.site=s.site={center.latitude_deg,center.longitude_deg,0};
    s.scan.reset();
    s.scan.sources(SurveySources::direct);
    w=s.step(sonate_start,std::array{sonate});
    check(w&&w->source==PassiveSource::cw&&w->reference_hz==145840000.,
          "direct survey missed SONATE CW beacon");
    s.scan.sources(SurveySources::traffic);
    s.scan.reset();
    check(!s.step(sonate_start+1,std::array{sonate}),
          "traffic-only survey selected a spacecraft reference");
    s.scan.sources(SurveySources::all);
    s.scan.reset();
    bool sonate_fm=false;
    for(int elapsed=0;elapsed<100;++elapsed) {
        w=s.step(sonate_start+2+elapsed,std::array{sonate});
        if(w&&w->source==PassiveSource::fm) {
            check(w->reference_hz==145825000.&&w->probe==CenterProbe::fm,
                  "SONATE packet center used the wrong receive reference");
            sonate_fm=true;
        }
    }
    check(sonate_fm,"all-signals survey omitted SONATE packet carrier");
    check(s.data.adjustments.empty()&&s.data.observations.empty(),
          "silent SONATE channels generated prediction evidence");
    const double stale=sonate_start+3.*day;
    const auto subpoint=s.orbits.at(59112).at(stale,s.site).value();
    s.data.site=s.site={-subpoint.latitude_deg,std::remainder(subpoint.longitude_deg+180.,360.),0};
    s.scan.reset();
    const auto blind=s.step(stale,std::array{sonate});
    check(blind&&blind->blind,"SONATE drag did not widen the search beyond the predicted pass");
}
void sonate_reference_attribution() {
    const auto sonate=index_of(59112);
    const auto observe=[&](int rival_id,double rival_anomaly,PassiveSource source,
                           SurveySources selection) {
        Station s;
        const auto target=s.orbits.at(59112);
        const auto gp=target.gp();
        const double epoch=target.epoch_utc();
        const auto rival=Orbit::from_observed_elements(rival_id,epoch,
            {gp.inclination_deg,gp.node_deg,gp.eccentricity,gp.perigee_deg,
             std::fmod(gp.mean_anomaly_deg+rival_anomaly,360.),gp.revs_per_day},0.);
        const auto target_position=target.at(epoch+120.,s.site).value();
        const Site station{target_position.latitude_deg,target_position.longitude_deg,0};
        s.orbits.insert_or_assign(rival_id,rival);
        s.site=station;s.data.site=station;
        s.data.radius_miles=0;
        s.scan.sources(selection);
        const std::array allowed{sonate};
        const double start=epoch+120.;
        unsigned samples=0;
        for(int elapsed=1;elapsed<80&&samples<20;++elapsed) {
            const double utc=start+elapsed;
            const auto window=s.step(utc,allowed);
            if(!window||window->index!=sonate||window->source!=source)continue;
            const auto pos=target.at(utc,station).value();
            const double reference=source==PassiveSource::cw?145840000.:145825000.;
            const double rf=reference*(1.-pos.range_rate_km_s/light)-350.;
            const double dial=std::round((rf-1500.)/500.)*500.;
            Detection detection{Detection::power,utc,rf-dial,35.};
            if(source==PassiveSource::fm)detection.center_probe=CenterProbe::fm;
            s.scan.observe({sonate,dial,std::move(detection),{}},utc);
            s.step(utc,allowed);
            ++samples;
        }
        check(samples>=20,"SONATE source did not receive a full measurement arc");
        s.scan.finish(s.data);
        if(source==PassiveSource::cw)return s.data.observations.contains(59112);
        check(!s.data.observations.contains(59112),"packet RF entered the CW sample log");
        return s.scan.status().find("last signal")!=std::string::npos;
    };
    // JO-97 shares SONATE's CW reference. An identical visible Doppler
    // trajectory cannot identify which spacecraft produced the line.
    check(!observe(43803,0.,PassiveSource::cw,SurveySources::direct),
          "co-channel JO-97 CW signal trained SONATE prediction");
    check(observe(43803,180.,PassiveSource::cw,SurveySources::direct),
          "uncontested SONATE CW motion failed to enter prediction history");
    check(!observe(25544,0.,PassiveSource::fm,SurveySources::all),
          "co-channel ISS packet signal was attributed to SONATE");
    check(observe(25544,180.,PassiveSource::fm,SurveySources::all),
          "uncontested SONATE packet carrier was ignored");
}
void sparse_sonate_packets_without_iss() {
    constexpr int sonate_id=59112,iss_id=25544;
    constexpr double reference=145825000.;
    const auto run=[&](unsigned packet_count,bool fixed_audio,bool reversed_doppler) {
        Station s;
        const auto target=s.orbits.at(sonate_id);
        const double start=target.epoch_utc()+60.;
        const auto overhead=target.at(start+180.,s.site).value();
        s.site={overhead.latitude_deg,overhead.longitude_deg,0.};
        s.data.site=s.site;
        s.data.elements.erase(iss_id);
        s.orbits.erase(iss_id);
        s.scan.sources(SurveySources::all);
        const std::array allowed{index_of(sonate_id)};
        double first_packet=0.,last_packet=0.;
        unsigned received=0;
        bool tuned=false;
        // Walk one visible pass, sending only three packet centers, each
        // separated by two minutes. The survey still owns all tuning and
        // receive decisions, and the physical RF remains in the observations.
        for(double utc=start;utc<start+520.&&received<packet_count;utc+=1.) {
            const auto window=s.step(utc,allowed);
            const bool ready=tuned;
            tuned=window&&window->source==PassiveSource::fm;
            if(!ready||!tuned||(last_packet&&utc-last_packet<120.))continue;
            const auto position=target.at(utc,s.site).value();
            const double doppler=reference*(1.-position.range_rate_km_s/light);
            const double rf=reversed_doppler?reference*(1.+position.range_rate_km_s/light)+35.:
                            doppler+35.;
            const double dial=window->plan.rx_dial_hz;
            const double audio=fixed_audio?1500.:rf-dial;
            Detection detection{Detection::power,utc,audio,35.};
            detection.center_probe=CenterProbe::fm;
            s.scan.observe({window->index,dial,std::move(detection),{}},utc);
            s.step(utc,allowed);
            if(!first_packet)first_packet=utc;
            last_packet=utc;
            ++received;
        }
        check(received==packet_count&&
              (received<2||last_packet-first_packet>90.),
              "SONATE packet controls did not span independent bursts");
        s.scan.finish(s.data);
        check(s.data.observations.empty()&&s.data.adjustments.empty(),
              "SONATE FM packets entered the direct-CW sample history");
        return s.scan.status().find("last signal")!=std::string::npos;
    };
    check(!run(2,false,false),
          "Two sparse SONATE packets supplied enough Doppler evidence");
    check(run(3,false,false),
          "Three sparse SONATE packets did not establish SONATE motion without ISS elements");
    check(!run(3,true,false),
          "A fixed physical audio tone became a SONATE packet reference");
    check(!run(3,false,true),
          "Motion with the wrong Doppler direction became SONATE evidence");
}
void sonate_blind_set() {
    Station s;
    const auto& target=s.orbits.at(59112);
    const double peak=target.epoch_utc()+30.*day;
    const auto overhead=target.at(peak,s.site).value();
    s.data.site=s.site={overhead.latitude_deg,overhead.longitude_deg,0.};
    s.data.elements.erase(25544);
    s.orbits.erase(25544);
    const std::array allowed{index_of(59112)};
    double set=peak;
    while(set<peak+600.&&target.at(set,s.site)->elevation_deg>=0.)set+=1.;
    // Advance the blind sweep to its falling-Doppler side before the
    // pass. No observations or knowledge of the true shift aid tuning.
    unsigned visits=0;
    for(double t=peak-1600.;t<peak-600.&&visits<4;t+=70.) {
        const auto w=s.step(t,allowed);
        if(w&&w->blind&&w->source==PassiveSource::fm)++visits;
    }
    check(visits==4,"SONATE blind FM sweep did not reach the falling side");
    double last=0.;
    unsigned sent=0;
    for(double t=set+1.;t<=set+100.;t+=1.) {
        const auto w=s.step(t,allowed);
        if(!w||w->source!=PassiveSource::fm||t-last<5.)continue;
        const auto actual=adjusted_position(target,t,s.site,{-165.,0.,peak});
        if(!actual||actual->elevation_deg<0.)continue;
        const double rf=w->reference_hz*(1.-actual->range_rate_km_s/light);
        const double audio=rf-w->plan.rx_dial_hz;
        if(audio<180.||audio>3150.)continue;
        Detection d{Detection::power,t,audio,25.};
        d.center_probe=CenterProbe::fm;
        s.scan.observe({w->index,w->plan.rx_dial_hz,d,{}},t);
        s.step(t,allowed);
        last=t;
        ++sent;
        if(s.scan.status().find("1 usable arcs")!=std::string::npos)break;
    }
    check(sent>=3&&s.scan.status().find("1 usable arcs")!=std::string::npos,
          "SONATE blind survey lost the visible arc beyond nominal set");
    check(s.data.adjustments.empty()&&!s.scan.receive_orbit(59112,last)&&
          s.scan.export_summary(s.data,last).empty(),"Blind arc became an operating prediction");
}
void shared_reference_ambiguity() {
    const auto run=[&](int target_id,int rival_id,double reference,double rival_anomaly,
                       bool expected,bool remove_iss=false) {
        Station s;
        const auto target=s.orbits.at(target_id);
        const auto gp=target.gp();
        const auto rival=Orbit::from_observed_elements(rival_id,target.epoch_utc(),
            {gp.inclination_deg,gp.node_deg,gp.eccentricity,gp.perigee_deg,
             std::fmod(gp.mean_anomaly_deg+rival_anomaly,360.),gp.revs_per_day},0.);
        const Site rough{30.5,-97.8,275};
        const double utc=target.epoch_utc()+120.;
        const auto target_position=target.at(utc,rough).value();
        const Site station{target_position.latitude_deg,target_position.longitude_deg,0};
        const auto target_index=index_of(target_id);
        s.orbits.insert_or_assign(target_id,target);
        s.orbits.insert_or_assign(rival_id,rival);
        if(remove_iss) {
            s.data.elements.erase(25544);
            s.orbits.erase(25544);
        }
        s.data.site=s.site=station;
        s.data.radius_miles=0;
        const std::array allowed{target_index};
        check(s.step(utc,allowed).has_value(),"shared-reference target was not schedulable");
        const double rf=reference*(1.-target.at(utc,station)->range_rate_km_s/light)-350.;
        const bool actual=s.scan.ambiguous(s.data,s.orbits,station,target_id,reference,utc,rf);
        check(actual==expected,"shared-reference ambiguity guard disagreed with orbit overlap");
        if(!expected)
            check(rival.at(utc,station)->elevation_deg<0.,
                  "clear-signal control accidentally left its rival visible");
    };
    // Both IDs and both signal references need the same conservative veto.
    run(59112,43803,145840000.,0.,true);
    run(43803,59112,145840000.,0.,true);
    run(59112,25544,145825000.,0.,true);
    run(25544,59112,145825000.,0.,true);
    // The veto is specific to a rival that can explain this measured RF.
    run(59112,43803,145840000.,180.,false);
    run(59112,25544,145825000.,180.,false);
    run(59112,25544,145825000.,180.,false,true);
    // Missing ISS elements have no bearing on the independent CW reference.
    run(59112,43803,145840000.,180.,false,true);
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
void silent_predictions() {
    Station s;
    const double epoch=s.orbits.at(44909).epoch_utc(),t=epoch+90*day;
    const std::array allowed{index_of(44909),index_of(25544)};
    for(int id:{44909,25544}) {
        auto orbit=Orbit::from_mean_elements(id,epoch,82.,180.,.002,70.,id==44909?290.:110.,12.8);
        s.data.elements[id]=orbit.tle(id);
        s.orbits.insert_or_assign(id,Orbit(s.data.elements.at(id)));
    }
    const auto p=s.orbits.at(44909).at(t+170.,s.site).value();
    s.data.site=s.site={p.latitude_deg,p.longitude_deg,0};
    int blind=0;
    bool resumed=false;
    for(int dt=0;dt<330;++dt) {
        check(s.orbits.at(44909).at(t+dt,s.site)->elevation_deg>5.&&
              s.orbits.at(25544).at(t+dt,s.site)->elevation_deg<0.,"unexpected silent overlap geometry");
        const auto w=s.step(t+dt,allowed);
        check(w.has_value(),"idle during a silent predicted pass");
        if(w->index==allowed[1]) {
            check(dt>=180&&w->blind,"blind acquisition consumed the initial predicted opportunity");
            ++blind;
        } else if(blind)resumed=true;
    }
    check(blind==16&&resumed,"silent predictions starved the blind FM dwell or failed to resume");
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
        // This loop covers the complete catalog, including Alpha-5 NORAD
        // identities. from_mean_elements intentionally accepts only the
        // five-digit temporary-ID range; this is synthetic received geometry,
        // so use the explicit observed-elements API for every catalog ID.
        const auto orbit=Orbit::from_observed_elements(id,epoch,
            {82.,180.,.002,70.,290.,14.2},0.);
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
    std::set<double> centers,beacons;
    // One complete stale-orbit sweep, interrupted by predicted passes.
    const auto start=orbit.epoch_utc()+90*day;
    for(double utc=start;utc<start+6*3600.;utc+=35.) {
        const auto w=s.step(utc,allowed);
        if(w&&w->blind&&w->source==PassiveSource::passband)
            centers.insert(w->plan.rx_dial_hz+1550.);
        if(w&&w->blind&&w->source==PassiveSource::cw)
            beacons.insert(w->plan.rx_dial_hz+1550.);
    }
    check(!centers.empty()&&*centers.begin()<=band.low+1.&&*centers.rbegin()>=band.high-1.,
          "absolute passband sweep omitted a shifted edge");
    for(auto it=std::next(centers.begin());it!=centers.end();++it)
        check(*it-*std::prev(it)<=1801.,"gap in overlapping absolute receiver windows");
    const double f=mode.beacon_hz;
    check(!beacons.empty()&&*beacons.begin()<=f*(1.-30e-6)+beacon_search_low_hz(mode.norad,f)+1.&&
          *beacons.rbegin()>=f*(1.+30e-6)+beacon_search_radius_hz-1.,
          "blind search skipped a displaced beacon edge");
    for(auto it=std::next(beacons.begin());it!=beacons.end();++it)
        check(*it-*std::prev(it)<=701.,"gap in narrow beacon acquisition");
}
void follow_blind_arc() {
    Station s;
    const auto& orbit=s.orbits.at(44909);
    const std::array allowed{index_of(44909)};
    const double t=orbit.epoch_utc()+90*day;
    auto p=orbit.at(t,s.site).value();
    s.data.site=s.site={-p.latitude_deg,std::remainder(180+p.longitude_deg,360.),0};
    const auto w=s.step(t,allowed);
    check(w&&w->blind&&w->source==PassiveSource::cw,"no blind carrier window");
    const auto dial=w->plan.rx_dial_hz;
    double previous=dial;
    int retunes=0;
    for(int j=1;j<=42;++j) {
        const auto visit=s.step(t+j,allowed);
        check(visit&&visit->source==PassiveSource::cw,"lost moving beacon dwell");
        const double here=visit->plan.rx_dial_hz;
        if(previous!=here) {previous=here;++retunes;continue;} // actual tuning gap
        const double audio=dial+1550.+100.-42.*j-here;
        if(std::abs(audio-1550.)<=360.)
            s.scan.observe({allowed[0],here,{Detection::power,t+j,audio,15.}},t+j);
    }
    const auto& arc=s.data.observations.at(44909);
    check(retunes>=3&&retunes<=10&&arc.size()>=6&&arc.back().utc-arc.front().utc>=30.,
          "carrier crossed the blind tile before a usable arc was measured");
    for(const auto& sample:arc)
        check(!sample.receiver_tag&&std::abs(sample.received_rf_hz-(dial+1650.-42.*(sample.utc-t)))<.01,
              "blind following changed an absolute sample or learned a trim");
    check(s.data.adjustments.empty(),"single blind arc authorized an orbit change");
}
void intermittent_reference() {
    Station s;
    const auto& orbit=s.orbits.at(44881);
    const std::array allowed{index_of(44881)};
    const double t=orbit.epoch_utc()+90*day;
    auto p=orbit.at(t,s.site).value();
    s.data.site=s.site={-p.latitude_deg,std::remainder(180+p.longitude_deg,360.),0};
    const auto w=s.step(t,allowed);
    check(w&&w->blind&&w->source==PassiveSource::carrier,"no intermittent reference");
    // One measurable center per burst, a long first wait and a lost cycle.
    // Before the fifth burst a fit has only two usable samples (onset
    // and confirmation). The survey must keep listening to complete it.
    for(int j=1;j<=56;++j) {
        const auto visit=s.step(t+j,allowed);
        check(visit&&visit->reference_hz==w->reference_hz,"left the interrupted reference early");
        if(j%7!=0||j==21)continue;
        const auto dial=visit->plan.rx_dial_hz;
        const double audio=w->reference_hz+230.-8.*j-dial;
        if(std::abs(audio-1550.)<360.)
            s.scan.observe({allowed[0],dial,{Detection::power,t+j,audio,14.}},t+j);
    }
    check(s.scan.status().find("1 usable arcs")!=std::string::npos&&s.data.observations.empty()&&
          s.data.adjustments.empty(),"missed a sparse arc or promoted it to direct CW evidence");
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
void provisional_telemetry(bool fixed_audio=false) {
    Station s;
    const auto index=index_of(39444);
    const std::array only{index};
    const std::array both{index,index_of(44909)};
    const auto& orbit=s.orbits.at(39444);
    const double t=orbit.epoch_utc()+90*day;
    const Adjustment displaced{1000.,0.,t};
    const auto peak=adjusted_position(orbit,t,s.site,displaced).value();
    s.data.site=s.site={peak.latitude_deg,peak.longitude_deg,0};
    // Make another eligible target visible as soon as we add it to the
    // allowed set, halfway through the measured telemetry arc.
    auto other=orbit.mean_elements_at(t+1000.).value();
    other.node_deg+=1000.*360./86164.;
    const auto competitor=Orbit::from_observed_elements(44909,t,other,0.);
    s.data.elements[44909]=competitor.tle(44909);
    s.orbits.insert_or_assign(44909,Orbit(s.data.elements.at(44909)));
    check(s.orbits.at(44909).at(t+12.,s.site)->elevation_deg>5.,"missing competing pass");
    const auto first=s.step(t,only);
    check(first&&first->blind&&first->probe==CenterProbe::bpsk,"expected blind BPSK channel");
    for(int dt:{1,7,13,19,25,31}) {
        if(fixed_audio&&dt>19)break;
        const auto w=dt<13||fixed_audio?s.step(t+dt,only):s.step(t+dt,both);
        check(w&&w->index==index&&w->probe==CenterProbe::bpsk,
              "another predicted survey cut a productive blind arc short");
        const auto p=adjusted_position(orbit,t+dt,s.site,displaced).value();
        const double audio=fixed_audio?1550.:w->reference_hz*(1.-p.range_rate_km_s/light)-w->plan.rx_dial_hz;
        check(audio>700.&&audio<2300.,"lost a sparse center outside the original filter");
        Detection d{Detection::power,t+dt,audio,14.};
        d.center_probe=w->probe;
        s.scan.observe({index,w->plan.rx_dial_hz,d,{}},t+dt);
        s.step(t+dt+.5,only);
    }
    check(s.scan.status().find("Unverified search only")!=std::string::npos,
          "provisional telemetry was not identified");
    if(fixed_audio) {
        check(s.scan.status().find("0 usable arcs")!=std::string::npos,
              "a fixed audio center manufactured a moving arc across retunes");
        const auto next=s.step(t+70.,only);
        check(next&&next->blind&&s.data.adjustments.empty()&&s.scan.export_summary(s.data,t+70.).empty(),
              "a fixed audio center steered a later search");
        return;
    }
    const auto follow=s.step(t+70.,only);
    check(follow&&!follow->blind&&follow->position.elevation_deg>5.,
          "confirmed motion did not guide passive acquisition");
    const auto [operational,fit]=s.scan.reception(s.data,orbit,t+70.);
    check(operational.same_propagator(orbit)&&fit==Adjustment{}&&
          s.data.adjustments.empty()&&s.scan.export_summary(s.data,t+70.).empty(),
          "one telemetry arc changed operational predictions");
    const auto blind=s.step(t+500.,only);
    check(blind&&blind->blind,"a provisional hint hid the independent blind search");
    const auto nominal=s.step(t+1000.,only);
    check(nominal&&!nominal->blind&&nominal->position.elevation_deg>=5.,
          "a speculative phase suppressed the original pass");
}
void fm_audio_follow() {
    // One-second bursts, separated by capture gaps. Feed real PCM through
    // the typed detector and model the monitor's piecewise virtual dial.
    Station s;
    const auto& orbit=s.orbits.at(27607);
    const std::array allowed{index_of(27607)};
    const double t=orbit.epoch_utc()+90*day;
    const Adjustment displaced{1000.,0.,t};
    const auto peak=adjusted_position(orbit,t,s.site,displaced).value();
    s.data.site=s.site={peak.latitude_deg,peak.longitude_deg,0};
    Detector detector;
    const auto freq=catalog()[allowed.front()].downlink_hz;
    auto rf=[&](double at) {
        return freq*(1.-adjusted_position(orbit,at,s.site,displaced)->range_rate_km_s/light);
    };
    const auto first=s.step(t,allowed);
    check(first&&first->blind&&first->reference_hz==freq,"no initial FM center");
    constexpr int fs=8000;
    constexpr double tau=2*std::numbers::pi;
    for(int i=1;i<33;i+=6) {
        const double start=t+i;
        const auto w=s.step(start,allowed);
        check(w&&w->reference_hz==freq,"missed FM dwell through sparse audio");
        const auto dial=w->plan.rx_dial_hz;
        const double initial=rf(start)-dial,rate=rf(start+1.)-rf(start);
        std::array<float,8400> pcm;
        for(std::size_t n=0;n<pcm.size();++n) {
            const double dt=double(n)/fs;
            pcm[n]=float(.32*std::cos(tau*dt*(initial+.5*rate*dt)+2.*std::sin(tau*120*dt)));
            if(w->slope_hz_s==0)pcm[n]+=float(.5*std::cos(tau*1700.375*dt));
        }
        int hits=0;
        for(std::size_t n=0;n<pcm.size();n+=600) {
            const auto dt=double(n)/fs;
            for(auto d:detector.push(std::span(pcm).subspan(n,600),fs,start+dt,0.,
                                     -dt*w->slope_hz_s,-w->slope_hz_s,0.,w->probe)) {
                const double virtual_dial=dial+w->slope_hz_s*(d.utc-start);
                check(d.center_probe==CenterProbe::fm&&std::abs(d.audio_hz+virtual_dial-rf(d.utc))<8.,
                      "FM audio lost its absolute RF through the virtual retune");
                s.scan.observe({w->index,virtual_dial,d,w->slope_hz_s},start+1.05);
                ++hits;
            }
        }
        check(hits==1,"a short FM burst was lost after a gap or during rapid Doppler");
        s.step(start+1.05,allowed);
    }
    const auto next=s.step(t+70.,allowed);
    check(next&&!next->blind&&next->position.elevation_deg>5.&&
          s.scan.export_summary(s.data,t+70.).empty()&&!s.scan.receive_orbit(27607,t+70.),
          "FM waveform did not steer the next visit or published an unverified orbit");
}
void challenge_checked_orbit() {
    namespace fs=std::filesystem;
    Station s;
    constexpr int id=25544;
    const std::array allowed{index_of(id)};
    const auto& parent=s.orbits.at(id);
    const double t=parent.epoch_utc()+60.;
    const auto p=parent.at(t,s.site).value();
    s.data.site=s.site={p.latitude_deg,p.longitude_deg,0};
    s.data.radius_miles=0;
    const auto root=fs::temp_directory_path()/("datapump-displaced-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(root),"create temporary prediction directory");
    struct Cleanup {
        fs::path root;
        ~Cleanup(){std::error_code ignored;fs::remove_all(root,ignored);}
    } cleanup{root};
    const auto checked=Orbit::from_observed_elements(id,parent.epoch_utc(),parent.mean_elements(),0.);
    constexpr double reference=437800000.;
    ObservedStore{}.save(root,s.data,{{id,{checked,t-30.,reference,0.}}},t);
    auto operational=s.orbits;
    check(s.scan.schedule(root,s.data,s.orbits,operational,t,false,true)&&
          !operational.at(id).published(),"checked ISS trajectory missing");
    const auto w=s.step(t,allowed);
    check(w&&w->reference_hz==reference&&w->probe==CenterProbe::fm,"missing repeater visit");
    // A rapidly changing trajectory can take a previously reliable center
    // out of the filter before its scheduled expiration. One suspect burst
    // merits a new physical dial, never an operational correction.
    const double rf=reference*(1.-checked.at(t+1.,s.site)->range_rate_km_s/light)+320.;
    Detection d{Detection::power,t+1.,rf-w->plan.rx_dial_hz,14.};
    d.center_probe=CenterProbe::fm;
    s.scan.observe({allowed[0],w->plan.rx_dial_hz,d,{}},t+1.);
    const auto trial=s.step(t+1.,allowed);
    check(trial&&trial->plan.rx_dial_hz!=w->plan.rx_dial_hz&&
          s.scan.status().find("Unverified search only")!=std::string::npos,
          "prior validation blocked or mislabelled a displaced search");
    check(!s.scan.schedule(root,s.data,s.orbits,operational,t+2.,false,true)&&
          s.scan.reception(s.data,parent,t+2.).first.same_propagator(operational.at(id)),
          "one displaced burst changed the checked orbit");
}
void eligibility() {
    std::vector<BeaconSample> reference;
    for(bool removed:{false,true})for(double correction:{0.,-4.,4.,-5.5,5.5}) {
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
int main() try {survey();live_reference();source_selection();sonate_reference_attribution();shared_reference_ambiguity();sparse_sonate_packets_without_iss();sonate_blind_set();reacquire();overlap();silent_predictions();crowded_blind_sweep();full_band();follow_blind_arc();intermittent_reference();eligibility();preempt_blind();provisional_telemetry();provisional_telemetry(true);fm_audio_follow();challenge_checked_orbit();telemetry();clock_transition();}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
