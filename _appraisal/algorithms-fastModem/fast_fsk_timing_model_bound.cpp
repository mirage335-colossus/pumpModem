#include "datapump/fast/preset.hpp"
#include "fast/fsk_compatibility.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <string_view>

// A THEORETICAL sufficient-bound screen, not a timing estimator or a channel
// simulation. No sample, waveform, projector bank or receiver is constructed.
// See fast-fsk-timing-model-bound.md for the derivation and applicability.
using namespace datapump::fast;
namespace {
using Real=long double;
constexpr Real symbol_seconds=4.L/25;
constexpr Real block_seconds=32;
// Provisional comparison levels for ONE fixed public timing block, not a
// production reliability policy or a union bound over repeated decisions.
constexpr Real alpha_model=.005L,alpha_off=.0025L,alpha_score=.0025L;
constexpr unsigned mode_cap=64;
constexpr std::array<unsigned,7> mode_counts{1,2,4,8,16,32,64};
constexpr std::array<Real,2> residual_ratios{.01L,.10L};
std::size_t assertions=0;
void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
    ++assertions;
}
struct Bounds {Real discarded_fraction,trace_ratio,proper,real;};
Bounds ratio_bounds(Real B,Real length,unsigned K,Real c) {
    const auto fraction=std::pow(B*length/K,2);
    if(!(fraction<1))return {fraction,std::numeric_limits<Real>::infinity(),1,1};
    const auto ratio=fraction/(1-fraction);
    // The Gaussian ratio theorem needs c > trace_ratio. The trivial bound is
    // retained outside that domain. Original residual and reference need not
    // be independent; the positive/negative spectral parts are independent.
    if(!(ratio<c))return {fraction,ratio,1,1};
    const auto proper=std::min(Real(1),std::numbers::e_v<Real>*ratio/c);
    return {fraction,ratio,proper,std::sqrt(proper)};
}
unsigned required_modes(Real B,Real length,Real c,bool proper) {
    // This is sufficient for THIS bound, not a necessary physical dimension.
    const auto probability=proper?alpha_model:alpha_model*alpha_model;
    const auto value=B*length*std::sqrt(1+std::numbers::e_v<Real>/(probability*c));
    if(!std::isfinite(value)||value>std::numeric_limits<unsigned>::max())
        throw std::runtime_error("theoretical mode count exceeds the bounded reporting type");
    return std::max(1U,static_cast<unsigned>(std::ceil(value)));
}
void rows(std::string_view name,Real B,Real length,std::string_view scope) {
    for(const auto c:residual_ratios) {
        const auto proper_required=required_modes(B,length,c,true);
        const auto real_required=required_modes(B,length,c,false);
        std::cout<<"mode_requirement case="<<name<<" B_hz="<<B<<" length_seconds="<<length
            <<" scope="<<scope<<" residual_reference_ratio="<<c
            <<" proper_sufficient_K="<<proper_required<<" real_sufficient_K="<<real_required
            <<" comparison_K_cap="<<mode_cap
            <<" proper_within_cap="<<(proper_required<=mode_cap)
            <<" real_within_cap="<<(real_required<=mode_cap)
            <<" physical_modulation_impossibility_claim=0\n";
        for(const auto K:mode_counts) {
            const auto bounds=ratio_bounds(B,length,K,c);
            require(bounds.proper>=0&&bounds.proper<=1&&bounds.real>=0&&bounds.real<=1,
                "theoretical probability bound left its valid range");
            std::cout<<"model_bound case="<<name<<" B_hz="<<B<<" length_seconds="<<length
                <<" scope="<<scope<<" K_including_DC="<<K
                <<" hypothetical_real_columns_per_tone="<<2*K
                <<" residual_reference_ratio="<<c
                <<" residual_total_trace_fraction_upper="<<bounds.discarded_fraction
                <<" residual_reference_trace_ratio_upper="<<bounds.trace_ratio
                <<" proper_probability_upper="<<bounds.proper
                <<" real_probability_upper="<<bounds.real
                <<" proper_meets_provisional_model_budget="<<(bounds.proper<=alpha_model)
                <<" real_meets_provisional_model_budget="<<(bounds.real<=alpha_model)
                <<" actual_real_image_binding=unproved"
                <<" projector_conditioning=not_instantiated score_separation=not_qualified\n";
        }
    }
}
ChannelAssumptions declared_ssb_reference(double B,double delay) {
    ChannelAssumptions a;
    a.baseband_ppm=100;
    a.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180;
    a.shift_ppm=1;a.shift_phase_rad_sqrt_s=.05*std::numbers::pi/180;
    a.shift_hz=0;a.shared_reference=false;a.margin=1;
    a.doppler_hz=B;a.delay_ms=delay;a.spread_evolution=SpreadEvolution::gaussian;
    return a;
}
std::string_view mode_id(const Profile& p) {
    for(const auto& mode:fsk_modes())
        if(mode.tones==p.fsk_tones&&mode.spacing_hz==p.fsk_spacing_hz)return mode.id;
    throw std::runtime_error("native geometry selected a noncatalog FSK profile");
}
void native_case(std::string_view name,double B,double delay,bool actual_auto) {
    const auto assumptions=declared_ssb_reference(B,delay);
    auto p=capacity_profile(Channel::ssb);
    if(actual_auto) {
        try {p=resolve_snr_preset(Channel::ssb,20,assumptions).profile;}
        catch(const datapump::Error& error) {
            std::cout<<"native_geometry case="<<name<<" auto_expected_snr_db=20 admitted=0"
                <<" reason=\""<<error.what()<<"\" waveform_trial=0\n";
            return;
        }
    } else apply_fsk_mode(p,"4-62.5spacing_6.25rate-FSK");
    require(p.modulation==ModulationFamily::fsk,"diffuse native geometry was not FSK");
    const auto receipt=datapump::fast::detail::fsk_compatibility(p,assumptions);
    std::cout<<"native_geometry case="<<name<<" selection="<<(actual_auto?"Auto20":"manual4wide")
        <<" mode="<<mode_id(p)<<" nominal_hz="<<p.sample_rate
        <<" admitted="<<receipt.admitted<<" B_hz="<<receipt.doppler_hz
        <<" delay_ms="<<receipt.delay_ms<<" clock_ppm="<<receipt.clock_ppm
        <<" common_frequency_hz="<<receipt.common_frequency_hz
        <<" input_support_seconds="<<receipt.input_support_seconds
        <<" native_filter_post_support_seconds="<<receipt.input_filter_post_support_seconds
        <<" timing_error_seconds="<<receipt.timing_error_seconds
        <<" guard_samples="<<receipt.guard_samples<<" core_samples="<<receipt.core_count
        <<" core_seconds="<<receipt.core_seconds<<" existing_bucket_real_rank="<<receipt.projection_rank
        <<" phase_variance_rate="<<receipt.phase_variance_rate
        <<" mean_energy_perturbation_not_realization_tail="<<receipt.total_perturbation_energy_upper
        <<" reason=\""<<receipt.reason<<"\" waveform_trial=0\n";
    if(!receipt.admitted)return;
    require(receipt.core_count>0&&receipt.core_seconds>0&&receipt.core_seconds<=symbol_seconds,
        "native receipt has an invalid held-tone core length");
    // Shortening L is shown as a separate INTERIOR-ONLY comparison. It does
    // not make the whole public timing word fit the model: transition strips,
    // common-window clipping, real carrier images and clock warping remain.
    rows(name,receipt.doppler_hz,receipt.core_seconds,"native_core_length_only");
    std::cout<<"applicability case="<<name
        <<" declared_phase_sobolev_model_applicable=0"
        <<" phase_reason="<<(receipt.phase_variance_rate>0?"Wiener_phase_has_no_finite_derivative_energy_receipt":"not_present")
        <<" remaining_requirements=transition_strips_real_image_filter_clock_CFO_grid_and_phase_allowance"
        <<" new_model_projectors_constructed=0 score_separation=not_qualified"
        <<" next_step=conditional_observed_model_rejection_and_erasure\n";
}
}
int main(int argc,char** argv) try {
    const bool analytic_only=argc==2&&std::string_view(argv[1])=="--analytic-only";
    if(argc>2||(argc==2&&!analytic_only))throw std::runtime_error("use no arguments or --analytic-only");
    std::cout<<std::setprecision(17)
        <<"theoretical_sufficient_bound_only=1 waveform_trials=0 PCM_samples=0 receiver_constructions=0"
        <<" comparison_block_seconds="<<block_seconds<<" alpha_model="<<alpha_model
        <<" alpha_OFF="<<alpha_off<<" alpha_score="<<alpha_score
        <<" production_reliability_policy=0 repeated_decision_union_claim=0\n";
    require(alpha_model+alpha_off+alpha_score==.01L,"provisional comparison split changed");
    require(required_modes(1,symbol_seconds,.1L,true)==12&&
            required_modes(1,symbol_seconds,.01L,true)==38&&
            required_modes(10,symbol_seconds,.1L,true)==118&&
            required_modes(10,symbol_seconds,.01L,true)==374,
        "ideal sufficient-bound reference counts changed");
    rows("B1_ideal_full_symbol",1,symbol_seconds,"phase_free_complex_envelope_only");
    rows("B10_ideal_full_symbol",10,symbol_seconds,"phase_free_complex_envelope_only");
    std::cout<<"formulation_stop case=B10_ideal_full_symbol bound_status=uniform_bound_not_useful"
        <<" reason=proper_sufficient_K_exceeds64"
        <<" larger_model_built=0 physical_modulation_rejected=0\n";
    if(!analytic_only) {
        // B1/D2 is a retained comparison, not the v2 HF-high default B10/D3.
        native_case("B1_D2_reference",1,2,true);
        native_case("B10_D3_wide",10,3,false);
    }
    std::cout<<"assertions="<<assertions<<" numeric_roundoff_certificate=none"
        <<" receiver_timing_coverage=unqualified physical_sensitivity=unqualified\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
