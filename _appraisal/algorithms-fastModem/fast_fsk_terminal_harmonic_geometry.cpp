// Nominal aperture and continuous native delay calculation. This tool
// never sends or decodes the proposed longer harmonic marker bank.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <vector>

namespace {
using Real=long double;
using Z=std::complex<Real>;
using Row=std::vector<Real>;
using Plane=std::array<Row,2>;
constexpr Real pi=std::numbers::pi_v<Real>;
constexpr Real rate=48000.L,period=1536.L,center=(period-1.L)/2.L;
constexpr unsigned width=1280,first=128,peak_grid=8192;
constexpr Real carrier=4000.L,delay_middle=.0005005L,clock=100.0261e-6L;
constexpr Real marker_peak=1.2249L;

Real inner(const Row& a,const Row& b) {
    Real sum{};
    for(unsigned j=0;j<a.size();++j)sum+=a[j]*b[j];
    return sum;
}

Real norm(const Plane& rows) {
    const auto a=inner(rows[0],rows[0]),b=inner(rows[1],rows[1]),c=inner(rows[0],rows[1]);
    return std::sqrt(.5L*(a+b+std::hypot(a-b,2.L*c)));
}

struct Bank {
    std::vector<Real> offsets,sign;
    Real unscaled_peak{},level{};
};

Bank marker(unsigned count) {
    Bank out;
    for(int j=-static_cast<int>(count/2);j<=static_cast<int>(count/2);++j)
        if(j)out.offsets.push_back(125.L*j);
    std::vector<std::vector<Z>> angles(peak_grid,std::vector<Z>(count));
    for(unsigned j=0;j<peak_grid;++j)for(unsigned k=0;k<count;++k)
        angles[j][k]=std::polar(1.L,2.L*pi*j*out.offsets[k]/(125.L*peak_grid));
    Real slope{};
    for(const auto f:out.offsets)slope+=std::abs(f)/125.L;
    out.unscaled_peak=std::numeric_limits<Real>::infinity();
    for(unsigned word=0;word<(1U<<(count-1));++word) {
        std::vector<Real> sign(count,1.L);
        for(unsigned k=1;k<count;++k)if(word&(1U<<(k-1)))sign[k]=-1.L;
        Real energy{};
        for(const auto& sample:angles) {
            Z value{};
            for(unsigned k=0;k<count;++k)value+=sign[k]*sample[k];
            energy=std::max(energy,std::norm(value));
        }
        const auto peak=std::sqrt(energy)+slope*pi/peak_grid+1.e-12L;
        if(peak<out.unscaled_peak) {
            out.unscaled_peak=peak;
            out.sign=std::move(sign);
        }
    }
    out.level=marker_peak/out.unscaled_peak;
    return out;
}

std::vector<Real> interpolation(const Bank& bank,Real legal) {
    const auto n=bank.offsets.size();
    std::vector<Real> weights(n,1.L);
    for(unsigned i=0;i<n;++i)for(unsigned j=0;j<n;++j)
        if(i!=j)weights[i]*=(legal-bank.offsets[j])/(bank.offsets[i]-bank.offsets[j]);
    return weights;
}

Real native_remainder(const Bank& bank,Real legal,const std::vector<Real>& weights) {
    constexpr unsigned support=50;
    std::array<Z,support+1> atom;
    for(unsigned j=0;j<=support;++j) {
        const auto t=j/rate-delay_middle;
        auto r=std::polar(1.L,-2.L*pi*legal*t);
        for(unsigned k=0;k<weights.size();++k)r-=weights[k]*std::polar(1.L,-2.L*pi*bank.offsets[k]*t);
        atom[j]=std::polar(1.L,-2.L*pi*carrier*t)*r;
    }
    const auto step=[&](unsigned first_lag,Real u) {
        Z sum{};
        for(unsigned j=0;j<4;++j) {
            auto c=1.L;
            for(unsigned k=0;k<4;++k)if(j!=k)c*=(u-k)/(Real(j)-k);
            sum+=c*atom[first_lag+j];
        }
        return sum;
    };
    const auto n=weights.size();
    const auto maximum_t=std::max(delay_middle,support/rate/(1.L-clock)-delay_middle);
    auto product=1.L;
    for(unsigned j=0;j<n;++j)product*=2.L*pi*std::abs(legal-bank.offsets[j])/(j+1.L);
    const auto derivative=product*(n*std::pow(maximum_t,n-1)+
        2.L*pi*(carrier+bank.offsets.back())*std::pow(maximum_t,n));
    const auto clock_charge=derivative*support/rate*clock/(1.L-clock);
    auto epsilon=0.L;
    for(unsigned cell=0;cell+2<=support;++cell) {
        const auto first_lag=cell?cell-1:0;
        const auto u=cell?1.L:0.L;
        const auto l1=cell?1.25L:1.631131L;
        const auto b0=step(first_lag,u),b3=step(first_lag,u+1.L);
        const auto a=27.L*step(first_lag,u+1.L/3.L)-8.L*b0-b3;
        const auto b=27.L*step(first_lag,u+2.L/3.L)-b0-8.L*b3;
        for(const auto z:{b0,(2.L*a-b)/18.L,(2.L*b-a)/18.L,b3})
            epsilon=std::max(epsilon,std::abs(z)+l1*clock_charge);
    }
    return epsilon+1.e-12L;
}

bool aperture(const Bank& bank,Real legal,Real measured_power) {
    const auto markers=bank.offsets.size();
    const auto fields=markers+1;
    const auto columns=4*fields;
    std::vector<Row> basis(columns,Row(width));
    for(unsigned j=0;j<columns;++j) {
        const auto field=(j/2)%fields;
        const auto frequency=carrier+(field<markers?bank.offsets[field]:legal);
        const auto amplitude=field<markers?bank.level:1.L;
        for(unsigned i=0;i<width;++i) {
            const auto t=(first+i-center)/rate;
            const auto angle=2.L*pi*frequency*t;
            basis[j][i]=amplitude*(j%2?-std::sin(angle):std::cos(angle))*(j>=2*fields?t*rate/period:1.L);
        }
    }
    std::vector<Row> system(columns,Row(2*columns));
    Real gram_norm{};
    for(unsigned j=0;j<columns;++j) {
        system[j][columns+j]=1.L;
        Real row_abs{};
        for(unsigned k=0;k<columns;++k) {
            system[j][k]=inner(basis[j],basis[k]);
            row_abs+=std::abs(system[j][k]);
        }
        gram_norm=std::max(gram_norm,row_abs);
    }
    for(unsigned j=0;j<columns;++j) {
        auto pivot=j;
        for(unsigned k=j+1;k<columns;++k)if(std::abs(system[k][j])>std::abs(system[pivot][j]))pivot=k;
        std::swap(system[j],system[pivot]);
        const auto x=system[j][j];
        if(!(std::abs(x)>1.e-10L))return false;
        for(auto& y:system[j])y/=x;
        for(unsigned k=0;k<columns;++k)if(k!=j) {
            const auto y=system[k][j];
            for(unsigned i=0;i<2*columns;++i)system[k][i]-=y*system[j][i];
        }
    }
    Real gram_inverse_norm{};
    for(const auto& row:system) {
        Real sum{};
        for(unsigned j=columns;j<row.size();++j)sum+=std::abs(row[j]);
        gram_inverse_norm=std::max(gram_inverse_norm,sum);
    }
    std::vector<Plane> fitted(fields,Plane{Row(width),Row(width)});
    Real defect{};
    for(unsigned j=0;j<2*fields;++j) {
        auto& row=fitted[j/2][j%2];
        for(unsigned k=0;k<columns;++k)for(unsigned i=0;i<width;++i)row[i]+=system[j][columns+k]*basis[k][i];
        for(unsigned k=0;k<columns;++k)defect=std::max(defect,std::abs(inner(row,basis[k])-(j==k?1.L:0.L)));
    }
    const auto weights=interpolation(bank,legal);
    Plane combined{Row(width),Row(width)};
    Real weight_l1{},epoch_factor{};
    for(unsigned j=0;j<markers;++j) {
        const auto phase=std::polar(1.L,2.L*pi*bank.offsets[j]*(delay_middle-center/rate));
        const auto c=weights[j]*bank.sign[j]*phase;
        weight_l1+=std::abs(c);
        epoch_factor+=std::abs(c)*2.L*pi*std::abs(bank.offsets[j])*(1.L+center*clock)/rate;
        for(unsigned k=0;k<width;++k) {
            const auto z=c*Z(fitted[j][0][k],fitted[j][1][k]);
            combined[0][k]+=z.real();
            combined[1][k]+=z.imag();
        }
    }
    const auto epsilon=native_remainder(bank,legal,weights);
    constexpr auto alpha=1.e-11L,variance=.000763L;
    const auto shared_tail=std::sqrt(-2.L*std::log(alpha)*variance);
    std::cout<<"markers="<<markers<<" legal_hz="<<carrier+legal<<" gram_cond_inf="<<gram_norm*gram_inverse_norm
        <<" worst_dual_defect="<<defect<<" fit_l1="<<weight_l1<<" epoch_factor="<<epoch_factor
        <<" joint_white_tail="<<shared_tail*norm(combined)<<" legal_white_tail="<<shared_tail*norm(fitted.back())
        <<" cubic_epsilon="<<epsilon<<" P_loss="<<epsilon*std::sqrt(-std::log(alpha)*measured_power)<<'\n';
    return defect<1.e-8L;
}
}

int main() {
    std::cout<<std::setprecision(10);
    bool checked=true;
    for(const auto count:{4U,6U,8U}) {
        const auto bank=marker(count);
        std::cout<<"markers="<<count<<" times_grid="<<peak_grid<<" peak_upper_unscaled="<<bank.unscaled_peak
            <<" normalized_line_amplitude="<<bank.level<<" total_analytic_rms="<<bank.level*std::sqrt(Real(count))<<" phases=";
        for(const auto sign:bank.sign)std::cout<<(sign>0?'+':'-');
        std::cout<<'\n';
        for(const auto legal:{-46.875L,-15.625L,15.625L,46.875L})checked&=aperture(bank,legal,3319.534278L);
    }
    return checked?0:1;
}
