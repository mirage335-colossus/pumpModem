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
#include <utility>

namespace datapump::legacy {
namespace {
constexpr int period=384,oversample=4,hop=period/oversample,nfft=period*oversample;
constexpr double seconds=double(period)/sample_rate,bin_hz=double(sample_rate)/nfft;
constexpr int bins=nfft/2+1,first_bin=10,last_bin=748;
constexpr unsigned max_peaks=6,max_seeds=160,max_frames=24,max_history=128;
constexpr double max_drift=300;
constexpr float limit=float(max_drift*seconds/bin_hz);

// A row starts every 12 ms. A full symbol and a short taper preserve both
// discrimination between adjacent tones and timing information at transitions.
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
Spectrum transform(std::span<const float> pcm) {
    Spectrum spectrum(1+(pcm.size()-period)/hop);
    auto fft=kiss_fftr_alloc(nfft,0,nullptr,nullptr);
    if(!fft)throw std::bad_alloc();
    std::array<float,period> window;
    for(int i=0;i<period;++i) {
        const auto edge=std::min(i,period-1-i);
        window[i]=edge<32?float(.5-.5*std::cos(std::numbers::pi*edge/32)):1.f;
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

struct Seed {
    int row,group;
    float center,slope,score;
};
struct Symbol {
    std::array<float,4> level{};
    int tone() const {return int(std::max_element(level.begin(),level.end())-level.begin());}
    bool present() const {return level[tone()]>0;}
};
struct Fragment {
    Ft4Evidence evidence;
    unsigned target=0;
    std::array<Symbol,FT4_NN> symbols{};
    float score=0;
};

// The four different permutations locate a visible sync block within a
// possibly truncated frame. Unlike a slot clock, this also works at a
// receiver whose time has an unknown fractional offset.
std::vector<Seed> locate(const Spectrum& spectrum) {
    std::vector<Seed> seeds;
    auto weaker=[](const Seed& a,const Seed& b){return a.score>b.score;};
    for(int t=0;t+3*oversample<int(spectrum.size());++t) {
        const auto& first=spectrum[t];
        const auto& last=spectrum[t+3*oversample];
        for(int g=0;g<FT4_NUM_SYNC;++g) {
            const auto* pattern=kFT4_Costas_pattern[g];
            for(unsigned i=0;i<first.count;++i)for(unsigned j=0;j<last.count;++j) {
                const float a=first.peaks[i]-pattern[0]*oversample;
                const float b=last.peaks[j]-pattern[3]*oversample;
                const float slope=(b-a)/3;
                if(std::abs(slope)>limit+.4f)continue;
                float score=0;
                for(int k=0;k<4;++k) {
                    const auto& row=spectrum[t+k*oversample];
                    const float f=a+k*slope+pattern[k]*oversample;
                    float error=1.3f;
                    for(unsigned p=0;p<row.count;++p)error=std::min(error,std::abs(f-row.peaks[p]));
                    if(error>=1.3f||f<first_bin||f>=last_bin) {score=0;break;}
                    score+=(1.f-error*.6f)*std::min(1.f,row.at(f)/(3*row.floor));
                }
                if(score<2.55f)continue;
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

float score_track(const Spectrum& bins_by_time,const Seed& seed,float center,float slope,Fragment* out) {
    const int anchor=1+FT4_SYNC_OFFSET*seed.group;
    int correct=0,wrong=0,data=0;
    std::array<int,4> counts{};
    float score=0;
    for(int i=1;i<FT4_NN-1;++i) {
        const int t=seed.row+(i-anchor)*oversample;
        if(t<0||t>=int(bins_by_time.size()))continue;
        const auto& row=bins_by_time[t];
        const float f=center+(i-anchor-1.5f)*slope;
        if(!row.count||f<first_bin||f+3*oversample>=last_bin)continue;
        float best=0,second=0;
        int tone=0;
        Symbol symbol;
        for(int k=0;k<4;++k) {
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
        const auto group=(i-1)/FT4_SYNC_OFFSET,k=(i-1)%FT4_SYNC_OFFSET;
        if(k<4) {
            if(tone==kFT4_Costas_pattern[group][k]){++correct;score+=3*quality;}
            else {++wrong;score-=3;}
        } else {
            ++data;++counts[tone];score+=quality;
            if(out) {
                for(auto& p:symbol.level)p=std::sqrt(p/best)*quality;
                out->symbols[i]=symbol;
            }
        }
    }
    if(data<14||correct<4||wrong*4>correct||
       std::count_if(counts.begin(),counts.end(),[](int n){return n>=2;})<3)return 0;
    if(out)out->evidence.symbols=unsigned(data);
    return score;
}

// One strong signal creates shifted sync alignments and slope aliases.
// Require each retained candidate to explain different measured tone energy.
bool explained(const Fragment& candidate,const Fragment& better) {
    const auto& a=candidate.evidence;
    const auto& b=better.evidence;
    unsigned common=0;
    for(int i=1;i<FT4_NN-1;++i) {
        const auto& left=candidate.symbols[i];
        if(!left.present())continue;
        const double t=(i+.5)*seconds;
        const double u=t+(a.utc-b.utc);
        const int j=int(std::floor(u/seconds));
        const auto fa=a.rf_hz+a.drift_hz_s*t+left.tone()/seconds;
        // Two time grids may straddle a transition. Account for signals
        // explained by an overlapping symbol, including a sync tone.
        for(int k=std::max(j-1,1);k<=std::min(j+1,FT4_NN-2);++k) {
            if(std::abs(u-(k+.5)*seconds)>seconds)continue;
            const int pos=(k-1)%FT4_SYNC_OFFSET;
            if(pos>=4&&!better.symbols[k].present())continue;
            const int tone=pos<4?kFT4_Costas_pattern[(k-1)/FT4_SYNC_OFFSET][pos]:better.symbols[k].tone();
            const auto fb=b.rf_hz+b.drift_hz_s*u+tone/seconds;
            if(std::abs(fa-fb)<12) {++common;break;}
        }
    }
    return 5*common>=3*a.symbols;
}

std::vector<Fragment> fragments(const Spectrum& spectrum,double utc,double dial,unsigned target) {
    std::vector<Fragment> found;
    for(const auto& seed:locate(spectrum)) {
        // Peak errors within a 192 ms anchor give a poor long-baseline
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
        const int first=1+seed.group*FT4_SYNC_OFFSET;
        e.utc=utc+(seed.row*hop-first*period)/double(sample_rate);
        e.drift_hz_s=slope*bin_hz/seconds;
        e.rf_hz=dial+bin_hz*(center-slope*(first+2));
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
            return (std::abs(a.utc-b.utc)<.06&&std::abs(a.rf_hz-b.rf_hz)<25&&
                    std::abs(a.drift_hz_s-b.drift_hz_s)<10)||explained(candidate,item);
        }))continue;
        unique.push_back(candidate);
        if(unique.size()==max_frames)break;
    }
    std::sort(unique.begin(),unique.end(),[](const auto& a,const auto& b){return a.evidence.utc<b.evidence.utc;});
    return unique;
}

// Compare DATA only. Synchronization sequences are common to all callers.
// A frequency hop between visits is allowed only with stronger agreement.
// This compares hypotheses about the same codeword, not station identity.
unsigned overlap(const Fragment& a,const Fragment& b) {
    const auto& x=a.evidence;
    const auto& y=b.evidence;
    const auto dt=y.utc-x.utc;
    if(a.target!=b.target||dt<7.2||dt>Ft4Evidence::maximum_span||x.observations>=12||
       std::abs(std::remainder(dt,7.5))>.25)return 0;
    unsigned shared=0,distinctive=0,wrong=0;
    for(int i=0;i<FT4_NN;++i) {
        if(!a.symbols[i].present()||!b.symbols[i].present())continue;
        // Standard messages share up to 29 initial bits for a first
        // address such as CQ. Those bits can contradict a match but
        // cannot supply its minimum overlap on their own.
        ++shared;
        if(i>=1+4+15)++distinctive;
        wrong+=a.symbols[i].tone()!=b.symbols[i].tone();
    }
    if(distinctive<10||wrong*12>shared)return 0;
    const auto residual=std::abs(y.rf_hz-x.rf_hz-.5*dt*(x.drift_hz_s+y.drift_hz_s));
    // Continuous motion and between-slot ground retuning are both plausible.
    if((residual>100+12*dt&&std::abs(y.rf_hz-x.rf_hz)>100)||
       std::abs(x.drift_hz_s-y.drift_hz_s)>10+2*dt) {
        if(distinctive<16||wrong||std::abs(y.rf_hz-x.rf_hz)>250000)return 0;
    }
    return shared-8*wrong;
}
Fragment combine(const Fragment& a,const Fragment& b) {
    auto c=b;
    c.evidence.first_utc=a.evidence.observations==1?a.evidence.utc:a.evidence.first_utc;
    c.evidence.first_rf_hz=a.evidence.observations==1?a.evidence.rf_hz:a.evidence.first_rf_hz;
    c.evidence.observations+=a.evidence.observations;
    for(int i=0;i<FT4_NN;++i) {
        if(!a.symbols[i].present())continue;
        if(!c.symbols[i].present())++c.evidence.symbols;
        for(int k=0;k<4;++k)c.symbols[i].level[k]+=a.symbols[i].level[k];
    }
    return c;
}

std::string verify(const Fragment& r,const Fragment* incoming=nullptr) {
    if(r.evidence.symbols<46)return {};
    std::array<std::uint8_t,4*FT4_NN> levels{};
    // A missing row supplies equal log likelihoods, hence zero coded-bit
    // evidence. The common scale retains gains from repeated observations.
    float peak=0;
    for(const auto& s:r.symbols)for(auto p:s.level)peak=std::max(peak,p);
    if(!(peak>0))return {};
    for(int i=0;i<FT4_NN;++i)for(int k=0;k<4;++k)
        levels[i*4+k]=std::uint8_t(std::lround(r.symbols[i].level[k]*255.f/peak));
    const ftx_waterfall_t wf{FT4_NN,FT4_NN,4,1,1,levels.data(),4,FTX_PROTOCOL_FT4};
    const ftx_candidate_t candidate{};
    ftx_message_t message{};
    ftx_decode_status_t status{};
    if(!ftx_decode_candidate(&wf,&candidate,35,&message,&status))return {};
    std::array<std::uint8_t,FT4_NN> encoded{};
    ft4_encode(message.payload,encoded.data());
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

struct Ft4Recovery::Impl {
    std::deque<Fragment> history;
    void remember(const Fragment& frame) {
        if(history.size()==max_history)history.pop_front();
        history.push_back(frame);
    }
    void observe(Fragment& frame) {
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
        auto chosen=history.end();
        unsigned support=0;
        for(auto it=history.begin();it!=history.end();++it) {
            auto score=overlap(*it,frame);
            if(!score)continue;
            // A qualified overlap with a validated word is more informative
            // than a slightly cleaner overlap with one constituent fragment.
            // The new burst must still match after re-encoding below.
            if(!it->evidence.message.empty())score+=FT4_ND;
            if(score>support||(score==support&&it->evidence.symbols>chosen->evidence.symbols)) {
                support=score;chosen=it;
            }
        }
        if(chosen!=history.end()) {
            auto joined=combine(*chosen,frame);
            const auto decoded=verify(joined,&frame);
            if(chosen->evidence.message.empty()||chosen->evidence.message==decoded) {
                joined.evidence.message=decoded;
                remember(frame);
                frame=std::move(joined);
            }
        }
        // Keep alternative alignments, including unverified original
        // fragments. A first association need not have been correct.
        remember(frame);
    }
};

Ft4Recovery::Ft4Recovery():impl_(std::make_unique<Impl>()) {}
Ft4Recovery::~Ft4Recovery()=default;
Ft4Recovery::Ft4Recovery(Ft4Recovery&&) noexcept=default;
Ft4Recovery& Ft4Recovery::operator=(Ft4Recovery&&) noexcept=default;
void Ft4Recovery::reset(){impl_->history.clear();}

std::vector<Ft4Evidence> Ft4Recovery::analyze(std::span<const float> pcm,double start,
                                             double dial,unsigned target) {
    std::vector<Ft4Evidence> result;
    if(!std::isfinite(start)||!std::isfinite(dial)||dial<=0||
       pcm.size()<18*period||pcm.size()>16*sample_rate||
       std::any_of(pcm.begin(),pcm.end(),[](float x){return !std::isfinite(x)||std::abs(x)>16;}))return result;
    auto frames=fragments(transform(pcm),start,dial,target);
    for(auto& frame:frames) {
        impl_->observe(frame);
        result.push_back(std::move(frame.evidence));
    }
    // Retain the ordinary complete-frame weak-signal path as well. Missing
    // ramp/tail samples in a single visit are never carried over a retune.
    if(pcm.size()>=period*FT4_NN) {
        FtxBrowser full(false,[&](Config config,std::string_view text,std::int64_t origin,bool,
                                  std::optional<FtxCalibration> fit) {
            if(config.mode!=Mode::ft4||text.empty()||text=="[unsupported format]"||
               result.size()>=2*max_frames)return;
            const double drift=fit?fit->drift_hz_s:0;
            Ft4Evidence e{start+double(origin)/sample_rate,
                dial+(fit?fit->carrier_hz:config.carrier_hz)-drift*seconds*FT4_NN*.5,
                drift,FT4_ND,1,std::string(text)};
            auto previous=std::find_if(result.begin(),result.end(),[&](const auto& old) {
                return old.message==e.message&&std::abs(old.utc-e.utc)<.2&&std::abs(old.rf_hz-e.rf_hz)<50;
            });
            if(previous==result.end())result.push_back(std::move(e));
            else if(previous->observations>1||previous->symbols<FT4_ND) {
                // Both paths agree. Keep the fitted geometry of this
                // burst even when the browser has no separate drift fit.
                previous->symbols=FT4_ND;
                previous->observations=1;
                previous->first_utc=previous->first_rf_hz=0.;
            }
        },true,false);
        full.calibration_enabled(true);
        full.push(pcm);
        std::array<float,2*sample_rate> tail{};
        full.push(tail);
    }
    return result;
}
}
