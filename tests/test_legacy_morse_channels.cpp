// Exercise the production GUI bridge to the measured ALC257 models in
// docs/channel-models.md.
// Headphone cable uses 95%/19% mixer settings in the calibration, speakers
// and internal mic use 95%/32%. This test never opens or changes a device.
#include "../src/gui/audio_loopback.hpp"
#include "../src/gui/legacy/morse_simulation.hpp"
#include "../src/gui/spread_presets.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include "datapump/legacy/browser.hpp"
#include "datapump/legacy/practice.hpp"
#include "datapump/tuning.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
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
constexpr unsigned rate=48000;
constexpr std::string_view message="CQ7ZM";

void require(bool ok,const char* what) {if(!ok)throw std::runtime_error(what);}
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
    const auto sent=practice(wpm,hz);
    Samples pcm;
    const auto report=gui::audio_loopback::simulate(sent,settings,[&](auto block,const auto&){
        require(block.size()<=256,"Unbounded receive block");
        pcm.insert(pcm.end(),block.begin(),block.end());
    });
    const auto gain=std::sqrt(calibration.transmit_watts)*std::pow(10.,-calibration.path_loss_db/20.);
    require(report.link_budget_applied&&std::abs(report.signal_gain-gain)<1e-12&&
            report.source_samples==sent.size()*(rate/legacy::sample_rate)&&
            pcm.size()==(report.output_samples+rate/legacy::sample_rate-1)/(rate/legacy::sample_rate)&&
            report.front_end==settings.front_end&&report.noise_spectrum==settings.noise_spectrum&&
            (noise?report.noise_variance>0:report.noise_variance==0)&&
            report.spread_delay_ms==settings.delay_ms&&
            report.spread_doppler_hz==settings.doppler_hz,"Lost a modeled channel effect");
    require((cable?report.propagation_tail_samples==0:report.propagation_tail_samples>settings.delay_ms*rate/1000)&&
            report.output_samples==report.source_samples+report.propagation_tail_samples,"CW fixture lost the delayed audio tail");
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
void spread_choices() {
    using F=gui::ui::Field;
    std::vector<gui::ui::FieldState> fields(static_cast<std::size_t>(F::count));
    gui::legacy_ui::MorseSimulation simulation(fields);
    simulation.refresh(true,true);
    const auto audio=practice(60,700.);
    const auto input=std::span(audio).subspan(4000,1000);
    for(const auto path:{"audio-cable","speakers-mic"}) {
        simulation.choose(F::legacy_suite_preset,path);
        const bool cable=std::string_view(path)=="audio-cable";
        for(const auto& preset:gui::fast_spread_presets()) {
            simulation.choose(F::legacy_suite_spread,preset.id);
            const auto settings=simulation.channel_settings();
            const auto report=gui::audio_loopback::simulate(input,settings,[](auto,const auto&){});
            require(report.spread_delay_ms==preset.delay_ms&&report.spread_doppler_hz==preset.doppler_hz&&
                    report.gaussian_doppler_width_hz==preset.doppler_hz,"Applied Morse spread differs from Fast");
            require(report.front_end==(cable?fast::SimulationFrontEnd::measured_audio_cable:
                                              fast::SimulationFrontEnd::measured_speakers_microphone),
                    "Spread edit changed the measured front end");
            require(report.output_samples==input.size()*6+report.propagation_tail_samples&&
                    report.propagation_tail_samples>=std::ceil(preset.delay_ms*rate/1000.),
                    "Morse spread truncated the delayed signal");
        }
    }
}
void cancellation() {
    const auto sent=practice(15,800.);
    auto settings=fast::SimulationSettings{};
    const auto calibration=fast::audio_cable_calibration();
    settings.transmit_watts=calibration.transmit_watts;
    settings.path_loss_db=calibration.path_loss_db;
    settings.noise_dbm_hz.reset();
    settings.front_end=fast::SimulationFrontEnd::measured_audio_cable;
    settings.noise_spectrum=fast::NoiseSpectrum::audio_cable;
    std::stop_source stop;
    stop.request_stop();
    unsigned calls=0;
    auto receive=[&](auto,const auto&){++calls;stop.request_stop();};
    auto report=gui::audio_loopback::simulate(sent,settings,receive,stop.get_token());
    require(calls==0&&report.output_samples==0,"Cancelled CW simulation emitted audio");
    stop=std::stop_source{};
    report=gui::audio_loopback::simulate(sent,settings,receive,stop.get_token());
    require(calls==1&&report.output_samples>0&&report.output_samples<sent.size()*6,
            "CW simulation did not stop promptly");
}
}
int main() {
    try {
        spread_choices();
        run(Link::cable,15,800.);
        run(Link::room,15,800.);
        run(Link::room,60,700.);
        // Keep an exact, deterministic propagation regression alongside
        // the same room and fading process with fresh microphone noise.
        run(Link::spread,15,800.,false);
        run(Link::spread,15,800.);
        cancellation();
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
