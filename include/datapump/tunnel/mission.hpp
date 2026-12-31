#pragma once

#include "datapump/satellite/beacon_track.hpp"
#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/orbital_files.hpp"
#include "datapump/satellite/prediction_review.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::satellite { class ObservationExchange; }

namespace datapump::tunnel {

using Site = satellite::Site;
using Position = satellite::Position;
using Pass = satellite::Pass;
using Elements = satellite::Elements;

// Describes the signal on air. A USB-D downlink detector does not
// imply that the relay accepts direct RF FSK or an SSB uplink.
enum class RelayFormat { ax25_afsk1200_fm, gmsk9600_ccsds };

// An RF plan is not a statement that a spacecraft is currently activated.
// This independent catalog never adds entries to Matrix or Legacy.
struct Relay {
    std::string_view id, name;
    int norad;
    double uplink_hz, downlink_hz;
    std::string_view digipeater_path;
    double symbol_rate_hz;
    RelayFormat format;
    bool rate_division_supported;
    bool activation_required;
    std::string_view advisory;
};
std::span<const Relay> relays();
const Relay* relay(std::string_view id);
// These are waveform eligibility checks; the operator must separately verify
// the currently active mode and schedule of any selected spacecraft.
bool available(const Relay&, unsigned divider);
std::string_view unavailable_reason(const Relay&, unsigned divider);
double effective_symbol_rate(const Relay&, unsigned divider);

// Illustrative one-sided FM packet capture, shared by planner and simulated spacecraft.
inline constexpr double packet_capture_hz=1500.;
// Maximum local phase search on the FM packet channel, in either direction.
inline constexpr double packet_phase_limit_s=180.;

struct Tuning {
    double uplink_hz = 0, downlink_hz = 0;
    double uplink_offset_hz = 0, downlink_offset_hz = 0;
};
// Positive range rate means receding: raise TX and lower RX. Frequencies
// refer to the FM RF center, not a USB audio subcarrier or virtual dial.
Tuning doppler_tuning(const Relay&, double range_rate_km_s);

struct Forecast {
    std::optional<Position> look;
    std::optional<Pass> current, next;
    // Every pass returned in the requested forecast horizon, in time order.
    std::vector<Pass> passes;
    std::optional<Tuning> tuning;
    double element_age_days = 0;
    // Acquisition sensitivity only. No extension of the TX lifetime.
    double receive_search_hz = 0;
    bool historical_guard = false, receive_hint = false;
    bool corrected = false, observed = false;
    // Checked model expiry, or the catalog's 50 km reference for acquisition
    // and historical comparison. Neither is a message authorization.
    double valid_until_utc = 0;
    double probe_until_utc = 0;
    // Local maintenance diagnostics. No eligibility for message transmission.
    unsigned renewal_credit = 0, training_passes = 0;
    bool packet_arc_ready = false;
};
struct MapPosition {
    std::string_view relay_id;
    int norad;
    Position position;
};

// Passive measurements contain only numeric RF/geometry data. They neither
// contain received packet fields nor cause the mission layer to decode them.
struct AcquisitionTarget {
    std::string_view id, name;
    int norad;
    double frequency_hz;
    bool direct_reference;
    std::string_view advisory;
};
std::span<const AcquisitionTarget> acquisition_targets();

struct Acquisition {
    AcquisitionTarget target;
    Position look;
    double predicted_hz;
    bool outside_pass_center; // This target is below center_exclusion_deg; data-window ownership is external.
};
struct Observation {
    std::string_view target_id;
    double utc = 0, received_rf_hz = 0;
    std::optional<double> physical_audio_hz, peak_db;
};
struct MaintenanceResult {
    satellite::BeaconTrack::Motion motion = satellite::BeaconTrack::Motion::provisional;
    bool fit_attempted = false, validated = false;
    std::optional<double> receive_bias_hz;
};

// The union of a sphere at the nominal position and, when phase_s
// is positive, a time-shifted orbital arc with its own residual bounds.
// This planning scenario never changes the orbit or its verification age.
struct PredictionEnvelope {
    double sphere_km;
    double phase_s=0, residual_km=0, residual_km_s=0;
    double displacement_km() const { return std::max(sphere_km,7.5*phase_s); }
    // A raw single-publication estimate for display and acquisition.
    // Only Mission checks for validated, contradicted or changing sources.
    static PredictionEnvelope publication(const satellite::Orbit&,double age_seconds);
};

class Mission {
public:
    Mission();
    ~Mission();
    Mission(Mission&&) noexcept;
    Mission& operator=(Mission&&) noexcept;
    Mission(const Mission&) = delete;
    Mission& operator=(const Mission&) = delete;

    void station(Site);
    Site station() const;
    void radius_miles(unsigned);
    unsigned radius_miles() const;
    void exchange(std::shared_ptr<satellite::ObservationExchange>);
    // A receiver identity change retires every locally learned observation.
    // Zero leaves calibration ineligible. No device address is stored.
    void receiver(std::uint64_t tag);
    std::uint64_t receiver() const;
    const std::map<int, Elements>& elements() const;
    std::optional<satellite::Orbit> orbit(int norad) const;
    // Complete numeric input is validated before any state changes. Unknown
    // objects are ignored. Only newer publications replace existing elements.
    int import_elements(std::string_view text);
    // Read timestamped updater events from the configured local directory. Missing
    // directories are harmless. Paths must be local; no network is performed.
    int reload(const std::filesystem::path& directory,
               double as_of_utc = std::numeric_limits<double>::quiet_NaN(), bool force = true);
    // One checked trajectory per spacecraft, shared by aliases. Raw orbit()
    // remains the immutable publication used to bind independent measurements.
    std::optional<satellite::Orbit> tracking_orbit(int norad, double utc) const;
    // Expired, once-checked seeds and short-lived local curvature are for
    // listening only. Never use this orbit for a map, a plan or a TX dial.
    std::optional<satellite::Orbit> search_orbit(int norad, double utc) const;
    double search_bias(std::string_view target_id, double utc) const;
    // Frozen intercept belongs to exactly one RF source. It can move a
    // receive dial, never a TX center or a different downlink on this orbit.
    double receive_bias(std::string_view target_id, double utc) const;
    // Historical maintenance metric and narrow-acquisition prior only.
    bool reference_current(int norad, double from_utc, double through_utc) const;
    // Scenario for one uninterrupted tracking source. No value on a
    // contradiction, model handoff, unsupported interval or missing orbit.
    // Callers still have to check both RF legs and visibility throughout.
    std::optional<PredictionEnvelope> prediction_envelope(int norad,double from_utc,double through_utc) const;
    std::optional<double> displacement_km(int norad, double from_utc, double through_utc) const;
    // Per-edge scheduling reserve for a page, evaluated on the active trajectory.
    double page_guard_seconds(int norad, double through_utc) const;
    // A short maintenance status packet can tolerate more catalog drift.
    // Never used to schedule a Tunnel message or revive a rejected fit.
    bool probe_prediction_valid(int norad,double from_utc,double through_utc) const;
    Mission snapshot() const;
    // Poll on the serial receiver owner. Drain on shutdown, never in a capture callback.
    bool poll_learning();
    void finish_learning();
    const std::vector<std::string>& warnings() const;
    // Sanitized numeric measurements are bound to exact parent GP, receiver
    // and station. Restoration replays screening and validation; it never
    // trusts a serialized adjustment or renews an observation timestamp. Future
    // measurements are discarded using as_of_utc (system UTC by default).
    void save_learning(const std::filesystem::path& file) const;
    std::filesystem::path save_learning(const std::filesystem::path& directory, double utc) const;
    std::size_t load_learning(const std::filesystem::path& file,
        double as_of_utc = std::numeric_limits<double>::quiet_NaN());
    std::size_t load_learning_directory(const std::filesystem::path& directory,
        double as_of_utc = std::numeric_limits<double>::quiet_NaN());
    bool learning_changed() const;
    // Stopped live receiver only. The manager supplies the accepted catalog
    // after committing any imports. This path never publishes catalog edits.
    satellite::PredictionReview prediction_review(double utc, const satellite::Predictions* accepted=nullptr) const;
    bool save_predictions(const std::filesystem::path& directory, double utc,
                          const satellite::Predictions& accepted);
    // Export only this catalog's numeric elements, without observations,
    // station data or a locally corrected trajectory.
    satellite::OrbitalFiles export_elements() const;

    Forecast forecast(std::string_view relay_id, double utc,
                      double minimum_elevation_deg = 5,
                      double horizon_seconds = satellite::pass_forecast_seconds) const;
    std::vector<MapPosition> map_positions(double utc) const;
    // Extra direct references and relay carriers can be visited away from
    // culmination. Regenerated packet carriers require independent later passes.
    std::vector<Acquisition> acquisition(double utc, double minimum_elevation_deg = 5,
                                         double center_exclusion_deg = 60) const;
    MaintenanceResult observe(const Observation&);
    std::optional<satellite::Adjustment> correction(int norad, double utc) const;
    std::size_t observation_count(std::string_view target_id) const;
    // Most recent motion-qualified sample across this spacecraft's
    // independent RF references, including screened local history.
    std::optional<double> last_observation(int norad) const;
    // On a UTC discontinuity discard training and partial renewal checks.
    // Already validated models retain their original expiry.
    void reset_observation_clock();
    // A brief loss of the RX time reference isolates training in memory.
    // A new observation or a scope change permanently drops that history.
    void suspend_observation_clock();
    bool finish_observation_gap(bool continuous);
private:
    bool publish_models(const std::filesystem::path&, double utc, bool include_phase) const;
    std::filesystem::path save_samples(const std::filesystem::path&, double utc) const;
    bool ambiguous(const AcquisitionTarget&, double utc, double rf) const;
    std::size_t restore(const std::filesystem::path&, double as_of_utc, bool incremental);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::tunnel
