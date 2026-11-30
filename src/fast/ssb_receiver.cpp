#include "ssb_receiver.hpp"
#include "fsk_compatibility.hpp"
#include "single_carrier_waveform.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <sstream>
#include <string_view>

namespace datapump::fast {
namespace {
bool bounded_diffuse_qpsk(const Profile& p,double delay,double doppler) {
    // This pilot tracker is exercised in a narrower envelope than the
    // general rate rule. Keep both the absolute and normalized limits.
    return detail::uses_local_ssb_tracking(p) && delay<=.00201 && doppler<=1.01 &&
        p.symbol_rate*delay<=.26 && doppler<=.0081*p.symbol_rate;
}

std::optional<detail::FskCompatibility> checked_waveform_assumptions(
    const Profile& p,const ChannelAssumptions& a) {
    validate(p);
    validate(a);
    const bool selective=a.selective_slow_depth>0.||a.selective_fast_depth>0.;
    const bool spread=a.delay_ms>0.||a.doppler_hz>0.;
    if(p.modulation==ModulationFamily::qam) {
        const auto delay=a.delay_ms*.001*a.margin*(1.+a.baseband_ppm*.5e-6);
        const auto doppler=a.doppler_hz*a.margin/(1.-a.baseband_ppm*.5e-6);
        const auto baud=p.acoustic_ofdm?double(p.sample_rate)/(p.ofdm_fft_size+p.ofdm_prefix_samples):p.symbol_rate;
        if(2.*delay*baud>1.||baud<5.*doppler||
           (p.acoustic_ofdm&&double(p.sample_rate)/p.ofdm_fft_size<=doppler))
            throw Error("Fast QAM symbol duration, Doppler or OFDM spacing is outside the diffuse channel spread limits; choose a compatible FSK waveform");
        if(selective||(spread&&!bounded_diffuse_qpsk(p,delay,doppler)))
            throw Error("Fast QAM and OFDM are not qualified for a diffuse channel with delay, Doppler or selective amplitude modulation; choose a compatible FSK waveform");
        // Common CFO does not cover Wiener phase diffusion. Limit QAM to the
        // exercised crystal + IC-7100 RF phase envelope while a route-specific
        // post-filter phase/ISI qualification remains open. This is an
        // engineering applicability limit, not a Brownian support certificate.
        constexpr double reference_base=.5*std::numbers::pi/180.;
        constexpr double reference_rf=.05*std::numbers::pi/180.;
        constexpr long double reference_variance=(
            static_cast<long double>(reference_base)*reference_base+
            static_cast<long double>(reference_rf)*reference_rf)/(1.L-100.L*.5e-6L);
        const long double rf=a.shift_hz>0.&&!a.shared_reference?a.shift_phase_rad_sqrt_s:0.;
        const auto variance=static_cast<long double>(a.margin)*a.margin*(
            static_cast<long double>(a.baseband_phase_rad_sqrt_s)*a.baseband_phase_rad_sqrt_s+rf*rf)/
            (1.L-static_cast<long double>(a.baseband_ppm)*.5e-6L);
        if(variance>reference_variance)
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
std::optional<ChannelBounds> coherent_admitted_bounds(const Profile& p,const RequestedReceiverGeometry& geometry) {
    constexpr double clock_limit=300./(1.-300.*.5e-6);
    const bool tracked_wire=detail::supports_wide_wire_tracking(p);
    const auto maximum_delay=tracked_wire?.5:0.;
    const auto frequency_reserve=tracked_wire?.1:0.;
    const auto maximum_rf=tracked_wire?30.01:0.;
    if(geometry.clock_ppm>clock_limit||geometry.rf_offset>maximum_rf)return {};
    if(detail::uses_local_ssb_tracking(p)) {
        constexpr auto local_clock_limit=100./(1.-100.*.5e-6);
        if(geometry.clock_ppm>local_clock_limit)return {};
        return ChannelBounds{local_clock_limit,geometry.center*local_clock_limit*1e-6,geometry.requested.delay_ms};
    }
    return ChannelBounds{clock_limit,maximum_rf+geometry.center*clock_limit*1e-6+frequency_reserve,maximum_delay};
}
} // namespace

void validate_waveform_assumptions(const Profile& p,const ChannelAssumptions& a) {
    (void)checked_waveform_assumptions(p,a);
}

std::optional<ChannelBounds> detail::coherent_receiver_bounds(const Profile& p,const ChannelAssumptions& a) {
    (void)checked_waveform_assumptions(p,a);
    if(p.modulation!=ModulationFamily::qam||p.acoustic_ofdm)return {};
    return coherent_admitted_bounds(p,requested_receiver_geometry(p,a));
}

ReceiverAssumptionBounds receiver_assumption_bounds(const Profile& p,const ChannelAssumptions& a) {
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
        constexpr double clock_limit=100./(1.-100.*.5e-6);
        const auto prefix_ms=1000.*p.ofdm_prefix_samples/p.sample_rate;
        if(clock_ppm>clock_limit||rf_offset>0.)
            reject("the acoustic OFDM receiver","Choose a waveform with supported oscillator coverage.");
        return {requested,{clock_limit,center*clock_limit*1e-6,prefix_ms},false};
    }
    const auto coherent=coherent_admitted_bounds(p,geometry);
    if(!coherent)reject("the coherent receiver","Choose a waveform with supported oscillator coverage.");
    return {requested,*coherent,false};
}

void validate_receiver_assumptions(const Profile& p,const ChannelAssumptions& a) {
    (void)receiver_assumption_bounds(p,a);
}
} // namespace datapump::fast
