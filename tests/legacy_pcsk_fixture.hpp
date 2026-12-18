#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <vector>

namespace pcsk_fixture {
using Packet=std::array<unsigned char,12>;
constexpr std::int64_t epoch=1797618960000LL;
inline void require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
inline unsigned product(unsigned a,unsigned b) {
    unsigned value=0;
    for(unsigned i=0;i<4;++i) {if(b&(1u<<i))value^=a<<i;}
    for(int i=6;i>=4;--i)if(value&(1u<<i))value^=0x13u<<(i-4);
    return value;
}
inline unsigned power(unsigned value,unsigned n) {
    unsigned out=1;for(unsigned i=0;i<n;++i)out=product(out,value);return out;
}
inline Packet packet(std::int64_t utc,bool corrupt_crc=false,bool corrupt_parity=false,unsigned header=0x60) {
    Packet bytes{0x55,0x55,static_cast<unsigned char>(header)};
    const auto ticks=static_cast<std::uint64_t>((utc-946684800000LL)/3000);
    const auto payload=(std::uint64_t{5}<<37)|(ticks<<7)|(std::uint64_t{1}<<6);
    constexpr std::array<unsigned,5> scramble{10,71,85,77,43};
    for(unsigned i=0;i<5;++i)bytes[3+i]=static_cast<unsigned char>((payload>>(8*(4-i)))^scramble[i]);
    // Solve the six generator-root equations independently, without using
    // the receiver's nibble extraction or CRC implementation.
    std::array<unsigned,9> data{};
    for(unsigned i=0;i<36;++i) {
        const unsigned b=27+i;
        data[i/4]=(data[i/4]<<1)|((bytes[b/8]>>(7-b%8))&1);
    }
    std::array<std::array<unsigned,7>,6> matrix{};
    for(unsigned row=0;row<6;++row) {
        const auto root=power(2,row+1);
        for(unsigned col=0;col<6;++col)matrix[row][col]=power(root,9+col);
        for(unsigned i=0;i<9;++i)matrix[row][6]^=product(data[i],power(root,i));
    }
    for(unsigned col=0;col<6;++col) {
        unsigned pivot=col;while(pivot<6&&!matrix[pivot][col])++pivot;
        require(pivot<6,"Singular reference parity equations");
        std::swap(matrix[pivot],matrix[col]);
        const auto inverse=power(matrix[col][col],14);
        for(auto& x:matrix[col])x=product(x,inverse);
        for(unsigned row=0;row<6;++row)if(row!=col) {
            const auto factor=matrix[row][col];
            for(unsigned k=0;k<7;++k)matrix[row][k]^=product(factor,matrix[col][k]);
        }
    }
    for(unsigned i=0;i<6;++i)bytes[8+i/2]|=static_cast<unsigned char>(matrix[i][6]<<(i%2?0:4));
    unsigned remainder=0;
    for(unsigned i=3;i<8;++i) {
        remainder=(remainder^unsigned(bytes[i]))<<8;
        for(int bit=15;bit>=8;--bit)if(remainder&(1u<<bit))remainder^=0x107u<<(bit-8);
    }
    bytes[11]=static_cast<unsigned char>(remainder);
    if(corrupt_crc)bytes[11]^=1;
    if(corrupt_parity)bytes[9]^=1;
    return bytes;
}
inline std::vector<float> signal(double frequency,double initial,double angle,bool reverse=false,
                          bool crc_bad=false,bool parity_bad=false,bool discontinuous=false,unsigned frames=3,
                          unsigned spacing_seconds=3,unsigned header=0x60) {
    constexpr unsigned lead=2713;
    const auto frame_samples=spacing_seconds*8000;
    std::vector<float> pcm(lead+frames*frame_samples+2000);
    std::vector<Packet> packets;
    for(unsigned frame=0;frame<frames;++frame)
        packets.push_back(packet(epoch+spacing_seconds*1000*frame+(discontinuous&&frame?3000:0),crc_bad,parity_bad,header));
    double phase=initial,mod=0;
    std::mt19937 random(59372);std::normal_distribution<double> noise(0,.001);
    for(std::size_t n=0;n<pcm.size();++n) {
        double target=0;
        if(n>=lead&&n<lead+frames*frame_samples) {
            const auto frame=static_cast<unsigned>((n-lead)/frame_samples),pos=static_cast<unsigned>((n-lead)%frame_samples);
            const auto& data=packets[frame];
            const auto bit=pos/160,within=pos%160;
            const auto value=[&](unsigned b) {
                if(b<16)return (0x680cu>>(15-b))&1;
                if(b<112) {b-=16;return (unsigned(data[b/8])>>(7-b%8))&1;}
                return 1u;
            };
            if(bit<112) {
                const double previous=bit?value(bit-1):1;
                target=previous+(static_cast<double>(value(bit))-previous)*std::min(1.,within/152.);
                target=(target-1)*angle*(reverse?-1:1);
            }
        }
        mod=target;
        pcm[n]=static_cast<float>(.4*std::cos(phase+mod)+noise(random));
        phase+=2*std::numbers::pi*frequency/8000.;
    }
    return pcm;
}
}
