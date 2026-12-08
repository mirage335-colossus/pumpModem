#include "datapump/fast/preset.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/session.hpp"
#include "acoustic_ofdm.hpp"
#include "burst_erasure.hpp"
#include "dense_cable_apsk.hpp"
#include "fsk_active_receiver.hpp"
#include "fsk_active_startup.hpp"
#include "fsk_compatibility.hpp"
#include "fsk_parallel.hpp"
#include "fsk_schedule.hpp"
#include "moving_ofdm_schedule.hpp"
#include "qam_spread_bounds.hpp"
#include "single_carrier_waveform.hpp"
#include "ssb_receiver.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <sstream>
#include <utility>

namespace datapump::fast {
// The smallest valid OFDM map has 512 active bins. A 0.01 dB margin exceeds
// the worst one-bin bandwidth quantization step (about 0.0085 dB there).
constexpr double marker_bin_quantization_margin_db=.01;
SnrReferenceBand expected_snr_reference_band(Channel channel) {
    switch(channel) {
    case Channel::wire:return {350,17800};
    case Channel::acoustic:case Channel::acoustic_short:return {500,18000};
    case Channel::ssb:case Channel::fm:return {300,2700};
    }
    throw Error("Unknown Fast SNR channel");
}
namespace {
constexpr double tracked_qpsk_minimum_snr_db=20.,tracked_qam16_minimum_snr_db=26.;
constexpr double nominal_acoustic_snr_db=13.;
constexpr double strong_acoustic_snr_db=20.;
constexpr double short_room_snr_db=22.;
constexpr double bulk_room_snr_db=25.;
constexpr double dense_wire_reference_snr_db=62.;
constexpr double wire_twenty_bit_snr_db=65.;
constexpr double tested_wire_snr_db=70.;
constexpr double wire_reference_amplitude=.126;
constexpr double tested_ssb_snr_db=62.,nominal_ssb_snr_db=20.;
constexpr double tested_fm_snr_db=62.,nominal_fm_snr_db=20.;
constexpr unsigned tested_wire_qam_order=4194304;
constexpr unsigned tested_wire_ofdm_order=4096;
constexpr unsigned wire_dense_ofdm_order=16384;
struct CableApskChoice {
    unsigned width;
    CableApskShape shape;
    CodeRate rate;
    double amplitude,minimum_snr;
};
// Full-band cable receiver limits at the reference noise bandwidth, using
// matched playback crest and both directions of the modeled clock error.
constexpr std::array generous_cable_apsk_choices{
    CableApskChoice{13,CableApskShape::t10,CodeRate::five_sixths,.12777,35.93},
    CableApskChoice{16,CableApskShape::t16,CodeRate::six_sevenths,.125,45.29},
    CableApskChoice{18,CableApskShape::t16,CodeRate::eight_ninths,.12558,51.84},
    CableApskChoice{19,CableApskShape::t16,CodeRate::six_sevenths,.12499,53.66}};
// 4096-QAM survived the flat cable but lost a cycle in a 20% notch
// holdout. The 1024-point constellation passed the same impaired input model.
constexpr unsigned wire_qam_order_with_carrier_loss=1024;
constexpr unsigned ssb_qam_order_with_carrier_loss=1024;
constexpr double acoustic_spread_reserve=1.2;
constexpr double fast_acoustic_opening_delay_ms=35.;
struct SsbOfdmChoice {
    unsigned observations;
    unsigned pilot_stride=2;
    unsigned constellation=4;
};
constexpr std::array ssb_short_ofdm_choices{
    SsbOfdmChoice{1,4,64},SsbOfdmChoice{1,4,16},SsbOfdmChoice{1,4},SsbOfdmChoice{1},SsbOfdmChoice{2}};
bool acoustic_channel(Channel c) {return c==Channel::acoustic||c==Channel::acoustic_short;}
double maximum_expected_snr(Channel c) {
    switch(c) {
    case Channel::wire:return tested_wire_snr_db;
    case Channel::acoustic:case Channel::acoustic_short:return 30;
    case Channel::ssb:return tested_ssb_snr_db;
    case Channel::fm:return tested_fm_snr_db;
    }
    throw Error("Unknown Fast SNR channel");
}
double minimum_expected_snr(Channel c) {
    // Extending the strong SSB declarations retains its existing lower guard.
    if(acoustic_channel(c))return nominal_acoustic_snr_db-40.;
    if(c==Channel::wire)return 25.;
    if(c==Channel::ssb)return -20.;
    if(c==Channel::fm)return -30.;
    return maximum_expected_snr(c)-40.;
}
double reference_bandwidth(Channel c) {
    return expected_snr_reference_band(c).bandwidth_hz();
}
double gaussian_capacity(double bandwidth_hz,double cn0_db_hz) {
    return bandwidth_hz*std::log1p(std::pow(10.,cn0_db_hz/10.)/bandwidth_hz)/std::numbers::ln2;
}
double tracked_qam_minimum_cn0(unsigned constellation) {
    return (constellation==16?tracked_qam16_minimum_snr_db:tracked_qpsk_minimum_snr_db)+
        10.*std::log10(reference_bandwidth(Channel::ssb));
}
bool meets_cn0_floor(double cn0,double minimum) {
    return cn0>=minimum-16.*std::numeric_limits<double>::epsilon()*minimum;
}
bool meets_tracked_qam_floor(unsigned constellation,double cn0) {
    return meets_cn0_floor(cn0,tracked_qam_minimum_cn0(constellation));
}
double source_information_rate(const Profile& p) {
    // Each physical row must meet its own decoder's information-rate bound.
    // Later repair rows reserve a burst, but do not lower the rate of the
    // inner code. Keep the public geometry selected for those source rows.
    const auto coding_cycle=cycle_intervals(p);
    const auto cadence=p.acoustic_ofdm?coding_cycle:
        std::lcm(coding_cycle,static_cast<std::size_t>(p.marker_spacing_intervals));
    const auto samples=transmission_samples(p,2*cadence)-transmission_samples(p,cadence);
    if(!samples)throw Error("Fast coding cycle has zero duration");
    const auto cycles=cadence/coding_cycle;
    return 8.*capacity_source_bytes_per_cycle(p,false)*cycles*p.sample_rate/samples;
}
double delivered_source_rate(const Profile& p) {
    return p.burst_parity_cycles?estimate_transmission(p,false,50'000'000).source_bps:source_information_rate(p);
}
double minimum_qam_cycle_seconds(const Profile& p) {
    const auto intervals=cycle_intervals(p);
    if(p.acoustic_ofdm)
        return double(transmission_samples(p,2*intervals)-transmission_samples(p,intervals))/p.sample_rate;
    // Markers use the absolute interval ordinal. A cycle with a partial
    // marker period may have one fewer marker than the first cycle.
    const detail::SingleCarrierSchedule schedule(p);
    const auto payload=schedule.interval_symbols(0)-schedule.marker_symbols(0);
    const auto pilots=schedule.pilot_period()>1?intervals/schedule.pilot_period()*schedule.pilot_count:0;
    return (intervals*payload+pilots+(intervals/schedule.marker_cadence)*schedule.marker_symbols(0))/p.symbol_rate;
}
Profile burst_protected_profile(Profile p) {
    p.burst_data_cycles=0;
    p.burst_parity_cycles=0;
    if(!p.capacity_mode||p.modulation!=ModulationFamily::qam)return p;
    const bool wire=p.channel==Channel::wire&&p.ldpc_frame_bits==64800;
    const bool single_observation=acoustic_ofdm::short_radio_long_delay(p)&&!p.ofdm_interleaved;
    const bool single_observation_ssb=p.channel==Channel::ssb&&single_observation;
    const bool ssb=p.channel==Channel::ssb&&(!p.ofdm_long_delay||single_observation_ssb)&&
        (p.ldpc_frame_bits==64800||p.ldpc_frame_bits==16200);
    const bool fm=p.channel==Channel::fm&&p.acoustic_ofdm&&(!p.ofdm_long_delay||single_observation);
    if(!wire&&!ssb&&!fm)return p;
    constexpr double wire_outage_seconds=4.5; // Three seconds plus recovery at scheduled markers.
    constexpr double fm_outage_seconds=.5;
    // SSB sends the short timing marker on every interval. Budget two
    // intervals for reacquisition and confirmation after an interrupted one.
    const auto outage_seconds=fm?fm_outage_seconds+2.*p.ofdm_fft_size/p.sample_rate:!ssb?wire_outage_seconds:p.acoustic_ofdm?
        3.+2.*p.ofdm_fft_size/p.sample_rate:
        3.+2.*detail::SingleCarrierSchedule(p).interval_symbols(0)/p.symbol_rate;
    constexpr double ssb_row_seconds=120.;
    constexpr double inner_protection_seconds=60.;
    auto seconds=minimum_qam_cycle_seconds(p);
    while(wire&&seconds<outage_seconds/(detail::max_burst_parity_cycles-1)&&p.interleave_depth<16) {
        ++p.interleave_depth;
        seconds=minimum_qam_cycle_seconds(p);
    }
    // Avoid stretching a weak flat SSB row past the whole DATA target.
    // Once the full-length code alone spans this period, extra inner
    // frames would delay repair without increasing the erasure reserve.
    while(ssb&&p.ldpc_frame_bits==64800&&p.interleave_depth>1&&seconds>ssb_row_seconds) {
        p.interleave_depth/=2;
        seconds=minimum_qam_cycle_seconds(p);
    }
    // The slow tracked SSB 4-QAM rows and slow Wire rows cover the
    // interruption with their inner code. In the supported SSB geometry,
    // a three-second outage occupies at most 5% of the row. Two additional
    // outer repair rows would add minutes to a short transfer.
    const bool slow_tracked_ssb=ssb&&!p.acoustic_ofdm&&p.constellation==4&&
        p.ldpc_frame_bits==16200&&p.pilot_spacing_symbols==16&&
        detail::uses_local_qam_tracking(p);
    if((wire||slow_tracked_ssb)&&seconds>=inner_protection_seconds)return p;
    // A burst that lands between area boundaries can damage each partly
    // overlapping area, including the last one during tracking recovery.
    // Reserve one more row for ordinary fade errors on the qualified
    // 64-QAM diffuse waveform. A long notched holdout lost three rows.
    const auto fade_reserve=single_observation&&p.constellation==64?1U:0U;
    const auto parity=static_cast<unsigned>(std::ceil(outage_seconds/seconds))+1+fade_reserve;
    if(parity>detail::max_burst_parity_cycles)
        throw Error("The Fast coding cycle is too short for the configured interruption reserve");
    if(wire&&p.extended_line_blocks) {
        auto bulk=p;
        bulk.burst_data_cycles=detail::max_burst_data_cycles;
        bulk.burst_parity_cycles=1;
        // Leave whole rows for bootstrap and final authentication. This
        // fixed group can cover every file through the short-file cutoff.
        if((bulk.burst_data_cycles-2)*capacity_source_bytes_per_cycle(bulk,true)>=
           detail::cable_burst_threshold_bytes) {
            const auto protected_rows=std::ceil(outage_seconds/minimum_qam_cycle_seconds(bulk))+1;
            if(protected_rows<=detail::max_burst_parity_cycles) {
                bulk.burst_parity_cycles=static_cast<unsigned>(protected_rows);
                return bulk;
            }
        }
    }
    // Amortize repair for sustained SSB when the inner rows already arrive
    // at least twice per 120-second group. Keep the shorter collection time
    // on the slow paths, where even a single extra row can take minutes.
    // FM has the same bulk priority, with a half-second disturbance budget
    // and two tiles to regain the tracked sample origin.
    // A long, full-band cable transfer can amortize the same interruption
    // reserve over more bytes. Keep three repairs even when two long rows
    // cover 4.5 seconds, leaving an additional erasure for ordinary noise.
    const bool bulk_wire=wire&&p.extended_line_blocks;
    const auto target_data_seconds=ssb||fm?
        (seconds<=ssb_row_seconds/2.?2.*ssb_row_seconds:ssb_row_seconds):bulk_wire?120.:42.;
    p.burst_data_cycles=std::min(detail::max_standard_burst_data_cycles,
        static_cast<unsigned>(std::ceil(target_data_seconds/seconds)));
    p.burst_parity_cycles=bulk_wire?std::max(3U,parity):parity;
    return p;
}
double marker_esn0_db(const Profile& p,double cn0_db_hz) {
    if(p.acoustic_ofdm) {
        // Include every active marker, tracking and data bin. The physical
        // symbol duration is the full transform interval.
        const auto first=std::ceil(p.ofdm_low_hz*p.ofdm_fft_size/p.sample_rate);
        const auto last=std::floor(p.ofdm_high_hz*p.ofdm_fft_size/p.sample_rate);
        const auto active_bins=last-first+1.;
        const auto useful_seconds=static_cast<double>(p.ofdm_fft_size)/p.sample_rate;
        return cn0_db_hz-10.*std::log10(active_bins/useful_seconds);
    }
    return cn0_db_hz-10.*std::log10(p.symbol_rate);
}
double qam_design_esn0_db(const Profile& p,double cn0_db_hz,const ChannelAssumptions& assumptions) {
    const auto esn0=marker_esn0_db(p,cn0_db_hz);
    if(!acoustic_ofdm::short_radio_long_delay(p)||p.ofdm_interleaved)return esn0;
    // Rectangular-window leakage is bounded by (pi*sigma/spacing)^2/3,
    // where the diffuse model defines the Doppler width as 2 sigma.
    // Split unit symbol power into retained energy and interference.
    const auto spacing=double(p.sample_rate)/p.ofdm_fft_size;
    const auto offset=std::numbers::pi*.5*assumptions.doppler_hz*assumptions.margin/spacing;
    const auto leakage=offset*offset/3.;
    if(leakage>=1.)return -std::numeric_limits<double>::infinity();
    return 10.*std::log10((1.-leakage)/(std::pow(10.,-esn0/10.)+leakage));
}
double diffuse_qam_decision_esn0(unsigned constellation) {
    // Rayleigh average of the square-QAM AWGN symbol-error union bound.
    const auto side=std::sqrt(constellation);
    const auto correct=1.-.1/(2.*(1.-1./side));
    return 2.*(constellation-1)*correct*correct/(3.*(1.-correct*correct));
}
double qam_marker_esn0_floor(const Profile& p) {
    if(detail::uses_fast_radio_qam_tracking(p))return p.symbol_rate==900.?20.:20.5;
    if(acoustic_ofdm::short_radio_long_delay(p)&&!p.ofdm_interleaved) {
        const auto side=static_cast<unsigned>(std::sqrt(p.constellation));
        const auto minimum=diffuse_qam_decision_esn0(p.constellation);
        if(p.constellation==4)return 10.*std::log10(minimum);
        // The nonconstant-amplitude pilot fit divides by each addressed
        // constellation point. Budget its noise separately from the DATA
        // observation using the mean reciprocal unit-energy pilot power.
        auto pilot_noise=0.;
        for(unsigned i=1;i<side;i+=2)
            for(unsigned q=1;q<side;q+=2)pilot_noise+=1./(i*i+q*q);
        pilot_noise*=8.*(p.constellation-1)/(3.*p.constellation);
        return 10.*std::log10(minimum*(1.+pilot_noise));
    }
    if(p.ofdm_long_delay&&acoustic_ofdm::matches_narrow_long_delay_band(p)) {
        // Two independent held tiles authorize the long-delay opening.
        // At 2.8 dB, ideal QPSK has about 8.4% sign errors. Each held
        // tile has room for 18.75% with actual estimation and fading.
        return 2.8;
    }
    return (p.acoustic_ofdm||compact_acoustic_framing(p))?6.:13.;
}
void validate_wide_fsk_cn0(const Profile& p,double cn0_db_hz,const ChannelAssumptions& assumptions) {
    namespace receiver=fsk::parallel;
    if(uses_short_acoustic_waveform(p)||p.channel==Channel::ssb) {
        // The bank shares total signal power across its pairs. Each pair
        // compares two five-bin noise bands on the same analysis grid.
        // Short Aurora holdouts bracket separate acquisition levels for
        // the single-pair and bank marker/nonce schedules.
        const auto margin=assumptions.margin*acoustic_spread_reserve;
        // Below half the reciprocal of the tone separation, uncorrelated
        // taps cannot rotate through a half circle between the two tones.
        // Keep inside that 4 ms bound and the diffuse holdout envelope.
        const bool shallow_single=p.fsk_groups==1&&assumptions.doppler_hz>0.&&
            assumptions.delay_ms*margin<=3.6&&assumptions.doppler_hz*margin<=12.;
        // The single-pair Hann aperture is 32 ms. At 17.4 dB in that
        // aperture (7.4 dB in its ten-bin decision band), the signed sum
        // of correlated bin energies leaves room for the held-word error
        // allowance in the qualified short-delay geometry.
        // The diversity schedule has longer independently checked marker
        // folds and combines data observations after removing each mask.
        // Use the measured per-pair aperture floor for this schedule,
        // without crediting copies that can fall on missing pairs.
        const double minimum_per_pair_db=p.fsk_observations>1?5.24:
            p.fsk_groups==1?(shallow_single?7.4:12.):14.;
        const auto minimum=minimum_per_pair_db+10.*std::log10(p.fsk_groups*receiver::decision_bandwidth_hz);
        if(!meets_cn0_floor(cn0_db_hz,minimum))
            throw Error("Fast 125 Hz FSK is below its per-pair tone observation floor ("+
                std::to_string(minimum_per_pair_db)+" dB across the detector band)");
        return;
    }
    const auto minimum=receiver::bulk_minimum_snr_db+10.*std::log10(reference_bandwidth(p.channel));
    if(!meets_cn0_floor(cn0_db_hz,minimum))
        throw Error("Fast 125 Hz binary FSK requires at least 22 dB Expected SNR in 17.5 kHz");
}
double decoder_snr(unsigned order,CodeRate rate,Channel channel);

void validate_snr_admission(const Profile& p,double cn0_db_hz,const ChannelAssumptions& assumptions={}) {
    validate(p);
    validate(assumptions);
    if(!std::isfinite(cn0_db_hz))
        throw Error("Fast SNR admission requires a finite C/N0");
    if(uses_cable_apsk(p)) {
        double reference_snr=cable_apsk_minimum_snr_db;
        if(p.constellation!=cable_apsk_order) {
            const auto width=modulation_bits_per_symbol(p);
            const auto match=std::ranges::find_if(generous_cable_apsk_choices,[&](const auto& choice) {
                return choice.width==width&&choice.shape==cable_apsk_shape(p)&&choice.rate==p.code_rate;
            });
            if(match==generous_cable_apsk_choices.end())throw Error("Fast cable APSK has no qualified SNR floor");
            reference_snr=match->minimum_snr;
        }
        const auto minimum=reference_snr+10.*std::log10(reference_bandwidth(p.channel));
        if(!meets_cn0_floor(cn0_db_hz,minimum))
            throw Error(p.constellation==cable_apsk_order?
                "Fast 24-bit APSK requires at least 70 dB Expected SNR in 17.45 kHz":
                "Fast cable APSK is below its qualified Expected SNR in 17.45 kHz");
        return;
    }
    if(p.modulation==ModulationFamily::fsk) {
        if(fsk::parallel::uses_bank(p)) {
            validate_wide_fsk_cn0(p,cn0_db_hz,assumptions);
            return;
        }
        detail::validate_fsk_supported_cn0(cn0_db_hz);
        return;
    }
    const bool narrow_tracking=detail::uses_narrow_acoustic_tracking(p);
    const bool fast_ssb_tracking=detail::uses_fast_radio_qam_tracking(p);
    if(detail::uses_local_qam_tracking(p)&&!narrow_tracking&&!fast_ssb_tracking) {
        // Keep the tested signal-level margin for pilot interpolation across
        // changing diffuse fades, separately from the AWGN/marker floors.
        if(!meets_tracked_qam_floor(p.constellation,cn0_db_hz))
            throw Error(p.constellation==16?
                "Fast tracked 16-QAM is below its supported service C/N0 floor (26 dB in 2.4 kHz)":
                "Fast tracked 4-QAM is below its supported service C/N0 floor (20 dB in 2.4 kHz)");
    }
    const auto bandwidth=occupied_bandwidth_hz(p);
    const auto information_rate=source_information_rate(p);
    if(!std::isfinite(bandwidth)||!(bandwidth>0.)||!std::isfinite(information_rate)||
       !(information_rate>0.))
        throw Error("Fast SNR admission requires positive finite waveform bandwidth and information rate");

    // Compare exact asymptotic source bytes per complete coding cycle with the
    // Gaussian bound. The coding-cycle duration includes recurring markers,
    // pilots and codeword padding.
    // Equality leaves no margin for finite blocks or channel mismatch.
    const auto capacity=gaussian_capacity(bandwidth,cn0_db_hz);
    const auto numeric_margin=64.*std::numeric_limits<double>::epsilon();
    if(std::isfinite(capacity)&&information_rate>=capacity*(1.-numeric_margin))
        throw Error("Fast waveform information rate reaches or exceeds its optimistic Gaussian AWGN capacity bound");

    const auto marker_floor=qam_marker_esn0_floor(p);
    auto marker_esn0=qam_design_esn0_db(p,cn0_db_hz,assumptions);
    if(narrow_tracking||fast_ssb_tracking) {
        // For a unit-power diffuse channel with RMS angular Doppler w,
        // the RMS increment over dt is bounded by w*dt. Linear interpolation
        // at fraction u between noiseless pilot endpoints then has RMS
        // error at most 2*u*(1-u)*w*T. Average its square at the DATA
        // symbols centered between adjacent pilots.
        // Charge this as reserve for the complex-gain tracker. The declared
        // width is two RMS, so angular RMS Doppler is pi*B.
        const auto group=p.pilot_spacing_symbols+capacity_pilot_symbols;
        const auto spread=detail::qam_spread_bounds(assumptions);
        const auto width=fast_ssb_tracking?spread.doppler_hz:
            assumptions.doppler_hz*assumptions.margin*acoustic_spread_reserve;
        const auto drift=std::numbers::pi*width*group/p.symbol_rate;
        if(narrow_tracking&&radio_audio_channel(p.channel)&&width>0.) {
            // Bound the coherent opening gain over one pilot group before
            // interpolation exists. For a unit-power diffuse process,
            // cos(x) >= 1 - x*x/2 bounds the real correlation from its RMS
            // Doppler alone. Budget the square of that amplitude in the
            // opening SNR, independently of the later DATA pilot error.
            const auto coherence=std::max(0.,1.-.5*drift*drift);
            const auto opening_esn0=std::pow(10.,marker_esn0/10.)*coherence*coherence;
            const auto opening_axis=1.-.5*std::erfc(std::sqrt(.5*opening_esn0));
            if(opening_axis*opening_axis<.98)
                throw Error("Fast compact SSB QAM is below the diffuse opening decision floor");
            if(opening_esn0<diffuse_qam_decision_esn0(p.constellation))
                throw Error("Fast compact radio QAM is below the 90% Rayleigh average symbol-decision floor");
        }
        double tracking_error=0.;
        for(unsigned i=0;i<p.pilot_spacing_symbols;++i) {
            const auto u=(i+.5*(capacity_pilot_symbols+1.))/group;
            const auto error=2.*u*(1.-u)*drift;
            tracking_error+=error*error/p.pilot_spacing_symbols;
        }
        const auto noise=std::pow(10.,-marker_esn0/10.);
        if(fast_ssb_tracking) {
            // A midpoint scalar channel fit leaves frequency-dependent
            // error. Bound the mean-square mismatch for independent ray
            // gains over a rectangular occupied band, using |exp(ix)-1|<=|x|.
            const auto angle=std::numbers::pi*bandwidth*spread.delay_seconds;
            const auto delay_error=angle*angle/12.;
            const auto residual=tracking_error+delay_error;
            const auto data_floor=std::pow(10.,decoder_snr(p.constellation,p.code_rate,p.channel)/10.);
            if(1.-residual<data_floor*(noise+residual))
                throw Error("Fast tracked SSB QAM is below its finite-code spread margin");
        } else marker_esn0=-10.*std::log10(noise+tracking_error);
    }
    // Exact zero-spread square-QAM hard-decision result in AWGN with
    // perfect timing, channel and carrier knowledge. A usable timing/ISI
    // servo still needs margin above this project admission floor.
    const auto esn0=std::pow(10.,marker_esn0/10.);
    const auto axis_correct=1.-(1.-1./std::sqrt(p.constellation))*
        std::erfc(std::sqrt(1.5*esn0/(p.constellation-1)));
    if(axis_correct*axis_correct<=.5)
        throw Error("Fast configured QAM order and baud put ideal coherent symbol decisions below 50% correct");
    const auto marker_margin=64.*std::numeric_limits<double>::epsilon()*
        std::max({1.,std::abs(marker_esn0),marker_floor});
    if(marker_esn0<=marker_floor+marker_margin)
        throw Error("Fast waveform is below the current public marker-acquisition SNR screen");
}
std::string number(double value,int precision=6) {
    std::ostringstream out;out<<std::setprecision(precision)<<value;return out.str();
}
void validate_expected_snr_range(Channel c,double expected) {
    const auto low=minimum_expected_snr(c),high=maximum_expected_snr(c);
    if(!std::isfinite(expected)||expected<low||expected>high)
        throw Error("Expected Fast SNR must be between "+number(low)+" and "+number(high)+" dB for this channel");
}
// Finite-code estimates in symbol Es/N0, not a claimed measured channel SNR.
// Low-order entries use the archived QAM/LDPC AWGN measurements and BICM
// analysis. Higher orders use a 2.5 dB implementation/shaping allowance above
// Gaussian capacity. The sampled radio 64-QAM 3/4 fixture needs about 18 dB.
double decoder_snr(unsigned order,CodeRate rate,Channel channel) {
    const auto r=code_rate_value(rate);
    if(order==4) {
        switch(rate) {
        case CodeRate::half:return 1.0;
        case CodeRate::two_thirds:return 3.0;
        case CodeRate::three_quarters:return 4.0;
        case CodeRate::seven_ninths:return 4.4;
        case CodeRate::eight_ninths:return 6.0;
        case CodeRate::nine_tenths:return 6.3;
        default:break;
        }
    }
    if(order==16) {
        switch(rate) {
        case CodeRate::half:return 5.8;
        case CodeRate::two_thirds:return 8.5;
        case CodeRate::three_quarters:return 9.8;
        case CodeRate::seven_ninths:return 10.4;
        case CodeRate::eight_ninths:return 12.4;
        case CodeRate::nine_tenths:return 12.6;
        default:break;
        }
    }
    const auto gap=(channel==Channel::ssb||channel==Channel::fm)&&order==64&&r>=.75?4.65:2.5;
    return 10*std::log10(std::exp2(std::log2(order)*r)-1)+gap;
}
Profile single_carrier_base(Channel c) {
    auto p=profile(c);
    if(c==Channel::ssb)p.ldpc_frame_bits=64800;
    if(c==Channel::acoustic||c==Channel::acoustic_short) {
        p.acoustic_ofdm=false;p.ofdm_training_blocks=16;p.carrier_hz=1800;p.rolloff=.20;
        // OFDM's nominal PCM RMS is amplitude/4.5; the unit-energy
        // single carrier produces amplitude/sqrt(2). Keep the same average
        // output power when narrowing, rather than adding about 10 dB.
        p.amplitude*=std::sqrt(2.)/4.5;
        // Keep a narrow acoustic waveform away from DC and the top of the
        // speaker passband. Its timing is explicit in the local profile ID.
        p.symbol_rate=2400/(1+p.rolloff);
        p.marker_spacing_intervals=4;p.pilot_spacing_symbols=64;
    }
    return p;
}
Profile bulk_room_profile() {
    auto p=profile(Channel::acoustic);
    p.constellation=4;
    p.code_rate=CodeRate::two_thirds;
    p.interleave_depth=4;
    return p;
}
Profile narrow_short_long_delay(Profile p,bool keep_compact_opening) {
    if(!keep_compact_opening&&uses_fast_acoustic_opening(p))
        p.ofdm_training_blocks=profile(p.channel).ofdm_training_blocks;
    p.ofdm_low_hz=acoustic_ofdm::short_long_delay_low_hz;
    p.ofdm_high_hz=acoustic_ofdm::short_long_delay_high_hz;
    return p;
}

Profile fast_radio_tracked_profile(double baud,Channel channel=Channel::ssb) {
    auto p=profile(channel);
    p.extended_training=true;
    p.constellation=4;
    p.code_rate=CodeRate::half;
    p.ldpc_frame_bits=16200;
    p.interleave_depth=1;
    p.marker_spacing_intervals=1;
    p.symbol_rate=baud;
    p.pilot_spacing_symbols=baud==900.?23:baud==750.?16:32;
    p.extended_single_carrier_nonce=detail::supports_extended_radio_nonce(p);
    return p;
}

std::optional<Profile> radio_long_delay_profile(double expected,const ChannelAssumptions& assumptions,
                                              SsbOfdmChoice choice={long_delay_data_observations},
                                              Channel channel=Channel::ssb) {
    auto p=profile(channel);
    p.acoustic_ofdm=true;
    p.extended_training=true;
    p.ofdm_long_delay=true;
    p.ofdm_interleaved=choice.observations>1;
    p.ofdm_fft_size=choice.observations<long_delay_data_observations?8192:16384;
    p.ofdm_receiver_memory_samples=choice.observations<long_delay_data_observations?1024:4096;
    p.ofdm_pilot_stride=choice.pilot_stride;
    p.constellation=choice.constellation;
    p.interleave_depth=choice.constellation>4?2:1;
    p.ldpc_frame_bits=16200;
    p.code_rate=CodeRate::half;
    const auto band=expected_snr_reference_band(p.channel);
    p.ofdm_low_hz=band.lower_hz;
    p.ofdm_high_hz=band.upper_hz;
    p.amplitude=.4;
    try {
        validate_receiver_assumptions(p,assumptions);
        validate_fast_expected_snr(p,expected,assumptions);
        return p;
    } catch(const Error&) {return {};}
}

std::optional<Profile> acoustic_spread_ofdm(Channel channel,double expected,const ChannelAssumptions& assumptions) {
    if(!acoustic_channel(channel)||assumptions.shift_hz!=0.)return {};
    const bool short_profile=channel==Channel::acoustic_short;
    const bool room_snr=expected>=(short_profile?strong_acoustic_snr_db:bulk_room_snr_db);
    if(!short_profile&&!room_snr)return {};

    auto candidate=profile(channel);
    candidate.extended_training=true;
    candidate.constellation=4;
    candidate.code_rate=CodeRate::half;
    candidate.interleave_depth=2;
    candidate.ofdm_pilot_stride=4;
    if(short_profile)candidate.ldpc_frame_bits=1944;
    const auto admits=[&](const Profile& p) {
        try {
            validate_receiver_assumptions(p,assumptions);
            validate_fast_expected_snr(p,expected,assumptions);
            return true;
        } catch(const Error&) {return false;}
    };
    const auto long_delay_profile=[&]() -> std::optional<Profile> {
        if((assumptions.doppler_hz==0.&&short_profile)||
           (short_profile&&assumptions.delay_ms*assumptions.margin<=12.&&expected<short_room_snr_db))return {};
        auto long_delay=candidate;
        long_delay.ofdm_fft_size=8192;
        long_delay.ofdm_receiver_memory_samples=4096;
        long_delay.ofdm_pilot_stride=2;
        long_delay.interleave_depth=short_profile?2:1;
        long_delay.ofdm_interleaved=true;
        long_delay.ofdm_long_delay=true;
        // The faster opening and cycle were qualified for the long room
        // delay declaration. Keep the established schedules at milder spreads.
        if(short_profile&&assumptions.delay_ms*assumptions.margin>=fast_acoustic_opening_delay_ms) {
            long_delay.ofdm_training_blocks=fast_acoustic_training_blocks;
        }
        // Room measurements qualified denser coding through a 5 ms
        // injected path. The aperture and the half-rate code remain
        // available at longer delays.
        const auto padded_delay_ms=assumptions.delay_ms*assumptions.margin*acoustic_spread_reserve;
        const auto max_rate=padded_delay_ms<=6.?CodeRate::three_quarters:CodeRate::half;
        const auto select_rate=[&](const Profile& geometry)->std::optional<Profile> {
            for(const auto rate:{CodeRate::three_quarters,CodeRate::two_thirds,CodeRate::half}) {
                if(code_rate_value(rate)>code_rate_value(max_rate))continue;
                auto p=geometry;
                p.code_rate=rate;
                if(marker_esn0_db(p,expected+10.*std::log10(reference_bandwidth(channel)))>=
                   decoder_snr(p.constellation,rate,p.channel)&&admits(p))return p;
            }
            return {};
        };
        if(const auto full=select_rate(long_delay))return full;
        if(short_profile)return select_rate(narrow_short_long_delay(long_delay,true));
        return {};
    };
    if(!room_snr)return long_delay_profile();
    if(assumptions.doppler_hz==0.) {
        if(short_profile) {
            candidate.ofdm_fft_size=2048;
            for(const auto memory:{256U,512U}) {
                candidate.ofdm_receiver_memory_samples=memory;
                if(admits(candidate))return candidate;
            }
            candidate.ofdm_fft_size=8192;
            candidate.ofdm_receiver_memory_samples=2048;
            if(admits(candidate))return candidate;
        } else {
            candidate.ofdm_fft_size=8192;
            candidate.ofdm_receiver_memory_samples=2048;
            candidate.code_rate=CodeRate::two_thirds;
            if(admits(candidate))return candidate;
            // The centered stationary fit has a smaller usable delay
            // interval. Use dense tracked overlap when that fit is too short.
            if(const auto long_delay=long_delay_profile())return long_delay;
            auto room=bulk_room_profile();
            room.extended_training=true;
            if(admits(room))return room;
        }
        return {};
    }
    if((!short_profile||expected>=short_room_snr_db)&&assumptions.delay_ms>0.) {
        // The room can add delayed energy to an already delayed, moving
        // path. Use the qualified larger aperture when its Doppler bound
        // allows it. The faster compact receivers have less room support.
        if(const auto long_delay=long_delay_profile())return long_delay;
    }
    candidate.ofdm_receiver_memory_samples=256;
    for(const auto fft:{4096U,2048U}) {
        candidate.ofdm_fft_size=fft;
        if(admits(candidate))return candidate;
    }
    if(short_profile) {
        candidate.ofdm_fft_size=4096;
        candidate.ofdm_receiver_memory_samples=512;
        candidate.ofdm_pilot_stride=2;
        candidate.interleave_depth=8;
        if(admits(candidate))return candidate;
    }
    if(const auto long_delay=long_delay_profile())return long_delay;
    // Short prefix-free tiles retain spacing above the declared Doppler
    // while the joint receiver fits echoes into adjacent transmitted tiles.
    candidate.ofdm_fft_size=acoustic_ofdm::MovingOfdmSchedule::samples_per_tile;
    candidate.ofdm_receiver_memory_samples=acoustic_ofdm::MovingOfdmSchedule::delay_support;
    candidate.ofdm_pilot_stride=2;
    candidate.interleave_depth=short_profile?4:1;
    if(admits(candidate))return candidate;
    return {};
}
bool within_nominal_crystal_envelope(const ChannelAssumptions& assumptions) {
    constexpr auto crystal_phase=.5*std::numbers::pi/180.;
    const auto nominal_clock=assumptions.baseband_ppm*assumptions.margin;
    const auto nominal_phase=assumptions.baseband_phase_rad_sqrt_s*assumptions.margin;
    const auto rf_ppm=assumptions.shared_reference?assumptions.baseband_ppm:assumptions.shift_ppm;
    const bool differential_rf=assumptions.shift_hz>0.&&
        (rf_ppm>0.||(!assumptions.shared_reference&&assumptions.shift_phase_rad_sqrt_s>0.));
    return nominal_clock<=100.&&nominal_phase<=crystal_phase&&!differential_rf;
}

std::optional<Profile> narrow_acoustic_spread_qam(Channel channel,const ChannelAssumptions& assumptions) {
    if(channel!=Channel::acoustic_short||assumptions.doppler_hz==0.)return {};
    auto p=profile(channel);
    p.extended_training=true;
    p.acoustic_ofdm=false;
    p.ofdm_training_blocks=16;
    p.constellation=4;
    p.code_rate=CodeRate::half;
    p.ldpc_frame_bits=1944;
    p.interleave_depth=1;
    p.marker_spacing_intervals=1;
    p.pilot_spacing_symbols=16;
    p.symbol_rate=125.;
    p.carrier_hz=1500.;
    p.rolloff=.10;
    // Match nominal real PCM power to the ordinary acoustic OFDM profile.
    p.amplitude*=std::sqrt(2.)/4.5;
    try {validate_receiver_assumptions(p,assumptions);}
    catch(const Error&) {return {};}
    return p;
}

std::optional<Profile> parallel_acoustic_spread_fsk(Channel channel,double expected,
                                                    const ChannelAssumptions& assumptions) {
    if(!fsk::parallel::supports_channel(channel))return {};
    auto p=profile(channel);
    apply_fsk_mode(p,fsk::parallel::mode_id);
    try {
        validate_receiver_assumptions(p,assumptions);
        validate_fast_expected_snr(p,expected,assumptions);
    } catch(const Error&) {return {};}
    return p;
}

bool short_moving_ofdm_lacks_room_reserve(const Profile& p,const ChannelAssumptions& assumptions) {
    if(p.channel!=Channel::acoustic_short||!acoustic_ofdm::MovingOfdmSchedule::matches(p)||
       assumptions.doppler_hz*assumptions.margin<6./acoustic_spread_reserve)return false;
    // The 20 ms broadband room energy window is a receiver-design
    // reference. Compare it to fitted delay support in this moving
    // equalizer. It is not a bound on QAM or on the narrow-band path.
    constexpr double room_reference_ms=20.;
    const auto fitted_delay_ms=1000.*p.ofdm_receiver_memory_samples/p.sample_rate;
    return fitted_delay_ms<room_reference_ms+assumptions.delay_ms*assumptions.margin;
}
Profile bulk_with_short_waveform(Profile p) {
    p.channel=Channel::acoustic;
    p.short_acoustic_waveform=true;
    if(p.ofdm_long_delay) {
        // A gap may touch both tile edges and continue through the echo
        // aperture. Space the four masked observations beyond that span.
        const auto burst_span=3ULL*p.sample_rate+p.ofdm_fft_size+p.ofdm_receiver_memory_samples;
        while(p.interleave_depth<16) {
            const auto tiles=total_interval_symbols(p,cycle_intervals(p));
            if((tiles/long_delay_data_observations)*p.ofdm_fft_size>=burst_span)break;
            ++p.interleave_depth;
        }
    }
    // The parallel bank interleaves the intervals across the LDPC frames.
    // A three-second gap can cover two of its short timing groups. The
    // diversity bank already spreads each coded label across observations.
    if(fsk::parallel::matches(p)&&p.fsk_observations==1)
        p.interleave_depth=4;
    // A missed short marker can erase an entire compact QAM interval.
    // Four frames distribute that erasure while preserving the tone clock.
    if(p.modulation==ModulationFamily::qam&&!p.acoustic_ofdm&&source_bootstrap_framing(p))
        p.interleave_depth=std::max(4U,p.interleave_depth);
    return p;
}
std::optional<Profile> strong_clean_ssb_profile(double expected,const ChannelAssumptions& assumptions) {
    if(expected<30.)return {};
    auto p=single_carrier_base(Channel::ssb);
    if(expected>=tested_ssb_snr_db) {
        // Leave 155 Hz at each passband edge for the fixed filter response.
        p.constellation=1024;
        p.code_rate=CodeRate::eight_ninths;
        p.symbol_rate=1900.;
        p.interleave_depth=4;
        p.pilot_spacing_symbols=256;
        try {
            if(detail::coherent_receiver_bounds(p,assumptions))return p;
        } catch(const Error&) {
            // Try the ordinary channel profile for declarations outside the large QAM path.
        }
        return {};
    }
    // The decimated 64-QAM path was exercised without a differential RF term.
    if(!within_nominal_crystal_envelope(assumptions))return {};
    p.constellation=64;
    p.code_rate=CodeRate::three_quarters;
    p.symbol_rate=750.;
    p.rolloff=.5;
    return p;
}
Profile stationary_radio_ofdm_profile(Channel channel=Channel::ssb) {
    auto p=single_carrier_base(channel);
    const auto band=expected_snr_reference_band(p.channel);
    p.acoustic_ofdm=true;
    p.ofdm_fft_size=32768;
    p.ofdm_receiver_memory_samples=4096;
    p.ofdm_pilot_stride=6;
    p.ofdm_low_hz=band.lower_hz;
    p.ofdm_high_hz=band.upper_hz;
    p.constellation=1024;
    p.code_rate=CodeRate::eight_ninths;
    p.interleave_depth=2;
    p.amplitude=.4;
    return p;
}
double maximum_baud(const Profile& p) {
    // Expected presets apply their measured reference separately. Explicit
    // cable symbol-rate controls retain the existing manual bandwidth.
    auto bandwidth=p.channel==Channel::wire?occupied_bandwidth_hz(profile(Channel::wire)):
        reference_bandwidth(p.channel);
    if(p.channel==Channel::acoustic||p.channel==Channel::acoustic_short)bandwidth=std::min(bandwidth,2*(p.carrier_hz-500));
    bandwidth=std::min({bandwidth,2*(p.carrier_hz-50),2*(p.sample_rate*.45-p.carrier_hz)});
    return std::min(bandwidth/(1+p.rolloff),p.sample_rate/detail::minimum_single_carrier_samples_per_symbol(p));
}
bool valid(const Profile& p) {try {validate(p);return true;}catch(const Error&){return false;}}
double canonical_frequency(double value) {
    // The profile identity binds doubles exactly. Quantize computed presets
    // to a binary micro-Hz grid so last-bit libm differences in pow/log do
    // not give matching menu choices different integrity contexts on peers.
    return std::ldexp(std::floor(std::ldexp(value,20)),-20);
}
double parse_rate(std::string_view text) {
    double result=0;const auto parsed=std::from_chars(text.data(),text.data()+text.size(),result);
    if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||!std::isfinite(result))
        throw Error("Invalid Fast symbol-rate selection");
    return result;
}
std::optional<Profile> search_short_acoustic(double expected,double target_seconds,bool include_small=true) {
    Profile best;double best_minimum=std::numeric_limits<double>::infinity(),best_rate=-1;
    bool within_target=false;
    for(const unsigned frame:{16200U,648U,1296U,1944U})for(const bool ofdm:{true,false})for(const unsigned order:{4U,16U})
    for(const auto rate:{CodeRate::half,CodeRate::two_thirds,CodeRate::three_quarters}) {
        const bool small=small_ldpc_frame(frame);
        if(small&&!include_small)continue;
        // Small LDPC blocks share compact QPSK tracking. Larger and higher-
        // order acoustic choices keep OFDM frequency-selective channel fitting.
        if(!ofdm&&(!small||order!=4))continue;
        // Low-SNR short OFDM acquisition and decoding were qualified for
        // the four-point, half-rate waveform at the declared SNR.
        if(ofdm&&expected<=10.&&(order==16||rate!=CodeRate::half))continue;
        const auto selected_snr=std::max(6.+marker_bin_quantization_margin_db,
            decoder_snr(order,rate,Channel::acoustic_short));
        // The small QPSK 3/4 LDPC code passed the ideal sweep at 5 dB Es/N0.
        // Retain the sampled link's stronger marker-lock target.
        const auto target_snr=small&&order==4?6.+marker_bin_quantization_margin_db:selected_snr;
        const auto band=reference_bandwidth(Channel::acoustic_short)*std::min(1.,std::pow(10.,(expected-target_snr)/10.));
        auto base=ofdm?profile(Channel::acoustic_short):single_carrier_base(Channel::acoustic_short);
        base.compact_convolutional=false;base.constellation=order;base.code_rate=rate;
        base.ldpc_frame_bits=frame;
        base.marker_spacing_intervals=1;
        if(ofdm) {
            if(band<1000)continue;
            base.ofdm_low_hz=500;base.ofdm_high_hz=canonical_frequency(500+band);
        } else {
            // Keep a 5 ms acoustic echo inside the compact equalizer's span.
            // Faster choices use OFDM's receive-side echo equalizer.
            base.pilot_spacing_symbols=32;
            base.symbol_rate=canonical_frequency(std::min({1000.,maximum_baud(base),band/(1+base.rolloff)}));
        }
        for(const unsigned fft:{2048U,4096U,8192U,16384U,32768U}) {
            if(!ofdm&&fft!=2048)continue;
            for(unsigned depth=1;depth<=16;++depth) {
                auto candidate=base;candidate.interleave_depth=depth;
                if(ofdm)candidate.ofdm_fft_size=fft;
                if(!valid(candidate))continue;
                // Small clipboard transfers have a ten-second base duration.
                // Extra OFDM training follows the fixed local profile.
                if(ofdm) {
                    while(candidate.ofdm_training_blocks<16&&
                          estimate_transmission(candidate,true,0).seconds<10.)
                        ++candidate.ofdm_training_blocks;
                }
                if(estimate_transmission(candidate,true,0).seconds<10.)continue;
                // Use a 60-byte encoded reference and the private MAC for the
                // latency estimate. The selected geometry is still a fixed
                // local profile shared by the security modes.
                const auto minimum=estimate_transmission(candidate,true,60).seconds;
                const auto throughput=estimate_transmission(candidate,false,50000000).source_bps;
                const bool meets_target=minimum<=target_seconds;
                if((meets_target&&!within_target)||
                   (meets_target==within_target&&(meets_target?
                    (throughput>best_rate||(throughput==best_rate&&minimum<best_minimum)):
                    (minimum<best_minimum||(minimum==best_minimum&&throughput>best_rate))))) {
                    best=candidate;best_minimum=minimum;best_rate=throughput;within_target=meets_target;
                }
            }
        }
    }
    if(best_rate<0)return std::nullopt;
    return best;
}
Profile short_acoustic_preset(double expected,bool require_single_carrier) {
    Profile selected;
    if(require_single_carrier) {
        // A declared common RF oscillator offset needs the single-carrier
        // frequency search. Diffuse declarations use the separate FSK selector.
        selected=single_carrier_base(Channel::acoustic_short);
        selected.constellation=4;selected.ldpc_frame_bits=1944;
        selected.code_rate=CodeRate::three_quarters;selected.interleave_depth=1;
        selected.marker_spacing_intervals=1;selected.pilot_spacing_symbols=32;
        const auto band=reference_bandwidth(Channel::acoustic_short)*std::pow(10.,(expected-6.)/10.);
        selected.symbol_rate=canonical_frequency(std::min(1000.,band/(1.+selected.rolloff)));
    } else {
        // Retain the established coding families when they meet the small-
        // message target. A marginal bulk-rate gain is not worth replacing
        // their longer-code sensitivity with a less robust short QC block.
        const auto established=search_short_acoustic(expected,10.5,false);
        if(established&&estimate_transmission(*established,true,60).seconds<=10.5)
            selected=*established;
        else {
            // At narrow SNRs the established 16200-bit family may have no
            // waveform at all (the OFDM band falls below its minimum and its
            // single-carrier option cannot use the shorter source cycles).
            // Continue with admitted small LDPC candidates instead of making
            // that absence fatal before the fallback search can run.
            const auto small=search_short_acoustic(expected,10.5);
            if(!small)throw Error("No short acoustic waveform fits the requested SNR");
            selected=*small;
        }
    }
    if(!selected.acoustic_ofdm&&small_ldpc_frame(selected.ldpc_frame_bits)&&selected.constellation==4) {
        // Preserve the lower-rate clean QPSK option when it carries the default
        // public text in the same airtime. A private MAC can add one interval,
        // which is preferable to spending channel margin at this weak preset.
        constexpr auto resilient_rate=CodeRate::two_thirds;
        auto resilient=selected;
        resilient.code_rate=resilient_rate;
        if(code_rate_value(resilient_rate)<code_rate_value(selected.code_rate)&&valid(resilient)&&
            estimate_transmission(resilient,false,60).intervals==
            estimate_transmission(selected,false,60).intervals)selected=resilient;
    }
    return selected;
}

}
double default_expected_snr(Channel c) {
    switch(c) {
    case Channel::wire:return tested_wire_snr_db;
    case Channel::acoustic:return bulk_room_snr_db;
    case Channel::acoustic_short:return short_room_snr_db;
    case Channel::ssb:return tested_ssb_snr_db;
    case Channel::fm:return tested_fm_snr_db;
    }
    throw Error("Unknown Fast SNR channel");
}
unsigned generous_additional_loss(Channel c,double declared) noexcept {
    if(c==Channel::wire||c==Channel::fm)return declared<=0.?1U:0U;
    if(c==Channel::ssb)return declared<=0.?5U:0U;
    return declared<=0.?40U:declared<=10.?20U:0U;
}
double shannon_capacity_bps(const Profile& p,double reference_snr_db) {
    if(!std::isfinite(reference_snr_db))throw Error("Fast reference SNR must be finite");
    return gaussian_capacity(occupied_bandwidth_hz(p),reference_snr_db+10.*std::log10(reference_bandwidth(p.channel)));
}
void validate_fast_expected_snr(const Profile& p,double expected_snr_db,const ChannelAssumptions& assumptions) {
    validate(p);
    if(!std::isfinite(expected_snr_db))
        throw Error("Fast Expected SNR must be finite");
    if(!fsk::parallel::uses_bank(p)&&fsk::active::uses_extended_binary_envelope(p,assumptions)) {
        const auto minimum=uses_short_acoustic_waveform(p)?22:p.channel==Channel::acoustic?25:20;
        if(expected_snr_db<minimum) {
            const auto band=acoustic_channel(p.channel)?"17.5 kHz":"2.4 kHz";
            throw Error("Fast binary FSK at this spread requires at least "+std::to_string(minimum)+
                        " dB Expected SNR in "+band);
        }
    }
    if(acoustic_ofdm::MovingOfdmSchedule::matches(p)) {
        const auto minimum=uses_short_acoustic_waveform(p)?22:25;
        if(expected_snr_db<minimum)
            throw Error("Fast moving acoustic OFDM requires at least "+std::to_string(minimum)+
                        " dB Expected SNR in 17.5 kHz");
    }
    const auto reference=reference_bandwidth(p.channel);
    validate_snr_admission(p,expected_snr_db+10.*std::log10(reference),assumptions);
}
void validate_fast_cn0(const Profile& p,double cn0_db_hz,const ChannelAssumptions& assumptions) {
    validate_snr_admission(p,cn0_db_hz,assumptions);
}
std::vector<double> expected_snr_options(Channel c,OfdmPolicy policy) {
    const auto top=maximum_expected_snr(c),bottom=minimum_expected_snr(c);
    std::vector<double> candidates{top,bottom,default_expected_snr(c)};
    for(int n=static_cast<int>(std::ceil(bottom));n<=static_cast<int>(top);++n) {
        const auto digit=std::abs(n)%10;
        if(digit==0||digit==3||digit==6)candidates.push_back(n);
    }
    std::sort(candidates.begin(),candidates.end(),std::greater<>());
    candidates.erase(std::unique(candidates.begin(),candidates.end()),candidates.end());
    std::vector<double> values;
    for(const auto expected:candidates) {
        try {
            (void)resolve_snr_preset(c,expected,policy);
            values.push_back(expected);
        } catch(const Error&) {
            // Keep only sample points that resolve to an admitted waveform.
        }
    }
    return values;
}
namespace {
Profile wire_ofdm_profile(bool dense) {
    auto p=profile(Channel::acoustic);
    p.channel=Channel::wire;
    p.constellation=dense?tested_wire_ofdm_order:64;
    p.code_rate=CodeRate::eight_ninths;
    const auto edges=expected_snr_reference_band(p.channel);
    p.ofdm_low_hz=edges.lower_hz;
    p.ofdm_high_hz=edges.upper_hz;
    return p;
}

Profile dense_wire_qam_profile(double expected) {
    auto p=profile(Channel::wire);
    const bool tested=expected>=tested_wire_snr_db;
    const bool twenty_bit=expected>=wire_twenty_bit_snr_db;
    p.constellation=tested?tested_wire_qam_order:twenty_bit?1048576U:262144U;
    p.code_rate=CodeRate::eight_ninths;
    p.interleave_depth=16;
    p.extended_line_blocks=true;
    p.marker_spacing_intervals=dense_cable_marker_spacing;
    const auto band=expected_snr_reference_band(Channel::wire);
    p.carrier_hz=(band.lower_hz+band.upper_hz)/2.;
    p.symbol_rate=canonical_frequency(band.bandwidth_hz()/(1.+p.rolloff));
    p.amplitude=tested?.28:twenty_bit?.20:wire_reference_amplitude;
    return p;
}

SnrPreset resolve_snr_preset_impl(Channel c,double expected,OfdmPolicy policy,
                                 const ChannelAssumptions& assumptions) {
    const auto nominal=acoustic_channel(c)?nominal_acoustic_snr_db:
        c==Channel::ssb?nominal_ssb_snr_db:c==Channel::fm?nominal_fm_snr_db:maximum_expected_snr(c);
    const auto band=reference_bandwidth(c);
    const bool force_single_carrier=policy==OfdmPolicy::disabled;
    SnrPreset result{profile(c),expected,band,"Expected SNR uses the channel reference bandwidth."};
    if(c==Channel::fm&&expected==0.)
        throw Error("No qualified complete-receiver Auto preset exists for FM at 0 dB");
    if((force_single_carrier||assumptions.shift_hz!=0.||!within_nominal_crystal_envelope(assumptions))&&
       ((c==Channel::wire&&expected==36.)||(c==Channel::fm&&expected==10.)))
        throw Error("This single-carrier Auto preset is unsupported by complete-receiver tests; use OFDM Auto or select a manual waveform");
    if(c==Channel::wire&&expected>=dense_wire_reference_snr_db&&
       assumptions.shift_hz==0.&&within_nominal_crystal_envelope(assumptions)) {
        const bool apsk=expected>=cable_apsk_minimum_snr_db;
        result.profile=apsk?cable_apsk_profile(CodeRate::six_sevenths):dense_wire_qam_profile(expected);
        result.note=apsk?"The cable reference uses single-carrier 24-bit APSK and rate-6/7 LDPC over "+
            number(band/1000.)+" kHz. Burst repair reserves three seconds during DATA.":
            "The cable reference uses single-carrier QAM and rate-8/9 LDPC over "+number(band/1000.)+" kHz.";
        validate_fast_expected_snr(result.profile,expected);
        return result;
    }
    if(c==Channel::wire&&!force_single_carrier&&
       assumptions.shift_hz==0.&&within_nominal_crystal_envelope(assumptions)) {
        // The existing OFDM waveform completed matched cable-like trials
        // where the coherent receiver exhausted its quiet-search budget.
        // Its selected cable identity remains part of the integrity context.
        result.profile=wire_ofdm_profile(false);
        result.note+=" The clean cable Auto profile uses stationary OFDM and rate-8/9 LDPC.";
        validate_fast_expected_snr(result.profile,expected);
        return result;
    }
    if(c==Channel::fm&&expected>=3.&&!force_single_carrier&&
       assumptions.shift_hz==0.&&within_nominal_crystal_envelope(assumptions)) {
        // Fixed public geometries retain a low-SNR marker floor while
        // using matched native waveform checks at the declared SNR.
        result.profile=profile(Channel::acoustic);
        result.profile.channel=Channel::fm;
        result.profile.constellation=expected>=20.?16:4;
        result.profile.code_rate=expected>=20.?CodeRate::eight_ninths:CodeRate::half;
        result.profile.interleave_depth=1;
        result.profile.ofdm_low_hz=300.;
        result.profile.ofdm_high_hz=expected<6.?1300.:expected<10.?1800.:2700.;
        result.note+=" The clean FM Auto profile uses a fixed OFDM geometry.";
        validate_fast_expected_snr(result.profile,expected);
        return result;
    }
    if(c==Channel::acoustic_short) {
        if(!force_single_carrier&&expected>=short_room_snr_db&&
           assumptions.shift_hz==0.&&within_nominal_crystal_envelope(assumptions)) {
            // Use the full nominal acoustic band and spread each coded cycle
            // across its OFDM tiles and tones.
            result.profile.constellation=4;
            result.profile.code_rate=CodeRate::half;
            result.profile.interleave_depth=2;
            result.profile.ldpc_frame_bits=1944;
            result.profile.ofdm_fft_size=8192;
            result.profile.ofdm_receiver_memory_samples=4096;
            result.profile.ofdm_interleaved=true;
            result.note+=" Each coded label is independently masked on two separated tones and time tiles.";
        } else {
            result.profile=short_acoustic_preset(std::min(expected,nominal),force_single_carrier);
        }
        validate_fast_expected_snr(result.profile,expected);
        return result;
    }
    if(c==Channel::acoustic&&expected>=bulk_room_snr_db&&!force_single_carrier&&
       assumptions.shift_hz==0.&&within_nominal_crystal_envelope(assumptions)) {
        result.profile=bulk_room_profile();
        // Three seconds can intersect up to six 32,768-sample DATA tiles.
        // Sixteen frames keep their share of wire positions below 12%. The
        // half-rate code also reserves parity for frequency-selective loss.
        result.profile.interleave_depth=16;
        result.profile.code_rate=CodeRate::half;
        // Spread every coded label across independently masked frequencies
        // and time tiles. The common Generous calculation inherits this
        // tested acoustic geometry and can still choose a narrower waveform.
        result.profile.ofdm_interleaved=true;
        result.note+=" The room preset uses half-rate 4-QAM OFDM with receive-side echo equalization.";
        validate_fast_expected_snr(result.profile,expected);
        return result;
    }
    if(c==Channel::acoustic&&!force_single_carrier&&expected>=strong_acoustic_snr_db&&
       within_nominal_crystal_envelope(assumptions)) {
        // Matched full-source reception passed at the selected 20 dB SNR.
        // Retain the constellation, pilot placement and interleave depth.
        result.profile.code_rate=CodeRate::eight_ninths;
        result.note+=" Strong-signal acoustic Auto uses 16-QAM with rate-8/9 LDPC.";
        validate_fast_expected_snr(result.profile,expected);
        return result;
    }
    const auto strong=c==Channel::ssb?strong_clean_ssb_profile(expected,assumptions):std::nullopt;
    if(strong) {
        result.profile=*strong;
        result.note+=expected>=tested_ssb_snr_db?
            " The clean SSB audio reference reserves room at the filter edges." :
            " The flat SSB profile uses 64-QAM at 750 baud with masked pilots.";
        validate_fast_expected_snr(result.profile,expected);
        return result;
    }
    // The nominal point uses each channel's standard waveform.
    if(c!=Channel::wire&&
       (expected==nominal || ((c==Channel::ssb||acoustic_channel(c)) && expected>nominal)) &&
       (!force_single_carrier || !result.profile.acoustic_ofdm)) {
        validate_fast_expected_snr(result.profile,expected);
        return result;
    }
    const auto default_profile=c==Channel::ssb?single_carrier_base(c):profile(c);
    const auto sizing_snr=acoustic_channel(c)?std::min(expected,nominal):expected;
    const auto refresh_blocks=default_profile.acoustic_ofdm?
        total_interval_symbols(default_profile,cycle_intervals(default_profile))+1:0;
    const auto max_efficiency=std::log2(default_profile.constellation)*code_rate_value(default_profile.code_rate);
    double best=-1;
    constexpr std::array rates{CodeRate::half,CodeRate::two_thirds,CodeRate::three_quarters,
        CodeRate::seven_ninths,CodeRate::eight_ninths,CodeRate::nine_tenths};
    const auto max_order=c==Channel::wire?tested_wire_ofdm_order:default_profile.constellation;
    for(const bool ofdm:{true,false}) {
        if(ofdm&&(force_single_carrier||c!=Channel::acoustic))continue;
        for(unsigned order=4;order<=max_order;order*=4)for(auto rate:rates) {
            // A higher automatic rate has no matching complete cable test.
            if(c==Channel::wire&&rate==CodeRate::nine_tenths)continue;
            // Low-SNR acoustic training using 16-QAM failed acquisition in
            // matched native trials. Keep the measured four-point family.
            if(c==Channel::acoustic&&expected<nominal&&order>4)continue;
            if(c==Channel::acoustic&&expected<nominal&&code_rate_value(rate)>.75)continue;
            // Gaussian/GMI estimates overstate this finite decoder's ability
            // to recover the many weak bit positions of very dense rate-1/2
            // QAM. The selected 1M-QAM/1/2 candidate failed all four production
            // frames at 36 dB. Keep Auto half-rate on qualified low orders;
            // manual high-order combinations remain available for experiments.
            if(rate==CodeRate::half&&order>16)continue;
            if(std::log2(order)*code_rate_value(rate)>max_efficiency+1e-10)continue;
            auto p=ofdm?default_profile:single_carrier_base(c);
            p.constellation=order;p.code_rate=rate;
            // Synchronization is a real bound: SC uses an exact 128-sign
            // marker, OFDM has 256 held-out signs with an error allowance.
            // Do not advertise low-SNR LDPC operating points while ignoring
            // the stronger SNR needed to acquire/retain physical framing.
            const auto marker_floor=ofdm?6.+marker_bin_quantization_margin_db:13.;
            const auto target=std::max(marker_floor,decoder_snr(order,rate,c));
            const auto usable_band=band*std::min(1.,std::pow(10.,(sizing_snr-target)/10.));
            if(ofdm) {
                if(usable_band<1000)continue;
                p.ofdm_low_hz=500;p.ofdm_high_hz=canonical_frequency(500+usable_band);
                if(usable_band<4000)p.interleave_depth=1;
            } else {
                p.symbol_rate=canonical_frequency(std::min(maximum_baud(p),usable_band/(1+p.rolloff)));
                if(p.symbol_rate<100)p.interleave_depth=1;
            }
            if(!valid(p))continue;
            if(c==Channel::acoustic) {
                try {validate_fast_expected_snr(p,expected);}
                catch(const Error&) {continue;}
            }
            if(ofdm) {
                // Narrowing reduces data tones, so retaining eight LDPC frames
                // made channel refreshes drift from about 10 to 37/74 seconds
                // at Auto 3/0 dB. Keep the nominal refresh cadence where one
                // frame permits it. Powers of two are also explicit GUI choices.
                while(p.interleave_depth>1&&
                    total_interval_symbols(p,cycle_intervals(p))+1>refresh_blocks)
                    p.interleave_depth/=2;
                // A single fixed frame reduces bootstrap and source fill time
                // while retaining the receiver memory and pilot geometry.
                if(c==Channel::acoustic&&expected<=3.)p.interleave_depth=1;
            }
            // Count actual fixed-cycle, marker, pilot and padding overhead,
            // rather than selecting solely by constellation bits per symbol.
            const auto throughput=estimate_transmission(p,false,50000000).source_bps;
            if(throughput>best) {best=throughput;result.profile=p;}
        }
    }
    if(best==-1)throw Error("No implemented Fast waveform fits the requested SNR");
    validate_fast_expected_snr(result.profile,expected);
    if(!result.profile.acoustic_ofdm&&occupied_bandwidth_hz(result.profile)<band*.99)
        result.note+=" Narrow single-carrier presets retain about 13 dB selected-band SNR for marker acquisition.";
    return result;
}
}

SnrPreset resolve_snr_preset(Channel c,double expected) {
    // Match the clean acoustic defaults used by the GUI. Fade margin is an
    // explicit channel declaration, not a hidden cost of the CLI/API route.
    return resolve_snr_preset(c,expected,ChannelAssumptions{},OfdmPolicy::automatic);
}

Profile cable_apsk_profile(CodeRate rate) {
    auto p=profile(Channel::wire);
    p.constellation=cable_apsk_order;
    p.code_rate=rate;
    p.interleave_depth=16;
    p.extended_line_blocks=true;
    p.marker_spacing_intervals=dense_cable_marker_spacing;
    p.carrier_hz=9075.;
    p.symbol_rate=detail::dense_cable_apsk::symbol_rate;
    p.burst_data_cycles=detail::max_burst_data_cycles;
    p.burst_parity_cycles=rate==CodeRate::six_sevenths?detail::dense_apsk_burst_parity_cycles:3U;
    p.amplitude=.263729087;
    validate(p);
    return p;
}

Profile cable_tested_qam_profile() {
    return normalize_dense_cable_burst(burst_protected_profile(dense_wire_qam_profile(tested_wire_snr_db)));
}

std::optional<Profile> spread_qam_profile(Channel c,const ChannelAssumptions& assumptions,unsigned constellation) {
    validate(assumptions);
    if((constellation!=4&&constellation!=16)||
       (c!=Channel::ssb&&!acoustic_channel(c))||(assumptions.delay_ms==0.&&assumptions.doppler_hz==0.)||
       assumptions.selective_slow_depth>0.||assumptions.selective_fast_depth>0.)return {};
    if(constellation==4&&
       (assumptions.delay_ms*assumptions.margin*acoustic_spread_reserve>2.||
        assumptions.doppler_hz*assumptions.margin*acoustic_spread_reserve>1.))
        if(const auto narrow=narrow_acoustic_spread_qam(c,assumptions))return narrow;
    auto candidate=profile(c);
    candidate.extended_training=true;
    candidate.constellation=constellation;
    if(acoustic_channel(c)) {
        candidate.acoustic_ofdm=false;
        candidate.ofdm_training_blocks=16;
        candidate.code_rate=CodeRate::half;
        candidate.ldpc_frame_bits=16200;
        candidate.interleave_depth=1;
        candidate.marker_spacing_intervals=1;
        candidate.pilot_spacing_symbols=16;
        candidate.symbol_rate=250.;
        candidate.carrier_hz=4000.;
        candidate.rolloff=.10;
        candidate.amplitude=.30;
        try {validate_receiver_assumptions(candidate,assumptions);}
        catch(const Error&) {return {};}
        return candidate;
    }
    for(const auto rate:{250.,175.,125.}) {
        candidate.symbol_rate=rate;
        try {
            validate_receiver_assumptions(candidate,assumptions);
            return candidate;
        } catch(const Error&) {}
    }
    return {};
}

std::optional<Profile> spread_qpsk_profile(Channel c,const ChannelAssumptions& assumptions) {
    return spread_qam_profile(c,assumptions,4);
}

std::optional<Profile> spread_acoustic_ofdm_profile(Channel c,double expected,
                                                   const ChannelAssumptions& assumptions) {
    validate(assumptions);
    validate_expected_snr_range(c,expected);
    if(assumptions.delay_ms==0.&&assumptions.doppler_hz==0.)return {};
    return acoustic_spread_ofdm(c,expected,assumptions);
}

static SnrPreset resolve_channel_snr_preset(Channel c,double expected,const ChannelAssumptions& assumptions,OfdmPolicy policy) {
    validate(assumptions);
    detail::validate_channel_spread(c,assumptions);
    validate_expected_snr_range(c,expected);
    const bool reserve_for_fades=assumptions.delay_ms>0.||assumptions.doppler_hz>0.||
        assumptions.selective_slow_depth>0.||assumptions.selective_fast_depth>0.;
    if(reserve_for_fades) {
        if(assumptions.selective_slow_depth>0.||assumptions.selective_fast_depth>0.)
            throw Error("Fast receiver declarations do not support selective amplitude modulation; apply it as a diagnostic simulation effect");
        const auto ofdm=policy==OfdmPolicy::automatic?
            acoustic_spread_ofdm(c,expected,assumptions):std::nullopt;
        const auto margin=assumptions.margin*acoustic_spread_reserve;
        if(c==Channel::acoustic_short&&expected>=short_room_snr_db&&!(ofdm&&ofdm->ofdm_long_delay)&&
           (assumptions.delay_ms*margin>1.||assumptions.doppler_hz*margin>.5)) {
            if(const auto narrow=narrow_acoustic_spread_qam(c,assumptions)) {
                // This compact OFDM geometry missed opening in the room at
                // the spread served by the lower-band QAM tracker. Compare
                // the two room-qualified alternatives instead.
                if(policy==OfdmPolicy::automatic) {
                    if(const auto bank=parallel_acoustic_spread_fsk(c,expected,assumptions);
                       bank&&source_information_rate(*bank)>source_information_rate(*narrow))
                        return {*bank,expected,reference_bandwidth(c),
                            "Parallel FSK is faster than the room-qualified tracked single-carrier QAM."};
                }
                try {
                    validate_fast_expected_snr(*narrow,expected,assumptions);
                    return {*narrow,expected,reference_bandwidth(c),
                        "Tracked 4-QAM uses the lower acoustic band based on Short room acquisition tests."};
                } catch(const Error&) {
                    // The local tracker may be below its per-symbol floor.
                }
            }
        }
        if(ofdm) {
            if(short_moving_ofdm_lacks_room_reserve(*ofdm,assumptions)) {
                if(const auto bank=parallel_acoustic_spread_fsk(c,expected,assumptions))
                    return {*bank,expected,reference_bandwidth(c),
                        "Auto uses parallel FSK where moving 4-QAM lacks the measured Short acoustic room delay reserve."};
            }
            if(ofdm->ofdm_long_delay)
                return {*ofdm,expected,reference_bandwidth(c),
                    "Acoustic OFDM uses dense tracking tones for slow, delayed paths."};
            return {*ofdm,expected,reference_bandwidth(c),assumptions.doppler_hz>0.?
                "Acoustic OFDM selects tone spacing and pilot density to track the declared changing paths.":
                "Acoustic OFDM selects receiver overlap and timing for the declared stationary echoes."};
        }
        const auto expected_cn0=expected+10.*std::log10(reference_bandwidth(c));
        for(const auto order:{16U,4U}) {
            const auto coherent=spread_qam_profile(c,assumptions,order);
            if(!coherent||(!detail::uses_narrow_acoustic_tracking(*coherent)&&
                           !meets_tracked_qam_floor(order,expected_cn0)))continue;
            try {
                validate_fast_expected_snr(*coherent,expected,assumptions);
                return {*coherent,expected,reference_bandwidth(c),
                    coherent->constellation==16?
                        "Tracked single-carrier 16-QAM fits the declared spread and known signal-level floor.":
                        "Tracked single-carrier 4-QAM fits the declared spread and known signal-level floor."};
            } catch(const Error&) {
                // A slower FSK profile may be usable at this signal level.
            }
        }
        if(c==Channel::ssb&&expected>=tested_ssb_snr_db&&policy==OfdmPolicy::automatic) {
            if(const auto long_delay=radio_long_delay_profile(expected,assumptions))
                return {*long_delay,expected,reference_bandwidth(c),
                    "SSB uses interleaved 4-QAM OFDM and a dense masked tracking comb for slow, delayed paths."};
        }
        if(c!=Channel::acoustic_short)detail::validate_fsk_supported_expected_snr(expected,reference_bandwidth(c));
        const auto geometry=detail::qam_spread_bounds(assumptions);
        std::string fallback_reason;
        if(geometry.minimum_symbol_rate()>geometry.maximum_symbol_rate())
            fallback_reason="QAM needs at least "+number(geometry.minimum_symbol_rate(),4)+
                " symbols/s per carrier for Doppler and at most "+number(geometry.maximum_symbol_rate(),4)+
                " for delay. Auto uses the admitted FSK waveform.";
        else if(policy==OfdmPolicy::disabled)
            fallback_reason="OFDM is disabled. FSK fits the selected spread and Expected SNR.";
        else
            fallback_reason="FSK fits the selected spread and Expected SNR. Available QAM waveforms exceed their qualified bounds.";
        SnrPreset result{profile(c),expected,reference_bandwidth(c),std::move(fallback_reason)};
        if(policy==OfdmPolicy::automatic) {
            if(c==Channel::ssb&&expected>=tested_ssb_snr_db) {
                for(const auto mode:{fsk::parallel::ssb_dense_mode_id,fsk::parallel::ssb_mode_id}) {
                    auto parallel=profile(c);
                    apply_fsk_mode(parallel,mode);
                    try {
                        validate_receiver_assumptions(parallel,assumptions);
                        validate_fast_expected_snr(parallel,expected,assumptions);
                        result.profile=parallel;
                        result.note+=" "+std::to_string(parallel.fsk_groups)+
                            " parallel 125 Hz tone pairs share the SSB passband.";
                        return result;
                    } catch(const Error&) {
                        // Try the smaller bank or a single pair.
                    }
                }
            }
            if(const auto bank=parallel_acoustic_spread_fsk(c,expected,assumptions)) {
                result.profile=*bank;
                result.note+=" The 32-group FSK waveform uses 125 Hz tone separation within each pair.";
                return result;
            }
        }
        std::string physical_reason;
        // The catalog lists normal four-tone FSK before the wider fallback.
        for(const auto& mode:fsk_modes(c)) {
            auto candidate=profile(c);
            apply_fsk_mode(candidate,mode.id);
            try {
                validate(candidate);
                if(fsk::parallel::uses_bank(candidate)||fsk::uses_active_training(candidate))
                    validate_receiver_assumptions(candidate,assumptions);
            } catch(const Error& error) {physical_reason=error.what();continue;}
            try {
                const auto extended_binary=fsk::active::uses_extended_binary_envelope(candidate,assumptions);
                // These paths use local tone apertures with bounded capture
                // admission. The old OFF-aperture certificate is unrelated.
                if(fsk::parallel::uses_bank(candidate)||(fsk::uses_active_training(candidate)&&
                   (extended_binary||(acoustic_channel(c)&&assumptions.doppler_hz>0.)))) {
                    result.profile=candidate;
                    validate_fast_expected_snr(result.profile,expected,assumptions);
                    return result;
                }
                detail::validate_fsk_minimum_reference_work(candidate,assumptions);
                // Both peers use the same configured reference, never the
                // receiver-only device rate or converter choice. Actual input
                // geometry is admitted separately before samples are accepted.
                const auto bound=detail::fsk_waveform_reference(candidate,assumptions);
                if(!bound.admitted) {physical_reason=bound.reason;continue;}
                const auto work=detail::fsk_operational_work(candidate,bound);
                if(!work.admitted) {physical_reason=work.reason;continue;}
                result.profile=candidate;
                validate_fast_expected_snr(result.profile,expected);
                return result;
            } catch(const Error& error) {physical_reason=error.what();}
        }
        throw Error("No Fast FSK waveform is supported for this configuration: "+physical_reason);
    }
    const bool shifted_rf=assumptions.shift_hz>0.&&
        (assumptions.shared_reference?assumptions.baseband_ppm:assumptions.shift_ppm)>0.;
    const auto effective_policy=shifted_rf&&c==Channel::acoustic_short?OfdmPolicy::disabled:policy;
    auto result=resolve_snr_preset_impl(c,expected,effective_policy,assumptions);
    if(c==Channel::wire&&expected>=dense_wire_reference_snr_db&&!uses_cable_apsk(result.profile)) {
        result.profile=normalize_dense_cable_burst(burst_protected_profile(std::move(result.profile)));
        if(result.profile.burst_parity_cycles)
            result.note+=" Burst repair reserves three seconds during DATA.";
    }
    validate_waveform_assumptions(result.profile,assumptions);
    return result;
}

static SnrPreset resolve_fm_reference(double expected,const ChannelAssumptions& assumptions,OfdmPolicy policy) {
    validate(assumptions);
    validate_expected_snr_range(Channel::fm,expected);
    detail::validate_channel_spread(Channel::fm,assumptions);
    const auto reference=reference_bandwidth(Channel::fm);
    std::optional<SnrPreset> best;
    auto best_rate=0.;
    const auto consider=[&](Profile p,const char* note) {
        try {
            p=burst_protected_profile(p);
            validate_receiver_assumptions(p,assumptions);
            validate_fast_expected_snr(p,expected,assumptions);
            if(const auto rate=delivered_source_rate(p);rate>best_rate) {
                best_rate=rate;
                best=SnrPreset{p,expected,reference,note};
            }
        } catch(const Error&) {
            // Each receiver geometry has independent tracking and SNR limits.
        }
    };
    const bool spread=assumptions.delay_ms>0.||assumptions.doppler_hz>0.;
    if(policy==OfdmPolicy::automatic) {
        if(spread) {
            for(const auto choice:ssb_short_ofdm_choices) {
                if(const auto ofdm=radio_long_delay_profile(expected,assumptions,choice,Channel::fm))
                    consider(*ofdm,"FM uses prefix-free OFDM with masked tracking on the declared multipath.");
            }
        } else {
            const auto ofdm=stationary_radio_ofdm_profile(Channel::fm);
            consider(ofdm,"FM uses prefix-free OFDM and per-tone equalization for the stationary audio passband.");
        }
    }
    if(spread) {
        for(const auto baud:{900.,750.,500.})
            consider(fast_radio_tracked_profile(baud,Channel::fm),
                "FM uses tracked single-carrier 4-QAM on the declared multipath.");
    }
    if(best)return *best;
    return resolve_channel_snr_preset(Channel::fm,expected,assumptions,policy);
}

SnrPreset resolve_snr_preset(Channel c,double expected,const ChannelAssumptions& assumptions,OfdmPolicy policy) {
    if(c==Channel::fm&&expected>=tested_fm_snr_db)
        return resolve_fm_reference(expected,assumptions,policy);
    if(c==Channel::ssb&&expected>=tested_ssb_snr_db) {
        auto result=resolve_channel_snr_preset(c,expected,assumptions,policy);
        result.profile=burst_protected_profile(std::move(result.profile));
        const bool spread=assumptions.delay_ms>0.||assumptions.doppler_hz>0.;
        if(spread) {
            for(const auto baud:{900.,750.,500.}) {
                auto tracked=burst_protected_profile(fast_radio_tracked_profile(baud));
                try {
                    validate_receiver_assumptions(tracked,assumptions);
                    validate_fast_expected_snr(tracked,expected,assumptions);
                    if(delivered_source_rate(tracked)>delivered_source_rate(result.profile)) {
                        result.profile=std::move(tracked);
                        result.note="SSB uses tracked single-carrier 4-QAM with pilots matched to the declared spread.";
                    }
                } catch(const Error&) {
                    // Try the other tracking geometry or the admitted reference.
                }
            }
        }
        if(policy==OfdmPolicy::automatic&&spread) {
            for(const auto choice:ssb_short_ofdm_choices) {
                if(auto ofdm=radio_long_delay_profile(expected,assumptions,choice)) {
                    auto protected_profile=burst_protected_profile(std::move(*ofdm));
                    if(delivered_source_rate(protected_profile)>delivered_source_rate(result.profile)) {
                        result.profile=std::move(protected_profile);
                        result.note="SSB uses prefix-free OFDM with frequency and time interleaving across changing paths.";
                    }
                }
            }
        }
        if(policy==OfdmPolicy::automatic&&!spread) {
            try {
                auto ofdm=burst_protected_profile(stationary_radio_ofdm_profile());
                validate_receiver_assumptions(ofdm,assumptions);
                validate_fast_expected_snr(ofdm,expected,assumptions);
                if(delivered_source_rate(ofdm)>delivered_source_rate(result.profile)) {
                    result.profile=std::move(ofdm);
                    result.note="SSB uses prefix-free OFDM and per-tone equalization for a stationary passband.";
                }
            } catch(const Error&) {
                // The single-carrier profile has its own qualified clock bounds.
            }
        }
        if(result.profile.burst_parity_cycles)
            result.note+=" Cross-cycle erasure repair protects established DATA.";
        return result;
    }
    if(c==Channel::acoustic&&assumptions.doppler_hz>0.&&policy==OfdmPolicy::disabled) {
        try {
            auto shared=resolve_channel_snr_preset(Channel::acoustic_short,expected,assumptions,policy);
            if(detail::uses_narrow_acoustic_tracking(shared.profile)) {
                auto compact=bulk_with_short_waveform(shared.profile);
                validate_receiver_assumptions(compact,assumptions);
                validate_fast_expected_snr(compact,expected,assumptions);
                try {
                    auto native=resolve_channel_snr_preset(c,expected,assumptions,policy);
                    if(native.profile.modulation==ModulationFamily::qam)return native;
                } catch(const Error&) {
                    // The validated shared waveform remains available.
                }
                return {compact,expected,reference_bandwidth(c),
                    "Bulk uses room-qualified compact tracked 4-QAM with OFDM disabled."};
            }
        } catch(const Error&) {
            // Keep the original single-carrier resolver when reuse is not admitted.
        }
    }
    if(c!=Channel::acoustic||expected<bulk_room_snr_db||assumptions.doppler_hz==0.||policy==OfdmPolicy::disabled)
        return resolve_channel_snr_preset(c,expected,assumptions,policy);
    std::optional<SnrPreset> native;
    try {
        native=resolve_channel_snr_preset(c,expected,assumptions,policy);
        // Dense long-delay OFDM has an independently qualified tracking
        // aperture. Ordinary moving Bulk OFDM is qualified for a short
        // modeled path, and its receiver must also fit room reflections.
        constexpr double room_reference_ms=20.;
        const auto& p=native->profile;
        if(p.acoustic_ofdm&&(p.ofdm_long_delay||
            500.*p.ofdm_receiver_memory_samples/p.sample_rate>=room_reference_ms+assumptions.delay_ms*assumptions.margin))
            return *native;
    } catch(const Error&) {
        // Apply the matching acoustic receiver's admission to the same declaration.
    }
    try {
        auto shared=resolve_channel_snr_preset(Channel::acoustic_short,expected,assumptions,policy);
        if(fsk::parallel::matches(shared.profile)) {
            if(const auto narrow=narrow_acoustic_spread_qam(Channel::acoustic_short,assumptions)) {
                auto compact=bulk_with_short_waveform(*narrow);
                try {
                    validate_receiver_assumptions(compact,assumptions);
                    validate_fast_expected_snr(compact,expected,assumptions);
                    return {compact,expected,reference_bandwidth(c),
                        "Bulk uses room-qualified compact tracked 4-QAM for this spread."};
                } catch(const Error&) {
                    // Keep the admitted bank if the Bulk adaptation fails validation.
                }
            }
        }
        shared.profile=bulk_with_short_waveform(shared.profile);
        shared.note+=" Bulk uses the acoustic waveform qualified for this spread.";
        return shared;
    } catch(const Error&) {
        if(native)return *native;
        throw;
    }
}

namespace {
constexpr unsigned baseline_bandwidth_loss_percent=20;
constexpr unsigned ssb_baseline_bandwidth_loss_percent=5;
constexpr double wire_noise_margin_db=4.;
// The native 2 MiB cable run reported 0.25% decision-directed EVM,
// about 52 dB signal-to-error. Budget the additional dB separately.
constexpr double wire_signal_error_ratio_db=51.;
// Known-symbol wideband measurements support more headroom for the trained
// single-carrier cable receiver. Keep a reserve below the measured residual
// and apply it only inside the qualified full-band geometry.
constexpr double dense_wire_signal_error_ratio_db=54.;
constexpr double acoustic_noise_margin_db=7.;
constexpr double acoustic_signal_error_ratio_db=19.6;

struct GenerousMargins {
    unsigned bandwidth_loss_permille;
    double reference_noise_to_signal;
    double residual_error_to_signal;
};

GenerousMargins generous_margins(const Profile& profile,double declared,unsigned additional_loss) {
    const auto channel=profile.channel;
    const bool acoustic=acoustic_channel(channel);
    const bool wire=channel==Channel::wire;
    const bool ssb=channel==Channel::ssb;
    const bool fm=channel==Channel::fm;
    const auto baseline_loss=wire?0U:fm?1U:10U*(ssb?ssb_baseline_bandwidth_loss_percent:
        baseline_bandwidth_loss_percent);
    if(!std::isfinite(declared)||additional_loss>(999-baseline_loss)/10)
        throw Error("Fast Generous requires finite declared SNR and bandwidth loss below 100%");
    const auto noise_margin=acoustic?acoustic_noise_margin_db:wire_noise_margin_db;
    const auto band=expected_snr_reference_band(channel);
    const bool dense_wire=detail::uses_dense_cable_qam(profile)&&profile.interleave_depth==16&&
        profile.marker_spacing_intervals==dense_cable_marker_spacing&&
        occupied_lower_hz(profile)>=band.lower_hz-1e-6&&occupied_upper_hz(profile)<=band.upper_hz+1e-6;
    const auto signal_error=acoustic?acoustic_signal_error_ratio_db:
        dense_wire?dense_wire_signal_error_ratio_db:wire_signal_error_ratio_db;
    return {
        baseline_loss+10*additional_loss,
        std::pow(10.,(noise_margin-declared)/10.),
        std::pow(10.,-signal_error/10.)
    };
}

struct OfdmBins {
    std::size_t first,last;
    double spacing_hz;
    std::size_t count() const {return last-first+1;}
};

bool uses_stationary_cabled_ofdm(const Profile& p) {
    return p.acoustic_ofdm&&(p.channel==Channel::wire||acoustic_ofdm::stationary_radio_geometry(p));
}

OfdmBins active_ofdm_bins(const Profile& p) {
    return {
        static_cast<std::size_t>(std::ceil(p.ofdm_low_hz*p.ofdm_fft_size/p.sample_rate)),
        static_cast<std::size_t>(std::floor(p.ofdm_high_hz*p.ofdm_fft_size/p.sample_rate)),
        static_cast<double>(p.sample_rate)/p.ofdm_fft_size
    };
}

bool dense_stationary_acoustic_comb(const Profile& p,const ChannelAssumptions& assumptions) {
    return acoustic_channel(p.channel)&&p.acoustic_ofdm&&!p.ofdm_long_delay&&
        !acoustic_ofdm::MovingOfdmSchedule::matches(p)&&
        assumptions.delay_ms==0.&&assumptions.doppler_hz==0.;
}

constexpr auto stationary_marker_grid=2*acoustic_ofdm::short_marker_tones+2;

std::size_t short_stationary_pilot_stride(const Profile& p,std::size_t bins) {
    return std::max<std::size_t>(2,std::min<std::size_t>(p.ofdm_pilot_stride,bins/stationary_marker_grid));
}

bool retains_short_stationary_markers(std::size_t bins,std::size_t lost,std::size_t stride) {
    // Verification tones start at offset stride and recur every 2*stride.
    // A missing frequency interval can erase at most ceil(lost/(2*stride)).
    const auto spacing=2*stride;
    const auto markers=(bins+stride-1)/spacing;
    const auto erased=(lost+spacing-1)/spacing;
    return markers>=erased+acoustic_ofdm::short_marker_tones;
}

double surviving_fraction(double loss_percent) {
    return (100.-loss_percent)/100.;
}

double surviving_fraction(const GenerousBudget& budget) {
    if(budget.total_carriers)
        return static_cast<double>(budget.total_carriers-budget.lost_carriers)/budget.total_carriers;
    return surviving_fraction(budget.bandwidth_loss_percent);
}

bool uses_short_fsk_timing_budget(const Profile& p) {
    return uses_short_acoustic_waveform(p)&&fsk::uses_active_training(p)&&!fsk::parallel::uses_bank(p);
}

double short_fsk_design_snr(const GenerousMargins& margins,double surviving,double reference) {
    namespace receiver=fsk::active;
    // Charge the full modeled per-symbol residual even if it is concentrated
    // in the shortest calibration window. The receiver estimates variance
    // from raw samples, then scales it to its analysis rate. Use the lowest
    // supported native rate for this calibration allowance.
    const auto samples_per_symbol=fsk::symbol_period*fsk_public_minimum_hardware_rate;
    const auto calibration_samples=std::floor(receiver::startup_calibration_fraction*samples_per_symbol);
    const auto calibration_error=margins.residual_error_to_signal*samples_per_symbol/
        static_cast<double>(calibration_samples);
    const auto calibrated_tone=std::sqrt(surviving)-std::sqrt(calibration_error);
    const auto noise_density=margins.reference_noise_to_signal/reference+
        calibration_error/(.5*fsk_public_minimum_hardware_rate);
    if(!(calibrated_tone>0.))
        throw Error("Fast Short FSK has no calibration signal left after its acoustic residual allowance");
    return 10.*std::log10(calibrated_tone*calibrated_tone/(reference*noise_density));
}

void validate_short_fsk_tone_contrast(const Profile& p,const GenerousMargins& margins,
                                     double surviving,double reference) {
    namespace receiver=fsk::active;
    // Check the shorter tone observations separately. Bound each unit-norm
    // projection by the residual amplitude, including a coherent rival.
    const auto aperture=static_cast<double>(receiver::tone_observation_samples)/receiver::acquisition_analysis_rate;
    const auto projection_error=std::sqrt(margins.residual_error_to_signal*fsk::symbol_period/aperture);
    double overlap=0.;
    for(unsigned separation=1;separation<p.fsk_tones;++separation) {
        const auto x=std::numbers::pi*separation*p.fsk_spacing_hz/receiver::acquisition_analysis_rate;
        const auto length=receiver::tone_observation_samples;
        overlap=std::max(overlap,std::abs(std::sin(length*x)/(length*std::sin(x))));
    }
    const auto gap=std::sqrt(surviving)*(1.-overlap)-2.*projection_error;
    // A noise magnitude below half the gap in every projection preserves
    // all hard decisions in the opening and independent confirmation.
    // Bound that finite Gaussian tail separately from the timing screen.
    constexpr auto opening_observations=fsk::active_opening_symbols+
        fsk::active_startup_confirmation_slots+receiver::public_slots;
    constexpr double opening_error_probability=.05;
    const auto ambient_variance=margins.reference_noise_to_signal/(reference*aperture);
    const auto compared_projections=static_cast<double>(opening_observations*p.fsk_tones);
    if(!(gap>0.)||gap*gap<4.*ambient_variance*std::log(compared_projections/opening_error_probability))
        throw Error("Fast Short FSK lacks tone contrast under the modeled acoustic noise and residual");
}

double generous_qam_target_db(const Profile& p) {
    auto tracking_floor=qam_marker_esn0_floor(p);
    auto decoder_floor=decoder_snr(p.constellation,p.code_rate,p.channel);
    const bool coherent_cabled=(p.channel==Channel::wire||radio_audio_channel(p.channel))&&
        !p.acoustic_ofdm&&!uses_compact_cabled_qam(p)&&!detail::uses_local_qam_tracking(p);
    const bool supervised_wire=p.channel==Channel::wire&&p.extended_line_blocks&&
        p.constellation>=4096;
    if(detail::uses_dense_cable_qam(p)) {
        // A flat-band finite-code estimate alone admits rates that lose
        // rows through the common sound-server shoulder, even after
        // equalization. The measured-response holdouts at the 40 and 50 dB
        // design points bound the additional code-selection reserve.
        decoder_floor+=1.2;
    }
    if(coherent_cabled&&!supervised_wire) {
        // The coherent receiver needs usable decisions to retain pilot and
        // equalizer lock before any cycle can benefit from error correction.
        // For square QAM, the large-constellation two-axis lower bound on
        // correct decisions is (1 - erfc(sqrt(1.5 Es/N0/(M-1))))^2. Requiring
        // 90% correct gives an erfc argument of about 1.38. The ordinary
        // cable holdout lost acquisition at 64-QAM below this floor, while
        // 16-QAM could acquire at the same noise density and symbol rate.
        // SSB's held-out narrowband tests rejected the 16-point acquisition
        // candidate at 93% ideal decisions. Use the large-M 95% bound
        // (erfc(1.58) ≈ .025) for that clean coherent receiver.
        const auto axis_distance=radio_audio_channel(p.channel)?1.58:1.38;
        const auto tracking_snr=10.*std::log10((p.constellation-1)*axis_distance*axis_distance/1.5);
        tracking_floor=std::max(tracking_floor,tracking_snr);
        // The ordinary single-carrier receiver's equalized metrics need
        // additional margin over scalar decoder capacity. In the 16-QAM
        // cable control, 3 dB above the estimate lost most 8/9-rate frames,
        // and about 5 dB still lost an inner frame at rate 3/4.
        decoder_floor+=6.;
    }
    return std::max(tracking_floor,decoder_floor);
}

double generous_qam_target_db(const Profile& p,double surviving_carriers) {
    if(!uses_stationary_cabled_ofdm(p))return generous_qam_target_db(p);
    // Lost tones contribute no bit evidence. Charge the information rate
    // to the surviving tones before applying the finite-decoder allowance.
    const auto bits=std::log2(p.constellation)*code_rate_value(p.code_rate)/surviving_carriers;
    const auto decoder_floor=10.*std::log10(std::exp2(bits)-1.)+2.5;
    const auto rate=code_rate_value(p.code_rate);
    if(rate>=surviving_carriers)return std::numeric_limits<double>::infinity();
    // As erased carriers consume parity, reserve symbol quality in proportion
    // to the reduction in parity left for errors on the surviving carriers.
    const auto parity_reserve=10.*std::log10((1.-rate)/(surviving_carriers-rate));
    auto surviving_tone_floor=generous_qam_target_db(p);
    const bool dense_wire=p.channel==Channel::wire&&p.constellation>=wire_dense_ofdm_order;
    if(dense_wire||acoustic_ofdm::stationary_radio_geometry(p)) {
        // Use the conservative square-QAM two-axis decision bound before
        // charging the parity spent on missing tones. The radio shoulder and
        // notch tests use a 90% floor. Dense cable labels use 95% because
        // residual clock and equalizer error affect their closer spacing.
        const auto decision_axis_distance=dense_wire?1.58:1.38;
        const auto decision_floor=10.*std::log10((p.constellation-1)*
            decision_axis_distance*decision_axis_distance/1.5);
        surviving_tone_floor=std::max(surviving_tone_floor,decision_floor);
    }
    return std::max(surviving_tone_floor+parity_reserve,decoder_floor);
}

bool fit_stationary_acoustic_comb(Profile& p,std::size_t max_bins,unsigned loss_permille) {
    const auto bits_per_label=std::countr_zero(p.constellation);
    const auto coded_bits=cycle_intervals(p)*physical_interval_bits;
    const auto labels_per_cycle=(coded_bits+bits_per_label-1)/bits_per_label;
    const auto observations=p.ofdm_interleaved?2*labels_per_cycle:labels_per_cycle;
    const auto nonce_labels=(acoustic_ofdm::nonce_wire_bits(p)+bits_per_label-1)/bits_per_label;
    const auto lost=[&](std::size_t bins){return (bins*loss_permille+999)/1000;};
    std::size_t best_tiles=std::numeric_limits<std::size_t>::max(),best_bins=0,best_stride=0;
    const auto max_stride=short_stationary_pilot_stride(p,max_bins);
    for(std::size_t stride=2;stride<=max_stride;++stride) {
        // Each stride reserves one bin for tracking or verification. The
        // rounding of a lost bin or a marker can change viability by one.
        auto widest=max_bins;
        while(widest+2*stride>max_bins&&!retains_short_stationary_markers(widest,lost(widest),stride))--widest;
        const auto grid_min=stride==2?512:stride*stationary_marker_grid;
        if(widest<grid_min||!retains_short_stationary_markers(widest,lost(widest),stride))continue;
        const auto slots=widest*(stride-1)/stride;
        if(slots<nonce_labels)continue;
        const auto tiles=(observations+slots-1)/slots;
        const auto needed=std::max(nonce_labels,(observations+tiles-1)/tiles);
        auto bins=std::max(grid_min,(needed*stride+stride-2)/(stride-1));
        while(bins<widest&&!retains_short_stationary_markers(bins,lost(bins),stride))++bins;
        if(tiles<best_tiles||(tiles==best_tiles&&bins<best_bins)) {
            best_tiles=tiles;
            best_bins=bins;
            best_stride=stride;
        }
    }
    if(!best_bins)return false;
    const auto band=active_ofdm_bins(p);
    p.ofdm_pilot_stride=static_cast<unsigned>(best_stride);
    // Keep the filled band on the strongest part of the measured speaker
    // and microphone response when less than the full bandwidth will fit.
    p.ofdm_high_hz=std::min(p.ofdm_high_hz,(band.first+best_bins-1)*band.spacing_hz);
    return true;
}

std::optional<Profile> narrow_generous_qam(Profile p,const GenerousMargins& margins,
                                          const ChannelAssumptions& assumptions,
                                          bool keep_compact_opening=false) {
    if(p.ofdm_long_delay&&uses_short_acoustic_waveform(p)) {
        // Keep the FFT, equalizer memory, nonce and lower acoustic edge.
        // The narrower comb concentrates energy in the measured usable band.
        return narrow_short_long_delay(p,keep_compact_opening);
    }
    const bool compact_fm_ofdm=p.channel==Channel::fm&&
        acoustic_ofdm::short_radio_long_delay(p)&&p.ofdm_interleaved;
    if((p.ofdm_long_delay&&!compact_fm_ofdm)||acoustic_ofdm::MovingOfdmSchedule::matches(p)||
       detail::uses_local_qam_tracking(p))
        return std::nullopt;

    const std::size_t minimum_ofdm_bins=compact_fm_ofdm?
        acoustic_ofdm::short_radio_minimum_active_bins:512;
    const bool dense_comb=dense_stationary_acoustic_comb(p,assumptions);
    auto fraction=dense_comb?1.:surviving_fraction(margins.bandwidth_loss_permille/10.);
    if(p.acoustic_ofdm&&!dense_comb&&margins.bandwidth_loss_permille)
        fraction-=1./minimum_ofdm_bins; // bound the round-up of erased bins
    const bool cabled_ofdm=uses_stationary_cabled_ofdm(p);
    const auto decoder_target=generous_qam_target_db(p,cabled_ofdm?fraction:1.);
    // OFDM Es/N0 divides C/N0 by occupied bandwidth. In single-carrier
    // QAM it divides by the symbol rate, leaving a rolloff factor in Es/N0.
    const auto energy_factor=p.acoustic_ofdm?1.:1.+p.rolloff;
    const auto width_for_target=[&](double target_db) {
        const auto target=std::pow(10.,(target_db+marker_bin_quantization_margin_db)/10.);
        const auto noise_limit=(cabled_ofdm?1.:fraction)*energy_factor/target-margins.residual_error_to_signal;
        return reference_bandwidth(p.channel)*noise_limit/margins.reference_noise_to_signal;
    };
    auto width=width_for_target(decoder_target);
    if(cabled_ofdm&&width<.5*occupied_bandwidth_hz(p)) {
        // Severe narrowing leaves fewer independent frequency observations
        // per tile. Keep the measured half-rate 4-QAM decoding reserve.
        if(p.constellation!=4||p.code_rate!=CodeRate::half)return std::nullopt;
        width=width_for_target(std::max(8.25,decoder_target));
    }
    if(!(width>0.))
        return std::nullopt;
    if(p.acoustic_ofdm) {
        const auto bins=active_ofdm_bins(p);
        const auto count=std::floor(width/bins.spacing_hz);
        if(count<minimum_ofdm_bins)return std::nullopt;
        if(dense_comb) {
            const auto max_bins=static_cast<std::size_t>(std::min(count,static_cast<double>(bins.count())));
            return fit_stationary_acoustic_comb(p,max_bins,margins.bandwidth_loss_permille)&&valid(p)?
                std::optional<Profile>(p):std::nullopt;
        }
        if(count>=bins.count())return std::nullopt;
        const auto new_count=static_cast<std::size_t>(count);
        const auto first=bins.first+(bins.count()-new_count)/2;
        const auto last=first+new_count-1;
        p.ofdm_low_hz=std::max(p.ofdm_low_hz,first*bins.spacing_hz);
        p.ofdm_high_hz=std::min(p.ofdm_high_hz,last*bins.spacing_hz);
        if(cabled_ofdm) {
            // Keep refreshes within a physical observation horizon when the
            // narrower band would otherwise stretch a full cycle for minutes.
            const auto tile_seconds=double(p.ofdm_fft_size)/p.sample_rate;
            while(p.interleave_depth>1&&valid(p)&&
                  total_interval_symbols(p,cycle_intervals(p))*tile_seconds>90.)
                p.interleave_depth/=2;
        }
    } else {
        auto baud=canonical_frequency(width/energy_factor);
        if(baud>=p.symbol_rate)
            return std::nullopt;
        if(baud<64.) {
            // Use the qualified narrow timing only when the same energy
            // budget can support it. Diffuse and selective channels still
            // pass through the ordinary receiver-assumption validation.
            if(baud<detail::slow_compact_qam_baud||!detail::supports_slow_compact_qam(p))
                return std::nullopt;
            baud=detail::slow_compact_qam_baud;
        }
        p.symbol_rate=baud;
    }
    return valid(p)?std::optional<Profile>(p):std::nullopt;
}
}

GenerousBudget generous_budget(const Profile& p,double declared_snr_db,unsigned additional_loss_percent) {
    validate(p);
    const auto margins=generous_margins(p,declared_snr_db,additional_loss_percent);
    const auto reference=reference_bandwidth(p.channel);
    auto bandwidth=occupied_bandwidth_hz(p);
    GenerousBudget budget{declared_snr_db,0.,0.,0.,margins.bandwidth_loss_permille/10.,0,0};
    if(p.acoustic_ofdm) {
        const auto bins=active_ofdm_bins(p);
        budget.total_carriers=bins.count();
        bandwidth=bins.count()*bins.spacing_hz;
    } else if(p.modulation==ModulationFamily::fsk&&p.fsk_groups>1) {
        budget.total_carriers=p.fsk_groups;
    }
    if(budget.total_carriers)
        budget.lost_carriers=(budget.total_carriers*margins.bandwidth_loss_permille+999)/1000;

    const auto fraction=surviving_fraction(budget);
    if(!(fraction>0.))
        throw Error("Fast Generous bandwidth allowance leaves no surviving carriers");
    // Surviving carriers retain their individual signal powers. The
    // integrated design SNR also charges the power in the erased carriers.
    const auto noise=margins.reference_noise_to_signal*(bandwidth/reference)+margins.residual_error_to_signal;
    budget.usable_bandwidth_hz=fraction*bandwidth;
    budget.design_snr_db=10.*std::log10(budget.usable_bandwidth_hz/(reference*noise));
    if(uses_short_fsk_timing_budget(p))
        budget.design_snr_db=short_fsk_design_snr(margins,fraction,reference);
    if((uses_short_acoustic_waveform(p)||p.channel==Channel::ssb)&&fsk::parallel::matches_single(p)) {
        // The two tones carry equal mean power. Charge the full power loss
        // to one alternative because the opening compares both tones.
        const auto weakest_tone=2.*fraction-1.;
        if(!(weakest_tone>0.))
            throw Error("Fast 125 Hz FSK cannot reserve the loss of a complete tone");
        budget.design_snr_db+=10.*std::log10(weakest_tone/fraction);
    }
    budget.capacity_bps=budget.usable_bandwidth_hz*std::log1p(1./noise)/std::numbers::ln2;
    if(!std::isfinite(budget.design_snr_db)||!std::isfinite(budget.capacity_bps)||!(budget.capacity_bps>0.))
        throw Error("Fast Generous requires a positive finite channel budget");
    return budget;
}

static SnrPreset resolve_generous_channel_preset(const SnrPreset& tested,double declared_snr_db,
                                    unsigned additional_loss_percent,const ChannelAssumptions& assumptions,
                                    OfdmPolicy policy,bool for_bulk=false) {
    if(tested.generous)
        throw Error("Fast Generous must start from the Tested preset");
    const auto& tested_waveform=tested.profile;
    auto base=tested_waveform;
    if(uses_cable_apsk(tested_waveform)) {
        // The dense QAM family supplies the candidate geometry for
        // margin-adjusted operation below the 24-bit APSK admission floor.
        base=cable_tested_qam_profile();
        base.sample_rate=tested_waveform.sample_rate;
        base.line_code=tested_waveform.line_code;
        base.differential_encoding=tested_waveform.differential_encoding;
        base.timing_marker=tested_waveform.timing_marker;
        base.preamble_marker=tested_waveform.preamble_marker;
        base.terminator_marker=tested_waveform.terminator_marker;
    }
    if(detail::uses_dense_cable_qam(base))base.amplitude=wire_reference_amplitude;
    validate(base);
    validate(assumptions);
    detail::validate_channel_spread(base.channel,assumptions);
    const auto margins=generous_margins(base,declared_snr_db,additional_loss_percent);
    const auto reference=reference_bandwidth(base.channel);
    const auto tested_rate=source_information_rate(tested_waveform);
    const auto tested_delivered_rate=delivered_source_rate(tested_waveform);
    const bool allow_multicarrier=policy==OfdmPolicy::automatic;
    const bool radio_spread=radio_audio_channel(base.channel)&&(assumptions.delay_ms>0.||assumptions.doppler_hz>0.);
    auto best_rate=0.;
    std::optional<SnrPreset> best;
    std::string reason;
    std::string reference_reason;
    std::string bank_reason;
    std::string tracked_reason;
    const auto apply_reference_framing=[&](Profile& p) {
        p.line_code=base.line_code;
        p.differential_encoding=base.differential_encoding;
        p.timing_marker=base.timing_marker;
        p.terminator_marker=base.terminator_marker;
        p.preamble_marker=base.preamble_marker;
        p.extended_training=base.extended_training||p.extended_training;
    };
    const auto consider=[&](Profile p,bool rank_delivered=false) {
        try {
            if(detail::uses_fast_radio_qam_tracking(p)) {
                // Keep the same diffuse spread reserve used by the other
                // adaptive receivers before approaching either physical
                // symbol-rate limit. This gives a half-symbol delay bound
                // and five symbols per Doppler interval after padding.
                const auto spread=detail::qam_spread_bounds(assumptions);
                if(p.symbol_rate*acoustic_spread_reserve>spread.maximum_symbol_rate()||
                   p.symbol_rate<acoustic_spread_reserve*spread.minimum_symbol_rate())
                    throw Error("Fast Generous tracked radio QAM lacks the diffuse spread reserve");
            }
            if(!uses_cable_apsk(p)&&(base.burst_parity_cycles||
               (base.channel==Channel::ssb&&tested.expected_snr_db>=tested_ssb_snr_db)))
                p=burst_protected_profile(std::move(p));
            const auto budget=generous_budget(p,declared_snr_db,additional_loss_percent);
            if(budget.total_carriers&&code_rate_value(p.code_rate)>=surviving_fraction(budget))
                throw Error("Fast coding rate leaves no reserve for the erased carriers");
            if(uses_fast_acoustic_opening(p)) {
                const auto observations=acoustic_ofdm::long_delay_observation_count(p);
                const auto lost=(observations*budget.lost_carriers+budget.total_carriers-1)/budget.total_carriers;
                // The compact schedule still has two independently
                // addressed observations after a contiguous loss of up to
                // half its four frequency observations. Validate marker
                // support and code/energy reserve independently below.
                // Bulk retains its established longer settling schedule.
                if(2*lost>observations||(for_bulk&&2*lost==observations))
                    p.ofdm_training_blocks=profile(p.channel).ofdm_training_blocks;
            }
            const bool cabled_ofdm=uses_stationary_cabled_ofdm(p);
            if(cabled_ofdm&&code_rate_value(p.code_rate)>surviving_fraction(budget)*code_rate_value(base.code_rate))
                throw Error("Fast OFDM coding rate after carrier loss exceeds the Tested code rate");
            if(p.ofdm_long_delay) {
                // The narrow radio comb holds two markers per 12 bins. The
                // acoustic comb holds one per eight. Charge whole periods
                // at the edge of a contiguous missing band.
                const auto marker_tones=radio_audio_channel(p.channel)?budget.total_carriers/6:
                    budget.total_carriers/acoustic_ofdm::long_delay_marker_stride;
                const auto lost_markers=radio_audio_channel(p.channel)?2*((budget.lost_carriers+11)/12):
                    (budget.lost_carriers+acoustic_ofdm::long_delay_marker_stride-1)/acoustic_ofdm::long_delay_marker_stride;
                const auto minimum=acoustic_ofdm::short_radio_long_delay(p)?
                    acoustic_ofdm::short_radio_minimum_held_tones:acoustic_ofdm::short_marker_tones;
                if(marker_tones<lost_markers+minimum)
                    throw Error("Fast long-delay OFDM has too few held marker tones after the modeled band loss");
            }
            auto admission_snr=budget.design_snr_db;
            if(cabled_ofdm)admission_snr-=10.*std::log10(surviving_fraction(budget));
            if(dense_stationary_acoustic_comb(p,assumptions)) {
                const auto stride=short_stationary_pilot_stride(p,budget.total_carriers);
                if(!retains_short_stationary_markers(budget.total_carriers,budget.lost_carriers,stride))
                    throw Error("Fast stationary OFDM has too few held marker tones after the modeled band loss");
                // A held tone is evaluated at its own SNR. The deleted
                // bins reduce total capacity, but leave that tone's power.
                admission_snr-=10.*std::log10(surviving_fraction(budget));
            }
            if((uses_short_acoustic_waveform(p)&&fsk::parallel::matches(p))||fsk::parallel::matches_ssb(p)) {
                const auto missing_limit=fsk::parallel::matches_ssb(p)?1U:
                    p.fsk_observations>1?fsk::parallel::diverse_short_bank_max_missing_groups:
                    fsk::parallel::short_bank_max_missing_groups;
                if(budget.lost_carriers>missing_limit)
                    throw Error("Fast parallel FSK cannot reserve the requested lost groups");
                // The surviving pairs retain their individual power. Undo
                // the aggregate loss before the full-bank validator divides
                // by the configured group count to obtain per-pair SNR.
                admission_snr-=10.*std::log10(surviving_fraction(budget));
            }
            validate_fast_expected_snr(p,admission_snr,assumptions);
            if(uses_short_fsk_timing_budget(p))
                validate_short_fsk_tone_contrast(p,margins,surviving_fraction(budget),reference);
            if(p.modulation==ModulationFamily::qam&&!uses_cable_apsk(p)&&
               qam_design_esn0_db(p,admission_snr+10.*std::log10(reference),assumptions)<
                   generous_qam_target_db(p,cabled_ofdm?surviving_fraction(budget):1.))
                throw Error("Fast design SNR falls below the QAM tracking or finite-code estimate");
            const auto rate=source_information_rate(p);
            if(rate>=budget.capacity_bps)
                throw Error("Fast source rate meets or exceeds the surviving-band capacity bound");
            if(rate>tested_rate||delivered_source_rate(p)>tested_delivered_rate)
                throw Error("Fast source rate exceeds the Tested waveform's source rate");
            if(!p.acoustic_ofdm&&
               estimate_transmission(p,false,0).seconds>=max_loopback_audio_seconds)
                throw Error("Fast waveform cannot fit a minimum transfer within the live loopback audio limit");
            if(p.modulation==ModulationFamily::fsk&&!fsk::parallel::uses_bank(p)&&!fsk::uses_active_training(p))
                detail::validate_fsk_minimum_reference_work(p,assumptions);
            validate_receiver_assumptions(p,assumptions);
            // Select the waveform by independently decodable row throughput.
            // Erasure-group overhead affects delivered rate and airtime. It
            // does not promote a different inner modem at a cost in ordinary
            // row failures, which could consume the interruption reserve.
            const auto candidate_rate=radio_audio_channel(p.channel)?delivered_source_rate(p):rate;
            bool preferred=candidate_rate>best_rate;
            if(rank_delivered) {
                const auto delivered=delivered_source_rate(p);
                const auto previous=best?delivered_source_rate(best->profile):0.;
                // The qualified shaped cable candidate takes the equal-rate
                // tie: it passed both response arms at its admitted floor.
                preferred=delivered>previous||(best&&delivered==previous&&
                    uses_cable_apsk(p)&&!uses_cable_apsk(best->profile));
            }
            if(preferred) {
                best_rate=candidate_rate;
                best=SnrPreset{p,admission_snr,reference,
                    "Theoretical reserve for "+number(budget.bandwidth_loss_percent,4)+
                    "% bandwidth loss. Design SNR "+number(budget.design_snr_db,4)+" dB.",budget};
            }
            return true;
        } catch(const Error& error) {
            reason=error.what();
            if(base.channel==Channel::acoustic_short) {
                if(p.acoustic_ofdm&&base.acoustic_ofdm&&reference_reason.empty())
                    reference_reason=reason;
                if(fsk::parallel::matches(p)&&bank_reason.empty())bank_reason=reason;
                if(detail::uses_narrow_acoustic_tracking(p)&&tracked_reason.empty())tracked_reason=reason;
            }
            return false;
        }
    };

    const auto search_qam=[&](const Profile& geometry) {
        constexpr std::array rates{CodeRate::nine_tenths,CodeRate::eight_ninths,CodeRate::seven_ninths,
            CodeRate::three_quarters,CodeRate::two_thirds,CodeRate::half};
        auto max_code_rate=std::min(code_rate_value(base.code_rate),code_rate_value(geometry.code_rate));
        auto max_order=std::min(base.constellation,geometry.constellation);
        if(geometry.channel==Channel::wire&&geometry.acoustic_ofdm&&margins.bandwidth_loss_permille>20)
            max_order=std::min(max_order,wire_qam_order_with_carrier_loss);
        if(acoustic_ofdm::stationary_radio_geometry(geometry)&&margins.bandwidth_loss_permille) {
            // Use the independently verified constellation and code envelope
            // for a fixed SSB filter with missing tones. The energy, parity
            // and carrier-count calculations further reduce this envelope.
            max_order=std::min(max_order,ssb_qam_order_with_carrier_loss);
            max_code_rate=std::min(max_code_rate,code_rate_value(CodeRate::seven_ninths));
        }
        for(auto constellation=max_order;constellation>=4;constellation/=4) {
            for(const auto rate:rates) {
                if(code_rate_value(rate)>max_code_rate)continue;
                auto p=geometry;
                p.constellation=constellation;
                p.code_rate=rate;
                if(detail::uses_local_qam_tracking(p)!=detail::uses_local_qam_tracking(geometry))continue;
                if(!consider(p)) {
                    if(const auto narrow=narrow_generous_qam(p,margins,assumptions,!for_bulk))consider(*narrow);
                }
                if(best_rate==tested_rate)return;
            }
        }
    };
    if(base.channel==Channel::wire&&base.modulation==ModulationFamily::qam&&
       !base.acoustic_ofdm&&allow_multicarrier) {
        // Keep the Tested constellation/rate and throughput ceilings while
        // letting the cable's stationary per-tone receiver model carrier loss.
        auto wide=wire_ofdm_profile(true);
        // Removing the loss reserve does not by itself qualify a stronger
        // inner code on this receiver. Rate 8/9 failed even on flat cable.
        wide.code_rate=CodeRate::seven_ninths;
        apply_reference_framing(wide);
        search_qam(wide);
        if(best&&best->profile.constellation>=1024&&
           best->profile.ofdm_low_hz==wide.ofdm_low_hz&&best->profile.ofdm_high_hz==wide.ofdm_high_hz) {
            // Keep the denser timing comb. More LDPC frames per row reduce
            // padding and refresh overhead, and the longer Arbitrary blocks
            // still reset the differential code each pair.
            auto bulk=best->profile;
            bulk.interleave_depth=16;
            bulk.extended_line_blocks=true;
            if(delivered_source_rate(burst_protected_profile(bulk))>delivered_source_rate(best->profile))
                consider(bulk);
        }
        if(base.constellation>=wire_dense_ofdm_order&&margins.bandwidth_loss_permille<=20) {
            // Full-band stationary cable holdouts qualified this comb and
            // rate with clock error, a notch and three seconds of loss.
            // Apply the same channel budget and Tested ceilings to every
            // declaration. The observations did not qualify a narrower comb.
            auto dense=wide;
            dense.constellation=wire_dense_ofdm_order;
            dense.code_rate=CodeRate::seven_ninths;
            dense.interleave_depth=16;
            dense.extended_line_blocks=true;
            if(!best||delivered_source_rate(burst_protected_profile(dense))>delivered_source_rate(best->profile))
                consider(dense);
        }
    }
    if(radio_audio_channel(base.channel)&&!radio_spread&&!base.acoustic_ofdm&&allow_multicarrier) {
        auto wide=stationary_radio_ofdm_profile(base.channel);
        apply_reference_framing(wide);
        search_qam(wide);
    }
    if(radio_spread&&allow_multicarrier&&(!base.acoustic_ofdm||acoustic_ofdm::short_radio_long_delay(base))) {
        for(const auto choice:ssb_short_ofdm_choices) {
            if(auto ofdm=radio_long_delay_profile(tested.expected_snr_db,assumptions,choice,base.channel)) {
                apply_reference_framing(*ofdm);
                if(!consider(*ofdm)&&base.channel==Channel::fm) {
                    if(auto narrowed=narrow_generous_qam(*ofdm,margins,assumptions))consider(*narrowed);
                }
            }
        }
    }
    if(radio_spread) {
        for(const auto baud:{900.,750.,500.}) {
            auto tracked=fast_radio_tracked_profile(baud,base.channel);
            apply_reference_framing(tracked);
            search_qam(tracked);
        }
    }
    if(base.modulation==ModulationFamily::qam&&(allow_multicarrier||!base.acoustic_ofdm)&&
       !(base.channel==Channel::wire&&!base.acoustic_ofdm&&best)) {
        auto geometry=base;
        if(base.channel==Channel::wire&&base.extended_line_blocks) {
            geometry.interleave_depth=8;
            geometry.extended_line_blocks=false;
            geometry.marker_spacing_intervals=profile(Channel::wire).marker_spacing_intervals;
        }
        // Two independently masked observations cover additional band loss
        // that exceeded the single-observation Bulk LDPC margin.
        if(waveform_channel(geometry)==Channel::acoustic&&additional_loss_percent>0&&
           dense_stationary_acoustic_comb(geometry,assumptions)) {
            geometry.ofdm_interleaved=true;
            geometry.interleave_depth=4;
        }
        search_qam(geometry);
    }

    if(base.channel==Channel::wire&&!base.acoustic_ofdm&&!margins.bandwidth_loss_permille&&
       assumptions.shift_hz==0.&&within_nominal_crystal_envelope(assumptions)) {
        // A supervised equalizer and independently held pilots support the
        // flat-cable candidates. Select with the same channel budget and
        // Tested ceilings, using delivered file rate to include repair.
        constexpr std::array choices{std::pair{4096U,CodeRate::eight_ninths},
            std::pair{4096U,CodeRate::nine_tenths},std::pair{16384U,CodeRate::eight_ninths},
            std::pair{65536U,CodeRate::five_sixths},std::pair{65536U,CodeRate::eight_ninths},
            // The punctured 65,536-QAM 6/7 candidate lost rows at the
            // 50 dB design point. The unpunctured 18-bit candidate passed
            // independent shared-route holdouts at the Baseline budget.
            std::pair{262144U,CodeRate::eight_ninths}};
        for(const auto& [order,rate]:choices) {
            // At a lower order, a higher code rate can still carry fewer
            // information bits than Tested. Use the common source-rate and
            // design-SNR checks, subject to the qualified rates per order.
            if(order>base.constellation||(order==base.constellation&&
               code_rate_value(rate)>code_rate_value(base.code_rate)))continue;
            auto dense=base;
            dense.constellation=order;
            dense.code_rate=rate;
            dense.interleave_depth=16;
            dense.extended_line_blocks=true;
            consider(dense,true);
        }
        for(const auto& choice:generous_cable_apsk_choices) {
            auto shaped=cable_apsk_profile();
            shaped.constellation=1u<<choice.width;
            shaped.cable_apsk_shape=choice.shape;
            shaped.code_rate=choice.rate;
            shaped.amplitude=choice.amplitude;
            shaped.sample_rate=base.sample_rate;
            apply_reference_framing(shaped);
            consider(shaped,true);
        }
    }

    const auto rf_ppm=assumptions.shared_reference?assumptions.baseband_ppm:assumptions.shift_ppm;
    if(base.channel==Channel::ssb&&!base.acoustic_ofdm&&base.symbol_rate==1900.&&
       assumptions.shift_hz>0.&&rf_ppm>0.) {
        // Keep the receiver's qualified symbol geometry and tighten the
        // pilot spacing for the lower-order link. The common solver still
        // budgets ambient noise, implementation residual and band loss.
        auto tracked=base;
        tracked.constellation=16;
        tracked.code_rate=CodeRate::two_thirds;
        tracked.interleave_depth=1;
        tracked.pilot_spacing_symbols=64;
        search_qam(tracked);
    }

    if(!best) {
        if(auto narrow=narrow_acoustic_spread_qam(base.channel,assumptions)) {
            apply_reference_framing(*narrow);
            search_qam(*narrow);
        }
    }
    if(!best&&(base.channel==Channel::wire||radio_audio_channel(base.channel))) {
        // Use the same fixed compact receiver geometries as the acoustic
        // paths when the wideband choices cannot meet the symbol energy floor.
        auto compact=profile(base.channel);
        compact.constellation=4;
        compact.code_rate=CodeRate::half;
        compact.ldpc_frame_bits=1944;
        compact.interleave_depth=1;
        compact.marker_spacing_intervals=1;
        // Keep the compact radio transmit level when the same fallback
        // is inherited from a spread preset with a different crest factor.
        if(!radio_spread)
            compact.amplitude=base.acoustic_ofdm?base.amplitude*std::sqrt(2.)/4.5:base.amplitude;
        apply_reference_framing(compact);
        compact.symbol_rate=125.;
        compact.carrier_hz=1500.;
        compact.rolloff=.10;
        compact.pilot_spacing_symbols=16;
        consider(compact);
        if(radio_audio_channel(base.channel)) {
            compact.symbol_rate=detail::narrow_radio_compact_qam_baud;
            consider(compact);
        }
        compact.symbol_rate=detail::slow_compact_qam_baud;
        compact.carrier_hz=1800.;
        compact.rolloff=.20;
        compact.pilot_spacing_symbols=32;
        consider(compact);
        compact.symbol_rate=detail::slowest_compact_qam_baud;
        consider(compact);
    }
    if(!best&&base.acoustic_ofdm) {
        // Keep OFDM when it fits. Otherwise start from the channel's
        // existing single-carrier receiver geometry, before applying the
        // same lower-SNR calculation.
        std::optional<Profile> single_carrier;
        try {
            if(assumptions.delay_ms>0.||assumptions.doppler_hz>0.)
                single_carrier=spread_qam_profile(base.channel,assumptions,4);
            else
                single_carrier=resolve_snr_preset(base.channel,tested.expected_snr_db,
                                                 assumptions,OfdmPolicy::disabled).profile;
        } catch(const Error& error) {
            // The channel may have no supported single-carrier Auto geometry.
            reason=error.what();
        }
        if(single_carrier&&single_carrier->modulation==ModulationFamily::qam&&!single_carrier->acoustic_ofdm) {
            apply_reference_framing(*single_carrier);
            search_qam(*single_carrier);
        }
    }
    // A qualified compact carrier can avoid the spectral loss across the
    // wide FSK bank. Its usual spread and SNR checks still apply.
    const bool prefer_compact_qam=for_bulk&&best&&detail::uses_narrow_acoustic_tracking(best->profile);
    if(!best||(base.channel==Channel::acoustic_short&&base.modulation==ModulationFamily::fsk&&
               allow_multicarrier&&best_rate<tested_rate&&!prefer_compact_qam)) {
        // The 125 Hz pair and the parallel bank share a constellation and
        // have separate schedules. Compare their framed source rates.
        if(base.modulation==ModulationFamily::fsk&&(allow_multicarrier||base.fsk_groups==1))
            consider(base);
        const auto consider_fsk=[&](std::string_view id,unsigned observations=1) {
            auto candidate=profile(base.channel);
            apply_fsk_mode(candidate,id);
            apply_reference_framing(candidate);
            candidate.fsk_observations=observations;
            consider(candidate);
        };
        if(allow_multicarrier&&fsk::parallel::supports_channel(base.channel))
            consider_fsk(fsk::parallel::mode_id);
        if(allow_multicarrier&&base.channel==Channel::ssb) {
            consider_fsk(fsk::parallel::ssb_dense_mode_id);
            consider_fsk(fsk::parallel::ssb_mode_id);
        }
        for(const auto& mode:fsk_modes(base.channel))
            consider_fsk(mode.id);
        // Keep an already qualified waveform when its modeled margins fit.
        // The diversity schedule fills the gap when all ordinary choices
        // fail their spread, SNR, or bandwidth-loss checks.
        if(!best&&allow_multicarrier&&base.channel==Channel::acoustic_short)
            consider_fsk(fsk::parallel::mode_id,fsk::parallel::diversity_observations);
    }
    if(!best) {
        const auto& multicarrier_reason=reference_reason.empty()?bank_reason:reference_reason;
        if(!tracked_reason.empty())reason="Tracked 4-QAM: "+tracked_reason+". FSK: "+reason;
        if(!multicarrier_reason.empty()&&multicarrier_reason!=reason)
            reason=multicarrier_reason+". Single-carrier fallbacks: "+reason;
        throw Error("No supported Fast Generous waveform fits the Tested reference: "+reason);
    }
    return *best;
}

static SnrPreset resolve_generous_unextended(const SnrPreset& tested,double declared_snr_db,
                                    unsigned additional_loss_percent,const ChannelAssumptions& assumptions,
                                    OfdmPolicy policy,bool baseline) {
    // Explicit stationary delay has its own numerical reference.
    if(tested.profile.channel!=Channel::acoustic||
       (assumptions.doppler_hz==0.&&assumptions.delay_ms>0.))
        return resolve_generous_channel_preset(tested,declared_snr_db,additional_loss_percent,assumptions,policy);
    if(tested.generous)
        throw Error("Fast Generous must start from the Tested preset");
    validate(tested.profile);
    const auto short_reference=[&] {
        try {return resolve_snr_preset(Channel::acoustic_short,short_room_snr_db,assumptions,policy);}
        catch(const Error&) {
            if(policy==OfdmPolicy::automatic)throw;
            return resolve_snr_preset(Channel::acoustic_short,short_room_snr_db,assumptions,OfdmPolicy::automatic);
        }
    }();
    auto shared_reference=short_reference;
    auto& p=shared_reference.profile;
    const auto& base=tested.profile;
    p.line_code=base.line_code;
    p.differential_encoding=base.differential_encoding;
    p.timing_marker=base.timing_marker;
    p.terminator_marker=base.terminator_marker;
    p.preamble_marker=base.preamble_marker;
    p.extended_training=base.extended_training||p.extended_training;

    // Corresponding menu entries share acoustic eligibility. For Baseline,
    // compare each profile at its own Tested reference.
    const auto common_snr=baseline?short_reference.expected_snr_db:declared_snr_db;
    auto shared=resolve_generous_channel_preset(shared_reference,common_snr,additional_loss_percent,assumptions,policy,true);
    if(common_snr!=declared_snr_db)
        shared=resolve_generous_channel_preset(shared_reference,declared_snr_db,additional_loss_percent,assumptions,policy,true);
    shared.profile=bulk_with_short_waveform(shared.profile);
    if(!base.short_acoustic_waveform) {
        try {
            auto native=resolve_generous_channel_preset(tested,declared_snr_db,additional_loss_percent,assumptions,policy);
            if(source_information_rate(native.profile)>=source_information_rate(shared.profile))
                return native;
        } catch(const Error&) {
            // The shared acoustic waveform already passed the margin checks.
        }
    }
    validate_receiver_assumptions(shared.profile,assumptions);
    validate_fast_expected_snr(shared.profile,shared.expected_snr_db,assumptions);
    return shared;
}

SnrPreset resolve_generous_snr_preset(const SnrPreset& tested,double declared_snr_db,
                                    unsigned additional_loss_percent,const ChannelAssumptions& assumptions,
                                    OfdmPolicy policy,bool baseline) {
    if(tested.profile.generous_preamble)throw Error("Fast Generous must start from the Tested preset");
    auto preset=resolve_generous_unextended(tested,declared_snr_db,additional_loss_percent,assumptions,policy,baseline);
    // Apply this after choosing the waveform and any Short-to-Bulk reuse.
    auto& p=preset.profile;
    p.generous_preamble=true;
    p.extended_single_carrier_nonce=detail::supports_extended_radio_nonce(p);
    if(!p.extended_single_carrier_nonce&&detail::supports_extended_single_carrier_nonce(p)) {
        // Coherent Gray QPSK averaged over Rayleigh fading. Charge the
        // standard 60-byte word with the union bound of eight bit errors
        // per byte, and two parity bytes per error.
        const auto cn0=preset.expected_snr_db+10.*std::log10(preset.reference_bandwidth_hz);
        const auto esn0=qam_design_esn0_db(p,cn0,assumptions);
        const auto ebn0=.5*std::pow(10.,esn0/10.);
        const auto bit_error=.5*(1.-std::sqrt(ebn0/(1.+ebn0)));
        p.extended_single_carrier_nonce=2.*detail::waveform_nonce_bits*bit_error>40.;
        if(p.extended_single_carrier_nonce) {
            preset.note+=" The fixed opening uses an RS(80,20) nonce.";
            if(assumptions.doppler_hz>0.) {
                // For stationary flat Rayleigh fading with a Gaussian
                // Doppler spectrum, B=2 sigma. Below normalized power x,
                // the mean fade duration is the outage probability divided
                // by the level-crossing rate. Compare that mean to the
                // ideal erasure time budget of one inner LDPC cycle.
                // This selects bounded outer repair, not a fade guarantee.
                const auto x=std::pow(10.,(qam_marker_esn0_floor(p)-esn0)/10.);
                const auto fade_seconds=std::expm1(x)/(std::sqrt(std::numbers::pi*x)*assumptions.doppler_hz);
                const auto inner_budget=(1.-code_rate_value(p.code_rate))*minimum_qam_cycle_seconds(p);
                if(fade_seconds>inner_budget) {
                    p.burst_data_cycles=8;
                    p.burst_parity_cycles=2;
                    preset.note+=" Two outer repair cycles protect each group of eight DATA cycles.";
                }
            }
        }
    }
    return preset;
}

Profile normalize_ssb_frame_size(Profile p) noexcept {
    if(p.modulation==ModulationFamily::qam&&ssb_capacity_framing(p) && p.ldpc_frame_bits==16200 && !supports_short_ssb_frame(p))
        p.ldpc_frame_bits=64800;
    return p;
}
Profile normalize_dense_cable_burst(Profile p) {
    if(p.channel!=Channel::wire||uses_cable_apsk(p)||p.burst_data_cycles!=detail::max_burst_data_cycles)
        return p;
    if(detail::uses_dense_cable_qam(p)&&p.constellation==4194304&&p.code_rate==CodeRate::eight_ninths&&
       p.interleave_depth==16&&
       detail::capacity_data_pilot_period(p)==detail::dense_cable_pilot_interval_count) {
        // In addition to the interruption and marker recovery, a long 22-bit
        // physical recording needed one more repair for separately lost DATA.
        // The short-transfer policy still sends at most one repair row.
        p.burst_parity_cycles=detail::max_burst_parity_cycles;
    } else if(p.burst_parity_cycles==detail::max_burst_parity_cycles) {
        // Removing the dense option restores the ordinary duration budget.
        p=burst_protected_profile(std::move(p));
    }
    return p;
}
Profile normalize_acoustic_repair(Profile p) noexcept {
    if(detail::supports_extended_single_carrier_nonce(p))return p;
    p.extended_single_carrier_nonce=false;
    if(acoustic_channel(p.channel)) {
        p.burst_data_cycles=0;
        p.burst_parity_cycles=0;
    }
    return p;
}
std::string symbol_rate_option_id(const Profile& p) {
    validate(p);
    if(p.modulation==ModulationFamily::fsk)return "fsk:"+number(p.symbol_rate);
    return p.acoustic_ofdm?"ofdm:"+std::to_string(p.ofdm_fft_size):
        "sc:"+number(p.symbol_rate,std::numeric_limits<double>::max_digits10);
}
std::vector<SymbolRateOption> symbol_rate_options(const Profile& p) {
    validate(p);
    if(p.modulation==ModulationFamily::fsk) {
        const auto label=number(p.symbol_rate)+" symbols/s";
        return {{"auto","Auto · "+label},{symbol_rate_option_id(p),label}};
    }
    const auto current_baud=p.acoustic_ofdm?double(p.sample_rate)/p.ofdm_fft_size:p.symbol_rate;
    const auto auto_label="Auto · "+number(current_baud,5)+(p.acoustic_ofdm?
        " /s/tone · "+number(1000./current_baud,5)+" ms":" symbols/s");
    std::vector<SymbolRateOption> out{{"auto",auto_label}};
    std::vector<Profile> choices;
    const auto add=[&](Profile q) {
        q=normalize_ssb_frame_size(q);
        q.ofdm_interleaved=q.ofdm_interleaved&&supports_ofdm_interleaving(q);
        q=normalize_acoustic_repair(q);
        if(!valid(q))return;
        if(std::none_of(choices.begin(),choices.end(),[&](const auto& old){return symbol_rate_option_id(old)==symbol_rate_option_id(q);}))choices.push_back(q);
    };
    add(p);
    if(p.acoustic_ofdm) {
        if(!p.ofdm_long_delay&&!acoustic_ofdm::MovingOfdmSchedule::matches(p))for(unsigned size=2048;size<=32768;size*=2) {
            auto q=p;q.ofdm_fft_size=size;
            if(size>=q.ofdm_receiver_memory_samples)add(q);
        }
        std::sort(choices.begin(),choices.end(),[](const auto& a,const auto& b){return a.ofdm_fft_size<b.ofdm_fft_size;});
    } else {
        auto q=p;const auto top=maximum_baud(p);
        for(double baud=top;baud>=64;baud/=2) {q.symbol_rate=baud;add(q);}
        for(double baud:{10000.,8000.,4000.,2000.,1000.,500.,250.,125.,100.,64.}) {
            if(baud>top)continue;
            q.symbol_rate=baud;add(q);
        }
        std::sort(choices.begin(),choices.end(),[](const auto& a,const auto& b){return a.symbol_rate>b.symbol_rate;});
    }
    for(const auto& q:choices) {
        const auto baud=q.acoustic_ofdm?double(q.sample_rate)/q.ofdm_fft_size:q.symbol_rate;
        out.push_back({symbol_rate_option_id(q),number(baud)+
            (q.acoustic_ofdm?" /s/tone · "+number(1000./baud)+" ms":" symbols/s")});
    }
    return out;
}
Profile apply_symbol_rate_option(Profile p,std::string_view id) {
    validate(p);
    if(uses_cable_apsk(p)&&id=="auto")return p;
    if(acoustic_ofdm::stationary_radio_geometry(p)&&id=="auto")return p;
    if(acoustic_ofdm::MovingOfdmSchedule::matches(p)) {
        if(id!="auto"&&id!=symbol_rate_option_id(p))
            throw Error("Fast moving acoustic OFDM uses fixed 62.5-symbol/s carriers");
        return p;
    }
    if(p.ofdm_long_delay) {
        if(id!="auto"&&id!=symbol_rate_option_id(p))
        throw Error("Fast long-delay OFDM uses its fixed transform size");
        return p;
    }
    if(p.modulation==ModulationFamily::fsk) {
        if(id!="auto"&&id!=symbol_rate_option_id(p))
            throw Error("The selected Fast FSK mode has a fixed "+number(p.symbol_rate)+"-symbol/s rate");
        return p;
    }
    if(id=="auto") {
        if(detail::uses_fast_radio_qam_tracking(p)||
           (acoustic_channel(p.channel)&&detail::uses_local_qam_tracking(p))||
           (radio_audio_channel(p.channel)&&uses_compact_cabled_qam(p)))return normalize_acoustic_repair(p);
        const auto c=waveform_channel(p);
        const auto base=compact_acoustic_framing(p)&&!p.acoustic_ofdm?resolve_snr_preset(c,-6).profile:
            p.acoustic_ofdm?profile(p.channel==Channel::wire||p.channel==Channel::fm?
                Channel::acoustic:c):single_carrier_base(c);
        if(p.acoustic_ofdm) {
            p.ofdm_fft_size=base.ofdm_fft_size;
            if(uses_short_acoustic_waveform(p))
                while(p.ofdm_fft_size<32768&&!valid(p))p.ofdm_fft_size*=2;
        }
        else p.symbol_rate=std::min(base.symbol_rate,maximum_baud(p));
    } else if(p.acoustic_ofdm&&id.starts_with("ofdm:")) {
        const auto n=parse_rate(id.substr(5));
        if(n<2048||n>32768||n!=std::floor(n))throw Error("Invalid Fast OFDM rate selection");
        p.ofdm_fft_size=static_cast<unsigned>(n);
    } else if(!p.acoustic_ofdm&&id.starts_with("sc:")) {
        p.symbol_rate=parse_rate(id.substr(3));
        if(p.symbol_rate>maximum_baud(p)*(1+1e-12))throw Error("Symbol rate exceeds the channel bandwidth");
    } else throw Error("Symbol-rate selection does not match the current Fast waveform");
    p=normalize_ssb_frame_size(p);
    p.ofdm_interleaved=p.ofdm_interleaved&&supports_ofdm_interleaving(p);
    p=normalize_acoustic_repair(p);
    validate(p);return p;
}
}
