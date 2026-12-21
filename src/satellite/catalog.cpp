#include "datapump/satellite/catalog.hpp"

#include <array>

namespace datapump::satellite {
namespace {
// The reference is the satellite's RF frame, not a transceiver dial frequency.
// See _ref/satellite/Astra-6.3/compiled-catalog.md for provenance and limits.
constexpr std::array<Mode, 11> modes{{
    {44909, "RS-44 V/u", 145965000, 435640000, 60000, true, 435605000,
     "Regular service; rotation can cause deep fades."},
    {43803, "JO-97 U/v", 435110000, 145865000, 20000, true, 0,
     "Telemetry reported unavailable; a missing beacon does not establish relay loss."},
    {43700, "QO-100 NB", 2400250000.0, 10489750000.0, 500000, false, 10489500000.0,
     "Attended GEO only. Monitor your downlink in full duplex, stay below beacon level and follow the AMSAT-DL band plan.",
     false,false,0,OrbitClass::geo},
    {7530, "AO-7 A", 145900000, 29450000, 100000, false, 29502000,
     "Sunlight dependent; mode A only. Check local operating privileges."},
    {7530, "AO-7 B", 432150000, 145950000, 50000, true, 145977500,
     "Sunlight dependent; mode B only. Check local operating privileges."},
    {39444, "AO-73 U/v", 435140000, 145960000, 20000, true, 145935000,
     "Conditional operation; telemetry may be present while the relay is off. Uplink can drift with temperature."},
    {24278, "FO-29 V/u", 145950000, 435850000, 100000, true, 435795000,
     "Commanded and power dependent. AMSAT reports Japanese licensing permits SSB/CW only; digital emissions are not authorized."},
    {44881, "TO-108 U/v", 435280000, 145925000, 20000, true, 145910000,
     "Intermittent, about 2 s on, 5 s off. Check both 145.910 and 145.890 MHz carriers.", false, false, 145890000},
    {62391, "LASARsat CW", 0, 436925000, 0, false, 436925000,
     "Receive only · OK0LSR CW beacon and telemetry. No known linear transponder.", true},
    {27607, "SO-50 FM", 0, 436795000, 0, false, 0,
     "Receive only · timed FM repeater. Silence can mean an idle or expired timer.", false, true},
    {25544, "ISS FM", 0, 437800000, 0, false, 0,
     "Receive only · ARISS FM repeater. Modes and availability change with station operations.", false, true}
}};
} // namespace

std::span<const Mode> catalog() { return modes; }

} // namespace datapump::satellite
