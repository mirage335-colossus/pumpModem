#pragma once

#include "../bitmap.hpp"
#include "../plot_data.hpp"
#include "../matrix/satellite_map.hpp"
#include "datapump/tunnel/mission.hpp"
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::gui::tunnel_ui {

// Snapshot of the tunnel relay geometry at a UTC instant. The shared
// satellite map supplies the ordinary world map, track, footprint and labels.
BitmapSource map(const tunnel::Mission&, std::string_view relay_id, double utc,
                 std::optional<tunnel::Site> destination={}, bool expanded=false,unsigned destination_radius=0,
                 matrix_ui::MapView view={},std::vector<matrix_ui::MapSatellite>* projected_satellites=nullptr);

// Fixed relay-channel readout. Each bar is centered on the nominal RF
// frequency and marks the forecast's live Doppler-corrected frequency.
BitmapSource tuner(const tunnel::Relay&, const tunnel::Forecast&);

// Auto (0) listens to both slow profiles through the same USB-D front end.
std::string waterfall_caption(unsigned divider,bool wide_if=false);

// PCM is 48 kHz mono. `intensive` selects the longer, higher-resolution
// narrowband view used by the sensitive receiver.
class Waterfall {
public:
    Waterfall();
    void append(std::span<const float> pcm, bool intensive);
    // Clear partial FFT input while preserving the visible spectrum history.
    void discontinuity();
    void clear();
    BitmapSource bitmap() const;
private:
    plots::SpectrumHistory history_;
    std::vector<float> pending_;
    std::size_t frame_samples_ = 0;
};

} // namespace datapump::gui::tunnel_ui
