#include "../../../tests/matrix_field_capture.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

using C = std::complex<float>;
extern "C" {
void* fftwf_plan_dft_1d(int, C*, C*, int, unsigned);
void fftwf_execute(void*);
void fftwf_destroy_plan(void*);
}
namespace fs = std::filesystem;
constexpr double rate=48000.0, dial_hz=435622000.0, output_center_hz=1650.0;
constexpr std::size_t fft_n=16384, step_n=8192, pad_n=(fft_n-step_n)/2;
struct O { double t, channel; };
struct P { double ms; std::uint64_t bytes; double dial; };
struct Biquad {
 double b0,b1,b2,a1,a2,z1=0,z2=0;
 double run(double x) { const double y=b0*x+z1; z1=b1*x-a1*y+z2; z2=b2*x-a2*y; return y; }
};
Biquad butter(bool high,double f,double q) {
 const double w=2*std::numbers::pi*f/rate, c=std::cos(w), s=std::sin(w), a=s/(2*q);
 double b0,b1,b2;
 if(high){b0=(1+c)/2;b1=-(1+c);b2=(1+c)/2;}
 else {b0=(1-c)/2;b1=1-c;b2=(1-c)/2;}
 const double a0=1+a;
 return {b0/a0,b1/a0,b2/a0,(-2*c)/a0,(1-a)/a0};
}
std::vector<O> read_orbit(const fs::path& p){
 std::ifstream f(p); if(!f)throw std::runtime_error("cannot open orbit table");
 std::vector<O> v; O o; double beacon,elev,rr;
 while(f>>o.t>>beacon>>o.channel>>elev>>rr)v.push_back(o);
 if(v.size()<2)throw std::runtime_error("orbit table has too few rows");
 for(std::size_t i=1;i<v.size();++i)if(v[i].t<=v[i-1].t)throw std::runtime_error("orbit times not increasing");
 return v;
}
double channel_at(const std::vector<O>& o,double t){
 const double x=t-o.front().t;
 if(x<0||x>=o.size()-1)throw std::runtime_error("source UTC outside orbit coverage");
 const auto i=static_cast<std::size_t>(x); const double a=x-i;
 return o[i].channel+(o[i+1].channel-o[i].channel)*a;
}
std::vector<P> read_packets(const fs::path& p){
 std::ifstream f(p); if(!f)throw std::runtime_error("cannot open packet map");
 std::vector<P> v; P x;
 while(f>>x.ms>>x.bytes>>x.dial){if(x.dial!=dial_hz)throw std::runtime_error("capture dial changed from 435622000 Hz");v.push_back(x);}
 if(v.size()<100)throw std::runtime_error("packet map has fewer than 100 rows");
 for(std::size_t i=1;i<v.size();++i)if(v[i].bytes<v[i-1].bytes)throw std::runtime_error("packet cursor decreased; split recording at reconnect");
 return v;
}
double frames_for_bytes(std::uint64_t b){return static_cast<double>((b/1009*1001+(b%1009>8?b%1009-8:0))*2);}
double first_sample(const std::vector<P>& p,double lag,double& p01,double& p99,double& max_gap,std::size_t& big_gaps){
 std::vector<double> est; est.reserve(p.size()); max_gap=0;big_gaps=0;
 for(std::size_t i=0;i<p.size();++i){
  const double utc=p[i].ms*.001, frames=frames_for_bytes(p[i].bytes);
  if(i&&utc>p[i-1].ms*.001){const double gap=utc-p[i-1].ms*.001;max_gap=std::max(max_gap,gap);if(gap>.5)++big_gaps;}
  if(utc>=p.front().ms*.001+4&&utc<p.front().ms*.001+50)est.push_back(utc-frames/rate);
 }
 if(est.size()<20)throw std::runtime_error("insufficient early packet clock evidence");
 std::sort(est.begin(),est.end());p01=est[est.size()/100];p99=est[est.size()*99/100];
 return p01-lag;
}
void u32(std::ostream& f,std::uint32_t v){for(int i=0;i<4;++i)f.put(static_cast<char>(v>>(8*i)));}
void u16(std::ostream& f,std::uint16_t v){f.put(static_cast<char>(v));f.put(static_cast<char>(v>>8));}
void wav_header(std::ostream& f,std::uint32_t samples){
 f.write("RIFF",4);u32(f,36+samples*2);f.write("WAVEfmt ",8);u32(f,16);u16(f,1);u16(f,1);u32(f,48000);u32(f,96000);u16(f,2);u16(f,16);f.write("data",4);u32(f,samples*2);
}
int main(int argc,char**argv){
 try{
  if(argc<5){std::cerr<<"usage: rs44_audio CAPTURE.adpcm PACKETS.tsv SITE.orbit OUTPUT.wav [--residual-hz HZ] [--packet-lag-ms MS] [--gain G] [--prefix-bytes N] [--begin-utc T] [--end-utc T]\n";return 2;}
  const fs::path capture=argv[1], packets_path=argv[2], orbit_path=argv[3], out_path=argv[4];
  double residual=0,lag=.170,gain=1.,begin=0.,end=0.,notch=0.;std::size_t prefix=0;
  for(int i=5;i<argc;i+=2){if(i+1>=argc)throw std::runtime_error("option is missing its value");std::string k=argv[i];double x=std::stod(argv[i+1]);
   if(k=="--notch-hz"){if(!(x>=60. && x<=23940.))throw std::runtime_error("notch outside usable audio");notch=x;continue;}
   if(k=="--begin-utc")begin=x;else if(k=="--end-utc")end=x;else if(k=="--residual-hz")residual=x;else if(k=="--packet-lag-ms")lag=x/1000.;else if(k=="--gain")gain=x;else if(k=="--prefix-bytes")prefix=static_cast<std::size_t>(x);else throw std::runtime_error("unknown option "+k);
  }
  if(!(std::isfinite(residual)&&std::isfinite(lag)&&lag>=0&&lag<2&&std::isfinite(gain)&&gain>0&&gain<=100))throw std::runtime_error("invalid residual, packet lag or gain");
  const auto packets=read_packets(packets_path);const auto orbit=read_orbit(orbit_path);
  double p01,p99,max_gap;std::size_t big_gaps;
  double t0=first_sample(packets,lag,p01,p99,max_gap,big_gaps);
  auto audio=matrix_field::read_adpcm(capture,prefix);
  auto at_sample=[&](double t){return std::size_t(std::clamp(std::round((t-t0)*rate),0.,double(audio.size())));};
  const size_t lower=begin?at_sample(begin):0, upper=end?at_sample(end):audio.size();
  if(lower>=upper)throw std::runtime_error("empty UTC selection");
  audio.resize(upper);
  if(lower>0){audio.erase(audio.begin(),audio.begin()+lower);t0+=lower/rate;}
  if(audio.size()<fft_n)throw std::runtime_error("decoded capture is shorter than one 16384-sample analysis window");
  std::size_t in_clip=0;int in_peak=0;for(auto s:audio){in_peak=std::max(in_peak,std::abs(static_cast<int>(s)));if(s==INT16_MIN||s==INT16_MAX)++in_clip;}
  std::vector<C> spec(fft_n);auto fw=fftwf_plan_dft_1d(fft_n,spec.data(),spec.data(),-1,64);auto bw=fftwf_plan_dft_1d(fft_n,spec.data(),spec.data(),1,64);
  if(!fw||!bw)throw std::runtime_error("FFTW plan failed");
  std::array<Biquad,4> filt{butter(true,300,0.541196100146197),butter(true,300,1.30656296487638),butter(false,3100,0.541196100146197),butter(false,3100,1.30656296487638)};
  std::ofstream out(out_path,std::ios::binary|std::ios::trunc);if(!out)throw std::runtime_error("cannot create WAV");out.write("RIFF",4);std::array<char,40> placeholder{};out.write(placeholder.data(),placeholder.size());
  double phase=0;std::size_t output_samples=0;int out_peak=0;std::size_t out_clip=0;const double two_pi=2*std::numbers::pi;
  for(std::size_t base=0;base<audio.size();base+=step_n){
   if(base>=audio.size())break;
   for(std::size_t j=0;j<fft_n;++j){const long long idx=static_cast<long long>(base)-static_cast<long long>(pad_n)+j;spec[j]=C(idx<0||idx>=static_cast<long long>(audio.size())?0.f:audio[static_cast<std::size_t>(idx)],0.f);}
   fftwf_execute(fw);for(std::size_t k=1;k<fft_n/2;++k)spec[k]*=2.f;
   if(notch>0){
    // Optional, fixed in the original SDR band. Independent of the tone sequence.
    for(std::size_t k=1;k<fft_n/2;++k){
     const double d=std::abs(k*rate/fft_n-notch);
     if(d<=20.)spec[k]={};
     else if(d<60.)spec[k]*=float(.5-.5*std::cos(std::numbers::pi*(d-20.)/40.));
    }
   }
   std::fill(spec.begin()+fft_n/2+1,spec.end(),C{});fftwf_execute(bw);
   const std::size_t count=std::min(step_n,audio.size()-base);
   std::vector<std::int16_t> block(count);
   for(std::size_t j=0;j<count;++j){
    const double utc=t0+static_cast<double>(base+j)/rate;
    const double pred_audio=channel_at(orbit,utc)-dial_hz;
    const double delta=two_pi*(output_center_hz-pred_audio-residual)/rate;
    const C z=spec[pad_n+j]/static_cast<float>(fft_n);
    const double y=(z.real()*std::cos(phase)-z.imag()*std::sin(phase))*gain;
    phase=std::remainder(phase+delta,two_pi);
    double filtered=y;for(auto& q:filt)filtered=q.run(filtered);
    if(!std::isfinite(filtered))throw std::runtime_error("nonfinite filtered audio");
    const double clipped=std::clamp(filtered,-32768.,32767.);if(clipped!=filtered)++out_clip;
    const auto s=static_cast<std::int16_t>(std::lrint(clipped));out_peak=std::max(out_peak,std::abs(static_cast<int>(s)));block[j]=s;
   }
   out.write(reinterpret_cast<const char*>(block.data()),static_cast<std::streamsize>(block.size()*2));if(!out)throw std::runtime_error("WAV data write failed");output_samples+=count;
  }
  fftwf_destroy_plan(fw);fftwf_destroy_plan(bw);
  if(output_samples>UINT32_MAX/2)throw std::runtime_error("WAV exceeds RIFF 32-bit size limit");
  out.seekp(0);out.write("RIFF",4);u32(out,36+output_samples*2);out.write("WAVEfmt ",8);u32(out,16);u16(out,1);u16(out,1);u32(out,48000);u32(out,96000);u16(out,2);u16(out,16);out.write("data",4);u32(out,output_samples*2);out.close();
  std::ofstream report(out_path.string()+".txt");
  report<<std::fixed<<std::setprecision(6)
   <<"Source "<<capture.string()<<"\nPacket map "<<packets_path.string()<<"\nOrbit table "<<orbit_path.string()<<"\n"
   <<"Dial Hz "<<static_cast<long long>(dial_hz)<<"\nOrbit column 3, linearly interpolated, then mixed to 1650 Hz\n"
   <<"Measured residual Hz "<<residual<<" (added to predicted RF center; positive means received center above the prediction)\n"
   <<"Packet lag assumption ms "<<lag*1000<<"\nFirst sample UTC Unix seconds "<<t0<<"\n"
   <<"Packet-clock p01 UTC "<<p01<<" p99 UTC "<<p99<<" spread s "<<(p99-p01)<<"\n"
   <<"Largest packet callback interval s "<<max_gap<<" intervals >0.5 s "<<big_gaps<<" (arrival gaps do not prove missing RF samples)\n"
   <<"Samples "<<output_samples<<" duration s "<<(output_samples/rate)<<" last sample UTC Unix seconds "<<(t0+output_samples/rate-1/rate)<<" output gain "<<gain<<"\n"
   <<"Input peak "<<in_peak<<" input endpoint clips "<<in_clip<<" output peak "<<out_peak<<" output clips "<<out_clip<<"\n"
   <<"Band shaping: fourth-order Butterworth high-pass 300 Hz and low-pass 3100 Hz; audio center target 1650 Hz\n";
  if(notch>0)report<<"Experimental fixed SDR input notch, Hz "<<notch<<" half-width 20 Hz and cosine transition to 60 Hz\n";
  std::cout<<"Wrote "<<out_path<<" first_sample_utc="<<std::fixed<<std::setprecision(3)<<t0<<" duration_s="<<output_samples/rate<<" residual_hz="<<residual<<" output_clips="<<out_clip<<"\n";
  return 0;
 }catch(const std::exception&e){std::cerr<<"rs44_audio: "<<e.what()<<"\n";return 1;}
}
