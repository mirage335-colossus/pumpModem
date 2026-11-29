#pragma once

#include "channel_random_process.hpp"

#include <array>
#include <complex>
#include <cstdint>

namespace matrix_detector_mockup {

// Two independently seeded scattered paths with unit mean power per path.
// The power spectrum width is the full 2σ in Hz. The caller applies the
// desired path weights and delays before summing the outputs.
class DiffuseChannel {
public:
    DiffuseChannel(double doppler_width_hz, std::uint64_t seed)
        : direct_(doppler_width_hz, seed ^ 0x4741555353444952ULL),
          delayed_(doppler_width_hz, seed ^ 0x474155535344454cULL) {}

    // Physical receive time, including preroll and the delayed tail. The
    // counter-based gain is independent of buffer boundaries and call order.
    std::array<std::complex<double>, 2> at(long double elapsed_seconds) {
        return {direct_.value(elapsed_seconds), delayed_.value(elapsed_seconds)};
    }

private:
    datapump::channel_model::detail::FixedGaussianRay direct_, delayed_;
};

} // namespace matrix_detector_mockup
