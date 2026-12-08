#pragma once

#include "datapump/matrix/modem.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace datapump::matrix {

// One 160 ms live capture interval. power_db is the normalized, unwindowed
// 512-point complex FFT magnitude in dBFS, ordered by Matrix grid position
// (-1100 Hz through +1093.75 Hz relative to the configured center).
struct CaptureRow {
    std::uint64_t first_sample = 0;
    std::array<float, grid_positions> power_db{};
    std::array<Sample, cell_samples> iq{};
    bool gap_before = false;
    // A finite output stream can end partway through a cell.
    std::size_t sample_count = cell_samples;
};

} // namespace datapump::matrix
