#pragma once

#include "sample_coordinate.hpp"

#include <cmath>
#include <cstdint>

namespace datapump::triad::v3::detail {

using channel_model::detail::coordinate_limit;
using channel_model::detail::Whole;
using channel_model::detail::floor_whole;

// std::floor(x)
inline long double floor_coordinate(long double x) {
    if (!(std::abs(x) < coordinate_limit)) return std::floor(x);
    return floor_whole(x).value;
}

// std::ceil(x)
inline long double ceil_coordinate(long double x) {
    if (!(std::abs(x) < coordinate_limit)) return std::ceil(x);
    auto index = static_cast<std::int64_t>(static_cast<double>(x));
    auto value = static_cast<long double>(index);
    if (value < x) value = static_cast<long double>(++index);
    return index ? value : std::copysign(0.L, x);
}

// static_cast<std::int64_t>(x)
inline std::int64_t signed_index(long double x) {
    if (!(std::abs(x) < coordinate_limit)) return static_cast<std::int64_t>(x);
    auto index = static_cast<std::int64_t>(static_cast<double>(x));
    const auto value = static_cast<long double>(index);
    if (x >= 0) { if (value > x) --index; }
    else if (value < x) ++index;
    return index;
}

// std::fmod(x, 1.L), which is exact: x less its integer part, with the sign
// of x also for a zero result. Below the limit that integer part is
// signed_index(x), and the difference is exact.
inline long double unit_remainder(long double x) {
    if (!(std::abs(x) < coordinate_limit)) return std::fmod(x, 1.L);
    return std::copysign(x - static_cast<long double>(signed_index(x)), x);
}

// static_cast<std::uint64_t>(x)
inline std::uint64_t unsigned_index(long double x) {
    if (!(x >= 0 && x < coordinate_limit)) return static_cast<std::uint64_t>(x);
    auto index = static_cast<std::int64_t>(static_cast<double>(x));
    if (static_cast<long double>(index) > x) --index;
    return static_cast<std::uint64_t>(index);
}

} // namespace datapump::triad::v3::detail
