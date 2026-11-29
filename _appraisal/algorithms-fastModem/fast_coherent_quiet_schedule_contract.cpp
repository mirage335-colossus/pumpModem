#include "fast/coherent_quiet_schedule.hpp"
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>

using namespace datapump;
using namespace datapump::fast::detail;
namespace {
using Complex=std::complex<double>;
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
void rejects(auto&& operation,const char* message) {
    bool rejected=false;try {operation();}catch(const Error&){rejected=true;}
    check(rejected,message);
}
Complex known(std::uint64_t source) {return {source&1U?1.:-1.,source&2U?1.:-1.};}
CoherentQuietWord filter(std::size_t fragment,bool first) {
    CoherentQuietWord result;
    result.filter_taps=first?3:5;
    result.weights.fill(Complex{});
    result.weights[0]=first?Complex{1.+fragment,.25}:Complex{99.,99.};
    result.weights[1]={.5,0.};result.weights[2]={-.125,.1};
    // The collector accepts known values explicitly. No other geometry or
    // source-array members of the caller's filter snapshot are an input.
    result.first_symbol_offset=std::numeric_limits<double>::quiet_NaN();
    result.known.fill({std::numeric_limits<double>::quiet_NaN(),0.});
    return result;
}
void gapped_pilots_and_rolling_units() {
    CoherentQuietSchedule collector;
    std::optional<CoherentQuietUnit> first_unit,last_unit;
    std::size_t units=0;
    // Classic public pilots: four known symbols, then 32 unknown DATA symbols.
    // Sixteen actual pilots therefore span offsets 0..111, not 0..15.
    for(std::size_t i=0;i<9*coherent_quiet_word_symbols;++i) {
        const auto pilot_group=i/4,within=i%4;
        const auto index=100+std::uint64_t(pilot_group)*36+within;
        const auto first=100+std::uint64_t(pilot_group)*36;
        auto snapshot=filter(i/16,i%16==0);
        const auto unit=collector.push(index,known(index),first,first+4,snapshot);
        snapshot.weights.fill({-999.,999.});
        check(collector.partial_symbols()==(i+1)%16,"Collector lost its bounded partial-fragment position");
        const auto expected_unit=i+1>=128&&(i+1)%16==0;
        check(unit.has_value()==expected_unit,"Collector emitted a partial or duplicate rolling unit");
        if(unit) {
            ++units;
            if(!first_unit)first_unit=unit;
            last_unit=unit;
            const auto first_fragment=(i+1)/16-8;
            const auto first_symbol=100+std::uint64_t(first_fragment)*144;
            const auto reference=first_symbol+(index-first_symbol)/2;
            check(unit->source_reference==reference&&unit->covered_first_source_symbol==first_symbol&&
                  unit->covered_past_last_source_symbol==index+1,"Rolling unit changed actual source coverage");
            for(std::size_t word=0;word<8;++word) {
                const auto fragment=first_fragment+word;
                const auto start=100+std::uint64_t(fragment)*144;
                const auto& result=unit->words[word];
                const auto relative=start>=reference?double(start-reference):-double(reference-start);
                check(result.count==16&&result.first_symbol_offset==relative&&result.filter_taps==3&&
                      result.weights[0]==Complex(1.+fragment,.25),"Fragment did not retain its first filter snapshot");
                for(std::size_t symbol=0;symbol<16;++symbol) {
                    const auto offset=unsigned(symbol/4*36+symbol%4);
                    check(result.symbol_offsets[symbol]==offset&&result.known[symbol]==known(start+offset),
                        "Collector filled a DATA gap or changed an actual public symbol");
                }
            }
        }
    }
    check(units==2&&first_unit&&last_unit&&first_unit->covered_first_source_symbol==100&&
          last_unit->covered_first_source_symbol==244&&first_unit->words[0].weights[0]==Complex(1.,.25),
          "Rolling overwrite mutated previously returned caller-owned evidence");
    collector.reset();
    check(collector.partial_symbols()==0&&!collector.push(0,known(0),0,1,filter(0,true)),
        "Reset retained an old unit or absolute source ordering");
}
void malformed_input_preserves_state() {
    CoherentQuietSchedule collector;
    const auto snapshot=filter(0,true);
    (void)collector.push(10,known(10),0,100,snapshot);
    rejects([&]{collector.push(10,known(10),0,100,snapshot);},"Duplicate public source index accepted");
    rejects([&]{collector.push(9,known(9),0,100,snapshot);},"Out-of-order public source index accepted");
    rejects([&]{collector.push(11,known(11),12,100,snapshot);},"Coverage beginning after the symbol accepted");
    rejects([&]{collector.push(11,known(11),0,11,snapshot);},"Half-open coverage excluding its symbol accepted");
    rejects([&]{collector.push(11,known(11),1,99,snapshot);},"Regressing coverage endpoint accepted");
    rejects([&]{collector.push(11,{std::numeric_limits<double>::quiet_NaN(),0.},1,100,snapshot);},
        "Nonfinite actual public symbol accepted");
    auto invalid=snapshot;invalid.weights[0]={0.,std::numeric_limits<double>::infinity()};
    rejects([&]{collector.push(11,known(11),1,100,invalid);},"Nonfinite later filter snapshot accepted");
    invalid=snapshot;invalid.filter_taps=2;
    rejects([&]{collector.push(11,known(11),1,100,invalid);},"Even frozen-filter geometry accepted");
    check(collector.partial_symbols()==1,"Rejected append changed partial state");
    (void)collector.push(11,known(11),1,100,snapshot);
    check(collector.partial_symbols()==2,"A valid retry after rejection lost source ordering");
    collector.reset();
    const auto last=std::numeric_limits<std::uint64_t>::max();
    (void)collector.push(last-1,known(last-1),last-1,last,snapshot);
    rejects([&]{collector.push(last,known(last),last,last,snapshot);},"Source endpoint overflow accepted");
    check(collector.partial_symbols()==1,"Source endpoint overflow changed partial state");
}
void extent_boundaries() {
    CoherentQuietSchedule collector;
    const auto snapshot=filter(0,true);
    for(std::uint64_t i=0;i<15;++i)(void)collector.push(i,known(i),i,i+1,snapshot);
    rejects([&]{collector.push(4097,known(4097),4097,4098,snapshot);},"Public fragment exceeded 4096 symbols");
    check(collector.partial_symbols()==15,"Rejected fragment extent consumed its last slot");
    (void)collector.push(4096,known(4096),4096,4097,snapshot);
    std::optional<CoherentQuietUnit> unit;
    for(std::uint64_t i=4097;i<4097+7*16;++i)unit=collector.push(i,known(i),i,i+1,snapshot);
    check(unit&&unit->words[0].symbol_offsets.back()==4096,"Exact fragment extent boundary was rejected");

    collector.reset();
    const auto base=std::numeric_limits<std::uint64_t>::max()-1000;
    for(std::uint64_t i=0;i<128;++i)unit=collector.push(base+i,known(base+i),base+i,base+i+1,snapshot);
    check(unit&&unit->source_reference==base+63&&unit->words.front().first_symbol_offset==-63.&&
          unit->words.back().first_symbol_offset==49.,"Absolute integer coordinates were rounded before subtraction");

    collector.reset();
    for(std::uint64_t i=0;i<112;++i)(void)collector.push(i,known(i),i,i+1,snapshot);
    constexpr auto distant=(std::uint64_t{1}<<52)+16;
    for(std::uint64_t i=0;i<15;++i)(void)collector.push(distant+i,known(distant+i),distant+i,distant+i+1,snapshot);
    rejects([&]{collector.push(distant+15,known(distant+15),distant+15,distant+16,snapshot);},
        "Unit exceeding the exact relative-coordinate extent was accepted");
    check(collector.partial_symbols()==15,"Rejected unit extent changed partial or rolling state");
}
}
int main() try {
    gapped_pilots_and_rolling_units();malformed_input_preserves_state();extent_boundaries();
    std::cout<<"Coherent quiet actual-public-symbol schedule contracts passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
