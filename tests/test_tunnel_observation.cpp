#include "../src/gui/tunnel/observation.hpp"
#include "datapump/tunnel/mission.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace {
using datapump::gui::tunnel_ui::Observation;
using namespace datapump;
constexpr int rate = 48000;
constexpr double epoch = 1820000000.;
constexpr double light = 299792.458;

void require(bool ok, const char* message) {
    if(!ok)throw std::runtime_error(message);
}

struct Fixture {
    tunnel::Mission mission;
    Observation observer;
    tunnel::AcquisitionTarget target{};
    double start = 0, dial_hz = 0, bias = 0;

    explicit Fixture(bool nominal = false, int requested_norad = 0,bool wide=false,bool inverted=false) {
        observer.wide_if(wide,inverted);
        const int orbit_norad = requested_norad ? requested_norad : 44909;
        mission.station({40., -78., 0.});
        mission.receiver(873);
        const auto numeric = satellite::Orbit::from_observed_elements(orbit_norad, epoch,
            {82.5, 27., .0217, 339., 19., 12.797}, 0.).tle(orbit_norad);
        require(mission.import_elements(numeric.line1 + "\n" + numeric.line2 + "\n") == 1,
                "synthetic numeric elements rejected");
        for(double utc = epoch; utc < epoch + 2 * 86400.; utc += 20.) {
            observer.reset();
            const auto dial = observer.dial(mission, utc, requested_norad);
            if(!dial)continue;
            const auto candidates = mission.acquisition(utc);
            const auto found = std::ranges::find_if(candidates, [&](const auto& a) {
                return a.target.id == observer.target_id();
            });
            require(found != candidates.end() && found->target.direct_reference && found->outside_pass_center,
                    "observer chose an ineligible reference");
            const auto orbit = mission.orbit(found->target.norad);
            if(!orbit)continue;
            const auto after = orbit->at(utc + 23., mission.station());
            if(!after || after->elevation_deg < 6. || after->elevation_deg > 58.)continue;
            const double excursion = found->target.frequency_hz *
                std::abs(found->look.range_rate_km_s - after->range_rate_km_s) / light;
            if(excursion < 80. || excursion > 500.)continue;
            const double tuning_bias = *dial + (wide?0.:1500.) - found->predicted_hz;
            if(nominal && std::abs(tuning_bias) > 1.)continue;
            target = found->target;
            start = utc;
            dial_hz = *dial;
            bias = tuning_bias;
            return;
        }
        throw std::runtime_error("no bounded moving reference geometry");
    }

    double rf(double utc) const {
        const auto orbit = mission.orbit(target.norad);
        const auto position = orbit ? orbit->at(utc, mission.station()) : std::nullopt;
        require(position.has_value(), "test reference has no geometry");
        return target.frequency_hz * (1. - position->range_rate_km_s / light) + bias;
    }

    std::vector<float> audio(double utc, bool moving, double& phase, unsigned& seed,
                             double seconds = 1.,bool raw_if=false,bool inverted=false) const {
        std::vector<float> result(static_cast<std::size_t>(seconds * rate));
        constexpr int chunk = rate / 10;
        for(std::size_t at = 0; at < result.size(); at += chunk) {
            const auto count = std::min<std::size_t>(chunk, result.size() - at);
            const double direction=inverted?-1.:1.;
            const double low=raw_if?12000.+direction*(moving?rf(utc+double(at)/rate)-dial_hz:0.):
                moving?rf(utc+double(at)/rate)-dial_hz:1500.;
            const double high=raw_if?12000.+direction*(moving?rf(utc+double(at+count)/rate)-dial_hz:0.):
                moving?rf(utc+double(at+count)/rate)-dial_hz:low;
            require(raw_if?(low>=9500.&&high>=9500.&&low<=14500.&&high<=14500.):
                    (low>=300.&&high>=300.&&low<=2700.&&high<=2700.),
                    "test tone left the physical passband");
            for(std::size_t j = 0; j < count; ++j) {
                seed = 1664525U * seed + 1013904223U;
                result[at + j] = float(.1 * std::sin(phase) + .004 * (double(seed) / 4294967296. - .5));
                phase = std::remainder(phase + 2 * std::numbers::pi *
                    (low + (high - low) * (j + .5) / count) / rate, 2 * std::numbers::pi);
            }
        }
        return result;
    }

    std::size_t count() const { return mission.observation_count(target.id); }
};

void moving_and_stationary() {
    for(bool moving : {false, true}) {
        Fixture fixture;
        double phase = 0.;
        unsigned seed = 902;
        for(int second = 0; second < 23; ++second) {
            const auto pcm = fixture.audio(fixture.start + second, moving, phase, seed);
            fixture.observer.consume(fixture.mission, fixture.start + second, pcm);
            // GUI polling must not shift a stable physical observation dial.
            if(second < 20)require(fixture.observer.dial(fixture.mission, fixture.start + second) == fixture.dial_hz,
                                   "physical dial moved during a reference visit");
        }
        if(!moving) {
            require(fixture.count() == 0, "stationary audio trained an orbital fit");
            continue;
        }
        require(fixture.count() > 0, "native moving-tone detector did not submit numeric measurements");
        require(!fixture.mission.correction(fixture.target.norad, fixture.start + 23.),
                "one short visit promoted an orbit correction");
        const auto count = fixture.count();
        const auto replay = fixture.audio(fixture.start + 10., true, phase, seed);
        fixture.observer.consume(fixture.mission, fixture.start + 10., replay);
        require(fixture.count() == count, "replayed capture added observations");
        require(!fixture.observer.target_id().empty() &&
                fixture.observer.status().find("Passive direct reference") != std::string::npos,
                "active reference status is missing");
    }
}

void wide_if_direct_references() {
    for(const bool inverted:{false,true}) {
        Fixture moving(false,0,true,inverted);
        require(moving.observer.using_if(),"direct reference ignored selected IF input");
        double phase=0.;unsigned seed=902;
        for(int second=0;second<23;++second)
            moving.observer.consume(moving.mission,moving.start+second,
                moving.audio(moving.start+second,true,phase,seed,1.,true,inverted));
        require(moving.count()>0,"wide IF did not recover moving direct beacon measurements");

        Fixture stationary(false,0,true,inverted);
        double fixed_phase=0.;unsigned fixed_seed=51;
        for(int second=0;second<23;++second)
            stationary.observer.consume(stationary.mission,stationary.start+second,
                stationary.audio(stationary.start+second,false,fixed_phase,fixed_seed,1.,true,inverted));
        require(stationary.count()==0,"stationary IF spur entered direct-beacon orbit fit");
    }
}

void boundaries() {
    {
        Fixture fixture(true);
        // A carrier can move with the predicted Doppler while still falling
        // outside the direct reference's catalog frequency allowance. Motion
        // alone must not admit that unidentified line to orbital recovery.
        fixture.bias += 650.;
        double phase = 0.;
        unsigned seed = 902;
        for(int second = 0; second < 23; ++second) {
            const auto pcm = fixture.audio(fixture.start + second, true, phase, seed);
            fixture.observer.consume(fixture.mission, fixture.start + second, pcm);
        }
        require(fixture.count() == 0, "moving off-reference carrier trained an orbital fit");
    }
    {
        tunnel::Mission mission;
        Observation observer;
        require(!observer.dial(mission, epoch), "unidentified receiver acquired a reference");
        mission.receiver(873);
        require(!observer.dial(mission, std::numeric_limits<double>::quiet_NaN()), "NaN time acquired a reference");
    }
    {
        Fixture fixture;
        double phase = 0.;
        unsigned seed = 73;
        // Every short capture is separated by a real gap. No FFT peak track
        // may bridge them to create the required sustained moving evidence.
        for(int second = 0; second < 20; ++second) {
            const auto pcm = fixture.audio(fixture.start + second, true, phase, seed, .25);
            fixture.observer.consume(fixture.mission, fixture.start + second, pcm, true);
        }
        require(fixture.count() == 0, "discontinuous short captures trained an orbit");
        std::vector<float> invalid(rate, .1f);
        invalid[rate / 2] = std::numeric_limits<float>::quiet_NaN();
        fixture.observer.consume(fixture.mission, fixture.start + 20., invalid);
        std::vector<float> oversized(5 * rate + 1, .1f);
        fixture.observer.consume(fixture.mission, fixture.start + 20., oversized);
        require(fixture.count() == 0, "invalid or oversized audio changed learning");
    }
    for(bool change_site : {false, true}) {
        Fixture fixture;
        double phase = 0.;
        unsigned seed = 73;
        const auto pcm = fixture.audio(fixture.start, true, phase, seed);
        if(change_site)fixture.mission.station({41., -78., 0.});
        else fixture.mission.receiver(874);
        fixture.observer.consume(fixture.mission, fixture.start, pcm);
        require(fixture.count() == 0 && fixture.observer.target_id().empty(),
                "context change reused a physical capture");
    }
    {
        Fixture fixture;
        double phase = 0.;
        unsigned seed = 73;
        const auto pcm = fixture.audio(fixture.start, true, phase, seed);
        const auto replacement = satellite::Orbit::from_mean_elements(fixture.target.norad,
            epoch + 86400., 82.5, 28., .0217, 339., 19., 12.797).tle(fixture.target.norad);
        require(fixture.mission.import_elements(replacement.line1 + "\n" + replacement.line2 + "\n") == 1,
                "replacement elements rejected");
        fixture.observer.consume(fixture.mission, fixture.start, pcm);
        require(fixture.count() == 0 && fixture.observer.target_id().empty(),
                "publication change reused a physical capture");
        fixture.observer.reset();
        require(fixture.observer.target_id().empty(), "reset retained an active reference");
    }
}

void preferred_target_and_pause_rotation() {
    Fixture fixture;
    fixture.observer.reset();
    require(!fixture.observer.dial(fixture.mission, fixture.start, -1),
            "an impossible preferred spacecraft fell back to another reference");
    const auto selected = fixture.observer.dial(fixture.mission, fixture.start, fixture.target.norad);
    require(selected && fixture.observer.target_id() == fixture.target.id,
            "preferred spacecraft did not constrain the visit");
    fixture.observer.pause();
    require(fixture.observer.target_id().empty(), "pause retained a physical visit");

    // Find an instant when two independent references are simultaneously
    // eligible. After a protected interval, the unvisited reference should
    // receive the next dwell instead of restarting the just-paused one.
    tunnel::Mission mission;
    mission.station({40., -78., 0.});
    mission.receiver(874);
    Observation observer;
    bool rotated = false;
    for (double utc = epoch; utc < epoch + 2 * 86400. && !rotated; utc += 60.) {
        std::vector<const tunnel::Acquisition*> options;
        const auto all = mission.acquisition(utc);
        for (const auto& a : all)
            if ((a.target.direct_reference || a.target.id == "iss-vhf" || a.target.id == "iss-uhf" ||
                 a.target.id == "sonate-2") && a.outside_pass_center)
                options.push_back(&a);
        if (options.size() < 2) continue;
        const auto first = observer.dial(mission, utc);
        if (!first) continue;
        const std::string previous(observer.target_id());
        observer.pause();
        const auto second = observer.dial(mission, utc);
        rotated = second && !observer.target_id().empty() && observer.target_id() != previous;
    }
    require(rotated, "passive dwell rotation starved a concurrently visible reference");
}

void packet_reference_visit() {
  for(const bool wide:{false,true}) {
    tunnel::Mission mission;
    mission.station({40., -78., 0.});
    mission.receiver(875);
    Observation observer;
    observer.wide_if(wide);
    bool found = false;
    for (double utc = epoch; utc < epoch + 2 * 86400. && !found; utc += 60.) {
        const auto candidates = mission.acquisition(utc);
        const auto it = std::ranges::find_if(candidates, [](const auto& a) {
            return a.target.norad == 25544 &&
                (a.target.id == "iss-vhf" || a.target.id == "iss-uhf") && a.outside_pass_center;
        });
        if (it == candidates.end()) continue;
        const auto dial = observer.dial(mission, utc, 25544);
        if (!dial) continue;
        const auto active = std::ranges::find_if(candidates, [&](const auto& a) {
            return a.target.id == observer.target_id();
        });
        require(active != candidates.end() && !active->target.direct_reference,
                "packet-only ISS visit was treated as a CW reference");
        require(wide?std::abs(*dial-active->predicted_hz)<=1.1:
                     std::abs(*dial+550.-active->predicted_hz)<=1.1,
                "packet visit did not place the predicted FM center in the selected receive path");
        require(observer.using_if()==wide,"packet visit did not report the selected receive mode");
        require(observer.status().find("Passive packet carrier") != std::string::npos,
                "packet visit status did not identify receive-centering evidence");
        std::vector<float> quiet(rate, 0.f);
        observer.consume(mission, utc, quiet, true);
        require(mission.observation_count(observer.target_id()) == 0,
                "quiet packet audio became a carrier observation");
        found = true;
    }
    require(found, "no ISS packet-carrier visit could be scheduled outside the protected center");
  }
}

void iss_supplemental_fm_visits() {
    for(const bool wide:{false,true}) {
      tunnel::Mission mission;
      mission.station({40., -78., 0.});
      mission.receiver(876);
      Observation observer;
      observer.wide_if(wide);
      bool found = false;
      for (double utc = epoch; utc < epoch + 2 * 86400. && !found; utc += 60.) {
        const auto candidates = mission.acquisition(utc);
        const auto voice = std::ranges::find_if(candidates, [](const auto& a) {
            return a.target.id == "iss-voice" && a.outside_pass_center;
        });
        const auto sstv = std::ranges::find_if(candidates, [](const auto& a) {
            return a.target.id == "iss-sstv" && a.outside_pass_center;
        });
        if (voice == candidates.end() && sstv == candidates.end()) continue;
        auto dial = observer.dial(mission, utc, 25544, "iss-uhf");
        if (!dial || observer.target_id() != "iss-vhf") continue;
        observer.pause();
        dial = observer.dial(mission, utc, 25544, "iss-vhf");
        if (!dial || observer.target_id() != "iss-uhf") continue;
        observer.pause();
        dial = observer.dial(mission, utc, 25544, "iss-uhf");
        if (!dial || (observer.target_id() != "iss-voice" && observer.target_id() != "iss-sstv")) continue;
        const auto active = std::ranges::find_if(candidates, [&](const auto& a) {
            return a.target.id == observer.target_id();
        });
        require(active != candidates.end() && !active->target.direct_reference,
                "ISS FM supplement was treated as a direct reference");
        require(wide?std::abs(*dial-active->predicted_hz)<=1.1:
                     std::abs(*dial+1500.-active->predicted_hz)<=1.1,
                "ISS supplemental FM center was placed incorrectly for the selected receive path");
        require(observer.using_if()==wide,"supplemental FM mode did not report the selected IF");
        require(observer.status().find("Passive FM center") != std::string::npos,
                "ISS supplemental visit status does not describe an FM center");
        std::vector<float> quiet(rate, 0.f);
        observer.consume(mission, utc, quiet, true);
        require(mission.observation_count(observer.target_id()) == 0,
                "quiet supplemental FM audio became a center observation");
        found = true;
      }
      require(found, "ISS supplemental FM visit was not offered when its RF geometry was eligible");
    }
}
} // namespace

int main() try {
    moving_and_stationary();
    boundaries();
    preferred_target_and_pause_rotation();
    packet_reference_visit();
    iss_supplemental_fm_visits();
    wide_if_direct_references();
} catch(const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
