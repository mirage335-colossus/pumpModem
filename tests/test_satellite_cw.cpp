#include "../src/gui/satellite_cw.hpp"
#include "../src/satellite/dial_history.hpp"
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/beacon_acquisition.hpp"
#include "datapump/satellite/places.hpp"
#include <array>
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump::satellite;
namespace {
constexpr double tau=2*std::numbers::pi,rate=8000.;
void check(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
struct Dial {double utc,hz;};
constexpr std::array first{
    Dial{1797827064.001339,436931206},Dial{1797827070.270,436930483},
    Dial{1797827085.276,436929500}};
constexpr std::array second{
    Dial{1797832942.999841,436922162},Dial{1797832944.322,436921980},
    Dial{1797832947.336,436921798},Dial{1797832950.352,436921618},
    Dial{1797832953.372,436921440},Dial{1797832956.328,436921264},
    Dial{1797832959.342,436921089},Dial{1797832962.360,436920917},
    Dial{1797832965.314,436920747}};
std::vector<std::int16_t> read_wave(const std::filesystem::path& path,std::size_t count=200000) {
    std::ifstream f(path,std::ios::binary);
    std::array<unsigned char,44> h{};
    check(bool(f.read(reinterpret_cast<char*>(h.data()),h.size())),"short WAV header");
    auto u=[&](int offset,int n){unsigned v=0;for(int i=0;i<n;++i)v|=unsigned(h[offset+i])<<(8*i);return v;};
    check(std::string(reinterpret_cast<char*>(h.data()),4)=="RIFF"&&
          std::string(reinterpret_cast<char*>(h.data()+8),8)=="WAVEfmt "&&
          u(16,4)==16&&u(20,2)==1&&u(22,2)==1&&u(24,4)==8000&&u(34,2)==16&&
          std::string(reinterpret_cast<char*>(h.data()+36),4)=="data"&&u(40,4)==count*2,
          "unexpected WAV format");
    std::vector<std::int16_t> samples(count);
    check(bool(f.read(reinterpret_cast<char*>(samples.data()),samples.size()*2)),"short WAV data");
    return samples;
}
void replay(const std::filesystem::path& file,std::span<const Dial> dials) {
    const auto input=read_wave(file);
    Site site{};bool found=false;
    for(const auto& place:satellite_places)if(place.name=="Cedar Park TX"){site=place.site;found=true;break;}
    check(found,"public site missing");
    Orbit orbit("1 62391U 24247Q   26354.52184953  .00029583  00000-0  33963-3 0  9991",
                "2 62391  44.9688 284.6956 0008027 123.5467 236.6196 15.61534853112285");
    // Exercise the public streaming interface with the recorded dial changes.
    // The orbit supplies only the prediction, and the detector must discover
    // the unknown residual without being told its value or the identifier.
    Detector detector;
    std::vector<Detection> events;
    std::array<float,80> frame{};
    for(std::size_t n=0;n<input.size()+24000;n+=frame.size()) {
        const double utc=dials.front().utc+double(n)/rate;
        double dial=dials.front().hz;
        for(const auto& d:dials)if(utc>=d.utc)dial=d.hz;
        const auto p=orbit.at(utc,site);check(p.has_value(),"orbit");
        const double predicted=436925000.*(1-p->range_rate_km_s/299792.458)-dial;
        for(std::size_t j=0;j<frame.size();++j)
            frame[j]=n+j<input.size()?input[n+j]/32768.f:0;
        auto found=detector.push(frame,8000,utc,0,1550-predicted,0,1550);
        for(auto& event:found)if(event.kind==Detection::cw)events.push_back(std::move(event));
    }
    bool identified=false;
    for(const auto& e:events) {
        std::cout<<"CW "<<e.text<<" at "<<e.audio_hz<<" Hz, "<<e.snr_db<<" dB\n";
        check(e.kind==Detection::cw&&std::isfinite(e.audio_hz),"invalid CW event");
        identified|=e.text.find("OK0LSR")!=std::string::npos;
    }
    check(identified,"recorded identifier not recovered");
    // Reproduce the live virtual dial between updates, splitting a block at
    // the recorded tuning instant. Delaying a step to the next callback
    // changes the demodulated phase and can erase a complete identifier.
    for(const int block:{1600,2000}) {
        Detector live;
        BeaconTrack carrier;
        Recovery sparse;
        std::deque<detail::Dial> history;
        std::vector<float> pcm(input.size()+24000);
        for(std::size_t i=0;i<input.size();++i)pcm[i]=input[i]/32768.f;
        const auto predicted=[&](double t) {
            const auto p=orbit.at(t,site);check(p.has_value(),"missing live CW position");
            return 436925000.*(1-p->range_rate_km_s/299792.458);
        };
        double virtual_hz=dials.front().hz;
        std::size_t index=0;
        bool matched=false;
        for(std::size_t i=0;i<pcm.size();i+=block) {
            const double epoch=dials.front().utc+i/rate;
            const double slope=predicted(epoch+.5)-predicted(epoch-.5);
            for(auto j=i;j<std::min(i+block,pcm.size());) {
                const double t=dials.front().utc+j/rate;
                while(index+1<dials.size()&&dials[index+1].utc<=t)++index;
                auto end=std::min(i+block,pcm.size());
                if(index+1<dials.size())end=std::min(end,j+std::size_t(std::ceil((dials[index+1].utc-t)*rate)));
                const double v=virtual_hz+slope*(t-epoch);
                history.push_back({t,dials[index].hz,v,slope});
                for(const auto& e:live.push(std::span(pcm).subspan(j,end-j),8000,t,0,
                                             dials[index].hz-v,-slope,predicted(t)-v)) {
                    if(e.kind==Detection::cw&&(" "+e.text+" ").find(" OK0LSR ")!=std::string::npos)
                        matched=true;
                    if(e.kind!=Detection::power)continue;
                    const auto event=detail::associate(history,0,e,t+(end-j)/rate,true);
                    if(!event)continue;
                    const double af=event->detection.audio_hz,rf=event->dial_hz+af;
                    const double geometric=predicted(e.utc);
                    if(std::abs(rf-geometric)>500.||
                       carrier.observe(e.utc,rf,geometric,false,af,e.snr_db)!=BeaconTrack::Motion::moving)continue;
                    if(auto onset=carrier.onset())
                        sparse.seed(orbit,site,436925000.,onset->first,onset->second);
                    check(!sparse.prepare(orbit,site,436925000.,e.utc,rf,{},5),"single pass requested orbit fit");
                }
                j=end;
            }
            virtual_hz+=slope*block/rate;
        }
        std::cout<<"CW split at "<<block<<" samples matched "<<matched<<"\n";
        check(matched,"CW ID lost across live dial history");
        std::vector<BeaconSample> samples;
        for(const auto& [t,rf]:sparse.samples())samples.push_back({436925000.,t,rf,1});
        const auto mode=std::ranges::find(catalog(),62391,&Mode::norad);
        check(mode!=catalog().end(),"LASARsat reference missing");
        const bool early=dials.front().utc==first.front().utc;
        const double restart=early?second.front().utc:dials.front().utc+5800.;
        const auto restored=restore_beacon_track(orbit,site,*mode,5,samples,1,{},restart).bias(restart);
        if(early)
            check(restored&&std::abs(*restored-305.)<12.,"first pass lost on restart");
        else
            check(samples.size()==3&&!restored,"insufficient sparse arc restored");
        std::cout<<"CW sparse restart "<<samples.size()<<" samples, "<<restored.value_or(0)<<" Hz\n";
        const auto bias=carrier.bias(dials.front().utc+28.);
        std::cout<<"CW learned center "<<bias.value_or(0)<<" Hz\n";
        check(bias&&std::abs(*bias-305.)<12.,"moving carrier lost across physical audio checks");
    }
}
void isolated_ids(const std::filesystem::path& dir) {
    // The 22 December recordings end in an actual key-up gap, without
    // a following character or any artificial silence appended in replay.
    // The receiver is given the previous pass's tuning cue, not a text hint.
    struct Clip {const char* name;double start,mark_end,peak;};
    constexpr std::array clips{
        Clip{"rs44.wav",1797954903.81,10.27,1352.53},
        Clip{"rs44-second.wav",1797954931.81,9.43,1349.41},
        Clip{"rs44-third.wav",1797954958.81,10.17,1347.54}};
    const Orbit orbit("1 44909U 19096E   26356.02820410  .00000036  00000-0  91409-4 0  9996",
                      "2 44909  82.5202 214.8806 0218396  65.2777 297.0885 12.79750962326377");
    for(double shift:{0.,150.}) {
        BeaconTrack track(44909,435605000.);
        // Synthetic first arc at the observed earlier pass level. The
        // later arc is the retained Cedar Park audio, not a second injection.
        auto prior=track;
        for(int i=0;i<10;++i) {
            const double rf=435605000.-40*i;
            prior.observe(clips.front().start-6600+i,rf-2603.,rf);
        }
        for(const auto& clip:clips) {
            const auto samples=read_wave(dir/clip.name,96000);
            Detector detector;
            std::array<float,1600> block;
            int ids=0;
            for(std::size_t i=0;i<samples.size();i+=block.size()) {
                for(std::size_t j=0;j<block.size();++j)block[j]=samples[i+j]/32768.f;
                const double utc=clip.start+i/rate;
                for(const auto& event:detector.push(block,8000,utc,0,shift,0,1400+shift)) {
                    const auto audio=event.audio_hz-shift;
                    if(event.kind==Detection::cw) {
                        check(event.text=="RS44"&&std::abs(event.utc-clip.start-clip.mark_end)<.1&&
                              std::abs(audio-clip.peak)<3,"wrong isolated CW word, time or frequency");
                        check(utc+block.size()/rate-clip.start>clip.mark_end+.5,
                              "isolated ID published before the word gap");
                        ++ids;
                    }
                    // The approximate tracked USB reference reconstructs a
                    // moving RF path. Only independent power enters the fit.
                    if(event.kind!=Detection::power)continue;
                    const auto p=orbit.at(event.utc,{30.503322,-97.801092,265});
                    check(p.has_value(),"missing beacon replay geometry");
                    const double q=1-p->range_rate_km_s/299792.458;
                    const double rf=435601000.*q+audio;
                    if(beacon_candidate(44909,435605000.,rf,q,false)) {
                        track.observe(event.utc,rf,435605000.*q,false,audio,event.snr_db);
                        prior.observe(event.utc,rf,435605000.*q,false,audio,event.snr_db);
                    }
                }
            }
            check(ids==1,"missing or repeated isolated RS-44 ID");
            const auto bias=track.bias(clip.start+12);
            check(bias&&std::abs(*bias+2650)<6,"RS-44 power track lost its independent receive bias");
            const auto center=relay_receive_bias(prior,44909,435605000.,clip.start+12);
            check(center&&std::abs(*center+2626.5)<5&&!track.stable_bias(clip.start+12),
                  "RS-44 independent-pass cue lost or inferred from one recorded pass");
        }
    }
}
void synthetic() {
    // Deterministic complex noise, a continuous carrier, and a keyed carrier
    // outside the search range must not be interpreted as Morse text.
    for(int kind=0;kind<3;++kind) {
        detail::BeaconCw cw;
        std::vector<Detection> events;
        std::mt19937 random(123);
        std::normal_distribution<float> noise(0,.003f);
        double phase=0;
        for(int n=0;n<8*8000;++n) {
            const double t=double(n)/rate,expected=1300+50*t;
            const double key=kind==0?0:kind==1?1:((n/640)%2?0:1);
            const double residual=kind==2?800:250;
            auto z=std::complex<float>(noise(random),noise(random))+
                std::complex<float>(std::polar(.06*key,phase));
            phase=std::remainder(phase+tau*(expected+residual)/rate,tau);
            cw.push(z,1700000000.+t,expected,events);
        }
        check(events.empty(),"noise or non-Morse carrier produced CW text");
    }
    // A changing predicted carrier plus independent residual tests tracking
    // without supplying the decoder with a known carrier offset.
    detail::BeaconCw cw;
    std::vector<Detection> events;
    std::mt19937 random(321);
    std::normal_distribution<float> noise(0,.002f);
    std::string key;
    for(int repeat=0;repeat<3;++repeat) {
        for(const char* code:{"-",".","...","-"}) {
            for(const char* p=code;*p;++p) {
                key.append(*p=='-'?3:1,'1');key.append(1,'0');
            }
            key.append(2,'0');
        }
        key.append(4,'0');
    }
    constexpr int unit=560;
    double phase=0;
    for(int n=0;n<int(key.size())*unit+8000;++n) {
        const double t=double(n)/rate,expected=1300+50*t;
        const double amplitude=n<int(key.size())*unit&&key[n/unit]=='1'?.06:0;
        const auto z=std::complex<float>(noise(random),noise(random))+
            std::complex<float>(std::polar(amplitude,phase));
        phase=std::remainder(phase+tau*(expected+237+.2*t)/rate,tau);
        cw.push(z,1700000000.+t,expected,events);
    }
    check(events.size()==3,"synthetic drifting Morse word lost or repeated");
    for(std::size_t n=0;n<events.size();++n) {
        // Each word ends after 21 dots, followed by seven dots of space.
        const double end=1700000000.+(21+28*n)*unit/rate;
        check(events[n].text=="TEST"&&std::abs(events[n].utc-end)<.07,
              "synthetic word reused earlier text or a later mark time");
    }

    // A sustained carrier must not keep an unrelated old lock alive when
    // the strongest line moves. Allow the lock timeout, then require a new
    // keyed carrier to be decoded without resetting the receiver.
    cw.reset();events.clear();phase=0;
    constexpr int lead=3*8000, gap=4000, repetitions=8;
    std::string repeated;
    for(int i=0;i<repetitions;++i)repeated+=key;
    const int end=lead+gap+int(repeated.size())*unit+8000;
    for(int n=0;n<end;++n) {
        const double t=double(n)/rate,expected=1300+10*t;
        const int pos=n-lead-gap;
        const bool mark=pos>=0 && pos<int(repeated.size())*unit && repeated[pos/unit]=='1';
        const double amplitude=n<lead?.08:mark?.06:0;
        const double residual=n<lead?250:-200;
        const auto z=std::complex<float>(noise(random),noise(random))+
            std::complex<float>(std::polar(amplitude,phase));
        phase=std::remainder(phase+tau*(expected+residual)/rate,tau);
        cw.push(z,1700000000.+t,expected,events);
    }
    bool decoded=false;
    for(const auto& event:events)decoded|=event.text.find("TEST")!=std::string::npos;
    check(decoded,"stale carrier lock prevented reacquisition");
}
}
int main(int argc,char** argv) try {
    const auto dir=argc>1?std::filesystem::path(argv[1]):
        std::filesystem::path(__FILE__).parent_path().parent_path()/"_ref/satellite/Astra-6.3/measurements";
    replay(dir/"261221_042424.wav",first);
    replay(dir/"261221_060243.wav",second);
    isolated_ids(dir/"dec22-second-pass/beacons");
    synthetic();
    std::cout<<"CW field replays passed\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
