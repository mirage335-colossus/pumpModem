// Offline characterization of the Alamogordo wide-USB 12 kHz recording.
// No message, gateway data, symbol decisions or fitted timing enter the FFTs.
#include "search_fft.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace std;
namespace fft = datapump::modem::detail::search_fft;
using C = complex<float>;
constexpr int rate=48000, bins=65536, mid=bins/4;
constexpr int chunk=rate*80/1000, chunks=6, width=chunks*chunk;
constexpr double tau=2*numbers::pi, step=double(rate)/bins;
static_assert(endian::native==endian::little && sizeof(float)==4);

double hz(int bin) {return (bin-mid)*step;}
int bin(double offset) {return mid+lround(offset/step);}
double db(double p) {return 10*log10(max(1e-20,p));}

struct Spectrum {
    fft::FloatPlan plan{bins};
    vector<C> y=vector<C>(bins);
    void analyze(span<const float> pcm) {
        for(size_t i=0;i<pcm.size();++i)
            y[i]=pcm[i]*float(.5-.5*cos(tau*i/pcm.size()));
        fill(y.begin()+pcm.size(),y.end(),C{});
        fft::fft(y,false,plan);
    }
    int peak(double lo,double hi) const {
        int index=bin(lo);
        for(int i=bin(lo)+1;i<=bin(hi);++i)
            if(norm(y[i])>norm(y[index]))index=i;
        return index;
    }
    // Spectral diagnostic only. For a first-order phase-modulated signal
    // with a coherent reference, U*L has phase 2*arg(carrier)+pi.
    struct Pair {
        double lo=0,hi=0,anti=0;
        int count=0;
        double symmetry() const {return 2*anti/max(1e-20,lo+hi);}
    };
    Pair pair(int c,int from,int to,double nuisance) const {
        Pair s;
        C rotate=-conj(y[c])*conj(y[c])/max(1e-20f,norm(y[c]));
        for(int j=1;j*step<to;++j) {
            if(j*step<from || abs(hz(c-j)-nuisance)<180 || abs(hz(c+j)-nuisance)<180)continue;
            auto l=y[c-j], u=y[c+j];
            s.lo+=norm(l); s.hi+=norm(u); s.anti+=real(l*u*rotate); ++s.count;
        }
        return s;
    }
};

struct Sample {
    int dial{};
    double nuisance{}, center{}, prominence{}, low{}, high{}, inner{}, outer{};
    double span_hz{}, coherence{}, long_sym{}, short_sym{}, width_hz{};
    double sweep_db{}, first_hz{}, last_hz{}, lower_share{}, upper_share{}, nominal_share{};
    double global_hz{}, global_db{};
};

Sample measure(span<const float> x,int dial) {
    static Spectrum s;
    s.analyze(x);
    Sample r;
    r.dial=dial;
    // A line traversing the recording including quiet controls. Its apparent
    // RF coordinate is estimated from the quiet windows, not a calibration.
    double sweep=145827560.-dial-12000.;
    r.nuisance=hz(s.peak(sweep-100,sweep+100));
    int c=s.peak(900,1250);
    r.center=hz(c);
    auto side=s.pair(c,500,2800,sweep);
    auto floor=s.pair(c,6800,9100,sweep);
    double n0=(floor.lo+floor.hi)/(2*floor.count);
    if(n0<=0 || !isfinite(n0))throw runtime_error("invalid guard energy");
    int global=s.peak(-7000,7000);
    r.global_hz=hz(global);
    r.global_db=db(norm(s.y[global])/n0);
    r.sweep_db=db(norm(s.y[bin(r.nuisance)])/n0);
    r.prominence=db(norm(s.y[c])/n0);
    r.low=db(side.lo/(side.count*n0));
    r.high=db(side.hi/(side.count*n0));
    r.long_sym=side.symmetry();
    // Power around both AFSK tones, measured without knowing any data.
    auto band=[&](int tone) {
        auto m=s.pair(c,tone-200,tone+200,sweep);
        return db((m.lo+m.hi)/(2*m.count*n0));
    };
    r.inner=band(1200); r.outer=band(2200);
    // Raw second spectral moment inside +/- 4 kHz. Affected by noise and
    // channel filtering, not an estimate of transmitter peak deviation.
    double power=0,moment=0,nominal=0;
    for(int i=bin(r.center-4000);i<=bin(r.center+4000);i++) {
        const double offset=abs(hz(i)-r.center);
        if(abs(hz(i)-sweep)<180 || abs(2*r.center-hz(i)-sweep)<180)continue;
        power+=norm(s.y[i]);
        moment+=norm(s.y[i])*offset*offset;
        if(offset>=500&&offset<2800&&hz(i)>=500&&hz(i)<2800)
            nominal+=norm(s.y[i]);
    }
    r.width_hz=sqrt(moment/power);
    r.lower_share=side.lo/power;
    r.upper_share=side.hi/power;
    r.nominal_share=nominal/(side.lo+side.hi);
    complex<double> coherent{};
    double local=0,max_f=-1e6,min_f=1e6,anti=0,total=0;
    for(int k=0;k<chunks;++k) {
        s.analyze(x.subspan(k*chunk,chunk));
        int best=s.peak(r.center-90,r.center+90);
        if(k==0)r.first_hz=hz(best);
        if(k==chunks-1)r.last_hz=hz(best);
        max_f=max(max_f,hz(best)); min_f=min(min_f,hz(best));
        coherent+=complex<double>(s.y[c])*polar(1.,-tau*c*k*chunk/bins);
        local+=norm(s.y[best]);
        auto pair=s.pair(best,500,2800,sweep);
        anti+=pair.anti;total+=pair.lo+pair.hi;
    }
    r.span_hz=max_f-min_f;
    r.coherence=norm(coherent)/(chunks*max(1e-20,local));
    r.short_sym=2*anti/max(1e-20,total);
    return r;
}

int main(int argc,char** argv) try {
    if(argc!=4)throw runtime_error("usage: spectrum RAW_IF.f32le PACKETS.tsv field-timeline.tsv");
    ifstream pcm(argv[1],ios::binary),packets(argv[2]),timeline(argv[3]);
    if(!pcm||!packets||!timeline)throw runtime_error("open inputs");
    // Map commanded dial to unpacked source samples in the same way as the
    // archived projector. Commands and actual retunes can have different times.
    constexpr long first=20215892;
    vector<pair<long,int>> dials;
    long ms,bytes;
    int dial;
    while(packets>>ms>>bytes>>dial) {
        long end=2*(bytes/1009*1001+max(0L,bytes%1009-8))-first;
        if(!dials.empty()&&end<dials.back().first)throw runtime_error("byte cursor");
        dials.emplace_back(end,dial);
    }
    if(!packets.eof())throw runtime_error("packet map");
    auto tune=[&](long at){
        auto p=lower_bound(dials.begin(),dials.end(),pair<long,int>{at,0});
        if(p==dials.end())throw runtime_error("missing dial");
        return p->second;
    };
    string line;
    getline(timeline,line);
    cout<<"slot\tkey_utc\tgroup\tdial_hz\tsweep_hz\tpeak_hz\tline_db\tlower_db\tupper_db"
          "\ttone1200_db\ttone2200_db\trms_width_hz\trange_hz\tcoherence\tanti480\tanti80"
          "\toff_peak_hz\toff_line_db\toff_lower_db\toff_upper_db\toff_anti80"
          "\tsweep_db\tdial_delta_hz\tfirst_hz\tlast_hz\tlower_share\tupper_share\tnominal_share"
          "\tglobal_hz\tglobal_db\n";
    cout<<fixed<<setprecision(3);
    vector<float> block(4*rate);
    for(int i=0;i<96;i++){
        if(!pcm.read(reinterpret_cast<char*>(block.data()),block.size()*sizeof(float)))
            throw runtime_error("truncated PCM");
        if(any_of(block.begin(),block.end(),[](float v){return !isfinite(v)||abs(v)>1.f;}))
            throw runtime_error("expected normalized int16 input");
        auto window=[&](int at){
            return measure(span(block).subspan(at,width),tune(i*4L*rate+at+width/2));
        };
        auto a=window(3*rate/2), b=window(3*rate);
        // Join previously recorded group labels only after measurement.
        if(!getline(timeline,line))throw runtime_error("truncated labels");
        istringstream row(line);
        array<string,12> f;
        for(auto& value:f)if(!getline(row,value,'\t'))throw runtime_error("invalid label");
        if(stoi(f[0])!=i+1||stol(f[2])!=1798801514+i*4)throw runtime_error("wrong pass");
        auto group=f[4]=="quiet"?"quiet":f[11]=="0000"?"other":"strong";
        cout<<i+1<<'\t'<<f[1]<<'\t'<<group<<'\t'<<a.dial;
        for(double v:{a.nuisance,a.center,a.prominence,a.low,a.high,a.inner,a.outer,
                      a.width_hz,a.span_hz,a.coherence,a.long_sym,a.short_sym,
                      b.center,b.prominence,b.low,b.high,b.short_sym,a.sweep_db,
                      double(tune(i*4L*rate+3*rate/2+width-1)-tune(i*4L*rate+3*rate/2)),
                      a.first_hz,a.last_hz,a.lower_share,a.upper_share,a.nominal_share,
                      a.global_hz,a.global_db})cout<<'\t'<<v;
        cout<<'\n';
    }
    if(pcm.peek()!=EOF||getline(timeline,line))throw runtime_error("extra data");
    return 0;
} catch(const exception& e) {cerr<<e.what()<<'\n';return 1;}
