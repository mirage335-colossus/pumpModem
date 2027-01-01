#include "../src/gui/tunnel/packet_carrier.hpp"
#include "../src/gui/tunnel/field_search.hpp"
#include "../src/gui/tunnel/echo_tracking.hpp"
#include "gui/tunnel/packet_listen.hpp"
#include "datapump/tunnel/sonate_receiver.hpp"
#include <chrono>
#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/receiver.hpp"
#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/transmit.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace datapump;
using datapump::gui::tunnel_ui::PacketCarrier;
using datapump::gui::tunnel_ui::PacketCarrierPurpose;
using datapump::gui::tunnel_ui::IfAudioProjector;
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
        const auto orbit=relay->norad==25544?
            satellite::Orbit::from_mean_elements(relay->norad,epoch,
                51.64,30.,.00055,120.,250.,15.50):
            satellite::Orbit::from_mean_elements(relay->norad,epoch,
                97.5588,163.3959,.0003779,214.4474,145.6549,15.80665507);
        const auto elements=orbit.tle(relay->norad);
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
                               double drift=0.,bool noise=false,
                               tunnel::FrontEnd front_end=tunnel::FrontEnd::usb) const {
        std::vector<float> source;
        if(packet) {
            std::vector<std::uint8_t> payload(52+seed%13);
            for(std::size_t i=0;i<payload.size();++i)
                payload[i]=static_cast<std::uint8_t>(32+(31*i+43*seed)%90);
            source=tunnel::transmit("W2XYZ",relay->digipeater_path,payload,
                tunnel::TransmitOptions{.opening_flags=12,.closing_flags=4});
        } else source.assign(rate,0.f);
        tunnel::DownlinkConfig config;
        config.front_end=front_end;
        config.spread=tunnel::Spread::none;
        config.add_noise=noise;
        config.seed=seed;
        config.loss_db=150.; // nominal C/N0 44 dB-Hz in the receiver model
        config.rf_drift_hz_s=drift;
        config.reply_delay_seconds=0;
        config.scenario_time_seconds=utc;
        config.rf_offset_hz=(front_end==tunnel::FrontEnd::if12?0.:550.)+offset_hz;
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

void wide_if_acquisition() {
    for(const double offset:{-3850.,-180.,+145.,+3750.}) {
        Fixture f;
        const auto utc=f.start;
        const auto dial=f.dial_at(utc)+550.;
        const auto samples=f.capture(utc,offset,true,31,0.,true,tunnel::FrontEnd::if12);
        for(std::size_t at=0;at<samples.size();) {
            const auto n=std::min<std::size_t>(rate/5,samples.size()-at);
            f.carrier.consume_if(f.mission,*f.relay,utc+static_cast<double>(at)/rate,dial,
                std::span(samples).subspan(at,n),at==0);
            at+=n;
        }
        const auto measurement=f.carrier.last_measurement();
        check(measurement.has_value(),"12 kHz IF packet produced no carrier diagnostic");
        const double expected=dial+offset;
        const double error=std::abs(measurement->absolute_rf_hz-expected);
        if(error>5.)throw std::runtime_error("IF12 center error="+
            std::to_string(measurement->absolute_rf_hz-expected)+" Hz at offset "+
            std::to_string(offset));
        if(std::abs(offset)>500.)
            check(f.count()==0,"wide IF numeric diagnostic bypassed Mission's attribution bound");
    }
}

void wide_if_measurement_does_not_train() {
    Fixture f;
    const double utc=f.start;
    const double dial=f.dial_at(utc)+550.;
    const auto packet=f.capture(utc,145.,true,73,0.,true,tunnel::FrontEnd::if12);
    for(std::size_t at=0;at<packet.size();) {
        const auto n=std::min<std::size_t>(rate/5,packet.size()-at);
        f.carrier.consume_if(f.mission,*f.relay,utc+static_cast<double>(at)/rate,dial,
            std::span(packet).subspan(at,n),at==0,false,PacketCarrierPurpose::measurement_only);
        at+=n;
    }
    const auto measured=f.carrier.last_measurement();
    check(measured&&std::abs(measured->absolute_rf_hz-(dial+145.))<5.,
          "measurement-only IF path lost the physical carrier estimate");
    check(f.count()==0,"measurement-only IF capture reached Mission::observe");

    // Switching back to learning starts with an empty capture window. Only
    // a complete, newly supplied radio interval can become an observation.
    f.carrier.consume_if(f.mission,*f.relay,utc+packet.size()/double(rate),dial,
                         std::span<const float>(packet).first(rate/8),false,false,
                         PacketCarrierPurpose::learn_orbit);
    check(!f.carrier.last_measurement()&&f.count()==0,"measurement-only history leaked into learned IF evidence");
}

void iss_packet_edge_if_stays_measurement_only() {
    Fixture f("iss-uhf");
    const auto* vhf=tunnel::relay("iss-vhf");
    check(vhf&&vhf->norad==f.relay->norad,
          "ISS packet services do not share the same receiver spacecraft");
    gui::tunnel_ui::PacketListenExtension extension;
    const double aged=epoch+14.*86400.;
    const auto next=f.mission.forecast(f.relay->id,aged,5.,86400.).next;
    check(next.has_value(),"missing aged ISS UHF pass");
    const double utc=next->start_utc-50.;
    const auto forecast=f.mission.forecast(f.relay->id,utc,5.,86400.);
    const auto edge=extension.update(f.mission,forecast,*f.relay,utc,true);
    check(!forecast.current&&forecast.probe_until_utc<utc&&edge&&!edge->late&&
          utc>=edge->begin_utc&&utc<edge->end_utc&&!f.mission.probe_prediction_valid(25544,utc,utc+6.),
          "ISS UHF arc did not provide a receive-only edge beyond probe expiry");
    const double dial=f.dial_at(utc)+550.;
    const auto packet=f.capture(utc,145.,true,91,0.,true,tunnel::FrontEnd::if12);
    for(std::size_t at=0;at<packet.size();) {
        const auto n=std::min<std::size_t>(rate/5,packet.size()-at);
        f.carrier.consume_if(f.mission,*f.relay,utc+static_cast<double>(at)/rate,dial,
            std::span(packet).subspan(at,n),at==0,false,PacketCarrierPurpose::measurement_only);
        at+=n;
    }
    check(f.carrier.last_measurement()&&f.count()==0,
          "ISS stale-edge IF carrier became learned orbital evidence");
}

void displaced_fields(bool edge) {
    using namespace datapump::gui::tunnel_ui;
    namespace sonate=tunnel::sonate;
    SearchBudget budget;
    check(!budget.available(0.),"Unmeasured IF capacity");
    for(int i=0;i<8;++i)budget.account(.25,.125,.1);
    check(budget.available(.2)&&!budget.available(1.),"Missing IF queue reserve");
    for(int i=0;i<8;++i)budget.account(.25,.24,.1);
    check(!budget.available(0.),"Overloaded search kept its extra projection");
    for(int i=0;i<8;++i)budget.account(.25,.125,.1);
    check(budget.available(0.),"Search did not recover with spare capacity");
    budget.account(.25,1.,.1);
    check(!budget.available(0.),"A stalled field retained search capacity");
    Fixture f;
    auto first=sonate::slot_after(f.start);
    PacketListenExtension extension;
    if(edge) {
        const double utc=epoch+10.*86400.;
        const auto next=f.mission.forecast(f.relay->id,utc,5.,86400.).next;
        check(next.has_value(),"missing pass for passive IF edge");
        first=sonate::slot_after(next->start_utc-23.);
    }
    sonate::PageReceiver receiver({},"0");
    FieldSearch search;
    IfAudioProjector nominal;
    unsigned extras=0;
    double service=0.;
    for(unsigned n=0;n<4;++n) {
        const auto slot=sonate::slot_at(first.utc+n*sonate::spacing);
        const bool inverted=n>=2;
        if(edge) {
            const auto fc=f.mission.forecast(f.relay->id,slot.utc,5.,86400.);
            const auto window=extension.update(f.mission,fc,*f.relay,slot.utc,true);
            check(!fc.current&&window&&!window->late&&slot.utc+4.<=window->end_utc,
                  "test field outside the passive early edge");
        }
        const auto offset=n%2?3750.:-3850.;
        const auto dial=f.dial_at(slot.utc+1.8)+550.;
        const auto value=static_cast<std::uint8_t>(73+11*n);
        const auto field=sonate::field(slot.pilot,value);
        const auto tx=tunnel::transmit("AB3PI","DP0SNX",field,{true,18,4});
        tunnel::DownlinkConfig cfg;
        cfg.front_end=tunnel::FrontEnd::if12;
        cfg.spread=tunnel::Spread::none;
        cfg.rf_offset_hz=offset;
        cfg.add_noise=false;
        cfg.reply_delay_seconds=.47;
        auto raw=tunnel::simulate_downlink(tx,cfg).samples;
        raw.resize(76800);
        if(inverted)for(std::size_t j=1;j<raw.size();j+=2)raw[j]=-raw[j];
        std::optional<sonate::Reception> result;
        FieldSearch::Projection applied;
        std::vector<float> live;
        const auto start=std::chrono::steady_clock::now();
        for(std::size_t at=0;at<raw.size();at+=960) {
            const auto utc=slot.utc+1.+at/double(rate);
            const auto block=std::span(raw).subspan(at,960);
            f.carrier.consume_if(f.mission,*f.relay,utc,dial,block,at==0,inverted,
                edge?PacketCarrierPurpose::measurement_only:PacketCarrierPurpose::learn_orbit);
            search.capture(utc,dial,block,f.carrier.last_measurement());
            auto usb=nominal.process(block,at==0,inverted);
            auto received=receiver.consume(utc,usb,at==0,sonate::Input::usb,
                [&](double t,std::size_t count) {
                    auto extra=search.project(t,count,inverted,[dial](double){return dial;},&applied);
                    if(!extra.empty())live=extra;
                    extras+=!extra.empty();
                    return extra;
                });
            if(received)result=std::move(received);
        }
        service+=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        std::cout<<"IF "<<offset<<" Hz, inverted "<<inverted<<", projections "<<extras
                 <<", strong "<<receiver.strong()<<", service "<<service<<" s\n";
        check(result&&result->decision.strong()&&result->decision.value==value&&
              !result->message&&receiver.strong()==n+1&&extras==n+1,
              "Displaced physical IF did not yield its single correct scheduled coordinate");
        check(f.count()==0,"A displaced field bypassed independent orbit attribution");
        // An offline reader only has the original raw IF and the parameters
        // of the projection actually applied. It has no new carrier hits.
        FieldSearch replay;
        for(std::size_t at=0;at<raw.size();at+=960)
            replay.capture(slot.utc+1.+at/double(rate),dial,std::span(raw).subspan(at,960),{});
        const auto t=applied.utc;
        const auto count=applied.count;
        const auto view=replay.reproject(t,count,inverted,applied);
        check(!view.empty()&&std::ranges::equal(std::as_bytes(std::span(live)),std::as_bytes(std::span(view))),
              "Reprojected IF samples differ from the applied live view");
        check(replay.reproject(t+1./rate,count,inverted,applied).empty()&&
              replay.reproject(t,count-1,inverted,applied).empty(),
              "Recorded IF projection accepted a different request");
        auto bad=applied;
        bad.offset=4000.1;
        check(replay.reproject(t,count,inverted,bad).empty(),"IF replay ignored the recenter limit");
        bad=applied;
        bad.first=std::numeric_limits<double>::quiet_NaN();
        check(replay.reproject(t,count,inverted,bad).empty(),"IF replay accepted a nonfinite ramp");
        bad=applied;
        bad.last=-501.;
        check(replay.reproject(t,count,inverted,bad).empty(),"IF replay ignored the tracker limit");
        replay.capture(slot.utc+3.,dial,std::span(raw).first(960),{});
        check(replay.reproject(t,count,inverted,applied).empty(),"IF replay bridged a capture gap");
        search.reset();
        check(search.project(slot.utc+1.,74880,inverted,[dial](double){return dial;},&applied).empty()&&
              applied.utc==t&&applied.count==count,
              "IF projection bridged a capture break");
    }
}

void if12_rejects_tone_and_wrong_dial() {
    Fixture f;
    std::vector<float> tone(rate*3);
    for(std::size_t i=0;i<tone.size();++i)
        tone[i]=.35f*std::sin(2*std::numbers::pi*12020.*static_cast<double>(i)/rate);
    for(std::size_t at=0;at<tone.size();) {
        const auto n=std::min<std::size_t>(rate/5,tone.size()-at);
        f.carrier.consume_if(f.mission,*f.relay,f.start+static_cast<double>(at)/rate,
            f.dial_at(f.start)+550.,std::span(tone).subspan(at,n),at==0);
        at+=n;
    }
    check(f.count()==0&&!f.carrier.last_measurement(),"unmodulated IF tone passed modulation gate");

    Fixture wrong;
    const auto samples=wrong.capture(wrong.start,0.,true,41,0.,true,tunnel::FrontEnd::if12);
    for(std::size_t at=0;at<samples.size();) {
        const auto n=std::min<std::size_t>(rate/5,samples.size()-at);
        wrong.carrier.consume_if(wrong.mission,*wrong.relay,
            wrong.start+static_cast<double>(at)/rate,wrong.dial_at(wrong.start)+550.-8000.,
            std::span(samples).subspan(at,n),at==0);
        at+=n;
    }
    check(wrong.count()==0&&!wrong.carrier.last_measurement(),
          "packet outside the 12 kHz IF capture span trained relay");
}

void stale_usb_tile_uses_local_carrier_prior() {
    Fixture f;
    const auto dial=f.dial_at(f.start)-5000.; // orbit prediction lies outside USB-D audio
    const auto samples=f.capture(f.start,0.,true,47);
    for(std::size_t at=0;at<samples.size();) {
        const auto n=std::min<std::size_t>(rate/5,samples.size()-at);
        f.carrier.consume(f.mission,*f.relay,f.start+static_cast<double>(at)/rate,dial,
            std::span(samples).subspan(at,n),at==0);
        at+=n;
    }
    const auto measurement=f.carrier.last_measurement();
    check(measurement.has_value(),"displaced narrow USB tile did not find the 550 Hz packet carrier");
    check(std::abs(measurement->absolute_rf_hz-(dial+550.))<5.,
          "displaced narrow USB tile did not report dial plus measured carrier offset");
    check(f.count()==0,"stale USB tile unexpectedly overrode Mission's orbit attribution bound");
}

void if12_projects_to_usb_audio() {
    std::vector<std::uint8_t> payload(88);
    for(std::size_t i=0;i<payload.size();++i)payload[i]=static_cast<std::uint8_t>(33+(i*37)%91);
    const auto source=tunnel::transmit("W2XYZ","DP0SNX",payload,
        tunnel::TransmitOptions{.opening_flags=12,.closing_flags=4});
    for(const bool inverted:{false,true})for(const double rf_offset:{-250.,250.}) {
        Fixture usb_fixture, projected_fixture, direct_if_fixture;
        std::vector<float> if_capture(source.size());
        double phase=0.;
        const double if_offset=inverted?-rf_offset:rf_offset;
        for(std::size_t n=0;n<source.size();++n) {
            if_capture[n]=static_cast<float>(.7*std::cos(2*std::numbers::pi*(12000.+if_offset)*n/rate+phase));
            phase=std::remainder(phase+(inverted?-1.:1.)*2*std::numbers::pi*2000.*source[n]/(.7*rate),
                                 2*std::numbers::pi);
        }
        tunnel::DownlinkConfig config;
        config.front_end=tunnel::FrontEnd::usb;
        config.spread=tunnel::Spread::none;
        config.add_noise=false;
        config.reply_delay_seconds=0;
        config.scenario_time_seconds=usb_fixture.start;
        config.rf_offset_hz=550.;
        const auto usb=tunnel::simulate_downlink(source,config);
        check(!usb.samples.empty(),"USB reference simulation failed");
        IfAudioProjector projector;
        for(std::size_t at=0;at<if_capture.size();) {
            const auto n=std::min<std::size_t>(rate/5,if_capture.size()-at);
            const auto raw=std::span(if_capture).subspan(at,n);
            const auto projected=projector.process(raw,at==0,inverted,rf_offset);
            projected_fixture.carrier.consume(projected_fixture.mission,*projected_fixture.relay,
                projected_fixture.start+static_cast<double>(at)/rate,
                projected_fixture.dial_at(projected_fixture.start),projected,at==0);
            direct_if_fixture.carrier.consume_if(direct_if_fixture.mission,*direct_if_fixture.relay,
                direct_if_fixture.start+static_cast<double>(at)/rate,
                direct_if_fixture.dial_at(direct_if_fixture.start)+550.,raw,at==0,inverted);
            at+=n;
        }
        for(std::size_t at=0;at<usb.samples.size();) {
            const auto n=std::min<std::size_t>(rate/5,usb.samples.size()-at);
            usb_fixture.carrier.consume(usb_fixture.mission,*usb_fixture.relay,
                usb_fixture.start+static_cast<double>(at)/rate,
                usb_fixture.dial_at(usb_fixture.start),std::span(usb.samples).subspan(at,n),at==0);
            at+=n;
        }
        const auto a=usb_fixture.carrier.last_measurement();
        const auto b=projected_fixture.carrier.last_measurement();
        const auto c=direct_if_fixture.carrier.last_measurement();
        check(a.has_value()&&b.has_value()&&c.has_value(),
              "IF projection did not retain USB carrier/modulation evidence");
        check(std::abs(a->absolute_rf_hz-b->absolute_rf_hz)<3.,
              "IF projection carrier differs from existing USB-D signal center");
        check(std::abs(b->absolute_rf_hz-(projected_fixture.dial_at(projected_fixture.start)+550.))<3.,
              "corrected IF projection did not place its carrier at the USB-D reference");
        check(std::abs(c->absolute_rf_hz-(direct_if_fixture.dial_at(direct_if_fixture.start)+550.+rf_offset))<3.,
              "IF numeric measurement mapped RF offset with the wrong polarity");
    }
}

void if12_projection_offset_bounds_and_chunk_continuity() {
    std::vector<float> capture(rate);
    for(std::size_t n=0;n<capture.size();++n)
        capture[n]=static_cast<float>(.5*std::cos(2*std::numbers::pi*(12000.+850.)*n/rate));

    IfAudioProjector whole, chunked, explicit_zero;
    const auto reference=whole.process(capture,true,false,850.);
    const auto legacy=explicit_zero.process(capture,true,false);
    const auto zero=explicit_zero.process(capture,true,false,0.);
    check(legacy==zero,"explicit zero offset changed the existing projection");

    std::vector<float> pieces;
    for(std::size_t at=0;at<capture.size();) {
        const auto count=std::min<std::size_t>(at%4093+1,capture.size()-at);
        auto out=chunked.process(std::span(capture).subspan(at,count),at==0,false,850.);
        pieces.insert(pieces.end(),out.begin(),out.end());
        at+=count;
    }
    check(reference.size()==pieces.size(),"chunked projection changed its output length");
    for(std::size_t i=0;i<reference.size();++i)
        check(std::abs(reference[i]-pieces[i])<1.e-6f,"chunked offset projection lost phase continuity");

    check(whole.process(capture,true,false,4000.1).empty(),"projection accepted an offset beyond the IF capture bound");
    check(whole.process(capture,true,false,std::numeric_limits<double>::infinity()).empty(),
          "projection accepted a non-finite offset");
    const auto recovered=whole.process(capture,true,false,850.);
    check(recovered==reference,"invalid projection input did not reset filter and oscillator state");
    check(whole.process(capture,true,false,-4000.).size()==capture.size(),
          "projection rejected the inclusive negative IF bound");
    check(whole.process(capture,true,false,4000.).size()==capture.size(),
          "projection rejected the inclusive positive IF bound");
}

void if12_projector_preserves_bell_202_tones() {
    constexpr double amplitude = .5;
    // These frequencies map to the USB carrier, both Bell-202 tone offsets,
    // and the previously notched intermediate offset after nominal mixing.
    for(const double input_hz : {12000., 13200., 13275., 14200.}) {
        std::vector<float> capture(rate);
        for(std::size_t n = 0; n < capture.size(); ++n)
            capture[n] = static_cast<float>(amplitude *
                std::cos(2 * std::numbers::pi * input_hz * n / rate));

        IfAudioProjector projector;
        const auto output = projector.process(capture, true);
        check(output.size() == capture.size(), "IF tone projection changed its sample count");
        double power = 0;
        for(std::size_t n = 512; n < output.size(); ++n)
            power += static_cast<double>(output[n]) * output[n];
        const double rms = std::sqrt(power / (output.size() - 512));
        check(std::abs(rms - amplitude / std::sqrt(2.)) < .008,
              "IF projection attenuated the carrier or a Bell-202 tone");
    }

    // Inverted IF must still put the carrier at the same positive USB-D tone.
    std::vector<float> inverted(rate);
    for(std::size_t n = 0; n < inverted.size(); ++n)
        inverted[n] = static_cast<float>(amplitude *
            std::cos(2 * std::numbers::pi * 12000. * n / rate));
    IfAudioProjector projector;
    const auto output = projector.process(inverted, true, true);
    double power = 0;
    for(std::size_t n = 512; n < output.size(); ++n)
        power += static_cast<double>(output[n]) * output[n];
    const double rms = std::sqrt(power / (output.size() - 512));
    check(std::abs(rms - amplitude / std::sqrt(2.)) < .008,
          "inverted IF projection changed the retained carrier gain");
}

void if12_projected_sensitive_payload_decode() {
    for(const unsigned divider:{5u,10u}) {
        const auto bytes=std::vector<std::uint8_t>(tunnel::stripe_bytes(divider,true),0);
        auto expected=bytes;
        for(std::size_t i=0;i<expected.size();++i)
            expected[i]=static_cast<std::uint8_t>(23+61*i);
        const auto payload=tunnel::encode_payload(divider,1,expected,0,false,true);
        tunnel::DownlinkConfig config;
        config.front_end=tunnel::FrontEnd::if12;
        config.spread=tunnel::Spread::none;
        config.deviation_hz=2000.;
        config.rf_offset_hz=0.;
        config.rf_drift_hz_s=0.;
        config.relay_power_dbm=30.;
        config.noise_density_dbm_hz=-164.;
        config.loss_db=30.+164.-48.;
        config.add_noise=true;
        config.seed=0x772a+divider;
        config.reply_delay_seconds=0.;
        const auto frame=tunnel::transmit("AB3PI","DP0SNX",payload,{true,18,4});
        const auto capture=tunnel::simulate_downlink(frame,config);
        check(!capture.samples.empty()&&!capture.telemetry.cancelled,
              "IF12 sensitive-receiver fixture simulation failed");
        IfAudioProjector projector;
        std::vector<float> projected;
        projected.reserve(capture.samples.size());
        for(std::size_t at=0;at<capture.samples.size();) {
            const auto n=std::min<std::size_t>(rate/4,capture.samples.size()-at);
            const auto block=projector.process(std::span(capture.samples).subspan(at,n),at==0);
            projected.insert(projected.end(),block.begin(),block.end());
            at+=n;
        }
        const auto result=tunnel::detect(projected,divider,
            tunnel::Search{.frequency_radius_hz=3.,.intensive=true,.workers=2,.page=true,
                           .ssb=true,.ssb_radius_hz=450.});
        check(result&&result->ordinal==1&&result->data==expected,
              "12 kHz IF projection did not decode the exact low-rate Tunnel stripe");
    }
}

struct EchoEvidence {
    tunnel::sonate::Reception field;
    std::optional<gui::tunnel_ui::PacketCarrierMeasurement> carrier,edge;
    std::size_t mission_observations=0;
    double dial=0,predicted=0;
};

EchoEvidence scheduled_echo(Fixture& f,double key,double dial,double residual,
                            bool inverted,unsigned seed,bool require_field=true,float sigma=.002f) {
    namespace sonate=tunnel::sonate;
    using namespace gui::tunnel_ui;
    const auto slot=sonate::slot_at(key);
    const double predicted=f.dial_at(key)+550.;
    const double offset=predicted+residual-dial;
    const std::array<unsigned,4> values{
        37+seed%61,43+seed%59,53+seed%47,61+seed%41};
    const auto field_bytes=sonate::rapid_field(slot.pilot,values);
    const auto tx=tunnel::transmit("AB3PI",f.relay->digipeater_path,field_bytes,
        {true,18,4});
    tunnel::DownlinkConfig cfg;
    cfg.front_end=tunnel::FrontEnd::if12;
    cfg.spread=tunnel::Spread::none;
    cfg.rf_offset_hz=offset;
    cfg.add_noise=false;
    cfg.reply_delay_seconds=.47;
    cfg.scenario_time_seconds=key;
    auto raw=tunnel::simulate_downlink(tx,cfg).samples;
    // Synthetic receiver noise runs before, during and after the
    // regenerated burst. Deliver only +1.25 .. +2.58 after PTT.
    std::mt19937 rng(seed);
    std::normal_distribution<float> noise(0.f,sigma);
    raw.resize(std::size_t(1.58*rate));
    raw.erase(raw.begin(),raw.begin()+rate/4);
    for(std::size_t i=0;i<raw.size();++i)
        raw[i]=(raw[i]+noise(rng))*(inverted&&i%2?-1.f:1.f);

    PacketCarrier carrier;
    sonate::PageReceiver receiver({},"0",{},false,{},sonate::Profile::rapid);
    std::optional<sonate::Reception> result;
    for(std::size_t at=0;at<raw.size();at+=960) {
        const auto utc=key+1.25+at/double(rate);
        const auto block=std::span(raw).subspan(at,std::min<std::size_t>(960,raw.size()-at));
        carrier.consume_if(f.mission,*f.relay,utc,dial,block,at==0,inverted,
                           PacketCarrierPurpose::echo);
        if(auto received=receiver.consume(utc,block,at==0,
              inverted?sonate::Input::if12_inverted:sonate::Input::if12))
            result=std::move(received);
    }
    if(require_field) {
        check(result&&!result->quiet&&result->if_offset_hz&&carrier.last_measurement(),
              "scheduled echo failed native IF field reception or offset measurement");
        const std::array decoded{result->decision,result->second,result->third,result->fourth};
        for(unsigned i=0;i<4;++i)
            check(decoded[i].strong()&&decoded[i].value==values[i],
                  "displaced Rapid echo failed to recover the correct four public lanes");
    }
    return {result.value_or(sonate::Reception{}),carrier.last_measurement(),carrier.echo_edge(),
            f.count(),dial,predicted};
}

void scheduled_echo_tracking() {
    namespace sonate=tunnel::sonate;
    using gui::tunnel_ui::EchoTracking;
    const auto active_after=[](double from) {
        for(double key=sonate::slot_after(from).utc;key<from+120.;key+=sonate::spacing)
            if(sonate::field_plan(sonate::slot_at(key),sonate::Profile::rapid).active)return key;
        throw std::runtime_error("no active Rapid echo key in test interval");
    };
    for(const bool inverted:{false,true})for(const double sign:{-1.,1.}) {
        Fixture f;
        EchoTracking tracker;
        double key=active_after(f.start);
        for(unsigned n=0;n<4;++n) {
            const double applied=tracker.prepare(key);
            const double expected_applied=n<2?0.:sign*(3750.+150.*(n-1));
            check(std::abs(applied-expected_applied)<.5,
                  "echo tracker applied an unconfirmed point or failed to carry a confirmed point");
            const double dial=f.dial_at(key)+550.+applied;
            const double wanted=sign*(3750.+150.*n);
            auto evidence=scheduled_echo(f,key,dial,wanted,inverted,31+n);
            check(evidence.carrier.has_value()&&
                  std::isfinite(evidence.carrier->absolute_rf_hz),
                  "echo carrier did not provide a finite modulation-qualified measurement");
            check(evidence.mission_observations==0,
                  "scheduled echo trained Mission orbital observations");
            const bool accepted=tracker.observe(evidence.field,*evidence.carrier,evidence.dial,evidence.predicted);
            check(accepted,"native field and FM carrier did not jointly qualify a public echo");
            const double physical_offset=*evidence.field.if_offset_hz;
            check(std::abs(physical_offset)<=4000.&&
                  (n<2||std::abs(physical_offset)<250.),
                  "tracked dial did not keep each public IF field inside the recenter span");
            check(!tracker.observe(evidence.field,*evidence.carrier,evidence.dial,evidence.predicted),
                  "one public field was counted twice after tracker movement");
            key=active_after(key+1.);
        }
        check(std::abs(tracker.prepare(key)-sign*4200.)<.5,
              "echo tracker did not follow the four-key prediction-relative carrier ramp");
    }

    // Broadband IF noise can swamp the phase-span check well before the
    // paired Bell sidebands and the correct four data lanes disappear.
    for(const bool inverted:{false,true}) {
        Fixture f;
        const double key=active_after(f.start);
        const auto e=scheduled_echo(f,key,f.dial_at(key)+550.,1800.,inverted,31,true,1.25f);
        check(e.carrier&&e.carrier->modulation_span_hz>6500.&&
              std::abs(e.carrier->absolute_rf_hz-e.dial-1800.)<10.&&!e.mission_observations,
              "Noisy paired sidebands failed independent echo-only carrier confirmation");
    }

    // Confirm a real offset first. A single missing or disagreeing
    // field must leave it intact. Two must reopen the nominal window.
    for(const bool disagree:{false,true}) {
        Fixture f;
        EchoTracking tracker;
        double key=active_after(f.start);
        for(unsigned n=0;n<4;++n,key=active_after(key+1.)) {
            const auto correction=tracker.prepare(key);
            check(correction==(n<2?0.:700.),"isolated dropout or outlier moved the dial");
            if(n>=2&&!disagree)continue;
            const double residual=n<2?700.:n==2?-900.:-1200.;
            const auto e=scheduled_echo(f,key,f.dial_at(key)+550.+correction,residual,false,81+n);
            auto wrong=*e.carrier;
            wrong.absolute_rf_hz+=180.;
            check(!tracker.observe(e.field,wrong,e.dial,e.predicted),
                  "inconsistent raw field and spectral center trained the receiver");
            check(tracker.observe(e.field,*e.carrier,e.dial,e.predicted),
                  "qualifying measurement rejected after a conflicting center");
        }
        check(tracker.prepare(key)==0.,"tracking did not expire after two unconfirmed keys");
    }

    // Just outside the search, the nearest in-band sideband can itself
    // produce four strong lanes. A stronger carrier in the guard region
    // must veto that false center independently of successful data recovery.
    for(const double magnitude:{4200.,5500.})for(const bool inverted:{false,true})for(const double sign:{-1.,1.}) {
        Fixture f;
        EchoTracking tracker;
        auto key=active_after(f.start);
        const double wanted=sign*magnitude;
        auto misleading=tracker;
        for(unsigned i=0;i<2;++i,key=active_after(key+1.)) {
            check(tracker.prepare(key)==0.,"unacquired echo moved the starting dial");
            const auto e=scheduled_echo(f,key,f.dial_at(key)+550.,wanted,inverted,88+i,false);
            check(!e.carrier&&!e.mission_observations&&e.edge&&
                  tracker.observe_edge(e.field,*e.edge,e.dial,e.predicted),
                  "out-of-window IF carrier lost its guard classification");
            check(!tracker.observe_edge(e.field,*e.edge,e.dial,e.predicted),
                  "one edge observation counted twice");
            check(misleading.prepare(key)==0.,"single edge burst shifted the dial");
            auto wrong=*e.edge;
            if(i)wrong.absolute_rf_hz=e.dial-wanted;
            check(misleading.observe_edge(e.field,wrong,e.dial,e.predicted),
                  "test edge observation unexpectedly absent");
        }
        check(misleading.prepare(key)==0.,"conflicting edge directions opened a trial");
        // Mirror session preparation. A missed PTT never commits the
        // tentative tracker, so both actual opportunities remain.
        auto missed=tracker;
        check(missed.prepare(key)==sign*2000.,"trial not prepared before a missed key");
        key=active_after(key+1.);
        auto failed=tracker;
        for(unsigned i=0;i<2;++i,key=active_after(key+1.)) {
            const auto bias=tracker.prepare(key);
            check(bias==sign*2000.&&tracker.probing()&&failed.prepare(key)==bias,
                  "two matching edge carriers did not open a bounded receive trial");
            const auto e=scheduled_echo(f,key,f.dial_at(key)+550.+bias,wanted,inverted,91+i);
            check(tracker.observe(e.field,*e.carrier,e.dial,e.predicted),
                  "shifted receive window failed to confirm its field");
        }
        check(std::abs(tracker.prepare(key)-wanted)<.5&&!tracker.probing(),
              "trial was not replaced by a confirmed RX correction");
        check(failed.prepare(key)==0.&&!failed.probing(),"unverified receive trial persisted");
        const auto e=scheduled_echo(f,key,f.dial_at(key)+550.,wanted,inverted,94,false);
        check(e.edge&&!failed.observe_edge(e.field,*e.edge,e.dial,e.predicted),
              "failed edge trial repeated without new frequency evidence");
    }

    // A later guard peak must invalidate an earlier estimate even without
    // a gap, a VFO change or a new key to clear the carrier estimator.
    Fixture mixed;
    const double key=active_after(mixed.start);
    const auto frame=tunnel::transmit("AB3PI",mixed.relay->digipeater_path,
        tunnel::sonate::rapid_field(tunnel::sonate::slot_at(key).pilot,{37,43,53,61}),{true,18,4});
    tunnel::DownlinkConfig cfg;
    cfg.front_end=tunnel::FrontEnd::if12;
    cfg.spread=tunnel::Spread::none;
    cfg.add_noise=false;
    cfg.reply_delay_seconds=0;
    for(unsigned i=0;i<2;++i) {
        cfg.rf_offset_hz=i?4200.:1900.;
        const auto pcm=tunnel::simulate_downlink(frame,cfg).samples;
        check(pcm.size()>=rate/2,"mixed echo fixture too short");
        mixed.carrier.consume_if(mixed.mission,*mixed.relay,key+1.33+.5*i,
            mixed.dial,std::span(pcm).first(rate/2),i==0,false,PacketCarrierPurpose::echo);
        check(bool(mixed.carrier.last_measurement())==(i==0),"stale carrier after guard-region evidence");
    }

    Fixture interferer;
    std::vector<float> line(rate*2);
    for(std::size_t i=0;i<line.size();++i)
        line[i]=.8f*std::sin(2*std::numbers::pi*12000.*double(i)/rate);
    interferer.carrier.consume_if(interferer.mission,*interferer.relay,interferer.start,
        interferer.dial,line,true,false,PacketCarrierPurpose::echo);
    check(!interferer.carrier.last_measurement()&&interferer.count()==0,
          "strong unrelated IF line produced echo tracking evidence");
    std::mt19937 rng(51);
    std::normal_distribution<float> noise(0.f,1.25f);
    for(unsigned i=0;i<line.size();++i)
        line[i]+=noise(rng)+.3f*std::sin(2*std::numbers::pi*13200.*double(i)/rate);
    interferer.carrier.consume_if(interferer.mission,*interferer.relay,interferer.start,
        interferer.dial,line,true,false,PacketCarrierPurpose::echo);
    check(!interferer.carrier.last_measurement()&&!interferer.count(),
          "One noisy sideband with a carrier passed the paired echo test");
}
} // namespace

int main() try {
    repeated_sparse_packet_bursts();
    moving_carrier();
    fixed_interferer_and_wrong_frequency();
    wide_if_acquisition();
    wide_if_measurement_does_not_train();
    iss_packet_edge_if_stays_measurement_only();
    displaced_fields(false);
    displaced_fields(true);
    if12_rejects_tone_and_wrong_dial();
    stale_usb_tile_uses_local_carrier_prior();
    if12_projects_to_usb_audio();
    if12_projection_offset_bounds_and_chunk_continuity();
    if12_projector_preserves_bell_202_tones();
    if12_projected_sensitive_payload_decode();
    scheduled_echo_tracking();
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
