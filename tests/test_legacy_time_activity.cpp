#include "datapump/legacy/time_activity.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <vector>

namespace {
using datapump::legacy::detail::TimeActivity;
constexpr unsigned rate=8000;
constexpr double tau=2*std::numbers::pi;
void check(bool value,const char* why) {if(!value)throw std::runtime_error(why);}
std::vector<float> wave(double f,double amplitude,double noise,unsigned seed=1357,
                        double pair=0.) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> normal(0.,noise?noise:1.);
    std::vector<float> out(4000);
    for(unsigned i=0;i<out.size();++i) {
        const double t=double(i)/rate;
        double x=amplitude*std::cos(tau*f*t+.73);
        if(pair)x+=amplitude*std::cos(tau*pair*t-.28);
        if(noise)x+=normal(rng);
        out[i]=static_cast<float>(x);
    }
    return out;
}
bool active(unsigned nominal,const std::vector<float>& x) {
    TimeActivity detector(nominal);
    check(!detector.active().has_value(),"premature decision");
    for(unsigned i=0;i<3999;i+=73)
        detector.push(std::span(x).subspan(i,std::min(73u,3999u-i)));
    check(!detector.active().has_value(),"decision before 0.5 seconds");
    detector.push(std::span(x).subspan(3999));
    auto result=detector.active();
    check(result.has_value(),"missing decision at 0.5 seconds");
    detector.push(wave(1000,.5,0));
    check(detector.active()==result,"decision was not latched");
    return *result;
}
void tests() {
    for(double f:{975.,987.4,1000.,1017.3,1025.})
        check(active(1000,wave(f,.025,.10)),"USB reference missed");
    for(double f:{97.3,100.,102.7})
        check(active(100,wave(f,.025,.10)),"AM reference missed");
    check(active(1000,wave(912.4,.035,.10,1357,1112.4)),"sidebands missed");
    check(!active(1000,wave(912.4,.035,.10,1357,1127.4)),"unrelated pair accepted");
    check(!active(1000,wave(1050,.25,.001)),"off-range tone accepted");
    check(!active(100,wave(115,.25,.001)),"off-range AM tone accepted");
    check(!active(1000,std::vector<float>(4000,0.f)),"silence accepted");
    auto bad=wave(1000,.25,0);
    bad[2200]=std::numeric_limits<float>::quiet_NaN();
    check(!active(1000,bad),"invalid capture accepted");
    check(!active(800,wave(800,.25,0)),"invalid preset accepted");
    for(unsigned seed=0;seed<30;++seed) {
        check(!active(1000,wave(0,0,.5,seed)),"broadband noise accepted");
        check(!active(100,wave(0,0,.5,seed)),"low-frequency noise accepted");
    }
}
}
int main() {
    try {tests();std::cout<<"time activity checks passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
