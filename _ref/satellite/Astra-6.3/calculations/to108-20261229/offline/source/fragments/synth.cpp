#include <cmath>
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <vector>
#include <string>
constexpr int RATE=48000; constexpr double PI=3.14159265358979323846;
int main(int argc,char**argv)try{
 if(argc<2||argc>4)throw 1;std::string prefix=argv[1];constexpr double origin=1798513000.,dial=145913500.,start=3.;std::vector<double> ts,ds,rf;
 if(argc>=3){std::ifstream f(argv[2]);double t,d,hz;while(f>>t>>d>>hz){ts.push_back(t);ds.push_back(d);rf.push_back(hz);}if(ts.size()<16)throw std::runtime_error("missing reference");}
 else{constexpr double dur=.032;std::mt19937 rng(108);std::uniform_int_distribution<int> bin(-32,30);for(int i=0;i<1760;++i){ts.push_back(i*dur);ds.push_back(dur);rf.push_back(145925000.+bin(rng)*31.25);}}
 const int count=rf.size();std::mt19937 rng(108);std::ofstream ref(prefix+".reference.tsv");for(int i=0;i<count;++i)ref<<std::fixed<<std::setprecision(6)<<ts[i]<<'\t'<<ds[i]<<'\t'<<rf[i]<<'\n';
 const int seconds=int(ts.back()+ds.back()+8.);std::vector<int16_t> samples(seconds*RATE);std::normal_distribution<double> noise(0,700);for(auto&x:samples)x=std::clamp<int>(int(noise(rng)),-32768,32767);
 constexpr double shift=900.;const bool inject=argc<4||std::string(argv[3])!="off";for(int i=0;i<count;++i){double begin=start+ts[i],dur=ds[i],mid=begin+dur*.5;int a=int(begin*RATE),n=int(dur*RATE);double gate=std::fmod(mid+.3,7.);if(!inject||gate>=2.)continue;double hz=rf[i]+shift-dial;for(int k=0;k<n&&a+k<(int)samples.size();++k){double phase=2*PI*hz*k/RATE;int y=int(samples[a+k]+5500*std::sin(phase));samples[a+k]=int16_t(std::clamp(y,-32768,32767));}}
 {std::ofstream pcm(prefix+".s16",std::ios::binary);pcm.write(reinterpret_cast<const char*>(samples.data()),samples.size()*2);}
 {std::ofstream p(prefix+".packets.tsv");p<<"arrival_unix_ms\tbyte_cursor\tcommanded_dial_hz\n"<<std::fixed<<std::setprecision(3)<<origin*1000<<"\t0\t"<<dial<<'\n'<<(origin+seconds+.17)*1000<<'\t'<<samples.size()*2<<'\t'<<dial<<'\n';}
 std::cout<<"data_start="<<origin+start<<" injected_shift_hz="<<(inject?shift:0)<<" active_gate_phase_s=3.7\n";
}catch(...){std::cerr<<"usage: synth PREFIX [reference.tsv] [off]\n";return 1;}
