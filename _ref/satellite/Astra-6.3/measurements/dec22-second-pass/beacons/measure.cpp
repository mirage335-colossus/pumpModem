// Offline diagnostic for the accompanying 8 kHz receiver audio. No CAT or transmission.
#include "datapump/modem.hpp"
#include "datapump/legacy/modem.hpp"
#include "search_fft.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <numbers>
#include <stdexcept>
using namespace datapump::modem;
namespace {
constexpr int sample_rate=8000,n=4096,window=800,hop=160;
constexpr double step=double(sample_rate)/n,dt=double(hop)/sample_rate;
using Spectrum=std::vector<double>;
double median(Spectrum x) {
    if(x.empty()) return 0;
    auto p=x.begin()+x.size()/2;
    std::nth_element(x.begin(),p,x.end());
    return *p;
}
int bin(double f) { return int(std::lround(f/step)); }
double db(double p) {return 10*std::log10(std::max(p,1e-30));}
double level(const Spectrum& x,int k,bool single=false) {
    Spectrum floor;
    for(int j=28;j<=100;j+=6) {
        floor.push_back(x[k+j]); floor.push_back(x[k-j]);
    }
    return db(x[k]/std::max(1.e-25,median(floor)/(single?std::log(2.):1.)));
}
double peak_hz(const Spectrum& p,int k) {
    const auto a=db(p[k-1]),b=db(p[k]),c=db(p[k+1]);
    return step*(k+(2*b>a+c?.5*(c-a)/(2*b-a-c):0.));
}
}
int main(int argc,char** argv) try {
    if(argc!=4) throw std::runtime_error("Expected mono WAV and lower and upper audio bounds in Hz");
    std::ifstream input(argv[1],std::ios::binary);
    auto [fs,x]=read_wav(input);
    const int lo=bin(std::stod(argv[2])),hi=bin(std::stod(argv[3]));
    if(fs!=sample_rate||x.size()<window||lo<110||hi>n/2-110||hi<lo) throw std::runtime_error("Invalid search");
    detail::search_fft::DoublePlan fft(n);
    std::vector<std::complex<double>> work(n);
    std::vector<Spectrum> spectra;
    Spectrum mean(n/2);
    for(std::size_t i=0;i+window<=x.size();i+=hop) {
        std::fill(work.begin(),work.end(),0.);
        for(int j=0;j<window;++j) work[j]=x[i+j]*(.5-.5*std::cos(2*std::numbers::pi*j/window));
        detail::search_fft::fft(work,false,fft);
        auto& p=spectra.emplace_back(n/2);
        for(int k=0;k<n/2;++k) mean[k]+=p[k]=std::norm(work[k]);
    }
    int top=lo;
    for(int k=lo;k<=hi;++k) if(mean[k]>mean[top]) top=k;
    std::printf("Max mean power %.2f Hz, %.1f dB relative to neighboring bins\n",peak_hz(mean,top),level(mean,top));
    std::vector<std::pair<double,int>> maxima;
    for(int k=lo;k<=hi;++k)
        if(mean[k]>mean[k-1]&&mean[k]>mean[k+1]) maxima.emplace_back(level(mean,k),k);
    std::sort(maxima.rbegin(),maxima.rend());
    int count=0;
    for(auto [db,k]:maxima) if(count++<5)
        std::printf("Local contrast %.2f Hz %.1f dB\n",peak_hz(mean,k),db);
    for(std::size_t start=0;start<spectra.size();start+=250) {
        const auto end=std::min(start+250,spectra.size());
        Spectrum sum(n/2);
        for(std::size_t i=start;i<end;++i)
            for(int k=lo-100;k<=hi+100;++k) sum[k]+=spectra[i][k];
        int best=lo;
        for(int k=lo;k<=hi;++k) if(sum[k]>sum[best]) best=k;
        std::printf("At %.1f s, %zu hops, %.2f Hz, %.1f dB\n",
            start*dt,end-start,peak_hz(sum,best),level(sum,best));
    }
    // Test the deployed decoder at the nearest Hz, without an expected callsign.
    const double carrier=std::round(peak_hz(mean,top));
    std::string text;
    datapump::legacy::Receiver receiver({datapump::legacy::Mode::morse,carrier},
        [&](std::string_view s){text+=s;});
    receiver.push(x);
    std::printf("Legacy at %.0f Hz <%s>\n",carrier,text.c_str());
    for(double threshold:{10.,13.,16.}) {
        Spectrum strength,freq;
        int last=-10,first=-1,previous=-1;
        std::string marks,letters;
        auto end_letter=[&]() {
            if(!marks.empty()) letters+=datapump::legacy::detail::morse_letter(marks);
            marks.clear();
        };
        auto report=[&]() {
            if(first<0||last-first<3) return;
            double duration=dt*(last-first+1);
            std::printf(" %.2f/%.2f",.05+dt*first,duration);
            // Prior RS-44 measurement: roughly 180 ms dots. This is a hypothesis
            // about keying, not a general decoder or an automatic identification.
            if(previous>=0&&dt*(first-previous-1)>.36) end_letter();
            marks+=duration>.36?'-':'.';
            previous=last;
        };
        std::printf("%.0f dB key start/duration (s)",threshold);
        for(int i=0;i<int(spectra.size());++i) {
            const auto& p=spectra[i];
            auto s=level(p,top,true);
            if(s<threshold) continue;
            strength.push_back(s);
            int k=top;
            for(int j=top-5;j<=top+5;++j) if(p[j]>p[k]) k=j;
            if(p[k-1]<p[k]&&p[k+1]<p[k])freq.push_back(peak_hz(p,k));
            if(i-last>4) {report();first=i;}
            last=i;
        }
        report();
        end_letter();
        std::printf("\n180 ms prior <%s>",letters.c_str());
        if(strength.empty()||freq.empty()) {
            std::printf("\n%zu/%zu frames above threshold, no median peak\n",strength.size(),spectra.size());
            continue;
        }
        std::printf("\n%zu/%zu frames above threshold, median %.2f Hz at %.1f dB bin excess\n",
            strength.size(),spectra.size(),median(freq),median(strength));
    }
} catch(const std::exception& e) {std::fprintf(stderr,"%s\n",e.what());return 1;}
