#include "datapump/legacy/sos.hpp"
#include "datapump/legacy/modem.hpp"
#include <fft/kiss_fftr.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <deque>
#include <numbers>
#include <utility>
#include <vector>

namespace datapump::legacy {
std::string sos_snr_label(int db) {
    db=std::clamp(db,-99,99);
    const int magnitude=std::abs(db);
    return {db<0?'-':'+',char('0'+magnitude/10),char('0'+magnitude%10),'d','B'};
}

namespace {
using Index=std::uint64_t;
constexpr Index history=8192*256;
constexpr double tau=2*std::numbers::pi;

// Absolute offsets keep old results on the original waterfall clock. Only
// the monitor worker touches this ring. No FFT work is required while off.
struct Audio {
    std::vector<float> ring;
    Index first=0,end=0;
    void append(std::span<const float> pcm) {
        if(pcm.empty())return;
        if(ring.empty())ring.resize(history);
        end+=pcm.size();
        if(end-first>history)first=end-history;
        pcm=pcm.last(std::min<std::size_t>(history,pcm.size()));
        auto i=end-pcm.size();
        for(float x:pcm)ring[i++%history]=std::isfinite(x)?std::clamp(x,-1.f,1.f):0.f;
    }
    float operator[](Index i) const {return ring[i%history];}
};

struct Mark {
    Index start=0,end=0;
    float power=0,left=0,right=0,nearby=0;
};
using Pattern=std::array<Mark,9>;

// A sender can stop to think between letters. Only the three groups
// themselves (5, 11 and 5 dot units) carry reliable speed information.
double pause(const Pattern& marks,int i) {
    return double(marks[i+1].start-marks[i].end);
}
int guard_units(const Pattern& marks,double unit) {
    // A continuous prosign can repeat after a character space. Separately
    // sent letters need a word boundary on both sides, even if only one
    // of the two internal pauses was stretched.
    const int guard=std::max(pause(marks,2),pause(marks,5))>1.8*unit?4:2;
    // A slow, steady tap must not put an extra dot just outside the
    // guard. Cover at least the shortest space between successive dots.
    const auto gap=std::min({pause(marks,0),pause(marks,1),pause(marks,6),pause(marks,7)});
    return std::max(guard,int(std::ceil(gap/unit)));
}
bool resolved(double dot,int hop,double max_hops) {
    return dot>=3.25*hop&&dot<=max_hops*hop&&dot>=.018*sample_rate&&dot<=.65*sample_rate;
}
double regular_unit(const Pattern& marks,int hop) {
    const double dot=(marks.back().end-marks.front().start-pause(marks,2)-pause(marks,5))/21;
    if(!resolved(dot,hop,11.5))return 0;
    double error=0;
    for(int i=0;i<9;++i) {
        const bool dash=i>=3&&i<=5;
        const double length=(marks[i].end-marks[i].start)/dot;
        const double delta=length-(dash?3:1);
        // A noise notch inside a dash can split it into a phantom
        // dot and a shortened dash. Require a resolved dot and space.
        if(length<.5||std::abs(delta)>(dash?1.05:.68))return 0;
        error+=delta*delta;
        if(i==2||i==5||i==8)continue;
        const double gap=pause(marks,i)/dot;
        if(gap<.5||gap>1.69)return 0;
        error+=(gap-1)*(gap-1);
    }
    return error<=3.1?dot:0;
}

// Some operators tap at a steady beat. Dashes then leave less silence
// before the next press than dots do. Compare onsets within the three
// triplets and allow extra time at either change of key.
bool steady_taps(const Pattern& marks,double dot) {
    double shortest=marks[1].start-marks[0].start,longest=shortest;
    for(int i:{0,1,3,4,6,7}) {
        const double interval=marks[i+1].start-marks[i].start;
        shortest=std::min(shortest,interval);
        longest=std::max(longest,interval);
    }
    if(shortest<2.5*dot||longest>1.35*shortest)return false;
    for(int i:{2,5})if(marks[i+1].start-marks[i].start<.8*shortest)return false;
    return true;
}

// Estimate the clock from the six short marks alone. Require three
// distinctly longer marks and comparable power across all nine.
double hand_unit(const Pattern& marks,int hop) {
    const auto shorter=std::min(pause(marks,2),pause(marks,5));
    if(shorter<2*hop)return 0;
    std::array<double,6> dots{};
    for(int i=0;i<6;++i) {
        const auto& m=marks[i<3?i:i+3];
        dots[i]=double(m.end-m.start);
    }
    std::sort(dots.begin(),dots.end());
    const auto dot=(dots[2]+dots[3])*.5;
    // Also allow the next finer time resolution. A wider window can
    // merge a room reflection or a noise burst into the first mark.
    if(!resolved(dot,hop,23)||dots.front()<.5*dot||dots.back()>1.85*dot)return 0;
    std::array<double,3> dashes{};
    double min_power=marks.front().power/double(marks.front().end-marks.front().start);
    double max_power=min_power;
    for(int i=0;i<9;++i) {
        const auto length=double(marks[i].end-marks[i].start);
        if(i>=3&&i<=5)dashes[i-3]=length;
        const auto power=marks[i].power/length;
        min_power=std::min(min_power,power);
        max_power=std::max(max_power,power);
    }
    if(min_power<.15*max_power)return 0;
    // One held key need not set the pace of the whole O. Bound it by
    // the other dashes and check for a concealed extra gap on the PCM.
    std::sort(dashes.begin(),dashes.end());
    if(dashes[0]<std::max(1.75*dot,1.25*dots.back())||dashes[1]>5*dot||
       dashes[2]>std::clamp(2.5*dashes[1],5*dot,8*dot))return 0;
    std::array<double,6> gaps{pause(marks,0),pause(marks,1),pause(marks,3),
                              pause(marks,4),pause(marks,6),pause(marks,7)};
    std::sort(gaps.begin(),gaps.end());
    const auto typical=(gaps[2]+gaps[3])*.5;
    if(gaps.front()<.35*dot||gaps.back()>6*dot)return 0;
    if(steady_taps(marks,dot))return dot;
    // An isolated letter-sized break inside a triplet can spell
    // something else (for example E I O S). Check for it even when
    // the breaks on either side of the dashes are long.
    if(gaps.back()>2*typical&&gaps.back()>=.8*shorter)return 0;
    // Dots and dashes can form a continuous group with just one
    // hesitation. Neither change of key has to be a letter space.
    if(gaps.back()<=2.4*dot&&shorter>=.45*typical)return dot;
    const bool separated=shorter>=2*dot&&shorter>=1.3*typical&&
        (std::max(pause(marks,2),pause(marks,5))>=1.8*typical||shorter>gaps.back());
    return separated?dot:0;
}

double fit(const Pattern& marks,const Mark& before,int hop) {
    double unit=regular_unit(marks,hop);
    if(!unit)unit=hand_unit(marks,hop);
    if(!unit)return 0;
    // Allow thinking time, but never assemble a call from arbitrarily
    // distant snippets. Extra marks on this carrier break the pattern.
    for(int i:{2,5})
        if(pause(marks,i)<.5*unit||pause(marks,i)>std::max(14*unit,2.*sample_rate))return 0;
    const double boundary=(guard_units(marks,unit)+.25)*unit;
    double power=0,left=0,right=0,nearby=0;
    for(const auto& m:marks) {
        power+=m.power;left+=m.left;right+=m.right;nearby+=m.nearby;
    }
    // Require a spectral peak across the marks. Keying sidebands are
    // synchronous and would otherwise produce numerous phantom stations.
    if(power<.97*std::max(left,right)||power<1.4*nearby)return 0;
    // A short noise spike before acquisition has little energy relative
    // to a dot. A real extra element invalidates the group boundary.
    if(before.end&&marks.front().start-before.end<boundary&&before.power>power/60)return 0;
    return unit;
}

// Each FFT bin has two envelope gates. A sustained mark can fade, and
// room tails that bridge gaps at the lower gate may clear the upper one.
struct Track {
    Pattern marks{};
    Mark before;
    double pending=0;
    bool keyed=false;
    void update(Index time,int hop,const float* p,float level,auto&& candidate) {
        if(*p>level*(keyed?.76f:1.f)) {
            if(!keyed) {
                before=marks.front();
                std::move(marks.begin()+1,marks.end(),marks.begin());
                marks.back()={time};
                keyed=true;pending=0;
            }
            auto& mark=marks.back();
            mark.power+=*p;
            mark.left+=p[-1];mark.right+=p[1];
            mark.nearby+=std::max({p[-2],p[2],p[-3],p[3],p[-4],p[4]});
            return;
        }
        if(keyed) {
            marks.back().end=time;
            keyed=false;
            if(marks.front().end)pending=fit(marks,before,hop);
        }
        if(pending&&time-marks.back().end>=(guard_units(marks,pending)+.25)*pending) {
            candidate(marks,pending);
            pending=0;
        }
    }
};

struct Proposal {
    Index end=0;
    double unit=0,hz=0,bin=0;
    bool spaced=false;
    float score=0;
};
struct Channel {
    float peak=0;
    std::array<Track,2> tracks;
    float integrated=0;
    Proposal proposal;
};

// Weak regular keying can have convincing evidence over the entire call
// even when noise breaks individual marks. Sample the two symmetric timing
// templates backwards from a possible last dot, including real quiet on
// both sides. The neighboring scale takes over when a dot exceeds 8 hops.
struct Rhythm {
    static constexpr unsigned delay=40,rows=288;
    double spacing;
    int length,guard;
    std::array<unsigned,35> ages{};
    Rhythm(double dot,bool spaced):spacing(dot),length(spaced?27:23),guard(spaced?4:2) {
        for(int i=-guard;i<length+guard;++i)
            ages[i+guard]=delay+std::lround(i*spacing);
    }
    bool keyed(int i) const {
        if(i<0||i>=length)return false;
        if(i>=length/2)i=length-1-i;
        if(i<5)return i%2==0;
        i-=length==23?6:8;
        return i>=0&&i%4<3;
    }
    // Proposal only. A missing first or last dot must neither rule out
    // integration with later copies nor by itself certify a distress call.
    float contrast(const float* bin,unsigned row) const {
        float on=0,off=0;
        for(int i=-guard;i<length+guard;++i) {
            const auto p=std::min(16.f,bin[(row+rows-ages[i+guard])%rows]);
            (keyed(i)?on:off)+=p;
        }
        on/=15;off/=length+2*guard-15;
        return on>2.4f&&on>1.95f*off?on-1.5f*off:0;
    }
    bool local_peak(const std::array<float,rows>* band,unsigned row) const {
        std::array<float,9> strength{};
        for(int i=0;i<length;++i)if(keyed(i)) {
            auto r=(row+rows-ages[i+guard])%rows;
            for(int j=-4;j<=4;++j)strength[j+4]+=band[j][r];
        }
        for(int j=-4;j<=4;++j)
            if(strength[4]<strength[j+4]*(std::abs(j)<=1?.98:1.3))return false;
        return true;
    }
    Pattern pattern(double start,double unit) const {
        Pattern marks;
        const auto at=[&](int i) {
            return Index(start+i*unit);
        };
        int count=0;
        for(int i=0;i<length;++i)if(keyed(i)) {
            if(!keyed(i-1))marks[count++].start=at(i);
            if(!keyed(i+1))marks[count-1].end=at(i+1);
        }
        return marks;
    }
};

// Five time resolutions share the work across all candidate frequencies
// in each transform. 4..64 ms hops give several measurements in each dot
// and a progressively narrower passband at slower sending rates.
struct Bank {
    const int n,hop;
    std::vector<float> window,input,power;
    std::vector<kiss_fft_cpx> spectrum;
    std::vector<Channel> channels;
    std::vector<Rhythm> rhythms;
    std::vector<std::array<float,Rhythm::rows>> energy;
    unsigned row=0;
    unsigned proposals=0;
    kiss_fftr_cfg plan;
    Index next;
    Bank(int size,Index start):n(size),hop(n/8),window(5*hop),input(n),power(n/2+1),
        spectrum(power.size()),channels(power.size()),plan(nullptr),next(start+hop) {
        for(int i=40;i<=80;++i)for(bool spaced:{false,true})rhythms.emplace_back(.1*i,spaced);
        plan=kiss_fftr_alloc(n,0,nullptr,nullptr);
        if(!plan)throw std::bad_alloc();
        for(std::size_t i=0;i<window.size();++i)
            window[i]=static_cast<float>(.5-.5*std::cos(tau*i/window.size()));
    }
    Bank(const Bank&)=delete;
    Bank& operator=(const Bank&)=delete;
    ~Bank(){kiss_fftr_free(plan);}

    void frame(const Audio& audio,Index start,bool historical,auto&& candidate,auto&& refine) {
        const auto end=next;
        next+=hop;
        const auto size=window.size();
        for(std::size_t i=0;i<size;++i)
            input[i]=end-std::max(start,audio.first)+i<size?0.f:audio[end+i-size]*window[i];
        if(end-start<size/2)return;
        kiss_fftr(plan,input.data(),spectrum.data());
        float strongest=0;
        for(std::size_t k=0;k<spectrum.size();++k) {
            const auto z=spectrum[k];
            power[k]=z.r*z.r+z.i*z.i;
            strongest=std::max(strongest,power[k]);
        }
        // Estimate background without letting a prominent other carrier
        // set the noise floor. Near silence, also reject FFT round-off.
        std::array<float,63> sample{};
        for(std::size_t i=0;i<sample.size();++i)sample[i]=power[(i+1)*n/128];
        auto mid=sample.begin()+sample.size()/2;
        std::nth_element(sample.begin(),mid,sample.end());
        const float noise=std::max({*mid/float(std::numbers::ln2),strongest*1e-6f,1e-24f});
        const float floor=noise*4.71f;
        const double resolution=double(sample_rate)/n;
        const auto time=end-size/2;
        if(historical&&energy.empty())energy.resize(power.size());
        if(historical)row=(row+1)%Rhythm::rows;
        const auto tail=(row+Rhythm::rows-Rhythm::delay)%Rhythm::rows;
        const auto first=std::lround(150/resolution),last=std::lround(3750/resolution);
        // Use a short running spectrum to nominate carriers independently
        // of the level of the last mark. Clip impulses and rebalance once
        // per ring to prevent round-off drift on long captures.
        constexpr int span=96;
        if(historical&&row%8==0)proposals=0;
        if(historical)for(int k=first;k<=last;++k) {
            auto& sum=channels[k].integrated;
            const auto& e=energy[k];
            if(row==0) {
                sum=0;
                for(int i=0;i<span;++i)sum+=std::min(64.f,e[tail-i]);
            } else sum+=std::min(64.f,e[tail])-std::min(64.f,e[(tail+Rhythm::rows-span)%Rhythm::rows]);
        }
        for(int k=first;k<=last;++k) {
            auto& bin=channels[k];
            // Do not let a previous loud call set the gate for a much
            // quieter one. Keep the slow release during keying and
            // across short gaps, including at the coarser FFT scales.
            const auto& low=bin.tracks[0];
            const bool idle=!low.keyed&&time-low.marks.back().end>std::max<Index>(sample_rate/2,16*hop);
            bin.peak=std::max(power[k],bin.peak*(idle?.96f:.995f));
            const auto accept=[&](const Pattern& marks,double unit) {
                candidate(marks,unit,resolution*k,resolution);
            };
            bin.tracks[0].update(time,hop,&power[k],std::max(floor,bin.peak*.23f),accept);
            bin.tracks[1].update(time,hop,&power[k],std::max(floor,bin.peak*.41f),accept);
            if(!historical)continue;
            energy[k][row]=power[k]/noise;
            const bool search=bin.integrated>span*1.53f&&bin.integrated<span*26.f&&
                bin.integrated>=channels[k-1].integrated&&bin.integrated>=channels[k+1].integrated;
            auto& pending=bin.proposal;
            if(time<start+Rhythm::delay*hop)continue;
            const auto edge=time-Rhythm::delay*hop;
            if(pending.score&&edge>pending.end+3*hop) {
                if(proposals<4) {++proposals;refine(pending);}
                pending={};
            }
            if(!search)continue;
            const Rhythm* weak=nullptr;
            float contrast=0;
            for(const auto& rhythm:rhythms) {
                if(time-start<(Rhythm::delay+(rhythm.length-.5)*rhythm.spacing)*hop)continue;
                const auto value=rhythm.contrast(energy[k].data(),row);
                if(value>contrast) {weak=&rhythm;contrast=value;}
            }
            if(weak&&contrast>std::max(1.25f,pending.score)&&weak->local_peak(&energy[k],row))
                pending={edge,weak->spacing*hop,resolution*k,resolution,weak->length==27,contrast};
        }
    }
};

// Project each mark onto a sinusoid with its own amplitude and phase.
// Use the exact two-column least-squares fit, including partial cycles.
// The residual retains the entire real PCM passband, including other users.
struct Energy {double tone=0,total=0;Index samples=0;};
struct Carrier {
    double dc,ds;
    explicit Carrier(double hz):dc(std::cos(tau*hz/sample_rate)),ds(std::sin(tau*hz/sample_rate)){}
    Energy project(const Audio& audio,Index start,Index end) const {
        Energy out;
        double c=1,s=0,cc=0,cs=0,xc=0,xs=0;
        for(auto j=start;j<end;++j) {
            const double x=audio[j];
            out.total+=x*x;
            xc+=x*c;xs+=x*s;cc+=c*c;cs+=c*s;
            const double next=c*dc-s*ds;
            s=s*dc+c*ds;c=next;
        }
        const double ss=(end-start)-cc;
        out.tone=(ss*xc*xc+cc*xs*xs-2*cs*xc*xs)/(cc*ss-cs*cs);
        out.samples=end-start;
        return out;
    }
};
enum class Interval { marks, gaps, interiors };
Energy measure(const Audio& audio,const Pattern& marks,double unit,double hz,
               Interval interval=Interval::marks) {
    const Carrier carrier(hz);
    const bool gaps=interval==Interval::gaps;
    const auto trim=std::lround((interval==Interval::interiors?.5:.29)*unit);
    Energy out;
    for(std::size_t i=0;i<marks.size()-gaps;++i) {
        auto start=gaps?marks[i].end:marks[i].start;
        auto end=gaps?marks[i+1].start:marks[i].end;
        const auto margin=std::min<Index>((end-start)/3,trim);
        const auto e=carrier.project(audio,start+margin,end-margin);
        out.tone+=e.tone;out.total+=e.total;out.samples+=e.samples;
    }
    return out;
}

// Look for extra boundary elements between the expected sampling points.
bool isolated(const Audio& audio,const Pattern& marks,double unit,double hz,
              double power) {
    const Carrier carrier(hz);
    const auto begin=marks.front().start,end=marks.back().end;
    const int guard=guard_units(marks,unit);
    const auto level=[&](double center) {
        if(center-.4*unit<audio.first||center+.4*unit>audio.end)return 0.;
        const auto e=carrier.project(audio,Index(center-.4*unit),Index(center+.4*unit));
        return e.tone/(power*e.samples);
    };
    for(double dot=1;dot<=guard;dot+=.125)
        if(level(begin-dot*unit)>.36||level(end+dot*unit)>.36)return false;
    return true;
}
// The search compares keyed and quiet amplitudes, with an independent
// carrier phase in every mark. Fit the long dashes to refine frequency,
// then use prefix sums at that frequency to try nearby speeds and epochs.
struct Observation {
    SosMatch match;
    double unit=0;
    int length=0;
    float intrusion=0;
    std::array<float,35> amplitude{};
    float quality=0;
    bool reported=false;
};
struct Projection {
    std::vector<std::complex<double>> sums;
    Index origin=0;
    void prepare(const Audio& audio,Index first,Index end,double hz) {
        origin=first;
        sums.resize(end-first+1);
        const auto step=std::polar(1.,tau*hz/sample_rate);
        std::complex<double> phase=1;
        sums[0]=0;
        for(auto i=first;i<end;++i) {
            sums[i-first+1]=sums[i-first]+phase*double(audio[i]);
            phase*=step;
        }
    }
    double power(double center,double unit) const {
        const auto half=.46*unit;
        if(center-half<origin||center+half>=origin+sums.size())return 0;
        const auto a=Index(center-half)-origin,b=Index(center+half)-origin;
        return 2*std::norm(sums[b]-sums[a])/double((b-a)*(b-a));
    }
};

struct Accumulation {
    std::array<float,35> error{};
    int count=0;
    float intrusion=0,first=0,last=0;
    // A missing dot and an over-strong dot in another call must not
    // cancel. Pool the squared shortfall at each mark and the leakage in
    // each quiet slot, retaining the position of the worst discrepancy.
    void add(const Observation& obs,const Rhythm& rhythm) {
        for(int i=-rhythm.guard;i<rhythm.length+rhythm.guard;++i) {
            const auto j=i+rhythm.guard;
            const float a=obs.amplitude[j];
            const float e=rhythm.keyed(i)?std::max(0.f,1-a):a;
            error[j]+=e*e;
        }
        first=std::max(first,obs.amplitude[rhythm.guard]);
        last=std::max(last,obs.amplitude[rhythm.guard+rhythm.length-1]);
        intrusion+=obs.intrusion;
        ++count;
    }
    bool matches(const Rhythm& rhythm) const {
        if(intrusion>count*.45f)return false;
        float quiet=0,edgeLoss=0,leakage=0;
        for(int i=-rhythm.guard;i<rhythm.length+rhythm.guard;++i) {
            const float e=error[i+rhythm.guard]/count;
            const bool boundary=i==0||i==rhythm.length-1;
            if(rhythm.keyed(i)) {
                if(e>.50f*.50f)return false;
                if(boundary)edgeLoss=std::max(edgeLoss,e);
            } else {
                quiet+=e;
                leakage=std::max(leakage,e);
            }
        }
        // Even the weaker of the two boundary dots must be distinct
        // from the loudest gap. Noise can fill an omitted end element.
        if(edgeLoss>.34f*.34f||leakage>.60f*.60f)return false;
        // A near-full-strength dot at each end is also persuasive.
        // These can occur in different copies, but the RMS limits
        // above must still hold across the group.
        if(std::sqrt(edgeLoss)+std::sqrt(leakage)>(count==1?.64f:.72f)&&
           std::min(first,last)<.85f)return false;
        const float rms=count==1?.36f:.42f;
        return quiet<(rhythm.length+2*rhythm.guard-15)*rms*rms;
    }
};

}

struct SosSearch::Impl {
    explicit Impl(std::function<void(const SosMatch&)> callback):report(std::move(callback)){}
    std::function<void(const SosMatch&)> report;
    Audio audio;
    Index start=0,cursor=0;
    bool enabled=false,live=false,live_since_history=false;
    std::deque<Bank> banks;
    std::deque<SosMatch> recent;

    Projection projection;
    std::deque<Observation> evidence;

    void revisit(const Proposal& p,Index tick) {
        const Rhythm rhythm(1,p.spaced);
        const int length=rhythm.length,guard=rhythm.guard;
        const double approximate=p.end-(length-.5)*p.unit;
        if(approximate<audio.first||approximate+(length+guard)*p.unit>tick)return;
        for(const auto& m:recent)
            if(m.sample_end>approximate+p.unit&&m.sample_begin<p.end&&std::abs(m.carrier_hz-p.hz)<p.bin+5)return;
        double hz=p.hz,best=0;
        const auto frequency=[&](double f) {
            const Carrier carrier(f);
            double total=0;
            for(int j=-1;j<=1;++j) {
                const double at=approximate+(length*.5+4*j)*p.unit;
                total+=carrier.project(audio,Index(at-1.2*p.unit),Index(at+1.2*p.unit)).tone;
            }
            if(total>best){best=total;hz=f;}
        };
        for(int i=-5;i<=5;++i)frequency(p.hz+i*p.bin/8);
        for(double delta=p.bin/16;delta>p.bin/1024;delta/=2) {
            const auto mid=hz;
            frequency(mid-delta);frequency(mid+delta);
        }
        if(hz<149.5||hz>3750.5)return;
        const auto first=Index(std::max(double(audio.first),approximate-(guard+2)*p.unit));
        const auto end=std::min(tick,Index(approximate+(length+guard+2)*p.unit));
        projection.prepare(audio,first,end,hz);
        Observation obs{};
        double start=0,reference=0;
        best=0;
        for(int rate=-4;rate<=4;++rate)for(int shift=-5;shift<=5;++shift) {
            const double u=p.unit*(1+.008*rate);
            const double t=approximate+p.unit*.1*shift+(p.unit-u)*length/2;
            if(t-guard*u<first||t+(length+guard)*u>end)continue;
            double on=0,off=0,power=0;
            std::array<float,35> amplitude{};
            for(int i=-guard;i<length+guard;++i) {
                const auto a=std::sqrt(projection.power(t+(i+.5)*u,u));
                amplitude[i+guard]=float(a);power+=a*a;
                (rhythm.keyed(i)?on:off)+=a;
            }
            on/=15;off/=length+2*guard-15;
            if(on<=2*off)continue;
            const auto score=(on-off)/std::sqrt(power/15);
            if(score<=best)continue;
            best=score;start=t;obs.unit=u;reference=on;
            for(auto& a:amplitude)a=float(a/on);
            obs.amplitude=amplitude;
        }
        if(best<.49)return;
        obs.quality=float(best);
        obs.length=length;
        const double u=obs.unit;
        // A sustained dash concentrates energy over several dot intervals.
        // Short transients at both edges of a much stronger, distant
        // carrier can resemble dots in a sidelobe, but not long tones.
        double sustained=0;
        for(int j=-1;j<=1;++j)
            sustained+=projection.power(start+(length*.5+4*j)*u,2.5*u);
        if(sustained<1.55*reference*reference)return;
        const auto finish=Index(start+length*u);
        const auto marks=rhythm.pattern(start,u);
        if(marks.front().start<audio.first||marks.back().end>audio.end)return;
        const auto on=measure(audio,marks,u,hz);
        const auto off=measure(audio,marks,u,hz,Interval::gaps);
        const double keyed=on.tone/on.samples,quiet=off.tone/off.samples;
        if(keyed<=2.6*quiet)return;
        double intrusion=0;
        for(double dot=1;dot<=guard;dot+=.125)
            intrusion=std::max({intrusion,projection.power(start-dot*u,u),
                                projection.power(finish+dot*u,u)});
        obs.intrusion=float(intrusion/(reference*reference));
        // Estimate the in-bin noise fitted by nine two-parameter
        // projections from the same fit in eight inter-mark gaps.
        const auto signal=on.tone-off.tone*9/8;
        if(signal<=0)return;
        const auto db=std::lround(10*std::log10(signal/std::max(on.total-signal,signal*1e-10)));
        obs.match={Index(start),finish,std::clamp(hz,150.,3750.),int(std::clamp(db,-99L,99L))};

        Accumulation joint;
        joint.add(obs,rhythm);
        bool found=keyed>=4*quiet&&joint.matches(rhythm)&&isolated(audio,marks,u,hz,keyed);
        // Multiple banks can describe the same observation. Prefer a
        // complete match, otherwise keep the strongest partial fit.
        // Never let two estimates of one call vote.
        for(auto it=evidence.begin();it!=evidence.end();++it) {
            if(it->length!=length||std::abs(it->unit/u-1)>.08||
               std::abs(double(it->match.sample_end)-finish)>2*u||
               std::abs(it->match.carrier_hz-hz)>p.bin*.8)continue;
            if(it->reported||(!found&&it->quality>=obs.quality))return;
            evidence.erase(it);
            break;
        }
        // Work backwards through distinct calls. No common RF phase or
        // exact repetition period is assumed. Stop at the last claimed
        // call so this same evidence cannot keep triggering new alerts.
        auto previous=obs.match;
        for(const auto& past:evidence) {
            if(found||joint.count==6)break;
            if(past.length!=length||std::abs(past.unit/u-1)>.05||
               std::abs(past.match.carrier_hz-previous.carrier_hz)>std::max(3.,sample_rate*.18/u))continue;
            const auto gap=(double(previous.sample_begin)-past.match.sample_end)/u;
            if(gap<guard-.35||gap>13||past.match.sample_begin<audio.first)continue;
            if(past.reported)break;
            joint.add(past,rhythm);
            previous=past.match;
            found=joint.matches(rhythm);
        }
        if(found) {
            obs.reported=true;
            remember(obs.match);
        }
        evidence.push_front(obs);
        if(evidence.size()>512)evidence.pop_back();
    }
    void reset(bool forget=true) {
        cursor=start=audio.first;
        banks.clear();evidence.clear();
        live_since_history=false;
        if(forget)recent.clear();
    }
    void remember(const SosMatch& match) {
        recent.push_back(match);
        // Bounded even if the input contains a large number of short calls.
        if(recent.size()>8192)recent.pop_front();
        report(recent.back());
    }
    void inspect(const Pattern& marks,double unit,double center,double bin) {
        const Index begin=marks.front().start,end=marks.back().end;
        if(begin<audio.first)return;
        for(const auto& m:recent)
            if(m.sample_end>begin&&end>m.sample_begin&&std::abs(m.carrier_hz-center)<bin+5)return;

        // Search across the bin, then refine inside the best lobe. The
        // long dashes alone can span several FFT windows. A coarse bin
        // estimate would leave their phase rotation in the reported noise.
        double hz=center,best=-1;
        const auto test=[&](double frequency) {
            const auto energy=measure(audio,marks,unit,frequency);
            if(energy.tone>best) {hz=frequency;best=energy.tone;}
        };
        for(int i=-5;i<=5;++i)test(center+i*.125*bin);
        for(double delta=bin/16;delta>bin/65536;delta/=2) {
            const double mid=hz;
            test(mid-delta);test(mid+delta);
        }
        if(hz<149.5||hz>3750.5)return;
        const auto on=measure(audio,marks,unit,hz);
        const auto off=measure(audio,marks,unit,hz,Interval::gaps);
        if(on.tone/on.samples<=3*off.tone/off.samples||on.tone<=0)return;
        if(!isolated(audio,marks,unit,hz,on.tone/on.samples))return;
        // A short burst of noise can cross the FFT gate before or after
        // a real group. Check both boundary dots over the expected width.
        const Carrier carrier(hz);
        for(const auto& m:{marks.front(),marks.back()}) {
            const auto mid=(m.start+m.end)*.5;
            if(mid-.45*unit<audio.first||mid+.45*unit>audio.end)return;
            const auto edge=carrier.project(audio,Index(mid-.45*unit),Index(mid+.45*unit));
            if(edge.tone/edge.samples<.35*on.tone/on.samples)return;
        }
        // A wide FFT window can bridge the space between two dashes.
        // Before accepting an unusually long hold, scan its interior
        // at the refined carrier in overlapping sub-dot windows.
        for(int i:{3,4,5}) {
            const auto& dash=marks[i];
            if(dash.end-dash.start<=5*unit)continue;
            for(double t=dash.start+.6*unit;t<dash.end-.6*unit;t+=.1*unit) {
                const auto part=carrier.project(audio,Index(t-.2*unit),Index(t+.2*unit));
                if(part.tone/part.samples<.18*on.tone/on.samples)return;
            }
        }
        // A threshold crossing can move a hop into the attack or release.
        // Keep the wider fit for acquisition, but exclude the ramps from
        // the level reading. They can dominate the residual of a clean tone.
        const auto level=measure(audio,marks,unit,hz,Interval::interiors);
        const double residual=std::max(level.total-level.tone,level.tone*1e-10);
        const int db=level.tone>0?int(std::lround(10*std::log10(level.tone/residual))):-99;
        remember({begin,end,std::clamp(hz,150.,3750.),std::clamp(db,-99,99)});
    }
    bool step() {
        if((!enabled&&!live)||cursor==audio.end)return false;
        if(!enabled)live_since_history=true;
        // A historical rescan may report older observations after newer live
        // ones. Keep every still-retained match for cross-mode deduplication.
        std::erase_if(recent,[this](const auto& m){return m.sample_end<audio.first;});
        if(banks.empty())for(int size=256;size<=4096;size*=2)banks.emplace_back(size,start);
        const Index limit=std::min(cursor+sample_rate/4,audio.end);
        // Fixed time ordering across resolutions, regardless of PCM chunking.
        while(banks.front().next<=limit) {
            const auto tick=banks.front().next;
            for(auto& bank:banks) {
                if(bank.next>tick)break;
                bank.frame(audio,start,enabled,[this](const auto&... args){inspect(args...);},
                           [this,tick](const Proposal& proposal){revisit(proposal,tick);});
            }
        }
        cursor=limit;
        return cursor<audio.end;
    }
};

SosSearch::SosSearch(std::function<void(const SosMatch&)> report):impl_(std::make_unique<Impl>(std::move(report))){}
SosSearch::~SosSearch()=default;
void SosSearch::live(bool enabled) {impl_->live=enabled;}
void SosSearch::enable(bool enabled) {
    // Live scanning may already have passed weak calls. Rebuild the shared
    // banks at the retained origin when the deeper search is requested.
    if(enabled&&!impl_->enabled&&impl_->live_since_history)impl_->reset(false);
    impl_->enabled=enabled;
}
void SosSearch::push(std::span<const float> pcm) {
    impl_->audio.append(pcm);
    // A moving ring may overtake a historical pass. Reacquire on retained
    // audio without re-announcing calls already reported by live scanning.
    if(impl_->cursor<impl_->audio.first)impl_->reset(false);
}
bool SosSearch::step() {return impl_->step();}
void SosSearch::clear() {
    impl_->audio.first=impl_->audio.end;
    impl_->reset();
}
}
