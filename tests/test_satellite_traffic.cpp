#include "datapump/satellite/traffic.hpp"
#include "datapump/satellite/detector.hpp"
#include "datapump/satellite/places.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>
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
// Reproduce the published Cedar Park comparison and then exercise the
// actual filtered, noisy audio with a fixed dial and the measured geometry.
// This is a controlled FT4 slot, not a claim about the historical schedule.
void cedar_park_levels(const Mode& mode) {
    const bool rs=mode.norad==44909;
    const double start=epoch+7.5;
    const double target=rs?435612700.:145857700.;
    const double rate=rs?.865756:4.40125,acceleration=rs?.010343:.0220609;
    const double slope=-target*acceleration/299792.458;
    TrafficFrame f{mode,start,target*(1-rate/299792.458)-(rs?1024.:2116.),
                   rate,acceleration,rs?3683.:1613.,rs?6.2:9.4,true,0,0};
    f.peer=traffic_peer(mode,start);
    f.uplink_elevation_deg=30;
    f.ft4_callers=Ft4Callers::reference;
    const auto original=traffic_budget(f);
    check(f.peer==1&&std::abs(original.cn0_db_hz-10*std::log10(2500.)-(rs?-18.205:-11.918))<.02,
          "original low-elevation reference changed");
    const auto analog=traffic_budget(f,TrafficSignal::analog);
    f.ft4_callers=Ft4Callers::strong;
    const auto high=traffic_budget(f);
    check(std::abs(std::pow(10.,high.carrier_eirp_dbw/10)-(rs?.8:.0125))<1e-7&&
          std::abs(high.linear_gain_db-original.linear_gain_db)<1e-9&&
          std::abs(high.carrier_eirp_dbw-original.carrier_eirp_dbw-
                  (high.spacecraft_input_dbm-original.spacecraft_input_dbm))<1e-9,
          "strong scenario changed gain or bypassed the uplink");
    check(traffic_budget(f,TrafficSignal::analog).cn0_db_hz==analog.cn0_db_hz&&
          traffic_budget(f,TrafficSignal::ft8).cn0_db_hz==original.cn0_db_hz&&
          std::abs(transponder(mode).gain_db()-(rs?122.9897:115.9897))<1e-5,
          "FT4 case leaked into other modes or local planning");
    f.relay_model.gain_delta_db=10;
    const auto hot=traffic_budget(f);
    check(hot.spacecraft_input_dbm==high.spacecraft_input_dbm&&
          std::abs(hot.demand_eirp_dbw-high.demand_eirp_dbw-10)<1.e-8&&
          (rs?hot.compression_db>2:hot.compression_db==0)&&
          hot.cn0_db_hz>high.cn0_db_hz,
          "gain experiment changed the distant station drive or lost common saturation");
    f.relay_model={};
    f.ft4_callers=Ft4Callers::mixed;
    std::set<double> levels;
    for(unsigned id=1;id<=64;++id) {
        f.caller_id=id;
        const double level=traffic_budget(f).cn0_db_hz;
        f.utc+=120;
        check(level==traffic_budget(f).cn0_db_hz,"caller level changed on a repeat");
        levels.insert(level);
    }
    check(levels.size()==4&&*levels.begin()==original.cn0_db_hz&&*levels.rbegin()==high.cn0_db_hz,
          "mixed population lost its reference or strong endpoint");
    f.ft4_callers=Ft4Callers::strong;
    f.health.dynamic=true;f.health.available=.1;f.health.background=1;
    check(traffic_budget(f).compression_db>10,"strong user bypassed shared loading");
    f.health={};f.health.relay=false;
    check(!std::isfinite(traffic_budget(f).cn0_db_hz),"strong caller bypassed an outage");
    f.health={};f.uplink_range_km=rs?6000.:4000.;
    check(traffic_budget(f).cn0_db_hz<high.cn0_db_hz-5,"strong user has unlimited control");

    // Rounded values from the archived element pairs at the reported
    // midpoint and the center of DM13 or EM97. Never use a fitted receiver
    // level or synthetic message to steer the detector.
    f.sender=rs?Site{33.5,-117.,0}:Site{37.5,-81.,500};
    f.uplink_range_km=rs?2025.82:890.847;
    f.uplink_elevation_deg=rs?34.276:27.092;
    f.uplink_accel_km_s2=rs?.0188221:.0373002;
    f.altitude_km=rs?1324.96:452.413;
    f.caller_id=0;
    for(auto profile:{Ft4Callers::reference,Ft4Callers::field,Ft4Callers::strong}) {
        f.ft4_callers=profile;
        Traffic transmitter,muted;
        Detector receiver;
        std::array<float,1000> audio{},floor{};
        BurstCoverage burst;
        std::optional<SignalLevel> measured;
        double energy=0;
        for(int block=0;block<60;++block) {
            const double dt=block*.125-2.972;
            f.utc=start+block*.125;
            f.downlink_rate_km_s=rate+acceleration*dt;
            f.uplink_rate_km_s=(rs?1.97026:4.65229)+f.uplink_accel_km_s2*dt;
            const auto b=transmitter.render(f,audio);
            if(b.complete)burst=b;
            auto quiet=f;quiet.sender_visible=false;
            muted.render(quiet,floor);
            for(std::size_t j=0;j<audio.size();++j) {
                const double x=audio[j]-floor[j];
                energy+=x*x;
            }
            for(const auto& d:receiver.push(audio,8000,f.utc,slope))
                if(d.kind==Detection::ft4&&d.qth&&maidenhead4(*d.qth)==maidenhead4(f.sender))
                    measured=d.level;
        }
        const double pcm=10*std::log10(energy/(40320*.06*.06*2500/4000));
        std::cout<<mode.name<<" FT4 "<<(profile==Ft4Callers::strong?"strong":profile==Ft4Callers::field?"field":"reference")
                 <<" PCM "<<pcm<<" dB, estimate "<<(measured?std::to_string(measured->snr_2500_db):"unavailable")<<'\n';
        check(burst.in_band&&std::abs(pcm-burst.snr_db)<.08,
              "low-elevation generated FT4 level disagrees with filtered PCM");
        if(profile==Ft4Callers::field) {
            const auto b=traffic_budget(f);
            const double eirp=b.spacecraft_input_dbm-30+b.uplink_loss_db-transponder(mode).receive_dbi;
            check(std::abs(std::pow(10.,eirp/10.)-(rs?80.07756:8.061235))<.001&&
                  std::abs(pcm-(rs?-3.23:-6.33))<.1&&measured&&
                  std::abs(measured->snr_2500_db-pcm)<1.5,
                  "field example lost its conditional uplink, frame energy or decode");
        } else if(profile==Ft4Callers::strong) {
            check(pcm>(rs?-3.:-5.)&&pcm<(rs?0.:-2.),"upper case missed the strong field example");
            check(measured&&std::abs(measured->snr_2500_db-pcm)<1.5,
                  "Doppler-corrected receiver missed strong synthetic FT4 audio or mismeasured it");
        } else check(pcm<(rs?-20.:-13.),"lost weak example");
    }
}
void matched_station(std::span<const Mode> modes) {
    for(unsigned i:{0u,1u,2u,5u,6u}) {
        const auto& m=modes[i];
        for(unsigned peer=0;peer<3;++peer) {
            TrafficFrame f{m,epoch+1,listening_center_hz(m)-1500,0,0,1700,30,true,0,0};
            f.peer=peer;f.uplink_range_km=2400;f.uplink_elevation_deg=10;
            auto fixed=f;fixed.ft4_callers=Ft4Callers::four_watts;
            for(auto kind:{TrafficSignal::analog,TrafficSignal::ft8})
                check(traffic_budget(f,kind).cn0_db_hz==traffic_budget(fixed,kind).cn0_db_hz,
                      "LEO FT4 drive changed unrelated modulation");
            if(i==2) {
                check(traffic_budget(f).cn0_db_hz==traffic_budget(fixed).cn0_db_hz,
                      "LEO example applied to GEO");
                continue;
            }
            const auto low=traffic_budget(fixed);
            fixed.relay_model.gain_basis=RelayGainBasis::idle_minus12;
            const auto high=traffic_budget(fixed);
            check(std::abs(high.spacecraft_input_dbm-30+high.uplink_loss_db-
                        transponder(m).receive_dbi-10*std::log10(4.))<1e-9&&
                  low.spacecraft_input_dbm==high.spacecraft_input_dbm&&high.cn0_db_hz>low.cn0_db_hz&&
                  high.cn0_db_hz<=high.solo_ceiling_cn0_db_hz+1e-9,"matched FT4 EIRP or bound");
            fixed.uplink_range_km*=.5;
            check(std::abs(traffic_budget(fixed).spacecraft_input_dbm-high.spacecraft_input_dbm-
                           20*std::log10(2.))<1e-8,"matched FT4 silently compensated range");
            fixed.health.relay=false;
            check(!std::isfinite(traffic_budget(fixed).cn0_db_hz),"matched station ignored relay outage");
        }
    }
}

void uplink_policies(std::span<const Mode> modes) {
    // Compare actual filtered audio against the compensated reference.
    // The same sample-grid noise is removed with the relay disabled.
    constexpr double fs=8000,c=299792.458,tau=2*std::numbers::pi;
    for(unsigned which:{0u,1u,2u}) {
        auto m=modes[0];
        if(which==1)m=modes[1];
        if(which==2) {
            // Synthetic non-inverting linear translation with the same
            // traffic calendar. No claim about RS-44's actual mode.
            m.inverting=false;
        }
        for(double slot_start:{epoch+.7,epoch+15.7}) {
            const auto render=[&](FtUplink policy,double speed,std::size_t block,
                                  bool relay=true,std::optional<double> step={}) {
                Traffic traffic;
                std::vector<float> out(8000);
                for(std::size_t i=0;i<out.size();i+=block) {
                    const double t=slot_start+double(i)/fs;
                    TrafficFrame f{m,t,listening_center_hz(m)-1500,0,0,1000,90,true,speed,0};
                    f.health.beacon=false;f.health.relay=relay;
                    f.ft_uplink=policy;f.uplink_step_rate_km_s=step;
                    traffic.render(f,std::span<float>(out).subspan(i,std::min(block,out.size()-i)));
                }
                return out;
            };
            const auto noise=render(FtUplink::mixed,0,1000,false);
            const auto reference=render(FtUplink::compensated,.2,1000);
            const auto fixed=render(FtUplink::fixed,.2,1000);
            const auto stepped=render(FtUplink::stepped,.2,1000,true,.1);
            const auto split=render(FtUplink::stepped,.2,800,true,.1);
            for(std::size_t i=0;i<split.size();++i)
                check(std::abs(split[i]-stepped[i])<.0001,"stepped uplink depends on block size");
            const auto mixed=render(FtUplink::mixed,.2,1000);
            check(mixed!=fixed&&mixed!=reference,"default lost independent peer compensation");
            auto analytic=[&](const std::vector<float>& x) {
                std::vector<std::complex<double>> out(x.size());
                for(std::size_t n=32;n+32<x.size();++n) {
                    double q=0;
                    for(int k=1;k<32;k+=2) {
                        const double w=2./(std::numbers::pi*k)*(.5+.5*std::cos(std::numbers::pi*k/32));
                        q+=w*((x[n-k]-noise[n-k])-(x[n+k]-noise[n+k]));
                    }
                    out[n]={x[n]-noise[n],q};
                }
                return out;
            };
            const auto ref=analytic(reference);
            const auto correlation=[&](const std::vector<float>& audio,double hz) {
                const auto y=analytic(audio);
                std::complex<double> sum{};
                double a=0,b=0;
                for(std::size_t i=32;i+32<y.size();++i) {
                    sum+=std::conj(ref[i])*y[i]*std::polar(1.,-tau*hz*double(i)/fs);
                    a+=std::norm(ref[i]);b+=std::norm(y[i]);
                }
                return std::abs(sum)/std::sqrt(a*b);
            };
            const double sign=m.inverting?-1.:1.;
            const double center=m.norad==43803?145858000.:435613000.;
            const double desired=m.uplink_hz+sign*(center-300-m.downlink_hz);
            const double fixed_shift=sign*(-desired*.2/c);
            const double step_shift=sign*(desired*(-.1/c)/(1-.1/c))*(1-.2/c);
            check(correlation(fixed,fixed_shift)>.8&&correlation(fixed,-fixed_shift)<.25&&
                  correlation(fixed,0)<.25,"fixed uplink lost signed geometric Doppler");
            check(correlation(stepped,step_shift)>.8&&correlation(stepped,0)<.25,
                  "stepped uplink ignored held command or inversion");
        }
    }
}

void decode_policies(std::span<const Mode> modes) {
    // Only the generated audio reaches the production detector. Small
    // geometric changes keep the complete FT frames in the listening band.
    const auto& mode=modes[0];
    for(auto policy:{FtUplink::mixed,FtUplink::compensated,FtUplink::fixed,FtUplink::stepped}) {
        Traffic traffic;
        Detector detector;
        std::array<float,1000> audio{};
        bool ft4=false,ft8=false;
        unsigned complete=0;
        for(std::size_t i=0;i<30*8000;i+=audio.size()) {
            const double utc=epoch+double(i)/8000;
            TrafficFrame f{mode,utc,listening_center_hz(mode)-1500,0,0,1000,90,true,.03,0};
            f.health.beacon=false;f.ft_uplink=policy;
            f.uplink_step_rate_km_s=.03;
            const auto coverage=traffic.render(f,audio);
            complete+=coverage.complete&&coverage.in_band;
            for(const auto& d:detector.push(audio,8000,utc,0)) {
                ft4|=d.kind==Detection::ft4;
                ft8|=d.kind==Detection::ft8;
            }
        }
        check(ft4&&ft8&&complete>=2,"uplink policy lost complete decoded FT traffic");
    }
    // Policies apply only to FT signals. Voice, CW and the independent
    // ground-fed QO-100 beacon retain their existing signal paths.
    for(unsigned index:{0u,2u})for(double t:{46.,66.}) {
        const auto sample=[&](FtUplink policy) {
            Traffic traffic;
            std::array<float,1000> audio{};
            const auto& m=modes[index];
            TrafficFrame f{m,epoch+t,listening_center_hz(m)-1500,0,0,1000,90,true,.2,0};
            f.ft_uplink=policy;
            traffic.render(f,audio);
            return audio;
        };
        const auto base=sample(FtUplink::mixed);
        for(auto policy:{FtUplink::compensated,FtUplink::fixed,FtUplink::stepped})
            check(sample(policy)==base,"FT uplink policy changed analog or beacon audio");
    }
    // A fixed UHF ground uplink can leave the USB passband altogether.
    Traffic traffic;
    Detector detector;
    std::array<float,1000> audio{};
    unsigned in_band=0,decoded=0;
    for(std::size_t i=0;i<6*8000;i+=audio.size()) {
        const double utc=epoch+double(i)/8000;
        TrafficFrame f{modes[1],utc,listening_center_hz(modes[1])-1500,0,0,1000,90,true,2.,0};
        f.health.beacon=false;f.ft_uplink=FtUplink::fixed;
        const auto coverage=traffic.render(f,audio);
        in_band+=coverage.complete&&coverage.in_band;
        for(const auto& d:detector.push(audio,8000,utc,0))decoded+=d.kind==Detection::ft4;
    }
    check(!in_band&&!decoded,"out-of-band fixed uplink aliased to a valid FT4");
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
        // The synthetic RS-44 voice carrier remains at 435.611900 MHz
        // regardless of where the passive FT receiver is centred.
        TrafficFrame frame{mode,epoch+45,435611900.-carrier,0,0,1000,90,true,0,0};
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
            const double rf=listening_center_hz(mode)-1500+d.audio_hz;
            power|=d.kind==Detection::power&&std::abs(rf-435612700.)<20;
            decoded|=d.kind==Detection::ft4||d.kind==Detection::ft8;
        }
    }
    check(power&&!decoded,"CW should produce power evidence without an FT decode");
}
void conditional(const std::span<const Mode> modes) {
    // The health model owns mode and duty decisions. Exercise the audio
    // receiver independently with a fixed physical state.
    auto scene_state=[](const Mode& mode,double utc,SpacecraftState health,bool beacon_dial=false) {
        Traffic traffic;
        std::array<float,1000> audio{};
        TrafficFrame f{mode,utc,(beacon_dial?mode.beacon_hz:listening_center_hz(mode))-1500,
                       0,0,1000,90,true,0,0};
        f.health=health;
        traffic.render(f,audio);
        return audio;
    };
    SpacecraftState off;off.relay=false;off.beacon=false;
    auto relay_only=off;relay_only.relay=true;
    auto beacon_only=off;beacon_only.beacon=true;
    check(scene_state(modes[0],epoch+1,relay_only)!=scene_state(modes[0],epoch+1,off),
          "enabled relay produced no audio");
    check(scene_state(modes[0],epoch+1,beacon_only)==scene_state(modes[0],epoch+1,off),
          "disabled relay leaked at the traffic frequency");
    check(scene_state(modes[0],epoch+1.5,beacon_only,true)!=scene_state(modes[0],epoch+1.5,off,true),
          "beacon suppressed by disabled relay");
    check(scene_state(modes[0],epoch+1.5,relay_only,true)==scene_state(modes[0],epoch+1.5,off,true),
          "disabled beacon leaked");
    check(scene_state(modes[1],epoch+1.5,beacon_only,true)==scene_state(modes[1],epoch+1.5,off,true),
          "invented a beacon on a telemetry-less relay");
    check(scene_state(modes[7],epoch+3.5,beacon_only,true)!=scene_state(modes[7],epoch+3.5,off,true),
          "TO-108 continuous carrier was keyed or independently gated");
    // Demand is a separate input to the common amplifier, independent of
    // the receiver and the relay state.
    check(traffic_demand(modes[0],epoch)==1&&traffic_demand(modes[0],epoch+4*3600)==0&&
          traffic_demand(modes[5],epoch)==.38&&traffic_demand(modes[0],NAN)==0,
          "invalid competing demand");
    auto current=scene(modes[6],1000,epoch,1);
    auto quiet=scene(modes[6],1000,epoch,1,false);
    auto historical=scene(modes[6],1000,epoch,1,true,90,true);
    check(current==quiet&&historical!=quiet,"historical FO-29 digital must be opt-in");
    check(listening_center_hz(modes[2])-1550==10489540000.,"QO-100 digital USB tuning");
    check(traffic_peer(modes[0],epoch+16)==traffic_peer(modes[0],epoch+28)&&
          traffic_peer(modes[0],epoch+1)!=traffic_peer(modes[0],epoch+9),
          "callers did not alternate on complete slot boundaries");
}
void beacon_paths(const std::span<const Mode> modes) {
    auto render=[](const Mode& m,SpacecraftState h,double rate=0.) {
        std::array<float,4000> pcm{};
        Traffic traffic;
        for(int n=0;n<4000;n+=1000) {
            TrafficFrame f{m,epoch+.1+n/8000.,m.beacon_hz-1500,0,0,
                           m.norad==43700?38000.:1000.,60,false,0,0};
            f.gain_db=m.norad==43700?36.:0.;
            f.health=h;
            f.beacon_up.rate_km_s=rate;
            traffic.render(f,std::span(pcm).subspan(n,1000));
        }
        return pcm;
    };
    SpacecraftState h;h.dynamic=true;
    auto muted=h;muted.beacon=false;
    auto shifted=h;shifted.frequency_hz=8;
    check(render(modes[0],h)==render(modes[0],shifted),
          "onboard RS-44 beacon inherited transponder drift");
    const auto& geo=modes[2];
    // A ground-fed beacon draws on the same beam as a second uplink.
    // Load the amplifier enough to make even the small beacon share visible.
    TrafficFrame caller{geo,epoch+1,geo.downlink_hz-1500,0,0,38000.,60,true,0,0};
    caller.relay_model={10,0,.1,0.};
    const auto together=traffic_budget(caller);
    caller.health.beacon=false;
    const auto alone=traffic_budget(caller);
    const double wanted=std::pow(10.,together.carrier_eirp_dbw/10.);
    check(alone.other_eirp_watts==0&&together.other_eirp_watts>0&&
          together.demand_eirp_dbw==alone.demand_eirp_dbw&&
          together.compression_db>alone.compression_db&&
          std::abs(wanted+together.other_eirp_watts+together.noise_eirp_watts-
                   together.available_eirp_watts)<1.e-8,
          "QO-100 beacon did not compete with the translated caller in beam EIRP");
    // Compare isolated beacon audio before the first FT key-down,
    // and during it. Then tune to the caller and test the reciprocal gap.
    auto keyed=[&](bool listen_beacon,double dt,bool companion) {
        auto f=caller;
        f.utc=epoch+dt;f.gain_db=36;
        f.dial_hz=(listen_beacon?geo.beacon_hz:listening_center_hz(geo))-1500;
        f.health.beacon=listen_beacon||companion;
        f.sender_visible=!listen_beacon||companion;
        Traffic tx;
        std::array<float,400> pcm{};
        tx.render(f,pcm);
        return pcm;
    };
    check(keyed(true,.1,true)==keyed(true,.1,false)&&keyed(true,.55,true)!=keyed(true,.55,false)&&
          keyed(false,.8,true)==keyed(false,.8,false)&&keyed(false,.55,true)!=keyed(false,.55,false),
          "QO-100 beacon or caller consumed headroom during key-up");
    const auto floor=render(geo,muted);
    auto off=h;off.relay=false;
    check(render(geo,off)==floor,"QO-100 beacon bypassed an unavailable relay");
    auto power=[&](const auto& pcm,double hz) {
        double x=0,y=0;
        for(std::size_t i=300;i<pcm.size();++i) {
            const double phase=2*std::acos(-1.)*hz*i/8000;
            const double sample=pcm[i]-floor[i];
            x+=sample*std::cos(phase);y+=sample*std::sin(phase);
        }
        return x*x+y*y;
    };
    const auto base=render(geo,h),hot=render(geo,shifted);
    const auto receding=render(geo,shifted,8*299792.458/2400000000.);
    check(power(base,1500)>50*power(base,1508)&&power(hot,1508)>50*power(hot,1500)&&
          power(receding,1500)>50*power(receding,1508),"QO-100 beacon omitted translator or independent uplink");
    h.available=.1;h.background=1;
    const auto weak=power(render(geo,h),1500);
    check(weak>0&&power(base,1500)>5*weak,"QO-100 beacon ignored shared compression");
}
void direct_beacon(const std::span<const Mode> modes) {
    const auto it=std::ranges::find(modes,62391,&Mode::norad);
    check(it!=modes.end()&&it->beacon_only,"missing direct beacon");
    const auto& mode=*it;
    const double start=260*std::ceil(epoch/260)+.01;
    auto sample=[&](double t,bool muted,bool visible,bool caller) {
        Traffic traffic;
        std::array<float,1000> audio{};
        TrafficFrame f{mode,t,mode.beacon_hz-1500,0,0,1000,visible?60.:-1.,
                       caller,caller?7.:0.,0};
        f.health.beacon=!muted;
        f.health.relay=caller;
        const auto budget=traffic_budget(f);
        check(!std::isfinite(budget.cn0_db_hz),"beacon acquired a relay budget");
        const auto burst=traffic.render(f,audio);
        check(!burst.complete&&!burst.in_band,"beacon produced a digital burst");
        return audio;
    };
    check(!concurrent_caller(mode,start)&&traffic_demand(mode,start)==0,
          "direct beacon acquired a caller");
    const auto on=sample(start,false,true,false),floor=sample(start,true,true,false);
    check(on!=floor&&on==sample(start,false,true,true),
          "direct beacon was silent or depended on a ground caller");
    check(sample(start,false,false,false)==sample(start,true,false,false),
          "beacon radiated below the receiver horizon");
    check(sample(start+30,false,true,false)==sample(start+30,true,true,false)&&
          sample(start+120,false,true,false)!=sample(start+120,true,true,false),
          "direct beacon did not follow intermittent CW cadence");
}
void fm_receive(const std::span<const Mode> modes) {
    for(const auto& mode:modes)if(mode.fm_only) {
        const double start=180*std::ceil((epoch+mode.norad%83)/180)-mode.norad%83+1.;
        auto sample=[&](double t,double elevation,bool caller,double offset=0.) {
            Traffic traffic;
            std::array<float,1000> audio{};
            TrafficFrame f{mode,t,mode.downlink_hz-1550+offset,0,0,1000,elevation,caller,caller?7.:0.,0};
            const auto budget=traffic_budget(f);
            check(!std::isfinite(budget.cn0_db_hz),"FM acquired a linear budget");
            const auto burst=traffic.render(f,audio);
            check(!burst.complete&&!burst.in_band,"FM produced a digital burst");
            return audio;
        };
        check(!concurrent_caller(mode,start)&&traffic_demand(mode,start)==0,
              "FM acquired a linear caller");
        check(sample(start,60,false)==sample(start,60,true)&&
              sample(start,60,false)!=sample(start,-1,false)&&
              sample(start+30,60,false)==sample(start+30,-1,false),
              "FM occupancy or receive geometry was ignored");
        const auto floor=sample(start,-1,false);
        auto energy=[&](double offset) {
            const auto x=sample(start,60,false,offset);
            double sum=0;
            for(std::size_t i=200;i<x.size();++i)sum+=(x[i]-floor[i])*(x[i]-floor[i]);
            return sum;
        };
        const auto in_band=energy(0);
        check(in_band>0&&energy(8000)<.001*in_band&&energy(-8000)<.001*in_band,
              "FM sidebands folded back across the 8 kHz audio sampling interval");
        const auto noise=noise_budget(mode,60);
        check(std::isfinite(noise.ground_system_kelvin)&&
              !std::isfinite(noise.spacecraft_system_kelvin),"FM acquired spacecraft noise");
    }
}
void concurrent_load(const Mode& mode) {
    TrafficFrame first{mode,epoch+1,listening_center_hz(mode)-1500,0,0,1300,60,true,0,0};
    first.relay_model={10,0,.1,0.};
    first.ft4_callers=Ft4Callers::strong;
    auto second=first;
    second.auxiliary=true;second.peer=1;
    const auto solo=traffic_budget(first);
    share_ft4_load(first,second);
    const auto a=traffic_budget(first),b=traffic_budget(second);
    const auto watts=[](const RelayBudget& r){return std::pow(10.,r.carrier_eirp_dbw/10.);};
    check(a.compression_db>10&&a.cn0_db_hz<solo.cn0_db_hz-10&&
          std::abs(a.compression_db-b.compression_db)<1e-9&&
          std::abs(a.other_eirp_watts-watts(b))<1e-9&&
          std::abs(watts(a)+watts(b)+a.noise_eirp_watts-.5)<1e-9,
          "simultaneous callers each spent the same output headroom");
    second.sender_visible=false;
    share_ft4_load(first,second);
    check(traffic_budget(first).cn0_db_hz==solo.cn0_db_hz,
          "caller beyond the horizon still compressed the other signal");
}
void shared_load(const Mode& mode) {
    // Compare the same received samples with identical noise. Competing
    // traffic affects wanted audio through common spacecraft gain reduction.
    auto sample=[&](SpacecraftState health) {
        Traffic traffic;
        std::array<float,1000> audio{};
        TrafficFrame frame{mode,epoch+1,listening_center_hz(mode)-1500,0,0,1000,90,true,0,0};
        frame.health=health;
        const auto budget=traffic_budget(frame);
        traffic.render(frame,audio);
        return std::pair{audio,budget.cn0_db_hz};
    };
    SpacecraftState off;off.relay=false;off.beacon=false;
    SpacecraftState light;light.beacon=false;light.dynamic=true;
    auto heavy=light;heavy.background=1;heavy.available=.1;
    const auto [floor,unused]=sample(off);
    const auto [a,cn_a]=sample(light);
    const auto [b,cn_b]=sample(heavy);
    double pa=0,pb=0;
    for(std::size_t i=0;i<a.size();++i) {
        const double x=a[i]-floor[i],y=b[i]-floor[i];
        pa+=x*x;pb+=y*y;
    }
    check(pa>0&&pb>0&&cn_a-cn_b>5&&
          std::abs(10*std::log10(pb/pa)-(cn_b-cn_a))<.02,
          "shared amplifier load did not reach wanted audio");
}
void hardware_drift(const Mode& mode) {
    // Measure the chirp in generated USB audio. Each 125 ms block carries
    // the frequency at its start, and phase must continue across blocks.
    constexpr double start=epoch+65.125,offset=75,rate=40;
    constexpr std::size_t count=4000;
    std::array<float,count> actual{},noise{};
    auto render=[&](std::span<float> out,bool off,double shift,double slope) {
        Traffic traffic;
        for(std::size_t i=0;i<out.size();i+=1000) {
            const double dt=double(i)/8000;
            TrafficFrame f{mode,start+dt,listening_center_hz(mode)-1500,0,0,1000,90,true,0,0};
            f.health.relay=!off;f.health.beacon=false;
            f.health.frequency_hz=shift+slope*dt;
            f.health.frequency_rate_hz_s=slope;
            traffic.render(f,out.subspan(i,std::min<std::size_t>(1000,out.size()-i)));
        }
    };
    render(actual,false,offset,rate);
    render(noise,true,0,0);
    const double cw_audio=435612700.-(listening_center_hz(mode)-1500);
    double c=0,s=0,power=0;
    for(std::size_t i=300;i<count;++i) {
        const double t=double(i)/8000;
        const double phase=2*std::acos(-1.)*((cw_audio+offset)*t+.5*rate*t*t);
        const double x=actual[i]-noise[i];
        c+=x*std::cos(phase);s+=x*std::sin(phase);power+=x*x;
    }
    check(power>0&&2*(c*c+s*s)/((count-300)*power)>.90,
          "spacecraft frequency chirp lost phase or sign across blocks");
    // A large passband shift must disappear from USB rather than alias
    // back into the audio passband. A valid FT frame becomes undecodable.
    auto burst=[&](double shift) {
        Traffic traffic;
        Detector detector;
        std::array<float,1000> pcm{};
        unsigned decodes=0,inside=0;
        for(std::size_t i=0;i<6*8000;i+=pcm.size()) {
            const double t=epoch+double(i)/8000;
            TrafficFrame f{mode,t,listening_center_hz(mode)-1500,0,0,1000,90,true,0,0};
            f.health.beacon=false;f.health.frequency_hz=shift;
            const auto b=traffic.render(f,pcm);
            inside+=b.in_band;
            for(const auto& d:detector.push(pcm,8000,t,0))decodes+=d.kind==Detection::ft4;
        }
        return std::pair{decodes,inside};
    };
    const auto nominal=burst(0),shifted=burst(15000);
    check(nominal.first&&nominal.second&&!shifted.first&&!shifted.second,
          "large hardware offset remained decodable or counted in band");
}

}
int main() {
    try {
        auto modes=catalog();
        // Both 22 Dec RS-44 passes, including the low-edge second-pass
        // replies, plus the earlier observed and nominal channels.
        for(double carrier:{435610894.,435611013.,435611251.,435611500.,435612004.,435613000.}) {
            const auto audio=carrier-listening_center_hz(modes[0])+1550;
            check(audio>=400&&audio+85<=2600,"RS-44 listening window lost observed or nominal FT4");
        }
        // JO-97's 22 Dec low-edge calls and the earlier drifting caller
        // cannot share that narrower interval. Keep at least 20 Hz inside
        // the modeled filter at both extremes, counting all four tones.
        for(double carrier:{145856008.,145856019.,145857415.,145858300.}) {
            const auto audio=carrier-listening_center_hz(modes[1])+1550;
            check(audio>=320&&audio+3/.048<=2680,"JO-97 FT4 tones at the filter edge");
        }
        decode(modes[0]); // RS-44 includes occasional FT8.
        decode(modes[2]); // QO-100 digital segment.
        callers(modes);
        gain(modes[0]);
        burst_levels(modes[0]);
        cedar_park_levels(modes[0]);
        cedar_park_levels(modes[1]);
        matched_station(modes);
        uplink_policies(modes);
        decode_policies(modes);
        boundaries(modes[0]);
        sideband(modes[0]);
        curved(modes[0]);
        power(modes[0]);
        conditional(modes);
        beacon_paths(modes);
        direct_beacon(modes);
        fm_receive(modes);
        hardware_drift(modes[0]);
        shared_load(modes[0]);
        concurrent_load(modes[0]);
        std::cout<<"Satellite traffic checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
