#include "fast/fsk_compatibility.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/audio.hpp"
#include "fast/fsk_schedule.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <iostream>
#include <iomanip>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <stop_token>
#include <vector>

// Pure finite-projection and admission calculations. No modem transmitter,
// receiver, propagation simulation, PCM communication trial or BER inference.
using namespace datapump;
using namespace datapump::fast;
using namespace datapump::fast::detail;
namespace {
void check(bool condition,const char* text) {if(!condition)throw std::runtime_error(text);}
Profile mode(std::string_view id,Channel channel=Channel::ssb) {
    auto p=profile(channel);apply_fsk_mode(p,id);return p;
}
void projection_algebra(const Profile& p) {
    const auto receipt=fsk_compatibility(p,{});
    check(receipt.admitted,"clean finite-projection test geometry was rejected");
    FskProjectionBank bank(p,receipt);
    check(bank.rank()==receipt.projection_rank&&receipt.bins_per_tone==2*receipt.bucket_half_width+1,
          "real projection rank differs from its admitted bucket geometry");
    check(receipt.bucket_half_width==0,"a clean wide choice retained unnecessary noise bins");
    const auto tone=p.fsk_tones/2;
    const auto frequencies=bank.frequencies_hz(tone);
    std::vector<double> cosine(frequencies.size()),sine(frequencies.size());
    const double target=frequencies[frequencies.size()/2];
    long double energy=0;
    // A deterministic basis-vector identity, evaluated directly in real
    // arithmetic independently of the closed finite-sum Gram construction.
    for(std::size_t n=0;n<receipt.core_count;++n) {
        const auto t=(static_cast<double>(n)-(receipt.core_count-1)*.5)/p.sample_rate;
        const auto value=std::cos(2*std::numbers::pi*target*t)+.3*std::sin(2*std::numbers::pi*target*t);
        energy+=value*value;
        for(std::size_t side=0;side<frequencies.size();++side) {
            cosine[side]+=value*std::cos(2*std::numbers::pi*frequencies[side]*t);
            sine[side]+=value*std::sin(2*std::numbers::pi*frequencies[side]*t);
        }
    }
    const auto projected=bank.score(tone,cosine,sine);
    check(std::abs(projected-static_cast<double>(energy))<1.e-7*energy,
          "finite real Gram projection failed its independent basis-vector identity");
    std::vector<std::complex<double>> correlations(frequencies.size());
    for(std::size_t i=0;i<correlations.size();++i)correlations[i]={cosine[i],sine[i]};
    check(bank.score(tone,correlations)==projected,"complex correlation adapter changed the real projector");
}
void oscillator_and_receipt_contracts() {
    auto p=mode("4-6.25spacing_6.25rate-FSK");
    ChannelAssumptions a;a.baseband_ppm=100;a.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180;
    a.shift_ppm=1;a.shift_phase_rad_sqrt_s=.05*std::numbers::pi/180;a.shift_hz=30000000;
    a.delay_ms=2;a.doppler_hz=1;
    const auto receipt=fsk_compatibility(p,a);
    // The original tight-positive assertion failed once known input support
    // was charged. Unit conversion remains required on rejected receipts.
    const auto scale=1-a.baseband_ppm*.5e-6;
    const auto q=(a.baseband_phase_rad_sqrt_s*a.baseband_phase_rad_sqrt_s+
                  a.shift_phase_rad_sqrt_s*a.shift_phase_rad_sqrt_s)/scale;
    check(std::abs(receipt.phase_variance_rate-q)<1.e-14&&
          std::abs(receipt.doppler_hz-a.doppler_hz/scale)<1.e-14&&
          std::abs(receipt.delay_ms-a.delay_ms*(1+a.baseband_ppm*.5e-6))<1.e-14,
          "physical-to-nominal clock conversion was omitted or applied twice");
    auto supported=mode("4-62.5spacing_6.25rate-FSK");
    const auto supported_receipt=fsk_compatibility(supported,a);
    check(supported_receipt.admitted,"ordinary SSB has no supported wide FSK fallback");
    FskProjectionBank lower(supported,supported_receipt,-supported_receipt.common_frequency_hz);
    FskProjectionBank upper(supported,supported_receipt,supported_receipt.common_frequency_hz);
    auto wrong=p;apply_fsk_mode(wrong,"16-6.25spacing_6.25rate-FSK");
    bool rejected=false;try {FskProjectionBank mismatch(wrong,supported_receipt);}catch(const Error&) {rejected=true;}
    check(rejected,"a compatibility receipt was reused with another tone bank");
}
// Direct covariance trace for one proper spectral line, evaluated from four
// independent real finite sums rather than the certificate's Dirichlet kernel.
std::pair<double,double> direct_line_trace(const Profile& p,const FskCompatibility& receipt,
    const FskProjectionBank& bank,double offset) {
    const auto transmitted=0U; // Edge tone, including all other candidate buckets.
    const auto incoming=p.carrier_hz-(p.fsk_tones-1)*p.fsk_spacing_hz*.5+offset;
    double correct=0,wrong=0;
    for(unsigned tone=0;tone<p.fsk_tones;++tone) {
        const auto frequencies=bank.frequencies_hz(tone);
        std::vector<double> cc(frequencies.size()),cs(frequencies.size()),
                            sc(frequencies.size()),ss(frequencies.size());
        for(std::size_t n=0;n<receipt.core_count;++n) {
            const auto t=(static_cast<double>(n)-(receipt.core_count-1)*.5)/p.sample_rate;
            const auto ic=std::cos(2*std::numbers::pi*incoming*t);
            const auto is=std::sin(2*std::numbers::pi*incoming*t);
            for(std::size_t side=0;side<frequencies.size();++side) {
                const auto bc=std::cos(2*std::numbers::pi*frequencies[side]*t);
                const auto bs=std::sin(2*std::numbers::pi*frequencies[side]*t);
                cc[side]+=ic*bc;cs[side]+=ic*bs;sc[side]+=is*bc;ss[side]+=is*bs;
            }
        }
        const auto trace=(bank.score(tone,cc,cs)+bank.score(tone,sc,ss))/receipt.core_count;
        if(tone==transmitted)correct=trace;else wrong+=trace;
    }
    return {correct,wrong};
}
void independent_discrete_psd() {
    const auto p=mode("4-6.25spacing_6.25rate-FSK");
    ChannelAssumptions a;a.doppler_hz=1;a.delay_ms=2;
    const auto receipt=fsk_compatibility(p,a);check(receipt.admitted,"PSD trace test profile rejected");
    const FskProjectionBank bank(p,receipt);
    // 3.025 Hz lies halfway between the certificate's 0.05-Hz grid points.
    // The symmetric tail has total mass p, and mass 1-p remains at zero;
    // its exact second moment is (B/2)^2. No Gaussian PSD is used.
    constexpr double tail=3.025;
    const auto mass=std::pow(a.doppler_hz*.5/tail,2);
    const auto center=direct_line_trace(p,receipt,bank,0);
    const auto positive=direct_line_trace(p,receipt,bank,tail);
    const auto negative=direct_line_trace(p,receipt,bank,-tail);
    const auto correct=(1-mass)*center.first+.5*mass*(positive.first+negative.first);
    const auto competing=(1-mass)*center.second+.5*mass*(positive.second+negative.second);
    check(correct+1.e-10>=receipt.ideal_correct_energy_lower&&
          competing<=receipt.ideal_competing_energy_upper+1.e-10,
          "independent off-grid spectral moment trace escaped the certificate");
}
void default_matrix(double doppler=1,double delay=2) {
    for(const auto& setting:fsk_modes())for(const double rf:{0.,30000000.}) {
        auto p=mode(setting.id);
        ChannelAssumptions a;a.baseband_ppm=100;a.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180;
        a.shift_ppm=1;a.shift_phase_rad_sqrt_s=.05*std::numbers::pi/180;a.shift_hz=rf;
        a.delay_ms=delay;a.doppler_hz=doppler;
        try {
            const auto r=fsk_compatibility(p,a);
            std::cout<<setting.id<<" B="<<doppler<<" D="<<delay<<" RF="<<rf<<" admitted="<<r.admitted<<" J="<<r.bucket_half_width
                <<" floor="<<r.minimum_hardware_rate<<" R="<<r.correct_energy_lower
                <<" C="<<r.competing_energy_upper<<" R0="<<r.correct_energy_lower_before_phase
                <<" C0="<<r.competing_energy_upper_before_phase<<" ideal_R0="<<r.ideal_correct_energy_lower
                <<" ideal_C0="<<r.ideal_competing_energy_upper<<" beta="<<r.input_perturbation_rms
                <<" linear_beta="<<r.gaussian_filter_perturbation_rms<<" round_beta="<<r.rounding_perturbation_rms
                <<" phase_energy="<<r.phase_perturbation_energy_upper
                <<" total_energy="<<r.total_perturbation_energy_upper<<" Gamma="<<r.bank_operator_upper
                <<" K="<<r.input_filter_gain_upper<<" L="<<r.input_filter_lipschitz_per_hz
                <<" M1="<<r.input_filter_absolute_lag_moment_seconds
                <<" core="<<r.core_seconds<<" tx_floor="<<r.transmit_hardware_rate_floor
                <<" geometry_floor="<<r.geometry_hardware_rate_floor<<" halo="<<r.native_filter_halo_samples
                <<" reason="<<r.reason<<'\n';
        } catch(const Error& e) {std::cout<<setting.id<<" RF="<<rf<<" invalid="<<e.what()<<'\n';}
    }
}
void quiet_gram_contract() {
    const auto p=mode("4-6.25spacing_6.25rate-FSK");
    const auto receipt=fsk_compatibility(p,{});check(receipt.admitted,"quiet Gram test geometry was rejected");
    const FskProjectionBank bank(p,receipt);
    const std::array<unsigned,8> diverse{{0,1,2,3,0,1,2,3}},repeated{{0,0,0,0,0,0,0,0}};
    const auto gram=bank.projector_sum_gram(diverse);
    long double trace=0;double trace_error=0;
    for(const auto& block:gram.blocks) {
        check(block.dimension==4&&block.values.size()==16&&block.operator_error_bound>0,
              "folded quiet Gram has the wrong fixed dimensions or no operator error");
        for(std::size_t i=0;i<block.dimension;++i)for(std::size_t j=0;j<block.dimension;++j)
            check(std::isfinite(block.values[i*block.dimension+j])&&
                  block.values[i*block.dimension+j]==block.values[j*block.dimension+i],
                  "quiet Gram lost exact symmetry or finite values");
        for(std::size_t i=0;i<block.dimension;++i)trace+=block.values[i*block.dimension+i];
        trace_error+=block.dimension*block.operator_error_bound;
    }
    check(std::abs(static_cast<double>(trace)-8*bank.rank())<=
        trace_error+8*bank.rank()*(gram.numerator_norm_upper-1)+1.e-8,
        "actual quiet Gram trace escaped its inverse/basis error envelope");
    const auto cutoff=fsk_quiet_threshold(gram,bank.rank());
    const auto repeated_cutoff=fsk_quiet_threshold(bank.projector_sum_gram(repeated),bank.rank());
    check(cutoff.bounded&&repeated_cutoff.bounded&&cutoff.white_tail_upper<=.01&&
          repeated_cutoff.white_tail_upper<=.01,
          "actual-bank white reference cutoff was unavailable or missed its declared tail");
    check(repeated_cutoff.ratio_cutoff>cutoff.ratio_cutoff,
          "folded repeated-tone denominator falsely gained independent noise observations");
}
void local_input_floor_contract() {
    auto p=mode("4-62.5spacing_6.25rate-FSK");
    const auto automatic=fsk_compatibility(p,{});check(automatic.admitted,"automatic input-floor test geometry rejected");
    auto requested=p;requested.fsk_minimum_hardware_rate=48000;
    const auto limited=fsk_compatibility(requested,{});
    check(limited.admitted&&limited.requested_hardware_rate==48000&&limited.minimum_hardware_rate>=48000&&
          fsk_minimum_hardware_rate(requested,{})==limited.minimum_hardware_rate,
          "local hardware floor was ignored or its cached receipt was reused");
    for(const auto& receipt:{automatic,limited}) {
        check(receipt.transmit_hardware_rate_floor==fsk_public_minimum_hardware_rate&&
              receipt.minimum_hardware_rate>=fsk_public_minimum_hardware_rate&&
              receipt.geometry_hardware_rate_floor==receipt.minimum_hardware_rate,
              "public playback floor and selected local capture floor were conflated");
        check(receipt.native_filter_halo_samples==audio::native_roundtrip_filter_halo_samples(p.sample_rate,
                  fsk_public_minimum_hardware_rate,receipt.minimum_hardware_rate),
              "retained geometry does not use independent public-TX/local-RX route support");
        check(receipt.core_count+2*receipt.guard_samples==receipt.full_count&&
              receipt.core_first==receipt.guard_samples,
              "floor-conditioned observation geometry is internally inconsistent");
    }
    check(limited.native_filter_halo_samples>=audio::native_roundtrip_filter_halo_samples(p.sample_rate,
              limited.minimum_hardware_rate,limited.minimum_hardware_rate),
              "raising capture floor improperly removed remote playback support");
    bool rejected=false;try {FskProjectionBank mismatch(requested,automatic);}catch(const Error&) {rejected=true;}
    check(rejected,"projection bank accepted a receipt with a different requested input floor");
    requested.fsk_minimum_hardware_rate=120000000;
    check(!fsk_compatibility(requested,{}).admitted,"an unavailable native hardware floor was admitted");
    auto tiny=p;tiny.amplitude=1.e-40;
    check(!fsk_compatibility(tiny,{}).admitted,"scale-free cache bypassed the normal-PCM source requirement");
}
void automatic_default_contract() {
    ChannelAssumptions a;a.baseband_ppm=100;a.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180;
    a.shift_ppm=1;a.shift_phase_rad_sqrt_s=.05*std::numbers::pi/180;
    a.delay_ms=2;a.doppler_hz=1;a.spread_evolution=SpreadEvolution::gaussian;
    const auto automatic=resolve_snr_preset(Channel::ssb,20,a);
    check(automatic.profile.modulation==ModulationFamily::fsk,
          "production Auto selected a phase/amplitude waveform for the diffuse SSB default");
    const auto receipt=fsk_compatibility(automatic.profile,a);
    check(receipt.admitted&&receipt.minimum_hardware_rate>=automatic.profile.fsk_minimum_hardware_rate,
          "production Auto returned an unadmitted FSK input configuration");
    const auto setting=std::find_if(fsk_modes().begin(),fsk_modes().end(),[&](const auto& item) {
        return item.tones==automatic.profile.fsk_tones&&item.spacing_hz==automatic.profile.fsk_spacing_hz;
    });
    check(setting!=fsk_modes().end(),"production Auto escaped the requested FSK catalog");
    std::cout<<"Auto SSB20 mode="<<setting->id<<" local_floor="<<automatic.profile.fsk_minimum_hardware_rate
        <<" selected_floor="<<receipt.minimum_hardware_rate<<" R_G="<<receipt.correct_energy_lower_before_phase
        <<" remaining_epsilon="<<receipt.total_perturbation_energy_upper
        <<" rank="<<receipt.projection_rank<<" J="<<receipt.bucket_half_width<<'\n';
    bool rejected=false;try {(void)resolve_snr_preset(Channel::ssb,-20,a);}catch(const Error&) {rejected=true;}
    check(rejected,"production Auto accepted the unqualified low-SNR diffuse configuration");
}
void automatic_hf_disturbed_contract() {
    // QEX's disturbed/low-latitude 10-Hz / 3-ms class is a new physical
    // expectation, not a relabeling of the historical B=1,D=2 control above.
    for(const double rf:{0.,30000000.}) {
        ChannelAssumptions a;a.baseband_ppm=100;a.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180;
        a.shift_ppm=1;a.shift_phase_rad_sqrt_s=.05*std::numbers::pi/180;a.shift_hz=rf;
        a.delay_ms=3;a.doppler_hz=10;a.spread_evolution=SpreadEvolution::gaussian;
        auto selected_profile=mode("4-62.5spacing_6.25rate-FSK");
        bool auto_rejected=false;std::string rejection_reason;
        try {selected_profile=resolve_snr_preset(Channel::ssb,20,a).profile;}
        catch(const Error& error) {auto_rejected=true;rejection_reason=error.what();}
        check(auto_rejected==(rf>0),"production Auto did not preserve the final broad-CFO unsupported boundary");
        if(auto_rejected)check(rejection_reason.find("synchronous work limit")!=std::string::npos,
              "broad-CFO Auto rejected for a reason other than the supported work policy");
        // Retain the SAME physical evidence when Auto is unsupported; the
        // held four-wide profile is not relabeled as an Auto-selected mode.
        const auto receipt=fsk_waveform_reference(selected_profile,a);
        check(selected_profile.modulation==ModulationFamily::fsk&&receipt.admitted,
              "held disturbed-HF physical configuration was lost");
        check(receipt.timing_base_seconds==.020&&receipt.unconverted_input&&
              receipt.sample_rate==selected_profile.sample_rate&&receipt.wire_sample_rate==selected_profile.sample_rate,
              "production Auto reference lost its usable20ms configured wire-rate geometry");
        check(receipt.transmit_hardware_rate_floor==fsk_public_minimum_hardware_rate&&
              receipt.geometry_hardware_rate_floor==receipt.minimum_hardware_rate,
              "disturbed-HF Auto returned a mismatched physical route receipt");
        const auto reference_work=fsk_operational_work(selected_profile,receipt);
        check(reference_work.admitted==!auto_rejected,
              "configured physical profile and final synchronous support boundary disagree");
        std::cout<<"Auto SSB20 B=10 D=3 RF="<<rf<<" auto_supported="<<!auto_rejected
            <<" profile_basis="<<(auto_rejected?"held_four_wide":"selected_Auto")
            <<" tones="<<selected_profile.fsk_tones
            <<" spacing="<<selected_profile.fsk_spacing_hz<<" local_floor="<<selected_profile.fsk_minimum_hardware_rate
            <<" selected_floor="<<receipt.minimum_hardware_rate<<" tx_floor="<<receipt.transmit_hardware_rate_floor
            <<" halo="<<receipt.native_filter_halo_samples<<" core="<<receipt.core_seconds
            <<" R="<<receipt.correct_energy_lower<<" C="<<receipt.competing_energy_upper
            <<" R_G="<<receipt.correct_energy_lower_before_phase<<" remaining_epsilon="
            <<receipt.total_perturbation_energy_upper<<" rank="<<receipt.projection_rank
            <<" J="<<receipt.bucket_half_width
            <<" raw_work_upper="<<reference_work.tone_bin_pair_evaluations_upper
            <<" reference48k_work_upper="<<reference_work.reference_work_units_upper<<'\n';
        // The wire choice is already fixed before any local format is known.
        // Local hints may reject actual input but cannot change that reference.
        auto raised=selected_profile;raised.fsk_minimum_hardware_rate=96000;
        const auto raised_reference=fsk_waveform_reference(raised,a);
        check(profile_id(raised)==profile_id(selected_profile)&&raised_reference.admitted&&
              raised_reference.requested_hardware_rate==0&&
              raised_reference.sample_rate==receipt.sample_rate&&
              raised_reference.core_count==receipt.core_count&&
              raised_reference.projection_rank==receipt.projection_rank&&
              raised_reference.correct_energy_lower==receipt.correct_energy_lower&&
              raised_reference.competing_energy_upper==receipt.competing_energy_upper,
              "a local capture-rate hint changed the shared waveform reference or peer identity");
        bool shared_rejected=false;
        try {validate_receiver_assumptions(raised,a);}catch(const Error&) {shared_rejected=true;}
        check(shared_rejected==auto_rejected,"shared waveform admission disagrees with the final work policy");
        bool below_hint_rejected=false;
        try {(void)fsk_compatibility(raised,a,FskReceiveGeometry{44100,true});}
        catch(const Error&) {below_hint_rejected=true;}
        check(below_hint_rejected,"configured waveform reference silently relaxed actual input's local rate hint");
        for(const auto rate:{44100U,48000U,96000U}) {
            const auto actual=fsk_compatibility(selected_profile,a,FskReceiveGeometry{rate,true});
            check(actual.admitted&&actual.timing_base_seconds==.020&&actual.sample_rate==rate&&
                  actual.wire_sample_rate==selected_profile.sample_rate,
                  "selected Auto wire mode has no physical20ms actual raw-format receipt");
            const auto work=fsk_operational_work(selected_profile,actual);
            const bool supported=rf==0;
            check(work.admitted==supported,
                  "actual-format synchronous support differs from the final bounded service policy");
            bool operational_rejected=false;
            try {validate_fsk_operational_work(selected_profile,actual);}
            catch(const Error&) {operational_rejected=true;}
            check(operational_rejected==!supported,
                  "actual-format policy validator disagrees with its prospective work receipt");
            std::cout<<"FSK local-format RF="<<rf<<" wire_rate="<<selected_profile.sample_rate
                <<" profile_basis="<<(auto_rejected?"held_four_wide":"selected_Auto")
                <<" input_rate="<<rate<<" mode_unchanged=1 base="<<actual.timing_base_seconds
                <<" J="<<actual.bucket_half_width<<" rank="<<actual.projection_rank
                <<" R="<<actual.correct_energy_lower<<" C="<<actual.competing_energy_upper
                <<" physical_admitted="<<actual.admitted<<" operational_admitted="<<work.admitted
                <<" raw_work_upper="<<work.tone_bin_pair_evaluations_upper
                <<" reference48k_work_upper="<<work.reference_work_units_upper
                <<" live_snr_measured_or_invented=0\n";
        }
        bool low_snr_rejected=false;
        try {(void)resolve_snr_preset(Channel::ssb,-20,a);}catch(const Error&) {low_snr_rejected=true;}
        check(low_snr_rejected,"production Auto accepted an uncovered low-SNR disturbed-HF reference");
    }
}
void timing_base_override_contract() {
    auto p=mode("4-62.5spacing_6.25rate-FSK");
    for(const double rf:{0.,30000000.}) {
        ChannelAssumptions a;a.baseband_ppm=100;a.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180;
        a.shift_ppm=1;a.shift_phase_rad_sqrt_s=.05*std::numbers::pi/180;a.shift_hz=rf;
        a.delay_ms=3;a.doppler_hz=10;a.spread_evolution=SpreadEvolution::gaussian;
        const auto baseline=fsk_compatibility(p,a,.16/256);
        const auto selected=fsk_compatibility(p,a);
        FskCompatibility expected;
        for(const auto reserve:std::array{.020,.010,.005,.16/256}) {
            expected=fsk_compatibility(p,a,reserve);if(expected.admitted)break;
        }
        check(baseline.admitted&&baseline.timing_base_seconds==.16/256&&
              selected.admitted==expected.admitted&&selected.timing_base_seconds==expected.timing_base_seconds&&
              selected.core_count==expected.core_count&&selected.projection_rank==expected.projection_rank&&
              selected.minimum_hardware_rate==expected.minimum_hardware_rate&&
              selected.correct_energy_lower==expected.correct_energy_lower&&
              selected.competing_energy_upper==expected.competing_energy_upper,
              "two-argument timing policy did not select the first physically admitted reserve");
        std::cout<<"Selected timing policy RF="<<rf<<" base="<<selected.timing_base_seconds
            <<" admitted="<<selected.admitted<<" rank="<<selected.projection_rank
            <<" floor="<<selected.minimum_hardware_rate<<" core="<<selected.core_seconds<<'\n';
        for(const double reserve:{.010,.020}) {
            const auto r=fsk_compatibility(p,a,reserve);
            const auto expected_timing=reserve+r.clock_ppm*1.e-6*32+1./p.sample_rate;
            const auto clock_fraction=r.clock_ppm*1.e-6;
            const auto ramp=.002/(1-clock_fraction);
            const auto boundary=static_cast<std::size_t>(std::ceil(1.L/(1.L-clock_fraction)));
            const auto expected_guard=static_cast<std::size_t>(std::ceil(p.sample_rate*
                (r.delay_ms*.001+expected_timing+ramp+r.input_support_seconds)))+boundary;
            check(r.timing_base_seconds==reserve&&r.timing_error_seconds==expected_timing&&
                  r.transmit_ramp_support_seconds==ramp&&r.transmit_boundary_samples==boundary&&
                  r.guard_samples==expected_guard&&r.core_first==expected_guard,
                  "explicit timing reserve was omitted, rescaled or reused from another cache entry");
            check(r.doppler_hz==baseline.doppler_hz&&r.phase_variance_rate==baseline.phase_variance_rate&&
                  r.delay_ms==baseline.delay_ms&&r.common_frequency_hz==baseline.common_frequency_hz,
                  "explicit timing reserve changed a physical channel/oscillator declaration");
            check(2*r.guard_samples>=r.full_count?r.core_count==0:
                  r.core_count==r.full_count-2*r.guard_samples,
                  "explicit timing reserve did not produce the exact guarded public core");
            std::cout<<"Timing-base physical screen RF="<<rf<<" base="<<reserve
                <<" admitted="<<r.admitted<<" R="<<r.correct_energy_lower<<" C="<<r.competing_energy_upper
                <<" J="<<r.bucket_half_width<<" floor="<<r.minimum_hardware_rate
                <<" geometry_floor="<<r.geometry_hardware_rate_floor<<" core="<<r.core_seconds
                <<" timing="<<r.timing_error_seconds<<" reason="<<r.reason<<'\n';
        }
        const auto repeated=fsk_compatibility(p,a);
        check(repeated.timing_base_seconds==selected.timing_base_seconds&&
              repeated.core_count==selected.core_count&&repeated.correct_energy_lower==selected.correct_energy_lower&&
              repeated.competing_energy_upper==selected.competing_energy_upper,
              "prospective timing-base entries collided with the operating-policy receipt cache");
    }
    // A dense tight bank needs a longer core than the widest reserve leaves.
    // The policy must preserve the waveform and try smaller certified bases.
    auto tight=mode("256-6.25spacing_6.25rate-FSK");
    const auto tight_selected=fsk_compatibility(tight,{});
    FskCompatibility tight_expected;
    for(const auto reserve:std::array{.020,.010,.005,.16/256}) {
        tight_expected=fsk_compatibility(tight,{},reserve);if(tight_expected.admitted)break;
    }
    check(tight_selected.admitted&&tight_selected.timing_base_seconds<.020&&
          tight_selected.timing_base_seconds==tight_expected.timing_base_seconds&&
          tight_selected.fsk_tones==256&&tight_selected.fsk_spacing_hz==6.25,
          "ordered timing policy failed to preserve an admitted tight waveform through fallback");
    ChannelAssumptions impossible;impossible.doppler_hz=1000;
    const auto rejected=fsk_compatibility(p,impossible);
    const auto last_rejection=fsk_compatibility(p,impossible,.16/256);
    check(!rejected.admitted&&rejected.timing_base_seconds==.16/256&&
          rejected.reason==last_rejection.reason,
          "all-reserve failure did not preserve the explicit smallest-reserve rejection");
    for(const double invalid:{-.001,.08,1.,std::numeric_limits<double>::infinity(),
                              std::numeric_limits<double>::quiet_NaN()}) {
        bool rejected=false;try {(void)fsk_compatibility(p,{},invalid);}catch(const Error&) {rejected=true;}
        check(rejected,"invalid explicit timing reserve was admitted");
    }
}
void reserve_snr_comparison() {
    // Theoretical scalar comparison of the EXISTING sufficient reference
    // screen on held waveform geometries. This is not another Auto selector
    // and does not assert a communication, coding or timing-success boundary.
    const auto p=mode("4-62.5spacing_6.25rate-FSK");
    constexpr double alpha=1.e-3,p_signal=.1,p_perturbation=.025;
    std::cout<<std::setprecision(12)<<"reserve_snr_comparison=held_four_wide"
        <<" actual_Auto_not_invoked=1 existing_rank_one_screen=1 communication_trials=0\n";
    for(const double rf:{0.,30000000.})for(const double reserve:std::array{.020,.010,.005,.16/256}) {
        ChannelAssumptions a;a.baseband_ppm=100;a.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180;
        a.shift_ppm=1;a.shift_phase_rad_sqrt_s=.05*std::numbers::pi/180;a.shift_hz=rf;
        a.delay_ms=3;a.doppler_hz=10;a.spread_evolution=SpreadEvolution::gaussian;
        const auto r=fsk_compatibility(p,a,reserve);
        std::cout<<"RF="<<rf<<" base="<<reserve<<" physical_admitted="<<r.admitted
            <<" rank="<<r.projection_rank<<" J="<<r.bucket_half_width<<" floor="<<r.minimum_hardware_rate
            <<" core="<<r.core_seconds<<" R_G="<<r.correct_energy_lower_before_phase
            <<" epsilon="<<r.total_perturbation_energy_upper;
        if(r.admitted) {
            const double rank=r.projection_rank,x=std::log(p.fsk_tones/alpha);
            const auto noise=rank+2*std::sqrt(rank*x)+2*x;
            const auto fraction=r.correct_energy_lower_before_phase*p_signal*p_signal/(4*std::numbers::e);
            const auto required=10*std::log10(noise*p.symbol_rate/
                (2*fraction*(r.core_seconds*p.symbol_rate)*expected_snr_reference_band(Channel::ssb).bandwidth_hz()));
            const bool phase_ok=r.total_perturbation_energy_upper<=p_perturbation*fraction;
            const auto improved=fsk_reference_signal_fraction(r,p_signal);
            const auto improved_required=10*std::log10(noise*p.symbol_rate/
                (2*improved*(r.core_seconds*p.symbol_rate)*expected_snr_reference_band(Channel::ssb).bandwidth_hz()));
            std::cout<<" signal_fraction="<<fraction<<" phase_screen="<<phase_ok
                <<" required_reference_snr_db="<<required<<" reference20_covered="<<(phase_ok&&required<=20)
                <<" input_covariance_cap="<<r.gaussian_input_covariance_eigenvalue_upper
                <<" gaussian_covariance_cap="<<r.gaussian_reference_covariance_eigenvalue_upper
                <<" stronger_fraction="<<improved<<" stronger_required_snr_db="<<improved_required
                <<" stronger_reference20_covered="<<(improved_required<=20&&
                    r.total_perturbation_energy_upper<=p_perturbation*improved);
        }
        std::cout<<" timing_success_external=1 reason="<<std::quoted(r.reason)<<'\n';
    }
}
long double independent_covariance_eigenvalue(const Profile& p,const FskCompatibility& r,
    double tail_frequency,bool variable_clock) {
    constexpr std::size_t dimension=6;
    std::array<long double,dimension*dimension> gram{};
    const long double base=p.carrier_hz-(p.fsk_tones-1)*p.fsk_spacing_hz*.5+r.common_frequency_hz+.111L;
    const long double mass=std::pow(static_cast<long double>(r.doppler_hz)*.5L/tail_frequency,2);
    check(mass>0&&mass<1,"independent PSD fixture has invalid normalized tail mass");
    const std::array<long double,3> frequency{base,base+tail_frequency,base-tail_frequency};
    const std::array<long double,3> weight{1-mass,mass*.5L,mass*.5L};
    for(std::size_t n=0;n<r.core_count;++n) {
        long double time=(static_cast<long double>(n)-(r.core_count-1)*.5L)/p.sample_rate;
        if(variable_clock)time+=static_cast<long double>(r.clock_ppm)*1.e-6L*std::abs(time);
        std::array<long double,dimension> column{};
        for(std::size_t k=0;k<3;++k) {
            const auto phase=2*std::numbers::pi_v<long double>*frequency[k]*time;
            const auto scale=std::sqrt(weight[k]/r.core_count);
            column[2*k]=scale*std::cos(phase);column[2*k+1]=scale*std::sin(phase);
        }
        for(std::size_t i=0;i<dimension;++i)for(std::size_t j=0;j<dimension;++j)
            gram[i*dimension+j]+=column[i]*column[j];
    }
    long double trace=0;for(std::size_t i=0;i<dimension;++i)trace+=gram[i*dimension+i];
    check(std::abs(trace-1)<1.e-12L,"independent real-line covariance has the wrong N/2 normalization");
    // Six-dimensional line-column Gram has the nonzero eigenvalues of the
    // full N-by-N covariance. Independent Jacobi rotations avoid constructing
    // that large covariance. This is a numerical falsifier, not the analytic
    // certificate used by admission.
    for(unsigned iteration=0;iteration<256;++iteration) {
        std::size_t i=0,j=1;long double largest=0;
        for(std::size_t a=0;a<dimension;++a)for(std::size_t b=a+1;b<dimension;++b)
            if(std::abs(gram[a*dimension+b])>largest) {largest=std::abs(gram[a*dimension+b]);i=a;j=b;}
        if(largest<1.e-24L)break;
        const auto off=gram[i*dimension+j];
        const auto tau=(gram[j*dimension+j]-gram[i*dimension+i])/(2*off);
        const auto tangent=std::copysign(1.L,tau)/(std::abs(tau)+std::sqrt(1+tau*tau));
        const auto cosine=1/std::sqrt(1+tangent*tangent),sine=tangent*cosine;
        gram[i*dimension+i]-=tangent*off;gram[j*dimension+j]+=tangent*off;
        gram[i*dimension+j]=gram[j*dimension+i]=0;
        for(std::size_t k=0;k<dimension;++k)if(k!=i&&k!=j) {
            const auto a=gram[k*dimension+i],b=gram[k*dimension+j];
            gram[k*dimension+i]=gram[i*dimension+k]=cosine*a-sine*b;
            gram[k*dimension+j]=gram[j*dimension+k]=sine*a+cosine*b;
        }
    }
    long double largest=0,off_diagonal=0;
    for(std::size_t i=0;i<dimension;++i) {
        largest=std::max(largest,gram[i*dimension+i]);
        for(std::size_t j=0;j<dimension;++j)if(i!=j)off_diagonal+=gram[i*dimension+j]*gram[i*dimension+j];
    }
    return largest+std::sqrt(off_diagonal)+1.e-12L;
}
void gaussian_reference_bound_contract() {
    constexpr double probability=.1;
    FskCompatibility synthetic;synthetic.admitted=true;synthetic.correct_energy_lower_before_phase=.8;
    const auto old=.8*probability*probability/(4*std::numbers::e);
    for(const auto cap:{.4,.5,.79,.8*(1-1.e-8),.8,1.,std::numeric_limits<double>::infinity()}) {
        synthetic.gaussian_reference_covariance_eigenvalue_upper=cap;
        const auto fraction=fsk_reference_signal_fraction(synthetic,probability);
        check(fraction>=old,"covariance-cap branch regressed the existing sufficient energy fraction");
        if(cap>=.8||cap==.8*(1-1.e-8))check(fraction==old,
            "unproved or nearly rank-one covariance cap did not retain the stronger old bound");
        if(cap==.4) {
            const auto exact_probability=-std::expm1(-4*fraction/.8); // Balanced two-real-eigenvalue chi-square2.
            check(exact_probability<=probability&&fraction>9*old,
                "balanced covariance fraction missed its independent exact chi-square2 control");
        }
    }
    synthetic.admitted=false;check(fsk_reference_signal_fraction(synthetic,probability)==0,
        "unadmitted physical geometry acquired a reference energy fraction");
    for(const double invalid:{0.,1.,-1.,std::numeric_limits<double>::quiet_NaN()}) {
        bool rejected=false;try {(void)fsk_reference_signal_fraction(synthetic,invalid);}catch(const Error&) {rejected=true;}
        check(rejected,"invalid Gaussian signal-tail probability was accepted");
    }
    const auto p=mode("4-62.5spacing_6.25rate-FSK");
    // Held covariance reference, independent of the production Auto choice.
    // Historical converted20ms outputs remain retained research evidence.
    std::cout<<"Gaussian-reference scope=held_four_wide configured_wire_reference=1"
        <<" actual_Auto_not_invoked=1 communication_trials=0\n";
    for(const double rf:{0.,30000000.}) {
        ChannelAssumptions a;a.baseband_ppm=100;a.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180;
        a.shift_ppm=1;a.shift_phase_rad_sqrt_s=.05*std::numbers::pi/180;a.shift_hz=rf;
        a.delay_ms=3;a.doppler_hz=10;a.spread_evolution=SpreadEvolution::gaussian;
        const auto r=fsk_waveform_reference(p,a);
        check(r.admitted&&r.timing_base_seconds==.020&&r.unconverted_input&&
              r.sample_rate==p.sample_rate&&r.wire_sample_rate==p.sample_rate,
              "held four-wide covariance reference lost its admitted20ms configured wire geometry");
        const auto base=p.carrier_hz-(p.fsk_tones-1)*p.fsk_spacing_hz*.5+r.common_frequency_hz+.111;
        for(const double tail:{257.125,base,p.sample_rate*.5-base})for(const bool warp:{false,true}) {
            const auto eigenvalue=independent_covariance_eigenvalue(p,r,tail,warp);
            check(eigenvalue<=r.gaussian_input_covariance_eigenvalue_upper+1.e-10L,
                "independent PSD/image covariance exceeded the analytical real-input eigenvalue cap");
            std::cout<<"Covariance finite-line control RF="<<rf<<" tail="<<tail<<" variable_clock_image="<<warp
                <<" measured_eigen_upper="<<static_cast<double>(eigenvalue)
                <<" certified_input_cap="<<r.gaussian_input_covariance_eigenvalue_upper
                <<" held_four_wide=1 configured_wire_reference=1 full_variable_clock_trace_claim=0\n";
        }
        const auto x=std::log(p.fsk_tones/1.e-3),rank=static_cast<double>(r.projection_rank);
        const auto noise=rank+2*std::sqrt(rank*x)+2*x;
        const auto fraction=fsk_reference_signal_fraction(r,probability);
        const auto required=10*std::log10(noise*p.symbol_rate/(2*fraction*r.core_seconds*p.symbol_rate*
            expected_snr_reference_band(Channel::ssb).bandwidth_hz()));
        check(required<=20&&r.total_perturbation_energy_upper<=.025*fraction,
            "twenty-ms Gaussian reference does not cover the held four-wide geometry at20dB");
        std::cout<<"Gaussian-reference held_four_wide=1 configured_wire_reference=1 RF="<<rf<<" base="<<r.timing_base_seconds
            <<" rank="<<r.projection_rank<<" cap="<<r.gaussian_reference_covariance_eigenvalue_upper
            <<" fraction="<<fraction<<" required_reference_snr_db="<<required
            <<" actual_Auto_not_invoked=1\n";
    }
}
double independent_retained_projection(const Profile& p,const FskCompatibility& receipt,
    std::size_t count,bool up,bool down,std::size_t tone,std::size_t first,std::size_t past,
    double cfo,std::span<const float> samples) {
    const auto rank=receipt.projection_rank,bins=receipt.bins_per_tone;
    std::vector<long double> gram(rank*rank),rhs(rank),basis(rank),factor(rank*rank);
    const fsk::Schedule::Position position{fsk::Schedule::Kind::sync,0,static_cast<unsigned>(tone),up,down};
    for(std::size_t i=first;i<past;++i) {
        const auto weight=fsk::amplitude_envelope(position,i,count,p.sample_rate);
        const auto t=(static_cast<long double>(i)-(count-1)*.5L)/p.sample_rate;
        for(unsigned k=0;k<bins;++k) {
            const auto frequency=p.carrier_hz+cfo+(static_cast<double>(tone)-(p.fsk_tones-1)*.5)*p.fsk_spacing_hz+
                (static_cast<double>(k)-(bins-1)*.5)*6.25;
            const auto phase=2*std::numbers::pi_v<long double>*frequency*t;
            basis[k]=weight*std::cos(phase);basis[bins+k]=weight*std::sin(phase);
        }
        for(unsigned j=0;j<rank;++j) {
            rhs[j]+=basis[j]*samples[i-first];
            for(unsigned k=0;k<rank;++k)gram[j*rank+k]+=basis[j]*basis[k];
        }
    }
    for(unsigned j=0;j<rank;++j)for(unsigned k=0;k<=j;++k) {
        auto value=gram[j*rank+k];
        for(unsigned l=0;l<k;++l)value-=factor[j*rank+l]*factor[k*rank+l];
        check(k!=j||value>0,"independent retained Gram is singular");
        factor[j*rank+k]=k==j?std::sqrt(value):value/factor[k*rank+k];
    }
    long double score=0;
    for(unsigned j=0;j<rank;++j) {
        for(unsigned k=0;k<j;++k)rhs[j]-=factor[j*rank+k]*rhs[k];
        rhs[j]/=factor[j*rank+j];score+=rhs[j]*rhs[j];
    }
    return static_cast<double>(score);
}
void partial_timing_projection_contract() {
    for(const auto fs:{44100U,48001U,192000U})
    for(const auto fraction:{-.45,-.1234567,0.,.45})
    for(const auto relative:{-33.,-.137,-.00001,0.,.00001,.137,33.}) {
        const auto frequency=fraction*fs,ticks=relative*fs;
        const auto coefficient=fsk_bounded_rotation(fs,frequency,ticks);
        const auto phase=2*std::numbers::pi_v<long double>*static_cast<long double>(frequency)/fs*ticks;
        const auto error=fsk_bounded_rotation_coefficient_error_upper();
        check(std::abs(coefficient.real()-std::cos(phase))<=error&&
              std::abs(coefficient.imag()-std::sin(phase))<=error,
              "shared bounded timing rotation missed its independent full relative-phase control");
    }
    for(const auto invalid:{std::pair{.46*48000.,0.},std::pair{1000.,33.*48000+.5}}) {
        bool rejected=false;try {(void)fsk_bounded_rotation(48000,invalid.first,invalid.second);}
        catch(const Error&) {rejected=true;}check(rejected,"bounded timing rotation accepted an unsupported coordinate");
    }
    for(const auto fs:{48000U,48001U})for(const double doppler:{0.,10.}) {
        auto p=mode("4-62.5spacing_6.25rate-FSK");p.sample_rate=fs;
        ChannelAssumptions a;a.doppler_hz=doppler;a.delay_ms=doppler?3:0;
        a.shift_hz=1000000;a.shift_ppm=1;
        const auto receipt=fsk_compatibility(p,a,.16/256);check(receipt.admitted,"partial timing test profile rejected");
        const auto tone=1U;
        const auto floor_count=static_cast<std::size_t>(4ULL*fs/25);
        const auto ceil_count=static_cast<std::size_t>((4ULL*fs+24)/25);
        for(auto count=floor_count;count<=ceil_count;++count)
        for(const auto flags:{std::pair{true,false},std::pair{false,true}}) {
            const auto first=flags.second?static_cast<std::size_t>(fs*.01):std::size_t{17};
            // Keep 1.5 ms of a falling edge in the actual retained
            // rows; a clip stopping 12 ms early cannot test that asymmetry.
            const auto past=count-static_cast<std::size_t>(fs*(flags.second?.0005:.012));
            FskTimingProjector projector(p,receipt,count,flags.first,flags.second,tone,first,past,.75);
            std::vector<float> input(past-first);long double energy=0;
            for(std::size_t i=0;i<input.size();++i) {
                // An arbitrary finite vector exercises the score/error law,
                // independently of an exact in-subspace basis identity.
                input[i]=static_cast<float>(.2*std::sin(.173*i)+.07*std::cos(.019*i)+.03*std::sin(.0007*i*i));
                energy+=static_cast<double>(input[i])*input[i];
            }
            const auto score=projector.score(input);
            const auto direct=independent_retained_projection(p,receipt,count,flags.first,flags.second,
                tone,first,past,.75,input);
            check(score&&std::abs(*score-direct)<=projector.projector_error_upper()*energy+1.e-10,
                  "partial timing score escaped its independent direct-Gram numeric envelope");
            check(projector.rank()==receipt.projection_rank&&projector.retained_count()==input.size()&&
                  projector.condition_upper()>=1&&std::isfinite(projector.projector_error_upper()),
                  "partial timing projector reported inconsistent geometry or condition");
            std::vector<double> cosine(receipt.bins_per_tone),sine(receipt.bins_per_tone);
            cosine.front()=1;
            const auto inverse_quadratic=projector.score_correlations(cosine,sine);
            check(projector.frequencies_hz().size()==receipt.bins_per_tone&&
                  inverse_quadratic>=0&&inverse_quadratic<=projector.inverse_operator_norm_upper()&&
                  std::isfinite(projector.inverse_operator_norm_upper()),
                  "raw-correlation score or physical inverse-norm adapter has inconsistent normalization");
            check(projector.owned_workspace_bytes()<=FskTimingProjector::owned_workspace_upper_bound(p,receipt)&&
                  projector.shared_weights_workspace_bytes()<=FskTimingProjector::shared_weights_upper_bound(fs,count),
                  "one-tone retained timing primitive exceeded its workspace allowance");
            bool rejected=false;try {FskTimingProjector singular(p,receipt,count,false,false,tone,0,1,.75);}
            catch(const Error&) {rejected=true;}check(rejected,"rank-deficient retained timing geometry was admitted");
            std::stop_source stop;stop.request_stop();check(!projector.score(input,stop.get_token()),
                "retained timing primitive ignored cancellation");
            std::cout<<"Partial timing algebra Fs="<<fs<<" count="<<count<<" B="<<doppler<<" rank="<<projector.rank()
                <<" up="<<flags.first<<" down="<<flags.second<<" condition="<<projector.condition_upper()
                <<" relative_error="<<projector.projector_error_upper()<<'\n';
        }
    }
}
void timing_basis_identity(const Profile& p,const FskCompatibility& receipt,double cfo,bool mixture) {
        const auto fs=p.sample_rate;
        const auto first=static_cast<std::size_t>(4ULL*fs/25),last=static_cast<std::size_t>((4ULL*fs+24)/25);
        for(std::size_t count=first;count<=last;++count)for(const auto flags:
            {std::pair{false,false},std::pair{true,false},std::pair{false,true}}) {
            FskTimingBank bank(p,receipt,count,flags.first,flags.second,cfo);
            const auto tone=1U;
            const auto frequency=p.carrier_hz+cfo+(static_cast<double>(tone)-(p.fsk_tones-1)*.5)*p.fsk_spacing_hz;
            const fsk::Schedule::Position position{fsk::Schedule::Kind::sync,0,tone,flags.first,flags.second};
            std::vector<float> basis(count);long double energy=0;
            for(std::size_t i=0;i<count;++i) {
                const auto t=(static_cast<double>(i)-(count-1)*.5)/fs;
                const auto weight=fsk::amplitude_envelope(position,i,count,fs);
                auto value=.3*std::cos(2*std::numbers::pi*frequency*t)+.11*std::sin(2*std::numbers::pi*frequency*t);
                if(mixture)value+=.04*std::cos(2*std::numbers::pi*(frequency-6.25)*t)+
                    .07*std::sin(2*std::numbers::pi*(frequency+receipt.bucket_half_width*6.25)*t);
                basis[i]=static_cast<float>(weight*value);
                energy+=static_cast<double>(basis[i])*basis[i];
            }
            const auto wanted=bank.score_tone(basis,tone);const auto all=bank.score(basis);
            check(wanted&&all&&std::abs(*wanted-static_cast<double>(energy))<1.e-6*energy,
                  "full real ramp-aware Gram failed its independent weighted-basis identity");
            check((*all)[tone]==*wanted&&std::distance(all->begin(),std::max_element(all->begin(),all->end()))==tone,
                  "wanted and competing timing hypotheses did not use identical envelope geometry");
            check(bank.owned_workspace_bytes()<=FskTimingBank::owned_workspace_upper_bound(p,receipt)&&
                  bank.shared_weights_workspace_bytes()<=FskTimingBank::shared_weights_upper_bound(fs,count),
                  "timing bank exceeded its predeclared public workspace bound");
            FskTimingBank sharing(p,receipt,count,flags.first,flags.second,cfo);
            check(sharing.shared_weights_identity()==bank.shared_weights_identity(),
                  "immutable timing weights were copied across identical bank shapes");
        }
}
void timing_projection_contract() {
    for(const auto fs:{48000U,48001U}) {
        auto p=mode("4-62.5spacing_6.25rate-FSK");p.sample_rate=fs;
        const auto receipt=fsk_compatibility(p,{});check(receipt.admitted,"clean timing primitive profile rejected");
        timing_basis_identity(p,receipt,0,false);
    }
    // Admitted multi-bin geometries, including a nonzero common offset and
    // an independent mixture of several frequencies in the wanted bucket.
    // This is finite-vector projection algebra, never a channel trial.
    for(const auto id:{"4-62.5spacing_6.25rate-FSK","16-62.5spacing_6.25rate-FSK"}) {
        const auto p=mode(id);ChannelAssumptions a;a.delay_ms=3;a.doppler_hz=10;
        a.shift_ppm=1;a.shift_hz=1000000;
        const auto receipt=fsk_compatibility(p,a,.16/256);
        check(receipt.admitted&&receipt.bucket_half_width>=1,
              "predeclared multi-bin timing algebra geometry was not admitted");
        timing_basis_identity(p,receipt,.75,true);
        std::cout<<"Multi-bin timing algebra mode="<<id<<" J="<<receipt.bucket_half_width
                 <<" rank="<<receipt.projection_rank<<" CFO=.75Hz\n";
    }
    std::cout<<"Public ramp-aware timing projection algebra passed\n";
}
}
int main(int argc,char** argv) try {
    if(argc==2&&std::string_view(argv[1])=="--default-matrix") {default_matrix();return 0;}
    if(argc==2&&std::string_view(argv[1])=="--hf-disturbed-matrix") {default_matrix(10,3);return 0;}
    if(argc==2&&std::string_view(argv[1])=="--auto-default") {automatic_default_contract();return 0;}
    if(argc==2&&std::string_view(argv[1])=="--auto-hf-disturbed") {automatic_hf_disturbed_contract();return 0;}
    if(argc==2&&std::string_view(argv[1])=="--timing-base-overrides") {timing_base_override_contract();return 0;}
    if(argc==2&&std::string_view(argv[1])=="--reserve-snr-comparison") {reserve_snr_comparison();return 0;}
    if(argc==2&&std::string_view(argv[1])=="--gaussian-reference-bound") {gaussian_reference_bound_contract();return 0;}
    if(argc==2&&std::string_view(argv[1])=="--partial-timing-projection") {partial_timing_projection_contract();return 0;}
    if(argc==2&&std::string_view(argv[1])=="--timing-projection") {timing_projection_contract();return 0;}
    const auto started=std::chrono::steady_clock::now();
    const std::array conditions{std::pair{0.,0.},std::pair{.5,1.},std::pair{1.,2.},
                               std::pair{10.,3.},std::pair{30.,7.}};
    for(const auto& setting:fsk_modes()) {
        const auto p=mode(setting.id,setting.tones==64&&setting.spacing_hz==62.5?Channel::wire:Channel::ssb);
        for(const auto [doppler,delay]:conditions) {
            ChannelAssumptions assumptions;assumptions.doppler_hz=doppler;assumptions.delay_ms=delay;
            const auto receipt=fsk_compatibility(p,assumptions);
            check(receipt.core_count>0&&receipt.correct_energy_lower>=0&&
                  receipt.competing_energy_upper>=0,"invalid finite response receipt");
            if(receipt.admitted)check(receipt.correct_energy_lower>=.75&&
                receipt.correct_energy_lower>=3*receipt.competing_energy_upper,
                "admission escaped the frozen energy margin");
            assumptions.spread_evolution=SpreadEvolution::gaussian;
            const auto gaussian=fsk_compatibility(p,assumptions);
            check(gaussian.admitted==receipt.admitted&&
                gaussian.correct_energy_lower==receipt.correct_energy_lower&&
                gaussian.competing_energy_upper==receipt.competing_energy_upper,
                "legacy fixed selector received different diffuse admission credit");
            std::cout<<setting.id<<" B="<<doppler<<" D="<<delay<<" admitted="<<receipt.admitted
                <<" R="<<receipt.correct_energy_lower<<" C="<<receipt.competing_energy_upper
                <<" core="<<receipt.core_seconds<<" J="<<receipt.bucket_half_width
                <<" hardware_floor="<<receipt.minimum_hardware_rate<<'\n';
        }
    }
    auto p=mode("4-6.25spacing_6.25rate-FSK");
    ChannelAssumptions impossible;impossible.delay_ms=100;
    check(!fsk_compatibility(p,impossible).admitted,"nonpositive core was admitted");
    impossible={};impossible.doppler_hz=1000;
    check(!fsk_compatibility(p,impossible).admitted,"unbounded diffuse energy separation was admitted");
    projection_algebra(p);
    projection_algebra(mode("4-62.5spacing_6.25rate-FSK"));
    auto changed=p;changed.sample_rate=44100;projection_algebra(changed);
    changed.sample_rate=48001;projection_algebra(changed);
    oscillator_and_receipt_contracts();independent_discrete_psd();quiet_gram_contract();local_input_floor_contract();
    timing_projection_contract();
    std::cout<<"Pure FSK compatibility checks passed in "
        <<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<<" seconds\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
