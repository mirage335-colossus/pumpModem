#include "fsk_noise_tail_wave.hpp"
#include "fsk_schedule.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace datapump::fast::fsk {
namespace {

using Complex=std::complex<double>;
constexpr auto tau=2.*std::numbers::pi;
constexpr double lower_hz=5000.;
constexpr double upper_hz=7375.;
constexpr auto spacing_hz=1./symbol_period;
constexpr auto carrier_count=static_cast<unsigned>((upper_hz-lower_hz)/spacing_hz)+1;
constexpr auto center_carrier=carrier_count/2;
constexpr double taper_seconds=.00125;
constexpr unsigned peak_grid_intervals=8192;
static_assert(carrier_count==77);

std::uint64_t next_phase(std::uint64_t& state) {
    state+=0x9e3779b97f4a7c15ULL;
    auto value=state;
    value=(value^(value>>30))*0xbf58476d1ce4e5b9ULL;
    value=(value^(value>>27))*0x94d049bb133111ebULL;
    return value^(value>>31);
}

class TerminalWord {
public:
    TerminalWord() {
        std::uint64_t seed=0xbb67ae8584caa73bULL;
        for(auto& carrier:phases_) {
            const auto uniform=static_cast<double>(next_phase(seed)>>11)*0x1p-53;
            carrier=std::polar(1.,tau*uniform);
        }
        double peak=0.;
        for(unsigned i=0;i<peak_grid_intervals;++i)
            peak=std::max(peak,std::abs(polynomial(symbol_period*i/peak_grid_intervals)));
        // Removing the center carrier preserves magnitude. The sum of
        // centered derivative magnitudes bounds the between-grid change.
        const auto derivative=tau*spacing_hz*center_carrier*(center_carrier+1.);
        const auto half_grid=symbol_period/(2.*peak_grid_intervals);
        normalization_=1./((peak+derivative*half_grid)*1.0001);
    }

    std::complex<float> sample(double seconds) const {
        const auto edge=std::min(seconds,symbol_period-seconds);
        const auto envelope=edge<taper_seconds
            ?.5*(1.-std::cos(std::numbers::pi*edge/taper_seconds)):1.;
        return static_cast<std::complex<float>>(polynomial(seconds)*std::polar(1.,tau*lower_hz*seconds)*
            (envelope*normalization_));
    }

private:
    Complex polynomial(double seconds) const {
        const auto step=std::polar(1.,tau*spacing_hz*seconds);
        auto value=phases_.back();
        for(auto i=phases_.size()-1;i>0;--i)value=value*step+phases_[i-1];
        return value;
    }

    std::array<Complex,carrier_count> phases_{};
    double normalization_=1.;
};

} // namespace

std::vector<std::complex<float>> terminal_noise_template(std::uint32_t sample_rate) {
    if(sample_rate<fsk_public_minimum_hardware_rate||sample_rate>192000)
        throw Error("Invalid Fast FSK terminal noise sample rate");
    static const TerminalWord word;
    std::vector<std::complex<float>> samples(static_cast<std::size_t>(symbol_samples_ceil(sample_rate)));
    for(std::size_t i=0;i<samples.size();++i)samples[i]=word.sample(static_cast<double>(i)/sample_rate);
    return samples;
}

} // namespace datapump::fast::fsk
