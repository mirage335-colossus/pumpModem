// Retained theoretical feasibility calculation. No waveform, PCM, projector,
// receiver, random draw, or timing search is constructed. The native helpers
// supply physical compatibility, variable-clock intervals and IID thresholds.
// Predeclared: held RF0 Auto20/B10/D3 profile at RF0 and RF30MHz; 10/20ms
// independent DATA timing bases; existing +/-half-sample origin cells at
// +/-10/20ms error; 10ms/40ms/whole-gap edge windows; IID and AR1(.8); SNR
// 20/-10dB in explicit 2400/2500Hz bands centered on the held audio carrier.
// Conditional power calculations never turn mean diffuse energy into a
// realization lower bound. Native converter covariance is NOT qualified here.
#include "datapump/fast/preset.hpp"
#include "fast/fsk_compatibility.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/fsk_timing_interval.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string_view>

namespace {
using namespace datapump::fast;
using namespace datapump::fast::detail;
using Real=long double;
constexpr Real T=4.L/25,alpha_scale=.0025L,alpha_test=.0025L;
constexpr Real conditional_miss_comparison=.01L;
constexpr std::array<Real,2> reserves{.010L,.020L};
constexpr std::array<Real,2> reference_bands{2400,2500};
constexpr std::array<Real,2> snrs{20,-10};
constexpr std::array<Real,2> correlations{0,.8L};
constexpr std::array<Real,3> windows{.010L,.040L,0}; // Zero denotes the whole guarded gap.
std::size_t assertions=0;
void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
    ++assertions;
}
ChannelAssumptions assumptions(double rf) {
    ChannelAssumptions a;
    a.baseband_ppm=100;a.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180;
    a.shift_ppm=1;a.shift_phase_rad_sqrt_s=.05*std::numbers::pi/180;
    a.shift_hz=rf;a.shared_reference=false;a.margin=1;
    a.delay_ms=3;a.doppler_hz=10;a.spread_evolution=SpreadEvolution::gaussian;
    return a;
}
std::string_view mode(const Profile& profile) {
    for(const auto& entry:fsk_modes())
        if(entry.tones==profile.fsk_tones&&entry.spacing_hz==profile.fsk_spacing_hz)return entry.id;
    throw std::runtime_error("Auto selected a noncatalog FSK mode");
}
struct Moments {Real mu,v,b;};
Moments moments(std::uint64_t n,Real rho) {
    require(n>0&&rho>=0&&rho<1,"Invalid reference covariance geometry");
    if(rho==0)return {Real(n),Real(n),1};
    const auto q=rho*rho;
    // Exact Toeplitz tr(C^2), evaluated without allocating a covariance matrix.
    const auto v=Real(n)*(1+q)/(1-q)-2*q*(1-std::pow(q,Real(n)))/((1-q)*(1-q));
    return {Real(n),v,std::min(Real(n),(1+rho)/(1-rho))};
}
Real upper_energy(const Moments& m,Real h) {return m.mu+2*std::sqrt(m.v*h)+2*m.b*h;}
Real band_fraction(Real fs,Real carrier,Real bandwidth,Real rho) {
    const auto lo=carrier-bandwidth/2,hi=carrier+bandwidth/2;
    require(lo>0&&hi<fs/2,"Reference band is outside the explicit real-noise spectrum");
    if(rho==0)return 2*bandwidth/fs;
    // Normalized stationary AR1 PSD, integrated over BOTH signed bands.
    const auto primitive=[&](Real frequency) {
        return 2*std::atan((1+rho)/(1-rho)*std::tan(std::numbers::pi_v<Real>*frequency/fs));
    };
    return (primitive(hi)-primitive(lo))/std::numbers::pi_v<Real>;
}
struct Range {std::uint64_t first,past;std::uint64_t size() const {return past-first;}};
Range inside(Real first,Real past,std::uint64_t block_count) {
    const auto lo=std::ceil(first),hi=std::floor(past);
    require(std::isfinite(lo)&&std::isfinite(hi)&&lo>=0&&hi>lo&&hi<=block_count,
        "Guaranteed OFF intersection left the pinned block or became empty");
    return {static_cast<std::uint64_t>(lo),static_cast<std::uint64_t>(hi)};
}
Range off_intersection(const FskTimingInterval& origins,std::uint64_t gap_ticks,
    Real clock_ppm,Real guard_ticks,std::uint64_t block_count) {
    const auto end=fsk_timing_predict(origins,origins.reference_tick+gap_ticks,clock_ppm);
    require(end.qualified,"Canonical variable-clock propagation was unavailable");
    // Maximum possible start, minimum possible end: every point in this
    // interval is OFF for EVERY continuous parameter in the supplied cell.
    return inside(origins.hi+guard_ticks,end.interval.lo-guard_ticks,block_count);
}
std::uint64_t edge_signal_samples(const Range& window,bool late,Real boundary) {
    if(late) {
        const auto start=std::max(Real(window.first),std::ceil(boundary));
        return start>=window.past?0:window.past-static_cast<std::uint64_t>(start);
    }
    const auto end=std::min(Real(window.past),std::floor(boundary));
    return end<=window.first?0:static_cast<std::uint64_t>(end)-window.first;
}
Real miss_bound_at_fixed_energy(const Moments& m,Real lambda,Real threshold) {
    // Conditional on a FIXED realized mean s and independent Gaussian noise:
    // P(E<=mu+lambda-d) <= exp[-d^2/(4(v+2*b*lambda))]. The extra scale term
    // covers the simultaneous upper calibration-energy event by a union bound.
    const auto d=m.mu+lambda-threshold;
    if(!(d>0))return 1;
    return std::min(Real(1),alpha_scale+std::exp(-d*d/(4*(m.v+2*m.b*lambda))));
}
void reference_checks() {
    const auto one=moments(1,.8L),two=moments(2,.8L);
    require(std::abs(one.v-1)<1e-15L&&std::abs(two.v-(2+2*.8L*.8L))<1e-15L,
        "Closed covariance trace disagrees with elementary matrices");
    require(fsk::group_off_symbols==4&&fsk::ramp_seconds==.002,
        "Public OFF/ramp geometry changed; rederive the theoretical screen");
}

void screen(const Profile& held,double rf,Real reserve) {
    const auto declared=assumptions(rf);
    // Pure geometry only: a reserve is selected before this calculation and
    // changes the native timing base, never the physical delay declaration.
    const auto receipt=fsk_compatibility(held,declared,static_cast<double>(reserve));
    std::cout<<"admission rf_hz="<<rf<<" held_RF0_Auto20_mode="<<mode(held)
        <<" timing_base_ms="<<reserve*1000<<" admitted="<<receipt.admitted
        <<" physical_delay_ms="<<receipt.delay_ms<<" doppler_hz="<<receipt.doppler_hz
        <<" clock_ppm="<<receipt.clock_ppm<<" common_frequency_hz="<<receipt.common_frequency_hz
        <<" phase_variance_rate="<<receipt.phase_variance_rate<<" public_tx_floor="<<receipt.transmit_hardware_rate_floor
        <<" selected_capture_floor="<<receipt.minimum_hardware_rate<<" core_samples="<<receipt.core_count
        <<" correct_lower="<<receipt.correct_energy_lower<<" competing_upper="<<receipt.competing_energy_upper
        <<" input_support_seconds="<<receipt.input_support_seconds<<" reason="<<std::quoted(receipt.reason)
        <<" pure_geometry=1 operating_receipt_export=0\n";
    require(std::abs(receipt.timing_base_seconds-static_cast<double>(reserve))<1e-15,
        "Native compatibility did not preserve the independently selected timing base");
    if(!receipt.admitted)return;
    require(std::abs(receipt.delay_ms-declared.delay_ms*declared.margin*(1+declared.baseband_ppm*.5e-6))<1e-12,
        "Reserve preflight changed the physical propagation-delay bound");
    const auto fs=held.sample_rate;
    const std::uint64_t block_count=33ULL*fs,reference=fs;
    const auto gap_ticks=fsk::symbol_tick(fs,fsk::group_off_symbols);
    const Real guard_seconds=receipt.delay_ms*.001L+receipt.input_support_seconds+1.L/fs;
    const Real guard_ticks=guard_seconds*fs;
    const FskTimingInterval initial{Real(reference)-T*fs,Real(reference)+T*fs,reference};
    const auto calibration=off_intersection(initial,gap_ticks,receipt.clock_ppm,guard_ticks,block_count);
    const auto budget=fsk_timing_simultaneous_white_scale(Real(calibration.size()),calibration.size(),
        block_count,alpha_scale);
    require(budget.qualified&&budget.hypothesis_count_upper==(block_count+1)*(block_count+1),
        "Native simultaneous interval budget is unavailable or changed");
    const auto h_scale=budget.h_upper;
    const auto test_budget=fsk_timing_simultaneous_white_energy_upper(1,calibration.size(),block_count,alpha_test);
    require(test_budget.qualified,"Native simultaneous IID energy budget is unavailable");
    const auto h=test_budget.h_upper;
    const FskTimingInterval truth{Real(reference),Real(reference),reference};
    const auto true_end=fsk_timing_predict(truth,reference+gap_ticks,receipt.clock_ppm);
    require(true_end.qualified,"True-clock endpoint envelope is unavailable");
    std::cout<<"off_geometry rf_hz="<<rf<<" timing_base_ms="<<reserve*1000
        <<" gap_ms="<<Real(gap_ticks)*1000/fs<<" initial_hull_ms="<<2*T*1000
        <<" physical_guard_ms="<<guard_seconds*1000<<" origin_cell_half_samples=0.5"
        <<" clock_gap_growth_ms="<<receipt.clock_ppm*Real(gap_ticks)/fs/1000
        <<" calibration_samples="<<calibration.size()<<" calibration_ms="<<Real(calibration.size())*1000/fs
        <<" block_samples="<<block_count<<" interval_family_H="<<budget.hypothesis_count_upper
        <<" h_scale="<<h_scale<<" h_test="<<h<<" OFF_trim_includes_DATA_reserve=0 OFF_trim_includes_ramp=0\n";

    for(const int sign:{-1,1}) {
        const auto center=Real(reference)+sign*reserve*fs;
        const FskTimingInterval cell{center-.5L,center+.5L,reference};
        const auto whole=off_intersection(cell,gap_ticks,receipt.clock_ppm,guard_ticks,block_count);
        require(whole.first<=calibration.first&&whole.past>=calibration.past,
            "Initial-hull calibration is not contained in this candidate-cell OFF intersection");
        const bool late=sign>0;
        const Real abrupt_boundary=late?reference+gap_ticks:reference;
        // An ideal abrupt edge is optimistic. The second reference discards
        // both physical transition halos and the ramp INSIDE neighboring ON.
        // It still assumes nominal constant signal power in that settled part.
        const Real ramp_ticks=fsk::ramp_seconds*(1.L+receipt.clock_ppm*1.e-6L)*fs;
        const Real settled_boundary=late?true_end.interval.hi+guard_ticks+ramp_ticks:
            Real(reference)-guard_ticks-ramp_ticks;
        for(const auto seconds:windows) {
            auto window=whole;
            if(seconds>0) {
                const auto count=static_cast<std::uint64_t>(std::llround(seconds*fs));
                require(count<=whole.size(),"Predeclared edge window exceeds the guarded OFF intersection");
                if(late)window.first=window.past-count;else window.past=window.first+count;
            }
            const auto abrupt_count=edge_signal_samples(window,late,abrupt_boundary);
            const auto settled_count=edge_signal_samples(window,late,settled_boundary);
            require(settled_count<=abrupt_count,"Settled edge exposure exceeded its optimistic abrupt reference");
            for(const auto rho:correlations) {
                const auto cal=moments(calibration.size(),rho),test=moments(window.size(),rho);
                const auto denominator=cal.mu-2*std::sqrt(cal.v*h_scale);
                require(denominator>0,"The OFF intersection cannot support this reference-law scale bound");
                const auto sigma_mean=cal.mu/denominator;
                const auto sigma_on_upper_event=upper_energy(cal,h_scale)/denominator;
                auto threshold_factor=upper_energy(test,h);
                if(rho==0) {
                    const auto native=fsk_timing_simultaneous_white_energy_upper(1,window.size(),block_count,alpha_test);
                    require(native.qualified&&std::abs(native.chi_square_upper-threshold_factor)<1e-8L,
                        "IID formula differs from the canonical checked threshold");
                    threshold_factor=native.chi_square_upper;
                }
                const auto mean_threshold=sigma_mean*threshold_factor;
                const auto upper_threshold=sigma_on_upper_event*threshold_factor;
                const auto hp=std::log(1/conditional_miss_comparison),d=upper_threshold-test.mu;
                const auto required_lambda=d+4*test.b*hp+2*std::sqrt(test.v*hp+2*test.b*d*hp+4*test.b*test.b*hp*hp);
                for(const auto band:reference_bands)for(const auto snr:snrs) {
                    const auto fraction=band_fraction(fs,held.carrier_hz,band,rho);
                    const auto gamma=std::pow(10.L,snr/10)*fraction;
                    const auto abrupt_lambda=gamma*abrupt_count,settled_lambda=gamma*settled_count;
                    std::cout<<"edge_reference rf_hz="<<rf<<" timing_base_ms="<<reserve*1000
                        <<" center_error_ms="<<sign*reserve*1000<<" window="<<(seconds==0?"whole":"edge")
                        <<" window_ms="<<Real(window.size())*1000/fs<<" rho="<<rho<<" ref_band_hz="<<band
                        <<" ref_center_hz="<<held.carrier_hz<<" snr_db="<<snr
                        <<" held_Auto20_power_counterfactual="<<(snr!=20)<<" noise_band_fraction="<<fraction
                        <<" mu="<<test.mu<<" v="<<test.v<<" b_upper="<<test.b
                        <<" cal_lower="<<denominator<<" sigmaU_at_mean_cal="<<sigma_mean
                        <<" sigmaU_on_upper_cal_event="<<sigma_on_upper_event
                        <<" threshold_at_mean_cal="<<mean_threshold<<" threshold_on_upper_cal_event="<<upper_threshold
                        <<" abrupt_samples="<<abrupt_count<<" settled_samples="<<settled_count
                        <<" abrupt_lambda_mean_proxy="<<abrupt_lambda<<" settled_lambda_mean_proxy="<<settled_lambda
                        <<" abrupt_mean_above_mean_threshold="<<(test.mu+abrupt_lambda>mean_threshold)
                        <<" settled_mean_above_mean_threshold="<<(test.mu+settled_lambda>mean_threshold)
                        <<" required_FIXED_lambda_for_0p01_miss_plus_scale="<<required_lambda
                        <<" miss_upper_IF_fixed_lambda_equals_abrupt_proxy="<<miss_bound_at_fixed_energy(test,abrupt_lambda,upper_threshold)
                        <<" miss_upper_IF_fixed_lambda_equals_settled_proxy="<<miss_bound_at_fixed_energy(test,settled_lambda,upper_threshold)
                        <<" diffuse_power_guarantee=0 native_covariance_qualified=0\n";
                }
            }
        }
    }
}
}

int main() try {
    std::cout<<std::setprecision(17)<<"theoretical_OFF_timing_only=1 PCM_samples=0 receiver_constructions=0"
        <<" alpha_scale="<<alpha_scale<<" alpha_test="<<alpha_test
        <<" conditional_fixed_energy_miss_comparison="<<conditional_miss_comparison
        <<" production_reliability_policy=0 new_grid=0 repeated_block_union_claim=0\n";
    reference_checks();
    const auto held=resolve_snr_preset(Channel::ssb,20,assumptions(0)).profile;
    require(held.modulation==ModulationFamily::fsk&&held.fsk_tones==4&&held.fsk_spacing_hz==62.5&&
        held.sample_rate==48000&&held.fsk_minimum_hardware_rate==0,
        "Current v2 Auto20 profile changed; rederive held-profile cases explicitly");
    std::cout<<"held_profile selection=Auto20_RF0 mode="<<mode(held)<<" Fs="<<held.sample_rate
        <<" carrier_hz="<<held.carrier_hz<<" requested_capture_floor="<<held.fsk_minimum_hardware_rate<<'\n';
    try {
        const auto actual=resolve_snr_preset(Channel::ssb,20,assumptions(30e6)).profile;
        std::cout<<"separate_actual_Auto20_RF30 mode="<<mode(actual)
            <<" requested_capture_floor="<<actual.fsk_minimum_hardware_rate
            <<" same_held_mode="<<(actual.fsk_tones==held.fsk_tones&&actual.fsk_spacing_hz==held.fsk_spacing_hz)
            <<" used_for_held_comparison=0\n";
    } catch(const datapump::Error& error) {
        std::cout<<"separate_actual_Auto20_RF30 admitted=0 reason="<<std::quoted(error.what())<<'\n';
    }
    for(const auto rf:{0.,30e6})for(const auto reserve:reserves)screen(held,rf,reserve);
    std::cout<<"assertions="<<assertions<<" numeric_roundoff_certificate=none"
        <<" native_converter_covariance=unqualified diffuse_timing_coverage=unqualified\n";
} catch(const std::exception& error) {
    std::cerr<<"theoretical_OFF_timing_failed completed_assertions="<<assertions<<" reason="<<error.what()<<'\n';
    return 1;
}
