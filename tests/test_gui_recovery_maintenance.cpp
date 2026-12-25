#include "../src/gui/recovery/run.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace datapump;
using namespace gui::recovery_ui;
using Tracks=std::map<int,Acquisition>;
constexpr double start=1798070400.;
constexpr satellite::Site station{30.503322,-97.801092,275};
constexpr std::uint64_t receiver=12345;
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
unsigned target(int id) {
    const auto modes=satellite::catalog();
    const auto it=std::ranges::find(modes,id,&satellite::Mode::norad);
    check(it!=modes.end(),"Missing test relay");
    return it-modes.begin();
}

void boundaries() {
    Settings s;
    s.live=true;s.maintain=true;s.sky.site=station;
    Maintenance session;
    Tracks bank;
    bank.try_emplace(44881,target(44881),station);
    session.remember(s,0,start,bank);
    check(session.tracks.empty(),"Live checkpoint without a receiver");
    session.remember(s,receiver,start,bank);
    check(session.matches(s,receiver,start+1.),"Same receiver and site should match");
    check(!session.matches(s,0,start+1.)&&!session.matches(s,receiver+1,start+1.),
          "Checkpoint accepted a missing or different receiver");
    check(!session.matches(s,receiver,start-1.)&&!session.matches(s,receiver,start+arc_history_seconds+1.),
          "Clock rollback or stale checkpoint accepted");
    auto moved=s;
    moved.sky.site.longitude_deg+=.01;
    check(!session.matches(moved,receiver,start+1.),"Different station accepted");
    auto wider=s;
    ++wider.seed.radius_miles;
    check(!session.matches(wider,receiver,start+1.),"Changed site radius accepted");
    auto sim=s;
    sim.live=false;sim.scenario=Scenario::cold_fixed;
    check(!session.matches(sim,receiver,start+1.),"Live state entered simulation");
    bank.clear();
    bank.try_emplace(43803,target(43803),station);
    session.remember(s,receiver,start+1.,bank);
    check(session.tracks.contains(44881)&&session.tracks.contains(43803),
          "Changing the monitored relay discarded an unselected track");
    bank.clear();
    bank.try_emplace(43803,target(43803),station);
    session.remember(sim,0,start,bank);
    check(!session.tracks.contains(44881)&&session.matches(sim,0,start)&&
          !session.matches(s,receiver,start+1.),"Simulation inherited real observations");
    auto altered=sim;
    altered.scenario=Scenario::cold_moved;
    check(!session.matches(altered,0,start),"Simulated orbit changed");
    altered=sim;altered.antenna=Antenna::random;
    check(!session.matches(altered,0,start),"Simulated antenna changed");
    altered=sim;altered.watts+=1.;
    check(!session.matches(altered,0,start),"Simulated remote station changed");
}

void refinement() {
    // An operator starts an ordinary run, stops after confirmation and
    // then opts in to maintenance. Only later RF samples can judge a refit.
    constexpr int id=44881;
    const auto mode=target(id);
    const auto ref=ft_center(mode);
    const auto elem=satellite::builtin_elements().at(id);
    satellite::Orbit truth(elem.line1,elem.line2);
    auto passes=satellite::predict_passes(truth,station,start,4.*86400.,{},5.);
    std::erase_if(passes,[](const auto& p){return p.peak_elevation_deg<12.;});
    check(passes.size()>=7,"Need multiple separated TO-108 passes");
    auto feed=[&](Acquisition& a,unsigned i,bool testing,double bias) {
        for(int k=-4;k<=4;++k) {
            const double utc=passes[i].peak_utc+15.*k;
            const auto pos=truth.at(utc,station);
            const double f=ref*(1.-pos->range_rate_km_s/299792.458)+bias;
            const legacy::Ft4Evidence hit{utc,f,0.,87,1,"CQ K1ABC FN42"};
            a.observe(mode,{&hit,1},testing);
        }
        a.advance(passes[i].peak_utc+1300.,{});
    };
    Tracks bank;
    auto& track=bank.try_emplace(id,mode,station).first->second;
    unsigned i=0;
    while(!track.preferred().best()&&i<5)feed(track,i++,false,20.);
    check(track.preferred().best(),"Initial fit failed");
    feed(track,i++,true,65.);
    const auto& fit=track.preferred();
    check(fit.best()&&fit.progress().checked==1&&!fit.progress().pending_utc,
          "Ordinary recovery continued fitting after confirmation");
    const auto saved=fit.best()->orbit;
    const auto saved_utc=fit.progress().verified_utc;
    // Exercise the production worker boundary too. The very first report
    // must use the restored scene clock and model, before any new audio.
    {
        auto checkpoint=bank;
        Maintenance context;
        Settings sim;
        sim.scenario=Scenario::cold;sim.sky.site=station;sim.targets={mode};
        sim.maintain=true;sim.maintenance=&context;
        context.remember(sim,0,saved_utc,checkpoint);
        Budget budget;
        std::stop_source stop;
        bool resumed_run=false;
        run(sim,{},budget,stop.get_token(),[&](const Report& r) {
            check(r.simulated_utc==saved_utc&&r.recovered.at(id).same_propagator(saved)&&
                  r.cold.at(mode).checked&&!r.learned,"Worker lost the resumed model or scene clock");
            resumed_run=true;
            stop.request_stop();
        });
        check(resumed_run&&context.tracks.contains(id)&&context.tracks.at(id).preferred().best(),
              "Stopping the maintenance worker discarded its track");
    }
    Settings s;s.live=true;s.sky.site=station;
    Maintenance session;
    session.remember(s,receiver,saved_utc,bank);
    Tracks restored;
    auto& resumed=restored.try_emplace(id,mode,station).first->second;
    session.resume(s,receiver,saved_utc+1.,restored);
    check(!resumed.preferred().best(),"Resumed without opting in");
    s.maintain=true;
    session.resume(s,receiver+1,saved_utc+1.,restored);
    check(!resumed.preferred().best(),"Restored a different receiver's fit");
    session.resume(s,receiver,saved_utc+1.,restored);
    resumed.advance(saved_utc+1.,{});
    const auto& original=resumed.preferred();
    check(original.best()&&saved.same_propagator(original.best()->orbit)&&
          original.progress().pending_utc>saved_utc&&original.progress().verified_utc==saved_utc&&
          !original.progress().updates,"Refit supplanted verified prediction without a holdout");
    const auto pending=original.progress().pending_utc;
    auto reverted=resumed;
    feed(reverted,i,true,20.);
    const auto& stable=reverted.preferred();
    check(stable.best()&&saved.same_propagator(stable.best()->orbit)&&
          stable.progress().declined==1&&!stable.progress().updates,
          "Worse proposal replaced verified prediction");
    feed(resumed,i,true,65.);
    const auto& improved=resumed.preferred();
    check(improved.best()&&!saved.same_propagator(improved.best()->orbit)&&
          improved.progress().updates==1&&improved.progress().frozen_utc==pending&&
          improved.progress().verified_utc>pending&&improved.progress().worst_hz<45.,
          "Better prediction failed its later independent check");
    std::cout<<"TO-108 resumed · one update accepted, one declined · updated worst "
             <<improved.progress().worst_hz<<" Hz\n";
}
}

int main() try {
    boundaries();
    refinement();
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
