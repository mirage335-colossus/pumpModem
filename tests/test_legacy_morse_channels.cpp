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
#include "datapump/legacy/sos.hpp"
#include "datapump/tuning.hpp"
#include "legacy_morse_fixture.hpp"
#include "legacy_practice_sos.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <map>
#include <numbers>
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

Samples straight_key(double hz) {
    // HELLO WORLD. Freeze a 12 WPM exercise with independent 10% variation
    // in key holds and silences, nominal five-dot letter gaps. Each pair
    // gives press/release positions on the 8 kHz practice clock.
    constexpr struct {int down,up;} contacts[]={
        {4000,4826},{5654,6519},{7353,8083},{8842,9704}, {13463,14195},
        {17958,18703},{19543,22052},{22790,23669},{24544,25418},
        {29226,30086},{30833,33080},{33898,34710},{35521,36355},
        {40218,42657},{43443,46043},{46767,49398},
        {55134,55888},{56638,59272},{60013,62231},
        {66537,69104},{69916,72278},{73092,75442},
        {79648,80397},{81185,83594},{84315,85113},
        {88741,89578},{90440,92872},{93747,94601},{95373,96195},
        {99932,102259},{103133,103951},{104820,105634}};
    Samples pcm;
    legacy::MorsePractice key;
    key.configure_auto(hz);
    const auto start=legacy::MorsePractice::Clock::time_point{1s};
    key.observe([&](auto block,auto,auto){pcm.insert(pcm.end(),block.begin(),block.end());},start);
    for(const auto& [down,up]:contacts) {
        key.key(true,start+down*125us);
        key.key(false,start+up*125us);
    }
    const auto end=start+std::span(contacts).back().up*125us;
    for(int i=1;i<=4;++i)key.tick(end+i*500ms);
    key.observe({},end+2s);
    require(key.text()=="HELLO WORLD","Auto lost an uneven straight-key phrase");
    return pcm;
}
enum class Link {cable,room};
enum class Carrier {keyed,irregular,straight,steady,distress,practice_spaced,practice_uneven,practice_held};
void run(Link link,unsigned wpm,double hz,std::string_view preset="none",bool noise=true,
         Carrier carrier=Carrier::keyed) {
    const bool cable=link==Link::cable;
    const auto spread=tuning::parse_fast_spread_preset(preset);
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
    settings.delay_ms=spread.delay_ms;
    settings.doppler_hz=spread.doppler_hz;
    // Fast needs a compatible 48 kHz channel declaration. Its Expected
    // SNR selects the long-delay geometry only. We use the measured PCM
    // noise floor and gain without injecting any Expected SNR noise.
    const auto profile=cable?fast::profile(fast::Channel::wire):
        fast::resolve_snr_preset(fast::Channel::acoustic_short,22.,fast::channel_assumptions(settings)).profile;
    require(profile.sample_rate==rate,"Audio calibration rate changed");
    Samples sent;
    if(carrier==Carrier::steady) {
        // Fading alone must not turn an uninterrupted carrier into text.
        sent.resize(13*legacy::sample_rate);
        for(unsigned i=0;i<10*legacy::sample_rate;++i)
            sent[legacy::sample_rate/2+i]=static_cast<float>(.18*std::sin(2*std::numbers::pi*hz*i/legacy::sample_rate));
    } else if(carrier==Carrier::straight) {
        sent=straight_key(hz);
    } else if(carrier==Carrier::practice_held) {
        sent=morse_fixture::held_dash(hz).pcm;
    } else if(carrier==Carrier::practice_spaced||carrier==Carrier::practice_uneven) {
        const auto timing=carrier==Carrier::practice_spaced?
            morse_fixture::PracticeTiming{.first=7,.second=7,.inner=2}:
            morse_fixture::PracticeTiming{.first=5,.second=9,.straight=true,.inner=1.75};
        sent=morse_fixture::practice_sos(hz,timing).pcm;
    } else if(carrier==Carrier::irregular||carrier==Carrier::distress) {
        const bool distress=carrier==Carrier::distress;
        sent=morse_fixture::key(distress?"SOS":"CQTEST",wpm,
                                {.character_gap=distress?1.:3.,.hand=!distress,.carrier=hz}).pcm;
        for(float& sample:sent)sample*=.18f/.7f;
    } else sent=practice(wpm,hz);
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
    const auto delay=std::ceil(settings.delay_ms*rate/1000.);
    require((cable?report.propagation_tail_samples==delay:report.propagation_tail_samples>delay)&&
            report.output_samples==report.source_samples+report.propagation_tail_samples,"CW fixture lost the delayed audio tail");
    if(preset=="none") {
        // Review only the bridge's received PCM, including its measured
        // filter tail. The detector never sees the pitch or source symbols.
        std::vector<legacy::SosMatch> alerts;
        legacy::SosSearch search([&](const auto& match){alerts.push_back(match);});
        search.push(pcm);
        search.enable(true);
        while(search.step()){}
        if(carrier==Carrier::distress||carrier==Carrier::practice_spaced||
           carrier==Carrier::practice_uneven||carrier==Carrier::practice_held) {
            std::cout<<(cable?"cable ":"room ")<<wpm<<" WPM "<<hz<<" Hz SOS matches "<<alerts.size()<<'\n';
            require(alerts.size()==1&&std::abs(alerts.front().carrier_hz-hz)<5&&
                    alerts.front().sample_begin<alerts.front().sample_end&&alerts.front().sample_end<=pcm.size(),
                    "Missing, duplicate or misplaced SOS on a measured audio path");
            return;
        }
        require(alerts.empty(),"Ordinary measured-channel CW traffic triggered an SOS");
    }
    const bool diffuse=cable&&spread.doppler_hz>0;
    std::map<double,std::string> heard;
    std::uint64_t last=0;
    legacy::SignalBrowser browser(1,{},[&](auto config,auto text,auto end) {
        if(config.mode!=legacy::Mode::morse)return;
        if(diffuse) {
            require(end>last&&end<=pcm.size(),"CW edge times lost during acquisition");
            last=end;
        }
        heard[config.carrier_hz]+=text;
    });
    for(std::size_t i=0;i<pcm.size();i+=317)
        browser.push(std::span(pcm).subspan(i,std::min<std::size_t>(317,pcm.size()-i)));
    // As in Live RX, there is no EOF flush or hint of pitch, timing or text.
    if(carrier==Carrier::steady) {
        require(heard.empty()&&!browser.overloaded(),"Unkeyed fading carrier produced CW text or exhausted search capacity");
        return;
    }
    if(diffuse)require(heard.size()==1&&!browser.overloaded(),"Expected one diffuse CW station");
    std::string decoded;
    for(const auto& [pitch,text]:heard)if(std::abs(pitch-hz)<(diffuse?15.:5.)) {
        require(decoded.empty(),"Duplicate CW tracks on the same signal");
        decoded=text;
    }
    std::cout<<(cable?"cable ":"room ")<<preset<<(noise?"":" (noise off)")<<" "<<wpm<<" WPM "<<hz<<" Hz ["<<decoded<<"]\n";
    if(preset=="acoustic-worst"&&noise) {
        // A 35 ms diffuse echo overlaps a substantial part of an 80 ms
        // dot. This case checks blind acquisition and initial copy only.
        require(decoded.starts_with(message.substr(0,2)),"Lost first CW letters under acoustic spread");
    } else if(carrier==Carrier::straight) {
        require(decoded=="HELLO WORLD","Untuned room reception split hand-sent letters or words");
        // A plausible sub-bin offset must not let a fragmented envelope
        // win before a slower power reading has established its clock.
        for(double offset:{-2.,3.}) {
            std::string tuned;
            legacy::Receiver rx({legacy::Mode::morse,hz+offset},[&](auto text){tuned+=text;});
            rx.push(pcm);
            require(tuned=="HELLO WORLD","Small carrier error fragmented hand-sent room audio");
        }
    } else require(decoded==(carrier==Carrier::irregular?"CQTEST":message),
                   "CW text changed on a measured audio path");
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
void continuous_cable() {
    // Compare a single push with a differently fragmented stream. The two
    // calibrated noise realizations are independent, so compare the signal
    // and residual levels instead of requiring identical PCM.
    Samples input(2*legacy::sample_rate);
    constexpr double hz=700.,amplitude=.1;
    for(std::size_t i=0;i<legacy::sample_rate;++i)
        input[i]=static_cast<float>(amplitude*std::sin(2*std::numbers::pi*hz*i/legacy::sample_rate));
    auto render=[&](bool fragmented) {
        gui::audio_loopback::Cable cable;
        Samples output;
        constexpr std::array<std::size_t,4> sizes{7,91,23,317};
        std::size_t part=0;
        auto receive=[&](auto samples) {
            require(samples.size()<=1024,"Unbounded continuous cable output");
            output.insert(output.end(),samples.begin(),samples.end());
        };
        for(std::size_t pos=0;pos<input.size();) {
            const auto n=std::min(input.size()-pos,fragmented?sizes[part++%sizes.size()]:input.size());
            cable.push(std::span(input).subspan(pos,n),receive);
            pos+=n;
        }
        return output;
    };
    const auto whole=render(false),pieces=render(true);
    require(whole.size()==pieces.size()&&whole.size()<=input.size()&&whole.size()+512>input.size(),
            "Continuous cable lost samples at block boundaries");
    double signal=0.,difference=0.,quiet=0.;
    std::size_t signal_n=0,quiet_n=0;
    for(std::size_t i=512;i<whole.size();++i) {
        require(std::isfinite(whole[i])&&std::isfinite(pieces[i]),"Nonfinite cable PCM");
        const auto delta=static_cast<double>(whole[i])-pieces[i];
        difference+=delta*delta;
        if(i<legacy::sample_rate-512) {signal+=whole[i]*whole[i];++signal_n;}
        if(i>legacy::sample_rate+512) {quiet+=whole[i]*whole[i];++quiet_n;}
    }
    const auto signal_rms=std::sqrt(signal/signal_n);
    const auto quiet_rms=std::sqrt(quiet/quiet_n);
    const auto difference_rms=std::sqrt(difference/(whole.size()-512));
    const auto expected=amplitude*std::sqrt(fast::audio_cable_calibration().transmit_watts/2.);
    require(std::abs(signal_rms-expected)<expected*.05,"Continuous cable changed signal gain");
    require(quiet_rms>1.e-7&&quiet_rms<.005,"Continuous cable lost its measured noise floor");
    require(difference_rms<.002,"Continuous cable changed across block boundaries");
}
}
int main() {
    try {
        continuous_cable();
        spread_choices();
        run(Link::cable,15,800.);
        run(Link::room,15,800.);
        run(Link::room,60,700.);
        run(Link::room,12,700.,"none",false,Carrier::straight);
        for(const auto path:{Link::cable,Link::room}) {
            run(path,15,800.,"none",true,Carrier::distress);
            run(path,30,700.,"none",true,Carrier::distress);
            run(path,15,800.,"none",true,Carrier::practice_spaced);
            run(path,15,700.,"none",true,Carrier::practice_uneven);
            run(path,15,700.,"none",true,Carrier::practice_held);
        }
        // Keep an exact, deterministic propagation regression alongside
        // the same room and fading process with fresh microphone noise.
        run(Link::room,15,800.,"acoustic-worst",false);
        run(Link::room,15,800.,"acoustic-worst");
        run(Link::room,8,950.,"acoustic-worst",false);
        run(Link::cable,15,830.,"hf-moderate",false);
        run(Link::cable,35,730.,"hf-worst",false);
        run(Link::cable,20,935.,"hf-moderate",false,Carrier::irregular);
        run(Link::cable,0,830.,"hf-worst",false,Carrier::steady);
        cancellation();
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
