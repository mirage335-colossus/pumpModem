// Offline, pattern-free inspection of fixed USB web recordings. Run with survey.sh.
#include <algorithm>
#include <cmath>
#include <complex>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <vector>
extern "C" {void* fftwf_plan_dft_r2c_1d(int,float*,void*,unsigned);void fftwf_execute(void*);void fftwf_destroy_plan(void*);}
using namespace std;
constexpr int fs=48000,n=6144,m=2*n;
constexpr double bin=double(fs)/m,step=double(n)/fs,T=1798864357.376;
static double db(double x){return 10*log10(max(1e-24,x));}
static double med(vector<double> v){if(v.empty())return NAN;auto k=v.begin()+v.size()/2;nth_element(v.begin(),k,v.end());return *k;}
int main(int argc,char**argv) {
 if(argc!=3)throw runtime_error("survey fixture directory, SITE.orbit");
 const filesystem::path root=argv[1];ifstream table(root/"capture.tsv");string row;
 getline(table,row);getline(table,row);istringstream r(row);long seq,first;double utc; r>>seq>>first>>utc;
 if(!r||seq!=0||abs(utc-1798864300)>.001)throw runtime_error("wrong first sample");
 map<long,double> orbit;ifstream g(argv[2]);while(getline(g,row)){istringstream b(row);long t;double hz;if(!(b>>t>>hz))throw runtime_error("bad orbit");orbit[t]=hz-437788000;}
 ifstream f(root/"capture.f32le",ios::binary);vector<float>x(m),w(n);vector<complex<float>> z(m/2+1);
 auto plan=fftwf_plan_dft_r2c_1d(m,x.data(),z.data(),64);if(!plan)throw runtime_error("no FFT");
 double normw=0;for(int j=0;j<n;++j){w[j]=.5-.5*cos(2*numbers::pi*j/n);normw+=w[j]*w[j];}
 cout<<"frame\trel_s\tpredicted_Hz\tpeak_Hz\tpeak_dB\tother_Hz\tother_dB\tnear_Hz\tnear_dB\tcarrier_band_dB\tupper_band_dB\tlower_band_dB\tnoise_dBFS_Hz\n";
 cout<<fixed<<setprecision(4);
 for(int a=-440;a<1070;++a){
  auto k=llround((T-utc)*fs)+a*n;double time=utc+(k+n*.5)/fs;long t=floor(time);
  double center=orbit.at(t)+(time-t)*(orbit.at(t+1)-orbit.at(t));
  f.seekg(k*sizeof(float));if(!f.read(reinterpret_cast<char*>(x.data()),n*sizeof(float)))break;
  for(int j=0;j<n;++j)x[j]*=w[j];
  fftwf_execute(plan);vector<double> p(z.size()),v;
  for(int j=0;j<int(z.size());++j){p[j]=norm(z[j])*2/(m*normw);if(j*bin>500&&j*bin<22500)v.push_back(p[j]);}
  double noise=med(v)/log(2.);
  auto peak=[&](double l,double h,double omit){int best=0;for(int j=max(1,int(ceil(l/bin)));j<int(p.size())&&j*bin<=h;++j)if(abs(j*bin-omit)>100&&(best==0||p[j]>p[best]))best=j;return best;};
  auto band=[&](double lo,double hi){double total=0;int count=0;for(int j=ceil((center+lo)/bin);j*bin<=center+hi;++j){total+=p.at(j);++count;}return db(total/(count*noise));};
  auto main=peak(500,22500,-1e6),other=peak(500,22500,main*bin),near=peak(center-500,center+500,-1e6);
  cout<<a<<'\t'<<(a+.5)*step<<'\t'<<center;
  for(auto b:{main,other,near})cout<<'\t'<<b*bin<<'\t'<<db(p[b]/noise);
  cout<<'\t'<<band(-200,200)<<'\t'<<band(300,1600)<<'\t'<<band(-1600,-300)<<'\t'<<db(noise/bin)<<'\n';
 }
 fftwf_destroy_plan(plan);
}
