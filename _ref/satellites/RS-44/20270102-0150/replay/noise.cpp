// Materialize the identical paired input-noise trial for normal GUI Replay pass.
// This never reads the expected message, tone schedule or receiver results.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>

int main(int argc, char** argv) try {
    namespace fs=std::filesystem;
    static_assert(std::endian::native==std::endian::little && sizeof(float)==4);
    if(argc!=4&&argc!=5)throw std::runtime_error("usage: noise input-directory output-directory RMS [gain]");
    const fs::path input=argv[1], output=argv[2];
    const double rms=std::stod(argv[3]);
    const float gain=argc==5?std::stof(argv[4]):1.f;
    if(!(gain>0.f&&gain<=1.f))throw std::runtime_error("invalid gain");
    if(!std::isfinite(rms)||rms<=0||rms>1)throw std::runtime_error("invalid RMS");
    std::ifstream pcm(input/"capture.f32le",std::ios::binary);
    if(!pcm||fs::file_size(input/"capture.f32le")%4||!fs::create_directory(output))
        throw std::runtime_error("invalid input or existing output");
    std::ofstream noisy(output/"capture.f32le",std::ios::binary);
    std::mt19937 engine(44909);
    std::normal_distribution<float> gaussian;
    std::array<float,4096> samples;
    std::uint64_t frames=0,over=0;
    double total=0,noise=0;
    float peak=0;
    while(pcm.read(reinterpret_cast<char*>(samples.data()),sizeof(samples))||pcm.gcount()) {
        auto bytes=pcm.gcount();
        for(std::size_t i=0;i<std::size_t(bytes)/sizeof(float);++i) {
            auto& x=samples[i];
            const float addition=float(rms)*gaussian(engine);
            total+=double(x)*x;
            noise+=double(addition)*addition;
            x+=addition;
            x*=gain;
            if(!std::isfinite(x))throw std::runtime_error("bad PCM");
            peak=std::max(peak,std::abs(x));
            over+=std::abs(x)>1.f;
            ++frames;
        }
        noisy.write(reinterpret_cast<const char*>(samples.data()),bytes);
    }
    noisy.close();
    if(!pcm.eof()||!noisy||!frames||frames*4!=fs::file_size(input/"capture.f32le"))
        throw std::runtime_error("PCM read/write failed");
    for(const auto filename:{"capture.tsv","session.txt"})
        fs::copy_file(input/filename,output/filename);
    std::cout<<std::setprecision(10)<<"samples="<<frames<<" input_rms="<<std::sqrt(total/frames)
             <<" added_rms="<<std::sqrt(noise/frames)<<" gain="<<gain
             <<" peak="<<peak<<" outside_unit_range="<<over<<'\n';
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
