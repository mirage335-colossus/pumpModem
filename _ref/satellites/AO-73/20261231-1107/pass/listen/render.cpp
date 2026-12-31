#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <numbers>
#include <vector>
int main(int argc,char** argv) {
 if (argc!=3) return 1;
 std::ifstream f(argv[1],std::ios::binary|std::ios::ate);
 const long size=f.tellg();
 if(size<8000||size%8||size>64000000) return 2;
 std::vector<std::complex<float>> iq(size/8);
 f.seekg(0);if(!f.read((char*)iq.data(),size))return 3;
 std::vector<float> y(iq.size());
 double peak=0;
 for(size_t i=0;i<iq.size();i++){
    const double theta=2*std::numbers::pi*1775*(i%8000)/8000.;
    y[i]=iq[i].real()*std::cos(theta)-iq[i].imag()*std::sin(theta);
    peak=std::max(peak,std::abs(double(y[i])));
 }
 if(!(peak>0))return 4;
 std::ofstream out(argv[2],std::ios::binary);
 auto write=[&](std::uint32_t i,int n=4){for(int k=0;k<n;k++)out.put((i>>(8*k))&255);};
 out<<"RIFF";write(y.size()*2+36);out<<"WAVEfmt ";write(16);write(1,2);write(1,2);write(8000);write(16000);write(2,2);write(16,2);out<<"data";write(2*y.size());
 for(float v:y)write(std::uint16_t(std::lround(v*26000/peak)),2);
 std::cout<<"frames "<<y.size()<<" peak "<<peak<<" scale "<<26000/peak<<"\n";
 return out?0:5;
}
