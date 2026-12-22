// Theoretical reference for one-way-link-margin.md. ITU-R P.2109-2,
// Annex 1 equations 1-10 and table 1. This is a population comparison,
// independent of the operating code's operator-entered fixed loss.
#include <cmath>
#include <cstdio>
#include <initializer_list>

struct Coefficients {double r,s,t,u,v,w,x,y,z;};
double entry_db(Coefficients c,double ghz,double elevation,double quantile) {
    const double f=std::log10(ghz);
    const double a=c.r+c.s*f+c.t*f*f+.212*std::abs(elevation)+quantile*(c.u+c.v*f);
    const double b=c.w+c.x*f+quantile*(c.y+c.z*f);
    return 10*std::log10(std::pow(10.,a/10)+std::pow(10.,b/10)+std::pow(10.,-.3));
}
int main() {
    constexpr Coefficients ordinary{12.64,3.72,.96,9.6,2.,9.1,-3.,4.5,-2.};
    constexpr Coefficients insulated{28.19,-3.,8.48,13.5,3.8,27.8,-2.9,9.4,-2.1};
    constexpr double p90=1.2815515655446004; // standard normal 90th percentile
    std::puts("MHz elevation-deg  traditional-p50/p90-dB  thermally-efficient-p50/p90-dB");
    for(double f:{.145865,.43564})for(double e:{10.,30.,60.,90.}) {
        std::printf("%.3f %2.0f",1000*f,e);
        for(auto c:{ordinary,insulated})
            std::printf("  %4.1f / %4.1f",entry_db(c,f,e,0),entry_db(c,f,e,p90));
        std::puts("");
    }
}
