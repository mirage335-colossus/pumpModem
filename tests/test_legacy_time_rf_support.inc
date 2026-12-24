#include "datapump/legacy/time_rf_support.hpp"

// Uses the same deterministic PCM source as the coherent carrier tests.
void test_rf_support() {
    using datapump::legacy::detail::TimeRfSupport;
    TimeRfSupport support;
    // Independent received phases, isolated fading and a brief Doppler
    // excursion can obscure the full-window coherent phase.
    for(unsigned i=0;i<16;++i) {
        const double offset=i==4?-2.4:-1.2+.07*std::sin(i);
        const auto pcm=signal(1000,offset,1.7*i,i==7?.0:.13,.01,1,false,0.,50+i);
        for(std::size_t j=0;j<pcm.size();j+=317)
            support.push(std::span(pcm).subspan(j,std::min<std::size_t>(317,pcm.size()-j)));
        if(i<9)require(!support.reading(),"RF support acquired too early");
    }
    auto r=support.reading();
    require(r&&r->variable&&r->seconds==16&&std::abs(r->offset_microhz+1200000)<60000&&
            r->uncertainty_microhz>=150000&&r->uncertainty_microhz<=400000,
            "Independent one-second RF support lost the carrier through fades");
    support.push(std::vector<float>(rate,0.f));
    require(!support.reading(),"Silence retained old RF support");
    support.push(std::vector<float>(rate,std::numeric_limits<float>::infinity()));
    support.push(signal(1000,-1.2,0.,.1,.01,9));
    require(!support.reading(),"Nonfinite RF support carried across a discontinuity");
    support.push(signal(1000,-1.2,0.,.1,.01,1));
    require(support.reading()&&!support.reading()->variable,
            "RF support failed to reacquire or mistook its error floor for observed scatter");
    for(double offset:{1.5,75.,-120.,1002.,-999.}) {
        TimeRfSupport off;
        off.push(signal(1000,offset,0.,offset==1.5?.001:.18,.1,16));
        require(!off.reading(),"Weak, off-frequency or aliased RF support accepted");
    }
    // The beat envelope of two equal 1 Hz-separated lines can repeat
    // with an apparent single maximum at the midpoint every second.
    for(double separation:{.25,.5,1.}) {
        TimeRfSupport pair;
        auto x=signal(1000,-1.-separation/2,0.,.1,0.,16);
        const auto y=signal(1000,-1.+separation/2,pi,.1,0.,16);
        for(unsigned i=0;i<x.size();++i)x[i]+=y[i];
        pair.push(x);
        require(!pair.reading(),"Two narrow lines supplied false RF support at their midpoint");
    }
    for(unsigned mode=0;mode<4;++mode) {
        TimeRfSupport bad;
        for(unsigned i=0;i<16;++i) {
            auto block=signal(1000,mode==0&&i%2?1.:-1.,.2,.1,.01,1,false,0.,100+i);
            if(mode==1) {
                const auto second=signal(1000,2.,.3,.1,0.,1);
                for(unsigned j=0;j<rate;++j)block[j]+=second[j];
            }
            if(mode==2)block=signal(1000,0.,0.,0.,.1,1,false,0.,100+i);
            if(mode==3)block=signal(1000,-3.+i*.25,.2,.1,.01,1);
            bad.push(block);
            require(!bad.reading(),"Split, competing, absent or moving RF line accepted");
        }
    }
}
