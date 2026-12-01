#include "fsk_active_quaternary_transition.hpp"

#include "fsk_active_terminal_probe.hpp"
#include "fsk_schedule.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace datapump::fast::fsk::active::calibration {
namespace {

constexpr unsigned memory=quaternary_transition_memory;
constexpr unsigned mesh_slots=quaternary_closing_pilot_slots;
constexpr unsigned training_end=mesh_slots-word_holdouts;
constexpr unsigned training_rows=training_end-memory;
constexpr unsigned rank=1+3*(memory+1);
constexpr auto epsilon=std::numeric_limits<long double>::epsilon();
constexpr auto infinity=std::numeric_limits<long double>::infinity();
using Row=std::array<int,rank>;
using Vector=std::array<long double,rank>;
using Matrix=std::array<Vector,rank>;

long double up(long double x) {return std::nextafter(x,infinity);}
double bound(long double x) {return std::nextafter(static_cast<double>(x),std::numeric_limits<double>::infinity());}

constexpr int phase(std::int64_t slot) {return slot%2?-1:1;}
constexpr unsigned product_column(unsigned lag) {return 3+3*lag;}

template<class Tone>
constexpr Row pilot_row(unsigned slot,Tone tone) {
    Row result{1};
    for(unsigned lag=0;lag<=memory;++lag) {
        const auto t=tone(slot-lag);
        const auto x=(t&1)?-1:1;
        const auto y=(t&2)?-1:1;
        result[1+3*lag]=x;
        result[2+3*lag]=y;
        result[product_column(lag)]=x*y;
    }
    return result;
}

constexpr unsigned closing_tone(unsigned slot) {
    return slot<public_word.size()?public_word[slot]:quaternary_closing_word[slot-public_word.size()];
}

constexpr unsigned regular_tone(unsigned slot) {return public_word[slot];}

Row marker_row(std::int64_t slot) {
    Row result{};
    for(unsigned lag=0;lag<=memory;++lag) {
        const auto emitted=slot-lag;
        if(emitted>=0&&emitted<static_cast<std::int64_t>(active_terminal_symbol_count))
            result[product_column(lag)]=terminal_probe_sign(static_cast<std::uint64_t>(emitted),4);
    }
    return result;
}

struct PilotFitGeometry {
    bool verified{};
    Matrix inverse{};
    std::array<std::array<long double,training_rows>,rank> weights{};
    long double defect{},inverse_error{},inverse_norm{};
};

PilotFitGeometry build_geometry() {
    PilotFitGeometry result;
    Matrix gram{};
    for(unsigned n=memory;n<training_end;++n) {
        const auto row=pilot_row(n,closing_tone);
        for(unsigned j=0;j<rank;++j)for(unsigned k=0;k<rank;++k)
            gram[j][k]+=row[j]*row[k];
    }
    auto system=gram;
    for(unsigned j=0;j<rank;++j)result.inverse[j][j]=1.L;
    for(unsigned j=0;j<rank;++j) {
        auto pivot=j;
        for(unsigned k=j+1;k<rank;++k)
            if(std::abs(system[k][j])>std::abs(system[pivot][j]))pivot=k;
        const auto divisor=system[pivot][j];
        if(!std::isfinite(divisor)||divisor==0.L)return {};
        std::swap(system[j],system[pivot]);
        std::swap(result.inverse[j],result.inverse[pivot]);
        for(unsigned k=0;k<rank;++k) {
            system[j][k]/=divisor;
            result.inverse[j][k]/=divisor;
        }
        for(unsigned i=0;i<rank;++i)if(i!=j) {
            const auto multiplier=system[i][j];
            for(unsigned k=0;k<rank;++k) {
                system[i][k]-=multiplier*system[j][k];
                result.inverse[i][k]-=multiplier*result.inverse[j][k];
            }
        }
    }
    // The Gram entries are exact integers. Independently check the
    // approximate inverse with an outward infinity-norm defect bound.
    // If E=I-G*B and ||E||<1, G^-1=B*(I-E)^-1.
    constexpr auto arithmetic=8*epsilon*(rank+1);
    for(unsigned i=0;i<rank;++i) {
        long double defect=0.L,norm=0.L;
        for(unsigned j=0;j<rank;++j) {
            long double x=0.L,absolute=0.L;
            for(unsigned k=0;k<rank;++k) {
                const auto term=gram[i][k]*result.inverse[k][j];
                x+=term;
                absolute+=std::abs(term);
            }
            defect+=std::abs((i==j?1.L:0.L)-x)+arithmetic*(1.L+absolute);
            norm+=std::abs(result.inverse[i][j]);
        }
        result.defect=std::max(result.defect,up(defect*(1+arithmetic)));
        result.inverse_norm=std::max(result.inverse_norm,up(norm*(1+arithmetic)));
    }
    if(!(result.defect<1.L)||!std::isfinite(result.inverse_norm))return {};
    result.inverse_error=up(result.inverse_norm*result.defect/(1.L-result.defect)*(1+arithmetic));
    for(unsigned n=memory;n<training_end;++n) {
        const auto row=pilot_row(n,closing_tone);
        for(unsigned j=0;j<rank;++j)for(unsigned k=0;k<rank;++k)
            result.weights[j][n-memory]+=result.inverse[j][k]*row[k];
    }
    result.verified=true;
    return result;
}

const PilotFitGeometry& pilot_geometry() {
    static const auto geometry=build_geometry();
    return geometry;
}

double factor(const PilotFitGeometry& geometry,const Row& row,long double scale=1.L) {
    long double power=0.L,absolute=0.L,count=0.L;
    for(unsigned j=0;j<rank;++j) {
        count+=std::abs(row[j]);
        for(unsigned k=0;k<rank;++k) {
            const auto term=row[j]*geometry.inverse[j][k]*row[k];
            power+=term;
            absolute+=std::abs(term);
        }
    }
    const auto upper=up(power+count*geometry.inverse_error+
        8*epsilon*(rank*rank+1)*absolute);
    return bound(scale*std::sqrt(std::max(0.L,upper)));
}

template<class Fetch>
std::optional<double> interpolate(long double t,Fetch&& fetch) {
    if(!std::isfinite(t)||std::abs(t)>0x1p55L)return {};
    const auto base=static_cast<std::int64_t>(std::floor(t));
    const auto frac=t-base;
    if(frac==0.L)return fetch(base);
    // On 0 <= t < 1, the exact sum of the absolute Lagrange weights is
    // 1 + 11*s/6 + 17*s^2/36 + s^3/36 with s=t(1-t). The two central
    // weights are individually <=1 and sum to at least 1. Every
    // noncentral weight is thus also below 1.
    constexpr std::array barycentric{-1,7,-21,35,-35,21,-7,1};
    long double sum=0.L,normalization=0.L;
    for(int j=-3;j<=4;++j) {
        const auto sample=fetch(base+j);
        if(!sample)return {};
        const auto weight=barycentric[j+3]/(frac-j);
        sum+=weight*(*sample);
        normalization+=weight;
    }
    const auto result=static_cast<double>(sum/normalization);
    return std::isfinite(result)?std::optional(result):std::nullopt;
}

double residual(const QuaternaryTransitionFit& fit,const Row& row,std::span<const double> measured) {
    long double energy=0.L;
    const auto width=fit.samples_per_slot;
    for(unsigned k=0;k<width;++k) {
        long double value=0.L;
        for(unsigned j=0;j<rank;++j)value+=row[j]*fit.coefficients[j*width+k];
        const auto error=value-measured[k];
        energy+=error*error;
    }
    return bound(up(std::sqrt(energy)*(1+8*epsilon*(width+1))));
}

template<class Select>
bool predict(const QuaternaryTransitionFit& fit,std::span<float> output,std::uint64_t first,
    double scale,Select&& select,std::stop_token stop) {
    const auto width=static_cast<std::int64_t>(fit.samples_per_slot);
    if(width<=0||fit.coefficients.size()!=static_cast<std::size_t>(width)*rank||
       !(fit.grid.samples_per_symbol>0.L)||first>0x1p55L||stop.stop_requested())return false;
    struct Sample {
        std::int64_t index=std::numeric_limits<std::int64_t>::min();
        double value{};
    };
    std::array<Sample,8> history;
    auto row_slot=std::numeric_limits<std::int64_t>::min();
    Row row{};
    const auto fetch=[&](std::int64_t tick)->std::optional<double> {
        auto& cached=history[static_cast<std::uint64_t>(tick)%history.size()];
        if(cached.index==tick)return cached.value;
        auto n=tick/width,k=tick%width;
        if(k<0) {k+=width;--n;}
        if(n!=row_slot) {
            const auto selected=select(n);
            if(!selected)return {};
            row=*selected;
            row_slot=n;
        }
        double value=0.;
        for(unsigned j=0;j<rank;++j)value+=row[j]*fit.coefficients[j*width+k];
        cached={tick,phase(n)*scale*value};
        return cached.value;
    };
    for(std::size_t i=0;i<output.size();++i) {
        if((i&1023u)==0&&stop.stop_requested())return false;
        const auto t=(static_cast<long double>(first)+i-fit.grid.first_pilot_tick)*width/fit.grid.samples_per_symbol;
        const auto value=interpolate(t,fetch);
        if(!value)return false;
        output[i]=static_cast<float>(*value);
        if(!std::isfinite(output[i]))return false;
    }
    return !stop.stop_requested();
}

} // namespace

std::optional<QuaternaryTransitionFit> fit_quaternary_transition(std::span<const float> pcm,std::uint64_t pcm_first,
    BinaryCalibrationGrid grid,std::stop_token stop) {
    if(grid.sample_rate<44100||grid.sample_rate>192000||!std::isfinite(grid.first_pilot_tick)||
       pcm_first>0x1p55L||stop.stop_requested())return {};
    const long double nominal=static_cast<long double>(grid.sample_rate)*symbol_period_numerator/symbol_period_denominator;
    if(!(std::abs(grid.samples_per_symbol-nominal)<=.002L*nominal))return {};
    const auto width=static_cast<unsigned>(std::llround(nominal));
    const auto& geometry=pilot_geometry();
    if(!geometry.verified)return {};
    const auto capture=[&](std::int64_t i)->std::optional<double> {
        if(i<0||static_cast<std::uint64_t>(i)>=pcm.size()||!std::isfinite(pcm[i]))return {};
        return pcm[i];
    };
    std::vector<double> observations((mesh_slots-memory)*width);
    double peak=0.;
    for(unsigned n=memory;n<mesh_slots;++n) {
        if(stop.stop_requested())return {};
        for(unsigned k=0;k<width;++k) {
            const auto t=(grid.first_pilot_tick-pcm_first)+(n+static_cast<long double>(k)/width)*grid.samples_per_symbol;
            const auto value=interpolate(t,capture);
            if(!value)return {};
            observations[(n-memory)*width+k]=phase(n)*(*value);
            if(n<training_end)peak=std::max(peak,std::abs(*value));
        }
    }
    QuaternaryTransitionFit result;
    result.grid=grid;
    result.samples_per_slot=width;
    result.fitted_slots=training_rows;
    result.normal_inverse_defect_upper=bound(geometry.defect);
    result.coefficients.resize(rank*width);
    for(unsigned j=0;j<rank;++j) {
        if(stop.stop_requested())return {};
        for(unsigned k=0;k<width;++k) {
            long double value=0.L;
            for(unsigned n=0;n<training_rows;++n)value+=geometry.weights[j][n]*observations[n*width+k];
            result.coefficients[j*width+k]=static_cast<double>(value);
        }
    }
    const auto arithmetic=128*std::numeric_limits<double>::epsilon()*rank;
    result.fit_prediction_roundoff_l2_upper=bound(2.L*rank*training_rows*peak*std::sqrt(static_cast<long double>(width))*
        (geometry.inverse_error+arithmetic*geometry.inverse_norm));
    long double energy=0.L;
    for(unsigned n=memory;n<mesh_slots;++n) {
        if(stop.stop_requested())return {};
        const auto row=pilot_row(n,closing_tone);
        const auto values=std::span(observations).subspan((n-memory)*width,width);
        const auto error=residual(result,row,values);
        if(n<training_end)energy+=static_cast<long double>(error)*error;
        else {
            result.holdout_residual_l2[n-training_end]=error;
            result.holdout_prediction_factors[n-training_end]=factor(geometry,row);
        }
    }
    result.training_residual_l2=bound(up(std::sqrt(energy)*(1+8*epsilon*(training_rows+1))));
    for(unsigned n=memory;n<public_word.size();++n)
        result.legal_prediction_factor=std::max(result.legal_prediction_factor,factor(geometry,pilot_row(n,regular_tone)));
    for(unsigned n=0;n<active_terminal_symbol_count+memory;++n)
        result.signed_prediction_factor=std::max(result.signed_prediction_factor,
            factor(geometry,marker_row(n),4.L*terminal_probe_gain(4)));
    return stop.stop_requested()?std::nullopt:std::optional(std::move(result));
}

bool predict_quaternary_marker(const QuaternaryTransitionFit& fit,std::span<float> output,std::uint64_t first,
    std::int64_t first_terminal_slot,std::stop_token stop) {
    if(first_terminal_slot<0||first_terminal_slot>0x1p55L)return false;
    return predict(fit,output,first,4.*terminal_probe_gain(4),[&](auto n)->std::optional<Row> {
        return marker_row(n-first_terminal_slot);
    },stop);
}

bool predict_quaternary_public(const QuaternaryTransitionFit& fit,std::span<float> output,std::uint64_t first,
    std::stop_token stop) {
    return predict(fit,output,first,1.,[](auto n)->std::optional<Row> {
        if(n<memory||n>=mesh_slots)return {};
        return pilot_row(static_cast<unsigned>(n),closing_tone);
    },stop);
}

bool predict_quaternary_guard(const QuaternaryTransitionFit& fit,std::span<float> output,std::uint64_t first,
    std::int64_t guard_relative_slot,std::stop_token stop) {
    if(guard_relative_slot<0||guard_relative_slot>0x1p55L)return false;
    return predict(fit,output,first,1.,[&](auto n)->std::optional<Row> {
        const auto slot=n-guard_relative_slot;
        if(slot<memory||slot>=static_cast<std::int64_t>(public_word.size()))return {};
        return pilot_row(static_cast<unsigned>(slot),regular_tone);
    },stop);
}

} // namespace datapump::fast::fsk::active::calibration
