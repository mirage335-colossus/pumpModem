// Test-only bridge to the measured ALC257 models in docs/channel-models.md.
// Headphone cable uses 95%/19% mixer settings in the calibration, speakers
// and internal mic use 95%/32%. This test never opens or changes a device.
#include "datapump/audio_output.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include "datapump/legacy/browser.hpp"
#include "datapump/legacy/practice.hpp"
#include "datapump/resampler.hpp"
#include "datapump/tuning.hpp"
#include "../src/search_fft.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iostream>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace datapump;
using namespace std::chrono_literals;
using Samples=std::vector<float>;
using Complex=std::complex<float>;
constexpr unsigned rate=48000;
constexpr std::string_view message="CQ7ZM";

void require(bool ok,const char* what) {if(!ok)throw std::runtime_error(what);}
Samples convert(const Samples& pcm,unsigned from,unsigned to) {
    audio::Resampler resampler(from,to);
    Samples result((pcm.size()*to+from-1)/from);
    const auto progress=resampler.process(pcm,result,true);
    require(progress.consumed==pcm.size()&&progress.produced==result.size(),"Incomplete CW rate conversion");
    return result;
}

// Independent ITU marks exercise precisely the pulse renderer used by the
// dit/dah buttons, with an ordinary pause before and after keying.
Samples practice(unsigned wpm,double hz) {
    Samples pcm;
    legacy::MorsePractice key;
    key.configure(wpm,hz);
    auto now=legacy::MorsePractice::Clock::time_point{1s};
    key.observe([&](auto samples,auto,auto){pcm.insert(pcm.end(),samples.begin(),samples.end());},now);
    const auto dot=std::chrono::microseconds(1200000/wpm);
    now+=500ms;
    for(std::string_view letter:{"-.-.","--.-","--...","--..","--"}) {
        for(char m:letter) {
            key.element(m=='-',now);
            now+=dot*(m=='-'?4:2);
        }
        now+=2*dot;
        key.tick(now);
    }
    key.tick(now+1600ms);
    key.observe({},now+1600ms);
    return pcm;
}

std::vector<Complex> source(const Samples& pcm) {
    namespace fft=modem::detail::search_fft;
    const auto out=convert(pcm,legacy::sample_rate,rate);
    std::vector<std::int16_t> dac(out.size());
    audio::PlaybackOutput(rate).pack_s16(out,dac,1,audio::ChannelMode::left_mono);
    const auto size=std::bit_ceil(dac.size());
    std::vector<Complex> analytic(size);
    for(std::size_t i=0;i<dac.size();++i)analytic[i]=dac[i]/32768.f;
    // For the two rotating propagation paths, supply the analytic
    // counterpart of the actual 16-bit DAC stream. Leave DC and
    // Nyquist unchanged. The source includes leading and trailing quiet.
    const fft::FloatPlan plan(size);
    fft::fft(analytic,false,plan);
    for(std::size_t i=1;i<size/2;++i) {
        analytic[i]*=2.f;analytic[size-i]={};
    }
    fft::fft(analytic,true,plan);
    analytic.resize(dac.size());
    for(std::size_t i=0;i<dac.size();++i)
        require(std::abs(analytic[i].real()-dac[i]/32768.f)<1e-5f,"Analytic projection changed DAC samples");
    return analytic;
}

enum class Link {cable,room,spread};
void run(Link link,unsigned wpm,double hz,bool noise=true) {
    const bool cable=link==Link::cable;
    const auto calibration=cable?fast::audio_cable_calibration():fast::speakers_microphone_calibration();
    fast::SimulationSettings settings;
    // The seed fixes the two diffuse paths. The measured front ends
    // intentionally generate fresh colored noise even with a fixed seed.
    settings.seed=11884;
    settings.transmit_watts=calibration.transmit_watts;
    settings.path_loss_db=calibration.path_loss_db;
    if(noise)settings.noise_dbm_hz=calibration.noise_dbm_hz;
    else settings.noise_dbm_hz.reset();
    settings.noise_spectrum=cable?fast::NoiseSpectrum::audio_cable:fast::NoiseSpectrum::speakers_microphone;
    settings.front_end=cable?fast::SimulationFrontEnd::measured_audio_cable:
                             fast::SimulationFrontEnd::measured_speakers_microphone;
    if(link==Link::spread) {
        settings.delay_ms=tuning::fast_acoustic_worst_spread.delay_ms;
        settings.doppler_hz=tuning::fast_acoustic_worst_spread.doppler_hz;
    }
    // Fast needs a compatible 48 kHz channel declaration. Its Expected
    // SNR selects the long-delay geometry only. We use the measured PCM
    // noise floor and gain without injecting any Expected SNR noise.
    const auto profile=cable?fast::profile(fast::Channel::wire):
        fast::resolve_snr_preset(fast::Channel::acoustic_short,22.,fast::channel_assumptions(settings)).profile;
    require(profile.sample_rate==rate,"Audio calibration rate changed");
    const auto sent=source(practice(wpm,hz));
    std::size_t position=0;
    fast::SimulationChannel channel(profile,settings,[&](std::span<Complex> block){
        const auto count=std::min(sent.size()-position,block.size());
        std::copy_n(sent.begin()+position,count,block.begin());
        position+=count;
        return count;
    });
    Samples received;
    std::array<float,2048> buffer;
    while(auto count=channel.read(buffer)) {
        for(auto s:std::span(buffer).first(count)) {
            // Saturating signed 16-bit capture before device-rate conversion.
            received.push_back(std::clamp(std::round(s*32768.f),-32768.f,32767.f)/32768.f);
        }
    }
    const auto& report=channel.report();
    const auto gain=std::sqrt(calibration.transmit_watts)*std::pow(10.,-calibration.path_loss_db/20.);
    require(report.link_budget_applied&&std::abs(report.signal_gain-gain)<1e-12&&
            report.source_samples==sent.size()&&report.output_samples==received.size()&&
            report.front_end==settings.front_end&&report.noise_spectrum==settings.noise_spectrum&&
            (noise?report.noise_variance>0:report.noise_variance==0)&&
            report.spread_delay_ms==settings.delay_ms&&
            report.spread_doppler_hz==settings.doppler_hz,"Lost a modeled channel effect");
    require((cable?report.propagation_tail_samples==0:report.propagation_tail_samples>settings.delay_ms*rate/1000)&&
            received.size()>=sent.size()+report.propagation_tail_samples,"CW fixture lost the delayed audio tail");
    const auto pcm=convert(received,rate,legacy::sample_rate);
    std::map<double,std::string> heard;
    legacy::SignalBrowser browser(1,[&](auto config,auto text) {
        if(config.mode==legacy::Mode::morse)heard[config.carrier_hz]+=text;
    });
    for(std::size_t i=0;i<pcm.size();i+=317)
        browser.push(std::span(pcm).subspan(i,std::min<std::size_t>(317,pcm.size()-i)));
    // As in Live RX, there is no EOF flush or hint of pitch, timing or text.
    std::string decoded;
    for(const auto& [carrier,text]:heard)if(std::abs(carrier-hz)<5) {
        require(decoded.empty(),"Duplicate CW tracks on the same signal");
        decoded=text;
    }
    const auto path=cable?"cable":link==Link::room?"room":"room + Acoustic worst";
    std::cout<<path<<(noise?"":" (noise off)")<<" "<<wpm<<" WPM "<<hz<<" Hz ["<<decoded<<"]\n";
    if(link==Link::spread&&noise) {
        // A 35 ms diffuse echo overlaps a substantial part of an 80 ms
        // dot. This case checks blind acquisition and initial copy only.
        require(decoded.starts_with(message.substr(0,2)),"Lost first CW letters under acoustic spread");
    } else require(decoded==message,"CW text changed on a measured audio path");
}
}
int main() {
    try {
        run(Link::cable,15,800.);
        run(Link::room,15,800.);
        run(Link::room,60,700.);
        // Keep an exact, deterministic propagation regression alongside
        // the same room and fading process with fresh microphone noise.
        run(Link::spread,15,800.,false);
        run(Link::spread,15,800.);
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
