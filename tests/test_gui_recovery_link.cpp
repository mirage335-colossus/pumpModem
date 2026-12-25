#include "../src/gui/recovery/plan.hpp"
#include "../src/gui/recovery/simulation.hpp"
#include "../src/gui/recovery/tracker.hpp"
#include "datapump/satellite/catalog.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace datapump::gui::recovery_ui;

namespace {
constexpr double epoch=1798070400.;
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
unsigned target(int norad) {
    const auto modes=datapump::satellite::catalog();
    for(unsigned i=0;i<modes.size();++i)if(modes[i].norad==norad)return i;
    throw std::runtime_error("Missing simulation target");
}
struct Run {
    unsigned decoded=0,fragments=0,joins=0,combined=0,other=0,local=0;
    unsigned forecasts=0,held_out=0,validated=0,reacquired=0;
    double largest_error=0.;
};
Run exercise(unsigned id,Scenario scenario,Antenna antenna,double watts,unsigned visits) {
    // Each run starts blind. Only the receiving planner chooses the dial.
    // The synthetic channel's diagnostics never reach the receiver or tracker.
    Search search({id},Bands::amateur,30.,17);
    datapump::legacy::Ft4Recovery receiver;
    Tracker tracks;
    Run run;
    for(unsigned i=0;i<visits;++i) {
        const bool later=scenario==Scenario::stable&&i>=2;
        const double utc=epoch+15*i+(later?5400.:0.);
        if(later&&i==2) {
            // As in the live loop on a discontinuous capture, drop the
            // old history. A later pass has to be acquired independently.
            check(!tracks.predict(id,utc),"expired local trajectory reached the next pass");
            receiver.reset();
            tracks.clear();
        }
        const auto predicted=tracks.predict(id,utc+7.5);
        const auto visit=search.next(std::numeric_limits<double>::quiet_NaN(),
                                     predicted?std::optional(predicted->tone0_hz):std::nullopt);
        const auto pcm=simulate(id,scenario,antenna,watts,utc,visit.dial_hz,1).pcm;
        const auto hits=receiver.analyze(pcm,utc,visit.dial_hz,id);
        if(visit.kind==VisitKind::follow)++run.forecasts;
        bool seen[2]={};
        for(const auto& hit:hits) {
            check(std::isfinite(hit.utc)&&std::isfinite(hit.rf_hz)&&std::isfinite(hit.drift_hz_s),
                  "detector emitted nonfinite evidence");
            if(hit.observations>1)++run.joins;
            if(hit.message.empty()) {++run.fragments;continue;}
            // Score decoded text against the fixture only after detection.
            if(scenario==Scenario::interference&&hit.message=="CQ N3DEF CM87") {
                ++run.local;
                continue;
            }
            const auto slot=std::llround((hit.utc-utc)/7.5);
            if(slot<0||slot>=2||hit.message!=(slot?"CQ W2XYZ EM10":"CQ K1ABC FN42")) {
                ++run.other;
                continue;
            }
            if(seen[slot])continue;
            seen[slot]=true;
            ++run.decoded;
            if(later)++run.reacquired;
            if(hit.observations>1)++run.combined;
            // Check a new frame against a forecast frozen before this
            // visit. Combined evidence is not an independent validation.
            const auto prior=tracks.predict(id,hit.utc);
            if(prior&&hit.observations==1) {
                const double error=std::abs(hit.rf_hz-prior->tone0_hz);
                run.largest_error=std::max(error,run.largest_error);
                if(error<=prior->error_hz)++run.held_out;
            }
        }
        tracks.observe(id,hits);
        search.complete(visit,tracks.predict(id,utc+22.5).has_value());
        if(const auto next=tracks.predict(id,utc+15.))
            run.validated=std::max(run.validated,next->validations);
    }
    constexpr const char* scenarios[]={"stable","displaced","periodic","random","silent","collision"};
    constexpr const char* antennas[]={"omni","fixed","random"};
    std::cout<<datapump::satellite::catalog()[id].name<<' '<<scenarios[int(scenario)]
             <<' '<<antennas[int(antenna)]<<' '<<watts<<" W"
             <<" decodes "<<run.decoded<<" fragments "<<run.fragments<<" joined "<<run.joins
             <<" combined decodes "<<run.combined<<" local "<<run.local<<" other "<<run.other
             <<" follow "<<run.forecasts
             <<" held-out "<<run.held_out<<" validated "<<run.validated
             <<" max error "<<run.largest_error<<" Hz reacquired "<<run.reacquired<<std::endl;
    return run;
}
}

int main() {
    const auto stable=exercise(target(44909),Scenario::stable,Antenna::omni,50,7);
    const auto silence=exercise(target(43803),Scenario::silent,Antenna::omni,50,4);
    const auto distant=exercise(target(44909),Scenario::displaced,Antenna::omni,1500,1);
    const auto collision=exercise(target(43803),Scenario::interference,Antenna::omni,50,2);
    check(stable.decoded-stable.reacquired==4&&stable.reacquired>=2&&stable.forecasts&&
          stable.held_out>=2&&stable.validated>=1&&stable.largest_error<1./.048&&!stable.other,
          "stable blind acquisition, forecast within one tone or reacquisition failed");
    check(!silence.decoded&&!silence.validated&&!silence.other&&
          !silence.forecasts&&!distant.decoded&&!distant.validated&&!distant.other,
          "filtered noise or an out-of-band signal caused a false decode or follow");
    check(collision.decoded&&!collision.other,"colliding callers lost or falsely decoded");

    // Matched outage and noise draws across all powers and antennas. This
    // is a conditional regression, not 18 independent reliability trials.
    for(auto scenario:{Scenario::intermittent,Scenario::random}) {
        unsigned successes=0,joined=0,unexpected=0;
        bool omni_join=false,fixed_join=false;
        for(auto antenna:{Antenna::omni,Antenna::fixed,Antenna::random})
            for(double watts:{50.,150.,1500.}) {
                const auto run=exercise(target(44881),scenario,antenna,watts,6);
                successes+=run.decoded>0;
                joined+=run.combined>0;
                if(run.combined&&antenna==Antenna::omni)omni_join=true;
                if(run.combined&&antenna==Antenna::fixed)fixed_join=true;
                unexpected+=run.other;
            }
        std::cout<<"TO-108 "<<(scenario==Scenario::random?"random":"periodic")
                 <<" · decoded "<<successes<<"/9 · combined "<<joined<<"/9\n";
        check(!unexpected,"interrupted link produced a wrong message or slot");
        check(omni_join&&fixed_join&&joined>=4,
              "insufficient codeword recovery from overlapping interrupted FT4 bursts");
    }
}
