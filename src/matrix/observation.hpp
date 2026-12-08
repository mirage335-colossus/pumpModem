#pragma once

#include "datapump/matrix/observation.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <cmath>

namespace datapump::matrix::detail {

inline void measure_capture_row(CaptureRow& row, const modem::detail::search_fft::FloatPlan& plan) {
    auto spectrum = row.iq;
    std::fill(spectrum.begin() + row.sample_count, spectrum.end(), Sample{});
    modem::detail::search_fft::fft(spectrum, false, plan);
    for (std::size_t position = 0; position < grid_positions; ++position) {
        const int bin = first_bin + static_cast<int>(position);
        const auto magnitude = std::abs(spectrum[static_cast<std::size_t>(bin) & (cell_samples - 1)]) /
                               static_cast<float>(row.sample_count);
        row.power_db[position] = 20 * std::log10(std::max(magnitude, 1e-12f));
    }
}

} // namespace datapump::matrix::detail
