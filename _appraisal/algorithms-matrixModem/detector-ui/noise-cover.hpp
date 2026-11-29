#pragma once

#include <array>
#include <complex>
#include <span>
#include <string>
#include <vector>

namespace matrix_detector_mockup {

using IqSample = std::complex<float>;
using CoverKey = std::array<unsigned char, 32>;

// Matched floating-point waveforms for a single accelerated simulation.
// `reference` is the shaped no-cover signal, `cover` is the actual additive
// keyed noise component, and `combined` is their emitted sum at the reference
// mean power. These arrays are analysis inputs, not an audio/playback API.
struct CoverWaveforms {
    std::vector<IqSample> reference;
    std::vector<IqSample> combined;
    std::vector<IqSample> cover;
    double reference_mean_power{};
    double combined_mean_power{};
    double tone_mean_power{};
    double cover_mean_power{};
    double peak_magnitude{};
};

// Build a separately shaped reference and noise-covered waveform. `fraction`
// is the target share of total mean power assigned to the cover before the
// finite realization's tone/cover cross-term; `combined` is subsequently
// normalized to exactly the reference mean power. A null fixture_key requests
// a fresh private OpenSSL key and nonce for this call. Supplying fixture_key is
// only for deterministic local fixtures; the nonce is then fixed as well.
// This does not implement key exchange, live transmission, or audio output.
bool make_noise_cover(std::span<const IqSample> tones, double fraction,
                      CoverWaveforms& output, std::string* error = nullptr,
                      const CoverKey* fixture_key = nullptr);

} // namespace matrix_detector_mockup
