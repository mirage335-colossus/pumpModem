// Forecast only. No simulated contacts, control devices or hardware state.
#include "matrix/satellite_transfer.hpp"
#include "datapump/satellite/gp.hpp"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <map>
#include <stdexcept>

using namespace datapump;
using namespace datapump::satellite;
using namespace datapump::gui::matrix_ui;

int main() {
    constexpr Site tx{30.5129,-97.8187,286.}, ar{34.81,-92.21,166.};
    constexpr double now=1798779600.,span=7.*86400.;
    std::ifstream input("_ref/satellites/RS-44/20270101-0125/pass/2027-01-01-01_15-OMM.kvn");
    if(!input)throw std::runtime_error("Run at repository root");
    std::map<int,Orbit> orbits;
    for(const auto& [id,el]:parse_gp_kvn(std::string(std::istreambuf_iterator<char>(input),{})))
        orbits.try_emplace(id,el);
    const auto& orbit=orbits.at(27607);
    const auto modes=catalog();
    const auto it=std::ranges::find(modes,27607,&Mode::norad);
    if(it==modes.end())throw std::runtime_error("Missing SO-50");
    SatelliteSettings settings;
    settings.watts=0.;
    settings.automatic_power=settings.fill_pass=settings.avoid_fragile=true;
    settings.automatic_tx_antenna=settings.automatic_rx_antenna=true;
    for(const auto& p:pass_receive_plans(*it,it->uplink_hz,settings)) {
        const auto debit=p.profile.fm_half_khz()?matrix::fm::half_khz_loss_db:matrix::fm::sideband_loss_db;
        std::cerr<<p.word_seconds<<" s, total required dB-Hz "<<p.cn0_db_hz-p.margin_db+debit
                 <<", estimated work "<<p.estimated_receiver_work<<'\n';
    }
    std::cout<<std::fixed<<std::setprecision(4)
             <<"rise_unix,peak_deg,visible_s,case,words,reserve_dB,start_unix,data_s,keyed_s,area,margin_dB,ar_dB\n";
    struct Trial {const char* label; unsigned words; double floor,margin; bool avoid=true;};
    for(const auto& pass:predict_passes(orbit,tx,now,span)) {
        if(pass.start_utc<=now||pass.end_utc>=now+span-.001)continue;
        SatelliteOpportunity op{std::size_t(it-modes.begin()),pass,0.,{},5,&orbits,nullptr,so50_launch_slack_seconds};
        op.check_receiver=false;
        for(const auto& t:{Trial{"field",1,20.,3.},Trial{"brief",1,12.288,3.},
                           Trial{"standard",1,24.576,3.},Trial{"deep",1,147.456,3.},
                           Trial{"auto",1,0.,3.},Trial{"auto",2,0.,3.},Trial{"auto",5,0.,3.},
                           Trial{"auto",1,0.,4.},Trial{"full",1,0.,3.,false}}) {
            auto s=settings;
            s.minimum_word_seconds=t.floor;
            s.margin_db=t.margin;
            s.avoid_fragile=t.avoid;
            auto x=plan_transfer(orbit,op,tx,tx,s,now+30.,t.words,matrix::satellite_quiet_slots,
                                 {},SatelliteSchedule::conditional);
            std::cout<<pass.start_utc<<','<<pass.peak_elevation_deg<<','<<pass.end_utc-pass.start_utc
                     <<','<<t.label<<','<<t.words<<','<<s.margin_db<<',';
            if(!x)std::cout<<",,,,,";
            else {
                const auto duration=x->end_utc-x->start_utc;
                if((t.floor&&x->link.plan.word_seconds!=(t.floor==20.?20.48:t.floor))||
                   !live_path_fits(orbit,*x,{},tx,tx,0,s,x->start_utc))
                    throw std::runtime_error("Calendar or live check disagrees with forecast");
                std::cout<<x->start_utc<<','<<duration<<','<<duration+so50_activation_seconds<<','
                         <<x->coverage_fraction<<','<<x->min_margin_db<<',';
                auto veto=op;
                veto.check_receiver=true;
                if(check_broadcast_receiver(orbit,veto,tx,ar,s,*x))std::cout<<x->receiver_margin_db.value();
            }
            std::cout<<'\n';
        }
    }
}
