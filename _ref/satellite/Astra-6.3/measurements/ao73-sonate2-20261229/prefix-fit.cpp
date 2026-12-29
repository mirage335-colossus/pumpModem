// Known-prefix diagnostic for the three December 29 OpenWebRX IF recordings.
// Run from the capture directory. This estimates waveform support only.
#include "matrix_field_capture.hpp"
#include <iostream>
#include <string>
#include "datapump/tunnel/symbols.hpp"
#include "search_fft.hpp"
#include "datapump/tunnel/transmit.hpp"
using namespace std;
using Z=complex<float>;
namespace fs=std::filesystem;
constexpr double pi=std::numbers::pi;
namespace fft=datapump::modem::detail::search_fft;
namespace tunnel=datapump::tunnel;
int main(int argc,char** argv) try {
  if(argc!=3)throw runtime_error("expected NY, FW or WV2 and a post-FM tone shift in Hz");
  const string site=argv[1]; const double fit_hz=stod(argv[2]);
  if((site!="NY"&&site!="FW"&&site!="WV2")||!(abs(fit_hz)<=60))
    throw runtime_error("unsupported recording or shift");
  vector<int16_t> raw;
  const bool fw=site=="FW";
  if(fw) {
    raw.resize(fs::file_size("FW-SNif-1.s16")/2);
    if(!ifstream("FW-SNif-1.s16",ios::binary).read(reinterpret_cast<char*>(raw.data()),raw.size()*2))
      throw runtime_error("short S16 recording");
  } else raw=matrix_field::read_adpcm(site+"-SNif-1.adpcm");
  ifstream events("tunnel/live/events.tsv");
  vector<double> times;
  for(string s;getline(events,s);)if(s.find("\tTX_REQUEST\t")!=string::npos)
    times.push_back(stod(s)+(times.empty()?5.78:3.70));
  if(times.size()!=20)throw runtime_error("expected the 20-event capture");
  const double origin=fw?1798539044.653:site=="NY"?1798539170.749:1798539080.225,carrier=fw?12150:site=="NY"?12050:12000;
  constexpr int count=12000,N=16384, L=1350,n=64;
  fft::FloatPlan plan(N);
  array<vector<Z>,2> waves,kernels;
  const auto header=tunnel::payload_sync(25,true).first(17);
  for(int mark:{0,1}) {
    Z phase=1;
    for(auto c:header) {
      const auto word=tunnel::character_baseband(c,mark);
      for(int i=0;i<320;i+=4)waves[mark].push_back(word[i]*phase);
      phase*=word.back()*word.back()*conj(word[318]);
    }
    waves[mark].erase(waves[mark].begin(),waves[mark].begin()+10);
    for(unsigned i=0;i<L;++i)waves[mark][i]*=polar(1.f,float(2*pi*fit_hz*i/12000));
    kernels[mark]=waves[mark];kernels[mark].resize(N);
    fft::fft(kernels[mark],false,plan);
  }
  vector<vector<Z>> suffix;
  for(unsigned count:{17,24}) {
    const auto info=tunnel::payload_sync(25,true).first(count);
    auto x=tunnel::transmit("AB3PI","DP0SNX",info,{true,18,4,pi/2});
    auto y=tunnel::transmit("AB3PI","DP0SNX",info,{true,18,4,0});
    // For this exact repeated prefix the native FCS has no stuffing.
    // Compare its last 48 symbols against the same time in the long pilot.
    if(count==17&&x.size()!=20560)throw runtime_error("gateway fixture changed");
    const auto begin=20560-48*40;
    vector<Z> tail;
    for(unsigned i=0;i<480;i++)tail.push_back(Z{x[begin+4*i],y[begin+4*i]}*polar(1.f,float(2*pi*fit_hz*i/12000)));
    suffix.push_back(tail);
  }
  float taps[129];
  for(int i=-n;i<=n;i++)taps[i+n]=(.54+.46*cos(i*pi/n))*(i==0?6000./48000:sin(2*pi*3000*i/48000)/(pi*i));
  cout<<"cycle,offset,matched_power,lag_s,phase_coherence,polarity,short48,long48,short16,long16\n";
  for(int shift:{0,2})for(size_t k=0;k<times.size();k++) {
    double center=times[k]+shift;
    int base=lround((center-.5-origin)*48000);
    if(base<n||size_t(base+48000+n)>=raw.size())throw runtime_error("missing window");
    vector<Z> iq(48000+2*n),x(N),s;
    for(int j=-n;j<48000+n;j++)iq[j+n]=polar(1.f,float(remainder(-2*pi*carrier*j/48000.,2*pi)))*float(raw.at(base+j));
    vector<double> en(count+1);
    Z prev=0;
    for(int j=0;j<count;j++) {
      Z z=0;
      for(int a=0;a<129;a++)z+=iq[4*j+a]*taps[a];
      x[j]=arg(z*conj(prev));prev=z;en[j+1]=en[j]+norm(x[j]);
    }
    s=x;fft::fft(s,false,plan);
    double best=0;int at=0,state=0;
    for(int mark:{0,1}) {
      auto f=s;
      for(int j=0;j<N;j++)f[j]*=conj(kernels[mark][j]);
      fft::fft(f,true,plan);
      for(int i=0;i+L<=count;i++) {
        double fit=2.*norm(f[i])/(L*(en[i+L]-en[i])+1e-15);
        if(fit>best){best=fit;at=i;state=mark;}
      }
    }
    double incoherent=0;Z total=0;
    for(int i=0;i<L;){
      Z c=0;
      for(int a=i?80:70;a>0;--a,++i)c+=x[at+i]*conj(waves[state][i]);
      total+=c;incoherent+=abs(c);
    }
    const auto measure=[&](int which,int len) {
      const auto end=at+L;
      if(end+len>count)return -1.;
      Z z=0; for(int i=0;i<len;++i)z+=x[end+i]*conj(suffix[which][i]);
      return 2.*norm(z)/(len*(en[end+len]-en[end])+1e-15);
    };
    cout<<k+1<<','<<shift<<','<<best<<','<<at/12000.-.5<<','<<abs(total)/max(incoherent,1e-15)<<','<<state<<','<<measure(0,480)<<','<<measure(1,480)<<','<<measure(0,160)<<','<<measure(1,160)<<'\n';
  }
} catch(const exception& e) {
  cerr<<e.what()<<'\n';return 1;
}
