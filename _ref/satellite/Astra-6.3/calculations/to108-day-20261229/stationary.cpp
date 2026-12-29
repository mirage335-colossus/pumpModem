#define main prior_project_main
#include "project.cpp"
#undef main
extern "C" { void* fftwf_plan_dft_r2c_1d(int,float*,float (*)[2],unsigned); void fftwf_execute(void*); void fftwf_destroy_plan(void*); }
using namespace std;
constexpr double T=1798565690.440;
constexpr int N=4800,F=48000,NB=N/2+1;
int main(int argc,char**argv){try{
 if(argc!=4)throw runtime_error("stationary-check CAPTURE_DIR FW|NM SHIFT_SECONDS");
 string site=argv[2]; double shift=stod(argv[3]); auto c=load_capture(argv[1],site);
 array<double,2> rf=site=="FW"?array<double,2>{145931951.,145931383.}:array<double,2>{145929167.,145929857.};
 vector<float>x(N); vector<array<float,2>>z(NB); void*plan=fftwf_plan_dft_r2c_1d(N,x.data(),reinterpret_cast<float(*)[2]>(z.data()),64);
 vector<float>w(N);for(int i=0;i<N;i++)w[i]=.5f-.5f*cos(2*pi*i/N);
 cout<<fixed<<setprecision(2)<<site<<" shift="<<shift<<" RF0="<<rf[0]<<" RF1="<<rf[1]<<"\n";
 // phase windows: the two recorded tone branches, the center of their 280 ms gap,
 // and the same schedule before/after transmission. Examine both fixed lines in every window.
 for(int m=0;m<3;m++){
  vector<pair<string,pair<double,double>>> seg={{"branch0",{.25,4.45}},{"gap",{4.70,4.86}},{"branch1",{5.15,10.05}}};
  for(auto [name,range]:seg) for(int line=0;line<2;line++){
   vector<double> dbs,peaks; double sumT=0,sumF=0,sumTT=0,sumTF=0; int n=0;
   for(double dt=range.first;dt<=range.second;dt+=.25){double t=T+shift+22*m+dt;long start=lround((t-c.epoch)*F)-N/2;if(start<0||start+N>(long)c.audio.size())continue;
    for(int i=0;i<N;i++)x[i]=w[i]*c.audio[start+i]; fftwf_execute(plan);
    auto ci=upper_bound(c.commands.begin(),c.commands.end(),make_pair(t,1e30));if(ci==c.commands.begin())continue; double dial=prev(ci)->second;
    int k=lround((rf[line]-dial)*N/F), span=lround(20.*N/F), bgspan=lround(180.*N/F); if(k<bgspan||k+bgspan>=NB)continue;
    double pmax=0; int pk=k; vector<double> bg;
    for(int j=k-span;j<=k+span;j++){double p=z[j][0]*z[j][0]+z[j][1]*z[j][1];if(p>pmax){pmax=p;pk=j;}}
    for(int j=k-bgspan;j<=k+bgspan;j++)if(abs(j-k)>span+2)bg.push_back(log(max(1.,double(z[j][0]*z[j][0]+z[j][1]*z[j][1]))));
    nth_element(bg.begin(),bg.begin()+bg.size()/2,bg.end()); double med=bg[bg.size()/2]; dbs.push_back(10/log(10.)*(log(max(1.,pmax))-med));
    double f=dial+double(pk)*F/N; peaks.push_back(f); sumT+=dt;sumF+=f;sumTT+=dt*dt;sumTF+=dt*f;n++;
   }
   if(!n)continue;
   auto med=[](vector<double>&v){nth_element(v.begin(),v.begin()+v.size()/2,v.end());return v[v.size()/2];};
   double slope=n>1?(n*sumTF-sumT*sumF)/(n*sumTT-sumT*sumT):NAN;
   cout<<"m="<<m<<" "<<name<<" line="<<line<<" n="<<n<<" fixedband_peak_over_local_median_db_p50="<<med(dbs)<<" observed_peak_rf_p50="<<med(peaks)<<" peak_slope_hz_s="<<slope<<"\n";
  }
 }
 fftwf_destroy_plan(plan);return 0;
 }catch(exception&e){cerr<<e.what()<<"\n";return 1;}}
