#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <vector>
using namespace std;
struct Row {int i;double t,p,f,g,s,h,n,u,c,a,b,d;};
static double median(vector<double> x) {
 if(x.empty())return NAN;
 sort(x.begin(),x.end());
 return (x[x.size()/2]+x[(x.size()-1)/2])/2;
}
static double mad(const vector<double>& x) {
 auto m=median(x);vector<double>a;
 for(auto z:x)a.push_back(abs(z-m));
 return median(a);
}
static int best(vector<double> x) {
 sort(x.begin(),x.end());int count=0;
 for(size_t i=0,j=0;i<x.size();++i){
   while(j<x.size()&&x[j]-x[i]<=100)++j;
   count=max(count,int(j-i));
 }
 return count;
}
int main(int argc,char**argv){
 if(argc!=3)return 2;
 ifstream in(argv[1]);string line;getline(in,line);vector<Row> x; Row r;
 while(in>>r.i>>r.t>>r.p>>r.f>>r.g>>r.s>>r.h>>r.n>>r.u>>r.c>>r.a>>r.b>>r.d)x.push_back(r);
 if(x.size()!=1510)return 3;
 auto report=[&](const char*name,int lo,int hi){
  vector<double> z,y,c,w,s,q;int qualified=0,carrier=0;double maxSecond=-1000;
  for(auto a:x)if(a.i>=lo&&a.i<hi) {
   c.push_back(a.c);w.push_back((a.a+a.b)/2);maxSecond=max(maxSecond,a.h);
   if(a.g>=13){z.push_back(a.f-a.p);y.push_back(a.f);}
   if(a.h>=13){s.push_back(a.s);q.push_back(a.s-a.p);}
   if(a.c>=3)carrier++;
   if(a.g>=13&&abs(a.f-a.p)<=250)qualified++;
  }
  cout<<argv[2]<<'\t'<<name<<'\t'<<lo<<'\t'<<hi<<'\t'<<c.size()<<'\t'<<z.size()<<'\t'<<qualified<<'\t'<<best(z)<<'\t'<<best(y)<<'\t'<<median(z)<<'\t'<<mad(z)<<'\t'<<mad(y)<<'\t'<<median(c)<<'\t'<<carrier<<'\t'<<median(w)<<'\t'<<s.size()<<'\t'<<best(q)<<'\t'<<best(s)<<'\t'<<maxSecond<<'\n';
 };
 cout<<fixed<<setprecision(2);
 report("prior",-440,-160);report("before",-160,0);report("DATA",0,160);
 report("first_half",0,80);report("second_half",80,160);report("after",160,320);report("later",320,1070);
}
