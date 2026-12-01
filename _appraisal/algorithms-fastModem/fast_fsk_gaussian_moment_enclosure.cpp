#include "channel_random_process.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>

// This is an interval calculation on the mathematical stored matrix model.
// It does not claim a universal derivative bound for an arbitrary B=2sigma
// Doppler-width declaration or for the pseudo-random generator itself.
namespace {
using Real=long double;
constexpr Real inf=std::numeric_limits<Real>::infinity();
struct Interval { Real lo{},hi{}; Interval()=default; Interval(Real x):lo(x),hi(x){}; Interval(Real l,Real h):lo(l),hi(h){}; };
Interval operator+(Interval a,Interval b) {return {std::nextafter(a.lo+b.lo,-inf),std::nextafter(a.hi+b.hi,inf)};}
Interval operator-(Interval a,Interval b) {return {std::nextafter(a.lo-b.hi,-inf),std::nextafter(a.hi-b.lo,inf)};}
Interval operator*(Interval a,Interval b) {
    const std::array ends{a.lo*b.lo,a.lo*b.hi,a.hi*b.lo,a.hi*b.hi};
    return {std::nextafter(*std::ranges::min_element(ends),-inf),std::nextafter(*std::ranges::max_element(ends),inf)};
}
Interval operator/(Interval a,Interval b) {
    if(b.lo<=0)throw datapump::Error("Expected positive finite variance denominator");
    return a*Interval{std::nextafter(1.L/b.hi,-inf),std::nextafter(1.L/b.lo,inf)};
}
using Cubic=std::array<Interval,4>;
using Polynomial=std::array<Interval,7>;
using Weights=std::array<Cubic,4>;
using Covariance=std::array<Interval,4>;

Weights derivative(Weights p) {
    for(auto& row:p) {
        row={row[1],2.L*row[2],3.L*row[3],0.L};
    }
    return p;
}
Polynomial matrix_products(const Weights& p,const Weights& q,const Covariance& c) {
    Polynomial out{};
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)
        for(unsigned pi=0;pi<4;++pi)for(unsigned qi=0;qi<4;++qi) {
            const auto lag=i>j?i-j:j-i;
            out[pi+qi]=out[pi+qi]+p[i][pi]*c[lag]*q[j][qi];
        }
    return out;
}
Interval evaluate(const Polynomial& poly,Interval x) {
    Interval result=poly.back();
    for(unsigned i=poly.size()-1;i>0;--i) result=x*result+poly[i-1];
    return result;
}
}

int main() {
    datapump::channel_model::detail::FixedGaussianProcess normal(.5,1);
    const auto& h=normal.coefficients();
    Covariance c{};
    for(unsigned lag=0;lag<4;++lag)for(unsigned k=0;k+lag<h.size();++k)c[lag]=c[lag]+Interval(h[k])*h[k+lag];
    const Weights w{{{{0.,-.5,1.,-.5}},{{1.,0.,-2.5,1.5}},{{0.,.5,2.,-1.5}},{{0.,0.,-.5,.5}}}};
    const auto p=derivative(w),r=derivative(p);
    const auto q_polynomial=matrix_products(w,w,c);
    const auto a_polynomial=matrix_products(p,p,c);
    const auto b_polynomial=matrix_products(r,r,c);
    const auto c_polynomial=matrix_products(p,r,c);
    const auto d_polynomial=matrix_products(w,r,c);
    const auto e_polynomial=matrix_products(w,p,c);
    constexpr auto bins=16384;
    Real max_first=0.,max_second=0.,min_variance=inf,max_variance=0.;
    for(unsigned cell=0;cell<bins;++cell) {
        const Interval u{Real(cell)/bins,Real(cell+1)/bins};
        const auto q=evaluate(q_polynomial,u),a=evaluate(a_polynomial,u),b=evaluate(b_polynomial,u),
            v=evaluate(c_polynomial,u),d=evaluate(d_polynomial,u),e=evaluate(e_polynomial,u);
        const auto dp=2.L*e,dpp=2.L*(a+d);
        const auto A=(0.L-dp)/q,B=(0.L-dpp)/(2.L*q)+3.L*dp*dp/(4.L*q*q);
        const auto first=a/q-dp*dp/(4.L*q*q);
        const auto second=(b+A*A*a+B*B*q+2.L*A*v+2.L*B*d+2.L*A*B*e)/q;
        max_first=std::max(max_first,first.hi);
        max_second=std::max(max_second,second.hi);
        min_variance=std::min(min_variance,q.lo);
        max_variance=std::max(max_variance,q.hi);
    }
    const auto ratio=16.L/std::numbers::pi_v<Real>;
    std::cout<<std::setprecision(16)<<"bins="<<bins<<" normalized_clock_first_over_ideal="<<max_first*ratio*ratio
        <<" normalized_clock_second_over_ideal="<<max_second*ratio*ratio*ratio*ratio/3.L
        <<" interpolation_variance_lower="<<min_variance<<" interpolation_variance_upper="<<max_variance<<'\n';
}
