#define main prior_project_main
#include "../project.cpp"
#undef main
extern "C" {
void* fftwf_plan_dft_r2c_1d(int,float*,float (*)[2],unsigned);
void fftwf_execute(void*);
void fftwf_destroy_plan(void*);
}
using namespace std;
int main(int argc,char**argv) try {
 if(argc!=5)throw runtime_error("usage: spectrum CAPTURE_DIR FW|NM|NTX BEGIN_UNIX END_UNIX");
 const string dir=argv[1], site=argv[2]; double begin=stod(argv[3]),end=stod(argv[4]);
 if(!isfinite(begin)||!isfinite(end)||end<=begin||end-begin>1000)throw runtime_error("bad UTC bounds");
 auto* outbuf=cout.rdbuf(cerr.rdbuf()); auto c=load_capture(dir,site); cout.rdbuf(outbuf); const int n=12000,bins=n/2+1,hop=6000;
 double q0=0,q1=0; vector<float> in(n),window(n); vector<array<float,2>> out(bins);
 auto plan=fftwf_plan_dft_r2c_1d(n,in.data(),reinterpret_cast<float(*)[2]>(out.data()),64);
 if(!plan)throw runtime_error("FFTW plan unavailable");
 for(int i=0;i<n;i++)window[i]=.5f-.5f*cos(2*pi*i/(n-1));
 // Output is directed to standard output so the caller chooses an evidence path.
 cout<<fixed<<setprecision(6)<<"utc\trf_sat_frame_hz\trel_db\n";
 const double first=max(begin,c.epoch+n/2.0/c.sample_rate), last=min(end,c.epoch+(c.audio.size()-n/2.0)/c.sample_rate);
 if(last<=first)throw runtime_error("capture does not cover requested interval");
 vector<double> med;
 for(double t=first;t<=last;t+=double(hop)/c.sample_rate){
   long center=lround((t-c.epoch)*c.sample_rate); long left=center-n/2;
   if(left<0||left+n>long(c.audio.size()))continue;
   double pos=t-c.orbit_epoch; auto j=long(floor(pos));
   if(j<0||j+1>=long(c.range_rates.size()))continue;
   double rr=lerp(c.range_rates[j],c.range_rates[j+1],pos-j),q=1-rr/299792.458;
   auto command=upper_bound(c.commands.begin(),c.commands.end(),make_pair(t,1e12)); if(command==c.commands.begin())continue;
   double dial=prev(command)->second;
   for(int i=0;i<n;i++)in[i]=float(c.audio[left+i])*window[i]; fftwf_execute(plan);
   med.clear();
   vector<pair<double,double>> cells; cells.reserve(9000);
   for(int k=50;k<bins-50;k+=2){
    double hz=double(k)*c.sample_rate/n; if(hz>23000)break;
    double amp=hypot(out[k][0],out[k][1])*2.0/(n*32768.0);
    double db=20*log10(max(amp,1.e-9));med.push_back(db);
    double rf=(dial+hz)/q;
    if(rf>=145900000&&rf<=145950000)cells.emplace_back(rf,db);
   }
   if(med.empty())continue;
   nth_element(med.begin(),med.begin()+med.size()/2,med.end());double floor=med[med.size()/2];
   for(auto [rf,db]:cells)cout<<t<<'\t'<<rf<<'\t'<<clamp(db-floor,-20.0,65.0)<<'\n';
 }
 fftwf_destroy_plan(plan);return 0;
} catch(exception const&e){cerr<<e.what()<<'\n';return 1;}
