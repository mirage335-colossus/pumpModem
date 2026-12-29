#define main old_main
#include "project.cpp"
#undef main
#include <array>
#include <numeric>
extern "C" {
void* fftwf_plan_dft_r2c_1d(int,float*,float (*)[2],unsigned);
void fftwf_execute(void*);void fftwf_destroy_plan(void*);
}
using namespace std;
constexpr double T=1798517680.000;
constexpr int N=12000,F=48000,NB=N/2+1, D=4, K=5500;
const array<double,3> initial{145910000.,145910000.,145910000.};
struct Level{double a=0,b=0;int na=0,nb=0;double score()const{return na&&nb?(a+b)/sqrt(na+nb):-1e6;}};
struct Peak{int d;double score,first,second;int n;};
double tone_audio(const Capture& c,double t,double rf){
 auto pos=t-c.orbit_epoch;size_t j=floor(pos);
 const double q=1.-lerp(c.range_rates.at(j),c.range_rates.at(j+1),pos-j)/299792.458;
 auto p=upper_bound(c.commands.begin(),c.commands.end(),make_pair(t,1e12));
 if(p==c.commands.begin())throw runtime_error("missing dial");
 return rf*q-prev(p)->second;
}
int main(int argc,char**argv)try{
 if(argc<3||argc>5)throw runtime_error("markers directory FW|NM|NTX [time_shift_s] [inject_hz]");
 auto c=load_capture(argv[1],string(argv[2]));
 const int channel=string(argv[2])=="FW-low"?-5000:string(argv[2])=="NM-beacon"?-10000:string(argv[2])=="FW-bottom"?-18000:15000;
 double shift=argc>3?stod(argv[3]):0;
 double inject=argc>4?stod(argv[4]):0;
 cout<<"relative_time_s="<<shift<<" synthetic="<<(argc>4)<<" marker_fit_Hz=4 window_s=.25 step_s=.125\n";
 vector<float> in(N);vector<array<float,2>> out(NB);
 auto plan=fftwf_plan_dft_r2c_1d(N,in.data(),reinterpret_cast<float(*)[2]>(out.data()),64);
 if(!plan)throw runtime_error("FFT plan");
 vector<float>w(N);for(int i=0;i<N;i++)w[i]=.5-.5*cos(2*pi*i/N);
 for(int sense:{-1,1}){
  array<vector<Level>,3> all;for(auto&v:all)v.resize(2*K+1);
  for(int m=0;m<1;m++){
   double base=T+shift+22*m;
   double freq0=145925000.+channel-sense*(initial[m]-145925000.);
   for(int frame=0;frame<80;frame++){
    double dt=.1875+frame*.125,t=base+dt;
    if(dt>=4.5&&dt<5.1)continue;
    bool first=dt<4.65;
    double audio=tone_audio(c,t,freq0+(first?0:sense*375));
    long start=lround((t-c.epoch)*F)-N/2;
    if(start<0||start+N>long(c.audio.size()))throw runtime_error("incomplete marker coverage");
    double fake=tone_audio(c,t,initial[m]+channel+inject-(first?0:375));
    for(int i=0;i<N;++i){
     double v=c.audio[start+i];
     if(argc>4&&fmod(t-T-shift+.33,7.)<2.)v+=3100.*cos(2*pi*i*fake/F);
     in[i]=w[i]*v;
    }
    fftwf_execute(plan);
    array<float,NB> power{};
    for(int j=0;j<NB;j++)power[j]=out[j][0]*out[j][0]+out[j][1]*out[j][1];
    // Robust mean over nearby bins after clipping impulsive outliers within each series.
    array<float,NB> along{};
    for(int j=0;j<NB;++j)along[j]=log(max(power[j],1.f));
    array<double,NB+1> pre{};for(int j=0;j<NB;++j)pre[j+1]=pre[j]+along[j];
    int k0=lround(audio/D);for(int j=80;j<=5600;++j){
     int d=j-k0;if(abs(d)>K)continue;
     double bg=(pre[j+72]-pre[j+10]+pre[j-9]-pre[j-71])/124.;
     double local=0;for(int k=-3;k<=3;++k)local+=power[j+k];
     const double contrast=clamp(4.342945*(log(max(local/7,1.))-bg)-2.15,-7.,17.);
     auto&v=all[m][K+d];if(first){v.a+=contrast;v.na++;}else{v.b+=contrast;v.nb++;}
    }
   }
  }
  for(int m=0;m<1;m++){
   vector<Peak> peaks;
   for(int d=-K;d<=K;++d){
    Level total;
    for(int n=0;n<3;n++)if(m==3||m==n){
     auto&x=all[n][K+d];if(x.na>=30&&x.nb>=35){total.a+=x.a;total.na+=x.na;total.b+=x.b;total.nb+=x.nb;}
    }
    if(total.na&&(m!=3||total.na>=60))peaks.push_back({channel+d*D,total.score(),total.a/total.na,total.b/total.nb,total.na+total.nb});
   }
   for(int paired=0;paired<=1;paired++){
   if(paired)for(auto&hit:peaks)hit.score=min(hit.first,hit.second)*sqrt(hit.n);
   sort(peaks.begin(),peaks.end(),[](auto&a,auto&b){return a.score>b.score;});
   vector<int> used;
   for(auto&v:peaks){
    if(any_of(used.begin(),used.end(),[&](auto d){return abs(v.d-d)<80;}))continue;
    used.push_back(v.d);
    if(paired)cout<<"paired ";
    cout<<sense<<" "<<m<<" "<<used.size()<<" delta_Hz="<<v.d<<" stat="<<v.score<<" mean1="<<v.first<<" mean2="<<v.second<<" n="<<v.n<<"\n";
    if(used.size()==8)break;
   }
   }
  }
 }
 fftwf_destroy_plan(plan);return 0;
}catch(exception&e){cerr<<e.what()<<endl;return 1;}
