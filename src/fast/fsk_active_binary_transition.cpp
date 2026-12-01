#include "fsk_active_binary_transition.hpp"

#include "fsk_active_terminal_probe.hpp"
#include "fsk_active_word.hpp"
#include "fsk_schedule.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace datapump::fast::fsk::active::calibration {
namespace {

constexpr auto word=public_word_for(2);
static_assert(word_holdouts==3);
constexpr unsigned training_end=word.size()-word_holdouts;
constexpr unsigned max_rank=10;
constexpr auto signed_gain=2.*terminal_probe_gain(2);
using Row=std::array<int,max_rank>;

constexpr std::array inverse7{
    355640,
    49780,295295,
    83920,4895,350351,
    80540,-33245,-17477,350999,
    -6640,-1790,-90842,28034,307364,
    -69740,-31210,-41122,-58346,-1796,289604,
    -122440,-79100,-100148,-19864,-6664,36376,339464,
    -129920,-13750,-113842,-91106,48844,41444,90856,351524,
    -57780,35835,51591,-144297,-87402,51738,5832,24378,350991,
};
constexpr std::array inverse8{
    793585,
    170170,575380,
    231270,57720,683580,
    72215,-92950,-60810,667969,
    106990,50440,-116700,-14218,660076,
    -49010,-20540,-42060,-144658,63916,561196,
    -267800,-157040,-185880,-1948,-70544,30736,650296,
    -351390,-91260,-275280,-114342,8484,22164,185904,727596,
    -166075,25610,48330,-236993,-190714,69206,13076,99834,665161,
    -184665,-54990,-18030,132669,-231438,-135738,166992,83598,4767,674649,
};

struct Inverse {
    std::span<const int> numerator;
    std::int64_t denominator;
    unsigned rank;
    constexpr std::int64_t at(unsigned i,unsigned j) const {
        if(i<j)std::swap(i,j);
        return numerator[i*(i+1)/2+j];
    }
};

constexpr Inverse exact_inverse(unsigned memory) {
    return memory==7?Inverse{inverse7,4708560,9}:Inverse{inverse8,8445840,10};
}

constexpr Row pilot_row(unsigned n,unsigned memory) {
    Row row{1};
    for(unsigned lag=0;lag<=memory;++lag)
        row[lag+1]=1-2*static_cast<int>(word[n-lag]);
    return row;
}

consteval bool verified_inverse(unsigned memory) {
    const auto kernel=exact_inverse(memory);
    for(unsigned i=0;i<kernel.rank;++i) for(unsigned j=0;j<kernel.rank;++j) {
        std::int64_t sum=0;
        for(unsigned row=memory;row<training_end;++row) {
            const auto pilot=pilot_row(row,memory);
            for(unsigned k=0;k<kernel.rank;++k)sum+=pilot[i]*pilot[k]*kernel.at(k,j);
        }
        if(sum!=(i==j?kernel.denominator:0))return false;
    }
    return true;
}
static_assert(verified_inverse(7)&&verified_inverse(8));

double factor(const Row& row,const Inverse& kernel,double scale=1.) {
    std::int64_t sum=0;
    for(unsigned i=0;i<kernel.rank;++i) for(unsigned j=0;j<kernel.rank;++j)
        sum+=row[i]*row[j]*kernel.at(i,j);
    const auto norm=scale*std::sqrt(static_cast<long double>(sum)/kernel.denominator);
    return std::nextafter(static_cast<double>(norm),std::numeric_limits<double>::infinity());
}

// Use an identical fixed eight-tap fractional coordinate transform in
// both directions. The supplied disturbance bound must include converter
// mismatch and finite interpolation error in the corresponding norm.
template<class Fetch>
std::optional<double> interpolate(long double t,Fetch&& fetch) {
    if(!std::isfinite(t)||std::abs(t)>0x1p55L)return {};
    const auto base=static_cast<std::int64_t>(std::floor(t));
    const auto frac=t-base;
    if(frac==0.)return fetch(base);
    constexpr std::array barycentric{-1,7,-21,35,-35,21,-7,1};
    long double sum=0.,normalization=0.;
    for(int j=-3;j<=4;++j) {
        const auto sample=fetch(base+j);
        if(!sample||!std::isfinite(*sample))return {};
        const auto weight=barycentric[j+3]/(frac-j);
        sum+=weight*(*sample);
        normalization+=weight;
    }
    const auto result=static_cast<double>(sum/normalization);
    return std::isfinite(result)?std::optional(result):std::nullopt;
}

Row marker_row(std::int64_t n,unsigned memory) {
    const auto sign=[](std::int64_t at){return at<0?0:terminal_probe_sign(static_cast<std::uint64_t>(at),2);};
    Row result{};
    for(unsigned lag=0;lag<=memory;++lag)result[lag+1]=sign(n-lag);
    return result;
}

double residual(const BinaryTransitionFit& fit,const Row& row,std::span<const double> values) {
    long double energy=0.;
    const auto width=fit.samples_per_slot;
    for(unsigned k=0;k<width;++k) {
        long double prediction=0.;
        for(unsigned j=0;j<fit.memory+2;++j)prediction+=row[j]*fit.coefficients[j*width+k];
        const auto error=prediction-values[k];
        energy+=error*error;
    }
    return std::nextafter(static_cast<double>(std::sqrt(energy)),std::numeric_limits<double>::infinity());
}

template<class Select>
bool predict(const BinaryTransitionFit& fit,std::span<float> output,std::uint64_t first,
    double scale,Select&& select,std::stop_token stop) {
    const auto width=static_cast<std::int64_t>(fit.samples_per_slot);
    if(width<=0||fit.coefficients.size()!=static_cast<std::size_t>(width)*(fit.memory+2)||
       !(fit.grid.samples_per_symbol>0.L)||first>0x1p55L)return false;
    struct SourceSample {
        std::int64_t index=std::numeric_limits<std::int64_t>::min();
        double value{};
    };
    std::array<SourceSample,8> history;
    const auto sample=[&](std::int64_t tick)->std::optional<double> {
        auto& cached=history[static_cast<std::uint64_t>(tick)%history.size()];
        if(cached.index==tick)return cached.value;
        auto n=tick/width;
        auto k=tick%width;
        if(k<0) {k+=width;--n;}
        const auto row=select(n);
        if(!row)return {};
        double value=0.;
        for(unsigned j=0;j<fit.memory+2;++j)value+=(*row)[j]*fit.coefficients[j*width+k];
        cached={tick,scale*value};
        return cached.value;
    };
    for(std::size_t i=0;i<output.size();++i) {
        if((i&255U)==0&&stop.stop_requested())return false;
        const auto time=(static_cast<long double>(first)+i-fit.grid.first_pilot_tick)*width/fit.grid.samples_per_symbol;
        const auto value=interpolate(time,sample);
        if(!value)return false;
        output[i]=static_cast<float>(*value);
        if(!std::isfinite(output[i]))return false;
    }
    return true;
}

}

std::optional<BinaryTransitionFit> fit_binary_transition(std::span<const float> pcm,std::uint64_t pcm_first,
    BinaryCalibrationGrid grid,unsigned memory,std::stop_token stop) {
    if(stop.stop_requested()||(memory!=7&&memory!=8)||grid.sample_rate<44100||grid.sample_rate>192000||
       !std::isfinite(grid.first_pilot_tick)||pcm_first>0x1p55L)return {};
    const auto nominal=static_cast<long double>(grid.sample_rate)*fsk::symbol_period;
    if(!(std::abs(grid.samples_per_symbol-nominal)<=.002L*nominal))return {};
    const auto width=static_cast<unsigned>(std::llround(nominal));
    const auto kernel=exact_inverse(memory);
    const auto fetch=[&](std::int64_t i)->std::optional<double> {
        if(i<0||static_cast<std::uint64_t>(i)>=pcm.size()||!std::isfinite(pcm[i]))return {};
        return pcm[i];
    };
    std::vector<double> observation((word.size()-memory)*width);
    for(unsigned n=memory;n<word.size();++n) for(unsigned k=0;k<width;++k) {
        if((k&255U)==0&&stop.stop_requested())return {};
        const auto t=(grid.first_pilot_tick-pcm_first)+(n+static_cast<long double>(k)/width)*grid.samples_per_symbol;
        const auto measured=interpolate(t,fetch);
        if(!measured)return {};
        observation[(n-memory)*width+k]=*measured;
    }
    BinaryTransitionFit fit;
    fit.grid=grid;
    fit.memory=memory;
    fit.samples_per_slot=width;
    fit.fitted_slots=training_end-memory;
    fit.coefficients.resize(kernel.rank*width);
    for(unsigned j=0;j<kernel.rank;++j) for(unsigned n=memory;n<training_end;++n) {
        const auto row=pilot_row(n,memory);
        std::int64_t numerator=0;
        for(unsigned k=0;k<kernel.rank;++k)numerator+=kernel.at(j,k)*row[k];
        const auto weight=static_cast<double>(numerator)/kernel.denominator;
        for(unsigned k=0;k<width;++k)
            fit.coefficients[j*width+k]+=weight*observation[(n-memory)*width+k];
    }
    long double training_energy=0.;
    for(unsigned n=memory;n<word.size();++n) {
        const auto row=pilot_row(n,memory);
        const auto slot=std::span(observation).subspan((n-memory)*width,width);
        const auto error=residual(fit,row,slot);
        if(n<training_end)training_energy+=static_cast<long double>(error)*error;
        else {
            fit.holdout_residual_l2[n-training_end]=error;
            fit.holdout_prediction_factors[n-training_end]=factor(row,kernel);
        }
    }
    fit.training_residual_l2=static_cast<double>(std::sqrt(training_energy));
    for(unsigned n=0;n<fsk::active_terminal_symbol_count;++n)
        fit.signed_prediction_factor=std::max(fit.signed_prediction_factor,factor(marker_row(n,memory),kernel,signed_gain));
    for(unsigned n=memory+1;n+1<word.size();++n)
        fit.legal_prediction_factor=std::max(fit.legal_prediction_factor,factor(pilot_row(n,memory),kernel));
    return fit;
}

bool predict_binary_marker(const BinaryTransitionFit& fit,std::span<float> output,std::uint64_t first,
    std::int64_t first_terminal_slot,std::stop_token stop) {
    return predict(fit,output,first,signed_gain,[&](auto n)->std::optional<Row> {
        return marker_row(n-first_terminal_slot,fit.memory);
    },stop);
}

bool predict_binary_public(const BinaryTransitionFit& fit,std::span<float> output,std::uint64_t first,
    std::stop_token stop) {
    return predict(fit,output,first,1.,[&](auto n)->std::optional<Row> {
        if(n<fit.memory||n>=static_cast<std::int64_t>(word.size()))return {};
        return pilot_row(static_cast<unsigned>(n),fit.memory);
    },stop);
}

}
