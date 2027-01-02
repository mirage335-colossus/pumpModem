#include "datapump/satellite/catalog.hpp"

#include <array>

namespace datapump::satellite {
namespace {
// The reference is the satellite's RF frame, not a transceiver dial frequency.
// See _ref/satellite/Astra-6.3/compiled-catalog.md for provenance and limits.
constexpr std::array<Mode, 13> modes{{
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
    {27607, "SO-50 FM", 145850000, 436795000, 0, false, 0,
     "Experimental single-user FM voice repeater · 145.850 MHz uplink, 436.795 MHz downlink, 67.0 Hz access. Brief 74.4 Hz arm carrier required for its 10-minute timer. Track status and use minimum uplink power needed.", false, true},
    {25544, "ISS FM", 145990000, 437800000, 0, false, 0,
     "Experimental single-user FM voice repeater · 145.990 MHz uplink, 437.800 MHz downlink, 67.0 Hz access. Check current ARISS mode and activity; avoid packet and voice use windows.", false, true},
    {101101, "SO-131 / UNNE-1B FM", 145925000, 436888000, 0, false, 0,
     "Experimental single-user FM/FSK repeater · 145.925 MHz uplink, 436.888 MHz downlink. No access subtone. FM/FSK Mode 1 requires level activation and periodic reactivation. Confirm active mode; avoid Wednesdays unless the configured schedule confirms FSK-only operation.", false, true},
    {59112, "SONATE-2", 0, 145840000, 0, false, 145840000,
     "Receive only · Sporadic 145.840 MHz CW beacon. Maintenance also checks the 145.825 MHz packet carrier. Use Satellite Tunnel for APRS.", true}
}};
} // namespace

std::span<const Mode> catalog() { return modes; }

} // namespace datapump::satellite
