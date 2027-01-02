// Reuse the 2026 field method unchanged on the saved, tracked IF. No receiver code.
#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <random>
#include <sstream>
extern "C" {
using FftPair=float[2];
void* fftwf_plan_dft_1d(int,FftPair*,FftPair*,int,unsigned);
void fftwf_execute(void*);
void fftwf_destroy_plan(void*);
}
namespace fs=std::filesystem;
void require(bool ok,const char* s){if(!ok)throw std::runtime_error(s);}
int main(int argc,char** argv)try{
    using namespace std;
    static_assert(endian::native==endian::little && sizeof(float)==4);
    require(argc==4,"noise AR-1807A-0 AR.orbit.tsv NEW_DIRECTORY");
    const fs::path in=argv[1],out=argv[3];
    require(!fs::exists(out),"output already exists");
    constexpr unsigned pcm_rate=48000;
    constexpr double pi=numbers::pi,target=1798568026.112;
    const auto bytes=fs::file_size(in/"capture.f32le");
    require(bytes==152ULL*pcm_rate*4,"unexpected input duration");
    ifstream audio(in/"capture.f32le",ios::binary);
    vector<float> replay_pcm(bytes/4);
    require(bool(audio.read(reinterpret_cast<char*>(replay_pcm.data()),bytes)),"audio read");
    ifstream map(in/"capture.tsv"),orbit(argv[2]);
    string line;getline(map,line);double source=0,offset=1e6;
    while(getline(map,line)){
        istringstream r(line);int seq,frame,at,count;string utc,junk;
        require(bool(r>>seq>>frame>>utc>>junk>>junk>>junk>>junk>>junk>>at>>count),"timeline");
        if(!seq)source=stod(utc);
        if(at==24*pcm_rate){require(bool(r>>junk>>offset),"missing tracked IF");break;}
    }
    require(llround((target-source)*pcm_rate)==24*pcm_rate&&abs(offset+700.)<.51,"expected tracked Arkansas +24 s");
    getline(orbit,line);vector<pair<double,double>> table;
    while(getline(orbit,line)){
        double t,h,d;
        if(istringstream(line)>>t>>d>>d>>d>>d>>d>>d>>h)table.emplace_back(t,h);
    }
    auto nominal=[&](double utc){
        auto i=lower_bound(table.begin(),table.end(),pair{utc,0.});
        require(i!=table.begin()&&i!=table.end(),"orbit range");
        const auto& [t,h]=*(i-1);
        return lerp(h,i->second,(utc-t)/(i->first-t));
    };
    auto held_dial=[&](long long sample){
        const double model=nominal(source+sample/double(pcm_rate))-100.;
        require(sample==24*pcm_rate&&abs(model-offset-round(model-offset))<.01,"expected held dial");
        return round(model-offset);
    };
    cout<<setprecision(14)<<"source="<<source<<" offset="<<offset<<" target="<<target<<'\n';
#include "noise.inc"
    require(fs::create_directory(out),"creating output");
    for(const auto file:{"session.txt","capture.tsv"})fs::copy_file(in/file,out/file);
    ofstream pcm(out/"capture.f32le",ios::binary);
    pcm.write(reinterpret_cast<char*>(replay_pcm.data()),bytes);
    pcm.close();require(bool(pcm),"audio write");
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
