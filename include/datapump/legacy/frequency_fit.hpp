#pragma once

#include <array>
#include <cmath>
#include <optional>
#include <span>

namespace datapump::legacy::detail {

// A distinct RF may supply both a USB beat and a WWV modulation scale.
// This bound covers the whole preset catalog, including converter-only VLF.
inline constexpr unsigned frequency_reference_limit=32;
struct Beat {
    double dial_hz, nominal_hz, observed_hz;
    double weight=1.;
};
struct AudioScale {
    double sample_ppm;
    double weight=1.;
};
struct FrequencyFit {
    double sample_ppm, shift_ppm, rms_hz;
    unsigned pairs;
    // Sensitivity of each fitted coordinate to a unit beat error. These
    // describe the geometry, not a bound on propagation or thermal drift.
    double sample_ppm_per_hz,shift_ppm_per_hz;
};

// Positive errors mean a fast ADC and a high radio LO, respectively.
// observed = (nominal - dial * shift) / (1 + sample). Fit the linear
// coordinates intercept = -sample/(1+sample), slope = -shift/(1+sample).
// Each pair's weight is its squared determinant times both row weights.
// This is exactly weighted least squares on the original observations.
// Shared pairs never supply extra independent votes or degrees of freedom.
inline std::optional<FrequencyFit> fit_frequencies(std::span<const Beat> beats,
                                                   std::span<const AudioScale> scales={}) noexcept {
    if(beats.empty()||beats.size()>frequency_reference_limit||
       scales.size()>frequency_reference_limit-beats.size())return {};
    std::array<Beat,frequency_reference_limit> rows{};
    unsigned count=0;
    for(const auto& b:beats) {
        if(!std::isfinite(b.dial_hz)||!std::isfinite(b.nominal_hz)||!std::isfinite(b.observed_hz)||
           b.dial_hz<10000||b.dial_hz>30000000||b.nominal_hz<100||b.nominal_hz>3500||
           std::abs(b.observed_hz-b.nominal_hz)>25.)return {};
        rows[count++]=b;
    }
    // Express a scale measurement as a 1 kHz beat with no RF error.
    // Equal weight corresponds to roughly 5 ppm audio or 5 mHz carrier.
    for(const auto& s:scales) {
        if(!std::isfinite(s.sample_ppm)||std::abs(s.sample_ppm)>200.)return {};
        rows[count++]={0.,1000.,1000./(1.+s.sample_ppm*1e-6),s.weight};
    }
    double nn=0.,dd=0.,total=0.,offset=0.,gradient=0.;
    unsigned pairs=0;
    for(unsigned i=0;i<count;++i) {
        const auto [d,n,f,w]=rows[i];
        if(!(w>0.&&w<=1.))return {};
        nn+=w*n*n;
        dd+=w*d*d;
        for(unsigned j=0;j<i;++j) {
            const auto [dj,nj,fj,wj]=rows[j];
            const double det=n*dj-nj*d;
            if(det==0.)continue;
            // Cancel the division by det before accumulating. A close
            // pair contributes little without forming a huge point estimate.
            const double factor=w*wj*det;
            total+=factor*det;
            offset+=factor*((f-n)*dj-(fj-nj)*d);
            gradient+=factor*(n*(fj-nj)-nj*(f-n));
            ++pairs;
        }
    }
    // Engineering geometry screen, not a measured confidence interval.
    constexpr double noise=.005;
    if(!(total>0.)||noise*std::sqrt(nn/total)>2e-6||noise*std::sqrt(dd/total)>50e-6)return {};
    const double slope=gradient/total,intercept=offset/total,scale=1.+intercept;
    if(!(scale>0.))return {};
    const double sample=-1e6*intercept/scale,shift=-1e6*slope/scale;
    if(!std::isfinite(sample)||!std::isfinite(shift)||std::abs(sample)>200.||std::abs(shift)>20.)return {};
    for(const auto& s:scales)if(std::abs(sample-s.sample_ppm)>25.)return {};
    double sum=0.;
    for(const auto& b:beats) {
        const double error=b.observed_hz-(b.nominal_hz*scale+b.dial_hz*slope);
        if(std::abs(error)>6*noise)return {};
        sum+=error*error;
    }
    // Keep these checks unweighted. Even a low-weight selected reference
    // must be compatible, and audio rows cannot dilute RF scatter.
    const double rms=std::sqrt(sum/beats.size());
    if(rms>3*noise)return {};
    return FrequencyFit{sample,shift,rms,pairs,1e6*std::sqrt(dd/total),1e6*std::sqrt(nn/total)};
}
} // namespace datapump::legacy::detail
