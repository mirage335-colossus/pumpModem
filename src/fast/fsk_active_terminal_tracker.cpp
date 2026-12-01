#include "fsk_active_terminal_tracker.hpp"

#include "fsk_active_geometry.hpp"
#include "fsk_active_stream.hpp"
#include "fsk_noise_tail_wave.hpp"
#include "fsk_schedule.hpp"

#include "datapump/execution_resources.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <stdexcept>

namespace datapump::fast::fsk::active {
namespace {
constexpr auto infinity=std::numeric_limits<long double>::infinity();
constexpr auto largest=std::numeric_limits<std::uint64_t>::max();
constexpr auto guard_slots=public_word.size();
constexpr auto group_slots=guard_slots+data_per_group;
constexpr unsigned signed_apertures=4;
static_assert(guard_slots%signed_apertures==0);
constexpr auto signed_aperture_slots=guard_slots/signed_apertures;
constexpr auto tau=2*std::numbers::pi_v<long double>;
constexpr unsigned marker_repetitions=32;
constexpr long double frequency_quantum=.002L;

struct GuardSchedule {
    std::array<unsigned,4> triple_last;
    std::array<unsigned,4> tones;
};

constexpr GuardSchedule quaternary_guards{guard_triple_last,{0,1,2,3}};
constexpr GuardSchedule binary_guards{{4,9,15,23},{0,0,1,1}};
constexpr bool guard_triples_are_public(const GuardSchedule& guards,unsigned tone_count) {
    for(unsigned tone=0;tone<tone_count;++tone)
        if(static_cast<std::size_t>(std::ranges::count(guards.tones,tone))!=guards.tones.size()/tone_count)
            return false;
    for(unsigned row=0;row<guards.tones.size();++row) {
        const auto last=guards.triple_last[row];
        for(unsigned previous=0;previous<row;++previous) {
            const auto other=guards.triple_last[previous];
            if(last<=other+2&&other<=last+2)return false;
        }
        for(unsigned slot=last-2;slot<=last;++slot)
            if(map_public_tone(public_word[slot],tone_count)!=guards.tones[row])return false;
    }
    return true;
}
static_assert(guard_triples_are_public(quaternary_guards,4));
static_assert(guard_triples_are_public(binary_guards,2));

long double up(long double value) {return std::nextafter(value,infinity);}
long double down(long double value) {return std::nextafter(value,-infinity);}
bool allowance(long double value) {return value>=0.L&&std::isfinite(value);}

std::optional<std::span<const float>> input(NativeSupport raw,std::uint64_t first,std::uint64_t count) {
    if(first<raw.first_tick)return {};
    const auto offset=first-raw.first_tick;
    if(offset>raw.samples.size()||count>raw.samples.size()-offset)return {};
    return raw.samples.subspan(static_cast<std::size_t>(offset),static_cast<std::size_t>(count));
}

SameBandTerminalConfig validate(SameBandTerminalConfig value) {
    if(!supported_tone_count(value.tone_count)||value.sample_rate<44100||value.sample_rate>192000||
       !allowance(value.clock_ppm)||value.clock_ppm>1000.L||
       !(value.payload_amplitude>0.L&&value.payload_amplitude<=1.L)||!std::isfinite(value.carrier_offset_hz)||
       !allowance(value.carrier_error_hz)||!allowance(value.transfer_variation)||
       (value.calibration_prefix_slots&&(value.tone_count!=4||
        value.calibration_prefix_slots!=active_terminal_calibration_symbols(value.tone_count)))||
       (value.extra_disturbance_rms_upper&&!allowance(*value.extra_disturbance_rms_upper))||
       (value.marker_path_l1_upper&&!allowance(*value.marker_path_l1_upper)))
        throw std::invalid_argument("Invalid Fast active FSK same-band terminal model");
    return value;
}

struct CurrentTone {
    std::complex<long double> fitted{};
    long double error{};
    long double observed_residual{};
};

struct TimedTone {
    TerminalToneObservation observation;
    std::uint64_t center{};
};

struct FrequencyCell {
    long double center_hz,half_width_hz;
};

CurrentTone transport(const TimedTone& slot,unsigned tone,const FrequencyCell& frequency,
    std::uint64_t phase_reference,std::uint32_t rate) {
    const auto& fit=slot.observation;
    const auto time=(static_cast<long double>(slot.center)-phase_reference)/rate;
    const auto estimate=fit.amplitude[tone]*std::polar(1.L,-tau*frequency.center_hz*time);
    const auto rotation=std::min(2.L,up(tau*frequency.half_width_hz*std::abs(time)));
    const auto radius=up(fit.tone_coefficient_l2_radius[tone]+rotation*up(std::abs(estimate)));
    return {estimate,radius,0.L};
}

CurrentTone off_tones(const std::array<CurrentTone,4>& slots,const GuardSchedule& guards,
    unsigned tone,long double variation) {
    CurrentTone result;
    unsigned count=0;
    for(unsigned row=0;row<slots.size();++row) {
        if(guards.tones[row]==tone)continue;
        result.fitted+=slots[row].fitted;
        result.error+=slots[row].error;
        ++count;
    }
    result.fitted/=count;
    result.error=up(result.error/count+variation);
    for(unsigned row=0;row<slots.size();++row) {
        if(guards.tones[row]==tone)continue;
        result.observed_residual=std::max(result.observed_residual,up(std::abs(slots[row].fitted-result.fitted)));
    }
    return result;
}

using Complex=std::complex<long double>;
using GuardRows=std::array<Complex,8>;
using GuardRadii=std::array<long double,8>;

struct GuardDistances {
    long double terminal_upper{},continuing_lower{};
};

long double cone_metric_lower(Complex h,Complex u,long double rho,long double ratio) {
    if(!(ratio*std::abs(h)>std::abs(u)))return 0.L;
    const auto a=h+rho*u,b=rho*h+u;
    const auto energy=std::norm(h)+std::norm(u)+2.L*rho*(std::conj(h)*u).real();
    const auto n0=std::norm(a)+ratio*ratio*std::norm(b);
    const auto nc=2.L*ratio*std::conj(a)*b;
    const auto d0=1.L+ratio*ratio,d1=2.L*rho*ratio;
    const auto quadratic=d0*d0-d1*d1;
    const auto linear=2.L*(d1*nc.real()-n0*d0);
    const auto constant=n0*n0-std::norm(nc);
    const auto discriminant=linear*linear-4.L*quadratic*constant;
    const auto trial=(-linear+std::sqrt(std::max(0.L,discriminant)))/(2.L*quadratic);
    if(!std::isfinite(trial)||!(energy>0.L))return 0.L;

    // Boundary vectors are (1,ratio*z), |z|=1. The largest quotient of
    // their Gram projection satisfies N0−q D0+|Nc−q D1|=0. Rounding in the
    // quadratic can make `trial` lie on either side of that root. Verify
    // an upper endpoint with the monotone residual and the denominator's
    // positive lower bound, before subtracting from the signal energy.
    constexpr auto rounding=2048.L*std::numeric_limits<long double>::epsilon();
    const auto round_residual=up(rounding*(std::abs(n0)+std::abs(nc)+
        std::abs(trial)*(d0+std::abs(d1))));
    const auto residual=up(n0-trial*d0+std::abs(nc-trial*d1)+round_residual);
    const auto minimum_slope=down(d0-std::abs(d1)-rounding*(d0+std::abs(d1)));
    if(!(minimum_slope>0.L))return 0.L;
    const auto upper=up(std::max(0.L,trial)+up(std::max(0.L,residual)/minimum_slope));
    const auto round_energy=up(rounding*(std::norm(h)+std::norm(u)+2.L*std::abs(rho)*std::abs(h)*std::abs(u)));
    const auto squared=down(down(energy-round_energy)-upper);
    return squared>0.L?down(std::sqrt(squared)):0.L;
}

GuardDistances compare_guard(const GuardRows& rows,const GuardRadii& radii,const GuardSchedule& guards,
    unsigned tone,unsigned occupancy,long double transfer_scale) {
    const auto sign_norm=std::sqrt(8.L);
    // Binary provides two disjoint steady guard rows per sign and legal
    // tone. Centering the actual occupied rows gives the same normalized
    // signed/held Gram problem as in the four-tone schedule.
    const auto per_sign=std::ranges::count(guards.tones,tone);
    const auto count=per_sign*std::popcount(occupancy);
    const auto held_norm=std::sqrt(static_cast<long double>(count)*(8-count)/8.L);
    const auto rho=per_sign*((occupancy&1U?1.L:0.L)-(occupancy&2U?1.L:0.L))/(sign_norm*held_norm);
    const auto det=1.L-rho*rho;
    const auto perpendicular_scale=std::sqrt(det);
    const auto sign_row=[&](unsigned i){return (i<4?1.L:-1.L)/sign_norm;};
    const auto held_row=[&](unsigned i) {
        const bool held=(guards.tones[i%4]==tone)&&((occupancy>>(i/4))&1U);
        return (static_cast<long double>(held)-count/8.L)/held_norm;
    };
    Complex p{},q{};
    long double scale=0.L,radius=0.L,t_error=0.L,h_error=0.L,u_error=0.L;
    for(unsigned i=0;i<rows.size();++i) {
        const auto s=sign_row(i),v=held_row(i);
        p+=s*rows[i];
        q+=v*rows[i];
        scale+=std::abs(rows[i])+radii[i];
        radius=std::hypot(radius,radii[i]);
        const auto t=v-rho*s;
        t_error+=std::abs(t/perpendicular_scale)*radii[i];
        h_error+=std::abs((s-rho*v)/det)*radii[i];
        u_error+=std::abs(t/det)*radii[i];
    }
    const auto rounding=up(2048.L*std::numeric_limits<long double>::epsilon()*scale);
    radius=up(radius+rounding);
    const auto raw_t=std::abs(q-rho*p)/perpendicular_scale;
    const auto upper=up(raw_t+std::min(radius,up(t_error+rounding)));
    const auto h=(p-rho*q)/det,u=(q-rho*p)/det;
    // Widen the candidate continuation cone to cover the finite stored
    // unit phasor and gain arithmetic. Widening cannot increase distance.
    const auto ratio=down(transfer_scale*held_norm/sign_norm*
        (1.L-32.L*std::numeric_limits<double>::epsilon()));
    const auto exact=down(cone_metric_lower(h,u,rho,ratio)-radius);
    // For the directional alternative, transport the real row radii onto
    // the same two centered coordinates instead of charging all remaining
    // noise to the held axis. K|h|−|u| is Lipschitz in the Gram metric.
    const auto amplitude_h=std::max(0.L,down(std::abs(h)-up(h_error+rounding)));
    const auto amplitude_u=up(std::abs(u)+up(u_error+rounding));
    const auto gap=std::max(0.L,down(ratio*amplitude_h-amplitude_u));
    const auto lipschitz=up(std::sqrt((ratio*ratio+1.L+2.L*std::abs(rho)*ratio)/det)*
        (1.L+32.L*std::numeric_limits<long double>::epsilon()));
    const auto directional=down(gap/lipschitz);
    return {upper,std::max({0.L,exact,directional})};
}

std::array<long double,2> signed_validation(const GuardRows& rows,unsigned held,long double radius) {
    Complex mean{},same_sign[2]{};
    long double scale=0.L;
    for(unsigned i=0;i<rows.size();++i) {
        mean+=rows[i]/8.L;
        if(i%4!=held)same_sign[i/4]+=rows[i]/3.L;
        scale+=std::abs(rows[i]);
    }
    long double static_residual=0.L,validation_residual=0.L;
    for(unsigned i=0;i<rows.size();++i) {
        static_residual=std::hypot(static_residual,std::abs(rows[i]-mean));
        validation_residual=std::hypot(validation_residual,std::abs(rows[i]-same_sign[i/4]));
    }
    const auto rounding=up(2048.L*std::numeric_limits<long double>::epsilon()*scale);
    // Four rows predicted by the other three have residual operator norm
    // sqrt(4/3). The held rows are never used to fit either signed level.
    return {std::max(0.L,down(static_residual-up(radius+rounding))),
        up(validation_residual+up(std::sqrt(4.L/3.L)*radius)+rounding)};
}

long double marker_leakage(TerminalNoiseMatcher& matcher,std::uint32_t rate,bool signed_band) {
    const auto marker=terminal_noise_template(rate);
    const auto halo=matcher.fsk_filter_padding();
    const auto slots=symbol_period_denominator/
        std::gcd(symbol_period_denominator,symbol_period_numerator*rate);
    const auto period=symbol_tick(rate,slots);
    // Integral and approved rational clocks repeat the rounded slot lengths
    // in at most 125 slots. The native filter accepts bounded output blocks.
    std::vector<float> repeated(period);
    for(std::uint64_t j=0;j<slots;++j) {
        const auto first=symbol_tick(rate,j),past=symbol_tick(rate,j+1);
        for(auto i=first;i<past;++i)repeated[i]=marker[i-first].real();
    }
    const auto width=16*symbol_samples_ceil(rate);
    std::vector<float> input(width+2*halo),output(width);
    long double peak=0.L,input_peak=0.L;
    for(const auto sample:repeated)input_peak=std::max(input_peak,std::abs(static_cast<long double>(sample)));
    for(std::uint64_t first=0;first<period;first+=width) {
        const auto count=std::min<std::uint64_t>(width,period-first);
        for(std::size_t i=0;i<count+2*halo;++i)input[i]=repeated[(first+i+period-halo)%period];
        const auto raw=std::span(input).first(count+2*halo);
        const auto result=std::span(output).first(count);
        const auto filtered=signed_band?matcher.filter_signed_tones(raw,result):matcher.filter_fsk(raw,result);
        if(!filtered)
            throw std::runtime_error("Cannot bound the Fast active FSK nominal marker leakage");
        for(std::size_t i=0;i<count;++i)peak=std::max(peak,std::abs(static_cast<long double>(output[i])));
    }
    return up(peak+(signed_band?matcher.signed_tone_filter_roundoff_upper(input_peak):2.e-6L));
}
} // namespace

SameBandTerminal::SameBandTerminal(SameBandTerminalConfig config)
    :config_(validate(config)),carrier_center_hz_(config_.carrier_offset_hz),
     matcher_(config_.sample_rate),ledger_(config_.sample_rate,1) {
    if(config_.marker_path_l1_upper) {
        const auto gain=up(*config_.marker_path_l1_upper*config_.payload_amplitude*terminal_probe_broadband_gain);
        nominal_marker_leakage_=up(marker_leakage(matcher_,config_.sample_rate,false)*gain);
        signed_marker_leakage_=up(marker_leakage(matcher_,config_.sample_rate,true)*gain);
    }
}

void SameBandTerminal::set_carrier_center(double hertz) noexcept {
    if(std::isfinite(hertz))carrier_center_hz_=hertz;
}

void SameBandTerminal::prepare_workers() {
    if(workers_resolved_||cells_.size()<2)return;
    workers_resolved_=true;
    try {
        const auto host=execution::host_resources();
        if(!host.available_memory_bytes||!host.hardware_threads)return;
        const auto stack=execution::worker_stack_bytes();
        // SsbWorkPool charges actual retained task slots and launch state
        // separately. Reserve both here before a helper stack can start.
        constexpr std::uint64_t helper_bookkeeping=512;
        const auto available=*host.available_memory_bytes;
        const auto shared=workspace_bytes();
        if(available<=shared||available-shared<=sizeof(detail::SsbWorkPool)||
           stack>largest-helper_bookkeeping)return;
        const auto helpers=(available-shared-sizeof(detail::SsbWorkPool))/(stack+helper_bookkeeping);
        const auto lanes=std::min({2ULL*host.hardware_threads,1ULL+helpers,
            static_cast<unsigned long long>(std::numeric_limits<unsigned>::max())});
        if(lanes>1) {
            workers_=std::make_unique<detail::SsbWorkPool>(static_cast<unsigned>(lanes));
            worker_stack_bytes_=stack;
        }
    } catch(const Error&) {} catch(const std::system_error&) {} catch(const std::bad_alloc&) {}
}

void SameBandTerminal::interrupt() noexcept {
    ledger_=detail::SsbQuietRun(config_.sample_rate,1);
    key_.reset();
    binary_pilot_.reset();
    binary_previous_pilot_.reset();
    quaternary_pilot_.reset();
    signed_cell_.reset();
    cells_.clear();
    signature_=Signature::waiting;
    unit_=0;
    result_={};
}

std::optional<MarkerWindow> SameBandTerminal::boundary(const Key& key,std::uint64_t symbol) const {
    if(key.first>key.last||symbol>active_terminal_symbol_count)return {};
    if(!symbol)return MarkerWindow{key.first,key.last};
    const long double time=static_cast<long double>(symbol_period_numerator)*symbol*config_.sample_rate/
        symbol_period_denominator;
    const auto clock=up(time*config_.clock_ppm/(1000000.L-config_.clock_ppm));
    const auto first=std::floor(down(time-clock));
    const auto last=std::ceil(up(time+clock));
    if(!(first>=0&&last<largest-key.last))return {};
    return MarkerWindow{key.first+static_cast<std::uint64_t>(first),key.last+static_cast<std::uint64_t>(last)};
}

std::optional<TerminalProbeWindow> SameBandTerminal::tone_run(const Key& key,std::uint64_t first,
    std::uint64_t past) const {
    const auto a=boundary(key,first),b=boundary(key,first+1),c=boundary(key,past);
    if(!a||!b||!c)return {};
    return steady_tone_run_window({a->last_start,b->last_start,c->first_start,config_.maximum_path_samples},
        matcher_.fsk_filter_padding());
}

std::optional<TerminalProbeWindow> SameBandTerminal::steady_sign(const Key& current,std::uint64_t symbol,
    TerminalProbeWindow window) const {
    if(symbol<terminal_probe_coded_symbols)return {};
    const auto sign=terminal_sign_run(symbol,config_.tone_count);
    const auto first=boundary(current,sign.first);
    const auto last=boundary(current,std::min<std::uint64_t>(sign.past,active_terminal_symbol_count));
    const auto halo=matcher_.fsk_filter_padding();
    if(!first||!last||last->first_start<halo||first->last_start>largest-config_.maximum_path_samples||
       first->last_start+config_.maximum_path_samples>largest-halo)return {};
    const auto a=std::max(window.first,first->last_start+config_.maximum_path_samples+halo);
    const auto b=std::min(window.past_last,last->first_start-halo);
    if(b<=a)return {};
    return TerminalProbeWindow{a,b};
}

bool SameBandTerminal::broadband(const StreamTerminal& frame,const Key& key,std::uint64_t symbol,
    std::stop_token stop,unsigned repetitions) {
    const auto bound=boundary(key,symbol);
    const auto halo=matcher_.support_padding(),width=matcher_.template_samples();
    if(!bound||bound->first_start<halo||config_.maximum_path_samples>largest-bound->last_start)return false;
    const auto span=bound->last_start+config_.maximum_path_samples-bound->first_start;
    if(span>matcher_.maximum_start_span())return false;
    const auto count=span+width+2*halo;
    const auto first=bound->first_start-halo;
    if(repetitions==1) {
        const auto raw=input(frame.raw,first,count);
        return raw&&matcher_.match(*raw,halo,halo+span,stop);
    }
    if(repetitions!=marker_repetitions||symbol+repetitions-1>=active_terminal_symbol_count)return false;
    // A positive-only nominal sample-ratio proposal. It never removes a
    // continuing timing or carrier hypothesis. Interpolation consumes
    // both actual neighboring ADC samples, without synthetic padding.
    const long double ratio=1.L+config_.carrier_offset_hz/acoustic_center_hz;
    if(!(ratio>0.L)||!std::isfinite(ratio))return false;
    using Offsets=std::array<long double,marker_repetitions>;
    const auto stack=[&](const Offsets& offsets) {
        std::array<std::size_t,marker_repetitions> shift{};
        std::array<double,marker_repetitions> fraction{};
        for(unsigned j=0;j<offsets.size();++j) {
            const auto selected=offsets[j]/ratio;
            if(!(selected>=0.L&&selected<largest-count-2))return false;
            shift[j]=static_cast<std::size_t>(selected);
            fraction[j]=static_cast<double>(selected-shift[j]);
        }
        const auto raw=input(frame.raw,first,count+shift.back()+1);
        if(!raw)return false;
        marker_stack_.resize(count);
        for(std::size_t i=0;i<marker_stack_.size();++i) {
            if((i%256U)==0&&stop.stop_requested())return false;
            double sum=0.;
            for(unsigned j=0;j<shift.size();++j) {
                const auto at=i+shift[j];
                sum+=std::lerp(double((*raw)[at]),double((*raw)[at+1]),fraction[j]);
            }
            marker_stack_[i]=static_cast<float>(sum/repetitions);
        }
        return matcher_.match(marker_stack_,halo,halo+span,stop);
    };
    const auto rate=config_.sample_rate;
    const long double period=static_cast<long double>(symbol_period_numerator)*rate/symbol_period_denominator;
    Offsets nominal{};
    for(unsigned j=0;j<nominal.size();++j)nominal[j]=j*period;
    if(stack(nominal))return true;
    const auto rounding_period=symbol_period_denominator/
        std::gcd(symbol_period_denominator,symbol_period_numerator*rate);
    std::vector<Offsets> tried;
    for(std::uint64_t phase=0;phase<rounding_period&&!stop.stop_requested();++phase) {
        const auto initial=symbol_tick(rate,phase);
        Offsets rounded{};
        for(unsigned j=0;j<rounded.size();++j)rounded[j]=symbol_tick(rate,phase+j)-initial;
        // Transmitter resets can shift a particular word by one ADC tick.
        // At 44.1 kHz the exact reset patterns repeat every five symbols.
        if(rounded==nominal||std::ranges::find(tried,rounded)!=tried.end())continue;
        if(stack(rounded))return true;
        tried.push_back(rounded);
    }
    return false;
}

bool SameBandTerminal::prepare_band(const StreamTerminal& frame,std::uint64_t first,std::uint64_t past,
    std::uint64_t phase_reference,std::stop_token stop) {
    const auto halo=matcher_.fsk_filter_padding();
    if(first<halo||past<=first||past-first>3*group_slots*symbol_samples_ceil(config_.sample_rate)||
       stop.stop_requested())return false;
    const auto size=static_cast<std::size_t>(past-first);
    const auto raw=input(frame.raw,first-halo,size+2*halo);
    if(!raw)return false;
    filtered_.resize(size);
    basis_.resize(size);
    const auto width=16*symbol_samples_ceil(config_.sample_rate);
    for(std::size_t offset=0;offset<size;offset+=width) {
        const auto count=std::min<std::size_t>(width,size-offset);
        if(!matcher_.filter_fsk(raw->subspan(offset,count+2*halo),
            std::span(filtered_).subspan(offset,count),stop))return false;
    }
    TerminalToneGrid grid;
    grid.phase_reference_tick=phase_reference;
    grid.tone_count=config_.tone_count;
    for(unsigned tone=0;tone<grid.tone_count;++tone)
        grid.hertz[tone]=tone_frequency_hz(tone,grid.tone_count)+carrier_center_hz_;
    band_first_=first;
    return prepare_terminal_tone_basis(basis_,first,config_.sample_rate,grid);
}

std::optional<TerminalToneObservation> SameBandTerminal::tones(TerminalProbeWindow window,
    std::uint64_t phase_reference,std::stop_token stop,std::span<const float> filtered,
    long double additional_disturbance) const {
    if(!config_.extra_disturbance_rms_upper||window.first<band_first_||window.past_last<=window.first||
       window.past_last-band_first_>filtered_.size()||stop.stop_requested())return {};
    const auto count=window.past_last-window.first;
    const auto offset=static_cast<std::size_t>(window.first-band_first_);
    if(filtered.empty()) {
        if(count>2*symbol_samples_ceil(config_.sample_rate))return {};
        filtered=std::span(filtered_).subspan(offset,count);
        additional_disturbance=up(*config_.extra_disturbance_rms_upper+nominal_marker_leakage_);
    } else if(filtered.size()!=count||count>signed_aperture_slots*symbol_samples_ceil(config_.sample_rate))return {};
    const auto basis=std::span(basis_).subspan(offset,count);
    auto observed=project_terminal_tone_basis(filtered,basis,0.L,config_.tone_count);
    if(!observed)return {};
    const auto n=static_cast<long double>(count);
    const auto source_error=up(additional_disturbance*std::sqrt(n));
    const auto max_distance=std::max(std::abs(static_cast<long double>(window.first)-phase_reference),
        std::abs(static_cast<long double>(window.past_last-1)-phase_reference));
    const auto frequency=up(tau*config_.carrier_error_hz);
    const auto phase=up(frequency*max_distance/config_.sample_rate);
    // Each complex tone pair contributes at most one squared phase
    // displacement to the row norm of A_actual−A_nominal.
    const auto basis_change=up(std::sqrt(static_cast<long double>(config_.tone_count))*std::sqrt(n)*phase);
    const auto singular_lower=down(std::sqrt(observed->gram_lower)-basis_change);
    if(!(singular_lower>0))return {};
    long double fit_norm=0.L;
    for(const auto amplitude:observed->amplitude)fit_norm=std::hypot(fit_norm,std::abs(amplitude));
    long double local_bias=0.L;
    if(config_.carrier_error_hz>0.) {
        // Bound the actual first-order tone cross-coupling on these samples.
        // Using ||A_actual-A_nominal|| alone here treats every within-slot
        // phase rotation as indistinguishable from a tone amplitude change.
        std::array<std::array<long double,8>,4> projected_slopes{};
        long double fourth_moment=0.L;
        for(std::size_t i=0;i<basis.size();++i) {
            const auto seconds=(static_cast<long double>(window.first+i)-phase_reference)/config_.sample_rate;
            const auto time_squared=seconds*seconds;
            fourth_moment+=time_squared*time_squared;
            for(unsigned tone=0;tone<config_.tone_count;++tone) {
                const auto amplitude=observed->amplitude[tone];
                const auto slope=seconds*(amplitude.real()*basis[i][2*tone+1]-amplitude.imag()*basis[i][2*tone]);
                for(unsigned j=0;j<2*config_.tone_count;++j)projected_slopes[tone][j]+=slope*basis[i][j];
            }
        }
        long double first_order=0.L;
        for(const auto& slope:projected_slopes) {
            long double norm=0.L;
            for(auto value:slope)norm=std::hypot(norm,value);
            first_order+=norm;
        }
        const auto second_order=2.L*std::sqrt(n*fourth_moment)*frequency*frequency*fit_norm;
        const auto rounding=512.L*n*std::numeric_limits<long double>::epsilon()*
            (1.L+frequency*max_distance/config_.sample_rate*n*fit_norm);
        local_bias=up(frequency*first_order+second_order+basis_change*basis_change*fit_norm+rounding);
    }
    // The observed residual is orthogonal to the nominal span. Moving that
    // span changes its actual projection by at most ||A_actual−A_nominal||
    // times the measured residual. It supplies no bound on additional noise
    // or on an unrelated signal already inside the modeled span.
    const auto numerical=up(4.L*n*observed->coefficient_l2_radius);
    const auto nominal_bias=up(basis_change*fit_norm/singular_lower);
    const auto refined_bias=up(local_bias/(singular_lower*singular_lower));
    const auto radius=up(source_error/singular_lower+std::min(nominal_bias,refined_bias)+
        (up(basis_change*observed->observed_residual_l2)+numerical)/(singular_lower*singular_lower));
    if(!allowance(radius))return {};
    observed->coefficient_l2_radius=radius;
    // A_theta^T A_theta >= (sigma_theta/sigma_nominal)^2 A_nominal^T A_nominal.
    // Thus the same complete global disturbance estimate can use the
    // tighter certified covariance direction of this comparison's tone.
    for(unsigned tone=0;tone<config_.tone_count;++tone) {
        const auto factor=std::min(1.L,up(observed->nominal_tone_operator_upper[tone]*
            std::sqrt(observed->gram_lower)));
        observed->tone_coefficient_l2_radius[tone]=up(factor*radius);
    }
    observed->gram_lower=down(singular_lower*singular_lower);
    return observed;
}

std::optional<TerminalToneObservation> SameBandTerminal::signed_tones(const StreamTerminal& frame,
    TerminalProbeWindow window,std::uint64_t phase_reference,std::stop_token stop) {
    const auto halo=matcher_.fsk_filter_padding();
    if(window.first<halo||window.past_last<=window.first||stop.stop_requested())return {};
    const auto count=window.past_last-window.first;
    if(count>signed_aperture_slots*symbol_samples_ceil(config_.sample_rate))return {};
    const auto raw=input(frame.raw,window.first-halo,count+2*halo);
    if(!raw)return {};
    long double peak=0.L;
    for(const auto sample:*raw) {
        if(!std::isfinite(sample))return {};
        peak=std::max(peak,std::abs(static_cast<long double>(sample)));
    }
    signed_samples_.resize(count);
    if(!matcher_.filter_signed_tones(*raw,signed_samples_,stop))return {};
    const auto gain=matcher_.signed_tone_filter_l1_upper();
    const auto roundoff=matcher_.signed_tone_filter_roundoff_upper(peak);
    const auto independent=up(up(*config_.extra_disturbance_rms_upper*gain)+up(signed_marker_leakage_+roundoff));
    return tones(window,phase_reference,stop,signed_samples_,independent);
}

SameBandTerminal::Signature SameBandTerminal::signature(const StreamTerminal& frame,const Key& key,
    std::stop_token stop) {
    const auto through=boundary(key,5);
    const auto reference=boundary(key,2);
    if(!through||!reference)return Signature::missing;
    const auto raw_past=frame.raw.first_tick+frame.raw.samples.size();
    if(through->last_start>largest-config_.maximum_path_samples||
       raw_past<through->last_start+config_.maximum_path_samples)return Signature::waiting;
    const auto plus=tone_run(key,0,2),minus=tone_run(key,2,4);
    if(!plus||!minus||!broadband(frame,key,1,stop)||!broadband(frame,key,3,stop))return Signature::missing;
    const auto center=reference->first_start+(reference->last_start-reference->first_start)/2;
    const auto a=tones(*plus,center,stop),b=tones(*minus,center,stop);
    if(!a||!b)return Signature::missing;
    const auto response=fit_terminal_probe(*a,*b,config_.payload_amplitude*terminal_probe_gain(config_.tone_count),
        config_.transfer_variation,config_.tone_count);
    if(!response||stop.stop_requested())return Signature::missing;
    // The difference itself is a positive coded observation. A coherent
    // stationary nuisance may occupy the sum. An onset difference alone
    // never authorizes completion; the sustained, disjoint holdouts below
    // must recognize the same form around both signs of each current unit.
    const auto threshold=up(required_multiple*response->transfer_l2_radius);
    return std::ranges::any_of(response->transfer,[&](auto value) {return std::abs(value)>threshold;})?
        Signature::present:Signature::missing;
}

std::optional<long double> SameBandTerminal::exclude_unit(const StreamTerminal& frame,const Key& key,
    std::uint64_t first_symbol,std::stop_token stop) {
    const auto second=first_symbol+group_slots;
    const auto first=boundary(key,first_symbol),past=boundary(key,first_symbol+2*group_slots);
    if(!first||!past)return {};
    const auto data_response=config_.tone_count==4?config_.maximum_path_samples:0;
    if(past->last_start>largest-data_response)return {};
    const auto paired_broadband=[&](const Key& cell) {
        return broadband(frame,cell,3+first_symbol,stop,marker_repetitions)&&
            broadband(frame,cell,3+second,stop,marker_repetitions);
    };
    // The earliest signed doublets are only a search hint. Any later
    // physical pair can establish the current marker, but each of the
    // retained continuing timing cells still needs its independent test.
    if(!signed_cell_||!paired_broadband(*signed_cell_)) {
        // The matcher can nominate over a wider range than the mandatory
        // guard admits. Cover that full positive range with its own tiles.
        const auto begin=boundary({key.group,key.first,key.first},3+second);
        if(!begin||begin->last_start>largest-config_.maximum_path_samples)return {};
        const auto occupied=begin->last_start-begin->first_start+config_.maximum_path_samples;
        if(occupied>=matcher_.maximum_start_span())return {};
        const auto width=matcher_.maximum_start_span()-occupied;
        bool matched=false;
        for(auto a=key.first;;) {
            const auto b=a+std::min(width,key.last-a);
            const Key tile{key.group,a,b};
            if(paired_broadband(tile)) {signed_cell_=tile;matched=true;break;}
            if(b==key.last||stop.stop_requested())break;
            a=b;
        }
        if(!matched)return {};
    }
    const auto phase_reference=first->first_start+(past->last_start-first->first_start)/2;
    if(!prepare_band(frame,first->first_start,past->last_start+data_response,phase_reference,stop))return {};
    const auto probe=config_.payload_amplitude*terminal_probe_gain(config_.tone_count);
    const auto transfer_scale=config_.payload_amplitude/probe;
    const auto variation=up(probe*config_.transfer_variation);
    const auto midpoint=[](TerminalProbeWindow w){return w.first+(w.past_last-w.first)/2;};

    // Keep the whole four-tone DATA footprint even if the clock family
    // admits a sign transition there. Only the steady comparison needs the
    // entire footprint to be inside one settled sign.
    struct DataFit {
        TimedTone fit;
        bool negative;
    };
    std::vector<DataFit> data;
    data.reserve(2*data_per_group);
    std::vector<TerminalProbeWindow> data_apertures;
    bool settled_data=true;
    const auto halo=matcher_.fsk_filter_padding();
    const auto offset=key.first+(key.last-key.first)/2;
    if(config_.tone_count==4) {
        const auto width=symbol_samples_rounded(config_.sample_rate);
        for(unsigned run=0;run<2;++run) {
            const auto symbol=first_symbol+run*group_slots+guard_slots;
            const auto begin=boundary(key,symbol),end=boundary(key,symbol+data_per_group);
            if(!begin||!end||end->last_start>largest-data_response)return {};
            const TerminalProbeWindow wanted{begin->first_start,end->last_start+data_response};
            const auto window=steady_sign(key,symbol,wanted);
            settled_data=settled_data&&window&&window->first==wanted.first&&window->past_last==wanted.past_last;
            if(wanted.past_last-wanted.first<width)return {};
            const auto last=wanted.past_last-width;
            const bool negative=terminal_probe_sign(symbol,4)<0;
            for(auto at=wanted.first;;at+=std::min<std::uint64_t>(width/2,last-at)) {
                const TerminalProbeWindow aperture{at,at+width};
                if(data_apertures.size()>=maximum_data_apertures)return {};
                data_apertures.push_back(aperture);
                if(settled_data) {
                    const auto center=midpoint(aperture);
                    const auto observed=tones(aperture,center,stop);
                    if(!observed)return {};
                    data.push_back({{*observed,center},negative});
                }
                if(at==last)break;
            }
        }
        if(!settled_data)data.clear();
    } else {
        for(unsigned run=0;run<2;++run) for(std::uint64_t j=guard_slots;j<group_slots;++j) {
            const auto symbol=first_symbol+run*group_slots+j;
            const auto a=symbol_tick(config_.sample_rate,symbol),b=symbol_tick(config_.sample_rate,symbol+1);
            if(b>largest-offset||b-a<=2*halo)return {};
            const auto window=steady_sign(key,symbol,{offset+a+halo,offset+b-halo});
            if(!window)continue;
            const auto center=midpoint(*window);
            const auto observed=tones(*window,center,stop);
            if(!observed)return {};
            data.push_back({{*observed,center},terminal_probe_sign(symbol,2)<0});
        }
    }
    if(settled_data&&data.empty())return {};

    // Each tone may have its own constant frequency in the complete
    // declared interval. Independent products need no Cartesian search:
    // certify at least one mandatory tone for every frequency of that tone.
    const long double half=config_.carrier_error_hz;
    const auto cells=std::max(1.0L,std::ceil(2.L*half/frequency_quantum));
    if(cells>=largest)return {};
    const auto count=static_cast<std::uint64_t>(cells);
    const auto spacing=2.L*half/cells;
    struct Frequency {
        FrequencyCell range;
        std::vector<std::array<CurrentTone,4>> data;
    };
    std::vector<Frequency> frequency_cells;
    for(std::uint64_t i=0;i<count;++i) {
        const auto center=-half+(i+.5L)*spacing;
        Frequency frequency{{center,up(spacing/2.L+8.L*std::numeric_limits<long double>::epsilon()*half)}, {}};
        frequency.data.resize(data.size());
        for(std::size_t row=0;row<data.size();++row)for(unsigned tone=0;tone<config_.tone_count;++tone)
            frequency.data[row][tone]=transport(data[row].fit,tone,frequency.range,phase_reference,config_.sample_rate);
        frequency_cells.push_back(std::move(frequency));
    }

    const auto delay=symbol_tick(config_.sample_rate,group_slots);
    const auto first_negative=terminal_probe_sign(first_symbol,config_.tone_count)<0;
    // Form an independent sustained identity observation. Each output
    // window has its own raw FIR support and only steady terminal probe
    // sign throughout the full onset/clock/path family. Matched cuts in
    // the two runs share the same nominal public slot phase.
    std::array<TimedTone,signed_apertures> sign_apertures[2];
    SignedWindows signed_windows;
    for(unsigned row=0;row<signed_apertures;++row) {
        std::array<TerminalProbeWindow,2> possible;
        for(unsigned run=0;run<2;++run) {
            const auto symbol=first_symbol+row*signed_aperture_slots+run*group_slots;
            const auto a=symbol_tick(config_.sample_rate,symbol);
            const auto b=symbol_tick(config_.sample_rate,symbol+signed_aperture_slots);
            if(b>largest-offset||b-a<=2*halo)return {};
            const auto window=steady_sign(key,symbol,{offset+a+halo,offset+b-halo});
            if(!window)return {};
            possible[run]=*window;
        }
        if(possible[1].first<delay||possible[1].past_last<delay)return {};
        const auto from=std::max(possible[0].first,possible[1].first-delay);
        const auto through=std::min(possible[0].past_last,possible[1].past_last-delay);
        if(through<=from)return {};
        for(unsigned run=0;run<2;++run) {
            const TerminalProbeWindow window{from+run*delay,through+run*delay};
            const auto center=midpoint(window);
            const auto observed=signed_tones(frame,window,center,stop);
            if(!observed)return {};
            const auto sign=run?!first_negative:first_negative;
            sign_apertures[sign][row]={*observed,center};
            signed_windows[sign][row]=window;
        }
    }
    long double static_lower=0.L,signed_upper=0.L;
    for(unsigned tone=0;tone<config_.tone_count;++tone) {
        auto tone_static=infinity,tone_signed=infinity;
        for(const auto& frequency:frequency_cells) {
            if(stop.stop_requested())return {};
            GuardRows samples{};
            long double radius=0.L;
            for(unsigned sign=0;sign<2;++sign)for(unsigned row=0;row<signed_apertures;++row) {
                const auto observed=transport(sign_apertures[sign][row],tone,frequency.range,phase_reference,config_.sample_rate);
                samples[sign*signed_apertures+row]=observed.fitted;
                radius=up(std::hypot(radius,up(observed.error+variation)));
            }
            // The fourth window of each sign stays outside its fit. All
            // eight residuals carry independently observed phase evolution.
            const auto validation=signed_validation(samples,signed_apertures-1,radius);
            tone_static=std::min(tone_static,validation[0]);
            tone_signed=std::min(tone_signed,validation[1]);
        }
        static_lower=std::max(0.L,down(std::hypot(static_lower,tone_static)));
        signed_upper=up(std::hypot(signed_upper,tone_signed));
    }
    const auto signed_margin=down(static_lower/signed_upper);
    if(!(signed_margin>required_multiple))return {};

    const auto& guards=config_.tone_count==2?binary_guards:quaternary_guards;
    const auto score_cell=[&](const Key& cell)->std::optional<CellProof> {
        CellProof proof;
        std::array<TimedTone,4> guard[2];
        for(unsigned row=0;row<guards.tones.size();++row) {
            const auto symbol=first_symbol+guards.triple_last[row];
            const auto a=tone_run(cell,symbol-2,symbol+1);
            const auto b=tone_run(cell,symbol+group_slots-2,symbol+group_slots+1);
            const auto early=a?steady_sign(key,symbol,*a):std::nullopt;
            const auto late=b?steady_sign(key,symbol+group_slots,*b):std::nullopt;
            if(!early||!late||late->first<delay||late->past_last<delay)return {};
            // Identical cuts preserve marker phase when the group period
            // is a multiple of its sampled repetition period. Fractional
            // clocks can disturb that cancellation. Observed mismatches
            // and independently declared disturbance remain charged.
            const auto from=std::max(early->first,late->first-delay);
            const auto through=std::min(early->past_last,late->past_last-delay);
            if(through<=from)return {};
            for(unsigned run=0;run<2;++run) {
                const TerminalProbeWindow window{from+run*delay,through+run*delay};
                const auto center=midpoint(window);
                const auto observed=tones(window,center,stop);
                if(!observed)return {};
                const auto negative=run?!first_negative:first_negative;
                guard[negative][row]={*observed,center};
            }
        }
        std::array<long double,3> continuing_lower{},terminal_upper{};
        for(unsigned tone=0;tone<config_.tone_count;++tone) {
            const auto tone_bit=static_cast<std::uint8_t>(1U<<tone);
            std::array<long double,3> tone_continuing{infinity,infinity,infinity};
            std::array<long double,3> tone_terminal{infinity,infinity,infinity};
            for(const auto& frequency:frequency_cells) {
                if(stop.stop_requested())return {};
                std::array<CurrentTone,4> rows[2];
                std::array<CurrentTone,2> reference;
                GuardRows samples{};
                GuardRadii radii{};
                for(unsigned sign=0;sign<2;++sign) {
                    for(unsigned row=0;row<4;++row) {
                        auto& observation=rows[sign][row];
                        observation=transport(guard[sign][row],tone,frequency.range,phase_reference,config_.sample_rate);
                        const auto index=sign*4+row;
                        samples[index]=observation.fitted;
                        radii[index]=up(observation.error+variation+
                            (guards.tones[row]==tone?config_.payload_amplitude*config_.transfer_variation:0.L));
                    }
                    reference[sign]=off_tones(rows[sign],guards,tone,variation);
                }

                // Both distances use the same centered signed/held span
                // at this occupancy, after unitary frequency transport.
                // Distance to a set composed with these maps is 1-Lipschitz
                // in the frozen observation, as is its finite infimum.
                // Orthogonal noise cannot favor either hypothesis. The
                // separate sustained identity test observed all its rows.
                for(unsigned occupied=1;occupied<=3;++occupied) {
                    const auto comparison=compare_guard(samples,radii,guards,tone,occupied,transfer_scale);
                    const auto k=occupied-1;
                    tone_continuing[k]=std::min(tone_continuing[k],comparison.continuing_lower);
                    tone_terminal[k]=std::min(tone_terminal[k],comparison.terminal_upper);
                }
                for(std::size_t row=0;row<data.size();++row) {
                    if(proof.explained[row]&tone_bit)continue;
                    const auto model=reference[data[row].negative];
                    const auto observation=frequency.data[row][tone];
                    const auto error=up(observation.error+model.error+model.observed_residual+variation);
                    const auto excess=down(std::abs(observation.fitted-model.fitted));
                    if(excess<=up(required_multiple*error))proof.explained[row]|=tone_bit;
                }
            }
            // Independent per-tone frequency intervals form a Cartesian
            // family. Sum the minima without treating any tone's winning
            // frequency as evidence against the others.
            for(unsigned k=0;k<3;++k) {
                continuing_lower[k]=std::max(0.L,down(std::hypot(continuing_lower[k],tone_continuing[k])));
                terminal_upper[k]=up(std::hypot(terminal_upper[k],tone_terminal[k]));
            }
        }
        auto cell_margin=signed_margin;
        for(unsigned k=0;k<3;++k)
            cell_margin=std::min(cell_margin,down(continuing_lower[k]/terminal_upper[k]));
        if(!(cell_margin>required_multiple))return {};
        proof.margin=cell_margin;
        return proof;
    };

    auto minimum=infinity;
    std::array<std::uint8_t,maximum_data_apertures> explained{};
    const auto combine=[&](const CellProof& proof) {
        minimum=std::min(minimum,proof.margin);
        for(std::size_t row=0;row<data.size();++row)explained[row]|=proof.explained[row];
    };
    prepare_workers();
    if(workers_&&cells_.size()>1) {
        cell_proofs_.resize(cells_.size());
        std::atomic<bool> rejected=false;
        // The prepared PCM, basis, and fixed candidate geometry are
        // immutable for this batch. Each helper owns one result index.
        // The pool joins the last executing chunk before returning, so a
        // canceled or failed batch cannot leave any references behind.
        const bool completed=workers_->for_each(cells_.size(),[&](std::size_t index) {
            if(rejected.load(std::memory_order_relaxed))return;
            const auto proof=score_cell(cells_[index]);
            if(!proof)rejected.store(true,std::memory_order_relaxed);
            else cell_proofs_[index]=*proof;
        },stop);
        if(!completed||rejected.load(std::memory_order_relaxed)||stop.stop_requested())return {};
        for(const auto& proof:cell_proofs_)combine(proof);
    } else {
        for(const auto& cell:cells_) {
            const auto proof=score_cell(cell);
            if(!proof)return {};
            combine(*proof);
        }
    }
    // Any DATA tone incompatible with every terminal-tone explanation
    // vetoes the unit. No claim of arbitrary nulled DATA is made: the
    // mandatory guard proof excludes complete continuing legal groups.
    const auto all_tones=static_cast<std::uint8_t>((1U<<config_.tone_count)-1);
    const bool short_compatible=settled_data&&std::ranges::all_of(std::span(explained).first(data.size()),
        [all_tones](auto mask){return mask==all_tones;});
    if(config_.tone_count==2&&config_.binary_causal_calibration)
        return binary_causal_margin(frame,key,first_symbol,signed_windows,short_compatible,minimum,stop);
    if(short_compatible)return minimum;
    if(!config_.calibration_prefix_slots)return {};
    const auto causal=quaternary_causal_margin(frame,signed_windows,data_apertures,stop);
    return causal?std::optional(std::min(minimum,*causal)):std::nullopt;
}

std::optional<long double> SameBandTerminal::quaternary_causal_margin(const StreamTerminal& frame,
    const SignedWindows& signed_windows,std::span<const TerminalProbeWindow> data_apertures,
    std::stop_token stop) {
    using namespace calibration;
    const auto resolution=config_.extra_disturbance_rms_upper.value_or(infinity);
    const auto rate=config_.sample_rate;
    const auto nominal=static_cast<long double>(rate)*symbol_period;
    const auto samples_per_slot=nominal/(1.L+config_.carrier_offset_hz/acoustic_center_hz);
    const auto calibration_first=static_cast<long double>(frame.terminal_start_raw.first_start)-
        public_word.size()*nominal/(1.L-config_.clock_ppm*1.e-6L);
    if(!allowance(resolution)||!(calibration_first>=0.L)||!(samples_per_slot>0.L))return {};
    if(!quaternary_pilot_) {
        quaternary_pilot_=fit_quaternary_transition(frame.raw.samples,frame.raw.first_tick,
            {calibration_first,samples_per_slot,rate},stop);
        if(!quaternary_pilot_)return {};
    }
    const auto& fit=*quaternary_pilot_;
    const auto halo=matcher_.fsk_filter_padding();
    const auto first_marker_slot=public_word.size()+config_.calibration_prefix_slots;
    const auto project=[&](TerminalProbeWindow w,std::span<const float> pcm,bool measured) {
        std::vector<float> filtered(w.past_last-w.first);
        TerminalToneGrid grid{w.first+(w.past_last-w.first)/2};
        for(auto& hertz:grid.hertz)hertz+=carrier_center_hz_;
        std::vector<TerminalToneBasisRow> basis(filtered.size());
        if(!matcher_.filter_signed_tones(pcm,filtered,stop)||
           !prepare_terminal_tone_basis(basis,w.first,rate,grid))
            return std::optional<TerminalToneObservation>{};
        long double peak=0.L;
        for(auto x:pcm)peak=std::max(peak,std::abs(static_cast<long double>(x)));
        const auto numeric=matcher_.signed_tone_filter_roundoff_upper(peak);
        const auto quantization=measured?up(resolution*matcher_.signed_tone_filter_l1_upper()):0.L;
        const auto error=up(up(numeric+quantization)*std::sqrt(static_cast<long double>(filtered.size())));
        return project_terminal_tone_basis(filtered,basis,error,4);
    };
    const auto observe=[&](TerminalProbeWindow w) {
        if(w.first<halo||w.past_last<=w.first)return std::optional<TerminalToneObservation>{};
        const auto pcm=input(frame.raw,w.first-halo,w.past_last-w.first+2*halo);
        return pcm?project(w,*pcm,true):std::nullopt;
    };
    const auto predict=[&](TerminalProbeWindow w,bool public_pilot) {
        std::vector<float> pcm(w.past_last-w.first+2*halo);
        const auto valid=public_pilot?predict_quaternary_public(fit,pcm,w.first-halo,stop):
            predict_quaternary_marker(fit,pcm,w.first-halo,first_marker_slot,stop);
        return valid?project(w,pcm,false):std::nullopt;
    };

    std::array<long double,4> hold_error{};
    for(std::size_t slot=quaternary_closing_pilot_slots-word_holdouts;slot<quaternary_closing_pilot_slots;++slot) {
        const auto first=std::ceil(calibration_first+slot*samples_per_slot)+halo+8;
        const auto past=std::floor(calibration_first+(slot+1)*samples_per_slot)-halo-8;
        if(!(first>=halo&&past>first&&past<largest))return {};
        const TerminalProbeWindow w{static_cast<std::uint64_t>(first),static_cast<std::uint64_t>(past)};
        const auto y=observe(w),p=predict(w,true);
        if(!y||!p)return {};
        for(unsigned tone=0;tone<hold_error.size();++tone) {
            const auto error=up(std::abs(y->amplitude[tone]-p->amplitude[tone])+
                y->tone_coefficient_l2_radius[tone]+p->tone_coefficient_l2_radius[tone]);
            hold_error[tone]=std::max(hold_error[tone],error);
        }
    }

    std::array<Complex,4> gain{};
    std::array<long double,4> scale{};
    constexpr unsigned gain_apertures=2;
    for(const auto& sign:signed_windows)for(unsigned i=0;i<gain_apertures;++i) {
        const auto y=observe(sign[i]),p=predict(sign[i],false);
        if(!y||!p)return {};
        for(unsigned tone=0;tone<gain.size();++tone) {
            gain[tone]+=std::conj(p->amplitude[tone])*y->amplitude[tone];
            scale[tone]+=std::norm(p->amplitude[tone]);
        }
    }
    for(unsigned tone=0;tone<gain.size();++tone) {
        if(!(scale[tone]>0.L))return {};
        gain[tone]/=scale[tone];
    }

    std::array<long double,4> gain_error{},legal_lower;
    legal_lower.fill(infinity);
    for(const auto& sign:signed_windows)for(unsigned i=gain_apertures;i<sign.size();++i) {
        const auto y=observe(sign[i]),p=predict(sign[i],false);
        if(!y||!p)return {};
        for(unsigned tone=0;tone<gain.size();++tone) {
            const auto wanted=gain[tone]*p->amplitude[tone];
            const auto error=up(std::abs(y->amplitude[tone]-wanted)+y->tone_coefficient_l2_radius[tone]+
                std::abs(gain[tone])*p->tone_coefficient_l2_radius[tone]);
            gain_error[tone]=std::max(gain_error[tone],error);
            const auto lower=down((std::abs(wanted)-error)/terminal_probe_gain(4));
            legal_lower[tone]=std::min(legal_lower[tone],lower);
        }
    }

    // The signed and public holdouts allocate the closed-waveform error
    // before looking at DATA. Charge it once for model consistency and
    // separately require physical reserve against the continuing tones.
    auto margin=infinity;
    const auto fit_factor=up(1.L+fit.signed_prediction_factor*std::sqrt(fit.fitted_slots));
    for(const auto w:data_apertures) {
        const auto y=observe(w),p=predict(w,false);
        if(!y||!p)return {};
        for(unsigned tone=0;tone<gain.size();++tone) {
            const auto error=std::abs(y->amplitude[tone]-gain[tone]*p->amplitude[tone]);
            const auto prediction_roundoff=up(quaternary_interpolation_l2_upper*
                matcher_.signed_tone_filter_l1_upper()*p->nominal_tone_operator_upper[tone]*
                fit.fit_prediction_roundoff_l2_upper);
            const auto enclosure=up(fit_factor*hold_error[tone]+gain_error[tone]+
                std::abs(gain[tone])*up(p->tone_coefficient_l2_radius[tone]+prediction_roundoff)+
                y->tone_coefficient_l2_radius[tone]);
            if(down(error)>enclosure)return {};
            margin=std::min(margin,down(legal_lower[tone]/enclosure));
        }
    }
    return margin>required_multiple?std::optional(margin):std::nullopt;
}

std::optional<long double> SameBandTerminal::binary_causal_margin(const StreamTerminal& frame,
    const Key& key,std::uint64_t first_symbol,const SignedWindows& signed_windows,
    bool short_compatible,long double margin,std::stop_token stop) {
    const auto sample_resolution=config_.extra_disturbance_rms_upper.value_or(infinity);
    const auto first=boundary(key,first_symbol),past=boundary(key,first_symbol+2*group_slots);
    if(!first||!past||!allowance(sample_resolution))return {};
    const auto phase_reference=first->first_start+(past->last_start-first->first_start)/2;
    const auto midpoint=[](TerminalProbeWindow w){return w.first+(w.past_last-w.first)/2;};
    const auto halo=matcher_.fsk_filter_padding();
    const long double frequency_half=config_.carrier_error_hz;
    const auto cells=std::max(1.L,std::ceil(2.L*frequency_half/frequency_quantum));
    if(cells>=largest)return {};
    const auto frequency_count=static_cast<std::uint64_t>(cells);
    const auto frequency_delta=2.L*frequency_half/cells;
    using namespace calibration;
    constexpr unsigned memory=8;
    constexpr auto pilot_slots=public_word.size();
    const long double nominal=static_cast<long double>(config_.sample_rate)*symbol_period_numerator/symbol_period_denominator;
    const long double scale=1.L+config_.carrier_offset_hz/acoustic_center_hz;
    const auto samples_per_slot=nominal/scale;
    // Put the common observation mesh no later than any carried epoch.
    // The observed path delay within this grid is part of the causal fit.
    const auto early_pilot=static_cast<long double>(key.first)-
        pilot_slots*nominal/(1.L-config_.clock_ppm*1.e-6L);
    const auto fits=[&](unsigned groups_earlier){
        return fit_binary_transition(frame.raw.samples,frame.raw.first_tick,
            {early_pilot-groups_earlier*group_slots*samples_per_slot,samples_per_slot,config_.sample_rate},memory,stop);
    };
    if(!binary_pilot_||!binary_previous_pilot_) {
        auto fit=fits(0),hold=fits(1);
        if(!fit||!hold)return {};
        binary_pilot_=std::move(fit);
        binary_previous_pilot_=std::move(hold);
    }
    const auto* fit=&*binary_pilot_;
    const auto* hold=&*binary_previous_pilot_;
    const auto rebase=[&](TerminalProbeWindow w,std::span<const float> signal,bool physical_adc) {
        TerminalToneGrid grid{midpoint(w),{tone_frequency_hz(0,2)+carrier_center_hz_,
            tone_frequency_hz(1,2)+carrier_center_hz_},2};
        std::vector<float> filtered(w.past_last-w.first);
        if(!matcher_.filter_signed_tones(signal,filtered,stop))return std::optional<TerminalToneObservation>{};
        std::vector<TerminalToneBasisRow> basis(filtered.size());
        if(!prepare_terminal_tone_basis(basis,w.first,config_.sample_rate,grid))
            return std::optional<TerminalToneObservation>{};
        long double peak=0.L;
        for(auto sample:signal)peak=std::max(peak,std::abs(static_cast<long double>(sample)));
        const auto quantization=physical_adc?up(sample_resolution*matcher_.signed_tone_filter_l1_upper()):0.L;
        const auto per_sample=up(quantization+matcher_.signed_tone_filter_roundoff_upper(peak));
        const auto l2=up(per_sample*std::sqrt(static_cast<long double>(filtered.size())));
        return project_terminal_tone_basis(filtered,basis,l2,2);
    };
    const auto measure=[&](TerminalProbeWindow w) {
        const auto raw=input(frame.raw,w.first-halo,w.past_last-w.first+2*halo);
        if(!raw)return std::optional<TerminalToneObservation>{};
        return rebase(w,*raw,true);
    };
    const auto predicted=[&](const BinaryTransitionFit& model,TerminalProbeWindow w,int groups_earlier,bool pilot){
        std::vector<float> values(w.past_last-w.first+2*halo);
        const auto okay=pilot?predict_binary_public(model,values,w.first-halo,stop):
            predict_binary_marker(model,values,w.first-halo,pilot_slots+groups_earlier*group_slots,stop);
        if(!okay)return std::optional<TerminalToneObservation>{};
        return rebase(w,values,false);
    };
    // Disjoint public observations qualify the local model envelope. They
    // cannot bound a hidden new interferer or independently moving paths.
    std::array<long double,2> hold_error{};
    for(const auto* model:{&*fit,&*hold})for(unsigned row=0;row<word_holdouts;++row) {
        const auto center_slot=pilot_slots-word_holdouts+row;
        const auto a=static_cast<std::uint64_t>(std::ceil(model->grid.first_pilot_tick+center_slot*samples_per_slot));
        const auto b=static_cast<std::uint64_t>(std::floor(model->grid.first_pilot_tick+(center_slot+1)*samples_per_slot));
        // Independent final public slots, retaining the real centered filter and the
        // four interpolation samples on both ends of the known public waveform.
        if(b<=a+2*halo+16)return {};
        const TerminalProbeWindow w{a+halo+8,b-halo-8};
        const auto y=measure(w),p=predicted(*model,w,0,true);
        if(!y||!p)return {};
        for(unsigned tone=0;tone<2;++tone)
            hold_error[tone]=std::max(hold_error[tone],up(std::abs(y->amplitude[tone]-p->amplitude[tone])+
                y->tone_coefficient_l2_radius[tone]+p->tone_coefficient_l2_radius[tone]));
    }
    std::array<std::complex<long double>,2> gain{};
    std::array<long double,2> gain_power{};
    for(unsigned sign=0;sign<2;++sign)for(unsigned row=0;row<signed_apertures-1;++row) {
        const auto p=predicted(*fit,signed_windows[sign][row],0,false);
        const auto y=measure(signed_windows[sign][row]);
        if(!p||!y)return {};
        for(unsigned tone=0;tone<2;++tone) {
            gain[tone]+=std::conj(p->amplitude[tone])*y->amplitude[tone];
            gain_power[tone]+=std::norm(p->amplitude[tone]);
        }
    }
    for(unsigned tone=0;tone<2;++tone) {
        if(!(gain_power[tone]>0.L))return {};
        gain[tone]/=gain_power[tone];
    }
    std::array<long double,2> independent_gain_error{},gain_radius{};
    for(unsigned sign=0;sign<2;++sign) {
        const auto row=signed_apertures-1;
        const auto p=predicted(*fit,signed_windows[sign][row],0,false);
        const auto y=measure(signed_windows[sign][row]);
        if(!p||!y)return {};
        for(unsigned tone=0;tone<2;++tone) {
            const auto amplitude=std::abs(p->amplitude[tone]);
            if(!(amplitude>0.L))return {};
            const auto error=up(std::abs(y->amplitude[tone]-gain[tone]*p->amplitude[tone])+
                y->tone_coefficient_l2_radius[tone]+std::abs(gain[tone])*p->tone_coefficient_l2_radius[tone]);
            independent_gain_error[tone]=std::max(independent_gain_error[tone],error);
            gain_radius[tone]=std::max(gain_radius[tone],up(error/amplitude));
        }
    }

    // Sweep overlapping stable-geometry apertures through the entire DATA union,
    // including the samples immediately after both actual sign reversals.
    for(unsigned run=0;run<2;++run) {
        const auto begin=boundary(key,first_symbol+run*group_slots+guard_slots);
        const auto end=boundary(key,first_symbol+(run+1)*group_slots);
        if(!begin||!end)return {};
        const auto width=symbol_samples_rounded(config_.sample_rate);
        const auto through=std::min(end->last_start,past->last_start);
        if(through<begin->first_start||through-begin->first_start<width)return {};
        const auto final_first=through-width;
        for(auto a=begin->first_start;;a+=std::min<std::uint64_t>(width/2,final_first-a)) {
            if(stop.stop_requested())return {};
            const TerminalProbeWindow w{a,a+width};
            const auto y=measure(w),p=predicted(*fit,w,0,false),q=predicted(*hold,w,1,false);
            if(!y||!p||!q)return {};
            for(unsigned tone=0;tone<2;++tone) {
                const auto error=std::abs(y->amplitude[tone]-gain[tone]*p->amplitude[tone]);
                const auto shift=up(std::abs(p->amplitude[tone]-q->amplitude[tone])+
                    2.L*p->tone_coefficient_l2_radius[tone]+q->tone_coefficient_l2_radius[tone]);
                const auto allowance=up((1.L+fit->signed_prediction_factor*std::sqrt(fit->fitted_slots))*
                    hold_error[tone]+std::abs(gain[tone])*shift+independent_gain_error[tone]+
                    y->tone_coefficient_l2_radius[tone]);
                // The closed model must first explain the independent observation within
                // its calibrated enclosure. The safety factor applies to separation from
                // lawful continuation, not to the closed model's residual.
                if(down(error)>allowance)return {};
            }
            if(a==final_first)break;
        }
    }
    if(short_compatible)return margin;

    // These late cuts must see one steady terminal sign after the full
    // causal support and before the next sign under the entire epoch family.
    // Centered tone coefficients then project away the unknown signed marker
    // and a stationary same-tone nuisance without a fitted marker subtraction.
    constexpr auto late_count=pilot_slots-memory-2;
    struct LateRow {
        std::array<Complex,2> observed,legal;
        std::array<long double,2> observation_radius{},legal_radius{};
        std::uint64_t center{},span{};
    };
    const auto causal_depth=static_cast<std::uint64_t>(std::ceil(
        memory*nominal/(1.L-config_.clock_ppm*1.e-6L)));
    auto guard_margin=infinity;
    const auto legal_factor=std::max(fit->legal_prediction_factor,hold->legal_prediction_factor);
    for(unsigned run=0;run<2;++run) {
        auto legal=*fit,earlier_legal=*hold;
        const auto guard=first_symbol+run*group_slots;
        const auto sign_group=(guard/group_slots)*group_slots;
        const auto sign_first=boundary(key,std::max<std::uint64_t>(sign_group,terminal_probe_coded_symbols));
        const auto sign_past=boundary(key,sign_group+group_slots);
        if(!sign_first||!sign_past||sign_first->last_start>largest-causal_depth-halo||
           sign_past->first_start<halo)return {};
        const auto settled=sign_first->last_start+causal_depth+halo;
        const auto before_next=sign_past->first_start-halo;
        const auto relative=pilot_slots+guard;
        legal.grid.first_pilot_tick+=relative*samples_per_slot;
        earlier_legal.grid.first_pilot_tick+=(relative+group_slots)*samples_per_slot;
        std::array<LateRow,late_count> rows;
        for(unsigned j=0;j<rows.size();++j) {
            const auto slot=memory+1+j;
            const auto first=static_cast<std::uint64_t>(std::ceil(legal.grid.first_pilot_tick+slot*samples_per_slot));
            const auto past=static_cast<std::uint64_t>(std::floor(legal.grid.first_pilot_tick+(slot+1)*samples_per_slot));
            if(past<=first+2*halo+16)return {};
            const TerminalProbeWindow w{first+halo+8,past-halo-8};
            if(w.first<settled||w.past_last>before_next)return {};
            const auto y=measure(w),l=predicted(legal,w,0,true),m=predicted(earlier_legal,w,0,true);
            if(!y||!l||!m)return {};
            auto& row=rows[j];
            row.center=midpoint(w);
            row.span=w.past_last-w.first;
            for(unsigned tone=0;tone<2;++tone) {
                const auto model_error=std::sqrt(fit->fitted_slots)*hold_error[tone];
                row.observed[tone]=y->amplitude[tone];
                row.legal[tone]=l->amplitude[tone];
                row.observation_radius[tone]=up(hold_error[tone]+y->tone_coefficient_l2_radius[tone]);
                row.legal_radius[tone]=up(legal_factor*model_error+std::abs(l->amplitude[tone]-m->amplitude[tone])+
                    2.L*l->tone_coefficient_l2_radius[tone]+m->tone_coefficient_l2_radius[tone]);
            }
        }
        long double lower=0.L,upper=0.L;
        for(unsigned tone=0;tone<2;++tone) {
            auto min_lower=infinity,min_upper=infinity;
            const auto gain_lower=std::max(0.L,down(std::abs(gain[tone])-gain_radius[tone]));
            for(std::uint64_t cell=0;cell<frequency_count;++cell) {
                if(stop.stop_requested())return {};
                const auto center=-frequency_half+(cell+.5L)*frequency_delta;
                const auto half=up(frequency_delta/2.L+8.L*std::numeric_limits<long double>::epsilon()*frequency_half);
                const auto f=tone_frequency_hz(tone,2)+carrier_center_hz_+center;
                std::array<Complex,late_count> seen{},law{};
                Complex mean_seen{},mean_law{};
                long double seen_error=0.L,law_error=0.L;
                for(unsigned j=0;j<rows.size();++j) {
                    const auto& row=rows[j];
                    const auto time=(static_cast<long double>(row.center)-phase_reference)/config_.sample_rate;
                    const auto rotor=std::polar(1.L,-tau*f*time);
                    const auto depth=static_cast<long double>(row.span)/config_.sample_rate/2.L;
                    const auto within=up(tau*(half*std::abs(time)+2.L*(std::abs(center)+half)*depth));
                    seen[j]=rotor*row.observed[tone];
                    law[j]=rotor*row.legal[tone];
                    mean_seen+=seen[j]/static_cast<long double>(late_count);
                    mean_law+=law[j]/static_cast<long double>(late_count);
                    seen_error=up(std::hypot(seen_error,up(row.observation_radius[tone]+within*std::abs(seen[j]))));
                    law_error=up(std::hypot(law_error,up(row.legal_radius[tone]+within*std::abs(law[j]))));
                }
                long double seen_norm=0.L,law_norm=0.L;
                for(unsigned j=0;j<rows.size();++j) {
                    seen_norm=std::hypot(seen_norm,std::abs(seen[j]-mean_seen));
                    law_norm=std::hypot(law_norm,std::abs(law[j]-mean_law));
                }
                const auto closed_upper=up(seen_norm+seen_error);
                const auto legal_lower=down(gain_lower*std::max(0.L,down(law_norm-law_error)));
                // Continuing alternatives take the infimum of their lower
                // bounds. The terminal union needs a positive explanation in
                // only one cell, supported by the independent signed marker.
                min_lower=std::min(min_lower,std::max(0.L,down(legal_lower-closed_upper)));
                min_upper=std::min(min_upper,closed_upper);
            }
            lower=std::max(0.L,down(std::hypot(lower,min_lower)));
            upper=up(std::hypot(upper,min_upper));
        }
        const auto margin=down(lower/upper);
        guard_margin=std::min(guard_margin,margin);
    }
    if(!(guard_margin>required_multiple))return {};
    return std::min(margin,guard_margin);
}

TerminalObservation SameBandTerminal::observe(const StreamTerminal& frame,std::stop_token stop) {
    Key candidate{frame.close_group,frame.terminal_start_raw.first_start,frame.terminal_start_raw.last_start};
    if(config_.calibration_prefix_slots) {
        const auto marker=boundary(candidate,config_.calibration_prefix_slots);
        if(!marker)return {};
        candidate.first=marker->first_start;
        candidate.last=marker->last_start;
    }
    if(!key_||*key_!=candidate) {
        interrupt();
        key_=candidate;
    }
    if(result_.completion_tick||stop.stop_requested())return result_;
    if(!config_.extra_disturbance_rms_upper||frame.raw.samples.size()>largest-frame.raw.first_tick||
       candidate.first>candidate.last)return result_;
    const auto raw_past=frame.raw.first_tick+frame.raw.samples.size();
    if(cells_.empty()) {
        if(candidate.last-candidate.first>=symbol_tick(config_.sample_rate,group_slots))return result_;
        // Inclusive adjoining cells cover the complete admitted epoch
        // interval, including possible continuous sub-sample starts.
        const auto quantum=std::max<std::uint64_t>(1,config_.sample_rate/1000);
        for(auto a=candidate.first;;) {
            const auto b=a+std::min(quantum,candidate.last-a);
            cells_.push_back({candidate.group,a,b});
            if(b==candidate.last)break;
            a=b;
        }
    }
    if(signature_==Signature::waiting&&!signed_cell_) {
        const auto first=boundary(candidate,1),phase=boundary(candidate,2),past=boundary(candidate,4);
        const auto through=boundary(candidate,5);
        if(first&&past&&phase&&through&&through->last_start<=largest-config_.maximum_path_samples&&
           raw_past>=through->last_start+config_.maximum_path_samples) {
            const auto phase_reference=phase->first_start+(phase->last_start-phase->first_start)/2;
            if(prepare_band(frame,first->first_start,past->last_start,phase_reference,stop)) {
                for(const auto& cell:cells_) {
                    if(stop.stop_requested())return result_;
                    if(signature(frame,cell,stop)==Signature::present) {
                        signed_cell_=cell;
                        signature_=Signature::present;
                        break;
                    }
                }
            }
            if(signature_==Signature::waiting&&!stop.stop_requested())signature_=Signature::missing;
        }
    }
    for(;;++unit_) {
        const auto first_symbol=data_per_group+group_slots*unit_,next=first_symbol+group_slots;
        const auto lookahead=next+group_slots;
        if(lookahead>active_terminal_symbol_count||stop.stop_requested())break;
        const auto boundary_past=boundary(candidate,lookahead);
        const auto support=matcher_.fsk_filter_padding()+
            (config_.tone_count==4?config_.maximum_path_samples:0);
        if(!boundary_past||boundary_past->last_start>largest-support||
           raw_past<boundary_past->last_start+support)break;
        const auto first_delta=symbol_tick(config_.sample_rate,first_symbol);
        const auto last_delta=symbol_tick(config_.sample_rate,next);
        if(last_delta>largest-candidate.last)break;
        // Both complete groups are tested under every cell. Their observed
        // union covers this contiguous credit span even for the earliest
        // admissible start, whose next group begins before our nominal end.
        const auto first=candidate.last+first_delta,past=candidate.last+last_delta;
        const auto raw=input(frame.raw,first,past-first);
        const auto tested=raw?exclude_unit(frame,candidate,first_symbol,stop):std::nullopt;
        if(!tested||stop.stop_requested()) {
            ledger_.interrupt();
            result_={};
            result_.outcome=TerminalOutcome::continuing_or_ambiguous;
            continue;
        }
        result_.minimum_margin=result_.credited_ticks?std::min(result_.minimum_margin,*tested):*tested;
        credited_.assign(raw->begin(),raw->end());
        const auto done=ledger_.observe({first,1,credited_},{first,past},detail::SsbPublicPresence::absent);
        result_.credited_ticks=ledger_.elapsed_input_ticks();
        result_.completion_tick=ledger_.completion_tick();
        result_.outcome=done?TerminalOutcome::complete:TerminalOutcome::scored_absent;
        if(done)break;
    }
    return result_;
}

std::size_t SameBandTerminal::workspace_bytes() const noexcept {
    const auto slot=symbol_samples_ceil(config_.sample_rate);
    // Two ten-row fits, independent replay of both fits, or the fit's
    // twenty receive rows. At most one pair of filtered native work buffers
    // and one basis of seven slots are used while projecting an aperture.
    const auto causal_workspace=config_.binary_causal_calibration?
        40*slot*sizeof(double)+signed_aperture_slots*slot*(sizeof(TerminalToneBasisRow)+2*sizeof(float))+
            2*matcher_.fsk_filter_padding()*sizeof(float):0;
    const auto quaternary_workspace=config_.calibration_prefix_slots?
        (quaternary_closing_pilot_slots+28)*slot*sizeof(double)+
            signed_aperture_slots*slot*(sizeof(TerminalToneBasisRow)+2*sizeof(float))+
            2*matcher_.fsk_filter_padding()*sizeof(float):0;
    const auto shared=sizeof(*this)+causal_workspace+quaternary_workspace+matcher_.workspace_bytes()+filtered_.capacity()*sizeof(float)+
        (marker_stack_.capacity()+signed_samples_.capacity())*sizeof(float)+
        basis_.capacity()*sizeof(TerminalToneBasisRow)+cells_.capacity()*sizeof(Key)+
        credited_.capacity()*sizeof(std::complex<double>)+cell_proofs_.capacity()*sizeof(CellProof);
    const auto helpers=workers_?workers_->reserved_bytes(worker_stack_bytes_):0;
    const auto limit=std::numeric_limits<std::size_t>::max();
    return helpers>limit-shared?limit:shared+helpers;
}

unsigned SameBandTerminal::worker_budget() const noexcept {
    return workers_?workers_->worker_budget():1U;
}

unsigned SameBandTerminal::started_helpers() const {
    return workers_?workers_->started_helpers():0U;
}
} // namespace datapump::fast::fsk::active
