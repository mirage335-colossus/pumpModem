#pragma once

#include <cmath>

namespace datapump::satellite {
// UNNE-1B. The existing flat 0 dBi planning reference is a hypothesis.
// No measured SO-131 EIRP, turn rate or deployed pattern is assumed known.
inline constexpr double so131_reference_watts=.25;

// AMSAT-EA overview v1.04 pp. 3–4, 11–14 and the ANS-340 report of
// roughly minute-spaced interruptions. Fit the 656-bit ephemeris to
// every third minute. Fill intervening minutes with a 49-byte POWER-sized
// burst. Stress a busy debug schedule with 448-bit time-series packets.
// Sequence, slot phase, preemption and actual packet rate are uncertain.
inline constexpr double so131_telemetry_period(bool stress) {return stress?30.:60.;}
inline double so131_slot_start(double utc,bool stress) {
    const double period=so131_telemetry_period(stress);
    constexpr double phase=15.; // Offset from the separate renewal hypothesis.
    return std::floor((utc-phase)/period)*period+phase;
}
inline double so131_telemetry_duration(double slot,bool stress) {
    const bool ephemeris=slot-std::floor(slot/180.)*180.<60.;
    return (stress?448.:ephemeris?656.:392.)/200.;
}
} // namespace datapump::satellite
