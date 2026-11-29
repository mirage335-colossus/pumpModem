#include "fast_coherent_clock_interval.hpp"

#include <cfloat>
#include <iostream>
#include <string_view>

#if (defined(__i386__) || defined(__x86_64__)) && defined(__GLIBC__) && LDBL_MANT_DIG == 64 && __has_include(<fpu_control.h>)
#include <fpu_control.h>
#define FAST_CLOCK_INTERVAL_X87_CONTROL 1
#else
#define FAST_CLOCK_INTERVAL_X87_CONTROL 0
#endif

using namespace datapump::fast::appraisal::clock_interval;
namespace {
std::size_t assertions=0;
void require(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
    ++assertions;
}
bool contains(Interval interval,R value) {
    return std::isfinite(interval.lo)&&std::isfinite(interval.hi)&&
        interval.lo<=value&&value<=interval.hi;
}
template<class Function> void rejects(Function operation,const char* message) {
    bool rejected=false;
    try {operation();}catch(const std::runtime_error&) {rejected=true;}
    require(rejected,message);
}
void scalar_controls() {
    require_nearest();
    const auto exact=point(1.25L);
    require(exact.lo==1.25L&&exact.hi==1.25L,"point factory widened an exact input");
    require(contains(point(1)+point(2),3),"addition missed exact sum");
    require(contains(point(1)-point(2),-1),"subtraction missed exact difference");
    const auto negate=-Interval{-2,3};
    require(negate.lo==-3&&negate.hi==2,"unary sign inversion changed endpoints");
    const auto product=Interval{-2,3}*Interval{-4,5};
    require(product.lo<=-12&&product.hi>=15,"mixed-sign product missed corner extrema");
    const auto quotient=Interval{-2,3}/Interval{2,4};
    require(quotient.lo<=-1&&quotient.hi>=1.5L,"positive division missed corner extrema");
    const auto negative=Interval{1,3}/Interval{-4,-2};
    require(negative.lo<=-1.5L&&negative.hi>=-.25L,"negative division missed corner extrema");
    require(contains(point(1)+point(-1),0),"exact cancellation lost zero");
    const R tiny=std::numeric_limits<R>::denorm_min();
    const auto tiny_sum=point(tiny)+point(0);
    require(contains(tiny_sum,tiny),"subnormal addition did not enclose its operand");
    constexpr R half_normal=std::numeric_limits<R>::min()*.5L;
    const auto normal_to_subnormal=point(std::numeric_limits<R>::min())*point(.5L);
    require(half_normal>tiny&&contains(normal_to_subnormal,half_normal),
        "normal-to-subnormal product was flushed outside its interval");
    const auto underflow=point(tiny)*point(.5L);
    require(underflow.lo<=0&&underflow.hi>=tiny,
        "underflowed product failed to enclose a half-denormal exact result");
    const auto tiny_division=point(tiny)/point(2);
    require(tiny_division.lo<=0&&tiny_division.hi>=tiny,
        "underflowed quotient failed to enclose a half-denormal exact result");
    rejects([] {static_cast<void>(point(std::numeric_limits<R>::quiet_NaN()));},"NaN point accepted");
    rejects([] {static_cast<void>(point(std::numeric_limits<R>::infinity()));},"infinite point accepted");
    rejects([] {static_cast<void>(Interval{2,1}+point(1));},"inverted interval accepted");
    rejects([] {static_cast<void>(point(1)/Interval{-1,1});},"zero-containing divisor accepted");
    rejects([] {static_cast<void>(point(1)/Interval{0,1});},"zero endpoint divisor accepted");
    rejects([] {static_cast<void>(point(std::numeric_limits<R>::max())*point(2));},
        "overflowed product returned a successful bound");
    rejects([] {static_cast<void>(point(std::numeric_limits<R>::max())+point(0));},
        "unrepresentable outward endpoint returned a successful bound");
}
void complex_controls() {
    const auto z=complex(std::complex<double>{2,3});
    const auto w=complex(std::complex<double>{-4,5});
    const auto product=z*w;
    require(contains(product.real,-23)&&contains(product.imag,-2),"complex product missed exact value");
    const auto sum=z+w,difference=z-w;
    require(contains(sum.real,-2)&&contains(sum.imag,8),"complex sum failed");
    require(contains(difference.real,6)&&contains(difference.imag,-2),"complex difference failed");
    const auto norm=z*conjugate(z);
    require(contains(norm.real,13)&&contains(norm.imag,0),"complex squared modulus failed");
    const auto scaled=Interval{-2,3}*z;
    require(scaled.real.lo<=-4&&scaled.real.hi>=6&&scaled.imag.lo<=-6&&scaled.imag.hi>=9,
        "complex interval scale lost endpoint values");
    const auto negated=-z;
    require(contains(negated.real,-2)&&contains(negated.imag,-3),"complex negation failed");
    rejects([] {static_cast<void>(complex({std::numeric_limits<double>::infinity(),0}));},
        "nonfinite complex component accepted");
    rejects([] {static_cast<void>(conjugate({{2,1},{0,0}}));},
        "conjugation failed to validate unchanged real component");
}
void polynomial_controls() {
    const Polynomial<1> constant{point(7)};
    require(contains(range(bernstein(constant)),7),"constant Bernstein conversion failed");
    const Polynomial<2> line{point(1),point(2)};
    const auto line_controls=bernstein(line);
    require(contains(line_controls[0],1)&&contains(line_controls[1],3),
        "linear Bernstein endpoints disagree with independent endpoint evaluations");
    const Polynomial<3> arch{point(0),point(1),point(-1)};
    const auto arch_controls=bernstein(arch);
    require(contains(arch_controls[0],0)&&contains(arch_controls[1],.5L)&&
        contains(arch_controls[2],0),"x(1-x) Bernstein coefficients disagree with exact identity");
    const auto arch_range=range(arch_controls);
    require(contains(arch_range,0)&&contains(arch_range,.25L),
        "quadratic interval missed endpoint or interior maximum");
    const Polynomial<7> sixth{point(0),point(0),point(0),point(0),point(0),point(0),point(1)};
    const auto sixth_controls=bernstein(sixth);
    for(std::size_t k=0;k<7;++k)
        require(contains(sixth_controls[k],k==6?1:0),"x^6 Bernstein endpoint basis identity failed");
    const Polynomial<7> reverse{point(1),point(-6),point(15),point(-20),point(15),point(-6),point(1)};
    const auto reverse_controls=bernstein(reverse);
    for(std::size_t k=0;k<7;++k)
        require(contains(reverse_controls[k],k==0?1:0),"(1-x)^6 cancellation identity failed");
    const auto reverse_range=range(reverse_controls);
    for(unsigned j=0;j<=8;++j) {
        const R x=static_cast<R>(j)/8;
        // These dyadic samples and degree-six products are exact here.
        const R t=1-x,value=t*t*t*t*t*t;
        require(contains(reverse_range,value),"degree-six range missed a dyadic interior value");
    }
    const Polynomial<3> uncertain{Interval{-.5L,.5L},Interval{1,2},Interval{-2,-1}};
    const auto uncertain_range=range(bernstein(uncertain));
    for(unsigned mask=0;mask<8;++mask)for(unsigned j=0;j<=4;++j) {
        const R x=static_cast<R>(j)/4;
        const R a=(mask&1)?uncertain[0].hi:uncertain[0].lo;
        const R b=(mask&2)?uncertain[1].hi:uncertain[1].lo;
        const R c=(mask&4)?uncertain[2].hi:uncertain[2].lo;
        require(contains(uncertain_range,a+b*x+c*x*x),
            "uncertain-coefficient range missed an independent corner evaluation");
    }
    const Polynomial<2> controls{Interval{-3,-2},Interval{4,5}};
    const auto direct_range=range(controls);
    require(direct_range.lo==-3&&direct_range.hi==5,
        "range transformed rather than hulled supplied Bernstein controls");
    rejects([] {static_cast<void>(bernstein(Polynomial<2>{{{0,0},{2,1}}}));},
        "Bernstein conversion accepted malformed coefficient interval");
    rejects([] {static_cast<void>(range(Polynomial<1>{{{0,std::numeric_limits<R>::infinity()}}}));},
        "range accepted infinite control endpoint");
}
void square_root_controls() {
    require(sqrt_upper(0)==0,"zero square root was widened");
    for(const R x:{.25L,1.L,2.L,4.L,1e-20L,1e20L}) {
        const R root=sqrt_upper(x);
        // Verify with an independent quotient check as well as the helper's
        // square certificate; these moderate values avoid oracle underflow.
        require(std::isfinite(root)&&root>0&&root>=x/root,
            "upper square root failed independent reciprocal inequality");
    }
    rejects([] {static_cast<void>(sqrt_upper(-1));},"negative square root accepted");
    rejects([] {static_cast<void>(sqrt_upper(std::numeric_limits<R>::quiet_NaN()));},
        "NaN square root accepted");
    rejects([] {static_cast<void>(sqrt_upper(std::numeric_limits<R>::infinity()));},
        "infinite square root accepted");
    // For a denorm_min radicand, the square verification may be inconclusive;
    // either a checked bound or an explicit rejection is acceptable.
    const R x=std::numeric_limits<R>::denorm_min();
    R root=0;bool bounded=false;
    try {root=sqrt_upper(x);bounded=true;}catch(const std::runtime_error&) {}
    if(bounded)require(root>0&&root>=x/root,"subnormal square root returned an inward bound");
    else ++assertions;
}
void rounding_mode_controls() {
    struct Restore {int mode=std::fegetround();~Restore() {std::fesetround(mode);}} restore;
    if(std::fesetround(FE_DOWNWARD)!=0)throw std::runtime_error("cannot set rounding mode for negative control");
    rejects([] {require_nearest();},"non-nearest mode accepted");
    rejects([] {static_cast<void>(point(1));},"point skipped rounding-mode requirement");
    rejects([] {static_cast<void>(Interval{1,1}+Interval{2,2});},"addition skipped rounding-mode requirement");
    rejects([] {static_cast<void>(bernstein(Polynomial<1>{{{1,1}}}));},
        "Bernstein conversion skipped rounding-mode requirement");
    rejects([] {static_cast<void>(range(Polynomial<1>{{{1,1}}}));},
        "range skipped rounding-mode requirement");
    rejects([] {static_cast<void>(sqrt_upper(4));},"square root skipped rounding-mode requirement");
}
void precision_mode_controls() {
#if FAST_CLOCK_INTERVAL_X87_CONTROL
    // One narrow supported-platform negative control. The helper itself never
    // mutates this mode; the appraisal restores the exact prior control word.
    struct Restore {
        fpu_control_t original;
        Restore() {_FPU_GETCW(original);}
        ~Restore() {_FPU_SETCW(original);}
    } restore;
    const fpu_control_t reduced=static_cast<fpu_control_t>(
        (restore.original&~_FPU_EXTENDED)|_FPU_DOUBLE);
    _FPU_SETCW(reduced);
    require(std::fegetround()==FE_TONEAREST,"precision negative control changed rounding mode");
    rejects([] {require_nearest();},"reduced x87 precision accepted");
    rejects([] {static_cast<void>(point(1));},"point skipped active precision requirement");
    rejects([] {static_cast<void>(Interval{1,1}+Interval{2,2});},"addition skipped active precision requirement");
    rejects([] {static_cast<void>(bernstein(Polynomial<1>{{{1,1}}}));},
        "Bernstein conversion skipped active precision requirement");
    rejects([] {static_cast<void>(sqrt_upper(4));},"square root skipped active precision requirement");
#endif
}
}
int main() try {
    scalar_controls();complex_controls();polynomial_controls();square_root_controls();rounding_mode_controls();
    precision_mode_controls();
    require_nearest();
    std::cout<<"assertions="<<assertions
        <<" scope=appraisal_elementary_interval_and_degree6_Bernstein_controls"
        <<" rounding=FE_TONEAREST x87_reduced_precision_control="<<FAST_CLOCK_INTERVAL_X87_CONTROL
        <<" PCM_calls=0 model_binding=not_tested receiver_coverage=unqualified\n";
    return 0;
}catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
