#pragma once

#include "matrix/scoring.hpp"

namespace datapump::matrix::detail {

inline constexpr unsigned coherent_gather_tone_limit = 128;

struct PhaseTrial {
    double residual_hz = 0;
    double arrival_samples = 0;
    unsigned tones_per_hop = 0;
};

// The gather already removes the local integer-cell half-bin sign.
// Account for the time between groups and the full fine frequency error.
Sample phase_rotation(const Tone&, unsigned local_slot, std::size_t tone_samples,
                      int shift, double residual_hz);

bool shared_rf_groups(std::span<const Tone>, unsigned tones_per_hop);

// Reused candidate projections for one start/address/coarse-bin combination.
// Each array is tone-major with exactly words entries per tone.
struct CoherentGather {
    std::vector<float> real;
    std::vector<float> imag;
    std::vector<float> gains;
};

CoherentGather gather_coherent(std::span<const Sample> spectra, const Hypothesis&,
                               std::span<const Tone> tones, std::size_t tone_samples,
                               unsigned tones_per_hop, std::span<const float> clip_gains = {});

// spectra are shared oversampled FFTs, normalized before clipping in the
// energy path. The passed tone span is the complete schedule for the hypothesis.
// Score all words at each dyadic coherent window from two tones through the
// complete block, including a partial final window. The candidate carrier
// phase follows the working frequency bin and the actual aperture spacing.
CoherentMaximum score_coherent(std::span<const Sample> spectra, const Hypothesis&,
                               std::span<const Tone> tones, std::size_t tone_samples, PhaseTrial = {},
                               std::span<const float> clip_gains = {},
                               std::span<const Sample> arrival_phases = {},
                               const CoherentGather* gathered = nullptr,
                               float matrix_error_norm = 0);

// Host rows for scoring adjacent carrier shifts together: each aperture's
// radially clipped complex bins, split into components. Signed FFT bin b is
// stored at index b + projection_bins / 2, so the shifted bins of one tone
// position are neighbours. The clip gain is the one score_coherent derives
// for every gathered bin; here it is applied once per projected row.
struct ClippedRows {
    std::span<const float> real, imag;
};
void clip_coherent_row(std::span<const Sample> spectrum, float* real, float* imag);

inline constexpr std::size_t coherent_shift_minimum = 3;
inline constexpr std::size_t coherent_shift_limit = 32;
// Scores output.size() hypotheses that share first's start row, address and
// row stride and whose carrier shifts rise by one from first.shift. Results
// equal score_coherent on each hypothesis with a default phase trial. False
// means the geometry is outside this route and nothing was written.
bool score_coherent_shifts(const ClippedRows&, const Hypothesis& first, std::span<const Tone> tones,
                           std::size_t tone_samples, unsigned tones_per_hop, float matrix_error_norm,
                           std::span<CoherentMaximum> output);

} // namespace datapump::matrix::detail
