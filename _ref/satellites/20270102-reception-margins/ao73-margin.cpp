// Offline bridge for the December 2026 AO-73 recordings. The in-tree test
// reconstructs the historical carrier-addressed waveform and native search.
#define main archived_field_test_main
#include "test_matrix_satellite_recordings.cpp"
#undef main
#include <iomanip>

namespace {
struct Shot {
    std::string_view name;
    double cut, dt;
    unsigned ordinal, frames, packets, residual;
};
constexpr Shot shots[]{
    {"NY35",1798452604.,.080,585433792,239530,1222,2447},
    {"NM8",1798496622.,.192,585448121,240000,19135,1481},
    {"NM35",1798496527.536,.176,585448091,248000,15507,1622}
};

// Reproduce the 48 kHz packet clock, dial changes and 384-tap projection
// in ao73-power-sweep-20261228/replay.md. Read only the frozen packet prefix.
void extract_nm(const Shot& s,const fs::path& archive,const fs::path& packets) {
    using namespace std;
    constexpr int rate=48000, taps=384;
    ifstream times(packets);
    string line;
    getline(times,line);
    vector<double> epochs;
    double ms,dial;
    size_t cursor=0;
    for(unsigned i=0;i<s.packets;++i) {
        size_t end;
        if(!(times>>ms>>end>>dial)||end<=cursor) throw runtime_error("packet prefix");
        cursor=end;
        const auto n=2*((end/1009)*1001+(end%1009>8?end%1009-8:0));
        epochs.push_back(ms/1000.-double(n)/rate);
    }
    sort(epochs.begin(),epochs.end());
    const double epoch=epochs[s.packets/100]-.170;
    const auto pcm=read_adpcm(archive/"captures/NM-wide-1.adpcm",cursor);
    const auto first=llround((s.cut-epoch)*rate);
    if(first<taps/2 || first+6*s.frames+taps/2>pcm.size()) throw runtime_error("short recording");
    ifstream commands(archive/"captures/NM-wide.monitor");
    vector<DialPoint> dials;
    while(getline(commands,line)) {
        istringstream in(line);
        string site,session,kind;
        if(in>>ms>>site>>session>>kind && kind=="dial" && in>>dial)
            dials.push_back({ms/1000.+.115,dial});
    }
    if(dials.empty()) throw runtime_error("no dial");
    ifstream orbit(archive/"orbits/NM.orbit.tsv");
    getline(orbit,line);
    double t,az,el,r,v,sun,t0=0;
    vector<double> velocity;
    while(orbit>>t>>az>>el>>r>>v>>sun) {
        if(velocity.empty()) t0=t;
        if(t!=t0+velocity.size()) throw runtime_error("orbit gap");
        velocity.push_back(v);
    }
    array<float,taps> filter;
    for(int k=0;k<taps;++k) {
        const double x=k-191,a=2*pi*1925*x/rate,b=2*pi*x/taps;
        filter[k]=3850./rate*(x==0?1.:sin(a)/a)*(.42+.50*cos(b)+.08*cos(2*b));
    }
    vector<Complex> mixed(s.frames*6+taps), iq(s.frames);
    double phase=0., power=0.;
    size_t d=0;
    for(size_t k=0;k<mixed.size();++k) {
        const auto index=first-taps/2+k;
        const double utc=epoch+double(index)/rate;
        const auto u=utc-t0;
        const auto j=size_t(floor(u));
        const double f=(145958000.+s.residual)*(1.-lerp(velocity.at(j),velocity.at(j+1),u-j)/299792.458);
        while(d+1<dials.size()&&dials[d+1].utc<=utc) ++d;
        const float sample=pcm[index]/16384.f;
        mixed[k]=Complex(sample*cos(phase),sample*sin(phase));
        phase+=2*pi*(dials[d].hz-f)/rate;
        if(abs(phase)>pi) phase=remainder(phase,2*pi);
    }
    for(size_t j=0;j<iq.size();++j) {
        for(int k=0;k<taps;++k) iq[j]+=filter[k]*mixed[6*j+1+k];
        power+=norm(iq[j]);
    }
    if(!(power>0)) throw runtime_error("empty input");
    const float rms=sqrt(power/iq.size());
    for(auto& x:iq) x/=rms;
    cerr<<s.name<<" start="<<fixed<<setprecision(9)<<epoch<<" bytes="<<cursor<<" frames="<<pcm.size()
        <<" projected="<<iq.size()<<" centre_Hz="<<s.residual<<" dt_s="<<s.dt<<'\n';
    if(!cout.write(reinterpret_cast<const char*>(iq.data()),iq.size()*sizeof(Complex)))
        throw runtime_error("write failed");
}

void check(const Shot& s,const fs::path& path) {
    auto plan=field_plan(435142000.,145958000.,3,2,5);
    std::vector<Complex> y(s.frames);
    std::ifstream input(path,std::ios::binary);
    if(!input.read(reinterpret_cast<char*>(y.data()),y.size()*sizeof(Complex))||input.peek()!=EOF)
        throw std::runtime_error("excerpt size");
    Receiver rx(plan.profile,datapump::Crypto::amateur(),plan.search);
    std::cout<<std::fixed<<std::setprecision(6)<<s.name;
    const auto result=evaluate(rx,y,s.cut+s.dt,s.ordinal,{},1004);
    if(result.complete && result.words!=1) throw std::runtime_error("completion without DATA");
}
}

int main(int argc,char**argv) try {
    if(argc<4) throw std::runtime_error("expected mode, shot, input");
    for(const auto& s:shots) if(s.name==argv[2]) {
        if(argc==5&&std::string_view(argv[1])=="extract"&&s.name!="NY35") extract_nm(s,argv[3],argv[4]);
        else if(argc==4&&std::string_view(argv[1])=="score") check(s,argv[3]);
        else throw std::runtime_error("invalid arguments");
        return 0;
    }
    throw std::runtime_error("unknown shot");
} catch(const std::exception& ex) { std::cerr<<ex.what()<<'\n';return 1; }
