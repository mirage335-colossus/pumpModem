#include "matrix/satellite_link.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/orbit.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>
using namespace datapump;
using namespace datapump::gui::matrix_ui;

int main(int argc,char** argv) {
    const std::string_view antenna=argc==3?argv[2]:"flat";
    if((argc!=2&&argc!=3)||(antenna!="flat"&&antenna!="tx"&&antenna!="rx"&&antenna!="both"))
        throw std::runtime_error("Expected archived OMM file and optional Auto antenna selection");
    std::ifstream input(argv[1]);
    const auto elements=satellite::parse_gp_kvn(std::string(std::istreambuf_iterator<char>(input),{}));
    satellite::Orbit orbit(elements.at(44909));
    const auto catalog=satellite::catalog();
    const auto mode=std::ranges::find(catalog,44909,&satellite::Mode::norad);
    if(mode==catalog.end())throw std::runtime_error("RS-44 missing");
    const satellite::Site cp{30.5129,-97.8187,286},lv{40.42,-105.06,1520},ny{41.74309,-74.02873,200};
    SatelliteSettings settings;
    settings.margin_db=13.; // Original fixed booking, independent of today's GUI default.
    settings.watts=0; // IC-7100 Auto, 100% mean power on this relay.
    settings.automatic_power=true;
    settings.automatic_tx_antenna=antenna=="tx"||antenna=="both";
    settings.automatic_rx_antenna=antenna=="rx"||antenna=="both";
    settings.avoid_fragile=true;
    settings.minimum_word_seconds=480;
    settings.fill_pass=true;
    auto gap=matrix_interruption(*mode);
    gap.minimum_word_seconds=settings.minimum_word_seconds;
    const auto plan=pass_word_plan(matrix::SatelliteChannel::scheduled(44909),145969000.,gap,satellite_page_depth);
    if(!plan.fits||std::abs(plan.word_seconds-491.52)>1.e-6||gap.gap_seconds!=10.)
        throw std::runtime_error("Does not match the recorded public calendar");
    const double required=plan.cn0_db_hz-plan.margin_db;
    std::cerr<<std::setprecision(10)<<"Gap "<<gap.gap_seconds<<" reference "<<plan.cn0_db_hz<<" margin "<<plan.margin_db<<" required "<<required<<"\n";
    // Pass and radio used the same station at both ends. Include launch slack.
    const double duration=plan.word_seconds+15.;
    const int steps=static_cast<int>(std::ceil(duration/5.));
    const auto check_window=[&](const char* name,satellite::Site peer) {
        double minimum=1e9;
        for(int i=0;i<=steps;++i) {
            const double t=1798767106.048+duration*i/steps;
            const auto up=orbit.at(t,cp).value(),down=orbit.at(t,peer).value();
            if(std::min(up.elevation_deg,down.elevation_deg)<5.) {
                std::cerr<<name<<" outside the 5 degree window\n";
                return;
            }
            minimum=std::min(minimum,satellite_budget(*mode,up,down,settings,4000.).cn0_db_hz);
        }
        std::cerr<<name<<" minimum "<<minimum<<" margin "<<minimum-required
                 <<" remaining "<<minimum-required-settings.margin_db<<"\n";
    };
    check_window("CP",cp);
    // Substitute only the destination. Do not optimize the booked opening.
    check_window("LV",lv);
    check_window("NY",ny);
    // The actual word started one 2.048 s opening later. Match the archived
    // tone measurements by UTC second, using the same uplink at all sites.
    std::cout<<std::fixed<<std::setprecision(8)<<"epoch,PEP,up_loss,up_CN0,sat_dBm,gain,compression,carrier_W,T_sat,T_ground";
    for(auto name:{"CP","LV","NY"})
        for(auto field:{"el_deg","range_km","loss_dB","ground_dBm","down_CN0","combined_CN0"})std::cout<<","<<name<<"_"<<field;
    std::cout<<"\n";
    for(int t=1798767108;t<1798767600;++t) {
        const auto up=orbit.at(t,cp).value();
        const auto b=satellite_budget(*mode,up,up,settings,4000.);
        std::cout<<t<<","<<satellite_drive_watts(*mode,up,settings,4000.)
                 <<","<<b.uplink_loss_db<<","<<b.uplink_cn0_db_hz<<","<<b.spacecraft_input_dbm<<","<<b.linear_gain_db
                 <<","<<b.compression_db<<","<<std::pow(10.,b.carrier_eirp_dbw/10.)<<","<<b.noise.spacecraft_system_kelvin<<","<<b.noise.ground_system_kelvin;
        for(auto site:{cp,lv,ny}) {
            const auto down=orbit.at(t,site).value();
            const auto d=satellite_budget(*mode,up,down,settings,4000.);
            std::cout<<","<<down.elevation_deg<<","<<down.range_km<<","<<d.downlink_loss_db<<","<<d.ground_input_dbm<<","<<d.downlink_cn0_db_hz<<","<<d.cn0_db_hz;
        }
        std::cout<<"\n";
    }
}
