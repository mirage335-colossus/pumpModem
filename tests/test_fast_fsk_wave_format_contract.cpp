#include "datapump/fast/file_transfer.hpp"
#include "datapump/fast/modem.hpp"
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
                directory=candidate;path=directory/"format-48000.wav";return;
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

void mismatched_nominal_rate_rejected(fast::Channel channel) {
    TemporaryWave fixture;write_empty_wave(fixture.path);
    check(std::filesystem::file_size(fixture.path)==44,"FSK format fixture unexpectedly contains PCM payload");
    fast::Settings settings;
    settings.profile=fast::capacity_profile(channel);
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

void clip_wave(const std::filesystem::path& path,std::uint32_t samples) {
    constexpr std::uint32_t wave_header_bytes=60,data_length_offset=56;
    const auto bytes=2*samples;
    std::filesystem::resize_file(path,wave_header_bytes+bytes);
    std::fstream wave(path,std::ios::in|std::ios::out|std::ios::binary);
    const auto put32=[&](std::size_t offset,std::uint32_t value) {
        std::array<std::uint8_t,4> encoded{};
        for(unsigned i=0;i<encoded.size();++i)encoded[i]=static_cast<std::uint8_t>(value>>(8*i));
        wave.seekp(static_cast<std::streamoff>(offset));
        wave.write(reinterpret_cast<const char*>(encoded.data()),static_cast<std::streamsize>(encoded.size()));
    };
    put32(4,wave_header_bytes-8+bytes);
    put32(data_length_offset,bytes);
    wave.close();
    check(bool(wave),"Could not update the clipped WAV length fields");
}

void continuous_symbol_roundtrip(fast::Channel channel) {
    using namespace fast;
    constexpr std::uint32_t wire_rate=48000;
    constexpr std::uint32_t samples_per_symbol=1536;
    constexpr std::uint32_t startup_symbols=1986,interval_symbols=2816;
    constexpr std::uint32_t closing_symbols=28;
    constexpr std::uint32_t terminal_symbols=192;
    TemporaryWave fixture;
    Settings settings;
    auto& profile=settings.profile;
    profile=capacity_profile(channel);
    apply_fsk_mode(profile,"4-31.25spacing_31.25rate-FSK");
    profile.sample_rate=wire_rate;
    const auto peer_id=profile_id(profile);
    auto alternate_peer=profile;
    alternate_peer.sample_rate=44100;
    check(profile_id(alternate_peer)!=peer_id,"The configured nominal rate did not bind the acoustic FSK peer identity");
    std::size_t intervals=0;
    Receiver native(profile,IntervalSink([&](auto){++intervals;}),{},{},NativeReceiverInput{{
        audio::CaptureTransportKind::fixed_nominal_audio,44100,44100,0,0}});
    check(native.input_sample_rate()==44100&&profile_id(profile)==peer_id&&intervals==0,
        "Alternate native capture rate changed the acoustic FSK peer identity or emitted DATA");
    native.finish();

    const std::string message="fox";
    const auto tx=transmit_text_wave(settings,message,fixture.path);
    check(tx.intervals>0&&end_silence_samples(profile)==7ULL*wire_rate,
        "Acoustic FSK WAV did not retain its post-waveform PCM tail");
    const auto data_end=(startup_symbols+interval_symbols*tx.intervals)*samples_per_symbol;
    const auto terminal_start=data_end+closing_symbols*samples_per_symbol;
    const auto past_end=terminal_start+terminal_symbols*samples_per_symbol;
    const auto wave_end=past_end+end_silence_samples(profile);
    check(transmission_samples(profile,tx.intervals)==past_end&&
          tx.estimated_seconds==static_cast<double>(wave_end)/wire_rate&&
          std::filesystem::file_size(fixture.path)==60+2*wave_end,
        "Acoustic FSK WAV/estimate did not cover DATA, the closing word, terminal and quiet tail");

    // Retain the full terminal with a short causal observation allowance.
    const auto observed_end=past_end+4*samples_per_symbol;
    clip_wave(fixture.path,static_cast<std::uint32_t>(observed_end));
    const auto received=receive_wave(settings,fixture.path);
    // A valid RIFF file can end inside the scheduled terminal. It still
    // carries every DATA symbol and the closing word before that terminal.
    const auto partial_terminal=terminal_start+(terminal_symbols/2)*samples_per_symbol;
    clip_wave(fixture.path,static_cast<std::uint32_t>(partial_terminal));
    const auto pending=receive_wave(settings,fixture.path);
    check(pending.intervals==tx.intervals&&pending.checksum_groups>0&&pending.verified_bytes>0,
        "Cutting the acoustic FSK terminal discarded already verified DATA");
    check(!pending.physical_complete&&!pending.physical_completion_input_tick&&!pending.complete&&!pending.file,
        "Acoustic FSK WAV EOF inside the terminal invented physical completion");
    if(!received.physical_complete||!received.physical_completion_input_tick)
        throw std::runtime_error("Acoustic FSK WAV terminal did not establish prompt completion. "+received.status);
    check(*received.physical_completion_input_tick>=past_end-samples_per_symbol&&
          *received.physical_completion_input_tick<=observed_end,
        "Acoustic FSK WAV completion fell outside the terminal's observed PCM support");
    check(received.complete&&received.file&&std::ranges::equal(received.file->bytes(),message)&&
          received.checksum_groups==pending.checksum_groups,
        "Acoustic FSK WAV roundtrip did not release the exact source");
}
}

int main() try {
    mismatched_nominal_rate_rejected(fast::Channel::ssb);
    mismatched_nominal_rate_rejected(fast::Channel::acoustic_short);
    continuous_symbol_roundtrip(fast::Channel::acoustic_short);
    continuous_symbol_roundtrip(fast::Channel::wire);
    std::cout<<"Fast FSK WAV nominal-rate and active terminal contracts passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
