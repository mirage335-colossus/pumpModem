#include "../src/gui/recovery/discovery.hpp"
#include "../src/gui/recovery/run.hpp"
#include <iostream>
#include <stdexcept>
#include <cmath>
#include <sstream>

namespace {
using namespace datapump;
using namespace gui::recovery_ui;
constexpr double center=145825000.;
void check(bool b,const char* message) {if(!b)throw std::runtime_error(message);}
void controls() {
    const auto w=discovery_window(center,10000,Bands::amateur);
    check(w&&w->tiles==7&&!eligible(discovery_target,Bands::microwave)&&
          !probe_allowed(discovery_target,Bands::microwave),"unidentified target acquired an uplink");
    check(!discovery_window(150.e6,2000,Bands::amateur)&&discovery_window(150.e6,2000,Bands::extended)&&
          !discovery_window(5.4e6,2.e6,Bands::amateur)&&!discovery_window(145.e6,NAN,Bands::extended)&&
          !discovery_window(center,3.e6,Bands::amateur),"invalid RF interval accepted");
    Discovery d(*w);
    const double start=1798070400.;
    for(int n=0;n<10;++n) {
        legacy::Ft4Evidence h{start+n*15.,center,0,87,1,"CQ K1ABC EM10"};
        auto wrong=h;wrong.path_consistent=false;wrong.rf_hz+=100*n;wrong.drift_hz_s=7.;
        d.observe(std::array{wrong,h,h});
    }
    check(!d.candidates(),"direct or disjoint RF sources confirmed a moving candidate");
    d.discontinuity();
    for(int n=0;n<8;++n) {
        legacy::Ft4Evidence h{start+n*7.5,center+24.*n,.01,87,1,"CQ K1ABC EM10"};
        d.observe({&h,1});
    }
    check(!d.candidates(),"retuning between stationary bursts mimicked motion");
    d.discontinuity();
    for(int n=0;n<6;++n) {
        legacy::Ft4Evidence h{start+15.*n,center+105.*n,7.,87,1,"CQ K1ABC EM10"};
        if(n>=2) {
            h.observations=2;h.first_utc=start;h.first_rf_hz=center;h.first_drift_hz_s=7.;
        }
        d.observe({&h,1});
    }
    check(!d.candidates(),"a reused first burst validated its own forecast");
    d.discontinuity();
    // Same message with two actual trajectories and different slot structures.
    for(int n=0;n<7;++n) {
        legacy::Ft4Evidence a{start+200.+15.*n,center+600.-15.*n*6.,-6.,87,1,"CQ K1ABC EM10"};
        auto b=a;b.rf_hz=center-900.+15.*n*9.;b.ft8=true;b.symbols=58;b.drift_hz_s=9.;
        auto other=a;other.rf_hz=center+1800.+15.*n*8.;other.drift_hz_s=8.;
        d.observe(std::array{a,b,b,other,a});
    }
    check(d.candidates()==3&&d.follow(start+300.)&&!d.follow(start+600.),"moving targets merged or stale steering");
    d.discontinuity();
    check(!d.candidates()&&!d.follow(start+300.),"different receiver inherited paths");
}
void trial() {
    Settings s;s.sky.site={30.503322,-97.801092,275};
    s.discovery_center_hz=center;
    s.cq="CQ AB3PI EM10"; // Stale operator draft must not enable transmission.
    Budget budget{999.};
    unsigned visits=0;
    bool moving=false,ft4=false,ft8=false,check4=false,check8=false;
    run(s,{},budget,{},[&](const Report& r){
        const auto& row=r.rows.at(0);
        check(r.rows.size()==1&&row.target==discovery_target&&r.recovered.empty()&&!r.learned&&
              r.cold.empty()&&r.status.find("RX only")!=std::string::npos,"invented orbit or armed probe");
        visits=row.visits;
        check(visits<=80&&row.coverage.cycles*row.window.tiles+row.coverage.visited>=visits/2,"sweep starved");
        std::istringstream events(r.events),paths(r.progress);
        std::string line;
        while(std::getline(events,line))if(line.ends_with("  CQ K1ABC EM10")&&
             line.find("content only")==std::string::npos) {
            ft4|=line.find("  FT4  ")!=std::string::npos;
            ft8|=line.find("  FT8  ")!=std::string::npos;
        }
        while(std::getline(paths,line))if(line.starts_with('#')) {
            check4|=line.find(" FT4  ")!=std::string::npos;
            check8|=line.find(" FT8  ")!=std::string::npos;
        }
        moving|=r.progress.find("#")!=std::string::npos&&r.progress.find(" · next RX ")!=std::string::npos&&
            r.progress.find("0 tracks with later checks")==std::string::npos;
        if(visits==80)std::cout<<r.survey()<<'\n'<<r.progress<<std::endl;
    });
    check(budget.next==999.&&visits==80&&ft4&&ft8&&moving&&check4&&check8,
          "catalog-free simulated receiver failed to decode and later check both modes");
}
}
int main() try {controls();trial();}
catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
