#pragma once

#include "datapump/satellite/orbit.hpp"
#include <memory>
#include <optional>
#include <vector>

namespace datapump::gui::recovery_ui {

enum class Scenario { stable, displaced, intermittent, random, silent, interference,
                      cold, cold_random, cold_moved, cold_fixed,
                      solar, solar_gaps, solar_random };
constexpr bool no_orbit(Scenario s) {
    return s==Scenario::cold||s==Scenario::cold_random||s==Scenario::cold_moved||s==Scenario::cold_fixed||
           s==Scenario::solar||s==Scenario::solar_gaps||s==Scenario::solar_random;
}
constexpr bool solar_scenario(Scenario s) {
    return s==Scenario::solar||s==Scenario::solar_gaps||s==Scenario::solar_random;
}
enum class Antenna { omni, fixed, random };

// One receiver visit. Only pcm, the actual dial and capture time belong in
// the detector. The other fields are synthetic truth for diagnostics/tests.
// The link and tone are sampled at the visit start, before relay gating.
struct SimAudio {
    std::vector<float> pcm;
    double cn0_db_hz=0, gain_dbi=0, signal_seconds=0, tone0_hz=0;
};

// 15 seconds at 8 kHz. Use the same seed across visits to the same scene.
// watts is the simulated remote caller's EIRP, never the local radio setting.
SimAudio simulate(unsigned target, Scenario scenario, Antenna antenna, double watts,
                  double start_utc, double usb_dial_hz, unsigned seed);

// Continuous hidden-orbit truth for blind acquisition experiments. The
// ordinary recovery scheduler gets only visit(). truth() is an offline
// test oracle and must never inform search, tracking, candidate association
// or prediction code.
class ColdChannel {
public:
    ColdChannel(unsigned target,satellite::Site receiver_site,Scenario scenario,
                Antenna antenna,double remote_eirp_w,unsigned seed);
    ColdChannel(unsigned target,satellite::Orbit hidden_orbit,satellite::Site receiver_site,
                Scenario scenario,Antenna antenna,double remote_eirp_w,unsigned seed);
    ~ColdChannel();
    ColdChannel(ColdChannel&&) noexcept;
    ColdChannel& operator=(ColdChannel&&) noexcept;
    ColdChannel(const ColdChannel&)=delete;
    ColdChannel& operator=(const ColdChannel&)=delete;
    // One 15-second radio visit. A quiet, out-of-passband visit may return
    // empty PCM as a fast ideal noise-only capture.
    SimAudio visit(double start_utc,double usb_dial_hz) const;
    // Scoring oracle for a private simulation test; never pass to the modem.
    std::optional<satellite::Position> truth(double utc) const;
    // Hidden spacecraft availability oracle for a private simulation test;
    // never pass to the scheduler, tracker, or modem.
    bool powered(double utc) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
