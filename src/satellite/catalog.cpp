#include "datapump/satellite/catalog.hpp"

#include <array>

namespace datapump::satellite {
namespace {
// The reference is the satellite's RF frame, not a transceiver dial frequency.
// See _ref/satellite/Astra-6.3/compiled-catalog.md for provenance and limits.
constexpr std::array<Mode, 11> modes{{
    {44909, "RS-44 V/u", 145965000, 435640000, 60000, true, 435605000,
     "Rotation can cause deep fades. Check the 435.605 MHz CW beacon and verify the return offset."},
    {43803, "JO-97 U/v", 435110000, 145865000, 20000, true, 0,
     "The relay has worked without telemetry. Recheck tuning after a restart. The historical 145.840 MHz BPSK channel is an optional check.", false,false,145840000},
    {43700, "QO-100 NB", 2400250000.0, 10489750000.0, 500000, false, 10489500000.0,
     "Attended GEO only. Monitor your return in full duplex, stay below the beacon and reduce power immediately on LEILA.",
     false,false,0,OrbitClass::geo},
    {7530, "AO-7 A", 145900000, 29450000, 100000, false, 29502000,
     "Sunlight required. Verify mode A after eclipses or 24 h switching. Reduce drive if the signal chirps."},
    {7530, "AO-7 B", 432150000, 145950000, 50000, true, 145977500,
     "Sunlight required. Verify mode B after eclipses or 24 h switching. Use low drive and watch for chirp."},
    {39444, "AO-73 U/v", 435140000, 145960000, 20000, true, 145935000,
     "Telemetry can run alone. Cold uplink may shift up to +15 kHz. Check TX trim and observe the 5 W into 7 dBi guidance."},
    {24278, "FO-29 V/u", 145950000, 435850000, 100000, true, 435795000,
     "Check activation and supply status. FO-29 can shut down even in sunlight. SSB/CW only under published guidance."},
    {44881, "TO-108 U/v", 435280000, 145925000, 20000, true, 145910000,
     "Reported ~2 s on, 5 s off. Check the actual cycle. Neither 145.910 nor 145.890 MHz carrier proves relay operation.", false, false, 145890000},
    {62391, "LASARsat CW", 0, 436925000, 0, false, 436925000,
     "Receive only · OK0LSR CW beacon and telemetry. No known linear transponder.", true},
    {27607, "SO-50 FM", 0, 436795000, 0, false, 0,
     "Receive only · timed FM repeater. Check 436.795 MHz and try +5 kHz RX if the signal steps up.", false, true},
    {25544, "ISS FM", 0, 437800000, 0, false, 0,
     "Receive only · ARISS FM repeater. Modes and availability change with station operations.", false, true}
}};
} // namespace

std::span<const Mode> catalog() { return modes; }

} // namespace datapump::satellite
