#include "dense_cable_apsk.hpp"
#include "datapump/fast/profile.hpp"
#include "acoustic_ofdm.hpp"
#include "burst_erasure.hpp"
#include "fsk_parallel.hpp"
#include "fsk_schedule.hpp"
#include "line_code.hpp"
#include "moving_ofdm_schedule.hpp"
#include "single_carrier_waveform.hpp"
#include "sync_keystream.hpp"
#include <algorithm>
#include <bit>
#include <cmath>

namespace datapump::fast {
namespace {
constexpr double radio_symbol_rate=2400/1.10, radio_carrier_hz=1500, radio_rolloff=.10;
constexpr unsigned fm_marker_spacing=4, ssb_marker_spacing=1, ssb_pilot_spacing=16;
constexpr std::array<FskMode,2> fsk_catalog{{
    {"4-31.25spacing_31.25rate-FSK",4,31.25,fsk::symbol_rate},
    {"2-62.5spacing_31.25rate-FSK",2,62.5,fsk::symbol_rate}
}};
constexpr std::array wide_fsk_catalog{
    fsk_catalog[0],fsk_catalog[1],
    FskMode{fsk::parallel::constellation_id,2,fsk::parallel::tone_spacing_hz,fsk::parallel::rate}
};

void append_framing_identity(Bytes& out,const Profile& p) {
    constexpr std::string_view domain="/constellation-framing/v2";
    out.insert(out.end(),domain.begin(),domain.end());
    out.push_back(static_cast<std::uint8_t>(detail::resolved_line_code(p)));
    out.push_back(static_cast<std::uint8_t>(detail::use_differential_encoding(p)));
    out.push_back(1); // Existing wire identifier for the fixed short frame marker.
    const auto nonce_bits=acoustic_ofdm::nonce_wire_bits(p);
    out.push_back(static_cast<std::uint8_t>(nonce_bits>>8));
    out.push_back(static_cast<std::uint8_t>(nonce_bits));
    if(uses_fast_acoustic_opening(p)) {
        constexpr std::string_view schedule="/compact-acoustic-cycle/v1";
        out.insert(out.end(),schedule.begin(),schedule.end());
    }
    const auto observations=p.acoustic_ofdm?acoustic_ofdm::nonce_observation_count(p):1;
    if(observations>1) {
        constexpr std::string_view schedule="/ofdm-nonce-frequency-observations/v1";
        out.insert(out.end(),schedule.begin(),schedule.end());
        out.push_back(static_cast<std::uint8_t>(observations));
    }
    if(p.burst_parity_cycles) {
        const std::string_view schedule=detail::uses_long_cable_burst(p)?
            "/cable-long-cross-cycle-erasure/v1":"/cross-cycle-erasure/v1";
        out.insert(out.end(),schedule.begin(),schedule.end());
        out.push_back(static_cast<std::uint8_t>(p.burst_data_cycles));
        out.push_back(static_cast<std::uint8_t>(p.burst_parity_cycles));
    }
    if(p.modulation==ModulationFamily::qam&&p.generous_preamble) {
        constexpr std::string_view schedule="/generous-preamble/v1";
        out.insert(out.end(),schedule.begin(),schedule.end());
        out.push_back(static_cast<std::uint8_t>(preamble_reserve_fifths(p)));
    }
    if(p.extended_line_blocks) {
        constexpr std::string_view schedule="/extended-arbitrary-line-blocks/v1";
        out.insert(out.end(),schedule.begin(),schedule.end());
        out.push_back(static_cast<std::uint8_t>(detail::line_label_block_length(p)));
    }
}
}

const std::array<FskMode,2>& fsk_modes() noexcept {return fsk_catalog;}
std::span<const FskMode> fsk_modes(Channel channel) noexcept {
    if(fsk::parallel::supports_single_channel(channel))return wide_fsk_catalog;
    return fsk_catalog;
}
FskMode parse_fsk_mode(std::string_view id) {
    for(const auto& mode:wide_fsk_catalog)if(mode.id==id)return mode;
    if(id==fsk::parallel::mode_id)
        return {id,2,fsk::parallel::tone_spacing_hz,fsk::parallel::rate,fsk::parallel::group_count};
    if(id==fsk::parallel::ssb_mode_id)
        return {id,2,fsk::parallel::tone_spacing_hz,fsk::parallel::rate,fsk::parallel::ssb_group_count};
    if(id==fsk::parallel::ssb_dense_mode_id)
        return {id,2,fsk::parallel::tone_spacing_hz,fsk::parallel::rate,fsk::parallel::ssb_dense_group_count};
    throw Error("Unknown Fast FSK mode");
}
void apply_fsk_mode(Profile& p,std::string_view id) {
    const auto mode=parse_fsk_mode(id);
    const auto wide_binary=mode.symbol_rate==fsk::parallel::rate;
    if(mode.groups==fsk::parallel::group_count&&!fsk::parallel::supports_channel(p.channel))
        throw Error("Fast 125 Hz parallel FSK requires a Speakers/mic profile");
    if((mode.groups==fsk::parallel::ssb_group_count||mode.groups==fsk::parallel::ssb_dense_group_count)&&
       p.channel!=Channel::ssb)
        throw Error("Fast narrowband FSK banks require an SSB profile");
    if(wide_binary&&!fsk::parallel::supports_single_channel(p.channel))
        throw Error("Fast 125 Hz binary FSK requires an SSB or Speakers/mic profile");
    if(mode.groups==fsk::parallel::group_count)p.carrier_hz=fsk::parallel::carrier_hz;
    else if(wide_binary||fsk::parallel::uses_bank(p))
        p.carrier_hz=fsk::parallel::single_center_bin(p.channel)*fsk::parallel::bin_hz;
    p.capacity_mode=true;p.acoustic_ofdm=false;p.compact_convolutional=false;
    p.ofdm_interleaved=false;
    p.ofdm_long_delay=false;
    p.burst_data_cycles=0;
    p.burst_parity_cycles=0;
    p.extended_single_carrier_nonce=false;
    p.extended_line_blocks=false;
    p.modulation=ModulationFamily::fsk;p.fsk_tones=mode.tones;p.fsk_spacing_hz=mode.spacing_hz;
    p.fsk_groups=mode.groups;p.fsk_observations=1;
    p.fsk_minimum_hardware_rate=0;
    p.constellation=4;p.code_rate=CodeRate::half;p.ldpc_frame_bits=1944;p.interleave_depth=1;
    p.symbol_rate=mode.symbol_rate;p.robust=false;
    p.ofdm_training_blocks=16;
    p.marker_spacing_intervals=p.channel==Channel::ssb?ssb_marker_spacing:
        p.channel==Channel::fm?fm_marker_spacing:1;
    p.pilot_spacing_symbols=16;
}
unsigned modulation_bits_per_symbol(const Profile& p) {
    if(p.modulation==ModulationFamily::qam) {
        if(!p.constellation||!std::has_single_bit(p.constellation))throw Error("Invalid Fast QAM order");
        return std::countr_zero(p.constellation);
    }
    if(p.modulation==ModulationFamily::fsk) {
        if(!p.fsk_tones||!std::has_single_bit(p.fsk_tones))throw Error("Invalid Fast FSK tone count");
        return std::countr_zero(p.fsk_tones);
    }
    throw Error("Unknown Fast modulation family");
}

bool standard_ssb_capacity_timing(const Profile& p) noexcept {
    return p.modulation==ModulationFamily::qam && ssb_capacity_framing(p) && !p.acoustic_ofdm && !p.compact_convolutional && !p.robust &&
        p.symbol_rate==radio_symbol_rate &&
        p.carrier_hz==radio_carrier_hz && p.rolloff==radio_rolloff &&
        p.marker_spacing_intervals==ssb_marker_spacing && p.pilot_spacing_symbols==ssb_pilot_spacing;
}

bool supports_short_ssb_frame(const Profile& p) noexcept {
    return (radio_audio_channel(p.channel)&&(detail::uses_local_qam_tracking(p)||
            (p.ofdm_long_delay&&supports_ofdm_long_delay(p)))) ||
        (p.modulation==ModulationFamily::qam && p.constellation==4 && p.code_rate==CodeRate::half &&
            p.interleave_depth==1 && standard_ssb_capacity_timing(p));
}

unsigned minimum_preamble_seconds(const Profile& p) noexcept {
    if(uses_fast_acoustic_opening(p))return 3;
    if(p.modulation==ModulationFamily::fsk||p.extended_training||detail::uses_local_qam_tracking(p)||
       acoustic_ofdm::MovingOfdmSchedule::matches(p))return 40;
    return p.channel==Channel::acoustic_short?3:20;
}
Profile profile(Channel channel) {return capacity_profile(channel);}
Profile capacity_profile(Channel channel) {
    Profile p;p.channel=channel;
    switch(channel) {
    case Channel::wire: break;
    case Channel::ssb:
    case Channel::fm:
        // The radio presets share the 300..2700 Hz audio passband. SSB uses
        // the denser known-symbol cadence selected for fading-channel tests.
        p.constellation=channel==Channel::ssb?4:64;
        p.code_rate=channel==Channel::ssb?CodeRate::half:CodeRate::three_quarters;
        p.interleave_depth=channel==Channel::ssb?1:4;
        if(channel==Channel::ssb)p.ldpc_frame_bits=16200;
        p.symbol_rate=radio_symbol_rate;p.carrier_hz=radio_carrier_hz;p.rolloff=radio_rolloff;p.amplitude=.30;
        p.marker_spacing_intervals=channel==Channel::ssb?ssb_marker_spacing:fm_marker_spacing;
        p.pilot_spacing_symbols=channel==Channel::ssb?ssb_pilot_spacing:64;
        break;
    case Channel::acoustic:
    case Channel::acoustic_short:
        p.acoustic_ofdm=true;
        p.constellation=16;p.code_rate=CodeRate::three_quarters;p.interleave_depth=8;
        p.ofdm_fft_size=32768;p.ofdm_receiver_memory_samples=4096;p.ofdm_pilot_stride=16;
        p.symbol_rate=2000;p.carrier_hz=4000;p.rolloff=.20;p.amplitude=.40;
        p.marker_spacing_intervals=1;p.pilot_spacing_symbols=32;
        if(channel==Channel::acoustic_short) {
            p.ldpc_frame_bits=16200;p.ofdm_training_blocks=6;p.interleave_depth=1;
            p.ofdm_fft_size=8192;p.ofdm_receiver_memory_samples=512;
        }
        break;
    default: throw Error("Unknown fast channel profile");
    }
    return p;
}
std::string_view channel_name(Channel c) {
    switch(c) {
    case Channel::wire:return "wire";
    case Channel::ssb:return "ssb";
    case Channel::fm:return "fm";
    case Channel::acoustic:return "acoustic";
    case Channel::acoustic_short:return "acoustic-short";
    }
    throw Error("Unknown fast channel profile");
}
Channel parse_channel(std::string_view s) {
    for(auto c:{Channel::wire,Channel::ssb,Channel::fm,Channel::acoustic,Channel::acoustic_short})
        if(channel_name(c)==s)return c;
    throw Error("Fast channel must be wire, ssb, fm, acoustic or acoustic-short");
}
double code_rate_value(CodeRate r) {
    switch(r) {
    case CodeRate::half:return .5;
    case CodeRate::two_thirds:return 2./3.;
    case CodeRate::three_quarters:return .75;
    case CodeRate::seven_eighths:return .875;
    case CodeRate::seven_ninths:return 7./9.;
    case CodeRate::five_sixths:return 5./6.;
    case CodeRate::six_sevenths:return 6./7.;
    case CodeRate::eight_ninths:return 8./9.;
    case CodeRate::nine_tenths:return .9;
    }
    throw Error("Unknown fast code rate");
}
std::string_view code_rate_name(CodeRate r) {
    switch(r) {
    case CodeRate::half:return "1/2";
    case CodeRate::two_thirds:return "2/3";
    case CodeRate::three_quarters:return "3/4";
    case CodeRate::seven_eighths:return "7/8";
    case CodeRate::seven_ninths:return "7/9";
    case CodeRate::five_sixths:return "5/6";
    case CodeRate::six_sevenths:return "6/7";
    case CodeRate::eight_ninths:return "8/9";
    case CodeRate::nine_tenths:return "9/10";
    }
    throw Error("Unknown fast code rate");
}
CodeRate parse_code_rate(std::string_view name) {
    for(auto r:{CodeRate::half,CodeRate::two_thirds,CodeRate::three_quarters,CodeRate::seven_eighths,
                CodeRate::seven_ninths,CodeRate::five_sixths,CodeRate::six_sevenths,CodeRate::eight_ninths,CodeRate::nine_tenths})
        if(code_rate_name(r)==name)return r;
    throw Error("Fast code rate must be 1/2, 2/3, 3/4, 7/8, 7/9, 5/6, 6/7, 8/9 or 9/10");
}
bool supports_ofdm_interleaving(const Profile& p) noexcept {
    return p.acoustic_ofdm&&!acoustic_ofdm::MovingOfdmSchedule::matches(p);
}
bool supports_ofdm_long_delay(const Profile& p) noexcept {
    const bool full_band=p.ofdm_low_hz==500.&&p.ofdm_high_hz==18000.;
    if(p.modulation!=ModulationFamily::qam||!p.acoustic_ofdm||
       p.sample_rate!=48000)return false;
    if(acoustic_ofdm::short_radio_long_delay(p)) {
        const bool wider_data=p.ofdm_pilot_stride==4&&!p.ofdm_interleaved;
        const bool qpsk=p.constellation==4&&p.interleave_depth==1&&p.code_rate==CodeRate::half&&
            (p.ofdm_pilot_stride==2||wider_data);
        const bool higher_order=(p.constellation==16||p.constellation==64)&&p.interleave_depth==2&&
            wider_data&&p.code_rate==CodeRate::half;
        const bool full_radio_band=p.ofdm_low_hz==300.&&p.ofdm_high_hz==2700.;
        const bool narrowed_fm_band=p.channel==Channel::fm&&p.ofdm_interleaved&&
            p.ofdm_low_hz>=300.&&p.ofdm_high_hz<=2700.;
        return (qpsk||higher_order)&&p.ofdm_receiver_memory_samples==1024&&
            (full_radio_band||narrowed_fm_band)&&p.ldpc_frame_bits==16200;
    }
    if(p.constellation!=4||p.ofdm_pilot_stride!=2||!p.ofdm_interleaved||p.ofdm_receiver_memory_samples!=4096)
        return false;
    if(p.channel==Channel::ssb)
        return p.ofdm_fft_size==16384&&p.ofdm_low_hz==300.&&p.ofdm_high_hz==2700.&&
            p.code_rate==CodeRate::half&&(p.ldpc_frame_bits==16200||p.ldpc_frame_bits==64800);
    return (p.channel==Channel::acoustic||p.channel==Channel::acoustic_short)&&p.ofdm_fft_size==8192&&
        (full_band||acoustic_ofdm::matches_narrow_long_delay_band(p));
}
void validate(const Profile& p) {
    (void)channel_name(p.channel);(void)code_rate_value(p.code_rate);
    if(p.short_acoustic_waveform&&p.channel!=Channel::acoustic)
        throw Error("Fast Short waveform reuse requires the Bulk acoustic channel");
    if(!p.capacity_mode||p.robust)throw Error("Fast requires the current capacity format");
    if(p.compact_convolutional)throw Error("Fast requires the current LDPC coding format");
    if(detail::resolved_line_code(p)!=LineCode::arbitrary)
        throw Error("Fast requires Arbitrary line coding");
    if(p.differential_encoding!=DifferentialEncoding::automatic&&
       p.differential_encoding!=DifferentialEncoding::enabled&&p.differential_encoding!=DifferentialEncoding::disabled)
        throw Error("Invalid Fast differential encoding choice");
    if(p.timing_marker!=TimingMarker::automatic&&p.timing_marker!=TimingMarker::sync_words)
        throw Error("Fast timing requires constellation sync words");
    if(p.preamble_marker!=EndpointMarker::symbols||p.terminator_marker!=EndpointMarker::symbols)
        throw Error("Fast preamble and terminator require constellation symbols");
    const bool fsk=p.modulation==ModulationFamily::fsk;
    const bool bank=fsk::parallel::uses_bank(p);
    if(p.modulation!=ModulationFamily::qam&&!fsk)throw Error("Unknown Fast modulation family");
    if(p.extended_line_blocks&&(p.channel!=Channel::wire||fsk||p.ldpc_frame_bits!=64800))
        throw Error("Extended Fast line blocks require Audio cable QAM with full LDPC frames");
    if(!fsk::parallel::valid_observations(p))
        throw Error("Fast FSK diversity requires the qualified Short parallel bank schedule");
    if(fsk) {
        if(p.fsk_minimum_hardware_rate!=0&&
           (p.fsk_minimum_hardware_rate<64||p.fsk_minimum_hardware_rate>120000000))
            throw Error("Fast FSK local hardware-rate hint must be zero or 64..120000000 Hz");
        const auto catalog=fsk_modes(p.channel);
        const auto mode=std::find_if(catalog.begin(),catalog.end(),[&](const auto& candidate) {
            return candidate.tones==p.fsk_tones&&candidate.spacing_hz==p.fsk_spacing_hz&&
                candidate.symbol_rate==p.symbol_rate;
        });
        if(mode==catalog.end())
            throw Error("Fast FSK requires one of the fixed catalog modes for this channel");
        if(!bank&&p.fsk_groups!=1)
            throw Error("Fast FSK group count does not fit the selected constellation");
        if(bank) {
            if(fsk::parallel::matches(p)&&!fsk::parallel::supports_channel(p.channel))
                throw Error("Fast 125 Hz parallel FSK requires a Speakers/mic profile");
            const auto carrier=fsk::parallel::nominal_carrier_hz(p);
            if(p.sample_rate!=fsk::parallel::audio_rate||p.carrier_hz!=carrier||
               p.marker_spacing_intervals!=1||p.pilot_spacing_symbols!=fsk::parallel::data_cells||
               (p.fsk_minimum_hardware_rate!=0&&p.fsk_minimum_hardware_rate!=fsk::parallel::audio_rate))
                throw Error("Fast 125 Hz binary FSK requires its fixed 48 kHz channel geometry");
        } else if((p.channel==Channel::acoustic||p.channel==Channel::acoustic_short)&&
                  p.carrier_hz!=fsk::active::acoustic_center_hz)
            throw Error("Fast acoustic FSK requires its nominal 4000 Hz carrier");
        const auto max_depth=p.channel==Channel::acoustic&&fsk::parallel::matches(p)?4U:1U;
        if(!p.capacity_mode||p.acoustic_ofdm||p.compact_convolutional||p.robust||p.constellation!=4||
           p.ldpc_frame_bits!=1944||p.code_rate!=CodeRate::half||p.interleave_depth>max_depth)
            throw Error("Fast FSK requires its 1944-bit half-rate LDPC source-bootstrap format and an admitted depth");
    }
    if(ssb_capacity_framing(p)&&p.marker_spacing_intervals!=1)
        throw Error("SSB capacity requires its configured marker every interval");
    if(p.ofdm_interleaved&&!supports_ofdm_interleaving(p))
        throw Error("OFDM time/frequency interleaving requires the ordinary OFDM schedule");
    if(p.ofdm_long_delay&&!supports_ofdm_long_delay(p))
        throw Error("Fast long-delay OFDM requires a supported dense 4-QAM geometry");
    if(p.acoustic_ofdm) {
        if(!p.capacity_mode||(p.channel!=Channel::wire&&p.channel!=Channel::fm&&
           p.channel!=Channel::acoustic&&p.channel!=Channel::acoustic_short&&
           !(p.channel==Channel::ssb&&p.ofdm_long_delay)&&
           !(acoustic_ofdm::stationary_radio_geometry(p)&&p.ofdm_receiver_memory_samples==4096)))
            throw Error("OFDM requires a supported cable, SSB, FM or acoustic capacity geometry");
        if(p.sample_rate!=48000)
            throw Error("Acoustic OFDM currently requires 48000 Hz processing audio");
        using Moving=acoustic_ofdm::MovingOfdmSchedule;
        const auto short_transform=Moving::matches(p);
        if(short_transform && ((p.channel!=Channel::acoustic&&p.channel!=Channel::acoustic_short)||
           p.constellation!=4||p.ofdm_receiver_memory_samples!=Moving::delay_support||
           p.ofdm_pilot_stride!=2||p.ofdm_low_hz!=500.||
           p.ofdm_high_hz!=18000.))
            throw Error("Fast moving acoustic OFDM requires its fixed 4-QAM passband and delay support");
        if(!short_transform&&(!std::has_single_bit(p.ofdm_fft_size)||p.ofdm_fft_size<2048||p.ofdm_fft_size>32768||
           p.ofdm_receiver_memory_samples<256||p.ofdm_receiver_memory_samples>p.ofdm_fft_size))
            throw Error("Invalid acoustic OFDM FFT or receiver equalizer memory");
        if(p.ofdm_pilot_stride<2||p.ofdm_pilot_stride>32)
            throw Error("Acoustic OFDM pilot stride must be 2..32");
        // The stationary cable comb's 512-bin floor still supplies its
        // independent calibration and verification bins below 1 kHz.
        const bool narrow_cable=p.channel==Channel::wire&&p.constellation==4&&
            p.code_rate==CodeRate::half&&p.ofdm_fft_size==32768&&
            p.ofdm_receiver_memory_samples==4096;
        if(!std::isfinite(p.ofdm_low_hz)||!std::isfinite(p.ofdm_high_hz)||p.ofdm_low_hz<100||
           p.ofdm_high_hz>20000||p.ofdm_high_hz<=p.ofdm_low_hz||
           (!narrow_cable&&p.ofdm_high_hz-p.ofdm_low_hz<1000))
            throw Error("Invalid acoustic OFDM passband");
        const auto active_bins=std::floor(p.ofdm_high_hz*p.ofdm_fft_size/p.sample_rate)-
            std::ceil(p.ofdm_low_hz*p.ofdm_fft_size/p.sample_rate)+1.;
        if(acoustic_ofdm::short_radio_long_delay(p)&&active_bins<acoustic_ofdm::short_radio_minimum_active_bins)
            throw Error("Fast narrow radio OFDM has insufficient held marker and calibration tones");
        if(!short_transform&&!acoustic_ofdm::short_radio_long_delay(p)&&
           active_bins<512)
            throw Error("Acoustic OFDM requires at least 512 active frequency bins");
    }
    if(p.ofdm_training_blocks!=16 && (!uses_short_acoustic_waveform(p)||
       !p.acoustic_ofdm||p.ofdm_training_blocks<6||p.ofdm_training_blocks>16))
        throw Error("Short acoustic OFDM training must use 6..16 blocks");
    if(p.ldpc_frame_bits!=64800) {
        const bool short_ssb=p.ldpc_frame_bits==16200&&supports_short_ssb_frame(p);
        const bool short_acoustic=uses_short_acoustic_waveform(p) && p.capacity_mode &&
            (p.ldpc_frame_bits==16200 || small_ldpc_frame(p.ldpc_frame_bits));
        const bool short_fsk=fsk&&source_bootstrap_framing(p)&&p.ldpc_frame_bits==1944;
        if(!short_ssb&&!short_acoustic&&!short_fsk&&!uses_compact_cabled_qam(p)&&!detail::uses_local_qam_tracking(p))
            throw Error("Short LDPC frames require compact QAM, acoustic-short capacity, FSK source-bootstrap, or fixed 16200-bit local QAM geometry");
    }
    if(p.ldpc_frame_bits!=64800&&p.code_rate!=CodeRate::half&&
       p.code_rate!=CodeRate::two_thirds&&p.code_rate!=CodeRate::three_quarters)
        throw Error("Short Fast LDPC rate must be 1/2, 2/3 or 3/4");
    const bool apsk=uses_cable_apsk(p);
    if(apsk) {
        const auto shape=cable_apsk_shape(p);
        const bool lower_order=(p.constellation==(1u<<13)&&shape==CableApskShape::t10&&p.code_rate==CodeRate::five_sixths)||
            ((p.constellation==(1u<<16)||p.constellation==(1u<<19))&&shape==CableApskShape::t16&&
             p.code_rate==CodeRate::six_sevenths)||
            (p.constellation==(1u<<18)&&shape==CableApskShape::t16&&p.code_rate==CodeRate::eight_ninths);
        const bool high_order=p.constellation==cable_apsk_order&&shape==CableApskShape::t23&&
            (p.code_rate==CodeRate::five_sixths||p.code_rate==CodeRate::six_sevenths)&&!p.generous_preamble;
        const auto repair_rows=high_order&&p.code_rate==CodeRate::six_sevenths?
            detail::dense_apsk_burst_parity_cycles:3U;
        if((!lower_order&&!high_order)||!detail::uses_dense_cable_qam(p)||p.interleave_depth!=16||
           p.marker_spacing_intervals!=dense_cable_marker_spacing||p.pilot_spacing_symbols!=256||
           p.burst_data_cycles!=255||p.burst_parity_cycles!=repair_rows||p.extended_training||
           !detail::use_differential_encoding(p)||p.ofdm_training_blocks!=16||p.carrier_hz!=9075.||
           p.rolloff!=.02||p.symbol_rate!=detail::dense_cable_apsk::symbol_rate)
            throw Error("Fast APSK requires a qualified single-carrier Audio cable waveform");
    }
    if(!apsk&&!fsk&&(p.constellation<4||p.constellation>4194304||!std::has_single_bit(p.constellation)||std::countr_zero(p.constellation)%2))
        throw Error("Fast QAM order must be a power of four from 4 through 4194304");
    if(p.code_rate==CodeRate::five_sixths&&(p.channel!=Channel::wire||p.acoustic_ofdm))
        throw Error("Fast rate-5/6 LDPC requires single-carrier Audio cable");
    if(p.code_rate==CodeRate::six_sevenths&&!detail::uses_dense_cable_qam(p))
        throw Error("Fast punctured rate-6/7 LDPC requires dense single-carrier Audio cable");
    if(p.code_rate!=CodeRate::half&&p.code_rate!=CodeRate::two_thirds&&p.code_rate!=CodeRate::three_quarters&&
       p.code_rate!=CodeRate::seven_ninths&&p.code_rate!=CodeRate::five_sixths&&p.code_rate!=CodeRate::six_sevenths&&
       p.code_rate!=CodeRate::eight_ninths&&p.code_rate!=CodeRate::nine_tenths)
        throw Error("Fast capacity LDPC rate must be 1/2, 2/3, 3/4, 7/9, 5/6, 6/7, 8/9 or 9/10");
    if(!p.interleave_depth||p.interleave_depth>16)throw Error("Fast LDPC interleave depth must be 1..16");
    const auto burst_geometry=detail::supports_extended_single_carrier_nonce(p)||
        (p.channel==Channel::wire&&p.ldpc_frame_bits==64800)||
        (radio_audio_channel(p.channel)&&(p.ldpc_frame_bits==64800||p.ldpc_frame_bits==16200));
    const auto max_burst_data=p.channel==Channel::wire?
        detail::max_burst_data_cycles:detail::max_standard_burst_data_cycles;
    const auto max_burst_parity=apsk?detail::dense_apsk_burst_parity_cycles:detail::max_burst_parity_cycles;
    if((p.burst_data_cycles||p.burst_parity_cycles)&&
       (!burst_geometry||!p.capacity_mode||p.modulation!=ModulationFamily::qam||
        !p.burst_data_cycles||p.burst_data_cycles>max_burst_data||
        !p.burst_parity_cycles||p.burst_parity_cycles>max_burst_parity))
        throw Error("Fast cross-cycle erasure protection requires cable with full LDPC frames (1..255 data cycles), radio QAM with full or short LDPC frames, or narrow Bulk acoustic QAM (both 1..32 data cycles), and 1..4 parity cycles or the fixed eight-row cable APSK reserve");
    if(small_ldpc_frame(p.ldpc_frame_bits)) {
        if(!p.acoustic_ofdm&&!fsk&&p.constellation!=4)throw Error("Small LDPC single carrier requires 4-QAM");
        const auto k=p.code_rate==CodeRate::half?p.ldpc_frame_bits/2:
            p.code_rate==CodeRate::two_thirds?p.ldpc_frame_bits*2/3:p.ldpc_frame_bits*3/4;
        if((k/8)*p.interleave_depth<80)throw Error("Small LDPC cycle cannot hold the fixed bootstrap and source protection");
    }
    if(!p.marker_spacing_intervals||(p.marker_spacing_intervals>16&&
       !(p.marker_spacing_intervals==dense_cable_marker_spacing&&detail::uses_dense_cable_qam(p))))
        throw Error("Fast marker spacing must be 1..16 intervals, or 64 for dense single-carrier Audio cable");
    if(p.pilot_spacing_symbols<16||p.pilot_spacing_symbols>1024)
        throw Error("Fast pilot spacing must be 16..1024 symbols");
    if(p.sample_rate<44100||p.sample_rate>192000)
        throw Error("Fast sample rate must be 44100..192000 Hz");
    if(!std::isfinite(p.symbol_rate)||p.symbol_rate<1.||
       p.symbol_rate>p.sample_rate/detail::minimum_single_carrier_samples_per_symbol(p))
        throw Error("Invalid fast symbol rate");
    // Bound the 2048-symbol fit to 32 seconds. The stationary compact
    // receiver uses a separate 1024-symbol fit at 31.25 symbols/s.
    if(!fsk&&!p.acoustic_ofdm&&p.symbol_rate<64.&&
       !(p.symbol_rate==detail::slow_compact_qam_baud&&detail::supports_slow_compact_qam(p))&&
       !detail::uses_slowest_compact_qam(p))
        throw Error("Fast coherent single-carrier rates below 64 symbols/s require a supported stationary compact 4-QAM geometry");
    if(!std::isfinite(p.rolloff)||p.rolloff<.02||p.rolloff>.5)
        throw Error("Fast RRC rolloff is outside the selected format's range");
    const auto half=fsk?(p.fsk_tones-1)*p.fsk_spacing_hz/2:p.symbol_rate*(1+p.rolloff)/2;
    if(fsk&&(p.channel==Channel::ssb||p.channel==Channel::fm)&&
       (p.carrier_hz-half<300||p.carrier_hz+half>2700))
        throw Error("Fast FSK tone bank does not fit the 2.4 kHz radio channel");
    if(!std::isfinite(p.carrier_hz)||p.carrier_hz-half<50||p.carrier_hz+half>p.sample_rate*.45)
        throw Error("Fast waveform does not fit the selected sample rate");
    if(!std::isfinite(p.amplitude)||p.amplitude<=0||p.amplitude>.8)
        throw Error("Fast output amplitude must be greater than zero and at most 0.8");
}
Bytes profile_id(const Profile& p) {
    validate(p);
    if(p.modulation==ModulationFamily::fsk) {
        Bytes out{'d','a','t','a','p','u','m','p','/','f','a','s','t','/','f','s','k','/','v','7'};
        const auto append=[&](std::uint64_t n) {for(int i=7;i>=0;--i)out.push_back(static_cast<std::uint8_t>(n>>(i*8)));};
        const auto append_text=[&](std::string_view text) {
            append(text.size());out.insert(out.end(),text.begin(),text.end());
        };
        const bool bank=fsk::parallel::uses_bank(p);
        const fsk::parallel::Schedule schedule(p);
        if(bank) {
            std::string_view identity="datapump/fast/fsk/parallel/v2";
            if(schedule.single)identity="datapump/fast/fsk/single-125/v1";
            else if(schedule.ssb)identity="datapump/fast/fsk/ssb-four-125/v1";
            else if(p.fsk_observations>1)identity="datapump/fast/fsk/parallel/v3";
            else if(schedule.nonce_diversity)identity="datapump/fast/fsk/parallel/v4";
            out.assign(identity.begin(),identity.end());
        }
        // Bind the public native-audio floor and nominal logical processing
        // rate. Peers must agree on the latter; hardware converter rates and
        // clocks remain local. Local floor hints cannot relax the baseline.
        append(bank?fsk::parallel::audio_rate:fsk_public_minimum_hardware_rate);
        append(p.sample_rate);
        append(static_cast<unsigned>(waveform_channel(p)));append(p.fsk_tones);
        append(std::bit_cast<std::uint64_t>(p.fsk_spacing_hz));
        append(std::bit_cast<std::uint64_t>(p.symbol_rate));
        append(std::bit_cast<std::uint64_t>(p.carrier_hz));
        append(static_cast<unsigned>(p.code_rate));append(p.ldpc_frame_bits);append(p.interleave_depth);
        append(physical_interval_bits);
        if(bank) {
            append(schedule.groups());
            append(schedule.single?0:schedule.center_step());
            append(fsk::parallel::observation_samples);
            append(fsk::parallel::cell_samples);
            append(fsk::parallel::identity_leading_samples);
            append(schedule.training_size());
            append(schedule.nonce_size());
            append(schedule.interval_cadences());
            append(schedule.marker_size());
            append(schedule.data_size());
            append(schedule.marker_size());
            append_text("DataPump/Fast/ParallelFSK/addressed-absolute-cell-and-group/v1");
            append_text("DataPump/Fast/ParallelFSK/continuous-phase-with-burst-edge-tapers/v1");
            if(p.fsk_observations>1)append(p.fsk_observations);
            append(std::bit_cast<std::uint64_t>(fsk::parallel::edge_ramp_seconds));
            for(unsigned group=0;group<schedule.groups();++group)
                for(unsigned label=0;label<p.fsk_tones;++label)
                    append(schedule.tone(group,label));
        } else {
            append(fsk::active_settling_symbols);append(fsk::active_practice_groups(p));
            append(fsk::active_opening_symbols);
            append(fsk::active_group_symbols-fsk::data_per_group);
            append(fsk::data_per_group);
            append(fsk::active_terminal_tone_symbols);
            append_text("DataPump/Fast/FSK/addressed-constellation-labels/v1");
            append(std::bit_cast<std::uint64_t>(fsk::ramp_seconds));
            append_text("DataPump/Fast/FSK/continuous-phase/v1");
            append_text("DataPump/Fast/FSK/absolute-symbol-clock-4-over-125-seconds/v1");
            append_text("DataPump/Fast/FSK/tone-centers-symmetric-about-carrier/v1");
            append_text("DataPump/Fast/FSK/no-frequency-transition-ramp/v1");
            append_text("DataPump/Fast/FSK/active-leading-and-terminal-amplitude-ramp/v1");
            append_text("DataPump/Fast/FSK/MSB-first-reflected-gray-label/v1");
            // Bind the actual tone-to-label table.
            for(unsigned tone=0;tone<p.fsk_tones;++tone)
                out.push_back(static_cast<std::uint8_t>(fsk::tone_to_label(tone)));
        }
        // Preserve the frozen profile identifier used for public framing and
        // PHY acquisition. The private codec versions its bootstrap separately.
        append_text("DataPump/fast/short-source/v1");
        append_text("DataPump/fast/short-source/v1/first-cycle-salt-prefix-and-group");
        append_text("DataPump/fast/short-source/v1/public/group");
        append_text("DataPump/fast/capacity/v3/private/cbc");
        append_text("DataPump/fast/capacity/v3/private/bootstrap-credential");
        append_text("DataPump/fast/capacity/v3/private/ciphertext-area-check");
        append_text("DataPump/fast/capacity/v3/private/source-mac");
        append(1); // Fixed per-area source flag width.
        append(32); // Salt.
        append(32); // Public check and private whole-source MAC.
        append(16); // Private IV.
        append(16); // Private area check.
        append(16); // Private bootstrap credential.
        append_framing_identity(out,p);
        return out;
    }
    Bytes out{'d','a','t','a','p','u','m','p','/','f','a','s','t','/','v','1'};
    out.reserve(216); // The complete fixed local context is smaller than this.
    out.back()=p.acoustic_ofdm?'9':ssb_capacity_framing(p)?'7':'8';
    if(source_bootstrap_framing(p)) {
        constexpr std::string_view context="/source-bootstrap/v1";
        out.insert(out.end(),context.begin(),context.end());
    }
    const auto append=[&](std::uint64_t n) {for(int i=7;i>=0;--i)out.push_back(static_cast<std::uint8_t>(n>>(i*8)));};
    append(static_cast<unsigned>(waveform_channel(p)));append(p.constellation);
    append(static_cast<unsigned>(p.code_rate));append(0);append(p.interleave_depth);
    append(minimum_preamble_seconds(p));
    if(p.ldpc_frame_bits!=64800||p.ofdm_training_blocks!=16) {
        out.insert(out.end(),{'/','s','h','o','r','t','/','v','1'});
        append(p.ldpc_frame_bits);append(p.ofdm_training_blocks);
    }
    if(p.acoustic_ofdm) {
        // Receiver memory is local. It does not change the emitted blocks.
        out.insert(out.end(),{'/','o','f','d','m','/','v','4'});
        append(p.sample_rate);append(p.ofdm_fft_size);append(p.ofdm_pilot_stride);
        append(std::bit_cast<std::uint64_t>(p.ofdm_low_hz));
        append(std::bit_cast<std::uint64_t>(p.ofdm_high_hz));
        if(p.channel==Channel::wire||(p.channel==Channel::fm&&acoustic_ofdm::stationary_radio_geometry(p))) {
            constexpr std::string_view verification="/staggered-held-timing/v1";
            out.insert(out.end(),verification.begin(),verification.end());
        }
        if(p.ofdm_interleaved) {
            constexpr std::string_view loading="/time-frequency-diversity/v1";
            out.insert(out.end(),loading.begin(),loading.end());
        }
        if(p.ofdm_long_delay) {
            constexpr std::string_view schedule="/long-delay-ofdm/v3";
            out.insert(out.end(),schedule.begin(),schedule.end());
            if(radio_audio_channel(p.channel)) {
                constexpr std::string_view mapping="/split-nonce/v1";
                out.insert(out.end(),mapping.begin(),mapping.end());
            }
        }
        append_framing_identity(out,p);
        return out;
    }
    // Device sample rate and local output level are not peer wire geometry.
    append(std::bit_cast<std::uint64_t>(p.symbol_rate));
    append(std::bit_cast<std::uint64_t>(p.carrier_hz));
    append(std::bit_cast<std::uint64_t>(p.rolloff));
    append(p.marker_spacing_intervals);
    append(sync_symbols);
    append(p.pilot_spacing_symbols);
    if(detail::single_carrier_nonce_bits(p)==detail::extended_waveform_nonce_bits) {
        constexpr std::string_view nonce_version="/single-carrier-extended-nonce/v1";
        out.insert(out.end(),nonce_version.begin(),nonce_version.end());
    }
    append(detail::capacity_data_pilot_symbols(p));
    if(const auto period=detail::capacity_data_pilot_period(p);period>1)append(period);
    append_framing_identity(out,p);
    if(uses_cable_apsk(p)) {
        const auto shape=cable_apsk_shape(p);
        if(p.constellation==cable_apsk_order&&shape==CableApskShape::t23) {
            constexpr std::string_view geometry="/experimental-apsk24-outer-ring-t23/v1";
            out.insert(out.end(),geometry.begin(),geometry.end());
        } else {
            constexpr std::string_view geometry="/cable-apsk-ring/v1";
            out.insert(out.end(),geometry.begin(),geometry.end());
            out.push_back(static_cast<std::uint8_t>(shape));
        }
    }
    return out;
}
double gross_bitrate(const Profile& p) {
    validate(p);
    if(p.acoustic_ofdm)return acoustic_ofdm::gross_bitrate(p);
    const auto groups=p.modulation==ModulationFamily::fsk?p.fsk_groups:1U;
    return p.symbol_rate*modulation_bits_per_symbol(p)*groups;
}
double occupied_lower_hz(const Profile& p) {
    validate(p);
    if(p.acoustic_ofdm)return acoustic_ofdm::occupied_lower(p);
    if(fsk::parallel::uses_bank(p))
        return fsk::parallel::Schedule(p).tone(0,0)*fsk::parallel::bin_hz;
    return p.carrier_hz-(p.modulation==ModulationFamily::fsk?(p.fsk_tones-1)*p.fsk_spacing_hz/2:p.symbol_rate*(1+p.rolloff)/2);
}
double occupied_upper_hz(const Profile& p) {
    validate(p);
    if(p.acoustic_ofdm)return acoustic_ofdm::occupied_upper(p);
    if(fsk::parallel::uses_bank(p)) {
        const fsk::parallel::Schedule schedule(p);
        return schedule.tone(schedule.groups()-1,1)*fsk::parallel::bin_hz;
    }
    return p.carrier_hz+(p.modulation==ModulationFamily::fsk?(p.fsk_tones-1)*p.fsk_spacing_hz/2:p.symbol_rate*(1+p.rolloff)/2);
}
double occupied_bandwidth_hz(const Profile& p) {return occupied_upper_hz(p)-occupied_lower_hz(p);}
}
