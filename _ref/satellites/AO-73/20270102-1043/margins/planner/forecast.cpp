#include "satellite_transfer.hpp"
#include "satellite_energy.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/station_loss.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace datapump;
using namespace datapump::gui::matrix_ui;

int main(int argc,char** argv) {
    if(argc!=3) throw std::runtime_error("usage: forecast 39444-OMM.kvn bins.tsv");
    std::ifstream in(argv[1]);
    if(!in) throw std::runtime_error("cannot open OMM input");
    const auto elements=satellite::parse_gp_kvn(std::string(std::istreambuf_iterator<char>(in),{}));
    const satellite::Orbit orbit(elements.at(39444));
    const auto catalog=satellite::catalog();
    const auto it=std::ranges::find(catalog,39444,&satellite::Mode::norad);
    if(it==catalog.end()) throw std::runtime_error("AO-73 absent from catalog");
    const auto& mode=*it;
    constexpr double carrier=435142000.,offset=2000.,start=1798887088.128;
    constexpr double word=286.72;
    const satellite::Site cp{30.5129,-97.8187,286},fw{32.82179606253518,-97.31970057388764,13},
                          lv{40.42,-105.06,1518};
    SatelliteSettings settings;
    settings.automatic_power=true;
    settings.watts=0.;
    settings.auto_scale=1.;
    settings.fill_pass=true;
    settings.margin_db=3.;
    settings.courtesy=matrix::AveragePower::full;
    settings.noise=satellite::NoiseEnvironment::typical;
    settings.automatic_tx_antenna=true;
    settings.automatic_rx_antenna=true;
    settings.peer_gain_db=0.;
    const auto plans=pass_receive_plans(mode,carrier,settings);
    const auto calendar=std::ranges::find_if(plans,[](const auto& p) {
        return p.fits && std::abs(p.word_seconds-word)<1.e-6 &&
            p.profile.mfsk_looks==80 && p.profile.copies==7 &&
            p.profile.mfsk_interleave_depth()==3 &&
            std::abs(std::chrono::duration<double>(p.profile.utc_opening_period()).count()-2.048)<1.e-9;
    });
    if(calendar==plans.end()) throw std::runtime_error("80x7x3 286.72s Auto calendar missing");
    auto interruption=matrix_interruption(mode);
    interruption.minimum_word_seconds=270.;
    const auto reference=pass_word_plan(matrix::SatelliteChannel::scheduled(39444),carrier,
                                        interruption,satellite_page_depth,false);
    if(!reference.fits||std::abs(reference.word_seconds-word)>1.e-6||
       reference.profile.mfsk_looks!=calendar->profile.mfsk_looks||
       reference.profile.copies!=calendar->profile.copies||
       reference.profile.mfsk_interleave_depth()!=calendar->profile.mfsk_interleave_depth())
        throw std::runtime_error("public AO-73 waveform reference differs from Auto calendar");
    const double required_profile_cn0=reference.cn0_db_hz-reference.margin_db;
    if(std::abs(required_profile_cn0-17.45974)>1.e-4)
        throw std::runtime_error("unexpected AO-73 waveform requirement; inspect archived result");

    std::cout<<std::fixed<<std::setprecision(5);
    std::cout<<"# UTC, actual opening, fresh AO-73 elements, 80x7x3 calendar; "
               "typical noise, full TX setting, Auto IC-7100 power, no RX gain; "
               "model estimate only.\n";
    std::cout<<"site\tcase\tTX_elev_min_deg\tRX_elev_min_deg\tPEP_W_at_open\t"
               "CNo_uplink_min\tCNo_downlink_min\tCNo_combined_word\t"
               "min_instant_margin\tword_margin\tword_margin_minus_3dBreserve\t"
               "added_TX_loss_dB\tAuto_TX_pattern_loss_open_dB\tAuto_RX_pattern_loss_open_dB\t"
               "uplink_path_loss_max_dB\tdownlink_path_loss_max_dB\t"
               "spacecraft_input_open_dbm\tcarrier_eirp_open_dbw\n";
    // Compare the same 28 eight-visit time bins as the archived audio analysis.
    // The model sees orbit, time and station assumptions only.
    std::ofstream bins(argv[2]);
    bins.exceptions(std::ios_base::failbit | std::ios_base::badbit);
    bins << std::fixed << std::setprecision(5)
         << "site\tmid_s\tcombined_cn0_dbhz\tmean_drive_w\tmean_tx_loss_db\tmean_rx_loss_db\n";
    struct SiteCase { const char* name; satellite::Site site; };
    for (const auto s : {SiteCase{"FW",fw}, SiteCase{"LV",lv}}) {
        constexpr int subdivisions = 40;
        constexpr double duration = word/28;
        for (int bin = 0; bin < 28; ++bin) {
            double linear = 0., drive = 0., tx = 0., rx = 0.;
            for (int j = 0; j < subdivisions; ++j) {
                const double utc = start + (bin + (j+.5)/subdivisions)*duration;
                const auto up = orbit.at(utc,cp).value();
                const auto down = orbit.at(utc,s.site).value();
                const auto b = satellite_budget(mode,up,down,settings,offset);
                if (!std::isfinite(b.cn0_db_hz)) throw std::runtime_error("invalid bin C/N0");
                linear += std::pow(10.,b.cn0_db_hz/10.);
                drive += satellite_drive_watts(mode,up,settings,offset);
                tx += b.uplink_station_loss_db;
                rx += b.downlink_station_loss_db;
            }
            bins << s.name << '\t' << duration*(bin+.5) << '\t'
                 << 10.*std::log10(linear/subdivisions) << '\t' << drive/subdivisions
                 << '\t' << tx/subdivisions << '\t' << rx/subdivisions << '\n';
        }
    }
    bins.close();
    for(const auto s:{SiteCase{"CP",cp},SiteCase{"FW",fw},SiteCase{"LV",lv},SiteCase{"BCAST50",fw}}) {
        for(const double tx_loss:{0.,1.,3.}) for(const double relay_loss:{0.,1.,3.}) {
            auto point=settings;
            point.gain_db=-tx_loss;
            point.health.gain_db=-relay_loss;
            detail::PassEnergy pass;
            double minimum=1.e9,up_min=1.e9,down_min=1.e9,txe=90.,rxe=90.;
            double input=0.,eirp=0.,txpath=-1.e9,downpath=-1.e9;
            double opening_watts=0.;
            double txpattern=0.,rxpattern=0.;
            const unsigned n=1152;
            for(unsigned i=0;i<=n;++i) {
                const double utc=start+word*double(i)/n;
                const auto up=orbit.at(utc,cp).value();
                const auto down=s.name==std::string_view("BCAST50")?
                    *broadcast_downlink(up.altitude_km,.5):orbit.at(utc,s.site).value();
                const double w=satellite_drive_watts(mode,up,point,offset);
                if(i==0) opening_watts=w;
                const auto b=satellite_budget(mode,up,down,point,offset);
                if(!std::isfinite(b.cn0_db_hz)) throw std::runtime_error("invalid C/N0");
                if(i==0) {
                    input=b.spacecraft_input_dbm;
                    eirp=b.carrier_eirp_dbw;
                    txpattern=b.uplink_station_loss_db;
                    rxpattern=b.downlink_station_loss_db;
                }
                pass.add(b.cn0_db_hz);
                minimum=std::min(minimum,b.cn0_db_hz-required_profile_cn0);
                up_min=std::min(up_min,b.uplink_cn0_db_hz);
                down_min=std::min(down_min,b.downlink_cn0_db_hz);
                txe=std::min(txe,up.elevation_deg);
                rxe=std::min(rxe,down.elevation_deg);
                txpath=std::max(txpath,b.uplink_loss_db);
                downpath=std::max(downpath,b.downlink_loss_db);
            }
            auto plan=*calendar;
            const double cn0=pass.level(plan,1,0.);
            const double margin=cn0-required_profile_cn0;
            std::cout<<s.name<<"\tTXloss="<<tx_loss<<",relay_loss="<<relay_loss<<'\t'
                <<txe<<'\t'<<rxe<<'\t'<<opening_watts<<'\t'<<up_min<<'\t'
                <<down_min<<'\t'<<cn0<<'\t'<<minimum<<'\t'<<margin<<'\t'
                <<margin-settings.margin_db<<'\t'<<tx_loss<<'\t'<<txpattern<<'\t'<<rxpattern<<'\t'
                <<txpath<<'\t'<<downpath<<'\t'<<input<<'\t'<<eirp<<'\n';
        }
    }
}
