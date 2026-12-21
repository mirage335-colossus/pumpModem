// Conditional relay-budget calculations, not measured transponder gains.
// Build from the repository root with C++20 and src/satellite/catalog.cpp.
// Fixed, rounded geometries come from ft4-received-levels.md. The remote
// grids represent hypothetical positions at grid centers. The local cases
// reverse the two geometries; uplink/downlink frequencies do not reverse.
#include "datapump/satellite/noise.hpp"
#include "datapump/satellite/uplink.hpp"
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

using namespace datapump::satellite;

namespace {
struct Case {
    int norad;
    double remote_range, remote_elevation, cedar_range, cedar_elevation;
    double observed_eirp_w;
};
constexpr Case cases[] = {
    {44909,2025.82,34.276,3683.,6.2,.520}, // RS-44, DM13
    {43803,890.847,27.092,1613.,9.4,.006}  // JO-97, EM97
};
const Mode& find_mode(int norad,bool mode_a=false) {
    for (const auto& m:catalog())
        if (m.norad==norad && (norad!=7530 || (m.uplink_hz<200e6)==mode_a))
            return m;
    throw std::runtime_error("missing mode");
}
Position position(double range,double elevation) {
    // Altitude zero invokes the model's nominal spacecraft altitude.
    return {0,0,0,0,elevation,range,0};
}
double dbw(double w) {return 10*std::log10(w);}
double watts(double dbw_value) {return std::pow(10.,dbw_value/10);}
void row(const Mode& mode,std::string_view label,const Position& up,
         const Position& down,double eirp,RelayModel model={},
         double requested_output=0,bool historical_envelope=false) {
    auto t=transponder(mode);
    if(historical_envelope)t.shared_watts=t.historical_pep_watts;
    const auto b=relay_budget(mode,up,down,{eirp,t},0,
                              NoiseEnvironment::typical,{},model);
    if (requested_output>0 && std::abs(b.demand_eirp_dbw-dbw(requested_output))>1e-8)
        throw std::runtime_error("linear inverse did not match forward demand");
    std::cout<<mode.name<<','<<label<<','<<up.range_km<<','<<up.elevation_deg
             <<','<<down.range_km<<','<<down.elevation_deg<<','<<watts(eirp)
             <<','<<model.gain_delta_db<<','<<model.noise_delta_db
             <<','<<model.output_fraction<<','
             <<(model.background ? *model.background : 0.)<<','
             <<requested_output<<','<<b.spacecraft_input_dbm<<','
             <<b.linear_gain_db<<','<<b.demand_eirp_dbw<<','<<b.available_eirp_watts<<','
             <<b.noise_eirp_watts<<','<<b.other_eirp_watts<<','
             <<watts(b.carrier_eirp_dbw)<<','<<b.compression_db<<','
             <<b.uplink_cn0_db_hz<<','<<b.downlink_cn0_db_hz<<','
             <<b.cn0_db_hz-10*std::log10(2500.)<<','<<b.noise.spacecraft_system_kelvin<<','
             <<t.receive_dbi<<','<<t.receive_dbi-dbw(b.noise.spacecraft_system_kelvin)<<'\n';
    const double total=watts(b.carrier_eirp_dbw)+b.noise_eirp_watts+b.other_eirp_watts;
    if(total>b.available_eirp_watts*(1+1.e-10)||
       (b.compression_db>0&&std::abs(total-b.available_eirp_watts)>1.e-8)||
       b.cn0_db_hz>std::min(b.uplink_cn0_db_hz,b.downlink_cn0_db_hz))
        throw std::runtime_error("power or reciprocal-noise bound violated");
    if (!std::isfinite(b.cn0_db_hz)) throw std::runtime_error("invalid relay budget");
}
void run(const Case& c) {
    const auto& m=find_mode(c.norad);
    const auto t=transponder(m);
    const auto remote=position(c.remote_range,c.remote_elevation);
    const auto cedar=position(c.cedar_range,c.cedar_elevation);
    // Invert only the linear small-signal equation at the specified EIRP.
    // The forward calculation separately applies shared compression.
    const auto reference=relay_budget(m,remote,cedar,{dbw(4),t});
    for (double delta:{-10.,0.,7.,10.,13.}) {
        RelayModel model{};
        model.gain_delta_db=delta;
        const double input_dbw=dbw(c.observed_eirp_w)-t.gain_db()-delta;
        const double required_eirp=input_dbw-t.receive_dbi+reference.uplink_loss_db;
        row(m,"remote_conditional_inverse",remote,cedar,required_eirp,model,c.observed_eirp_w);
        row(m,"remote_4W_EIRP",remote,cedar,dbw(4),model);
        row(m,"cedar_4W_EIRP_to_remote",cedar,remote,dbw(4),model);
    }
    for (double noise:{3.,10.}) {
        RelayModel model{};model.noise_delta_db=noise;
        row(m,"remote_4W_noise",remote,cedar,dbw(4),model);
    }
    for (double background:{.5,.9}) {
        RelayModel model{};model.background=background;
        row(m,"remote_4W_background",remote,cedar,dbw(4),model);
    }
    RelayModel reduced{};reduced.output_fraction=.25;
    row(m,"remote_4W_reduced_power",remote,cedar,dbw(4),reduced);
    // Also exercise the shared limiter with a stronger gain hypothesis.
    RelayModel loaded{};loaded.gain_delta_db=13;loaded.background=.99;
    row(m,"remote_4W_high_gain_busy",remote,cedar,dbw(4),loaded);
    loaded.background=0;loaded.output_fraction=.05;
    row(m,"remote_4W_high_gain_reduced",remote,cedar,dbw(4),loaded);
    const double controlled=uplink_watts(m,cedar,4,0);
    if (controlled>0) row(m,"cedar_IC7100_controlled",cedar,remote,dbw(controlled));
    std::cerr<<m.name<<" Cedar Park 4W requested, 0 dBi, IC-7100 modeled "
             <<controlled<<" W after limits and quantization\n";
}
void ao7(bool a) {
    const auto& m=find_mode(7530,a);
    const auto t=transponder(m);
    const auto p=position(3218.688,30);
    // Historical test: 90/50 W EIRP and 3 dB polarization mismatch.
    // 30 degrees is chosen to remove the model's extra low-elevation loss;
    // the source does not establish a unique elevation for the test.
    row(m,"historical_90_or_50W_peak_envelope",p,p,dbw(a?90.:50.),{},a?1.:3.,true);
    row(m,"historical_drive_sustained",p,p,dbw(a?90.:50.),{},a?1.:3.);
    for(double w:{.05,1.,4.})row(m,"mode_comparison",Position{0,0,1450,0,60,1700,0},
                                Position{0,0,1450,0,60,1700,0},dbw(w));
    if(a) {
        const Position example{0,0,1450,0,60,1700,0};
        row(m,"reduced_gain",example,example,0.,{-14});
        row(m,"reduced_gain_and_sensitivity",example,example,0.,{-14,14});
    }
    std::cerr<<m.name<<" historical-profile gain "<<t.gain_db()<<" dB\n";
}
}
int main() {
    std::cout<<std::fixed<<std::setprecision(6)
      <<"mode,scenario,up_km,up_el_deg,down_km,down_el_deg,ground_eirp_w,"
        "gain_delta_db,noise_delta_db,output_fraction,background_fraction,"
        "target_sat_eirp_w,spacecraft_input_dbm,linear_gain_db,demand_sat_eirp_dbw,"
        "available_eirp_w,noise_eirp_w,other_eirp_w,actual_sat_eirp_w,compression_db,up_cn0_db_hz,down_cn0_db_hz,snr2500_db,"
        "sat_tsys_K,sat_rx_dbi,sat_gt_db_per_K\n";
    for (const auto& c:cases) run(c);
    ao7(true);ao7(false);
    // Equal-range sensitivity comparison, independent of service and
    // scheduling. This is not a simulated satellite pass.
    for(const auto& m:catalog()) {
        if(m.receive_only())continue;
        const auto p=position(m.norad==43700?38000.:1700.,30.);
        for(double gain:{-10.,0.,10.}) {
            RelayModel test{};
            test.gain_delta_db=gain;
            row(m,"one_watt_comparison",p,p,0.,test);
        }
    }
}
