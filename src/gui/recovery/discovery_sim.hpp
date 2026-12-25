#pragma once

#include "datapump/satellite/orbit.hpp"
#include <memory>
#include <vector>

namespace datapump::gui::recovery_ui {

// Deterministic, receive-only stress input for catalog-independent recovery.
// The receiver sees only PCM, capture UTC and dial. Hidden trajectory,
// frequency, sites and schedules stay inside this generator.
class DiscoverySim {
public:
    DiscoverySim(satellite::Site receiver_site,double scan_center_hz);
    ~DiscoverySim();
    DiscoverySim(DiscoverySim&&) noexcept;
    DiscoverySim& operator=(DiscoverySim&&) noexcept;
    DiscoverySim(const DiscoverySim&)=delete;
    DiscoverySim& operator=(const DiscoverySim&)=delete;
    double start_utc() const;
    // Replay only the synthetic observation windows. Quiet gaps are
    // omitted from this exercise, not counted as search coverage.
    std::optional<double> next_visit(double utc) const;
    std::vector<float> visit(double utc,double usb_dial_hz) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
