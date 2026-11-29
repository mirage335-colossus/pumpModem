#include "fast/fsk_timing_interval.hpp"

#include <algorithm>
#include <array>
#include <cfenv>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

#if (defined(__i386__) || defined(__x86_64__)) && defined(__GLIBC__) && LDBL_MANT_DIG == 64 && __has_include(<fpu_control.h>)
#include <fpu_control.h>
#define FAST_TIMING_X87_CONTROL 1
#else
#define FAST_TIMING_X87_CONTROL 0
#endif
#if (defined(__i386__) || defined(__x86_64__)) && defined(__SSE2_MATH__) && LDBL_MANT_DIG == 53 && __has_include(<xmmintrin.h>)
#include <xmmintrin.h>
#define FAST_TIMING_FTZ_CONTROL 1
#else
#define FAST_TIMING_FTZ_CONTROL 0
#endif

// Pure interval/Gaussian-reference appraisal. No samples, modem, channel, projector
// bank or receiver are constructed. This cannot qualify a diffuse model or
// establish timing success. Mathematical context and applicability:
// _ref/algorithms-fastModem/fast-fsk-compatibility.md, timing interval design.
using namespace datapump::fast::detail;
namespace {
using Real=long double;
std::size_t assertions=0;
void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
    ++assertions;
}
bool near(Real a,Real b,Real relative=1e-14L) {
    return std::abs(a-b)<=relative*std::max(Real(1),std::abs(b));
}
void intervals() {
    const FskTimingInterval initial{137,139,100};
    const auto same=fsk_timing_predict(initial,100,100);
    require(same.qualified&&same.interval.lo==137&&same.interval.hi==139,
        "zero elapsed time altered the interval");
    const auto later=fsk_timing_predict(initial,1100,100);
    require(later.qualified&&later.interval.reference_tick==1100&&
        later.interval.lo<=1136.9L&&later.interval.hi>=1139.1L,
        "forward clock prediction missed its extremal paths");
    // A variable clock switches sign; the integral stays in the Lipschitz
    // enclosure although no single constant clock rate is fitted.
    for(const Real first:{-100.L,0.L,100.L})for(const Real second:{-100.L,0.L,100.L}) {
        const auto path=138+1000+(250*first+750*second)/1000000;
        require(later.interval.lo<=path&&path<=later.interval.hi,
            "variable clock path escaped the predicted interval");
    }
    const auto before=fsk_timing_predict(initial,0,100);
    require(before.qualified&&before.interval.lo<=36.99L&&before.interval.hi>=39.01L,
        "backward prediction used an unsigned or one-sided drift");
    const auto zero_clock=fsk_timing_predict(initial,1100,0);
    require(zero_clock.qualified&&zero_clock.interval.lo<=1137&&zero_clock.interval.hi>=1139&&
        near(zero_clock.interval.hi-zero_clock.interval.lo,2),
        "zero-clock prediction introduced physical drift");
    const auto huge=fsk_timing_predict({0,0,0},std::numeric_limits<std::uint64_t>::max(),0);
    require(huge.qualified&&huge.interval.lo<=static_cast<Real>(std::numeric_limits<std::uint64_t>::max())&&
        huge.interval.hi>=static_cast<Real>(std::numeric_limits<std::uint64_t>::max()),
        "tick propagation overflowed signed integer arithmetic");
    const auto hit=fsk_timing_intersect({1,4,7},{4,8,7});
    require(hit.qualified&&!hit.empty&&hit.interval.lo==4&&hit.interval.hi==4,
        "touching closed intervals were rejected");
    const auto empty=fsk_timing_intersect({1,3,7},{4,8,7});
    require(!empty.qualified&&empty.empty,"empty intersection acquired authority");
    require(!fsk_timing_intersect({1,3,7},{2,4,8}).qualified,
        "intersection mixed nominal references");
    require(!fsk_timing_predict({3,1,0},1,0).qualified,"inverted interval accepted");
    require(!fsk_timing_predict(initial,101,-1).qualified,"negative clock bound accepted");
    require(!fsk_timing_predict(initial,101,std::numeric_limits<Real>::quiet_NaN()).qualified,
        "NaN clock bound accepted");
    require(!fsk_timing_predict({0,std::numeric_limits<Real>::infinity(),0},1,0).qualified,
        "infinite timing endpoint accepted");
    const auto overflow=fsk_timing_predict({0,0,0},std::numeric_limits<std::uint64_t>::max(),
        std::numeric_limits<Real>::max());
    require(!overflow.qualified,"overflowed propagation acquired authority");
}

// Independent finite-shape gamma CDF, using the positive Poisson tail rather
// than the Laurent-Massart inequality used by the production helper. Only
// ordinary floating oracle tolerance is claimed for this appraisal calculation.
Real chi_square_even_cdf(unsigned degrees,Real x) {
    const unsigned m=degrees/2;
    const Real z=x/2;
    Real log_term=-z+static_cast<Real>(m)*std::log(z);
    for(unsigned j=1;j<=m;++j)log_term-=std::log(static_cast<Real>(j));
    Real term=std::exp(log_term);
    Real sum=term;
    for(unsigned j=m+1;j<m+4096;++j) {
        term*=z/j;sum+=term;
        if(term<sum*1e-24L)break;
    }
    return sum;
}
// Independent upper incomplete-gamma polynomial for even degrees, evaluated
// from its largest term downward to avoid overflow in the tiny upper tail.
Real chi_square_even_survival(unsigned degrees,Real x) {
    const unsigned m=degrees/2;
    const Real z=x/2;
    Real log_term=-z+static_cast<Real>(m-1)*std::log(z);
    for(unsigned j=1;j<m;++j)log_term-=std::log(static_cast<Real>(j));
    Real term=std::exp(log_term),sum=term;
    for(unsigned j=m-1;j>0;--j) {term*=j/z;sum+=term;}
    return sum;
}
void scales() {
    const auto scale=fsk_timing_white_scale(256,256);
    require(scale.qualified&&scale.sigma2_upper>1,"white scale was not conservative");
    const Real h=std::log(201.L/.0025L);
    const Real denominator=256-2*std::sqrt(256*h);
    require(scale.h_upper>=h&&near(scale.h_upper,h),"bounded logarithm disagrees with oracle");
    require(scale.lower_chi_square<=denominator&&near(scale.lower_chi_square,denominator),
        "lower chi-square denominator rounds in the wrong direction");
    require(scale.sigma2_upper>=256/denominator&&near(scale.sigma2_upper,256/denominator),
        "variance ratio rounds below its analytic reference");
    require(scale.per_decision_alpha*201<=scale.tail_alpha,
        "scale decisions exceeded the supplied union budget");
    require(chi_square_even_cdf(256,scale.lower_chi_square)<scale.per_decision_alpha,
        "independent gamma CDF contradicted the lower-tail bound");
    for(const unsigned count:{128U,512U,2048U}) {
        const auto bounded=fsk_timing_white_scale(count,count);
        require(bounded.qualified,"supported even OFF count failed");
        require(chi_square_even_cdf(count,bounded.lower_chi_square)<bounded.per_decision_alpha,
            "independent gamma CDF exceeded allocated scale tail");
    }
    const auto once=fsk_timing_white_scale(256,256,.0025L,1);
    require(once.qualified&&once.sigma2_upper<scale.sigma2_upper,
        "scale decision union did not enlarge uncertainty");
    const auto smaller_alpha=fsk_timing_white_scale(256,256,.0001L);
    require(smaller_alpha.qualified&&smaller_alpha.sigma2_upper>scale.sigma2_upper,
        "smaller scale alpha failed to enlarge uncertainty");
    const auto zero=fsk_timing_white_scale(0,256);
    require(zero.qualified&&zero.sigma2_upper==0,"exact zero OFF energy lost its zero scale");
    require(!fsk_timing_white_scale(1,16).qualified,"insufficient OFF count was accepted");
    require(!fsk_timing_white_scale(-1,256).qualified,"negative OFF sum accepted");
    require(!fsk_timing_white_scale(1,0).qualified,"zero OFF count accepted");
    require(!fsk_timing_white_scale(1,256,0).qualified,"zero alpha accepted");
    require(!fsk_timing_white_scale(1,256,1).qualified,"unit alpha accepted");
    require(!fsk_timing_white_scale(1,256,.0025L,0).qualified,"zero decisions accepted");
    require(!fsk_timing_white_scale(1,256,.0025L,202).qualified,"unbounded block decision count accepted");
    require(!fsk_timing_white_scale(std::numeric_limits<Real>::quiet_NaN(),256).qualified,
        "NaN OFF sum accepted");
    require(!fsk_timing_white_scale(std::numeric_limits<Real>::denorm_min(),256).qualified,
        "underflowed positive variance became an exact zero receipt");
    require(!fsk_timing_white_scale(1,256,std::numeric_limits<Real>::denorm_min()).qualified,
        "underflowed tail allocation accepted");
    // Whiteness alone cannot support the scale law: IID 0 with probability
    // .99 and +/-10*sigma with probability .005 each has variance sigma²,
    // but all-zero 256-sample data are far more likely than this allocation.
    require(std::pow(.99L,256)>scale.per_decision_alpha,
        "non-Gaussian counterexample no longer distinguishes the stated precondition");
}

void simultaneous_scales() {
    constexpr std::uint64_t block_count=33*48000;
    constexpr std::uint64_t family=(block_count+1)*(block_count+1);
    const auto scale=fsk_timing_simultaneous_white_scale(512,512,block_count);
    require(scale.qualified&&scale.scope==FskTimingScaleScope::simultaneous_contiguous_intervals&&
        scale.block_sample_count_upper==block_count&&scale.hypothesis_count_upper==family&&
        scale.max_decisions==0,"simultaneous scale lost its explicit family metadata");
    const Real h=std::log(static_cast<Real>(family)/.0025L);
    require(scale.h_upper>=h&&near(scale.h_upper,h)&&scale.h_upper<h+std::log(201.L),
        "simultaneous scale omitted H or charged the same event 201 times");
    require(scale.per_decision_alpha*static_cast<Real>(family)<=scale.tail_alpha,
        "all contiguous intervals exceeded the single-event budget");
    require(chi_square_even_cdf(512,scale.lower_chi_square)<scale.per_decision_alpha,
        "simultaneous scale failed the independent gamma-tail oracle");
    const auto shorter=fsk_timing_simultaneous_white_scale(512,512,1000);
    require(shorter.qualified&&shorter.sigma2_upper<scale.sigma2_upper,
        "larger interval family failed to enlarge scale uncertainty");
    const std::array<FskTimingScoreCell,2> cells{{{0,1,100,100},{2,3,90,95}}};
    const auto once=fsk_timing_white_hull(cells,2,scale,0,0,.0025L,1);
    const auto repeated=fsk_timing_white_hull(cells,2,scale,0,0,.0025L,201);
    require(once.qualified&&repeated.qualified&&repeated.h_upper>once.h_upper,
        "same-block simultaneous scale could not serve all charged score decisions");
    require(.005L+scale.per_decision_alpha*static_cast<Real>(family)+
        repeated.per_comparison_alpha*2*201<=.01L,
        "simultaneous scale and score unions exceeded the comparison split");
    const auto largest=fsk_timing_simultaneous_white_scale(512,512,
        std::numeric_limits<std::uint32_t>::max()-std::uint64_t{1});
    require(largest.qualified,"largest square family fitting uint64 was rejected");
    require(!fsk_timing_simultaneous_white_scale(512,512,
        std::numeric_limits<std::uint32_t>::max()).qualified,
        "interval-family square overflow acquired scale authority");
    require(!fsk_timing_simultaneous_white_scale(1,1,std::numeric_limits<std::uint64_t>::max()).qualified,
        "interval endpoint increment overflow was accepted");
    require(!fsk_timing_simultaneous_white_scale(1,1,0).qualified,"zero-size block accepted");
    require(!fsk_timing_simultaneous_white_scale(512,512,511).qualified,
        "queried interval longer than its predetermined block was accepted");
    require(!fsk_timing_simultaneous_white_scale(1,16,block_count).qualified,
        "simultaneous union allowed an insufficient OFF count");
    auto inconsistent=scale;inconsistent.hypothesis_count_upper=family-1;
    require(!fsk_timing_white_hull(cells,2,inconsistent,0,0).qualified,
        "inconsistent simultaneous family metadata acquired authority");
}

void simultaneous_energy() {
    constexpr std::uint64_t block_count=33*48000;
    constexpr std::uint64_t family=(block_count+1)*(block_count+1);
    const auto upper=fsk_timing_simultaneous_white_energy_upper(1,480,block_count);
    const Real h=std::log(static_cast<Real>(family)/.0025L);
    const Real expected=480+2*std::sqrt(480*h)+2*h;
    require(upper.qualified&&upper.sample_count==480&&upper.block_sample_count_upper==block_count&&
        upper.hypothesis_count_upper==family,"energy bound lost its fixed interval-family metadata");
    require(upper.h_upper>=h&&near(upper.h_upper,h)&&upper.h_upper<h+std::log(201.L),
        "energy event omitted its family or added a repeat-query multiplier");
    require(upper.chi_square_upper>=expected&&near(upper.chi_square_upper,expected)&&
        upper.energy_upper>=upper.chi_square_upper,"upper chi-square threshold rounded inward");
    require(upper.per_interval_alpha*static_cast<Real>(family)<=upper.tail_alpha,
        "energy intervals exceeded their single-event alpha");
    for(const unsigned samples:{2U,480U,1920U,48000U}) {
        const auto value=fsk_timing_simultaneous_white_energy_upper(1,samples,block_count);
        require(value.qualified,"supported raw OFF interval energy was unbounded");
        require(chi_square_even_survival(samples,value.chi_square_upper)<value.per_interval_alpha,
            "independent gamma survival contradicted the simultaneous energy allowance");
    }
    const auto longer=fsk_timing_simultaneous_white_energy_upper(1,1920,block_count);
    require(longer.qualified&&longer.energy_upper>upper.energy_upper&&longer.h_upper==upper.h_upper,
        "longer OFF window incorrectly reused energy or charged an extra family");
    const auto doubled=fsk_timing_simultaneous_white_energy_upper(2,480,block_count);
    require(doubled.qualified&&doubled.energy_upper>=2*upper.chi_square_upper&&
        near(doubled.energy_upper,2*upper.energy_upper),"energy did not scale with variance");
    const auto zero=fsk_timing_simultaneous_white_energy_upper(0,480,block_count);
    require(zero.qualified&&zero.energy_upper==0,"exact zero variance did not yield zero energy");
    const auto smaller_family=fsk_timing_simultaneous_white_energy_upper(1,480,1000);
    require(smaller_family.qualified&&smaller_family.energy_upper<upper.energy_upper,
        "larger predetermined block failed to enlarge the allowance");
    const auto scale=fsk_timing_simultaneous_white_scale(512,512,block_count);
    require(scale.qualified&&scale.h_upper==upper.h_upper&&
        scale.per_decision_alpha*static_cast<Real>(family)+
        upper.per_interval_alpha*static_cast<Real>(family)<=.005L,
        "scale and energy events did not retain their distinct union allocation");
    const Real four_events=.005L+scale.tail_alpha+.0025L+upper.tail_alpha;
    require(four_events>.01L&&near(four_events,.0125L),
        "adding OFF energy silently preserved a one-percent four-event claim");
    require(!fsk_timing_simultaneous_white_energy_upper(-1,480,block_count).qualified,
        "negative variance acquired energy authority");
    require(!fsk_timing_simultaneous_white_energy_upper(
        std::numeric_limits<Real>::quiet_NaN(),480,block_count).qualified,
        "NaN variance acquired energy authority");
    require(!fsk_timing_simultaneous_white_energy_upper(1,0,block_count).qualified,
        "empty OFF energy interval was accepted");
    require(!fsk_timing_simultaneous_white_energy_upper(1,block_count+1,block_count).qualified,
        "OFF energy interval exceeded its predetermined block");
    require(!fsk_timing_simultaneous_white_energy_upper(1,480,block_count,0).qualified,
        "zero energy tail alpha was accepted");
    require(!fsk_timing_simultaneous_white_energy_upper(1,480,
        std::numeric_limits<std::uint64_t>::max()).qualified,"energy interval family overflow was accepted");
    require(!fsk_timing_simultaneous_white_energy_upper(
        std::numeric_limits<Real>::max(),480,block_count).qualified,
        "overflowed energy product acquired authority");
}

void hulls() {
    const auto scale=fsk_timing_white_scale(256,256);
    const auto zero=fsk_timing_white_scale(0,256);
    const std::array<FskTimingScoreCell,4> cells{{{0,1,1000,1000},{40,42,990,995},
        {80,81,0,10},{-20,-19,990,1000}}};
    const auto hull=fsk_timing_white_hull(cells,2,scale,0,1234);
    require(hull.qualified&&hull.survivor_count==3&&hull.interval.lo==-20&&hull.interval.hi==42&&
        hull.interval.reference_tick==1234,"all separated surviving cells were not retained");
    const Real h=std::log(cells.size()*201.L/.0025L);
    const Real standardized=2*std::sqrt(2*2*h)+2*h;
    require(hull.h_upper>=h&&near(hull.h_upper,h),"H was omitted from the score union bound");
    require(hull.standardized_gap_upper>=standardized&&near(hull.standardized_gap_upper,standardized),
        "score threshold disagrees with independent analytic expression");
    require(hull.per_comparison_alpha*cells.size()*201<=hull.tail_alpha,
        "H times decisions exceeded score tail allocation");
    require(.005L+scale.per_decision_alpha*201+
        hull.per_comparison_alpha*cells.size()*201<=.01L,
        "provisional model/scale/score allocation exceeded one-percent block budget");
    const auto larger_rank=fsk_timing_white_hull(cells,18,scale,0,1234);
    require(larger_rank.qualified&&larger_rank.score_gap_upper>hull.score_gap_upper,
        "larger rank did not enlarge the generic uncertainty");
    const auto fewer_decisions=fsk_timing_white_hull(cells,2,scale,0,1234,.0025L,1);
    require(fewer_decisions.qualified&&fewer_decisions.score_gap_upper<hull.score_gap_upper,
        "score decision count was not charged");
    auto repeated=std::vector<FskTimingScoreCell>(cells.begin(),cells.end());
    repeated.insert(repeated.end(),cells.begin(),cells.end());
    const auto doubled=fsk_timing_white_hull(repeated,2,scale,0,1234);
    require(doubled.qualified&&doubled.score_gap_upper>hull.score_gap_upper,
        "all supplied hypotheses were not charged, including duplicate cells");
    constexpr std::uint64_t public_family=10000000;
    const auto global=fsk_timing_white_hull(cells,2,scale,0,1234,.0025L,201,public_family);
    require(global.qualified&&global.hypothesis_count==cells.size()&&
        global.hypothesis_count_upper==public_family&&global.h_upper>hull.h_upper,
        "larger predeclared family was capped at the supplied-cell storage limit");
    require(near(global.h_upper,std::log(static_cast<Real>(public_family)*201/.0025L)),
        "public hypothesis count was omitted from the score union");
    require(!fsk_timing_white_hull(cells,2,scale,0,0,.0025L,201,cells.size()-1).qualified,
        "public family smaller than the supplied cells was accepted");
    const auto maximum_family=std::numeric_limits<std::uint64_t>::max()/201;
    require(fsk_timing_white_hull(cells,2,scale,0,0,.0025L,201,maximum_family).qualified,
        "finite representable comparison family was rejected");
    require(!fsk_timing_white_hull(cells,2,scale,0,0,.0025L,201,maximum_family+1).qualified,
        "H times decision-count overflow was accepted");
    const std::array<FskTimingScoreCell,3> boundary{{{0,0,100,100},{10,10,90,90},{20,20,89,89}}};
    const auto exact=fsk_timing_white_hull(boundary,2,zero,10,9);
    require(exact.qualified&&exact.survivor_count==2&&exact.interval.hi==10,
        "closed score-gap boundary was discarded or exterior cell retained");
    const auto tied=fsk_timing_white_hull(cells,2,zero,0,9);
    require(tied.qualified&&tied.survivor_count==2&&tied.interval.lo==-20&&tied.interval.hi==1,
        "equal best upper-score cells collapsed to an argmax");
    const auto all=fsk_timing_white_hull(cells,2,scale,1000,9);
    require(all.qualified&&all.survivor_count==cells.size()&&all.interval.lo==-20&&all.interval.hi==81,
        "explicit larger model-gap allowance did not retain the full family");
    // Exact two-coordinate geometry: y=(10,0), rank-one projectors onto angles
    // 0 through pi/4 have scores 100 down to 50. The first cell's representative
    // lower bound 100 is NOT uniform over that cell; its continuous upper 100
    // still covers truth. Finite representative-vs-fixed-truth union suffices.
    const std::array<FskTimingScoreCell,2> point_lower{{{0,1,100,100},{2,3,50,100}}};
    const auto representative=fsk_timing_white_hull(point_lower,1,zero,0,0);
    require(point_lower[0].score_lower>50&&representative.qualified&&
        representative.survivor_count==2&&representative.interval.hi==3,
        "representative lower / continuous upper contract collapsed surviving cells");
    require(!fsk_timing_white_hull({},2,scale,0,0).qualified,"empty score family accepted");
    require(!fsk_timing_white_hull(cells,0,scale,0,0).qualified,"zero projection rank accepted");
    require(!fsk_timing_white_hull(cells,2,scale,-1,0).qualified,"negative model gap accepted");
    require(!fsk_timing_white_hull(cells,2,scale,std::numeric_limits<Real>::quiet_NaN(),0).qualified,
        "NaN model gap accepted");
    require(!fsk_timing_white_hull(cells,2,FskTimingWhiteScale{},0,0).qualified,
        "unqualified white scale acquired score authority");
    const auto undercharged=fsk_timing_white_scale(256,256,.0025L,1);
    require(!fsk_timing_white_hull(cells,2,undercharged,0,0).qualified,
        "scale receipt was reused across more decisions than allocated");
    for(const FskTimingScoreCell bad:std::array<FskTimingScoreCell,4>{{
        {1,0,0,0},{0,1,2,1},{0,1,-1,1},{0,1,0,std::numeric_limits<Real>::infinity()}}}) {
        const std::array one{bad};
        require(!fsk_timing_white_hull(one,2,scale,0,0).qualified,
            "invalid score/time cell enclosure was accepted");
    }

    // Independent principal-angle noncentral MGF controls: the negative mean
    // term must be retained, and the worst-rank central MGF stays below the
    // generic threshold's Chernoff allocation for every tested signal size.
    for(const Real u:{0.L,.25L,.75L,1.L})for(const Real signal:{0.L,1.L,10.L})
    for(const Real t:{.1L,.25L,.49L}) {
        const Real denominator=1-4*t*t*u*u;
        const Real actual=-.5L*std::log(denominator)-
            t*signal*signal*u*u*(1-2*t)/denominator;
        const Real rank_bound=-.5L*std::log(1-4*t*t);
        require(actual<=rank_bound+1e-15L,"noncentral projector MGF exceeded its rank bound");
    }
    for(const unsigned rank:{1U,2U,16U,144U})for(const Real h_test:{1.L,10.L,100.L}) {
        const Real a=std::sqrt(h_test/(2*rank));
        const Real t=a/(1+2*a);
        const Real gap=2*std::sqrt(2*rank*h_test)+2*h_test;
        const Real log_mgf=-static_cast<Real>(rank)/2*std::log(1-4*t*t);
        require(t>0&&t<.5L&&t*gap-log_mgf>=h_test-1e-13L,
            "generic score threshold missed independent Chernoff control");
    }
}
void reject_environment(const FskTimingWhiteScale& valid_scale) {
    const FskTimingInterval interval{1,2,0};
    const std::array<FskTimingScoreCell,1> cells{{{1,2,3,4}}};
    require(!fsk_timing_predict(interval,0,0).qualified,
        "timing no-op prediction skipped arithmetic-state rejection");
    require(!fsk_timing_intersect(interval,interval).qualified,
        "timing intersection skipped arithmetic-state rejection");
    require(!fsk_timing_white_scale(512,512).qualified,
        "independent scale accepted unsupported arithmetic state");
    require(!fsk_timing_simultaneous_white_scale(512,512,33*48000).qualified,
        "simultaneous scale accepted unsupported arithmetic state");
    require(!fsk_timing_simultaneous_white_energy_upper(1,512,33*48000).qualified,
        "simultaneous energy accepted unsupported arithmetic state");
    require(!fsk_timing_white_hull(cells,2,valid_scale,0,0).qualified,
        "timing hull accepted unsupported arithmetic state");
}
void arithmetic_environment_controls() {
    const auto valid_scale=fsk_timing_white_scale(512,512);
    require(valid_scale.qualified,"arithmetic-state controls lack a valid baseline scale");
    const auto subnormal=fsk_timing_white_scale(std::numeric_limits<Real>::min(),512);
    require(subnormal.qualified&&subnormal.sigma2_upper>0&&
        subnormal.sigma2_upper<std::numeric_limits<Real>::min(),
        "normal-to-subnormal variance calculation lost its positive enclosure");
    {
        struct Restore {int mode=std::fegetround();~Restore() {std::fesetround(mode);}} restore;
        if(std::fesetround(FE_DOWNWARD)!=0)
            throw std::runtime_error("cannot set non-nearest rounding negative control");
        reject_environment(valid_scale);
    }
#if FAST_TIMING_X87_CONTROL
    {
        struct Restore {
            fpu_control_t original;
            Restore() {_FPU_GETCW(original);}
            ~Restore() {_FPU_SETCW(original);}
        } restore;
        const fpu_control_t reduced=static_cast<fpu_control_t>(
            (restore.original&~_FPU_EXTENDED)|_FPU_DOUBLE);
        _FPU_SETCW(reduced);
        require(std::fegetround()==FE_TONEAREST,"x87 precision control changed rounding mode");
        reject_environment(valid_scale);
    }
#endif
#if FAST_TIMING_FTZ_CONTROL
    {
        struct Restore {unsigned original=_mm_getcsr();~Restore() {_mm_setcsr(original);}} restore;
        // Only exercised when Real is binary64 and these x86 controls affect
        // its actual arithmetic. Extended x87 Real is not a false FTZ test.
        _mm_setcsr(restore.original|0x8040U); // FTZ and DAZ, preserving rounding.
        require(std::fegetround()==FE_TONEAREST,"FTZ control changed rounding mode");
        reject_environment(valid_scale);
    }
#endif
    require(std::fegetround()==FE_TONEAREST&&fsk_timing_white_scale(512,512).qualified,
        "arithmetic negative controls did not restore the supported environment");
}
}
int main() try {
    intervals();scales();simultaneous_scales();simultaneous_energy();hulls();
    arithmetic_environment_controls();
    std::cout<<std::setprecision(17)<<"assertions="<<assertions
        <<" scope=pure_interval_and_explicit_Gaussian_reference_math"
        <<" max_decisions="<<fsk_timing_max_decisions<<" max_cells="<<fsk_timing_max_cells
        <<" independent_scale_and_same_block_simultaneous_scale=1"
        <<" separate_simultaneous_OFF_energy_event=1 physical_quiet_credit=0"
        <<" x87_reduced_precision_control="<<FAST_TIMING_X87_CONTROL
        <<" binary64_FTZ_control="<<FAST_TIMING_FTZ_CONTROL
        <<" waveform_trials=0 PCM_calls=0 diffuse_model_validity=unqualified"
        <<" adaptive_selection_coverage=unqualified production_timing_coverage=unqualified\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
