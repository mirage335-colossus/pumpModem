#pragma once
#include "datapump/legacy/modem.hpp"
#include <optional>

namespace datapump::legacy {
// RF dial is the radio's displayed frequency. In USB the RF center is
// dial_hz + audio_hz. For AM time stations audio_hz is the time subcarrier
// in demodulated audio, and the RF carrier is dial_hz.
// DCF77-like civil and UTC encodings can have identical waveform bits.
// A manual 25 MHz setting must not turn a UTC code into German civil time.
enum class TimePreset { automatic, hla, mikes, ambiguous_dcf };
struct Frequency {
    std::string_view group, label;
    std::uint64_t dial_hz;
    std::string_view radio_mode;
    int audio_hz;
    std::optional<Mode> profile;
    std::string_view note;
    TimePreset time_preset=TimePreset::automatic;
    int satellite_norad=0; // Nonzero for a nominal satellite downlink dial before Doppler.
};
std::span<const Frequency> frequencies();
// Returns a stable reference into frequencies(), or nullptr for an unlisted pair.
const Frequency* satellite_frequency(int norad,Mode profile);
}
