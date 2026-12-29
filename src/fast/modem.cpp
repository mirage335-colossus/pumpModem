#include "dense_cable_apsk.hpp"
#include "datapump/fast/modem.hpp"
#include "acoustic_ofdm.hpp"
#include "cable_fill_phase.hpp"
#include "coherent_quiet_observer.hpp"
#include "fsk_parallel.hpp"
#include "completion.hpp"
#include "fsk_receiver.hpp"
#include "fsk_schedule.hpp"
#include "fsk_transmitter.hpp"
#include "filter_history.hpp"
#include "single_carrier_waveform.hpp"
#include "sync_keystream.hpp"
#include "ssb_inverse.hpp"
#include "ssb_receiver.hpp"
#include "ssb_carrier.hpp"
#include "tape_mark.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <deque>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace datapump::fast {
namespace {
using Complex = std::complex<double>;
constexpr double pi = std::numbers::pi;
double radius(const Profile& p) { return detail::single_carrier_pulse_radius(p); }
std::size_t spacing(const Profile& p) { return p.pilot_spacing_symbols; }
constexpr std::size_t frame_fit_symbols=sync_symbols-capacity_pilot_symbols;
std::size_t marker_size(const Profile& p,std::size_t index) { return index%p.marker_spacing_intervals==0 ? sync_symbols : 0; }
constexpr std::size_t maximum_coherent_training_symbols=2048;
constexpr std::size_t compact_carrier_lag=32;
constexpr double dense_cable_reanchor_seconds=.20;
constexpr double dense_cable_pilot_excess_variance=16.;
std::size_t coherent_training_symbols(const Profile& p) {
    if(detail::uses_slowest_compact_qam(p))return detail::slowest_compact_qam_training_symbols;
    return p.symbol_rate==detail::slow_compact_qam_baud&&detail::supports_slow_compact_qam(p)?
        1024:maximum_coherent_training_symbols;
}
std::size_t emitted_training_symbols(const Profile& p) {
    const auto words=std::ceil(minimum_preamble_seconds(p)*p.symbol_rate/sync_symbols);
    const auto training=std::max(coherent_training_symbols(p),static_cast<std::size_t>(words)*sync_symbols);
    if(!p.generous_preamble)return training;
    // Preserve the marker, nonce and bounded coherent fit. Send the reserve
    // as fresh addressed symbols ahead of that fit so the channel can settle.
    const detail::SingleCarrierSchedule schedule(p);
    const auto opening=schedule.interval_symbols(0,schedule.nonce_bits);
    return with_preamble_reserve(p,training+opening)-opening;
}
constexpr unsigned table_resolution = 2048;
constexpr std::size_t endpoint_symbols=64;
constexpr double endpoint_timing_step=.08;
constexpr int endpoint_timing_steps=2;
constexpr double local_endpoint_timing_step=.16;
constexpr int local_endpoint_timing_steps=3;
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
SingleCarrierSchedule::SingleCarrierSchedule(const Profile& p,std::optional<WaveformContext> waveform):
    bits_per_symbol(modulation_bits_per_symbol(p)),
    constellation(p.constellation),apsk(uses_cable_apsk(p)?
        &dense_cable_apsk::constellation(p.constellation,cable_apsk_shape(p)):nullptr),
    data_symbols((physical_interval_bits+bits_per_symbol-1)/bits_per_symbol),
    nonce_bits(single_carrier_nonce_bits(p)),
    pilot_stride(spacing(p)),pilot_count(capacity_data_pilot_symbols(p)),
    marker_cadence(p.marker_spacing_intervals),
    training_count(coherent_training_symbols(p)),
    pilot_period_(capacity_data_pilot_period(p)),waveform_(std::move(waveform)) {
    if(p.acoustic_ofdm)throw std::invalid_argument("single-carrier schedule requires a single-carrier profile");
}
std::size_t SingleCarrierSchedule::marker_symbols(std::size_t ordinal) const {
    return ordinal%marker_cadence==0?marker_span:0;
}
std::size_t SingleCarrierSchedule::interval_symbols(std::size_t ordinal,std::size_t bits) const {
    const auto labels=(bits+bits_per_symbol-1)/bits_per_symbol;
    return marker_symbols(ordinal)+labels+((labels+pilot_stride-1)/pilot_stride)*pilot_count_for_interval(ordinal,bits);
}
std::size_t SingleCarrierSchedule::total_interval_symbols(std::size_t count) const {
    if(!count)return 0;
    const auto markers=(count-1)/marker_cadence+1;
    const auto pilots_per_interval=(data_symbols+pilot_stride-1)/pilot_stride;
    const auto payload=data_symbols+pilots_per_interval*pilot_count;
    if(markers>std::numeric_limits<std::size_t>::max()/marker_span ||
       count>(std::numeric_limits<std::size_t>::max()-markers*marker_span)/payload)
        throw std::overflow_error("fast interval symbol count overflow");
    // The widened cable marker cadence is divisible by the pilot period.
    const auto groups=count/pilot_period_;
    return count*data_symbols+groups*pilots_per_interval*pilot_count+markers*marker_span;
}
Complex SingleCarrierSchedule::point(unsigned label) const {
    return apsk?apsk->point(label):square_qam_point(constellation,label);
}
Complex SingleCarrierSchedule::training_symbol(std::size_t k,const WaveformContext& waveform) const {
    return point(waveform.label(WaveformDomain::opening,0,k,bits_per_symbol));
}
Complex SingleCarrierSchedule::training_symbol(std::size_t k) const {
    if(!waveform_)throw std::invalid_argument("single-carrier reference waveform was not configured");
    return training_symbol(k,*waveform_);
}
SingleCarrierSchedule::Position SingleCarrierSchedule::position(std::size_t ordinal,std::size_t k,
                                                                const WaveformContext* waveform,std::size_t bits) const {
    if(k>=interval_symbols(ordinal,bits))throw std::out_of_range("single-carrier interval position out of range");
    if(!waveform&&waveform_)waveform=&*waveform_;
    const auto reference=[&](WaveformDomain domain) {
        return waveform?point(waveform->label(domain,ordinal,k,bits_per_symbol)):Complex{};
    };
    const auto marker_count=marker_symbols(ordinal);
    if(k<marker_count)return {Kind::marker,reference(WaveformDomain::frame)};
    const auto local=k-marker_count;
    const auto count=pilot_count_for_interval(ordinal,bits);
    const auto group=local/(pilot_stride+count);
    const auto within=local%(pilot_stride+count);
    const auto start=group*pilot_stride;
    const auto available=std::min(pilot_stride,(bits+bits_per_symbol-1)/bits_per_symbol-start);
    if(within>=available)return {Kind::pilot,reference(WaveformDomain::timing)};
    const auto bit_offset=(start+within)*bits_per_symbol;
    return {Kind::data,{},bit_offset,static_cast<unsigned>(std::min<std::size_t>(bits_per_symbol,bits-bit_offset))};
}
Complex single_carrier_point(unsigned order,unsigned label,CableApskShape shape) {
    if(shape==CableApskShape::none&&order==dense_cable_apsk::order)shape=CableApskShape::t23;
    if(shape!=CableApskShape::none)return dense_cable_apsk::constellation(order,shape).point(label);
    return square_qam_point(order,label);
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
    if(fsk::parallel::uses_bank(p)) {
        const auto interval=fsk::parallel::Schedule(p).interval_size();
        if(count>std::numeric_limits<std::size_t>::max()/interval)
            throw Error("Fast parallel FSK interval count overflow");
        return count*interval;
    }
    if(p.modulation==ModulationFamily::fsk)return fsk::Schedule(p).total_interval_symbols(count);
    if(p.acoustic_ofdm)return count?acoustic_ofdm::transmission_samples(p,count)/p.ofdm_fft_size-acoustic_ofdm::preamble_symbols(p)-1:0;
    return detail::SingleCarrierSchedule(p).total_interval_symbols(count);
}
std::size_t pulse_tail_symbols(const Profile& p) {validate(p);if(p.modulation==ModulationFamily::fsk)return 0;return p.acoustic_ofdm?acoustic_ofdm::pulse_tail_symbols(p):static_cast<std::size_t>(2*radius(p));}
std::size_t preamble_symbols(const Profile& p) {
    validate(p);
    if(p.modulation==ModulationFamily::fsk)return fsk::preamble_symbols(p);
    if(p.acoustic_ofdm)return acoustic_ofdm::preamble_symbols(p);
    const detail::SingleCarrierSchedule schedule(p);
    return emitted_training_symbols(p)+schedule.interval_symbols(0,schedule.nonce_bits);
}
std::uint64_t transmission_samples(const Profile& p,std::size_t count) {
    validate(p);
    if(p.modulation==ModulationFamily::fsk)return fsk::transmission_samples(p,count);
    if(p.acoustic_ofdm)return acoustic_ofdm::transmission_samples(p,count);
    const auto overhead=preamble_symbols(p)-1+pulse_tail_symbols(p);
    const auto scheduled=total_interval_symbols(p,count);
    const auto final_pilot=count?detail::SingleCarrierSchedule(p).final_pilot_symbols(count):0;
    const auto ending=count?endpoint_symbols+final_pilot:0;
    if(scheduled>std::numeric_limits<std::size_t>::max()-ending)
        throw std::overflow_error("Fast terminator symbol count overflow");
    const auto data=scheduled+ending;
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
    if(uses_fast_acoustic_opening(p)) {
        // Three tiles cover the receiver's centered overlap read-ahead,
        // delayed paths and audio-block drain after the keyed terminal.
        // Missing-terminal completion still observes incoming PCM separately.
        return 3ULL*p.ofdm_fft_size;
    }
    const auto block=static_cast<double>(p.ofdm_fft_size);
    // Preserve the nominal WAV and playback reserve for OFDM receive overlap
    // and channel drain. The receiver does not wait for this reserve to end.
    const auto absent_blocks=std::ceil(6.*p.sample_rate/(block*.999));
    return std::max(static_cast<std::uint64_t>(p.sample_rate)*25/4,
        static_cast<std::uint64_t>(std::ceil(((absent_blocks+1)*block+
            3.*p.ofdm_receiver_memory_samples)*1.001))+32);
}

struct Transmitter::Impl {
    Profile config;
    detail::SingleCarrierSchedule schedule;
    detail::WaveformContext waveform;
    std::optional<detail::WaveformContext> transfer_waveform;
    IntervalReader source;
    SymbolObserver observer;
    detail::RrcPulseTable pulse;
    std::array<std::uint8_t,physical_interval_bits> bits{};
    std::array<std::uint8_t,detail::extended_waveform_nonce_bits> nonce_bits{};
    std::deque<std::pair<std::uint64_t,Complex>> history;
    std::uint64_t sample=0, symbol=0;
    std::size_t training=0,opening_position=0,position=0,interval_index=0;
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
    Impl(Profile p,IntervalReader reader,SymbolObserver observe,detail::WaveformContext context)
        :config(p),schedule(p),waveform(std::move(context)),source(std::move(reader)),observer(std::move(observe)),
        pulse(p.rolloff,radius(p)),emitted_training(emitted_training_symbols(p)),
        sps(p.sample_rate/p.symbol_rate),omega(2*pi*p.carrier_hz/p.sample_rate),pulse_radius(radius(p)) {
        validate(p);
        if(!source)throw std::invalid_argument("fast transmitter requires an interval source");
        const auto nonce=waveform.transmit_nonce();
        detail::encode_waveform_nonce(nonce,std::span(nonce_bits).first(schedule.nonce_bits));
        transfer_waveform.emplace(waveform.with_nonce(nonce));
        low_rate_factor=low_rate_decimation(p);
        if(low_rate_factor>1)carrier_step=std::polar(1.,omega);
    }
    Complex masked_label(const detail::SingleCarrierSchedule::Position& slot,std::span<const std::uint8_t> input,
                         detail::WaveformDomain domain,std::size_t ordinal,const detail::WaveformContext& context) const {
        unsigned label=0;
        for(unsigned b=0;b<slot.bit_count;++b)label=(label<<1)|input[slot.bit_offset+b];
        label<<=schedule.bits_per_symbol-slot.bit_count;
        label^=context.label(domain,ordinal,slot.bit_offset/schedule.bits_per_symbol,schedule.bits_per_symbol);
        return schedule.point(label);
    }
    bool next(Complex& output) {
        if(training<emitted_training) {
            output=schedule.training_symbol(training,waveform);
            ++training; return true;
        }
        if(opening_position<schedule.interval_symbols(0,schedule.nonce_bits)) {
            const auto slot=schedule.position(0,opening_position++,&waveform,schedule.nonce_bits);
            output=slot.kind==detail::SingleCarrierSchedule::Kind::data?
                masked_label(slot,nonce_bits,detail::WaveformDomain::nonce,0,waveform):slot.known_value;
            return true;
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
                const auto final_pilot=schedule.final_pilot_symbols(interval_index);
                if(terminal_position<final_pilot) {
                    // These unused timing coordinates are distinct from
                    // DATA, all other pilots, and the separately keyed terminal.
                    const auto coordinate=schedule.interval_symbols(interval_index-1)+terminal_position++;
                    output=schedule.point(transfer_waveform->label(detail::WaveformDomain::timing,
                        interval_index-1,coordinate,schedule.bits_per_symbol));
                    return true;
                }
                if(terminal_position>=final_pilot+endpoint_symbols)return false;
                output=schedule.point(transfer_waveform->label(detail::WaveformDomain::terminal,
                    interval_index,terminal_position++-final_pilot,schedule.bits_per_symbol));
                return true;
            }
        }
        const auto slot=schedule.position(interval_index,position,&*transfer_waveform);
        if(slot.kind!=detail::SingleCarrierSchedule::Kind::data)output=slot.known_value;
        else {
            output=masked_label(slot,bits,detail::WaveformDomain::data,interval_index,*transfer_waveform);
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
    detail::SingleCarrierSchedule schedule;
    WaveformSettings waveform_settings;
    std::optional<detail::WaveformContext> transfer_waveform;
    std::optional<double> opening_input_origin;
    std::optional<double> last_timing_support_end;
    std::optional<detail::WireNonce> accepted_nonce;
    std::uint64_t timing_locked_samples=0;
    struct OpeningCandidate {
        detail::WaveformContext context;
        std::array<Complex,sync_symbols> frame{};
        double fitting_energy=0.;
    };
    std::vector<OpeningCandidate> candidates;
    std::size_t candidate_index=0,best_candidate=0;
    std::uint64_t next_epoch_refresh=0;
    std::array<Complex,sync_symbols> frame_word{};
    std::array<Complex,maximum_coherent_training_symbols> training_word{};
    std::array<Complex,capacity_pilot_symbols> pilot_word{};
    std::optional<std::uint64_t> training_epoch;
    double pilot_reference_energy=0;
    IntervalSink sink;
    SymbolObserver observer;
    SymbolObserver input_observer;
    SymbolObserver preamble_observer;
    std::vector<Complex> raw,filtered;
    std::vector<double> taps;
    std::array<float,physical_interval_bits> soft{};
    std::array<Complex,1024> capacity_group{};
    std::size_t capacity_group_size=0;
    static constexpr std::size_t maximum_equalizer_size=41;
    using EqualizerSamples=std::array<Complex,maximum_equalizer_size>;
    using EqualizerEquations=std::array<std::array<Complex,maximum_equalizer_size+1>,maximum_equalizer_size>;
    const std::size_t equalizer_size;
    EqualizerSamples equalizer{};
    struct GainTraining {
        static constexpr std::size_t measurement_symbols=1024;
        struct Reference {
            detail::WaveformContext context;
            std::array<Complex,sync_symbols> word{};
            double prefix_energy=0.;
        };
        explicit GainTraining(std::size_t ordinal):landmark(ordinal) {}
        const std::size_t landmark;
        std::vector<Reference> candidates;
        std::optional<detail::WaveformContext> selected;
        std::uint64_t next_refresh=0,trial_end_sample=0;
        double best_end=0.,best_score=0.,proposal_until=0.;
        std::size_t best_candidate=0;
        double next_first=0.,period=0.;
        std::size_t next_ordinal=0;
    };
    std::unique_ptr<GainTraining> gain_training;
    struct PilotChannel {
        Complex gain=0.;
        double residual=0.,quality=0.;
        bool usable() const {return quality>.55 && std::norm(gain)>1e-12;}
    };
    PilotChannel previous_channel;
    enum class ProvisionalOpening { both_prefix_words, single_prefix_with_holdouts };
    struct NoncePilotEvidence {
        ProvisionalOpening opening;
        unsigned observed=0,verified=0;
        static constexpr unsigned early_words=3;
        static constexpr unsigned early_verified=2;
        unsigned minimum() const {
            return opening==ProvisionalOpening::both_prefix_words?5:7;
        }
        bool observe(bool usable) {
            ++observed;
            verified+=usable;
            // A one-word proposal may pause the scanner for at most three
            // pilot groups before independently demonstrating nearby signal.
            return opening==ProvisionalOpening::both_prefix_words || observed>early_words ||
                verified+(early_words-observed)>=early_verified;
        }
    };
    std::optional<NoncePilotEvidence> provisional_nonce_pilots;
    std::optional<WireDecisionFeedback> wire_feedback;
    std::stop_token coherent_stop;
    WirePrediction wire_pilot_prediction;
    std::vector<HalfBandDecimator> decimators;
    ModemProgress state;
    unsigned bps;
    const bool local_tracking;
    std::size_t low_rate_factor;
    double processing_rate,sps,omega;
    std::uint64_t sample=0,input_sample=0;
    std::optional<std::uint64_t> completion_input_tick;
    Complex mixer=1,mixer_step=1;
    bool eof=false,locked=false,marker_good=false,marker_present=false;
    bool terminal_boundary_checked=false,data_anchor_initialized=false;
    std::optional<double> frame_reanchor_ready;
    std::optional<double> pilot_reanchor_ready;
    unsigned pilot_reanchor_attempts=0;
    detail::CompletionWatch completion;
    using Lock = detail::CompletionWatch::Lock;
    struct ActivityObservation {
        static constexpr std::size_t shape_span=detail::qam_activity_minimum_symbols;
        struct Window {
            Complex clock{};
            double variation = 0.;
            double power = 0.;
            std::array<double, 4> fourth{}, second{};
        };

        struct RadialWindow {
            std::array<double,4> power{}, fourth{};
            std::array<Complex,4> phase_correlation{};
            RadialWindow& operator+=(const RadialWindow& other) {
                for(std::size_t i=0;i<4;++i) {
                    power[i]+=other.power[i];
                    fourth[i]+=other.fourth[i];
                    phase_correlation[i]+=other.phase_correlation[i];
                }
                return *this;
            }
        };
        double reference_power, next_phase_tick, phase_step;
        std::size_t window_symbols;
        bool qpsk,radial_eye;
        std::array<RadialWindow,detail::qam_eye_observation_windows> radial_history{};
        RadialWindow radial;
        std::array<Complex,4> previous_square{};
        std::size_t radial_position=0,radial_count=0;
        std::array<Window, 8> clock_history{};
        std::size_t history_position = 0;
        Window window;
        std::array<Complex, 4> shape_fourth{}, shape_second{};
        double first_power = 0., second_power = 0.;
        std::size_t phase_index = 0, observed = 0;
        bool verified = false;
        Complex previous{};

        ActivityObservation(double power, std::uint64_t tick, double step, std::size_t symbols,
                            bool qpsk, bool radial_eye)
            : reference_power(power), next_phase_tick(tick), phase_step(step),
            window_symbols(symbols),
            qpsk(qpsk), radial_eye(radial_eye) {}

        void observe_phase(Complex value) {
            const auto power = std::norm(value);
            if ((qpsk||radial_eye) && power > 1e-30) {
                const auto square = value * value / power;
                if(qpsk) {
                    shape_second[phase_index]+=square;
                    shape_fourth[phase_index]+=square*square;
                }
                if(radial_eye) {
                    radial.power[phase_index]+=power;
                    radial.fourth[phase_index]+=power*power;
                    radial.phase_correlation[phase_index]+=square*std::conj(previous_square[phase_index]);
                    previous_square[phase_index]=square;
                }
            }
            // Square-law timing evidence uses the symbol-rate Fourier component
            // of matched-filter power. Opposite quarter-period samples cancel
            // a stationary carrier without needing the transfer's keystream.
            switch (phase_index++) {
            case 0: first_power = power; break;
            case 1: second_power = power; break;
            case 2: first_power -= power; break;
            default: {
                const Complex contrast{first_power, second_power - power};
                window.clock += contrast;
                window.variation += std::norm(contrast);
                phase_index = 0;
                break;
            }
            }
            window.power += power;
            ++observed;
            if (qpsk && observed % (4 * shape_span) == 0) {
                // For 4-QAM the normalized fourth power cancels the symbol
                // decision. Short subwindows avoid long coherent integration
                // through a carrier offset.
                for (std::size_t i = 0; i < shape_fourth.size(); ++i) {
                    window.fourth[i] += std::abs(shape_fourth[i]);
                    window.second[i] += std::abs(shape_second[i]);
                }
                shape_fourth = {};
                shape_second = {};
            }
        }

        bool recognizes_radial_eye() const {
            if(!radial_eye||radial_count<radial_history.size())return false;
            // In square QAM, samples near the symbol centers have less variation
            // in magnitude than samples between symbols. This eye evidence
            // survives unknown carrier phase and does not need a key or data
            // decisions. Select the phase in one window, then check it on
            // disjoint observations using the same three criteria.
            const auto half=radial_history.size()/2;
            const auto points=static_cast<double>(half*window_symbols);
            const auto adjacent_pairs=points-half;
            std::array<RadialWindow,2> windows{};
            for(std::size_t i=0;i<radial_history.size();++i)
                windows[i/half]+=radial_history[(radial_position+i)%radial_history.size()];
            const auto moment=[&](std::size_t which,std::size_t phase) {
                const auto& w=windows[which];
                return points*w.fourth[phase]/(w.power[phase]*w.power[phase]+1.e-30);
            };
            if(!qpsk) {
                // Use a continuous timing-phase estimate across each half.
                // A separately clocked signal can move its eye between the
                // held observations without losing the radial contrast.
                std::array<Complex,2> contrast{};
                for(std::size_t part=0;part<contrast.size();++part) {
                    const std::array moments{moment(part,0),moment(part,1),moment(part,2),moment(part,3)};
                    const auto best=std::ranges::min_element(moments);
                    const auto phase=static_cast<std::size_t>(best-moments.begin());
                    contrast[part]={moments[2]-moments[0],moments[3]-moments[1]};
                    if(*best>1.8||std::norm(contrast[part])<.12*.12||
                       std::abs(windows[part].phase_correlation[phase])>.35*adjacent_pairs)return false;
                }
                return std::real(contrast[0]*std::conj(contrast[1]))>0.;
            }
            std::size_t selected=0;
            for(std::size_t i=1;i<4;++i)if(moment(0,i)<moment(0,selected))selected=i;
            const auto opposite=(selected+2)%4;
            for(std::size_t i=0;i<2;++i) {
                const auto best=moment(i,selected);
                // Stationary Gaussian noise has a normalized fourth moment
                // of 2. Tone pairs can vary with sampling phase, but preserve
                // adjacent squared-phase coherence at the same phase.
                if(best>1.8||moment(i,opposite)-best<.12||
                   std::abs(windows[i].phase_correlation[selected])>.35*adjacent_pairs)return false;
            }
            return true;
        }

        std::optional<Lock> observe(Complex value, std::uint64_t tick, double clock_period) {
            const auto start = std::exchange(previous, value);
            while (next_phase_tick <= double(tick) && observed < 4 * window_symbols) {
                const auto fraction = std::clamp(next_phase_tick - (double(tick) - 1.), 0., 1.);
                observe_phase(start + fraction * (value - start));
                next_phase_tick += phase_step;
            }
            if (observed < 4 * window_symbols) return {};
            const auto power_mean = window.power / observed;
            clock_history[history_position] = window;
            history_position = (history_position + 1) % clock_history.size();
            window = {};
            observed = 0;
            if(radial_eye) {
                radial_history[radial_position]=std::exchange(radial,{});
                previous_square={};
                radial_position=(radial_position+1)%radial_history.size();
                radial_count=std::min(radial_count+1,radial_history.size());
            }
            if (std::exchange(verified, false)) {
                reference_power = .98 * reference_power + .02 * power_mean;
                phase_step = clock_period * .25;
                return Lock::locked;
            }

            if (qpsk && power_mean > .01 * reference_power) {
                const auto& fitted = clock_history[(history_position + clock_history.size() - 2) % clock_history.size()];
                const auto& held = clock_history[(history_position + clock_history.size() - 1) % clock_history.size()];
                const auto phase = static_cast<std::size_t>(std::ranges::max_element(fitted.fourth) - fitted.fourth.begin());
                const auto opposite = (phase + 2) % held.fourth.size();
                const auto has_shape = [&](const Window& score) {
                    // Require an eye on the same phase selected before the
                    // held observations, plus activity on both QAM axes.
                    // A tone can have strong fourth power at every phase.
                    return score.fourth[phase] > .60 * window_symbols &&
                        score.fourth[phase] - score.fourth[opposite] > .10 * window_symbols &&
                        score.second[phase] < .65 * window_symbols;
                };
                if (has_shape(fitted) && has_shape(held)) return Lock::locked;
            }

            if(recognizes_radial_eye())return Lock::locked;
            // Both halves must show a consistently phased timing component.
            // Signal level alone can make a window ambiguous, but cannot
            // confirm lock or reset a prolonged lock-loss episode.
            std::array<Complex, 2> clock{};
            std::array<double, 2> variance{};
            for (std::size_t i = 0; i < clock_history.size(); ++i) {
                const auto& part = clock_history[(history_position + i) % clock_history.size()];
                clock[i / 4] += part.clock;
                variance[i / 4] += part.variation;
            }
            const auto agreement = std::real(clock[0] * std::conj(clock[1]));
            const auto power0 = std::norm(clock[0]), power1 = std::norm(clock[1]);
            const auto stationary = .90 * 4 * window_symbols;
            if (power_mean > .01 * reference_power &&
                power0 > 3. * variance[0] && power1 > 3. * variance[1] &&
                // Two steady tones a baud apart also make a timing
                // component. Its per-symbol contrast does not vary.
                power0 < stationary * variance[0] && power1 < stationary * variance[1] &&
                agreement > .5 * std::sqrt(power0 * power1))
                return Lock::locked;
            return power_mean > .12 * reference_power ? Lock::possible : Lock::unlocked;
        }
    };
    std::optional<ActivityObservation> activity;
    EqualizerSamples pilot_equalizer_start{};
    bool capacity_pilot_present=true,capacity_interval_present=false,compact_pilot_recovery=false;
    double next_time=0,clock_period=0,phase=0,frequency=0,gain=1;
    double next_input_time=0;
    double noise_variance=.001;
    struct CablePilotPhase {
        double center,angle,variance;
        std::size_t ordinal;
    };
    std::optional<CablePilotPhase> previous_cable_pilot;
    double cable_phase_diffusion=0.;
    double cable_phase_prior=0.;
    double cable_phase_start_variance=0.,cable_phase_end_variance=0.;
    unsigned cable_phase_observations=0;
    double best_quality=0,best_time=0,best_opening_frequency=0,candidate_until=0;
    double next_wire_fit=0;
    std::size_t position=0, interval_index=0;
    double marker_end=0;
    std::size_t pending_absent_intervals=0;
    Complex pilot_correlation=0;
    double pilot_energy=0,pilot_error=0,group_phase_anchor=0;
    Complex pilot_prefix_projection{};
    double pilot_prefix_energy=0;
    unsigned pilot_disagreements=0;
    struct Correlation { double quality=0; Complex gain=0; double energy=0; double center=0; };
    Impl(Profile p,IntervalSink target,SymbolObserver observe,SymbolObserver observe_input,SymbolObserver observe_preamble,
         std::stop_token cancel,WaveformSettings waveform)
        :config(p),schedule(p),waveform_settings(std::move(waveform)),sink(std::move(target)),observer(std::move(observe)),
        input_observer(std::move(observe_input)),preamble_observer(std::move(observe_preamble)),
        // The 22-bit spacing benefits from more trained filter support
        // across the shared-route shoulder. Lower orders and radio keep
        // their established equalizer aperture.
        equalizer_size(detail::uses_dense_cable_qam(p)&&
            (p.constellation==4194304||uses_cable_apsk(p))?
            maximum_equalizer_size:21),coherent_stop(cancel),
        bps(modulation_bits_per_symbol(p)),local_tracking(detail::uses_local_qam_tracking(p)),
        low_rate_factor(low_rate_decimation(p)),
        processing_rate(static_cast<double>(p.sample_rate)/low_rate_factor),sps(processing_rate/p.symbol_rate),
        omega(2*pi*p.carrier_hz/p.sample_rate),completion(p.sample_rate),clock_period(sps) {
        validate(p);
        equalizer[equalizer_size/2]=1.;
        if(!sink)throw std::invalid_argument("fast receiver requires an interval sink");
        for(auto factor=low_rate_factor;factor>1;factor/=2)decimators.emplace_back();
        if(low_rate_factor>1)mixer_step=std::polar(1.,-omega);
        const auto half=static_cast<std::size_t>(std::ceil(radius(p)*sps));
        taps.resize(2*half+1);raw.resize(taps.size());
        for(std::size_t k=0;k<taps.size();++k)
            taps[k]=root_raised_cosine((static_cast<double>(k)-static_cast<double>(half))/sps,p.rolloff)/sps;
        // An addressed marker waits until the late edge is observable.
        // Retain its early edge as well as the ordinary filter/fit support.
        const auto reanchor_history=detail::uses_dense_cable_qam(config)?
            2*dense_cable_reanchor_seconds*processing_rate:0.;
        filtered.resize(static_cast<std::size_t>(std::ceil(
            (sync_symbols+32+schedule.training_count)*sps+reanchor_history))+64);
    }
    const detail::WaveformContext& waveform() const {
        return transfer_waveform?*transfer_waveform:candidates[candidate_index].context;
    }
    Complex reference(detail::WaveformDomain domain,std::size_t ordinal,std::size_t index) const {
        return schedule.point(waveform().label(domain,ordinal,index,bps));
    }
    Complex marker_point(std::size_t index) const {
        return locked?frame_word[index]:candidates[candidate_index].frame[index];
    }
    void refresh_epochs() {
        next_epoch_refresh=sample+static_cast<std::uint64_t>(std::ceil(processing_rate));
        if(waveform_settings.epoch&&!candidates.empty())return;
        auto current=detail::receive_waveforms(config,waveform_settings,
            static_cast<double>(emitted_training_symbols(config)+sync_symbols)/config.symbol_rate);
        if(std::ranges::equal(current,candidates,{},&detail::WaveformContext::epoch,
            [](const OpeningCandidate& entry){return entry.context.epoch();}))return;
        candidates.clear();
        candidates.reserve(current.size());
        for(auto& context:current) {
            auto& entry=candidates.emplace_back(OpeningCandidate{std::move(context)});
            for(std::size_t k=0;k<sync_symbols;++k) {
                entry.frame[k]=schedule.point(entry.context.label(detail::WaveformDomain::frame,0,k,bps));
                if(k<frame_fit_symbols)entry.fitting_energy+=std::norm(entry.frame[k]);
            }
        }
    }
    void prepare_training() {
        const auto epoch=waveform().epoch();
        if(training_epoch==epoch)return;
        const auto first=emitted_training_symbols(config)-schedule.training_count;
        for(std::size_t k=0;k<schedule.training_count;++k)
            training_word[k]=schedule.training_symbol(first+k,waveform());
        training_epoch=epoch;
    }
    void prepare_pilot(std::size_t first_position,std::size_t count) {
        pilot_reference_energy=0.;
        for(std::size_t k=0;k<count;++k) {
            pilot_word[k]=reference(detail::WaveformDomain::timing,interval_index,first_position+k);
            pilot_reference_energy+=std::norm(pilot_word[k]);
        }
    }
    void unmask_data(detail::WaveformDomain domain,std::size_t bits,std::size_t ordinal) {
        for(std::size_t offset=0;offset<bits;offset+=bps) {
            const auto mask=waveform().label(domain,ordinal,offset/bps,bps);
            for(unsigned bit=0;bit<bps&&offset+bit<bits;++bit)
                if((mask>>(bps-1-bit))&1U)soft[offset+bit]=-soft[offset+bit];
        }
    }
    void prepare_frame() {
        for(std::size_t k=0;k<sync_symbols;++k)
            frame_word[k]=reference(detail::WaveformDomain::frame,interval_index,k);
        next_time+=static_cast<double>(sync_symbols-1)*clock_period;
    }
    void clear_nonce_observations() {
        provisional_nonce_pilots.reset();
        position=0;
        soft.fill(0);
        capacity_interval_present=false;
        marker_good=false;
    }
    void reject_nonce() {
        clear_nonce_observations();
        locked=state.acquired=false;
        state.opening={};
        opening_input_origin.reset();
        last_timing_support_end.reset();
        accepted_nonce.reset();
        timing_locked_samples=0;
        state.waveform_timing.reset();
        wire_feedback.reset();
        clock_period=sps;
        equalizer.fill(0);
        equalizer[equalizer_size/2]=1.;
        previous_channel={};
    }
    void complete_nonce() {
        const auto tentative=provisional_nonce_pilots.has_value();
        if(tentative&&provisional_nonce_pilots->verified<provisional_nonce_pilots->minimum())
            return reject_nonce();
        unmask_data(detail::WaveformDomain::nonce,schedule.nonce_bits,interval_index);
        const auto evidence=std::span(soft).first(schedule.nonce_bits);
        auto nonce=detail::decode_waveform_nonce(evidence);
        if(!nonce&&!tentative&&detail::uses_narrow_acoustic_tracking(config)&&
           std::ranges::any_of(evidence,[](float value){return value==0.F;})) {
            // After ordinary held-word admission, allow the bounded nonce
            // decoder to rank additional erasures in the same observations.
            nonce=detail::decode_waveform_nonce_gmd(evidence,coherent_stop);
        }
        if(!nonce&&detail::uses_dense_cable_qam(config))
            nonce=detail::decode_waveform_nonce_gmd(evidence,coherent_stop);
        if(nonce) {
            clear_nonce_observations();
            if(tentative) {
                state.acquired=true;
                state.opening={};
            }
            transfer_waveform.emplace(waveform().with_nonce(*nonce));
            accepted_nonce=*nonce;
            if(!opening_input_origin) {
                const auto symbols=emitted_training_symbols(config)+schedule.interval_symbols(0,schedule.nonce_bits);
                opening_input_origin=raw_center(next_time-static_cast<double>(symbols)*clock_period);
            }
            state.waveform_timing=WaveformTiming{transfer_waveform->epoch(),*nonce,*opening_input_origin,0};
            // The chosen transfer context is sufficient for all later
            // ordinals. Recovery stays on the current timing calendar.
            std::vector<OpeningCandidate>().swap(candidates);
            prepare_frame();
            const auto reference_power = local_tracking ? std::norm(previous_channel.gain) : gain * gain;
            const auto window_symbols=detail::qam_activity_window_symbols(config);
            activity.emplace(std::max(1e-15, reference_power), sample, clock_period * .25, window_symbols,
                config.constellation==4,detail::uses_cabled_qam_eye(config));
            completion.arm(sample * low_rate_factor);
            return;
        }
        reject_nonce();
    }
    std::uint64_t input_samples() const noexcept {return low_rate_factor==1?sample:input_sample;}
    void clear_timing_lock() noexcept {
        last_timing_support_end.reset();
        timing_locked_samples=0;
        if(transfer_waveform&&opening_input_origin&&accepted_nonce)
            state.waveform_timing=WaveformTiming{transfer_waveform->epoch(),*accepted_nonce,*opening_input_origin,0};
    }
    double raw_filter_delay() const noexcept {
        // Each half-band stage delays 31 of its own input ticks and emits on
        // its second input. The matched-filter center is in decimated ticks.
        constexpr auto half_band_delay=HalfBandDecimator::length/2-1;
        return static_cast<double>(taps.size()/2*low_rate_factor+half_band_delay*(low_rate_factor-1));
    }
    double raw_center(double time) const noexcept {return time*low_rate_factor-raw_filter_delay();}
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
    template<bool coarse=false>
    Correlation correlation(double end,double slope=0.) const {
        Complex sum=0;double energy=0,reference_energy=0,weighted_position=0;
        const auto count=frame_fit_symbols;
        auto rotation=slope==0.?Complex{1.,0.}:std::polar(1.,slope*(count-1)*.5);
        const auto step=slope==0.?Complex{1.,0.}:std::polar(1.,-slope);
        for(std::size_t k=0;k<count;++k) {
            const auto time=end-static_cast<double>(sync_symbols-1-k)*clock_period;
            const auto point=coarse?at_cubic(time):at(time);
            const auto expected=marker_point(k);
            const auto norm=std::norm(expected);
            sum+=point*std::conj(expected)*rotation;
            if(slope!=0.)rotation*=step;
            reference_energy+=norm;
            weighted_position+=k*norm;
            energy+=std::norm(point);
        }
        return {std::norm(sum)/(reference_energy*energy+1e-30),
            sum/reference_energy,energy/count,weighted_position/reference_energy};
    }
    void refresh_gain_training(GainTraining& training) {
        training.next_refresh=sample+static_cast<std::uint64_t>(std::ceil(processing_rate));
        if(waveform_settings.epoch&&!training.candidates.empty())return;
        const auto age=static_cast<double>(training.landmark+sync_symbols-1)/config.symbol_rate;
        auto waveforms=detail::receive_waveforms(config,waveform_settings,age);
        if(std::ranges::equal(waveforms,training.candidates,{},&detail::WaveformContext::epoch,
            [](const auto& entry){return entry.context.epoch();}))return;
        training.candidates.clear();
        training.candidates.reserve(waveforms.size());
        for(auto& context:waveforms) {
            auto& candidate=training.candidates.emplace_back(GainTraining::Reference{std::move(context)});
            for(std::size_t k=0;k<sync_symbols;++k) {
                candidate.word[k]=schedule.training_symbol(training.landmark+k,candidate.context);
                if(k<frame_fit_symbols)candidate.prefix_energy+=std::norm(candidate.word[k]);
            }
        }
    }
    void propose_gain_training(double end,std::span<const Complex> observed,double energy) {
        if(gain_training->selected)return;
        auto& training=*gain_training;
        for(std::size_t i=0;i<training.candidates.size();++i) {
            const auto& candidate=training.candidates[i];
            Complex cross{};
            for(std::size_t k=0;k<frame_fit_symbols;++k)
                cross+=observed[k]*std::conj(candidate.word[k]);
            const auto score=std::norm(cross)/(candidate.prefix_energy*energy+1e-30);
            if(score<=.72||score<=training.best_score)continue;
            training.best_candidate=i;
            training.best_score=score;
            training.best_end=end;
            if(!training.proposal_until)training.proposal_until=end+sps;
        }
    }
    Correlation gain_training_fit(double first,double period,std::span<const Complex> word) const {
        if(word.empty())return {};
        Complex cross{};
        double reference=0.,observed=0.,weighted_position=0.;
        for(std::size_t k=0;k<word.size();++k) {
            const auto value=at(first+k*period);
            const auto power=std::norm(word[k]);
            cross+=value*std::conj(word[k]);
            reference+=power;
            observed+=std::norm(value);
            weighted_position+=k*power;
        }
        if(reference<=0.)return {};
        return {std::norm(cross)/(reference*observed+1e-30),cross/reference,
            observed/word.size(),weighted_position/reference};
    }
    double gain_training_timing(double first,double period,std::span<const Complex> word,
                                double aperture) const {
        constexpr int half_steps=8;
        const auto step=aperture*period/half_steps;
        auto best=first,best_quality=gain_training_fit(first,period,word).quality;
        for(int index=-half_steps;index<=half_steps;++index) {
            const auto time=first+index*step;
            const auto quality=gain_training_fit(time,period,word).quality;
            if(quality>best_quality) {best=time;best_quality=quality;}
        }
        const auto left=gain_training_fit(best-step,period,word).quality;
        const auto right=gain_training_fit(best+step,period,word).quality;
        const auto curvature=left-2*best_quality+right;
        if(curvature< -1e-9)best+=std::clamp(.5*(left-right)/curvature,-1.,1.)*step;
        return best;
    }
    void confirm_gain_training(GainTraining& training) {
        const auto& candidate=training.candidates[training.best_candidate];
        const auto word=std::span(candidate.word);
        const auto prefix=word.first(frame_fit_symbols);
        const auto first=gain_training_timing(training.best_end-(sync_symbols-1)*sps,sps,prefix,.65);
        const auto fit=gain_training_fit(first,sps,prefix);
        training.proposal_until=training.best_score=0.;
        if(fit.quality<=.72||fit.energy<=1e-12)return;
        // The timing and complex scale were estimated only from the prefix.
        // Require a different ciphertext suffix at that timing and scale.
        double held_power=0.,held_error=0.;
        for(std::size_t k=frame_fit_symbols;k<sync_symbols;++k) {
            const auto observed=at(first+k*sps);
            held_power+=std::norm(observed);
            held_error+=std::norm(observed-fit.gain*word[k]);
        }
        if(held_power<=1e-12||held_error>.40*held_power)return;
        const auto training_end=first+(emitted_training_symbols(config)-training.landmark)*sps;
        // Keep the ordinary final fit and a second of timing margin even if
        // a future cable profile shortens the training preceding the marker.
        const auto deadline=std::min(first+2.5*processing_rate,
            training_end-schedule.training_count*sps-processing_rate);
        if(deadline<sample+processing_rate)return;
        training.trial_end_sample=static_cast<std::uint64_t>(std::floor(raw_center(deadline)));
        training.selected=candidate.context;
        training.period=sps;
        training.next_first=first+(sync_symbols+32)*sps;
        training.next_ordinal=training.landmark+sync_symbols+32;
    }
    void measure_gain_training(GainTraining& training) {
        constexpr auto span_symbols=GainTraining::measurement_symbols;
        constexpr std::size_t timing_symbols=48, fit_symbols=768;
        constexpr auto separation=span_symbols-timing_symbols;
        const auto predicted=training.next_first;
        const auto nominal_period=training.period;
        const auto cadence=std::max(span_symbols+32,
            static_cast<std::size_t>(std::ceil(.10*config.symbol_rate)));
        training.next_first+=cadence*nominal_period;
        const auto ordinal=training.next_ordinal;
        training.next_ordinal+=cadence;
        const auto scope=equalizer_lookahead()+2*nominal_period;
        if(raw_center(predicted+(span_symbols-1)*nominal_period+scope)>=training.trial_end_sample)return;
        std::array<Complex,span_symbols> expected{};
        for(std::size_t k=0;k<expected.size();++k)
            expected[k]=schedule.training_symbol(ordinal+k,*training.selected);
        const auto first_word=std::span(expected).first(timing_symbols);
        const auto last_word=std::span(expected).last(timing_symbols);
        auto first=gain_training_timing(predicted,nominal_period,first_word,1.2);
        const auto last=gain_training_timing(first+separation*nominal_period,nominal_period,last_word,1.2);
        auto period=(last-first)/separation;
        if(period<sps*.999||period>sps*1.001)return;
        const auto a=gain_training_fit(first,period,first_word);
        const auto b=gain_training_fit(last,period,last_word);
        if(a.quality<.68||b.quality<.68||std::norm(a.gain)<1e-12||std::norm(b.gain)<1e-12)return;
        auto slope=std::arg(b.gain*std::conj(a.gain))/(separation+b.center-a.center);
        auto phase=std::arg(a.gain)-slope*a.center;
        const auto scale=std::sqrt(.5*(std::norm(a.gain)+std::norm(b.gain)));
        const auto n=equalizer_size;
        constexpr std::size_t guard=16;
        const auto input=[&](std::size_t row,double shift=0.) {
            EqualizerSamples taps{};
            const auto rotation=std::polar(1./scale,-phase-slope*row);
            for(std::size_t k=0;k<n;++k)
                taps[k]=at(first+(row+(static_cast<double>(k)-n/2)*.5)*period+shift)*rotation;
            return taps;
        };
        const auto fit=[&](EqualizerSamples& weights) {
            EqualizerEquations equations{};
            for(std::size_t k=guard;k<fit_symbols-guard;++k) {
                const auto taps=input(k);
                for(std::size_t i=0;i<n;++i) {
                    const auto conjugate=std::conj(taps[i]);
                    for(std::size_t j=i;j<n;++j)equations[i][j]+=conjugate*taps[j];
                    equations[i][n]+=conjugate*expected[k];
                }
            }
            for(std::size_t i=0;i<n;++i) {
                for(std::size_t j=0;j<i;++j)equations[i][j]=std::conj(equations[j][i]);
                equations[i][i]+=1e-4;
            }
            equations[n/2][n]+=1e-4;
            return solve_equalizer(equations,weights,n);
        };
        EqualizerSamples weights{};
        if(!fit(weights))return;
        const auto equalized=[&](std::size_t row,double shift=0.) {
            const auto taps=input(row,shift);
            Complex actual{};
            for(std::size_t i=0;i<n;++i)actual+=weights[i]*taps[i];
            return actual;
        };
        // Independent short timing words can estimate slightly different
        // clocks through ISI. Refine the two remaining drift slopes by
        // linearizing the equalized error on fitting symbols only.
        constexpr auto center=.5*(fit_symbols-1);
        const auto perturbation=.04*period;
        double clock_energy=0.,phase_energy=0.,cross=0.,clock_error=0.,phase_error=0.;
        for(std::size_t k=guard;k<fit_symbols-guard;k+=2) {
            const auto actual=equalized(k);
            const auto error=actual-expected[k];
            const auto age=k-center;
            const auto dp=(equalized(k,perturbation)-equalized(k,-perturbation))*(age/(2*perturbation));
            const auto df=Complex{0.,-age}*actual;
            clock_energy+=std::norm(dp);
            phase_energy+=std::norm(df);
            cross+=std::real(std::conj(dp)*df);
            clock_error-=std::real(std::conj(dp)*error);
            phase_error-=std::real(std::conj(df)*error);
        }
        const auto determinant=clock_energy*phase_energy-cross*cross;
        if(determinant>1e-6*clock_energy*phase_energy) {
            const auto clock_delta=(clock_error*phase_energy-phase_error*cross)/determinant;
            const auto phase_delta=(phase_error*clock_energy-clock_error*cross)/determinant;
            if(std::abs(clock_delta)<.0005*sps&&std::abs(phase_delta)<.002&&
               period+clock_delta>=sps*.999&&period+clock_delta<=sps*1.001) {
                period+=clock_delta;first-=center*clock_delta;
                slope+=phase_delta;phase-=center*phase_delta;
                if(!fit(weights))return;
            }
        }
        training.period=period;
        training.next_first=first+cadence*period;
        double error=0.,reference=0.;
        // Exclude the two timing-nomination words and the fit samples.
        for(std::size_t k=fit_symbols;k<span_symbols-timing_symbols-guard;++k) {
            error+=std::norm(equalized(k)-expected[k]);
            reference+=std::norm(expected[k]);
        }
        if(reference<=0.||!std::isfinite(error)||error<=0.)return;
        const auto first_raw=static_cast<std::uint64_t>(std::max(0.,std::floor(raw_center(first-scope))));
        const auto last_raw=static_cast<std::uint64_t>(std::ceil(raw_center(first+(span_symbols-1)*period+scope)));
        if(last_raw>=training.trial_end_sample)return;
        state.preamble_gain=PreambleGainEvidence{{first_raw,last_raw},training.trial_end_sample,
            std::sqrt(error/reference)};
    }
    void process_gain_training(double time) {
        auto& training=*gain_training;
        if(training.selected) {
            if(raw_center(sample)>=training.trial_end_sample) {
                gain_training.reset();
                state.preamble_gain.reset();
            } else if(sample>=training.next_first+GainTraining::measurement_symbols*training.period+
                       equalizer_lookahead()+4*sps) {
                state.preamble_gain.reset();
                measure_gain_training(training);
            }
        } else if(training.proposal_until) {
            if(time>=training.proposal_until)confirm_gain_training(training);
        } else if(sample>=training.next_refresh)refresh_gain_training(training);
    }
    void propose_opening(double end) {
        double received_energy=0.;
        const auto count=frame_fit_symbols;
        std::array<Complex,sync_symbols> observed{};
        if(!local_tracking) {
            for(std::size_t k=0;k<count;++k) {
                observed[k]=at_cubic(end-static_cast<double>(sync_symbols-1-k)*clock_period);
                received_energy+=std::norm(observed[k]);
            }
            if(received_energy<=count*1e-12)return;
            if(gain_training)propose_gain_training(end,observed,received_energy);
        }
        // The compact cable fallback uses the same independently checked
        // opening as compact acoustic QAM, with the same symbol-energy floor.
        const auto threshold=local_tracking?.65:wire_feedback_eligible()?.32:
            (config.channel==Channel::acoustic||config.channel==Channel::acoustic_short||
             uses_compact_cabled_qam(config))?.55:.72;
        for(candidate_index=0;candidate_index<candidates.size();++candidate_index) {
            double quality,proposal_frequency=0.;
            if(local_tracking)quality=local_marker_quality(end,true);
            else if(detail::uses_slowest_compact_qam(config)) {
                // At 15.625 baud the permitted clock error can rotate a
                // 48-symbol marker enough to obscure its correlation. Estimate
                // the slope from adjacent, separately despread 16-symbol words.
                constexpr std::size_t group=16;
                std::array<Complex,frame_fit_symbols/group> parts{};
                for(std::size_t k=0;k<count;++k)
                    parts[k/group]+=observed[k]*std::conj(candidates[candidate_index].frame[k]);
                Complex cross{};
                for(std::size_t k=1;k<parts.size();++k)cross+=parts[k]*std::conj(parts[k-1]);
                proposal_frequency=std::arg(cross)/group;
                if(std::abs(proposal_frequency)>=pi/compact_carrier_lag)continue;
                Complex sum{},rotation=1.;
                const auto step=std::polar(1.,-proposal_frequency);
                for(std::size_t k=0;k<count;++k) {
                    sum+=observed[k]*std::conj(candidates[candidate_index].frame[k])*rotation;
                    rotation*=step;
                }
                quality=std::norm(sum)/(candidates[candidate_index].fitting_energy*received_energy);
            } else {
                Complex sum{};
                const auto& entry=candidates[candidate_index];
                for(std::size_t k=0;k<count;++k)sum+=observed[k]*std::conj(entry.frame[k]);
                quality=std::norm(sum)/(entry.fitting_energy*received_energy);
            }
            if(quality>threshold&&quality>best_quality) {
                best_quality=quality;best_time=end;best_candidate=candidate_index;best_opening_frequency=proposal_frequency;
                if(!candidate_until)candidate_until=end+sps;
                state.opening={OpeningStage::timing_candidate,{},{}};
                if(detail::uses_slowest_compact_qam(config))
                    state.opening.carrier_error_hz=proposal_frequency*config.symbol_rate/(2*pi);
            }
        }
    }
    void display_opening(double end) const {
        if(!preamble_observer)return;
        const auto fit=correlation<true>(end,best_opening_frequency);
        if(std::norm(fit.gain)<1e-24)return;
        const auto count=std::min<std::size_t>(128,schedule.training_count+sync_symbols);
        for(auto i=count;i>0;--i) {
            const auto age=static_cast<double>(i-1);
            const auto angle=best_opening_frequency*(age-((2.*sync_symbols-frame_fit_symbols-1)*.5));
            const auto point=at_cubic(end-age*clock_period)*std::polar(1.,angle)/fit.gain;
            try {preamble_observer(static_cast<std::complex<float>>(point));} catch(...) {}
        }
    }
    bool equalize_acoustic_terminator() const {
        return !local_tracking&&(config.channel==Channel::acoustic||config.channel==Channel::acoustic_short||
            uses_compact_cabled_qam(config));
    }
    bool verify_terminal(double first) const {
        std::array<Complex,endpoint_symbols> word{};
        double early_reference=0.,late_reference=0.;
        for(std::size_t k=0;k<word.size();++k) {
            word[k]=reference(detail::WaveformDomain::terminal,interval_index,k);
            (k<word.size()/2?early_reference:late_reference)+=std::norm(word[k]);
        }
        if(local_tracking) {
            // A monitored diffuse path can vary across the full terminal.
            // Each piece verifies a local gain on independent observations.
            for(int timing=-local_endpoint_timing_steps;timing<=local_endpoint_timing_steps;++timing) {
                const auto start=first+timing*local_endpoint_timing_step*clock_period;
                unsigned verified=0;
                for(std::size_t k=0;k<word.size();k+=capacity_pilot_symbols) {
                    const auto fit=local_channel(start+k*clock_period,[&](auto j){return word[k+j];});
                    if(fit.usable())++verified;
                }
                if(verified>=3)return true;
            }
            return false;
        }
        if(wire_feedback) {
            // Freeze the DATA equalizer and feedback history for every
            // candidate. Use the pre-existing measured-feedforward check
            // so the expected terminal cannot prove its own presence.
            const auto end=first+(word.size()-1)*clock_period;
            const auto angle=phase+frequency*word.size();
            for(int timing=-endpoint_timing_steps;timing<=endpoint_timing_steps;++timing) {
                auto history=*wire_feedback;
                const auto candidate=end+timing*endpoint_timing_step*clock_period;
                const auto proof=predict_wire_word(history,word,candidate,clock_period,angle,frequency,gain);
                if(proof.prediction.present(word.size())&&proof.error<=.3&&!proof.disagreements)return true;
            }
        }
        // The room response is already tracked by DATA. Freeze its
        // feedforward filter before observing any terminal symbols.
        const auto filter=equalize_acoustic_terminator();
        const auto observe=[&](double time) {
            if(!filter)return at(time);
            Complex value=0.;
            for(std::size_t j=0;j<equalizer_size;++j) {
                const auto offset=(static_cast<double>(j)-equalizer_size/2)*clock_period*.5;
                value+=(equalizer[j]/gain)*at(time+offset);
            }
            return value;
        };
        for(int timing=-endpoint_timing_steps;timing<=endpoint_timing_steps;++timing) {
            const auto start=first+timing*endpoint_timing_step*clock_period;
            std::array<Complex,endpoint_symbols/2> held{};
            Complex early=0.,late=0.;double early_energy=0.,late_energy=0.;
            for(std::size_t k=0;k<endpoint_symbols;++k) {
                const auto value=observe(start+k*clock_period);
                const auto expected=word[k];
                const auto corrected=value*std::conj(expected)*std::polar(1.,-frequency*static_cast<double>(k));
                if(k<endpoint_symbols/2) {early+=corrected;early_energy+=std::norm(value);}
                else {
                    held[k-endpoint_symbols/2]=value;
                    late+=corrected;late_energy+=std::norm(value);
                }
            }
            if(!(early_energy>1e-10&&late_energy>1e-10))continue;
            const auto gain=early/early_reference;
            double held_error=0.;
            for(std::size_t k=endpoint_symbols/2;k<endpoint_symbols;++k) {
                const auto value=held[k-endpoint_symbols/2];
                const auto expected=gain*word[k]*
                    std::polar(1.,frequency*static_cast<double>(k));
                held_error+=std::norm(value-expected);
            }
            const auto held_agreement=1.-held_error/(late_energy+1e-30);
            double score;
            if(filter&&compact_acoustic_framing(config)&&config.marker_spacing_intervals==1) {
                // Explained power already includes the late correlation and
                // penalizes disagreement with the independently fitted gain.
                // Check the early coherence separately.
                const auto early_quality=std::norm(early)/(early_reference*early_energy+1e-30);
                score=std::min(early_quality,held_agreement);
            } else {
                const auto held_quality=std::norm(late)/(late_reference*late_energy+1e-30);
                score=held_quality*held_agreement;
            }
            if(score>.72)return true;
        }
        return false;
    }
    double refine(double time,double radius,double slope=0.) const {
        // A fixed, bounded training timing fit; never a payload/crypto search.
        double best=time,quality=correlation(time,slope).quality;
        for(int i=-4;i<=4;++i) {
            const auto candidate=time+radius*static_cast<double>(i)/4;
            const auto q=correlation(candidate,slope).quality;
            if(q>quality) {quality=q;best=candidate;}
        }
        const auto d=radius/4;
        const auto left=correlation(best-d,slope).quality,right=correlation(best+d,slope).quality;
        const auto curvature=left-2*quality+right;
        if(curvature< -1e-9)best+=std::clamp(.5*(left-right)/curvature,-1.,1.)*d;
        return best;
    }
    struct CapacityFit {double quality=0,phase=0,frequency=0;};
    CapacityFit capacity_training_fit(double end,double period,bool preamble_only=false) const {
        const auto training_count=schedule.training_count;
        const auto count=training_count+(preamble_only?0:frame_fit_symbols)-16;
        constexpr auto short_lag=compact_carrier_lag;
        std::vector<Complex> despread(count);
        Complex first=0,last=0,short_cross=0;
        double energy=0,reference_energy=0;
        for(std::size_t j=0;j<count;++j) {
            const auto k=j+8;
            const auto expected=k<training_count?training_word[k]:
                marker_point(k-training_count);
            const auto age=static_cast<double>(training_count+sync_symbols-1-k);
            const auto value=at(end-age*period);
            despread[j]=value*std::conj(expected);energy+=std::norm(value);
            reference_energy+=std::norm(expected);
            if(j>=short_lag && k+8<training_count)
                short_cross+=despread[j]*std::conj(despread[j-short_lag]);
            if(j<count/4)first+=despread[j];
            if(j>=count-count/4)last+=despread[j];
        }
        const auto separation=static_cast<double>(count-count/4);
        auto slope=std::arg(last*std::conj(first))/separation;
        if(std::norm(short_cross)>0.) {
            // Despread independent symbols before using a short lag to
            // unwrap the long-window carrier estimate.
            const auto rough=std::arg(short_cross)/short_lag;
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
        const auto last_marker_age=training_count+sync_symbols-9;
        return {std::norm(sum)/(reference_energy*energy+1e-30),
            std::arg(sum)+slope*last_marker_age,slope};
    }
    std::pair<double,double> fit_initial_capacity_clock(double end,bool preamble_only=false) const {
        auto period=clock_period;
        double time_radius=.3*sps,period_radius=.001*sps;
        const auto fit_marker_count=preamble_only?0:frame_fit_symbols;
        const double center_age=(schedule.training_count+fit_marker_count-1)*.5+
            sync_symbols-fit_marker_count;
        for(unsigned pass=0;pass<4;++pass) {
            for(unsigned dimension=0;dimension<2;++dimension) {
                const auto radius=dimension?period_radius:time_radius;
                const auto center=dimension?period:end;
                auto best=center;
                auto quality=capacity_training_fit(end,period,preamble_only).quality;
                const auto score=[&](double candidate) {
                    return dimension?capacity_training_fit(end+center_age*(candidate-period),candidate,preamble_only).quality:
                        capacity_training_fit(candidate,period,preamble_only).quality;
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
                    end+=center_age*(best-period);
                    period=best;
                }
                else end=best;
            }
            time_radius*=.3;period_radius*=.3;
        }
        return {end,period};
    }
    void refine_dense_cable_opening_frequency(double end) {
        // The raw marker already admitted this clock and aperture. Weight
        // the preamble's phase residuals by symbol energy, then require the
        // independently sampled half to favor the same small slope change.
        constexpr std::size_t guard=8;
        double weight=0.,age_sum=0.,age_square_sum=0.,phase_sum=0.,age_phase_sum=0.;
        for(std::size_t k=guard+1;k<schedule.training_count-guard;k+=2) {
            const auto age=static_cast<double>(schedule.training_count+sync_symbols-1-k);
            const auto expected=training_word[k];
            const auto cross=at(end-age*clock_period)*std::conj(expected)*std::polar(1.,-phase+frequency*age);
            const auto energy=std::norm(expected),residual=std::arg(cross);
            weight+=energy;age_sum+=energy*age;age_square_sum+=energy*age*age;
            phase_sum+=energy*residual;age_phase_sum+=energy*age*residual;
        }
        const auto adjustment=(age_phase_sum-age_sum*phase_sum/weight)/
            (age_square_sum-age_sum*age_sum/weight);
        if(!std::isfinite(adjustment)||std::abs(adjustment)>3e-5)return;
        Complex original{},refined{};
        for(std::size_t k=guard;k<schedule.training_count-guard;k+=2) {
            const auto age=static_cast<double>(schedule.training_count+sync_symbols-1-k);
            const auto cross=at(end-age*clock_period)*std::conj(training_word[k])*std::polar(1.,frequency*age);
            original+=cross;
            refined+=cross*std::polar(1.,-adjustment*age);
        }
        if(std::norm(refined)>std::norm(original)) {
            frequency-=adjustment;
            phase=std::arg(refined);
        }
    }
    static bool solve_equalizer(EqualizerEquations& equations,EqualizerSamples& weights,
                                std::size_t n) {
        for(std::size_t i=0;i<n;++i) {
            auto pivot=i;
            for(std::size_t j=i+1;j<n;++j)
                if(std::norm(equations[j][i])>std::norm(equations[pivot][i]))pivot=j;
            std::swap(equations[i],equations[pivot]);
            const auto divisor=equations[i][i];
            if(std::abs(divisor)<1e-15)return false;
            for(std::size_t j=i;j<=n;++j)equations[i][j]/=divisor;
            for(std::size_t row=0;row<n;++row)if(row!=i) {
                const auto multiplier=equations[row][i];
                for(std::size_t j=i;j<=n;++j)equations[row][j]-=multiplier*equations[i][j];
            }
        }
        for(std::size_t j=0;j<n;++j)weights[j]=equations[j][n];
        return true;
    }
    void fit_capacity_equalizer(double end,bool initial=false) {
        // Solve a bounded regularized least-squares fractional-spaced filter
        // from the known marker. Decision-directed payload adaptation cannot
        // reliably bootstrap a 128x128 constellation through channel tilt.
        const auto n=equalizer_size;
        constexpr std::size_t guard=8;
        // A stationary wide cable supports a longer supervised fit. Keep
        // it through later markers, whose short fitting prefix has too few
        // observations for a low-noise estimate of all equalizer taps.
        const auto dense_cable=detail::uses_dense_cable_qam(config);
        if(dense_cable&&!initial)return;
        const auto training=(dense_cable||compact_acoustic_framing(config))&&initial?schedule.training_count:0;
        const auto fitting_count=training+frame_fit_symbols;
        const auto expected=[&](std::size_t k) {return k<training?
            training_word[k]:
            marker_point(k-training);};
        for(unsigned pass=0;pass<3;++pass) {
            EqualizerEquations equations{};
            for(std::size_t k=guard;k<fitting_count-guard;++k) {
                const auto time=end-static_cast<double>(training+sync_symbols-1-k)*clock_period;
                EqualizerSamples x{};
                for(std::size_t j=0;j<n;++j)x[j]=at(time+(static_cast<double>(j)-n/2)*clock_period*.5)/gain;
                const auto target=expected(k)*std::polar(1.,phase-frequency*static_cast<double>(training+sync_symbols-1-k));
                for(std::size_t i=0;i<n;++i) {
                    for(std::size_t j=0;j<n;++j)equations[i][j]+=std::conj(x[i])*x[j];
                    equations[i][n]+=std::conj(x[i])*target;
                }
            }
            const double ridge=compact_acoustic_framing(config)?8.:1e-4;
            for(std::size_t i=0;i<n;++i)equations[i][i]+=ridge;
            equations[n/2][n]+=ridge;
            if(!solve_equalizer(equations,equalizer,n))return;
            double sw=0,sy=0,residual=0;
            for(std::size_t k=guard;k<fitting_count-guard;++k) {
                const auto age=static_cast<double>(training+sync_symbols-1-k);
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
            const auto age=static_cast<double>(training+sync_symbols-1-k);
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
        const auto threshold=(config.channel==Channel::acoustic||config.channel==Channel::acoustic_short||
            uses_compact_cabled_qam(config))?.55:.72;
        unsigned present_parts=0;
        double coherent_energy=0,total_energy=0;
        for(std::size_t begin=0;begin<sync_symbols;begin+=capacity_pilot_symbols) {
            const auto count=std::min(part_symbols,sync_symbols-begin);
            Complex sum=0;double energy=0,reference_energy=0;
            for(std::size_t k=begin;k<begin+count;++k) {
                const auto value=at(end-static_cast<double>(sync_symbols-1-k)*clock_period);
                const auto expected=marker_point(k);
                sum+=value*std::conj(expected);energy+=std::norm(value);
                reference_energy+=std::norm(expected);
            }
            const auto coherent=std::norm(sum)/reference_energy;
            const auto quality=coherent/(energy+1e-30);
            if(quality>threshold&&energy/count>std::max(1e-12,gain*gain*.06))++present_parts;
            coherent_energy+=coherent;total_energy+=energy;
        }
        // One phase discontinuity can spoil at most one quarter. Requiring
        // three independently coherent pieces also rejects isolated fragments.
        return present_parts>=3&&coherent_energy/(total_energy+1e-30)>threshold;
    }
    void accept_compact_marker(double end,bool initial) {
        // Fit the opening and a marker prefix. The remaining known symbols
        // verify it without selecting timing, phase or equalizer coefficients.
        const auto old_period=clock_period,old_gain=gain,old_phase=phase;
        const auto old_frequency=frequency,old_noise=noise_variance;
        const auto old_equalizer=equalizer;
        const auto radius=(marker_good?.18:.5)*clock_period;
        const bool slow_wire=detail::uses_slowest_compact_qam(config);
        const auto fit_slope=slow_wire?(initial?best_opening_frequency:frequency):0.;
        auto fitted=refine(end,initial?.8:radius,fit_slope);
        const auto trained=initial&&capacity_training_fit(fitted,clock_period,slow_wire).quality>.55;
        // The slow marker proposal must agree with the separate preamble.
        if(slow_wire&&initial&&!trained)return;
        if(trained) {
            const auto [clock_end,period]=fit_initial_capacity_clock(fitted,slow_wire);
            fitted=clock_end;
            clock_period=period;
            // Both the nominal station oscillator and fractional symbol rate
            // follow the same audio clock on the stationary, unshifted cable.
            // The preamble's 32-symbol phase lag covers ±0.244 Hz, beyond
            // the ±0.180 Hz clock-induced carrier offset admitted here.
            const auto carrier_clock=slow_wire?
                capacity_training_fit(fitted,clock_period,true).frequency*config.symbol_rate/(2*pi):0.;
            const auto regularized=slow_wire?sps*config.carrier_hz/(config.carrier_hz+carrier_clock):
                sps+.25*(clock_period-sps);
            const auto fit_marker_count=slow_wire?0:frame_fit_symbols;
            fitted+=((schedule.training_count+fit_marker_count-1)*.5+
                sync_symbols-fit_marker_count)*(regularized-clock_period);
            clock_period=regularized;
        }
        const auto training=trained?capacity_training_fit(fitted,clock_period,slow_wire):CapacityFit{};
        const auto fit=correlation(fitted,slow_wire&&trained?training.frequency:fit_slope);
        bool present=fit.quality>.55&&fit.energy>1e-12&&(initial||fit.energy>gain*gain*.06);
        if(present) {
            gain=std::abs(fit.gain);
            if(trained) {
                phase=training.phase;frequency=training.frequency;
            } else {
                frequency=initial?0.:old_frequency;
                phase=std::arg(fit.gain)+frequency*(sync_symbols-1-fit.center);
            }
            fit_capacity_equalizer(fitted,initial);
            unsigned errors=0;double residual=0;
            for(std::size_t k=frame_fit_symbols;k<sync_symbols;++k) {
                const auto age=static_cast<double>(sync_symbols-1-k);
                const auto time=fitted-age*clock_period;
                Complex value=0;
                for(std::size_t j=0;j<equalizer_size;++j)
                    value+=equalizer[j]*at(time+(static_cast<double>(j)-equalizer_size/2)*clock_period*.5)/gain;
                value*=std::polar(1.,-phase+frequency*age);
                errors+=(value.real()>0)!=(marker_point(k).real()>0);
                errors+=(value.imag()>0)!=(marker_point(k).imag()>0);
                residual+=std::norm(value-marker_point(k));
            }
            present=errors<=16&&residual<128;
        }
        marker_good=marker_present=present;
        // The clock keeps its current ordinal through a missed frame word.
        // Two adjacent addressed pilots can restore the DATA evidence.
        compact_pilot_recovery=!present&&!initial&&transfer_waveform.has_value();
        if(compact_pilot_recovery)previous_channel={};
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
        state.acquired=true;locked=true;position=sync_symbols;
        state.clock_error_ppm=(clock_period/sps-1)*1e6;
        state.carrier_error_hz=frequency*config.symbol_rate/(2*pi);
        if(initial&&trained) {
            state.opening.clock_error_ppm=state.clock_error_ppm;
            state.opening.carrier_error_hz=state.carrier_error_hz;
        }
        soft.fill(0);
    }
    bool wire_feedback_eligible() const {
        return config.channel==Channel::wire &&
            config.constellation<=4096 && config.symbol_rate>=4000.;
    }
    std::size_t wire_fit_workspace() const {
        if(!wire_feedback_eligible())return 0;
        constexpr auto width=WireDecisionFeedback::width;
        const auto training_scratch=(schedule.training_count+sync_symbols-16)*sizeof(Complex);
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
    struct WireMarker {
        WirePrediction prediction;
        Complex phase_correlation{};
        double error=0.;
        unsigned disagreements=0;
    };
    WireMarker predict_wire_word(WireDecisionFeedback& filter,std::span<const Complex> word,
                                double end,double period,double angle,double slope,double scale) const {
        WireMarker result;
        const auto count=word.size();
        for(std::size_t k=0;k<count;++k) {
            const auto age=static_cast<double>(count-1-k);
            const auto input=wire_input(filter,end-age*period,period,angle-age*slope,slope,scale);
            const auto [observed,feedback]=filter.project(input);
            const auto value=observed+feedback;
            const auto expected=word[k];
            result.prediction.add(observed,expected-feedback);
            result.phase_correlation+=value*std::conj(expected);
            result.error+=std::norm(value-expected);
            result.disagreements+=(value.real()>0)!=(expected.real()>0);
            result.disagreements+=(value.imag()>0)!=(expected.imag()>0);
            filter.observe(expected);
        }
        result.error/=count;
        return result;
    }
    bool try_wire_feedback(double end) {
        if(end<next_wire_fit)return false;
        // Only a distinct locally observed alignment word can propose
        // this bounded solve. Fit the clock on the preceding training,
        // then verify the marker on samples excluded from the solve.
        next_wire_fit=end+std::max(4*sync_symbols*sps,.02*processing_rate);
        const auto [fitted,period]=fit_initial_capacity_clock(end,true);
        const auto carrier=capacity_training_fit(fitted,period,true);
        if(carrier.quality<.25)return false;
        const auto scale=std::sqrt(correlation(end).energy);
        if(!(scale>1e-6))return false;
        constexpr auto width=WireDecisionFeedback::width;
        constexpr auto rows=384;
        constexpr auto guard=16;
        const auto start=schedule.training_count-rows;
        WireDecisionFeedback filter;
        detail::HermitianBand normal;
        normal.reset(width,width-1);
        for(auto k=start-WireDecisionFeedback::feedback_count;k<schedule.training_count-guard;++k) {
            const auto expected=training_word[k];
            if(k>=start) {
                const auto age=static_cast<double>(schedule.training_count+sync_symbols-1-k);
                const auto input=wire_input(filter,fitted-age*period,period,carrier.phase-age*carrier.frequency,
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
            filter.observe(training_word[k]);
        // The marker is excluded from the fit. In addition to exact symbol
        // signs, require a coherent prediction of the observed signal.
        const auto word=std::span(frame_word).first(sync_symbols);
        const auto check=predict_wire_word(filter,word,fitted,period,carrier.phase,carrier.frequency,scale);
        if(check.disagreements || check.error>.15 || !check.prediction.present(sync_symbols))return false;
        wire_feedback=std::move(filter);
        clock_period=period;frequency=carrier.frequency;phase=carrier.phase;gain=scale;
        next_time=fitted+clock_period;marker_end=fitted;
        noise_variance=std::clamp(check.error,1e-9,.3);
        marker_good=marker_present=capacity_interval_present=capacity_pilot_present=true;
        locked=state.acquired=true;position=sync_symbols;
        state.clock_error_ppm=(clock_period/sps-1)*1e6;
        state.carrier_error_hz=frequency*config.symbol_rate/(2*pi);
        state.opening.clock_error_ppm=state.clock_error_ppm;
        state.opening.carrier_error_hz=state.carrier_error_hz;
        soft.fill(0);
        return true;
    }
    void accept_wire_marker(double end) {
        // Each scheduled marker starts from the last observed decisions. A
        // passed marker fills all feedback positions with known symbols.
        const auto count=sync_symbols;
        const auto word=std::span(frame_word).first(count);
        const auto angle=phase+frequency*count;
        auto best=end;
        auto history=*wire_feedback;
        auto check=predict_wire_word(history,word,best,clock_period,angle,frequency,gain);
        for(const int direction:{-1,1}) {
            const auto candidate=end+direction*.12*clock_period;
            auto trial=*wire_feedback;
            const auto score=predict_wire_word(trial,word,candidate,clock_period,angle,frequency,gain);
            if(score.error<check.error && score.prediction.present(count)) {
                best=candidate;
                check=score;
                history=std::move(trial);
            }
        }
        marker_present=check.prediction.present(count) && check.error<=.3;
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
        position=sync_symbols;
        soft.fill(0);
    }
    double ssb_recovery_symbols() const {
        // Relative error across three seconds at opposite edges of the
        // 300 ppm SSB tracking envelope, in whole symbols.
        return std::clamp(std::ceil(3.*600e-6*config.symbol_rate),1.,4.);
    }
    std::optional<double> propose_frame_reanchor(double end,double aperture) const {
        // A transport discontinuity can move the currently addressed marker
        // without changing the sample clock or the ciphertext ordinal. Fit
        // only its prefix before independently checking the held tail.
        const auto step=.25*clock_period;
        const auto steps=static_cast<int>(std::floor(aperture/step));
        auto quality=.72;
        std::optional<double> best;
        for(int k=-steps;k<=steps;++k) {
            const auto center=end+k*step;
            const auto candidate=correlation<true>(center,frequency).quality;
            if(candidate>quality){quality=candidate;best=center;}
        }
        return best;
    }
    void accept_marker(double end,bool initial,std::optional<double> reanchor={}) {
        accept_marker_impl(end,initial,reanchor);
        if(!transfer_waveform) {
            // The opening admits demapping of the fixed nonce only.
            // DATA lock starts with an independently observed frame or pilot.
            state.acquired=false;
            if(locked)state.opening.stage=OpeningStage::tracking;
            else state.opening={};
            return;
        }
        if(marker_good)state.acquired=true;
        else if(!data_anchor_initialized)state.acquired=false;
        if(marker_good) {
            data_anchor_initialized=true;
            activity->verified=true;
            state.opening={};
        }
    }
    std::pair<double,double> equalized_marker_fit(double boundary,double slope) const {
        Complex correlation=0.;
        double energy=0.,reference_energy=0.;
        for(std::size_t k=frame_fit_symbols;k<sync_symbols;++k) {
            const auto age=static_cast<double>(sync_symbols-1-k);
            const auto time=boundary-age*clock_period;
            Complex value=0.;
            for(std::size_t j=0;j<equalizer_size;++j) {
                const auto offset=(static_cast<double>(j)-equalizer_size/2)*clock_period*.5;
                value+=equalizer[j]*at(time+offset)/gain;
            }
            const auto expected=marker_point(k);
            correlation+=value*std::conj(expected)*std::polar(1.,slope*age);
            energy+=std::norm(value);
            reference_energy+=std::norm(expected);
        }
        return {std::norm(correlation)/(energy*reference_energy+1e-30),std::arg(correlation)};
    }
    void track_cable_marker_gain(double boundary) {
        // The marker was already verified using the raw prefix and suffix.
        // Here the equalized tail provides an amplitude estimate. Fit its
        // first half and check the prediction on the other half, so ISI or
        // a changing channel cannot be mistaken for simple gain variation.
        struct Projection {
            Complex cross{};
            double reference=0,observed=0;
        };
        std::array<Projection,2> halves{};
        for(std::size_t k=frame_fit_symbols;k<sync_symbols;++k) {
            const auto age=static_cast<double>(sync_symbols-1-k);
            EqualizerSamples input{};
            const auto value=equalized(boundary-age*clock_period,input)*std::polar(1.,frequency*age);
            const auto expected=marker_point(k);
            auto& half=halves[k>=(frame_fit_symbols+sync_symbols)/2];
            half.cross+=value*std::conj(expected);
            half.reference+=std::norm(expected);
            half.observed+=std::norm(value);
        }
        const auto& fit=halves[0];
        const auto& hold=halves[1];
        const auto model=fit.cross/fit.reference;
        const auto error=hold.observed/hold.reference+std::norm(model)-
            2.*std::real(std::conj(model)*hold.cross)/hold.reference;
        const auto factor=std::abs(fit.cross+hold.cross)/(fit.reference+hold.reference);
        if(error<5e-6&&factor>.95&&factor<1.05)gain*=factor;
    }
    void calibrate_first_dense_cable_word(double boundary) {
        // The accepted first DATA marker measures error at the same clock
        // and amplitude as DATA. The older preamble residual can include
        // phase and gain offsets that have already been corrected.
        if(equalized_marker_fit(boundary,frequency).first<=.99)return;
        double energy=0.,error=0.;
        for(std::size_t k=frame_fit_symbols;k<sync_symbols;++k) {
            const auto age=static_cast<double>(sync_symbols-1-k);
            EqualizerSamples input{};
            const auto value=equalized(boundary-age*clock_period,input)*std::polar(1.,frequency*age);
            const auto expected=marker_point(k);
            energy+=std::norm(expected);
            error+=std::norm(value-expected);
        }
        if(energy>2.&&error<.01*energy) {
            const auto estimate=std::clamp(error/(sync_symbols-frame_fit_symbols-1),1e-9,.3);
            noise_variance=std::min(noise_variance,1.5*estimate);
        }
    }
    void accept_marker_impl(double end,bool initial,std::optional<double> reanchor) {
        if(local_tracking){accept_local_marker(end,initial,reanchor);return;}
        if(wire_feedback){accept_wire_marker(end);return;}
        if(compact_acoustic_framing(config)){accept_compact_marker(end,initial);return;}
        // A missed marker widens only the next scheduled marker's local
        // fit. The public ordinal and already emitted DATA do not move.
        const bool dense_ssb=config.channel==Channel::ssb&&config.constellation>=16;
        const bool dense_cable=detail::uses_dense_cable_qam(config);
        const bool refine_cable_marker=dense_cable&&config.constellation>=65536;
        const bool recovering=(dense_ssb||dense_cable)&&!initial&&!marker_good&&data_anchor_initialized;
        const auto radius=(reanchor?.18:recovering?ssb_recovery_symbols():marker_good?.18:.5)*clock_period;
        // The short marker can correct phase and timing after an interruption.
        // Keep the carrier slope from training and tracked pilots. Refitting
        // it on the noisy marker prefix can put the next pilot out of lock.
        const auto tracked_slope=(dense_ssb||dense_cable)&&!initial?frequency:0.;
        auto fitted=refine(reanchor.value_or(end),initial?.8:radius,tracked_slope);
        const auto old_period=clock_period;
        const auto old_frequency=frequency;
        const bool known_training=initial&&capacity_training_fit(fitted,clock_period).quality>.85;
        if(known_training) {
            const auto [clock_end,period]=fit_initial_capacity_clock(fitted);
            fitted=clock_end;
            clock_period=period;
        }
        const auto fit=correlation(fitted,tracked_slope);
        const auto fit_count=frame_fit_symbols;
        marker_present=fit.quality>((config.channel==Channel::acoustic||config.channel==Channel::acoustic_short)?.55:.72) && fit.energy>1e-12 && (initial || fit.energy>gain*gain*.06);
        marker_good=marker_present;
        double fitted_frequency=old_frequency;
        const auto center=tracked_slope==0.?fit.center:(fit_count-1)*.5;
        auto fitted_phase=std::arg(fit.gain)+fitted_frequency*(sync_symbols-1-center);
        if(marker_good) {
            if(known_training) {
                const auto trained=capacity_training_fit(fitted,clock_period);
                fitted_phase=trained.phase;
                fitted_frequency=trained.frequency;
            } else if(initial) {
                // Obtain a provisional carrier slope from the independent
                // prefix before inspecting the held-out tail.
                Complex first=0.,last=0.;
                for(std::size_t k=0;k<fit_count;++k) {
                    const auto age=static_cast<double>(sync_symbols-1-k);
                    const auto point=at(fitted-age*clock_period)*std::conj(marker_point(k));
                    (k<fit_count/2?first:last)+=point;
                }
                fitted_frequency=std::clamp(std::arg(last*std::conj(first))/(fit_count/2),-.06,.06);
                fitted_phase=std::arg(fit.gain)+fitted_frequency*(sync_symbols-1-fit.center);
            }
            const bool dense=dense_ssb||(config.channel==Channel::fm&&config.constellation>=64)||
                dense_cable;
            // Dense constellation points can cross a sign axis under noise.
            // Check the independent tail against the fixed prefix gain and
            // phase prediction before fitting the equalizer.
            const auto verification_gain=std::abs(fit.gain);
            unsigned disagreements=0;
            double verification_error=0.,verification_energy=0.;
            for(std::size_t k=fit_count;k<sync_symbols;++k) {
                const auto age=static_cast<double>(sync_symbols-1-k);
                const auto point=at(fitted-age*clock_period)*std::polar(1.,-fitted_phase+fitted_frequency*age);
                const auto expected=marker_point(k);
                if(dense) {
                    verification_error+=std::norm(point-verification_gain*expected);
                    verification_energy+=std::norm(point);
                } else {
                    disagreements+=(point.real()>0)!=(expected.real()>0);
                    disagreements+=(point.imag()>0)!=(expected.imag()>0);
                }
            }
            marker_good=dense?verification_error<.28*verification_energy:disagreements==0;
        }
        if(marker_good&&refine_cable_marker&&!initial) {
            // Admission uses the independent raw marker. Refine only its
            // current sampling time and phase in the equalized signal, where
            // filter shoulders no longer bias the dense constellation servo.
            const auto score=[&](double boundary) {return equalized_marker_fit(boundary,tracked_slope);};
            auto candidate=fitted;
            auto step=.025*clock_period;
            auto measurement=score(candidate);
            for(unsigned pass=0;pass<2;++pass) {
                const auto left=score(candidate-step);
                const auto right=score(candidate+step);
                const auto curvature=left.first+right.first-2.*measurement.first;
                if(curvature<-1e-14) {
                    candidate+=step*std::clamp(.5*(left.first-right.first)/curvature,-1.,1.);
                    measurement=score(candidate);
                } else if(left.first>std::max(measurement.first,right.first)) {
                    candidate-=step;
                    measurement=left;
                } else if(right.first>measurement.first) {
                    candidate+=step;
                    measurement=right;
                }
                step*=.25;
            }
            if(measurement.first>.9) {
                fitted=candidate;
                fitted_phase=measurement.second;
            }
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
            if(!initial&&!recovering&&!reanchor) {
                const auto correction=fitted-end;
                const auto distance=total_interval_symbols(config,config.marker_spacing_intervals);
                clock_period=std::clamp(clock_period+.08*correction/static_cast<double>(distance),sps*.999,sps*1.001);
            }
            // The stationary cable equalizer keeps the opening's input
            // scale. Raw DATA markers still verify timing and phase, but
            // their unequalized ISI biases both gain and residual noise.
            // Keep the calibrated scale and the variance tracked by the
            // equalized pilots when the addressed DATA calendar is active.
            if(!dense_cable||initial) {
                gain=std::abs(fit.gain);
                noise_variance=std::clamp(1-fit.quality,1e-9,.3);
            }
            phase=fitted_phase;frequency=fitted_frequency;
            next_time=fitted+clock_period;
            marker_end=fitted;
            group_phase_anchor=0;
            if(config.channel==Channel::acoustic||config.channel==Channel::acoustic_short) {
                // Supervised fractional-spaced NLMS on the known marker. No
                // payload decisions or source interpretation select a lock.
                equalizer.fill(0);equalizer[equalizer_size/2]=1.;
                for(unsigned pass=0;pass<24;++pass)for(std::size_t k=6;k<fit_count-6;++k) {
                    const auto time=fitted-static_cast<double>(sync_symbols-1-k)*clock_period;
                    EqualizerSamples input{};Complex actual=0;double power=.01;
                    for(std::size_t j=0;j<equalizer_size;++j) {
                        input[j]=at(time+(static_cast<double>(j)-10)*clock_period*.5)/gain;
                        actual+=equalizer[j]*input[j];power+=std::norm(input[j]);
                    }
                    const auto target=marker_point(k)*
                        std::polar(1.,phase-frequency*static_cast<double>(sync_symbols-1-k));
                    for(std::size_t j=0;j<equalizer_size;++j)
                        equalizer[j]+=.35*(target-actual)*std::conj(input[j])/power;
                }
            }
            const bool highest_cable_order=equalizer_size==maximum_equalizer_size;
            if(highest_cable_order&&known_training)refine_dense_cable_opening_frequency(fitted);
            fit_capacity_equalizer(fitted,dense_cable&&known_training);
            if(dense_cable&&transfer_waveform&&!initial)
                track_cable_marker_gain(fitted);
            if(highest_cable_order&&transfer_waveform&&!initial&&interval_index==0)
                calibrate_first_dense_cable_word(fitted);
            if(refine_cable_marker&&known_training) {
                // The opening fit excludes the marker's held suffix. Use
                // that suffix after equalization to anchor phase before
                // interpreting the independently protected nonce.
                const auto [coherence,anchor]=equalized_marker_fit(fitted,frequency);
                if(coherence>.9)phase=anchor;
            }
        } else next_time=end+clock_period;
        state.acquired=true;locked=true;position=sync_symbols;
        state.clock_error_ppm=(clock_period/sps-1)*1e6;
        state.carrier_error_hz=frequency*config.symbol_rate/(2*pi);
        if(initial) {
            if(known_training)state.opening.clock_error_ppm=state.clock_error_ppm;
            state.opening.carrier_error_hz=state.carrier_error_hz;
        }
        soft.fill(0);
    }
    template<class Known>
    PilotChannel local_channel(double first,Known known,bool coarse=false,double phase_slope=0.) const {
        Complex fitted=0.,checked=0.;
        double energy=0.,fit_reference=0.,check_reference=0.;
        constexpr auto count=capacity_pilot_symbols;
        // Exclude the edges next to unknown DATA. Compare independent
        // interleaved halves before using their combined channel estimate.
        for(std::size_t k=2;k<count-2;++k) {
            const auto time=first+k*clock_period;
            auto z=coarse?at_cubic(time):at(time);
            if(phase_slope!=0.)z*=std::polar(1.,phase_slope*((count-1)*.5-k));
            const auto reference=known(k);
            (k%2?checked:fitted)+=z*std::conj(reference);
            (k%2?check_reference:fit_reference)+=std::norm(reference);
            energy+=std::norm(z);
        }
        const auto n=static_cast<double>(count-4);
        const auto reference_energy=fit_reference+check_reference;
        const auto gain=(fitted+checked)/reference_energy;
        const auto fidelity=reference_energy*std::real(fitted*std::conj(checked))/
            (fit_reference*check_reference*energy+1e-30);
        return {gain,std::max((energy-reference_energy*std::norm(gain))/n,1e-12),fidelity};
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
            basis[row]={marker_point(known-1),marker_point(known),marker_point(known+1)};
            observed[row]=at(first+symbol*clock_period);
            energy+=std::norm(observed[row]);
        }
        if(!(energy>1e-12))return 0.;
        detail::HermitianBand normal;
        double error=0.;
        for(std::size_t parity=0;parity<2;++parity) {
            // Fit six samples and predict the opposite six. Reject singular
            // fresh words through the factorization check.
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
        double strongest=0.;
        // Fit the first half of the word. The second half supplies
        // independent verification at the fitted timing.
        for(std::size_t start=0;start<sync_symbols/2;start+=capacity_pilot_symbols) {
            const auto first=end-(sync_symbols-1-start)*clock_period;
            const auto scored=local_channel(first,[&](auto k){return marker_point(start+k);},coarse);
            const auto quality=std::clamp(scored.quality,0.,1.);
            strongest=std::max(strongest,quality);
        }
        return strongest;
    }
    static constexpr std::size_t local_opening_preamble_words=12;
    PilotChannel local_opening_preamble_channel(double end,std::size_t word) const {
        const auto symbols=word*capacity_pilot_symbols;
        const auto first=end-(sync_symbols+symbols-1)*clock_period;
        const auto start=schedule.training_count-symbols;
        return local_channel(first,[&](auto k){return training_word[start+k];});
    }
    std::optional<NoncePilotEvidence> provisional_opening_evidence(double end,double quality,unsigned held_support) const {
        if(quality<=.85)return {};
        // Reuse the already fitted opening time and the two disjoint
        // holdouts. Even one faded fitting word can leave three useful
        // observations. The weaker holdouts authorize a proposal only.
        std::array<double,2> fitting{};
        for(std::size_t i=0;i<fitting.size();++i) {
            const auto start=i*capacity_pilot_symbols;
            const auto first=end-(sync_symbols-1-start)*clock_period;
            fitting[i]=local_channel(first,[&](auto k){return marker_point(start+k);}).quality;
        }
        if(std::min(fitting[0],fitting[1])>.75)
            return NoncePilotEvidence{ProvisionalOpening::both_prefix_words};
        if(quality>.92&&held_support==2)
            return NoncePilotEvidence{ProvisionalOpening::single_prefix_with_holdouts};
        // One faded marker word can hide the opening even at a good mean
        // SNR. Verify the same timing against disjoint keyed preamble words.
        // Check a fixed number of recent words to corroborate this proposal.
        constexpr unsigned required_words=2;
        if(!held_support||schedule.training_count<local_opening_preamble_words*capacity_pilot_symbols||
           coherent_stop.stop_requested())return {};
        unsigned verified=0;
        for(std::size_t word=1;word<=local_opening_preamble_words;++word) {
            const auto fit=local_opening_preamble_channel(end,word);
            if(fit.usable()&&fit.quality>.75)++verified;
            if(verified==required_words)
                return NoncePilotEvidence{ProvisionalOpening::single_prefix_with_holdouts};
        }
        return {};
    }
    struct LocalOpeningTime {
        double sample;
        bool both_preamble_halves_verified;
    };
    LocalOpeningTime refine_local_opening_time(double end) const {
        if(schedule.training_count<local_opening_preamble_words*capacity_pilot_symbols)return {end,false};
        // A single strong marker word can select a poor fractional sampling
        // phase in a selective fade. Fit across alternating addressed words
        // immediately before this marker, then check the remaining words.
        // Limit the correction to less than half of the addressed symbol.
        const auto measure=[&](double time,std::size_t first_word) {
            double score=0.;
            unsigned verified=0;
            for(auto word=first_word;word<=local_opening_preamble_words;word+=2) {
                const auto fit=local_opening_preamble_channel(time,word);
                const auto quality=std::clamp(fit.quality,0.,1.);
                score+=quality*quality;
                verified+=fit.usable()&&quality>.75;
            }
            return std::pair{score,verified};
        };
        auto best=end;
        auto best_fit=measure(end,2);
        for(int offset=-6;offset<=6;++offset) {
            if(coherent_stop.stop_requested())return {end,false};
            const auto trial=end+offset*.08*clock_period;
            const auto fit=measure(trial,2);
            if(fit.first>best_fit.first) {
                best=trial;
                best_fit=fit;
            }
        }
        if(best==end)return {end,false};
        const auto [score,verified]=measure(best,1);
        if(verified<2||score<=measure(end,1).first)return {end,false};
        return {best,best_fit.second>=2};
    }
    std::pair<double,double> fit_local_marker(double end,bool initial) const {
        double best=end,quality=local_marker_quality(end,false);
        const auto radius=(initial?.7:.48)*clock_period;
        for(int i=-4;i<=4;++i) {
            const auto time=end+i*radius/4.;
            const auto candidate=local_marker_quality(time,false);
            if(candidate>quality){quality=candidate;best=time;}
        }
        return {best,quality};
    }
    struct LocalMarkerHoldouts {
        PilotChannel edge;
        unsigned verified=0,support=0;
        bool present() const {return verified==sync_symbols/2/capacity_pilot_symbols;}
    };
    LocalMarkerHoldouts check_local_marker(double boundary,bool initial) const {
        // Verify the portion excluded from the timing fit. Separate short
        // pieces keep a localized fade from cancelling the whole marker.
        LocalMarkerHoldouts result;
        for(std::size_t start=sync_symbols/2;start<sync_symbols;start+=capacity_pilot_symbols) {
            const auto first=boundary-(sync_symbols-1-start)*clock_period;
            const auto scored=local_channel(first,[&](auto k){return marker_point(start+k);});
            result.verified+=scored.usable();
            result.support+=initial&&scored.quality>.45&&std::norm(scored.gain)>1e-12;
            result.edge=scored;
        }
        return result;
    }
    bool tracks_compact_radio_phase() const {
        return radio_audio_channel(config.channel)&&detail::uses_narrow_acoustic_tracking(config);
    }
    double fit_compact_radio_phase(double end) const {
        // The RF proposal can include the instantaneous phase slope of a
        // fading path. Average short-lag products from the addressed
        // preamble to estimate the residual over a longer observation.
        // The even symbols fit the phase. The odd symbols verify it.
        constexpr std::size_t lag=8,guard=8;
        std::array<Complex,lag> history{};
        std::array<Complex,2> sums{};
        std::array<double,2> normalization{};
        for(std::size_t k=guard;k+guard<schedule.training_count;++k) {
            if(k%64==0&&coherent_stop.stop_requested())return 0.;
            const auto age=static_cast<double>(schedule.training_count+sync_symbols-1-k);
            const auto value=at(end-age*clock_period)*std::conj(training_word[k]);
            auto& previous=history[k%lag];
            if(k>=guard+lag) {
                const auto product=value*std::conj(previous);
                sums[k%2]+=product;
                normalization[k%2]+=std::abs(product);
            }
            previous=value;
        }
        const auto turn=std::arg(sums[0]);
        const auto prediction=std::real(sums[1]*std::polar(1.,-turn));
        if(std::abs(sums[0])<=.55*normalization[0]||prediction<=.55*normalization[1]||
           prediction<=sums[1].real())return 0.;
        return turn/lag;
    }
    std::optional<double> propose_local_frame_reanchor(double end,double aperture) const {
        const auto step=.25*clock_period;
        const auto steps=static_cast<int>(std::floor(aperture/step));
        double best=end,quality=.6;
        for(int offset=-steps;offset<=steps;++offset) {
            if(coherent_stop.stop_requested())return {};
            const auto candidate=end+offset*step;
            const auto score=local_marker_quality(candidate,false);
            if(score>quality){quality=score;best=candidate;}
        }
        if(best!=end&&check_local_marker(best,false).present())return best;
        return {};
    }
    void accept_local_marker(double end,bool initial,std::optional<double> reanchor) {
        auto [best,quality]=reanchor?std::pair{*reanchor,local_marker_quality(*reanchor,false)}:
            fit_local_marker(end,initial);
        constexpr auto count=capacity_pilot_symbols;
        constexpr auto first_held=sync_symbols/2;
        auto held=check_local_marker(best,initial);
        if(interval_index==0&&!held.present()&&
           config.channel==Channel::ssb&&config.symbol_rate==175.&&config.constellation==4) {
            // A scalar fit can fail under resolvable adjacent-symbol leakage.
            // Check the clock-addressed opening and the first nonce-bound
            // frame on their own held words and unchanged timing points.
            unsigned predicted=0;
            for(std::size_t start=first_held;start<sync_symbols;start+=count) {
                const auto first=best-(sync_symbols-1-start)*clock_period;
                if(marker_prediction_quality(first,start)>.55)++predicted;
            }
            held.verified=std::max(held.verified,predicted);
        }
        bool present=quality>.6&&held.present();
        if(!present&&initial) {
            if(!detail::uses_narrow_acoustic_tracking(config)&&
               !detail::uses_fast_radio_qam_tracking(config))return;
            provisional_nonce_pilots=provisional_opening_evidence(best,quality,held.support);
            const auto refinement=refine_local_opening_time(best);
            const auto refined=refinement.sample;
            if(refined!=best) {
                const auto refined_held=check_local_marker(refined,true);
                // A preamble fit can rescue the sampling phase of a marker
                // that failed both held words. Apply the ordinary marker
                // checks at that phase before starting to decode the nonce.
                present=!provisional_nonce_pilots&&refined_held.present()&&
                    local_marker_quality(refined,false)>.6;
                if(!present&&!provisional_nonce_pilots&&config.extended_single_carrier_nonce&&
                   detail::supports_extended_radio_nonce(config)) {
                    // The original prefix proposed this ordinal. A disjoint
                    // preamble fit now supplies the sampling phase, where
                    // the marker tail and upcoming pilots must corroborate it.
                    provisional_nonce_pilots=provisional_opening_evidence(refined,quality,refined_held.support);
                }
                if(!present&&!provisional_nonce_pilots&&quality>.6&&refined_held.verified&&
                   refinement.both_preamble_halves_verified) {
                    // A faded opening still needs an independent marker
                    // word at the corroborated phase. Admit only the fixed
                    // nonce trial, subject to all forward pilot checks.
                    provisional_nonce_pilots=NoncePilotEvidence{ProvisionalOpening::single_prefix_with_holdouts};
                }
                if(present||provisional_nonce_pilots) {
                    best=refined;
                    held=refined_held;
                }
            }
            if(!present&&!provisional_nonce_pilots)return;
        }
        if(present||provisional_nonce_pilots) {
            // A discrete change in PCM time is independent of the sample rate.
            if(!initial&&!reanchor)clock_period=std::clamp(clock_period+.03*(best-end)/interval_symbols(config,interval_index),
                sps*.9997,sps*1.0003);
            if(initial&&tracks_compact_radio_phase()) {
                frequency=fit_compact_radio_phase(best);
                state.carrier_error_hz=frequency*config.symbol_rate/(2*pi);
            }
            previous_channel=held.edge;
        } else previous_channel={};
        marker_present=capacity_interval_present=present;
        marker_good=present;
        locked=true;
        state.acquired=!provisional_nonce_pilots;
        state.clock_error_ppm=(clock_period/sps-1)*1e6;
        next_time=((present||provisional_nonce_pilots)?best:end)+clock_period;
        position=sync_symbols;
        soft.fill(0);
    }
    template<class Known>
    double fit_nonce_pilot_timing(double first,Known known) const {
        // The even symbols choose the phase. The odd symbols are held
        // for the existing pilot qualification at that phase.
        auto best=0.,best_score=0.;
        for(int step=-6;step<=6;++step) {
            const auto offset=step*.1*clock_period;
            Complex cross{};
            double observed=0.,reference=0.;
            for(std::size_t k=2;k<capacity_pilot_symbols-2;k+=2) {
                const auto value=at(first+k*clock_period+offset);
                const auto expected=known(k);
                cross+=value*std::conj(expected);
                observed+=std::norm(value);
                reference+=std::norm(expected);
            }
            const auto score=std::norm(cross)/(observed*reference+1.e-30);
            if(score>best_score){best=offset;best_score=score;}
        }
        return best;
    }
    bool complete_local_group(std::size_t start,std::size_t available) {
        constexpr auto count=capacity_pilot_symbols;
        const auto first=next_time-(count-1)*clock_period;
        const auto known_pilot=[&](std::size_t index) {return pilot_word[index];};
        // Refer each pilot fit to its center and remove measured residual
        // rotation before interpolating between non-overlapping pilot words.
        const auto phase_slope=(detail::uses_slowest_compact_qam(config)||tracks_compact_radio_phase())?
            frequency:0.;
        auto current=local_channel(first,known_pilot,false,phase_slope);
        double adjustment=0.;
        if(provisional_nonce_pilots&&!current.usable()&&config.extended_single_carrier_nonce&&
           detail::supports_extended_radio_nonce(config)) {
            const auto offset=fit_nonce_pilot_timing(first,known_pilot);
            const auto qualified=local_channel(first+offset,known_pilot);
            if(qualified.usable()) {
                current=qualified;
                adjustment=offset;
            }
        }
        // Verify the next known pilot before it can influence timing. This
        // forward evidence and the nonce credential must both agree before
        // a tentative clock is reported as an acquired signal.
        if(provisional_nonce_pilots&&!provisional_nonce_pilots->observe(current.usable())) {
            reject_nonce();
            return false;
        }
        const bool acquiring_nonce=!transfer_waveform;
        if(adjustment==0.) {
            auto quality=current.quality;
            for(const auto step:{-.28,-.14,.14,.28}) {
                if(!acquiring_nonce&&std::abs(step)>.14)continue;
                const auto trial=local_channel(first+step*clock_period,known_pilot,false,phase_slope);
                if(trial.quality<=quality)continue;
                quality=trial.quality;
                adjustment=step*clock_period;
                if(acquiring_nonce)current=trial;
            }
        }
        if(current.usable()) {
            if(!provisional_nonce_pilots)observe_present_group(available+count);
            if(previous_channel.usable()) {
                // Two adjacent, independently verified pilot words can
                // restore local tracking at the existing ordinal after a
                // missed marker. The first good word establishes an endpoint
                // only. No timing search can jump a public group or interval.
                marker_good=capacity_interval_present=true;
                if(!acquiring_nonce) {
                    state.acquired=data_anchor_initialized=true;
                    state.opening={};
                }
                const auto nv=current.residual+previous_channel.residual;
                const auto scale=4.*std::numbers::sqrt2/nv;
                const auto phase_span=phase_slope*(available+count);
                const auto previous_gain=phase_span==0.?previous_channel.gain:
                    previous_channel.gain*std::polar(1.,phase_span);
                double squared_error=0.;
                std::size_t observed=0;
                std::array<double,detail::dense_cable_apsk::bits> metrics;
                for(std::size_t index=0;index<available;++index) {
                    const auto fraction=(index+.5*(count+1.))/(available+count);
                    auto h=previous_gain*(1.-fraction)+current.gain*fraction;
                    if(phase_span!=0.)h*=std::polar(1.,phase_span*(fraction-1.));
                    // The fixed nonce is still part of acquisition. Use
                    // the current pilot's fractional timing fit to sample
                    // its adjoining symbols from the receiver's local ring.
                    const auto received=acquiring_nonce&&adjustment!=0.?
                        at(first-(available-index)*clock_period+adjustment):capacity_group[index];
                    const auto projected=received*std::conj(h);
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
                            const auto label=demap_single_carrier(value,
                                std::span<double>(metrics).first(bps));
                            closest=schedule.point(label);
                            const auto reliability=2.*channel_power/nv;
                            for(unsigned bit=0;bit<bps&&offset+bit<soft.size();++bit)
                                soft[offset+bit]=static_cast<float>(std::clamp(metrics[bit]*reliability,-24.,24.));
                        }
                        squared_error+=std::norm(value-closest);
                        ++observed;
                        const auto& point_observer=acquiring_nonce&&preamble_observer?preamble_observer:observer;
                        if(point_observer)try{point_observer(static_cast<std::complex<float>>(value));}catch(...){}
                    }
                }
                if(observed) {
                    state.evm=std::sqrt(.95*state.evm*state.evm+.05*squared_error/observed);
                    ++state.evm_revision;
                }
            }
            next_time+=.16*adjustment;
        } else if(transfer_waveform)clear_timing_lock();
        previous_channel=current;
        return true;
    }
    Complex equalized(double time,EqualizerSamples& input) const {
        Complex value=0;
        for(std::size_t k=0;k<equalizer_size;++k) {
            input[k]=at(time+(static_cast<double>(k)-static_cast<double>(equalizer_size/2))*clock_period*.5)/gain;
            value+=input[k]*equalizer[k];
        }
        return value*std::polar(1.,-phase);
    }
    void track(Complex value,Complex expected,const EqualizerSamples& input,bool train) {
        // At high baud and constellation order the coded stream can be
        // decodable even when many individual hard labels are wrong.
        if(!marker_good||(detail::uses_dense_cable_qam(config)&&!train))return;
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
    bool uses_cable_fill_phase() const {
        return uses_cable_apsk(config)&&config.constellation==cable_apsk_order&&
            config.code_rate==CodeRate::six_sevenths&&cable_apsk_shape(config)==CableApskShape::t23&&
            schedule.pilot_period()==detail::dense_cable_pilot_interval_count;
    }
    double observe_cable_pilot_phase(double correction,double residual,double reference_energy,
                                     std::size_t pilot_count) {
        const auto age=.5*(pilot_count-1);
        const CablePilotPhase current{next_time-age*clock_period,phase+correction-age*frequency,
            .5*std::max(0.,residual)/reference_energy,interval_index};
        const auto previous=std::exchange(previous_cable_pilot,current);
        const bool adjacent=previous&&previous->ordinal+schedule.pilot_period()==interval_index&&
            previous->ordinal/config.marker_spacing_intervals==interval_index/config.marker_spacing_intervals;
        const auto width=adjacent?(current.center-previous->center)/clock_period:
            static_cast<double>(capacity_group_size+pilot_count);
        const bool observed=adjacent&&width>200.&&width<800.;
        if(observed) {
            // Account for endpoint measurement error before estimating
            // the residual phase variance per symbol.
            const auto innovation=std::remainder(current.angle-previous->angle-width*frequency,2*pi);
            const auto diffusion=(innovation*innovation-current.variance-previous->variance)/width;
            cable_phase_diffusion+=.08*(diffusion-cable_phase_diffusion);
            if(cable_phase_observations<8)++cable_phase_observations;
        }
        const auto estimate=std::clamp(cable_phase_diffusion,0.,1e-7);
        if(!uses_cable_fill_phase())
            return observed&&cable_phase_observations==8?estimate*width:0.;

        // A declared oscillator supplies a conservative prior across the
        // current group, even if the preceding pilot or calendar edge is
        // unsuitable for estimating a new increment. It never admits lock.
        cable_phase_start_variance=observed?previous->variance:.5*noise_variance/capacity_pilot_symbols;
        cable_phase_end_variance=current.variance;
        return (cable_phase_prior>0.?cable_phase_prior:estimate)*width;
    }
    unsigned demap_single_carrier(Complex value,std::span<double> metrics,double bridge=0.) const {
        if(schedule.apsk)
            return detail::dense_cable_apsk::demap(*schedule.apsk,value,metrics,noise_variance,bridge);
        return square_qam_soft_demodulate(config.constellation,value,metrics);
    }
    double group_fraction(std::size_t index,std::size_t count,std::size_t pilot_count) const {
        return (static_cast<double>(index)+pilot_count*.5+1)/(count+pilot_count);
    }
    detail::FillPhaseFit fit_filled_angles(std::size_t past,std::size_t intervals,std::size_t pilot_count,
                                   double correction,double span_variance) const {
        detail::FillPhaseFit fit{.span=span_variance,.early=cable_phase_start_variance,.late=cable_phase_end_variance};
        if(!uses_cable_fill_phase()||!transfer_waveform||intervals>fit.maximum||!span_variance)return fit;
        const auto& polar=*schedule.apsk;
        const auto sigma=std::sqrt(.5*noise_variance);
        std::array<double,detail::FillPhaseFit::maximum> noises{};
        for(std::size_t interval=0;interval<intervals;++interval) {
            const auto index=(interval+1)*schedule.data_symbols-1;
            const auto f=group_fraction(index,capacity_group_size,pilot_count);
            const auto nominal=group_phase_anchor*(1.-f)+correction*f;
            const auto value=capacity_group[index]*std::polar(1.,-nominal);
            const auto radius_square=std::norm(value);
            if(radius_square<.04)continue;
            const auto mask=waveform().label(detail::WaveformDomain::data,past-intervals+interval,
                schedule.data_symbols-1,bps);
            const auto measured=polar.filled_symbol_phase(value,mask,sigma);
            const auto measured_variance=.5*noise_variance/radius_square;
            if(!measured||(*measured)*(*measured)>25.*(fit.covariance(f,f)+measured_variance))continue;
            fit.times[fit.count]=f;
            fit.residuals[fit.count]=*measured;
            noises[fit.count]=measured_variance;
            ++fit.count;
        }
        fit.initialize(noises);
        return fit;
    }
    void demap_capacity_group(std::size_t start,std::size_t available,double correction,
                              std::size_t pilot_count,std::size_t group_offset=0,double gain_ratio=1.,
                              double phase_variance=0.,const detail::FillPhaseFit* fit=nullptr) {
        // Keep only one bounded group. The independent timing word gives
        // the endpoint for residual phase and gain interpolation across DATA.
        std::array<double,detail::dense_cable_apsk::bits> metrics{};
        auto evm=state.evm;
        const auto& point_observer=!transfer_waveform&&preamble_observer?preamble_observer:observer;
        const auto count=capacity_group_size?capacity_group_size:available;
        const bool apsk=schedule.apsk;
        const auto variance=std::max(1e-9,noise_variance);
        for(std::size_t symbol_index=0;symbol_index<available;++symbol_index) {
            const auto index=group_offset+symbol_index;
            const auto fraction=group_fraction(index,count,pilot_count);
            const auto residual=group_phase_anchor*(1-fraction)+correction*fraction;
            auto value=capacity_group[index]*std::polar(1.,-residual);
            if(gain_ratio!=1.)value/=1.+fraction*(gain_ratio-1.);
            const auto remaining=1.-fraction;
            auto phase_bridge=phase_variance*fraction*remaining+
                cable_phase_start_variance*remaining*remaining+cable_phase_end_variance*fraction*fraction;
            // The final symbol combines known fill and unknown payload.
            // Retain its independently scored pilot likelihood.
            if(fit&&fit->count&&symbol_index+1<available) {
                const auto [extra,posterior]=fit->at(fraction);
                value*=std::polar(1.,-extra);
                phase_bridge=posterior;
            }
            const auto closest=demap_single_carrier(value,std::span<double>(metrics).first(bps),phase_bridge);
            if(point_observer)try{point_observer(static_cast<std::complex<float>>(value));}catch(...){}
            const auto offset=(start+symbol_index)*bps;
            if(std::norm(value)<6) {
                const auto bits=offset<soft.size()?std::min<std::size_t>(bps,soft.size()-offset):0;
                if(!apsk&&phase_variance>0.) {
                    // Conditioning on the two pilot phases leaves bridge
                    // variance u(1-u). Rotation couples the other axis into
                    // each projection. Scale the axis variance to the same
                    // units as the complex additive noise estimate.
                    const auto bridge=2.*phase_variance*fraction*(1.-fraction);
                    const auto i_precision=1./(variance+bridge*value.imag()*value.imag());
                    const auto q_precision=1./(variance+bridge*value.real()*value.real());
                    for(std::size_t bit=0;bit<bits;++bit)
                        soft[offset+bit]=static_cast<float>(std::clamp(metrics[bit]*(bit<bps/2?i_precision:q_precision),-24.,24.));
                } else {
                    for(std::size_t bit=0;bit<bits;++bit)
                        soft[offset+bit]=static_cast<float>(std::clamp(metrics[bit]/variance,-24.,24.));
                }
            }
            const auto error=std::norm(value-schedule.point(closest));
            evm=std::sqrt(.99*evm*evm+.01*error);
        }
        state.evm=evm;
        ++state.evm_revision;
    }
    void observe_pilot_evm(double residual,std::size_t count) {
        auto variance=state.evm*state.evm;
        for(std::size_t k=0;k<count;++k)variance=.99*variance+.01*residual;
        state.evm=std::sqrt(variance);
        ++state.evm_revision;
    }
    void complete_capacity_intervals(std::size_t ordinal_after_group,bool present,bool demapped,
                                     double correction,std::size_t pilot_count,double gain_ratio=1.,
                                     double phase_variance=0.) {
        // Commit the staged intervals in their original order only after
        // the following timing word independently confirms presence.
        const auto intervals=capacity_group_size/schedule.data_symbols;
        if(present&&marker_good) {
            emit_pending_intervals();
            std::optional<detail::FillPhaseFit> fill;
            if(uses_cable_fill_phase()&&demapped&&gain_ratio==1.)
                fill=fit_filled_angles(ordinal_after_group,intervals,pilot_count,correction,phase_variance);
            for(std::size_t interval=0;interval<intervals;++interval) {
                soft.fill(0);
                if(demapped)demap_capacity_group(0,schedule.data_symbols,correction,pilot_count,
                                                 interval*schedule.data_symbols,gain_ratio,phase_variance,fill?&*fill:nullptr);
                if(std::none_of(soft.begin(),soft.end(),[](float f){return f!=0;}))++state.erased_intervals;
                unmask_data(detail::WaveformDomain::data,physical_interval_bits,ordinal_after_group-intervals+interval);
                sink(soft);++state.intervals;
            }
        } else {
            state.erased_intervals+=intervals;
            pending_absent_intervals+=intervals;
        }
        capacity_group_size=0;
        soft.fill(0);
    }
    void observe_final_capacity_pilot(double first) {
        constexpr auto count=capacity_pilot_symbols;
        std::array<Complex,count> word{};
        const auto prior=interval_index-1;
        const auto offset=schedule.interval_symbols(prior);
        for(std::size_t k=0;k<count;++k)
            word[k]=reference(detail::WaveformDomain::timing,prior,offset+k);
        double error,correction;
        if(wire_feedback) {
            // Freeze the feedback history for the optional word. Measured
            // feedforward evidence, independent of the supplied decisions,
            // must verify it before the receiver can advance.
            auto history=*wire_feedback;
            const auto end=first+(count-1)*clock_period;
            const auto proof=predict_wire_word(history,word,end,clock_period,phase+count*frequency,frequency,gain);
            if(!proof.prediction.present(count)||proof.error>.08)return;
            error=proof.error;
            correction=std::arg(proof.phase_correlation);
            *wire_feedback=std::move(history);
        } else {
            Complex correlation=0.;
            double energy=0.,reference_energy=0.;
            for(std::size_t k=0;k<count;++k) {
                EqualizerSamples input{};
                const auto value=equalized(first+k*clock_period,input)*
                    std::polar(1.,-frequency*static_cast<double>(k+1));
                correlation+=value*std::conj(word[k]);
                energy+=std::norm(value);
                reference_energy+=std::norm(word[k]);
            }
            error=(energy+reference_energy-2*std::abs(correlation))/reference_energy;
            if(error>.08||std::norm(correlation)<.4*reference_energy*energy)return;
            correction=std::arg(correlation);
        }
        const auto span=capacity_group_size+count;
        complete_capacity_intervals(interval_index,true,true,correction,count);
        observe_pilot_evm(std::max(0.,error),count);
        next_time+=(count-1)*clock_period;
        observe_present_group(span);
        next_time+=clock_period;
        phase+=count*frequency+correction;
    }
    void observe_present_group(std::size_t symbol_count) noexcept {
        if(activity)activity->verified=true;
        // The causal matched filter uses decimated coordinates. Each
        // half-band stage emits on its second input and delays 31 ticks at
        // that stage's input rate. Account for both in original PCM ticks.
        const auto last=raw_center(next_time+.5*clock_period);
        const auto first=last-symbol_count*clock_period*low_rate_factor;
        if(first<0 || last<=first)return;
        const auto begin=static_cast<std::uint64_t>(std::ceil(first));
        const auto end=static_cast<std::uint64_t>(std::floor(last));
        if(begin>=end)return;
        if(transfer_waveform&&opening_input_origin&&accepted_nonce) {
            // These reports are emitted only after a scheduled DATA/pilot
            // group has passed independent presence checks. Servo phase
            // updates can move the fitted support edge by a fraction of a
            // symbol, so sample-adjacent ranges are not a continuity test.
            // Invalid or erased groups reset the run at their decision site.
            if(last_timing_support_end) {
                const auto prior=static_cast<std::uint64_t>(std::floor(*last_timing_support_end));
                if(end>prior&&timing_locked_samples<=std::numeric_limits<std::uint64_t>::max()-(end-prior))
                    timing_locked_samples+=end-prior;
                else if(end>prior)timing_locked_samples=std::numeric_limits<std::uint64_t>::max();
            } else timing_locked_samples=end-begin;
            if(!last_timing_support_end||last>*last_timing_support_end)last_timing_support_end=last;
            state.waveform_timing=WaveformTiming{transfer_waveform->epoch(),*accepted_nonce,
                *opening_input_origin,timing_locked_samples};
        }
        auto& range=state.last_present_signal;
        if(range && begin>=range->first && begin<=range->past_last+1 && end>=range->past_last)
            range->past_last=end;
        else range=ReceivedSignalRange{begin,end};
    }
    double raw_pilot_coherence() const {
        // Check the fixed addressed pilot at the existing servo timing and
        // slope. Matched-filter samples are independent of the equalizer's
        // ongoing adaptation, so that adaptation cannot manufacture proof.
        Complex sum{},rotation=1.;
        const auto step=std::polar(1.,frequency);
        double energy=0.;
        for(std::size_t k=capacity_pilot_symbols;k-->0;) {
            const auto point=at(next_time-(capacity_pilot_symbols-1-k)*clock_period);
            sum+=point*std::conj(pilot_word[k])*rotation;
            energy+=std::norm(point);
            rotation*=step;
        }
        return std::norm(sum)/(pilot_reference_energy*energy+1.e-30);
    }
    void process_symbol() {
        ++state.symbols;
        EqualizerSamples input{};
        phase+=frequency;
        const bool use_local_pilots=local_tracking||compact_pilot_recovery;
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
        } else value=use_local_pilots?at(next_time):equalized(next_time,input);
        const auto adapt=[&](Complex expected,bool known) {
            if(!wire_feedback) {
                track(value,expected,input,known);
                return;
            }
            if(wire_signal && marker_good && capacity_pilot_present)
                wire_feedback->adapt(*feedback_input,expected-value);
            wire_feedback->observe(wire_signal?expected:Complex{});
        };
        const auto protected_bits=transfer_waveform?physical_interval_bits:schedule.nonce_bits;
        const auto data_count=(protected_bits+bps-1)/bps;
        const auto pilot_count=schedule.pilot_count_for_interval(interval_index,protected_bits);
        const bool grouped=transfer_waveform&&schedule.pilot_period()>1;
        const auto marker_count=marker_size(config,interval_index);
        const auto stride=spacing(config);
        const auto local=position-marker_count;
        const auto group=local/(stride+pilot_count);
        const auto within=local%(stride+pilot_count);
        const auto start=group*stride;
        const auto available=std::min(stride,data_count-start);
        if(within==available)prepare_pilot(position,pilot_count);
        if(within<available) {
            capacity_group[grouped?capacity_group_size++:within]=value;
            if(!use_local_pilots&&(!grouped||wire_feedback)) {
                std::array<double,detail::dense_cable_apsk::bits> metrics;
                const auto closest=demap_single_carrier(value,std::span<double>(metrics).first(bps));
                adapt(schedule.point(closest),false);
            }
        } else if(use_local_pilots) {
            const auto index=within-available;
            if(index+1==pilot_count&&!complete_local_group(start,available))return;
        } else {
            const auto index=within-available;
            const bool protect_cable_pilot=transfer_waveform&&!wire_feedback&&detail::uses_dense_cable_qam(config);
            if(index==0) {
                if(protect_cable_pilot)pilot_equalizer_start=equalizer;
                pilot_correlation=0;pilot_energy=0;pilot_error=0;pilot_disagreements=0;
                wire_pilot_prediction={};
                pilot_prefix_projection={};pilot_prefix_energy=0;
            }
            const auto expected=pilot_word[index];
            auto observed=value;
            if(protect_cable_pilot) {
                // Candidate tap updates must not validate their own pilot.
                // Read the whole addressed word through the same trusted
                // equalizer that was used to observe the adjacent DATA.
                Complex fixed{};
                for(std::size_t tap=0;tap<equalizer_size;++tap)
                    fixed+=pilot_equalizer_start[tap]*input[tap];
                observed=fixed*std::polar(1.,-phase);
            }
            pilot_correlation+=observed*std::conj(expected);pilot_energy+=std::norm(observed);
            if(protect_cable_pilot&&index<pilot_count/2) {
                pilot_prefix_projection+=observed*std::conj(expected);
                pilot_prefix_energy+=std::norm(expected);
            }
            pilot_error+=std::norm(observed-expected);
            pilot_disagreements+=(observed.real()>0)!=(expected.real()>0);
            pilot_disagreements+=(observed.imag()>0)!=(expected.imag()>0);
            if(wire_feedback)wire_pilot_prediction.add(wire_observed,expected-wire_correction);
            adapt(expected,true);
            if(index+1==pilot_count) {
                const auto expected_pilot_energy=pilot_reference_energy;
                const bool incoherent=std::norm(pilot_correlation)<.4*expected_pilot_energy*pilot_energy ||
                    (wire_feedback && !wire_pilot_prediction.present(pilot_count));
                // Physical presence is independent of exact marker signs
                // and demapping phase. Evaluate this complete known word,
                // rather than latching a past bad pilot for every later
                // data symbol. A mere energy or nearest-QAM test would
                // let unrelated tones/noise manufacture presence.
                const auto prediction_error=(pilot_energy+expected_pilot_energy-2*std::abs(pilot_correlation))/expected_pilot_energy;
                const bool slow_wire=detail::uses_slowest_compact_qam(config);
                // Tighten the short pilot's presence test. Under isotropic
                // complex noise the correlation bound is .08^7 for eight
                // observations versus .30^15 for the regular 16-symbol word.
                const auto pilot_threshold=compact_acoustic_framing(config)?.8:pilot_count<capacity_pilot_symbols?.08:.3;
                const bool capacity_group_present=slow_wire?raw_pilot_coherence()>.65:
                    !incoherent&&prediction_error<=pilot_threshold&&
                    (!compact_acoustic_framing(config)||pilot_disagreements<=2);
                if(capacity_group_present) {
                    capacity_interval_present=true;
                    if(activity)activity->verified=true;
                }
                capacity_pilot_present=capacity_group_present;
                // The normal presence test permits residual errors far too
                // large to train a stationary high-order cable equalizer.
                // Keep the last usable fit through a dropout or added sound.
                // The 12 dB observation allowance leaves room for the short
                // pilot's noise estimate to fluctuate around its running mean.
                // Half a square-QAM step in signal amplitude is the minimum
                // allowance, so a previously quiet link can admit a genuine
                // increase in noise that its constellation can still resolve.
                const auto pilot_fit_limit=std::max(
                    dense_cable_pilot_excess_variance*noise_variance,1.5/(config.constellation-1));
                const bool reliable_pilot=!protect_cable_pilot||
                    (capacity_group_present&&prediction_error<=pilot_fit_limit);
                const auto pilot_correction=std::arg(pilot_correlation);
                // A coherent jump changes phase at the current word. Its
                // size and phase-independent fit justify holding the old
                // channel, frequency and noise estimates across the step.
                const bool phase_jump=protect_cable_pilot&&capacity_group_present&&
                    prediction_error<=std::min(.02,4.*pilot_fit_limit)&&
                    2.*(1.-std::cos(pilot_correction))>25.*pilot_fit_limit;
                const bool demapped=reliable_pilot&&
                    pilot_error/expected_pilot_energy<=(compact_acoustic_framing(config)?.8:.3)&&!incoherent;
                double gain_ratio=1.;
                auto channel_error=prediction_error;
                if(protect_cable_pilot&&marker_good&&capacity_group_present) {
                    const auto first=pilot_prefix_projection/pilot_prefix_energy;
                    const auto second=(pilot_correlation-pilot_prefix_projection)/
                        (expected_pilot_energy-pilot_prefix_energy);
                    const auto adjusted_error=std::max(0.,pilot_energy/expected_pilot_energy-
                        std::norm(pilot_correlation/expected_pilot_energy));
                    const auto scale=std::abs(pilot_correlation)/expected_pilot_energy;
                    const auto noise_limit=std::max(1.5/(config.constellation-1),4.*noise_variance);
                    // Two halves must agree on the same complex gain. A
                    // significant coherent scale change is a servo correction,
                    // while a poor fit remains an erasure under the old gate.
                    if(scale>.95&&scale<1.05&&std::norm(first-second)<noise_limit&&adjusted_error<noise_limit&&
                       (scale-1.)*(scale-1.)>std::max(2.e-8,.3*adjusted_error)) {
                        gain_ratio=scale;
                        channel_error=adjusted_error;
                    }
                }
                if(protect_cable_pilot&&(!demapped||phase_jump||gain_ratio!=1.))equalizer=pilot_equalizer_start;
                const auto tracked_symbols=(grouped?capacity_group_size:available)+pilot_count;
                double phase_variance=0.;
                cable_phase_start_variance=cable_phase_end_variance=0.;
                if(grouped&&equalizer_size==maximum_equalizer_size) {
                    if(marker_good&&demapped&&!phase_jump&&gain_ratio==1.)
                        phase_variance=observe_cable_pilot_phase(pilot_correction,channel_error,expected_pilot_energy,pilot_count);
                    else previous_cable_pilot.reset();
                }
                if(grouped)complete_capacity_intervals(interval_index+1,capacity_group_present,demapped,
                                                       pilot_correction,pilot_count,gain_ratio,phase_variance);
                gain*=gain_ratio;
                if(demapped&&capacity_group_present)observe_present_group(tracked_symbols);
                else clear_timing_lock();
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
                    // A coherent phase or gain jump can spoil the current
                    // group. Anchor the next group on the verified word.
                    if(marker_good&&capacity_group_present&&(reliable_pilot||phase_jump||gain_ratio!=1.))
                        phase+=pilot_correction;
                } else if(marker_good) {
                    // Known pilots carry unambiguous carrier evidence.
                    if(!grouped)demap_capacity_group(start,available,pilot_correction,pilot_count,0,gain_ratio);
                    observe_pilot_evm(std::max(0.,prediction_error),pilot_count);
                    if(phase_jump) {
                        phase+=pilot_correction;
                        group_phase_anchor=0.;
                    } else {
                        phase+=.8*pilot_correction;
                        const auto frequency_bound=slow_wire?pi/compact_carrier_lag:.06;
                        frequency=std::clamp(frequency+(compact_acoustic_framing(config)?.03:.15)*pilot_correction/
                            static_cast<double>(tracked_symbols),-frequency_bound,frequency_bound);
                        group_phase_anchor=.2*pilot_correction;
                        if(wire_feedback)
                            noise_variance=std::clamp(.8*noise_variance+.2*pilot_error/expected_pilot_energy,1e-9,.3);
                        else if(detail::uses_dense_cable_qam(config))
                            noise_variance=std::clamp(.95*noise_variance+.05*std::max(0.,channel_error),1e-9,.3);
                    }
                }
            }
        }
        advance_symbol(protected_bits,grouped);
    }
    void advance_symbol(std::size_t protected_bits,bool grouped) {
        next_time+=clock_period;
        if(++position==schedule.interval_symbols(interval_index,protected_bits)) {
            if(!transfer_waveform) {
                complete_nonce();
                return;
            }
            if(!grouped) {
                if(std::none_of(soft.begin(),soft.end(),[](float f){return f!=0;}))++state.erased_intervals;
                if(marker_good&&capacity_interval_present) {
                    unmask_data(detail::WaveformDomain::data,physical_interval_bits,interval_index);
                    emit_pending_intervals();sink(soft);++state.intervals;
                }
                else ++pending_absent_intervals;
            }
            capacity_interval_present=false;
            position=0;
            terminal_boundary_checked=false;
            ++interval_index;
            soft.fill(0);
            // Leave the whole known word in the matched-filter ring, then make
            // an independent coherence/presence and timing decision on it.
            if(marker_size(config,interval_index))prepare_frame();
        }
    }

    using CablePilotRotations=std::array<Complex,detail::dense_cable_pilot_symbols>;
    std::pair<double,Complex> cable_pilot_fit(double end,std::size_t count,
                                             const CablePilotRotations& rotation,bool fixed_equalizer) const {
        Complex sum{};
        double received_energy=0.,reference_energy=0.;
        for(std::size_t index=0;index<count;++index) {
            const auto age=static_cast<double>(detail::dense_cable_pilot_symbols-1-index);
            const auto time=end-age*clock_period;
            Complex measurement{};
            if(fixed_equalizer) {
                for(std::size_t tap=0;tap<equalizer_size;++tap) {
                    const auto offset=(static_cast<double>(tap)-equalizer_size/2)*clock_period*.5;
                    measurement+=pilot_equalizer_start[tap]*at(time+offset)/gain;
                }
            } else measurement=at_cubic(time)/gain;
            measurement*=rotation[index];
            sum+=measurement*std::conj(pilot_word[index]);
            received_energy+=std::norm(measurement);
            reference_energy+=std::norm(pilot_word[index]);
        }
        return {std::norm(sum)/(reference_energy*received_energy+1.e-30),sum/reference_energy};
    }

    enum class CablePilotReanchor { idle,pending,recovered };
    CablePilotReanchor try_cable_pilot_reanchor() {
        // One currently addressed short word after a previous word failed.
        // The fitting prefix cannot verify itself. Keep any shift proposals
        // inside 45 ms and attempt at most twice before the normal marker.
        if(!transfer_waveform||(marker_good&&capacity_pilot_present)||!data_anchor_initialized||
           pilot_reanchor_attempts>=2||!detail::uses_dense_cable_qam(config)||
           (config.constellation!=4194304&&!uses_cable_apsk(config))||
           schedule.pilot_period()!=detail::dense_cable_pilot_interval_count||
           position!=schedule.interval_symbols(interval_index)-1||
           !schedule.pilot_count_for_interval(interval_index,physical_interval_bits))return CablePilotReanchor::idle;
        constexpr std::size_t count=detail::dense_cable_pilot_symbols,fit_count=5;
        const bool missed_frame=!marker_good;
        const auto next_ordinal=interval_index+schedule.pilot_period();
        if(missed_frame&&next_ordinal/config.marker_spacing_intervals!=interval_index/config.marker_spacing_intervals)
            return CablePilotReanchor::idle;
        const auto span=missed_frame?
            schedule.total_interval_symbols(next_ordinal+1)-schedule.total_interval_symbols(interval_index+1):0;
        const auto separation=span*clock_period;
        const auto aperture=.045*processing_rate;
        if(!pilot_reanchor_ready)pilot_reanchor_ready=next_time+separation+aperture+equalizer_lookahead();
        if(sample<=*pilot_reanchor_ready)return CablePilotReanchor::pending;
        pilot_reanchor_ready.reset();
        // A quiet aperture cannot provide a word. This test only skips work;
        // successful source evidence still requires both addressed checks.
        double local_energy=0.;
        for(double time=next_time-aperture;time<=next_time+aperture;time+=4.*clock_period)
            local_energy=std::max(local_energy,std::norm(at_cubic(time)));
        if(local_energy<gain*gain*.1)return CablePilotReanchor::idle;
        // Count actual searches so a muted span cannot spend the budget.
        ++pilot_reanchor_attempts;

        const auto coarse_step=.125*clock_period;
        const auto bins=static_cast<int>(std::floor(aperture/coarse_step));
        CablePilotRotations rotation;
        for(std::size_t k=0;k<count;++k)
            rotation[k]=std::polar(1.,frequency*static_cast<double>(count-1-k));
        double score=.94,fitted=next_time;
        bool found=false;
        for(int i=-bins;i<=bins;++i) {
            if((i+bins)%256==0&&coherent_stop.stop_requested())return CablePilotReanchor::pending;
            if(std::abs(i)<=2)continue;
            const auto time=next_time+i*coarse_step;
            const auto [q,projection]=cable_pilot_fit(time,fit_count,rotation,false);
            if(q>score&&std::abs(projection)>.8&&std::abs(projection)<1.2) {
                score=q;fitted=time;found=true;
            }
        }
        if(!found)return CablePilotReanchor::idle;

        const auto refine=[&](double point,std::size_t used) {
            auto step=coarse_step;
            for(unsigned k=0;k<3;++k) {
                const auto left=cable_pilot_fit(point-step,used,rotation,true).first;
                const auto mid=cable_pilot_fit(point,used,rotation,true).first;
                const auto right=cable_pilot_fit(point+step,used,rotation,true).first;
                const auto curve=left+right-2.*mid;
                if(curve<-1e-12)point+=step*std::clamp(.5*(left-right)/curve,-1.,1.);
                else if(left>std::max(mid,right))point-=step;
                else if(right>mid)point+=step;
                step*=.25;
            }
            return point;
        };

        fitted=refine(fitted,fit_count);
        const auto [fit_quality,prefix_gain]=cable_pilot_fit(fitted,fit_count,rotation,true);
        double held_energy=0.,held_error=0.;
        for(std::size_t index=fit_count;index<count;++index) {
            const auto age=static_cast<double>(count-1-index);
            Complex observed{};
            for(std::size_t tap=0;tap<equalizer_size;++tap) {
                const auto offset=(static_cast<double>(tap)-equalizer_size/2)*clock_period*.5;
                observed+=pilot_equalizer_start[tap]*at(fitted-age*clock_period+offset)/gain;
            }
            observed*=rotation[index];
            held_energy+=std::norm(pilot_word[index]);
            held_error+=std::norm(observed-prefix_gain*pilot_word[index]);
        }
        if(fit_quality<.97||held_error>.012*held_energy||
           std::abs(prefix_gain)<.85||std::abs(prefix_gain)>1.15)
            return CablePilotReanchor::idle;

        fitted=refine(fitted,count);
        const auto [full_quality,pilot_gain]=cable_pilot_fit(fitted,count,rotation,true);
        if(full_quality<.97||std::abs(fitted-next_time)>aperture)
            return CablePilotReanchor::idle;

        if(missed_frame) {
            // A missed full marker needs more proof than one timing word.
            // Check the immediately following address at the same proposed
            // displacement and tracked phase. Neither timing nor phase is
            // fitted again on those eight held symbols.
            double second_error=0.;
            const auto second_first=schedule.interval_symbols(next_ordinal)-count;
            const auto predicted_gain=pilot_gain*std::polar(1.,frequency*span);
            double second_energy=0.;
            for(std::size_t index=0;index<count;++index) {
                const auto known=reference(detail::WaveformDomain::timing,next_ordinal,second_first+index);
                const auto age=static_cast<double>(count-1-index);
                Complex observed{};
                for(std::size_t tap=0;tap<equalizer_size;++tap) {
                    const auto offset=(static_cast<double>(tap)-equalizer_size/2)*clock_period*.5;
                    observed+=pilot_equalizer_start[tap]*at(fitted+separation-age*clock_period+offset)/gain;
                }
                observed*=rotation[index];
                second_energy+=std::norm(known);
                second_error+=std::norm(observed-predicted_gain*known);
            }
            second_error/=second_energy;
            if(second_error>.001)return CablePilotReanchor::idle;
        }
        marker_good=true;
        equalizer=pilot_equalizer_start;
        phase=std::arg(pilot_gain);group_phase_anchor=0.;
        next_time=fitted;
        capacity_pilot_present=capacity_interval_present=true;
        if(activity)activity->verified=true;
        ++state.symbols;
        // This group was observed before reanchoring. Emit its erasures at
        // the original positions and let following groups advance normally.
        complete_capacity_intervals(interval_index+1,true,false,0.,count);
        advance_symbol(physical_interval_bits,true);
        return CablePilotReanchor::recovered;
    }
    double equalizer_lookahead() const {
        return std::max(8.,.5*(equalizer_size/2))*sps+18.;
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
            if(time<static_cast<double>(sync_symbols+2)*sps)return;
            if(!candidate_until&&sample>=next_epoch_refresh)refresh_epochs();
            if(gain_training)process_gain_training(time);
            // The coarse search proposes a clock epoch and a timing
            // hypothesis. Full-precision held-out evidence admits lock.
            propose_opening(time);
            if(candidate_until && time>=candidate_until) {
                candidate_index=best_candidate;
                prepare_training();
                frame_word=candidates[candidate_index].frame;
                display_opening(best_time);
                accept_marker(best_time,true);
                if(locked&&gain_training) {
                    gain_training.reset();
                    state.preamble_gain.reset();
                }
                best_quality=0;candidate_until=0;
            }
        }
        while(locked && !state.physical_complete) {
            if(position==0&&!terminal_boundary_checked) {
                // A short terminal can be verified before the ordinary
                // frame word at this same boundary has fully arrived.
                const auto first=next_time-(marker_size(config,interval_index)?
                    static_cast<double>(sync_symbols-1)*clock_period:0.);
                const auto final_pilot=capacity_group_size?schedule.final_pilot_symbols(interval_index):0;
                const auto last=first+(endpoint_symbols+final_pilot-1)*clock_period;
                const auto filter_lookahead=(equalize_acoustic_terminator()||wire_feedback)?equalizer_size/2*.5:0.;
                const auto timing_lookahead=local_tracking?local_endpoint_timing_steps*local_endpoint_timing_step:
                    endpoint_timing_steps*endpoint_timing_step;
                const auto lookahead=(filter_lookahead+timing_lookahead)*clock_period;
                if(static_cast<double>(sample)<=last+lookahead+18)break;
                terminal_boundary_checked=true;
                if(final_pilot)observe_final_capacity_pilot(first);
                if(!coherent_stop.stop_requested()&&transfer_waveform&&
                   verify_terminal(first+final_pilot*clock_period)) {
                    if(capacity_group_size)complete_capacity_intervals(interval_index,false,false,0.,0);
                    emit_pending_intervals();
                    state.physical_complete=!coherent_stop.stop_requested();
                    break;
                }
            }
            if(static_cast<double>(sample)<=next_time+equalizer_lookahead())break;
            if(position==0 && marker_size(config,interval_index)) {
                const auto end=next_time;
                std::optional<double> reanchor;
                const bool dense_cable=detail::uses_dense_cable_qam(config);
                const bool dense_ssb=config.channel==Channel::ssb&&config.constellation>=16;
                if(local_tracking&&detail::uses_fast_radio_qam_tracking(config)&&
                   transfer_waveform&&data_anchor_initialized) {
                    // Only the current addressed frame may correct a PCM
                    // time step. Observe both sides of its existing boundary
                    // before qualifying a new phase against held symbols.
                    const auto distance=schedule.interval_symbols(interval_index);
                    const auto aperture=std::min(.5*distance*clock_period,.045*processing_rate);
                    if(!frame_reanchor_ready) {
                        const auto [fitted,quality]=fit_local_marker(end,false);
                        if(quality<=.6||!check_local_marker(fitted,false).present())
                            frame_reanchor_ready=end+aperture+equalizer_lookahead();
                    }
                    if(frame_reanchor_ready) {
                        if(static_cast<double>(sample)<=*frame_reanchor_ready)break;
                        frame_reanchor_ready.reset();
                        reanchor=propose_local_frame_reanchor(end,aperture);
                    }
                } else if((dense_ssb||dense_cable)&&!local_tracking&&!wire_feedback&&transfer_waveform&&
                   data_anchor_initialized) {
                    // Hold just this marker until its bounded late aperture
                    // is observable. The filtered ring already retains the
                    // following DATA at either corrected timing.
                    // A hardware PCM time step is measured in seconds, not
                    // symbols. Keep adjacent full-marker apertures disjoint
                    // even when DATA-only intervals lie between them.
                    const auto distance=dense_cable?
                        schedule.total_interval_symbols(config.marker_spacing_intervals):
                        schedule.interval_symbols(interval_index);
                    const auto seconds=dense_cable?dense_cable_reanchor_seconds:.045;
                    const auto aperture=std::min(.5*distance*clock_period,seconds*processing_rate);
                    if(!frame_reanchor_ready&&correlation(end,frequency).quality<=.72&&
                       correlation(refine(end,.18*clock_period,frequency),frequency).quality<=.72)
                        frame_reanchor_ready=end+aperture+equalizer_lookahead();
                    if(frame_reanchor_ready) {
                        if(static_cast<double>(sample)<=*frame_reanchor_ready)break;
                        frame_reanchor_ready.reset();
                        reanchor=propose_frame_reanchor(end,aperture);
                    }
                }
                pilot_reanchor_attempts=0;
                accept_marker(end,false,reanchor);
                state.symbols+=sync_symbols;
            } else {
                const auto outcome=try_cable_pilot_reanchor();
                if(outcome==CablePilotReanchor::pending)break;
                if(outcome==CablePilotReanchor::idle)process_symbol();
            }
        }
        if(activity&&!state.physical_complete&&!coherent_stop.stop_requested()) {
            if(const auto lock=activity->observe(filtered_value,sample,clock_period)) {
                if(completion.observe(sample*low_rate_factor,*lock)) {
                    pending_absent_intervals=0;
                    state.physical_complete=true;
                }
            }
        }
    }
    std::size_t consume(std::span<const float> samples) {
        if(eof)throw std::logic_error("samples supplied after fast receiver EOF");
        if(state.physical_complete)return 0;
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
            ++used;
            if(state.physical_complete) {
                completion_input_tick=input_samples();
                break;
            }
        }
        return used;
    }
};

struct Transmitter::Pending {
    Profile profile;
    IntervalReader source;
    SymbolObserver observer;
    WaveformSettings waveform;
};

std::uint64_t tape_mark_samples(const Profile& profile) {
    validate(profile);
    return detail::tape_mark::sample_count(profile);
}

Transmitter::Transmitter(Profile p,IntervalReader source,SymbolObserver observer,WaveformSettings waveform) {
    validate(p);
    if(!source)throw Error("Fast transmitter requires an interval source");
    if(p.modulation==ModulationFamily::fsk)validate_waveform_assumptions(p,{});
    pending_=std::make_unique<Pending>(Pending{p,std::move(source),std::move(observer),std::move(waveform)});
    if(pending_->waveform.epoch)initialize();
}

void Transmitter::initialize() {
    if(!pending_)return;
    auto& [p,source,observer,waveform]=*pending_;
    auto context=detail::transmit_waveform(p,waveform);
    epoch_=context.epoch();
    if(waveform.mark_tape)tape_mark_=detail::tape_mark::encode(p,epoch_);
    if(p.modulation==ModulationFamily::fsk) {
        fsk_=std::make_unique<fsk::Transmitter>(p,std::move(source),std::move(observer),std::move(context));
    } else if(p.acoustic_ofdm) {
        acoustic_=std::make_unique<acoustic_ofdm::Transmitter>(p,std::move(source),std::move(observer),std::move(context));
    } else {
        impl_=std::make_unique<Impl>(validated(p),std::move(source),std::move(observer),std::move(context));
    }
    pending_.reset();
}
Transmitter::~Transmitter()=default;
Transmitter::Transmitter(Transmitter&&) noexcept=default;
Transmitter& Transmitter::operator=(Transmitter&&) noexcept=default;
std::size_t Transmitter::read(std::span<float> out) {
    if(out.empty())return 0;
    if(output_==Output::analytic)throw Error("Fast transmitter already supplies analytic audio");
    initialize();
    output_=Output::pcm;
    const auto mark=std::min(out.size(),tape_mark_.size()-tape_mark_read_);
    for(std::size_t i=0;i<mark;++i)out[i]=tape_mark_[tape_mark_read_+i].real();
    tape_mark_read_+=mark;
    out=out.subspan(mark);
    if(out.empty())return mark;
    if(fsk_)return mark+fsk_->read(out);
    return mark+(acoustic_?acoustic_->read(out):impl_->read(out));
}
std::size_t Transmitter::read_analytic(std::span<std::complex<float>> out) {
    if(out.empty())return 0;
    if(output_==Output::pcm)throw Error("Fast transmitter already supplies real PCM");
    initialize();
    output_=Output::analytic;
    const auto mark=std::min(out.size(),tape_mark_.size()-tape_mark_read_);
    std::ranges::copy(std::span(tape_mark_).subspan(tape_mark_read_,mark),out.begin());
    tape_mark_read_+=mark;
    out=out.subspan(mark);
    if(out.empty())return mark;
    if(fsk_)return mark+fsk_->read_analytic(out);
    return mark+(acoustic_?acoustic_->read_analytic(out):impl_->read(out));
}
bool Transmitter::finished() const{if(pending_)return false;if(fsk_)return fsk_->finished();return acoustic_?acoustic_->finished():impl_->done;}
std::uint64_t Transmitter::samples_generated() const {
    if(pending_)return 0;
    if(fsk_)return tape_mark_read_+fsk_->samples_generated();
    return tape_mark_read_+(acoustic_?acoustic_->samples_generated():impl_->sample);
}
std::size_t Transmitter::workspace_bytes() const {
    if(pending_)return sizeof(Pending);
    const auto mark=tape_mark_.capacity()*sizeof(std::complex<float>);
    if(fsk_)return mark+fsk_->workspace_bytes();
    if(acoustic_)return mark+acoustic_->workspace_bytes();
    return mark+sizeof(Impl)+impl_->pulse.workspace_bytes()+
        static_cast<std::size_t>(2*impl_->pulse_radius+4)*sizeof(std::pair<std::uint64_t,Complex>);
}

struct Receiver::Tape {
    Profile profile;
    ChannelAssumptions assumptions;
    std::stop_token stop;
    std::uint32_t input_rate;
    detail::tape_mark::Scanner scanner;
    std::optional<NativeReceiverInput> native;
    ValidatedIntervalSink sink;
    SymbolObserver observer,input_observer,preamble_observer,fsk_scatter;
    WaveformSettings waveform;
    std::unique_ptr<Receiver> active;
    std::uint64_t offset=0,seen=0,acquisition_deadline=0;
    std::optional<std::uint64_t> mark_epoch;
    ModemProgress state;

    static Profile at_capture_rate(Profile profile,std::uint32_t rate) {
        profile.sample_rate=rate;
        return profile;
    }

    Tape(Profile p,ChannelAssumptions a,std::stop_token token,std::uint32_t rate,ChannelBounds bound,
         std::optional<NativeReceiverInput> raw,ValidatedIntervalSink callback,SymbolObserver iq,
         SymbolObserver input,SymbolObserver preamble,SymbolObserver scatter,WaveformSettings w)
        :profile(p),assumptions(a),stop(token),input_rate(rate),
         scanner(at_capture_rate(profile,rate),bound.frequency_hz,bound.delay_ms,stop,w.epoch),
         native(std::move(raw)),sink(std::move(callback)),observer(std::move(iq)),input_observer(std::move(input)),
         preamble_observer(std::move(preamble)),fsk_scatter(std::move(scatter)),
         waveform(std::move(w)) {
        if(waveform.epoch) {
            // A pasted time can identify an older recording without a mark.
            // Keep the mark scanner available for a marked recording at that UTC.
            auto addressed=waveform;
            addressed.mark_tape=false;
            acquisition_deadline=std::numeric_limits<std::uint64_t>::max();
            active=std::make_unique<Receiver>(profile,sink,observer,input_observer,
                stop,assumptions,native,ReceiverInputModel::unknown,std::move(addressed),preamble_observer,fsk_scatter);
        }
    }

    std::uint64_t input_tick(std::uint64_t sample) const noexcept {
        return sample+offset;
    }

    void refresh() {
        state=active->progress();
        state.marked_tape_epoch=mark_epoch;
        if(auto& signal=state.last_present_signal;signal) {
            signal->first=input_tick(signal->first);
            signal->past_last=input_tick(signal->past_last);
        }
        if(state.waveform_timing)state.waveform_timing->input_origin+=static_cast<double>(offset);
        if(auto& gain=state.data_gain;gain) {
            gain->support.first=input_tick(gain->support.first);
            gain->support.past_last=input_tick(gain->support.past_last);
        }
    }

    void start_addressed_receiver() {
        auto addressed=waveform;
        mark_epoch=scanner.hit()->epoch;
        addressed.epoch=mark_epoch;
        addressed.mark_tape=false;
        offset=scanner.handoff_origin();
        if(fsk::parallel::uses_bank(profile)) {
            const auto ambient=scanner.ambient();
            addressed.tape_handoff=std::make_shared<TapeHandoff>(TapeHandoff{
                scanner.addressed_opening()-offset,{ambient.begin(),ambient.end()}});
        }
        const auto baud=profile.acoustic_ofdm?double(profile.sample_rate)/profile.ofdm_fft_size:profile.symbol_rate;
        acquisition_deadline=seen+static_cast<std::uint64_t>(std::ceil(
            input_rate*(2.+1.25*preamble_symbols(profile)/baud)));
        active=std::make_unique<Receiver>(profile,sink,observer,input_observer,
            stop,assumptions,native,ReceiverInputModel::unknown,std::move(addressed),preamble_observer,fsk_scatter);
        active->push(scanner.handoff());
        refresh();
        if(state.acquired)scanner.release();
        else scanner.continue_after_mark();
    }

    std::size_t consume(std::span<const float> samples) {
        std::size_t used=0;
        while(!samples.empty()&&!stop.stop_requested()) {
            if(state.acquired) {
                used+=active->consume(samples);
                refresh();
                break;
            }
            const auto limit=active?std::min<std::uint64_t>(samples.size(),acquisition_deadline-seen):samples.size();
            auto count=scanner.consume(samples.first(limit));
            if(active) {
                const auto observed=active->consume(samples.first(count));
                refresh();
                if(state.acquired)count=observed;
            }
            seen+=count;used+=count;samples=samples.subspan(count);
            if(state.acquired) {
                scanner.release();
                if(state.physical_complete||!state.failure.empty())break;
                continue;
            }
            // An orphan public mark must not obscure a later recording while
            // the addressed receiver waits for the original keyed opening.
            if(scanner.hit())start_addressed_receiver();
            else if(active&&(seen>=acquisition_deadline||!state.failure.empty())) {
                active.reset();state={};mark_epoch.reset();
            } else if(!count)break;
        }
        return used;
    }

};

struct Receiver::Carrier {
    Profile profile;
    ChannelAssumptions residual;
    std::uint32_t rate;
    std::stop_token stop;
    bool satellite_if;
    detail::ssb_carrier::Acquisition acquisition;
    WaveformSettings waveform;
    std::optional<NativeReceiverInput> native;
    ValidatedIntervalSink sink;
    SymbolObserver observer,input_observer,preamble_observer,fsk_scatter;
    std::unique_ptr<Receiver> active;
    std::optional<detail::ssb_carrier::Translation> translator;
    std::uint64_t captured=0,offset=0,opening=0,deadline=0;
    double carrier_hz=0.,nomination_score=0.;
    ModemProgress state;

    static ChannelAssumptions centered(ChannelAssumptions value) noexcept {
        value.ssb_capture_offset_hz=0.;
        return value;
    }

    Carrier(const Profile& p,ChannelAssumptions a,std::uint32_t input_rate,std::stop_token token,
            WaveformSettings w,std::optional<NativeReceiverInput> input,ValidatedIntervalSink callback,
            SymbolObserver iq,SymbolObserver raw,SymbolObserver preamble,SymbolObserver scatter,double if_radius)
        :profile(p),residual(centered(a)),rate(input_rate),stop(token),satellite_if(if_radius>0.),
         acquisition(p,rate,a,w,token,if_radius),
         waveform(std::move(w)),native(std::move(input)),sink(std::move(callback)),
         observer(std::move(iq)),input_observer(std::move(raw)),preamble_observer(std::move(preamble)),
         fsk_scatter(std::move(scatter)) {
        active=ordinary(waveform);
        // Retain the normal centered receiver even if the broader opening
        // search cannot nominate this particular signal.
        if(satellite_if)translator.emplace(rate,0.,true);
    }

    std::unique_ptr<Receiver> ordinary(WaveformSettings address) const {
        return std::make_unique<Receiver>(profile,sink,observer,input_observer,stop,residual,
            native,ReceiverInputModel::unknown,std::move(address),preamble_observer,fsk_scatter);
    }

    void refresh() {
        state=active->progress();
        state.carrier_error_hz+=carrier_hz;
        if(state.opening.carrier_error_hz)*state.opening.carrier_error_hz+=carrier_hz;
        else if(translator&&captured<deadline&&!state.acquired&&state.failure.empty()) {
            if(state.opening.stage==OpeningStage::searching)state.opening.stage=OpeningStage::timing_candidate;
            state.opening.carrier_error_hz=carrier_hz;
        }
        if(auto& signal=state.last_present_signal;signal) {
            signal->first+=offset;
            signal->past_last+=offset;
        }
        if(state.waveform_timing)state.waveform_timing->input_origin+=static_cast<double>(offset);
        if(auto& gain=state.data_gain;gain) {
            // Translation preserves output coordinates but draws from both
            // sides of each tick. A startup window can include synthetic pad.
            const auto radius=translator?translator->radius():0;
            if(gain->support.first<radius)gain.reset();
            else {
                gain->support.first=gain->support.first-radius+offset;
                gain->support.past_last+=radius+offset;
            }
        }
    }

    void choose() {
        const auto& result=*acquisition.proposal();
        opening=acquisition.opening_tick();
        offset=std::max(acquisition.history_tick(),opening-std::min<std::uint64_t>(opening,rate*2/5));
        carrier_hz=result.offset_hz;
        nomination_score=result.score;
        auto addressed=waveform;
        addressed.epoch=result.epoch;
        translator.emplace(rate,carrier_hz,satellite_if);
        const auto translate=[&](detail::ssb_carrier::Translation& mixer,std::span<const float> remaining) {
            std::vector<float> out;
            out.reserve(remaining.size());
            while(!remaining.empty()&&!stop.stop_requested()) {
                const auto count=std::min(remaining.size(),detail::ssb_carrier::Translation::maximum_block);
                const auto block=mixer.push(remaining.first(count));
                out.insert(out.end(),block.begin(),block.end());
                remaining=remaining.subspan(count);
            }
            return out;
        };
        const auto corrected=translate(*translator,acquisition.history().subspan(offset-acquisition.history_tick()));
        if(fsk::parallel::uses_bank(profile)) {
            const auto local=opening-offset;
            std::vector<float> ambient;
            if(addressed.tape_handoff) {
                // The actual ambient preceded the tape mark. Its spectrum is
                // independent of the received mark and the keyed transmission.
                const auto recorded=std::span(addressed.tape_handoff->ambient_pcm);
                detail::ssb_carrier::Translation reference(rate,carrier_hz);
                ambient=translate(reference,recorded.last(std::min<std::size_t>(recorded.size(),rate/5)));
            } else {
                const auto quiet_end=std::min<std::uint64_t>(corrected.size(),local-std::min<std::uint64_t>(local,rate/25));
                const auto quiet_size=std::min<std::uint64_t>(quiet_end,rate/5);
                const auto quiet=std::span(corrected).subspan(quiet_end-quiet_size,quiet_size);
                ambient.assign(quiet.begin(),quiet.end());
            }
            addressed.tape_handoff=std::make_shared<TapeHandoff>(TapeHandoff{local,std::move(ambient)});
        }
        const auto baud=profile.acoustic_ofdm?double(profile.sample_rate)/profile.ofdm_fft_size:profile.symbol_rate;
        deadline=captured+static_cast<std::uint64_t>(std::ceil(rate*(2.+1.25*preamble_symbols(profile)/baud)));
        active=ordinary(std::move(addressed));
        active->push(corrected);
        refresh();
    }

    std::size_t forward(std::span<const float> samples) {
        if(!translator)return active->consume(samples);
        std::size_t used=0;
        while(!samples.empty()&&!stop.stop_requested()) {
            const auto count=std::min(samples.size(),detail::ssb_carrier::Translation::maximum_block);
            const auto in=samples.first(count);
            if(!std::ranges::all_of(in,[](float v){return std::isfinite(v);}))
                throw Error("Fast SSB carrier tracking received nonfinite audio");
            const auto corrected=translator->push(in);
            used+=count;samples=samples.subspan(count);
            if(active->consume(corrected)!=corrected.size()||active->progress().physical_complete||
               !active->progress().failure.empty())break;
        }
        return used;
    }

    std::size_t consume(std::span<const float> samples) {
        std::size_t used=0;
        const auto batch_end=captured+samples.size();
        while(!samples.empty()&&!stop.stop_requested()) {
            if(state.physical_complete||(!state.failure.empty()&&state.acquired))break;
            if(state.acquired) {
                used+=forward(samples);
                refresh();
                break;
            }
            auto count=acquisition.consume(samples,batch_end);
            const auto forwarded=forward(samples.first(count));
            refresh();
            if(state.acquired)count=forwarded;
            captured+=count;used+=count;samples=samples.subspan(count);
            if(state.acquired) {
                acquisition.release();
                continue;
            }
            if(acquisition.proposal()) {
                const auto& proposed=*acquisition.proposal();
                // A disjoint opening window can supply stronger evidence while
                // the earlier nomination still awaits full keyed verification.
                const bool newer=acquisition.opening_tick()>opening+rate/5&&proposed.score>nomination_score;
                if(!nomination_score||!state.failure.empty()||captured>=deadline||newer)choose();
                if(state.acquired)acquisition.release();
                else acquisition.advance();
            } else if(!count)break;
        }
        return used;
    }
};

fsk::Receiver* detail::ReceiverDiagnostics::fsk(Receiver& receiver) noexcept {
    if(receiver.tape_&&receiver.tape_->active)return fsk(*receiver.tape_->active);
    if(receiver.carrier_)return fsk(*receiver.carrier_->active);
    return receiver.fsk_.get();
}

const fsk::Receiver* detail::ReceiverDiagnostics::fsk(const Receiver& receiver) noexcept {
    if(receiver.tape_&&receiver.tape_->active)return fsk(std::as_const(*receiver.tape_->active));
    if(receiver.carrier_)return fsk(std::as_const(*receiver.carrier_->active));
    return receiver.fsk_.get();
}

Receiver::Receiver(Profile p,IntervalSink sink,SymbolObserver observer,SymbolObserver input_observer,
                   std::optional<NativeReceiverInput> native_input,ReceiverInputModel model,WaveformSettings waveform,
                   SymbolObserver preamble_observer,SymbolObserver fsk_scatter)
    : Receiver(p,validated_sink(std::move(sink)),std::move(observer),std::move(input_observer),{},{},native_input,model,
        std::move(waveform),std::move(preamble_observer),std::move(fsk_scatter)) {}
void Receiver::initialize_standard(Profile p,IntervalSink sink,SymbolObserver observer,SymbolObserver input_observer,
                                  SymbolObserver preamble_observer,
                                  const ReceiverAssumptionBounds&,WaveformSettings waveform,bool track_channel) {
    standard_ssb_=ssb_capacity_framing(p);
    if(p.acoustic_ofdm)acoustic_=std::make_unique<acoustic_ofdm::Receiver>(p,std::move(sink),std::move(observer),
        std::move(input_observer),acoustic_ofdm::DiagnosticObserver{},std::move(waveform),track_channel,stop_,
        std::move(preamble_observer));
    else impl_=std::make_unique<Impl>(p,std::move(sink),std::move(observer),std::move(input_observer),
        std::move(preamble_observer),stop_,std::move(waveform));
}
Receiver::Receiver(Profile p,ValidatedIntervalSink sink,SymbolObserver observer,SymbolObserver input_observer,
                   std::stop_token stop,std::optional<ChannelAssumptions> assumptions,
                   std::optional<NativeReceiverInput> native_input,ReceiverInputModel model,WaveformSettings waveform,
                   SymbolObserver preamble_observer,SymbolObserver fsk_scatter,bool preamble_gain_feedback,
                   double satellite_if_radius_hz)
    : stop_(stop) {
    validate(p);
    input_sample_rate_=p.sample_rate;
    input_model_=ReceiverInputModel::unknown;
    if(native_input&&p.modulation!=ModulationFamily::fsk)
        throw Error("Fast native input format is supported only by the raw-PCM FSK receiver");
    if(model!=ReceiverInputModel::unknown)
        throw Error("Fast uses one synchronous receiver; ideal timing reference opt-ins are unsupported");
    if(!sink)throw std::invalid_argument("fast receiver requires an interval sink");
    if(satellite_if_radius_hz!=0.) {
        if(!(satellite_if_radius_hz>0.&&satellite_if_radius_hz<=6000.)||p.sample_rate!=48000||
           p.channel!=Channel::ssb||waveform.mark_tape||waveform.tape_handoff||
           occupied_lower_hz(p)<100.||occupied_upper_hz(p)>3650.)
            throw Error("Fast WideIF requires a 48 kHz SSB profile without a tape mark");
        if(!assumptions)assumptions.emplace();
    }
    if(waveform.mark_tape) {
        const auto declared=assumptions.value_or(ChannelAssumptions{});
        const auto bounds=receiver_assumption_bounds(p,declared);
        if(native_input)input_sample_rate_=fsk::validate_input_format(p,declared,native_input,stop,model);
        tape_=std::make_unique<Tape>(p,declared,stop,input_sample_rate_,bounds.requested,std::move(native_input),
            std::move(sink),std::move(observer),std::move(input_observer),std::move(preamble_observer),
            std::move(fsk_scatter),std::move(waveform));
        return;
    }
    if(assumptions&&(satellite_if_radius_hz>0.||assumptions->ssb_capture_offset_hz>0.)) {
        (void)receiver_assumption_bounds(p,*assumptions);
        if(native_input)input_sample_rate_=fsk::validate_input_format(p,Carrier::centered(*assumptions),native_input,stop,model);
        if(satellite_if_radius_hz>0.&&input_sample_rate_!=48000)
            throw Error("Fast WideIF requires native 48 kHz input");
        carrier_=std::make_unique<Carrier>(p,*assumptions,input_sample_rate_,stop,std::move(waveform),
            std::move(native_input),std::move(sink),std::move(observer),std::move(input_observer),
            std::move(preamble_observer),std::move(fsk_scatter),satellite_if_radius_hz);
        return;
    }
    // All public callbacks share complete-path admission, including callers
    // without an explicit declaration. Keep their previous search defaults.
    if(p.modulation==ModulationFamily::fsk) {
        auto submit=IntervalSink([callback=std::move(sink)](std::span<const float> soft) {(void)callback(soft,false);});
        fsk_=std::make_unique<fsk::Receiver>(p,std::move(submit),assumptions.value_or(ChannelAssumptions{}),
            std::move(observer),std::move(input_observer),stop,native_input,model,std::move(waveform),
            std::move(preamble_observer),std::move(fsk_scatter));
        input_sample_rate_=fsk_->input_sample_rate();
        return;
    }
    const auto admission=receiver_assumption_bounds(p,assumptions.value_or(ChannelAssumptions{}));
    auto standard=IntervalSink([submit=std::move(sink)](std::span<const float> soft) {
        (void)submit(soft,false);
    });
    initialize_standard(p,std::move(standard),std::move(observer),std::move(input_observer),
        std::move(preamble_observer),admission,
        std::move(waveform),assumptions&&assumptions->doppler_hz>0.);
    if(impl_&&preamble_gain_feedback&&detail::uses_dense_cable_qam(p))
        impl_->gain_training=std::make_unique<Impl::GainTraining>(static_cast<std::size_t>(4*p.symbol_rate));
    if(impl_&&impl_->uses_cable_fill_phase()) {
        constexpr double nominal_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
        const auto declared=assumptions?
            assumptions->baseband_phase_rad_sqrt_s*assumptions->margin:nominal_phase_rad_sqrt_s;
        impl_->cable_phase_prior=std::min(1e-7,declared*declared/p.symbol_rate);
    }
}
Receiver::~Receiver()=default;
std::uint32_t Receiver::input_sample_rate() const noexcept {return input_sample_rate_;}
ReceiverInputModel Receiver::input_model() const noexcept {return input_model_;}
Receiver::Receiver(Receiver&&) noexcept=default;
Receiver& Receiver::operator=(Receiver&&) noexcept=default;
void Receiver::push(std::span<const float> samples){(void)consume(samples);}
std::size_t Receiver::consume(std::span<const float> samples) {
    if(stop_.stop_requested())return 0;
    if(tape_)return tape_->consume(samples);
    if(carrier_)return carrier_->consume(samples);
    if(fsk_)return fsk_->consume(samples);
    if(impl_)return impl_->consume(samples);
    return acoustic_->consume(samples);
}
void Receiver::finish() {
    if(tape_&&tape_->active)tape_->active->finish();
    if(carrier_)carrier_->active->finish();
    if(fsk_)fsk_->finish();
    if(acoustic_)acoustic_->finish();
    if(impl_)impl_->eof=true;
}
const ModemProgress& Receiver::progress() const {
    if(tape_)return tape_->state;
    if(carrier_)return carrier_->state;
    if(fsk_)return fsk_->progress();
    return acoustic_?acoustic_->progress():impl_->state;
}
std::size_t Receiver::workspace_bytes() const {
    if(tape_)return sizeof(Tape)+tape_->scanner.workspace_bytes()+
        (tape_->active?tape_->active->workspace_bytes():0);
    if(carrier_)return sizeof(Carrier)+carrier_->acquisition.workspace_bytes()+carrier_->active->workspace_bytes()+
        (carrier_->translator?carrier_->translator->workspace_bytes():0);
    if(fsk_)return fsk_->workspace_bytes();
    if(acoustic_)return acoustic_->workspace_bytes();
    const auto direct=impl_?sizeof(Impl)+(impl_->raw.capacity()+impl_->filtered.capacity())*sizeof(Complex)+
        impl_->taps.capacity()*sizeof(double)+impl_->decimators.capacity()*sizeof(HalfBandDecimator)+
        impl_->candidates.capacity()*sizeof(Impl::OpeningCandidate)+
        (impl_->gain_training?sizeof(Impl::GainTraining)+
            impl_->gain_training->candidates.capacity()*sizeof(Impl::GainTraining::Reference):0)+
        impl_->wire_fit_workspace():0;
    return direct;
}
std::string_view Receiver::backend_name() const noexcept {
    if(tape_)return tape_->active?tape_->active->backend_name():"tape-mark";
    if(carrier_)return carrier_->active->backend_name();
    if(fsk_)return fsk_->backend_name();
    if(acoustic_)return "acoustic-ofdm";
    if(impl_&&impl_->wire_feedback)return "wire-decision-feedback";
    return standard_ssb_?"standard-ssb":"standard-fast";
}
std::optional<std::uint64_t> Receiver::physical_completion_input_tick() const noexcept {
    if(carrier_) {
        const auto tick=carrier_->active->physical_completion_input_tick();
        return tick?std::optional{*tick+carrier_->offset}:std::nullopt;
    }
    if(tape_) {
        const auto tick=tape_->active?tape_->active->physical_completion_input_tick():std::nullopt;
        return tick?std::optional{tape_->input_tick(*tick)}:std::nullopt;
    }
    if(fsk_)return fsk_->physical_completion_input_tick();
    if(acoustic_)return acoustic_->physical_completion_input_tick();
    return impl_?impl_->completion_input_tick:std::nullopt;
}

} // namespace datapump::fast
