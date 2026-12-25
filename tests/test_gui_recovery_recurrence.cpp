#include "../src/gui/recovery/recurrence.hpp"
#include "../src/gui/recovery/plan.hpp"
#include "../src/gui/recovery/simulation.hpp"
#include "../src/gui/recovery/tracker.hpp"
#include "datapump/satellite/catalog.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using datapump::gui::recovery_ui::Recurrence;
using Hit=datapump::legacy::Ft4Evidence;
constexpr double start=1798070400.,rf=435616700.,period=103*60.;
void check(bool ok,const char* reason) {if(!ok)throw std::runtime_error(reason);}
void arc(Recurrence& r,double t,double hz=rf,unsigned observations=1) {
    // Visit order and multiple hypotheses in the same slot do not supply
    // independent support for another pass.
    const std::array hits{Hit{t+7.5,hz-40,-11,87,observations,"CQ K1ABC FN42"},
                          Hit{t,hz+40,-10,87,observations,"CQ K2ABC FN43"},
                          Hit{t+.1,hz+1300,180,87,observations,"CQ K3ABC FN44"}};
    r.observe(0,hits);
}
void normal() {
    Recurrence r;
    arc(r,start);
    arc(r,start+period-45);
    arc(r,start+period*2+15);
    check(!r.hint(0,start+period*3),"Training evidence steered without holdout");
    arc(r,start+3*period+30,rf+220);
    const double next=start+4*period;
    check(!r.hint(0,next-900),"Early cue");
    const auto f=r.hint(0,next);
    check(f&&std::abs(*f-rf)<1,"Missing or biased local frequency");
    check(r.summary(0,next).find("possible")!=std::string::npos,"Missing window preview");
    check(!r.hint(0,next+period)&&!r.hint(1,next),"Stale or cross-target hint");
    check(!r.hint(0,start+2*period),"Clock rewound");
    r.clear();
    check(!r.hint(0,next),"Site reset retained listening history");
}
void intervals() {
    Recurrence daily,skipped,outlier;
    constexpr double day=1432*60.;
    for(int i:{0,1,2,3})arc(daily,start+i*day);
    check(daily.hint(0,start+4*day).has_value(),"Long local cadence failed");
    for(int i:{0,1,3,5})arc(skipped,start+i*period);
    check(skipped.hint(0,start+6*period).has_value(),"Missing passes broke a supported fit");
    for(int i:{0,1,2})arc(outlier,start+i*period);
    arc(outlier,start+period*3,rf+4000);
    check(!outlier.hint(0,start+4*period),"Disagreeing held-out RF accepted");
    arc(outlier,start+4*period);
    check(outlier.hint(0,start+5*period).has_value(),"One outlier poisoned a later independent check");
}
void interrupted() {
    using namespace datapump::gui::recovery_ui;
    const auto modes=datapump::satellite::catalog();
    const auto id=unsigned(std::ranges::find(modes,44881,&datapump::satellite::Mode::norad)-modes.begin());
    check(id<modes.size(),"TO-108 absent");
    // Matched synthetic geometry and gate phase, fresh noise and a
    // cold receiver in every arc. No parent orbit or caller supplied.
    constexpr double repeat=105.*60.;
    Recurrence local,recycled,conflict;
    unsigned verified=0;
    for(int arc=0;arc<4;++arc) {
        Search search({id},Bands::amateur,30.,17);
        Tracker tracks;
        datapump::legacy::Ft4Recovery receiver;
        const double opening=start+arc*repeat;
        unsigned joined=0;
        for(int i=0;i<6;++i) {
            const auto t=opening+i*15.;
            const auto hint=tracks.predict(id,t+7.5);
            const auto visit=search.next(NAN,hint?std::optional(hint->tone0_hz):std::nullopt);
            const auto audio=simulate(id,Scenario::intermittent,Antenna::omni,150.,t,visit.dial_hz,1);
            const auto hits=receiver.analyze(audio.pcm,t,visit.dial_hz,id);
            tracks.observe(id,hits);
            search.complete(visit,tracks.predict(id,t+22.5).has_value());
            for(auto hit:hits) {
                if(hit.message.empty()||hit.observations<2)continue;
                check(hit.first_utc>=opening&&hit.utc-hit.first_utc<=Hit::maximum_span,
                      "unbounded joined support");
                ++joined;
                local.observe(id,{&hit,1});
                local.observe(id,{&hit,1}); // replay cannot manufacture an arc
                auto bad=hit;
                if(arc==3)bad.first_utc-=repeat;
                recycled.observe(id,{&bad,1});
                if(arc==3) {hit.first_rf_hz+=4000;hit.rf_hz+=4000;}
                conflict.observe(id,{&hit,1});
            }
        }
        check(joined>0,"no checked TO-108 joins on this arc");
        verified+=joined;
        if(arc<3)check(!local.hint(id,opening+repeat),"joined evidence bypassed later validation");
    }
    const auto next=start+4*repeat+30.;
    std::cout<<"TO-108 · "<<verified<<" checked joins · "<<local.summary(id,next)<<'\n';
    check(local.hint(id,next).has_value(),"four independent interrupted passes produced no revisit");
    check(!recycled.hint(id,next)&&!conflict.hint(id,next),"recycled or contradictory holdout accepted");
    // Freeze the forecast. Give a fifth cold receiver only its predicted
    // RF and time window. No carrier from the simulator, previous DATA
    // or known text may help acquire the independent fifth pass.
    datapump::legacy::Ft4Recovery fifth;
    const auto dial=std::round(*local.hint(id,next))-1500.;
    unsigned recovered=0;
    for(int i=0;i<6;++i) {
        const auto t=next-30.+i*15.;
        check(local.hint(id,t).has_value(),"left the predicted listening window");
        const auto audio=simulate(id,Scenario::intermittent,Antenna::omni,150.,t,dial,1);
        for(const auto& e:fifth.analyze(audio.pcm,t,dial,id))if(!e.message.empty()) {
            check(e.message=="CQ W2XYZ EM10"||e.message=="CQ K1ABC FN42","false fifth-pass decode");
            if(e.observations>1)++recovered;
        }
    }
    check(recovered>0,"fresh receiver missed the next predicted interrupted pass");
    std::cout<<"Fifth pass · "<<recovered<<" checked joins at fixed forecast dial\n";
}
void negatives() {
    Recurrence alias,continuous,partials,singles,irregular,gap,invalid;
    constexpr double unit=65*60.;
    for(int i:{0,2,3,6,12})arc(alias,start+i*unit);
    // 0,2,6 supports 130 min while 0,3,6 supports 195 min. A later
    // observation matching both cannot resolve their next opening.
    check(!alias.hint(0,start+14*unit)&&!alias.hint(0,start+15*unit)&&
          alias.summary(0,start+14*unit).find("no unique")!=std::string::npos,"Harmonic ambiguity");
    for(unsigned j=0;j<120;++j)arc(continuous,start+j*360.);
    check(!continuous.hint(0,start+8*period),"Continuous activity became passes");
    for(int i=0;i<5;++i) {
        const double t=start+i*period;
        arc(partials,t,rf,2);
        const std::array lone{Hit{t,rf,0,87,1,"CQ K1ABC FN42"},Hit{t+.04,rf,0,87,1,"CQ K1ABC FN42"}};
        singles.observe(0,lone);
        const std::array bad{Hit{t,NAN,0,87,1,"CQ BAD"},Hit{t+7.5,rf,NAN,87,1,"CQ BAD"},
                             Hit{t+15,rf,5,20,1,""},Hit{t+22.5,rf,0,87,0,"CQ BAD"}};
        invalid.observe(0,bad);
    }
    const double next=start+5*period;
    check(!invalid.hint(0,next)&&!singles.hint(0,next)&&!partials.hint(0,next),"Unqualified evidence steered");
    check(!invalid.hint(77,NAN),"Invalid target");
    for(int i:{0,1,2}) {arc(irregular,start+i*period);arc(gap,start+i*period);}
    arc(irregular,start+3*period+950.);
    arc(gap,start+7*period);
    check(!irregular.hint(0,start+4*period)&&!gap.hint(0,start+8*period),"Missed holdout or long extrapolation");
}
void multisite_and_ft8() {
    using namespace datapump::gui::recovery_ui;
    constexpr double cadence=103*60.;
    Recurrence r;
    for(int i=0;i<4;++i) {
        const double t=start+i*cadence;
        std::array<Hit,4> hits{
            Hit{t,rf+25,-6.7,58,1,"CQ K1ABC EM10"},
            Hit{t+15,rf-25,-6.7,58,1,"CQ K1ABC EM10"},
            Hit{t,rf+2200,-8.,58,1,"CQ K1ABC EM10"},
            Hit{t+15,rf+2140,-8.,58,1,"CQ K1ABC EM10"}};
        for(auto& h:hits)h.ft8=true; // Two same-call sites, same FT8 message.
        r.observe(0,hits);
    }
    const auto next=start+4*cadence;
    const auto hint=r.hint(0,next);
    check(hint&&(*hint<rf+500||*hint>rf+1700),
          "same-call, different-site FT8 histories were averaged into a false frequency");
    r.clear();
    std::array<Hit,1> cross{Hit{start,rf,0,46,2,"CQ K1ABC EM10"}};
    cross[0].path_consistent=false;
    r.observe(0,cross);
    check(!r.hint(0,start+20*60.),"payload-only cross-site join created a local activity arc");

    Recurrence both;
    for(int i=0;i<4;++i) {
        const double t=start+i*cadence;
        Hit a{t,rf,-6.7,87,1,"CQ K1ABC EM10"};
        Hit a2{t+7.5,rf-50,-6.7,87,1,"CQ K1ABC EM10"};
        Hit b{t,rf+1800,-8,58,1,"CQ K1ABC EM10"};b.ft8=true;
        Hit b2{t+15,rf+1680,-8,58,1,"CQ K1ABC EM10"};b2.ft8=true;
        both.observe(0,{&a,1});both.observe(0,{&a2,1});
        both.observe(0,{&b,1});both.observe(0,{&b2,1});
    }
    const auto mixed=both.hint(0,next);
    check(mixed.has_value()&&std::abs(*mixed-rf)<500,
          "FT8 traffic displaced a separate FT4 recurrent-frequency history");
}
}
int main() {
    try {normal();intervals();negatives();interrupted();multisite_and_ft8();}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
