#include "fsk_active_servo.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>

namespace datapump::fast::fsk::active {
namespace {

constexpr auto slot=data_samples_per_symbol;
constexpr auto word_ticks=public_slots*slot;
constexpr auto required_ticks=group_ticks+word_ticks;
constexpr double infinity=std::numeric_limits<double>::infinity();
constexpr std::size_t projected_slot=8;
constexpr auto projection_aperture=slot/projected_slot;
static_assert(slot%projected_slot==0);

bool valid(ServoAllowance allowance) {
    const std::array values{allowance.pilot_slot_l2,allowance.data_slot_l2,allowance.interpolation_l2};
    return std::ranges::all_of(values,[](auto value){return value>=0.&&std::isfinite(value);});
}

double upward(long double value) {
    const auto narrowed=static_cast<double>(value);
    return narrowed>0.?std::nextafter(narrowed,infinity):narrowed;
}

double least_branch_norm(const FittedWord& first,const FittedWord& second,double fraction) {
    using Wide=std::complex<long double>;
    long double minimum=infinity;
    const auto a=std::span(first.templates),b=std::span(second.templates);
    for(std::size_t i=0;i<a.size();i+=slot) {
        long double square=0.L,endpoint_energy=0.L;
        for(std::size_t k=0;k<slot;++k) {
            const auto x=static_cast<Wide>(a[i+k]),y=static_cast<Wide>(b[i+k]);
            square+=std::norm((1.L-fraction)*x+static_cast<long double>(fraction)*y);
            endpoint_energy+=std::norm(x)+std::norm(y);
        }
        const auto roundoff=16*std::numeric_limits<double>::epsilon()*(slot+1)*std::sqrt(endpoint_energy);
        minimum=std::min(minimum,std::max(0.L,std::sqrt(square)-roundoff));
    }
    return std::nextafter(static_cast<double>(minimum),0.);
}

std::array<Sample,word_ticks> signed_word(std::span<const Sample> input,unsigned tone_count) {
    std::array<Sample,word_ticks> normalized;
    const auto invert=alternates_phase(tone_count);
    for(std::size_t i=0;i<input.size();++i)
        normalized[i]=(invert&&(i/slot)%2)?-input[i]:input[i];
    return normalized;
}

struct CheckedWord {
    FittedWord fit;
    double maximum_error{};
    double observed_scale{};
    bool consistent{};
};

bool distinct_slots(std::span<const Sample> normalized,const WordGeometry& geometry,
    std::size_t samples_per_slot,double error) {
    const auto training=normalized.subspan(geometry.memory*samples_per_slot,geometry.training_slots*samples_per_slot);
    // The squared distance to the repeated-slot subspace equals the sum
    // of squared pairwise differences divided by the number of slots.
    // Use differences directly so a large common waveform cannot cause
    // cancellation in the squared norm. The first nonconforming slot is
    // insufficient; test the entire centered training observation.
    using Wide=std::complex<long double>;
    long double sum=0.,energy=0.;
    for(std::size_t i=0;i<geometry.training_slots;++i) {
        const auto first=training.subspan(i*samples_per_slot,samples_per_slot);
        for(const auto value:first)energy+=std::norm(static_cast<Wide>(value));
        for(std::size_t j=0;j<i;++j) {
            const auto second=training.subspan(j*samples_per_slot,samples_per_slot);
            for(std::size_t k=0;k<samples_per_slot;++k)
                sum+=std::norm(static_cast<Wide>(first[k])-static_cast<Wide>(second[k]));
        }
    }
    const auto residual=std::sqrt(sum/geometry.training_slots);
    const auto roundoff=16*std::numeric_limits<long double>::epsilon()*
        (training.size()*geometry.training_slots+1)*std::sqrt(energy);
    return std::nextafter(residual-roundoff,0.L)>
        std::nextafter(required_multiple*error*std::sqrt(static_cast<long double>(geometry.training_slots)),
            std::numeric_limits<long double>::infinity());
}

bool measured_word(const WordGeometry& geometry,std::span<const Sample> normalized,const FittedWord& fit,
    double observation_roundoff=0.) {
    // Use the same observation coordinates for the arbitrary repeated-slot
    // null and the causal pilot fit. This residual comparison cannot certify
    // an external disturbance bound or tighten timing by itself.
    const auto root_count=std::sqrt(static_cast<long double>(geometry.training_slots));
    long double measured=fit.train_residual_l2/root_count;
    for(std::size_t h=0;h<geometry.holdout_slots;++h) {
        const auto context=geometry.context[public_slots-geometry.holdout_slots+h];
        measured=std::max(measured,static_cast<long double>(fit.holdout_residual_l2[h])/
            (1.L+root_count*geometry.amplification[context]));
    }
    return distinct_slots(normalized,geometry,fit.samples_per_symbol,upward(measured+2*observation_roundoff));
}

bool measured_binary_word(const WordGeometry& geometry,std::span<const Sample> word) {
    // Orthonormal disjoint 4 ms sums contract L2 disturbance and commute
    // with the common linear causal-response fit across slots. They retain
    // at least sinc(31.25 Hz * 4 ms) > .974 of either steady binary tone.
    // Keep the apertures separate to retain within-slot transitions.
    std::array<Sample,public_slots*projected_slot> projected{};
    const auto scale=1.L/std::sqrt(static_cast<long double>(projection_aperture));
    double largest_component=0.;
    for(auto i=geometry.memory*projected_slot;i<projected.size();++i) {
        std::complex<long double> sum;
        for(const auto value:word.subspan(i*projection_aperture,projection_aperture)) {
            sum+=static_cast<std::complex<long double>>(value);
            largest_component=std::max({largest_component,std::abs(value.real()),std::abs(value.imag())});
        }
        projected[i]=static_cast<Sample>(scale*sum);
    }
    // Charge each slot's projection arithmetic in the same L2 coordinates.
    const auto roundoff=256.*(std::numeric_limits<double>::epsilon()*largest_component+
        std::numeric_limits<double>::min());
    return measured_word(geometry,projected,fit_word(geometry,projected,projected_slot),roundoff);
}

CheckedWord checked_word(const WordGeometry& geometry,std::span<const Sample> word,
    std::optional<double> pilot_error) {
    CheckedWord result;
    const auto normalized=signed_word(word,geometry.tone_count);
    if(pilot_error&&!distinct_slots(normalized,geometry,slot,*pilot_error))return result;
    result.fit=fit_word(geometry,normalized,slot);
    const auto root_count=std::sqrt(static_cast<long double>(geometry.training_slots));
    const auto numerical=result.fit.roundoff_l2;
    result.observed_scale=std::max(result.fit.train_residual_l2/static_cast<double>(root_count),
        *std::ranges::max_element(result.fit.holdout_residual_l2));
    if(!pilot_error) {
        result.consistent=geometry.tone_count==2?measured_binary_word(geometry,normalized):
            measured_word(geometry,normalized,result.fit);
        return result;
    }
    const auto training_error=root_count*(*pilot_error);
    result.consistent=result.fit.train_residual_l2<=upward(training_error+root_count*numerical);
    for(std::size_t h=0;h<geometry.holdout_slots;++h) {
        const auto context=geometry.context[public_slots-geometry.holdout_slots+h];
        const auto error=geometry.amplification[context]*training_error+numerical+*pilot_error;
        result.consistent&=result.fit.holdout_residual_l2[h]<=upward(error);
    }
    result.maximum_error=upward(*std::ranges::max_element(geometry.amplification)*training_error+numerical);
    return result;
}

}

std::optional<CausalGrid> causal_grid(const detail::FskTimingInterval& start,
    const detail::FskTimingInterval& following,unsigned maximum_path_ticks) {
    constexpr auto largest=std::numeric_limits<std::uint64_t>::max();
    if(following.reference_tick<start.reference_tick||
       following.reference_tick-start.reference_tick!=group_ticks||
       !std::isfinite(start.lo)||!std::isfinite(start.hi)||
       !std::isfinite(following.lo)||!std::isfinite(following.hi)||
       start.hi<start.lo||following.hi<following.lo||
       start.hi>=largest||following.hi>=largest)return {};

    // A fixed grid absorbs all endpoint alignments. The caller also
    // includes the continuous clock allowance between the public words.
    const auto early=std::floor(std::min(start.lo,following.lo-group_ticks));
    if(early<0)return {};
    const auto late=std::max(start.hi,following.hi-group_ticks);
    const auto delay=late-early+maximum_path_ticks;
    if(delay>maximum_data_memory*slot)return {};
    const auto memory=std::max(1u,static_cast<unsigned>(std::ceil(delay/slot)));
    return CausalGrid{static_cast<std::uint64_t>(early),memory};
}

PilotServo::PilotServo(unsigned tone_count):tone_count_(tone_count) {
    static_assert(maximum_word_memory==maximum_data_memory);
    if(!supported_tone_count(tone_count))throw std::invalid_argument("unsupported active FSK servo tone count");
}

std::optional<WordGeometry> PilotServo::geometry(std::span<const unsigned> word,unsigned memory) const {
    if(memory<1||memory>maximum_data_memory)return {};
    try {
        return make_geometry(word,memory,word_holdouts,tone_count_);
    } catch(const std::invalid_argument&) {
        return {};
    }
}

bool PilotServo::positive_word(AnalysisSupport observed,CausalGrid grid,double pilot_slot_l2,
        std::span<const unsigned> word) const {
    if(grid.first_tick<observed.first_tick||!(pilot_slot_l2>=0.)||!std::isfinite(pilot_slot_l2))return false;
    const auto offset=grid.first_tick-observed.first_tick;
    if(offset>observed.samples.size()||word_ticks>observed.samples.size()-offset)return false;
    const auto fitted=geometry(word,grid.memory);
    return fitted&&checked_word(*fitted,observed.samples.subspan(offset,word_ticks),pilot_slot_l2).consistent;
}

bool PilotServo::observed_word(AnalysisSupport observed,CausalGrid grid,std::span<const unsigned> word) const {
    if(grid.first_tick<observed.first_tick)return false;
    const auto offset=grid.first_tick-observed.first_tick;
    if(offset>observed.samples.size()||word_ticks>observed.samples.size()-offset)return false;
    const auto fitted=geometry(word,grid.memory);
    return fitted&&checked_word(*fitted,observed.samples.subspan(offset,word_ticks),{}).consistent;
}

ServoDecision PilotServo::score(AnalysisSupport observed,CausalGrid grid,ServoAllowance allowance,
        std::stop_token stop,std::span<const unsigned> first_word,std::span<const unsigned> following_word) const {
    if(stop.stop_requested()||!valid(allowance)||grid.first_tick<observed.first_tick)return {};
    const auto offset=grid.first_tick-observed.first_tick;
    if(offset>observed.samples.size()||required_ticks>observed.samples.size()-offset)return {};
    const auto pulse=observed.samples.subspan(offset,required_ticks);
    const auto leading=geometry(first_word,grid.memory);
    const auto following_geometry=geometry(following_word,grid.memory);
    if(!leading||!following_geometry)return {};
    std::optional<double> declared;
    if(!allowance.measured_soft_weights)declared.emplace(allowance.pilot_slot_l2);
    const auto first=checked_word(*leading,pulse.first(word_ticks),declared);
    if(stop.stop_requested())return {};
    const auto second=checked_word(*following_geometry,pulse.last(word_ticks),declared);
    ServoDecision result{first.consistent,second.consistent,{}};
    if(!first.consistent||!second.consistent||stop.stop_requested())return result;

    std::array<std::uint8_t,maximum_data_memory> preceding{},following{};
    std::array<double,maximum_data_symbols+maximum_data_memory> fractions{},error{},soft_scales{};
    const auto pilot_center=(grid.memory+public_slots-word_holdouts)*.5;
    const auto count=maximum_data_symbols+grid.memory;
    double relative_error=0.;
    for(unsigned i=0;i<grid.memory;++i) {
        preceding[i]=static_cast<std::uint8_t>(leading->tones[public_slots-grid.memory+i]);
        following[i]=static_cast<std::uint8_t>(following_geometry->tones[i]);
    }
    for(std::size_t i=0;i<count;++i) {
        const auto fraction=fractions[i]=(public_slots+i+.5-pilot_center)/(public_slots+maximum_data_symbols);
        const auto prediction_error=upward((1.L-fraction)*first.maximum_error+
            fraction*second.maximum_error+allowance.interpolation_l2);
        if(allowance.measured_soft_weights) {
            soft_scales[i]=std::max({first.observed_scale,second.observed_scale,
                first.fit.roundoff_l2,second.fit.roundoff_l2,0x1p-450});
            error[i]=soft_scales[i];
        } else if(allowance.evidence==DataEvidencePolicy::local_complex_gain) {
            // Fit uncertainty precedes the common slot gain. Use a norm
            // bound for every legal branch to express directional error.
            const auto norm=least_branch_norm(first.fit,second.fit,fraction);
            if(!(norm>prediction_error))return result;
            relative_error=std::max(relative_error,upward(static_cast<long double>(prediction_error)/norm));
            if(relative_error>=1.)return result;
            error[i]=allowance.data_slot_l2;
        } else error[i]=upward(static_cast<long double>(prediction_error)+allowance.data_slot_l2);
    }
    const DataModel model{pulse.subspan(word_ticks,count*slot),first.fit.templates,
        std::span(preceding).first(grid.memory),grid.memory,0.,std::span(error).first(count),
        std::span(following).first(grid.memory),second.fit.templates,std::span(fractions).first(count),relative_error,
        allowance.measured_soft_weights?std::span(soft_scales).first(count):std::span<const double>{},
        tone_count_};
    result.data=decode_data(std::span(&model,1),required_multiple,stop,allowance.evidence);
    if(allowance.measured_soft_weights) {
        result.data.bits.fill(0);
        result.data.relative_margin_lower.fill(0.);
    }
    return result;
}

} // namespace datapump::fast::fsk::active
