// Verify the original unpadded exploratory run against the headroom-corrected center.
// The output is for hash comparison only and must never be played on a device.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace fs = std::filesystem;
int main(int argc,char** argv) try {
    if(argc!=3)throw std::runtime_error("verify TRIALS_DIR UNPADDED_F32LE");
    const fs::path root=argv[1],output=argv[2];
    if(fs::exists(output))throw std::runtime_error("refusing to overwrite any file");
    const auto read=[&](const char* trial) {
        const auto path=root/trial/"capture.f32le";
        if(fs::file_size(path)!=7967999*4)throw std::runtime_error("wrong excerpt length");
        std::vector<float> x(7967999);
        std::ifstream in(path,std::ios::binary);
        if(!in.read(reinterpret_cast<char*>(x.data()),x.size()*4))throw std::runtime_error("read error");
        return x;
    };
    const auto background=read("OR-0");
    auto center=read("center");
    float before=0.f, after=0.f, changed=0.f;
    size_t overs=0;
    for(size_t i=0;i<center.size();++i) {
        center[i]*=2.f;
        before=std::max(before,std::abs(background[i]));
        after=std::max(after,std::abs(center[i]));
        if(center[i]!=background[i])changed=std::max(changed,std::abs(center[i]));
        if(std::abs(center[i])>1.f)++overs;
    }
    if(changed>1.f || before!=after)throw std::runtime_error("unexpected change to peak");
    std::ofstream out(output,std::ios::binary);
    out.write(reinterpret_cast<const char*>(center.data()),center.size()*4);
    out.close();if(!out)throw std::runtime_error("write error");
    std::cout<<"background_peak="<<before<<" unpadded_peak="<<after
             <<" changed_peak="<<changed<<" inherited_above_one="<<overs<<'\n';
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
