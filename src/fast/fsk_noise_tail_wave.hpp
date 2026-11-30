#pragma once

#include <complex>
#include <cstdint>
#include <vector>

namespace datapump::fast::fsk {

// The public, peak-bounded analytic non-symbol word at the requested native
// rate. Playback takes its real part. Each scheduled slot starts at index 0.
std::vector<std::complex<float>> terminal_noise_template(std::uint32_t sample_rate);

} // namespace datapump::fast::fsk
