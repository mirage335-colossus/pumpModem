#pragma once

#include "datapump/fast/channel_assumptions.hpp"

#include <numbers>

namespace datapump::fast::detail {

// Use the exercised crystal and radio phase settings as an engineering
// applicability limit. Wiener phase itself has unbounded support.
inline bool within_exercised_phase_envelope(const ChannelAssumptions& assumptions) {
    constexpr double reference_base=.5*std::numbers::pi/180.;
    constexpr double reference_rf=.05*std::numbers::pi/180.;
    constexpr long double reference_variance=(
        static_cast<long double>(reference_base)*reference_base+
        static_cast<long double>(reference_rf)*reference_rf)/(1.L-100.L*.5e-6L);
    const long double base=assumptions.baseband_phase_rad_sqrt_s;
    const long double radio=assumptions.shift_hz>0.&&!assumptions.shared_reference?
        assumptions.shift_phase_rad_sqrt_s:0.;
    const long double margin=assumptions.margin;
    const auto variance=margin*margin*(base*base+radio*radio)/
        (1.L-static_cast<long double>(assumptions.baseband_ppm)*.5e-6L);
    return variance<=reference_variance;
}

} // namespace datapump::fast::detail
