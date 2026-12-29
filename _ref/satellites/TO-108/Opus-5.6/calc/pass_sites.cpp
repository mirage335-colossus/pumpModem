#include "datapump/satellite/orbit.hpp"
#include <cstdio>
#include <ctime>
using namespace datapump::satellite;
int main(){Orbit a("1 44881U 19093C   26361.95640877  .00000832  00000+0  99297-4 0  9993","2 44881  97.7330  69.2567 0013762 162.9869 197.1811 14.86758027380200");
 struct S{const char*n;Site s;}v[]={{"CedarPark",{30.5129,-97.8187,250}},{"FortWorth",{32.75,-97.33,200}},{"Alamogordo",{32.90,-105.96,1300}},{"N.Virginia",{38.9,-77.5,100}},{"NewYork",{42.0,-75.0,300}},{"Denver",{39.7,-105.0,1600}}};
 printf("UTC 29 Dec");for(auto&q:v)printf(" | %s el / 145.910 / 145.925",q.n);puts("");
 for(double t=1798517040;t<=1798517820;t+=60){time_t x=t;tm g;gmtime_r(&x,&g);printf("%02d:%02d:%02d",g.tm_hour,g.tm_min,g.tm_sec);for(auto&q:v){auto p=a.at(t,q.s);double k=1-p->range_rate_km_s/299792.458;if(p->elevation_deg>0)printf(" | %4.1f %.4f %.4f",p->elevation_deg,145.910*k,145.925*k);else printf(" |  --");}puts("");}
}
