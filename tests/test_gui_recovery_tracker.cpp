#include "../src/gui/recovery/tracker.hpp"

#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using datapump::legacy::Ft4Evidence;
using datapump::gui::recovery_ui::Tracker;

namespace {
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
constexpr double epoch=1798070400.731; // No assumption of aligned station UTC.
constexpr double rf=145925000.;
double arc(double t) {return rf+19500.-35.*t+.15*t*t;}
Ft4Evidence sample(double t,bool full=true) {
    return {epoch+t,arc(t),-35.+.3*t,full?87u:26u,1,full?"CQ K1ABC FN42":""};
}
void feed(Tracker& tracker,Ft4Evidence hit) {
    tracker.observe(7,{&hit,1});
}
void extrapolation() {
    Tracker tracker;
    const std::array mixed{sample(7.5,false),sample(0,false),sample(0,false)};
    tracker.observe(7,mixed);
    auto next=tracker.predict(7,epoch+15);
    check(next&&next->bursts==2&&!next->validations&&std::abs(next->tone0_hz-arc(15))<.01,
          "two sparse, out-of-order fragments failed to guide the next listening window");
    auto assembled=sample(15);
    assembled.observations=3;
    feed(tracker,assembled);
    next=tracker.predict(7,epoch+22.5);
    check(next&&next->bursts==3&&!next->validations,"combined copy supplied its own validation");
    feed(tracker,sample(22.5));
    feed(tracker,sample(22.5));
    const auto v=tracker.predict(7,epoch+37.5);
    check(v&&v->bursts==4&&v->validations==1&&std::abs(v->tone0_hz-arc(37.5))<.1&&
          std::abs(v->drift_hz_s-(-35.+.3*37.5))<.1,"held-out forecast, curvature or duplicate handling");
    check(v->error_hz>tracker.predict(7,epoch+23)->error_hz,"prediction age did not increase error");
    check(!tracker.predict(7,epoch+500)&&!tracker.predict(6,epoch+37.5),"stale or cross-satellite reuse");
    tracker.clear();
    check(!tracker.predict(7,epoch+37.5),"clear did not erase predictions");
}
void alternatives() {
    Tracker tracker;
    for(int i=0;i<4;++i)feed(tracker,sample(7.5*i));
    auto jumped=sample(30);
    jumped.rf_hz+=2600;
    jumped.drift_hz_s=0;
    feed(tracker,jumped);
    auto v=tracker.predict(7,epoch+31);
    check(v&&std::abs(v->tone0_hz-arc(31))<1&&v->validations==2,
          "a conflicting carrier replaced an established track");
    for(unsigned i=1;i<=6;++i) {
        jumped.utc=epoch+30.+i*7.5;
        feed(tracker,jumped);
    }
    v=tracker.predict(7,epoch+83);
    check(v&&std::abs(v->tone0_hz-jumped.rf_hz)<1.&&v->validations>=3,
          "repeated offset did not form an independent reacquisition");
    tracker.clear();
    // With no measured in-frame rate, the second observation must
    // establish a secant. The next independent observation tests it.
    for(int i=0;i<3;++i)
        feed(tracker,{epoch+i*15.,rf-450.*i,0,87,1,"CQ K1ABC FN42"});
    v=tracker.predict(7,epoch+45);
    check(v&&std::abs(v->tone0_hz-(rf-1350))<.1&&v->validations==1,
          "missing drift was mistaken for a stationary signal");
}
void collision() {
    Tracker tracker;
    // Two nearby, parallel tracks. A third caller exactly between the
    // predicted frequencies is ambiguous even with a full valid decode.
    for(double t:{0.,7.5}) {
        auto a=sample(t,false),b=sample(t,false);
        a.rf_hz-=16;b.rf_hz+=16;
        b.utc+=.001;b.symbols=32;
        tracker.observe(7,std::array{a,b});
    }
    feed(tracker,sample(15.));
    const auto v=tracker.predict(7,epoch+16.);
    check(v&&v->bursts==3&&!v->validations,"a tie at a collision validated a trajectory");
}
void fragment_steering() {
    Tracker tracker;
    // Unrelated, short high-drift candidates from a silent synthetic visit
    // must not keep requesting new dwells in the wrong receiver window.
    for(double t:{0.,15.,30.}) {
        feed(tracker,{epoch+t,rf+1950.*t,240.,19,1,{}});
        check(!tracker.predict(7,epoch+t+15.),"unconfirmed noise steered a follow-up");
    }
    tracker.clear();
    // A crowded, intermittent visit. A late 16-symbol slope alias used to
    // replace the matching pair and steer nearly 3 kHz off frequency.
    std::array<Ft4Evidence,12> crowded;
    crowded[0]={epoch+.456,rf+36.66,-5.67,35,1,{}};
    for(unsigned i=1;i<=9;++i)
        crowded[i]={epoch+3.84+i*.28,rf-950.+181.*i,120.+i*6.,22+i%7,1,{}};
    // Close in frequency but nearly one second early, a false match to
    // the first fragment would reverse the extrapolated drift.
    crowded[9]={epoch+6.984,rf-46.48,8.86,22,1,{}};
    crowded[10]={epoch+7.956,rf-17.92,-8.15,29,1,{}};
    crowded[11]={epoch+8.568,rf+34.58,-205.,16,1,{}};
    tracker.observe(7,crowded);
    const auto pred=tracker.predict(7,epoch+22.5);
    check(pred&&pred->bursts==2&&!pred->validations&&std::abs(pred->tone0_hz-rf+120.)<100.,
          "a later alias stole the receiver from a supported trajectory");
    tracker.clear();
    feed(tracker,{epoch,rf,240.,36,1,{}});
    feed(tracker,{epoch+.2,rf+30.,1.,31,1,{}});
    const auto rapid=tracker.predict(7,epoch+15.);
    check(rapid&&std::abs(rapid->tone0_hz-rf-3600.)<.1,
          "genuine large drift was disfavored over a weaker, slower candidate");
    for(double t:{7.5,15.})feed(tracker,{epoch+t,rf+240.*t,240.,52,1,"CQ K1ABC FN42"});
    const auto next=tracker.predict(7,epoch+22.5);
    check(next&&next->validations==1,"standalone erasure decode did not test a prior forecast");
}
void boundaries() {
    Tracker tracker;
    const auto nan=std::numeric_limits<double>::quiet_NaN();
    const auto inf=std::numeric_limits<double>::infinity();
    for(auto h:{Ft4Evidence{nan,rf,0,20,1,{}},Ft4Evidence{epoch,-rf,0,20,1,{}},
                Ft4Evidence{epoch,rf,inf,20,1,{}},Ft4Evidence{epoch,rf,0,88,1,{}},
                Ft4Evidence{epoch,rf,0,10,1,{}},Ft4Evidence{epoch,rf,0,35,0,{}},
                Ft4Evidence{epoch,rf,0,35,13,{}}})feed(tracker,h);
    check(!tracker.predict(7,epoch),"invalid measurement created a trajectory");
    const auto hit=sample(0);
    tracker.observe(~0u,{&hit,1});
    check(!tracker.predict(~0u,epoch),"unbounded target accepted");
    feed(tracker,hit);
    check(!tracker.predict(7,nan)&&!tracker.predict(7,epoch-1)&&!tracker.predict(7,epoch+46),
          "invalid time or expired single hit promoted");
}
void protocols_and_sites() {
    Tracker tracker;
    auto ft8=[&](double t,double hz,double slope) {
        Ft4Evidence e{epoch+t,hz,slope,58,1,"CQ K1ABC EM10"};
        e.ft8=true;
        return e;
    };
    // Two remote sites can send the same text in the same FT8 slots. Their
    // measured RF trajectories remain separate despite identical payload.
    auto site_a=[](double t){return rf+900.-32.*t+.08*t*t;};
    auto site_b=[](double t){return rf+2600.+68.*t-.04*t*t;};
    for(double t:{0.,15.,30.})
        tracker.observe(7,std::array{ft8(t,site_a(t),-32.+.16*t),ft8(t,site_b(t),68.-.08*t)});
    auto next=tracker.predict(7,epoch+37.5);
    check(next&&(std::abs(next->tone0_hz-site_a(37.5))<120||
                 std::abs(next->tone0_hz-site_b(37.5))<120),
          "same-call multisite traffic averaged two FT8 Doppler paths");
    // Later evidence from the second site can continue its own trajectory.
    for(double t:{45.,60.,75.}) {
        const auto e=ft8(t,site_b(t),68.-.08*t);
        tracker.observe(7,{&e,1});
    }
    next=tracker.predict(7,epoch+82.5);
    check(next&&std::abs(next->tone0_hz-site_b(82.5))<160,
          "one site's later FT8 path was lost behind the other site's message");
    tracker.clear();
    auto poisoned=ft8(0,rf,0);poisoned.path_consistent=false;
    tracker.observe(7,{&poisoned,1});
    check(!tracker.predict(7,epoch+15),"payload-only cross-path join steered RF tracking");
    const auto first8=ft8(0,site_a(0),-32);
    tracker.observe(7,{&first8,1});
    auto ft4hit=sample(0);tracker.observe(7,{&ft4hit,1});
    for(double t:{15.,30.,45.}) {
        const auto e=ft8(t,site_a(t),-32.+.16*t);
        tracker.observe(7,{&e,1});
    }
    next=tracker.predict(7,epoch+52.5);
    check(next&&std::abs(next->tone0_hz-site_a(52.5))<140,
          "FT4 activity displaced the independent FT8 tracking bank");
}
}
int main() {
    try {extrapolation();alternatives();collision();fragment_steering();boundaries();protocols_and_sites();}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"Recovery RF tracker checks passed\n";
}
