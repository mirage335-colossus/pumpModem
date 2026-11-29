#pragma once

#include <array>
#include <complex>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace matrix_detector_mockup {

using IqSample = std::complex<float>;
using CoverKey = std::array<unsigned char, 32>;
using CoverNonce = std::array<unsigned char, 8>;

struct NoiseCoverBand {
    double center_hz{}; // Relative to the Matrix IQ center at 1550 Hz audio.
    double flat_half_width_hz{1100.};
    double transition_hz{200.};
};

// Matched floating-point waveforms for a single accelerated simulation.
// `reference` is the shaped no-cover signal and `cover` is the emitted keyed
// component. `combined` includes the sum in the selected power model. These
// arrays are analysis inputs for the simulated transmitter.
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

// The two ends of one simulated burst share this supplied session material.
// Its lifetime is independent of the transmitted or received sample buffers.
class CoverSession {
public:
    CoverSession() = default;
    ~CoverSession();
    CoverSession(const CoverSession&) = delete;
    CoverSession& operator=(const CoverSession&) = delete;
    CoverSession(CoverSession&&) = delete;
    CoverSession& operator=(CoverSession&&) = delete;

private:
    CoverKey key_{};
    CoverNonce nonce_{};
    bool initialized_{};

    friend bool new_cover_session(CoverSession&, std::string*);
    friend bool new_cover_session(CoverSession&, const CoverKey&, const CoverNonce&, std::string*);
    friend bool regenerate_cover_reference(std::size_t, const NoiseCoverBand&, const CoverSession&,
                                           std::vector<IqSample>&, std::string*);
    friend bool make_noise_cover(std::span<const IqSample>, double, CoverWaveforms&, std::string*, const CoverKey*);
};

bool new_cover_session(CoverSession& session, std::string* error = nullptr);

// Explicit key and nonce let test fixtures reproduce a burst at both ends.
bool new_cover_session(CoverSession& session, const CoverKey& key, const CoverNonce& nonce,
                       std::string* error = nullptr);

// Recreate the shaped unit-mean-power cover from the session and public geometry.
bool regenerate_cover_reference(std::size_t count, const NoiseCoverBand& band,
                                const CoverSession& session, std::vector<IqSample>& reference,
                                std::string* error = nullptr);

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

// Independently calibrate the shaped FSK and noise components to mean powers
// in mW, with |IQ|^2 expressed in mW. Finite-realization cross terms are
// retained in the composite. A zero cover level emits the shaped FSK alone.
// A null session generates fresh material that expires with the call.
bool make_calibrated_noise_cover(std::span<const IqSample> tones, double fsk_mw,
                                 double cover_mw, CoverWaveforms& output,
                                 std::string* error = nullptr,
                                 const CoverSession* session = nullptr,
                                 const NoiseCoverBand& band = {});

} // namespace matrix_detector_mockup
