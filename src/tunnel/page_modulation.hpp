#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <span>

namespace datapump::tunnel::page_modulation {

// Each pair of bytes is one outer symbol. Its two twelve-bit words
// share the high nibble of each byte, leaving four local bits per lane.
// A pair of 4096-entry Walsh transforms and 256 conditional maxima
// identify the best of all 65,536 pairs without a dense search.
inline constexpr unsigned lane_size=4096;
constexpr unsigned word(std::span<const std::uint8_t> bytes,unsigned lane) {
    const auto first=lane&~1u;
    return (bytes[lane]&15u)|(bytes[first]&240u)|((bytes[first+1]&240u)<<4);
}

// Punctured rows, interleaved one sign per lane across the packet.
// The first 44 signs per lane serve 50x, the first 72 serve 100x. The pair
// has minimum sign distance 23/37. Design and equal-energy comparison:
// _ref/algorithms-matrixModem/tunnel-interval-study.cpp, seed 128.
inline constexpr std::array<std::array<unsigned,80>,2> masks{{
    {
        2931,2812,3158,687,158,3949,3921,5,2762,441,363,2871,20,4056,2722,4073,
        3016,3842,590,2355,637,897,2380,2774,378,3935,3979,2740,3175,725,2696,1791,
        66,676,1886,1382,2753,2293,2394,2028,3395,711,285,3081,3147,2606,2427,3441,
        73,2599,467,1926,260,3706,3861,3279,370,3768,3165,2140,220,1617,1613,1055,
        4007,523,1826,709,3028,2792,1929,1334,634,1198,2547,775,2076,1823,794,1950,
    },{
        1070,511,1245,3653,3626,440,3364,2838,2987,649,2919,4092,4003,3186,3489,649,
        2086,973,1176,3911,556,372,321,3022,826,227,2139,3122,1215,3733,1450,2039,
        1025,1599,2249,1811,920,2413,3894,3332,124,795,2437,2414,1122,2382,2373,3762,
        1419,1176,266,2070,723,1068,857,3185,319,1412,397,4071,1682,358,3402,3236,
        2205,2360,55,581,702,987,860,1017,1935,3907,1761,2927,1892,3095,1270,682,
    }
}};
static_assert([]{
    for(const auto& lane:masks)for(auto mask:lane)if(!mask||mask>=lane_size)return false;
    return true;
}());

// Fixed row polarity prevents the zero or repeated word degenerating
// into a constant payload. No random state or recovered seed is needed.
constexpr unsigned polarity(unsigned i) {
    return std::popcount((i+1)*0x9e3779b9u)&1;
}
constexpr unsigned sign(std::span<const std::uint8_t> bytes,unsigned i) {
    return polarity(i)^(std::popcount(word(bytes,i%bytes.size())&masks[i%2][i/bytes.size()])&1);
}

} // namespace datapump::tunnel::page_modulation
