// Short, sloped known-tone track search. Diagnostic only.
#define main project_loader_entry
#include "../project.cpp"
#undef main
extern "C" {
using fftwf_complex = float[2];
using fftwf_plan = void*;
fftwf_plan fftwf_plan_dft_r2c_1d(int, float*, fftwf_complex*, unsigned);
void fftwf_execute(const fftwf_plan);
void fftwf_destroy_plan(fftwf_plan);
}
constexpr unsigned FFTW_ESTIMATE = 64U;

using namespace std;
constexpr int D_N=768,D_HOP=192,D_BINS=D_N/2+1,D_RATE=48000;
struct RefTone{double start,dur,rf;};
struct Candidate{double score=-1e9;int sense=1,len=0,start=0,lag=0,slope=0,offset=0;};
vector<RefTone> read_reference(const char*path){ifstream f(path);if(!f)throw runtime_error("reference open failed");vector<RefTone>v;RefTone x;while(f>>x.start>>x.dur>>x.rf)v.push_back(x);if(v.empty())throw runtime_error("empty reference");return v;}
double receiver_audio(const Capture&c,double utc,double rf){
 const double p=utc-c.orbit_epoch;long sec=long(floor(p));if(sec<0||sec+1>=long(c.range_rates.size()))throw runtime_error("orbit does not cover requested fragment");
 const double q=1.-lerp(c.range_rates[sec],c.range_rates[sec+1],p-sec)/299792.458;
 auto it=upper_bound(c.commands.begin(),c.commands.end(),make_pair(utc,1e20));if(it==c.commands.begin())throw runtime_error("no receiver dial at fragment time");
 return rf*q-prev(it)->second;
}
void keep_best(array<vector<Candidate>,6>&tops,const Candidate&c){
 auto&v=tops[(c.sense<0?3:0)+(c.len==16?0:c.len==32?1:2)];
 if(v.size()<24){v.push_back(c);push_heap(v.begin(),v.end(),[](const auto&a,const auto&b){return a.score>b.score;});}
 else if(c.score>v.front().score){pop_heap(v.begin(),v.end(),[](const auto&a,const auto&b){return a.score>b.score;});v.back()=c;push_heap(v.begin(),v.end(),[](const auto&a,const auto&b){return a.score>b.score;});}
}
int main(int argc,char**argv)try{
 if(argc!=5)throw runtime_error("drift CAPTURE_DIR FW|NM|NTX REFERENCE.tsv DATA_START_UNIX_S");
 const string site=argv[2];const double data_utc=stod(argv[4]);auto ref=read_reference(argv[3]);if(ref.size()<64)throw runtime_error("reference too short");
 auto cap=load_capture(argv[1],site);if(cap.sample_rate!=D_RATE)throw runtime_error("expected 48 kHz tracked USB audio");
 const int maxlen=min(64,int(ref.size()));const double step=double(D_RATE)/D_N;
 const int lag_count=33;constexpr int lag_step_ms=16,shift_step=250,slope_step=200;
 const int shifts=81,rates=21; // ±10 kHz and ±2 kHz/s
 const int shift_min=-10000,slope_min=-2000;
 const size_t region_begin=size_t(max(0.,(data_utc-1.5-cap.epoch)*D_RATE));
 const size_t region_end=min(cap.audio.size(),size_t(max(double(region_begin+D_N),(data_utc+ref.back().start+ref.back().dur+1.5-cap.epoch)*D_RATE)));
 const int frames=(int(region_end-region_begin)-D_N)/D_HOP+1;if(frames<100)throw runtime_error("recording does not cover scheduled data");
 vector<float> input(D_N);vector<array<float,2>> fft(D_BINS);auto plan=fftwf_plan_dft_r2c_1d(D_N,input.data(),reinterpret_cast<float(*)[2]>(fft.data()),FFTW_ESTIMATE);if(!plan)throw runtime_error("FFT plan failed");
 vector<float>win(D_N);for(int i=0;i<D_N;++i)win[i]=float(.5-.5*cos(2*pi*i/(D_N-1)));
 vector<float>spec(size_t(frames)*D_BINS);
 for(int r=0;r<frames;++r){size_t p=region_begin+size_t(r)*D_HOP;for(int i=0;i<D_N;++i)input[i]=float(cap.audio[p+i])*win[i];fftwf_execute(plan);float*row=spec.data()+size_t(r)*D_BINS;for(int k=0;k<D_BINS;++k){double a=fft[k][0],b=fft[k][1];row[k]=float(log1p((a*a+b*b)*1e-10));}}
 fftwf_destroy_plan(plan);
 vector<float>contrast(spec.size());for(int r=0;r<frames;++r){const auto*s=spec.data()+size_t(r)*D_BINS;auto*d=contrast.data()+size_t(r)*D_BINS;for(int k=10;k<D_BINS-10;++k){array<float,16>b{};int n=0;for(int q=-10;q<=10;++q)if(abs(q)>2)b[n++]=s[k+q];nth_element(b.begin(),b.begin()+8,b.end());double peak=max({double(s[k-1]),double(s[k]),double(s[k+1])});d[k]=float(clamp((peak-b[8])*4.3429448,-12.,25.));}}
 cout<<fixed<<setprecision(3)<<"capture="<<site<<" data_utc="<<data_utc<<" frames="<<frames<<" reference_tones="<<ref.size()<<" shift_grid=250Hz slope_grid=200Hz/s lag_grid=16ms lengths=.512,1.024,2.048s\n";
 array<vector<Candidate>,6> tops;
 for(int sense:{1,-1})for(int lag_i=0;lag_i<lag_count;++lag_i){
  const double lag=(lag_i-(lag_count-1)*.5)*lag_step_ms/1000.;
  vector<array<int,2>>mapped(ref.size()); // row and RF-independent center bin base per tone
  vector<double>base(ref.size());for(size_t i=0;i<ref.size();++i){const auto&t=ref[i];double mid=t.start+t.dur*.5;double utc=data_utc+mid+lag;double rf=sense==1?t.rf:2.*145925000.-t.rf;double sample=(utc-cap.epoch)*D_RATE;int row=lround((sample-region_begin-D_N*.5)/D_HOP);mapped[i]={row,0};base[i]=receiver_audio(cap,utc,rf);}
  for(int rate_i=0;rate_i<rates;++rate_i){const int slope=slope_min+rate_i*slope_step;
   for(int shift_i=0;shift_i<shifts;++shift_i){const int offset=shift_min+shift_i*shift_step;
    for(int len:{16,32,64}){int stride=len==16?8:len==32?16:32;
     for(int first=0;first+len<=int(ref.size());first+=stride){double score=0;int used=0;const double start=ref[first].start;
      for(int j=first;j<first+len;++j){int row=mapped[j][0];if(row<0||row>=frames)continue;double hz=base[j]+offset+slope*(ref[j].start-start);int bin=lround(hz/step);if(bin<10||bin>=D_BINS-10)continue;score+=contrast[size_t(row)*D_BINS+bin];++used;}
      if(used>=len*9/10){Candidate c{score/used,sense,len,first,lag_i,slope,offset};keep_best(tops,c);}
     }
    }
   }
  }
 }
 for(int sidx=0;sidx<6;++sidx){auto&v=tops[sidx];sort(v.begin(),v.end(),[](auto&a,auto&b){return a.score>b.score;});vector<Candidate>unique;for(const auto&c:v){bool alias=false;for(const auto&u:unique)if(abs(c.start-u.start)<max(1,c.len/4)&&abs(c.offset-u.offset)<500&&abs(c.slope-u.slope)<400&&abs(c.lag-u.lag)<3){alias=true;break;}if(!alias)unique.push_back(c);if(unique.size()==8)break;}
  const int lenid=sidx%3, sense=sidx<3?1:-1,len=lenid==0?16:lenid==1?32:64;cout<<(sense>0?"inverting":"opposite")<<" tones="<<len<<" duration_s="<<len*.032<<"\n";
  for(size_t i=0;i<unique.size();++i){const auto&c=unique[i];cout<<i+1<<"\tmean_contrast_db="<<c.score<<"\tshift_at_fragment_hz="<<c.offset<<"\tslope_hz_s="<<c.slope<<"\tlag_s="<<(c.lag-(lag_count-1)*.5)*lag_step_ms/1000.<<"\tsequence_start_s="<<ref[c.start].start<<"\n";}
 }
 return 0;
}catch(const exception&e){cerr<<"drift: "<<e.what()<<'\n';return 1;}
