#define main previous_main
#include "../project.cpp"
#undef main
#include <numeric>
extern "C" {
void* fftwf_plan_dft_r2c_1d(int,float*,float (*)[2],unsigned);
void fftwf_execute(void*); void fftwf_destroy_plan(void*);
}
using namespace std;
constexpr int N=3200,M=1600, sub=4, lim=60;
struct Event {string name; double time,freq;};
struct Score {double corr=-2;int lag=0; double db=0;};
double audio(const Capture&c,double t,double rf){
 auto pos=t-c.orbit_epoch;size_t k=floor(pos);
 double q=1.-lerp(c.range_rates.at(k),c.range_rates.at(k+1),pos-k)/299792.458;
 return rf*q-prev(upper_bound(c.commands.begin(),c.commands.end(),make_pair(t,1e12)))->second;
}
int main(int argc,char**argv)try{
 if(argc<3)throw runtime_error("cw/check CAPTURE_DIR SITE [inject]");
 string dir=argv[1],site=argv[2];auto c=load_capture(dir,site);bool test=argc>3;
 vector<int>key;
 for(string letter:{".-","-...","...--",".--.",".."}){for(char d:letter){key.insert(key.end(),d=='.'?1:3,1);key.push_back(0);}key.insert(key.end(),2,0);}
 int L=key.size(),on=accumulate(key.begin(),key.end(),0),rows=(L-1)*sub+1+2*lim;
 if(L!=56)throw runtime_error("key duration");
 vector<float>x(N),w(N);for(int i=0;i<N;i++)w[i]=.5-.5*cos(2*pi*i/N);
 vector<array<float,2>>y(M+1);auto plan=fftwf_plan_dft_r2c_1d(N,x.data(),reinterpret_cast<float(*)[2]>(y.data()),64);
 if(!plan)throw runtime_error("no FFT");
 cout<<"# "<<site<<" 56 dits at 15/s. Synthetic="<<test<<" time controls +/-180s. Pearson(log energy, key) over all dits.\n";
 cout<<"event\tcontrol_s\trank\tdelta_hz\tcorrelation\tlag_s\tkey_on_minus_off_db\n";
 for(Event e:vector<Event>{{"GRID",1798517295.19,145925000.},{"LOW",1798517316.92,145930000.},{"DATA",1798517429.96,145925000.},{"SHIFT",1798517690.48,145910000.}}){
  for(int delay:{0,-180,180}){
   double start=e.time+delay;
   if(start+6>c.epoch+c.audio.size()/48000.)continue;
   int center=15*lround((11500-audio(c,start,e.freq))/15);
   constexpr int H=727;
   vector<vector<float>>z(2*H+1,vector<float>(rows));
   for(int i=0;i<rows;i++){
    double rel=double(i-lim)/(15*sub)+1./30.;double t=start+rel;
    long first=lround((t-c.epoch)*48000)-N/2;
    double af=audio(c,t,e.freq);int bin=lround((af+center)/15.);
    for(int k=0;k<N;k++){
      double v=c.audio.at(first+k);
      if(test && !delay){
       int dit=floor(15.*(rel+(k-N/2)/48000.-.1));
       if(dit>=0&&dit<L&&key[dit])v+=6000*sin(2*pi*(af+center+600)*k/48000.);
      }
      x[k]=w[k]*v;
    }
    fftwf_execute(plan);
    for(int j=-H;j<=H;j++){
      double p=1;for(int b=bin+j-1;b<=bin+j+1;b++)p+=y.at(b)[0]*y.at(b)[0]+y.at(b)[1]*y.at(b)[1];
      z[j+H][i]=10*log10(p);
    }
   }
   vector<pair<Score,int>>best;
   for(int j=-H;j<=H;j++){
    auto&v=z[j+H];Score s;
    for(int l=0;l<=2*lim;l++){
     double a=0,b=0,r=0;
     for(int k=0;k<L;k++){double p=v[l+sub*k];a+=p;b+=p*p;r+=p*key[k];}
     double val=(r-a*on/L)/sqrt(max(1e-10,(b-a*a/L)*(on-double(on)*on/L)));
     if(val>s.corr)s={val,l-lim,r/on-(a-r)/(L-on)};
    }
    best.push_back({s,center+15*j});
   }
   sort(best.begin(),best.end(),[](auto a,auto b){return a.first.corr>b.first.corr;});
   vector<int> chosen;
   for(auto [v,hz]:best){
    if(any_of(chosen.begin(),chosen.end(),[hz](int f){return abs(f-hz)<75;}))continue;
    chosen.push_back(hz);cout<<e.name<<'\t'<<delay<<'\t'<<chosen.size()<<'\t'<<hz<<'\t'<<v.corr<<'\t'<<v.lag/60.<<'\t'<<v.db<<'\n';
    if(chosen.size()==8)break;
   }
   if(test&&!delay&&(abs(best.front().second-center-600)>30||abs(best.front().first.lag-6)>1))throw runtime_error("injected sequence missed");
  }
 }
 fftwf_destroy_plan(plan);
}catch(exception&e){cerr<<e.what()<<endl;return 2;}
