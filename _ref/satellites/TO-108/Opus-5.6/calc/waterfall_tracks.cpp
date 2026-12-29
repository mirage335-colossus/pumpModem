#include "datapump/satellite/orbit.hpp"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <iostream>
#include <vector>
using namespace datapump::satellite;
int main(int c,char**v){std::ifstream f(v[1]);std::string l;
 Orbit alt("1 44879U 19093A   26361.94741987  .00000213  00000+0  24062-4 0  9994","2 44879  97.7708  84.3711 0011992 122.3965 237.8418 14.96220599381019");
 while(std::getline(f,l)){std::stringstream s(l);std::vector<std::string>a;std::string x;while(std::getline(s,x,'\t'))a.push_back(x);
  double t0=stod(a[1]),t1=stod(a[2]);Site st{stod(a[3]),stod(a[4]),stod(a[5])};double fr=stod(a[6]);
  try{Orbit o(a[7],a[8]);std::cout<<a[0]<<" "<<t0<<" "<<t1;double e0=o.at((t0+t1)/2,st)->elevation_deg,e1=alt.at((t0+t1)/2,st)->elevation_deg;std::cout<<" "<<e0<<" "<<e1;
  for(int i=0;i<=60;i++){double t=t0+(t1-t0)*i/60;std::cout<<" "<<-fr/299792.458*o.at(t,st)->range_rate_km_s<<","<<-fr/299792.458*alt.at(t,st)->range_rate_km_s;}std::cout<<"\n";}catch(std::exception&e){std::cerr<<a[0]<<e.what()<<"\n";}}}
