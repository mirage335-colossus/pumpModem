#pragma once

#include <algorithm>
#include <array>
#include <cfenv>
#include <cmath>
#include <complex>
#include <cstddef>
#include <limits>
#include <stdexcept>

// Appraisal-only elementary interval arithmetic. This contains no modem,
// receiver state, search, coefficient-generation or physical-model algorithm.
// Compile with -fno-fast-math -ffp-contract=off. Every public operation checks
// FE_TONEAREST; no operation changes the process/thread rounding mode.
#if defined(__FAST_MATH__)
#error "Clock interval appraisal requires -fno-fast-math"
#endif

namespace datapump::fast::appraisal::clock_interval {
using R=long double;
static_assert(std::numeric_limits<R>::radix==2);
static_assert(std::numeric_limits<R>::digits>=std::numeric_limits<double>::digits);

struct Interval {R lo=0,hi=0;};
struct ComplexInterval {Interval real,imag;};
template<std::size_t N> using Polynomial=std::array<Interval,N>;

inline void require_nearest() {
    if(std::fegetround()!=FE_TONEAREST)
        throw std::runtime_error("clock interval arithmetic requires FE_TONEAREST");
    if constexpr(std::numeric_limits<R>::has_denorm!=std::denorm_present)
        throw std::runtime_error("clock interval arithmetic requires gradual underflow");
    // The type trait alone does not rule out runtime flush-to-zero or
    // denormals-are-zero modes. Volatile operands require actual R arithmetic
    // rather than a constant-folded identity; either mode must fail closed.
    volatile R tiny=std::numeric_limits<R>::denorm_min();
    volatile R twice=tiny+tiny;
    if(!(tiny>0&&twice>tiny))
        throw std::runtime_error("clock interval arithmetic requires active gradual underflow");
    // x87 precision control can silently reduce arithmetic below R's declared
    // significand width while rounding and subnormal checks still pass. Require
    // the actual volatile addition to retain one representable R epsilon.
    volatile R one=1;
    volatile R epsilon=std::numeric_limits<R>::epsilon();
    volatile R incremented=one+epsilon;
    volatile R difference=incremented-one;
    if(!(incremented>one&&difference==epsilon))
        throw std::runtime_error("clock interval arithmetic requires the declared R precision");
}

namespace detail {
inline void require_finite(R x) {
    if(!std::isfinite(x))throw std::runtime_error("clock interval value is nonfinite");
}
inline void require_interval(Interval x) {
    require_finite(x.lo);require_finite(x.hi);
    if(x.lo>x.hi)throw std::runtime_error("clock interval endpoints are inverted");
}
inline R down(R x) {
    require_finite(x);
    const R result=std::nextafter(x,-std::numeric_limits<R>::infinity());
    require_finite(result);return result;
}
inline R up(R x) {
    require_finite(x);
    const R result=std::nextafter(x,std::numeric_limits<R>::infinity());
    require_finite(result);return result;
}
constexpr unsigned choose(unsigned n,unsigned k) {
    if(k>n)return 0;
    unsigned result=1;
    for(unsigned i=1;i<=k;++i)result=result*(n-k+i)/i;
    return result;
}
}

inline Interval point(R x) {
    require_nearest();detail::require_finite(x);return {x,x};
}
inline Interval operator+(Interval a,Interval b) {
    require_nearest();detail::require_interval(a);detail::require_interval(b);
    return {detail::down(a.lo+b.lo),detail::up(a.hi+b.hi)};
}
inline Interval operator-(Interval a,Interval b) {
    require_nearest();detail::require_interval(a);detail::require_interval(b);
    return {detail::down(a.lo-b.hi),detail::up(a.hi-b.lo)};
}
inline Interval operator-(Interval a) {
    require_nearest();detail::require_interval(a);
    // Sign inversion is exact, including subnormals and signed zero.
    return {-a.hi,-a.lo};
}
inline Interval operator*(Interval a,Interval b) {
    require_nearest();detail::require_interval(a);detail::require_interval(b);
    const std::array<R,4> products{a.lo*b.lo,a.lo*b.hi,a.hi*b.lo,a.hi*b.hi};
    R lo=std::numeric_limits<R>::infinity(),hi=-lo;
    for(const R value:products) {
        lo=std::min(lo,detail::down(value));hi=std::max(hi,detail::up(value));
    }
    return {lo,hi};
}
inline Interval operator/(Interval a,Interval b) {
    require_nearest();detail::require_interval(a);detail::require_interval(b);
    if(b.lo<=0&&b.hi>=0)throw std::runtime_error("clock interval divisor contains zero");
    const std::array<R,4> quotients{a.lo/b.lo,a.lo/b.hi,a.hi/b.lo,a.hi/b.hi};
    R lo=std::numeric_limits<R>::infinity(),hi=-lo;
    for(const R value:quotients) {
        lo=std::min(lo,detail::down(value));hi=std::max(hi,detail::up(value));
    }
    return {lo,hi};
}

inline ComplexInterval complex(std::complex<double> z) {
    return {point(static_cast<R>(z.real())),point(static_cast<R>(z.imag()))};
}
inline ComplexInterval operator+(ComplexInterval a,ComplexInterval b) {
    return {a.real+b.real,a.imag+b.imag};
}
inline ComplexInterval operator-(ComplexInterval a,ComplexInterval b) {
    return {a.real-b.real,a.imag-b.imag};
}
inline ComplexInterval operator-(ComplexInterval a) {return {-a.real,-a.imag};}
inline ComplexInterval operator*(ComplexInterval a,ComplexInterval b) {
    return {a.real*b.real-a.imag*b.imag,a.real*b.imag+a.imag*b.real};
}
inline ComplexInterval conjugate(ComplexInterval a) {
    require_nearest();detail::require_interval(a.real);
    return {a.real,-a.imag};
}
inline ComplexInterval operator*(ComplexInterval a,Interval b) {
    return {a.real*b,a.imag*b};
}
inline ComplexInterval operator*(Interval a,ComplexInterval b) {return b*a;}

// Power coefficients a_j describe sum_j a_j*x^j on normalized x in [0,1].
// Degree n=N-1 Bernstein controls are b_k=sum_{j<=k} a_j*C(k,j)/C(n,j).
// All binomials are exact small integers; each ratio and coefficient operation
// is enclosed by the same checked interval arithmetic as caller coefficients.
template<std::size_t N> Polynomial<N> bernstein(const Polynomial<N>& power) {
    static_assert(N>=1&&N<=7,"clock interval polynomial degree must be 0 through 6");
    require_nearest();
    for(const auto coefficient:power)detail::require_interval(coefficient);
    Polynomial<N> result{};
    for(std::size_t k=0;k<N;++k)for(std::size_t j=0;j<=k;++j) {
        const auto ratio=point(detail::choose(static_cast<unsigned>(k),static_cast<unsigned>(j)))/
            point(detail::choose(static_cast<unsigned>(N-1),static_cast<unsigned>(j)));
        result[k]=result[k]+power[j]*ratio;
    }
    return result;
}

// Hull of supplied BERNSTEIN controls, not a conversion of power coefficients.
// Use range(bernstein(power)) for a conservative polynomial range on [0,1].
template<std::size_t N> Interval range(const Polynomial<N>& controls) {
    static_assert(N>=1&&N<=7,"clock interval polynomial degree must be 0 through 6");
    require_nearest();
    Interval result=controls[0];detail::require_interval(result);
    for(const auto control:controls) {
        detail::require_interval(control);
        result.lo=std::min(result.lo,control.lo);result.hi=std::max(result.hi,control.hi);
    }
    return result;
}

// libm supplies only a proposal. A basic-arithmetic lower enclosure of its
// square verifies the upper root. A very inaccurate proposal or an unprovable
// underflow case fails closed after eight representable candidates.
inline R sqrt_upper(R x) {
    require_nearest();detail::require_finite(x);
    if(x<0)throw std::runtime_error("clock interval square root has negative input");
    if(x==0)return 0;
    R candidate=std::sqrt(x);
    for(unsigned step=0;step<8;++step) {
        if(!(candidate>0)||!std::isfinite(candidate))
            throw std::runtime_error("clock interval square-root proposal is invalid");
        const R square=candidate*candidate;
        // A positive overflow has exact square greater than every finite x.
        if(std::isinf(square)||detail::down(square)>=x)return candidate;
        candidate=detail::up(candidate);
    }
    throw std::runtime_error("clock interval square-root upper bound was not certified");
}

} // namespace datapump::fast::appraisal::clock_interval
