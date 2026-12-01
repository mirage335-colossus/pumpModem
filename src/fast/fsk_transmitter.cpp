#include "fsk_transmitter.hpp"
#include "fsk_active_word.hpp"
#include "fsk_schedule.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <type_traits>

namespace datapump::fast::fsk {
namespace {
using Complex=std::complex<double>;
constexpr double tau=2*std::numbers::pi;
}

struct Transmitter::Impl {
    Profile profile;
    Schedule schedule;
    IntervalReader source;
    SymbolObserver observer;
    std::array<std::uint8_t,physical_interval_bits> bits{};
    std::uint64_t symbol=0,samples=0,first_tick=0,past_tick=0;
    std::uint64_t terminal_first_symbol=0,terminal_past_symbol=0;
    std::size_t interval_ordinal=0,within_interval=0;
    bool have_interval=false,done=false,preamble=true,prepared=false;
    Schedule::Position position{Schedule::Kind::settling,0,0,false,false};
    double start_phase=0,omega=0;
    const double center_phase_step;
    double center_phase=0.;
    Complex rotation{1,0},step{1,0};
    enum class Output {unset,pcm,analytic};
    Output output=Output::unset;

    Impl(Profile p,IntervalReader reader,SymbolObserver callback):
        profile(p),schedule(profile),source(std::move(reader)),observer(std::move(callback)),
        center_phase_step(tau*std::remainder(p.carrier_hz*symbol_period,1.)) {
        if(!source)throw Error("Missing Fast FSK source");
    }

    double nominal_boundary_phase() const noexcept {
        const auto alternating=active::alternates_phase(schedule.tones())?static_cast<double>(symbol%2)*std::numbers::pi:0.;
        return center_phase+alternating;
    }

    bool load_interval() {
        if(!source(bits)) {
            if(!samples) {done=true;return false;}
            constexpr auto closing=active::public_word.size();
            constexpr auto terminal=active_terminal_tone_symbols;
            if(symbol>std::numeric_limits<std::uint64_t>::max()-closing-terminal)
                throw Error("Fast FSK terminal symbol count overflow");
            terminal_first_symbol=symbol+closing;
            const auto end_symbol=terminal_first_symbol+terminal;
            (void)symbol_tick(profile.sample_rate,end_symbol);
            terminal_past_symbol=end_symbol;
            return true;
        }
        if(std::any_of(bits.begin(),bits.end(),[](auto bit){return bit>1;}))
            throw Error("Non-bit Fast FSK source");
        have_interval=true;
        return true;
    }
    bool prepare() {
        if(done)return false;
        if(!have_interval&&!terminal_past_symbol&&!load_interval())return false;
        if(symbol==std::numeric_limits<std::uint64_t>::max())
            throw Error("Fast FSK symbol ordinal overflow");
        first_tick=symbol_tick(profile.sample_rate,symbol);
        past_tick=symbol_tick(profile.sample_rate,symbol+1);
        if(terminal_past_symbol) {
            if(symbol<terminal_first_symbol) {
                const auto index=static_cast<std::size_t>(symbol-(terminal_first_symbol-active::public_word.size()));
                position={Schedule::Kind::sync,index,
                    active::public_word_for(schedule.tones())[index],false,false};
            } else {
                const auto index=static_cast<std::size_t>(symbol-terminal_first_symbol);
                const auto run=static_cast<unsigned>(index/active_terminal_tone_slots);
                position={Schedule::Kind::sync,index,active_terminal_tone(run,schedule.tones()),
                    false,symbol+1==terminal_past_symbol};
            }
        } else if(preamble&&symbol<schedule.initial_settling_symbols())
            position=schedule.settling_position(static_cast<std::size_t>(symbol));
        else if(preamble&&symbol<schedule.initial_settling_symbols()+schedule.preamble_symbols())
            position=schedule.preamble_position(static_cast<std::size_t>(symbol-schedule.initial_settling_symbols()));
        else if(preamble&&symbol<schedule.startup_symbols())
            position=schedule.training_position(static_cast<std::size_t>(
                symbol-schedule.initial_settling_symbols()-schedule.preamble_symbols()));
        else {
            preamble=false;
            position=schedule.position(interval_ordinal,within_interval);
        }
        unsigned tone=position.tone;
        if(position.kind==Schedule::Kind::data) {
            const auto offset=position.index*schedule.bits_per_symbol;
            unsigned label=0;
            for(unsigned bit=0;bit<schedule.bits_per_symbol;++bit) {
                const auto index=offset+bit;
                label=(label<<1)|(index<bits.size()?bits[index]:0U);
            }
            tone=label_to_tone(label);
            if(observer)try {
                // Display-only normalized frequency coordinate; received
                // phase is not a payload observable for noncoherent FSK.
                observer({static_cast<float>(2.*tone/(schedule.tones()-1)-1.),0});
            } catch(...) {}
        }
        const auto frequency=schedule.tone_frequency(tone);
        omega=tau*frequency/profile.sample_rate;
        // At ideal boundaries all tones share the same phase increment.
        // The ADC sample ceiling charges a common time offset inside each
        // new symbol, never a label-dependent phase.
        start_phase=nominal_boundary_phase()+
            omega*symbol_rounding_samples(profile.sample_rate,symbol);
        rotation=std::polar(1.,start_phase);
        step=std::polar(1.,omega);
        prepared=true;
        return true;
    }
    void advance_symbol() {
        center_phase=std::remainder(center_phase+center_phase_step,tau);
        ++symbol;
        if(terminal_past_symbol&&symbol==terminal_past_symbol)done=true;
        if(!preamble&&!terminal_past_symbol) {
            if(++within_interval==schedule.interval_symbols()) {
                within_interval=0;
                if(interval_ordinal==std::numeric_limits<std::size_t>::max())
                    throw Error("Fast FSK interval ordinal overflow");
                ++interval_ordinal;
                have_interval=false;
            }
        }
        prepared=false;
    }
    Complex next() {
        const auto offset=samples-first_tick;
        // Reanchor on fixed symbol-local positions, independently of read()
        // chunk boundaries.
        if((offset&255U)==0)rotation=std::polar(1.,start_phase+omega*static_cast<double>(offset));
        const auto envelope=amplitude_envelope(position,offset,past_tick-first_tick,profile.sample_rate);
        const auto value=rotation*(profile.amplitude*envelope);
        rotation*=step;
        ++samples;
        if(samples==past_tick)advance_symbol();
        return value;
    }
    template<class Sample>
    std::size_t read(std::span<Sample> out,Output selected) {
        if(output!=Output::unset&&output!=selected)
            throw Error("Choose one Fast FSK transmitter output representation");
        output=selected;
        std::size_t count=0;
        while(count<out.size()) {
            if(!prepared&&!prepare())break;
            const auto value=next();
            if constexpr(std::is_same_v<Sample,float>)out[count]=static_cast<float>(value.real());
            else out[count]=static_cast<std::complex<float>>(value);
            ++count;
        }
        return count;
    }
};

Transmitter::Transmitter(Profile p,IntervalReader source,SymbolObserver observer):
    impl_(std::make_unique<Impl>(p,std::move(source),std::move(observer))) {}
Transmitter::~Transmitter()=default;
Transmitter::Transmitter(Transmitter&&) noexcept=default;
Transmitter& Transmitter::operator=(Transmitter&&) noexcept=default;
std::size_t Transmitter::read(std::span<float> output) {return impl_->read(output,Impl::Output::pcm);}
std::size_t Transmitter::read_analytic(std::span<std::complex<float>> output) {
    return impl_->read(output,Impl::Output::analytic);
}
bool Transmitter::finished() const {return impl_->done;}
std::uint64_t Transmitter::samples_generated() const {return impl_->samples;}
std::size_t Transmitter::workspace_bytes() const {
    return sizeof(*this)+sizeof(Impl);
}

} // namespace datapump::fast::fsk
