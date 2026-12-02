#pragma once

#include "datapump/fast/channel_assumptions.hpp"

#include <limits>

namespace datapump::fast::detail {

struct QamSpreadBounds {
    double delay_seconds;
    double doppler_hz;

    double minimum_symbol_rate() const noexcept {return 5.*doppler_hz;}
    double maximum_symbol_rate() const noexcept {
        return delay_seconds>0.?1./(2.*delay_seconds):std::numeric_limits<double>::infinity();
    }
};

inline QamSpreadBounds qam_spread_bounds(const ChannelAssumptions& assumptions) noexcept {
    const auto clock_half=assumptions.baseband_ppm*.5e-6;
    return {assumptions.delay_ms*.001*assumptions.margin*(1.+clock_half),
        assumptions.doppler_hz*assumptions.margin/(1.-clock_half)};
}

} // namespace datapump::fast::detail
