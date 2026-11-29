#include "datapump/audio.hpp"
#include "datapump/resampler.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

// Pure finite-support checks: no filter table construction, waveform or PCM.
// Independent analytical witnesses identify the allowed endpoints attaining
// each directional maximum. TX and RX may choose DIFFERENT hardware rates.
// The unchanged 49/Fs source-clock and 3/Fs cubic support are outside this
// native-audio helper and must still be added by its modem caller.
int main() {
    using datapump::audio::native_roundtrip_filter_halo_samples;
    struct Case {
        std::uint32_t logical,tx_floor,rx_floor,tx_hardware,rx_hardware;
        double tx_seconds,rx_seconds;
        std::uint64_t expected_samples;
    };
    constexpr std::array cases{
        Case{48000,0,0,8000,8000,73./48000+193./32000,49./8000,658},
        Case{48000,16000,16000,16000,16000,145./48000,49./16000,293},
        Case{48000,16001,16001,22050,22050,106./48000,49./22050,214},
        Case{48000,44100,44100,44100,384000,54./48000,97./384000+193./192000,115},
        Case{48000,44101,44101,48000,384000,49./48000,97./384000+193./192000,110},
        Case{48000,48000,48000,48000,384000,49./48000,97./384000+193./192000,110},
        Case{44100,0,0,8000,8000,68./44100+193./32000,49./8000,606},
        Case{44100,16000,16000,16000,16000,134./44100,49./16000,270},
        Case{44100,44100,44100,44100,192000,49./44100,54./192000+193./176400,110},
        Case{44100,48000,48000,48000,192000,49./44100,54./192000+193./176400,110},
        Case{384000,384000,384000,384000,384000,49./384000,49./384000,99},
        Case{48000,44100,48000,44100,384000,54./48000,97./384000+193./192000,115},
        Case{48000,48000,44100,48000,384000,49./48000,97./384000+193./192000,110},
        Case{48000,0,44100,8000,384000,73./48000+193./32000,97./384000+193./192000,424},
        Case{48000,44100,0,44100,8000,54./48000,49./8000,349}};
    std::size_t assertions=0;
    const auto require=[&](bool condition,const char* reason) {
        if(!condition)throw std::runtime_error(reason);
        ++assertions;
    };
    try {
        for(const auto& test:cases) {
            const auto analytical=static_cast<std::uint64_t>(std::ceil(
                test.logical*(test.tx_seconds+test.rx_seconds)/(.999*.999)));
            require(analytical==test.expected_samples,"analytical support witness changed");
            const auto actual=native_roundtrip_filter_halo_samples(test.logical,test.tx_floor,test.rx_floor);
            require(actual==test.expected_samples,"native candidate-set halo differs from analytical bound");
            if(test.tx_floor==test.rx_floor)
                require(actual==native_roundtrip_filter_halo_samples(test.logical,test.tx_floor),
                    "same-floor overload changed its candidate-set bound");
            std::cout<<"logical_hz="<<test.logical<<" tx_minimum_hardware_hz="<<test.tx_floor
                <<" rx_minimum_hardware_hz="<<test.rx_floor
                <<" maximum_tx_hardware_hz="<<test.tx_hardware<<" maximum_rx_hardware_hz="<<test.rx_hardware
                <<" expected_halo_samples="<<test.expected_samples<<" actual_halo_samples="<<actual<<'\n';
        }
        for(const auto logical:{44100u,48000u})
            require(native_roundtrip_filter_halo_samples(logical)==native_roundtrip_filter_halo_samples(logical,0),
                "default halo no longer preserves the unrestricted candidate set");
        bool rejected=false;
        try {(void)native_roundtrip_filter_halo_samples(48000,400000);}
        catch(const datapump::Error&) {rejected=true;}
        require(rejected,"empty hardware candidate set was silently admitted");
        rejected=false;
        try {(void)native_roundtrip_filter_halo_samples(48000,44100,400000);}
        catch(const datapump::Error&) {rejected=true;}
        require(rejected,"empty independent capture candidate set was silently admitted");
        rejected=false;
        try {(void)native_roundtrip_filter_halo_samples(63,44100);}
        catch(const datapump::Error&) {rejected=true;}
        require(rejected,"invalid logical rate was silently admitted");
        require(datapump::audio::Resampler::source_support_seconds(48000,48000,true)==49./48000,
            "synthetic affine source support changed");
        std::cout<<"passed_assertions="<<assertions<<" PCM_calls=0\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<"failed_after_assertions="<<assertions<<" error="<<error.what()<<'\n';
        return 1;
    }
}
