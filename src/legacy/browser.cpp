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
constexpr unsigned profile_limit=4;
constexpr std::size_t fft_size=4096,hop=2048,history_limit=6*sample_rate;
constexpr double bin_hz=static_cast<double>(sample_rate)/fft_size;
constexpr double tau=2*std::numbers::pi;
using Spectrum=std::array<double,fft_size/2>;
constexpr Mode mfsk_modes[]={Mode::olivia4_2000,Mode::olivia8_250,Mode::olivia16_1000,Mode::olivia32_1000,
    Mode::contestia4_125,Mode::contestia8_250,Mode::contestia16_500,Mode::contestia32_1000,Mode::contestia64_2000};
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
double baud(Mode mode) {return psk_baud(mode);}
bool psk(Mode mode) {return is_psk(mode);}
Mode coded(Mode mode) {return mode==Mode::bpsk31?Mode::qpsk31:mode==Mode::bpsk63?Mode::qpsk63:Mode::qpsk125;}
bool printable(unsigned char value) {return value>=32||value=='\n'||value=='\r';}
}

struct SignalBrowser::Impl {
    struct Track {
        Config config;
        std::unique_ptr<Receiver> receiver;
        std::string pending;
        struct Stamp {std::size_t end;std::uint64_t sample;};
        std::vector<Stamp> stamps;
        std::uint64_t last_text=0,last_energy=0,replay_until=0,origin=0;
        bool admitted=false,suppressed=false,preamble=false,spectral=true;
        bool line_open=false,cw_supported=false,needs_cw_support=false;
        void clear_pending() {pending.clear();stamps.clear();cw_supported=false;}
    };
    unsigned squelch;
    Callback callback;
    TimedCallback timed_callback;
    std::deque<float> history;
    std::vector<std::unique_ptr<Track>> tracks;
    std::array<double,fft_size/2> power{},square_power{},fourth_power{};
    // A track can retire before another message arrives. Remember only
    // open CW rows and insert a separator on the next decoded mark.
    std::deque<double> retired_cw;
    struct NearbyPeak {double hz;std::uint64_t sample;};
    std::deque<NearbyPeak> nearby_cw;
    std::deque<Spectrum> spectra;
    std::uint64_t samples=0,analysed=0;
    bool overflow=false;
    explicit Impl(unsigned level,Callback out,TimedCallback timed)
        :squelch(level),callback(std::move(out)),timed_callback(std::move(timed)) {
        if(level>2)throw std::invalid_argument("Unknown Legacy browser squelch");
    }
    bool rival(const Track& source,const Track& other) const {
        if(&source==&other)return false;
        if(psk(source.config.mode)&&psk(other.config.mode))
            return std::abs(source.config.carrier_hz-other.config.carrier_hz)<8.;
        if(is_mfsk(source.config.mode)&&is_mfsk(other.config.mode)) {
            if(mfsk_tones(source.config.mode)!=mfsk_tones(other.config.mode)||
               mfsk_bandwidth(source.config.mode)!=mfsk_bandwidth(other.config.mode))return false;
            const double spacing=static_cast<double>(mfsk_bandwidth(source.config.mode))/mfsk_tones(source.config.mode);
            return std::abs(source.config.carrier_hz-other.config.carrier_hz)<spacing/2;
        }
        if(source.config.mode!=other.config.mode)return false;
        const double radius=source.config.mode==Mode::morse?12:8;
        return std::abs(source.config.carrier_hz-other.config.carrier_hz)<radius;
    }
    bool harmonic(double carrier) const {
        // A distorted keyed tone can produce a second or higher harmonic
        // with its own convincing Morse envelope. Require the lower tone
        // to be stronger, its phase to predict the harmonic phase, and
        // both envelopes to follow several of the same key transitions.
        constexpr unsigned block=256;
        const auto count=std::min(history.size(),std::size_t{2*sample_rate})/block;
        if(count<12)return false;
        static const auto window=[] {
            std::array<double,block> w{};
            for(unsigned i=0;i<block;++i)w[i]=.5-.5*std::cos(tau*i/(block-1));
            return w;
        }();
        for(unsigned order=2;order<=4;++order) {
            const double lower=carrier/order;
            if(lower<200||band(lower,4)<4*band(carrier,4))continue;
            const auto step=std::polar(1.,-tau*lower/sample_rate);
            const auto high=std::polar(1.,-tau*carrier/sample_rate);
            std::array<double,2*sample_rate/block> a{},b{};
            Complex coupling{};
            double weight=0,peak_a=0,peak_b=0;
            const auto start=history.size()-count*block;
            for(std::size_t k=0;k<count;++k) {
                Complex x{},y{},p=1.,q=1.;
                for(unsigned i=0;i<block;++i) {
                    const double v=history[start+k*block+i]*window[i];
                    x+=v*p;y+=v*q;p*=step;q*=high;
                }
                a[k]=std::abs(x);b[k]=std::abs(y);
                peak_a=std::max(peak_a,a[k]);peak_b=std::max(peak_b,b[k]);
                Complex phase=std::conj(x);
                for(unsigned i=1;i<order;++i)phase*=std::conj(x);
                const Complex value=y*phase;
                coupling+=value;weight+=std::abs(value);
            }
            if(peak_b<1e-6||peak_a<2*peak_b||weight<1e-16||
               std::abs(coupling)<.985*weight)continue;
            double sa=0,sb=0,saa=0,sbb=0,sab=0;
            unsigned changes=0;int state=-1;
            for(std::size_t k=0;k<count;++k) {
                const double x=a[k]/peak_a,y=b[k]/peak_b;
                sa+=x;sb+=y;saa+=x*x;sbb+=y*y;sab+=x*y;
                const int next=x>.4?1:x<.15?0:-1;
                if(next>=0&&next!=state) {
                    if(state>=0)++changes;
                    state=next;
                }
            }
            const double cov=sab-sa*sb/count;
            const double variance=(saa-sa*sa/count)*(sbb-sb*sb/count);
            if(changes>=4&&variance>0&&cov>.97*std::sqrt(variance))return true;
        }
        return false;
    }
    void publish(Track& track,bool tail=false) {
        if(track.pending.empty()||track.suppressed||(!track.spectral&&!track.admitted&&!tail))return;
        if(!track.admitted) {
            const std::size_t minimum=is_mfsk(track.config.mode)?1u:track.config.mode==Mode::morse?3u:6u;
            unsigned letters=0;for(unsigned char c:track.pending)if(c>32&&c<127)++letters;
            const bool short_tail=tail&&(track.preamble||(track.config.mode==Mode::morse&&letters>=2));
            const bool supported=track.config.mode==Mode::morse&&track.cw_supported;
            if(track.needs_cw_support&&!supported)return;
            if(track.pending.size()<minimum&&!short_tail&&!supported)return;
            if(track.config.mode==Mode::morse&&harmonic(track.config.carrier_hz)) {
                // Reevaluate later text. Another station may subsequently
                // transmit on this frequency independently of the tone.
                track.clear_pending();return;
            }
            std::size_t permitted=0;
            for(unsigned char c:track.pending)permitted+=printable(c);
            if(permitted*5<track.pending.size()*4) {track.clear_pending();return;}
            for(const auto& other:tracks)if(other->admitted&&!other->suppressed&&rival(track,*other)) {
                track.suppressed=true;track.clear_pending();return;
            }
            if(track.config.mode==Mode::morse&&std::erase(retired_cw,track.config.carrier_hz)&&
               track.pending.front()!='\n') {
                track.pending.insert(track.pending.begin(),'\n');
                for(auto& stamp:track.stamps)++stamp.end;
            }
            track.admitted=true;
            for(const auto& other:tracks)if(rival(track,*other)) {
                other->suppressed=true;other->clear_pending();
            }
        }
        if(callback)callback(track.config,track.pending);
        if(timed_callback) {
            if(track.config.mode==Mode::morse&&!track.stamps.empty()) {
                std::size_t begin=0;
                for(const auto& stamp:track.stamps) {
                    if(stamp.end>begin)timed_callback(track.config,
                        std::string_view(track.pending).substr(begin,stamp.end-begin),stamp.sample);
                    begin=stamp.end;
                }
            } else timed_callback(track.config,track.pending,track.last_text);
        }
        track.line_open=track.pending.back()!='\n';
        track.clear_pending();
    }
    void text(Track& track,std::string_view piece) {
        const auto observed=track.replay_until?track.replay_until:samples;
        if(is_mfsk(track.config.mode)&&!track.admitted) {
            // A new alphabet can share the old carrier and tone geometry.
            // Its native discovery receiver has already confirmed two full
            // Walsh blocks. Rearm it after the old alphabet stopped emitting.
            for(auto& other:tracks)if(other->admitted&&rival(track,*other)) {
                if(other->config.mode==track.config.mode||observed<other->last_text+2*sample_rate)return;
                other->admitted=false;other->suppressed=true;other->clear_pending();
            }
            track.suppressed=false;
        }
        if(track.suppressed)return;
        if(psk(track.config.mode)&&(!is_qpsk(track.config.mode)||!track.admitted)&&!track.spectral) {
            track.clear_pending();return;
        }
        track.last_text=observed;
        if(piece.size()>1024)piece=piece.substr(0,1024);
        if(track.pending.size()+piece.size()>1024)track.clear_pending();
        track.pending+=piece;
        if(track.config.mode==Mode::morse) {
            const auto observation=track.receiver->morse_observation();
            track.cw_supported=track.cw_supported||observation.supported;
            const auto sample=observation.sample_end?track.origin+observation.sample_end:observed;
            if(!track.stamps.empty()&&track.stamps.back().sample==sample)
                track.stamps.back().end=track.pending.size();
            else track.stamps.push_back({track.pending.size(),sample});
        }
        publish(track);
    }
    Track* existing(Mode mode,double carrier,double radius) {
        for(auto& track:tracks)
            if(track->config.mode==mode&&std::abs(track->config.carrier_hz-carrier)<radius)return track.get();
        return nullptr;
    }
    void replay(Track& track,std::span<const float> input) {
        // Publish replayed text against the samples that produced it. Bound
        // the timestamp uncertainty without altering the receiver waveform.
        while(!input.empty()) {
            const auto part=input.first(std::min<std::size_t>(256,input.size()));
            input=input.subspan(part.size());
            track.replay_until=samples-input.size();
            track.receiver->push(part);
        }
        track.replay_until=0;
    }
    bool add(Mode mode,double carrier,bool preamble=false,bool needs_cw_support=false) {
        Config config{mode,carrier,squelch};
        try {validate(config);}catch(const std::exception&) {return false;}
        if(psk(mode)&&!is_qpsk(mode)&&!binary_phase(carrier,mode))return false;
        if(psk(mode)&&preamble) {
            // A coded postamble can resemble a different baud's idle pair.
            // Keep a decoder that is still emitting its delayed valid text.
            for(const auto& track:tracks)
                if(psk(track->config.mode)&&track->admitted&&samples-track->last_text<sample_rate/2&&
                   std::abs(track->config.carrier_hz-carrier)<8.)return true;
            // The two alphabets at each rate share their idle. When idle returns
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
                    this->replay(*track,replay);
                }
            }
            for(auto it=tracks.begin();it!=tracks.end();) {
                if(psk((*it)->config.mode)&&baud((*it)->config.mode)!=baud(mode)&&std::abs((*it)->config.carrier_hz-carrier)<8.)it=tracks.erase(it);
                else ++it;
            }
        }
        const double radius=is_mfsk(mode)?static_cast<double>(mfsk_bandwidth(mode))/mfsk_tones(mode)/4:mode==Mode::morse?12:is_qpsk(mode)?2:8;
        if(auto* found=existing(mode,carrier,radius)) {
            if(mode==Mode::morse&&!needs_cw_support&&found->needs_cw_support) {
                found->needs_cw_support=false;
                publish(*found);
            }
            // A retiring coded alphabet can leave a space in its BPSK rival.
            // Do not attach that old, unadmitted whitespace to text following
            // a later idle. Ordinary leading line breaks arrive continuously.
            if(psk(mode)&&preamble&&!found->admitted&&samples-found->last_text>sample_rate/2&&
               std::all_of(found->pending.begin(),found->pending.end(),[](char c){return c==' '||c=='\r'||c=='\n';}))
                found->pending.clear();
            found->last_energy=samples;found->preamble=found->preamble||preamble;return true;
        }
        if(psk(mode))for(const auto& track:tracks)
            if(track->admitted&&psk(track->config.mode)&&std::abs(track->config.carrier_hz-carrier)<8.)return true;
        if(is_mfsk(mode)) {
            // Don't start another decoder near one already copying the same
            // alphabet. A rival in the other alphabet must still be tried.
            for(const auto& track:tracks)if(track->admitted&&track->config.mode==mode&&
                std::abs(track->config.carrier_hz-carrier)<2*radius)return true;
            unsigned speculative=0;
            auto oldest=tracks.end();
            for(auto it=tracks.begin();it!=tracks.end();++it)if((*it)->config.mode==mode&&!(*it)->admitted) {
                ++speculative;
                if(oldest==tracks.end()||(*it)->last_energy<(*oldest)->last_energy)oldest=it;
            }
            // Honor the per-profile proposal beam across time as well as in
            // one FFT frame. Stale, unconfirmed frequency guesses cannot
            // accumulate and starve a later PSK preamble or a new CW station.
            if(speculative>=profile_limit&&oldest!=tracks.end()) {
                if(samples-(*oldest)->last_energy<3*hop)return false;
                tracks.erase(oldest);
            }
        }
        if(tracks.size()>=SignalBrowser::track_limit) {
            auto oldest=tracks.end();
            for(auto it=tracks.begin();it!=tracks.end();++it)if(!(*it)->admitted&&
                (is_mfsk((*it)->config.mode)||(!(*it)->preamble&&(*it)->pending.empty()&&samples-(*it)->last_text>sample_rate/2))) {
                if(oldest==tracks.end()||(*it)->last_energy<(*oldest)->last_energy)oldest=it;
            }
            overflow=true;
            if(oldest!=tracks.end())tracks.erase(oldest);
            else return false;
        }
        const auto replay_count=is_mfsk(mode)?history.size():std::min(history.size(),std::size_t{2*sample_rate});
        auto track=std::make_unique<Track>();track->config=config;track->last_text=track->last_energy=samples;track->preamble=preamble;
        track->origin=samples-replay_count;track->needs_cw_support=needs_cw_support;
        auto* identity=track.get();
        track->receiver=std::make_unique<Receiver>(config,[this,identity](std::string_view value){text(*identity,value);},Acquisition::discovery);
        tracks.push_back(std::move(track));
        // Acquisition sees the real preceding waveform, including a preamble
        // that was in flight while the spectral proposal was being prepared.
        std::vector<float> replay(history.end()-static_cast<std::ptrdiff_t>(replay_count),history.end());
        this->replay(*identity,replay);
        return true;
    }
    double band(double center,double half_width) const {
        const auto first=static_cast<std::size_t>(std::max(1.,std::floor((center-half_width)/bin_hz)));
        const auto last=static_cast<std::size_t>(std::clamp(std::ceil((center+half_width)/bin_hz),1.,static_cast<double>(power.size()-1)));
        if(first>last||first>=power.size())return 0;
        double total=0;for(auto i=first;i<=last;++i)total+=power[i];
        return total/static_cast<double>(last-first+1);
    }
    double centroid(double carrier,double width) const {
        const auto first=static_cast<std::size_t>(std::max(1.,std::floor((carrier-width)/bin_hz)));
        const auto last=static_cast<std::size_t>(std::clamp(std::ceil((carrier+width)/bin_hz),1.,static_cast<double>(power.size()-1)));
        double energy=0,moment=0;
        for(auto i=first;i<=last&&i<power.size();++i) {energy+=power[i];moment+=power[i]*i*bin_hz;}
        return energy>0?moment/energy:0.;
    }
    bool centered(double carrier,double width) const {
        const auto center=centroid(carrier,width);
        return center>0&&std::abs(center-carrier)<width*.28;
    }
    double sum_band(double center,double half_width) const {
        const auto first=static_cast<std::size_t>(std::max(1.,std::floor((center-half_width)/bin_hz)));
        const auto last=static_cast<std::size_t>(std::clamp(std::ceil((center+half_width)/bin_hz),1.,static_cast<double>(power.size()-1)));
        if(first>last||first>=power.size())return 0;
        return band(center,half_width)*(last-first+1);
    }
    bool binary_phase(double carrier,Mode mode) const {
        const unsigned width=static_cast<unsigned>(sample_rate/(2*baud(mode)));
        const auto omega=std::polar(1.,-tau*carrier/sample_rate);
        Complex phase=1.,second{};double energy=0;
        for(unsigned i=0;i<fft_size;i+=width) {
            Complex value{};
            for(unsigned j=0;j<width;++j) {
                value+=phase*static_cast<double>(history[history.size()-fft_size+i+j]);phase*=omega;
            }
            second+=value*value;energy+=std::norm(value);
        }
        // MFSK's quarter-turn symbol phases can alias differential BPSK at
        // whole-symbol boundaries. Half-symbol observations retain their
        // changing quadrature, while a BPSK envelope stays on one axis.
        return energy>1e-20&&std::abs(second)>.55*energy;
    }
    void discover_mfsk() {
        // Arithmetic-progression prefix sums share a tone lattice across all
        // bandwidths and both Walsh alphabets. Work is linear in FFT bins per
        // geometry, rather than in bins multiplied by the number of tones.
        if(spectra.size()<4)return;
        Spectrum average{};
        // Recompute this small sum. Sliding subtraction leaves numerical
        // residue after a loud station has fallen completely out of history.
        for(const auto& values:spectra)
            for(std::size_t i=0;i<average.size();++i)average[i]+=values[i];
        for(auto& value:average)value/=spectra.size();
        struct Proposal {Mode mode;double carrier,score;};
        std::vector<Proposal> proposals;
        for(const Spectrum* observation:{&power,&average}) {
            auto ordered=*observation;
            std::nth_element(ordered.begin()+1,ordered.begin()+ordered.size()/2,ordered.end());
            const double noise=std::max(ordered[ordered.size()/2],1e-18);
            struct Peak {double frequency,power;};
            std::vector<Peak> peaks;
            for(std::size_t i=2;i+2<observation->size();++i)
                if((*observation)[i]>(*observation)[i-1]&&(*observation)[i]>=(*observation)[i+1]&&(*observation)[i]>6*noise)
                    peaks.push_back({interpolated(*observation,i)*bin_hz,(*observation)[i]});
            Spectrum linear{};
            for(std::size_t i=0;i<linear.size();++i)linear[i]=std::max(0.,(*observation)[i])+(i?linear[i-1]:0.);
            const auto band_mean=[&](int first,int last) {
                first=std::max(0,first);last=std::min(static_cast<int>(linear.size())-1,last);
                if(first>last)return -1.;
                return (linear[static_cast<unsigned>(last)]-(first?linear[static_cast<unsigned>(first)-1]:0.))/(last-first+1);
            };
            for(const unsigned step:{16u,32u,256u}) {
                Spectrum total{};
                std::array<unsigned,fft_size/2> count{};
                std::array<Complex,fft_size/2> circular{};
                std::array<Complex,256> phase{};
                for(unsigned i=0;i<step;++i)phase[i]=std::polar(1.,tau*i/step);
                const unsigned half=step/2;
                for(std::size_t i=0;i<total.size();++i) {
                    total[i]=(*observation)[i]+(i>=step?total[i-step]:0.);
                    const double beside=.5*((*observation)[i>=half?i-half:0]+
                        (*observation)[std::min(i+half,observation->size()-1)]);
                    const bool occupied=(*observation)[i]>3*noise&&(*observation)[i]>1.15*beside;
                    count[i]=static_cast<unsigned>(occupied)+(i>=step?count[i-step]:0u);
                    circular[i]=(*observation)[i]*phase[i%step]+(i?circular[i-1]:Complex{});
                }
                const auto sum=[&](unsigned first,unsigned last) {
                    return total[last]-(first>=step?total[first-step]:0.);
                };
                for(const auto mode:mfsk_modes) {
                    const auto tones=mfsk_tones(mode),bandwidth=mfsk_bandwidth(mode);
                    if(bandwidth*fft_size!=step*tones*sample_rate)continue;
                    const unsigned offset=(tones-1)*step/2,quarter=std::max(1u,tones/4);
                    const auto first_center=static_cast<unsigned>(std::ceil((bandwidth/2.)/bin_hz));
                    const auto last_center=static_cast<unsigned>(std::floor((3900.-bandwidth/2.)/bin_hz));
                    Spectrum scores{};
                    Spectrum refined{};
                    std::array<bool,fft_size/2> eligible{};
                    for(unsigned center=first_center;center<=last_center;++center) {
                        const unsigned first=center-offset,last=first+(tones-1)*step;
                        const double signal=sum(first,last);
                        const double beside=.5*(sum(first-half,last-half)+sum(first+half,last+half));
                        const unsigned active=count[last]-(first>=step?count[first-step]:0u);
                        const unsigned required=tones==64?20u:(tones*55+99)/100;
                        const double contrast=(signal-beside)/(signal+beside+tones*noise);
                        const int lower=static_cast<int>(center)-static_cast<int>(tones*step/2);
                        const int upper=static_cast<int>(center)+static_cast<int>(tones*step/2)-1;
                        const double in_band=band_mean(lower,upper);
                        const double left=band_mean(lower-static_cast<int>(tones*step/4),lower-1);
                        const double right=band_mean(upper+1,upper+static_cast<int>(tones*step/4));
                        const double guard=left<0?right:right<0?left:std::min(left,right);
                        const auto moment=circular[static_cast<unsigned>(upper)]-(lower?circular[static_cast<unsigned>(lower)-1]:Complex{});
                        const double coherence=std::abs(moment)/(in_band*(upper-lower+1)+1e-30);
                        const double fractional=std::arg(moment)*step/tau+offset;
                        refined[center]=(center+std::remainder(fractional-center,static_cast<double>(step)))*bin_hz;
                        // The 64-tone Contestia idle visits only 21 tones. Both
                        // outer quarters distinguish its full band from a
                        // smaller signal embedded inside a larger hypothesis.
                        const bool edges=sum(first,first+(quarter-1)*step)>.04*signal&&
                            sum(last-(quarter-1)*step,last)>.04*signal;
                        scores[center]=std::max(0.,in_band-std::max(guard,noise))*bandwidth;
                        eligible[center]=active>=required&&signal>tones*noise*3&&contrast>.10&&edges&&
                            in_band>3*std::max(guard,noise)&&coherence>.04;
                    }
                    const double spacing=static_cast<double>(bandwidth)/tones;
                    for(unsigned center=std::max(first_center,1u);center<=last_center&&center+1<scores.size();++center)
                        if(eligible[center]&&scores[center]>=scores[center-1]&&scores[center]>scores[center+1]) {
                            for(int shift=-2;shift<=2;++shift) {
                                const int cell=static_cast<int>(center)+shift*static_cast<int>(step);
                                if(cell<static_cast<int>(first_center)||cell>static_cast<int>(last_center)||!eligible[static_cast<unsigned>(cell)])continue;
                                const double carrier=refined[static_cast<unsigned>(cell)];
                                const double first=carrier-(tones-1)*spacing/2;
                                double energy=0;
                                for(const auto& peak:peaks) {
                                    const double tone=std::round((peak.frequency-first)/spacing);
                                    if(tone>=0&&tone<tones&&std::abs(peak.frequency-(first+tone*spacing))<.2*spacing)energy+=peak.power;
                                }
                                if(energy>0)proposals.push_back({mode,carrier,energy});
                            }
                        }
                }
            }
        }
        std::sort(proposals.begin(),proposals.end(),[](const auto& a,const auto& b) {
            return a.score!=b.score?a.score>b.score:a.carrier<b.carrier;
        });
        std::vector<Proposal> admitted;
        for(const auto& candidate:proposals) {
            unsigned same_mode=0,nearby=0;bool duplicate=false;
            const double spacing=static_cast<double>(mfsk_bandwidth(candidate.mode))/mfsk_tones(candidate.mode);
            for(const auto& prior:admitted)if(prior.mode==candidate.mode) {
                ++same_mode;
                if(std::abs(prior.carrier-candidate.carrier)<3)duplicate=true;
                if(std::abs(prior.carrier-candidate.carrier)<mfsk_bandwidth(candidate.mode)/2.)++nearby;
            }
            if(duplicate||same_mode>=profile_limit||nearby>=2)continue;
            // A valid live decoder keeps its carrier fixed. Neighboring tone
            // shifts remain candidates until native Walsh checks distinguish
            // them, so idle spectra need no assumed text or callsign.
            add(candidate.mode,candidate.carrier);
            if(auto* track=existing(candidate.mode,candidate.carrier,spacing/4)) {
                track->last_energy=samples;
            }
            admitted.push_back(candidate);
            if(admitted.size()==32) {overflow=true;break;}
        }
    }
    struct CwEvidence {double carrier;bool needs_timing;};
    std::optional<CwEvidence> cw_evidence(double carrier,bool narrow) const {
        // A short high-speed letter may occupy only a small fraction of
        // the 512 ms discovery window. Reuse the 8 ms tone measurements
        // to check for coherent marks and internal gaps.
        const auto omega=std::polar(1.,-tau*carrier/sample_rate);
        Complex phase=1.;
        std::array<Complex,fft_size/64> blocks{};
        std::array<double,fft_size/64> raw{};
        Complex total{},weighted{};double magnitude=0,power_sum=0;
        for(std::size_t i=0;i<fft_size;i+=64) {
            Complex value{};
            for(unsigned j=0;j<64;++j) {
                const double sample=history[history.size()-fft_size+i+j];
                value+=phase*sample;
                raw[i/64]+=sample*sample;
                phase*=omega;
            }
            blocks[i/64]=value;
            const double amplitude=std::abs(value);
            total+=value;weighted+=amplitude*value;
            magnitude+=amplitude;power_sum+=std::norm(value);
        }
        // A hopping tone can resemble individual CW marks. Require a stable
        // carrier across separated observations for the ordinary proposal.
        const bool coherent_carrier=std::abs(total)>.85*magnitude;
        if(narrow&&coherent_carrier&&magnitude*magnitude>16*power_sum)
            return CwEvidence{carrier,false};
        // Microphone noise during key-up can dominate the unweighted
        // phase test. Weight by amplitude and require sustained effective
        // occupancy. The timing decoder still has to confirm keying.
        const bool dominant=sum_band(carrier,40)>.5*sum_band(carrier,500);
        if(narrow&&dominant&&std::abs(weighted)>.72*power_sum&&magnitude*magnitude>16*power_sum)
            return CwEvidence{carrier,true};
        // With loud out-of-band interference use the narrower local
        // neighborhood. Combine adjacent blocks to reject leakage and
        // check the rotation inside marks. A strong keying sidelobe can
        // be coherent across gaps while rotating throughout each mark.
        if(narrow&&!dominant&&sum_band(carrier,40)>.75*sum_band(carrier,250)) {
            Complex line{},rotation{},previous{};
            double amplitude=0,energy=0;
            for(std::size_t i=1;i+1<blocks.size();++i) {
                const auto value=blocks[i-1]+2.*blocks[i]+blocks[i+1];
                const auto level=std::abs(value);
                line+=level*value;amplitude+=level;energy+=level*level;
                rotation+=value*std::conj(previous);
                previous=value;
            }
            // Smoothing increases apparent dwell. Require at least half
            // the window in effective blocks to reject brief MFSK visits.
            if(std::abs(line)>.78*energy&&amplitude*amplitude>.5*(blocks.size()-2)*energy&&
               std::abs(std::arg(rotation))<.15&&sum_band(carrier,5)>.55*sum_band(carrier,40))
                return CwEvidence{carrier,true};
        }
        // Estimate the carrier from phase rotation *within* each mark.
        // The phase can restart on key-down. At 60 WPM a dot lasts just
        // 20 ms, so two good pairs can belong to two different dots.
        // Refining even a coherent peak avoids decoding its sidelobes.
        double peak=0;
        for(const auto& block:blocks)peak=std::max(peak,std::norm(block));
        std::size_t first=blocks.size(),last=0;
        Complex rotation{};
        double weight=0,on=0,off=0;
        unsigned pairs=0,ons=0,offs=0;
        for(std::size_t i=0;i<blocks.size();++i)if(std::norm(blocks[i])>.45*peak) {
            if(ons&&last+1==i) {
                const auto z=blocks[i]*std::conj(blocks[last]);
                rotation+=z;weight+=std::abs(z);++pairs;
            }
            first=std::min(first,i);last=i;on+=raw[i];++ons;
        }
        if(pairs<2||std::abs(rotation)<.94*weight||std::abs(std::arg(rotation))>.8)return {};
        // MFSK can move to another tone while the candidate is off.
        // Require an energy drop inside the keyed signal. Excluding
        // leading/trailing silence prevents a lone tone passing this test.
        for(std::size_t i=first;i<last;++i)if(std::norm(blocks[i])<.15*peak) {
            off+=raw[i];++offs;
        }
        if(!offs||on*offs<=1.8*off*ons)return {};
        return CwEvidence{carrier+std::arg(rotation)*sample_rate/(tau*64),true};
    }
    bool corroborated_cw(double hz) {
        // Two overlapping filters can both recover keying from one
        // transmitter. If a tentative peak appears beside a station
        // currently emitting text, require a second spectral observation.
        // Distinct nearby carriers can still qualify. The ordinary two
        // seconds of replay include both observations and the first mark.
        const bool overlapping=std::ranges::any_of(tracks,[&](const auto& t) {
            if(t->config.mode!=Mode::morse||!t->admitted||samples-t->last_text>fft_size)return false;
            const auto offset=std::abs(t->config.carrier_hz-hz);
            return offset>=12&&offset<30;
        });
        if(!overlapping)return true;
        // At most eight proposals per hop, retained for four more hops.
        while(!nearby_cw.empty()&&samples-nearby_cw.front().sample>4*hop)nearby_cw.pop_front();
        for(const auto& peak:nearby_cw)
            if(peak.sample<samples&&std::abs(peak.hz-hz)<3*bin_hz)return true;
        nearby_cw.push_back({hz,samples});
        return false;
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
        if(spectra.size()==16)spectra.pop_front();
        spectra.push_back(power);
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
                    const double adjacent=std::max(band(carrier-2*r,r/2),band(carrier+2*r,r/2));
                    return signal>3*std::max(noise,adjacent)&&centered(carrier,r);
                };
                const double rate=baud(best);
                const bool preamble=(sum_band(carrier-rate/2,3)+sum_band(carrier+rate/2,3))>.65*sum_band(carrier,2*rate);
                bool qualified=false;
                if(best_pair>noise*12&&plausible(best)) {
                    qualified=add(best,carrier,preamble);
                    // BPSK and coded QPSK share the phase-reversal idle.
                    // Their native symbol and trellis checks disambiguate data.
                    if(qualified)add(coded(best),carrier,preamble);
                }
                else for(const auto mode:{Mode::bpsk31,Mode::bpsk63,Mode::bpsk125})if(plausible(mode))qualified=add(mode,carrier)||qualified;
                if(qualified)++proposals;
            }
            if(proposals>=12) {overflow=true;break;}
        }
        // Multiple simultaneous stations produce cross terms in the squared
        // signal. A strong, balanced idle pair in the original spectrum can
        // locate a carrier even when its doubled line is obscured. Restrict
        // this extra route to concentrated peaks above the harmonic floor.
        // Keep the separate 2 kHz fold search available at every baud.
        const double peak_power=*std::max_element(power.begin(),power.end());
        unsigned pairs=0;
        std::vector<std::pair<Mode,double>> idle_pairs;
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
                const bool folded=std::abs(carrier-2000)<8&&line>qmean*16;
                if(std::abs(b-a-r)>=(folded?1.5:.35)||!centered(carrier,r))continue;
                const double weaker=std::min(power[left],power[right]);
                if(!folded&&weaker<=std::max(.005*peak_power,.5*std::max(power[left],power[right])))continue;
                if(sum_band(a,3)+sum_band(b,3)<=(folded?.65:.90)*sum_band(carrier,2*r))continue;
                if(!folded) {idle_pairs.emplace_back(mode,carrier);continue;}
                add(mode,carrier,true);
                add(coded(mode),carrier,true);
                if(++pairs>=16) {overflow=true;break;}
            }
            if(pairs>=16)break;
        }
        // Each idle may need both PSK alphabets. Rotate oversubscribed
        // observations so recurring lower tones cannot monopolize the list.
        constexpr std::size_t pair_limit=SignalBrowser::track_limit/2;
        if(idle_pairs.size()>pair_limit) {
            overflow=true;
            const auto offset=(samples/hop*pair_limit)%idle_pairs.size();
            std::rotate(idle_pairs.begin(),idle_pairs.begin()+static_cast<std::ptrdiff_t>(offset),idle_pairs.end());
            idle_pairs.resize(pair_limit);
        }
        for(const auto& [mode,carrier]:idle_pairs)
            if(add(mode,carrier,true))add(coded(mode),carrier,true);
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
                if(carrier<62.5||carrier>3837.5)continue;
                bool qualified=false;
                for(const auto mode:{Mode::qpsk31,Mode::qpsk63,Mode::qpsk125}) {
                    const double r=baud(mode);
                    if(!centered(carrier,r))continue;
                    const double adjacent=.5*(band(carrier-2*r,r/2)+band(carrier+2*r,r/2));
                    // QPSK text can concentrate power at the carrier. Its
                    // quarter-turn and convolutional-code checks reject CW.
                    if(band(carrier,r)<=3*std::max(noise,adjacent))continue;
                    qualified=add(mode,carrier)||qualified;
                }
                if(qualified&&++qpsk_proposals>=4)break;
            }
            if(qpsk_proposals>=4)break;
        }
        // At exact 1, 2 and 3 kHz, the fourth harmonic lands on Nyquist or
        // removed DC. Test only those three narrowband singularities using
        // the shared linear spectrum, then require the native coded decoder.
        for(const double carrier:{1000.,2000.,3000.}) {
            for(const auto mode:{Mode::qpsk31,Mode::qpsk63,Mode::qpsk125}) {
                const double r=baud(mode);
                const double adjacent=.5*(band(carrier-2*r,r/2)+band(carrier+2*r,r/2));
                if(centered(carrier,r)&&band(carrier,r)>3*std::max(noise,adjacent))add(mode,carrier);
            }
        }
        unsigned cw=0;
        std::vector<std::size_t> peaks;
        for(std::size_t i=32;i+2<power.size()-32;++i)
            if(power[i]>noise*30&&power[i]>power[i-1]&&power[i]>=power[i+1])peaks.push_back(i);
        std::sort(peaks.begin(),peaks.end(),[&](auto a,auto b){return power[a]>power[b];});
        for(auto index:peaks) {
            if(++cw>8)break;
            const double carrier=interpolated(power,index)*bin_hz;
            const double doubled=std::min(2*carrier,8000-2*carrier);
            const auto square_bin=static_cast<std::size_t>(std::clamp(std::lround(doubled/bin_hz),0l,static_cast<long>(square_power.size()-1)));
            bool modulated=false;
            for(const auto& track:tracks)if(psk(track->config.mode)&&(track->preamble||track->admitted)&&std::abs(track->config.carrier_hz-carrier)<baud(track->config.mode)) {modulated=true;break;}
            // A strong out-of-band signal (often microphone rumble) can
            // dominate the mean of the squared spectrum. CW also has a
            // direct line. Test its concentration locally, without
            // requiring the much weaker second harmonic to clear that mean.
            const bool local=sum_band(carrier,40)>.70*sum_band(carrier,250);
            if(!modulated&&(square_power[square_bin]>qmean*8||local)) {
                const bool narrow=band(carrier,6)>3*band(carrier,60);
                if(auto evidence=cw_evidence(carrier,narrow)) {
                    // A diffuse carrier can have a different strongest bin
                    // in every window. Keep its energy in one receiver. Do
                    // not average separate narrow stations or hopping tones.
                    if(evidence->needs_timing&&local&&sum_band(carrier,6)<.75*sum_band(carrier,55)) {
                        const auto center=centroid(carrier,60);
                        if(sum_band(center,55)>.85*sum_band(center,200)) {
                            if(auto* track=existing(Mode::morse,center,30)) {
                                track->last_energy=samples;
                                continue;
                            }
                            // Keep sub-bin phase refinement on a stationary
                            // tone. Keying sidelobes can bias its centroid.
                            if(std::abs(center-evidence->carrier)>bin_hz)evidence->carrier=center;
                        }
                    }
                    bool permitted=true;
                    if(evidence->needs_timing) {
                        // A short dwell of a hopping MFSK signal is coherent
                        // too. Its energy is distributed across a wider band
                        // over this window. Leave those bins to the Walsh
                        // search and bound tentative CW work across hops.
                        if(sum_band(evidence->carrier,40)<.75*sum_band(evidence->carrier,200))permitted=false;
                        unsigned tentative=0;
                        for(const auto& track:tracks)
                            tentative+=track->needs_cw_support&&!track->admitted;
                        if(tentative>=2)permitted=false;
                        // A speculative Walsh trial can span most of the
                        // passband on ordinary microphone noise. Only a
                        // confirmed decoder owns that bandwidth.
                        for(const auto& track:tracks)if(track->admitted&&is_mfsk(track->config.mode)&&
                            std::abs(evidence->carrier-track->config.carrier_hz)<
                                mfsk_bandwidth(track->config.mode)/2.+30)permitted=false;
                        if(permitted&&!corroborated_cw(evidence->carrier))permitted=false;
                    }
                    if(permitted)add(Mode::morse,evidence->carrier,false,evidence->needs_timing);
                }
            }
        }
        // Give PSK/CW their shorter replay horizon before the six-second
        // Walsh trials acquire any remaining decoder capacity.
        discover_mfsk();
        for(auto& track:tracks) {
            if(psk(track->config.mode))track->spectral=centered(track->config.carrier_hz,baud(track->config.mode))&&band(track->config.carrier_hz,baud(track->config.mode))>noise*3;
            if(track->config.mode==Mode::morse&&band(track->config.carrier_hz,8)>noise*3)track->last_energy=samples;
        }
        for(auto it=tracks.begin();it!=tracks.end();) {
            auto& track=**it;
            const bool tentative=psk(track.config.mode)&&!track.preamble&&!track.admitted&&track.pending.empty();
            // At 2 WPM a word lasts 4.2 s in silence and the initial
            // timing decision can need 4.35 s after the last mark.
            const bool cw=track.config.mode==Mode::morse;
            const auto lifetime=is_mfsk(track.config.mode)?history_limit:tentative?sample_rate*3/2:sample_rate*(cw?5:4);
            if(samples-std::max(track.last_energy,track.last_text)>lifetime) {
                publish(track,true);
                if(track.config.mode==Mode::morse&&track.admitted&&track.line_open) {
                    retired_cw.push_back(track.config.carrier_hz);
                    if(retired_cw.size()>SignalBrowser::track_limit)retired_cw.pop_front();
                }
                it=tracks.erase(it);
            }else if(!is_mfsk(track.config.mode)&&!track.admitted&&samples-track.last_text>sample_rate*(cw?30:12)) {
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
SignalBrowser::SignalBrowser(unsigned squelch,Callback callback,TimedCallback timed)
    :impl_(std::make_unique<Impl>(squelch,std::move(callback),std::move(timed))) {}
SignalBrowser::~SignalBrowser()=default;
void SignalBrowser::push(std::span<const float> input) {impl_->push(input);}
void SignalBrowser::flush() {for(auto& track:impl_->tracks)impl_->publish(*track,true);}
void SignalBrowser::reset() {
    impl_->tracks.clear();impl_->history.clear();impl_->samples=impl_->analysed=0;impl_->overflow=false;
    impl_->spectra.clear();impl_->retired_cw.clear();impl_->nearby_cw.clear();
}
std::size_t SignalBrowser::track_count() const {return impl_->tracks.size();}
bool SignalBrowser::overloaded() const {return impl_->overflow;}
}
