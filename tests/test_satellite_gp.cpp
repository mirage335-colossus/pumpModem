#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/orbital_files.hpp"
#include "datapump/satellite/passes.hpp"

#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>

namespace {
using namespace datapump::satellite;
void require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
template<class F> void reject(F&& f,const char* why){try{f();}catch(const std::exception&){return;}throw std::runtime_error(why);}

constexpr std::string_view block=R"KVN(CCSDS_OMM_VERS       = 2.0
CREATION_DATE        =
ORIGINATOR           =
AMSAT_NAME           = RS-44
OBJECT_NAME          = OBJECT NAME MUST NOT BE COPIED
OBJECT_ID            = 2019-096E
EPOCH                = 2026-12-25T07:51:04.472640
MEAN_MOTION          = 12.79750970326419
ECCENTRICITY         = 0.0218388123
INCLINATION          = 82.52021234
RA_OF_ASC_NODE       = 214.67293456
ARG_OF_PERICENTER    = 64.54991234
MEAN_ANOMALY         = 297.80239876
NORAD_CAT_ID         = 44909
REV_AT_EPOCH         = 32641
BSTAR                = 9.248312345678e-05
EPHEMERIS_TYPE       = 0
CLASSIFICATION_TYPE  = U
ELEMENT_SET_NO       = 999
MEAN_MOTION_DDOT     = 0.0
MEAN_MOTION_DOT      = 3.6e-07
)KVN";

void roundtrip() {
    auto p=parse_gp_kvn(block);
    require(p.size()==1&&p.contains(44909),"single GP object parsed");
    const auto& e=p.at(44909);
    require(e.precise.has_value(),"digits beyond TLE precision retained");
    const auto& gp=*e.precise;
    require(gp.norad==44909,"catalog id");
    require(std::abs(gp.epoch_utc-1798185064.472640)<1e-6,"subsecond GP epoch retained");
    require(std::abs(gp.revs_per_day-12.79750970326419)<1e-14,"mean motion retained");
    require(std::abs(gp.eccentricity-0.0218388123)<1e-15,"eccentricity retained");
    require(std::abs(gp.bstar-9.248312345678e-05)<1e-18,"BSTAR retained");
    require(e.line1.size()==69&&e.line2.size()==69,"ordinary TLE companion generated");
    const auto text=gp_kvn(gp);
    require(text.ends_with("\n\n"),"generated OMM block has separator newline");
    require(text.find("OBJECT NAME MUST NOT BE COPIED")==text.npos&&
            text.find("AMSAT_NAME")==text.npos&&text.find("OBJECT_ID")==text.npos,
            "source names and metadata discarded");
    auto again=parse_gp_kvn(text);
    require(again.size()==1&&again.at(44909).precise.has_value(),"generated KVN reloads");
    const auto& copy=*again.at(44909).precise;
    require(copy==gp,"canonical GP numerical roundtrip");
    auto other=text;
    auto id=other.find("NORAD_CAT_ID = 44909");
    require(id!=other.npos,"generated catalog number available");
    other.replace(id,std::string_view("NORAD_CAT_ID = 44909").size(),"NORAD_CAT_ID = 14781");
    auto paired=parse_gp_kvn(text+other);
    require(paired.size()==2&&paired.contains(44909)&&paired.contains(14781),
            "concatenated distinct satellites parse");
}

void published_snapshot() {
    const auto snapshot=builtin_elements();
    const auto pair=orbital_files(snapshot,true);
    const auto numeric=parse_gp_kvn(pair.kvn);
    const auto rounded=parse_tle_file(pair.tle);
    for(const auto& [id,source]:snapshot) {
        const Orbit full(source);
        require(full.norad()==id&&full.gp()==Orbit(numeric.at(id)).gp(),
                "Bundled GP changed across a numeric publication");
        require(Orbit(source.line1,source.line2).gp()==Orbit(rounded.at(id)).gp(),
                "Bundled TLE and locally regenerated companion disagree");
    }
    for(int id:{25544,59112,101098})require(snapshot.contains(id),"Missing Tunnel spacecraft");
    require(snapshot.contains(101101),"Missing SO-131 / UNNE-1B catalogue orbit");
    const auto sonate=Orbit(snapshot.at(59112)).gp();
    const auto ao=Orbit(snapshot.at(101098)).gp();
    // Fingerprints of the December GP snapshot. Newer publications should
    // still test the exact GP and TLE pairing above.
    require(sonate.epoch_utc>=1798106928.387264&&ao.epoch_utc>=1798169550.595776,
            "Stale Tunnel fallback");
    if(sonate.epoch_utc==1798106928.387264)
        require(sonate.eccentricity==.00037793&&sonate.bstar==.00039162726,
                "SONATE-2 reduced to TLE precision");
    if(ao.epoch_utc==1798169550.595776)
        require(ao.eccentricity==.00049587&&ao.bstar==.00036862179,
                "AO-129 reduced to TLE precision");
    const auto unne=Orbit(snapshot.at(101101)).gp();
    require(std::abs(unne.epoch_utc-1798310796.463872)<1e-6&&
            unne.bstar==.00031767&&unne.revs_per_day==15.20072452,
            "SO-131 GP epoch, drag, or mean motion changed");
}

// Earlier SGP4 forecast against a later publication, not against independent
// measured positions. Compare a fixed overhead pass at the later epoch.
void publication_residual(Orbit earlier,Orbit later,double km,double rise,double rms) {
    const auto t=later.epoch_utc();
    const auto below=later.at(t,{}).value();
    const Site site{below.latitude_deg,below.longitude_deg,0};
    const auto old=earlier.at(t,site).value(),now=later.at(t,site).value();
    const double elevation=old.elevation_deg*std::numbers::pi/180.;
    const double distance=std::hypot(old.range_km*std::cos(elevation),
                                     old.range_km*std::sin(elevation)-now.range_km);
    const auto a=predict_passes(earlier,site,t-900.,1800.).at(0);
    const auto b=predict_passes(later,site,t-900.,1800.).at(0);
    double square=0;
    for(int i=-3;i<=3;++i) {
        const double sample=t+60*i;
        const auto p=earlier.at(sample,site).value(),q=later.at(sample,site).value();
        const double hz=(p.range_rate_km_s-q.range_rate_km_s)*145825000./299792.458;
        square+=hz*hz;
    }
    require(std::abs(distance-km)<.01&&std::abs(a.start_utc-b.start_utc-rise)<.1&&
            std::abs(std::sqrt(square/7.)-rms)<.1,"Historical publication disagreement changed");
}

void historical_pairs() {
    // Frozen examples from the 19 December 2026 AMSAT TLE and 24–25
    // December GP publications. See compiled-catalog.md for provenance.
    publication_residual(
        Orbit("1 25544U 98067A   26353.57743494  .00003918  00000-0  76792-4 0  9998",
              "2 25544  51.6317 102.5285 0006914 145.5572 214.5866 15.49924969600496"),
        Orbit(GeneralPerturbations{25544,1798217503.133184,51.6324,72.1812,.0006647,
                                    167.1757,192.9402,15.4999616,.00011918,6.352e-05,0}),
        13.398,1.704,44.578);
    publication_residual(
        Orbit("1 59112U 24043Q   26353.42046892  .00059246  00000-0  31934-3 0  9994",
              "2 59112  97.5598 157.9070 0003916 234.6672 125.4229 15.80008048156901"),
        Orbit(GeneralPerturbations{59112,1798106928.387264,97.5588,163.3959,.00037793,
                                    214.4474,145.6549,15.80665507,.00039162726,.00075032,0}),
        48.468,6.125,203.711);
    // A week with a much larger change, taken from forecast-aging.tle.
    publication_residual(
        Orbit("1 25544U 98067A   24008.10019089  .00018526  00000+0  32992-3 0  9991",
              "2 25544  51.6432  33.5156 0002756  18.4685  19.1617 15.50163897433570"),
        Orbit("1 25544U 98067A   24015.13521884  .00017764  00000+0  32513-3 0  9995",
              "2 25544  51.6428 358.6659 0004918  92.9079 344.3189 15.49408344434665"),
        1109.662,-150.101,3055.532);
}

void multiple_and_rejection() {
    const std::string pending=R"(CCSDS_OMM_VERS = 2.0
AMSAT_NAME = PENDING
EPOCH = None
MEAN_MOTION = None
ECCENTRICITY = None
INCLINATION = None
RA_OF_ASC_NODE = None
ARG_OF_PERICENTER = None
MEAN_ANOMALY = None
NORAD_CAT_ID = None
REV_AT_EPOCH = None
BSTAR = None
EPHEMERIS_TYPE = None
CLASSIFICATION_TYPE = None
ELEMENT_SET_NO = None
MEAN_MOTION_DDOT = None
MEAN_MOTION_DOT = None
)";
    require(parse_gp_kvn(pending+std::string(block))==parse_gp_kvn(block),
            "AMSAT empty entry disrupted a valid publication");
    reject([&]{(void)parse_gp_kvn(pending);},"An entirely empty feed succeeded");
    auto partial=pending;
    partial.replace(partial.find("None"),4,"2026-12-25T00:00:00");
    reject([&]{(void)parse_gp_kvn(partial+std::string(block));},"Incomplete orbit was silently dropped");
    const std::string two=std::string(block)+"\n"+
        std::string(block).replace(std::string(block).find("44909"),5,"14781");
    const auto p=parse_gp_kvn(two);
    require(p.size()==2&&p.contains(44909)&&p.contains(14781),"sequential objects parse");
    auto duplicate=std::string(block)+"\n"+std::string(block);
    reject([&]{(void)parse_gp_kvn(duplicate);},"duplicate catalog ID accepted");
    auto wrong_frame=std::string(block);
    const auto insertion=wrong_frame.find("EPOCH");
    wrong_frame.insert(insertion,"REF_FRAME = GCRF\n");
    reject([&]{(void)parse_gp_kvn(wrong_frame);},"unsupported reference frame accepted");
    auto wrong_theory=std::string(block);
    wrong_theory.insert(insertion,"MEAN_ELEMENT_THEORY = SGP4-XP\n");
    reject([&]{(void)parse_gp_kvn(wrong_theory);},"different propagation theory accepted");
    auto celestrak=std::string(block);
    celestrak.insert(insertion,"MEAN_ELEMENT_THEORY = SGP/SGP4\n");
    require(parse_gp_kvn(celestrak)==parse_gp_kvn(block),"CelesTrak GP theory was not recognized");
    celestrak.replace(celestrak.find("EPHEMERIS_TYPE       = 0"),24,"EPHEMERIS_TYPE       = 4");
    reject([&]{(void)parse_gp_kvn(celestrak);},"Unsupported ephemeris accepted with CelesTrak alias");
    auto missing=std::string(block);
    const auto bst=missing.find("BSTAR");
    missing.erase(bst,missing.find('\n',bst)-bst+1);
    reject([&]{(void)parse_gp_kvn(missing);},"missing drag was silently replaced");
    auto duplicate_key=std::string(block)+"MEAN_MOTION = 1\n";
    reject([&]{(void)parse_gp_kvn(duplicate_key);},"duplicate key accepted");
    auto nan=std::string(block);
    nan.replace(nan.find("12.79750970326419"),std::string_view("12.79750970326419").size(),"nan");
    reject([&]{(void)parse_gp_kvn(nan);},"non-finite numeric input accepted");
    auto bad_epoch=std::string(block);
    bad_epoch.replace(bad_epoch.find("2026-12-25"),10,"2026-02-30");
    reject([&]{(void)parse_gp_kvn(bad_epoch);},"invalid calendar date accepted");
    reject([&]{(void)parse_gp_kvn(std::string(4*1024*1024+1,'x'));},"oversized KVN accepted");
}
}

int main(){
    try {roundtrip();multiple_and_rejection();published_snapshot();historical_pairs();}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    return 0;
}
