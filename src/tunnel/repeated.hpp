#pragma once

#include "datapump/tunnel/receiver.hpp"

namespace datapump::tunnel::detail {

// Offline probe of the 25x combiner after independent pilot acquisition.
// The caller selects 4, 8, 16, 32 or 64 bits locally and supplies three
// complete rows. Phase is the unit phasor at the first body sample, with
// real PCM = amplitude * real(phase * template). Four bits use the low
// nibble. The caller owns identity assignment and any fragment assembly.
std::optional<Stripe> repeated_page_fragment(std::span<const float> body,unsigned bits,
    bool mark,std::complex<float> phase,float amplitude,double frequency_hz=0);

} // namespace datapump::tunnel::detail
