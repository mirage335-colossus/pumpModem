#pragma once
#include "datapump/types.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace datapump::fast {
inline constexpr std::size_t physical_interval_bits=2048;
inline constexpr std::size_t long_delay_data_observations=4;
inline constexpr std::size_t text_byte_limit=32768;
inline constexpr std::size_t capacity_pilot_symbols=16;
inline constexpr std::size_t ssb_capacity_pilot_symbols=capacity_pilot_symbols;
enum class Channel { wire, ssb, fm, acoustic, acoustic_short };
constexpr bool radio_audio_channel(Channel channel) noexcept {
    return channel==Channel::ssb||channel==Channel::fm;
}
constexpr bool public_audio_transfer_profile(Channel channel) noexcept {
    return channel==Channel::wire || channel==Channel::acoustic;
}
enum class CodeRate { half, three_quarters, seven_eighths, seven_ninths, eight_ninths, nine_tenths, two_thirds, five_sixths, six_sevenths };
enum class ModulationFamily { qam, fsk };
// Preserve the Arbitrary wire identifier and keep retired identifiers 2..4 invalid.
enum class LineCode { automatic=0, arbitrary=1, none=5 };
enum class DifferentialEncoding { automatic, enabled, disabled };
enum class TimingMarker { automatic, sync_words };
enum class EndpointMarker { symbols, noise };
// Public lower bound for native-device FSK filtering. Local profile hints may
// raise this requirement but can never relax the fixed operating minimum.
inline constexpr std::uint32_t fsk_public_minimum_hardware_rate=44100;
inline constexpr unsigned dense_cable_marker_spacing=64;
inline constexpr unsigned cable_apsk_order=1u<<24;
// Shape identifiers are part of the cable waveform identity.
enum class CableApskShape : std::uint8_t { none=0, t23=1, t10=2, t16=3 };
struct Profile {
    Channel channel=Channel::wire;
    // Capacity formats use fixed cycles and explicit channel probes.
    bool capacity_mode=true;
    bool acoustic_ofdm=false;
    unsigned ofdm_fft_size=8192;
    // Local receiver filter support. Every emitted OFDM block is one FFT long.
    unsigned ofdm_receiver_memory_samples=4096;
    unsigned ofdm_pilot_stride=8;
    unsigned ofdm_training_blocks=16;
    unsigned ldpc_frame_bits=64800;
    // Current Fast accepts LDPC coding only.
    bool compact_convolutional=false;
    double ofdm_low_hz=500;
    double ofdm_high_hz=18000;
    unsigned marker_spacing_intervals=16;
    unsigned pilot_spacing_symbols=256;
    // Cable bulk-file defaults. Other channels retain their separate presets.
    unsigned constellation=4194304;
    CodeRate code_rate=CodeRate::eight_ninths;
    bool robust=false;
    unsigned interleave_depth=4;
    std::uint32_t sample_rate=48000;
    double symbol_rate=18000/1.02;
    double carrier_hz=9300;
    double rolloff=0.02;
    // Headroom for the long, sharply band-limited cable waveform.
    double amplitude=0.30;
    // FSK uses the same source codec with a separate physical schedule.
    ModulationFamily modulation=ModulationFamily::qam;
    unsigned fsk_tones=4;
    double fsk_spacing_hz=31.25;
    unsigned fsk_groups=1;
    // Independently masked observations across time and tone pairs.
    unsigned fsk_observations=1;
    // Local minimum host audio rate for FSK discovery; zero uses automatic minimum.
    // It is not peer waveform geometry and never enters profile_id().
    std::uint32_t fsk_minimum_hardware_rate=0;
    // Extra settling is part of the peer's addressed acquisition schedule.
    bool extended_training=false;
    LineCode line_code=LineCode::automatic;
    DifferentialEncoding differential_encoding=DifferentialEncoding::automatic;
    TimingMarker timing_marker=TimingMarker::automatic;
    EndpointMarker terminator_marker=EndpointMarker::symbols;
    EndpointMarker preamble_marker=EndpointMarker::symbols;
    // Sends each common OFDM codeword label on independently masked coordinates.
    bool ofdm_interleaved=false;
    // Uses the dense tracking-tone layout for slow, long acoustic paths.
    bool ofdm_long_delay=false;
    // Bulk can select a qualified Short waveform without changing channel policy.
    bool short_acoustic_waveform=false;
    // Locally configured dimensions of cross-cycle erasure protection.
    // A value of zero in both fields selects the ordinary capacity schedule.
    unsigned burst_data_cycles=0;
    unsigned burst_parity_cycles=0;
    // Named Generous presets extend the pre-DATA schedule without changing FEC.
    bool generous_preamble=false;
    // Full-frame cable QAM can use the longer Arbitrary line blocks.
    bool extended_line_blocks=false;
    CableApskShape cable_apsk_shape=CableApskShape::none;
    // Use a versioned RS(80,20) opening nonce on supported narrow acoustic QAM.
    bool extended_single_carrier_nonce=false;
};
inline constexpr CableApskShape cable_apsk_shape(const Profile& p) noexcept {
    if(p.constellation==cable_apsk_order&&p.cable_apsk_shape==CableApskShape::none)
        return CableApskShape::t23;
    return p.cable_apsk_shape;
}
inline constexpr bool uses_cable_apsk(const Profile& p) noexcept {
    return cable_apsk_shape(p)!=CableApskShape::none;
}
inline constexpr unsigned preamble_reserve_fifths(const Profile& p) noexcept {
    return !p.generous_preamble?5:p.channel==Channel::acoustic_short?6:7;
}
// Counts are bounded by the validated preamble geometry. Call with the actual
// baseline count and use the backend's own indivisible unit (symbol or block).
inline constexpr std::uint64_t with_preamble_reserve(const Profile& p,std::uint64_t count) noexcept {
    return (count*preamble_reserve_fifths(p)+4)/5;
}
inline constexpr Channel waveform_channel(const Profile& p) noexcept {
    return p.channel==Channel::acoustic&&p.short_acoustic_waveform?Channel::acoustic_short:p.channel;
}
inline constexpr bool uses_short_acoustic_waveform(const Profile& p) noexcept {
    return waveform_channel(p)==Channel::acoustic_short;
}
inline constexpr unsigned fast_acoustic_training_blocks=12;
inline constexpr bool uses_fast_acoustic_opening(const Profile& p) noexcept {
    return p.channel==Channel::acoustic_short&&p.modulation==ModulationFamily::qam&&
        p.acoustic_ofdm&&p.ofdm_long_delay&&p.ofdm_interleaved&&p.ldpc_frame_bits==1944&&
        p.constellation==4&&p.ofdm_fft_size==8192&&p.ofdm_pilot_stride==2&&
        p.ofdm_training_blocks==fast_acoustic_training_blocks;
}
struct FskMode {
    std::string_view id;
    unsigned tones;
    double spacing_hz;
    double symbol_rate;
    unsigned groups=1;
};
// The original shared single-group catalog and the channel-specific choices.
const std::array<FskMode,2>& fsk_modes() noexcept;
std::span<const FskMode> fsk_modes(Channel channel) noexcept;
FskMode parse_fsk_mode(std::string_view id);
void apply_fsk_mode(Profile& profile, std::string_view id);
unsigned modulation_bits_per_symbol(const Profile& profile);
Profile profile(Channel channel);
unsigned minimum_preamble_seconds(const Profile&) noexcept;
// Bulk-file capacity presets; acoustic uses its independently tested OFDM path,
// and the IC-7100 profiles use a 300..2700 Hz single-carrier audio waveform.
// SSB capacity sends the configured 64- or 256-symbol marker every interval.
Profile capacity_profile(Channel channel=Channel::wire);
inline bool ssb_capacity_framing(const Profile& p) {
    return p.modulation==ModulationFamily::qam&&p.channel==Channel::ssb&&p.capacity_mode;
}
bool standard_ssb_capacity_timing(const Profile& profile) noexcept;
// Standard and tracked QPSK SSB support the short LDPC frame. Device sample
// rate and output level are local choices, outside wire geometry.
bool supports_short_ssb_frame(const Profile& profile) noexcept;
bool supports_ofdm_interleaving(const Profile&) noexcept;
bool supports_ofdm_long_delay(const Profile&) noexcept;
// Compact single-carrier geometries for cabled and voice-band radio audio.
namespace detail {
inline constexpr double slowest_compact_qam_baud=15.625;
inline constexpr double narrow_radio_compact_qam_baud=64.;
}
inline bool uses_compact_cabled_qam(const Profile& p) noexcept {
    if((p.channel!=Channel::wire&&!radio_audio_channel(p.channel))||p.modulation!=ModulationFamily::qam||!p.capacity_mode||
       p.acoustic_ofdm||p.compact_convolutional||p.robust||p.sample_rate!=48000||p.constellation!=4||
       p.ldpc_frame_bits!=1944||p.code_rate!=CodeRate::half||p.interleave_depth!=1||p.marker_spacing_intervals!=1)
        return false;
    // The 64-baud radio choice fits the same 2048-symbol acquisition in 32 s.
    const bool tracked_rate=p.symbol_rate==125.||
        (radio_audio_channel(p.channel)&&p.symbol_rate==detail::narrow_radio_compact_qam_baud);
    return (tracked_rate&&p.carrier_hz==1500.&&p.rolloff==.10&&p.pilot_spacing_symbols==16)||
           ((p.symbol_rate==31.25||p.symbol_rate==detail::slowest_compact_qam_baud)&&p.carrier_hz==1800.&&
            p.rolloff==.20&&p.pilot_spacing_symbols==32);
}
// The small LDPC family shares Short's compact markers.
inline bool small_ldpc_frame(unsigned bits) {return bits==648||bits==1296||bits==1944;}
// The public codec uses a combined first source area and salt in this family.
// The PHY also uses this predicate to select its short framing geometry.
inline bool source_bootstrap_framing(const Profile& p) noexcept {
    return p.capacity_mode&&!p.acoustic_ofdm&&!p.compact_convolutional&&p.ldpc_frame_bits==1944&&
        (p.modulation==ModulationFamily::fsk||uses_short_acoustic_waveform(p)||uses_compact_cabled_qam(p));
}
inline bool compact_acoustic_framing(const Profile& p) {
    return p.modulation==ModulationFamily::qam&&
        (p.compact_convolutional||(uses_short_acoustic_waveform(p)&&p.capacity_mode&&small_ldpc_frame(p.ldpc_frame_bits))||
         uses_compact_cabled_qam(p));
}
void validate(const Profile& profile);
std::string_view channel_name(Channel channel);
Channel parse_channel(std::string_view name);
double code_rate_value(CodeRate rate);
std::string_view code_rate_name(CodeRate rate);
CodeRate parse_code_rate(std::string_view rate);
// Fixed canonical local context for authentication, never transmitted as a header.
Bytes profile_id(const Profile& profile);
double gross_bitrate(const Profile& profile);
double occupied_lower_hz(const Profile& profile);
double occupied_upper_hz(const Profile& profile);
double occupied_bandwidth_hz(const Profile& profile);
}
