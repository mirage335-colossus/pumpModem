#pragma once
#include "bitmap.hpp"
#include "datapump/satellite/catalog.hpp"
#include <optional>
#include <string>
#include <utility>

namespace datapump::gui {
// Nominal spacecraft-frame RF centres, before Doppler, calibration, audio
// offsets or conversion to an IF. An unpaired reference has no uplink.
enum class ScaleMark { tuning, ft, matrix, beacon, auxiliary, fm };
struct ScalePoint {
    double downlink_hz = 0, uplink_hz = 0;
    ScaleMark mark = ScaleMark::tuning;
    bool relative=false; // A wheel step within a passband keeps the current receive reference.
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
    // Legacy's currently acquired wide IF interval in nominal downlink Hz.
    // The interval already includes the FT search and prediction allowance,
    // but excludes live Doppler, which the scale deliberately does not track.
    std::optional<std::pair<double,double>> ft_search_hz{};
    std::optional<MatrixScaleSearch> matrix{};
    bool operator==(const ScaleWindows&) const=default;
};
std::optional<ScalePoint> satellite_scale_pick(const satellite::Mode&, unsigned x, unsigned width);
// Only a pointer pick recalls a named preset. Exact entries and wheel
// steps remain ordinary tuning even when they land on a marker.
std::optional<ScalePoint> satellite_scale_at(const satellite::Mode&, double downlink_hz);
std::optional<ScalePoint> satellite_scale_step(const satellite::Mode&, double downlink_hz, int steps,
                                               unsigned width=512);
std::string satellite_scale_hover(const satellite::Mode&, unsigned x, unsigned width, bool compact=false,
                                  ScaleWindows windows={});
// Zero denotes no current tuning. The optional USB dial follows the active
// FT search in nominal downlink coordinates. Otherwise preview the preset.
// Fixed digipeater channels. Mark the Doppler shift without offering
// passband gestures that would move a packet off the relay frequency.
BitmapSource fixed_channel_scale(std::string name,ScalePoint nominal,std::optional<ScalePoint> predicted);
BitmapSource satellite_scale(const satellite::Mode&, double downlink_hz, ScaleWindows windows={});
}
