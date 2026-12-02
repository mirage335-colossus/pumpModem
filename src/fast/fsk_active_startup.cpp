#include "fsk_active_startup.hpp"

#include "fsk_active_diffuse.hpp"
#include "fsk_schedule.hpp"
#include "ssb_quiet.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

namespace datapump::fast::fsk::active {
namespace {

constexpr auto pi=std::numbers::pi_v<long double>;
constexpr unsigned calibration_blocks=16;
constexpr long double window_seconds=.032L;
constexpr unsigned max_tones=4;
constexpr std::array<double,4> quiet_probe_offsets{-500.,-250.,250.,500.};
constexpr std::size_t quiet_probe_observations=32;
constexpr auto hour_ticks=std::uint64_t{3600}*acquisition_analysis_rate;
constexpr auto selectable_origins_per_hour=hour_ticks+4;

using Real=long double;
using Row=std::vector<Real>;
using Affine=std::array<Row,4>;

Real dot(std::span<const Real> a,std::span<const Real> b) {
    Real sum=0.L;
    for(std::size_t i=0;i<a.size();++i)sum+=a[i]*b[i];
    return sum;
}

template<class T> Real observed_projection(const T& basis,std::span<const float> input) {
    Real square=0.L;
    for(const auto& row:basis) {
        Real coefficient=0.L;
        for(std::size_t i=0;i<input.size();++i)coefficient+=row[i]*input[i];
        square+=coefficient*coefficient;
    }
    return square;
}

void remove(Row& row,const Row& prior) {
    const auto gain=dot(row,prior);
    for(std::size_t i=0;i<row.size();++i)row[i]-=gain*prior[i];
}

bool normalize(Row& row) {
    const auto norm=std::sqrt(dot(row,row));
    if(!(norm>.001L))return false;
    for(auto& value:row)value/=norm;
    return true;
}

Affine basis(double frequency,unsigned rate,unsigned size) {
    Affine rows;
    for(auto& row:rows)row.resize(size);
    const auto center=(size-1)/2.L;
    for(unsigned n=0;n<size;++n) {
        const auto time=(n-center)/rate;
        const auto angle=2*pi*frequency*time;
        rows[0][n]=std::cos(angle);
        rows[1][n]=std::sin(angle);
        rows[2][n]=rows[0][n]*time*rate/center;
        rows[3][n]=rows[1][n]*time*rate/center;
    }
    return rows;
}

bool orthogonalize(Affine& rows) {
    for(unsigned col=0;col<rows.size();++col) {
        for(unsigned pass=0;pass<2;++pass)
            for(unsigned prior=0;prior<col;++prior)remove(rows[col],rows[prior]);
        if(!normalize(rows[col]))return false;
    }
    return true;
}

std::optional<std::span<const float>> slice(NativeSupport raw,Real first,unsigned count) {
    if(!(first>=raw.first_tick)||first-raw.first_tick>raw.samples.size())return {};
    const auto offset=static_cast<std::size_t>(first-raw.first_tick);
    if(count>raw.samples.size()-offset)return {};
    const auto view=raw.samples.subspan(offset,count);
    if(std::ranges::any_of(view,[](float x){return !std::isfinite(x);}))return {};
    return view;
}

Real noise_radius(Real sigma,Real numeric,int apertures,unsigned rank_per_aperture,Real exponent) {
    const Real rank=Real(rank_per_aperture)*apertures;
    return sigma*std::sqrt(rank+2.L*std::sqrt(rank*exponent)+2.L*exponent)+
        numeric*std::sqrt(Real(apertures));
}

struct RunTiming {
    Real fractional_clock,ratio,path,slot,halo;
    RunTiming(const AcquisitionConfig& config,const StartupToneLimits& limits)
        :fractional_clock(std::nextafter(Real(config.clock_bound_ppm)*1e-6L,1.L)),
         ratio(Real(config.sample_rate)/acquisition_analysis_rate),
         path(limits.maximum_path_ticks*ratio/(1.L-fractional_clock)),
         slot(fsk::symbol_period_numerator*Real(config.sample_rate)/fsk::symbol_period_denominator),
         halo(std::ceil(ratio)+2.L+
            std::ceil(limits.converter_half_support_seconds*config.sample_rate/(1.L-fractional_clock))) {}
};

constexpr auto terminal_slot=data_samples_per_symbol;
constexpr auto terminal_core=3*terminal_slot/4;
// At 2 kHz, the shorter binary aperture leaves six milliseconds on each
// side of the slot. It reduces delayed transition and fast-envelope leakage.
template<TerminalEnvelope envelope>
constexpr auto moving_terminal_core=envelope==TerminalEnvelope::quartic?5*terminal_slot/8:terminal_core;

template<TerminalEnvelope envelope>
auto rival_tone_rows(unsigned tone_count) {
    constexpr auto core=moving_terminal_core<envelope>;
    constexpr double center=.5*(core-1);
    std::array<double,core> time{};
    double second_moment=0.;
    for(std::size_t n=0;n<core;++n) {
        time[n]=static_cast<double>(n)-center;
        second_moment+=time[n]*time[n];
    }
    std::array<double,core> quadratic{},cubic{},quartic{};
    double quadratic_norm=0.;
    double cubic_norm=0.,quartic_norm=0.;
    if constexpr(envelope!=TerminalEnvelope::affine) {
        for(std::size_t n=0;n<core;++n) {
            // Centered even basis, orthogonal to both the constant and slope.
            quadratic[n]=time[n]*time[n]-second_moment/core;
            quadratic_norm+=quadratic[n]*quadratic[n];
        }
    }
    if constexpr(envelope==TerminalEnvelope::quartic) {
        const auto remove_projection=[](auto& values,const auto& basis) {
            double cross=0.,norm=0.;
            for(std::size_t i=0;i<core;++i) {
                cross+=values[i]*basis[i];
                norm+=basis[i]*basis[i];
            }
            for(std::size_t i=0;i<core;++i)values[i]-=cross/norm*basis[i];
        };
        std::array<double,core> constant;
        constant.fill(1.);
        for(std::size_t n=0;n<core;++n) {
            cubic[n]=time[n]*time[n]*time[n];
            quartic[n]=cubic[n]*time[n];
        }
        // On the centered aperture, the odd and even bases are orthogonal.
        remove_projection(cubic,time);
        remove_projection(quartic,constant);
        remove_projection(quartic,quadratic);
        for(std::size_t n=0;n<core;++n) {
            cubic_norm+=cubic[n]*cubic[n];
            quartic_norm+=quartic[n]*quartic[n];
        }
    }
    std::array<std::array<std::array<Sample,core>,max_tones>,max_tones> rows{};
    for(unsigned expected=0;expected<tone_count;++expected) {
        for(unsigned rival=0;rival<tone_count;++rival) {
            if(rival==expected)continue;
            const auto difference=tone_offset_hz(rival,tone_count)-tone_offset_hz(expected,tone_count);
            const auto relative_step=2.*std::numbers::pi*difference/acquisition_analysis_rate;
            const auto expected_step=2.*std::numbers::pi*tone_offset_hz(expected,tone_count)/
                acquisition_analysis_rate;
            auto& row=rows[expected][rival];
            Sample constant{},linear{},curve{};
            for(std::size_t n=0;n<core;++n) {
                row[n]=std::polar(1.,relative_step*time[n]);
                constant+=row[n];
                linear+=row[n]*time[n];
            }
            constant/=core;
            linear/=second_moment;
            if constexpr(envelope!=TerminalEnvelope::affine) {
                for(std::size_t n=0;n<core;++n)curve+=row[n]*quadratic[n];
                curve/=quadratic_norm;
            }
            Sample cubic_gain{},quartic_gain{};
            if constexpr(envelope==TerminalEnvelope::quartic) {
                for(std::size_t n=0;n<core;++n) {
                    cubic_gain+=row[n]*cubic[n];
                    quartic_gain+=row[n]*quartic[n];
                }
                cubic_gain/=cubic_norm;
                quartic_gain/=quartic_norm;
            }
            double square_norm=0.;
            for(std::size_t n=0;n<core;++n) {
                auto residual=row[n]-constant-linear*time[n]-curve*quadratic[n];
                if constexpr(envelope==TerminalEnvelope::quartic)
                    residual=residual-cubic_gain*cubic[n]-quartic_gain*quartic[n];
                row[n]=residual*std::polar(1.,expected_step*time[n]);
                square_norm+=std::norm(row[n]);
            }
            const auto norm=std::sqrt(square_norm);
            for(auto& value:row)value=std::conj(value)/norm;
        }
    }
    return rows;
}

template<TerminalEnvelope envelope>
bool incompatible_moving_terminal(AnalysisSupport observed,const PositivePilotProposal& proposal,
        std::span<const unsigned> word,const AcquisitionConfig& config,double startup_carrier_hz,Real sigma,
        std::stop_token stop) {
    constexpr auto section=maximum_fitted_word_size;
    constexpr auto core=moving_terminal_core<envelope>;
    const auto noise=24.*static_cast<double>(sigma*sigma)*acquisition_analysis_rate/config.sample_rate;
    const auto rows=rival_tone_rows<envelope>(config.tone_count);
    std::vector<Sample> corrected;
    unsigned incompatible_sections=0;
    for(std::size_t offset=0;offset<word.size();offset+=section) {
        if(stop.stop_requested())return true;
        const auto reference=word.subspan(offset,section);
        const auto first=proposal.hint_tick+offset*terminal_slot;
        const auto carrier=refine_word_carrier(observed,first,reference,config.tone_count,
            proposal.suggested_carrier_hz,-startup_carrier_hz,config.carrier_half_span_hz);
        const auto support=rotate_window(observed,first,section*terminal_slot,carrier,corrected);
        if(support.samples.size()!=section*terminal_slot)return true;
        double peak=0.;
        double energy=0.;
        // Remove the addressed tone's local gain envelope before scoring
        // rivals. Only binary FSK uses the higher-order projections, where
        // the wider tone spacing leaves usable competing-tone energy.
        for(std::size_t i=0;i<section;++i) {
            const auto input=support.samples.subspan(i*terminal_slot+(terminal_slot-core)/2,core);
            for(const auto& sample:input)energy+=std::norm(sample);
            const auto expected=reference[i];
            for(unsigned tone=0;tone<config.tone_count;++tone) {
                if(tone==expected)continue;
                const auto& row=rows[expected][tone];
                Sample coefficient{};
                for(std::size_t n=0;n<core;++n)coefficient+=input[n]*row[n];
                peak=std::max(peak,std::norm(coefficient));
            }
        }
        // Allow a small envelope residual even without thermal noise. Each
        // section still has to satisfy the same independent rival thresholds.
        const auto threshold=std::max(noise,1.e-3*energy/section);
        if(peak>4.*threshold)return true;
        if(peak>threshold&&++incompatible_sections==2)return true;
    }
    return false;
}

bool incompatible_stationary_terminal_gain(AnalysisSupport observed,const PositivePilotProposal& proposal,
        std::span<const unsigned> word,const AcquisitionConfig& config,Real sigma,std::stop_token stop) {
    constexpr auto section=maximum_fitted_word_size;
    constexpr auto core_offset=(terminal_slot-terminal_core)/2;
    const auto noise=24.*static_cast<double>(sigma*sigma)*acquisition_analysis_rate/config.sample_rate;
    std::array<Sample,max_tones> increments{};
    for(unsigned tone=0;tone<config.tone_count;++tone)
        increments[tone]=std::polar(1.,-2.*std::numbers::pi*tone_offset_hz(tone,config.tone_count)/
            acquisition_analysis_rate);
    std::vector<Sample> corrected;
    std::optional<std::size_t> previous_excess;
    for(std::size_t offset=0;offset<word.size();offset+=section) {
        if(stop.stop_requested())return true;
        const auto support=rotate_window(observed,proposal.hint_tick+offset*terminal_slot,section*terminal_slot,
            proposal.suggested_carrier_hz,corrected);
        if(support.samples.size()!=section*terminal_slot)return true;
        std::array<std::array<double,section>,max_tones> per_tone{};
        std::array<unsigned,max_tones> counts{};
        std::array<double,section> energies{};
        for(std::size_t i=0;i<section;++i) {
            const auto tone=word[offset+i];
            Sample phase{1.},component{};
            for(const auto sample:support.samples.subspan(i*terminal_slot+core_offset,terminal_core)) {
                component+=sample*phase;
                phase*=increments[tone];
            }
            const auto energy=std::norm(component)/terminal_core;
            energies[i]=energy;
            per_tone[tone][counts[tone]++]=energy;
        }
        std::array<double,max_tones> thresholds{};
        // The independent complex fit absorbs a competing transmission
        // using the same tone. Compare its raw gain with nearby slots of
        // that tone to account for a frequency-selective stationary path.
        for(unsigned tone=0;tone<config.tone_count;++tone) {
            auto reference=std::span(per_tone[tone]).first(counts[tone]);
            if(reference.size()<5)continue;
            std::ranges::sort(reference);
            const auto median=reference[reference.size()/2];
            for(auto& energy:reference)energy=std::abs(energy-median);
            std::ranges::sort(reference);
            const auto deviation=reference[reference.size()/2];
            thresholds[tone]=median+std::max({1.2*median,8.*deviation,2.*noise});
        }
        for(std::size_t i=0;i<section;++i) {
            const auto threshold=thresholds[word[offset+i]];
            if(!(threshold>0.&&energies[i]>threshold))continue;
            if(previous_excess&&offset+i-*previous_excess>=section/2)return true;
            if(!previous_excess)previous_excess=offset+i;
        }
    }
    return false;
}

bool incompatible_diffuse_terminal(AnalysisSupport observed,const PositivePilotProposal& proposal,
        std::span<const unsigned> word,const AcquisitionConfig& config,double startup_carrier_hz,Real sigma,
        double width_hz,std::stop_token stop) {
    constexpr auto section=maximum_fitted_word_size;
    constexpr auto core=diffuse_tone_core;
    constexpr auto rival_spacing=tone_spacing_hz(2);
    // A fixed decision scale over the addressed word for the nominal
    // covariance hypotheses. Section power is estimated from this capture.
    const auto threshold=std::log(word.size()/1.e-3);
    const auto noise=4.*static_cast<double>(sigma*sigma)*acquisition_analysis_rate/config.sample_rate;
    std::array<std::array<Sample,core>,2> derotation{};
    for(unsigned tone=0;tone<derotation.size();++tone) {
        const auto step=-2.*std::numbers::pi*tone_offset_hz(tone,2)/acquisition_analysis_rate;
        const auto advance=std::polar(1.,step);
        Sample phase{1.};
        for(auto& value:derotation[tone]) {
            value=phase;
            phase*=advance;
        }
    }
    std::vector<Sample> corrected;
    for(std::size_t offset=0;offset<word.size();offset+=section) {
        if(stop.stop_requested())return true;
        const auto reference=word.subspan(offset,section);
        const auto first=proposal.hint_tick+offset*terminal_slot;
        const auto carrier=refine_word_carrier(observed,first,reference,config.tone_count,
            proposal.suggested_carrier_hz,-startup_carrier_hz,config.carrier_half_span_hz);
        const auto support=rotate_window(observed,first,section*terminal_slot,carrier,corrected);
        if(support.samples.size()!=section*terminal_slot)return true;
        const auto input=[&](std::size_t i) {
            return support.samples.subspan(i*terminal_slot+(terminal_slot-core)/2,core);
        };
        std::array<double,section> power{};
        for(std::size_t i=0;i<section;++i) {
            for(const auto value:input(i))power[i]+=std::norm(value);
            power[i]/=core;
        }
        const auto middle=power.begin()+section/2;
        std::nth_element(power.begin(),middle,power.end());
        const auto gain=std::max({1.e-30,noise,*middle/std::numbers::ln2-noise});
        const auto ridge=std::max(.001,noise/gain);
        DiffuseToneFactor<double> wanted;
        DiffuseToneFactor<Sample> mixed;
        const auto wanted_det=wanted.factor(width_hz,ridge);
        const auto mixed_det=mixed.factor(width_hz,ridge,rival_spacing);
        if(!wanted_det||!mixed_det)return true;
        for(std::size_t i=0;i<section;++i) {
            const auto tone=reference[i];
            const auto expected=wanted.energy(input(i),derotation[tone]);
            const auto rival=mixed.energy(input(i),derotation[tone],tone!=0);
            const auto ratio=(expected-rival)/gain+*wanted_det-*mixed_det;
            if(!std::isfinite(ratio)||ratio>threshold)return true;
        }
    }
    return false;
}

bool incompatible_terminal_activity(AnalysisSupport observed,std::uint64_t first,std::uint64_t last,
        const PositivePilotProposal& proposal,std::span<const unsigned> word,const AcquisitionConfig& config,
        StartupToneLimits limits,double startup_carrier_hz,Real sigma,std::stop_token stop) {
    if(limits.moving_path) {
        switch(limits.terminal_envelope) {
        case TerminalEnvelope::affine:
            return incompatible_moving_terminal<TerminalEnvelope::affine>(observed,proposal,word,config,startup_carrier_hz,sigma,stop);
        case TerminalEnvelope::quadratic:
            return incompatible_moving_terminal<TerminalEnvelope::quadratic>(observed,proposal,word,config,startup_carrier_hz,sigma,stop);
        case TerminalEnvelope::quartic:
            return incompatible_moving_terminal<TerminalEnvelope::quartic>(observed,proposal,word,config,startup_carrier_hz,sigma,stop);
        case TerminalEnvelope::diffuse:
            return incompatible_diffuse_terminal(observed,proposal,word,config,startup_carrier_hz,sigma,
                limits.diffuse_width_hz,stop);
        }
    }
    if(incompatible_stationary_terminal_gain(observed,proposal,word,config,sigma,stop))return true;
    constexpr auto slot=data_samples_per_symbol;
    constexpr auto slots=maximum_fitted_word_size;
    static_assert(active_terminal_tone_symbols%slots==0);
    const auto memory=std::max<std::uint64_t>(1,(last-first+limits.maximum_path_ticks+slot-1)/slot);
    if(memory>maximum_word_memory)return true;
    std::vector<Sample> corrected;
    std::size_t checked=0;
    for(std::size_t offset=0;offset<word.size();offset+=slots) {
        if(stop.stop_requested())return false;
        const auto reference=word.subspan(offset,slots);
        const auto frequency=refine_word_carrier(observed,proposal.hint_tick+offset*slot,
            reference,config.tone_count,proposal.suggested_carrier_hz,-startup_carrier_hz,
            config.carrier_half_span_hz);
        auto at=rotate_window(observed,first+offset*slot,slots*slot,frequency,corrected);
        if(at.samples.size()!=slots*slot)continue;
        // Keep the exact waveform for causal fitting. A per-slot complex
        // gain in the independent residual accommodates slow phase motion.
        std::vector<Sample> samples(at.samples.begin(),at.samples.end());
        if(alternates_phase(config.tone_count)) {
            for(std::size_t i=1;i<slots;i+=2)
                for(auto& value:std::span(samples).subspan(i*slot,slot))value=-value;
        }
        std::optional<WordGeometry> geometry;
        try {
            geometry=make_geometry(reference,static_cast<unsigned>(memory),word_holdouts,config.tone_count);
        } catch(const std::invalid_argument&) {
            continue;
        }
        ++checked;
        const auto fitted=fit_word(*geometry,samples,slot);
        std::array<double,slots> residuals{},energies{};
        std::array<Sample,max_tones> rhythm{};
        for(unsigned tone=0;tone<config.tone_count;++tone)
            rhythm[tone]=std::polar(1.,-2.*std::numbers::pi*tone_offset_hz(tone,config.tone_count)/
                acquisition_analysis_rate);
        for(std::size_t i=memory;i<slots;++i) {
            const auto expected=branch(fitted,geometry->context[i]);
            const auto input=std::span(samples).subspan(i*slot,slot);
            double power=0.,norm=0.;
            Sample product{};
            for(std::size_t n=0;n<slot;++n) {
                power+=std::norm(input[n]);
                norm+=std::norm(expected[n]);
                product+=input[n]*std::conj(expected[n]);
            }
            const auto gain=norm>0.?product/norm:Sample{};
            // A coherent rival can hide in the broadband slot residual
            // at a realistic wideband noise level. Score its legal-tone
            // projection after removing the predicted constellation slot.
            for(unsigned tone=0;tone<config.tone_count;++tone) {
                Sample phase{1.},component{};
                for(std::size_t n=0;n<slot;++n) {
                    component+=(input[n]-gain*expected[n])*phase;
                    phase*=rhythm[tone];
                }
                residuals[i]=std::max(residuals[i],std::norm(component)/slot);
            }
            energies[i]=power;
        }
        auto typical_residual=residuals;
        auto typical_energy=energies;
        std::ranges::sort(typical_residual);
        std::ranges::sort(typical_energy);
        const auto noise=24.*static_cast<double>(sigma*sigma)*acquisition_analysis_rate/config.sample_rate;
        const auto power=typical_energy[slots/2];
        const bool resolved_floor=noise<.01*power;
        // A coherent residual drawn from a clean stationary fit can
        // reveal a weaker competing tone.
        const auto threshold=resolved_floor?
            std::max({noise,10.*typical_residual[slots/2],.02*power}):
            std::max({noise,8.*typical_residual[slots/2],.10*power});
        if(std::ranges::max(residuals)>threshold)return true;
    }
    return checked+1<word.size()/slots;
}

bool valid_tone_model(const AcquisitionConfig& config,const StartupToneLimits& limits) {
    return config.sample_rate>=fsk_public_minimum_hardware_rate&&config.sample_rate<=192000&&
        std::isfinite(config.center_hz)&&config.center_hz>=1000.&&config.center_hz<.45*config.sample_rate&&
        supported_tone_count(config.tone_count)&&config.clock_bound_ppm>=0.&&config.clock_bound_ppm<=1000.&&
        limits.maximum_path_ticks<=maximum_word_memory*data_samples_per_symbol&&
        limits.common_phase_rad_sqrt_s>=0.&&std::isfinite(limits.common_phase_rad_sqrt_s)&&
        limits.sample_resolution>=0.&&std::isfinite(limits.sample_resolution)&&
        limits.converter_half_support_seconds>=0.&&std::isfinite(limits.converter_half_support_seconds)&&
        (limits.terminal_envelope!=TerminalEnvelope::diffuse||
            (limits.moving_path&&config.tone_count==2&&limits.diffuse_width_hz>0.&&std::isfinite(limits.diffuse_width_hz)));
}

} // namespace

std::optional<long double> confirm_startup_tones(const StreamStartup& frame,const AcquisitionConfig& config,
        StartupToneLimits limits,std::stop_token stop) {
    const auto& candidate=frame.candidate;
    if(stop.stop_requested()||!candidate.waveform||candidate.public_first_min>candidate.public_first_max||
       !valid_tone_model(config,limits))return {};
    const RunTiming timing(config,limits);
    const auto& context=*candidate.waveform;
    const auto cfo=candidate.suggested_carrier_hz;
    const auto aperture=static_cast<unsigned>(std::floor(.5L*timing.slot));
    const auto opening=candidate.hint_preamble_tick*timing.ratio;
    auto calibration_start=opening-calibration_blocks*timing.slot;
    std::size_t first_symbol=active_settling_symbols-calibration_blocks;
    if(calibration_start<frame.raw.first_tick) {
        // A capture may begin after settling. Its initial opening symbols
        // still precede the separate verification bank synchronized below.
        calibration_start=opening;
        first_symbol=active_settling_symbols;
    }
    std::array<Affine,max_tones> bases;
    for(unsigned tone=0;tone<config.tone_count;++tone) {
        bases[tone]=basis(config.center_hz+tone_offset_hz(tone,config.tone_count)+cfo,config.sample_rate,aperture);
        if(!orthogonalize(bases[tone]))return {};
    }
    Real error=0.L;
    for(unsigned block=0;block<calibration_blocks;++block) {
        const auto at=std::floor(calibration_start+(block+.25L)*timing.slot);
        const auto observed=slice(frame.raw,at,aperture);
        if(!observed||stop.stop_requested())return {};
        const auto tone=label_to_tone(context.label(detail::WaveformDomain::opening,0,first_symbol+block,
            tone_bits(config.tone_count)));
        Real energy=0.L;
        for(const auto x:*observed)energy+=Real(x)*x;
        error+=std::max(0.L,energy-observed_projection(bases[tone],*observed));
    }
    const auto hour=std::floor(Real(candidate.public_first_min)/hour_ticks);
    const auto tail=1.e-5L/((hour+1.L)*(hour+2.L)*selectable_origins_per_hour);
    const auto rank=calibration_blocks*(aperture-4);
    const auto confidence=rank-2.L*std::sqrt(rank*std::log(1/tail));
    if(!(confidence>0.L))return {};
    const auto sigma=(std::sqrt(error)+std::sqrt(Real(calibration_blocks*aperture))*limits.sample_resolution)/
        std::sqrt(confidence);

    std::array<unsigned,public_slots+active_startup_confirmation_slots> word{};
    for(std::size_t i=0;i<word.size();++i)word[i]=active_training_tone(context,i,config.tone_count);
    const auto verified=propose_positive_pilot({candidate.first_support_tick,candidate.support},
        {candidate.public_first_min,candidate.public_first_max},
        {limits.maximum_path_ticks,config.carrier_half_span_hz,cfo,config.clock_bound_ppm,0.,
            config.tone_count,config.center_hz},stop,word);
    if(!verified)return {};
    const auto analysis_noise=sigma*std::sqrt(Real(acquisition_analysis_rate)/config.sample_rate);
    const auto thermal=noise_radius(analysis_noise,limits.sample_resolution,verified->positive_slots,2,
        std::log(1/tail));
    if(std::sqrt(verified->wanted_energy)<=required_multiple*thermal)return {};
    return sigma;
}

// Use fixed, disjoint receive apertures inside the independently matched
// terminal to measure its local broadband floor. Use the least of several
// flanking bands so a narrow interferer cannot set its own quiet threshold.
static Real terminal_background(NativeSupport raw,Real first,Real past,unsigned rate,double center_hz,
        unsigned aperture) {
    std::array<std::vector<Sample>,quiet_probe_offsets.size()> probes;
    Real window_energy=0.L;
    for(auto& probe:probes)probe.resize(aperture);
    for(unsigned i=0;i<aperture;++i) {
        const auto window=.5-.5*std::cos(2.*std::numbers::pi*i/(aperture-1));
        window_energy+=window*window;
        for(std::size_t band=0;band<probes.size();++band)
            probes[band][i]=std::polar(window,2.*std::numbers::pi*(center_hz+quiet_probe_offsets[band])*i/rate);
    }
    std::array<std::array<double,quiet_probe_observations>,quiet_probe_offsets.size()> energies{};
    for(std::size_t block=0;block<quiet_probe_observations;++block) {
        const auto at=std::floor(std::lerp(first,past,(block+.5L)/quiet_probe_observations)-aperture/2.L);
        const auto samples=slice(raw,at,aperture);
        if(!samples)return 0.L;
        for(std::size_t band=0;band<probes.size();++band) {
            Sample sum{};
            for(unsigned i=0;i<aperture;++i)sum+=static_cast<double>((*samples)[i])*probes[band][i];
            energies[band][block]=std::norm(sum);
        }
    }
    auto least=std::numeric_limits<double>::infinity();
    for(auto& band:energies) {
        const auto middle=band.begin()+quiet_probe_observations/2;
        std::nth_element(band.begin(),middle,band.end());
        least=std::min(least,*middle);
    }
    // For locally white Gaussian noise a complex projection has exponential
    // energy. Allow sampling variation across the four median estimates.
    return std::sqrt(least/(.45L*window_energy));
}

struct ConstellationTerminal::Impl {
    AcquisitionConfig config;
    StartupToneLimits limits;
    RunTiming timing;
    const Real noise_sigma;
    const detail::WaveformContext waveform;
    const double startup_carrier_hz;
    unsigned block_samples;
    std::array<Affine,max_tones> tone_basis;
    std::optional<std::uint64_t> group;
    std::uint64_t next_quiet_tick{};
    TerminalObservation result;
    bool identified{};
    Real previous_projection{};
    Real quiet_sigma{};

    Impl(AcquisitionConfig c,StartupToneLimits l,Real sigma,detail::WaveformContext context,double carrier)
        :config(c),limits(l),timing(c,l),noise_sigma(sigma),waveform(std::move(context)),startup_carrier_hz(carrier),
         block_samples(static_cast<unsigned>(std::ceil(window_seconds*c.sample_rate))),quiet_sigma(sigma) {
        if(!valid_tone_model(c,l)||!(sigma>=0.L&&std::isfinite(sigma)))
            throw Error("Invalid Fast FSK terminal observation bounds");
        for(unsigned tone=0;tone<c.tone_count;++tone) {
            tone_basis[tone]=basis(c.center_hz+tone_offset_hz(tone,c.tone_count),c.sample_rate,block_samples);
            if(!orthogonalize(tone_basis[tone]))throw Error("Fast FSK terminal tone geometry is singular");
        }
    }

    void interrupt() noexcept {
        group.reset();
        next_quiet_tick=0;
        result={};
        identified=false;
        previous_projection=0.L;
        quiet_sigma=noise_sigma;
    }

    TerminalObservation observe(const StreamTerminal& frame,std::stop_token stop) {
        if(group!=frame.close_group) {
            interrupt();
            group=frame.close_group;
        }
        if(stop.stop_requested()||result.outcome==TerminalOutcome::complete||
           result.outcome==TerminalOutcome::missing_terminal)return result;
        if(frame.raw.samples.size()>std::numeric_limits<std::uint64_t>::max()-frame.raw.first_tick)
            return {};
        const auto raw_end=frame.raw.first_tick+frame.raw.samples.size();
        if(!identified) {
            const auto first=frame.terminal_start_raw.first_start;
            const auto last=frame.terminal_start_raw.last_start;
            // The causal servo can carry a multi-symbol family. The marker
            // uses only apertures common to the entire admitted family.
            const auto maximum_span=maximum_word_memory*fsk::symbol_samples_ceil(config.sample_rate);
            if(first<frame.raw.first_tick||last<first||last-first>maximum_span) {
                result.outcome=TerminalOutcome::missing_terminal;
                return result;
            }
            const auto marker_end=std::ceil(last+timing.slot*active_terminal_tone_symbols/
                (1.L-timing.fractional_clock)+timing.path+timing.halo);
            if(marker_end>raw_end)return result;
            const auto word=active_terminal_word(waveform,frame.close_group,config.tone_count);
            const auto first_analysis=static_cast<std::uint64_t>(std::floor(first/timing.ratio));
            const auto last_analysis=static_cast<std::uint64_t>(std::ceil(last/timing.ratio));
            const auto terminal=propose_positive_pilot(frame.analysis,{first_analysis,last_analysis},
                {limits.maximum_path_ticks,config.carrier_half_span_hz,0.,config.clock_bound_ppm,
                    -startup_carrier_hz,config.tone_count,config.center_hz},stop,word);
            if(stop.stop_requested())return {};
            const auto hour=std::floor(Real(first)/(Real(config.sample_rate)*3600.L));
            const auto tail=1.e-6L/((hour+1.L)*(hour+2.L)*selectable_origins_per_hour);
            const auto noise=terminal?noise_radius(noise_sigma/std::sqrt(timing.ratio),limits.sample_resolution,
                terminal->positive_slots,2,std::log(1/tail)):0.L;
            const auto margin=terminal&&noise>0.L?std::sqrt(terminal->wanted_energy)/noise:0.L;
            if(!(margin>required_multiple)||incompatible_terminal_activity(frame.analysis,first_analysis,last_analysis,
                *terminal,word,config,limits,startup_carrier_hz,noise_sigma,stop)) {
                result.outcome=TerminalOutcome::missing_terminal;
                return result;
            }
            const auto calibration_span=timing.slot*active_terminal_tone_symbols;
            const auto matched_start=terminal->hint_tick*timing.ratio;
            const auto background=terminal_background(frame.raw,matched_start+timing.path,
                matched_start+calibration_span-timing.path,config.sample_rate,config.center_hz,block_samples);
            if(background>noise_sigma) {
                const auto background_radius=noise_radius(background/std::sqrt(timing.ratio),limits.sample_resolution,
                    terminal->positive_slots,2,std::log(1/tail));
                if(std::sqrt(terminal->wanted_energy)>required_multiple*background_radius)quiet_sigma=background;
            }
            result.minimum_margin=margin;
            next_quiet_tick=static_cast<std::uint64_t>(marker_end);
            identified=true;
        }
        // Score native samples only. The background estimate stays fixed
        // through the quiet interval. A nearby carrier or any legal tone
        // exceeding it interrupts the quiet run. The affine rows
        // retain energy from small CFO and within-symbol frequency motion.
        const auto required=std::uint64_t(config.sample_rate)*detail::physical_quiet_seconds;
        const auto hour=std::floor(Real(next_quiet_tick)/(Real(config.sample_rate)*3600.L));
        const auto comparisons=selectable_origins_per_hour*(required/block_samples+1)*max_tones*max_tones*2;
        const auto exponent=std::log(1.e6L*(hour+1.L)*(hour+2.L)*comparisons);
        const auto quantization=std::sqrt(Real(block_samples))*limits.sample_resolution;
        const auto ceiling=noise_radius(quiet_sigma,quantization,1,4,exponent);
        const auto paired_ceiling=noise_radius(quiet_sigma,quantization,2,4,exponent);
        if(next_quiet_tick<frame.raw.first_tick) {
            next_quiet_tick=frame.raw.first_tick;
            result.credited_ticks=0;
            previous_projection=0.L;
        }
        while(next_quiet_tick<=raw_end&&block_samples<=raw_end-next_quiet_tick&&!stop.stop_requested()) {
            const auto input=slice(frame.raw,next_quiet_tick,block_samples);
            next_quiet_tick+=block_samples;
            Real strongest=0.L;
            if(input)for(unsigned tone=0;tone<config.tone_count;++tone)
                strongest=std::max(strongest,observed_projection(tone_basis[tone],*input));
            // The two blocks use disjoint native samples. Test every
            // tone pair through the two maxima, including an isolated
            // symbol split across the observation boundary.
            if(!input||strongest>ceiling*ceiling||
               strongest+previous_projection>paired_ceiling*paired_ceiling) {
                previous_projection=strongest;
                result.credited_ticks=0;
                result.outcome=TerminalOutcome::continuing_or_ambiguous;
                continue;
            }
            previous_projection=strongest;
            result.credited_ticks+=block_samples;
            result.outcome=TerminalOutcome::scored_absent;
            if(result.credited_ticks>=required) {
                result.completion_tick=next_quiet_tick;
                result.outcome=TerminalOutcome::complete;
                return result;
            }
        }
        return result;
    }
};

ConstellationTerminal::ConstellationTerminal(AcquisitionConfig config,StartupToneLimits limits,long double noise_sigma,
        detail::WaveformContext waveform,double startup_carrier_hz)
    :impl_(std::make_unique<Impl>(config,limits,noise_sigma,std::move(waveform),startup_carrier_hz)) {}
ConstellationTerminal::~ConstellationTerminal()=default;
TerminalObservation ConstellationTerminal::observe(const StreamTerminal& frame,std::stop_token stop) {
    return impl_->observe(frame,stop);
}
void ConstellationTerminal::interrupt() noexcept { impl_->interrupt(); }
std::size_t ConstellationTerminal::workspace_bytes() const noexcept {
    auto bytes=sizeof(Impl);
    for(const auto& rows:impl_->tone_basis)for(const auto& row:rows)bytes+=row.capacity()*sizeof(Real);
    return bytes;
}

std::size_t startup_tone_workspace_bound(const AcquisitionConfig& config) noexcept {
    constexpr auto bins=std::max(public_slots+active_startup_confirmation_slots,active_terminal_tone_symbols);
    constexpr auto core=3*data_samples_per_symbol/4;
    const auto aperture=fsk::symbol_samples_ceil(config.sample_rate);
    const auto noise_probes=quiet_probe_offsets.size()*(aperture*sizeof(Sample)+quiet_probe_observations*sizeof(double));
    return 4*config.tone_count*aperture*sizeof(Real)+bins*core*5*sizeof(double)+noise_probes;
}

} // namespace datapump::fast::fsk::active
