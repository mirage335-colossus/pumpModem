#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>
#include <fstream>
#include <iostream>
#include <cstdint>
extern "C" {
struct SRC_DATA { const float *data_in; float *data_out; long input_frames,output_frames,input_frames_used,output_frames_gen; int end_of_input; double src_ratio; };
int src_simple(SRC_DATA*,int,int);
}
int main(int argc,char**argv){
 if(argc!=2)return 1;
 std::ifstream in(argv[1],std::ios::ate|std::ios::binary);
 long n=in.tellg()/8;if(n<2300000||n>4300000)return 2;
 std::vector<float> base(n),pass(6*n);
 in.seekg(0);std::complex<float> z;
 for(long i=0;i<n;i++){if(!in.read((char*)&z,8))return 3;
   double phase=2*std::numbers::pi*1775*(i%8000)/8000.;
   base[i]=z.real()*std::cos(phase)-z.imag()*std::sin(phase);
 }
 SRC_DATA s{base.data(),pass.data(),n,n*6,0,0,1,6.0};
 if(src_simple(&s,2,1)||s.output_frames_gen!=6*n)return 4;
 float peak=0;for(auto x:pass)peak=std::max(peak,std::abs(x));
 if(peak<=0||!std::isfinite(peak))return 5;
 std::ofstream out("receiver.s16",std::ios::binary);
 for(auto x:pass){std::int16_t v=std::lround(x*26000/peak);out.write((char*)&v,2);}
 std::cout<<n<<" frames, 8000 IQ to "<<s.output_frames_gen<<" mono at 48000. Duration "<<n/8000.<<" s. Peak "<<peak<<std::endl;
 return out?0:6;
}
