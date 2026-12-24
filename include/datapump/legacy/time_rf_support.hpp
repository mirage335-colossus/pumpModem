#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

namespace datapump::legacy::detail {

// Coarse supporting evidence for the 1 kHz WWV USB beat. An isolated
// carrier can also be interference. Require independent RF corroboration
// and keep this type out of the phase and two-clock estimators.
struct RfSupport {
    std::int32_t offset_microhz;
    std::uint16_t seconds;
    unsigned uncertainty_microhz;
    bool variable=false;
};

class TimeRfSupport {
    using Complex=std::complex<double>;
    static constexpr unsigned rate=8000, period=8, points=rate/period;
    static constexpr int edge=100; // +/-25 Hz sampled every quarter Hz
    std::array<Complex,period> oscillator_{};
    std::array<Complex,points> samples_{};
    std::array<std::optional<double>,16> peaks_{};
    // Retain eight seconds at 100 Hz for a separate close-pair veto.
    std::array<Complex,800> recent_{};
    unsigned used_=0,count_=0;
    double energy_=0.;
    bool finite_=true;
    std::optional<RfSupport> reading_;

    // Independent one-second integrations avoid connecting an unknown
    // phase across deep fades. Zero padding the frequency grid refines a
    // peak estimate, without supplying extra independent measurements.
    std::optional<double> peak() const noexcept {
        if(!finite_||energy_<1e-12)return {};
        std::array<double,2*edge+1> spectrum{};
        int best=0;
        for(int k=0;k<=2*edge;++k) {
            const auto step=std::polar(1.,-2*std::numbers::pi*(k-edge)/(4*points));
            Complex rot{1.,0.},sum{};
            for(const auto x:samples_) {sum+=x*rot;rot*=step;}
            spectrum[k]=std::norm(sum);
            if(spectrum[k]>spectrum[best])best=k;
        }
        // The IC-7100 class permits up to 12.5 Hz at 25 MHz. Leave
        // room for some path motion while excluding larger offsets.
        if(std::abs(best-edge)>58)return {};
        const double power=spectrum[best];
        // A single line must carry >=0.3% of all input power. This
        // also rules out adjacent aliases of the 1 ms decimation.
        if(power<.003*(rate/2)*energy_)return {};
        for(int k=0;k<=2*edge;++k)
            if(std::abs(k-best)>4&&power<4*spectrum[k])return {};
        const double left=spectrum[best-1],right=spectrum[best+1];
        std::nth_element(spectrum.begin(),spectrum.begin()+edge,spectrum.end());
        if(power<40*spectrum[edge]||2*power<=left+right)return {};
        const double fraction=.5*(right-left)/(2*power-left-right);
        return .25*(best-edge+fraction);
    }

    // Two stable lines closer than a one-second main lobe can have the
    // same apparent center every second. Reject two separately resolved
    // strong components. A fading line need not itself stay coherent.
    bool split(double center) const noexcept {
        double energy=0.;
        for(const auto x:recent_)energy+=std::norm(x);
        if(energy<=0.)return true;
        std::array<double,97> power{};
        int best=0;
        for(int i=0;i<int(power.size());++i) {
            const double f=center+(i-48)/32.;
            const auto step=std::polar(1.,-2*std::numbers::pi*f/100);
            Complex rot{1.,0.},sum{};
            for(const auto x:recent_) {sum+=x*rot;rot*=step;}
            power[i]=std::norm(sum);
            if(power[i]>power[best])best=i;
        }
        // Demand that the pair accounts for most of the local energy.
        // A single line with rapid phase changes can have diffuse lobes.
        for(int i=0;i<int(power.size());++i)
            if(std::abs(i-best)>=6&&power[i]>.4*power[best]&&
               power[i]+power[best]>.85*recent_.size()*energy)return true;
        return false;
    }
    std::optional<RfSupport> summarize() const noexcept {
        if(count_<10||!peaks_[count_-1])return {};
        std::array<double,16> all{},first{},last{};
        unsigned n=0,a=0,b=0;
        for(unsigned i=0;i<count_;++i)if(peaks_[i]) {
            all[n++]=*peaks_[i];
            if(i<count_/2)first[a++]=*peaks_[i];
            else last[b++]=*peaks_[i];
        }
        if(4*n<3*count_||a<4||b<4)return {};
        const auto median=[](auto& values,unsigned size) {
            std::sort(values.begin(),values.begin()+size);
            return .5*(values[(size-1)/2]+values[size/2]);
        };
        const double center=median(all,n);
        const double drift=std::abs(median(first,a)-median(last,b));
        for(unsigned i=0;i<n;++i)all[i]=std::abs(all[i]-center);
        std::sort(all.begin(),all.begin()+n);
        const double spread=all[(3*n-1)/4];
        // Preserve the observed variation. Correlated skywave error
        // does not shrink as the square root of the observation count.
        if(drift>.35||spread>.35||std::abs(*peaks_[count_-1]-center)>.50||split(center))return {};
        const double allowance=std::max({.15,drift+.05,spread+.05});
        return RfSupport{static_cast<std::int32_t>(std::lround(center*1e6)),
                         static_cast<std::uint16_t>(count_),
                         static_cast<unsigned>(std::lround(allowance*1e6)),
                         drift>.015||spread>.015};
    }
public:
    TimeRfSupport() noexcept {
        for(unsigned i=0;i<period;++i)
            oscillator_[i]=std::polar(1.,-2*std::numbers::pi*i/period);
    }
    void push(std::span<const float> pcm) noexcept {
        for(float x:pcm) {
            if(!std::isfinite(x)) {finite_=false;reading_.reset();x=0.f;}
            if(used_%period==0)samples_[used_/period]={};
            samples_[used_/period]+=double(x)*oscillator_[used_%period];
            energy_+=double(x)*x;
            if(++used_!=rate)continue;
            if(!finite_)count_=0;
            else {
                std::move(recent_.begin()+100,recent_.end(),recent_.begin());
                std::fill(recent_.end()-100,recent_.end(),Complex{});
                for(unsigned i=0;i<points;++i)recent_[700+i/10]+=samples_[i];
                if(count_==peaks_.size()) {
                    std::move(peaks_.begin()+1,peaks_.end(),peaks_.begin());
                    --count_;
                }
                peaks_[count_++]=peak();
            }
            reading_=summarize();
            energy_=0.;used_=0;finite_=true;
        }
    }
    std::optional<RfSupport> reading() const noexcept {return reading_;}
};

} // namespace datapump::legacy::detail
