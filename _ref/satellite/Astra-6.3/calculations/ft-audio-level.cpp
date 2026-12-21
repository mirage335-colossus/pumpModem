// Retrospective, decision-directed relative audio SNR. Not an RF power meter.
// Build and reproduction commands are in ../ft4-received-levels.md.
// Waveform correlation is conditional on the decoded message. The reported
// PSD is one-sided for real audio, in PCM-count²/Hz. Sideband estimates assume
// local stationarity and a locally representative noise spectrum.
#include "datapump/legacy/ftx.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using C=std::complex<double>;
constexpr double pi=std::numbers::pi, fs=12000., base=8000.;
std::vector<double> read_wav(const char* path) {
    std::ifstream f(path,std::ios::binary);
    std::vector<unsigned char> b(180044);
    if(!f.read(reinterpret_cast<char*>(b.data()),b.size())||f.peek()!=std::char_traits<char>::eof())
        throw std::runtime_error("expected a single retained 7.5-second slot");
    auto le=[&](int p,int n){unsigned v=0;for(int i=0;i<n;++i)v|=unsigned(b.at(p+i))<<(8*i);return v;};
    auto tag=[&](int p,const char* s){return p+4<=int(b.size()) && std::string(b.begin()+p,b.begin()+p+4)==s;};
    if(!tag(0,"RIFF") || !tag(8,"WAVE") || !tag(12,"fmt ") ||
       le(16,4)!=16 || le(20,2)!=1 || le(22,2)!=1 || le(24,4)!=12000 ||
       le(34,2)!=16 || !tag(36,"data") || le(40,4)!=180000)
        throw std::runtime_error("expected retained mono 12 kHz 16-bit PCM");
    std::vector<double> x;
    for(int p=44;p<int(b.size());p+=2) x.push_back(static_cast<std::int16_t>(le(p,2)));
    return x;
}
// Interpolate native 8 kHz baseband onto the WAV clock. Only the interior
// of each symbol is scored, reducing sensitivity to pulse/timing errors.
struct Measurement {
    const std::vector<double>& x;
    std::vector<std::complex<float>> s;
    std::vector<double> w;
    double sw=0,sw2=0;
    int half;
    Measurement(const std::vector<double>& x_,const std::string& message,double fraction)
      :x(x_),s(datapump::legacy::ftx_baseband(datapump::legacy::Mode::ft4,message)),
       half(int(576*fraction/2)) {
        if(s.size()!=40320 || half<16 || half>288)throw std::runtime_error("bad geometry");
        for(int k=-half;k<half;++k) {
            double v=.5+.5*std::cos(pi*(k+.5)/half);
            w.push_back(v);sw+=v;sw2+=v*v;
        }
    }
    // Per-symbol unknown complex amplitude absorbs phase offsets and fading.
    // Return coherent power and several estimates of one-sided noise PSD.
    struct Result {double power=0; std::vector<double> psd; int n=0;};
    Result run(double start,double freq,double slope,const std::vector<double>& offsets) const {
        Result r; r.psd.resize(offsets.size());
        for(int sym=1;sym<104;++sym) {
            const int center=int(std::lround((start+(sym+.5)*.048)*fs));
            if(center-half<0 || center+half>=int(x.size()))continue;
            std::vector<C> z(offsets.size()+1);
            for(int k=-half;k<half;++k) {
                int n=center+k;
                double t=n/fs-start, pos=t*base;
                int i=int(std::floor(pos));
                if(i<0 || i+1>=int(s.size()))continue;
                double a=pos-i;
                C ref=(1-a)*C(s[i])+a*C(s[i+1]);
                double dt=t-2.52;
                double phase=2*pi*freq*t+pi*slope*dt*dt;
                C v=x[n]*w[k+half]*std::conj(ref)*std::polar(1.,-phase);
                z[0]+=v;
                for(std::size_t j=0;j<offsets.size();++j)
                    z[j+1]+=v*std::polar(1.,-2*pi*offsets[j]*t);
            }
            r.power+=2*std::norm(z[0])/(sw*sw);
            for(std::size_t j=0;j<offsets.size();++j)
                r.psd[j]+=2*std::norm(z[j+1])/(fs*sw2);
            ++r.n;
        }
        if(r.n) {
            r.power/=r.n;
            for(auto& p:r.psd)p/=r.n;
        }
        return r;
    }
};
double db(double x){return 10*std::log10(std::max(x,1e-30));}
// Independent noise estimate from off-burst audio at the actual occupied
// frequencies. Short recordings provide little quiet time; other signals or
// changing gain can invalidate this estimate.
double quiet_psd(const std::vector<double>& x,double start,double freq,int which=0) {
    constexpr int n=576;
    double total=0;int blocks=0;
    int side=0;
    for(auto range:{std::pair{0,int((start-.12)*fs)},
                    std::pair{int((start+5.04+.12)*fs),int(x.size())}}) {
        ++side;
        if(which && which!=side)continue;
        for(int a=std::max(0,range.first);a+n<=range.second;a+=n) {
            for(double f:{freq,freq+20.833333,freq+41.666667,freq+62.5}) {
                C z{};double w2=0;
                for(int k=0;k<n;++k) {
                    double w=.5-.5*std::cos(2*pi*(k+.5)/n);
                    z+=w*x[a+k]*std::polar(1.,-2*pi*f*k/fs);w2+=w*w;
                }
                total+=2*std::norm(z)/(fs*w2);++blocks;
            }
        }
    }
    if(!blocks)return 0;
    return total/blocks;
}
void calibrate() {
    constexpr double start=.5,f=1100,d=-15,amplitude=100,sigma=300;
    std::vector<double> x(90000);
    std::mt19937 rng(91015);
    std::normal_distribution<double> normal(0,sigma);
    for(auto& v:x)v=normal(rng);
    Measurement m(x,"CQ WM6Y DM13",.5);
    for(int n=int(start*fs);n<int((start+5.04)*fs);++n) {
        double t=n/fs-start,pos=t*base;
        int i=int(pos);
        if(i<0 || i+1>=int(m.s.size()))continue;
        C ref=(1-(pos-i))*C(m.s[i])+(pos-i)*C(m.s[i+1]);
        double dt=t-2.52;
        x[n]+=amplitude*(ref*std::polar(1.,2*pi*f*t+pi*d*dt*dt)).real();
    }
    auto r=m.run(start,f,d,{});
    double expected_psd=2*sigma*sigma/fs;
    double estimate=r.power-expected_psd*fs*m.sw2/(m.sw*m.sw);
    double expected=amplitude*amplitude/2/(expected_psd*2500);
    std::cout<<"white_noise_expected_SNR2500_dB "<<db(expected)
             <<" measured_projection_SNR2500_dB "<<db(estimate/(expected_psd*2500))
             <<" quiet_PSD_ratio "<<quiet_psd(x,start,f)/expected_psd<<"\n";
}
int main(int argc,char** argv) try {
    if(argc==2 && std::string(argv[1])=="--calibrate"){calibrate();return 0;}
    if(argc!=6)throw std::runtime_error("usage: ft-audio-level wav 'message' start_s lowest_Hz slope_Hz_per_s");
    auto x=read_wav(argv[1]);std::string msg=argv[2];
    double start=std::stod(argv[3]), f=std::stod(argv[4]), d=std::stod(argv[5]);
    if(!(start>=.02&&start<=7.5-5.04-.02&&f>=600&&f<=4900&&std::abs(d)<=100))
        throw std::runtime_error("expected in-slot FT4 timing, audio frequency and drift");
    Measurement fit(x,msg,.5);
    auto score=[&](double t,double h,double v){return fit.run(t,h,v,{}).power;};
    // Coordinate search near the independently decoded candidate. This is
    // conditional fitting, not a blind search or an independent discovery.
    for(auto axis:{0,1,2,0,1,2}) {
        double best=score(start,f,d),bt=start,bf=f,bd=d;
        const double step=axis==0?.002:.5;
        for(int k=-5;k<=5;++k) {
            double t=start,h=f,v=d;
            if(axis==0)t+=k*step;
            if(axis==1)h+=k*step;
            if(axis==2)v+=k*step;
            double p=score(t,h,v);
            if(p>best){best=p;bt=t;bf=h;bd=v;}
        }
        start=bt;f=bf;d=bd;
    }
    std::cout<<std::fixed<<std::setprecision(4)
      <<"fit start_s "<<start<<" lowest_Hz "<<f<<" slope_Hz_s "<<d<<"\n";
    for(double fraction:{.5,.75}) {
        Measurement m(x,msg,fraction);
        std::vector<double> offsets={-500,-375,-250,250,375,500};
        auto r=m.run(start,f,d,offsets);
        std::cout<<"fraction "<<fraction<<" symbols "<<r.n<<" ENBW_Hz "
                 <<fs*m.sw2/(m.sw*m.sw)<<" PSD_dB_count2_Hz";
        for(double p:r.psd)std::cout<<" "<<db(p);
        std::cout<<"\n";
        for(auto indices:{std::vector<int>{0,1,2},std::vector<int>{3,4,5},
                          std::vector<int>{1,2,3,4},std::vector<int>{0,1,2,3,4,5}}) {
            double psd=0;for(int i:indices)psd+=r.psd[i];psd/=indices.size();
            double noise=psd*fs*m.sw2/(m.sw*m.sw);
            double signal=r.power-noise;
            std::cout<<"noise_offsets";
            for(int i:indices)std::cout<<" "<<offsets[i];
            std::cout<<" signal_dB_count2 "<<db(signal)<<" noise2500_dB_count2 "
                <<db(psd*2500)<<" SNR2500_dB "<<(signal>0?db(signal/(psd*2500)):-999)
                <<" uncorrected_dB "<<db(r.power/(psd*2500))<<"\n";
        }
        auto no=m.run(start,f,0,offsets);
        double psd=0;for(double p:no.psd)psd+=p;psd/=no.psd.size();
        double signal=no.power-psd*fs*m.sw2/(m.sw*m.sw);
        std::cout<<"zero_slope_SNR2500_dB "<<(signal>0?db(signal/(psd*2500)):-999)<<"\n";
        double q=quiet_psd(x,start,f);
        signal=r.power-q*fs*m.sw2/(m.sw*m.sw);
        std::cout<<"quiet_same_band_PSD_dB_count2_Hz "<<db(q)
                 <<" quiet_same_band_SNR2500_dB "<<(signal>0?db(signal/(q*2500)):-999)<<"\n";
        for(int side:{1,2}) {
            double p=quiet_psd(x,start,f,side);
            std::cout<<(side==1?"pre":"post")<<"_burst_PSD_dB_count2_Hz ";
            if(p>0)std::cout<<db(p);else std::cout<<"unavailable";
            std::cout<<"\n";
        }
    }
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
