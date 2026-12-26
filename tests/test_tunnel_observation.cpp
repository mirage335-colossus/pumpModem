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

    explicit Fixture(bool nominal = false) {
        mission.station({40., -78., 0.});
        mission.receiver(873);
        const auto elements = satellite::Orbit::from_mean_elements(44909, epoch,
            82.5, 27., .0217, 339., 19., 12.797).tle(44909);
        require(mission.import_elements(elements.line1 + "\n" + elements.line2 + "\n") == 1,
                "synthetic numeric elements rejected");
        for(double utc = epoch; utc < epoch + 2 * 86400.; utc += 20.) {
            observer.reset();
            const auto dial = observer.dial(mission, utc);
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
            const double tuning_bias = *dial + 1500. - found->predicted_hz;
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
                             double seconds = 1.) const {
        std::vector<float> result(static_cast<std::size_t>(seconds * rate));
        constexpr int chunk = rate / 10;
        for(std::size_t at = 0; at < result.size(); at += chunk) {
            const auto count = std::min<std::size_t>(chunk, result.size() - at);
            const double low = moving ? rf(utc + double(at) / rate) - dial_hz : 1500.;
            const double high = moving ? rf(utc + double(at + count) / rate) - dial_hz : low;
            require(low >= 300. && high >= 300. && low <= 2700. && high <= 2700.,
                    "test tone left physical USB passband");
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
} // namespace

int main() try {
    moving_and_stationary();
    boundaries();
} catch(const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
