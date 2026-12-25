#include "datapump/satellite/gp.hpp"

#include <cmath>
#include <iostream>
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
    try {roundtrip();multiple_and_rejection();}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    return 0;
}
