#include "datapump/virtual_radio/satellite.hpp"

#include "datapump/satellite/frequency_reference.hpp"
#include "datapump/satellite/health.hpp"
#include "datapump/satellite/path_loss.hpp"
#include "datapump/satellite/station_loss.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/satellite/traffic.hpp"
#include "datapump/satellite/transponder.hpp"
#include "datapump/satellite/vertical.hpp"
#include "practice.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <numbers>
#include <openssl/rand.h>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace datapump::virtual_radio {
namespace {
using satellite::Orbit;
using satellite::Position;
using satellite::Site;
constexpr double c_km_s=299792.458;

// The simulator's regenerative spacecraft has one hidden, immutable truth
// trajectory. It is reconstructed from the publication when the local
// prediction set changes, then shared by every virtual station. A small
// epoch phase residual and a bounded BSTAR change make an old published
// prediction increasingly different from the simulated spacecraft. This is
// a practice scenario, not a covariance or an orbital-accuracy claim.
Orbit regenerative_truth(const Orbit& publication) {
    auto gp=publication.gp();
    const double direction=gp.norad==59112?1.:-1.;
    gp.mean_anomaly_deg=std::fmod(gp.mean_anomaly_deg+direction*.5/6878.*180./std::numbers::pi+360.,360.);
    // Use the same subpoint separation construction as the publication
    // disagreement guard. Five days calibrates a synthetic drag mismatch,
    // never a limit on propagation or on scheduling.
    const auto utc=gp.epoch_utc+5.*86400.;
    const auto sub=publication.at(utc,{});
    if(!sub)return Orbit(gp);
    const Site site{sub->latitude_deg,sub->longitude_deg,0};
    const auto zenith=publication.at(utc,site);
    if(!zenith)return Orbit(gp);
    // Use adverse trajectories independent of the planner. For ISS,
    // ~4 km/day² puts the week and fortnight stresses between the
    // archived median and 90th percentile. This smooth divergence
    // cannot reproduce a discrete maneuver. See the two aging studies.
    const double target=gp.norad==59112?sonate_drift_km_day2*5.*5.:100.;
    const auto base=gp.bstar;
    double lo=0.,hi=.001;
    for(unsigned i=0;i<22;++i) {
        const auto delta=.5*(lo+hi);
        gp.bstar=base+direction*delta;
        const auto p=Orbit(gp).at(utc,site);
        if(!p){hi=delta;continue;}
        const auto el=p->elevation_deg*std::numbers::pi/180.;
        const double km=std::hypot(p->range_km*std::cos(el),p->range_km*std::sin(el)-zenith->range_km);
        if(km>=target)hi=delta;
        else lo=delta;
    }
    gp.bstar=base+direction*lo;
    return Orbit(gp);
}

bool valid_site(const Radio& r) {
    return r.site_valid&&std::isfinite(r.latitude)&&std::isfinite(r.longitude)&&std::isfinite(r.altitude_m)&&
        std::abs(r.latitude)<=90&&std::abs(r.longitude)<=180&&std::abs(r.altitude_m)<100000;
}
Site site_of(const Radio& r) {
    return {r.latitude,r.longitude,r.altitude_m};
}
double wrap_delta(double a,double b) {
    return std::remainder(a-b,360.);
}
std::uint64_t mix(std::uint64_t x) {
    x+=0x9e3779b97f4a7c15ULL;
    x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;
    x=(x^(x>>27))*0x94d049bb133111ebULL;
    return x^(x>>31);
}
std::uint64_t site_key(Site s) {
    const auto lat=static_cast<std::int64_t>(std::llround(s.latitude_deg*1000));
    const auto lon=static_cast<std::int64_t>(std::llround(s.longitude_deg*1000));
    return mix(static_cast<std::uint64_t>(lat)^std::rotl(static_cast<std::uint64_t>(lon),29));
}
double bearing(std::uint64_t key,unsigned shift) {
    return static_cast<double>((key>>shift)&0xffffu)*(360./65536.);
}
double raised_cosine(double distance,double half_width) {
    if(distance>=half_width)return 0;
    return .5+.5*std::cos(std::numbers::pi*distance/half_width);
}

} // namespace

// Stable per-location obstructions. These are deliberately adverse test
// guards inspired by the virtual-pass calculations, not fitted terrain or a
// measured probability law. Layout stays fixed while the spacecraft moves.
double installed_site_loss_db(Site site,const Position& p) {
    const auto key=site_key(site);
    double loss=0;
    const double roof_bearing=bearing(key,0);
    const double roof=raised_cosine(std::abs(wrap_delta(p.azimuth_deg,roof_bearing)),11.);
    const double roof_elevation=raised_cosine(std::abs(p.elevation_deg-12.5),7.5);
    loss+=15.*roof*roof_elevation;

    // A narrow directional null stresses an installed vertical without
    // forcing an arbitrary minimum field or changing the station layout.
    const double null_bearing=bearing(key,16);
    const double notch=raised_cosine(std::abs(wrap_delta(p.azimuth_deg,null_bearing)),.5);
    const double elevation_gate=std::clamp((p.elevation_deg-5.)/7.,0.,1.);
    loss+=25.*notch*elevation_gate;
    return loss;
}

namespace {
satellite::VerticalAttitude::Fields antenna_fields(
        const satellite::Mode& m,const Site& tx,const Position& up,
        const Site& rx,const Position& down,double utc,
        const Radio* sender,const Radio& listener) {
    const auto seed=mix(static_cast<std::uint64_t>(static_cast<unsigned>(m.norad))^0x5654524144494fULL);
    satellite::VerticalAttitude attitude(seed,m.uplink_hz,m.downlink_hz,0.,0.);
    // GEO and the independent synthetic caller retain their original
    // antenna fields. A LEO station declares its gain only on its own leg.
    // The vector projection already includes the vertical's elevation null.
    struct Antenna {bool vertical=true;double gain_db=0.;};
    const auto antenna=[&](const Radio* station) {
        if(!station||m.geostationary())return Antenna{};
        const auto gain=station->antenna_gain_dbi;
        const bool vertical=satellite::uses_vertical_antenna(gain);
        return Antenna{vertical,gain-(vertical?satellite::installation_allowance_db:0.)};
    };
    const auto uplink=antenna(sender),downlink=antenna(&listener);
    auto fields=attitude.fields(tx,up,rx,down,m.norad==44909?utc/83.:0.,5.,
                                uplink.vertical,downlink.vertical);
    fields.uplink*=std::pow(10.,(uplink.gain_db-installed_site_loss_db(tx,up))/20.);
    fields.downlink*=std::pow(10.,(downlink.gain_db-installed_site_loss_db(rx,down))/20.);
    return fields;
}

// Traffic renders real 8 kHz USB. Interpolate only the positive sideband
// before translating to the receiver dial, including a signed 12 kHz IF.
// Direct real mixing would produce a second, mirrored caller.
struct Listener {
    using IQ=std::complex<double>;
    static constexpr unsigned ratio=sample_rate/8000,taps=49;
    static constexpr double tau=2*std::numbers::pi;
    Site site;
    satellite::CallerPopulation population;
    satellite::Traffic traffic;
    std::array<float,taps> history{};
    std::int64_t next=0;
    double phase=0;
    unsigned norad=0;
    explicit Listener(Site s) : site(s),population(s) {}

    bool mix(std::span<const float> audio,double shift,double gain,Samples& out) {
        const auto silent=[](float sample){return sample==0;};
        if(std::ranges::all_of(audio,silent)&&std::ranges::all_of(history,silent)) {
            phase=std::remainder(phase+tau*shift*out.size()/sample_rate,tau);
            return false;
        }
        static const auto coeff=[] {
            std::array<std::array<IQ,taps>,ratio> table{};
            for(unsigned p=0;p<ratio;++p)for(unsigned i=0;i<taps;++i) {
                const double x=i+double(p)/ratio-taps/2;
                // Analytic passband from 0 to 4 kHz on the original grid.
                const double sinc=x==0?1.:std::sin(std::numbers::pi*x/2)/(std::numbers::pi*x/2);
                const double window=.5+.5*std::cos(tau*x/taps);
                table[p][i]=sinc*window*std::polar(1.,tau*x/4);
            }
            return table;
        }();
        const IQ step=std::polar(1.,tau*shift/sample_rate);
        auto osc=std::polar(1.,phase);
        bool present=false;
        std::size_t n=0;
        for(const auto sample:audio) {
            std::move_backward(history.begin(),history.end()-1,history.end());
            history.front()=sample;
            for(const auto& row:coeff) {
                IQ z{};
                for(unsigned i=0;i<taps;++i)z+=row[i]*double(history[i]);
                const auto value=static_cast<float>(gain*(osc*z).real());
                out[n++]+=value;
                present|=value!=0;
                osc*=step;
            }
        }
        phase=std::arg(osc);
        return present;
    }
};
} // namespace

RadioBand radio_band(Mode mode,std::uint32_t bandwidth_hz) {
    if(mode==Mode::usb||mode==Mode::lsb) {
        const double high=std::clamp<double>(bandwidth_hz,200.,6000.);
        return mode==Mode::usb?RadioBand{80.,high}:RadioBand{-high,-80.};
    }
    const double half=std::clamp(bandwidth_hz*.5,200.,12000.);
    return {-half,half};
}

RelayTranslation RelayTranslation::random() {
    std::uint64_t seed;
    if(RAND_bytes(reinterpret_cast<unsigned char*>(&seed),sizeof seed)!=1)
        throw std::runtime_error("Cannot initialize virtual satellite oscillators.");
    return {seed?seed:1};
}

void RelayTranslation::apply(const satellite::Mode& m,satellite::SpacecraftState& state) const {
    if(m.receive_only())return; // Includes FM repeaters with independent downlink carriers.
    if(!seed) {
        state.frequency_hz=state.frequency_rate_hz_s=0;
        return;
    }
    // Downlink Hz. The stressed thermal/power excursions in satellite/health.cpp
    // are engineering envelopes, not guaranteed limits on real returns.
    // RS-44 has wider field residuals than the thermal term alone. Use the
    // practice ceiling there, never a site's measured receiver correction.
    constexpr double ceiling=170.;
    double drift_peak;
    switch(m.norad) {
    case 44909:drift_peak=6.;break;
    case 43803:drift_peak=24.+90.;break;
    case 43700:drift_peak=10.+4.;break;
    case 7530:drift_peak=(m.inverting?1.:.24)*(13.*2.+1.3);break;
    case 39444:drift_peak=satellite::cold_uplink_shift_hz(m.norad);break;
    case 24278:drift_peak=42.+15.;break;
    case 44881:drift_peak=60.+12.;break;
    default:drift_peak=ceiling;break;
    }
    const double limit=m.norad==44909?ceiling:std::min(ceiling,drift_peak);
    // Reserve at least half the allowed interval for a fixed signed error.
    // Retain the slow variation within the remaining room, including AO-73's
    // cold excursion, so it cannot swamp a manually corrected frequency.
    const double drift=std::min(drift_peak,limit*.5);
    const auto key=mix(static_cast<std::uint64_t>(m.norad))^std::bit_cast<std::uint64_t>(m.downlink_hz);
    const double fraction=static_cast<double>(mix(seed^key)>>11)*0x1p-52-1.;
    state.frequency_hz=fraction*(limit-drift)+drift*std::clamp(state.frequency_hz/drift_peak,-1.,1.);
    state.frequency_rate_hz_s*=drift/drift_peak;
}

struct SatellitePaths::Impl {
    struct Entry {satellite::Mode mode; Orbit orbit;};
    const RelayTranslation translation;
    std::vector<Entry> entries;
    std::map<std::uint32_t,Orbit> regenerative;
    std::array<std::unique_ptr<Listener>,max_stations> listeners{};
    std::filesystem::path directory;
    satellite::PredictionWatcher watcher;
    std::chrono::steady_clock::time_point next_refresh{};

    void replace(std::map<int,satellite::Elements> records) {
        auto next=std::vector<Entry>{};
        auto next_regenerative=std::map<std::uint32_t,Orbit>{};
        for(const auto norad:{25544,59112}) {
            const auto found=records.find(norad);
            if(found!=records.end())try {
                const Orbit publication(found->second);
                next_regenerative.emplace(static_cast<std::uint32_t>(norad),
                                          regenerative_truth(publication));
            } catch(...) {}
        }
        // SONATE-2 (59112) has no catalogued analog transponder. Its native
        // Tunnel model handles explicitly keyed packet waveforms and
        // intentionally remains outside this waveform-only link list.
        for(const auto& mode:satellite::catalog()) {
            if(!(mode.uplink_hz>0&&mode.downlink_hz>0))continue;
            const auto found=records.find(mode.norad);
            if(found==records.end())continue;
            try {next.push_back({mode,Orbit(found->second)});} catch(...) {}
        }
        if(!next.empty())entries=std::move(next);
        if(!next_regenerative.empty())regenerative=std::move(next_regenerative);
    }
    explicit Impl(RelayTranslation model):translation(model) {
        replace(satellite::builtin_elements());
        try {
            directory=satellite::prediction_directory();
            if(auto data=watcher.read_if_changed(directory,true))replace(std::move(data->elements));
        } catch(...) {
            // User orbit files are optional. Keep the validated built-in set
            // when the local directory is unavailable or contains bad data.
        }
        next_refresh=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    }
    void refresh() {
        const auto now=std::chrono::steady_clock::now();
        if(directory.empty()||now<next_refresh)return;
        next_refresh=now+std::chrono::seconds(5);
        try {if(auto data=watcher.read_if_changed(directory,false))replace(std::move(data->elements));}
        catch(...) {}
    }
};

SatellitePaths::SatellitePaths(RelayTranslation translation):impl_(std::make_unique<Impl>(translation)) {}
SatellitePaths::~SatellitePaths()=default;
SatellitePaths::SatellitePaths(SatellitePaths&&) noexcept=default;
SatellitePaths& SatellitePaths::operator=(SatellitePaths&&) noexcept=default;

std::optional<satellite::Orbit> SatellitePaths::regenerative_orbit(std::uint32_t norad) {
    if(!impl_||(norad!=25544&&norad!=59112))return {};
    impl_->refresh();
    const auto found=impl_->regenerative.find(norad);
    if(found==impl_->regenerative.end())return {};
    return found->second;
}

std::optional<SatelliteLink> SatellitePaths::path(const Radio& tx,const Radio& rx,double utc) {
    if(!impl_||!std::isfinite(utc)||!std::isfinite(tx.tx_hz)||!std::isfinite(rx.rx_hz)||
       !valid_site(tx)||!valid_site(rx)||!std::isfinite(tx.power_w)||tx.power_w<0||tx.power_w>5000)return {};
    impl_->refresh();
    const Impl::Entry* chosen=nullptr;
    double tx_offset=0;
    double best=std::numeric_limits<double>::infinity();
    for(const auto& item:impl_->entries) {
        const auto& m=item.mode;
        if(tx.norad&&tx.norad!=static_cast<std::uint32_t>(m.norad))continue;
        if(rx.norad&&rx.norad!=static_cast<std::uint32_t>(m.norad))continue;
        // The ground VFO can be outside the nominal spacecraft passband.
        // Identify the linear mode here and check its RF apertures below.
        if(m.fm_only&&(std::abs(tx.tx_hz-m.uplink_hz)>25000.||
                       std::abs(rx.rx_hz-m.downlink_hz)>25000.))continue;
        const double score=std::abs(tx.tx_hz-m.uplink_hz)+std::abs(rx.rx_hz-m.downlink_hz);
        if(score<best){best=score;chosen=&item;tx_offset=tx.tx_hz-m.uplink_hz;}
    }
    if(!chosen)return {};
    const auto& m=chosen->mode;
    const auto tx_site=site_of(tx),rx_site=site_of(rx);
    auto up=chosen->orbit.at(utc,tx_site);
    if(!up||!(up->range_km>0)||up->elevation_deg<0)return {};
    double flight=up->range_km/c_km_s;
    auto down=chosen->orbit.at(utc+flight,rx_site);
    if(!down||!(down->range_km>0)||down->elevation_deg<0)return {};
    // One fixed-point update accounts for the spacecraft moving during the
    // uplink flight. This is comfortably smaller than the sample-block clock.
    const double delay=(up->range_km+down->range_km)/c_km_s;
    up=chosen->orbit.at(utc,tx_site);
    down=chosen->orbit.at(utc+delay*.5,rx_site);
    if(!up||!down)return {};

    satellite::SpacecraftState state;
    if(m.fm_only)state=satellite::matrix_spacecraft_state(chosen->orbit,m,utc+delay*.5,
        satellite::SpacecraftScenario::stressed);
    else state=satellite::spacecraft_state(chosen->orbit,m,utc+delay*.5,
        satellite::SpacecraftScenario::stressed);
    if(!state.relay)return {};
    impl_->translation.apply(m,state);

    const double sign=m.inverting?-1.:1.;
    // Linear transponders preserve and possibly invert the RF offset. An FM
    // repeater remodulates onto its downlink channel, so uplink channel error
    // must not become a false downlink carrier shift.
    const double uplink_shift=m.fm_only?0.:tx_offset-(m.uplink_hz*up->range_rate_km_s/c_km_s);
    const double downlink_doppler=-(m.downlink_hz*down->range_rate_km_s/c_km_s);
    const double center=m.downlink_hz+downlink_doppler+state.frequency_hz;
    const double carrier=center+sign*uplink_shift;
    if(!(carrier>0)||!std::isfinite(carrier))return {};
    std::optional<RadioBand> clipped;
    if(!m.fm_only) {
        // Test the radiated sideband at the satellite, then project the
        // relay's edges back into the receiver's signed baseband. An IF
        // can straddle an edge even if its centre is outside the relay.
        const double half=m.bandwidth_hz*.5;
        const auto sent=radio_band(tx.tx_mode,tx.bandwidth_hz);
        if(uplink_shift+sent.high_hz<=-half||uplink_shift+sent.low_hz>=half)return {};
        const auto heard=radio_band(rx.rx_mode,rx.bandwidth_hz);
        const double offset=center-rx.rx_hz;
        const RadioBand overlap{std::max(heard.low_hz,offset-half),
                                std::min(heard.high_hz,offset+half)};
        if(overlap.low_hz>=overlap.high_hz)return {};
        if(overlap!=heard)clipped=overlap;
    }

    // The built-in link budget's common FSPL law supplies the ordinary
    // range/elevation terms. Normalize each leg to 1,000 km so normalized PCM
    // gain can be combined with the scene's receiver-relative link calibration.
    const double uplink_loss=satellite::path_loss_db(m.uplink_hz,up->range_km,up->elevation_deg)-
        satellite::free_space_loss_db(m.uplink_hz,1000.);
    const double downlink_loss=satellite::path_loss_db(m.downlink_hz,down->range_km,down->elevation_deg)-
        satellite::free_space_loss_db(m.downlink_hz,1000.);
    const auto fields=antenna_fields(m,tx_site,*up,rx_site,*down,utc,&tx,rx);
    const double signed_field=fields.uplink*fields.downlink;
    double gain=std::sqrt(tx.power_w/10.)*std::abs(signed_field)*
        std::pow(10.,-(uplink_loss+downlink_loss-state.fade_db)/20.);
    if(!std::isfinite(gain))return {};
    if(!m.fm_only && gain>0 && practice::ordinary(tx,rx)) {
        // Put each antenna field on its own leg: a better RX antenna
        // cannot repair a missing uplink. The relay budget already includes
        // range, noise, compression and spacecraft fading. Convert its C/N0
        // directly to a PCM gain, without multiplying those losses again.
        const double eirp=10.*std::log10(tx.power_w)+20.*std::log10(std::abs(fields.uplink));
        const auto budget=satellite::relay_budget(m,*up,*down,{eirp,satellite::transponder(m)},
            20.*std::log10(std::abs(fields.downlink)),satellite::NoiseEnvironment::typical,state);
        gain=std::isfinite(budget.cn0_db_hz) ?
            std::min(gain,practice::from_cn0(budget.cn0_db_hz)/practice::nominal_rms(tx.practice)) : 0.;
    }
    const double delay_s=(up->range_km+down->range_km)/c_km_s;
    const double phase=signed_field<0?std::numbers::pi:0.;
    return SatelliteLink{carrier,delay_s,gain,phase,m.inverting,clipped};
}

bool SatellitePaths::listen(const Radio& rx,double utc,Samples& out,std::uint32_t id) {
    if(!impl_||id>=max_stations||!(utc>0&&utc<1e11)||!valid_site(rx)||
       !std::isfinite(rx.rx_hz)||rx.rx_mode==Mode::fm||rx.rx_mode==Mode::am)return false;
    // Only modes with contemporary FT4 slots in satellite::Traffic.
    if(rx.norad!=44909&&rx.norad!=43803&&rx.norad!=39444&&rx.norad!=43700)return false;
    impl_->refresh();
    const auto it=std::ranges::find_if(impl_->entries,[&](const auto& item) {
        return static_cast<unsigned>(item.mode.norad)==rx.norad&&!item.mode.receive_only();
    });
    if(it==impl_->entries.end())return false;
    const auto& [m,orbit]=*it;
    if(satellite::traffic_demand(m,utc)==0)return false;
    const auto site=site_of(rx);
    const auto down=orbit.at(utc,site);
    if(!down||down->elevation_deg<=0)return false;
    auto health=satellite::spacecraft_state(orbit,m,utc,satellite::SpacecraftScenario::stressed);
    if(!health.relay)return false;
    impl_->translation.apply(m,health);
    // The existing generator's auxiliary path supplies only scheduled FT4,
    // with no second receiver noise floor or beacon. Center its USB window
    // on that caller so a wide IF can hear either side of the station dial.
    const double target=m.norad==44909?435611250.:m.norad==43803?145858350.:
                        satellite::listening_center_hz(m)+350.;
    const double carrier=target*(1-down->range_rate_km_s/c_km_s)+health.frequency_hz;
    const double offset=carrier-rx.rx_hz;
    const double width=rx.bandwidth_hz;
    if((rx.rx_mode==Mode::if12&&std::abs(offset)>width/2.)||
       (rx.rx_mode==Mode::usb&&(offset<0||offset>width))||
       (rx.rx_mode==Mode::lsb&&(offset>0||offset< -width)))return false;
    auto& state=impl_->listeners[id];
    if(!state||state->site!=site)state=std::make_unique<Listener>(site);
    const auto peer=satellite::traffic_peer(m,utc);
    const auto caller=state->population.caller(m,utc,peer);
    const auto up=orbit.at(utc,caller.site);
    if(!up||up->elevation_deg<=0)return false;
    const auto first=std::llround(utc*8000);
    if(state->next!=first||state->norad!=rx.norad) {
        state->history.fill(0);
        state->traffic.reset();
        state->phase=0;
        state->norad=rx.norad;
    }
    const double dial=carrier-1500.;
    satellite::TrafficFrame frame{m,utc,dial,down->range_rate_km_s,0.,down->range_km,
        down->elevation_deg,true,up->range_rate_km_s,0.};
    frame.sender=caller.site;frame.peer=peer;frame.caller_id=caller.id;
    frame.uplink_range_km=up->range_km;frame.uplink_elevation_deg=up->elevation_deg;
    frame.altitude_km=down->altitude_km;frame.health=health;frame.auxiliary=true;
    std::array<float,block_size/Listener::ratio> audio{};
    state->traffic.render(frame,audio);
    state->next=first+static_cast<std::int64_t>(audio.size());
    // Match Traffic's 0.06 RMS over 4 kHz to the generated 48 kHz floor.
    const auto fields=antenna_fields(m,caller.site,*up,site,*down,utc,nullptr,rx);
    const double gain=reference_noise_rms/(.06*std::sqrt(6.))*fields.uplink*fields.downlink;
    return state->mix(audio,dial-rx.rx_hz+(rx.rx_mode==Mode::if12?12000.:0.),gain,out);
}

} // namespace datapump::virtual_radio
