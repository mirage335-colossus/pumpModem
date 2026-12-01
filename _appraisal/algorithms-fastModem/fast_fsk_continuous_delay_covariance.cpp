#include "datapump/resampler.hpp"
#include "fsk_active_geometry.hpp"
#include "fsk_schedule.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
constexpr int rate=48000,period=1536,degree=4,maximum_lag=50;
constexpr int moment_constant=degree+1,moment_affine=degree+2,modes=degree+3;
constexpr long double last_cell=.003L;
constexpr long double inf=std::numeric_limits<long double>::infinity();
namespace geom=datapump::fast::fsk::active;
static_assert(datapump::fast::fsk::symbol_period*rate==period);
static_assert(std::numeric_limits<long double>::is_iec559);
static_assert(std::numeric_limits<long double>::digits>=64);

long double down(long double x){return std::nextafter(x,-inf);}
long double up(long double x){return std::nextafter(x,inf);}
struct I {
    long double lo{},hi{};
    I()=default;
    I(long double x):lo(x),hi(x) {} // exact stored input
    I(long double a,long double b):lo(a),hi(b) {
        if(!(a<=b))throw std::runtime_error("invalid interval");
    }
};
I operator+(I a,I b){return {down(a.lo+b.lo),up(a.hi+b.hi)};}
I operator-(I a,I b){return {down(a.lo-b.hi),up(a.hi-b.lo)};}
I operator-(I a){return {-a.hi,-a.lo};}
I operator*(I a,I b) {
    const auto c=std::array{a.lo*b.lo,a.lo*b.hi,a.hi*b.lo,a.hi*b.hi};
    return {down(*std::min_element(c.begin(),c.end())),up(*std::max_element(c.begin(),c.end()))};
}
I operator/(I a,I b) {
    if(b.lo<=0.L&&b.hi>=0.L)throw std::runtime_error("zero in denominator");
    return a*I{down(1.L/b.hi),up(1.L/b.lo)};
}
I square(I x) {
    const auto a=x.lo*x.lo,b=x.hi*x.hi;
    return {(x.lo<=0.L&&x.hi>=0.L)?0.L:down(std::min(a,b)),up(std::max(a,b))};
}
I root(I x) {
    if(x.hi<=0.L)return I(0.L);
    auto lower=x.lo>0.L?down(std::sqrt(x.lo)):0.L;
    auto upper=up(std::sqrt(x.hi));
    // Check the rounded roots by outward squared products. The enclosure
    // does not depend on a particular rounding behavior from sqrt itself.
    while(lower>0.L&&up(lower*lower)>x.lo)lower=down(lower);
    while(down(upper*upper)<x.hi)upper=up(upper);
    return {lower,upper};
}
long double mid(I x){return x.lo*.5L+x.hi*.5L;}
long double abs_upper(I a){return std::max(std::abs(a.lo),std::abs(a.hi));}
const I pi{down(3.14159265358979323846264338327950288L),up(3.14159265358979323846264338327950288L)};
const I tau=I(2.L)*pi;
const I lambda=pi*.5L; // Gaussian B=2 sigma=.5 Hz
using Z=std::array<I,2>;
Z trig(int eight_hz,int n,int resolution=1) {
    // All ideal tone frequencies are exact multiples of an eighth hertz.
    const long long denom=8LL*rate*resolution;
    const auto cycles=static_cast<long long>(n)*eight_hz%denom;
    const auto reduced=cycles>denom/2?cycles-denom:cycles< -denom/2?cycles+denom:cycles;
    const auto x=tau*(I(static_cast<long double>(reduced))/I(denom)),x2=square(x);
    if(abs_upper(x)>3.15L)throw std::runtime_error("phase reduction failed");
    I even=1.L,odd=x,cosine=even,sine=odd;
    for(int k=1;k<=20;++k) {
        even=(-even*x2)/I(2*k*(2*k-1));
        odd=(-odd*x2)/I(2*k*(2*k+1));
        cosine=cosine+even;
        sine=sine+odd;
    }
    // The next term at 3.15 bounds both alternating tails.
    const I remainder{-1.e-26L,1.e-26L};
    return {cosine+remainder,sine+remainder};
}
I exp_small_negative(I x) {
    if(x.lo<0.L||x.hi>.003L)throw std::runtime_error("exponential enclosure range");
    I term=1.L,p=1.L;
    for(int j=1;j<=10;++j){term=(-term*x)/I(j);p=p+term;}
    return p+I(-1.e-32L,1.e-32L);
}
int hz8(unsigned tone){return static_cast<int>(8*geom::tone_frequency_hz(tone,4));}
Z waveform(bool settling,int n,int resolution=1) {
    if(settling)return trig(hz8(0),n,resolution);
    if(n<0)return trig(hz8(0),n,resolution);
    return trig(hz8(3),n,resolution);
}

using Curve=std::array<I,4>;
using Controls=std::array<I,7>;
using Matrix=std::array<Controls,3>; // diagonal entries followed by off-diagonal
constexpr int factorial(int k){int x=1;for(int i=2;i<=k;++i)x*=i;return x;}
constexpr int choose(int n,int k){return factorial(n)/(factorial(k)*factorial(n-k));}

Curve lag_weight(const std::array<int,4>& offsets,int j,I length) {
    Curve power{1.L,0.L,0.L,0.L};
    for(int k=0;k<4;++k)if(j!=k) {
        Curve next;
        const auto divide=I(offsets[j]-offsets[k]);
        for(int p=0;p<4;++p) {
            next[p]=next[p]-power[p]*I(offsets[k])/divide;
            if(p<3)next[p+1]=next[p+1]+power[p]*length/divide;
        }
        power=next;
    }
    Curve out;
    for(int j0=0;j0<4;++j0)for(int k=0;k<=j0;++k)
        out[j0]=out[j0]+power[k]*I(choose(j0,k))/I(choose(3,k));
    return out;
}

Controls multiply(Curve a,Curve b) {
    Controls c;
    for(int i=0;i<4;++i)for(int j=0;j<4;++j)
        c[i+j]=c[i+j]+a[i]*b[j]*I(choose(3,i)*choose(3,j))/I(choose(6,i+j));
    return c;
}
std::array<Controls,2> split(Controls c) {
    std::array<Controls,2> out;
    out[0][0]=c.front();out[1][6]=c.back();
    for(int j=1;j<=6;++j) {
        for(int k=0;k<=6-j;++k)c[k]=(c[k]+c[k+1])*.5L;
        out[0][j]=c[0];out[1][6-j]=c[6-j];
    }
    return out;
}
I eigen_upper(I a,I b,I c) {
    return (a+b+root(square(a-b)+4.L*square(c)))*.5L;
}
long double max_frobenius(I a,I b,I c){
    return root(square(a)+square(b)+2.L*square(c)).hi;
}
struct Bounds {
    long double tr{},op{},frobenius{},min_gain2{inf},certified_floor{inf};
    std::uint64_t control_count{};
};
void enclose(Matrix c,Controls gain,int depth,Bounds& b) {
    if(depth) {
        const auto a=split(c[0]),d=split(c[1]),o=split(c[2]),g=split(gain);
        for(int half=0;half<2;++half)enclose({a[half],d[half],o[half]},g[half],depth-1,b);
        return;
    }
    for(int i=0;i<7;++i) {
        if(!(gain[i].lo>0.L))throw std::runtime_error("no positive startup-transfer denominator");
        const auto a=c[0][i]/gain[i],d=c[1][i]/gain[i],o=c[2][i]/gain[i];
        b.tr=std::max(b.tr,(a+d).hi);
        b.op=std::max(b.op,eigen_upper(a,d,o).hi);
        b.frobenius=std::max(b.frobenius,max_frobenius(a,d,o));
        b.min_gain2=std::min(b.min_gain2,gain[i].lo);
        b.certified_floor=std::min(b.certified_floor,(-eigen_upper(-a,-d,-o)).lo);
        ++b.control_count;
    }
}

struct Observer {
    std::string_view name;
    int first,count;
    bool settling;
    std::array<std::vector<long double>,2> rows;
    long double moment2{},coherent_l1{},absolute_time{};
    Observer(std::string_view label,int start,int n,bool is_settling)
        :name(label),first(start),count(n),settling(is_settling) {
        const auto f=is_settling?hz8(0):hz8(3);
        std::array<std::vector<long double>,4> legal;
        for(auto& row:legal)row.resize(count);
        for(auto& row:rows)row.resize(count);
        std::vector<long double> square_time(count);
        for(int i=0;i<count;++i) {
            const long double time=(i-(count-1.L)*.5L)/count;
            const auto atom=trig(f,i+first);
            const long double a=mid(atom[0]),b=mid(atom[1]);
            legal[0][i]=a;legal[1][i]=b;legal[2][i]=time*a;legal[3][i]=time*b;
            square_time[i]=time*time;
        }
        for(int coord=0;coord<2;++coord) {
            for(int i=0;i<count;++i)rows[coord][i]=2.L*legal[coord][i]/count;
            if(!settling)for(int i=0;i<count;++i)rows[coord][i]*=12.L*square_time[i]-1.L;
        }
        if(!settling) {
            for(int k=0;k<4;++k) {
                auto& row=legal[k];
                for(int j=0;j<k;++j) {
                    const auto proj=std::inner_product(row.begin(),row.end(),legal[j].begin(),0.L);
                    for(int i=0;i<count;++i)row[i]-=proj*legal[j][i];
                }
                const auto len=std::sqrt(std::inner_product(row.begin(),row.end(),row.begin(),0.L));
                for(auto& x:row)x/=len;
                for(auto& target:rows) {
                    const auto proj=std::inner_product(target.begin(),target.end(),row.begin(),0.L);
                    for(int i=0;i<count;++i)target[i]-=proj*row[i];
                }
            }
        }
        I l1=0.L,m2=0.L,at=0.L;
        for(int i=0;i<count;++i) {
            const auto magnitude=root(square(rows[0][i])+square(rows[1][i]));
            const auto t=I(2*i-count+1)/I(2*rate);
            l1=l1+magnitude;
            m2=m2+magnitude*square(t);
            at=at+magnitude*abs_upper(t);
        }
        moment2=m2.hi;coherent_l1=l1.hi;absolute_time=at.hi;
    }
};

using Component=std::array<Z,modes>;
using Lead=std::array<Component,2>;
using PerLag=std::array<Lead,maximum_lag+1>;
PerLag data_factors(const Observer& u) {
    std::vector<Z> source(u.count+maximum_lag);
    for(int n=-maximum_lag;n<u.count;++n)source[n+maximum_lag]=waveform(u.settling,n+u.first);
    std::vector<std::array<I,modes>> weight(u.count);
    for(int i=0;i<u.count;++i) {
        const auto seconds=I(2*i-u.count+1)/I(2*rate);
        const auto t=seconds*lambda;
        weight[i][0]=exp_small_negative(.5L*square(t));
        for(int m=1;m<=degree;++m)weight[i][m]=weight[i][m-1]*t;
        weight[i][moment_constant]=1.L;
        weight[i][moment_affine]=seconds;
    }
    PerLag answer{};
    for(int lag=0;lag<=maximum_lag;++lag) {
        for(int a=0;a<2;++a)for(int k=0;k<modes;++k) {
            auto& x=answer[lag][a][k];
            for(int n=0;n<u.count;++n) {
                const auto w=weight[n][k]*u.rows[a][n];
                const auto& s=source[n-lag+maximum_lag];
                for(int q=0;q<2;++q)x[q]=x[q]+w*s[q];
            }
        }
    }
    return answer;
}
struct Cell {
    Matrix covariance{};
    Matrix native_linear{};
    Controls gain{};
};
Cell cell(const PerLag& x,int base,I length) {
    const int begin=std::max(0,base-1);
    std::array<int,4> offsets;
    std::array<Curve,4> w;
    for(int j=0;j<4;++j)offsets[j]=begin+j-base;
    for(int j=0;j<4;++j)w[j]=lag_weight(offsets,j,length);
    std::array<std::array<std::array<Curve,2>,modes>,2> projection{};
    std::array<Curve,2> transfer{};
    for(int p=0;p<4;++p) {
        const auto component=x[begin+p];
        const auto gain=waveform(true,-begin-p);
        for(int j=0;j<4;++j)for(int q=0;q<2;++q) {
            transfer[q][j]=transfer[q][j]+w[p][j]*gain[q];
            for(int r=0;r<2;++r)for(int k=0;k<modes;++k)
                projection[r][k][q][j]=projection[r][k][q][j]+w[p][j]*component[r][k][q];
        }
    }
    Cell answer;
    for(int q=0;q<2;++q) {
        const auto a=multiply(transfer[q],transfer[q]);
        for(int i=0;i<7;++i)answer.gain[i]=answer.gain[i]+a[i];
    }
    // For each real coordinate s, real PCM is Re(u_s a). Proper complex
    // covariance therefore contributes one half from each quadrature.
    for(int r=0;r<3;++r) {
        const auto a=r==2?0:r,b=r==2?1:r;
        for(int k=0;k<=degree;++k)for(int q=0;q<2;++q) {
            const auto product=multiply(projection[a][k][q],projection[b][k][q]);
            for(int i=0;i<7;++i)answer.covariance[r][i]=answer.covariance[r][i]+product[i]/I(2*factorial(k));
        }
        // Each native real field has unit variance at all times;
        // value and slope are uncorrelated by differentiating that fact.
        // These derivative constants already enclose the phase-dependent
        // finite native interpolator under the documented clock width.
        const auto m2=I(1.018970319886L)*square(lambda*I(1.000100012L));
        for(int q=0;q<2;++q) {
            const auto c0=multiply(projection[a][moment_constant][q],projection[b][moment_constant][q]);
            const auto c1=multiply(projection[a][moment_affine][q],projection[b][moment_affine][q]);
            for(int i=0;i<7;++i)answer.native_linear[r][i]=answer.native_linear[r][i]+.5L*(c0[i]+m2*c1[i]);
        }
    }
    return answer;
}
long double tail_bound(const Observer& u){
    const auto t=I(u.count-1)/I(2*rate);
    const auto z=square(lambda*t);
    auto tail=I(1.L);
    for(int k=0;k<=degree;++k)tail=tail*z;
    // Marginal PSD residual is a Poisson tail bounded by its factorial moment.
    // Cubic L1 ≤ 1 + u(1-u)(3-u) ≤ 1.75 even at the one-sided boundary.
    // Trace, op and Frobenius of the normalized positive residual obey the
    // same trace bound since its diagonal element upper bound is known.
    return ((tail/I(factorial(degree+1)))*square(I(1.75L)*u.coherent_l1)*.5L).hi;
}

struct SourceEnvelope {
    static constexpr int phases=256,half_width=64,length=4*half_width+32,center=length/2;
    std::array<long double,2*half_width+1> transition_error{};
    long double tone_error{},shape_max{};
    explicit SourceEnvelope(const datapump::audio::Resampler::ResponseBound& response) {
        if(response.stages!=1||response.phase_rows!=phases+1||response.filter_taps>2*half_width-1)
            throw std::runtime_error("unexpected native SRC geometry");
        const auto float_round=I(4.L*std::numeric_limits<float>::epsilon())*(1.L+I(response.l1_gain_bound))
            +1.e-12L;
        tone_error=(I(response.ideal_error_bound)+float_round).hi;
        std::array<std::array<float,length>,2> raw{};
        for(int tick=0;tick<length;++tick) {
            const auto v=waveform(false,tick-center);
            for(int q=0;q<2;++q)raw[q][tick]=static_cast<float>(mid(v[q]));
        }
        for(int p=0;p<=phases;++p) {
            std::array<std::array<float,length+4>,2> fir{};
            for(int q=0;q<2;++q) {
                datapump::audio::Resampler analyzer(rate,rate,true);
                const auto fraction=std::min(std::nextafter(1.,0.),static_cast<double>(p)/phases);
                analyzer.initialize_timing(fraction,0.);
                const auto result=analyzer.process(raw[q],fir[q],true);
                if(result.consumed!=length||result.produced<center+half_width+1)
                    throw std::runtime_error("native source response did not cover fixed crop");
            }
            for(int tick=-half_width;tick<=half_width;++tick) {
                const auto v=waveform(false,phases*tick+p,phases);
                const auto re=I(fir[0][center+tick])-v[0],im=I(fir[1][center+tick])-v[1];
                auto& value=transition_error[tick+half_width];
                value=std::max(value,root(square(re)+square(im)).hi);
            }
        }
        // Native coefficients are linear blends between the stored phases.
        // The ideal source is analytic in each phase cell. The tone switch is
        // exactly at an integer and changes only the derivative at the end of
        // the left cell and beginning of the right cell.
        const auto curvature=square(tau*I(hz8(3))/I(8*rate*phases))/8.L;
        const auto endpoint=I(2.L*std::numeric_limits<double>::epsilon())*
            (I(response.l1_gain_bound)*I(phases)+tau*I(hz8(3))/I(8*rate));
        const auto extra=(float_round+curvature+endpoint).hi;
        for(auto& error:transition_error) {
            error=up(error+extra);
            shape_max=std::max(shape_max,error);
        }
    }
    long double projected(const Observer& u)const {
        if(u.name!="data_transition")return up(tone_error*u.coherent_l1);
        I total=0.L;
        for(int i=0;i<u.count;++i) {
            const auto row=root(square(u.rows[0][i])+square(u.rows[1][i]));
            // Real delay uses only 0..50 samples. Widen the nominal source
            // cell by one sample each direction to include local affine
            // clock displacement at 100.011 ppm around this short aperture.
            const int first=std::max(-half_width,i+u.first-maximum_lag-1);
            const int past=std::min(half_width,i+u.first+1);
            auto error=tone_error;
            if(first<=past)error=std::max(error,*std::max_element(
                transition_error.begin()+first+half_width,transition_error.begin()+past+half_width+1));
            total=total+row*error;
        }
        return total.hi;
    }
};

void run(const Observer& u,const SourceEnvelope& source) {
    const auto factors=data_factors(u);
    Bounds bounds,native_bounds;
    for(int lag=0;lag<=48;++lag) {
        const auto c=cell(factors,lag,lag==48?I(down(last_cell),up(last_cell)):I(1.L));
        enclose(c.covariance,c.gain,5,bounds);
        enclose(c.native_linear,c.gain,5,native_bounds);
    }
    const auto first=cell(factors,0,I(1.L)),last=cell(factors,48,I(last_cell));
    std::array<I,3> two_ray{};
    for(int r=0;r<3;++r)
        two_ray[r]=(first.covariance[r][0]+last.covariance[r][0])/(first.gain[0]+last.gain[0]);
    const auto twomax=eigen_upper(two_ray[0],two_ray[1],two_ray[2]);
    const auto late_atom=eigen_upper(last.covariance[0][0]/last.gain[0],
        last.covariance[1][0]/last.gain[0],last.covariance[2][0]/last.gain[0]);
    const auto tail=(I(tail_bound(u))/I(bounds.min_gain2)).hi;
    // Use exact causal cubic model and separate source interpolation.
    // Any time dependence of the interpolation phase is covered by the
    // per-sample amplitude bounding independently of the actual fade.
    const auto source_extra=(I(1.75L)*source.projected(u)/root(I(bounds.min_gain2))).hi;
    const auto worst_with_src=square(root(I(up(bounds.op+tail)))+I(source_extra)).hi;
    const auto native_m4=3.L*1.272825019365L*square(square(lambda*I(1.000100012L)));
    const auto linearized_curvature=(.5L*root(native_m4)*u.moment2).hi;
    const auto native_error=(I(1.75L)*linearized_curvature/root(I(2.L)*native_bounds.min_gain2)).hi;
    const auto native_upper=square(root(I(native_bounds.op))+I(native_error)+I(source_extra)).hi;
    const auto nominal_clock_error=(1.75L*I(100.011e-6L)*tau*I(hz8(3))/8.L*
        (I(u.absolute_time)+I(maximum_lag)*u.coherent_l1/rate)/
        root(I(bounds.min_gain2))).hi;
    std::cout<<"projection="<<u.name<<" samples="<<u.count<<" controls="<<bounds.control_count
             <<" reference_min_gain2="<<bounds.min_gain2<<" max_eigen_upper="<<up(bounds.op+tail)
             <<" trace_upper="<<up(bounds.tr+tail)<<" frobenius_upper="<<up(bounds.frobenius+tail)
             <<" min_eigen_lower="<<bounds.certified_floor<<" gaussian_series_covariance_tail="<<tail
             <<" two_ray_eigen_lo="<<twomax.lo<<" two_ray_eigen_hi="<<up(twomax.hi+tail)
             <<" concrete_late_atom_eigen_lower="<<late_atom.lo
             <<" concrete_late_atom_over_two_ray_lower="<<(I(late_atom.lo)/I(up(twomax.hi+tail))).lo
             <<" ratio_to_two_ray_upper="<<(I(up(bounds.op+tail))/I(twomax.lo)).hi
             <<" src_conditional_rms_addition="<<source_extra<<" eigen_with_src_upper="<<worst_with_src
             <<" native_conditional_linear_eigen_upper="<<native_bounds.op
             <<" native_conditional_remainder_rms="<<native_error
             <<" native_conditional_eigen_with_src_upper="<<native_upper
             <<" coarse_uncompensated_local_clock_rms_addition="<<nominal_clock_error
             <<" old_unit_path_curvature_rms_only="<<linearized_curvature<<'\n';
}
}

int main() {
    // Floating point rounding mode and contraction are assumptions of the
    // directed interval arithmetic. Compile with the documented flags.
    std::cout<<std::setprecision(14);
    const datapump::audio::Resampler converter(rate,rate,true);
    const auto sr=converter.response_bound(3953.125,4046.875);
    if(!sr.bounded)throw std::runtime_error("missing native SRC response bound");
    const SourceEnvelope source(sr);
    std::cout<<"nominal_rate="<<rate<<" source_halo_seconds="<<sr.support_seconds
             <<" source_lag_moment_seconds="<<sr.absolute_lag_moment_seconds<<" source_l1="<<sr.l1_gain_bound
             <<" ideal_source_tone_error="<<sr.ideal_error_bound
             <<" maximum_continuous_src_transition_error="<<source.shape_max<<'\n';
    run(Observer("startup_f0",0,384,true),source);
    run(Observer("data_pure_core",192,1152,false),source);
    run(Observer("data_transition",0,1536,false),source);
}
