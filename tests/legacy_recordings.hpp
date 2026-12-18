#pragma once
#include "datapump/legacy/modem.hpp"
#include <array>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace legacy_test {
using datapump::legacy::Mode;
inline constexpr std::array<std::pair<Mode,std::string_view>,8> mfsk_profiles{{
    {Mode::olivia8_250,"olivia8-250"},{Mode::olivia16_1000,"olivia16-1000"},
    {Mode::olivia32_1000,"olivia32-1000"},{Mode::contestia4_125,"contestia4-125"},
    {Mode::contestia8_250,"contestia8-250"},{Mode::contestia16_500,"contestia16-500"},
    {Mode::contestia32_1000,"contestia32-1000"},{Mode::contestia64_2000,"contestia64-2000"}
}};

// Both the tuned and automatic receivers use the same independent samples.
// FLDigi captures use scale 32760. The Wikimedia conversion uses full scale.
inline std::vector<float> fixture(std::string_view filename="olivia4-2000-fldigi.s16le",double scale=32760.) {
    const auto path=std::filesystem::path(__FILE__).parent_path()/"fixtures/legacy"/filename;
    std::ifstream file(path,std::ios::binary);
    if(!file)throw std::runtime_error("Missing Legacy recording "+path.string());
    std::vector<float> pcm;
    std::array<unsigned char,2> bytes{};
    while(file.read(reinterpret_cast<char*>(bytes.data()),2)) {
        const unsigned bits=unsigned(bytes[0])|(unsigned(bytes[1])<<8);
        const int value=bits<32768?int(bits):int(bits)-65536;
        pcm.push_back(static_cast<float>(value/scale));
    }
    if(!file.eof()||file.gcount()!=0||pcm.empty())throw std::runtime_error("Incomplete Legacy recording "+path.string());
    return pcm;
}
inline std::vector<float> wikipedia_cw() {
    auto audio=fixture("2022-11-06-40m-cw.s16le",32768.);
    if(audio.size()!=245145)throw std::runtime_error("Independent Wikipedia Morse fixture length changed");
    return audio;
}
}
