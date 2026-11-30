// Pure finite-vector component checks. No transmitter, Receiver, channel trial,
// PCM communication, or service/capacity conclusion belongs to this executable.
// Fixed inventory: two rates, four CFOs, three canonical ramps, six starts per
// shape, two input vectors, and a four-lane repeat. Old std::polar scores are
// diagnostic comparisons, not the mathematical or bitwise acceptance oracle.
#include "datapump/fast/profile.hpp"
#include "fast/fsk_acquisition_prefix.hpp"
#include "fast/fsk_compatibility.hpp"
#include "fast/ssb_acquisition_workers.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <numbers>
#include <set>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

using namespace datapump;
using namespace datapump::fast;
using namespace datapump::fast::detail;
namespace {
using Real=long double;
std::size_t assertions=0;
void check(bool value,const char* message) {
    ++assertions;if(!value)throw std::runtime_error(message);
}
template<class Action> void rejects(Action action,const char* message) {
    bool rejected=false;try{action();}catch(const Error&){rejected=true;}
    check(rejected,message);
}
struct RoundingRestore {
    int mode=std::fegetround();
    ~RoundingRestore(){std::fesetround(mode);}
};
struct Fixture {
    static constexpr std::uint64_t input_first=(std::uint64_t{1}<<32)+123;
    Profile processing;
    FskCompatibility receipt;
    std::vector<std::unique_ptr<FskTimingBank>> banks;
    std::vector<FskAcquisitionWindow> queries;
    std::vector<std::pair<std::size_t,std::size_t>> duplicates;
    std::vector<std::pair<std::size_t,std::size_t>> bank_query_ranges;
    std::vector<float> noise,impulses;
    std::set<std::uint64_t> frequency_bits;
    std::set<std::pair<std::uint64_t,std::size_t>> raw_windows;
    std::size_t original_queries=0;

    explicit Fixture(std::uint32_t rate) {
        auto wire=capacity_profile(Channel::ssb);
        apply_fsk_mode(wire,"2-62.5spacing_31.25rate-FSK");
        ChannelAssumptions assumptions;
        assumptions.baseband_ppm=100;assumptions.shift_ppm=1;assumptions.shift_hz=30000000;
        assumptions.delay_ms=3;assumptions.doppler_hz=10;
        receipt=fsk_compatibility(wire,assumptions,FskReceiveGeometry{rate,true},.032/256);
        check(receipt.admitted,"Predeclared acquisition component geometry was not admitted");
        // Exercise an explicit three-bin projector. Runtime admission may
        // choose a single bin and is tested by the configuration contracts.
        receipt.bucket_half_width=1;
        receipt.bins_per_tone=3;
        receipt.projection_rank=6;
        processing=wire;processing.sample_rate=rate;
        const auto floor=static_cast<std::size_t>(4ULL*rate/125);
        const auto ceil=static_cast<std::size_t>((4ULL*rate+124)/125);
        noise.resize(ceil+513);impulses.assign(noise.size(),0.f);
        // Fixed dyadic float values avoid a standard-library random-distribution
        // dependency. This is a finite input vector, not an AWGN-model claim.
        std::uint32_t state=431;
        for(auto& sample:noise) {
            state^=state<<13;state^=state>>17;state^=state<<5;
            sample=static_cast<float>(static_cast<int>(state&65535U)-32768)/65536.f;
        }
        constexpr std::array<double,4> offsets{0.,.25,6.25,6.5};
        constexpr std::array flags{std::pair{false,false},std::pair{true,false},std::pair{false,true}};
        for(const auto offset:offsets)for(auto count=floor;count<=ceil;++count)for(const auto& [up,down]:flags) {
            banks.push_back(std::make_unique<FskTimingBank>(processing,receipt,count,up,down,offset));
            const auto* bank=banks.back().get();
            const auto begin=queries.size();
            const std::array<std::size_t,6> starts{0,1,255,256,257,noise.size()-count};
            for(const auto start:starts) {
                queries.push_back({input_first+start,bank});raw_windows.emplace(input_first+start,count);
                // Impulses straddle canonical ramp endpoints and both ends of
                // every requested window. Some contributions deliberately cancel.
                const auto ramp=static_cast<std::size_t>(std::ceil(rate*fsk::ramp_seconds));
                for(const auto edge:std::array<std::size_t,6>{0,1,ramp-1,ramp,count-ramp,count-1})
                    impulses[start+edge]+=((start+edge)%3==0?.75f:(start+edge)%3==1?-.5f:.125f);
            }
            bank_query_ranges.emplace_back(begin,queries.size()-1);
            for(std::size_t tone=0;tone<bank->tones();++tone)
                for(const auto frequency:bank->frequencies_hz(tone))
                    frequency_bits.insert(std::bit_cast<std::uint64_t>(frequency));
        }
        original_queries=queries.size();
        for(const auto original:std::array<std::size_t,3>{0,original_queries/2,original_queries-1}) {
            duplicates.emplace_back(original,queries.size());queries.push_back(queries[original]);
        }
    }
    std::span<const float> window(std::span<const float> input,std::size_t query) const {
        const auto& descriptor=queries[query];
        return input.subspan(static_cast<std::size_t>(descriptor.first_input_tick-input_first),descriptor.bank->sample_count());
    }
};

struct Oracle {double energy=0;Real allowance=0,max_phase=0;std::size_t nonzero=0;};
Oracle independent_sparse_basis(const FskTimingBank& bank,std::span<const float> input,std::size_t tone) {
    const auto frequencies=bank.frequencies_hz(tone),weights=bank.amplitude_weights();
    std::vector<Real> real(frequencies.size()),imaginary(frequencies.size());
    Real absolute=0,max_phase=0;std::size_t nonzero=0;
    for(std::size_t i=0;i<input.size();++i) {
        if(input[i]==0)continue;
        ++nonzero;const Real sample=Real(input[i])*weights[i];absolute+=std::abs(sample);
        for(std::size_t side=0;side<frequencies.size();++side) {
            const Real phase=2*std::numbers::pi_v<Real>*Real(frequencies[side])/bank.sample_rate()*
                (Real(i)-(bank.sample_count()-1)*.5L);
            max_phase=std::max(max_phase,std::abs(phase));
            real[side]+=sample*std::cos(phase);imaginary[side]+=sample*std::sin(phase);
        }
    }
    std::vector<double> cosine(real.size()),sine(real.size());Real q=0;
    for(std::size_t side=0;side<real.size();++side) {
        cosine[side]=static_cast<double>(real[side]);sine[side]=static_cast<double>(imaginary[side]);
        q+=std::abs(Real(cosine[side]))+std::abs(Real(sine[side]));
    }
    // This independent libm/long-double crosscheck has an explicitly labeled
    // engineering allowance, not a universal libm guarantee or a receiver
    // decision tolerance. It covers argument formation, sparse accumulation,
    // double conversion and score evaluation at this finite fixture's phases.
    // Production's certified recurrence enclosure is checked separately by its
    // numerical owner; this test never substitutes the old std::polar output.
    const Real ld_epsilon=std::numeric_limits<Real>::epsilon();
    const Real double_epsilon=std::numeric_limits<double>::epsilon();
    const Real coefficient_allowance=64*ld_epsilon*(1+max_phase);
    const Real accumulation=8*Real(nonzero+1)*ld_epsilon;
    const Real component=absolute*(coefficient_allowance+accumulation+2*double_epsilon)+
        std::numeric_limits<double>::denorm_min();
    const Real delta=2*frequencies.size()*component;
    const Real norm=bank.inverse_operator_norm_upper(tone);
    const auto energy=bank.score_correlations(tone,cosine,sine);
    const Real evaluation=64*Real(bank.rank())*bank.rank()*double_epsilon*norm*(q+delta)*(q+delta);
    const Real allowance=norm*(2*q*delta+delta*delta)+evaluation+
        2*double_epsilon*std::abs(Real(energy));
    return {energy,allowance,max_phase,nonzero};
}

struct Diagnostics {Real maximum_old_difference=0,maximum_old_excess=0,maximum_oracle_allowance=0,maximum_oracle_phase=0;std::size_t old_comparisons=0,old_outside=0,oracle_comparisons=0,maximum_oracle_nonzero=0;};
void check_result(const Fixture& fixture,std::span<const float> input,const FskAcquisitionPrefixResult& result,
                  const FskAcquisitionPrefixWorkspace& budget,Diagnostics& diagnostics) {
    const auto tones=fixture.processing.fsk_tones;
    check(result.complete,"Canonical acquisition prefix did not complete its fully observed finite batch");
    check(result.energies.size()==fixture.queries.size()*tones&&result.absolute_energy_errors.size()==result.energies.size()&&
          result.raw_energies.size()==fixture.queries.size()&&result.raw_energy_errors.size()==fixture.queries.size(),
          "Prefix output lost original query order, tone rows or error rows");
    check(result.workspace_bytes<=budget.peak_bytes,"Prefix measurement exceeded its authoritative workspace bound");
    check(result.work.query_count==fixture.queries.size()&&result.work.unique_queries==fixture.original_queries&&
          result.work.unique_raw_windows==fixture.raw_windows.size(),"Prefix query/raw-window dedup changed the request family");
    check(result.work.frequency_count==fixture.frequency_bits.size(),"Prefix merged unequal frequencies or omitted exact frequency reuse");
    check(result.work.endpoint_count<=2*fixture.raw_windows.size(),"Prefix retained full-sample history instead of sparse query endpoints");
    std::uint64_t expected_raw=0,naive_frequency=0;
    for(const auto& window:fixture.raw_windows)expected_raw+=window.second;
    for(std::size_t query=0;query<fixture.queries.size();++query) {
        const auto samples=fixture.window(input,query);const auto& bank=*fixture.queries[query].bank;
        double squared=0;for(const auto sample:samples)squared+=double(sample)*sample;
        const auto expected=squared/samples.size()*samples.size();
        check(result.raw_energies[query]==expected&&std::isfinite(result.raw_energy_errors[query])&&result.raw_energy_errors[query]>=0,
              "Raw energy did not preserve the original ascending-double window arithmetic");
        const auto old=bank.score(samples);
        check(old&&old->size()==tones,"Existing raw TimingBank scorer did not return every comparison tone");
        naive_frequency+=samples.size()*tones*bank.bins_per_tone();
        for(std::size_t tone=0;tone<tones;++tone) {
            const auto index=query*tones+tone;const auto value=result.energies[index],error=result.absolute_energy_errors[index];
            check(std::isfinite(value)&&value>=0&&std::isfinite(error)&&error>=0&&std::isfinite((*old)[tone]),
                  "Prefix or old comparison score/error is nonfinite or negative");
            const Real difference=std::abs(Real(value)-(*old)[tone]);
            diagnostics.maximum_old_difference=std::max(diagnostics.maximum_old_difference,difference);
            diagnostics.maximum_old_excess=std::max(diagnostics.maximum_old_excess,difference-error);
            ++diagnostics.old_comparisons;diagnostics.old_outside+=difference>error;
        }
    }
    check(result.raw_sample_products==expected_raw,"Raw input integration was repeated across CFO or ramp variants");
    check(result.frequency_sample_products<naive_frequency,"Frequency prefix did not reuse overlapping query integrations");
    for(const auto& [original,duplicate]:fixture.duplicates) {
        check(result.raw_energies[original]==result.raw_energies[duplicate]&&
              result.raw_energy_errors[original]==result.raw_energy_errors[duplicate],"Duplicate query raw rows changed");
        for(std::size_t tone=0;tone<tones;++tone)
            check(result.energies[original*tones+tone]==result.energies[duplicate*tones+tone]&&
                  result.absolute_energy_errors[original*tones+tone]==result.absolute_energy_errors[duplicate*tones+tone],
                  "Exact duplicate query did not preserve every tone/error row");
    }
}
void finite_matrix(std::uint32_t rate) {
    Fixture fixture(rate);FskAcquisitionPrefix plan(fixture.queries);
    const auto serial_budget=plan.workspace_bound(1),parallel_budget=plan.workspace_bound(4);
    check(serial_budget.qualified&&parallel_budget.qualified&&serial_budget.active_lanes==1&&parallel_budget.active_lanes<=4,
          "Prefix workspace did not admit its bounded serial/parallel work");
    check(plan.first_input_tick()==Fixture::input_first&&plan.past_last_input_tick()==Fixture::input_first+fixture.noise.size(),
          "Prefix common support lost an absolute endpoint");
    check(FskAcquisitionPrefix::metadata_bound(fixture.queries.size(),fixture.processing.fsk_tones,fixture.receipt.bins_per_tone)>0,
          "Prefix metadata bound is empty");
    // Exact .25-Hz families stay distinct. A +6.25-Hz CFO overlaps existing
    // neighboring bucket columns, producing real reuse across CFO banks.
    const auto tones=static_cast<std::size_t>(fixture.processing.fsk_tones);
    check(fixture.receipt.bins_per_tone>=3&&fixture.frequency_bits.size()==2*tones*(fixture.receipt.bins_per_tone+1)&&
          fixture.frequency_bits.size()<4*tones*fixture.receipt.bins_per_tone,
          "Predeclared shared-frequency fixture no longer exercises exact CFO overlap");
    Diagnostics diagnostics;
    const auto noise=plan.measure(fixture.noise,Fixture::input_first);
    check_result(fixture,fixture.noise,noise,serial_budget,diagnostics);
    const auto impulses=plan.measure(fixture.impulses,Fixture::input_first);
    check_result(fixture,fixture.impulses,impulses,serial_budget,diagnostics);
    for(const auto& [first,last]:fixture.bank_query_ranges)for(const auto query:{first,last})
        for(const auto tone:{std::size_t{0},tones-1}) {
            const auto oracle=independent_sparse_basis(*fixture.queries[query].bank,fixture.window(fixture.impulses,query),tone);
            const auto index=query*tones+tone;
            check(std::abs(Real(impulses.energies[index])-oracle.energy)<=Real(impulses.absolute_energy_errors[index])+oracle.allowance,
                  "Independent sparse mathematical basis escaped the prefix enclosure plus stated oracle allowance");
            diagnostics.maximum_oracle_allowance=std::max(diagnostics.maximum_oracle_allowance,oracle.allowance);
            diagnostics.maximum_oracle_phase=std::max(diagnostics.maximum_oracle_phase,oracle.max_phase);
            diagnostics.maximum_oracle_nonzero=std::max(diagnostics.maximum_oracle_nonzero,oracle.nonzero);
            ++diagnostics.oracle_comparisons;
        }
    SsbWorkPool pool(4);
    const auto parallel=plan.measure(fixture.noise,Fixture::input_first,{},&pool);
    check(parallel.complete&&parallel.workspace_bytes<=parallel_budget.peak_bytes,"Parallel prefix failed its admitted workspace");
    check(parallel.energies==noise.energies&&parallel.absolute_energy_errors==noise.absolute_energy_errors&&
          parallel.raw_energies==noise.raw_energies&&parallel.raw_energy_errors==noise.raw_energy_errors,
          "Independent frequency-job scheduling changed deterministic prefix results");
    check(pool.started_helpers()<=3,"Prefix exceeded its borrowed four-lane worker budget");
    pool.close();check(pool.started_helpers()==0,"Prefix left worker callbacks/stacks alive after close");
    std::vector<float> zero(fixture.noise.size());
    const auto observed_zero=plan.measure(zero,Fixture::input_first);
    check(observed_zero.complete&&std::ranges::all_of(observed_zero.energies,[](double x){return x==0;})&&
          std::ranges::all_of(observed_zero.raw_energies,[](double x){return x==0;}),
          "Reused metadata retained stale input or changed fully observed exact zero");
    std::cout<<std::setprecision(17)<<"prefix_component Fs="<<rate<<" queries="<<fixture.queries.size()
             <<" unique_queries="<<noise.work.unique_queries<<" frequencies="<<noise.work.frequency_count
             <<" endpoints="<<noise.work.endpoint_count<<" frequency_products="<<noise.frequency_sample_products
             <<" edge_products="<<noise.edge_sample_products<<" raw_products="<<noise.raw_sample_products
             <<" workspace="<<noise.workspace_bytes<<" parallel_bound="<<parallel_budget.peak_bytes
             <<" old_comparisons="<<diagnostics.old_comparisons<<" old_max_difference="<<diagnostics.maximum_old_difference
             <<" old_outside_reported_enclosure="<<diagnostics.old_outside<<" old_max_excess="<<diagnostics.maximum_old_excess
             <<" oracle_comparisons="<<diagnostics.oracle_comparisons<<" oracle_max_engineering_allowance="<<diagnostics.maximum_oracle_allowance
             <<" oracle_max_phase="<<diagnostics.maximum_oracle_phase<<" oracle_max_nonzero="<<diagnostics.maximum_oracle_nonzero
             <<" oracle_scope=finite_libm_crosscheck_not_universal_accuracy_or_old_argmax_parity\n";
}
void invalid_and_cancelled() {
    Fixture fixture(48000);FskAcquisitionPrefix plan(fixture.queries);
    const auto incomplete=[](const FskAcquisitionPrefixResult& result) {
        check(!result.complete&&!result.reason.empty(),"Unsupported/missing/cancelled input exported a complete batch");
    };
    std::stop_source stop;stop.request_stop();incomplete(plan.measure(fixture.noise,Fixture::input_first,stop.get_token()));
    incomplete(plan.measure(std::span<const float>(fixture.noise).first(fixture.noise.size()-1),Fixture::input_first));
    incomplete(plan.measure(std::span<const float>(fixture.noise).subspan(1),Fixture::input_first+1));
    auto invalid=fixture.noise;invalid[0]=std::numeric_limits<float>::quiet_NaN();incomplete(plan.measure(invalid,Fixture::input_first));
    invalid[0]=std::numeric_limits<float>::infinity();incomplete(plan.measure(invalid,Fixture::input_first));
    {
        RoundingRestore restore;check(std::fesetround(FE_UPWARD)==0,"Platform could not set the declared fenv rejection control");
        incomplete(plan.measure(fixture.noise,Fixture::input_first));
    }
    check(!plan.workspace_bound(0).qualified,"Zero-lane workspace was admitted");
    rejects([]{(void)FskAcquisitionPrefix::metadata_bound(0,2,3);},"Empty metadata family was admitted");
    rejects([]{(void)FskAcquisitionPrefix::metadata_bound(std::numeric_limits<std::size_t>::max(),2,3);},
            "Metadata size overflow was admitted");
    rejects([]{FskAcquisitionPrefix empty(std::span<const FskAcquisitionWindow>{});},"Empty query list was admitted");
    const std::array null{FskAcquisitionWindow{0,nullptr}};
    rejects([&]{FskAcquisitionPrefix bad(null);},"Null timing bank was admitted");
    const std::array overflow{FskAcquisitionWindow{std::numeric_limits<std::uint64_t>::max(),fixture.banks.front().get()}};
    rejects([&]{FskAcquisitionPrefix bad(overflow);},"Input-tick endpoint overflow was admitted");
    Fixture other(44101);
    const std::array mixed{fixture.queries.front(),FskAcquisitionWindow{Fixture::input_first,other.banks.front().get()}};
    rejects([&]{FskAcquisitionPrefix bad(mixed);},"Mixed processing rates were admitted in one prefix batch");
    // A bounded metadata-only discriminator prevents a tolerance-based merge
    // from passing the much more widely separated .25-Hz positive controls.
    const auto count=fixture.banks.front()->sample_count();
    FskTimingBank nearby_a(fixture.processing,fixture.receipt,count,false,false,.25);
    FskTimingBank nearby_b(fixture.processing,fixture.receipt,count,false,false,.25+1.e-8);
    const std::array near_queries{FskAcquisitionWindow{Fixture::input_first,&nearby_a},
                                  FskAcquisitionWindow{Fixture::input_first,&nearby_b}};
    FskAcquisitionPrefix near_plan(near_queries);
    const auto near_budget=near_plan.workspace_bound(1);
    check(near_budget.qualified&&near_budget.frequency_count==2*fixture.processing.fsk_tones*fixture.receipt.bins_per_tone,
          "Prefix merged near-but-unequal canonical absolute frequencies");
    // There is no byte-budget parameter in this component API. These checks
    // cover authoritative bounds/overflow; allocator-exhaustion injection and
    // caller admission are not claimed by this fixture.
    std::cout<<"prefix_rejections scope=metadata_support_nonfinite_precancel_fenv_workspace_bounds\n";
}
}
int main() {
    try {
        check(std::fegetround()==FE_TONEAREST,"Prefix contract requires ordinary round-to-nearest startup");
        finite_matrix(48000);finite_matrix(44101);invalid_and_cancelled();
        std::cout<<"PASS acquisition_prefix_component assertions="<<assertions<<'\n';return 0;
    } catch(const std::exception& error) {
        std::cerr<<"FAIL after "<<assertions<<" assertions: "<<error.what()<<'\n';return 1;
    }
}
