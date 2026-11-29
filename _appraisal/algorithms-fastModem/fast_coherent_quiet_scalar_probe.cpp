// Theoretical/native-kernel discriminator, not an operating modem or a
// receiver-capacity qualification. The shared fixture preserves the original
// failed seed431 component inputs and public family without raising its cap.
#include "fast_coherent_quiet_cost_fixture.hpp"
#include "fast/coherent_quiet_polynomial.hpp"
#include "fast/coherent_quiet_curve.hpp"
#include "fast/filter_history.hpp"
#include "datapump/fast/channel_assumptions.hpp"
#include "datapump/fast/profile.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <ctime>
#include <iostream>
#include <limits>
#include <memory>
#include <numeric>
#include <string_view>
#include <vector>

namespace {
using namespace datapump::fast;
using namespace datapump::fast::detail;
using namespace datapump::fast::appraisal;
using C=std::complex<long double>;
using R=long double;
constexpr R roundoff=1024*std::numeric_limits<double>::epsilon();
std::size_t assertions=0,point_checks=0,perturbed_point_checks=0;
void require(bool value,const char* message) {++assertions;if(!value)throw std::runtime_error(message);}
R abs1(C value) {return std::abs(value.real())+std::abs(value.imag());}
C wide(std::complex<double> value) {return {value.real(),value.imag()};}
struct Sample {std::uint64_t integer;double fraction;};
Sample coordinate(const FastCoherentQuietCostFixture& f,R time) {
    const auto integral=std::floor(time);
    if(!std::isfinite(time)||std::abs(integral)>=0x1p51L)throw std::runtime_error("scalar relative coordinate exceeded");
    const auto offset=static_cast<std::int64_t>(integral);
    if(offset<0&&std::uint64_t(-offset)>f.reference)throw std::runtime_error("scalar coordinate precedes input");
    const auto integer=offset<0?f.reference-std::uint64_t(-offset):f.reference+std::uint64_t(offset);
    const auto retained=f.past_last>f.ring.size()?f.past_last-f.ring.size():0;
    if(integer<retained+1||integer>f.past_last-3)throw std::runtime_error("scalar cubic support unavailable");
    return {integer,static_cast<double>(time-integral)};
}
C input(const FastCoherentQuietCostFixture& f,std::uint64_t index) {return wide(f.ring[index%f.ring.size()]);}
std::array<C,4> coefficients(C a,C b,C c,C d) {return {b,(c-a)/2.L,a-2.5L*b+2.L*c-d/2.L,1.5L*(b-c)+(d-a)/2.L};}
struct Polynomials {
    std::array<C,4> cross{};
    std::array<R,7> energy{};
    R input_metric=0;
};
struct Curve {
    CoherentQuietWord word;
    bool raw;
    R p0,low,high;
    CoherentQuietCurve canonical;
    std::span<const CoherentQuietCurveInterval> segments;
    std::size_t observable=0,tap_terms=0;
    SweepWork sweep_work{};
    Curve(const FastCoherentQuietCostFixture& f,CoherentQuietWord descriptor,bool identity,R nominal,bool)
        :word(descriptor),raw(identity),p0(nominal),low(0),high(0),
         canonical(f.history(),word,raw,f.reference,f.cell,double(nominal)),segments(canonical.intervals()) {
        low=canonical.low();high=canonical.high();
        const auto& d=canonical.diagnostics();
        observable=d.observable_segments;tap_terms=d.tap_terms;
        sweep_work.blocks=d.blocks;sweep_work.primitive_rebuilds=d.primitive_rebuilds;
        sweep_work.primitive_updates=d.primitive_updates;sweep_work.symbol_updates=d.symbol_updates;
        sweep_work.arithmetic_operations=d.arithmetic_operations;
        sweep_work.maximum_coefficient_majorant=d.maximum_coefficient_majorant;
    }
    static R difference(std::uint64_t a,std::uint64_t b) {return a>=b?R(a-b):-R(b-a);}
    R query(R first,R end) const {return canonical.query(first,end);}
    Polynomials direct_polynomials(const FastCoherentQuietCostFixture& f,R left,R right) const {
        Polynomials result;
        const R midpoint=word.symbol_offsets.back()/2.L,width=right-left;
        const auto taps=raw?1:word.filter_taps;
        for(std::size_t k=0;k<word.count;++k) {
            std::array<C,4> y{};R input_scale=0;
            for(std::size_t j=0;j<taps;++j) {
                const auto weight=raw?C(1):wide(word.weights[j]);if(weight==C{})continue;
                const R shift=(R(word.symbol_offsets[k])-midpoint+(raw?0:(R(j)-R(taps/2))*.5L))*p0;
                const auto point=coordinate(f,std::midpoint(left,right)+shift);
                const R fraction=left+shift-difference(point.integer,f.reference);
                const auto guard=32*std::numeric_limits<R>::epsilon()*(std::abs(left)+std::abs(shift)+1);
                if(fraction< -guard||fraction+width>1+guard)
                    throw std::runtime_error("shifted-grid knot was not covered by one polynomial segment");
                const auto a=input(f,point.integer-1),b=input(f,point.integer),c=input(f,point.integer+1),d=input(f,point.integer+2);
                const auto p=coefficients(a,b,c,d);
                const std::array<C,4> local{p[0]+fraction*(p[1]+fraction*(p[2]+fraction*p[3])),
                    width*(p[1]+fraction*(2.L*p[2]+3.L*fraction*p[3])),
                    width*width*(p[2]+3.L*fraction*p[3]),width*width*width*p[3]};
                for(std::size_t q=0;q<4;++q)y[q]+=weight*local[q];
                input_scale+=abs1(weight)*(abs1(a)+abs1(b)+abs1(c)+abs1(d));
            }
            result.input_metric+=input_scale*input_scale;
            for(std::size_t q=0;q<4;++q)result.cross[q]+=std::conj(wide(word.known[k]))*y[q];
            for(std::size_t u=0;u<4;++u)for(std::size_t v=0;v<4;++v)
                result.energy[u+v]+=(y[u]*std::conj(y[v])).real();
        }
        return result;
    }
    R native_score(const FastCoherentQuietCostFixture& f,R center,R period,R frequency) const {
        std::complex<R> cross{};R energy=0,known_energy=0;
        const R midpoint=word.symbol_offsets.back()/2.L;
        const auto taps=raw?1:word.filter_taps;
        for(std::size_t k=0;k<word.count;++k) {
            std::complex<double> value{};
            for(std::size_t j=0;j<taps;++j) {
                const auto weight=raw?std::complex<double>(1):word.weights[j];if(weight==std::complex<double>{})continue;
                const auto at=coordinate(f,center+(R(word.symbol_offsets[k])-midpoint+(raw?0:(R(j)-R(taps/2))*.5L))*period);
                value+=weight*cubic_history_point(f.ring,at.integer,at.fraction);
            }
            const auto known=wide(word.known[k])*std::polar(R(1),frequency*period*(R(word.symbol_offsets[k])-midpoint));
            cross+=wide(value)*std::conj(known);energy+=std::norm(wide(value));known_energy+=std::norm(known);
        }
        return energy>0?std::clamp(std::norm(cross)/(known_energy*energy),R(0),R(1)):R(0);
    }
    R native_score(const FastCoherentQuietCostFixture& f,R center) const {return native_score(f,center,p0,0);}
    void check_native(const FastCoherentQuietCostFixture& f) const {
        R template_energy=0;for(const auto known:word.known)template_energy+=std::norm(wide(known));
        for(const auto& check:canonical.checks()) {
            const auto direct=direct_polynomials(f,check.low,check.high);
            const auto cross_error=check.input_metric>0?
                std::sqrt(template_energy/check.input_metric)*check.coefficient_error:R(0);
            for(std::size_t i=0;i<4;++i)
                require(abs1(direct.cross[i]-wide(check.cross[i]))<=cross_error,
                    "swept cross coefficient exceeded its block arithmetic allowance");
            for(std::size_t i=0;i<7;++i)
                require(std::abs(direct.energy[i]-R(check.energy[i]))<=check.coefficient_error,
                    "swept energy coefficient exceeded its block arithmetic allowance");
        }
        require(query(low,low)>=native_score(f,low),"low singleton curve query lost its actual endpoint");
        require(query(high,high)>=native_score(f,high),"high singleton curve query lost its actual endpoint");
        const auto count=std::min<std::size_t>(128,segments.size());
        for(std::size_t sample=0;sample<count;++sample) {
            const auto& segment=segments[sample*(segments.size()-1)/std::max<std::size_t>(1,count-1)];
            for(const auto point:{segment.low,std::midpoint(segment.low,segment.high),segment.high}) {
                ++point_checks;require(native_score(f,point)<=std::nextafter(segment.q,std::numeric_limits<R>::infinity()),
                    "canonical native cubic score exceeded its scalar certificate");
            }
        }
        const auto perturbations=std::min<std::size_t>(16,segments.size());
        for(std::size_t sample=0;sample<perturbations;++sample) {
            const auto& segment=segments[sample*(segments.size()-1)/std::max<std::size_t>(1,perturbations-1)];
            for(const auto period:{f.cell.period_low,f.cell.period_high})for(const auto frequency:{f.cell.frequency_low,f.cell.frequency_high}) {
                ++perturbed_point_checks;
                require(native_score(f,std::midpoint(segment.low,segment.high),period,frequency)<=
                    std::nextafter(segment.q,std::numeric_limits<R>::infinity()),
                    "native clock/CFO endpoint exceeded its inflated scalar certificate");
            }
        }
    }
};
struct CacheEntry {CoherentQuietWord word;std::unique_ptr<Curve> raw,filtered;};
struct Cache {
    const FastCoherentQuietCostFixture& fixture;
    R nominal;
    bool swept;
    std::vector<CacheEntry> entries;
    std::size_t prepared=0,reused=0;
    explicit Cache(const FastCoherentQuietCostFixture& f,bool use_sweep,R p=FastCoherentQuietCostFixture::period)
        :fixture(f),nominal(p),swept(use_sweep) {}
    CacheEntry& get(const CoherentQuietWord& word) {
        for(auto& entry:entries)if(entry.word.first_symbol_offset==word.first_symbol_offset&&
            entry.word.known==word.known&&entry.word.weights==word.weights&&entry.word.symbol_offsets==word.symbol_offsets&&
            entry.word.filter_taps==word.filter_taps) {++reused;return entry;}
        CacheEntry entry;entry.word=word;
        entry.raw=std::make_unique<Curve>(fixture,word,true,nominal,swept);
        const auto identity=[&] {
            for(std::size_t j=0;j<word.filter_taps;++j)
                if(word.weights[j]!=(j==word.filter_taps/2?std::complex<double>(1):std::complex<double>{}))return false;
            return true;
        }();
        if(!identity)entry.filtered=std::make_unique<Curve>(fixture,word,false,nominal,swept);
        entries.push_back(std::move(entry));++prepared;return entries.back();
    }
};
struct Outcome {
    bool absent=false;std::size_t cells=0,negative=0;R fraction=0;
    double preparation_seconds=0,query_seconds=0;
    double preparation_cpu_seconds=0,query_cpu_seconds=0;
    std::size_t new_words=0,reused_words=0,new_primitive_rebuilds=0,new_primitive_updates=0,new_arithmetic_operations=0;
};
Outcome solve(Cache& cache,std::span<const CoherentQuietWord,8> words,CoherentQuietCell cell,std::size_t limit) {
    const auto preparation_start=std::chrono::steady_clock::now();
    const auto preparation_cpu_start=std::clock();
    const auto prepared_before=cache.prepared,reused_before=cache.reused;
    const auto work_total=[&] {
        SweepWork total;
        for(const auto& entry:cache.entries)for(const auto* curve:{entry.raw.get(),entry.filtered.get()})if(curve) {
            total.primitive_rebuilds+=curve->sweep_work.primitive_rebuilds;
            total.primitive_updates+=curve->sweep_work.primitive_updates;
            total.arithmetic_operations+=curve->sweep_work.arithmetic_operations;
        }
        return total;
    };
    const auto work_before=work_total();
    std::array<CacheEntry*,8> curves{};
    // Reserve before taking references: cache entries are stable through this solve.
    cache.entries.reserve(cache.entries.size()+words.size());
    for(std::size_t i=0;i<words.size();++i)curves[i]=&cache.get(words[i]);
    struct Pending {R low,high;unsigned depth;};
    std::array<Pending,64> pending{};std::size_t ready=1;pending[0]={cell.center_low,cell.center_high,0};
    Outcome result;
    const auto work_after=work_total();
    result.new_words=cache.prepared-prepared_before;result.reused_words=cache.reused-reused_before;
    result.new_primitive_rebuilds=work_after.primitive_rebuilds-work_before.primitive_rebuilds;
    result.new_primitive_updates=work_after.primitive_updates-work_before.primitive_updates;
    result.new_arithmetic_operations=work_after.arithmetic_operations-work_before.arithmetic_operations;
    const auto query_start=std::chrono::steady_clock::now();
    const auto query_cpu_start=std::clock();
    result.preparation_seconds=std::chrono::duration<double>(query_start-preparation_start).count();
    result.preparation_cpu_seconds=double(query_cpu_start-preparation_cpu_start)/CLOCKS_PER_SEC;
    const auto finish=[&] {
        result.query_seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-query_start).count();
        result.query_cpu_seconds=double(std::clock()-query_cpu_start)/CLOCKS_PER_SEC;return result;
    };
    while(ready&&result.cells<limit) {
        const auto item=pending[--ready];++result.cells;
        R sum=0,largest=0;
        for(std::size_t i=0;i<words.size();++i) {
            const R midpoint=words[i].symbol_offsets.back()/2.L;
            const R source=words[i].first_symbol_offset+midpoint;
            R low=std::numeric_limits<R>::infinity(),high=-low;
            for(const auto t:{item.low,item.high})for(const auto p:{cell.period_low,cell.period_high}) {
                low=std::min(low,t+source*p);high=std::max(high,t+source*p);
            }
            auto q=curves[i]->raw->query(low,high);
            if(curves[i]->filtered)q=std::max(q,curves[i]->filtered->query(low,high));
            sum+=q;largest=std::max(largest,q);
        }
        if(sum/8<=.30L&&largest<.80L) {
            ++result.negative;result.fraction+=(item.high-item.low)/(R(cell.center_high)-cell.center_low);continue;
        }
        if(item.depth>=24)return finish();
        const auto midpoint=std::midpoint(item.low,item.high);
        if(midpoint<=item.low||midpoint>=item.high||ready+2>pending.size())return finish();
        pending[ready++]={item.low,midpoint,item.depth+1};pending[ready++]={midpoint,item.high,item.depth+1};
    }
    result.absent=!ready;return finish();
}
void report(std::string_view label,const FastCoherentQuietCostFixture& f,Cache& cache,Outcome result,double seconds) {
    std::size_t segments=0,observable=0,terms=0,bytes=sizeof(cache)+cache.entries.capacity()*sizeof(CacheEntry);
    SweepWork sweep{};
    for(const auto& entry:cache.entries)for(const auto* curve:{entry.raw.get(),entry.filtered.get()})if(curve) {
        segments+=curve->segments.size();observable+=curve->observable;terms+=curve->tap_terms;
        bytes+=sizeof(*curve)+curve->canonical.diagnostics().workspace_bytes;
        sweep.blocks+=curve->sweep_work.blocks;sweep.primitive_rebuilds+=curve->sweep_work.primitive_rebuilds;
        sweep.primitive_updates+=curve->sweep_work.primitive_updates;sweep.symbol_updates+=curve->sweep_work.symbol_updates;
        sweep.arithmetic_operations+=curve->sweep_work.arithmetic_operations;
        sweep.maximum_coefficient_majorant=std::max(sweep.maximum_coefficient_majorant,curve->sweep_work.maximum_coefficient_majorant);
    }
    std::cout<<std::setprecision(17)<<"scalar_curve label="<<label<<" component_only=1 modulation_trial=0"
        <<" input_sha256="<<fast_coherent_quiet_cost_hashes(f).input_sha256<<" certified_absence="<<result.absent
        <<" cells="<<result.cells<<" negative_cells="<<result.negative<<" T_fraction="<<double(result.fraction)
        <<" prepared="<<cache.prepared<<" reused="<<cache.reused<<" segments="<<segments<<" observable_segments="<<observable
        <<" coefficient_tap_terms="<<terms<<" curve_bytes="<<bytes<<" storage_scope=retained_curves_not_peak_workspace"
        <<" elapsed_seconds="<<seconds<<'\n';
    std::cout<<"scalar_work label="<<label<<" kernel_nominal_period="<<double(cache.nominal)
        <<" preparation_kernel="<<"canonical_FP64_rebased_sparse_sweep"
        <<" preparation_seconds="<<result.preparation_seconds<<" query_seconds="<<result.query_seconds
        <<" preparation_process_cpu_seconds="<<result.preparation_cpu_seconds<<" query_process_cpu_seconds="<<result.query_cpu_seconds
        <<" newly_prepared_words="<<result.new_words<<" reused_words_this_unit="<<result.reused_words
        <<" new_primitive_rebuilds="<<result.new_primitive_rebuilds<<" new_primitive_updates="<<result.new_primitive_updates
        <<" new_real_arithmetic_operations="<<result.new_arithmetic_operations
        <<" sweep_blocks="<<sweep.blocks<<" primitive_rebuilds="<<sweep.primitive_rebuilds
        <<" primitive_updates="<<sweep.primitive_updates<<" symbol_updates="<<sweep.symbol_updates
        <<" sweep_real_arithmetic_operations="<<sweep.arithmetic_operations
        <<" diagnostic_emitted_coefficient_majorant="<<double(sweep.maximum_coefficient_majorant)
        <<" original_cell_budget="<<f.limits.maximum_cells<<" cross_degree=3 energy_degree=6"
        <<" ratio_bound=rational_Bernstein remaining_error=angular_clock_CFO_native_rounding"
        <<" arithmetic_scope=engineering_forward_allowance formal_floating_point_certificate=0"
        <<" mantissa_bits="<<std::numeric_limits<R>::digits<<'\n';
}
}
int main(int argc,char** argv) {
    try {
        bool swept=false,actual_cfo=false;
        for(int i=1;i<argc;++i) {
            const std::string_view option(argv[i]);
            if(option=="--sweep"&&!swept)swept=true;
            else if(option=="--actual-cfo"&&!actual_cfo)actual_cfo=true;
            else throw std::runtime_error("usage: fast_coherent_quiet_scalar_probe [--sweep] [--actual-cfo]");
        }
        auto fixture=make_fast_coherent_quiet_cost_fixture();
        if(actual_cfo) {
            const auto matched_hash=fast_coherent_quiet_cost_hashes(fixture).input_sha256;
            auto tracked=capacity_profile(Channel::wire);tracked.constellation=256;
            const auto bounds=receiver_assumption_bounds(tracked,ChannelAssumptions{});
            require(tracked.sample_rate==FastCoherentQuietCostFixture::processing_hz&&
                tracked.symbol_rate==FastCoherentQuietCostFixture::baud,
                "actual wire profile does not match the independent fixture sample/symbol rates");
            require(std::abs(bounds.admitted.clock_ppm*1.e-6-FastCoherentQuietCostFixture::clock_fraction)<=
                    8*std::numeric_limits<double>::epsilon()*FastCoherentQuietCostFixture::clock_fraction,
                "actual wire clock envelope differs from the matched fixture");
            const auto frequency=2*std::numbers::pi*bounds.admitted.frequency_hz/fixture.processing_hz;
            fixture.cell.frequency_low=-frequency;fixture.cell.frequency_high=frequency;
            std::cout<<std::setprecision(17)<<"actual_carrier_control channel=wire constellation="<<tracked.constellation
                <<" declared_spread=none declared_oscillators=none"
                <<" requested_frequency_hz="<<bounds.requested.frequency_hz
                <<" admitted_frequency_hz="<<bounds.admitted.frequency_hz
                <<" admitted_clock_ppm="<<bounds.admitted.clock_ppm
                <<" matched_fixture_input_sha256="<<matched_hash
                <<" change=carrier_envelope_only component_only=1 modulation_trial=0\n";
        }
        print_fast_coherent_quiet_cost_input(std::cout,fixture,actual_cfo?"scalar_actual_admitted_carrier":"scalar_identity_original");
        const auto original=fast_coherent_quiet_cost_hashes(fixture);
        Cache cache(fixture,swept);
        const auto start=std::chrono::steady_clock::now();
        const auto first=solve(cache,fixture.words,fixture.cell,fixture.limits.maximum_cells);
        report("identity_original",fixture,cache,first,std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count());
        auto rolling=fixture.words;for(std::size_t i=0;i<7;++i)rolling[i]=fixture.words[i+1];
        rolling.back()=fixture.words.back();rolling.back().first_symbol_offset+=110;
        const auto before=cache.prepared;
        const auto second=solve(cache,rolling,fixture.cell,fixture.limits.maximum_cells);
        require(cache.prepared==before+1,"rolling curve did not prepare exactly one new public word");
        require(cache.reused>=7,"rolling curve did not reuse seven actual public words");
        auto rolling_fixture=fixture;rolling_fixture.words=rolling;
        report("identity_second_rolling",rolling_fixture,cache,second,std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count());
        require(fast_coherent_quiet_cost_hashes(fixture).input_sha256==original.input_sha256,"scalar probe changed baseline inputs");
        auto dense=fixture;
        for(auto& word:dense.words)for(std::size_t j=0;j<word.filter_taps;++j)
            word.weights[j]=j==10?std::complex<double>(1):std::polar(.0125,.37*double(j));
        Cache dense_cache(dense,swept);const auto dense_start=std::chrono::steady_clock::now();
        const auto dense_result=solve(dense_cache,dense.words,dense.cell,dense.limits.maximum_cells);
        report("dense21",dense,dense_cache,dense_result,std::chrono::duration<double>(std::chrono::steady_clock::now()-dense_start).count());
        auto dense_rolling=dense.words;for(std::size_t i=0;i<7;++i)dense_rolling[i]=dense.words[i+1];
        dense_rolling.back()=dense.words.back();dense_rolling.back().first_symbol_offset+=110;
        const auto dense_before=dense_cache.prepared,dense_reused=dense_cache.reused;
        const auto dense_second=solve(dense_cache,dense_rolling,dense.cell,dense.limits.maximum_cells);
        require(dense_cache.prepared==dense_before+1,"dense rolling did not prepare exactly one new public word");
        require(dense_cache.reused==dense_reused+7,"dense rolling did not reuse exactly seven public words");
        auto dense_rolling_fixture=dense;dense_rolling_fixture.words=dense_rolling;
        report("dense21_second_rolling",dense_rolling_fixture,dense_cache,dense_second,
            std::chrono::duration<double>(std::chrono::steady_clock::now()-dense_start).count());
        for(const auto& entry:cache.entries)entry.raw->check_native(fixture);
        for(const auto& entry:dense_cache.entries) {entry.raw->check_native(dense);if(entry.filtered)entry.filtered->check_native(dense);}
        // Pure interpolation counterexample: all sample-point endpoints and
        // cell midpoint are zero, but actual native cubic interiors carry the
        // predetermined public vector. It is not a generated modem waveform.
        auto positive=fixture;positive.ring.assign(65536,{});positive.reference=32768;positive.past_last=positive.ring.size();
        positive.cell={0,1,32,32,0,0};
        for(const auto& word:positive.words)for(std::size_t k=0;k<word.count;++k) {
            const auto at=coordinate(positive,(R(word.first_symbol_offset)+word.symbol_offsets[k])*32);
            positive.ring[(at.integer-1)%positive.ring.size()]=-(64./3.)*word.known[k];
            positive.ring[(at.integer+2)%positive.ring.size()]=(64./3.)*word.known[k];
        }
        Cache positive_cache(positive,swept,32);const auto positive_start=std::chrono::steady_clock::now();
        const auto positive_result=solve(positive_cache,positive.words,positive.cell,positive.limits.maximum_cells);
        report("off_center_native_cubic_positive",positive,positive_cache,positive_result,
            std::chrono::duration<double>(std::chrono::steady_clock::now()-positive_start).count());
        require(!positive_result.absent,"off-center canonical cubic signal was certified absent");
        for(const auto& entry:positive_cache.entries) {
            const auto center=(R(entry.word.first_symbol_offset)+entry.word.symbol_offsets.back()/2.L)*32+.25L;
            require(entry.raw->native_score(positive,center)>.99L,"constructed cubic positive did not reach actual native coherence");
            entry.raw->check_native(positive);
        }
        require(point_checks>0,"scalar native point checks did not execute");
        require(std::ranges::all_of(cache.entries,[](const auto& entry){return entry.raw->observable>0;}),
            "all scalar denominator checks were vacuous");
        require(first.absent,"original seed431 full family remained unresolved");
        require(second.absent,"second rolling full family remained unresolved");
        require(dense_result.absent,"dense frozen-filter full family remained unresolved");
        require(dense_second.absent,"dense second rolling full family remained unresolved");
        std::cout<<"scalar_probe assertions="<<assertions<<" native_point_checks="<<point_checks
            <<" perturbed_point_checks="<<perturbed_point_checks
            <<" qualification=component_bound_only physical_sensitivity=unqualified receiver_service=unqualified\n";
    } catch(const std::exception& error) {
        std::cerr<<"scalar probe failed after "<<assertions<<" assertions: "<<error.what()<<'\n';return 1;
    }
}
