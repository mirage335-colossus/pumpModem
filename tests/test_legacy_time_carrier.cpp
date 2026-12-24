#include "datapump/legacy/time_carrier.hpp"
#include "datapump/legacy/reference_tone.hpp"
#include "datapump/legacy/time_scale.hpp"
#include "datapump/legacy/time_admission.hpp"
#include "datapump/legacy/wwv_spacing.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

using datapump::legacy::detail::TimeCarrier;
using datapump::legacy::detail::ReferenceTone;
namespace {
constexpr double pi=std::numbers::pi;
constexpr unsigned rate=8000;
void require(bool ok,const char* what) {if(!ok)throw std::runtime_error(what);}
std::vector<float> signal(unsigned hz,double offset,double phase,double amplitude,
                          double noise,unsigned seconds,bool keyed=false,
                          double interference=0.,unsigned seed=82913) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> gaussian(0.,noise?noise:1.);
    std::vector<float> pcm(seconds*rate);
    for(unsigned i=0;i<pcm.size();++i) {
        double t=double(i)/rate;
        double sign=keyed&&static_cast<unsigned>(t)%3==1?-1.:1.;
        double level=keyed&&std::fmod(t,1.)>.8?.25:1.;
        double x=amplitude*sign*level*std::cos(2*pi*(hz+offset)*t+phase);
        x+=interference*std::cos(2*pi*(hz+140.)*t+.7);
        if(noise)x+=gaussian(rng);
        pcm[i]=static_cast<float>(x);
    }
    return pcm;
}
double angle_error(double a,double b,double period=2*pi) {
    return std::abs(std::remainder(a-b,period));
}
void tone(unsigned hz,double f,double phase,double amp,double noise,bool keyed=false,double interferer=0.) {
    auto pcm=signal(hz,f,phase,amp,noise,16,keyed,interferer);
    TimeCarrier c(hz);
    for(std::size_t i=0;i<pcm.size();i+=317) {
        auto n=std::min<std::size_t>(317,pcm.size()-i);
        c.push(std::span(pcm).subspan(i,n));
    }
    auto r=c.reading();
    if(!r)throw std::runtime_error("missing carrier "+std::to_string(hz)+" / "+std::to_string(f));
    double error=std::abs(r->offset_microhz*1e-6-f);
    double expected=phase+2*pi*f*((double(pcm.size())-40.5)/rate);
    double phase_err=angle_error(r->phase_centideg*pi/18000.,expected,keyed?pi:2*pi);
    if(error>.02||phase_err>.18) {
        std::cerr<<"freq "<<f<<" got "<<r->offset_microhz*1e-6<<" phase error "<<phase_err<<'\n';
        throw std::runtime_error("carrier precision");
    }
    require(r->seconds==16,"bounded observation length");
}
void alignment() {
    using namespace std::chrono;
    using namespace datapump::legacy;
    detail::TimeAlignment filter;
    const steady_clock::time_point start{hours{5}};
    TimeFix fix{TimeSource::wwv,1797575459000LL,start,true};
    for(int i=0;i<7;++i) {
        fix.observed=start+minutes(i)+milliseconds(i==6?20:i);
        const auto refined=filter.refine(fix);
        require(refined.utc_ms==fix.utc_ms&&refined.source==fix.source&&refined.live,"Alignment changed authority");
        if(i==6)require(abs(refined.observed-(start+minutes(6)+milliseconds(6)))<milliseconds(1),
                        "Consecutive references did not suppress timestamp jitter");
        fix.utc_ms+=60000;
    }
    fix.observed+=seconds(80);
    require(filter.refine(fix).observed==fix.observed,"Timing fit bridged an interruption");
    fix.live=false;
    require(!filter.refine(fix).live,"Historical reference acquired live status");
}
// Independent waveform source. Its physical time follows the specified
// sample clock, including the common USB beat offset.
std::vector<float> scale_signal(bool usb,double ppm,bool coded=true,bool unstable=false,double beat=1012.3) {
    std::vector<float> pcm(60*rate);
    std::mt19937 random(20261224);
    std::normal_distribution<double> noise(0.,.01);
    for(std::size_t i=0;i<pcm.size();++i) {
        const double t=double(i)/(rate*(1.+ppm*1e-6));
        const auto second=static_cast<unsigned>(t);
        const double within=t-second;
        const double end=second%10==9?.8:second%3==0?.5:.2;
        const double modulation=coded&&within>=.03&&within<.99?
            (within<end?1.:.3):0.;
        const double phase=2*pi*100*t+.4+(unstable?2*std::sin(t*.7):0.);
        const double x=usb?(.7+.2*modulation*std::cos(phase))*
            std::cos(2*pi*beat*t+.7):.2*modulation*std::cos(phase);
        pcm[i]=static_cast<float>(x+noise(random));
    }
    return pcm;
}
void sample_scale() {
    using datapump::legacy::detail::TimeScale;
    for(bool usb:{false,true}) {
        for(double ppm:{-150.,30.,150.}) {
            auto pcm=scale_signal(usb,ppm);
            TimeScale scale(usb);
            scale.push(std::span(pcm).first(17*rate));
            require(scale.pulses()&&!scale.sample_ppb(),"Early WWV pulse hint missing or used for calibration");
            scale.push(std::span(pcm).subspan(17*rate,3*rate));
            require(!scale.sample_ppb(),"Sample scale acquired too early");
            for(std::size_t i=20*rate;i<pcm.size();i+=317)
                scale.push(std::span(pcm).subspan(i,std::min<std::size_t>(317,pcm.size()-i)));
            auto result=scale.sample_ppb();
            require(result&&std::abs(*result-ppm*1000)<1000,"Sample scale incorrect");
            require(scale.uncertainty_ppb()>0,"Sample-scale uncertainty was not bounded");
        }
        TimeScale plain(usb);
        plain.push(scale_signal(usb,0.,false));
        require(!plain.pulses()&&!plain.sample_ppb(),"Unmodulated signal reported WWV timing");
        for(auto pcm:{scale_signal(usb,250.),
                      scale_signal(usb,0.,true,true)}) {
            TimeScale scale(usb);scale.push(pcm);
            require(!scale.sample_ppb(),"Unqualified sample scale accepted");
        }
        auto pcm=scale_signal(usb,30.);
        TimeScale scale(usb);scale.push(pcm);
        require(scale.sample_ppb().has_value(),"Scale before fade");
        require(scale.uncertainty_ppb()>0,"Qualified scale has no uncertainty estimate");
        scale.push(std::vector<float>(5*rate,0.f));
        require(!scale.pulses()&&!scale.sample_ppb()&&!scale.uncertainty_ppb(),"Stale scale after fade");
        scale.push(std::vector<float>(rate,std::numeric_limits<float>::quiet_NaN()));
        require(!scale.sample_ppb()&&!scale.uncertainty_ppb(),"Nonfinite scale retained");
    }
}
void absent() {
    for(auto pcm:{std::vector<float>(8*rate,0.f),signal(1000,0,0,0,.2,8),
                   signal(1000,80,0,.2,.001,8),signal(1000,140,0,.2,.001,8),
                   signal(1000,180,0,.2,.001,8),signal(1000,-80,0,.2,.001,8),
                   signal(1000,-140,0,.2,.001,8),signal(1000,-180,0,.2,.001,8)}) {
        TimeCarrier c(1000);c.push(pcm);
        require(!c.reading(),"noise or off-frequency carrier accepted");
    }
    TimeCarrier invalid(103);
    invalid.push(signal(1000,0,0,.2,0,8));
    require(!invalid.reading(),"invalid nominal frequency accepted");
    for(unsigned seed=0;seed<16;++seed) {
        TimeCarrier c(100);
        auto noise=signal(100,0,0,0,.2,8,false,0.,seed);
        for(unsigned i=0;i<8;++i) {
            c.push(std::span(noise).subspan(i*rate,rate));
            require(!c.reading(),"short noise acquisition accepted");
        }
    }
}
void loss() {
    TimeCarrier c(1000);
    auto a=signal(1000,1.4,.2,.1,.005,8);
    c.push(a);require(c.reading().has_value(),"initial lock");
    c.push(std::vector<float>(4*rate,0.f));
    require(!c.reading(),"silence retained stale lock");
    auto b=signal(1000,-2.3,1.2,.1,.005,12);
    c.push(b);
    auto r=c.reading();require(r.has_value(),"reacquisition");
    require(std::abs(r->offset_microhz*1e-6+2.3)<.02,"reacquisition frequency");
    std::vector<float> bad(rate,std::numeric_limits<float>::quiet_NaN());
    c.push(bad);require(!c.reading(),"nonfinite retained lock");
}
void changing_path() {
    // A small Doppler change preserves phase continuity. By second 21 the
    // initial path no longer describes the endpoint, but the last eight
    // seconds contain a clean carrier on the new path.
    std::vector<float> pcm(23*rate);
    for(unsigned i=0;i<pcm.size();++i) {
        const double t=double(i)/rate;
        pcm[i]=static_cast<float>(.1*std::cos(2*pi*(999.84*t+.025*std::max(0.,t-12.))));
    }
    TimeCarrier c(1000);
    c.push(std::span(pcm).first(20*rate));
    require(c.reading()&&c.reading()->seconds==20,"long fit discarded while coherent");
    c.push(std::span(pcm).subspan(20*rate,rate));
    const auto recovered=c.reading();
    require(recovered&&recovered->seconds==8&&std::abs(recovered->offset_microhz+135000)<100,
            "changed path lost a coherent suffix or overstated its observation length");
    c.push(std::span(pcm).last(2*rate));
    require(c.reading()&&c.reading()->seconds==9,"recovered fit did not build on the suffix");
    c.push(std::vector<float>(rate,0.f));
    require(!c.reading(),"shorter fit reused a carrier through silence");
    c.push(signal(1000,100,.1,.1,0.,10));
    require(!c.reading(),"reacquisition accepted an adjacent alias");

    // Switch to another strong line during the frequency excursion. Its
    // sidelobes can make the prior carrier pass the long tail's phase test.
    TimeCarrier changed(1000);
    changed.push(std::span(pcm).first(20*rate));
    changed.push(signal(1000,9.43,2*pi*.6,.1,0.,4));
    require(!changed.reading(),"reacquisition revived a displaced carrier");
}
void refinement() {
    auto pcm=signal(100,0.037,.4,.025,.15,16);
    TimeCarrier c(100);
    c.push(std::span(pcm).first(4*rate));
    auto early=c.reading();
    c.push(std::span(pcm).subspan(4*rate));
    auto late=c.reading();
    require(early&&late,"weak carrier acquisition");
    double e1=std::abs(early->offset_microhz*1e-6-.037);
    double e2=std::abs(late->offset_microhz*1e-6-.037);
    if(e2>e1||e2>.01)throw std::runtime_error("frequency refinement");
}
void longer_observation() {
    auto pcm=signal(1000,-.01347,.7,.018,.15,64);
    TimeCarrier c(1000);
    c.push(std::span(pcm).first(6*rate));
    const auto early=c.reading();
    c.push(std::span(pcm).subspan(6*rate));
    const auto late=c.reading();
    require(early&&late,"weak carrier needs coherent observation");
    require(late->seconds==60,"history bound");
    const double error=std::abs(late->offset_microhz*1e-6+.01347);
    require(error<.0005,"long coherent frequency estimate");
}
std::vector<float> reference_signal(unsigned nominal,double offset,double amplitude,
                                    unsigned seconds,double noise=0.,double second_offset=0.,
                                    double second_amplitude=0.) {
    std::vector<float> pcm(seconds*rate);
    std::mt19937 rng(82011+nominal);
    std::normal_distribution<double> gaussian(0.,noise?noise:1.);
    for(std::size_t i=0;i<pcm.size();++i) {
        const double t=double(i)/rate;
        // Model a radio settling from another beat for the first 250 ms.
        const double first=2*pi*(nominal*t+(t<.25?8.*t:2.+offset*(t-.25)));
        double x=amplitude*std::cos(first);
        if(second_amplitude)x+=second_amplitude*std::cos(2*pi*(nominal+second_offset)*t+.4);
        if(noise)x+=gaussian(rng);
        pcm[i]=static_cast<float>(x);
    }
    return pcm;
}
void reference_tones() {
    for(const auto nominal:{500u,1500u,2500u}) {
        ReferenceTone c(nominal);
        auto pcm=reference_signal(nominal,nominal==1500?-.137:nominal==2500?.083:.211,
                                  .32,9,.004);
        for(unsigned i=0;i<4*rate;++i) {
            c.push(std::span(pcm).subspan(i,1));
            require(!c.reading(),"Reference tone ignored the retune settling period");
        }
        c.push(std::span(pcm).subspan(4*rate,rate/4));
        const double expected=nominal==1500?-.137:nominal==2500?.083:.211;
        require(c.reading()&&c.reading()->seconds>=4&&
                std::abs(c.reading()->offset_microhz*1e-6-expected)<.003,
                "Reference did not qualify at four post-settle seconds");
        for(std::size_t i=4*rate+rate/4;i<pcm.size();i+=317)
            c.push(std::span(pcm).subspan(i,std::min<std::size_t>(317,pcm.size()-i)));
        const auto r=c.reading();
        require(r&&r->seconds>=4,"Reference tone did not qualify after four clean seconds");
        require(std::abs(r->offset_microhz*1e-6-expected)<.003,
                "Reference tone frequency estimate");
        require(c.uncertainty_hz()>0&&c.uncertainty_hz()<.01,
                "Reference tone uncertainty is not conservative and useful");
    }
    for(const double amplitude:{.28,.006}) {
        ReferenceTone off_grid(1500);
        auto pcm=reference_signal(1500,.125,amplitude,11,amplitude*.05);
        off_grid.push(std::span(pcm).first(8*rate+rate/4));
        require(off_grid.reading()&&std::abs(off_grid.reading()->offset_microhz-125000)<500,
                "A longer coherent fit nulled an off-grid reference");
        off_grid.push(std::span(pcm).subspan(8*rate+rate/4));
        require(off_grid.reading()&&std::abs(off_grid.reading()->offset_microhz-125000)<500,
                "A quiet 10 MHz tone did not improve with longer observation");
    }
    ReferenceTone invalid(1000);
    invalid.push(reference_signal(1000,0,.3,8));
    require(!invalid.reading(),"Unsupported reference audio position accepted");
    ReferenceTone absent(500);
    absent.push(std::vector<float>(rate+rate/4,0.f));
    require(absent.quiet()&&!absent.reading(),"Absent reference did not become quiet");
    ReferenceTone weak(500);
    weak.push(reference_signal(500,.2,.0002,3,.0001));
    require(!weak.quiet()&&!weak.reading(),"Weak reference audio was prematurely called quiet");
    ReferenceTone spur(500);
    spur.push(reference_signal(500,100,.3,6));
    require(!spur.quiet()&&!spur.reading(),"100 Hz spur aliased or was mistaken for silence");
    ReferenceTone dominant(500);
    dominant.push(reference_signal(500,.113,.30,9,.002,4.,.12));
    require(dominant.reading()&&std::abs(dominant.reading()->offset_microhz*1e-6-.113)<.005,
            "Strong reference was lost beside a weaker nearby carrier");
    ReferenceTone ambiguous(500);
    ambiguous.push(reference_signal(500,.113,.30,9,0.,4.,.25));
    require(!ambiguous.reading(),"Comparable nearby reference tones were not marked ambiguous");
    ReferenceTone clipped(500);
    auto bad=reference_signal(500,.1,.3,6);
    std::fill(bad.end()-rate,bad.end(),1.f);
    clipped.push(bad);
    require(!clipped.reading(),"Clipped reference input was accepted");
    ReferenceTone interrupted(500);
    interrupted.push(reference_signal(500,.1,.3,5));
    require(interrupted.reading().has_value(),"Reference setup for invalidation");
    std::vector<float> nan(rate,std::numeric_limits<float>::quiet_NaN());
    interrupted.push(nan);
    require(!interrupted.reading(),"Nonfinite input retained a stale reference");
}
std::vector<float> wwv_usb(double ppm,bool lower=true,bool upper=true,bool carrier=true,
                           bool drift=false,bool varying=false,unsigned seconds=14) {
    std::vector<float> pcm(seconds*rate);
    std::mt19937 rng(19473);
    std::normal_distribution<double> noise(0.,.002);
    for(std::size_t i=0;i<pcm.size();++i) {
        const double t=double(i)/(rate*(1.+ppm*1e-6));
        // A common beat offset shifts all three USB components together.
        const double common_phase=2*pi*(.72*t+(drift?.65*9./(2*pi)*(1-std::cos(2*pi*t/9.)):0.));
        const double modulation_phase=2*pi*(varying?100:drift?600:500)*t;
        const double wobble=varying?1.2*std::sin(2*pi*t/4.):0.;
        double x=0.;
        if(carrier)x+=.62*std::cos(2*pi*1000*t+common_phase);
        if(lower)x+=.16*std::cos(2*pi*1000*t+common_phase-modulation_phase+wobble);
        if(upper)x+=.16*std::cos(2*pi*1000*t+common_phase+modulation_phase-wobble);
        pcm[i]=static_cast<float>(x+noise(rng));
    }
    return pcm;
}
void wwv_spacing() {
    using datapump::legacy::detail::WwvSpacing;
    for(const auto [ppm,drift]:{std::pair{-6.,false},std::pair{30.,true}}) {
        auto pcm=wwv_usb(ppm,true,true,true,drift);
        WwvSpacing spacing;
        for(std::size_t i=0;i<9*rate;i+=317) {
            spacing.push(std::span(pcm).subspan(i,std::min<std::size_t>(317,9*rate-i)));
            require(!spacing.sample_ppb(),"WWV spacing recommended before ten seconds");
        }
        for(std::size_t i=9*rate;i<pcm.size();i+=419)
            spacing.push(std::span(pcm).subspan(i,std::min<std::size_t>(419,pcm.size()-i)));
        const auto estimate=spacing.sample_ppb();
        require(estimate.has_value(),"WWV spacing did not qualify a clean USB signal");
        require(std::abs(*estimate-static_cast<int>(ppm*1000))<=1000,
                "WWV sideband spacing sample estimate outside one ppm");
        require(spacing.uncertainty_ppb()>0&&spacing.uncertainty_ppb()<=10000,
                "WWV sideband spacing uncertainty was not useful");
        require(!spacing.variable(),"stationary WWV spacing reported variable");
    }
    for(auto pcm:{wwv_usb(30.,false,true,true),wwv_usb(30.,false,false,true),
                  wwv_usb(30.,true,true,false),std::vector<float>(14*rate,0.f)}) {
        WwvSpacing spacing;spacing.push(pcm);
        require(!spacing.sample_ppb()&&!spacing.variable(),"incomplete or absent WWV spacing counted");
    }
    auto transient=wwv_usb(30.,true,true,true,false,false,3);
    transient.resize(14*rate,0.f);
    WwvSpacing short_signal;short_signal.push(transient);
    require(!short_signal.sample_ppb()&&!short_signal.variable(),"transient WWV signal counted");
    auto invalid=wwv_usb(30.);
    WwvSpacing nonfinite;
    nonfinite.push(std::span(invalid).first(10*rate));
    std::vector<float> bad(rate,std::numeric_limits<float>::infinity());
    nonfinite.push(bad);
    require(!nonfinite.sample_ppb()&&!nonfinite.variable(),"nonfinite WWV block retained evidence");

    auto changing=wwv_usb(30.,true,true,true,false,true);
    WwvSpacing variable;variable.push(changing);
    require(variable.variable(),"nonstationary WWV sideband phase was not reported variable");
    require(!variable.sample_ppb(),"variable WWV spacing recommended sample scale");
    for(unsigned i=0;i<changing.size();++i)if(i%(rate/2)>=rate/20)changing[i]=0;
    WwvSpacing sparse;sparse.push(changing);
    require(!sparse.variable()&&!sparse.sample_ppb(),"Isolated bursts counted as sustained variation");
    std::mt19937 rng(324);
    std::normal_distribution<double> quiet(0.,1e-5);
    for(auto& x:changing)x+=static_cast<float>(quiet(rng));
    WwvSpacing noisy;noisy.push(changing);
    require(!noisy.variable()&&!noisy.sample_ppb(),"Quiet gaps padded brief bursts into a phase track");
}
}
#include "test_legacy_time_rf_support.inc"
#include "test_legacy_time_wide.inc"
int main() {
    try {
        test_wwv_wide();test_rf_support();
        tone(100,0.037,.4,.025,.15);
        tone(100,-.273,-1.2,.1,.03);
        tone(100,24.7,.9,.2,.02);
        tone(100,-24.7,-.9,.2,.02);
        tone(1000,12.345,.9,.2,.02);
        tone(1000,-4.712,-.4,.03,.10,false,.2);
        tone(1000,2.317,2.1,.08,.035,true);
        alignment();sample_scale();absent();loss();changing_path();refinement();longer_observation();wwv_spacing();reference_tones();
        std::cout<<"time carrier checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
