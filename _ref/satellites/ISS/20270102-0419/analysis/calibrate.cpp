// Instrument check only. This is a prescribed positive sideband plus white noise,
// with no radio, FM, satellite, message acquisition or receiver simulation.
#include <array>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <random>
#include <numbers>
#include <sstream>
#include <vector>
using namespace std;
int main(int argc,char**argv)try{
 if(argc!=3)throw runtime_error("calibrate tones.tsv output-prefix");
 string prefix=argv[2],line;
 ifstream ref(argv[1]);vector<double> hz;
 while(getline(ref,line)){double a,b,h;if(istringstream(line)>>a>>b>>h)hz.push_back(h);}
 if(hz.size()!=640)throw runtime_error("expected 640 positions");
 ofstream pcm(prefix+".s16",ios::binary),map(prefix+".tsv"),orbit(prefix+".orbit");
 constexpr int rate=48000;
 constexpr double rms=.06,signal_snr=7.,delay=-.125,residual=325.;
 double amp=rms*sqrt(2*112.5/(rate/2)*pow(10.,signal_snr/10));
 mt19937 gen(25544);normal_distribution<float> noise;
 double phase=0;
 for(int t=0;t<45;++t)orbit<<1000+t<<" 437805100 437806000 10 0\n";
 for(int i=0;i<40*rate;++i){
  double t=i/double(rate)-8-delay;
  double v=rms*noise(gen);
  if(t>=0&&t<20.48){
   phase+=2*numbers::pi*(8000+residual+hz.at(size_t(t/.032)))/rate;
   v+=amp*cos(phase);
  }
  if(abs(v)>=1)throw runtime_error("calibration clipping");
  int16_t sample=lround(v*32768.);
  pcm.write(reinterpret_cast<char*>(&sample),2);
  if((i+1)%960==0)map<<1000170+(i+1)/48<<'\t'<<(i+1)*2<<"\t437798000\n";
 }
}catch(const exception&){return 1;}
