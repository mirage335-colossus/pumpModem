#pragma once

#include "datapump/matrix/carrier.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace datapump::matrix {

inline constexpr std::size_t simulation_capture_row_limit = 2048;

// A receive spectrum estimated from separated, complete IQ apertures in a
// time bucket. The bucket ends with its associated CaptureRow.
struct AveragedCaptureSpectrum {
    std::uint64_t first_sample = 0;
    std::size_t fft_samples = 0;
    std::size_t looks = 0;
    // Mean power (dBFS) per unwindowed FFT bin, from negative Nyquist.
    std::vector<float> power_db;
    std::optional<float> noise_reference_db;
    // Zero denotes an unpadded FFT. A padded FFT still measures only
    // aperture_samples of capture IQ per look.
    std::size_t aperture_samples = 0;
};

// One measured capture cell. power_db is the normalized, unwindowed 512-point
// complex FFT in dBFS, ordered by Matrix grid position relative to the tuned
// center at the active IQ rate.
struct CaptureRow {
    std::uint64_t first_sample = 0;
    std::array<float, grid_positions> power_db{};
    std::array<Sample, cell_samples> iq{};
    bool gap_before = false;
    // A finite output stream can end partway through a cell.
    std::size_t sample_count = cell_samples;
    // Spacing of deliberately sparse capture snapshots, zero for a dense stream.
    // This does not extend the actual interval measured by this row's FFT.
    std::uint64_t snapshot_step_samples = 0;
    // Expected simulated background noise per unwindowed FFT bin. An absent
    // value leaves the spectrum on its dBFS reference.
    std::optional<float> noise_reference_db{};
    // Full physical FFT, ordered from negative Nyquist. This includes
    // Auxiliary and pilot frequencies outside the keyed DATA grid.
    std::vector<float> wide_power_db{};
    // Bounded long-simulation spectrum, independent of the cell IQ snapshot.
    std::shared_ptr<const AveragedCaptureSpectrum> averaged_spectrum;
    std::optional<AuxiliaryObservation> auxiliary{};
};

} // namespace datapump::matrix
