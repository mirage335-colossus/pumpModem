#include "datapump/satellite/fitting.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/passes.hpp"
#include "datapump/tunnel/mission.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using namespace datapump;
using Point = std::pair<double,double>;
constexpr satellite::Site site{30.5052,-97.8203,240.};
constexpr double epoch=1820000000., day=86400., frequency=437825000.;
constexpr satellite::GeneralPerturbations publication{25544,epoch,51.6324,72.1812,.0006647,
    167.1757,192.9402,15.4999616,0.};

void check(bool ok,const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

double carrier(const satellite::Orbit& orbit,double utc) {
    const auto p=orbit.at(utc,site);
    check(p && p->elevation_deg>0.,"Missing UHF geometry");
    return frequency*(1.-p->range_rate_km_s/299792.458);
}

tunnel::Mission receiver() {
    tunnel::Mission m;
    m.station(site);
    m.receiver(55);
    check(m.import_elements(satellite::gp_kvn(publication))==1,"Missing ISS publication");
    return m;
}

std::vector<double> peaks(const satellite::Orbit& truth) {
    std::vector<double> out;
    for (const auto& pass:satellite::predict_passes(truth,site,epoch+9.*day,7.*day))
        if (pass.peak_elevation_deg>=12.) out.push_back(pass.peak_utc);
    check(out.size()>=10,"Missing training or validation passes");
    // Begin on a low-elevation pass with a long stable arc. Later visits
    // include steep, high-elevation tracks as well as shallow approaches.
    out.erase(out.begin());
    return out;
}

bool burst(tunnel::Mission& m,double utc,double rf,bool spur=false) {
    const auto dial=std::round((rf-1500.)/1000.)*1000.;
    const auto result=m.observe({"iss-uhf",utc,rf,spur?1500.:rf-dial,-11.});
    m.finish_learning();
    return result.fit_attempted;
}

void packet_only() {
    auto gp=publication;
    gp.mean_anomaly_deg+=.05;
    const satellite::Orbit parent(publication),truth(gp);
    const auto utc=peaks(truth);
    auto m=receiver(),spur=receiver(),control=receiver(),only_pairs=receiver();
    std::vector<Point> samples;
    for (int i=0;i<8;++i) {
        const bool pair=i>=1 && i<=5;
        const auto prior=m.last_observation(25544);
        const auto n=m.observation_count("iss-uhf");
        for (int j=-6;j<=6;++j) {
            if (pair && std::abs(j)!=3) continue;
            const auto t=utc[i]+10.*j;
            const auto rf=carrier(truth,t)-75.+.25*std::sin(t);
            samples.emplace_back(t,rf);
            const auto attempted=burst(m,t,rf);
            check(!attempted || i==7,"Premature sparse fit");
            burst(spur,t,rf,pair);
            if (pair) {
                burst(only_pairs,t,rf);
                // The actual carrier estimator uses 50% overlapping frames.
                // Adjacent windows must not add votes or invalidate the pair.
                burst(m,t+.25,carrier(truth,t+.25)-75.);
                burst(only_pairs,t+.25,carrier(truth,t+.25)-75.);
            }
            else burst(control,t,rf);
        }
        if (pair) check(m.last_observation(25544)==prior && m.observation_count("iss-uhf")==n,
                        "Two hits changed the confirmed history or probe inhibition");
        if (i<7) check(!m.forecast("iss-uhf",utc[i]+61.).observed,"Missing independent checks");
    }
    check(!only_pairs.learning_changed() && !only_pairs.last_observation(25544),
          "Unconfirmed pairs queued a write or changed the last confirmed UTC");
    check(!spur.forecast("iss-uhf",utc[8]).observed && !control.forecast("iss-uhf",utc[8]).observed,
          "Fixed audio or too few full visits passed screening");
    const auto fitted=m.tracking_orbit(25544,utc[8]);
    check(fitted && m.forecast("iss-uhf",utc[8]).observed &&
          m.reference_current(25544,utc[8]-60.,utc[8]+60.),"Sparse packet validation failed");
    const auto error=[&](const satellite::Orbit& orbit) {
        double sum=0.;
        for (int j=-6;j<=6;++j) {
            const auto t=utc[8]+j*10.;
            sum+=std::pow(carrier(orbit,t)-carrier(truth,t),2);
        }
        return std::sqrt(sum/13.);
    };
    std::cout<<"ISS packet-only, three full and five two-burst passes, unseen RMS "
             <<error(parent)<<" -> "<<error(*fitted)<<" Hz\n";
    check(error(*fitted)<5. && error(*fitted)<.1*error(parent),"Sparse fit failed on an unseen pass");

    const auto fits=[&](const std::vector<Point>& track) {
        return bool(satellite::fitting::refresh_packet_orbit(parent,site,frequency,track));
    };
    check(fits(samples),"Reference packet fit failed");
    check(!satellite::fitting::refresh_orbit(parent,site,frequency,samples),
          "Unscreened ordinary path accepted provisional pairs");
    auto too_few=samples;
    std::erase_if(too_few,[&](const auto& p) {return p.first>utc[3]+61. && p.first<utc[6]-61.;});
    check(!fits(too_few),"Three pairs replaced two complete training visits");
    auto expired=samples;
    for (auto& p:expired) if (p.first<utc.front()+61.) p.first-=43.*day;
    check(!fits(expired),"An expired training anchor was counted");
    for (int bad:{2,6,7}) {
        auto altered=samples;
        for (auto& [t,hz]:altered) if (std::abs(t-utc[bad])<61.) hz+=60.;
        check(!fits(altered),"An incompatible pair or later pass was hidden by the other observations");
    }
    for (int missing:{0,6,7}) {
        auto altered=samples;
        std::erase_if(altered,[&](const auto& p) {
            const double dt=std::abs(p.first-utc[missing]);
            return dt<61. && dt!=30.;
        });
        check(!fits(altered),"A pair replaced the full training anchor or an independent later check");
    }
}

void short_return() {
    const satellite::Orbit truth(publication);
    const auto utc=peaks(truth);
    auto m=receiver();
    const auto observe=[&](double t){burst(m,t,carrier(truth,t)-75.);};
    for (int i=0;i<6;++i)
        for (int j=-6;j<=6;++j) observe(utc[i]+10.*j);
    const auto before=m.observation_count("iss-uhf");
    check(before==78,"Missing dense six-pass history");
    for (int j=-1;j<=1;++j) observe(utc[6]+40.*j);
    check(m.observation_count("iss-uhf")==before && m.last_observation(25544)==utc[6]+40.,
          "A short return displaced a dense history or went unobserved");
    for (int j=-6;j<0;++j) observe(utc[7]+10.*j);
    check(m.observation_count("iss-uhf")==before-13+6,
          "A new dense pass failed to replace the oldest complete arc");
}
}

int main() try {
    packet_only();
    short_return();
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
