#include "../src/gui/legacy/qth.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string_view>

using namespace datapump;
using namespace datapump::gui::legacy_ui;
namespace {
void require(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
void check(legacy::Mode mode,std::string_view input,std::string_view call,std::string_view locator,
           double lat,double lon) {
    auto p=parse_qth(mode,input);
    require(p.has_value(),"Expected QTH was not parsed");
    require(p->callsign==call&&p->locator==locator,"Unexpected QTH identity");
    require(std::abs(p->latitude-lat)<1e-8&&std::abs(p->longitude-lon)<1e-8,"Unexpected QTH coordinates");
}
void run() {
    using M=legacy::Mode;
    for(auto m:{M::ft8,M::ft4}) {
        check(m,"CQ K1ABC FN42","K1ABC","FN42",42.5,-71);
        check(m,"cq dx w9xyz en37","W9XYZ","EN37",47.5,-93);
        check(m,"CQ 123 W9XYZ EN37","W9XYZ","EN37",47.5,-93);
        check(m,"K1ABC W9XYZ R EN37","W9XYZ","EN37",47.5,-93);
        check(m,"K1ABC W9XYZ EN37","W9XYZ","EN37",47.5,-93);
        check(m,"QRZ W9XYZ EN37","W9XYZ","EN37",47.5,-93);
        for(auto s:{"CQ K1ABC RR73","K1ABC W9XYZ RR73","K1ABC W9XYZ R-10",
                    "K1ABC W9XYZ 73","CQ K1ABC 73","CQ K1ABC ZZ99","CQ K1ABC -10",
                    "CQ K1ABC FN42 extra","hello FN42","CQ K1ABC RRR","CQ FN42",
                    "CQ FN42 EN37","RR73 W9XYZ EN37"})
            require(!parse_qth(m,s),"FT accepted a non-location");
    }
    for(auto m:{M::bpsk31,M::bpsk63,M::bpsk125,M::qpsk31,M::qpsk63,M::qpsk125,M::olivia4_2000,
                M::olivia8_250,M::olivia16_1000,M::olivia32_1000,
                M::contestia4_125,M::contestia8_250,M::contestia16_500,
                M::contestia32_1000,M::contestia64_2000,M::morse}) {
        check(m,"QTH IS FN42","","FN42",42.5,-71);
        check(m,"DE K1ABC QTH: fn42","K1ABC","FN42",42.5,-71);
        check(m,"DE K1ABC QTH IS FN42 73","K1ABC","FN42",42.5,-71);
        check(m,"MY QTH JO21AB TNX","","JO21AB",51+3./48,4+1./24);
        check(m,"QTH: FN42. 73!","","FN42",42.5,-71);
        check(m,"CQ DE K1ABC UR RST 599 MY QTH FN42 73 TNX FER QSO","K1ABC","FN42",42.5,-71);
        check(m,"DE K1ABC I'M AT MY QTH FN42. THANKS!","K1ABC","FN42",42.5,-71);
        check(m,"QTH 40.7 N 74.0 W TNX","","",40.7,-74);
        check(m,"CQ CQ DE W9XYZ QTH IS EN37","W9XYZ","EN37",47.5,-93);
        check(m,"K1ABC LOCATOR FN42.","K1ABC","FN42",42.5,-71);
        check(m,"QTH 40.7 N 74.0 W","","",40.7,-74);
        check(m,"QTH: 40.7,-74.0","","",40.7,-74);
        check(m,"QTH 74W 40.7N","","",40.7,-74);
        check(m,"GRID FN42AA","","FN42AA",42+1./48,-72+1./24);
        for(auto s:{"hello FN42","QTH Boston","QTH RR73","QTH ZZ99","QTH FN42AY",
                    "QTH 91N 10E","QTH 10N 181W","QTH 40E 95N extra","QTH -40N 70W",
                    "QTH 40N 70N","QTH FN42ABC extra","QTH FN42A extra",
                    "MYQTH FN42","QTHX FN42","QTH FN42'AB","QTH \033FN42"})
            require(!parse_qth(m,s),"Text mode accepted a non-location");
    }
    auto fine=parse_qth(M::morse,"QTH FN42ab12cd");
    require(fine&&fine->locator=="FN42AB12CD"&&fine->latitude>42&&fine->latitude<43,
            "Extended locator rejected");
}
}
int main() {
    try {run();std::cout<<"Legacy QTH parser checks passed\n";}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
