// Offline, no radio access. Complete recorded stream, zero packet or RF fitting.
#include "datapump/matrix/fm.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
namespace fm = datapump::matrix::fm;
using C=std::complex<float>;
using V=std::vector<float>;
constexpr double rate=48000., tau=2.*std::numbers::pi, rad=tau/rate;
constexpr double side=fm::sideband_center_hz, af=fm::audio_center_hz;
static_assert(side==900. && af==1650. && std::endian::native==std::endian::little && sizeof(float)==4);
void check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
std::string num(double f){std::ostringstream o; o<<std::setprecision(17)<<f; return o.str();}

// Symmetric, centered Blackman-windowed FIR. No shift to UTC. Finite-record
// convolution uses only available input, with implicit zeros outside it.
V low(const V& x,int half,double hz) {
    V y(x.size());
    double sum=0.;
    for(int i=0;i<=half;++i) {
        const double a=std::numbers::pi*i/half;
        const double h=(i?std::sin(rad*hz*i)/(std::numbers::pi*i):2*hz/rate)*
                       (.42+.5*std::cos(a)+.08*std::cos(2*a));
        const float tap=float(h);
        sum+=i?2*h:h;
        if(!i){for(size_t j=0;j<x.size();++j)y[j]=tap*x[j];continue;}
        for(int j=0;j<i;++j)y[j]+=tap*x[j+i];
        for(size_t j=i;j<x.size()-i;++j)y[j]+=tap*(x[j-i]+x[j+i]);
        for(size_t j=x.size()-i;j<x.size();++j)y[j]+=tap*x[j-i];
    }
    for(auto& v:y)v/=float(sum);
    return y;
}

// Mix the positive 900-Hz voice band to DC, filter and put it at 1650 Hz.
// The saved AF segment then uses ordinary offset=0 and no further IF steering.
V translate(const V& x) {
    V a(x.size()),b(x.size());
    for(size_t i=0;i<x.size();++i) {
        const auto tone=std::polar(2.f,float(-rad*side*(i%160)));
        a[i]=x[i]*tone.real(); b[i]=x[i]*tone.imag();
    }
    a=low(a,192,620.); b=low(b,192,620.);
    for(size_t i=0;i<x.size();++i) {
        const auto tone=std::polar(1.f,float(rad*af*(i%320)));
        a[i]=(C(a[i],b[i])*tone).real();
    }
    return a;
}

int main(int argc,char** argv) try {
    check(argc==4,"usage: project fm|lower|cross SOURCE OUTPUT");
    std::string mode=argv[1];
    const bool lower=mode=="lower",cross=mode=="cross";
    check(lower||cross||mode=="fm","bad mode");
    fs::path src=argv[2],out=argv[3];
    const auto bytes=fs::file_size(src/"capture.f32le");
    check(bytes%4==0&&bytes>=48000*4&&bytes<=4*48000*240,"unexpected PCM duration");
    V x(bytes/4);
    std::ifstream audio(src/"capture.f32le",std::ios::binary),map(src/"capture.tsv");
    check(bool(audio.read(reinterpret_cast<char*>(x.data()),bytes)),"short PCM");
    check(fs::create_directory(out),"output already exists");
    std::ofstream next(out/"capture.tsv");
    std::string line;
    check(bool(std::getline(map,line))&&line.ends_with("applied_audio_center_hz"),"bad header");
    next<<line<<'\n';
    size_t at=0;
    bool ended=false;
    double phase=0.;
    V i0,j0;
    if(!lower){i0.resize(x.size());j0.resize(x.size());}
    while(std::getline(map,line)) {
        std::istringstream in(line);
        std::vector<std::string> f;
        for(std::string field;std::getline(in,field,'\t');)f.push_back(field);
        check(!ended&&f.size()==27&&std::stoull(f[8])==at&&f[6]=="0"&&f[24]=="0","bad map or gap");
        if(f[7]=="1"){next<<line<<'\n';ended=true;continue;}
        const size_t n=std::stoull(f[9]);
        check(n>0 && n<=2400 && n+at<=x.size() && f[15]=="1" && f[16]=="0" &&
              std::abs(std::stod(f[3])*rate-1.)<1.e-8,"expected continuous raw USB");
        const double upper=std::stod(f[26]),slope=std::stod(f[12]);
        check(std::abs(upper-12000.-std::stod(f[11]))<1.e-5 && upper>4000. && upper<23000.,"bad IF center");
        if(lower) {
            f[11]=num(upper-2*side-12000.); f[16]="1"; f[26]=num(upper-2*side);
        } else {
            for(size_t j=0;j<n;++j) {
                const auto z=std::polar(2.f,float(-phase))*x[at+j];
                i0[at+j]=z.real();j0[at+j]=z.imag();
                phase+=rad*(upper-side+slope*(j+.5)/rate);
                if(phase>=tau)phase-=tau;
            }
            f[11]=f[12]="0";for(size_t k=15;k<=21;++k)f[k]="0"; f[26]=num(af);
        }
        for(size_t k=0;k<f.size();++k)next<<(k?"\t":"")<<f[k];
        next<<'\n'; at+=n;
    }
    next.close();
    check(ended&&next&&at==x.size(),"incomplete map");
    std::cout<<"mode="<<mode<<" frames="<<at<<" center="<<(lower?-side:af);
    if(!lower) {
        const double cutoff=cross?1800.:4000.;
        std::cout<<" rf_half_hz="<<cutoff<<" voice_center_hz="<<side<<" voice_half_hz=620";
        const V i=low(i0,64,cutoff),q=low(j0,64,cutoff);
        for(size_t t=1;t<at;++t) {
            const auto p=C(i[t],q[t])*std::conj(C(i[t-1],q[t-1]));
            x[t]=cross?p.imag():std::arg(p)/float(tau);
        }
        x[0]=0.f;
        x=translate(x);
    }
    double squares=0.; float peak=0.;
    for(auto v:x){check(std::isfinite(v),"nonfinite audio");squares+=v*v;peak=std::max(peak,std::abs(v));}
    std::cout<<" RMS="<<std::sqrt(squares/at)<<" peak="<<peak<<" utc_correction=0 rf_correction=0\n";
    std::ofstream dest(out/"capture.f32le",std::ios::binary);
    dest.write(reinterpret_cast<const char*>(x.data()),bytes);dest.close();
    check(bool(dest),"write failure");
    fs::copy_file(src/"session.txt",out/"session.txt");
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
