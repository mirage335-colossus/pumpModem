#pragma once

#include <cstdint>
#include <functional>
#include <optional>

namespace datapump::audio {

// Local receive oscillator relative to the agreed audio center, evaluated
// at the first sample's UTC. A positive offset mixes a high signal down.
// The segment ends at the next physical dial step or prediction boundary.
// A generation change is a capture gap, not a phase-continuous retune.
struct TuningSegment {
    double offset_hz;
    double rate_hz_s;
    double until_utc;
    std::uint64_t generation;
    // Add to the host timestamp only for Matrix UTC address acquisition.
    // Physical dial history and oscillator integration always use host time.
    int capture_correction_ms=0;
};
// No callback means ordinary capture. A configured callback returning no
// segment means that the corresponding audio cannot be assigned to a dial.
using ReceiveTuning=std::function<std::optional<TuningSegment>(double first_utc)>;

}
