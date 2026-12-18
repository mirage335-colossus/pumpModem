#include "datapump/legacy/browser.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <deque>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <utility>

namespace datapump::legacy {
namespace {
using Complex=std::complex<double>;
constexpr std::size_t fft_size=4096,hop=2048,history_limit=16000;
constexpr double bin_hz=static_cast<double>(sample_rate)/fft_size;
constexpr double tau=2*std::numbers::pi;
void fft(std::array<Complex,fft_size>& data) {
    for(std::size_t i=1,j=0;i<fft_size;++i) {
        std::size_t bit=fft_size/2;
        for(;j&bit;bit>>=1)j^=bit;
        j^=bit;if(i<j)std::swap(data[i],data[j]);
    }
    for(std::size_t width=2;width<=fft_size;width*=2) {
        const auto root=std::polar(1.,-tau/static_cast<double>(width));
        for(std::size_t start=0;start<fft_size;start+=width) {
            Complex phase=1;
            for(std::size_t i=0;i<width/2;++i) {
                const auto a=data[start+i],b=phase*data[start+i+width/2];
                data[start+i]=a+b;data[start+i+width/2]=a-b;phase*=root;
            }
        }
    }
}
double interpolated(const std::array<double,fft_size/2>& power,std::size_t bin) {
    if(!bin||bin+1>=power.size())return static_cast<double>(bin);
    const auto a=std::log(std::max(power[bin-1],1e-30));
    const auto b=std::log(std::max(power[bin],1e-30));
    const auto c=std::log(std::max(power[bin+1],1e-30));
    const double divisor=a-2*b+c;
    return static_cast<double>(bin)+(std::abs(divisor)>1e-15?std::clamp(.5*(a-c)/divisor,-.5,.5):0.);
}
double baud(Mode mode) {return mode==Mode::bpsk31||mode==Mode::qpsk31?31.25:mode==Mode::bpsk63?62.5:125.;}
bool psk(Mode mode) {return mode==Mode::bpsk31||mode==Mode::bpsk63||mode==Mode::bpsk125||mode==Mode::qpsk31;}
bool printable(unsigned char value) {return value>=32||value=='\n'||value=='\r';}
}

struct SignalBrowser::Impl {
    struct Track {
        Config config;
        std::unique_ptr<Receiver> receiver;
        std::string pending;
        std::uint64_t last_text=0,last_energy=0;
        bool admitted=false,suppressed=false,preamble=false,spectral=true,seen_spectrum=false;
    };
    unsigned squelch;
    Callback callback;
    std::deque<float> history;
    std::vector<std::unique_ptr<Track>> tracks;
    std::array<double,fft_size/2> power{},square_power{},fourth_power{};
    std::uint64_t samples=0,analysed=0;
    bool overflow=false;
    explicit Impl(unsigned level,Callback out):squelch(level),callback(std::move(out)) {
        if(level>2)throw std::invalid_argument("Unknown Legacy browser squelch");
    }
    bool rival(const Track& source,const Track& other) const {
        if(&source==&other)return false;
        if(psk(source.config.mode)&&psk(other.config.mode))
            return std::abs(source.config.carrier_hz-other.config.carrier_hz)<8.;
        if(source.config.mode!=other.config.mode)return false;
        const double radius=source.config.mode==Mode::olivia4_2000?450:source.config.mode==Mode::morse?12:8;
        return std::abs(source.config.carrier_hz-other.config.carrier_hz)<radius;
    }
    void publish(Track& track,bool tail=false) {
        if(track.pending.empty()||track.suppressed||(!track.spectral&&!track.admitted&&!(tail&&track.seen_spectrum)))return;
        if(!track.admitted) {
            const std::size_t minimum=track.config.mode==Mode::olivia4_2000?1u:track.config.mode==Mode::morse?3u:6u;
            unsigned letters=0;for(unsigned char c:track.pending)if(c>32&&c<127)++letters;
            const bool short_tail=tail&&(track.preamble||(track.config.mode==Mode::morse&&letters>=2));
            if(track.pending.size()<minimum&&!short_tail)return;
            std::size_t permitted=0;
            for(unsigned char c:track.pending)permitted+=printable(c);
            if(permitted*5<track.pending.size()*4) {track.pending.clear();return;}
            for(const auto& other:tracks)if(other->admitted&&!other->suppressed&&rival(track,*other)) {
                track.suppressed=true;track.pending.clear();return;
            }
            track.admitted=true;
            for(const auto& other:tracks)if(rival(track,*other)) {
                other->suppressed=true;other->pending.clear();
            }
        }
        if(callback)callback(track.config,track.pending);
        track.pending.clear();
    }
    void text(Track& track,std::string_view piece) {
        if(track.suppressed)return;
        if(((psk(track.config.mode)&&(track.config.mode!=Mode::qpsk31||!track.admitted))||
            (!track.admitted&&track.config.mode==Mode::olivia4_2000))&&!track.spectral) {
            track.pending.clear();return;
        }
        track.last_text=samples;
        if(piece.size()>1024)piece=piece.substr(0,1024);
        if(track.pending.size()+piece.size()>1024)track.pending.clear();
        track.pending+=piece;publish(track);
    }
    Track* existing(Mode mode,double carrier,double radius) {
        for(auto& track:tracks)
            if(track->config.mode==mode&&std::abs(track->config.carrier_hz-carrier)<radius)return track.get();
        return nullptr;
    }
    void add(Mode mode,double carrier,bool preamble=false) {
        Config config{mode,carrier,squelch};
        try {validate(config);}catch(const std::exception&) {return;}
        if(psk(mode)&&preamble) {
            // A coded postamble can resemble a different baud's idle pair.
            // Keep a decoder that is still emitting its delayed valid text.
            for(const auto& track:tracks)
                if(psk(track->config.mode)&&track->admitted&&samples-track->last_text<sample_rate/2&&
                   std::abs(track->config.carrier_hz-carrier)<8.)return;
            // The two 31-baud alphabets share their idle. When idle returns
            // after the admitted decoder stopped producing text, rearm both
            // candidates, including a previously suppressed trellis. Replay
            // only observations after the last published text so it cannot
            // be emitted twice when the new alphabet acquires its clock.
            std::optional<std::uint64_t> restart;
            for(const auto& track:tracks)
                if(psk(track->config.mode)&&track->admitted&&track->config.mode!=mode&&
                   baud(track->config.mode)==baud(mode)&&std::abs(track->config.carrier_hz-carrier)<8.)
                    restart=std::max(restart.value_or(0),track->last_text);
            if(restart) {
                const auto retained=samples-static_cast<std::uint64_t>(history.size());
                const auto offset=static_cast<std::size_t>(std::max(*restart,retained)-retained);
                const std::vector<float> replay(history.begin()+static_cast<std::ptrdiff_t>(offset),history.end());
                for(auto& track:tracks)if(psk(track->config.mode)&&baud(track->config.mode)==baud(mode)&&
                    std::abs(track->config.carrier_hz-carrier)<8.) {
                    track->receiver->reset();track->pending.clear();track->admitted=track->suppressed=false;
                    track->preamble=true;track->last_text=track->last_energy=samples;
                    track->receiver->push(replay);
                }
            }
            for(auto it=tracks.begin();it!=tracks.end();) {
                if(psk((*it)->config.mode)&&baud((*it)->config.mode)!=baud(mode)&&std::abs((*it)->config.carrier_hz-carrier)<8.)it=tracks.erase(it);
                else ++it;
            }
        }
        const double radius=mode==Mode::olivia4_2000?90:mode==Mode::morse?12:mode==Mode::qpsk31?2:8;
        if(auto* found=existing(mode,carrier,radius)) {found->last_energy=samples;found->preamble=found->preamble||preamble;return;}
        if(psk(mode))for(const auto& track:tracks)
            if(track->admitted&&psk(track->config.mode)&&std::abs(track->config.carrier_hz-carrier)<8.)return;
        if(tracks.size()>=SignalBrowser::track_limit) {overflow=true;return;}
        auto track=std::make_unique<Track>();track->config=config;track->last_text=track->last_energy=samples;track->preamble=preamble;
        track->seen_spectrum=track->spectral=mode!=Mode::olivia4_2000;
        auto* identity=track.get();
        track->receiver=std::make_unique<Receiver>(config,[this,identity](std::string_view value){text(*identity,value);});
        tracks.push_back(std::move(track));
        // Acquisition sees the real preceding waveform, including a preamble
        // that was in flight while the spectral proposal was being prepared.
        std::vector<float> replay(history.begin(),history.end());
        identity->receiver->push(replay);
    }
    double band(double center,double half_width) const {
        const auto first=static_cast<std::size_t>(std::max(1.,std::floor((center-half_width)/bin_hz)));
        const auto last=static_cast<std::size_t>(std::clamp(std::ceil((center+half_width)/bin_hz),1.,static_cast<double>(power.size()-1)));
        if(first>last||first>=power.size())return 0;
        double total=0;for(auto i=first;i<=last;++i)total+=power[i];
        return total/static_cast<double>(last-first+1);
    }
    bool centered(double carrier,double width) const {
        const auto first=static_cast<std::size_t>(std::max(1.,std::floor((carrier-width)/bin_hz)));
        const auto last=static_cast<std::size_t>(std::clamp(std::ceil((carrier+width)/bin_hz),1.,static_cast<double>(power.size()-1)));
        double energy=0,moment=0;
        for(auto i=first;i<=last&&i<power.size();++i) {energy+=power[i];moment+=power[i]*i*bin_hz;}
        return energy>0&&std::abs(moment/energy-carrier)<width*.28;
    }
    double sum_band(double center,double half_width) const {
        const auto first=static_cast<std::size_t>(std::max(1.,std::floor((center-half_width)/bin_hz)));
        const auto last=static_cast<std::size_t>(std::clamp(std::ceil((center+half_width)/bin_hz),1.,static_cast<double>(power.size()-1)));
        if(first>last||first>=power.size())return 0;
        return band(center,half_width)*(last-first+1);
    }
    void analyse() {
        if(history.size()<fft_size)return;
        std::array<Complex,fft_size> spectrum{},squared{};
        double average=0;
        const auto start=history.size()-fft_size;
        for(std::size_t i=0;i<fft_size;++i)average+=static_cast<double>(history[start+i])*history[start+i];
        average/=fft_size;
        for(std::size_t i=0;i<fft_size;++i) {
            const double value=history[start+i],window=.5-.5*std::cos(tau*i/(fft_size-1));
            spectrum[i]=value*window;squared[i]=(value*value-average)*window;
        }
        fft(spectrum);fft(squared);
        const double square_nyquist=std::norm(squared[fft_size/2]);
        for(std::size_t i=0;i<power.size();++i) {power[i]=std::norm(spectrum[i]);square_power[i]=std::norm(squared[i]);}
        // QPSK data does not retain BPSK's doubled carrier line. Its fourth
        // harmonic does. Reuse the same workspace and observation window for
        // every QPSK frequency hypothesis, including a mid-transmission join.
        double fourth_average=0;
        for(std::size_t i=0;i<fft_size;++i) {
            const double value=history[start+i];fourth_average+=value*value*value*value;
        }
        fourth_average/=fft_size;
        for(std::size_t i=0;i<fft_size;++i) {
            const double value=history[start+i],window=.5-.5*std::cos(tau*i/(fft_size-1));
            squared[i]=(value*value*value*value-fourth_average)*window;
        }
        fft(squared);
        for(std::size_t i=0;i<fourth_power.size();++i)fourth_power[i]=std::norm(squared[i]);
        // A square-law BPSK carrier line supplies sub-bin carrier refinement.
        // Real PCM folds 2*f about Nyquist, so both possibilities are tested
        // against the original spectrum. This is shared across every baud.
        std::vector<double> ranked;
        for(std::size_t i=4;i+4<square_power.size();++i)
            if(square_power[i]>square_power[i-1]&&square_power[i]>=square_power[i+1])ranked.push_back(static_cast<double>(i));
        std::sort(ranked.begin(),ranked.end(),[&](double a,double b){return square_power[static_cast<std::size_t>(a)]>square_power[static_cast<std::size_t>(b)];});
        std::array<double,fft_size/2> ordered=power;
        std::nth_element(ordered.begin()+1,ordered.begin()+ordered.size()/2,ordered.end());
        const double noise=std::max(ordered[ordered.size()/2],1e-18);
        // Preserve the fixed exploratory Olivia coverage when narrowband
        // proposal admission reaches the shared decoder limit.
        for(double center=1000;center<=2900;center+=100)if(!existing(Mode::olivia4_2000,center,1))add(Mode::olivia4_2000,center);
        double qmean=0;for(std::size_t i=4;i<square_power.size();++i)qmean+=square_power[i];
        qmean/=square_power.size()-4;
        unsigned proposals=0;
        for(const double index:ranked) {
            const auto bin=static_cast<std::size_t>(index);
            if(square_power[bin]<std::max(1e-16,qmean*(squelch==0?8:16)))break;
            const double folded=interpolated(square_power,bin)*bin_hz/2;
            for(const double carrier:{folded,4000-folded}) {
                if(carrier<62.5||carrier>3837.5||band(carrier,125)<noise*3)continue;
                // An isolated keyed/unkeyed tone also has a square-law line.
                // Its narrow spectrum belongs to the CW proposal path.
                if(band(carrier,6)>3*band(carrier,60))continue;
                Mode best=Mode::bpsk31;double best_pair=0;
                for(const auto mode:{Mode::bpsk31,Mode::bpsk63,Mode::bpsk125}) {
                    const double r=baud(mode);
                    const double left=band(carrier-r/2,3),right=band(carrier+r/2,3);
                    const double score=std::min(left,right);
                    if(score>best_pair){best_pair=score;best=mode;}
                }
                // A standard all-zero preamble exposes a symmetric pair.
                // During ongoing data the carrier line also proposes the
                // other baud rates; their native timing squelch must qualify.
                const auto plausible=[&](Mode mode) {
                    const double r=baud(mode);
                    const double signal=band(carrier,r);
                    const double adjacent=.5*(band(carrier-2*r,r/2)+band(carrier+2*r,r/2));
                    return signal>3*std::max(noise,adjacent)&&centered(carrier,r);
                };
                const double rate=baud(best);
                const bool preamble=(sum_band(carrier-rate/2,3)+sum_band(carrier+rate/2,3))>.65*sum_band(carrier,2*rate);
                if(best_pair>noise*12&&plausible(best)) {
                    add(best,carrier,preamble);
                    // BPSK31 and coded QPSK31 share the phase-reversal idle.
                    // Their native symbol and trellis checks disambiguate data.
                    if(best==Mode::bpsk31)add(Mode::qpsk31,carrier,preamble);
                }
                else for(const auto mode:{Mode::bpsk31,Mode::bpsk63,Mode::bpsk125})if(plausible(mode))add(mode,carrier);
                ++proposals;
            }
            if(proposals>=12) {overflow=true;break;}
        }
        // Resolve the square-law fold singularity near 2 kHz using standard
        // idle sideband pairs. Elsewhere the square-law line remains required
        // so quantization harmonics cannot create distant duplicate tracks.
        unsigned pairs=0;
        for(const auto mode:{Mode::bpsk31,Mode::bpsk63,Mode::bpsk125}) {
            const double r=baud(mode);
            for(std::size_t left=4;left+static_cast<std::size_t>(r/bin_hz)+4<power.size();++left) {
                if(power[left]<noise*16||power[left]<power[left-1]||power[left]<power[left+1])continue;
                const auto around=static_cast<std::size_t>(std::lround(left+r/bin_hz));
                std::size_t right=around;
                for(auto i=around-1;i<=around+1&&i<power.size();++i)if(power[i]>power[right])right=i;
                if(power[right]<noise*16||std::min(power[left],power[right])<.2*std::max(power[left],power[right]))continue;
                const double a=interpolated(power,left)*bin_hz,b=interpolated(power,right)*bin_hz;
                const double carrier=.5*(a+b);
                const auto doubled_bin=static_cast<std::size_t>(std::lround(std::min(2*carrier,8000-2*carrier)/bin_hz));
                const double line=doubled_bin>=square_power.size()?square_nyquist:square_power[doubled_bin];
                if(std::abs(carrier-2000)<8&&std::abs(b-a-r)<1.5&&centered(carrier,r)&&
                   sum_band(a,3)+sum_band(b,3)>.65*sum_band(carrier,2*r)&&line>qmean*16) {
                    add(mode,carrier,true);
                    if(mode==Mode::bpsk31)add(Mode::qpsk31,carrier,true);
                    if(++pairs>=16) {overflow=true;break;}
                }
            }
            if(pairs>=16)break;
        }
        ranked.clear();
        double fourth_mean=0;
        for(std::size_t i=4;i+4<fourth_power.size();++i) {
            fourth_mean+=fourth_power[i];
            if(fourth_power[i]>fourth_power[i-1]&&fourth_power[i]>=fourth_power[i+1])ranked.push_back(static_cast<double>(i));
        }
        fourth_mean/=fourth_power.size()-8;
        std::sort(ranked.begin(),ranked.end(),[&](double a,double b){return fourth_power[static_cast<std::size_t>(a)]>fourth_power[static_cast<std::size_t>(b)];});
        unsigned qpsk_proposals=0;
        for(double index:ranked) {
            if(fourth_power[static_cast<std::size_t>(index)]<std::max(1e-20,fourth_mean*(squelch==0?10:20)))break;
            const double folded=interpolated(fourth_power,static_cast<std::size_t>(index))*bin_hz/4;
            for(const double carrier:{folded,2000-folded,2000+folded,4000-folded}) {
                constexpr double r=31.25;
                if(carrier<62.5||carrier>3837.5||!centered(carrier,r))continue;
                const double adjacent=.5*(band(carrier-2*r,r/2)+band(carrier+2*r,r/2));
                // QPSK text can concentrate power at the carrier. Its
                // quarter-turn and convolutional-code checks reject CW.
                if(band(carrier,r)<=3*std::max(noise,adjacent))continue;
                add(Mode::qpsk31,carrier);
                if(++qpsk_proposals>=4)break;
            }
            if(qpsk_proposals>=4)break;
        }
        // At exact 1, 2 and 3 kHz, the fourth harmonic lands on Nyquist or
        // removed DC. Test only those three narrowband singularities using
        // the shared linear spectrum, then require the native coded decoder.
        for(const double carrier:{1000.,2000.,3000.}) {
            constexpr double r=31.25;
            const double adjacent=.5*(band(carrier-2*r,r/2)+band(carrier+2*r,r/2));
            if(centered(carrier,r)&&band(carrier,r)>3*std::max(noise,adjacent))add(Mode::qpsk31,carrier);
        }
        // Olivia's 2 kHz spectrum can be below individual peak thresholds.
        // Explore its entire legal center interval independently of peak
        // ranking, with overlapping 100 Hz centers and codec confidence gates.
        std::array<double,20> olivia_score{};
        for(std::size_t c=0;c<olivia_score.size();++c) {
            const double center=1000+100*c;
            double total=0,minimum=1e300;
            for(int tone=0;tone<4;++tone) {
                const auto energy=band(center-750+500*tone,80);
                total+=energy;minimum=std::min(minimum,energy);
            }
            olivia_score[c]=minimum>noise*3&&minimum*12>total?total:0;
        }
        for(std::size_t c=0;c<olivia_score.size();++c) {
            bool best=olivia_score[c]>0;
            for(std::size_t other=c>3?c-3:0;other<std::min(olivia_score.size(),c+4);++other)
                if(olivia_score[other]>olivia_score[c]||(other<c&&olivia_score[other]==olivia_score[c]))best=false;
            if(auto* track=existing(Mode::olivia4_2000,1000+100*c,1)) {
                track->spectral=best;
                track->seen_spectrum=track->seen_spectrum||best;
                if(olivia_score[c]>0)track->last_energy=samples;
            }
        }
        unsigned cw=0;
        std::vector<std::size_t> peaks;
        for(std::size_t i=32;i+2<power.size()-32;++i)
            if(power[i]>noise*30&&power[i]>power[i-1]&&power[i]>=power[i+1])peaks.push_back(i);
        std::sort(peaks.begin(),peaks.end(),[&](auto a,auto b){return power[a]>power[b];});
        for(auto index:peaks) {
            const double carrier=interpolated(power,index)*bin_hz;
            const double doubled=std::min(2*carrier,8000-2*carrier);
            const auto square_bin=static_cast<std::size_t>(std::clamp(std::lround(doubled/bin_hz),0l,static_cast<long>(square_power.size()-1)));
            bool modulated=false;
            for(const auto& track:tracks)if(psk(track->config.mode)&&(track->preamble||track->admitted)&&std::abs(track->config.carrier_hz-carrier)<baud(track->config.mode)) {modulated=true;break;}
            if(!modulated&&band(carrier,6)>3*band(carrier,60)&&square_power[square_bin]>qmean*8)add(Mode::morse,carrier);
            if(++cw==8)break;
        }
        for(auto& track:tracks) {
            if(psk(track->config.mode))track->spectral=centered(track->config.carrier_hz,baud(track->config.mode))&&band(track->config.carrier_hz,baud(track->config.mode))>noise*3;
            if(track->config.mode==Mode::morse&&band(track->config.carrier_hz,8)>noise*3)track->last_energy=samples;
        }
        for(auto it=tracks.begin();it!=tracks.end();) {
            auto& track=**it;
            if(samples-std::max(track.last_energy,track.last_text)>sample_rate*4) {
                publish(track,true);
                if(track.config.mode==Mode::olivia4_2000) {
                    track.receiver->reset();track.pending.clear();track.admitted=track.suppressed=track.seen_spectrum=false;track.last_energy=samples;++it;
                }else it=tracks.erase(it);
            }else if(track.config.mode!=Mode::olivia4_2000&&!track.admitted&&samples-track.last_text>sample_rate*12) {
                it=tracks.erase(it);
            }else ++it;
        }
    }
    void push(std::span<const float> input) {
        while(!input.empty()) {
            const auto count=std::min<std::size_t>(input.size(),hop-(samples-analysed));
            const auto part=input.first(count);
            for(float value:part) {if(history.size()==history_limit)history.pop_front();history.push_back(std::isfinite(value)?value:0.f);}
            samples+=count;
            // add() only runs between these passes, so callbacks cannot
            // invalidate the current track iteration.
            for(auto& track:tracks)track->receiver->push(part);
            input=input.subspan(count);
            if(samples-analysed==hop) {analysed=samples;analyse();}
        }
    }
};
SignalBrowser::SignalBrowser(unsigned squelch,Callback callback):impl_(std::make_unique<Impl>(squelch,std::move(callback))) {}
SignalBrowser::~SignalBrowser()=default;
void SignalBrowser::push(std::span<const float> input) {impl_->push(input);}
void SignalBrowser::flush() {for(auto& track:impl_->tracks)impl_->publish(*track,true);}
void SignalBrowser::reset() {
    impl_->tracks.clear();impl_->history.clear();impl_->samples=impl_->analysed=0;impl_->overflow=false;
}
std::size_t SignalBrowser::track_count() const {return impl_->tracks.size();}
bool SignalBrowser::overloaded() const {return impl_->overflow;}
}
