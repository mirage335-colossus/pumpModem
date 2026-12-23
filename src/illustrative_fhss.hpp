#pragma once

#include "datapump/types.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <stdexcept>
#include <vector>

namespace datapump::illustrative_fhss {

// Map the extremes without sorting the list. Intermediate entries retain
// their fractional position, even for an irregular or descending list.
inline void fit(std::span<double> dials, double first, double last) {
    if (dials.size() < 2 || !std::isfinite(first) || !std::isfinite(last) || !(last > first))
        throw std::invalid_argument("FHSS needs at least two dials and a positive frequency span.");
    const auto [low, high] = std::minmax_element(dials.begin(), dials.end());
    const auto minimum = *low, width = *high - minimum;
    if (!(width > 0.) || !std::isfinite(width))
        throw std::invalid_argument("FHSS needs distinct finite frequencies.");
    if (minimum == first && *high == last) return;
    for (auto& dial : dials) dial = std::lerp(first, last, (dial - minimum) / width);
}

// Return RF channel offsets in Hz relative to the fixed audio IF. The
// caller supplies the nominal RF (audio IF plus configured RF shift) and
// keeps the audio IF fixed while applying these offsets to RF. These named
// channel sets are illustrative and make no regulatory assertion.
inline std::vector<double> shifts(bool fcc, double rf_hz, double audio_hz, double bandwidth_hz) {
    if (!std::isfinite(rf_hz) || !std::isfinite(audio_hz) ||
        !std::isfinite(bandwidth_hz) || bandwidth_hz <= 0 ||
        !std::isfinite(1.25 * bandwidth_hz))
        throw Error("Invalid illustrative FHSS frequency or bandwidth");
    const auto rf = rf_hz;
    const auto audio = audio_hz;
    const auto bandwidth = bandwidth_hz;
    const auto guarded = 1.25 * bandwidth;
    double lower = 0, upper = 0, spacing = guarded;
    unsigned channels = 0;
    // These are the saved illustrative profile names and channel spacings.
    // None of them is a regulatory assertion or a request to tune a radio.
    if (rf < 800e6) {
        upper = 800e6;
        channels = 200;
    } else if (fcc) {
        spacing = std::max(25000., guarded);
        if (rf >= 902e6 && rf <= 928e6) {
            lower = 902e6; upper = 928e6; channels = guarded < 250000 ? 50 : 25;
        } else if (rf >= 2400e6 && rf <= 2483.5e6) {
            lower = 2400e6; upper = 2483.5e6; channels = 74 * spacing + guarded <= upper - lower ? 75 : 15;
        } else if (rf >= 5725e6 && rf <= 5850e6) {
            lower = 5725e6; upper = 5850e6; channels = 75;
        }
    } else {
        if (rf >= 863e6 && rf < 868.6e6) {
            lower = 863e6; upper = 868.6e6; channels = 47; spacing = std::max(100000., guarded);
        } else if (rf >= 2400e6 && rf <= 2483.5e6) {
            lower = 2400e6; upper = 2483.5e6; channels = 79; spacing = std::max(1e6, guarded);
        } else if (rf >= 5725e6 && rf <= 5875e6) {
            lower = 5725e6; upper = 5875e6; channels = 20; spacing = std::max(7.2e6, guarded);
        }
    }
    if (!channels) throw Error("No illustrative FHSS profile matches this Carrier; choose Off or a custom list");
    const auto first_allowed = std::max(audio, lower + guarded / 2);
    const auto last_allowed = upper - guarded / 2;
    if (rf < 800e6 && last_allowed >= first_allowed)
        channels = static_cast<unsigned>(std::min(200., 1 + std::floor((last_allowed - first_allowed) / spacing)));
    const auto span = (channels - 1) * spacing;
    if (channels < 2 || span > last_allowed - first_allowed)
        throw Error("The complete illustrative FHSS channel set does not fit the selected profile");
    const auto first = std::clamp(rf, first_allowed, last_allowed - span);
    std::vector<double> result;
    result.reserve(channels);
    for (unsigned i = 0; i < channels; ++i) result.push_back(first + i * spacing - audio);
    return result;
}

} // namespace datapump::illustrative_fhss
