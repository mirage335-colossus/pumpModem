#pragma once

#include "datapump/matrix/modem.hpp"
#include "datapump/receive_tuning.hpp"

#include <algorithm>
#include <utility>

namespace datapump::matrix {

// The shared radio controller tracks the operator's sideband dial relative
// to the acknowledged FM IF dial. Resolve it into a Matrix RF centre here.
// In particular a profile's 4.5/12 kHz virtual RX translation is already
// being done by this mixer. The on-air target still follows the TX dial.
inline audio::ReceiveTuning console_if_tuning(audio::ReceiveTuning dial, const Profile& profile) {
    if (!dial) return {};
    const bool scout = profile.coded_mfsk && !profile.fm_compact && !profile.fhss.enabled();
    return [dial=std::move(dial), audio_hz=profile.transmit_audio_center_hz(), scout]
            (double utc) -> std::optional<audio::TuningSegment> {
        auto segment = dial(utc);
        if (!segment || !segment->satellite_if) return {};
        const double sign = segment->if_lsb ? -1. : 1.;
        segment->offset_hz += sign * audio_hz;
        // Keep the 2 kHz grid and another 500 Hz of tracking guard inside
        // the measured IC-7100 shoulders. The coarse FFT sees offsets in
        // the same orientation as the decoder, after LSB conjugation.
        if (scout) {
            constexpr double guard = 1000. + 500.;
            const double low = -8700. + guard - segment->offset_hz;
            const double high = 6800. - guard - segment->offset_hz;
            segment->if_band = {std::clamp(segment->if_lsb ? -high : low, -6000., 0.),
                                std::clamp(segment->if_lsb ? -low : high, 0., 6000.), 0.};
        } else {
            // Fixed projection only. A moving 2 kHz cluster is not a
            // carrier reference for narrow, rolling or hopping profiles.
            segment->if_band = {0., 0., 0.};
        }
        return segment;
    };
}

} // namespace datapump::matrix
