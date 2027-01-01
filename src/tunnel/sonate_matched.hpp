#pragma once

#include "datapump/tunnel/sonate_signal.hpp"

#include <array>
#include <complex>
#include <cstdint>
#include <span>

namespace datapump::tunnel::sonate {

// Independent candidate-conditioned Rapid correlations on complex 12 kHz IF.
// Input starts after the ten-sample decimator trim and therefore retains the
// complete 790-sample training interval before the byte lanes. It has exactly
// `extent` samples and contains no leading pad.
struct MatchedRanks {
    // Sum of per-character squared correlations. Each character has an
    // independent unknown outer phase.
    std::array<Ranked,4> character{};
    // Two coherent segments, each scored without requiring a phase match
    // across the midpoint. The candidate phase model remains continuous.
    std::array<Ranked,4> half{};
    // One coherent correlation per whole candidate lane, after carrying the
    // candidate-specific RF end phase between characters.
    std::array<Ranked,4> lane{};
};

MatchedRanks match_rapid_if(std::span<const std::complex<float>> baseband,
                            unsigned pilot,float tone_hz);

// Fallback for standard Rapid only. The coherent lane ranking shares the
// entering NRZI state and 1 Hz residual RF search across the four lanes.
// Unknown Bell launch and outer RF phase still belong to each lane.
MatchedRanks match_rapid_if_fine(std::span<const std::complex<float>> baseband,
                                unsigned pilot,float tone_hz);

// Only the public ten-character prefix participates. The nuisance fit
// describes one reply. Its coherence orders tentative character evidence
// and cannot admit a pilot or confer trust on a decoded byte.
struct PilotFit {
    float coherence{},deviation_hz{},residual_hz{};
    int lag{};
    unsigned phase{},state{};
};
PilotFit fit_rapid_pilot(std::span<const std::complex<float>> pilot_samples,
                         unsigned pilot,float tone_hz);
MatchedRanks match_rapid_if_adaptive(std::span<const std::complex<float>> baseband,
                                    unsigned pilot,float tone_hz);

// Internal waveform comparison only. The four data characters are indexed
// by (previous sign, next sign), in order 00, 01, 10, 11. The pilot and all
// byte, phase, NRZI and residual frequency hypotheses remain unchanged.
MatchedRanks match_rapid_if(std::span<const std::complex<float>> baseband,
                            unsigned pilot,float tone_hz,
                            const std::array<std::uint8_t,4>& map);

} // namespace datapump::tunnel::sonate
