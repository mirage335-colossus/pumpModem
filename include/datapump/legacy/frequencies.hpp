#pragma once
#include "datapump/legacy/modem.hpp"
#include <optional>

namespace datapump::legacy {
// The satellite FT4 and FT8 presets use this first tone at recall.
inline constexpr int satellite_ft_audio_hz=1500;
// RF dial is the radio's displayed frequency. In USB the RF center is
// dial_hz + audio_hz. For AM time stations audio_hz is the time subcarrier
// in demodulated audio, and the RF carrier is dial_hz.
// DCF77-like civil and UTC encodings can have identical waveform bits.
// A manual 25 MHz setting must not turn a UTC code into German civil time.
// A shared RF carrier does not imply a shared code or calendar scale.
// Keep manual audio discovery separate from explicit service selection.
enum class TimePreset {
    automatic, ambiguous_dcf, wwv, wwv_usb, hla, mikes, lf60, jjy, dcf,
    bpc, als, pcsk, rbu, bpl, bpm, lol, rwm, vlf
};
struct Frequency {
    std::string_view group, label;
    std::uint64_t dial_hz;
    std::string_view radio_mode;
    int audio_hz;
    std::optional<Mode> profile;
    std::string_view note;
    TimePreset time_preset=TimePreset::automatic;
    int satellite_norad=0; // Nonzero for a nominal satellite downlink dial before Doppler.
    bool receive_only=false; // Reference/search preset must not initiate a transmission.
};
std::span<const Frequency> frequencies();
// Returns the first matching entry in frequencies(), or nullptr for an
// unlisted pair. AO-7 A and B share an ID and have different dials.
const Frequency* satellite_frequency(int norad,Mode profile);
}
