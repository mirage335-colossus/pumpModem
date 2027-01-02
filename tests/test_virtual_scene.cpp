#include "datapump/virtual_radio/scene.hpp"
#include "datapump/virtual_radio/satellite.hpp"
#include "datapump/virtual_radio/station.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"
#include "datapump/tunnel/sonate_page.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/passes.hpp"
#include "datapump/resampler.hpp"
#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/sonate.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "../src/gui/spread_presets.hpp"
#include "../src/gui/tunnel/coverage.hpp"
#include "../src/virtual_radio/packet_relay.hpp"

#include <random>
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <vector>
#include <string>
#include <algorithm>

namespace {
using namespace datapump::virtual_radio;
void check(bool okay, const char* message) {
    if (!okay) throw std::runtime_error(message);
}

struct RelayFixture {
    std::vector<float> uplink;
    std::vector<std::uint8_t> up_tones,down_tones;
    const datapump::tunnel::Relay* relay;
    datapump::satellite::Orbit orbit;
    datapump::satellite::Site site{30.5052,-97.8203,240};
    double start=0,up_seconds=0,down_seconds=0,gain_dbi=0;
    explicit RelayFixture(std::string_view service="sonate-2")
        :relay(datapump::tunnel::relay(service)),
         orbit(datapump::satellite::builtin_elements().at(relay?relay->norad:0)) {}

    void frame(const std::vector<std::uint8_t>& payload) {
        using namespace datapump;
        const auto path=relay->digipeater_path;
        uplink=tunnel::transmit("N0CALL",path,payload);
        up_tones=tunnel::transmit_tones("N0CALL",path,payload,{});
        down_tones=tunnel::transmit_tones("N0CALL",path,payload,
            tunnel::TransmitOptions{.path_repeated=true,.opening_flags=18,.closing_flags=4});
        up_seconds=double(uplink.size())/sample_rate;
        down_seconds=double(down_tones.size()*40)/sample_rate;
    }
};

std::uint32_t tone_word(std::span<const std::uint8_t> tones,std::size_t offset,std::size_t count) {
    std::uint32_t value=0;
    for(std::size_t i=0;i<count;++i)if(tones[offset+i])value|=std::uint32_t{1}<<i;
    return value;
}

RelayFixture relay_fixture(bool boundary=false) {
    using namespace datapump;
    RelayFixture result;
    std::vector<std::uint8_t> payload{'O','K'};
    if(boundary) {
        // A heavily stuffed near-maximum payload whose nominal DAC
        // length ends exactly on a pipe block. No manufactured tone data.
        payload.assign(256,'~');
        for(unsigned i=0;i<128;++i) {
            const auto n=tunnel::transmit_tones("N0CALL","DP0SNX",payload,{}).size();
            if(n%24==0)break;
            payload[i]='A';
        }
    }
    result.frame(payload);
    const double base=result.orbit.epoch_utc();
    for(unsigned step=0;step<5760;++step) {
        const double candidate=base+step*30.;
        const auto up=result.orbit.at(candidate+result.up_seconds*.5,result.site);
        const auto down=result.orbit.at(candidate+result.up_seconds+.36+result.down_seconds*.5,result.site);
        if(!up||!down||up->elevation_deg<30||down->elevation_deg<30)continue;
        const double flight=(up->range_km+down->range_km)/299792.458;
        const auto geometry=tunnel::sonate_geometry(result.orbit,{},result.site,result.site,
            candidate,result.up_seconds,result.down_seconds,.35+flight);
        tunnel::SonateScenario scenario;
        scenario.seed=1;
        scenario.tx_watts=50;
        tunnel::DownlinkConfig channel;
        channel.loss_db=145;
        channel.add_noise=false;
        const auto exchange=tunnel::sonate_exchange(geometry,scenario,channel);
        if(exchange.status==tunnel::SonateStatus::repeated&&exchange.uplink_dbm>-107&&
           exchange.cn0_db_hz>48) {
            result.start=candidate;
            return result;
        }
    }
    throw std::runtime_error("No strong overhead SONATE-2 fixture pass in the catalog window");
}

// Score the public plan against the host's independent trajectory only
// after scheduling. Use an actual exchange time but a short ARISS test
// frame to isolate the relay capture decision from message recovery.
RelayFixture aged_iss_exchange(RelayFixture fixture) {
    using namespace datapump;
    using namespace gui::tunnel_ui;
    tunnel::Mission mission;
    mission.station(fixture.site);
    Settings s;
    s.live=true;s.site=fixture.site;s.target=fixture.relay->id;
    s.sweep_policy=SweepPolicy::page;s.divider=1;
    // These low UHF arcs fail the link budget at 0 dBi. Give the
    // planner and the virtual radios the same directional station gain
    // so the stale Doppler solution can be exercised independently.
    if(s.target=="iss-uhf")fixture.gain_dbi=12.;
    s.downlink.antenna_gain_db=fixture.gain_dbi;
    mission.radius_miles(s.radius_miles);
    SatellitePaths paths(RelayTranslation{});
    const auto truth=paths.regenerative_orbit(25544).value();
    check(truth.epoch_utc()==fixture.orbit.epoch_utc(),"Unexpected ISS publication");
    for(int days=10;days<=16;++days) {
        const auto offer=offer_pass(mission,s,fixture.orbit.epoch_utc()+days*86400.,5,false);
        if(!offer)continue;
        const auto& plan=offer->plan;
        const auto limit=coverage(s,mission,*fixture.relay,plan.divider,false,plan.window.open,offer->end());
        check(limit.fits()&&limit.phase_s>0.&&!plan.partial,"Incomplete aged ISS page");
        check(plan.rf&&plan.rf->fits(),"Aged ISS offer bypassed the RF budget");
        for(std::size_t i=0;i<plan.exchanges();++i) {
            fixture.start=plan.exchange_start(i);
            const double utc=fixture.start+.5*fixture.up_seconds;
            const auto predicted=fixture.orbit.at(utc,fixture.site).value();
            const auto actual=truth.at(utc,fixture.site).value();
            const auto tx=tunnel::doppler_tuning(*fixture.relay,predicted.range_rate_km_s);
            const double error=std::abs(tx.uplink_hz*(1.-actual.range_rate_km_s/299792.458)-
                                        fixture.relay->uplink_hz);
            if(actual.elevation_deg<5.||error<=tunnel::packet_capture_hz)continue;
            if(s.target=="iss-uhf") {
                auto weak=s;
                weak.downlink.antenna_gain_db=0.;
                check(!broadcast_budget(weak,mission,*fixture.relay,plan,5).fits(),
                      "Aged UHF page ignored the weak station's RF deficit");
            }
            std::cout<<s.target<<" site "<<fixture.site.latitude_deg<<","<<fixture.site.longitude_deg
                     <<" aged exchange "<<i<<" of "<<plan.exchanges()
                     <<" at "<<std::fixed<<fixture.start<<" phase "<<limit.phase_s
                     <<" elevation floor "<<limit.elevation_floor_deg<<" TX "<<limit.uplink_hz
                     <<" RX "<<limit.downlink_hz<<" actual TX error "<<error<<std::defaultfloat<<'\n';
            return fixture;
        }
    }
    throw std::runtime_error("Aged ISS plans never missed virtual uplink capture");
}

std::array<Input,3> relay_stations(const RelayFixture& fixture,double tx_power=50) {
    using namespace datapump;
    std::array<Input,3> stations{};
    for(auto& station:stations)station.radio.antenna_gain_dbi=fixture.gain_dbi;
    stations[0].id=10;
    stations[0].radio.tunnel_norad=fixture.orbit.norad();
    stations[0].radio.site_valid=1;
    stations[0].radio.latitude=fixture.site.latitude_deg;
    stations[0].radio.longitude=fixture.site.longitude_deg;
    stations[0].radio.altitude_m=fixture.site.altitude_m;
    stations[0].radio.power_w=tx_power;
    stations[0].radio.tx_mode=Mode::fm;
    stations[1].id=11;
    stations[2].id=12;
    for(std::size_t i=1;i<stations.size();++i) {
        auto& radio=stations[i];
        radio.listening=1;
        radio.radio.tunnel_norad=fixture.orbit.norad();
        radio.radio.site_valid=1;
        radio.radio.latitude=fixture.site.latitude_deg;
        radio.radio.longitude=fixture.site.longitude_deg;
        radio.radio.altitude_m=fixture.site.altitude_m;
        radio.radio.rx_mode=Mode::fm;
        radio.radio.bandwidth_hz=12000;
    }
    return stations;
}

void relay_dials(const RelayFixture& fixture,std::array<Input,3>& stations) {
    using namespace datapump;
    const auto* relay=fixture.relay;
    const auto up=fixture.orbit.at(fixture.start+fixture.up_seconds*.5,fixture.site);
    const auto delay=.35+2*up->range_km/299792.458;
    const auto down=fixture.orbit.at(fixture.start+fixture.up_seconds+delay+
        fixture.down_seconds*.5,fixture.site);
    const auto tx=tunnel::doppler_tuning(*relay,up->range_rate_km_s);
    const auto rx=tunnel::doppler_tuning(*relay,down->range_rate_km_s);
    stations[0].radio.tx_hz=tx.uplink_hz;
    stations[1].radio.rx_hz=rx.downlink_hz;
    stations[2].radio.rx_hz=rx.downlink_hz;
}

bool relay_packet(auto& scene,std::array<Input,3>& stations,const RelayFixture& fixture,
                  double start,bool complete=true,bool collide=false,bool distort=false,
                  bool random_audio=false,bool gap=false) {
    using namespace datapump;
    std::array<Output,3> outputs{};
    auto& tx=stations[0];
    bool generated_during_key=false;
    std::mt19937 random(637);
    const auto blocks=(fixture.uplink.size()+block_size-1)/block_size;
    for(std::size_t block=0;block<blocks;++block) {
        tx.transmitting=1;
        tx.relay.start=block==0;
        tx.relay.complete=0;
        const auto samples=std::min(block_size,fixture.uplink.size()-block*block_size);
        tx.samples.fill(0);
        std::copy_n(fixture.uplink.begin()+static_cast<std::ptrdiff_t>(block*block_size),samples,
                    tx.samples.begin());
        if(distort)std::fill_n(tx.samples.begin(),std::min<std::size_t>(samples,80),1.f);
        if(random_audio)for(std::size_t i=0;i<samples;++i)
            tx.samples[i]=std::uniform_real_distribution<float>(-.85f,.85f)(random);
        const auto up_offset=block*24;
        tx.relay.up_count=static_cast<std::uint32_t>(std::min<std::size_t>(24,
            fixture.up_tones.size()-std::min(up_offset,fixture.up_tones.size())));
        tx.relay.up_tones=tone_word(fixture.up_tones,std::min(up_offset,fixture.up_tones.size()),
                                    tx.relay.up_count);
        const auto down_offset=block*24;
        tx.relay.count=static_cast<std::uint32_t>(std::min<std::size_t>(24,
            fixture.down_tones.size()-std::min(down_offset,fixture.down_tones.size())));
        tx.relay.tones=tone_word(fixture.down_tones,std::min(down_offset,fixture.down_tones.size()),
                                 tx.relay.count);
        if(collide) {
            // A second station keying the same field at equal power.
            stations[2]=tx;
            stations[2].id=12;
        }
        if(!gap||block!=1)scene.mix(stations,outputs,start+block*.02);
        generated_during_key|=outputs[1].source==Source::generated||outputs[2].source==Source::generated;
        stations[2].transmitting=0;
        stations[2].relay={};
        tx.relay={};
    }
    tx.transmitting=0;
    tx.samples.fill(0);
    tx.relay.complete=complete;
    if(collide)stations[2].relay.complete=1;
    scene.mix(stations,outputs,start+blocks*.02);
    tx.relay={};
    stations[2].relay={};
    return generated_during_key;
}

unsigned occurrences(std::string_view text,std::string_view term) {
    unsigned count=0;
    for(auto p=text.find(term);p!=text.npos;p=text.find(term,p+term.size()))++count;
    return count;
}

void relay_diagnostics_explain_one_outcome_per_attempt() {
    if(!supported())return;
    const auto fixture=relay_fixture();
    struct Stop {~Stop(){stop();}} stop_on_exit;
    for(unsigned test=0;test<5;++test) {
        start_host(fixture.start);
        auto stations=relay_stations(fixture);
        relay_dials(fixture,stations);
        if(test==1)stations[0].radio.site_valid=0;
        if(test==2)stations[0].radio.tx_hz+=5000;
        Scene scene(RelayTranslation{});
        (void)relay_packet(scene,stations,fixture,fixture.start,true,false,test==3,false,test==4);
        const auto report=bug_report();
        check(occurrences(report,"x relay ")==1,
              "relay attempt diagnostics were absent or duplicated");
        const auto position=" p="+std::to_string(datapump::tunnel::sonate::slot_at(fixture.start).position);
        check(report.find(position)!=report.npos,"relay report omitted its public calendar coordinate");
        if(test==0) {
            check(report.find("relay relayed")!=report.npos&&report.find("uplink_dBm=")!=report.npos,
                  "successful relay omitted its measured uplink level");
            const double next=fixture.start+(std::ceil(fixture.up_seconds/.02)+1)*.02;
            (void)relay_packet(scene,stations,fixture,next);
            check(occurrences(bug_report()," relay busy ")==1,
                  "a new uplink during turnaround lacked a busy outcome");
        }
        if(test==1)check(report.find("reason=site-unset")!=report.npos&&
                         report.find("uplink_residual_Hz=")==report.npos,
                         "missing site did not explain failed relay admission");
        if(test==2)check(report.find("relay outside-capture")!=report.npos&&report.find("uplink_residual_Hz=")!=report.npos,
                         "Doppler rejection omitted its frequency residual");
        if(test==3)check(report.find("reason=clipped")!=report.npos,
                         "clipped uplink did not explain failed relay capture");
        if(test==4)check(report.find("reason=discontinuity")!=report.npos,
                         "lost uplink block did not explain interrupted capture");
        stop();
    }
    // A block can reach the mixer after the rig's PTT authorization check.
    // Even the last field with no listeners must age out on the idle clock.
    const auto slot=datapump::tunnel::sonate::slot_after(fixture.start);
    start_host(slot.utc);
    auto inactive=relay_stations(fixture);
    inactive[1].listening=inactive[2].listening=0;
    relay_dials(fixture,inactive);
    Scene idle(RelayTranslation{});
    (void)relay_packet(idle,inactive,fixture,slot.utc+.18);
    idle.idle(slot.utc+3.98);
    check(bug_report().find(" RF-window ")==std::string::npos,"RF window closed before its boundary");
    idle.idle(slot.utc+4.);
    idle.idle(slot.utc+4.02);
    const auto summary=bug_report();
    check(occurrences(summary," RF-window ")==1&&
          summary.find(" p="+std::to_string(slot.position)+" RF=no-listener")!=summary.npos,
          "Idle clock did not close the last unobserved RF window exactly once");
    stop();
    check(bug_report().empty(),"relay diagnostics survived the virtual station");
}

struct RelayReception {double energy=0,sum=0;bool generated=false;};
std::array<RelayReception,2> relay_output(Scene& scene,std::array<Input,3>& stations,
                                          double start,unsigned blocks) {
    std::array<Output,3> outputs{};
    std::array<RelayReception,2> result{};
    for(unsigned block=0;block<blocks;++block) {
        scene.mix(stations,outputs,start+block*.02);
        for(std::size_t receiver=1;receiver<3;++receiver) {
            result[receiver-1].generated|=outputs[receiver].source==Source::generated;
            for(float sample:outputs[receiver].samples) {
                result[receiver-1].energy+=double(sample)*sample;
                result[receiver-1].sum+=sample;
            }
        }
    }
    return result;
}

void regenerative_tunnel_scene_requires_a_complete_real_uplink_and_tracks_receivers() {
    using namespace datapump;
    const auto fixture=relay_fixture();
    auto stations=relay_stations(fixture);
    relay_dials(fixture,stations);
    Scene scene(RelayTranslation{});
    check(!relay_packet(scene,stations,fixture,fixture.start),
          "relay return appeared while the source was keyed");
    const auto count=(fixture.uplink.size()+block_size-1)/block_size;
    const auto finish=fixture.start+count*.02+.02;
    const auto heard=relay_output(scene,stations,finish,150);
    check(heard[0].generated&&heard[1].generated&&heard[0].energy>1e-5&&heard[1].energy>1e-5,
          "complete regenerated packet did not reach both listening stations");

    const auto long_frame=relay_fixture(true);
    check(long_frame.uplink.size()%block_size==0&&long_frame.uplink.size()>110000,
          "Missing long block-boundary packet");
    for(const double ppm:{-50.,50.}) {
        auto clocked=long_frame;
        audio::Resampler dac(sample_rate,sample_rate,true);
        dac.initialize_timing(0,ppm*1e-6);
        clocked.uplink.resize(long_frame.uplink.size()+block_size);
        const auto converted=dac.process(long_frame.uplink,clocked.uplink,true);
        check(converted.consumed==long_frame.uplink.size()&&dac.finished()&&
              (ppm<0?converted.produced>converted.consumed:converted.produced<converted.consumed),
              "DAC did not exercise the selected crystal limit");
        clocked.uplink.resize(converted.produced);
        auto peers=relay_stations(clocked);
        relay_dials(clocked,peers);
        Scene edge(RelayTranslation{});
        (void)relay_packet(edge,peers,clocked,clocked.start);
        const auto first=clocked.start+((converted.produced+block_size-1)/block_size+1)*.02;
        check(relay_output(edge,peers,first,30)[0].generated,
              "Legitimate crystal error rejected a complete long packet");
    }

    // Local cochannel energy must reach the other receiver's FM detector.
    // The transmitting station cannot receive even its own local signal.
    auto duplex=relay_stations(fixture);
    relay_dials(fixture,duplex);
    Scene half_duplex(RelayTranslation{});
    check(!relay_packet(half_duplex,duplex,fixture,fixture.start),"early relay audio leaked into TX");
    duplex[1].transmitting=1;
    duplex[1].radio.tx_hz=duplex[2].radio.rx_hz;
    duplex[1].radio.tx_mode=Mode::fm;
    duplex[1].samples.fill(.6f);
    const auto half=relay_output(half_duplex,duplex,finish,40);
    check(half[1].energy>3000.,"cochannel transmitter did not capture the nearby FM detector");
    check(!half[0].generated&&half[0].energy<1e-12&&half[1].generated&&half[1].energy>1e-5,
          "half-duplex reception muted the wrong station");

    // A constant +1.5 kHz FM deviation identifies the interferer at
    // the common detector. Energy alone cannot distinguish it from AFSK.
    const auto interference=[&](double km,double power) {
        auto group=relay_stations(fixture);
        relay_dials(fixture,group);
        auto& other=group[1];
        other.radio.latitude+=km/6371.*180./std::numbers::pi;
        other.radio.power_w=power;
        other.radio.tx_hz=group[2].radio.rx_hz;
        other.radio.tx_mode=Mode::fm;
        Scene overlap(RelayTranslation{});
        (void)relay_packet(overlap,group,fixture,fixture.start);
        other.transmitting=1;
        other.samples.fill(.6f);
        const auto result=relay_output(overlap,group,finish,40);
        check(result[1].generated,"Missing satellite return during cochannel test");
        return result[1].sum;
    };
    for(double km:{9.9,10.1,20.})
        check(interference(km,50.)>4000.,"Elevated clear-path station failed to capture FM during return");
    check(std::abs(interference(20.,1.e-12))<1500.&&std::abs(interference(800.,50.))<1500.,
          "Negligible or distant cochannel signal took over the packet receiver");

    // A second complete request starts during the turnaround and spans
    // the satellite emission. It cannot create a second reply.
    auto occupied=relay_stations(fixture);
    relay_dials(fixture,occupied);
    Scene busy(RelayTranslation{});
    (void)relay_packet(busy,occupied,fixture,fixture.start);
    (void)relay_packet(busy,occupied,fixture,finish);
    const auto following=finish+count*.02+.02;
    (void)relay_output(busy,occupied,following,16);
    check(!relay_output(busy,occupied,following+.32,40)[0].generated,
          "busy satellite independently accepted another packet");
    const auto no_return=[&](auto adjust,bool complete=true,bool collide=false,bool distort=false,
                             bool random_audio=false) {
        auto local=relay_stations(fixture);
        relay_dials(fixture,local);
        adjust(local,fixture);
        Scene isolated(RelayTranslation{});
        (void)relay_packet(isolated,local,fixture,fixture.start,complete,collide,distort,random_audio);
        const auto after=fixture.start+(fixture.uplink.size()+block_size-1)/block_size*.02+.02;
        return relay_output(isolated,local,after,150)[0];
    };
    check(!no_return([](auto& local,const auto&){local[0].radio.power_w=0.;}).generated,
          "zero-power uplink produced a regenerative return");
    check(!no_return([](auto& local,const auto&){local[0].radio.power_w=.001;}).generated,
          "weak uplink exceeded the configured receiver threshold");
    check(no_return([](auto& local,const auto&){local[0].radio.indoor_loss_db=23.;}).generated,
          "The sender's own indoor RX loss prevented a SONATE-2 relay");
    {
        auto tx=stations[0].radio,rx=stations[1].radio;
        tx.power_w=1.e-6;
        const auto field=[&]{return packet_interference_gain(tx,rx,1./299792.458);};
        const double clear=field();
        tx.indoor_loss_db=23.;
        check(clear>0&&clear<1&&field()==clear,
              "A local receiver setting changed the interfering transmitter");
        rx.indoor_loss_db=20.;
        check(std::abs(field()/clear-.1)<1.e-9,
              "A 20 dB receiver loss did not attenuate the interfering field once");
    }
    check(!no_return([](auto& local,const auto&){local[0].radio.tx_hz+=5000.;}).generated,
          "mistuned uplink reached the relay");
    {
        auto retuned=relay_stations(fixture);
        relay_dials(fixture,retuned);
        Scene retune_scene(RelayTranslation{});
        (void)relay_packet(retune_scene,retuned,fixture,fixture.start);
        retuned[1].radio.rx_hz+=20000.;
        const auto after=fixture.start+(fixture.uplink.size()+block_size-1)/block_size*.02+.02;
        const auto returned=relay_output(retune_scene,retuned,after,150);
        check(!returned[0].generated&&returned[1].generated,
              "receiver retune did not block only the retuned station");
    }
    check(!no_return([](auto& local,const auto&){local[0].radio.power_w=50.;},false).generated,
          "interrupted packet produced a complete relay return");
    check(!no_return([](auto& local,const auto&){local[0].radio.power_w=50.;},true,true).generated,
          "colliding uplink still produced a successful return");
    check(!no_return([](auto&,const auto&){},true,false,true).generated,
          "clipped uplink audio produced a successful return");
    check(!no_return([](auto&,const auto&){},true,false,false,true).generated,
          "level-matched non-AFSK uplink produced a successful return");
    check(!no_return([](auto& local,const auto&){local[0].radio.tx_mode=Mode::usb;}).generated,
          "wrong uplink mode reached the FM regenerative relay");

    auto outside=fixture;
    bool below_horizon=false;
    for(unsigned seconds=900;seconds<5000;seconds+=30) {
        const auto up=outside.orbit.at(fixture.start+seconds+fixture.up_seconds*.5,outside.site);
        const auto down=outside.orbit.at(fixture.start+seconds+fixture.up_seconds+.4+
            fixture.down_seconds*.5,outside.site);
        if(up&&down&&up->elevation_deg<0&&down->elevation_deg<0) {
            outside.start=fixture.start+seconds;
            below_horizon=true;
            break;
        }
    }
    check(below_horizon,"could not construct an out-of-pass relay fixture");
    auto out_stations=relay_stations(outside);
    relay_dials(outside,out_stations);
    Scene out_scene(RelayTranslation{});
    (void)relay_packet(out_scene,out_stations,outside,outside.start);
    const auto out_after=outside.start+(outside.uplink.size()+block_size-1)/block_size*.02+.02;
    check(!relay_output(out_scene,out_stations,out_after,150)[0].generated,
          "below-horizon geometry produced a regenerative return");
}

void packet_antenna_legs(const RelayFixture& fixture) {
    // Inspect the regenerated carrier before FM limiting hides amplitude.
    struct Probe {
        SatellitePaths paths{RelayTranslation{}};
        PacketRelay relay;
        explicit Probe(unsigned norad):relay(norad){}
        void mix(std::span<const Input> stations,std::span<Output>,double utc) {
            relay.advance(stations,utc,paths);
        }
    };
    const auto norad=fixture.orbit.norad();
    const bool iss=norad==25544;
    // At the two fixed December ISS passes these powers are below capture
    // with a 5 dBi installed vertical, but inside with a 6 dBi beam.
    const double watts=!iss?50.:fixture.relay->id=="iss-vhf"?.2:1.5;
    auto stations=relay_stations(fixture,watts);
    relay_dials(fixture,stations);
    const double at=fixture.start+fixture.up_seconds+.4;
    auto rx=stations[1].radio;
    rx.downlink_loss_db=100.;
    rx.antenna_gain_dbi=6.;
    if(iss) {
        Probe vertical(norad);
        stations[0].radio.antenna_gain_dbi=5.;
        (void)relay_packet(vertical,stations,fixture,fixture.start);
        check(!vertical.relay.downlink(rx,at),"ISS vertical bypassed uplink installation or pattern loss");
    }
    Probe beam(norad);
    stations[0].radio.antenna_gain_dbi=6.;
    (void)relay_packet(beam,stations,fixture,fixture.start);
    const auto field=[&](double gain) {
        auto listener=rx;
        listener.antenna_gain_dbi=gain;
        const auto ray=beam.relay.downlink(listener,at);
        check(ray&&std::abs(ray->field)>0&&std::abs(ray->field)<.7,"Missing or limited packet return");
        return ray->field;
    };
    const auto look=beam.paths.regenerative_orbit(norad).value().at(at+.01,fixture.site).value();
    const double pattern=-20.*std::log10(std::cos(look.elevation_deg*std::numbers::pi/180.));
    const auto db_step=[&](double a,double b){return 20.*std::log10(field(b)/field(a));};
    check(std::abs(db_step(-3.,5.)-8.)<1.e-6&&std::abs(db_step(5.,6.)-4.-pattern)<1.e-6,
          "Packet receiver gain did not remove exactly one installed vertical pattern");
    rx.downlink_loss_db=190.;
    check(std::abs(db_step(5.,6.)-(iss?1.:4.+pattern))<1.e-6,
          "Packet receiver did not respect the service's modeled or selected loss floor");
}

void iss_packet_scene_keeps_aging_predictions_physical_on_both_bands() {
    using namespace datapump;
    for(const auto* id:{"iss-vhf","iss-uhf"}) {
        RelayFixture good(id);
        // With the December 30 orbit the Cedar Park UHF offers stay in
        // capture. Use Seattle for both the fresh and aged UHF exchanges.
        if(good.relay->id=="iss-uhf")good.site={47.60,-122.33,0.};
        good.frame({'O','K'});
        const auto passes=satellite::predict_passes(good.orbit,good.site,good.orbit.epoch_utc(),2*86400.,{},5.);
        const auto high=std::ranges::find_if(passes,[](const auto& pass){return pass.peak_elevation_deg>=30.;});
        check(high!=passes.end(),"No fresh ISS control pass");
        good.start=high->peak_utc-10.;
        packet_antenna_legs(good);
        const auto watts=satellite::ic7100_power_scale_watts(good.relay->uplink_hz);
        auto stations=relay_stations(good,watts);
        relay_dials(good,stations);
        Scene fresh(RelayTranslation{});
        check(!relay_packet(fresh,stations,good,good.start),
              "ISS return appeared before its uplink ended");
        const auto after=good.start+(good.uplink.size()+block_size-1)/block_size*.02+.02;
        const auto received=relay_output(fresh,stations,after,150);
        check(received[0].generated&&received[1].generated&&
              received[0].energy>1e-5&&received[1].energy>1e-5,
              "Fresh public ISS pass failed to carry a real ARISS packet on VHF or UHF");

        auto indoor=relay_stations(good,watts);
        relay_dials(good,indoor);
        indoor[0].radio.indoor_loss_db=23.;
        Scene isolated(RelayTranslation{});
        (void)relay_packet(isolated,indoor,good,good.start);
        check(relay_output(isolated,indoor,after,40)[0].generated,
              "The sender's own indoor RX loss prevented an ISS relay");

        const auto stale=aged_iss_exchange(good);
        auto old_dials=relay_stations(stale,watts);
        relay_dials(stale,old_dials);
        Scene aged(RelayTranslation{});
        (void)relay_packet(aged,old_dials,stale,stale.start);
        const auto late=stale.start+(stale.uplink.size()+block_size-1)/block_size*.02+.02;
        const auto missed=relay_output(aged,old_dials,late,150);
        check(!missed[0].generated&&!missed[1].generated,
              "An aged ISS prediction bypassed physical uplink capture");

        // Counterfactual only, after the public plan and its failure.
        // Change just the uplink dial to exclude power or downlink loss
        // as the cause of the missing return.
        SatellitePaths paths(RelayTranslation{});
        const auto truth=paths.regenerative_orbit(25544).value();
        const auto actual=truth.at(stale.start+.5*stale.up_seconds,stale.site).value();
        old_dials[0].radio.tx_hz=tunnel::doppler_tuning(*stale.relay,actual.range_rate_km_s).uplink_hz;
        Scene retuned(RelayTranslation{});
        (void)relay_packet(retuned,old_dials,stale,stale.start);
        const auto returned=relay_output(retuned,old_dials,late,150);
        check(returned[0].generated&&returned[1].generated,
              "Correcting only the aged ISS uplink dial failed to restore the relay");
    }
}

double tone_power(const Samples& samples, double hz) {
    std::complex<double> sum{};
    const auto first = block_size / 2;
    for (std::size_t i = first; i < samples.size(); ++i) {
        const auto phase = -2 * std::numbers::pi * hz * i / sample_rate;
        sum += double(samples[i]) * std::complex(std::cos(phase), std::sin(phase));
    }
    return std::norm(sum) / std::pow(double(samples.size() - first), 2);
}

void tune_moves_signal_and_usb_filters_wrong_side() {
    Scene scene;
    Input tx, rx;
    tx.id = 1;
    tx.transmitting = 1;
    tx.radio.tx_hz = 28000000;
    tx.radio.tx_mode = Mode::usb;
    tx.radio.power_w = 10;
    rx.id = 2;
    rx.listening = 1;
    rx.radio.noise_db = -60;

    Samples current{};
    double phase = 0;
    double seen = 0, rejected = 0;
    for (unsigned block = 0; block < 18; ++block) {
        for (std::size_t i = 0; i < block_size; ++i) {
            tx.samples[i] = float(std::cos(phase));
            phase += 2 * std::numbers::pi * 1500 / sample_rate;
        }
        rx.radio.rx_hz = 28001000;
        Output out;
        const std::array<Input,2> stations{tx,rx};
        std::array<Output,2> outputs{};
        scene.mix(stations, outputs, 1000 + block * .02);
        current = outputs[1].samples;
        seen = tone_power(current, 500);
        rejected = tone_power(current, 1500);
    }
    check(seen > 0.005, "retuned USB signal did not move to 500 Hz");
    check(seen > rejected * 12, "receiver passed the wrong tuned audio");

    // Moving the USB dial above the signal puts the received carrier on the
    // rejected sideband. Its energy must not fold into the audible passband.
    rx.radio.rx_hz = 28002000;
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    for (unsigned block = 0; block < 12; ++block) {
        scene.mix(stations, outputs, 1001 + block * .02);
        for (std::size_t i = 0; i < block_size; ++i) {
            tx.samples[i] = float(std::cos(phase));
            phase += 2 * std::numbers::pi * 1500 / sample_rate;
        }
        stations[0] = tx;
    }
    check(tone_power(outputs[1].samples, 500) < .001,
          "USB receiver accepted the signal after it moved to -500 Hz");
}

void keyed_signal_has_a_finite_analog_tail() {
    Scene scene;
    Input tx, rx;
    tx.id = 1; tx.transmitting = 1;
    tx.radio.tx_hz = 14074000;
    rx.id = 2; rx.listening = 1;
    rx.radio.rx_hz = 28000000;
    tx.radio.tx_hz = 28000000;
    rx.radio.noise_db = -60;
    double phase = 0;
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    for (std::size_t i = 0; i < block_size; ++i) {
        stations[0].samples[i] = float(std::cos(phase));
        phase += 2 * std::numbers::pi * 1500 / sample_rate;
    }
    scene.mix(stations, outputs, 2000);
    stations[0].transmitting = 0;
    stations[0].samples.fill(0);
    scene.mix(stations, outputs, 2000.02);
    double power = 0;
    for (auto sample : outputs[1].samples) power += double(sample) * sample;
    check(power > 1e-5, "receiver lost the delayed signal/filter tail at key-up");
}

void retune_and_receive_interruptions_discard_old_tails() {
    Scene scene;
    Input tx, rx;
    tx.id = 50; tx.transmitting = 1; tx.radio.tx_hz = 28000000;
    rx.id = 51; rx.listening = 1; rx.radio.rx_hz = 28000000;
    rx.radio.noise_db = -60;
    double phase = 0;
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    for (std::size_t i = 0; i < block_size; ++i) {
        stations[0].samples[i] = float(std::cos(phase));
        phase += 2 * std::numbers::pi * 1500 / sample_rate;
    }
    scene.mix(stations, outputs, 2500);
    stations[0].transmitting = 0;
    stations[0].samples.fill(0);
    stations[1].radio.rx_hz = 28100000;
    scene.mix(stations, outputs, 2500.02);
    stations[1].radio.rx_hz = 28000000;
    stations[1].listening = 0;
    scene.mix(stations, outputs, 2500.04);
    stations[1].listening = 1;
    scene.mix(stations, outputs, 2500.06);
    check(tone_power(outputs[1].samples, 1500) < .001,
          "retune or RX interruption replayed a stale tail");
}

void if_output_preserves_rf_sideband_placement() {
    Scene scene;
    Input tx, rx;
    tx.id = 20; tx.transmitting = 1; tx.radio.tx_hz = 28000000;
    rx.id = 21; rx.listening = 1;
    rx.radio.rx_hz = 28000000; rx.radio.rx_mode = Mode::if12;
    rx.radio.bandwidth_hz = 20000; rx.radio.noise_db = -60;
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    double phase = 0;
    for (unsigned block = 0; block < 12; ++block) {
        for (std::size_t i = 0; i < block_size; ++i) {
            stations[0].samples[i] = float(std::cos(phase));
            phase += 2 * std::numbers::pi * 1500 / sample_rate;
        }
        scene.mix(stations, outputs, 5000 + block * .02);
    }
    check(tone_power(outputs[1].samples, 13500) > .005,
          "USB RF offset was not projected above the 12 kHz IF center");
}

void independent_dials_hear_one_satellite_translator() {
    constexpr RelayTranslation session{44909};
    Scene scene(session);
    SatellitePaths nominal(RelayTranslation{}), shifted(session);
    std::array<Input,3> stations{};
    std::array<Output,3> outputs{};
    auto& tx = stations[0];
    tx.transmitting = 1;
    tx.radio = Radio{.tx_hz=145965000., .latitude=30.5052, .longitude=-97.8203,
                     .site_valid=1, .norad=44909, .tx_mode=Mode::lsb};
    for (std::size_t n = 0; n < block_size; ++n)
        tx.samples[n] = float(.5 * std::cos(2 * std::numbers::pi * 1500 * n / sample_rate));
    const Radio rx{.rx_hz=435640000., .latitude=32.74884, .longitude=-105.9776,
                   .site_valid=1, .norad=44909};
    for (unsigned id : {1u,2u}) {
        stations[id].id = id;
        stations[id].listening = 1;
        stations[id].radio = rx;
    }
    // The same RS-44 pass as test_virtual_satellite. Both receivers follow
    // Doppler, but only the second compensates the relay's translation.
    const double start = std::chrono::duration<double>(
        std::chrono::sys_days(std::chrono::year{2026}/12/26).time_since_epoch()).count() +
        13 * 3600 + 40 * 60;
    double residual = 0;
    for (unsigned block = 0; block < 8; ++block) {
        const double utc = start + block * .02;
        const auto reference = nominal.path(tx.radio, rx, utc);
        const auto actual = shifted.path(tx.radio, rx, utc);
        check(reference && actual, "missing two-site RS-44 scene");
        residual = actual->carrier_hz - reference->carrier_hz;
        stations[1].radio.rx_hz = reference->carrier_hz;
        stations[2].radio.rx_hz = actual->carrier_hz;
        scene.mix(stations, outputs, utc);
    }
    const auto& raw = outputs[1].samples;
    const auto& corrected = outputs[2].samples;
    check(tone_power(raw, 1500 + residual) > 8 * tone_power(raw, 1500) &&
          tone_power(corrected, 1500) > 8 * tone_power(corrected, 1500 + residual),
          "shared inverting relay or independent downlink correction lost the tone");

    // Straddle the upper uplink edge with two LSB tones. Only the higher
    // audio tone lies inside the relay. Both would fit in the ground IF.
    const datapump::satellite::Orbit orbit(datapump::satellite::builtin_elements().at(44909));
    for (std::size_t n = 0; n < block_size; ++n)
        tx.samples[n] = float(.25 * (std::cos(2 * std::numbers::pi * 500 * n / sample_rate) +
                                    std::cos(2 * std::numbers::pi * 2500 * n / sample_rate)));
    stations[2].radio.rx_mode = Mode::if12;
    stations[2].radio.bandwidth_hz = 20000;
    for (unsigned block = 8; block < 16; ++block) {
        const double utc = start + block * .02;
        const auto up = orbit.at(utc, {tx.radio.latitude, tx.radio.longitude, tx.radio.altitude_m});
        check(up.has_value(), "missing RS-44 uplink geometry");
        tx.radio.tx_hz = 145996500. / (1. - up->range_rate_km_s / 299792.458);
        const auto actual = shifted.path(tx.radio, rx, utc);
        check(actual.has_value(), "valid LSB sideband cut off at relay edge");
        stations[1].radio.rx_hz = stations[2].radio.rx_hz = actual->carrier_hz;
        scene.mix(stations, outputs, utc);
    }
    check(tone_power(raw, 2500) > 40 * tone_power(raw, 500) &&
          tone_power(corrected, 14500) > 40 * tone_power(corrected, 12500),
          "out-of-band uplink leaked through the relay into USB or wide IF");
}

void linear_satellite_rf_window_is_anonymous_and_bounded() {
    if(!supported())return;
    constexpr RelayTranslation session{44909};
    const double start = std::chrono::duration<double>(
        std::chrono::sys_days(std::chrono::year{2026}/12/26).time_since_epoch()).count() +
        13 * 3600 + 40 * 60;
    start_host(start);
    struct Stop { ~Stop(){stop();} } stop_on_exit;
    Scene scene(session);
    SatellitePaths translated(session);
    Input tx,rx;
    tx.id=30;tx.transmitting=1;
    tx.radio=Radio{.tx_hz=145965000.,.latitude=30.5052,.longitude=-97.8203,
                   .site_valid=1,.norad=44909,.tx_mode=Mode::lsb};
    rx.id=31;rx.listening=1;
    rx.radio=Radio{.rx_hz=435640000.,.latitude=32.74884,.longitude=-105.9776,
                   .site_valid=1,.norad=44909};
    for(std::size_t n=0;n<block_size;++n)
        tx.samples[n]=float(.5*std::cos(2*std::numbers::pi*1500*n/sample_rate));
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    for(unsigned block=0;block<501;++block) {
        const double utc=start+block*.02;
        const auto path=translated.path(stations[0].radio,stations[1].radio,utc);
        check(path.has_value(),"missing public RS-44 diagnostic fixture path");
        stations[1].radio.rx_hz=path->carrier_hz;
        scene.mix(stations,outputs,utc);
    }
    const auto report=bug_report();
    check(occurrences(report,"relay RF-window")==1&&
          report.find("sat=44909")!=std::string::npos&&
          report.find("RF=present")!=std::string::npos&&
          report.find("signal_dBFS=")!=std::string::npos&&
          report.find("floor_dBFS=")!=std::string::npos,
          "linear satellite window omitted anonymous modeled signal and background");
    check(report.find("435640000")==std::string::npos&&
          report.find("30.5052")==std::string::npos&&
          report.find("-97.8203")==std::string::npos,
          "linear satellite window exposed dials or site coordinates");
    scene.idle(start+10.02);
    check(occurrences(bug_report(),"relay RF-window")==2,
          "unkey did not close the remaining partial window");
    stop();
    check(bug_report().empty(),"linear satellite window survived its virtual station");

    // A long integration can have a nonpositive sensitivity in dB-Hz.
    // Check the mixer's signal and floor *before* noise is superposed.
    // The report quantizes both readings separately to 3 dB.
    for(const int threshold:{0,-3}) {
        start_host(start+12.);
        Scene calibrated(session);
        stations[1].radio.link_budget(10.+threshold,10.);
        for(int block=0;block<20;++block) {
            const auto utc=start+12.+block*.02;
            const auto path=translated.path(tx.radio,stations[1].radio,utc);
            check(path.has_value(),"missing signed sensitivity test path");
            stations[1].radio.rx_hz=path->carrier_hz;
            calibrated.mix(stations,outputs,utc);
        }
        calibrated.idle(start+12.4);
        const auto readings=bug_report();
        const std::string key="modeled_CN0_dBHz~";
        const auto index=readings.find(key);
        check(index!=std::string::npos&&
              std::abs(std::stoi(readings.substr(index+key.size()))-(threshold+2))<=4,
              "nonpositive Matrix sensitivity treated as an absent link budget");
        stop();
    }
    stations[1]=rx;

    start_host(start+20.);
    Scene no_listener(session);
    // Two overlapping spacecraft must close independently. An arbitrary
    // station-supplied number cannot create an event in the shared report.
    auto other=tx;
    other.id=tx.id+1;
    other.radio.norad=43803;
    no_listener.mix(std::array{tx,other},outputs,start+20.);
    other.radio.norad=1234567;
    no_listener.mix(std::array{tx,other},outputs,start+20.02);
    const auto first_close=bug_report();
    check(occurrences(first_close,"relay RF-window")==1&&
          first_close.find("sat=43803 RF=no-listener")!=std::string::npos,
          "overlapping transmissions closed the wrong satellite window");
    no_listener.idle(start+20.04);
    const auto both=bug_report();
    check(occurrences(both,"relay RF-window")==2&&
          both.find("sat=44909 RF=no-listener")!=std::string::npos,
          "unexpected anonymous satellite window count on unkey");
    stop();

    start_host(start+40.);
    Scene missing_site(session);
    stations[0].radio.site_valid=0;
    stations[1].listening=1;
    const double missing_start=start+40.;
    missing_site.mix(stations,outputs,missing_start);
    missing_site.idle(missing_start+10.02);
    const auto missing=bug_report();
    check(missing.find("missing-site")!=std::string::npos&&
          missing.find("RF=absent")!=std::string::npos,
          "linear satellite window hid a missing transmitter site or modeled path");
    stop();

    start_host(start+60.);
    Scene empty_audio(session);
    stations[0].radio.site_valid=1;
    stations[0].samples.fill(0.f);
    const double quiet_start=start+60.;
    const auto quiet_path=translated.path(stations[0].radio,stations[1].radio,quiet_start);
    check(quiet_path.has_value(),"missing quiet-signal fixture path");
    stations[1].radio.rx_hz=quiet_path->carrier_hz;
    empty_audio.mix(stations,outputs,quiet_start);
    empty_audio.idle(quiet_start+10.02);
    const auto quiet=bug_report();
    check(quiet.find("RF=absent")!=std::string::npos&&
          quiet.find("signal_dBFS=")==std::string::npos,
          "zero transmitter audio was reported as a received satellite signal");
    stop();
}

double noise_power(int db) {
    Scene scene;
    Input rx;
    rx.id = 3; rx.listening = 1; rx.radio.rx_hz = 28000000; rx.radio.noise_db = db;
    std::array<Input,1> stations{rx};
    std::array<Output,1> outputs{};
    double power = 0;
    for (unsigned block = 0; block < 64; ++block) {
        scene.mix(stations, outputs, 3000 + block * .02);
        for (float sample : outputs[0].samples) power += double(sample) * sample;
    }
    return power / (64 * block_size);
}
void added_noise_is_independent_and_scaled_to_the_replay_floor() {
    const double quiet = noise_power(-60);
    const double normal = noise_power(0);
    check(quiet > 1e-9 && quiet < 1e-5, "default added noise is not near -60 dB");
    check(normal > quiet * 1.4 && normal < quiet * 2.7,
          "0 dB added noise is not relative to the replay background");
}

double calibrated_link_power(double initial_margin, double later_margin, bool rekey=false) {
    Scene scene;
    Input tx, rx;
    tx.id = 10; tx.transmitting = 1; tx.radio.tx_hz = 28000000;
    rx.id = 11; rx.listening = 1; rx.radio.rx_hz = 28000000;
    rx.radio.noise_db = -60;
    rx.radio.margin_db = initial_margin;
    double phase = 0, power = 0;
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    for (unsigned block = 0; block < 20; ++block) {
        for (std::size_t i = 0; i < block_size; ++i) {
            stations[0].samples[i] = float(std::cos(phase));
            phase += 2 * std::numbers::pi * 1500 / sample_rate;
        }
        if (block == 10) stations[1].radio.margin_db = later_margin;
        if (rekey) stations[0].transmitting = block < 8 || block >= 10;
        scene.mix(stations, outputs, 4000 + block * .02);
        if (block >= 12)
            for (float sample : outputs[1].samples) power += double(sample) * sample;
    }
    return power / (8 * block_size);
}
void near_threshold_calibration_stays_fixed_during_the_link() {
    const auto initial = calibrated_link_power(12, 12);
    const auto changing = calibrated_link_power(12, 30);
    check(initial > 0 && std::abs(changing / initial - 1) < .12,
          "receiver margin adjustment changed attenuation during an active link");
    check(calibrated_link_power(12,30,true)<.04*initial,
          "next terrestrial transmission ignored an updated receiver budget");
}

void known_cn0_calibration_uses_the_replay_noise_floor() {
    Scene scene;
    Input tx, rx;
    tx.id = 30; tx.transmitting = 1; tx.radio.tx_hz = 28000000;
    rx.id = 31; rx.listening = 1; rx.radio.rx_hz = 28000000;
    rx.radio.noise_db = -60;
    rx.radio.link_budget(52.,12.);
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    double phase = 0;
    for (unsigned block = 0; block < 20; ++block) {
        for (std::size_t i = 0; i < block_size; ++i) {
            stations[0].samples[i] = float(std::cos(phase));
            phase += 2 * std::numbers::pi * 1500 / sample_rate;
        }
        scene.mix(stations, outputs, 6000 + block * .02);
    }
    const double signal_rms = std::sqrt(2 * tone_power(outputs[1].samples, 1500));
    const double target_rms = .00045 * std::sqrt(
        2 * std::pow(10., 42. / 10.) / sample_rate);
    check(signal_rms > target_rms * .8 && signal_rms < target_rms * 1.2,
          "known C/N0 was not calibrated to the replay noise floor plus 2 dB");
}

double fm_tone_coherence(double margin) {
    Scene scene;
    Input tx, rx;
    tx.id = 40; tx.transmitting = 1; tx.radio.tx_hz = 28000000;
    tx.radio.tx_mode = Mode::fm;
    rx.id = 41; rx.listening = 1; rx.radio.rx_hz = 28000000;
    rx.radio.rx_mode = Mode::fm; rx.radio.bandwidth_hz = 12000;
    rx.radio.margin_db = margin; rx.radio.noise_db = -60;
    std::array<Input,2> stations{tx,rx};
    std::array<Output,2> outputs{};
    double phase = 0;
    for (unsigned block = 0; block < 40; ++block) {
        for (std::size_t i = 0; i < block_size; ++i) {
            stations[0].samples[i] = float(std::cos(phase));
            phase += 2 * std::numbers::pi * 1000 / sample_rate;
        }
        scene.mix(stations, outputs, 7000 + block * .02);
    }
    double total = 0;
    for (float sample : outputs[1].samples) total += double(sample) * sample;
    total /= block_size;
    return total > 0 ? 2 * tone_power(outputs[1].samples, 1000) / total : 0;
}
void fm_fades_reduce_demodulated_signal_quality() {
    const double strong = fm_tone_coherence(0);
    const double faded = fm_tone_coherence(80);
    check(strong > .65 && faded < strong * .65,
          "FM fade did not reduce discriminator signal quality");
}

void fm_capture_depends_on_the_combined_rf() {
    Scene scene;
    std::array<Input, 3> stations{};
    std::array<Output, 3> outputs{};
    for (unsigned t = 0; t < 2; ++t) {
        auto& tx = stations[t];
        tx.id = t;
        tx.transmitting = 1;
        tx.radio.tx_mode = Mode::fm;
        tx.radio.tx_hz = 28000000;
        const double hz = t == 0 ? 700 : 1300;
        for (std::size_t n = 0; n < block_size; ++n)
            tx.samples[n] = float(.45 * std::cos(2 * std::numbers::pi * hz * n / sample_rate));
    }
    auto& rx = stations[2];
    rx.id = 2;
    rx.listening = 1;
    rx.radio.rx_hz = 28000000;
    rx.radio.rx_mode = Mode::fm;
    rx.radio.bandwidth_hz = 12000;
    for (unsigned strong = 0; strong < 2; ++strong) {
        stations[strong].radio.power_w = 10;
        stations[1 - strong].radio.power_w = .025;
        for (unsigned block = 0; block < 5; ++block)
            scene.mix(stations, outputs, 8000 + (5 * strong + block) * .02);
        const double wanted = tone_power(outputs[2].samples, strong == 0 ? 700 : 1300);
        const double other = tone_power(outputs[2].samples, strong == 0 ? 1300 : 700);
        check(wanted > .02 && wanted > other * 25,
              "cochannel FM stations were independently demodulated instead of capturing the stronger carrier");
    }
}

void am_envelope_uses_the_filtered_rf() {
    Scene scene;
    std::array<Input, 2> stations{};
    std::array<Output, 2> outputs{};
    auto& tx = stations[0];
    tx.transmitting = 1;
    tx.radio.tx_mode = Mode::am;
    tx.radio.tx_hz = 28000000;
    for (std::size_t n = 0; n < block_size; ++n)
        tx.samples[n] = float(.5 * std::sin(2 * std::numbers::pi * 900 * n / sample_rate));
    auto& rx = stations[1];
    rx.id = 1;
    rx.listening = 1;
    rx.radio.rx_hz = 28000000;
    rx.radio.rx_mode = Mode::am;
    rx.radio.bandwidth_hz = 6000;
    for (unsigned block = 0; block < 5; ++block)
        scene.mix(stations, outputs, 9000 + block * .02);
    const auto wanted = tone_power(outputs[1].samples, 900);
    check(wanted > .03 && tone_power(outputs[1].samples, 0) < 1e-5,
          "AM envelope detector lost modulation or retained the carrier DC");
    rx.radio.rx_hz += 8000;
    for (unsigned block = 0; block < 5; ++block)
        scene.mix(stations, outputs, 9000.1 + block * .02);
    check(tone_power(outputs[1].samples, 900) < wanted * .001,
          "off-channel AM signal bypassed the receive passband");
}

double spread_echo_energy(std::uint32_t spread) {
    Scene scene;
    std::array<Input, 2> stations{};
    std::array<Output, 2> outputs{};
    auto& tx = stations[0];
    tx.id = 1;
    tx.transmitting = 1;
    tx.radio.tx_hz = 28000000;
    tx.samples[900] = 0.8f;
    auto& rx = stations[1];
    rx.id = 2;
    rx.listening = 1;
    rx.radio.rx_hz = tx.radio.tx_hz;
    rx.radio.spread = spread;
    rx.radio.noise_db = -60;
    for (unsigned block = 0; block < 3; ++block) {
        tx.transmitting = block == 0;
        if (block != 0) tx.samples.fill(0.f);
        scene.mix(stations, outputs, 1'800'000'000. + block * .02);
        if (block != 1) continue;
        double energy = 0;
        // HF Worst declares a 7 ms excess path. The direct pulse and the
        // analytic-converter decay have ended before this echo window.
        // The 31-sample analytic converter and 64-sample receive filter
        // centre the echo at 900 + 336 + 31 + 64 - 960 = 371.
        for (std::size_t n = 320; n < 424; ++n)
            energy += double(outputs[1].samples[n]) * outputs[1].samples[n];
        return energy;
    }
    return 0;
}

void terrestrial_spread_uses_shared_profiles_and_keeps_echo_tail() {
    const auto presets = datapump::gui::fast_spread_presets();
    check(presets.size() == 13, "virtual spread menu does not share every Fast choice");
    check(presets[0].id == "none", "virtual spread Off baseline moved");
    std::uint32_t worst = 0;
    for (std::size_t i = 0; i < presets.size(); ++i)
        if (presets[i].id == "hf-worst") worst = static_cast<std::uint32_t>(i);
    check(worst != 0, "shared HF Worst preset is missing");
    for(std::uint32_t i=0;i<presets.size();++i)
        check(std::isfinite(spread_echo_energy(i)), "spread produced a nonfinite signal at station UTC");
    const double baseline = spread_echo_energy(0);
    // One independent diffuse ray can be arbitrarily close to a deep
    // null. Check aggregate tail energy across independent scenes.
    double echo=0;
    for(int i=0;i<8;++i)echo+=spread_echo_energy(worst);
    check(baseline < 1e-4 && echo/8 > baseline + 1e-4,
          "shared terrestrial spread did not produce its delayed echo");
}

void simplex_and_station_limit_are_enforced() {
    Scene scene;
    Input only;
    only.id = 7;
    only.transmitting = 1;
    for (std::size_t i = 0; i < block_size; ++i)
        only.samples[i] = float(std::sin(2 * std::numbers::pi * 1000 * i / sample_rate));
    std::array<Input,1> stations{only};
    std::array<Output,1> outputs{};
    scene.mix(stations, outputs, 10);
    check(tone_power(outputs[0].samples, 1000) < .001,
          "station received its own simplex transmission");
    std::array<Input, 2> keyed{only, only};
    keyed[0].listening = 1;
    keyed[1].id = 8;
    std::array<Output, 2> muted{};
    scene.mix(keyed, muted, 10.02);
    check(muted[0].samples == Samples{}, "keyed simplex station received another station");
    std::array<Input,max_stations+1> excessive{};
    std::array<Output,max_stations+1> excessive_outputs{};
    bool rejected = false;
    try { scene.mix(excessive, excessive_outputs, 10); }
    catch (const std::invalid_argument&) { rejected = true; }
    check(rejected, "scene accepted an unbounded station count");
}
}

int main() {
    try {
        tune_moves_signal_and_usb_filters_wrong_side();
        keyed_signal_has_a_finite_analog_tail();
        retune_and_receive_interruptions_discard_old_tails();
        if_output_preserves_rf_sideband_placement();
        independent_dials_hear_one_satellite_translator();
        linear_satellite_rf_window_is_anonymous_and_bounded();
        added_noise_is_independent_and_scaled_to_the_replay_floor();
        near_threshold_calibration_stays_fixed_during_the_link();
        known_cn0_calibration_uses_the_replay_noise_floor();
        fm_fades_reduce_demodulated_signal_quality();
        fm_capture_depends_on_the_combined_rf();
        am_envelope_uses_the_filtered_rf();
        terrestrial_spread_uses_shared_profiles_and_keeps_echo_tail();
        simplex_and_station_limit_are_enforced();
        regenerative_tunnel_scene_requires_a_complete_real_uplink_and_tracks_receivers();
        packet_antenna_legs(relay_fixture());
        relay_diagnostics_explain_one_outcome_per_attempt();
        iss_packet_scene_keeps_aging_predictions_physical_on_both_bands();
        std::cout << "virtual RF scene checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
