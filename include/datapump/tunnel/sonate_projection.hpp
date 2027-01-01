#pragma once

#include <optional>
#include <span>
#include <vector>

namespace datapump::tunnel::sonate {

// A 48 ksample/s field projected to 12 ksample/s for the byte detector.
// Projection keeps the first samples' public time origin. A caller must split
// at capture gaps and retain the matching UTC origin itself.
struct Projection {
    std::vector<float> pcm;
    double carrier_hz = 0;
    // Optional independent nominal projection of the very same capture.
    std::vector<float> nominal;
};

// Accept a single continuous, finite 48 ksample/s block of 0.64 to 1.75 s.
// This bounded size covers acquisition uncertainty around one 96-byte reply.
// Fixed translation also serves the independent nominal and alternate
// views. Supply the selected center to use identical geometry on controls.
enum class UsbProjection { fixed, carrier_referenced };
Projection project_usb(std::span<const float> input,bool include_nominal=false,
                       UsbProjection method=UsbProjection::fixed,
                       std::optional<double> center_hz={});

// The real 12 kHz IF passband limits total Doppler plus dial error.
// Its edges can lose a sideband even when the carrier is observable.
inline constexpr double if_half_band_hz=6000.;

// A single already captured field. The measured carrier is an audio
// frequency in the original real 48 kHz stream, including for inverted IF.
// An explicit center reuses that geometry for the corresponding control.
// Both paths preserve the origin of the first input sample.
Projection project_if(std::span<const float> input,bool inverted,double origin,
                      std::optional<double> center_hz={});

} // namespace datapump::tunnel::sonate
