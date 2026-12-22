#pragma once
#include "../matrix/satellite_map.hpp"
#include "world_map.hpp"
#include "datapump/satellite/storage.hpp"
#include <cstdint>

namespace datapump::gui::legacy_ui {

// A Legacy pass is constrained by elevation. The Matrix modem's power,
// data-rate and destination budget does not apply to voice or CW.
double visibility_radius(double altitude_km,double minimum_deg);

class SatelliteMap {
public:
    struct Location {
        std::size_t index;
        satellite::Position position;
        bool compatible;
    };
    void update(double utc,satellite::Site site,double minimum_deg,std::span<const Location>,
                const std::map<int,satellite::Orbit>&,const std::map<int,satellite::Adjustment>&,
                std::optional<std::size_t> selected);
    void invalidate() {fresh_=false;}
    bool fresh(std::uint64_t revision) const {return fresh_&&revision==revision_;}
    std::uint64_t revision() const {return revision_;}
    bool reports(std::span<const MapPoint>,std::uint64_t revision);
    std::optional<std::size_t> target(unsigned x,unsigned y,unsigned w,unsigned h) const;
    BitmapSource bitmap() const;
    std::string caption() const;
private:
    std::vector<matrix_ui::MapSatellite> pins_;
    std::vector<std::size_t> indices_;
    std::vector<satellite::Site> reports_;
    std::optional<satellite::Site> site_;
    std::optional<std::size_t> selected_;
    std::uint64_t revision_=0,report_revision_=0;
    double minimum_deg_=0,utc_=0;
    bool fresh_=false;
};
}
