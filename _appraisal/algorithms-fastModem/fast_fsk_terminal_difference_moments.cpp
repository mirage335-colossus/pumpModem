#include <array>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <numbers>

// Theoretical native-time result for ideal Gaussian Doppler with B = 2σ.
// The white-input and Brownian columns describe different disturbances.
// There is no receive success or finite converter claim in this calculation.
namespace {
using Real=long double;
constexpr Real period=.032L;

template<std::size_t Size>
void report(Real doppler,const std::array<int,Size>& coefficients) {
    constexpr std::size_t order=Size-1;
    const auto center=Real(coefficients[Size/2]);
    const auto normalized_width=std::numbers::pi_v<Real>*period*doppler;
    Real diffuse=0.L,white=0.L,brownian=0.L,tail=0.L;
    for(std::size_t i=0;i<Size;++i) {
        const auto weight=coefficients[i]/center;
        white+=weight*weight;
        tail-=weight;
        if(i+1<Size)brownian+=tail*tail;
        for(std::size_t j=0;j<Size;++j) {
            const auto displacement=Real(i)-Real(j);
            const auto argument=normalized_width*displacement;
            diffuse+=weight*(coefficients[j]/center)*std::exp(-argument*argument/2.L);
        }
    }
    // |2 sin(π f T)| ≤ |2π f T| and the Gaussian even moment give
    // this independent upper bound without subtracting near-equal terms.
    Real moment=1.L;
    for(std::size_t i=1;i<=order;++i)moment*=2*i-1;
    const auto upper=std::pow(normalized_width,order)*std::sqrt(moment)/center;
    std::cout<<"B_hz="<<doppler<<" order="<<order<<" diffuse_rms="<<std::sqrt(diffuse)
             <<" diffuse_rms_moment_upper="<<upper<<" white_rms="<<std::sqrt(white)
             <<" linear_brownian_rms_per_sqrt_step="<<std::sqrt(brownian)<<'\n';
}
}

int main() {
    std::cout<<std::setprecision(11);
    for(const auto doppler:{.5L,1.L,5.L,10.L}) {
        report(doppler,std::array{-1,2,-1});
        report(doppler,std::array{1,-4,6,-4,1});
    }
}
