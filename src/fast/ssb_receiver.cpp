#include "ssb_receiver.hpp"
#include "datapump/fast/simulation.hpp"
#include "acoustic_ofdm.hpp"
#include "fsk_active_receiver.hpp"
#include "fsk_compatibility.hpp"
#include "fsk_parallel.hpp"
#include "fsk_schedule.hpp"
#include "moving_ofdm_schedule.hpp"
#include "phase_envelope.hpp"
#include "qam_spread_bounds.hpp"
#include "single_carrier_waveform.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <sstream>
#include <string_view>

namespace datapump::fast {
namespace {
using MovingOfdm=acoustic_ofdm::MovingOfdmSchedule;
constexpr double moving_clock_support_ppm=120.;
constexpr double moving_phase_support=.6*std::numbers::pi/180.;
constexpr long double moving_phase_variance=
    static_cast<long double>(moving_phase_support)*moving_phase_support/(1.L-moving_clock_support_ppm*.5e-6L);

bool bounded_diffuse_qam(const Profile& p,double delay,double doppler) {
    // This pilot tracker is exercised in a narrower envelope than the
    // general rate rule. Keep both the absolute and normalized limits.
    if(detail::uses_fast_radio_qam_tracking(p)) {
        const auto pilot_interval=(p.pilot_spacing_symbols+capacity_pilot_symbols)/p.symbol_rate;
        const auto delay_limit=p.symbol_rate==500.?.26/p.symbol_rate:.00055*(1.+100.*.5e-6);
        // B is twice the RMS Doppler. Bound the RMS phase across the
        // interpolation interval and the delay of each contributing ray.
        // The 750- and 900-baud holdouts passed 0.55 ms and 6.6 Hz with filter ripple.
        return doppler*std::numbers::pi*pilot_interval<=.9&&delay<=delay_limit;
    }
    if(detail::uses_narrow_acoustic_tracking(p)) {
        // The compact acoustic format passed HF Common with 1.2 times the
        // delay and Doppler. Keep the same phase excursion over the pilot
        // interval when the symbol rate is reduced.
        const auto doppler_limit=1.2*(p.symbol_rate/125.);
        return delay<=.0024*(1.+100.*.5e-6)&&doppler<=doppler_limit/(1.-100.*.5e-6);
    }
    if(!detail::uses_local_qam_tracking(p))return false;
    if(radio_audio_channel(p.channel)) {
        if(p.constellation==4&&p.symbol_rate==175.)
            return delay<=.002*(1.+100.*.5e-6)&&doppler<=1./(1.-100.*.5e-6);
        if(p.constellation==4&&p.symbol_rate==125.)
            return delay<=.003*(1.+100.*.5e-6)&&doppler<=1.5/(1.-100.*.5e-6);
        return delay<=.00201&&doppler<=1.01&&p.symbol_rate*delay<=.26&&doppler<=.0081*p.symbol_rate;
    }
    return delay<=.001*(1.+100.*.5e-6)&&doppler<=.5/(1.-100.*.5e-6);
}

double ofdm_spread_delay_limit_ms(const Profile& p,double doppler_hz) {
    if(!p.acoustic_ofdm)return 0.;
    if(acoustic_ofdm::short_radio_long_delay(p))
        // The shorter 5.859 Hz lattice retains five times the admitted
        // Doppler width. Keep its local inverse in the exercised delay band.
        return doppler_hz<=1.15?2.4:0.;
    if(p.ofdm_long_delay)
        // The two-bin tracking comb at 48 kHz / 8192 gives an
        // 85.33-ms delay aperture centered on the tracked arrival.
        return doppler_hz<=.6?42.:0.;
    if(MovingOfdm::matches(p))
        return doppler_hz<=MovingOfdm::doppler_support_hz?1000.*MovingOfdm::delay_support/MovingOfdm::audio_rate:0.;
    if(doppler_hz==0.) {
        const auto room=acoustic_ofdm::stationary_room_delay_limit_ms(p);
        if(room>0.)return room;
    }
    const bool short_profile=uses_short_acoustic_waveform(p);
    if((p.channel!=Channel::acoustic&&!short_profile)||p.constellation!=4||
       p.ofdm_low_hz!=500.||p.ofdm_high_hz!=18000.||
       p.ldpc_frame_bits!=(short_profile?1944U:64800U)||
       p.ofdm_training_blocks!=(short_profile?6U:16U))return 0.;
    if(short_profile&&p.extended_training&&doppler_hz>0.&&doppler_hz<=1.5&&
       p.ofdm_fft_size==4096&&p.ofdm_receiver_memory_samples==512&&p.interleave_depth==8&&
       p.ofdm_pilot_stride==2&&p.code_rate==CodeRate::half)return 3.;
    if(p.interleave_depth!=2||p.ofdm_pilot_stride!=4)return 0.;
    if(!short_profile&&doppler_hz==0.&&p.ofdm_fft_size==8192&&p.ofdm_receiver_memory_samples==2048&&
       p.code_rate==CodeRate::two_thirds)
        return 12.;
    if(p.code_rate!=CodeRate::half)return 0.;
    if(short_profile&&doppler_hz==0.) {
        if(p.ofdm_fft_size==8192&&p.ofdm_receiver_memory_samples==2048)return 12.;
        if(p.ofdm_fft_size==2048&&p.ofdm_receiver_memory_samples==512)return 4.;
    }
    if(p.ofdm_receiver_memory_samples==256&&
       ((p.ofdm_fft_size==4096&&doppler_hz<=.5)||(p.ofdm_fft_size==2048&&doppler_hz<=1.)))
        return 2.;
    return 0.;
}

std::optional<detail::FskCompatibility> checked_waveform_assumptions(
    const Profile& p,const ChannelAssumptions& a) {
    validate(p);
    validate(a);
    const bool selective=a.selective_slow_depth>0.||a.selective_fast_depth>0.;
    const bool spread=a.delay_ms>0.||a.doppler_hz>0.;
    if(p.modulation==ModulationFamily::qam) {
        if(p.channel==Channel::ssb&&uses_compact_cabled_qam(p)&&spread&&!detail::uses_narrow_acoustic_tracking(p))
            throw Error("Fast slow compact SSB QAM requires spread None");
        const auto geometry=detail::qam_spread_bounds(a);
        const auto baud=p.acoustic_ofdm?double(p.sample_rate)/p.ofdm_fft_size:p.symbol_rate;
        if(baud>geometry.maximum_symbol_rate()||baud<geometry.minimum_symbol_rate()||
           (p.acoustic_ofdm&&baud<=geometry.doppler_hz))
            throw Error("Fast QAM symbol duration, Doppler or OFDM spacing is outside the diffuse channel spread limits; choose a compatible FSK waveform");
        const auto ofdm_delay_limit=ofdm_spread_delay_limit_ms(p,a.doppler_hz*a.margin);
        const bool supported_ofdm=ofdm_delay_limit>0.&&a.delay_ms*a.margin<=ofdm_delay_limit;
        if(selective||(spread&&!supported_ofdm&&!bounded_diffuse_qam(p,geometry.delay_seconds,geometry.doppler_hz)))
            throw Error("Fast QAM and OFDM are not qualified for a diffuse channel with delay, Doppler or selective amplitude modulation; choose a compatible FSK waveform");
        const auto phase_supported=(p.ofdm_long_delay||MovingOfdm::matches(p))?
            detail::declared_phase_variance(a)<=moving_phase_variance:detail::within_exercised_phase_envelope(a);
        if(!phase_supported)
            throw Error("Fast QAM phase diffusion exceeds the exercised oscillator envelope; reduce phase noise or search margin");
        return {};
    }
    if(selective)
        throw Error("Fast FSK selective amplitude modulation has no qualified temporal and frequency model");
    // This normalized wire-Fs raw reference admits the prospective waveform,
    // independently of a local capture-floor hint. Actual delivered input
    // geometry must receive its own certificate before receiver DSP setup.
    auto receipt=detail::fsk_waveform_reference(p,a);
    if(!receipt.admitted)throw Error(receipt.reason);
    detail::validate_fsk_operational_work(p,receipt);
    return receipt;
}

struct RequestedReceiverGeometry {
    double center,clock_ppm,rf_offset;
    ChannelBounds requested;
};
RequestedReceiverGeometry requested_receiver_geometry(const Profile& p,const ChannelAssumptions& a) {
    const auto center=(occupied_lower_hz(p)+occupied_upper_hz(p))*.5;
    const auto clock_scale=1.-a.baseband_ppm*.5e-6;
    const auto clock_ppm=a.baseband_ppm*a.margin/clock_scale;
    const auto shift_ppm=a.shared_reference?a.baseband_ppm:a.shift_ppm;
    const auto rf_offset=a.shift_hz*shift_ppm*a.margin*1e-6/clock_scale;
    return {center,clock_ppm,rf_offset,
        {clock_ppm,rf_offset+center*clock_ppm*1e-6,a.delay_ms*a.margin}};
}
ReceiverAssumptionBounds parallel_receiver_assumptions(const Profile& p,const ChannelAssumptions& a) {
    namespace band=fsk::parallel;
    validate(p);
    validate(a);
    const auto geometry=requested_receiver_geometry(p,a);
    constexpr auto clock_limit=band::max_clock_ppm/(1.-band::max_clock_ppm*.5e-6);
    constexpr double phase_limit=.6*std::numbers::pi/180.;
    constexpr long double phase_variance=static_cast<long double>(phase_limit)*phase_limit/
        (1.L-band::max_clock_ppm*.5e-6L);
    if(a.shift_hz!=0.||a.selective_slow_depth>0.||a.selective_fast_depth>0.)
        throw Error("Fast 125 Hz binary FSK requires unshifted audio without declared selective amplitude modulation");
    const auto dense=band::matches_ssb_dense(p);
    const auto delay_limit=dense?band::ssb_dense_max_delay_ms:band::max_delay_ms;
    const auto doppler_limit=dense?band::ssb_dense_max_doppler_hz:band::max_doppler_hz;
    if(geometry.requested.delay_ms>delay_limit||a.doppler_hz*a.margin>doppler_limit)
        throw Error(dense?
            "Fast eight-pair SSB FSK supports up to 2.4 ms differential delay and 8 Hz Doppler width after margin":
            "Fast 125 Hz binary FSK supports up to 13.2 ms differential delay and 66 Hz Doppler width after margin");
    if(geometry.clock_ppm>clock_limit||detail::declared_phase_variance(a)>phase_variance)
        throw Error("Fast 125 Hz binary FSK supports up to 120 ppm relative clock and 0.6 degrees per root second phase diffusion after margin");
    return {geometry.requested,{clock_limit,geometry.center*clock_limit*1.e-6,delay_limit},false};
}
std::optional<ChannelBounds> coherent_admitted_bounds(const Profile& p,const RequestedReceiverGeometry& geometry) {
    const bool exercised_ssb_pilots=(p.constellation==1024&&p.pilot_spacing_symbols==256&&
        p.interleave_depth==4&&p.code_rate==CodeRate::eight_ninths)||
        (p.constellation==16&&p.pilot_spacing_symbols==64&&p.interleave_depth==1&&
            (p.code_rate==CodeRate::half||p.code_rate==CodeRate::two_thirds));
    const bool fast_ssb=p.channel==Channel::ssb&&p.capacity_mode&&
        p.symbol_rate==1900.&&p.carrier_hz==1500.&&p.rolloff==.10&&
        p.marker_spacing_intervals==1&&p.ldpc_frame_bits==64800&&exercised_ssb_pilots;
    if(fast_ssb) {
        // The narrowband carrier servo was exercised at both signs of the
        // 7.074 MHz chip-reference error, including a mute during DATA.
        constexpr auto ssb_clock_limit=100./(1.-100.*.5e-6);
        constexpr double ssb_rf_limit=7.1;
        if(geometry.clock_ppm>ssb_clock_limit||geometry.rf_offset>ssb_rf_limit)return {};
        return ChannelBounds{ssb_clock_limit,ssb_rf_limit+geometry.center*ssb_clock_limit*1e-6,0.};
    }
    constexpr double clock_limit=300./(1.-300.*.5e-6);
    const bool tracked_wire=detail::supports_wide_wire_tracking(p);
    const auto maximum_delay=tracked_wire?.5:0.;
    const auto frequency_reserve=tracked_wire?.1:0.;
    const auto maximum_rf=tracked_wire?30.01:0.;
    if(geometry.clock_ppm>clock_limit||geometry.rf_offset>maximum_rf)return {};
    if(detail::uses_local_qam_tracking(p)||uses_compact_cabled_qam(p)) {
        constexpr auto local_clock_limit=100./(1.-100.*.5e-6);
        if(geometry.clock_ppm>local_clock_limit)return {};
        return ChannelBounds{local_clock_limit,geometry.center*local_clock_limit*1e-6,geometry.requested.delay_ms};
    }
    return ChannelBounds{clock_limit,maximum_rf+geometry.center*clock_limit*1e-6+frequency_reserve,maximum_delay};
}
} // namespace

TunedRadioAudio tuned_radio_audio(Channel channel,SimulationSettings declaration) {
    const auto requested=channel_assumptions(declaration);
    validate(requested);
    const auto relative_ppm=requested.shared_reference?requested.baseband_ppm:requested.shift_ppm;
    const auto tuning_allowance_hz=requested.shift_hz*relative_ppm*requested.margin*1.e-6;

    // Audio correction is separate from RF tuning and the sample clock.
    declaration.ssb_capture_offset_hz=channel==Channel::ssb?
        std::min(tuning_allowance_hz,ssb_capture_offset_limit_hz):0.;
    declaration.shift_hz=0.;
    declaration.shift_ppm=0.;
    declaration.shift_phase_rad_sqrt_s=0.;
    declaration.shared_reference=false;
    declaration.margin=1.;
    return {declaration,tuning_allowance_hz};
}

void detail::validate_channel_spread(Channel channel,const ChannelAssumptions& a) {
    if(channel==Channel::wire&&(a.delay_ms>0.||a.doppler_hz>0.))
        throw Error("Audio cable requires Doppler / delay spread None");
    if(channel==Channel::fm&&(a.delay_ms>.5||a.doppler_hz>.1))
        throw Error("IC-7100 FM supports Doppler / delay spread None or HF Best (0.1 Hz, 0.5 ms)");
}

void validate_waveform_assumptions(const Profile& p,const ChannelAssumptions& a) {
    detail::validate_channel_spread(p.channel,a);
    if(fsk::parallel::uses_bank(p)) (void)parallel_receiver_assumptions(p,a);
    else if(fsk::uses_active_training(p)) (void)fsk::active::active_receiver_bounds(p,a);
    else (void)checked_waveform_assumptions(p,a);
}

std::optional<ChannelBounds> detail::coherent_receiver_bounds(const Profile& p,const ChannelAssumptions& a) {
    validate_channel_spread(p.channel,a);
    (void)checked_waveform_assumptions(p,a);
    if(p.modulation!=ModulationFamily::qam||p.acoustic_ofdm)return {};
    return coherent_admitted_bounds(p,requested_receiver_geometry(p,a));
}

ReceiverAssumptionBounds receiver_assumption_bounds(const Profile& p,const ChannelAssumptions& a) {
    detail::validate_channel_spread(p.channel,a);
    validate(a);
    if(a.ssb_capture_offset_hz>0.) {
        if(p.channel!=Channel::ssb||a.shift_hz!=0.)
            throw Error("Fast captured SSB offset requires the SSB profile and its separate RF planning controls");
        auto centered=a;
        centered.ssb_capture_offset_hz=0.;
        auto bounds=receiver_assumption_bounds(p,centered);
        bounds.requested.frequency_hz+=a.ssb_capture_offset_hz;
        bounds.admitted.frequency_hz+=a.ssb_capture_offset_hz;
        const auto sideband=bounds.requested.frequency_hz+3.*a.doppler_hz*a.margin;
        if(occupied_lower_hz(p)<=sideband||occupied_upper_hz(p)+sideband>=p.sample_rate*.5)
            throw Error("Fast SSB carrier search exceeds the sampled audio band");
        return bounds;
    }
    if(fsk::parallel::uses_bank(p))return parallel_receiver_assumptions(p,a);
    if(fsk::uses_active_training(p)) {
        const auto bounds=fsk::active::active_receiver_bounds(p,a);
        return {bounds,bounds,false};
    }
    if(const auto receipt=checked_waveform_assumptions(p,a)) {
        const ChannelBounds bounds{receipt->requested_clock_ppm,receipt->common_frequency_hz,receipt->delay_ms};
        return {bounds,bounds,false};
    }
    const auto geometry=requested_receiver_geometry(p,a);
    const auto center=geometry.center,clock_ppm=geometry.clock_ppm,rf_offset=geometry.rf_offset;
    const auto doppler=a.doppler_hz*a.margin;
    // This is an engineering audio-band budget, never a bounded Doppler
    // support claim. All nonzero spread has diffuse B = 2 RMS semantics.
    const auto spread_offset=3.*doppler;
    const auto requested=geometry.requested;
    const auto reject=[&](std::string_view backend,std::string_view adjustment) {
        std::ostringstream message;
        message << "Fast receiver assumptions exceed " << backend << " ("
            << requested.clock_ppm << " ppm, ±" << requested.frequency_hz << " Hz, "
            << requested.delay_ms << " ms). " << adjustment;
        throw Error(message.str());
    };
    if(occupied_lower_hz(p)<=requested.frequency_hz+spread_offset||
       occupied_upper_hz(p)+requested.frequency_hz+spread_offset>=p.sample_rate*.5)
        reject("the sampled audio band","Reduce shift frequency, oscillator error or spread.");
    if(p.acoustic_ofdm) {
        // Convert the tested nominal relative clocks to the same two-end
        // ratio convention used for requests.
        const auto nominal_clock=(p.ofdm_long_delay||MovingOfdm::matches(p))?moving_clock_support_ppm:100.;
        const auto clock_limit=nominal_clock/(1.-nominal_clock*.5e-6);
        const auto equalizer_span_ms=(p.ofdm_long_delay||a.delay_ms>0.||a.doppler_hz>0.)?
            ofdm_spread_delay_limit_ms(p,doppler):1000.*p.ofdm_receiver_memory_samples/p.sample_rate;
        if(clock_ppm>clock_limit||rf_offset>0.)
            reject("the OFDM receiver","Choose a waveform with supported oscillator coverage.");
        return {requested,{clock_limit,center*clock_limit*1e-6,equalizer_span_ms},false};
    }
    const auto coherent=coherent_admitted_bounds(p,geometry);
    if(!coherent)reject("the coherent receiver","Choose a waveform with supported oscillator coverage.");
    return {requested,*coherent,false};
}

void validate_receiver_assumptions(const Profile& p,const ChannelAssumptions& a) {
    (void)receiver_assumption_bounds(p,a);
}
} // namespace datapump::fast
