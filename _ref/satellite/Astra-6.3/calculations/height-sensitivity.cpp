// Theoretical station-height sensitivity. Uses Data Pump's own Orbit::at.
// From the repository root, follow the recipe in ../height-sensitivity.md.
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/places.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

using namespace datapump::satellite;
namespace {
constexpr double c = 299792.458; // km/s
constexpr double start = 1797811200; // 2026-12-21 00:00:00 UTC
constexpr std::array heights{30.,100.,250.,1000.,3000.};
struct Error { double rx,tx; };
struct Maxima {
    int count = 0;
    double rx=0, tx=0, rx_slope=0, tx_slope=0, peak=0;
    void add(double elevation, Error d, Error before, Error after) {
        ++count;
        peak=std::max(peak,elevation);
        rx=std::max(rx,std::abs(d.rx));
        tx=std::max(tx,std::abs(d.tx));
        rx_slope=std::max(rx_slope,std::abs(after.rx-before.rx)); // one second
        tx_slope=std::max(tx_slope,std::abs(after.tx-before.tx));
    }
};
Site preset(std::string_view name) {
    for (const auto& p:satellite_places)
        if (p.name==name) return {p.site.latitude_deg,p.site.longitude_deg,0};
    throw std::runtime_error("preset missing");
}
Error delta(Mode m, const Position& zero, const Position& raised, double distance_km) {
    const double a=zero.range_rate_km_s, b=raised.range_rate_km_s;
    const double ratio=distance_km/zero.range_km;
    if (ratio>=1 || std::abs(b-a)>2*zero.fixed_speed_km_s*std::sin(.5*std::asin(ratio))+1e-11)
        throw std::runtime_error("range-rate envelope violated");
    const double q0=1-a/c, q1=1-b/c;
    // Form small differences directly to limit cancellation at microwave RF.
    return {-m.downlink_hz*(b-a)/c, m.uplink_hz*(b-a)/(c*q0*q1)};
}
void survey(Mode m, const Orbit& orbit) {
    const bool geo=m.norad==43700;
    Site site=preset(geo?"London":"Cedar Park TX");
    std::array<std::array<Maxima,4>,heights.size()> results{};
    for (int i=0; i<7*86400; i+=geo?60:1) {
        const double t=start+i;
        const auto zero=orbit.at(t,site).value();
        const double el=zero.elevation_deg;
        if (el<0) continue;
        const auto minus=orbit.at(t-.5,site).value(), plus=orbit.at(t+.5,site).value();
        for (std::size_t j=0;j<heights.size();++j) {
            Site assumed=site;
            assumed.altitude_m=heights[j];
            const double km=heights[j]/1000;
            const auto d=delta(m,zero,orbit.at(t,assumed).value(),km);
            const auto before=delta(m,minus,orbit.at(t-.5,assumed).value(),km);
            const auto after=delta(m,plus,orbit.at(t+.5,assumed).value(),km);
            results[j][0].add(el,d,before,after);
            results[j][el<5?1:el<75?2:3].add(el,d,before,after);
        }
    }
    constexpr std::array names{"all","0-5","5-75","75-90"};
    for (std::size_t j=0;j<heights.size();++j)
        for (std::size_t k=0;k<names.size();++k) {
            const auto& r=results[j][k];
            if (!r.count) continue;
            std::cout<<m.name<<','<<int(heights[j])<<','<<names[k]<<','<<r.count<<','
                     <<std::fixed<<std::setprecision(3)<<r.peak<<','<<std::setprecision(9)
                     <<r.rx<<','<<r.tx<<','<<r.rx_slope<<','<<r.tx_slope<<'\n';
        }
}
}
int main(int argc,char** argv) {
    auto elements=builtin_elements();
    if (argc==2) {
        std::ifstream in(argv[1]);
        elements.clear();
        std::string a,b;
        while (std::getline(in,a)) {
            if (!std::getline(in,b) || !elements.emplace(Orbit(a,b).norad(),Elements{a,b}).second)
                throw std::runtime_error("missing or duplicate orbit");
        }
    } else if (argc>2) return 2;
    std::cout<<"mode,delta_m,el_deg,n,peak_deg,rx_Hz,tx_Hz,rx_Hz_s,tx_Hz_s\n";
    for (auto mode:catalog()) {
        const auto& e=elements.at(mode.norad);
        survey(mode,Orbit(e.line1,e.line2));
    }
}
