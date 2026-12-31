#pragma once

#include "frame.hpp"
#include <complex>
#include <memory>
#include <span>

namespace datapump::virtual_radio {

inline constexpr float reference_noise_rms = 0.00045f;

// Reads only the optional executable-directory library. Invalid libraries are
// reported through Source::invalid and do not prevent generated practice.
class Replay {
public:
    Replay();
    // Allows deterministic no-library scenarios such as the native waveform
    // regression test. Normal application construction always uses the
    // executable-directory library.
    explicit Replay(bool use_library);
    ~Replay();
    Replay(const Replay&) = delete;
    Replay& operator=(const Replay&) = delete;
    Replay(Replay&&) noexcept;
    Replay& operator=(Replay&&) noexcept;

    // Produces one tuned 48 kHz receiver block. For AM/FM, supply a full
    // block for the complex mixer ahead of the shared receive filter and
    // detector. Other modes deliver signed audio or 12 kHz IF in Output.
    float render(const Input&, double utc, Output&, std::span<std::complex<float>> rf = {});

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::virtual_radio
