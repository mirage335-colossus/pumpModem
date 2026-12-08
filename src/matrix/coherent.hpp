#pragma once

#include "matrix/scoring.hpp"

namespace datapump::matrix::detail {

inline constexpr unsigned coherent_gather_tone_limit = 128;

struct CoherentMaximum {
    float score = 0;   // Largest standardized word energy of the ladder.
    std::uint32_t word = 0;
    unsigned window = 0;
};

struct PhaseTrial {
    double residual_hz = 0;
    double arrival_samples = 0;
    unsigned tones_per_hop = 0;
};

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
                               const CoherentGather* gathered = nullptr);

} // namespace datapump::matrix::detail
