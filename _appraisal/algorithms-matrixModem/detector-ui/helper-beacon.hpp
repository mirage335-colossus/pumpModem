#pragma once

#include "noise-cover.hpp"
#include "radio-power.hpp"

#include <cstddef>

namespace matrix_detector_mockup {

inline constexpr double helper_mockup_high_pilot_hz = 2800.;

// Render the canonical two pilots and auxiliary timecode into the Matrix
// complex capture, centered on its DATA frequency grid. The caller supplies
// the DATA geometry with room for all three carriers. The mean of |IQ|^2
// over the output burst is the configured Helper power in mW.
bool make_helper_beacon(std::size_t sample_count, double helper_mw, std::vector<IqSample>& output,
                        std::string* error = nullptr);

struct RadioLayout {
    RadioCoverBand cover_band{wide_radio_cover_band};
    bool helper_placement_ok{true};
};

// Use the widest guarded Matrix grid at the requested Helper-to-FSK ratio.
// An unresolved geometry stays visible in the linear simulation.
RadioLayout radio_layout(const RadioPowerSettings& settings);

} // namespace matrix_detector_mockup
