// Native two-leg controls, archived Matrix DATA and the booked RS-44 window.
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
#include <stdexcept>
#include <string>

using namespace datapump;
using namespace datapump::gui::matrix_ui;
using satellite::Site;
namespace {
double linear(double db){return std::pow(10.,db/10.);}
double db(double power){return 10.*std::log10(power);}
constexpr double earth=6371.;
constexpr Site cp{30.5052,-97.8203,240},rs{30.5129,-97.8187,286},
               nm{32.74884,-105.9776,1234},fw{32.821796,-97.319701,200},
               lv{40.42,-105.06,1520},ny{41.74309,-74.02873,200};
void compare(const char* name,const satellite::Mode& mode,satellite::Position path,SatelliteSettings s) {
    const auto b=satellite_budget(mode,path,path,s);
    const auto watts=satellite_drive_watts(mode,path,s);
    satellite::RelaySignal signal{db(watts),satellite::transponder(mode),0.,
                                  b.uplink_station_loss_db,b.downlink_station_loss_db};
    // Change only available RF. Keep conversion gain, receiver temperature
    // and all station losses fixed. The reference has no background users.
    const auto quote=[&] {return satellite::relay_budget(mode,path,path,signal).cn0_db_hz;};
    if(!std::isfinite(b.cn0_db_hz)||std::abs(quote()-b.cn0_db_hz)>1.e-7)
        throw std::runtime_error("Unmatched reference relay");
    signal.payload.shared_watts*=2.;
    const double doubled=quote();
    s.relay_model.gain_delta_db=3.;
    const auto gain=satellite_budget(mode,path,path,s);
    std::cout<<name<<" h "<<path.altitude_km<<" km "<<path.range_km<<" W "<<watts
             <<" gain "<<b.linear_gain_db<<" in_dBm "<<b.spacecraft_input_dbm
             <<" out_mW "<<1000.*linear(b.carrier_eirp_dbw)<<" rx_dBm "<<b.ground_input_dbm
             <<" up "<<b.uplink_cn0_db_hz<<" down "<<b.downlink_cn0_db_hz<<" combined "<<b.cn0_db_hz
             <<" compression "<<b.compression_db<<" delta_double_rating "<<doubled-b.cn0_db_hz
             <<" delta_gain3 "<<gain.cn0_db_hz-b.cn0_db_hz<<'\n';
}
void study(int id,const char* elements,Site station,Site peer,double start,double floor,double duration) {
    std::ifstream f(std::string("_ref/")+elements);
    if(!f)throw std::runtime_error("Missing OMM");
    const satellite::Orbit orbit(satellite::parse_gp_kvn(std::string(std::istreambuf_iterator<char>(f),{})).at(id));
    const auto modes=satellite::catalog();
    const auto it=std::ranges::find(modes,id,&satellite::Mode::norad);
    if(it==modes.end())throw std::runtime_error("Missing relay");
    const auto& mode=*it;
    const double offset=matrix_channel(mode).offset_hz;
    auto gap=matrix_interruption(mode);
    gap.minimum_word_seconds=floor;
    const auto plan=pass_word_plan(matrix::SatelliteChannel::scheduled(id),mode.uplink_hz+offset,gap,satellite_page_depth);
    if(!plan.fits||std::abs(plan.word_seconds-duration)>1.e-6||
       plan.profile.mfsk_looks!=(id==44909?160u:id==43803?20u:80u)||
       plan.profile.copies!=(id==39444?7u:6u))throw std::runtime_error("Calendar changed");
    const double penalty=plan.uninterrupted_margin_db.value_or(plan.margin_db)-plan.margin_db;
    const double target=plan.cn0_db_hz-plan.margin_db;
    std::cout<<id<<" duration "<<duration<<" looks "<<plan.profile.mfsk_looks<<" copies "<<plan.profile.copies
             <<" interruption "<<gap.gap_seconds<<" outage "<<plan.modeled_outage_fraction
             <<" required "<<target<<" clear "<<target-penalty<<" penalty "<<penalty<<'\n';
    SatelliteSettings s;
    s.watts=30.;
    s.noise=satellite::NoiseEnvironment::typical;
    s.courtesy=matrix::AveragePower::full;
    satellite::Position p{};
    p.elevation_deg=30.;
    p.range_km=1700.;
    p.altitude_km=std::sqrt(earth*earth+earth*p.range_km+p.range_km*p.range_km)-earth;
    compare("flat",mode,p,s);
    s.automatic_tx_antenna=s.automatic_rx_antenna=true;
    compare("equal",mode,p,s);
    s.watts=0.;
    s.automatic_power=true;
    p.altitude_km=orbit.at(start+.5*duration,station).value().altitude_km;
    p.range_km=std::sqrt(std::pow(earth+p.altitude_km,2)-.75*earth*earth)-.5*earth;
    compare("altitude",mode,p,s);
    const auto held=[&](Site receiver,double begin) {
        const int n=int(std::ceil(duration/.25));
        double drive=0.,input=0.,out=0.,ground=0.,combined=0.;
        // Retain the original midpoint means and include the endpoints
        // for the production one-word energy integral on a denser grid.
        detail::PassEnergy energy;
        double min_el=90.;
        for(int i=0;i<=2*n;++i) {
            const double t=begin+duration*i/(2*n);
            const auto up=orbit.at(t,station).value(),down=orbit.at(t,receiver).value();
            // JO-97 was held at full UHF. AO-73 Auto rounded down at that date.
            if(id==43803)s.watts=35.;
            if(id==39444)s.watts=satellite::power_watts({},mode.uplink_hz,up.elevation_deg,satellite::PowerRamp::matrix);
            const auto b=satellite_budget(mode,up,down,s,offset);
            if(!std::isfinite(b.cn0_db_hz))throw std::runtime_error("No link");
            energy.add(b.cn0_db_hz);
            min_el=std::min({min_el,up.elevation_deg,down.elevation_deg});
            if(i%2==0)continue;
            drive+=satellite_drive_watts(mode,up,s,offset);
            input+=linear(b.spacecraft_input_dbm);
            out+=linear(b.carrier_eirp_dbw);
            ground+=linear(b.ground_input_dbm);
            combined+=linear(b.cn0_db_hz);
        }
        const double usable=energy.level(plan,1,0.);
        // Hold waveform, search and orbit fixed. Use the planner's own
        // uninterrupted threshold with all placements available.
        auto clear=plan;
        clear.modeled_outage_fraction=0.;
        const double clear_usable=energy.level(clear,1,0.);
        const double clear_margin=clear_usable-(target-penalty);
        std::cout<<"DATA "<<begin<<" rx_lat "<<receiver.latitude_deg<<" W "<<drive/n
                 <<" in_dBm "<<db(input/n)<<" out_mW "<<1000.*out/n<<" rx_dBm "<<db(ground/n)
                 <<" combined "<<db(combined/n)<<" margin "<<db(combined/n)-target
                 <<" word_usable "<<usable<<" word_margin "<<usable-target<<" min_el "<<min_el
                 <<" clear_usable "<<clear_usable<<" clear_margin "<<clear_margin
                 <<" gap_debit "<<clear_margin-(usable-target)<<'\n';
    };
    held(peer,start);
    if(id==44909) {
        held(ny,start);
        // The original GUI booked a point return, one opening before
        // recorded DATA. Do not search for a better path, area or time.
        constexpr double first=1798767106.048,slack=15.;
        s.minimum_word_seconds=floor;
        s.fill_pass=s.avoid_fragile=true;
        const double span=duration+slack;
        const int steps=std::clamp(int(std::ceil(span/5.)),16,2048);
        for(const auto receiver:{rs,lv,ny}) {
            detail::PassEnergy energy;
            double weakest=1.e9,el=90.;
            for(int i=0;i<=steps;++i) {
                const double t=first+span*i/steps;
                const auto up=orbit.at(t,station).value(),down=orbit.at(t,receiver).value();
                el=std::min({el,up.elevation_deg,down.elevation_deg});
                const auto level=satellite_budget(mode,up,down,s,4000.).cn0_db_hz;
                weakest=std::min(weakest,level);
                energy.add(level);
            }
            std::cout<<"BOOKED "<<first<<" rx_lat "<<receiver.latitude_deg<<" min_el "<<el;
            if(el>=5.) {
                const double usable=energy.level(plan,1,slack);
                std::cout<<" min "<<weakest<<" word_usable "<<usable<<" margin "<<usable-target
                         <<" SNR_2500 "<<usable-db(2500.)<<" threshold_2500 "<<target-db(2500.);
            }
            std::cout<<'\n';
        }
    }
    if(id==43803)held(nm,1798429556.736);
}
}
int main() {
    std::cout<<std::fixed<<std::setprecision(5);
    study(44909,"satellites/RS-44/20270101-0125/pass/2027-01-01-01_15-OMM.kvn",rs,lv,1798767108.096,480.,491.52);
    study(43803,"satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/orbits/2026-12-28-03_35-OMM.kvn",
          cp,nm,1798429681.664,60.,61.44);
    study(39444,"satellites/AO-73/20261231-1107/pass/station-gui/2026-12-31-11_07-OMM.kvn",
          cp,fw,1798715527.168,270.,286.72);
}
