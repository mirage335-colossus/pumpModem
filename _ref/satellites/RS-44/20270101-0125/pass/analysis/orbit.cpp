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
int main(int argc,char**argv){ifstream is(argv[1]);auto el=parse_gp_kvn(string(istreambuf_iterator<char>(is),{})).at(44909);Orbit o(el);cout<<el.line1<<"\n"<<el.line2<<"\n";
map<string,Site> sites={{"CP",{30.5129,-97.8187,286}},{"FW",{32.821796,-97.319701,13}},{"NM",{32.74884,-105.9776,1234}},{"NY",{41.74309,-74.02873,200}},{"WV",{40.27759436,-80.54065,400}},{"Ntx",{33.6517114,-97.376757,309}},{"LV",{40.42,-105.06,1520}},{"UT",{41.8,-111.82,1400}},{"SV",{40.16,-111.61,1400}},{"AR",{34.82,-92.22,100}}};
time_t now=1798766300;for(auto [id,s]:sites){ofstream out(id+".orbit");out<<fixed<<setprecision(5);double best=-100;time_t rise=0,peak=0;for(time_t t=now-1500;t<=now+9000;t++){auto p=o.at(t,s).value();
if(id=="CP" && t>=1798767106 && t<=1798767613){
double req=power_watts({},145969000,p.elevation_deg,PowerRamp::matrix);double w=ic7100_planned_watts(145969000,req,{});
if((t-1798767106)%30==0 || t==1798767597) cout<<"PEP "<<stamp(t)<<" "<<p.elevation_deg<<" deg "<<w<<" W "<<ic7100_power_percent(145969000,w)<<"%\n";
}
double q=1-p.range_rate_km_s/299792.458;out<<t<<"\t"<<435605000*q-2600<<"\t"<<435636000*q-2600<<"\t"<<p.elevation_deg<<"\t"<<p.range_rate_km_s<<"\n";if(p.elevation_deg>=0){if(!rise)rise=t;if(p.elevation_deg>best){peak=t;best=p.elevation_deg;}}else if(rise){cout<<id<<" "<<stamp(rise)<<" -> "<<stamp(peak)<<" ("<<best<<") -> "<<stamp(t)<<"\n";rise=0;best=-100;}}}}
