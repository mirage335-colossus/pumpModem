#include "datapump/satellite/illumination.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace datapump::satellite;
namespace {
void check(bool ok,const char* message) {
    if(!ok) throw std::runtime_error(message);
}
Position at(double lat,double lon,double height) {
    return {lat,lon,height,0,0,0,0};
}
void tests() {
    // J2000 noon UTC. The Sun is near longitude +0.8 degrees and
    // declination -23.0 degrees. An equatorial LEO can enter shadow
    // on the night side, whereas a GEO at the same longitude misses it.
    constexpr double j2000=946728000.;
    check(sunlight_fraction(at(0,0,600),j2000)==1.,"sunward LEO");
    check(sunlight_fraction(at(0,180,600),j2000)==0.,"night-side LEO");
    check(sunlight_fraction(at(0,180,35786),j2000)==1.,"solstice GEO");
    // Independent ray integration against WGS-84 at J2000, using
    // subsolar longitude 0.82°, declination -23.03°, distance 147.1 Mkm.
    // A 400x400 equal-area solar disk grid gives 0.4729. The approximate
    // subsolar coordinates and disk/limb approximations limit comparison.
    check(std::abs(sunlight_fraction(at(0,117,600),j2000)-.4729)<.03,
          "partial eclipse disagrees with independent rays");
    // March 2024 equinox, 03:06 UTC. Near longitude 135 degrees
    // the Sun is high; the opposite GEO passes through the shadow.
    constexpr double march=1710903960.;
    const auto equinox=solar_direction(march);
    check(equinox&&std::abs(equinox->z)<.002&&equinox->x<-.65&&equinox->y>.65,
          "March day/night boundary should cross both poles");
    check(sunlight_fraction(at(0,135,35786),march)==1.,"equinox sunward GEO");
    check(sunlight_fraction(at(0,-45,35786),march)==0.,"equinox shadow GEO");
    // June solstice, 20:51 UTC. The Sun is ~23.44 degrees north.
    constexpr double june=1718916660.;
    const auto summer=solar_direction(june);
    check(summer&&summer->z>.39&&summer->z<.40,"June polar daylight");
    check(sunlight_fraction(at(0,48,35786),june)==1.,"June GEO misses shadow");
    check(sunlight_fraction(at(0,48,600),june)==0.,"June LEO enters shadow");
    // Find a solar limb crossing. The partial phase must be continuous,
    // bounded and monotonic, with a finite width in longitude.
    double dark=-45.,light=0.;
    for(int i=0;i<60;++i) {
        const double middle=(dark+light)/2;
        if(sunlight_fraction(at(0,middle,35786),march)<.5) dark=middle;
        else light=middle;
    }
    const double mid=(dark+light)/2;
    const double f=sunlight_fraction(at(0,mid,35786),march);
    check(std::abs(f-.5)<1e-6,"partial disk midpoint");
    const double lo=sunlight_fraction(at(0,mid-.1,35786),march);
    const double hi=sunlight_fraction(at(0,mid+.1,35786),march);
    check(lo<f&&f<hi&&lo>=0&&hi<=1,"partial disk monotonicity");
    check(sunlight_fraction(at(91,0,600),march)==0&&
          sunlight_fraction(at(0,181,600),march)==0&&
          sunlight_fraction(at(0,0,-1),march)==0&&
          sunlight_fraction(at(0,0,100001),march)==0&&
          sunlight_fraction(at(0,0,600),std::numeric_limits<double>::quiet_NaN())==0&&
          sunlight_fraction(at(std::numeric_limits<double>::infinity(),0,600),march)==0,
          "invalid input must be dark");
}
}
int main() {
    try { tests(); }
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"Satellite illumination checks passed\n";
}
