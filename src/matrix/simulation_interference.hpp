#pragma once

#include "datapump/matrix/session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <random>
#include <stdexcept>

namespace datapump::matrix::detail {

// A small, deterministic interference source for Matrix receiver tests.
// Absolute sample addressing makes its output independent of simulation
// chunking, CPU lane assignment and the selected channel renderer.
class SimulationInterferenceSource {
    struct Tone {
        double frequency_hz = 0.;
        double drift_amplitude_hz = 0.;
        double drift_period_s = 1.;
        double phase = 0.;
        double power = 0.;
        double gate_period_s = 0.;
        double gate_duty = 1.;
        double gate_phase = 0.;
        double gate_edge = .025;
    };
    SimulationInterference settings_;
    double rate_ = 0.;
    double power_ = 0.;
    std::array<Tone,3> tones_{};
    std::array<Tone,12> comb_{};
    std::uint64_t seed_ = 0;
    double burst_period_s_ = .02;
    double burst_duty_ = .20;
    double burst_phase_ = 0.;
    double burst_power_ = 0.;

    static double uniform(std::mt19937_64& rng) {
        return std::generate_canonical<double,53>(rng);
    }
    static double phase_at(const Tone& tone,double seconds) {
        const double omega=2.*std::numbers::pi/tone.drift_period_s;
        return std::remainder(tone.phase+2.*std::numbers::pi*tone.frequency_hz*seconds+
            tone.drift_amplitude_hz/omega*(1.-std::cos(omega*seconds)),
            2.*std::numbers::pi);
    }
    static double gate(const Tone& tone,double seconds) {
        if(tone.gate_period_s<=0.)return 1.;
        const double position=std::fmod(seconds/tone.gate_period_s+tone.gate_phase,1.);
        if(position<0.)return 0.;
        // Raised-cosine edges avoid an artificial broadband click while
        // preserving a clear intermittent carrier in the mixed fixture.
        const double edge=tone.gate_edge;
        if(position<edge)return .5-.5*std::cos(std::numbers::pi*position/edge);
        if(position>tone.gate_duty-edge&&position<tone.gate_duty)
            return .5-.5*std::cos(std::numbers::pi*(tone.gate_duty-position)/edge);
        return position<tone.gate_duty?1.:0.;
    }
    static std::uint64_t mix(std::uint64_t x) {
        x+=0x9e3779b97f4a7c15ULL;
        x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;
        x=(x^(x>>27))*0x94d049bb133111ebULL;
        return x^(x>>31);
    }
    static double unit(std::uint64_t x) {
        return double(mix(x)>>11)*0x1p-53;
    }
    std::complex<double> tone_at(const Tone& tone,double seconds) const {
        const double envelope=gate(tone,seconds)*std::sqrt(tone.power);
        const double angle=phase_at(tone,seconds);
        return envelope*std::complex<double>{std::cos(angle),std::sin(angle)};
    }
    static double allowed_power(double db) {
        constexpr std::array allowed{3.,10.,20.,30.,40.};
        if(!std::ranges::any_of(allowed,[&](double item){return std::abs(item-db)<1.e-9;}))
            throw std::invalid_argument("Matrix interference power must be 3, 10, 20, 30 or 40 dB");
        return std::pow(10.,db/10.);
    }
public:
    SimulationInterferenceSource(const SimulationInterference& settings,std::uint64_t seed,
                                 double iq_rate_hz,double tone_spacing_hz)
        : settings_(settings),rate_(iq_rate_hz),power_(allowed_power(settings.power_db)),seed_(seed) {
        if(!(std::isfinite(rate_)&&rate_>=2.56&&rate_<=20.e6&&
             std::isfinite(tone_spacing_hz)&&tone_spacing_hz>0.&&tone_spacing_hz<rate_/2.))
            throw std::invalid_argument("Invalid Matrix interference rate or tone spacing");
        std::mt19937_64 rng(seed_^0x5246492d4d415452ULL);
        // Keep most power within ordinary DATA and the common 2.4 kHz SSB
        // audio passband while leaving enough room for profiles at low rates.
        const double edge=std::min(1000.,.45*rate_);
        const auto random_frequency=[&](double low,double high) {
            return low+(high-low)*uniform(rng);
        };
        if(settings.kind==InterferenceKind::carriers) {
            const unsigned count=1+unsigned(rng()%3);
            const double per=power_/count;
            for(unsigned i=0;i<count;++i) {
                double frequency=0.;
                switch(rng()%3) {
                    case 0: {
                        const auto bins=std::max(1,int(edge/tone_spacing_hz));
                        frequency=(int(rng()%(2*bins+1))-bins)*tone_spacing_hz;
                        break;
                    }
                    case 1: frequency=random_frequency(-edge,edge);break;
                    default: {
                        const double sign=(rng()&1)?1.:-1.;
                        frequency=sign*random_frequency(.88*edge,edge);
                    }
                }
                // Coincident lines would add coherently, changing the
                // requested total power by their relative phase.
                const double gap=std::min(8.,edge/12.);
                for(unsigned retry=0;retry<i;++retry) {
                    const auto near=[&](const Tone& t){return std::abs(frequency-t.frequency_hz)<gap;};
                    if(std::none_of(tones_.begin(),tones_.begin()+i,near))break;
                    frequency+=2*gap;
                    if(frequency>edge)frequency-=2*edge;
                }
                tones_[i]={.frequency_hz=frequency,.phase=2.*std::numbers::pi*uniform(rng),.power=per};
            }
            return;
        }
        if(settings.kind!=InterferenceKind::mixed)
            throw std::invalid_argument("Unknown Matrix interference kind");

        // Aggregate long-time mean-square is the requested interference
        // power: persistent tone .30, drifting tone .20, gated tone .20,
        // comb .15 and burst noise .15. The model combines several common
        // nuisance structures without claiming that every real channel is
        // represented by this small seeded fixture.
        tones_[0]={.frequency_hz=random_frequency(-edge,edge),
                   .phase=2.*std::numbers::pi*uniform(rng),.power=.30*power_};
        const double drift=std::min(3.,.05*edge);
        const double drift_center=random_frequency(-edge+drift,edge-drift);
        const double drift_sign=(rng()&1)?1.:-1.;
        tones_[1]={.frequency_hz=drift_center,.drift_amplitude_hz=drift_sign*drift*uniform(rng),
                   .drift_period_s=60.+540.*uniform(rng),.phase=2.*std::numbers::pi*uniform(rng),
                   .power=.20*power_};
        constexpr double pulse_duty=.34;
        const double pulse_period=std::max(.7+.9*uniform(rng),8./rate_);
        const double pulse_edge=std::min(pulse_duty*.45,
            std::max(.025,1./(rate_*pulse_period)));
        tones_[2]={.frequency_hz=random_frequency(-edge,edge),.phase=2.*std::numbers::pi*uniform(rng),
                   // Each raised-cosine edge has mean-square 3/8.
                   .power=.20*power_/(pulse_duty-1.25*pulse_edge),.gate_period_s=pulse_period,
                   .gate_duty=pulse_duty,.gate_phase=uniform(rng),.gate_edge=pulse_edge};
        const double max_spacing=1.5*edge/(comb_.size()-1);
        const double spacing=random_frequency(std::min(45.,max_spacing),max_spacing);
        const double center=random_frequency(-(edge-6.*spacing),edge-6.*spacing);
        for(unsigned i=0;i<comb_.size();++i) {
            const int bin=int(i)-int(comb_.size()/2);
            comb_[i]={.frequency_hz=center+bin*spacing,
                .phase=2.*std::numbers::pi*uniform(rng),.power=.15*power_/comb_.size()};
        }
        burst_phase_=uniform(rng);
        burst_period_s_=std::max(.01+.025*uniform(rng),16./rate_);
        burst_duty_=.1+.2*uniform(rng);
        const double ramp_fraction=std::min(burst_duty_*.5,
            std::max(.01,1./(rate_*burst_period_s_)));
        burst_power_=.15*power_/(burst_duty_-2.*ramp_fraction/3.);
    }

    std::complex<double> sample(std::uint64_t absolute_sample) const {
        const double t=double(absolute_sample)/rate_;
        if(settings_.kind==InterferenceKind::carriers) {
            std::complex<double> value{};
            for(const auto& tone:tones_)
                if(tone.power>0.)value+=tone_at(tone,t);
            return value;
        }
        std::complex<double> value=tone_at(tones_[0],t)+tone_at(tones_[1],t)+tone_at(tones_[2],t);
        for(const auto& tone:comb_)value+=tone_at(tone,t);
        const double slot=t/burst_period_s_+burst_phase_;
        const double phase=slot-std::floor(slot);
        if(phase<burst_duty_) {
            const auto cell=std::uint64_t(std::floor(slot));
            const double re=2.*unit(seed_^cell^0x42555253542d5245ULL)-1.;
            const double im=2.*unit(seed_^cell^0x42555253542d494dULL)-1.;
            constexpr double uniform_complex_power=2./3.;
            const double ramp_fraction=std::min(burst_duty_*.5,
                std::max(.01,1./(rate_*burst_period_s_)));
            const double ramp=std::min(1.,phase/ramp_fraction);
            value+=std::complex<double>{re,im}*
                (std::sqrt(burst_power_/uniform_complex_power)*ramp);
        }
        return value;
    }
};

} // namespace datapump::matrix::detail
