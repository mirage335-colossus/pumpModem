#pragma once

#include "sample_coordinate.hpp"

#include <cmath>
#include <cstdint>

namespace datapump::channel_model::detail {

// Floor and unsigned conversion without changing the x87 rounding mode.
inline long double floor_coordinate(long double x) {
    if (!(std::abs(x) < coordinate_limit)) return std::floor(x);
    return floor_whole(x).value;
}

inline std::uint64_t unsigned_index(long double x) {
    if (!(x >= 0 && x < coordinate_limit)) return static_cast<std::uint64_t>(x);
    auto index = static_cast<std::int64_t>(static_cast<double>(x));
    if (static_cast<long double>(index) > x) --index;
    return static_cast<std::uint64_t>(index);
}

} // namespace datapump::channel_model::detail
