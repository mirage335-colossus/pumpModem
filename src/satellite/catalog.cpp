#include "datapump/satellite/catalog.hpp"

#include <array>

namespace datapump::satellite {
namespace {
// The reference is the satellite's RF frame, not a transceiver dial frequency.
// See _ref/satellite/Astra-6.3/compiled-catalog.md for provenance and limits.
constexpr std::array<Mode, 8> modes{{
    {44909, "RS-44 V/u", 145965000, 435640000, 60000, true, 435605000,
     "Regular service; rotation can cause deep fades."},
    {43803, "JO-97 U/v", 435110000, 145865000, 20000, true, 0,
     "Telemetry reported unavailable; a missing beacon does not establish relay loss."},
    {43700, "QO-100 NB", 2400250000.0, 10489750000.0, 500000, false, 10489500000.0,
     "GEO; external microwave equipment required. Consult the AMSAT-DL segmented band plan and full-duplex rules."},
    {7530, "AO-7 A", 145900000, 29450000, 100000, false, 29502000,
     "Sunlight dependent; mode A only. Check local operating privileges."},
    {7530, "AO-7 B", 432150000, 145950000, 50000, true, 145977500,
     "Sunlight dependent; mode B only. Check local operating privileges."},
    {39444, "AO-73 U/v", 435140000, 145960000, 20000, true, 145935000,
     "Conditional operation; telemetry may be present while the relay is off. Uplink can drift with temperature."},
    {24278, "FO-29 V/u", 145950000, 435850000, 100000, true, 435795000,
     "Commanded and power dependent. AMSAT reports Japanese licensing permits SSB/CW only; digital emissions are not authorized."},
    {44881, "TO-108 U/v", 435280000, 145925000, 20000, true, 145910000,
     "Intermittent and unconfirmed recently; published duty cycle about 2 s on, 5 s off. Verify identity and service."}
}};
} // namespace

std::span<const Mode> catalog() { return modes; }

std::map<int, Elements> builtin_elements() {
    return {
        {44909, {"1 44909U 19096E   26353.60464831  .00000027  00000-0  57408-4 0  9999",
                 "2 44909  82.5204 216.4907 0218439  70.9184 291.5433 12.79750904326062"}},
        {43803, {"1 43803U 18099AX  26353.44386683  .00008001  00000-0  20568-3 0  9999",
                 "2 43803  97.3909  57.4240 0004337 339.9529  20.1545 15.39542131442074"}},
        {43700, {"1 43700U 18090A   26353.79703083  .00000171  00000-0  00000 0 0  9996",
                 "2 43700   0.0134  46.9767 0002432 262.5437  91.6123  1.00272198 29534"}},
        {7530, {"1 07530U 74089B   26353.34242560 -.00000034  00000-0  74619-4 0  9997",
                 "2 07530 101.9847   8.4763 0012411 137.3907 234.6972 12.53701066383721"}},
        {39444, {"1 39444U 13066AE  26353.65983606  .00003183  00000-0  18829-3 0  9998",
                 "2 39444  97.8504 329.5456 0032835 293.3881  66.3896 15.11791388707666"}},
        {24278, {"1 24278U 96046B   26353.81040060 -.00000019  00000-0  18432-4 0  9999",
                 "2 24278  98.5090 177.1710 0349429 334.8061  23.6381 13.53282407498274"}},
        {44881, {"1 44881U 19093C   26353.81284865  .00000372  00000-0  47724-4 0  9998",
                 "2 44881  97.7340  61.3298 0013054 190.0226 170.0732 14.86750498378997"}},
    };
}
} // namespace datapump::satellite
