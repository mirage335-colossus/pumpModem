// Conditional SurveyScene experiment, not an independent orbit measurement.
// Build against the native libraries and tests/satellite_fixture_elements.cpp.
// See the surrounding relay-slope-tracking study for setup and limitations.
/*
From build/dev after building test_satellite_simulation, run
  c++ -std=c++20 -O2 -I../../include \
    ../../_ref/satellite/Astra-6.3/calculations/caller-validation.cpp \
    ../../tests/satellite_fixture_elements.cpp -o /tmp/caller-validation \
    libdatapump_satellite.a libdatapump_legacy.a libdatapump.a \
    libdatapump_background_noise.a third_party/xz/liblzma.a \
    libdatapump_legacy_sqi.a libdatapump_sqisign_i.a \
    /usr/lib/x86_64-linux-gnu/libcrypto.so libdatapump_legacy_ftx.a \
    -lm libdatapump_local_access.a -pthread
Then run /tmp/caller-validation > /tmp/caller-validation.csv
*/
#include "datapump/satellite/simulation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

using namespace datapump::satellite;
namespace {
constexpr double light=299792.458;
constexpr std::array<double,14> starts{
    1800031560.,1800074610.,1800115800.,1800158850.,1800205590.,
    1800243090.,1800289800.,1800332850.,1800379590.,1800417090.,
    1800463830.,1800506880.,1800548070.,1800591090.
};
struct Policy {const char* name;FtUplink value;};
constexpr std::array policies{
    Policy{"mixed",FtUplink::mixed},Policy{"compensated",FtUplink::compensated},
    Policy{"fixed",FtUplink::fixed},Policy{"stepped",FtUplink::stepped}
};
const char* result_name(RelayTracking::Result result) {
    switch(result) {
    case RelayTracking::collecting:return "collecting";
    case RelayTracking::accepted:return "accepted";
    case RelayTracking::retained:return "retained";
    case RelayTracking::rejected:return "rejected";
    }
    return "unknown";
}
double phase_at(const Adjustment& a,double t) {
    return a.shift_seconds+a.rate*(t-a.reference_utc);
}
struct Errors {
    double parent_sq=0,corrected_sq=0,peak=0;
    unsigned n=0;
    void add(double parent,double corrected) {
        parent_sq+=parent*parent;corrected_sq+=corrected*corrected;
        peak=std::max(peak,std::abs(corrected));++n;
    }
};
void run(Policy policy) {
    SurveySetup setup;
    setup.site={30.5129,-97.8187,0};
    setup.radius_miles=5;
    setup.gain_db=0;
    setup.operation="listen";
    setup.scenario=SpacecraftScenario::reference;
    setup.ft_uplink=policy.value;
    for(const auto& [id,e]:builtin_elements())setup.orbits.emplace(id,Orbit(e.line1,e.line2));
    constexpr std::size_t index=1;
    const auto& mode=catalog()[index];
    if(mode.norad!=43803)throw std::runtime_error("JO-97 catalog position changed");
    const auto& orbit=setup.orbits.at(mode.norad);
    const auto actual_site=simulated_station(setup.site,setup.radius_miles);
    setup.enabled.assign(catalog().size(),false);
    setup.enabled[index]=true;setup.target=index;
    for(const double t:starts) {
        // Freeze the correction available before the visit. Later observations
        // can change the scene's dial, but cannot improve this held-out score.
        auto before=setup.relay_tracks.empty()?RelayTracking{}:setup.relay_tracks.at(index);
        before.advance(t);
        const auto fit=before.correction(t);
        Errors errors;
        for(unsigned second=0;second<300;++second) {
            const double at=t+second;
            const auto truth=adjusted_position(orbit,at,actual_site,simulated_orbit_error(orbit,at));
            const auto nominal=orbit.at(at,setup.site);
            const auto active=before.correction(at);
            const auto corrected=active?adjusted_position(orbit,at,setup.site,*active):nominal;
            if(!truth||!nominal||!corrected)throw std::runtime_error("invalid orbit");
            const double scale=listening_center_hz(mode)/light;
            errors.add(scale*(nominal->range_rate_km_s-truth->range_rate_km_s),
                       scale*(corrected->range_rate_km_s-truth->range_rate_km_s));
        }
        setup.relay_tracks.clear();
        setup.relay_tracks.resize(catalog().size());
        setup.relay_tracks[index]=before;
        SurveyScene scene(setup,t);
        for(unsigned step=0;step<2400;++step)scene.step();
        const auto& state=scene.state();
        if(!state.error.empty())throw std::runtime_error(state.error);
        auto after=state.relay_tracks.at(index);
        after.advance(t+3300);
        const auto counts=after.motion_summary();
        const auto next=after.correction(t+3300);
        std::cout<<policy.name<<','<<std::fixed<<std::setprecision(3)<<t<<',';
        if(fit)std::cout<<phase_at(*fit,t);
        std::cout<<','<<std::setprecision(3)<<std::sqrt(errors.parent_sq/errors.n)<<','
                 <<std::sqrt(errors.corrected_sq/errors.n)<<','<<errors.peak<<','
                 <<state.ft4<<','<<state.ft8<<','<<state.complete_in_band<<','
                 <<state.complete_visible<<','<<after.samples()<<','<<after.passes()<<','
                 <<counts.downlink<<','<<counts.fixed_uplink<<','<<counts.ambiguous<<','
                 <<counts.inconsistent<<','<<counts.pending<<','<<result_name(after.result())<<',';
        if(next)std::cout<<phase_at(*next,t+3300);
        std::cout<<'\n';
        setup.relay_tracks[index]=std::move(after);
    }
}
}
int main(int argc,char** argv) try {
    if(argc>2)throw std::runtime_error("usage: caller-validation [mixed|compensated|fixed|stepped]");
    const std::string_view selected=argc==2?argv[1]:"all";
    bool matched=false;
    std::cout<<"policy,start_utc,pre_phase_s,parent_rms_hz,frozen_rms_hz,frozen_peak_hz,"
               "ft4,ft8,complete_in_band,complete_visible,retained_samples,passes,"
               "downlink,fixed_uplink,ambiguous,inconsistent,pending,decision,post_phase_s\n";
    for(const auto policy:policies)if(selected=="all"||selected==policy.name) {
        matched=true;run(policy);
    }
    if(!matched)throw std::runtime_error("unknown policy");
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';return 1;
}
