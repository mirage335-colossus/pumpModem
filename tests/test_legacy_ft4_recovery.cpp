#include "datapump/legacy/ft4_recovery.hpp"
#include "datapump/legacy/ftx.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>

using namespace datapump::legacy;
namespace {
constexpr double dial=145850000,epoch=1798123440.913;
constexpr int lead=3096;
constexpr std::string_view cq="CQ K1ABC FN42";
void check(bool condition,const char* reason) {if(!condition)throw std::runtime_error(reason);}
std::vector<float> burst(unsigned seed,double drift,int first,int end,
                         std::string_view message=cq,double carrier=1500,Mode mode=Mode::ft4) {
    auto baseband=ftx_baseband(mode,message);
    const auto symbol=mode==Mode::ft8?1280:384;
    std::vector<float> pcm((mode==Mode::ft8?15:6)*sample_rate);
    std::mt19937 random(seed);
    std::normal_distribution<float> noise(0,.025f);
    for(auto& sample:pcm)sample=noise(random);
    for(int i=first*symbol;i<end*symbol;++i) {
        const auto t=i/double(sample_rate);
        const auto angle=2*std::numbers::pi*(carrier*t+.5*drift*t*t);
        const auto wave=std::polar(.5f,float(std::remainder(angle,2*std::numbers::pi)));
        pcm[lead+i]+=(wave*baseband[i]).real();
    }
    return pcm;
}
bool verified(const std::vector<Ft4Evidence>& v) {
    return std::any_of(v.begin(),v.end(),[](const auto& e){return !e.message.empty();});
}
void near_rivals(bool eight) {
    Ft4Evidence full{epoch,dial+1500.,-3.,eight?58u:87u,1,std::string(cq)};
    full.ft8=eight;
    auto joined=full;
    joined.observations=2;
    joined.first_utc=epoch-full.slot_seconds();
    joined.first_rf_hz=full.rf_hz-full.drift_hz_s*full.slot_seconds();
    joined.path_consistent=false;
    auto rival=joined;
    rival.rf_hz+=eight?8.:34.;
    std::vector<Ft4Evidence> hits{rival};
    merge_ftx_frame(hits,full);
    check(hits.size()==2&&hits[0].observations==2&&!hits[0].path_consistent&&
          hits[1].rf_hz==full.rf_hz&&hits[1].observations==1,
          "Nearby site inherited independent support");
    // Two rival joins straddle the full detector's measured frequency.
    joined.rf_hz+=.5;
    rival.rf_hz=full.rf_hz-.5;
    hits={joined,rival};
    merge_ftx_frame(hits,full);
    merge_ftx_frame(hits,full);
    check(hits.size()==3&&hits[0].observations==2&&hits[1].observations==2&&
          hits[2].rf_hz==full.rf_hz,"Ambiguous merge invented or duplicated geometry");
    hits={joined};
    merge_ftx_frame(hits,full);
    check(hits.size()==1&&hits[0].rf_hz==full.rf_hz&&hits[0].observations==1&&
          hits[0].first_utc==0.,"Unique merge retained old joined geometry");
    auto crossing=full;
    crossing.drift_hz_s+=3.;
    crossing.rf_hz-=3.*(eight?6.32:2.52);
    merge_ftx_frame(hits,crossing);
    check(hits.size()==2,"Midpoint crossing erased a distinct path");
}
void multisite(Mode mode) {
    const bool eight=mode==Mode::ft8;
    const double slot=eight?15.:7.5,drift=eight?-2.5:-12.;
    const int end=eight?34:42,begin=eight?21:27;
    const auto first=burst(902,drift,0,end,cq,1500.,mode);
    const auto next=burst(903,drift,begin,eight?56:69,cq,1500.+slot*drift,mode);
    Ft4Recovery survey;
    auto receive=[&](const auto& pcm,double t,double shift=0.) {
        return survey.analyze(pcm,epoch+t,dial+shift,3,true);
    };
    auto checked=[&](const auto& v,bool consistent) {
        return std::any_of(v.begin(),v.end(),[&](const Ft4Evidence& e) {
            return e.ft8==eight&&e.message==cq&&e.observations==2&&e.path_consistent==consistent&&
                   std::abs(e.rf_hz-dial-1500.-slot*drift)<5&&
                   std::abs(e.first_drift_hz_s-drift)<2.&&std::abs(e.utc-e.first_utc-slot)<.1;
        });
    };
    const auto a=receive(first,0.);
    check(!verified(a)&&std::ranges::any_of(a,[&](const Ft4Evidence& e) {
        return e.ft8==eight&&std::abs(e.rf_hz-dial-1500.)<4.&&e.symbols>=20;
    }),"Incomplete first burst did not produce a partial hypothesis");
    check(!verified(receive(next,0.)),"Same capture time supplied two independent slots");
    survey.reset();
    receive(first,0.);
    check(!verified(receive(next,slot+1.)),"Wrong FT slot phase combined");
    survey.reset();
    receive(first,0.);
    const auto shifted=burst(904,drift,begin,eight?56:69,"CQ K1ABC EM10",1500.+slot*drift,mode);
    check(!verified(receive(shifted,slot)),"Common callsign was treated as identical data");
    survey.reset();
    receive(first,0.);
    check(checked(receive(next,slot),true),"Failed a moving cross-slot partial decode");
    // An identical transmission from another site has more DATA support.
    // A content-only match can still be useful but never joins two RF tracks.
    const auto other=burst(905,drift,0,eight?36:50,cq,1500.,mode);
    survey.reset();
    receive(other,0.,30000.);
    const auto distant=receive(next,slot);
    check(!checked(distant,true),"A discontinuous repeat manufactured a physical track");
    check(checked(distant,false),"Lost a useful content-only join across a retune");
    survey.reset();
    receive(other,0.,30000.);
    receive(first,0.);
    const auto competing=receive(next,slot);
    check(checked(competing,true),"Stronger same-call path displaced a continuous weak alternative");
    // Even a checked word *inside* the acquisition gate must not steal
    // the correct prefix. Shift the absolute RF by changing the test dial.
    survey.reset();
    const double dt=15.;
    const auto nearby=burst(907,drift,0,eight?79:105,cq,1500.,mode);
    check(verified(receive(nearby,0.,40.)),"No nearby rival in test");
    receive(first,0.);
    const auto rival=receive(next,dt,(dt-slot)*drift);
    check(std::ranges::any_of(rival,[&](const auto& e) {
        return e.ft8==eight&&e.message==cq&&e.observations==2&&e.path_consistent&&
               std::abs(e.first_rf_hz-dial-1500.)<5.;
    }),"Checked nearby rival displaced a more consistent trajectory");
    survey.reset();
    receive(first,0.);
    const auto sparse=receive(next,90.,(90.-slot)*drift);
    check(std::ranges::any_of(sparse,[&](const auto& e) {
        return e.ft8==eight&&e.message==cq&&e.path_consistent&&e.observations==2&&
               std::abs(e.utc-e.first_utc-90.)<.1;
    }),"Long interrupted path with agreeing signed slopes was discarded");
    // One receiver hears both sites simultaneously. A stationary direct
    // signal decodes on its own, while a weaker moving copy needs a join.
    survey.reset();
    auto mixed=burst(908,0.,0,eight?79:105,cq,2130.,mode);
    for(unsigned i=0;i<mixed.size();++i)mixed[i]+=.38f*first[i];
    const auto simultaneous=receive(mixed,0.);
    check(std::ranges::any_of(simultaneous,[&](const Ft4Evidence& e){
        return e.ft8==eight&&e.message==cq&&std::abs(e.rf_hz-dial-2130.)<5.;
    }),"No direct-path control in mixed PCM");
    check(checked(receive(next,slot),true),"Direct station suppressed a weaker moving path in mixed PCM");
    survey.reset();
    const auto full=receive(burst(906,drift,0,eight?79:105,cq,1500.,mode),0.);
    check(std::ranges::any_of(full,[&](const Ft4Evidence& e) {
        return e.ft8==eight&&e.message==cq&&e.observations==1&&e.path_consistent&&
            std::abs(e.rf_hz-dial-1500.)<4.&&std::abs(e.drift_hz_s-drift)<2.;
    }),"Complete FT signal was not independently recovered");
    survey.reset();
    check(!verified(receive(burst(907,0.,0,0,cq,1500.,mode),0.)),"Noise produced a false FT message");
}
void complementary(double drift) {
    Ft4Recovery survey;
    // Neither received interval contains enough DATA for independent
    // decoding. Their only shared evidence consists of the overlapping
    // symbols and motion; no TX text, slot boundary or fade mask is supplied.
    const auto prefix=burst(345432,drift,0,42);
    const auto middle=burst(345433,drift,27,69);
    const auto observations=survey.analyze(prefix,epoch,dial,3);
    const auto first=epoch+double(lead)/sample_rate;
    check(!verified(observations)&&std::any_of(observations.begin(),observations.end(),[&](const auto& e) {
        return std::abs(e.utc-first)<.02&&std::abs(e.drift_hz_s-drift)<3&&
               std::abs(e.rf_hz-dial-1500)<5&&e.observations==1&&e.symbols>=26&&e.symbols<=36;
    }),"masked leading fragment was lost or treated as a decode");
    const auto duplicate=survey.analyze(prefix,epoch,dial,3);
    check(std::none_of(duplicate.begin(),duplicate.end(),[](const auto& e) {
        return e.observations>1||!e.message.empty();
    }),"same-slot replay counted as another observation");
    check(!verified(survey.analyze(middle,epoch+7.5,dial,4)),"mixed target histories");
    const auto combined=survey.analyze(middle,epoch+7.5,dial,3);
    check(std::any_of(combined.begin(),combined.end(),[&](const auto& e) {
        return e.message==cq&&e.symbols>=51&&e.observations==2&&
               std::abs(e.utc-first-7.5)<.02&&std::abs(e.rf_hz-dial-1500)<6;
    }),"two compatible bursts failed the native FT4 codeword check");
    const auto late=survey.analyze(burst(345434,drift,54,96),epoch+15,dial,3);
    check(std::any_of(late.begin(),late.end(),[first](const auto& e) {
        return e.message==cq&&e.symbols>=78&&e.observations==3&&
               std::abs(e.first_utc-first)<.02&&std::abs(e.first_rf_hz-dial-1500)<6;
    }),"a third fragment failed to extend a confirmed codeword");
    survey.reset();
    check(!verified(survey.analyze(middle,epoch+15,dial,3)),"retune reset retained a previous target");
}
void controls() {
    Ft4Recovery survey;
    const auto first=burst(483,0,0,42);
    const auto middle=burst(457,0,27,69);
    const auto changed=burst(498,0,27,69,"CQ K1ABC EM10");
    survey.analyze(first,epoch,dial,0);
    check(!verified(survey.analyze(changed,epoch+7.5,dial,0)),
          "a shared callsign and incompatible coded content produced a message");
    check(!verified(survey.analyze(middle,epoch+16,dial,0)),"off-phase bursts were joined");
    check(!verified(survey.analyze(middle,epoch+210,dial,0)),"stale evidence was reused");
    survey.reset();
    survey.analyze(first,epoch,dial,0);
    check(verified(survey.analyze(middle,epoch+150,dial,0)),"valid late overlap rejected");
    check(!verified(survey.analyze(middle,epoch+195,dial,0)),
          "a recent join refreshed an expired contribution");
    survey.reset();
    // The same leading CQ bits of two unrelated transmissions can
    // dominate very short openings of an intermittent relay.
    survey.analyze(first,epoch,dial,0);
    auto other=survey.analyze(burst(704,0,0,21,"CQ W2XYZ EM10"),epoch+7.5,dial,0);
    check(!other.empty()&&std::all_of(other.begin(),other.end(),[](const auto& e) {
        return e.observations==1&&e.message.empty();
    }),"CQ prefix alone associated different callers");
    survey.reset();
    auto quiet=burst(720,0,0,0);
    check(survey.analyze(quiet,epoch,dial,0).empty(),"noise produced a proposal");
    for(unsigned i=0;i<quiet.size();++i)
        quiet[i]+=.5f*std::sin(float(2*std::numbers::pi*1300*i/sample_rate));
    check(survey.analyze(quiet,epoch,dial,0).empty(),"unmodulated carrier supplied FT4 content");
    quiet[45]=std::numeric_limits<float>::quiet_NaN();
    check(survey.analyze(quiet,epoch,dial,0).empty(),"non-finite capture reached the detector");
    check(survey.analyze(std::vector<float>(17*sample_rate),epoch,dial,0).empty(),"oversized capture accepted");
}
void complete() {
    Ft4Recovery survey;
    auto pcm=burst(701,181,0,105,cq,900);
    pcm.resize(16*sample_rate);
    auto result=survey.analyze(pcm,epoch,dial,6);
    check(std::any_of(result.begin(),result.end(),[](const auto& e) {
        return e.message==cq&&e.observations==1&&std::abs(e.drift_hz_s-181)<1&&
            std::abs(e.rf_hz-dial-900)<3;
    }),"high-drift full frame not decoded");
    for(const double drift:{181.,0.}) {
        if(!drift) {
            survey.reset();
            survey.analyze(burst(702,drift,0,105,cq,900),epoch,dial,6);
        }
        auto repeat=survey.analyze(burst(703,drift,0,105,cq,900),epoch+15,dial,6);
        check(std::any_of(repeat.begin(),repeat.end(),[&](const auto& e) {
            return e.message==cq&&e.observations==1&&e.symbols==87&&
                std::abs(e.drift_hz_s-drift)<1&&std::abs(e.rf_hz-dial-900)<3;
        }),"independent repeat was attributed to prior observations");
    }
}
}
int main() {
    try {
        complementary(-42.3);
        complementary(123.456);
        controls();
        complete();
        near_rivals(false);near_rivals(true);
        multisite(Mode::ft4);
        multisite(Mode::ft8);
        std::cout<<"FT4 and FT8 recovery checks passed\n";
    } catch(const std::exception& e) {
        std::cerr<<"FT4 recovery check failed: "<<e.what()<<'\n';return 1;
    }
}
