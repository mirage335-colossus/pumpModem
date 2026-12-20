#include "datapump/satellite/recovery.hpp"
#include "datapump/satellite/storage.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace datapump::satellite;
namespace {
constexpr char line1[] = "1 44909U 19096E   20121.19801016  .00000010  00000-0  00000+0 0  9993";
constexpr char line2[] = "2 44909  82.5240  27.3787 0217431 339.6534  19.6000 12.79706684 16018";
constexpr double beacon = 435605000;
constexpr double c = 299792.458;
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
void scan() {
    Mode m{44909, "RS-44", 145965000, 435640000, 60000, true, beacon, ""};
    auto first = scan_center_hz(m, 0);
    check(first == beacon, "first beacon dwell");
    check(scan_center_hz(m, 39) == first && scan_center_hz(m, 40) != first,
          "40-second dwell");
    std::vector<double> tiles;
    for (int k = 0; k < 60; ++k) tiles.push_back(scan_center_hz(m, 40.0 * k));
    std::sort(tiles.begin(), tiles.end());
    tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
    check(tiles.size() > 35, "scan covers Doppler-expanded passband");
    Mode separated{1, "separate beacon", 145000000, 435000000, 12000,
                   false, 436000000, ""};
    tiles.clear();
    for (int k=0; k<1200; ++k) tiles.push_back(scan_center_hz(separated, 40.0*k));
    for (double f : {435000000.0-6000-435000000.0*30e-6,
                     435000000.0+6000+435000000.0*30e-6,
                     436000000.0*(1-30e-6),436000000.0*(1+30e-6)}) {
        check(std::any_of(tiles.begin(),tiles.end(),[&](double x) {return std::abs(x-f)<1200;}),
              "scan covers separate beacon and passband Doppler limits");
    }
    check(scan_center_hz(m, std::numeric_limits<double>::quiet_NaN()) == 0, "invalid time");
    tiles.clear();
    for (int k=0;k<200;++k) tiles.push_back(scan_beacon_hz(separated,40.0*k));
    for (double f : {436000000.0-(436000000.0*30e-6+500),
                     436000000.0+(436000000.0*30e-6+500),436000000.0}) {
        check(std::any_of(tiles.begin(),tiles.end(),[&](double x) {return std::abs(x-f)<1200;}),
              "beacon-only sweep covers Doppler and guard");
    }
    separated.beacon_hz=0;
    check(scan_beacon_hz(separated,0)==0 &&
          scan_beacon_hz(m,std::numeric_limits<double>::quiet_NaN())==0,
          "missing beacon or invalid time");
}
void recovery() {
    Orbit orbit(line1, line2);
    Site site{40,-78,0};
    Adjustment truth{240, 0.00007, orbit.epoch_utc()};
    Recovery recovery;
    Recovery restored;
    Recovery inconsistent;
    Predictions forecast;
    bool retired=false;
    Recovery::Fit detached;
    double holdout_utc = 0;
    std::vector<std::pair<double,double>> saved;
    check(!recovery.observe(orbit,site,beacon,orbit.epoch_utc(),beacon+100000),
          "out of band observation");
    check(!adjusted_position(orbit, 1, {91,0,0}, truth), "invalid site");
    std::optional<Adjustment> result;
    double t = orbit.epoch_utc() + 86400;
    int passes = 0;
    while (passes < 5 && t < orbit.epoch_utc() + 12*86400) {
        auto p = adjusted_position(orbit,t,site,truth);
        if (p && p->elevation_deg > 15) {
            int samples = 0;
            for (int j=0; j<9; ++j) {
                double at=t + 15*j;
                auto q=adjusted_position(orbit,at,site,truth);
                if (!q || q->elevation_deg < 0) break;
                ++samples;
                const double rf=beacon*(1-q->range_rate_km_s/c)+42;
                // Four mutually consistent passes, then a conflicting one.
                // A single fresh observation must not erase a validated fit.
                auto validate=inconsistent.prepare(orbit,site,beacon,at,rf+(passes==4?400:0));
                if(validate) {
                    auto candidate=validate();
                    const bool changed=forecast.finish_validation(44909,candidate);
                    if(passes==4&&changed&&!candidate)retired=true;
                }
                if(passes==4&&j==0)
                    check(forecast.adjustments.contains(44909),"premature validation expiry");
                auto value = recovery.observe(orbit,site,beacon,at,
                    rf);
                if (value) result=value;
                if (passes<3) saved.emplace_back(at,rf);
                else if (passes==3) {
                    if (j==0) {
                        for (auto it=saved.rbegin();it!=saved.rend();++it)
                            restored.seed(orbit,site,beacon,it->first,it->second);
                        const auto values=restored.samples();
                        check(values.size()==saved.size() &&
                              std::is_sorted(values.begin(),values.end()),"sorted restored samples");
                    }
                    if (!detached) {
                        detached=restored.prepare(orbit,site,beacon,at,rf);
                        if(detached) {
                            holdout_utc=at;
                            restored.reset();
                        }
                    }
                }
            }
            if (samples >= 3) {
                ++passes;
                t += 1800;
            } else t += 60;
        } else t += 60;
    }
    check(passes >= 4, "synthetic pass generation");
    check(result.has_value(), "validated correction");
    check(retired&&forecast.adjustments.empty(),"rejected later pass retained a correction");
    check(bool(detached),"restored training data prepares a fit");
    const auto restored_result=detached();
    check(restored_result.has_value(),"detached fit survives reset");
    check(restored_result->reference_utc==holdout_utc,"fit freshness starts at holdout");
    const double future=t+3600;
    auto predicted=adjusted_position(orbit,future,site,*result);
    auto actual=adjusted_position(orbit,future,site,truth);
    check(predicted && actual, "future position");
    check(std::abs(predicted->range_rate_km_s-actual->range_rate_km_s)*beacon/c < 20,
          "future Doppler forecast");
    const auto restored_future=adjusted_position(orbit,future,site,*restored_result);
    check(restored_future&&std::abs(restored_future->range_rate_km_s-actual->range_rate_km_s)*beacon/c<20,
          "reanchored detached fit preserves future trajectory");
    recovery.reset();
    check(!recovery.observe(orbit,site,beacon,t,beacon), "reset clears observations");
}
void better_baseline() {
    // Give three training passes a small phase-shaped measurement error.
    // The frozen baseline bias then predicts the fourth pass more accurately
    // than the phase fit, even though both meet the absolute error gates.
    Orbit orbit(line1,line2);
    Site site{40,-78,0};
    Recovery r;
    int passes=0,training=0;
    double sum=0;
    Recovery::Fit fitted;
    for(double t=orbit.epoch_utc()+86400;passes<4&&t<orbit.epoch_utc()+10*86400;t+=60) {
        auto p=orbit.at(t,site);
        if(!p||p->elevation_deg<15)continue;
        for(int j=0;j<9;++j) {
            const double at=t+15*j;
            const auto reference=orbit.at(at,site);
            const auto shifted=adjusted_position(orbit,at,site,{.15,0,at});
            check(reference&&shifted,"missing baseline test orbit");
            const double ideal=beacon*(1-reference->range_rate_km_s/c);
            double rf;
            if(passes<3) {
                rf=beacon*(1-shifted->range_rate_km_s/c)+42;
                sum+=rf-ideal;
                ++training;
            } else rf=ideal+sum/training+.01*(j%2?1:-1);
            if(auto fit=r.prepare(orbit,site,beacon,at,rf))fitted=std::move(fit);
        }
        ++passes;
        t+=1800;
    }
    check(fitted&&!fitted(),"accepted a phase fit worse than the original forecast");
}
void false_association() {
    Orbit orbit(line1,line2);
    Site site{40,-78,0};
    Recovery r;
    bool accepted=false;
    int passes=0;
    for (double t=orbit.epoch_utc()+86400; passes<5 && t<orbit.epoch_utc()+10*86400; t+=60) {
        auto p=orbit.at(t,site);
        if (!p || p->elevation_deg < 25) continue;
        for (int j=0;j<7;++j) {
            // A moving but unrelated tone. The frequency is not a beacon
            // Doppler curve and should not pass the independent holdout.
            double rf=beacon+400*std::sin(0.09*j+1.7*passes)+40*j*j;
            if (r.observe(orbit,site,beacon,t+j*12,rf)) accepted=true;
        }
        ++passes;
        t+=1800;
    }
    check(passes>=4 && !accepted,"reject unrelated frequency tracks");
}
void persistence() {
    Orbit orbit(line1,line2);
    Site site{40,-78,0};
    Recovery r;
    double t=orbit.epoch_utc();
    for (int pass=0;pass<9;++pass)
        for (int j=0;j<24;++j)
            r.seed(orbit,site,beacon,t+pass*6000+j*8,beacon+j);
    auto samples=r.samples();
    check(samples.size()==96 && std::is_sorted(samples.begin(),samples.end()),
          "bounded chronological retained samples");
    check(!r.observe(orbit,site,beacon,samples.back().first,beacon),
          "duplicate live input");
    r.seed(orbit,{41,-78,0},beacon,t,beacon);
    check(r.samples().size()==1,"changed site resets history");
    r.reset();
    check(r.samples().empty(),"reset clears persisted samples");
}
}
int main() {
    try { scan(); recovery(); better_baseline(); false_association(); persistence(); std::cout << "Satellite recovery checks passed\n"; }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
