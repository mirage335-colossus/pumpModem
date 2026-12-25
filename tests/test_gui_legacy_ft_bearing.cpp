#include "../src/gui/legacy/ft_bearing.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <cmath>
#include <cstdint>
#include <limits>

using datapump::gui::legacy_ui::FtBearing;
using datapump::gui::legacy_ui::FtRegion;
using datapump::gui::ScanStation;
using datapump::gui::legacy_ui::ft_bearing;
using datapump::satellite::Site;

namespace {
void check(const auto& condition) {
    if(!condition)throw std::runtime_error("Invalid FT bearing geometry");
}
constexpr double pi=std::numbers::pi;
constexpr double rad=pi/180.;

std::uint16_t nearest_grid(double latitude,double longitude) {
    Site wanted{latitude,longitude,0};
    std::uint16_t best=0;
    double distance=std::numeric_limits<double>::infinity();
    for(unsigned grid=1;grid<=32400;++grid) {
        const auto center=FtRegion::center(static_cast<std::uint16_t>(grid));
        const double candidate=FtRegion::distance_km(wanted,*center);
        if(candidate<distance) {
            best=static_cast<std::uint16_t>(grid);
            distance=candidate;
        }
    }
    return best;
}

ScanStation station(double latitude,double longitude,unsigned radius=5) {
    ScanStation result{};
    result.site={latitude,longitude,0};
    result.radius_miles=radius;
    return result;
}

double bearing(const Site& from,const Site& to) {
    const double lat1=from.latitude_deg*rad,lat2=to.latitude_deg*rad;
    double dl=(to.longitude_deg-from.longitude_deg)*rad;
    dl=std::remainder(dl,2*pi);
    return std::atan2(std::sin(dl)*std::cos(lat2),
        std::cos(lat1)*std::sin(lat2)-std::sin(lat1)*std::cos(lat2)*std::cos(dl));
}

void cardinals_and_unit_vector() {
    const auto cardinal=[](double lat,double lon,double target_lat,double target_lon,
                        double east,double north) {
        const auto grid=nearest_grid(target_lat,target_lon);
        const auto result=ft_bearing(station(lat,lon),grid,0);
        check(result);
        check(std::abs(std::hypot(result->east,result->north)-1.)<1e-12);
        check(std::abs(result->east-east)<0.35);
        check(std::abs(result->north-north)<0.35);
        check(result->uncertainty_rad>0&&result->uncertainty_rad<35*rad);
    };
    cardinal(0.5,0.5,0.5,3.5,1,0);
    cardinal(0.5,0.5,0.5,-2.5,-1,0);
    cardinal(0.5,0.5,3.5,0.5,0,1);
    cardinal(3.5,0.5,0.5,0.5,0,-1);
}

void bounds_cover_cell_and_grow_monotonically() {
    const auto grid=nearest_grid(0.5,4.5);
    const auto center=FtRegion::center(grid);
    check(center);
    const auto base_station=station(0.5,0.5,0);
    const auto result=ft_bearing(base_station,grid,0);
    check(result);

    const unsigned n=grid-1;
    const unsigned south_square=n%10;
    const unsigned west_square=(n/10)%10;
    const unsigned south_field=(n/100)%18;
    const unsigned west_field=n/1800;
    const double south=-90.+south_field*10.+south_square;
    const double west=-180.+west_field*20.+west_square*2.;
    for(double lat:{south,south+1})for(double lon:{west,west+2}) {
        const double corner=bearing(base_station.site,{lat,lon,0});
        const double center_bearing=std::atan2(result->east,result->north);
        check(std::abs(std::remainder(corner-center_bearing,2*pi))<=
               result->uncertainty_rad+1e-12);
    }

    const auto larger_site=ft_bearing(station(0.5,0.5,50),grid,0);
    const auto moving=ft_bearing(base_station,grid,20);
    check(larger_site&&moving);
    check(larger_site->uncertainty_rad>result->uncertainty_rad);
    check(moving->uncertainty_rad>result->uncertainty_rad);
    check(ft_bearing(station(0.5,0.5,5),grid,0)); // 300–500 km class path.
}

void polar_and_dateline_geometry_is_finite() {
    for(const auto [lat,lon,target_lat,target_lon]:{
            std::array<double,4>{85,179.5,83,-179.5},
            std::array<double,4>{-85,-179.5,-83,179.5},
            std::array<double,4>{89.5,45,87.5,135}}) {
        const auto result=ft_bearing(station(lat,lon,5),nearest_grid(target_lat,target_lon),0);
        check(result);
        check(std::isfinite(result->east)&&std::isfinite(result->north));
        check(std::isfinite(result->uncertainty_rad));
        check(std::abs(std::hypot(result->east,result->north)-1.)<1e-12);
    }
}

void rejects_invalid_or_ambiguous_inputs() {
    const auto polar=nearest_grid(87.5,135);
    check(!ft_bearing(station(89.995,45,5),polar,0));
    check(!ft_bearing(station(89.5,45,5),polar,50));
    const auto valid_grid=nearest_grid(0.5,4.5);
    check(!ft_bearing(station(0.5,0.5),0,0));
    check(!ft_bearing(station(0.5,0.5),valid_grid,-1));
    check(!ft_bearing(station(0.5,0.5),valid_grid,
                       std::numeric_limits<double>::quiet_NaN()));
    check(!ft_bearing(station(0.5,0.5),valid_grid,801));
    check(!ft_bearing(station(0.5,0.5,501),valid_grid,0));
    check(!ft_bearing(station(91,0),valid_grid,0));
    check(!ft_bearing(station(0,std::numeric_limits<double>::infinity()),valid_grid,0));
    const auto nearby=nearest_grid(0.5,0.5);
    check(!ft_bearing(station(0.5,0.5),nearby,0));
    check(!ft_bearing(station(0.5,0.5),nearest_grid(0.5,8.5),0));
    check(!ft_bearing(station(0.5,0.5),valid_grid,800));
}
} // namespace

int main() {
    cardinals_and_unit_vector();
    bounds_cover_cell_and_grow_monotonically();
    polar_and_dateline_geometry_is_finite();
    rejects_invalid_or_ambiguous_inputs();
}
