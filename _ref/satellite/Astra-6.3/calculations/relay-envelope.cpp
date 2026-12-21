// Conditional comparisons of linear relay gain and shared power.
// Compile from the repository root with C++20 and src/satellite/catalog.cpp.
// This calls the production budget. No RF measurements are inferred here.
//
// Both legs use the same artificial range and elevation, 1 W ground EIRP,
// 0 dBi ground RX, nominal spacecraft altitude, Typical ground noise and
// reference spacecraft health. GEO lacks a ground dish/converter in this
// example. Powers are beam EIRP, including the spacecraft TX antenna gain.
// Each idle basis sets gain using the nominal system temperature and full
// transponder bandwidth, before applying any scenario changes. The profile
// basis retains the catalog gain. The idle levels are sensitivity scenarios,
// except that -12 dB is motivated by one historical QO-100 NB observation.
//
// The loaded case requests 90% of reference output from other users with
// 25% available. The hot case adds 6 dB to effective spacecraft noise
// temperature at unchanged gain. The solo ceiling assumes sufficient gain
// and zero other users, with the selected available output and input noise.
// It is an upper bound in the shared linear scaling model, not a prediction
// of achievable gain, present power, AGC dynamics or a usable radio setting.
#include "datapump/satellite/noise.hpp"
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

using namespace datapump::satellite;

namespace {
struct Basis {
    RelayGainBasis value;
    const char* name;
    double idle_fraction;
};
constexpr std::array bases{
    Basis{RelayGainBasis::profile,"profile",0},
    Basis{RelayGainBasis::idle_minus20,"idle_minus20",.01},
    Basis{RelayGainBasis::idle_minus12,"idle_minus12",.06309573444801933},
    Basis{RelayGainBasis::noise_limit,"noise_limit",1}
};
struct Scenario {
    const char* name;
    double output_fraction,background,noise_delta_db;
};
constexpr std::array scenarios{
    Scenario{"quiet",1,0,0},
    Scenario{"loaded",.25,.9,0},
    Scenario{"hot_receiver",1,0,6}
};
double watts(double dbw) {return std::pow(10.,dbw/10);}
void require(bool ok,const char* what) {
    if(!ok)throw std::runtime_error(what);
}
void run(const Mode& mode) {
    const double range=mode.norad==43700?38000.:1700.;
    const Position path{0,0,0,0,30,range,0};
    const auto payload=transponder(mode);
    const double total=payload.shared_eirp_watts();
    std::array<double,bases.size()> gains{},nominal_noise{};
    for(const auto& scenario:scenarios) {
        double ceiling=-1,ceiling_cn0=0;
        std::size_t index=0;
        for(const auto& basis:bases) {
            RelayModel model{};
            model.gain_basis=basis.value;
            model.output_fraction=scenario.output_fraction;
            model.background=scenario.background;
            model.noise_delta_db=scenario.noise_delta_db;
            const auto budget=relay_budget(mode,path,path,{0,payload},0,
                                           NoiseEnvironment::typical,{},model);
            require(std::isfinite(budget.cn0_db_hz),"invalid budget");
            require(budget.solo_ceiling_eirp_watts>0&&
                    std::isfinite(budget.solo_ceiling_cn0_db_hz),"invalid ceiling");
            if(ceiling<0) {
                ceiling=budget.solo_ceiling_eirp_watts;
                ceiling_cn0=budget.solo_ceiling_cn0_db_hz;
            }
            require(std::abs(ceiling-budget.solo_ceiling_eirp_watts)<1.e-9*total&&
                    std::abs(ceiling_cn0-budget.solo_ceiling_cn0_db_hz)<1.e-9,
                    "solo ceiling depends on gain basis");
            const double wanted=watts(budget.carrier_eirp_dbw);
            const double sum=wanted+budget.noise_eirp_watts+budget.other_eirp_watts;
            require(sum<=budget.available_eirp_watts+1.e-9*total,
                    "shared output exceeded");
            if(budget.compression_db>0)
                require(std::abs(sum-budget.available_eirp_watts)<1.e-9*total,
                        "compressed output did not fill available power");
            require(wanted<=ceiling+1.e-9*total&&budget.cn0_db_hz<=ceiling_cn0+1.e-9&&
                    budget.cn0_db_hz<=budget.uplink_cn0_db_hz+1.e-9,
                    "solo or uplink bound exceeded");
            if(basis.idle_fraction>0&&scenario.noise_delta_db==0)
                require(std::abs(budget.noise_demand_eirp_watts/total-basis.idle_fraction)<1.e-9,
                        "nominal idle noise target not met");
            if(scenario.noise_delta_db==0&&scenario.output_fraction==1) {
                gains[index]=budget.linear_gain_db;
                nominal_noise[index]=budget.noise_demand_eirp_watts;
            }
            if(scenario.noise_delta_db!=0) {
                require(std::abs(budget.linear_gain_db-gains[index])<1.e-9&&
                        std::abs(budget.noise_demand_eirp_watts/
                                 nominal_noise[index]-std::pow(10.,scenario.noise_delta_db/10.))<1.e-8,
                        "changing noise altered gain or failed to scale noise demand");
            }
            std::cout<<mode.name<<','<<basis.name<<','<<scenario.name<<','<<range<<",30,1,"
                     <<scenario.output_fraction<<','<<scenario.background<<','<<scenario.noise_delta_db<<','
                     <<budget.linear_gain_db<<','<<budget.noise.spacecraft_system_kelvin<<','
                     <<total<<','<<budget.available_eirp_watts<<','<<budget.demand_eirp_dbw<<','
                     <<budget.noise_demand_eirp_watts<<','<<wanted<<','<<budget.noise_eirp_watts<<','
                     <<budget.other_eirp_watts<<','<<budget.compression_db<<','<<budget.uplink_cn0_db_hz<<','
                     <<budget.cn0_db_hz-10*std::log10(2500.)<<','<<ceiling<<','
                     <<ceiling_cn0-10*std::log10(2500.)<<'\n';
            ++index;
        }
    }
}

// Reproduce the same pre-fade combined C/N0 as each selected field example.
// Retain the corresponding slot fade, antenna and loss hypotheses implicitly.
// Neither the remote grid center nor the remote drive was measured.
void field_examples() {
    std::cout<<"mode,basis,gain_db,up_km,up_el_deg,down_km,down_el_deg,"
               "target_snr2500_db,matched_ground_eirp_w,matched_sat_eirp_w,"
               "fixed_4w_snr2500_db,fixed_4w_sat_eirp_w,fixed_4w_solo_ceiling_snr2500_db\n";
    for(const auto& mode:catalog()) {
        const bool rs=mode.norad==44909;
        if(!rs&&mode.norad!=43803)continue;
        const Position up{0,0,0,0,rs?34.276:27.092,rs?2025.82:890.847,0};
        const Position down{0,0,0,0,rs?6.2:9.4,rs?3683.:1613.,0};
        const auto payload=transponder(mode);
        const auto evaluate=[&](double dbw,RelayGainBasis basis) {
            RelayModel model{};
            model.gain_basis=basis;
            return relay_budget(mode,up,down,{dbw,payload},0,NoiseEnvironment::typical,{},model);
        };
        const double drive=10*std::log10(4.);
        const auto ref=evaluate(drive,RelayGainBasis::profile);
        const double adjusted=drive+10*std::log10(rs?.520:.006)-ref.demand_eirp_dbw;
        const auto example=evaluate(adjusted,RelayGainBasis::profile);
        require(example.compression_db==0,"reference example no longer linear");
        const double target=example.cn0_db_hz;
        for(const auto& basis:bases) {
            // Solve through the forward limiter and both leg noise densities.
            double lo=-60,hi=30;
            require(evaluate(lo,basis.value).cn0_db_hz<target&&
                    evaluate(hi,basis.value).cn0_db_hz>target,"target outside bracket");
            for(int i=0;i<60;++i) {
                const double mid=(lo+hi)/2;
                if(evaluate(mid,basis.value).cn0_db_hz<target)lo=mid;
                else hi=mid;
            }
            const auto fit=evaluate(hi,basis.value),fixed=evaluate(drive,basis.value);
            require(std::abs(fit.cn0_db_hz-target)<1.e-8,"received-level match failed");
            const double norm=10*std::log10(2500.);
            std::cout<<mode.name<<','<<basis.name<<','<<fit.linear_gain_db<<','
                     <<up.range_km<<','<<up.elevation_deg<<','<<down.range_km<<','<<down.elevation_deg<<','
                     <<target-norm<<','<<watts(hi)<<','<<watts(fit.carrier_eirp_dbw)<<','
                     <<fixed.cn0_db_hz-norm<<','<<watts(fixed.carrier_eirp_dbw)<<','
                     <<fixed.solo_ceiling_cn0_db_hz-norm<<'\n';
        }
    }
}
}
int main(int argc,char** argv) try {
    std::cout<<std::fixed<<std::setprecision(9);
    if(argc==2&&std::string_view(argv[1])=="--field") {
        field_examples();
        return 0;
    }
    require(argc==1,"expected optional --field");
    std::cout
             <<"mode,basis,scenario,range_km,elevation_deg,ground_eirp_w,output_fraction,"
               "background_fraction,noise_delta_db,gain_db,sat_tsys_K,reference_eirp_w,"
               "available_eirp_w,wanted_demand_dbw,noise_demand_eirp_w,wanted_eirp_w,"
               "noise_eirp_w,other_eirp_w,compression_db,up_cn0_db_hz,snr2500_db,"
               "solo_ceiling_eirp_w,solo_ceiling_snr2500_db\n";
    unsigned modes=0;
    for(const auto& mode:catalog()) {
        if(mode.receive_only())continue;
        run(mode);
        ++modes;
    }
    require(modes==8,"unexpected linear mode count");
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
