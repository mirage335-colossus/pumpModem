#define main project_loader_entry
#include "../project.cpp"
#undef main
extern "C" { using fftwf_complex=float[2]; using fftwf_plan=void*; fftwf_plan fftwf_plan_dft_r2c_1d(int,float*,fftwf_complex*,unsigned); void fftwf_execute(const fftwf_plan); void fftwf_destroy_plan(fftwf_plan); }
using namespace std;
struct Point{double t,hz,db;};
int main(int argc,char**argv)try{
 if(argc!=4)throw runtime_error("line CAPTURE_DIR NM|FW|NTX LINE_RF_HZ");double line=stod(argv[3]);auto c=load_capture(argv[1],argv[2]);
 constexpr int N=32768,H=12000,B=N/2+1;vector<float>x(N);vector<array<float,2>>y(B);auto p=fftwf_plan_dft_r2c_1d(N,x.data(),reinterpret_cast<float(*)[2]>(y.data()),64);vector<float>w(N);for(int i=0;i<N;i++)w[i]=.5-.5*cos(2*pi*i/(N-1));
 vector<Point> pts;for(size_t st=0;st+N<c.audio.size();st+=H){for(int i=0;i<N;i++)x[i]=c.audio[st+i]*w[i];fftwf_execute(p);double best=-1;int bi=0;double mid=c.epoch+(st+N/2.)/48000.;
 auto dial=upper_bound(c.commands.begin(),c.commands.end(),make_pair(mid,1e20));
 if(dial==c.commands.begin())continue;
 double expect=line-prev(dial)->second;
 for(int k=max(1,int((expect-240.)*N/48000));k<min(B-1,int((expect+240.)*N/48000));k++){double q=double(y[k][0])*y[k][0]+double(y[k][1])*y[k][1];if(q>best){best=q;bi=k;}}double hz=bi*48000./N;double z=log(max(best,1.));double db=10/log(10.)*z;pts.push_back({c.epoch+(st+N/2.)/48000.,hz,db});}
 fftwf_destroy_plan(p);cout<<fixed<<setprecision(4)<<"audio_epoch="<<c.epoch<<" line_rf="<<line<<" frames="<<pts.size()<<"\n";
 // Choose a fixed RF intercept and effective time correction that best explain audio = RF - dial(t+lag).
 double best_rms=1e99,best_lag=0,best_mean=0;int best_n=0;
 for(double lag=-4.;lag<=4.0001;lag+=.05){double sx=0,sy=0;int n=0;for(auto&q:pts){auto it=upper_bound(c.commands.begin(),c.commands.end(),make_pair(q.t+lag,1e20));if(it==c.commands.begin())continue;double expected=prev(it)->second;double err=q.hz+expected-line;if(abs(err)>105)continue;sx+=err;sy+=err*err;n++;}if(n>pts.size()*.7){double mean=sx/n,rms=sqrt(sy/n);if(rms<best_rms){best_rms=rms;best_lag=lag;best_mean=mean;best_n=n;}}}
 if(!best_n)throw runtime_error("line coverage inadequate");
 cout<<"best_lag_s="<<best_lag<<" residual_mean_Hz="<<best_mean<<" rms_Hz="<<best_rms<<" matched_frames="<<best_n<<"\n";
 for(double lo=pts.front().t;lo<pts.back().t;lo+=30.){double br=1e99,bl=0,bm=0;int bn=0;for(double lag=-3.;lag<=3.0001;lag+=.05){double s=0,s2=0;int n=0;for(auto&q:pts)if(q.t>=lo&&q.t<lo+30.){auto it=upper_bound(c.commands.begin(),c.commands.end(),make_pair(q.t+lag,1e20));if(it==c.commands.begin())continue;double e=q.hz+prev(it)->second-line;if(abs(e)>105)continue;s+=e;s2+=e*e;n++;}if(n>40){double r=sqrt(s2/n);if(r<br){br=r;bl=lag;bm=s/n;bn=n;}}}if(bn)cout<<"segment_start="<<lo<<" best_lag_s="<<bl<<" residual_mean_Hz="<<bm<<" rms_Hz="<<br<<" n="<<bn<<"\n";}
 for(size_t i=0;i<pts.size();i+=max<size_t>(1,pts.size()/24)){auto&q=pts[i];auto it=upper_bound(c.commands.begin(),c.commands.end(),make_pair(q.t+best_lag,1e20));double dial=it==c.commands.begin()?NAN:prev(it)->second;cout<<q.t<<"\tline_audio_hz="<<q.hz<<"\tdial_hz="<<dial<<"\tRF_est="<<q.hz+dial<<"\tresidual="<<q.hz+dial-line<<"\tpeak_db="<<q.db<<"\n";}
 return 0;
}catch(exception&e){cerr<<"line: "<<e.what()<<'\n';return 1;}
