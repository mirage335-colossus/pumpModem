#include "datapump/fast/simulation.hpp"
#include "datapump/background_noise.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/resampler.hpp"
#include "fsk_schedule.hpp"
#include "moving_ofdm_schedule.hpp"
#include "room_calibration.hpp"
#include "search_fft.hpp"
#include "simulation_details.hpp"
#include "../channel_random_process.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <numbers>
#include <random>
#include <sstream>
#include <utility>
#include <vector>

namespace datapump::fast {
namespace {

using Complex = std::complex<double>;
using channel_model::detail::FixedGaussianRay;
namespace transform = modem::detail::search_fft;
constexpr double tau = 2 * std::numbers::pi;
constexpr std::size_t chunk_samples = 1024;

bool in_range(double value, double lo, double hi) {
    return std::isfinite(value) && value >= lo && value <= hi;
}

double relative_shift_ppm(const ChannelAssumptions& settings) {
    if (settings.shift_hz == 0) return 0;
    return settings.shared_reference ? settings.baseband_ppm : settings.shift_ppm;
}

double propagation_frequency_allowance(const SimulationSettings& settings) {
    return 3. * settings.doppler_hz * settings.margin + detail::selective_am_sideband_hz(settings);
}

double relative_clock_bound(const ChannelAssumptions& settings) {
    return settings.baseband_ppm / (1 - settings.baseband_ppm * .5e-6);
}

double nominal_signal_power(const Profile& profile) {
    // Unit-energy mapper reference. Short source/marker mixes can have a
    // different actual RMS, and physical capture adds its own response.
    return profile.acoustic_ofdm ? std::pow(profile.amplitude / 4.5, 2)
                                 : .5 * profile.amplitude * profile.amplitude;
}

using detail::NoisePole;
// Power relative to the -124.91 dBFS/Hz broadband component. Fit to
// native shared capture during active digital silence at 95% / 19%.
constexpr std::array cable_noise_poles{
    NoisePole{1.,41900.}, NoisePole{190.,8.38}, NoisePole{1327.,1.37}};

std::span<const NoisePole> noise_poles(NoiseSpectrum spectrum) {
    if(spectrum==NoiseSpectrum::audio_cable)return cable_noise_poles;
    if(spectrum==NoiseSpectrum::speakers_microphone)return detail::room_noise_poles;
    return {};
}

double pole_coefficient(double corner_hz, double sample_rate) {
    return std::exp(-tau * corner_hz / sample_rate);
}

double noise_power_ratio(std::span<const NoisePole> poles, double frequency, double sample_rate) {
    double ratio = 1.;
    for (const auto [corner, power, center] : poles) {
        const auto a = pole_coefficient(corner,sample_rate);
        const auto dc = (1-a)*(1-a);
        const auto response=[&](double offset) {
            const auto sine=std::sin(std::numbers::pi*offset/sample_rate);
            return dc/(dc+4*a*sine*sine);
        };
        ratio += power * response(frequency-center);
        if(center!=0.)ratio+=power*response(frequency+center);
    }
    return ratio;
}

double mean_noise_power_ratio(std::span<const NoisePole> poles,double low,double high,double sample_rate) {
    double ratio=1.;
    for(const auto [corner,power,center]:poles) {
        const auto decay=pole_coefficient(corner,sample_rate);
        const auto scale=(1.-decay)/(1.+decay);
        // Integral of the discrete pole power response. Integrating these
        // narrow peaks avoids undersampling a resonant contribution to C/N0.
        const auto angle=[&](double f) {
            const auto phase=std::numbers::pi*f/sample_rate;
            return std::atan2(std::sin(phase),scale*std::cos(phase));
        };
        const auto area=[&](double shift) {
            return (angle(high-shift)-angle(low-shift))*scale*sample_rate/std::numbers::pi;
        };
        ratio+=power*(area(center)+(center!=0.?area(-center):0.))/(high-low);
    }
    return ratio;
}

// Single-pass frequency response fitted to the square root of the
// measured 44.1 kHz sound-card conversion response. The 48 kHz cable
// path is effectively flat. Taps run from center to outermost.
constexpr std::array audio_44100_half_taps{
     .8498255823,    .1433364497,  -.1242170994,   .09652149872,  -.06531114912,
     .0356984214,   -.01167092321, -.004631997785, .01304412738,  -.0149647055,
     .01263909301,  -.008401614,    .00410429397, -.0008437929988,-.001022966953,
     .001669653643, -.00152456733,  .001033984118,-.0005221472467,.0001520686515,
     .00004375886058,-.0001053733991,.00009303084469,-.00005622647718,.00002339197629};
constexpr auto conversion_filter_radius=audio_44100_half_taps.size()-1;
constexpr auto conversion_filter_size=2*conversion_filter_radius+1;

double audio_44100_power_gain(double frequency) {
    const auto phase = tau * frequency / 44100.;
    double gain=audio_44100_half_taps.front();
    for(std::size_t i=1;i<audio_44100_half_taps.size();++i)
        gain+=2.*audio_44100_half_taps[i]*std::cos(phase*i);
    return gain*gain;
}

class AudioConversionFilter {
public:
    double process(double input) {
        cursor_=cursor_?cursor_-1:conversion_filter_size-1;
        history_[cursor_]=history_[cursor_+conversion_filter_size]=input;
        const auto center=cursor_+conversion_filter_radius;
        double output=audio_44100_half_taps.front()*history_[center];
        for(std::size_t i=1;i<audio_44100_half_taps.size();++i)
            output+=audio_44100_half_taps[i]*(history_[center-i]+history_[center+i]);
        return output;
    }
private:
    std::array<double,2*conversion_filter_size> history_{};
    std::size_t cursor_=0;
};

class ColoredNoise {
public:
    ColoredNoise(double variance, double sample_rate,std::span<const NoisePole> model)
        :poles_(model.size()),random_({.mode=background_noise::Mode::RelativeWatts,.value=variance,
                  .reference_mean_square=1.,.reference_watts=1.}) {
        for(std::size_t i=0;i<poles_.size();++i) {
            const auto [corner,power,center]=model[i];
            auto& pole=poles_[i];
            pole.a=pole_coefficient(corner,sample_rate);
            pole.rotating=center!=0.;
            pole.angle=tau*center/sample_rate;
            pole.step=std::polar(pole.a,pole.angle);
            // The real projection of a rotating complex pole contributes
            // equally at the positive and negative center frequencies.
            const auto drive_power=pole.rotating?2.*power:power;
            pole.drive=std::sqrt(drive_power)*(1.-pole.a);
            pole.power=drive_power*(1.-pole.a)/(1.+pole.a);
            const auto real=normal();
            const auto imag=pole.rotating?normal():0.;
            pole.state=std::sqrt(pole.power)*Complex{real,imag};
        }
    }

    double next() {
        double sample=normal();
        for(auto& pole:poles_) {
            const auto real=normal();
            if(pole.rotating)pole.state=pole.step*pole.state+pole.drive*Complex{real,normal()};
            else pole.state=pole.a*pole.state.real()+pole.drive*real;
            sample+=pole.state.real();
        }
        return sample;
    }

    double covariance(std::size_t lag) const {
        double value=lag==0?1.:0.;
        for(const auto& pole:poles_)value+=pole.power*std::pow(pole.a,lag)*std::cos(pole.angle*lag);
        return value*random_.variance();
    }

    std::size_t workspace_bytes() const {return poles_.capacity()*sizeof(Pole);}

private:
    double normal() {
        if(spare_)return *std::exchange(spare_,std::nullopt);
        double x,y,s;
        do {
            x=random_.real()/random_.peak();
            y=random_.real()/random_.peak();
            s=x*x+y*y;
        } while(s==0.||s>=1.);
        const auto scale=std::sqrt(-2.*std::log(s)*random_.variance()/s);
        spare_=y*scale;
        return x*scale;
    }
    struct Pole { double a,drive,power,angle; Complex step,state; bool rotating; };
    std::vector<Pole> poles_;
    background_noise::Generator random_;
    std::optional<double> spare_;
};

double conversion_filtered_variance(double white_variance,const std::optional<ColoredNoise>& noise) {
    const auto coefficient=[](std::size_t i) {
        return audio_44100_half_taps[i<conversion_filter_radius?conversion_filter_radius-i:i-conversion_filter_radius];
    };
    double sum=0.;
    for(std::size_t lag=0;lag<conversion_filter_size;++lag) {
        double autocorrelation=0.;
        for(std::size_t i=lag;i<conversion_filter_size;++i)
            autocorrelation+=coefficient(i)*coefficient(i-lag);
        const auto covariance=noise?noise->covariance(lag):(lag==0?white_variance:0.);
        sum+=(lag==0?1.:2.)*autocorrelation*covariance;
    }
    return sum;
}

std::vector<float> room_taps() {
    std::vector<float> result(detail::room_impulse.size());
    std::ranges::transform(detail::room_impulse,result.begin(),[](auto tap) {
        return static_cast<float>(tap*detail::room_impulse_scale);
    });
    return result;
}

// The measured 48 kHz response supplies the same frequency reference to
// C/N0 admission at each modem rate. Sample it densely once for every case.
double room_power_gain(double frequency) {
    constexpr auto size=std::bit_ceil(2*detail::room_impulse.size());
    static const auto power=[] {
        std::vector<std::complex<float>> spectrum(size);
        const auto taps=room_taps();
        std::copy(taps.begin(),taps.end(),spectrum.begin());
        transform::fft(spectrum,false,transform::FloatPlan(size));
        std::vector<double> result(size/2+1);
        std::transform(spectrum.begin(),spectrum.begin()+result.size(),result.begin(),
            [](auto bin){return static_cast<double>(std::norm(bin));});
        return result;
    }();
    const auto bin=frequency*size/detail::room_sample_rate;
    if(bin>=power.size()-1)return 0.;
    const auto index=static_cast<std::size_t>(bin);
    return std::lerp(power[index],power[index+1],bin-index);
}

std::vector<float> room_taps(std::uint32_t sample_rate) {
    auto taps=room_taps();
    if(sample_rate==detail::room_sample_rate)return taps;
    audio::Resampler converter(detail::room_sample_rate,sample_rate,false,audio::ResamplingBand::wide_audio);
    std::vector<float> output((taps.size()*sample_rate+detail::room_sample_rate-1)/detail::room_sample_rate);
    const auto progress=converter.process(taps,output,true);
    if(progress.consumed!=taps.size()||progress.produced!=output.size())
        throw Error("Fast room response conversion lost samples");
    const auto scale=static_cast<float>(detail::room_sample_rate)/sample_rate;
    for(auto& tap:output)tap*=scale;
    return output;
}

class RoomFilter {
public:
    explicit RoomFilter(std::uint32_t sample_rate):RoomFilter(room_taps(sample_rate)) {}

    std::size_t tail_samples() const {return overlap_.size();}

    // Overlap-add introduces no sample delay and keeps the complete linear
    // response when chunks end early or contain the transmitter's final tail.
    void process(std::span<float> pcm) {
        for(std::size_t i=0;i<pcm.size();++i)work_[i]=pcm[i];
        std::fill(work_.begin()+pcm.size(),work_.end(),std::complex<float>{});
        transform::fft(work_,false,plan_);
        transform::multiply_spectra(work_,work_,response_);
        transform::fft(work_,true,plan_);
        const auto shared=std::min(pcm.size(),overlap_.size());
        for(std::size_t i=0;i<shared;++i)work_[i]+=overlap_[i];
        for(std::size_t i=0;i<pcm.size();++i)pcm[i]=work_[i].real();
        for(std::size_t i=0;i<overlap_.size();++i) {
            const auto next=pcm.size()+i;
            overlap_[i]=work_[next].real()+(next<overlap_.size()?overlap_[next]:0.f);
        }
    }

    std::size_t workspace_bytes() const {
        return plan_.working_bytes()+(response_.capacity()+work_.capacity())*sizeof(std::complex<float>)+
            overlap_.capacity()*sizeof(float);
    }

private:
    explicit RoomFilter(std::vector<float> taps)
        :plan_(std::bit_ceil(chunk_samples+taps.size()-1)),
         response_(plan_.maximum),work_(plan_.maximum),overlap_(taps.size()-1) {
        std::copy(taps.begin(),taps.end(),response_.begin());
        transform::fft(response_,false,plan_);
    }

    transform::FloatPlan plan_;
    std::vector<std::complex<float>> response_,work_;
    std::vector<float> overlap_;
};

double link_power_dbm(const SimulationSettings& settings) {
    return 30.+10.*std::log10(settings.transmit_watts)-settings.path_loss_db;
}

double link_cn0(const Profile& profile,const SimulationSettings& settings) {
    auto cn0=link_power_dbm(settings)-*settings.noise_dbm_hz;
    const bool measured=settings.front_end!=SimulationFrontEnd::ideal;
    if(measured)cn0+=10.*std::log10(nominal_signal_power(profile));
    const bool conversion=measured&&profile.sample_rate==44100;
    const bool room=settings.front_end==SimulationFrontEnd::measured_speakers_microphone;
    const auto poles=noise_poles(settings.noise_spectrum);
    if(conversion||room||!poles.empty()) {
        const auto low=occupied_lower_hz(profile);
        const auto high=occupied_upper_hz(profile);
        const bool room_spectrum=settings.noise_spectrum==NoiseSpectrum::speakers_microphone;
        const bool integrate_noise=room_spectrum&&!conversion;
        const unsigned points=conversion&&room_spectrum?4096:room?512:128;
        const auto step=(high-low)/points;
        double noise=0.,signal=0.;
        for(unsigned i=0;i<points;++i) {
            const auto f=low+(i+.5)*step;
            const auto gain=conversion?audio_44100_power_gain(f):1.;
            if(!integrate_noise)noise+=gain*noise_power_ratio(poles,f,profile.sample_rate);
            signal+=gain*gain*(room?room_power_gain(f):1.);
        }
        if(integrate_noise)noise=points*mean_noise_power_ratio(poles,low,high,profile.sample_rate);
        cn0+=10.*std::log10(signal/noise);
    }
    return cn0;
}

double expected_noise_variance(const Profile& profile, double snr_db) {
    const auto bandwidth = expected_snr_reference_band(profile.channel).bandwidth_hz();
    // Refer the requested in-band mean square to the whole real-sample Nyquist band.
    const auto variance = nominal_signal_power(profile) * (.5 * profile.sample_rate / bandwidth) *
        std::pow(10., -snr_db / 10.);
    if (!std::isfinite(variance) || variance <= 0 || !std::isfinite(3 * variance))
        throw Error("Fast Expected test noise must have positive finite variance and bounded peak");
    return variance;
}

std::uint64_t random_seed() {
    std::random_device source;
    const auto high = static_cast<std::uint64_t>(source()) & 0xffffffffULL;
    const auto low = static_cast<std::uint64_t>(source()) & 0xffffffffULL;
    return (high << 32) | low;
}

} // namespace

AudioCableCalibration audio_cable_calibration() noexcept {
    // One equivalent watt denotes unit PCM mean-square. The measured
    // positive net gain is represented by 2.16 W at zero modeled loss.
    return {2.16,0.,-94.91};
}

AudioLinkCalibration speakers_microphone_calibration() noexcept {
    return detail::room_link_budget;
}

ChannelAssumptions channel_assumptions(const SimulationSettings& settings) noexcept {
    auto law=settings.spread_evolution;
    if(law==SpreadEvolution::fixed&&(settings.delay_ms>0.||settings.doppler_hz>0.))
        law=SpreadEvolution::gaussian;
    return {settings.baseband_ppm, settings.baseband_phase_rad_sqrt_s, settings.shift_ppm,
        settings.shift_phase_rad_sqrt_s, settings.shared_reference, settings.shift_hz, settings.delay_ms,
        settings.doppler_hz, 0., 0., settings.margin,
        law,settings.ssb_capture_offset_hz};
}

void validate(const ChannelAssumptions& settings) {
    if (settings.spread_evolution != SpreadEvolution::fixed && settings.spread_evolution != SpreadEvolution::gaussian)
        throw Error("Unknown Fast spread evolution model");
    // The shared adjustable resampler supports at most 1000 ppm of relative
    // rate error. The per-end ratio remains within that bound at 999 ppm.
    if (!in_range(settings.baseband_ppm, 0, 999) ||
        !in_range(settings.shift_ppm, 0, 1000) ||
        !in_range(settings.baseband_phase_rad_sqrt_s, 0, 100) ||
        !in_range(settings.shift_phase_rad_sqrt_s, 0, 100) ||
        !in_range(settings.shift_hz, 0, 100e9) ||
        !in_range(settings.delay_ms, 0, 1000) ||
        !in_range(settings.doppler_hz, 0, 1000) ||
        !in_range(settings.selective_slow_depth, 0, 1) ||
        !in_range(settings.selective_fast_depth, 0, 1) ||
        !in_range(settings.margin, 1, 3) ||
        !in_range(settings.ssb_capture_offset_hz,0,ssb_capture_offset_limit_hz))
        throw Error("Fast channel assumptions are outside the supported ranges");
}

void validate(const Profile& profile, const SimulationSettings& settings, ChannelPurpose purpose) {
    if (!in_range(settings.selective_slow_depth, 0, 1) ||
        !in_range(settings.selective_fast_depth, 0, 1))
        throw Error("Fast selective-AM depths are outside the supported ranges");
    const auto assumptions=channel_assumptions(settings);
    (void)receiver_assumption_bounds(profile,assumptions);
    if(settings.ssb_capture_error_hz&&
       (!in_range(*settings.ssb_capture_error_hz,-settings.ssb_capture_offset_hz,settings.ssb_capture_offset_hz)||
        profile.channel!=Channel::ssb))
        throw Error("The simulated Fast SSB frequency error exceeds the declared capture offset");
    if (purpose == ChannelPurpose::receiver_simulation &&
        (!in_range(settings.transmit_watts, 1e-9, 1e9) ||
         !in_range(settings.path_loss_db, 0, 300) ||
         (settings.noise_dbm_hz && !in_range(*settings.noise_dbm_hz, -250, 0))))
        throw Error("Fast simulated link budget is outside the supported ranges");
    if(purpose==ChannelPurpose::receiver_simulation&&
       ((settings.noise_spectrum!=NoiseSpectrum::flat&&settings.noise_spectrum!=NoiseSpectrum::audio_cable&&
         settings.noise_spectrum!=NoiseSpectrum::speakers_microphone)||
        (settings.front_end!=SimulationFrontEnd::ideal&&settings.front_end!=SimulationFrontEnd::measured_audio_cable&&
         settings.front_end!=SimulationFrontEnd::measured_speakers_microphone)))
        throw Error("Unknown Fast simulation noise spectrum or front end");

    // This service screen applies only to a known simulated carrier/noise ratio.
    if (purpose == ChannelPurpose::receiver_simulation && settings.noise_dbm_hz)
        validate_fast_cn0(profile,link_cn0(profile,settings),assumptions);
    if (settings.expected_noise_snr_db)
        (void)expected_noise_variance(profile,*settings.expected_noise_snr_db);

    const double clock = relative_clock_bound(assumptions) * 1e-6;
    const double shift = settings.shift_hz * relative_shift_ppm(assumptions) * 1e-6 /
        (1 - settings.baseband_ppm * .5e-6)+settings.ssb_capture_offset_hz;
    const double spread = propagation_frequency_allowance(settings);
    const auto low = occupied_lower_hz(profile) * (1 - clock);
    const auto high = occupied_upper_hz(profile) * (1 + clock);
    if (low <= shift + spread || high + shift + spread >= profile.sample_rate / 2.) {
        std::ostringstream message;
        message.imbue(std::locale::classic());
        message << std::fixed << std::setprecision(1)
            << "Fast simulation bounds need " << low - shift - spread << ".." << high + shift + spread
            << " Hz; sampled audio allows 0.." << profile.sample_rate / 2.
            << " Hz (RF oscillator +/-" << shift << " Hz; channel allowance +/-" << spread << " Hz)";
        throw Error(message.str());
    }
}

ChannelAssumptions receiver_assumptions_for_effects(const Profile& profile,const SimulationSettings& effects,
    const std::optional<ChannelAssumptions>& declaration,ChannelPurpose purpose) {
    validate(profile,effects,purpose);
    const auto injected=channel_assumptions(effects);
    const auto actual=receiver_assumption_bounds(profile,injected).requested;
    if(!declaration)return injected;
    const auto declared=receiver_assumption_bounds(profile,*declaration).requested;
    const auto phase_bound=[](const ChannelAssumptions& a) {
        const auto shifted=a.shift_hz>0.&&!a.shared_reference?a.shift_phase_rad_sqrt_s:0.;
        return a.margin*std::hypot(a.baseband_phase_rad_sqrt_s,shifted)/
            std::sqrt(1.-a.baseband_ppm*.5e-6);
    };
    const auto doppler_bound=[](const ChannelAssumptions& a) {
        return a.margin*a.doppler_hz/(1.-a.baseband_ppm*.5e-6);
    };
    const auto delay_bound=[](const ChannelAssumptions& a) {
        return a.margin*a.delay_ms*(1.+a.baseband_ppm*.5e-6);
    };
    if(actual.clock_ppm>declared.clock_ppm||actual.frequency_hz>declared.frequency_hz||
       actual.delay_ms>declared.delay_ms||
       delay_bound(injected)>delay_bound(*declaration)||
       doppler_bound(injected)>doppler_bound(*declaration)||
       phase_bound(injected)>phase_bound(*declaration))
        throw Error("Fast injected channel effects exceed declared receiver coverage");
    return *declaration;
}

std::optional<std::uint64_t> simulation_completion_guard_sample(const Profile&,
    const SimulationReport& report) noexcept {
    return report.earliest_data_end_sample;
}

std::uint64_t simulation_source_data_end_sample(const Profile& profile,std::size_t intervals) {
    if(!intervals)return 0;
    if(profile.modulation==ModulationFamily::fsk)return fsk::data_transmission_samples(profile,intervals);
    const auto waveform=transmission_samples(profile,intervals);
    if(profile.acoustic_ofdm) {
        const auto tiles=acoustic_ofdm::MovingOfdmSchedule::matches(profile)?
            acoustic_ofdm::MovingOfdmSchedule::terminal_tiles:1;
        return waveform-tiles*profile.ofdm_fft_size;
    }
    // RRC shaping overlaps DATA and the terminal. Locate the end of the
    // last DATA pulse without requiring the subsequent terminal pulse tail.
    const auto data_support=preamble_symbols(profile)-1+total_interval_symbols(profile,intervals)+
        pulse_tail_symbols(profile);
    return static_cast<std::uint64_t>(std::floor(static_cast<double>(data_support)*profile.sample_rate/profile.symbol_rate))+1;
}

struct SimulationChannel::Impl {
    Source source;
    SimulationReport report;
    std::optional<std::uint64_t> source_data_end;
    const std::uint32_t sample_rate;
    std::optional<long double> converter_data_end_seconds;
    std::optional<std::uint64_t> converted_data_end;
    std::optional<std::uint64_t> earliest_data_end;
    long double source_clock_correction=0.;
    long double resampling_support_seconds=0.;
    std::array<std::complex<float>, chunk_samples> analytic{};
    std::array<float, chunk_samples> in_real{}, in_imag{}, out_real{}, out_imag{};
    std::optional<audio::Resampler> real_resampler, imag_resampler;
    std::size_t in_position = 0, in_count = 0, wave_position = 0, wave_count = 0;
    std::size_t resampler_padding = 0;
    bool source_ended = false;

    std::optional<FixedGaussianRay> gaussian_direct, gaussian_delayed;
    std::unique_ptr<modem::detail::DispersiveSelectivePerturbation> selective_am;
    std::optional<std::array<Complex,2>> stationary_diffuse;
    double physical_sample_rate = 1;
    std::vector<Complex> delay_history;
    std::array<std::size_t, 4> delay_lags{};
    std::array<double, 4> delay_coefficients{};
    std::size_t delay_taps = 0, delay_cursor = 0;
    std::uint64_t tail_remaining = 0, quiet_remaining = 0;

    std::mt19937_64 phase_rng, noise_rng;
    std::normal_distribution<double> phase_normal, noise_normal;
    std::optional<ColoredNoise> colored_noise;
    struct ConversionFilters { AudioConversionFilter playback,capture; };
    std::optional<ConversionFilters> conversion_filters;
    std::optional<RoomFilter> room_filter;
    std::optional<background_noise::Generator> expected_noise;
    std::optional<double> expected_noise_pcm_limit;
    Complex rotation{1, 0}, rotation_step{1, 0};
    double phase_sigma = 0, noise_sigma = 0;
    bool rotate = false;

    Impl(const Profile& profile, const SimulationSettings& settings, Source read, ChannelPurpose purpose,
         std::optional<std::uint64_t> source_data_end_sample, double playback_gain)
        : source(std::move(read)), source_data_end(source_data_end_sample), sample_rate(profile.sample_rate) {
        const auto assumptions=channel_assumptions(settings);

        report.link_budget_applied = purpose == ChannelPurpose::receiver_simulation;
        report.seed = settings.seed ? *settings.seed : random_seed();
        report.spread_evolution = assumptions.spread_evolution;
        report.propagation_frequency_allowance_hz = propagation_frequency_allowance(settings);
        report.nominal_signal_power = nominal_signal_power(profile);
        if (report.link_budget_applied) {
            report.front_end=settings.front_end;
            report.noise_spectrum=settings.noise_spectrum;
            report.received_power_dbm=link_power_dbm(settings);
            if(report.front_end!=SimulationFrontEnd::ideal) {
                report.signal_gain=std::sqrt(settings.transmit_watts)*std::pow(10.,-settings.path_loss_db/20.);
                report.received_power_dbm+=10.*std::log10(report.nominal_signal_power);
                if(sample_rate==44100)conversion_filters.emplace();
                if(report.front_end==SimulationFrontEnd::measured_speakers_microphone)
                    room_filter.emplace(sample_rate);
            }
        }
        if (report.link_budget_applied && settings.noise_dbm_hz) {
            report.cn0_db_hz=link_cn0(profile,settings);
            const auto white_variance=report.front_end!=SimulationFrontEnd::ideal?
                (.5*sample_rate)*std::pow(10.,(*settings.noise_dbm_hz-30.)/10.):
                report.nominal_signal_power * (.5 * sample_rate) *
                std::pow(10.,- (report.received_power_dbm-*settings.noise_dbm_hz) / 10.);
            const auto poles=noise_poles(settings.noise_spectrum);
            if(!poles.empty())colored_noise.emplace(white_variance,sample_rate,poles);
            else noise_sigma=std::sqrt(white_variance);
            report.noise_variance=conversion_filters?conversion_filtered_variance(white_variance,colored_noise):
                colored_noise?colored_noise->covariance(0):white_variance;
        }
        if (settings.expected_noise_snr_db) {
            const auto variance = expected_noise_variance(profile,*settings.expected_noise_snr_db)*
                report.signal_gain*report.signal_gain;
            if (purpose == ChannelPurpose::live_playback) {
                if (!std::isfinite(playback_gain) || playback_gain <= 0)
                    throw Error("Fast Expected test noise requires a positive finite playback gain");
                const auto peak = std::sqrt(3 * variance);
                expected_noise_pcm_limit = 1. / std::max(1.,playback_gain);
                // Reserve a fixed common scale for unit-range clean PCM and
                // the bounded uniform noise. Do not compress signal peaks or
                // vary gain between blocks. Leave converter rounding headroom.
                constexpr double headroom = .95;
                report.expected_noise_mix_gain = headroom * *expected_noise_pcm_limit / (1. + peak);
            }
            const auto mix = report.expected_noise_mix_gain;
            report.expected_noise_snr_db = settings.expected_noise_snr_db;
            report.expected_noise_variance = variance * mix * mix;
            expected_noise.emplace(background_noise::Config{.mode=background_noise::Mode::RelativeWatts,
                .value=report.expected_noise_variance,.reference_mean_square=1.,.reference_watts=1.});
        }

        std::mt19937_64 clock_rng(report.seed ^ 0x23797a38a4b61f5dULL);
        std::mt19937_64 shift_rng(report.seed ^ 0x5c129ad6978b43f2ULL);
        phase_rng.seed(report.seed ^ 0x7913d1cf8d88cf5bULL);
        noise_rng.seed(report.seed ^ 0xc1c765c241487c89ULL);
        const auto endpoint = [](double ppm, std::mt19937_64& rng) {
            return ppm == 0 ? 0. : std::uniform_real_distribution<double>(-ppm * .5, ppm * .5)(rng);
        };
        const auto tx_clock = endpoint(settings.baseband_ppm, clock_rng);
        const auto rx_clock = endpoint(settings.baseband_ppm, clock_rng);
        const auto rx_scale = 1 + rx_clock * 1e-6;
        const auto clock = (tx_clock - rx_clock) / rx_scale;
        report.sample_clock_error_ppm = clock;
        report.clock_bound_ppm = relative_clock_bound(assumptions) * settings.margin;
        const auto resampling_band=detail::wire_resampling_band(profile);
        const auto resampling_support=clock!=0?
            audio::Resampler::source_support_seconds(sample_rate,sample_rate,true,resampling_band):0.;
        source_clock_correction=clock*1.e-6L;
        resampling_support_seconds=resampling_support;
        if (clock != 0) {
            real_resampler.emplace(sample_rate, sample_rate, true, resampling_band);
            imag_resampler.emplace(sample_rate, sample_rate, true, resampling_band);
            real_resampler->initialize_timing(0, clock * 1e-6);
            imag_resampler->initialize_timing(0, clock * 1e-6);
            resampler_padding = static_cast<std::size_t>(
                std::ceil(real_resampler->source_lookahead_seconds() * sample_rate));
        } else {
            converted_data_end=source_data_end;
        }
        if(source_data_end)configure_source_data_end(*source_data_end);

        const double shift_ppm = relative_shift_ppm(assumptions);
        if (settings.shift_hz != 0) {
            double relative = tx_clock - rx_clock;
            if (!settings.shared_reference) {
                const auto tx_shift = endpoint(shift_ppm, shift_rng);
                const auto rx_shift = endpoint(shift_ppm, shift_rng);
                relative = tx_shift - rx_shift;
            }
            report.shift_error_hz = settings.shift_hz * relative * 1e-6 / rx_scale;
        }
        if(settings.ssb_capture_offset_hz>0.) {
            const auto local=endpoint(settings.ssb_capture_offset_hz,shift_rng);
            const auto remote=endpoint(settings.ssb_capture_offset_hz,shift_rng);
            report.shift_error_hz=settings.ssb_capture_error_hz.value_or(remote-local);
        }
        const double audio_center = (occupied_lower_hz(profile) + occupied_upper_hz(profile)) * .5;
        report.frequency_bound_hz = (audio_center * settings.baseband_ppm + settings.shift_hz * shift_ppm) *
            1e-6 * settings.margin / (1 - settings.baseband_ppm * .5e-6)+settings.ssb_capture_offset_hz;
        const auto shift_diffusion = settings.shift_hz == 0 || settings.shared_reference
            ? 0. : settings.shift_phase_rad_sqrt_s;
        const auto phase_diffusion = std::hypot(settings.baseband_phase_rad_sqrt_s, shift_diffusion);
        physical_sample_rate = sample_rate * rx_scale;
        phase_sigma = phase_diffusion / std::sqrt(physical_sample_rate);
        rotate = phase_sigma != 0 || report.shift_error_hz != 0;
        rotation_step = std::polar(1., tau * report.shift_error_hz / sample_rate);

        report.spread_delay_ms = settings.delay_ms * settings.margin;
        report.spread_doppler_hz = settings.doppler_hz * settings.margin;
        if (detail::selective_am_active(settings)) {
            report.selective_spacing_hz = detail::selective_am_spacing_hz(profile);
            selective_am = std::make_unique<modem::detail::DispersiveSelectivePerturbation>(
                physical_sample_rate, (occupied_lower_hz(profile) + occupied_upper_hz(profile)) * .5,
                report.selective_spacing_hz, detail::selective_am_rate_hz, settings.selective_slow_depth,
                settings.selective_fast_depth, report.seed ^ 0x53454c454354414dULL);
        }
        if (report.spread_delay_ms > 0 || report.spread_doppler_hz > 0) {
            if (report.spread_doppler_hz > 0) {
                report.gaussian_doppler_width_hz = report.spread_doppler_hz;
                gaussian_direct.emplace(report.gaussian_doppler_width_hz, report.seed ^ 0x4741555353444952ULL);
                gaussian_delayed.emplace(report.gaussian_doppler_width_hz, report.seed ^ 0x474155535344454cULL);
            } else {
                std::mt19937_64 fading_rng(report.seed ^ 0x5354415444494646ULL);
                std::normal_distribution<double> fading(0.,.7071067811865475244);
                stationary_diffuse=std::array<Complex,2>{
                    Complex{fading(fading_rng),fading(fading_rng)},
                    Complex{fading(fading_rng),fading(fading_rng)}};
            }
            const auto samples = report.spread_delay_ms * .001 * physical_sample_rate;
            const auto integral = static_cast<std::size_t>(std::floor(samples));
            if (samples == std::round(samples)) {
                delay_lags[0] = integral;
                delay_coefficients[0] = 1;
                delay_taps = 1;
            } else {
                // Causal cubic Lagrange approximation on four adjacent samples.
                // Near zero delay use the four earliest available lags.
                const auto first = integral > 0 ? integral - 1 : 0;
                delay_taps = delay_lags.size();
                for (std::size_t tap = 0; tap < delay_taps; ++tap) {
                    const auto lag = first + tap;
                    delay_lags[tap] = lag;
                    double coefficient = 1;
                    for (std::size_t other = 0; other < delay_taps; ++other) {
                        if (other == tap) continue;
                        const auto neighbor = static_cast<double>(first + other);
                        coefficient *= (samples - neighbor) / (static_cast<double>(lag) - neighbor);
                    }
                    delay_coefficients[tap] = coefficient;
                }
            }
            const auto last_lag = delay_lags[delay_taps - 1];
            delay_history.resize(last_lag + 1);
            tail_remaining = last_lag;
        }

        if (selective_am)
            tail_remaining += detail::selective_am_tail_samples(physical_sample_rate, report.selective_spacing_hz);
        if(conversion_filters)tail_remaining+=2*(conversion_filter_size-1);
        if(room_filter)tail_remaining+=room_filter->tail_samples();
        report.propagation_tail_samples = tail_remaining;
        quiet_remaining = end_silence_samples(profile);
    }

    void configure_source_data_end(std::uint64_t endpoint) {
        source_data_end=endpoint;
        converter_data_end_seconds.reset();
        converted_data_end.reset();
        earliest_data_end.reset();
        if(source_clock_correction!=0.) {
            converter_data_end_seconds=static_cast<long double>(endpoint)/sample_rate+
                resampling_support_seconds;
        } else converted_data_end=endpoint;
        const auto halo=resampling_support_seconds*sample_rate;
        const auto earliest=std::floor(std::max(0.L,
            (static_cast<long double>(endpoint)-halo)/(1+source_clock_correction)));
        if(earliest<static_cast<long double>(std::numeric_limits<std::uint64_t>::max()))
            earliest_data_end=static_cast<std::uint64_t>(earliest);
    }

    void load_source() {
        in_position = 0;
        in_count = 0;
        if (source_ended) return;
        in_count = source(analytic);
        if (in_count > analytic.size() || report.source_samples > std::numeric_limits<std::uint64_t>::max() - in_count)
            throw Error("Fast simulation source returned an invalid sample extent");
        report.source_samples += in_count;
        for (const auto& sample : std::span(analytic).first(in_count)) {
            if (!std::isfinite(sample.real()) || !std::isfinite(sample.imag()))
                throw Error("Fast simulation source returned a nonfinite sample");
        }
        if (in_count == 0) {
            source_ended = true;
            // Flush the actual resampling FIR before the propagation drain.
            in_count = resampler_padding;
            std::fill_n(analytic.begin(), in_count, std::complex<float>{});
        }
        if (real_resampler) {
            for (std::size_t i = 0; i < in_count; ++i) {
                in_real[i] = analytic[i].real();
                in_imag[i] = analytic[i].imag();
            }
        }
    }

    bool load_wave() {
        wave_position = 0;
        if (!real_resampler) {
            load_source();
            wave_count = in_count;
            return wave_count != 0;
        }
        while (!real_resampler->finished()) {
            if (in_position == in_count && !source_ended) load_source();
            auto capacity=out_real.size();
            const bool locate_data_end=converter_data_end_seconds&&!converted_data_end&&
                report.source_samples>=*source_data_end;
            if(locate_data_end) {
                const auto remaining=*converter_data_end_seconds-real_resampler->source_seconds();
                if(remaining<=0.)converted_data_end=report.output_samples;
                else {
                    // Approach the coordinate in one block, then step across
                    // the edge. A one-sample cushion covers the estimate's
                    // rounding, while the actual converter clock below
                    // certifies the endpoint. No per-sample callback needed.
                    const auto steps=remaining*sample_rate/(1+real_resampler->rate_correction());
                    if(steps<=static_cast<long double>(capacity)+2.)
                        capacity=std::clamp(static_cast<std::size_t>(steps),std::size_t{2},capacity+1)-1;
                }
            }
            const auto r = real_resampler->process(std::span(in_real).first(in_count).subspan(in_position),
                std::span(out_real).first(capacity), source_ended);
            const auto i = imag_resampler->process(std::span(in_imag).first(in_count).subspan(in_position),
                std::span(out_imag).first(capacity), source_ended);
            if (r.consumed != i.consumed || r.produced != i.produced)
                throw Error("Fast simulation resampler channels lost sample alignment");
            if(locate_data_end&&!converted_data_end&&real_resampler->source_seconds()>=*converter_data_end_seconds) {
                if(report.output_samples>std::numeric_limits<std::uint64_t>::max()-r.produced)
                    throw Error("Fast simulation DATA endpoint exceeds the sample counter range");
                converted_data_end=report.output_samples+r.produced;
            }
            in_position += r.consumed;
            wave_count = r.produced;
            if (wave_count != 0) return true;
            if (!r.consumed && !real_resampler->finished())
                throw Error("Fast simulation resampler stopped progressing");
        }
        wave_count = 0;
        return false;
    }

    Complex propagate(Complex value) {
        if (gaussian_direct || stationary_diffuse) {
            delay_history[delay_cursor] = value;
            Complex delayed{};
            for (std::size_t tap = 0; tap < delay_taps; ++tap) {
                const auto lag = delay_lags[tap];
                const auto index = delay_cursor >= lag ? delay_cursor - lag : delay_history.size() - (lag - delay_cursor);
                delayed += delay_coefficients[tap] * delay_history[index];
            }
            if (++delay_cursor == delay_history.size()) delay_cursor = 0;
            // This two-path Gaussian realization is a simulation approximation,
            // not qualification over arbitrary diffuse power-delay profiles.
            // Fixed physical-time fields preserve actual fades across chunks.
            const auto seconds = static_cast<long double>(report.output_samples) / physical_sample_rate;
            const auto direct=gaussian_direct?gaussian_direct->value(seconds):(*stationary_diffuse)[0];
            const auto reflected=gaussian_delayed?gaussian_delayed->value(seconds):(*stationary_diffuse)[1];
            constexpr double gain = .7071067811865475244;
            value = gain * (direct * value + reflected * delayed);
        }
        // Selective AM is a separate downstream impairment, after diffuse
        // propagation and before oscillator rotation and receiver noise.
        if (selective_am)
            value = selective_am->process(value);
        if (rotate) {
            value *= rotation;
            rotation *= rotation_step;
            if (phase_sigma != 0) rotation *= std::polar(1., phase_sigma * phase_normal(phase_rng));
            if ((report.output_samples & 4095) == 4095) rotation /= std::abs(rotation);
        }
        return value;
    }

    bool next_signal(double& pcm) {
        Complex value{};
        if (wave_position != wave_count || load_wave()) {
            value = real_resampler ? Complex{out_real[wave_position], out_imag[wave_position]}
                                   : static_cast<Complex>(analytic[wave_position]);
            ++wave_position;
        } else if (tail_remaining != 0) {
            --tail_remaining;
        } else if (quiet_remaining != 0) {
            if (!report.quiet_start_sample) report.quiet_start_sample = report.output_samples;
            --quiet_remaining;
        } else return false;
        pcm=propagate(value).real()*report.signal_gain;
        if (report.output_samples == std::numeric_limits<std::uint64_t>::max())
            throw Error("Fast simulation output exceeds the sample counter range");
        ++report.output_samples;
        return true;
    }

    float mix_pcm(double pcm) {
        if(conversion_filters)pcm=conversion_filters->playback.process(pcm);
        if(colored_noise)pcm+=colored_noise->next();
        else if(noise_sigma!=0.)pcm+=noise_sigma*noise_normal(noise_rng);
        if(conversion_filters)pcm=conversion_filters->capture.process(pcm);
        if(report.front_end!=SimulationFrontEnd::ideal)pcm=std::clamp(pcm,-1.,1.);
        if (expected_noise) {
            pcm = report.expected_noise_mix_gain * pcm + expected_noise->real();
            if (expected_noise_pcm_limit && std::abs(pcm) > *expected_noise_pcm_limit)
                throw Error("Fast Expected test signal exceeded the reserved playback headroom");
        }
        if (!in_range(pcm, -std::numeric_limits<float>::max(), std::numeric_limits<float>::max()))
            throw Error("Fast simulation produced nonfinite PCM");
        return static_cast<float>(pcm);
    }

    std::size_t read(std::span<float> output) {
        std::size_t written=0;
        double pcm=0.;
        if(room_filter) {
            while(written<output.size()) {
                auto block=output.subspan(written).first(std::min(chunk_samples,output.size()-written));
                std::size_t count=0;
                while(count<block.size()&&next_signal(pcm))block[count++]=static_cast<float>(pcm);
                if(count==0)break;
                auto produced=block.first(count);
                room_filter->process(produced);
                for(auto& sample:produced)sample=mix_pcm(sample);
                written+=count;
                if(count<block.size())break;
            }
        } else {
            while(written<output.size()&&next_signal(pcm))output[written++]=mix_pcm(pcm);
        }
        if(converted_data_end&&!report.data_end_sample&&report.source_samples>=*source_data_end&&
           report.output_samples>=*converted_data_end&&
           report.output_samples-*converted_data_end>=report.propagation_tail_samples)
            report.data_end_sample=*converted_data_end+report.propagation_tail_samples;
        if(earliest_data_end&&!report.earliest_data_end_sample&&report.source_samples>=*source_data_end&&
           report.output_samples>=*earliest_data_end)
            report.earliest_data_end_sample=earliest_data_end;
        return written;
    }

    std::size_t workspace_bytes() const {
        return sizeof(*this) + delay_history.capacity() * sizeof(Complex) +
            (selective_am ? selective_am->working_bytes() : 0) +
            (colored_noise ? colored_noise->workspace_bytes() : 0) +
            (room_filter ? room_filter->workspace_bytes() : 0) +
            (real_resampler ? real_resampler->workspace_bytes() + imag_resampler->workspace_bytes() -
                2 * sizeof(audio::Resampler) : 0);
    }
};

SimulationChannel::SimulationChannel(const Profile& profile, const SimulationSettings& settings, Source source,
                                     ChannelPurpose purpose,std::optional<std::uint64_t> source_data_end_sample,
                                     double playback_gain)
{
    validate(profile,settings,purpose);
    if(!source)throw Error("Fast simulation requires an emitted source");
    if(source_data_end_sample&&!*source_data_end_sample)
        throw Error("Fast simulation DATA endpoint requires a nonempty waveform");
    impl_=std::make_unique<Impl>(profile,settings,std::move(source),purpose,source_data_end_sample,playback_gain);
}
SimulationChannel::~SimulationChannel() = default;
SimulationChannel::SimulationChannel(SimulationChannel&&) noexcept = default;
SimulationChannel& SimulationChannel::operator=(SimulationChannel&&) noexcept = default;
std::size_t SimulationChannel::read(std::span<float> output) { return impl_->read(output); }
void SimulationChannel::set_source_data_end(std::uint64_t endpoint) {
    if(!endpoint)throw Error("Fast simulation DATA endpoint requires a nonempty waveform");
    if(impl_->source_data_end)throw Error("Fast simulation DATA endpoint is already configured");
    impl_->configure_source_data_end(endpoint);
    if(!impl_->earliest_data_end) {
        impl_->source_data_end.reset();
        impl_->converter_data_end_seconds.reset();
        impl_->converted_data_end.reset();
        throw Error("Fast simulation DATA endpoint exceeds the sample counter range");
    }
}
void SimulationChannel::reserve_quiet_observation(std::uint64_t samples) {
    impl_->quiet_remaining=std::max(impl_->quiet_remaining,samples);
}
std::uint64_t SimulationChannel::completed_source_samples() const noexcept {
    const auto& channel=*impl_;
    const auto& report=channel.report;
    if(report.output_samples<=report.propagation_tail_samples)return 0;
    const auto converted=report.output_samples-report.propagation_tail_samples;
    if(!channel.real_resampler)return std::min(converted,report.source_samples);
    // Invert the fixed clock conversion and allow for the converter's full
    // support and rounding at the boundary.
    const auto source=converted*(1+channel.source_clock_correction)-
        std::ceil(channel.resampling_support_seconds*channel.sample_rate)-1;
    if(source<=0)return 0;
    if(source>=report.source_samples)return report.source_samples;
    return static_cast<std::uint64_t>(source);
}
const SimulationReport& SimulationChannel::report() const { return impl_->report; }
std::size_t SimulationChannel::workspace_bytes() const { return impl_->workspace_bytes(); }

} // namespace datapump::fast
