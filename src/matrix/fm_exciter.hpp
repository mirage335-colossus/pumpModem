#pragma once

#include "datapump/matrix/fm.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

namespace datapump::matrix::detail {

// Map the ordinary keyed Matrix analytic phase to a bounded FM phase.
// Its positive first sideband must have the *same* phase as that Matrix
// tone after the voice relay. The grid is chosen by the common planner.
class FmExciter {
    static constexpr double tau = 2. * std::numbers::pi;
    static constexpr double rate = 48000.;
    static constexpr double drive = fm::deviation_hz - fm::access_deviation_hz;
    static constexpr double step = tau * drive / rate;
    static constexpr double phase_bound = 4.;
    static constexpr std::size_t context = 32;
    static_assert((context - 2) * step > 2 * phase_bound);
    static_assert(fm::translation_hz == -750. && fm::sideband_center_hz == 900. && drive == 2100.);

    // Fourier coefficients of normalized deviation, not phase. The first
    // pair is the optimized sinusoidal control. The other pairs are the
    // bounded asymmetric solution, with phase lead for the nominal relay.
    // Only synthesize harmonics inside its voice channel. Reproduce with
    // _ref/satellite/Astra-6.3/calculations/matrix-fm-sideband.cpp.
    struct Shape {
        double sine_re, sine_im;
        std::array<double,12> harmonics;
    };
    static constexpr Shape shapes[] = {
    {  0.2305007, -0.3312238, { 0.2401696, -0.3460301, -0.3273218,  0.0375286,  0.2453574,  0.0796211, -0.1234696, -0.0944285,  0.0251241,  0.0346683,  0.0127559,  0.0415083} }, // 400.0 Hz
    {  0.3212356, -0.3031149, { 0.3289546, -0.3151280, -0.3613927, -0.0088124,  0.2320836,  0.1140579, -0.0781338, -0.0793517, -0.0085271, -0.0381736} }, // 462.5 Hz
    {  0.4044082, -0.2709011, { 0.4102335, -0.2817842, -0.3899335, -0.0591783,  0.2137678,  0.1501987, -0.0306920, -0.0639169, -0.0463703, -0.0963639} }, // 525.0 Hz
    {  0.4818766, -0.2345696, { 0.4835331, -0.2402016, -0.3966037, -0.1138256,  0.1566916,  0.1610057,  0.0633310,  0.0274619} }, // 587.5 Hz
    {  0.5547180, -0.1941058, { 0.5500117, -0.2009390, -0.4075946, -0.1623303,  0.1257886,  0.1677184,  0.0946659,  0.1105676} }, // 650.0 Hz
    {  0.6235702, -0.1494932, { 0.6094371, -0.1702293, -0.3864140, -0.2035651, -0.0767330,  0.1021331} }, // 712.5 Hz
    {  0.6888081, -0.1007136, { 0.6702263, -0.1210992, -0.3830917, -0.2569597, -0.1363052,  0.0223573} }, // 775.0 Hz
    {  0.7506407, -0.0477468, { 0.7208431, -0.0641332, -0.3518408, -0.2808365, -0.1418269, -0.0412219} }, // 837.5 Hz
    {  0.8091680,  0.0094296, { 0.7649877, -0.0015419, -0.3141520, -0.2911331, -0.1358289, -0.0913159} }, // 900.0 Hz
    {  0.8644151,  0.0708399, { 0.7788640,  0.0264005, -0.1156800, -0.2635706} }, // 962.5 Hz
    {  0.9163542,  0.1365106, { 0.8167609,  0.0824285, -0.0583715, -0.2426683} }, // 1025.0 Hz
    {  0.9649191,  0.2064704, { 0.8528471,  0.1405358, -0.0083797, -0.2103049} }, // 1087.5 Hz
    {  0.9634709,  0.2678130, { 0.8869951,  0.2038822,  0.0375180, -0.1701501} }, // 1150.0 Hz
    {  0.9462594,  0.3234085, { 0.9197524,  0.2698300,  0.0730701, -0.1201663} }, // 1212.5 Hz
    {  0.9265026,  0.3762884, { 0.9188697,  0.3368640,  0.0661338, -0.0780685} }, // 1275.0 Hz
    {  0.9044178,  0.4266478, { 0.9064253,  0.3947226,  0.0530825, -0.0493442} }, // 1337.5 Hz
    {  0.8801858,  0.4746293, { 0.8801858,  0.4746293} }, // 1400.0 Hz
    {  0.8539631,  0.5203336, { 0.8539631,  0.5203336} }, // 1462.5 Hz
    {  0.8258918,  0.5638286, { 0.8258918,  0.5638286} }, // 1525.0 Hz
    {  0.7961061,  0.6051570, { 0.7961061,  0.6051570} }, // 1587.5 Hz
    {  0.7647371,  0.6443425, { 0.7647371,  0.6443425} }, // 1650.0 Hz
    {  0.7319159,  0.6813949, { 0.7319159,  0.6813949} }, // 1712.5 Hz
    {  0.6977763,  0.7163157, { 0.6977763,  0.7163157} }, // 1775.0 Hz
    {  0.6624555,  0.7491013, { 0.6624555,  0.7491013} }, // 1837.5 Hz
    {  0.6260948,  0.7797469, { 0.6260948,  0.7797469} }, // 1900.0 Hz
    {  0.5888396,  0.8082499, { 0.5888396,  0.8082499} }, // 1962.5 Hz
    {  0.5508383,  0.8346120, { 0.5508383,  0.8346120} }, // 2025.0 Hz
    {  0.5122415,  0.8588415, { 0.5122415,  0.8588415} }, // 2087.5 Hz
    {  0.4732006,  0.8809547, { 0.4732006,  0.8809547} }, // 2150.0 Hz
    {  0.4338663,  0.9009773, { 0.4338663,  0.9009773} }, // 2212.5 Hz
    {  0.3943865,  0.9189447, { 0.3943865,  0.9189447} }, // 2275.0 Hz
    {  0.3549050,  0.9349024, { 0.3549050,  0.9349024} }, // 2337.5 Hz
    };
    bool asymmetric_;
    bool compact_;
    std::vector<float> in_phase_, quadrature_;
    std::vector<double> phase_;

    double target(double theta, double hz) const {
        // Interpolation between adjacent lanes also covers the original
        // keyed glides. A convex blend preserves the peak drive constraint.
        const double index = std::clamp((hz - 400.) / 62.5, 0., double(std::size(shapes)-1));
        const auto lane = std::min(std::size_t(index), std::size(shapes)-2);
        const auto& a = shapes[lane];
        const auto& b = shapes[lane+1];
        const auto mix = [t=index-lane](double x,double y) { return x+t*(y-x); };
        const double c = std::cos(theta), s = std::sin(theta);
        double value = 0.;
        if (!asymmetric_) {
            value = mix(a.sine_re,b.sine_re)*s + mix(a.sine_im,b.sine_im)*c;
        } else {
            double x=c, y=s;
            for (unsigned i=0; i<a.harmonics.size(); i+=2) {
                const double re=mix(a.harmonics[i],b.harmonics[i]);
                const double im=mix(a.harmonics[i+1],b.harmonics[i+1]);
                if (re==0. && im==0.) break;
                value+=(re*y+im*x)/(1+i/2);
                const double next=x*c-y*s;
                y=x*s+y*c;
                x=next;
            }
        }
        // Low-frequency asymmetric peaks can clip on one polarity at
        // slightly high drive. The small resulting DC error integrates
        // into large keyed phase errors. Retain headroom where needed,
        // tapering back to full modulation near 1.18 kHz.
        if (compact_ && asymmetric_)
            value *= std::clamp(.93 + (hz-400.)*.00009, .93, 1.);
        return std::clamp(value * drive / std::max(400.,hz), -phase_bound, phase_bound);
    }

public:
    static constexpr std::size_t extra_frames = 2*context+1;
    explicit FmExciter(bool asymmetric = true, bool compact = true)
        : asymmetric_(asymmetric), compact_(compact) {}

    std::size_t render(const AudioWaveform& waveform, std::span<float> output,
                       std::size_t first_frame, float amplitude) {
        if (output.empty() || first_frame >= waveform.size_samples() ||
            !std::isfinite(amplitude) || amplitude < 0.f || amplitude > 1.f) return 0;
        const auto base=std::min(first_frame,context);
        const auto start=first_frame-base;
        const auto count=std::min(output.size(),waveform.size_samples()-first_frame);
        const auto size=std::min(count+base+context+1,waveform.size_samples()-start);
        in_phase_.resize(size);
        quadrature_.resize(size);
        phase_.assign(size,-tau/4);
        if (waveform.render(in_phase_,start)!=size ||
            waveform.render(quadrature_,start,phase_)!=size) return 0;
        // Each supported word spans an integral number of 250 Hz cycles.
        // Keep the phase small even at very late random-access callbacks.
        const auto translation = compact_ ? fm::translation_hz : fm::full_grid_translation_hz;
        for (std::size_t i=0;i<size;++i)
            phase_[i]=std::atan2(double(quadrature_[i]),double(in_phase_[i]))+
                (tau*translation/rate)*((start+i)%192);
        for (std::size_t i=0;i<size;++i) {
            const auto left=i?i-1:i, right=std::min(i+1,size-1);
            const double delta=std::remainder(phase_[right]-phase_[left],tau);
            const double hz=std::abs(delta)*(rate/tau)/std::max<std::size_t>(1,right-left);
            const double gain=std::min(1.,std::hypot(double(in_phase_[i]),double(quadrature_[i])));
            in_phase_[i]=quadrature_[i]=static_cast<float>(gain*target(phase_[i],hz));
        }
        // Limit the phase slope rather than clipping individual differences,
        // which would leave a permanent phase step after a fast transition.
        // Average the lower and upper envelopes with slopes +/-step. Outside
        // the bounded context no sample can influence either envelope.
        const auto extend=[&](std::size_t i,std::size_t j) {
            in_phase_[i]=std::min(in_phase_[i],in_phase_[j]+float(step));
            quadrature_[i]=std::max(quadrature_[i],quadrature_[j]-float(step));
        };
        for (std::size_t i=1;i<size;++i) extend(i,i-1);
        for (std::size_t i=size-1;i>0;--i) extend(i-1,i);
        const auto phase=[&](std::size_t i) { return .5*(double(in_phase_[i])+quadrature_[i]); };
        for (std::size_t i=0;i<count;++i) {
            const auto j=base+i;
            const double diff=phase(std::min(j+1,size-1))-phase(j);
            output[i]=amplitude*static_cast<float>(std::clamp(diff/step,-1.,1.));
        }
        return count;
    }
};
} // namespace datapump::matrix::detail
