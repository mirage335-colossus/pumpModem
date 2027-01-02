#include "datapump/tunnel/mission.hpp"
#include "datapump/satellite/catalog.hpp"
#include "satellite/packet_history.hpp"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace datapump::satellite {
std::map<int, Elements> builtin_elements() {
    return {{59112, {
        "1 59112U 24043Q   26358.42278226  .00075032  00000-0  39163-3 0  9990",
        "2 59112  97.5588 163.3959 0003779 214.4474 145.6549 15.80665507157695"
    }}};
}
}

namespace {
constexpr double light_km_s = 299792.458;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Scratch {
    std::filesystem::path path;
    Scratch() : path(std::filesystem::temp_directory_path() /
        ("datapump-tunnel-sonate-packets-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()))) {
        if (!std::filesystem::create_directory(path))
            throw std::runtime_error("Cannot create SONATE packet scratch directory");
    }
    ~Scratch() { std::error_code ec; std::filesystem::remove_all(path, ec); }
};

datapump::satellite::Site overhead_site(const datapump::satellite::Orbit& orbit, double utc) {
    const auto p = orbit.at(utc, {});
    check(p.has_value(), "No SONATE position for packet fixture");
    return {p->latitude_deg, p->longitude_deg, 0.};
}

double packet_rf(const datapump::satellite::Orbit& truth,
                 datapump::satellite::Site site, double utc, double bias) {
    const auto p = truth.at(utc, site);
    check(p && p->elevation_deg > 10., "SONATE packet fixture left the visible pass");
    return 145825000. * (1. - p->range_rate_km_s / light_km_s) + bias;
}

void sparse_without_iss(const std::filesystem::path& folder) {
    using namespace datapump;
    using namespace datapump::tunnel;
    Mission mission;
    check(!mission.elements().contains(25544), "ISS unexpectedly present in SONATE-only fixture");
    const auto parent = *mission.orbit(59112);
    const double first = parent.epoch_utc() + 60.;
    const auto site = overhead_site(parent, first + 120.);
    mission.station(site);
    mission.receiver(821);

    for (int burst = 0; burst < 3; ++burst) {
        const double utc = first + burst * 120.;
        const double rf = packet_rf(parent, site, utc, 35.);
        const double dial = rf - (burst == 0 ? 1200. : burst == 1 ? 1500. : 1800.);
        const auto result = mission.observe({"sonate-2", utc, rf, rf - dial, -12.});
        if (burst < 2) {
            check(result.motion != satellite::BeaconTrack::Motion::moving &&
                  mission.observation_count("sonate-2") == 0 && !mission.last_observation(59112),
                  "Two sparse bursts were promoted before packet motion was confirmed");
        } else {
            check(result.motion == satellite::BeaconTrack::Motion::moving &&
                  mission.observation_count("sonate-2") == 3 &&
                  mission.last_observation(59112) == utc,
                  "Three sparse SONATE bursts did not retain the complete moving arc");
        }
    }

    const auto file = folder / "sonate-sparse.tunnelobs";
    mission.save_learning(file);
    Mission restored;
    check(restored.elements().size() == 1 && !restored.elements().contains(25544),
          "ISS appeared while preparing the SONATE replay");
    restored.station(site);
    restored.receiver(821);
    const double as_of = first + 300.;
    check(restored.load_learning(file, as_of) == 3 &&
          restored.observation_count("sonate-2") == 3 &&
          restored.last_observation(59112) == first + 240.,
          "Saved sparse SONATE arc lost its early motion-confirmed bursts");
}

void competing_tracks() {
    using namespace datapump::satellite;
    // Coincident subpoints, different orbital heights. The predictions
    // cross in frequency near culmination but diverge on both shoulders.
    constexpr double peak=1798626370.;
    const auto target=Orbit::from_mean_elements(59112,peak,97.,120.,.0004,20.,30.,15.8);
    const auto other=Orbit::from_mean_elements(25544,peak,97.,120.,.0004,20.,30.,14.3);
    const auto site=overhead_site(target,peak);
    const auto center=packet_rf(target,site,peak,0.);
    check(std::abs(center-packet_rf(other,site,peak,0.))<24.&&
          !packet_overlap(target,{},other,{},site,peak,center),
          "A brief predicted frequency crossing blocked distinct Doppler tracks");
    const auto later=peak+45.;
    const auto rival_rf=packet_rf(other,site,later,0.);
    check(std::abs(packet_rf(target,site,later,0.)-rival_rf)>500.&&
          packet_overlap(target,{},other,{},site,later,rival_rf),
          "A stale search could take a carrier clearly explained by a different orbit");
}

void displaced_track() {
    using namespace datapump::satellite;
    constexpr double hz=145825000.;
    const auto orbit=Orbit(builtin_elements().at(59112));
    const double peak=orbit.epoch_utc()+86400.;
    const auto site=overhead_site(orbit,peak);
    const ObservedOrbit checked{orbit,peak-3600.,hz,35.,86400.,2.};
    // The same shape can belong to an unrelated oscillator. Require
    // both the curvature and the original intercept after shifting.
    std::deque<PacketHistory::Hit> hits;
    for(int i=0;i<5;++i) {
        const double utc=peak-60.+15.*i;
        const auto shifted=adjusted_position(orbit,utc,site,{3.,0.,peak}).value();
        const double rf=hz*(1.-shifted.range_rate_km_s/light_km_s)+35.;
        hits.push_back({utc,rf,rf-packet_rf(orbit,site,utc,0.),1200.+i*100.});
    }
    check(PacketHistory::moving_arc(hits,orbit,site,hz,&checked),
          "A phase-displaced packet sequence could not enter recovery");
    for(auto& h:hits) { h.rf+=100.; h.residual+=100.; }
    check(!PacketHistory::moving_arc(hits,orbit,site,hz,&checked),
          "Phase search accepted the wrong calibrated intercept");
    const double gap=.4*orbit.period_seconds();
    std::vector<PacketHistory::Point> samples{{peak-20.,hz},{peak+30.,hz},
        {peak+2.*gap,hz},{peak+2.*gap+120.,hz}};
    check(!PacketHistory::fresh_holdouts(samples,peak,gap),
          "The existing verification pass counted again as a fresh check");
    samples.emplace_back(peak+4.*gap,hz);
    check(PacketHistory::fresh_holdouts(samples,peak,gap),
          "Two independent later passes could not reach the fitter");
}

void displaced_replay(const std::filesystem::path& folder,bool horizon) {
    using namespace datapump;
    constexpr double hz=145825000.;
    tunnel::Mission live;
    const auto orbit=*live.orbit(59112);
    const double peak=orbit.epoch_utc()+30.*86400.;
    const auto site=overhead_site(orbit,peak);
    live.station(site);
    live.receiver(822);
    double first=peak-60.;
    if(horizon) {
        first=peak;
        while(first<peak+600.&&orbit.at(first,site)->elevation_deg>=0.)first+=1.;
    }
    for(int i=0;i<5;++i) {
        const double utc=first+15.*i;
        const satellite::Adjustment shift{horizon?-155.:3.,0.,peak};
        const auto p=satellite::adjusted_position(orbit,utc,site,shift);
        check(p&&p->elevation_deg>0.&&((orbit.at(utc,site)->elevation_deg<0.)==horizon),
              "Missing shifted pass for horizon or curvature test");
        const double rf=hz*(1.-p->range_rate_km_s/light_km_s);
        const auto result=live.observe({"sonate-2",utc,rf,1200.+100.*i,-12.});
        check(!result.validated&&!result.receive_bias_hz,
              "A displaced pass changed a checked prediction or receiver trim");
    }
    check(live.observation_count("sonate-2")==5,
          horizon?"A visible aged pass beyond nominal set was lost":"Curved five-burst sequence was lost");
    const auto file=folder/(horizon?"late.tunnelobs":"curved.tunnelobs");
    live.save_learning(file);
    tunnel::Mission restored;
    restored.station(site);
    restored.receiver(822);
    check(restored.load_learning(file,first+61.)==5&&restored.observation_count("sonate-2")==5&&
          !restored.reference_current(59112,first+61.,first+90.)&&
          restored.receive_bias("sonate-2",first+61.)==0.,
          "Replayed recovery arc lost evidence or authorized an operating prediction");
}

void reject_different_fresh_carrier() {
    using namespace datapump;
    using namespace datapump::tunnel;
    Mission mission;
    const auto parent = *mission.orbit(59112);
    const double first = parent.epoch_utc() + 60.;
    const auto site = overhead_site(parent, first + 120.);
    mission.station(site);
    mission.receiver(822);
    for (int burst = 0; burst < 3; ++burst) {
        const double utc = first + (burst == 2 ? 220. : burst * 120.);
        const double rf = packet_rf(parent, site, utc, 1200.);
        const double dial = rf - (burst == 0 ? 1200. : burst == 1 ? 1500. : 1800.);
        const auto result = mission.observe({"sonate-2", utc, rf, rf - dial, -12.});
        check(result.motion != satellite::BeaconTrack::Motion::moving &&
              mission.observation_count("sonate-2") == 0 && !mission.last_observation(59112),
              "A carrier outside the fresh SONATE range became orbit evidence");
    }
}
}

int main() {
    try {
        Scratch scratch;
        sparse_without_iss(scratch.path);
        reject_different_fresh_carrier();
        competing_tracks();
        displaced_track();
        displaced_replay(scratch.path,true);
        displaced_replay(scratch.path,false);
        std::cout << "SONATE sparse packet attribution passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
