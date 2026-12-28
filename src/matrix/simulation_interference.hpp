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
        double drift_rad_per_second = 0.;
        double drift_period_s = 1.;
        double phase = 0.;
        double power = 0.;
        double gate_period_s = 0.;
        double gate_duty = 1.;
        double gate_phase = 0.;
        double gate_edge = .025;
        double am_depth = 0.;
        double am_rate_hz = 0.;
        double am_phase = 0.;
    };
    SimulationInterference settings_;
    double rate_ = 0.;
    double power_ = 0.;
    std::array<Tone,3> tones_{};
    std::array<Tone,32> comb_{};
    std::uint64_t seed_ = 0;
    double burst_period_s_ = .02;
    double burst_duty_ = .20;
    double burst_phase_ = 0.;
    double burst_power_ = 0.;
    double impulse_period_s_ = .1;
    double impulse_tau_s_ = .001;
    double impulse_power_ = 0.;
    double ignition_period_s_ = .01;
    double ignition_width_s_ = .0005;
    double ignition_power_ = 0.;

    static double uniform(std::mt19937_64& rng) {
        return std::generate_canonical<double,53>(rng);
    }
    static double phase_at(const Tone& tone,double seconds) {
        const double omega=2.*std::numbers::pi/tone.drift_period_s;
        return std::remainder(tone.phase+2.*std::numbers::pi*tone.frequency_hz*seconds+
            tone.drift_rad_per_second/omega*(1.-std::cos(omega*seconds)),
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
        const double modulation=1.+tone.am_depth*std::sin(2.*std::numbers::pi*tone.am_rate_hz*seconds+tone.am_phase);
        const double envelope=gate(tone,seconds)*modulation*std::sqrt(tone.power);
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
        if(settings.kind==InterferenceKind::whistle) {
            // A cyclic, curved sweep stands in for a swept heterodyne or
            // receiver whistle.  Its frequency spends more time near the
            // turning points, so the sweep has physical rather than linear
            // chirp occupancy across most of the normal audio passband.
            const double center=random_frequency(-.12*edge,.12*edge);
            const double excursion=.78*edge;
            const double period=1.+5.*uniform(rng);
            tones_[0]={.frequency_hz=center,.drift_rad_per_second=2.*std::numbers::pi*excursion,
                .drift_period_s=period,.phase=2.*std::numbers::pi*uniform(rng),.power=power_};
            return;
        }
        if(settings.kind==InterferenceKind::am_harmonics) {
            // Two prominent AM carriers plus weaker harmonics. AM rates
            // create nearby sidebands; this is not a voice recording.
            const double spacing_high=std::max(1.e-6,std::min(125.,1.4*edge/19.));
            const double spacing=random_frequency(std::min(45.,.5*spacing_high),spacing_high);
            const double center=random_frequency(-.25*edge,.25*edge);
            const double am_rate=random_frequency(std::min(35.,.04*edge),std::min(180.,.2*edge));
            const double depth=.45+.30*uniform(rng);
            for(unsigned i=0;i<20;++i) {
                const int harmonic=int(i)-9;
                const bool prominent=i<2;
                const double component_power=prominent?.27*power_:.46*power_/18.;
                comb_[i]={.frequency_hz=center+harmonic*spacing,
                    .phase=2.*std::numbers::pi*uniform(rng),
                    .power=component_power/(prominent?(1.+depth*depth/2.):1.),
                    .am_depth=prominent?depth:0.,.am_rate_hz=am_rate,
                    .am_phase=2.*std::numbers::pi*uniform(rng)};
            }
            return;
        }
        if(settings.kind==InterferenceKind::comb) {
            // Dense 24-line supply comb, extending over the usable audio
            // region without asserting a particular mains frequency.
            const unsigned count=24;
            const double spacing_high=std::max(1.e-6,std::min(90.,1.4*edge/(count-1)));
            const double spacing=random_frequency(std::min(25.,.5*spacing_high),spacing_high);
            const double center=random_frequency(-(edge-12.*spacing),edge-12.*spacing);
            for(unsigned i=0;i<count;++i) {
                const int harmonic=int(i)-int(count/2);
                comb_[i]={.frequency_hz=center+harmonic*spacing,
                    .phase=2.*std::numbers::pi*uniform(rng),.power=power_/count};
            }
            return;
        }
        if(settings.kind==InterferenceKind::lightning) {
            // Clustered atmospheric crashes: short random impulses with a
            // decaying, randomly tuned ring. This is a stress envelope, not
            // a calibrated lightning-channel distribution.
            impulse_period_s_=.08+.12*uniform(rng);
            impulse_tau_s_=std::max(1./rate_,.00035+.00115*uniform(rng));
            impulse_power_=power_;
            return;
        }
        if(settings.kind==InterferenceKind::ignition) {
            // Repeating broadband ignition ticks with independent bounded
            // timing jitter and a short rectangular pulse.
            ignition_period_s_=.006+.014*uniform(rng);
            ignition_width_s_=std::max(1./rate_,.0002+.0006*uniform(rng));
            ignition_power_=power_;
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
        // Preserve the original mixed fixture's angular excursion in rad/s.
        const double drift=std::min(3.,.05*edge);
        const double drift_center=random_frequency(-edge+drift,edge-drift);
        const double drift_sign=(rng()&1)?1.:-1.;
        tones_[1]={.frequency_hz=drift_center,.drift_rad_per_second=drift_sign*drift*uniform(rng),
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
        constexpr unsigned mixed_comb_count=12;
        const double max_spacing=1.5*edge/(mixed_comb_count-1);
        const double spacing=random_frequency(std::min(45.,max_spacing),max_spacing);
        const double center=random_frequency(-(edge-6.*spacing),edge-6.*spacing);
        for(unsigned i=0;i<mixed_comb_count;++i) {
            const int bin=int(i)-int(mixed_comb_count/2);
            comb_[i]={.frequency_hz=center+bin*spacing,
                .phase=2.*std::numbers::pi*uniform(rng),.power=.15*power_/mixed_comb_count};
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
        if(settings_.kind==InterferenceKind::whistle)
            return tone_at(tones_[0],t);
        if(settings_.kind==InterferenceKind::am_harmonics || settings_.kind==InterferenceKind::comb) {
            std::complex<double> value{};
            for(const auto& tone:comb_)if(tone.power>0.)value+=tone_at(tone,t);
            return value;
        }
        if(settings_.kind==InterferenceKind::lightning) {
            std::complex<double> value{};
            const auto cell=std::int64_t(std::floor(t/impulse_period_s_));
            const auto oldest=std::max<std::int64_t>(0,
                std::int64_t(std::floor((t-8.*impulse_tau_s_)/impulse_period_s_)));
            for(std::int64_t n=oldest;n<=cell;++n) {
                if(n<0)continue;
                const double cluster=(double(n)+.08+.84*unit(seed_^std::uint64_t(n)^0x4c49544748544eULL))*impulse_period_s_;
                for(unsigned hit=0;hit<3;++hit) {
                    const auto key=seed_^(std::uint64_t(n)*3u+hit);
                    const double start=cluster+double(hit)*(.0008+.002*unit(key^0x434c5553544552ULL));
                    const double age=t-start;
                    if(age<0.||age>8.*impulse_tau_s_)continue;
                    const double phase=2.*std::numbers::pi*unit(key^0x52494e472d465245ULL);
                    const double ring=std::min(950.,.38*rate_)*(2.*unit(key^0x52494e472d504954ULL)-1.);
                    const double angle=2.*std::numbers::pi*ring*age+phase;
                    const double scale=std::sqrt(2.*impulse_power_*impulse_period_s_/(3.*impulse_tau_s_));
                    value+=scale*std::exp(-age/impulse_tau_s_)*std::complex<double>{std::cos(angle),std::sin(angle)};
                }
            }
            return value;
        }
        if(settings_.kind==InterferenceKind::ignition) {
            const auto cell=std::int64_t(std::floor(t/ignition_period_s_));
            // A negative jitter can move the next nominal tick into this
            // interval, while the prior cell's jitter may move one across it.
            for(std::int64_t n=std::max<std::int64_t>(0,cell-1);n<=cell+1;++n) {
                const double jitter=(2.*unit(seed_^std::uint64_t(n)^0x49474e4954494f4eULL)-1.)*.12*ignition_period_s_;
                const double age=t-(double(n)*ignition_period_s_+jitter);
                if(age<0.||age>=ignition_width_s_)continue;
                const double phase=2.*std::numbers::pi*unit(seed_^std::uint64_t(n)^0x49474e2d50484153ULL);
                return std::sqrt(ignition_power_*ignition_period_s_/ignition_width_s_)*
                    std::complex<double>{std::cos(phase),std::sin(phase)};
            }
            return {};
        }
        std::complex<double> value=tone_at(tones_[0],t)+tone_at(tones_[1],t)+tone_at(tones_[2],t);
        for(unsigned i=0;i<12;++i)value+=tone_at(comb_[i],t);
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
