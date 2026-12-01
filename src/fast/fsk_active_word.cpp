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
    25091, -1607, 26459, -2657, 8129,
    32819, 5677, -889, 581, 26579,
    -3168, -5724, -3144, -3636, 25464,
    -1546, -5978, -2978, 3958, 5208,
    25556, 4350, -930, -15810, -6090,
    -1080, -2820, 32820
};

constexpr std::array inverse_2{
    483763, 1910, 520976, -14932, 178812,
    608628, 125928, 2252, 35556, 535444,
    -36325, -79360, -50282, -92282, 506331,
    -36351, -71616, -60134, 73354, 133425,
    604819, 81035, 22648, -264218, -102266,
    439, 16821, 619347, -47966, -108774,
    -56466, 93658, -114948, -15180, -66816,
    505660, 9398, 61730, 64478, 116786,
    -124676, -54428, 27368, 84800, 492276,
    68024, -52826, 27870, 1698, -16846,
    -268954, -128674, -1800, -57788, 588784
};

constexpr std::array inverse_3{
    4516659, 734736, 4767360, 361584, 1723008,
    5015968, 1863864, 345108, 721196, 5447560,
    -137412, -289938, -59830, -822518, 4140136,
    109776, -429474, -109790, 1137002, 1094240,
    4865320, 692838, -72966, -1886626, -241466,
    -157484, 355748, 4952428, -121656, -454602,
    -257514, 796242, -740514, -117750, -575694,
    3957168, 213666, 815070, 873630, 960402,
    -644922, -370206, 223950, 1009236, 4856292,
    381900, -449022, 457722, -99402, 133734,
    -1889550, -906846, 44136, 68628, 4795776,
    -542397, -1459212, -633544, 941416, -1134272,
    104816, 1069150, -447108, -318606, -228252,
    4904431, -187659, -1100220, 472112, 785656,
    133648, 933944, 861562, -610788, -482538,
    607260, 1648705, 4814623, 1280997, 811176,
    -115692, 1189500, -416028, 253500, -72858,
    -87348, -1642266, -1267668, -419487, -988473,
    5143887
};

constexpr std::array inverse_4{
    15202392, 644364, 12755259, -5061240, 7099509,
    21196235, 6991620, -692643, -2560445, 14688587,
    1887390, -161823, -1620905, -1108453, 11550263,
    3087810, -1351755, -3558397, 3942103, 3791647,
    13037927, 8946426, -4041675, -16743485, 4361999,
    1148531, 5287483, 28183679, 807942, -449493,
    -801291, 2049633, -670659, 434985, -1253595,
    9865731, 1742142, 2071347, 1053117, 2563473,
    -1054539, 126177, 2015829, 2879991, 12134859,
    871614, -1803273, -161535, -62571, -585447,
    -4165947, 172617, -468465, 291747, 12106155,
    1377486, -5036376, -6320528, 4145564, -1747138,
    1625578, 8737862, -1226628, -884688, 68436,
    14411300, -402126, -2096544, 838480, 1156772,
    815366, 2504458, 3256742, -1585956, -1429488,
    1797588, 4892576, 13766972, 2352378, 3813192,
    2660352, 1304244, -456378, 655266, -3557946,
    669276, -2955624, -3527748, -3042960, -2230980,
    14393964, -1673166, -3081867, -3012657, 240735,
    -3884709, -694461, 5845239, -2723637, -676293,
    3613071, 2044416, 1279416, -3217536, 13579491,
    -701214, 696045, 1691247, -1022217, -2074713,
    418671, -832485, 314487, 2400039, 1378203,
    -3321444, -2364780, 2814756, 2465151, 12037083,
    7806942, -5386239, -13372869, 6980691, 1821387,
    3502419, 15308535, 97707, 444435, 681327,
    6593160, -2304504, -5611848, 2228547, -4496817,
    23261091
};

constexpr std::array binary_inverse_1{
    143, 12, 144, -1, -12,
    143
};
constexpr std::array binary_inverse_2{
    756, 96, 756, 30, -30,
    745, -30, 30, -35, 745
};
constexpr std::array binary_inverse_3{
    143, 11, 143, 11, -11,
    143, 0, 0, 0, 140,
    -11, 11, 11, 0, 143
};
constexpr std::array binary_inverse_4{
    592, 20, 625, 24, -20,
    592, 24, -20, -24, 592,
    -24, 20, 24, 24, 592,
    -20, 145, 20, 20, -20,
    625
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
    {inverse_1,538080},
    {inverse_2,9445472},
    {inverse_3,70135584},
    {inverse_4,161313888},
}};
constexpr std::array<InverseGram,maximum_word_memory> binary_inverses{{
    {binary_inverse_1,3408},
    {binary_inverse_2,17040},
    {binary_inverse_3,3080},
    {binary_inverse_4,12320},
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

constexpr auto contexts(unsigned memory,unsigned tone_count) {
    std::array<unsigned,public_word.size()> result{};
    const auto bits=tone_bits(tone_count);
    const auto mask=(1u<<(bits*(memory+1)))-1;
    const auto word=public_word_for(tone_count);
    unsigned previous=0;
    for (std::size_t slot=0; slot<public_word.size(); ++slot) {
        previous=((previous<<bits)|word[slot])&mask;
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
