// Bounded pure calculation using the canonical private implementation. This
// exposes its width-specific calculation without copying modem/filter math or
// adding an operating debug API. No TX, RX, PCM, or propagation trial runs.
#include "../../src/fast/fsk_compatibility.cpp"
#include "datapump/fast/preset.hpp"
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace clock_raw_probe {
using namespace datapump;
using namespace datapump::fast;
using namespace datapump::fast::detail;
std::size_t assertions=0,calls=0,policy_calls=0,line_checks=0;
void require(bool yes,const char* text) {++assertions;if(!yes)throw std::runtime_error(text);}
Profile held_profile() {
    auto p=profile(Channel::ssb);apply_fsk_mode(p,"4-62.5spacing_6.25rate-FSK");return p;
}
ChannelAssumptions declared(double rf) {
    ChannelAssumptions a;a.baseband_ppm=100;
    a.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180;
    a.shift_ppm=1;a.shift_phase_rad_sqrt_s=.05*std::numbers::pi/180;a.shift_hz=rf;
    a.delay_ms=3;a.doppler_hz=10;a.spread_evolution=SpreadEvolution::gaussian;return a;
}
double reference_required(const Profile& p,const FskCompatibility& r,bool improved) {
    if(!r.admitted)return std::numeric_limits<double>::infinity();
    const auto x=std::log(p.fsk_tones/1.e-3),rank=double(r.projection_rank);
    const auto noise=rank+2*std::sqrt(rank*x)+2*x;
    const auto fraction=improved?fsk_reference_signal_fraction(r,.1):
        r.correct_energy_lower_before_phase*.01/(4*std::numbers::e);
    if(!(fraction>0)||r.total_perturbation_energy_upper>.025*fraction)
        return std::numeric_limits<double>::infinity();
    return 10*std::log10(noise/(2*fraction*r.core_seconds*
        expected_snr_reference_band(Channel::ssb).bandwidth_hz()));
}
void receipt_contract(const Profile& wire,const ChannelAssumptions& a,const FskCompatibility& r,
    FskReceiveGeometry geometry,double reserve) {
    require(r.sample_rate==geometry.sample_rate&&r.wire_sample_rate==wire.sample_rate&&
        r.unconverted_input==geometry.unconverted_input&&r.timing_base_seconds==reserve,
        "working/wire sample rate, route, or timing reserve lost provenance");
    if(!r.core_count)return;
    const auto c=r.clock_ppm*1.e-6;
    const auto timing=reserve+32*c+1./geometry.sample_rate;
    require(std::abs(r.timing_error_seconds-timing)<1.e-14,"working timing grid used the wire rate");
    const auto boundary=std::size_t(std::ceil(static_cast<long double>(geometry.sample_rate)/
        (wire.sample_rate*(1.L-c))));
    const auto ramp=.002/(1-c);
    const auto expected_guard=std::size_t(std::ceil(geometry.sample_rate*(r.delay_ms*.001+timing+
        ramp+r.input_support_seconds)))+boundary;
    require(r.guard_samples==expected_guard,"TX boundary rounding or working guard was omitted");
    require(r.transmit_boundary_samples==boundary&&r.transmit_ramp_support_seconds==ramp,
        "physical-clock stretch of TX ramp/boundary support was omitted");
    if(geometry.unconverted_input) {
        double maximum=0;
        for(const auto hardware:audio::detail::rate_candidates(wire.sample_rate,fsk_public_minimum_hardware_rate))
            maximum=std::max(maximum,audio::Resampler::source_support_seconds(wire.sample_rate,hardware,true));
        constexpr auto correction=audio::Resampler::maximum_rate_correction;
        const auto halo=std::uint64_t(std::ceil(geometry.sample_rate*maximum/((1-correction)*(1-correction))));
        const auto support=double(halo)/geometry.sample_rate+
            (audio::Resampler::source_support_seconds(wire.sample_rate,wire.sample_rate,true)+3./wire.sample_rate)/(1-c);
        require(r.native_filter_halo_samples==halo&&std::abs(r.input_support_seconds-support)<1.e-14,
            "raw receive geometry narrowed the remote TX routes or used receive Fs for source support");
        require(r.clock_lag_perturbation_rms==0,"raw input acquired an application RX lag commutator");
    }
    if(!r.minimum_hardware_rate)return; // Ideal rejection precedes response assembly.
    require(r.transmit_hardware_rate_floor==fsk_public_minimum_hardware_rate&&
        r.minimum_hardware_rate>=wire.fsk_minimum_hardware_rate,
        "local receive floor leaked into the public transmit contract");
    require(r.warped_correct_energy_lower<=r.ideal_correct_energy_lower+1.e-12&&
        r.warped_competing_energy_upper+1.e-12>=r.ideal_competing_energy_upper&&
        r.gaussian_filter_perturbation_rms>=r.stationary_filter_perturbation_rms,
        "clock correction improved an uncorrected stationary energy bound");
    const auto rms_time=std::sqrt((static_cast<long double>(r.core_count)*r.core_count-1)/
        (12.L*geometry.sample_rate*geometry.sample_rate));
    require(r.clock_core_perturbation_rms+1.e-14>=2*std::numbers::pi*r.clock_warp_hz*rms_time,
        "finite centered clock-warp RMS allowance was rounded inward");
    require(r.phase_variance_rate>0&&a.baseband_ppm==100,"clock fixture lost its oscillator impairments");
}
// Independent direct finite cos/sin sums for a two-point proper PSD with an
// explicitly nonaffine clock map. This falsifies the core-only Rw/Cw bound;
// it is not a realization, filtered-chain test, or universal proof by sampling.
void finite_warp_trace(const Profile& wire,const FskCompatibility& r) {
    auto p=wire;p.sample_rate=r.sample_rate;
    FskProjectionBank bank(p,r,r.common_frequency_hz);
    const auto base=wire.carrier_hz-(wire.fsk_tones-1)*wire.fsk_spacing_hz*.5+r.common_frequency_hz;
    long double correct=0,competing=0;
    for(const double sign:{-1.,1.})for(unsigned tone=0;tone<wire.fsk_tones;++tone) {
        const auto frequencies=bank.frequencies_hz(tone);
        std::vector<double> cc(frequencies.size()),cs(frequencies.size()),sc(frequencies.size()),ss(frequencies.size());
        for(std::size_t n=0;n<r.core_count;++n) {
            const auto t=(static_cast<long double>(n)-(r.core_count-1)*.5L)/r.sample_rate;
            const auto time=t+r.clock_ppm*1.e-6L*std::abs(t);
            const auto phase=2*std::numbers::pi_v<long double>*(base+sign*r.doppler_hz*.5)*time;
            const auto ic=std::cos(phase),is=std::sin(phase);
            for(std::size_t j=0;j<frequencies.size();++j) {
                const auto bp=2*std::numbers::pi_v<long double>*frequencies[j]*t;
                const auto bc=std::cos(bp),bs=std::sin(bp);
                cc[j]+=double(ic*bc);cs[j]+=double(ic*bs);sc[j]+=double(is*bc);ss[j]+=double(is*bs);
            }
        }
        const auto value=(bank.score(tone,cc,cs)+bank.score(tone,sc,ss))/(2*r.core_count);
        (tone?competing:correct)+=value;
    }
    require(correct+1.e-7>=r.warped_correct_energy_lower,
        "direct nonaffine two-point PSD retained less than the core-warp lower bound");
    require(competing<=r.warped_competing_energy_upper+1.e-7,
        "direct nonaffine two-point PSD exceeded the core-warp competing bound");
    ++line_checks;
    std::cout<<"finite_nonaffine_trace working="<<r.sample_rate<<" R="<<double(correct)
        <<" C="<<double(competing)<<" lower="<<r.warped_correct_energy_lower
        <<" upper="<<r.warped_competing_energy_upper<<'\n';
}
void invalid_geometry_contract() {
    auto p=held_profile();const auto a=declared(0);
    for(const auto rate:{0U,44099U,192001U}) {
        bool rejected=false;try {(void)fsk_compatibility(p,a,FskReceiveGeometry{rate,true},.020);}
        catch(const Error&) {rejected=true;}require(rejected,"invalid actual raw input rate was accepted");
    }
    p.fsk_minimum_hardware_rate=96000;
    bool rejected=false;try {(void)fsk_compatibility(p,a,FskReceiveGeometry{48000,true},.020);}
    catch(const Error&) {rejected=true;}require(rejected,"raw input silently relaxed the requested local floor");
    p.fsk_minimum_hardware_rate=0;rejected=false;
    try {(void)fsk_compatibility(p,a,FskReceiveGeometry{96000,false},.020);}catch(const Error&) {rejected=true;}
    require(rejected,"converted input silently changed the configured logical sample rate");
}
void matrix() {
    const auto wire=held_profile();validate(wire);
    require(wire.sample_rate==48000,"clock/raw fixture changed its peer nominal sample rate");
    std::cout<<std::setprecision(12)<<"clock_raw_matrix held_four_wide=1 wire_Fs="<<wire.sample_rate
        <<" primary_base=.020 max_direct_width_calls=400 max_direct_floor_attempts=1240"
        <<" max_policy_calls=8 max_policy_width_calls=160 max_policy_floor_attempts=400"
        <<" max_total_width_calls=560 max_total_floor_attempts=1640"
        <<" actual_Auto_not_invoked=1 communication_trials=0\n";
    invalid_geometry_contract();
    bool default20_covered=true;
    for(const double rf:{0.,30000000.}) {
        const auto a=declared(rf);validate(a);
        for(const auto geometry:std::array{FskReceiveGeometry{48000,false},FskReceiveGeometry{44100,true},
                                         FskReceiveGeometry{48000,true},FskReceiveGeometry{96000,true}}) {
            auto floors=geometry.unconverted_input?std::vector<std::uint32_t>{geometry.sample_rate}:
                audio::detail::rate_candidates(wire.sample_rate,fsk_public_minimum_hardware_rate);
            std::sort(floors.begin(),floors.end());
            bool primary_physical=false,primary_reference=false,trace_done=false;
            for(const auto reserve:fsk_timing_base_candidates) {
                bool admitted_at_reserve=false;
                for(const auto floor:floors)for(unsigned width=0;width<=4;++width) {
                    auto p=wire;p.fsk_minimum_hardware_rate=floor;
                    const auto r=calculate_width(p,a,width,reserve,geometry);++calls;
                    require(calls<=400,"bounded width/floor/reserve inventory exhausted");
                    receipt_contract(p,a,r,geometry,reserve);
                    const auto old_required=reference_required(p,r,false),new_required=reference_required(p,r,true);
                    std::cout<<"clock_raw RF="<<rf<<" raw="<<geometry.unconverted_input<<" working="<<geometry.sample_rate
                        <<" requested_floor="<<floor<<" selected_floor="<<r.minimum_hardware_rate
                        <<" base="<<reserve<<" J="<<width<<" admitted="<<r.admitted
                        <<" core="<<r.core_seconds<<" R0="<<r.ideal_correct_energy_lower
                        <<" C0="<<r.ideal_competing_energy_upper<<" stationary_beta="<<r.stationary_filter_perturbation_rms
                        <<" beta_core="<<r.clock_core_perturbation_rms<<" beta_lag="<<r.clock_lag_perturbation_rms
                        <<" Rw="<<r.warped_correct_energy_lower<<" Cw="<<r.warped_competing_energy_upper
                        <<" RG="<<r.correct_energy_lower_before_phase<<" R="<<r.correct_energy_lower
                        <<" C="<<r.competing_energy_upper<<" cap="<<r.gaussian_reference_covariance_eigenvalue_upper
                        <<" epsilon="<<r.total_perturbation_energy_upper<<" old_required="<<old_required
                        <<" eigen_required="<<new_required<<" reason="<<std::quoted(r.reason)<<'\n';
                    if(r.admitted) {
                        admitted_at_reserve=true;
                        require(r.correct_energy_lower>=.75&&r.correct_energy_lower>=3*r.competing_energy_upper,
                            "clock/raw route weakened the unchanged physical mean-energy gates");
                        if(reserve==.020) {primary_physical=true;primary_reference|=new_required<=20;}
                        if(geometry.unconverted_input&&geometry.sample_rate==48000&&!trace_done) {
                            finite_warp_trace(p,r);trace_done=true;
                        }
                    }
                }
                // Preserve all widths/floors at20ms; use fallback reserves
                // only when no20ms mean-energy route exists for this format.
                if(admitted_at_reserve)break;
            }
            if(geometry.unconverted_input&&geometry.sample_rate==48000)
                default20_covered&=primary_physical&&primary_reference;
            const auto selected=fsk_compatibility(wire,a,geometry);++policy_calls;
            require(policy_calls<=8,"bounded public policy cross-check inventory exhausted");
            require(selected.sample_rate==geometry.sample_rate&&selected.wire_sample_rate==wire.sample_rate,
                "public ordered helper cache lost the raw/wire descriptor");
            std::cout<<"clock_raw_summary RF="<<rf<<" raw="<<geometry.unconverted_input<<" working="<<geometry.sample_rate
                <<" primary_physical="<<primary_physical<<" primary_reference20="<<primary_reference
                <<" policy_admitted="<<selected.admitted<<" policy_base="<<selected.timing_base_seconds
                <<" policy_J="<<selected.bucket_half_width
                <<" policy_old_required="<<reference_required(wire,selected,false)
                <<" policy_eigen_required="<<reference_required(wire,selected,true)
                <<" actual_Auto_not_invoked=1\n";
        }
    }
    std::cout<<"clock_raw_inventory assertions="<<assertions<<" direct_width_calls="<<calls
        <<" public_policy_calls="<<policy_calls
        <<" total_width_call_upper="<<calls+20*policy_calls
        <<" total_floor_attempt_upper=1640"
        <<" nonaffine_trace_controls="<<line_checks<<" raw48_reference20_route_exists="<<default20_covered<<'\n';
    require(default20_covered,"corrected raw48 twenty-ms default has no physical/reference20 route; thresholds unchanged");
}
} // namespace clock_raw_probe
int main() try {clock_raw_probe::matrix();return 0;}
catch(const std::exception& e) {std::cerr<<"Clock/raw pure calculation failed: "<<e.what()<<'\n';return 1;}
