#include "datapump/satellite/terrain.hpp"
#include "datapump/satellite/places.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace datapump::satellite;
void check(bool ok,const char* message) {
    if(!ok) throw std::runtime_error(message);
}
}

int main() {
    try {
        const auto inf=std::numeric_limits<double>::infinity();
        const auto nan=std::numeric_limits<double>::quiet_NaN();
        check(terrain_height_m(nan,17)==0 && terrain_height_m(0,inf)==0 &&
              terrain_height_m(91,0)==0 && terrain_height_m(-91,10)==0 &&
              terrain_height_m(10,181)==0 && terrain_height_m(-10,-181)==0,
              "invalid coordinate was used for terrain lookup");
        for(double lat:{-90.,-75.,-10.,0.,30.,70.,90.})
            check(terrain_height_m(lat,-180)==terrain_height_m(lat,180),"date line mismatch");
        check(terrain_height_m(0,-140)==0 && terrain_height_m(0,0)==0 &&
              terrain_height_m(43,34)==0 && terrain_height_m(90,0)==0,
              "ocean floor reported as surface elevation");
        check(terrain_height_m(-90,120)>2000 && terrain_height_m(-90,120)<3500,
              "Antarctic surface ice not represented");
        check(terrain_height_m(31.5,35.5)<-250 && terrain_height_m(41,50)<0 &&
              terrain_height_m(41,50)>-50,"inland depression or Caspian bottom");
        check(terrain_height_m(27.99,86.93)>6500 && terrain_height_m(35.32,138.73)==1843,
              "lost high-relief cell");
        // Retain the exact source pixels near common places including different
        // hemispheres. These are cell means, not surveyed city elevations.
        check(terrain_height_m(30.5129,-97.8187)==286 &&
              terrain_height_m(39.739167,-104.984167)==1596 &&
              terrain_height_m(-16.5,-68.15)==3724 &&
              terrain_height_m(35.676,139.65)==41,
              "preset neighbourhood pixel mismatch");
        for(const auto& city:satellite_places) {
            auto h=terrain_height_m(city.site.latitude_deg,city.site.longitude_deg);
            check(std::isfinite(h) && h>=-500 && h<=9000,"invalid city estimate");
        }
        for(int lat=-90;lat<90;++lat) for(int lon=-180;lon<180;++lon) {
            auto h=terrain_height_m(lat+.5,lon+.5);
            check(std::isfinite(h) && h>=-500 && h<=9000,"invalid degree square");
        }
        std::cout<<"satellite terrain tests passed\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
