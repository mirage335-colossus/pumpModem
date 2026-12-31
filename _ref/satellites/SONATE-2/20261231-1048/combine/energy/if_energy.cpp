#include "matrix_field_capture.hpp"
#include "search_fft.hpp"
#include <algorithm>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

using datapump::modem::detail::search_fft::FloatPlan;
using datapump::modem::detail::search_fft::fft;
namespace fs=std::filesystem;
constexpr std::size_t rate=48000, width=24000, nfft=32768;
struct Map { double origin=0, clock=0; std::size_t samples=0; };
Map read_map(const fs::path& path) {
  std::ifstream f(path); std::string line; Map m;
  while(std::getline(f,line)){std::istringstream s(line);std::string k;s>>k;
    if(k=="source_origin_utc")s>>m.origin;
    if(k=="source_clock_hz")s>>m.clock;
    if(k=="source_samples")s>>m.samples;
  }
  if(!(m.origin>0&&m.clock>0&&m.samples))throw std::runtime_error("incomplete map");
  return m;
}
double db(double x){return 10*std::log10(std::max(x,1e-30));}
int main(int argc,char**argv)try {
  if(argc!=5)throw std::runtime_error("usage: if_energy AUDIO CURSOR_MAP START_UTC END_UTC");
  std::vector<std::int16_t> samples;
  const fs::path audio(argv[1]);
  if(audio.extension()==".adpcm")samples=matrix_field::read_adpcm(audio);
  else {
    std::ifstream f(audio,std::ios::binary|std::ios::ate);
    auto bytes=f.tellg();
    if(!f||bytes<0||bytes%2)throw std::runtime_error("bad PCM source");
    samples.resize(std::size_t(bytes)/2);f.seekg(0);
    if(!f.read(reinterpret_cast<char*>(samples.data()),bytes))throw std::runtime_error("short PCM source");
  }
  const auto m=read_map(argv[2]);const double begin=std::stod(argv[3]),end=std::stod(argv[4]);
  if(m.clock!=rate||samples.size()>m.samples)throw std::runtime_error("unexpected source clock or size");
  FloatPlan plan(nfft);
  std::cout<<"utc\tpeak_hz\tpeak_level_db\tcontrast_db\tband_level_db\n"<<std::setprecision(9);
  // One half-second downlink-band observation near the expected packet for
  // each four-second public slot. It is spectral energy only, not a decode.
  for(double t=begin;t+width/double(rate)<=end;t+=4.) {
    const auto at=static_cast<std::size_t>(std::llround((t-m.origin)*rate));
    if(at+width>samples.size())break;
    std::vector<std::complex<float>> spec(nfft);
    for(std::size_t i=0;i<width;++i) {
      const double w=.5-.5*std::cos(2*std::numbers::pi*i/(width-1));
      spec[i]=std::complex<float>(float(samples[at+i]/32768.0*w),0.f);
    }
    fft(spec,false,plan);
    const std::size_t lo=std::size_t(7500.*nfft/rate),hi=std::size_t(16500.*nfft/rate);
    std::size_t peak=lo;double maxp=0.,band=0.,total=0.;
    for(std::size_t k=0;k<nfft/2;++k)total+=std::norm(spec[k]);
    for(std::size_t k=lo;k<=hi;++k) {
      const double p=std::norm(spec[k]);band+=p;
      if(p>maxp){maxp=p;peak=k;}
    }
    std::vector<double> floor;
    for(int d=-60;d<=60;++d)if(std::abs(d)>5){
      auto k=static_cast<std::ptrdiff_t>(peak)+d;
      if(k>=static_cast<std::ptrdiff_t>(lo)&&k<=static_cast<std::ptrdiff_t>(hi))
        floor.push_back(std::norm(spec[std::size_t(k)]));
    }
    std::nth_element(floor.begin(),floor.begin()+floor.size()/2,floor.end());
    const double peak_norm=maxp/(double(width)*width*.25);
    const double band_norm=band/(double(width)*width*.25);
    const double floor_norm=floor[floor.size()/2]/(double(width)*width*.25);
    std::cout<<std::fixed<<std::setprecision(3)<<t<<"\t"<<std::setprecision(2)
      <<peak*double(rate)/nfft<<"\t"<<db(peak_norm)<<"\t"<<db(maxp/std::max(1e-30,floor[floor.size()/2]))
      <<"\t"<<db(band_norm)<<"\n";
  }
} catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
