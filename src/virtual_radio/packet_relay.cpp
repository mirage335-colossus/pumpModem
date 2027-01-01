#include "packet_relay.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"
#include "datapump/tunnel/mission.hpp"
#include "datapump/virtual_radio/replay.hpp"

#include "datapump/satellite/path_loss.hpp"
#include "datapump/satellite/station_loss.hpp"
#include "datapump/tunnel/bell202.hpp"
#include "datapump/tunnel/sonate.hpp"
#include "datapump/tunnel/sonate_page.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <limits>

namespace datapump::virtual_radio {
namespace {
constexpr double c=299792.458,tau=2*std::numbers::pi;
constexpr double interval=double(block_size)/sample_rate;
constexpr std::size_t max_symbols=3000; // Radio::transmit, 2.5 seconds
constexpr double vhf=145825000.,uhf=437825000.;
satellite::Site site(const Radio& r) {return {r.latitude,r.longitude,r.altitude_m};}

void relay_report(unsigned norad,double start,Outcome outcome,Reason reason,
                  double offset=unmeasured,double uplink=unmeasured) {
    // This is the absolute, public calendar coordinate, never the encoded
    // byte choice or an identity supplied by a transmitter.
    const int position=norad==59112&&start>=0&&start<=253402300799.?
        int(tunnel::sonate::slot_at(start).position):-1;
    record({.modem=Modem::relay,.outcome=outcome,.norad=norad,
            .position=position,.utc=start,.error_hz=offset,
            .uplink_dbm=uplink,.reason=reason});
}

// Project the central 24 samples of each emitted bit onto its declared tone.
// Unknown phase allows small DAC-clock errors. An invalid or underdriven
// symbol fails the entire packet. No payload parsing or receive-side keying.
struct Tone {
    double sine[24],cosine[24],ss=0,cc=0,sc=0;
    explicit Tone(double hz) {
        for(unsigned n=0;n<24;++n) {
            sine[n]=std::sin(tau*hz*n/sample_rate);
            cosine[n]=std::cos(tau*hz*n/sample_rate);
            ss+=sine[n]*sine[n];cc+=cosine[n]*cosine[n];sc+=sine[n]*cosine[n];
        }
    }
    bool matches(const float* p) const {
        double a=0,b=0,power=0;
        for(unsigned n=0;n<24;++n) {
            a+=p[n]*sine[n];b+=p[n]*cosine[n];power+=double(p[n])*p[n];
        }
        const double det=ss*cc-sc*sc;
        const double x=(a*cc-b*sc)/det,y=(b*ss-a*sc)/det;
        return x*x+y*y>=packet_min_amplitude*packet_min_amplitude&&x*a+y*b>=.96*power;
    }
};

// ISS packet receiver sensitivity and antenna patterns are not measured.
// Keep the full vertical null in this physical scenario. The selected RX
// loss is a floor on the combined path, including the installed antenna.
double iss_loss(double hz,const satellite::Position& look,double utc,double gain_dbi) {
    const bool vertical=satellite::uses_vertical_antenna(gain_dbi);
    const double field=vertical?std::cos(look.elevation_deg*tau/360):1.;
    const double fade=.25+.75*(.5+.5*std::cos(tau*std::fmod(utc,90.)/90.));
    if(std::fmod(utc,180.)<7.2||field<=0)return 300.;
    return satellite::path_loss_db(hz,look.range_km,look.elevation_deg)
           -10*std::log10(fade*field*field)+(vertical?satellite::installation_allowance_db:0.);
}
}

double packet_interference_gain(const Radio& tx,const Radio& rx,double delay_seconds) {
    if(!(tx.power_w>0))return 0.;
    const double km=std::max(.001,delay_seconds*c);
    // Stress clear paths. With no terrain survey, grant both sites their
    // nonnegative elevation plus a 2 m vertical above a smooth reference.
    constexpr double earth=6371.*4./3.;
    const auto horizon=[](double meters) {
        return std::sqrt(2.*earth*(std::max(0.,meters)+2.)/1000.);
    };
    const double visible=horizon(tx.altitude_m)+horizon(rx.altitude_m);
    double loss=satellite::free_space_loss_db(tx.tx_hz,km);
    if(km>visible) {
        // Only the additional distance term beyond the horizon from
        // ITU-R P.526-16 §3.1.1.2 (14a, 17a-b), beta=1 over land.
        // Omitting height losses deliberately favors the interferer.
        const double scale=2.188*std::cbrt(tx.tx_hz*1.e-6/(earth*earth));
        const auto field=[](double x) {
            return x>=1.6?11.+10.*std::log10(x)-17.6*x:
                          -20.*std::log10(x)-5.6488*std::pow(x,1.425);
        };
        loss+=std::max(0.,field(scale*visible)-field(scale*km));
    }
    // Indoor describes the listening station's additional reception loss.
    // It cannot change the emitted field, even on a cochannel ground path.
    const double cn0=30.+10.*std::log10(tx.power_w)+tx.antenna_gain_dbi+rx.antenna_gain_dbi-
        rx.indoor_loss_db-loss-tunnel::DownlinkConfig{}.noise_density_dbm_hz;
    // Use the relay's absolute RF scale. Never boost the source or fit
    // an interfering waveform to the wanted signal's sensitivity margin.
    return std::min(1.,std::pow(10.,cn0/20.)*2.*reference_noise_rms/(.7*std::sqrt(sample_rate)));
}

void PacketRelay::report(Outcome outcome,Reason reason) const {
    relay_report(norad,start,outcome,reason,worst_offset,
        measured_uplink?uplink_dbm:std::numeric_limits<double>::quiet_NaN());
}

bool PacketRelay::collect(const Input& in,double utc) {
    const auto& r=in.radio;
    const auto& b=in.relay;
    if(r.tunnel_norad!=norad||r.tx_mode!=Mode::fm||!r.site_valid||
       r.power_w!=tx.power_w||r.latitude!=tx.latitude||
       r.longitude!=tx.longitude||r.altitude_m!=tx.altitude_m) {
        report(Outcome::invalid_uplink,!r.site_valid?Reason::site_unset:Reason::setting_changed);
        return false;
    }
    if(std::abs(utc-start-blocks*interval)>.0001||symbols!=blocks*24) {
        report(Outcome::interrupted,Reason::discontinuity);
        return false;
    }
    if(symbols+b.up_count>max_symbols||tones.size()+b.count>max_symbols) {
        report(Outcome::invalid_uplink,Reason::framing);
        return false;
    }
    // Up to six samples of DAC clock slip at 50 ppm over 2.5 seconds
    // can require a last padded 960-sample block at an exact boundary.
    if(!b.up_count) {
        if(!blocks||b.count||std::ranges::any_of(std::span(in.samples).subspan(8),
                [](float value){return value!=0;})) {
            report(Outcome::invalid_uplink,Reason::framing);
            return false;
        }
        ++blocks;
        return true;
    }
    const auto look=orbit->at(utc+.5*interval,site(tx));
    if(!look||look->elevation_deg<0) {
        report(Outcome::below_horizon);
        return false;
    }
    const auto error=r.tx_hz*(1-look->range_rate_km_s/c)-frequency;
    if(!std::isfinite(worst_offset)||std::abs(error)>std::abs(worst_offset))worst_offset=error;
    if(std::abs(error)>tunnel::packet_capture_hz) {
        report(Outcome::outside_capture);
        return false;
    }
    shadow=std::max(shadow,installed_site_loss_db(site(tx),*look));
    if(norad==25544) {
        const double dbm=30+10*std::log10(tx.power_w)+tx.antenna_gain_dbi-
            shadow-iss_loss(frequency,*look,utc,tx.antenna_gain_dbi);
        if(!measured_uplink||dbm<uplink_dbm)uplink_dbm=dbm;
        measured_uplink=true;
        if(dbm<-113.) {
            report(Outcome::weak_uplink);
            return false;
        }
    }
    static const Tone references[]{Tone(1200),Tone(2200)};
    if(std::ranges::any_of(in.samples,[](float v){return !(std::abs(v)<packet_clip_amplitude);})) {
        report(Outcome::invalid_uplink,Reason::clipped);
        return false;
    }
    for(unsigned i=0;i<b.up_count;++i)
        if(!references[(b.up_tones>>i)&1u].matches(in.samples.data()+40*i+8)) {
            report(Outcome::invalid_uplink,Reason::tone_mismatch);
            return false;
        }
    for(unsigned i=0;i<b.count;++i)tones.push_back((b.tones>>i)&1u);
    symbols+=b.up_count;
    ++blocks;
    return true;
}

bool PacketRelay::captured(double end) {
    // The keyed source uses 45+3 flags vs 18+4 on the repeated path.
    // The changed H bit and FCS can also change a few stuffed bits.
    if(symbols<584||symbols<tones.size()+196||symbols>tones.size()+220||
       std::abs(end-start-blocks*interval)>.0001) {
        report(Outcome::invalid_uplink,Reason::framing);
        return false;
    }
    tunnel::SonateGeometry g;
    g.source=site(tx);g.start_utc=start;
    g.up_seconds=double(symbols)/1200.;
    g.down_seconds=double(tones.size())/1200.;
    for(unsigned i=0;i<3;++i) {
        const auto look=orbit->at(start+.5*i*g.up_seconds,g.source);
        if(!look||look->elevation_deg<0) {
            report(Outcome::below_horizon);
            return false;
        }
        g.up[i]=*look;
    }
    g.delay_seconds=.35+g.up.back().range_km/c;
    reply=start+g.up_seconds+g.delay_seconds;
    if(norad==25544)return true;
    tunnel::SonateScenario scenario;
    scenario.tx_watts=tx.power_w;
    scenario.tx_gain_dbi=tx.antenna_gain_dbi;
    scenario.tx_obstruction_db=shadow;
    double dbm=0;
    const auto status=tunnel::sonate_capture(g,scenario,dbm);
    measured_uplink=true;uplink_dbm=dbm;
    if(status==tunnel::SonateStatus::repeated)return true;
    using Status=tunnel::SonateStatus;
    const auto reason=status==Status::weak_uplink?Outcome::weak_uplink:
        status==Status::greeting?Outcome::greeting:status==Status::busy?Outcome::busy:
        status==Status::horizon?Outcome::below_horizon:Outcome::invalid_uplink;
    report(reason);
    return false;
}

void PacketRelay::emit() {
    tunnel::Bell202 afsk;
    double phase=0;
    carrier.reserve(40*tones.size());
    for(auto high:tones) {
        std::array<float,40> audio;
        afsk.render(high,audio);
        for(auto value:audio) {
            carrier.push_back(std::polar(1.f,static_cast<float>(phase)));
            phase=std::remainder(phase+tau*2000.*value/(.7*sample_rate),tau);
        }
    }
}

void PacketRelay::advance(std::span<const Input> stations,double utc,SatellitePaths& paths) {
    if(!carrier.empty()) {
        // Keep the last wavefront until it has crossed a LEO slant range.
        if(utc<reply+double(carrier.size())/sample_rate+.02) {
            for(const auto& in:stations)
                if(in.radio.tunnel_norad==norad&&in.relay.start&&in.transmitting)
                    relay_report(norad,utc,Outcome::busy,Reason::none);
            return;
        }
        carrier.clear();
    }
    const Input* active=nullptr;
    for(const auto& in:stations) {
        if(source&&in.id==*source)active=&in;
        if(in.radio.tunnel_norad!=norad||!in.relay.start||!in.transmitting)continue;
        if(source) {
            report(Outcome::collision);
            source.reset();return;
        }
        const auto& r=in.radio;
        if(!r.site_valid||r.power_w<1.e-6||r.power_w>1500||utc<0) {
            relay_report(norad,utc,Outcome::invalid_uplink,!r.site_valid?Reason::site_unset:Reason::setting_changed);
            continue;
        }
        orbit=paths.regenerative_orbit(norad);
        if(!orbit) {
            relay_report(norad,utc,Outcome::invalid_uplink,Reason::orbit_unavailable);
            continue;
        }
        frequency=norad==25544&&std::abs(r.tx_hz-uhf)<20000?uhf:vhf;
        active=&in;source=in.id;tx=r;start=utc;
        tones.clear();symbols=blocks=0;shadow=0;worst_offset=unmeasured;measured_uplink=false;
    }
    if(!active) {
        if(source)report(Outcome::interrupted,Reason::absent_source);
        source.reset();return;
    }
    for(const auto& in:stations) {
        if(in.id==*source||!in.transmitting||in.radio.power_w<=0||
           std::abs(in.radio.tx_hz-frequency)>20000)continue;
        const auto look=in.radio.site_valid?orbit->at(utc,site(in.radio)):std::nullopt;
        if(!look||look->elevation_deg>=0) {
            report(Outcome::collision);
            source.reset();return;
        }
    }
    if(active->transmitting) {
        if(!collect(*active,utc))source.reset();
        return;
    }
    source.reset();
    if(active->relay.complete&&active->radio.tunnel_norad==norad&&captured(utc)) {
        emit();
        report(Outcome::relayed);
    } else if(!active->relay.complete||active->radio.tunnel_norad!=norad)
        report(Outcome::interrupted,Reason::incomplete);
}

std::optional<PacketRelay::Ray> PacketRelay::downlink(const Radio& rx,double utc) const {
    if(carrier.empty()||rx.tunnel_norad!=norad||!rx.site_valid)return {};
    const auto look=orbit->at(utc+interval*.5,site(rx));
    if(!look||look->elevation_deg<0)return {};
    const auto first=std::llround((utc-reply-look->range_km/c)*sample_rate);
    if(first<=-std::int64_t(block_size)||first>=std::int64_t(carrier.size()+160))return {};
    const double delta=frequency*(1.-look->range_rate_km_s/c)-rx.rx_hz;
    if(std::abs(delta)>std::min(19000.,double(rx.bandwidth_hz)+4000.))return {};
    const bool sonate=norad==59112;
    const double path=sonate?tunnel::sonate_downlink_field(site(rx),*look,utc+.5*interval,{},rx.antenna_gain_dbi):
        std::pow(10.,-std::max(rx.downlink_loss_db,iss_loss(frequency,*look,utc,rx.antenna_gain_dbi))/20.);
    const double power=sonate?tunnel::sonate_output_dbm:30.;
    // Real white audio of rms sigma corresponds to complex RF density
    // 4*sigma^2/Fs. Never increase the carrier to fight a noisy recording.
    const double cn0=power+rx.antenna_gain_dbi-rx.indoor_loss_db-installed_site_loss_db(site(rx),*look)-
                      tunnel::DownlinkConfig{}.noise_density_dbm_hz;
    const double gain=path*std::pow(10.,cn0/20.)*2*reference_noise_rms/std::sqrt(sample_rate);
    return Ray{carrier,first,delta,std::clamp(gain,-.7,.7),reply};
}
}
