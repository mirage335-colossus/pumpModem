// Offline ISS FM known-sequence study. No receiver or radio path.
#include "matrix_field_capture.hpp"
#include <iostream>
#include <iomanip>
#include <sstream>
#include <numeric>
#include <bit>
using namespace std;
extern "C" {void* fftwf_plan_dft_r2c_1d(int,float*,void*,unsigned);void fftwf_execute(void*);void fftwf_destroy_plan(void*);}
constexpr int rate=48000, n=1344, nfft=3840, hop=192, bins=nfft/2+1;
constexpr double df=12.5, hold=.032;
double dial=0;
struct Orbit{double t,hz;};
struct Packet{double t;size_t bytes;};
struct Frame{double t;size_t at;int k;bool valid;array<float,bins> p;};
struct Fit{double score=-1.e90;int lag=0,k=0,count=0;double cross=-1.e90;};
size_t decoded(size_t b){return (b/1009*1001+(b%1009>8?b%1009-8:0))*2;}
double quantile(vector<double> a,double q){if(a.empty())throw runtime_error("no samples");sort(a.begin(),a.end());return a.at(size_t(a.size()*q));}
double model(const vector<Orbit>&o,double t){
 auto p=lower_bound(o.begin(),o.end(),t,[](const Orbit&x,double a){return x.t<a;});
 if(p==o.begin()||p==o.end())throw runtime_error("recording outside prediction");
 return lerp((p-1)->hz,p->hz,(t-(p-1)->t)/(p->t-(p-1)->t))-dial;
}
double band(const Frame&f,int k,int b){
 double sum=0;
 for(int j=k-b;j<=k+b;++j)sum+=f.p[j];
 return sum;
}
double noise(const Frame&f,int k,int b){
 double sum=0;for(int shift:{-25,-15,15,25})sum+=band(f,k+shift,b);return sum/4;
}
double power_ratio(const Frame&f,int k,int b=4){return band(f,k,b)/max(1.e-30,noise(f,k,b));}
double score(const Frame&f,int k){return log(clamp(power_ratio(f,k),.05,25.));}
struct Cell{double c=0,b=0,l=0,w=0;int m=0;};
double snr(double c,double b){return c>b&&b>0?10*log10((c-b)/b):nan("");}
#ifndef ISS_PAIRED_PROGRAM
int main(int argc,char**argv)try{
 if(argc!=8&&argc!=9)throw runtime_error("measure audio.adpcm map.tsv orbit reference.tsv start through prefix [alphabet.tsv]");
 string audio=argv[1],prefix=argv[7];double start=stod(argv[5]),cut=stod(argv[6]);
 ifstream data(argv[4]),mapfile(argv[2]),orbit(argv[3]);string line;
 vector<int> tone;
 while(getline(data,line)){istringstream r(line);double a,b,hz,amp;if(r>>a>>b>>hz>>amp)tone.push_back(lround(hz/df));}
 if(tone.size()!=640)throw runtime_error("wrong word");
 vector<Orbit> o;double t,a,b,e,v;while(orbit>>t>>a>>b>>e>>v)o.push_back({t,b});
 const bool raw=filesystem::path(audio).extension()==".s16";
 if(!raw&&filesystem::path(audio).extension()!=".adpcm")throw runtime_error("unknown sample type");
 auto samples=[&](size_t b){return raw?b/2:decoded(b);};
 vector<Packet> pk;size_t bytes;double dial_hz;bool reached=false;
 while(mapfile>>t>>bytes>>dial_hz){
  t/=1000;
  if(t>=cut){reached=true;break;}
  if(pk.empty()&&(dial_hz==437788000.||dial_hz==437798000.))dial=dial_hz;
  if((raw&&bytes%2)||dial_hz!=dial||(!pk.empty()&&(t<pk.back().t||bytes<=pk.back().bytes)))throw runtime_error("packet/dial change");
  pk.push_back({t,bytes});
 }
 if(!reached||pk.size()<30)throw runtime_error("cutoff not reached");
 vector<double> origins;
 for(auto [t,c]:pk)if(t>pk[0].t+4&&t<pk[0].t+50)origins.push_back(t-samples(c)/double(rate));
 const double clock=quantile(origins,.01),epoch=clock-.17;
 const size_t used=raw?pk.back().bytes:pk.back().bytes/1009*1009;
 if(!used||used>filesystem::file_size(audio))throw runtime_error("incomplete audio");
 vector<int16_t> pcm;
 if(raw){
  static_assert(endian::native==endian::little);
  pcm.resize(used/2);
  ifstream input(audio,ios::binary);
  if(!input.read(reinterpret_cast<char*>(pcm.data()),used))throw runtime_error("short s16 input");
 }else pcm=matrix_field::read_adpcm(audio,used);
 vector<pair<size_t,size_t>> bad;size_t prev=0;
 for(auto [t,c]:pk){auto pos=samples(c);if(t-(clock+pos/double(rate))>.8)bad.push_back({prev,pos});prev=pos;}
 vector<Frame> spec;spec.reserve(5500);
 vector<float> in(nfft),w(n);vector<complex<float>> out(bins);double normw=0;
 for(int i=0;i<n;++i){w[i]=.5-.5*cos(2*numbers::pi*(i+.5)/n);normw+=w[i]*w[i];}
 auto fft=fftwf_plan_dft_r2c_1d(nfft,in.data(),out.data(),64);if(!fft)throw runtime_error("fftw failed");
 for(size_t i=0;i+n<=pcm.size();i+=hop){
  double utc=epoch+(i+n*.5)/rate;if(utc<start-.6||utc>start+21.08)continue;
  Frame&f=spec.emplace_back();f.t=utc;f.at=i;f.k=lround(model(o,utc)/df);f.valid=true;
  for(auto [lo,hi]:bad)if(i<hi&&i+n>lo)f.valid=false;
  for(int j=0;j<n;++j){if(abs(int(pcm[i+j]))>=32767)f.valid=false;in[j]=pcm[i+j]*w[j]/32768.f;}
  fftwf_execute(fft);for(int j=0;j<bins;++j)f.p[j]=norm(out[j])*2/(nfft*normw);
 }
 fftwf_destroy_plan(fft);
 if(spec.empty())throw runtime_error("no coverage");
 auto view=[&](int i,int shift,int within)->const Frame*{
  const double time=start+hold*i+.016+.004*(shift+within);
  long idx=lround((time-spec.front().t)/.004);
  if(idx<0||idx>=long(spec.size())||!spec[idx].valid)return nullptr;
  return &spec[idx];
 };
 // Accumulate all candidate offsets together, touching each spectrum once per selected hold.
 auto scores=[&](int parity,int lag){
  array<Fit,401> result{};
  array<double,401> sums{};array<int,401> counts{};
  for(int i=parity;i<480;i+=2){
   auto f=view(i,lag,0);if(!f)continue;
   const int base=f->k+tone[i];
   for(int k=-200;k<=200;++k){
    int z=base+k;if(z<64||z>=bins-64)continue;
    sums[k+200]+=score(*f,z);++counts[k+200];
   }
  }
  for(int k=-200;k<=200;++k){
   int count=counts[k+200];
   result[k+200]={count>=160?sums[k+200]/count:-1.e90,lag,k,count};
  }
  return result;
 };
 array<Fit,2> fits;
 for(int p=0;p<2;++p){
  for(int lag=-80;lag<=80;++lag)for(const auto&q:scores(p,lag))if(q.score>fits[p].score)fits[p]=q;
  auto&x=fits[p];x.cross=scores(1-p,x.lag)[x.k+200].score;
 }
 auto&x=fits[0];auto&y=fits[1];
 bool accepted=x.cross>.2&&y.cross>.2&&abs(x.lag-y.lag)<=2&&abs(x.k-y.k)<=3;
 ofstream log(prefix+"-fit.txt");log<<setprecision(15)<<"dial_hz="<<dial<<"\nstart="<<start<<"\ncutoff="<<cut<<"\nfirst_sample="<<epoch<<"\np99_minus_p01="<<quantile(origins,.99)-clock<<"\nbytes="<<used<<"\n";
 for(int p=0;p<2;++p){auto&z=fits[p];log<<"parity="<<p<<" frames="<<z.count<<" dt="<<z.lag*.004<<" residual_hz="<<z.k*df<<" log="<<z.score<<" cross="<<z.cross<<'\n';}
 log<<"accepted="<<accepted<<"\nlate_boundary="<<start+15.36+.32+.028<<'\n';
 ofstream table(prefix+"-series.tsv");
 table<<"raw_frame\tutc\tindex\ttarget_hz\tresidual_hz\tmeasured_center_hz\tlate\taccepted\twidth_hz\tsignal_plus_noise\tnoise\twrong_plus_noise\twrong_noise\tsnr_db\tnoise_m312\tnoise_m187\tnoise_p187\tnoise_p312\n"<<setprecision(15);
 Cell total[2][2]{};
 for(int i=0;i<640;++i){
  const auto&fit=fits[1-i%2];
  {
   auto f=view(i,fit.lag,0);if(!f)continue;
   bool late=f->t>start+15.36+.32+.028;
   int k=f->k+fit.k+tone[i],wrong=k+(tone[i]<0?40:-40);
   if(min(k,wrong)<64||max(k,wrong)>=bins-64)continue;
   for(int j=0;j<=1;++j){
    int b=j?7:4;double c=band(*f,k,b),bg=noise(*f,k,b),wc=band(*f,wrong,b),wb=noise(*f,wrong,b);
    if(!(bg>0&&wb>0))continue;
    table<<f->at<<'\t'<<f->t<<'\t'<<i<<'\t'<<tone[i]*df<<'\t'<<fit.k*df<<'\t'<<k*df<<'\t'<<late<<'\t'<<accepted<<'\t'<<(2*b+1)*df<<'\t'<<c<<'\t'<<bg<<'\t'<<wc<<'\t'<<wb<<'\t'<<snr(c,bg);
    for(int shift:{-25,-15,15,25})table<<'\t'<<band(*f,k+shift,b);
    table<<'\n';
    for(int phase=0;phase<=late;++phase){auto&r=total[phase][j];r.c+=c;r.b+=bg;r.l+=score(*f,k);r.w+=score(*f,wrong);++r.m;}
   }
  }
 }
 for(int phase=0;phase<2;++phase)for(int j=0;j<2;++j){
  const auto&r=total[phase][j];if(!r.m)continue;
  log<<"late="<<phase<<" width="<<(j?187.5:112.5)<<" count="<<r.m<<" snr="<<snr(r.c,r.b)<<" pooled_background="<<r.b/r.m<<" expected_log112="<<r.l/r.m<<" wrong_log112="<<r.w/r.m<<'\n';
 }
 // Supplemental check at the historical -125 ms alignment, same trial bank for every word.
 if(argc==9){
  ifstream abc(argv[8]);
  array<array<unsigned char,640>,1024> words{};
  for(int u=0;u<1024;++u){
   int id;if(!(abc>>id)||id!=u)throw runtime_error("missing word");
   for(int i=0;i<640;++i){
    int pos;if(!(abc>>pos)||pos< -8||pos>7)throw runtime_error("bad alphabet");
    if(u==1004&&pos*5!=tone[i])throw runtime_error("production reference mismatch");
    words[u][i]=pos+8;
   }
  }
  auto historical=[&](int i,int d)->const Frame*{
   const double time=start+hold*i+.016-.125+.004*d;
   long idx=lround((time-spec.front().t)/.004);
   if(idx<0||idx>=long(spec.size())||!spec[idx].valid)return nullptr;
   return &spec[idx];
  };
  struct Hypothesis{float full=-1e20,train=-1e20,late=-1e20;int full_k=0,train_k=0;};
  array<Hypothesis,1024> best{};
  int centers=0;
  for(int k=-200;k<=200;++k){
   array<array<float,16>,640> table{};int counts[2]={};bool usable=true;
   for(int i=0;i<640;++i){
    auto f=historical(i,0);if(!f)continue;
    int left=f->k+k-40;
    if(left<64||left+75>=bins-64){usable=false;break;}
    for(int j=0;j<16;++j)table[i][j]+=score(*f,left+5*j);
    ++counts[i>=480];
   }
   if(!usable||counts[0]<320||counts[1]<105)continue;
   ++centers;
   for(int u=0;u<1024;++u){
    float early=0,late=0;
    for(int i=0;i<480;++i)early+=table[i][words[u][i]];
    for(int i=480;i<640;++i)late+=table[i][words[u][i]];
    float full=(early+late)/(counts[0]+counts[1]);
    auto& z=best[u];
    if(full>z.full){z.full=full;z.full_k=k;}
    if(early/counts[0]>z.train){z.train=early/counts[0];z.train_k=k;z.late=late/counts[1];}
   }
  }
  if(!centers)throw runtime_error("no complete frequency trials");
  auto compare=[&](auto field,const char* label){
   int rank=1,other=-1;
   for(int u=0;u<1024;++u)if(u!=1004){
    if(best[u].*field>=best[1004].*field)++rank;
    if(other==-1||best[u].*field>best[other].*field)other=u;
   }
   log<<"ranking="<<label<<" rank1004="<<rank<<" score1004="<<best[1004].*field
      <<" other="<<other<<" score_other="<<best[other].*field<<'\n';
  };
  log<<"historical_lag=-0.125 centers="<<centers<<" full_offset_hz="<<best[1004].full_k*df
     <<" training_offset_hz="<<best[1004].train_k*df<<'\n';
  compare(&Hypothesis::full,"all");compare(&Hypothesis::train,"first480");compare(&Hypothesis::late,"last160_frozen");
  ofstream trial_csv(prefix+"-rank.tsv");
  trial_csv<<"payload\tfull_score\tfull_Hz\tfirst480_score\tfirst480_Hz\tlast160_frozen_score\n";
  for(int u=0;u<1024;++u){auto&z=best[u];trial_csv<<u<<'\t'<<z.full<<'\t'<<z.full_k*df<<'\t'<<z.train<<'\t'<<z.train_k*df<<'\t'<<z.late<<'\n';}
  ofstream fixed(prefix+"-historical.tsv");fixed<<setprecision(15)<<"raw_frame\tutc\tindex\ttarget_hz\tcenter_hz\twidth_hz\tsignal_plus_noise\tnoise_m312\tnoise_m187\tnoise_p187\tnoise_p312\twrong_plus_noise\twrong_noise\n";
  for(int i=0;i<640;++i){
   auto f=historical(i,0);if(!f)continue;
   const int k=f->k+best[1004].train_k+tone[i],wrong=k+(tone[i]<0?40:-40);
   for(int b:{4,7}){
    fixed<<f->at<<'\t'<<f->t<<'\t'<<i<<'\t'<<tone[i]*df<<'\t'<<k*df<<'\t'<<(2*b+1)*df<<'\t'<<band(*f,k,b);
    for(int shift:{-25,-15,15,25})fixed<<'\t'<<band(*f,k+shift,b);
    fixed<<'\t'<<band(*f,wrong,b)<<'\t'<<noise(*f,wrong,b)<<'\n';
   }
  }
 }
 cout<<prefix<<" accepted="<<accepted<<" even="<<x.k*df<<" odd="<<y.k*df<<" cross="<<x.cross<<","<<y.cross<<" SNR112="<<snr(total[0][0].c,total[0][0].b)<<" late="<<snr(total[1][0].c,total[1][0].b)<<'\n';
}catch(const exception&e){cerr<<e.what()<<'\n';return 1;}

#endif
