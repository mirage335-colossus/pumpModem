// Conditional forecasts for the sensitivity grid in one-way-link-margin.md.
// Link the fixed test elements and the native application libraries. No radio.
#include "matrix/satellite_transfer.hpp"
#include <array>
#include <iomanip>
#include <iostream>
#include <map>
#include <string_view>

using namespace datapump::satellite;
using namespace datapump::gui::matrix_ui;

int main(int argc,char** argv) {
    if(argc>2||(argc==2&&std::string_view(argv[1])!="--catalog"))return 2;
    std::map<int,Orbit> orbits;
    for(const auto& [id,el]:builtin_elements())orbits.try_emplace(id,el.line1,el.line2);
    const auto& orbit=orbits.at(44909);
    constexpr Site tx{30.5129,-97.8187};
    constexpr std::array<Site,6> peers{{
        {27.5129,-97.8187},{41.7,-74.},{47.5,-123.},
        {33.5,-117.},{42.5,-75.},{41.22917,-85.20833}
    }};
    constexpr double now=1797777780.;
    std::cout<<std::fixed<<std::setprecision(6)
             <<"peer,tx_dbi,building_db,words,fit,start_from_peak_s,end_from_peak_s,air_s,min_margin_db,watts,target\n";
    for(std::size_t i=0;i<peers.size();++i) {
        const auto passes=predict_common_passes(orbit,tx,peers[i],now,2400);
        if(passes.empty()||catalog()[0].norad!=44909)return 1;
        SatelliteOpportunity op{0,passes.front(),0,{}};
        op.launch_slack_seconds=15;
        if(argc==2)op.courtesy_orbits=op.headroom_orbits=&orbits;
        for(double gain:{0.,3.,6.})for(int loss:{0,3,6,9,10,12,15,16,17,18,19,20})
        for(int words:{1,6,15,30,60}) {
            SatelliteSettings station{40,gain,13,NoiseEnvironment::typical,true};
            station.peer_gain_db=0;
            station.indoor_loss_db=loss;
            const auto t=plan_transfer(orbit,op,tx,peers[i],station,now,words,2,{},
                                       SatelliteSchedule::conditional);
            std::cout<<i<<','<<gain<<','<<loss<<','<<words<<',';
            if(!t) {std::cout<<"0,,,,,,\n";continue;}
            std::cout<<"1,"<<t->start_utc-op.window.peak_utc<<','<<t->end_utc-op.window.peak_utc
                     <<','<<t->end_utc-t->start_utc<<','<<t->min_margin_db
                     <<','<<t->link.effective_watts<<','<<demand_target(t->target)<<'\n';
        }
    }
}
