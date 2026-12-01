#include "fsk_active_word.hpp"
#include "fsk_schedule.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace datapump::fast::fsk::active {
namespace {

constexpr std::size_t max_rank = 1+3*(maximum_word_memory+1);
constexpr auto max_samples = fsk::symbol_samples_ceil(192000);
using Row = std::array<int,max_rank>;
using Precise = std::complex<long double>;
constexpr auto eps = std::numeric_limits<double>::epsilon();

// Exact symmetric inverse of the design Gram matrix, stored as lower
// triangle integer numerators over one denominator. Construct the design
// with `design` below, excluding the preceding-DATA washout and holdouts.
// The integer identity in check_inverse verifies every entry in the build.
constexpr std::array inverse_1{
    39144,
    -5820, 41535,
    -228, 225, 40671,
    432, 1065, -6969, 39551,
    -1860, -10095, -2265, -3165, 41175,
    2868, 3135, -4551, 4149, -1335, 39351,
    -432, -1065, 6969, -1771, 3165, -4149, 39551,
};

constexpr std::array inverse_2{
    24852,
    -2292, 27672,
    -816, -918, 25391,
    -528, -594, -3907, 25943,
    -2292, -6900, -918, -594, 27672,
    528, 594, -1855, 2867, 594, 25943,
    816, 918, 3419, -1855, 918, -3907, 25391,
    -276, -4632, 1428, 924, -4632, -924, -1428, 26412,
    864, 972, -1464, 3120, 972, -3120, 1464, -1512, 25276,
    -864, -972, 1464, -3120, -972, 3120, -1464, 1512, -2228, 25276,
};

constexpr std::array inverse_3{
    6864,
    -528, 8096,
    0, 0, 7280,
    0, 0, -840, 7560,
    -264, -2112, 0, 0, 8184,
    0, 0, -840, 630, 0, 7175,
    0, 0, 840, -630, 0, -1015, 7175,
    -264, -2112, 0, 0, -1056, 0, 0, 8184,
    0, 0, -840, 630, 0, -525, 525, 0, 7175,
    0, 0, 840, -630, 0, 525, -525, 0, -1015, 7175,
    -528, 1936, 0, 0, -2112, 0, 0, -2112, 0, 0, 8096,
    0, 0, 840, 1680, 0, -630, 630, 0, -630, 630, 0, 7560,
    0, 0, -1120, 840, 0, 840, -840, 0, 840, -840, 0, -840, 7280,
};

constexpr std::array inverse_4{
    39372898,
    -2829630, 51892536,
    2933028, -2652468, 41611080,
    3859542, 3828996, -4947348, 48281712,
    4346983, -10429288, 1593858, 9883998, 55096544,
    5398467, 4274408, -1827686, 10702242, 9264982, 46993932,
    1762125, 4823262, 4345824, 236988, 1987564, -1586454, 40699431,
    2567887, -14403522, 5118876, -131922, -3091991, 2875929, 532308, 48823607,
    -3602627, -2101302, -6774180, -415086, -5158755, -9019339, 676130, -2759085, 41165411,
    -4616945, 44634, 2365356, -9964974, -8494527, -3459287, -5020258, -3227175, -1710163, 43558199,
    -11176286, 8457744, -2820594, -13787514, -28786558, -13704806, -3572253, -14888993, 7841687, 12035747, 66687479,
    -4281006, -2640420, 1701826, 3800014, -6526278, -10812210, 716052, -2997918, 1735048, 7682356, 9807978, 44757732,
    5567520, 3916752, -3350942, 12293890, 9820944, 14379624, -637056, 2953944, -1873410, -11004014, -14403816, -11803428, 47589024,
    3558192, 7948468, -7050036, 20031840, 21314172, 12778106, 2910512, -8768298, -4799340, -10534704, -27795130, -7056720, 13734000, 60164940,
    -3176940, 21123006, -5672058, 1677510, -7202208, 3723658, 9243649, -7734069, -1726781, 5042575, 7801125, -2036262, 2595432, 1063722, 48849303,
    -5244048, -3194164, -5932052, -1830732, -7883292, -13217978, 901648, -3751062, 10079188, 1404232, 11876986, 11161908, -11772152, -8264460, -2498730, 45589164,
};

constexpr std::array binary_inverse_1{
    143,
    -1, 143,
    12, -12, 144,
};
constexpr std::array binary_inverse_2{
    745,
    -35, 745,
    30, -30, 756,
    30, -30, -96, 756,
};
constexpr std::array binary_inverse_3{
    3480,
    0, 3575,
    0, -330, 3564,
    0, -330, -264, 3564,
    0, 385, -330, -330, 3575,
};
constexpr std::array binary_inverse_4{
    14496,
    840, 15025,
    840, -625, 15025,
    -864, -2040, -2040, 14976,
    -696, 965, -2165, -456, 14761,
    -696, -2165, 965, -456, -889, 14761,
};

struct InverseGram {
    std::span<const int> numerators;
    std::int64_t denominator;

    constexpr std::int64_t numerator(std::size_t i, std::size_t j) const {
        if (i<j) std::swap(i,j);
        return numerators[i*(i+1)/2+j];
    }
};
constexpr std::array<InverseGram,maximum_word_memory> inverses{{
    {inverse_1,906720}, {inverse_2,553152}, {inverse_3,147840}, {inverse_4,760503184},
}};
constexpr std::array<InverseGram,maximum_word_memory> binary_inverses{{
    {binary_inverse_1,3408}, {binary_inverse_2,17040}, {binary_inverse_3,76560}, {binary_inverse_4,300480},
}};

constexpr InverseGram inverse_for(unsigned memory,unsigned tone_count) {
    return (tone_count==2?binary_inverses:inverses)[memory-1];
}

constexpr unsigned rank_for(unsigned memory,unsigned tone_count) {
    return 1+(tone_count-1)*(memory+1);
}

constexpr Row design(unsigned context,unsigned memory,unsigned tone_count) {
    Row row{};
    row[0]=1;
    for (unsigned lag=0; lag<=memory; ++lag) {
        const auto tone=(context>>(tone_bits(tone_count)*lag))&(tone_count-1);
        const auto offset=1+(tone_count-1)*lag;
        row[offset]=(tone&1)?-1:1;
        if(tone_count==4) {
            row[offset+1]=(tone&2)?-1:1;
            row[offset+2]=row[offset]*row[offset+1];
        }
    }
    return row;
}

constexpr auto contexts(unsigned memory,unsigned tone_count) {
    std::array<unsigned,public_word.size()> result{};
    const auto bits=tone_bits(tone_count);
    const auto mask=(1u<<(bits*(memory+1)))-1;
    unsigned previous=0;
    for (std::size_t slot=0; slot<public_word.size(); ++slot) {
        previous=((previous<<bits)|map_public_tone(public_word[slot],tone_count))&mask;
        result[slot]=previous;
    }
    return result;
}

consteval bool check_inverse(unsigned memory,unsigned tone_count) {
    const auto rank=rank_for(memory,tone_count);
    const auto inverse=inverse_for(memory,tone_count);
    const auto history=contexts(memory,tone_count);
    if (inverse.numerators.size()!=rank*(rank+1)/2) return false;
    std::array<std::array<int,max_rank>,max_rank> gram{};
    for (std::size_t slot=memory; slot<public_word.size()-word_holdouts; ++slot) {
        const auto row=design(history[slot],memory,tone_count);
        for (std::size_t i=0; i<rank; ++i)
            for (std::size_t j=0; j<rank; ++j) gram[i][j]+=row[i]*row[j];
    }
    for (std::size_t i=0; i<rank; ++i)
        for (std::size_t j=0; j<rank; ++j) {
            std::int64_t product=0;
            for (std::size_t k=0; k<rank; ++k) product+=gram[i][k]*inverse.numerator(k,j);
            if (product!=(i==j?inverse.denominator:0)) return false;
        }
    return true;
}
static_assert(check_inverse(1,2)&&check_inverse(1,4));
static_assert(check_inverse(2,2)&&check_inverse(2,4));
static_assert(check_inverse(3,2)&&check_inverse(3,4));
static_assert(check_inverse(4,2)&&check_inverse(4,4));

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
        g.holdout_slots==word_holdouts&&g.training_slots==public_word.size()-g.memory-word_holdouts&&
        g.branch_count==(1u<<(tone_bits(g.tone_count)*(g.memory+1)))&&g.amplification.size()==g.branch_count&&
        g.weights.size()==g.rank*g.training_slots&&g.tones==public_word_for(g.tone_count)&&
        g.context==contexts(g.memory,g.tone_count);
}

} // namespace

WordGeometry make_geometry(std::span<const unsigned> tones,unsigned memory,unsigned holdout_slots,unsigned tone_count) {
    if (!supported_tone_count(tone_count)||memory<1||memory>maximum_word_memory||holdout_slots!=word_holdouts)
        throw std::invalid_argument("unsupported active FSK pilot geometry");
    const auto word=public_word_for(tone_count);
    if (!std::ranges::equal(tones,word))
        throw std::invalid_argument("unsupported active FSK pilot geometry");
    WordGeometry g;
    g.memory=memory;
    g.tone_count=tone_count;
    g.rank=rank_for(memory,tone_count);
    g.training_slots=public_word.size()-memory-holdout_slots;
    g.holdout_slots=holdout_slots;
    g.branch_count=1u<<(tone_bits(tone_count)*(memory+1));
    g.tones=word;
    g.context=contexts(memory,tone_count);
    const auto inverse=inverse_for(memory,tone_count);
    g.weights.reserve(g.rank*g.training_slots);
    for (std::size_t i=0; i<g.rank; ++i)
        for (std::size_t t=0; t<g.training_slots; ++t) {
            const auto row=design(g.context[memory+t],memory,tone_count);
            std::int64_t numerator=0;
            for (std::size_t k=0; k<g.rank; ++k) numerator+=inverse.numerator(i,k)*row[k];
            const auto weight=static_cast<long double>(numerator)/inverse.denominator;
            g.weights.push_back(weight);
            g.weight_l1_upper+=std::abs(weight);
        }
    g.weight_l1_upper*=1+8*eps*(g.weights.size()+1);

    std::int64_t worst=0;
    g.amplification.reserve(g.branch_count);
    for (unsigned b=0; b<g.branch_count; ++b) {
        const auto row=design(b,memory,tone_count);
        std::int64_t numerator=0;
        for (std::size_t i=0; i<g.rank; ++i)
            for (std::size_t j=0; j<g.rank; ++j) numerator+=row[i]*inverse.numerator(i,j)*row[j];
        worst=std::max(worst,numerator);
        const auto squared=static_cast<long double>(numerator)/inverse.denominator;
        g.amplification.push_back(upper(std::sqrt(squared)*(1+16*eps)));
    }
    const auto common=std::gcd(worst,inverse.denominator);
    g.amplification_numerator=static_cast<unsigned>(worst/common);
    g.amplification_denominator=static_cast<unsigned>(inverse.denominator/common);
    return g;
}

FittedWord fit_word(const WordGeometry& g, std::span<const Sample> captured, std::size_t samples) {
    if (!valid_shape(g)||!samples||samples>max_samples||captured.size()!=public_word.size()*samples)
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
    // Exact rational weights were divided once. Charge their roundings,
    // train products and dot sums, signed context sums, and output conversion.
    const auto operations=2*g.training_slots+g.rank+8;
    result.roundoff_l2=upper(std::sqrt(2.L*samples)*operations*
        (2*eps*g.weight_l1_upper*sample_max+std::numeric_limits<double>::min()));
    long double train_energy=0.L;
    result.holdout_residual_l2.reserve(g.holdout_slots);
    for (std::size_t q=g.memory; q<public_word.size(); ++q) {
        const auto observed=captured.subspan(q*samples,samples);
        const auto residual=distance_bounds(observed,branch(result,g.context[q])).upper;
        if (q<public_word.size()-g.holdout_slots) train_energy+=static_cast<long double>(residual)*residual;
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
        const auto q=public_word.size()-g.holdout_slots+h;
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
