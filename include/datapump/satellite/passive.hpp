#pragma once

#include "datapump/satellite/monitor.hpp"
#include "datapump/satellite/passive_references.hpp"
#include "datapump/satellite/storage.hpp"
#include <map>
#include <memory>
#include <span>

namespace datapump::satellite {
class ObservationExchange;
class BeaconTrack;

enum class SurveySources { all, direct, traffic };

struct PassiveWindow {
    std::size_t index;
    RigPlan plan;
    Position position;
    double slope_hz_s=0,beacon_hz=0;
    CenterProbe probe{};
    PassiveSource source{};
    double reference_hz=0;
    bool blind=false;
};

// One owner for a single, receive-only radio. Observation processing has
// no I/O. The scheduler can separately exchange checked numeric models.
class PassiveSurvey {
public:
    PassiveSurvey();
    ~PassiveSurvey();
    PassiveSurvey(const PassiveSurvey&)=delete;
    PassiveSurvey& operator=(const PassiveSurvey&)=delete;
    void exchange(std::shared_ptr<ObservationExchange>);
    // Select new listening opportunities. Retain checked models and keep
    // this preference across receiver changes and resets.
    void sources(SurveySources);
    // Keep shared phases separate from local validation and disk deltas.
    void phase_result(const Predictions&,int id,std::optional<Adjustment> result);
    void persisted_phases(const Predictions& baseline);
    const std::map<int,Adjustment>& phases(const Predictions&) const;
    void reset();
    void observe(const Reception&,double now);
    // Manual Beacon and scheduled survey observations share this veto.
    bool ambiguous(const Predictions&,const std::map<int,Orbit>& parents,Site,
                   int norad,double reference_hz,double utc,double rf) const;
    // Radio detections and now are in host time. Apply the estimate only
    // to receive geometry and to the copy used for orbit learning.
    std::optional<PassiveWindow> step(Predictions&,const std::map<int,Orbit>&,
        Site,std::span<const std::size_t> allowed,double utc,double minimum_elevation_deg,
        std::uint64_t receiver_tag,double clock_seconds=0.);
    // Disk eligibility is separate from a display-only RX change.
    bool take_changed();
    bool take_receive_change();
    std::pair<Orbit,Adjustment> reception(const Predictions&,const Orbit& parent,double utc) const;
    // Borrow only while on the GUI thread. A direct-beacon acquisition
    // belongs to one paired station and the geometry that measured it.
    const BeaconTrack* receive_beacon(const Predictions&,std::size_t mode,const Orbit& parent,double utc) const;
    std::string status() const;
    std::string export_summary(const Predictions&,double utc) const;
    // Operator-requested numeric pair with a separate local scope record.
    std::filesystem::path export_checked(const std::filesystem::path& root,const Predictions&,double utc) const;
    // Apply only independently checked whole orbits to both directions.
    // A phase estimate from FT traffic is exclusively a receiver aid.
    bool schedule(const std::filesystem::path& root,const Predictions&,
        const std::map<int,Orbit>& parents,std::map<int,Orbit>& operational,
        double utc,bool automatic_save,bool force=false);
    std::optional<Adjustment> receive_fit(int norad,double utc) const;
    std::optional<Orbit> receive_orbit(int norad,double utc) const;
    // Drain a finite fit at replay boundaries without changing its evidence.
    void finish(Predictions&);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::satellite
