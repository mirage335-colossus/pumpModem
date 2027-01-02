// Compare every original web sample in a raw saved pass against the full archive decode.
#include "matrix_field_capture.hpp"
#include <iostream>
int main(int argc,char** argv) {
    if(argc!=3)return 2;
    const auto source=matrix_field::read_adpcm(argv[1]);
    const auto dir=std::filesystem::path(argv[2]);
    std::ifstream index(dir/"capture.tsv");
    std::ifstream pcm(dir/"capture.f32le",std::ios::binary);
    std::string header;
    std::size_t seq,first;
    if(!std::getline(index,header)||!(index>>seq>>first)||seq!=0)return 1;
    std::size_t i=first;
    float f;
    while(pcm.read(reinterpret_cast<char*>(&f),sizeof f)) {
        if(i>=source.size() || f!=source[i++]/32768.f)return 1;
    }
    if(!pcm.eof()||pcm.gcount()||i==first)return 1;
    std::cout<<dir.filename()<<" first="<<first<<" exact_pcm_samples="<<i-first<<'\n';
}
