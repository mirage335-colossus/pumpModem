#include "datapump/resampler.hpp"
#include "datapump/audio.hpp"
#include "audio_rates.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>

namespace datapump::audio {
namespace {
void validate_rates(std::uint32_t input, std::uint32_t output) {
    if(input<64 || input>120000000 || output<64 || output>120000000)
        throw Error("resampler rate must be 64..120000000 Hz");
}
std::uint32_t intermediate_rate(std::uint32_t input, std::uint32_t output) {
    auto rate=output;
    while(static_cast<std::uint64_t>(rate)*4<input)rate*=4;
    return rate;
}
std::size_t filter_radius(std::uint32_t input, std::uint32_t output, ResamplingBand band) {
    const double ratio=std::min(1.,static_cast<double>(output)/input);
    const auto radius=band==ResamplingBand::wide_audio?96:48;
    return static_cast<std::size_t>(std::ceil(radius/ratio));
}
// The response certificate does not rely on a platform libm error claim.
// Its angles have magnitude <= pi. The 48-term exponential Taylor remainder
// is < 1e-35; the explicit roundoff allowance below also covers evaluation,
// pi/angle formation, recurrent phasors, dot products and final conversions.
using ResponseReal=long double;
using ResponseComplex=std::complex<ResponseReal>;
ResponseComplex response_unit_phasor(ResponseReal angle) {
    ResponseComplex term(1,0),sum(1,0);
    for(unsigned n=1;n<48;++n) {
        term*=ResponseComplex(0,angle/static_cast<ResponseReal>(n));
        sum+=term;
    }
    return sum;
}
double response_upper(ResponseReal value) {
    return std::nextafter(static_cast<double>(value),std::numeric_limits<double>::infinity());
}
}
Resampler::Resampler(std::uint32_t input_rate,std::uint32_t output_rate,bool adjustable,ResamplingBand band)
    :input_rate_(input_rate),output_rate_(output_rate),band_(band),adjustable_(adjustable),capture_nominal_unshifted_(!adjustable) {
    validate_rates(input_rate,output_rate);
    if(input_rate==output_rate && !adjustable_)return;
    const auto intermediate=intermediate_rate(input_rate,output_rate);
    if(intermediate!=output_rate) {
        first_stage_=std::make_unique<Resampler>(input_rate,intermediate,false,band);
        last_stage_=std::make_unique<Resampler>(intermediate,output_rate,adjustable_,band);
        intermediate_.resize(256);
        return;
    }
    const double ratio=std::min(1.,static_cast<double>(output_rate)/input_rate);
    radius_=filter_radius(input_rate,output_rate,band);
    taps_=radius_*2+1;
    ring_.resize(taps_+2);
    coefficients_.resize((phases+1)*taps_);
    constexpr double pi=std::numbers::pi;
    // Move the transition toward Nyquist with longer filter support.
    // At 44.1 kHz the declared band ends at 19.845 kHz, below the
    // transition, with anti-alias rejection above 22.05 kHz.
    const double cutoff=(band==ResamplingBand::wide_audio?.475:.46)*ratio;
    for(unsigned phase=0;phase<=phases;++phase) {
        const double fraction=static_cast<double>(phase)/phases;
        double sum=0;
        for(std::size_t tap=0;tap<taps_;++tap) {
            const double distance=static_cast<double>(tap)-static_cast<double>(radius_)-fraction;
            const double window_position=distance/static_cast<double>(radius_);
            const double window=std::abs(window_position)>=1?0:.42+.5*std::cos(pi*window_position)+.08*std::cos(2*pi*window_position);
            const double value=std::abs(distance)<1e-12?2*cutoff:std::sin(2*pi*cutoff*distance)/(pi*distance);
            coefficients_[phase*taps_+tap]=static_cast<float>(value*window);
            sum+=value*window;
        }
        for(std::size_t tap=0;tap<taps_;++tap)
            coefficients_[phase*taps_+tap]=static_cast<float>(coefficients_[phase*taps_+tap]/sum);
    }
}
double Resampler::source_support_seconds(std::uint32_t input, std::uint32_t output, bool adjustable,
    ResamplingBand band) {
    validate_rates(input,output);
    if(input==output && !adjustable)return 0;
    const auto intermediate=intermediate_rate(input,output);
    if(intermediate!=output)
        return source_support_seconds(input,intermediate,false,band)+source_support_seconds(intermediate,output,adjustable,band);
    // The integer index can be one sample earlier than the fractional time.
    return static_cast<double>(filter_radius(input,output,band)+1)/input;
}
std::uint64_t native_roundtrip_filter_halo_samples(std::uint32_t logical_rate,
    std::uint32_t minimum_hardware_rate,ResamplingBand band) {
    return native_roundtrip_filter_halo_samples(logical_rate,minimum_hardware_rate,minimum_hardware_rate,band);
}
std::uint64_t native_roundtrip_filter_halo_samples(std::uint32_t logical_rate,
    std::uint32_t tx_minimum_hardware_rate,std::uint32_t rx_minimum_hardware_rate,ResamplingBand band) {
    double playback=0, capture=0;
    for(const auto hardware:detail::rate_candidates(logical_rate,tx_minimum_hardware_rate))
        playback=std::max(playback,Resampler::source_support_seconds(logical_rate,hardware,true,band));
    for(const auto hardware:detail::rate_candidates(logical_rate,rx_minimum_hardware_rate))
        capture=std::max(capture,Resampler::source_support_seconds(hardware,logical_rate,true,band));
    // Both corrected sample clocks can stretch the support relative to the
    // logical calendar. Device and analog response are outside this bound.
    const auto minimum_scale=1-Resampler::maximum_rate_correction;
    return static_cast<std::uint64_t>(std::ceil(logical_rate*(playback+capture)/(minimum_scale*minimum_scale)));
}
void Resampler::set_rate_correction(double correction,double slew) {
    if(!adjustable_ || !std::isfinite(correction) || std::abs(correction)>maximum_rate_correction ||
       !std::isfinite(slew) || slew<=0 || slew>.001)
        throw Error("invalid continuous resampler rate correction");
    if(last_stage_) {last_stage_->set_rate_correction(correction,slew);return;}
    target_correction_=correction;correction_step_=slew/output_rate_;
}
void Resampler::initialize_timing(double fraction,double correction) {
    if(!adjustable_ || started_ || !std::isfinite(fraction) || fraction<0 || fraction>=1 ||
       !std::isfinite(correction) || std::abs(correction)>maximum_rate_correction)
        throw Error("invalid initial resampler timing");
    if(last_stage_) {
        // Both stages preserve time zero. Express the original fractional
        // sample in the final stage's input clock without moving either history.
        last_stage_->initialize_timing(fraction*last_stage_->input_rate_/input_rate_,correction);
        return;
    }
    fraction_=fraction;correction_=target_correction_=correction;correction_roundoff_=0;
}
long double Resampler::source_seconds() const noexcept {
    if(last_stage_)return last_stage_->source_seconds();
    return (static_cast<long double>(source_)+(adjustable_?fraction_:
        static_cast<long double>(remainder_)/output_rate_))/input_rate_;
}
double Resampler::rate_correction() const noexcept {
    return last_stage_?last_stage_->rate_correction():correction_;
}
void Resampler::observe_affine_timing(long double origin,double initial_rate) {
    if(last_stage_){last_stage_->observe_affine_timing(origin,initial_rate);return;}
    if(started_ || observe_timing_ || !std::isfinite(origin) || !std::isfinite(initial_rate))
        throw Error("cannot replace the original resampler timing reference");
    observe_timing_=true;timing_origin_=origin;timing_rate_=initial_rate;begin_timing_block();
}
void Resampler::begin_timing_block() {
    if(last_stage_){last_stage_->begin_timing_block();return;}
    timing_min_=timing_max_=std::fma(-(1.L+timing_rate_),static_cast<long double>(produced_)/output_rate_,source_seconds()-timing_origin_);
}
Resampler::TimingBlock Resampler::timing_block() const noexcept {
    return last_stage_?last_stage_->timing_block():TimingBlock{produced_,timing_min_,timing_max_};
}
double Resampler::source_lookahead_seconds() const noexcept {
    return first_stage_?first_stage_->source_lookahead_seconds()+last_stage_->source_lookahead_seconds()+
        static_cast<double>(intermediate_.size())/last_stage_->input_rate_:static_cast<double>(radius_+2)/input_rate_;
}
std::uint64_t Resampler::final_count() const {
    // Quotient/remainder avoids multiplying a long-running input counter.
    const auto whole=received_/input_rate_;
    if(whole>std::numeric_limits<std::uint64_t>::max()/output_rate_)
        throw Error("resampler duration exceeds counter range");
    const auto tail=((received_%input_rate_)*output_rate_+input_rate_-1)/input_rate_;
    if(whole*output_rate_>std::numeric_limits<std::uint64_t>::max()-tail)
        throw Error("resampler duration exceeds counter range");
    return whole*output_rate_+tail;
}
bool Resampler::finished() const noexcept {
    if(last_stage_)return last_stage_->finished();
    if(!ending_)return false;
    // source_ is the timestamp of the next output in input sample units.
    return source_>=received_;
}
std::size_t Resampler::workspace_bytes() const noexcept {
    return sizeof(*this)+(ring_.capacity()+coefficients_.capacity()+intermediate_.capacity())*sizeof(float)+
        (first_stage_?first_stage_->workspace_bytes()+last_stage_->workspace_bytes():0);
}
Resampler::Progress Resampler::process_stages(std::span<const float> input,std::span<float> output,bool end) {
    Progress progress;
    while(progress.produced<output.size() && !last_stage_->finished()) {
        const auto converted=last_stage_->process(
            std::span<const float>(intermediate_.data()+intermediate_position_,intermediate_count_-intermediate_position_),
            output.subspan(progress.produced),first_stage_->finished());
        intermediate_position_+=converted.consumed;
        progress.produced+=converted.produced;
        if(converted.consumed || converted.produced)continue;
        if(intermediate_position_!=intermediate_count_)
            throw Error("resampler stage buffer invariant failed");
        const auto filled=first_stage_->process(input.subspan(progress.consumed),intermediate_,end);
        progress.consumed+=filled.consumed;
        intermediate_position_=0;intermediate_count_=filled.produced;
        if(!filled.consumed && !filled.produced && !first_stage_->finished())break;
    }
    if(end && progress.consumed==input.size())ending_=true;
    return progress;
}
double Resampler::passband_hz() const noexcept {
    const auto fraction=band_==ResamplingBand::wide_audio?wide_audio_passband_fraction:.42;
    return (input_rate_==output_rate_ && !adjustable_?.5:fraction)*std::min(input_rate_,output_rate_);
}
Resampler::ResponseBound Resampler::response_bound(double low_hz,double high_hz,double target_grid_step_hz) const {
    ResponseBound result;
    if(!std::isfinite(low_hz) || !std::isfinite(high_hz) || low_hz>high_hz ||
       std::max(std::abs(low_hz),std::abs(high_hz))>.5*std::min(input_rate_,output_rate_)) {
        result.reason="frequency interval must be finite, ordered and inside both Nyquist limits";
        return result;
    }
    if(!std::isfinite(target_grid_step_hz)||target_grid_step_hz<2.) {
        result.reason="response grid step must be finite and at least 2 Hz";
        return result;
    }
    constexpr std::uint64_t work_limit=1000000000;
    const auto width=static_cast<ResponseReal>(high_hz)-low_hz;
    const auto target_segments=static_cast<std::uint64_t>(std::ceil(width/target_grid_step_hz));
    const auto cost=[&](const auto& self,const Resampler& converter)->std::uint64_t {
        if(converter.output_gain_ || converter.output_transform_)return work_limit+1;
        if(converter.first_stage_) {
            const auto first=self(self,*converter.first_stage_);
            const auto last=self(self,*converter.last_stage_);
            return first>work_limit || last>work_limit || first>work_limit-last?work_limit+1:first+last;
        }
        if(!converter.taps_)return 0;
        return static_cast<std::uint64_t>(phases+1)*converter.taps_;
    };
    const auto terms_per_point=cost(cost,*this);
    if(terms_per_point>work_limit || (width>0 && terms_per_point>work_limit/2)) {
        result.reason="output callback or response-certificate work limit prevents a bound";
        return result;
    }
    // All stages use this same grid. Choosing separate stage grids could make
    // the sum exceed the whole-converter work budget even when each stage fits.
    const auto maximum_segments=terms_per_point?work_limit/terms_per_point-1:target_segments;
    return response_bound_grid(low_hz,high_hz,std::min(target_segments,maximum_segments));
}
Resampler::ResponseBound Resampler::response_bound_grid(double low_hz,double high_hz,std::uint64_t segments) const {
    ResponseBound result;
    const auto width=static_cast<ResponseReal>(high_hz)-low_hz;
    const auto points=segments+1;
    result.support_seconds=source_support_seconds(input_rate_,output_rate_,adjustable_,band_);
    if(first_stage_) {
        const auto first=first_stage_->response_bound_grid(low_hz,high_hz,segments);
        const auto last=last_stage_->response_bound_grid(low_hz,high_hz,segments);
        if(!first.bounded || !last.bounded) {
            result.reason="unbounded stage: "+(!first.bounded?first.reason:last.reason);
            return result;
        }
        // The first stage is fixed-rate. Its ideal tone is at the intermediate
        // clock, even when the last stage has an affine source-time mapping.
        // Actual phase sequences need not factor into two scalar responses:
        // telescope the interpolation error through the last stage's L1 gain.
        const ResponseReal k1=first.l1_gain_bound,k2=last.l1_gain_bound;
        result.l1_gain_bound=response_upper(k1*k2);
        result.ideal_error_bound=response_upper(k2*first.ideal_error_bound+last.ideal_error_bound);
        result.absolute_lag_moment_seconds=response_upper(
            k2*first.absolute_lag_moment_seconds+k1*last.absolute_lag_moment_seconds);
        result.frequency_lipschitz_per_hz=response_upper(
            k2*first.frequency_lipschitz_per_hz+k1*last.frequency_lipschitz_per_hz);
        result.frequency_curvature_per_hz2=response_upper(
            k2*first.frequency_curvature_per_hz2+
            2*static_cast<ResponseReal>(first.frequency_lipschitz_per_hz)*last.frequency_lipschitz_per_hz+
            k1*last.frequency_curvature_per_hz2);
        result.frequency_grid_step_hz=std::max(first.frequency_grid_step_hz,last.frequency_grid_step_hz);
        result.frequency_grid_remainder=response_upper(k2*first.frequency_grid_remainder+last.frequency_grid_remainder);
        result.phase_interpolation_remainder=response_upper(k2*first.phase_interpolation_remainder+last.phase_interpolation_remainder);
        result.arithmetic_allowance=response_upper(k2*first.arithmetic_allowance+last.arithmetic_allowance);
        result.coefficient_terms=first.coefficient_terms+last.coefficient_terms;
        result.frequency_grid_points=first.frequency_grid_points+last.frequency_grid_points;
        result.filter_taps=first.filter_taps+last.filter_taps;
        result.phase_rows=first.phase_rows+last.phase_rows;
        result.stages=first.stages+last.stages;
        result.bounded=true;
        result.reason="uniform kernel bound relative to actual source map; cascaded L1 telescoping";
        return result;
    }
    if(!taps_) {
        result.bounded=true;
        result.reason="exact identity kernel";
        return result;
    }
    constexpr ResponseReal pi=std::numbers::pi_v<ResponseReal>;
    constexpr auto eps=std::numeric_limits<ResponseReal>::epsilon();
    ResponseReal gain=0,moment=0,second_moment=0;
    for(unsigned phase=0;phase<=phases;++phase) {
        ResponseReal row_gain=0,row_moment=0,row_second_moment=0;
        const auto fraction=static_cast<ResponseReal>(phase)/phases;
        for(std::size_t tap=0;tap<taps_;++tap) {
            const auto coefficient=std::abs(static_cast<ResponseReal>(coefficients_[phase*taps_+tap]));
            const auto distance=std::abs(static_cast<ResponseReal>(tap)-radius_-fraction);
            row_gain+=coefficient;
            row_moment+=coefficient*distance;
            row_second_moment+=coefficient*distance*distance;
        }
        gain=std::max(gain,row_gain);
        moment=std::max(moment,row_moment);
        second_moment=std::max(second_moment,row_second_moment);
    }
    // interpolate() computes (b-a) in float, then the blend in double.
    // Charge subtraction at every tap, including subnormal absolute error;
    // double multiply/add rounding is covered by the larger numeric allowance.
    const auto blend_error=2*std::numeric_limits<float>::epsilon()*gain+
        64*std::numeric_limits<double>::epsilon()*static_cast<ResponseReal>(taps_)*(gain+1)+
        static_cast<ResponseReal>(taps_)*std::numeric_limits<float>::denorm_min();
    // Each computed phasor uses < 48 complex Taylor steps, at most 3*radius
    // tap-root products and 256 phase-root products. Taylor partial sums are
    // bounded by exp(pi)<24. 65536*(4*radius+4*phases+256) real-rounding units
    // exceeds those operation/error propagation counts, including the dot
    // product and moment sums (taps=2*radius+1). eps is twice unit roundoff.
    // This allowance is deliberately larger than the derived first-order bound;
    // the largest admitted radius is 384, keeping the higher-order factor <2
    // on every supported double-or-better long-double implementation.
    const auto numeric_error=65536*eps*(4*static_cast<ResponseReal>(radius_)+4*phases+256)*(gain+1)+1e-30L;
    const auto kernel_gain=gain+blend_error+numeric_error;
    const auto first_moment=moment+gain/phases+(blend_error+numeric_error)*(radius_+1);
    const auto lipschitz=2*pi/input_rate_*first_moment;
    // A blended tap is at most 1/phases farther from either endpoint's
    // source coordinate. Expand (|d|+1/phases)^2 and use the endpoint
    // absolute moments; the last term covers coefficient arithmetic.
    const auto second_moment_bound=second_moment+2*moment/phases+gain/(phases*phases)+
        (blend_error+numeric_error)*(radius_+1)*(radius_+1);
    const auto radians_per_hz=2*pi/input_rate_;
    const auto curvature=radians_per_hz*radians_per_hz*second_moment_bound;
    const auto grid_step=segments?width/segments:ResponseReal(0);
    // Complex chord interpolation has error <= sup|G''|*step^2/8.
    // Convexity bounds the interpolated endpoint error by the larger endpoint
    // norm. Keep the first derivative above for arbitrary spectral offsets.
    const auto grid_remainder=curvature*grid_step*grid_step/8;
    const auto maximum_omega=2*pi/input_rate_*std::max(std::abs(low_hz),std::abs(high_hz));
    // Interpolate the endpoint errors in the UNNORMALIZED response, then
    // subtract the ideal phase. The ideal exponential's chord error is at
    // most omega^2/(8*phases^2); it does not require an assumed flat kernel.
    const auto phase_remainder=maximum_omega*maximum_omega/(8*phases*phases);
    ResponseReal sampled_error=0;
    std::vector<ResponseComplex> tap_phasors(taps_);
    for(std::uint64_t point=0;point<points;++point) {
        const auto frequency=static_cast<ResponseReal>(low_hz)+(segments?width*point/segments:0);
        const auto omega=2*pi*frequency/input_rate_;
        const auto tap_step=response_unit_phasor(omega);
        ResponseComplex value(1,0);
        for(std::size_t tap=0;tap<radius_;++tap)value*=std::conj(tap_step);
        for(std::size_t tap=0;tap<taps_;++tap) {
            tap_phasors[tap]=value;
            value*=tap_step;
        }
        const auto phase_step=response_unit_phasor(-omega/phases);
        ResponseComplex phase_factor(1,0);
        for(unsigned phase=0;phase<=phases;++phase) {
            ResponseComplex sum(0,0);
            for(std::size_t tap=0;tap<taps_;++tap)
                sum+=static_cast<ResponseReal>(coefficients_[phase*taps_+tap])*tap_phasors[tap];
            const auto error=phase_factor*sum-ResponseComplex(1,0);
            // The complex 1-norm bounds magnitude without a libm sqrt claim.
            sampled_error=std::max(sampled_error,std::abs(error.real())+std::abs(error.imag()));
            phase_factor*=phase_step;
        }
    }
    result.l1_gain_bound=response_upper(kernel_gain);
    result.ideal_error_bound=response_upper(sampled_error+grid_remainder+phase_remainder+blend_error+numeric_error);
    result.absolute_lag_moment_seconds=response_upper(first_moment/input_rate_);
    result.frequency_lipschitz_per_hz=response_upper(lipschitz);
    result.frequency_curvature_per_hz2=response_upper(curvature);
    result.frequency_grid_step_hz=response_upper(grid_step);
    result.frequency_grid_remainder=response_upper(grid_remainder);
    result.phase_interpolation_remainder=response_upper(phase_remainder);
    result.arithmetic_allowance=response_upper(blend_error+numeric_error);
    result.coefficient_terms=points*(phases+1)*taps_;
    result.frequency_grid_points=points;
    result.filter_taps=taps_;
    result.phase_rows=phases+1;
    result.stages=1;
    result.bounded=true;
    result.reason="uniform kernel bound relative to actual source map; bounded-work grid plus analytic remainders";
    return result;
}
float Resampler::interpolate() const {
    const double phase_position=(adjustable_?fraction_:static_cast<double>(remainder_)/output_rate_)*phases;
    const auto phase=static_cast<unsigned>(phase_position);
    const double blend=phase_position-phase;
    double value=0;
    for(std::size_t tap=0;tap<taps_;++tap) {
        // Negative input times and the final FIR tail are zero extended.
        if(tap<radius_ && source_<radius_-tap)continue;
        if(tap>=radius_ && source_>std::numeric_limits<std::uint64_t>::max()-(tap-radius_))continue;
        const auto index=tap>=radius_?source_+(tap-radius_):source_-(radius_-tap);
        if(index<first_ || index>=received_)continue;
        const auto offset=static_cast<std::size_t>(index-first_);
        if(offset>=size_)throw Error("resampler history invariant failed");
        const auto a=coefficients_[phase*taps_+tap];
        const auto b=coefficients_[(phase+1)*taps_+tap];
        value+=ring_[(head_+offset)%ring_.size()]*(a+(b-a)*blend);
    }
    return static_cast<float>(value);
}
void Resampler::discard_history() {
    const auto keep=source_>radius_?source_-radius_:0;
    const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(size_,keep>first_?keep-first_:0));
    head_=(head_+count)%ring_.size();size_-=count;first_+=count;
}
void Resampler::set_output_gain(std::function<double(long double)> gain) {
    if(started_)throw Error("resampler output envelope must be set before processing");
    if(gain)capture_nominal_unshifted_=false;
    if(last_stage_)last_stage_->set_output_gain(std::move(gain));
    else output_gain_=std::move(gain);
}
void Resampler::set_output_transform(std::function<float(float,long double,std::uint32_t)> transform) {
    if(started_)throw Error("resampler output transform must be set before processing");
    if(transform)capture_nominal_unshifted_=false;
    if(last_stage_)last_stage_->set_output_transform(std::move(transform));
    else output_transform_=std::move(transform);
}
CaptureTransportRecipe Resampler::capture_transport()const noexcept {
    if(!capture_nominal_unshifted_ || adjustable_ || output_gain_ || output_transform_ ||
       (band_!=ResamplingBand::standard && input_rate_!=output_rate_) ||
       (first_stage_&&first_stage_->capture_transport().kind!=CaptureTransportKind::fixed_nominal_audio) ||
       (last_stage_&&last_stage_->capture_transport().kind!=CaptureTransportKind::fixed_nominal_audio))return {};
    return {CaptureTransportKind::fixed_nominal_audio,input_rate_,output_rate_,0,0};
}
Resampler::Progress Resampler::process(std::span<const float> input,std::span<float> output,bool end) {
    if(ending_ && !input.empty())throw Error("cannot append to a finished resampler");
    started_=true;
    if(first_stage_)return process_stages(input,output,end);
    Progress progress;
    if(input_rate_==output_rate_ && !adjustable_) {
        const auto count=std::min(input.size(),output.size());
        for(std::size_t i=0;i<count;++i) {
            if(!std::isfinite(input[i]))throw Error("nonfinite resampler input");
            const auto gain=output_gain_?output_gain_((static_cast<long double>(source_)+i)/input_rate_):1.;
            if(!std::isfinite(gain)||gain<0||gain>1)throw Error("invalid output safety gain");
            output[i]=static_cast<float>(gain*input[i]);
            if(output_transform_) {
                output[i]=output_transform_(output[i],(static_cast<long double>(source_)+i)/input_rate_,output_rate_);
                if(!std::isfinite(output[i]))throw Error("nonfinite resampler output transform");
            }
        }
        if(received_>std::numeric_limits<std::uint64_t>::max()-count)throw Error("resampler duration exceeds counter range");
        received_+=count;source_=received_;produced_=received_;
        ending_=ending_ || (end && count==input.size());
        return {count,count};
    }
    while(progress.produced<output.size()) {
        if(end && progress.consumed==input.size())ending_=true;
        if(ending_ && (adjustable_?source_>=received_:produced_>=final_count()))break;
        if((source_<=std::numeric_limits<std::uint64_t>::max()-radius_ && received_>source_+radius_) || ending_) {
            const auto sample=interpolate();
            if(!std::isfinite(sample))throw Error("resampler output overflow");
            const auto gain=output_gain_?output_gain_(source_seconds()):1.;
            if(!std::isfinite(gain)||gain<0||gain>1)throw Error("invalid output safety gain");
            auto value=static_cast<float>(gain*sample);
            if(output_transform_) {
                value=output_transform_(value,source_seconds(),output_rate_);
                if(!std::isfinite(value))throw Error("nonfinite resampler output transform");
            }
            output[progress.produced++]=value;
            const auto before=observe_timing_?std::fma(-(1.L+timing_rate_),static_cast<long double>(produced_)/output_rate_,source_seconds()-timing_origin_):0;
            const auto previous_rate=correction_;
            ++produced_;
            if(adjustable_) {
                // Slew the derivative only. No sample insertion/deletion, phase
                // jump, periodic reset, or dependence on callback boundaries.
                const auto delta=std::clamp(target_correction_-correction_,-correction_step_,correction_step_)-correction_roundoff_;
                const auto next=correction_+delta;
                correction_roundoff_=(next-correction_)-delta;
                const auto phase=fraction_+static_cast<double>(input_rate_)/output_rate_*(1+(correction_+next)*.5);
                const auto advance=static_cast<std::uint64_t>(phase);
                if(source_>std::numeric_limits<std::uint64_t>::max()-advance)
                    throw Error("resampler duration exceeds counter range");
                source_+=advance;fraction_=phase-static_cast<double>(advance);correction_=next;
            } else {
                const auto advance=static_cast<std::uint64_t>(remainder_)+input_rate_;
                if(source_>std::numeric_limits<std::uint64_t>::max()-advance/output_rate_)
                    throw Error("resampler duration exceeds counter range");
                source_+=advance/output_rate_;remainder_=static_cast<std::uint32_t>(advance%output_rate_);
            }
            if(observe_timing_) {
                const auto after=std::fma(-(1.L+timing_rate_),static_cast<long double>(produced_)/output_rate_,source_seconds()-timing_origin_);
                timing_min_=std::min({timing_min_,before,after});timing_max_=std::max({timing_max_,before,after});
                const auto velocity=static_cast<long double>(previous_rate)-timing_rate_;
                const auto acceleration=(static_cast<long double>(correction_)-previous_rate)*output_rate_;
                if(acceleration!=0) {
                    const auto t=-velocity/acceleration;
                    if(t>0 && t<1.L/output_rate_) {
                        const auto extremum=before+.5L*velocity*t;
                        timing_min_=std::min(timing_min_,extremum);timing_max_=std::max(timing_max_,extremum);
                    }
                }
            }
            discard_history();
        } else if(progress.consumed<input.size()) {
            if(size_==ring_.size())throw Error("resampler buffer invariant failed");
            const auto sample=input[progress.consumed++];
            if(!std::isfinite(sample))throw Error("nonfinite resampler input");
            ring_[(head_+size_)%ring_.size()]=sample;++size_;
            if(received_==std::numeric_limits<std::uint64_t>::max())throw Error("resampler duration exceeds counter range");
            ++received_;
        } else break;
    }
    if(end && progress.consumed==input.size())ending_=true;
    return progress;
}
}
