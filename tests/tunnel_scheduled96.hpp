#pragma once

// Experimental scheduled Tunnel waveform. Both the extent and the coordinate
// come from the local calendar. No framing, length or ordinal comes from air.
#include "tunnel_slow_page.hpp"
#include "datapump/stream_codec.hpp"
#include <numbers>
#include <chrono>
#include <deque>
#include <iomanip>
#include <ostream>

namespace scheduled96 {
using datapump::Bytes;
using datapump::tunnel::Record;
using datapump::tunnel::Message;
using Complex=std::complex<float>;
constexpr unsigned source_count=54, slots=96, field_size=96;
constexpr unsigned sample_rate=12000, width=80, skip=10;
constexpr unsigned training=10*width-skip, extent=field_size*width-skip;
constexpr unsigned choices=256;
static_assert(source_count*8==slow_page::required_bits);

// The first 54 interleaved bytes are a complete minimal protected page for
// the nano layout. Keep the native page tag and erasure verifier. The outer
// code uses one byte per coordinate, so dropped siblings cost only one byte.
inline Bytes encode(const Record& page) {
    Bytes data(source_count);
    for(unsigned i=0;i<source_count;++i)data[i]=slow_page::fragment(page,i,8);
    return datapump::fec::rs_encode(data,slots);
}

struct Observations {
    std::array<std::optional<std::uint8_t>,source_count+slots> at{};
    unsigned count() const {
        return std::count_if(at.begin(),at.end(),[](const auto& cell){return cell.has_value();});
    }
    std::optional<Message> verify(const std::string& channel="0") const {
        if(count()<source_count)return {};
        Bytes data(at.size());
        std::vector<std::size_t> erased;
        for(unsigned i=0;i<at.size();++i) {
            if(at[i])data[i]=*at[i];
            else erased.push_back(i);
        }
        try {datapump::fec::rs_correct(data,slots,erased);}
        catch(const datapump::Error&){return {};}
        slow_page::Join join(channel);
        for(unsigned i=0;i<source_count;++i)
            if(auto msg=join.add(i,8,data[i]))return msg;
        return {};
    }
};

// The same sign sequence as the measured 96-character December 29 fields.
// Every body character holds one tone for five bit periods. The accumulated
// phase sign is one Walsh coordinate multiplied by a fixed public sign.
inline Bytes field(unsigned slot,unsigned value) {
    if(slot>=slots||value>=choices)throw std::out_of_range("scheduled symbol");
    const auto alphabet=datapump::tunnel::binary_alphabet();
    Bytes out{'{','{','D'};
    unsigned last=0;
    auto put=[&](unsigned sign){out.push_back(alphabet[sign^last]);last=sign;};
    for(unsigned i=0;i<7;++i)put(((slot^0x55u)>>i)&1u);
    std::uint32_t state=10511;
    unsigned mask=1;
    while(out.size()<field_size) {
        state=1664525u*state+1013904223u;
        put((std::popcount(mask&value)^int(state>>31))&1);
        mask=(mask<<1)^((mask&128)?0x11d:0);
    }
    return out;
}

struct Hit {
    float vote=0;
    unsigned start=0,polarity=0;
    float hz=0;
};
struct Ranked {
    std::array<Hit,choices> hits{};
    unsigned best() const {
        return unsigned(std::max_element(hits.begin(),hits.end(),
            [](auto a,auto b){return a.vote<b.vote;})-hits.begin());
    }
    float ratio() const {
        const unsigned v=best();
        float other=0;
        for(unsigned i=0;i<choices;++i)if(i!=v)other=std::max(other,hits[i].vote);
        return hits[v].vote/std::max(1.e-15f,other);
    }
};

class Bank {
    using Row=std::array<Complex,width>;
    using Table=std::array<Complex,choices>;
    static constexpr unsigned body=field_size-10;
    static constexpr double tau=2*std::numbers::pi;
    struct Basis {
        Row sum,diff;
        std::array<Complex,training> pilot;
        std::array<Complex,body> rotation;
    };
    std::array<Basis,2> basis{};
    struct Index {unsigned prev,next;float a,b;};
    std::array<Index,body> indices{};
    static void hadamard(Table& x) {
        for(unsigned w=1;w<choices;w*=2)
            for(unsigned k=0;k<choices;k+=2*w)
                for(unsigned j=0;j<w;++j) {
                    auto a=x[k+j],b=x[k+j+w];
                    x[k+j]=a+b;x[k+j+w]=a-b;
                }
    }
public:
    explicit Bank(unsigned slot) {
        using datapump::tunnel::character_baseband;
        const auto alphabet=datapump::tunnel::binary_alphabet();
        const auto zero=field(slot,0);
        unsigned prev=0,mask=1;
        float sign=1;
        for(unsigned j=0;j<body;++j) {
            float after=zero[j+10]==alphabet[1]?-sign:sign;
            indices[j]={prev,mask,sign,after};
            prev=mask;sign=after;
            mask=(mask<<1)^((mask&128)?0x11d:0);
        }
        for(unsigned state:{0,1}) {
            auto& b=basis[state];
            Complex phase=1;
            auto advance=[](const auto& a){return a.back()*a.back()*std::conj(a[a.size()-2]);};
            for(unsigned i=0;i<10;++i) {
                const auto a=character_baseband(zero[i],state);
                for(unsigned k=i?0:skip;k<width;++k)b.pilot[i*width+k-skip]=std::conj(phase*a[k*4]);
                phase*=advance(a);
            }
            const auto a=character_baseband(alphabet[0],state),d=character_baseband(alphabet[1],state);
            if(std::abs(advance(a)+advance(d))>.0001)throw std::logic_error("character endpoints");
            for(unsigned k=0;k<width;++k) {
                b.sum[k]=.5f*std::conj(a[4*k]+d[4*k]);
                b.diff[k]=.5f*std::conj(a[4*k]-d[4*k]);
            }
            for(auto& r:b.rotation){r=std::conj(phase);phase*=advance(a);}
        }
    }

    // Two projections per character, indexed by entering and leaving
    // phase, let one Walsh transform score every possible protected byte.
    // Keep the best timing and tone separately for each byte hypothesis.
    void search(std::span<const float> samples,Ranked& out,float hz,unsigned stride=2) const {
        if(samples.size()<extent||samples.size()>extent+sample_rate*2||
           !stride||width%stride||!std::isfinite(hz)||std::abs(hz)>100)
            throw std::invalid_argument("scheduled search window");
        std::vector<Complex> x(samples.size());
        std::vector<double> power(x.size()+1);
        for(unsigned i=0;i<x.size();++i) {
            if(!std::isfinite(samples[i]))throw std::invalid_argument("non-finite audio");
            x[i]=samples[i]*std::polar(1.f,float(-tau*hz*i/sample_rate));
            power[i+1]=power[i]+std::norm(x[i]);
        }
        const unsigned starts=unsigned(x.size())-extent+1;
        struct Pair {Complex sum,diff;};
        std::vector<Pair> letters(x.size());
        for(unsigned state=0;state<2;++state) {
            const auto& b=basis[state];
            for(unsigned at=training;at+width<=x.size();at+=stride) {
                Complex sum{},diff{};
                for(unsigned k=0;k<width;++k) {
                    sum+=x[at+k]*b.sum[k];
                    diff+=x[at+k]*b.diff[k];
                }
                letters[at]={sum,diff};
            }
            for(unsigned i=0;i<starts;i+=stride) {
                const double p=power[i+extent]-power[i];
                if(p<1.e-14)continue;
                Table z{};
                for(unsigned k=0;k<training;++k)z[0]+=x[i+k]*b.pilot[k];
                for(unsigned j=0;j<body;++j) {
                    auto [m,n,a,d]=indices[j];
                    const auto& l=letters[i+training+width*j];
                    z[m]+=l.sum*b.rotation[j]*a;
                    z[n]+=l.diff*b.rotation[j]*d;
                }
                hadamard(z);
                const float scale=float(2./p);
                for(unsigned v=0;v<choices;++v) {
                    auto vote=std::norm(z[v])*scale;
                    if(vote>out.hits[v].vote)out.hits[v]={vote,i,state,hz};
                }
            }
        }
    }
};
inline unsigned coordinate(unsigned slot) {
    if(slot>=slots)throw std::out_of_range("calendar");
    return source_count+slot;
}

struct Decision {
    unsigned slot=0,value=0;
    double vote=0,ratio=0,delay=0,hz=0,seconds=0;
    int polarity=0,tracked=0;
    bool strong() const {return vote>65&&ratio>1.055;}
    bool weak() const {return vote>24&&ratio>1.002;}
    double merit() const {return vote*(1.-1./std::max(1.,ratio));}
    static void heading(std::ostream& o) {
        o<<"slot,value,vote,ratio,delay,hz,polarity,tracked,seconds\n"<<std::setprecision(9);
    }
    void print(std::ostream& o) const {
        o<<slot<<','<<value<<','<<vote<<','<<ratio<<','<<delay<<','<<hz<<','<<polarity<<','<<tracked<<','<<seconds<<std::endl;
    }
};

class Detector {
    std::deque<Decision> locks;
    unsigned misses=0;
    std::deque<Decision> candidates;
    static double median(std::vector<double> x) {
        std::sort(x.begin(),x.end());
        return x[x.size()/2];
    }
public:
    // relative_start is x[0] UTC minus local slot UTC. Only the public key
    // boundary and fixed integration length enter the search.
    Decision decide(unsigned i,std::span<const float> x,double relative_start, double center=1.49,
                    double half=.16, double nominal=-14., bool track=true){
        using namespace std::chrono;
        auto start=steady_clock::now();
        if(i>=slots||!std::isfinite(relative_start)||!std::isfinite(center)||!std::isfinite(half)||half<0||half>.9)
            throw std::invalid_argument("calendar search");
        Decision r{};r.slot=i;
        if(x.size()<extent)return r;
        const bool locked=track&&locks.size()>=3&&misses<3;
        if(locked){
            std::vector<double> d,h;
            for(const auto& a:locks){d.push_back(a.delay);h.push_back(a.hz);}
            center=median(d);nominal=median(h);half=.060;r.tracked=1;
        }
        const double diff=relative_start;
        if(diff>center+half||diff+x.size()/double(sample_rate)<center-half+extent/double(sample_rate))return r;
        const auto lo=std::max(0LL,std::llround((center-half-diff)*sample_rate));
        const auto hi=std::min((long long)x.size()-extent,std::llround((center+half-diff)*sample_rate));
        if(hi<lo)return r;
        auto window=x.subspan(lo,hi-lo+extent);
        Bank bank(i);
        Ranked ranked;
        if(locked) {
            for(float delta:{-.5f,0.f,.5f})bank.search(window,ranked,float(nominal)+delta);
        } else {
            for(int delta=-6;delta<=6;++delta)bank.search(window,ranked,float(nominal+delta),4);
            bank.search(window,ranked,0,4);
            const float best=ranked.hits[ranked.best()].hz;
            for(float delta:{-.5f,0.f,.5f})bank.search(window,ranked,best+delta);
        }
        auto v=ranked.best();auto a=ranked.hits[v];
        r.value=v;r.vote=a.vote;r.ratio=ranked.ratio();r.hz=a.hz;
        r.delay=diff+(lo+a.start)/double(sample_rate);r.polarity=a.polarity;
        // Acquire from independent slots. A single weak maximum cannot
        // prescribe a new time origin, correction or schedule to the receiver.
        bool good=r.strong()&&r.vote>92&&r.ratio>1.1;
        if(!locked&&r.vote>38&&r.ratio>1.045) {
            candidates.push_back(r);if(candidates.size()>12)candidates.pop_front();
            std::deque<Decision> cluster;
            for(const auto& c:candidates)
                if(std::abs(c.delay-r.delay)<.057&&std::abs(c.hz-r.hz)<=1.0)cluster.push_back(c);
            if(cluster.size()>=3){locks=cluster;misses=0;good=false;}
        }
        if(good||(locked&&r.vote>35&&r.ratio>1.08)){
            locks.push_back(r);if(locks.size()>9)locks.pop_front();
            misses=0;
        } else if(locked&&++misses>=6){locks.clear();candidates.clear();}
        r.seconds=duration<double>(steady_clock::now()-start).count();
        return r;
    }
};

// Keep high-confidence recovery separate from bounded reliability-ranked
// erasure trials. Both use the same full native page verification.
struct Session {
    Observations independent,combined,initial;
    std::optional<Message> alone,both,softAlone,softBoth;
    std::vector<Decision> ranked;
    explicit Session(Observations previous={}):combined(previous),initial(previous) {
        for(unsigned j=source_count;j<previous.at.size();++j)
            if(previous.at[j])throw std::invalid_argument("prior overlaps scheduled repair");
    }
    std::optional<Message> recover(Observations base)const {
        const unsigned need=source_count-base.count();
        if(ranked.size()<need)return {};
        // Try the most reliable positions first. The original page verifier
        // is mandatory even when there are exactly 54 outer-code equations.
        unsigned trial=0;
        for(unsigned j=0;j<ranked.size();++j) {
            const auto& d=ranked[j];
            base.at[coordinate(d.slot)]=d.value;
            auto spare=int(j+1)-int(need);
            if(spare<0||spare%2)continue;
            if(trial++<5||j+3>=ranked.size())if(auto m=base.verify())return m;
        }
        return {};
    }
    void accept(const Decision& d) {
        if(d.value>=choices||!std::isfinite(d.vote)||!std::isfinite(d.ratio))
            throw std::invalid_argument("invalid decision");
        unsigned j=coordinate(d.slot);
        if(d.strong()){
            if(independent.at[j])throw std::runtime_error("duplicate slot");
            independent.at[j]=combined.at[j]=d.value;
            if(!both)both=combined.verify();
            if(!alone)alone=independent.verify();
        }
        if(!d.weak()||ranked.size()>=slots)return;
        if(std::any_of(ranked.begin(),ranked.end(),[&](auto& a){return a.slot==d.slot;}))
            throw std::runtime_error("duplicate reliability input");
        ranked.push_back(d);
        std::stable_sort(ranked.begin(),ranked.end(),[](auto a,auto b){return a.merit()>b.merit();});
        if(!softBoth)softBoth=recover(initial);
        if(!softAlone)softAlone=recover({});
    }
};
} // namespace scheduled96
