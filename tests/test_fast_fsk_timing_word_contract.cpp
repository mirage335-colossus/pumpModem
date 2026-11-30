// Pure finite-vector/projector algebra. No Transmitter, Receiver, channel,
// audio device, PCM file or communications trial is used by this appraisal.
#include "fast/fsk_timing_word.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/ssb_acquisition_workers.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <span>
#include <stdexcept>
#include <vector>

namespace {
using namespace datapump;
using namespace datapump::fast;
using namespace datapump::fast::detail;
using R=long double;
// Explicit component geometry, independent of the operating policy's ordered
// timing-reserve selection. This appraisal does not qualify that default.
constexpr double reference_timing_base=.032/256;
std::size_t assertions=0,point_comparisons=0,continuous_comparisons=0,gram_solves=0;
void check(bool value,const char* why) {++assertions;if(!value)throw std::runtime_error(why);}
struct Fixture {
    Profile profile;
    FskCompatibility receipt;
    std::array<FskTimingKnownSymbol,2> symbols{};
    std::vector<float> input;
    std::uint64_t first_input=0;
    std::int64_t first_origin=0,last_origin=0;
    std::optional<std::uint64_t> common_past;
    double cfo=.75;
};
Fixture fixture(unsigned row) {
    Fixture f;f.profile=profile(Channel::wire);
    apply_fsk_mode(f.profile,"2-62.5spacing_31.25rate-FSK");
    f.profile.sample_rate=row?48001:48000;
    ChannelAssumptions assumptions;assumptions.shift_hz=1000000;assumptions.shift_ppm=1;
    if(row==2) {assumptions.delay_ms=3;assumptions.doppler_hz=10;}
    f.receipt=fsk_compatibility(f.profile,assumptions,reference_timing_base);
    check(f.receipt.admitted,"Pure timing-word fixture failed shared profile admission");
    if(row==2) {
        // The numerical component also tests an explicit three-bin projector,
        // independent of the width selected for the operating waveform.
        f.receipt.bucket_half_width=1;
        f.receipt.bins_per_tone=3;
        f.receipt.projection_rank=6;
    }
    check(row==2?f.receipt.projection_rank>2:f.receipt.projection_rank==2,
        "Pure timing-word fixture selected the wrong numerical rank stratum");
    const auto low=static_cast<std::size_t>(4ULL*f.profile.sample_rate/125);
    const auto high=static_cast<std::size_t>((4ULL*f.profile.sample_rate+124)/125);
    const auto first_count=row==2?high:low,second_count=row==2?low:high;
    f.symbols={FskTimingKnownSymbol{0,first_count,0,true,false},
        FskTimingKnownSymbol{first_count,second_count,1,false,true}};
    // Large absolute ticks must never become oscillator phase arguments.
    f.first_input=row==1?(1ULL<<45):0;
    f.first_origin=static_cast<std::int64_t>(f.first_input+31);f.last_origin=f.first_origin+2;
    f.input.resize(first_count+second_count+40);
    std::uint64_t state=0x8465d70135e12c4bULL+row;
    for(std::size_t i=0;i<f.input.size();++i) {
        state^=state<<13;state^=state>>7;state^=state<<17;
        // Signed cancelling finite data, not a modem or simulated channel.
        const auto detail=static_cast<double>((state>>48)&65535)-32768.;
        f.input[i]=static_cast<float>((i&1?-.125:.125)+std::ldexp(detail,-23));
    }
    if(row!=1)f.common_past=f.first_input+33+first_count+second_count-24;
    return f;
}

// Independent dense finite Gram projection with long-double Cholesky. The
// fractional control uses arbitrary edge-row weights: the certified upper
// permits free edge coordinates, a stronger family than the canonical ramp.
R dense_score(const Fixture& f,const FskTimingWordResult& measured,R local_origin,bool canonical_edges) {
    const auto bins=f.receipt.bins_per_tone,rank=2*bins;
    const auto common_first=static_cast<std::size_t>(measured.common_first_input_tick-f.first_input);
    const auto common_past=static_cast<std::size_t>(measured.common_past_input_tick-f.first_input);
    const R ramp=f.profile.sample_rate*fsk::ramp_seconds;
    R score=0;
    for(const auto& symbol:f.symbols) {
        std::vector<R> gram(rank*rank),dot(rank),factor(rank*rank),solution(rank);
        const R begin=local_origin+symbol.nominal_tick;
        for(auto n=common_first;n<common_past;++n) {
            const R offset=R(n)-begin;
            if(offset<0||offset>=symbol.sample_count)continue;
            std::array<R,18> basis{};
            for(unsigned side=0;side<bins;++side) {
                const R frequency=f.profile.carrier_hz+f.cfo+
                    (R(symbol.tone)-(f.profile.fsk_tones-1)*.5L)*f.profile.fsk_spacing_hz+
                    (R(side)-(bins-1)*.5L)*6.25L;
                const auto phase=2*std::numbers::pi_v<R>*frequency/f.profile.sample_rate*
                    (offset-(symbol.sample_count-1)*.5L);
                R weight=1;
                if(canonical_edges) {
                    const fsk::Schedule::Position position{fsk::Schedule::Kind::sync,0,0,symbol.ramp_up,symbol.ramp_down};
                    if(offset!=std::floor(offset))throw std::runtime_error("Canonical point oracle accidentally used fractional ramp samples");
                    weight=fsk::amplitude_envelope(position,static_cast<std::uint64_t>(offset),symbol.sample_count,f.profile.sample_rate);
                } else if((symbol.ramp_up&&offset<ramp)||(symbol.ramp_down&&symbol.sample_count-offset<ramp)) {
                    // Different side frequencies may even have different edge
                    // weights; all such rows belong to the free-edge superset.
                    weight=.2L+R((n+3*side)%11)/10;
                }
                basis[side]=weight*std::cos(phase);basis[bins+side]=weight*std::sin(phase);
            }
            for(unsigned i=0;i<rank;++i) {
                dot[i]+=R(f.input[n])*basis[i];
                for(unsigned j=0;j<=i;++j)gram[i*rank+j]+=basis[i]*basis[j];
            }
        }
        for(unsigned i=0;i<rank;++i)for(unsigned j=0;j<=i;++j) {
            auto value=gram[i*rank+j];
            for(unsigned k=0;k<j;++k)value-=factor[i*rank+k]*factor[j*rank+k];
            if(i==j) {
                check(std::isfinite(value)&&value>1.e-12L,"Independent dense continuous projector lost rank");
                factor[i*rank+j]=std::sqrt(value);
            } else factor[i*rank+j]=value/factor[j*rank+j];
        }
        for(unsigned i=0;i<rank;++i) {
            auto value=dot[i];for(unsigned j=0;j<i;++j)value-=factor[i*rank+j]*solution[j];
            solution[i]=value/factor[i*rank+i];score+=solution[i]*solution[i];
        }
        ++gram_solves;
    }
    return score;
}

void weight_owner_controls(const Fixture& f) {
    const auto count=f.symbols[0].sample_count;
    auto owner=std::make_unique<FskTimingProjector>(f.profile,f.receipt,count,true,true,0,0,count,f.cfo);
    const auto identity=owner->shared_weights_identity();
    const std::size_t first=7,past=count-11;
    FskTimingProjector shared(f.profile,f.receipt,count,true,true,1,first,past,f.cfo,owner.get());
    check(shared.shared_weights_identity()==identity,"Clipped projector did not explicitly retain its owner's immutable weights");
    bool rejected=false;
    try {FskTimingProjector invalid(f.profile,f.receipt,count,false,true,1,first,past,f.cfo,owner.get());}
    catch(const Error&) {rejected=true;}
    check(rejected,"Clipped projector accepted an owner with a different ramp shape");
    const auto input=std::span(f.input).first(past-first);
    const auto initial_score=shared.score(input);
    owner.reset();
    // No other projector owns this both-ramped shape during this score.
    const auto retained_score=shared.score(input);
    FskTimingProjector independent(f.profile,f.receipt,count,true,true,1,first,past,f.cfo);
    const auto ordinary_score=independent.score(input);
    check(initial_score&&ordinary_score&&retained_score&&*initial_score==*retained_score&&*ordinary_score==*retained_score,
        "Explicitly shared projector changed its score or lost weights after owner destruction");
}

void check_case(unsigned row,SsbWorkPool& pool) {
    auto f=fixture(row);
    FskTimingWord word(f.profile,f.receipt,f.symbols,f.cfo);
    const auto measured=word.measure(f.input,f.first_input,f.first_origin,f.last_origin,0,f.common_past);
    check(measured.qualified,measured.reason.c_str());
    check(measured.cells.size()==3&&measured.point_scores.size()==3&&measured.known_symbol_count==2,
        "Timing word omitted a public origin or known symbol");
    check(measured.rank==2*f.receipt.projection_rank,"Timing word changed its common projector rank");
    const auto common_samples=static_cast<std::size_t>(measured.common_past_input_tick-measured.common_first_input_tick);
    const auto budget=FskTimingWord::workspace_bound(f.profile,f.receipt,2,3,common_samples,1);
    check(budget.qualified&&word.workspace_bytes()<=budget.retained_bytes&&measured.workspace_bytes<=budget.peak_bytes,
        "Timing-word actual allocation leases exceeded preflight bounds");
    R energy=0;for(auto i=measured.common_first_input_tick-f.first_input;i<measured.common_past_input_tick-f.first_input;++i)
        energy+=R(f.input[i])*f.input[i];
    const auto oracle_slack=2.e-10L*(1+energy);
    for(std::size_t i=0;i<3;++i) {
        const auto origin=f.first_origin+static_cast<std::int64_t>(i);
        const auto local_origin=R(origin-static_cast<std::int64_t>(f.first_input));
        R canonical=0,canonical_error=0;
        for(const auto& symbol:f.symbols) {
            const auto first=static_cast<std::size_t>(origin-static_cast<std::int64_t>(f.first_input))+symbol.nominal_tick;
            const auto past=static_cast<std::size_t>(std::min<std::uint64_t>(first+symbol.sample_count,
                measured.common_past_input_tick-f.first_input));
            FskTimingProjector projector(f.profile,f.receipt,symbol.sample_count,symbol.ramp_up,symbol.ramp_down,
                symbol.tone,0,past-first,f.cfo);
            const auto window=std::span(f.input).subspan(first,past-first);
            const auto point=projector.score(window);check(point.has_value(),"Canonical raw point scorer was cancelled");
            canonical+=*point;R norm=0;for(const auto value:window)norm+=R(value)*value;
            canonical_error+=projector.projector_error_upper()*norm;
        }
        const auto independent=dense_score(f,measured,local_origin,true);
        const auto& cell=measured.cells[i];
        check(cell.lo==R(origin)-(i?.5L:0.L)&&cell.hi==R(origin)+(i+1<3?.5L:0.L),
            "Timing cell endpoints changed inclusive origin coverage");
        check(cell.score_lower<=canonical+canonical_error&&cell.score_lower<=independent+oracle_slack,
            "Timing point lower escaped a canonical or independent projector");
        check(canonical<=cell.score_upper+canonical_error&&independent<=cell.score_upper+oracle_slack,
            "Timing cell upper missed its representative point");
        const auto point_radius=std::max(R(0),R(measured.point_scores[i])-cell.score_lower);
        check(std::abs(R(measured.point_scores[i])-canonical)<=point_radius+canonical_error+oracle_slack,
            "Prefix point score did not match direct canonical correlations within its checked radius");
        ++point_comparisons;
        const std::array<R,3> deltas=i==0?std::array<R,3>{0,.25L,.49L}:
            i==2?std::array<R,3>{-.49L,-.25L,0}:std::array<R,3>{-.49L,0,.49L};
        for(const auto delta:deltas) {
            const auto continuous=dense_score(f,measured,local_origin+delta,false);
            check(continuous<=cell.score_upper+oracle_slack,
                "Continuous fixed-CFO dense projector escaped the free-edge/common-interior upper");
            ++continuous_comparisons;
        }
    }
    if(row==0) {
        weight_owner_controls(f);
        // Repeat with the same immutable word and borrowed numerical pool.
        const auto parallel=word.measure(f.input,f.first_input,f.first_origin,f.last_origin,0,f.common_past,{},&pool);
        check(parallel.qualified,parallel.reason.c_str());
        check(parallel.point_scores==measured.point_scores&&parallel.cells.size()==measured.cells.size(),
            "Borrowed numerical pool changed timing point results");
        for(std::size_t i=0;i<measured.cells.size();++i)
            check(parallel.cells[i].lo==measured.cells[i].lo&&parallel.cells[i].hi==measured.cells[i].hi&&
                parallel.cells[i].score_lower==measured.cells[i].score_lower&&parallel.cells[i].score_upper==measured.cells[i].score_upper,
                "Borrowed numerical pool changed timing cell enclosure");
        const auto parallel_budget=FskTimingWord::workspace_bound(f.profile,f.receipt,2,3,common_samples,pool.worker_budget());
        check(parallel_budget.qualified&&parallel.workspace_bytes<=parallel_budget.peak_bytes,
            "Borrowed timing-pool workspace exceeded authoritative preflight");
    }
    std::cout<<"timing_word_math row="<<row<<" sample_rate="<<f.profile.sample_rate<<" rank="<<measured.rank
        <<" first_count="<<f.symbols[0].sample_count<<" second_count="<<f.symbols[1].sample_count
        <<" fixed_cfo_hz="<<f.cfo<<" reference_timing_base_seconds="<<reference_timing_base
        <<" origin_count="<<measured.cells.size()
        <<" common_samples="<<common_samples<<" workspace_bytes="<<measured.workspace_bytes
        <<" preallocation_bound="<<budget.peak_bytes<<'\n';
}
void controls() {
    auto f=fixture(0);FskTimingWord word(f.profile,f.receipt,f.symbols,f.cfo);
    std::fill(f.input.begin(),f.input.end(),0.F);
    const auto zero=word.measure(f.input,f.first_input,f.first_origin,f.last_origin,0,f.common_past);
    check(zero.qualified,zero.reason.c_str());
    for(std::size_t i=0;i<zero.cells.size();++i)
        check(zero.cells[i].score_lower==0&&zero.cells[i].score_upper==0&&zero.point_scores[i]==0,
            "Exact zero vector gained projection energy");
    std::stop_source stop;stop.request_stop();
    check(!word.measure(f.input,f.first_input,f.first_origin,f.last_origin,0,f.common_past,stop.get_token()).qualified,
        "Timing-word scorer ignored cancellation");
    const auto insufficient=std::uint64_t(f.last_origin)+f.symbols[1].nominal_tick+1;
    const auto clipped=word.measure(f.input,f.first_input,f.first_origin,f.last_origin,0,insufficient);
    check(!clipped.qualified&&clipped.cells.empty(),"Rank-deficient last clip silently dropped a candidate");
    check(!word.measure(std::span(f.input).first(1),f.first_input,f.first_origin,f.last_origin,0,f.common_past).qualified,
        "Timing word fabricated unavailable common-vector samples");
    f.input[32]=std::numeric_limits<float>::quiet_NaN();
    check(!word.measure(f.input,f.first_input,f.first_origin,f.last_origin,0,f.common_past).qualified,
        "Timing word accepted a nonfinite common-vector input");
    check(!FskTimingWord::workspace_bound(f.profile,f.receipt,2,2*f.receipt.full_count+2,100,2).qualified,
        "Timing workspace admission accepted more than two public symbols of origin uncertainty");
    auto invalid=f.receipt;invalid.bins_per_tone=std::numeric_limits<unsigned>::max();
    bool rejected=false;
    try {FskTimingWord invalid_word(f.profile,invalid,f.symbols,f.cfo);}
    catch(const Error&) {rejected=true;}
    check(rejected,"Malformed receipt rank reached timing-word allocation instead of early validation");
    auto operating_profile=profile(Channel::acoustic_short);
    apply_fsk_mode(operating_profile,"2-62.5spacing_31.25rate-FSK");
    const auto operating_receipt=fsk_compatibility(operating_profile,ChannelAssumptions{});
    check(operating_receipt.admitted,"Clean wide-FSK ownership preflight was not admitted");
    const auto full_count=static_cast<std::size_t>((4ULL*operating_profile.sample_rate+124)/125);
    const auto origins=2*operating_receipt.full_count+1,common_samples=18*full_count+4;
    const auto budget=FskTimingWord::workspace_bound(operating_profile,operating_receipt,16,origins,common_samples,24);
    const auto old_repeated_weight_charge=2*(2*origins+4*16)*
        FskTimingProjector::shared_weights_upper_bound(operating_profile.sample_rate,full_count);
    check(budget.qualified&&budget.common_bytes<old_repeated_weight_charge,
        "Timing-word common workspace still scales full-weight storage by every clipped origin");
    std::cout<<"timing_word_ownership_preflight known_symbols=16 origin_count="<<origins
        <<" common_samples="<<common_samples<<" requested_lanes=24 active_lanes="<<budget.active_lanes
        <<" retained_bytes="<<budget.retained_bytes<<" common_bytes="<<budget.common_bytes
        <<" per_lane_bytes="<<budget.per_lane_bytes<<" peak_bytes="<<budget.peak_bytes
        <<" old_repeated_weight_charge="<<old_repeated_weight_charge<<'\n';
}
void positive_controls() {
    {
        auto f=fixture(0);
        std::fill(f.input.begin(),f.input.end(),0.F);
        const auto origin=f.first_origin+1;
        const auto local_origin=static_cast<std::size_t>(origin-static_cast<std::int64_t>(f.first_input));
        // A finite linear combination of the independent projector's columns.
        // This uses no transmitter, framing or communications waveform path.
        for(const auto& symbol:f.symbols) {
            const R frequency=f.profile.carrier_hz+f.cfo+
                (R(symbol.tone)-(f.profile.fsk_tones-1)*.5L)*f.profile.fsk_spacing_hz;
            const fsk::Schedule::Position position{fsk::Schedule::Kind::sync,0,0,symbol.ramp_up,symbol.ramp_down};
            for(std::size_t offset=0;offset<symbol.sample_count;++offset) {
                const auto phase=2*std::numbers::pi_v<R>*frequency/f.profile.sample_rate*
                    (R(offset)-(symbol.sample_count-1)*.5L);
                const R weight=fsk::amplitude_envelope(position,offset,symbol.sample_count,f.profile.sample_rate);
                f.input[local_origin+symbol.nominal_tick+offset]=
                    static_cast<float>(weight*(.3L*std::cos(phase)+.11L*std::sin(phase)));
            }
        }
        FskTimingWord word(f.profile,f.receipt,f.symbols,f.cfo);
        const auto measured=word.measure(f.input,f.first_input,f.first_origin,f.last_origin,0,f.common_past);
        check(measured.qualified,measured.reason.c_str());
        R energy=0;
        for(auto n=measured.common_first_input_tick-f.first_input;n<measured.common_past_input_tick-f.first_input;++n)
            energy+=R(f.input[n])*f.input[n];
        const auto oracle_slack=2.e-10L*(1+energy);
        const auto independent=dense_score(f,measured,R(local_origin),true);
        const auto& cell=measured.cells[1];
        check(energy>1&&cell.score_lower>.5L*energy,
            "In-subspace timing point lower was vacuous instead of materially positive");
        check(std::abs(independent-energy)<=oracle_slack,
            "Independent Gram oracle did not recover the finite in-subspace vector energy");
        const auto point_radius=std::max(R(0),R(measured.point_scores[1])-cell.score_lower);
        check(std::abs(R(measured.point_scores[1])-independent)<=point_radius+oracle_slack&&
            cell.score_lower<=independent+oracle_slack&&independent<=cell.score_upper+oracle_slack,
            "Positive timing point disagreed with the independent Gram projection");
        ++point_comparisons;
        std::cout<<"timing_word_positive control=in_subspace observed_energy="<<energy
            <<" point_lower="<<cell.score_lower<<" dense_point="<<independent<<'\n';
    }
    {
        auto f=fixture(1);
        std::fill(f.input.begin(),f.input.end(),0.F);
        const auto origin=f.first_origin+1;
        const auto local_origin=static_cast<std::size_t>(origin-static_cast<std::int64_t>(f.first_input));
        const auto& last=f.symbols.back();
        const auto spike=local_origin+last.nominal_tick+last.sample_count;
        // This row is outside the middle integer origin's support, but enters
        // the last symbol at origin+.49. The cell must include its free edge.
        f.input.at(spike)=1.F;
        FskTimingWord word(f.profile,f.receipt,f.symbols,f.cfo);
        const auto measured=word.measure(f.input,f.first_input,f.first_origin,f.last_origin,0,f.common_past);
        check(measured.qualified,measured.reason.c_str());
        check(f.first_input+spike>=measured.common_first_input_tick&&
            f.first_input+spike<measured.common_past_input_tick,
            "Right-boundary spike was not in the same common observation vector");
        constexpr R oracle_slack=4.e-10L; // 2e-10*(1+unit-spike energy).
        const auto continuous=dense_score(f,measured,R(local_origin)+.49L,false);
        check(continuous>oracle_slack,
            "Right-boundary continuous projection was vacuous instead of exercising the extra sample");
        check(continuous<=measured.cells[1].score_upper+oracle_slack,
            "Continuous timing upper omitted the last symbol's extra right-edge sample");
        ++continuous_comparisons;
        std::cout<<"timing_word_positive control=extra_right_edge delta=.49 dense_continuous="<<continuous
            <<" cell_upper="<<measured.cells[1].score_upper<<'\n';
    }
}
}
int main() try {
    const auto started=std::chrono::steady_clock::now();
    SsbWorkPool pool(2); // One caller-owned pool reused for the single parity check.
    for(unsigned row=0;row<3;++row)check_case(row,pool);
    controls();
    positive_controls();
    check(point_comparisons==10&&continuous_comparisons==28&&gram_solves==76,
        "Pure timing-word bounded comparison inventory changed");
    std::cout<<std::setprecision(12)<<"Pure FSK timing-word algebra passed assertions="<<assertions
        <<" point_comparisons="<<point_comparisons<<" continuous_comparisons="<<continuous_comparisons
        <<" dense_gram_solves="<<gram_solves
        <<" fixed_cfo_only=1 physical_model_coverage=external communication_trials=0"
        <<" elapsed_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<<'\n';
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
