#include "fast_test_key.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/simulation.hpp"
#include "datapump/resampler.hpp"
#include "fast/fsk_active_word.hpp"
#include "fast/fsk_compatibility.hpp"
#include "fast/fsk_receiver.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/ssb_receiver.hpp"
#include "fast/sync_keystream.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string_view>

using namespace datapump;
using namespace datapump::fast;
namespace {
void check(bool value,const char* message) { if(!value) throw Error(message); }

double number(std::string_view value,const char* name) {
    double result=0;
    const auto parsed=std::from_chars(value.data(),value.data()+value.size(),result);
    if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||!std::isfinite(result))
        throw Error(std::string("Invalid ")+name);
    return result;
}

std::size_t select_mode(std::string_view value) {
    const auto& modes=fsk_modes();
    for(std::size_t i=0;i<modes.size();++i) if(modes[i].id==value) return i;
    std::size_t index=0;
    const auto parsed=std::from_chars(value.data(),value.data()+value.size(),index);
    if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||index>=modes.size())
        throw Error("Mode must be a catalog ID or index 0..1");
    return index;
}

struct Options {
    std::size_t mode=0; // Four-tone catalog mode.
    Channel channel=Channel::acoustic_short;
    std::uint32_t sample_rate=48000;
    std::optional<double> noise_dbm_hz;
    std::optional<double> snr_2500_db;
    double delay_ms=0,doppler_hz=0,selective_slow=0,selective_fast=0;
    double clock_ppm=0,phase_degrees=0;
    std::uint64_t seed=417;
    bool omit_terminal_control=false;
    bool overlap_terminal_control=false;
    bool busy_quiet_control=false;
    bool expect_no_acquisition=false;
    bool allow_one_unconverged_ldpc_frame=false;
    bool preamble_reserve=false;
    enum class Encryption { both,public_only,keyed_only } encryption=Encryption::both;
};

Options options(int argc,char** argv) {
    Options out;
    for(int i=1;i<argc;++i) {
        const std::string_view arg(argv[i]);
        const auto value=[&](std::string_view prefix) { return arg.substr(prefix.size()); };
        if(arg.starts_with("--mode=")) out.mode=select_mode(value("--mode="));
        else if(arg=="--channel=ssb")out.channel=Channel::ssb;
        else if(arg=="--channel=fm")out.channel=Channel::fm;
        else if(arg=="--channel=acoustic")out.channel=Channel::acoustic;
        else if(arg.starts_with("--clock-ppm="))out.clock_ppm=number(value("--clock-ppm="),"clock bound");
        else if(arg.starts_with("--phase-deg="))out.phase_degrees=number(value("--phase-deg="),"phase diffusion");
        else if(arg=="--omit-terminal-control")out.omit_terminal_control=true;
        else if(arg=="--overlap-terminal-control")out.overlap_terminal_control=true;
        else if(arg=="--busy-quiet-control")out.busy_quiet_control=true;
        else if(arg=="--expect-no-acquisition")out.expect_no_acquisition=true;
        else if(arg=="--allow-one-unconverged-ldpc-frame")out.allow_one_unconverged_ldpc_frame=true;
        else if(arg=="--preamble-reserve")out.preamble_reserve=true;
        else if(arg.starts_with("--sample-rate=")) {
            unsigned rate=0;const auto v=value("--sample-rate=");
            const auto parsed=std::from_chars(v.data(),v.data()+v.size(),rate);
            if(parsed.ec!=std::errc{}||parsed.ptr!=v.data()+v.size()||rate>192000)
                throw Error("Invalid sample rate");
            out.sample_rate=rate;
        } else if(arg.starts_with("--noise-dbm-hz=")) out.noise_dbm_hz=number(value("--noise-dbm-hz="),"noise reference power");
        else if(arg.starts_with("--snr-2500-db=")) out.snr_2500_db=number(value("--snr-2500-db="),"2500 Hz reference SNR");
        else if(arg.starts_with("--encrypted=")) {
            const auto selected=value("--encrypted=");
            if(selected=="both")out.encryption=Options::Encryption::both;
            else if(selected=="public")out.encryption=Options::Encryption::public_only;
            else if(selected=="keyed")out.encryption=Options::Encryption::keyed_only;
            else throw Error("--encrypted must be public, keyed, or both");
        }
        else if(arg.starts_with("--delay-ms=")) out.delay_ms=number(value("--delay-ms="),"delay spread");
        else if(arg.starts_with("--doppler-hz=")) out.doppler_hz=number(value("--doppler-hz="),"Doppler spread");
        else if(arg.starts_with("--selective-slow=")) out.selective_slow=number(value("--selective-slow="),"slow selective amplitude");
        else if(arg.starts_with("--selective-fast=")) out.selective_fast=number(value("--selective-fast="),"fast selective amplitude");
        else if(arg=="--ideal-timing-reference")
            throw Error("--ideal-timing-reference is unsupported: the operating Fast FSK receiver uses unknown input only");
        else if(arg.starts_with("--seed=")) {
            const auto v=value("--seed=");const auto parsed=std::from_chars(v.data(),v.data()+v.size(),out.seed);
            if(parsed.ec!=std::errc{}||parsed.ptr!=v.data()+v.size()) throw Error("Invalid random seed");
        } else throw Error("Options: --mode=ID|0..1 --channel=acoustic|ssb|fm --sample-rate=Hz "
            "--noise-dbm-hz=dBm/Hz OR --snr-2500-db=dB --encrypted=public|keyed|both "
            "--delay-ms=ms --doppler-hz=Hz --clock-ppm=ppm --phase-deg=degrees/sqrt(s) "
            "--selective-slow=fraction --selective-fast=fraction --seed=N --omit-terminal-control "
            "--overlap-terminal-control --busy-quiet-control --allow-one-unconverged-ldpc-frame "
            "--preamble-reserve (input model: unknown)");
    }
    if(out.noise_dbm_hz&&out.snr_2500_db)
        throw Error("Use either --noise-dbm-hz or --snr-2500-db, not both");
    return out;
}

enum class TerminalControl { ordinary, competing_tone, busy_quiet };

void run(const Options& option,bool encrypted,TerminalControl control=TerminalControl::ordinary) {
    const bool overlap_terminal=control==TerminalControl::competing_tone;
    const bool busy_quiet=control==TerminalControl::busy_quiet;
    auto p=capacity_profile(option.channel);
    apply_fsk_mode(p,fsk_modes()[option.mode].id);
    p.sample_rate=option.sample_rate;
    p.generous_preamble=option.preamble_reserve;
    // Keep the bounded weak-SNR fixture below local audio headroom before
    // either effect admission or SimulationChannel noise normalization.
    p.amplitude=.001;
    validate(p);
    const fsk::Schedule schedule(p);
    const bool active=schedule.active_training();
    check(cycle_intervals(p)==1,"FSK bootstrap must fit one fixed coding cycle");

    SimulationSettings settings;
    settings.seed=option.seed;
    settings.noise_dbm_hz=option.noise_dbm_hz;
    if(option.snr_2500_db) {
        constexpr double reference_bandwidth_hz=2500.;
        const auto cn0=*option.snr_2500_db+10*std::log10(reference_bandwidth_hz);
        const auto received_power=30+10*std::log10(settings.transmit_watts)-settings.path_loss_db;
        settings.noise_dbm_hz=received_power-cn0;
    }
    settings.delay_ms=option.delay_ms;
    settings.doppler_hz=option.doppler_hz;
    settings.baseband_ppm=option.clock_ppm;
    settings.baseband_phase_rad_sqrt_s=option.phase_degrees*std::numbers::pi/180.;
    settings.selective_slow_depth=option.selective_slow;
    settings.selective_fast_depth=option.selective_fast;
    if(settings.delay_ms>0||settings.doppler_hz>0) settings.spread_evolution=SpreadEvolution::gaussian;

    // Preflight the declared and injected effects before the encoder can read
    // source bytes and before the transmitter or channel can generate PCM.
    validate(p,settings,ChannelPurpose::receiver_simulation);
    const auto assumptions=receiver_assumptions_for_effects(
        p,settings,{},ChannelPurpose::receiver_simulation);
    const auto zero_effects=[](const auto& effects) {
        return effects.baseband_ppm==0&&effects.baseband_phase_rad_sqrt_s==0&&
            effects.shift_ppm==0&&effects.shift_phase_rad_sqrt_s==0&&effects.shift_hz==0&&
            effects.delay_ms==0&&effects.doppler_hz==0&&
            effects.selective_slow_depth==0&&effects.selective_fast_depth==0;
    };
    const bool zero_timing_effects=zero_effects(settings)&&zero_effects(assumptions);
    // Controlled generation supplies no special operating timing authority.
    // Historical ideal-reference evidence remains research, not a receiver path.
    constexpr auto input_model=ReceiverInputModel::unknown;

    const Bytes plaintext{'F','S','K'};
    const auto intervals=estimate_transmission(p,encrypted,plaintext.size()).intervals;
    check(intervals==(encrypted?2U:1U),"Tiny FSK source and selected authenticator changed their fixed geometry");
    const auto source_intervals=intervals-(encrypted?1U:0U);
    auto key=encrypted?std::optional<Crypto>(fast_test::sequence_key()):std::nullopt;
    std::size_t source_position=0,source_reads=0;
    SourceReader source=[&](std::span<std::uint8_t> output) {
        ++source_reads;
        const auto count=std::min(output.size(),plaintext.size()-source_position);
        std::ranges::copy(std::span(plaintext).subspan(source_position,count),output.begin());
        source_position+=count;
        return count;
    };
    auto encoder=fast::testing::deterministic_encoder(p,key,std::move(source),option.seed,SourceEncoding::raw);
    check(source_reads==0,"StreamEncoder read the source before waveform/channel setup");
    WaveformSettings waveform{key,4148214};
    waveform.nonce.emplace();
    std::mt19937_64 nonce_random(option.seed^0x46534b4e4f4e4345ULL);
    for(auto& byte:*waveform.nonce)byte=static_cast<std::uint8_t>(nonce_random());
    StreamDecoder decoder(p,key,1U<<20,SourceEncoding::raw);
    StreamDecoder eof_decoder(p,key,1U<<20,SourceEncoding::raw);
    Transmitter transmitter(p,[&](std::span<std::uint8_t> bits) {
        if(bits.size()!=physical_interval_bits) throw Error("FSK requested variable interval geometry");
        return encoder.next_interval(bits);
    },{},waveform);
    constexpr std::array<std::uint64_t,4> pulse_slots{44,88,132,176};
    const auto marker_symbol=schedule.total_symbols(intervals)+fsk::active::pilot_word_size;
    const auto marker_tick=fsk::symbol_tick(p.sample_rate,marker_symbol);
    const auto pulse_ramp=p.sample_rate*fsk::ramp_seconds;
    std::array<double,pulse_slots.size()> pulse_omega{};
    if(overlap_terminal) {
        check(active,"FSK competing-tone control needs an addressed terminal");
        const auto terminal_group=(marker_symbol-fsk::active::pilot_word_size-
            fsk::active_settling_symbols-fsk::active_opening_symbols)/fsk::active_group_symbols;
        const auto terminal_word=fsk::active_terminal_word(
            detail::WaveformContext(p,waveform,*waveform.epoch).with_nonce(*waveform.nonce),terminal_group,schedule.tones());
        for(std::size_t i=0;i<pulse_slots.size();++i) {
            const auto rival=(terminal_word[pulse_slots[i]]+1)%schedule.tones();
            pulse_omega[i]=2.*std::numbers::pi*schedule.tone_frequency(rival)/p.sample_rate;
        }
    }
    std::uint64_t emitted=0,pulse_samples=0;
    SimulationChannel channel(p,settings,[&](std::span<std::complex<float>> output) {
        const auto count=transmitter.read_analytic(output);
        if(overlap_terminal)for(std::size_t i=0;i<pulse_slots.size();++i) {
            const auto slot=pulse_slots[i];
            const auto first=fsk::symbol_tick(p.sample_rate,marker_symbol+slot);
            const auto past=fsk::symbol_tick(p.sample_rate,marker_symbol+slot+1);
            for(auto tick=std::max(first,emitted);tick<std::min(past,emitted+count);++tick) {
                const auto ramp=std::min({1.,(tick-first)/pulse_ramp,(past-tick)/pulse_ramp});
                const auto pulse=std::polar(p.amplitude*ramp,pulse_omega[i]*(tick-marker_tick));
                output[tick-emitted]+=static_cast<std::complex<float>>(pulse);
                ++pulse_samples;
            }
        }
        emitted+=count;
        return count;
    },ChannelPurpose::receiver_simulation);
    check(source_reads==0,"Source was read during transmitter/channel setup before PCM streaming");

    Receiver receiver(p,ValidatedIntervalSink([&](std::span<const float> soft,bool request) {
        if(!active)eof_decoder.push_interval(soft);
        return decoder.push_interval(soft,request);
    }),{},{},{},assumptions,{},input_model,waveform);
    const auto* native=detail::ReceiverDiagnostics::fsk(receiver);
    check(native&&native->active_training()==active,"FSK codec timing diagnostic selected another receiver backend");
    check(receiver.input_model()==input_model&&native->quiet_progress().input_model==input_model&&
          !native->quiet_progress().timing_reference_model_assumed,
          "FSK codec receiver granted an unsupported input reference assumption");
    const auto timing_limit=active?0.L:
        static_cast<long double>(detail::fsk_waveform_reference(p,assumptions).timing_error_seconds)*p.sample_rate;
    std::optional<std::int64_t> first_origin,final_origin,minimum_origin,maximum_origin;
    const auto public_symbol=schedule.initial_settling_symbols()+(active?fsk::Schedule::preamble_symbols():0);
    const auto samples_per_symbol=static_cast<long double>(fsk::symbol_period_numerator)*p.sample_rate/
        fsk::symbol_period_denominator;
    const auto samples_per_group=schedule.group_symbols(0)*samples_per_symbol;
    // Active publications use the first public pilot as epoch zero. Its
    // rational start may lie between adjacent captured samples.
    const auto expected_origin=active?public_symbol*samples_per_symbol:
        static_cast<long double>(fsk::symbol_tick(p.sample_rate,public_symbol));
    long double maximum_absolute_origin_error=0.;
    std::uint64_t first_origin_observed_tick=0,maximum_origin_observed_tick=0;
    std::size_t maximum_origin_completed_groups=0;
    std::optional<std::uint64_t> first_origin_exit_observed_tick;
    std::optional<std::size_t> first_origin_exit_completed_groups;
    struct IntervalExclusion {
        std::uint64_t observed_tick;
        std::size_t qualified_publications,unqualified_publications;
    };
    std::optional<IntervalExclusion> first_observed_interval_exclusion;
    const auto observe_timing_intervals=[&](const auto& progress,std::uint64_t observed_tick) {
        // Each qualified publication uses absolute input ticks at its nominal
        // public reference. With zero timing effects, the expected input
        // reference includes the fixed startup segment. The native extrema cover EVERY inner update,
        // so a later interval cannot hide an earlier exclusion inside consume().
        // This oracle is read-only and never enters the receiver.
        if(active&&progress.timing_qualified_publications) {
            const auto reference=std::round(progress.timing_reference_nominal_tick/samples_per_group)*samples_per_group;
            check(std::round(reference)==progress.timing_reference_nominal_tick,
                "Active timing hull used an off-calendar nominal reference");
            check(progress.timing_reference_qualified&&std::isfinite(progress.timing_interval_lo)&&
                std::isfinite(progress.timing_interval_hi)&&progress.timing_interval_lo<=progress.timing_interval_hi,
                "Active FSK did not publish an ordered finite native timing hull");
            if(zero_timing_effects) {
                const auto true_tick=expected_origin+reference;
                check(progress.timing_interval_lo<=true_tick&&progress.timing_interval_hi>=true_tick,
                    "Active FSK timing hull excluded its independent zero-effect public pilot epoch");
            }
        }
        if(zero_timing_effects&&progress.timing_qualified_publications&&
           (progress.timing_relative_lower_max>expected_origin||
            progress.timing_relative_upper_min<expected_origin)&&
           !first_observed_interval_exclusion)
            first_observed_interval_exclusion=IntervalExclusion{observed_tick,
                progress.timing_qualified_publications,progress.timing_unqualified_publications};
    };
    struct OriginSample {std::uint64_t observed;std::size_t completed_groups;std::int64_t origin;};
    // The binary mode has 128 DATA groups per interval. Keep bounded
    // diagnostic space for both data intervals and subsequent quiet groups.
    std::array<OriginSample,384> origin_samples{};std::size_t origin_sample_count=0;
    const auto transmitted=transmission_samples(p,intervals);
    const auto transmitted_data=fsk::data_transmission_samples(p,intervals);
    const auto closing_end=active?fsk::symbol_tick(p.sample_rate,
        schedule.total_symbols(intervals)+fsk::active::pilot_word_size):transmitted_data;
    const auto quiet=end_silence_samples(p);
    // Derive the expected extent from the transmitted calendar and the
    // simulated clock ratio, converter flush and channel support.
    const auto clock_scale=1.L+channel.report().sample_clock_error_ppm*1.e-6L;
    const auto converter_padding=clock_scale==1.L?0:static_cast<std::uint64_t>(std::ceil(
        audio::Resampler(p.sample_rate,p.sample_rate,true).source_lookahead_seconds()*p.sample_rate));
    const auto observed_end=[&](std::uint64_t input_count) {
        return static_cast<std::uint64_t>(std::ceil((input_count+converter_padding)/clock_scale))+
            channel.report().propagation_tail_samples;
    };
    const auto waveform_end=observed_end(transmitted);
    // Active binary needs roughly 460 seconds of audio for two private DATA
    // intervals, startup and scored quiet. Charge any scheduled reserve
    // separately so the ordinary fixture's body and quiet bounds stay fixed.
    auto base=p;
    base.generous_preamble=false;
    const auto extra=waveform_end-observed_end(transmission_samples(base,intervals));
    const auto sample_budget=(active&&encrypted&&p.fsk_tones==2?std::uint64_t{470}:360)*p.sample_rate+extra;
    check(waveform_end+quiet<=sample_budget,
          "FSK fixture exceeds its declared audio sample budget");
    const auto marker_cutoff=observed_end(closing_end);
    const auto eof_cutoff=marker_cutoff+p.sample_rate;
    std::optional<Receiver> eof_receiver;
    std::optional<StreamDecoder> omitted_decoder;
    std::optional<Receiver> omitted_receiver;
    std::uint64_t omitted_quiet_samples=0;
    if(active) {
        check(quiet>=p.sample_rate/2&&closing_end>transmitted_data&&eof_cutoff<waveform_end,
            "Active FSK fixture lacks a closing pilot followed by a physical terminal");
        eof_receiver.emplace(p,ValidatedIntervalSink([&](std::span<const float> soft,bool request) {
            return eof_decoder.push_interval(soft,request);
        }),SymbolObserver{},SymbolObserver{},std::stop_token{},assumptions,std::nullopt,input_model,waveform);
    }
    if(option.omit_terminal_control) {
        check(active&&marker_cutoff<waveform_end,"FSK omitted-marker control needs a distinct legal terminal");
        omitted_decoder.emplace(p,key,1U<<20,SourceEncoding::raw);
        omitted_receiver.emplace(p,ValidatedIntervalSink([&](std::span<const float> soft,bool request) {
            return omitted_decoder->push_interval(soft,request);
        }),SymbolObserver{},SymbolObserver{},std::stop_token{},assumptions,std::nullopt,input_model,waveform);
    }

    std::array<float,2048> pcm{};
    const auto started=std::chrono::steady_clock::now();
    std::uint64_t samples=0,receiver_observed=0,busy_samples=0;
    const auto busy_start=waveform_end+3*p.sample_rate;
    const auto busy_past=busy_start+p.sample_rate/4;
    const auto busy_omega=2.*std::numbers::pi*schedule.tone_frequency(schedule.tones()-1)/p.sample_rate;
    while(const auto count=channel.read(pcm)) {
        if(std::chrono::steady_clock::now()-started>std::chrono::seconds(180))
            throw Error("FSK codec fixture exceeded its 180-second wall budget");
        check(count<=sample_budget-samples,"Simulation exceeded the declared audio sample budget");
        if(eof_receiver&&samples<eof_cutoff) {
            const auto prefix=std::span(pcm).first(std::min<std::uint64_t>(count,eof_cutoff-samples));
            check(eof_receiver->consume(prefix)==prefix.size()&&!eof_receiver->progress().physical_complete,
                "Truncated active FSK receiver completed before observing six quiet seconds");
        }
        if(omitted_receiver) {
            if(samples<marker_cutoff) {
                const auto prefix=std::span(pcm).first(std::min<std::uint64_t>(count,marker_cutoff-samples));
                check(omitted_receiver->consume(prefix)==prefix.size(),
                    "FSK omitted-marker control ended during verified DATA");
            }
            const auto received_quiet=channel.report().quiet_start_sample;
            if(received_quiet&&*received_quiet<samples+count) {
                const auto offset=*received_quiet>samples?*received_quiet-samples:0;
                const auto only_quiet=std::span(pcm).subspan(offset,count-offset);
                check(omitted_receiver->consume(only_quiet)==only_quiet.size(),
                    "FSK receiver treated ordinary quiet as a missing terminal marker");
                omitted_quiet_samples+=only_quiet.size();
            }
        }
        // Introduce unrelated legal-tone activity after propagation, in the
        // middle of the offered physical quiet, only on the receiver under test.
        if(busy_quiet)for(auto tick=std::max(busy_start,samples);tick<std::min(busy_past,samples+count);++tick) {
            pcm[tick-samples]+=static_cast<float>(p.amplitude*std::cos(busy_omega*(tick-busy_start)));
            ++busy_samples;
        }
        if(!receiver.progress().physical_complete) {
            const auto consumed=receiver.consume(std::span(pcm).first(count));
            check(consumed<=count,"Native FSK receiver consumed beyond the available PCM");
            receiver_observed+=consumed;
            const auto timing_progress=native->quiet_progress();
            observe_timing_intervals(timing_progress,receiver_observed);
            if(!active&&receiver.progress().acquired) {
                // Read-only state: configured zero clock/delay leaves the
                // transmitter's fixed startup epoch unchanged. No source bits
                // or timing oracle enter the receiver.
                const auto observed_origin=native->timing_origin_input_tick();
                const auto error=std::abs(static_cast<long double>(observed_origin)-expected_origin);
                if(!first_origin) {
                    first_origin=observed_origin;minimum_origin=maximum_origin=observed_origin;
                    first_origin_observed_tick=receiver_observed;
                }
                final_origin=observed_origin;
                minimum_origin=std::min(*minimum_origin,observed_origin);
                maximum_origin=std::max(*maximum_origin,observed_origin);
                const auto completed_groups=timing_progress.groups;
                if(!origin_sample_count||origin_samples[origin_sample_count-1].completed_groups!=completed_groups) {
                    check(origin_sample_count<origin_samples.size(),"FSK timing diagnostics exceeded fixed public storage");
                    origin_samples[origin_sample_count++]={receiver_observed,completed_groups,observed_origin};
                }
                if(error>maximum_absolute_origin_error||maximum_origin_observed_tick==0) {
                    maximum_absolute_origin_error=error;maximum_origin_observed_tick=receiver_observed;
                    maximum_origin_completed_groups=completed_groups;
                }
                if(error>timing_limit&&!first_origin_exit_observed_tick) {
                    first_origin_exit_observed_tick=receiver_observed;
                    first_origin_exit_completed_groups=completed_groups;
                }
            }
            check(consumed==count||receiver.progress().physical_complete,
                  "Native FSK receiver stopped before physical quiet");
        }
        samples+=count;
    }
    const auto completion=receiver.physical_completion_input_tick();
    receiver.finish();
    const auto timing_progress=native->quiet_progress();
    observe_timing_intervals(timing_progress,receiver_observed);
    const bool qualified_intervals_contain_truth=timing_progress.timing_qualified_publications>0&&
        std::isfinite(timing_progress.timing_relative_lower_max)&&
        std::isfinite(timing_progress.timing_relative_upper_min)&&
        timing_progress.timing_relative_lower_max<=expected_origin&&
        timing_progress.timing_relative_upper_min>=expected_origin;
    const auto stream_snapshot=decoder.snapshot();
    const auto& stream_report=channel.report();
    const auto quiet_start=stream_report.quiet_start_sample;
    const auto scored_tail_start=waveform_end;
    check(stream_report.source_samples==transmitted&&
          samples==waveform_end+quiet,"FSK codec fixture lost its independent waveform extent");
    check(quiet_start&&*quiet_start==waveform_end,
          "FSK codec fixture used inconsistent waveform and appended quiet boundaries");
    std::cout<<"fsk_trial_progress mode="<<fsk_modes()[option.mode].id
        <<" scenario_seed="<<option.seed<<" encrypted="<<encrypted
        <<" input_model=unknown model_assumed=0 model_scope=unknown"
        <<" model_is_float_pcm_distribution_proof=0"
        <<" acquired="<<receiver.progress().acquired
        <<" physical_complete="<<receiver.progress().physical_complete
        <<" terminal_credited_ticks="<<timing_progress.ledger_ticks
        <<" receiver_observed_samples="<<receiver_observed
        <<" simulation_samples="<<samples
        <<" completion_tick="<<(completion?std::to_string(*completion):"none")
        <<" active_training="<<active
        <<" scored_tail_start="<<scored_tail_start
        <<" quiet_start="<<(quiet_start?std::to_string(*quiet_start):"none")
        <<" decoder_intervals="<<stream_snapshot.intervals
        <<" ldpc_frames="<<stream_snapshot.ldpc_frames
        <<" ldpc_failed_frames="<<stream_snapshot.ldpc_failed_frames
        <<" corrected_bytes="<<stream_snapshot.corrected_bytes
        <<" erased_bytes="<<stream_snapshot.erased_bytes
        <<" failed_cycles="<<stream_snapshot.failed_cycles;
    std::cout<<" first_origin="<<(first_origin?std::to_string(*first_origin):"none")
        <<" final_origin="<<(final_origin?std::to_string(*final_origin):"none")
        <<" minimum_origin="<<(minimum_origin?std::to_string(*minimum_origin):"none")
        <<" maximum_origin="<<(maximum_origin?std::to_string(*maximum_origin):"none")
        <<" expected_origin_ticks="<<expected_origin
        <<" maximum_absolute_origin_error_ticks="<<maximum_absolute_origin_error
        <<" first_origin_observed_tick="<<first_origin_observed_tick
        <<" maximum_origin_observed_tick="<<maximum_origin_observed_tick
        <<" maximum_origin_completed_groups="<<maximum_origin_completed_groups
        <<" first_origin_budget_exit_tick="<<(first_origin_exit_observed_tick?std::to_string(*first_origin_exit_observed_tick):"none")
        <<" first_origin_budget_exit_groups="<<(first_origin_exit_completed_groups?std::to_string(*first_origin_exit_completed_groups):"none")
        <<" timing_limit_ticks="<<(active?"not_applicable":std::to_string(timing_limit))
        <<" zero_effect_timing_asserted="<<zero_timing_effects
        <<" origin_within_timing_budget="<<(active?"not_applicable":
            (first_origin&&maximum_absolute_origin_error<=timing_limit?"true":"false"));
    if(settings.noise_dbm_hz&&stream_report.cn0_db_hz) {
        std::cout<<" noise_reference_dbm_hz="<<*settings.noise_dbm_hz
            <<" cn0_db_hz="<<*stream_report.cn0_db_hz
            <<" esn0_db="<<(*stream_report.cn0_db_hz-10*std::log10(p.symbol_rate));
        if(option.snr_2500_db)
            std::cout<<" snr_reference_hz=2500 snr_2500_db="<<*option.snr_2500_db;
    } else std::cout<<" noise=off snr_2500_db=off";
    std::cout<<'\n';
    const auto previous_precision=std::cout.precision();
    std::cout<<std::setprecision(std::numeric_limits<long double>::max_digits10)
        <<"fsk_timing_intervals mode="<<fsk_modes()[option.mode].id<<" encrypted="<<encrypted
        <<" zero_effect_truth_checked="<<zero_timing_effects
        <<" qualified_publications="<<timing_progress.timing_qualified_publications
        <<" unqualified_publications="<<timing_progress.timing_unqualified_publications
        <<" all_qualified_intervals_contain_truth="
        <<(zero_timing_effects?(qualified_intervals_contain_truth?"true":"false"):"not_applicable");
    if(timing_progress.timing_qualified_publications)
        std::cout<<" relative_lower_max_ticks="<<timing_progress.timing_relative_lower_max
            <<" relative_upper_min_ticks="<<timing_progress.timing_relative_upper_min
            <<" width_min_ticks="<<timing_progress.timing_width_min
            <<" width_max_ticks="<<timing_progress.timing_width_max
            <<" lower_extremum_publication="<<timing_progress.timing_lower_extremum_publication
            <<" lower_extremum_reference_tick="<<timing_progress.timing_lower_extremum_reference_tick
            <<" lower_extremum_observed_tick="<<timing_progress.timing_lower_extremum_observed_tick
            <<" upper_extremum_publication="<<timing_progress.timing_upper_extremum_publication
            <<" upper_extremum_reference_tick="<<timing_progress.timing_upper_extremum_reference_tick
            <<" upper_extremum_observed_tick="<<timing_progress.timing_upper_extremum_observed_tick;
    else std::cout<<" relative_lower_max_ticks=none relative_upper_min_ticks=none"
        <<" width_min_ticks=none width_max_ticks=none"
        <<" lower_extremum_publication=none lower_extremum_reference_tick=none lower_extremum_observed_tick=none"
        <<" upper_extremum_publication=none upper_extremum_reference_tick=none upper_extremum_observed_tick=none";
    // A consume() call can publish several references. This is the first
    // observation of an exclusion, not necessarily the first inner publication.
    // The extrema above identify exact witness publications, not their order of failure.
    if(first_observed_interval_exclusion)
        std::cout<<" first_observed_exclusion_tick="<<first_observed_interval_exclusion->observed_tick
            <<" first_observed_exclusion_qualified_publications="<<first_observed_interval_exclusion->qualified_publications
            <<" first_observed_exclusion_unqualified_publications="<<first_observed_interval_exclusion->unqualified_publications;
    else std::cout<<" first_observed_exclusion_tick=none first_observed_exclusion_qualified_publications=none"
        <<" first_observed_exclusion_unqualified_publications=none";
    std::cout<<'\n'<<std::setprecision(previous_precision);
    check(transmitter.finished()&&transmitter.samples_generated()==transmitted&&
          encoder.intervals_emitted()==intervals&&encoder.source_bytes()==plaintext.size()&&source_position==plaintext.size(),
          "FSK source encoder changed its estimated fixed coding intervals");
    if(option.expect_no_acquisition) {
        decoder.finish(false);
        check(!receiver.progress().acquired&&!receiver.progress().physical_complete&&
              !completion&&!timing_progress.longest_ledger_ticks&&!decoder.result()&&
              !stream_snapshot.intervals,
              "Unacquired FSK unexpectedly exposed source or physical completion");
        std::cout<<"Active FSK acquisition failure withheld source and physical completion\n";
        return;
    }
    if(!active&&zero_timing_effects&&maximum_absolute_origin_error>timing_limit)
        for(const auto& sample:std::span(origin_samples).first(origin_sample_count))
            std::cout<<"fsk_origin_trace observed="<<sample.observed<<" completed_groups="<<sample.completed_groups
                <<" accepted_origin="<<sample.origin<<'\n';
    if(!active&&zero_timing_effects)check(first_origin&&maximum_absolute_origin_error<=timing_limit,
        "Noisy FSK native origin exceeded the independent zero-effect timing budget");
    if(zero_timing_effects) {
        check(qualified_intervals_contain_truth,
            "FSK qualified timing intervals did not all contain the independent zero-effect true reference");
        check(std::isfinite(timing_progress.timing_width_min)&&std::isfinite(timing_progress.timing_width_max)&&
              timing_progress.timing_width_min>=0&&timing_progress.timing_width_max>=timing_progress.timing_width_min,
              "FSK qualified timing interval widths were not finite and ordered");
    }
    if(active&&!busy_quiet)check(timing_progress.timing_reference_nominal_tick==
        std::round((schedule.total_symbols(intervals)-public_symbol)*samples_per_symbol),
        "Active codec did not retain its independently scheduled closing public word");
    // The named HF Worst holdout verifies the exact source even when an LDPC
    // parity check fails. All other cases keep the zero-nonconvergence bound.
    const std::uint64_t max_unconverged=option.allow_one_unconverged_ldpc_frame?1:0;
    check(stream_snapshot.intervals==intervals&&stream_snapshot.ldpc_frames==intervals&&
        stream_snapshot.ldpc_failed_frames<=max_unconverged&&!stream_snapshot.failed_cycles&&
        stream_snapshot.checksum_groups==source_intervals&&!stream_snapshot.authenticated_groups,
        "FSK receiver did not error-check its fixed DATA before whole-source verification");
    check(!decoder.result(),"Source became visible before physical completion authorization");
    if(eof_receiver) {
        const auto eof_snapshot=eof_decoder.snapshot();
        check(eof_snapshot.intervals==intervals&&eof_snapshot.ldpc_failed_frames<=max_unconverged&&!eof_snapshot.failed_cycles&&
            eof_snapshot.checksum_groups==source_intervals&&!eof_snapshot.authenticated_groups&&!eof_decoder.result(),
            "Active FSK EOF control did not retain all checksummed intervals without authenticating any source");
        eof_receiver->finish();
        check(eof_receiver->progress().acquired&&!eof_receiver->progress().physical_complete&&
            !eof_receiver->physical_completion_input_tick()&&eof_decoder.snapshot().intervals==eof_snapshot.intervals,
            "Active FSK transport EOF supplied a DATA interval or physical completion");
    }
    eof_decoder.finish(false);
    check(!eof_decoder.result()&&!eof_decoder.snapshot().physical_end,
          "Decoder EOF manufactured physical completion or published valid source bytes");
    if(eof_receiver)
        std::cout<<"active_fsk_eof_control observed_samples="<<eof_cutoff
            <<" verified_intervals="<<eof_decoder.snapshot().intervals<<" physical_complete=0 source_visible=0\n";
    if(omitted_receiver) {
        const auto without_marker=omitted_decoder->snapshot();
        omitted_receiver->finish();
        omitted_decoder->finish(false);
        check(omitted_quiet_samples>=p.sample_rate/2&&omitted_receiver->progress().acquired&&
              without_marker.intervals==intervals&&without_marker.checksum_groups==source_intervals&&
              without_marker.ldpc_failed_frames<=max_unconverged&&!without_marker.failed_cycles&&
              !omitted_receiver->progress().physical_complete&&
              !omitted_receiver->physical_completion_input_tick()&&!omitted_decoder->result(),
              "Verified FSK DATA completed before the missing-terminal timeout");
        std::cout<<"active_fsk_omitted_marker_control verified_intervals="<<without_marker.intervals
            <<" quiet_samples="<<omitted_quiet_samples<<" physical_complete=0 source_visible=0\n";
    }

    if(busy_quiet)
        check(busy_samples==p.sample_rate/4&&completion&&*completion<busy_start,
              "Verified terminal did not complete ahead of later legal tones");
    if(overlap_terminal) {
        check(pulse_samples>p.sample_rate/10&&receiver.progress().acquired&&
              !receiver.progress().physical_complete&&timing_progress.active_terminal_margin==0.&&
              !receiver.physical_completion_input_tick()&&!decoder.result(),
              "Competing legal tones during the moving FSK terminal gained physical completion");
        std::cout<<"active_fsk_overlap_marker_control verified_intervals="<<stream_snapshot.intervals
            <<" pulse_samples="<<pulse_samples<<" physical_complete=0 source_visible=0\n";
        return;
    }

    check(receiver.progress().acquired&&receiver.progress().physical_complete,
          "Native FSK detector did not complete after SimulationChannel quiet");
    const auto earliest_marker=observed_end(transmitted-fsk::symbol_samples_ceil(p.sample_rate));
    const auto latest_marker=waveform_end+p.sample_rate/2;
    check(completion&&completion==receiver.physical_completion_input_tick()&&
          *completion>=earliest_marker&&*completion<=latest_marker&&timing_progress.active_terminal_margin>4.&&
          *completion<=receiver_observed&&receiver_observed<=samples,
          "FSK completion must be supported by its verified native marker samples");
    decoder.finish(receiver.progress().physical_complete);
    const auto decoded=decoder.result();
    const auto snapshot=decoder.snapshot();
    check(snapshot.complete&&decoded&&std::ranges::equal(decoded->bytes(),plaintext),
          "Native FSK codec did not recover exact original plaintext");
    check(snapshot.encrypted==encrypted&&snapshot.authenticated==encrypted&&
          (encrypted?snapshot.authenticated_groups==source_intervals:snapshot.checksum_groups==source_intervals),
          "Native FSK source bootstrap did not verify its public checksum/keyed authentication");
    check(snapshot.intervals==intervals&&snapshot.ldpc_frames==intervals&&snapshot.ldpc_failed_frames<=max_unconverged,
          "FSK source and authenticator changed the fixed LDPC interval geometry");

    const auto& report=channel.report();
    std::cout<<"mode="<<fsk_modes()[option.mode].id<<" sample_rate="<<p.sample_rate
        <<" amplitude="<<p.amplitude<<" scenario_seed="<<option.seed
        <<" seed_pairing="<<(option.encryption==Options::Encryption::both?"public-keyed-paired":"single-key-mode")
        <<" encrypted="<<encrypted<<" intervals="<<snapshot.intervals
        <<" plaintext_bytes="<<decoded->bytes().size()<<" authenticated="<<snapshot.authenticated
        <<" physical_complete="<<receiver.progress().physical_complete
        <<" quiet_samples="<<(static_cast<std::int64_t>(*completion)-static_cast<std::int64_t>(scored_tail_start))
        <<" appended_quiet_samples="<<(quiet_start?samples-*quiet_start:0)<<" total_samples="<<samples
        <<" delay_ms="<<settings.delay_ms<<" doppler_hz="<<settings.doppler_hz
        <<" actual_clock_ppm="<<report.sample_clock_error_ppm;
    if(settings.noise_dbm_hz&&report.cn0_db_hz) {
        const auto esn0=*report.cn0_db_hz-10*std::log10(p.symbol_rate);
        std::cout<<" noise_reference_dbm_hz="<<*settings.noise_dbm_hz
            <<" received_power_dbm="<<report.received_power_dbm
            <<" cn0_db_hz="<<*report.cn0_db_hz<<" esn0_db="<<esn0;
        if(option.snr_2500_db)
            std::cout<<" snr_reference_hz=2500 snr_2500_db="<<*option.snr_2500_db;
    } else std::cout<<" noise=off";
    std::cout<<" wall_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<<'\n';
}
}

int main(int argc,char** argv) try {
    const auto selected=options(argc,argv);
    if(selected.encryption!=Options::Encryption::keyed_only)run(selected,false);
    if(selected.encryption!=Options::Encryption::public_only)run(selected,true);
    if(selected.overlap_terminal_control)run(selected,true,TerminalControl::competing_tone);
    if(selected.busy_quiet_control)run(selected,true,TerminalControl::busy_quiet);
    std::cout<<"Fast FSK source-codec physical roundtrip passed\n";
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';return 1;
}
