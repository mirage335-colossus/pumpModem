#include "datapump/satellite/detector.hpp"
#include "datapump/satellite/traffic.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/modem.hpp"
#include <ft8/decode.h>
#include <ft8/encode.h>
#include <ft8/message.h>
#include <algorithm>
#include <cmath>
#include <complex>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <vector>

using namespace datapump;
namespace {
void check(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}

void sync_tile_boundary() {
    // Only the first FT8 sync symbol is visible. Offset 640 occupies the
    // last legal eight-tone window, in a separate one-bin search tile.
    std::uint8_t mag[648]{};
    ftx_waterfall_t wf{1,1,648,1,1,mag,648,FTX_PROTOCOL_FT8};
    ftx_candidate_t peaks[2]{};
    mag[3]=200;mag[643]=255;
    check(ftx_find_candidates_range(&wf,2,peaks,200,0,1)==2&&
          peaks[0].freq_offset==640&&peaks[0].score==255&&
          peaks[1].freq_offset==0&&peaks[1].score==200,"partial sync group or last tile dropped");
    mag[643]=200;
    check(ftx_find_candidates_range(&wf,1,peaks,200,0,1)==1&&peaks[0].freq_offset==0,
          "sync search tie order changed between tiles");
}

// Independent continuous-phase FSK stimulus, with a known linear Doppler
// ramp. The encoder supplies the actual CRC and FEC symbols. Rectangular
// symbol frequency pulses make this a DSP test, not a channel qualification.
std::vector<float> signal(bool ft4,int fs,double slope,const char* message="CQ K1ABC FN42",bool free_text=false) {
    ftx_message_t msg{};
    check((free_text?ftx_message_encode_free(&msg,message):ftx_message_encode(&msg,nullptr,message))==FTX_MESSAGE_RC_OK,"encode");
    std::vector<std::uint8_t> tones(ft4?105:79);
    if(ft4)ft4_encode(msg.payload,tones.data());else ft8_encode(msg.payload,tones.data());
    const int period=ft4?fs*48/1000:fs*160/1000;
    const int start=fs, duration=period*static_cast<int>(tones.size());
    std::vector<float> pcm(static_cast<std::size_t>(start+duration+3*fs));
    std::mt19937 rng(183);std::normal_distribution<float> noise(0,.015f);
    for(auto& v:pcm)v=noise(rng);
    double phase=.4;
    for(int n=0;n<duration;++n) {
        const double t=double(start+n)/fs;
        const double f=1200+slope*t+tones[static_cast<std::size_t>(n/period)]*(ft4?20.8333333333:6.25);
        pcm[static_cast<std::size_t>(start+n)]+=.5f*static_cast<float>(std::sin(phase));
        phase=std::remainder(phase+2*std::numbers::pi*f/fs,2*std::numbers::pi);
    }
    return pcm;
}
void decode(bool ft4,int fs,double slope,const char* message="CQ K1ABC FN42",bool free_text=false,bool expect_grid=true) {
    const auto pcm=signal(ft4,fs,slope,message,free_text);
    satellite::Detector detector;
    std::vector<satellite::Detection> events;
    constexpr double epoch=1800000000.;
    for(std::size_t i=0;i<pcm.size();) {
        auto count=std::min<std::size_t>(997,pcm.size()-i);
        auto next=detector.push(std::span<const float>(pcm).subspan(i,count),fs,epoch+double(i)/fs,slope);
        events.insert(events.end(),next.begin(),next.end());i+=count;
    }
    const auto kind=ft4?satellite::Detection::ft4:satellite::Detection::ft8;
    auto it=std::find_if(events.begin(),events.end(),[&](auto e){return e.kind==kind;});
    check(it!=events.end(),"FT decode missing");
    check(it->text==message,"decoded FT text missing or changed");
    double midpoint=1+(ft4?5.04:12.64)/2;
    check(std::abs(it->utc-(epoch+midpoint))<.35,"FT timestamp is not waveform midpoint");
    check(std::abs(it->audio_hz-(1200+slope*midpoint))<15,"FT audio frequency not restored");
    check(std::isnan(it->snr_db),"FT level overwrote the peak-bin power field");
    check(it->qth.has_value()==expect_grid,"incorrect FT grid presence");
    if(!expect_grid)check(!it->track,"unverified sender produced a carrier track");
    if(expect_grid)check(std::abs(it->qth->latitude_deg-42.5)<1e-9 &&
                         std::abs(it->qth->longitude_deg+71)<1e-9,"incorrect FT grid center");
}
enum class LevelCheck { calibrated, absent, optional };
struct DriftCase {
    double curvature=0,jump=0;
    bool expect_track=true;
    double predicted_drift=0;
    unsigned seed=0;
    LevelCheck level=LevelCheck::calibrated;
    bool interference=false;
    double virtual_shift=0;
    bool delayed_shift=false;
};
// Shaped transmitter with independently controlled physical drift, noise,
// search prediction and receiver-side frequency translation.
void residual_drift(bool ft4,double drift,double snr_db,double carrier,DriftCase test={}) {
    const auto& [curvature,jump,expect_track,predicted_drift,seed,level_expected,
                 interference,virtual_shift,delayed_shift]=test;
    constexpr int fs=8000;
    constexpr double epoch=1800000000.,sigma=.06,tau=2*std::numbers::pi;
    const auto tx=legacy::ftx_baseband(ft4?legacy::Mode::ft4:legacy::Mode::ft8,"CQ K1ABC FN42");
    const std::size_t start=ft4?3616:4000;
    const double half=tx.size()/(2.*fs),midpoint=epoch+double(start)/fs+half;
    std::vector<float> pcm((ft4?8:17)*fs);
    // Use the same noise samples across standard-library implementations.
    std::mt19937 rng((ft4?4127:8321)+seed);
    auto uniform=[&]{return (rng()+.5)/(rng.max()+1.);};
    for(std::size_t i=0;i<pcm.size();i+=2) {
        const double radius=sigma*std::sqrt(-2*std::log(uniform()));
        const auto pair=std::polar(radius,tau*uniform());
        pcm[i]=static_cast<float>(pair.real());pcm[i+1]=static_cast<float>(pair.imag());
    }
    auto check_audio=[&](bool expect) {
        satellite::Detector detector;
        int count=0;
        for(std::size_t i=0;i<pcm.size();i+=1000)
            for(const auto& event:detector.push(std::span<const float>(pcm).subspan(i,1000),fs,epoch+double(i)/fs,
                    predicted_drift,delayed_shift&&i<2000?0.:virtual_shift)) {
                if(event.kind==satellite::Detection::power)continue;
                check(expect,"noise produced a decoded message");
                check(event.kind==(ft4?satellite::Detection::ft4:satellite::Detection::ft8),"residual drift mode");
                check(event.qth&&event.qth->latitude_deg==42.5&&event.qth->longitude_deg==-71.,"residual drift grid");
                check(std::abs(event.utc-midpoint)<.2&&std::abs(event.audio_hz-carrier-virtual_shift)<5,"residual drift midpoint");
                check(event.track.has_value()==expect_track,"incorrect carrier track qualification");
                if(event.track) {
                    check(std::abs(event.track->drift_hz_s-drift)<(ft4?.15:.08),"measured carrier drift incorrect");
                    check(event.track->uncertainty_hz_s>0&&event.track->uncertainty_hz_s<.2&&
                          event.track->duration_s>(ft4?4:11)&&event.track->caller!=0,
                          "carrier track metadata incomplete");
                }
                if(level_expected!=LevelCheck::optional)
                    check(event.level.has_value()==(level_expected==LevelCheck::calibrated),"incorrect FT SNR availability");
                if(event.level&&level_expected==LevelCheck::calibrated) {
                    const auto& level=*event.level;
                    check(std::abs(level.snr_2500_db-snr_db)<1.2&&
                          level.lower_db<=snr_db&&level.upper_db>=snr_db,
                          "FT SNR estimate or diagnostic envelope missed injected power");
                    check(level.noise_spread_db<1&&level.noise_bandwidth_hz>500&&
                          level.duration_s>(ft4?4:11),"FT SNR omitted noise support");
                }
                ++count;
            }
        if(expect)check(count==1,ft4?"weak FT4 missing or duplicated":"drifting FT8 missing or duplicated");
    };
    if(!ft4&&drift>0)check_audio(false);
    std::vector<double> signal(tx.size());
    double energy=0;
    for(std::size_t i=0;i<tx.size();++i) {
        const double t=double(i)/fs;
        const double centered=t-half;
        const auto phase=.31+tau*(carrier*t+.5*drift*centered*centered+
            curvature*centered*centered*centered/6+jump*std::max(0.,centered));
        signal[i]=std::real(std::complex<double>(tx[i])*std::polar(1.,phase));
        energy+=signal[i]*signal[i];
    }
    // Reference the actual real waveform to noise in 2,500 Hz.
    const double scale=sigma*std::sqrt((2500./(fs/2))*std::pow(10.,snr_db/10)*tx.size()/energy);
    for(std::size_t i=0;i<tx.size();++i)pcm[start+i]+=static_cast<float>(scale*signal[i]);
    if(interference)for(std::size_t i=0;i<pcm.size();++i)
        pcm[i]+=.3f*static_cast<float>(std::sin(tau*(carrier+260)*i/fs));
    check_audio(true);
}
void virtual_dial() {
    const auto pcm=signal(true,48000,2);
    satellite::Detector detector;
    constexpr double epoch=1800000000.;
    std::vector<satellite::Detection> events;
    for(std::size_t i=0;i<pcm.size();) {
        auto count=std::min<std::size_t>(733,pcm.size()-i);
        double elapsed=double(i)/48000;
        auto next=detector.push(std::span<const float>(pcm).subspan(i,count),48000,epoch+elapsed,
                                12,150+10*elapsed,10);
        events.insert(events.end(),next.begin(),next.end());i+=count;
    }
    auto it=std::find_if(events.begin(),events.end(),[](auto e){return e.kind==satellite::Detection::ft4;});
    check(it!=events.end(),"affine virtual dial FT4 decode missing");
    check(std::abs(it->audio_hz-(1350+12*(1+5.04/2)))<15,"virtual audio frequency incorrect");
    check(it->track&&std::abs(it->track->drift_hz_s-12)<.25,
          "bank or affine virtual correction missing from measured drift");
}
void power_and_reset() {
    satellite::Detector detector;
    constexpr int fs=48000;constexpr double epoch=1800000000.;
    std::vector<float> pcm(fs);
    std::mt19937 rng(15);std::normal_distribution<float> noise(0,.03f);
    for(int n=0;n<fs;++n)pcm[n]=noise(rng)+.2f*static_cast<float>(std::sin(2*std::numbers::pi*1000*n/fs));
    auto out=detector.push(pcm,fs,epoch,0);
    auto it=std::find_if(out.begin(),out.end(),[](auto e){return e.kind==satellite::Detection::power&&std::abs(e.audio_hz-1000)<10;});
    check(it!=out.end(),"persistent spectral peak missing");
    check(it->snr_db>10&&it->utc>epoch&&it->utc<epoch+1&&!it->qth,"power evidence metadata");
    std::fill(pcm.begin(),pcm.end(),0);
    out=detector.push(pcm,fs,epoch+5,0);
    check(out.empty(),"silence after discontinuity produced evidence");
    check(detector.push(pcm,1000,epoch+6,0).empty(),"invalid sample rate accepted");
}
std::vector<float> center_probe_signal(satellite::CenterProbe probe,double center,
                                       int seconds,bool stable_tone=false,double deviation=250,
                                       double drift=0) {
    constexpr int fs=8000;
    std::vector<float> pcm(static_cast<std::size_t>(fs*seconds));
    std::uint32_t state=0x92341;
    for(int n=0;n<static_cast<int>(pcm.size());++n) {
        const double t=double(n)/fs;
        double phase=2*std::numbers::pi*(center+.5*drift*t)*t;
        if(probe==satellite::CenterProbe::fm&&!stable_tone)
            phase+=deviation/120.*std::sin(2*std::numbers::pi*120*t);
        if(probe==satellite::CenterProbe::bpsk&&!stable_tone) {
            if(n%6==0)state=((state<<1)|(((state>>22)^(state>>17))&1u))&0x7fffff;
            if(state&1)phase+=std::numbers::pi;
        }
        pcm[static_cast<std::size_t>(n)]=.4f*static_cast<float>(std::cos(phase));
    }
    return pcm;
}
std::vector<float> pulse_shaped_bpsk(double center,int seconds,double drift=0) {
    // 1200 baud, alpha=.35, eight samples/symbol root-raised-cosine source.
    // The detector resamples this ordinary USB audio to its 8 kHz analysis
    // rate; keeping the generated signal band-limited avoids relying on
    // rectangular-symbol transients to identify phase reversals.
    constexpr int fs=9600,sps=8,span=8;
    constexpr double alpha=.35;
    constexpr int half=span*sps/2;
    std::array<double,span*sps+1> taps{};
    for(int i=0;i<static_cast<int>(taps.size());++i) {
        const double t=double(i-half)/sps;
        if(std::abs(t)<1e-12) taps[static_cast<std::size_t>(i)]=1+alpha*(4/std::numbers::pi-1);
        else if(std::abs(std::abs(4*alpha*t)-1)<1e-10)
            taps[static_cast<std::size_t>(i)]=alpha/std::sqrt(2.)*((1+2/std::numbers::pi)*
                std::sin(std::numbers::pi/(4*alpha))+(1-2/std::numbers::pi)*
                std::cos(std::numbers::pi/(4*alpha)));
        else taps[static_cast<std::size_t>(i)]=(std::sin(std::numbers::pi*t*(1-alpha))+
            4*alpha*t*std::cos(std::numbers::pi*t*(1+alpha)))/
            (std::numbers::pi*t*(1-std::pow(4*alpha*t,2)));
    }
    const int count=fs*seconds;
    const int symbols=count/sps+span+2;
    std::vector<int> data(static_cast<std::size_t>(symbols));
    std::mt19937 rng(0x7319);
    for(auto& bit:data) bit=(rng()&1)?1:-1;
    std::vector<float> pcm(static_cast<std::size_t>(count));
    for(int n=0;n<count;++n) {
        double shaped=0;
        const int first=std::max(0,(n-half)/sps-1);
        const int last=std::min(symbols-1,(n+half)/sps+1);
        for(int k=first;k<=last;++k) {
            const int ti=n-k*sps+half;
            if(ti>=0&&ti<static_cast<int>(taps.size())) shaped+=data[static_cast<std::size_t>(k)]*taps[static_cast<std::size_t>(ti)];
        }
        const double t=double(n)/fs;
        pcm[static_cast<std::size_t>(n)]=.30f*static_cast<float>(shaped*std::cos(2*std::numbers::pi*(center+.5*drift*t)*t));
    }
    return pcm;
}
void center_probes() {
    using satellite::CenterProbe;
    constexpr int fs=8000;
    constexpr double epoch=1800000000.;
    const auto run=[&](CenterProbe mode,std::vector<float> pcm,double offset,int input_rate=0) {
        if(input_rate<=0)input_rate=fs;
        satellite::Detector detector;
        std::vector<satellite::Detection> events;
        for(std::size_t i=0;i<pcm.size();) {
            const auto count=std::min<std::size_t>(731,pcm.size()-i);
            auto block=detector.push(std::span<const float>(pcm).subspan(i,count),input_rate,
                epoch+double(i)/input_rate,0,offset,0,0,mode);
            events.insert(events.end(),block.begin(),block.end());
            i+=count;
        }
        return events;
    };
    for(const double center:{1000.,1550.,2100.}) {
        auto bpsk=run(CenterProbe::bpsk,pulse_shaped_bpsk(center,2),0,9600);
        auto hit=std::find_if(bpsk.begin(),bpsk.end(),[](const auto& d){return d.center_probe==CenterProbe::bpsk;});
        check(hit!=bpsk.end()&&std::abs(hit->audio_hz-center)<10&&hit->utc>epoch&&hit->utc<epoch+2,
              "pulse-shaped BPSK center or corrected dial was not measured at survey offset");
    }
    auto corrected=run(CenterProbe::bpsk,pulse_shaped_bpsk(1470,2),80,9600);
    auto corrected_hit=std::find_if(corrected.begin(),corrected.end(),[](const auto& d){return d.center_probe==CenterProbe::bpsk;});
    check(corrected_hit!=corrected.end()&&std::abs(corrected_hit->audio_hz-1550)<10,
          "pulse-shaped BPSK corrected dial offset was not applied");
    auto unrelated=run(CenterProbe::bpsk,center_probe_signal(CenterProbe::bpsk,1500,2,true),0);
    check(std::none_of(unrelated.begin(),unrelated.end(),[](const auto& d){return d.center_probe!=CenterProbe::off;}),
          "unrelated stable tone qualified as BPSK");
    std::vector<float> noise(fs*2);
    std::mt19937 noise_rng(0x2012);
    std::normal_distribution<float> noise_sample(0,.15f);
    for(auto& sample:noise)sample=noise_sample(noise_rng);
    auto noise_only=run(CenterProbe::bpsk,noise,0);
    check(std::none_of(noise_only.begin(),noise_only.end(),[](const auto& d){return d.center_probe!=CenterProbe::off;}),
          "noise-only audio qualified as BPSK");
    auto fm_noise=run(CenterProbe::fm,noise,0);
    check(std::none_of(fm_noise.begin(),fm_noise.end(),[](const auto& d){return d.center_probe!=CenterProbe::off;}),
          "noise-only audio qualified as FM");
    for(std::size_t i=0;i<noise.size();++i)
        noise[i]+=.6f*static_cast<float>(std::cos(2*std::numbers::pi*1698.375*i/fs));
    for(auto probe:{CenterProbe::bpsk,CenterProbe::fm}) {
        const auto spur=run(probe,noise,0);
        check(std::none_of(spur.begin(),spur.end(),[](const auto& d){return d.center_probe!=CenterProbe::off;}),
              "stationary spur plus noise qualified as a modulated source");
    }
    auto fm=run(CenterProbe::fm,center_probe_signal(CenterProbe::fm,1410,2,false,250),90);
    auto hit=std::find_if(fm.begin(),fm.end(),[](const auto& d){return d.center_probe==CenterProbe::fm;});
    check(hit!=fm.end()&&std::abs(hit->audio_hz-1500)<8,"narrow FM center or correction was not measured");
    for(double deviation:{50.,100.,650.}) {
        const auto narrow=run(CenterProbe::fm,center_probe_signal(CenterProbe::fm,1410,2,false,deviation),0);
        check(std::any_of(narrow.begin(),narrow.end(),[](const auto& d){
            return d.center_probe==CenterProbe::fm&&std::abs(d.audio_hz-1410)<8;
        }),"clean FM modulation lost its carrier center");
    }
    auto plain=run(CenterProbe::fm,center_probe_signal(CenterProbe::fm,1500,2,true),0);
    check(std::none_of(plain.begin(),plain.end(),[](const auto& d){return d.center_probe!=CenterProbe::off;}),
          "unmodulated tone qualified as monitored FM");
    const auto fast=run(CenterProbe::fm,center_probe_signal(CenterProbe::fm,1700,2,false,250,-180.),0);
    check(std::ranges::any_of(fast,[](const auto& d) {
        return d.center_probe==CenterProbe::fm&&std::abs(d.audio_hz-1610.)<4.;
    }),"fast falling FM did not produce the correct center");
    auto chirp=run(CenterProbe::fm,center_probe_signal(CenterProbe::fm,1700,2,true,250,-180.),0);
    check(std::ranges::none_of(chirp,[](const auto& d){return d.center_probe!=CenterProbe::off;}),
          "rapid Doppler alone qualified as modulated FM");
    auto jump=center_probe_signal(CenterProbe::fm,1600,1);
    const auto other=center_probe_signal(CenterProbe::fm,1520,1);
    std::copy(other.begin()+fs/2,other.end(),jump.begin()+fs/2);
    jump.resize(fs+400);
    const auto changed=run(CenterProbe::fm,std::move(jump),0);
    check(std::ranges::none_of(changed,[](const auto& d){return d.center_probe!=CenterProbe::off;}),
          "a sudden channel change qualified as rapid Doppler");
    auto switched=run(CenterProbe::bpsk,center_probe_signal(CenterProbe::bpsk,500,1),0);
    check(std::none_of(switched.begin(),switched.end(),[](const auto& d){return d.center_probe!=CenterProbe::off;}),
          "out-of-band probe produced a center");

    // One 24 s visit, falling RF and a four-second, 20 dB power fade
    // with one-second ramps. Pre-fade SNR is 22 dB over the full sampled
    // audio bandwidth. The FM source is a narrow, tone-modulated proxy.
    // These exercise center acquisition, not telemetry decoding or identity.
    for(auto probe:{CenterProbe::bpsk,CenterProbe::fm}) {
        constexpr int seconds=24;
        constexpr double snr_db=22.;
        const bool bpsk=probe==CenterProbe::bpsk;
        const int rate=bpsk?9600:fs;
        const double drift=bpsk?-8.:-21.,initial=1550.-drift*seconds/2;
        auto pcm=bpsk?pulse_shaped_bpsk(initial,seconds,drift):
                      center_probe_signal(probe,initial,seconds,false,250,drift);
        double energy=0;
        for(float x:pcm)energy+=x*x;
        const double sigma=std::sqrt(energy/pcm.size())*std::pow(10.,-snr_db/20.);
        std::mt19937 rng(0x942a);
        auto uniform=[&]{return (rng()+.5)/(rng.max()+1.);};
        for(std::size_t i=0;i<pcm.size();++i) {
            const double t=double(i)/rate;
            const double gain=.1+.9*std::clamp(std::abs(t-12.)-2.,0.,1.);
            const double radius=sigma*std::sqrt(-2.*std::log(uniform()));
            pcm[i]=static_cast<float>(gain*pcm[i]+radius*std::cos(2*std::numbers::pi*uniform()));
        }
        const auto events=run(probe,std::move(pcm),0,rate);
        unsigned before=0,after=0;
        for(const auto& d:events)if(d.center_probe==probe) {
            const double t=d.utc-epoch;
            if(t>8.5&&t<15.5)continue; // no accuracy claim inside the fade
            check(d.kind==satellite::Detection::power&&t>0&&t<seconds&&
                  std::abs(d.audio_hz-(initial+drift*t))<10.,
                  "noisy Doppler center outside reference tolerance");
            if(t<=8.5)++before;else ++after;
        }
        check(before>=4&&after>=4,"typed Doppler probes did not track both sides of a fade");
    }

    // Repeat the same visit with a stronger, unrelated fixed CW line and a
    // 14 dB desired-signal SNR. The line stays fixed while the spacecraft
    // carrier moves in either direction, and the desired carrier still
    // receives the 20 dB fade. Include a fractional-bin line and the
    // original .40-amplitude interference case alongside the stronger one.
    // Require useful center reports on both sides, reject reports pulled to
    // the interferer, and keep every reported center tied to the Doppler path.
    for(auto probe:{CenterProbe::bpsk,CenterProbe::fm})for(bool reversed:{false,true})
    for(double cw_amplitude:{.40,.60}) {
        constexpr int seconds=24;
        constexpr double snr_db=14.;
        const bool bpsk=probe==CenterProbe::bpsk;
        const int rate=bpsk?9600:fs;
        const double drift=(bpsk?-8.:-21.)*(reversed?-1.:1.),initial=1550.-drift*seconds/2;
        const double cw_hz=reversed?1423.375:1700.;
        auto pcm=bpsk?pulse_shaped_bpsk(initial,seconds,drift):
                      center_probe_signal(probe,initial,seconds,false,250,drift);
        double energy=0;
        for(float x:pcm)energy+=x*x;
        const double sigma=std::sqrt(energy/pcm.size())*std::pow(10.,-snr_db/20.);
        std::mt19937 rng(0x5c31);
        auto uniform=[&]{return (rng()+.5)/(rng.max()+1.);};
        for(std::size_t i=0;i<pcm.size();++i) {
            const double t=double(i)/rate;
            const double gain=.1+.9*std::clamp(std::abs(t-12.)-2.,0.,1.);
            const double radius=sigma*std::sqrt(-2.*std::log(uniform()));
            const double noise=radius*std::cos(2*std::numbers::pi*uniform());
            const double cw=cw_amplitude*std::cos(2*std::numbers::pi*cw_hz*t+.27);
            pcm[i]=static_cast<float>(gain*pcm[i]+cw+noise);
        }
        const auto events=run(probe,std::move(pcm),0,rate);
        unsigned before=0,after=0,inside=0;double maximum_error=0,fade_error=0;
        for(const auto& d:events)if(d.center_probe==probe) {
            const double t=d.utc-epoch;
            const double error=std::abs(d.audio_hz-(initial+drift*t));
            if(t>8.5&&t<15.5){++inside;fade_error=std::max(fade_error,error);}
            else maximum_error=std::max(maximum_error,error);
            // Truth can cross the interferer. Allow the full 12 Hz
            // accuracy tolerance before requiring separation from it.
            check(std::abs(initial+drift*t-cw_hz)<=25.+12.||std::abs(d.audio_hz-cw_hz)>25.,
                  "typed Doppler center was attracted to the stronger CW interferer");
            check(error<12.,"interfered probe reported an inaccurate center");
            if(t>8.5&&t<15.5)continue; // no continuity requirement inside the fade
            check(d.kind==satellite::Detection::power&&t>0&&t<seconds&&
                  std::abs(d.audio_hz-(initial+drift*t))<12.,
                  "interfered Doppler center missed the desired carrier");
            if(t<=8.5)++before;else ++after;
        }
        check(before>=3&&after>=3,
              "interfered typed Doppler probe lost center continuity around a fade");
        std::cout<<(bpsk?"BPSK":"FM")<<" interfered "<<(reversed?"rising":"falling")
                 <<" CW "<<cw_amplitude<<" centers "<<before<<" / "<<inside<<" / "<<after
                 <<", max error "<<maximum_error<<" Hz, fade reports "<<fade_error<<" Hz\n";
    }
}
void spectrum_history() {
    satellite::Detector detector;
    constexpr int fs=8000;
    constexpr double epoch=1800000000.;
    std::vector<float> pcm(14*fs);
    std::mt19937 rng(25);
    std::normal_distribution<float> noise(0,.02f);
    for(std::size_t i=0;i<pcm.size();++i) {
        const double f=i<pcm.size()/2?1000.:2000.;
        pcm[i]=noise(rng)+.3f*static_cast<float>(std::sin(2*std::numbers::pi*f*i/fs));
    }
    detector.push(pcm,fs,epoch,0);
    auto rows=detector.take_spectrum();
    check(rows.size()==satellite::spectrum_history_rows,"spectrum history not bounded");
    auto peak=[](const auto& row) {
        return double(std::max_element(row.begin(),row.end())-row.begin()+39)*fs/1024;
    };
    check(std::abs(peak(rows.front())-1000)<10&&std::abs(peak(rows.back())-2000)<10,
          "spectrum row frequency or time order");
    check(*std::max_element(rows.back().begin(),rows.back().end())>180,"spectrum scale");
    check(detector.take_spectrum().empty(),"spectrum drain");
    detector.push(std::span<const float>(pcm).first(fs),fs,epoch+20,0);
    detector.reset();
    check(detector.take_spectrum().empty(),"spectrum reset");
    detector.push(std::span<const float>(pcm).first(fs),fs,epoch+30,0);
    std::fill(pcm.begin(),pcm.end(),0);
    detector.push(std::span<const float>(pcm).first(fs),fs,epoch+40,0);
    rows=detector.take_spectrum();
    check(!rows.empty()&&rows.size()<10&&rows.back()==satellite::SpectrumRow{},"spectrum gap reset");
}
std::vector<float> read_capture(const char* name) {
    std::ifstream input(std::filesystem::path(__FILE__).parent_path()/"fixtures"/"legacy"/name,std::ios::binary);
    check(bool(input),"independent capture unavailable");
    std::vector<float> pcm;
    char pair[2];
    while(input.read(pair,2)) {
        auto value=static_cast<std::uint16_t>(static_cast<unsigned char>(pair[0]))|
                   static_cast<std::uint16_t>(static_cast<unsigned char>(pair[1])<<8);
        pcm.push_back(static_cast<std::int16_t>(value)/32768.f);
    }
    return pcm;
}
void independent_capture(bool ft4) {
    auto pcm=read_capture(ft4?"ft4-wsjtx-000000_000002.s16le":"ft8-wsjtx-210703_133430.s16le");
    pcm.resize(pcm.size()+3*8000);
    satellite::Detector detector;
    int hits=0;
    for(std::size_t i=0;i<pcm.size();) {
        auto n=std::min<std::size_t>(1021,pcm.size()-i);
        for(auto event:detector.push(std::span<const float>(pcm).subspan(i,n),8000,1800000000.+double(i)/8000,0))
            if(event.kind==(ft4?satellite::Detection::ft4:satellite::Detection::ft8))++hits;
        i+=n;
    }
    check(hits>=3,"independent WSJT-X capture lost FT decodes");
}
void highland_ft4() {
    // Already Doppler-corrected. Exercise Matrix's analytic filter, live
    // detector and replay together without supplying a carrier or callsign.
    const auto replay=[](const std::vector<float>& pcm,double epoch) {
        satellite::Detector detector;
        detector.set_ft_intensive(true);
        std::vector<satellite::Detection> hits;
        const auto collect=[&](const auto& events) {
            for(const auto& event:events)if(event.kind==satellite::Detection::ft4)hits.push_back(event);
        };
        for(std::size_t i=0;i<pcm.size();i+=800)
            collect(detector.push(std::span(pcm).subspan(i,800),8000,epoch+i/8000.,0));
        for(int n=0;n<500&&detector.ft_pending();++n)collect(detector.replay_ft());
        check(!detector.ft_pending(),"Highland FT replay did not drain");
        return hits;
    };
    for(const auto& [file,epoch]:{std::pair{"ft4-highland-261223_143022.s16le",1798036222.5},
                                  std::pair{"ft4-highland-261223_143037.s16le",1798036237.5}}) {
        const auto pcm=read_capture(file);
        check(pcm.size()==60000,"incomplete Highland FT4 slot");
        const auto hits=replay(pcm,epoch);
        check(hits.size()==1&&hits.front().text=="CQ KD2YIB FN22"&&hits.front().qth&&
              std::abs(hits.front().utc-epoch-2.94)<.1&&std::abs(hits.front().audio_hz-1289)<6,
              "weak Highland FT4 slot missed, duplicated or misplaced");
    }
    // The carrier returns with a different message after a silent slot.
    auto pcm=read_capture("ft4-highland-261223_142852.s16le");
    const auto signoff=read_capture("ft4-highland-261223_142907.s16le");
    check(pcm.size()==60000&&signoff.size()==60000,"incomplete Highland FT4 pair");
    pcm.resize(120000);
    pcm.insert(pcm.end(),signoff.begin(),signoff.end());
    constexpr double epoch=1798036132.5;
    const auto hits=replay(pcm,epoch);
    check(hits.size()==4&&std::ranges::count_if(hits,[&](const auto& hit){
        return hit.text=="WB0WQS NF3R RR73"&&!hit.qth&&std::abs(hit.utc-epoch-17.91)<.1&&
               std::abs(hit.audio_hz-1421)<6;
    })==1,"Matrix replay lost the changed FT4 signoff or invented a grid");
}
void observed_ft4(const std::filesystem::path& measurements) {
    // A complete captured JO-97 candidate slot, with no synthetic lead or tail.
    const auto path=measurements/"261221_032322.wav";
    std::ifstream in(path,std::ios::binary);
    check(bool(in)&&std::filesystem::file_size(path)==180044,"live FT4 fixture unavailable");
    in.seekg(44);
    std::vector<float> pcm;
    unsigned char pair[2];
    while(in.read(reinterpret_cast<char*>(pair),2))
        pcm.push_back(static_cast<std::int16_t>(pair[0]|(unsigned(pair[1])<<8))/32768.f);
    for(const auto slope:{0.,-10.713}) {
        satellite::Detector detector;
        int hits=0;
        for(std::size_t i=0;i<pcm.size();i+=6000)
            for(const auto& event:detector.push(std::span<const float>(pcm).subspan(i,6000),
                    12000,1797823402.5+double(i)/12000,slope)) {
                if(event.kind==satellite::Detection::power)continue;
                check(event.kind==satellite::Detection::ft4&&event.qth&&
                      event.text=="CQ AI4LL EM97"&&
                      event.qth->latitude_deg==37.5&&event.qth->longitude_deg==-81.&&
                      std::abs(event.utc-1797823406.33)<.15&&std::abs(event.audio_hz-2117)<10,
                      "live FT4 timing, frequency or grid");
                check(!event.track,"JO-97 amplitude estimate granted an unqualified track");
                check(event.level&&event.level->snr_2500_db> -9&&event.level->snr_2500_db< -3&&
                      event.level->noise_spread_db>2&&event.level->noise_spread_db<6,
                      "JO-97 audio SNR or colored-noise diagnostic missing");
                std::cout<<"JO-97 SNR2500 "<<event.level->snr_2500_db<<" envelope "
                         <<event.level->lower_db<<".."<<event.level->upper_db<<" dB\n";
                ++hits;
            }
        check(hits==1,"live FT4 missing or duplicated");
    }
    for(const auto& mode:satellite::catalog())if(mode.norad==43803) {
        for(double base:{145856560.,145858000.}) {
            const double tone=base-satellite::listening_center_hz(mode)+1550;
            check(tone>450&&tone+3*20.8334<2550,"JO-97 listening dial misses an FT4 channel");
        }
    }
}
void observed_rs44(const std::filesystem::path& measurements) {
    // This retained raw slot contains one repeated CQ. Match the same
    // affine virtual-dial correction used by the live monitor. No decoded
    // text, tone position or transmission timing is supplied to the DSP.
    const auto path=measurements/"261221_044800.wav";
    std::ifstream in(path,std::ios::binary);
    check(bool(in)&&std::filesystem::file_size(path)==180044,"RS-44 FT4 fixture unavailable");
    in.seekg(44);
    std::vector<float> pcm;
    unsigned char pair[2];
    while(in.read(reinterpret_cast<char*>(pair),2))
        pcm.push_back(static_cast<std::int16_t>(pair[0]|(unsigned(pair[1])<<8))/32768.f);
    constexpr double epoch=1797828480., fs=12000.;
    for(double correction_rate:{0.,15.}) {
        satellite::Detector detector;
        unsigned hits=0;
        for(std::size_t i=0;i<pcm.size();) {
            const auto n=std::min<std::size_t>(1000,pcm.size()-i);
            const auto elapsed=double(i)/fs;
            for(const auto& event:detector.push(std::span<const float>(pcm).subspan(i,n),
                int(fs),epoch+elapsed,0,correction_rate*(elapsed-3.75),correction_rate)) {
                if(event.kind!=satellite::Detection::ft4||event.text!="CQ WM6Y DM13")continue;
                ++hits;
                check(event.qth&&event.qth->latitude_deg==33.5&&event.qth->longitude_deg==-117.,
                      "RS-44 decoded grid");
                check(std::abs(event.utc-(epoch+2.984))<.2,"RS-44 decoded time");
                if(correction_rate)
                    check(event.track&&std::abs(event.track->drift_hz_s)<.5,
                          "RS-44 corrected residual drift");
                check(event.level&&event.level->snr_2500_db> -5&&event.level->snr_2500_db< -1&&
                      event.level->noise_spread_db<3,"RS-44 audio SNR missing");
                std::cout<<"RS-44 SNR2500 "<<event.level->snr_2500_db<<" envelope "
                         <<event.level->lower_db<<".."<<event.level->upper_db<<" dB\n";
            }
            i+=n;
        }
        check(hits==(correction_rate?1u:0u),"RS-44 virtual correction regression");
    }
}
void observed_contacts(const std::filesystem::path& measurements) {
    // Re-enter through Matrix Satellite's detector, including its own
    // resampler, correction bank and historical deduplication. UTC is the
    // file origin, never a cue to the decoder about a message or sender.
    const auto replay=[&](const char* name,double epoch) {
        std::ifstream in(measurements/name,std::ios::binary);
        auto wav=modem::read_wav(in,1024*1024);
        check(wav.sample_rate==12000&&wav.samples.size()==90000,"missing FT4 contact slot");
        wav.samples.resize(138000); // same four-second decoder flush as the field replay
        satellite::Detector detector;
        detector.set_ft_intensive(true);
        std::vector<std::string> messages;
        const auto collect=[&](const auto& events) {
            for(const auto& event:events)if(event.kind==satellite::Detection::ft4) {
                // The second-pass KT8O report was independently measured
                // 0.6 s late. Check its timing only after blind recovery.
                const double dt=event.text=="KT8O KJ5PKU R-09"?.6:0.;
                check(std::abs(event.utc-epoch-2.972-dt)<.4,"wrong field slot");
                messages.push_back(event.text);
            }
        };
        for(std::size_t i=0;i<wav.samples.size();i+=1200)
            collect(detector.push(std::span(wav.samples).subspan(i,1200),12000,epoch+i/12000.,0));
        for(int n=0;n<500&&detector.ft_pending();++n)collect(detector.replay_ft());
        check(!detector.ft_pending(),"field recording replay did not drain");
        std::ranges::sort(messages);
        return messages;
    };
    using Texts=std::vector<std::string>;
    // One IC-7100 pass. The first directed call shared its slot with a
    // second station, followed by two repeats 15 seconds apart.
    check(replay("rs44-20261223-utc/261223_015522.wav",1797990922.5)==
          Texts{"AB3PI K4YYL EM84","CQ NF3R FN20"},"lost overlapping calls on the RS-44 downlink");
    check(replay("rs44-20261223-utc/261223_015537.wav",1797990937.5)==Texts{"AB3PI K4YYL EM84"}&&
          replay("rs44-20261223-utc/261223_015552.wav",1797990952.5)==Texts{"AB3PI K4YYL EM84"},
          "lost a repeated FT4 call during descending RS-44 pass");
    check(replay("rs44-20261222-am/261222_135907.wav",1797947947.5)==
          Texts{"AB3PI N2YZH +07","AB3PI NF3R +22","CQ WV8T EM98"},
          "lost simultaneous FT4 reports in the satellite detector");
    check(replay("rs44-20261222-am/highland/261222_140000.wav",1797948000.)==Texts{"N2YZH AB3PI R-11"},
          "independently received low-audio FT4 reply lost");
    check(replay("rs44-20261222-am/261222_140522.wav",1797948322.5)==
          Texts{"CQ N2YZH FN22","CQ W9NWR EN54","CQ WV8T EM98","NF3R WB0WQS 73"},
          "intensive satellite search missed a weak caller in recorded traffic");
    check(replay("dec22-second-pass/jo97/261222_154152.wav",1797954112.5)==
          Texts{"WB2TQE WV8T RR73"},"lost the low-elevation JO-97 acknowledgment");
    check(replay("dec22-second-pass/rs44/261222_154930.wav",1797954570.)==
          Texts{"CQ KK7MNC CN87","KT8O KJ5PKU R-09"},"lost the late or low-audio RS-44 caller");
    check(replay("dec22-second-pass/rs44/261222_154937.wav",1797954577.5)==
          Texts{"AB3PI WM6Y DM13","CQ N2YZH FN22","KJ5PKU KT8O RR73"},
          "lost simultaneous strong and weak RS-44 calls");
}
void bank_rollover() {
    auto burst=signal(true,8000,0);
    std::vector<float> pcm(29*8000);
    pcm.insert(pcm.end(),burst.begin(),burst.end());
    satellite::Detector detector;
    int hits=0;
    for(std::size_t i=0;i<pcm.size();) {
        auto n=std::min<std::size_t>(1277,pcm.size()-i);
        for(auto event:detector.push(std::span<const float>(pcm).subspan(i,n),8000,1800000000.+double(i)/8000,0))
            if(event.kind==satellite::Detection::ft4) {
                check(std::abs(event.utc-(1800000000.+29+1+5.04/2))<.35,"rollover timestamp");
                ++hits;
            }
        i+=n;
    }
    check(hits==1,"bank rollover missed or duplicated a burst");
}
void intensive_history() {
    // Same captured burst for both passes. The second caller is buried
    // beneath a simultaneous, much stronger FT4 signal just 5 Hz away.
    using satellite::Detection;
    constexpr int fs=8000,offset=5600;
    constexpr double epoch=1800000000.;
    auto wave=[](double hz,const char* text) {
        legacy::Transmitter tx({legacy::Mode::ft4,hz},text);
        std::vector<float> result(6*fs);
        result.resize(tx.read(result));
        return result;
    };
    const auto loud=wave(1234.5,"CQ K1ABC FN42"),faint=wave(1239.5,"CQ W9XYZ EN37");
    std::vector<float> pcm(8*fs);
    std::mt19937 random(1976);
    std::normal_distribution<float> noise(0,.02f);
    for(std::size_t n=0;n<loud.size();++n)pcm[offset+n]=loud[n]+.08f*faint[n]+noise(random);
    satellite::Detector detector;
    unsigned live=0;
    for(const auto& d:detector.push(pcm,fs,epoch,0)) {
        if(d.kind==Detection::power)continue;
        check(!d.ft_intensive&&d.kind==Detection::ft4&&d.text=="CQ K1ABC FN42","ordinary FT overlap result");
        ++live;
    }
    check(live==1&&!detector.ft_pending()&&detector.replay_ft().empty(),"unexpected replay before enable");
    const auto rows=detector.take_spectrum();
    check(!rows.empty(),"FT fixture has no spectrum");
    detector.set_ft_intensive(true);
    unsigned steps=0,recovered=0;
    while(detector.ft_pending()) {
        check(++steps<200,"retained FT replay did not complete");
        for(const auto& d:detector.replay_ft()) {
            check(d.ft_intensive&&d.kind==Detection::ft4&&d.text=="CQ W9XYZ EN37","duplicate or incorrect replay");
            check(d.qth&&d.qth->latitude_deg==47.5&&d.qth->longitude_deg==-93.,"intensive grid");
            check(std::abs(d.utc-epoch-.7-2.52)<.15&&std::abs(d.audio_hz-1239.5)<10,"intensive timestamp or dial");
            ++recovered;
        }
    }
    check(recovered==1&&detector.take_spectrum().empty(),"intensive search lost a caller or duplicated spectrum");
    detector.set_ft_intensive(false);
    detector.set_ft_intensive(true);
    while(detector.ft_pending()) {
        check(++steps<400&&detector.replay_ft().empty(),"re-enabling intensive duplicated an FT receive");
    }
    detector.set_ft_intensive(false);
    detector.set_ft_intensive(true);
    check(detector.ft_pending(),"retained history missing");
    detector.push(std::span(pcm).first(800),fs,epoch+19,0);
    for(int i=0;i<3;++i)check(detector.replay_ft().empty(),"FT replay crossed a capture gap");
    check(!detector.ft_pending(),"retained samples survived a capture gap");
    detector.push(std::span(pcm).first(800),fs,epoch+19.1,0);
    check(detector.ft_pending(),"FT search setting lost on capture gap");
    detector.reset();
    check(!detector.ft_pending()&&detector.replay_ft().empty(),"FT reset retained previous reception");
}
void timed_api() {
    const auto pcm=signal(true,8000,0);
    int count=0;
    legacy::FtxBrowser browser(false,[&](legacy::Config config,std::string_view text,std::int64_t start) {
        if(config.mode!=legacy::Mode::ft4||text!="CQ K1ABC FN42")return;
        check(std::abs(start-8000)<384,"timed API start is not waveform start");
        ++count;
    });
    browser.push(pcm);
    check(count==1,"timed API did not report exactly one burst");
    browser.reset();browser.push(pcm);
    check(count==2,"timed API reset did not restart sample clock");
}
}
int main(int argc,char** argv) {
    try {
        const auto measurements=argc>1?std::filesystem::path(argv[1]):
            std::filesystem::path(__FILE__).parent_path().parent_path()/"_ref/satellite/Astra-6.3/measurements";
        sync_tile_boundary();power_and_reset();center_probes();spectrum_history();timed_api();intensive_history();
        decode(true,48000,-12);decode(false,8000,8);
        decode(true,8000,0,"CQ K1ABC FN42",true,false); // Free text can resemble a standard grid.
        decode(false,8000,0,"K1ABC W9XYZ RR73",false,false);
        decode(true,8000,0,"K1ABC W9XYZ -12",false,false);
        residual_drift(false,2,-12,1249.37);residual_drift(false,-2,-10,1945.52);
        residual_drift(true,.5,-13,1057.7);
        residual_drift(true,-.5,-10,1857.7);
        residual_drift(true,12.5,-13,1057.7,{.predicted_drift=12});
        residual_drift(false,-8.4,-10,1945.52,{.predicted_drift=-8});
        residual_drift(false,0,-12,1500,{.jump=3,.expect_track=false,.level=LevelCheck::optional});
        residual_drift(true,0,-5,1500,{.curvature=1,.expect_track=false,.level=LevelCheck::optional});
        // A physical band edge still decodes. Translation cannot recover the missing noise.
        residual_drift(true,0,-5,600,{.level=LevelCheck::absent});
        residual_drift(true,0,-5,600,{.level=LevelCheck::absent,.virtual_shift=900});
        // Valid input remains usable even if the virtual dial is outside the guard.
        residual_drift(true,0,-5,1500,{.virtual_shift=900});
        residual_drift(true,0,-5,1500,{.virtual_shift=900,.delayed_shift=true});
        residual_drift(true,0,-5,1500,{.level=LevelCheck::absent,.interference=true});
        // Other noise draws near the recorded FT4 levels with a known ground truth.
        residual_drift(true,-15,-3,1024,{.predicted_drift=-15,.seed=217});
        residual_drift(true,-10.7,-6,2116,{.predicted_drift=-10.7,.seed=810});
        virtual_dial();observed_ft4(measurements);observed_rs44(measurements);observed_contacts(measurements);
        independent_capture(true);independent_capture(false);highland_ft4();bank_rollover();
        std::cout<<"satellite detector checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
