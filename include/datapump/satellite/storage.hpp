#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/recovery.hpp"
#include "datapump/satellite/relay_tracking.hpp"
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::satellite {

// A calibrated direct-beacon measurement. Its context is the enclosing
// satellite's exact orbit and the snapshot's ground station.
struct BeaconSample {
    double beacon_hz = 0;
    double utc = 0;
    double received_rf_hz = 0;
    // Opaque local receiver configuration tag. Zero means legacy or
    // ineligible for tuning reuse. No device identity is stored.
    std::uint64_t receiver_tag = 0;
    bool operator==(const BeaconSample&) const = default;
};

struct PredictionGuard {
    Elements elements;
    double km_per_day = 0;
    bool operator==(const PredictionGuard&) const = default;
};

struct Predictions {
    // Local receiver fingerprint for all learned evidence, including fits
    // and relay records without individual receiver tags. Zero is unknown.
    std::uint64_t receiver_tag = 0;
    std::map<int, Elements> elements;
    // Session-only guard derived from disagreement between successive
    // published element epochs. It is deliberately excluded from snapshots.
    // A newer valid publication replaces the comparison. Waiting does not
    // make an old pair appear more accurate.
    std::map<int, PredictionGuard> historical_disagreement;
    std::map<int, Adjustment> adjustments;
    // At most 96 samples per object, in strictly increasing UTC order.
    // Clear these and adjustments when the site changes.
    std::map<int, std::vector<BeaconSample>> observations;
    // Key is {NORAD, nominal downlink Hz}. These records are RX-only.
    // The snapshot binds them to its exact orbit, site and radius.
    std::map<std::pair<int, std::int64_t>, std::vector<RelayObservation>> relay_observations;
    std::optional<Site> site;
    // Station position uncertainty in statute miles. The center remains
    // the coordinates in site. Older snapshots default to five miles.
    unsigned radius_miles = 5;
    // Diagnostics from skipped snapshots. These are never saved as orbital data.
    std::vector<std::string> warnings;

    // Bind to a known receiver. A changed receiver invalidates learned data
    // and fits. An unknown receiver leaves the existing binding untouched.
    // Returns true when learned data was removed.
    bool bind_receiver(std::uint64_t tag);

    // On a passive page refresh, keep unsaved observations only for objects
    // whose orbit and saved learning have not changed since the last load.
    void retain_session_learning(const Predictions& session, const Predictions& baseline);

    // Use only with validated elements from the file parser or the shared
    // session. Invalidate evidence only for a changed parent.
    int apply_imports(const std::map<int, Elements>& incoming);

    // Session-only provenance for automatic saves. A receiver reset, an
    // edited station or new samples alone cannot qualify as a validation.
    struct Validation {
        std::optional<Adjustment> fit;
        Site station;
        unsigned radius_miles;
        std::uint64_t receiver_tag;
    };
    std::map<int, Validation> validations;

    // Construct the currently selected element set with its same-session
    // publication-history guard, if one has been observed.
    Orbit tracking_orbit(int norad) const;

    // Only call for a completed fit against this exact site and orbit.
    // A rejected later validation retires a previously accepted trajectory.
    bool finish_validation(int norad, std::optional<Adjustment> result) {
        if (result) adjustments.insert_or_assign(norad, *result);
        else if (!adjustments.erase(norad)) return false;
        if (site) validations[norad] = {result, *site, radius_miles, receiver_tag};
        return true;
    }
};

// User data directory, honoring XDG_DATA_HOME on Unix. No network access.
std::filesystem::path prediction_directory();
// Lexical checks reject URL, UNC and device paths before filesystem access.
// Local mount points may still be backed by remote storage on the host.
bool local_path(const std::filesystem::path& path);
// Display only. Home is replaced at a complete path-component boundary.
std::string display_path(const std::filesystem::path& path, const std::filesystem::path& home);
std::string display_prediction_directory();
// Replay timestamped files in order per satellite, with built-ins as the base.
Predictions load_latest(const std::filesystem::path& dir);
// Independent callers may supply their own numeric object set. Only objects
// in that base participate; the ordinary catalog and default remain unchanged.
Predictions load_latest(const std::filesystem::path& dir, std::map<int, Elements> base);
// Follow the same incremental events as load_latest without resetting a
// running radio, changing its station, or overwriting unsaved orbit edits.
// Force a fresh replay at scheduling boundaries even on coarse filesystems.
class PredictionWatcher {
public:
    // Owners that keep their own fitted state can consume a complete
    // replay when the shared publication set changes, including deletions.
    std::optional<Predictions> read_if_changed(const std::filesystem::path& dir, bool force = false);
    std::vector<int> refresh(const std::filesystem::path& dir, Predictions& current,
                             Predictions& baseline, bool force = false,
                             const std::map<int, Elements>* pending = nullptr);
private:
    using Clock = std::chrono::steady_clock;
    using Stamp = std::pair<std::filesystem::file_time_type, std::uintmax_t>;
    Clock::time_point next_{};
    std::map<std::filesystem::path, Stamp> files_;
    std::filesystem::path directory_;
    std::optional<Site> site_;
    unsigned radius_ = 0;
    std::uint64_t receiver_ = 0;
};
// Publish the full set as a TLE/KVN pair and separate immutable local events.
// Returns the last published path. The receiver binding keeps calibration scoped to
// the correct receiver. Relayed-signal observations remain memory-only, even
// on an explicit save.
// Use save_prediction_changes for interactive edits and passive observations.
// Uses a UTC YYYY-MM-DD-HH_MM name. Throws on
// invalid data or I/O failure. Concurrent saves do not replace existing files.
std::filesystem::path save_predictions(const std::filesystem::path& dir,
                                      const Predictions&, double utc);
// Append only changes since this panel's last load or save. Updates baseline
// on success. An empty path means there were no changes to persist.
std::filesystem::path save_prediction_changes(const std::filesystem::path& dir,
                                              const Predictions& current,
                                              Predictions& baseline, double utc);
// Save completed live validations for unchanged orbits, with their station
// context. Numeric parent copies go under references/ outside event replay.
// Never publish a station edit alone, raw traffic or imported orbits.
std::filesystem::path save_validated_prediction_learning(const std::filesystem::path& dir,
                                                         const Predictions& current,
                                                         Predictions& baseline, double utc);
// Accepts a Gpredict [Satellite] .sat file, plain TLEs or AMSAT GP KVN.
// Only supported orbit IDs (including Tunnel) are replaced. Invalid input
// leaves the object intact.
int import_elements(Predictions&, std::string_view text);
}
