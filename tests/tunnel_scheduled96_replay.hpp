#pragma once
#include "tunnel_scheduled96.hpp"

namespace scheduled96::common {
struct Window {
    std::span<const float> audio;  // contiguous 12 ksample/s
    double origin{};               // first sample UTC, relative to scheduled key
};
using Windows=std::array<Window,slots>;
using Train=std::array<Decision,slots>;
struct Fit {double delay{},hz{}; unsigned support{};};

// Whole-train estimate. Only a previous analog decision from the same
// local coordinate can vote. No byte hypothesis enters the fit.
inline Fit estimate(const Train& first) {
    std::vector<Decision> anchors;
    for(unsigned i=0;i<slots;++i) {
        const auto& d=first[i];
        if(d.slot==i&&d.vote>38&&d.ratio>1.10&&std::isfinite(d.delay)
           &&std::abs(d.hz)<=100&&std::abs(d.delay)<=5)anchors.push_back(d);
    }
    std::stable_sort(anchors.begin(),anchors.end(),[](auto a,auto b){return a.vote>b.vote;});
    if(anchors.size()>20)anchors.resize(20);
    Fit fit;
    for(const auto& a:anchors){
        std::vector<double> times;
        double sum=0;
        for(const auto& d:anchors) {
            if(std::abs(d.delay-a.delay)>.050||std::abs(d.hz-a.hz)>.75)continue;
            times.push_back(d.delay);sum+=d.hz;
        }
        if(times.size()<5||times.size()<=fit.support)continue;
        std::sort(times.begin(),times.end());
        unsigned n=times.size(),trim=n/10;
        fit={.5*(times[trim]+times[n-1-trim]),sum/n,n};
    }
    return fit;
}

// One shared, continuously estimated tone. Keep a fixed timing uncertainty
// within each public slot. Insufficient recording or fit means erasure.
inline Train rescore(const Windows& windows,const Train& first) {
    const auto fit=estimate(first);
    Train out{};
    for(unsigned i=0;i<slots;++i){
        auto& d=out[i];d.slot=i;
        auto [x,origin]=windows[i];
        if(!fit.support||x.size()<extent||!std::isfinite(origin)||std::abs(origin)>5)continue;
        const auto lo=std::max(0LL,std::llround((fit.delay-.034-origin)*sample_rate));
        const auto hi=std::min((long long)x.size()-extent,std::llround((fit.delay+.034-origin)*sample_rate));
        if(hi<lo)continue;
        auto start=std::chrono::steady_clock::now();
        Bank bank(i);
        Ranked r;
        bank.search(x.subspan(lo,hi-lo+extent),r,float(fit.hz),1);
        auto v=r.best();auto hit=r.hits[v];
        if(hit.vote<=0)continue;
        d.value=v;d.vote=hit.vote;d.ratio=r.ratio();d.hz=hit.hz;
        d.delay=origin+(lo+hit.start)/double(sample_rate);d.polarity=hit.polarity;d.tracked=1;
        d.seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    }
    return out;
}
} // namespace scheduled96::common
