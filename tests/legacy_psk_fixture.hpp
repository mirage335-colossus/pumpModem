#pragma once
#include "datapump/resampler.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace legacy_test {
// Independent Wikipedia QPSK recording at the original microphone-like
// hardware rate. Conversion uses the application's native capture resampler.
inline std::vector<float> wikipedia_psk(std::size_t chunk=4093) {
    const auto path=std::filesystem::path(__FILE__).parent_path()/"fixtures/legacy/qpsk31-wikipedia-44100.s16le";
    std::ifstream file(path,std::ios::binary);
    if(!file)throw std::runtime_error("Wikipedia QPSK31 fixture is missing");
    std::vector<float> source;
    char bytes[2];
    while(file.read(bytes,2)) {
        const auto word=static_cast<unsigned char>(bytes[0])|(static_cast<unsigned>(static_cast<unsigned char>(bytes[1]))<<8);
        source.push_back(static_cast<float>((word<32768?static_cast<int>(word):static_cast<int>(word)-65536)/32768.));
    }
    if(!file.eof()||file.gcount()!=0||source.size()!=735572)throw std::runtime_error("Wikipedia QPSK31 fixture is truncated");
    datapump::audio::Resampler converter(44100,8000);
    std::vector<float> result,output(977);
    std::size_t position=0;
    while(!converter.finished()) {
        const auto input=std::span<const float>(source).subspan(position,std::min(chunk,source.size()-position));
        const auto progress=converter.process(input,output,position+input.size()==source.size());
        position+=progress.consumed;
        result.insert(result.end(),output.begin(),output.begin()+static_cast<std::ptrdiff_t>(progress.produced));
    }
    return result;
}
}
