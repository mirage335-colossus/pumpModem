// Exact-input comparison only. Neither the simulated receiver nor live operation uses this table.
#define ISS_PAIRED_PROGRAM
#include "../measure.cpp"
namespace fs=filesystem;
constexpr int first=927743, placements=640, length=1536, total=placements*length;
void require(bool b,const char* msg){if(!b)throw runtime_error(msg);}
vector<float> read(const fs::path &p){
 static_assert(endian::native==endian::little&&sizeof(float)==4);
 auto bytes=fs::file_size(p);
 require(bytes==7967999*4,"unexpected sample count");
 vector<float> x(bytes/4);ifstream f(p,ios::binary);
 require(bool(f.read(reinterpret_cast<char*>(x.data()),bytes)),"short read");
 return x;
}
struct Power {double target=0,flanks=0,wrong=0,wrong_flanks=0;
 void add(const Frame& f,int k,int alt,int b){
    target+=band(f,k,b);flanks+=noise(f,k,b);wrong+=band(f,alt,b);wrong_flanks+=noise(f,alt,b);
 }
};
struct Group { Power mix,bg,added; };
using Results=array<array<Group,5>,2>;
double db(double x,double y){return 10*log10(x/y);}
void report(const Results &set,string name,int shift,bool recorded=false){
 for(int i:{0,1})for(int q=0;q<=4;++q){
   const auto& [m,b,a]=set[i][q];int sz=q?160:640;
   cout<<name<<'\t'<<(recorded?"-":to_string(shift))<<'\t'<<(i?187.5:112.5)<<'\t'<<q<<'\t'<<sz<<'\t'
       <<m.target/sz<<'\t'<<m.flanks/sz<<'\t'<<snr(m.target,m.flanks)<<'\t'<<db(m.wrong,m.wrong_flanks);
   if(recorded)cout<<"\t-\t-\t-\t-\t-\t-\t-\t-\n";
   else cout<<'\t'<<b.target/sz<<'\t'<<b.flanks/sz<<'\t'<<a.target/sz<<'\t'<<a.flanks/sz<<'\t'
      <<db(a.target,b.target)<<'\t'<<db(a.target,b.flanks)<<'\t'<<db(a.flanks,b.flanks)<<'\t'<<db(b.target,b.flanks)<<'\n';
 }
}
int main(int argc,char**argv)try{
 require(argc==4,"compare trials controls-reference.tsv Ntx-historical.tsv");
 auto dir=fs::path(argv[1]);
 ifstream ref(argv[2]);string line;
 getline(ref,line);require(line.find("ordinal=878351611 ")!=string::npos,"incorrect reference ordinal");
 getline(ref,line);array<int,placements> pos;
 for(int i=0;i<placements;++i){
   double t,end,h,weight;int index;
   require(bool(ref>>t>>end>>h>>weight>>index)&&index==i&&abs(t-i*.032)<1.e-6,"incorrect placement");
   getline(ref,line);pos[i]=lround(h/df);
   require(h==pos[i]*df && pos[i]%5==0&&pos[i]>=-40&&pos[i]<40,"incorrect tone");
 }
 auto base=read(dir/"OR-0/capture.f32le");
 ifstream map(dir/"OR-0/capture.tsv");getline(map,line);
 int frames=0;double max_err=0;
 while(getline(map,line)){
   istringstream row(line);int seq,idx,at,size;string utc,dummy;
   require(bool(row>>seq>>idx>>utc>>dummy>>dummy>>dummy>>dummy>>dummy>>at>>size)&&frames==at,"map discontinuity");
   if(!seq)require(llround((1798864099.328-stod(utc))*rate)==first,"incorrect opening");
   frames+=size;if(frames<=first||at>=first+total)continue;
   double offset,slope;
   require(bool(row>>dummy>>offset>>slope),"missing tuning");
   max_err=max({max_err,abs(offset),abs(offset+slope*size/rate)});
 }
 require(frames==int(base.size())&&max_err<df/2,"tracking crosses nearest bin");
 cerr<<setprecision(12)<<"first="<<first<<" samples="<<total<<" max_abs_tracking_hz_bound="<<max_err<<"\n";
 cout<<setprecision(10)<<"trial\tinjected_shift_hz\twidth_hz\tquarter_0_all\tholds\tobserved_target\tobserved_flank\texcess_db\twrong_ratio_db\tbg_target\tbg_flank\tadded_target\tadded_flank\tadded_over_bg_target_db\tadded_over_bg_flank_db\tadded_flank_over_bg_flank_db\tbg_ratio_db\n";
 vector<float> buf(nfft),window(n);vector<complex<float>> out(bins);double normw=0;
 for(int i=0;i<n;++i){window[i]=.5-.5*cos(2*numbers::pi*(i+.5)/n);normw+=window[i]*window[i];}
 auto fft=fftwf_plan_dft_r2c_1d(nfft,buf.data(),out.data(),64);require(fft,"FFTW plan");
 auto power=[&](const float* x){
    Frame f{};
    for(int i=0;i<n;++i)buf[i]=x[i]*window[i];
    fftwf_execute(fft);
    for(int i=0;i<bins;++i)f.p[i]=norm(out[i])*2/(nfft*normw);
    return f;
 };
 for(auto &x:base)x*=.5f;
 for(string name:{"center","weaker","minus","plus","miss"}){
    auto mix=read(dir/name/"capture.f32le");
    const int shift=name=="minus"?-2300:name=="plus"?2300:0;
    vector<float> delta(total);double a=0,b=0,peak=0,all=0;
    for(size_t i=0;i<mix.size();++i){
       require(isfinite(mix[i])&&abs(mix[i])<=1,"clipped input");all=max(all,abs(double(mix[i])));
       if(i>=first&&i<first+total){
          delta[i-first]=mix[i]-base[i];a+=double(delta[i-first])*delta[i-first];b+=double(base[i])*base[i];
          peak=max(peak,abs(double(mix[i])));
       }else if(i<first-32768||i>=first+total+32768)require(mix[i]==base[i],"pad mismatch outside injection");
    }
    cerr<<name<<" broadband_db="<<db(a,b)<<" bg_rms="<<sqrt(b/total)<<" added_rms="<<sqrt(a/total)
        <<" peak_data="<<peak<<" peak_file="<<all<<'\n';
    Results s{};
    for(int i=0;i<placements;++i){
       int at=length*i+(length-n)/2;
       auto m=power(mix.data()+first+at),bg=power(base.data()+first+at),added=power(delta.data()+at);
       int k=lround((12000+shift)/df)+pos[i],alt=k+(pos[i]<0?40:-40);
       for(int q:{0,1+i/160})for(int j:{0,1}){
          auto&r=s[j][q];int w=j?7:4;
          r.mix.add(m,k,alt,w);r.bg.add(bg,k,alt,w);r.added.add(added,k,alt,w);
       }
    }
    report(s,name,shift);
 }
 fftwf_destroy_plan(fft);
 ifstream real(argv[3]);getline(real,line);Results s{};
 for(int i=0;i<placements;++i)for(int j:{0,1}){
    int at,index;double utc,h,z,w,c,p,r,u,v,wrong,bg;
    require(bool(real>>at>>utc>>index>>h>>z>>w>>c>>p>>r>>u>>v>>wrong>>bg)&&index==i&&w==(j?187.5:112.5),"live row");
    for(int q:{0,1+i/160}){auto&a=s[j][q].mix;a.target+=c;a.flanks+=(p+r+u+v)/4;a.wrong+=wrong;a.wrong_flanks+=bg;}
 }
 report(s,"Ntx_historical",0,true);
}catch(const exception&e){cerr<<e.what()<<'\n';return 1;}
