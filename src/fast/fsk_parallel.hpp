#pragma once

#include "datapump/fast/modem.hpp"
#include "sync_keystream.hpp"

#include <array>
#include <complex>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>

namespace datapump::fast::fsk::parallel {

inline constexpr std::string_view constellation_id="2-125spacing_15.625rate-FSK";
inline constexpr std::string_view mode_id="2-125spacing_15.625rate-32bank-FSK";
inline constexpr std::string_view ssb_mode_id="2-125spacing_15.625rate-4bank-FSK";
inline constexpr std::string_view ssb_dense_mode_id="2-125spacing_15.625rate-8bank-FSK";
inline constexpr std::uint32_t audio_rate=48000;
inline constexpr unsigned group_count=32;
inline constexpr unsigned ssb_group_count=4;
inline constexpr unsigned ssb_dense_group_count=8;
inline constexpr auto observation_samples=1536U;
inline constexpr auto cell_samples=2*observation_samples;
inline constexpr auto leading_samples=0U;
// The old value is retained only in the public keystream domain identifier.
// Removing the transport lead does not change any active waveform label.
inline constexpr auto identity_leading_samples=audio_rate/4;
inline constexpr double edge_ramp_seconds=.0004;
inline constexpr double bin_hz=31.25;
inline constexpr double rate=15.625;
inline constexpr double tone_spacing_hz=125.;
inline constexpr int carrier_bin=232;
inline constexpr double carrier_hz=carrier_bin*bin_hz;
inline constexpr int single_carrier_bin=128;
inline constexpr double single_carrier_hz=single_carrier_bin*bin_hz;
inline constexpr int ssb_single_carrier_bin=48;
inline constexpr int center_bin_step=11;
inline constexpr int ssb_dense_center_bin_step=9;
inline constexpr auto training_cells=640U;
inline constexpr unsigned nonce_bits_per_byte=8;
inline constexpr unsigned nonce_lanes_per_block=8;
inline constexpr unsigned nonce_cells=2*nonce_bits_per_byte;
inline constexpr unsigned bulk_nonce_observations=2;
inline constexpr auto first_data_cell=training_cells+nonce_cells;
inline constexpr auto late_timing_cell=624U;
inline constexpr std::array<unsigned,8> fit_cells{2,3,5,7,8,9,11,13};
inline constexpr unsigned marker_error_divisor=16;
inline constexpr auto opening_checked_cells=fit_cells.size()-1;
inline constexpr auto opening_allowed_errors=opening_checked_cells*group_count/marker_error_divisor;
inline constexpr unsigned short_bank_retained_lanes=24;
// The low-budget bank sends fresh outer-masked observations, rotating the
// logical lane by 15 each time. This permutation spans all 32 physical pairs.
inline constexpr unsigned diversity_observations=8;
inline constexpr unsigned diversity_lane_step=15;
inline constexpr unsigned diverse_short_bank_retained_lanes=18;
inline constexpr unsigned diverse_short_bank_max_missing_groups=
    group_count-diverse_short_bank_retained_lanes-1;
// Preserve one additional observation slot for a temporary fade.
inline constexpr unsigned short_bank_max_missing_groups=group_count-short_bank_retained_lanes-1;
inline constexpr std::array<unsigned,6> held_cells{160,161,320,321,480,481};
inline constexpr auto timing_cells=28U;
inline constexpr auto data_cells=16U;
inline constexpr auto cadence_cells=timing_cells+data_cells;
inline constexpr auto cadences_per_interval=4U;
inline constexpr auto interval_cells=cadences_per_interval*cadence_cells;
inline constexpr auto terminal_cells=timing_cells;
inline constexpr unsigned diverse_timing_cells=48;
inline constexpr unsigned diverse_nonce_cells=diversity_observations*nonce_cells;
inline constexpr unsigned diverse_data_cells=diversity_observations*data_cells;
inline constexpr unsigned single_late_timing_cell=512;
inline constexpr unsigned single_nonce_cells=detail::waveform_nonce_bits;
inline constexpr unsigned single_marker_cells=128;
inline constexpr unsigned single_data_cells=256;
inline constexpr unsigned single_cadences_per_interval=physical_interval_bits/single_data_cells;
inline constexpr unsigned ssb_marker_cells=64;
inline constexpr unsigned ssb_data_cells=128;
// After the terminal, the next continuation marker is preceded by a full
// DATA group. Include its complete physical support and a device/tail second.
inline constexpr auto single_quiet_source_seconds=1U+
    ((single_data_cells+single_marker_cells)*cell_samples+audio_rate-1)/audio_rate;
static_assert(single_cadences_per_interval*single_data_cells==physical_interval_bits);
static_assert(cadences_per_interval*ssb_data_cells*ssb_group_count==physical_interval_bits);
static_assert(detail::extended_waveform_nonce_bits%(ssb_group_count*nonce_bits_per_byte)==0);
static_assert(detail::extended_waveform_nonce_bits%(ssb_dense_group_count*nonce_bits_per_byte)==0);
static_assert((ssb_marker_cells*ssb_group_count)%ssb_dense_group_count==0);
static_assert((ssb_data_cells*ssb_group_count)%ssb_dense_group_count==0);
inline constexpr double max_delay_ms=13.2;
inline constexpr double max_doppler_hz=66.;
inline constexpr double ssb_dense_max_delay_ms=2.4;
inline constexpr double ssb_dense_max_doppler_hz=8.;
inline constexpr double max_clock_ppm=120.;
inline constexpr double bulk_minimum_snr_db=22.;
inline constexpr unsigned bins_per_side=center_bin_step/2;
inline constexpr double decision_bandwidth_hz=2*bins_per_side*bin_hz;
static_assert(group_count%nonce_lanes_per_block==0);
static_assert(nonce_cells*group_count-nonce_bits_per_byte*(group_count/nonce_lanes_per_block)==
    detail::waveform_nonce_bits);
static_assert(data_cells%2==0);
static_assert(cadences_per_interval*data_cells*group_count==physical_interval_bits);

constexpr bool supports_channel(Channel channel) noexcept {
    return channel==Channel::acoustic_short||channel==Channel::acoustic;
}
constexpr bool supports_single_channel(Channel channel) noexcept {
    return supports_channel(channel)||channel==Channel::ssb;
}
constexpr int single_center_bin(Channel channel) noexcept {
    return channel==Channel::ssb?ssb_single_carrier_bin:single_carrier_bin;
}

bool supports_mild_spread_recovery(const ChannelAssumptions&) noexcept;

inline bool has_bank_constellation(const Profile& profile) noexcept {
    return profile.modulation==ModulationFamily::fsk&&profile.fsk_tones==2&&
        profile.fsk_spacing_hz==tone_spacing_hz&&profile.symbol_rate==rate;
}
inline bool matches(const Profile& profile) noexcept {
    return has_bank_constellation(profile)&&profile.fsk_groups==group_count;
}
inline bool matches_single(const Profile& profile) noexcept {
    return has_bank_constellation(profile)&&profile.fsk_groups==1;
}
inline bool matches_ssb(const Profile& profile) noexcept {
    return profile.channel==Channel::ssb&&has_bank_constellation(profile)&&
        (profile.fsk_groups==ssb_group_count||profile.fsk_groups==ssb_dense_group_count);
}
inline bool matches_ssb_dense(const Profile& profile) noexcept {
    return matches_ssb(profile)&&profile.fsk_groups==ssb_dense_group_count;
}
inline bool uses_bank(const Profile& profile) noexcept {
    return matches(profile)||matches_single(profile)||matches_ssb(profile);
}
inline double nominal_carrier_hz(const Profile& p) noexcept {
    return matches(p)?carrier_hz:single_center_bin(p.channel)*bin_hz;
}
inline bool valid_observations(const Profile& profile) noexcept {
    return profile.fsk_observations==1||(profile.fsk_observations==diversity_observations&&
        uses_short_acoustic_waveform(profile)&&matches(profile));
}
constexpr int center_bin(unsigned group) noexcept {
    return carrier_bin+static_cast<int>(group)*center_bin_step-
        static_cast<int>((group_count-1)*center_bin_step/2);
}
constexpr int tone_bin(unsigned group,unsigned label) noexcept {
    return center_bin(group)+(label?2:-2);
}
struct Schedule {
    explicit Schedule(const Profile& p) noexcept : single(matches_single(p)), ssb(matches_ssb(p)),
        observations(p.fsk_observations),
        nonce_diversity(p.channel==Channel::acoustic && p.short_acoustic_waveform && matches(p) && observations==1),
        single_bin(single_center_bin(p.channel)),ssb_groups(ssb?p.fsk_groups:0),
        preamble_extension(with_preamble_reserve(p,training_cells+nonce_size())-training_cells-nonce_size()) {}
    const bool single, ssb;
    const unsigned observations;
    const bool nonce_diversity;
    const int single_bin;
    const unsigned ssb_groups;
    const unsigned preamble_extension;
    bool narrow() const noexcept {return single||ssb;}
    bool diverse() const noexcept {return observations==diversity_observations;}
    unsigned groups() const noexcept {return single?1U:ssb?ssb_groups:group_count;}
    unsigned nonce_observations() const noexcept {return nonce_diversity?bulk_nonce_observations:observations;}
    unsigned nonce_size() const noexcept {
        return single?single_nonce_cells:ssb?detail::extended_waveform_nonce_bits/ssb_groups:
            nonce_observations()*nonce_cells;
    }
    unsigned nonce_bit(unsigned offset,unsigned lane) const noexcept {
        if(single)return offset;
        if(ssb) {
            // Keep each Reed–Solomon byte on one pair so a persistent
            // carrier erasure affects only that pair's share of the codeword.
            const auto byte=offset/nonce_bits_per_byte;
            return (byte*ssb_groups+lane)*nonce_bits_per_byte+offset%nonce_bits_per_byte;
        }
        lane=(lane+diversity_lane_step*(offset/nonce_cells))%group_count;
        offset%=nonce_cells;
        // Within each observation keep each Reed–Solomon byte on one
        // logical lane. Rotate copies across physical lanes before the
        // outer mask. Every eighth logical lane uses its
        // second eight cells for independently masked fill.
        const auto byte=offset/nonce_bits_per_byte;
        if(byte==1&&lane%nonce_lanes_per_block==nonce_lanes_per_block-1)return detail::waveform_nonce_bits;
        const auto index=2*lane-lane/nonce_lanes_per_block+byte;
        return index*nonce_bits_per_byte+offset%nonce_bits_per_byte;
    }
    unsigned training_size() const noexcept {return training_cells+preamble_extension;}
    unsigned first_data() const noexcept {return training_size()+nonce_size();}
    unsigned marker_size() const noexcept {
        return single?single_marker_cells:ssb?ssb_marker_cells*ssb_group_count/ssb_groups:
            diverse()?diverse_timing_cells:timing_cells;
    }
    unsigned data_size() const noexcept {
        return single?single_data_cells:ssb?ssb_data_cells*ssb_group_count/ssb_groups:observations*data_cells;
    }
    std::size_t data_bit(std::size_t data_cell,unsigned lane) const noexcept {
        if(single)return data_cell;
        if(ssb) {
            const auto pair=data_cell/2;
            const auto logical=(lane+pair)%ssb_groups;
            return (pair*2*ssb_groups+2*logical+data_cell%2+1)%physical_interval_bits;
        }
        lane=(lane+diversity_lane_step*(data_cell/(physical_interval_bits/group_count)))%group_count;
        // The line code compares even positions with the preceding odd
        // positions. Keep both labels on one lane in successive cells.
        const auto slot=(data_cell/2)*2*group_count+2*lane+data_cell%2;
        return (slot+1)%physical_interval_bits;
    }
    unsigned cadence_size() const noexcept {return marker_size()+data_size();}
    unsigned interval_cadences() const noexcept {return single?single_cadences_per_interval:cadences_per_interval;}
    unsigned interval_size() const noexcept {return interval_cadences()*cadence_size();}
    unsigned late_timing() const noexcept {return (narrow()?single_late_timing_cell:late_timing_cell)+preamble_extension;}
    int center_step() const noexcept {
        return ssb_groups==ssb_dense_group_count?ssb_dense_center_bin_step:center_bin_step;
    }
    int center(unsigned group) const noexcept {
        if(!narrow())return center_bin(group);
        const auto step=center_step();
        return single_bin+static_cast<int>(group)*step-static_cast<int>((groups()-1)*step/2);
    }
    int tone(unsigned group,unsigned label) const noexcept {return center(group)+(label?2:-2);}
};

class Transmitter {
public:
    Transmitter(Profile,IntervalReader,SymbolObserver,detail::WaveformContext);
    ~Transmitter();
    std::size_t read(std::span<float>);
    std::size_t read_analytic(std::span<std::complex<float>>);
    bool finished() const noexcept;
    std::uint64_t samples_generated() const noexcept;
    std::size_t workspace_bytes() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

class Receiver {
public:
    Receiver(Profile,IntervalSink,SymbolObserver,SymbolObserver,ChannelAssumptions,WaveformSettings,std::stop_token,
             SymbolObserver preamble_observer={},SymbolObserver fsk_scatter={});
    ~Receiver();
    std::size_t consume(std::span<const float>);
    void finish() noexcept;
    const ModemProgress& progress() const noexcept;
    std::size_t workspace_bytes() const noexcept;
    std::optional<std::uint64_t> physical_completion_input_tick() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::fast::fsk::parallel
