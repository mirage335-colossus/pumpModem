// Theoretical normalized two-ray transfer bound for a periodic FSK terminator.
// It applies to simultaneous samples of a linear two-ray response with fixed
// differential delay D <= 1 ms. It does not bound native estimation error,
// oscillator variation, transfer between observation times or arbitrary rays.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <vector>

namespace {
using Real=long double;
constexpr Real pi=std::numbers::pi_v<Real>;
constexpr Real spacing=31.25L;
constexpr Real max_delay=.001L;
constexpr unsigned delay_intervals=50000;
constexpr int maximum_bin=36;
constexpr int smallest_reference_bin=8;

Real sinc(Real x) {
    // |x| < 7.1, and the first omitted term is below 4e-23. The
    // remaining terms decrease in magnitude and alternate.
    auto term=1.L;
    auto sum=term;
    for(unsigned k=1;k<=24;++k) {
        term*=-(x*x)/((2*k)*(2*k+1));
        sum+=term;
    }
    return sum;
}

std::array<Real,2*maximum_bin+1> pair_distribution() {
    std::vector<int> bins;
    for(int k=-maximum_bin;k<=maximum_bin;++k)
        if(std::abs(k)>=smallest_reference_bin)bins.push_back(k);
    std::array<Real,2*maximum_bin+1> probability{};
    const auto scale=1.L/(bins.size()*bins.size());
    for(const auto first:bins)
        for(const auto second:bins)
            probability[std::abs(first-second)]+=scale;
    return probability;
}
}

int main() {
    const auto probability=pair_distribution();
    // R_d(f) = (exp(-2*pi*i*f*d)-1)/d, with its continuous d=0 limit.
    // Var(R_d) is the mean of 2*(pi*df)^2*sinc(pi*df*d)^2 over pairs.
    // sinc(x)=integral cos(tx)dt over t in [0,1], so the derivative of
    // sinc(x)^2 has magnitude at most one, including across its zeros.
    Real derivative_upper=0.L,max_energy=0.L;
    std::array<Real,probability.size()> weights{};
    for(std::size_t k=1;k<probability.size();++k) {
        const auto angular=pi*spacing*k;
        weights[k]=2.L*probability[k]*angular*angular;
        derivative_upper+=weights[k]*angular;
        max_energy+=weights[k];
    }
    const auto step=max_delay/delay_intervals;
    auto minimum=std::numeric_limits<Real>::infinity();
    unsigned location=0;
    for(unsigned cell=0;cell<delay_intervals;++cell) {
        const auto delay=step*(cell+.5L);
        Real energy=0.L;
        for(std::size_t k=1;k<weights.size();++k) {
            if(weights[k]==0.L)continue;
            const auto value=sinc(pi*spacing*k*delay);
            energy+=weights[k]*value*value;
        }
        if(energy<minimum){minimum=energy;location=cell;}
    }
    // The sum of absolute Taylor terms is below exp(8). Charge its
    // recurrence, the rounded grids and constants, and the weighted sums.
    // The calculation assumes round-to-nearest binary64 or wider.
    const auto allowance=(1.e7L*std::numeric_limits<Real>::epsilon()+1.e-20L)*max_energy;
    const auto continuous_lower=minimum-.5L*step*derivative_upper-allowance;
    const auto published_lower=std::floor(continuous_lower/1000.L)*1000.L;
    if(!(published_lower>0.L))return 1;
    std::cout<<std::setprecision(12)
        <<"spacing_hz="<<spacing<<" reference_abs_bins="<<smallest_reference_bin
        <<".."<<maximum_bin<<" maximum_delay_s="<<max_delay<<'\n'
        <<"cells="<<delay_intervals<<" sampled_minimum="<<minimum
        <<" sampled_minimum_cell="<<location
        <<" derivative_allowance="<<.5L*step*derivative_upper
        <<" arithmetic_allowance="<<allowance<<'\n'
        <<"continuous_variance_lower="<<continuous_lower
        <<" published_variance_lower="<<published_lower<<'\n';
    for(const auto offset:{spacing/2.L,3.L*spacing/2.L}) {
        // Derivative of the dephased response u+v R_d(f) has magnitude
        // 2*pi*|v|. Also E[|u+v R_d(f)|^2] >= Var(R_d)*|v|^2.
        std::cout<<"neighbor_distance_hz="<<offset
            <<" transfer_change_per_outer_rms_upper="<<2.L*pi*offset/std::sqrt(published_lower)<<'\n';
    }
}
