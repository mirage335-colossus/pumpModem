#define main project_loader_entry
#include "../project.cpp"
#undef main
#include <random>
using namespace std;
int main(int argc,char**argv)try{
 if(argc!=7)throw runtime_error("synth DIR positive|negative DATA_UTC SHIFT_HZ SLOPE_HZ_S REFERENCE.tsv");
 fs::path dir=argv[1];fs::create_directories(dir);bool positive=string(argv[2])=="positive";double data=stod(argv[3]),shift=stod(argv[4]),slope=stod(argv[5]);
 constexpr double epoch_offset=2.;const double epoch=data-epoch_offset;constexpr double orbit_offset=100.;const double orbit=epoch-orbit_offset;constexpr double rate=48000.;
 ifstream rf(argv[6]);vector<array<double,3>> tones;array<double,3>x;while(rf>>x[0]>>x[1]>>x[2])tones.push_back(x);if(tones.size()<1760)throw runtime_error("reference not found");
 const size_t ns=size_t(60*rate);vector<int16_t>a(ns);mt19937 rng(12345);normal_distribution<double>noise(0,420);const int first=512,len=64;const double frag=tones[first][0];
 for(size_t n=0;n<ns;++n){double t=double(n)/rate-epoch_offset;double v=noise(rng);if(positive&&t>=frag&&t<frag+len*.032){int j=int((t-frag)/.032);double tone_start=frag+j*.032;double f=tones[first+j][2]*(1.-5./299792.458)-145913500.+shift+slope*(tone_start-frag);v+=1900*cos(2*pi*f*(t-tone_start));}a[n]=int16_t(clamp(lround(v),-32768L,32767L));}
 ofstream out(dir/"FW-wide-1.s16",ios::binary);out.write((char*)a.data(),a.size()*2);out.close();
 ofstream p(dir/"FW-wide-1.packets.tsv");p<<"arrival_unix_ms\tbyte_cursor\tcommanded_dial_hz\n";for(int i=0;i<80;++i){size_t cursor=size_t(i)*rate*.5*2;p<<fixed<<setprecision(0)<<(epoch+.1+double(cursor)/2/rate)*1000<<'\t'<<cursor<<"\t145913500\n";}
 ofstream m(dir/"FW-wide.monitor");m<<fixed<<setprecision(0)<<(epoch+.115)*1000<<" FW synthetic dial 145913500 bytes 0 el 80\n";
 ofstream o(dir/"FW.orbit.tsv");o<<"unix_utc\taz_deg\tel_deg\trange_km\trange_rate_km_s\tsunlight_fraction\n";for(int i=0;i<190;++i)o<<fixed<<setprecision(0)<<orbit+i<<"\t0\t80\t7000\t5\t1\n";
 cerr<<"synthetic "<<(positive?"positive":"negative")<<" fragment_t="<<frag<<" shift="<<shift<<" slope="<<slope<<"\n";return 0;
}catch(exception&e){cerr<<"synth: "<<e.what()<<'\n';return 1;}
