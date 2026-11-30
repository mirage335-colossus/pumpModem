// Bounded component/cost discriminator on already filtered synthetic complex
// observations. No waveform, source codec, physical sensitivity or receiver
// service qualification is performed here.
#include "fast_coherent_clock_generalized.hpp"
#include "fast_coherent_quiet_cost_fixture.hpp"
#include "fast/coherent_quiet_curve.hpp"
#include "fast/filter_history.hpp"
#include "datapump/fast/channel_assumptions.hpp"
#include "datapump/fast/profile.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
using namespace datapump::fast;
using namespace datapump::fast::detail;
using namespace datapump::fast::appraisal;
namespace gen=datapump::fast::appraisal::clock_generalized;
namespace encoding=datapump::fast::appraisal::cost_fixture_detail;
using Fixture=FastCoherentQuietCostFixture;
using C=std::complex<double>;
using R=long double;
constexpr std::uint64_t source_reference=10000;
constexpr std::string_view scope=
    " detector_clock_CFO_bound_component=1 physical_clock_carrier_binding=unqualified"
    " Wiener_path_coverage=unqualified PCM=0";
std::size_t assertions=0;

void require(bool value,const char* message) {
    ++assertions;
    if(!value)throw std::runtime_error(message);
}

struct Timer {
    std::chrono::steady_clock::time_point wall=std::chrono::steady_clock::now();
    std::clock_t cpu=std::clock();
    std::pair<double,double> elapsed() const {
        const auto finished=std::clock();
        if(cpu==std::clock_t(-1)||finished==std::clock_t(-1)||finished<cpu)
            throw std::runtime_error("Process CPU clock unavailable");
        return {std::chrono::duration<double>(std::chrono::steady_clock::now()-wall).count(),
            double(finished-cpu)/CLOCKS_PER_SEC};
    }
};

struct Case {
    Fixture input;
    Profile profile;
    ReceiverAssumptionBounds bounds;
    double nominal_period=0,clock_fraction=0,stride=0;
    std::string_view label;
};

void dense_filter(Fixture& input) {
    for(auto& word:input.words)for(std::size_t j=0;j<word.filter_taps;++j)
        word.weights[j]=j==10?C(1):std::polar(.0125,.37*double(j));
}

Case capacity_case(const Fixture& original) {
    Case out{original,capacity_profile(Channel::wire),{},Fixture::period,Fixture::clock_fraction,110,
        "B_capacity_dense21"};
    out.profile.constellation=256;
    out.bounds=receiver_assumption_bounds(out.profile,ChannelAssumptions{});
    require(out.profile.sample_rate==Fixture::processing_hz&&out.profile.symbol_rate==Fixture::baud,
        "Capacity profile differs from the original seed431 sample/symbol rates");
    require(std::abs(out.bounds.admitted.clock_ppm*1.e-6-Fixture::clock_fraction)<=
        8*std::numeric_limits<double>::epsilon()*Fixture::clock_fraction,
        "Capacity clock envelope differs from the original seed431 geometry");
    const auto frequency=2*std::numbers::pi*out.bounds.admitted.frequency_hz/out.profile.sample_rate;
    out.input.cell.frequency_low=-frequency;out.input.cell.frequency_high=frequency;
    dense_filter(out.input);
    return out;
}

Case classic_case(const Fixture& original) {
    // Freeze the historical Classic geometry for this synthetic calculation.
    // The waveform associated with these coordinates has been retired.
    Case out{original,profile(Channel::wire),{},0,0,128,"C_classic_spaced_dense21"};
    out.profile.constellation=256;
    out.profile.symbol_rate=15000.;
    constexpr double clock_ppm=300./(1.-300.*.5e-6);
    out.bounds={{0.,0.,0.},{clock_ppm,9300.*clock_ppm*1.e-6,0.},false};
    out.nominal_period=double(out.profile.sample_rate)/out.profile.symbol_rate;
    out.clock_fraction=out.bounds.admitted.clock_ppm*1.e-6;
    require(out.profile.sample_rate==Fixture::processing_hz&&out.nominal_period==3.2,
        "Classic wire profile differs from the predeclared 48kHz/3.2-sample geometry");
    const auto center_halfwidth=Fixture::tube_seconds*out.profile.sample_rate*out.clock_fraction+
        Fixture::anchor_halfwidth_symbols*out.nominal_period;
    const auto frequency=2*std::numbers::pi*out.bounds.admitted.frequency_hz/out.profile.sample_rate;
    out.input.cell={-center_halfwidth,center_halfwidth,
        out.nominal_period/(1+out.clock_fraction),out.nominal_period/(1-out.clock_fraction),
        -frequency,frequency};
    constexpr std::array<unsigned,coherent_quiet_word_symbols> offsets{
        0,1,2,3,36,37,38,39,72,73,74,75,108,109,110,111};
    for(std::size_t w=0;w<out.input.words.size();++w) {
        out.input.words[w].first_symbol_offset=128.*w-504.;
        out.input.words[w].symbol_offsets=offsets;
    }
    dense_filter(out.input);
    return out;
}

std::string actual_input_hash(const Case& trial) {
    // Keep the existing shared ring/geometry serialization unchanged. This
    // extra framed binding records the actual case profile/cache metadata;
    // the shared fixture's static baseline metadata is not a classic profile.
    const auto shared=fast_coherent_quiet_cost_hashes(trial.input);
    encoding::Bytes bytes;
    encoding::append_tag(bytes,"fast-coherent-clock-generalized/actual-input/v1");
    encoding::append_tag(bytes,shared.input_sha256);
    encoding::append_u64(bytes,source_reference);
    encoding::append_u64(bytes,trial.profile.sample_rate);
    encoding::append_u64(bytes,trial.profile.constellation);
    for(const auto value:{trial.profile.symbol_rate,trial.nominal_period,trial.clock_fraction,trial.stride,
        trial.bounds.requested.clock_ppm,trial.bounds.requested.frequency_hz,
        trial.bounds.admitted.clock_ppm,trial.bounds.admitted.frequency_hz})
        encoding::append_double(bytes,value);
    return encoding::sha256(bytes);
}

void print_input(const Case& trial,std::string_view phase,std::string_view original_input_hash) {
    const auto& input=trial.input;
    const auto hashes=fast_coherent_quiet_cost_hashes(input);
    std::cout<<std::setprecision(17)<<"generalized_input case="<<trial.label<<" phase="<<phase
        <<" component_only=1 postfiltered_math_input=1 modulation_trial=0 physical_sensitivity=unqualified"
        <<" receiver_service=unqualified seed="<<Fixture::seed<<" original_input_sha256="<<original_input_hash
        <<" ring_sha256="<<hashes.ring_sha256<<" geometry_sha256="<<hashes.geometry_sha256
        <<" shared_input_sha256="<<hashes.input_sha256<<" actual_input_sha256="<<actual_input_hash(trial)
        <<" serialization=canonical_le_u64_binary64_v1"
        <<" input_reference="<<input.reference<<" source_reference="<<source_reference
        <<" processing_hz="<<trial.profile.sample_rate<<" baud="<<trial.profile.symbol_rate
        <<" nominal_period="<<trial.nominal_period<<" admitted_clock_ppm="<<trial.bounds.admitted.clock_ppm
        <<" requested_frequency_hz="<<trial.bounds.requested.frequency_hz
        <<" admitted_frequency_hz="<<trial.bounds.admitted.frequency_hz
        <<" center_low="<<input.cell.center_low<<" center_high="<<input.cell.center_high
        <<" period_low="<<input.cell.period_low<<" period_high="<<input.cell.period_high
        <<" frequency_low="<<input.cell.frequency_low<<" frequency_high="<<input.cell.frequency_high
        <<" tube_seconds="<<Fixture::tube_seconds<<" anchor_halfwidth_symbols="<<Fixture::anchor_halfwidth_symbols
        <<" filter_taps=21 rolling_stride="<<trial.stride<<" rolling_scope=fixed_reference"
        <<" maximum_cells="<<input.limits.maximum_cells<<" maximum_depth="<<input.limits.maximum_depth<<scope<<'\n';
    for(std::size_t w=0;w<input.words.size();++w) {
        std::cout<<"generalized_word case="<<trial.label<<" phase="<<phase<<" word="<<w
            <<" first_symbol_offset="<<input.words[w].first_symbol_offset<<" offsets=";
        for(std::size_t k=0;k<input.words[w].count;++k)
            std::cout<<(k?",":"")<<input.words[w].symbol_offsets[k];
        std::cout<<scope<<'\n';
    }
}

struct Counts {
    std::size_t blocks=0,segments=0,coefficient_products=0,term_assemblies=0,primitive_interval_reads=0;
    std::size_t native_read_calls=0,replayed_blocks=0,failed_queries=0;
    SweepWork native{};
    explicit Counts(const gen::Work& work):blocks(work.blocks),segments(work.segments),
        coefficient_products(work.coefficient_products),term_assemblies(work.term_assemblies),
        primitive_interval_reads(work.primitive_interval_reads),native_read_calls(work.native_read_calls),
        replayed_blocks(work.replayed_blocks),failed_queries(work.failed_queries),native(work.native) {}
};

void report_work(const Case& trial,std::string_view phase,const gen::Work& work,const Counts& before,
    double wall,double cpu,std::size_t cache_bytes,std::size_t family_workspace_bytes) {
    std::cout<<std::setprecision(17)<<"generalized_work case="<<trial.label<<" phase="<<phase
        <<" wall_seconds="<<wall<<" process_cpu_seconds="<<cpu
        <<" timed_scope="<<(phase.starts_with("direct_")?"generalized_bound_only":"provider_and_native_family_including_cache_preparation")
        <<" blocks="<<work.blocks<<" delta_blocks="<<work.blocks-before.blocks
        <<" segments="<<work.segments<<" delta_segments="<<work.segments-before.segments
        <<" coefficient_products="<<work.coefficient_products
        <<" delta_coefficient_products="<<work.coefficient_products-before.coefficient_products
        <<" term_assemblies="<<work.term_assemblies<<" delta_term_assemblies="<<work.term_assemblies-before.term_assemblies
        <<" primitive_interval_reads="<<work.primitive_interval_reads
        <<" delta_primitive_interval_reads="<<work.primitive_interval_reads-before.primitive_interval_reads
        <<" native_read_calls="<<work.native_read_calls<<" delta_native_read_calls="<<work.native_read_calls-before.native_read_calls
        <<" replayed_blocks="<<work.replayed_blocks<<" delta_replayed_blocks="<<work.replayed_blocks-before.replayed_blocks
        <<" failed_queries="<<work.failed_queries<<" delta_failed_queries="<<work.failed_queries-before.failed_queries
        <<" coefficient_product_scope=Context_product_polynomial_convolution_pairs"
        <<" term_assembly_scope=initial_interval_Y_terms_per_native_block"
        <<" primitive_interval_read_scope=before_after_interval_reconstructions"
        <<" exhaustive_instruction_or_sample_read_accounting=0"
        <<" completed_sweep_blocks="<<work.native.blocks<<" delta_completed_sweep_blocks="<<work.native.blocks-before.native.blocks
        <<" completed_sweep_segments="<<work.native.segments<<" delta_completed_sweep_segments="<<work.native.segments-before.native.segments
        <<" completed_sweep_primitive_rebuilds="<<work.native.primitive_rebuilds
        <<" delta_completed_sweep_primitive_rebuilds="<<work.native.primitive_rebuilds-before.native.primitive_rebuilds
        <<" completed_sweep_primitive_updates="<<work.native.primitive_updates
        <<" delta_completed_sweep_primitive_updates="<<work.native.primitive_updates-before.native.primitive_updates
        <<" completed_sweep_symbol_updates="<<work.native.symbol_updates
        <<" delta_completed_sweep_symbol_updates="<<work.native.symbol_updates-before.native.symbol_updates
        <<" completed_sweep_arithmetic_operations="<<work.native.arithmetic_operations
        <<" delta_completed_sweep_arithmetic_operations="<<work.native.arithmetic_operations-before.native.arithmetic_operations
        <<" native_counter_scope=completed_sweeps_only partial_work_in_read_and_failed_query_counters=1"
        <<" maximum_blocks="<<work.limits.maximum_blocks<<" maximum_segments="<<work.limits.maximum_segments
        <<" maximum_coefficient_products="<<work.limits.maximum_coefficient_products
        <<" exhausted="<<work.exhausted<<" last_error="<<std::quoted(work.last_error)
        <<" component_peak_scratch_bytes="<<work.peak_scratch_bytes<<" cache_peak_workspace_bytes="<<cache_bytes
        <<" native_family_workspace_bytes="<<family_workspace_bytes
        <<" family_workspace_includes_cache="<<(family_workspace_bytes!=0)
        <<" worker_pool_bytes=0 worker_pool_stacks_bytes=0 worker_budget=1"
        <<" input_ring_storage_bytes="<<trial.input.ring.capacity()*sizeof(C)
        <<" component_state_bytes="<<sizeof(gen::Work)+sizeof(gen::Provider)
        <<" combined_dsp_peak_upper_bytes="<<work.peak_scratch_bytes+sizeof(gen::Work)+sizeof(gen::Provider)+
            std::max(cache_bytes,family_workspace_bytes)
        <<" workspace_scope=native_reported_bounds_not_process_rss"
        <<" serialization_outside_timed_dsp=1 real_time_pass_inferred=0"<<scope<<'\n';
}

void require_work(const gen::Work& work) {
    require(!work.exhausted&&work.failed_queries==0,"Generalized component work cap/arithmetic failure is unqualified");
}

void report_preparation(const Case& trial,std::string_view phase,CoherentQuietCurveCache& cache,bool rolling) {
    SweepWork total{};
    std::size_t curves=0;
    // The same immutable source identities1..7 are retained. Only word7 is
    // new in the rolling unit; counters below concern actual newly owned curves.
    const auto first=rolling?trial.input.words.size()-1:0;
    for(std::size_t w=first;w<trial.input.words.size();++w)
        if(const auto view=cache.diagnostic_view(w,trial.input.cell))
            for(const auto* curve:{view->raw,view->filtered})if(curve) {
                ++curves;
                const auto& d=curve->diagnostics();
                total.blocks+=d.blocks;total.primitive_rebuilds+=d.primitive_rebuilds;
                total.primitive_updates+=d.primitive_updates;total.symbol_updates+=d.symbol_updates;
                total.arithmetic_operations+=d.arithmetic_operations;
            }
    const auto& p=cache.progress();
    std::cout<<"generalized_cache case="<<trial.label<<" phase="<<phase
        <<" prepared_words="<<p.prepared<<" reused_words="<<p.reused<<" unavailable_words="<<p.unavailable
        <<" pending="<<p.pending<<" stale="<<p.stale<<" new_native_curves="<<curves
        <<" new_native_curve_blocks="<<total.blocks<<" new_native_curve_primitive_rebuilds="<<total.primitive_rebuilds
        <<" new_native_curve_primitive_updates="<<total.primitive_updates
        <<" new_native_curve_symbol_updates="<<total.symbol_updates
        <<" new_native_curve_arithmetic_operations="<<total.arithmetic_operations<<scope<<'\n';
}

CoherentQuietEvidence family(Case& trial,gen::Work& work,CoherentQuietCurveCache& cache,
    std::string_view phase,std::string_view original_hash,bool rolling) {
    print_input(trial,phase,original_hash);
    const Counts before(work);
    const Timer timer;
    gen::Provider provider(trial.input.history(),trial.input.words,trial.input.reference,trial.input.cell,work);
    CoherentQuietEvidence result;
    std::string exception;
    try {
        result=coherent_quiet_component_family(trial.input.history(),trial.input.words,trial.input.reference,
            trial.input.cell,provider.hook(),trial.input.limits,{},&cache,source_reference);
    } catch(const std::exception& error) {exception=error.what();}
    const auto [wall,cpu]=timer.elapsed();
    std::cout<<std::setprecision(17)<<"generalized_family case="<<trial.label<<" phase="<<phase
        <<" presence="<<int(result.presence)<<" absent="<<(result.presence==CoherentQuietPresence::absent)
        <<" fully_observed="<<result.fully_observed<<" family_partition_complete="<<result.family_partition_complete
        <<" evaluated_cells="<<result.evaluated_cells<<" negative_cells="<<result.negative_leaf_cells
        <<" negative_parameter_fraction="<<result.negative_parameter_fraction
        <<" maximum_sampled_mean="<<result.maximum_sampled_mean<<" maximum_mean_upper="<<result.maximum_mean_upper
        <<" maximum_fragment_upper="<<result.maximum_fragment_upper
        <<" provider_queries="<<provider.queries<<" provider_angular_only="<<provider.angular_only
        <<" provider_certificates="<<provider.certificates<<" provider_unavailable="<<provider.unavailable
        <<" native_prepared_geometries="<<result.prepared_geometries
        <<" native_interpolation_samples="<<result.interpolation_samples<<" native_filter_macs="<<result.filter_macs
        <<" native_carrier_tables="<<result.carrier_tables<<" native_identity_projection_reuses="<<result.identity_projection_reuses
        <<" reason="<<std::quoted(std::string(result.reason))<<" exception="<<std::quoted(exception)<<scope<<'\n';
    report_preparation(trial,phase,cache,rolling);
    report_work(trial,phase,work,before,wall,cpu,cache.workspace_bytes(),result.workspace_bytes);
    require(exception.empty(),"Native generalized family raised an exception");
    require_work(work);
    require(provider.unavailable==0,"Generalized provider had unavailable component queries");
    require(cache.progress().prepared==(rolling?1:8)&&cache.progress().reused==(rolling?7:0)&&
        cache.progress().unavailable==0&&!cache.progress().pending&&!cache.progress().stale,
        "Native cache did not preserve the exact first/rolling preparation contract");
    require(result.evaluated_cells<=trial.input.limits.maximum_cells,
        "Native family exceeded its unchanged public cell cap");
    return result;
}

void direct_queries(Case& trial,gen::Work& work,CoherentQuietCurveCache& cache) {
    const auto view=cache.diagnostic_view(0,trial.input.cell);
    require(view&&view->raw&&view->filtered,"Dense word0 native cache branches unavailable");
    require(view->reference_tick==trial.input.reference,"Fixed-reference direct query changed its input reference");
    const auto center=(view->word.first_symbol_offset+view->word.symbol_offsets.back()/2.)*trial.nominal_period;
    const auto low=center-.0625*trial.nominal_period,high=center+.0625*trial.nominal_period;
    for(const bool raw:{true,false}) {
        const auto phase=raw?"direct_word0_raw":"direct_word0_frozen_filter";
        gen::Input input{trial.input.history(),view->word,raw,raw?view->raw:view->filtered,view->reference_tick,
            low,high,trial.input.cell.period_low,trial.input.cell.period_high,
            .5*trial.input.cell.frequency_high,trial.input.cell.frequency_high,.8};
        encoding::Bytes bytes;
        encoding::append_tag(bytes,"fast-coherent-clock-generalized/direct-query/v1");
        encoding::append_tag(bytes,actual_input_hash(trial));
        encoding::append_u64(bytes,raw);
        for(const auto value:{low,high,input.period_low,input.period_high,
            input.frequency_low,input.frequency_high,input.threshold})encoding::append_double(bytes,value);
        const Counts before(work);
        const Timer timer;
        const auto proof=gen::bound(input,work);
        const auto [wall,cpu]=timer.elapsed();
        std::cout<<std::setprecision(std::numeric_limits<R>::max_digits10)
            <<"generalized_direct case="<<trial.label<<" phase="<<phase
            <<" query_sha256="<<encoding::sha256(bytes)<<" supported="<<proof.supported<<" strict="<<proof.strict
            <<" X_low="<<input.low<<" X_high="<<input.high<<" period_low="<<input.period_low<<" period_high="<<input.period_high
            <<" frequency_low="<<input.frequency_low<<" frequency_high="<<input.frequency_high<<" threshold="<<input.threshold
            <<" maximum_F_upper="<<proof.maximum_F_upper<<" q_upper="<<proof.q_upper<<" segments="<<proof.segments
            <<" reason="<<std::quoted(std::string(proof.reason))<<scope<<'\n';
        report_work(trial,phase,work,before,wall,cpu,cache.workspace_bytes(),0);
        require_work(work);
        require(proof.supported&&proof.strict,"Fixed generalized coefficient query was unsupported or nonstrict");
        // These are local-family falsifiers, not evidence that each path's
        // extension satisfies a full unit's secant constraint. No tolerance is
        // added: the returned proof already charges its native arithmetic.
        for(const bool changing:{false,true}) {
            const Timer path_timer;
            const auto point=gen::path(input,std::midpoint(input.low,input.high),changing);
            const auto [path_wall,path_cpu]=path_timer.elapsed();
            std::cout<<std::setprecision(std::numeric_limits<R>::max_digits10)
                <<"generalized_direct_path case="<<trial.label<<" phase="<<phase<<" changing_clock="<<changing
                <<" coherence="<<point.coherence<<" functional="<<point.functional
                <<" maximum_F_upper="<<proof.maximum_F_upper<<" knot_crossings="<<point.knot_crossings
                <<" wall_seconds="<<path_wall<<" process_cpu_seconds="<<path_cpu
                <<" local_family_falsifier=1 unit_secant_extension_qualified=0"<<scope<<'\n';
            require(std::isfinite(point.functional)&&point.functional<=proof.maximum_F_upper,
                "Actual cubic local path exceeded the generalized functional bound");
        }
    }
}

void absent_controls(Case trial,std::string_view original_hash) {
    gen::Work work;
    CoherentQuietCurveCache cache(trial.nominal_period);
    const auto first=family(trial,work,cache,"first",original_hash,false);
    require(first.fully_observed&&first.family_partition_complete&&first.presence==CoherentQuietPresence::absent,
        "First complete generalized family did not establish absence");
    direct_queries(trial,work,cache);
    const auto previous=trial.input.words;
    for(std::size_t w=0;w+1<previous.size();++w)trial.input.words[w]=previous[w+1];
    trial.input.words.back()=previous.back();trial.input.words.back().first_symbol_offset+=trial.stride;
    const auto rolling=family(trial,work,cache,"rolling",original_hash,true);
    require(rolling.fully_observed&&rolling.family_partition_complete&&rolling.presence==CoherentQuietPresence::absent,
        "Rolling complete generalized family did not establish absence");
}

struct Sample {std::uint64_t integer=0;double fraction=0;};
Sample coordinate(const Fixture& input,double time) {
    require(std::isfinite(time)&&std::abs(time)<0x1p51,"Positive cubic coordinate exceeds fixed native range");
    const auto floor=std::floor(time);
    const auto offset=static_cast<std::int64_t>(floor);
    require(offset>=0||std::uint64_t(-offset)<=input.reference,"Positive cubic coordinate precedes input");
    const auto integer=offset<0?input.reference-std::uint64_t(-offset):input.reference+std::uint64_t(offset);
    const auto retained=input.past_last>input.ring.size()?input.past_last-input.ring.size():0;
    require(integer>=retained+1&&integer<=input.past_last-3,"Positive cubic four-tick support unavailable");
    return {integer,time-floor};
}

void positive_control(Case trial,std::string_view original_hash) {
    trial.label="C_classic_off_center_positive_subset";
    constexpr std::size_t selected_word=3;
    const auto& word=trial.input.words[selected_word];
    const auto center=.37*trial.input.cell.center_high;
    const auto period=trial.nominal_period*(1+150.e-6);
    const auto frequency=.73*trial.input.cell.frequency_high;
    require(center>trial.input.cell.center_low&&center<trial.input.cell.center_high&&
        period>=trial.input.cell.period_low&&period<=trial.input.cell.period_high&&
        frequency>trial.input.cell.frequency_low&&frequency<trial.input.cell.frequency_high,
        "Predetermined positive point is outside the full actual clock/CFO envelope");
    std::array<Sample,coherent_quiet_word_symbols> points{};
    std::array<std::uint64_t,coherent_quiet_word_symbols> selected_ticks{};
    for(std::size_t k=0;k<word.count;++k) {
        points[k]=coordinate(trial.input,center+(word.first_symbol_offset+word.symbol_offsets[k])*period);
        selected_ticks[k]=points[k].integer+(points[k].fraction>.5);
    }
    // At spacing3.2 the old +/-neighbor impulse writes can overlap. Use one
    // central impulse per public sample, with its coefficient evaluated by
    // the actual native cubic. First prove every correction is independent.
    for(std::size_t k=0;k<word.count;++k)for(std::size_t other=0;other<word.count;++other)if(k!=other)
        require(selected_ticks[k]<points[other].integer-1||selected_ticks[k]>points[other].integer+2,
            "Positive subset central impulse overlaps another sample's cubic support");
    constexpr double amplitude=64.;
    std::array<C,4> impulse{};
    for(std::size_t k=0;k<word.count;++k) {
        impulse.fill({});
        impulse[1+selected_ticks[k]-points[k].integer]=1.;
        const auto coefficient=cubic_history_point(impulse,1,points[k].fraction);
        require(std::isfinite(coefficient.real())&&coefficient.real()>.5&&coefficient.imag()==0.,
            "Native cubic central correction coefficient is not safely positive");
        const auto present=cubic_history_point(trial.input.ring,points[k].integer,points[k].fraction);
        const auto target=amplitude*word.known[k]*std::polar(1.,frequency*period*word.symbol_offsets[k]);
        trial.input.ring[selected_ticks[k]%trial.input.ring.size()]+=(target-present)/coefficient.real();
    }
    const CoherentQuietCell point{center,center,period,period,frequency,frequency};
    print_input(trial,"positive_point",original_hash);
    const Timer timer;
    const auto observed=coherent_quiet_point_presence(trial.input.history(),trial.input.words,trial.input.reference,point);
    const auto [wall,cpu]=timer.elapsed();
    std::cout<<std::setprecision(17)<<"generalized_positive_point case="<<trial.label<<" selected_word="<<selected_word
        <<" amplitude="<<amplitude<<" center="<<center<<" period="<<period<<" frequency="<<frequency
        <<" presence="<<int(observed.presence)<<" selected_fragment_present="<<observed.positive_words[selected_word].present
        <<" maximum_sampled_mean="<<observed.maximum_sampled_mean<<" maximum_fragment_upper="<<observed.maximum_fragment_upper
        <<" fully_observed="<<observed.fully_observed<<" wall_seconds="<<wall<<" process_cpu_seconds="<<cpu
        <<" oracle=canonical_coherent_quiet_point_presence"<<scope<<'\n';
    require(observed.fully_observed&&observed.presence==CoherentQuietPresence::present&&
        observed.has_nonabsence_point&&observed.positive_words[selected_word].present,
        "Predetermined cubic positive subset did not produce actual strong native fragment evidence");
    gen::Work work;
    CoherentQuietCurveCache cache(trial.nominal_period);
    const auto result=family(trial,work,cache,"positive_full_family",original_hash,false);
    require(result.fully_observed&&result.family_partition_complete&&result.presence!=CoherentQuietPresence::absent,
        "Complete generalized family certified the true off-center positive subset absent");
}
}

int main(int argc,char** argv) try {
    std::string_view selected="all";
    if(argc==2) {
        selected=std::string_view(argv[1]);
        if(selected=="--case=B")selected="B";
        else if(selected=="--case=C")selected="C";
        else if(selected=="--case=positive")selected="positive";
        else throw std::runtime_error("Use --case=B, --case=C, --case=positive, or no argument for all");
    } else if(argc!=1)throw std::runtime_error("Use one predeclared component case at a time, or no argument for all");
    const auto original=make_fast_coherent_quiet_cost_fixture();
    const auto original_hash=fast_coherent_quiet_cost_hashes(original).input_sha256;
    std::cout<<scope<<' ';
    print_fast_coherent_quiet_cost_input(std::cout,original,"generalized_preserved_seed431_original");
    if(selected=="all"||selected=="B")absent_controls(capacity_case(original),original_hash);
    if(selected=="all"||selected=="C")absent_controls(classic_case(original),original_hash);
    if(selected=="all"||selected=="positive")positive_control(classic_case(original),original_hash);
    require(fast_coherent_quiet_cost_hashes(original).input_sha256==original_hash,"Original seed431 inputs changed");
    std::cout<<"generalized_component assertions="<<assertions<<" selected="<<selected
        <<" qualification=component_math_and_cost_only physical_sensitivity=unqualified receiver_service=unqualified"<<scope<<'\n';
    return 0;
} catch(const std::exception& error) {
    std::cerr<<"Generalized coherent clock component failed after "<<assertions<<" assertions: "<<error.what()<<scope<<'\n';
    return 1;
}
