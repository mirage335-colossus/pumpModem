// Theoretical finite-Hann response and overlapping Gaussian-noise correlation.
// Assumptions and applicability are in 12-window-selectivity.md.
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <vector>

int main() {
    constexpr double rate=8000;
    constexpr unsigned hop=40;
    std::cout<<std::fixed<<std::setprecision(10);
    std::cout<<"frame_ms,hop_ms,complex_correlation_magnitude,power_correlation,response_95_dB,response_150_dB\n";
    double short_variance=0, long_variance=0;
    for(unsigned shape:{0U,1U,2U}) {
        const unsigned count=shape?160U:80U;
        std::vector<double> w(count);
        double sum=0,energy=0,overlap=0;
        for(unsigned n=0;n<count;++n) {
            if(shape<2)w[n]=.5-.5*std::cos(2*std::numbers::pi*n/(count-1));
            else for(unsigned i=0;i<3;++i) {
                if(n<i*hop||n-i*hop>=80)continue;
                const double h=.5-.5*std::cos(2*std::numbers::pi*(n-i*hop)/79);
                w[n]+=(i==1?1.:.5)*h;
            }
            sum+=w[n];energy+=w[n]*w[n];
        }
        for(unsigned n=0;n+hop<count;++n)overlap+=w[n]*w[n+hop];
        const double rho=overlap/energy;
        const double variance=energy/(count*count);
        if(count==80)short_variance=variance;
        else if(shape==1)long_variance=variance;
        const auto response=[&](double hz) {
            std::complex<double> z{};
            for(unsigned n=0;n<count;++n)
                z+=w[n]*std::polar(1.,2*std::numbers::pi*hz*n/rate);
            return 10*std::log10(std::norm(z)/(sum*sum));
        };
        if(shape==2)std::cout<<"three_hop_composite,";
        std::cout<<1000*count/rate<<','<<1000*hop/rate<<','<<rho<<','
                 <<rho*rho<<','<<response(95)<<','<<response(150)<<'\n';
    }
    std::cout<<"noise_variance_ratio_normalized_by_sample_count,"<<short_variance/long_variance<<'\n';
    std::cout<<"independent_two_reference_tail_at_ratio_4,"<<std::pow(1.+4./2,-2)<<'\n';
    const double lower_mean=1./4+1./3;
    const double middle_mean=lower_mean+1./4;
    std::cout<<"four_reference_lower_median_mean,"<<lower_mean<<'\n';
    std::cout<<"four_reference_lower_median_mean_normalization,"<<1/lower_mean<<'\n';
    std::cout<<"four_reference_middle_pair_mean,"<<middle_mean<<'\n';
    std::cout<<"four_reference_middle_pair_mean_normalization,"<<1/middle_mean<<'\n';
    const double third=1./6+1./5+1./4;
    const double fourth=third+1./3;
    std::cout<<"six_reference_middle_sum_mean,"<<third+fourth<<'\n';
    std::cout<<"six_reference_sum_scale_with_margin,"<<1.5/(third+fourth)<<'\n';
}
