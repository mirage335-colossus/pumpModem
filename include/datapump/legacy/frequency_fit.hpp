#pragma once

#include <cmath>
#include <optional>
#include <span>

namespace datapump::legacy::detail {

// USB only. Undo any active receive correction before combining observations.
struct Beat {
    double dial_hz, nominal_hz, observed_hz;
};
struct FrequencyFit {
    double sample_ppm, shift_ppm, rms_hz;
};

// Positive errors mean a fast ADC and a high radio LO, respectively.
// observed = (nominal - dial * shift) / (1 + sample).
// This assumes both errors stay constant across the selected measurements.
// With exactly two independent beats the fit cannot detect a bad reference.
inline std::optional<FrequencyFit> fit_frequencies(std::span<const Beat> beats) noexcept {
    if(beats.size()<2||beats.size()>16)return {};
    // Regress (observed - nominal) / nominal against dial / nominal.
    // Weight by nominal^2 to minimize *Hz* residuals including every selection.
    double weight=0.,sx=0.,sy=0.;
    for(auto [d,n,f]:beats) {
        if(!std::isfinite(d)||!std::isfinite(n)||!std::isfinite(f)||
           d<10000||d>30000000||n<100||n>3500||std::abs(f-n)>25.)return {};
        weight+=n*n;
        sx+=d*n;
        sy+=(f-n)*n;
    }
    const double x=sx/weight,y=sy/weight;
    double xx=0.,xy=0.;
    for(auto [d,n,f]:beats) {
        const double dx=d-n*x;
        xx+=dx*dx;
        xy+=dx*(f-n-n*y);
    }
    // Reject weak separation before fitting. The engineering screen uses
    // 5 mHz independent errors to limit noise amplification in the slope
    // and intercept. It is not a bound on actual oscillator or path errors.
    constexpr double noise=.005;
    if(xx<=0.||noise/std::sqrt(xx)>2e-6||
       noise*std::sqrt(1./weight+x*x/xx)>50e-6)return {};
    const double slope=xy/xx,intercept=y-slope*x;
    const double scale=1.+intercept;
    if(scale<=0.)return {};
    const double sample=-1e6*intercept/scale,shift=-1e6*slope/scale;
    if(std::abs(sample)>200.||std::abs(shift)>20.)return {};
    double sum=0.;
    for(auto [d,n,f]:beats) {
        const double error=f-(n*scale+d*slope);
        if(std::abs(error)>6*noise)return {};
        sum+=error*error;
    }
    const double rms=std::sqrt(sum/beats.size());
    if(rms>3*noise)return {};
    return FrequencyFit{sample,shift,rms};
}
} // namespace datapump::legacy::detail
