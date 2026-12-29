// Offline timing hypothesis only. Resample a recorded stream before projection.
// The input sample coordinate is output_index * ratio. Keep sample zero fixed.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <type_traits>
#include <vector>
template<typename T>
void rescale_capture(std::vector<T>& data, double ratio) {
    constexpr int phases=1024, radius=32;
    std::vector<std::array<float,2*radius>> filter(phases);
    for(int p=0;p<phases;++p) {
        double sum=0;
        for(int j=1-radius;j<=radius;++j) {
            double u=std::numbers::pi*(j-double(p)/phases);
            double v=(u==0 ? 1. : std::sin(u)/u)*(.5+.5*std::cos(u/radius));
            sum+=v;
            filter[p][j+radius-1]=float(v);
        }
        for(auto& x:filter[p]) x/=float(sum);
    }
    std::vector<T> result(static_cast<std::size_t>(data.size()/ratio));
    using Accum=std::conditional_t<std::is_integral_v<T>,float,T>;
    for(std::size_t i=0;i<result.size();++i) {
        auto k=std::llround(i*ratio*phases);
        auto n=k/phases;
        auto& coefficients=filter[k%phases];
        Accum sum{};
        const int lo=std::max<long long>(1-radius,-n);
        const int hi=std::min<long long>(radius,static_cast<long long>(data.size())-1-n);
        for(int j=lo;j<=hi;++j) sum+=data[n+j]*coefficients[j+radius-1];
        if constexpr(std::is_integral_v<T>) result[i]=T(std::clamp(std::lround(sum),-32768L,32767L));
        else result[i]=sum;
    }
    data.swap(result);
}
