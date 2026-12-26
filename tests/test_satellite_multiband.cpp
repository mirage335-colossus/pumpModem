#include "datapump/satellite/fitting.hpp"
#include "datapump/satellite/passes.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace datapump::satellite;
using namespace datapump::satellite::fitting;
constexpr Site site{30.5052,-97.8203,240.};
constexpr double day=86400.,c=299792.458;
constexpr BandsHz offsets{147.,-213.};
void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}

// A low but nonzero drag term matters even with just three training
// passes when the packet service only appears days apart.
void sparse_packets() {
    constexpr double ref=145825000.;
    auto nominal=GeneralPerturbations{59112,1798106928.387264,97.5588,163.3959,.00037793,
                                     214.4474,145.6549,15.80665507,.000015};
    const Orbit parent(nominal);
    nominal.mean_anomaly_deg+=.23;
    nominal.revs_per_day+=.000018;
    const Orbit truth(nominal);
    std::vector<std::pair<double,double>> samples;
    for(int d:{1,7,16,19,22,25}) {
        auto passes=predict_passes(truth,site,nominal.epoch_utc+d*day,day);
        check(!passes.empty(),"No sparse packet pass");
        const double peak=std::ranges::max_element(passes,{},&Pass::peak_elevation_deg)->peak_utc;
        if(d==25) {
            const auto fit=refresh_orbit(parent,site,ref,samples);
            check(fit&&fit->orbit.gp().bstar==parent.gp().bstar,
                  "Sparse packet maintenance lost the inherited drag term");
            const auto error=ref*std::abs(fit->orbit.at(peak,site)->range_rate_km_s-
                                          truth.at(peak,site)->range_rate_km_s)/c;
            check(error<12.,"Fixed-drag sparse fit failed a later prediction");
            for(auto& p:std::span(samples).last(13))p.second+=55.;
            check(!refresh_orbit(parent,site,ref,samples),"Published drag bypassed a failed packet check");
            return;
        }
        for(int k=-6;k<=6;++k) {
            const double t=peak+k*10.;
            const auto p=truth.at(t,site);
            check(p&&p->elevation_deg>0.,"Missing packet visit");
            samples.emplace_back(t,ref*(1.-p->range_rate_km_s/c)+31.+.1*std::sin(t));
        }
    }
}

// Dated synthetic geometry independent of future catalog updates. Keep the
// large, published SONATE-2 drag term as a fixed prior, never fit that much
// drag from six sparse tracks. The two transmitters have unrelated offsets.
void exercise(const Orbit& parent,BandsHz refs) {
    auto moved=parent.gp();
    moved.mean_anomaly_deg+=.35;
    const Orbit truth(moved);
    auto passes=predict_passes(truth,site,moved.epoch_utc+9.*day,7.*day);
    std::erase_if(passes,[](const auto& p){return p.peak_elevation_deg<12.;});
    check(passes.size()>=7,"Not enough strong passes in multiband fixture");
    std::vector<Reading> samples,both;
    std::array<std::vector<std::pair<double,double>>,2> single;
    for(unsigned i=0;i<6;++i)for(int k=-4;k<=4;++k) {
        const double utc=passes[i].peak_utc+k*12.;
        const auto pos=truth.at(utc,site);
        check(pos&&pos->elevation_deg>0.,"Invisible sample");
        for(unsigned band=0;band<2;++band) {
            const double hz=refs[band]*(1.-pos->range_rate_km_s/c)+offsets[band]+.08*std::sin(utc);
            both.push_back({utc,hz,band});
            if(band==i%2) {
                samples.push_back({utc,hz,band});
                single[band].emplace_back(utc,hz);
            }
        }
    }
    for(unsigned b=0;b<2;++b)
        check(!refresh_orbit(parent,site,refs[b],single[b]),"Single frequency bypassed pass count");
    const auto fit=refresh_orbit_pair(parent,site,refs,samples);
    check(fit&&fit->trained_mask==3&&!fit->orbit.receive_only()&&!fit->orbit.published(),
          "Mixed training failed");
    for(unsigned b=0;b<2;++b)
        check(std::abs(fit->bias_hz[b]-offsets[b])<2.,"Mixed oscillator bias crossed bands");
    if(parent.gp().bstar>Orbit::max_observed_bstar)
        check(fit->orbit.gp().bstar==parent.gp().bstar,"Lost precise published drag");
    const auto next=passes[6].peak_utc;
    const auto error=[&](const Orbit& o) {
        return std::max(refs[0],refs[1])*std::abs(o.at(next,site)->range_rate_km_s-
                                                  truth.at(next,site)->range_rate_km_s)/c;
    };
    std::cout<<parent.norad()<<" mixed frequencies, unseen Doppler error "<<error(parent)
             <<" -> "<<error(fit->orbit)<<" Hz\n";
    check(error(fit->orbit)<12.&&error(fit->orbit)<error(parent),"No mixed prediction benefit");
    check(!refresh_orbit_pair(truth,site,refs,samples),"Accurate parent displaced");
    const auto confirmed=refresh_orbit_pair(truth,site,refs,samples,{},nullptr,nullptr,true);
    check(confirmed&&confirmed->orbit.gp().bstar==truth.gp().bstar&&
          confirmed->orbit.epoch_utc()==truth.epoch_utc(),"Unchanged confirmation lost the original epoch");
    for(unsigned i:{4u,5u}) {
        auto changed=samples;
        for(unsigned j=9*i;j<9*(i+1);++j)changed[j].hz+=70.;
        check(!refresh_orbit_pair(parent,site,refs,changed),"Independent later band failed to veto fit");
    }
    auto changed=both;
    changed.resize(4*2*9);
    check(!refresh_orbit_pair(parent,site,refs,changed),"Two simultaneous bands became extra passes");
    check(refresh_orbit_pair(parent,site,refs,both).has_value(),"Simultaneous screened tracks lost");
    changed=samples;
    // Leave only three brief points for band 1 training, despite a well
    // populated later band-1 pass. Holdouts cannot repair that deficiency.
    changed.erase(changed.begin()+27,changed.begin()+36);
    changed.erase(changed.begin()+12,changed.begin()+18);
    check(!refresh_orbit_pair(parent,site,refs,changed),"Unconstrained band trained by a holdout");
    changed=samples;
    changed.back().band=2;
    check(!refresh_orbit_pair(parent,site,refs,changed),"Invalid band index");
    changed=samples;
    changed[1].utc=changed[0].utc;
    check(!refresh_orbit_pair(parent,site,refs,changed),"Duplicate within a band");
    changed=samples;
    changed[1].hz=std::numeric_limits<double>::quiet_NaN();
    check(!refresh_orbit_pair(parent,site,refs,changed),"Nonfinite measurement");
    check(!refresh_orbit_pair(parent,site,{refs[0],refs[0]},samples),"Duplicate reference");
}
}

int main() try {
    sparse_packets();
    exercise(Orbit(GeneralPerturbations{25544,1798217503.133184,51.6324,72.1812,.0006647,
        167.1757,192.9402,15.4999616,0.}),{145825000.,437825000.});
    exercise(Orbit(GeneralPerturbations{59112,1798106928.387264,97.5588,163.3959,.00037793,
        214.4474,145.6549,15.80665507,.00039162726,.00075032}),{145825000.,145840000.});
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
