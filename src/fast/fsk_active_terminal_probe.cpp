#include "fsk_active_terminal_probe.hpp"

#include "fsk_active_geometry.hpp"
#include "fsk_active_word.hpp"
#include "fsk_schedule.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace datapump::fast::fsk::active {
namespace {
constexpr std::array<std::complex<double>,4> quaternary_probe_weights{{
    {1.,0.},{-1.,0.},{-1.,0.},{1.,0.}}};
constexpr std::array<std::complex<double>,2> binary_probe_weights{{{1.,0.},{-1.,0.}}};

std::span<const std::complex<double>> probe_weights(unsigned tone_count) {
    if(tone_count==2)return binary_probe_weights;
    return quaternary_probe_weights;
}
constexpr auto infinite=std::numeric_limits<long double>::infinity();
constexpr auto epsilon=std::numeric_limits<long double>::epsilon();
constexpr auto largest_tick=std::numeric_limits<std::uint64_t>::max();
constexpr auto tau=2*std::numbers::pi_v<long double>;
using Complex=std::complex<long double>;
using Vector=std::array<long double,8>;
using Matrix=std::array<Vector,8>;

long double upward(long double value) {return std::nextafter(value,infinite);}
long double downward(long double value) {return std::nextafter(value,-infinite);}
bool nonnegative(long double value) {return value>=0&&std::isfinite(value);}
bool finite(Complex value) {return std::isfinite(value.real())&&std::isfinite(value.imag());}

long double norm_inf(const Matrix& matrix,unsigned dimensions) {
    long double result=0.L;
    for(unsigned row=0;row<dimensions;++row) {
        long double sum=0.L;
        for(unsigned column=0;column<dimensions;++column)sum+=std::abs(matrix[row][column]);
        if(!std::isfinite(sum))return infinite;
        result=std::max(result,sum);
    }
    return upward(result*(1+16*epsilon));
}

std::optional<Matrix> inverse(Matrix system,unsigned dimensions) {
    Matrix result{};
    for(unsigned i=0;i<dimensions;++i)result[i][i]=1.L;
    for(unsigned i=0;i<dimensions;++i) {
        auto pivot=i;
        for(auto j=i+1;j<dimensions;++j)
            if(std::abs(system[j][i])>std::abs(system[pivot][i]))pivot=j;
        const auto divisor=system[pivot][i];
        if(divisor==0.L||!std::isfinite(divisor))return {};
        std::swap(system[i],system[pivot]);
        std::swap(result[i],result[pivot]);
        for(unsigned k=0;k<dimensions;++k) {
            system[i][k]/=divisor;
            result[i][k]/=divisor;
        }
        for(unsigned j=0;j<dimensions;++j) {
            if(j==i)continue;
            const auto scale=system[j][i];
            for(unsigned k=0;k<dimensions;++k) {
                system[j][k]-=scale*system[i][k];
                result[j][k]-=scale*result[i][k];
            }
        }
    }
    return result;
}

long double phase_at(std::uint64_t tick,std::uint64_t reference,long double cycles_per_tick) {
    // Accumulate whole native ticks modulo a turn. An absolute long-running
    // capture clock never passes through a floating-point sample counter.
    const bool forward=tick>=reference;
    auto steps=forward?tick-reference:reference-tick;
    auto advance=cycles_per_tick;
    long double phase=0.L;
    for(;steps;steps>>=1) {
        if(steps&1U)phase=std::remainder(phase+advance,1.L);
        advance=std::remainder(2*advance,1.L);
    }
    return forward?phase:-phase;
}

bool valid(const TerminalToneObservation& observation) {
    return std::ranges::all_of(observation.amplitude,finite)&&
        nonnegative(observation.coefficient_l2_radius)&&observation.gram_lower>0&&
        std::isfinite(observation.gram_lower);
}
} // namespace

TerminalSignRun terminal_sign_run(std::uint64_t symbol,unsigned tone_count) noexcept {
    if(symbol<terminal_probe_coded_symbols) {
        const auto first=symbol/2*2;
        return {first,first+2,first==0?1:-1};
    }
    constexpr auto group=public_word.size()+data_per_group;
    constexpr auto first_quaternary_flip=data_per_group+quaternary_terminal_transition_slot;
    static_assert(quaternary_terminal_transition_slot<public_word.size());
    static_assert(guard_triple_last[2]+1<quaternary_terminal_transition_slot);
    const auto flip=tone_count==4?first_quaternary_flip:group;
    if(symbol<flip)return {terminal_probe_coded_symbols,flip,1};
    const auto index=(symbol-flip)/group;
    const auto first=flip+index*group;
    return {first,first+std::min<std::uint64_t>(group,largest_tick-first),index%2?1:-1};
}

int terminal_probe_sign(std::uint64_t terminal_symbol,unsigned tone_count) noexcept {
    return terminal_sign_run(terminal_symbol,tone_count).polarity;
}

std::complex<double> terminal_probe_sample(std::uint32_t sample_rate,std::uint64_t absolute_symbol,
    std::uint64_t terminal_symbol,std::uint64_t sample_offset,unsigned tone_count) noexcept {
    if(!sample_rate||!supported_tone_count(tone_count))return {};
    const auto seconds=(static_cast<double>(sample_offset)+symbol_rounding_samples(sample_rate,absolute_symbol))/sample_rate;
    const auto phase=(alternates_phase(tone_count)?terminal_symbol%2:0)*std::numbers::pi;
    std::complex<double> sum{};
    // Analytic peaks are bounded by 16/(3*sqrt(3)) and 2 before applying
    // probe gain. Real weights sum to zero and preserve value and slope
    // at a reversal. The same legal tones calibrate that response.
    const auto weights=probe_weights(tone_count);
    for(unsigned tone=0;tone<tone_count;++tone)
        sum+=std::polar(1.,2*std::numbers::pi*tone_frequency_hz(tone,tone_count)*seconds+phase)*weights[tone];
    const auto gain=terminal_probe_sign(terminal_symbol,tone_count)*terminal_probe_gain(tone_count);
    return sum*gain;
}

std::optional<TerminalProbeWindow> steady_tone_run_window(const TerminalProbeRun& bounds,
    std::size_t filter_halo) noexcept {
    if(bounds.latest_first>bounds.latest_second||bounds.causal_delay_ticks>largest_tick-bounds.latest_first||
       bounds.earliest_past<filter_halo)return {};
    const auto settled=std::max(bounds.latest_second,bounds.latest_first+bounds.causal_delay_ticks);
    const auto past=bounds.earliest_past-filter_halo;
    if(settled>=past||filter_halo>=past-settled)return {};
    return TerminalProbeWindow{settled+filter_halo,past};
}

bool prepare_terminal_tone_basis(std::span<TerminalToneBasisRow> output,
    std::uint64_t first_tick,std::uint32_t sample_rate,const TerminalToneGrid& grid) {
    if(sample_rate<44100||sample_rate>192000||output.size()>largest_tick-first_tick||
       !supported_tone_count(grid.tone_count))return false;
    for(unsigned j=0;j<grid.tone_count;++j) {
        const auto frequency=grid.hertz[j];
        if(!(frequency>0&&frequency<sample_rate/2.)||(j&&frequency<=grid.hertz[j-1]))return false;
    }
    std::array<long double,4> phase{},advance{};
    for(unsigned j=0;j<grid.tone_count;++j) {
        advance[j]=static_cast<long double>(grid.hertz[j])/sample_rate;
        phase[j]=phase_at(first_tick,grid.phase_reference_tick,advance[j]);
    }
    for(std::size_t i=0;i<output.size();++i) {
        for(unsigned j=0;j<grid.tone_count;++j) {
            const auto rotation=tau*std::remainder(phase[j]+advance[j]*i,1.L);
            output[i][2*j]=static_cast<double>(std::cos(rotation));
            output[i][2*j+1]=static_cast<double>(-std::sin(rotation));
        }
        std::ranges::fill(std::span(output[i]).subspan(2*grid.tone_count),0.);
    }
    return true;
}

std::optional<TerminalToneObservation> project_terminal_tone_basis(std::span<const float> filtered,
    std::span<const TerminalToneBasisRow> rows,long double disturbance_l2_upper,unsigned tone_count) {
    const auto dimensions=2*tone_count;
    if(!supported_tone_count(tone_count)||filtered.size()!=rows.size()||filtered.size()<dimensions||
       !nonnegative(disturbance_l2_upper))return {};
    Matrix gram{};
    Vector correlation{};
    long double sample_l1=0.L,sample_energy=0.L;
    for(std::size_t i=0;i<filtered.size();++i) {
        const long double sample=filtered[i];
        if(!std::isfinite(sample))return {};
        sample_l1+=std::abs(sample);
        sample_energy+=sample*sample;
        const auto& basis=rows[i];
        for(unsigned j=0;j<dimensions;++j) {
            correlation[j]+=basis[j]*sample;
            for(std::size_t k=0;k<=j;++k)gram[j][k]+=static_cast<long double>(basis[j])*basis[k];
        }
    }
    for(unsigned j=0;j<dimensions;++j)for(unsigned k=j+1;k<dimensions;++k)gram[j][k]=gram[k][j];

    // Verify the computed inverse rather than infer conditioning from a fit.
    // If ||I−GB||_inf < 1, a Neumann bound on the symmetric exact Gram
    // matrix gives lambda_min(G) >= (1−||I−GB||_inf)/||B||_inf.
    const auto inv=inverse(gram,dimensions);
    if(!inv)return {};
    const auto inv_norm=norm_inf(*inv,dimensions);
    const auto gram_norm=norm_inf(gram,dimensions);
    const auto arithmetic=128.L*epsilon*filtered.size();
    if(!(inv_norm>0.)||!std::isfinite(inv_norm)||!std::isfinite(gram_norm))return {};
    Matrix inverse_defect{};
    for(unsigned j=0;j<dimensions;++j)for(unsigned k=0;k<dimensions;++k) {
        auto residual=j==k?1.L:0.L;
        for(unsigned q=0;q<dimensions;++q)residual-=gram[j][q]*(*inv)[q][k];
        inverse_defect[j][k]=residual;
    }
    const auto defect=upward(norm_inf(inverse_defect,dimensions)+arithmetic*(gram_norm*inv_norm+1.L));
    const auto lambda=downward((1.L-defect)/inv_norm);
    if(!(lambda>0.)||!std::isfinite(lambda))return {};
    Vector amplitude{};
    long double maximum_amplitude=0.L;
    for(unsigned j=0;j<dimensions;++j) {
        for(unsigned k=0;k<dimensions;++k)amplitude[j]+=(*inv)[j][k]*correlation[k];
        maximum_amplitude=std::max(maximum_amplitude,std::abs(amplitude[j]));
    }
    long double coefficient_defect=0.L;
    for(unsigned j=0;j<dimensions;++j) {
        auto residual=-correlation[j];
        for(unsigned k=0;k<dimensions;++k)residual+=gram[j][k]*amplitude[k];
        coefficient_defect=std::hypot(coefficient_defect,residual);
    }
    coefficient_defect+=arithmetic*(sample_l1+gram_norm*maximum_amplitude);
    TerminalToneObservation result;
    for(unsigned j=0;j<tone_count;++j)result.amplitude[j]={amplitude[2*j],amplitude[2*j+1]};
    result.coefficient_l2_radius=upward(disturbance_l2_upper/std::sqrt(lambda)+coefficient_defect/lambda);
    result.gram_lower=lambda;
    const auto inverse_error=upward(inv_norm*defect/(1.L-defect));
    for(unsigned j=0;j<tone_count;++j) {
        const auto a=(*inv)[2*j][2*j],b=(*inv)[2*j+1][2*j+1];
        const auto cross=std::max(std::abs((*inv)[2*j][2*j+1]),std::abs((*inv)[2*j+1][2*j]));
        const auto eigenvalue=upward((a+b)/2.L+std::hypot((a-b)/2.L,cross)+2.L*inverse_error);
        if(!(eigenvalue>0)||!std::isfinite(eigenvalue))return {};
        const auto op=std::min(upward(std::sqrt(eigenvalue)),upward(1.L/std::sqrt(lambda)));
        result.nominal_tone_operator_upper[j]=op;
        result.tone_coefficient_l2_radius[j]=upward(op*(disturbance_l2_upper+coefficient_defect/std::sqrt(lambda)));
    }
    auto residual_energy=sample_energy;
    long double residual_roundoff=sample_energy;
    for(unsigned j=0;j<dimensions;++j) {
        const auto term=2.L*amplitude[j]*correlation[j];
        residual_energy-=term;
        residual_roundoff+=std::abs(term);
        for(unsigned k=0;k<dimensions;++k) {
            const auto component=amplitude[j]*gram[j][k]*amplitude[k];
            residual_energy+=component;
            residual_roundoff+=std::abs(component);
        }
    }
    result.observed_residual_l2=upward(std::sqrt(std::max(0.L,residual_energy+arithmetic*residual_roundoff)));
    return valid(result)?std::optional(result):std::nullopt;
}

std::optional<TerminalProbeChannel> fit_terminal_probe(const TerminalToneObservation& positive,
    const TerminalToneObservation& negative,long double probe_tone_amplitude,long double transfer_variation,
    unsigned tone_count) {
    if(!supported_tone_count(tone_count)||!valid(positive)||!valid(negative)||
       !(probe_tone_amplitude>0)||!std::isfinite(probe_tone_amplitude)||
       !nonnegative(transfer_variation))return {};
    const auto combined_error=upward(positive.coefficient_l2_radius+negative.coefficient_l2_radius+
        2.L*probe_tone_amplitude*transfer_variation);
    TerminalProbeChannel result;
    const auto scale=2.L*probe_tone_amplitude;
    const auto weights=probe_weights(tone_count);
    const auto weight=std::abs(static_cast<Complex>(weights.front()));
    result.transfer_l2_radius=upward(combined_error/(scale*weight));
    if(!std::isfinite(result.transfer_l2_radius))return {};
    long double sign_residual=0.L;
    for(unsigned j=0;j<tone_count;++j) {
        const auto a=positive.amplitude[j],b=negative.amplitude[j];
        result.transfer[j]=(a-b)/(scale*static_cast<Complex>(weights[j]));
        if(!finite(result.transfer[j]))return {};
        result.magnitude_lower[j]=std::max(0.L,downward(std::abs(result.transfer[j])-result.transfer_l2_radius));
        sign_residual=std::hypot(sign_residual,std::abs(a+b));
    }
    result.sign_consistent=upward(sign_residual)<=combined_error;
    return result;
}

} // namespace datapump::fast::fsk::active
