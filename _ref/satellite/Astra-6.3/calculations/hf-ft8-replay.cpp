// Offline matched comparison and decision-directed audio levels. See
// ../hf-ft8-replay.md. No device, transmitter, slot schedule or network I/O.
#include "datapump/legacy/ftx.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <optional>
#include <random>
#include <stdexcept>
#include <vector>

namespace {
using namespace datapump::legacy;
using C=std::complex<double>;
constexpr int fs=8000, symbol=1280, length=79*symbol;
constexpr double tau=2*std::numbers::pi;
static_assert(std::endian::native==std::endian::little&&sizeof(float)==4);

struct Hit {
    std::string text;
    int first;
    double hz;
    bool ordinary=false,intensive=false,second_pass=false,plain=false,combined=false;
};
struct Run {
    double seconds;
    int unsupported;
    FtxStatistics stats;
};
Run search(std::span<const float> x,bool history,bool refine,std::vector<Hit>& hits) {
    using Clock=std::chrono::steady_clock;
    int unsupported=0;
    auto begin=Clock::now();
    FtxBrowser browser(history,[&](Config c,std::string_view text,std::int64_t first,bool) {
        if(c.mode!=Mode::ft8)return;
        if(text.empty()||text=="[unsupported format]"||text.find("<...>")!=text.npos) {
            // Keep the unresolved carrier in the overlap veto only.
            hits.push_back({{},int(first),c.carrier_hz});
            ++unsupported;return;
        }
        auto event=std::ranges::find_if(hits,[&](const Hit& h) {
            return h.text==text&&std::abs(h.first-first)<fs&&std::abs(h.hz-c.carrier_hz)<5;
        });
        if(event==hits.end()) {
            hits.push_back({std::string(text),int(first),c.carrier_hz});
            event=hits.end()-1;
        }
        event->plain|=!history&&!refine;
        event->ordinary|=!history&&refine;
        event->intensive|=history&&!refine;
        event->second_pass|=history&&!refine&&c.historical_search;
        event->combined|=history&&refine;
    },refine,false);
    browser.push(x);
    auto stats=browser.statistics();
    if(stats.gpu_windows)throw std::runtime_error("unexpected GPU work");
    return {std::chrono::duration<double>(Clock::now()-begin).count(),unsupported,stats};
}

struct Level {
    int first=0;
    double hz=0,slope=0,db=0,spread=0,contrast=0;
};
double ratio(double a,double b) {return 10*std::log10(a/b);}
std::optional<Level> measure(std::span<const float> x,const Hit& h) {
    std::vector<std::complex<float>> ref;
    try {ref=ftx_baseband(Mode::ft8,h.text);}
    catch(const std::invalid_argument&){return {};}
    if(ref.size()!=length)throw std::runtime_error("FT8 geometry");
    // Skip the endpoint ramps. Require every interior symbol in the same
    // contiguous file. Refit the alignment because the callback is quantized.
    constexpr int guard=symbol/2;
    std::vector<C> base(length+2*guard);
    C carrier=1,step=std::polar(1.,-tau*h.hz/fs);
    for(int n=0;n<int(base.size());++n) {
        int i=h.first+n-guard;
        if(i>=0&&i<int(x.size()))base[n]=double(x[i])*carrier;
        carrier*=step;
    }
    Level best;
    double score=-1;
    // Phase advance between adjacent 80 ms half-symbol correlations. Fit
    // the two halves of the burst separately to allow small linear drift.
    for(int shift=-guard;shift<=guard;shift+=40) {
        if(h.first+shift+symbol<0||h.first+shift+length-symbol>int(x.size()))continue;
        std::array<C,2> phase{};
        for(int j=1;j<=77;++j) {
            C a{},b{};
            for(int i=j*symbol;i<(j+1)*symbol;++i) {
                C v=base[guard+shift+i]*std::conj(C(ref[i]));
                (i%symbol<symbol/2?a:b)+=v;
            }
            if(j!=39)phase[j>39]+=b*std::conj(a);
        }
        const double value=std::abs(phase[0])+std::abs(phase[1]);
        if(value<=score)continue;
        score=value;
        const double f0=std::arg(phase[0])/(tau*.08);
        const double delta=std::arg(phase[1]*std::conj(phase[0]))/(tau*.08);
        best.first=h.first+shift;
        best.hz=h.hz+f0+.5*delta;
        best.slope=delta/(39*.16);
    }
    if(score<=0)return {};
    // One rectangular 160 ms projection per symbol. Independent amplitudes
    // retain slow fading. Equal windows for the on- and off-frequency bins.
    // The unscaled complex peak powers below have identical normalization.
    std::vector<C> v(length);
    for(int i=symbol;i<length-symbol;++i) {
        double t=(i-.5*length)/fs;
        v[i]=base[guard+best.first-h.first+i]*std::conj(C(ref[i]))*
            std::polar(1.,-tau*((best.hz-h.hz)*t+.5*best.slope*t*t));
    }
    auto lane=[&](int bin) {
        const C rotation=std::polar(1.,-tau*bin/symbol);
        std::array<double,77> powers{};
        for(int j=1;j<=77;++j) {
            C sum{},rot=1.;
            for(int i=j*symbol;i<(j+1)*symbol;++i) {
                sum+=v[i]*rot;rot*=rotation;
            }
            powers[j-1]=std::norm(sum);
        }
        return powers;
    };
    auto mean=[](const auto& p){double s=0;for(auto a:p)s+=a;return s/p.size();};
    std::vector<double> noise;
    for(int k=-48;k<=48;k+=2) {
        if(std::abs(k)<12)continue;
        const double low=best.hz+k*6.25;
        if(low<250||low+43.75>2650)continue;
        auto cells=lane(k);
        std::ranges::sort(cells);
        // Complex Gaussian bin power has median = mean * ln(2).
        noise.push_back(cells[38]/std::log(2.));
    }
    if(noise.size()<12)return {};
    std::ranges::sort(noise);
    const auto n=noise.size();
    const double floor=noise[n/2],target=mean(lane(0));
    if(!(target>floor&&noise[n/4]>0))return {};
    best.db=ratio((target-floor)*fs,floor*symbol*2500.);
    best.spread=ratio(noise[3*n/4],noise[n/4]);
    best.contrast=ratio(target,.5*(mean(lane(-1))+mean(lane(1))));
    return best;
}

void compare(std::string tag,std::span<const float> x,bool control=false) {
    std::vector<Hit> hits;
    auto a=search(x,false,true,hits),b=search(x,true,false,hits);
    auto c=search(x,false,false,hits),d=search(x,true,true,hits);
    int both=0,ordinary=0,intensive=0,second=0,levels=0,clean=0,weak=0;
    int plain=0,p_add=0,p_drop=0,combined=0,c_add=0,c_drop=0;
    std::optional<double> lowest;
    for(auto& h:hits) {
        if(h.text.empty())continue;
        if(control&&h.text!="CQ AB3PI EM10"&&
           !((tag=="neighbor"||tag=="collision")&&h.text=="CQ K1ABC FN42"))
            throw std::runtime_error("unexpected text in synthetic control");
        if(h.ordinary&&h.intensive)++both;
        else if(h.ordinary)++ordinary;
        else if(h.intensive)++intensive;
        plain+=h.plain;p_add+=!h.plain&&h.ordinary;p_drop+=h.plain&&!h.ordinary;
        combined+=h.combined;c_add+=!h.intensive&&h.combined;c_drop+=h.intensive&&!h.combined;
        second+=h.second_pass;
        const bool overlap=std::ranges::any_of(hits,[&](const Hit& other) {
            return &h!=&other&&std::abs(h.first-other.first)<length&&std::abs(h.hz-other.hz)<55;
        });
        auto p=measure(x,h);
        std::cerr<<tag<<','<<h.ordinary<<','<<h.intensive<<','<<h.second_pass<<','
            <<h.first/double(fs)<<','<<h.hz<<','<<overlap;
        if(p) {
            ++levels;
            bool stable=(h.ordinary||h.intensive)&&!overlap&&p->spread<=3&&p->contrast>=3&&
                        p->hz>=250&&p->hz+43.75<=2650;
            if(stable) {
                ++clean;
                weak+=p->db<=-18;
                if(!lowest||p->db<*lowest)lowest=p->db;
            }
            std::cerr<<','<<p->first/double(fs)<<','<<p->hz<<','<<p->slope<<','<<p->db
                <<','<<p->spread<<','<<p->contrast<<','<<stable;
        } else std::cerr<<",,,,,,,0";
        std::cerr<<','<<h.plain<<','<<h.combined<<'\n';
    }
    std::cout<<tag<<','<<x.size()<<','<<both<<','<<ordinary<<','<<intensive<<','<<second
        <<','<<a.unsupported<<','<<b.unsupported<<','<<levels<<','<<clean<<','<<weak<<',';
    if(lowest)std::cout<<*lowest;
    std::cout<<','<<a.seconds<<','<<b.seconds<<','<<b.stats.trajectory_windows<<','
        <<b.stats.trajectory_refinements<<','<<b.stats.subtractions<<','<<plain<<','<<p_add<<','<<p_drop
        <<','<<combined<<','<<c_add<<','<<c_drop<<','<<c.seconds<<','<<d.seconds<<std::endl;
}

void controls() {
    constexpr double frequency=1201.8,slope=.23;
    constexpr int start=4400;
    auto add=[](std::vector<float>& x,std::string_view text,double db,double hz,double rate) {
        auto ref=ftx_baseband(Mode::ft8,text);
        const double amp=.03*std::sqrt(4*2500.*std::pow(10.,db/10)/fs);
        for(int i=0;i<length;++i) {
            double t=(i-.5*length)/fs;
            x[start+i]+=amp*(C(ref[i])*std::polar(1.,tau*(hz*t+.5*rate*t*t))).real();
        }
    };
    std::mt19937 gen(721224);
    std::normal_distribution<float> normal(0,.03f);
    std::vector<float> noise(17*fs);
    for(auto& v:noise)v=normal(gen);
    compare("noise",noise);
    for(double db:{-10.,-18.,-21.,-24.}) {
        auto x=noise;
        add(x,"CQ AB3PI EM10",db,frequency,slope);
        auto p=measure(x,{"CQ AB3PI EM10",4480,1203.125});
        if(!p||std::abs(p->db-db)>2.5)throw std::runtime_error("known-level control failed");
        std::cerr<<"known"<<int(db)<<",,,,0.55,1201.8,0,"<<p->first/double(fs)<<','
            <<p->hz<<','<<p->slope<<','<<p->db<<','<<p->spread<<','<<p->contrast<<",,,\n";
        compare("injected"+std::to_string(int(db)),x,true);
    }
    // Challenge the local floor with a strong neighbor and then deliberately
    // break spectral separation. Always report the known-waveform estimate
    // separately from what the blind browser can find.
    for(double delta:{137.5,6.25}) {
        auto x=noise;
        add(x,"CQ AB3PI EM10",-18,frequency,slope);
        add(x,"CQ K1ABC FN42",-3,frequency+delta,0);
        auto tag=delta>50?"neighbor":"collision";
        auto p=measure(x,{"CQ AB3PI EM10",4480,1203.125});
        if(p)std::cerr<<"known-"<<tag<<",,,,0.55,1201.8,0,"<<p->first/double(fs)<<','
            <<p->hz<<','<<p->slope<<','<<p->db<<','<<p->spread<<','<<p->contrast<<",,,\n";
        compare(tag,x,true);
    }
}
}

int main(int argc,char** argv) try {
    if(argc<2)throw std::runtime_error("expected --controls or one or more mono 8 kHz float32 files");
    std::cout<<std::fixed<<std::setprecision(3)
        <<"clip,samples,both,ordinary_only,intensive_only,second_pass,unsupported_o,unsupported_i,"
          "levels,screened,screened_le_minus18,screened_min_db,ordinary_s,intensive_s,trajectory_windows,"
          "trajectory_refinements,subtractions,plain,refine_adds,refine_drops,combined,combined_adds,"
          "combined_drops,plain_s,combined_s\n";
    std::cerr<<std::fixed<<std::setprecision(3)
        <<"clip,ordinary,intensive,second_pass,start_s,carrier_hz,overlap,fit_s,fit_hz,slope_hz_s,"
          "db2500,noise_iqr_db,contrast_db,screened,plain,combined\n";
    bool shuffle=false;
    for(int i=1;i<argc;++i) {
        std::string path=argv[i];
        if(path=="--controls"){controls();continue;}
        if(path=="--shuffle"){shuffle=true;continue;}
        std::ifstream file(path,std::ios::binary|std::ios::ate);
        auto bytes=file.tellg();
        if(bytes<=0||bytes%4||bytes>600*fs*4)throw std::runtime_error("bad capture length");
        std::vector<float> x(bytes/4);
        if(!file.seekg(0).read(reinterpret_cast<char*>(x.data()),bytes)||
           std::ranges::any_of(x,[](float v){return !std::isfinite(v);}))
            throw std::runtime_error("invalid capture");
        std::string tag=path.substr(path.find_last_of('/')+1);
        if(tag.ends_with(".f32"))tag.resize(tag.size()-4);
        if(shuffle) {
            constexpr int block=symbol/2;
            if(x.size()%block)throw std::runtime_error("expected whole half-symbol chunks");
            std::vector<int> order;
            for(int j=0;j<int(x.size());j+=block)order.push_back(j);
            std::mt19937 gen(721225);
            std::ranges::shuffle(order,gen);
            auto original=x;
            auto out=x.begin();
            for(int j:order)out=std::copy_n(original.begin()+j,block,out);
            tag+="-shuffle";
        }
        compare(tag,x);
    }
} catch(const std::exception& e) {
    std::cerr<<"Replay failed: "<<e.what()<<'\n';return 1;
}
