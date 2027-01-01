#include "../../../tests/matrix_field_capture.hpp"
extern "C" { void* fftwf_plan_dft_r2c_1d(int,float*,void*,unsigned); void fftwf_execute(void*); void fftwf_destroy_plan(void*); }
#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <string>
#include <vector>

struct Row { double sec{}; unsigned long long bytes{}; int dial{}; };
struct Eph { double sec{}, rf{}; };
static double median(std::vector<double> v){ auto m=v.begin()+v.size()/2; std::nth_element(v.begin(),m,v.end()); return *m; }
static std::vector<Row> rows(const char* path){ std::ifstream f(path); std::vector<Row> o; Row r; while(f>>r.sec>>r.bytes>>r.dial)o.push_back(r); return o; }
static std::vector<Eph> ephs(const char* path){ std::ifstream f(path);std::vector<Eph> o;double elev,rr; std::ifstream g(path); long long t;double a,b;while(g>>t>>a>>b>>elev>>rr)o.push_back({double(t),b});return o; }
static double interp(const std::vector<Eph>& e,double t){auto it=std::lower_bound(e.begin(),e.end(),t,[](auto& x,double y){return x.sec<y;});if(it==e.begin())return it->rf;if(it==e.end())return e.back().rf;auto p=it-1;return p->rf+(t-p->sec)/(it->sec-p->sec)*(it->rf-p->rf);}
int main(int argc,char**argv){try{
 if(argc!=5){std::cerr<<"usage: ridge audio.adpcm packets.tsv site.orbit label\n";return 2;}
 auto pcm=matrix_field::read_adpcm(argv[1]);auto packet=rows(argv[2]);auto eph=ephs(argv[3]);
 if(pcm.empty()||packet.empty()||eph.size()<2)throw std::runtime_error("empty input");
 std::vector<double> starts; for(auto r:packet){auto sec=double(r.bytes/1009*1001+(r.bytes%1009>8?r.bytes%1009-8:0))*2/48000.; if(r.sec/1000. > packet.front().sec/1000.+4 && r.sec/1000. < packet.front().sec/1000.+50)starts.push_back(r.sec/1000.-sec-.115);}
 if(starts.empty())for(auto r:packet){auto s=double(r.bytes/1009*1001+(r.bytes%1009>8?r.bytes%1009-8:0))*2/48000.;starts.push_back(r.sec/1000.-s-.115);}
 double epoch=median(starts); constexpr int rate=48000,n=24000,half=1200; constexpr double dial=435622000.;
 std::vector<double> win(n);for(int i=0;i<n;++i)win[i]=.5-.5*std::cos(2*3.141592653589793*i/n);
 std::vector<float> in(n);std::vector<std::complex<float>> out(n/2+1);auto plan=fftwf_plan_dft_r2c_1d(n,in.data(),out.data(),64);if(!plan)throw std::runtime_error("FFTW plan");
 double rms=0,peak=0;long clips=0;for(auto x:pcm){double v=x/32768.;rms+=v*v;peak=std::max(peak,std::abs(v));clips+=std::abs(x)>=32767;}
 std::cout<<std::fixed<<std::setprecision(3)<<"site="<<argv[4]<<" decoded_samples="<<pcm.size()<<" seconds="<<double(pcm.size())/rate<<" packet_rows="<<packet.size()<<" UTC_origin="<<epoch<<" rms_dbfs="<<10*log10(std::max(1.e-20,rms/pcm.size()))<<" peak="<<peak<<" clipped="<<clips<<"\n";
 std::cout<<"utc,exp_audio_center_hz,peak_hz,peak_minus_exp_hz,contrast_db,band_rms_dbfs\n";
 for(std::size_t base=0;base+n<=pcm.size();base+=rate/2){double utc=epoch+double(base)/rate;double center=interp(eph,utc)-dial;
  for(int i=0;i<n;++i)in[i]=float(pcm[base+i]/32768.*win[i]);fftwf_execute(plan);
  int lo=std::max(1,int((center-1200)*n/rate)),hi=std::min(n/2,int((center+1200)*n/rate));if(lo>=hi)continue;
  int best=lo;double bp=0,tot=0;std::vector<double> noise;noise.reserve(500);
  for(int k=lo;k<=hi;++k){double p=std::norm(out[k]);tot+=p;if(p>bp)bp=p;}
  int bidx=lo;bp=-1;for(int k=lo;k<=hi;++k){double p=std::norm(out[k]);if(p>bp){bp=p;bidx=k;}}
  for(int k=std::max(1,int((center-5000)*n/rate));k<=std::min(n/2,int((center+5000)*n/rate));++k)if(std::abs(k*double(rate)/n-center)>1600)noise.push_back(std::norm(out[k]));
  double floor=median(noise);double contrast=10*log10(std::max(1e-30,bp)/std::max(1e-30,floor));double band=10*log10(std::max(1e-30,tot/(hi-lo+1)));
  if(utc>1798767106.+491.52)break;
  std::cout<<utc<<','<<center<<','<<bidx*double(rate)/n<<','<<bidx*double(rate)/n-center<<','<<contrast<<','<<band<<'\n';
 }
 fftwf_destroy_plan(plan);
 }catch(const std::exception&e){std::cerr<<"ridge: "<<e.what()<<"\n";return 1;}}
