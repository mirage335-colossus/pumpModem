#include "datapump/satellite/traffic.hpp"
#include "datapump/satellite/detector.hpp"
#include "datapump/satellite/places.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>
#include <vector>

using namespace datapump::satellite;
namespace {
constexpr double epoch=1800000000.;
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
std::vector<float> scene(const Mode& mode,std::size_t block,double start,double seconds,
                         bool visible=true,double elevation=90,bool historical=false,double gain_db=0) {
    Traffic traffic;
    std::vector<float> out(static_cast<std::size_t>(seconds*8000));
    for(std::size_t i=0;i<out.size();i+=block) {
        auto n=std::min(block,out.size()-i);
        TrafficFrame f{mode,start+double(i)/8000,listening_center_hz(mode)-1500,
            0,0,mode.norad==43700?40000.:1000.,elevation,visible,0,0,0,historical};
        f.gain_db=gain_db;
        traffic.render(f,std::span<float>(out).subspan(i,n));
    }
    return out;
}
void decode(const Mode& mode) {
    auto pcm=scene(mode,1000,epoch,32,true,90,false,mode.norad==43700?36:0);
    Detector detector;
    bool ft4=false,ft8=false;
    for(std::size_t i=0;i<pcm.size();i+=1000) {
        auto n=std::min<std::size_t>(1000,pcm.size()-i);
        for(auto d:detector.push(std::span<const float>(pcm).subspan(i,n),8000,epoch+double(i)/8000,0)) {
            ft4|=d.kind==Detection::ft4;
            ft8|=d.kind==Detection::ft8;
            if(d.kind!=Detection::power)
                check(d.qth&&d.qth->latitude_deg==42.5&&d.qth->longitude_deg==-71.,
                      "standard CQ did not encode the configured sender");
        }
    }
    check(ft4&&ft8,"production detector did not decode simulated FT4 and FT8");
}
void callers(std::span<const Mode> modes) {
    constexpr Site cedar_park{30.5129,-97.8187,0};
    const CallerPopulation population(cedar_park),replay(cedar_park);
    auto grid=[](Site s) {return std::pair{std::floor(s.latitude_deg),std::floor(s.longitude_deg/2)};};
    for(unsigned m:{0u,1u,5u}) {
        std::set<std::pair<double,double>> grids;
        std::array<unsigned,std::size(satellite_places)> classes{};
        for(unsigned turn=0;turn<24;++turn) {
            const double utc=epoch+120*turn;
            std::set<std::pair<double,double>> simultaneous;
            for(unsigned peer=0;peer<3;++peer) {
                const auto source=population.caller(modes[m],utc,peer);
                check(source.id&&source.id<=std::size(satellite_places)&&
                      source.id==replay.caller(modes[m],utc+119.999,peer).id,
                      "caller changed within group or across replay");
                const auto site=satellite_places[source.id-1].site;
                check(site.latitude_deg==source.site.latitude_deg&&site.longitude_deg==source.site.longitude_deg,
                      "uplink did not use the caller's actual town");
                auto& seen=classes[source.id-1];
                check(!seen||seen==peer+1,"same station changed RF profile");
                seen=peer+1;
                check(simultaneous.insert(grid(site)).second,"simultaneous stations shared a grid");
                grids.insert(grid(site));
            }
        }
        check(grids.size()>=12,"regional scenario repeated too few grids");
    }
    const CallerPopulation remote({-89.98,0,0});
    check(!remote.caller(modes[0],epoch,0).id&&!population.caller(modes[2],epoch,0).id&&
          !population.caller(modes[6],epoch,0).id,"sparse, GEO or historical fallback changed");

    // Three scheduled stations in the first group. Only pass audio to the
    // production detector and check the grids recovered from the FT payloads.
    const auto& mode=modes[0];
    Traffic traffic;
    Detector detector;
    std::array<float,1000> audio;
    std::set<std::pair<double,double>> received;
    bool ft8=false;
    for(std::size_t i=0;i<32*8000;i+=audio.size()) {
        const double utc=epoch+double(i)/8000;
        TrafficFrame f{mode,utc,listening_center_hz(mode)-1500,0,0,1000,90,true,0,0};
        f.peer=traffic_peer(mode,utc);
        const auto source=population.caller(mode,utc,f.peer);
        f.caller_id=source.id;
        f.sender=source.site;
        f.gain_db=18;
        traffic.render(f,audio);
        for(const auto& d:detector.push(audio,8000,utc,0)) {
            if(d.kind==Detection::power)continue;
            const auto expected=population.caller(mode,d.utc,traffic_peer(mode,d.utc));
            check(d.qth&&grid(*d.qth)==grid(expected.site),"decoded grid differs from uplink location");
            received.insert(grid(*d.qth));
            ft8|=d.kind==Detection::ft8;
        }
    }
    check(ft8&&received.size()==3,"could not recover distinct regional FT4 and FT8 grids");
}
void gain(const Mode& mode) {
    // Match identical noise, filter, slot and geometry, and measure sample
    // amplitude rather than trusting a modeled SNR or threshold setting.
    const auto noise=scene(mode,1000,epoch,3,false);
    auto rms=[&](double gain) {
        auto pcm=scene(mode,1000,epoch,3,true,90,false,gain);
        double power=0;
        for(std::size_t i=0;i<pcm.size();++i) {
            const double amplitude=pcm[i]-noise[i];
            power+=amplitude*amplitude;
        }
        return std::sqrt(power/pcm.size());
    };
    const double nominal=rms(0);
    const double six=rms(6)/nominal;
    check(nominal>.005&&six>1.95&&six<2.01,"receive gain did not scale amplitude once");
    check(rms(-6)/nominal>.49&&rms(-6)/nominal<.52,"negative receive gain");
    TrafficFrame reference{mode,epoch,listening_center_hz(mode)-1500,0,0,1000,90,true,0,0};
    const auto a=traffic_budget(reference);
    reference.gain_db=40;
    const auto b=traffic_budget(reference);
    const double expected=std::pow(10.,(b.cn0_db_hz-a.cn0_db_hz)/20);
    // The common payload gain implies a weaker caller input than the
    // prior 40 W reference, so RX gain reaches forwarded noise earlier.
    check(std::abs(a.spacecraft_input_dbm+116)<1e-8&&
          std::abs(a.carrier_eirp_dbw+30-a.spacecraft_input_dbm-transponder(mode).gain_db())<1e-8&&
          std::abs(rms(40)/nominal-expected)<.001&&expected>17&&expected<20,
          "audio gain disagrees with the forwarded-noise thermal limit");
}
void burst_levels(const Mode& mode) {
    // One isolated RS-44 FT4 call, centered well inside the flat part of
    // the USB filter. Include the filter tail in the energy measurement.
    const auto noise=scene(mode,1000,epoch,6,false);
    auto measure=[&](unsigned peer,double up,double down,double elevation,
                     NoiseEnvironment environment=NoiseEnvironment::typical) {
        Traffic traffic;
        std::array<float,1000> audio;
        double energy=0;
        BurstCoverage burst;
        for(std::size_t i=0;i<noise.size();i+=audio.size()) {
            TrafficFrame f{mode,epoch+double(i)/8000,listening_center_hz(mode)-1500,
                           0,0,down,elevation,true,0,0};
            f.peer=peer;f.uplink_range_km=up;
            f.noise=environment;
            const auto result=traffic.render(f,audio);
            if(result.complete) {
                check(!burst.complete&&result.in_band&&!result.ft8,"isolated FT4 coverage");
                burst=result;
            }
            for(std::size_t j=0;j<audio.size();++j) {
                const double signal=audio[j]-noise[i+j];
                energy+=signal*signal;
            }
        }
        const double noise_2500=.06*.06*2500/4000;
        const double snr=10*std::log10(energy/(40320*noise_2500));
        check(burst.complete&&std::abs(snr-burst.snr_db)<.05,"FT4 level disagrees with audio");
        return snr;
    };
    const double nominal=measure(0,1500,1000,90);
    check(std::abs(nominal+8.48401)<.02,"RS-44 reference carrier share and thermal budget");
    check(std::abs(measure(0,2250,1000,90)-nominal)<.05,"caller lost drive within reach");
    check(std::abs(measure(0,4500,1000,90)-nominal+6)<.15,"unlimited uplink compensation");
    check(std::abs(measure(0,1500,2000,90)-nominal+6)<.15,"downlink distance loss");
    check(measure(0,1500,1000,5)<nominal-3,"missing low-elevation loss");
    const double fixed=measure(2,1500,1000,90);
    check(fixed<nominal-3&&std::abs(measure(2,3000,1000,90)-fixed+6)<.15,
          "weak fixed-drive station lost its uplink loss");
    const auto quiet=measure(0,1500,1000,90,NoiseEnvironment::quiet);
    const auto noisy=measure(0,1500,1000,90,NoiseEnvironment::noisy);
    check(quiet>nominal&&noisy<nominal&&std::abs(quiet-noisy-3.491)<.02,
          "selected physical noise environment did not reach receive audio");
}
void boundaries(const Mode& mode) {
    // Different block sizes represent the same simulated time at any wall speed.
    auto slow=scene(mode,800,epoch,2);
    auto fast=scene(mode,1000,epoch,2);
    for(std::size_t i=0;i<slow.size();++i)
        check(std::abs(slow[i]-fast[i])<.0001,"block-size dependent scene");
    auto invisible=scene(mode,1000,epoch,2,false);
    auto below=scene(mode,1000,epoch,2,true,-1);
    check(slow!=invisible&&invisible==below,"visibility failed to suppress relay");
    auto voice=scene(mode,1000,epoch+45,2);
    auto quiet=scene(mode,1000,epoch+45,2,false);
    double difference=0;
    for(std::size_t i=0;i<voice.size();++i)difference+=std::abs(voice[i]-quiet[i]);
    check(difference>1,"non-FT voice activity missing");
    Traffic t;
    std::vector<float> bad(1001);
    bool rejected=false;
    try {t.render({mode,epoch,listening_center_hz(mode)-1500,0,0,1000,90,true,0,0},bad);}
    catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"unbounded audio block accepted");
}
void curved(const Mode& mode) {
    auto render=[&](std::size_t block) {
        Traffic t;
        std::vector<float> result(8000*18);
        const double drift=-mode.downlink_hz*.02/299792.458;
        for(std::size_t i=0;i<result.size();i+=block) {
            const double dt=double(i)/8000;
            TrafficFrame f{mode,epoch+dt,listening_center_hz(mode)-1500+drift*dt,
                .5+.02*dt,.02,1000,90,true,-2+.01*dt,.01,drift};
            t.render(f,std::span<float>(result).subspan(i,std::min(block,result.size()-i)));
        }
        return result;
    };
    const auto a=render(800),b=render(1000);
    double worst=0;
    for(std::size_t i=0;i<a.size();++i)worst=std::max(worst,double(std::abs(a[i]-b[i])));
    check(worst<.0002,"curved pass phase depends on block boundaries");
}
void sideband(const Mode& mode) {
    // Subtract the matching noise-only scene. The suppressed carrier can
    // be below the audio filter while much of the upper sideband survives.
    auto rms=[&](double carrier) {
        Traffic on,off;
        std::array<float,1000> a{},b{};
        TrafficFrame frame{mode,epoch+45,listening_center_hz(mode)-1100-carrier,0,0,1000,90,true,0,0};
        on.render(frame,a);
        frame.sender_visible=false;
        off.render(frame,b);
        double power=0;
        for(std::size_t i=0;i<a.size();++i)power+=(a[i]-b[i])*(a[i]-b[i]);
        return std::sqrt(power/a.size());
    };
    const auto reference=rms(450);
    check(reference>.005,"missing in-band SSB");
    for(double carrier:{200.,0.,-300.})
        check(rms(carrier)>.2*reference,"lost overlapping SSB with carrier outside the filter");
    for(double carrier:{-8000.,-3000.,-2350.,2850.,8000.})
        check(rms(carrier)<.02*reference,"out-of-band image or alias in SSB audio");
}
void power(const Mode& mode) {
    auto pcm=scene(mode,1000,epoch+65,5,true,90,false,6);
    Detector detector;
    bool power=false,decoded=false;
    for(std::size_t i=0;i<pcm.size();i+=1000) {
        const auto n=std::min<std::size_t>(1000,pcm.size()-i);
        for(auto d:detector.push(std::span<const float>(pcm).subspan(i,n),8000,epoch+65+double(i)/8000,0)) {
            power|=d.kind==Detection::power&&std::abs(d.audio_hz-1200)<20;
            decoded|=d.kind==Detection::ft4||d.kind==Detection::ft8;
        }
    }
    check(power&&!decoded,"CW should produce power evidence without an FT decode");
}
void conditional(const std::span<const Mode> modes) {
    // AO-7's example mode alternates; TO-108's example is on 2 s in 7 s.
    auto relay_present=[](const Mode& mode,double utc) {
        return scene(mode,1000,utc,.5)!=scene(mode,1000,utc,.5,false);
    };
    check(!relay_present(modes[3],epoch+15)&&relay_present(modes[4],epoch+15),"AO-7 mode B schedule");
    check(relay_present(modes[3],epoch+5415)&&!relay_present(modes[4],epoch+5415),"AO-7 mode A schedule");
    check(!simulated_relay_active(modes[3],epoch+15)&&simulated_relay_active(modes[4],epoch+15)&&
          simulated_relay_active(modes[3],epoch+5415)&&!simulated_relay_active(modes[4],epoch+5415),
          "AO-7 availability differs from the audio");
    const double on=std::ceil((epoch+66)/7)*7;
    check(relay_present(modes[7],on)&&!relay_present(modes[7],on+2),"TO-108 duty cycle");
    check(simulated_relay_active(modes[7],on+1.875)&&!simulated_relay_active(modes[7],on+2)&&
          !simulated_relay_active(modes[7],on+6.875)&&simulated_relay_active(modes[7],on+7),
          "TO-108 interrupted path was available continuously");
    auto current=scene(modes[6],1000,epoch,1);
    auto quiet=scene(modes[6],1000,epoch,1,false);
    auto historical=scene(modes[6],1000,epoch,1,true,90,true);
    check(current==quiet&&historical!=quiet,"historical FO-29 digital must be opt-in");
    check(concurrent_caller(modes[0],epoch)&&!concurrent_caller(modes[0],epoch+120)&&
          !concurrent_caller(modes[6],epoch),"simultaneous calls not intermittent");
    check(!relay_present(modes[0],epoch+90),"lost quiet interval");
    const auto sparse=epoch+2*3600;
    const auto silent=epoch+4*3600;
    check(!relay_present(modes[0],sparse+1)&&relay_present(modes[0],sparse+61)&&
          !relay_present(modes[0],sparse+120+15+61),"missing sparse CW regime");
    check(!relay_present(modes[0],silent+1)&&!relay_present(modes[0],silent+61)&&
          !relay_present(modes[0],silent+1200+1)&&simulated_relay_active(modes[0],silent+1),
          "no-caller window confused with disabled transponder");
    check(!relay_present(modes[5],epoch+3600+31)&&relay_present(modes[0],epoch+3600+31),
          "all satellites shared the same active hour");
    auto beacon=[&](double elevation) {
        std::array<float,1000> audio;
        Traffic traffic;
        traffic.render({modes[0],silent+1.5,modes[0].beacon_hz-1500,0,0,1000,elevation,false,0,0},audio);
        return audio;
    };
    check(beacon(90)!=beacon(-1),"no callers suppressed the direct beacon");
    check(listening_center_hz(modes[2])-1550==10489540000.,"QO-100 digital USB tuning");
    check(traffic_peer(modes[0],epoch+16)==traffic_peer(modes[0],epoch+28)&&
          traffic_peer(modes[0],epoch+1)!=traffic_peer(modes[0],epoch+9),
          "callers did not alternate on complete slot boundaries");
}
}
int main() {
    try {
        auto modes=catalog();
        check(simulated_relay_covers(modes[7],7,2)&&!simulated_relay_covers(modes[7],7,448)&&
              !simulated_relay_covers(modes[7],8.5,1),"TO-108 cycle aliasing");
        check(!simulated_relay_covers(modes[3],5399,2)&&simulated_relay_covers(modes[4],5400,2),
              "AO-7 mode change");
        decode(modes[0]); // RS-44 includes occasional FT8.
        decode(modes[2]); // QO-100 digital segment.
        callers(modes);
        gain(modes[0]);
        burst_levels(modes[0]);
        boundaries(modes[0]);
        sideband(modes[0]);
        curved(modes[0]);
        power(modes[0]);
        conditional(modes);
        std::cout<<"Satellite traffic checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
