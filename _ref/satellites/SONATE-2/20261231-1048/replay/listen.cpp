#include "datapump/modem.hpp"
#include <fstream>
#include <stdexcept>
#include <iostream>
#include <algorithm>
#include <cmath>
using namespace datapump::modem;
int main(int argc,char**argv) try {
 if(argc!=4)throw std::runtime_error("listen source.f32 listen.wav if|fm");
 std::ifstream input(argv[1],std::ios::binary|std::ios::ate);
 auto n=input.tellg();
 if(!input || n<=0 || n%4 || n>600*12000*4)throw std::runtime_error("Invalid projection length");
 std::vector<float> samples(n/4);
 input.seekg(0);
 if(!input.read(reinterpret_cast<char*>(samples.data()),n))throw std::runtime_error("Truncated projection");
 double peak=0,energy=0;
 for(float& s:samples){
    if(std::string_view(argv[3])=="if")s*=.25f;
    peak=std::max(peak,std::abs(double(s)));energy+=double(s)*s;
 }
 if(!(peak>0&&peak<=1.))throw std::runtime_error("Invalid audio level");
 std::ofstream output(argv[2],std::ios::binary);
 write_wav(output,samples,12000);
 output.close();if(!output)throw std::runtime_error("WAV write failed");
 std::ifstream verify(argv[2],std::ios::binary);
 auto got=read_wav(verify);
 if(got.sample_rate!=12000||got.samples.size()!=samples.size())throw std::runtime_error("WAV readback");
 for(size_t i=0;i<got.samples.size();i++)if(std::abs(got.samples[i]-samples[i])>1.f/32768)throw std::runtime_error("WAV quantization");
 std::cout<<argv[2]<<" verified 12k mono PCM16 seconds="<<samples.size()/12000.<<" peak="<<peak<<" rms="<<sqrt(energy/samples.size())<<"\n";
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
