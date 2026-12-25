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
                         std::string_view message=cq,double carrier=1500) {
    auto baseband=ftx_baseband(Mode::ft4,message);
    std::vector<float> pcm(6*sample_rate);
    std::mt19937 random(seed);
    std::normal_distribution<float> noise(0,.025f);
    for(auto& sample:pcm)sample=noise(random);
    for(int i=first*384;i<end*384;++i) {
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
        std::cout<<"FT4 recovery checks passed\n";
    } catch(const std::exception& e) {
        std::cerr<<"FT4 recovery check failed: "<<e.what()<<'\n';return 1;
    }
}
