#include "datapump/tunnel/simulation.hpp"

#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/sonate.hpp"
#include "datapump/tunnel/receiver.hpp"
#include "datapump/tunnel/stream.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "datapump/tunnel/symbols.hpp"
#include "page_code.hpp"
#include "rf_exciter.hpp"
#include "../channel_random_process.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <bitset>
#include <chrono>
#include <cmath>
#include <complex>
#include <ctime>
#include <iomanip>
#include <limits>
#include <numbers>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace datapump::tunnel {
namespace {
using Clock=std::chrono::steady_clock;
constexpr std::array<PassUse,5> pass_uses{PassUse::shortest,PassUse::percent10,
    PassUse::percent25,PassUse::percent50,PassUse::percent75};
constexpr std::size_t maximum_source_samples=120*sample_rate;
constexpr std::size_t hilbert_half=31,hilbert_size=2*hilbert_half+1;
constexpr std::size_t hf_delay_samples=sample_rate/2000; // 0.5 ms

double elapsed(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now()-start).count();
}
struct CpuClock {
    double seconds=0;
    bool thread=false;
};
CpuClock cpu_clock() {
#if defined(CLOCK_THREAD_CPUTIME_ID)
    timespec value{};
    if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&value)==0)
        return {static_cast<double>(value.tv_sec)+1e-9*value.tv_nsec,true};
#endif
    const auto process_value=std::clock();
    return {process_value==static_cast<std::clock_t>(-1)?0:
        static_cast<double>(process_value)/CLOCKS_PER_SEC,false};
}
void finite_range(double value,double minimum,double maximum,const char* field) {
    if(!std::isfinite(value)||value<minimum||value>maximum)
        throw std::invalid_argument(std::string("Tunnel ")+field+" is outside its local bound");
}
void validate(const DownlinkConfig& config) {
    finite_range(config.loss_db,0,300,"downlink loss");
    finite_range(config.antenna_gain_db,-100,100,"antenna gain");
    finite_range(config.indoor_loss_db,0,100,"indoor loss");
    finite_range(config.margin_db,0,100,"margin");
    finite_range(config.relay_power_dbm,-100,100,"relay power");
    finite_range(config.noise_density_dbm_hz,-250,-30,"noise density");
    finite_range(config.reply_delay_seconds,0,10,"reply delay");
    finite_range(config.scenario_time_seconds,0,1e12,"scenario time");
    finite_range(config.fade_period_seconds,0,86400,"fade period");
    finite_range(config.fade_min_power,0,1,"fade floor");
    finite_range(config.outage_period_seconds,0,86400,"outage period");
    finite_range(config.outage_fraction,0,1,"outage fraction");
    finite_range(config.fm_cliff_cn0_db_hz,-100,150,"synthetic FM cliff");
    finite_range(config.fm_cliff_width_db,.1,30,"synthetic FM cliff width");
    if(config.spread!=Spread::none&&config.spread!=Spread::hf_best)
        throw std::invalid_argument("Tunnel spread must be None or HF Best");
    if(config.front_end!=FrontEnd::audio&&config.front_end!=FrontEnd::usb&&
       config.front_end!=FrontEnd::fm&&config.front_end!=FrontEnd::if12)
        throw std::invalid_argument("Tunnel front end must be audio, USB-D, FM or 12 kHz IF");
    finite_range(config.deviation_hz,100,10000,"FM deviation");
    // Permit the IF carrier all the way to the modeled filter edge.
    // The same 6 kHz low-pass still clips displaced modulation.
    const double range=config.front_end==FrontEnd::if12?6000.:1500.;
    finite_range(config.rf_offset_hz,-range,range,"RF carrier offset");
    finite_range(config.rf_drift_hz_s,-200,200,"RF drift");
    finite_range(config.reply_field_seconds,0,120,"reply field interval");
    for(double sample:config.reply_field)finite_range(sample,-10,10,"reply field");
}
double field_at(const DownlinkConfig& config,double seconds) {
    if(!config.reply_field_seconds)return 1.;
    const auto t=std::clamp(2.*(seconds-config.scenario_time_seconds-
        config.reply_delay_seconds)/config.reply_field_seconds,0.,2.);
    const unsigned first=t>=1.;
    return std::lerp(config.reply_field[first],config.reply_field[first+1],t-first);
}
double scenario_power(const DownlinkConfig& config,double seconds,bool include_cliff=true) {
    double power=1;
    if(config.fade_period_seconds>0) {
        const auto phase=2*std::numbers::pi*std::fmod(seconds,config.fade_period_seconds)/
            config.fade_period_seconds;
        power=config.fade_min_power+(1-config.fade_min_power)*(.5+.5*std::cos(phase));
    }
    if(config.outage_period_seconds>0&&config.outage_fraction>0&&
       std::fmod(seconds,config.outage_period_seconds)<
           config.outage_period_seconds*config.outage_fraction)return 0;
    const auto field=field_at(config,seconds);
    power*=field*field;
    if(include_cliff&&config.front_end==FrontEnd::audio&&config.synthetic_fm_cliff) {
        const double cn0=config.relay_power_dbm-config.loss_db+config.antenna_gain_db-
            config.indoor_loss_db-config.noise_density_dbm_hz+10*std::log10(std::max(power,1e-30));
        const double exponent=std::clamp((config.fm_cliff_cn0_db_hz-cn0)/
            config.fm_cliff_width_db,-100.,100.);
        power/=1+std::exp(exponent);
    }
    return power;
}
DownlinkConfig relay_config(const Relay& target,const SuiteOptions& options) {
    auto result=options.channel;
    if(options.synthetic_relay_scenarios)configure_relay_channel(result,target.id);
    if(options.use_relay_power_model)
        result.relay_power_dbm=target.id=="sonate-2"?sonate_output_dbm:30.;
    else result.relay_power_dbm=options.channel.relay_power_dbm;
    return result;
}
std::uint64_t mix(std::uint64_t seed,std::uint64_t domain);
using Complex=std::complex<float>;
double sinc(double x) {
    return std::abs(x)<1e-12?1:std::sin(std::numbers::pi*x)/(std::numbers::pi*x);
}
std::vector<Complex> lowpass_taps(std::size_t count,double cutoff_hz) {
    std::vector<Complex> result(count);
    const auto half=static_cast<double>(count-1)/2;
    double total=0;
    for(std::size_t i=0;i<count;++i) {
        const auto lag=static_cast<double>(i)-half;
        const auto window=.42-.5*std::cos(2*std::numbers::pi*i/(count-1))+
                          .08*std::cos(4*std::numbers::pi*i/(count-1));
        const auto value=2*cutoff_hz/sample_rate*sinc(2*cutoff_hz*lag/sample_rate)*window;
        result[i]=static_cast<float>(value);total+=value;
    }
    for(auto& tap:result)tap/=static_cast<float>(total);
    return result;
}
std::vector<Complex> bandpass_taps(std::size_t count,double low_hz,double high_hz) {
    std::vector<Complex> result(count);
    const auto half=static_cast<double>(count-1)/2;
    const auto center=(low_hz+high_hz)*.5,width=high_hz-low_hz;
    double passband_gain=0;
    for(std::size_t i=0;i<count;++i) {
        const auto lag=static_cast<double>(i)-half;
        const auto window=.42-.5*std::cos(2*std::numbers::pi*i/(count-1))+
                          .08*std::cos(4*std::numbers::pi*i/(count-1));
        const auto magnitude=width/sample_rate*sinc(width*lag/sample_rate)*window;
        // The ideal band-pass impulse response changes sign. std::polar
        // requires a non-negative radius, so form the signed complex tap
        // directly rather than violating its precondition.
        const auto angle=2*std::numbers::pi*center*lag/sample_rate;
        result[i]=Complex(static_cast<float>(magnitude*std::cos(angle)),
                          static_cast<float>(magnitude*std::sin(angle)));
        passband_gain+=magnitude;
    }
    // The modulated low-pass prototype's gain at its passband center is the
    // sum of its real taps. Normalize explicitly: finite Blackman FIR
    // truncation otherwise biases both carrier transfer and RF-noise power.
    if(!std::isfinite(passband_gain)||passband_gain<=0)
        throw std::runtime_error("Tunnel RF passband has no finite positive gain");
    for(auto& tap:result)tap/=static_cast<float>(passband_gain);
    return result;
}
std::vector<Complex> convolve(std::span<const Complex> input,std::span<const Complex> taps,
                              std::stop_token stop) {
    std::vector<Complex> result(input.size()+taps.size()-1);
    for(std::size_t i=0;i<input.size();++i) {
        if((i%4096)==0&&stop.stop_requested())return {};
        for(std::size_t k=0;k<taps.size();++k)result[i+k]+=input[i]*taps[k];
    }
    return result;
}
ChannelOutput simulate_rf_front_end(std::span<const float> input,const DownlinkConfig& config,
                                    std::stop_token stop) {
    const auto start=Clock::now();
    ChannelOutput result;
    auto& report=result.telemetry;
    report.configuration=config;
    report.source_samples=input.size();report.seed=config.seed;
    report.scenario_time_seconds=config.scenario_time_seconds;
    report.budget=link_budget(config);
    report.reply_delay_samples=static_cast<std::size_t>(std::llround(config.reply_delay_seconds*sample_rate));
    const auto finish=[&] {
        report.output_samples=result.samples.size();report.wall_seconds=elapsed(start);
    };
    double energy=0;
    for(std::size_t i=0;i<input.size();++i) {
        if((i%4096)==0&&stop.stop_requested()) {
            report.cancelled=true;finish();return result;
        }
        if(!std::isfinite(input[i]))throw std::invalid_argument("Tunnel RF simulation received nonfinite PCM");
        energy+=double(input[i])*input[i];
    }
    report.source_mean_square=input.empty()?0:energy/input.size();
    if(input.empty()) {finish();return result;}

    // Generate the actual RF phase modulation before channel and receiver
    // processing. 0.7 peak audio gives the declared deviation_hz.
    std::vector<Complex> transmitted(input.size());
    // Anchor the free-running carrier to the pass clock so separate simulated
    // captures do not spuriously restart at zero phase. Long double and cycle
    // reduction keep the calculation useful even for long-running sessions.
    const long double capture_start=static_cast<long double>(config.scenario_time_seconds)+
                                    config.reply_delay_seconds;
    const long double start_cycles=static_cast<long double>(config.rf_offset_hz)*capture_start;
    double phase=static_cast<double>(2*std::numbers::pi_v<long double>*
                                     std::remainder(start_cycles,1.L));
    for(std::size_t n=0;n<input.size();++n) {
        if((n%4096)==0&&stop.stop_requested()) {
            report.cancelled=true;finish();return result;
        }
        const double t=double(n)/sample_rate;
        transmitted[n]=detail::fm_sample(phase,input[n],config.deviation_hz,
                                         config.rf_offset_hz,config.rf_drift_hz_s*t);
    }

    const auto channel_tail=config.spread==Spread::hf_best?hf_delay_samples:0;
    report.propagation_tail_samples=channel_tail;
    if(config.spread==Spread::hf_best) {
        report.delay_spread_ms=.5;report.doppler_width_hz=.1;
    }
    std::vector<Complex> received(transmitted.size()+channel_tail);
    channel_model::detail::FixedGaussianRay direct(.1,mix(config.seed,1));
    channel_model::detail::FixedGaussianRay echo(.1,mix(config.seed,2));
    constexpr double ray_scale=.7071067811865475244;
    for(std::size_t n=0;n<received.size();++n) {
        if((n%4096)==0&&stop.stop_requested()) {
            report.cancelled=true;finish();return result;
        }
        const long double at=config.scenario_time_seconds+config.reply_delay_seconds+
                             static_cast<long double>(n)/sample_rate;
        if(n<transmitted.size()) {
            const auto gain=config.spread==Spread::hf_best?direct.value(at)*ray_scale:std::complex<double>{1,0};
            received[n]+=transmitted[n]*Complex(static_cast<float>(gain.real()),static_cast<float>(gain.imag()));
        }
        if(config.spread==Spread::hf_best&&n>=hf_delay_samples&&n-hf_delay_samples<transmitted.size()) {
            const auto gain=echo.value(at)*ray_scale;
            received[n]+=transmitted[n-hf_delay_samples]*
                Complex(static_cast<float>(gain.real()),static_cast<float>(gain.imag()));
        }
    }

    const double cn0=report.budget.cn0_db_hz;
    report.rf_noise_variance=config.add_noise?
        sample_rate*std::pow(10.,-cn0/10.):0;
    report.noise_variance=report.rf_noise_variance;
    if(!std::isfinite(report.rf_noise_variance)||report.rf_noise_variance>1e30)
        throw std::invalid_argument("Tunnel RF noise variance exceeds the numeric workspace bound");
    report.minimum_scenario_power=1;report.maximum_scenario_power=0;
    for(std::size_t n=0;n<received.size();++n) {
        if((n%4096)==0&&stop.stop_requested()) {
            report.cancelled=true;finish();return result;
        }
        const double at=config.scenario_time_seconds+config.reply_delay_seconds+double(n)/sample_rate;
        const double power=scenario_power(config,at,false);
        report.minimum_scenario_power=std::min(report.minimum_scenario_power,power);
        report.maximum_scenario_power=std::max(report.maximum_scenario_power,power);
        report.outage_samples+=power==0;
        received[n]*=static_cast<float>(std::copysign(std::sqrt(power),field_at(config,at)));
    }

    if(config.add_noise) {
        std::mt19937_64 random(mix(config.seed,3^std::bit_cast<std::uint64_t>(config.scenario_time_seconds)));
        std::normal_distribution<double> normal(0,std::sqrt(report.rf_noise_variance*.5));
        for(std::size_t n=0;n<received.size();++n) {
            if((n%4096)==0&&stop.stop_requested()) {
                report.cancelled=true;finish();return result;
            }
            received[n]+=Complex(static_cast<float>(normal(random)),static_cast<float>(normal(random)));
        }
    }
    std::vector<float> audio;
    if(config.front_end==FrontEnd::usb) {
        // IC-7100 USB-D spectral slice. The BFO is below the nominal FM carrier.
        // The carrier is intentionally 550 Hz above dial, inside this passband.
        const auto taps=bandpass_taps(511,200,3450);
        const auto filtered_samples=received.size()+taps.size()-1;
        report.rf_peak_workspace_bytes=(transmitted.size()+received.size()+filtered_samples)*sizeof(Complex)+
            taps.size()*sizeof(Complex)+2*filtered_samples*sizeof(float);
        auto filtered=convolve(received,taps,stop);
        if(stop.stop_requested()) {report.cancelled=true;finish();return result;}
        audio.resize(filtered.size());
        for(std::size_t n=0;n<filtered.size();++n)audio[n]=2*filtered[n].real();
    } else if(config.front_end==FrontEnd::if12) {
        // Real-sampled IF representation: translate the analytic RF capture
        // to 12 kHz and retain a nominal ±6 kHz slice. This is an explicit
        // simulation assumption; a particular radio's IF output may be
        // narrower or unavailable.
        const auto taps=lowpass_taps(255,6000);
        const auto filtered_samples=received.size()+taps.size()-1;
        report.rf_peak_workspace_bytes=(transmitted.size()+received.size()+filtered_samples)*sizeof(Complex)+
            taps.size()*sizeof(Complex)+filtered_samples*sizeof(float);
        auto filtered=convolve(received,taps,stop);
        if(stop.stop_requested()) {report.cancelled=true;finish();return result;}
        audio.resize(filtered.size());
        for(std::size_t n=0;n<filtered.size();++n) {
            const double phase=2*std::numbers::pi*12000.*static_cast<double>(n)/sample_rate;
            const auto translated=filtered[n]*std::polar(1.f,static_cast<float>(phase));
            audio[n]=2*translated.real();
        }
    } else {
        // Matched conventional FM control: 12 kHz RF channel, phase
        // discriminator, then the same 200–3450 Hz recovered-audio band.
        const auto rf_taps=lowpass_taps(255,6000);
        const auto filtered_samples=received.size()+rf_taps.size()-1;
        const auto discriminator_samples=filtered_samples-1;
        const auto output_samples=discriminator_samples+255-1;
        report.rf_peak_workspace_bytes=(transmitted.size()+received.size()+filtered_samples+
            discriminator_samples+output_samples+rf_taps.size()+255)*sizeof(Complex)+
            2*output_samples*sizeof(float);
        auto filtered=convolve(received,rf_taps,stop);
        if(stop.stop_requested()||filtered.size()<2) {report.cancelled=stop.stop_requested();finish();return result;}
        std::vector<Complex> discriminator(filtered.size()-1);
        for(std::size_t n=1;n<filtered.size();++n) {
            if((n%4096)==0&&stop.stop_requested()) {
                report.cancelled=true;finish();return result;
            }
            const auto delta=std::arg(std::conj(filtered[n-1])*filtered[n]);
            discriminator[n-1]=Complex(static_cast<float>(delta*sample_rate/
                (2*std::numbers::pi*config.deviation_hz)),0);
        }
        const auto audio_taps=bandpass_taps(255,200,3450);
        auto output=convolve(discriminator,audio_taps,stop);
        if(stop.stop_requested()) {report.cancelled=true;finish();return result;}
        audio.resize(output.size());
        for(std::size_t n=0;n<output.size();++n)audio[n]=2*output[n].real();
    }
    result.samples.assign(report.reply_delay_samples+audio.size(),0);
    std::copy(audio.begin(),audio.end(),result.samples.begin()+report.reply_delay_samples);
    report.rf_start_offset_hz=config.rf_offset_hz;
    report.rf_end_offset_hz=config.rf_offset_hz+
        config.rf_drift_hz_s*double(input.size()?input.size()-1:0)/sample_rate;
    energy=0;
    for(const auto sample:result.samples)energy+=double(sample)*sample;
    report.realized_mean_square=result.samples.empty()?0:energy/result.samples.size();
    finish();return result;
}
std::array<double,hilbert_size> hilbert_taps() {
    std::array<double,hilbert_size> result{};
    for(std::size_t k=0;k<result.size();++k) {
        const auto lag=static_cast<int>(k)-static_cast<int>(hilbert_half);
        if(lag%2)result[k]=2/(std::numbers::pi*lag)*
            (.54-.46*std::cos(2*std::numbers::pi*k/(hilbert_size-1)));
    }
    return result;
}
std::uint64_t mix(std::uint64_t seed,std::uint64_t domain) {
    return channel_model::detail::random_process_mix(seed^
        channel_model::detail::random_process_mix(domain));
}
std::string_view outcome_name(TrialOutcome outcome) {
    switch(outcome) {
    case TrialOutcome::received:return "stripe received";
    case TrialOutcome::not_received:return "stripe not received";
    case TrialOutcome::unavailable:return "unavailable";
    case TrialOutcome::cancelled:return "cancelled";
    }
    return "unknown";
}

DownlinkTrial trial(const Relay& relay,unsigned divider,double loss,Spread spread,
                    const SuiteOptions& options,std::size_t id,std::stop_token stop) {
    const auto start=Clock::now();
    const auto cpu=cpu_clock();
    DownlinkTrial result;
    result.id=id;result.relay_id=relay.id;result.divider=divider;
    result.loss_db=loss;result.spread=spread;
    const auto finish=[&] {
        const auto end=cpu_clock();
        result.wall_seconds=elapsed(start);
        result.cpu_seconds=std::max(0.,end.seconds-cpu.seconds);
        result.thread_cpu_clock=cpu.thread&&end.thread;
    };
    if(stop.stop_requested()) {
        result.outcome=TrialOutcome::cancelled;finish();return result;
    }
    auto config=relay_config(relay,options);
    config.loss_db=loss;config.spread=spread;
    if(options.ssb_slow&&sideband_reception(divider))config.front_end=FrontEnd::usb;
    config.scenario_time_seconds+=options.pass_seconds*.5;
    // Paired loss levels use the same fading realization and standardized
    // random draws; pass-use rows additionally share the exact receive call.
    config.seed=mix(config.seed,mix(static_cast<std::uint64_t>(relay.norad),
                                  divider*2+(spread==Spread::none)));
    // Keep all loss points in a round paired on one deterministic channel
    // realization, while allowing later rounds to explore fresh realizations.
    if(options.round)config.seed=mix(config.seed,options.round);
    const auto width=stripe_bytes(divider,options.page);
    std::vector<std::uint8_t> expected(width);
    for(std::size_t i=0;i<expected.size();++i)
        expected[i]=static_cast<std::uint8_t>(mix(config.seed,i));
    const unsigned ordinal=options.page?1:3;
    const unsigned record_slot=options.page?0:2;
    const auto payload=encode_payload(divider,ordinal,expected,record_slot,false,options.page);
    result.payload_bytes=payload.size();
    const auto uplink=transmit("N0CALL",relay.digipeater_path,payload);
    // This is conditional DIGITAL regeneration. We never receive the uplink
    // packet, and the downlink decoder sees changed source, H-bit and padding.
    TransmitOptions regenerated;
    regenerated.path_repeated=true;regenerated.opening_flags=19;
    const auto downlink=transmit("W1AW",relay.digipeater_path,payload,regenerated);
    result.uplink_samples=uplink.size();result.downlink_samples=downlink.size();
    auto capture=simulate_downlink(downlink,config,stop);
    result.channel=capture.telemetry;
    result.peak_owned_bytes=(uplink.capacity()+downlink.capacity()+capture.samples.capacity())*
        sizeof(float)+payload.capacity()+expected.capacity();
    result.peak_owned_bytes+=capture.telemetry.rf_peak_workspace_bytes;
    // Charge the channel's temporary analytic buffer as an upper bound while
    // it is alive; receiver-private workspace is not reported as measured RAM.
    if(spread==Spread::hf_best)
        result.peak_owned_bytes+=(downlink.size()+hilbert_size-1)*sizeof(std::complex<float>);
    if(stop.stop_requested()||capture.telemetry.cancelled) {
        result.outcome=TrialOutcome::cancelled;finish();return result;
    }
    Search search;
    search.intensive=divider>=5;
    search.page=options.page;
    search.ssb=config.front_end==FrontEnd::usb;
    const auto decoded=detect(capture.samples,divider,search,stop);
    if(decoded) {
        result.decoded_bytes=decoded->data.size();result.confidence=decoded->confidence;
    }
    if(stop.stop_requested())result.outcome=TrialOutcome::cancelled;
    else if(decoded&&decoded->ordinal==ordinal&&decoded->record_slot==record_slot&&decoded->data==expected) {
        result.outcome=TrialOutcome::received;
        result.detail=options.page?"native compact-page stripe search":
            divider>=5?"native historical payload search":"native synchronous payload search";
    } else {
        result.outcome=TrialOutcome::not_received;
        result.detail=decoded?"detected stripe differed from the source oracle":
                              "no stripe passed native receive checks";
    }
    finish();return result;
}
void add_cases(SuiteReport& report,const Relay& relay,unsigned divider,double loss,
               Spread spread,double exchange_seconds,const SuiteOptions& options,
               const DownlinkTrial* measured) {
    auto config=relay_config(relay,options);
    config.loss_db=loss;config.spread=spread;
    if(options.ssb_slow&&sideband_reception(divider))config.front_end=FrontEnd::usb;
    auto stripes=stripes_per_record(divider,options.page);
    if(options.page&&divider==100)
        stripes=std::clamp<std::size_t>(std::size_t(options.pass_seconds/exchange_seconds),
                                        minimum_slow_page_exchanges,stripes);
    if(options.page&&divider==50)
        stripes=std::clamp<std::size_t>(std::size_t(options.pass_seconds/exchange_seconds),
                                        stripes,2*stripes);
    for(const auto use:pass_uses) {
        SuiteCase row;
        row.relay_id=relay.id;row.divider=divider;row.loss_db=loss;
        row.spread=spread;row.pass_use=use;
        row.page=options.page;
        row.record_bytes=options.page?page_record_bytes:fixed_record_bytes;
        row.pass=pass_budget(use,options.pass_seconds,exchange_seconds,stripes);
        const double window_start=config.scenario_time_seconds+
            (options.pass_seconds-row.pass.usable_seconds)*.5;
        const double cn0=link_budget(config).cn0_db_hz;
        const double required=12+10*std::log10(double(native_baud)/divider);
        std::size_t current_train=0;
        std::vector<std::uint8_t> exchange_available;
        const bool bounded_projection=measured&&row.pass.complete_exchanges<=maximum_projected_exchanges;
        if(bounded_projection)exchange_available.reserve(row.pass.complete_exchanges);
        bool train_feasible=true;
        for(std::size_t i=0;i<row.pass.complete_exchanges;++i) {
            const double midpoint=(options.pass_seconds-row.pass.usable_seconds)*.5+(i+.5)*exchange_seconds;
            bool blocked=pass_edge_blocked(options.pass_seconds,midpoint,options.blocked_percent),faded=false;
            // Five deterministic probes per downlink span evaluate modeled
            // availability. They are not five independent receive trials.
            const double uplink=measured?measured->uplink_samples/double(sample_rate):0;
            const double downlink=measured?measured->downlink_samples/double(sample_rate):0;
            for(unsigned probe=0;probe<5;++probe) {
                const double at=window_start+i*exchange_seconds+uplink+
                    config.reply_delay_seconds+downlink*probe/4.;
                const double power=scenario_power(config,at);
                blocked|=scenario_power(config,at,false)==0;
                faded|=cn0+10*std::log10(std::max(power,1e-30))<required;
            }
            row.pass.blocked_exchanges+=blocked;
            row.pass.faded_exchanges+=!blocked&&faded;
            row.pass.feasible_exchanges+=!blocked&&!faded;
            if(bounded_projection)exchange_available.push_back(!blocked&&!faded);
            train_feasible&=!blocked&&!faded;
            if(++current_train==stripes) {
                row.pass.feasible_trains+=train_feasible;
                current_train=0;train_feasible=true;
            }
        }
        if(bounded_projection)row.pass.accumulated_record=
            project_record_erasures(divider,exchange_available,options.page);
        if(row.pass.accumulated_record)row.record_bytes=row.pass.accumulated_record->record_bytes;
        if(measured) {
            row.trial_id=measured->id;row.outcome=measured->outcome;
            row.detail=options.page?"page stripe measured; projected byte coverage is not complete-page decoding":
                "shared measured stripe; known-erasure projection across complete same-record repeats, not full-record decoding";
            if(row.pass.complete_trains==0) {
                row.outcome=TrialOutcome::unavailable;
                row.detail="pass-use window cannot fit one complete fixed-record train";
            } else if(!row.pass.accumulated_record) {
                row.outcome=TrialOutcome::unavailable;
                row.detail="record erasure projection exceeds its bounded exchange inventory";
            } else if(!row.pass.accumulated_record->feasible) {
                row.outcome=TrialOutcome::unavailable;
                row.detail="synthetic interruptions exceed initialization coverage or inner RS erasure capacity across complete repeats";
            } else if(options.page) {
                row.detail="shared measured page stripe, projected erasure coverage only, no complete-page receiver trial";
            }
        } else {
            row.outcome=TrialOutcome::unavailable;
            row.detail=unavailable_reason(relay,divider);
        }
        report.cases.push_back(std::move(row));
    }
}
} // namespace

void configure_relay_channel(DownlinkConfig& config,std::string_view id) {
    const auto* target=relay(id);
    if(!target)throw std::invalid_argument("Unknown Tunnel relay scenario");
    config.relay_power_dbm=id=="sonate-2"?sonate_output_dbm:30.;
    config.reply_field_seconds=0;
    if(id=="sonate-2") {
        // The greeting cadence is published, its duration is assumed.
        // There is no measured recurring 36 s attitude fade.
        config.fade_period_seconds=0;config.fade_min_power=1;
        config.outage_period_seconds=120;config.outage_fraction=1./120;
    } else {
        config.fade_period_seconds=90;config.fade_min_power=.25;
        config.outage_period_seconds=180;config.outage_fraction=.04;
    }
    // Both presets are deliberately bounded synthetic stresses. A real radio
    // discriminator, its threshold and spacecraft attitude remain unmeasured.
    config.synthetic_fm_cliff=true;
    config.fm_cliff_cn0_db_hz=40;config.fm_cliff_width_db=2;
}

std::string_view spread_name(Spread spread) {
    switch(spread) {
    case Spread::none:return "None";
    case Spread::hf_best:return "HF Best (0.1 Hz / 0.5 ms)";
    }
    return "Unknown";
}
LinkBudget link_budget(const DownlinkConfig& config) {
    validate(config);
    LinkBudget result;
    result.received_power_dbm=config.relay_power_dbm-config.loss_db+
        config.antenna_gain_db-config.indoor_loss_db;
    result.cn0_db_hz=result.received_power_dbm-config.noise_density_dbm_hz;
    result.planning_cn0_db_hz=result.cn0_db_hz-config.margin_db;
    return result;
}
double planning_margin_db(const DownlinkConfig& config,unsigned divider) {
    if(std::ranges::find(rate_dividers,divider)==rate_dividers.end())
        throw std::invalid_argument("Invalid Tunnel rate divider");
    return link_budget(config).planning_cn0_db_hz-(10*std::log10(double(native_baud)/divider)+12);
}
ChannelOutput simulate_downlink(std::span<const float> input,const DownlinkConfig& config,
                                std::stop_token stop) {
    const auto start=Clock::now();
    validate(config);
    if(input.size()>maximum_source_samples)
        throw std::invalid_argument("Tunnel simulated reply exceeds 120 seconds");
    if(config.front_end!=FrontEnd::audio)
        return simulate_rf_front_end(input,config,stop);
    ChannelOutput result;
    auto& report=result.telemetry;
    report.configuration=config;
    report.source_samples=input.size();report.seed=config.seed;
    report.scenario_time_seconds=config.scenario_time_seconds;
    report.budget=link_budget(config);
    report.reply_delay_samples=static_cast<std::size_t>(std::llround(config.reply_delay_seconds*sample_rate));
    const auto finish=[&] {
        report.output_samples=result.samples.size();report.wall_seconds=elapsed(start);
    };
    double energy=0;
    for(std::size_t i=0;i<input.size();++i) {
        if((i%4096)==0&&stop.stop_requested()) {
            report.cancelled=true;finish();return result;
        }
        if(!std::isfinite(input[i]))
            throw std::invalid_argument("Tunnel simulation received nonfinite PCM");
        energy+=double(input[i])*input[i];
    }
    report.source_mean_square=input.empty()?0:energy/input.size();
    if(input.empty()) {finish();return result;}
    const auto tail=config.spread==Spread::hf_best?hilbert_size-1+hf_delay_samples:0;
    report.propagation_tail_samples=tail;
    result.samples.assign(report.reply_delay_samples+input.size()+tail,0);
    if(config.spread==Spread::none) {
        std::copy(input.begin(),input.end(),result.samples.begin()+report.reply_delay_samples);
    } else {
        report.delay_spread_ms=.5;report.doppler_width_hz=.1;
        const auto taps=hilbert_taps();
        std::vector<std::complex<float>> analytic(input.size()+hilbert_size-1);
        for(std::size_t n=0;n<analytic.size();++n) {
            if((n%4096)==0&&stop.stop_requested()) {
                result.samples.clear();report.cancelled=true;finish();return result;
            }
            double q=0;
            const auto first=n>=input.size()?n-input.size()+1:0;
            const auto last=std::min(n+1,hilbert_size);
            for(auto k=first;k<last;++k)if(taps[k]!=0)q+=taps[k]*input[n-k];
            const auto i=n>=hilbert_half&&n-hilbert_half<input.size()?input[n-hilbert_half]:0;
            analytic[n]={i,static_cast<float>(q)};
        }
        channel_model::detail::FixedGaussianRay direct(.1,mix(config.seed,1));
        channel_model::detail::FixedGaussianRay echo(.1,mix(config.seed,2));
        constexpr double scale=.7071067811865475244;
        for(std::size_t n=0;n<input.size()+tail;++n) {
            if((n%4096)==0&&stop.stop_requested()) {
                result.samples.clear();report.cancelled=true;finish();return result;
            }
            const long double seconds=config.scenario_time_seconds+
                config.reply_delay_seconds+static_cast<long double>(n)/sample_rate;
            std::complex<double> value{};
            if(n<analytic.size())value+=std::complex<double>(analytic[n])*direct.value(seconds)*scale;
            if(n>=hf_delay_samples&&n-hf_delay_samples<analytic.size())
                value+=std::complex<double>(analytic[n-hf_delay_samples])*echo.value(seconds)*scale;
            result.samples[report.reply_delay_samples+n]=static_cast<float>(value.real());
        }
    }
    // Real white PCM has Nyquist bandwidth Fs/2. C/N0 is calibrated to the
    // nominal source power before fading, not to this realization's gain.
    const double reference_power=report.source_mean_square>0?report.source_mean_square:.245;
    report.noise_variance=config.add_noise?
        reference_power*(sample_rate/2.)*std::pow(10.,-report.budget.cn0_db_hz/10):0;
    if(!std::isfinite(report.noise_variance)||report.noise_variance>1e30)
        throw std::invalid_argument("Tunnel noise variance exceeds the numeric workspace bound");
    std::mt19937_64 random(mix(config.seed,3^std::bit_cast<std::uint64_t>(config.scenario_time_seconds)));
    std::normal_distribution<double> normal;
    const auto sigma=std::sqrt(report.noise_variance);
    energy=0;
    report.minimum_scenario_power=1;report.maximum_scenario_power=0;
    for(std::size_t i=0;i<result.samples.size();++i) {
        if((i%4096)==0&&stop.stop_requested()) {
            result.samples.clear();report.cancelled=true;finish();return result;
        }
        const double at=config.scenario_time_seconds+double(i)/sample_rate;
        const double power=scenario_power(config,at);
        report.minimum_scenario_power=std::min(report.minimum_scenario_power,power);
        report.maximum_scenario_power=std::max(report.maximum_scenario_power,power);
        report.outage_samples+=scenario_power(config,at,false)==0;
        result.samples[i]*=static_cast<float>(std::copysign(std::sqrt(power),field_at(config,at)));
        if(config.add_noise)result.samples[i]+=static_cast<float>(sigma*normal(random));
        energy+=double(result.samples[i])*result.samples[i];
    }
    report.realized_mean_square=energy/result.samples.size();
    finish();return result;
}

std::string_view pass_use_name(PassUse use) {
    switch(use) {
    case PassUse::shortest:return "Shortest";
    case PassUse::percent10:return "10%";
    case PassUse::percent25:return "25%";
    case PassUse::percent50:return "50%";
    case PassUse::percent75:return "75%";
    }
    return "Unknown";
}
RecordErasureProjection project_record_erasures(unsigned divider,
        std::span<const std::uint8_t> available,bool page) {
    const auto stripes=stripes_per_record(divider,page),width=stripe_bytes(divider,page);
    const bool extended=page&&divider==50&&available.size()>stripes;
    const auto record_bytes=page?(extended?page_coded_bytes:page_record_bytes):fixed_record_bytes;
    if(available.size()>maximum_projected_exchanges||
       std::ranges::any_of(available,[](auto value){return value>1;}))
        throw std::invalid_argument("Tunnel erasure projection exceeds its bounded binary exchange inventory");
    RecordErasureProjection result;
    result.record_bytes=record_bytes;
    result.complete_repeats=available.size()/stripes;
    result.exchanges_considered=result.complete_repeats*stripes;
    if(page&&((divider==100&&available.size()>=minimum_slow_page_exchanges)||
              (divider==50&&available.size()>=stripes)))
        result.exchanges_considered=available.size();
    result.ignored_partial_exchanges=available.size()-result.exchanges_considered;
    std::bitset<fixed_record_bytes> observed;
    for(std::size_t index=0;index<result.exchanges_considered;++index)if(available[index]) {
        ++result.available_exchanges;
        const auto shape=transmission_stripe(divider,index,page);
        for(std::size_t byte=0;byte<width;++byte)
            observed[record_byte_offset(divider,shape.ordinal,byte,page)]=true;
    }
    result.observed_record_bytes=observed.count();
    if(page) {
        // Each reply carries whole pairs of initialization equations.
        for(unsigned i=0;i<page_code::rows;++i) {
            const auto at=page_code::offset(i);
            if(observed[at]&&observed[at+1])++result.observed_initialization_symbols;
        }
        result.missing_initialization_coordinates=2*(page_code::required-
            std::min(page_code::required,result.observed_initialization_symbols));
        const auto body=result.observed_record_bytes/2-result.observed_initialization_symbols;
        result.erased_inner_symbols=(extended?2:1)*page_body_symbols-body;
        const auto fits=[&](std::size_t first_parity) {
            return !result.missing_initialization_coordinates&&
                result.erased_inner_symbols<=first_parity+(extended?page_body_symbols:0);
        };
        result.feasible=fits(page_parity_symbols);
        result.compact_page_feasible=fits(short_page_parity_symbols);
        result.tiny_page_feasible=fits(tiny_page_parity_symbols);
        result.micro_page_feasible=fits(micro_page_parity_symbols);
        result.nano_page_feasible=fits(nano_page_parity_symbols);
        return result;
    }
    result.missing_initialization_coordinates=0;
    for(std::size_t byte=0;byte<16;++byte) {
        bool present=false;
        for(std::size_t copy=0;copy<4;++copy)present|=observed[byte+16*copy];
        result.missing_initialization_coordinates+=!present;
    }
    result.erased_inner_symbols=0;
    for(std::size_t byte=64;byte<record_bytes;byte+=2)
        result.erased_inner_symbols+=!observed[byte]||!observed[byte+1];
    result.feasible=result.missing_initialization_coordinates==0&&result.erased_inner_symbols<=parity_symbols(divider);
    return result;
}

PassUse pass_use(unsigned percent) {
    switch(percent) {
    case 0:return PassUse::shortest;
    case 10:return PassUse::percent10;
    case 25:return PassUse::percent25;
    case 50:return PassUse::percent50;
    case 75:return PassUse::percent75;
    default:throw std::invalid_argument("Tunnel pass-use percentage is invalid");
    }
}
double exchange_seconds(unsigned divider,double delay,bool page) {
    finite_range(delay,0,120,"relay delay");
    // Printable body has no bit stuffing. 80 bytes cover our 48 flags,
    // addresses, control, PID and stuffed FCS, with conservative padding.
    return 2*(payload_bytes(divider,page)+80)/150.+1.85+delay;
}
bool pass_edge_blocked(double seconds,double midpoint,unsigned percent) {
    const auto edge=seconds*(percent*.01);
    return percent&&(midpoint<edge||midpoint>=seconds-edge);
}
PassBudget pass_budget(PassUse use,double pass_seconds,double exchange_seconds,
                       std::size_t stripes_per_train) {
    finite_range(pass_seconds,.001,7*86400,"pass duration");
    finite_range(exchange_seconds,.001,7*86400,"exchange/train duration");
    if(stripes_per_train==0||stripes_per_train>fixed_record_bytes)
        throw std::invalid_argument("Tunnel train stripe count is outside its local bound");
    double fraction=0;
    switch(use) {
    case PassUse::shortest:break;
    case PassUse::percent10:fraction=.10;break;
    case PassUse::percent25:fraction=.25;break;
    case PassUse::percent50:fraction=.50;break;
    case PassUse::percent75:fraction=.75;break;
    default:throw std::invalid_argument("Tunnel pass-use choice is invalid");
    }
    PassBudget result;
    const double train_seconds=exchange_seconds*stripes_per_train;
    result.usable_seconds=std::min(pass_seconds,std::max(train_seconds,pass_seconds*fraction));
    result.exchange_seconds=exchange_seconds;
    result.stripes_per_train=stripes_per_train;
    result.complete_exchanges=static_cast<std::size_t>(
        std::floor((result.usable_seconds+1e-9)/exchange_seconds));
    result.complete_trains=result.complete_exchanges/stripes_per_train;
    return result;
}

SuiteReport run_suite(const SuiteOptions& options,std::stop_token stop,SuiteProgress progress) {
    const auto start=Clock::now();
    validate(options.channel);
    finite_range(options.pass_seconds,.001,7200,"suite pass duration");
    finite_range(options.blocked_percent,0,50,"blocked portion at each end");
    if(options.losses_db.size()<10||options.losses_db.size()>64)
        throw std::invalid_argument("Tunnel suite needs 10 to 64 distinct loss levels");
    std::set<double> losses;
    for(const auto loss:options.losses_db) {
        finite_range(loss,0,300,"suite downlink loss");losses.insert(loss);
    }
    if(losses.size()!=options.losses_db.size())
        throw std::invalid_argument("Tunnel suite downlink loss levels must be distinct");
    if(options.spreads.empty()||options.spreads.size()>2)
        throw std::invalid_argument("Tunnel suite needs None, HF Best or both spreads");
    std::set<Spread> spreads;
    for(const auto spread:options.spreads) {
        if(spread!=Spread::none&&spread!=Spread::hf_best)
            throw std::invalid_argument("Tunnel suite spread must be None or HF Best");
        if(!spreads.insert(spread).second)
            throw std::invalid_argument("Tunnel suite spread choices must be distinct");
    }
    if(options.relay_id&&!relay(*options.relay_id))
        throw std::invalid_argument("Tunnel suite target is outside the Tunnel relay catalog");
    SuiteReport result;
    std::size_t planned=0;
    for(const auto& target:relays())if(!options.relay_id||*options.relay_id==target.id)
        for(const auto divider:rate_dividers)if(available(target,divider))
            planned+=losses.size()*spreads.size();
    for(const auto& target:relays()) {
        if(options.relay_id&&*options.relay_id!=target.id)continue;
        for(const auto divider:rate_dividers)for(const auto spread:options.spreads) {
            const auto run=[&](double loss) {
                if(stop.stop_requested()) {result.cancelled=true;return false;}
                if(!available(target,divider)) {
                    add_cases(result,target,divider,loss,spread,1,options,nullptr);
                    return true;
                }
                auto measured=trial(target,divider,loss,spread,options,
                                    result.measured_trials()+1,stop);
                if(progress)progress(measured,measured.id,planned);
                const double exchange=exchange_seconds(divider,options.channel.reply_delay_seconds,options.page);
                add_cases(result,target,divider,loss,spread,std::max(.001,exchange),options,&measured);
                result.trials.push_back(measured);
                if(measured.outcome==TrialOutcome::cancelled||stop.stop_requested()) {
                    result.cancelled=true;return false;
                }
                return true;
            };
            for(const auto loss:losses)if(!run(loss)) {
                result.wall_seconds=elapsed(start);return result;
            }
        }
    }
    result.wall_seconds=elapsed(start);return result;
}

std::string format_trial(const DownlinkTrial& trial) {
    std::ostringstream out;
    out<<trial.relay_id<<" / "<<trial.divider<<"x ("<<native_baud/trial.divider
       <<" Hz) / "<<trial.loss_db<<" dB / "<<spread_name(trial.spread)<<" · seed "
       <<trial.channel.configuration.seed<<" · "
       <<outcome_name(trial.outcome)<<"; C/N0 "<<std::fixed<<std::setprecision(1)
       <<trial.channel.budget.cn0_db_hz<<" dB-Hz; "<<std::setprecision(3)
       <<trial.wall_seconds<<" s wall, "<<trial.cpu_seconds<<" s "
       <<(trial.thread_cpu_clock?"thread":"process")<<" CPU; "
       <<trial.channel.output_samples<<" samples; "<<trial.peak_owned_bytes
       <<" B tracked buffers (excludes RX/TX scratch); confidence "<<trial.confidence
       <<"; "<<trial.decoded_bytes<<" decoded opaque bytes; "
       <<(trial.channel.configuration.front_end==FrontEnd::audio?"equivalent post-FM audio":
          trial.channel.configuration.front_end==FrontEnd::usb?"modeled USB-D RF capture":
          trial.channel.configuration.front_end==FrontEnd::if12?"modeled 12 kHz IF capture":
          "modeled conventional FM RF capture")<<"; conditional digital uplink";
    const auto& config=trial.channel.configuration;
    out<<"; relay "<<config.relay_power_dbm<<" dBm, floor "<<config.noise_density_dbm_hz
       <<" dBm/Hz; seed "<<config.seed<<", pass clock "<<config.scenario_time_seconds<<" s";
    if(config.fade_period_seconds>0||config.outage_period_seconds>0||config.synthetic_fm_cliff) {
        out<<"; synthetic fade "<<config.fade_period_seconds<<" s / power floor "
           <<config.fade_min_power<<", outage "<<100*config.outage_fraction<<"% / "
           <<config.outage_period_seconds<<" s; scenario power "
           <<trial.channel.minimum_scenario_power<<".."<<trial.channel.maximum_scenario_power
           <<", "<<trial.channel.outage_samples<<" blocked samples";
        if(config.front_end==FrontEnd::audio&&config.synthetic_fm_cliff)out<<"; synthetic FM cliff "<<config.fm_cliff_cn0_db_hz
           <<" dB-Hz / "<<config.fm_cliff_width_db<<" dB transition";
    }
    if(!trial.detail.empty())out<<"; "<<trial.detail;
    return out.str();
}
std::string format_case(const SuiteCase& row) {
    std::ostringstream out;
    out<<row.relay_id<<" / "<<row.divider<<"x / "<<row.loss_db<<" dB / "
       <<spread_name(row.spread)<<" / Pass use "<<pass_use_name(row.pass_use)
       <<": "<<outcome_name(row.outcome)<<"; "<<std::fixed<<std::setprecision(3)
       <<row.pass.usable_seconds<<" s available, "<<row.pass.exchange_seconds
       <<" s per exchange, "<<row.pass.complete_exchanges<<" exchange budgets; "
       <<row.pass.feasible_exchanges<<" model-feasible, "<<row.pass.blocked_exchanges
       <<" blocked, "<<row.pass.faded_exchanges<<" faded; "<<row.pass.feasible_trains
       <<'/'<<row.pass.complete_trains<<" uninterrupted model-feasible fixed-record trains ("
       <<row.pass.stripes_per_train<<" stripes/train)";
    if(row.page)out<<"; fixed compact page "<<row.record_bytes<<" bytes";
    if(row.pass.accumulated_record) {
        const auto& record=*row.pass.accumulated_record;
        out<<"; combined erasure-only "<<(row.page?"page ":"record ")
           <<(record.feasible?"feasible":"infeasible")
           <<" over "<<record.exchanges_considered<<" credited exchanges, "<<record.observed_record_bytes
           <<'/'<<record.record_bytes<<" bytes, "<<record.missing_initialization_coordinates
           <<(row.page?"/16 initialization rank deficit, ":"/16 initialization coordinates missing, ")
           <<record.erased_inner_symbols<<'/'
           <<(row.page?page_parity_symbols+(record.record_bytes==page_coded_bytes?page_body_symbols:0):
                        parity_symbols(row.divider))<<" inner erasure symbols";
        if(row.page)out<<", 50-bit page "<<(record.compact_page_feasible?"feasible":"infeasible")
                       <<", 34-bit page "<<(record.tiny_page_feasible?"feasible":"infeasible")
                       <<", 26-bit page "<<(record.micro_page_feasible?"feasible":"infeasible")
                       <<", 10-bit page "<<(record.nano_page_feasible?"feasible":"infeasible");
        if(record.ignored_partial_exchanges)out<<"; "<<record.ignored_partial_exchanges
            <<" incomplete-repeat exchanges not credited";
    }
    if(row.trial_id)out<<"; shared measured trial #"<<*row.trial_id;
    if(!row.detail.empty())out<<"; "<<row.detail;
    return out.str();
}
std::string summarize_suite(const SuiteReport& report) {
    std::size_t received=0,failed=0,unavailable=0;
    double cpu=0;
    for(const auto& trial:report.trials) {
        received+=trial.outcome==TrialOutcome::received;
        failed+=trial.outcome==TrialOutcome::not_received;
        cpu+=trial.cpu_seconds;
    }
    for(const auto& row:report.cases)unavailable+=row.outcome==TrialOutcome::unavailable;
    std::ostringstream out;
    const bool ssb=std::ranges::any_of(report.trials,[](const auto& item) {
        return item.channel.configuration.front_end==FrontEnd::usb;
    });
    out<<(report.cancelled?"Cancelled · ":"Finished · ")<<report.measured_trials()
       <<" actual native downlink trials, "<<received<<" exact opaque stripes, "
       <<failed<<" receive failures; "<<report.cases.size()<<" pass-use rows ("
       <<unavailable<<" unavailable), shared trial IDs are not independent trials. "
       <<std::fixed<<std::setprecision(3)<<report.wall_seconds<<" s wall, "<<cpu
       <<" s sampled CPU. Digital uplink is assumed accepted; single-stripe results "
       <<(ssb?"include modeled USB-D RF captures":"use equivalent post-FM audio")
       <<" and do not qualify a physical RF threshold, "
         "full-pass delivery, authentication or physical radios.";
    return out.str();
}
} // namespace datapump::tunnel
