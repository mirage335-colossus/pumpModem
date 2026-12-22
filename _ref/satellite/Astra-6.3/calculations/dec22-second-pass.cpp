// Recompute both field tables from their retained observation columns.
// c++ -std=c++20 -O2 -Iinclude _ref/satellite/Astra-6.3/calculations/dec22-second-pass.cpp build/dev/libdatapump_satellite.a -o /tmp/dec22-geometry
// /tmp/dec22-geometry _ref/satellite/Astra-6.3/measurements/dec22-second-pass /tmp/recomputed
//
// *_seen_utc records host polling, not RF keying times. Only matching local playback
// and keyed meter records qualify a send. Neither establishes reception elsewhere.
// "meter Raw peaks" after PTT belongs to this burst. "Last TX" can be stale.
// Only RX transcript lines (including continuations) and passive FT detections
// are receive records. Tuning menus and local text echoes are excluded. Preserve
// transcript underscores verbatim and leave missing detector S/N values blank.
#include "datapump/satellite/noise.hpp"
#include "datapump/satellite/uplink.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

using namespace datapump::satellite;
using namespace std::chrono;
namespace fs=std::filesystem;
namespace {
constexpr auto tx_header="utc_slot,relay,mode,parity,message,cursor_hz,status,request_seen_utc,ptt_seen_utc,"
    "local_playback_seen_utc,rx_stop_seen_utc,cancel_seen_utc,menu_power,experiment_cap_w,setting_w,"
    "first_ptt_plan_lsb_hz,po_peak_raw,alc_peak_raw";
constexpr auto rx_header="utc_slot,relay,mode,parity,message,audio_hz,source,transcript_seen_utc,"
    "detector_mid_utc,detector_dial_hz,detector_snr_db2500";
// Fixed TLEs, station and dial trims used on this date. The gain and noise
// estimates below use the linked build's models, not measured spacecraft data.
const Orbit rs("1 44909U 19096E   26356.02820410  .00000036  00000-0  91409-4 0  9996",
               "2 44909  82.5202 214.8806 0218396  65.2777 297.0885 12.79750962326377");
const Orbit jo("1 43803U 18099AX  26355.91370681  .00007535  00000-0  19361-3 0  9994",
               "2 43803  97.3906  59.9165 0004109 329.7900  30.3108 15.39579880442452");
const Orbit to("1 44881U 19093C   26356.23572635  .00000448  00000-0  56253-4 0  9993",
               "2 44881  97.7347  63.6889 0013246 181.5244 178.5934 14.86754462379356");
constexpr double midnight=duration_cast<seconds>(sys_days{2026y/December/22}.time_since_epoch()).count();
double utc(const std::string& s) {
    if(!s.starts_with("2026-12-22T")||!s.ends_with('Z'))throw std::runtime_error("Unexpected UTC "+s);
    return midnight+3600*std::stoi(s.substr(11,2))+60*std::stoi(s.substr(14,2))+std::stod(s.substr(17));
}
void recalculate(const fs::path& in,const fs::path& out,bool tx) {
    std::ifstream input(in);
    std::string line;
    const std::string header=tx?tx_header:rx_header;
    if(!std::getline(input,line)||!line.starts_with(header))throw std::runtime_error("Missing observations in "+in.string());
    std::ofstream output(out);
    output.exceptions(std::ios::failbit|std::ios::badbit);
    output<<header<<",el_deg,range_km,"<<(tx?
        "target_up_tone0_hz,assumed_down_tone0_hz,pred_mid_lsb_hz,up_fspl_db,nominal_demand_pct,"
        "nominal_demand_mw,model_extra_up_loss_db,model_sc_input_dbm,model_up_cn0_dbhz,model_linear_demand_mw":
        "approx_down_tone0_hz,down_fspl_db")<<'\n'<<std::fixed;
    while(std::getline(input,line)) {
        // The retained FT messages and all other fields contain no commas or quotes.
        std::istringstream stream(line+",");
        std::vector<std::string> row(tx?18:11);
        for(auto& value:row)if(!std::getline(stream,value,','))throw std::runtime_error("Short record");
        for(auto& value:row)output<<value<<',';
        const auto slot=utc(row[0]);
        const bool is_rs=row[1]=="RS-44",ft4=row[2]=="FT4",passive=!tx&&row[6]=="passive";
        const double period=ft4?7.5:15.;
        if((!is_rs&&row[1]!="JO-97"&&!(passive&&row[1]=="TO-108"))||
           (!ft4&&row[2]!="FT8")||std::fmod(slot,period)!=0||
           row[3]!=(std::fmod(slot,2*period)?"odd":"even"))throw std::runtime_error("Check slot "+row[0]);
        const Orbit& orbit=is_rs?rs:row[1]=="JO-97"?jo:to;
        const auto modes=catalog();
        const auto m=std::ranges::find(modes,orbit.norad(),&Mode::norad);
        if(m==modes.end()||!m->inverting)throw std::runtime_error("Unknown relay");
        // Legacy used terrain + geoid. The stand-alone USB monitor used 265 m.
        const Site site{30.503322,-97.801092,passive?265.:250.901206772376};
        const auto mid=slot+(ft4?2.972:6.82);
        const auto t=passive?utc(row[8]):mid;
        if(std::abs(t-mid)>period/2)throw std::runtime_error("Check passive slot");
        const auto p=orbit.at(t,site).value();
        const double q=1-p.range_rate_km_s/299792.458;
        const double tone=std::stod(row[5]);
        // Legacy virtual USB placement is a tuning approximation. Only the passive
        // sample supplies a contemporaneous detector dial. Tone 0 is the low FT
        // audio tone, not the instantaneous GFSK frequency of the first symbol.
        const double down=passive?(std::stod(row[9])+tone)/q:(is_rs?435610300:145855800)+tone;
        output<<std::setprecision(2)<<p.elevation_deg<<','<<std::setprecision(1)<<p.range_km;
        if(!tx) {
            output<<','<<std::setprecision(0)<<down<<','<<std::setprecision(2)
                  <<free_space_loss_db(down,p.range_km)<<'\n';
            continue;
        }
        if(row[6]=="cancelled_no_ptt") {
            if(!row[8].empty()||!row[9].empty()||row[11].empty()||!row[14].empty()||
               !row[16].empty()||!row[17].empty())throw std::runtime_error("Check cancellation");
            output<<",,,,,,,,,,\n";
            continue;
        }
        if(row[6]!="local_playback"||row[8].empty()||row[9].empty()||!row[11].empty()||
           utc(row[8])>utc(row[9])||row[16].empty()||row[17].empty())throw std::runtime_error("Check playback");
        const double up=(is_rs?581602400:580975000)-down; // RS-44 includes −2600 Hz sum trim
        const double watts=std::stod(row[14]);
        // Nominal control uses 0 dBi, free-space loss and 3 dB. The separate
        // signal model also adds 6 max(0, 1 - elevation / 30 deg)^2 dB. The
        // atmospheric term is zero here. Both use the catalog RF center. Only
        // uplink terms are used. No remote receiver position is assumed here.
        const double nominal=nominal_demand_fraction(*m,p.range_km,0.,watts);
        const auto model=relay_budget(*m,p,p,{10*std::log10(watts),transponder(*m)});
        const double extra=model.uplink_loss_db-free_space_loss_db(m->uplink_hz,p.range_km)-3;
        const double nominal_mw=1000*nominal*transponder(*m).shared_eirp_watts();
        const double model_mw=1000*std::pow(10.,model.demand_eirp_dbw/10.);
        if(!(std::abs(nominal_mw*std::pow(10.,-extra/10.)-model_mw)<1e-6))
            throw std::runtime_error("Check nominal and signal loss models");
        output<<','<<std::setprecision(0)<<up<<','<<down<<','<<up/q+tone<<','
              <<std::setprecision(2)<<free_space_loss_db(up,p.range_km)<<','<<nominal*100<<','
              <<nominal_mw<<','<<extra<<','<<model.spacecraft_input_dbm<<','
              <<model.uplink_cn0_db_hz<<','<<model_mw<<'\n';
    }
    output.close();
}
}
int main(int argc,char** argv) try {
    if(argc!=3)throw std::runtime_error("Expected input and output directories");
    fs::create_directories(argv[2]);
    if(fs::equivalent(argv[1],argv[2]))throw std::runtime_error("Use a separate output directory");
    for(auto file:{"transmit.csv","received.csv"})
        recalculate(fs::path(argv[1])/file,fs::path(argv[2])/file,file==std::string_view("transmit.csv"));
} catch(const std::exception& err) {
    std::cerr<<err.what()<<'\n';
    return 1;
}
