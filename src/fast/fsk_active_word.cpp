#include "fsk_active_word.hpp"
#include "fsk_schedule.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace datapump::fast::fsk::active {
namespace {

constexpr std::size_t max_rank = 1+3*(maximum_word_memory+1);
constexpr auto max_samples = fsk::symbol_samples_ceil(192000);
using Row = std::array<int,max_rank>;
using Precise = std::complex<long double>;
constexpr auto eps = std::numeric_limits<double>::epsilon();

constexpr unsigned rank_for(unsigned memory,unsigned tone_count) {
    return 1+(tone_count-1)*(memory+1);
}

constexpr Row design(unsigned context,unsigned memory,unsigned tone_count) {
    Row row{};
    row[0]=1;
    for (unsigned lag=0; lag<=memory; ++lag) {
        auto tone=(context>>(tone_bits(tone_count)*lag))&(tone_count-1);

        const auto offset=1+(tone_count-1)*lag;
        row[offset]=(tone&1)?-1:1;
        if(tone_count==4) {
            row[offset+1]=(tone&2)?-1:1;
            row[offset+2]=row[offset]*row[offset+1];
        }
    }
    return row;
}

auto contexts(std::span<const unsigned> word,unsigned memory,unsigned tone_count) {
    std::vector<unsigned> result(word.size());
    const auto bits=tone_bits(tone_count);
    const auto mask=(1u<<(bits*(memory+1)))-1;
    unsigned previous=0;
    for (std::size_t slot=0; slot<word.size(); ++slot) {
        previous=((previous<<bits)|word[slot])&mask;
        result[slot]=previous;
    }
    return result;
}

bool finite(Sample sample) {
    return std::isfinite(sample.real())&&std::isfinite(sample.imag());
}

double upper(long double value) {
    if (!(value>=0.L)||value>=std::numeric_limits<double>::max())
        throw std::domain_error("active FSK arithmetic exceeds finite bounds");
    if (value==0.L) return 0.;
    const auto result=std::nextafter(static_cast<double>(value),std::numeric_limits<double>::infinity());
    if (!std::isfinite(result)) throw std::domain_error("active FSK arithmetic exceeds finite bounds");
    return result;
}

struct Distance { double lower, upper; };

Distance distance_bounds(std::span<const Sample> a, std::span<const Sample> b) {
    long double difference=0.L,magnitude=0.L;
    bool equal=true;
    for (std::size_t i=0; i<a.size(); ++i) {
        const Precise x(a[i]),y(b[i]);
        difference+=std::norm(x-y);
        magnitude+=std::norm(x)+std::norm(y);
        equal&=a[i]==b[i];
    }
    if (equal) return {};
    // Bound subtraction, square, accumulation and conversion by the input
    // norms. A minimum-normal allowance covers subnormal intermediates.
    const auto estimate=std::sqrt(difference);
    const auto allowance=8*eps*(a.size()+3)*std::sqrt(magnitude)+
        8*std::sqrt(static_cast<long double>(a.size())*std::numeric_limits<double>::min());
    return {std::max(0.,std::nextafter(static_cast<double>(estimate-allowance),0.)),upper(estimate+allowance)};
}

bool valid_shape(const WordGeometry& g) {
    return supported_tone_count(g.tone_count)&&g.memory>=1&&g.memory<=maximum_word_memory&&
        g.rank==rank_for(g.memory,g.tone_count)&&
        g.holdout_slots==word_holdouts&&g.tones.size()>=pilot_word_size&&g.tones.size()<=maximum_fitted_word_size&&
        g.training_slots==g.tones.size()-g.memory-word_holdouts&&
        g.branch_count==(1u<<(tone_bits(g.tone_count)*(g.memory+1)))&&g.amplification.size()==g.branch_count&&
        g.weights.size()==g.rank*g.training_slots&&
        std::ranges::all_of(g.tones,[&](auto tone){return tone<g.tone_count;})&&
        g.context==contexts(g.tones,g.memory,g.tone_count);
}

} // namespace

WordGeometry make_geometry(std::span<const unsigned> tones,unsigned memory,unsigned holdout_slots,unsigned tone_count) {
    if (!supported_tone_count(tone_count)||memory<1||memory>maximum_word_memory||holdout_slots!=word_holdouts)
        throw std::invalid_argument("unsupported active FSK pilot geometry");
    if(tones.size()<pilot_word_size||tones.size()>maximum_fitted_word_size||
       std::ranges::any_of(tones,[&](auto tone){return tone>=tone_count;}))
        throw std::invalid_argument("unsupported active FSK pilot labels");
    WordGeometry g;
    g.memory=memory;
    g.tone_count=tone_count;
    g.rank=rank_for(memory,tone_count);
    g.training_slots=tones.size()-memory-holdout_slots;
    g.holdout_slots=holdout_slots;
    g.branch_count=1u<<(tone_bits(tone_count)*(memory+1));
    g.tones.assign(tones.begin(),tones.end());
    g.context=contexts(tones,memory,tone_count);

    // The 16-column maximum keeps a fresh conditioned solve bounded. An
    // unusually singular addressed word cannot supply a channel prediction.
    std::array<Row,maximum_fitted_word_size> rows{};
    std::array<std::array<long double,max_rank>,max_rank> lower{};
    for(std::size_t t=0;t<g.training_slots;++t)
        rows[t]=design(g.context[memory+t],memory,tone_count);
    for(std::size_t i=0;i<g.rank;++i)for(std::size_t j=0;j<=i;++j) {
        long double value=0.L;
        for(std::size_t t=0;t<g.training_slots;++t)value+=rows[t][i]*rows[t][j];
        for(std::size_t k=0;k<j;++k)value-=lower[i][k]*lower[j][k];
        if(i==j) {
            if(!(value>1.e-6L))throw std::invalid_argument("rank-deficient active FSK pilot");
            lower[i][i]=std::sqrt(value);
        } else lower[i][j]=value/lower[j][j];
    }
    g.weights.resize(g.rank*g.training_slots);
    for(std::size_t t=0;t<g.training_slots;++t) {
        std::array<long double,max_rank> column{};
        for(std::size_t i=0;i<g.rank;++i) {
            auto value=static_cast<long double>(rows[t][i]);
            for(std::size_t j=0;j<i;++j)value-=lower[i][j]*column[j];
            column[i]=value/lower[i][i];
        }
        for(auto i=g.rank;i-->0;) {
            auto value=column[i];
            for(auto j=i+1;j<g.rank;++j)value-=lower[j][i]*column[j];
            column[i]=value/lower[i][i];
            g.weights[i*g.training_slots+t]=column[i];
            g.weight_l1_upper+=std::abs(column[i]);
        }
    }
    g.weight_l1_upper*=1+8*eps*(g.weights.size()+1);

    // If W D = I + E, (I + E)^-1 W is a left inverse. Bound the
    // correction by the Neumann series, including the dot-product error,
    // independently of the algorithm used to compute the weights.
    long double residual=0.L;
    for(std::size_t i=0;i<g.rank;++i) {
        long double row_residual=0.L;
        for(std::size_t j=0;j<g.rank;++j) {
            long double value=i==j?-1.L:0.L;
            for(std::size_t t=0;t<g.training_slots;++t)
                value+=g.weights[i*g.training_slots+t]*rows[t][j];
            row_residual+=std::abs(value);
        }
        residual=std::max(residual,row_residual);
    }
    residual+=8*eps*g.rank*(g.training_slots+1)*(g.weight_l1_upper+1.L);
    if(!(residual<1.e-3L))throw std::invalid_argument("ill-conditioned active FSK pilot");
    g.weight_correction_bound=residual/(1.L-residual)*g.rank*g.weight_l1_upper;

    g.amplification.reserve(g.branch_count);
    for(unsigned b=0;b<g.branch_count;++b) {
        const auto row=design(b,memory,tone_count);
        long double square=0.L;
        for(std::size_t t=0;t<g.training_slots;++t) {
            long double value=0.L;
            for(std::size_t i=0;i<g.rank;++i)value+=row[i]*g.weights[i*g.training_slots+t];
            square+=value*value;
        }
        g.amplification.push_back(upper(std::sqrt(square)*(1+32*eps)+g.weight_correction_bound));
    }
    return g;
}

FittedWord fit_word(const WordGeometry& g, std::span<const Sample> captured, std::size_t samples) {
    if (!valid_shape(g)||!samples||samples>max_samples||captured.size()!=g.tones.size()*samples)
        throw std::invalid_argument("invalid active FSK pilot observation shape");
    FittedWord result;
    result.samples_per_symbol=samples;
    const auto training=captured.subspan(g.memory*samples,g.training_slots*samples);
    std::vector<Precise> basis(g.rank*samples);
    double sample_max=0.;
    for (const auto x:training) {
        if (!finite(x)) throw std::invalid_argument("nonfinite active FSK training sample");
        sample_max=std::max({sample_max,std::abs(x.real()),std::abs(x.imag())});
    }
    for (std::size_t p=0; p<g.rank; ++p)
        for (std::size_t t=0; t<g.training_slots; ++t) {
            const auto weight=g.weights[p*g.training_slots+t];
            for (std::size_t n=0; n<samples; ++n) basis[p*samples+n]+=weight*Precise(training[t*samples+n]);
        }
    result.templates.resize(g.branch_count*samples);
    for (unsigned b=0; b<g.branch_count; ++b) {
        const auto row=design(b,g.memory,g.tone_count);
        for (std::size_t n=0; n<samples; ++n) {
            auto value=basis[n];
            for (std::size_t p=1; p<g.rank; ++p) value+=row[p]>0?basis[p*samples+n]:-basis[p*samples+n];
            auto& output=result.templates[b*samples+n];
            output=Sample(value);
            if (!finite(output)) throw std::domain_error("active FSK template arithmetic exceeds finite bounds");
        }
    }
    // Charge train products, signed context sums, output conversion and the
    // difference from the bounded exact left-inverse prediction.
    const auto operations=2*g.training_slots+g.rank+8;
    result.roundoff_l2=upper(std::sqrt(2.L*samples)*operations*
        (2*eps*g.weight_l1_upper*sample_max+std::numeric_limits<double>::min())+
        std::sqrt(2.L*samples)*g.weight_correction_bound*sample_max);
    long double train_energy=0.L;
    result.holdout_residual_l2.reserve(g.holdout_slots);
    for (std::size_t q=g.memory; q<g.tones.size(); ++q) {
        const auto observed=captured.subspan(q*samples,samples);
        const auto residual=distance_bounds(observed,branch(result,g.context[q])).upper;
        if (q<g.tones.size()-g.holdout_slots) train_energy+=static_cast<long double>(residual)*residual;
        else result.holdout_residual_l2.push_back(residual);
    }
    result.train_residual_l2=upper(std::sqrt(train_energy)*(1+8*eps*g.training_slots));
    return result;
}

std::span<const Sample> branch(const FittedWord& word, std::size_t context) {
    if (!word.samples_per_symbol||context>=word.templates.size()/word.samples_per_symbol)
        throw std::out_of_range("invalid active FSK branch index");
    return std::span(word.templates).subspan(context*word.samples_per_symbol,word.samples_per_symbol);
}

PredictionCertificate certify_word(const WordGeometry& g, const FittedWord& word, double training_error_l2,
    double holdout_noise_l2, double data_noise_l2, double variation_l2) {
    if (!valid_shape(g)||!word.samples_per_symbol||word.samples_per_symbol>max_samples||
        word.templates.size()!=g.branch_count*word.samples_per_symbol||
        word.holdout_residual_l2.size()!=g.holdout_slots||
        std::ranges::any_of(std::array{training_error_l2,holdout_noise_l2,data_noise_l2,variation_l2},
            [](auto value){return !(value>=0.)||!std::isfinite(value);}))
        throw std::invalid_argument("invalid conditional active FSK error budget");
    PredictionCertificate result;
    result.radius_l2.reserve(g.branch_count);
    for (const auto factor:g.amplification)
        result.radius_l2.push_back(upper((static_cast<long double>(factor)*training_error_l2+
            variation_l2+word.roundoff_l2)*(1+16*eps)));
    result.training_consistent=word.train_residual_l2<=upper((training_error_l2+
        std::sqrt(static_cast<long double>(g.training_slots))*word.roundoff_l2)*(1+16*eps));
    result.holdouts_consistent=true;
    for (std::size_t h=0; h<g.holdout_slots; ++h) {
        const auto q=g.tones.size()-g.holdout_slots+h;
        result.holdouts_consistent&=word.holdout_residual_l2[h]<=upper(
            (static_cast<long double>(result.radius_l2[g.context[q]])+holdout_noise_l2)*(1+16*eps));
    }
    if (!result.training_consistent||!result.holdouts_consistent) return result;

    result.minimum_same_history_l2=result.minimum_all_histories_l2=std::numeric_limits<double>::infinity();
    result.minimum_same_history_ratio=result.minimum_all_histories_ratio=std::numeric_limits<double>::infinity();
    for (std::size_t a=0; a<g.branch_count; ++a)
        for (auto b=a+1; b<g.branch_count; ++b) {
            if (a%g.tone_count==b%g.tone_count) continue;
            const auto distance=distance_bounds(branch(word,a),branch(word,b)).lower;
            const auto error=upper((static_cast<long double>(std::max(result.radius_l2[a],result.radius_l2[b]))+
                data_noise_l2)*(1+16*eps));
            const auto ratio=error>0.?std::max(0.,std::nextafter(distance/error,0.)):
                (distance>0.?std::numeric_limits<double>::infinity():0.);
            result.minimum_all_histories_l2=std::min(result.minimum_all_histories_l2,distance);
            result.minimum_all_histories_ratio=std::min(result.minimum_all_histories_ratio,ratio);
            if (a/g.tone_count==b/g.tone_count) {
                result.minimum_same_history_l2=std::min(result.minimum_same_history_l2,distance);
                result.minimum_same_history_ratio=std::min(result.minimum_same_history_ratio,ratio);
            }
        }
    result.all_histories_separated=result.minimum_all_histories_ratio>required_multiple;
    result.same_history_separated=result.minimum_same_history_ratio>required_multiple;
    return result;
}

} // namespace datapump::fast::fsk::active
