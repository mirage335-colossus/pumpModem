#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>

namespace datapump::legacy::detail {
// In-place radix-2 transform shared by the narrow activity screen and
// the explicit wide USB search. Callers choose the window and padding.
template<std::size_t fft_size>
void time_spectrum(std::array<std::complex<double>,fft_size>& a) noexcept {
    static_assert(fft_size>1&&(fft_size&(fft_size-1))==0);
    using C=std::complex<double>;
    for(unsigned i=1,j=0;i<fft_size;++i) {
        unsigned bit=fft_size>>1;
        for(;j&bit;bit>>=1)j^=bit;
        j^=bit;
        if(i<j)std::swap(a[i],a[j]);
    }
    for(unsigned len=2;len<=fft_size;len<<=1) {
        const C step=std::polar(1.,-2*std::numbers::pi/len);
        for(unsigned start=0;start<fft_size;start+=len) {
            C rot{1.,0.};
            for(unsigned j=0;j<len/2;++j) {
                const C u=a[start+j],v=a[start+j+len/2]*rot;
                a[start+j]=u+v;a[start+j+len/2]=u-v;rot*=step;
            }
        }
    }
}
}
