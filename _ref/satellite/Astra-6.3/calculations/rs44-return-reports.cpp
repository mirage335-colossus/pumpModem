// Conditional two-leg comparisons for second-pass.md. No fitted parameters.
// c++ -std=c++20 -O2 -Iinclude _ref/satellite/Astra-6.3/calculations/rs44-return-reports.cpp build/dev/libdatapump_satellite.a -o /tmp/rs44-reports
#include "datapump/satellite/noise.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string_view>
using namespace datapump::satellite;
using namespace std::chrono;
struct Trial {
    const char* peer;
    const char* grid;
    int minute;
    double second, watts;
    int report;
};
// Associate each report with a plausible preceding call, not a unique
// identification of which burst a peer measured. See transmit.csv.
constexpr Trial trials[]{
    {"KJ5PKU","DM61",46,45,20,-4}, {"WM6Y","DM13",50,15,15,-1},
    {"KT8O","EN71",51,0,10,-13}, {"N2YZH","FN22",52,52.5,4,-9},
    {"KK7MNC","CN87",54,7.5,4,-1}
};
int main() {
    const Orbit orbit("1 44909U 19096E   26356.02820410  .00000036  00000-0  91409-4 0  9996",
                      "2 44909  82.5202 214.8806 0218396  65.2777 297.0885 12.79750962326377");
    const auto modes=catalog();
    const auto& relay=*std::ranges::find(modes,44909,&Mode::norad);
    const auto day=sys_days{2026y/December/22};
    const double start=duration_cast<seconds>((day+15h).time_since_epoch()).count();
    const double ref=10*std::log10(2500.);
    std::puts("station,grid,utc_slot,setting_w,ground_tx_el_deg,ground_tx_range_km,ground_rx_el_deg,ground_rx_range_km,up_cn0_dbhz,down_cn0_dbhz,model_snr_db2500,grid_min_db,grid_max_db,report_db,report_minus_model_db");
    for(auto t:trials) {
        const double mid=start+60*t.minute+t.second+2.972;
        const auto up=orbit.at(mid,{30.503322,-97.801092,250.9012}).value();
        const auto g=t.grid;
        const double lat=(g[1]-'A')*10+g[3]-'0'-90+.5;
        const double lon=(g[0]-'A')*20+2*(g[2]-'0')-180+1.;
        const auto sample=[&](int i,int j) {
            return orbit.at(mid,{lat+i*.125,lon+j*.25,0}).value();
        };
        const auto budget=[&](const Position& down) {
            if(down.elevation_deg<0)throw std::runtime_error("Check visibility");
            return relay_budget(relay,up,down,{10*std::log10(t.watts),transponder(relay)});
        };
        const auto center=sample(0,0);
        const auto b=budget(center);
        const double model=b.cn0_db_hz-ref;
        double lo=model,hi=model;
        for(int i=-4;i<=4;i++)for(int j=-4;j<=4;j++) {
            const double snr=budget(sample(i,j)).cn0_db_hz-ref;
            lo=std::min(lo,snr);
            hi=std::max(hi,snr);
        }
        std::printf("%s,%s,15:%02d:%04.1f,%.0f,%.2f,%.1f,%.2f,%.1f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%.2f\n",
                    t.peer,g,t.minute,t.second,t.watts,up.elevation_deg,up.range_km,center.elevation_deg,
                    center.range_km,b.uplink_cn0_db_hz,b.downlink_cn0_db_hz,model,lo,hi,t.report,t.report-model);
    }
}
