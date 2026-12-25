#include "datapump/legacy/ft4_recovery.hpp"
#include "datapump/legacy/ftx.hpp"

#include <fft/kiss_fftr.h>
#include <ft8/decode.h>
#include <ft8/encode.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <deque>
#include <numbers>
#include <optional>
#include <utility>

namespace datapump::legacy {
namespace {
constexpr unsigned max_peaks=6,max_seeds=160,max_frames=24,max_history=128;

struct Seed {
    int row,group;
    float center,slope,score;
};
struct Symbol {
    std::array<float,8> level{};
    int tone() const {return int(std::max_element(level.begin(),level.end())-level.begin());}
    bool present() const {return level[tone()]>0;}
};
struct Fragment {
    Ft4Evidence evidence;
    unsigned target=0;
    std::array<Symbol,FT4_NN> symbols{};
    float score=0;
};

// Both modes use four samples per tone spacing in the FFT and four
// overlapping windows per symbol. The Costas lengths, ramps and repeated
// sync ambiguity are different, so instantiate each geometry explicitly.
template<bool eight> struct Detector {
    static constexpr int period=eight?1280:384,oversample=4,hop=period/oversample,nfft=period*oversample;
    static constexpr double seconds=double(period)/sample_rate,bin_hz=double(sample_rate)/nfft;
    static constexpr int bins=nfft/2+1,first_bin=eight?32:10,last_bin=eight?2494:748;
    static constexpr int alphabet=eight?8:4,groups=eight?FT8_NUM_SYNC:FT4_NUM_SYNC;
    static constexpr int length=eight?FT8_LENGTH_SYNC:FT4_LENGTH_SYNC;
    static constexpr int spacing=eight?FT8_SYNC_OFFSET:FT4_SYNC_OFFSET;
    static constexpr int symbols=eight?FT8_NN:FT4_NN,ramp=eight?0:1;
    static constexpr float limit=float((eight?48.:300.)*seconds/bin_hz);
    static const std::uint8_t* pattern(int group) {
        return eight?kFT8_Costas_pattern:kFT4_Costas_pattern[group];
    }
    struct Row {
        std::array<float,bins> power{};
        float floor=0;
        std::array<float,max_peaks> peaks{};
        unsigned count=0;
        float peak(int i) const {
            const float left=power[i-1],right=power[i+1],center=power[i];
            return i+.5f*(right-left)/std::max(1e-20f,2*center-left-right);
        }
        float at(float x) const {
            const int i=int(x);
            return power[i]+(x-i)*(power[i+1]-power[i]);
        }
        void prepare() {
            const auto highest=*std::max_element(power.begin()+first_bin,power.begin()+last_bin);
            if(highest<1e-15f)return;
            // A USB filter leaves many bins nearly empty. Using only the
            // median then invents DATA during relay outages. For exponential
            // noise power in a fraction p > 1/2 of the bins, Q75 - Q50 is
            // mean * log(2) regardless of p, the same as a full-band median.
            auto tmp=power;
            auto mid=tmp.begin()+(first_bin+last_bin)/2;
            std::nth_element(tmp.begin()+first_bin,mid,tmp.begin()+last_bin);
            auto upper=mid+(last_bin-first_bin)/4;
            std::nth_element(mid+1,upper,tmp.begin()+last_bin);
            floor=std::max(std::max(*mid,*upper-*mid)*10.f,highest*.012f);
            std::array<int,max_peaks> indices{};
            for(int k=first_bin;k<last_bin;++k) {
                if(power[k]<floor||power[k-1]>=power[k]||power[k+1]>power[k])continue;
                unsigned j=0;
                while(j<count&&power[indices[j]]>=power[k])++j;
                if(j==max_peaks)continue;
                if(count<max_peaks)++count;
                for(unsigned f=count-1;f>j;--f)indices[f]=indices[f-1];
                indices[j]=k;
            }
            for(unsigned i=0;i<count;++i)peaks[i]=peak(indices[i]);
        }
    };
    using Spectrum=std::vector<Row>;
    static Spectrum transform(std::span<const float> pcm) {
        Spectrum spectrum(1+(pcm.size()-period)/hop);
        auto fft=kiss_fftr_alloc(nfft,0,nullptr,nullptr);
        if(!fft)throw std::bad_alloc();
        std::array<float,period> window;
        for(int i=0;i<period;++i) {
            const auto edge=std::min(i,period-1-i);
            window[i]=edge<period/12?float(.5-.5*std::cos(std::numbers::pi*edge/(period/12))):1.f;
        }
        std::array<float,nfft> input{};
        std::array<kiss_fft_cpx,bins> output;
        for(std::size_t i=0;i<spectrum.size();++i) {
            for(int j=0;j<period;++j)input[j]=pcm[i*hop+j]*window[j];
            kiss_fftr(fft,input.data(),output.data());
            for(int j=first_bin-1;j<=last_bin;++j)
                spectrum[i].power[j]=output[j].r*output[j].r+output[j].i*output[j].i;
            spectrum[i].prepare();
        }
        kiss_fftr_free(fft);
        return spectrum;
    }

    // FT8 repeats one permutation. Keep each possible position of a visible
    // block until corroborated by other symbols or a later transmission.
    static std::vector<Seed> locate(const Spectrum& spectrum) {
        std::vector<Seed> seeds;
        auto weaker=[](const Seed& a,const Seed& b){return a.score>b.score;};
        for(int t=0;t+(length-1)*oversample<int(spectrum.size());++t) {
            const auto& first=spectrum[t];
            const auto& last=spectrum[t+(length-1)*oversample];
            for(int g=0;g<groups;++g) {
                const auto* sync=pattern(g);
                for(unsigned i=0;i<first.count;++i)for(unsigned j=0;j<last.count;++j) {
                    const float a=first.peaks[i]-sync[0]*oversample;
                    const float b=last.peaks[j]-sync[length-1]*oversample;
                    const float slope=(b-a)/(length-1);
                    if(std::abs(slope)>limit+.4f)continue;
                    float score=0;
                    for(int k=0;k<length;++k) {
                        const auto& row=spectrum[t+k*oversample];
                        const float f=a+k*slope+sync[k]*oversample;
                        float error=1.3f;
                        for(unsigned p=0;p<row.count;++p)error=std::min(error,std::abs(f-row.peaks[p]));
                        if(error>=1.3f||f<first_bin||f>=last_bin) {score=0;break;}
                        score+=(1.f-error*.6f)*std::min(1.f,row.at(f)/(3*row.floor));
                    }
                    if(score<(eight?4.6f:2.55f))continue;
                    if(seeds.size()==max_seeds) {
                        if(score<=seeds.front().score)continue;
                        std::pop_heap(seeds.begin(),seeds.end(),weaker);
                        seeds.pop_back();
                    }
                    seeds.push_back({t,g,.5f*(a+b),slope,score});
                    std::push_heap(seeds.begin(),seeds.end(),weaker);
                }
            }
        }
        return seeds;
    }

    static float score_track(const Spectrum& bins_by_time,const Seed& seed,float center,float slope,Fragment* out) {
        const int anchor=ramp+spacing*seed.group;
        int correct=0,wrong=0,data=0;
        std::array<int,alphabet> counts{};
        float score=0;
        for(int i=ramp;i<symbols-ramp;++i) {
            const int t=seed.row+(i-anchor)*oversample;
            if(t<0||t>=int(bins_by_time.size()))continue;
            const auto& row=bins_by_time[t];
            const float f=center+(i-anchor-.5f*(length-1))*slope;
            if(!row.count||f<first_bin||f+(alphabet-1)*oversample>=last_bin)continue;
            float best=0,second=0;
            int tone=0;
            Symbol symbol;
            for(int k=0;k<alphabet;++k) {
                const auto p=row.at(f+k*oversample);
                symbol.level[k]=p;
                if(p>best){second=best;best=p;tone=k;}
                else second=std::max(second,p);
            }
            if(best<row.floor||best<2.f*second)continue;
            const float bin=f+tone*oversample;
            // Interpolation near a half-bin boundary can change which side
            // wins. Compare with the actual local maximum before erasing.
            const int j=int(bin+.5f);
            const int peak=int(std::max_element(row.power.begin()+j-1,row.power.begin()+j+2)-row.power.begin());
            if(peak<first_bin||peak>=last_bin||row.power[peak]<row.power[peak-1]||
               row.power[peak]<row.power[peak+1])continue;
            const auto error=std::abs(bin-row.peak(peak));
            if(error>1.25f)continue;
            const float quality=(1-.65f*error)*(best-second)/(best+.1f*row.floor);
            const auto group=(i-ramp)/spacing,k=(i-ramp)%spacing;
            if(k<length) {
                if(tone==pattern(group)[k]){++correct;score+=3*quality;}
                else {++wrong;score-=3;}
            } else {
                ++data;++counts[tone];score+=quality;
                if(out) {
                    for(auto& p:symbol.level)p=std::sqrt(p/best)*quality;
                    out->symbols[i]=symbol;
                }
            }
        }
        if(data<(eight?10:14)||correct<(eight?6:4)||wrong*4>correct||
           std::count_if(counts.begin(),counts.end(),[](int n){return n>=(eight?1:2);})<(eight?4:3))return 0;
        if(out)out->evidence.symbols=unsigned(data);
        return score;
    }

    // One strong signal creates shifted sync alignments and slope aliases.
    // Require each retained candidate to explain different measured tone energy.
    static bool explained(const Fragment& candidate,const Fragment& better) {
        const auto& a=candidate.evidence;
        const auto& b=better.evidence;
        unsigned common=0;
        for(int i=ramp;i<symbols-ramp;++i) {
            const auto& left=candidate.symbols[i];
            if(!left.present())continue;
            const double t=(i+.5)*seconds;
            const double u=t+(a.utc-b.utc);
            const int j=int(std::floor(u/seconds));
            const auto fa=a.rf_hz+a.drift_hz_s*t+left.tone()/seconds;
            // Two time grids may straddle a transition. Account for signals
            // explained by an overlapping symbol, including a sync tone.
            for(int k=std::max(j-1,ramp);k<=std::min(j+1,symbols-1-ramp);++k) {
                if(std::abs(u-(k+.5)*seconds)>seconds)continue;
                const int pos=(k-ramp)%spacing;
                if(pos>=length&&!better.symbols[k].present())continue;
                const int tone=pos<length?pattern((k-ramp)/spacing)[pos]:better.symbols[k].tone();
                const auto fb=b.rf_hz+b.drift_hz_s*u+tone/seconds;
                if(std::abs(fa-fb)<(eight?3.6:12.)) {++common;break;}
            }
        }
        return 5*common>=3*a.symbols;
    }

    static std::vector<Fragment> fragments(const Spectrum& spectrum,double utc,double dial,unsigned target) {
        std::vector<Fragment> found;
        for(const auto& seed:locate(spectrum)) {
            // Peak errors within one sync block give a poor long-baseline
            // slope. Refine across all visible symbols, without treating
            // missing energy as one of the four tones.
            float best=0,center=seed.center,slope=seed.slope;
            auto search=[&](float start_f,float start_d,int radius,float step,float offset) {
                for(int k=-radius;k<=radius;++k)for(int l=-1;l<=1;++l) {
                    const auto f=start_f+l*offset,d=start_d+k*step;
                    if(std::abs(d)>limit)continue;
                    const auto score=score_track(spectrum,seed,f,d,nullptr);
                    if(score>best){best=score;center=f;slope=d;}
                }
            };
            search(center,slope,24,.016f,.3f);
            search(center,slope,5,.002f,.1f);
            if(!best)continue;
            Fragment r;
            r.target=target;r.score=best;
            auto& e=r.evidence;
            const int first=ramp+seed.group*spacing;
            e.ft8=eight;
            e.utc=utc+(seed.row*hop-first*period)/double(sample_rate);
            e.drift_hz_s=slope*bin_hz/seconds;
            e.rf_hz=dial+bin_hz*(center-slope*(first+.5f*length));
            e.observations=1;
            score_track(spectrum,seed,center,slope,&r);
            found.push_back(std::move(r));
        }
        std::sort(found.begin(),found.end(),[](auto& a,auto& b){return a.score>b.score;});
        std::vector<Fragment> unique;
        for(const auto& candidate:found) {
            const auto& a=candidate.evidence;
            if(std::any_of(unique.begin(),unique.end(),[&](const auto& item) {
                const auto& b=item.evidence;
                // With only one visible FT8 sync group, placing it at the
                // beginning or middle can explain the same audio. Do not lose
                // an alignment solely to that repeated pattern.
                if(eight&&std::abs(a.utc-b.utc)>2.)return false;
                return (std::abs(a.utc-b.utc)<.06&&std::abs(a.rf_hz-b.rf_hz)<(eight?7.5:25.)&&
                        std::abs(a.drift_hz_s-b.drift_hz_s)<10)||explained(candidate,item);
            }))continue;
            unique.push_back(candidate);
            if(unique.size()==max_frames)break;
        }
        std::sort(unique.begin(),unique.end(),[](const auto& a,const auto& b){return a.evidence.utc<b.evidence.utc;});
        return unique;
    }

};

// Compare DATA only. Synchronization sequences are common to all callers.
// A frequency hop between visits is allowed only with stronger agreement.
// This compares hypotheses about the same codeword, not station identity.
unsigned overlap(const Fragment& a,const Fragment& b) {
    const auto& x=a.evidence;
    const auto& y=b.evidence;
    const auto dt=y.utc-x.utc;
    if(a.target!=b.target||x.ft8!=y.ft8||dt<x.slot_seconds()-.25||
       dt>Ft4Evidence::maximum_span||x.observations>=12||
       std::abs(std::remainder(dt,x.slot_seconds()))>.25)return 0;
    unsigned shared=0,distinctive=0,wrong=0;
    for(int i=0;i<FT4_NN;++i) {
        if(!a.symbols[i].present()||!b.symbols[i].present())continue;
        // Standard messages share up to 29 initial bits for a first
        // address such as CQ. Those bits can contradict a match but
        // cannot supply its minimum overlap on their own.
        ++shared;
        if(i>=(x.ft8?7+10:1+4+15))++distinctive;
        wrong+=a.symbols[i].tone()!=b.symbols[i].tone();
    }
    if(distinctive<(x.ft8?7u:10u)||wrong*12>shared)return 0;
    const auto residual=std::abs(y.rf_hz-x.rf_hz-.5*dt*(x.drift_hz_s+y.drift_hz_s));
    // Continuous motion and between-slot ground retuning are both plausible.
    if((residual>100+12*dt&&std::abs(y.rf_hz-x.rf_hz)>100)||
       std::abs(x.drift_hz_s-y.drift_hz_s)>10+2*dt) {
        if(distinctive<(x.ft8?11u:16u)||wrong||std::abs(y.rf_hz-x.rf_hz)>250000)return 0;
    }
    return shared-8*wrong;
}
// A payload can repeat from another site, or after retuning. For the
// physical track require each step to fit a short local chirp, including
// both measured end slopes. These are acquisition tolerances and give
// no evidence of a transmitter's identity or coordinates.
double path_cost(const Ft4Evidence& x,const Ft4Evidence& y) {
    const double dt=y.utc-x.utc;
    const double residual=y.rf_hz-x.rf_hz-.5*dt*(x.drift_hz_s+y.drift_hz_s);
    const double slope=std::abs(y.drift_hz_s-x.drift_hz_s)/(5.+1.2*dt);
    const double frequency=std::abs(residual)/std::min(150.,10.+2.*dt+.04*dt*dt);
    if(!x.path_consistent||!y.path_consistent||
       std::abs(std::remainder(dt,x.slot_seconds()))>.15||slope>1.||frequency>1.)return 3.;
    // Interrupted relays can leave only one complementary pair in
    // 90–180 seconds. Require in-burst motion at both ends supporting
    // the same secant. Prefer a closer, well-fitting parent if available.
    if(dt>60.) {
        const double secant=(y.rf_hz-x.rf_hz)/dt;
        for(double rate:{x.drift_hz_s,y.drift_hz_s})
            if(std::abs(rate)<.8||rate*secant<=0.||
               std::abs(rate-secant)>1.5+.5*std::abs(secant))return 3.;
        if(std::abs(secant)<.8||std::abs(residual)>std::min(150.,dt))return 3.;
        return .5+frequency+slope;
    }
    return frequency+slope;
}
Fragment combine(const Fragment& a,const Fragment& b) {
    auto c=b;
    c.evidence.first_utc=a.evidence.observations==1?a.evidence.utc:a.evidence.first_utc;
    c.evidence.first_rf_hz=a.evidence.observations==1?a.evidence.rf_hz:a.evidence.first_rf_hz;
    c.evidence.first_drift_hz_s=a.evidence.observations==1?a.evidence.drift_hz_s:a.evidence.first_drift_hz_s;
    c.evidence.path_consistent=path_cost(a.evidence,b.evidence)<3.;
    c.evidence.observations+=a.evidence.observations;
    for(int i=0;i<FT4_NN;++i) {
        if(!a.symbols[i].present())continue;
        if(!c.symbols[i].present())++c.evidence.symbols;
        for(int k=0;k<(c.evidence.ft8?8:4);++k)c.symbols[i].level[k]+=a.symbols[i].level[k];
    }
    return c;
}

std::string verify(const Fragment& r,const Fragment* incoming=nullptr) {
    if(r.evidence.symbols<r.evidence.checked_symbols())return {};
    const int n=r.evidence.ft8?FT8_NN:FT4_NN,tones=r.evidence.ft8?8:4;
    std::array<std::uint8_t,8*FT8_NN> levels{};
    // A missing row supplies equal log likelihoods, hence zero coded-bit
    // evidence. The common scale retains gains from repeated observations.
    float peak=0;
    for(const auto& s:r.symbols)for(auto p:s.level)peak=std::max(peak,p);
    if(!(peak>0))return {};
    for(int i=0;i<n;++i)for(int k=0;k<tones;++k)
        levels[i*tones+k]=std::uint8_t(std::lround(r.symbols[i].level[k]*255.f/peak));
    const ftx_waterfall_t wf{n,n,tones,1,1,levels.data(),tones,r.evidence.ft8?FTX_PROTOCOL_FT8:FTX_PROTOCOL_FT4};
    const ftx_candidate_t candidate{};
    ftx_message_t message{};
    ftx_decode_status_t status{};
    if(!ftx_decode_candidate(&wf,&candidate,35,&message,&status))return {};
    std::array<std::uint8_t,FT4_NN> encoded{};
    if(r.evidence.ft8)ft8_encode(message.payload,encoded.data());
    else ft4_encode(message.payload,encoded.data());
    auto consistent=[&](const Fragment& observed) {
        unsigned wrong=0;
        for(int i=0;i<FT4_NN;++i)
            if(observed.symbols[i].present()&&observed.symbols[i].tone()!=encoded[i])++wrong;
        return wrong*12<=observed.evidence.symbols;
    };
    // Repeated previous copies must not swamp a new incompatible burst.
    if(!consistent(r)||(incoming&&!consistent(*incoming)))return {};
    std::array<char,64> text{};
    ftx_message_offsets_t offsets{};
    if(ftx_message_decode(&message,nullptr,text.data(),&offsets)!=FTX_MESSAGE_RC_OK||
       !std::memchr(text.data(),0,FTX_MAX_MESSAGE_LENGTH))return {};
    return text.data();
}
}

void merge_ftx_frame(std::vector<Ft4Evidence>& hits,Ft4Evidence frame) {
    if(frame.message.empty()||frame.observations!=1||frame.symbols!=frame.data_symbols())return;
    const double duration=frame.ft8?Detector<true>::seconds*FT8_NN:Detector<false>::seconds*FT4_NN;
    const double width=frame.ft8?2.:6.;
    Ft4Evidence* duplicate=nullptr;
    unsigned matches=0;
    for(auto& h:hits) {
        if(h.ft8!=frame.ft8||h.message!=frame.message)continue;
        const double dt=frame.utc-h.utc;
        if(std::abs(dt)>(frame.ft8?.10:.05))continue;
        // Require the same trajectory across the frame. Distinct slopes
        // can cross at the midpoint even when both payloads are identical.
        const double start=h.rf_hz+h.drift_hz_s*dt-frame.rf_hz;
        const double end=start+(h.drift_hz_s-frame.drift_hz_s)*duration;
        if(!(std::abs(start)<=width&&std::abs(end)<=width))continue;
        if(h.observations==1&&h.symbols==frame.symbols&&dt==0.&&start==0.&&end==0.)return;
        duplicate=&h;
        ++matches;
    }
    // Never mark a joined burst independently decoded while retaining
    // its old geometry. When ambiguous, retain the actual new observation.
    if(matches==1)*duplicate=std::move(frame);
    else if(hits.size()<64)hits.push_back(std::move(frame));
}

struct Ft4Recovery::Impl {
    std::array<std::deque<Fragment>,2> histories;
    void remember(const Fragment& frame) {
        auto& history=histories[frame.evidence.ft8];
        if(history.size()==max_history)history.pop_front();
        history.push_back(frame);
    }
    void observe(Fragment& frame) {
        auto& history=histories[frame.evidence.ft8];
        std::erase_if(history,[&](const auto& prev) {
            const auto& e=prev.evidence;
            return frame.evidence.utc-(e.observations==1?e.utc:e.first_utc)>Ft4Evidence::maximum_span;
        });
        // An independently decoded repeat is a fresh observation. Joining
        // it first would hide that fact from the tracker's holdout check.
        frame.evidence.message=verify(frame);
        if(!frame.evidence.message.empty()) {
            remember(frame);
            return;
        }
        // A stronger duplicate word from a different RF path must not
        // monopolize the only join attempt. Rank continuous alternatives
        // before payload-only combinations and try several independent
        // parents when a promising overlap fails the codeword check.
        struct Match {const Fragment* item; unsigned rank; double cost;};
        std::array<Match,max_history> options;
        unsigned count=0;
        for(const auto& old:history) {
            auto score=overlap(old,frame);
            if(!score)continue;
            if(!old.evidence.message.empty())score+=FT4_ND;
            options[count++]={&old,score,path_cost(old.evidence,frame.evidence)};
        }
        const unsigned tries=std::min(count,8u);
        std::partial_sort(options.begin(),options.begin()+tries,options.begin()+count,[](auto a,auto b) {
            if(a.cost!=b.cost)return a.cost<b.cost;
            if(a.rank!=b.rank)return a.rank>b.rank;
            return a.item->evidence.symbols>b.item->evidence.symbols;
        });
        std::optional<Fragment> partial,checked;
        double winning_cost=0.;
        bool ambiguous_word=false;
        for(unsigned i=0;i<tries;++i) {
            if(checked&&options[i].cost>winning_cost+.15)break;
            const auto& old=*options[i].item;
            auto joined=combine(old,frame);
            joined.evidence.message=verify(joined,&frame);
            if(!old.evidence.message.empty()&&old.evidence.message!=joined.evidence.message)continue;
            if(!joined.evidence.message.empty()) {
                if(!checked) {
                    checked=std::move(joined);
                    winning_cost=options[i].cost;
                } else {
                    // Two plausible parents can supply the missing bits of
                    // different grids. Neither completed word is reliable.
                    auto& a=checked->evidence;
                    const auto& b=joined.evidence;
                    if(a.message!=b.message)ambiguous_word=true;
                    if(std::abs(a.first_utc-b.first_utc)<.25&&
                       (std::abs(a.first_rf_hz-b.first_rf_hz)>(a.ft8?5.:14.)||
                        std::abs(a.first_drift_hz_s-b.first_drift_hz_s)>4.))
                        a.path_consistent=false;
                }
                continue;
            }
            if(!partial)partial=std::move(joined);
        }
        // Keep the raw burst regardless of the winning hypothesis. A
        // later observation may show that this join came from two sites.
        remember(frame);
        if(!ambiguous_word&&(checked||partial)) {
            frame=std::move(checked?*checked:*partial);
            remember(frame);
        }
    }
};

Ft4Recovery::Ft4Recovery():impl_(std::make_unique<Impl>()) {}
Ft4Recovery::~Ft4Recovery()=default;
Ft4Recovery::Ft4Recovery(Ft4Recovery&&) noexcept=default;
Ft4Recovery& Ft4Recovery::operator=(Ft4Recovery&&) noexcept=default;
void Ft4Recovery::reset(){for(auto& history:impl_->histories)history.clear();}

std::vector<Ft4Evidence> Ft4Recovery::analyze(std::span<const float> pcm,double start,
                                             double dial,unsigned target,bool include_ft8) {
    std::vector<Ft4Evidence> result;
    if(!std::isfinite(start)||!std::isfinite(dial)||dial<=0||
       pcm.size()<18*Detector<false>::period||pcm.size()>16*sample_rate||
       std::any_of(pcm.begin(),pcm.end(),[](float x){return !std::isfinite(x)||std::abs(x)>16;}))return result;
    auto collect=[&]<bool eight>() {
        using D=Detector<eight>;
        if(pcm.size()<18*D::period)return;
        auto frames=D::fragments(D::transform(pcm),start,dial,target);
        for(auto& frame:frames) {
            impl_->observe(frame);
            result.push_back(std::move(frame.evidence));
        }
    };
    collect.template operator()<false>();
    if(include_ft8)collect.template operator()<true>();
    // Retain the ordinary complete-frame weak-signal path as well. Missing
    // ramp/tail samples in a single visit are never carried over a retune.
    if(pcm.size()>=Detector<false>::period*FT4_NN) {
        FtxBrowser full(false,[&](Config config,std::string_view text,std::int64_t origin,bool,
                                  std::optional<FtxCalibration> fit) {
            const bool eight=config.mode==Mode::ft8;
            if((config.mode!=Mode::ft4&&!(include_ft8&&eight))||text.empty()||
               text=="[unsupported format]"||result.size()>=(include_ft8?64:2*max_frames))return;
            const double duration=eight?Detector<true>::seconds*FT8_NN:Detector<false>::seconds*FT4_NN;
            const double drift=fit?fit->drift_hz_s:0;
            Ft4Evidence e{start+double(origin)/sample_rate,
                dial+(fit?fit->carrier_hz:config.carrier_hz)-drift*duration*.5,
                drift,eight?58u:87u,1,std::string(text)};
            e.ft8=eight;
            merge_ftx_frame(result,std::move(e));
        },true,false);
        full.calibration_enabled(true);
        full.push(pcm);
        std::array<float,2*sample_rate> tail{};
        full.push(tail);
    }
    return result;
}
}
