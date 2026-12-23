#pragma once

#include "datapump/satellite/detector.hpp"
#include "datapump/satellite/beacon_track.hpp"
#include "datapump/satellite/frequency_trim.hpp"
#include "datapump/satellite/recovery.hpp"
#include "datapump/satellite/relay_tracking.hpp"
#include "datapump/satellite/traffic.hpp"
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace datapump::satellite {

// Shared single-radio selection. Callers filter incompatibilities and
// visibility before asking for a window. The scan deliberately ignores AOS.
struct Candidate {
    std::size_t index;
    double elevation, last_use;
};
struct Selection {
    std::optional<std::size_t> index;
    double tile_time=0;
    bool beacon_tile=false;
};
Selection select_window(std::span<const Candidate>,double utc,bool scan,
                        std::optional<std::size_t> active,double since);

// Keep the uncertainty estimate fixed over two FT8 or four FT4 UTC slots.
// Search bands has its own independent 40 second tile schedule.
inline constexpr double listening_dwell_seconds=30;
double listening_anchor(double utc);
// Physical USB receive center for one FT8 or two FT4 slots. No hold when
// site uncertainty or the predicted excursion would consume the edge guard.
std::optional<double> ft_receive_center(const Orbit&,Site,double utc,double rf_hz,
                                        double site_error_hz,Adjustment={});
// Short physical holds for direct CW references. Continue tracking at the
// instantaneous Doppler rate in the audio processor.
inline constexpr double beacon_dwell_seconds=3.;
std::optional<double> beacon_receive_center(const Orbit&,Site,double utc,double rf_hz,
                                            double site_error_hz,Adjustment={});
// A rotating set of overlapping diagnostic windows. The center correction
// stays unchanged. This offset only affects the listening dial.
double listening_offset(double uncertainty_hz,double utc);
bool listening_reference(const Mode&,const Orbit&,Site,double utc,Adjustment={});

// Latch the reference decision until the next slot. A correction may be
// validated by this very dwell and move the predicted time of closest approach.
class ReferenceDwell {
public:
    bool visit(const Mode&,const Orbit&,Site,double utc,Adjustment);
    // Latch one listening window for the whole dwell, even if the operator
    // changes the historical FT search setting partway through a frame.
    double offset(const Mode&,double uncertainty_hz,double utc,bool intensive);
    // A decode within the current window can keep it for one more dwell.
    // Pass only accepted, in-band observations from automatic listening.
    void observe_ft(const Mode&,const Detection&);
private:
    int norad_=0;
    double anchor_=-1;
    bool check_=false;
    int window_norad_=0;
    double window_anchor_=-1,window_rf_=0,offset_=0;
    enum class Window { ineligible, quiet, productive } window_=Window::ineligible;
};

// Synthetic along-track error for both links, independent of fitted corrections.
Adjustment simulated_orbit_error(const Orbit&,double utc,OrbitScenario=OrbitScenario::standard);
// Same physical local endpoint for the survey receiver and the Matrix uplink.
Site simulated_station(Site nominal,unsigned radius_miles);

struct ReferenceProgress {
    std::vector<std::pair<double,double>> samples; // UTC, measured RF Hz
    std::size_t passes=0;
    enum Result { collecting, accepted, retained, rejected } result=collecting;
    // Retain only simulated receiver state between visits. No on-air data.
    BeaconTrack center;
    Adjustment center_parent{};
};

struct SurveySetup {
    Site site;
    unsigned radius_miles=5;
    std::vector<bool> enabled;
    std::optional<std::size_t> target;
    std::string operation;
    std::map<int,Orbit> orbits;
    std::map<int,Adjustment> adjustments;
    // Illustrative age-dependent along-track error on the synthetic path.
    // Disable for comparison with an exact parent orbit.
    bool aging=true;
    // Receive antenna gain toward the spacecraft (dBi).
    double gain_db=0;
    // Resume simulated measurements only within this station/element context.
    std::vector<ReferenceProgress> references;
    std::vector<RelayTracking> relay_tracks;
    NoiseEnvironment noise=NoiseEnvironment::typical;
    SpacecraftScenario scenario=SpacecraftScenario::typical;
    Ft4Callers ft4_callers=Ft4Callers::mixed;
    RelayModel relay_model{};
    FtUplink ft_uplink=FtUplink::mixed;
    OrbitScenario orbit_scenario=OrbitScenario::standard;
    // Optional separate QO-100 NB receive dish gain. Other targets and an
    // unset override use gain_db.
    std::optional<double> qo100_rx_gain_db{};
    bool ft_intensive=false;
    FrequencyTrims trims{};
    // A pinned listener may stay on one spacecraft-frame RF center. The
    // synthesized traffic still uses its normal carriers and propagation.
    std::optional<double> monitor_hz{};
    bool monitor_ft=false; // FT presets use a 1500 Hz audio reference.
};
struct RelayActivity {
    std::uint64_t decoded_ft4=0,decoded_ft8=0;
    std::uint64_t in_band_ft4=0,in_band_ft8=0;
    std::uint64_t below_minus20_db=0;
    // Highest complete in-band FT4 frame average before filtering or
    // interference. Kept separate from the detector's estimate on PCM.
    std::optional<double> peak_ft4_db;
};
// A decoded grid is visible for the 24 hours following its burst midpoint.
// Overlapping sightings form one continuous interval, including when the
// receiver completed several decodes between display updates.
class GridHistory {
public:
    bool empty() const {return spans_.empty();}
    void report(Site site,double utc);
    bool merge(const GridHistory&);
    void discard_before(double utc);
    std::vector<Site> at(double utc) const;
private:
    struct Interval {Site site;double first,last;};
    std::vector<Interval> spans_;
    bool include(Interval);
};
struct SurveyState {
    double utc=0;
    Selection selection;
    double rx_hz=0;
    double listening_offset_hz=0; // actual receive window of the last audio block
    std::optional<double> beacon_center_hz{}; // frozen during the current dwell
    // Simulated downlink-only frequency slope relative to the virtual dial.
    // Excludes uplink, LO drift and modulation. Zero while idle.
    double residual_hz_s=0;
    std::vector<std::optional<Detection>> evidence;
    // Latest decode per reported grid, in time order, up to 64 in 24 h.
    std::vector<Detection> locations;
    GridHistory grids;
    std::vector<SpectrumRow> rows;
    std::uint64_t ft4=0,ft8=0,power=0;
    // Synthetic receiver learning stays separate from the saved predictions.
    std::map<int,Adjustment> adjustments;
    std::vector<ReferenceProgress> references; // per mode, including AO-7 A/B
    std::vector<RelayTracking> relay_tracks; // local listening only, never exported
    // Synthetic scene diagnostics only. Never used for scheduling or DSP.
    bool receiver_visible=false;
    std::uint64_t complete_in_band=0,complete_visible=0;
    std::vector<RelayActivity> activity; // Same catalog order as evidence.
    std::string error;
};

// Independent of wall time, audio devices, serial ports and prediction
// storage. The same deterministic step is used in the application and tests.
class SurveyScene {
public:
    SurveyScene(SurveySetup,double start_utc);
    ~SurveyScene();
    void clear_map_spots();
    void set_ft_intensive(bool enabled);
    void step(); // one eighth of a simulated second
    const SurveyState& state() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// One continuous DSP owner. Only an immutable copy of the observations
// reaches the application. No backlog of raw audio or wall-time catchup.
class SurveySimulation {
public:
    SurveySimulation(SurveySetup,double start_utc);
    ~SurveySimulation();
    void clear_map_spots();
    void set_ft_intensive(bool enabled);
    // A ceiling limits the requested budget to whole 125 ms steps. Supply it
    // before a run-up to a path boundary. Already executed steps cannot rewind.
    SurveyState advance(double wall_seconds,unsigned speed,std::optional<double> until_utc={});
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
