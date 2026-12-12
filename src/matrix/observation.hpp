#pragma once

#include "datapump/matrix/observation.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <cmath>

namespace datapump::matrix::detail {

inline void measure_capture_row(CaptureRow& row, const modem::detail::search_fft::FloatPlan& plan,
                                bool wide_if_capture = false) {
    auto spectrum = row.iq;
    std::fill(spectrum.begin() + row.sample_count, spectrum.end(), Sample{});
    modem::detail::search_fft::fft(spectrum, false, plan);
    const auto power_db = [&](int bin) {
        const auto magnitude = std::abs(spectrum[static_cast<std::size_t>(bin) & (cell_samples - 1)]) /
                               static_cast<float>(row.sample_count);
        return 20 * std::log10(std::max(magnitude, 1e-12f));
    };
    if (wide_if_capture) {
        row.wide_power_db.resize(cell_samples);
        for (int bin = -cell_samples / 2; bin < cell_samples / 2; ++bin)
            row.wide_power_db[bin + cell_samples / 2] = power_db(bin);
        std::copy_n(row.wide_power_db.begin() + cell_samples / 2 + first_bin, grid_positions, row.power_db.begin());
    } else {
        row.wide_power_db.clear();
        for (std::size_t position = 0; position < grid_positions; ++position)
            row.power_db[position] = power_db(first_bin + static_cast<int>(position));
    }
}

} // namespace datapump::matrix::detail
