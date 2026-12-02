#include "acoustic_ofdm.hpp"
#include "acoustic_ofdm_moving_tracker.hpp"
#include "acoustic_ofdm_short_equalizer.hpp"
#include "moving_ofdm_schedule.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/speculation.h"
#include "search_fft.hpp"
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
using detail::WaveformContext;
using detail::WaveformDomain;
namespace transform=datapump::modem::detail::search_fft;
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
C qam(unsigned order,unsigned label) {
    const unsigned axis=std::countr_zero(order)/2,side=1u<<axis;
    unsigned i=label>>axis,q=label&(side-1);
    for(unsigned s=1;s<axis;s*=2){i^=i>>s;q^=q>>s;}
    const auto scale=std::sqrt(2.*(order-1)/3.);
    return {(2.*i+1-side)/scale,(2.*q+1-side)/scale};
}
C symbol(const Profile& p,const WaveformContext& context,WaveformDomain domain,
         std::uint64_t block,std::size_t bin) {
    return qam(p.constellation,context.label(domain,block,bin,std::countr_zero(p.constellation)));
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
    std::size_t n,memory,radius,first,last,bps,cycle_bits,cycle_intervals,blocks;
    std::vector<std::size_t> data,track,verify,active;
    std::optional<MovingOfdmSchedule> moving;
    explicit Geometry(const Profile& p):n(p.ofdm_fft_size),memory(p.ofdm_receiver_memory_samples),radius(2*memory),
        first(static_cast<std::size_t>(std::ceil(p.ofdm_low_hz*n/p.sample_rate))),
        last(static_cast<std::size_t>(std::floor(p.ofdm_high_hz*n/p.sample_rate))),
        bps(std::countr_zero(p.constellation)),cycle_bits(0),cycle_intervals(fast::cycle_intervals(p)),blocks(0) {
        cycle_bits=cycle_intervals*physical_interval_bits;
        if(MovingOfdmSchedule::matches(p)) {
            moving.emplace(p.channel==Channel::acoustic_short,minimum_preamble_seconds(p),cycle_bits);
            for(auto k=first;k<=last;++k) {
                active.push_back(k);
                if(moving->payload_bin(k))data.push_back(k);
                else verify.push_back(k);
            }
            blocks=moving->cycle_tiles();
            return;
        }
        if(last<=first||last>=n/2||last-first+1<512)throw Error("Acoustic OFDM requires at least 512 active frequency bins");
        const auto stride=std::max<std::size_t>(2,std::min<std::size_t>(p.ofdm_pilot_stride,(last-first+1)/(2*signature_tones+2)));
        for(auto k=first;k<=last;++k) {
            active.push_back(k);
            if((k-first)%stride==0) {
                (((k-first)/stride)%2?verify:track).push_back(k);
            } else data.push_back(k);
        }
        if(verify.size()<signature_tones)throw Error("Acoustic OFDM has insufficient independent marker tones");
        blocks=(cycle_bits+data.size()*bps-1)/(data.size()*bps);
        if(nonce_labels()>data.size())throw Error("OFDM lacks independent physical nonce coordinates");
    }
    std::size_t nonce_labels() const {return (detail::waveform_nonce_bits+bps-1)/bps;}
    std::size_t nonce_bin(std::size_t label) const {return data[label*data.size()/nonce_labels()];}
};
void observe(const SymbolObserver& callback,C value) {if(callback)try{callback(static_cast<std::complex<float>>(value));}catch(...) {}}
std::uint64_t checked_product(std::uint64_t a,std::uint64_t b) {
    if(b&&a>std::numeric_limits<std::uint64_t>::max()/b)throw Error("Acoustic OFDM duration overflow");
    return a*b;
}
std::size_t additional_training_blocks(const Profile& p) {
    const auto length=static_cast<std::uint64_t>(p.ofdm_fft_size);
    const auto required_samples=static_cast<std::uint64_t>(minimum_preamble_seconds(p))*p.sample_rate;
    const auto required_blocks=(required_samples+length-1)/length;
    return required_blocks>p.ofdm_training_blocks?
        static_cast<std::size_t>(required_blocks-p.ofdm_training_blocks):0;
}
}

bool enabled(const Profile& p){return p.acoustic_ofdm;}
double stationary_room_delay_limit_ms(const Profile& p) noexcept {
    // Keep the complete-waveform stationary echo envelope tied to the
    // exercised bulk room geometry. Half the receiver channel support
    // covers either side of a strongest arrival.
    return p.channel==Channel::acoustic&&p.acoustic_ofdm&&p.ofdm_fft_size==32768&&
        p.ofdm_receiver_memory_samples==4096&&p.ofdm_low_hz==500.&&p.ofdm_high_hz==18000.&&
        p.ofdm_pilot_stride==16&&p.constellation==4&&p.ldpc_frame_bits==64800&&
        p.interleave_depth==4&&(p.code_rate==CodeRate::two_thirds||p.code_rate==CodeRate::three_quarters)?40.:0.;
}
std::uint64_t transmission_samples(const Profile& p,std::size_t intervals) {
    validate(p);Geometry g(p);if(!intervals)return 0;
    if(intervals%g.cycle_intervals)throw Error("Acoustic OFDM requires complete fixed coding cycles");
    const auto cycles=intervals/g.cycle_intervals;
    if(g.moving) {
        const auto data=checked_product(cycles,g.blocks);
        const auto framing=g.moving->preamble_tiles()+MovingOfdmSchedule::terminal_tiles;
        if(data>std::numeric_limits<std::uint64_t>::max()-framing)throw Error("Acoustic OFDM duration overflow");
        return checked_product(data+framing,g.n);
    }
    const auto blocks=checked_product(cycles,g.blocks+1)-1;
    const auto preamble=static_cast<std::uint64_t>(acoustic_ofdm::preamble_symbols(p));
    if(blocks>std::numeric_limits<std::uint64_t>::max()-preamble-1)throw Error("Acoustic OFDM duration overflow");
    return checked_product(blocks+preamble+1,g.n);
}
std::size_t interval_symbols(const Profile& p,std::size_t){Geometry g(p);return (g.blocks+g.cycle_intervals-1)/g.cycle_intervals;}
std::size_t preamble_symbols(const Profile& p){
    if(MovingOfdmSchedule::matches(p))
        return MovingOfdmSchedule(p.channel==Channel::acoustic_short,minimum_preamble_seconds(p),0).preamble_tiles();
    return p.ofdm_training_blocks+additional_training_blocks(p)+1;
}
std::size_t pulse_tail_symbols(const Profile&){return 0;}
double occupied_lower(const Profile& p){return std::ceil(p.ofdm_low_hz*p.ofdm_fft_size/p.sample_rate)*p.sample_rate/p.ofdm_fft_size;}
double occupied_upper(const Profile& p){return std::floor(p.ofdm_high_hz*p.ofdm_fft_size/p.sample_rate)*p.sample_rate/p.ofdm_fft_size;}
double gross_bitrate(const Profile& p){Geometry g(p);return static_cast<double>(g.cycle_bits)*p.sample_rate/((g.blocks+!g.moving)*g.n);}

namespace {
constexpr std::size_t transmit_pulse_radius=96;
auto transmit_pulse(const Profile& p) {
    // The symmetric pulse shapes the complete stream, including block
    // joins. The 100 Hz guards leave the edge carriers usable while the
    // Blackman-windowed sinc attenuates skirts farther from the band.
    constexpr auto guard_hz=100.;
    const auto low=(occupied_lower(p)-guard_hz)/p.sample_rate;
    const auto high=(occupied_upper(p)+guard_hz)/p.sample_rate;
    std::array<float,transmit_pulse_radius+1> pulse{};
    pulse[0]=static_cast<float>(2*(high-low));
    for(std::size_t i=1;i<=transmit_pulse_radius;++i) {
        const auto t=static_cast<double>(i);
        const auto angle=pi*t/transmit_pulse_radius;
        const auto taper=.42+.5*std::cos(angle)+.08*std::cos(2*angle);
        pulse[i]=static_cast<float>(taper*(std::sin(2*pi*high*t)-std::sin(2*pi*low*t))/(pi*t));
    }
    return pulse;
}
}

struct Transmitter::Impl {
    using Sample=std::complex<float>;
    static constexpr auto pulse_radius=transmit_pulse_radius;
    Profile p;Geometry g;IntervalReader source;SymbolObserver observer;
    WaveformContext context;
    transform::DoublePlan fft_plan;
    std::unique_ptr<ShortTileTransform> short_transform;
    std::optional<detail::WireNonce> moving_nonce;
    std::array<std::uint8_t,detail::moving_waveform_nonce_bits> moving_nonce_bits{};
    Bytes bits;
    std::vector<Sample> window,next_block;
    std::vector<C> next_data_points;
    const std::array<float,pulse_radius+1> pulse;
    std::size_t position,block_in_cycle=0,terminal_tiles=0;
    std::uint64_t block=0,samples=0;bool done=false,have_cycle=false,refresh=false;
    bool transmitted_cycle=false,terminal_pending=false,terminal_emitted=false;
    bool primed=false,next_ready=false;
    Impl(Profile config,IntervalReader reader,SymbolObserver cb,WaveformContext waveform)
        :p(checked(config)),g(p),source(std::move(reader)),observer(std::move(cb)),
         context(std::move(waveform)),fft_plan(g.moving?1:g.n),bits(g.cycle_bits),
         window(g.n+2*pulse_radius),next_block(g.n),pulse(transmit_pulse(p)),position(g.n) {
        validate(p);if(!source)throw Error("Missing acoustic OFDM source");
        if(g.moving) {
            short_transform=std::make_unique<ShortTileTransform>();
            moving_nonce=context.transmit_nonce();
            detail::encode_waveform_nonce(*moving_nonce,moving_nonce_bits);
        }
        if(observer)next_data_points.reserve(g.data.size());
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
        have_cycle=true;transmitted_cycle=true;block_in_cycle=0;refresh=block>=acoustic_ofdm::preamble_symbols(p);return true;
    }
    void fill_moving_tile(std::span<C> spectrum) {
        const auto& schedule=*g.moving;
        if(terminal_pending) {
            for(const auto k:g.active)spectrum[k]=symbol(p,context,WaveformDomain::terminal,block,k);
            if(++terminal_tiles==MovingOfdmSchedule::terminal_tiles) {
                terminal_pending=false;
                terminal_emitted=true;
            }
            return;
        }
        if(block<schedule.preamble_tiles()) {
            for(const auto k:g.active)spectrum[k]=symbol(p,context,WaveformDomain::opening,block,k);
            if(block>=schedule.bootstrap_origin(0)) {
                for(const auto k:g.data)if(const auto bit=schedule.nonce_bit(block,k)) {
                    const unsigned label=(moving_nonce_bits[*bit]<<1)|moving_nonce_bits[*bit+1];
                    spectrum[k]=qam(p.constellation,label^context.label(WaveformDomain::nonce,block,k,g.bps));
                }
            }
            // The closing bootstrap tiles retain the original context for
            // the nonce solver's right-hand channel training and lookahead.
            if(block+1==schedule.preamble_tiles())context=context.with_nonce(*moving_nonce);
            return;
        }
        if(schedule.training(block_in_cycle)) {
            for(const auto k:g.active)spectrum[k]=symbol(p,context,WaveformDomain::frame,block,k);
        } else {
            for(const auto k:g.active) {
                const auto bit=schedule.cycle_bit(block_in_cycle,k);
                if(bit) {
                    const unsigned label=(bits[*bit]<<1)|bits[*bit+1];
                    spectrum[k]=qam(p.constellation,label^context.label(WaveformDomain::data,block,k,g.bps));
                    if(observer)next_data_points.push_back(spectrum[k]);
                } else {
                    const auto domain=schedule.payload_bin(k)?WaveformDomain::fill:WaveformDomain::timing;
                    spectrum[k]=symbol(p,context,domain,block,k);
                }
            }
        }
        if(++block_in_cycle==g.blocks)have_cycle=false;
    }
    bool next() {
        if(terminal_emitted||(!have_cycle&&!terminal_pending&&!load_cycle()))return false;
        std::vector<C> spectrum(g.n);
        if(g.moving)fill_moving_tile(spectrum);
        else if(terminal_pending) {
            for(const auto k:g.active)spectrum[k]=symbol(p,context,WaveformDomain::terminal,block,k);
            terminal_pending=false;terminal_emitted=true;
        } else if(block<acoustic_ofdm::preamble_symbols(p)-1) {
            for(const auto k:g.active)spectrum[k]=symbol(p,context,WaveformDomain::opening,block,k);
        } else if(block==acoustic_ofdm::preamble_symbols(p)-1) {
            const auto nonce=context.transmit_nonce();
            const auto coded=detail::encode_waveform_nonce(nonce);
            for(const auto k:g.track)spectrum[k]=symbol(p,context,WaveformDomain::timing,block,k);
            for(const auto k:g.verify)spectrum[k]=symbol(p,context,WaveformDomain::timing,block,k);
            for(const auto k:g.data)spectrum[k]=symbol(p,context,WaveformDomain::fill,block,k);
            std::size_t offset=0;
            for(std::size_t i=0;i<g.nonce_labels();++i) {
                const auto bin=g.nonce_bin(i);
                unsigned label=0;
                for(std::size_t j=0;j<g.bps;++j,++offset)
                    label=(label<<1)|(offset<coded.size()?coded[offset]:0U);
                spectrum[bin]=qam(p.constellation,label^context.label(WaveformDomain::nonce,block,bin,g.bps));
            }
            context=context.with_nonce(nonce);
        } else if(refresh) {
            for(const auto k:g.active)spectrum[k]=symbol(p,context,WaveformDomain::frame,block,k);
            refresh=false;
        } else {
            for(const auto k:g.track)spectrum[k]=symbol(p,context,WaveformDomain::timing,block,k);
            for(const auto k:g.verify)spectrum[k]=symbol(p,context,WaveformDomain::timing,block,k);
            auto offset=block_in_cycle*g.data.size()*g.bps;
            for(const auto k:g.data) {
                if(offset>=bits.size()) {
                    spectrum[k]=symbol(p,context,WaveformDomain::fill,block,k);
                    continue;
                }
                unsigned label=0;
                for(unsigned b=0;b<g.bps;++b,++offset)
                    label=(label<<1)|(offset<bits.size()?bits[offset]:0U);
                label^=context.label(WaveformDomain::data,block,k,g.bps);
                spectrum[k]=qam(p.constellation,label);
                if(observer)next_data_points.push_back(spectrum[k]);
            }
            if(++block_in_cycle==g.blocks)have_cycle=false;
        }
        if(block==std::numeric_limits<std::uint64_t>::max())throw Error("Acoustic OFDM block counter exhausted");
        ++block;
        if(short_transform)short_transform->apply(std::span<C,ShortTileTransform::size>(spectrum.data(),g.n),true);
        else transform::fft(spectrum,true,fft_plan);
        // One fixed scale for every block; amplitude/4.5 is nominal RMS.
        const auto scale=2*p.amplitude*g.n/(4.5*std::sqrt(2.*g.active.size()));
        for(std::size_t i=0;i<g.n;++i)next_block[i]=static_cast<Sample>(spectrum[i]*scale);
        return true;
    }
    bool prepare_block() {
        if(!primed) {
            primed=true;
            next_ready=next();
        }
        if(!next_ready) {done=true;return false;}
        // Cache partial neighbors from the actual addressed stream. Fill
        // the boundary beyond the burst locally, without emitting a tail.
        std::copy_n(window.begin()+g.n,pulse_radius,window.begin());
        std::copy(next_block.begin(),next_block.end(),window.begin()+pulse_radius);
        for(const auto point:next_data_points)observe(observer,point);
        next_data_points.clear();
        next_ready=next();
        const auto tail=window.begin()+g.n+pulse_radius;
        if(next_ready)std::copy_n(next_block.begin(),pulse_radius,tail);
        else std::fill_n(tail,pulse_radius,Sample{});
        position=0;
        return true;
    }
    template<class Output>
    static Output project(Sample sample) noexcept {
        if constexpr(std::is_same_v<Output,float>)return sample.real();
        else return sample;
    }
    template<class Output>
    std::size_t read(std::span<Output> out) {
        if(done)return 0;
        std::size_t count=0;
        while(count<out.size()) {
            if(position==g.n&&!prepare_block())break;
            const auto amount=std::min(out.size()-count,g.n-position);
            for(std::size_t i=0;i<amount;++i) {
                const auto center=position+i+pulse_radius;
                auto value=project<Output>(window[center])*pulse[0];
                for(std::size_t j=1;j<=pulse_radius;++j)
                    value+=(project<Output>(window[center-j])+project<Output>(window[center+j]))*pulse[j];
                out[count+i]=value;
            }
            count+=amount;position+=amount;samples+=amount;
        }
        return count;
    }
};

struct Receiver::Impl {
    struct OpeningReference {
        WaveformContext context;
        std::vector<C> spectrum;
        double energy;
    };
    struct BlockFit {
        C gain=1.;
        double delay=0.;
        std::vector<C> response;
    };
    struct MovingReceive {
        ShortBlockEqualizer equalizer;
        MovingOfdmTracker tracker;
        ShortTileTransform transform;
        std::optional<MovingOfdmLock> lock;
        std::array<double,ShortBlockEqualizer::tile_samples+2*ShortBlockEqualizer::receive_radius> anchor_pcm;
        std::array<double,ShortBlockEqualizer::input_tiles*ShortBlockEqualizer::tile_samples+
            2*ShortBlockEqualizer::receive_radius> window_pcm;
        ShortBlockEqualizer::Output equalized;
        std::uint64_t next_tile,next_clock_tile,next_terminal_trial,next_quiet_frame=0;
        std::optional<std::uint64_t> terminal;
        double next_quiet_sample=0.,quiet_ceiling=0.;

        MovingReceive(const Profile& p,const Geometry& g,const WaveformSettings& settings,
                      ShortBlockEqualizer::TransmitPulse pulse,std::stop_token stop)
            :equalizer({g.first,g.last,2*p.amplitude*g.n/(4.5*std::sqrt(2.*g.active.size()))},pulse,stop),
             tracker(p,settings,*g.moving,pulse,equalizer),next_tile(g.moving->preamble_tiles()),
             next_clock_tile(next_tile),next_terminal_trial(next_tile+g.blocks) {}
    };
    Profile p;Geometry g;IntervalSink sink;SymbolObserver observer,input_observer;DiagnosticObserver diagnostic;ModemProgress state;
    WaveformSettings settings;
    const bool track_channel;
    std::optional<WaveformContext> context;
    transform::DoublePlan fft_plan;
    std::size_t equalizer_size;
    std::vector<float> pcm,cycle_soft;std::uint64_t first=0,received=0,next_search=0,block=0;
    std::array<float,physical_interval_bits> first_pending_interval{};
    std::size_t pending_intervals=0;
    std::vector<C> channel,equalizer,moving_reference;
    std::vector<double> variance,impulse,decision_input;
    std::vector<C> decision_waveform;
    std::vector<OpeningReference> opening_references;
    std::size_t opening_window() const {return 3*g.n+32;}
    std::vector<std::size_t> signature,terminal_candidates,terminal_signature;
    bool eof=false,pending=false,locked=false,nonce_pending=true,refresh=false,terminal_seen=false;
    double candidate=0,next_window=0,period=1,quiet_seconds=0,raw_noise=0,quiet_band_energy=0;
    double moving_quiet_ceiling=0.;
    bool matched_transmit_pulse=false;
    std::optional<std::uint64_t> completion_input_tick;
    std::size_t block_in_cycle=0,soft_count=0;
    std::unique_ptr<MovingReceive> moving;
    Impl(Profile config,IntervalSink target,SymbolObserver cb,SymbolObserver input,
         DiagnosticObserver diag,WaveformSettings waveform,bool tracking,std::stop_token stop)
        :p(checked(config)),g(p),sink(std::move(target)),observer(std::move(cb)),
         input_observer(std::move(input)),diagnostic(std::move(diag)),settings(std::move(waveform)),
         track_channel(tracking),
         fft_plan(g.moving?1:std::max(4*g.n,std::bit_ceil(g.n+2*g.radius))),equalizer_size(std::bit_ceil(g.n+2*g.radius)),
         cycle_soft(g.cycle_bits),channel(g.moving?0:g.n),variance(g.moving?0:g.n,1) {
        validate(p);if(!sink)throw Error("Missing acoustic OFDM sink");
        if(g.moving) {
            moving=std::make_unique<MovingReceive>(p,g,settings,transmit_pulse(p),stop);
            return;
        }
        if(p.frame_marker==FrameMarker::short_word&&
           (p.channel==Channel::acoustic||p.channel==Channel::acoustic_short)) {
            terminal_candidates.reserve(g.active.size()-g.track.size());
            for(const auto bin:g.active)
                if(!std::binary_search(g.track.begin(),g.track.end(),bin))terminal_candidates.push_back(bin);
        }
        block=acoustic_ofdm::preamble_symbols(p)-1;
        next_search=opening_window();
    }
    C known(WaveformDomain domain,std::uint64_t ordinal,std::size_t bin) const {
        return symbol(p,*context,domain,ordinal,bin);
    }
    std::vector<C> opening(const WaveformContext& waveform,std::uint64_t ordinal) const {
        std::vector<C> ref(g.n);
        for(auto k:g.active) {
            ref[k]=symbol(p,waveform,WaveformDomain::opening,ordinal,k);
            ref[g.n-k]=std::conj(ref[k]);
        }
        transform::fft(ref,true,fft_plan);
        return ref;
    }
    void prepare_opening_references(std::uint64_t ordinal,double seconds_ago) {
        auto possibilities=detail::receive_waveforms(p,settings,seconds_ago);
        std::vector<OpeningReference> next;
        next.reserve(possibilities.size());
        for(auto& possibility:possibilities) {
            const auto found=std::ranges::find_if(opening_references,[&](const OpeningReference& cached) {
                return cached.context.epoch()==possibility.epoch();
            });
            if(found!=opening_references.end()) {
                next.push_back(std::move(*found));
                continue;
            }
            auto reference=opening(possibility,ordinal);
            const auto energy=std::transform_reduce(reference.begin(),reference.end(),0.,std::plus<>(),
                [](C v){return std::norm(v);});
            reference.resize(2*g.n);
            transform::fft(reference,false,fft_plan);
            next.push_back({std::move(possibility),std::move(reference),energy});
        }
        opening_references=std::move(next);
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
    std::vector<C> spectrum(double start,double step,bool apply_equalizer=true) const {
        std::vector<C> out(g.n);
        if(!apply_equalizer||equalizer.empty()) {
            for(std::size_t i=0;i<g.n;++i)out[i]=sample_at(start+i*step);
        } else {
            // Retain the center of a zero-padded, overlapped input window.
            // Both neighboring OFDM tiles contribute normally to the physical
            // convolution and never need special transmitted boundary data.
            std::vector<C> window(equalizer_size);
            for(std::size_t i=0;i<g.n+2*g.radius;++i)
                window[i]=sample_at(start+(static_cast<double>(i)-g.radius)*step);
            transform::fft(window,false,fft_plan);
            for(std::size_t i=0;i<window.size();++i)window[i]*=equalizer[i];
            transform::fft(window,true,fft_plan);
            std::copy_n(window.begin()+static_cast<std::ptrdiff_t>(g.radius),g.n,out.begin());
        }
        transform::fft(out,false,fft_plan);
        return out;
    }
    bool adjacent_opening(const WaveformContext& waveform,std::uint64_t ordinal,
                          std::size_t offset,double initial_score) const {
        // Validate one independently addressed opening tile in this same
        // rolling capture window before committing to the longer fit.
        const auto reference=opening(waveform,ordinal);
        const auto reference_energy=std::transform_reduce(reference.begin(),reference.end(),0.,std::plus<>(),
            [](C v){return std::norm(v);});
        const auto radius=static_cast<int>(std::ceil(g.n*.0003))+2;
        const auto required=std::max(.012,std::min(.08,.25*initial_score));
        for(int shift=-radius;shift<=radius;++shift) {
            const auto window=std::span(pcm).subspan(static_cast<std::size_t>(static_cast<std::int64_t>(offset)+shift),g.n);
            double cross=0.,energy=0.;
            for(std::size_t i=0;i<g.n;++i) {
                cross+=window[i]*reference[i].real();
                energy+=window[i]*window[i];
            }
            if(energy>g.n*1e-12&&cross*cross>required*energy*reference_energy)return true;
        }
        return false;
    }
    void search() {
        const auto start=next_search-opening_window();
        if(start<first){next_search=first+opening_window();return;}
        std::vector<C> work(2*g.n);std::vector<double> energy(2*g.n+1);
        for(std::size_t i=0;i<work.size();++i) {
            const auto v=pcm[static_cast<std::size_t>(start+i-first)];work[i]=v;energy[i+1]=energy[i]+v*v;
        }
        if(energy.back()<=2*g.n*1e-12){next_search+=g.n/2;return;}
        transform::fft(work,false,fft_plan);
        // Display-only unsynchronized input bins. The search FFT has twice the
        // modem size, hence 2*k identifies the configured physical frequency.
        if(input_observer)for(std::size_t k=g.first;k<=g.last;k+=std::max<std::size_t>(1,g.active.size()/128))
            observe(input_observer,work[2*k]/static_cast<double>(g.n));
        // Absolute opening addresses include the settling tiles. Their airtime
        // and the current input window locate a bounded set of wall-clock epochs.
        const auto ordinal=acoustic_ofdm::preamble_symbols(p)-1-p.ofdm_training_blocks;
        const auto historical=(received-start-g.n/2+ordinal*g.n)/static_cast<double>(p.sample_rate);
        prepare_opening_references(ordinal,historical);
        std::vector<C> correlation(2*g.n);
        double best=.012;
        for(const auto& reference:opening_references) {
            for(std::size_t i=0;i<work.size();++i)correlation[i]=work[i]*std::conj(reference.spectrum[i]);
            transform::fft(correlation,true,fft_plan);
            auto highest=best;
            std::size_t offset=0;
            for(std::size_t i=0;i<g.n;++i) {
                const auto power=energy[i+g.n]-energy[i];
                if(power<=g.n*1e-12)continue;
                const auto score=std::norm(correlation[i])/(reference.energy*power+1e-30);
                if(score>highest) {highest=score;offset=i;}
            }
            if(highest>best&&adjacent_opening(reference.context,ordinal+1,start+offset+g.n-first,highest)) {
                best=highest;
                double correction=0.;
                if(offset>0&&offset+1<g.n) {
                    const auto left=std::abs(correlation[offset-1]);
                    const auto middle=std::abs(correlation[offset]);
                    const auto right=std::abs(correlation[offset+1]);
                    const auto curvature=left-2*middle+right;
                    if(curvature<0.)correction=std::clamp(.5*(left-right)/curvature,-.5,.5);
                }
                candidate=static_cast<double>(start+offset)+correction-.5*g.memory;
                context=reference.context;
                pending=true;
            }
        }
        next_search+=g.n/2;
    }
    // Known training/pilot coordinates select this timing correction. Held-out
    // signature tones never fit the channel, timing, common phase or gain.
    std::pair<double,C> delay_fit(const std::vector<C>& cross,std::span<const std::size_t> bins,double radius) const {
        auto score=[&](double delay) {C sum=0;for(auto k:bins)sum+=cross[k]*std::polar(1.,2*pi*k*delay/g.n);return sum;};
        const auto subdivisions=radius>8?160:40;
        const auto step=radius/subdivisions;
        std::array<C,321> probe{};
        for(auto k:bins) {
            const auto frequency=2*pi*k/g.n;
            auto contribution=cross[k]*std::polar(1.,-frequency*radius);
            const auto advance=std::polar(1.,frequency*step);
            for(int j=0;j<=2*subdivisions;++j) {
                probe[j]+=contribution;
                contribution*=advance;
            }
        }
        double best=0,power=std::norm(probe[subdivisions]);
        for(int j=-subdivisions;j<=subdivisions;++j) {
            const auto candidate_power=std::norm(probe[j+subdivisions]);
            if(candidate_power>power){power=candidate_power;best=step*j;}
        }
        power=std::norm(score(best));
        const auto left=std::norm(score(best-step)),right=std::norm(score(best+step));
        const auto curvature=left-2*power+right;
        if(curvature< -1e-20)best+=std::clamp(.5*(left-right)/curvature,-1.,1.)*step;
        return {best,score(best)};
    }
    C block_response(const BlockFit& fit,std::size_t k) const {
        if(!fit.response.empty())return fit.response[k];
        return channel[k]*fit.gain*std::polar(1.,-2*pi*k*fit.delay/g.n);
    }
    BlockFit fit_block(std::span<const C> observed,WaveformDomain domain,std::uint64_t ordinal) const {
        BlockFit fit;
        std::vector<C> cross(g.n);
        double previous_power=0.,observed_power=0.;
        if(!track_channel) {
            for(auto k:g.track) {
                const auto expected=channel[k]*known(domain,ordinal,k);
                cross[k]=observed[k]*std::conj(expected);
                previous_power+=std::norm(expected);
            }
            const auto [delay,correlation]=delay_fit(cross,g.track,24.);
            fit.delay=delay;
            fit.gain=previous_power>1e-30?correlation/previous_power:C{};
            return fit;
        }

        // Fit the current raw spectrum. A frozen inverse can amplify an old
        // null after the paths have moved. Only the tracking bank sets the
        // local response, and validation uses different coordinates.
        std::vector<C> pilots;
        pilots.reserve(g.track.size());
        for(auto k:g.track) {
            pilots.push_back(observed[k]/known(domain,ordinal,k));
            if(moving_reference.empty())continue;
            cross[k]=pilots.back()*std::conj(moving_reference[k]);
            previous_power+=std::norm(moving_reference[k]);
            observed_power+=std::norm(pilots.back());
        }
        if(previous_power>1e-30&&observed_power>1e-30) {
            const auto [delay,correlation]=delay_fit(cross,g.track,4.);
            // Only a largely unchanged relative spectrum identifies ADC
            // motion. Changes in multipath still fit the current response.
            if(std::norm(correlation)>.90*previous_power*observed_power)fit.delay=delay;
        }

        fit.response.resize(g.n);
        std::size_t upper=1;
        for(auto k:g.active) {
            while(upper+1<g.track.size()&&g.track[upper]<k)++upper;
            const auto lower=upper-1;
            const auto fraction=double(k-g.track[lower])/(g.track[upper]-g.track[lower]);
            const auto a=pilots[lower],b=pilots[upper];
            if(lower>0&&upper+1<pilots.size()&&fraction<=1.) {
                // The uniformly spaced pilot grid admits a local cubic with
                // four observations. Use the edge secant at either end.
                const auto da=.5*(b-pilots[lower-1]);
                const auto db=.5*(pilots[upper+1]-a);
                fit.response[k]=a+fraction*(da+fraction*(3.*(b-a)-2.*da-db+
                    fraction*(2.*(a-b)+da+db)));
            } else fit.response[k]=a+fraction*(b-a);
        }
        return fit;
    }
    bool gain_is_present(const BlockFit& fit) const {
        const auto gain=std::abs(fit.gain);
        return gain>.1&&gain<10.;
    }
    void track_clock(const BlockFit& fit) {
        const auto correction=.8*fit.delay;
        next_window+=correction;
        period=std::clamp(period+.03*fit.delay/g.n,.999,1.001);
        state.clock_error_ppm=(period-1)*1e6;
        if(track_channel) {
            moving_reference=fit.response;
            for(auto k:g.track)moving_reference[k]*=std::polar(1.,2*pi*k*correction/g.n);
        }
    }
    std::vector<std::size_t> strongest(std::span<const std::size_t> bins,
                                       std::span<const C> response={}) const {
        std::vector<std::size_t> order(bins.begin(),bins.end());
        const auto count=p.frame_marker==FrameMarker::short_word?signature_tones:order.size();
        std::partial_sort(order.begin(),order.begin()+static_cast<std::ptrdiff_t>(count),order.end(),[&](auto a,auto b){
            if(!response.empty())return std::norm(response[a])>std::norm(response[b]);
            return std::norm(channel[a])/variance[a]>std::norm(channel[b])/variance[b];
        });
        order.resize(count);return order;
    }
    void select_tracking_signatures(std::span<const C> response={}) {
        signature=strongest(g.verify,response);
        // Terminal blocks carry a known symbol even on DATA tones. Select
        // the strongest held-out tones before observing a terminal, leaving
        // every timing and gain fit pilot outside the verification bank.
        if(!terminal_candidates.empty())terminal_signature=strongest(terminal_candidates,response);
    }
    bool verify(const std::vector<C>& observed,WaveformDomain domain,std::uint64_t ordinal,
                std::span<const std::size_t> bins,const BlockFit& fit,unsigned max_errors=signature_errors) const {
        unsigned errors=0;double signal=0,residual=0;
        for(auto k:bins) {
            const auto symbol=known(domain,ordinal,k);
            const auto h=block_response(fit,k);
            const auto expected=h*symbol;
            const auto normalized=std::norm(expected)>1e-30?observed[k]/h:C{};
            errors+=(normalized.real()>0)!=(symbol.real()>0);
            errors+=(normalized.imag()>0)!=(symbol.imag()>0);
            signal+=std::norm(expected);residual+=std::norm(observed[k]-expected);
        }
        return errors<=max_errors&&signal>1e-16&&residual<signal;
    }
    double occupied_energy(std::span<const C> observed) const {
        double active_energy=0;
        for(auto k:g.active)active_energy+=std::norm(observed[k]);
        return active_energy;
    }
    bool quiet_signal(const std::vector<C>& observed) const {
        return occupied_energy(observed)<=(track_channel?moving_quiet_ceiling:4*quiet_band_energy);
    }
    double moving_bin_noise(std::span<const C> observed,const BlockFit& fit,
                            WaveformDomain domain,std::uint64_t ordinal) const {
        // Channel interpolation can miss a few held-out tones around a
        // spectral null. Estimate the typical in-band residual power.
        std::vector<double> residual;
        residual.reserve(g.verify.size());
        for(auto k:g.verify)residual.push_back(std::norm(observed[k]-fit.response[k]*known(domain,ordinal,k)));
        const auto median=residual.begin()+static_cast<std::ptrdiff_t>(residual.size()/2);
        std::nth_element(residual.begin(),median,residual.end());
        return std::max(1e-20,*median/std::numbers::ln2);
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
    void report_ready_intervals(std::size_t ready,bool present) {
        while(soft_count<ready) {
            auto part=std::span(cycle_soft).subspan(soft_count*physical_interval_bits,physical_interval_bits);
            if(present) {
                if(std::ranges::none_of(part,[](float v){return v!=0;}))++state.erased_intervals;
                sink(part);++state.intervals;
            } else {
                // Keep the first partial interval and count subsequent erasures.
                if(!pending_intervals)std::ranges::copy(part,first_pending_interval.begin());
                if(pending_intervals==std::numeric_limits<std::size_t>::max())
                    throw Error("Acoustic OFDM pending interval count overflow");
                ++pending_intervals;
            }
            ++soft_count;
        }
    }
    void install_equalizer(std::span<const double> impulse) {
        equalizer.assign(equalizer_size,{});
        std::copy(impulse.begin(),impulse.end(),equalizer.begin());
        transform::fft(equalizer,false,fft_plan);
        const auto noise=raw_noise*g.n;
        double inverse_floor=noise;
        if(matched_transmit_pulse) {
            // The transmit pulse deliberately suppresses frequencies with no
            // desired bins. Their near-null reciprocals ring after overlap
            // truncation. Bound the inverse without changing measured noise.
            double peak=0.;
            for(const auto tone:equalizer)peak=std::max(peak,std::norm(tone));
            inverse_floor=std::max(inverse_floor,.001*peak);
        }
        for(auto& tone:equalizer)tone=std::conj(tone)/(std::norm(tone)+inverse_floor);
        transform::fft(equalizer,true,fft_plan);
        std::fill(equalizer.begin()+static_cast<std::ptrdiff_t>(g.radius+1),
            equalizer.end()-static_cast<std::ptrdiff_t>(g.radius),C{});
        std::vector<C> folded(g.n);
        for(std::size_t j=0;j<=g.radius;++j) {
            folded[j%g.n]+=equalizer[j];
            if(j)folded[(g.n-j%g.n)%g.n]+=equalizer[equalizer.size()-j];
        }
        transform::fft(equalizer,false,fft_plan);
        transform::fft(folded,false,fft_plan);
        std::fill(channel.begin(),channel.end(),C{});
        for(std::size_t j=0;j<impulse.size();++j)channel[j%g.n]+=impulse[j];
        transform::fft(channel,false,fft_plan);
        for(auto k:g.active) {
            channel[k]*=folded[k];
            variance[k]=std::max(noise*std::norm(folded[k]),1e-20);
        }
    }
    double fit_impulse(std::span<const C> waveform,std::span<const double> observed,
                       std::span<double> estimate,unsigned steps) const {
        const auto count=waveform.size();
        std::vector<C> source(4*g.n);
        std::copy(waveform.begin(),waveform.end(),source.begin());
        transform::fft(source,false,fft_plan);
        const auto max_power=std::norm(*std::ranges::max_element(source,{},[](C v){return std::norm(v);}));
        if(max_power<=0.)return std::numeric_limits<double>::infinity();
        std::vector<C> preconditioner(source.size()),work(source.size());
        for(std::size_t k=0;k<source.size();++k)
            preconditioner[k]=std::conj(source[k])/(std::norm(source[k])+.02*max_power);
        double residual=0.;
        for(unsigned iteration=0;iteration<=steps;++iteration) {
            std::fill(work.begin(),work.end(),C{});
            std::copy(estimate.begin(),estimate.end(),work.begin());
            transform::fft(work,false,fft_plan);
            for(std::size_t k=0;k<work.size();++k)work[k]*=source[k];
            transform::fft(work,true,fft_plan);
            std::fill(work.begin(),work.begin()+static_cast<std::ptrdiff_t>(g.memory),C{});
            std::fill(work.begin()+static_cast<std::ptrdiff_t>(count),work.end(),C{});
            residual=0.;
            for(std::size_t i=g.memory;i<count;++i) {
                work[i]=observed[i]-work[i].real();
                residual+=std::norm(work[i]);
            }
            if(iteration==steps)break;
            transform::fft(work,false,fft_plan);
            for(std::size_t k=0;k<work.size();++k)work[k]*=preconditioner[k];
            transform::fft(work,true,fft_plan);
            for(std::size_t i=0;i<estimate.size();++i)estimate[i]+=work[i].real();
        }
        return residual;
    }
    bool fit_channel() {
        // Estimate the linear convolution of arbitrary adjacent tiles. Only
        // observed samples supported by these transmitted tiles fit the model.
        constexpr std::size_t tiles=3;
        matched_transmit_pulse=false;
        const auto start=block-1-tiles;
        const auto capture=candidate+(p.ofdm_training_blocks-1-tiles)*g.n*period;
        const auto count=tiles*g.n;
        std::vector<C> source(count);
        std::vector<double> observed(count);
        for(std::size_t i=0;i<tiles;++i) {
            const auto tile=opening(*context,start+i);
            std::copy(tile.begin(),tile.end(),source.begin()+static_cast<std::ptrdiff_t>(i*g.n));
        }
        // The flat-route model needs an independent estimate of sub-sample
        // arrival timing. Estimate it from the fitting bank before asking the
        // wideband filter to infer a band edge from a fractional impulse.
        const auto dominant=g.memory/2;
        const auto score=[&](double delay) {
            double xx=0.,xy=0.,yy=0.;
            for(std::size_t i=g.memory;i<count;i+=4) {
                const auto x=source[i-dominant].real();
                const auto y=sample_at(capture+(i+delay)*period);
                xx+=x*x;xy+=x*y;yy+=y*y;
            }
            return xy*xy/(xx*yy+1e-30);
        };
        double fraction=0.;
        const bool near_flat=score(0.)>.80;
        if(near_flat) {
            for(const auto step:{.5,.25}) {
                const auto left=score(fraction-step);
                const auto center=score(fraction);
                const auto right=score(fraction+step);
                const auto curvature=left-2.*center+right;
                if(curvature<0.)fraction+=std::clamp(.5*(left-right)/curvature,-1.,1.)*step;
            }
        }
        for(std::size_t i=g.memory;i<count;++i)observed[i]=sample_at(capture+(i+fraction)*period);
        auto observed_power=std::inner_product(observed.begin(),observed.end(),observed.begin(),0.);
        if(observed_power<1e-18)return false;
        impulse.assign(g.memory+1,0.);
        double x2=0,xy=0;
        for(std::size_t i=g.memory;i<count;++i) {
            const auto value=source[i-dominant].real();
            x2+=value*value;xy+=value*observed[i];
        }
        if(x2<=0.)return false;
        const auto flat_gain=xy/x2;
        const auto flat_residual=std::max(0.,observed_power-xy*flat_gain);
        impulse[dominant]=flat_gain;
        double residual=flat_residual;
        if(near_flat&&dominant>=transmit_pulse_radius) {
            // Compare two bounded flat-arrival fits on the training bank.
            // An unstructured long impulse fit can confuse the transmitted
            // band edge with a physical echo, especially in a narrow band.
            const auto pulse=transmit_pulse(p);
            double shaped_x2=0.,shaped_xy=0.;
            for(std::size_t i=g.memory;i<count;++i) {
                const auto center=i-dominant;
                auto shaped=source[center].real()*pulse.front();
                for(std::size_t j=1;j<pulse.size();++j)
                    shaped+=(source[center-j].real()+source[center+j].real())*pulse[j];
                shaped_x2+=shaped*shaped;shaped_xy+=shaped*observed[i];
            }
            const auto gain=shaped_x2>0.?shaped_xy/shaped_x2:0.;
            const auto shaped_residual=std::max(0.,observed_power-shaped_xy*gain);
            if(shaped_residual<residual&&shaped_residual<.01*observed_power) {
                impulse[dominant]=gain*pulse.front();
                for(std::size_t j=1;j<pulse.size();++j)
                    impulse[dominant-j]=impulse[dominant+j]=gain*pulse[j];
                residual=shaped_residual;
                matched_transmit_pulse=true;
            }
        }
        if(residual<.01*observed_power)candidate+=fraction*period;
        else {
            if(fraction!=0.) {
                for(std::size_t i=g.memory;i<count;++i)observed[i]=sample_at(capture+i*period);
                observed_power=std::inner_product(observed.begin(),observed.end(),observed.begin(),0.);
                impulse[dominant]=0.;
            }
            residual=fit_impulse(source,observed,impulse,12);
        }
        // The fit includes the entire sampled noise band. Its residual can
        // legitimately dominate a narrow OFDM signal, whose admission is
        // scored independently on the occupied tones in the final opener.
        if(!std::isfinite(residual)||residual>=observed_power)return false;
        raw_noise=std::max(residual/(count-g.memory),observed_power*1e-10/(count-g.memory));
        install_equalizer(impulse);
        return true;
    }
    void clear_decision_history() {
        decision_waveform.clear();
        decision_input.clear();
    }
    void track_echo(std::vector<C>& symbols,double delay,C gain) {
        // The pilot gate only maintains timing/presence. These channel updates
        // use ordinary sliced ciphertext. A poor EVM or a gap discards their
        // bounded fitting span, and a third tile independently scores changes.
        for(auto k:g.active) {
            const auto h=channel[k]*gain*std::polar(1.,-2*pi*k*delay/g.n);
            if(std::norm(h)<1e-16)return clear_decision_history();
            std::array<double,22> llr{};
            const auto index=square_qam_soft_demodulate(p.constellation,symbols[k]/h,std::span(llr).first(g.bps));
            symbols[k]=qam(p.constellation,index);
            symbols[g.n-k]=std::conj(symbols[k]);
        }
        transform::fft(symbols,true,fft_plan);
        decision_waveform.insert(decision_waveform.end(),symbols.begin(),symbols.end());
        for(std::size_t i=0;i<g.n;++i)decision_input.push_back(sample_at(next_window+delay+i*period));
        if(decision_input.size()<3*g.n)return;
        auto updated=impulse;
        const auto fitting_waveform=std::span(decision_waveform).first(2*g.n);
        const auto fitting_observations=std::span(decision_input).first(2*g.n);
        const auto training_error=fit_impulse(fitting_waveform,fitting_observations,updated,3);
        if(std::isfinite(training_error)) {
            std::vector<C> x(4*g.n);
            std::copy(decision_waveform.begin(),decision_waveform.end(),x.begin());
            transform::fft(x,false,fft_plan);
            const auto prediction_error=[&](std::span<const double> h) {
                std::vector<C> y(x.size());
                std::copy(h.begin(),h.end(),y.begin());
                transform::fft(y,false,fft_plan);
                for(std::size_t k=0;k<y.size();++k)y[k]*=x[k];
                transform::fft(y,true,fft_plan);
                double residual=0;
                for(std::size_t i=2*g.n;i<3*g.n;++i) {
                    const auto error=decision_input[i]-y[i].real();
                    residual+=error*error;
                }
                return residual;
            };
            for(std::size_t i=0;i<updated.size();++i)
                updated[i]=.65*impulse[i]+.35*updated[i];
            if(prediction_error(updated)<.9*prediction_error(impulse)) {
                impulse=std::move(updated);
                install_equalizer(impulse);
                select_tracking_signatures();
            }
        }
        clear_decision_history();
    }
    bool fit_clock() {
        const auto first_ordinal=block-p.ofdm_training_blocks;
        const auto strongest_arrival=candidate+.5*g.memory;
        auto anchor=spectrum(strongest_arrival,1.,false);
        for(auto k:g.active)anchor[k]/=known(WaveformDomain::opening,first_ordinal,k);
        std::vector<C> cross(g.n);
        double xx=0,xy=0;
        for(std::size_t i=1;i<p.ofdm_training_blocks-1;++i) {
            auto current=spectrum(strongest_arrival+i*g.n,1.,false);
            for(auto k:g.active)
                cross[k]=current[k]/known(WaveformDomain::opening,first_ordinal+i,k)*std::conj(anchor[k]);
            const auto elapsed=static_cast<double>(i*g.n);
            const auto [delay,peak]=delay_fit(cross,g.active,4.+elapsed*.00013);
            if(!std::isfinite(delay)||std::abs(peak)<1e-20)return false;
            xx+=elapsed*elapsed;
            xy+=elapsed*delay;
        }
        const auto velocity=xy/xx;
        if(!std::isfinite(velocity)||std::abs(velocity)>.0003)return false;
        period=1.+velocity;
        // Correlation against a nominal-rate tile measures its center.
        // Shift the alignment back to the physical first sample of the tile.
        candidate-=.5*(g.n-1)*velocity;
        return true;
    }
    void reject_opening() {
        locked=false;pending=false;
        context.reset();
        moving_reference.clear();
        next_search=received+opening_window();
    }
    void calibrate_quiet(double start,C gain,double delay) {
        // Predict the raw held-out tile from the last known opening boundary
        // and the fitted linear channel. Strong noise outside the occupied
        // frequencies must not inflate the physical absence threshold.
        std::vector<C> reference(4*g.n),prediction(4*g.n);
        const auto previous=opening(*context,block-2);
        const auto current=opening(*context,block-1);
        std::copy(previous.begin(),previous.end(),reference.begin());
        std::copy(current.begin(),current.end(),reference.begin()+static_cast<std::ptrdiff_t>(g.n));
        std::copy(impulse.begin(),impulse.end(),prediction.begin());
        transform::fft(reference,false,fft_plan);
        transform::fft(prediction,false,fft_plan);
        for(std::size_t i=0;i<prediction.size();++i)prediction[i]*=reference[i];
        transform::fft(prediction,true,fft_plan);
        const auto expected=std::span(prediction).subspan(g.n,g.n);
        transform::fft(expected,false,fft_plan);
        const auto observed=spectrum(start,period,false);
        double residual=0.;
        for(auto bin:g.active)
            residual+=std::norm(observed[bin]-expected[bin]*gain*std::polar(1.,-2*pi*bin*delay/g.n));
        quiet_band_energy=std::max(1e-20,std::min(residual,raw_noise*g.n*g.active.size()));
    }
    void observe_opening_symbols(std::span<const C> observed,const BlockFit& fit) const {
        if(!observer)return;
        // A bounded scatter from the measured opening, before confirmation.
        const auto count=std::min<std::size_t>(128,g.data.size());
        for(std::size_t i=0;i<count;++i) {
            const auto k=g.data[i*g.data.size()/count];
            const auto h=block_response(fit,k);
            if(std::norm(h)>1e-30)observe(observer,observed[k]/h);
        }
    }
    void acquire() {
        pending=false;
        if(track_channel) {
            // Short blocks can tolerate the bounded clock error until the
            // per-tile servo has fresh channel observations. A common fit
            // across the opening may be inconsistent while paths are moving.
            period=1.;
            (void)fit_clock();
            const auto verification_start=candidate+(p.ofdm_training_blocks-1)*g.n*period;
            const auto observed=spectrum(verification_start+.5*g.memory*period,period,false);
            const auto fit=fit_block(observed,WaveformDomain::opening,block-1);
            select_tracking_signatures(fit.response);
            observe_opening_symbols(observed,fit);
            if(!verify(observed,WaveformDomain::opening,block-1,signature,fit,
                scaled_marker_errors(signature.size(),signature_errors)))return reject_opening();

            // Estimate raw in-band noise from the independent observation
            // bank; never update the quiet floor from silence or DATA fades.
            raw_noise=moving_bin_noise(observed,fit,WaveformDomain::opening,block-1)/g.n;
            quiet_band_energy=raw_noise*g.n*g.active.size();
            moving_reference=fit.response;
            locked=true;
            next_window=candidate+p.ofdm_training_blocks*g.n*period;
            state.clock_error_ppm=(period-1)*1e6;state.symbols=block;
            return;
        }
        if(!fit_clock()||!fit_channel())return reject_opening();
        auto check=strongest(g.active);
        if(check.size()>signature_tones)check.resize(signature_tones);
        const auto verification_start=candidate+(p.ofdm_training_blocks-1)*g.n*period;
        const auto verification=spectrum(verification_start,period);
        std::vector<bool> held_out(g.n,false);
        for(auto k:check)held_out[k]=true;
        std::vector<std::size_t> calibration;
        calibration.reserve(g.active.size()-check.size());
        std::vector<C> cross(g.n);
        double normalization=0;
        for(auto k:g.active)if(!held_out[k]) {
            calibration.push_back(k);
            const auto predicted=channel[k]*known(WaveformDomain::opening,block-1,k);
            cross[k]=verification[k]*std::conj(predicted);
            normalization+=std::norm(predicted);
        }
        const auto [delay,correlation]=delay_fit(cross,calibration,6.);
        const auto common=normalization>1e-30?correlation/normalization:C{};
        const BlockFit opening_fit{common,delay,{}};
        observe_opening_symbols(verification,opening_fit);
        if(std::abs(common)<=.1||std::abs(common)>=10||
            !verify(verification,WaveformDomain::opening,block-1,check,opening_fit,
                scaled_marker_errors(check.size(),signature_errors)))return reject_opening();
        calibrate_quiet(verification_start,common,delay);
        select_tracking_signatures();
        locked=true;
        next_window=candidate+p.ofdm_training_blocks*g.n*period+delay*.8;
        state.clock_error_ppm=(period-1)*1e6;state.symbols=block;
    }
    void acquire_nonce(const std::vector<C>& observed,bool present,const BlockFit& fit) {
        std::optional<detail::WireNonce> nonce;
        if(present) {
            std::array<float,detail::waveform_nonce_bits> soft{};
            std::array<double,22> metrics{};
            std::size_t offset=0;
            for(std::size_t i=0;i<g.nonce_labels();++i) {
                const auto k=g.nonce_bin(i);
                const auto h=block_response(fit,k);
                const auto power=std::norm(h);
                const auto noise=track_channel?raw_noise*g.n:variance[k];
                const auto mask=context->label(WaveformDomain::nonce,block,k,g.bps);
                std::fill(metrics.begin(),metrics.end(),0.);
                if(power>1e-20)
                    square_qam_soft_demodulate(p.constellation,observed[k]/h,std::span(metrics).first(g.bps));
                for(std::size_t j=0;j<g.bps&&offset<soft.size();++j,++offset) {
                    const auto sign=(mask>>(g.bps-1-j))&1U?-1.:1.;
                    soft[offset]=static_cast<float>(std::clamp(sign*metrics[j]*power/noise,-24.,24.));
                }
            }
            nonce=detail::decode_waveform_nonce(soft);
        }
        if(!nonce)return reject_opening();
        context=context->with_nonce(*nonce);
        opening_references.clear();
        nonce_pending=false;
        state.acquired=true;
        track_clock(fit);
        next_window+=g.n*period;
        ++block;
        ++state.symbols;
    }
    void process_block() {
        if(block==std::numeric_limits<std::uint64_t>::max())throw Error("Acoustic OFDM block counter exhausted");
        auto y=spectrum(next_window+(track_channel?.5*g.memory*period:0.),period,!track_channel);
        const auto domain=refresh?WaveformDomain::frame:WaveformDomain::timing;
        const auto fit=fit_block(y,domain,block);
        const bool present=gain_is_present(fit)&&
            verify(y,domain,block,signature,fit,scaled_marker_errors(signature.size(),continuity_errors));
        if(nonce_pending) {
            acquire_nonce(y,present,fit);
            return;
        }
        if(terminal_seen) {
            // Continue the established physical schedule. Genuine new DATA
            // or frame evidence revokes an old terminal even at low power.
            // Other activity resets consecutive quiet. Keep only the terminal
            // flag and quiet count while observing fresh scheduled tiles.
            if(present) {
                terminal_seen=false;quiet_seconds=0;
            } else {
                const auto absence=spectrum(next_window+g.memory*period,period,false);
                quiet_seconds=quiet_signal(absence)?quiet_seconds+g.n*period/p.sample_rate:0.;
                if(quiet_seconds>=6.) {
                    state.physical_complete=true;pending_intervals=0;
                    completion_input_tick=std::min(received,static_cast<std::uint64_t>(
                        std::ceil(next_window+(g.memory+g.n)*period)));
                    return;
                }
            }
        }
        if(refresh) {
            const auto terminal=fit_block(y,WaveformDomain::terminal,block);
            const auto& end_signature=terminal_signature.empty()?signature:terminal_signature;
            if(gain_is_present(terminal)&&verify(y,WaveformDomain::terminal,block,end_signature,terminal,
                scaled_marker_errors(end_signature.size(),continuity_errors))) {
                // A final block with failed pilots can still contribute
                // erasures, just as before an ordinary refresh.
                commit_pending_intervals();
                terminal_seen=true;quiet_seconds=0;refresh=false;
                if(track_channel) {
                    // A moving opening can overestimate the raw noise. Cap
                    // it by the independent held-out terminal residual and
                    // by a fraction of the observed terminal power. Freeze
                    // this bound before scoring any absence.
                    const auto terminal_noise=moving_bin_noise(y,terminal,WaveformDomain::terminal,block)*g.active.size();
                    moving_quiet_ceiling=std::min({4*quiet_band_energy,4*terminal_noise,.25*occupied_energy(y)});
                }
                track_clock(terminal);
                ++block;next_window+=g.n*period;++state.symbols;return;
            }
        }
        ++state.symbols;
        if(present)commit_pending_intervals();
        if(refresh) {
            clear_decision_history();
            if(present)track_clock(fit);
            refresh=false;++block;next_window+=g.n*period;return;
        }
        const auto& noise_bins=track_channel?g.verify:g.track;
        std::vector<double> pilot_variance;pilot_variance.reserve(noise_bins.size());
        for(auto k:noise_bins) {
            const auto expected=block_response(fit,k)*known(domain,block,k);
            pilot_variance.push_back(std::norm(y[k]-expected));
        }
        double error=0;std::size_t count=0;
        std::array<double,22> metrics{};
        auto offset=block_in_cycle*g.data.size()*g.bps;
        for(auto k:g.data) {
            if(offset>=g.cycle_bits)break;
            const auto h=block_response(fit,k);
            const auto norm=std::norm(h);
            C value=norm>1e-30?y[k]/h:C{};
            observe(input_observer,y[k]);
            if(present)observe(observer,value);
            // Per-bin channel equalization and its noise variance.
            // Deep fades receive small LLRs instead of amplified confidence.
            const auto nearest=static_cast<std::size_t>(std::lower_bound(noise_bins.begin(),noise_bins.end(),k)-noise_bins.begin());
            double local_error=0;std::size_t local_count=0;
            for(auto j=nearest>2?nearest-2:0;j<std::min(noise_bins.size(),nearest+3);++j) {
                local_error+=pilot_variance[j];++local_count;
            }
            // Estimate residual in RECEIVED-bin units before dividing by H.
            // A global post-equalization floor misses noise amplification in
            // deep frequency-selective fades and yields confidently wrong bits.
            const auto input_noise=std::max(track_channel?raw_noise*g.n:variance[k],
                local_error/std::max<std::size_t>(local_count,1));
            const auto nv=input_noise/std::max(norm,1e-30);
            if(diagnostic)try{diagnostic({block,(block-acoustic_ofdm::preamble_symbols(p))/(g.blocks+1)*g.cycle_bits+offset,k,value,nv,norm,state.clock_error_ppm,fit.delay,present});}catch(...){}
            unsigned closest=0;
            if(present&&std::isfinite(value.real())&&std::isfinite(value.imag()))closest=square_qam_soft_demodulate(p.constellation,value,std::span(metrics).first(g.bps));
            error+=std::norm(value-qam(p.constellation,closest));++count;
            const auto mask=context->label(WaveformDomain::data,block,k,g.bps);
            for(std::size_t j=0;j<g.bps&&offset<g.cycle_bits;++j,++offset) {
                const auto polarity=(mask>>(g.bps-1-j))&1U?-1.:1.;
                cycle_soft[offset]=present?static_cast<float>(std::clamp(polarity*metrics[j]/std::max(nv,1e-8),-24.,24.)):0.F;
            }
        }
        if(present) {
            const auto start=std::max(0.,next_window);
            const auto end=next_window+g.n*period;
            if(end>start)
                state.last_present_signal=ReceivedSignalRange{static_cast<std::uint64_t>(std::ceil(start)),
                    static_cast<std::uint64_t>(std::floor(end))};
            state.evm=std::sqrt(error/std::max<std::size_t>(count,1));
            if(track_channel)select_tracking_signatures(fit.response);
            else if(state.evm<.45*std::sqrt(6./(p.constellation-1)))track_echo(y,fit.delay,fit.gain);
            else clear_decision_history();
            // Track slow relative ADC/DAC clock motion using independent pilots.
            track_clock(fit);
        } else clear_decision_history();
        ++block;++block_in_cycle;next_window+=g.n*period;
        // Deliver every full interval as soon as its complete fixed coordinates
        // have arrived, retaining only the incomplete interval/cycle positions.
        const auto ready=std::min(g.cycle_bits,block_in_cycle*g.data.size()*g.bps)/physical_interval_bits;
        report_ready_intervals(ready,present);
        if(block_in_cycle==g.blocks){block_in_cycle=0;soft_count=0;refresh=true;std::fill(cycle_soft.begin(),cycle_soft.end(),0);}
    }
    MovingOfdmCapture moving_capture() const {return {pcm,first};}

    std::optional<ShortBlockEqualizer::Anchor> moving_anchor(std::uint64_t ordinal,WaveformDomain domain) {
        auto& rx=*moving;
        if(!MovingOfdmTracker::align(moving_capture(),*rx.lock,ordinal,rx.anchor_pcm))return {};
        ShortBlockEqualizer::Tile expected{};
        for(const auto k:g.active)expected[k]=symbol(p,rx.lock->waveform,domain,ordinal,k);
        return rx.equalizer.fit_training(rx.anchor_pcm,ordinal*g.n,expected,rx.lock->delays(),rx.lock->real_noise_variance);
    }

    bool moving_fit_window(std::uint64_t ordinal,std::span<const ShortBlockEqualizer::Anchor> anchors) {
        auto& rx=*moving;
        if(!MovingOfdmTracker::align(moving_capture(),*rx.lock,ordinal,rx.window_pcm))return false;
        return rx.equalizer.equalize(rx.window_pcm,ordinal*g.n,rx.lock->delays(),anchors,
            rx.lock->real_noise_variance,rx.equalized);
    }

    double moving_presence(const ShortBlockEqualizer::Tile& tiles,std::uint64_t ordinal,
                           WaveformDomain domain,std::span<const std::size_t> verification) const {
        unsigned errors=0;
        double residual=0.,energy=0.;
        for(const auto bin:verification) {
            const auto expected=symbol(p,moving->lock->waveform,domain,ordinal,bin);
            const auto value=tiles[bin];
            errors+=((value.real()>0.)!=(expected.real()>0.))||((value.imag()>0.)!=(expected.imag()>0.));
            residual+=std::norm(value-expected);
            energy+=std::norm(value);
        }
        if(errors>scaled_marker_errors(verification.size(),continuity_errors)||energy<.01*verification.size())
            return std::numeric_limits<double>::infinity();
        return residual/verification.size();
    }

    double moving_band_energy(double origin,double sample_period) const {
        ShortBlockEqualizer::Tile spectrum;
        for(std::size_t i=0;i<g.n;++i)spectrum[i]=sample_at(origin+i*sample_period);
        moving->transform.apply(spectrum,false);
        return occupied_energy(spectrum);
    }

    bool moving_terminal_bank(std::uint64_t ordinal) {
        auto& rx=*moving;
        constexpr std::array offsets{0U,1U,4U,5U};
        std::array<ShortBlockEqualizer::Anchor,offsets.size()> anchors;
        for(std::size_t i=0;i<offsets.size();++i) {
            const auto anchor=moving_anchor(ordinal+offsets[i],WaveformDomain::terminal);
            if(!anchor)return false;
            anchors[i]=*anchor;
        }
        // The two center words are withheld from every training fit. Both
        // must survive an independent address check before quiet is eligible.
        if(!moving_fit_window(ordinal,anchors))return false;
        for(std::size_t i=0;i<2;++i) {
            const auto held=ordinal+ShortBlockEqualizer::output_first_tile+i;
            if(!std::isfinite(moving_presence(rx.equalized[i],held,WaveformDomain::terminal,g.verify)))return false;
        }
        return true;
    }

    bool moving_verify_terminal(std::uint64_t ordinal) {
        auto& rx=*moving;
        unsigned verified=0;
        double level=0.;
        for(std::size_t bank=0;bank<MovingOfdmSchedule::terminal_banks;++bank) {
            const auto start=ordinal+bank*MovingOfdmSchedule::terminal_bank_tiles;
            if(!moving_terminal_bank(start))continue;
            ++verified;
            level=std::max(level,moving_band_energy(rx.lock->clock.sample(start+2),rx.lock->clock.period));
        }
        if(verified<2)return false;
        rx.terminal=ordinal;
        // Score quiet after the full declared multipath support and one
        // receive-filter halo. This also covers the residual clock and
        // resampling uncertainty at the final data coordinate.
        rx.next_quiet_sample=rx.lock->clock.sample(ordinal+MovingOfdmSchedule::terminal_tiles,
            g.memory+ShortBlockEqualizer::receive_radius+32.);
        rx.next_quiet_frame=ordinal+MovingOfdmSchedule::terminal_tiles;
        rx.quiet_ceiling=std::min(.25*level,4*g.n*g.active.size()*rx.lock->raw_noise_variance);
        return true;
    }

    void moving_data_tile(const ShortBlockEqualizer::Tile& values,std::uint64_t ordinal,bool fitted) {
        auto& rx=*moving;
        const auto cycle_tile=(ordinal-g.moving->preamble_tiles())%g.blocks;
        ++state.symbols;
        // Full frames fit the channel and clock. DATA timing coordinates
        // are independent of that fit and supply physical presence evidence.
        if(g.moving->training(cycle_tile))return;
        const auto domain=WaveformDomain::timing;
        const auto variance=fitted?moving_presence(values,ordinal,domain,g.verify):std::numeric_limits<double>::infinity();
        const bool present=std::isfinite(variance);
        if(present) {
            commit_pending_intervals();
            const auto start=std::max(0.,rx.lock->clock.sample(ordinal));
            const auto end=rx.lock->clock.sample(ordinal+1);
            if(end>start)state.last_present_signal=ReceivedSignalRange{static_cast<std::uint64_t>(std::ceil(start)),
                static_cast<std::uint64_t>(std::floor(end))};
            state.evm=std::sqrt(variance);
        }
        {
            std::array<double,2> metrics;
            std::array<double,ShortBlockEqualizer::tile_samples/2> residual{};
            if(present)for(std::size_t i=0;i<g.verify.size();++i) {
                const auto k=g.verify[i];
                residual[i]=std::norm(values[k]-symbol(p,rx.lock->waveform,domain,ordinal,k));
            }
            for(const auto k:g.data)if(const auto bit=g.moving->cycle_bit(cycle_tile,k)) {
                observe(input_observer,values[k]);
                if(!present)continue;
                observe(observer,values[k]);
                square_qam_soft_demodulate(p.constellation,values[k],metrics);
                const auto mask=rx.lock->waveform.label(WaveformDomain::data,ordinal,k,g.bps);
                // Nearby held tones reveal the noise enhancement of a
                // frequency-selective null without fitting to DATA decisions.
                const auto right=(k-g.first+1)/2;
                const auto begin=right>2?right-2:0;
                const auto end=std::min(right+2,g.verify.size());
                const auto local=std::accumulate(residual.begin()+begin,residual.begin()+end,0.)/(end-begin);
                const auto noise=std::max({local,.25*variance,1e-8});
                for(std::size_t j=0;j<g.bps;++j) {
                    const auto polarity=(mask>>(g.bps-1-j))&1U?-1.:1.;
                    cycle_soft[*bit+j]=static_cast<float>(std::clamp(polarity*metrics[j]/noise,-24.,24.));
                }
                if(diagnostic)try{diagnostic({ordinal,*bit,k,values[k],noise,1.,state.clock_error_ppm,0.,true});}catch(...){}
            }
            const auto complete=(cycle_tile-cycle_tile/MovingOfdmSchedule::cadence)*g.moving->payload_bits_per_tile();
            report_ready_intervals(std::min(complete,g.cycle_bits)/physical_interval_bits,present);
        }
        if(cycle_tile+1==g.blocks){soft_count=0;std::ranges::fill(cycle_soft,0.F);}
    }

    bool moving_solve_next() {
        auto& rx=*moving;
        const auto first_tile=rx.next_tile-ShortBlockEqualizer::output_first_tile;
        const auto limit=first_tile+ShortBlockEqualizer::input_tiles;
        const auto enough=[&](std::uint64_t ordinal) {
            return received>rx.lock->clock.sample(ordinal,ShortBlockEqualizer::receive_radius+32.);
        };
        const auto conditioning_lookahead=rx.lock->stationary?2U:0U;
        if(!enough(limit+1+conditioning_lookahead))return false;
        if(!rx.terminal&&rx.next_terminal_trial<limit) {
            constexpr auto terminal_lookahead=MovingOfdmSchedule::terminal_tiles+
                ShortBlockEqualizer::input_tiles-MovingOfdmSchedule::terminal_bank_tiles;
            if(!enough(rx.next_terminal_trial+terminal_lookahead+conditioning_lookahead))return false;
            if(!moving_verify_terminal(rx.next_terminal_trial))rx.next_terminal_trial+=g.blocks;
        }
        std::array<ShortBlockEqualizer::Anchor,ShortBlockEqualizer::maximum_anchors> anchors;
        std::size_t count=0;
        if(rx.next_tile==g.moving->preamble_tiles()&&rx.lock->last_training.sample>=(first_tile-2)*g.n)
            anchors[count++]=rx.lock->last_training;
        const auto last=limit+1;
        const auto cadence=MovingOfdmSchedule::cadence;
        const auto first_frame=std::max<std::uint64_t>(g.moving->preamble_tiles(),first_tile-first_tile%cadence);
        for(auto tile=first_frame;tile<last;tile+=cadence) {
            const bool terminal=rx.terminal&&tile>=*rx.terminal;
            if(terminal&&tile>=*rx.terminal+MovingOfdmSchedule::terminal_tiles)break;
            if(terminal&&tile!=*rx.terminal)continue; // Keep held-out terminal tile 3 independent.
            const auto domain=terminal?WaveformDomain::terminal:WaveformDomain::frame;
            if(tile>=rx.next_clock_tile&&!terminal) {
                (void)rx.tracker.observe_frame(moving_capture(),*rx.lock,tile,domain,true);
                rx.next_clock_tile=tile+cadence;
            }
            if(const auto value=moving_anchor(tile,domain))anchors[count++]=*value;
        }
        if(rx.terminal&&limit>*rx.terminal+4&&count<anchors.size()) {
            if(const auto anchor=moving_anchor(*rx.terminal+4,WaveformDomain::terminal))anchors[count++]=*anchor;
        }
        const auto fitted=moving_fit_window(first_tile,std::span(anchors).first(count));
        state.clock_error_ppm=(rx.lock->clock.period-1.)*1e6;
        for(std::size_t i=0;i<ShortBlockEqualizer::output_tiles;++i) {
            if(rx.terminal&&rx.next_tile>=*rx.terminal)break;
            moving_data_tile(rx.equalized[i],rx.next_tile,fitted);
            ++rx.next_tile;
        }
        return !rx.terminal||rx.next_tile<*rx.terminal;
    }

    bool moving_continued(std::uint64_t observed) {
        auto& rx=*moving;
        constexpr auto cadence=MovingOfdmSchedule::cadence;
        constexpr auto frame_threshold=.12;
        const auto capture=moving_capture();
        while(observed>=rx.lock->clock.sample(rx.next_quiet_frame+cadence,2048.)) {
            const auto tile=rx.next_quiet_frame;
            rx.next_quiet_frame+=cadence;
            const auto recognized=[&](std::uint64_t ordinal) {
                return rx.tracker.observe_frame(capture,*rx.lock,ordinal,WaveformDomain::frame,false)>=frame_threshold;
            };
            if(!recognized(tile)||!recognized(tile+cadence))continue;
            // Keep the public ordinal after a gap. Older input was already
            // retired, so those fixed slots become erasures before resuming.
            const ShortBlockEqualizer::Tile absent{};
            while(rx.next_tile<tile) {
                moving_data_tile(absent,rx.next_tile,false);
                ++rx.next_tile;
            }
            rx.next_clock_tile=tile;
            const auto offset=tile-g.moving->preamble_tiles();
            rx.next_terminal_trial=tile+g.blocks-offset%g.blocks;
            rx.terminal.reset();
            quiet_seconds=0.;
            return true;
        }
        return false;
    }

    void process_moving() {
        auto& rx=*moving;
        if(!rx.lock) {
            rx.lock=rx.tracker.advance(moving_capture(),[&](C value){observe(observer,value);});
            if(!rx.lock) {discard_audio(rx.tracker.oldest_input_needed());return;}
            state.acquired=true;
        }
        while((!rx.terminal||rx.next_tile<*rx.terminal)&&moving_solve_next()) {}
        const auto period=rx.lock->clock.period;
        if(rx.terminal&&rx.next_tile>=*rx.terminal) {
            commit_pending_intervals();
            while(received>=rx.next_quiet_sample+g.n*period+18.) {
                const auto observed=static_cast<std::uint64_t>(std::floor(rx.next_quiet_sample+g.n*period+18.));
                if(moving_continued(observed))return;
                const auto energy=moving_band_energy(rx.next_quiet_sample,period);
                if(energy<=rx.quiet_ceiling)quiet_seconds+=g.n*period/p.sample_rate;
                else quiet_seconds=0.;
                rx.next_quiet_sample+=g.n*period;
                constexpr auto continuation_lookahead=(MovingOfdmSchedule::cadence+3)*ShortBlockEqualizer::tile_samples;
                if(quiet_seconds>=6.+continuation_lookahead/double(p.sample_rate)) {
                    state.physical_complete=true;
                    completion_input_tick=static_cast<std::uint64_t>(std::ceil(rx.next_quiet_sample));
                    break;
                }
            }
        }
        const auto retain=rx.terminal&&rx.next_tile>=*rx.terminal?
            std::min(rx.next_quiet_sample,rx.lock->clock.sample(rx.next_quiet_frame,-2.*g.n-64.)):
            rx.lock->clock.sample(rx.next_tile, -4.*g.n);
        const auto conditioning_history=rx.lock->stationary?StaticRoomConditioner::halo+512.:0.;
        discard_audio(static_cast<std::uint64_t>(std::max(0.,retain-256.-conditioning_history)));
    }

    void discard_audio(std::uint64_t keep) {
        const auto discard=std::min(keep,received);
        if(discard>first+g.n) {
            pcm.erase(pcm.begin(),pcm.begin()+static_cast<std::ptrdiff_t>(discard-first));
            first=discard;
        }
    }
    void ingest(std::span<const float> values) {
        pcm.insert(pcm.end(),values.begin(),values.end());received+=values.size();
        if(moving){process_moving();return;}
        for(;;) {
            if(state.physical_complete)break;
            if(locked) {
                if(received<next_window+(g.n+g.radius)*period+18)break;
                process_block();
            } else if(pending) {
                if(received<candidate+(p.ofdm_training_blocks*g.n+g.radius)*1.001+20)break;
                acquire();
            } else {
                if(received<next_search)break;
                search();
            }
        }
        const auto keep=locked?std::max(0.,next_window-g.radius*1.001-32):pending?std::max(0.,candidate-g.radius-32):
            std::max(0.,static_cast<double>(next_search-opening_window())-g.memory);
        discard_audio(static_cast<std::uint64_t>(std::min<double>(received,keep)));
    }
    void push(std::span<const float> values) {
        if(eof)throw Error("Acoustic samples supplied after EOF");
        // Interpolation uses signed sample coordinates; preserve room for its
        // tap offsets and floating-point coordinate rounding near the limit.
        const auto limit=static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())-8*g.n;
        if(values.size()>limit||received>limit-values.size())throw Error("Acoustic OFDM sample coordinate overflow");
        for(auto v:values)if(!std::isfinite(v))throw Error("Nonfinite acoustic PCM");
        for(std::size_t offset=0;offset<values.size()&&!state.physical_complete;offset+=g.n/2)
            ingest(values.subspan(offset,std::min<std::size_t>(g.n/2,values.size()-offset)));
    }
};

Transmitter::Transmitter(Profile p,IntervalReader r,SymbolObserver o,WaveformContext context)
    :impl_(std::make_unique<Impl>(p,std::move(r),std::move(o),std::move(context))){}
Transmitter::~Transmitter()=default;
std::size_t Transmitter::read(std::span<float> out){return impl_->read(out);}
std::size_t Transmitter::read_analytic(std::span<std::complex<float>> out){return impl_->read(out);}
bool Transmitter::finished()const{return impl_->done;}
std::uint64_t Transmitter::samples_generated()const{return impl_->samples;}
std::size_t Transmitter::workspace_bytes()const {
    return sizeof(Impl)+impl_->bits.capacity()+
        (impl_->window.capacity()+impl_->next_block.capacity())*sizeof(Impl::Sample)+
        (impl_->g.n+impl_->next_data_points.capacity())*sizeof(C)+impl_->fft_plan.working_bytes()+
        (impl_->short_transform?impl_->short_transform->working_bytes():0);
}
Receiver::Receiver(Profile p,IntervalSink s,SymbolObserver o,SymbolObserver i,
                   DiagnosticObserver d,WaveformSettings settings,bool track_channel,std::stop_token stop)
    :impl_(std::make_unique<Impl>(p,std::move(s),std::move(o),std::move(i),std::move(d),std::move(settings),track_channel,stop)){}
Receiver::~Receiver()=default;
void Receiver::push(std::span<const float> values){impl_->push(values);}
void Receiver::finish(){impl_->eof=true;}
const ModemProgress& Receiver::progress()const{return impl_->state;}
std::optional<std::uint64_t> Receiver::physical_completion_input_tick()const noexcept{return impl_->completion_input_tick;}
std::size_t Receiver::workspace_bytes()const {
    const auto& rx=*impl_;
    if(rx.moving) {
        const auto& moving=*rx.moving;
        return sizeof(Impl)+sizeof(Impl::MovingReceive)+(rx.pcm.capacity()+rx.cycle_soft.capacity())*sizeof(float)+
            moving.equalizer.workspace_bytes()+moving.tracker.workspace_bytes()+MovingOfdmTracker::temporary_workspace_bytes()+
            moving.transform.working_bytes()-ShortTileTransform::size*sizeof(C)+sizeof(StaticRoomConditioner)+
            StaticRoomConditioner::fft_size*sizeof(C)+(StaticRoomConditioner::minimum_training_samples*3+2*rx.g.n)*sizeof(double);
    }
    auto opening_bytes=rx.opening_references.capacity()*sizeof(Impl::OpeningReference);
    for(const auto& reference:rx.opening_references)opening_bytes+=reference.spectrum.capacity()*sizeof(C);
    return sizeof(Impl)+(rx.pcm.capacity()+rx.cycle_soft.capacity())*sizeof(float)+
        (rx.equalizer.capacity()+rx.channel.capacity()+rx.moving_reference.capacity()+rx.decision_waveform.capacity()+
            std::max(15*rx.g.n,rx.equalizer_size+2*rx.g.n))*sizeof(C)+
        (rx.variance.capacity()+rx.impulse.capacity()+rx.decision_input.capacity()+
            rx.g.memory+1+3*rx.g.n)*sizeof(double)+rx.fft_plan.working_bytes()+opening_bytes+
        (rx.terminal_candidates.capacity()+rx.terminal_signature.capacity())*sizeof(std::size_t);
}
}
