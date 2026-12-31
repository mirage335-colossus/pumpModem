#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/illumination.hpp"
#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <ctime>
#include <cmath>
using namespace datapump::satellite;
std::string show(time_t utc){char s[40];strftime(s,sizeof s,"%F %T",gmtime(&utc));return s;}
int main(int argc,char**argv){
 std::ifstream f("AMSAT-GP.kvn");std::string raw{std::istreambuf_iterator<char>(f),{}};
 for (int id : {39444,59112}) { std::cout<<id<<" "; Orbit o(parse_gp_kvn(raw).at(id));
 std::cout<<"epoch "<<show(o.epoch_utc())<<"\n";
 long first=argc>=3?std::stol(argv[1]):time(nullptr)-600, last=argc>=3?std::stol(argv[2]):first+4*3600;
 for(auto [tag,site]:std::array<std::pair<const char*, Site>, 6>{{
 {"CP",{30.5052,-97.8203,240}},{"FW",{32.821796,-97.319701,200}},{"NM",{32.74884,-105.9776,1234}},{"NTX",{33.652,-97.377,309}},{"WV",{40.277594,-80.54065,400}},{"NY",{41.74309,-74.02873,200}}}}){
 std::ofstream rows;if(argc>=3){rows.open(std::string(tag)+std::to_string(id)+".orbit.tsv");rows<<"unix_utc\taz_deg\tel_deg\trange_km\trange_rate_km_s\tsunlight_fraction\n"<<std::fixed<<std::setprecision(7);}
 double peak=-100;long aos=0,top=0,rise=0,set=0;
 for(long t=first;t<=last;t++){auto p=o.at(t,site).value();double el=p.elevation_deg;
 if(rows.is_open())rows<<t<<'\t'<<p.azimuth_deg<<'\t'<<el<<'\t'<<p.range_km<<'\t'<<p.range_rate_km_s<<'\t'<<sunlight_fraction(p,t)<<'\n';
 if(el>0){if(!aos)aos=t;if(el>=10){if(!rise)rise=t;set=t;}if(el>peak){peak=el;top=t;}}
 if((el<=0||t==last)&&aos){auto p0=*o.at(top,site);std::cout<<tag<<" "<<show(aos)<<" - "<<show(t)<<" peak "<<show(top)<<" "<<top<<" "<<peak<<" deg "<<p0.range_km<<" km sun="<<sunlight_fraction(p0,top);if(rise)std::cout<<" >10 "<<show(rise)<<" - "<<show(set);std::cout<<"\n";aos=rise=set=0;peak=-100;}
 }
 }
}
}
