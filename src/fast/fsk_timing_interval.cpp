#include "fsk_timing_interval.hpp"

#include <algorithm>
#include <cfenv>
#include <cmath>
#include <limits>

namespace datapump::fast::detail {
namespace {
using Real=long double;
constexpr Real infinity=std::numeric_limits<Real>::infinity();
// nextafter encloses each basic operation only when actual arithmetic retains
// the declared type precision and gradual underflow. Check the active state,
// not merely numeric_limits: x87 precision control and FTZ/DAZ are independent
// of FE_TONEAREST. These probes preserve rounding/precision/denormal control
// settings; like ordinary arithmetic, they may set exception-status flags.
bool arithmetic_environment() {
    if(std::fegetround()!=FE_TONEAREST)return false;
    if constexpr(std::numeric_limits<Real>::radix!=2||
                 std::numeric_limits<Real>::has_denorm!=std::denorm_present)return false;
    volatile Real tiny=std::numeric_limits<Real>::denorm_min();
    volatile Real twice=tiny+tiny;
    if(!(tiny>0&&twice>tiny))return false;
    volatile Real one=1;
    volatile Real epsilon=std::numeric_limits<Real>::epsilon();
    volatile Real incremented=one+epsilon;
    volatile Real difference=incremented-one;
    return incremented>one&&difference==epsilon;
}
constexpr const char* environment_reason=
    "FSK timing arithmetic needs FE_TONEAREST, gradual underflow and declared long-double precision";
Real up(Real x) {return std::nextafter(x,infinity);}
Real down(Real x) {return std::nextafter(x,-infinity);}
bool nonnegative(Real x) {return std::isfinite(x)&&x>=0;}
bool valid_interval(const FskTimingInterval& x) {
    return std::isfinite(x.lo)&&std::isfinite(x.hi)&&x.lo<=x.hi;
}
Real add_positive(Real a,Real b) {return a==0&&b==0?0:up(a+b);}
Real multiply_positive(Real a,Real b) {return a==0||b==0?0:up(a*b);}
Real integer_lower(std::uint64_t n) {
    if constexpr(std::numeric_limits<Real>::digits>=64)return static_cast<Real>(n);
    return n?down(static_cast<Real>(n)):0;
}
Real integer_upper(std::uint64_t n) {
    if constexpr(std::numeric_limits<Real>::digits>=64)return static_cast<Real>(n);
    return n?up(static_cast<Real>(n)):0;
}

// sqrt is only a proposal. A lower-rounded square certifies the returned upper
// bound using basic arithmetic; a platform's inaccurate libm fails closed.
bool sqrt_upper(Real x,Real& result) {
    if(!nonnegative(x))return false;
    if(x==0) {result=0;return true;}
    Real candidate=std::sqrt(x);
    for(unsigned step=0;step<8;++step,candidate=up(candidate)) {
        if(!(candidate>0)||!std::isfinite(candidate))return false;
        if(down(candidate*candidate)>=x) {result=candidate;return true;}
    }
    return false;
}

// log(y)=2*atanh((y-1)/(y+1)), 1<=y<=2. Every series term is positive;
// after 64 terms the geometric remainder is bounded explicitly. This avoids
// assuming an error bound for log/libm in a statistical acceptance threshold.
Real unit_log_upper(Real y) {
    if(y==1)return 0;
    const Real t=up(up(y-1)/down(y+1));
    const Real t2=multiply_positive(t,t);
    Real term=t,sum=0;
    for(unsigned k=0;k<64;++k) {
        sum=add_positive(sum,up(term/static_cast<Real>(2*k+1)));
        term=multiply_positive(term,t2);
    }
    const Real remainder=up(term/down(129*down(1-t2)));
    return multiply_positive(2,add_positive(sum,remainder));
}
bool log_upper(Real x,Real& result) {
    if(!std::isfinite(x)||x<1)return false;
    if(x==1) {result=0;return true;}
    int exponent=0;
    const Real mantissa=std::frexp(x,&exponent)*2; // Exact power-of-two scaling.
    --exponent;
    if(exponent<0||mantissa<1||mantissa>=2)return false;
    result=add_positive(unit_log_upper(mantissa),
        multiply_positive(static_cast<Real>(exponent),unit_log_upper(2)));
    return std::isfinite(result)&&result>0;
}
bool budget(Real alpha,std::uint64_t decisions,std::uint64_t hypotheses,
            Real& per_comparison,Real& h) {
    if(!std::isfinite(alpha)||!(alpha>0&&alpha<1)||!decisions||
       decisions>fsk_timing_max_decisions||!hypotheses||
       hypotheses>std::numeric_limits<std::uint64_t>::max()/decisions)return false;
    const auto comparisons=hypotheses*decisions;
    per_comparison=down(down(alpha)/integer_upper(comparisons));
    if(!(per_comparison>0)||!std::isfinite(per_comparison))return false;
    return log_upper(up(1/per_comparison),h);
}
bool interval_family_count(std::uint64_t block_count,std::uint64_t& count) {
    if(!block_count||block_count==std::numeric_limits<std::uint64_t>::max())return false;
    const auto endpoints=block_count+1;
    if(endpoints>std::numeric_limits<std::uint64_t>::max()/endpoints)return false;
    count=endpoints*endpoints;return true;
}
bool valid_scale(const FskTimingWhiteScale& scale,std::uint64_t decisions) {
    const bool common=scale.qualified&&nonnegative(scale.sigma2_upper)&&
        std::isfinite(scale.lower_chi_square)&&scale.lower_chi_square>0&&
        std::isfinite(scale.h_upper)&&scale.h_upper>0&&scale.sample_count>0&&
        std::isfinite(scale.tail_alpha)&&scale.tail_alpha>0&&scale.tail_alpha<1&&
        std::isfinite(scale.per_decision_alpha)&&scale.per_decision_alpha>0&&
        scale.per_decision_alpha<=scale.tail_alpha;
    if(!common)return false;
    if(scale.scope==FskTimingScaleScope::independent_decisions)
        return scale.max_decisions>=decisions&&scale.max_decisions<=fsk_timing_max_decisions&&
            scale.hypothesis_count_upper==1&&scale.block_sample_count_upper==0;
    if(scale.scope==FskTimingScaleScope::simultaneous_contiguous_intervals) {
        std::uint64_t count=0;
        return scale.max_decisions==0&&scale.sample_count<=scale.block_sample_count_upper&&
            interval_family_count(scale.block_sample_count_upper,count)&&
            scale.hypothesis_count_upper==count;
    }
    return false;
}
// Both scale entry points use this same chi-square arithmetic after allocating
// their distinct, explicit finite-family probability budgets.
FskTimingWhiteScale scale_calculation(FskTimingWhiteScale result,Real squared_sum_upper) {
    const auto sample_count=result.sample_count;
    Real root=0;
    if(!sqrt_upper(multiply_positive(integer_upper(sample_count),result.h_upper),root)) {
        result.reason="Gaussian OFF chi-square arithmetic was not bounded";return result;
    }
    result.lower_chi_square=down(integer_lower(sample_count)-multiply_positive(2,root));
    if(!(result.lower_chi_square>0)||!std::isfinite(result.lower_chi_square)) {
        result.reason="Gaussian OFF count cannot support the requested lower-tail bound";return result;
    }
    if(squared_sum_upper==0)result.sigma2_upper=0;
    else {
        const Real quotient=squared_sum_upper/result.lower_chi_square;
        if(!(quotient>0)||!std::isfinite(quotient)) {
            result.reason="Gaussian OFF variance division underflowed or overflowed";return result;
        }
        result.sigma2_upper=up(quotient);
    }
    if(!nonnegative(result.sigma2_upper)) {
        result.reason="Gaussian OFF variance upper bound was nonfinite";return result;
    }
    result.qualified=true;return result;
}
}

FskTimingIntervalResult fsk_timing_predict(const FskTimingInterval& input,
    std::uint64_t target,Real clock_ppm) {
    FskTimingIntervalResult result;
    if(!arithmetic_environment()) {result.reason=environment_reason;return result;}
    if(!valid_interval(input)||!nonnegative(clock_ppm)) {
        result.reason="invalid timing interval or converted clock bound";return result;
    }
    if(target==input.reference_tick) {
        result.qualified=true;result.interval=input;return result;
    }
    const bool forward=target>input.reference_tick;
    const auto delta=forward?target-input.reference_tick:input.reference_tick-target;
    const Real magnitude_lo=integer_lower(delta),magnitude_hi=integer_upper(delta);
    const Real drift=clock_ppm==0?0:
        up(multiply_positive(clock_ppm,magnitude_hi)/1000000.L);
    const Real delta_lo=forward?magnitude_lo:-magnitude_hi;
    const Real delta_hi=forward?magnitude_hi:-magnitude_lo;
    result.interval={down(down(input.lo+delta_lo)-drift),
                     up(up(input.hi+delta_hi)+drift),target};
    if(!std::isfinite(drift)||!valid_interval(result.interval)) {
        result.reason="timing propagation overflowed its finite enclosure";return result;
    }
    result.qualified=true;return result;
}

FskTimingIntervalResult fsk_timing_intersect(const FskTimingInterval& a,
    const FskTimingInterval& b) {
    FskTimingIntervalResult result;
    if(!arithmetic_environment()) {result.reason=environment_reason;return result;}
    if(!valid_interval(a)||!valid_interval(b)||a.reference_tick!=b.reference_tick) {
        result.reason="timing intersection needs finite intervals at the same reference";
        return result;
    }
    result.interval={std::max(a.lo,b.lo),std::min(a.hi,b.hi),a.reference_tick};
    if(result.interval.lo>result.interval.hi) {
        result.empty=true;result.reason="timing intervals have empty intersection";return result;
    }
    result.qualified=true;return result;
}

FskTimingWhiteScale fsk_timing_white_scale(Real squared_sum_upper,
    std::uint64_t sample_count,Real tail_alpha,std::uint64_t max_decisions) {
    FskTimingWhiteScale result;
    if(!arithmetic_environment()) {result.reason=environment_reason;return result;}
    result.sample_count=sample_count;result.max_decisions=max_decisions;
    result.tail_alpha=tail_alpha;result.hypothesis_count_upper=1;
    if(!nonnegative(squared_sum_upper)||!sample_count||
       !budget(tail_alpha,max_decisions,1,result.per_decision_alpha,result.h_upper)) {
        result.reason="invalid Gaussian OFF sum, count or finite decision budget";return result;
    }
    return scale_calculation(result,squared_sum_upper);
}

FskTimingWhiteScale fsk_timing_simultaneous_white_scale(Real squared_sum_upper,
    std::uint64_t sample_count,std::uint64_t block_sample_count_upper,Real tail_alpha) {
    FskTimingWhiteScale result;
    if(!arithmetic_environment()) {result.reason=environment_reason;return result;}
    result.sample_count=sample_count;result.tail_alpha=tail_alpha;
    result.scope=FskTimingScaleScope::simultaneous_contiguous_intervals;
    result.block_sample_count_upper=block_sample_count_upper;
    if(!nonnegative(squared_sum_upper)||!sample_count||sample_count>block_sample_count_upper||
       !interval_family_count(block_sample_count_upper,result.hypothesis_count_upper)||
       !budget(tail_alpha,1,result.hypothesis_count_upper,result.per_decision_alpha,result.h_upper)) {
        result.reason="invalid Gaussian OFF sum, count or predetermined interval family";return result;
    }
    return scale_calculation(result,squared_sum_upper);
}

FskTimingWhiteEnergyUpper fsk_timing_simultaneous_white_energy_upper(Real sigma2_upper,
    std::uint64_t sample_count,std::uint64_t block_sample_count_upper,Real tail_alpha) {
    FskTimingWhiteEnergyUpper result;
    if(!arithmetic_environment()) {result.reason=environment_reason;return result;}
    result.sigma2_upper=sigma2_upper;result.sample_count=sample_count;
    result.block_sample_count_upper=block_sample_count_upper;result.tail_alpha=tail_alpha;
    if(!nonnegative(sigma2_upper)||!sample_count||sample_count>block_sample_count_upper||
       !interval_family_count(block_sample_count_upper,result.hypothesis_count_upper)||
       !budget(tail_alpha,1,result.hypothesis_count_upper,result.per_interval_alpha,result.h_upper)) {
        result.reason="invalid Gaussian OFF variance, count or predetermined interval family";return result;
    }
    Real root=0;
    if(!sqrt_upper(multiply_positive(integer_upper(sample_count),result.h_upper),root)) {
        result.reason="Gaussian OFF upper-energy square root was not bounded";return result;
    }
    result.chi_square_upper=add_positive(integer_upper(sample_count),
        add_positive(multiply_positive(2,root),multiply_positive(2,result.h_upper)));
    result.energy_upper=multiply_positive(sigma2_upper,result.chi_square_upper);
    if(!nonnegative(result.chi_square_upper)||!nonnegative(result.energy_upper)) {
        result.reason="Gaussian OFF upper-energy allowance overflowed";return result;
    }
    result.qualified=true;return result;
}

std::optional<Real> fsk_timing_white_quadrature_upper(Real sigma2_upper,
    std::uint64_t hypothesis_count_upper,Real tail_alpha) {
    Real per_comparison=0,h=0;
    if(!arithmetic_environment()||!nonnegative(sigma2_upper)||
       !budget(tail_alpha,1,hypothesis_count_upper,per_comparison,h))return {};
    const auto bound=multiply_positive(sigma2_upper,multiply_positive(2,h));
    if(!nonnegative(bound))return {};
    return bound;
}

FskTimingWhiteHull fsk_timing_white_hull(std::span<const FskTimingScoreCell> cells,
    unsigned rank,const FskTimingWhiteScale& scale,Real model_gap_energy,
    std::uint64_t reference_tick,Real tail_alpha,std::uint64_t max_decisions,
    std::uint64_t hypothesis_count_upper) {
    FskTimingWhiteHull result;
    if(!arithmetic_environment()) {result.reason=environment_reason;return result;}
    result.hypothesis_count=cells.size();result.projection_rank=rank;
    result.max_decisions=max_decisions;result.model_gap_energy=model_gap_energy;
    result.hypothesis_count_upper=hypothesis_count_upper?hypothesis_count_upper:cells.size();
    result.tail_alpha=tail_alpha;result.interval.reference_tick=reference_tick;
    if(cells.empty()||cells.size()>fsk_timing_max_cells||!rank||
       !valid_scale(scale,max_decisions)||!nonnegative(model_gap_energy)||
       result.hypothesis_count_upper<cells.size()||
       !budget(tail_alpha,max_decisions,result.hypothesis_count_upper,
               result.per_comparison_alpha,result.h_upper)) {
        result.reason="invalid timing cells, equal rank, Gaussian scale or decision budget";return result;
    }
    for(const auto& cell:cells) {
        if(!valid_interval({cell.lo,cell.hi,reference_tick})||
           !nonnegative(cell.score_lower)||!nonnegative(cell.score_upper)||
           cell.score_lower>cell.score_upper) {
            result.reason="timing cell or raw score enclosure is invalid";return result;
        }
        result.best_score_lower=std::max(result.best_score_lower,cell.score_lower);
    }
    Real root=0;
    if(!sqrt_upper(multiply_positive(2*static_cast<Real>(rank),result.h_upper),root)) {
        result.reason="timing score threshold square root was not bounded";return result;
    }
    result.standardized_gap_upper=add_positive(multiply_positive(2,root),
                                              multiply_positive(2,result.h_upper));
    result.score_gap_upper=add_positive(
        multiply_positive(scale.sigma2_upper,result.standardized_gap_upper),model_gap_energy);
    if(!nonnegative(result.score_gap_upper)||!nonnegative(result.standardized_gap_upper)) {
        result.reason="timing score allowance overflowed";return result;
    }
    for(const auto& cell:cells) {
        // A lower-rounded gap cannot discard a cell because of cancellation or
        // rounding. The best-lower cell necessarily survives a valid input.
        const Real gap=down(result.best_score_lower-cell.score_upper);
        if(gap>result.score_gap_upper)continue;
        if(!result.survivor_count) {
            result.interval.lo=cell.lo;result.interval.hi=cell.hi;
        } else {
            result.interval.lo=std::min(result.interval.lo,cell.lo);
            result.interval.hi=std::max(result.interval.hi,cell.hi);
        }
        ++result.survivor_count;
    }
    if(!result.survivor_count||!valid_interval(result.interval)) {
        result.reason="timing confidence family has no surviving finite cell";return result;
    }
    result.qualified=true;return result;
}

} // namespace datapump::fast::detail
