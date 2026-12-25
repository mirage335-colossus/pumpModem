#pragma once
#include "../matrix/satellite_map.hpp"
#include "world_map.hpp"
#include "datapump/satellite/storage.hpp"
#include <cstdint>
#include <string_view>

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
                std::optional<std::size_t> selected,bool propagate=false,bool economy=false);
    // Anonymous recovery predictions use local positive IDs, never catalog
    // indices. They remain selectable and drawable without assigning NORAD IDs.
    void update_unknown(double utc,satellite::Site site,double minimum_deg,
                        const std::map<int,satellite::Orbit>&,
                        std::optional<std::size_t> selected={});
    void invalidate() {fresh_=false;drag_.reset();}
    bool fresh(std::uint64_t revision) const {return fresh_&&revision==revision_;}
    std::uint64_t revision() const {return revision_;}
    bool reports(std::span<const MapPoint>,std::uint64_t revision);
    void projection(bool globe,satellite::Site home,const std::map<int,satellite::Orbit>&,
                    const std::map<int,satellite::Adjustment>&);
    void exaggeration(unsigned factor);
    void rotate(std::string_view direction,satellite::Site home);
    bool drag(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool motion,bool expanded);
    std::optional<std::size_t> target(unsigned x,unsigned y,unsigned w,unsigned h,bool expanded=false);
    std::optional<satellite::Site> location(unsigned x,unsigned y,unsigned w,unsigned h,bool expanded=false) const;
    BitmapSource bitmap(bool expanded=false,unsigned radius_miles=5) const;
    std::string caption() const;
private:
    std::vector<matrix_ui::MapSatellite> pins_;
    std::vector<std::size_t> indices_;
    std::vector<satellite::Site> reports_;
    std::optional<satellite::Site> site_;
    std::optional<std::size_t> selected_;
    matrix_ui::MapView view_;
    bool oriented_=false;
    bool unknown_=false;
    struct Drag {
        unsigned x,y,w,h;
        bool expanded,moved;
        matrix_ui::MapView start;
        double degrees_per_pixel;
        std::optional<std::size_t> target;
    };
    std::optional<Drag> drag_;
    void sample_tracks(const std::map<int,satellite::Orbit>&,const std::map<int,satellite::Adjustment>&);
    std::optional<std::size_t> hit(unsigned x,unsigned y,unsigned w,unsigned h,bool expanded) const;
    std::uint64_t revision_=0,report_revision_=0;
    double minimum_deg_=0,utc_=0,track_utc_=0;
    bool fresh_=false;
};
}
