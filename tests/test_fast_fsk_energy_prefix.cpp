#include "fast/fsk_energy_prefix.hpp"
#include <array>
#include <cfloat>
#include <iostream>
#include <stdexcept>
#include <string>

#if (defined(__i386__) || defined(__x86_64__)) && defined(__GLIBC__) && LDBL_MANT_DIG == 64 && __has_include(<fpu_control.h>)
#include <fpu_control.h>
#define FAST_ENERGY_X87_CONTROL 1
#else
#define FAST_ENERGY_X87_CONTROL 0
#endif
#if (defined(__SSE2_MATH__) || defined(_M_X64)) && LDBL_MANT_DIG == 53 && LDBL_MIN_EXP == -1021 && __has_include(<xmmintrin.h>)
#include <xmmintrin.h>
#define FAST_ENERGY_SSE_CONTROL 1
#else
#define FAST_ENERGY_SSE_CONTROL 0
#endif

// Pure scalar-array regression. Oracles sum integer square units directly
// inside each requested interval; they do not subtract floating prefixes.
// No waveform, receiver, numerical backend, or process() invocation.
using datapump::fast::detail::FskEnergyPrefix;
namespace {
std::size_t assertions=0;
void require(bool value,const char* reason) {
    if(!value)throw std::runtime_error(reason);
    ++assertions;
}
struct RoundingRestore {
    int previous=std::fegetround();
    ~RoundingRestore() {std::fesetround(previous);}
};
template<class Action> void require_error(Action&& action,const char* reason) {
    bool rejected=false;
    try {action();}catch(const datapump::Error&) {rejected=true;}
    require(rejected,reason);
}
void interval_oracles(const FskEnergyPrefix& prefix,std::uint64_t origin,
    std::span<const std::uint64_t> square_units,int exponent,bool exact_zero=false) {
    for(std::size_t first=0;first<=square_units.size();++first)
        for(std::size_t past=first;past<=square_units.size();++past) {
            std::uint64_t sum=0;
            for(auto index=first;index<past;++index)sum+=square_units[index];
            const auto expected=std::ldexp(static_cast<long double>(sum),exponent);
            const auto energy=prefix.energy(origin+first,origin+past);
            require(energy&&std::isfinite(energy->lower)&&std::isfinite(energy->upper)&&
                energy->lower>=0&&energy->lower<=expected&&energy->upper>=expected,
                "energy interval failed to enclose the exact dyadic oracle");
            if(first==past||(exact_zero&&sum==0))
                require(energy->lower==0&&energy->upper==0,"exact zero energy acquired a numerical floor");
        }
}
void dyadic_and_zero_cases() {
    constexpr std::array<std::int32_t,16> numerators{
        0,1,-1,3,-7,1023,-65535,17,0,4095,-257,8191,-8192,31,-32,0};
    std::array<float,numerators.size()> values{};
    std::array<std::uint64_t,numerators.size()> squares{};
    for(std::size_t i=0;i<values.size();++i) {
        values[i]=std::ldexp(static_cast<float>(numerators[i]),-10);
        squares[i]=static_cast<std::uint64_t>(static_cast<std::int64_t>(numerators[i])*numerators[i]);
    }
    FskEnergyPrefix prefix;
    require(!prefix.energy(0,0),"unprepared prefix exposed an energy result");
    require(prefix.prepare(values,137),"dyadic preparation was cancelled");
    interval_oracles(prefix,137,squares,-20);
    const auto leading_zero=prefix.energy(137,138);
    require(leading_zero&&leading_zero->lower==0&&leading_zero->upper==0,"leading exact zero was lost");
    const auto origin=std::numeric_limits<std::uint64_t>::max()-values.size();
    require(prefix.prepare(values,origin),"largest valid input origin was rejected");
    interval_oracles(prefix,origin,squares,-20);
    const std::array<float,8> zero{0.F,-0.F,0.F,-0.F,0.F,0.F,-0.F,0.F};
    const std::array<std::uint64_t,8> no_energy{};
    require(prefix.prepare(zero,9),"zero preparation was cancelled");
    interval_oracles(prefix,9,no_energy,0,true);
    require(prefix.prepare({},std::numeric_limits<std::uint64_t>::max()),"empty preparation failed");
    const auto empty=prefix.energy(std::numeric_limits<std::uint64_t>::max(),std::numeric_limits<std::uint64_t>::max());
    require(empty&&empty->lower==0&&empty->upper==0,"empty stream failed to preserve exact zero");
}
void finite_extremes() {
    const auto sub=std::numeric_limits<float>::denorm_min();
    const auto normal=std::numeric_limits<float>::min();
    const std::array<float,8> values{0,sub,-sub,0,normal,std::ldexp(normal,-1),-sub,0};
    const std::array<std::uint64_t,8> squares{0,1,1,0,1ULL<<46,1ULL<<44,1,0};
    FskEnergyPrefix prefix;
    require(prefix.prepare(values,23),"finite subnormal input was rejected");
    interval_oracles(prefix,23,squares,-298);
    const auto maximum=std::numeric_limits<float>::max();
    const std::array<float,2> largest{maximum,-maximum};
    constexpr auto significand=(1ULL<<24)-1;
    const std::array<std::uint64_t,2> largest_squares{significand*significand,significand*significand};
    require(prefix.prepare(largest,4),"largest finite binary32 input was rejected");
    interval_oracles(prefix,4,largest_squares,208);
}
void cancellation_stress() {
    constexpr std::size_t large_count=4096,small_count=37;
    constexpr std::uint64_t origin=51;
    std::vector<float> values(large_count+small_count+8,std::ldexp(1.F,60));
    for(std::size_t i=0;i<small_count;++i)values[large_count+i]=std::ldexp(i%2?-1.F:1.F,-8);
    std::fill(values.begin()+large_count+small_count,values.end(),0.F);
    const auto large_energy=std::ldexp(1.L,132);
    const auto small_energy=std::ldexp(static_cast<long double>(small_count),-16);
    require(large_energy+small_energy==large_energy,
        "cancellation fixture did not separate the floating prefix scales");
    FskEnergyPrefix prefix;
    require(prefix.prepare(values,origin),"cancellation stress preparation failed");
    const auto workspace=prefix.workspace_bytes();
    require(workspace>=sizeof(prefix)+2*(values.size()+1)*sizeof(long double)&&workspace<=1024*1024,
        "energy-prefix workspace escaped the declared one-MiB fixture bound");
    std::array<std::uint64_t,small_count> squares{};squares.fill(1);
    interval_oracles(prefix,origin+large_count,squares,-16);
    const auto small=prefix.energy(origin+large_count,origin+large_count+small_count);
    require(small&&small->upper>=small_energy&&small->upper>0,
        "large-prefix subtraction falsely certified zero for positive energy");
    const auto zero_tail=prefix.energy(origin+large_count+small_count,origin+values.size());
    require(zero_tail&&zero_tail->lower==0&&zero_tail->upper>=0,
        "zero tail after a large prefix excluded its exact energy");
    require(prefix.workspace_bytes()==workspace,"read-only interval queries changed allocated workspace");
    std::cout<<"cancellation_prefix_count="<<large_count<<" small_interval_count="<<small_count
        <<" workspace_bytes="<<workspace<<'\n';
}
void invalid_and_cancelled() {
    const std::array<float,2> valid{1,2};
    FskEnergyPrefix prefix;
    require(prefix.prepare(valid,50),"control preparation failed");
    require(!prefix.energy(49,50)&&!prefix.energy(51,50)&&!prefix.energy(50,53)&&
        !prefix.energy(52,std::numeric_limits<std::uint64_t>::max()),"invalid interval was admitted");
    require_error([&]{prefix.prepare(valid,std::numeric_limits<std::uint64_t>::max()-1);},
        "overflowing global input range was admitted");
    require(!prefix.energy(50,52),"range failure exposed stale energy");
    for(const auto invalid:{std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::quiet_NaN()}) {
        require(prefix.prepare(valid,50),"nonfinite control preparation failed");
        const std::array<float,3> values{1,invalid,2};
        require_error([&]{prefix.prepare(values,50);},"nonfinite input was admitted");
        require(!prefix.energy(50,51),"nonfinite failure exposed a partial or stale prefix");
    }
    require(prefix.prepare(valid,50),"cancellation control preparation failed");
    std::stop_source cancelled;cancelled.request_stop();
    require(!prefix.prepare(valid,50,cancelled.get_token())&&!prefix.energy(50,52),
        "cancelled reuse exposed stale energy");
    require(!prefix.prepare({},50,cancelled.get_token())&&!prefix.energy(50,50),
        "cancelled empty preparation exposed an energy result");
}
void rounding_controls() {
    RoundingRestore restore;
    const std::array<float,2> values{1,2};
    FskEnergyPrefix prefix;
    for(const auto mode:{FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO}) {
        require(std::fesetround(FE_TONEAREST)==0,"could not establish round-to-nearest control");
        require(prefix.prepare(values,0),"rounding control preparation failed");
        require(std::fesetround(mode)==0,"could not establish directed-rounding fixture");
        require(!prefix.energy(0,2),"changed rounding mode exposed an unqualified interval");
        require_error([&]{prefix.prepare(values,0);},"directed-rounding preparation was admitted");
        require(std::fesetround(FE_TONEAREST)==0,"could not restore round-to-nearest control");
        require(!prefix.energy(0,2),"rounding-mode failure exposed stale energy");
    }
}
void precision_and_underflow_controls() {
#if FAST_ENERGY_X87_CONTROL || FAST_ENERGY_SSE_CONTROL
    const std::array<float,2> values{1,2};
    FskEnergyPrefix prefix;
#endif
#if FAST_ENERGY_X87_CONTROL
    for(const auto precision:{_FPU_DOUBLE,_FPU_SINGLE}) {
        require(prefix.prepare(values,0),"precision control preparation failed");
        {
            struct Restore {
                fpu_control_t original;
                Restore() {_FPU_GETCW(original);}
                ~Restore() {_FPU_SETCW(original);}
            } restore;
            const auto reduced=static_cast<fpu_control_t>((restore.original&~_FPU_EXTENDED)|precision);
            _FPU_SETCW(reduced);
            require(std::fegetround()==FE_TONEAREST,"precision control changed the rounding direction");
            require(!prefix.energy(0,2),"reduced x87 precision exposed an energy interval");
            require_error([&]{prefix.prepare(values,0);},"reduced x87 precision preparation was admitted");
        }
        require(!prefix.energy(0,2),"failed reduced-precision preparation exposed stale energy");
        require(prefix.prepare(values,0)&&prefix.energy(0,2).has_value(),"restored precision did not permit fresh preparation");
    }
#endif
#if FAST_ENERGY_SSE_CONTROL
    // This control applies only when long double itself uses binary64/SSE2.
    // An MXCSR change cannot qualify x87 extended or software-quad arithmetic.
    require(prefix.prepare(values,0),"underflow control preparation failed");
    {
        struct Restore {
            unsigned original=_mm_getcsr();
            ~Restore() {_mm_setcsr(original);}
        } restore;
        constexpr unsigned flush_to_zero=1u<<15,denormals_are_zero=1u<<6;
        _mm_setcsr(restore.original|flush_to_zero|denormals_are_zero);
        require(std::fegetround()==FE_TONEAREST,"underflow control changed the rounding direction");
        require(!prefix.energy(0,2),"flushed long-double arithmetic exposed an energy interval");
        require_error([&]{prefix.prepare(values,0);},"flushed long-double arithmetic preparation was admitted");
    }
    require(!prefix.energy(0,2),"failed underflow preparation exposed stale energy");
    require(prefix.prepare(values,0)&&prefix.energy(0,2).has_value(),"restored underflow mode did not permit fresh preparation");
#endif
}
}
int main() {
    RoundingRestore restore;
    try {
        require(std::fesetround(FE_TONEAREST)==0,"could not establish the required arithmetic environment");
        dyadic_and_zero_cases();finite_extremes();cancellation_stress();invalid_and_cancelled();rounding_controls();
        precision_and_underflow_controls();
        std::cout<<"passed_assertions="<<assertions<<" long_double_digits="
            <<std::numeric_limits<long double>::digits
            <<" x87_reduced_precision_controls="<<(FAST_ENERGY_X87_CONTROL?"executed":"not_applicable_not_executed")
            <<" long_double_ftz_daz_control="<<(FAST_ENERGY_SSE_CONTROL?"executed":"not_applicable_not_executed")
            <<" PCM_calls=0 receiver_calls=0\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<"failed_after_assertions="<<assertions<<" error="<<error.what()<<'\n';
        return 1;
    }
}
