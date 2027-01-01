// Reprice a fixed week with the native scheduler. No radio or live station state.
#include "matrix/satellite_transfer.hpp"
#include "datapump/satellite/gp.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <map>
#include <stdexcept>

using namespace datapump;
using namespace datapump::satellite;
using namespace datapump::gui::matrix_ui;

namespace {
constexpr double now=1798779600.; // 2027-01-01 05:00:00 UTC
constexpr Site cedar{30.5129,-97.8187,286.}, loveland{40.42,-105.06,1520.};
constexpr std::array reserves{13,10,8,6,4,3,0};
constexpr std::array relays{44909,43803,39444,44881};

// Compare against the midpoint geometry of the 28 December AO-73 DATA bursts.
// The recorded watts are already the nominal setting. Do not quantize them again.
void sweep() {
    const auto modes=catalog();
    const auto it=std::ranges::find(modes,39444,&Mode::norad);
    if(it==modes.end())throw std::runtime_error("Missing AO-73");
    const auto& mode=*it;
    const auto offset=matrix_channel(mode).offset_hz;
    double watts,snr;
    Position up{},down{}; // noise_budget uses its nominal altitude for zero
    unsigned count=0;
    std::cout<<"W,100Hz_plus_20,flat_dBHz,auto_dBHz\n";
    while(std::cin>>watts>>up.elevation_deg>>up.range_km>>down.elevation_deg>>down.range_km>>snr) {
        SatelliteSettings b;
        b.watts=watts;
        const auto level=[&]{return satellite_budget(mode,up,down,b,offset).cn0_db_hz;};
        std::cout<<watts<<','<<snr+20<<','<<level()<<',';
        b.automatic_tx_antenna=b.automatic_rx_antenna=true;
        std::cout<<level()<<'\n';
        ++count;
    }
    if(count!=6||!std::cin.eof())throw std::runtime_error("Expected six measured AO-73 DATA bursts");
}
}

int main(int argc,char** argv) {
    std::cout<<std::fixed<<std::setprecision(4);
    if(argc==2&&std::string_view(argv[1])=="--sweep"){sweep();return 0;}
    if(argc!=1)throw std::runtime_error("Expected no arguments or --sweep");
    std::ifstream input("_ref/satellites/RS-44/20270101-0125/pass/2027-01-01-01_15-OMM.kvn");
    if(!input)throw std::runtime_error("Run at the repository root");
    const auto elements=parse_gp_kvn(std::string(std::istreambuf_iterator<char>(input),{}));
    std::map<int,Orbit> orbits;
    for(const auto& [id,el]:elements)orbits.try_emplace(id,el);
    std::cout<<"norad,rise_unix,peak_deg,span_s,flat13,tx13,rx13,full13,sensitivity_dB";
    for(int r:reserves)std::cout<<",area"<<r<<",self"<<r<<",loveland"<<r;
    std::cout<<"\n";
    const auto modes=catalog();
    for(int id:relays) {
        const auto it=std::ranges::find(modes,id,&Mode::norad);
        const auto& orbit=orbits.at(id);
        if(it==modes.end()||!orbit.published()||!satellite_in_bands(*it,SatelliteBands::amateur)||
           !satellite_dials(*it,matrix_channel(*it).offset_hz,{}).supported)
            throw std::runtime_error("Expected a supported linear LEO relay");
        for(const auto& pass:predict_passes(orbit,cedar,now,7*86400.)) {
            if(pass.start_utc<=now||pass.end_utc>=now+7*86400.-.001)continue;
            SatelliteOpportunity op{std::size_t(it-modes.begin()),pass,matrix_channel(*it).offset_hz,
                                    {},5,&orbits,nullptr,15.};
            op.check_receiver=false;
            auto settings=[](int db,bool tx=true,bool rx=true,bool avoid=true) {
                SatelliteSettings b;
                b.watts=0;
                b.automatic_power=b.fill_pass=true;
                b.margin_db=db;
                b.automatic_tx_antenna=tx;
                b.automatic_rx_antenna=rx;
                b.avoid_fragile=avoid;
                return b;
            };
            auto offer=[&](const SatelliteSettings& b) {
                auto local=op;
                if(!b.avoid_fragile)local.courtesy_orbits=nullptr;
                return plan_transfer(orbit,local,cedar,cedar,b,now+30.,1,
                                     matrix::satellite_quiet_slots,{},SatelliteSchedule::conditional);
            };
            std::cout<<id<<','<<pass.start_utc<<','<<pass.peak_elevation_deg<<','<<pass.end_utc-pass.start_utc;
            for(auto b:{settings(13,false,false),settings(13,true,false),settings(13,false,true),
                        settings(13,true,true,false)})std::cout<<','<<bool(offer(b));
            const auto assessment=assess_transfer(orbit,op,cedar,cedar,settings(13),now+30.,1,
                matrix::satellite_quiet_slots,{},SatelliteSchedule::conditional);
            std::cout<<',';
            if(assessment.sensitivity_deficit_db)std::cout<<*assessment.sensitivity_deficit_db;
            for(int r:reserves) {
                const auto b=settings(r);
                const auto fit=offer(b);
                if(r==13&&bool(fit)!=bool(assessment.transfer))
                    throw std::runtime_error("Assessment disagrees with reservation");
                if(!fit){std::cout<<",,,";continue;}
                if(!fit->weakest_sample_margin_db||
                   !live_path_fits(orbit,*fit,{},cedar,cedar,0,b,fit->start_utc)||
                   !live_path_fits(orbit,*fit,{},cedar,cedar,0,b,fit->start_utc+15.))
                    throw std::runtime_error("Word-energy reservation failed preflight");
                std::cout<<','<<fit->coverage_fraction;
                auto filter=op;
                filter.check_receiver=true;
                for(auto rx:{cedar,loveland}) {
                    auto fixed=*fit;
                    std::cout<<','<<check_broadcast_receiver(orbit,filter,cedar,rx,b,fixed);
                }
            }
            std::cout<<'\n';
        }
    }
}
