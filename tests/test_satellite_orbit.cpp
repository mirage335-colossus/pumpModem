#include "datapump/satellite/orbit.hpp"

#include <array>
#include <cmath>
#include <chrono>
#include <iostream>
#include <limits>
#include <numbers>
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
    const auto exported=direct.tle(25954);
    check(exported.line1=="1 25954U          04039.68057285  .00000000  00000-0  00000-0 0    16",
          "direct TLE line 1 golden");
    check(exported.line2=="2 25954   0.0004 243.8136 0001765  15.5294  22.7134  1.00271289    02",
          "direct TLE line 2 golden");
    check(exported.line1.size()==69&&exported.line2.size()==69,
          "TLE lines are not fixed 69-character records");
    Orbit reparsed(exported.line1,exported.line2);
    near(reparsed.mean_elements().revs_per_day,1.00271289,1e-12,
         "TLE export preserves direct mean motion");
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
    const auto original=Orbit(a,b).tle(44909);
    check(original.line1==a&&original.line2==b,"catalog TLE source preservation");
    bool renumber_rejected=false;
    try { (void)Orbit(a,b).tle(44910); }
    catch(const std::invalid_argument&) { renumber_rejected=true; }
    check(renumber_rejected,"catalog TLE renumbering accepted");
    a[68]='0'; reject(a,b);
    a=rs1; a[2]='1'; reject(checksum(a),b);
    a=rs1; a[20]='9'; a[21]='9'; a[22]='9'; reject(checksum(a),b);
    a=rs1; a[62]='4'; reject(checksum(a),b);
    b=rs2; b[26]='X'; reject(a,checksum(b));
    a=rs1; b=rs2;
    a.replace(2,5,"E8493"); b.replace(2,5,"E8493");
    Orbit alpha(checksum(a),checksum(b));
    check(alpha.norad()==148493,"Alpha-5 catalog number");
    const auto alpha_export=alpha.tle(148493);
    check(alpha_export.line1==checksum(a)&&alpha_export.line2==checksum(b),
          "Alpha-5 source TLE preservation");
    bool alpha_renumber_rejected=false;
    try { (void)alpha.tle(1); }
    catch(const std::invalid_argument&) { alpha_renumber_rejected=true; }
    check(alpha_renumber_rejected,"Alpha-5 TLE renumbering accepted");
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
void full_precision_gp() {
    GeneralPerturbations gp{44909,1588221908.077824,82.52401234,27.37871234,
        .02174314567,339.65341234,19.60001234,12.79706684567,
        .0000924834123,1.23456789e-7,-2.3456789e-8};
    Orbit exact(gp);
    check(exact.gp()==gp,"numeric GP fields changed during initialization");
    const auto rounded=exact.tle(44909);
    check(rounded.line1.size()==69&&rounded.line2.size()==69,"numeric GP TLE widths");
    check(rounded.line1.substr(33,10)==" .00000012"&&
          rounded.line1.substr(44,8)=="-23457-7"&&
          rounded.line1.substr(53,8)==" 92483-4",
          "numeric GP rates or BSTAR were not represented in the TLE");
    Orbit from_tle(rounded.line1,rounded.line2);
    check(from_tle.gp()!=exact.gp(),"GP export unexpectedly retained excess TLE precision");
    Orbit through_pair(Elements{rounded.line1,rounded.line2,gp});
    check(through_pair.gp()==gp,"paired GP did not drive propagation");
    for(double dt:{0.,120.,86400.,7.*86400.}) {
        const auto a=exact.at(gp.epoch_utc+dt,{40,-90,0});
        const auto b=through_pair.at(gp.epoch_utc+dt,{40,-90,0});
        check(a&&b,"numeric GP propagation failed");
        near(a->range_km,b->range_km,1e-12,"paired GP propagation differs");
        near(a->range_rate_km_s,b->range_rate_km_s,1e-13,"paired GP rate differs");
    }
    const auto alpha=exact.tle(100001);
    check(alpha.line1.substr(2,5)=="A0001"&&alpha.line2.substr(2,5)=="A0001",
          "Alpha-5 export catalog fields");
    check(Orbit(alpha.line1,alpha.line2).norad()==100001,"Alpha-5 export identity");

    // A recovery fit may retain a real Alpha-5 spacecraft identity while
    // remaining an observed, unpublished orbit. Do not let a temporary
    // five-digit recovery number get silently promoted into Alpha-5.
    constexpr int synthetic_alpha5=101234;
    const MeanElements observed_mean{97.4384,65.5275,.0004861,173.1825,186.9476,15.18256293};
    const auto observed=Orbit::from_observed_elements(synthetic_alpha5,1798154071.456032038,
        observed_mean,1.0759e-4);
    check(observed.norad()==synthetic_alpha5&&!observed.published()&&!observed.receive_only(),
          "observed Alpha-5 fit was marked as a publication");
    const auto observed_tle=observed.tle(synthetic_alpha5);
    check(observed_tle.line1.substr(2,5)=="A1234"&&observed_tle.line2.substr(2,5)=="A1234"&&
          Orbit(observed_tle.line1,observed_tle.line2).norad()==synthetic_alpha5,
          "observed Alpha-5 identity did not round-trip through TLE");
    const auto observed_pair=Elements{observed_tle.line1,observed_tle.line2,observed.gp()};
    check(Orbit(observed_pair).gp()==observed.gp(),
          "observed Alpha-5 GP/TLE pair did not preserve its full-precision fit");
    bool observed_alpha5_renumber_rejected=false;
    try { (void)observed.tle(101099); }
    catch(const std::invalid_argument&) { observed_alpha5_renumber_rejected=true; }
    check(observed_alpha5_renumber_rejected,"observed Alpha-5 fit was exported under a different identity");

    const auto curve=Orbit::receive_curve(synthetic_alpha5,1798154071.456032038,observed_mean,1.e-3);
    check(curve.norad()==synthetic_alpha5&&curve.receive_only()&&!curve.published(),
          "Alpha-5 receive curve changed publication or receive-only state");
    check(curve.at(curve.epoch_utc(),{30.5,-97.8,0}).has_value(),
          "Alpha-5 receive curve failed at its fit epoch");

    auto mismatched=gp;
    mismatched.node_deg+=.001;
    bool rejected=false;
    try { (void)Orbit(Elements{rounded.line1,rounded.line2,mismatched}); }
    catch(const std::invalid_argument&) { rejected=true; }
    check(rejected,"mismatched GP/TLE pair accepted");
    auto invalid=gp;
    invalid.bstar=std::numeric_limits<double>::quiet_NaN();
    rejected=false;
    try { (void)Orbit(invalid); }
    catch(const std::invalid_argument&) { rejected=true; }
    check(rejected,"non-finite GP field accepted");
    auto recovered=Orbit::from_mean_elements(44909,gp.epoch_utc,gp.inclination_deg,
        gp.node_deg,gp.eccentricity,gp.perigee_deg,gp.mean_anomaly_deg,gp.revs_per_day);
    rejected=false;
    try { (void)recovered.tle(100001); }
    catch(const std::invalid_argument&) { rejected=true; }
    check(rejected,"legacy recovered orbit unexpectedly gained Alpha-5 export");
}

void published_precision() {
    // Numeric inputs from AMSAT-GeneralPerturbations.kvn on 2026-12-25.
    // Compare representations of one fit at the same instant. Neither
    // trajectory is independent truth about the actual satellite.
    constexpr GeneralPerturbations samples[]{
        {44909,1798163468.927423954,82.52,212.8551,.02183292,58.1763,304.0393,
         12.79751085,9.1172455e-05,3.5e-07,0},
        {43803,1798154071.456032038,97.3894,62.9989,.0003884,316.0696,44.024,
         15.39642864,.00036531546,.00014334,0}
    };
    auto enu=[](const Orbit& orbit,double utc) {
        const auto p=orbit.at(utc,{30.5,-97.8,0});
        check(p.has_value(),"Published GP propagation failed");
        const double az=p->azimuth_deg*std::numbers::pi/180;
        const double el=p->elevation_deg*std::numbers::pi/180;
        const double r=p->range_km*1000;
        return std::array{r*std::cos(el)*std::sin(az),r*std::cos(el)*std::cos(az),r*std::sin(el)};
    };
    for(const auto& gp:samples) {
        auto elements=Orbit(gp).tle(gp.norad);
        const Orbit rounded(elements);
        elements.precise=gp;
        const Orbit precise(elements);
        for(int day:{0,7,30}) {
            const auto t=gp.epoch_utc+day*86400.;
            const auto a=enu(precise,t), b=enu(rounded,t);
            const double meters=std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);
            std::cout<<gp.norad<<" day "<<day<<" TLE rounding separation "<<meters<<" m\n";
            check(std::isfinite(meters)&&meters<1000,"Unexpected GP/TLE propagation difference");
            if(day==30)check(meters>.01,"Extra published precision was lost");
        }
    }
}
void tle_epoch_and_rounding() {
    using namespace std::chrono;
    const auto unix_seconds=[](int y,unsigned m,unsigned d,double seconds=0.0) {
        using namespace std::chrono;
        return static_cast<double>(sys_days{year{y}/month{m}/day{d}}.time_since_epoch().count())
             * 86400.0 + seconds;
    };
    const auto make=[](double t,double inc=98.123456,double node=359.999999,
                       double ecc=.00123456) {
        return Orbit::from_mean_elements(1,t,inc,node,ecc,359.999999,359.999999,14.123456789);
    };
    auto rollover=make(unix_seconds(2024,12,31,86399.9998));
    auto lines=rollover.tle(7);
    check(lines.line1.substr(18,14)=="25001.00000000","epoch year rollover");
    check(lines.line2.substr(17,8)=="  0.0000"&&lines.line2.substr(34,8)=="  0.0000"&&
          lines.line2.substr(43,8)=="  0.0000","rounded angle wrap");
    check(lines.line2.substr(26,7)=="0012346","eccentricity TLE rounding");
    Orbit parsed(lines.line1,lines.line2);
    check(parsed.norad()==7,"recovered TLE reparse identity");

    auto leap=make(unix_seconds(2024,2,29,43200.123456));
    auto leap_lines=leap.tle(8);
    check(leap_lines.line1.substr(18,14)=="24060.50000143","leap-year epoch rounding");
    auto earliest=make(unix_seconds(1957,1,1));
    check(earliest.tle(9).line1.substr(18,2)=="57","first TLE epoch year");
    auto latest=make(unix_seconds(2056,12,31,86399.999));
    check(latest.tle(10).line1.substr(18,14)=="56366.99999999","last representable TLE epoch");
    const auto reject=[](auto call) {
        try { call(); }
        catch(const std::invalid_argument&) { return; }
        throw std::runtime_error("unrepresentable TLE accepted");
    };
    reject([&]{(void)make(unix_seconds(1956,12,31)).tle(1);});
    reject([&]{(void)make(unix_seconds(2056,12,31,86399.9998)).tle(1);});
    reject([&]{(void)rollover.tle(0);});
    reject([&]{(void)rollover.tle(100000);});

}
}
int main() {
    try { leo(); deep(); direct_elements(); invalid_direct_elements(); parsing(); full_precision_gp(); published_precision(); tle_epoch_and_rounding(); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
    std::cout << "Satellite orbit checks passed\n";
}
