#pragma once
#include "bitmap.hpp"
#include "datapump/satellite/catalog.hpp"
#include <optional>
#include <string>

namespace datapump::gui {
// Nominal spacecraft-frame RF centres, before Doppler, calibration, audio
// offsets or conversion to an IF. An unpaired reference has no uplink.
enum class ScaleMark { tuning, ft, matrix, beacon, auxiliary, fm };
struct ScalePoint {
    double downlink_hz = 0, uplink_hz = 0;
    ScaleMark mark = ScaleMark::tuning;
};
std::optional<ScalePoint> satellite_scale_pick(const satellite::Mode&, unsigned x, unsigned width);
// Look up an exact nominal downlink inside a tunable relay segment.
std::optional<ScalePoint> satellite_scale_at(const satellite::Mode&, double downlink_hz);
std::optional<ScalePoint> satellite_scale_step(const satellite::Mode&, double downlink_hz, int steps,
                                               unsigned width=512);
std::string satellite_scale_hover(const satellite::Mode&, unsigned x, unsigned width, bool compact=false);
// Zero denotes no current tuning. Picking and painting use the same width.
BitmapSource satellite_scale(const satellite::Mode&, double downlink_hz);
}
