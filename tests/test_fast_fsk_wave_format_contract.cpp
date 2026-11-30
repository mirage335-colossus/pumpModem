#include "datapump/fast/file_transfer.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>

using namespace datapump;
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}

struct TemporaryWave {
    std::filesystem::path directory,path;
    TemporaryWave() {
        const auto name="datapump-fast-fsk-wave-format-"+
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        const auto parent=std::filesystem::temp_directory_path();
        for(unsigned attempt=0;attempt<32;++attempt) {
            const auto candidate=parent/(name+"-"+std::to_string(attempt));
            std::error_code error;
            if(std::filesystem::create_directory(candidate,error)) {
                directory=candidate;path=directory/"empty-48000.wav";return;
            }
            if(error)throw std::runtime_error("Cannot create FSK WAV format fixture directory: "+error.message());
        }
        throw std::runtime_error("Cannot reserve a unique FSK WAV format fixture directory");
    }
    ~TemporaryWave() {
        std::error_code error;
        std::filesystem::remove(path,error);
        std::filesystem::remove(directory,error);
    }
};

void write_empty_wave(const std::filesystem::path& path) {
    std::array<std::uint8_t,44> header{};
    const auto put16=[&](std::size_t offset,std::uint16_t value) {
        for(unsigned i=0;i<2;++i)header[offset+i]=static_cast<std::uint8_t>(value>>(8*i));
    };
    const auto put32=[&](std::size_t offset,std::uint32_t value) {
        for(unsigned i=0;i<4;++i)header[offset+i]=static_cast<std::uint8_t>(value>>(8*i));
    };
    std::copy_n("RIFF",4,header.begin());put32(4,36);
    std::copy_n("WAVEfmt ",8,header.begin()+8);put32(16,16);
    put16(20,1);put16(22,1);put32(24,48000);put32(28,96000);
    put16(32,2);put16(34,16);std::copy_n("data",4,header.begin()+36);
    // The valid PCM container contains no sample or waveform payload.
    std::ofstream output(path,std::ios::binary);
    if(!output)throw std::runtime_error("Cannot open FSK WAV format fixture");
    output.write(reinterpret_cast<const char*>(header.data()),static_cast<std::streamsize>(header.size()));
    output.close();
    if(!output)throw std::runtime_error("Cannot write FSK WAV format fixture");
}

void mismatched_nominal_rate_rejected() {
    TemporaryWave fixture;write_empty_wave(fixture.path);
    check(std::filesystem::file_size(fixture.path)==44,"FSK format fixture unexpectedly contains PCM payload");
    fast::Settings settings;
    settings.profile=fast::capacity_profile(fast::Channel::ssb);
    fast::apply_fsk_mode(settings.profile,"4-31.25spacing_31.25rate-FSK");
    settings.profile.sample_rate=44100;
    std::optional<fast::Snapshot> result;
    unsigned progress_calls=0;
    std::string error;
    try {
        result=fast::receive_wave(settings,fixture.path,[&](const auto&) {++progress_calls;});
    } catch(const Error& caught) {error=caught.what();}
    check(error=="Fast FSK WAV sample rate must match the configured nominal peer rate (expected 44100 Hz, got 48000 Hz)",
          "Mismatched FSK WAV rate did not report its exact nominal-peer diagnostic");
    check(progress_calls==0&&!result,
          "Mismatched FSK WAV rate produced receive progress or a decoded result");
    check(settings.profile.sample_rate==44100,"WAV input changed the configured FSK peer rate");
}
}

int main() try {
    mismatched_nominal_rate_rejected();
    std::cout<<"Fast FSK WAV nominal-rate format contract passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
