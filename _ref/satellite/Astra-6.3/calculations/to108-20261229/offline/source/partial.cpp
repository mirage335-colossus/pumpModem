// Offline diagnostic only. Equal weight over all public 32-tone alternatives.
// Conditional contrast, not a statistical detection threshold or decoder.
#define main earlier_detector_entry
#include "fragments/detect.cpp"
#undef main
using namespace std;
#ifndef LAG_SECONDS
#define LAG_SECONDS 1
#endif
constexpr int M=2*N, HALF=M/2+1, DT=384, SKIP=4, NL=125*LAG_SECONDS, NS=656, WIDTH=NS*2+1;
constexpr double step=double(RATE)/M, center=145925000., dial=145913500.;
constexpr int centerBin=(center-dial)/step, points=1760, groups=points/16;
constexpr array<int,4> spans={points,128,64,32};
#include "dial_model.inc"
struct Best {float score=-1.e6;int from=0,lag=0;};
int main(int argc,char**argv)try{
 if(argc!=5&&argc!=6)throw runtime_error("partial CAPTURE_PREFIX nominal_start reference.tsv PREFIX [relative_center_hz]");
 int off=argc==6?stoi(argv[5]):0;
 if(off!=0&&abs(off)!=20500)throw runtime_error("unexpected offset");
 auto cap=string(argv[1]);double utc=stod(argv[2]);auto tones=read_ref(argv[3]);
 if(tones.size()!=points)throw runtime_error("wrong reference length");
 vector<int> bins;
 for(int i=0;i<points;i++){
  auto &t=tones[i];const double k=(t.rf-center)/step;
  if(abs(t.t-.032*i)>1e-5||abs(t.dur-.032)>1e-5||abs(k-round(k))>1.e-5||int(round(k))%4||k< -64||k>60)throw runtime_error("unexpected source grid");
  bins.push_back(lround(k));
 }
 auto packets=read_packets(cap+".packets.tsv");bool compressed=!fs::exists(cap+".s16");
 vector<double> origins;
 for(auto& p:packets)origins.push_back(p.utc-double(audio_samples_for_bytes(p.bytes,compressed))/RATE);
 sort(origins.begin(),origins.end());double epoch=origins[origins.size()/100]-(compressed?.17:.10);
 long first=lround((utc-epoch)*RATE)-NL*DT;constexpr int nr=(points-1)*SKIP+2*NL+1;
 vector<int16_t> wave((nr-1)*DT+N);
 {
  auto a=compressed?read_audio(cap+".adpcm"):read_s16(cap+".s16");
  if(first<0||first+wave.size()>a.size())throw runtime_error("missing full lag coverage");
  copy_n(a.data()+first,wave.size(),wave.data());
 }
 vector<float> in(M),window(N);vector<array<float,2>> out(HALF);
 auto plan=fftwf_plan_dft_r2c_1d(M,in.data(),reinterpret_cast<float(*)[2]>(out.data()),FFTW_ESTIMATE);
 if(!plan)throw runtime_error("no FFT");
 for(int i=0;i<N;i++)window[i]=.5-.5*cos(PI*min({1.,i/120.,(N-1-i)/120.}));
 constexpr int guard=12, padded=WIDTH+2*guard;
 static_assert(centerBin-NS-guard-64>0 && centerBin+NS+guard+60<HALF-1);
 struct Row{array<float,HALF> envelope;array<float,padded> mean,inverse;};
 vector<Row> rows(nr);
 for(int r=0;r<nr;r++){
  auto &row=rows[r];for(int i=0;i<N;i++)in[i]=wave[r*DT+i]*window[i];
  fftwf_execute(plan);
  array<double,HALF> p{};
  for(int i=0;i<HALF;i++)p[i]=out[i][0]*out[i][0]+out[i][1]*out[i][1];
  for(int i=1;i<HALF-1;i++)row.envelope[i]=sqrt(p[i-1]+p[i]+p[i+1]);
  for(int mod=0;mod<4;mod++){
   double a=0,b=0;
   for(int j=mod;j<padded;j+=4){
    int k=centerBin-NS+j-guard;
    if(j<4){for(int q=k-64;q<=k+60;q+=4){double v=row.envelope[q];a+=v;b+=v*v;}}
    else{double v=row.envelope[k-68],u=row.envelope[k+60];a+=u-v;b+=u*u-v*v;}
    row.mean[j]=a/32.;row.inverse[j]=1./sqrt(max(1.,b/32.-a*a/1024.));
    if(r%571==0){
      double m=0.,ss=0.;
      for(int q=k-64;q<=k+60;q+=4)m+=row.envelope.at(q)/32.;
      for(int q=k-64;q<=k+60;q+=4){double e=row.envelope.at(q)-m;ss+=e*e/32.;}
      const double sinv=1./sqrt(max(1.,ss));
      if(abs(row.mean[j]-m)>1.e-6*max(1.,m)||abs(row.inverse[j]-sinv)>1.e-6*sinv)
       throw runtime_error("window normalization failed direct check");
    }
   }
  }
 }
 fftwf_destroy_plan(plan);
 cout<<fixed<<setprecision(4)<<"capture="<<cap<<" epoch="<<epoch<<" nominal_time="<<utc<<" grid_hz="<<step<<" lag_step=.008 sequence_len="<<points<<" lag_limit="<<LAG_SECONDS<<"s\n";
 // Sweep the entire displacement and lag grid, for both translation signs.
 for(int sense:{1,-1}){
  array<int,points> adjust{};
  if(auto lead=getenv("TO108_TX_LEAD")){
   DialModel model(cap,stod(lead));vector<double> f;
   for(int i=0;i<points;++i){
    double d=model.residual(i,utc,off,sense);f.push_back(d);adjust[i]=lround(d/step);
    if(abs(adjust[i])>guard)throw runtime_error("model shifted out of bounds");
   }
   sort(f.begin(),f.end());
   cerr<<"TX_ack_advance_s="<<lead<<" sense="<<sense<<" receiver_plus_transmitter_residual_Hz(min,p50,max) "<<f.front()<<" "<<f[points/2]<<" "<<f.back()<<endl;
  }
  size_t checks=0;
  double largest=0.;
  array<array<Best,WIDTH>,4> tops{};
  vector<array<float,WIDTH>> cum(groups+1);
  for(int lag=-NL;lag<=NL;lag++){
   for(int g=0;g<groups;g++){
    auto& s=cum[g+1];s=cum[g];
    for(int i=16*g;i<16*g+16;i++){
     auto &row=rows[i*SKIP+NL+lag];
     // True noninversion mirrors the placement. Shift the normalization
     // alphabet too, since the 32-bin set is asymmetric by one bin.
     int pos=(sense==1?bins[i]:-bins[i]-4)+adjust[i];
     auto *v=row.envelope.data()+centerBin-NS+pos;
     const auto first=guard+adjust[i];
     const float*mu=row.mean.data()+first,*iv=row.inverse.data()+first;
     if(lag==0){
      for(int d:{0,1,NS,WIDTH-12,WIDTH-2,WIDTH-1}){
       // Directly enumerate the transmitted alphabet in both frequency senses.
       int base=centerBin-NS+d+adjust[i]-(sense==1?0:4);
       double sum=0,sum2=0;
       for(int symbol=0;symbol<32;++symbol){
        double e=row.envelope.at(base+sense*(4*symbol-64));sum+=e;sum2+=e*e;
       }
       double avg=sum/32.,sigma=sqrt(max(1.,sum2/32.-avg*avg));
       double z=(row.envelope.at(base+sense*bins[i])-avg)/sigma;
       double diff=abs((v[d]-mu[d])*iv[d]-z);
       if(!isfinite(diff)||diff>1.e-4)throw runtime_error("direct 32-symbol check failed");
       largest=max(largest,diff);++checks;
      }
     }
     for(int d=0;d<WIDTH;d++)s[d]+=(v[d]-mu[d])*iv[d];
    }
    for(int m=0;m<4;m++){
     const int l=spans[m]/16;
     if(g+1<l)continue;
     auto &pre=cum[g+1-l];auto &h=tops[m];
     for(int d=0;d<WIDTH;d++){
      auto value=s[d]-pre[d];
      if(value>h[d].score)h[d]={value,16*(g+1-l),lag};
     }
    }
   }
  }
  cerr<<"direct_32_symbol_checks "<<checks<<" sense "<<sense<<" max_error "<<largest<<endl;
  ofstream detail(string(argv[4])+(sense==1?"-inverting.tsv":"-other.tsv"));
  detail<<"offset_hz\ttone_count\tbest_stat\tfrom_s\tlag_s\n"<<fixed<<setprecision(4);
  for(int m=0;m<4;m++){
   const int len=spans[m];auto &h=tops[m];
   vector<int> rank(WIDTH);iota(rank.begin(),rank.end(),0);
   auto emit=[&](ostream& os,int d){auto &p=h[d];os<<off+(d-NS-(sense==1?0:4))*step<<"\t"<<len<<"\t"<<p.score/sqrt(len)<<"\t"<<p.from*.032<<"\t"<<p.lag*.008<<"\n";};
   for(int d=0;d<WIDTH;d++)emit(detail,d);
   sort(rank.begin(),rank.end(),[&](int a,int b){return h[a].score>h[b].score;});
   vector<int> used;
   for(int d:rank){
    if(any_of(used.begin(),used.end(),[d](int a){return abs(d-a)<6;}))continue;
    used.push_back(d);cout<<(sense==1?"inverting":"other")<<"\t"<<used.size()<<"\t";emit(cout,d);
    if(used.size()==6)break;
   }
  }
 }
 return 0;
}catch(exception&e){cerr<<e.what()<<"\n";return 1;}
