#pragma once

#include "datapump/virtual_radio/replay.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace datapump::virtual_radio::practice {

// Real audio power spans the positive Nyquist band. Reference the *same*
// density before recordings, added noise and interference, never the
// instantaneous RMS of a receiver or the first samples after PTT.
inline double from_cn0(double db_hz) {
    return reference_noise_rms * std::sqrt(2. / sample_rate) * std::pow(10., db_hz / 20.);
}
inline double from_snr(double db_2500) {
    return from_cn0(db_2500 + 10. * std::log10(2500.));
}

// Illustrative S/N in 2,500 Hz. The readable portion spans the Cedar Park
// 40 m FT8 sample. The -30 dB opportunity is a synthetic missed caller.
// These are scenarios, not probabilities inferred from decoded messages.
inline constexpr std::array<int,16> levels{-5,-12,1,-22,-8,8,-3,-11,20,-6,-16,0,-30,4,-4,-9};
inline int level(std::int64_t slot, unsigned offset) {
    return levels[(static_cast<std::uint64_t>(slot) + offset) % levels.size()];
}

// Nominal real RMS at 100% volume. PSK assumes an equal mixture of
// phase reversals and steady symbols. MFSK sums two half-height Hann
// windows in power. Preserve actual keying, shaping and volume changes.
inline double nominal_rms(Practice waveform) {
    switch(waveform) {
    case Practice::psk31: case Practice::psk63: case Practice::psk125:
        return .8 * std::sqrt(3./8.);
    case Practice::mfsk_narrow: case Practice::mfsk_medium: case Practice::mfsk_wide:
        return std::sqrt(3./32.);
    default: return .8 / std::numbers::sqrt2; // keyed Morse or constant-envelope FT
    }
}

// Representative station levels, not equal decoder thresholds. Make
// wider PSK and MFSK signals roughly 3 dB stronger per bandwidth step.
inline int hf_offset_db(Practice waveform) {
    switch(waveform) {
    case Practice::psk31: return 5;
    case Practice::psk63: return 8;
    case Practice::psk125: return 11;
    case Practice::mfsk_narrow: return 1;
    case Practice::mfsk_medium: return 4;
    case Practice::mfsk_wide: return 7;
    case Practice::morse: return 12;
    default: return 0;
    }
}

inline bool ordinary(const Radio& tx,const Radio& rx) {
    return rx.practice!=Practice::off && (tx.tx_mode==Mode::usb || tx.tx_mode==Mode::lsb);
}

inline double hf_gain(const Input& tx,const Input& rx,double utc) {
    // Reciprocal slow changes follow station IDs and simulated time.
    // Hold 90 s, then glide over 30 s, including through intervening silence.
    const auto offset=std::min(tx.id,rx.id)+5u*std::max(tx.id,rx.id);
    const auto epoch=static_cast<std::int64_t>(std::floor(utc/120.));
    const auto t=std::clamp((utc-120.*epoch-90.)/30.,0.,1.);
    const double snr=std::lerp(level(epoch,offset),level(epoch+1,offset),t*t*(3.-2.*t));
    return from_snr(snr+hf_offset_db(tx.radio.practice))/nominal_rms(tx.radio.practice);
}

} // namespace datapump::virtual_radio::practice
