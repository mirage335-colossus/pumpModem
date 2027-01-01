// Reprice only recorded Matrix DATA. No radio, live predictions or simulated decoder.
#include "matrix/satellite_link.hpp"
#include "matrix/satellite_energy.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/orbit.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>

using namespace datapump;
using namespace datapump::gui::matrix_ui;
namespace {
using satellite::Site;
const Site cp{30.5052,-97.8203,240},ar95{34.81,-92.21,95},ar166{34.81,-92.21,166},
           ny{41.74309,-74.02873,200},wv{40.277594,-80.54065,400};
satellite::Orbit load(const std::string& path,int id) {
    std::ifstream f("_ref/"+path);
    if(!f)throw std::runtime_error("Missing OMM "+path);
    return satellite::Orbit(satellite::parse_gp_kvn(std::string(std::istreambuf_iterator<char>(f),{})).at(id));
}
enum class Grid { recorded, legacy32, prefix };

void window(const satellite::Orbit& orbit,const char* name,double start,Site site,Grid grid=Grid::recorded) {
    const auto modes=satellite::catalog();
    const auto mode=std::ranges::find(modes,orbit.norad(),&satellite::Mode::norad);
    if(mode==modes.end()||!mode->matrix_fm())throw std::runtime_error("Missing FM relay");
    const bool so50=orbit.norad()==27607;
    SatelliteSettings settings;
    settings.watts=50.;
    settings.automatic_power=true;
    settings.noise=satellite::NoiseEnvironment::typical;
    settings.courtesy=matrix::AveragePower::full;
    settings.fill_pass=true;
    const double duration=grid==Grid::prefix?2.5:20.48;
    std::optional<matrix::LinkPlan> calendar;
    if(grid==Grid::recorded) {
        const auto plans=pass_receive_plans(*mode,mode->uplink_hz,settings);
        const auto floors=pass_word_options(*mode,mode->uplink_hz,settings);
        const auto plan=std::ranges::find_if(plans,[&](const auto& p) {
            const auto& x=p.profile;
            return p.fits&&std::abs(p.word_seconds-duration)<1.e-6&&
                   x.fm_compact==so50&&x.so131_narrow!=so50&&x.tone_samples()==(so50?256u:1280u)&&
                   x.mfsk_looks==(so50?2u:10u)&&x.copies==(so50?20u:4u)&&
                   x.mfsk_interleave_depth()==(so50?5u:2u);
        });
        if(plan==plans.end()||matrix_interruption(*mode).gap_seconds!=(so50?1.:2.))
            throw std::runtime_error("No compatible recorded calendar");
        settings.minimum_word_seconds=floors.at(plan-plans.begin());
        calendar=*plan;
    }
    // The two cases differ only in the Auto model for the ground stations.
    for(bool automatic:{false,true}) {
        settings.automatic_tx_antenna=settings.automatic_rx_antenna=automatic;
        double capture=1e9,up=1e9,down=1e9,low=1e9,high=-1e9,min_el=90.,loss=0.;
        detail::PassEnergy energy;
        const int n=100;
        for(int i=0;i<=n;++i) {
            const double t=start+duration*i/n;
            const auto tx=orbit.at(t,cp).value(),rx=orbit.at(t,site).value();
            const auto b=satellite_budget(*mode,tx,rx,settings);
            if(!b.fm_repeater||!std::isfinite(b.cn0_db_hz)||satellite_drive_watts(*mode,tx,settings)!=50.)
                throw std::runtime_error("Check nominal drive or missing FM capture");
            if(i==0)std::cout<<name<<' '<<(automatic?"auto":"flat")<<' '<<tx.elevation_deg<<' '<<rx.elevation_deg;
            if(calendar)energy.add(b.cn0_db_hz);
            min_el=std::min({min_el,tx.elevation_deg,rx.elevation_deg});
            capture=std::min(capture,b.fm_capture_margin_db);
            up=std::min(up,b.uplink_cn0_db_hz);
            down=std::min(down,b.downlink_cn0_db_hz);
            loss=b.fm_loss_db;
            low=std::min(low,b.cn0_db_hz);
            high=std::max(high,b.cn0_db_hz);
        }
        std::cout<<' '<<min_el<<' '<<up<<' '<<capture<<' '<<down<<' '<<loss<<' '<<low<<' '<<high;
        if(calendar) {
            const double threshold=calendar->cn0_db_hz-calendar->margin_db;
            const double usable=energy.level(*calendar,1,0.);
            std::cout<<' '<<threshold<<' '<<low-threshold<<' '<<usable<<' '<<usable-threshold;
        } else std::cout<<" NA NA NA NA";
        std::cout<<'\n';
    }
}
}
int main() {
    std::cout<<std::fixed<<std::setprecision(4)
             <<"window gain start_tx_deg start_rx_deg min_el_deg up_min capture_min down_min loss useful_min useful_max required margin_min word_usable word_margin\n";
    const auto first=load("satellites/SO-50/20261229-1629/SO-50.kvn",27607);
    const auto second=load("satellites/SO-50/20261229-1807/SO-50.kvn",27607);
    window(first,"50-A-AR",1798562025.472,ar166);
    window(first,"50-A-NY",1798562025.472,ny);
    window(first,"50-B-AR",1798562195.456,ar166);
    window(first,"50-B-NY",1798562195.456,ny);
    window(second,"50-A2-AR",1798568026.112,ar166);
    const std::string measurements="satellite/Astra-6.3/measurements/";
    const auto old=load(measurements+"cedar-park-matrix-20261228/orbits/2026-12-28-03_35-OMM.kvn",101101);
    window(old,"131-1-AR",1798430746.624,ar95,Grid::legacy32);
    window(old,"131-1-WV",1798430746.624,wv,Grid::legacy32);
    window(old,"131-1-NY",1798430746.624,ny,Grid::legacy32);
    window(old,"131-2-AR",1798430826.496,ar95,Grid::legacy32);
    window(old,"131-2-WV",1798430826.496,wv,Grid::legacy32);
    window(old,"131-2-NY",1798430826.496,ny,Grid::legacy32);
    window(old,"131-3-AR",1798430887.936,ar95,Grid::legacy32);
    window(old,"131-3-WV",1798430887.936,wv,Grid::legacy32);
    window(old,"131-3-NY",1798430887.936,ny,Grid::legacy32);
    const auto early=load(measurements+"so131-matrix-20261229/orbits/SO-131.kvn",101101);
    window(early,"131-4-AR",1798515951.616,ar95,Grid::legacy32);
    window(early,"131-4-WV",1798515951.616,wv,Grid::legacy32);
    window(early,"131-4-NY",1798515951.616,ny,Grid::legacy32);
    const auto late=load("satellites/SO-131/20261229-1652/SO-131.kvn",101101);
    window(late,"131-A-prefix",1798563264.512,ar166,Grid::prefix);
    window(late,"131-C-AR",1798563457.024,ar166);
}
