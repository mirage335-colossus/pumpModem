#define main prior_project_main
#include "../project.cpp"
#include <random>
#include <set>
#undef main
extern "C" { void* fftwf_plan_dft_r2c_1d(int,float*,float (*)[2],unsigned); void fftwf_execute(void*); void fftwf_destroy_plan(void*); }
using namespace std;
namespace {
constexpr int N=24000, NB=N/2+1, RATE=48000, GROUPS=5;
constexpr double LIGHT=299792.458, FIRST=1798517258.44, CADENCE=1.05, DUR=.5;
constexpr double RFMIN=90., RFMAX=23000.;
struct Probe { int i, group; double utc, end, uplink; bool tx=true; };
struct Band { bool have=false; double dial=0,q=1,shift=0; vector<float> contrast; };
struct Slot { Probe p; vector<Band> bands; };
struct Candidate { double intercept, active=-1e9, blank=-1e9, diff=-1e9, group[4]={}; int counts[5]={}; };
vector<Probe> read_plan(const string& path){
 ifstream f(path);if(!f)throw runtime_error("cannot open timeline.tsv");string line;getline(f,line);vector<Probe> out;int seen[35]={};
 while(getline(f,line)){istringstream s(line);double a,b,rf;string label,file;size_t frames;if(!(s>>a>>b>>label>>rf>>frames>>file))continue;if(!label.starts_with("GRID-"))continue;int i=stoi(label.substr(5));if(i<0||i>34)continue;if(i>=14&&i<=20)throw runtime_error("timeline unexpectedly includes blank GRID slot");if(seen[i]++)throw runtime_error("duplicate grid index");if(abs((a-(FIRST+CADENCE*i)))>.0001||abs((b-a)-DUR)>.0001||frames!=N)throw runtime_error("unexpected grid timing or size");out.push_back({i,i/7,a,b,rf,true}); }
 if(out.size()!=28)throw runtime_error("expected the 28 scheduled GRID-0..34 rows excluding 14..20");
 for(int i=0;i<35;i++)if((i>=14&&i<=20)?seen[i]:!seen[i])throw runtime_error("grid index coverage mismatch");
 return out;
}
set<int> executed_slots(const string& path){
 ifstream f(path);if(!f)throw runtime_error("cannot open station-live.log");set<int> played;string line;
 while(getline(f,line)){istringstream s(line);double utc;string a,b;int i;if(!(s>>utc>>a>>b>>i))continue;if(a=="GRID"&&b=="drain"&&i>=0&&i<=34)played.insert(i);}
 return played;
}
double range_q(const Capture& c,double t){double x=t-c.orbit_epoch;auto i=long(floor(x));if(i<0||i+1>=long(c.range_rates.size()))throw runtime_error("missing orbit range-rate coverage");return 1.-lerp(c.range_rates[i],c.range_rates[i+1],x-i)/LIGHT;}
double dial_at(const Capture& c,double t){auto i=upper_bound(c.commands.begin(),c.commands.end(),make_pair(t,1e12));if(i==c.commands.begin())throw runtime_error("missing SDR dial command for slot");return prev(i)->second;}
void make_spectra(const Capture& c,vector<Probe> plan,vector<Slot>& rows){
 vector<float> in(N),win(N);vector<array<float,2>> out(NB);auto fft=fftwf_plan_dft_r2c_1d(N,in.data(),reinterpret_cast<float(*)[2]>(out.data()),64);if(!fft)throw runtime_error("FFTW plan failed");
 for(int i=0;i<N;i++)win[i]=.5f-.5f*cos(2*pi*i/(N-1));
 constexpr array<double,5> shifts{-0.20,-0.10,0.,0.10,0.20};
 for(auto p:plan){Slot row;row.p=p;
  for(double shift:shifts){Band band;band.shift=shift;double mid=(p.utc+p.end)/2+shift;long center=lround((mid-c.epoch)*RATE),first=center-N/2;if(first<0||first+N>long(c.audio.size())){row.bands.push_back(move(band));continue;}
   band.have=true;band.dial=dial_at(c,mid);band.q=range_q(c,mid);for(int i=0;i<N;i++)in[i]=float(c.audio[first+i])*win[i];fftwf_execute(fft);
   vector<float> power(NB);for(int k=0;k<NB;k++)power[k]=out[k][0]*out[k][0]+out[k][1]*out[k][1];
   band.contrast.resize(NB,-30.f);array<float,20> ref{};
   for(int k=40;k<NB-40;k++){
    int z=0;for(int d=-30;d<=30;d+=2)if(abs(d)>=12)ref[z++]=power[k+d];
    nth_element(ref.begin(),ref.begin()+ref.size()/2,ref.end());float bg=max(1.f,ref[ref.size()/2]);
    float sig=max({power[k-1],power[k],power[k+1]});band.contrast[k]=clamp(10.f*log10(max(1.f,sig)/bg),-24.f,52.f);
   }
   row.bands.push_back(move(band));
  }
  rows.push_back(move(row));
 }
 fftwf_destroy_plan(fft);
}
float score_at(const Slot& s,double intercept,int sign,double tol){
 float best=-1e9;
 for(const auto& band:s.bands){if(!band.have)continue;double rf=intercept+sign*s.p.uplink,audio=rf*band.q-band.dial;if(audio<RFMIN||audio>RFMAX)continue;
  int lo=max(40,int(floor((audio-tol)*N/RATE))),hi=min(NB-41,int(ceil((audio+tol)*N/RATE)));if(lo>hi)continue;
  for(int k=lo;k<=hi;k++)best=max(best,band.contrast[k]);
 }
 return best>-1e8?best:NAN;
}
Candidate evaluate(const vector<Slot>& rows,double a,int sign,double tol){
 Candidate c;c.intercept=a;double act=0,blank=0;int na=0,nb=0;int per[4]={0};double gs[4]={};
 for(const auto&s:rows){auto v=score_at(s,a,sign,tol);if(!isfinite(v))continue;if(s.p.group==2||!s.p.tx){blank+=v;nb++;}else{int g=s.p.group<2?s.p.group:s.p.group-1;gs[g]+=v;per[g]++;act+=v;na++;}}
 int covered=0;double groupSum=0;for(int g=0;g<4;g++){c.counts[g]=per[g];if(per[g]){c.group[g]=gs[g]/per[g];groupSum+=c.group[g];covered++;}}
 if(nb<1||na<3||covered<3)return c;
 c.active=groupSum/covered; c.blank=blank/nb; c.diff=c.active-c.blank; return c;
}
vector<Candidate> rank_all(const vector<Slot>&rows,int sign,double tol,double low,double high){vector<Candidate> v;for(double a=low;a<=high+.01;a+=25){auto c=evaluate(rows,a,sign,tol);if(c.diff>-1e8)v.push_back(c);}sort(v.begin(),v.end(),[](auto&a,auto&b){return a.diff>b.diff;});return v;}
void print_rank(const vector<Candidate>& v,string dir,double tol){cout<<"# model="<<dir<<" tolerance_hz="<<tol<<"\nintercept_hz\tactive_mean_db\tblank_mean_db\tdifference_db\tG0_db\tG1_db\tG2_db\tG3_db\tcounts\n";vector<double>keep;int n=0;for(auto&c:v){if(any_of(keep.begin(),keep.end(),[&](double x){return abs(x-c.intercept)<250;}))continue;keep.push_back(c.intercept);cout<<fixed<<setprecision(2)<<c.intercept<<'\t'<<c.active<<'\t'<<c.blank<<'\t'<<c.diff;for(auto x:c.group)cout<<'\t'<<x;cout<<'\t'<<c.counts[0]<<','<<c.counts[1]<<','<<c.counts[2]<<','<<c.counts[3]<<'\n';if(++n==12)break;}}
void run_capture(const string&dir,const string&site,const string&timeline,const string&log){
 auto plan=read_plan(timeline);if(log!="-"){auto played=executed_slots(log);for(auto&p:plan)p.tx=played.contains(p.i);}
 array<double,7> control_rf{};for(auto&p:plan)if(p.i<7)control_rf[p.i]=p.uplink;
 vector<Probe> all=plan;double base=FIRST;for(int i=14;i<=20;i++)all.push_back({i,2,base+CADENCE*i,base+CADENCE*i+DUR,control_rf[i%7],false});sort(all.begin(),all.end(),[](auto&a,auto&b){return a.i<b.i;});
 auto* buf=cout.rdbuf(cerr.rdbuf());auto capture=load_capture(dir,site);cout.rdbuf(buf);vector<Slot> rows;make_spectra(capture,all,rows);
 cout<<"site="<<site<<" capture_epoch="<<fixed<<setprecision(4)<<capture.epoch<<" capture_end="<<capture.epoch+capture.audio.size()/double(RATE)<<" planned="<<plan.size()<<" enabled="<<count_if(plan.begin(),plan.end(),[](auto&p){return p.tx;})<<"\n";
 cout<<"# Per-slot strongest audio-frequency lines. These are context only, not mappings.\nslot\tutc\tplanned_uplink_hz\tlogged_tx\treceiver_dial_hz\tpeak_audio_hz\tpeak_contrast_db\tpeak_lag_s\n";
 for(auto&s:rows)if(s.p.group!=2){float peak=-1e9;double peakHz=NAN,peakDial=NAN,peakShift=NAN;for(auto&b:s.bands)if(b.have){auto it=max_element(b.contrast.begin()+40,b.contrast.begin()+NB-40);if(*it>peak){peak=*it;int k=it-b.contrast.begin();peakHz=k*double(RATE)/N;peakDial=b.dial;peakShift=b.shift;}}if(peak<-1e8){cout<<s.p.i<<'\t'<<s.p.utc<<'\t'<<s.p.uplink<<'\t'<<s.p.tx<<"\tNA\tNA\tNA\n";continue;}cout<<s.p.i<<'\t'<<fixed<<setprecision(4)<<s.p.utc<<'\t'<<setprecision(1)<<s.p.uplink<<'\t'<<s.p.tx<<'\t'<<peakDial<<'\t'<<peakHz<<'\t'<<peak<<'\t'<<peakShift<<'\n';}
 cout<<"# Inverting intercept alpha means received satellite-frame RF = alpha - uplink_hz. Non-inverting beta means received RF = beta + uplink_hz. Intercepts are site specific.\n";
 auto inv_tolerant=rank_all(rows,-1,100.,581100000.,581300000.);for(double tol:{4.,100.})print_rank(rank_all(rows,-1,tol,581100000.,581300000.),"inverting alpha",tol);if(!inv_tolerant.empty()){double a=inv_tolerant.front().intercept;cout<<"# Selected top tolerant inverting candidate, listed post-search; compare directly against published alpha 581205000.\n"<<"selected_alpha_hz="<<fixed<<setprecision(2)<<a<<"\nslot\tgroup\tlogged_tx\tuplink_hz\tpredicted_satellite_RF_hz\tselected_contrast_db\tnominal_581205_contrast_db\n";for(auto&s:rows)if(s.p.group!=2){double rf=a-s.p.uplink;float selected=score_at(s,a,-1,100.),nominal=score_at(s,581205000.,-1,100.);cout<<s.p.i<<'\t'<<s.p.group<<'\t'<<s.p.tx<<'\t'<<setprecision(1)<<s.p.uplink<<'\t'<<setprecision(1)<<rf<<'\t';if(isfinite(selected))cout<<setprecision(2)<<selected;else cout<<"NA";cout<<'\t';if(isfinite(nominal))cout<<setprecision(2)<<nominal;else cout<<"NA";cout<<'\n';}}for(double a:{581205000.,581216000.}){auto c=evaluate(rows,a,-1,100.);cout<<"# Fixed inverting alpha "<<fixed<<setprecision(2)<<a<<" dB active="<<c.active<<" blank="<<c.blank<<" difference="<<c.diff<<" group_counts="<<c.counts[0]<<","<<c.counts[1]<<","<<c.counts[2]<<","<<c.counts[3]<<"\n";cout<<"slot\tlogged_tx\tuplink_hz\tpredicted_satellite_RF_hz\tmatch_db\n";for(auto&s:rows)if(s.p.group!=2&&(s.p.uplink==435280000.||s.p.uplink==435295000.)){auto v=score_at(s,a,-1,100.);cout<<s.p.i<<'\t'<<s.p.tx<<'\t'<<fixed<<setprecision(1)<<s.p.uplink<<'\t'<<a-s.p.uplink<<'\t';if(isfinite(v))cout<<setprecision(2)<<v;else cout<<"NA";cout<<'\n';}}for(int sign:{1}){double low=-289500000.,high=-289100000.;for(double tol:{4.,100.})print_rank(rank_all(rows,sign,tol,low,high),"non-inverting beta",tol);}
}
void self_test(const string& timeline){
 Capture c;c.sample_rate=RATE;c.epoch=FIRST-1;c.orbit_epoch=FIRST-1;c.range_rates.assign(60,0.);c.commands.push_back({FIRST-1,145913500.});c.audio.resize(45*RATE);mt19937 rng(555);normal_distribution<double> noise(0,350);for(auto&v:c.audio)v=short(noise(rng));
 auto plan=read_plan(timeline);set<int> tx;for(auto&p:plan)if(p.i!=0)tx.insert(p.i);for(auto&p:plan)p.tx=tx.contains(p.i);
 constexpr double alpha=581206000.;double twopi=2*pi;
 for(auto&p:plan)if(p.tx){double af=alpha-p.uplink-145913500.;if(af<90||af>23000)continue;long a=lround((p.utc-c.epoch)*RATE),n=N;for(int k=0;k<n;k++)c.audio[a+k]=short(clamp(double(c.audio[a+k])+6200*sin(twopi*af*k/RATE),-32767.,32767.));}
 // Stationary terrestrial line persists through signal and blank controls.
 double ground=145931452.-145913500.;for(size_t i=0;i<c.audio.size();i++)c.audio[i]=short(clamp(double(c.audio[i])+2200*sin(twopi*ground*i/RATE),-32767.,32767.));
 array<double,7> control_rf{};for(auto&p:plan)if(p.i<7)control_rf[p.i]=p.uplink;vector<Probe> all=plan;for(int i=14;i<=20;i++)all.push_back({i,2,FIRST+CADENCE*i,FIRST+CADENCE*i+DUR,control_rf[i%7],false});sort(all.begin(),all.end(),[](auto&a,auto&b){return a.i<b.i;});vector<Slot> rows;make_spectra(c,all,rows);
 auto v=rank_all(rows,-1,20.,581100000.,581300000.);if(v.empty()||abs(v[0].intercept-alpha)>50||v[0].diff<10)throw runtime_error("synthetic repeat-vs-blank search failed");
 // Verify log skips are honored, independently of the in-memory signal score.
 auto log=fs::temp_directory_path()/"to108-grid-selftest.log";ofstream f(log);for(int i:tx)f<<FIRST+CADENCE*i<<" GRID drain "<<i<<" begin "<<FIRST+CADENCE*i<<" count 24000\n";f.close();auto got=executed_slots(log.string());fs::remove(log);if(got.contains(0)||got.size()!=27)throw runtime_error("station-live skip parser failed");
 cout<<"PASS synthetic alpha="<<v[0].intercept<<" active="<<v[0].active<<" blank="<<v[0].blank<<" diff="<<v[0].diff<<" skipped-slot=0"<<endl;
}
}
int main(int argc,char**argv)try{
 if(argc==3&&string(argv[1])=="--self-test"){self_test(argv[2]);return 0;}
 if(argc!=4&&argc!=5)throw runtime_error("usage: search CAPTURE_DIR SITE timeline.tsv [station-live.log|-] (or --self-test timeline.tsv)");
 run_capture(argv[1],argv[2],argv[3],argc==5?argv[4]:"-");return 0;
}catch(exception&e){cerr<<"grid-search: "<<e.what()<<endl;return 1;}
