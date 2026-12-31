#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/orbit.hpp"
#include <fstream>
#include <iostream>
#include <string>
using namespace datapump::satellite;
int main(){std::ifstream f("omm.kvn");std::string s((std::istreambuf_iterator<char>(f)),{});auto o=Orbit(parse_gp_kvn(s).at(59112));
struct S{const char*n;Site s;}; S a[]={{"NTX",{33.651711406,-97.376757176,0}},{"FW",{32.821796063,-97.319700574,0}},{"NY",{41.431,-73.296,0}},{"WV",{40.150,-80.700,0}},{"NM",{32.899,-105.960,0}}};
for(auto x:a){std::ofstream g(std::string(x.n)+"59112.orbit.tsv");g<<"unix_utc\taz_deg\tel_deg\trange_km\trange_rate_km_s\tsunlight_fraction\n";auto start=std::int64_t(1798713000);for(auto t=start;t<start+86400;t++){auto p=o.at(t,x.s);if(p)g<<t<<'\t'<<p->azimuth_deg<<'\t'<<p->elevation_deg<<'\t'<<p->range_km<<'\t'<<p->range_rate_km_s<<"\t0\n";}}
}
