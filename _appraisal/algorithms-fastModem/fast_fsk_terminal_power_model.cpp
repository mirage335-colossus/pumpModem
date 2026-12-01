// Theoretical reference for two static delays at most 1.001 ms, with
// simultaneously observed power in the specified marker frequencies.
// The cubic calculation encloses the stated native simulator stencil at
// 48 kHz with center frequency 4000 Hz ±0.402 Hz. Clock drift within the
// measurement, native SRC and measured input disturbances are separate.
// Build alone with C++20. This file does not run in the modem.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>

namespace {
using Real=long double;
using Complex=std::complex<Real>;
constexpr auto infinity=std::numeric_limits<Real>::infinity();
constexpr auto pi=std::numbers::pi_v<Real>;
constexpr auto full_frequency=1000.L;
constexpr auto maximum_delay=.001001L;
constexpr auto bins=16384U;
constexpr std::array<Real,16> marker_hertz{-1000.,-875.,-750.,-625.,-500.,-375.,-250.,-125.,
     125., 250., 375., 500., 625., 750., 875., 1000.};

Real up(Real x) {return std::nextafter(x,infinity);}
Real down(Real x) {return std::nextafter(x,-infinity);}
struct Interval {Real lo{},hi{};};
Interval scalar(Real x) {return {x,x};}
Interval operator+(Interval x,Interval y) {return {down(x.lo+y.lo),up(x.hi+y.hi)};}
Interval operator-(Interval x,Interval y) {return {down(x.lo-y.hi),up(x.hi-y.lo)};}
Interval operator*(Interval x,Interval y) {
    const std::array ends{x.lo*y.lo,x.lo*y.hi,x.hi*y.lo,x.hi*y.hi};
    return {down(*std::ranges::min_element(ends)),up(*std::ranges::max_element(ends))};
}
Interval operator/(Interval x,Interval y) {
    if(y.lo<=0.L)throw std::runtime_error("Singular phase-invariant power geometry");
    return x*Interval{down(1.L/y.hi),up(1.L/y.lo)};
}
Interval operator-(Interval x) {return {-x.hi,-x.lo};}
Interval intersect(Interval a,Interval b){return {std::max(a.lo,b.lo),std::min(a.hi,b.hi)};}
Interval squared(Interval x) {
    const auto a=x.lo*x.lo,b=x.hi*x.hi;
    return {x.lo<=0.L&&x.hi>=0.L?0.L:down(std::min(a,b)),up(std::max(a,b))};
}
Real abs_upper(Interval x){return std::max(std::abs(x.lo),std::abs(x.hi));}

Real sinc(Real x) {return x==0.L?1.L:std::sin(x)/x;}

struct Moments {Interval even,odd;};
Moments moment(Real frequency,Real center,Real half_width) {
    const auto x=frequency/full_frequency;
    const auto theta=x*center;
    const auto a=sinc(theta/2.L);
    const auto even=-x*x*a*a/2.L;
    const auto odd=x*sinc(theta);
    constexpr auto arithmetic=64*std::numeric_limits<Real>::epsilon();
    // Stable integral forms give |even'|<=|x|^3/6, |odd'|<=|x|^2/2.
    // The extra allowance covers the reference trig kernels in this probe.
    const auto er=std::pow(std::abs(x),3)*half_width/6.L+arithmetic;
    const auto oradius=x*x*half_width/2.L+arithmetic;
    return {{down(even-er),up(even+er)},{down(odd-oradius),up(odd+oradius)}};
}

using Field=std::array<Interval,marker_hertz.size()>;
struct Cell {
    std::array<Moments,marker_hertz.size()> geometry;
    Interval even_mean,even_sum,odd_sum;
    Real center,half_width;

    Cell(Real q,Real radius):center(q),half_width(radius) {
        for(unsigned i=0;i<geometry.size();++i) {
            geometry[i]=moment(marker_hertz[i],q,radius);
            even_mean=even_mean+geometry[i].even;
            odd_sum=odd_sum+squared(geometry[i].odd);
        }
        even_mean=even_mean/scalar(geometry.size());
        for(const auto& row:geometry)even_sum=even_sum+squared(row.even-even_mean);
    }

    Field weights(Real hertz) const {
        const auto y=moment(hertz,center,half_width);
        Field result;
        for(unsigned i=0;i<result.size();++i) {
            const auto& row=geometry[i];
            result[i]=scalar(1.L/result.size())+
                (y.even-even_mean)*(row.even-even_mean)/even_sum+y.odd*row.odd/odd_sum;
        }
        return result;
    }
};

Interval predict(const Field& values,const Field& weights) {
    Interval result;
    for(unsigned i=0;i<weights.size();++i)result=result+weights[i]*values[i];
    return result;
}

Interval interpolate_observations(const Field& observed,Real hertz,Real& max_norm,unsigned& retained) {
    const auto end=2.L*pi*full_frequency*maximum_delay;
    const auto step=end/bins;
    Interval result{infinity,-infinity};
    for(unsigned i=0;i<bins;++i) {
        const Cell cell((i+.5L)*step,up(step/2.L));
        const auto target=cell.weights(hertz);
        Real norm=0.L;
        for(const auto w:target)norm=up(norm+abs_upper(w));
        max_norm=std::max(max_norm,norm);
        bool compatible=true;
        for(unsigned j=0;j<observed.size();++j) {
            const auto fitted=predict(observed,cell.weights(marker_hertz[j]));
            if(fitted.hi<observed[j].lo||fitted.lo>observed[j].hi) {compatible=false;break;}
        }
        if(!compatible)continue;
        ++retained;
        const auto p=predict(observed,target);
        result.lo=std::min(result.lo,p.lo);
        result.hi=std::max(result.hi,p.hi);
    }
    return result;
}

std::optional<Interval> interpolate_bounded_neighbors(const Field& observed,Real hertz) {
    constexpr auto reference=125.L;
    constexpr auto count=marker_hertz.size()/2;
    std::array<Interval,count> even,odd;
    for(unsigned k=0;k<count;++k) {
        const auto positive=observed[count+k],negative=observed[count-1-k];
        even[k]=scalar(.5L)*(positive+negative);
        odd[k]=scalar(.5L)*(positive-negative);
    }
    std::array<Interval,count-1> change;
    for(unsigned k=0;k<change.size();++k)change[k]=even[k+1]-even[k];
    const auto phase=2.L*pi*reference*maximum_delay;
    constexpr auto arithmetic=64*std::numeric_limits<Real>::epsilon();
    auto cosine=Interval{down(std::cos(phase)-arithmetic),1.L};
    const auto recurrence=[&cosine](auto& values) {
        for(unsigned k=1;k+1<values.size();++k) {
            const auto numerator=values[k-1]+values[k+1];
            const auto denominator=scalar(2.L)*values[k];
            if(denominator.lo>0.L)cosine=intersect(cosine,numerator/denominator);
            if(denominator.hi<0.L)cosine=intersect(cosine,-numerator/-denominator);
        }
    };
    // Differences remove the unknown mean of the even sequence.
    recurrence(change);
    recurrence(odd);
    if(cosine.hi<cosine.lo)return {};
    const auto delta0=std::max(0.L,down(std::acos(cosine.hi)-arithmetic));
    const auto delta1=std::min(phase,up(std::acos(cosine.lo)+arithmetic));
    const auto monotone_sinc=[delta0,delta1](Real factor) {
        return Interval{down(sinc(delta1*factor)-arithmetic),up(sinc(delta0*factor)+arithmetic)};
    };
    const auto ratio=hertz/reference,absolute=std::abs(ratio);
    const auto even_weight=scalar((1.L-ratio*ratio)/3.L)*
        monotone_sinc((1.L+absolute)/2.L)*monotone_sinc((1.L-absolute)/2.L)/
        (monotone_sinc(1.5L)*monotone_sinc(.5L));
    const auto odd_weight=scalar(ratio)*monotone_sinc(absolute)/monotone_sinc(1.L);
    if(odd_weight.hi>=1.L+even_weight.lo||odd_weight.lo<=-1.L-even_weight.lo)
        throw std::runtime_error("Unexpected nearest positive-bin coefficient");
    // Bin coefficients have fixed signs. First choose the extremizing
    // endpoints of their measured intervals, then preserve cancellations
    // between correlated even and odd weights in each resulting sum.
    const auto lower_positive=scalar(observed[count].lo);
    const auto lower_negative=scalar(observed[count-1].lo);
    const auto upper_positive=scalar(observed[count].hi);
    const auto upper_negative=scalar(observed[count-1].hi);
    const auto minimum=lower_positive+lower_negative+
        even_weight*(lower_positive+lower_negative-
            scalar(observed[count+1].hi)-scalar(observed[count-2].hi))+
        odd_weight*(lower_positive-lower_negative);
    const auto maximum=upper_positive+upper_negative+
        even_weight*(upper_positive+upper_negative-
            scalar(observed[count+1].lo)-scalar(observed[count-2].lo))+
        odd_weight*(upper_positive-upper_negative);
    return scalar(.5L)*Interval{minimum.lo,maximum.hi};
}

Complex transfer(Complex first,Complex second,Real delay,Real hertz) {
    return first+second*std::polar(1.L,-2.L*pi*delay*hertz);
}

void evaluate(const char* label,Complex first,Complex second,Real delay,Real amplitude_accuracy) {
    Field observed;
    for(unsigned i=0;i<observed.size();++i) {
        const auto m=std::abs(transfer(first,second,delay,marker_hertz[i]));
        const auto lower=std::max(0.L,m-amplitude_accuracy);
        observed[i]={down(lower*lower),up((m+amplitude_accuracy)*(m+amplitude_accuracy))};
    }
    for(const Real test:{-46.875L,-15.625L,15.625L,46.875L}) {
        unsigned retained=0;
        Real max_norm=0.L;
        const auto x=interpolate_observations(observed,test,max_norm,retained);
        const auto true_power=std::norm(transfer(first,second,delay,test));
        const auto local=interpolate_bounded_neighbors(observed,test);
        if(!local||local->lo>true_power||local->hi<true_power)throw std::runtime_error("lost local transfer");
        std::cout<<label<<" frequency="<<test<<" true_power="<<true_power
                 <<" power_range="<<std::max(0.L,x.lo)<<".."<<x.hi
                 <<" local_power_range="<<std::max(0.L,local->lo)<<".."<<local->hi
                 <<" delay_cells="<<retained<<" all_delay_weights_l1_upper="<<max_norm<<'\n';
        if(!retained||x.lo>true_power||x.hi<true_power)throw std::runtime_error("lost physical transfer");
    }
}
}

void report_analog_power() {
    std::cout<<std::setprecision(9);
    evaluate("flat",{.4L,0.L},{},.00079L,.012L);
    evaluate("multipath",{.45L,.24L},{-.30L,.11L},.00079L,.012L);
    constexpr auto null_delay=.001L;
    constexpr auto null_frequency=46.875L;
    evaluate("legal-notch",{.5L,0.L},-.5L*std::polar(1.L,2.L*pi*null_delay*null_frequency),null_delay,.012L);
    evaluate("interperiod-change",{.012L,-.023L},{-.006L,.011L},.00079L,.004L);
}

namespace {
struct ComplexInterval {Interval re,im;};
constexpr std::array<Real,4> lines{-250.L,-125.L,125.L,250.L};

ComplexInterval operator+(ComplexInterval a,ComplexInterval b) {return {a.re+b.re,a.im+b.im};}
ComplexInterval operator-(ComplexInterval a,ComplexInterval b) {return {a.re-b.re,a.im-b.im};}
ComplexInterval operator*(ComplexInterval a,ComplexInterval b) {
    return {a.re*b.re-a.im*b.im,a.re*b.im+a.im*b.re};
}
ComplexInterval operator*(Interval scale,ComplexInterval a) {return {scale*a.re,scale*a.im};}
Interval norm(ComplexInterval x) {return squared(x.re)+squared(x.im);}
ComplexInterval conjugate(ComplexInterval x) {return {x.re,-x.im};}
ComplexInterval operator/(ComplexInterval a,ComplexInterval b) {
    const auto product=a*conjugate(b);
    const auto power=norm(b);
    return {product.re/power,product.im/power};
}

ComplexInterval phasor(Real midpoint,Real radius) {
    constexpr auto arithmetic=64*std::numeric_limits<Real>::epsilon();
    radius=up(radius+arithmetic);
    const auto x=std::cos(midpoint),y=std::sin(midpoint);
    return {{down(x-radius),up(x+radius)},{down(y-radius),up(y+radius)}};
}

std::array<Interval,4> lagrange(Interval fraction,unsigned first,bool divide,Real rate) {
    std::array<Interval,4> polynomial;
    for(unsigned j=0;j<polynomial.size();++j) {
        const auto node=first+j;
        if(divide&&first==0&&j==0) {polynomial[j]={};continue;}
        auto denominator=1.L;
        Interval value=scalar(divide&&first==0?rate:1.L);
        for(unsigned k=0;k<polynomial.size();++k)if(k!=j) {
            const auto other=first+k;
            denominator*=Real(node)-Real(other);
            if(!divide||first!=0||other!=0)value=value*(fraction-scalar(other));
        }
        value=scalar(1.L/denominator)*value;
        if(divide&&first!=0)value=value/(scalar(1.L/rate)*fraction);
        polynomial[j]=value;
    }
    return polynomial;
}

std::pair<Interval,Interval> exact_weights(Real target,Interval d) {
    constexpr Real spacing=125.L;
    const auto lo=2.L*pi*spacing*d.lo,hi=2.L*pi*spacing*d.hi;
    constexpr auto arithmetic=64*std::numeric_limits<Real>::epsilon();
    const auto sinc_range=[&](Real factor) {
        return Interval{down(sinc(hi*factor)-arithmetic),up(sinc(lo*factor)+arithmetic)};
    };
    const auto q=target/spacing,r=std::abs(q);
    const auto even=scalar((1.L-q*q)/3.L)*sinc_range((1.L+r)/2.L)*sinc_range((1.L-r)/2.L)/
        (sinc_range(1.5L)*sinc_range(.5L));
    const auto odd=scalar(q)*sinc_range(r)/sinc_range(1.L);
    return {even,odd};
}

template<class Entry>
Entry nearest(const std::array<Entry,4>& input,Interval r,Interval o) {
    const auto even1=scalar(.5L)*(input[1]+input[2]);
    const auto even2=scalar(.5L)*(input[0]+input[3]);
    const auto odd=scalar(.5L)*(input[2]-input[1]);
    return even1+r*(even1-even2)+o*odd;
}

struct Geometry {
    std::array<ComplexInterval,4> raw,divided;
    std::array<ComplexInterval,4> center_phase;
    ComplexInterval normal;
    unsigned first;
    Real rate;

    Geometry(unsigned m,Interval fraction,Real fs,Real center):first(m?m-1:0),rate(fs) {
        raw=scale(lagrange(fraction,first,false,rate));
        // At m=1 the first causal tap is also zero. Only the genuinely
        // one-sided m=0 segment has a potentially zero nominal delay.
        if(m==0)divided=scale(lagrange(fraction,0,true,rate));
        else {
            const auto seconds=scalar(1.L/rate)*fraction;
            for(unsigned j=0;j<divided.size();++j)divided[j]={raw[j].re/seconds,raw[j].im/seconds};
        }
        for(unsigned j=0;j<raw.size();++j) {
            const auto lag=first+j;
            center_phase[j]=phasor(-2.L*pi*center*lag/rate,2.L*pi*.402L*lag/rate);
            normal=normal+raw[j]*center_phase[j];
            divided[j]=divided[j]*center_phase[j];
        }
    }

    static std::array<ComplexInterval,4> scale(const std::array<Interval,4>& input) {
        std::array<ComplexInterval,4> result;
        for(unsigned j=0;j<input.size();++j)result[j]={input[j],{}};
        return result;
    }

    ComplexInterval leg(unsigned j,Real f) const {
        const auto shift=first+j;
        const auto magnitude=-2.L*pi*f*shift/rate;
        return phasor(magnitude,0.L)-ComplexInterval{scalar(1.L),{}};
    }

    ComplexInterval response(Real frequency) const {
        ComplexInterval result;
        for(unsigned j=0;j<divided.size();++j)result=result+divided[j]*leg(j,frequency);
        return result/normal;
    }

    ComplexInterval error_linear(Real f,Interval r,Interval o) const {
        ComplexInterval result;
        for(unsigned j=0;j<divided.size();++j) {
            std::array<ComplexInterval,4> ref;
            for(unsigned k=0;k<ref.size();++k)ref[k]=leg(j,lines[k]);
            result=result+divided[j]*(nearest(ref,r,o)-leg(j,f));
        }
        return result/normal;
    }

    Interval error_quadratic(Real f,Interval r,Interval o) const {
        Interval result;
        for(unsigned j=0;j<divided.size();++j)for(unsigned k=0;k<=j;++k) {
            std::array<ComplexInterval,4> ref;
            for(unsigned i=0;i<ref.size();++i)ref[i]=leg(j,lines[i])*conjugate(leg(k,lines[i]));
            const auto residual=nearest(ref,r,o)-leg(j,f)*conjugate(leg(k,f));
            const auto term=divided[j]*conjugate(divided[k])*residual;
            result=result+scalar(j==k?1.L:2.L)*term.re;
        }
        return result/norm(normal);
    }
};
}

void report_cubic_power() {
    constexpr Real rate=48000.L;
    constexpr unsigned fractions=256;
    const auto last=maximum_delay*rate;
    Real worst=0.L,worst_linear=0.L,worst_power=0.L,min_variance=infinity;
    unsigned checked=0;
    for(unsigned m=0;m<last;++m)for(unsigned j=0;j<fractions;++j) {
        const auto lo=m+Real(j)/fractions,hi=std::min(last,m+Real(j+1)/fractions);
        if(hi<=lo)continue;
        const Interval frac{lo,hi};
        const Interval seconds=scalar(1.L/rate)*frac;
        const auto shape=Geometry(m,frac,rate,4000.L);
        std::array<ComplexInterval,4> reference;
        Interval variance;
        ComplexInterval mean;
        for(unsigned k=0;k<reference.size();++k) {
            reference[k]=shape.response(lines[k]);
            mean=mean+scalar(.25L)*reference[k];
            for(unsigned l=0;l<k;++l)variance=variance+scalar(1.L/16.L)*norm(reference[k]-reference[l]);
        }
        min_variance=std::min(min_variance,variance.lo);
        if(variance.lo<=0.L)throw std::runtime_error("Cubic delay interval lost spectral observability");
        const auto spread=down(std::sqrt(variance.lo)),mu=up(std::sqrt(norm(mean).hi));
        for(const auto target:{-46.875L,-15.625L,15.625L,46.875L}) {
            const auto [r,o]=exact_weights(target,seconds);
            const auto linear=up(std::sqrt(norm(shape.error_linear(target,r,o)).hi));
            const auto quadratic=abs_upper(shape.error_quadratic(target,r,o));
            worst_linear=std::max(worst_linear,linear);
            worst_power=std::max(worst_power,quadratic);
            worst=std::max(worst,2.L*(1.L+mu/spread)*linear/spread+quadratic/variance.lo);
            ++checked;
        }
    }
    std::cout<<std::setprecision(12)<<"cells="<<checked<<" variance_lower="<<min_variance
             <<" linear_spectral_error="<<worst_linear<<" quadratic_spectral_error="<<worst_power
             <<" power_error_per_observed_band_mean="<<worst<<'\n';
}

int main() {
    report_analog_power();
    report_cubic_power();
}
