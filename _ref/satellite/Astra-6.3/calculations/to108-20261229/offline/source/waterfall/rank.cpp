// Coarse matched-time ranking of possible TO-108 downlink translation offsets.
// Input is this directory's one-second / 5-kHz waterfall summary.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr double T=1798517306.440, DATA=T+67.000;
constexpr double C_KM_S=299792.458;
constexpr long long F_LO=145625000, CELL=5000;
struct Summary { std::map<std::pair<long long,int>,double> db; };
struct Orbit { std::map<long long,double> rr; };
struct Event { double start, end, nominal; std::array<double,2> control_shift; int ncontrol; const char* group; };
Summary load_summary(const std::string&p) {
    std::ifstream f(p); if(!f) throw std::runtime_error("cannot open summary "+p);
    Summary s; std::string line; while(std::getline(f,line)) { if(line.empty()||line[0]=='#'||line.rfind("unix_second",0)==0) continue;
        std::istringstream q(line); long long t,lo,hi; double mean,peak,phz;
        if(q>>t>>lo>>hi>>mean>>peak>>phz) s.db[{t,static_cast<int>((lo-F_LO)/CELL)}]=mean;
    } return s;
}
Orbit load_orbit(const std::string&p) {
    std::ifstream f(p); if(!f) throw std::runtime_error("cannot open orbit "+p);
    Orbit o; std::string line; std::getline(f,line);
    while(std::getline(f,line)) { std::istringstream q(line); double t,az,el,r,rr,sun; if(q>>t>>az>>el>>r>>rr>>sun) o.rr[static_cast<long long>(std::llround(t))]=rr; }
    if(o.rr.empty()) throw std::runtime_error("orbit table is empty");
    return o;
}
double rate(const Orbit&o,double t) {
    auto hi=o.rr.lower_bound(static_cast<long long>(std::floor(t)));
    if(hi==o.rr.end()) return std::prev(hi)->second;
    if(hi==o.rr.begin()) return hi->second;
    auto lo=std::prev(hi); const double a=std::clamp((t-lo->first)/double(hi->first-lo->first),0.,1.);
    return lo->second+(hi->second-lo->second)*a;
}
int band(double rf) { return static_cast<int>(std::floor((rf-F_LO)/CELL)); }
double get(const Summary&s,long long sec,int b) {
    auto i=s.db.find({sec,b}); return i==s.db.end()?NAN:i->second;
}
double norm_db(const Summary&s,long long sec,double rf) {
    int b=band(rf); double x=get(s,sec,b); if(!std::isfinite(x)) return NAN;
    std::array<double,4> side{get(s,sec,b-2),get(s,sec,b+2),get(s,sec,b-3),get(s,sec,b+3)};
    double sum=0; int n=0; for(double z:side) if(std::isfinite(z)) { sum+=z; ++n; }
    return n>=2?x-sum/n:NAN;
}
std::vector<Event> schedule() {
    std::vector<Event> e;
    for(int m=0;m<1;++m) {
        const double base=T+22.*m;
        const std::array<double,3> freqs{145930000.,145921000.,145925000.};
        e.push_back({base,base+4.65,freqs[m],{14.,0.},1,"marker"});
        e.push_back({base+4.93,base+10.28,freqs[m]-375.,{11.,0.},1,"marker"});
    }
    e.push_back({DATA,DATA+56.32,145925000.,{150.,220.},2,"data"});
    return e;
}
struct Result { int offset; double marker=0,data=0; int marker_n=0,data_n=0; double fw_m=0,nm_m=0,fw_d=0,nm_d=0; };
double event_score(const Summary&s,const Orbit&o,const Event&e,int offset,int&used) {
    double target=0; int nt=0; std::array<double,2> controls{}; std::array<int,2> nc{};
    // Avoid boundary partial seconds; pair equal-duration integer seconds.
    const int first=static_cast<int>(std::ceil(e.start));
    const int last=static_cast<int>(std::floor(e.end))-1;
    for(int sec=first;sec<=last;++sec) {
        const double rf=(e.nominal+offset)*(1.-rate(o,sec)/C_KM_S);
        const double z=norm_db(s,sec,rf); if(!std::isfinite(z)) continue;
        target+=z; ++nt;
        for(int c=0;c<e.ncontrol;++c) {
            const int ct=sec+static_cast<int>(e.control_shift[c]);
            const double cf=(e.nominal+offset)*(1.-rate(o,ct)/C_KM_S);
            const double v=norm_db(s,ct,cf); if(std::isfinite(v)) { controls[c]+=v; ++nc[c]; }
        }
    }
    used=nt;
    const int expected=last-first+1, required=std::max(2,static_cast<int>(std::ceil(.75*expected)));
    if(nt<required) return NAN;
    double control=0;
    for(int c=0;c<e.ncontrol;++c) { if(nc[c]<required) return NAN; control+=controls[c]/nc[c]; }
    return target/nt-control/e.ncontrol;
}
std::vector<Result> rank_all(const Summary&fw,const Orbit&fo,const Summary&nm,const Orbit&no) {
    auto events=schedule(); std::vector<Result> out;
    for(int offset=-300000;offset<=300000;offset+=5000) {
        Result r; r.offset=offset; double fm=0,nmval=0,fd=0,nd=0; int fmn=0,nmn=0,fdn=0,ndn=0; bool ok=true;
        for(const auto&e:events) {
            int a=0,b=0; const double x=event_score(fw,fo,e,offset,a), y=event_score(nm,no,e,offset,b);
            if(!std::isfinite(x)||!std::isfinite(y)) { ok=false; break; }
            if(std::string(e.group)=="marker") { fm+=x; nmval+=y; ++fmn; ++nmn; }
            else { fd+=x; nd+=y; ++fdn; ++ndn; }
        }
        if(!ok || !fmn || !fdn) continue;
        r.fw_m=fm/fmn; r.nm_m=nmval/nmn; r.fw_d=fd/fdn; r.nm_d=nd/ndn;
        r.marker=(r.fw_m+r.nm_m)/2; r.data=(r.fw_d+r.nm_d)/2;
        r.marker_n=fmn; r.data_n=fdn; out.push_back(r);
    }
    std::sort(out.begin(),out.end(),[](const Result&a,const Result&b){return a.marker+a.data>b.marker+b.data;});
    return out;
}
void emit(const std::vector<Result>&r,std::ostream&o) {
    o<<"offset_hz\tmarker_fw_delta_db\tmarker_second_delta_db\tdata_fw_delta_db\tdata_second_delta_db\tcombined_delta_db\n"<<std::fixed<<std::setprecision(2);
    for(const auto&x:r) o<<x.offset<<'\t'<<x.fw_m<<'\t'<<x.nm_m<<'\t'<<x.fw_d<<'\t'<<x.nm_d<<'\t'<<(x.marker+x.data)/2<<'\n';
}
void self_test() {
    Summary f,n; Orbit o; for(int t=1798517280;t<1798517750;++t)o.rr[t]=0.;
    // Baseline noise with a persistent, very bright fixed emitter at +125 kHz.
    for(int t=1798517280;t<1798517750;++t) for(int b=0;b<120;++b) {
        f.db[{t,b}]=-60.; n.db[{t,b}]=-84.;
        if(b==band(145925000.+125000)) { f.db[{t,b}]=-20.; n.db[{t,b}]=-44.; }
    }
    auto ground_only=rank_all(f,o,n,o);
    auto fixed=std::find_if(ground_only.begin(),ground_only.end(),[](const Result&x){return x.offset==125000;});
    if(fixed==ground_only.end()||std::abs((fixed->marker+fixed->data)/2)>.01) throw std::runtime_error("persistent ground-line control failed");
    // Inject only the scheduled markers and DATA at +75 kHz. Controls are
    // deliberately untouched. The fixed ground emitter must cancel out.
    for(const auto&e:schedule()) for(int t=static_cast<int>(std::ceil(e.start));t<static_cast<int>(std::floor(e.end));++t) {
        auto b=band((e.nominal+75000.)*(1.-rate(o,t)/C_KM_S)); f.db[{t,b}]=-38.; n.db[{t,b}]=-62.;
    }
    auto r=rank_all(f,o,n,o); const double score=r.empty()?NAN:(r.front().marker+r.front().data)/2;
    if(r.empty()||r.front().offset!=75000||score<5.) throw std::runtime_error("synthetic offset / fixed-emitter regression failed");
    std::cout<<"self-test PASS: stationary +125 kHz line cancels; +75 kHz event injection ranks first ("<<score<<" dB matched delta)\n";
}
}
int main(int argc,char**argv) try {
    if(argc==2&&std::string(argv[1])=="--self-test") { self_test(); return 0; }
    if(argc!=6) { std::cerr<<"usage: waterfall-rank FW-5khz.tsv FW.orbit.tsv NM-5khz.tsv NM.orbit.tsv OUTPUT.tsv\n       waterfall-rank --self-test\n"; return 2; }
    auto fw=load_summary(argv[1]); auto fo=load_orbit(argv[2]); auto nm=load_summary(argv[3]); auto no=load_orbit(argv[4]);
    auto r=rank_all(fw,fo,nm,no); std::ofstream out(argv[5]); if(!out) throw std::runtime_error("cannot create output");
    out<<"# Coarse ranking only; 5-kHz cells, 1-s bins, matched quiet-time and local-sideband controls.\n# marker windows from 1798517306.440 (LOW only), data 1798517373.440..1798517429.760.\n";
    emit(r,out); std::cerr<<"ranked "<<r.size()<<" offsets\n"; return r.empty()?1:0;
} catch(const std::exception&e) { std::cerr<<"error: "<<e.what()<<"\n"; return 1; }
