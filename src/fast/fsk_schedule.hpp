#pragma once

#include "datapump/fast/profile.hpp"
#include "fsk_active_geometry.hpp"
#include "fsk_active_word.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace datapump::fast::fsk {

// These are public wire constants. A change requires a new FSK profile identity.
inline constexpr std::size_t leading_off_symbols=2;
inline constexpr std::size_t preamble_on_symbols=16;
// The bounded acquisition word is preceded by forty seconds of the lowest
// catalog tone for local playback AGC and front-end settling. It remains
// outside the acquisition geometry and carries no source data.
inline constexpr std::size_t settling_symbols=1250;
inline constexpr std::size_t active_settling_symbols=750;
// Reuse the extended lead-in for active channel tracking before source
// DATA. Twelve full public groups plus the first DATA pilot put the
// first source symbol after 42.368 seconds at the fixed FSK clock.
inline constexpr std::size_t active_training_groups=12;
inline constexpr std::size_t group_off_symbols=4;
inline constexpr std::size_t sync_on_symbols=8;
inline constexpr std::size_t data_per_group=16;
inline constexpr std::size_t maximum_group_symbols=group_off_symbols+sync_on_symbols+data_per_group;
inline constexpr std::size_t active_group_symbols=active::public_word.size()+data_per_group;
inline constexpr std::size_t active_startup_maximum_following_symbols=
    active_training_groups*active_group_symbols-active::public_word.size();
// Four sustained legal tones give a positive startup identity in the same
// band as DATA. This replaces part of the existing practice span.
inline constexpr unsigned active_startup_tone_slots=48;
inline constexpr unsigned active_startup_tone_runs=4;
inline constexpr auto active_startup_tone_first=active_group_symbols;
inline constexpr auto active_startup_tone_past=active_startup_tone_first+active_startup_tone_slots*active_startup_tone_runs;
inline constexpr auto active_startup_confirmation_slots=active_startup_tone_past-active::public_word.size();
inline constexpr auto active_startup_last_overlapped_group=(active_startup_tone_past-1)/active_group_symbols;
static_assert(active_startup_confirmation_slots<=active_startup_maximum_following_symbols);
inline constexpr std::size_t active_terminal_symbol_count=data_per_group+11*active_group_symbols;
// One active public group separates the quaternary closing calibration
// from the marker, keeping the possible continuing DATA calendar aligned.
constexpr std::size_t active_terminal_calibration_symbols(unsigned tones) noexcept {
    return tones==4?active_group_symbols:0U;
}
inline constexpr std::array<unsigned,2> active_opening_tones{2,1};
inline constexpr std::array<unsigned,data_per_group> active_training_tones{
    0,0,1,1,2,2,3,3,3,0,2,3,1,2,0,1};
inline constexpr std::uint64_t symbol_period_numerator=4,symbol_period_denominator=125;
inline constexpr double symbol_period=double(symbol_period_numerator)/symbol_period_denominator;
inline constexpr double symbol_rate=double(symbol_period_denominator)/symbol_period_numerator;
// Retain the 1/80-symbol raised-cosine transition at the faster clock.
inline constexpr double ramp_seconds=symbol_period/80;
inline constexpr unsigned spectrum_hops_per_symbol=16;
inline constexpr std::uint64_t spectrum_hops_per_second=
    symbol_period_denominator*spectrum_hops_per_symbol/symbol_period_numerator;
inline constexpr std::uint64_t fine_timing_steps_per_second=8*spectrum_hops_per_second;
inline constexpr std::array<std::uint8_t,preamble_on_symbols> preamble_pattern{
    0x00,0xff,0x25,0xd3,0x68,0x92,0x4f,0xba,
    0xe1,0x17,0x86,0x5c,0xa9,0x3e,0xf4,0x7b};
// Each overlapping symbol shift through the surrounding lowest tone and
// first public pilot differs in at least eight slots. Mapping the four-tone
// opening to two labels instead can leave only three changed slots.
inline constexpr std::array<unsigned,leading_off_symbols+preamble_on_symbols> binary_opening_tones{
    1,1,0,0,1,0,1,0,1,1,0,0,1,1,0,1,0,0};
constexpr unsigned active_opening_tone(std::size_t symbol,unsigned tone_count) noexcept {
    if(tone_count==2)return binary_opening_tones[symbol];
    if(symbol<active_opening_tones.size())return active_opening_tones[symbol];
    return static_cast<unsigned>(preamble_pattern[symbol-active_opening_tones.size()])*4/256;
}
inline constexpr std::array<std::uint8_t,sync_on_symbols> sync_pattern{
    0x00,0xff,0x55,0xaa,0xe0,0x20,0x80,0x60};

constexpr std::size_t initial_sync_off_reference_count(unsigned tones) noexcept {
    return tones==2?group_off_symbols:leading_off_symbols;
}

constexpr std::uint64_t symbol_samples_floor(std::uint32_t sample_rate) noexcept {
    return symbol_period_numerator*sample_rate/symbol_period_denominator;
}
constexpr std::uint64_t symbol_samples_rounded(std::uint32_t sample_rate) noexcept {
    return (symbol_period_numerator*sample_rate+symbol_period_denominator/2)/symbol_period_denominator;
}
constexpr std::uint64_t symbol_samples_ceil(std::uint32_t sample_rate) noexcept {
    return (symbol_period_numerator*sample_rate+symbol_period_denominator-1)/symbol_period_denominator;
}
// Round each absolute position up on the exact 4/125-second clock.
std::uint64_t symbol_tick(std::uint32_t sample_rate,std::uint64_t symbol);
double symbol_rounding_samples(std::uint32_t sample_rate,std::uint64_t symbol) noexcept;
unsigned tone_to_label(unsigned tone) noexcept;
unsigned label_to_tone(unsigned label) noexcept;

class Schedule {
public:
    enum class Kind { off,settling,preamble,sync,data };
    struct Position {
        Kind kind;
        // Data-symbol index within the fixed 2048-bit interval, or the known
        // pattern index for preamble/sync. OFF has index zero.
        std::size_t index;
        unsigned tone;
        bool ramp_up,ramp_down;
    };

    explicit Schedule(const Profile&);
    const unsigned bits_per_symbol;
    const std::size_t data_symbols;
    const std::size_t groups_per_interval;
    std::size_t interval_symbols() const noexcept;
    std::size_t total_interval_symbols(std::size_t count) const;
    static constexpr std::size_t preamble_symbols() noexcept {
        return leading_off_symbols+preamble_on_symbols;
    }
    std::size_t total_symbols(std::size_t intervals) const;
    std::size_t startup_symbols() const noexcept;
    std::size_t initial_settling_symbols() const noexcept;
    std::size_t group_symbols(std::size_t group) const;
    std::size_t group_start(std::size_t group) const;
    Position position(std::size_t interval_ordinal,std::size_t symbol_within) const;
    Position preamble_position(std::size_t symbol_within) const;
    Position settling_position(std::size_t symbol_within) const;
    Position training_position(std::size_t symbol_within) const;
    double tone_frequency(unsigned tone) const;
    unsigned tones() const noexcept {return tones_;}
    bool active_training() const noexcept {return active_training_;}

private:
    unsigned tones_;
    double carrier_hz_,spacing_hz_;
    bool active_training_;
};

// Canonical ON/OFF envelope at an actual sample inside one symbol. The offset
// must be in [0,symbol_sample_count). Analytic FSK keeps a constant envelope
// and continuous phase through active-tone changes. Only ON/OFF edges ramp;
// frequency changes between adjacent ON symbols do not reduce amplitude.
// Timing projectors use this same function.
double amplitude_envelope(const Schedule::Position&,std::uint64_t sample_offset,
    std::uint64_t symbol_sample_count,std::uint32_t sample_rate);

std::size_t interval_symbols(const Profile&,std::size_t interval=0);
std::size_t preamble_symbols(const Profile&);
bool uses_active_training(const Profile&) noexcept;
std::uint64_t data_transmission_samples(const Profile&,std::size_t intervals);
std::uint64_t transmission_samples(const Profile&,std::size_t intervals);

} // namespace datapump::fast::fsk
