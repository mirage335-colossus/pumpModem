#include "acoustic_ofdm.hpp"
#include "acoustic_ofdm_moving_tracker.hpp"
#include "acoustic_ofdm_short_equalizer.hpp"
#include "completion.hpp"
#include "moving_ofdm_schedule.hpp"
#include "ofdm_grid_lock.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/speculation.h"
#include "search_fft.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iterator>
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
using detail::CompletionWatch;
namespace transform=datapump::modem::detail::search_fft;
constexpr double pi=std::numbers::pi;
constexpr std::size_t signature_tones=short_marker_tones;
constexpr std::size_t long_delay_nonce_tiles=6;
constexpr std::size_t reserve_opening_lead_tiles=4;
constexpr unsigned signature_errors=16;
// The continuity gate can also accept one long-delay opening tile after
// the adjacent correlation checks. Channel fits exclude verification tones.
constexpr unsigned continuity_errors=32;
constexpr unsigned corroboration_errors=48;
constexpr unsigned corroboration_tiles=2;
constexpr unsigned soft_evidence_errors=64;
constexpr double nonce_timing_threshold=80.;
constexpr double long_delay_llr_limit=8.;
unsigned scaled_marker_errors(std::size_t bins,unsigned reference) {
    const auto scaled=(static_cast<std::uint64_t>(reference)*bins+signature_tones-1)/signature_tones;
    return static_cast<unsigned>(std::max<std::uint64_t>(1,scaled));
}
bool staggered_stationary_comb(const Profile& p) {
    return p.channel==Channel::wire||stationary_radio_geometry(p);
}
Profile checked(Profile p) {
    validate(p);if(!p.acoustic_ofdm)throw Error("Acoustic OFDM engine requires its matching profile");return p;
}
bool diversified_stationary_nonce(const Profile& p) {
    return p.acoustic_ofdm&&p.modulation==ModulationFamily::qam&&!p.ofdm_long_delay&&
        (staggered_stationary_comb(p)||((p.channel==Channel::acoustic||p.channel==Channel::acoustic_short)&&
                                    p.constellation==4));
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
    std::size_t wire_labels=0,interleave_step=0,long_delay_group_width=0,nonce_bits;
    bool stationary_nonce_diversity=false;
    std::size_t nonce_parts,data_observations;
    std::vector<std::size_t> data,track,verify,active;
    std::optional<MovingOfdmSchedule> moving;
    explicit Geometry(const Profile& p):n(p.ofdm_fft_size),memory(p.ofdm_receiver_memory_samples),radius(2*memory),
        first(static_cast<std::size_t>(std::ceil(p.ofdm_low_hz*n/p.sample_rate))),
        last(static_cast<std::size_t>(std::floor(p.ofdm_high_hz*n/p.sample_rate))),
        bps(std::countr_zero(p.constellation)),cycle_bits(0),cycle_intervals(fast::cycle_intervals(p)),blocks(0),
        nonce_bits(nonce_wire_bits(p)),stationary_nonce_diversity(diversified_stationary_nonce(p)),
        nonce_parts(short_radio_long_delay(p)?4:(p.ofdm_long_delay&&radio_audio_channel(p.channel)?2:1)),
        data_observations(long_delay_observation_count(p)) {
        cycle_bits=cycle_intervals*physical_interval_bits;
        if(MovingOfdmSchedule::matches(p)) {
            moving.emplace(p,cycle_bits);
            for(auto k=first;k<=last;++k) {
                active.push_back(k);
                if(moving->payload_bin(k))data.push_back(k);
                else verify.push_back(k);
            }
            blocks=moving->cycle_tiles();
            return;
        }
        if(last<=first||last>=n/2||(!short_radio_long_delay(p)&&last-first+1<512))
            throw Error("Acoustic OFDM requires at least 512 active frequency bins");
        const auto stride=std::max<std::size_t>(2,std::min<std::size_t>(p.ofdm_pilot_stride,(last-first+1)/(2*signature_tones+2)));
        for(auto k=first;k<=last;++k) {
            active.push_back(k);
            if(p.ofdm_long_delay) {
                // The pilot comb has an unaliased delay span of N/stride.
                // Keep the independent held tones in the same positions
                // when more of the lattice becomes available for payload.
                if(k%p.ofdm_pilot_stride==0)track.push_back(k);
                else (k%4==1?verify:data).push_back(k);
            } else if(staggered_stationary_comb(p)) {
                const auto pair=(k-first)/(2*stride);
                const auto offset=(k-first)%(2*stride);
                const auto held=first+(2*pair+1)*stride;
                // Keep the uniformly spaced fitting comb. Move each held
                // tone within its half-cell so comb-period aliases disagree
                // on known symbols, without reducing the number of DATA bins.
                if(offset==0)track.push_back(k);
                else if(held<=last&&k==held+std::min(pair%stride,last-held))verify.push_back(k);
                else data.push_back(k);
            } else if((k-first)%stride==0) {
                (((k-first)/stride)%2?verify:track).push_back(k);
            } else data.push_back(k);
        }
        if(verify.size()<(short_radio_long_delay(p)?short_radio_minimum_held_tones:signature_tones))
            throw Error("Acoustic OFDM has insufficient independent marker tones");
        wire_labels=(cycle_bits+bps-1)/bps;
        if(p.ofdm_long_delay) {
            long_delay_group_width=data.size()/data_observations;
            blocks=(wire_labels+long_delay_group_width-1)/long_delay_group_width;
        } else {
            const auto observations=p.ofdm_interleaved?2*wire_labels:wire_labels;
            blocks=(observations+data.size()-1)/data.size();
        }
        if(p.ofdm_interleaved||short_radio_long_delay(p)) {
            // Start near the golden-ratio fraction to avoid a short periodic
            // walk through coded labels. Coprimality makes the map bijective.
            interleave_step=wire_labels*618/1000;
            while(std::gcd(interleave_step,wire_labels)!=1)++interleave_step;
        }
        if(nonce_labels_per_tile()>data.size())throw Error("OFDM lacks independent physical nonce coordinates");
    }
    bool interleaved() const {return interleave_step!=0;}
    std::size_t data_offset(std::size_t tile,std::size_t lane) const {
        if(!interleaved())return (tile*data.size()+lane)*bps;
        if(long_delay_group_width) {
            const auto band=lane/long_delay_group_width;
            if(band>=data_observations)return cycle_bits;
            // Every band carries the same common code with independently
            // addressed symbols. Stagger the intervals to span time fades.
            const auto rotated=(tile+band*blocks/data_observations)%blocks;
            const auto label=rotated*long_delay_group_width+lane%long_delay_group_width;
            if(label>=wire_labels)return cycle_bits;
            return ((std::uint64_t(label)*interleave_step)%wire_labels)*bps;
        }
        const auto count=(2*wire_labels+blocks-1-tile)/blocks;
        const auto before=lane*count/data.size();
        if(before==(lane+1)*count/data.size())return cycle_bits;
        // Equalize occupancy across the passband and cycle, including when
        // the last physical label is partial or some tones carry fresh fill.
        const auto serial=before*blocks+tile;
        // Partners occupy opposite halves of the frequency order. Rotate
        // the second copy by one slot if they would share a time tile.
        const auto shift=blocks>1&&wire_labels%blocks==0;
        const auto label=serial<wire_labels?serial:(serial-wire_labels+shift)%wire_labels;
        return ((std::uint64_t(label)*interleave_step)%wire_labels)*bps;
    }
    std::size_t nonce_labels() const {return (nonce_bits+bps-1)/bps;}
    // SSB divides the 640-bit word across two or four tiles according to
    // the number of available tones. Each set uses new physical masks.
    std::size_t nonce_labels_per_tile() const {return nonce_labels()/nonce_parts;}
    std::size_t nonce_label(std::size_t index,std::size_t tile) const {
        const auto count=nonce_labels_per_tile();
        return index%count+tile%nonce_parts*count;
    }
    // Each observation has its own bin-addressed mask. Reserve at least half
    // the DATA bins for independent fill used by wide timing verification.
    std::size_t nonce_observations() const {
        return !moving&&stationary_nonce_diversity&&nonce_bits==detail::extended_waveform_nonce_bits&&!long_delay_group_width?
            std::max<std::size_t>(1,std::min<std::size_t>(8,data.size()/(2*nonce_labels()))):1;
    }
    std::size_t nonce_bin(std::size_t label,std::size_t tile,std::size_t nominal_tiles) const {
        // Extra observations use the midpoints between the original rotations.
        // Hold each of the original observations at its own frequency offset.
        const auto step=tile<nominal_tiles?2*tile:2*(tile-nominal_tiles)+1;
        const auto rotation=step*data.size()/(2*nominal_tiles);
        return data[(label*data.size()/(nonce_labels_per_tile()*nonce_observations())+rotation)%data.size()];
    }
};
std::size_t nominal_nonce_tiles(const Profile& p) {
    return short_radio_long_delay(p)?2*long_delay_nonce_tiles:(p.ofdm_long_delay?long_delay_nonce_tiles:1);
}
void observe(const SymbolObserver& callback,C value) {if(callback)try{callback(static_cast<std::complex<float>>(value));}catch(...) {}}
std::uint64_t checked_product(std::uint64_t a,std::uint64_t b) {
    if(b&&a>std::numeric_limits<std::uint64_t>::max()/b)throw Error("Acoustic OFDM duration overflow");
    return a*b;
}
std::size_t additional_training_blocks(const Profile& p) {
    const auto length=static_cast<std::uint64_t>(p.ofdm_fft_size);
    const auto required_samples=static_cast<std::uint64_t>(minimum_preamble_seconds(p))*p.sample_rate;
    auto required_blocks=(required_samples+length-1)/length;
    if(uses_fast_acoustic_opening(p)) {
        // Independently verified nonce tiles also exercise the timing servo
        // and settle the hardware before the first data tile.
        required_blocks-=nominal_nonce_tiles(p);
    }
    return required_blocks>p.ofdm_training_blocks?
        static_cast<std::size_t>(required_blocks-p.ofdm_training_blocks):0;
}
std::size_t baseline_preamble_tiles(const Profile& p) {
    return p.ofdm_training_blocks+additional_training_blocks(p)+nominal_nonce_tiles(p);
}
std::size_t first_nonce_tile(const Profile& p) {
    // The compact long-delay opening already counts nonce observations
    // toward the servo preamble. Keep its access to the original time
    // interval and use the reserve for more independently masked evidence.
    const auto preamble=uses_fast_acoustic_opening(p)?baseline_preamble_tiles(p):
        acoustic_ofdm::preamble_symbols(p);
    return preamble-nominal_nonce_tiles(p);
}
}

bool enabled(const Profile& p){return p.acoustic_ofdm;}
std::size_t nonce_wire_bits(const Profile& p) {
    if(MovingOfdmSchedule::matches(p)||(p.ofdm_long_delay&&radio_audio_channel(p.channel)))
        return detail::extended_waveform_nonce_bits;
    if(!p.acoustic_ofdm||p.modulation!=ModulationFamily::qam||
       (!p.ofdm_interleaved&&!diversified_stationary_nonce(p)))return detail::waveform_nonce_bits;
    const auto first=std::ceil(p.ofdm_low_hz*p.ofdm_fft_size/p.sample_rate);
    const auto last=std::floor(p.ofdm_high_hz*p.ofdm_fft_size/p.sample_rate);
    // At least half of the active bins (rounded down) carry DATA because
    // pilot stride is at least two. Use the longer code in one tile.
    const auto minimum_data=std::floor((last-first+1.)/2.);
    const auto bits=std::countr_zero(p.constellation);
    const auto extra_reserve=p.ofdm_interleaved?0:2*signature_tones;
    return minimum_data>=std::ceil(double(detail::extended_waveform_nonce_bits)/bits)+extra_reserve?
        detail::extended_waveform_nonce_bits:detail::waveform_nonce_bits;
}
std::size_t nonce_observation_count(const Profile& p) {
    if(!diversified_stationary_nonce(p)||
       nonce_wire_bits(p)!=detail::extended_waveform_nonce_bits||MovingOfdmSchedule::matches(p))return 1;
    return Geometry(p).nonce_observations();
}
double stationary_room_delay_limit_ms(const Profile& p) noexcept {
    // Keep the complete-waveform stationary echo envelope tied to the
    // exercised bulk room geometry. Half the receiver channel support
    // covers either side of a strongest arrival.
    return waveform_channel(p)==Channel::acoustic&&p.acoustic_ofdm&&p.ofdm_fft_size==32768&&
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
        return MovingOfdmSchedule(p,0).preamble_tiles();
    return static_cast<std::size_t>(with_preamble_reserve(p,baseline_preamble_tiles(p)));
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
    std::optional<detail::WireNonce> stream_nonce;
    std::array<std::uint8_t,detail::extended_waveform_nonce_bits> encoded_nonce{};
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
            stream_nonce=context.transmit_nonce();
            detail::encode_waveform_nonce(*stream_nonce,encoded_nonce);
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
                    const unsigned label=(encoded_nonce[*bit]<<1)|encoded_nonce[*bit+1];
                    spectrum[k]=qam(p.constellation,label^context.label(WaveformDomain::nonce,block,k,g.bps));
                }
            }
            // The closing bootstrap tiles retain the original context for
            // the nonce solver's right-hand channel training and lookahead.
            if(block+1==schedule.preamble_tiles())context=context.with_nonce(*stream_nonce);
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
        } else if(block<first_nonce_tile(p)) {
            for(const auto k:g.active)spectrum[k]=symbol(p,context,WaveformDomain::opening,block,k);
        } else if(block<acoustic_ofdm::preamble_symbols(p)) {
            auto coded=std::span(encoded_nonce).first(g.nonce_bits);
            if(!stream_nonce) {
                stream_nonce=context.transmit_nonce();
                detail::encode_waveform_nonce(*stream_nonce,coded);
            }
            for(const auto k:g.track)spectrum[k]=symbol(p,context,WaveformDomain::timing,block,k);
            for(const auto k:g.verify)spectrum[k]=symbol(p,context,WaveformDomain::timing,block,k);
            for(const auto k:g.data)spectrum[k]=symbol(p,context,WaveformDomain::fill,block,k);
            const auto tile=block-first_nonce_tile(p);
            for(std::size_t i=0;i<g.nonce_labels_per_tile()*g.nonce_observations();++i) {
                const auto bin=g.nonce_bin(i,tile,nominal_nonce_tiles(p));
                auto offset=g.nonce_label(i,tile)*g.bps;
                unsigned label=0;
                for(std::size_t j=0;j<g.bps;++j,++offset)
                    label=(label<<1)|(offset<coded.size()?coded[offset]:0U);
                spectrum[bin]=qam(p.constellation,label^context.label(WaveformDomain::nonce,block,bin,g.bps));
            }
            if(block+1==acoustic_ofdm::preamble_symbols(p))context=context.with_nonce(*stream_nonce);
        } else if(refresh) {
            for(const auto k:g.active)spectrum[k]=symbol(p,context,WaveformDomain::frame,block,k);
            refresh=false;
        } else {
            for(const auto k:g.track)spectrum[k]=symbol(p,context,WaveformDomain::timing,block,k);
            for(const auto k:g.verify)spectrum[k]=symbol(p,context,WaveformDomain::timing,block,k);
            for(std::size_t lane=0;lane<g.data.size();++lane) {
                const auto k=g.data[lane];
                auto offset=g.data_offset(block_in_cycle,lane);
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
        std::vector<C> clock_response;
        double equalized_noise=0.;
        double delay_center=0.;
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
        std::uint64_t next_tile,next_clock_tile,next_terminal_trial;
        std::array<std::uint64_t,ShortBlockEqualizer::input_tiles> verified_frames{};
        std::optional<std::uint64_t> terminal;
        std::uint64_t terminal_proof=0;

        MovingReceive(const Profile& p,const Geometry& g,const WaveformSettings& settings,
                      ShortBlockEqualizer::TransmitPulse pulse,std::stop_token stop)
            :equalizer({g.first,g.last,2*p.amplitude*g.n/(4.5*std::sqrt(2.*g.active.size()))},pulse,stop),
             tracker(p,settings,*g.moving,pulse,equalizer),next_tile(g.moving->preamble_tiles()),
             next_clock_tile(next_tile),next_terminal_trial(next_tile+g.blocks) {}
    };
    Profile p;Geometry g;IntervalSink sink;SymbolObserver observer,input_observer,preamble_observer;
    DiagnosticObserver diagnostic;ModemProgress state;
    WaveformSettings settings;
    const bool track_channel;
    CompletionWatch completion;
    std::optional<OfdmGridLock> grid_lock;
    std::optional<WaveformContext> context;
    transform::DoublePlan fft_plan;
    std::size_t equalizer_size;
    std::vector<float> pcm,cycle_soft;std::uint64_t first=0,received=0,next_search=0,block=0;
    std::array<float,physical_interval_bits> first_pending_interval{};
    std::size_t pending_intervals=0;
    std::vector<C> channel,equalizer,moving_reference;
    std::vector<C> previous_data_response;
    std::uint64_t previous_data_block=0;
    std::uint64_t next_opening_preview=0;
    std::size_t opening_preview_after=0;
    std::vector<double> variance,impulse,decision_input;
    std::vector<C> decision_waveform;
    std::array<std::vector<OpeningReference>,4> opening_references;
    std::size_t opening_pair_offset=0;
    bool reserve_opening_pending=false;
    std::uint64_t reserve_opening_last_search=0;
    std::size_t opening_confirmation_tiles() const {return short_radio_long_delay(p)?2:1;}
    std::size_t opening_window() const {return (2+opening_confirmation_tiles())*g.n+32;}
    std::size_t overlap_lookahead() const {return g.radius+(p.ofdm_long_delay?g.memory/2:0);}
    bool tracks_narrow_origin() const {
        return short_radio_long_delay(p)&&p.constellation>4&&p.ofdm_pilot_stride==4&&!nonce_pending;
    }
    std::vector<std::size_t> signature,terminal_candidates,terminal_signature,alignment_signature;
    std::vector<std::size_t> marker_tones,noise_tones;
    bool eof=false,pending=false,locked=false,nonce_pending=true,refresh=false,cycle_has_evidence=false;
    bool preceding_timing_evidence=false;
    std::optional<std::pair<std::uint64_t,double>> pending_origin_shift;
    double alias_support=0.;
    double nonce_timing_evidence=0.;
    double candidate=0,next_window=0,period=1,raw_noise=0,quiet_band_energy=0;
    bool matched_transmit_pulse=false;
    std::optional<std::uint64_t> completion_input_tick;
    std::size_t block_in_cycle=0,soft_count=0;
    std::array<float,detail::extended_waveform_nonce_bits> nonce_soft{};
    std::optional<std::uint64_t> last_timing_verified_block;
    std::uint64_t timing_lock_run_samples=0;
    std::unique_ptr<MovingReceive> moving;
    std::stop_token stop_token;

    void publish_waveform_timing(const detail::WaveformContext& waveform,
                                 const detail::WireNonce& nonce,double input_origin,double origin_uncertainty=0.) {
        state.waveform_timing=WaveformTiming{waveform.epoch(),nonce,input_origin,0,origin_uncertainty};
        last_timing_verified_block.reset();
        timing_lock_run_samples=0;
    }

    void observe_timing_lock(std::uint64_t ordinal,bool verified,double sample_period=1.) {
        if(!state.waveform_timing)return;
        if(!verified) {
            last_timing_verified_block.reset();
            timing_lock_run_samples=0;
            return;
        }
        const auto tile_samples=static_cast<std::uint64_t>(std::max(0.,std::floor(g.n*sample_period)));
        auto& count=timing_lock_run_samples;
        if(!last_timing_verified_block||*last_timing_verified_block==std::numeric_limits<std::uint64_t>::max()||
           ordinal!=*last_timing_verified_block+1)count=tile_samples;
        else if(tile_samples>std::numeric_limits<std::uint64_t>::max()-count)
            count=std::numeric_limits<std::uint64_t>::max();
        else count+=tile_samples;
        last_timing_verified_block=ordinal;
        // Keep evidence from one uninterrupted run of the same waveform,
        // even when a later fade interrupts timing before the terminal.
        auto& longest=state.waveform_timing->locked_samples;
        longest=std::max(longest,count);
    }
    Impl(Profile config,IntervalSink target,SymbolObserver cb,SymbolObserver input,
         DiagnosticObserver diag,WaveformSettings waveform,bool tracking,std::stop_token stop,SymbolObserver preamble)
        :p(checked(config)),g(p),sink(std::move(target)),observer(std::move(cb)),
         input_observer(std::move(input)),preamble_observer(std::move(preamble)),
         diagnostic(std::move(diag)),settings(std::move(waveform)),
         track_channel(tracking||p.ofdm_long_delay),completion(p.sample_rate),
         fft_plan(g.moving?1:std::max(4*g.n,std::bit_ceil(g.n+2*g.radius))),equalizer_size(std::bit_ceil(g.n+2*g.radius)),
         cycle_soft(g.cycle_bits),channel(g.moving?0:g.n),variance(g.moving?0:g.n,1),stop_token(stop) {
        validate(p);if(!sink)throw Error("Missing acoustic OFDM sink");
        if(g.moving) {
            moving=std::make_unique<MovingReceive>(p,g,settings,transmit_pulse(p),stop);
            return;
        }
        if(p.constellation==4)grid_lock.emplace(g.active.size());
        if(p.ofdm_long_delay) {
            // Noise calibration and sign verification use separate known
            // tones, both outside the channel and clock tracking bank.
            // The radio band keeps two verification tones per noise tone to
            // meet the same held marker length with fewer active carriers.
            const auto noise_stride=radio_audio_channel(p.channel)?3U:2U;
            for(std::size_t i=0;i<g.verify.size();++i)
                (i%noise_stride?marker_tones:noise_tones).push_back(g.verify[i]);
            if(marker_tones.size()<(short_radio_long_delay(p)?short_radio_minimum_held_tones:signature_tones))
                throw Error("Fast long-delay OFDM has insufficient independent held marker tones");
        }
        if(p.channel==Channel::acoustic||p.channel==Channel::acoustic_short||staggered_stationary_comb(p)||p.ofdm_long_delay) {
            terminal_candidates.reserve(g.active.size()-g.track.size());
            for(const auto bin:g.active)
                if(!std::binary_search(g.track.begin(),g.track.end(),bin)&&
                   !std::binary_search(noise_tones.begin(),noise_tones.end(),bin))terminal_candidates.push_back(bin);
        }
        if(short_radio_long_delay(p)&&terminal_candidates.size()<signature_tones)
            throw Error("Fast narrowband OFDM has insufficient independent terminal tones");
        block=first_nonce_tile(p);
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
    void prepare_opening_references(std::vector<OpeningReference>& bank,std::uint64_t ordinal,double seconds_ago) {
        auto possibilities=reserve_opening_pending?std::vector<WaveformContext>{*context}:
            detail::receive_waveforms(p,settings,seconds_ago);
        std::vector<OpeningReference> next;
        next.reserve(possibilities.size());
        for(auto& possibility:possibilities) {
            const auto found=std::ranges::find_if(bank,[&](const OpeningReference& cached) {
                return cached.context.epoch()==possibility.epoch();
            });
            if(found!=bank.end()) {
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
        bank=std::move(next);
    }
    static constexpr int interpolation_left=15,interpolation_right=16;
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
        for(int j=-interpolation_left;j<=interpolation_right;++j) {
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
                          std::size_t offset,double initial_score,double peak_floor) const {
        // Narrow SSB can produce accidental coarse pairs during the masked
        // settling signal. Verify each adjacent address in the same rolling
        // window before reserving the remaining preamble for this candidate.
        const auto radius=static_cast<int>(std::ceil(g.n*.0003))+2;
        const auto required=std::max(peak_floor,std::min(.08,.25*initial_score));
        for(std::size_t tile=1;tile<=opening_confirmation_tiles();++tile) {
            const auto reference=opening(waveform,ordinal+tile);
            const auto reference_energy=std::transform_reduce(reference.begin(),reference.end(),0.,std::plus<>(),
                [](C v){return std::norm(v);});
            const auto center=static_cast<std::int64_t>(offset+tile*g.n);
            bool confirmed=false;
            for(int shift=-radius;shift<=radius;++shift) {
                const auto window=std::span(pcm).subspan(static_cast<std::size_t>(center+shift),g.n);
                double cross=0.,energy=0.;
                for(std::size_t i=0;i<g.n;++i) {
                    cross+=window[i]*reference[i].real();
                    energy+=window[i]*window[i];
                }
                if(energy>g.n*1e-12&&cross*cross>required*energy*reference_energy) {
                    confirmed=true;
                    break;
                }
            }
            if(!confirmed)return false;
        }
        return true;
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
        const auto first_ordinal=first_nonce_tile(p)-p.ofdm_training_blocks;
        std::vector<C> correlation(2*g.n);
        constexpr double ordinary_peak_floor=.012;
        // Conditioned on an arbitrary captured window, the independent
        // keyed 4-QAM quadratures bound the matched-peak tail at a fixed
        // lag by 2 exp(-active_bins * squared_correlation). A dense long
        // room path can have a weak strongest tap. Let a full band lower
        // the one-lag floor while preserving exponent 24, then require an
        // independently addressed adjacent match and the usual held proof.
        const auto ordinary_floor=p.ofdm_long_delay&&p.constellation==4&&!radio_audio_channel(p.channel)?
            std::min(ordinary_peak_floor,24./g.active.size()):ordinary_peak_floor;
        const bool reserve_pair=p.generous_preamble&&p.ofdm_long_delay&&!radio_audio_channel(p.channel)&&
            first_ordinal>=reserve_opening_lead_tiles;
        // Charge the fourth address to the same union bound. Its fixed
        // half-tile cadence adds no more trials than each original address.
        const auto peak_floor=ordinary_floor+(reserve_pair?std::log(4./3.)/g.active.size():0.);
        const bool reserve_pending=reserve_opening_pending;
        const auto late_pair=p.ofdm_training_blocks>=16?8U:6U;
        bool nominated=false;
        const auto try_pair=[&](std::vector<OpeningReference>& bank,std::size_t ordinal,bool reserve=false) {
            const auto pair_offset=static_cast<double>(ordinal)-first_ordinal;
            const auto predicted=candidate+.5*g.memory+pair_offset*g.n;
            // A different arrival of the same burst can move the peak by
            // the admitted delay support, plus drift through these tiles.
            const auto tolerance=g.memory+(reserve_opening_lead_tiles+pair_offset)*g.n*.0003;
            std::size_t first_offset=0,last_offset=g.n;
            if(reserve_pending) {
                first_offset=static_cast<std::size_t>(std::clamp(std::ceil(predicted-tolerance-start),0.,double(g.n)));
                last_offset=static_cast<std::size_t>(std::clamp(std::floor(predicted+tolerance-start)+1.,0.,double(g.n)));
                if(first_offset>=last_offset)return;
            }
            const auto historical=(received-start-g.n/2+ordinal*g.n)/static_cast<double>(p.sample_rate);
            prepare_opening_references(bank,ordinal,historical);
            // The two pairs see different points in a fade. Test each
            // ordinary pair on its own evidence before using the reserve.
            double best=peak_floor;
            for(const auto& reference:bank) {
                for(std::size_t i=0;i<work.size();++i)correlation[i]=work[i]*std::conj(reference.spectrum[i]);
                transform::fft(correlation,true,fft_plan);
                auto highest=best;
                std::size_t offset=0;
                for(std::size_t i=first_offset;i<last_offset;++i) {
                    const auto power=energy[i+g.n]-energy[i];
                    if(power<=g.n*1e-12)continue;
                    const auto score=std::norm(correlation[i])/(reference.energy*power+1e-30);
                    if(score>highest) {highest=score;offset=i;}
                }
                if(highest>best&&adjacent_opening(reference.context,ordinal,start+offset-first,highest,peak_floor)) {
                    best=highest;
                    double correction=0.;
                    if(offset>0&&offset+1<g.n) {
                        const auto left=std::abs(correlation[offset-1]);
                        const auto middle=std::abs(correlation[offset]);
                        const auto right=std::abs(correlation[offset+1]);
                        const auto curvature=left-2*middle+right;
                        if(curvature<0.)correction=std::clamp(.5*(left-right)/curvature,-.5,.5);
                    }
                    // Keep candidate in the original training coordinates.
                    candidate=static_cast<double>(start+offset)+correction-.5*g.memory-pair_offset*g.n;
                    opening_pair_offset=ordinal>=first_ordinal?ordinal-first_ordinal:0;
                    context=reference.context;
                    pending=true;
                    nominated=true;
                    reserve_opening_pending=reserve;
                }
            }
        };
        try_pair(opening_references[0],first_ordinal);
        // Long-delay and stationary bulk training have independent later
        // opening tiles. The stationary fallback uses every other half-tile
        // window, still covering each sample offset once. Both scans reuse
        // the current input FFT.
        const auto scan_once_per_tile=(start/(g.n/2))%2==0;
        const auto scan_stationary_fallback=(stationary_bulk_equalizer()||stationary_wire_alignment())&&scan_once_per_tile;
        if((!pending||reserve_pending)&&!nominated&&p.ofdm_training_blocks>=6&&(p.ofdm_long_delay||scan_stationary_fallback))
            try_pair(opening_references[1],first_ordinal+2);
        // A late independent pair covers a fade over both earlier pairs.
        // Keep three subsequent tiles available for verification.
        if((!pending||reserve_pending)&&!nominated&&p.ofdm_long_delay&&p.ofdm_training_blocks>=12&&scan_once_per_tile)
            try_pair(opening_references[2],first_ordinal+late_pair);
        // Use two independently addressed reserve tiles for a candidate
        // before the usual training. Keep the clock fit, held checks and
        // nonce in their usual apertures from the nominated later boundary.
        if(!pending&&reserve_pair&&scan_once_per_tile)
            try_pair(opening_references[3],first_ordinal-reserve_opening_lead_tiles,true);
        if(nominated) {
            if(reserve_opening_pending) {
                // Keep this early peak as a fallback while the original
                // pairs arrive in order. Never revisit earlier PCM windows.
                const auto last_pair=p.ofdm_training_blocks>=12?late_pair:p.ofdm_training_blocks>=6?2U:0U;
                const auto drift=(reserve_opening_lead_tiles+last_pair)*g.n*.0003;
                reserve_opening_last_search=static_cast<std::uint64_t>(std::ceil(std::max(0.,
                    candidate+last_pair*g.n+1.5*g.memory+drift+opening_window())));
            }
            state.opening={OpeningStage::timing_candidate,{},{}};
            next_opening_preview=0;
            opening_preview_after=opening_pair_offset;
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
        if(p.ofdm_long_delay) {
            // The FFT window is anchored near the strongest opening path.
            // Recover the signed delay interval of the pilot comb and
            // remove its periodic copy before interpolating.
            for(std::size_t i=0;i<g.track.size();++i) {
                const auto bin=g.track[i];
                fit.response[bin]=double(p.ofdm_pilot_stride)*pilots[i];
                fit.response[g.n-bin]=std::conj(fit.response[bin]);
            }
            const auto aperture=g.n/(2*p.ofdm_pilot_stride);
            transform::fft(fit.response,true,fft_plan);
            std::fill(fit.response.begin()+aperture,fit.response.end()-aperture,C{});
            transform::fft(fit.response,false,fft_plan);
            return fit;
        }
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
        // Diffuse paths can decorrelate between tiles and leave the relative
        // phase servo without an update. On narrow SSB keep the fitted
        // delay distribution inside the unaliased comb aperture. This slow
        // loop uses the current CIR only after independent signs verify it.
        // One eighth of the fitting memory is 128 samples, which covers
        // the 2.4 ms (115.2 samples) admitted path extent. Leave this range
        // to the phase servo. At the combined 300 ppm opening and 120 ppm
        // clock bounds, the 200-tile loop settles within about 820 samples
        // of the window center, inside even the narrower ±1024-sample aperture.
        constexpr double center_gain=.005;
        const auto center_step_limit=.00045*g.n;
        const auto excess_delay=std::max(0.,std::abs(fit.delay_center)-g.memory/8.);
        const auto center_step=short_radio_long_delay(p)?
            std::copysign(std::min(center_gain*excess_delay,center_step_limit),fit.delay_center):0.;
        // An audio input can change sample position abruptly at a stable
        // clock rate. Require two consecutive held-marker confirmations
        // outside twice the admitted path extent, with fitted positions
        // agreeing within one path extent. Higher-order symbols need the
        // corrected aperture for reliable amplitude decisions.
        double origin_shift=0.;
        if(tracks_narrow_origin()&&std::abs(fit.delay_center)>g.memory/4.) {
            if(pending_origin_shift&&pending_origin_shift->first+1==block&&
               std::abs(fit.delay_center-pending_origin_shift->second)<=g.memory/8.) {
                origin_shift=fit.delay_center;
                pending_origin_shift.reset();
            } else pending_origin_shift=std::pair{block,fit.delay_center};
        } else pending_origin_shift.reset();
        const auto correction=origin_shift!=0.?origin_shift:.8*fit.delay+center_step;
        next_window+=correction;
        if(origin_shift==0.)period=std::clamp(period+.03*fit.delay/g.n,.999,1.001);
        state.clock_error_ppm=(period-1+(origin_shift==0.?center_step/g.n:0.))*1e6;
        if(track_channel) {
            moving_reference=fit.clock_response.empty()?fit.response:fit.clock_response;
            for(auto k:g.track)moving_reference[k]*=std::polar(1.,2*pi*k*correction/g.n);
        }
    }
    std::vector<std::size_t> strongest(std::span<const std::size_t> bins,
                                       std::span<const C> response={}) const {
        std::vector<std::size_t> order(bins.begin(),bins.end());
        const auto count=std::min(signature_tones,order.size());
        std::partial_sort(order.begin(),order.begin()+static_cast<std::ptrdiff_t>(count),order.end(),[&](auto a,auto b){
            if(!response.empty())return std::norm(response[a])>std::norm(response[b]);
            return std::norm(channel[a])/variance[a]>std::norm(channel[b])/variance[b];
        });
        order.resize(count);return order;
    }
    bool stationary_bulk_equalizer() const {
        // Origin repair and impulse refresh both use the persistent channel
        // estimate. Coding depth only changes the time between refreshes.
        return p.channel==Channel::acoustic&&g.n==32768&&!track_channel;
    }
    bool stationary_wire_alignment() const {
        return staggered_stationary_comb(p)&&!track_channel;
    }
    bool stationary_alignment() const {
        // Only receivers with a persistent channel fit can compare the
        // present tile against a held tone at a corrected origin.
        return stationary_bulk_equalizer()||stationary_wire_alignment()||
            ((p.channel==Channel::acoustic||p.channel==Channel::acoustic_short)&&!track_channel&&
             p.constellation==4&&(g.interleaved()||uses_short_acoustic_waveform(p)));
    }
    bool stationary_short_data_alignment() const {
        return stationary_alignment()&&uses_short_acoustic_waveform(p)&&
            g.n==8192&&p.constellation==4&&g.interleaved();
    }
    std::size_t repaired_data_lookahead() const {
        if(stationary_wire_alignment())return std::min(g.memory,g.n/8);
        return stationary_short_data_alignment()?g.n/8:0;
    }
    void select_alignment_signature() {
        if(!stationary_alignment())return;
        const auto pitch=g.track[1]-g.track[0];
        std::vector<std::vector<std::size_t>> residues(pitch);
        std::vector<unsigned char> nonce_bins(g.n);
        if(g.nonce_bits==detail::extended_waveform_nonce_bits&&(!g.interleaved()||g.nonce_observations()>1)&&!p.ofdm_long_delay)
            for(std::size_t i=0;i<g.nonce_labels()*g.nonce_observations();++i)nonce_bins[g.nonce_bin(i,0,1)]=1;
        for(auto k:g.active)if(const auto residue=(k-g.first)%pitch;residue&&!nonce_bins[k])
            residues[residue].push_back(k);
        alignment_signature.clear();
        alignment_signature.reserve(signature_tones);
        // A uniform held comb cannot distinguish sample-origin aliases.
        // Reserve strong tones in every non-tracking residue before observing a
        // frame; the full-band alignment fit never sees these coordinates.
        for(std::size_t residue=1;residue<pitch;++residue) {
            auto& bins=residues[residue];
            const auto count=std::min(bins.size(),(signature_tones+pitch-1-residue)/(pitch-1));
            std::partial_sort(bins.begin(),bins.begin()+static_cast<std::ptrdiff_t>(count),bins.end(),[&](auto a,auto b) {
                const auto left=std::norm(channel[a])/variance[a],right=std::norm(channel[b])/variance[b];
                return left!=right?left>right:a<b;
            });
            alignment_signature.insert(alignment_signature.end(),bins.begin(),bins.begin()+static_cast<std::ptrdiff_t>(count));
        }
        // A narrow comb may leave fewer candidates in some residues after
        // reserving nonce bins. Fill any shortfall from the other residues,
        // while retaining the mixed-residue selection made above.
        if(alignment_signature.size()<signature_tones) {
            std::vector<unsigned char> selected(g.n);
            for(auto k:alignment_signature)selected[k]=1;
            std::vector<std::size_t> remaining;
            for(const auto& bins:residues)for(auto k:bins)if(!selected[k])remaining.push_back(k);
            const auto count=std::min(remaining.size(),signature_tones-alignment_signature.size());
            std::partial_sort(remaining.begin(),remaining.begin()+static_cast<std::ptrdiff_t>(count),remaining.end(),
                [&](auto a,auto b){
                    const auto left=std::norm(channel[a])/variance[a],right=std::norm(channel[b])/variance[b];
                    return left!=right?left>right:a<b;
                });
            alignment_signature.insert(alignment_signature.end(),remaining.begin(),remaining.begin()+static_cast<std::ptrdiff_t>(count));
        }
    }
    void select_tracking_signatures(std::span<const C> response={}) {
        if(stationary_wire_alignment()) {
            const auto pitch=g.track[1]-g.track[0];
            std::vector<std::vector<std::size_t>> strata(pitch/2);
            for(const auto k:g.verify)strata[(k-g.first)%pitch-pitch/2].push_back(k);
            for(auto& bins:strata)std::ranges::sort(bins,[&](auto a,auto b) {
                const auto left=std::norm(channel[a])/variance[a],right=std::norm(channel[b])/variance[b];
                return left!=right?left>right:a<b;
            });
            signature.clear();
            // Round-robin leaves both halves of the held marker spread
            // over the fitting-comb residues even after a spectral notch.
            // Geometry has already checked the required independent-tone
            // count. Bound the traversal separately to avoid relying on a
            // successful insertion to stop the loop.
            for(std::size_t row=0;row<g.verify.size()&&signature.size()<signature_tones;++row) {
                for(const auto& bins:strata) {
                    if(row<bins.size())signature.push_back(bins[row]);
                    if(signature.size()==signature_tones)break;
                }
            }
        } else signature=strongest(p.ofdm_long_delay?marker_tones:g.verify,response);
        // Terminal blocks carry a known symbol even on DATA tones. Select
        // the strongest held-out tones before observing a terminal, leaving
        // every timing and gain fit pilot outside the verification bank.
        if(!terminal_candidates.empty())terminal_signature=strongest(terminal_candidates,response);
        select_alignment_signature();
    }
    struct MarkerEvidence {
        unsigned errors=0;
        double signal=0,residual=0;

        bool confirms(unsigned limit) const {return errors<=limit&&signal>1e-16&&residual<signal;}
    };
    template<class Reference>
    MarkerEvidence measure_marker(const std::vector<C>& observed,std::span<const std::size_t> bins,
                                  const BlockFit& fit,const Reference& reference) const {
        MarkerEvidence evidence;
        for(auto k:bins) {
            const auto symbol=reference(k);
            const auto h=block_response(fit,k);
            const auto expected=h*symbol;
            const auto normalized=std::norm(expected)>1e-30?observed[k]/h:C{};
            evidence.errors+=(normalized.real()>0)!=(symbol.real()>0);
            evidence.errors+=(normalized.imag()>0)!=(symbol.imag()>0);
            evidence.signal+=std::norm(expected);
            evidence.residual+=std::norm(observed[k]-expected);
        }
        return evidence;
    }
    MarkerEvidence measure_marker(const std::vector<C>& observed,WaveformDomain domain,std::uint64_t ordinal,
                                  std::span<const std::size_t> bins,const BlockFit& fit) const {
        return measure_marker(observed,bins,fit,[&](auto k){return known(domain,ordinal,k);});
    }
    bool verify(const std::vector<C>& observed,WaveformDomain domain,std::uint64_t ordinal,
                std::span<const std::size_t> bins,const BlockFit& fit,unsigned max_errors=signature_errors) const {
        return measure_marker(observed,domain,ordinal,bins,fit).confirms(max_errors);
    }
    std::optional<BlockFit> fit_known_tile_alignment(const std::vector<C>& observed,WaveformDomain domain,
            std::uint64_t ordinal,const BlockFit& narrow,bool narrow_verified) const {
        if(!stationary_alignment()||alignment_signature.empty()||stop_token.stop_requested())return {};
        std::vector<unsigned char> excluded(g.n);
        for(auto k:g.verify)excluded[k]=1;
        for(auto k:alignment_signature)excluded[k]=1;
        const bool opening_tile=domain==WaveformDomain::opening;
        const bool nonce_tile=domain==WaveformDomain::nonce;
        std::vector<std::size_t> nonce_hold;
        std::span<const std::size_t> held=alignment_signature;
        if(nonce_tile) {
            // Only the known timing and fill coordinates can fit or verify
            // this nonce tile. Its coded nonce stays entirely independent.
            for(std::size_t i=0;i<g.nonce_labels_per_tile()*g.nonce_observations();++i)
                excluded[g.nonce_bin(i,0,1)]=2;
            for(auto k:alignment_signature)if(excluded[k]==1)nonce_hold.push_back(k);
            if(nonce_hold.size()<signature_tones/2)return {};
            held=nonce_hold;
        }
        const auto reference=[&](auto k) {
            if(!nonce_tile)return known(domain,ordinal,k);
            const bool data_bin=std::binary_search(g.data.begin(),g.data.end(),k);
            const auto bank=data_bin?WaveformDomain::fill:WaveformDomain::timing;
            return known(bank,ordinal,k);
        };
        std::vector<C> cross(g.n);
        double previous_power=0.;
        for(auto k:g.active)if(!excluded[k]) {
            const auto expected=channel[k]*reference(k);
            const auto weight=1./std::max(variance[k],1e-20);
            cross[k]=observed[k]*std::conj(expected)*weight;
            previous_power+=std::norm(expected)*weight;
        }
        auto matched=cross;
        transform::fft(matched,true,fft_plan);
        const auto radius=static_cast<std::ptrdiff_t>(std::min(g.memory,g.n/8));
        std::ptrdiff_t best=0;
        double peak=0.;
        for(auto delay=-radius;delay<=radius;++delay) {
            const auto index=static_cast<std::size_t>((delay+static_cast<std::ptrdiff_t>(g.n))%
                static_cast<std::ptrdiff_t>(g.n));
            if(std::norm(matched[index])>peak){peak=std::norm(matched[index]);best=delay;}
        }
        const auto score=[&](double delay) {
            C sum=0.;
            for(auto k:g.active)if(!excluded[k])sum+=cross[k]*std::polar(1.,2*pi*k*delay/g.n);
            return sum;
        };
        constexpr double step=.5;
        const auto left=std::norm(score(best-step)),center=std::norm(score(best)),right=std::norm(score(best+step));
        const auto curvature=left-2.*center+right;
        auto delay=static_cast<double>(best);
        if(curvature< -1e-20)delay+=step*std::clamp(.5*(left-right)/curvature,-1.,1.);
        const auto minimum_shift=opening_tile?6.:
            ((nonce_tile||narrow_verified)?24.:0.);
        if(std::abs(delay)>radius||stop_token.stop_requested()||
            (minimum_shift>0.&&std::abs(delay)<=minimum_shift))return {};
        BlockFit fit;
        fit.delay=delay;fit.gain=previous_power>1e-30?score(delay)/previous_power:C{};
        const auto proof=measure_marker(observed,held,fit,reference);
        const auto errors=opening_tile?signature_errors:continuity_errors;
        if(!gain_is_present(fit)||!proof.confirms(scaled_marker_errors(held.size(),errors)))return {};
        if(narrow_verified) {
            const auto before=measure_marker(observed,held,narrow,reference);
            if(before.signal<=0.||proof.residual/proof.signal>=.9*before.residual/before.signal)return {};
        }
        return fit;
    }
    std::array<double,2> stationary_data_phase_error(const std::vector<C>& observed,const BlockFit& fit) const {
        constexpr auto inv_sqrt2=std::numbers::sqrt2/2;
        // The trained signature spans mixed pilot-lattice residues. Split its
        // off-comb tones so both folds must independently favor one origin.
        std::array<double,2> error{},weight_sum{};
        std::array<unsigned,2> counts{};
        for(std::size_t i=0;i<alignment_signature.size();++i) {
            const auto k=alignment_signature[i];
            if(std::binary_search(g.verify.begin(),g.verify.end(),k))continue;
            const auto h=block_response(fit,k);
            const auto predicted_power=std::norm(h);
            const auto noise=std::max(variance[k],1e-20);
            const auto weight=std::min(16.,predicted_power/noise);
            const auto received_power=std::norm(observed[k]);
            if(weight<4.||received_power<std::max(4.*noise,.125*predicted_power))continue;
            const auto point=observed[k]*std::conj(h);
            const auto fold=i%2;
            error[fold]+=weight*(1.-(std::abs(point.real())+std::abs(point.imag()))*inv_sqrt2/std::abs(point));
            weight_sum[fold]+=weight;
            ++counts[fold];
        }
        for(std::size_t i=0;i<error.size();++i)
            error[i]=counts[i]>=16?error[i]/weight_sum[i]:1.;
        return error;
    }

    std::optional<BlockFit> fit_stationary_data_origin(const std::vector<C>& observed,const BlockFit& narrow,
                                                     bool narrow_verified) const {
        const bool wire=stationary_wire_alignment();
        if(stop_token.stop_requested()||(wire&&narrow_verified))return {};
        if(!wire&&(!(stationary_bulk_equalizer()||stationary_short_data_alignment())||
           p.constellation!=4||alignment_signature.empty()))return {};
        const auto before=narrow_verified?stationary_data_phase_error(observed,narrow):std::array{1.,1.};
        // Mean deficit of a unit phasor with uniform angle against its
        // nearest legal 4-QAM direction. A correction must improve on both
        // the narrow fit and the phase error of an unaligned constellation.
        constexpr auto random_phase_error=1.-2.*std::numbers::sqrt2/pi;
        if(std::ranges::min(before)<.45*random_phase_error)return {};
        const auto pitch=g.track[1]-g.track[0];
        const auto ambiguity=static_cast<double>(g.n)/pitch;
        // The tracking comb measures delay modulo its period. Sample a
        // full sweep at no more than one sample per step, including when
        // the comb pitch does not divide the waveform transform size.
        const auto sweep_size=std::bit_ceil((g.n+pitch-1)/pitch);
        std::vector<C> cross(sweep_size);
        double measured_power=0.,model_power=0.;
        for(const auto k:g.track) {
            const auto expected=channel[k]*known(WaveformDomain::timing,block,k);
            const auto weight=1./std::max(variance[k],1e-20);
            cross[(k-g.track[0])/pitch]=observed[k]*std::conj(expected)*weight;
            measured_power+=std::norm(observed[k])*weight;
            model_power+=std::norm(expected)*weight;
        }
        if(model_power<=0.||measured_power<.025*model_power)return {};
        auto matched=cross;
        transform::fft(matched,true,fft_plan);
        const auto best=static_cast<std::size_t>(
            std::ranges::max_element(matched,{},[](C v){return std::norm(v);})-matched.begin());
        const auto left=std::abs(matched[(best+sweep_size-1)%sweep_size]);
        const auto middle=std::abs(matched[best]);
        const auto right=std::abs(matched[(best+1)%sweep_size]);
        const auto curvature=left-2.*middle+right;
        const auto fraction=curvature<0.?std::clamp(.5*(left-right)/curvature,-.5,.5):0.;
        const auto mod_delay=(static_cast<double>(best)+fraction)*ambiguity/sweep_size;
        C normalized_gain=0.;
        for(std::size_t i=0;i<g.track.size();++i)
            normalized_gain+=cross[i]*std::polar(1.,2*pi*i*mod_delay/ambiguity);
        normalized_gain/=model_power;
        // For acoustic 4-QAM, origins an N/4 apart rotate DATA by legal
        // quarter turns. Keep the bounded input aperture within that
        // ambiguity and leave one sample at each end for the peak fit.
        const auto radius=std::min(static_cast<double>(g.memory),g.n/8.-1.);
        std::array<std::optional<BlockFit>,2> result;
        std::optional<BlockFit> wire_result;
        std::array best_error{std::min(.65*random_phase_error,.75*before[0]),
                             std::min(.65*random_phase_error,.75*before[1])};
        std::array alternate{std::numeric_limits<double>::infinity(),std::numeric_limits<double>::infinity()};
        for(auto origin=mod_delay-ambiguity*std::floor((mod_delay+radius)/ambiguity);
            origin<=radius;origin+=ambiguity) {
            if(stop_token.stop_requested())return {};
            if(std::abs(origin)<=24.)continue;
            BlockFit fit;
            fit.delay=origin;
            fit.gain=normalized_gain*std::polar(1.,2*pi*g.track.front()*origin/g.n);
            if(!gain_is_present(fit))continue;
            if(wire) {
                // Known held tones span several fitting-comb residues.
                // Require both halves independently, then accept only a
                // unique supported alias. No DATA decisions fit this origin.
                const auto held=std::span(signature);
                const auto split=held.size()/2;
                const auto verify_half=[&](std::span<const std::size_t> half) {
                    return verify(observed,WaveformDomain::timing,block,half,fit,
                        scaled_marker_errors(half.size(),continuity_errors));
                };
                if(!verify_half(held.first(split))||!verify_half(held.subspan(split)))continue;
                if(wire_result)return {};
                wire_result=fit;
                continue;
            }
            const auto proof=measure_marker(observed,WaveformDomain::timing,block,signature,fit);
            if(!proof.confirms(scaled_marker_errors(signature.size(),continuity_errors)))continue;
            const auto error=stationary_data_phase_error(observed,fit);
            for(std::size_t fold=0;fold<result.size();++fold) {
                if(error[fold]<best_error[fold]) {
                    if(result[fold])alternate[fold]=best_error[fold];
                    result[fold]=fit;
                    best_error[fold]=error[fold];
                } else alternate[fold]=std::min(alternate[fold],error[fold]);
            }
        }
        if(wire)return wire_result;
        if(!result[0]||!result[1]||result[0]->delay!=result[1]->delay||
           alternate[0]-best_error[0]<.05*random_phase_error||
           alternate[1]-best_error[1]<.05*random_phase_error)return {};
        return result[0];
    }

    double occupied_energy(std::span<const C> observed) const {
        double active_energy=0;
        for(auto k:g.active)active_energy+=std::norm(observed[k]);
        return active_energy;
    }
    std::uint64_t observed_tick(double past) const {
        return std::min(received,static_cast<std::uint64_t>(std::ceil(std::max(0.,past))));
    }
    bool observe_completion(std::uint64_t past,bool verified,bool possible) {
        const auto lock=verified?CompletionWatch::Lock::locked:
            possible?CompletionWatch::Lock::possible:CompletionWatch::Lock::unlocked;
        if(!completion.observe(past,lock))return false;
        pending_intervals=0;
        state.physical_complete=true;
        completion_input_tick=past;
        return true;
    }
    bool observe_unaddressed(std::uint64_t past,std::span<const C> spectrum,double noise) {
        const auto energy=occupied_energy(spectrum);
        const bool possible=energy>4*noise;
        if(!grid_lock)return observe_completion(past,false,possible);
        if(!possible)grid_lock->reset();
        const auto active=spectrum.subspan(g.first,g.active.size());
        const auto floor=std::max(2*noise,.12*energy)/g.active.size();
        return observe_completion(past,possible&&grid_lock->observe(active,floor),possible);
    }
    void complete_at_terminal(std::uint64_t proof) {
        commit_pending_intervals();
        state.physical_complete=true;
        completion_input_tick=proof;
    }
    double moving_bin_noise(std::span<const C> observed,const BlockFit& fit,
                            WaveformDomain domain,std::uint64_t ordinal) const {
        // Channel interpolation can miss held-out tones around a spectral
        // null. Estimate the typical in-band residual power.
        std::vector<double> residual;
        const auto& bins=p.ofdm_long_delay?noise_tones:g.verify;
        residual.reserve(bins.size());
        for(auto k:bins)residual.push_back(std::norm(observed[k]-fit.response[k]*known(domain,ordinal,k)));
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
    void regularize_overlap_inverse(double inverse_floor) {
        const bool long_acoustic=p.ofdm_long_delay&&
            (p.channel==Channel::acoustic||p.channel==Channel::acoustic_short);
        if(matched_transmit_pulse||stationary_wire_alignment()||long_acoustic) {
            // A transmit skirt, cable filter or acoustic channel fit can
            // leave near-nulls in the response. Their reciprocals ring after
            // truncating the overlap inverse. Bound that gain using the same
            // measured noise for confidence and terminal decisions.
            double peak=0.;
            for(const auto tone:equalizer)peak=std::max(peak,std::norm(tone));
            inverse_floor=std::max(inverse_floor,.001*peak);
        }
        for(auto& tone:equalizer)tone=std::conj(tone)/(std::norm(tone)+inverse_floor);
        transform::fft(equalizer,true,fft_plan);
        std::fill(equalizer.begin()+static_cast<std::ptrdiff_t>(g.radius+1),
            equalizer.end()-static_cast<std::ptrdiff_t>(g.radius),C{});
    }
    void install_equalizer(std::span<const double> impulse) {
        equalizer.assign(equalizer_size,{});
        std::copy(impulse.begin(),impulse.end(),equalizer.begin());
        transform::fft(equalizer,false,fft_plan);
        const auto noise=raw_noise*g.n;
        regularize_overlap_inverse(noise);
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
    void equalize_long_delay(double start,WaveformDomain domain,std::uint64_t ordinal,
                             std::vector<C>& observed,BlockFit& fit,bool coding_fit=false,
                             std::optional<double> raw_noise_calibration={}) {
        const auto noise=raw_noise_calibration?*raw_noise_calibration:moving_bin_noise(observed,fit,domain,ordinal);
        auto taps=fit.response;
        transform::fft(taps,true,fft_plan);
        const auto stride=p.ofdm_pilot_stride;
        const auto aperture=g.n/(2*stride);
        const auto tap_noise=2.*stride*stride*g.track.size()*noise/(g.n*g.n);
        const auto extent=static_cast<std::ptrdiff_t>(aperture);
        const auto lag_index=[](std::ptrdiff_t lag,std::size_t count) {
            return lag<0?count-static_cast<std::size_t>(-lag):static_cast<std::size_t>(lag);
        };
        // A short delay neighbourhood supplies a power prior for dense
        // paths. Keep stronger individual taps and pool only DATA fits.
        constexpr std::ptrdiff_t half_pool=8;
        auto pool_first=-extent;
        auto pool_last=std::min(extent,pool_first+half_pool+1);
        double pooled_power=0.;
        if(coding_fit)for(auto lag=pool_first;lag<pool_last;++lag)
            pooled_power+=std::norm(taps[lag_index(lag,g.n)]);
        equalizer.assign(equalizer_size,{});
        for(auto lag=-extent;lag<extent;++lag) {
            // An FFT window sees only N−|lag| samples of this block on
            // a delayed path. Correct that pilot bias after noise shrinkage.
            const auto index=lag_index(lag,g.n);
            auto power=std::norm(taps[index]);
            if(coding_fit) {
                power=std::max(power,pooled_power/static_cast<double>(pool_last-pool_first));
                if(pool_first<lag+1-half_pool)
                    pooled_power-=std::norm(taps[lag_index(pool_first++,g.n)]);
                if(pool_last<extent)
                    pooled_power+=std::norm(taps[lag_index(pool_last++,g.n)]);
            }
            const auto weight=std::max(0.,1.-tap_noise/std::max(power,1e-30));
            equalizer[lag_index(lag,equalizer_size)]=taps[index]*(weight/(1.-double(std::abs(lag))/g.n));
        }
        if(short_radio_long_delay(p)) {
            // Use the noise-shrunk taps before inverting the response.
            // The signed interval excludes the comb's shared endpoint.
            double energy=std::norm(equalizer[0]),moment=0.;
            for(std::size_t lag=1;lag<aperture;++lag) {
                const auto later=std::norm(equalizer[lag]);
                const auto earlier=std::norm(equalizer[equalizer_size-lag]);
                energy+=later+earlier;
                moment+=double(lag)*(later-earlier);
            }
            if(energy>1e-20)fit.delay_center=moment/energy;
        }
        transform::fft(equalizer,false,fft_plan);
        const auto bin_stride=equalizer_size/g.n;
        for(auto k:g.active)taps[k]=equalizer[k*bin_stride];
        regularize_overlap_inverse(noise);
        transform::fft(equalizer,false,fft_plan);
        // Predict the post-filter response from the regularized impulse
        // model. Fitting another full-aperture response to the filtered
        // pilots would fit the amplified interference and noise again.
        for(auto k:g.active) {
            const auto weight=equalizer[k*bin_stride];
            variance[k]=std::max(1e-20,noise*std::norm(weight));
            taps[k]*=weight;
        }
        observed=spectrum(start,period);
        fit.clock_response=std::move(fit.response);
        fit.response=std::move(taps);
        fit.equalized_noise=moving_bin_noise(observed,fit,domain,ordinal);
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
        // An apparently flat cable can still lose a narrow band. Charge a
        // flat fit at most the squared distance from a unit-energy QAM
        // point to its nearest decision boundary. The original one-percent
        // shortcut can hide a full reserved notch at high constellation
        // orders and give its erased tones the confidence of live ones.
        const auto flat_limit=(stationary_wire_alignment()?std::min(.01,1.5/(p.constellation-1)):.01)
            *observed_power;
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
            if(shaped_residual<residual&&shaped_residual<flat_limit) {
                impulse[dominant]=gain*pulse.front();
                for(std::size_t j=1;j<pulse.size();++j)
                    impulse[dominant-j]=impulse[dominant+j]=gain*pulse[j];
                residual=shaped_residual;
                matched_transmit_pulse=true;
            }
        }
        if(residual<flat_limit)candidate+=fraction*period;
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
    void refresh_channel_from_known_tile() {
        // Fit only the current, independently verified refresh. A changing
        // response can invalidate the DATA decisions used by track_echo.
        const auto fit_count=3*g.n/4;
        if((!stationary_bulk_equalizer()&&!stationary_wire_alignment())||impulse.empty()||
           g.memory>=fit_count||stop_token.stop_requested())return;
        constexpr auto boundary_halo=transmit_pulse_radius+16;
        const auto held_past=g.n-boundary_halo;
        std::vector<C> source(g.n);
        for(auto k:g.active) {
            source[k]=known(WaveformDomain::frame,block,k);
            source[g.n-k]=std::conj(source[k]);
        }
        transform::fft(source,true,fft_plan);
        std::vector<double> observed(g.n);
        for(std::size_t i=g.memory;i<g.n;++i)observed[i]=sample_at(next_window+i*period);
        auto updated=impulse;
        if(stop_token.stop_requested())return;
        const auto fitted=fit_impulse(std::span(source).first(fit_count),
            std::span(observed).first(fit_count),updated,6);
        if(!std::isfinite(fitted)||stop_token.stop_requested())return;

        // The final quarter of this tile never participates in fitting.
        // Its convolution is supported by known symbols. Exclude the end
        // pulse and interpolation halo adjacent to the next DATA tile.
        std::vector<C> reference(4*g.n);
        std::copy(source.begin(),source.end(),reference.begin());
        transform::fft(reference,false,fft_plan);
        const auto held_error=[&](std::span<const double> taps) {
            std::vector<C> prediction(reference.size());
            std::copy(taps.begin(),taps.end(),prediction.begin());
            transform::fft(prediction,false,fft_plan);
            for(std::size_t i=0;i<prediction.size();++i)prediction[i]*=reference[i];
            transform::fft(prediction,true,fft_plan);
            double residual=0.;
            for(std::size_t i=fit_count;i<held_past;++i)
                residual+=std::norm(C(observed[i])-prediction[i]);
            return residual;
        };
        const auto before=held_error(impulse),after=held_error(updated);
        if(std::isfinite(after)&&after<.9*before&&!stop_token.stop_requested()) {
            impulse=std::move(updated);
            install_equalizer(impulse);
            select_tracking_signatures();
        }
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
        const auto first_ordinal=block-p.ofdm_training_blocks+opening_pair_offset;
        const auto strongest_arrival=candidate+.5*g.memory+opening_pair_offset*g.n;
        const bool weighted=stationary_wire_alignment();
        std::vector<std::size_t> wire_clock_tones;
        if(weighted) {
            wire_clock_tones.reserve(g.active.size()-g.verify.size());
            std::ranges::set_difference(g.active,g.verify,std::back_inserter(wire_clock_tones));
        }
        const auto& tones=p.ofdm_long_delay?g.track:weighted?wire_clock_tones:g.active;
        auto anchor=spectrum(strongest_arrival,1.,false);
        std::vector<double> anchor_power(weighted?g.n:0);
        if(weighted) {
            for(auto k:tones) {
                const auto symbol=known(WaveformDomain::opening,first_ordinal,k);
                anchor_power[k]=std::norm(symbol);
                anchor[k]*=std::conj(symbol);
            }
        } else for(auto k:tones)anchor[k]/=known(WaveformDomain::opening,first_ordinal,k);
        std::vector<C> cross(g.n);
        double xx=0,xy=0;
        // Stationary channels can fit the full remaining training span after
        // either opening pair. The final verification tile stays independent.
        const auto clock_tiles=p.ofdm_long_delay&&opening_pair_offset?2U:
            p.ofdm_training_blocks-opening_pair_offset-1U;
        for(std::size_t i=1;i<clock_tiles;++i) {
            auto current=spectrum(strongest_arrival+i*g.n,1.,false);
            for(auto k:tones) {
                const auto symbol=known(WaveformDomain::opening,first_ordinal+i,k);
                // The noise variances after dividing out the two QAM
                // symbols scale inversely with their powers. Weight the
                // relative phase by the reciprocal of their sum so a
                // near-origin label in either tile cannot dominate the fit.
                cross[k]=(weighted?current[k]*std::conj(symbol)/(anchor_power[k]+std::norm(symbol)):
                    current[k]/symbol)*std::conj(anchor[k]);
            }
            const auto elapsed=static_cast<double>(i*g.n);
            const auto [delay,peak]=delay_fit(cross,tones,4.+elapsed*.00013);
            if(!std::isfinite(delay)||std::abs(peak)<1e-20)return false;
            xx+=elapsed*elapsed;
            xy+=elapsed*delay;
        }
        const auto velocity=xy/xx;
        if(!std::isfinite(velocity)||std::abs(velocity)>.0003)return false;
        period=1.+velocity;
        // Correlation against a nominal-rate tile measures its center.
        // Shift the alignment back to the physical first sample of training
        // from the center of the correlation tile.
        candidate-=(opening_pair_offset*g.n+.5*(g.n-1))*velocity;
        return true;
    }
    void reject_opening() {
        locked=false;pending=false;
        reserve_opening_pending=false;
        state.opening={};
        context.reset();
        moving_reference.clear();
        block=first_nonce_tile(p);
        nonce_soft.fill(0.F);
        nonce_timing_evidence=0.;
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
    void observe_opening_symbols(std::span<const C> observed,const BlockFit& fit,
                                 const SymbolObserver& opening_observer) const {
        if(!opening_observer)return;
        // A bounded scatter from the measured opening, before confirmation.
        const auto count=std::min<std::size_t>(128,g.data.size());
        for(std::size_t i=0;i<count;++i) {
            const auto k=g.data[i*g.data.size()/count];
            const auto h=block_response(fit,k);
            if(std::norm(h)>1e-30)observe(opening_observer,observed[k]/h);
        }
    }
    void preview_opening_candidate() {
        if(!preamble_observer||received<next_opening_preview||stop_token.stop_requested())return;
        const auto head=candidate+.5*g.memory;
        const auto available=(static_cast<double>(received)-head-1.)/g.n;
        if(available<1.)return;
        const auto tile=static_cast<std::size_t>(std::min(available,double(p.ofdm_training_blocks)))-1;
        if(tile<opening_preview_after)return;
        const auto start=head+tile*g.n;
        if(start<static_cast<double>(first))return;
        const auto index=static_cast<std::uint64_t>(std::llround(start))-first;
        if(index>pcm.size()||pcm.size()-index<g.n)return;
        next_opening_preview=received+p.sample_rate/4;
        opening_preview_after=tile+1;
        // Show one newly captured tile at the nominated timing. Isolate this
        // coarse pilot fit from the later fractional clock and channel solve.
        const auto capture=std::span(pcm).subspan(index,g.n);
        std::vector<C> observed(capture.begin(),capture.end());
        transform::fft(observed,false,fft_plan);
        const auto ordinal=block-p.ofdm_training_blocks+tile;
        const auto count=std::min<std::size_t>(128,g.data.size());
        for(std::size_t i=0;i<count;++i) {
            const auto k=g.data[i*g.data.size()/count];
            const auto near=std::lower_bound(g.track.begin()+1,g.track.end()-1,k);
            const auto lower=near[-1],upper=*near;
            const auto fraction=(double(k)-lower)/(upper-lower);
            const auto h=(1.-fraction)*observed[lower]/known(WaveformDomain::opening,ordinal,lower)+
                fraction*observed[upper]/known(WaveformDomain::opening,ordinal,upper);
            if(std::norm(h)>1e-30)observe(preamble_observer,observed[k]/h);
        }
    }
    double long_delay_opening_center() const {
        // The correlation peak can sit at either end of the path. Estimate
        // where the energy is on two known opening tiles and place the FFT
        // window near the middle, reducing interference at both boundaries.
        std::vector<double> weights(g.n);
        // Center on the second pair when it supplied the acquisition. In
        // either case leave the later confirmation tiles outside this fit.
        const auto first_tile=opening_pair_offset?p.ofdm_training_blocks-opening_pair_offset:5U;
        for(auto back:{first_tile,first_tile-1}) {
            const auto start=candidate+((p.ofdm_training_blocks-back)*g.n+.5*g.memory)*period;
            const auto observed=spectrum(start,period,false);
            std::vector<C> taps(g.n);
            for(auto k:g.active) {
                taps[k]=observed[k]/known(WaveformDomain::opening,block-back,k);
                taps[g.n-k]=std::conj(taps[k]);
            }
            transform::fft(taps,true,fft_plan);
            for(std::size_t i=0;i<g.n;++i)weights[i]+=std::norm(taps[(i+g.n/2)%g.n]);
        }
        const auto peak=std::ranges::max(weights);
        auto ordered=weights;
        const auto median=ordered.begin()+g.n/2;
        std::nth_element(ordered.begin(),median,ordered.end());
        const auto threshold=std::max(8.*(*median/std::numbers::ln2),.02*peak);
        for(auto& energy:weights)energy=std::max(0.,energy-threshold);
        const auto total=std::accumulate(weights.begin(),weights.end(),0.);
        if(total<=0.)return 0.;
        double accumulated=0.;
        int low=-1,high=0;
        for(std::size_t i=0;i<g.n;++i) {
            accumulated+=weights[i];
            if(low<0&&accumulated>=.05*total)low=static_cast<int>(i);
            if(accumulated>=.95*total) {high=static_cast<int>(i);break;}
        }
        const auto half_aperture=static_cast<int>(g.n/4);
        const auto middle=static_cast<int>(g.n/2);
        const auto span=high-low;
        if(span<static_cast<int>(g.n/64)||span>=2*half_aperture)return 0.;
        const auto shift=std::clamp((low+high)/2-middle,-half_aperture/2,half_aperture/2);
        const auto energy=[&](int center) {
            return std::accumulate(weights.begin()+center-half_aperture,weights.begin()+center+half_aperture,0.);
        };
        return energy(middle+shift)>=.97*energy(middle)?shift:0.;
    }
    std::optional<BlockFit> corroborated_wire_opening(const std::vector<C>& last,double last_start) const {
        if(!stationary_wire_alignment()||stop_token.stop_requested())return {};
        // The narrow fit excluded the held tones on both observations.
        // The earlier one also precedes the three impulse-fitting tiles.
        // Their independent keystream coordinates corroborate one fixed
        // acquisition geometry. Neither tile supplies nonce data.
        constexpr std::size_t separation=4;
        const auto earlier_start=last_start-separation*g.n*period;
        if(earlier_start-g.radius*period<this->first+16)return {};
        const auto verifies=[&](const std::vector<C>& observed,std::uint64_t ordinal,const BlockFit& fit) {
            return gain_is_present(fit)&&verify(observed,WaveformDomain::opening,ordinal,signature,fit,
                scaled_marker_errors(signature.size(),continuity_errors));
        };
        const auto last_fit=fit_block(last,WaveformDomain::opening,block-1);
        if(!verifies(last,block-1,last_fit))return {};
        const auto prior=spectrum(earlier_start,period);
        const auto ordinal=block-1-separation;
        const auto prior_fit=fit_block(prior,WaveformDomain::opening,ordinal);
        if(!verifies(prior,ordinal,prior_fit))return {};
        return last_fit;
    }
    void acquire() {
        pending=false;
        const auto& opening_observer=preamble_observer?preamble_observer:observer;
        if(track_channel) {
            // Start at nominal clock if changes in the opening channel
            // make the common clock fit unreliable. The per-tile servo
            // refines the result from fresh channel observations.
            period=1.;
            const bool clock_fitted=fit_clock();
            if(clock_fitted)state.opening={OpeningStage::tracking,{},(period-1)*1e6};
            if(p.ofdm_long_delay)candidate+=long_delay_opening_center()*period;
            const auto errors=p.ofdm_long_delay?continuity_errors:signature_errors;
            const auto attempts=p.ofdm_long_delay?
                std::min<std::size_t>(3,p.ofdm_training_blocks-opening_pair_offset-2):1;
            unsigned corroborated_tiles=0;
            unsigned weak_tiles=0,weak_errors=0;
            for(unsigned back=0;back<attempts;++back) {
                const auto ordinal=block-1-back;
                const auto first=candidate+((p.ofdm_training_blocks-1-back)*g.n+.5*g.memory)*period;
                auto observed=spectrum(first,period,false);
                auto fit=fit_block(observed,WaveformDomain::opening,ordinal);
                const auto raw_bin_noise=moving_bin_noise(observed,fit,WaveformDomain::opening,ordinal);
                if(p.ofdm_long_delay)equalize_long_delay(first,WaveformDomain::opening,ordinal,observed,fit);
                select_tracking_signatures(fit.response);
                observe_opening_symbols(observed,fit,opening_observer);
                // Every opening tone is independently addressed. Like a
                // terminal, the opening can hold out the strongest known
                // tones outside both the tracking and noise fits. DATA still
                // verifies only its dedicated timing bank.
                const auto& held=p.ofdm_long_delay&&!radio_audio_channel(p.channel)?
                    terminal_signature:signature;
                const auto evidence=measure_marker(observed,WaveformDomain::opening,ordinal,held,fit);
                if(!evidence.confirms(scaled_marker_errors(held.size(),errors))) {
                    if(!p.ofdm_long_delay)continue;
                    const auto per_tile_limit=scaled_marker_errors(held.size(),corroboration_errors);
                    const bool corroborated=evidence.confirms(per_tile_limit)&&
                        ++corroborated_tiles>=corroboration_tiles;
                    if(!radio_audio_channel(p.channel)&&
                       evidence.confirms(scaled_marker_errors(held.size(),soft_evidence_errors))) {
                        ++weak_tiles;
                        weak_errors+=evidence.errors;
                    }
                    if(!corroborated) {
                        if(weak_tiles<corroboration_tiles)continue;
                        // Each independent held tile passed the residual and
                        // individual sign gates at the same servo origin.
                        // The combined fair-sign Hoeffding bound must beat the
                        // two-tile bound by a factor of four to cover the three
                        // possible pairs and one triple of held tiles.
                        const auto signs_per_tile=2.*held.size();
                        const auto two_tile_excess=signs_per_tile/2.-per_tile_limit;
                        const auto all_signs=weak_tiles*signs_per_tile;
                        const auto all_excess=all_signs/2.-weak_errors;
                        const auto two_tile_exponent=2.*corroboration_tiles*
                            two_tile_excess*two_tile_excess/signs_per_tile;
                        if(2.*all_excess*all_excess/all_signs<two_tile_exponent+2.*std::numbers::ln2)continue;
                    }
                }

                // Estimate raw in-band noise from the independent observation
                // bank; never update the quiet floor from silence or DATA fades.
                raw_noise=raw_bin_noise/g.n;
                quiet_band_energy=raw_noise*g.n*g.active.size();
                moving_reference=fit.clock_response.empty()?std::move(fit.response):std::move(fit.clock_response);
                locked=true;
                state.opening.stage=OpeningStage::tracking;
                next_window=candidate+p.ofdm_training_blocks*g.n*period;
                state.clock_error_ppm=(period-1)*1e6;state.symbols=block;
                return;
            }
            return reject_opening();
        }
        if(!fit_clock()||!fit_channel())return reject_opening();
        state.opening={OpeningStage::tracking,{},(period-1)*1e6};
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
        BlockFit opening_fit{common,delay,{},{},0.};
        select_tracking_signatures();
        double correction=0.;
        if(!gain_is_present(opening_fit)||
            !verify(verification,WaveformDomain::opening,block-1,check,opening_fit,
                scaled_marker_errors(check.size(),signature_errors))) {
            if(const auto corroborated=corroborated_wire_opening(verification,verification_start)) {
                opening_fit=*corroborated;
            } else {
                const auto aligned=fit_known_tile_alignment(verification,WaveformDomain::opening,block-1,opening_fit,false);
                if(!aligned) {
                    observe_opening_symbols(verification,opening_fit,opening_observer);
                    return reject_opening();
                }
                opening_fit=*aligned;
                // Correct a sample-origin step without adapting the clock rate.
                correction=aligned->delay;
            }
        }
        observe_opening_symbols(verification,opening_fit,opening_observer);
        const auto corrected_start=verification_start+correction*period;
        // The initial lookahead may not contain the entire shifted tile.
        // In that case keep the original observed aperture and model the
        // phase ramp. The quiet estimate remains capped by measured noise.
        const bool shifted_available=correction!=0.&&received>=corrected_start+g.n*period+18;
        calibrate_quiet(shifted_available?corrected_start:verification_start,opening_fit.gain,
            shifted_available?0.:opening_fit.delay);
        locked=true;
        next_window=candidate+p.ofdm_training_blocks*g.n*period+
            (correction==0.?opening_fit.delay*.8:correction*period);
        state.clock_error_ppm=(period-1)*1e6;state.symbols=block;
    }
    std::vector<double> pilot_residuals(std::span<const C> observed,std::span<const std::size_t> bins,
                                        WaveformDomain domain,const BlockFit& fit) const {
        std::vector<double> residuals;
        residuals.reserve(bins.size());
        for(const auto k:bins)
            residuals.push_back(std::norm(observed[k]-block_response(fit,k)*known(domain,block,k)));
        return residuals;
    }
    double bin_noise(std::size_t k,std::span<const std::size_t> bins,
                     std::span<const double> residuals,const BlockFit& fit,
                     bool stationary_data_confidence=false) const {
        const auto nearest=static_cast<std::size_t>(std::lower_bound(bins.begin(),bins.end(),k)-bins.begin());
        const auto first=nearest>2?nearest-2:0;
        const auto past=std::min(bins.size(),nearest+3);
        double error=0.;
        for(auto i=first;i<past;++i)error+=residuals[i];
        const auto floor=p.ofdm_long_delay?std::max(fit.equalized_noise,variance[k]):
            track_channel?raw_noise*g.n:variance[k];
        const auto count=past-first;
        if(!count)return floor;
        const auto local=error/count;
        if(!stationary_data_confidence||track_channel||p.ofdm_long_delay)return std::max(floor,local);
        // The full-band training residual is not a white-noise floor: room
        // noise and distortion can be much stronger in one frequency range.
        // Use nearby held-out timing tones for stationary DATA confidence.
        // These one-sided 95% variance factors assume independent complex
        // Gaussian residuals; correlated or non-Gaussian errors are not
        // thereby guaranteed to meet that confidence.
        constexpr std::array<double,6> upper_factor{0.,19.50,5.63,3.67,2.93,2.54};
        return std::max(1e-20,local*upper_factor[std::min<std::size_t>(count,5)]);
    }
    void acquire_nonce(const std::vector<C>& observed,bool present,double timing_evidence,
                       bool soft_evidence,const BlockFit& fit) {
        auto soft=std::span(nonce_soft).first(g.nonce_bits);
        const auto demap=[&](const std::vector<C>& spectrum,const BlockFit& fit) {
            const auto llr_limit=p.ofdm_long_delay?long_delay_llr_limit:24.;
            std::array<double,22> metrics{};
            const auto residuals=g.interleaved()?pilot_residuals(spectrum,g.verify,WaveformDomain::timing,fit):
                std::vector<double>{};
            const auto tile=block-first_nonce_tile(p);
            for(std::size_t i=0;i<g.nonce_labels_per_tile()*g.nonce_observations();++i) {
                auto offset=g.nonce_label(i,tile)*g.bps;
                const auto k=g.nonce_bin(i,tile,nominal_nonce_tiles(p));
                const auto h=block_response(fit,k);
                const auto power=std::norm(h);
                const auto noise=g.interleaved()?bin_noise(k,g.verify,residuals,fit):
                    track_channel?raw_noise*g.n:variance[k];
                const auto mask=context->label(WaveformDomain::nonce,block,k,g.bps);
                std::fill(metrics.begin(),metrics.end(),0.);
                if(power>1e-20)
                    square_qam_soft_demodulate(p.constellation,spectrum[k]/h,std::span(metrics).first(g.bps));
                for(std::size_t j=0;j<g.bps&&offset<soft.size();++j,++offset) {
                    const auto sign=(mask>>(g.bps-1-j))&1U?-1.:1.;
                    soft[offset]+=static_cast<float>(std::clamp(sign*metrics[j]*power/noise,-llr_limit,llr_limit));
                }
            }
        };
        std::optional<detail::WireNonce> nonce;
        const bool stationary=stationary_alignment();
        if(stationary) {
            if(present) {
                demap(observed,fit);
                nonce=detail::decode_waveform_nonce_gmd(soft,stop_token);
            }
            if(nonce)track_clock(fit);
            else {
                const auto aligned=fit_known_tile_alignment(observed,WaveformDomain::nonce,block,fit,present);
                if(!aligned||!verify(observed,WaveformDomain::timing,block,signature,*aligned,
                    scaled_marker_errors(signature.size(),continuity_errors)))return reject_opening();
                std::ranges::fill(soft,0.F);
                if(stationary_wire_alignment()) {
                    // Dense QAM cannot rely on a phase correction of an
                    // aperture spanning a sample insertion or deletion.
                    // Re-read just this scheduled tile at the proposed origin.
                    const auto shifted=next_window+aligned->delay*period;
                    if(shifted-g.radius*period<this->first+16||
                       received<shifted+(g.n+g.radius)*period+18)return reject_opening();
                    const auto revised=spectrum(shifted,period);
                    const auto revised_fit=fit_block(revised,WaveformDomain::timing,block);
                    if(!gain_is_present(revised_fit)||!verify(revised,WaveformDomain::timing,block,signature,revised_fit,
                        scaled_marker_errors(signature.size(),continuity_errors)))return reject_opening();
                    demap(revised,revised_fit);
                } else demap(observed,*aligned);
                nonce=detail::decode_waveform_nonce_gmd(soft,stop_token);
                if(nonce)next_window+=aligned->delay*period;
            }
        } else {
            if(!present&&nominal_nonce_tiles(p)==1)return reject_opening();
            if(soft_evidence)demap(observed,fit);
            if(present) {
                nonce_timing_evidence=nonce_timing_threshold;
                track_clock(fit);
            } else nonce_timing_evidence+=timing_evidence;
        }
        next_window+=g.n*period;
        ++block;
        ++state.symbols;
        if(block!=acoustic_ofdm::preamble_symbols(p))return;
        if(!stationary) {
            if(nonce_timing_evidence<nonce_timing_threshold)return reject_opening();
            nonce=g.interleaved()?detail::decode_waveform_nonce_gmd(soft,stop_token):detail::decode_waveform_nonce(soft);
        }
        if(!nonce)return reject_opening();
        context=context->with_nonce(*nonce);
        // The training candidate is already several tiles into the opening.
        // Move from that verified boundary back to the primary waveform start.
        const auto prefix=double(first_nonce_tile(p)-p.ofdm_training_blocks)*g.n;
        publish_waveform_timing(*context,*nonce,candidate-prefix*period,g.memory*period+.002*prefix+2.);
        for(auto& bank:opening_references)bank.clear();
        nonce_pending=false;
        state.acquired=true;
        state.opening={};
        completion.arm(observed_tick(next_window));
    }
    bool align_narrow_comb_origin(double first,WaveformDomain domain,std::vector<C>& observed,BlockFit& fit) {
        // A shift by N/4 aliases on the fitting comb. It rotates the held
        // tones (1 mod 4) by a quarter turn. Screen those independently
        // addressed tones before fitting a displaced current aperture.
        for(const auto direction:{1,-1}) {
            const auto displacement=fit.delay_center+direction*double(g.n)/p.ofdm_pilot_stride;
            if(std::abs(displacement)>g.radius)continue;
            const auto start=first+displacement*period;
            if(start-g.radius*period<this->first+16)continue;
            const auto alias=measure_marker(observed,signature,fit,[&](auto k) {
                return known(domain,block,k)*C{0.,-double(direction)};
            });
            // The rotated evidence only proposes a fit. A window crossing
            // the step can lose signs that the displaced fit restores.
            if(!alias.confirms(scaled_marker_errors(signature.size(),soft_evidence_errors)))continue;
            const auto support=start+(g.n+g.radius)*period+18;
            if(received<support) {
                alias_support=support;
                return false;
            }
            auto saved_equalizer=equalizer;
            auto saved_variance=variance;
            auto revised=spectrum(start,period,false);
            auto fitted=fit_block(revised,domain,block);
            equalize_long_delay(start,domain,block,revised,fitted);
            auto held=strongest(marker_tones,fitted.response);
            const auto proof=measure_marker(revised,domain,block,held,fitted);
            if(proof.confirms(scaled_marker_errors(held.size(),continuity_errors))&&
               proof.residual*alias.signal<.9*alias.residual*proof.signal) {
                next_window+=displacement*period;
                moving_reference=fitted.clock_response;
                pending_origin_shift.reset();
                signature=std::move(held);
                observed=std::move(revised);
                fit=std::move(fitted);
                return true;
            }
            equalizer=std::move(saved_equalizer);
            variance=std::move(saved_variance);
            break;
        }
        return false;
    }
    std::vector<C> smooth_acoustic_data_channel(BlockFit& fit) const {
        if(previous_data_response.empty()||previous_data_block!=block-1)return {};
        std::vector<C> cross(g.n);
        double prior_power=0.,present_power=0.;
        for(auto k:g.track) {
            cross[k]=fit.response[k]*std::conj(previous_data_response[k]);
            prior_power+=std::norm(previous_data_response[k]);
            present_power+=std::norm(fit.response[k]);
        }
        const auto [lag,corr]=delay_fit(cross,g.track,4.);
        const auto coherent_power=std::norm(corr);
        // Use the preceding raw estimate only when the pilots show a
        // coherent response after phase and sample alignment. The previous
        // tile contributes at most 40% of the fit, so a valid current
        // response still dominates. Held marker and noise tones stay
        // outside this estimate. The oscillator servo uses the raw fit.
        if(!std::isfinite(coherent_power)||!std::isfinite(lag)||
           prior_power<=1e-20||present_power<=1e-20||
           !(coherent_power>.10*prior_power*present_power))return {};
        auto raw=fit.response;
        auto rotation=corr/std::abs(corr)*std::polar(1.,-2*pi*g.first*lag/g.n);
        const auto step=std::polar(1.,-2*pi*lag/g.n);
        for(auto k:g.active) {
            fit.response[k]=.60*raw[k]+.40*previous_data_response[k]*rotation;
            fit.response[g.n-k]=std::conj(fit.response[k]);
            rotation*=step;
        }
        return raw;
    }
    std::optional<DataGainEvidence> measure_data_gain(std::span<const C> observed,
                                                     const BlockFit& fit,double origin) const {
        const auto start=std::floor(origin)-interpolation_left;
        const auto end=std::floor(origin+(g.n-1)*period)+interpolation_right+1;
        if(!(start>=first&&end<=received&&start<end))return {};
        double residual=0.,signal=0.;
        // Use the same held bank for every measurement. Aggregate in received
        // units so dividing by a near-null carrier cannot dominate the result.
        // The raw tracking fit contains no input outside this FFT aperture.
        for(auto k:marker_tones) {
            const auto expected=fit.response[k]*known(WaveformDomain::timing,block,k);
            signal+=std::norm(expected);
            residual+=std::norm(observed[k]-expected);
        }
        if(!(signal>1e-16&&std::isfinite(signal)&&residual>0.&&std::isfinite(residual)))return {};
        const auto evm=std::sqrt(residual/signal);
        if(!std::isfinite(evm))return {};
        return DataGainEvidence{{static_cast<std::uint64_t>(start),static_cast<std::uint64_t>(end)},evm};
    }
    void process_block() {
        if(block==std::numeric_limits<std::uint64_t>::max())throw Error("Acoustic OFDM block counter exhausted");
        alias_support=0.;
        const auto first=next_window+(track_channel?.5*g.memory*period:0.);
        auto y=spectrum(first,period,!track_channel);
        const auto domain=refresh?WaveformDomain::frame:WaveformDomain::timing;
        auto fit=fit_block(y,domain,block);
        const auto gain_evidence=p.ofdm_long_delay&&!refresh&&!nonce_pending?
            measure_data_gain(y,fit,first):std::nullopt;
        const bool acoustic_data=p.ofdm_long_delay&&!refresh&&!nonce_pending&&
            (p.channel==Channel::acoustic||p.channel==Channel::acoustic_short);
        if(p.ofdm_long_delay) {
            std::optional<double> raw_noise_calibration;
            bool coding_fit=false;
            if(acoustic_data) {
                raw_noise_calibration=moving_bin_noise(y,fit,domain,block);
                double predicted_power=0.;
                for(auto k:noise_tones)predicted_power+=std::norm(fit.response[k]);
                // A raw estimator with less than ten percent RMS residual
                // can resolve individual taps without a noise prior. Measure
                // this on separate noise tones before doing any smoothing.
                coding_fit=predicted_power>1e-20&&
                    *raw_noise_calibration*noise_tones.size()>=.01*predicted_power;
            }
            auto raw=coding_fit?smooth_acoustic_data_channel(fit):std::vector<C>{};
            if(!raw.empty())raw_noise_calibration.reset();
            equalize_long_delay(first,domain,block,y,fit,coding_fit,raw_noise_calibration);
            if(!raw.empty())fit.clock_response=std::move(raw);
            // Path gains can change between tiles. Choose verification
            // tones using the current fit from the separate tracking comb.
            signature=strongest(marker_tones,fit.response);
        }
        const auto marker=measure_marker(y,domain,block,signature,fit);
        bool present=gain_is_present(fit)&&marker.confirms(scaled_marker_errors(signature.size(),continuity_errors));
        bool alignment_step=!present&&tracks_narrow_origin()&&align_narrow_comb_origin(first,domain,y,fit);
        if(alias_support>received)return;
        if(alignment_step)present=true;
        // At most one quarter wrong among the smallest bank of 128 random
        // signs has Hoeffding bound exp(-16). Short stationary tiles contribute
        // that weaker coding evidence once their nonce fixes the schedule.
        // Clock and echo tracking still use the strong gate.
        const bool short_stationary_body=!p.ofdm_long_delay&&uses_short_acoustic_waveform(p)&&
            g.interleaved()&&!nonce_pending&&signature.size()>=signature_tones;
        const bool weak_evidence=!present&&!refresh&&(p.ofdm_long_delay||short_stationary_body)&&
            marker.confirms(scaled_marker_errors(signature.size(),soft_evidence_errors));
        bool soft_evidence=present||weak_evidence;
        if(nonce_pending) {
            if(soft_evidence)observe_opening_symbols(y,fit,preamble_observer);
            // Compare a 1/4 sign-error alternative with fair signs on the
            // held-out bank. The longest split nonce has twelve independently
            // addressed tiles, so the subset union bound is 4095 exp(-80).
            // Clock updates use strong tiles.
            const auto timing_evidence=p.ofdm_long_delay&&soft_evidence&&gain_is_present(fit)?
                std::max(0.,2.*signature.size()*std::log(1.5)-marker.errors*std::log(3.)):0.;
            acquire_nonce(y,present,timing_evidence,soft_evidence,fit);
            if(locked&&!state.acquired&&present)state.opening.clock_error_ppm=state.clock_error_ppm;
            return;
        }
        if(refresh) {
            // Only this scheduled known tile participates: no alternate
            // epoch, ordinal, or historical observation is reconsidered.
            if(auto aligned=fit_known_tile_alignment(y,WaveformDomain::frame,block,fit,present)) {
                next_window+=aligned->delay*period;
                fit=std::move(*aligned);
                present=true;alignment_step=true;
            }
        }
        if(!refresh) {
            if(auto aligned=fit_stationary_data_origin(y,fit,present)) {
                // This captured aperture can straddle the origin step.
                // Keep its coding positions as erasures and use the new
                // origin for the next tile at the existing clock rate.
                next_window+=aligned->delay*period;
                fit=std::move(*aligned);
                present=true;
                soft_evidence=false;
                // Preserve this tile when the corrected aperture is fully
                // observed and its independent timing word verifies again.
                if(repaired_data_lookahead()&&
                   first+(fit.delay-g.radius)*period>=this->first+16&&
                   received>=first+(fit.delay+g.n+g.radius)*period+18) {
                    auto revised=spectrum(first+fit.delay*period,period);
                    auto fitted=fit_block(revised,WaveformDomain::timing,block);
                    if(gain_is_present(fitted)&&verify(revised,WaveformDomain::timing,block,signature,fitted,
                        scaled_marker_errors(signature.size(),continuity_errors))) {
                        y=std::move(revised);
                        fit=std::move(fitted);
                        soft_evidence=true;
                    }
                }
                alignment_step=true;
                clear_decision_history();
            }
        }
        if(refresh&&!present) {
            auto terminal_y=p.ofdm_long_delay?spectrum(first,period,false):y;
            auto terminal=fit_block(terminal_y,WaveformDomain::terminal,block);
            bool confirmed=false;
            if(p.ofdm_long_delay&&!radio_audio_channel(p.channel)) {
                // On a clean path the raw terminal can fit well even when
                // inverting the transmit skirt produces ringing into the
                // quiet tail. Use a stricter held check for the direct fit.
                const auto held=strongest(terminal_candidates,terminal.response);
                const auto proof=measure_marker(terminal_y,WaveformDomain::terminal,block,held,terminal);
                confirmed=gain_is_present(terminal)&&proof.confirms(scaled_marker_errors(held.size(),signature_errors))&&
                    proof.residual<.25*proof.signal;
            }
            if(!confirmed) {
                if(p.ofdm_long_delay)equalize_long_delay(first,WaveformDomain::terminal,block,terminal_y,terminal);
                if(p.ofdm_long_delay&&!terminal_candidates.empty())
                    terminal_signature=strongest(terminal_candidates,terminal.response);
                const auto& end_signature=terminal_signature.empty()?signature:terminal_signature;
                const bool narrow_terminal=gain_is_present(terminal)&&verify(terminal_y,WaveformDomain::terminal,block,
                    end_signature,terminal,scaled_marker_errors(end_signature.size(),continuity_errors));
                // A terminal can be the first tile after an input-origin
                // step. Its separate mixed-residue bank confirms the wide fit.
                const auto aligned=fit_known_tile_alignment(terminal_y,WaveformDomain::terminal,block,terminal,narrow_terminal);
                confirmed=narrow_terminal||aligned.has_value();
            }
            if(confirmed) {
                ++state.symbols;
                complete_at_terminal(observed_tick(next_window+(g.n+overlap_lookahead())*period+18));
                return;
            }
        }
        // A verified terminal closes this waveform rather than indicating a
        // loss of servo lock. Preserve the accumulated span through that
        // authenticated physical end; unsuccessful terminal trials and all
        // ordinary erased tiles still reset it below.
        if(state.acquired&&!nonce_pending)observe_timing_lock(block,present&&!alignment_step,period);
        // A strict signature still confirms this tile on its own. Two
        // adjacent addressed timing observations can establish presence at
        // lower SNR. They use different AES addresses and held-out signs.
        // Only the current tile receives credit, and clock and equalizer
        // updates still require the strict signature.
        const bool corroborated=weak_evidence&&preceding_timing_evidence;
        // A separately held timing check can qualify the raw DATA pilot
        // snapshot for one adjacent coding fit. This does not steer the clock.
        if(acoustic_data&&(present||weak_evidence)) {
            previous_data_response=fit.clock_response;
            previous_data_block=block;
        }
        preceding_timing_evidence=present||weak_evidence;
        const auto past=observed_tick(next_window+g.n*period);
        if(present||corroborated) {
            if(grid_lock)grid_lock->reset();
            if(observe_completion(past,true,false))return;
        } else {
            const auto offset=grid_lock?grid_lock->offset(g.n):0.;
            const auto raw=spectrum(next_window+(g.memory-offset)*period,period,false);
            if(observe_unaddressed(past,raw,quiet_band_energy))return;
        }
        ++state.symbols;
        if(present)commit_pending_intervals();
        if(refresh) {
            clear_decision_history();
            if(present) {
                // An input-origin step is not oscillator frequency drift.
                if(!alignment_step)track_clock(fit);
                refresh_channel_from_known_tile();
            }
            refresh=false;++block;next_window+=g.n*period;return;
        }
        // The revised acoustic estimator uses verification tones disjoint
        // from the gain and clock fit, including in non-interleaved OFDM.
        // Other receiver paths retain their established observation bank.
        const auto stationary_data_confidence=(p.channel==Channel::acoustic||p.channel==Channel::acoustic_short)&&
            !track_channel&&!p.ofdm_long_delay&&p.constellation==4;
        const auto& noise_bins=track_channel||g.interleaved()||stationary_data_confidence?g.verify:g.track;
        const auto pilot_variance=pilot_residuals(y,noise_bins,domain,fit);
        // Use the existing weak-observation confidence cap. Strong stationary
        // tiles retain their full weight when their timing is verified.
        const auto llr_limit=p.ofdm_long_delay||weak_evidence?long_delay_llr_limit:24.;
        double error=0;std::size_t count=0;
        std::array<double,22> metrics{};
        for(std::size_t lane=0;lane<g.data.size();++lane) {
            auto offset=g.data_offset(block_in_cycle,lane);
            if(offset>=g.cycle_bits)continue;
            const auto k=g.data[lane];
            const auto h=block_response(fit,k);
            const auto norm=std::norm(h);
            C value=norm>1e-30?y[k]/h:C{};
            observe(input_observer,y[k]);
            if(present&&!alignment_step)observe(observer,value);
            // Per-bin channel equalization and its noise variance.
            // Deep fades receive small LLRs instead of amplified confidence.
            // Estimate residual in RECEIVED-bin units before dividing by H.
            // A global post-equalization floor misses noise amplification in
            // deep frequency-selective fades and yields confidently wrong bits.
            const auto nv=bin_noise(k,noise_bins,pilot_variance,fit,stationary_data_confidence)/std::max(norm,1e-30);
            if(diagnostic)try{diagnostic({block,(block-acoustic_ofdm::preamble_symbols(p))/(g.blocks+1)*g.cycle_bits+offset,k,value,nv,norm,state.clock_error_ppm,fit.delay,soft_evidence});}catch(...){}
            unsigned closest=0;
            const auto observed=soft_evidence&&std::isfinite(value.real())&&std::isfinite(value.imag())&&std::isfinite(nv);
            if(observed)closest=square_qam_soft_demodulate(p.constellation,value,std::span(metrics).first(g.bps));
            error+=std::norm(value-qam(p.constellation,closest));++count;
            const auto mask=context->label(WaveformDomain::data,block,k,g.bps);
            for(std::size_t j=0;j<g.bps&&offset<g.cycle_bits;++j,++offset) {
                const auto polarity=(mask>>(g.bps-1-j))&1U?-1.:1.;
                if(observed)cycle_soft[offset]+=static_cast<float>(
                    std::clamp(polarity*metrics[j]/std::max(nv,1e-8),-llr_limit,llr_limit));
            }
        }
        // Coding evidence can survive a fade below tracking confidence.
        // A later strict marker or the scored loss-of-lock policy still
        // decides physical completion independently of these intervals.
        cycle_has_evidence|=soft_evidence;
        if(present) {
            const auto start=std::max(0.,next_window);
            const auto end=next_window+g.n*period;
            if(end>start)
                state.last_present_signal=ReceivedSignalRange{static_cast<std::uint64_t>(std::ceil(start)),
                    static_cast<std::uint64_t>(std::floor(end))};
            if(!alignment_step) {
                if(gain_evidence)state.data_gain=gain_evidence;
                state.evm=std::sqrt(error/std::max<std::size_t>(count,1));
                ++state.evm_revision;
                if(track_channel) {
                    if(!p.ofdm_long_delay)select_tracking_signatures(fit.response);
                }
                else if(state.evm<.45*std::sqrt(6./(p.constellation-1)))track_echo(y,fit.delay,fit.gain);
                else clear_decision_history();
                // Track relative ADC/DAC clock motion using independent pilots.
                track_clock(fit);
            }
        } else clear_decision_history();
        ++block;++block_in_cycle;next_window+=g.n*period;
        if(g.interleaved()) {
            // Every interval draws observations from all scheduled tiles.
            if(block_in_cycle==g.blocks) {
                if(cycle_has_evidence)commit_pending_intervals();
                report_ready_intervals(g.cycle_intervals,cycle_has_evidence);
            }
        } else {
            const auto ready=std::min(g.cycle_bits,block_in_cycle*g.data.size()*g.bps)/physical_interval_bits;
            report_ready_intervals(ready,present);
        }
        if(block_in_cycle==g.blocks) {
            block_in_cycle=soft_count=0;
            refresh=true;
            cycle_has_evidence=false;
            std::ranges::fill(cycle_soft,0.F);
        }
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

    ShortBlockEqualizer::Tile moving_spectrum(double origin,double sample_period) const {
        ShortBlockEqualizer::Tile spectrum;
        for(std::size_t i=0;i<g.n;++i)spectrum[i]=sample_at(origin+i*sample_period);
        moving->transform.apply(spectrum,false);
        return spectrum;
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
        // must survive an independent address check.
        if(!moving_fit_window(ordinal,anchors))return false;
        for(std::size_t i=0;i<2;++i) {
            const auto held=ordinal+ShortBlockEqualizer::output_first_tile+i;
            if(!std::isfinite(moving_presence(rx.equalized[i],held,WaveformDomain::terminal,g.verify)))return false;
        }
        return true;
    }

    bool moving_verify_terminal(std::uint64_t ordinal) {
        unsigned verified=0;
        for(std::size_t bank=0;bank<MovingOfdmSchedule::terminal_banks;++bank) {
            const auto start=ordinal+bank*MovingOfdmSchedule::terminal_bank_tiles;
            if(moving_terminal_bank(start)&&++verified==2)return true;
        }
        return false;
    }

    bool moving_observe_completion(std::uint64_t ordinal,bool present) {
        const auto& rx=*moving;
        if(rx.terminal)return false;
        const auto& clock=rx.lock->clock;
        const auto past=observed_tick(clock.sample(ordinal+1));
        if(present) {
            return observe_completion(past,true,false);
        }
        const auto noise=g.n*g.active.size()*rx.lock->raw_noise_variance;
        const auto raw=moving_spectrum(clock.sample(ordinal),clock.period);
        return observe_unaddressed(past,raw,noise);
    }

    void moving_data_tile(const ShortBlockEqualizer::Tile& values,std::uint64_t ordinal,bool fitted) {
        auto& rx=*moving;
        const auto cycle_tile=(ordinal-g.moving->preamble_tiles())%g.blocks;
        ++state.symbols;
        // Full frames fit the channel and clock. DATA timing coordinates
        // are independent of that fit and supply physical presence evidence.
        if(g.moving->training(cycle_tile)) {
            const bool present=rx.verified_frames[ordinal%rx.verified_frames.size()]==ordinal;
            // The following DATA tile decides whether the held timing tones
            // can bracket this scheduled training aperture on the same clock.
            if(present)observe_timing_lock(ordinal,true,rx.lock->clock.period);
            moving_observe_completion(ordinal,present);
            return;
        }
        const auto domain=WaveformDomain::timing;
        const auto variance=fitted?moving_presence(values,ordinal,domain,g.verify):std::numeric_limits<double>::infinity();
        const bool present=std::isfinite(variance);
        // DATA tiles arrive in ordinal order. Credit one missed training
        // observation only after both adjoining DATA timing checks pass.
        if(present&&cycle_tile%MovingOfdmSchedule::cadence==1&&last_timing_verified_block&&
           *last_timing_verified_block==ordinal-2)
            observe_timing_lock(ordinal-1,true,rx.lock->clock.period);
        observe_timing_lock(ordinal,present,rx.lock->clock.period);
        if(moving_observe_completion(ordinal,present))return;
        if(present) {
            commit_pending_intervals();
            const auto start=std::max(0.,rx.lock->clock.sample(ordinal));
            const auto end=rx.lock->clock.sample(ordinal+1);
            if(end>start)state.last_present_signal=ReceivedSignalRange{static_cast<std::uint64_t>(std::ceil(start)),
                static_cast<std::uint64_t>(std::floor(end))};
            state.evm=std::sqrt(variance);
            ++state.evm_revision;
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
            const auto ready=std::min<std::uint64_t>(complete,g.cycle_bits);
            report_ready_intervals(static_cast<std::size_t>(ready/physical_interval_bits),present);
        }
        if(cycle_tile+1==g.blocks){soft_count=0;std::ranges::fill(cycle_soft,0.F);}
    }

    bool moving_solve_next() {
        auto& rx=*moving;
        const auto first_tile=rx.next_tile-ShortBlockEqualizer::output_first_tile;
        const auto limit=first_tile+ShortBlockEqualizer::input_tiles;
        const auto support=[&](std::uint64_t ordinal) {
            return rx.lock->clock.sample(ordinal,ShortBlockEqualizer::receive_radius+32.);
        };
        const auto conditioning_lookahead=rx.lock->stationary?2U:0U;
        if(received<=support(limit+1+conditioning_lookahead))return false;
        if(!rx.terminal&&rx.next_terminal_trial<limit) {
            constexpr auto terminal_lookahead=MovingOfdmSchedule::terminal_tiles+
                ShortBlockEqualizer::input_tiles-MovingOfdmSchedule::terminal_bank_tiles;
            const auto terminal_support=support(rx.next_terminal_trial+terminal_lookahead+conditioning_lookahead);
            if(received<=terminal_support)return false;
            if(moving_verify_terminal(rx.next_terminal_trial)) {
                rx.terminal=rx.next_terminal_trial;
                rx.terminal_proof=static_cast<std::uint64_t>(std::floor(terminal_support))+1;
            } else rx.next_terminal_trial+=g.blocks;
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
                constexpr double frame_threshold=.065;
                if(rx.tracker.observe_frame(moving_capture(),*rx.lock,tile,domain,true)>=frame_threshold)
                    rx.verified_frames[tile%rx.verified_frames.size()]=tile;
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
            if(state.physical_complete)return false;
        }
        return !rx.terminal||rx.next_tile<*rx.terminal;
    }

    void process_moving() {
        auto& rx=*moving;
        if(!rx.lock) {
            const auto& opening_observer=preamble_observer?preamble_observer:observer;
            rx.lock=rx.tracker.advance(moving_capture(),opening_observer,preamble_observer,input_observer,state.opening);
            if(!rx.lock) {discard_audio(rx.tracker.oldest_input_needed());return;}
            state.acquired=true;
            publish_waveform_timing(rx.lock->waveform,rx.lock->nonce,rx.lock->clock.sample(0));
            state.clock_error_ppm=(rx.lock->clock.period-1.)*1e6;
            state.opening={};
            completion.arm(observed_tick(rx.lock->clock.sample(rx.next_tile)));
        }
        while((!rx.terminal||rx.next_tile<*rx.terminal)&&moving_solve_next()) {}
        if(rx.terminal&&rx.next_tile>=*rx.terminal)complete_at_terminal(rx.terminal_proof);
        const auto retain=rx.lock->clock.sample(rx.next_tile, -4.*g.n);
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
                const auto extra=!refresh&&(!nonce_pending||stationary_wire_alignment())?repaired_data_lookahead():0;
                if(received<next_window+(g.n+overlap_lookahead()+extra)*period+18||received<alias_support)break;
                process_block();
            } else if(pending) {
                if(reserve_opening_pending&&next_search<=reserve_opening_last_search) {
                    if(received<next_search) {
                        preview_opening_candidate();
                        break;
                    }
                    search();
                    continue;
                }
                reserve_opening_pending=false;
                const auto center_allowance=p.ofdm_long_delay?g.n/8:0;
                if(received<candidate+(p.ofdm_training_blocks*g.n+overlap_lookahead()+center_allowance)*1.001+20) {
                    preview_opening_candidate();
                    break;
                }
                acquire();
            } else {
                if(received<next_search)break;
                search();
            }
        }
        const auto extra=repaired_data_lookahead();
        const auto history=std::max(grid_lock?std::max(g.radius+extra,g.n):g.radius+extra,
            tracks_narrow_origin()?2*g.radius:0);
        const auto provisional_delay=reserve_opening_pending?g.memory+std::ceil((reserve_opening_lead_tiles+8)*g.n*.0003):0.;
        const auto keep=locked?std::max(0.,next_window-history*1.001-32):pending?std::max(0.,candidate-g.radius-32-provisional_delay):
            std::max(0.,static_cast<double>(next_search-opening_window())-g.memory);
        discard_audio(static_cast<std::uint64_t>(std::min<double>(received,keep)));
    }
    std::size_t consume(std::span<const float> values) {
        if(eof)throw Error("Acoustic samples supplied after EOF");
        // Interpolation uses signed sample coordinates; preserve room for its
        // tap offsets and floating-point coordinate rounding near the limit.
        const auto limit=static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())-8*g.n;
        if(values.size()>limit||received>limit-values.size())throw Error("Acoustic OFDM sample coordinate overflow");
        for(auto v:values)if(!std::isfinite(v))throw Error("Nonfinite acoustic PCM");
        std::size_t offset=0;
        while(offset<values.size()&&!state.physical_complete) {
            const auto batch=std::min<std::size_t>(g.n/2,values.size()-offset);
            ingest(values.subspan(offset,batch));
            offset+=batch;
        }
        return offset;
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
                   DiagnosticObserver d,WaveformSettings settings,bool track_channel,std::stop_token stop,
                   SymbolObserver preamble)
    :impl_(std::make_unique<Impl>(p,std::move(s),std::move(o),std::move(i),std::move(d),std::move(settings),
        track_channel,stop,std::move(preamble))){}
Receiver::~Receiver()=default;
void Receiver::push(std::span<const float> values){(void)consume(values);}
std::size_t Receiver::consume(std::span<const float> values){return impl_->consume(values);}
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
    std::size_t opening_bytes=0;
    for(const auto& bank:rx.opening_references) {
        opening_bytes+=bank.capacity()*sizeof(Impl::OpeningReference);
        for(const auto& reference:bank)opening_bytes+=reference.spectrum.capacity()*sizeof(C);
    }
    const auto grid_bytes=rx.grid_lock?rx.grid_lock->workspace_bytes():0;
    const auto data_fit_bytes=rx.p.ofdm_long_delay&&
        (rx.p.channel==Channel::acoustic||rx.p.channel==Channel::acoustic_short)?
        (rx.previous_data_response.capacity()+2*rx.g.n)*sizeof(C):0;
    return sizeof(Impl)+grid_bytes+(rx.pcm.capacity()+rx.cycle_soft.capacity())*sizeof(float)+
        (rx.equalizer.capacity()+rx.channel.capacity()+rx.moving_reference.capacity()+rx.decision_waveform.capacity()+
            std::max(15*rx.g.n,rx.equalizer_size+2*rx.g.n))*sizeof(C)+
        data_fit_bytes+(rx.variance.capacity()+rx.impulse.capacity()+rx.decision_input.capacity()+
            rx.g.memory+1+3*rx.g.n)*sizeof(double)+rx.fft_plan.working_bytes()+opening_bytes+
        (rx.terminal_candidates.capacity()+rx.terminal_signature.capacity()+rx.alignment_signature.capacity()+rx.marker_tones.capacity()+
            rx.noise_tones.capacity())*sizeof(std::size_t);
}
}
