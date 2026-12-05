#include "fsk_parallel.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <type_traits>
#include <utility>

namespace datapump::fast::fsk::parallel {
namespace {

using Complex=std::complex<double>;
using Tone=std::array<std::complex<float>,observation_samples>;
using Cell=std::array<Complex,observation_samples>;
constexpr double tau=2.*std::numbers::pi;
constexpr double edge_samples=audio_rate*edge_ramp_seconds;
constexpr unsigned phase_bits=22;
constexpr auto phase_count=1U<<phase_bits;

double edge_gain(std::uint64_t distance) noexcept {
    if(distance>=edge_samples)return 1.;
    return .5-.5*std::cos(std::numbers::pi*static_cast<double>(distance)/edge_samples);
}

}

struct Transmitter::Impl {
    const Schedule schedule;
    const detail::WaveformContext opening;
    const detail::WireNonce nonce;
    const detail::WaveformContext protected_waveform;
    const std::array<std::uint8_t,detail::waveform_nonce_bits> nonce_bits;
    IntervalReader source;
    SymbolObserver observer;
    std::array<std::array<Tone,2>,group_count> tones;
    std::array<std::uint8_t,physical_interval_bits> bits{};
    Cell cell_wave{};
    double scale=0.;
    std::uint64_t cell=0,samples=0;
    unsigned offset=cell_samples;
    std::optional<std::uint64_t> terminal_start;
    bool done=false;
    enum class Output { unset,pcm,analytic };
    Output output=Output::unset;

    Impl(Profile profile,IntervalReader reader,SymbolObserver callback,detail::WaveformContext context):
        schedule(profile),opening(std::move(context)),nonce(opening.transmit_nonce()),protected_waveform(opening.with_nonce(nonce)),
        nonce_bits(detail::encode_waveform_nonce(nonce)),source(std::move(reader)),observer(std::move(callback)) {
        if(!source)throw Error("Missing Fast parallel FSK source");
        if(!uses_bank(profile)||!valid_observations(profile)||profile.sample_rate!=audio_rate||
           profile.carrier_hz!=(schedule.single?single_carrier_hz:carrier_hz)||
           !std::isfinite(profile.amplitude)||profile.amplitude<=0.||profile.amplitude>1.)
            throw Error("Invalid Fast parallel FSK transmit geometry");
        for(unsigned group=0;group<schedule.groups();++group) {
            const auto phase=tau*opening.label(detail::WaveformDomain::fill,0,group,phase_bits)/phase_count;
            for(unsigned label=0;label<2;++label) {
                const auto bin=schedule.tone(group,label);
                auto& tone=tones[group][label];
                for(unsigned i=0;i<tone.size();++i)
                    tone[i]=static_cast<std::complex<float>>(
                        std::polar(1.,phase+tau*static_cast<double>(bin)*i/observation_samples));
            }
        }
        // For each output sample the lane-wise extremes give the exact
        // peak over all legal simultaneous tone choices. Keep a fixed gain
        // throughout the burst, including across DATA and terminal joins.
        double peak=0.;
        for(unsigned i=0;i<observation_samples;++i) {
            double low=0.,high=0.;
            for(const auto& group:std::span(tones).first(schedule.groups())) {
                const auto a=group[0][i].real(),b=group[1][i].real();
                low+=std::min(a,b);
                high+=std::max(a,b);
            }
            peak=std::max({peak,-low,high});
        }
        constexpr double full_scale=1.-std::numeric_limits<float>::epsilon();
        scale=std::min(profile.amplitude/std::sqrt(static_cast<double>(schedule.groups())),full_scale/peak);
    }

    bool prepare() {
        if(done)return false;
        if(cell>=(std::numeric_limits<std::uint64_t>::max()-leading_samples)/cell_samples)
            throw Error("Fast parallel FSK sample count overflow");
        const auto data_position=cell>=schedule.first_data()?(cell-schedule.first_data())%schedule.interval_size():0;
        const bool new_interval=cell>schedule.first_data()&&data_position==0;
        if(!terminal_start&&(cell==0||new_interval)) {
            if(!source(bits)) {
                if(cell==0) {
                    done=true;
                    return false;
                }
                terminal_start=cell;
            } else if(!std::ranges::all_of(bits,[](auto bit) {return bit<2;})) {
                throw Error("Non-bit Fast parallel FSK source");
            }
        }
        using Domain=detail::WaveformDomain;
        auto domain=Domain::timing;
        if(terminal_start)domain=Domain::terminal;
        else if(cell<training_cells)domain=Domain::opening;
        else if(cell<schedule.first_data())domain=Domain::nonce;
        else if(data_position%schedule.cadence_size()>=schedule.marker_size())domain=Domain::data;
        const auto& waveform=cell<schedule.first_data()?opening:protected_waveform;
        cell_wave.fill({});
        for(unsigned group=0;group<schedule.groups();++group) {
            auto label=waveform.label(domain,cell,group,1);
            if(domain==Domain::nonce) {
                // Each observation is masked at its own absolute cell and
                // group, including the rotated Reed–Solomon observations.
                const auto index=schedule.nonce_bit(cell-training_cells,group);
                if(index<nonce_bits.size())label^=nonce_bits[index];
            } else if(domain==Domain::data) {
                const auto slot=data_position/schedule.cadence_size()*schedule.data_size()+
                    data_position%schedule.cadence_size()-schedule.marker_size();
                label^=bits[schedule.data_bit(slot,group)];
                if(observer)try {observer({label?1.F:-1.F,0.F});} catch(...) {}
            }
            const auto& tone=tones[group][label];
            for(unsigned i=0;i<tone.size();++i)cell_wave[i]+=static_cast<Complex>(tone[i]);
        }
        offset=0;
        return true;
    }

    Complex next() noexcept {
        // Every allowed tone has an integer number of periods in both
        // half-cells. Its boundary phase is independent of the chosen tone.
        double gain=scale;
        if(cell==0)gain*=edge_gain(offset);
        const bool last=terminal_start&&cell-*terminal_start==schedule.marker_size()-1;
        if(last)gain*=edge_gain(cell_samples-1-offset);
        const auto value=cell_wave[offset%observation_samples]*gain;
        ++samples;
        if(++offset==cell_samples) {
            ++cell;
            done=last;
        }
        return value;
    }

    template<class Sample>
    std::size_t read(std::span<Sample> out,Output selected) {
        if(out.empty())return 0;
        if(output!=Output::unset&&output!=selected)
            throw Error("Choose one Fast parallel FSK transmitter output representation");
        output=selected;
        std::size_t count=0;
        while(count<out.size()) {
            if(offset==cell_samples&&!prepare())break;
            if(samples<leading_samples) {
                const auto lead=std::min(out.size()-count,static_cast<std::size_t>(leading_samples-samples));
                std::ranges::fill(out.subspan(count,lead),Sample{});
                count+=lead;
                samples+=lead;
                continue;
            }
            const auto value=next();
            if constexpr(std::is_same_v<Sample,float>)out[count]=static_cast<float>(value.real());
            else out[count]=static_cast<std::complex<float>>(value);
            ++count;
        }
        return count;
    }
};

Transmitter::Transmitter(Profile profile,IntervalReader source,SymbolObserver observer,detail::WaveformContext context):
    impl_(std::make_unique<Impl>(profile,std::move(source),std::move(observer),std::move(context))) {}
Transmitter::~Transmitter()=default;
std::size_t Transmitter::read(std::span<float> out) {return impl_->read(out,Impl::Output::pcm);}
std::size_t Transmitter::read_analytic(std::span<std::complex<float>> out) {
    return impl_->read(out,Impl::Output::analytic);
}
bool Transmitter::finished() const noexcept {return impl_->done;}
std::uint64_t Transmitter::samples_generated() const noexcept {return impl_->samples;}
std::size_t Transmitter::workspace_bytes() const noexcept {return sizeof(*this)+sizeof(Impl);}

} // namespace datapump::fast::fsk::parallel
