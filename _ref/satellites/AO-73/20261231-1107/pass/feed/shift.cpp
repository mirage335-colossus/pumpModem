#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <numbers>
#include <string>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {
constexpr unsigned rate=48000;
constexpr int taps=161;
constexpr double nominal_rf=145958000.0;
constexpr double cutoff_hz=4400.0;
std::vector<std::pair<double,double>> orbit;
double shift_hz(double utc) {
 auto it=std::lower_bound(orbit.begin(),orbit.end(),utc,[](const auto& a,double t){return a.first<t;});
 double rr=0;
 if(it==orbit.begin())rr=it->second;
 else if(it==orbit.end())rr=orbit.back().second;
 else {const auto& b=*it;const auto& a=*(it-1);const double f=(utc-a.first)/(b.first-a.first);rr=a.second+f*(b.second-a.second);}
 // The tuner follows the orbital prediction. This residual correction recentres
 // the passband and includes the approximately +1 kHz cold AO-73 shift.
 return 9225.0-rr*nominal_rf/299792.458+1000.0;
}
std::vector<double> lowpass() {
 std::vector<double> h(taps);double sum=0;
 for(int i=0;i<taps;++i) {
  const double x=i-(taps-1)*.5;
  const double sinc=x==0?2*cutoff_hz/rate:
   std::sin(2*std::numbers::pi*cutoff_hz*x/rate)/(std::numbers::pi*x);
  h[i]=sinc*(.54-.46*std::cos(2*std::numbers::pi*i/(taps-1)));sum+=h[i];
 }
 for(auto& v:h)v/=sum;return h;
}
bool write_all(int fd,const std::int16_t* p,std::size_t bytes) {
 const auto* b=reinterpret_cast<const char*>(p);
 while(bytes) {const ssize_t n=::write(fd,b,bytes);if(n<0){if(errno==EINTR)continue;return false;}b+=n;bytes-=static_cast<std::size_t>(n);}
 return true;
}
}
int main(int argc,char**argv) {
 if(argc!=5){std::cerr<<"usage: shift <append-only-48k-s16le> <packet-timestamps.tsv> <orbit.tsv> <output-fifo>\n";return 2;}
 std::signal(SIGPIPE,SIG_IGN);
 {std::ifstream f(argv[3]);std::string line;std::getline(f,line);double t,az,el,range,rr,sun;while(f>>t>>az>>el>>range>>rr>>sun)orbit.emplace_back(t,rr);}
 if(orbit.size()<2){std::cerr<<"orbit table unavailable\n";return 2;}
 const auto h=lowpass();std::array<double,taps> ring{};std::vector<std::int16_t> in(8192),out(8192);
 std::uint64_t offset=0,n=0;int fifo=-1;bool primed=false;double phase=0;
 auto due=std::chrono::steady_clock::now();
 for(;;) {
  std::ifstream file(argv[1],std::ios::binary);if(!file){std::this_thread::sleep_for(std::chrono::milliseconds(100));continue;}
  if(!primed){file.seekg(0,std::ios::end);offset=static_cast<std::uint64_t>(file.tellg());offset-=offset%2;primed=true;}
  file.seekg(static_cast<std::streamoff>(offset));
  file.read(reinterpret_cast<char*>(in.data()),static_cast<std::streamsize>(in.size()*sizeof(std::int16_t)));
  const auto count=static_cast<std::size_t>(file.gcount())/sizeof(std::int16_t);
  if(!count){std::this_thread::sleep_for(std::chrono::milliseconds(5));continue;}
  double stamp_ms=0;std::uint64_t stamp_bytes=0;double dial=0;
  {std::ifstream f(argv[2]);std::uint64_t b;double ms,d;while(f>>ms>>b>>d){if(b>offset)break;stamp_ms=ms;stamp_bytes=b;dial=d;}}
  if(!stamp_bytes){std::this_thread::sleep_for(std::chrono::milliseconds(10));continue;}
  const double block_utc=stamp_ms/1000.0+(static_cast<double>(offset-stamp_bytes)/(rate*2.0));
  offset+=count*sizeof(std::int16_t);
  for(std::size_t k=0;k<count;++k) {
   const double t=block_utc+static_cast<double>(k)/rate;
   ring[n%taps]=2.0*in[k]*std::cos(phase);
   phase=std::remainder(phase+2*std::numbers::pi*shift_hz(t)/rate,2*std::numbers::pi);++n;
   double value=0;for(int j=0;j<taps;++j)value+=h[j]*ring[(n-1-j)%taps];
   out[k]=static_cast<std::int16_t>(std::clamp(std::lrint(value),-32768L,32767L));
  }
  std::size_t sent=0;
  while(sent<count) {
   if(fifo<0){fifo=::open(argv[4],O_WRONLY);if(fifo<0){std::this_thread::sleep_for(std::chrono::milliseconds(100));continue;}}
   if(!write_all(fifo,out.data()+sent,(count-sent)*sizeof(std::int16_t))) {::close(fifo);fifo=-1;sent=0;continue;}
   sent=count;
  }
  due+=std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(count/static_cast<double>(rate)));
  const auto now=std::chrono::steady_clock::now();if(due<now)due=now;
  std::this_thread::sleep_until(due);
 }
}
