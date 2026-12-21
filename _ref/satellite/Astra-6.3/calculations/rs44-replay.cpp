// Replay the retained RS-44 candidate slot through the native detector.
// The slope is virtual USB audio Hz/s, supplied by the caller.
#include "datapump/satellite/detector.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <vector>

using namespace datapump::satellite;
int main(int argc,char** argv) try {
    const bool warp=argc==4 && std::string(argv[1])=="--warp";
    if(argc!=3 && !warp) throw std::runtime_error(
        "usage: rs44-replay file.wav slope_Hz_per_s | --warp file.wav output.wav");
    const double slope=warp?-15.:std::stod(argv[2]);
    std::ifstream in(argv[warp?2:1],std::ios::binary);
    std::array<unsigned char,44> header{};
    auto le=[](const unsigned char* p,int n) {
        std::uint32_t x=0;
        for(int i=0;i<n;++i)x|=std::uint32_t(p[i])<<(8*i);
        return x;
    };
    if(!in.read(reinterpret_cast<char*>(header.data()),header.size()) ||
       std::string(reinterpret_cast<char*>(header.data()),4)!="RIFF" ||
       std::string(reinterpret_cast<char*>(header.data()+8),8)!="WAVEfmt " ||
       le(header.data()+16,4)!=16 || le(header.data()+20,2)!=1 ||
       le(header.data()+22,2)!=1 || le(header.data()+24,4)!=12000 ||
       le(header.data()+34,2)!=16 ||
       std::string(reinterpret_cast<char*>(header.data()+36),4)!="data" ||
       le(header.data()+40,4)!=180000) throw std::runtime_error("unexpected WAV");
    std::vector<unsigned char> pcm(180000);
    if(!in.read(reinterpret_cast<char*>(pcm.data()),pcm.size()))
        throw std::runtime_error("short WAV");
    if(warp) {
        // Quadrature Hilbert approximation and a linear-frequency correction.
        // Preserve the original time and frequency at the 3.75 s midpoint.
        constexpr double pi=std::numbers::pi;
        std::ofstream out(argv[3],std::ios::binary);
        out.write(reinterpret_cast<const char*>(header.data()),header.size());
        auto sample=[&](int k)->double {
            if(k<0||k>=90000)return 0;
            return static_cast<std::int16_t>(le(pcm.data()+2*k,2));
        };
        for(int k=0;k<90000;++k) {
            double q=0;
            for(int m=-63;m<=63;++m)
                if(m && std::abs(m)%2==1)
                    q+=sample(k-m)*2/(pi*m)*(.5+.5*std::cos(pi*m/64));
            const double t=k/12000.-3.75, phase=-pi*slope*t*t;
            const auto v=static_cast<std::int16_t>(std::clamp(
                std::lround(sample(k)*std::cos(phase)-q*std::sin(phase)),-32768L,32767L));
            const unsigned char b[]{static_cast<unsigned char>(v),
                                    static_cast<unsigned char>(std::uint16_t(v)>>8)};
            out.write(reinterpret_cast<const char*>(b),2);
        }
        if(!out)throw std::runtime_error("cannot write corrected WAV");
        return 0;
    }
    std::cout<<std::fixed<<std::setprecision(3);
    Detector detector;
    int count=0;
    for(int block=0;block<15;++block) {
        std::array<float,6000> samples{};
        for(int i=0;i<6000;++i) {
            auto u=le(pcm.data()+2*(block*6000+i),2);
            samples[i]=static_cast<std::int16_t>(u)/32768.f;
        }
        for(auto d:detector.push(samples,12000,1797828480.+block*.5,slope)) {
            if(d.kind!=Detection::ft4 || !d.qth) continue;
            ++count;
            std::cout<<"FT4 midpoint "<<d.utc<<" audio "<<d.audio_hz
                     <<" grid center "<<d.qth->latitude_deg<<" "
                     <<d.qth->longitude_deg<<"\n";
        }
    }
    std::cout<<"slope "<<slope<<" Hz/s, FT4 grid events "<<count<<"\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<"\n";
    return 1;
}
