#include "datapump/fast/modem.hpp"
#include "acoustic_ofdm.hpp"
#include "coherent_quiet_observer.hpp"
#include "fsk_receiver.hpp"
#include "fsk_schedule.hpp"
#include "fsk_transmitter.hpp"
#include "filter_history.hpp"
#include "single_carrier_waveform.hpp"
#include "sync_keystream.hpp"
#include "ssb_inverse.hpp"
#include "ssb_receiver.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <deque>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <type_traits>

namespace datapump::fast {
namespace {
using Complex = std::complex<double>;
constexpr double pi = std::numbers::pi;
double radius(const Profile& p) { return detail::single_carrier_pulse_radius(p); }
std::size_t spacing(const Profile& p) { return p.pilot_spacing_symbols; }
std::size_t pilot_length(const Profile&) { return capacity_pilot_symbols; }
std::size_t marker_length(const Profile& p) {
    return p.frame_marker==FrameMarker::unique?ssb_capacity_marker_symbols:sync_symbols;
}
std::size_t detected_marker_index(const Profile& p,std::size_t position) {
    // Acquisition and coherent refinement use the leading sync word. The
    // sample ages below address that prefix even when the transmitted frame
    // marker carries the longer unique word.
    (void)p;
    return position;
}
std::size_t marker_size(const Profile& p,std::size_t index) { return index%p.marker_spacing_intervals==0 ? marker_length(p) : 0; }
constexpr std::size_t coherent_training_symbols=2048;
std::size_t emitted_training_symbols(const Profile& p) {
    const auto words=std::ceil(minimum_preamble_seconds(p)*p.symbol_rate/sync_symbols);
    return std::max(coherent_training_symbols, static_cast<std::size_t>(words)*sync_symbols);
}
constexpr unsigned table_resolution = 2048;
constexpr std::size_t endpoint_symbols=64;
constexpr double endpoint_timing_step=.08;
constexpr int endpoint_timing_steps=2;
unsigned label_bits(unsigned order) {
    for(unsigned bits=2;bits<=22;bits+=2)if(order==(1u<<bits))return bits;
    throw std::invalid_argument("fast constellation must be a power of four in 4..4194304");
}
Profile validated(Profile p) {validate(p);return p;}
ValidatedIntervalSink validated_sink(IntervalSink sink) {
    if(!sink)throw std::invalid_argument("fast receiver requires an interval sink");
    return [submit=std::move(sink)](std::span<const float> soft,bool) -> std::optional<ValidatedCapacityCycle> {
        submit(soft);
        return std::nullopt;
    };
}
std::size_t low_rate_decimation(const Profile& p) {return detail::single_carrier_low_rate_decimation(p);}
// A bounded anti-alias cascade before the long low-baud RRC. The desired
// baseband occupies at most 0.024 of the final sample rate, well inside every
// half-band stage's flat passband. Odd half-band taps are exactly zero except
// the center, so each decimated output needs only 33 real-weight products.
struct HalfBandDecimator {
    static constexpr std::size_t length=63;
    std::array<Complex,length> history{};
    std::size_t position=0;
    bool phase=false;
    static const std::array<double,length>& coefficients() {
        static const auto values=[] {
            std::array<double,length> result{};
            double total=0;
            for(std::size_t i=0;i<length;++i) {
                const auto offset=static_cast<int>(i)-static_cast<int>(length/2);
                const auto window=.42+.5*std::cos(2*pi*offset/(length-1))+.08*std::cos(4*pi*offset/(length-1));
                result[i]=offset==0?.5:offset%2?std::sin(pi*.5*offset)/(pi*offset)*window:0;
                total+=result[i];
            }
            for(auto& value:result)value/=total;
            return result;
        }();
        return values;
    }
    bool push(Complex input,Complex& output) {
        const auto latest=position;
        history[position]=input;
        if(++position==length)position=0;
        phase=!phase;
        if(phase)return false;
        const auto& taps=coefficients();
        output=0;
        for(std::size_t i=0;i<length;i+=2) {
            const auto index=latest>=i?latest-i:latest+length-i;
            output+=history[index]*taps[i];
        }
        const auto middle=latest>=length/2?latest-length/2:latest+length-length/2;
        output+=history[middle]*taps[length/2];
        return true;
    }
};
Complex pilot(const Profile& p,std::size_t index) {
    return detail::square_qam_pilot_point(p.constellation,index);
}
double qam_reference_energy(unsigned order) {
    return std::norm(detail::square_qam_sync_point(order,0));
}
template<std::size_t Count>
std::array<unsigned,Count> make_sync_quadrants(std::size_t offset,bool repeated_pair) {
    const auto& stream=detail::sync_keystream();
    std::size_t cursor=offset;
    const auto random_quadrant=[&] {
        while(stream[cursor]>=252)++cursor;
        return static_cast<unsigned>(stream[cursor++]%4);
    };
    const auto choose_different=[&](unsigned previous) {
        auto quadrant=random_quadrant();
        if(quadrant==previous) {
            while(stream[cursor]>=255)++cursor;
            quadrant=(previous+1+stream[cursor++]%3)%4;
        }
        return quadrant;
    };
    std::array<unsigned,Count> result{};
    result[0]=random_quadrant();
    for(std::size_t index=1;index<Count;++index)
        result[index]=repeated_pair&&index==1?result[0]:choose_different(result[index-1]);
    if(result.back()==result.front()) {
        while(stream[cursor]>=255)++cursor;
        const auto choice=static_cast<unsigned>(stream[cursor++]%3);
        unsigned count=0;
        for(unsigned candidate=0;candidate<4;++candidate)if(candidate!=result.front())
            if(count++==choice)result.back()=candidate;
    }
    return result;
}
std::array<Complex,ssb_capacity_marker_symbols> sync_table() {
    std::array<Complex,ssb_capacity_marker_symbols> result{};
    const auto quadrants=make_sync_quadrants<ssb_capacity_marker_symbols>(0,false);
    constexpr double v=.7071067811865475244;
    const auto point=[&](unsigned quadrant) {
        return Complex{(quadrant&1)?-v:v,(quadrant&2)?-v:v};
    };
    for(std::size_t index=0;index<result.size();++index)result[index]=point(quadrants[index]);
    return result;
}
const std::array<unsigned,capacity_pilot_symbols>& timing_pilot_quadrants() {
    static const auto result=make_sync_quadrants<capacity_pilot_symbols>(4096,true);
    return result;
}
const std::array<unsigned,endpoint_symbols>& endpoint_quadrants() {
    static const auto result=make_sync_quadrants<endpoint_symbols>(8192,false);
    return result;
}
const auto marker=sync_table();
double interpolation_weight(double coordinate) {
    constexpr unsigned resolution=2048;
    static const auto table=[] {
        std::array<double,16*resolution+2> values{};
        for(std::size_t i=0;i<values.size();++i) {
            const auto t=static_cast<double>(i)/resolution;
            values[i]=(i?std::sin(pi*t)/(pi*t):1.)*(.42+.5*std::cos(pi*t/16)+.08*std::cos(2*pi*t/16));
        }
        return values;
    }();
    const auto position=std::abs(coordinate)*resolution;
    const auto i=static_cast<std::size_t>(position);
    const auto fraction=position-static_cast<double>(i);
    return table[i]+fraction*(table[i+1]-table[i]);
}
}

namespace detail {
Complex square_qam_sync_point(unsigned order,std::size_t index,bool rotation) {
    const auto bits=label_bits(order);
    static const auto tables=[] {
        std::array<std::array<Complex,ssb_capacity_marker_symbols>,11> result{};
        for(unsigned slot=0;slot<result.size();++slot) {
            const auto order=1u<<(2*(slot+1));
            const auto axis_bits=label_bits(order)/2;
            const auto side=1u<<axis_bits;
            const auto scale=std::sqrt(2.*(order-1)/3.);
            unsigned first=0,second=0;
            double best_error=std::numeric_limits<double>::infinity();
            double best_target_error=std::numeric_limits<double>::infinity();
            for(unsigned a=0;a<side/2;++a)for(unsigned b=0;b<side/2;++b) {
                const auto x=(2.*(side/2+a)+1-side)/scale;
                const auto y=(2.*(side/2+b)+1-side)/scale;
                const auto error=std::abs(x*x+y*y-1.);
                const auto target_error=std::abs(x-.7071067811865475244)+std::abs(y-.7071067811865475244);
                if(error<best_error-1e-12||(std::abs(error-best_error)<1e-12&&target_error<best_target_error)) {
                    first=a;second=b;best_error=error;best_target_error=target_error;
                }
            }
            for(std::size_t index=0;index<marker.size();++index) {
                const auto source=marker[index];
                const auto swap=bool(index&1);
                const auto small=swap?second:first;
                const auto large=swap?first:second;
                const auto i_positive=side/2+small;
                const auto q_positive=side/2+large;
                const auto i_level=source.real()>0?i_positive:side-1-i_positive;
                const auto q_level=source.imag()>0?q_positive:side-1-q_positive;
                const auto i_gray=i_level^(i_level>>1),q_gray=q_level^(q_level>>1);
                result[slot][index]=square_qam_point(order,(i_gray<<axis_bits)|q_gray);
            }
        }
        return result;
    }();
    const auto slot=bits/2-1;
    const auto value=tables[slot][index%marker.size()];
    return rotation?Complex{-value.imag(),value.real()}:value;
}
Complex square_qam_pilot_point(unsigned order,std::size_t index) {
    const auto bits=label_bits(order);
    static const auto tables=[] {
        std::array<std::array<Complex,capacity_pilot_symbols>,11> result{};
        const auto& quadrants=timing_pilot_quadrants();
        const auto quadrant=[](Complex point) {
            return static_cast<unsigned>(point.real()<0.)|static_cast<unsigned>(point.imag()<0.)<<1;
        };
        std::size_t repeated_index=0;
        for(std::size_t index=0;index<capacity_pilot_symbols;++index) {
            if(index==1)continue;
            const auto required_parity=index&1;
            for(std::size_t candidate=0;candidate<marker.size();++candidate) {
                if(quadrant(marker[candidate])==quadrants[index]&&candidate%2==required_parity) {
                    repeated_index=index==0?candidate:repeated_index;
                    break;
                }
            }
        }
        for(unsigned slot=0;slot<result.size();++slot) {
            const auto order=1u<<(2*(slot+1));
            for(std::size_t index=0;index<capacity_pilot_symbols;++index) {
                std::size_t selected=repeated_index;
                if(index>=2) {
                    const auto required_parity=index&1;
                    for(std::size_t candidate=0;candidate<marker.size();++candidate)
                        if(quadrant(marker[candidate])==quadrants[index]&&candidate%2==required_parity) {
                            selected=candidate;break;
                        }
                }
                result[slot][index]=square_qam_sync_point(order,selected);
            }
        }
        return result;
    }();
    return tables[bits/2-1][index%capacity_pilot_symbols];
}
Complex square_qam_terminator_point(unsigned order,std::size_t index) {
    const auto bits=label_bits(order);
    static const auto tables=[] {
        std::array<std::array<Complex,endpoint_symbols>,11> result{};
        const auto& quadrants=endpoint_quadrants();
        const auto quadrant=[](Complex point) {
            return static_cast<unsigned>(point.real()<0.)|static_cast<unsigned>(point.imag()<0.)<<1;
        };
        for(unsigned slot=0;slot<result.size();++slot) {
            const auto order=1u<<(2*(slot+1));
            for(std::size_t index=0;index<endpoint_symbols;++index) {
                for(std::size_t candidate=0;candidate<marker.size();++candidate) {
                    if(quadrant(marker[candidate])==quadrants[index]&&candidate%2==index%2) {
                        result[slot][index]=square_qam_sync_point(order,candidate);
                        break;
                    }
                }
            }
        }
        return result;
    }();
    return tables[bits/2-1][index%endpoint_symbols];
}

SingleCarrierSchedule::SingleCarrierSchedule(const Profile& p):
    bits_per_symbol(label_bits(p.constellation)),
    constellation(p.constellation),
    data_symbols((physical_interval_bits+bits_per_symbol-1)/bits_per_symbol),
    pilot_stride(spacing(p)),pilot_count(pilot_length(p)),
    marker_cadence(p.marker_spacing_intervals),
    marker_span(marker_length(p)),
    training_count(coherent_training_symbols) {
    if(p.acoustic_ofdm)throw std::invalid_argument("single-carrier schedule requires a single-carrier profile");
}
std::size_t SingleCarrierSchedule::marker_symbols(std::size_t ordinal) const {
    return ordinal%marker_cadence==0?marker_span:0;
}
std::size_t SingleCarrierSchedule::interval_symbols(std::size_t ordinal) const {
    return marker_symbols(ordinal)+data_symbols+((data_symbols+pilot_stride-1)/pilot_stride)*pilot_count;
}
std::size_t SingleCarrierSchedule::total_interval_symbols(std::size_t count) const {
    if(!count)return 0;
    const auto markers=(count-1)/marker_cadence+1;
    const auto payload=interval_symbols(0)-marker_span;
    if(markers>std::numeric_limits<std::size_t>::max()/marker_span ||
       count>(std::numeric_limits<std::size_t>::max()-markers*marker_span)/payload)
        throw std::overflow_error("fast interval symbol count overflow");
    return count*payload+markers*marker_span;
}
Complex SingleCarrierSchedule::training_symbol(std::size_t k) const {
    if(k>=training_count)throw std::out_of_range("single-carrier training position out of range");
    // Distinct from the alignment word, preserving the public preamble.
    return square_qam_sync_point(constellation,((k%sync_symbols)*17+9)%sync_symbols,true);
}
SingleCarrierSchedule::Position SingleCarrierSchedule::position(std::size_t ordinal,std::size_t k) const {
    if(k>=interval_symbols(ordinal))throw std::out_of_range("single-carrier interval position out of range");
    const auto marker_count=marker_symbols(ordinal);
    // Extended SSB and compact acoustic markers use their full public table.
    if(k<marker_count)return {Kind::marker,square_qam_sync_point(constellation,k)};
    const auto local=k-marker_count;
    const auto group=local/(pilot_stride+pilot_count);
    const auto within=local%(pilot_stride+pilot_count);
    const auto start=group*pilot_stride;
    const auto available=std::min(pilot_stride,data_symbols-start);
    if(within>=available) {
        const auto index=within-available;
        return {Kind::pilot,square_qam_pilot_point(constellation,index)};
    }
    const auto bit_offset=(start+within)*bits_per_symbol;
    return {Kind::data,{},bit_offset,static_cast<unsigned>(std::min<std::size_t>(bits_per_symbol,physical_interval_bits-bit_offset))};
}
Complex square_qam_point(unsigned order,unsigned label) {
    const auto axis_bits=label_bits(order)/2,side=1u<<axis_bits;
    auto i=label>>axis_bits,q=label&(side-1);
    for(unsigned shift=1;shift<axis_bits;shift<<=1) {i^=i>>shift;q^=q>>shift;}
    const auto scale=std::sqrt(2.*(order-1)/3.);
    return {(2.*i+1-side)/scale,(2.*q+1-side)/scale};
}
double single_carrier_pulse_radius(const Profile& p) {
    return std::ceil(6.4/p.rolloff);
}
std::size_t single_carrier_low_rate_decimation(const Profile& p) {
    if(p.acoustic_ofdm || p.symbol_rate>=1000)return 1;
    std::size_t factor=1;
    while(static_cast<double>(p.sample_rate)/(2*factor)>=32*p.symbol_rate)factor*=2;
    return factor;
}
RrcPulseTable::RrcPulseTable(double rolloff,double support):
    radius_(support),values_(static_cast<std::size_t>(support*table_resolution)+2) {
    for(std::size_t i=0;i<values_.size();++i)
        values_[i]=root_raised_cosine(static_cast<double>(i)/table_resolution,rolloff);
}
double RrcPulseTable::operator()(double t) const {
    t=std::abs(t);
    if(t>radius_)return 0;
    const auto coordinate=t*table_resolution;
    const auto i=static_cast<std::size_t>(coordinate);
    const auto fraction=coordinate-static_cast<double>(i);
    return values_[i]*(1-fraction)+values_[i+1]*fraction;
}
double RrcPulseTable::slope(double t) const {
    if(t==0 || std::abs(t)>radius_)return 0;
    const auto i=static_cast<std::size_t>(std::abs(t)*table_resolution);
    const auto slope=(values_[i+1]-values_[i])*table_resolution;
    return t<0?-slope:slope;
}
} // namespace detail

std::vector<Complex> square_qam_constellation(unsigned order) {
    const auto axis_bits=label_bits(order)/2;
    const auto side=1u<<axis_bits;
    const auto scale=std::sqrt(2.*(order-1)/3.);
    std::vector<Complex> result(order);
    for(unsigned i=0;i<side;++i)for(unsigned q=0;q<side;++q) {
        const auto label=((i^(i>>1))<<axis_bits)|(q^(q>>1));
        result[label]={ (2.*i+1-side)/scale,(2.*q+1-side)/scale };
    }
    return result;
}
unsigned square_qam_soft_demodulate(unsigned order,Complex value,std::span<double> metrics) {
    const auto bps=label_bits(order);
    if(metrics.size()!=bps)throw std::invalid_argument("QAM metric count must equal label bits");
    if(!std::isfinite(value.real()) || !std::isfinite(value.imag()))throw std::invalid_argument("nonfinite QAM value");
    std::array<double,22> zeros{},ones{};
    unsigned closest=0;
    // Exact max-log distances factor into two Gray PAM axes.
    // Each Gray bit changes on boundaries of runs of equal labels:
    // its opposite value's nearest point is at one of two adjacent
    // run boundaries. This needs O(log M), not an M-point scan.
    const auto axis_bits=label_bits(order)/2;
    const auto side=1u<<axis_bits;
    const auto scale=std::sqrt(2.*(order-1)/3.);
    for(unsigned axis=0;axis<2;++axis) {
        const auto coordinate=axis?value.imag():value.real();
        const auto index=static_cast<int>(std::clamp(std::round((coordinate*scale+side-1)*.5),0.,static_cast<double>(side-1)));
        const auto selected=static_cast<unsigned>(index)^(static_cast<unsigned>(index)>>1);
        const auto distance=[&](int level) {
            const auto delta=coordinate-(2.*level+1-side)/scale;
            return delta*delta;
        };
        const auto nearest=distance(index);
        for(unsigned bit=0;bit<axis_bits;++bit) {
            const auto run=1<<(axis_bits-1-bit);
            const auto upper=run+2*run*((index+run)/(2*run));
            const auto lower=upper-2*run-1;
            double opposite=std::numeric_limits<double>::infinity();
            if(lower>=0)opposite=distance(lower);
            if(upper<static_cast<int>(side))opposite=std::min(opposite,distance(upper));
            const auto one=(selected&(1u<<(axis_bits-1-bit)))!=0;
            zeros[axis*axis_bits+bit]=one?opposite:nearest;
            ones[axis*axis_bits+bit]=one?nearest:opposite;
        }
        closest=(closest<<axis_bits)|selected;
    }
    for(unsigned bit=0;bit<bps;++bit)metrics[bit]=zeros[bit]-ones[bit];
    return closest;
}
double root_raised_cosine(double t,double alpha) {
    if(!std::isfinite(t) || !std::isfinite(alpha) || alpha<=0 || alpha>1)
        throw std::invalid_argument("invalid root-raised-cosine coordinate/rolloff");
    if(std::abs(t)<1e-10)return 1+alpha*(4/pi-1);
    if(std::abs(std::abs(4*alpha*t)-1)<1e-8)
        return alpha/std::sqrt(2.)*((1+2/pi)*std::sin(pi/(4*alpha))+(1-2/pi)*std::cos(pi/(4*alpha)));
    return (std::sin(pi*t*(1-alpha))+4*alpha*t*std::cos(pi*t*(1+alpha)))/(pi*t*(1-16*alpha*alpha*t*t));
}
std::size_t interval_symbols(const Profile& p,std::size_t index) {
    validate(p);
    if(p.modulation==ModulationFamily::fsk)return fsk::interval_symbols(p,index);
    if(p.acoustic_ofdm)return acoustic_ofdm::interval_symbols(p,index);
    return detail::SingleCarrierSchedule(p).interval_symbols(index);
}
std::size_t total_interval_symbols(const Profile& p,std::size_t count) {
    validate(p);
    if(p.modulation==ModulationFamily::fsk)return fsk::Schedule(p).total_interval_symbols(count);
    if(p.acoustic_ofdm)return count?acoustic_ofdm::transmission_samples(p,count)/(p.ofdm_fft_size+p.ofdm_prefix_samples)-acoustic_ofdm::preamble_symbols(p)-1:0;
    return detail::SingleCarrierSchedule(p).total_interval_symbols(count);
}
std::size_t pulse_tail_symbols(const Profile& p) {validate(p);if(p.modulation==ModulationFamily::fsk)return 0;return p.acoustic_ofdm?acoustic_ofdm::pulse_tail_symbols(p):static_cast<std::size_t>(2*radius(p));}
std::size_t preamble_symbols(const Profile& p) {
    validate(p);
    if(p.modulation==ModulationFamily::fsk)return fsk::preamble_symbols(p);
    return p.acoustic_ofdm?acoustic_ofdm::preamble_symbols(p):emitted_training_symbols(p);
}
std::uint64_t transmission_samples(const Profile& p,std::size_t count) {
    validate(p);
    if(p.modulation==ModulationFamily::fsk)return fsk::transmission_samples(p,count);
    if(p.acoustic_ofdm)return acoustic_ofdm::transmission_samples(p,count);
    const auto overhead=preamble_symbols(p)-1+pulse_tail_symbols(p);
    const auto scheduled=total_interval_symbols(p,count);
    if(count&&scheduled>std::numeric_limits<std::size_t>::max()-endpoint_symbols)
        throw std::overflow_error("Fast terminator symbol count overflow");
    const auto data=scheduled+(count?endpoint_symbols:0);
    if(data>std::numeric_limits<std::size_t>::max()-overhead)
        throw std::overflow_error("Fast transmission symbol count overflow");
    const auto samples=std::floor(static_cast<double>(data+overhead)*p.sample_rate/p.symbol_rate)+1;
    if(samples>=static_cast<double>(std::numeric_limits<std::uint64_t>::max()))
        throw std::overflow_error("Fast transmission sample count overflow");
    return static_cast<std::uint64_t>(samples);
}
std::uint64_t end_silence_samples(const Profile& p) {
    validate(p);
    if(p.modulation==ModulationFamily::fsk)return fsk::end_silence_samples(p);
    if(!p.acoustic_ofdm)return detail::coherent_quiet_tail_samples(p);
    const auto block=static_cast<double>(p.ofdm_fft_size+p.ofdm_prefix_samples);
    // Cover six seconds of complete blocks at the tracked clock extremes,
    // plus acquisition-window/prefix offset and one complete guard block.
    const auto absent_blocks=std::ceil(6.*p.sample_rate/(block*.999));
    return std::max(static_cast<std::uint64_t>(p.sample_rate)*25/4,
        static_cast<std::uint64_t>(std::ceil((absent_blocks+2)*block*1.001))+32);
}

struct Transmitter::Impl {
    Profile config;
    detail::SingleCarrierSchedule schedule;
    IntervalReader source;
    SymbolObserver observer;
    detail::RrcPulseTable pulse;
    std::array<std::uint8_t,physical_interval_bits> bits{};
    std::deque<std::pair<std::uint64_t,Complex>> history;
    std::uint64_t sample=0, symbol=0;
    std::size_t training=0, position=0, interval_index=0;
    std::size_t terminal_position=0;
    const std::size_t emitted_training;
    double sps,omega;
    double pulse_radius;
    std::size_t low_rate_factor=1;
    std::int64_t grid_index=-1;
    std::array<Complex,4> grid_values{};
    Complex carrier=1,carrier_step=1;
    bool ended=false,done=false,have_interval=false,terminating=false;
    std::uint64_t last_symbol=0;
    Impl(Profile p,IntervalReader reader,SymbolObserver observe):config(p),schedule(p),source(std::move(reader)),observer(std::move(observe)),
        pulse(p.rolloff,radius(p)),emitted_training(emitted_training_symbols(p)),
        sps(p.sample_rate/p.symbol_rate),omega(2*pi*p.carrier_hz/p.sample_rate),pulse_radius(radius(p)) {
        validate(p);
        if(!source)throw std::invalid_argument("fast transmitter requires an interval source");
        low_rate_factor=low_rate_decimation(p);
        if(low_rate_factor>1)carrier_step=std::polar(1.,omega);
    }
    bool next(Complex& output) {
        if(training<emitted_training) {
            // Training differs from the alignment word so it cannot announce a
            // spurious interval before the first real alignment boundary.
            output=schedule.training_symbol(training%sync_symbols);
            ++training; return true;
        }
        if(!have_interval) {
            if(!terminating) {
                if(!source(bits)) {
                    if(interval_index==0)return false;
                    terminating=true;
                } else {
                    if(std::any_of(bits.begin(),bits.end(),[](auto bit){return bit>1;}))
                        throw std::invalid_argument("fast interval source supplied a non-bit");
                    have_interval=true; position=0;
                }
            }
            if(terminating) {
                if(terminal_position>=endpoint_symbols)return false;
                output=detail::square_qam_terminator_point(config.constellation,terminal_position++);
                return true;
            }
        }
        const auto slot=schedule.position(interval_index,position);
        if(slot.kind!=detail::SingleCarrierSchedule::Kind::data)output=slot.known_value;
        else {
            unsigned label=0;
            for(unsigned b=0;b<slot.bit_count;++b)label=(label<<1)|bits[slot.bit_offset+b];
            label<<=schedule.bits_per_symbol-slot.bit_count;
            output=detail::square_qam_point(config.constellation,label);
            if(observer)try{observer(static_cast<std::complex<float>>(output));}catch(...){}
        }
        if(++position==schedule.interval_symbols(interval_index)) {have_interval=false;++interval_index;}
        return true;
    }
    Complex grid_baseband(std::int64_t index) {
        if(index<0)return 0;
        const auto time=static_cast<double>(index)*low_rate_factor;
        while(!ended && static_cast<double>(symbol)*sps<=time+1e-9) {
            Complex point;
            if(next(point)){history.emplace_back(symbol,point);last_symbol=symbol;++symbol;}
            else ended=true;
        }
        while(!history.empty() && time-static_cast<double>(history.front().first)*sps>2*pulse_radius*sps)
            history.pop_front();
        Complex shaped=0;
        for(const auto& [position,point]:history)
            shaped+=point*pulse(time/sps-static_cast<double>(position)-pulse_radius);
        return shaped;
    }
    template<class Sample>
    Sample project(Complex value) const {
        if constexpr(std::is_same_v<Sample,float>)
            return static_cast<float>(config.amplitude*value.real());
        else
            return static_cast<std::complex<float>>(config.amplitude*value);
    }
    template<class Sample>
    std::size_t read_low_rate(std::span<Sample> out) {
        if(grid_index<0) {
            grid_index=0;
            for(std::size_t i=0;i<grid_values.size();++i)grid_values[i]=grid_baseband(static_cast<std::int64_t>(i)-1);
        }
        std::size_t written=0;
        for(auto& value:out) {
            const auto index=static_cast<std::int64_t>(sample/low_rate_factor);
            while(grid_index<index) {
                std::move(grid_values.begin()+1,grid_values.end(),grid_values.begin());
                ++grid_index;grid_values.back()=grid_baseband(grid_index+2);
            }
            if(ended && static_cast<double>(sample)>static_cast<double>(last_symbol)*sps+2*pulse_radius*sps){done=true;break;}
            const auto f=static_cast<double>(sample%low_rate_factor)/low_rate_factor;
            // Four-point Lagrange interpolation of an oversampled, very narrow
            // baseband; carrier samples and external sample counts stay at Fs.
            const auto shaped=grid_values[0]*(-f*(f-1)*(f-2)/6)+
                grid_values[1]*((f+1)*(f-1)*(f-2)/2)+
                grid_values[2]*(-(f+1)*f*(f-2)/2)+grid_values[3]*((f+1)*f*(f-1)/6);
            value=project<Sample>(shaped*carrier);
            ++sample;++written;
            if(sample%4096==0)carrier=std::polar(1.,omega*static_cast<double>(sample));
            else carrier*=carrier_step;
        }
        return written;
    }
    template<class Sample>
    std::size_t read(std::span<Sample> out) {
        if(done||out.empty())return 0;
        if(low_rate_factor>1)return read_low_rate(out);
        std::size_t written=0;
        for(auto& value:out) {
            while(!ended && static_cast<double>(symbol)*sps<=static_cast<double>(sample)+1e-9) {
                Complex point;
                if(next(point)) { history.emplace_back(symbol,point);last_symbol=symbol;++symbol; }
                else ended=true;
            }
            if(ended && static_cast<double>(sample)>static_cast<double>(last_symbol)*sps+2*pulse_radius*sps) {done=true;break;}
            while(!history.empty() && static_cast<double>(sample)-static_cast<double>(history.front().first)*sps>2*pulse_radius*sps)
                history.pop_front();
            Complex shaped=0;
            for(const auto& [index,point]:history)
                shaped+=point*pulse(static_cast<double>(sample)/sps-static_cast<double>(index)-pulse_radius);
            value=project<Sample>(shaped*std::polar(1.,omega*static_cast<double>(sample)));
            ++sample;++written;
        }
        return written;
    }
};

namespace {
// A short decision-feedback filter can cancel trailing intersymbol
// interference without a long linear inverse through a cable channel null.
// It is admitted only by independent public marker prediction.
struct WireDecisionFeedback {
    static constexpr std::size_t feedforward_count=21;
    static constexpr std::size_t feedback_count=24;
    using Input=std::array<Complex,feedforward_count+feedback_count>;
    static constexpr auto width=feedforward_count+feedback_count;
    Input weights{};
    std::array<Complex,feedback_count> history{};
    std::size_t cursor=0;

    void observe(Complex value) {
        history[cursor]=value;
        cursor=(cursor+1)%history.size();
    }
    void populate_history(Input& input) const {
        for(std::size_t k=0;k<history.size();++k)
            input[feedforward_count+k]=history[(cursor+history.size()-1-k)%history.size()];
    }
    std::pair<Complex,Complex> project(const Input& input) const {
        Complex observed{},feedback{};
        for(std::size_t k=0;k<feedforward_count;++k)observed+=weights[k]*input[k];
        for(std::size_t k=feedforward_count;k<input.size();++k)feedback+=weights[k]*input[k];
        return {observed,feedback};
    }
    void adapt(const Input& input,Complex error) {
        if(std::norm(error)>.2)return;
        double power=.01;
        for(const auto value:input)power+=std::norm(value);
        const auto step=.2*error/power;
        for(std::size_t k=0;k<input.size();++k)weights[k]+=step*std::conj(input[k]);
    }
};

// Feedback can generate nonzero decisions even on silence. Score the
// measured feedforward output against the prediction after subtracting
// the feedback contribution before it is allowed to establish presence.
struct WirePrediction {
    Complex correlation{};
    double observed_power=0.,predicted_power=0.;

    void add(Complex observed,Complex predicted) {
        correlation+=observed*std::conj(predicted);
        observed_power+=std::norm(observed);
        predicted_power+=std::norm(predicted);
    }
    bool present(std::size_t count) const {
        return observed_power>.03*count && predicted_power>.03*count &&
            std::norm(correlation)>.64*observed_power*predicted_power;
    }
};
}

struct Receiver::Impl {
    Profile config;
    IntervalSink sink;
    SymbolObserver observer;
    SymbolObserver input_observer;
    std::vector<Complex> raw,filtered;
    std::vector<double> taps;
    std::array<float,physical_interval_bits> soft{};
    std::array<Complex,1024> capacity_group{};
    std::array<Complex,21> equalizer{};
    struct PilotChannel {
        Complex gain=0.;
        double residual=0.,quality=0.;
        bool usable() const {return quality>.55 && std::norm(gain)>1e-12;}
    };
    PilotChannel previous_channel;
    std::optional<WireDecisionFeedback> wire_feedback;
    std::unique_ptr<detail::CoherentQuietObserver> public_quiet;
    detail::CoherentQuietWord public_pilot_filter;
    std::stop_token coherent_stop;
    bool public_anchor_initialized=false;
    mutable bool capture_public_endpoints=false;
    mutable std::optional<std::pair<double,double>> public_endpoint_range;
    WirePrediction wire_pilot_prediction;
    std::vector<HalfBandDecimator> decimators;
    static constexpr std::size_t equalizer_size=21;
    ModemProgress state;
    unsigned bps;
    const bool local_tracking;
    std::size_t low_rate_factor;
    double processing_rate,sps,omega;
    std::uint64_t sample=0,input_sample=0;
    std::optional<std::uint64_t> completion_input_tick;
    Complex mixer=1,mixer_step=1;
    bool eof=false,locked=false,marker_good=false,marker_present=false;
    bool terminal_candidate=false,terminal_boundary_checked=false;
    double terminal_watch_until=0.;
    bool capacity_pilot_present=true,capacity_interval_present=false;
    double next_time=0,clock_period=0,phase=0,frequency=0,gain=1;
    double next_input_time=0;
    double noise_variance=.001;
    double best_quality=0,best_time=0,candidate_until=0;
    double next_wire_fit=0;
    std::size_t position=0, interval_index=0;
    double marker_end=0;
    std::size_t pending_absent_intervals=0;
    Complex pilot_correlation=0;
    double pilot_energy=0,pilot_error=0,group_phase_anchor=0;
    unsigned pilot_disagreements=0;
    struct Correlation { double quality=0; Complex gain=0; double energy=0; };
    Impl(Profile p,IntervalSink target,SymbolObserver observe,SymbolObserver observe_input,
         std::optional<ChannelBounds> quiet_bounds={},
         std::stop_token cancel={}):config(p),sink(std::move(target)),observer(std::move(observe)),
        input_observer(std::move(observe_input)),
        coherent_stop(cancel),
        bps(label_bits(p.constellation)),local_tracking(detail::uses_local_qam_tracking(p)),
        low_rate_factor(low_rate_decimation(p)),
        processing_rate(static_cast<double>(p.sample_rate)/low_rate_factor),sps(processing_rate/p.symbol_rate),
        omega(2*pi*p.carrier_hz/p.sample_rate),clock_period(sps) {
        validate(p);
        equalizer[equalizer_size/2]=1.;
        if(!sink)throw std::invalid_argument("fast receiver requires an interval sink");
        for(auto factor=low_rate_factor;factor>1;factor/=2)decimators.emplace_back();
        if(low_rate_factor>1)mixer_step=std::polar(1.,-omega);
        const auto half=static_cast<std::size_t>(std::ceil(radius(p)*sps));
        taps.resize(2*half+1);raw.resize(taps.size());
        for(std::size_t k=0;k<taps.size();++k)
            taps[k]=root_raised_cosine((static_cast<double>(k)-static_cast<double>(half))/sps,p.rolloff)/sps;
        filtered.resize(static_cast<std::size_t>(std::ceil((marker_length(p)+32+coherent_training_symbols)*sps))+64);
        const auto bounds=quiet_bounds?quiet_bounds:detail::coherent_receiver_bounds(p,{});
        if(!bounds)throw Error("Fast standard coherent receiver has no supported channel envelope");
        public_quiet=std::make_unique<detail::CoherentQuietObserver>(p,*bounds,low_rate_factor,
            static_cast<std::uint64_t>(raw_filter_delay()));
        filtered.resize(std::max(filtered.size(),public_quiet->history_capacity()));
    }
    std::uint64_t input_samples() const noexcept {return low_rate_factor==1?sample:input_sample;}
    double raw_filter_delay() const noexcept {
        // Each half-band stage delays 31 of its own input ticks and emits on
        // its second input. The matched-filter center is in decimated ticks.
        constexpr auto half_band_delay=HalfBandDecimator::length/2-1;
        return static_cast<double>(taps.size()/2*low_rate_factor+half_band_delay*(low_rate_factor-1));
    }
    double raw_center(double time) const noexcept {return time*low_rate_factor-raw_filter_delay();}
    void note_public_endpoint(double endpoint) const {
        if(!capture_public_endpoints||!std::isfinite(endpoint))return;
        if(!public_endpoint_range)public_endpoint_range={{endpoint,endpoint}};
        else {
            public_endpoint_range->first=std::min(public_endpoint_range->first,endpoint);
            public_endpoint_range->second=std::max(public_endpoint_range->second,endpoint);
        }
    }
    std::uint64_t public_source_symbol(std::size_t within) const {
        const auto before=total_interval_symbols(config,interval_index);
        const auto training=coherent_training_symbols;
        if(before>std::numeric_limits<std::uint64_t>::max()-training||
           within>std::numeric_limits<std::uint64_t>::max()-before-training)
            throw Error("Fast public source-symbol coordinate exceeds native timing");
        return training+before+within;
    }
    detail::CoherentQuietWord frozen_public_filter() const {
        detail::CoherentQuietWord result;
        result.weights.fill(0.);
        if(local_tracking) {
            result.filter_taps=1;
            result.weights[0]=1.;
        } else if(wire_feedback) {
            result.filter_taps=WireDecisionFeedback::feedforward_count;
            for(std::size_t j=0;j<result.filter_taps;++j)
                result.weights[j]=wire_feedback->weights[j]*
                    std::polar(1.,-frequency*(double(j)-double(result.filter_taps/2))*.5)/gain;
        } else {
            result.filter_taps=equalizer_size;
            for(std::size_t j=0;j<result.filter_taps;++j)result.weights[j]=equalizer[j]/gain;
        }
        return result;
    }
    void public_marker(const detail::CoherentQuietWord& frozen) {
        if(!public_quiet||!public_anchor_initialized)return;
        const auto first=public_source_symbol(0);
        for(std::size_t k=0;k<marker_length(config);++k)
            public_quiet->public_symbol(first+k,detail::square_qam_sync_point(config.constellation,k),first+k,first+k+1,frozen);
        public_quiet->tracking_hint(first+marker_length(config)-1,next_time-clock_period,
            clock_period,frequency/clock_period);
    }
    void public_pilot(std::size_t first_position,std::size_t available) {
        if(!public_quiet||!public_anchor_initialized)return;
        const auto first=public_source_symbol(first_position),end=public_source_symbol(first_position+pilot_length(config));
        for(std::size_t k=0;k<pilot_length(config);++k)
            public_quiet->public_symbol(first+k,pilot(config,k),first-available,end,public_pilot_filter);
        public_quiet->tracking_hint(first+pilot_length(config)-1,next_time,clock_period,frequency/clock_period);
    }
    Complex at(double time) const {
        constexpr int half=16;
        if(time<half || time+half>=static_cast<double>(sample))return 0;
        const auto i=static_cast<std::uint64_t>(time);
        if(sample-i+half>filtered.size())return 0;
        const auto fraction=time-static_cast<double>(i);
        Complex result=0;
        double total=0;
        for(int k=-half+1;k<=half;++k) {
            const auto t=static_cast<double>(k)-fraction;
            const auto weight=interpolation_weight(t);
            result+=filtered[(i+static_cast<std::uint64_t>(k))%filtered.size()]*weight;
            total+=weight;
        }
        return result/total;

    }
    DATAPUMP_FAST_INLINE Complex at_cubic(double time) const {
        return detail::cubic_history(filtered,sample,time);
    }
    Correlation correlation(double end,bool precise=true,double slope=0.) const {
        note_public_endpoint(end);
        Complex sum=0;double energy=0;
        const auto reference_energy=qam_reference_energy(config.constellation);
        auto rotation=slope==0.?Complex{1.,0.}:std::polar(1.,slope*(sync_symbols-1)*.5);
        const auto step=slope==0.?Complex{1.,0.}:std::polar(1.,-slope);
        for(std::size_t k=0;k<sync_symbols;++k) {
            const auto time=end-static_cast<double>(marker_length(config)-1-k)*clock_period;
            const auto point=precise?at(time):at_cubic(time);
            if(slope!=0.) {
            sum+=point*std::conj(detail::square_qam_sync_point(config.constellation,detected_marker_index(config,k)))*rotation;
                rotation*=step;
        } else sum+=point*std::conj(detail::square_qam_sync_point(config.constellation,detected_marker_index(config,k)));
            energy+=std::norm(point);
        }
        return {std::norm(sum)/(sync_symbols*reference_energy*energy+1e-30),
            sum/(sync_symbols*reference_energy),energy/sync_symbols};
    }
    bool equalize_acoustic_terminator() const {
        return !local_tracking&&(config.channel==Channel::acoustic||config.channel==Channel::acoustic_short);
    }
    bool terminator_matches(double first) const {
        double best=0.;
        const auto reference_energy=qam_reference_energy(config.constellation);
        // The room response is already tracked by DATA. Freeze its
        // feedforward filter before observing any terminal symbols.
        const auto filter=equalize_acoustic_terminator()?std::optional(frozen_public_filter()):std::nullopt;
        const auto observe=[&](double time) {
            if(!filter)return at(time);
            Complex value=0.;
            for(std::size_t j=0;j<filter->filter_taps;++j) {
                const auto offset=(static_cast<double>(j)-filter->filter_taps/2)*clock_period*.5;
                value+=filter->weights[j]*at(time+offset);
            }
            return value;
        };
        for(int timing=-endpoint_timing_steps;timing<=endpoint_timing_steps;++timing) {
            const auto start=first+timing*endpoint_timing_step*clock_period;
            std::array<Complex,endpoint_symbols/2> held{};
            Complex early=0.,late=0.;double early_energy=0.,late_energy=0.;
            for(std::size_t k=0;k<endpoint_symbols;++k) {
                const auto value=observe(start+k*clock_period);
                const auto expected=detail::square_qam_terminator_point(config.constellation,k);
                const auto corrected=value*std::conj(expected)*std::polar(1.,-frequency*static_cast<double>(k));
                if(k<endpoint_symbols/2) {early+=corrected;early_energy+=std::norm(value);}
                else {
                    held[k-endpoint_symbols/2]=value;
                    late+=corrected;late_energy+=std::norm(value);
                }
            }
            if(!(early_energy>1e-10&&late_energy>1e-10))continue;
            const auto half_energy=endpoint_symbols/2.*reference_energy;
            const auto gain=early/half_energy;
            double held_error=0.;
            for(std::size_t k=endpoint_symbols/2;k<endpoint_symbols;++k) {
                const auto value=held[k-endpoint_symbols/2];
                const auto expected=gain*detail::square_qam_terminator_point(config.constellation,k)*
                    std::polar(1.,frequency*static_cast<double>(k));
                held_error+=std::norm(value-expected);
            }
            const auto held_agreement=1.-held_error/(late_energy+1e-30);
            if(filter&&compact_acoustic_framing(config)&&config.marker_spacing_intervals==1) {
                // Explained power already includes the late correlation and
                // penalizes disagreement with the independently fitted gain.
                // Check the early coherence separately.
                const auto early_quality=std::norm(early)/(half_energy*early_energy+1e-30);
                best=std::max(best,std::min(early_quality,held_agreement));
            } else {
                const auto held_quality=std::norm(late)/(half_energy*late_energy+1e-30);
                best=std::max(best,held_quality*held_agreement);
            }
        }
        return best>.72;
    }
    double refine(double time,double radius,double slope=0.) const {
        // A fixed, bounded training timing fit; never a payload/crypto search.
        double best=time,quality=correlation(time,true,slope).quality;
        for(int i=-4;i<=4;++i) {
            const auto candidate=time+radius*static_cast<double>(i)/4;
            const auto q=correlation(candidate,true,slope).quality;
            if(q>quality) {quality=q;best=candidate;}
        }
        const auto d=radius/4;
        const auto left=correlation(best-d,true,slope).quality,right=correlation(best+d,true,slope).quality;
        const auto curvature=left-2*quality+right;
        if(curvature< -1e-9)best+=std::clamp(.5*(left-right)/curvature,-1.,1.)*d;
        return best;
    }
    struct CapacityFit {double quality=0,phase=0,frequency=0;};
    CapacityFit capacity_training_fit(double end,double period,bool preamble_only=false) const {
        note_public_endpoint(end);
        const auto training_count=coherent_training_symbols;
        const auto count=training_count+(preamble_only?0:sync_symbols)-16;
        const auto unwrap_repetition=config.channel==Channel::wire||
            (config.channel==Channel::acoustic_short&&compact_acoustic_framing(config)&&
             config.constellation==4&&config.symbol_rate>=90.&&config.symbol_rate<800.);
        std::vector<Complex> despread(count);
        Complex first=0,last=0,repeated=0;
        double energy=0;
        for(std::size_t j=0;j<count;++j) {
            const auto k=j+8;
            const auto expected=k<training_count?detail::square_qam_sync_point(config.constellation,(k*17+9)%sync_symbols,true):
                detail::square_qam_sync_point(config.constellation,detected_marker_index(config,k-training_count));
            const auto age=static_cast<double>(training_count+marker_length(config)-1-k);
            const auto value=at(end-age*period);
            despread[j]=value*std::conj(expected);energy+=std::norm(value);
            if(unwrap_repetition && j>=sync_symbols && k+8<training_count)
                repeated+=despread[j]*std::conj(despread[j-sync_symbols]);
            if(j<count/4)first+=despread[j];
            if(j>=count-count/4)last+=despread[j];
        }
        const auto separation=static_cast<double>(count-count/4);
        auto slope=std::arg(last*std::conj(first))/separation;
        if(std::norm(repeated)>0.) {
            // The short repetition measures carrier offset over a wider
            // unambiguous range. Use it to choose the whole turns between
            // the long quarter-window centers before refining the slope.
            const auto rough=std::arg(repeated)/sync_symbols;
            slope=rough+std::remainder((slope-rough)*separation,2*pi)/separation;
        }
        Complex sum=0;
        for(std::size_t j=0;j<count;++j)sum+=despread[j]*std::polar(1.,-slope*static_cast<double>(j));
        const auto intercept=std::arg(sum);
        double sx=0,sy=0,sxx=0,sxy=0;
        for(std::size_t j=0;j<count;++j) {
            const auto x=static_cast<double>(j);
            const auto y=std::arg(despread[j]*std::polar(1.,-intercept-slope*x));
            sx+=x;sy+=y;sxx+=x*x;sxy+=x*y;
        }
        slope+=(count*sxy-sx*sy)/(count*sxx-sx*sx);
        sum=0;
        for(std::size_t j=0;j<count;++j)sum+=despread[j]*std::polar(1.,-slope*static_cast<double>(j));
        const auto last_marker_age=training_count+marker_length(config)-9;
        return {std::norm(sum)/(count*qam_reference_energy(config.constellation)*energy+1e-30),
            std::arg(sum)+slope*last_marker_age,slope};
    }
    double fit_initial_capacity_clock(double end) {
        auto period=clock_period;
        double time_radius=.3*sps,period_radius=.001*sps;
        for(unsigned pass=0;pass<4;++pass) {
            for(unsigned dimension=0;dimension<2;++dimension) {
                const auto radius=dimension?period_radius:time_radius;
                const auto center=dimension?period:end;
                auto best=center;
                auto quality=capacity_training_fit(end,period).quality;
                const auto score=[&](double candidate) {
                    const double center_age=(coherent_training_symbols+sync_symbols-1)*.5+marker_length(config)-sync_symbols;
                    return dimension?capacity_training_fit(end+center_age*(candidate-period),candidate).quality:capacity_training_fit(candidate,period).quality;
                };
                for(int k=-4;k<=4;++k) {
                    const auto candidate=center+radius*k/4;
                    const auto q=score(candidate);
                    if(q>quality){quality=q;best=candidate;}
                }
                const auto step=radius/4;
                const auto left=score(best-step),right=score(best+step);
                const auto curvature=left-2*quality+right;
                if(curvature< -1e-14)best+=std::clamp(.5*(left-right)/curvature,-1.,1.)*step;
                if(dimension) {
                    best=std::clamp(best,sps*.999,sps*1.001);
                    end+=((coherent_training_symbols+sync_symbols-1)*.5+marker_length(config)-sync_symbols)*(best-period);
                    period=best;
                }
                else end=best;
            }
            time_radius*=.3;period_radius*=.3;
        }
        clock_period=period;
        return end;
    }
    void fit_capacity_equalizer(double end,bool initial=false) {
        // Solve a bounded regularized least-squares fractional-spaced filter
        // from the known marker. Decision-directed payload adaptation cannot
        // reliably bootstrap a 128x128 constellation through channel tilt.
        constexpr std::size_t n=21;
        constexpr std::size_t guard=8;
        const auto training=compact_acoustic_framing(config)&&initial?coherent_training_symbols:0;
        const auto fitting_count=training+sync_symbols;
        const auto expected=[&](std::size_t k) {return k<training?
            detail::square_qam_sync_point(config.constellation,(k*17+9)%sync_symbols,true):
            detail::square_qam_sync_point(config.constellation,detected_marker_index(config,k-training));};
        for(unsigned pass=0;pass<3;++pass) {
            std::array<std::array<Complex,n+1>,n> equations{};
            for(std::size_t k=guard;k<fitting_count-guard;++k) {
                const auto time=end-static_cast<double>(training+marker_length(config)-1-k)*clock_period;
                std::array<Complex,n> x{};
                for(std::size_t j=0;j<n;++j)x[j]=at(time+(static_cast<double>(j)-n/2)*clock_period*.5)/gain;
                const auto target=expected(k)*std::polar(1.,phase-frequency*static_cast<double>(training+marker_length(config)-1-k));
                for(std::size_t i=0;i<n;++i) {
                    for(std::size_t j=0;j<n;++j)equations[i][j]+=std::conj(x[i])*x[j];
                    equations[i][n]+=std::conj(x[i])*target;
                }
            }
            const double ridge=compact_acoustic_framing(config)?8.:1e-4;
            for(std::size_t i=0;i<n;++i)equations[i][i]+=ridge;
            equations[n/2][n]+=ridge;
            for(std::size_t i=0;i<n;++i) {
                auto pivot=i;
                for(std::size_t j=i+1;j<n;++j)if(std::norm(equations[j][i])>std::norm(equations[pivot][i]))pivot=j;
                std::swap(equations[i],equations[pivot]);
                const auto divisor=equations[i][i];
                if(std::abs(divisor)<1e-15)return;
                for(std::size_t j=i;j<=n;++j)equations[i][j]/=divisor;
                for(std::size_t row=0;row<n;++row)if(row!=i) {
                    const auto multiplier=equations[row][i];
                    for(std::size_t j=i;j<=n;++j)equations[row][j]-=multiplier*equations[i][j];
                }
            }
            for(std::size_t j=0;j<n;++j)equalizer[j]=equations[j][n];
            double sw=0,sy=0,residual=0;
            for(std::size_t k=guard;k<fitting_count-guard;++k) {
                const auto age=static_cast<double>(training+marker_length(config)-1-k);
                const auto time=end-age*clock_period;
                Complex actual=0;
                for(std::size_t j=0;j<n;++j)actual+=equalizer[j]*at(time+(static_cast<double>(j)-n/2)*clock_period*.5)/gain;
                actual*=std::polar(1.,-phase+frequency*age);
                const auto error=std::arg(actual*std::conj(expected(k)));
                sw+=1;sy+=error;
                residual+=std::norm(actual-expected(k));
            }
            phase+=sy/sw;
            noise_variance=std::clamp(residual/sw,1e-9,.3);
        }
        // Fitting residual understates prediction noise. The legacy solve
        // uses 48 samples for 21 coefficients; compact startup also uses its
        // known preamble. Estimate error on excluded known symbols, never
        // on sliced payload or marker-verification decisions.
        double held_out_error=0;unsigned held_out_count=0;
        for(std::size_t k=2;k<fitting_count-2;++k) {
            if(k>=guard&&k<fitting_count-guard)continue;
            const auto age=static_cast<double>(training+marker_length(config)-1-k);
            const auto time=end-age*clock_period;
            Complex actual=0;
            for(std::size_t j=0;j<n;++j)actual+=equalizer[j]*at(time+(static_cast<double>(j)-n/2)*clock_period*.5)/gain;
            actual*=std::polar(1.,-phase+frequency*age);
            held_out_error+=std::norm(actual-expected(k));++held_out_count;
        }
        noise_variance=std::clamp(held_out_error/held_out_count,1e-9,.3);
    }
    void emit_pending_intervals() {
        // Pending intervals retain their exact positions. Only later observed
        // signal commits them; trailing silence must not append codec slots.
        static const std::array<float,physical_interval_bits> erased{};
        for(std::size_t i=0;i<pending_absent_intervals;++i) {sink(erased);++state.intervals;}
        pending_absent_intervals=0;
    }
    bool capacity_marker_parts_present(double end) const {
        // Only a previously acquired, locally scheduled marker can use this
        // physical-presence check. A phase step can cancel the whole-word
        // sum while its known pieces still carry continuous signal. Fixed
        // quarters provide independent phase-invariant evidence; they never
        // authorize framing, refine timing, or search for a new boundary.
        constexpr std::size_t part_symbols=sync_symbols/4;
        const auto threshold=(config.channel==Channel::acoustic||config.channel==Channel::acoustic_short)?.55:.72;
        unsigned present_parts=0;
        double coherent_energy=0,total_energy=0;
        for(std::size_t begin=0;begin<sync_symbols;begin+=capacity_pilot_symbols) {
            const auto count=std::min(part_symbols,sync_symbols-begin);
            Complex sum=0;double energy=0;
            for(std::size_t k=begin;k<begin+count;++k) {
                const auto value=at(end-static_cast<double>(marker_length(config)-1-k)*clock_period);
                sum+=value*std::conj(detail::square_qam_sync_point(config.constellation,detected_marker_index(config,k)));energy+=std::norm(value);
            }
            const auto coherent=std::norm(sum);
            const auto quality=coherent/(count*qam_reference_energy(config.constellation)*energy+1e-30);
            if(quality>threshold&&energy/count>std::max(1e-12,gain*gain*.06))++present_parts;
            coherent_energy+=coherent;total_energy+=energy;
        }
        // One phase discontinuity can spoil at most one quarter. Requiring
        // three independently coherent pieces also rejects isolated fragments.
        return present_parts>=3&&coherent_energy/(part_symbols*qam_reference_energy(config.constellation)*total_energy+1e-30)>threshold;
    }
    void accept_compact_marker(double end,bool initial) {
        // This profile spends 64 known symbols fitting the channel and 128
        // separate QPSK symbols verifying it. None of the 256 checked signs
        // select timing, phase, frequency or equalizer coefficients.
        const auto old_period=clock_period,old_gain=gain,old_phase=phase;
        const auto old_frequency=frequency,old_noise=noise_variance;
        const auto old_equalizer=equalizer;
        const auto radius=(marker_good?.18:.5)*clock_period;
        auto fitted=refine(end,initial?.8:radius);
        const auto trained=initial&&capacity_training_fit(fitted,clock_period).quality>.55;
        if(trained) {
            fitted=fit_initial_capacity_clock(fitted);
            // The compact coherent path can acquire near its noise floor.
            // Shrink a noisy startup clock fit toward the local rate;
            // independently checked markers track it onward.
            const auto regularized=sps+.25*(clock_period-sps);
            fitted+=((coherent_training_symbols+sync_symbols-1)*.5+
                marker_length(config)-sync_symbols)*(regularized-clock_period);
            clock_period=regularized;
        }
        const auto fit=correlation(fitted);
        bool present=fit.quality>.55&&fit.energy>1e-12&&(initial||fit.energy>gain*gain*.06);
        if(present) {
            gain=std::abs(fit.gain);
            if(trained) {
                const auto training=capacity_training_fit(fitted,clock_period);
                phase=training.phase;frequency=training.frequency;
            } else {
                frequency=initial?0.:old_frequency;
                phase=std::arg(fit.gain)+frequency*(marker_length(config)-(sync_symbols+1)*.5);
            }
            fit_capacity_equalizer(fitted,initial);
            unsigned errors=0;double residual=0;
            const auto verify_begin=marker_length(config)>sync_symbols?sync_symbols:
                sync_symbols-capacity_pilot_symbols;
            for(std::size_t k=verify_begin;k<marker_length(config);++k) {
                const auto age=static_cast<double>(marker_length(config)-1-k);
                const auto time=fitted-age*clock_period;
                Complex value=0;
                for(std::size_t j=0;j<equalizer_size;++j)
                    value+=equalizer[j]*at(time+(static_cast<double>(j)-equalizer_size/2)*clock_period*.5)/gain;
                value*=std::polar(1.,-phase+frequency*age);
                errors+=(value.real()>0)!=(detail::square_qam_sync_point(config.constellation,k).real()>0);
                errors+=(value.imag()>0)!=(detail::square_qam_sync_point(config.constellation,k).imag()>0);
                residual+=std::norm(value-detail::square_qam_sync_point(config.constellation,k));
            }
            present=errors<=16&&residual<128;
        }
        marker_good=marker_present=present;
        if(!present) {
            clock_period=old_period;gain=old_gain;phase=old_phase;
            frequency=old_frequency;noise_variance=old_noise;equalizer=old_equalizer;
            if(initial)return;
        } else {
            emit_pending_intervals();
            if(!initial)clock_period=std::clamp(clock_period+.08*(fitted-end)/
                static_cast<double>(total_interval_symbols(config,config.marker_spacing_intervals)),sps*.999,sps*1.001);
            marker_end=fitted;group_phase_anchor=0;
        }
        capacity_interval_present=capacity_pilot_present=present;
        next_time=(present?fitted:end)+clock_period;
        state.acquired=true;locked=true;position=marker_length(config);
        state.clock_error_ppm=(clock_period/sps-1)*1e6;
        state.carrier_error_hz=frequency*config.symbol_rate/(2*pi);
        soft.fill(0);
    }
    bool wire_feedback_eligible() const {
        return config.channel==Channel::wire &&
            config.constellation<=4096 && config.symbol_rate>=4000.;
    }
    std::size_t wire_fit_workspace() const {
        if(!wire_feedback_eligible())return 0;
        constexpr auto width=WireDecisionFeedback::width;
        const auto training_scratch=(coherent_training_symbols+sync_symbols-16)*sizeof(Complex);
        const auto matrix_scratch=width*width*sizeof(Complex)+sizeof(detail::HermitianBand);
        // The long carrier-fit vector is released before the normal matrix
        // is built. Charge the largest temporary and fixed input/filter
        // frames in addition to the persistent matched-filter history.
        return std::max(training_scratch,matrix_scratch)+
            2*sizeof(WireDecisionFeedback)+2*sizeof(WireDecisionFeedback::Input);
    }
    WireDecisionFeedback::Input wire_input(const WireDecisionFeedback& filter,
            double time,double period,double angle,double slope,double scale) const {
        WireDecisionFeedback::Input input{};
        constexpr auto center=WireDecisionFeedback::feedforward_count/2;
        auto rotation=std::polar(1.,-angle+slope*center*.5);
        const auto step=std::polar(1.,-slope*.5);
        for(std::size_t k=0;k<WireDecisionFeedback::feedforward_count;++k) {
            const auto offset=(static_cast<double>(k)-center)*period*.5;
            input[k]=at(time+offset)*rotation/scale;
            rotation*=step;
        }
        filter.populate_history(input);
        return input;
    }
    double wire_repetition(double end,double period,double words,std::size_t count=128) const {
        // Use the interior of the periodic preamble. Both observations
        // include the physical channel, so no equalizer or path delay is
        // assumed to estimate the sample clock.
        Complex cross{};
        double first_power=0.,second_power=0.;
        for(std::size_t k=0;k<count;++k) {
            const auto time=end-static_cast<double>(k)*sps;
            const auto first=at_cubic(time-words*sync_symbols*period);
            const auto second=at_cubic(time);
            cross+=second*std::conj(first);
            first_power+=std::norm(first);
            second_power+=std::norm(second);
        }
        return std::norm(cross)/(first_power*second_power+1e-30);
    }
    double wire_clock_fit(double end) const {
        auto best=sps;
        const auto interior=end-(marker_length(config)+384.)*sps;
        auto quality=wire_repetition(interior,best,16.);
        auto radius=.001*sps;
        for(unsigned pass=0;pass<4;++pass) {
            const auto center=best;
            for(int k=-4;k<=4;++k) {
                const auto candidate=std::clamp(center+radius*k/4.,sps*.999,sps*1.001);
                const auto score=wire_repetition(interior,candidate,16.);
                if(score>quality){quality=score;best=candidate;}
            }
            radius*=.25;
        }
        return best;
    }
    struct WireMarker {
        WirePrediction prediction;
        Complex phase_correlation{};
        double error=0.;
        unsigned disagreements=0;
    };
    WireMarker predict_wire_marker(WireDecisionFeedback& filter,double end,double period,
                                  double angle,double slope,double scale) const {
        note_public_endpoint(end);
        WireMarker result;
        for(std::size_t k=0;k<sync_symbols;++k) {
            const auto age=static_cast<double>(sync_symbols-1-k);
            const auto input=wire_input(filter,end-age*period,period,angle-age*slope,slope,scale);
            const auto [observed,feedback]=filter.project(input);
            const auto value=observed+feedback;
            const auto expected=detail::square_qam_sync_point(config.constellation,detected_marker_index(config,k));
            result.prediction.add(observed,expected-feedback);
            result.phase_correlation+=value*std::conj(expected);
            result.error+=std::norm(value-expected);
            result.disagreements+=(value.real()>0)!=(expected.real()>0);
            result.disagreements+=(value.imag()>0)!=(expected.imag()>0);
            filter.observe(expected);
        }
        result.error/=sync_symbols;
        return result;
    }
    bool try_wire_feedback(double end) {
        if(end<next_wire_fit)return false;
        const auto interior=end-(marker_length(config)+384.)*sps;
        if(wire_repetition(interior,sps,1.)<.90 ||
           wire_repetition(end,sps,1.,sync_symbols)>.80)return false;
        // A periodic signal without a change to the alignment word cannot
        // request a solve. Also bound retries under continuing interference.
        next_wire_fit=end+std::max(4*sync_symbols*sps,.02*processing_rate);
        const auto period=wire_clock_fit(end);
        const auto carrier=capacity_training_fit(end,period,true);
        const auto scale=std::sqrt(correlation(end).energy);
        if(!(scale>1e-6))return false;
        const detail::SingleCarrierSchedule schedule(config);
        constexpr auto width=WireDecisionFeedback::width;
        constexpr auto rows=384;
        constexpr auto guard=16;
        const auto start=schedule.training_count-rows;
        WireDecisionFeedback filter;
        detail::HermitianBand normal;
        normal.reset(width,width-1);
        for(auto k=start-WireDecisionFeedback::feedback_count;k<schedule.training_count-guard;++k) {
            const auto expected=schedule.training_symbol(k);
            if(k>=start) {
                const auto age=static_cast<double>(schedule.training_count+sync_symbols-1-k);
                const auto input=wire_input(filter,end-age*period,period,carrier.phase-age*carrier.frequency,
                                            carrier.frequency,scale);
                for(std::size_t i=0;i<width;++i) {
                    const auto adjoint=std::conj(input[i]);
                    auto row=normal.lower_row(i);
                    for(std::size_t j=0;j<=i;++j)row[j]+=adjoint*input[j];
                    filter.weights[i]+=adjoint*expected;
                }
            }
            filter.observe(expected);
        }
        if(normal.factor(.02)!=detail::HermitianBand::FactorResult::complete ||
           !normal.solve_in_place(filter.weights))return false;
        for(auto k=schedule.training_count-WireDecisionFeedback::feedback_count;k<schedule.training_count;++k)
            filter.observe(schedule.training_symbol(k));
        // The marker is excluded from the fit. In addition to exact symbol
        // signs, require a coherent prediction of the observed signal.
        const auto check=predict_wire_marker(filter,end,period,carrier.phase,carrier.frequency,scale);
        if(check.disagreements || check.error>.15 || !check.prediction.present(sync_symbols))return false;
        wire_feedback=std::move(filter);
        clock_period=period;frequency=carrier.frequency;phase=carrier.phase;gain=scale;
        next_time=end+clock_period;marker_end=end;
        noise_variance=std::clamp(check.error,1e-9,.3);
        marker_good=marker_present=capacity_interval_present=capacity_pilot_present=true;
        locked=state.acquired=true;position=marker_length(config);
        state.clock_error_ppm=(clock_period/sps-1)*1e6;
        state.carrier_error_hz=frequency*config.symbol_rate/(2*pi);
        soft.fill(0);
        return true;
    }
    void accept_wire_marker(double end) {
        // Each periodic marker starts from the last observed decisions. A
        // passed marker fills all feedback positions with known symbols.
        const auto angle=phase+frequency*sync_symbols;
        auto best=end;
        auto history=*wire_feedback;
        auto check=predict_wire_marker(history,best,clock_period,angle,frequency,gain);
        for(const int direction:{-1,1}) {
            const auto candidate=end+direction*.12*clock_period;
            auto trial=*wire_feedback;
            const auto score=predict_wire_marker(trial,candidate,clock_period,angle,frequency,gain);
            if(score.error<check.error && score.prediction.present(sync_symbols)) {
                best=candidate;
                check=score;
                history=std::move(trial);
            }
        }
        marker_present=check.prediction.present(sync_symbols) && check.error<=.3;
        marker_good=marker_present && !check.disagreements;
        capacity_interval_present=capacity_pilot_present=marker_present;
        phase=angle;
        next_time=end+clock_period;
        if(marker_good) {
            emit_pending_intervals();
            *wire_feedback=std::move(history);
            // Feedforward weights remain fitted on preamble and adapted on
            // payload. Refine only a measured common phase at this marker.
            phase+=std::arg(check.phase_correlation);
            clock_period=std::clamp(clock_period+.08*(best-end)/total_interval_symbols(config,config.marker_spacing_intervals),
                                    sps*.999,sps*1.001);
            next_time=best+clock_period;marker_end=best;
            noise_variance=std::clamp(check.error,1e-9,.3);
            state.clock_error_ppm=(clock_period/sps-1)*1e6;
            state.carrier_error_hz=frequency*config.symbol_rate/(2*pi);
            group_phase_anchor=0.;
        }
        position=marker_length(config);
        soft.fill(0);
    }
    void accept_marker(double end,bool initial) {
        const auto frozen=frozen_public_filter();
        if(public_quiet&&!public_anchor_initialized) {
            capture_public_endpoints=true;
            public_endpoint_range={{end-(initial?sps:0.),end+(initial?sps:0.)}};
        }
        try {accept_marker_impl(end,initial);}
        catch(...) {capture_public_endpoints=false;throw;}
        capture_public_endpoints=false;
        if(terminal_candidate&&marker_good&&!initial) {
            terminal_candidate=false;
            if(public_quiet)public_quiet->observe_public_presence(static_cast<double>(sample));
        }
        if(public_quiet&&!public_anchor_initialized&&marker_good&&public_endpoint_range) {
            public_quiet->acquisition_anchor(public_source_symbol(marker_length(config)-1),
                public_endpoint_range->first,public_endpoint_range->second,sample);
            public_anchor_initialized=true;
            public_quiet->tracking_hint(public_source_symbol(marker_length(config)-1),next_time-clock_period,
                clock_period,frequency/clock_period);
        } else if(!initial)public_marker(frozen);
    }
    void accept_marker_impl(double end,bool initial) {
        if(local_tracking){accept_local_marker(end,initial);return;}
        if(wire_feedback){accept_wire_marker(end);return;}
        if(compact_acoustic_framing(config)){accept_compact_marker(end,initial);return;}
        // A missed marker widens only the next scheduled marker's local
        // fit. The public ordinal and already emitted DATA do not move.
        const auto radius=(marker_good?.18:.5)*clock_period;
        auto fitted=refine(end,initial?.8:radius);
        const auto old_period=clock_period;
        const auto old_frequency=frequency;
        const bool known_training=initial&&capacity_training_fit(fitted,clock_period).quality>.85;
        if(known_training)fitted=fit_initial_capacity_clock(fitted);
        const auto fit=correlation(fitted);
        marker_present=fit.quality>((config.channel==Channel::acoustic||config.channel==Channel::acoustic_short)?.55:.72) && fit.energy>1e-12 && (initial || fit.energy>gain*gain*.06);
        marker_good=marker_present;
        if(marker_good) {
            // Exact 128-sign agreement strengthens provisional sync. Adaptive
            // waveform/timing/clock searches have no certified raw false-lock
            // bound. Accepted byte alignment additionally requires the fixed
            // bootstrap and every cycle integrity check; the stated random
            // corruption model is documented in docs/fast-capacity-integrity.md.
            unsigned disagreements=0;
            const auto rotation=std::polar(1.,-std::arg(fit.gain));
            for(std::size_t k=0;k<sync_symbols;++k) {
                const auto point=at(fitted-static_cast<double>(marker_length(config)-1-k)*clock_period)*rotation;
                disagreements+=(point.real()>0)!=(detail::square_qam_sync_point(config.constellation,detected_marker_index(config,k)).real()>0);
                disagreements+=(point.imag()>0)!=(detail::square_qam_sync_point(config.constellation,detected_marker_index(config,k)).imag()>0);
            }
            marker_good=disagreements==0;
        }
        if(!initial&&!marker_present&&capacity_marker_parts_present(end))
            marker_present=true;
        if(initial && !marker_good) {
            clock_period=old_period;
            if(wire_feedback_eligible())try_wire_feedback(refine(end,.8));
            return;
        }
        capacity_interval_present=marker_present;
        capacity_pilot_present=marker_present;
        if(marker_good) {
            emit_pending_intervals();
            if(!initial) {
                const auto correction=fitted-end;
                const auto distance=total_interval_symbols(config,config.marker_spacing_intervals);
                clock_period=std::clamp(clock_period+.08*correction/static_cast<double>(distance),sps*.999,sps*1.001);
            }
            gain=std::abs(fit.gain);phase=std::arg(fit.gain);
            // Fit phase slope from the two independent halves of training.
            Complex first=0,last=0;
            for(std::size_t k=0;k<sync_symbols;++k) {
                const auto p=at(fitted-static_cast<double>(marker_length(config)-1-k)*clock_period)*
                    std::conj(detail::square_qam_sync_point(config.constellation,detected_marker_index(config,k)));
                (k<sync_symbols/2?first:last)+=p;
            }
            frequency=std::clamp(std::arg(last*std::conj(first))/(sync_symbols/2),-.06,.06);
            phase+=frequency*(sync_symbols-1)/2;
            // Correlation still observes the first 64 symbols. Project that
            // phase to the longer SSB marker's end before starting payload.
            if(marker_length(config)>sync_symbols)phase+=frequency*(marker_length(config)-sync_symbols);
            if(known_training) {
                const auto trained=capacity_training_fit(fitted,clock_period);
                phase=trained.phase;frequency=trained.frequency;
            } else if(!initial) {
                // Keep the long-training/pilot frequency estimate and refit
                // only common phase from the recurring marker.
                frequency=old_frequency;
                phase=std::arg(fit.gain)+frequency*(sync_symbols-1)/2;
                if(marker_length(config)>sync_symbols)phase+=frequency*(marker_length(config)-sync_symbols);
            }
            next_time=fitted+clock_period;
            marker_end=fitted;
            group_phase_anchor=0;
            if(config.channel==Channel::acoustic||config.channel==Channel::acoustic_short) {
                // Supervised fractional-spaced NLMS on the known marker. No
                // payload decisions or source interpretation select a lock.
                equalizer.fill(0);equalizer[equalizer_size/2]=1.;
                for(unsigned pass=0;pass<24;++pass)for(std::size_t k=6;k<sync_symbols-6;++k) {
                    const auto time=fitted-static_cast<double>(marker_length(config)-1-k)*clock_period;
                    std::array<Complex,21> input{};Complex actual=0;double power=.01;
                    for(std::size_t j=0;j<equalizer_size;++j) {
                        input[j]=at(time+(static_cast<double>(j)-10)*clock_period*.5)/gain;
                        actual+=equalizer[j]*input[j];power+=std::norm(input[j]);
                    }
                    const auto target=detail::square_qam_sync_point(config.constellation,detected_marker_index(config,k))*
                        std::polar(1.,phase-frequency*static_cast<double>(marker_length(config)-1-k));
                    for(std::size_t j=0;j<equalizer_size;++j)
                        equalizer[j]+=.35*(target-actual)*std::conj(input[j])/power;
                }
            }
            noise_variance=std::clamp(1-fit.quality,1e-9,.3);
            fit_capacity_equalizer(fitted);
        } else next_time=end+clock_period;
        state.acquired=true;locked=true;position=marker_length(config);
        state.clock_error_ppm=(clock_period/sps-1)*1e6;
        state.carrier_error_hz=frequency*config.symbol_rate/(2*pi);
        soft.fill(0);
    }
    template<class Known>
    PilotChannel local_channel(double first,Known known,bool coarse=false) const {
        Complex fitted=0.,checked=0.;
        double energy=0.;
        constexpr auto count=capacity_pilot_symbols;
        // Exclude the edges next to unknown DATA. Compare independent
        // interleaved halves before using their combined channel estimate.
        for(std::size_t k=2;k<count-2;++k) {
            const auto time=first+k*clock_period;
            const auto z=coarse?at_cubic(time):at(time);
            (k%2?checked:fitted)+=z*std::conj(known(k));
            energy+=std::norm(z);
        }
        const auto n=static_cast<double>(count-4);
        const auto reference_energy=qam_reference_energy(config.constellation);
        const auto gain=(fitted+checked)/(n*reference_energy);
        const auto fidelity=4.*std::real(fitted*std::conj(checked))/(n*reference_energy*energy+1e-30);
        return {gain,std::max(energy/n-std::norm(gain),1e-12),fidelity};
    }
    double marker_prediction_quality(double first,std::size_t word_start) const {
        // The symbol-spaced response of a shifted Nyquist pulse has adjacent
        // ISI even though the underlying propagation is causal. Predict the
        // matched samples from each symbol and its two known neighbors.
        constexpr std::size_t taps=3;
        constexpr auto count=capacity_pilot_symbols-4;
        std::array<std::array<Complex,taps>,count> basis{};
        std::array<Complex,count> observed{};
        double energy=0.;
        for(std::size_t row=0;row<count;++row) {
            const auto symbol=row+2;
            const auto known=word_start+symbol;
            basis[row]={detail::square_qam_sync_point(config.constellation,known-1),detail::square_qam_sync_point(config.constellation,known),detail::square_qam_sync_point(config.constellation,known+1)};
            observed[row]=at(first+symbol*clock_period);
            energy+=std::norm(observed[row]);
        }
        if(!(energy>1e-12))return 0.;
        detail::HermitianBand normal;
        double error=0.;
        for(std::size_t parity=0;parity<2;++parity) {
            // Fit six samples and predict the opposite six. Over all 24
            // fixed held-word/parity designs, det(X^H X) is at least 72.
            std::array<Complex,taps> response{};
            normal.reset(taps,taps-1);
            for(std::size_t row=parity;row<count;row+=2) {
                for(std::size_t column=0;column<taps;++column) {
                    const auto adjoint=std::conj(basis[row][column]);
                    auto gram=normal.lower_row(column);
                    for(std::size_t j=0;j<=column;++j)gram[j]+=adjoint*basis[row][j];
                    response[column]+=adjoint*observed[row];
                }
            }
            if(normal.factor(0.,coherent_stop)!=detail::HermitianBand::FactorResult::complete||
               !normal.solve_in_place(response,coherent_stop))return 0.;
            for(std::size_t row=1-parity;row<count;row+=2) {
                Complex prediction{};
                for(std::size_t j=0;j<taps;++j)prediction+=basis[row][j]*response[j];
                error+=std::norm(observed[row]-prediction);
            }
        }
        return 1.-error/energy;
    }
    double local_marker_quality(double end,bool coarse) const {
        double strongest=0.,next=0.;
        // Spread the fitting windows across the marker. A fade near its
        // beginning must not erase a later strong timing observation.
        for(std::size_t start=0;start<marker_length(config);start+=capacity_pilot_symbols) {
            const auto first=end-(marker_length(config)-1-start)*clock_period;
            const auto scored=local_channel(first,[&](auto k){return detail::square_qam_sync_point(config.constellation,start+k);},coarse);
            const auto quality=std::clamp(scored.quality,0.,1.);
            next=std::max(next,std::min(strongest,quality));
            strongest=std::max(strongest,quality);
        }
        return marker_length(config)==sync_symbols?strongest:.5*(strongest+next);
    }
    void accept_local_marker(double end,bool initial) {
        double best=end,quality=local_marker_quality(end,false);
        const auto radius=(initial?.7:.48)*clock_period;
        for(int i=-4;i<=4;++i) {
            const auto time=end+i*radius/4.;
            const auto candidate=local_marker_quality(time,false);
            if(candidate>quality){quality=candidate;best=time;}
        }
        note_public_endpoint(best);
        PilotChannel edge;
        unsigned verified=0;
        constexpr auto count=capacity_pilot_symbols;
        // Verify only on the portion of the marker excluded from timing.
        // Separate short pieces keep a localized fade from cancelling it.
        for(std::size_t start=count;start+count<=marker_length(config);start+=count) {
            const auto first=best-(marker_length(config)-1-start)*clock_period;
            const auto scored=local_channel(first,[&](auto k){return detail::square_qam_sync_point(config.constellation,start+k);});
            if(scored.usable())++verified;
            edge=scored;
        }
        if(initial&&verified<6&&config.channel==Channel::ssb&&config.symbol_rate==175.&&config.constellation==4) {
            // A scalar fit can fail under resolvable adjacent-symbol leakage.
            // The same held words must independently predict the observation
            // under one short, local response at the unchanged timing point.
            unsigned predicted=0;
            for(std::size_t start=count;start<marker_length(config);start+=count) {
                if(start%sync_symbols==0)continue;
                const auto first=best-(marker_length(config)-1-start)*clock_period;
                if(marker_prediction_quality(first,start)>.55)++predicted;
            }
            verified=std::max(verified,predicted);
        }
        const auto required_verified=marker_length(config)==sync_symbols?2U:6U;
        const bool present=quality>.6 && verified>=required_verified;
        if(!present&&initial)return;
        if(present) {
            if(!initial)clock_period=std::clamp(clock_period+.03*(best-end)/interval_symbols(config,interval_index),
                sps*.9997,sps*1.0003);
            previous_channel=edge;
        } else previous_channel={};
        marker_present=capacity_interval_present=present;
        marker_good=present;
        locked=state.acquired=true;
        state.clock_error_ppm=(clock_period/sps-1)*1e6;
        next_time=(present?best:end)+clock_period;
        position=marker_length(config);
        soft.fill(0);
    }
    void complete_local_group(std::size_t start,std::size_t available) {
        const auto count=pilot_length(config);
        const auto first=next_time-(count-1)*clock_period;
        const auto known_pilot=[&](std::size_t index) {return pilot(config,index);};
        auto current=local_channel(first,known_pilot);
        double adjustment=0.,quality=current.quality;
        for(const auto step:{-.14,.14}) {
            const auto q=local_channel(first+step*clock_period,known_pilot).quality;
            if(q>quality) {quality=q;adjustment=step*clock_period;}
        }
        if(current.usable()) {
            observe_present_group(available+count);
            if(terminal_candidate) {
                terminal_candidate=false;
                public_quiet->observe_public_presence(static_cast<double>(sample));
            }
            if(previous_channel.usable()) {
                public_quiet->observe_public_presence(next_time+.5*clock_period);
                // Two adjacent, independently verified pilot words can
                // restore local tracking at the existing ordinal after a
                // missed marker. The first good word establishes an endpoint
                // only. No timing search can jump a public group or interval.
                marker_good=capacity_interval_present=true;
                const auto nv=current.residual+previous_channel.residual;
                const auto scale=4.*std::numbers::sqrt2/nv;
                double squared_error=0.;
                std::size_t observed=0;
                std::array<double,22> metrics;
                for(std::size_t index=0;index<available;++index) {
                    const auto fraction=(index+.5*(count+1.))/(available+count);
                    const auto h=previous_channel.gain*(1.-fraction)+current.gain*fraction;
                    const auto projected=capacity_group[index]*std::conj(h);
                    const auto offset=(start+index)*bps;
                    const auto channel_power=std::norm(h);
                    if(config.constellation==4) {
                        soft[offset]=static_cast<float>(std::clamp(projected.real()*scale,-24.,24.));
                        if(offset+1<soft.size())soft[offset+1]=static_cast<float>(std::clamp(projected.imag()*scale,-24.,24.));
                    }
                    if(channel_power>1e-12) {
                        const auto value=projected/channel_power;
                        Complex closest;
                        if(config.constellation==4) {
                            closest={std::copysign(std::numbers::sqrt2*.5,value.real()),
                                std::copysign(std::numbers::sqrt2*.5,value.imag())};
                        } else {
                            const auto label=square_qam_soft_demodulate(config.constellation,value,
                                std::span<double>(metrics).first(bps));
                            closest=detail::square_qam_point(config.constellation,label);
                            const auto reliability=2.*channel_power/nv;
                            for(unsigned bit=0;bit<bps&&offset+bit<soft.size();++bit)
                                soft[offset+bit]=static_cast<float>(std::clamp(metrics[bit]*reliability,-24.,24.));
                        }
                        squared_error+=std::norm(value-closest);
                        ++observed;
                        if(observer)try{observer(static_cast<std::complex<float>>(value));}catch(...){}
                    }
                }
                if(observed)state.evm=std::sqrt(.95*state.evm*state.evm+.05*squared_error/observed);
            }
            next_time+=.16*adjustment;
        }
        previous_channel=current;
    }
    Complex equalized(double time,std::array<Complex,21>& input) const {
        Complex value=0;
        for(std::size_t k=0;k<equalizer_size;++k) {
            input[k]=at(time+(static_cast<double>(k)-static_cast<double>(equalizer_size/2))*clock_period*.5)/gain;
            value+=input[k]*equalizer[k];
        }
        return value*std::polar(1.,-phase);
    }
    void track(Complex value,Complex expected,const std::array<Complex,21>& input,bool train) {
        if(!marker_good)return;
        const auto error=value-expected;
        const auto error_power=std::norm(error);
        // Allow QPSK acoustic tracking to follow its larger phase and ISI
        // errors instead of freezing when tracking is needed most.
        const auto tracking_limit=(config.channel==Channel::acoustic||config.channel==Channel::acoustic_short)&&config.constellation==4?.7:(train?.3:.08);
        if(error_power>tracking_limit)return;
        const auto target=expected*std::polar(1.,phase);
        const auto actual=value*std::polar(1.,phase);
        double power=.05;for(const auto x:input)power+=std::norm(x);
        const auto mu=train?.005:.0005;
        for(std::size_t k=0;k<equalizer_size;++k)
            equalizer[k]+=mu*(target-actual)*std::conj(input[k])/power;
    }
    void complete_capacity_group(std::size_t start,std::size_t available,double correction) {
        // The following known pilot gives an unambiguous phase endpoint. Keep
        // only one bounded group, interpolate residual phase, then demap. The
        // interval callback already waits for these pilots; no wire latency,
        // source parsing or physical-end rule is changed by this refinement.
        std::array<double,22> metrics{};
        auto evm=state.evm;
        for(std::size_t symbol_index=0;symbol_index<available;++symbol_index) {
            const auto fraction=(static_cast<double>(symbol_index)+pilot_length(config)*.5+1)/(available+pilot_length(config));
            const auto residual=group_phase_anchor*(1-fraction)+correction*fraction;
            const auto value=capacity_group[symbol_index]*std::polar(1.,-residual);
            const auto closest=square_qam_soft_demodulate(config.constellation,value,std::span<double>(metrics).first(bps));
            if(observer)try{observer(static_cast<std::complex<float>>(value));}catch(...){}
            const auto offset=(start+symbol_index)*bps;
            if(std::norm(value)<6)for(unsigned bit=0;bit<bps&&offset+bit<soft.size();++bit)
                soft[offset+bit]=static_cast<float>(std::clamp(metrics[bit]/std::max(1e-9,noise_variance),-24.,24.));
            const auto error=std::norm(value-detail::square_qam_point(config.constellation,closest));
            evm=std::sqrt(.99*evm*evm+.01*error);
        }
        const auto expected_pilot_energy=pilot_length(config)*qam_reference_energy(config.constellation);
        const auto pilot_residual=std::max(0.,pilot_energy+expected_pilot_energy-2*std::abs(pilot_correlation))/expected_pilot_energy;
        for(std::size_t k=0;k<pilot_length(config);++k)evm=std::sqrt(.99*evm*evm+.01*pilot_residual);
        state.evm=evm;
    }
    void observe_present_group(std::size_t symbol_count) noexcept {
        // The causal matched filter uses decimated coordinates. Each
        // half-band stage emits on its second input and delays 31 ticks at
        // that stage's input rate. Account for both in original PCM ticks.
        const auto last=raw_center(next_time+.5*clock_period);
        const auto first=last-symbol_count*clock_period*low_rate_factor;
        if(first<0 || last<=first)return;
        const auto begin=static_cast<std::uint64_t>(std::ceil(first));
        const auto end=static_cast<std::uint64_t>(std::floor(last));
        if(begin>=end)return;
        auto& range=state.last_present_signal;
        if(range && begin>=range->first && begin<=range->past_last+1 && end>=range->past_last)
            range->past_last=end;
        else range=ReceivedSignalRange{begin,end};
    }
    void process_symbol() {
        ++state.symbols;
        std::array<Complex,21> input{};
        phase+=frequency;
        std::optional<WireDecisionFeedback::Input> feedback_input;
        Complex wire_observed{},wire_correction{};
        Complex value;
        bool wire_signal=false;
        if(wire_feedback) {
            feedback_input=wire_input(*wire_feedback,next_time,clock_period,phase,frequency,gain);
            const auto& x=*feedback_input;
            const auto [observed,feedback]=wire_feedback->project(x);
            wire_observed=observed;
            wire_correction=feedback;
            value=observed+feedback;
            constexpr auto center=WireDecisionFeedback::feedforward_count/2;
            wire_signal=std::norm(x[0])+std::norm(x[center])+std::norm(x[2*center])>.02;
        } else value=local_tracking?at(next_time):equalized(next_time,input);
        const auto adapt=[&](Complex expected,bool known) {
            if(!wire_feedback) {
                track(value,expected,input,known);
                return;
            }
            if(wire_signal && marker_good && capacity_pilot_present)
                wire_feedback->adapt(*feedback_input,expected-value);
            wire_feedback->observe(wire_signal?expected:Complex{});
        };
        const auto data_count=(physical_interval_bits+bps-1)/bps;
        const auto marker_count=marker_size(config,interval_index);
        const auto stride=spacing(config);
        const auto local=position-marker_count;
        const auto group=local/(stride+pilot_length(config));
        const auto within=local%(stride+pilot_length(config));
        const auto start=group*stride;
        const auto available=std::min(stride,data_count-start);
        if(within<available) {
            capacity_group[within]=value;
            if(terminal_candidate&&next_time>terminal_watch_until) {
                Complex normalized=value;
                if(local_tracking) {
                    if(!previous_channel.usable())normalized=0.;
                    else normalized/=previous_channel.gain;
                }
                if(std::norm(normalized)>std::max(.03,16.*noise_variance)) {
                    terminal_candidate=false;
                    if(public_quiet)public_quiet->observe_public_presence(static_cast<double>(sample));
                }
            }
            if(!local_tracking) {
                std::array<double,22> metrics;
                const auto closest=square_qam_soft_demodulate(config.constellation,value,std::span<double>(metrics).first(bps));
                adapt(detail::square_qam_point(config.constellation,closest),false);
            }
        } else if(local_tracking) {
            const auto index=within-available;
            if(index==0)public_pilot_filter=frozen_public_filter();
            if(index+1==pilot_length(config)) {
                public_pilot(position-index,available);
                complete_local_group(start,available);
            }
        } else {
            const auto index=within-available;
            if(index==0) {
                pilot_correlation=0;pilot_energy=0;pilot_error=0;pilot_disagreements=0;
                wire_pilot_prediction={};
                if(public_quiet)public_pilot_filter=frozen_public_filter();
            }
            const auto expected=pilot(config,index);
            pilot_correlation+=value*std::conj(expected);pilot_energy+=std::norm(value);
            pilot_error+=std::norm(value-expected);
            pilot_disagreements+=(value.real()>0)!=(expected.real()>0);
            pilot_disagreements+=(value.imag()>0)!=(expected.imag()>0);
            if(wire_feedback)wire_pilot_prediction.add(wire_observed,expected-wire_correction);
            adapt(expected,true);
            if(index+1==pilot_length(config)) {
                public_pilot(position-index,available);
                const auto expected_pilot_energy=pilot_length(config)*qam_reference_energy(config.constellation);
                const bool incoherent=std::norm(pilot_correlation)<.4*expected_pilot_energy*pilot_energy ||
                    (wire_feedback && !wire_pilot_prediction.present(pilot_length(config)));
                // Physical presence is independent of exact marker signs
                // and demapping phase. Evaluate this complete known word,
                // rather than latching a past bad pilot for every later
                // data symbol. A mere energy or nearest-QAM test would
                // let unrelated tones/noise manufacture presence.
                const auto prediction_error=(pilot_energy+expected_pilot_energy-2*std::abs(pilot_correlation))/expected_pilot_energy;
                const bool capacity_group_present=!incoherent&&prediction_error<=(compact_acoustic_framing(config)?.8:.3)&&
                    (!compact_acoustic_framing(config)||pilot_disagreements<=2);
                if(capacity_group_present) {
                    capacity_interval_present=true;
                    if(terminal_candidate) {
                        terminal_candidate=false;
                        if(public_quiet)public_quiet->observe_public_presence(static_cast<double>(sample));
                    }
                }
                capacity_pilot_present=capacity_group_present;
                const auto demapped=pilot_error/expected_pilot_energy<=(compact_acoustic_framing(config)?.8:.3)&&!incoherent;
                if(!demapped) {
                    const auto begin=std::min(start*bps,soft.size()),end=std::min((start+available)*bps,soft.size());
                    // Coherent acoustic pilots can have substantial residual
                    // amplitude/ISI error. Preserve and downweight their observed
                    // soft evidence for the inner code.
                    // Incoherent pilots and absent markers still erase positions.
                    const float weight=(config.channel==Channel::acoustic||config.channel==Channel::acoustic_short)&&!incoherent?.2F:0.F;
                    for(auto bit=begin;bit<end;++bit)soft[bit]*=weight;
                    // Capacity cadence remains established by the full marker.
                    // Only this group is erased; a later good pilot can resume
                    // demapping and tracking without waiting for a new marker.
                    group_phase_anchor=0;
                    // A coherent phase jump is signal. Re-anchor common
                    // phase for the next group once the current word verifies.
                    if(marker_good&&capacity_group_present)phase+=std::arg(pilot_correlation);
                } else if(marker_good) {
                    // Known pilots carry unambiguous carrier evidence.
                    const auto correction=std::arg(pilot_correlation);
                    complete_capacity_group(start,available,correction);
                    if(capacity_group_present)observe_present_group(available+pilot_length(config));
                    phase+=.8*correction;
                    frequency=std::clamp(frequency+(compact_acoustic_framing(config)?.03:.15)*correction/static_cast<double>(available+pilot_length(config)),-.06,.06);
                    group_phase_anchor=.2*correction;
                    if(wire_feedback)
                        noise_variance=std::clamp(.8*noise_variance+.2*pilot_error/expected_pilot_energy,1e-9,.3);
                }
            }
        }
        next_time+=clock_period;
        if(++position==interval_symbols(config,interval_index)) {
            if(std::none_of(soft.begin(),soft.end(),[](float f){return f!=0;}))++state.erased_intervals;
            if(marker_good&&capacity_interval_present) {
                emit_pending_intervals();sink(soft);++state.intervals;
            }
            else ++pending_absent_intervals;
            capacity_interval_present=false;
            position=0;
            terminal_boundary_checked=false;
            ++interval_index;
            soft.fill(0);
            // Leave the whole known word in the matched-filter ring, then make
            // an independent coherence/presence and timing decision on it.
            if(marker_size(config,interval_index))next_time+=static_cast<double>(marker_length(config)-1)*clock_period;
        }
    }
    void process_baseband(Complex mixed) {
        raw[sample%raw.size()]=mixed;
        Complex filtered_value=0;
        // Walk the two contiguous parts of the history in the original tap
        // order. A remainder per tap is particularly expensive in Wasm and
        // needlessly limits continuous reception even at full sample rate.
        const auto latest=static_cast<std::size_t>(sample%raw.size());
        const auto count=sample<taps.size()?static_cast<std::size_t>(sample)+1:taps.size();
        const auto first=std::min(count,latest+1);
        const auto* history=raw.data();const auto* coefficients=taps.data();
        const auto history_size=raw.size();
        auto previous=history+latest+1;
#if defined(DATAPUMP_FAST_SSE2)
        // Keep real/imaginary components in separate binary64 lanes. Each
        // tap still multiplies then adds in order; never reduce across taps.
        // complex<double> guarantees adjacent real/imaginary double storage.
        auto sum=_mm_setzero_pd();
        for(std::size_t i=0;i<first;++i)
            sum=_mm_add_pd(sum,_mm_mul_pd(_mm_loadu_pd(reinterpret_cast<const double*>(--previous)),_mm_set1_pd(coefficients[i])));
        previous=history+history_size;
        for(std::size_t i=first;i<count;++i)
            sum=_mm_add_pd(sum,_mm_mul_pd(_mm_loadu_pd(reinterpret_cast<const double*>(--previous)),_mm_set1_pd(coefficients[i])));
        filtered_value={_mm_cvtsd_f64(sum),_mm_cvtsd_f64(_mm_unpackhi_pd(sum,sum))};
#else
        for(std::size_t i=0;i<first;++i)filtered_value+=*--previous*coefficients[i];
        previous=history+history_size;
        for(std::size_t i=first;i<count;++i)filtered_value+=*--previous*coefficients[i];
#endif
        filtered[sample%filtered.size()]=filtered_value;
        if(input_observer && static_cast<double>(sample)>=next_input_time) {
            // A separate free-running tap remains useful before lock. It
            // never chooses a symbol boundary or changes DSP state.
            try{input_observer(static_cast<std::complex<float>>(filtered_value));}catch(...){}
            next_input_time+=sps*.5;
        }
        ++sample;
        if(state.physical_complete)return;
        if(!locked) {
            const auto time=static_cast<double>(sample)-8*sps-18;
            if(time<static_cast<double>(marker_length(config)+2)*sps)return;
            // The coarse search only proposes a timing hypothesis. The
            // full-precision fit and exact marker bits still admit it.
            const auto fit=local_tracking?Correlation{local_marker_quality(time,true),{},1.}:correlation(time,false);
            const auto threshold=local_tracking?.65:wire_feedback_eligible()?.32:
                (config.channel==Channel::acoustic||config.channel==Channel::acoustic_short)?.55:.72;
            if(fit.quality>threshold && fit.energy>1e-12 && fit.quality>best_quality) {
                best_quality=fit.quality;best_time=time;
                if(candidate_until==0)candidate_until=time+sps;
            }
            if(candidate_until && time>=candidate_until) {
                accept_marker(best_time,true);
                best_quality=0;candidate_until=0;
            }
        }
        while(locked && !state.physical_complete && static_cast<double>(sample)>next_time+8*sps+18) {
            if(position==0&&!terminal_boundary_checked) {
                const auto first=next_time-(marker_size(config,interval_index)?
                    static_cast<double>(marker_length(config)-1)*clock_period:0.);
                const auto last=first+(endpoint_symbols-1)*clock_period;
                const auto filter_lookahead=equalize_acoustic_terminator()?equalizer_size/2*.5:0.;
                const auto lookahead=(filter_lookahead+endpoint_timing_steps*endpoint_timing_step)*clock_period;
                if(static_cast<double>(sample)<=last+lookahead+18)break;
                terminal_boundary_checked=true;
                if(!terminal_candidate&&terminator_matches(first)) {
                    terminal_candidate=true;
                    terminal_watch_until=first+(endpoint_symbols-1)*clock_period+
                        detail::single_carrier_pulse_radius(config)*2*clock_period;
                    if(public_quiet)public_quiet->observe_public_presence(static_cast<double>(sample));
                }
            }
            if(position==0 && marker_size(config,interval_index)) {
                const auto end=next_time;
                accept_marker(end,false);
                state.symbols+=marker_length(config);
            } else process_symbol();
        }
        if(public_quiet&&!coherent_stop.stop_requested()) {
            public_quiet->observe({filtered,sample},coherent_stop);
            state.physical_complete=terminal_candidate&&public_quiet->complete();
        }
    }
    std::size_t consume(std::span<const float> samples) {
        if(eof)throw std::logic_error("samples supplied after fast receiver EOF");
        std::size_t used=0;
        for(const auto f:samples) {
            if((used%256)==0&&coherent_stop.stop_requested())break;
            if(!std::isfinite(f))throw std::invalid_argument("nonfinite fast PCM input");
            if(low_rate_factor==1) {
                // Preserve the established full-rate arithmetic and waveform.
                process_baseband(2.*static_cast<double>(f)*std::polar(1.,-omega*static_cast<double>(sample)));
            } else {
                Complex value=2.*static_cast<double>(f)*mixer;
                bool available=true;
                for(auto& stage:decimators) {
                    Complex output;
                    if(!stage.push(value,output)){available=false;break;}
                    value=output;
                }
                if(available)process_baseband(value);
                ++input_sample;
                if(input_sample%4096==0)mixer=std::polar(1.,-omega*static_cast<double>(input_sample));
                else mixer*=mixer_step;
            }
            if(state.physical_complete&&!completion_input_tick)
                completion_input_tick=input_samples();
            ++used;
        }
        return used;
    }
};

Transmitter::Transmitter(Profile p,IntervalReader source,SymbolObserver observer) {
    validate(p);
    if(p.modulation==ModulationFamily::fsk) {
        validate_waveform_assumptions(p,{});
        fsk_=std::make_unique<fsk::Transmitter>(p,std::move(source),std::move(observer));
        return;
    }
    if(p.acoustic_ofdm)acoustic_=std::make_unique<acoustic_ofdm::Transmitter>(p,std::move(source),std::move(observer));
    else impl_=std::make_unique<Impl>(validated(p),std::move(source),std::move(observer));
}
Transmitter::~Transmitter()=default;
Transmitter::Transmitter(Transmitter&&) noexcept=default;
Transmitter& Transmitter::operator=(Transmitter&&) noexcept=default;
std::size_t Transmitter::read(std::span<float> out) {
    if(out.empty())return 0;
    if(output_==Output::analytic)throw Error("Fast transmitter already supplies analytic audio");
    output_=Output::pcm;
    if(fsk_)return fsk_->read(out);
    return acoustic_?acoustic_->read(out):impl_->read(out);
}
std::size_t Transmitter::read_analytic(std::span<std::complex<float>> out) {
    if(out.empty())return 0;
    if(output_==Output::pcm)throw Error("Fast transmitter already supplies real PCM");
    output_=Output::analytic;
    if(fsk_)return fsk_->read_analytic(out);
    return acoustic_?acoustic_->read_analytic(out):impl_->read(out);
}
bool Transmitter::finished() const{if(fsk_)return fsk_->finished();return acoustic_?acoustic_->finished():impl_->done;}
std::uint64_t Transmitter::samples_generated() const{if(fsk_)return fsk_->samples_generated();return acoustic_?acoustic_->samples_generated():impl_->sample;}
std::size_t Transmitter::workspace_bytes() const{if(fsk_)return fsk_->workspace_bytes();if(acoustic_)return acoustic_->workspace_bytes();return sizeof(Impl)+impl_->pulse.workspace_bytes()+static_cast<std::size_t>(2*impl_->pulse_radius+4)*sizeof(std::pair<std::uint64_t,Complex>);}
Receiver::Receiver(Profile p,IntervalSink sink,SymbolObserver observer,SymbolObserver input_observer,
                   std::optional<NativeReceiverInput> native_input,ReceiverInputModel model)
    : Receiver(p,validated_sink(std::move(sink)),std::move(observer),std::move(input_observer),{},{},native_input,model) {}
void Receiver::initialize_standard(Profile p,IntervalSink sink,SymbolObserver observer,SymbolObserver input_observer,
                                  const ReceiverAssumptionBounds& bounds) {
    standard_ssb_=ssb_capacity_framing(p);
    if(p.acoustic_ofdm)acoustic_=std::make_unique<acoustic_ofdm::Receiver>(p,std::move(sink),std::move(observer),
        std::move(input_observer),acoustic_ofdm::DiagnosticObserver{},bounds.requested.delay_ms>0.);
    else impl_=std::make_unique<Impl>(p,std::move(sink),std::move(observer),std::move(input_observer),
        bounds.admitted,stop_);
}
Receiver::Receiver(Profile p,ValidatedIntervalSink sink,SymbolObserver observer,SymbolObserver input_observer,
                   std::stop_token stop,std::optional<ChannelAssumptions> assumptions,
                   std::optional<NativeReceiverInput> native_input,ReceiverInputModel model)
    : stop_(stop) {
    validate(p);
    input_sample_rate_=p.sample_rate;
    input_model_=ReceiverInputModel::unknown;
    if(native_input&&p.modulation!=ModulationFamily::fsk)
        throw Error("Fast native input format is supported only by the raw-PCM FSK receiver");
    if(model!=ReceiverInputModel::unknown)
        throw Error("Fast uses one synchronous receiver; ideal timing reference opt-ins are unsupported");
    if(!sink)throw std::invalid_argument("fast receiver requires an interval sink");
    // All public callbacks share complete-path admission, including callers
    // without an explicit declaration. Keep their previous search defaults.
    if(p.modulation==ModulationFamily::fsk) {
        auto submit=IntervalSink([callback=std::move(sink)](std::span<const float> soft) {(void)callback(soft,false);});
        fsk_=std::make_unique<fsk::Receiver>(p,std::move(submit),assumptions.value_or(ChannelAssumptions{}),
            std::move(observer),std::move(input_observer),stop,native_input,model);
        input_sample_rate_=fsk_->input_sample_rate();
        return;
    }
    const auto admission=receiver_assumption_bounds(p,assumptions.value_or(ChannelAssumptions{}));
    auto standard=IntervalSink([submit=std::move(sink)](std::span<const float> soft) {
        (void)submit(soft,false);
    });
    initialize_standard(p,std::move(standard),std::move(observer),std::move(input_observer),admission);
}
Receiver::~Receiver()=default;
std::uint32_t Receiver::input_sample_rate() const noexcept {return input_sample_rate_;}
ReceiverInputModel Receiver::input_model() const noexcept {return input_model_;}
Receiver::Receiver(Receiver&&) noexcept=default;
Receiver& Receiver::operator=(Receiver&&) noexcept=default;
void Receiver::push(std::span<const float> samples){(void)consume(samples);}
std::size_t Receiver::consume(std::span<const float> samples) {
    if(stop_.stop_requested())return 0;
    if(fsk_)return fsk_->consume(samples);
    if(impl_)return impl_->consume(samples);
    acoustic_->push(samples);
    return samples.size();
}
void Receiver::finish(){if(fsk_)fsk_->finish();if(acoustic_)acoustic_->finish();if(impl_)impl_->eof=true;}
const ModemProgress& Receiver::progress() const {
    if(fsk_)return fsk_->progress();
    return acoustic_?acoustic_->progress():impl_->state;
}
std::size_t Receiver::workspace_bytes() const {
    if(fsk_)return fsk_->workspace_bytes();
    if(acoustic_)return acoustic_->workspace_bytes();
    const auto direct=impl_?sizeof(Impl)+(impl_->raw.capacity()+impl_->filtered.capacity())*sizeof(Complex)+
        impl_->taps.capacity()*sizeof(double)+impl_->decimators.capacity()*sizeof(HalfBandDecimator)+
        impl_->wire_fit_workspace()+(impl_->public_quiet?impl_->public_quiet->workspace_bytes():0):0;
    return direct;
}
std::string_view Receiver::backend_name() const noexcept {
    if(fsk_)return "noncoherent-fsk";
    if(acoustic_)return "acoustic-ofdm";
    if(impl_&&impl_->wire_feedback)return "wire-decision-feedback";
    return standard_ssb_?"standard-ssb":"standard-fast";
}
std::optional<std::uint64_t> Receiver::physical_completion_input_tick() const noexcept {
    if(fsk_)return fsk_->physical_completion_input_tick();
    return impl_?impl_->completion_input_tick:std::nullopt;
}

} // namespace datapump::fast
