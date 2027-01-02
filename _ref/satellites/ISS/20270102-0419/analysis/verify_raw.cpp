// Offline source equality and sample-clock audit for the early North Texas GUI input.
#define ISS_PAIRED_PROGRAM
#include "measure.cpp"
namespace fs=std::filesystem;
int main(int argc,char**argv)try{
 if(argc!=4)throw runtime_error("verify_raw replay_dir source.adpcm Ntx-historical.tsv");
 static_assert(endian::native==endian::little&&sizeof(float)==4);
 fs::path dir=argv[1];ifstream map(dir/"capture.tsv"),audio(dir/"capture.f32le",ios::binary);
 auto bytes=fs::file_size(dir/"capture.f32le");
 if(!bytes||bytes%4)throw runtime_error("invalid size");
 vector<float> samples(bytes/4);
 if(!audio.read(reinterpret_cast<char*>(samples.data()),bytes))throw runtime_error("short PCM read");
 size_t first=0,frames=0,seq=0;
 double epoch=0;
 string line;getline(map,line);
 while(getline(map,line)){
    istringstream r(line);size_t index,frame,offset,count;string utc,dummy;
    if(!(r>>index>>frame>>utc>>dummy>>dummy>>dummy>>dummy>>dummy>>offset>>count))throw runtime_error("invalid sample map");
    if(!seq){first=frame;epoch=stod(utc)-frame/double(rate);}
    if(seq++!=index||frame!=first+frames||offset!=frames||count>samples.size()-frames)throw runtime_error("frame discontinuity");
    if(count&&abs(stod(utc)-epoch-frame/double(rate))>1.e-6)throw runtime_error("timestamp discontinuity");
    frames+=count;
 }
 if(frames!=samples.size())throw runtime_error("incomplete mapping");
 auto source=matrix_field::read_adpcm(argv[2],((first+frames+2001)/2002)*1009);
 for(size_t i=0;i<frames;++i)if(samples[i]!=source.at(first+i)/32768.f)throw runtime_error("sample mismatch");
 cout<<setprecision(17)<<"exact_samples="<<frames<<" first_source_frame="<<first<<" raw_epoch="<<epoch<<'\n';
 vector<float> buf(nfft),window(n);vector<complex<float>> out(bins);double normw=0;
 for(int i=0;i<n;++i){window[i]=.5-.5*cos(2*numbers::pi*(i+.5)/n);normw+=window[i]*window[i];}
 auto fft=fftwf_plan_dft_r2c_1d(nfft,buf.data(),out.data(),64);if(!fft)throw runtime_error("FFTW plan");
 ifstream table(argv[3]);getline(table,line);Cell sums[2][2]{};
 double min_lag=1e6,max_lag=-1e6;
 while(getline(table,line)){
    istringstream row(line);size_t frame,index;double utc,target,hz,width,target_power,n1,n2,n3,n4;
    if(!(row>>frame>>utc>>index>>target>>hz>>width>>target_power>>n1>>n2>>n3>>n4))throw runtime_error("missing observations");
    if(frame<first||frame+n>first+frames||index>=640)throw runtime_error("frame out of range");
    const auto mid=frame+n/2;
    double lag=epoch+mid/double(rate)-(1798864357.376+.016+index*.032);
    min_lag=min(min_lag,lag);max_lag=max(max_lag,lag);
    int k=lround(hz/df),j=width>150,bins_each=j?7:4;
    if(k<64||k>=bins-64)throw runtime_error("frequency out of range");
    Frame f{};
    for(int i=0;i<n;++i)buf[i]=samples[frame-first+i]*window[i];
    fftwf_execute(fft);
    for(int i=0;i<bins;++i)f.p[i]=norm(out[i])*2/(nfft*normw);
    double c=band(f,k,bins_each),bg=noise(f,k,bins_each);
    if(abs(c-target_power)>1.e-11||abs(bg-(n1+n2+n3+n4)/4)>1.e-11)throw runtime_error("power mismatch");
    for(int late=0;late<=(index>=480);++late){
        auto&r=sums[j][late];r.c+=c;r.b+=bg;++r.m;
    }
 }
 fftwf_destroy_plan(fft);
 cout<<"raw_minus_ideal_midpoint_ms="<<min_lag*1000<<".."<<max_lag*1000<<'\n';
 for(int j=0;j<2;++j)for(int late=0;late<2;++late){
    auto&u=sums[j][late];double width=j?187.5:112.5;
    if(u.m!=(late?160:640))throw runtime_error("missing windows");
    const double s=snr(u.c,u.b);
    cout<<"width="<<width<<" final160="<<late<<" windows="<<u.m<<" snr="<<s
        <<" mean_noise="<<u.b/u.m<<" equiv_2500="<<s-10*log10(2500/width)<<'\n';
 }
}catch(const exception&e){cerr<<e.what()<<'\n';return 1;}
