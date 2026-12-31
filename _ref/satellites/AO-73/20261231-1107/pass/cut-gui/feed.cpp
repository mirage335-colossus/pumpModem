#include <complex>
#include <fstream>
#include <iostream>
#include <vector>
#include <algorithm>
#include <chrono>
#include <numbers>
#include <iomanip>
#include <thread>
#include <fcntl.h>
#include <unistd.h>
using C=std::complex<float>;
extern "C" {
 void* fftwf_plan_dft_1d(int,C*,C*,int,unsigned);
 void fftwf_execute(void*);
 void fftwf_destroy_plan(void*);
}
double utc(){return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();}
void wait_until(double t){for(double d;(d=t-utc())>0;)std::this_thread::sleep_for(std::chrono::duration<double>(std::min(d,.012)));}
int main(){
 constexpr double epoch=1798715515., t0=1798715401.291584;
 constexpr int n=65536,pad=1024,step=n-pad*2,block=2400;
 std::cout<<std::fixed<<std::setprecision(6)<<"start "<<utc()<<std::endl;
 std::ifstream raw("../../ao73-live-20261231-1108/AO73FW-01.s16",std::ios::binary);
 std::vector<int16_t> pcm(28868900);
 if(!raw.read(reinterpret_cast<char*>(pcm.data()),pcm.size()*2))return 2;
 int first=std::lround((epoch-t0)*48000);
 int count=(pcm.size()-first)/block*block;
 std::fill(pcm.begin()+first+290*48000,pcm.begin()+first+305*48000,0); // isolate the analytic transform across loss, never feed the gap
 std::vector<C> z(count),fft(n);
 auto f=fftwf_plan_dft_1d(n,fft.data(),fft.data(),-1,64);
 auto b=fftwf_plan_dft_1d(n,fft.data(),fft.data(),1,64);
 for(int k=0;k<count;k+=step){
   for(int i=0;i<n;i++)fft[i]=float(pcm[std::min<int>(first+k+i-pad,pcm.size()-1)]);
   fftwf_execute(f);
   for(int i=1;i<n/2;i++)fft[i]*=2.f;
   std::fill(fft.begin()+n/2+1,fft.end(),C{});
   fftwf_execute(b);
   for(int i=0;i<std::min(step,count-k);i++)z[k+i]=fft[i+pad]/float(n);
 }
 fftwf_destroy_plan(f);fftwf_destroy_plan(b);
 std::cout<<"analytic ready "<<utc()<<" offset "<<first<<" samples "<<count<<std::endl;
 wait_until(epoch-.25);
 int fifo=open("replay.pcm",O_WRONLY);
 if(fifo<0)return 3;
 std::ofstream sent("sent.s16",std::ios::binary),log("mix.tsv");
 std::ifstream vfo("dial.tsv"); double at=0,phase=0; int dial=0,peak=0;
 int16_t audio[block];
 std::cout<<"pipe "<<utc()<<std::endl;
 for(int k=0;k<count;k+=block){
   if(k==290*48000){sent.flush();log.flush();std::cout<<"cut " <<k<<" frames UTC "<<utc()<<std::endl;k=305*48000;}
   wait_until(epoch+(k+block*.5)/48000.);
   double stamp; int hz; vfo.clear();
   while(vfo>>stamp>>hz){at=stamp;dial=hz;}
   if(dial<145900000||dial>146000000){std::cerr<<"No AO-73 dial "<<dial<<" at "<<utc()<<std::endl;return 4;}
   double shift=145947000.-dial+12000.;
   log<<k<<'\t'<<dial<<'\t'<<std::fixed<<std::setprecision(6)<<at<<'\t'<<utc()<<'\n';
   double delta=2*std::numbers::pi*shift/48000.;
   for(int i=0;i<block;++i){
     int y=std::lround(.5*(z[k+i].real()*std::cos(phase)-z[k+i].imag()*std::sin(phase)));
     peak=std::max(peak,std::abs(y));if(peak>32767)return 5;
     audio[i]=y;phase=std::remainder(phase+delta,2*std::numbers::pi);
   }
   wait_until(epoch+(k+block)/48000.);
   if(write(fifo,audio,sizeof(audio))!=sizeof(audio))return 6;
   sent.write(reinterpret_cast<char*>(audio),sizeof(audio));
   if(k%480000==0)std::cout<<"frames "<<k+block<<" UTC "<<utc()<<" dial "<<dial<<" peak "<<peak<<std::endl;
 }
 sent.close();log.close();
 std::cout<<"all sent "<<count<<" end "<<epoch+count/48000.<<" at "<<utc()<<" peak "<<peak<<std::endl;
 wait_until(epoch+count/48000.+120);
}
