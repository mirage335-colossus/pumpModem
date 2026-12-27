#pragma once

#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace datapump::satellite {

// Operational orbit class is independent of RF bands and local visibility.
enum class OrbitClass { leo, geo };

// Nominal spacecraft-frame frequencies, in Hz. A mode covers a symmetric
// passband centered on each frequency. Positive uplink displacement maps to
// negative downlink displacement when inverting is true. Beacon 0 means no
// primary reference for automatic surveys.
struct Mode {
    int norad;
    std::string_view name;
    double uplink_hz;
    double downlink_hz;
    double bandwidth_hz;
    bool inverting;
    double beacon_hz;
    std::string_view advisory;
    // A receive reference has no linear passband or Matrix uplink.
    // Both corresponding fields are zero. Never plan a return path for it.
    bool beacon_only = false;
    // Narrow SSB monitoring of FM repeater activity. These carriers are
    // neither linear passbands nor stable, known-frequency references.
    bool fm_only = false;
    // Follow beacon alternates with a primary or offers a historical
    // channel on explicit selection. Maintenance visits each separately
    // for local RX only. Neither qualifies as a direct CW reference.
    double auxiliary_beacon_hz = 0;
    OrbitClass orbit_class = OrbitClass::leo;
    constexpr bool geostationary() const {return orbit_class==OrbitClass::geo;}
    constexpr bool receive_only() const {return beacon_only||fm_only;}
    // Matrix has its own experimental single-user FM path. Keep the
    // shared legacy receive_only() contract intact.
    constexpr bool matrix_fm() const {
        return fm_only && uplink_hz>0 && (norad==25544||norad==27607||norad==101101);
    }
    constexpr bool matrix_fm_audio() const {
        return matrix_fm() && (norad==25544||norad==27607);
    }
    constexpr bool matrix_receive_only() const {return beacon_only||(fm_only&&!matrix_fm());}
    constexpr double selected_beacon_hz() const {return beacon_hz>0?beacon_hz:auxiliary_beacon_hz;}
};

// Excludes ground-fed beacons, telemetry and FM voice repeaters.
inline bool direct_carrier(const Mode& m) {
    return m.beacon_hz>0 && (m.beacon_only||m.norad==44909||m.norad==7530||m.norad==24278);
}

struct GeneralPerturbations {
    int norad=0;
    double epoch_utc=0,inclination_deg=0,node_deg=0,eccentricity=0,
           perigee_deg=0,mean_anomaly_deg=0,revs_per_day=0,bstar=0,
           half_ndot=0,sixth_nddot=0;
    bool operator==(const GeneralPerturbations&) const = default;
};

struct Elements {
    std::string line1, line2;
    // Optional full precision SGP4 mean elements from a numeric GP source.
    // The ordinary TLE remains available for interoperable exchange.
    std::optional<GeneralPerturbations> precise{};
    bool operator==(const Elements&) const = default;
};

// Includes conditionally available modes, with caveats in advisory. A catalog
// entry is a frequency plan, not a statement that a transponder is on.
std::span<const Mode> catalog();

// Shared fallback GP records and companion TLEs. A local update may replace
// any one spacecraft. Tunnel-only spacecraft need no linear-mode entry.
std::map<int, Elements> builtin_elements();

} // namespace datapump::satellite
