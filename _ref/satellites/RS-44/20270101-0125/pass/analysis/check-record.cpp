// Match the GUI's own 48 kHz recording to the exact bridge PCM. No demodulation.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <vector>

int main(int argc,char** argv){
    static_assert(std::endian::native == std::endian::little);
    static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
    if(argc!=3) return 2;
    std::ifstream sent(argv[1],std::ios::binary),saved(argv[2],std::ios::binary);
    auto frames=std::filesystem::file_size(argv[2])/4;
    if(!sent||!saved||frames<48000) return 3;
    std::array<float,48000> source;
    std::array<int16_t,48000> raw;
    // A unique first 50 ms identifies the GUI check-box start within bridge input.
    if(!saved.read(reinterpret_cast<char*>(source.data()),2400*4)) return 4;
    std::vector<int16_t> prefix(std::min<uintmax_t>(std::filesystem::file_size(argv[1])/2,48000*120));
    if(!sent.read(reinterpret_cast<char*>(prefix.data()),prefix.size()*2)) return 5;
    auto locate=[&](auto start){
        return std::search(start,prefix.end(),source.begin(),source.begin()+2400,
            [](int16_t pcm,float value){return pcm/32768.f==value;});
    };
    auto found=locate(prefix.begin());
    if(found==prefix.end()||locate(found+1)!=prefix.end()) return 6;
    const auto pos=found-prefix.begin();
    std::cout<<"First 2400 samples uniquely match bridge frame "<<pos<<" within the first 120 seconds.\n";
    sent.seekg(pos*2); saved.seekg(0);
    for(uintmax_t k=0;k<frames;){
        auto n=std::min<uintmax_t>(frames-k,source.size());
        if(!saved.read(reinterpret_cast<char*>(source.data()),n*4)||
           !sent.read(reinterpret_cast<char*>(raw.data()),n*2)) return 7;
        for(size_t i=0;i<n;++i) if(raw[i]/32768.f!=source[i]){
            std::cout<<"First mismatching frame "<<k+i<<"\n";
            return 8;
        }
        k+=n;
    }
    std::cout<<"All "<<frames<<" GUI frames equal the bridge PCM after the application's int16 / 32768 conversion.\n";
}
