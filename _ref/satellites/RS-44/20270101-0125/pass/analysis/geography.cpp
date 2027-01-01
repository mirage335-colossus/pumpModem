#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/uplink.hpp"
#include <iostream>
#include <fstream>
#include <iomanip>
#include <ctime>
#include <cmath>
using namespace datapump::satellite;
using namespace std;
string stamp(time_t t){char b[50];strftime(b,50,"%d %T",gmtime(&t));return b;}
int main(int argc,char**argv){ifstream is(argv[1]);auto el=parse_gp_kvn(string(istreambuf_iterator<char>(is),{})).at(44909);Orbit o(el);
map<string,Site> sites={{"CP",{30.5129,-97.8187,286}},{"FW",{32.821796,-97.319701,13}},{"NM",{32.74884,-105.9776,1234}},{"NY",{41.74309,-74.02873,200}},{"WV",{40.27759436,-80.54065,400}},{"Ntx",{33.6517114,-97.376757,309}},{"LV",{40.42,-105.06,1520}},{"UT",{41.8,-111.82,1400}},{"SV",{40.16,-111.61,1400}},{"AR",{34.82,-92.22,100}}};
cout<<"epoch,UTC,CP_azimuth_deg,CP_elevation_deg,CP_range_km,Auto_PEP_W,LV_el_deg,LV_range_km,NY_el_deg,NY_range_km,WV_el_deg,WV_range_km,NM_el_deg,NM_range_km\n"<<fixed<<setprecision(4);
for(time_t t=1798766721;t<=1798768047;++t){
  auto p=o.at(t,sites.at("CP")).value();
  cout<<t<<","<<stamp(t).substr(3)<<","<<p.azimuth_deg<<","<<p.elevation_deg<<","<<p.range_km<<",";
  if(t>=1798767108&&t<1798767600)cout<<ic7100_planned_watts(145969000,power_watts({},145969000,p.elevation_deg,PowerRamp::matrix),{});
  for(auto name:{"LV","NY","WV","NM"}){auto r=o.at(t,sites.at(name)).value();cout<<","<<r.elevation_deg<<","<<r.range_km;}
  cout<<"\n";
}}
