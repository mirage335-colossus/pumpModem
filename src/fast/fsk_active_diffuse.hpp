#pragma once

#include "fsk_active_acquisition.hpp"
#include "fsk_active_data.hpp"
#include "fsk_active_word.hpp"

#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <type_traits>

namespace datapump::fast::fsk::active {

// The central half-symbol leaves eight milliseconds of transition guard
// at 2 kHz. Both detectors use the same Gaussian envelope covariance,
// with width defined as twice the Doppler spectrum's standard deviation.
inline constexpr auto diffuse_tone_core=data_samples_per_symbol/2;

template<class Value>
class DiffuseToneFactor {
public:
    std::optional<double> factor(double width_hz,double ridge,double rival_spacing_hz=0.) {
        constexpr auto complex=std::is_same_v<Value,Sample>;
        const auto decay=std::numbers::pi*width_hz/acquisition_analysis_rate;
        const auto step=2.*std::numbers::pi*rival_spacing_hz/acquisition_analysis_rate;
        std::array<Value,diffuse_tone_core> covariance{};
        for(std::size_t lag=0;lag<covariance.size();++lag) {
            const auto t=lag*decay;
            const auto power=std::exp(-.5*t*t);
            covariance[lag]=power;
            if constexpr(complex)covariance[lag]+=std::polar(power,step*lag);
        }
        double log_determinant=0.;
        for(std::size_t i=0;i<lower_.size();++i)for(std::size_t j=0;j<=i;++j) {
            auto value=covariance[i-j];
            if(i==j)value+=ridge;
            for(std::size_t k=0;k<j;++k) {
                if constexpr(complex)value-=lower_[i][k]*std::conj(lower_[j][k]);
                else value-=lower_[i][k]*lower_[j][k];
            }
            if(i==j) {
                const auto diagonal=std::real(value);
                if(!(diagonal>0.)||!std::isfinite(diagonal))return {};
                lower_[i][j]=std::sqrt(diagonal);
                log_determinant+=std::log(diagonal);
            } else lower_[i][j]=value/std::real(lower_[j][j]);
        }
        return log_determinant;
    }

    double energy(std::span<const Sample> observations,
                  const std::array<Sample,diffuse_tone_core>& derotation,bool conjugate=false) const {
        std::array<Sample,diffuse_tone_core> whitened{};
        double result=0.;
        for(std::size_t i=0;i<whitened.size();++i) {
            auto value=derotation[i]*observations[i];
            for(std::size_t j=0;j<i;++j) {
                if constexpr(std::is_same_v<Value,Sample>)
                    value-=(conjugate?std::conj(lower_[i][j]):lower_[i][j])*whitened[j];
                else value-=lower_[i][j]*whitened[j];
            }
            whitened[i]=value/std::real(lower_[i][i]);
            result+=std::norm(whitened[i]);
        }
        return result;
    }

private:
    std::array<std::array<Value,diffuse_tone_core>,diffuse_tone_core> lower_;
};

} // namespace datapump::fast::fsk::active
