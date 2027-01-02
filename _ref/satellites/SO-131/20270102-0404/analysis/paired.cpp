// Exact materialized GUI input check. All timing and apertures come from fixed historical analysis.
#define SO131_PAIRED_PROGRAM
#include "measure.cpp"
#include <bit>
#include <random>
namespace fs=std::filesystem;
vector<float> read_pcm(const fs::path& dir){
 auto path=dir/"capture.f32le";auto length=fs::file_size(path);
 if(!length||length%4)throw runtime_error("invalid size");
 vector<float> values(length/4);
 ifstream f(path,ios::binary);
 if(!f.read(reinterpret_cast<char*>(values.data()),length))throw runtime_error("short file");
 return values;
}
string text_file(fs::path path){
 ifstream f(path);if(!f)throw runtime_error("missing metadata");
 return string(istreambuf_iterator<char>(f),{});
}
struct Mapping {size_t first,count;double center;};
vector<Mapping> read_map(const fs::path& d,size_t samples){
 ifstream input(d/"capture.tsv");string line;getline(input,line);vector<Mapping> result;
 size_t first=0,total=0,seq=0;
 while(getline(input,line)){
    istringstream r(line);size_t index,frame,offset,count;string dummy;
    if(!(r>>index>>frame>>dummy>>dummy>>dummy>>dummy>>dummy>>dummy>>offset>>count))throw runtime_error("invalid mapping");
    if(!seq)first=frame;
    if(seq++!=index||frame!=first+total||offset!=total||count>samples-total)throw runtime_error("frame discontinuity");
    if(count)result.push_back({frame,count,stod(line.substr(line.rfind('\t')+1))});
    total+=count;
 }
 if(total!=samples||result.empty())throw runtime_error("incomplete map");
 return result;
}
int main(int argc,char** argv)try{
 if(argc!=7&&argc!=9)throw runtime_error("paired raw-dir stress-dir AR-historical.tsv audio.adpcm rms gain [original-dir displacement]");
 static_assert(endian::native==endian::little && sizeof(float)==4);
 const fs::path raw=argv[1],stress=argv[2];
 const auto a=read_pcm(raw),b=read_pcm(stress);
 if(a.size()!=b.size())throw runtime_error("mismatched sample count");
 for(const auto file:{"session.txt","capture.tsv"})
    if(text_file(raw/file)!=text_file(stress/file))throw runtime_error("mismatched capture metadata");
 const bool tracked=argc==9;
 const double shift=tracked?stod(argv[8]):0;
 const fs::path web=tracked?fs::path(argv[7]):raw;
 const auto source=read_pcm(web);
 const auto m=read_map(raw,a.size()),ref=read_map(web,source.size());
 if(m.size()!=ref.size()||source.size()!=a.size())throw runtime_error("mismatched maps");
 for(size_t i=0;i<m.size();++i)if(m[i].first!=ref[i].first||m[i].count!=ref[i].count)throw runtime_error("frame mismatch");
 const size_t first=m.front().first,total=a.size();
 auto orig=matrix_field::read_adpcm(argv[4],((first+total+2001)/2002)*1009);
 mt19937 rng(44909);
 normal_distribution<float> draw;
 float rms=stof(argv[5]),gain=stof(argv[6]),peak=0;
 double noise_ss=0;
 for(size_t i=0;i<a.size();++i){
    if(source[i]!=orig.at(first+i)/32768.f)throw runtime_error("wrong source samples");
    const float noise=rms*draw(rng);
    if((a[i]+noise)*gain!=b[i])throw runtime_error("wrong paired noise or gain");
    peak=max(peak,abs(b[i]));noise_ss+=double(noise)*noise;
 }
 if(peak>1)throw runtime_error("clipped");
 cout<<setprecision(12)<<"tracked="<<tracked<<" displacement="<<shift<<" first_frame="<<first<<" frames="<<total<<" peak="<<peak
     <<" requested_rms="<<rms<<" measured_rms="<<sqrt(noise_ss/total)<<" gain="<<gain<<" metadata=identical source=exact noise=exact\n";
 vector<float> buf(n),w(n);vector<complex<float>> out(bins);double normw=0;
 for(int i=0;i<n;++i){w[i]=.5-.5*cos(2*numbers::pi*(i+.5)/n);normw+=w[i]*w[i];}
 auto fft=fftwf_plan_dft_r2c_1d(n,buf.data(),out.data(),64);if(!fft)throw runtime_error("fftw");
 ifstream table(argv[3]);string line;getline(table,line);Cell sums[3][2][2][2]{};
 while(getline(table,line)){
    istringstream row(line);size_t frame,index;double utc,target,hz,width,orig_c,n1,n2,n3,n4;
    if(!(row>>frame>>utc>>index>>target>>hz>>width>>orig_c>>n1>>n2>>n3>>n4))throw runtime_error("missing fields");
    if(frame<first||frame+n>first+total||index>=128)throw runtime_error("out of range");
    const auto mid=frame+n/2;
    auto segment=upper_bound(m.begin(),m.end(),mid,[](size_t key,const auto& row){return key<row.first;});
    if(segment==m.begin())throw runtime_error("missing center");
    auto idx=size_t(segment-m.begin()-1);
    if(mid>=m[idx].first+m[idx].count)throw runtime_error("midpoint gap");
    double target_bin=(hz+shift+(m[idx].center-ref[idx].center))/df;
    int k=int(floor(target_bin)),j=width>100,bins_each=j?7:2;
    if(k<64||k>=bins-64)throw runtime_error("unsafe center");
    for(int trial=0;trial<2;++trial){
       Frame f{};const auto& sample=trial?b:a;
       for(int i=0;i<n;++i)buf[i]=sample[frame-first+i]*w[i];
       fftwf_execute(fft);
       for(int i=0;i<bins;++i)f.p[i]=norm(out[i])*2/(n*normw);
       for(int delta=-1;delta<=1;++delta){
          const int at=k+delta;const double frac=target_bin-k;
          double c=lerp(band(f,at,bins_each),band(f,at+1,bins_each),frac);
          double bg=lerp(noise(f,at,bins_each),noise(f,at+1,bins_each),frac);
          if(!trial&&!tracked&&!delta&&(abs(c-orig_c)>1.e-11||abs(bg-(n1+n2+n3+n4)/4)>1.e-11))throw runtime_error("baseline powers disagree");
          for(int late=0;late<=(index>=96);++late){
           auto&r=sums[delta+1][j][late][trial];r.c+=c;r.b+=bg;++r.m;
          }
       }
    }
 }
 fftwf_destroy_plan(fft);
 for(int delta:{0,-1,1})for(int j=0;j<2;++j)for(int late=0;late<2;++late){
    auto&u=sums[delta+1][j][late][0];auto&v=sums[delta+1][j][late][1];double width=j?187.5:62.5;
    if(u.m!=(late?96:384)||u.m!=v.m)throw runtime_error("missing windows");
    const double s=snr(u.c,u.b),t=snr(v.c,v.b);
    cout<<"delta_hz="<<delta*df<<" width="<<width<<" last32="<<late<<" windows="<<u.m<<" clean="<<s<<" stress="<<t<<" loss="<<s-t
        <<" clean_B="<<u.b/u.m<<" stress_B_gain_corrected="<<v.b/v.m/(gain*gain)
        <<" stress_2500="<<t-10*log10(2500/width)<<'\n';
 }
}catch(const exception&e){cerr<<e.what()<<'\n';return 1;}
