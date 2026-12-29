#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
struct P{double t,r,s;};
int main(int ac,char**av){if(ac<2||ac>4){std::cerr<<"rank_sweep FW-bottom-145890-peaks.tsv [tolerance_hz] [minimum_frames]\n";return 2;}int tolerance=ac>2?std::atoi(av[2]):100,minimum=ac>3?std::atoi(av[3]):12;std::ifstream in(av[1]);if(!in)return 1;std::string l;std::getline(in,l);std::map<long long,std::vector<P>> w;while(std::getline(in,l)){std::istringstream q(l);double t,rf,r,s;if(q>>t>>rf>>r>>s)w[std::llround(t*4)].push_back({t,r,s});}std::vector<P> all;for(auto&[i,v]:w)for(auto&p:v)all.push_back(p);struct R{double t0,t1,r0,slope,sd,mean;int n;};std::vector<R> res;
for(auto&a:all)if(a.s>=8){double sx=0,sy=0,sxx=0,sxy=0,syy=0,ss=0;int n=0;for(int k=1;k<=16;k++){long long ix=std::llround(a.t*4)+k;auto it=w.find(ix);if(it==w.end())continue;double dt=k*.25,target=a.r+1000*dt;const P*best=nullptr;for(auto&p:it->second)if(p.s>=6&&std::abs(p.r-target)<=tolerance&&(!best||p.s>best->s))best=&p;if(best){double x=best->t-a.t,y=best->r;sx+=x;sy+=y;sxx+=x*x;sxy+=x*y;syy+=y*y;ss+=best->s;++n;}}
 if(n<minimum)continue;
 double slope=(n*sxy-sx*sy)/(n*sxx-sx*sx), var=(syy/n)-2*slope*sxy/n+slope*slope*sxx/n;
 res.push_back({a.t,a.t+4.,a.r,slope,std::sqrt(std::max(0.,var)),(ss+a.s)/(n+1),n+1});}
std::sort(res.begin(),res.end(),[](auto&a,auto&b){if(a.n!=b.n)return a.n>b.n;return a.mean>b.mean;});std::cout<<"start_utc\tend_utc\tstart_residual_hz\tslope_hz_s\ttrack_sd_hz\tmean_peak_to_median_db\tframes\n"<<std::fixed<<std::setprecision(2);int out=0;for(auto&r:res){std::cout<<r.t0<<'\t'<<r.t1<<'\t'<<r.r0<<'\t'<<r.slope<<'\t'<<r.sd<<'\t'<<r.mean<<'\t'<<r.n<<'\n';if(++out==30)break;}}
