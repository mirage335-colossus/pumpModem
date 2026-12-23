#include "datapump/satellite/traffic.hpp"
#include "datapump/satellite/uplink.hpp"
#include "datapump/satellite/recovery.hpp"
#include "datapump/satellite/path_loss.hpp"
#include "datapump/satellite/places.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/legacy/modem.hpp"
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace datapump::satellite {
namespace {
constexpr double fs=8000, c=299792.458, tau=2*std::numbers::pi;
constexpr double noise_rms=.06;
constexpr double noise_2500=noise_rms*noise_rms*2500/(fs/2);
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
int grid_index(Site site) {
    const int lon=std::min(179,static_cast<int>((site.longitude_deg+180)/2));
    const int lat=std::min(179,static_cast<int>(site.latitude_deg+90));
    return lat*180+lon;
}
double distance_km(Site a,Site b) {
    constexpr double rad=std::numbers::pi/180;
    const double lat=std::sin((a.latitude_deg-b.latitude_deg)*rad/2);
    const double lon=std::sin((a.longitude_deg-b.longitude_deg)*rad/2);
    const double h=lat*lat+std::cos(a.latitude_deg*rad)*std::cos(b.latitude_deg*rad)*lon*lon;
    return 2*6371.*std::asin(std::sqrt(std::clamp(h,0.,1.)));
}
bool finite(const TrafficFrame& f) {
    return std::isfinite(f.utc)&&std::abs(f.utc)<1e11&&std::isfinite(f.dial_hz)&&
      std::isfinite(f.downlink_rate_km_s)&&std::isfinite(f.downlink_accel_km_s2)&&
      std::isfinite(f.range_km)&&f.range_km>0&&std::isfinite(f.elevation_deg)&&
      std::isfinite(f.uplink_rate_km_s)&&std::isfinite(f.uplink_accel_km_s2)&&
      std::isfinite(f.dial_rate_hz_s)&&std::abs(f.sender.latitude_deg)<=90&&
      std::abs(f.sender.longitude_deg)<=180&&std::isfinite(f.gain_db)&&
      std::isfinite(f.uplink_range_km)&&f.uplink_range_km>=0&&
      (!f.uplink_step_rate_km_s||std::isfinite(*f.uplink_step_rate_km_s))&&
      std::isfinite(f.altitude_km)&&f.altitude_km>=0&&
      std::isfinite(f.uplink_elevation_deg)&&std::isfinite(f.health.frequency_hz)&&
      std::isfinite(f.health.frequency_rate_hz_s)&&std::isfinite(f.health.fade_db);
}
struct Slot {Signal kind;double start,duration;};
enum class Load { silent, sparse, regular, busy };
Load load(const Mode& mode,double utc) {
    // Repeatable hour-long regimes span multiple short listening dwells.
    // These exercise different conditions, not measured duty fractions.
    using enum Load;
    constexpr Load rs44[]={busy,regular,sparse,busy,silent,regular,sparse,busy};
    constexpr Load jo97[]={busy,silent,sparse,busy,regular,sparse,silent,regular};
    constexpr Load ao73[]={regular,silent,sparse,silent,silent,sparse,regular,silent};
    constexpr Load analog[]={regular,regular,sparse,silent,regular,sparse,silent,regular};
    const int hour=static_cast<int>(wrap(std::floor(utc/3600),8));
    switch(mode.norad) {
    case 44909:return rs44[hour];
    case 43803:return jo97[hour];
    case 39444:return ao73[hour];
    case 43700:return regular;
    default:return analog[hour];
    }
}
Slot slot(const Mode& mode,bool historical,double utc) {
    // Illustrative active-pass scenario. Stagger callers by whole UTC slots
    // within two-minute intervals. Preserve quiet intervals on both sides
    // of a burst without letting a changing phase truncate an earlier burst.
    const double turn=std::floor(utc/120);
    const int phase=mode.norad==7530?0:static_cast<int>(wrap(turn*(1+mode.norad%5),4));
    const double cycle=turn*120+15*std::min(phase,2);
    const double t=utc-cycle;
    const bool digital=mode.norad==44909||mode.norad==43803||mode.norad==39444||
        mode.norad==43700||(mode.norad==24278&&historical);
    if(digital&&wrap(utc,600)>=588)return {Signal::interference,std::floor(utc/600)*600+588,12};
    const auto activity=load(mode,utc);
    if(t<0||activity==Load::silent)return {Signal::quiet,cycle,120};
    if(activity==Load::sparse) {
        // Occasional CW only, leaving several minutes without relay traffic.
        if(wrap(turn,3)==0&&t>=60&&t<72)return {Signal::cw,cycle+60,12};
        return {Signal::quiet,cycle,120};
    }
    if(!digital) {
        if(t>=15&&t<39)return {Signal::voice,cycle+15,24};
        if(t>=60&&t<72)return {Signal::cw,cycle+60,12};
        return {Signal::quiet,cycle,120};
    }
    // Slots follow FT4's 7.5 s and FT8's 15 s UTC grids.
    const bool ft8=mode.norad==43700||mode.norad==24278||(mode.norad==44909&&
        (static_cast<long long>(turn)%4==0));
    if(t<7.5)return {Signal::ft4,cycle+.452,5.04};
    if(t<15)return {Signal::ft4,cycle+7.5+.452,5.04};
    if(t<30)return {ft8?Signal::ft8:Signal::ft4,cycle+15+(ft8?.5:.452),ft8?12.64:5.04};
    if(t<37.5)return {Signal::ft4,cycle+30+.452,5.04};
    if(t<45)return {Signal::ft4,cycle+37.5+.452,5.04};
    if(t<65)return {Signal::voice,cycle+45,20};
    if(t<77)return {Signal::cw,cycle+65,12};
    return {Signal::quiet,cycle,120};
}
double cw_envelope(double elapsed) {
    const double t=wrap(elapsed,2.4);
    const double start=t<.9?0:t<1.26?.9:1.26;
    const double length=t<.9?.72:t<1.26?.18:.72;
    const double k=t-start;
    return std::clamp(std::min(k,length-k)/.008,0.,1.);
}
double tone_offset(const TrafficFrame& f,double dt,double target,Signal kind,
                   double step_age=0,bool next_step=false) {
    const auto& m=f.mode;
    const double vd=f.downlink_rate_km_s+dt*f.downlink_accel_km_s2;
    const double vu=f.uplink_rate_km_s+dt*f.uplink_accel_km_s2;
    const double dial=f.dial_hz+dt*f.dial_rate_hz_s;
    if(kind==Signal::interference)return target-dial; // Fixed terrestrial RF.
    if(kind==Signal::beacon) {
        if(m.norad!=43700)return target*(1-vd/c)-dial;
        // GPS-disciplined nominal uplink, no assumed ground pre-correction.
        const double up=m.uplink_hz+(target-m.downlink_hz);
        const double vb=f.beacon_up.rate_km_s+dt*f.beacon_up.accel_km_s2;
        return (target-up*vb/c)*(1-vd/c)-dial+f.health.frequency_hz+dt*f.health.frequency_rate_hz_s;
    }
    const double sign=m.inverting?-1:1;
    // Digital callers largely compensate their uplink. Voice is fixed
    // frequency and the example CW operator makes partial corrections.
    constexpr double tracking[]={.999,.998,.94};
    const double correction=kind==Signal::voice?0.:kind==Signal::cw?.60:tracking[f.peer%3];
    const double desired=m.uplink_hz+sign*(target-m.downlink_hz);
    double sent=desired*(1+correction*vu/c);
    if(kind==Signal::ft4||kind==Signal::ft8) {
        switch(f.ft_uplink) {
        case FtUplink::mixed: break; // Preserve the original peer-dependent model.
        case FtUplink::compensated:
            sent=desired/(1-vu/c);
            break;
        case FtUplink::fixed:
            sent=desired;
            break;
        case FtUplink::stepped: {
            // Hold the last 30-second frequency command. Derivative probes
            // must use the same command even when dt crosses a step.
            const double step_v=next_step?
                f.uplink_rate_km_s+(30-step_age)*f.uplink_accel_km_s2:
                f.uplink_step_rate_km_s.value_or(
                    f.uplink_rate_km_s-step_age*f.uplink_accel_km_s2);
            // A bounded, slowly varying ground-oscillator error is separate
            // from the command. It is illustrative and caller dependent.
            const double drift=2*std::sin(tau*(wrap(f.utc+dt,600.)/600.+(f.peer%3)/3.));
            sent=desired/(1-step_v/c)+drift;
            break;
        }
        }
    }
    const double at_sat=sent*(1-vu/c);
    const double down=m.downlink_hz+sign*(at_sat-m.uplink_hz);
    return down*(1-vd/c)-dial+f.health.frequency_hz+dt*f.health.frequency_rate_hz_s;
}

}

namespace {
constexpr double busy_background=.72;
RelayBudget geo_beacon_budget(const TrafficFrame& f,double other_watts) {
    if(!f.health.beacon)return {};
    const Position tx{0,0,f.altitude_km,0,f.beacon_up.elevation_deg,f.beacon_up.range_km,0};
    const Position rx{0,0,f.altitude_km,0,f.elevation_deg,f.range_km,0};
    return relay_budget(f.mode,tx,rx,{target_eirp_dbw(f.mode,38000.),transponder(f.mode),other_watts},
                        std::clamp(f.gain_db,-12.,40.),f.noise,f.health,f.relay_model);
}
double demand_watts(const RelayBudget& b) {return std::pow(10.,b.demand_eirp_dbw/10.);}
}

RelayBudget traffic_budget(const TrafficFrame& f,TrafficSignal signal) {
    if(f.mode.receive_only())return {};
    const bool geo=f.mode.norad==43700;
    const double reference_up=geo?38000.:(f.mode.norad==44909?1500.:1000.);
    const double range=f.uplink_range_km>0?f.uplink_range_km:reference_up;
    const unsigned peer=f.peer%3;
    constexpr double levels[]={1.,1.5,.8};
    // Per-carrier EIRP assumptions, with no claim to measured allocation.
    // QO-100 includes payload beam gain and an equipped uplink station.
    double watts=geo?1.:.001*levels[peer]*levels[peer];
    double control_db=0;
    const bool controlled=signal!=TrafficSignal::analog&&peer!=2&&
        (f.mode.norad==44909||f.mode.norad==43803||f.mode.norad==39444);
    const bool fixed_ft4=!geo&&signal==TrafficSignal::ft4&&f.ft4_callers==Ft4Callers::four_watts;
    if(controlled&&!fixed_ft4) {
        const bool stronger=peer==1;
        watts=(f.mode.norad==44909?.005:.0005)*(stronger?2.:1.);
        // The Cedar Park recordings constrain the *received* FT4 level.
        // Represent the spread as equivalent drive under the reference
        // losses. These are scenarios, not measured spacecraft allocations.
        // See _ref/satellite/Astra-6.3/ft4-received-levels.md.
        if(stronger&&signal==TrafficSignal::ft4&&f.ft4_callers!=Ft4Callers::reference&&
           (f.mode.norad==44909||f.mode.norad==43803)) {
            const bool rs=f.mode.norad==44909;
            const double low=rs?.2:.005,high=rs?.8:.0125;
            // Fixed by caller rather than draw per block, retry or decode.
            // Zero is the original fixed example in standalone replays.
            // The middle field case reproduces the two retained frame
            // levels after the synthetic fade. It is not a fitted gain.
            const double field=rs?.520:.006;
            const auto tier=f.ft4_callers==Ft4Callers::strong?3u:
                f.ft4_callers==Ft4Callers::field?2u:
                f.caller_id?unsigned(hash(f.caller_id)%4):0u;
            if(tier)watts=tier==1?low:tier==2?field:high;
        }
        const double reach=reference_up*(stronger?2.:1.5);
        const double required=20*std::log10(range/reference_up)+
            path_loss_db(f.mode.uplink_hz,range,f.uplink_elevation_deg)-
            free_space_loss_db(f.mode.uplink_hz,range)-3;
        control_db=std::min(required,20*std::log10(reach/reference_up));
    }
    const Position up{0,0,f.altitude_km,0,f.uplink_elevation_deg,range,0};
    const Position down{0,0,f.altitude_km,0,f.elevation_deg,f.range_km,0};
    // Interpret the caller example at reference gain, then hold the
    // station's drive fixed when experimenting with the spacecraft.
    const auto relay=transponder(f.mode);
    // The matched LEO case starts at the distant antenna. No range control.
    const double eirp=fixed_ft4?10*std::log10(4.):
                      10*std::log10(watts)-relay.gain_db()-relay.receive_dbi+
                      free_space_loss_db(f.mode.uplink_hz,reference_up)+3+control_db;
    const double other=geo?demand_watts(geo_beacon_budget(f,0)):
        signal==TrafficSignal::ft4?f.companion_eirp_watts:0;
    return relay_budget(f.mode,up,down,{eirp,relay,other},std::clamp(f.gain_db,-12.,40.),
                        f.noise,f.health,f.relay_model);
}

void share_ft4_load(TrafficFrame& a,TrafficFrame& b) {
    if(slot(a.mode,a.historical_digital,a.utc).kind!=Signal::ft4)return;
    // The busy schedule sets aside part of its load for the second caller.
    // Explicit load overrides refer to *unrendered* demand and remain intact.
    const auto prepare=[](TrafficFrame& frame) {
        if(!frame.relay_model.background)
            frame.relay_model.background=frame.health.background*busy_background;
        return frame.sender_visible?demand_watts(traffic_budget(frame)):0.;
    };
    const double first=prepare(a),second=prepare(b);
    a.companion_eirp_watts=second;
    b.companion_eirp_watts=first;
}

std::string maidenhead4(Site site) {
    if(!(std::abs(site.latitude_deg)<=90&&std::abs(site.longitude_deg)<=180))return {};
    const int index=grid_index(site),lon=index%180,lat=index/180;
    return {char('A'+lon/10),char('A'+lat/10),char('0'+lon%10),char('0'+lat%10)};
}

CallerPopulation::CallerPopulation(Site listener) {
    const auto nearby=[&](double lat,double lon) {
        return Site{std::clamp(listener.latitude_deg+lat,-89.99,89.99),
                    std::remainder(listener.longitude_deg+lon,360.),0};
    };
    fallback_={nearby(-2.5,-4),nearby(1.5,-2.5),nearby(4.,5.5)};
    // One station per four-character grid. Use the actual town for the
    // uplink, not the decoded grid center. The preset list is illustrative
    // and does not imply that any real operator was active at these sites.
    std::bitset<180*180> used;
    std::array<std::vector<Caller>,2> bands;
    unsigned id=0;
    for(const auto& city:satellite_places) {
        ++id;
        const double km=distance_km(listener,city.site);
        const auto grid=grid_index(city.site);
        if(!(km>=200&&km<=1600)||used[grid])continue;
        used.set(grid);
        bands[km>=700].push_back({city.site,id});
    }
    if(used.count()<3)return;
    // Interleave regions independently of the catalog's country order.
    // Each station retains the same power and tracking class across calls.
    unsigned n=0;
    for(std::size_t i=0;i<bands.size();++i) {
        auto& band=bands[i];
        std::ranges::sort(band,{},[](const Caller& c){return hash(c.id);});
        auto& population=i==0?nearby_:distant_;
        for(const auto& station:band)population[n++%3].push_back(station);
    }
}

Caller CallerPopulation::caller(const Mode& mode,double utc,unsigned peer) const {
    peer%=3;
    const auto& near=nearby_[peer];
    const auto& far=distant_[peer];
    if((near.empty()&&far.empty())||!(utc>=0&&utc<1e11)||
       (mode.norad!=44909&&mode.norad!=43803&&mode.norad!=39444))
        return {fallback_[peer],0};
    // The 120 s scene leaves a quiet guard before the next group. Stagger
    // the more distant participant between the three classes. The 2:1 mix
    // is a scenario choice, independent of path quality and decoder output.
    const auto turn=static_cast<std::uint64_t>(utc/120)+mode.norad+peer;
    if(near.empty())return far[turn%far.size()];
    if(far.empty())return near[turn%near.size()];
    if(turn%3==2)return far[turn/3%far.size()];
    return near[(2*(turn/3)+turn%3)%near.size()];
}

unsigned traffic_peer(const Mode& mode,double utc,bool historical) {
    const auto s=slot(mode,historical,utc);
    return static_cast<unsigned>(wrap(std::floor(s.start/7.5),3));
}

bool concurrent_caller(const Mode& mode,double utc) {
    // Selected active periods only. Keep the second station on its own RF.
    if(mode.receive_only())return false;
    return load(mode,utc)==Load::busy&&wrap(utc,240)<120;
}

double traffic_demand(const Mode& mode,double utc) {
    if(mode.receive_only()||!std::isfinite(utc)||std::abs(utc)>=1e11)return 0;
    switch(load(mode,utc)) {
    case Load::silent:return 0;
    case Load::sparse:return .08;
    case Load::regular:return .38;
    case Load::busy:return concurrent_caller(mode,utc)?1.:busy_background;
    }
    return 0;
}

double listening_center_hz(const Mode& m) {
    switch(m.norad) {
    // Receive only. The dial is 1550 Hz below this center before Doppler.
    // RS-44 balances .610894 and .613000 MHz in the 400–2515 Hz
    // first-tone interval. Keep the translator trim independent.
    case 44909:return 435610490.+1550.;
    // JO-97 spans almost the entire nominal 300–2700 Hz USB filter.
    // Lower the previous USB dial by three FT4 spacings (62.5 Hz)
    // rounded to whole Hz. Keep 145856008 and 145858300 + 62.5 Hz
    // at least 20 Hz inside the filter. See second-pass.md.
    case 43803:return 145855688.+1550.;
    case 39444:return 145954000;
    case 43700:return 10489541550.; // 10489.540 MHz USB dial + 1550 Hz
    default:return m.downlink_hz;
    }
}
namespace {
// Keep analytic USB until after channel filtering. Taking the real part
// first would fold negative-frequency sidebands back into the passband.
using IQ=std::complex<float>;
constexpr int filter_size=129;
struct KeyedMark {double start,end;};
const std::vector<KeyedMark>& lasar_marks() {
    // Illustrative CW message and cadence for the observed beacon. These
    // timings are a simulation scenario, not a measured spacecraft schedule.
    static const auto marks=[] {
        constexpr std::string_view message="DE OK0LSR FROM LASARSAT AR";
        std::vector<KeyedMark> result;
        double t=0;
        for(char c:message) {
            if(c==' ') {t+=4;continue;} // previous character already added 3 units
            const auto symbols=legacy::detail::morse_code(c);
            for(std::size_t i=0;i<symbols.size();++i) {
                const double length=symbols[i]=='-'?3:1;
                result.push_back({t*.060,(t+length)*.060});
                t+=length+(i+1==symbols.size()?3:1);
            }
        }
        return result;
    }();
    return marks;
}
double lasar_envelope(double utc) {
    const double cycle=wrap(utc,260.);
    const double t=cycle<120?cycle:cycle-120;
    const auto& marks=lasar_marks();
    const auto next=std::upper_bound(marks.begin(),marks.end(),t,
        [](double x,const KeyedMark& mark){return x<mark.start;});
    if(next==marks.begin())return 0;
    const auto& mark=*std::prev(next);
    if(t>=mark.end)return 0;
    return std::clamp(std::min(t-mark.start,mark.end-t)/.005,0.,1.);
}
double fm_occupancy(int norad,double utc) {
    // Illustrative intermittent voice activity, not a measured schedule or
    // assertion that a repeater is enabled. Smooth switching avoids clicks.
    const double t=wrap(utc+norad%83,180.);
    const double a=t<24?std::min(t,24-t):t>=67&&t<83?std::min(t-67,83-t):0;
    return std::clamp(a/.02,0.,1.);
}
double fm_phase(double utc) {
    // Speech-like modulation of a constant-envelope FM carrier. A narrow
    // SSB filter receives only the portion of the FM spectrum in its passband.
    // These tones and syllabic envelope are synthetic, with no decoded text.
    const double t=wrap(utc,1.);
    const double syllable=.35+.65*std::pow(std::sin(tau*t*3),2);
    return syllable*(2*std::sin(tau*317*t)+1.4*std::sin(tau*537*t)+
        std::sin(tau*907*t)+.5*std::sin(tau*1319*t)+.25*std::sin(tau*1831*t))/tau;
}
// A swept FM carrier can be an entire 8 kHz audio sample rate away.
// Modulate and reject images at 32 kHz before projecting into the existing
// narrow USB filter. Otherwise the search can "find" a carrier at ±8 kHz.
constexpr int fm_factor=4, fm_rate=32000, fm_taps=65;
struct FmWaveform {
    std::array<IQ,fm_rate> modulation;
    std::array<IQ,fm_taps> antialias;
    FmWaveform() {
        for(int i=0;i<fm_rate;++i)
            modulation[i]=std::polar(1.f,float(tau*fm_phase(double(i)/fm_rate)));
        for(int i=0;i<fm_taps;++i) {
            const int k=i-fm_taps/2;
            const double arg=tau*i/(fm_taps-1);
            const double window=.42-.5*std::cos(arg)+.08*std::cos(2*arg);
            const double sinc=k?std::sin(tau*4000*k/fm_rate)/(std::numbers::pi*k):8000./fm_rate;
            antialias[i]=float(window*sinc)*std::polar(1.f,float(tau*1500*k/fm_rate));
        }
    }
};
struct Waveforms {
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
            constexpr double half_width=(usb_high_hz-usb_low_hz)/2;
            constexpr double center=(usb_high_hz+usb_low_hz)/2;
            const double sinc=k?std::sin(tau*half_width*k/fs)/(std::numbers::pi*k):2*half_width/fs;
            usb[i]=float(window*sinc)*std::polar(1.f,float(tau*center*k/fs));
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
    BurstCoverage coverage;
    double burst_energy=0;
    std::int64_t next=0;
    double mode_down=0,mode_up=0;
    // Cache the currently addressed waveform, not a generic hard-coded grid.
    // The receiver only sees the noisy projection of the encoded symbols.
    std::vector<IQ> symbols;
    Signal encoded=Signal::quiet;
    Site sender;
    unsigned peer=0,caller_id=0;
    void encode(const TrafficFrame& f,Signal kind) {
        if(kind==encoded&&peer==f.peer&&caller_id==f.caller_id&&sender.latitude_deg==f.sender.latitude_deg&&
           sender.longitude_deg==f.sender.longitude_deg)return;
        constexpr const char* calls[]={"K1ABC","W2XYZ","N3DEF"};
        std::string call=calls[f.peer%3];
        if(f.caller_id) {
            // One-letter synthetic prefix. The FT codec expands two-letter
            // prefixes starting with Q to the special 3X series on decode.
            static_assert(std::size(satellite_places)<=26*26*26);
            const auto id=f.caller_id-1;
            call={'Q','0',char('A'+id/676%26),char('A'+id/26%26),char('A'+id%26)};
        }
        const auto grid=maidenhead4(f.sender);
        const auto mode=kind==Signal::ft4?legacy::Mode::ft4:legacy::Mode::ft8;
        symbols=legacy::ftx_baseband(mode,"CQ "+call+" "+grid);
        sender=f.sender;peer=f.peer;caller_id=f.caller_id;encoded=kind;
    }
    std::array<IQ,2*fm_taps> wide{};
    int wide_head=0,wide_remaining=0;
    IQ fm_sample(std::int64_t index,double amplitude,double phase,double hz) {
        if(!amplitude&&!wide_remaining)return {};
        static const FmWaveform fm;
        if(amplitude)wide_remaining=fm_taps;
        const auto start=(index%8000+8000)%8000*fm_factor;
        for(int j=0;j<fm_factor;++j) {
            const IQ signal=amplitude?fm.modulation[start+j]*
                std::polar(float(amplitude),float(tau*(phase+hz*j/fm_rate))):IQ{};
            if(--wide_head<0)wide_head=fm_taps-1;
            wide[wide_head]=wide[wide_head+fm_taps]=signal;
        }
        wide_remaining=std::max(0,wide_remaining-fm_factor);
        IQ sum{};
        for(int j=0;j<fm_taps;++j)sum+=fm.antialias[j]*wide[wide_head+j];
        return sum;
    }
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
BurstCoverage Traffic::render(const TrafficFrame& f,std::span<float> audio) {
    BurstCoverage finished;
    if(audio.size()>1000)throw std::invalid_argument("Satellite audio block exceeds 125 ms");
    if(!finite(f)) {reset();std::fill(audio.begin(),audio.end(),0);return {};}
    const auto first=static_cast<std::int64_t>(std::llround(f.utc*fs));
    const double origin=double(first)/fs;
    static const Waveforms waves;
    auto& state=*impl_;
    if(first!=state.next||state.mode_down!=f.mode.downlink_hz||state.mode_up!=f.mode.uplink_hz) {
        reset();
    }
    state.mode_down=f.mode.downlink_hz;state.mode_up=f.mode.uplink_hz;
    state.next=first+static_cast<std::int64_t>(audio.size());
    if(f.mode.receive_only()) {
        // A directly radiated keyed carrier has no ground caller or
        // transponder budget. Keep the direct path independent of relay
        // state, and send only audio to the ordinary detector.
        const double ground=noise_budget(f.mode,f.elevation_deg,0.,f.noise).ground_system_kelvin;
        const double gain=std::pow(10.,std::clamp(f.gain_db,-12.,40.)/20);
        const double distance=std::clamp(1000./f.range_km,.05,2.);
        const double elevation=std::max(0.,std::sin(f.elevation_deg*std::numbers::pi/180));
        const double amplitude=(f.mode.fm_only?.075:.045)*gain*distance*std::sqrt(elevation*500/ground);
        const double a=tone_offset(f,0,f.mode.downlink_hz,Signal::beacon);
        const double plus=tone_offset(f,1,f.mode.downlink_hz,Signal::beacon);
        const double minus=tone_offset(f,-1,f.mode.downlink_hz,Signal::beacon);
        const double b=(plus-minus)*.5, c2=(plus+minus)*.5-a;
        auto& osc=state.beacon;
        if(!osc.valid)osc={0,0,Signal::beacon,true};
        for(std::size_t i=0;i<audio.size();++i) {
            const double dt=double(i)/fs,utc=origin+dt;
            const auto index=static_cast<std::uint64_t>(first+static_cast<std::int64_t>(i));
            const double noise=f.auxiliary?0.:noise_rms*std::sqrt(6.)*(uniform(index*2)-uniform(index*2+1));
            const double phase=osc.phase;
            const double end=dt+1/fs;
            osc.phase=wrap(phase+(end-dt)*(a+.5*b*(dt+end)+c2*(dt*dt+dt*end+end*end)/3),1);
            const double hz=a+b*dt+c2*dt*dt;
            const bool visible=!f.auxiliary&&f.elevation_deg>0;
            IQ signal{};
            if(f.mode.fm_only) {
                const double env=visible&&hz>=-7500&&hz<=10500?fm_occupancy(f.mode.norad,utc):0;
                signal=state.fm_sample(first+static_cast<std::int64_t>(i),amplitude*env,phase,hz);
            } else if(visible&&f.health.beacon&&hz>=-1200&&hz<=4200) {
                const double env=lasar_envelope(utc);
                if(env)signal=std::polar(float(amplitude*env),float(tau*phase));
            }
            audio[i]=static_cast<float>(noise)+state.receive(signal,waves);
        }
        return {};
    }
    // Map physical C/N0 onto normalized receiver audio. The scalar ratio
    // includes independent spacecraft and ground noise exactly once.
    // The normalized floor is fixed so AGC/display gain cannot improve SNR.
    const bool geo=f.mode.norad==43700;
    const double gain=std::pow(10.,(std::clamp(f.gain_db,-12.,40.)-(geo?31.3:0.))/20);
    const double distance=std::clamp((geo?40000.:1000.)/f.range_km,.05,2.);
    const double elevation=std::max(0.,std::sin(f.elevation_deg*std::numbers::pi/180));
    const double down=gain*distance;
    const auto peak=[](double cn0) {
        return std::sqrt(2*noise_2500*std::pow(10.,(cn0-10*std::log10(2500.))/10.));
    };
    const auto analog_budget=traffic_budget(f,TrafficSignal::analog);
    // At most 125 ms per block, with >450 ms from each slot boundary
    // until modulation begins. No block can contain both FT modes.
    const auto active_slot=slot(f.mode,f.historical_digital,origin);
    const auto digital_budget=traffic_budget(f,active_slot.kind==Signal::ft8?
                                             TrafficSignal::ft8:TrafficSignal::ft4);
    const double relay=peak(analog_budget.cn0_db_hz);
    const double digital=peak(digital_budget.cn0_db_hz);
    // Direct beacon retains its illustrative reference amplitude but its
    // ground thermal temperature follows the selected receiver scenario.
    const auto temperatures=noise_budget(f.mode,f.elevation_deg,f.altitude_km,f.noise);
    double beacon=.045*down*std::sqrt(elevation*500/temperatures.ground_system_kelvin)*
        std::pow(10.,std::min(0.,f.health.fade_db)/20.);
    double beacon_shared=beacon,caller_alone=relay;
    if(geo&&!f.auxiliary&&f.health.beacon) {
        // QO-100 uses the same caller drive in the FT and analog slots.
        // Precompute each keyed combination once, then select by sample,
        // even when the competing signal falls outside the USB window.
        auto alone=f;
        alone.health.beacon=false;
        caller_alone=peak(traffic_budget(alone,TrafficSignal::analog).cn0_db_hz);
        beacon=peak(geo_beacon_budget(f,0).cn0_db_hz);
        beacon_shared=peak(geo_beacon_budget(f,demand_watts(analog_budget)).cn0_db_hz);
    }
    struct Polynomial {
        double a,b,c2;
        double integral(double x,double y) const {
            return (y-x)*(a+.5*b*(x+y)+c2*(x*x+x*y+y*y)/3);
        }
    };
    const double step_age=wrap(f.utc,30.);
    auto polynomial=[&](double target,Signal kind,bool next_step) {
        const double a=tone_offset(f,0,target,kind,step_age,next_step);
        const double plus=tone_offset(f,1,target,kind,step_age,next_step),
                     minus=tone_offset(f,-1,target,kind,step_age,next_step);
        Polynomial p{a,(plus-minus)*.5,(plus+minus)*.5-a};
        if(kind!=Signal::beacon&&kind!=Signal::interference) {
            const auto& link=kind==Signal::ft4||kind==Signal::ft8?digital_budget:analog_budget;
            p.a+=link.pulling_hz;
            p.b+=link.pulling_hz_s;
        }
        return p;
    };
    auto advance=[](Impl::Oscillator& osc,const Polynomial& p,double dt) {
        const double phase=osc.phase;
        osc.phase=wrap(phase+p.integral(dt,dt+1/fs),1);
        return phase;
    };
    std::array<std::optional<Polynomial>,14> polys;
    auto for_signal=[&](double target,Signal kind,bool next_step=false)->const Polynomial& {
        auto& p=polys[static_cast<std::size_t>(kind)+(next_step?7:0)];
        if(!p)p=polynomial(target,kind,next_step);
        return *p;
    };
    for(std::size_t i=0;i<audio.size();++i) {
        const double dt=double(i)/fs,utc=origin+dt;
        const auto index=static_cast<std::uint64_t>(first+static_cast<std::int64_t>(i));
        // Unit-variance triangular noise. RMS is defined across 0–4 kHz.
        const double noise=f.auxiliary?0.:noise_rms*std::sqrt(6.)*(uniform(index*2)-uniform(index*2+1));
        IQ signal{};
        const double beacon_envelope=geo?cw_envelope(utc):0.;
        double beacon_level=beacon;
        auto s=slot(f.mode,f.historical_digital,utc);
        if(f.auxiliary&&s.kind!=Signal::ft4)s.kind=Signal::quiet;
        if(!f.health.relay&&s.kind!=Signal::interference)s.kind=Signal::quiet;
        if(f.elevation_deg<=0&&s.kind!=Signal::interference) s.kind=Signal::quiet;
        if(!f.sender_visible&&s.kind!=Signal::beacon&&s.kind!=Signal::interference)
            s.kind=Signal::quiet;
        const auto slot_sample=static_cast<std::int64_t>(std::llround(s.start*fs));
        const double elapsed=double(first+static_cast<std::int64_t>(i)-slot_sample)/fs;
        const bool active=elapsed>=0&&elapsed<s.duration;
        if(s.kind!=Signal::quiet&&active) {
            const bool ft=s.kind==Signal::ft4||s.kind==Signal::ft8;
            const double t=elapsed;
            // Keep the synthetic population independent of the new
            // receive alignment so changing a dial cannot move the callers.
            const double center=f.mode.norad==43803?145858000.:
                                f.mode.norad==44909?435613000.:listening_center_hz(f.mode);
            const double target=f.mode.norad==43700&&s.kind==Signal::voice?10489700000.:
                f.mode.norad==43700&&s.kind==Signal::cw?10489530000.:
                s.kind==Signal::interference?center+400:
                s.kind==Signal::voice?center-1100:
                f.auxiliary?(f.mode.norad==44909?435611250.:center+350):center-300;
            const bool next_step=ft&&f.ft_uplink==FtUplink::stepped&&dt>=30-step_age;
            const auto& poly=for_signal(target,s.kind,next_step);
            auto& osc=state.main;
            if(!osc.valid||osc.slot!=slot_sample||osc.kind!=s.kind) {
                if(ft) {
                    state.encode(f,s.kind);
                    const bool contiguous=first+static_cast<std::int64_t>(i)==slot_sample;
                    state.coverage={contiguous,contiguous,s.kind==Signal::ft8};
                    state.burst_energy=0;
                }
                // Random access starts at the slot phase implied by the
                // current geometry. Contiguous blocks retain integrated phase.
                osc={wrap(poly.integral(dt-t,dt),1),slot_sample,s.kind,true};
            }
            double envelope=1;
            if(s.kind==Signal::cw) {
                envelope=cw_envelope(t);
            } else if(s.kind==Signal::voice) {
                envelope=(.45+.35*std::sin(tau*2.3*t)+.2*std::sin(tau*3.7*t));
            }
            const double cycles=advance(osc,poly,dt);
            const double fade=.75+.25*std::sin(tau*(.19*utc+f.peer/3.));
            const bool other_keyed=geo&&beacon_envelope>0;
            const double level=geo&&!other_keyed?caller_alone:(ft?digital:relay);
            const double amplitude=s.kind==Signal::interference?.04:level*fade;
            const double audio_hz=poly.a+poly.b*dt+poly.c2*dt*dt;
            const auto n=static_cast<std::size_t>(std::llround(t*fs));
            if(other_keyed&&s.kind!=Signal::interference&&envelope>0&&
               (!ft||n<state.symbols.size()))beacon_level=beacon_shared;
            if(ft) {
                // Count a complete path only if this listener stayed with
                // the relay from the first sample. Check the lowest and
                // highest nominal tone against the modeled USB filter.
                const double span=s.kind==Signal::ft4?3/.048:7/.160;
                state.coverage.in_band&=audio_hz>=usb_low_hz&&audio_hz+span<=usb_high_hz;
                if(n<state.symbols.size())
                    state.burst_energy+=amplitude*amplitude*std::norm(state.symbols[n]);
                if(n+1==state.symbols.size()&&state.coverage.complete) {
                    finished=state.coverage;
                    const double power=state.burst_energy/(2*state.symbols.size());
                    finished.snr_db=10*std::log10(std::max(1e-30,power/noise_2500));
                }
            }
            // Reject distant RF before sampling to avoid an 8 kHz alias.
            // Voice extends up to ~2.3 kHz above its suppressed carrier.
            // The FIR decides which part of the sideband reaches the audio.
            if(audio_hz>=(s.kind==Signal::voice?-2400.:-200.)&&audio_hz<=3000.) {
                const IQ carrier=std::polar(float(amplitude*envelope),float(tau*cycles));
                if(ft) {
                    if(n<state.symbols.size())signal+=carrier*state.symbols[n];
                } else if(s.kind==Signal::voice) {
                    const auto& voice=waves.voice[n%waves.voice.size()];
                    signal+=carrier*IQ(voice.real,voice.imag);
                } else signal+=carrier;
            }
        } else state.main.valid=false;
        // The beacon is independent of the selected traffic sender.
        // Only the ground-generated QO-100 beacon needs a powered relay.
        if(!f.auxiliary&&f.elevation_deg>0&&f.mode.beacon_hz>0&&f.health.beacon) {
            // The two TO-108 carriers cannot both enter this USB window.
            const auto& poly=for_signal(nearest_beacon_hz(f.mode,f.dial_hz+1550.),Signal::beacon);
            const double hz=poly.a+poly.b*dt+poly.c2*dt*dt;
            auto& osc=state.beacon;
            if(!osc.valid)osc={0,0,Signal::beacon,true};
            const double phase=advance(osc,poly,dt);
            if(hz>=-1200&&hz<=4200) {
                const double env=(f.mode.norad==39444||f.mode.norad==44881)?1.:
                    geo?beacon_envelope:cw_envelope(utc);
                if(f.mode.norad==39444) {
                    // Approximate 1200 baud BPSK telemetry with deterministic
                    // symbols. This is an energy reference, not decodable telemetry.
                    const auto bit=static_cast<std::uint64_t>(std::floor(utc*1200));
                    signal+=float((hash(bit)&1)?1.:-1.)*std::polar(float(beacon_level*env),float(tau*phase));
                } else signal+=std::polar(float(beacon_level*env),float(tau*phase));
            }
        } else state.beacon.valid=false;
        audio[i]=static_cast<float>(noise)+state.receive(signal,waves);
    }
    return finished;
}
}
