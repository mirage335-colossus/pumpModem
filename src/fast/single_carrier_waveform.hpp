#pragma once

#include "datapump/fast/profile.hpp"
#include "sync_keystream.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <optional>
#include <vector>

namespace datapump::fast::detail {

inline constexpr double slow_compact_qam_baud=31.25;
inline constexpr std::size_t slowest_compact_qam_training_symbols=448;
inline constexpr std::size_t qam_activity_minimum_symbols=32;
inline constexpr std::size_t qam_eye_observation_windows=16;

inline bool uses_dense_cable_qam(const Profile& p) noexcept {
    return p.channel==Channel::wire&&!p.acoustic_ofdm&&p.modulation==ModulationFamily::qam&&
        p.extended_line_blocks&&p.ldpc_frame_bits==64800&&p.constellation>=4096;
}

inline std::size_t capacity_data_pilot_symbols(const Profile& p) noexcept {
    return uses_dense_cable_qam(p)?8:capacity_pilot_symbols;
}

inline bool uses_slowest_compact_qam(const Profile& p) noexcept {
    return p.symbol_rate==slowest_compact_qam_baud&&uses_compact_cabled_qam(p);
}

inline bool uses_cabled_qam_eye(const Profile& p) noexcept {
    if(uses_compact_cabled_qam(p))return p.symbol_rate>=narrow_fm_compact_qam_baud||uses_slowest_compact_qam(p);
    return (p.channel==Channel::wire||p.channel==Channel::ssb)&&p.modulation==ModulationFamily::qam&&p.capacity_mode&&
        !p.acoustic_ofdm&&p.constellation>=16;
}

inline std::size_t qam_activity_window_symbols(const Profile& p) noexcept {
    // At least one 32-symbol subwindow, quantized to whole subwindows.
    const auto blocks=static_cast<std::size_t>(std::ceil(p.symbol_rate*.125/qam_activity_minimum_symbols));
    const auto symbols=std::max(std::size_t{1},blocks)*qam_activity_minimum_symbols;
    // With eight windows between the two centers, 128 symbols keeps a
    // relative 200 ppm clock error below a quarter-symbol phase shift.
    return uses_cabled_qam_eye(p)&&p.constellation>4?std::min(symbols,std::size_t{128}):symbols;
}

// The long symbols in this stationary receiver geometry trade airtime
// for energy per symbol while keeping the fitting window bounded.
inline bool supports_slow_compact_qam(const Profile& p) noexcept {
    return (uses_short_acoustic_waveform(p)||uses_compact_cabled_qam(p)) && source_bootstrap_framing(p) &&
        p.modulation==ModulationFamily::qam && p.constellation==4 && p.sample_rate==48000 &&
        p.carrier_hz==1800. && p.rolloff==.20 &&
        p.code_rate==CodeRate::half && (p.interleave_depth==1||(p.channel==Channel::acoustic&&p.interleave_depth==4)) &&
        p.marker_spacing_intervals==1 &&
        p.pilot_spacing_symbols==32;
}

inline bool uses_narrow_acoustic_tracking(const Profile& p) noexcept {
    if(uses_compact_cabled_qam(p))return p.symbol_rate>=narrow_fm_compact_qam_baud;
    return uses_short_acoustic_waveform(p) && p.capacity_mode &&
        p.modulation==ModulationFamily::qam && !p.acoustic_ofdm &&
        p.constellation==4 && p.sample_rate==48000 &&
        p.carrier_hz==1500. && p.symbol_rate==125. && p.rolloff==.10 &&
        p.code_rate==CodeRate::half && p.ldpc_frame_bits==1944 &&
        (p.interleave_depth==1||(p.channel==Channel::acoustic&&p.interleave_depth==4)) &&
        p.marker_spacing_intervals==1 &&
        p.pilot_spacing_symbols==16;
}

inline bool uses_fast_radio_qam_tracking(const Profile& p) noexcept {
    const bool pilot_geometry=(p.symbol_rate==500.&&p.pilot_spacing_symbols==32)||
        (p.symbol_rate==750.&&p.pilot_spacing_symbols==16)||
        (p.symbol_rate==900.&&p.pilot_spacing_symbols==23);
    return radio_audio_channel(p.channel)&&p.capacity_mode&&p.modulation==ModulationFamily::qam&&
        !p.acoustic_ofdm&&p.sample_rate==48000&&p.carrier_hz==1500.&&p.rolloff==.10&&
        p.constellation==4&&p.code_rate==CodeRate::half&&p.ldpc_frame_bits==16200&&
        p.interleave_depth==1&&p.marker_spacing_intervals==1&&pilot_geometry;
}

inline bool uses_local_qam_tracking(const Profile& p) noexcept {
    if(uses_narrow_acoustic_tracking(p)||uses_fast_radio_qam_tracking(p))return true;
    const bool radio_qam=(p.constellation==4&&p.symbol_rate>=125.&&p.symbol_rate<=250.)||
        (p.constellation==16&&p.marker_spacing_intervals==1&&(p.symbol_rate==125.||p.symbol_rate==250.));
    const bool tracked_radio=radio_audio_channel(p.channel)&&p.carrier_hz==1500.&&radio_qam;
    const bool tracked_acoustic=(p.channel==Channel::acoustic||p.channel==Channel::acoustic_short)&&
        p.sample_rate==48000&&p.carrier_hz==4000.&&p.symbol_rate==250.&&
        p.marker_spacing_intervals==1&&(p.constellation==4||p.constellation==16);
    return (tracked_radio||tracked_acoustic) && p.modulation==ModulationFamily::qam && !p.acoustic_ofdm &&
        p.code_rate==CodeRate::half && p.interleave_depth==1 &&
        p.ldpc_frame_bits==16200 && p.pilot_spacing_symbols==16 &&
        p.rolloff==.10;
}

// Fixed public geometry for an already validated single-carrier profile. No
// received contents or source lengths participate in this schedule.
class SingleCarrierSchedule {
public:
    enum class Kind { marker, pilot, data };
    struct Position {
        Kind kind;
        std::complex<double> known_value{};
        std::size_t bit_offset=0;
        // Valid MSB-first bits in the fixed physical interval. The mapper
        // masks the entire label, including the low pad bits.
        unsigned bit_count=0;
    };

    explicit SingleCarrierSchedule(const Profile& validated_profile,
                                   std::optional<WaveformContext> waveform=std::nullopt);

    const unsigned bits_per_symbol;
    const unsigned constellation;
    const std::size_t data_symbols;
    const std::size_t pilot_stride;
    const std::size_t pilot_count; // Known symbols after each payload group.
    // Bootstrap retains the full pilot word regardless of the DATA schedule.
    std::size_t pilot_count_for_interval(std::size_t bits) const noexcept {
        return bits==physical_interval_bits?pilot_count:capacity_pilot_symbols;
    }
    const std::size_t marker_cadence;
    static constexpr std::size_t marker_span=sync_symbols;
    const std::size_t training_count;

    std::size_t marker_symbols(std::size_t interval_ordinal) const;
    std::size_t interval_symbols(std::size_t interval_ordinal,
                                 std::size_t bits=physical_interval_bits) const;
    std::size_t total_interval_symbols(std::size_t interval_count) const;
    std::complex<double> training_symbol(std::size_t position) const;
    std::complex<double> training_symbol(std::size_t position,const WaveformContext&) const;
    // Geometry-only schedules leave known_value zero unless a waveform is supplied.
    Position position(std::size_t interval_ordinal,std::size_t position,
                      const WaveformContext* waveform=nullptr,
                      std::size_t bits=physical_interval_bits) const;

private:
    std::optional<WaveformContext> waveform_;
};

// Canonical Gray QAM mapper without allocating a full constellation table.
std::complex<double> square_qam_point(unsigned order,unsigned label);

double single_carrier_pulse_radius(const Profile& validated_profile);
std::size_t single_carrier_low_rate_decimation(const Profile& validated_profile);

// The transmitter's finite RRC table and piecewise-linear interpolation. Its
// slope is with respect to symbol time, away from table knots and the cutoff.
class RrcPulseTable {
public:
    RrcPulseTable(double rolloff,double support);
    double operator()(double symbol_time) const;
    double slope(double symbol_time) const;
    double radius() const {return radius_;}
    std::size_t workspace_bytes() const {return values_.capacity()*sizeof(double);}

private:
    double radius_;
    std::vector<double> values_;
};

} // namespace datapump::fast::detail
