// Replay the bounded LASARsat observation with the native Legacy Morse receiver.
// This is a conditional matched-tone test, not blind satellite identification.
#include "datapump/legacy/modem.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/places.hpp"
#include "lasarsat-dials.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump;
namespace {
using namespace lasarsat_replay;
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
std::uint32_t little(const unsigned char* p, int n) {
    std::uint32_t x = 0;
    for (int i=0; i<n; ++i) x |= std::uint32_t(p[i]) << (8*i);
    return x;
}
}
int main(int argc, char** argv) try {
    require(argc>=3 && argc<=6, "usage: lasarsat-replay file.wav threshold_dBFS [residual_Hz [early|later [blocks]]]");
    double threshold=std::stod(argv[2]);
    double residual=argc>=4?std::stod(argv[3]):290.;
    const std::string pass=argc>=5?argv[4]:"early";
    require(pass=="early"||pass=="later","unknown pass");
    const std::span<const Dial> dials=pass=="early"?std::span<const Dial>(early):std::span<const Dial>(later);
    const auto start=dials.front().utc;
    const int blocks=argc==6?std::stoi(argv[5]):1;
    require(blocks>=1 && blocks<=10,"choose 1 to 10 blocks of 10 ms");
    std::array<std::complex<double>,10> recent{};
    require(threshold>=-60 && threshold<=-15, "threshold outside replay range");
    std::ifstream in(argv[1],std::ios::binary);
    std::array<unsigned char,44> h{};
    require(bool(in.read(reinterpret_cast<char*>(h.data()),h.size())), "short header");
    require(std::string(reinterpret_cast<char*>(h.data()),4)=="RIFF" &&
            std::string(reinterpret_cast<char*>(h.data()+8),8)=="WAVEfmt " &&
            little(h.data()+16,4)==16 && little(h.data()+20,2)==1 &&
            little(h.data()+22,2)==1 && little(h.data()+24,4)==8000 &&
            little(h.data()+34,2)==16 &&
            std::string(reinterpret_cast<char*>(h.data()+36),4)=="data", "unexpected WAV layout");
    require(little(h.data()+40,4)==400000, "unexpected sample count");
    std::vector<unsigned char> bytes(400000);
    require(bool(in.read(reinterpret_cast<char*>(bytes.data()),bytes.size())), "short audio");
    satellite::Site site{};
    bool found=false;
    for (const auto& place : satellite::satellite_places)
        if (place.name=="Cedar Park TX") {site=place.site; found=true; break;}
    require(found, "public city preset missing");
    satellite::Orbit orbit(line1,line2);
    std::string decoded;
    legacy::Receiver receiver({legacy::Mode::morse,700,1}, [&](std::string_view s) {decoded+=s;});
    double phase=0, outphase=0;
    int hits=0;
    for (int frame=0; frame<2500; ++frame) {
        const double t=start+frame*.01;
        auto dial=dials.front().hz;
        for (const auto& d:dials) if (t>=d.utc) dial=d.hz;
        auto p=orbit.at(t+.005,site);
        require(p.has_value(), "orbit propagation failed");
        const double hz=fc*(1-p->range_rate_km_s/c)+residual-dial;
        std::complex<double> sum{};
        for (int i=0;i<80;++i) {
            auto u=little(bytes.data()+2*(frame*80+i),2);
            auto sample=static_cast<std::int16_t>(u);
            sum+=std::polar(1.,phase)*(2.*sample/(80*32768.));
            phase+=2*std::numbers::pi*hz/8000.;
        }
        phase=std::fmod(phase,2*std::numbers::pi);
        recent[frame%blocks]=sum;
        sum={};
        const int used=std::min(frame+1,blocks);
        for (int n=0;n<used;++n) sum+=recent[n]/double(used);
        const double level=20*std::log10(std::abs(sum)+1e-13);
        if (level>threshold) ++hits;
        const double amplitude=hz>=200&&hz<=2900 ?
            std::clamp(10*(std::abs(sum)-std::pow(10.,threshold/20)),0.,.92) : 0.;
        std::array<float,80> out{};
        for (auto& v:out) {
            v=static_cast<float>(amplitude*std::sin(outphase));
            outphase+=2*std::numbers::pi*700/8000.;
        }
        receiver.push(out);
    }
    std::cout<<"threshold "<<threshold<<" dBFS, gated frames "<<hits<<"\n"<<decoded<<"\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<"\n";
    return 1;
}
