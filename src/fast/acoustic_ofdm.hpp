#pragma once
#include "datapump/fast/modem.hpp"
#include "sync_keystream.hpp"

namespace datapump::fast::acoustic_ofdm {
inline constexpr double short_long_delay_low_hz=500.;
inline constexpr double short_long_delay_high_hz=11000.;
inline constexpr unsigned short_marker_tones=128;
inline constexpr unsigned short_radio_minimum_held_tones=64;
// One bin in four is reserved for verification or calibration. Two of
// every three of those bins carry held marker evidence.
inline constexpr unsigned short_radio_minimum_active_bins=6*short_radio_minimum_held_tones;
inline constexpr unsigned long_delay_marker_stride=8;
inline bool matches_narrow_long_delay_band(const Profile& p) noexcept {
    return uses_short_acoustic_waveform(p)&&p.ofdm_low_hz==short_long_delay_low_hz&&
        p.ofdm_high_hz==short_long_delay_high_hz;
}
inline bool stationary_radio_geometry(const Profile& p) noexcept {
    return radio_audio_channel(p.channel)&&p.acoustic_ofdm&&!p.ofdm_long_delay&&
        p.ofdm_fft_size==32768&&
        p.ofdm_low_hz>=300.&&p.ofdm_high_hz<=2700.&&p.ldpc_frame_bits==64800;
}
inline bool short_radio_long_delay(const Profile& p) noexcept {
    return radio_audio_channel(p.channel)&&p.acoustic_ofdm&&p.ofdm_long_delay&&p.ofdm_fft_size==8192;
}
inline std::size_t long_delay_observation_count(const Profile& p) noexcept {
    return short_radio_long_delay(p)?(p.ofdm_interleaved?2U:1U):long_delay_data_observations;
}
bool enabled(const Profile&);
std::size_t nonce_wire_bits(const Profile&);
std::size_t nonce_observation_count(const Profile&);
double stationary_room_delay_limit_ms(const Profile&) noexcept;
std::uint64_t transmission_samples(const Profile&,std::size_t intervals);
std::size_t interval_symbols(const Profile&,std::size_t interval=0);
std::size_t preamble_symbols(const Profile&);
std::size_t pulse_tail_symbols(const Profile&);
double occupied_lower(const Profile&);
double occupied_upper(const Profile&);
double gross_bitrate(const Profile&);
struct Observation {
    std::uint64_t block=0,bit_offset=0;
    std::size_t bin=0;
    std::complex<double> value{};
    double variance=0,channel_power=0,clock_ppm=0,timing_correction=0;
    bool admitted=false;
};
using DiagnosticObserver=std::function<void(const Observation&)>;

class Transmitter {
public:
    Transmitter(Profile,IntervalReader,SymbolObserver,detail::WaveformContext);
    ~Transmitter();
    std::size_t read(std::span<float>);
    std::size_t read_analytic(std::span<std::complex<float>>);
    bool finished() const;
    std::uint64_t samples_generated() const;
    std::size_t workspace_bytes() const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
class Receiver {
public:
    Receiver(Profile,IntervalSink,SymbolObserver,SymbolObserver,DiagnosticObserver,WaveformSettings,
             bool track_channel=false,std::stop_token stop={},SymbolObserver preamble_observer={});
    ~Receiver();
    void push(std::span<const float>);
    std::size_t consume(std::span<const float>);
    void finish();
    const ModemProgress& progress() const;
    std::optional<std::uint64_t> physical_completion_input_tick() const noexcept;
    std::size_t workspace_bytes() const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
