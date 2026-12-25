#include "simulation.hpp"
#include "plan.hpp"

#include "datapump/legacy/ftx.hpp"
#include "datapump/legacy/session.hpp"
#include "datapump/satellite/noise.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/storage.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <numbers>
#include <mutex>
#include <span>
#include <stdexcept>

namespace datapump::gui::recovery_ui {
namespace {
constexpr int fs=8000;
constexpr double earth=6371.,c=299792.458,tau=2*std::numbers::pi,rad=tau/360.;
constexpr double noise_rms=.01;
constexpr double solar_epoch=1798070400.; // hypothetical UTC epoch: 2026-12-24
constexpr double solar_period=5.*86400.;
constexpr double solar_phase=86400.;
constexpr double solar_window=15.*3600.;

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
    bool solar_online=true;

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
           scenario==Scenario::displaced||(no_orbit(scenario)&&mode.norad==44881)||
           solar_scenario(scenario)) {
            // Stress sensitivity and the shared amplifier independently.
            // TO-108 values follow the stressed scenario in spacecraft-health.md.
            state.available=(mode.norad==44881||solar_scenario(scenario))?.29:.40;
            state.gain_db=-4.;
            state.background=.04;
        }
        return satellite::relay_budget(mode,p.up,p.down,
            {10*std::log10(watts),satellite::transponder(mode)},rx_gain,
            satellite::NoiseEnvironment::typical,state);
    }
    double gate(double utc) const {
        if(scenario==Scenario::silent)return 0.;
        if(solar_scenario(scenario)&&!solar_online)return 0.;
        const bool random=scenario==Scenario::random||scenario==Scenario::cold_random||
                          scenario==Scenario::solar_random;
        const bool solar_cycle=scenario==Scenario::solar_gaps||scenario==Scenario::solar_random;
        if(!random&&scenario!=Scenario::intermittent&&
           !(no_orbit(scenario)&&mode.norad==44881)&&!solar_cycle)return 1.;
        const auto cycle=satellite::relay_cycle(mode);
        const double period=solar_cycle?7.:(cycle.period_seconds>0?cycle.period_seconds:7.);
        const double on=solar_cycle?2.:(cycle.on_seconds>0?cycle.on_seconds:2.);
        if(no_orbit(scenario)&&!solar_scenario(scenario))utc+=period*uniform(seed+15);
        const double block=std::floor(utc/period);
        double age=utc-block*period,width=on;
        if(random) {
            const auto key=seed+std::uint64_t(std::int64_t(block))*7;
            if(uniform(key)<.12)return 0.; // sometimes miss an entire opening
            width=.55+3.3*uniform(key+1);
            age-=(period-width)*uniform(key+2);
        } else if(!no_orbit(scenario)) {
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
void add_noise(std::span<float> raw,std::int64_t base,std::uint64_t seed) {
    for(std::size_t i=0;i<raw.size();++i) {
        const auto key=(std::uint64_t(base)+i)*2+seed;
        raw[i]=float(noise_rms*std::sqrt(6.)*(uniform(key)-uniform(key+1)));
    }
}

// The remote operator has selected the uplink sideband for this relay.
// In both senses FT4 is upright. Integrate phase even during dropouts.
constexpr int step=fs/50;
void mix_block(std::span<float> raw,std::int64_t base,std::span<const std::complex<float>> signal,
               int k,std::int64_t sample,double now,double hz,double next_hz,double cn0,
               const Channel& channel,bool interference,double& phase,double& signal_seconds) {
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
                   audio>=300.&&audio+62.5<=2700.)signal_seconds+=1./fs;
            }
        }
        phase+=tau*audio/fs;
    }
    phase=std::remainder(phase,tau);
}
}

SimAudio simulate(unsigned target,Scenario scenario,Antenna antenna,double watts,
                  double start_utc,double usb_dial_hz,unsigned seed) {
    const auto catalog=satellite::catalog();
    if(no_orbit(scenario)||target>=catalog.size()||catalog[target].receive_only()||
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
    add_noise(raw,base,channel.seed);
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
                for(int k=0;k<int(signal.size());k+=step) {
                    const double now=double(sample+k)/fs;
                    const auto p=evaluate(now);
                    const double hz=(interference?channel.nominal+70.:channel.rf(p))-usb_dial_hz;
                    const double next_hz=interference?hz:channel.rf(evaluate(now+.020))-usb_dial_hz;
                    const double cn0=interference?39.:channel.budget(p,pointing(now,p)).cn0_db_hz;
                    mix_block(raw,base,signal,k,sample,now,hz,next_hz,cn0,channel,interference,
                              phase,result.signal_seconds);
                }
            };
            render(false);
            if(scenario==Scenario::interference)render(true);
        }
    }
    bandpass(raw,result.pcm);
    return result;
}

namespace {
satellite::Site offset_site(satellite::Site site,double bearing,double distance_km) {
    constexpr double earth_km=6371.0088,rad=std::numbers::pi/180.;
    const double lat=site.latitude_deg*rad,lon=site.longitude_deg*rad,d=distance_km/earth_km;
    const double br=bearing*rad;
    const double out_lat=std::asin(std::sin(lat)*std::cos(d)+std::cos(lat)*std::sin(d)*std::cos(br));
    const double out_lon=lon+std::atan2(std::sin(br)*std::sin(d)*std::cos(lat),
                                        std::cos(d)-std::sin(lat)*std::sin(out_lat));
    site.latitude_deg=out_lat/rad;
    site.longitude_deg=std::remainder(out_lon/rad,360.);
    return site;
}
}

struct ColdChannel::Impl {
    const satellite::Mode* mode=nullptr;
    satellite::Orbit orbit;
    satellite::Site receiver,sender;
    Scenario scenario=Scenario::cold;
    Antenna antenna=Antenna::omni;
    double watts=0,center=0,receiver_bias=0;
    std::uint64_t seed=0;
    mutable std::mutex solar_mutex;
    mutable std::int64_t solar_bucket=std::numeric_limits<std::int64_t>::min();
    mutable bool recent_eclipse=false;

    Impl(unsigned target,satellite::Orbit hidden,satellite::Site site,Scenario model,
         Antenna rx,double eirp,unsigned random_seed)
        :orbit(std::move(hidden)),receiver(site),
         sender(offset_site(site,108.,model==Scenario::cold_fixed||
             (solar_scenario(model)&&(model==Scenario::solar_gaps||model==Scenario::solar_random))?5.:175.)),
         scenario(model),antenna(rx),watts(eirp),
         seed(std::uint64_t(random_seed)*0x9e3779b97f4a7c15ULL+
              (solar_scenario(model)?7530u:target)) {
        const auto catalog=satellite::catalog();
        if(target>=catalog.size())throw std::invalid_argument("Unknown cold-orbit satellite");
        mode=&catalog[target];
        if(mode->receive_only()||mode->geostationary()||
           !no_orbit(scenario)||
           (solar_scenario(scenario)&&mode->norad!=7530)||
           orbit.norad()!=mode->norad||!(std::isfinite(watts)&&watts>0&&watts<=1e6)||
           !(std::isfinite(site.latitude_deg)&&std::abs(site.latitude_deg)<=90&&
             std::isfinite(site.longitude_deg)&&std::abs(site.longitude_deg)<=180&&
             std::isfinite(site.altitude_m)))
            throw std::invalid_argument("Invalid cold recovery channel");
        center=ft_center(target);
        receiver_bias=70.*uniform(seed+21)-35.;
    }

    using Geometry=Path;
    std::optional<Geometry> geometry(double utc) const {
        auto down=orbit.at(utc,receiver);
        if(!down)return {};
        // Both legs meet at the relay. Only the downlink delay separates
        // that event from reception. The two-leg delay belongs at launch.
        const double satellite_utc=utc-down->range_km/c;
        down=orbit.at(satellite_utc,receiver);
        auto up=orbit.at(satellite_utc,sender);
        if(!up||!down)return {};
        return Geometry{*up,*down};
    }

    Channel link(double utc) const {
        return {*mode,scenario,antenna,watts,center,seed,
                solar_scenario(scenario)?powered(utc):true};
    }

    bool powered(double utc) const {
        if(!solar_scenario(scenario)||mode->norad!=7530||!std::isfinite(utc)||
           utc< -2208988800.||utc>=4133980800.)return false;
        const double episode_value=std::floor((utc-solar_epoch-solar_phase)/solar_period);
        if(episode_value<0||episode_value>1.e6)return false;
        const auto episode=static_cast<std::int64_t>(episode_value);
        const double opening=solar_epoch+solar_phase+episode*solar_period;
        if(utc<opening||utc>=opening+solar_window)return false;
        if(scenario==Scenario::solar_random) {
            const auto episode_key=seed+std::uint64_t(episode)*0x632be59bd9b4e019ULL;
            if(uniform(episode_key+401)<.12)return false;
            const auto hour=static_cast<std::int64_t>((utc-opening)/3600.);
            if(uniform(episode_key+403+std::uint64_t(hour)*17)<.13)return false;
        }
        const auto position=orbit.at(utc,{});
        if(!position||satellite::sunlight_fraction(*position,utc)<.15)return false;

        // A dark interval cuts relay power immediately. Sample the preceding
        // day on a deterministic quarter-hour grid to model an eclipse reboot
        // without using the recovery scheduler or mode ordering as an input.
        constexpr double reboot_window=86400.;
        constexpr double resolution=900.;
        const auto bucket=static_cast<std::int64_t>(std::floor(utc/resolution));
        bool reset=false;
        {
            std::lock_guard lock(solar_mutex);
            if(bucket!=solar_bucket) {
                solar_bucket=bucket;
                const double t0=bucket*resolution-reboot_window;
                for(double t=t0;t<=bucket*resolution;t+=resolution) {
                    const auto p=orbit.at(t,{});
                    if(!p||satellite::sunlight_fraction(*p,t)<.15) {
                        recent_eclipse=true;
                        break;
                    }
                    recent_eclipse=false;
                }
            }
            reset=recent_eclipse;
        }
        // During sustained sunlight, the hypothetical relay switches modes
        // on a two-day cycle. After an eclipse the B converter is the boot
        // mode for one day, matching the known AO-7 restart uncertainty.
        const double day_phase=utc-2.*86400.*std::floor(utc/(2.*86400.));
        const bool mode_b=reset||day_phase>=86400.;
        return mode_b==mode->inverting;
    }

    double solar_frequency_jump(double utc) const {
        if(scenario!=Scenario::solar_random)return 0.;
        const auto episode=static_cast<std::int64_t>(std::floor((utc-solar_epoch-solar_phase)/solar_period));
        const auto key=seed+std::uint64_t(episode)*0x632be59bd9b4e019ULL+509;
        const double range=mode->inverting?45.:15.;
        return (2.*uniform(key)-1.)*range;
    }

    double receive_rf(const Geometry& p,double utc,unsigned caller) const {
        // Fixed TX uses no predicted uplink rate at all. The other
        // experiments give that information only to the distant sender.
        const double station_error=50.*uniform(seed+31+caller)-25.;
        const double satellite_bias=center+station_error;
        const double sign=mode->inverting?-1.:1.;
        const double desired_uplink=mode->uplink_hz+
            sign*(satellite_bias-mode->downlink_hz);
        const bool fixed_uplink=scenario==Scenario::cold_fixed||
            scenario==Scenario::solar_gaps||scenario==Scenario::solar_random;
        const double uplink=fixed_uplink?desired_uplink:
            desired_uplink+desired_uplink*p.up.range_rate_km_s/c;
        const double at_satellite=uplink*(1.-p.up.range_rate_km_s/c);
        const double translated=mode->downlink_hz+sign*(at_satellite-mode->uplink_hz);
        const double slow=0.0008*(utc-orbit.epoch_utc())/3600.;
        return (translated+slow-receiver_bias+solar_frequency_jump(utc))*(1.-p.down.range_rate_km_s/c);
    }


};

ColdChannel::ColdChannel(unsigned target,satellite::Site site,Scenario scenario,
                         Antenna antenna,double watts,unsigned seed)
    :ColdChannel(target,[&] {
        if(target>=satellite::catalog().size())throw std::invalid_argument("Unknown recovery target");
        const int id=satellite::catalog()[target].norad;
        // An entirely invented trajectory independent of *any* element
        // file. Separate selected relays in node and phase. This tests an
        // unfamiliar plane, not the mechanics of moving between orbits.
        if(solar_scenario(scenario))
            return satellite::Orbit::from_mean_elements(id,solar_epoch,101.9847,
                328.,.0012,137.39,234.7,12.53701);
        if(scenario==Scenario::cold_moved||scenario==Scenario::cold_fixed)
            return satellite::Orbit::from_mean_elements(id,1798070400.,51.6,
                id%360,.012,42.,(id*17)%360,14.5);
        const auto elements=satellite::builtin_elements();
        const auto found=elements.find(id);
        if(found==elements.end())
            throw std::invalid_argument("No hidden builtin orbit for cold simulation target");
        return satellite::Orbit(found->second.line1,found->second.line2);
    }(),site,scenario,antenna,watts,seed) {}

ColdChannel::ColdChannel(unsigned target,satellite::Orbit hidden,satellite::Site site,
                         Scenario scenario,Antenna antenna,double watts,unsigned seed)
    :impl_(std::make_unique<Impl>(target,std::move(hidden),site,scenario,antenna,watts,seed)) {}
ColdChannel::~ColdChannel()=default;
ColdChannel::ColdChannel(ColdChannel&&) noexcept=default;
ColdChannel& ColdChannel::operator=(ColdChannel&&) noexcept=default;

std::optional<satellite::Position> ColdChannel::truth(double utc) const {
    if(!std::isfinite(utc))return {};
    const auto path=impl_->geometry(utc);
    return path?std::optional(path->down):std::nullopt;
}

bool ColdChannel::powered(double utc) const {
    return impl_->powered(utc);
}

SimAudio ColdChannel::visit(double start_utc,double dial) const {
    if(!std::isfinite(start_utc)||std::abs(start_utc)>1.e11||
       !std::isfinite(dial)||dial<=0||dial>1.e12)
        throw std::invalid_argument("Invalid cold recovery visit");
    constexpr auto window=15*fs;
    const auto first=std::llround(start_utc*fs);
    SimAudio result;
    // Even 10 km/s cannot close 100 km of vertical separation in half
    // a visit. Keep the scheduler on its normal 15 s cadence either way.
    const auto mid=impl_->geometry(start_utc+7.5);
    auto below=[](const satellite::Position& p) {
        return p.range_km*std::sin(tau*p.elevation_deg/360.)<-100.;
    };
    if(!mid||below(mid->up)||below(mid->down))return result;
    const auto initial=impl_->geometry(start_utc);
    const auto link=impl_->link(start_utc);

    const auto gate_possible=[&](double begin,double end) {
        for(double t=begin;t<=end;t+=.25)if(link.gate(t)>.01)return true;
        return false;
    };
    const auto can_arrive=[&](double begin,double end,unsigned caller) {
        for(double t=begin;t<=end;t+=.5) {
            const auto p=impl_->geometry(t);
            if(!p||p->up.elevation_deg<=0||p->down.elevation_deg<=0)continue;
            const double f=impl_->receive_rf(*p,t,caller);
            if(f>=dial+200.&&f<=dial+2800.)return true;
        }
        return false;
    };
    // Cheap coarse physical screening prevents an orbit-day receiver replay
    // from synthesizing 15 s of audio for empty horizons and dial bands.
    bool possible=false;
    const double slot_seconds=7.5;
    const auto offset=legacy::FtSlot::offset(legacy::Mode::ft4).count()/1000.;
    const auto first_slot=static_cast<std::int64_t>(std::floor(start_utc/slot_seconds))-1;
    for(auto slot=first_slot;slot<=first_slot+3&&!possible;++slot) {
        const double launch=slot*slot_seconds+offset;
        const auto launch_path=impl_->geometry(launch);
        if(!launch_path)continue;
        const double delay=(launch_path->up.range_km+launch_path->down.range_km)/c;
        const double receive=launch+delay;
        if(receive>start_utc+15.||receive+5.04<start_utc)continue;
        const double begin=std::max(start_utc,receive);
        const double end=std::min(start_utc+15.,receive+5.04);
        possible=gate_possible(begin,end)&&can_arrive(begin,end,unsigned(std::llabs(slot))&1u);
    }
    if(!possible) {
        return result;
    }
    result.pcm.resize(window);
    std::vector<float> raw(window+2*halo);
    add_noise(raw,first-halo,impl_->seed);
    if(initial&&initial->up.elevation_deg>0&&initial->down.elevation_deg>0) {
        result.gain_dbi=gain(impl_->antenna,initial->down,
            impl_->seed+907+std::uint64_t(std::int64_t(std::floor(start_utc/15.)))*2);
        result.cn0_db_hz=link.budget(*initial,result.gain_dbi).cn0_db_hz;
        result.tone0_hz=impl_->receive_rf(*initial,start_utc,0);
    }
    using legacy::Mode;
    static const auto caller_a=legacy::ftx_baseband(Mode::ft4,"CQ K1ABC FN42");
    static const auto caller_b=legacy::ftx_baseband(Mode::ft4,"CQ W2XYZ EM10");
    const auto period=legacy::FtSlot::period(Mode::ft4).count()*fs/1000;
    const auto offset_samples=legacy::FtSlot::offset(Mode::ft4).count()*fs/1000;
    const auto first_slot_audio=static_cast<std::int64_t>(std::floor(double(first-halo)/period))-1;
    for(auto slot=first_slot_audio;slot<=first_slot_audio+4;++slot) {
        const auto launch=slot*period+offset_samples;
        // The two messages are separate independently compensated callers.
        const unsigned caller=unsigned(std::llabs(slot))&1u;
        const auto& signal=caller?caller_b:caller_a;
        const auto rough=impl_->geometry(double(launch)/fs);
        if(!rough)continue;
        const auto delay=std::llround(fs*(rough->up.range_km+rough->down.range_km)/c);
        const auto sample=launch+delay;
        const auto end=first-halo+static_cast<std::int64_t>(raw.size());
        if(sample>=end||sample+std::int64_t(signal.size())<=first-halo)continue;
        double phase=0;
        for(int k=0;k<int(signal.size());k+=step) {
            const double reception=double(sample+k)/fs;
            const auto p=impl_->geometry(reception);
            if(!p||p->up.elevation_deg<=0||p->down.elevation_deg<=0)continue;
            const double rf=impl_->receive_rf(*p,reception,caller);
            const auto next_path=impl_->geometry(reception+.020);
            if(!next_path||next_path->up.elevation_deg<=0||next_path->down.elevation_deg<=0)continue;
            const double next_rf=impl_->receive_rf(*next_path,reception+.020,caller);
            const double lo=rf-dial;
            const double next_lo=next_rf-dial;
            const auto beam=gain(impl_->antenna,p->down,
                impl_->seed+907+std::uint64_t(std::int64_t(std::floor(reception/15.)))*2);
            const double cn0=link.budget(*p,beam).cn0_db_hz;
            mix_block(raw,first-halo,signal,k,sample,reception,lo,next_lo,cn0,link,false,
                      phase,result.signal_seconds);
        }
    }
    bandpass(raw,result.pcm);
    return result;
}
}
