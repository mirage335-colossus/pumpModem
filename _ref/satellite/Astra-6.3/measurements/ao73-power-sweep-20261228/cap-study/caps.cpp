// Offline sensitivity calculation. Run from cap-study as described in README.md.
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/noise.hpp"
#include "datapump/satellite/uplink.hpp"
#include "datapump/matrix/session.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace sat = datapump::satellite;
namespace mx = datapump::matrix;
using namespace std;

constexpr sat::Site tx{30.5052, -97.8203, 240.}, rx{32.74884, -105.9776, 1234.};
constexpr double ref_time = 1798496627.712 + 1.536, ref_w = 8.75;
constexpr long day_start = 1798416000; // 2026-12-28 UTC
constexpr double rad = numbers::pi / 180.;
constexpr double voice_mean=mx::average_fraction(mx::AveragePower::voice);
constexpr double voice_peak=mx::peak_fraction(mx::AveragePower::voice);

double proposed(double el) {
    if (el < -5 || el > 90) throw runtime_error("elevation outside proposal");
    if (el < 10) return 35;
    if (el < 15) return 25;
    if (el < 30) return 20;
    if (el < 60) return 25;
    return 35;
}

double step(double hz, double w) {
    return sat::ic7100_power_percent(hz, w) * sat::ic7100_power_scale_watts(hz) / 100;
}

double vertical(const sat::Position& p, double tilt=0, double heading=0) {
    const double e=p.elevation_deg*rad, t=tilt*rad;
    const double u=sin(e)*cos(t)+cos(e)*sin(t)*cos((p.azimuth_deg-heading)*rad);
    if (abs(u)>=1.) throw runtime_error("exact antenna null");
    return 20*log10(cos(numbers::pi*u/2)/sqrt(1-u*u));
}

struct Path {
    sat::Position up,down;
    double w;
    double broadside_dbi=-1.5;
    // Full-drive comparison. Only the vertical shape and the assumed gain
    // normalization change the modeled EIRP from the nominal control value.
    sat::RelayBudget budget(const sat::Mode& mode, double tilt=0, double heading=0) const {
        double dbw = 10*log10(w) + broadside_dbi + vertical(up,tilt,heading);
        return sat::relay_budget(mode,up,down,{dbw,sat::transponder(mode)},vertical(down));
    }
};

void pass(const sat::Mode& mode, const sat::Orbit& orbit) {
    const Path ref{orbit.at(ref_time,tx).value(),orbit.at(ref_time,rx).value(),ref_w};
    const auto anchor=ref.budget(mode);
    array<double,360> tilted_ref{};
    for (int h=0; h<360; ++h) tilted_ref[h]=ref.budget(mode,5,h).cn0_db_hz;
    ofstream f("ao73.csv");
    f<<"unix_utc,tx_el_deg,rx_el_deg,tx_km,rx_km,proposal_w,nominal_w,change_at_radio_db,"
       "change_at_satellite_db,change_combined_db,tilt_min_db,tilt_max_db,constant_20_db,constant_35_db,"
       "auto_rf_w,auto_mean_w,auto_peak_w,direct_vs_auto_cn0_db,direct_wanted_pct,"
       "direct_shared_compression_db,direct_input_dbm,direct_carrier_mw,direct_ground_dbm,"
       "direct_up_dbhz,direct_down_dbhz,direct_combined_dbhz,fixed35_input_dbm,"
       "fixed35_carrier_mw,fixed35_ground_dbm,fixed35_up_dbhz,fixed35_down_dbhz,fixed35_combined_dbhz\n";
    f<<fixed<<setprecision(6);
    for (long t=day_start+22*3600+900; t<=day_start+22*3600+1680; ++t) {
        auto a=orbit.at(t,tx).value(), b=orbit.at(t,rx).value();
        if (min(a.elevation_deg,b.elevation_deg)<5.) continue;
        const double cap=proposed(a.elevation_deg);
        const Path path{a,b,step(mode.uplink_hz,cap)};
        const auto estimate=path.budget(mode);
        double lo=1e6, hi=-1e6;
        for (int h=0; h<360; ++h) {
            const double relative=path.budget(mode,5,h).cn0_db_hz-tilted_ref[h];
            lo=min(lo,relative);
            hi=max(hi,relative);
        }
        f<<t<<','<<a.elevation_deg<<','<<b.elevation_deg<<','<<a.range_km<<','<<b.range_km
         <<','<<cap<<','<<path.w<<','<<10*log10(path.w/ref_w)
         <<','<<estimate.spacecraft_input_dbm-anchor.spacecraft_input_dbm
         <<','<<estimate.cn0_db_hz-anchor.cn0_db_hz<<','<<lo<<','<<hi;
        const auto fixed35=Path{a,b,35.}.budget(mode);
        f<<','<<Path{a,b,step(mode.uplink_hz,20.)}.budget(mode).cn0_db_hz-anchor.cn0_db_hz
         <<','<<fixed35.cn0_db_hz-anchor.cn0_db_hz;
        // Only the comparator uses demand targeting and the settled voice envelope.
        const double rf=sat::uplink_watts(mode,a,100,-1.5,mode.uplink_hz,voice_mean,voice_peak);
        const auto current=Path{a,b,rf*voice_mean}.budget(mode);
        f<<','<<rf<<','<<rf*voice_mean<<','<<rf*voice_peak<<','<<estimate.cn0_db_hz-current.cn0_db_hz
         <<','<<100*pow(10.,estimate.demand_eirp_dbw/10.)/estimate.available_eirp_watts
         <<','<<estimate.compression_db;
        for (const auto& link : {estimate,fixed35}) {
            f<<','<<link.spacecraft_input_dbm<<','<<1000*pow(10.,link.carrier_eirp_dbw/10.)
             <<','<<link.ground_input_dbm<<','<<link.uplink_cn0_db_hz<<','<<link.downlink_cn0_db_hz
             <<','<<link.cn0_db_hz;
        }
        f<<'\n';
    }
    if (!f.flush()) throw runtime_error("pass output");
}

// Include every complete two-site window of the UTC day for the two example
// spacecraft. Compare the two distributions on the same one-second grid.
void windows(ostream& out, const sat::Mode& mode, const sat::Orbit& orbit) {
    const double hz=mode.uplink_hz, full=sat::ic7100_power_scale_watts(hz);
    const double gain=mode.norad==39444 ? -1.5 : 0.;
    struct Window {
        int mask;
        double peak_tx=0,peak_rx=0,sum=0;
        vector<double> direct{},fixed{};
    };
    array<Window,2> windows{{{5},{10}}};
    for (long t=day_start; t<day_start+86400; ++t) {
        const auto a=orbit.at(t,tx).value(), b=orbit.at(t,rx).value();
        const double el=min(a.elevation_deg,b.elevation_deg);
        for (auto& w : windows) {
            if (el<w.mask) {
                const auto n=w.direct.size();
                if (!n) continue;
                const auto first=t-static_cast<long>(n);
                if (first>day_start) {
                    out<<mode.norad<<','<<w.mask<<','<<first<<','<<n<<','<<w.peak_tx<<','<<w.peak_rx
                       <<','<<w.sum/n<<','<<full;
                    for (auto* samples : {&w.direct,&w.fixed}) {
                        sort(samples->begin(),samples->end());
                        out<<','<<samples->front()<<','<<samples->at((n-1)/10);
                    }
                    out<<'\n';
                }
                w=Window{w.mask};
                continue;
            }
            const double power=step(hz,proposed(a.elevation_deg)*full/35.);
            const auto direct=Path{a,b,power,gain}.budget(mode);
            const auto fixed=Path{a,b,full,gain}.budget(mode);
            if (!isfinite(direct.cn0_db_hz) || !isfinite(fixed.cn0_db_hz) ||
                direct.compression_db>0 || fixed.compression_db>0)
                throw runtime_error("invalid or limited reference link");
            w.peak_tx=max(w.peak_tx,a.elevation_deg);
            w.peak_rx=max(w.peak_rx,b.elevation_deg);
            w.sum+=power;
            w.direct.push_back(direct.cn0_db_hz);
            w.fixed.push_back(fixed.cn0_db_hz);
        }
    }
}

// Compare near 20 degrees on the first qualifying descent of the UTC day.
// These are point calculations before any scheduling, mode or overlap checks.
void example(ostream& out, const sat::Mode& mode, const sat::Orbit& orbit) {
    auto altitude=[&](double t){return orbit.at(t,tx).value().elevation_deg;};
    for (long t=day_start+5; t<=day_start+86400; t+=5) {
        if (altitude(t)>20 || altitude(t-5)<=20) continue;
        double lo=t-5, hi=t;
        for (int i=0; i<24; ++i) {
            const double mid=(lo+hi)*.5;
            if (altitude(mid)>20) lo=mid; else hi=mid;
        }
        auto a=orbit.at(hi,tx).value();
        for (bool reduced : {false,true}) {
            if (reduced && mode.norad!=39444) continue;
            const double hz=mode.uplink_hz;
            const double mean=reduced?voice_mean:1., peak=reduced?voice_peak:1.;
            const double ordinary=sat::uplink_watts(mode,a,100,0.,hz,mean,peak);
            const double direct=step(hz,proposed(a.elevation_deg));
            // Preserve the earlier ceiling-only comparison separately.
            const double limit=step(hz,proposed(a.elevation_deg)/peak);
            const double capped=min(ordinary,limit);
            out<<mode.norad<<','<<mode.name<<','<<hi<<','<<a.elevation_deg<<','<<a.range_km<<','
               <<mean<<','<<peak<<','<<ordinary<<','<<capped<<','<<mean*capped<<','<<peak*capped
               <<','<<10*log10(capped/ordinary)<<','<<direct
               <<','<<10*log10(direct/(mean*ordinary))<<','<<10*log10(direct/(peak*ordinary))<<'\n';
        }
        return;
    }
    throw runtime_error("no 20 degree crossing");
}

int main() try {
    ifstream kvn("../orbits/AMSAT-GP.kvn");
    const auto orbits=sat::parse_gp_kvn(string(istreambuf_iterator<char>(kvn),{}));
    ofstream out("examples.csv");
    ofstream daily("windows.csv");
    daily<<"norad,mask_deg,start_unix_utc,samples,peak_tx_deg,peak_rx_deg,mean_setting_w,fixed_w,"
           "direct_min_dbhz,direct_p10_dbhz,fixed_min_dbhz,fixed_p10_dbhz\n"<<fixed<<setprecision(6);
    out<<"norad,mode,unix_utc,tx_el_deg,tx_km,mean_fraction,peak_fraction,auto_radio_w,"
         "capped_radio_w,capped_mean_w,capped_peak_w,change_db,direct_radio_w,"
         "direct_vs_auto_mean_db,direct_vs_auto_peak_db\n"<<fixed<<setprecision(6);
    for (auto& mode : sat::catalog()) {
        if (mode.norad!=39444 && !sat::routine_linear_relay(mode)) continue;
        sat::Orbit orbit(orbits.at(mode.norad));
        example(out,mode,orbit);
        if (mode.norad==39444) pass(mode,orbit);
        if (mode.norad==39444 || mode.norad==44909) windows(daily,mode,orbit);
    }
    if (!out.flush() || !daily.flush()) throw runtime_error("example or window output");
} catch(const exception& ex) {
    cerr<<ex.what()<<'\n';
    return 1;
}
