#include "datapump/legacy/modem.hpp"

#include <array>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace datapump::legacy;
namespace {
void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
std::uint64_t actual(Config config,const std::string& text) {
    Transmitter tx(config,text);
    std::array<float,4093> block{};
    std::uint64_t count=0;
    while(const auto n=tx.read(block))count+=n;
    return count;
}
void match(Mode mode,const std::string& text) {
    const Config config{mode,1500};
    const auto estimate=transmit_samples(config,text);
    const auto observed=actual(config,text);
    if(estimate!=observed) {
        std::cerr<<mode_name(mode)<<" expected "<<estimate<<" emitted "<<observed<<'\n';
        throw std::runtime_error("Transmit sample count mismatch");
    }
}
void rejected(Mode mode,const std::string& text) {
    const Config config{mode,1500};
    bool estimated=false,transmitted=false;
    try {(void)transmit_samples(config,text);}catch(const std::invalid_argument&){estimated=true;}
    try {Transmitter tx(config,text);}catch(const std::invalid_argument&){transmitted=true;}
    check(estimated&&transmitted,"Invalid text was accepted");
}
}
int main() {
    try {
        constexpr Mode modes[]{
            Mode::bpsk31,Mode::bpsk63,Mode::bpsk125,Mode::qpsk31,Mode::qpsk63,Mode::qpsk125,
            Mode::olivia4_2000,Mode::olivia8_250,Mode::olivia16_1000,Mode::olivia32_1000,
            Mode::contestia4_125,Mode::contestia8_250,Mode::contestia16_500,
            Mode::contestia32_1000,Mode::contestia64_2000,Mode::morse
        };
        for(auto mode:modes) {
            match(mode,"CQ TEST 73");
            match(mode,"\n\n\nA  B\n");
        }
        for(auto mode:{Mode::bpsk31,Mode::qpsk125,Mode::olivia8_250})
            match(mode,"\nCaf\xc3\xa9 73\n");
        for(const auto* text:{"E","  ","A "," A  B\n\n","SOS TEST 73","...---..."})
            match(Mode::morse,text);
        for(auto mode:{Mode::ft8,Mode::ft4}) {
            match(mode,"CQ K1ABC FN42");
            match(mode,"HELLO WORLD");
            check(transmit_samples({mode,1500},"CQ K1ABC FN42")==
                (mode==Mode::ft8?101120u:40320u),"FT packet duration changed");
            rejected(mode,"CQ\nTEST");
        }
        for(auto mode:modes) {
            rejected(mode,"");
            rejected(mode,std::string("A\0B",3));
        }
        rejected(Mode::morse,"A\x01");
        rejected(Mode::olivia8_250,"A\x01");
        rejected(Mode::contestia4_125,"A~");
        std::cout<<"Legacy transmit duration matches native waveforms\n";
    }catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
