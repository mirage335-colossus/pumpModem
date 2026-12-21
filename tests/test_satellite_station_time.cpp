#include "datapump/satellite/station_time.hpp"
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>

using namespace datapump::satellite;
namespace {
void check(bool x,const char* why) {if(!x)throw std::runtime_error(why);}
double at(int year,unsigned month,unsigned day,int hour=0,int minute=0,int second=0) {
    using namespace std::chrono;
    return duration<double>((sys_days{std::chrono::year{year}/month/day}+hours{hour}+minutes{minute}+seconds{second}).time_since_epoch()).count();
}
void offset(Site s,double utc,int seconds,std::string_view abbreviation) {
    const auto c=station_clock(s,utc);
    check(c.resolved&&c.status==StationClock::local,"station timezone unresolved");
    if(c.offset_seconds!=seconds||c.abbreviation!=abbreviation) {
        std::cerr<<c.zone<<' '<<c.offset_seconds<<' '<<c.abbreviation<<'\n';
        throw std::runtime_error("wrong civil offset or daylight-saving transition");
    }
}
}
int main() {
    try {
        const Site cedar{30.5129,-97.8187,0};
        const auto winter=at(2026,12,20,23,30),summer=at(2026,7,20,23,30);
        offset(cedar,winter,-21600,"CST");
        offset(cedar,summer,-18000,"CDT");
        check(station_clock(cedar,winter).zone=="America/Chicago","Cedar Park timezone name");
        check(station_time(cedar,winter)=="2026-12-20 17:30:00 CST (UTC-06:00)","local date format");
        check(station_time(cedar,summer,false)=="18:30:00 CDT (UTC-05:00)","short daylight time format");
        check(station_time(cedar,at(2027,1,1,2)).starts_with("2026-12-31 20:00:00 CST"),"local date failed to cross UTC midnight");
        offset(cedar,at(2026,3,8,7,59,59),-21600,"CST");
        offset(cedar,at(2026,3,8,8),-18000,"CDT");
        offset(cedar,at(2026,11,1,6,59,59),-18000,"CDT");
        offset(cedar,at(2026,11,1,7),-21600,"CST");
        offset({40.7128,-74.006,0},winter,-18000,"EST");
        offset({51.5074,-.1278,0},winter,0,"GMT");
        offset({51.5074,-.1278,0},summer,3600,"BST");
        offset({27.7172,85.324,0},winter,20700,"+0545");
        offset({28.6139,77.209,0},winter,19800,"IST");
        offset({-31.55,159.08,0},winter,39600,"+11");
        offset({-31.55,159.08,0},summer,37800,"+1030");
        // A sampled shared Chicago/New York polygon boundary at 36 N.
        offset({36,-84.746711,0},winter,-21600,"CST");
        offset({36,-84.706711,0},winter,-18000,"EST");
        check(!station_clock({36,-84.726711,0},winter).resolved,"ambiguous border chose one side");
        // Nearby sides of a civil boundary use their polygons, independent
        // of the meridian or the timezone selected on the test computer.
        offset({31.7619,-106.485,0},winter,-25200,"MST");
        offset({31.9973,-102.0779,0},winter,-21600,"CST");
        offset({33.4484,-112.074,0},summer,-25200,"MST");
        offset({32.2226,-110.9747,0},winter,-25200,"MST");
        offset({-23.55,-46.63,0},summer,-10800,"-03");
        offset({-23.55,-46.63,0},at(2005,1,1),-7200,"-02");
        offset({43.800000,87.583333,0},winter,28800,"CST");
        offset({41.902222,12.453056,0},winter,3600,"CET");
        offset({41.902222,12.453056,0},summer,7200,"CEST");
        offset({25.900000,-97.500000,0},winter,-21600,"CST");
        offset({25.900000,-97.500000,0},summer,-18000,"CDT");
        for(const Site p: {Site{43.800000,87.583333,0},Site{41.902222,12.453056,0},Site{25.900000,-97.500000,0}}) {
            auto rounded=p;rounded.latitude_deg+=2e-8;
            check(station_clock(rounded,winter).resolved,"rounded preset did not retain named timezone");
            auto neighbor=p;neighbor.latitude_deg+=1e-7;
            check(!station_clock(neighbor,winter).resolved,"preset timezone extrapolated to neighboring coordinates");
        }
        // The current boundary map is not a reconstruction of past borders.
        for(double lat:{-90.,std::nextafter(-90.,0.),std::nextafter(90.,0.),90.})
            for(double lon:{-180.,std::nextafter(-180.,0.),std::nextafter(180.,0.),180.}) {
                const auto edge=station_clock({lat,lon,0},winter);
                check(edge.status!=StationClock::invalid_site,"valid pole or antimeridian rejected");
            }
        check(!station_clock({0,0,0},winter).resolved&&
              station_time({0,0,0},winter).find("local zone unresolved")!=std::string::npos,"ocean silently assigned a civil zone");
        check(station_clock({91,0,0},winter).status==StationClock::invalid_site&&
              station_clock({0,std::numeric_limits<double>::quiet_NaN(),0},winter).status==StationClock::invalid_site,
              "invalid station accepted");
        check(station_clock(cedar,-1).status==StationClock::outside_dates&&
              station_clock(cedar,at(2101,1,1)).status==StationClock::outside_dates,
              "unknown time rules extrapolated");
        check(station_time(cedar,std::numeric_limits<double>::quiet_NaN())=="Time unavailable","invalid time converted");
        std::cout<<"Satellite station-time checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
