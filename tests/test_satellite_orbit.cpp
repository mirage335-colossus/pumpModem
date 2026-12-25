#include "datapump/satellite/orbit.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
using namespace datapump::satellite;
constexpr char rs1[] = "1 44909U 19096E   20121.19801016  .00000010  00000-0  00000+0 0  9993";
constexpr char rs2[] = "2 44909  82.5240  27.3787 0217431 339.6534  19.6000 12.79706684 16018";
// Vallado SGP4-VER.TLE case 25954, AMC-4, low-inclination deep space.
constexpr char geo1[] = "1 25954U 99060A   04039.68057285 -.00000108  00000-0  00000-0 0  6847";
constexpr char geo2[] = "2 25954   0.0004 243.8136 0001765  15.5294  22.7134  1.00271289 15615";
void check(bool ok, const char* msg) { if (!ok) throw std::runtime_error(msg); }
void near(double a, double b, double eps, const char* msg) { check(std::abs(a-b) <= eps, msg); }
std::string checksum(std::string s) {
    int sum=0;
    for (int i=0;i<68;++i) {
        if (s[i]>='0' && s[i]<='9') sum += s[i]-'0';
        else if (s[i]=='-') ++sum;
    }
    s[68] = char('0'+sum%10);
    return s;
}
void reject(std::string a, std::string b) {
    try { Orbit o(a,b); }
    catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("invalid TLE accepted");
}
void leo() {
    Orbit orbit(rs1,rs2);
    check(orbit.norad()==44909,"catalog number");
    near(orbit.epoch_utc(),1588221908.077824,2e-6,"epoch UTC");
    check(orbit.period_seconds()>6740 && orbit.period_seconds()<6760,"LEO period");
    // Independent SGP4 2.25 / WGS-72 and WGS-84 observer reference,
    // _ref/satellite/Astra-6.3/calculations/tracking_comparison.txt.
    struct Sample { double t,az,el,range,rate; };
    constexpr Sample samples[]{
        {1588350733,139.658207,22.655966,2374.232371,-4.312340730},
        {1588350973,88.235444,39.830713,1789.903605,0.072051799},
        {1588351213,36.486999,24.477926,2396.489078,4.334602574}
    };
    for (auto x:samples) {
        auto p=orbit.at(x.t,{40,-90,0});
        check(p.has_value(),"LEO propagation");
        near(p->azimuth_deg,x.az,3e-6,"LEO azimuth");
        near(p->elevation_deg,x.el,3e-6,"LEO elevation");
        near(p->range_km,x.range,2e-5,"LEO range");
        near(p->range_rate_km_s,x.rate,2e-7,"LEO rate");
        auto before=orbit.at(x.t-.05,{40,-90,0});
        auto after=orbit.at(x.t+.05,{40,-90,0});
        check(before && after,"LEO derivative samples");
        near((after->range_km-before->range_km)/.1,p->range_rate_km_s,1e-4,
             "LEO range rate sign");
    }
    check(!orbit.at(std::numeric_limits<double>::quiet_NaN(),{}),"NaN time");
    check(!orbit.at(0,{91,0,0}) && !orbit.at(0,{0,181,0}),"invalid coordinates");
    check(!orbit.at(1e30,{}),"unbounded time");
}
void deep() {
    Orbit orbit(geo1,geo2), copy=orbit;
    check(orbit.norad()==25954,"deep catalog number");
    check(orbit.period_seconds()>85000 && orbit.period_seconds()<88000,"deep period");
    auto p=orbit.at(1077193200.,{40,-90,0}); // exercises deep-space resonance
    check(p.has_value(),"deep propagation");
    // Compare exact UTC 2004-02-08 16:20:00 against independent reference.
    constexpr double t=1076257200.;
    auto ref=copy.at(t,{40,-90,0});
    check(ref.has_value(),"deep reference");
    near(ref->azimuth_deg,196.904648,2e-5,"deep azimuth");
    near(ref->elevation_deg,42.365685,2e-5,"deep elevation");
    near(ref->range_km,37588.631196,2e-4,"deep range");
    near(ref->range_rate_km_s,0.000077671,2e-8,"deep rate");
    auto again=orbit.at(t,{40,-90,0});
    check(again.has_value(),"deep repeat");
    near(again->range_km,ref->range_km,1e-9,"deep order independence");
    near(again->range_rate_km_s,ref->range_rate_km_s,1e-12,"deep state independence");
}
void direct_elements() {
    Orbit from_tle(geo1,geo2);
    Orbit direct=Orbit::from_mean_elements(25954,from_tle.epoch_utc(),
        0.0004,243.8136,0.0001765,15.5294,22.7134,1.00271289);
    check(direct.norad()==from_tle.norad(),"direct element catalog number");
    near(direct.epoch_utc(),from_tle.epoch_utc(),1e-9,"direct element epoch");
    near(direct.period_seconds(),from_tle.period_seconds(),1e-9,"direct element period");
    for(double dt:{0.,120.,7200.}) {
        auto a=from_tle.at(from_tle.epoch_utc()+dt,{40,-90,0});
        auto b=direct.at(direct.epoch_utc()+dt,{40,-90,0});
        check(a&&b,"direct element propagation");
        near(a->range_km,b->range_km,1e-8,"direct element range parity");
        near(a->range_rate_km_s,b->range_rate_km_s,1e-11,"direct element range-rate parity");
        near(a->azimuth_deg,b->azimuth_deg,1e-10,"direct element azimuth parity");
    }
    const auto angle=Orbit::sidereal_rad(direct.epoch_utc());
    check(std::isfinite(angle)&&angle>=-3.141592653589793&&angle<=3.141592653589793,
          "sidereal angle range");
    for(double t:{std::numeric_limits<double>::quiet_NaN(),
                  std::numeric_limits<double>::infinity(),1.e12}) {
        try { (void)Orbit::sidereal_rad(t); }
        catch(const std::invalid_argument&) { continue; }
        throw std::runtime_error("invalid sidereal time accepted");
    }
}
void invalid_direct_elements() {
    const double epoch=1588221908.077824;
    const auto reject=[](auto call) {
        try { call(); }
        catch(const std::invalid_argument&) { return; }
        throw std::runtime_error("invalid direct elements accepted");
    };
    reject([&]{(void)Orbit::from_mean_elements(0,epoch,98,20,.01,20,20,14);});
    reject([&]{(void)Orbit::from_mean_elements(100000,epoch,98,20,.01,20,20,14);});
    reject([&]{(void)Orbit::from_mean_elements(44909,NAN,98,20,.01,20,20,14);});
    reject([&]{(void)Orbit::from_mean_elements(44909,epoch,181,20,.01,20,20,14);});
    reject([&]{(void)Orbit::from_mean_elements(44909,epoch,98,360,.01,20,20,14);});
    reject([&]{(void)Orbit::from_mean_elements(44909,epoch,98,20,-.01,20,20,14);});
    reject([&]{(void)Orbit::from_mean_elements(44909,epoch,98,20,1.,20,20,14);});
    reject([&]{(void)Orbit::from_mean_elements(44909,epoch,98,20,.01,360,20,14);});
    reject([&]{(void)Orbit::from_mean_elements(44909,epoch,98,20,.01,20,-1,14);});
    reject([&]{(void)Orbit::from_mean_elements(44909,epoch,98,20,.01,20,20,0);});
    reject([&]{(void)Orbit::from_mean_elements(44909,epoch,98,20,.01,20,20,20.1);});
}
void parsing() {
    std::string a=rs1,b=rs2;
    a[68]='0'; reject(a,b);
    a=rs1; a[2]='1'; reject(checksum(a),b);
    a=rs1; a[20]='9'; a[21]='9'; a[22]='9'; reject(checksum(a),b);
    a=rs1; a[62]='4'; reject(checksum(a),b);
    b=rs2; b[26]='X'; reject(a,checksum(b));
    a=rs1; b=rs2;
    a.replace(2,5,"E8493"); b.replace(2,5,"E8493");
    Orbit alpha(checksum(a),checksum(b));
    check(alpha.norad()==148493,"Alpha-5 catalog number");
    a=rs1; b=rs2;
    a.replace(2,5,"I0000"); b.replace(2,5,"I0000");
    reject(checksum(a),checksum(b));
    // Compiled QO-100 record, with a blank sign on the
    // zero BSTAR exponent. CelesTrak specifies an explicit sign, so this
    // is a compatibility extension. See https://celestrak.org/columns/v04n03/
    constexpr char qo1[] = "1 43700U 18090A   26353.79703083  .00000171  00000-0  00000 0 0  9996";
    constexpr char qo2[] = "2 43700   0.0134  46.9767 0002432 262.5437  91.6123  1.00272198 29534";
    Orbit blank_exponent(qo1,qo2);
    a=qo1; a[59]='+';
    Orbit explicit_exponent(a,qo2);
    auto p=blank_exponent.at(blank_exponent.epoch_utc(),{40,-90,0});
    auto q=explicit_exponent.at(explicit_exponent.epoch_utc(),{40,-90,0});
    check(blank_exponent.norad()==43700 && p && q,"blank exponent compatibility");
    near(p->range_km,q->range_km,1e-9,"blank exponent value");
    a=qo1; a[59]='X'; reject(checksum(a),qo2);
}
}
int main() {
    try { leo(); deep(); direct_elements(); invalid_direct_elements(); parsing(); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
    std::cout << "Satellite orbit checks passed\n";
}
