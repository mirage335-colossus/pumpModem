#include "datapump/legacy/browser.hpp"
#include "datapump/legacy/modem.hpp"
#include "datapump/resampler.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/virtual_radio/replay.hpp"
#include "datapump/virtual_radio/scene.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <iostream>
#include <map>
#include <numbers>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace datapump::virtual_radio;
namespace legacy=datapump::legacy;
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}

// Station pair 0/1 is at the -5 dB point in the illustrative cycle.
constexpr double start=1320.;
struct Pair {
    Scene scene{RelayTranslation{44909}};
    std::array<Input,2> stations{};
    std::array<Output,2> out{};
    Pair(Practice waveform) {
        stations[0].transmitting=1;
        stations[1].listening=1;
        stations[1].id=1;
        stations[0].radio.tx_hz=stations[1].radio.rx_hz=14070000.;
        stations[0].radio.practice=stations[1].radio.practice=waveform;
    }
    const Samples& receive(double utc) {
        scene.mix(stations,out,utc);
        return out[1].samples;
    }
};

void live_levels() {
    Pair pair(Practice::ft8);
    auto& tx=pair.stations[0];
    auto& rx=pair.stations[1].radio;
    // Project a full second of the settled carrier. The much wider
    // Gaussian background would dominate total output RMS.
    const auto snr=[&](double utc,double drive) {
        for(std::size_t i=0;i<block_size;++i)
            tx.samples[i]=float(.8*drive*std::cos(2*std::numbers::pi*1500*i/sample_rate));
        std::complex<double> tone{};
        for(int block=-1;block<50;++block) {
            const auto& samples=pair.receive(utc+block*.02);
            if(block<0)continue;
            for(std::size_t i=0;i<block_size;++i)
                tone+=double(samples[i])*std::polar(1.,-2*std::numbers::pi*1500*i/sample_rate);
        }
        const auto rms=std::numbers::sqrt2*std::abs(tone)/sample_rate;
        return 20.*std::log10(rms/(reference_noise_rms*std::sqrt(2500./24000.)));
    };
    const auto ordinary=snr(start,1.);
    rx.practice=Practice::morse; // changing the receiving decoder cannot brighten an FT8 caller
    const auto reduced=snr(start+2.,.5);
    tx.radio.power_w=40.;
    const auto louder=snr(start+4.,1.);
    tx.radio.power_w=10.;
    const auto strong=snr(start+8*120.,1.);
    std::cout<<"Live FT8 S/N in 2500 Hz, nominal "<<ordinary<<", half drive "<<reduced
             <<", 40 W "<<louder<<", strong interval "<<strong<<'\n';
    check(std::abs(ordinary+5.)<1.5&&std::abs(reduced+11.)<2.&&
          std::abs(louder-1.)<1.&&std::abs(strong-20.)<.6,
          "live level failed to preserve drive, power or path variation");
    std::swap(tx.id,pair.stations[1].id);
    // Halfway from +20 to -6 dB. The station IDs are reversed and the
    // receiver has missed the intervening blocks.
    check(std::abs(snr(start+8*120.+104.5,1.)-7.)<1.,
          "slow change did not follow the station pair and UTC");
    // Same received carrier, new modem. No strength table on Matrix,
    // no surviving Matrix trim on returning to Legacy.
    rx.practice=Practice::off;
    rx.link_budget(52.,12.);
    const auto budget=snr(start+9*120.,1.);
    check(std::abs(budget-(42.-10.*std::log10(2500.)))<1.,
          "Matrix did not use the admitted receiver budget");
    rx.practice=Practice::ft8;
    check(std::abs(snr(start+9*120.+2.,1.)+6.)<1.5,"old sensitivity trim leaked into Legacy");
    // Unkey and drain the full-drive analytic filter before a separate
    // weak transmission. Gain is intentionally held within a burst.
    tx.transmitting=0;
    pair.receive(start+9*120.+3.);
    tx.transmitting=1;
    rx.practice=Practice::off;
    const auto weak=snr(start+9*120.+4.,.00015);
    std::cout<<"Matrix S/N in 2500 Hz, calibrated "<<budget<<", below target "<<weak<<'\n';
    check(std::abs(weak+4.67)<1.5,"Matrix changed a signal already below its target");
    rx.practice=static_cast<Practice>(999);
    bool rejected=false;
    try {pair.receive(start+9*120.+6.);} catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"invalid practice waveform was accepted");
    rx.practice=Practice::off;
    rx.cn0_valid=2;
    rejected=false;
    try {pair.receive(start+9*120.+6.);} catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"invalid receiver budget flag was accepted");
}

std::vector<float> convert(std::span<const float> input,unsigned from,unsigned to) {
    datapump::audio::Resampler converter(from,to);
    std::vector<float> result((input.size()*to+from-1)/from);
    const auto n=converter.process(input,result,true);
    check(n.consumed==input.size()&&n.produced==result.size(),"incomplete practice conversion");
    return result;
}

// Exercise discovery on the same streamed PCM as the waterfall. Never
// hand it a tuned frequency, candidate or end-of-transmission hint.
bool waterfall(double dial,int index,bool recorded,bool noisy=false) {
    const std::string message="CQ de N0CALL test 123";
    const legacy::Config config{legacy::Mode::bpsk31,1500.};
    legacy::Transmitter sender(config,message);
    std::vector<float> baseband(legacy::transmit_samples(config,message));
    check(sender.read(baseband)==baseband.size(),"incomplete waterfall waveform");
    auto pcm=convert(baseband,legacy::sample_rate,sample_rate);
    pcm.resize((pcm.size()+block_size-1)/block_size*block_size);
    Pair pair(Practice::psk31);
    auto& tx=pair.stations[0];
    auto& rx=pair.stations[1];
    rx.radio.rx_hz=dial;
    tx.radio.tx_hz=dial+7.25;
    if(noisy)rx.radio.noise_db=30;
    // Start in the steady part of each 30-second interval at stations
    // 0 and 1. Keep genuine background before and after the keyed samples.
    const auto utc=1.8e9+1290.+30.*index;
    std::vector<float> samples;
    for(int i=-100;i<int(pcm.size()/block_size)+100;++i) {
        tx.transmitting=i>=0&&i<int(pcm.size()/block_size);
        if(tx.transmitting)std::copy_n(pcm.data()+i*block_size,block_size,tx.samples.begin());
        else tx.samples.fill(0);
        const auto& audio=pair.receive(utc+.02*i);
        check(pair.out[1].source==(recorded?Source::recording:Source::quiet),
              "waterfall fixture did not receive its intended background");
        samples.insert(samples.end(),audio.begin(),audio.end());
    }
    const auto capture=convert(samples,sample_rate,legacy::sample_rate);
    std::map<double,std::string> tracks;
    legacy::SignalBrowser browser(1,{},[&](legacy::Config c,std::string_view text,std::uint64_t) {
        if(c.mode==config.mode&&std::abs(c.carrier_hz-1507.25)<10.)tracks[c.carrier_hz]+=text;
    });
    for(std::size_t offset=0;offset<capture.size();offset+=160)
        browser.push(std::span(capture).subspan(offset,160));
    const bool copied=std::ranges::any_of(tracks,[&](const auto& track) {
        return track.second.find(message)!=std::string::npos;
    });
    std::cout<<"PSK31 waterfall "<<int(dial)<<" Hz index "<<index<<" noise "<<rx.radio.noise_db
             <<" tracks "<<tracks.size()<<" exact "<<copied<<std::endl;
    return copied;
}

void survey(bool recorded) {
    for(const auto dial:{double(default_dial_hz),7070000.,10142000.}) {
        int count=0;
        for(int i=0;i<16;++i)
            count+=waterfall(dial,i,recorded&&dial!=default_dial_hz);
        std::cout<<"Waterfall copies "<<int(dial)<<" Hz "<<count<<"/16\n";
    }
}

void track_rs44(Pair& pair,double utc) {
    static const datapump::satellite::Orbit orbit(datapump::satellite::builtin_elements().at(44909));
    auto& tx=pair.stations[0].radio;
    auto& rx=pair.stations[1].radio;
    tx=Radio{.latitude=30.5052,.longitude=-97.8203,.antenna_gain_dbi=12.,
             .site_valid=1,.norad=44909,.tx_mode=Mode::lsb,.practice=Practice::ft4};
    rx=Radio{.latitude=32.74884,.longitude=-105.9776,.antenna_gain_dbi=12.,
             .site_valid=1,.norad=44909,.noise_db=rx.noise_db,.practice=Practice::ft4};
    // Only the public orbit is available to these stations. The simulated
    // transponder's translation and propagation errors stay in the audio.
    const auto up=orbit.at(utc,{tx.latitude,tx.longitude,0});
    const auto down=orbit.at(utc,{rx.latitude,rx.longitude,0});
    check(up&&down,"missing tracking orbit");
    tx.tx_hz=std::round(145965000.*(1.+up->range_rate_km_s/299792.458));
    rx.rx_hz=std::round(435640000.*(1.-down->range_rate_km_s/299792.458));
}

void exchange(legacy::Mode mode,Practice waveform,bool noisy=false) {
    const bool satellite=mode==legacy::Mode::ft4;
    const legacy::Config config{mode,mode==legacy::Mode::morse?700.:1500.};
    const std::string message=satellite?"CQ K1ABC FN42":"CQ TEST";
    legacy::Transmitter sender(config,message);
    std::vector<float> baseband(legacy::transmit_samples(config,message));
    check(sender.read(baseband)==baseband.size(),"incomplete native Legacy waveform");
    auto pcm=convert(baseband,legacy::sample_rate,sample_rate);
    const auto epoch=satellite?std::chrono::duration<double>(
        std::chrono::sys_days(std::chrono::year{2026}/12/26).time_since_epoch()).count()+13*3600+40*60:start;
    const std::size_t pre=satellite?22:25;
    if(satellite)pcm.insert(pcm.begin(),sample_rate*12/1000,0.f); // FT4 starts 452 ms into the slot
    const auto blocks=(pcm.size()+block_size-1)/block_size;
    pcm.resize(blocks*block_size);
    Pair pair(waveform);
    if(noisy)pair.stations[1].radio.noise_db=30;
    std::vector<float> received;
    // Include actual quiet on either side. Do not inject characters or
    // force a final symbol into the receiver on exhaustion of test audio.
    for(std::size_t i=0;i<blocks+pre+(satellite?150:50);++i) {
        const double utc=epoch+i*.02;
        if(satellite&&i%5==0)track_rs44(pair,utc);
        auto& tx=pair.stations[0];
        tx.transmitting=i>=pre&&i<pre+blocks;
        if(tx.transmitting)std::copy_n(pcm.data()+(i-pre)*block_size,block_size,tx.samples.begin());
        else tx.samples.fill(0);
        const auto& audio=pair.receive(utc);
        received.insert(received.end(),audio.begin(),audio.end());
    }
    std::string text;
    legacy::Receiver receiver(config,[&](auto chunk){text+=chunk;});
    const auto capture=convert(received,sample_rate,legacy::sample_rate);
    for(std::size_t offset=0;offset<capture.size();offset+=160)
        receiver.push(std::span(capture).subspan(offset,160));
    const bool heard=text.find(message)!=text.npos;
    std::cout<<legacy::mode_name(mode)<<" Noise "<<(noisy?30:-60)<<" exact phrase "<<heard<<'\n';
    check(heard!=noisy,"unexpected native practice reception");
}
}
int main(int argc,char** argv) {
    try {
        if(argc==2) {
            const std::string_view arg=argv[1];
            check(arg=="--sweep"||arg=="--sweep-archive","invalid practice survey");
            survey(arg=="--sweep-archive");
            return 0;
        }
        check(argc==1,"invalid practice arguments");
        check(waterfall(default_dial_hz,1,false),"ordinary PSK31 missing from the waterfall");
        check(!waterfall(default_dial_hz,12,false),"deep PSK31 fade unexpectedly copied");
        check(!waterfall(default_dial_hz,1,false,true),"overwhelmed PSK31 copied on the waterfall");
        live_levels();
        exchange(legacy::Mode::bpsk31,Practice::psk31);
        exchange(legacy::Mode::bpsk31,Practice::psk31,true);
        exchange(legacy::Mode::olivia8_250,Practice::mfsk_narrow);
        exchange(legacy::Mode::morse,Practice::morse);
        exchange(legacy::Mode::ft4,Practice::ft4);
        exchange(legacy::Mode::ft4,Practice::ft4,true);
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
