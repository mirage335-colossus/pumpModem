#include "datapump/resampler.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>

// Pure kernel appraisal: no source generation, PCM, or process() invocation.
// The runner must bind this output to source/binary hashes. It is a response
// certificate, not a receiver sensitivity or real-time-throughput measurement.
int main() {
    using datapump::audio::Resampler;
    struct Converter {std::uint32_t input,output;bool adjustable;double low,high;bool target_grid;};
    constexpr std::array converters{
        Converter{48000,48000,true,0,.42*48000,true},
        Converter{48000,8000,false,0,.42*8000,true},
        Converter{8000,48000,false,0,.42*8000,true},
        Converter{384000,48000,false,300,18300,false}};
    const auto start=std::chrono::steady_clock::now();
    std::size_t assertions=0;
    const auto require=[&](bool condition,const char* detail) {
        if(!condition)throw std::runtime_error(detail);
        ++assertions;
    };
    try {
        std::cout<<std::setprecision(17)
            <<"canonical_source=src/resampler.cpp algorithm=stored_float_phase_response_v2_curvature"
            <<" compiler="<<__VERSION__<<" cplusplus="<<__cplusplus
            <<" long_double_digits="<<std::numeric_limits<long double>::digits
            <<" target_grid_hz=2 pcm_calls=0\n";
        for(const auto config:converters) {
            const auto case_start=std::chrono::steady_clock::now();
            Resampler converter(config.input,config.output,config.adjustable);
            const auto bound=converter.response_bound(config.low,config.high);
            require(bound.bounded,"canonical response was not bounded");
            require(std::isfinite(bound.l1_gain_bound) && bound.l1_gain_bound>=1,
                "invalid L1 kernel gain");
            require(std::isfinite(bound.ideal_error_bound) && bound.ideal_error_bound>=0,
                "invalid carrier error bound");
            require(std::isfinite(bound.frequency_lipschitz_per_hz) && bound.frequency_lipschitz_per_hz>0 &&
                std::isfinite(bound.frequency_curvature_per_hz2) && bound.frequency_curvature_per_hz2>0,
                "invalid global frequency derivative or curvature bound");
            require(std::isfinite(bound.absolute_lag_moment_seconds) && bound.absolute_lag_moment_seconds>0 &&
                bound.absolute_lag_moment_seconds<=bound.l1_gain_bound*bound.support_seconds,
                "absolute lag moment exceeds the gain and finite-support bound");
            require(bound.support_seconds==Resampler::source_support_seconds(config.input,config.output,config.adjustable),
                "response support disagrees with canonical finite-input support");
            require(bound.coefficient_terms>0 && bound.coefficient_terms<=1000000000,
                "response certificate exceeded its coefficient work bound");
            require(bound.phase_rows==257*bound.stages,"response did not account for all stored phase rows");
            require(std::isfinite(bound.frequency_grid_step_hz) &&
                (config.target_grid?bound.frequency_grid_step_hz<=std::nextafter(2.,3.):bound.frequency_grid_step_hz>2),
                "response grid did not honor its whole-converter work budget");
            require(bound.ideal_error_bound>=bound.frequency_grid_remainder+
                bound.phase_interpolation_remainder+bound.arithmetic_allowance,
                "response lost an analytic remainder");
            const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-case_start).count();
            std::cout<<"input_hz="<<config.input<<" output_hz="<<config.output
                <<" adjustable="<<config.adjustable<<" band_low_hz="<<config.low<<" band_high_hz="<<config.high
                <<" stages="<<bound.stages<<" taps_total="<<bound.filter_taps
                <<" phase_rows_total="<<bound.phase_rows<<" support_seconds="<<bound.support_seconds
                <<" K="<<bound.l1_gain_bound<<" e0="<<bound.ideal_error_bound
                <<" L_per_hz="<<bound.frequency_lipschitz_per_hz
                <<" absolute_lag_moment_seconds="<<bound.absolute_lag_moment_seconds
                <<" curvature_per_hz2="<<bound.frequency_curvature_per_hz2
                <<" frequency_remainder="<<bound.frequency_grid_remainder
                <<" phase_remainder="<<bound.phase_interpolation_remainder
                <<" arithmetic_allowance="<<bound.arithmetic_allowance
                <<" actual_grid_step_hz="<<bound.frequency_grid_step_hz
                <<" grid_points="<<bound.frequency_grid_points
                <<" coefficient_terms="<<bound.coefficient_terms<<" elapsed_seconds="<<elapsed
                <<" scope=actual_source_map_kernel_only reason=\""<<bound.reason<<"\"\n";
            std::cout.flush();
        }
        std::cout<<"passed_assertions="<<assertions<<" elapsed_seconds="
            <<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<"\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<"failed_after_assertions="<<assertions<<" error="<<error.what()<<"\n";
        return 1;
    }
}
