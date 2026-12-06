// Theoretical Blackman-windowed notch from the HF Best 64-QAM holdout.
// The last three columns are whole-spectrum tail power relative to unity,
// in-band summed tail power relative to the full filter, and the largest
// per-tone tail/full-filter ratio where the full filter magnitude exceeds .1.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

int main() {
    constexpr unsigned center=4096;
    constexpr unsigned transform=8192;
    constexpr unsigned sample_rate=48000;
    constexpr auto pi=std::numbers::pi;
    constexpr double low=1766.48648281116/sample_rate;
    constexpr double high=1913.20101718884/sample_rate;
    const auto tap=[](unsigned lag) {
        if(!lag)return 1.-2.*(high-low);
        const auto x=pi*lag/center;
        const auto window=.42+.5*std::cos(x)+.08*std::cos(2.*x);
        return -window*(std::sin(2.*pi*high*lag)-std::sin(2.*pi*low*lag))/(pi*lag);
    };
    for(const auto stride:{2U,4U}) {
        const auto aperture=transform/(2*stride);
        double whole_tail=0,subband_tail=0,subband_through=0,subband_max=0;
        for(unsigned lag=aperture+1;lag<=center;++lag)whole_tail+=2.*tap(lag)*tap(lag);
        for(unsigned bin=52;bin<=460;++bin) {
            double response=tap(0),residual=0;
            for(unsigned lag=1;lag<=center;++lag) {
                const auto contribution=2.*tap(lag)*std::cos(2.*pi*bin*lag/transform);
                response+=contribution;
                if(lag>aperture)residual+=contribution;
            }
            subband_tail+=residual*residual;
            subband_through+=response*response;
            if(std::abs(response)>0.1)subband_max=std::max(subband_max,residual*residual/(response*response));
        }
        std::printf("%u %u %.3f %.3f %.3f\n",stride,aperture,10.*std::log10(whole_tail),10.*std::log10(subband_tail/subband_through),10.*std::log10(subband_max));
    }
}
