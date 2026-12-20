#include "datapump/satellite/traffic.hpp"
#include "datapump/legacy/ftx.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <vector>

namespace datapump::satellite {
namespace {
constexpr double fs=8000, c=299792.458, tau=2*std::numbers::pi;
enum class Signal { ft4, ft8, voice, cw, beacon, interference, quiet };

// Deterministic noise on the UTC sample grid makes playback independent of
// block size and of the wall-clock speed at which the scene is rendered.
std::uint64_t hash(std::uint64_t x) {
    x+=0x9e3779b97f4a7c15ULL;
    x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;
    x=(x^(x>>27))*0x94d049bb133111ebULL;
    return x^(x>>31);
}
double uniform(std::uint64_t x) {return double(hash(x)>>11)*0x1p-53;}
double wrap(double x,double period) {return x-period*std::floor(x/period);}
bool finite(const TrafficFrame& f) {
    return std::isfinite(f.utc)&&std::abs(f.utc)<1e11&&std::isfinite(f.dial_hz)&&
      std::isfinite(f.downlink_rate_km_s)&&std::isfinite(f.downlink_accel_km_s2)&&
      std::isfinite(f.range_km)&&f.range_km>0&&std::isfinite(f.elevation_deg)&&
      std::isfinite(f.uplink_rate_km_s)&&std::isfinite(f.uplink_accel_km_s2)&&
      std::isfinite(f.dial_rate_hz_s);
}
struct Slot {Signal kind;double start,duration;};
bool active_mode(const Mode& mode,double utc) {
    if(mode.norad!=7530)return true;
    // An illustrative alternating mode schedule. Real AO-7 operation also
    // depends on illumination and spacecraft state.
    const bool mode_b=(static_cast<long long>(std::floor(utc/5400))%2)!=0;
    return mode.inverting==mode_b;
}
Slot slot(const TrafficFrame& frame,double utc) {
    const auto& mode=frame.mode;
    // Each period contains an active burst and a long quiet interval. The
    // schedule is illustrative and has no relationship to live submissions.
    const double cycle_index=std::floor(utc/600);
    const int shift=static_cast<int>(wrap(cycle_index,4))*15*
        (mode.norad==44909?1:mode.norad==43803?2:mode.norad==43700?3:
         mode.norad==39444?4:mode.norad==24278?5:mode.norad==44881?6:0);
    double cycle=cycle_index*600+shift;
    if(utc<cycle)cycle-=600;
    const double t=utc-cycle;
    if(!active_mode(mode,utc))return {Signal::quiet,cycle,600};
    const bool digital=mode.norad==44909||mode.norad==43803||mode.norad==39444||
        mode.norad==43700||(mode.norad==24278&&frame.historical_digital);
    if(!digital) {
        if(t>=15&&t<39)return {Signal::voice,cycle+15,24};
        if(t>=60&&t<72)return {Signal::cw,cycle+60,12};
        return {Signal::quiet,cycle,600};
    }
    // Slots follow FT4's 7.5 s and FT8's 15 s UTC grids.
    const bool ft8=mode.norad==43700||mode.norad==24278||(mode.norad==44909&&
        (static_cast<long long>(std::floor(utc/600))%2==0));
    if(t<7.5)return {Signal::ft4,cycle+.452,5.04};
    if(t<15)return {Signal::ft4,cycle+7.5+.452,5.04};
    if(t<30)return {ft8?Signal::ft8:Signal::ft4,cycle+15+(ft8?.5:.452),ft8?12.64:5.04};
    if(t<37.5)return {Signal::ft4,cycle+30+.452,5.04};
    if(t<45)return {Signal::ft4,cycle+37.5+.452,5.04};
    if(t<65)return {Signal::voice,cycle+45,20};
    if(t<77)return {Signal::cw,cycle+65,12};
    if(t>=300&&t<312)return {Signal::interference,cycle+300,12};
    return {Signal::quiet,cycle,600};
}
double tone_offset(const TrafficFrame& f,double dt,double target,Signal kind) {
    const auto& m=f.mode;
    const double vd=f.downlink_rate_km_s+dt*f.downlink_accel_km_s2;
    const double vu=f.uplink_rate_km_s+dt*f.uplink_accel_km_s2;
    const double dial=f.dial_hz+dt*f.dial_rate_hz_s;
    if(kind==Signal::interference)return target-dial; // Fixed terrestrial RF.
    if(kind==Signal::beacon)return target*(1-vd/c)-dial;
    const double sign=m.inverting?-1:1;
    // Digital callers largely compensate their uplink. Voice is fixed
    // frequency and the example CW operator makes partial corrections.
    const double correction=kind==Signal::voice?0.:kind==Signal::cw?.60:.94;
    const double desired=m.uplink_hz+sign*(target-m.downlink_hz);
    const double sent=desired*(1+correction*vu/c);
    const double at_sat=sent*(1-vu/c);
    const double down=m.downlink_hz+sign*(at_sat-m.uplink_hz);
    return down*(1-vd/c)-dial;
}
}

double listening_center_hz(const Mode& m) {
    switch(m.norad) {
    case 44909:return 435613000;
    case 43803:return 145858000;
    case 39444:return 145954000;
    case 43700:return 10489600000.;
    default:return m.downlink_hz;
    }
}
namespace {
// Keep analytic USB until after channel filtering. Taking the real part
// first would fold negative-frequency sidebands back into the passband.
using IQ=std::complex<float>;
constexpr int filter_size=129;
struct Waveforms {
    const std::vector<std::complex<float>> ft4=legacy::ftx_baseband(legacy::Mode::ft4,"CQ K1ABC FN42"),
                                          ft8=legacy::ftx_baseband(legacy::Mode::ft8,"CQ K1ABC FN42");
    struct Voice {float real,imag;};
    std::vector<Voice> voice;
    std::array<IQ,filter_size> usb;
    Waveforms() : voice(8*8000) {
        // Blackman-windowed sinc shifted to 1500 Hz. Nominal edges are
        // 300 and 2700 Hz. The 64-sample group delay is 8 ms.
        for(int i=0;i<filter_size;++i) {
            const int k=i-filter_size/2;
            const double arg=tau*i/(filter_size-1);
            const double window=.42-.5*std::cos(arg)+.08*std::cos(2*arg);
            const double sinc=k?std::sin(tau*1200*k/fs)/(std::numbers::pi*k):2400/fs;
            usb[i]=float(window*sinc)*std::polar(1.f,float(tau*1500*k/fs));
        }
        // Precompute an analytic, formant-shaped voice envelope. Its pitch
        // modulation and formants vary through an eight-second loop.
        for(std::size_t n=0;n<voice.size();++n) {
            const double t=double(n)/fs;
            const double pitch=115*t+12*(1-std::cos(tau*.75*t))/(tau*.75);
            const double f0=115+12*std::sin(tau*.75*t);
            double re=0,im=0,weight=0;
            for(int k=1;k<=18;++k) {
                const double hz=k*f0;
                const double formant=.12+std::exp(-std::pow((hz-550)/220,2))+
                    .65*std::exp(-std::pow((hz-1250)/300,2))+
                    .35*std::exp(-std::pow((hz-2300)/400,2));
                re+=formant*std::cos(tau*(k*pitch+.13*k));
                im+=formant*std::sin(tau*(k*pitch+.13*k));
                weight+=formant*formant;
            }
            voice[n]={static_cast<float>(re/std::sqrt(weight)),
                      static_cast<float>(im/std::sqrt(weight))};
        }
    }
};
}
struct Traffic::Impl {
    struct Oscillator {
        double phase=0; // cycles at the next sample
        std::int64_t slot=0;
        Signal kind=Signal::quiet;
        bool valid=false;
    } main,beacon;
    std::int64_t next=0;
    double mode_down=0,mode_up=0;
    std::array<IQ,2*filter_size> history{};
    int head=0,remaining=0;
    float receive(IQ sample,const Waveforms& waves) {
        if(sample!=IQ{})remaining=filter_size;
        if(!remaining)return 0;
        --remaining;
        if(--head<0)head=filter_size-1;
        history[head]=history[head+filter_size]=sample;
        float audio=0;
        for(int i=0;i<filter_size;++i)
            audio+=waves.usb[i].real()*history[head+i].imag()+waves.usb[i].imag()*history[head+i].real();
        return audio;
    }
};
Traffic::Traffic():impl_(std::make_unique<Impl>()) {}
Traffic::~Traffic()=default;
void Traffic::reset() {*impl_={};}
void Traffic::render(const TrafficFrame& f,std::span<float> audio) {
    if(audio.size()>1000)throw std::invalid_argument("Satellite audio block exceeds 125 ms");
    if(!finite(f)) {reset();std::fill(audio.begin(),audio.end(),0);return;}
    const auto first=static_cast<std::int64_t>(std::llround(f.utc*fs));
    const double origin=double(first)/fs;
    static const Waveforms waves;
    auto& state=*impl_;
    if(first!=state.next||state.mode_down!=f.mode.downlink_hz||state.mode_up!=f.mode.uplink_hz) {
        reset();
    }
    state.mode_down=f.mode.downlink_hz;state.mode_up=f.mode.uplink_hz;
    state.next=first+static_cast<std::int64_t>(audio.size());
    struct Polynomial {
        double a,b,c2;
        double integral(double x,double y) const {
            return (y-x)*(a+.5*b*(x+y)+c2*(x*x+x*y+y*y)/3);
        }
    };
    auto polynomial=[&](double target,Signal kind) {
        const double a=tone_offset(f,0,target,kind);
        const double plus=tone_offset(f,1,target,kind),minus=tone_offset(f,-1,target,kind);
        return Polynomial{a,(plus-minus)*.5,(plus+minus)*.5-a};
    };
    auto advance=[](Impl::Oscillator& osc,const Polynomial& p,double dt) {
        const double phase=osc.phase;
        osc.phase=wrap(phase+p.integral(dt,dt+1/fs),1);
        return phase;
    };
    std::array<std::optional<Polynomial>,7> polys;
    auto for_signal=[&](double target,Signal kind)->const Polynomial& {
        auto& p=polys[static_cast<std::size_t>(kind)];
        if(!p)p=polynomial(target,kind);
        return *p;
    };
    for(std::size_t i=0;i<audio.size();++i) {
        const double dt=double(i)/fs,utc=origin+dt;
        const auto index=static_cast<std::uint64_t>(first+static_cast<std::int64_t>(i));
        // Unit-variance triangular noise. RMS is defined across 0–4 kHz.
        const double noise=.06*std::sqrt(6.)*(uniform(index*2)-uniform(index*2+1));
        IQ signal{};
        auto s=slot(f,utc);
        if(f.elevation_deg<=0&&s.kind!=Signal::interference) s.kind=Signal::quiet;
        if(!f.sender_visible&&s.kind!=Signal::beacon&&s.kind!=Signal::interference)
            s.kind=Signal::quiet;
        if(f.mode.norad==44881&&wrap(utc,7)>=2&&s.kind!=Signal::interference)
            s.kind=Signal::quiet;
        const auto slot_sample=static_cast<std::int64_t>(std::llround(s.start*fs));
        const double elapsed=double(first+static_cast<std::int64_t>(i)-slot_sample)/fs;
        const bool active=elapsed>=0&&elapsed<s.duration;
        if(s.kind!=Signal::quiet&&active) {
            const bool ft=s.kind==Signal::ft4||s.kind==Signal::ft8;
            const auto& symbols=s.kind==Signal::ft4?waves.ft4:waves.ft8;
            const double t=elapsed;
            const double center=listening_center_hz(f.mode);
            const double target=f.mode.norad==43700&&s.kind==Signal::voice?10489700000.:
                f.mode.norad==43700&&s.kind==Signal::cw?10489530000.:
                s.kind==Signal::interference?center+400:
                s.kind==Signal::voice?center-1100:center-300;
            const auto& poly=for_signal(target,s.kind);
            auto& osc=state.main;
            if(!osc.valid||osc.slot!=slot_sample||osc.kind!=s.kind) {
                // Random access starts at the slot phase implied by the
                // current geometry. Contiguous blocks retain integrated phase.
                osc={wrap(poly.integral(dt-t,dt),1),slot_sample,s.kind,true};
            }
            double envelope=1;
            if(s.kind==Signal::cw) {
                const double key=wrap(t,2.4);
                const double start=key<.9?0:key<1.26?.9:1.26;
                const double length=key<.9?.72:key<1.26?.18:.72;
                const double k=key-start;
                envelope=std::clamp(std::min(k,length-k)/.008,0.,1.);
            } else if(s.kind==Signal::voice) {
                envelope=(.45+.35*std::sin(tau*2.3*t)+.2*std::sin(tau*3.7*t));
            }
            const double cycles=advance(osc,poly,dt);
            // At the reference range, -8 dB SNR in 2500 Hz before fading. Range, elevation
            // and a slow fade vary the level. This is a scenario, not a
            // measured receiver power calibration.
            const double reference_range=f.mode.norad==43700?40000.:1000.;
            const double range_factor=std::clamp(reference_range/f.range_km,.05,2.);
            const double elevation=std::clamp(std::sin(f.elevation_deg*std::numbers::pi/180),.04,1.);
            const double fade=.75+.25*std::sin(tau*.19*utc);
            const double amplitude=s.kind==Signal::interference?.04:
                .02671*range_factor*std::sqrt(elevation)*fade;
            const double audio_hz=poly.a+poly.b*dt+poly.c2*dt*dt;
            // Reject distant RF before sampling to avoid an 8 kHz alias.
            // Voice extends up to ~2.3 kHz above its suppressed carrier.
            // The FIR decides which part of the sideband reaches the audio.
            if(audio_hz>=(s.kind==Signal::voice?-2400.:-200.)&&audio_hz<=3000.) {
                const IQ carrier=std::polar(float(amplitude*envelope),float(tau*cycles));
                const auto n=static_cast<std::size_t>(std::llround(t*fs));
                if(ft) {
                    if(n<symbols.size())signal+=carrier*symbols[n];
                } else if(s.kind==Signal::voice) {
                    const auto& voice=waves.voice[n%waves.voice.size()];
                    signal+=carrier*IQ(voice.real,voice.imag);
                } else signal+=carrier;
            }
        } else state.main.valid=false;
        // A direct beacon has one downlink leg. It can remain on during a
        // quiet pass or when the relay has no visible sender.
        if(f.elevation_deg>0&&f.mode.beacon_hz>0&&active_mode(f.mode,utc)) {
            const double t=wrap(utc,2.4);
            const auto& poly=for_signal(f.mode.beacon_hz,Signal::beacon);
            const double hz=poly.a+poly.b*dt+poly.c2*dt*dt;
            auto& osc=state.beacon;
            if(!osc.valid)osc={0,0,Signal::beacon,true};
            const double phase=advance(osc,poly,dt);
            if(hz>=-1200&&hz<=4200&&
               (f.mode.norad!=44881||wrap(utc,7)<2)) {
                const double start=t<.9?0:t<1.26?.9:1.26;
                const double length=t<.9?.72:t<1.26?.18:.72;
                const double k=t-start;
                const double env=f.mode.norad==39444?1.:std::clamp(std::min(k,length-k)/.008,0.,1.);
                const double amp=.045*std::clamp(1000/f.range_km,.05,2.)*
                    std::sqrt(std::max(0.,std::sin(f.elevation_deg*std::numbers::pi/180)));
                if(f.mode.norad==39444) {
                    // Approximate 1200 baud BPSK telemetry with deterministic
                    // symbols. This is an energy reference, not decodable telemetry.
                    const auto bit=static_cast<std::uint64_t>(std::floor(utc*1200));
                    signal+=float((hash(bit)&1)?1.:-1.)*std::polar(float(amp*env),float(tau*phase));
                } else signal+=std::polar(float(amp*env),float(tau*phase));
            }
        } else state.beacon.valid=false;
        audio[i]=static_cast<float>(noise)+state.receive(signal,waves);
    }
}
}
