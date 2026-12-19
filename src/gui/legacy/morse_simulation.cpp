#include "morse_simulation.hpp"
#include "../audio_loopback.hpp"
#include "../spread_presets.hpp"
#include "datapump/legacy/browser.hpp"
#include "datapump/tuning.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <stdexcept>
#include <utility>

namespace datapump::gui::legacy_ui {
namespace {
using F=ui::Field;
constexpr std::array budget_fields{F::legacy_suite_power,F::legacy_suite_loss,
                                  F::legacy_suite_noise,F::legacy_suite_spread};
std::string decimal(double value) {
    char buf[64];
    auto result=std::to_chars(buf,buf+sizeof buf,value);
    if(result.ec!=std::errc{})throw std::logic_error("Invalid audio calibration");
    return {buf,result.ptr};
}
double number(const ui::FieldState& field) {
    const auto& id=field.selected;
    double value{};
    auto result=std::from_chars(id.data(),id.data()+id.size(),value);
    if(result.ec!=std::errc{}||result.ptr!=id.data()+id.size())
        throw std::logic_error("Invalid Morse simulation setting");
    return value;
}
void choices(ui::FieldState& field,std::vector<double> values) {
    std::ranges::sort(values);
    for(double value:values) {
        const auto id=decimal(value);
        if(field.options.empty()||field.options.back().id!=id)field.options.push_back({id,id});
    }
}
}
MorseSimulation::MorseSimulation(std::span<ui::FieldState> fields):fields_(fields) {
    auto& mode=field(F::legacy_suite_mode);
    mode.options={{"simulation","Simulation"},{"live","Live loopback"}};
    mode.selected="simulation";
    field(F::legacy_suite_preset).options={{"audio-cable","Audio cable · 95% out, 19% in"},
        {"speakers-mic","Speakers / mic · 95% out, 32% in"},
        {"acoustic-worst","Speakers / mic · Acoustic worst"}};
    const auto cable=fast::audio_cable_calibration(),room=fast::speakers_microphone_calibration();
    choices(field(F::legacy_suite_power),{.001,.01,.05,.1,.25,.5,1,2,5,10,40,cable.transmit_watts,room.transmit_watts});
    choices(field(F::legacy_suite_loss),{0,3,6,10,15,20,30,40,50,60,80,100,130,cable.path_loss_db,room.path_loss_db});
    auto& noise=field(F::legacy_suite_noise);
    noise.options={{"off","Off"}};
    choices(noise,{-174,-110,-100,-90,-85,-80,-75,-70,-65,-60,-55,-50,-45,-40,cable.noise_dbm_hz,room.noise_dbm_hz});
    auto& spreads=field(F::legacy_suite_spread).options;
    for(const auto& preset:fast_spread_presets())
        spreads.push_back({std::string(preset.id),std::string(preset.name)});
    preset("audio-cable");
}
bool MorseSimulation::selected() const {return field(F::legacy_suite_mode).selected=="simulation";}
void MorseSimulation::preset(std::string_view id) {
    speakers_=id!="audio-cable";
    const auto calibration=speakers_?fast::speakers_microphone_calibration():fast::audio_cable_calibration();
    auto& link=field(F::legacy_suite_preset);
    link.selected=id;
    if(link.options.back().id=="custom")link.options.pop_back();
    field(F::legacy_suite_power).selected=decimal(calibration.transmit_watts);
    field(F::legacy_suite_loss).selected=decimal(calibration.path_loss_db);
    field(F::legacy_suite_noise).selected=decimal(calibration.noise_dbm_hz);
    field(F::legacy_suite_spread).selected=id=="acoustic-worst"?"acoustic-worst":"none";
}
bool MorseSimulation::choose(F id,std::string_view value) {
    if(id<F::legacy_suite_mode||id>F::legacy_suite_spread)return false;
    auto& choice=field(id);
    if(!choice.enabled||value==choice.selected||std::ranges::none_of(choice.options,
        [&](const auto& o){return o.enabled&&o.id==value;}))return false;
    if(id==F::legacy_suite_mode)choice.selected=value;
    else if(id==F::legacy_suite_preset)preset(value);
    else {
        choice.selected=value;
        auto& link=field(F::legacy_suite_preset);
        if(link.options.back().id!="custom")
            link.options.push_back({"custom",speakers_?"Custom · Speakers / mic":"Custom · Audio cable"});
        link.selected="custom";
    }
    return true;
}
void MorseSimulation::refresh(bool suite,bool editable) {
    const bool sim=selected();
    field(F::legacy_suite_mode).enabled=suite&&editable;
    field(F::legacy_suite_preset).visible=sim;
    field(F::legacy_suite_preset).enabled=suite&&sim&&editable;
    for(auto id:{F::legacy_practice_device,F::legacy_device,F::legacy_squelch}) {
        field(id).visible=!suite||!sim;
        if(suite)field(id).enabled=!sim&&editable;
    }
    for(auto id:budget_fields) {
        field(id).visible=sim;
        field(id).enabled=suite&&sim&&editable;
    }
}
std::string MorseSimulation::description() const {
    const auto& noise=field(F::legacy_suite_noise).selected;
    const auto spread=tuning::parse_fast_spread_preset(field(F::legacy_suite_spread).selected);
    std::string out=speakers_?"Speakers / mic":"Audio cable";
    out+=field(F::legacy_suite_preset).selected=="custom"?" · custom budget":" · measured budget";
    return out+" | ALC257 | 48 kHz 16-bit DAC / ADC\nTX power "+field(F::legacy_suite_power).selected+
        " equivalent W | Path loss "+field(F::legacy_suite_loss).selected+" dB | Noise "+
        (noise=="off"?"Off":noise+" dBm/Hz (fresh, shaped)")+
        "\nDoppler / delay "+std::string(spread.name);
}

fast::SimulationSettings MorseSimulation::channel_settings() const {
    fast::SimulationSettings settings;
    settings.front_end=speakers_?fast::SimulationFrontEnd::measured_speakers_microphone:
                                  fast::SimulationFrontEnd::measured_audio_cable;
    settings.noise_spectrum=speakers_?fast::NoiseSpectrum::speakers_microphone:fast::NoiseSpectrum::audio_cable;
    settings.transmit_watts=number(field(F::legacy_suite_power));
    settings.path_loss_db=number(field(F::legacy_suite_loss));
    const auto& noise=field(F::legacy_suite_noise);
    if(noise.selected=="off")settings.noise_dbm_hz.reset();
    else settings.noise_dbm_hz=number(noise);
    const auto spread=tuning::parse_fast_spread_preset(field(F::legacy_suite_spread).selected);
    settings.delay_ms=spread.delay_ms;
    settings.doppler_hz=spread.doppler_hz;
    return settings;
}

void MorseSimulation::start(unsigned speed,unsigned pitch,unsigned squelch) {
    stop();
    progress_={};
    worker_=execution::Task([this,settings=channel_settings(),speed,pitch,squelch](std::stop_token cancel) {
        const auto began=execution::Clock::now();
        std::string error;
        try {
            auto source=legacy::render_morse_alphabet(speed,pitch,cancel);
            if(cancel.stop_requested())return;
            // Keep listening in real modeled noise after the final mark.
            // The practice timer alone can end before RX finishes scoring.
            source.pcm.resize(std::max(source.pcm.size(),static_cast<std::size_t>(
                source.windows.back().end+2*legacy::sample_rate)),0.f);
            std::vector<legacy::Detection> detections;
            legacy::SignalBrowser browser(squelch,{},[&](legacy::Config config,std::string_view text,std::uint64_t at) {
                if(config.mode==legacy::Mode::morse)
                    detections.push_back({config,std::string(text),false,{},at});
            });
            std::uint64_t count=0;
            audio_loopback::simulate(source.pcm,settings,[&](std::span<const float> pcm,const fast::SimulationReport& channel) {
                if(cancel.stop_requested())return;
                browser.push(pcm);
                count+=pcm.size();
                std::lock_guard lock(mutex_);
                if(!source.windows.empty()) {
                    progress_.windows.swap(source.windows);
                    progress_.total=source.pcm.size();
                    progress_.seed=channel.seed;
                }
                auto& events=progress_.rx.detections;
                if(events.size()+detections.size()>8192)
                    throw std::runtime_error("Simulation receiver event backlog exceeded");
                for(auto& d:detections)events.push_back(std::move(d));
                detections.clear();
                progress_.rx.sample_end=count;
            },cancel);
        }catch(const std::exception& e) {error=e.what();}
        catch(...) {error="Morse simulation failed";}
        std::lock_guard lock(mutex_);
        progress_.done=true;
        progress_.seconds=std::chrono::duration<double>(execution::Clock::now()-began).count();
        progress_.error=std::move(error);
    });
}
MorseSimulation::Progress MorseSimulation::take() {
    std::lock_guard lock(mutex_);
    Progress current;
    current.windows.swap(progress_.windows);
    current.seed=progress_.seed;current.total=progress_.total;
    current.rx.detections.swap(progress_.rx.detections);
    current.rx.sample_end=progress_.rx.sample_end;
    current.rx.sample_origin=execution::Clock::time_point{};
    current.seconds=progress_.seconds;current.done=progress_.done;
    current.error=std::move(progress_.error);
    return current;
}
void MorseSimulation::stop() {
    if(worker_.joinable()) {worker_.request_stop();worker_.join();}
}
}
