#pragma once

#include <vector>

namespace datapump::gui::recovery_ui {

enum class Scenario { stable, displaced, intermittent, random, silent, interference };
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

}
