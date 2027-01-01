// Fixed UTC engineering estimates for the Dec 31 AO-73 and Dec 28 JO-97 words.
// Run from the repository root. No radio, decoder, live elements or pass search.
#include "matrix/satellite_link.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/orbit.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

using namespace datapump;
using namespace datapump::gui::matrix_ui;

int main() {
    const satellite::Site cp{30.5052,-97.8203,240},fw{32.821796,-97.319701,200},
                          ntx{33.652,-97.377,309},nm{32.74884,-105.9776,1234};
    const auto catalog=satellite::catalog();
    std::cout<<std::fixed<<std::setprecision(4);
    for(int id:{39444,43803}) {
        const bool ao=id==39444;
        std::ifstream file(ao?
            "_ref/satellites/AO-73/20261231-1107/pass/station-gui/2026-12-31-11_07-OMM.kvn":
            "_ref/satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/orbits/2026-12-28-03_35-OMM.kvn");
        if(!file)throw std::runtime_error("Missing archived elements. Run from repository root.");
        const auto elements=satellite::parse_gp_kvn(std::string(std::istreambuf_iterator<char>(file),{}));
        const satellite::Orbit orbit(elements.at(id));
        const auto mode=std::ranges::find(catalog,id,&satellite::Mode::norad);
        if(mode==catalog.end())throw std::runtime_error("Missing relay");
        const double carrier=ao?435142000.:435104000.,offset=carrier-mode->uplink_hz;
        SatelliteSettings settings;
        settings.automatic_power=true;
        settings.fill_pass=true;
        settings.margin_db=13.;
        settings.courtesy=matrix::AveragePower::full;
        settings.noise=satellite::NoiseEnvironment::typical;
        settings.watts=ao?0.:35.;
        settings.automatic_tx_antenna=settings.automatic_rx_antenna=true;
        const auto plans=pass_receive_plans(*mode,carrier,settings);
        const auto plan=std::ranges::find_if(plans,[&](const auto& p) {
            return p.fits&&std::abs(p.word_seconds-(ao?286.72:61.44))<1.e-6&&
                p.profile.mfsk_looks==(ao?80u:20u)&&p.profile.copies==(ao?7u:6u)&&
                p.profile.mfsk_interleave_depth()==(ao?3u:7u)&&
                std::abs(std::chrono::duration<double>(p.profile.utc_opening_period()).count()-2.048)<1.e-9;
        });
        if(plan==plans.end())throw std::runtime_error("Missing archived public calendar");
        auto interruption=matrix_interruption(*mode);
        settings.minimum_word_seconds=interruption.minimum_word_seconds=ao?270.:60.;
        const auto tx=pass_word_plan(matrix::SatelliteChannel::scheduled(id),carrier,interruption,satellite_page_depth);
        const double required=plan->cn0_db_hz-plan->margin_db;
        if(!tx.fits||interruption.gap_seconds!=(ao?1.:0.)||tx.word_seconds!=plan->word_seconds||
           std::abs(tx.cn0_db_hz-tx.margin_db-required)>1.e-6)
            throw std::runtime_error("Transmit calendar and receive quote disagree");
        std::cout<<id<<" required_dBHz "<<required<<" reserve_dB "<<settings.margin_db
                 <<" word_s "<<plan->word_seconds<<" gap_s "<<interruption.gap_seconds<<'\n'
                 <<"window min_margin linear_mean_margin max_margin min_TX_deg min_RX_deg "
                   "min_W max_W min_up_dBHz min_down_dBHz samples_at_reserve/total\n";
        const auto evaluate=[&](const char* label,double begin,satellite::Site peer,bool slack=false,
                                bool flat=false,bool current_auto=false) {
            auto config=settings;
            config.automatic_tx_antenna=config.automatic_rx_antenna=!flat;
            const double duration=plan->word_seconds+(slack?15.:0.);
            // Match the scheduler's endpoint-inclusive grid for a booking. Sample
            // the actual DATA more densely for descriptive energy averages.
            const int n=slack?std::clamp(int(std::ceil(duration/5.)),16,2048):int(std::ceil(duration/.25));
            double lo=1e9,hi=-1e9,linear=0.,min_up=90.,min_down=90.,min_w=1e9,max_w=0.;
            double up_cn0=1e9,down_cn0=1e9;
            int at_reserve=0;
            for(int i=0;i<=n;++i) {
                const double t=begin+duration*i/n;
                const auto up=orbit.at(t,cp).value(),down=orbit.at(t,peer).value();
                if(ao&&!current_auto) {
                    // The archived Auto rounded down to a whole percent. Reuse
                    // the fixed-ceiling path at that instant for the old command.
                    config.watts=satellite::power_watts({},mode->uplink_hz,up.elevation_deg,satellite::PowerRamp::matrix);
                }
                const auto watts=satellite_drive_watts(*mode,up,config,offset);
                const auto b=satellite_budget(*mode,up,down,config,offset);
                const double margin=b.cn0_db_hz-required;
                if(!std::isfinite(margin))throw std::runtime_error("No physical budget");
                lo=std::min(lo,margin);
                hi=std::max(hi,margin);
                linear+=(i==0||i==n?.5:1.)*std::pow(10.,margin/10.);
                min_up=std::min(min_up,up.elevation_deg);
                min_down=std::min(min_down,down.elevation_deg);
                min_w=std::min(min_w,watts);
                max_w=std::max(max_w,watts);
                up_cn0=std::min(up_cn0,b.uplink_cn0_db_hz);
                down_cn0=std::min(down_cn0,b.downlink_cn0_db_hz);
                at_reserve+=margin+1.e-8>=settings.margin_db;
            }
            std::cout<<label<<' '<<lo<<' '<<10.*std::log10(linear/n)<<' '<<hi<<' '<<min_up<<' '
                     <<min_down<<' '<<min_w<<' '<<max_w<<' '<<up_cn0<<' '<<down_cn0<<' '<<at_reserve<<'/'<<n+1<<'\n';
        };
        if(ao) {
            const double book=1798715523.072,data=1798715527.168;
            evaluate("CP-book-flat",book,cp,true,true);
            evaluate("CP-book",book,cp,true);
            evaluate("FW-book",book,fw,true);
            evaluate("FW-book-current-power",book,fw,true,false,true);
            evaluate("FW-DATA",data,fw);
            evaluate("FW-DATA-flat",data,fw,false,true);
            evaluate("NTX-DATA",data,ntx);
        } else {
            const double early=1798429556.736,late=1798429681.664;
            evaluate("NM-first-DATA",early,nm);
            evaluate("NM-second-DATA",late,nm);
            evaluate("NM-second-DATA-flat",late,nm,false,true);
            evaluate("NM-first-if-booked",early,nm,true);
            evaluate("NM-second-if-booked",late,nm,true);
        }
    }
}
