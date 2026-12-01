#pragma once

namespace datapump::fast::fsk::active {

inline constexpr double acoustic_center_hz=4000.;

constexpr bool supported_tone_count(unsigned tone_count) noexcept {
    return tone_count==2||tone_count==4;
}
constexpr unsigned tone_bits(unsigned tone_count) noexcept {return tone_count==2?1:2;}
constexpr bool alternates_phase(unsigned tone_count) noexcept {return tone_count==4;}
constexpr unsigned map_public_tone(unsigned tone,unsigned tone_count) noexcept {
    return tone>>(2-tone_bits(tone_count));
}
constexpr double tone_spacing_hz(unsigned tone_count) noexcept {return tone_count==2?62.5:31.25;}
constexpr double tone_offset_hz(unsigned tone,unsigned tone_count) noexcept {
    return (static_cast<double>(tone)-.5*(tone_count-1))*tone_spacing_hz(tone_count);
}
constexpr double tone_frequency_hz(unsigned tone,unsigned tone_count) noexcept {
    return acoustic_center_hz+tone_offset_hz(tone,tone_count);
}

} // namespace datapump::fast::fsk::active
