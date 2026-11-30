#include "datapump/fast/modem.hpp"
#include "fast/fsk_compatibility.hpp"
#include "fast/fsk_receiver.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/ssb_receiver.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace datapump;
using namespace datapump::fast;
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
double number(std::string_view value) {
    double result=0;
    const auto parsed=std::from_chars(value.data(),value.data()+value.size(),result);
    if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||!std::isfinite(result))
        throw Error("Invalid 2500 Hz reference SNR");
    return result;
}
std::uint64_t seed_value(std::string_view value) {
    std::uint64_t result=0;
    const auto parsed=std::from_chars(value.data(),value.data()+value.size(),result);
    if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size())
        throw Error("Invalid random seed");
    return result;
}
std::size_t index_value(std::string_view value,std::size_t maximum) {
    std::size_t result=0;
    const auto parsed=std::from_chars(value.data(),value.data()+value.size(),result);
    if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||result>maximum)
        throw Error("Fast FSK timing case index is outside its declared range");
    return result;
}
std::size_t mode_index(std::string_view value) {
    for(std::size_t i=0;i<fsk_modes().size();++i)if(fsk_modes()[i].id==value)return i;
    return index_value(value,fsk_modes().size()-1);
}
Channel mode_channel(std::size_t mode) {
    return mode==0?Channel::ssb:Channel::acoustic_short;
}
void run(std::size_t selected,std::size_t mode,std::optional<double> snr_2500_db,std::uint64_t seed) {
    auto profile=capacity_profile(mode_channel(mode));apply_fsk_mode(profile,fsk_modes()[mode].id);
    // Match the codec fixture's weak-SNR headroom before admission and before
    // any receiver-noise normalization. Preserve the existing clean amplitude.
    if(snr_2500_db)profile.amplitude=.001;
    const ChannelAssumptions clean;
    check(clean.baseband_ppm==0&&clean.baseband_phase_rad_sqrt_s==0&&
          clean.shift_ppm==0&&clean.shift_phase_rad_sqrt_s==0&&clean.shift_hz==0&&
          clean.delay_ms==0&&clean.doppler_hz==0&&
          clean.selective_slow_depth==0&&clean.selective_fast_depth==0,
          "Controlled timing reference requires zero declared impairments");
    const auto certificate=detail::fsk_waveform_reference(profile,clean);
    check(certificate.admitted,certificate.reason.c_str());
    validate_receiver_assumptions(profile,clean);
    check(certificate.delay_ms==0.&&certificate.doppler_hz==0.&&
          certificate.requested_clock_ppm==0.&&certificate.phase_variance_rate==0.&&
          certificate.common_frequency_hz==0.,
          "Timing oracle acquired an undeclared propagation or oscillator effect");
    // Same real-PCM power and seed convention as canonical SimulationChannel:
    // C/N0=SNR(2500 Hz)+10log10(2500); variance=(A^2/2)*(Fs/2)/(C/N0).
    const auto cn0_db_hz=snr_2500_db?*snr_2500_db+10*std::log10(2500.):0.;
    if(snr_2500_db)detail::validate_fsk_supported_cn0(cn0_db_hz);
    const auto noise_variance=snr_2500_db?.5*profile.amplitude*profile.amplitude*
        (.5*profile.sample_rate)*std::pow(10.,-cn0_db_hz/10):0.;
    check(!snr_2500_db||(std::isfinite(noise_variance)&&noise_variance>0.),
        "Timing fixture noise variance is outside its finite positive range");
    const auto noise_sigma=std::sqrt(noise_variance);
    std::mt19937_64 noise_rng(seed^0xc1c765c241487c89ULL);
    std::normal_distribution<double> gaussian;
    const fsk::Schedule schedule(profile);
    const auto symbol_samples=fsk::symbol_tick(profile.sample_rate,1);
    const std::array<std::uint64_t,3> prefixes{0,137,symbol_samples-1};
    const auto prefix=prefixes[selected];
    // End after active settling, the bounded acquisition word, the first
    // complete public group, and two symbols of actual lookahead. This cannot
    // include a whole 2048-bit physical interval.
    const auto source_samples=fsk::symbol_tick(profile.sample_rate,
        fsk::settling_symbols+schedule.preamble_symbols()+schedule.group_symbols(0)+2);
    const auto truth_origin=fsk::symbol_tick(profile.sample_rate,fsk::settling_symbols)+prefix;
    check(prefix+source_samples<std::uint64_t{42}*profile.sample_rate,
        "FSK timing oracle exceeded its forty-two-second input budget");
    check(source_samples<transmission_samples(profile,1),
        "FSK timing oracle unexpectedly includes a whole physical interval");
    std::array<std::uint8_t,physical_interval_bits> bits{};
    std::uint32_t state=0x53a91d7bU;
    for(auto& bit:bits) {
        state^=state<<13;state^=state>>17;state^=state<<5;
        bit=static_cast<std::uint8_t>(state&1U);
    }
    std::size_t pulls=0,intervals=0;
    Transmitter transmitter(profile,[&](std::span<std::uint8_t> out) {
        check(out.size()==bits.size(),"FSK timing fixture lost fixed source geometry");
        if(pulls++)return false;
        std::ranges::copy(bits,out.begin());return true;
    });
    // Canonical TX, a fixed prefix and stationary noise supply no special
    // operating timing authority. The same unknown-input receiver is used.
    constexpr auto input_model=ReceiverInputModel::unknown;
    Receiver receiver(profile,IntervalSink([&](std::span<const float>){++intervals;}),{},{},{},input_model);
    const auto* native=detail::ReceiverDiagnostics::fsk(receiver);
    check(native&&receiver.backend_name()=="noncoherent-fsk","Timing oracle did not use the canonical native FSK receiver");
    check(receiver.input_model()==input_model&&native->quiet_progress().input_model==input_model&&
          !native->quiet_progress().timing_reference_model_assumed,
          "FSK timing receiver granted an unsupported input reference assumption");
    const auto input_sample_rate=receiver.input_sample_rate();
    check(input_sample_rate==profile.sample_rate&&input_sample_rate==certificate.sample_rate&&
          native->quiet_progress().timing_budget_seconds==certificate.timing_error_seconds,
          "FSK identity-input receiver does not match its preflight timing geometry");
    check(pulls==0,"FSK timing fixture consumed source before streaming began");
    std::array<float,997> buffer{};
    std::uint64_t observed=0;
    std::optional<std::int64_t> first_origin,last_origin;
    std::uint64_t acquisition_input_tick=0;
    long double maximum_error=0.;
    double first_uncertainty_seconds=0.,maximum_uncertainty_seconds=0.;
    struct IntervalExclusion {
        std::uint64_t observed_tick;
        std::size_t qualified_publications,unqualified_publications;
    };
    std::optional<IntervalExclusion> first_observed_interval_exclusion;
    const auto observe_timing_intervals=[&](const auto& progress) {
        // With the declared identity clock and no propagation, the true input
        // reference is nominal_reference_tick + prefix. Native relative
        // extrema include every qualified publication inside consume(), not
        // just the latest interval. The known zero-sample prefix and fixed
        // settling duration remain test-only timing oracles.
        if(progress.timing_qualified_publications&&
           (progress.timing_relative_lower_max>truth_origin||progress.timing_relative_upper_min<truth_origin)&&
           !first_observed_interval_exclusion)
            first_observed_interval_exclusion=IntervalExclusion{observed,
                progress.timing_qualified_publications,progress.timing_unqualified_publications};
    };
    const auto allowance_seconds=certificate.delay_ms*.001+fsk::ramp_seconds+certificate.timing_error_seconds;
    const auto allowance_ticks=static_cast<long double>(allowance_seconds)*profile.sample_rate;
    const auto start=std::chrono::steady_clock::now();
    const auto feed=[&](std::span<float> input) {
        // Stationary receiver noise occupies every leading-prefix, ON and OFF
        // sample. It must not be gated by signal presence or reset by chunks.
        if(snr_2500_db)for(auto& sample:input) {
            sample=static_cast<float>(sample+noise_sigma*gaussian(noise_rng));
            check(std::isfinite(sample),"Timing fixture generated a nonfinite noisy sample");
        }
        check(receiver.consume(input)==input.size(),"FSK timing receiver stopped during an unfinished source");
        observed+=input.size();
        check(!receiver.progress().physical_complete,"FSK timing prefix was mistaken for physical completion");
        const auto timing=native->quiet_progress();
        observe_timing_intervals(timing);
        if(receiver.progress().acquired) {
            const auto origin=native->timing_origin_input_tick();
            const auto uncertainty=timing.timing_uncertainty_seconds;
            if(!first_origin) {
                first_origin=origin;acquisition_input_tick=observed;
                first_uncertainty_seconds=uncertainty;
            }
            last_origin=origin;
            const auto error=std::abs(static_cast<long double>(origin)-truth_origin);
            maximum_error=std::max(maximum_error,error);
            maximum_uncertainty_seconds=std::max(maximum_uncertainty_seconds,uncertainty);
        }
        if(std::chrono::steady_clock::now()-start>std::chrono::seconds(120))
            throw Error("FSK prefix timing oracle exceeded its bounded 120-second local wall budget");
    };
    // The zero-valued source prefix shifts arrival only; feed adds the same
    // stationary receiver noise as during the waveform. This is not delay spread
    // or an arrival oracle supplied to the receiver.
    for(auto remaining=prefix;remaining;) {
        const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(remaining,buffer.size()));
        std::fill_n(buffer.begin(),count,0.F);
        feed(std::span(buffer).first(count));remaining-=count;
    }
    for(auto remaining=source_samples;remaining;) {
        const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(remaining,buffer.size()));
        const auto generated=transmitter.read(std::span(buffer).first(count));
        check(generated==count,"FSK source ended inside the bounded timing prefix");
        feed(std::span(buffer).first(generated));remaining-=generated;
    }
    check(pulls==1&&transmitter.samples_generated()==source_samples&&intervals==0,
        "FSK timing fixture changed source pulls or emitted a partial interval");
    receiver.finish();
    check(!receiver.progress().physical_complete&&!receiver.physical_completion_input_tick(),
        "FSK partial-input EOF fabricated observed quiet completion");
    check(first_origin&&last_origin,"FSK public prefix did not acquire timing");
    check(native->started_helpers()<native->worker_budget(),"FSK timing helpers exceeded their caller-inclusive budget");
    const auto first_error=static_cast<long double>(*first_origin)-truth_origin;
    const auto final_error=static_cast<long double>(*last_origin)-truth_origin;
    const auto timing=native->quiet_progress();
    // This constructor consumes identity input at the profile's sample rate.
    // Use the actual receiver reserve and verify the preflight receipt still
    // describes that route, rather than silently trusting a separate geometry.
    const auto timing_ticks=static_cast<long double>(timing.timing_budget_seconds)*input_sample_rate;
    const bool timing_receipt_matches_preflight=certificate.sample_rate==input_sample_rate&&
        input_sample_rate==profile.sample_rate&&
        timing.timing_budget_seconds==certificate.timing_error_seconds;
    // The former T/256 policy reserved 30+1 ticks at 48 kHz. Preserve that
    // historical comparison separately; current acceptance uses the physical
    // receipt selected before source/PCM, not the delay/ramp allowance above.
    constexpr long double historical_t_over_256_limit_ticks=31.;
    observe_timing_intervals(timing);
    const bool qualified_intervals_contain_truth=timing.timing_qualified_publications>0&&
        std::isfinite(timing.timing_relative_lower_max)&&std::isfinite(timing.timing_relative_upper_min)&&
        timing.timing_relative_lower_max<=truth_origin&&timing.timing_relative_upper_min>=truth_origin;
    std::cout<<std::setprecision(12)<<"timing_case="<<selected<<" mode="<<fsk_modes()[mode].id
        <<" channel="<<channel_name(profile.channel)<<" expected_origin="<<truth_origin
        <<" input_model=unknown model_assumed=0 model_scope=unknown"
        <<" model_is_float_pcm_distribution_proof=0"
        <<" snr_2500_db="<<(snr_2500_db?std::to_string(*snr_2500_db):"off")
        <<" seed="<<seed<<" amplitude="<<profile.amplitude
        <<" cn0_db_hz="<<(snr_2500_db?std::to_string(cn0_db_hz):"off")
        <<" noise_variance="<<noise_variance
        <<" first_origin="<<*first_origin<<" final_origin="<<*last_origin
        <<" first_error_ticks="<<first_error<<" final_error_ticks="<<final_error
        <<" maximum_absolute_error_ticks="<<maximum_error
        <<" charged_guard_ticks="<<allowance_ticks<<" receipt_guard_samples="<<certificate.guard_samples
        <<" input_sample_rate="<<input_sample_rate<<" preflight_working_sample_rate="<<certificate.sample_rate
        <<" current_receipt_timing_base_seconds="<<certificate.timing_base_seconds
        <<" receiver_receipt_matches_preflight="<<timing_receipt_matches_preflight
        <<" timing_component_ticks="<<timing_ticks
        <<" historical_t_over_256_limit_ticks="<<historical_t_over_256_limit_ticks
        <<" historical_t_over_256_within_limit="<<(maximum_error<=historical_t_over_256_limit_ticks)
        <<" within_timing_component="<<(maximum_error<=timing_ticks)
        <<" first_native_uncertainty_seconds="<<first_uncertainty_seconds
        <<" maximum_native_uncertainty_seconds="<<maximum_uncertainty_seconds
        <<" final_native_uncertainty_seconds="<<timing.timing_uncertainty_seconds
        <<" native_timing_budget_seconds="<<timing.timing_budget_seconds
        <<" native_timing_anchor_epoch="<<timing.timing_anchor_epoch
        <<" native_timing_anchor_input_tick="<<timing.timing_anchor_input_tick
        <<" native_declared_clock_ppm="<<timing.declared_clock_ppm
        <<" public_groups="<<timing.groups<<" sync_present_groups="<<timing.sync_present
        <<" data_present_groups="<<timing.data_present
        <<" data_delivery=synchronous_current_group"
        <<" erased_data_groups="<<timing.erased_data_groups
        <<" acquisition_observed_tick="<<acquisition_input_tick<<" total_observed_samples="<<observed
        <<" worker_budget="<<native->worker_budget()<<" started_helpers="<<native->started_helpers()
        <<" workspace_bound="<<receiver.workspace_bytes()
        <<" wall_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<'\n';
    const auto previous_precision=std::cout.precision();
    std::cout<<std::setprecision(std::numeric_limits<long double>::max_digits10)
        <<"timing_interval_coverage case="<<selected<<" mode="<<fsk_modes()[mode].id
        <<" seed="<<seed<<" true_relative_reference_ticks="<<truth_origin
        <<" qualified_publications="<<timing.timing_qualified_publications
        <<" unqualified_publications="<<timing.timing_unqualified_publications
        <<" all_qualified_intervals_contain_truth="<<qualified_intervals_contain_truth;
    if(timing.timing_qualified_publications)
        std::cout<<" relative_lower_max_ticks="<<timing.timing_relative_lower_max
            <<" relative_upper_min_ticks="<<timing.timing_relative_upper_min
            <<" width_min_ticks="<<timing.timing_width_min<<" width_max_ticks="<<timing.timing_width_max
            <<" lower_extremum_publication="<<timing.timing_lower_extremum_publication
            <<" lower_extremum_reference_tick="<<timing.timing_lower_extremum_reference_tick
            <<" lower_extremum_observed_tick="<<timing.timing_lower_extremum_observed_tick
            <<" upper_extremum_publication="<<timing.timing_upper_extremum_publication
            <<" upper_extremum_reference_tick="<<timing.timing_upper_extremum_reference_tick
            <<" upper_extremum_observed_tick="<<timing.timing_upper_extremum_observed_tick;
    else std::cout<<" relative_lower_max_ticks=none relative_upper_min_ticks=none"
        <<" width_min_ticks=none width_max_ticks=none"
        <<" lower_extremum_publication=none lower_extremum_reference_tick=none lower_extremum_observed_tick=none"
        <<" upper_extremum_publication=none upper_extremum_reference_tick=none upper_extremum_observed_tick=none";
    // Several references can be published inside one input block. This records
    // the first observed exclusion, not the first inner failing publication.
    // Extrema metadata identify exact witnesses, not the order of failure.
    if(first_observed_interval_exclusion)
        std::cout<<" first_observed_exclusion_tick="<<first_observed_interval_exclusion->observed_tick
            <<" first_observed_exclusion_qualified_publications="<<first_observed_interval_exclusion->qualified_publications
            <<" first_observed_exclusion_unqualified_publications="<<first_observed_interval_exclusion->unqualified_publications;
    else std::cout<<" first_observed_exclusion_tick=none first_observed_exclusion_qualified_publications=none"
        <<" first_observed_exclusion_unqualified_publications=none";
    std::cout<<'\n'<<std::setprecision(previous_precision);
    // This case has no propagation delay. The independently charged
    // physical ramp exclusion cannot also pay an estimator alignment error.
    // The timing component already includes the one-sample rounding guard.
    const auto timing_passed=maximum_error<=timing_ticks;
    if(!timing_passed||!qualified_intervals_contain_truth) {
        // Read only the search-union metadata and bounded excerpt near its
        // selected origin. These are already-computed receiver scores; the
        // appraisal performs no search, rescoring, or candidate reranking.
        const auto& acquisition=native->acquisition_timing_progress();
        const auto count=std::min(acquisition.count,acquisition.samples.size());
        std::cout<<"acquisition_timing_failure coarse_origin="<<acquisition.coarse_origin
            <<" coarse_first_origin="<<acquisition.coarse_first_origin
            <<" coarse_last_origin="<<acquisition.coarse_last_origin
            <<" union_first_origin="<<acquisition.union_first_origin
            <<" union_last_origin="<<acquisition.union_last_origin
            <<" evaluated_pairs="<<acquisition.evaluated_pairs
            <<" evaluated_origins_at_selected_cfo="<<acquisition.evaluated_origins
            <<" excerpt_first_origin="<<acquisition.first_origin
            <<" excerpt_last_origin="<<acquisition.last_origin
            <<" selected_origin="<<acquisition.selected_origin
            <<" selected_frequency_hz="<<acquisition.selected_frequency_hz
            <<" stored_excerpt_candidates="<<acquisition.count<<" printed_excerpt_candidates="<<count<<'\n';
        for(std::size_t i=0;i<count;++i) {
            const auto& sample=acquisition.samples[i];
            std::cout<<"acquisition_timing_candidate index="<<i<<" origin="<<sample.origin
                <<" train_strength="<<sample.train_strength<<" check_strength="<<sample.check_strength
                <<" train_wanted="<<sample.train_wanted<<" check_wanted="<<sample.check_wanted
                <<" train_raw_energy="<<sample.train_raw_energy<<" check_raw_energy="<<sample.check_raw_energy
                <<" train_available="<<sample.train_available<<" train_present="<<sample.train_present
                <<" check_available="<<sample.check_available<<" check_present="<<sample.check_present<<'\n';
        }
    }
    check(timing_receipt_matches_preflight,
        "FSK identity-input receiver timing receipt differs from its preflight geometry");
    check(qualified_intervals_contain_truth,
        "FSK qualified timing intervals did not all contain the exact shifted-prefix reference");
    check(std::isfinite(timing.timing_width_min)&&std::isfinite(timing.timing_width_max)&&
          timing.timing_width_min>=0&&timing.timing_width_max>=timing.timing_width_min,
          "FSK qualified timing interval widths were not finite and ordered");
    check(timing_passed,
        "FSK timing origin exceeded the current physical receipt timing reserve");
    // The prefix includes one complete public group and lookahead. Require
    // useful calendar progress, while allowing intentionally deferred DATA;
    // full-message delivery remains a separate codec qualification.
    check(timing.groups>=1&&(timing.sync_present>0||timing.data_present>0),
        "FSK timing prefix acquired but did not advance a positive public group");
    // A held epoch can still start wrong. This bounded initial-acquisition check
    // does not qualify a full source/codec roundtrip, every search-grid offset,
    // long-message tracking, or a general timing-success probability.
}
}
int main(int argc,char** argv) try {
    std::size_t selected=1,mode=0;
    std::optional<double> snr_2500_db;
    std::uint64_t seed=521;
    for(int i=1;i<argc;++i) {
        const std::string_view argument(argv[i]);
        if(argument.starts_with("--case="))selected=index_value(argument.substr(7),2);
        else if(argument.starts_with("--mode="))mode=mode_index(argument.substr(7));
        else if(argument.starts_with("--snr-2500-db="))snr_2500_db=number(argument.substr(14));
        else if(argument.starts_with("--seed="))seed=seed_value(argument.substr(7));
        else if(argument=="--ideal-timing-reference")
            throw Error("--ideal-timing-reference is unsupported: the operating Fast FSK receiver uses unknown input only");
        else if(argument=="--list") {
            std::cout<<"case 0: no leading silence\ncase 1: 137 leading-zero samples\n"
                <<"case 2: one symbol minus one leading-zero samples\n";
            for(std::size_t index=0;index<fsk_modes().size();++index)
                std::cout<<"mode "<<index<<": "<<fsk_modes()[index].id<<'\n';
            return 0;
        } else throw Error("Use --case=0..2, --mode=0..1 or a catalog ID, --snr-2500-db=dB, --seed=N, or --list (input model: unknown)");
    }
    run(selected,mode,snr_2500_db,seed);
    std::cout<<"Fast FSK "<<(snr_2500_db?"noisy":"clean")<<" public-prefix timing contract passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
