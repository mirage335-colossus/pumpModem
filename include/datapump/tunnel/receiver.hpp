#pragma once

#include "datapump/tunnel/symbols.hpp"
#include <optional>
#include <stop_token>

namespace datapump::tunnel {

struct Stripe {
    unsigned ordinal=0,record_slot=0;
    std::vector<std::uint8_t> data;
    std::size_t start_sample=0,end_sample=0;
    float confidence=0,sync_score=0,ordinal_score=0;
    double frequency_offset_hz=0;
    bool intensive=false;
    // A nuisance search coordinate, not an oscillator measurement. Repeated
    // data can leave phase aliases inside the declared audio search range.
    double frequency_uncertainty_hz=3.;
    // Fixed stripe-sized evidence only, in [0,1]. Each byte uses its least
    // supported bit contrast, or the joint codeword gap for slow pages.
    // This is not a calibrated probability.
    std::vector<float> byte_confidence;
};

struct Search {
    // FM audio tones are independent of tracked RF Doppler. This bound
    // covers audio clocks and discriminator error in the local audio path.
    double frequency_radius_hz=3.;
    bool intensive=true;
    unsigned workers=0;
    float minimum_sync=.0028f;
    float minimum_ordinal=.0018f;
    bool page=false;
    // Real USB-D samples of the upper sideband of the regenerated FM signal.
    // The dial is held and the predicted Doppler trajectory removed first.
    bool ssb=false;
    double ssb_radius_hz=450;
};

// One owner, off the capture callback. Up to four seconds of continuous
// finite 48 kHz mono PCM, including competing-frame history. Output is one fixed-size
// ciphertext stripe. This function never recognizes or decodes an AX.25
// header, FCS or frame length.
std::optional<Stripe> detect(std::span<const float> pcm,unsigned divider,
                             const Search& search={},std::stop_token stop={});

} // namespace datapump::tunnel
