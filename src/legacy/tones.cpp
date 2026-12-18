#include "datapump/legacy/tones.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <limits>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace datapump::legacy {
namespace {
constexpr double pi=std::numbers::pi;
constexpr std::array<double,50> ctcss_frequencies{
    67.,69.3,71.9,74.4,77.,79.7,82.5,85.4,88.5,91.5,94.8,97.4,100.,
    103.5,107.2,110.9,114.8,118.8,123.,127.3,131.8,136.5,141.3,146.2,
    151.4,156.7,159.8,162.2,165.5,167.9,171.3,173.8,177.3,179.9,183.5,
    186.2,189.9,192.8,196.6,199.5,203.5,206.5,210.7,218.1,225.7,229.1,
    233.6,241.8,250.3,254.1
};
// IC-7100 full manual, section 4, DTCS operation.
constexpr std::array<unsigned,104> codes{
    023,054,0125,0165,0245,0274,0356,0445,0506,0627,0732,
    025,065,0131,0172,0246,0306,0364,0446,0516,0631,0734,
    026,071,0132,0174,0251,0311,0365,0452,0523,0632,0743,
    031,072,0134,0205,0252,0315,0371,0454,0526,0654,0754,
    032,073,0143,0212,0255,0325,0411,0455,0532,0662,
    036,074,0145,0223,0261,0331,0412,0462,0546,0664,
    043,0114,0152,0225,0263,0332,0413,0464,0565,0703,
    047,0115,0155,0226,0265,0343,0423,0465,0606,0712,
    051,0116,0156,0243,0266,0346,0431,0466,0612,0723,
    053,0122,0162,0244,0271,0351,0432,0503,0624,0731
};
constexpr std::uint32_t mask=0x7fffff;
std::uint32_t codeword(unsigned code) {
    // Systematic cyclic Golay (23,12), then LSB first on air.
    const std::uint32_t data=0x800|code;
    std::uint32_t remainder=data<<11;
    for(int i=22;i>=11;--i)
        if(remainder&(1u<<i))remainder^=0xc75u<<(i-11);
    return (remainder<<12)|data;
}
std::uint32_t rotate(std::uint32_t w) {return (w>>1)|((w&1)<<22);}
std::uint32_t canonical(std::uint32_t w) {
    auto result=w;
    for(int i=0;i<23;++i,w=rotate(w))result=std::min(result,w);
    return result;
}
struct Pattern {std::uint32_t bits; unsigned code; bool inverted;};
std::vector<Pattern> patterns() {
    std::vector<Pattern> out;
    out.reserve(codes.size()*2*23);
    for(auto code:codes)for(bool inverse:{false,true}) {
        auto word=codeword(code)^(inverse?mask:0);
        for(int r=0;r<23;++r,word=rotate(word))out.push_back({word,code,inverse});
    }
    return out;
}
struct ToneFit {
    double power=0,offset=0,coarse=0;
};
ToneFit fit(std::span<const double> x,double hz,double rate) {
    // Three coherent windows give a residual frequency estimate.
    const double step=-2*pi*hz/rate;
    const double cs=std::cos(step),sn=std::sin(step);
    double re=1,im=0;
    std::array<double,3> a{},b{};
    for(std::size_t i=0;i<x.size();++i) {
        const auto part=std::min<std::size_t>(2,3*i/x.size());
        a[part]+=x[i]*re;b[part]+=x[i]*im;
        const double next=re*cs-im*sn;im=re*sn+im*cs;re=next;
    }
    double cross=0,dot=0,real=0,imag=0;
    for(unsigned i=0;i<3;++i) {real+=a[i];imag+=b[i];}
    for(unsigned i=0;i<2;++i) {
        cross+=a[i]*b[i+1]-b[i]*a[i+1];
        dot+=a[i]*a[i+1]+b[i]*b[i+1];
    }
    const double offset=std::atan2(cross,dot)*rate*3/(2*pi*x.size());
    double coarse=0;
    for(unsigned i=0;i<3;++i)coarse+=a[i]*a[i]+b[i]*b[i];
    return {real*real+imag*imag,offset,coarse};
}
std::string code_name(unsigned c) {
    char s[8];std::snprintf(s,sizeof(s),"%03o",c);return s;
}
}

struct ToneDecoder::Impl {
    Announce announce;
    std::array<double,97> taps{};
    std::array<double,97> fir{};
    std::size_t pos=0;
    std::uint64_t samples=0;
    std::deque<double> low;
    std::deque<double> burst;
    std::vector<Pattern> words=patterns();
    std::string current,previous;
    unsigned same=0,miss=0;
    std::uint64_t last_emit=0;

    explicit Impl(Announce cb):announce(std::move(cb)) {
        // Windowed-sinc antialias filter, decimated by eight to 1 kHz.
        constexpr double cutoff=310./8000.;
        double sum=0;
        for(std::size_t i=0;i<taps.size();++i) {
            const int n=static_cast<int>(i)-48;
            const double sinc=n?std::sin(2*pi*cutoff*n)/(pi*n):2*cutoff;
            const double win=.5-.5*std::cos(2*pi*i/(taps.size()-1));
            sum+=(taps[i]=sinc*win);
        }
        for(auto& v:taps)v/=sum;
    }
    double filtered() const {
        double v=0;
        for(std::size_t k=0;k<taps.size();++k)
            v+=taps[k]*fir[(pos+fir.size()-1-k)%fir.size()];
        return v;
    }
    double ctcss() const {
        if(low.size()<1200)return {};
        std::array<double,600> x{};
        std::copy(low.end()-600,low.end(),x.begin());
        double mean=0,energy=0;
        for(double v:x)mean+=v;
        mean/=x.size();
        for(auto& v:x) {v-=mean;energy+=v*v;}
        if(energy<1e-8)return {};
        double best=0;ToneFit winner{};double hz=0;
        for(double f:ctcss_frequencies) {
            auto result=fit(x,f,1000.);
            if(result.coarse>best) {best=result.coarse;winner=result;hz=f;}
        }
        if(std::abs(winner.offset)>std::max(.35,.008*hz))return {};
        // Correct the phase slope before measuring full-window purity.
        // The short-window search also admits the specified frequency error.
        const auto refined=fit(x,hz+winner.offset,1000.);
        if(2*refined.power/(x.size()*energy)<.78)return {};
        // WWV and other keyed subcarriers can look like a continuous tone
        // inside a 600 ms window. Require stable narrowband amplitude over
        // 1.2 seconds, spanning a complete second of such keying.
        std::array<double,1200> stable{};
        std::copy(low.end()-1200,low.end(),stable.begin());
        double stable_mean=0;
        for(double v:stable)stable_mean+=v;
        stable_mean/=stable.size();
        for(auto& v:stable)v-=stable_mean;
        double weakest=std::numeric_limits<double>::infinity(),strongest=0;
        for(std::size_t i=0;i<stable.size();i+=100) {
            const auto p=fit(std::span<const double>(stable).subspan(i,100),hz+winner.offset,1000.).power;
            weakest=std::min(weakest,p);strongest=std::max(strongest,p);
        }
        if(weakest<.36*strongest)return {};
        return hz;
    }
    std::string dcs() const {
        if(low.size()<540)return {};
        // Test fractional symbol phases using center samples. Three repeated
        // words must agree, with at most one error in each and three overall.
        const std::size_t n=low.size();
        double mean=0,energy=0;
        for(std::size_t i=n-540;i<n;++i)mean+=low[i];
        mean/=540;
        for(std::size_t i=n-540;i<n;++i) {double v=low[i]-mean;energy+=v*v;}
        if(energy<1e-8)return {};
        unsigned best=4;
        std::uint32_t winner=0;
        bool found=false,ambiguous=false;
        // ETSI allows ±2 percent rate error. A small clock grid prevents
        // accumulated drift across the three words from hiding a valid code.
        for(const double baud:{131.7,132.6,133.5,134.4,135.3,136.2,137.1})
        for(unsigned phase=0;phase<8;++phase) {
            std::array<std::uint32_t,3> received{};
            for(unsigned bit=0;bit<69;++bit) {
                const double at=static_cast<double>(n-1-phase)-
                    (68-bit)*(1000./baud);
                const auto i=static_cast<std::size_t>(at);
                const double frac=at-i;
                const double v=low[i]*(1-frac)+low[std::min(i+1,n-1)]*frac-mean;
                if(v>0)received[bit/23]|=1u<<(bit%23);
            }
            for(const auto& p:words) {
                const unsigned a=std::popcount(received[0]^p.bits);
                if(a>1)continue;
                const unsigned b=std::popcount(received[1]^p.bits);
                if(b>1)continue;
                const unsigned c=std::popcount(received[2]^p.bits);
                if(c>1)continue;
                const unsigned score=a+b+c;
                // Rotations are the same on-air word. The complement is
                // a different physical polarity and may encode another code.
                const auto key=canonical(p.bits);
                if(!found||score<best) {best=score;winner=key;found=true;ambiguous=false;}
                else if(score==best&&key!=winner)ambiguous=true;
            }
        }
        if(!found||ambiguous)return {};
        std::string normal,reverse;
        for(auto code:codes) {
            const auto word=codeword(code);
            const auto key=canonical(word),inv=canonical(word^mask);
            if(key==winner)normal=code_name(code);
            if(inv==winner)reverse=code_name(code);
        }
        if(normal.empty()||reverse.empty())return {};
        return "DCS "+normal+"N / "+reverse+"I";
    }
    bool tone_burst() const {
        if(burst.size()<1600)return false;
        std::array<double,1600> x{};
        std::copy(burst.end()-1600,burst.end(),x.begin());
        double energy=0;for(double v:x)energy+=v*v;
        if(energy<1e-8)return false;
        return 2*fit(x,1750.,8000.).power/(x.size()*energy)>.88;
    }
    void check() {
        std::string detected;
        double hz=0;
        if(tone_burst()) {detected="1750 Hz tone burst";hz=1750;}
        else if(const auto tone=ctcss();tone>0) {
            hz=tone;
            const auto tenths=std::lround(hz*10);
            detected="CTCSS "+std::to_string(tenths/10)+"."+std::to_string(tenths%10)+" Hz";
        } else if(auto t=dcs();!t.empty()) {detected=std::move(t);hz=100;}
        if(detected.empty()) {
            if(++miss>=2) {current.clear();previous.clear();same=0;}
            return;
        }
        miss=0;
        if(detected==previous)++same;
        else {previous=detected;same=1;}
        if(same<2)return;
        if(detected!=current||samples-last_emit>=40000) {
            current=detected;last_emit=samples;
            if(announce)announce(hz,current);
        }
    }
    void push(std::span<const float> input) {
        for(float sample:input) {
            const double v=std::isfinite(sample)?std::clamp<double>(sample,-4.,4.):0.;
            fir[pos]=v;pos=(pos+1)%fir.size();
            burst.push_back(v);if(burst.size()>1600)burst.pop_front();
            ++samples;
            if(samples%8==0) {
                low.push_back(filtered());if(low.size()>1200)low.pop_front();
            }
            if(samples%1600==0)check();
        }
    }
};
ToneDecoder::ToneDecoder(Announce announce):impl_(std::make_unique<Impl>(std::move(announce))) {}
ToneDecoder::~ToneDecoder()=default;
void ToneDecoder::push(std::span<const float> pcm) {impl_->push(pcm);}
}
