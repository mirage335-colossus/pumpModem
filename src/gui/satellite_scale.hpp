#pragma once
#include "bitmap.hpp"
#include "datapump/satellite/catalog.hpp"
#include <optional>
#include <string>
#include <utility>

namespace datapump::gui {
// Nominal spacecraft-frame RF centres, before Doppler, calibration, audio
// offsets or conversion to an IF. An unpaired reference has no uplink.
// A receive point can be tuned but never implies a reciprocal uplink.
enum class ScaleMark { tuning, ft, matrix, beacon, auxiliary, fm, receive };
// A click recalls the paired preset. Dragging or scrolling adjusts the
// downlink, the uplink, or both on a single downlink coordinate axis.
enum class ScalePath { paired, downlink, uplink, together, reset };
struct ScalePoint {
    double downlink_hz = 0, uplink_hz = 0;
    ScaleMark mark = ScaleMark::tuning;
    bool relative=false; // A wheel step within a passband keeps the current receive reference.
    ScalePath path=ScalePath::paired;
};
// All edges are nominal downlink Hz. The carrier can move by ±radius
// within this one tuning. DATA positions extend to either side of it.
struct MatrixScaleSearch {
    double center_hz,radius_hz,low_hz,high_hz;
    bool forecast;
    bool operator==(const MatrixScaleSearch&) const=default;
};
struct ScaleWindows {
    std::optional<double> ft_dial_hz{};
    // Active IF carrier search or FT survey in nominal downlink Hz.
    // The interval includes prediction allowance but excludes live Doppler.
    // With an FT dial show its signed offset, otherwise use generic IF labels.
    std::optional<std::pair<double,double>> ft_search_hz{};
    std::optional<MatrixScaleSearch> matrix{};
    // Use the bounded satellite IF envelope even while acquiring, retuning
    // or waiting for a new receiver window. The needle cannot move the axis.
    bool wide_if=false;
    bool fast_search=false;
    // Actual nominal uplink RF. Zero means this station has no uplink.
    // If omitted, draw the nominal paired frequency for a standalone preview.
    std::optional<double> uplink_hz{};
    bool operator==(const ScaleWindows&) const=default;
};
// Map the nominal uplink back onto the common downlink axis. Zero means
// there is no linear uplink to plot or move on this axis.
double satellite_uplink_coordinate(const satellite::Mode&,double uplink_hz);
// Move an existing linear-transponder pair by one common downlink-axis
// displacement. Reject moves that cannot keep both RF legs in the usable
// strip and transponder bandwidth.
std::optional<double> satellite_scale_together_uplink(const satellite::Mode&,double current_downlink_hz,
                                                      double current_uplink_hz,double next_downlink_hz);
ScalePath satellite_scale_path(unsigned y,unsigned height);
std::optional<ScalePoint> satellite_scale_pick(const satellite::Mode&, unsigned x, unsigned width,
                                               ScaleWindows windows={});
// Only a pointer pick recalls a named preset. Exact entries and wheel
// steps remain ordinary tuning even when they land on a marker.
std::optional<ScalePoint> satellite_scale_at(const satellite::Mode&, double downlink_hz,
                                             ScaleWindows windows={});
std::optional<ScalePoint> satellite_scale_step(const satellite::Mode&, double downlink_hz, int steps,
                                               unsigned width=512, ScaleWindows windows={});
std::string satellite_scale_hover(const satellite::Mode&, unsigned x, unsigned width, bool compact=false,
                                  ScaleWindows windows={},double tuned_downlink_hz=0);
// Zero denotes no current tuning. The optional USB dial follows the active
// FT search in nominal downlink coordinates. Otherwise preview the preset.
// Fixed digipeater channels. Mark the Doppler shift without offering
// passband gestures that would move a packet off the relay frequency.
BitmapSource fixed_channel_scale(std::string name,ScalePoint nominal,std::optional<ScalePoint> predicted);
BitmapSource satellite_scale(const satellite::Mode&, double downlink_hz, ScaleWindows windows={});
}
