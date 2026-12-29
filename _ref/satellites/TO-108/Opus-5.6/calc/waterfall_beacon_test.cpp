// Track-stacking test on SatNOGS waterfall PNGs (832x1603 layout).
#include <cstdio>
#include <fstream>
#include <sstream>
#include <iostream>
#include <vector>
#include <algorithm>
#include <cmath>
#include <string>
#include <map>
using namespace std;
struct R{double z=-9;double f=0;};
int main(){ifstream sz("gray/sizes.txt"),tr("trk.txt");string l;struct T{vector<double>a,b;double e0,e1;};
 map<string,double>D;{ifstream o("obs.txt");string a,b,c,r;while(o>>a>>b>>c){D[a]=stod(c)-stod(b);getline(o,r);}} vector<pair<string,T>> tk;map<string,string>T0,T1;while(getline(tr,l)){stringstream s(l);string id;double t0,t1;T t;s>>id>>t0>>t1;T0[id]=to_string(t0);T1[id]=to_string(t1);s>>t.e0>>t.e1;string p;while(s>>p){auto c=p.find(',');t.a.push_back(stod(p.substr(0,c)));t.b.push_back(stod(p.substr(c+1)));}tk.push_back({id,t});}
 printf("id        plot(px) rows  span  | z(44881 vertical)@kHz | z(44879)@kHz | z(ground)@kHz\n");
 while(getline(sz,l)){stringstream s(l);string b;int w,h;s>>b>>w>>h;if(w<700||h<1400||w>900)continue;string id=b.substr(3);auto it=find_if(tk.begin(),tk.end(),[&](auto&x){return x.first==id;});if(it==tk.end())continue;
  ifstream g("gray/"+b+".rgb",ios::binary);vector<unsigned char>d((size_t)w*h*3);g.read((char*)d.data(),d.size());
  auto px=[&](int x,int y){auto*p=&d[3*((size_t)y*w+x)];return p;};
  auto dark=[&](int x,int y){auto*p=px(x,y);return p[0]<30&&p[1]<30&&p[2]<30;};
  // axes frame: long black lines
  int L=-1,Rr=-1,Tp=-1,B=-1;
  for(int x=0;x<w;x++){int c=0;for(int y=0;y<h;y++)c+=dark(x,y);if(c>h*0.7){if(L<0)L=x;else if(x-L>300&&Rr<0)Rr=x;}}
  if(L<0||Rr<0){printf("%s no frame\n",id.c_str());continue;}
  int mid=(L+Rr)/2;for(int y=0;y<h;y++){int c=0;for(int x=L;x<Rr;x++)c+=dark(x,y);if(c>(Rr-L)*0.8){if(Tp<0)Tp=y;B=y;}}
  int x0=L+2,x1=Rr-2,y0=Tp+2,y1=B-2;int W=x1-x0,H=y1-y0;(void)mid;
  vector<double>v((size_t)W*H);
  for(int y=0;y<H;y++){for(int x=0;x<W;x++){auto*p=px(x0+x,y0+y);v[(size_t)y*W+x]=.299*p[0]+.587*p[1]+.114*p[2];}}
  // column profile (filter shape), then row normalise
  vector<double>col(W);for(int x=0;x<W;x++){vector<double>t(H);for(int y=0;y<H;y++)t[y]=v[(size_t)y*W+x];nth_element(t.begin(),t.begin()+H/2,t.end());col[x]=t[H/2];}
  vector<double>sm(W);for(int x=0;x<W;x++){vector<double>t;for(int k=max(0,x-12);k<=min(W-1,x+12);k++)t.push_back(col[k]);nth_element(t.begin(),t.begin()+t.size()/2,t.end());sm[x]=t[t.size()/2];}
  for(int y=0;y<H;y++){vector<double>t(W);for(int x=0;x<W;x++)t[x]=v[(size_t)y*W+x]-sm[x];auto q=t;nth_element(q.begin(),q.begin()+W/2,q.end());double m=q[W/2];for(auto&u:q)u=fabs(u-m);nth_element(q.begin(),q.begin()+W/2,q.end());double sg=max(1.,1.4826*q[W/2]);for(int x=0;x<W;x++)v[(size_t)y*W+x]=clamp((t[x]-m)/sg,-3.,3.);}
  auto&t=it->second;double kpp=48000./W; // Hz per px
  auto test=[&](int mode){vector<double>s(W);vector<int>n(W);
   for(int y=0;y<H;y++){double u=(1-(y+.5)/H)*60;int i=min(59,(int)u);double fr=u-i;double A=t.a[i]*(1-fr)+t.a[i+1]*fr,Bv=t.b[i]*(1-fr)+t.b[i+1]*fr;double sh=mode==0?0:mode==1?(Bv-A):-A;int k=lround(sh/kpp);for(int x=0;x<W;x++){int q=x+k;if(q>=0&&q<W){s[x]+=v[(size_t)y*W+q];n[x]++;}}}
   vector<double>z;R r;vector<double>a;for(int x=0;x<W;x++){double p=n[x]>H*.6?s[x]/sqrt(n[x]):NAN;z.push_back(p);if(!isnan(p))a.push_back(p);}
   if(a.size()<50)return r;auto q=a;nth_element(q.begin(),q.begin()+q.size()/2,q.end());double m=q[q.size()/2];for(auto&u:q)u=fabs(u-m);nth_element(q.begin(),q.begin()+q.size()/2,q.end());double sg=1.4826*q[q.size()/2];
   for(int x=W*0.12;x<W*0.88;x++)if(!isnan(z[x])&&(z[x]-m)/sg>r.z){r.z=(z[x]-m)/sg;r.f=(x+.5)*kpp/1000-24;}return r;};
  
  {vector<double>S(W);for(int y=0;y<H;y++)for(int x=0;x<W;x++)S[x]+=v[(size_t)y*W+x];for(auto&u:S)u/=sqrt(H);
   auto win=[&](double lo,double hi){R r;int a=(lo+24)*1000/kpp,b=(hi+24)*1000/kpp;vector<double>q;for(int x=max(0,a-60);x<min(W,b+60);x++)if(x<a-3||x>b+3)q.push_back(S[x]);sort(q.begin(),q.end());double m=q[q.size()/2];for(auto&u:q)u=fabs(u-m);sort(q.begin(),q.end());double sg=1.4826*q[q.size()/2];for(int x=a;x<=b;x++)if((S[x]-m)/sg>r.z){r.z=(S[x]-m)/sg;r.f=(x+.5)*kpp/1000-24;}return r;};
   auto r=win(-.45,.45);int cx=lround((r.f+24)*1000/kpp-.5);vector<double>q(H);for(int y=0;y<H;y++)q[y]=(v[(size_t)(H-1-y)*W+cx]+v[(size_t)(H-1-y)*W+cx-1]+v[(size_t)(H-1-y)*W+cx+1])/3;
   double mu=0;for(double u:q)mu+=u;mu/=H;double v0=0;for(double u:q)v0+=(u-mu)*(u-mu);double dt=D[id]/H,ba=-1;int bl=0;for(int L=2;L*dt<90;L++){double c=0;for(int y=0;y+L<H;y++)c+=(q[y]-mu)*(q[y+L]-mu);c/=v0;if(L*dt>5&&c>ba){ba=c;bl=L;}}
   {string pk;double p1=0,p0=0;vector<double>A(H,0);for(int L=1;L*dt<90;L++){double c=0;for(int y=0;y+L<H;y++)c+=(q[y]-mu)*(q[y+L]-mu);A[L]=c/v0;}int found=0;for(int L=lround(4/dt);L*dt<88&&found<5;L++){bool mx=true;int w2=lround(1.5/dt)+1;for(int k=-w2;k<=w2;k++)if(L+k>0&&L+k<H&&A[L+k]>A[L])mx=false;if(mx&&A[L]>.08){char b[40];snprintf(b,40," %.1fs:%.2f",L*dt,A[L]);pk+=b;found++;}}printf("peaks%s | ",pk.c_str());}
   printf("%s narrow z %5.1f @%+5.2f kHz  acf peak %.2f @%.1f s (dt %.2f)\n",id.c_str(),r.z,r.f,ba,bl*dt,dt);continue;}
  auto a=test(0),b2=test(1),c=test(2);printf("%s %dx%d el %5.1f/%5.1f | %6.1f @%+6.2f | %6.1f @%+6.2f | %6.1f @%+6.2f\n",id.c_str(),W,H,t.e0,t.e1,a.z,a.f,b2.z,b2.f,c.z,c.f);}
}
