#include "fast/fsk_compatibility.hpp"
#include "datapump/audio.hpp"
#include "datapump/resampler.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

// Pure geometry screen. No waveform, PCM, timing estimator or operating
// receiver is constructed. The production certificate remains unchanged.
// An APPRAISAL-ONLY delay increment shortens its observation core exactly as
// additional timing reserve would; it is not a new physical-delay declaration
// and its receipt must never be reused in an operating receiver.
using namespace datapump::fast;
using namespace datapump::fast::detail;
namespace {
constexpr double period=.16,reference_grid_reserve=period/256;
struct Reserve {std::string_view name;double seconds;};
constexpr std::array reserves{
    Reserve{"baseline",reference_grid_reserve},Reserve{"5ms",period/32},Reserve{"10ms",period/16}};
struct Case {std::string_view name;Profile profile;ChannelAssumptions assumptions;};
std::size_t assertions=0;
void require(bool value,const char* text) {
    if(!value)throw std::runtime_error(text);
    ++assertions;
}
std::string_view mode_id(const Profile& p) {
    for(const auto& mode:fsk_modes())
        if(mode.tones==p.fsk_tones&&mode.spacing_hz==p.fsk_spacing_hz)return mode.id;
    throw std::runtime_error("timing reserve screen selected a noncatalog profile");
}
Case make_case(std::size_t index) {
    if(index<7) {
        const auto& mode=fsk_modes()[index];
        auto p=profile(index==4?Channel::wire:Channel::ssb);
        apply_fsk_mode(p,mode.id);p.sample_rate=48000;
        return {"clean48k",p,{}};
    }
    if(index==7) {
        ChannelAssumptions a;
        a.baseband_ppm=100;a.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180;
        a.shift_ppm=1;a.shift_phase_rad_sqrt_s=.05*std::numbers::pi/180;
        a.shift_hz=0;a.shared_reference=false;a.margin=1;
        a.delay_ms=3;a.doppler_hz=10;a.spread_evolution=SpreadEvolution::gaussian;
        // Hold the recorded v2 Auto20 result explicitly. A later operating
        // timing-reserve policy must not retune this historical D-proxy study.
        auto p=profile(Channel::ssb);
        apply_fsk_mode(p,"4-62.5spacing_6.25rate-FSK");
        require(p.fsk_tones==4&&p.fsk_spacing_hz==62.5&&p.fsk_minimum_hardware_rate==0,
            "recorded v2 four-wide/automatic-floor reference geometry changed");
        require(p.sample_rate==48000,"SSB20 timing screen requires its recorded48k geometry");
        return {"recorded-ssb20-hf-high-v2-T256-reference",p,a};
    }
    if(index==8) {
        auto p=profile(Channel::ssb);apply_fsk_mode(p,fsk_modes()[6].id);p.sample_rate=48001;
        return {"optional-nonintegral48k1",p,{}};
    }
    throw std::runtime_error("timing reserve case is outside0..8");
}
std::size_t parse_case(std::string_view value) {
    if(value=="reference"||value=="default")return 7;
    if(value=="nonintegral")return 8;
    for(std::size_t index=0;index<fsk_modes().size();++index)
        if(value==fsk_modes()[index].id)return index;
    std::size_t result=0;
    const auto parsed=std::from_chars(value.data(),value.data()+value.size(),result);
    if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||result>8)
        throw std::runtime_error("use --case=0..8, an exact mode ID, reference, default, nonintegral, or all");
    return result;
}
std::size_t parse_reserve(std::string_view value) {
    for(std::size_t index=0;index<reserves.size();++index)if(value==reserves[index].name)return index;
    throw std::runtime_error("use --reserve=baseline,5ms,10ms,or all");
}
struct InputSupport {std::uint64_t native_halo;double seconds;};
struct TransmitEndpointSupport {double ramp_seconds;std::size_t boundary_samples;};
InputSupport independently_selected_support(const Profile& p,const FskCompatibility& receipt,
    double clock_fraction) {
    // Independently enumerate the public canonical native audio rates. These
    // appraisals use48k/48001 logical rates, also admitted as device candidates.
    // The primitive FIR support has its own independent analytical-witness
    // appraisal; this check verifies which TX/RX route sets the receipt used.
    constexpr std::array<std::uint32_t,7> hardware{44100,48000,88200,96000,176400,192000,384000};
    require(p.sample_rate==48000||p.sample_rate==48001,
        "timing reserve route enumeration needs rederivation for another logical rate");
    require(receipt.sample_rate==p.sample_rate&&receipt.wire_sample_rate==p.sample_rate&&
            !receipt.unconverted_input,
        "historical D-proxy appraisal requires its converted matching wire/working rate geometry");
    const auto floor=receipt.geometry_hardware_rate_floor;
    const bool candidate=floor==p.sample_rate||std::find(hardware.begin(),hardware.end(),floor)!=hardware.end();
    require(receipt.transmit_hardware_rate_floor==fsk_public_minimum_hardware_rate&&
            floor>=fsk_public_minimum_hardware_rate&&floor>=p.fsk_minimum_hardware_rate&&candidate,
        "receipt selected an unavailable public-TX/local-RX route set");
    require(!receipt.minimum_hardware_rate||receipt.minimum_hardware_rate==floor,
        "response coupling and core geometry used different capture floors");
    double tx=datapump::audio::Resampler::source_support_seconds(p.sample_rate,p.sample_rate,true);
    double rx=p.sample_rate>=floor?
        datapump::audio::Resampler::source_support_seconds(p.sample_rate,p.sample_rate,true):0.;
    for(const auto rate:hardware) {
        tx=std::max(tx,datapump::audio::Resampler::source_support_seconds(p.sample_rate,rate,true));
        if(rate>=floor)
            rx=std::max(rx,datapump::audio::Resampler::source_support_seconds(rate,p.sample_rate,true));
    }
    constexpr auto correction=datapump::audio::Resampler::maximum_rate_correction;
    const auto halo=static_cast<std::uint64_t>(std::ceil(p.sample_rate*(tx+rx)/
        ((1-correction)*(1-correction))));
    const auto source=(datapump::audio::Resampler::source_support_seconds(p.sample_rate,p.sample_rate,true)+
        3./p.sample_rate)/(1-clock_fraction);
    return {halo,static_cast<double>(halo)/p.sample_rate+source};
}
void print_receipt(std::size_t index,const Case& test,const Reserve& reserve,
    const ChannelAssumptions& proxy,const FskCompatibility& r,std::size_t expected_guard,
    InputSupport expected_support,TransmitEndpointSupport endpoint_support,
    double desired_timing_seconds,double effective_delay_increment,double elapsed) {
    const auto& p=test.profile;
    std::cout<<"case="<<index<<" name="<<test.name<<" mode="<<mode_id(p)
        <<" channel="<<channel_name(p.channel)<<" fs="<<p.sample_rate
        <<" wire_fs="<<r.wire_sample_rate<<" working_fs="<<r.sample_rate
        <<" reserve="<<reserve.name<<" reserve_seconds="<<reserve.seconds
        <<" desired_timing_seconds="<<desired_timing_seconds
        <<" pinned_reference_timing_base_seconds="<<r.timing_base_seconds
        <<" unchanged_certificate_timing_seconds="<<r.timing_error_seconds
        <<" physical_delay_ms="<<test.assumptions.delay_ms
        <<" appraisal_proxy_delay_ms="<<proxy.delay_ms
        <<" effective_guard_delay_increment_seconds="<<effective_delay_increment
        <<" margin="<<test.assumptions.margin<<" rf_shift_hz="<<test.assumptions.shift_hz
        <<" B="<<r.doppler_hz<<" clock_ppm="<<r.clock_ppm
        <<" common_frequency_hz="<<r.common_frequency_hz
        <<" phase_variance_rate="<<r.phase_variance_rate
        <<" admitted="<<r.admitted<<" R="<<r.correct_energy_lower<<" C="<<r.competing_energy_upper
        <<" ideal_R="<<r.ideal_correct_energy_lower<<" ideal_C="<<r.ideal_competing_energy_upper
        <<" gaussian_R="<<r.correct_energy_lower_before_phase
        <<" gaussian_C="<<r.competing_energy_upper_before_phase
        <<" rank="<<r.projection_rank<<" J="<<r.bucket_half_width
        <<" core_first="<<r.core_first<<" core_count="<<r.core_count<<" full_count="<<r.full_count
        <<" core_seconds="<<r.core_seconds<<" guard_samples="<<r.guard_samples
        <<" formula_guard_samples="<<expected_guard
        <<" transmit_ramp_support_seconds="<<r.transmit_ramp_support_seconds
        <<" independently_stretched_transmit_ramp_seconds="<<endpoint_support.ramp_seconds
        <<" transmit_boundary_samples="<<r.transmit_boundary_samples
        <<" independently_scaled_transmit_boundary_samples="<<endpoint_support.boundary_samples
        <<" requested_hardware_floor="<<p.fsk_minimum_hardware_rate
        <<" selected_hardware_floor="<<r.minimum_hardware_rate
        <<" public_transmit_hardware_floor="<<r.transmit_hardware_rate_floor
        <<" geometry_capture_hardware_floor="<<r.geometry_hardware_rate_floor
        <<" native_halo_samples="<<r.native_filter_halo_samples
        <<" independently_selected_native_halo_samples="<<expected_support.native_halo
        <<" input_filter_evaluated="<<(r.minimum_hardware_rate!=0)
        <<" input_support_seconds="<<r.input_support_seconds
        <<" independently_selected_input_support_seconds="<<expected_support.seconds
        <<" filter_K="<<r.input_filter_gain_upper<<" filter_L_per_hz="<<r.input_filter_lipschitz_per_hz
        <<" filter_e0="<<r.input_filter_error_upper
        <<" post_support_seconds="<<r.input_filter_post_support_seconds
        <<" post_absolute_lag_moment_seconds="<<r.input_filter_absolute_lag_moment_seconds
        <<" gaussian_filter_rms="<<r.gaussian_filter_perturbation_rms
        <<" rounding_rms="<<r.rounding_perturbation_rms
        <<" phase_error_energy="<<r.phase_error_energy
        <<" total_perturbation_energy="<<r.total_perturbation_energy_upper
        <<" elapsed_seconds="<<elapsed<<" proxy_only=1 PCM_calls=0 reason="<<std::quoted(r.reason)<<'\n';
    std::cout.flush();
}
void run(std::size_t index,std::span<const std::size_t> selected) {
    const auto setup_start=std::chrono::steady_clock::now();
    const auto test=make_case(index);
    const auto& p=test.profile;const auto& original=test.assumptions;
    const auto baseline=fsk_compatibility(p,original,reference_grid_reserve);
    require(baseline.admitted,"recorded timing-screen baseline was not admitted");
    require(baseline.timing_base_seconds==reference_grid_reserve,
        "historical reserve baseline lost its explicit T/256 timing base");
    const auto clock_scale=1-original.baseband_ppm*.5e-6;
    const auto clock_fraction=original.baseband_ppm*original.margin/clock_scale*1.e-6;
    const auto delay_factor=original.margin*(1+original.baseband_ppm*.5e-6);
    const auto base_effective_delay_ms=original.delay_ms*delay_factor;
    const auto original_timing=reference_grid_reserve+clock_fraction*32+1./p.sample_rate;
    require(std::abs(original_timing-baseline.timing_error_seconds)<1e-15,
        "canonical timing field changed; rederive the appraisal-only delay proxy");
    std::cout<<"case_setup="<<index<<" mode="<<mode_id(p)
        <<" setup_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-setup_start).count()
        <<" held_profile=1 baseline_admitted="<<baseline.admitted<<'\n';
    for(const auto selected_reserve:selected) {
        const auto& reserve=reserves[selected_reserve];
        auto proxy=original;
        const auto extra=reserve.seconds-reference_grid_reserve;
        proxy.delay_ms+=1000*extra/delay_factor;
        const auto start=std::chrono::steady_clock::now();
        // This invokes only the canonical mathematical admission calculation.
        // Delay has no other use in its present calculate_width() algorithm.
        const auto receipt=fsk_compatibility(p,proxy,reference_grid_reserve);
        const auto effective_delay_ms=proxy.delay_ms*delay_factor;
        const auto effective_increment=(effective_delay_ms-base_effective_delay_ms)*.001;
        const auto desired_timing=reserve.seconds+clock_fraction*32+1./p.sample_rate;
        const auto support=independently_selected_support(p,receipt,clock_fraction);
        // A transmitter's nominal2ms ramp and one wire-sample boundary
        // quantization both stretch into the receiver's working coordinate.
        // Neither spends the independent source-converter3/wire-Fs support.
        const TransmitEndpointSupport endpoint_support{.002/(1-clock_fraction),
            static_cast<std::size_t>(std::ceil(static_cast<long double>(p.sample_rate)/
                (p.sample_rate*(1.L-clock_fraction))))};
        const auto expected_guard=static_cast<std::size_t>(std::ceil(p.sample_rate*
            (effective_delay_ms*.001+original_timing+endpoint_support.ramp_seconds+support.seconds)))+
            endpoint_support.boundary_samples;
        const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        print_receipt(index,test,reserve,proxy,receipt,expected_guard,support,endpoint_support,
            desired_timing,effective_increment,elapsed);
        require(std::abs(effective_increment-extra)<1e-14,
            "effective delay proxy did not reproduce the independently chosen timing increment");
        require(std::abs(receipt.delay_ms-effective_delay_ms)<1e-12,
            "canonical effective delay differs from the margin/clock-scaled proxy");
        require(std::abs(effective_delay_ms*.001+original_timing-
                    (base_effective_delay_ms*.001+desired_timing))<1e-14,
            "continuous timing-plus-delay guard budgets differ");
        require(receipt.guard_samples==expected_guard&&receipt.core_first==expected_guard,
            "canonical guard_samples differs from the explicit delay-proxy formula");
        require(std::abs(receipt.transmit_ramp_support_seconds-endpoint_support.ramp_seconds)<1e-15&&
                receipt.transmit_boundary_samples==endpoint_support.boundary_samples,
            "canonical transmitter ramp or wire-boundary support differs from the independent clock scaling");
        require(receipt.native_filter_halo_samples==support.native_halo&&
                std::abs(receipt.input_support_seconds-support.seconds)<1e-15,
            "canonical input support differs from the independently selected public-TX/local-RX route sets");
        require(receipt.full_count==baseline.full_count&&
                (2*expected_guard>=receipt.full_count?receipt.core_count==0:
                    receipt.core_count==receipt.full_count-2*expected_guard),
                "canonical core shortening escaped the fixed public symbol geometry");
        require(receipt.doppler_hz==baseline.doppler_hz&&receipt.clock_ppm==baseline.clock_ppm&&
                receipt.common_frequency_hz==baseline.common_frequency_hz&&
                receipt.phase_variance_rate==baseline.phase_variance_rate&&
                receipt.timing_base_seconds==reference_grid_reserve&&
                receipt.timing_error_seconds==baseline.timing_error_seconds,
                "delay proxy changed a held physical timing/oscillator parameter");
        if(receipt.admitted)require(receipt.correct_energy_lower>=.75&&
                receipt.correct_energy_lower>=3*receipt.competing_energy_upper,
                "reserve screen bypassed canonical energy admission");
    }
}
} // namespace

int main(int argc,char** argv) try {
    if(fsk_modes().size()!=7)
        throw std::runtime_error("The historical seven-mode Fast FSK timing appraisal requires revision b64fb966");
    std::optional<std::size_t> selected_case=7,selected_reserve;
    for(int i=1;i<argc;++i) {
        const std::string_view argument(argv[i]);
        if(argument=="--list") {
            for(std::size_t index=0;index<fsk_modes().size();++index)
                std::cout<<index<<" clean48k "<<fsk_modes()[index].id<<'\n';
            std::cout<<"7 reference recordedSSB20v2 HF-high10Hz/3ms four-wide/public44100minimum pinnedT256\n"
                <<"8 nonintegral optional48001Hz4-wide\n"
                <<"--case=all covers0..7; optionalcase8 is explicit\n"
                <<"--case=default is the historical alias for reference7, not the operating Auto policy\n"
                <<"--reserve=baseline|5ms|10ms|all; no arguments selects reference7/all reserves\n";
            return 0;
        }
        if(argument.starts_with("--case=")) {
            const auto value=argument.substr(7);
            if(value=="all")selected_case.reset();else selected_case=parse_case(value);
        } else if(argument.starts_with("--reserve=")) {
            const auto value=argument.substr(10);
            if(value=="all")selected_reserve.reset();else selected_reserve=parse_reserve(value);
        } else throw std::runtime_error("use --list, --case=0..8|reference|default|nonintegral|all, --reserve=baseline|5ms|10ms|all");
    }
    const auto started=std::chrono::steady_clock::now();
    std::cout<<std::setprecision(17)
        <<"timing_reserve_screen=canonical_compatibility_delay_proxy PCM_calls=0"
        <<" peer_contract=FSKv2_public44100_nominal_rate_bound"
        <<" pinned_reference_timing_base_seconds="<<reference_grid_reserve
        <<" current_operating_Auto_selection=not_tested"
        <<" physical_delay_claim=0 noisy_timing_qualification=0 operating_receipt_export=0\n";
    std::vector<std::size_t> selection;
    if(selected_reserve)selection.push_back(*selected_reserve);
    else selection={0,1,2};
    if(selected_case)run(*selected_case,selection);
    else for(std::size_t index=0;index<8;++index)run(index,selection);
    std::cout<<"geometry_assertions="<<assertions<<" elapsed_seconds="
        <<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()
        <<" scope=timing_reserve_geometry_only\n";
    return 0;
} catch(const std::exception& error) {
    std::cerr<<"geometry_assertions_before_failure="<<assertions<<" error="<<error.what()<<'\n';return 1;
}
