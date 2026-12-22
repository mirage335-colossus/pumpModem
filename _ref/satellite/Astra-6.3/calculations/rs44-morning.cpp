// A reconstruction, not telemetry. Keep the flight elements fixed across catalog refreshes.
#include "datapump/satellite/geoid.hpp"
#include "datapump/satellite/noise.hpp"
#include "datapump/satellite/terrain.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
using namespace datapump::satellite;

struct Frame {
    double slot; // seconds relative to 14:00:00 UTC
    bool ft8;
    int trim, audio, watts, po, alc;
    const char* message;
};
constexpr auto cq="CQ AB3PI EM10";
constexpr Frame frames[]={
    {-435,true,-1700,1880,20,80,8,cq}, {-390,true,-1700,1880,20,82,8,cq},
    {-330,false,-1700,1520,20,74,8,cq}, {-307.5,false,-1700,1520,20,74,8,cq},
    {-277.5,false,-1700,1520,20,69,9,cq},
    {-225,false,-1700,1400,30,105,9,"N2YZH AB3PI EM10"},
    {-195,false,-1700,1400,30,105,9,"WV8T AB3PI EM10"},
    {-135,false,0,720,30,120,9,"WV8T AB3PI EM10"},
    {-90,false,0,1690,30,108,9,"NF3R AB3PI EM10"},
    {-60,false,0,1690,30,108,9,"N2YZH AB3PI EM10"},
    {0,false,0,1690,20,76,9,"N2YZH AB3PI R-11"},
    {30,false,0,1690,20,76,9,"NF3R AB3PI R-11"},
    {75,true,0,1690,20,72,9,cq}, {180,true,770,1690,20,81,10,cq},
    {300,true,770,1690,20,77,10,cq}
};
int main() {
    using namespace std::chrono;
    const auto base=(sys_days{2026y/December/22}+14h).time_since_epoch().count();
    const double utc0=base*3600.;
    const Orbit orbit("1 44909U 19096E   26356.02820410  .00000036  00000-0  91409-4 0  9996",
                      "2 44909  82.5202 214.8806 0218396  65.2777 297.0885 12.79750962326377");
    Site tx{30.503322,-97.801092};
    tx.altitude_m=terrain_height_m(tx.latitude_deg,tx.longitude_deg)+geoid_undulation_m(tx);
    const Site ny{41.743088,-74.028727,200};
    const auto rows=catalog();
    const auto& relay=*std::ranges::find(rows,44909,&Mode::norad);
    std::printf("utc_slot,mode,message,tx_trim_hz,audio_hz,setting_w,po_raw,alc_raw,uplink_rf_at_relay_hz,pred_tx_dial_mid_hz,el_deg,range_km,up_fspl_db,highland_el_deg,highland_range_km,highland_down_fspl_db,model_up_cn0_dbhz,model_demand_mw,model_highland_snr_db2500\n");
    for(const auto& frame:frames) {
        const double slot=utc0+frame.slot,mid=slot+(frame.ft8?6.82:2.972);
        const auto up=orbit.at(mid,tx).value(),down=orbit.at(mid,ny).value();
        const auto rf=145993000-frame.trim-frame.audio;
        const double dial=rf/(1-up.range_rate_km_s/299792.458)+frame.audio;
        const auto b=relay_budget(relay,up,down,{10*std::log10(frame.watts),transponder(relay)});
        auto time=static_cast<std::time_t>(slot);
        char date[40];
        std::strftime(date,sizeof date,"%FT%T",std::gmtime(&time));
        std::printf("%s.%dZ,FT%d,%s,%d,%d,%d,%d,%d,%d,%.0f,%.2f,%.1f,%.2f,%.2f,%.1f,%.2f,%.2f,%.2f,%.2f\n",
            date,int(10*(slot-time)),frame.ft8?8:4,frame.message,frame.trim,frame.audio,frame.watts,frame.po,
            frame.alc,rf,dial,up.elevation_deg,up.range_km,free_space_loss_db(rf,up.range_km),down.elevation_deg,
            down.range_km,free_space_loss_db(435611000,down.range_km),b.uplink_cn0_db_hz,
            1000*std::pow(10.,b.demand_eirp_dbw/10.),b.cn0_db_hz-10*std::log10(2500.));
    }
}
