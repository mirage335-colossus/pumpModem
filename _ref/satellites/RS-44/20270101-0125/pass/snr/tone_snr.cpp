#include "matrix_field_capture.hpp"
#include <complex>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <numeric>
#include <random>
#include <limits>
extern "C" { void* fftwf_plan_dft_r2c_1d(int,float*,void*,unsigned); void fftwf_execute(void*); void fftwf_destroy_plan(void*); }
using namespace std;
constexpr int rate=48000,nfft=12000,hop=6000,bins=nfft/2+1;
constexpr double df=4.,support=.25, bandwidth=20.,tiny=1e-30;
struct Tone {double a,b,hz,amp;};
struct Eph {double t,rf,el;};
struct Packet {double t;unsigned long long bytes;double dial;};
struct Frame {double t,model;size_t sample;bool valid;vector<float>p,ps;};
vector<Tone> read_tones(string path){ifstream f(path);string line;vector<Tone>out;while(getline(f,line)){if(line.empty()||line[0]=='#')continue;replace(line.begin(),line.end(),',',' ');istringstream row(line);Tone t{};if(row>>t.a>>t.b>>t.hz>>t.amp){if(t.a<0||t.b<=t.a||t.amp<0)throw runtime_error("invalid reference");out.push_back(t);}}if(out.empty())throw runtime_error("no reference rows");return out;}
vector<Eph> read_eph(string path){ifstream f(path);vector<Eph>o;double t,a,rf,el,rr;while(f>>t>>a>>rf>>el>>rr)o.push_back({t,rf,el});if(o.size()<2)throw runtime_error("orbit empty");return o;}
double rf_at(const vector<Eph>& e,double t){auto it=lower_bound(e.begin(),e.end(),t,[](const Eph&a,double b){return a.t<b;});if(it==e.begin()||it==e.end())throw runtime_error("audio beyond orbit");auto p=it-1;return lerp(p->rf,it->rf,(t-p->t)/(it->t-p->t));}
size_t decoded(unsigned long long b){return (b/1009*1001+(b%1009>8?b%1009-8:0))*2;}
double quantile(vector<double>a,double q){if(a.empty())throw runtime_error("empty quantile");auto i=a.begin()+min(a.size()-1,size_t(q*a.size()));nth_element(a.begin(),i,a.end());return *i;}
int tone_at(const vector<Tone>& ref,double t){auto i=upper_bound(ref.begin(),ref.end(),t,[](double a,const Tone&b){return a<b.a;});if(i==ref.begin())return -1;--i;return t>=i->a&&t<i->b?int(i-ref.begin()):-1;}
float at(const vector<float>&p,double hz){double j=hz/df;if(j<1||j>=bins-2)return nanf("");int i=int(j);return lerp(p[i],p[i+1],float(j-i));}
// Five midpoint samples on the 4 Hz FFT grid approximate a 20 Hz aperture.
double band(const Frame&f,double hz){double s=0;for(int k=-2;k<=2;++k){double x=at(f.p,hz+k*df);if(!isfinite(x))return nan("");s+=x;}return s;}
double aperture48(const Frame&f,double hz){double sum=0;for(double d=-22;d<=22;d+=4){double v=at(f.p,hz+d);if(!isfinite(v))return nan("");sum+=v;}return sum;}
double flank(const Frame&f,double hz,int side){double s=0;int k=0;for(double d:{64.,88.,112.,136.}){double x=band(f,hz+side*d);if(!isfinite(x))return nan("");s+=x;++k;}return s/k;}
double power_ratio(const Frame& f,double hz){double s=band(f,hz),b=.5*(flank(f,hz,-1)+flank(f,hz,1));return s/max(tiny,b);}
struct Fit {double dt=0,offset=0,score=-1e99,validation=nan("");int count=0;};
struct Trial {const Frame*f;double hz;int tone;};
Fit fit(const vector<Frame>&spec,const vector<Tone>&ref,double start,double min_dt,double max_dt,double min_off,double max_off,int parity,double rel_lo=.3,double rel_hi=180.){
 Fit best;
 for(double dt=min_dt;dt<=max_dt+1e-9;dt+=.125){vector<Trial>q;
  for(size_t j=0;j<spec.size();j+=4){const auto&f=spec[j];double rel=f.t-start-dt;if(rel<rel_lo||rel>min(rel_hi,ref.back().b-.3)||!f.valid)continue;int k=tone_at(ref,rel);if(k<0||k%2!=parity||rel-ref[k].a<.3||ref[k].b-rel<.3)continue;q.push_back({&f,f.model+ref[k].hz,k});}
  if(q.size()<12)continue;
  for(double off=min_off;off<=max_off+1e-9;off+=df){double score=0;int count=0;
   for(auto a:q){double r=power_ratio(*a.f,a.hz+off);if(!isfinite(r))continue;score+=log(clamp(r,.05,25.));++count;}
   if(count<12)continue;
   score/=count;
   if(score>best.score)best={dt,off,score,nan(""),count};
  }
 }
 if(best.count){double v=0;int m=0;for(size_t j=0;j<spec.size();j+=4){const auto&f=spec[j];double rel=f.t-start-best.dt;if(rel<rel_lo||rel>min(rel_hi,ref.back().b-.3)||!f.valid)continue;int k=tone_at(ref,rel);if(k<0||k%2==parity||rel-ref[k].a<.3||ref[k].b-rel<.3)continue;double r=power_ratio(f,f.model+ref[k].hz+best.offset);if(isfinite(r)){v+=log(clamp(r,.05,25.));++m;}}if(m)best.validation=v/m;}
 return best;
}
void selftest(){
 mt19937 rng(427101);normal_distribution<float>normal(0,1);vector<float>x(nfft);vector<complex<float>>o(bins);auto p=fftwf_plan_dft_r2c_1d(nfft,x.data(),o.data(),64);double w2=0;vector<float>w(nfft);for(int i=0;i<nfft;++i){w[i]=.5-.5*cos(2*numbers::pi*(i+.5)/nfft);w2+=w[i]*w[i];}
 for(double width:{20.,48.})for(double shifted:{0.,8.})for(double target:{-999.,-3.,0.,12.}){
  if(width==20&&shifted!=0)continue;
  double C=0,B=0;double amp=target<-100?0:sqrt(2*pow(10.,target/10)*width/(rate/2.));
  for(int trial=0;trial<1024;++trial){
   for(int i=0;i<nfft;++i)x[i]=(normal(rng)+amp*cos(2*numbers::pi*(12340+shifted)*i/rate))*w[i];
   fftwf_execute(p);Frame f{};f.p.resize(bins);for(int k=0;k<bins;++k)f.p[k]=norm(o[k])*2./(nfft*w2);
   if(width==20){C+=band(f,12340);B+=.5*(flank(f,12340,-1)+flank(f,12340,1));}
   else {C+=aperture48(f,12340);for(double d:{-192.,-96.,96.,192.})B+=.25*aperture48(f,12340+d);}
  }
  double raw=10*log10(C/B),snr=C>B?10*log10(C/B-1):nan("");
  cout<<"noise_bandwidth_hz="<<width<<" carrier_shift_hz="<<shifted<<" injected_snr_db="<<target<<" raw="<<raw<<" measured="<<snr<<'\n';
  if(target>-100&&abs(snr-target)>.6)throw runtime_error("SNR injection failed");
  if(target<-100&&abs(raw)>.15)throw runtime_error("noise reference failed");
 }
 fftwf_destroy_plan(p);
}
int main(int argc,char**argv){try{
 if(argc==2&&string(argv[1])=="--self-test"){selftest();return 0;}
 if(argc<8){cerr<<"usage tone_snr audio.adpcm packets.tsv site.orbit reference.tsv start_unix output_prefix [fit|delta_s residual_hz] [lag_s] [dt_min dt_max offset_min offset_max]\nreference columns start_s,end_s,downlink_offset_hz,amplitude\n";return 2;}
 string audio=argv[1],packetfile=argv[2],ephemeris=argv[3],reference=argv[4],prefix=argv[6];double start=stod(argv[5]);bool search=string(argv[7])=="fit";double delta=search?0:stod(argv[7]),offset=search?0:(argc>8?stod(argv[8]):0),lag=argc>(search?8:9)?stod(argv[search?8:9]):.17;
 auto ref=read_tones(reference);auto eph=read_eph(ephemeris);ifstream packets(packetfile);vector<Packet>pkt;Packet p;while(packets>>p.t>>p.bytes>>p.dial){p.t*=.001;if(!pkt.empty()&&(p.bytes<=pkt.back().bytes||p.t<pkt.back().t))throw runtime_error("nonmonotone packet timeline");pkt.push_back(p);}if(pkt.size()<30)throw runtime_error("too few packets");vector<double>origins;
 for(auto p:pkt){if(p.t>pkt[0].t+4&&p.t<pkt[0].t+50)origins.push_back(p.t-decoded(p.bytes)/double(rate));}if(origins.size()<30)for(auto p:pkt)origins.push_back(p.t-decoded(p.bytes)/double(rate));double clock=quantile(origins,.01),epoch=clock-lag,spread=quantile(origins,.99)-clock;
 const size_t bytes=filesystem::file_size(audio)/1009*1009;auto pcm=matrix_field::read_adpcm(audio,bytes);if(pcm.empty())throw runtime_error("empty audio");
 vector<pair<size_t,size_t>>bad;size_t prev=0;for(auto p:pkt){size_t at=decoded(p.bytes);if(p.t-(clock+at/double(rate))>.8)bad.push_back({prev,at});prev=at;}
 vector<float>in(nfft),window(nfft);vector<complex<float>>out(bins);double w2=0;for(int i=0;i<nfft;++i){window[i]=.5-.5*cos(2*numbers::pi*(i+.5)/nfft);w2+=window[i]*window[i];}auto plan=fftwf_plan_dft_r2c_1d(nfft,in.data(),out.data(),64);if(!plan)throw runtime_error("FFTW plan failed");vector<Frame>spec;size_t bad_i=0;double fft_scale=2./(nfft*w2);
 for(size_t a=0;a+nfft<=pcm.size();a+=hop){double t=epoch+(a+nfft*.5)/rate;if(t<start-30||t>start+ref.back().b+30)continue;while(bad_i<bad.size()&&bad[bad_i].second<=a)++bad_i;bool valid=bad_i>=bad.size()||bad[bad_i].first>=a+nfft;int clipped=0;for(int i=0;i<nfft;++i){in[i]=(pcm[a+i]/32768.f)*window[i];clipped+=abs(int(pcm[a+i]))>=32767;}valid&=clipped==0;fftwf_execute(plan);Frame f{t,rf_at(eph,t)-435622000.,a,valid,{},{}};f.p.resize(bins);for(int k=0;k<bins;++k)f.p[k]=norm(out[k])*fft_scale;spec.push_back(move(f));}
 fftwf_destroy_plan(plan);
 ofstream report(prefix+"-fit.txt");report<<setprecision(12)<<"input="<<audio<<"\nanalyzed_prefix_bytes="<<bytes<<"\ndecoded_samples="<<pcm.size()<<"\nfirst_sample_utc="<<epoch<<"\nassumed_lag_s="<<lag<<"\npacket_origin_p99_minus_p01_s="<<spread<<"\nframes="<<spec.size()<<"\nwindow_s=0.25\nstep_s=0.125\nsignal_aperture_hz=20\nHann_ENBW_hz=6\nnoise_reference=4 bands per side at +-64,88,112,136 Hz, each 20 Hz\n";
 double dt_lo=-3,dt_hi=18,off_lo=-3000,off_hi=3000;
 int bounds=search?9:10;
 if(argc>=bounds+4){dt_lo=stod(argv[bounds]);dt_hi=stod(argv[bounds+1]);off_lo=stod(argv[bounds+2]);off_hi=stod(argv[bounds+3]);}
 Fit a,b;if(search){a=fit(spec,ref,start,dt_lo,dt_hi,off_lo,off_hi,0);b=fit(spec,ref,start,dt_lo,dt_hi,off_lo,off_hi,1);if(!a.count||!b.count)throw runtime_error("not enough recorded DATA for alignment");report<<"even_fit_delta="<<a.dt<<"\neven_fit_offset="<<a.offset<<"\neven_log_ratio="<<a.score<<"\nodd_holdout_log_ratio="<<a.validation<<"\nodd_fit_delta="<<b.dt<<"\nodd_fit_offset="<<b.offset<<"\nodd_log_ratio="<<b.score<<"\neven_holdout_log_ratio="<<b.validation<<'\n';delta=.5*(a.dt+b.dt);offset=.5*(a.offset+b.offset);}else a=b={delta,offset,0,0,0};
 bool consistent=!search||(abs(a.dt-b.dt)<=.5&&abs(a.offset-b.offset)<=12&&a.validation>.2&&b.validation>.2);
 report<<"alignment_consistent="<<consistent<<"\n";
 struct Knot{double rel,even,odd;};vector<Knot>knots;
 if(consistent&&search){
  for(double mid=30;mid<ref.back().b;mid+=60){
   auto x=fit(spec,ref,start,a.dt,a.dt,a.offset-64,a.offset+64,0,max(.3,mid-30),mid+30);
   auto y=fit(spec,ref,start,b.dt,b.dt,b.offset-64,b.offset+64,1,max(.3,mid-30),mid+30);
   bool ok=x.count&&y.count&&abs(x.offset-y.offset)<=12&&x.validation>.2&&y.validation>.2;
   report<<"track_mid="<<mid<<" even_offset="<<x.offset<<" odd_offset="<<y.offset<<" even_holdout="<<y.validation<<" odd_holdout="<<x.validation<<" accepted="<<ok<<'\n';
   if(ok)knots.push_back({mid,x.offset,y.offset});
  }
 }
 auto offset_at=[&](double rel,bool even){
  double fallback=even?a.offset:b.offset;
  if(knots.empty())return fallback;
  auto k=lower_bound(knots.begin(),knots.end(),rel,[](const Knot&a,double b){return a.rel<b;});
  auto value=[&](const Knot&v){return even?v.even:v.odd;};
  if(k==knots.begin())return value(*k);
  if(k==knots.end())return value(knots.back());
  auto p=k-1;return lerp(value(*p),value(*k),(rel-p->rel)/(k->rel-p->rel));
 };
 report<<"display_delta="<<delta<<"\ndisplay_offset="<<offset<<"\nqualification=known-template cross-checked diagnostic; untouched_late uses frozen fit and physical reception checks remain required\n";
 ofstream table(prefix+"-series.csv");table<<"utc,relative_s,tone_index,valid,expected_audio_hz,residual_hz,signal_plus_noise_dbfs,noise_20hz_dbfs,contrast_db,snr_20hz_db,snr_2500hz_db,left_right_noise_db,wrong_tone_contrast_db,amplitude,delta_s,alignment_consistent,fit_training_parity,frozen_signal_plus_noise_dbfs,frozen_noise_20hz_dbfs,frozen_contrast_db,frozen_snr_20hz_db,measurement_phase,frozen_valid,frozen_wrong_tone_contrast_db,frozen48_signal_plus_noise_dbfs,frozen48_noise_48hz_dbfs,frozen48_snr_48hz_db,frozen48_valid\n"<<setprecision(12);
 double late_boundary=start+180+((search||argc>=bounds+4)?dt_hi:delta)+support;
 report<<"untouched_late_utc_boundary="<<late_boundary<<'\n';
 double late_log=0,late_wrong=0;int late_count=0;
 for(auto&f:spec){
  double rel=f.t-start-b.dt;int k=tone_at(ref,rel);Fit selected=b;int train_parity=1;
  if(k<0||k%2!=0){selected=a;train_parity=0;rel=f.t-start-a.dt;k=tone_at(ref,rel);if(k<0||k%2!=1)continue;}
  double frozen_offset=selected.offset;selected.offset=offset_at(rel,train_parity==0);const auto&tone=ref[k];bool valid=f.valid&&rel-tone.a>=support*.5&&tone.b-rel>=support*.5;double hz=f.model+tone.hz+selected.offset;double C=band(f,hz),L=flank(f,hz,-1),R=flank(f,hz,1),B=.5*(L+R);valid&=isfinite(C)&&isfinite(B)&&B>0&&hz>240&&hz<22850;double raw=10*log10(max(tiny,C)/max(tiny,B));int control=-1;for(size_t j=1;j<ref.size();++j){int z=(k+37*j)%ref.size();if(abs(ref[z].hz-tone.hz)>320){control=z;break;}}
  double control_hz=control>=0?f.model+ref[control].hz+selected.offset:nan("");
  double wrong=control_hz>240&&control_hz<22850?power_ratio(f,control_hz):nan("");
  double frozen_hz=f.model+tone.hz+frozen_offset;
  double frozenC=band(f,frozen_hz),frozenB=.5*(flank(f,frozen_hz,-1)+flank(f,frozen_hz,1));
  double frozen_ratio=frozenC/max(tiny,frozenB);
  double C48=aperture48(f,frozen_hz),B48=0;for(double d:{-192.,-96.,96.,192.})B48+=.25*aperture48(f,frozen_hz+d);
  bool valid48=f.valid&&rel-tone.a>=support*.5&&tone.b-rel>=support*.5&&frozen_hz>310&&frozen_hz<22780&&isfinite(C48)&&isfinite(B48)&&B48>0;
  double frozen_control=control>=0?f.model+ref[control].hz+frozen_offset:nan("");
  double frozen_wrong=frozen_control>240&&frozen_control<22850?power_ratio(f,frozen_control):nan("");
  bool frozen_valid=f.valid&&rel-tone.a>=support*.5&&tone.b-rel>=support*.5&&isfinite(frozenC)&&isfinite(frozenB)&&frozenB>0&&frozen_hz>240&&frozen_hz<22850;
  if(frozen_valid&&f.t>late_boundary&&isfinite(frozen_ratio)&&isfinite(frozen_wrong)){late_log+=log(clamp(frozen_ratio,.05,25.));late_wrong+=log(clamp(frozen_wrong,.05,25.));++late_count;}table<<f.t<<','<<rel<<','<<k<<','<<valid<<','<<hz<<','<<selected.offset<<','<<10*log10(max(tiny,C))<<','<<10*log10(max(tiny,B))<<','<<raw<<',';if(valid&&C>B)table<<10*log10(C/B-1);table<<',';if(valid&&C>B)table<<10*log10(C/B-1)-10*log10(2500./bandwidth);table<<','<<10*log10(max(tiny,L)/max(tiny,R))<<',';if(isfinite(wrong))table<<10*log10(max(tiny,wrong));table<<','<<tone.amp<<','<<selected.dt<<','<<consistent<<','<<train_parity<<','<<10*log10(max(tiny,frozenC))<<','<<10*log10(max(tiny,frozenB))<<','<<10*log10(max(tiny,frozen_ratio))<<',';if(frozen_valid&&frozen_ratio>1)table<<10*log10(frozen_ratio-1);table<<','<<(f.t>late_boundary?"untouched_late":rel<180?"fit_interval":"guard")<<','<<frozen_valid<<',';if(isfinite(frozen_wrong))table<<10*log10(max(tiny,frozen_wrong));table<<','<<10*log10(max(tiny,C48))<<','<<10*log10(max(tiny,B48))<<',';if(valid48&&C48>B48)table<<10*log10(C48/B48-1);table<<','<<valid48<<'\n';}
 report<<"untouched_late_windows="<<late_count<<"\nuntouched_late_frozen_mean_log_ratio="<<(late_count?late_log/late_count:nan(""))<<"\nuntouched_late_wrong_pattern_log_ratio="<<(late_count?late_wrong/late_count:nan(""))<<'\n';
 cout<<"measured "<<spec.size()<<" windows epoch "<<setprecision(12)<<epoch<<" lag "<<lag<<" spread "<<spread<<" delta "<<delta<<" residual "<<offset<<" Hz\n";
 }catch(const exception&e){cerr<<"tone_snr: "<<e.what()<<'\n';return 1;}}
