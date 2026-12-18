#include "datapump/legacy/opera.hpp"
#include "datapump/legacy/lowfer.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using datapump::legacy::OperaDecoder;
namespace {
// PE1NNZ, Opera Protocol Specification p. 5. The published AA1AA symbols
// were also reproduced bit for bit by a separate test vector calculation.
constexpr std::string_view aa=
    "1101101001011001011001101001100101010110010110011010010101100110011001"
    "1010011001010101011001101010100110011010100101101001010110100110100110"
    "1010011001010101100110010101011010100101011010101010101001010110100110"
    "01101010010110011010100110010";
// Independent mixed-radix packing and MSB-first reflected-input CRC-16
// calculation for K3SIW gives packed 0x1f267a and payload 0xf933d4f31d.
constexpr std::string_view siw=
    "1101101010100110100110011001011010100110011010011010100110100110010101"
    "1010011010101010010101101001010101011010010110101001100110100101010110"
    "1010010101101010101010011001010110100101010110100101011001011010100110"
    "01010110101010011010101010101";
static_assert(aa.size()==239&&siw.size()==239);

void check(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
struct Gate {
    OperaDecoder decoder;
    std::vector<std::string> labels;
    double time=1.792;
    void play(std::string_view symbols,double samples_per_chip=64.,double jitter=0.) {
        unsigned tick=0;
        for(unsigned i=0;i<symbols.size();++i) {
            const auto until=std::round((i+1)*samples_per_chip+jitter*std::sin(3.72*i));
            while(tick<until) {
                auto result=decoder.observe(time,symbols[i]=='1');
                if(!result.empty())labels.push_back(std::move(result));
                time+=.128;++tick;
            }
        }
    }
};
void check_frame(std::string_view frame,std::string_view expected) {
    Gate gate;
    gate.play("0000000");gate.play(frame);
    check(gate.labels.size()==1&&gate.labels[0]==expected,"Missing or incorrect Opera-32 callsign");
}
void reject(std::string_view frame,double rate=64.) {
    Gate gate;gate.play(frame,rate);gate.play("0000000");
    check(gate.labels.empty(),"Malformed or unrelated OOK produced an Opera-32 label");
}
void invert_pair(std::string& frame,unsigned word,unsigned column) {
    auto pos=2+2*(word+17*column);
    frame.at(pos)^=1;
    if(pos+1<frame.size())frame[pos+1]^=1;
}
void reception() {
    check_frame(aa,"Opera-32 AA1AA");
    check_frame(siw,"Opera-32 K3SIW");
    // A preceding FSK/CW mark can run directly into the two initial
    // Opera chips. Only the first falling edge is then visible.
    for(unsigned length:{1u,2u,5u}) {
        Gate changeover;
        changeover.play(std::string(length,'1'));changeover.play(siw);
        check(changeover.labels==std::vector<std::string>{"Opera-32 K3SIW"},
              "A preceding mark obscured an intact Opera-32 frame");
    }
    Gate gate;
    gate.play(aa.substr(26));gate.play("0000");
    gate.play(siw,64.013,1.);gate.play("000");gate.play(aa,63.984,1.);gate.play("000");
    check(gate.labels==std::vector<std::string>{"Opera-32 K3SIW","Opera-32 AA1AA"},
          "Arbitrary join, quantized timing or repeat changed the recovered callsigns");
    auto damaged=std::string(aa);
    invert_pair(damaged,5,2);
    check_frame(damaged,"Opera-32 AA1AA");
    invert_pair(damaged,9,3);reject(damaged);
}
void negatives() {
    reject(aa,16.);reject(siw,70.);
    reject(aa.substr(0,222));reject(std::string(500,'1'));
    std::string alternating;
    for(int i=0;i<144;++i)alternating+="10";
    reject(alternating);
    auto invalid=std::string(siw);invalid[55]^=1;reject(invalid);
    // Flip a complete Walsh codeword to another valid one. Manchester and
    // the block code still pass. Only the checksum(s) protect the payload.
    for(unsigned word:{5u,12u,16u}) {
        invalid=siw;
        for(unsigned column:{0u,2u,4u,6u})invert_pair(invalid,word,column);
        reject(invalid);
        reject("11111"+invalid);
    }
    for(bool nan:{false,true}) {
        Gate gate;gate.play(aa.substr(0,120));
        if(nan)gate.decoder.observe(std::numeric_limits<double>::quiet_NaN(),false);
        else gate.time+=.5;
        gate.play(aa.substr(120));check(gate.labels.empty(),"Opera-32 joined a discontinuity");
    }
}
// Two simultaneous synthetic stations. A 16.384 s legal idle run once
// outlasted the shared spectral track, losing AA1AA four times near edges
// of the other beacon. Exercise the actual FFT bank and retention policy.
void audio() {
    constexpr double f1=1111.125,f2=1777.625;
    std::vector<float> first(64000),second(64000);
    for(unsigned i=0;i<first.size();++i) {
        first[i]=static_cast<float>(.34f*std::sin(2*std::numbers::pi*f1*i/8000));
        second[i]=static_cast<float>(.20f*std::sin(2*std::numbers::pi*f2*i/8000));
    }
    unsigned one=0,two=0;
    datapump::legacy::LowferDecoder decoder([&](double hz,std::string_view label) {
        if(!label.starts_with("Opera-32"))return;
        if(label=="Opera-32 AA1AA"&&std::abs(hz-f1)<.2)++one;
        else if(label=="Opera-32 K3SIW"&&std::abs(hz-f2)<.2)++two;
        else throw std::runtime_error("Unexpected Opera-32 station or frequency");
    });
    unsigned random=0x01987125;
    std::array<float,1403> block{};
    for(std::size_t start=0;start<1972*8000;start+=block.size()) {
        for(std::size_t i=0;i<block.size();++i) {
            const auto sample=start+i;
            const auto a=(static_cast<double>(sample)-9871)/(65536*1.00011);
            const auto b=(static_cast<double>(sample)-52390)/(65536*.99987);
            random=random*1664525+1013904223;
            block[i]=.01f*(static_cast<float>(random>>16)/32768-1);
            if(a>=0&&a<239&&aa[static_cast<unsigned>(a)]=='1')block[i]+=first[sample%first.size()];
            // Same-frequency handoff, with one second of silence after a
            // previous carrier three times as strong as the new beacon.
            if(sample<52390-8000)block[i]+=3*second[sample%second.size()];
            if(b>=0&&b<239&&siw[static_cast<unsigned>(b)]=='1')block[i]+=second[sample%second.size()];
        }
        decoder.push(block);
    }
    check(one==1&&two==1,"Shared LowFER bank lost or duplicated an Opera-32 callsign");
}
}
int main() {
    try {reception();negatives();audio();}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
