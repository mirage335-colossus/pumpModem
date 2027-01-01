#include <csignal>
#include "matrix_field_capture.hpp"
#include <chrono>
#include <thread>
#include <iostream>
#include <iomanip>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
using C=std::complex<float>;
extern "C" {void* fftwf_plan_dft_1d(int,C*,C*,int,unsigned);void fftwf_execute(void*); void fftwf_destroy_plan(void*);}
using namespace std;
double utc(){return chrono::duration<double>(chrono::system_clock::now().time_since_epoch()).count();}
void wait_time(double t){for(double d;(d=t-utc())>0;)this_thread::sleep_for(chrono::duration<double>(min(d,.02)));}
double first_sample(string path){
 ifstream in(path);vector<double> a; double ms;long b,f;
 while(in>>ms>>b>>f){if(f!=435622000)throw runtime_error("dial changed");
 const auto n=(b/1009*1001+max(0L,b%1009-8))*2;
 a.push_back(ms*.001-n/48000.);}
 if(a.size()<100)throw runtime_error("too few packets");
 sort(a.begin(),a.end());
 cout<<"packet origin p01 "<<a[a.size()/100]<<" p99 "<<a[a.size()*99/100]<<" -0.17 assumed delay\n";
 return a[a.size()/100]-.17;
}
int main(int argc,char**argv){
 if(argc!=3)return 2;
 string stem=argv[1]; double end=stod(argv[2]);
 cout<<fixed<<setprecision(6);
 double zero=first_sample(stem+".tsv");
 ifstream file(stem+".adpcm",ios::binary);if(!file)return 3;
 constexpr int n=16384,frames=2400,step=frames*4,pad=(n-step)/2,rate=48000;
 vector<C>fft(n);auto fw=fftwf_plan_dft_1d(n,fft.data(),fft.data(),-1,64); auto bw=fftwf_plan_dft_1d(n,fft.data(),fft.data(),1,64);
 ofstream sent("sent.s16",ios::binary),log("mix.tsv"); log<<fixed<<setprecision(6);
 ifstream vfo("dial.tsv");double at=0,phase=0; int dial=0,peak=0;
 signal(SIGPIPE,SIG_IGN); while(utc()<end){
   double stamp;int hz;vfo.clear();while(vfo>>stamp>>hz){if(hz<435590000||hz>435685000){cout<<"out of band before acquisition "<<utc()<<" "<<hz<<endl;continue;}at=stamp;dial=hz;}
   if(dial>=435620000&&dial<=435650000)break;
   this_thread::sleep_for(chrono::milliseconds(150));
 }
 int fd=-1;
 struct KeepOpen { ~KeepOpen(){cout<<"input ended or unavailable "<<utc()<<endl;this_thread::sleep_for(chrono::seconds(100));} } guard;
 const double start=ceil((utc()+.04)*20)/20;
 long first=llround((start-zero)*rate); if(first<4*n)return 5;
 cout<<"start "<<start<<" frame "<<first<<" zero "<<zero<<endl;
 int16_t audio[frames]; vector<unsigned char> enc(11*1009); vector<float> decoded(11*2002);
 for(long k=0;start+k/double(rate)<end;k+=step){
  long pos=first+k-pad; long index=pos/2002-1;
  file.clear();file.seekg(index*1009);
  if(!file.read((char*)enc.data(),enc.size())){cout<<"source stopped "<<utc()<<" wanted "<<index*1009+enc.size()<<endl;return 6;}
  int stride=0,m=0;
  for(int j=0;j<11;++j){
   auto b=enc.data()+1009*j;if(memcmp(b,"SYNC",4)||b[4]>88)throw runtime_error("lost ADPCM sync");
   int v=int16_t(b[6]+256*b[7]),idx=b[4];
   for(int i=8;i<1009;++i)for(int shift:{0,4}){
    int c=(b[i]>>shift)&15;
    int d=(stride>>3)+((c&1)?stride>>2:0)+((c&2)?stride>>1:0)+((c&4)?stride:0);
    v=clamp(v+(c&8?-d:d),-32768,32767); idx=clamp(idx+matrix_field::index_delta[c&7],0,88);
    stride=matrix_field::steps[idx];decoded[m++]=v;
   }
  }
  for(int i=0;i<n;++i)fft[i]=decoded.at(pos-index*2002+i);
  fftwf_execute(fw);for(int i=1;i<n/2;++i)fft[i]*=2.f;fill(fft.begin()+n/2+1,fft.end(),C{});fftwf_execute(bw);
  for(int t=0;t<step;t+=frames){
   double mid=start+(k+t+frames*.5)/rate;
   wait_time(mid);vfo.clear();double stamp;int hz;
   while(vfo>>stamp>>hz){if(hz<435590000||hz>435685000){cout<<"out of band before acquisition "<<utc()<<" "<<hz<<endl;continue;}at=stamp;dial=hz;}
   if(dial<435590000||dial>435685000){cerr<<"no in-band dial "<<dial<<" at "<<utc()<<endl;return 7;}
   double delta=2*numbers::pi*(435622000.-dial+12000.)/rate;
   for(int i=0;i<frames;++i){
    auto z=fft[pad+t+i];int y=lround(.25*(z.real()*cos(phase)-z.imag()*sin(phase))/n);
    peak=max(peak,abs(y));if(peak>32767){cerr<<"conversion would clip "<<utc()<<" "<<peak<<endl;return 8;} audio[i]=y;phase=remainder(phase+delta,2*numbers::pi);
   }
   wait_time(mid+.025);
   if(fd<0){
      fd=open("replay.pcm",O_WRONLY|O_NONBLOCK);
      if(fd<0){if(utc()>1798767098){cerr<<"reader absent at "<<utc()<<endl; return 9;}continue;}
      fcntl(fd,F_SETFL,0); cout<<"reader connected at "<<utc()<<" frame "<<k+t<<endl;
    }
    if(write(fd,audio,sizeof(audio))!=sizeof(audio)){
      if(utc()>1798767098){cerr<<"reader closed at "<<utc()<<endl;return 9;}
      close(fd);fd=-1;continue;
    }
   sent.write((char*)audio,sizeof(audio));log<<k+t<<'\t'<<dial<<'\t'<<at<<'\t'<<utc()<<'\n';
   if((k+t)%480000==0){sent.flush();log.flush();cout<<"frames "<<k+t+frames<<" UTC "<<utc()<<" dial "<<dial<<" peak "<<peak<<" lateness "<<utc()-mid-.025<<endl;}
  }
 }
 sent.close();log.close();cout<<"completed continuous source "<<utc()<<endl;wait_time(end+100);
}
