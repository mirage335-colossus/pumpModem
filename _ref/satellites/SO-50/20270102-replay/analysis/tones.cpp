// Saved WebSDR samples only. Independent comparison against the frozen 2026 schedule fits.
#define ISS_PAIRED_PROGRAM
#include "measure.cpp"
namespace fs=filesystem;
void check(bool ok,const char* why){if(!ok)throw runtime_error(why);}
struct Run{string trial,pass,word;double lag,displacement;int time_control=0;bool difference=false;};
struct Segment{int frame;double center,slope;};
struct Tone{double utc,offset;};
struct Stats{int count=0;double target=0,bg=0;array<double,4> side{};
 void add(double p,const array<double,4>&f){++count;target+=p;bg+=accumulate(f.begin(),f.end(),0.)/4;for(int j=0;j<4;++j)side[j]+=f[j];}
};
vector<float> read(const fs::path& dir){
 static_assert(endian::native==endian::little&&sizeof(float)==4);
 auto file=dir/"capture.f32le"; auto bytes=fs::file_size(file);
 check(bytes==152ULL*rate*4,"unexpected duration");
 vector<float> x(bytes/4);ifstream f(file,ios::binary);
 check(bool(f.read(reinterpret_cast<char*>(x.data()),bytes)),"PCM read");
 return x;
}
int main(int argc,char**argv)try{
 check(argc==4,"tones trials original-SO-50-study output");
 fs::path trials=argv[1],field=argv[2],out=argv[3];
 ofstream table(out/"summary.tsv"),pts(out/"series.tsv"),rails(out/"web.tsv");
 rails<<setprecision(11)<<"trial\tsegment\tstart_s\tpeak\trms\trail_samples\tnear_99pct\tmean_5_to_6k\tfixed_grid_inside\texact_center_inside\n";
 table<<setprecision(12)<<"trial\twidth_Hz\tcomponent\tinterval\tplacements\tcenter_inside\tusable\tmean_target\tmean_flank\texcess_dB\ttotal_ratio_dB\texcess_m312\texcess_m187\texcess_p187\texcess_p312\n";
 pts<<setprecision(12)<<"trial\twindow_sample\tindex\ttone_Hz\tcarrier_Hz\twidth_Hz\tcomponent\tfft_center_Hz\ttarget\tm312\tm187\tp187\tp312\n";
 vector<float> buf(nfft),window(n);vector<complex<float>> result(bins);double normw=0;
 for(int i=0;i<n;++i){window[i]=.5-.5*cos(2*numbers::pi*(i+.5)/n);normw+=window[i]*window[i];}
 auto fft=fftwf_plan_dft_r2c_1d(nfft,buf.data(),result.data(),64);check(fft,"FFTW plan");
 vector<Run> runs;
 for(string trial:{"AR-1807A-raw","AR-1807A-0","AR24-n0","AR24-n1","AR24-n3"})
    runs.push_back({trial,"1807","A",.064,-3187.5});
 for(string trial:{"AR24-n1","AR24-n3"})runs.push_back({trial,"1807","A",.064,-3187.5,0,true});
 runs.push_back({"AR-1807A-raw","1807","A",.064,-3187.5,28});
 for(int delay:{0,28}){
    runs.push_back({"AR-1629A-raw","1629","A",.056,-3265.625,delay});
    runs.push_back({"AR-1629B-raw","1629","B",.056,-3093.75,delay});
    runs.push_back({"NY-1629B-raw","1629","B",.096,-2906.25,delay});
 }
 for(auto run:runs){
    auto dir=trials/run.trial;
    auto x=read(dir);
    auto label=run.trial+(run.time_control?"-late":"")+(run.difference?"-delta":"");
    if(run.difference){
       auto y=read(trials/"AR24-n0");for(size_t i=0;i<x.size();++i)x[i]-=y[i];
    }
    ifstream map(dir/"capture.tsv"),ref(field/("20261229-"+run.pass)/"recordings"/(run.word+".tones.tsv"));
    string line;getline(ref,line);array<Tone,640> tones;
    for(auto&t:tones){
      int idx;double duration;
      check(bool(ref>>t.utc>>duration>>idx>>t.offset)&&duration==.032&&t.offset>=400&&t.offset<=1337.5,"reference");
    }
    vector<Segment> model;double source=0;
    getline(map,line);int frames=0;
    while(getline(map,line)){
       istringstream row(line);int seq,frame,at,size;string utc,junk;
       check(bool(row>>seq>>frame>>utc>>junk>>junk>>junk>>junk>>junk>>at>>size)&&frames==at,"map");
       if(size==0)continue;
       if(!seq)source=stod(utc);
       double offset,slope,center;
       check(abs(stod(utc)-source-at/double(rate))<1.e-6&&bool(row>>junk>>offset>>slope),"tuning");
       for(int j=14;j<=26;++j)row>>junk;
       check(bool(row>>center)&&abs(center-12000.-offset)<.01,"audio center");
       model.push_back({at,center+100,slope});frames+=size;
    }
    check(frames==int(x.size())&&llround((tones[0].utc-source)*rate)==24*rate,"clock coverage");
    size_t segment=0;
    constexpr int groups=27;
    array<string,groups> group{"full","odd","first448","fade96","tail96","even","selected32"};
    for(int i=0;i<20;++i)group[7+i]="s"+to_string(i);
    const array<string,4> names{"upper","carrier","lower","second_upper"};
    struct Row {int total=0,inside=0; Stats p;};
    Row sums[2][4][groups]{};
    bool clipped=run.pass=="1629";
    bool web=run.trial.ends_with("-raw") && !run.time_control;
    double peak=0,square=0,remote=0;int rail=0,near=0,fixed=0,dynamic=0;
    for(int i=0;i<640;++i){
       const auto& tone=tones[i];
       int mid=llround((tone.utc-source+run.lag+run.time_control+.016)*rate),at=mid-n/2;
       check(at>=0&&at+n<=frames,"measurement bounds");
       while(segment+1<model.size()&&model[segment+1].frame<=mid)++segment;
       auto seg=model[segment];double carrier=seg.center+(mid-seg.frame)*seg.slope/rate+run.displacement;
       for(int j=0;j<n;++j)buf[j]=x[at+j]*window[j];
       fftwf_execute(fft);Frame frame{};
       for(int j=0;j<bins;++j)frame.p[j]=norm(result[j])*2/(nfft*normw);
       if(web){
          for(int k=mid-768;k<mid+768;++k){
             auto v=x[k];peak=max(peak,abs(double(v)));square+=double(v)*v;
             rail+=v==-1.f||v==32767.f/32768;near+=abs(v)>=.99;
          }
          remote+=band(frame,440,39);
          fixed+=(clipped?2500:5000)+run.displacement+tone.offset>=80;
          dynamic+=carrier+tone.offset>=80;
          if((i+1)%32==0){
             rails<<label<<'\t'<<i/32<<'\t'<<(i/32)*1.024<<'\t'<<peak<<'\t'<<sqrt(square/49152)
                  <<'\t'<<rail<<'\t'<<near<<'\t'<<remote/32<<'\t'<<fixed<<'\t'<<dynamic<<'\n';
             peak=square=remote=0;rail=near=fixed=dynamic=0;
          }
       }
       const array<double,4> center{carrier+tone.offset,carrier,carrier-tone.offset,carrier+2*tone.offset};
       for(int component=0;component<(clipped||run.difference?1:4);++component){
          int k=lround(center[component]/df);
          for(int j=0;j<2;++j){
             int b=j?7:4;double width=df*(2*b+1);
             bool inside=center[component]>=80&&center[component]<=11500;
             bool valid=inside&&(k-25-b-.5)*df>=80&&(k+25+b+.5)*df<=11500;
             double target=0;array<double,4> flank{};
             if(valid){
                target=band(frame,k,b);int u=0;
                for(int d:{-25,-15,15,25})flank[u++]=band(frame,k+d,b);
                if(!run.difference&&!run.time_control&&component==0){
                   pts<<label<<'\t'<<at<<'\t'<<i<<'\t'<<tone.offset<<'\t'<<carrier<<'\t'<<width<<'\t'<<names[component]<<'\t'<<k*df<<'\t'<<target;
                   for(auto p:flank)pts<<'\t'<<p;
                   pts<<'\n';
                }
             }
             for(int g:{0,i%2?1:5,i<448?2:i<544?3:4,i>=224&&i<256?6:-1,7+i/32}){
                if(g<0)continue;
                auto& v=sums[j][component][g];++v.total;v.inside+=inside;
                if(valid)v.p.add(target,flank);
             }
          }
       }
    }
    for(int j:{0,1})for(int c=0;c<4;++c)for(int g=0;g<groups;++g){
       auto& v=sums[j][c][g];const auto& p=v.p;
       if(!v.total)continue;
       table<<label<<'\t'<<(j?187.5:112.5)<<'\t'<<names[c]<<'\t'<<group[g]<<'\t'<<v.total<<'\t'<<v.inside<<'\t'<<p.count;
       if(!p.count)table<<"\tnan\tnan\tnan\tnan\tnan\tnan\tnan\tnan";
       else{
          table<<'\t'<<p.target/p.count<<'\t'<<p.bg/p.count<<'\t'<<snr(p.target,p.bg)<<'\t'<<10*log10(p.target/p.bg);
          for(double f:p.side)table<<'\t'<<snr(p.target,f);
       }
       table<<'\n';
    }
    cerr<<"measured "<<label<<'\n';
 }
 fftwf_destroy_plan(fft);table.close();pts.close();rails.close();check(table.good()&&pts.good()&&rails.good(),"writing tables");
}catch(const exception&e){cerr<<e.what()<<'\n';return 1;}
