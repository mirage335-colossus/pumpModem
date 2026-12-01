#include "fast_test_fsk_waveform.hpp"
#include "fast/fsk_active_acquisition.hpp"
#include "fast/fsk_transmitter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>

using namespace datapump;
using namespace datapump::fast;
using namespace datapump::fast::fsk::active;

namespace {

void require(bool condition,const char* message) {
    if(!condition)throw Error(message);
}

enum class Input { matching,wrong_epoch,missing_confirmation,noise_only };

void trial(unsigned tones,std::uint32_t capture_rate,double ppm,double delay_ms,double echo_gain,Input fixture) {
    auto p=profile(Channel::acoustic_short);
    apply_fsk_mode(p,fsk_modes()[tones==4?0:1].id);
    const auto settings=fast_test::fsk_waveform_fixture();
    const auto receive_context=datapump::fast::detail::transmit_waveform(p,settings);
    auto send_settings=settings;
    if(fixture==Input::wrong_epoch)send_settings.epoch=*settings.epoch+4;
    const auto send_context=datapump::fast::detail::transmit_waveform(p,send_settings);
    bool supplied=false;
    fsk::Transmitter sender(p,[&](auto output){
        if(supplied)return false;
        std::ranges::fill(output,1);
        supplied=true;
        return true;
    },{},send_context);

    constexpr auto first_pilot=fsk::active_settling_symbols+fsk::active_opening_symbols;
    constexpr auto following=fsk::active_startup_confirmation_slots;
    const auto first_pilot_raw=fsk::symbol_tick(p.sample_rate,first_pilot);
    const auto expected_end=fsk::symbol_tick(p.sample_rate,first_pilot+pilot_word_size+following+3);
    std::vector<float> emitted(expected_end);
    require(sender.read(emitted)==emitted.size(),"FSK opening fixture omitted required waveform positions");
    if(fixture==Input::missing_confirmation)
        std::fill(emitted.begin()+static_cast<std::ptrdiff_t>(first_pilot_raw),emitted.end(),0.F);
    if(fixture==Input::noise_only)
        std::ranges::fill(emitted,0.F);
    const double ratio=p.sample_rate*(1.+ppm*1.e-6)/capture_rate;
    const unsigned lead=2137;
    const auto skip=double(21*p.sample_rate);
    const auto sample=[&](double index) {
        if(index<0.||index+1>=emitted.size())return 0.;
        const auto i=static_cast<std::size_t>(index);
        return std::lerp(double(emitted[i]),double(emitted[i+1]),index-i);
    };
    std::mt19937 engine(1839732);
    std::normal_distribution<float> noise(0.F,.004F);
    std::vector<float> input(lead+static_cast<std::size_t>((emitted.size()-skip)/ratio));
    for(std::size_t n=0;n<input.size();++n) {
        const auto at=(double(n)-lead)*ratio+skip;
        const auto path=(n>=lead)?sample(at)+echo_gain*sample(at-delay_ms*.001*p.sample_rate):0.;
        input[n]=static_cast<float>(path)+noise(engine);
    }

    const auto expected_epoch=(lead+(first_pilot_raw-skip)/ratio)*acquisition_analysis_rate/capture_rate;
    unsigned callbacks=0;
    PositiveFskAcquisition receiver({capture_rate,24.,1.,150.,tones,following},
        [&](const auto& candidate) {
            ++callbacks;
            require(candidate.waveform&&candidate.waveform->epoch()==*settings.epoch,
                "FSK acquisition lost the nominated cryptographic context");
            std::array<unsigned,pilot_word_size+following> word{};
            for(std::size_t i=0;i<word.size();++i)word[i]=fsk::active_training_tone(*candidate.waveform,i,tones);
            const auto confirmation=propose_positive_pilot({candidate.first_support_tick,candidate.support},
                {candidate.public_first_min,candidate.public_first_max},
                {48,1.,candidate.suggested_carrier_hz,150.,0.,tones,4000.},{},word);
            if(!confirmation)return false;
            require(candidate.public_first_min<=expected_epoch&&expected_epoch<=candidate.public_first_max,
                "FSK acquisition discarded the physical onset with a stronger delayed path");
            return true;
        },[&]{return std::vector{receive_context};});
    std::stop_source cancel;
    cancel.request_stop();
    require(!receiver.consume(input,cancel.get_token())&&!receiver.raw_samples_consumed(),
        "Stopped FSK acquisition consumed input");
    std::size_t total=0;
    while(total<input.size()&&!receiver.acquired())
        total+=receiver.consume(std::span(input).subspan(total,std::min(input.size()-total,std::size_t{919})));
    const auto expected=fixture==Input::matching;
    require(receiver.acquired()==expected,"FSK fresh opening failed or accepted an independent negative control");
    require(bool(receiver.retained_support())==expected,"Unverified startup exposed native handoff state");
    if(fixture==Input::missing_confirmation)
        require(callbacks!=0,"The missing-word test did not nominate an actual opening");
    const auto opening_raw=lead+(fsk::symbol_tick(p.sample_rate,fsk::active_settling_symbols)-skip)/ratio;
    const auto lock_seconds=expected?(total-opening_raw)/capture_rate:0.;
    if(expected)require(lock_seconds>=3.9&&lock_seconds<4.2,
        "FSK acquisition exceeded current opening and independent confirmation geometry");
    std::cout<<"tones="<<tones<<" capture="<<capture_rate<<" proposals="<<callbacks
             <<" matched="<<expected<<" elapsed_from_opening_s="<<lock_seconds
             <<" scratch="<<receiver.workspace_bytes()<<"\n";
}

} // namespace

int main() try {
    for(const auto tones:{2U,4U}) {
        trial(tones,48000,0.,0.,0.,Input::matching);
        trial(tones,44100,95.,17.,1.02,Input::matching);
        trial(tones,48000,0.,0.,0.,Input::wrong_epoch);
        trial(tones,48000,0.,0.,0.,Input::missing_confirmation);
        trial(tones,48000,0.,0.,0.,Input::noise_only);
    }
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
