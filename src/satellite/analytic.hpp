#pragma once

#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>

namespace datapump::satellite::detail {
// Shared positive-frequency representation for continuous receive mixers.
inline constexpr int hilbert_delay = 31;
class Analytic {
    std::array<float,63> ring_{};
    std::array<float,32> h_{};
    int count_=0;
    std::int64_t total_=0;
public:
    Analytic() {
        for(int k=1;k<=hilbert_delay;k+=2)
            h_[k]=static_cast<float>(2./(std::numbers::pi*k)*(.54+.46*std::cos(std::numbers::pi*k/32)));
    }
    void reset(){ring_.fill(0);count_=0;total_=0;}
    bool push(float x,std::complex<float>& result) {
        ring_[static_cast<std::size_t>(total_%63)]=x;++total_;
        if(count_<63)++count_;
        if(count_<63)return false;
        auto age=[&](int n){return ring_[static_cast<std::size_t>((total_-1-n)%63)];};
        float q=0;
        for(int k=1;k<=hilbert_delay;k+=2)q+=h_[k]*(age(hilbert_delay+k)-age(hilbert_delay-k));
        result={age(hilbert_delay),q};
        return true;
    }
};
}
