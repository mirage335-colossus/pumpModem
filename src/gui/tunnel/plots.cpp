#include "plots.hpp"

#include "../matrix/satellite_map.hpp"
#include "../plot_render.hpp"
#include "../satellite_scale.hpp"
#include "datapump/satellite/recovery.hpp"
#include "datapump/tunnel/symbols.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <set>
#include <utility>

namespace datapump::gui::tunnel_ui {
namespace {
constexpr double earth_radius_km = 6371.0088;
constexpr double sample_rate = 48000.;

std::vector<double> spectrum(std::span<const float> samples) {
    const auto n = samples.size();
    std::vector<std::complex<double>> values(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double window = n > 1 ? .5 - .5 * std::cos(2 * std::numbers::pi * i / (n - 1)) : 1.;
        values[i] = {samples[i] * window, 0};
    }
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(values[i], values[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const auto step = std::polar(1., -2 * std::numbers::pi / static_cast<double>(len));
        for (std::size_t base = 0; base < n; base += len) {
            std::complex<double> phase{1, 0};
            for (std::size_t k = 0; k < len / 2; ++k) {
                const auto even = values[base + k];
                const auto odd = values[base + k + len / 2] * phase;
                values[base + k] = even + odd;
                values[base + k + len / 2] = even - odd;
                phase *= step;
            }
        }
    }
    std::vector<double> db(n / 2 + 1);
    const double scale = 2. / static_cast<double>(n);
    for (std::size_t i = 0; i < db.size(); ++i) {
        const double magnitude = std::abs(values[i]) * scale;
        db[i] = 20 * std::log10(std::max(magnitude, 1e-12));
    }
    return db;
}

}

BitmapSource map(const tunnel::Mission& mission, std::string_view relay_id, double utc,
                 std::optional<tunnel::Site> destination, bool expanded,unsigned destination_radius,
                 matrix_ui::MapView view,std::vector<matrix_ui::MapSatellite>* projected_satellites) {
    std::vector<matrix_ui::MapSatellite> items;
    const auto station = mission.station();
    view.observer=station;
    const auto known = mission.map_positions(utc);
    std::set<int> included_norad;
    const auto relays = tunnel::relays();
    // Some relay modes share a spacecraft (notably the ISS VHF/UHF entries).
    // Keep one marker and prefer the selected mode's label when they overlap.
    for (const bool selected : {true, false}) for (const auto& relay : relays) {
        if ((relay.id == relay_id) != selected || included_norad.contains(relay.norad)) continue;
        const auto parent = mission.orbit(relay.norad);
        if (!parent) continue;
        const auto found = std::ranges::find(known, relay.norad, &tunnel::MapPosition::norad);
        if (found == known.end()) continue;
        included_norad.insert(relay.norad);
        const auto& p = found->position;
        matrix_ui::MapSatellite item;
        item.name = std::string(relay.name);
        item.latitude_deg = p.latitude_deg;
        item.longitude_deg = p.longitude_deg;
        item.altitude_km = p.altitude_km;
        item.enabled = true;
        item.active = relay.id == relay_id;
        item.evidence = -1;
        item.coverage_rad = std::acos(std::clamp(earth_radius_km /
            (earth_radius_km + std::max(0., p.altitude_km)), 0., 1.));
        // The marker is projected with the operational model. Keep the track
        // on that same checked orbit/phase correction, then return to the
        // parent prediction at its validation boundary.
        const auto active=mission.tracking_orbit(relay.norad,utc).value_or(*parent);
        item.track = matrix_ui::future_track(utc, active.period_seconds(),
            [&](double when) -> std::optional<satellite::Position> {
                const auto model=mission.tracking_orbit(relay.norad,when);
                if(!model)return {};
                return satellite::adjusted_position(*model,when,station,
                    mission.correction(relay.norad,when).value_or(satellite::Adjustment{}));
            },view);
        items.push_back(std::move(item));
    }
    if(projected_satellites)*projected_satellites=items;
    std::optional<matrix_ui::MapReception> reception;
    if(destination)reception=matrix_ui::MapReception{*destination,destination_radius};
    return matrix_ui::satellite_map(std::move(items), station, mission.radius_miles(), {}, expanded, reception, view, utc);
}

BitmapSource tuner(const tunnel::Relay& relay,const tunnel::Forecast& forecast) {
    std::optional<ScalePoint> predicted;
    if(forecast.tuning)predicted=ScalePoint{forecast.tuning->downlink_hz,forecast.tuning->uplink_hz};
    return fixed_channel_scale(std::string(relay.name),{relay.downlink_hz,relay.uplink_hz},predicted);
}

std::string waterfall_caption(unsigned divider,bool wide_if) {
    if(divider&&!tunnel::sideband_reception(divider))return "FM-D · Bell 202 · 1200 / 2200 Hz · CPU";
    const auto carrier=static_cast<unsigned>(tunnel::ssb_carrier_hz);
    return (wide_if?"IF 12 kHz · ":"USB-D · ")+std::to_string(carrier)+" Hz carrier · "+
        std::to_string(carrier+1200)+" / "+std::to_string(carrier+2200)+" Hz · CPU";
}

Waterfall::Waterfall() = default;

void Waterfall::append(std::span<const float> pcm, bool intensive) {
    const std::size_t frame = intensive ? 1024 : 512;
    // Show the entire wide USB passband, including the high side of the
    // 2,200 Hz modulation feature during residual carrier acquisition.
    const double waterfall_band_hz = intensive ? 3600. : 3200.;
    const std::size_t hop = frame / 2;
    if (frame_samples_ != frame) {
        pending_.clear();
        frame_samples_ = frame;
    }
    std::size_t offset = 0;
    while (offset < pcm.size()) {
        const auto needed = frame - pending_.size();
        const auto count = std::min(needed, pcm.size() - offset);
        pending_.reserve(frame);
        for (const float sample : pcm.subspan(offset, count))
            pending_.push_back(std::isfinite(sample) ? sample : 0.f);
        offset += count;
        if (pending_.size() != frame) continue;

        auto bins = spectrum(pending_);
        const auto bin_hz = sample_rate / frame;
        const auto visible_bins = std::min(bins.size(),
            static_cast<std::size_t>(std::floor(waterfall_band_hz / bin_hz)) + 1);
        history_.push(std::span<const double>(bins).first(visible_bins), bin_hz);
        pending_.erase(pending_.begin(), pending_.begin() + static_cast<std::ptrdiff_t>(hop));
    }
}

void Waterfall::clear() {
    history_.clear();
    pending_.clear();
    frame_samples_ = 0;
}

void Waterfall::discontinuity() {
    pending_.clear();
}

BitmapSource Waterfall::bitmap() const {
    // A live waterfall has no future timeline. Anchor the newest row at the
    // bottom while retained history fills upward at its normal time scale.
    return plots::PlotSnapshot::waterfall(history_, false);
}

} // namespace datapump::gui::tunnel_ui
