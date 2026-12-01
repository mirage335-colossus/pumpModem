#include "acoustic_ofdm.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/speculation.h"
#include "sync_keystream.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <stdexcept>
#include <type_traits>

namespace datapump::fast::acoustic_ofdm {
namespace {
using C=std::complex<double>;
constexpr double pi=std::numbers::pi;
constexpr std::size_t signature_tones=128;
constexpr unsigned signature_errors=16;
// Once acquired, the fixed block/cycle ordinal is already established. Allow
// noisier evidence to maintain it instead of confusing a few bad pilot signs
// with six seconds of silence. This never admits a new training/alignment
// candidate, and verification tones remain excluded from every current fit.
constexpr unsigned continuity_errors=32;
unsigned scaled_marker_errors(std::size_t bins,unsigned reference) {
    const auto scaled=(static_cast<std::uint64_t>(reference)*bins+signature_tones-1)/signature_tones;
    return static_cast<unsigned>(std::max<std::uint64_t>(1,scaled));
}
Profile checked(Profile p) {
    validate(p);if(!p.acoustic_ofdm)throw Error("Acoustic OFDM engine requires its matching profile");return p;
}
void fft(std::span<C> a,bool inverse=false) {
    const auto n=a.size();
    for(std::size_t i=1,j=0;i<n;++i) {
        auto bit=n>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;
        if(i<j)std::swap(a[i],a[j]);
    }
    for(std::size_t length=2;length<=n;length*=2) {
        const auto step=std::polar(1.,(inverse?2:-2)*pi/length);
        for(std::size_t start=0;start<n;start+=length) {
            C w=1.;
            for(std::size_t j=0;j<length/2;++j) {
                const auto u=a[start+j],v=a[start+j+length/2]*w;
                a[start+j]=u+v;a[start+j+length/2]=u-v;w*=step;
            }
        }
        if(length==n)break;
    }
    if(inverse)for(auto& value:a)value/=static_cast<double>(n);
}
std::uint64_t mix(std::uint64_t x) {
    x+=0x9e3779b97f4a7c15ULL;x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;
    x=(x^(x>>27))*0x94d049bb133111ebULL;return x^(x>>31);
}
C qam(unsigned order,unsigned label);
const std::array<std::array<unsigned,2>,11>& unit_radius_indices() {
    static const auto indices=[] {
        std::array<std::array<unsigned,2>,11> result{};
        for(unsigned bits=2;bits<=22;bits+=2) {
            const auto order=1u<<bits,axis_bits=bits/2,dimension=1u<<axis_bits;
            const auto scale=std::sqrt(2.*(order-1)/3.);
            auto nearest=std::numeric_limits<double>::infinity();
            for(unsigned i=0;i<dimension/2;++i) {
                const auto x=(2.*i+1)/scale;
                if(x>=1.)continue;
                const auto target=(std::sqrt(1.-x*x)*scale-1.)/2.;
                const auto center=static_cast<int>(std::clamp(std::lround(target),0L,
                    static_cast<long>(dimension/2-1)));
                for(int adjustment=-1;adjustment<=1;++adjustment) {
                    const auto q=static_cast<unsigned>(std::clamp(center+adjustment,0,
                        static_cast<int>(dimension/2-1)));
                    const auto y=(2.*q+1)/scale;
                    const auto error=std::abs(std::hypot(x,y)-1.);
                    if(error<nearest){nearest=error;result[axis_bits]={i,q};}
                }
            }
        }
        return result;
    }();
    return indices;
}
C sync_symbol(const Profile& p,unsigned quadrant) {
    const auto axis=std::countr_zero(p.constellation)/2;
    const auto side=1u<<axis;
    const auto [i_magnitude_index,q_magnitude_index]=unit_radius_indices()[axis];
    const auto gray_index=[](unsigned index) {
        return index^(index>>1);
    };
    const auto i=(quadrant&1)?side/2+i_magnitude_index:side/2-1-i_magnitude_index;
    const auto q=(quadrant&2)?side/2+q_magnitude_index:side/2-1-q_magnitude_index;
    const auto label=(gray_index(i)<<axis)|gray_index(q);
    return qam(p.constellation,label);
}
C known(const Profile& p,std::size_t bin,std::uint64_t block) {
    const auto& choices=detail::sync_block(block,false);
    return sync_symbol(p,(choices[bin/4]>>(2*(bin%4)))&3U);
}
C terminal_symbol(const Profile& p,std::size_t bin,std::uint64_t block) {
    const auto& choices=detail::sync_block(block,true);
    return sync_symbol(p,(choices[bin/4]>>(2*(bin%4)))&3U);
}
C qam(unsigned order,unsigned label) {
    const unsigned axis=std::countr_zero(order)/2,side=1u<<axis;
    unsigned i=label>>axis,q=label&(side-1);
    for(unsigned s=1;s<axis;s*=2){i^=i>>s;q^=q>>s;}
    const auto scale=std::sqrt(2.*(order-1)/3.);
    return {(2.*i+1-side)/scale,(2.*q+1-side)/scale};
}
double interpolation_weight(double coordinate) {
    constexpr std::size_t resolution=2048;
    static const auto table=[] {
        std::array<double,16*resolution+2> values{};
        for(std::size_t i=0;i<values.size();++i) {
            const auto t=static_cast<double>(i)/resolution;
            values[i]=(i?std::sin(pi*t)/(pi*t):1.)*(.42+.5*std::cos(pi*t/16)+.08*std::cos(2*pi*t/16));
        }
        return values;
    }();
    const auto x=std::abs(coordinate)*resolution;const auto i=static_cast<std::size_t>(x);
    return table[i]+(x-i)*(table[i+1]-table[i]);
}
struct Geometry {
    std::size_t n,cp,length,first,last,bps,cycle_bits,cycle_intervals,blocks;
    std::vector<std::size_t> data,track,verify,active;
    explicit Geometry(const Profile& p):n(p.ofdm_fft_size),cp(p.ofdm_prefix_samples),length(n+cp),
        first(static_cast<std::size_t>(std::ceil(p.ofdm_low_hz*n/p.sample_rate))),
        last(static_cast<std::size_t>(std::floor(p.ofdm_high_hz*n/p.sample_rate))),
        bps(std::countr_zero(p.constellation)),cycle_bits(0),cycle_intervals(fast::cycle_intervals(p)),blocks(0) {
        if(last<=first||last>=n/2||last-first+1<512)throw Error("Acoustic OFDM requires at least 512 active frequency bins");
        const auto stride=std::max<std::size_t>(2,std::min<std::size_t>(p.ofdm_pilot_stride,(last-first+1)/(2*signature_tones+2)));
        for(auto k=first;k<=last;++k) {
            active.push_back(k);
            if((k-first)%stride==0) {
                (((k-first)/stride)%2?verify:track).push_back(k);
            } else data.push_back(k);
        }
        if(verify.size()<signature_tones)throw Error("Acoustic OFDM has insufficient independent marker tones");
        cycle_bits=cycle_intervals*physical_interval_bits;
        blocks=(cycle_bits+data.size()*bps-1)/(data.size()*bps);
    }
};
void observe(const SymbolObserver& callback,C value) {if(callback)try{callback(static_cast<std::complex<float>>(value));}catch(...) {}}
std::uint64_t checked_product(std::uint64_t a,std::uint64_t b) {
    if(b&&a>std::numeric_limits<std::uint64_t>::max()/b)throw Error("Acoustic OFDM duration overflow");
    return a*b;
}
std::size_t additional_training_blocks(const Profile& p) {
    const auto length=static_cast<std::uint64_t>(p.ofdm_fft_size)+p.ofdm_prefix_samples;
    const auto required_samples=static_cast<std::uint64_t>(minimum_preamble_seconds(p))*p.sample_rate;
    const auto required_blocks=(required_samples+length-1)/length;
    return required_blocks>p.ofdm_training_blocks?
        static_cast<std::size_t>(required_blocks-p.ofdm_training_blocks):0;
}
}

bool enabled(const Profile& p){return p.acoustic_ofdm;}
double stationary_room_delay_limit_ms(const Profile& p) noexcept {
    // Keep the complete-waveform stationary echo envelope tied to the
    // exercised bulk room geometry. Half the prefix covers either side of
    // a strongest arrival, with the remaining 2.67 ms for timing and filters.
    return p.channel==Channel::acoustic&&p.acoustic_ofdm&&p.ofdm_fft_size==32768&&
        p.ofdm_prefix_samples==4096&&p.ofdm_low_hz==500.&&p.ofdm_high_hz==18000.&&
        p.ofdm_pilot_stride==16&&p.constellation==4&&p.ldpc_frame_bits==64800&&
        p.interleave_depth==4&&p.code_rate==CodeRate::three_quarters?40.:0.;
}
std::uint64_t transmission_samples(const Profile& p,std::size_t intervals) {
    validate(p);Geometry g(p);if(!intervals)return 0;
    if(intervals%g.cycle_intervals)throw Error("Acoustic OFDM requires complete fixed coding cycles");
    const auto cycles=intervals/g.cycle_intervals;
    const auto blocks=checked_product(cycles,g.blocks+1)-1;
    const auto preamble=static_cast<std::uint64_t>(p.ofdm_training_blocks)+additional_training_blocks(p);
    if(blocks>std::numeric_limits<std::uint64_t>::max()-preamble-1)throw Error("Acoustic OFDM duration overflow");
    return checked_product(blocks+preamble+1,g.length);
}
std::size_t interval_symbols(const Profile& p,std::size_t){Geometry g(p);return (g.blocks+g.cycle_intervals-1)/g.cycle_intervals;}
std::size_t preamble_symbols(const Profile& p){return p.ofdm_training_blocks+additional_training_blocks(p);}
std::size_t pulse_tail_symbols(const Profile&){return 0;}
double occupied_lower(const Profile& p){return std::ceil(p.ofdm_low_hz*p.ofdm_fft_size/p.sample_rate)*p.sample_rate/p.ofdm_fft_size;}
double occupied_upper(const Profile& p){return std::floor(p.ofdm_high_hz*p.ofdm_fft_size/p.sample_rate)*p.sample_rate/p.ofdm_fft_size;}
double gross_bitrate(const Profile& p){Geometry g(p);return static_cast<double>(g.cycle_bits)*p.sample_rate/((g.blocks+1)*g.length);}

struct Transmitter::Impl {
    Profile p;Geometry g;IntervalReader source;SymbolObserver observer;
    Bytes bits;
    std::vector<float> pcm;
    std::vector<std::complex<float>> analytic;
    std::size_t position=0,block_in_cycle=0,warmup_position=0;
    std::uint64_t block=0,samples=0;bool done=false,have_cycle=false,refresh=false;
    bool transmitted_cycle=false,terminal_pending=false,terminal_emitted=false;
    Impl(Profile config,IntervalReader reader,SymbolObserver cb):p(checked(config)),g(p),source(std::move(reader)),observer(std::move(cb)),bits(g.cycle_bits) {
        validate(p);if(!source)throw Error("Missing acoustic OFDM source");
    }
    bool load_cycle() {
        for(std::size_t i=0;i<g.cycle_intervals;++i) {
            auto part=std::span(bits).subspan(i*physical_interval_bits,physical_interval_bits);
            if(!source(part)) {
                if(i)throw Error("Acoustic OFDM source ended within a fixed coding cycle");
                if(transmitted_cycle&&!terminal_emitted) {
                    terminal_pending=true;refresh=true;return true;
                }
                return false;
            }
            if(std::any_of(part.begin(),part.end(),[](auto b){return b>1;}))throw Error("Non-bit acoustic source");
        }
        have_cycle=true;transmitted_cycle=true;block_in_cycle=0;refresh=block>=p.ofdm_training_blocks;return true;
    }
    template<class Sample>
    bool next(std::vector<Sample>& output) {
        if(!have_cycle&&!terminal_pending&&!load_cycle()){done=true;return false;}
        std::vector<C> spectrum(g.n);
        const auto warmup_blocks=additional_training_blocks(p);
        if(terminal_pending) {
            for(const auto k:g.active)spectrum[k]=terminal_symbol(p,k,block);
            terminal_pending=false;terminal_emitted=true;
        } else if(warmup_position<warmup_blocks) {
            // Active, changing known blocks settle the audio chain and avoid
            // presenting the synchronization receiver with a repeated sync
            // signature until its bounded fitting suffix begins.
            for(const auto k:g.active)spectrum[k]=known(p,k,0x7761726dULL+warmup_position);
            ++warmup_position;
        } else {
            if(block<p.ofdm_training_blocks) {
                for(const auto k:g.active)spectrum[k]=known(p,k,block<2?0:block);
            } else if(refresh) {
                for(const auto k:g.active)spectrum[k]=known(p,k,block);
                refresh=false;
            } else {
                for(const auto k:g.track)spectrum[k]=known(p,k,block);
                for(const auto k:g.verify)spectrum[k]=known(p,k,block);
                auto offset=block_in_cycle*g.data.size()*g.bps;
                for(const auto k:g.data) {
                    if(offset>=bits.size()) {
                        // Unused cycle coordinates still need a noise-like waveform;
                        // a bank of identical QAM corners creates a clipping impulse.
                        spectrum[k]=known(p,k,block+0x66696c6cULL);continue;
                    }
                    unsigned label=0;
                    const auto fill=mix(k^mix(block+0x66696c6cULL));
                    for(unsigned b=0;b<g.bps;++b,++offset)label=(label<<1)|(offset<bits.size()?bits[offset]:((fill>>b)&1));
                    spectrum[k]=qam(p.constellation,label);observe(observer,spectrum[k]);
                }
                if(++block_in_cycle==g.blocks)have_cycle=false;
            }
            ++block;
        }
        if constexpr(std::is_same_v<Sample,float>)
            for(const auto k:g.active)spectrum[g.n-k]=std::conj(spectrum[k]);
        fft(spectrum,true);
        // One fixed scale for every block; amplitude/4.5 is nominal RMS.
        const auto scale=p.amplitude*g.n/(4.5*std::sqrt(2.*g.active.size()));
        output.resize(g.length);
        for(std::size_t i=0;i<g.length;++i) {
            const auto value=spectrum[(i+g.n-g.cp)%g.n];
            if constexpr(std::is_same_v<Sample,float>)
                output[i]=static_cast<float>(value.real()*scale);
            else
                // The real path sums conjugate bins. The analytic projection
                // doubles the positive bins to reproduce that same real part.
                output[i]=static_cast<std::complex<float>>(value*(2*scale));
        }
        position=0;return true;
    }
    template<class Sample>
    std::size_t read(std::span<Sample> out,std::vector<Sample>& buffer) {
        if(done)return 0;
        std::size_t count=0;
        while(count<out.size()) {
            if(position==buffer.size()&&!next(buffer))break;
            const auto amount=std::min(out.size()-count,buffer.size()-position);
            std::copy_n(buffer.begin()+static_cast<std::ptrdiff_t>(position),amount,out.begin()+static_cast<std::ptrdiff_t>(count));
            count+=amount;position+=amount;samples+=amount;
        }
        return count;
    }
};

struct Receiver::Impl {
    Profile p;Geometry g;IntervalSink sink;SymbolObserver observer,input_observer;DiagnosticObserver diagnostic;ModemProgress state;
    const bool center_room_echo_window;
    std::vector<float> pcm,cycle_soft;std::uint64_t first=0,received=0,next_search=0,block=0;
    std::array<float,physical_interval_bits> first_pending_interval{};
    std::size_t pending_intervals=0;
    std::vector<C> reference_fft,channel;std::vector<double> variance;
    std::vector<std::size_t> signature,terminal_candidates,terminal_signature;
    bool eof=false,pending=false,locked=false,refresh=false,terminal_seen=false;
    double candidate=0,next_window=0,period=1,quiet_seconds=0,reference_energy=0;
    std::size_t block_in_cycle=0,soft_count=0;
    Impl(Profile config,IntervalSink target,SymbolObserver cb,SymbolObserver input,
         DiagnosticObserver diag,bool center)
        :p(checked(config)),g(p),sink(std::move(target)),observer(std::move(cb)),
         input_observer(std::move(input)),diagnostic(std::move(diag)),center_room_echo_window(center),
         cycle_soft(g.cycle_bits),reference_fft(2*g.n),channel(g.n),variance(g.n,1) {
        validate(p);if(!sink)throw Error("Missing acoustic OFDM sink");
        if(p.frame_marker==FrameMarker::short_word&&
           (p.channel==Channel::acoustic||p.channel==Channel::acoustic_short)) {
            terminal_candidates.reserve(g.active.size()-g.track.size());
            for(const auto bin:g.active)
                if(!std::binary_search(g.track.begin(),g.track.end(),bin))terminal_candidates.push_back(bin);
        }
        block=p.ofdm_training_blocks;
        std::vector<C> ref(g.n);
        for(auto k:g.active){ref[k]=known(p,k,0);ref[g.n-k]=std::conj(ref[k]);}
        fft(ref,true);
        for(std::size_t i=0;i<g.n;++i){reference_fft[i]=ref[i];reference_energy+=std::norm(ref[i]);}
        fft(reference_fft);
        // Capture can begin at any point in the public training sequence, so
        // keep the existing bounded rolling acquisition search active from
        // the first complete window. Its workspace and cadence do not depend
        // on the added AGC-settling duration.
        next_search=2*g.n;
    }
    double sample_at(double time) const {
        // Keep a legal fallback element even for empty storage. Selecting the
        // pointer through the dependency helper avoids relying on a predicted
        // empty-buffer branch; each tap still uses the actual PCM extent.
        static constexpr float silence=0;
        const std::array<const float*,2> sources{&silence,pcm.data()};
        const auto count=pcm.size();
        const auto samples=sources[datapump_index_nospec(count!=0,sources.size())];
        const auto extent=count+static_cast<std::size_t>(count==0);
        const auto center=static_cast<std::int64_t>(std::floor(time));
        double value=0,total=0;
        for(int j=-15;j<=16;++j) {
            const auto index=center+j;
            if(index<static_cast<std::int64_t>(first)||index>=static_cast<std::int64_t>(received))continue;
            const auto t=static_cast<double>(index)-time;
            const auto weight=interpolation_weight(t);
            const auto offset=static_cast<std::uint64_t>(index)-first;
            value+=weight*samples[datapump_index_nospec(static_cast<std::size_t>(offset),extent)];total+=weight;
        }
        return total?value/total:0;
    }
    std::vector<C> spectrum(double start,double step) const {
        std::vector<C> out(g.n);
        for(std::size_t i=0;i<g.n;++i)out[i]=sample_at(start+i*step);
        fft(out);return out;
    }
    void search() {
        const auto start=next_search-2*g.n;
        if(start<first){next_search=first+2*g.n;return;}
        std::vector<C> work(2*g.n);std::vector<double> energy(2*g.n+1);
        for(std::size_t i=0;i<work.size();++i) {
            const auto v=pcm[static_cast<std::size_t>(start+i-first)];work[i]=v;energy[i+1]=energy[i]+v*v;
        }
        fft(work);
        // Display-only unsynchronized input bins. The search FFT has twice the
        // modem size, hence 2*k identifies the configured physical frequency.
        if(input_observer)for(std::size_t k=g.first;k<=g.last;k+=std::max<std::size_t>(1,g.active.size()/128))
            observe(input_observer,work[2*k]/static_cast<double>(g.n));
        for(std::size_t i=0;i<work.size();++i)work[i]*=std::conj(reference_fft[i]);
        fft(work,true);
        double best=0;std::size_t offset=0;
        for(std::size_t i=0;i<g.n;++i) {
            const auto score=std::norm(work[i])/(reference_energy*(energy[i+g.n]-energy[i])+1e-30);
            if(score>best){best=score;offset=i;}
        }
        if(best>.012) {
            // Measured nearby-speaker response has short precursor energy and
            // a long causal tail. Keep one millisecond of precursor allowance
            // instead of wasting a quarter of the cyclic prefix on precursors.
            // Capture may begin within the first cyclic prefix. Do not reject
            // a complete training body merely because its optional precursor
            // allowance precedes the first available sample.
            const auto advance=center_room_echo_window?g.cp*.5:std::min(48.,g.cp*.1);
            candidate=std::max(static_cast<double>(first),static_cast<double>(start+offset)-advance);
            pending=true;
        }
        next_search+=g.n/2;
    }
    // Known training/pilot coordinates select this timing correction. Held-out
    // signature tones never fit the channel, timing, common phase or gain.
    std::pair<double,C> delay_fit(const std::vector<C>& cross,std::span<const std::size_t> bins,double radius) const {
        auto score=[&](double delay) {C sum=0;for(auto k:bins)sum+=cross[k]*std::polar(1.,2*pi*k*delay/g.n);return sum;};
        double best=0;C sum=score(0);double power=std::norm(sum);
        const auto subdivisions=radius>8?160:40;
        for(int j=-subdivisions;j<=subdivisions;++j) {
            const auto d=radius*j/subdivisions;const auto v=score(d);
            if(std::norm(v)>power){power=std::norm(v);best=d;sum=v;}
        }
        const auto step=radius/subdivisions,left=std::norm(score(best-step)),right=std::norm(score(best+step));
        const auto curvature=left-2*power+right;
        if(curvature< -1e-20)best+=std::clamp(.5*(left-right)/curvature,-1.,1.)*step;
        return {best,score(best)};
    }
    std::vector<std::size_t> strongest(std::span<const std::size_t> bins) const {
        std::vector<std::size_t> order(bins.begin(),bins.end());
        const auto reference_power=std::norm(sync_symbol(p,0));
        std::sort(order.begin(),order.end(),[&](auto a,auto b){
            return std::norm(channel[a])/(variance[a]*reference_power)>
                std::norm(channel[b])/(variance[b]*reference_power);
        });
        const auto count=p.frame_marker==FrameMarker::short_word?signature_tones:order.size();
        order.resize(count);return order;
    }
    void select_tracking_signatures() {
        signature=strongest(g.verify);
        // Terminal blocks carry a known symbol even on DATA tones. Select
        // the strongest held-out tones before observing a terminal, leaving
        // every timing and gain fit pilot outside the verification bank.
        if(!terminal_candidates.empty())terminal_signature=strongest(terminal_candidates);
    }
    bool verify(const std::vector<C>& observed,std::uint64_t ordinal,std::span<const std::size_t> bins,C gain=1.,double delay=0,unsigned max_errors=signature_errors,bool terminal=false) const {
        unsigned errors=0;double signal=0,residual=0;
        for(auto k:bins) {
            const auto symbol=terminal?terminal_symbol(p,k,ordinal):known(p,k,ordinal);
            const auto expected=channel[k]*symbol*gain*std::polar(1.,-2*pi*k*delay/g.n);
            const auto normalized=std::norm(expected)>1e-30?observed[k]/(channel[k]*gain*std::polar(1.,-2*pi*k*delay/g.n)):C{};
            errors+=(normalized.real()>0)!=(symbol.real()>0);
            errors+=(normalized.imag()>0)!=(symbol.imag()>0);
            signal+=std::norm(expected);residual+=std::norm(observed[k]-expected);
        }
        return errors<=max_errors&&signal>1e-16&&residual<signal;
    }
    bool quiet_signal(const std::vector<C>& observed) const {
        double active_energy=0,estimated_noise=0;
        const auto reference_power=std::norm(sync_symbol(p,0));
        for(auto k:g.active) {
            active_energy+=std::norm(observed[k]);
            // Training variance is measured after dividing by the known QAM
            // point. Convert it back to received-bin energy before scoring
            // physical absence.
            estimated_noise+=variance[k]*reference_power;
        }
        return active_energy<=4*estimated_noise;
    }
    void commit_pending_intervals() {
        if(!pending_intervals)return;
        if(std::ranges::none_of(first_pending_interval,[](float v){return v!=0;}))++state.erased_intervals;
        sink(first_pending_interval);++state.intervals;
        static constexpr std::array<float,physical_interval_bits> erased{};
        for(std::size_t i=1;i<pending_intervals;++i) {
            sink(erased);++state.intervals;++state.erased_intervals;
        }
        pending_intervals=0;
    }
    void acquire() {
        auto a=spectrum(candidate,1.),b=spectrum(candidate+g.length,1.);
        std::vector<C> cross(g.n);
        for(auto k:g.active)cross[k]=b[k]*std::conj(a[k]);
        const auto [delay,unused]=delay_fit(cross,g.active,8.);(void)unused;
        period=std::clamp(1+delay/g.length,.999,1.001);
        // Independent phases expose channel memory and nonlinear residual that
        // two identical training waveforms can accidentally fit away.
        // Use the last fitting block as the amplitude/timing reference so
        // startup gain settling does not anchor reception to its weakest part.
        // The final training block remains independent of this estimate.
        auto anchor=spectrum(candidate+(p.ofdm_training_blocks-2)*g.length*period,period);
        for(auto k:g.active)anchor[k]/=known(p,k,p.ofdm_training_blocks-2);
        std::vector<C> sum(g.n);
        std::vector<double> squared(g.n),raw_variance(g.n);
        const auto count=p.ofdm_training_blocks-3;
        double weight_sum=0;
        for(std::size_t ordinal=2;ordinal<p.ofdm_training_blocks-1;++ordinal) {
            auto current=spectrum(candidate+ordinal*g.length*period,period);
            for(auto k:g.active)current[k]/=known(p,k,ordinal);
            double residual_delay=0;C common=1.;
            if(ordinal!=p.ofdm_training_blocks-2) {
                double power=0;
                for(auto k:g.active){cross[k]=current[k]*std::conj(anchor[k]);power+=std::norm(anchor[k]);}
                const auto fitted=delay_fit(cross,g.active,6.);residual_delay=fitted.first;
                if(power>1e-30&&std::abs(fitted.second)>1e-20)common=fitted.second/power;
            }
            // Dividing by a gain g multiplies stationary additive input-noise
            // variance by 1/|g|^2. Inverse-variance weighting prevents the weak
            // early blocks from dominating the channel estimate after settling.
            const auto weight=std::norm(common);weight_sum+=weight;
            for(auto k:g.active) {
                const auto aligned=current[k]*std::polar(1.,2*pi*k*residual_delay/g.n)/common;
                sum[k]+=weight*aligned;squared[k]+=weight*std::norm(aligned);
            }
        }
        for(auto k:g.active) {
            channel[k]=sum[k]/weight_sum;
            // Weighted residual/(count-1) estimates input-noise variance in
            // the reference block's units. The fitted-mean uncertainty is
            // noise/weight_sum; prediction adds both uncertainties. Do not
            // treat this whole predictive variance as channel-state variance.
            raw_variance[k]=std::max(0.,squared[k]-weight_sum*std::norm(channel[k]))/(count-1)*(1+1./weight_sum);
        }
        for(auto k:g.active) {
            double sum=0;std::size_t count=0;
            for(auto j=std::max(g.first,k>8?k-8:0);j<=std::min(g.last,k+8);++j){sum+=raw_variance[j];++count;}
            variance[k]=std::max(sum/count,std::norm(channel[k])*1e-6+1e-18);
        }
        auto check=strongest(g.active);
        // Startup estimation needs calibration coordinates outside the
        // acquisition marker regardless of the ongoing marker policy.
        if(check.size()>signature_tones)check.resize(signature_tones);
        auto verification=spectrum(candidate+(p.ofdm_training_blocks-1)*g.length*period,period);
        // Startup gain control or slow timing motion can change the final
        // block relative to the fitting blocks without changing its
        // marker. Fit those common quantities using only the OTHER tones: all
        // 128 marker tones remain held out of channel, gain and timing fitting.
        std::vector<bool> held_out(g.n,false);
        for(auto k:check)held_out[k]=true;
        std::vector<std::size_t> calibration;calibration.reserve(g.active.size()-check.size());
        double normalization=0;
        for(auto k:g.active)if(!held_out[k]) {
            calibration.push_back(k);
            cross[k]=verification[k]*std::conj(channel[k]*known(p,k,p.ofdm_training_blocks-1));
            normalization+=std::norm(channel[k]*known(p,k,p.ofdm_training_blocks-1));
        }
        const auto [final_delay,correlation]=delay_fit(cross,calibration,6.);
        const auto common=normalization>1e-30?correlation/normalization:C{};
        if(std::abs(common)<=.1||std::abs(common)>=10||
            !verify(verification,p.ofdm_training_blocks-1,check,common,final_delay,
                scaled_marker_errors(check.size(),signature_errors))){pending=false;return;}
        select_tracking_signatures();locked=true;pending=false;state.acquired=true;
        next_window=candidate+p.ofdm_training_blocks*g.length*period+final_delay*.8;
        state.clock_error_ppm=(period-1)*1e6;state.symbols=fast::preamble_symbols(p);
    }
    void process_block() {
        auto y=spectrum(next_window,period);std::vector<C> cross(g.n);
        double normalization=0;
        for(auto k:g.track) {
            const auto expected=channel[k]*known(p,k,block);
            cross[k]=y[k]*std::conj(expected);normalization+=std::norm(expected);
        }
        // A brief disturbance can leave the old +/-6-sample search behind the
        // true window. Search half a millisecond while retaining its 0.15-sample
        // spacing; only independent verification permits this fit to advance
        // timing, refresh the channel or deliver data at the existing ordinal.
        const auto [delay,correlation]=delay_fit(cross,g.track,24.);
        const auto common=normalization>1e-30?correlation/normalization:C{};
        const bool present=std::abs(common)>.1&&std::abs(common)<10&&
            verify(y,block,signature,common,delay,scaled_marker_errors(signature.size(),continuity_errors));
        bool terminal_marker=false;
        double terminal_delay=0;C terminal_gain{};
        if(refresh) {
            double terminal_normalization=0;
            for(auto k:g.track) {
                cross[k]=y[k]*std::conj(channel[k]*terminal_symbol(p,k,block));
                terminal_normalization+=std::norm(channel[k]*terminal_symbol(p,k,block));
            }
            const auto fit=delay_fit(cross,g.track,24.);
            terminal_delay=fit.first;
            terminal_gain=terminal_normalization>1e-30?fit.second/terminal_normalization:C{};
            const auto& end_signature=terminal_signature.empty()?signature:terminal_signature;
            terminal_marker=std::abs(terminal_gain)>.1&&std::abs(terminal_gain)<10&&
                verify(y,block,end_signature,terminal_gain,terminal_delay,
                    scaled_marker_errors(end_signature.size(),continuity_errors),true);
        }
        if(terminal_marker) {
            // The verified terminal establishes the end of the fixed DATA
            // schedule. A final block with failed pilots can still contribute
            // erasures to FEC, just as it would before an ordinary refresh.
            commit_pending_intervals();
            terminal_seen=true;quiet_seconds=0;refresh=false;
            next_window+=terminal_delay*.8;period=std::clamp(period+.03*terminal_delay/g.length,.999,1.001);
            ++block;next_window+=g.length*period;++state.symbols;return;
        }
        ++state.symbols;
        if(terminal_seen) {
            if(quiet_signal(y))quiet_seconds+=g.length*period/p.sample_rate;
            else {terminal_seen=false;quiet_seconds=0;}
            if(terminal_seen&&quiet_seconds>=6) {
                state.physical_complete=true;pending_intervals=0;return;
            }
        }
        if(present)commit_pending_intervals();
        std::vector<double> pilot_variance;pilot_variance.reserve(g.track.size());
        for(auto k:g.track) {
            const auto expected=channel[k]*known(p,k,block)*common*std::polar(1.,-2*pi*k*delay/g.n);
            pilot_variance.push_back(std::norm(y[k]-expected));
        }
        if(refresh) {
            // Full-band known symbols refresh frequency-selective response.
            // Presence was independently checked against the PREVIOUS channel;
            // fitting this block cannot make its own marker pass.
            if(present) {
                // A single noisy refresh must not replace the averaged estimate.
                // Align the prior gain before combining independently phased blocks.
                for(auto k:g.active)channel[k]=.75*channel[k]*common+
                    .25*y[k]*std::polar(1.,2*pi*k*delay/g.n)/known(p,k,block);
                select_tracking_signatures();
                next_window+=delay*.8;period=std::clamp(period+.03*delay/g.length,.999,1.001);
                state.clock_error_ppm=(period-1)*1e6;
            }
            refresh=false;++block;next_window+=g.length*period;return;
        }
        double error=0;std::size_t count=0;
        std::array<double,22> metrics{};
        auto offset=block_in_cycle*g.data.size()*g.bps;
        for(auto k:g.data) {
            if(offset>=g.cycle_bits)break;
            const auto h=channel[k]*common*std::polar(1.,-2*pi*k*delay/g.n);
            const auto norm=std::norm(h);
            C value=norm>1e-30?y[k]/h:C{};
            observe(input_observer,y[k]);
            if(present)observe(observer,value);
            // Per-bin channel equalization and its noise variance.
            // Deep fades receive small LLRs instead of amplified confidence.
            const auto nearest=static_cast<std::size_t>(std::lower_bound(g.track.begin(),g.track.end(),k)-g.track.begin());
            double local_error=0;std::size_t local_count=0;
            for(auto j=nearest>2?nearest-2:0;j<std::min(g.track.size(),nearest+3);++j) {
                local_error+=pilot_variance[j];++local_count;
            }
            // Estimate residual in RECEIVED-bin units before dividing by H.
            // A global post-equalization floor misses noise amplification in
            // deep frequency-selective fades and yields confidently wrong bits.
            const auto reference_power=std::norm(sync_symbol(p,0));
            const auto input_noise=std::max(variance[k]*std::norm(common)*reference_power,
                local_error/std::max<std::size_t>(local_count,1));
            const auto nv=input_noise/std::max(norm,1e-30);
            if(diagnostic)try{diagnostic({block,(block-p.ofdm_training_blocks)/(g.blocks+1)*g.cycle_bits+offset,k,value,nv,norm,state.clock_error_ppm,delay,present});}catch(...){}
            unsigned closest=0;
            if(present&&std::isfinite(value.real())&&std::isfinite(value.imag()))closest=square_qam_soft_demodulate(p.constellation,value,std::span(metrics).first(g.bps));
            error+=std::norm(value-qam(p.constellation,closest));++count;
            for(std::size_t j=0;j<g.bps&&offset<g.cycle_bits;++j,++offset)
                cycle_soft[offset]=present?static_cast<float>(std::clamp(metrics[j]/std::max(nv,1e-8),-24.,24.)):0.F;
        }
        if(present) {
            const auto start=std::max(0.,next_window);
            const auto end=next_window+g.n*period;
            if(end>start)
                state.last_present_signal=ReceivedSignalRange{static_cast<std::uint64_t>(std::ceil(start)),
                    static_cast<std::uint64_t>(std::floor(end))};
            state.evm=std::sqrt(error/std::max<std::size_t>(count,1));
            // Track slow relative ADC/DAC clock motion using independent pilots.
            next_window+=delay*.8;period=std::clamp(period+.03*delay/g.length,.999,1.001);
            state.clock_error_ppm=(period-1)*1e6;
        }
        ++block;++block_in_cycle;next_window+=g.length*period;
        // Deliver every full interval as soon as its complete fixed coordinates
        // have arrived, retaining only the incomplete interval/cycle positions.
        const auto ready=std::min(g.cycle_bits,block_in_cycle*g.data.size()*g.bps)/physical_interval_bits;
        while(soft_count<ready) {
            auto part=std::span(cycle_soft).subspan(soft_count*physical_interval_bits,physical_interval_bits);
            if(present) {
                if(std::none_of(part.begin(),part.end(),[](float v){return v!=0;}))++state.erased_intervals;
                sink(part);++state.intervals;
            } else {
                // At most the first pending interval still contains a prefix
                // from a previously verified block. Later intervals are zero
                // until verified presence commits the pending positions.
                if(!pending_intervals)std::ranges::copy(part,first_pending_interval.begin());
                if(pending_intervals==std::numeric_limits<std::size_t>::max())
                    throw Error("Acoustic OFDM pending interval count overflow");
                ++pending_intervals;
            }
            ++soft_count;
        }
        if(block_in_cycle==g.blocks){block_in_cycle=0;soft_count=0;refresh=true;std::fill(cycle_soft.begin(),cycle_soft.end(),0);}
    }
    void ingest(std::span<const float> values) {
        pcm.insert(pcm.end(),values.begin(),values.end());received+=values.size();
        for(;;) {
            if(state.physical_complete)break;
            if(locked) {
                if(received<next_window+g.length*period+18)break;
                process_block();
            } else if(pending) {
                if(received<candidate+p.ofdm_training_blocks*g.length*1.001+20)break;
                acquire();
            } else {
                if(received<next_search)break;
                search();
            }
        }
        const auto keep=locked?std::max(0.,next_window-32):pending?std::max(0.,candidate-32):static_cast<double>(next_search-2*g.n);
        const auto discard=static_cast<std::uint64_t>(std::min<double>(received,keep));
        if(discard>first+g.n) {pcm.erase(pcm.begin(),pcm.begin()+static_cast<std::ptrdiff_t>(discard-first));first=discard;}
    }
    void push(std::span<const float> values) {
        if(eof)throw Error("Acoustic samples supplied after EOF");
        // Interpolation uses signed sample coordinates; preserve room for its
        // tap offsets and floating-point coordinate rounding near the limit.
        const auto limit=static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())-8*g.length;
        if(values.size()>limit||received>limit-values.size())throw Error("Acoustic OFDM sample coordinate overflow");
        for(auto v:values)if(!std::isfinite(v))throw Error("Nonfinite acoustic PCM");
        for(std::size_t offset=0;offset<values.size()&&!state.physical_complete;offset+=g.n/2)
            ingest(values.subspan(offset,std::min<std::size_t>(g.n/2,values.size()-offset)));
    }
};

Transmitter::Transmitter(Profile p,IntervalReader r,SymbolObserver o):impl_(std::make_unique<Impl>(p,std::move(r),std::move(o))){}
Transmitter::~Transmitter()=default;
std::size_t Transmitter::read(std::span<float> out){return impl_->read(out,impl_->pcm);}
std::size_t Transmitter::read_analytic(std::span<std::complex<float>> out){return impl_->read(out,impl_->analytic);}
bool Transmitter::finished()const{return impl_->done;}
std::uint64_t Transmitter::samples_generated()const{return impl_->samples;}
std::size_t Transmitter::workspace_bytes()const{return sizeof(Impl)+impl_->bits.capacity()+impl_->pcm.capacity()*sizeof(float)+impl_->analytic.capacity()*sizeof(std::complex<float>)+impl_->g.n*sizeof(C);}
Receiver::Receiver(Profile p,IntervalSink s,SymbolObserver o,SymbolObserver i,
                   DiagnosticObserver d,bool center_room_echo_window)
    :impl_(std::make_unique<Impl>(p,std::move(s),std::move(o),std::move(i),std::move(d),center_room_echo_window)){}
Receiver::~Receiver()=default;
void Receiver::push(std::span<const float> values){impl_->push(values);}
void Receiver::finish(){impl_->eof=true;}
const ModemProgress& Receiver::progress()const{return impl_->state;}
std::size_t Receiver::workspace_bytes()const {
    const auto& rx=*impl_;
    return sizeof(Impl)+(rx.pcm.capacity()+rx.cycle_soft.capacity())*sizeof(float)+
        (rx.reference_fft.capacity()+rx.channel.capacity()+6*rx.g.n)*sizeof(C)+
        rx.variance.capacity()*sizeof(double)+
        (rx.terminal_candidates.capacity()+rx.terminal_signature.capacity())*sizeof(std::size_t);
}
}
