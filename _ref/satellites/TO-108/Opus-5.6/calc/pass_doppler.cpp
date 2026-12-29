#include "datapump/satellite/orbit.hpp"
#include <cstdio>
#include <cmath>
#include <ctime>
using namespace datapump::satellite;
static void ts(double t,char*b){time_t x=(time_t)std::floor(t);tm g;gmtime_r(&x,&g);strftime(b,40,"%m-%d %H:%M:%S",&g);}
int main(){
 Orbit a("1 44881U 19093C   26361.95640877  .00000832  00000+0  99297-4 0  9993","2 44881  97.7330  69.2567 0013762 162.9869 197.1811 14.86758027380200");
 Orbit old("1 44881U 19093C   26359.80274365  .00000156  00000-0  23512-4 0  9996","2 44881  97.7337  67.1608 0013511 170.3221 189.8258 14.86752974379887");
 Orbit b("1 44879U 19093A   26361.94741987  .00000213  00000+0  24062-4 0  9994","2 44879  97.7708  84.3711 0011992 122.3965 237.8418 14.96220599381019");
 Site s{30.5129,-97.8187,250};
 double t0=1798514100; // 2026-12-29 03:15 UTC
 char x[40],y[40],z[40]; const double c=299792.458;
 const char*n[]={"44881","44879"}; const Orbit*o[]={&a,&b};
 for(int k=0;k<2;k++){ printf("== %s\n",n[k]); bool up=false;double r=0,m=-90,tm=0;
  for(double t=t0;t<t0+30*3600;t+=1){auto p=o[k]->at(t,s); bool u=p->elevation_deg>0;
   if(u&&!up){r=t;m=-90;} if(u&&p->elevation_deg>m){m=p->elevation_deg;tm=t;}
   if(!u&&up){ts(r,x);ts(tm,y);ts(t,z);auto q=o[k]->at(tm,s);printf("AOS %s TCA %s LOS %s max %.1f az %.0f range %.0f km\n",x,y,z,m,q->azimuth_deg,q->range_km);} up=u;}}
 double tt[]={435.275,435.28,435.28};
 printf("old-vs-new elements: ");for(double h=0;h<8;h+=2){auto p=a.at(t0+h*3600,s),q=old.at(t0+h*3600,s);printf("%.1f km/%.4f km/s  ",p->range_km-q->range_km,p->range_rate_km_s-q->range_rate_km_s);}puts("");
 // table for the next passes
 bool up=false;int c0=0;
 for(double t=t0;t<t0+30*3600&&c0<4;t+=1){auto p=a.at(t,s);bool u=p->elevation_deg>0;if(u&&!up){c0++;printf("-- pass %d: utc el az range fUL(tx MHz for 435.280 at sat) dfUL Hz rateUL Hz/s f145.890 f145.910 f145.925\n",c0);}
  if(u&&((long)t%60==0)){auto q=a.at(t+1,s);double v=p->range_rate_km_s,w=q->range_rate_km_s;ts(t,x);printf("%s %5.1f %5.1f %6.0f %.6f %+6.0f %+6.1f %.6f %.6f %.6f\n",x,p->elevation_deg,p->azimuth_deg,p->range_km,435.28*(1+v/c),435.28e6*v/c,435.28e6*(w-v)/c,145.89*(1-v/c),145.91*(1-v/c),145.925*(1-v/c));}
  up=u;}
}
