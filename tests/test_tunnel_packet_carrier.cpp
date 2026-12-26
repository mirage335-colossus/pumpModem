#include "../src/gui/tunnel/packet_carrier.hpp"
#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/transmit.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace datapump;
using datapump::gui::tunnel_ui::PacketCarrier;
constexpr int rate=48000;
constexpr double epoch=1820000000.;
void check(bool ok,std::string_view message) {
    if(!ok)throw std::runtime_error(std::string(message));
}

struct Fixture {
    tunnel::Mission mission;
    PacketCarrier carrier;
    const tunnel::Relay* relay;
    double start=0, dial=0;

    explicit Fixture(std::string_view id="sonate-2") : relay(tunnel::relay(id)) {
        check(relay!=nullptr,"missing APRS FM relay fixture");
        mission.station({40.,-78.,0.});
        mission.receiver(1187);
        const auto elements=satellite::Orbit::from_mean_elements(relay->norad,epoch,
            97.5588,163.3959,.0003779,214.4474,145.6549,15.80665507).tle(relay->norad);
        check(mission.import_elements(elements.line1+"\n"+elements.line2+"\n")==1,
              "numeric relay orbit fixture rejected");
        for(double utc=epoch;utc<epoch+86400.;utc+=10.) {
            const auto candidates=mission.acquisition(utc,5.,80.);
            const auto found=std::ranges::find_if(candidates,[&](const auto& a) {
                return a.target.id==relay->id && a.look.elevation_deg>=10. && a.look.elevation_deg<=55.;
            });
            if(found==candidates.end())continue;
            start=utc;
            dial=found->predicted_hz-550.;
            return;
        }
        throw std::runtime_error("no relay geometry for packet carrier test");
    }

    double dial_at(double utc) const {
        const auto orbit=mission.orbit(relay->norad);
        const auto position=orbit?orbit->at(utc,mission.station()):std::nullopt;
        check(position.has_value(),"missing relay position for packet signal");
        return relay->downlink_hz*(1.-position->range_rate_km_s/299792.458)-550.;
    }

    std::vector<float> capture(double utc,double offset_hz,bool packet,unsigned seed,
                               double drift=0.,bool noise=false) const {
        std::vector<float> source;
        if(packet) {
            std::vector<std::uint8_t> payload(52+seed%13);
            for(std::size_t i=0;i<payload.size();++i)
                payload[i]=static_cast<std::uint8_t>(32+(31*i+43*seed)%90);
            source=tunnel::transmit("W2XYZ","DP0SNX",payload,
                tunnel::TransmitOptions{.opening_flags=12,.closing_flags=4});
        } else source.assign(rate,0.f);
        tunnel::DownlinkConfig config;
        config.front_end=tunnel::FrontEnd::usb;
        config.spread=tunnel::Spread::none;
        config.add_noise=noise;
        config.seed=seed;
        config.loss_db=150.; // nominal C/N0 44 dB-Hz in the receiver model
        config.rf_drift_hz_s=drift;
        config.reply_delay_seconds=0;
        config.scenario_time_seconds=utc;
        config.rf_offset_hz=550.+offset_hz;
        // Use the native simulator's ordinary regenerated packet default:
        // 2 kHz peak deviation, not a receiver-friendly reduced-deviation case.
        auto down=tunnel::simulate_downlink(source,config);
        check(!down.samples.empty()&&!down.telemetry.cancelled,"FM USB capture simulation failed");
        auto samples=std::move(down.samples);
        // A stronger stationary narrow carrier is the common false-lock
        // candidate. The packet estimator must find modulated FM, then recover
        // its center rather than following this line.
        if(packet)for(std::size_t i=0;i<samples.size();++i)
            samples[i]+=.2f*std::sin(2*std::numbers::pi*900.*static_cast<double>(i)/rate);
        return samples;
    }

    std::size_t count() const { return mission.observation_count(relay->id); }
    void feed(std::span<const float> capture,double utc,double actual_dial) {
        for(std::size_t at=0;at<capture.size();) {
            const auto n=std::min<std::size_t>(rate/5,capture.size()-at);
            carrier.consume(mission,*relay,utc+static_cast<double>(at)/rate,actual_dial,
                            capture.subspan(at,n),at==0 && count()>0);
            at+=n;
        }
    }
};

void repeated_sparse_packet_bursts() {
    double worst_error=0;
    for(const double offset:{-180.,145.}) {
        Fixture f;
        for(int burst=0;burst<7;++burst) {
            const double utc=f.start+burst*7.;
            const double actual_dial=f.dial_at(utc);
            const auto packet=f.capture(utc,offset,true,static_cast<unsigned>(burst+1));
            if(burst)f.carrier.reset(); // real pass gaps; never bridge silence
            f.feed(packet,utc,actual_dial);
            const auto measurement=f.carrier.last_measurement();
            check(measurement.has_value(),"FM packet produced no diagnostic center estimate");
            const double expected=actual_dial+550.+offset;
            const double error=std::abs(measurement->absolute_rf_hz-expected);
            worst_error=std::max(worst_error,error);
            if(error>5.)
                throw std::runtime_error("numeric FM center error="+
                    std::to_string(measurement->absolute_rf_hz-expected)+" Hz span="+
                    std::to_string(measurement->modulation_span_hz)+" got="+
                    std::to_string(measurement->physical_audio_hz)+" expected="+
                    std::to_string(expected-actual_dial));
        }
        check(f.count()>0,"modulated regenerated FM packet did not produce numeric carrier evidence");
    }
    std::cout<<"packet carrier worst center error="<<worst_error<<" Hz at 2 kHz FM deviation\n";
}

void moving_carrier() {
    // Vary the physical RF inside the FFT window, as well as between
    // captures. The stress slopes need not match the prediction, so the
    // measurement must follow the audio independently of the prior.
    for(const double drift:{0.,-20.,-70.,-200.}) {
        Fixture f(drift < -40. ? "iss-uhf" : "sonate-2");
        double worst=0.;
        unsigned detected=0;
        for(unsigned i=0;i<7;++i) {
            const double utc=f.start+7.*i;
            const auto dial=std::round(f.dial_at(utc)/100.)*100.;
            const double offset=f.dial_at(utc)-dial+45.-.25*drift;
            auto samples=f.capture(utc,offset,true,i+7,drift,true);
            f.carrier.reset();
            f.feed(samples,utc,dial);
            if(const auto m=f.carrier.last_measurement()) {
                ++detected;
                const double expected=dial+550.+offset+drift*(m->utc-utc);
                worst=std::max(worst,std::abs(m->absolute_rf_hz-expected));
            }
        }
        std::cout<<"drift "<<drift<<" Hz/s · "<<detected<<"/7 · worst "<<worst
                 <<" Hz · accepted "<<f.count()<<'\n';
        check(detected>=5 && worst<5. && f.count()>=3,
              "Noisy moving FM carrier did not provide reliable numeric observations");
    }
}

void fixed_interferer_and_wrong_frequency() {
    {
        Fixture f;
        std::vector<float> noise(rate*3);
        std::mt19937 rng(9201);
        std::normal_distribution<float> normal(0.f,.08f);
        for(auto& x:noise)x=normal(rng);
        f.feed(noise,f.start,f.dial);
        check(f.count()==0 && !f.carrier.last_measurement(),
              "random receiver noise passed carrier and packet evidence gates");
    }
    {
        Fixture f;
        std::vector<float> line(rate*3);
        for(std::size_t i=0;i<line.size();++i)
            line[i]=.35f*std::sin(2*std::numbers::pi*550.*static_cast<double>(i)/rate);
        f.feed(line,f.start,f.dial);
        check(f.count()==0,"unmodulated fixed interferer passed FM sideband evidence");
    }
    {
        Fixture f;
        // This is a real regenerated AFSK/FM packet captured with a dial
        // displaced by 8 kHz from predicted relay RF. Its relative audio is
        // still a valid 550 Hz carrier, but cannot be attributed to this pass.
        const double wrong_dial=f.dial-8000.;
        const auto packet=f.capture(f.start,0.,true,19);
        f.feed(packet,f.start,wrong_dial);
        check(f.count()==0,"wrong-frequency modulated packet trained the selected relay");
    }
}
} // namespace

int main() try {
    repeated_sparse_packet_bursts();
    moving_carrier();
    fixed_interferer_and_wrong_frequency();
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
