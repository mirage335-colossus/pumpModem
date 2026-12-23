#include "datapump/satellite/simulation.hpp"
#include "datapump/satellite/traffic.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <thread>
#include <utility>

using namespace datapump::satellite;
namespace {
constexpr double epoch=1800000000.;
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
std::map<int,Orbit> orbits() {
    std::map<int,Orbit> result;
    for(const auto& [id,tle]:builtin_elements())
        result.emplace(id,Orbit(tle.line1,tle.line2));
    return result;
}
void ft_hold() {
    const auto all=orbits();
    const auto& orbit=all.at(43803);
    const Site site{30.5,-97.8,250};
    const auto center=[&](double offset,double error,double rf=145857300.) {
        return ft_receive_center(orbit,site,epoch+offset,rf,error);
    };
    const auto hold=center(.01,10);
    check(hold&&hold==center(7.49,10)&&hold==center(14.99,10)&&hold!=center(15.,10),
          "FT slot hold moved mid-burst or crossed a UTC boundary");
    check(!center(2.,201)&&!center(2.,199.99,1e11)&&!center(2.,-1),
          "large site or motion error authorized a dial hold");
    const auto beacon=[&](double dt,double error) {
        return beacon_receive_center(all.at(62391),site,epoch+dt,436925000.,error);
    };
    const auto cw=beacon(.01,30.);
    check(cw&&cw==beacon(2.99,30.)&&cw!=beacon(3.,30.)&&!beacon(1.,200.),
          "direct beacon hold crossed its boundary or exhausted filter guard");
}
SurveySetup setup() {
    SurveySetup s;
    // Historical geometry and decode regressions use the original caller
    // powers. The default mixed population is exercised separately below.
    s.ft4_callers=Ft4Callers::reference;
    s.orbits=orbits();
    const auto p=s.orbits.at(43700).at(epoch,{0,0,0});
    check(p.has_value(),"QO-100 position unavailable");
    s.site={p->latitude_deg,p->longitude_deg,0};
    s.enabled.resize(catalog().size());
    s.enabled[2]=true;
    s.operation="listen";
    s.gain_db=36; // The microwave fixture assumes a pointed dish.
    return s;
}
void selection() {
    const Candidate candidates[]={{0,20,20},{2,50,10}};
    check(!select_window({},0,false,{},0).index,"empty candidates");
    check(select_window(candidates,100,false,{},0).index==2,"oldest use");
    check(select_window(candidates,150,false,0,100).index==0,"active dwell");
    check(select_window(candidates,280,false,0,100).index==2,"dwell expiry");
    check(select_window(candidates,150,false,4,100).index==2,"removed active");
    const Candidate fringe[]={{0,-4.8,120},{1,25,0}};
    check(select_window(fringe,139,false,0,100).index==0&&
          select_window(fringe,140,false,0,100).index==1&&
          select_window(std::span(fringe,1),150,false,0,100).index==0,
          "regional fringe blocked a visible relay or lost a pinned target");
    check(select_window(candidates,0,true,{},0).index==0,"scan first");
    check(select_window(candidates,40,true,{},0).index==2,"scan second");
    const auto first=select_window(candidates,0,true,{},0);
    const auto second=select_window(candidates,80,true,{},0);
    check(first.beacon_tile&&first.tile_time==0,"beacon tile");
    check(!second.beacon_tile&&second.tile_time==0,"passband tile");
    check(select_window(candidates,160,true,{},0).tile_time==40,"next tile");
    const auto beacon=std::ranges::find(catalog(),62391,&Mode::norad);
    if(beacon!=catalog().end()) {
        const auto index=static_cast<std::size_t>(beacon-catalog().begin());
        const Candidate mixed[]={{index,70,0},{0,20,20}};
        check(select_window(mixed,100,false,index,90).index==0&&
              select_window(mixed,100,true,{},0).index==index,
              "listen priority or blind scan coverage changed");
        const auto one=select_window(std::span(mixed,1),100,true,{},0);
        check(one.index==index&&one.beacon_tile,"beacon-only scan attempted a passband");
        const Candidate below[]={{0,-30,0},{index,25,20}};
        const auto visible=select_window(below,120,true,{},0);
        check(visible.index==index&&visible.beacon_tile,
              "visible beacon was skipped for a below-horizon relay");
    }
    // Run several cycles with an always-visible GEO, then no predicted
    // visibility. Intervening horizon crossings must not change a dwell.
    std::vector<Candidate> full;
    for(std::size_t i=0;i<catalog().size();++i)full.push_back({i,-45,0});
    for(int visit=0;visit<8;++visit)for(std::size_t i=0;i<full.size();++i) {
        const double t=40.*(visit*full.size()+i);
        full[2].elevation=visit<4?60:-20;
        const auto chosen=select_window(full,t,true,{},0);
        full.back().elevation=visit%2?-30:30;
        const auto end=select_window(full,t+39.99,true,i,t);
        const auto& mode=catalog()[i];
        const bool split=!mode.receive_only()&&mode.beacon_hz>0&&mode.norad!=43700;
        check(chosen.index==i&&chosen.index==end.index&&chosen.tile_time==end.tile_time&&
              chosen.beacon_tile==end.beacon_tile&&chosen.tile_time==40.*(split?visit/2:visit)&&
              chosen.beacon_tile==(mode.beacon_only||(split&&visit%2==0)),
              "visibility starved a scan tile or interrupted its dwell");
    }
    check(listening_anchor(89.999)==60&&listening_anchor(90)==90&&
          listening_offset(4000,0)==0&&listening_offset(4000,30)==1800&&
          listening_offset(4000,60)==3600&&listening_offset(4000,90)==-3600&&
          listening_offset(4000,120)==-1800&&listening_offset(4000,150)==1800,
          "UTC-aligned rotating listening windows");
    for(const int count:{3,5,7}) {
        // Sweep all bins and exercise every phase of the 120 s caller
        // cycle, unlike the fixed three-window / 40 s schedule.
        const double hz=1000+1800*(count/2);
        std::set<std::pair<int,int>> visited;
        for(int sweep=0;sweep<4*count;++sweep) {
            std::set<double> bins;
            for(int i=0;i<count;++i) {
                const int slot=sweep*count+i;
                const double offset=listening_offset(hz,30.*slot);
                check(offset==listening_offset(hz,30.*slot+29.999)&&std::abs(offset)<=1800*(count/2),
                      "retuned within a dwell or outside coverage");
                bins.insert(offset);visited.emplace(slot%4,static_cast<int>(offset));
            }
            check(static_cast<int>(bins.size())==count,"skipped a sweep bin");
        }
        check(static_cast<int>(visited.size())==4*count,"aliased FT traffic and dial phases");
    }
    check(listening_offset(1000,40)==0&&
          listening_offset(std::numeric_limits<double>::infinity(),40)==0,"offset bounds");
}
void intensive_windows() {
    for(const auto& mode:catalog()) {
        ReferenceDwell ordinary,intensive,regional;
        std::set<std::pair<int,int>> phases;
        int primary=0;
        for(int k=0;k<20;++k) {
            const double t=epoch+30.*k;
            const auto extra=intensive.offset(mode,50,t,true);
            check(ordinary.offset(mode,50,t,false)==0&&
                  regional.offset(mode,4000,t,true)==listening_offset(4000,t),
                  "intensive search changed ordinary or regional coverage");
            check(extra==intensive.offset(mode,50,t+29.999,false),
                  "toggling intensive search cut a UTC dwell short");
            if(mode.receive_only()||mode.geostationary()) {
                check(extra==0,"intensive FT windows moved a reference or GEO dial");
                continue;
            }
            if(extra==0)++primary;
            check((extra==0||std::abs(extra)==1800)&&
                  std::abs(listening_center_hz(mode)+extra-mode.downlink_hz)+200<=mode.bandwidth_hz*.5,
                  "alternate FT center outside usable relay band");
            phases.emplace(k%4,static_cast<int>(extra));
        }
        if(!mode.receive_only()&&!mode.geostationary())
            check(primary==12&&phases.size()==12,"preferred FT coverage or alternate caller phase lost");
    }
    auto narrow=catalog()[3];
    narrow.bandwidth_hz=3000;
    ReferenceDwell dwell;
    check(dwell.offset(narrow,0,epoch+30,true)==0&&
          dwell.offset(catalog()[4],0,epoch+30,true)==1800,
          "narrow passband or distinct AO-7 mode window ignored");

    const auto& mode=catalog()[3];
    ReferenceDwell busy;
    check(busy.offset(mode,40,epoch,true)==0,"primary FT fixture");
    busy.observe_ft(mode,{Detection::ft4,epoch+15,1100,0});
    check(busy.offset(mode,40,epoch+30,true)==0,"left a productive primary FT window");
    busy.observe_ft(mode,{Detection::ft8,epoch+45,1100,0});
    busy.offset(mode,40,epoch+60,true);
    busy.observe_ft(mode,{Detection::power,epoch+70,1100,0});
    busy.observe_ft(mode,{Detection::cw,epoch+72,1100,0});
    busy.observe_ft(catalog()[4],{Detection::ft8,epoch+75,1100,0});
    busy.observe_ft(mode,{Detection::ft4,epoch+45,1100,0});
    check(busy.offset(mode,40,epoch+90,true)==-1800,
          "stale, non-FT or other-mode observations retained a quiet FT window");
    busy.observe_ft(mode,{Detection::ft8,epoch+98,1100,0});
    check(busy.offset(mode,40,epoch+120,true)==-1800,"lost a productive adjacent FT window");
    check(busy.offset(mode,40,epoch+150,true)==0,"quiet adjacent FT window held indefinitely");
    const auto active=[&]() {
        ReferenceDwell r;
        r.offset(mode,40,epoch+30,true);
        r.observe_ft(mode,{Detection::ft4,epoch+45,1100,0});
        return r;
    };
    check(active().offset(mode,40,epoch+90,true)==-1800&&
          active().offset(mode,40,epoch+60,false)==0&&
          active().offset(catalog()[4],40,epoch+60,true)==0&&
          active().offset(mode,4000,epoch+60,true)==listening_offset(4000,epoch+60),
          "skipped dwell, disabling, new mode or regional sweep failed to end a hold");

    auto cfg=setup();
    cfg.site={30.5,-97.8,250};
    cfg.target=1; // JO-97, no competing reference visit.
    cfg.enabled[1]=true;
    SurveyScene ordinary(cfg,epoch+29.875),alternating(cfg,epoch+29.875);
    ordinary.step();alternating.step();
    check(ordinary.state().rx_hz==alternating.state().rx_hz,"ordinary survey tuning changed");
    alternating.set_ft_intensive(true);
    ordinary.step();alternating.step();
    check(alternating.state().listening_offset_hz==1800&&
          alternating.state().rx_hz-ordinary.state().rx_hz==1800,
          "simulated intensive survey failed to move the listening dial");
    alternating.set_ft_intensive(false);
    ordinary.step();alternating.step();
    check(alternating.state().rx_hz-ordinary.state().rx_hz==1800,
          "simulated dial moved during an FT frame");
}
void grid_history() {
    constexpr double day=86400;
    const Site a{31.5,-97},b{41.5,-75};
    GridHistory first,review;
    first.report(a,epoch+30);
    first.report(b,epoch+20);
    first.report(a,epoch+10); // A later decode of an earlier burst.
    check(review.merge(first)&&!review.merge(first),"grid publication was not idempotent");
    check(review.at(epoch+9).empty()&&review.at(epoch+10).size()==1&&
          review.at(epoch+20).size()==2&&review.at(epoch+31).size()==2,
          "between-poll or repeated FT reports appeared at the wrong time");
    check(review.at(epoch+day+25).size()==1&&review.at(epoch+day+31).empty(),
          "repeated spot did not renew just its own grid for 24 hours");
    review.report(a,epoch+2*day);
    check(review.at(epoch+day+60).empty(),"a quiet interval was filled in");
    review.report(a,epoch+day+15);
    check(review.at(epoch+day+60).size()==1&&review.at(epoch+2*day).size()==1,
          "a delayed report did not join overlapping intervals");
    review.discard_before(epoch+day+60);
    check(review.at(epoch+day+60).size()==1&&review.at(epoch+3*day+1).empty(),
          "rolling map history lost a still-visible spot");
}
void scene() {
    const auto config=setup();
    SurveyScene a(config,epoch),b(config,epoch);
    // A simulated second consists of eight continuous blocks, independent of
    // the wall time spent advancing them.
    for(int second=0;second<32;++second) {
        for(int i=0;i<8;++i)a.step();
        for(int i=0;i<8;++i)b.step();
    }
    const auto& x=a.state();
    const auto& y=b.state();
    check(x.utc==epoch+32&&y.utc==x.utc,"continuous simulation time");
    check(x.selection.index==2&&x.rx_hz>0,"visible selected satellite");
    check(x.ft4>0&&x.ft8>0,"production detector missed simulated FT4/FT8");
    check(x.receiver_visible&&x.complete_in_band==3&&x.complete_visible==3,
          "wrong full burst exposure during GEO exercise");
    const auto& dish=x.activity.at(2);
    check(dish.in_band_ft4==2&&dish.in_band_ft8==1&&!dish.below_minus20_db&&
          dish.decoded_ft4==x.ft4&&dish.decoded_ft8==x.ft8,"GEO mode accounting");
    check(x.ft4==y.ft4&&x.ft8==y.ft8&&x.power==y.power&&x.rows==y.rows,
          "deterministic replay");
    check(x.evidence[2]&&x.evidence[2]->kind!=Detection::power,"decoded evidence");
    check(x.locations.size()>=2&&x.locations.size()<=3&&
          std::ranges::is_sorted(x.locations,{},&Detection::utc),"lost or duplicate decoded grids");
    check(x.grids.at(epoch).empty()&&x.grids.at(x.locations.front().utc).size()>=1&&
          x.grids.at(x.utc).size()==x.locations.size()&&x.grids.at(x.utc+86400).empty(),
          "map history did not use actual decoded FT burst timestamps");
    check(!x.rows.empty()&&x.rows.size()<=spectrum_history_rows,"bounded spectrum");
    auto omni=config;
    omni.gain_db=0;
    SurveyScene weak(omni,epoch);
    for(int i=0;i<32*8;++i)weak.step();
    check(!weak.state().ft4&&!weak.state().ft8&&weak.state().locations.empty()&&
          weak.state().complete_in_band==x.complete_in_band,
          "microwave signal survived the missing dish gain");
    const auto& faint=weak.state().activity.at(2);
    check(faint.in_band_ft4==dish.in_band_ft4&&faint.in_band_ft8==dish.in_band_ft8&&
          faint.below_minus20_db==3&&!faint.decoded_ft4&&!faint.decoded_ft8,
          "faint complete signals counted as decodes or missing traffic");
}
void cedar_park_pass() {
    // Cedar Park, 20 December 2026 15:04 UTC. Two callers can overlap,
    // several calls can come from the same four-character grid.
    auto s=setup();
    s.site={30.5129,-97.8187,0};
    s.gain_db=0;s.radius_miles=5;
    s.enabled.assign(catalog().size(),true);
    SurveyScene scene(s,1797779040.);
    for(int i=0;i<30*8;++i)scene.step();
    const auto& state=scene.state();
    const auto& rs=state.activity.at(0);
    check(state.selection.index==0&&state.complete_visible==5&&state.complete_in_band==5&&
          rs.in_band_ft4==4&&rs.in_band_ft8==1&&rs.below_minus20_db==0,
          "Cedar Park FT exposures or isolated levels");
    check(rs.decoded_ft4==state.ft4&&state.ft4>=2&&rs.decoded_ft8==1&&state.ft8==1&&
          state.locations.size()==2&&
          std::ranges::any_of(state.locations,[](const Detection& d) {
              return d.kind==Detection::ft8&&d.qth&&d.qth->latitude_deg==20.5&&d.qth->longitude_deg==-101.;
          }),"Cedar Park FT8 did not yield the sender's grid");
    check(state.relay_tracks[0].samples()>=2&&state.relay_tracks[0].passes()==0&&
          !state.relay_tracks[0].correction(state.utc),"single-pass audio lost tracks or changed forecasts");
    // At 01:04 UTC the next day the new FT8 sender is below its horizon.
    // It cannot be counted just because the receiver sees RS-44.
    SurveyScene missing(s,1797815040.);
    for(int i=0;i<30*8;++i)missing.step();
    const auto& other=missing.state().activity.at(0);
    // Both weak transmissions now fall below -20 dB at the modeled UHF Tsys.
    check(other.in_band_ft4==2&&other.below_minus20_db==2&&!other.in_band_ft8&&
          !other.decoded_ft8,"incorrect visibility or weak-signal accounting");
    SurveyScene rotated(s,1797828720.);
    for(int i=0;i<300*8;++i)rotated.step();
    const auto& pass=rotated.state();
    check(pass.selection.index==1&&pass.locations.size()>3&&pass.ft4>pass.locations.size(),
          "a busy JO-97 pass retained only the three fixed examples or duplicated a grid");
    std::set<std::string> grids;
    CallerPopulation callers(s.site);
    for(const auto& d:pass.locations) {
        check(d.kind==Detection::ft4&&d.qth&&grids.insert(maidenhead4(*d.qth)).second,"duplicate or unverified grid");
        const auto& mode=catalog()[1];
        auto matches=[&](unsigned peer) {
            const auto tx=callers.caller(mode,d.utc,peer).site;
            return d.qth->latitude_deg==std::floor(tx.latitude_deg)+.5&&
                   d.qth->longitude_deg==2*std::floor(tx.longitude_deg/2)+1;
        };
        const auto who=traffic_peer(mode,d.utc);
        check(matches(who)||(concurrent_caller(mode,d.utc)&&matches((who+1)%3)),"grid outside transmitting set");
    }
}
void passive_learning() {
    // Isolated 30 s receiver visits from a single older parent TLE. Only
    // absolute audio measurements and accepted fits persist across visits.
    auto s=setup();
    s.site={30.5129,-97.8187,0};
    s.gain_db=0;s.radius_miles=0;
    s.enabled.assign(catalog().size(),true);
    s.target=0;
    const auto& mode=catalog()[0];
    const auto& orbit=s.orbits.at(mode.norad);
    check(direct_carrier(mode)&&!direct_carrier(catalog()[1])&&!direct_carrier(catalog()[2])&&
          !direct_carrier(catalog()[5])&&!direct_carrier(catalog()[7]),"ineligible reference accepted");
    s.scenario=SpacecraftScenario::reference; // isolate orbital recovery from spin fading
    // The earlier 500 K fixture is about 2.5 dB quieter. Keep both the
    // weaker 0 dBi control and the matched-SNR success/retirement checks.
    for(double t:{1800138450.,1800145260.,1800183570.,1800190350.,1800226290.}) {
        SurveyScene weak(s,t);
        for(int i=0;i<30*8;++i)weak.step();
        s.references=weak.state().references;
        check(weak.state().adjustments.empty(),"insufficient weak beacon data authorized a correction");
    }
    // Three verified moving arcs. Two isolated peaks accepted by the
    // earlier unqualified simulation are no longer supplied to the fit.
    check(s.references[0].passes==3&&s.references[0].samples.size()==21,
          "weak beacon fixture changed its usable pass count");
    s.references.clear();
    s.gain_db=2.5;
    unsigned passes=0;
    for(double t:{1800138450.,1800145260.,1800183570.,1800190350.,1800226290.}) {
        check(listening_reference(mode,orbit,s.site,t)&&!listening_reference(mode,orbit,s.site,t-1)&&
              !listening_reference(mode,orbit,s.site,t+30),"reference schedule is not one approach dwell");
        SurveyScene visit(s,t);
        visit.step();
        const auto& state=visit.state();
        check(state.selection.beacon_tile&&state.selection.index==0,"Listen only left the reference untuned");
        if(passes==4) {
            // Fifth, untouched pass. Only the test compares to generated truth.
            const auto nominal=*orbit.at(t,s.site);
            const auto truth=*adjusted_position(orbit,t,s.site,simulated_orbit_error(orbit,t));
            const auto dial=[&](Position p){return mode.beacon_hz*(1-p.range_rate_km_s/299792.458)-1550;};
            const double oscillator=mode.beacon_hz*1e-6*(.045+.005*std::sin(t/120.));
            check(std::abs(dial(nominal)-dial(truth))>50&&state.beacon_center_hz&&
                  std::abs(state.rx_hz-*state.beacon_center_hz-dial(truth))<5&&
                  std::abs(state.rx_hz+oscillator-dial(truth))<5,
                  "accepted phase or independently learned RX center missed the later pass");
        }
        for(int i=1;i<30*8;++i)visit.step();
        const auto& ref=state.references.at(0);
        check(state.selection.beacon_tile&&ref.passes==++passes&&ref.samples.size()>=3*passes,
              "beacon measurements lost at a session boundary");
        if(passes<4)check(state.adjustments.empty(),"accepted before independent validation");
        else check(state.adjustments.contains(mode.norad),"validated later pass did not retain an improvement");
        if(passes==5)check(ref.result==ReferenceProgress::retained&&
            state.adjustments.at(mode.norad).reference_utc==s.adjustments.at(mode.norad).reference_utc,
            "beaten fit renewed the incumbent");
        s.references=state.references;
        s.adjustments=state.adjustments;
    }
    // Same parent and nominal coordinates. A 5 mi region displaces the
    // physical receiver by about 4 km. The fit which passed after four
    // visits failed the next independent pass. Keep it off the dial.
    s.references.clear();s.adjustments.clear();s.radius_miles=5;
    for(double t:{1800138450.,1800145260.,1800183570.,1800190350.,1800226290.}) {
        SurveyScene visit(s,t);
        for(int i=0;i<30*8;++i)visit.step();
        check(visit.state().adjustments.empty(),"used a poorly validated regional fit");
        s.references=visit.state().references;
    }
    check(s.references[0].passes==5&&s.references[0].result==ReferenceProgress::rejected,
          "failed to challenge the regional fit on the fifth pass");
}
void regional_pass() {
    auto s=setup();
    s.site={30.2672,-97.7431,0};
    s.gain_db=0;s.radius_miles=250;
    s.enabled.assign(catalog().size(),true);
    // The old sweep produced no FT decodes in this two-minute interval.
    // The first dwell now intersects two calls.
    SurveyScene scene(s,1797778980.);
    for(int i=0;i<120*8;++i)scene.step();
    const auto& result=scene.state();
    check(result.selection.index==0&&result.receiver_visible&&result.ft4>=1&&result.ft8==0&&
          !result.locations.empty()&&result.complete_in_band>=1&&result.complete_in_band<result.complete_visible,
          "wide-area RS-44 acquisition or missed-window accounting");
    // AO-73, 22:08:30 UTC. A large signed residual remains after nominal
    // tracking. Both strong transmissions used to yield only power hits.
    SurveyScene fast_drift(s,1797804510.);
    for(int i=0;i<22*8;++i)fast_drift.step();
    const auto& ao=fast_drift.state();
    check(ao.selection.index&&catalog()[*ao.selection.index].norad==39444&&
          ao.complete_in_band==2&&ao.ft4==2&&ao.locations.size()==2,
          "wide-area AO-73 drift recovery");
}
void ordinary_pass() {
    // Austin, actual bundled 20 December 2026 JO-97 geometry, automatic
    // selection. The old ten-minute schedule produced only power here.
    auto s=setup();
    s.site={30.2672,-97.7431,0};
    s.gain_db=0;
    s.enabled.assign(catalog().size(),true);
    SurveyScene scene(s,1797738990.);
    for(int i=0;i<16*8;++i)scene.step();
    const auto& result=scene.state();
    check(result.selection.index==1&&result.ft4>=2&&result.power>0,"ordinary LEO reception");
    check(result.evidence[1]&&result.evidence[1]->kind==Detection::ft4,
          "power overwrote a fresh decode");
    check(result.locations.size()>=2,"lost between-poll decoded stations");
    for(const auto& d:result.locations) {
        check(d.qth.has_value()&&d.kind==Detection::ft4,"unverified map point");
        auto at=[&](double lat,double lon){return d.qth->latitude_deg==lat&&d.qth->longitude_deg==lon;};
        check(at(32.5,-103)||at(29.5,-95)||at(28.5,-107),"grid did not match sender");
    }
}
void caller_scenarios() {
    // Fixed test elements reproduce the Cedar Park passes. Compare the
    // generator's complete in-band FT4 frames before receiver filtering and
    // interference. Receiver decode counts need not increase with power.
    check(SurveySetup{}.ft4_callers==Ft4Callers::mixed,"default caller scenario");
    auto s=setup();
    s.site={30.5129,-97.8187,0};
    s.gain_db=0;s.radius_miles=5;
    constexpr std::array profiles{Ft4Callers::reference,Ft4Callers::mixed,Ft4Callers::strong,Ft4Callers::field};
    for(const auto& [index,start]:{std::pair{0u,1797779040.},
                                   std::pair{1u,1797828720.}}) {
        s.enabled.assign(catalog().size(),false);
        s.enabled[index]=true;s.target=index;
        std::array<RelayActivity,profiles.size()> activity;
        for(unsigned n=0;n<activity.size();++n) {
            s.ft4_callers=profiles[n];
            SurveyScene scene(s,start);
            for(int i=0;i<30*8;++i)scene.step();
            const auto& state=scene.state();
            check(state.selection.index==index&&state.receiver_visible,
                  "caller comparison lost the selected pass");
            activity[n]=state.activity.at(index);
            check(activity[n].peak_ft4_db&&activity[n].in_band_ft4>0,
                  "missing complete in-band FT4 level");
            for(std::size_t j=0;j<state.activity.size();++j)
                if(j!=index)check(!state.activity[j].peak_ft4_db,
                                  "unobserved relay acquired a peak level");
        }
        const auto& ref=activity[0];
        const auto& mixed=activity[1];
        const auto& strong=activity[2];
        const auto& field=activity[3];
        check(field.in_band_ft4==ref.in_band_ft4&&field.in_band_ft8==ref.in_band_ft8&&
              *field.peak_ft4_db>*ref.peak_ft4_db&&*field.peak_ft4_db<*strong.peak_ft4_db,
              "field example did not interpolate at the same opportunities");
        check(ref.in_band_ft4==mixed.in_band_ft4&&ref.in_band_ft4==strong.in_band_ft4&&
              ref.in_band_ft8==mixed.in_band_ft8&&ref.in_band_ft8==strong.in_band_ft8,
              "caller power changed traffic cadence or visibility");
        check(*mixed.peak_ft4_db>*ref.peak_ft4_db+3&&
              *strong.peak_ft4_db>=*mixed.peak_ft4_db&&ref.decoded_ft4>0,
              "strong FT4 scenario did not broaden the reference exposure");
    }
    // AO-73 has no corresponding measured FT4 level. The scenario must
    // leave its actual complete-frame power and traffic unchanged.
    const auto point=s.orbits.at(39444).at(epoch,{});
    check(point.has_value(),"AO-73 comparison orbit unavailable");
    s.site={point->latitude_deg,point->longitude_deg,0};
    s.radius_miles=0;s.aging=false;s.scenario=SpacecraftScenario::reference;
    s.enabled.assign(catalog().size(),false);
    s.enabled[5]=true;s.target=5;
    std::array<RelayActivity,profiles.size()> activity;
    for(unsigned n=0;n<activity.size();++n) {
        s.ft4_callers=profiles[n];
        SurveyScene scene(s,epoch);
        for(int i=0;i<30*8;++i)scene.step();
        activity[n]=scene.state().activity.at(5);
    }
    check(activity[0].peak_ft4_db&&activity[0].in_band_ft4>0&&
          activity[0].peak_ft4_db==activity[1].peak_ft4_db&&
          activity[0].peak_ft4_db==activity[2].peak_ft4_db&&
          activity[0].peak_ft4_db==activity[3].peak_ft4_db&&
          activity[0].in_band_ft4==activity[1].in_band_ft4&&
          activity[0].in_band_ft4==activity[2].in_band_ft4&&
          activity[0].in_band_ft4==activity[3].in_band_ft4,
          "unmeasured AO-73 caller levels changed");
    // Instead compare the same illustrative ground station through two
    // different relay responses. Reuse the native survey and FT4 calendar.
    s.ft4_callers=Ft4Callers::four_watts;
    const auto fixed=[&](RelayGainBasis basis) {
        s.relay_model.gain_basis=basis;
        SurveyScene scene(s,epoch);
        for(int i=0;i<30*8;++i)scene.step();
        return scene.state().activity.at(5);
    };
    const auto standard=fixed(RelayGainBasis::profile),high=fixed(RelayGainBasis::idle_minus12);
    check(standard.peak_ft4_db&&high.peak_ft4_db&&*high.peak_ft4_db>*standard.peak_ft4_db+1&&
          standard.in_band_ft4==activity[0].in_band_ft4&&high.in_band_ft4==standard.in_band_ft4,
          "AO-73 matched caller failed to exercise relay gain at fixed opportunities");
}
void drift() {
    // The only change is along-track error. A direct CW beacon avoids
    // confusing residual uplink motion with downlink prediction error.
    auto s=setup();
    const auto& fo=s.orbits.at(24278);
    const auto overhead=fo.at(epoch+50,{});
    check(overhead.has_value(),"FO-29 fixture unavailable");
    s.site={overhead->latitude_deg,overhead->longitude_deg,0};
    s.radius_miles=0;
    s.operation="beacon";
    s.gain_db=10;
    s.enabled.assign(catalog().size(),false);
    s.enabled[6]=true;
    SurveyScene aged(s,epoch);
    s.aging=false;
    SurveyScene exact(s,epoch);
    const auto offset=simulated_orbit_error(fo,epoch);
    check(std::abs(offset.shift_seconds)>2&&std::abs(offset.shift_seconds)<=12&&
          simulated_orbit_error(fo,fo.epoch_utc()).shift_seconds==0&&
          simulated_orbit_error(s.orbits.at(43700),epoch).shift_seconds==0,
          "age model did not respect epoch or GEO");
    for(int i=0;i<80;++i) {
        aged.step();exact.step();
        check(aged.state().rx_hz==exact.state().rx_hz,"truth leaked into the dial");
    }
    const auto& a=aged.state();
    const auto& b=exact.state();
    check(a.residual_hz_s>1&&std::abs(b.residual_hz_s)<1e-6,"modeled residual slew");
    check(a.power&&b.power&&!a.ft4&&!a.ft8&&a.locations.empty(),"invalid beacon evidence");
    // Measure the spectral ridge in the rendered waterfall, excluding the
    // quiet portions of the keyed waveform. One bin is 7.8125 Hz.
    auto ridge=[](const SurveyState& state,bool tail) {
        check(state.rows.size()>=40,"short beacon waterfall");
        double bins=0;
        int count=0;
        for(std::size_t i=0;i<20;++i) {
            const auto& row=state.rows[tail?state.rows.size()-1-i:i];
            const auto it=std::ranges::max_element(row);
            if(*it>150){bins+=it-row.begin();++count;}
        }
        check(count>=8,"weak beacon fixture");
        return bins/count;
    };
    check(ridge(a,true)-ridge(a,false)>1&&std::abs(ridge(b,true)-ridge(b,false))<.5,
          "aged orbit did not shift the actual waterfall ridge");
}
void aging_cases() {
    const auto all=orbits();
    for(const auto& [id,orbit]:all) {
        const double now=orbit.epoch_utc()+20*86400.;
        const auto early=simulated_orbit_error(orbit,now,OrbitScenario::early);
        const auto late=simulated_orbit_error(orbit,now,OrbitScenario::late);
        check(simulated_orbit_error(orbit,now,OrbitScenario::exact)==Adjustment{}&&
              simulated_orbit_error(orbit,orbit.epoch_utc(),OrbitScenario::late).shift_seconds==0,
              "exact or epoch case added a phase error");
        if(orbit.period_seconds()>7200) {
            check(early==Adjustment{}&&late==Adjustment{},"GEO acquired LEO aging");
            continue;
        }
        const auto before=simulated_orbit_error(orbit,now-1,OrbitScenario::early);
        const auto after=simulated_orbit_error(orbit,now+1,OrbitScenario::early);
        check(early.shift_seconds>0&&early.shift_seconds==-late.shift_seconds&&early.rate==-late.rate&&
              early.shift_seconds<=orbit.period_seconds()*.2&&
              std::abs(early.rate-(after.shift_seconds-before.shift_seconds)*.5)<1.e-8,
              "aged phase or derivative inconsistent");
    }
    const Orbit old("1 62391U 24247Q   26350.23543742  .00050874  00000-0  58631-3 0  9996",
                    "2 62391  44.9702 309.3338 0007739  91.5795 268.5987 15.61206588111617");
    check(std::abs(old.tle_half_ndot()-.00050874)<1e-12&&
          simulated_orbit_error(old,1797827064.,OrbitScenario::early).shift_seconds>42,
          "historical LASARsat short-arc stress missing");
    // A month-old LASARsat parent predicted a below-horizon pass. The
    // physical scenario must be able to put the signal into a different
    // pass window by more than a full receiver bandwidth.
    const Orbit stale("1 62391U 24247Q   26330.25717157  .00036221  00000-0  45761-3 0  9999",
                      "2 62391  44.9705  63.9290 0009694 309.6550  50.3489 15.58918589108497");
    const Site rx{30.5129,-97.8187,0};
    const double t=1797832955.5;
    const auto parent=stale.at(t,rx);
    const auto shifted=adjusted_position(stale,t,rx,simulated_orbit_error(stale,t,OrbitScenario::early));
    check(parent&&shifted&&parent->elevation_deg<0&&shifted->elevation_deg>0&&
          std::abs(parent->range_rate_km_s-shifted->range_rate_km_s)*436925000./299792.458>11000,
          "aged stress missed the observed scale of the 25-day error");
}
void direct_beacon() {
    auto s=setup();
    const auto modes=catalog();
    const auto it=std::ranges::find(modes,62391,&Mode::norad);
    check(it!=modes.end()&&it->beacon_only,"missing LASARsat beacon");
    const auto index=static_cast<std::size_t>(it-modes.begin());
    const double start=260*std::ceil(epoch/260)+.125;
    const auto point=s.orbits.at(62391).at(start,{});
    check(point.has_value(),"LASARsat orbit unavailable");
    s.site={point->latitude_deg,point->longitude_deg,0};
    s.enabled.assign(modes.size(),false);
    s.enabled[index]=true;
    s.target=index;
    s.operation="listen";
    s.aging=false;
    s.scenario=SpacecraftScenario::typical;
    s.radius_miles=0;
    s.gain_db=0; // Direct VHF/UHF receive fixture uses an omnidirectional antenna.
    SurveyScene scene(s,start);
    for(int i=0;i<80;++i)scene.step();
    const auto& state=scene.state();
    check(state.selection.index==index&&state.selection.beacon_tile&&state.receiver_visible&&
          state.rx_hz>436920000&&state.rx_hz<436930000&&state.power&&
          !state.ft4&&!state.ft8&&state.locations.empty()&&state.complete_in_band==0,
          "direct beacon failed to produce receive-only evidence");
    for(int i=80;i<240;++i)scene.step();
    const auto bias=state.references[index].center.bias(state.utc);
    check(bias&&std::abs(*bias-290)<12,"LASARsat moving beacon did not teach the observed-scale offset");
    s.references=state.references;
    SurveyScene revisit(s,start+35);
    revisit.step();
    check(revisit.state().beacon_center_hz==bias&&revisit.state().adjustments.empty(),
          "beacon centering unavailable on revisit or promoted to orbital fit");
    // A manually moved receive window is useful for activity monitoring,
    // but is not a calibrated dial and must never teach the tracker.
    s.references.clear();
    s.trims.set(*it,{{850.},0.});
    SurveyScene manual(s,start);
    for(int i=0;i<240;++i)manual.step();
    const auto& observed=manual.state();
    check(observed.receiver_visible&&observed.power&&
          !observed.references[index].center.bias(observed.utc)&&observed.adjustments.empty(),
          "manual beacon trim lost activity or contaminated passive fitting");
}
void displaced_beacon() {
    auto s=setup();
    const auto modes=catalog();
    const auto it=std::ranges::find(modes,44909,&Mode::norad);
    check(it!=modes.end(),"RS-44 fixture missing");
    const auto index=static_cast<std::size_t>(it-modes.begin());
    // Start on the field-hypothesis dwell, with the same geometric orbit
    // and tuning in both runs. Only the generated beacon RF differs.
    const double start=120*std::ceil(epoch/120)+.125;
    const auto point=s.orbits.at(44909).at(start,{});
    check(point.has_value(),"RS-44 orbit unavailable");
    s.site={point->latitude_deg,point->longitude_deg,0};
    s.enabled.assign(modes.size(),false);
    s.enabled[index]=true;
    s.target=index;
    s.operation="beacon";
    s.aging=false;
    s.radius_miles=0;
    s.gain_db=20;
    s.scenario=SpacecraftScenario::typical;
    // Survey calibration moves only the listening dial. A relay trim
    // must not be added to the direct beacon or to generated truth.
    auto listening=s;
    listening.operation="listen";
    SurveyScene nominal(listening,start);
    listening.trims.set(*it,{{-1900.},125.});
    SurveyScene calibrated(listening,start);
    nominal.step();calibrated.step();
    check(!nominal.state().selection.beacon_tile&&nominal.state().rx_hz>0&&
          std::abs(calibrated.state().rx_hz-nominal.state().rx_hz-700.)<.03,
          "RS-44 simulated Listen applied the reference twice or ignored the selected RX trim");
    SurveyScene typical(s,start);
    s.trims=listening.trims;
    s.scenario=SpacecraftScenario::stressed;
    SurveyScene stressed(s,start);
    for(int i=0;i<160;++i) {
        typical.step();stressed.step();
        check(typical.state().rx_hz==stressed.state().rx_hz,"beacon truth leaked into tuning");
    }
    const auto ridge=[](const SurveyState& state) {
        double sum=0;
        unsigned count=0;
        for(const auto& row:state.rows) {
            const auto peak=std::ranges::max_element(row);
            if(*peak>150) {sum+=peak-row.begin();++count;}
        }
        check(count>=8,"RS-44 displaced beacon absent from waterfall");
        return sum/count;
    };
    // The 703 Hz separation is visible at 7.8125 Hz per FFT bin.
    check(std::abs((ridge(typical.state())-ridge(stressed.state()))*7.8125-703)<60,
          "RS-44 simulated beacon offsets did not reach the audio");
}
void fm_receive() {
    const auto modes=catalog();
    for(const int id:{27607,25544}) {
        const auto it=std::ranges::find(modes,id,&Mode::norad);
        check(it!=modes.end()&&it->fm_only,"missing FM receive target");
        const auto index=static_cast<std::size_t>(it-modes.begin());
        auto s=setup();
        const double start=180*std::ceil((epoch+id%83)/180)-id%83+1.;
        const auto point=s.orbits.at(id).at(start,{});
        check(point.has_value(),"FM orbit unavailable");
        s.site={point->latitude_deg,point->longitude_deg,0};
        s.enabled.assign(modes.size(),false);
        s.enabled[index]=true;
        s.target=index;
        s.operation="listen";
        s.aging=false;
        s.gain_db=0;
        SurveyScene scene(s,start);
        for(int i=0;i<80;++i)scene.step();
        const auto& state=scene.state();
        check(state.selection.index==index&&!state.selection.beacon_tile&&state.receiver_visible&&
              state.rx_hz>it->downlink_hz-15000&&state.rx_hz<it->downlink_hz+15000&&
              state.power&&!state.ft4&&!state.ft8&&state.locations.empty()&&
              !state.complete_in_band&&state.references[index].samples.empty()&&
              !state.relay_tracks[index].samples(),
              "FM receive target produced no power or false linear/beacon evidence");
        const Candidate mixed[]={{index,30,0},{0,-20,0}};
        const auto selected=select_window(mixed,80,true,{},0);
        check(selected.index==index&&!selected.beacon_tile,"below-horizon relay blocked FM scan");
        const Candidate relay[]={{index,30,0},{0,15,0}};
        check(select_window(relay,start,false,{},0).index==0&&
              select_window(relay,120,true,{},0).index==0,
              "FM target displaced an available linear relay");
    }
}
void retune() {
    auto s=setup();
    s.operation="scan";
    SurveyScene scene(s,epoch+38);
    for(int i=0;i<16;++i)scene.step();
    const auto before=scene.state();
    scene.step();
    const auto& after=scene.state();
    check(!before.rows.empty()&&std::abs(before.rx_hz-after.rx_hz)>1000,"retune fixture");
    SpectrumRow separator;
    separator.fill(160);
    check(after.rows.size()>before.rows.size()&&
          std::equal(before.rows.begin(),before.rows.end(),after.rows.begin())&&
          after.rows[before.rows.size()]==separator,"retune dropped old spectrum or separator");
}
void horizon() {
    auto s=setup();
    s.site.latitude_deg=-s.site.latitude_deg;
    s.site.longitude_deg=std::remainder(s.site.longitude_deg+180.,360.);
    SurveyScene below(s,epoch);
    for(int i=0;i<16;++i)below.step();
    check(!below.state().selection.index&&below.state().rows.empty(),
          "automatic listen selected below horizon");
    s.operation="scan";
    SurveyScene scan(s,epoch);
    for(int i=0;i<16;++i)scan.step();
    check(scan.state().selection.index==2&&scan.state().rx_hz>0,
          "scan did not search below horizon");
    check(!scan.state().ft4&&!scan.state().ft8&&!scan.state().power,
          "invisible satellite injected evidence");
    s.enabled[2]=false;
    SurveyScene disabled(s,epoch);
    disabled.step();
    check(!disabled.state().selection.index,"disabled satellite selected");
}
void threaded() {
    using namespace std::chrono;
    const auto s=setup();
    {
        SurveySimulation realtime(s,epoch),accelerated(s,epoch);
        const auto deadline=steady_clock::now()+seconds(30);
        SurveyState a,b;
        // Feed equivalent elapsed-time budgets through both decoder-bank
        // boundaries, checking the published results every simulated second.
        for(int second=1;second<=32;++second) {
            realtime.advance(1,1);
            accelerated.advance(.001,1000);
            const double until=epoch+second;
            do {
                a=realtime.advance(0,1);
                b=accelerated.advance(0,1000);
                check(a.error.empty()&&b.error.empty(),"simulation worker failed");
                if(a.utc==until&&b.utc==until)break;
                std::this_thread::sleep_for(milliseconds(5));
            } while(steady_clock::now()<deadline);
            check(a.utc==until&&b.utc==until,"equivalent budgets did not finish");
            check(a.selection.index==b.selection.index&&a.rx_hz==b.rx_hz&&
                  a.ft4==b.ft4&&a.ft8==b.ft8&&a.power==b.power&&a.rows==b.rows,
                  "speed changed simulated observations");
        }
        check(a.ft4&&a.ft8,"equivalent clocks did not deliver both FT modes");
    }
    // The worker is asynchronous. Poll with a deadline, without adding
    // simulated time; 0.04 wall seconds requests 40 simulated seconds.
    SurveySimulation simulation(s,epoch);
    const auto initial=simulation.advance(0,1000);
    check(initial.utc==epoch,"worker advanced without a budget");
    simulation.advance(.04,1000);
    const auto deadline=steady_clock::now()+seconds(30);
    SurveyState state;
    do {
        state=simulation.advance(0,1000);
        check(state.error.empty(),"simulation worker failed");
        if(state.utc>=epoch+40)break;
        std::this_thread::sleep_for(milliseconds(5));
    } while(steady_clock::now()<deadline);
    check(state.utc==epoch+40,"worker did not reach requested budget");
    check(state.ft4>0&&state.ft8>0,"worker skipped decoded traffic");
    const auto ceiling=epoch+42.124;
    simulation.advance(.1,1000,ceiling);
    do {
        state=simulation.advance(0,1000,ceiling);
        if(state.utc>=epoch+42)break;
        std::this_thread::sleep_for(milliseconds(5));
    } while(steady_clock::now()<deadline);
    check(state.utc==epoch+42&&state.error.empty(),"worker exceeded the path boundary");
    check(simulation.advance(.1,1000,epoch+40).utc==epoch+42,"late ceiling rewound observations");
    simulation.advance(.001,1000);
    do {
        state=simulation.advance(0,1000);
        if(state.utc>=epoch+43)break;
        std::this_thread::sleep_for(milliseconds(5));
    } while(steady_clock::now()<deadline);
    check(state.utc==epoch+43,"worker retained budget past the path boundary");
    // Destructor also cancels a pending accelerated interval.
    {
        SurveySimulation cancelled(s,epoch);
        cancelled.advance(1,1000);
    }
}
}
int main() {
    try {
        selection();
        ft_hold();
        intensive_windows();
        aging_cases();
        direct_beacon();
        displaced_beacon();
        fm_receive();
        grid_history();
        scene();
        cedar_park_pass();
        passive_learning();
        ordinary_pass();
        caller_scenarios();
        regional_pass();
        drift();
        retune();
        horizon();
        threaded();
        std::cout<<"Satellite simulation checks passed\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
