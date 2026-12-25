#include "simulation.hpp"
#include "plan.hpp"

#include "datapump/legacy/ftx.hpp"
#include "datapump/legacy/session.hpp"
#include "datapump/satellite/noise.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <span>
#include <stdexcept>

namespace datapump::gui::recovery_ui {
namespace {
constexpr int fs=8000;
constexpr double earth=6371.,c=299792.458,tau=2*std::numbers::pi,rad=tau/360.;
constexpr double noise_rms=.01;

// Counter-indexed draws keep the channel independent of scanning order,
// receiver tuning, and playback speed. The seed is constant across visits.
double uniform(std::uint64_t i) {
    i+=0x9e3779b97f4a7c15ULL;
    i=(i^(i>>30))*0xbf58476d1ce4e5b9ULL;
    i=(i^(i>>27))*0x94d049bb133111ebULL;
    return double((i^(i>>31))>>11)*0x1p-53;
}

// Conditional passes, not an availability forecast. Repeat a short visible
// arc so a recovery experiment need not spend most of its time below the
// horizon. The hidden orbit is independent of the user's prediction source.
// Two stations on a spherical, nonrotating Earth bracket a near-polar
// ground track. Both distances and radial velocities come from the same
// conic. Coordinates here are local synthetic axes, never map positions.
struct Path {
    satellite::Position up,down;
};
Path path(const satellite::Mode& mode,bool displaced,double t) {
    const bool geo=mode.geostationary();
    const double perigee=earth+satellite::noise_detail::altitude(mode,0.);
    const double a=displaced&&!geo?(perigee+earth+7200.)/2:perigee;
    const double e=1-perigee/a;
    const double n=geo?0.:std::sqrt(398600.4418/(a*a*a));
    double E=n*t;
    for(int k=0;k<4&&e>0;++k)E-=(E-e*std::sin(E)-n*t)/(1-e*std::cos(E));
    const double dE=n/(1-e*std::cos(E)),b=a*std::sqrt(1-e*e);
    const double x=a*(std::cos(E)-e),dx=-a*std::sin(E)*dE;
    const double y=b*std::sin(E),dy=b*std::cos(E)*dE;
    const double altitude=std::hypot(x,y)-earth;
    auto station=[&](double cross) {
        const double north=x*std::sin(cross),up=x*std::cos(cross)-earth;
        const double distance=std::hypot(north,up,y);
        const double rate=((x-earth*std::cos(cross))*dx+y*dy)/distance;
        return satellite::Position{0,0,altitude,std::atan2(y,north)/rad,
            std::asin(std::clamp(up/distance,-1.,1.))/rad,distance,rate};
    };
    return {station(geo?.45:-.105),station(geo?.58:.070)};
}

// Illustrative 34-degree full half-power beamwidth, 12 dBi peak, sidelobes
// 27 dB down. Fixed points due north at 50 degrees. Random chooses a fresh
// boresight uniformly in solid angle over the sky every 15 seconds.
double gain(Antenna antenna,const satellite::Position& p,std::uint64_t key) {
    if(antenna==Antenna::omni)return 0.;
    const bool move=antenna==Antenna::random;
    const double az=move?tau*uniform(key):0.;
    const double el=move?std::asin(uniform(key+1)):50*rad;
    const double dot=std::sin(el)*std::sin(p.elevation_deg*rad)+
        std::cos(el)*std::cos(p.elevation_deg*rad)*std::cos(az-p.azimuth_deg*rad);
    const double angle=std::acos(std::clamp(dot,-1.,1.))/rad;
    return 12.-std::min(27.,12.*(angle/34.)*(angle/34.));
}

struct Channel {
    const satellite::Mode& mode;
    Scenario scenario;
    Antenna antenna;
    double watts,nominal;
    std::uint64_t seed;

    // The direct downlink is spectrally upright because the virtual sender
    // uses the proper uplink sideband for this relay. Stable represents an
    // already corrected caller. Other cases leave residual Doppler. A large
    // LO displacement is independent of the eccentric-orbit perturbation.
    double rf(const Path& p) const {
        if(scenario==Scenario::displaced) {
            const double sign=uniform(seed)>.5?1.:-1.;
            return nominal*(1.+sign*42.e-6-p.down.range_rate_km_s/c);
        }
        const double residual=scenario==Scenario::intermittent?.22:scenario==Scenario::random?.37:0.;
        return nominal+41.-nominal*residual*p.down.range_rate_km_s/c;
    }
    satellite::RelayBudget budget(const Path& p,double rx_gain) const {
        satellite::SpacecraftState state;
        if(scenario==Scenario::random||scenario==Scenario::intermittent||
           scenario==Scenario::displaced) {
            // Stress sensitivity and the shared amplifier independently.
            // TO-108 values follow the stressed scenario in spacecraft-health.md.
            state.available=mode.norad==44881?.29:.40;
            state.gain_db=-4.;
            state.background=.04;
        }
        return satellite::relay_budget(mode,p.up,p.down,
            {10*std::log10(watts),satellite::transponder(mode)},rx_gain,
            satellite::NoiseEnvironment::typical,state);
    }
    double gate(double utc) const {
        if(scenario==Scenario::silent)return 0.;
        if(scenario!=Scenario::intermittent&&scenario!=Scenario::random)return 1.;
        const auto cycle=satellite::relay_cycle(mode);
        const double period=cycle.period_seconds>0?cycle.period_seconds:7.;
        const double on=cycle.on_seconds>0?cycle.on_seconds:2.;
        const double block=std::floor(utc/period);
        double age=utc-block*period,width=on;
        if(scenario==Scenario::random) {
            const auto key=seed+std::uint64_t(std::int64_t(block))*7;
            if(uniform(key)<.12)return 0.; // sometimes miss an entire opening
            width=.55+3.3*uniform(key+1);
            age-=(period-width)*uniform(key+2);
        } else {
            age+=period*uniform(seed+31);
            if(age>=period)age-=period;
        }
        return std::clamp(std::min(age,width-age)/.004,0.,1.);
    }
};

// Mix only signals near the sampled band, then apply the same USB filter
// to the signal and receiver noise. A 65-tap Hann-windowed bandpass avoids
// aliasing a far-away signal into the listener's current 300–2700 Hz visit.
constexpr int halo=32;
void bandpass(std::span<const float> in,std::span<float> out) {
    static const auto taps=[] {
        std::array<float,2*halo+1> h{};
        for(int j=-halo;j<=halo;++j) {
            const double ideal=j?(std::sin(tau*2700*j/fs)-std::sin(tau*300*j/fs))/
                (std::numbers::pi*j):2.*2400/fs;
            h[j+halo]=float(ideal*(.5+.5*std::cos(std::numbers::pi*j/halo)));
        }
        return h;
    }();
    for(std::size_t j=0;j<taps.size();++j)
        for(std::size_t i=0;i<out.size();++i)out[i]+=taps[j]*in[i+j];
}
}

SimAudio simulate(unsigned target,Scenario scenario,Antenna antenna,double watts,
                  double start_utc,double usb_dial_hz,unsigned seed) {
    const auto catalog=satellite::catalog();
    if(target>=catalog.size()||catalog[target].receive_only()||
       !std::isfinite(watts)||watts<=0||watts>1e6||
       !std::isfinite(start_utc)||std::abs(start_utc)>1.e11||
       !std::isfinite(usb_dial_hz)||usb_dial_hz<=0||usb_dial_hz>1.e12)
        throw std::invalid_argument("Invalid recovery simulation visit");
    const Channel channel{catalog[target],scenario,antenna,watts,ft_center(target),
                          std::uint64_t(seed)*0x9e3779b97f4a7c15ULL+target};
    const auto begin=std::llround(start_utc*fs);
    const auto base=begin-halo;
    SimAudio result;
    result.pcm.resize(15*fs);
    std::vector<float> raw(result.pcm.size()+2*halo);
    for(std::size_t i=0;i<raw.size();++i) {
        const auto key=(std::uint64_t(base)+i)*2+channel.seed;
        raw[i]=float(noise_rms*std::sqrt(6.)*(uniform(key)-uniform(key+1)));
    }
    auto pointing=[&](double utc,const Path& p) {
        return gain(antenna,p.down,channel.seed+907+std::uint64_t(std::int64_t(std::floor(utc/15.)))*2);
    };
    auto evaluate=[&](double utc) {
        return path(channel.mode,scenario==Scenario::displaced,std::remainder(utc,180.));
    };
    const auto initial=evaluate(start_utc);
    result.gain_dbi=pointing(start_utc,initial);
    result.cn0_db_hz=channel.budget(initial,result.gain_dbi).cn0_db_hz;
    result.tone0_hz=channel.rf(initial);
    if(scenario!=Scenario::silent) {
        using legacy::Mode;
        static const auto primary=legacy::ftx_baseband(Mode::ft4,"CQ K1ABC FN42");
        static const auto secondary=legacy::ftx_baseband(Mode::ft4,"CQ W2XYZ EM10");
        static const auto local=legacy::ftx_baseband(Mode::ft4,"CQ N3DEF CM87");
        const auto period=legacy::FtSlot::period(Mode::ft4).count()*fs/1000;
        const auto offset=legacy::FtSlot::offset(Mode::ft4).count()*fs/1000;
        const auto first=static_cast<std::int64_t>(std::floor(double(base)/period))-1;
        for(auto slot=first;slot<=first+3;++slot) {
            const auto launch=slot*period+offset;
            const double utc=double(launch)/fs;
            const auto start=evaluate(utc);
            const auto delay=std::llround(fs*(start.up.range_km+start.down.range_km)/c);
            // Two locally generated callers occupy opposite FT4 parities.
            // The interference case adds an unrelated terrestrial caller
            // overlapping the satellite user in both time and frequency.
            const auto& wave=(slot%2)?secondary:primary;
            auto render=[&](bool interference) {
                const auto& signal=interference?local:wave;
                const auto sample=launch+(interference?0:delay);
                const auto end=base+std::int64_t(raw.size());
                if(sample>=end||sample+std::int64_t(signal.size())<=base)return;
                double phase=0;
                // Track path loss, antenna pointing and nonlinear Doppler
                // every 20 ms. Integrate frequency continuously through gaps.
                constexpr int step=fs/50;
                for(int k=0;k<int(signal.size());k+=step) {
                    const double now=double(sample+k)/fs;
                    const auto p=evaluate(now);
                    const double hz=(interference?channel.nominal+70.:channel.rf(p))-usb_dial_hz;
                    const double next_hz=interference?hz:channel.rf(evaluate(now+.020))-usb_dial_hz;
                    const double cn0=interference?39.:channel.budget(p,pointing(now,p)).cn0_db_hz;
                    const double peak=noise_rms*std::sqrt(2*std::pow(10.,cn0/10.)/(fs/2));
                    const int count=std::min(step,int(signal.size())-k);
                    for(int j=0;j<count;++j) {
                        const auto index=sample+k+j-base;
                        const double audio=hz+(next_hz-hz)*(j+.5)/step;
                        if(index>=0&&index<std::int64_t(raw.size())&&audio>0&&audio<3800) {
                            const double power_gate=interference?1.:channel.gate(now+double(j)/fs);
                            if(power_gate>0.) {
                                const auto v=signal[k+j];
                                raw[index]+=float(power_gate*peak*(v.real()*std::cos(phase)-v.imag()*std::sin(phase)));
                                if(!interference&&index>=halo&&index<std::int64_t(raw.size())-halo&&
                                   audio>=300.&&audio+62.5<=2700.)result.signal_seconds+=1./fs;
                            }
                        }
                        phase+=tau*audio/fs;
                    }
                    phase=std::remainder(phase,tau);
                }
            };
            render(false);
            if(scenario==Scenario::interference)render(true);
        }
    }
    bandpass(raw,result.pcm);
    return result;
}
}
