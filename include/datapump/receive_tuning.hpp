#pragma once

#include <cstdint>
#include <functional>
#include <optional>

namespace datapump::audio {

// A receive-only adjustment to the center of the existing UTC search.
// Never used as permission to change the host clock or launch a message.
inline constexpr int max_capture_correction_ms=6000;

// Coarse carrier interval relative to the digitally tracked RF centre,
// in Hz. The first mixer already accounts for any IF dial displacement.
// The fine search and individual waveform positions are still independent.
struct IfBand {
    double low=-1000, high=1000, prior=0, half_span=1000;
    bool intermittent=false; // Keep the coarse LO through the relay's off interval.
};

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
    // Acknowledged receiver-only USB IF. The physical dial is RF, so
    // offset_hz is relative to the 12 kHz IF rather than the AF carrier.
    bool satellite_if=false;
    IfBand if_band{};
    // An LSB virtual dial needs the conjugate of the RF-oriented IF.
    bool if_lsb=false;
    // Last possible arrival from the currently assigned one-pass sender,
    // including orbit uncertainty and propagation/filter tails. Only Matrix
    // scheduled reception uses this boundary. It is unrelated to dial expiry.
    std::optional<double> satellite_pass_end_utc{};
};
// No callback means ordinary capture. A configured callback returning no
// segment means that the corresponding audio cannot be assigned to a dial.
using ReceiveTuning=std::function<std::optional<TuningSegment>(double first_utc)>;

}
