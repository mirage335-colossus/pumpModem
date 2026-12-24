#pragma once

#include <algorithm>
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
    // Additional RF uncertainty from uncertainty in an independently
    // measured baseband scale. Zero for the ordinary two-clock fit.
    double shift_scale_error_ppm=0.;
};
enum class FitIssue { none,geometry,sample_limit,shift_limit,scale_conflict,scatter };
struct FitDiagnostic {
    FitIssue issue{};
    double value=0;
};
inline bool valid_beat(const Beat& b) noexcept {
    return std::isfinite(b.dial_hz)&&std::isfinite(b.nominal_hz)&&std::isfinite(b.observed_hz)&&
           b.dial_hz>=10000&&b.dial_hz<=30000000&&b.nominal_hz>=100&&b.nominal_hz<=3500&&
           std::abs(b.observed_hz-b.nominal_hz)<=25.&&b.weight>0.&&b.weight<=1.;
}

struct ShiftRange { double low_ppm,high_ppm; };

// Project the common two-clock model onto just the RF axis. For observed
// beat F, nominal N, dial D and error allowance e, the audio error a in
// ppm must lie in [1e6*(N-F ± e)/F] - (D/F)*b at RF error b in ppm.
// One a must work for every beat. Each lower edge must be below every
// upper edge, including those from the supported sample-clock range.
inline std::optional<ShiftRange> shift_range(std::span<const Beat> beats,double tolerance_hz,
                                             double sample_limit_ppm=200.) noexcept {
    if(beats.size()<2||beats.size()>frequency_reference_limit||!(tolerance_hz>0.&&tolerance_hz<=.5)||
       !(sample_limit_ppm>0.&&sample_limit_ppm<=200.))return {};
    struct Band {double lo,hi,k;};
    std::array<Band,frequency_reference_limit+1> bands{};
    bands[0]={-sample_limit_ppm,sample_limit_ppm,0.};
    unsigned n=1;
    bool distinct=false;
    for(const auto& b:beats) {
        if(!valid_beat(b))return {};
        distinct|=b.dial_hz!=beats.front().dial_hz;
        const double factor=1e6/b.observed_hz,delta=b.nominal_hz-b.observed_hz;
        bands[n++]={(delta-tolerance_hz)*factor,(delta+tolerance_hz)*factor,b.dial_hz/b.observed_hz};
    }
    if(!distinct)return {};
    ShiftRange range{-20.,20.};
    for(unsigned i=0;i<n;++i)for(unsigned j=0;j<n;++j) {
        const double diff=bands[j].k-bands[i].k,limit=bands[j].hi-bands[i].lo;
        if(diff>0)range.high_ppm=std::min(range.high_ppm,limit/diff);
        else if(diff<0)range.low_ppm=std::max(range.low_ppm,limit/diff);
        else if(limit<0)return {};
        if(range.low_ppm>range.high_ppm)return {};
    }
    return range;
}

// Positive errors mean a fast ADC and a high radio LO, respectively.
// observed = (nominal - dial * shift) / (1 + sample). Fit the linear
// coordinates intercept = -sample/(1+sample), slope = -shift/(1+sample).
// Each pair's weight is its squared determinant times both row weights.
// This is exactly weighted least squares on the original observations.
// Shared pairs never supply extra independent votes or degrees of freedom.
inline std::optional<FrequencyFit> fit_frequencies(std::span<const Beat> beats,
                                                   std::span<const AudioScale> scales={},
                                                   FitDiagnostic* diagnostic=nullptr) noexcept {
    if(diagnostic)*diagnostic={};
    const auto reject=[&](FitIssue issue,double value=0.) {
        if(diagnostic)*diagnostic={issue,value};
        return std::nullopt;
    };
    if(beats.empty()||beats.size()>frequency_reference_limit||
       scales.size()>frequency_reference_limit-beats.size())return {};
    std::array<Beat,frequency_reference_limit> rows{};
    unsigned count=0;
    for(const auto& b:beats) {
        if(!valid_beat(b))return {};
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
    if(!(total>0.)||noise*std::sqrt(nn/total)>2e-6||noise*std::sqrt(dd/total)>50e-6)
        return reject(FitIssue::geometry);
    const double slope=gradient/total,intercept=offset/total,scale=1.+intercept;
    if(!(scale>0.))return {};
    const double sample=-1e6*intercept/scale,shift=-1e6*slope/scale;
    if(!std::isfinite(sample)||!std::isfinite(shift))return {};
    if(std::abs(sample)>200.)return reject(FitIssue::sample_limit,sample);
    if(std::abs(shift)>20.)return reject(FitIssue::shift_limit,shift);
    for(const auto& s:scales)if(std::abs(sample-s.sample_ppm)>25.)return reject(FitIssue::scale_conflict);
    double sum=0.;
    for(const auto& b:beats) {
        const double error=b.observed_hz-(b.nominal_hz*scale+b.dial_hz*slope);
        if(std::abs(error)>6*noise)return reject(FitIssue::scatter,std::abs(error));
        sum+=error*error;
    }
    // Keep these checks unweighted. Even a low-weight selected reference
    // must be compatible, and audio rows cannot dilute RF scatter.
    const double rms=std::sqrt(sum/beats.size());
    if(rms>3*noise)return reject(FitIssue::scatter,rms);
    return FrequencyFit{sample,shift,rms,pairs,1e6*std::sqrt(dd/total),1e6*std::sqrt(nn/total)};
}

// Estimate RF oscillator error after a direct modulation-spacing measurement
// has independently fixed the receiver sample scale. This prevents a
// propagation-biased carrier intercept from pulling the audio correction.
// The scale uncertainty is propagated into the RF result separately from the
// carrier residual. These allowances are not confidence intervals.
inline std::optional<FrequencyFit> fit_with_scale(std::span<const Beat> beats,
                                                  double sample_ppm,double sample_error_ppm,
                                                  FitDiagnostic* diagnostic=nullptr) noexcept {
    if(diagnostic)*diagnostic={};
    const auto reject=[&](FitIssue issue,double value=0.) {
        if(diagnostic)*diagnostic={issue,value};
        return std::optional<FrequencyFit>{};
    };
    if(beats.empty()||beats.size()>frequency_reference_limit)return {};
    if(!std::isfinite(sample_ppm)||std::abs(sample_ppm)>200.)
        return reject(FitIssue::sample_limit,sample_ppm);
    if(!std::isfinite(sample_error_ppm)||!(sample_error_ppm>0.)||sample_error_ppm>200.)
        return reject(FitIssue::scale_conflict,sample_error_ppm);
    const double scale=1.+sample_ppm*1e-6;
    double den=0.,num=0.,sample_derivative_num=0.;
    for(const auto& b:beats) {
        if(!valid_beat(b))return {};
        const double d=b.dial_hz,f=b.observed_hz,w=b.weight;
        den+=w*d*d;
        num+=w*d*(b.nominal_hz-f*scale);
        sample_derivative_num+=w*d*f;
    }
    if(!(den>0.)||!std::isfinite(den)||!std::isfinite(num))return reject(FitIssue::geometry);
    const double shift=1e6*num/den;
    if(!std::isfinite(shift))return reject(FitIssue::geometry);
    if(std::abs(shift)>20.)return reject(FitIssue::shift_limit,shift);
    double sum=0.,maximum=0.;
    for(const auto& b:beats) {
        const double predicted=(b.nominal_hz-b.dial_hz*shift*1e-6)/scale;
        const double residual=b.observed_hz-predicted;
        maximum=std::max(maximum,std::abs(residual));
        sum+=residual*residual;
    }
    const double rms=std::sqrt(sum/beats.size());
    if(maximum>.030)return reject(FitIssue::scatter,maximum);
    if(rms>.015)return reject(FitIssue::scatter,rms);
    const double derivative=scale*1e6/std::sqrt(den);
    const double scale_error=std::abs(sample_derivative_num/den)*sample_error_ppm;
    if(!std::isfinite(derivative)||!std::isfinite(scale_error))return reject(FitIssue::geometry);
    return FrequencyFit{sample_ppm,shift,rms,0,0.,derivative,scale_error};
}
} // namespace datapump::legacy::detail
