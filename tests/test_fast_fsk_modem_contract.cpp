#include "fast_test_key.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/fsk_noise_tail_wave.hpp"
#include "fast/fsk_receiver.hpp"
#include "fast/fsk_compatibility.hpp"
#include "fast/ssb_receiver.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <numbers>
#include <numeric>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace datapump;
using namespace datapump::fast;
namespace {
using Bits=std::array<std::uint8_t,physical_interval_bits>;
using Soft=std::array<float,physical_interval_bits>;
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
enum class Tail {zero,noise,ssb_white,ssb_band};
enum class AcousticPath {
    room,weak_echo,weak_echo_10ms,late_echo,late_echo_10ms,direct,extended,short_reference,ordinary_reference,
    short_echo_16ms,short_echo_16ms_band,short_echo_16ms_fade,
    short_terminal_44100,short_terminal_48000,short_cold_echo_16ms_negative_7ms,short_clock_holdover
};

// Filter only the Gaussian innovations. Both SSB cases add the same
// noise density at the carrier to the same unfiltered desired waveform.
class BandNoiseFilter {
public:
    BandNoiseFilter(std::uint32_t sample_rate,double lower_hz,double upper_hz)
        : BandNoiseFilter(sample_rate,0.,SnrReferenceBand{lower_hz,upper_hz}) {}
    BandNoiseFilter(std::uint32_t sample_rate,double carrier_hz,SnrReferenceBand band) {
        constexpr double pi=std::numbers::pi;
        constexpr int half=static_cast<int>(tap_count/2);
        const double lower=band.lower_hz/sample_rate,upper=band.upper_hz/sample_rate;
        double center_gain=0;
        for(int lag=-half;lag<=half;++lag) {
            const double ideal=lag==0?2*(upper-lower):
                (std::sin(2*pi*upper*lag)-std::sin(2*pi*lower*lag))/(pi*lag);
            auto& tap=taps_[static_cast<std::size_t>(lag+half)];
            tap=ideal*(.5+.5*std::cos(pi*lag/half));
            center_gain+=tap*std::cos(2*pi*carrier_hz*lag/sample_rate);
        }
        for(auto& tap:taps_)tap/=center_gain;
    }
    double rms_gain() const {return std::sqrt(std::inner_product(taps_.begin(),taps_.end(),taps_.begin(),0.));}
    float push(float innovation) {
        history_[cursor_]=history_[cursor_+tap_count]=innovation;
        if(++cursor_==tap_count)cursor_=0;
        return static_cast<float>(std::inner_product(taps_.begin(),taps_.end(),history_.begin()+cursor_,0.));
    }
private:
    static constexpr std::size_t tap_count=129;
    std::array<double,tap_count> taps_{};
    std::array<float,2*tap_count> history_{};
    std::size_t cursor_=0;
};

std::size_t case_index(std::string_view value) {
    for(std::size_t i=0;i<fsk_modes().size();++i)if(fsk_modes()[i].id==value)return i;
    std::size_t index=0;
    const auto parsed=std::from_chars(value.data(),value.data()+value.size(),index);
    if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||index>=fsk_modes().size())
        throw Error("FSK contract case must be a catalog ID or index 0..1");
    return index;
}
Channel case_channel(std::size_t index) {
    return index==0?Channel::ssb:Channel::acoustic_short;
}
Bits payload(std::size_t index) {
    Bits bits{};
    std::uint32_t state=0x7159a2d3U^static_cast<std::uint32_t>(index*0x9e3779b9U);
    for(auto& bit:bits) {
        state^=state<<13;state^=state>>17;state^=state<<5;
        bit=static_cast<std::uint8_t>(state&1U);
    }
    return bits;
}
struct Captured {
    Soft values{};
    std::size_t count=0,erasures=0,sign_errors=0;
    void accept(std::span<const float> soft,const Bits& expected,bool permit_errors=false) {
        check(soft.size()==physical_interval_bits,"FSK receiver changed its fixed physical interval size");
        check(count==0,"FSK receiver manufactured an extra physical interval");
        for(std::size_t i=0;i<soft.size();++i) {
            check(std::isfinite(soft[i]),"FSK data contains nonfinite soft evidence");
            if(soft[i]==0.F)++erasures;
            else if((soft[i]>0.F)!=bool(expected[i]))++sign_errors;
            values[i]=soft[i];
        }
        if(!permit_errors) {
            check(erasures==0,"Clean FSK data contains missing soft evidence");
            check(sign_errors==0,"FSK receiver changed a fixed-interval payload bit");
        }
        ++count;
    }
};
void quiet_diagnostics(std::string_view label,const fsk::QuietProgress& q) {
    std::cerr<<"fsk_quiet_receiver="<<label<<" received="<<q.received_tick<<" next_required="<<q.next_required_tick
        <<" groups="<<q.groups<<" sync_present="<<q.sync_present<<" data_present="<<q.data_present
        <<" stale_timing="<<q.stale_timing<<" last_group_first="<<q.last_group_first<<" last_group_past="<<q.last_group_past
        <<" last_sync="<<q.last_verified_sync_tick<<" quiet_eligible="<<q.quiet_eligible_tick
        <<" off_count="<<q.prior_off_count<<" off_departures="<<q.off_departures
        <<" off_raw_departures="<<q.off_raw_departures<<" off_color_departures="<<q.off_color_departures
        <<" last_departure_group="<<q.last_departure_group<<" last_departure_raw_ratio="<<q.last_departure_raw_ratio
        <<" last_departure_color_ratio="<<q.last_departure_color_ratio
        <<" off_raw_ratio="<<q.off_raw_ratio<<" off_color_ratio="<<q.off_color_ratio
        <<" episodes_started="<<q.episodes_started<<" current_episode_groups="<<q.episode_groups
        <<" reference_not_ready="<<q.reference_not_ready<<" invalid_reference="<<q.invalid_reference
        <<" discontinuities="<<q.discontinuities<<" raw_vetoes="<<q.raw_vetoes<<" body_vetoes="<<q.body_vetoes
        <<" ratio_vetoes="<<q.ratio_vetoes<<" accepted_episodes="<<q.accepted_episodes<<" exact_zero_units="<<q.exact_zero_units
        <<" sync_wanted_background="<<q.sync_wanted_background<<" sync_wanted_winner="<<q.sync_wanted_winner
        <<" raw_ratio="<<q.raw_ratio<<" body_ratio="<<q.body_ratio<<" wanted="<<q.wanted<<" matched_reference="<<q.matched_reference
        <<" ratio="<<q.ratio<<" cutoff="<<q.cutoff<<" last_episode_ticks="<<q.last_episode_ticks
        <<" reference_lower_ratio="<<q.reference_lower_ratio<<" reference_upper_ratio="<<q.reference_upper_ratio
        <<" reference_per_tail_budget="<<q.reference_per_tail_budget<<" reference_checks_per_hour="<<q.reference_checks_per_hour
        <<" ideal_reference_model_assumed="<<q.timing_reference_model_assumed
        <<" ledger_ticks="<<q.ledger_ticks<<" longest_ledger_ticks="<<q.longest_ledger_ticks<<'\n';
}
void quiet_diagnostics(std::string_view label,const Receiver& receiver) {
    if(const auto* native=detail::ReceiverDiagnostics::fsk(receiver))quiet_diagnostics(label,native->quiet_progress());
}

void run_acoustic_capture(std::size_t index,AcousticPath path,unsigned rate,int clock_ppm,bool add_noise,
                         std::optional<double> expected_snr,bool long_payload,bool broadband_tail,
                         bool common_gain_step) {
    const bool clock_holdover=path==AcousticPath::short_clock_holdover;
    const bool short_reference=path==AcousticPath::short_reference||clock_holdover;
    const bool short_echo=path==AcousticPath::short_echo_16ms||path==AcousticPath::short_echo_16ms_band||
                          path==AcousticPath::short_echo_16ms_fade||path==AcousticPath::short_terminal_44100||
                          path==AcousticPath::short_terminal_48000||
                          path==AcousticPath::short_cold_echo_16ms_negative_7ms;
    const bool short_cold_echo=path==AcousticPath::short_cold_echo_16ms_negative_7ms;
    const bool short_echo_band=path==AcousticPath::short_echo_16ms_band;
    const bool short_echo_fade=path==AcousticPath::short_echo_16ms_fade;
    const bool ordinary_reference=path==AcousticPath::ordinary_reference;
    const bool weak_echo=path==AcousticPath::weak_echo||path==AcousticPath::weak_echo_10ms||
                         path==AcousticPath::late_echo_10ms;
    const bool late_echo=path==AcousticPath::late_echo||path==AcousticPath::late_echo_10ms;
    const bool longer_echo=path==AcousticPath::weak_echo_10ms||path==AcousticPath::late_echo_10ms;
    const bool quiet_room_echo=longer_echo&&!expected_snr;
    const bool modeled_echo=path==AcousticPath::room||weak_echo||late_echo;
    const bool extended=path==AcousticPath::extended;
    auto profile=fast::profile((short_reference||short_echo)?Channel::acoustic_short:Channel::acoustic);
    apply_fsk_mode(profile,fsk_modes()[index].id);
    ChannelAssumptions declared;
    declared.baseband_ppm=clock_holdover?(index==0?400:500):100;
    declared.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180;
    const auto wire=detail::fsk_waveform_reference(profile,declared);
    const auto capture=detail::fsk_compatibility(profile,declared,detail::FskReceiveGeometry{rate,true});
    for(const auto* geometry:{&wire,&capture}) {
        check(geometry->admitted&&geometry->delay_ms==0.,
            "Speakers/mic FSK direct-path configuration added a delay estimate");
        detail::validate_fsk_operational_work(profile,*geometry);
        if(clock_holdover) {
            const auto quiet=detail::fsk_clock_holdover_quiet(profile,declared,*geometry);
            check(geometry->clock_tracked_data&&quiet&&quiet->timing_error_seconds>geometry->timing_error_seconds,
                "High-clock FSK did not qualify separate DATA and quiet apertures");
        }
    }
    constexpr double recovery_delay_ms=5.;
    if(modeled_echo) {
        const auto recovery=detail::fsk_acoustic_echo_recovery(profile,declared,capture);
        check(recovery&&recovery->delay_ms>=recovery_delay_ms&&recovery->delay_ms<recovery_delay_ms+.001&&
              recovery->bins_per_tone==capture.bins_per_tone,
              "Speakers/mic FSK omitted its qualified echo recovery geometry");
    }
    SimulationSettings effects;
    effects.noise_dbm_hz.reset();
    SimulationChannel off(profile,effects,[](std::span<std::complex<float>>){return std::size_t{0};},
        ChannelPurpose::live_playback);
    check(off.report().propagation_tail_samples==0&&off.report().spread_delay_ms==0&&
          off.report().spread_doppler_hz==0,"Receiver echo recovery enabled simulated propagation");
    const auto echo_ms=short_echo?16.:longer_echo?10.:modeled_echo?recovery_delay_ms:extended?(index==0?10.:22.):0.;
    const double echo_gain=short_cold_echo?.45:short_echo?.10:weak_echo?.05:.45;
    const auto echo_ticks=echo_ms*.001*profile.sample_rate;
    const auto negative_echo_ticks=short_cold_echo?7.e-3*profile.sample_rate:0.;
    const double negative_echo_gain=short_cold_echo?-.13:0.;
    const fsk::Schedule schedule(profile);
    const auto echo_onset=short_cold_echo?fsk::symbol_tick(profile.sample_rate,fsk::settling_symbols):
        short_echo?fsk::symbol_tick(profile.sample_rate,
        fsk::settling_symbols+schedule.preamble_symbols()+schedule.group_start(9)+
        fsk::group_off_symbols+fsk::sync_on_symbols):late_echo?fsk::symbol_tick(profile.sample_rate,
        fsk::settling_symbols+schedule.preamble_symbols()+schedule.group_start(1)+
        fsk::group_off_symbols+fsk::sync_on_symbols):0;
    constexpr double gain=.9;
    constexpr std::uint64_t head=19213;
    const auto wire_per_input=(1.+clock_ppm*1.e-6)*profile.sample_rate/rate;
    Bytes source{'F','S','K'};
    if(long_payload) {
        source.resize(384);
        std::mt19937 source_bytes(0xae13db7U);
        for(auto& byte:source)byte=static_cast<std::uint8_t>(source_bytes());
    }
    const auto key=std::optional<Crypto>(fast_test::sequence_key());
    const auto estimate=estimate_transmission(profile,true,source.size());
    const auto data_samples=fsk::data_transmission_samples(profile,estimate.intervals);
    const bool terminal_noise=fsk::uses_terminal_noise(profile);
    if(long_payload)
        check(estimate.intervals>1&&transmission_samples(profile,estimate.intervals)>180ULL*profile.sample_rate,
            "Long acoustic FSK must exercise at least three minutes of physical transmission");
    else
        check(estimate.intervals==1,"Acoustic FSK fixture no longer fits its fixed bootstrap interval");
    if(common_gain_step)
        check(short_echo_fade&&long_payload&&terminal_noise&&estimate.intervals==13,
            "The common-gain regression requires the 13-interval long terminal-fade fixture");
    auto encoder=fast::testing::deterministic_encoder(profile,key,byte_source(source),41,SourceEncoding::raw);
    std::vector<Bits> expected;
    expected.reserve(estimate.intervals);
    Transmitter transmitter(profile,[&](std::span<std::uint8_t> bits) {
        if(!encoder.next_interval(bits))return false;
        std::ranges::copy(bits,expected.emplace_back().begin());
        return true;
    });
    std::array<float,4093> block{};
    std::vector<float> pcm;
    pcm.reserve(transmission_samples(profile,estimate.intervals));
    while(const auto count=transmitter.read(block))pcm.insert(pcm.end(),block.begin(),block.begin()+count);
    check(expected.size()==estimate.intervals,"Acoustic FSK emitted an unexpected physical interval count");
    const auto sample=[&](double tick) -> double {
        // Suppress the terminal band entirely while retaining the same
        // stationary noise. The high-clock path must score absence either way.
        if(tick<0||tick>=pcm.size()||(clock_holdover&&tick>=data_samples))return 0.;
        const auto first=static_cast<std::size_t>(tick);
        const auto next=first+1<pcm.size()?pcm[first+1]:0.F;
        return std::lerp(double(pcm[first]),double(next),tick-first);
    };
    const auto direct_end=head+static_cast<std::uint64_t>(std::ceil(pcm.size()/wire_per_input));
    const auto data_end=head+static_cast<std::uint64_t>(std::ceil(data_samples/wire_per_input));
    const auto echo_data_end=data_end+static_cast<std::uint64_t>(std::ceil(echo_ticks/wire_per_input));
    const auto waveform_end=head+static_cast<std::uint64_t>(std::ceil((pcm.size()+echo_ticks)/wire_per_input));
    const auto quiet_reference_end=terminal_noise?echo_data_end:waveform_end;
    const auto total=waveform_end+static_cast<std::uint64_t>(std::ceil(end_silence_samples(profile)/wire_per_input));
    StreamDecoder decoder(profile,key,1U<<20,SourceEncoding::raw);
    std::size_t received_intervals=0,payload_erasures=0,payload_sign_errors=0;
    Receiver receiver(profile,ValidatedIntervalSink([&](std::span<const float> evidence,bool feedback) {
        if(received_intervals<expected.size()) {
            Captured received;
            received.accept(evidence,expected[received_intervals],true);
            payload_erasures+=received.erasures;
            payload_sign_errors+=received.sign_errors;
        }
        ++received_intervals;
        return decoder.push_interval(evidence,feedback);
    }),{},{},{},declared,NativeReceiverInput{{audio::CaptureTransportKind::fixed_nominal_audio,rate,rate}});
    const auto* native=detail::ReceiverDiagnostics::fsk(receiver);
    check(native!=nullptr,"Acoustic FSK fixture did not select the native receiver");
    // The 10 ms regression needs a small, positive reference scale. An
    // exact-zero tail alone misses erroneous per-tone likelihood scaling.
    double sigma=quiet_room_echo?.0002:.004;
    if(!expected_snr) {
        if(short_reference)expected_snr=0.;
        else if(ordinary_reference)expected_snr=3.;
        else if(path==AcousticPath::room)expected_snr=18.;
    }
    if(expected_snr) {
        validate_fast_expected_snr(profile,*expected_snr);
        const auto bandwidth=expected_snr_reference_band(profile.channel).bandwidth_hz();
        sigma=gain*profile.amplitude*std::sqrt(rate/(4.*bandwidth*std::pow(10.,*expected_snr/10)));
    }
    std::mt19937 random(122075);
    std::optional<BandNoiseFilter> short_echo_noise;
    if(short_echo_band) {
        short_echo_noise.emplace(rate,600.,7000.);
        sigma=.004/short_echo_noise->rms_gain();
    }
    std::normal_distribution<float> noise(0.F,static_cast<float>(sigma));
    std::optional<BandNoiseFilter> postamble;
    std::mt19937 postamble_random(153940);
    float postamble_sigma=1.F;
    if(broadband_tail) {
        postamble.emplace(rate,profile.carrier_hz,expected_snr_reference_band(profile.channel));
        // Match the nominal direct tone RMS within the acoustic passband.
        // On terminal-noise profiles, start the independent tail at the end
        // of DATA so it covers the non-symbol suffix and the delayed DATA
        // echo. Other profiles retain the original direct-waveform endpoint.
        postamble_sigma=static_cast<float>(gain*profile.amplitude/(std::numbers::sqrt2*postamble->rms_gain()));
    }
    std::normal_distribution<float> postamble_noise(0.F,postamble_sigma);
    const auto postamble_start=terminal_noise?data_end:direct_end;
    const auto terminal_template=short_echo_fade?fsk::terminal_noise_template(profile.sample_rate):
        std::vector<std::complex<float>>{};
    const double terminal_overlay_length=short_echo_fade?
        static_cast<double>(fsk::terminal_noise_symbol_count)*fsk::symbol_period*profile.sample_rate:0.;
    const auto started=std::chrono::steady_clock::now();
    const auto deadline=started+std::chrono::seconds(90);
    std::uint64_t supplied=0;
    while(supplied<total&&!receiver.progress().physical_complete) {
        check(std::chrono::steady_clock::now()<deadline,"Acoustic FSK fixture exceeded its local wall budget");
        const auto count=std::min<std::uint64_t>(total-supplied,block.size());
        for(std::uint64_t i=0;i<count;++i) {
            const auto tick=(static_cast<double>(supplied+i)-head)*wire_per_input;
            const auto transmitted_gain=[&](double tx_tick) {
                if(!short_echo_fade||common_gain_step)return 1.;
                const double fade_start=static_cast<double>(data_samples)-terminal_overlay_length;
                const double fade_end=static_cast<double>(data_samples);
                if(tx_tick<fade_start)return 1.;
                if(tx_tick<fade_end)
                    return std::lerp(.1,.0446683592,(tx_tick-fade_start)/(fade_end-fade_start));
                return 1.;
            };
            const auto late=echo_ms>0&&(short_cold_echo?tick-echo_ticks>=echo_onset:tick>=echo_onset)?
                echo_gain*transmitted_gain(tick-echo_ticks)*sample(tick-echo_ticks):0.;
            const auto negative_late=short_cold_echo&&tick-negative_echo_ticks>=echo_onset?
                negative_echo_gain*transmitted_gain(tick-negative_echo_ticks)*sample(tick-negative_echo_ticks):0.;
            const auto early=path==AcousticPath::room?.12*sample(tick-echo_ticks/3):0.;
            const auto innovation=short_echo_noise?short_echo_noise->push(noise(random)):noise(random);
            block[i]=static_cast<float>(gain*(transmitted_gain(tick)*sample(tick)+early+late+negative_late))+
                (add_noise?innovation:0.F);
            if(short_echo_fade) {
                const auto overlay_tick=tick-(static_cast<double>(data_samples)-terminal_overlay_length);
                if(overlay_tick>=0&&overlay_tick<terminal_overlay_length) {
                    const auto wrapped=std::fmod(overlay_tick,static_cast<double>(terminal_template.size()));
                    const auto first=static_cast<std::size_t>(wrapped);
                    const auto next=std::min(first+1,terminal_template.size()-1);
                    const auto overlay=std::lerp(double(terminal_template[first].real()),
                        double(terminal_template[next].real()),wrapped-first);
                    block[i]+=static_cast<float>(profile.amplitude*overlay);
                }
            }
            if(postamble&&supplied+i>=postamble_start)
                block[i]+=postamble->push(postamble_noise(postamble_random));
            if(common_gain_step&&tick>=static_cast<double>(data_samples)-terminal_overlay_length&&
               tick<static_cast<double>(data_samples))
                block[i]*=.001F;
        }
        const auto count_consumed=receiver.consume(std::span(block).first(count));
        check(count_consumed==count||receiver.progress().physical_complete,"Acoustic FSK capture stopped before physical quiet");
        supplied+=count_consumed;
    }
    receiver.finish();
    check(!decoder.result(),"Acoustic FSK exposed bytes before the physical quiet gate");
    const auto completed=receiver.physical_completion_input_tick();
    decoder.finish(completed.has_value());
    const auto result=decoder.snapshot();
    const auto file=decoder.result();
    const auto progress=native->quiet_progress();
    const auto wall=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
    std::cout<<"acoustic_fsk="<<profile.fsk_tones<<" native_rate="<<rate<<" clock_ppm="<<clock_ppm
        <<" source_bytes="<<source.size()<<" tx_intervals="<<expected.size()<<" rx_intervals="<<received_intervals
        <<" echo_ms="<<echo_ms<<" echo_gain="<<(echo_ms>0?echo_gain:0.)
        <<" negative_echo_ms="<<(short_cold_echo?7.:0.)<<" negative_echo_gain="<<negative_echo_gain
        <<" echo_onset_s="<<double(echo_onset)/profile.sample_rate
        <<" noise_sigma="<<(add_noise?sigma:0.)
        <<" common_gain_step="<<common_gain_step
        <<" broadband_tail="<<broadband_tail
        <<" timing_conflicts="<<progress.timing_conflicts<<" stale_groups="<<progress.stale_timing
        <<" echo_recovery_ms="<<progress.acoustic_echo_recovery_ms<<" echo_recovery_attempts="<<progress.acoustic_echo_recovery_attempts
        <<" payload_erasures="<<payload_erasures<<" payload_sign_errors="<<payload_sign_errors
        <<" receive_wall_s="<<wall<<" input_span_s="<<double(supplied)/rate
        <<" post_echo_quiet_s="<<(completed&&*completed>=quiet_reference_end?double(*completed-quiet_reference_end)/rate:0.)
        <<" physical="<<completed.has_value()<<" authenticated="<<result.authenticated<<'\n';
    check(!completed||(*completed>=quiet_reference_end+std::uint64_t{6}*rate&&*completed<=supplied),
        "Acoustic FSK did not complete on six seconds of observed post-echo quiet");
    if(extended&&!result.complete) {
        check(!file,"Undecoded acoustic FSK exposed bytes from an out-of-envelope echo");
        return;
    }
    check(completed.has_value(),"Acoustic FSK did not confirm physical completion");
    check(received_intervals==expected.size(),"Acoustic FSK changed the number of received data intervals");
    check(result.complete&&result.authenticated&&file&&std::ranges::equal(file->bytes(),source),
        "Acoustic FSK failed to recover the exact authenticated source");
    if(clock_holdover)
        check(progress.terminal_noise_groups==0&&progress.timing_conflicts==0&&progress.stale_timing==0&&
              payload_erasures==0&&payload_sign_errors==0,
            "High-clock FSK lost timing or DATA without terminal noise");
    if((path==AcousticPath::short_terminal_44100||path==AcousticPath::short_terminal_48000)&&terminal_noise)
        check(completed&&*completed<direct_end,
            "Acoustic FSK did not confirm valid-symbol absence while terminal noise remained active");
    if((weak_echo||late_echo)&&(!add_noise||quiet_room_echo))
        check(progress.acoustic_echo_recovery_ms>=echo_ms&&progress.acoustic_echo_recovery_ms<echo_ms+.001,
            "The quiet-room echo fixture did not exercise the alternate receive geometry");
    if(short_echo)
        check(progress.acoustic_echo_recovery_ms>=echo_ms&&progress.acoustic_echo_recovery_ms<echo_ms+.001,
            "The short-profile 16 ms echo fixture did not exercise the matching receive geometry");
    if(short_reference||ordinary_reference||path==AcousticPath::direct)
        check(progress.acoustic_echo_recovery_ms==0.,
            "Acoustic FSK changed the receive geometry on a direct-path control");
}

void run(std::size_t index,Tail tail,double snr_db) {
    const bool matched_ssb=tail==Tail::ssb_white||tail==Tail::ssb_band;
    auto p=profile(matched_ssb?Channel::ssb:case_channel(index));
    apply_fsk_mode(p,fsk_modes()[index].id);
    const ChannelAssumptions clean;
    // No source is requested and no PCM is generated before shared admission.
    // Root must separately clear the theoretical certificate before executing
    // this operating fixture. Success here cannot expand its admitted envelope.
    validate_receiver_assumptions(p,clean);
    const double sigma=matched_ssb?
        p.amplitude*std::sqrt(p.sample_rate/(4*2400.*std::pow(10.,snr_db/10))):.0005;
    if(tail!=Tail::zero)
        detail::validate_fsk_supported_cn0(10*std::log10(p.amplitude*p.amplitude*p.sample_rate/(4*sigma*sigma)));
    const auto emitted=transmission_samples(p,1),quiet=end_silence_samples(p);
    const auto data_samples=fsk::data_transmission_samples(p,1);
    check(emitted>0&&quiet>=std::uint64_t{6}*p.sample_rate,
        "FSK fixed framing omitted the required physical quiet");
    // The transmitter supplies a fixed quiet budget with extra whole groups
    // for interrupted observations above the six-second scoring minimum.
    // The longest one-interval input remains bounded by this explicit limit.
    check(emitted+quiet<=std::uint64_t{360}*p.sample_rate,
        "FSK one-interval appraisal exceeds its predeclared 360-second input budget");
    auto expected=payload(index);
    const Bytes source{'F','S','K'};
    std::optional<StreamEncoder> encoder;
    std::optional<StreamDecoder> decoder;
    if(matched_ssb) {
        const auto key=std::optional<Crypto>(fast_test::sequence_key());
        check(estimate_transmission(p,true,source.size()).intervals==1,
            "Matched SSB source no longer fits its fixed bootstrap interval");
        encoder.emplace(fast::testing::deterministic_encoder(p,key,byte_source(source),41,SourceEncoding::raw));
        decoder.emplace(p,key,1U<<20,SourceEncoding::raw);
    }
    std::size_t source_calls=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> output) {
        check(output.size()==physical_interval_bits,"FSK transmitter changed its fixed interval request");
        const auto call=source_calls++;
        if(encoder) {
            const auto available=encoder->next_interval(output);
            if(available)std::ranges::copy(output,expected.begin());
            return available;
        }
        if(call)return false;
        std::ranges::copy(expected,output.begin());return true;
    });
    check(source_calls==0,"FSK transmitter pulled source during construction");
    Captured plain_result,typed_result;
    // Synthetic input and recordings use the same synchronous receiver.
    constexpr auto reference_model=ReceiverInputModel::unknown;
    Receiver plain(p,IntervalSink([&](std::span<const float> soft){plain_result.accept(soft,expected,matched_ssb);}),{},{},{},reference_model);
    Receiver typed(p,ValidatedIntervalSink([&](std::span<const float> soft,bool) -> std::optional<ValidatedCapacityCycle> {
        typed_result.accept(soft,expected,matched_ssb);
        if(decoder)decoder->push_interval(soft);
        return {};
    }),{},{},{},clean,{},reference_model);
    check(plain.backend_name()=="noncoherent-fsk"&&typed.backend_name()==plain.backend_name(),
        "Canonical Fast receiver APIs selected different FSK operating paths");
    // An independent acquired prefix checks that transport EOF cannot
    // authorize physical completion. It reaches the bounded acquisition word
    // after the forty-second AGC settling segment, then includes one public
    // group so acquisition can finish without generating a full interval.
    auto eof=std::make_unique<Receiver>(p,IntervalSink([](std::span<const float>) {
        throw std::runtime_error("FSK prefix unexpectedly delivered a complete physical interval");
    }),SymbolObserver{},SymbolObserver{},std::optional<NativeReceiverInput>{},reference_model);
    const fsk::Schedule eof_schedule(p);
    const auto eof_limit=fsk::symbol_tick(p.sample_rate,fsk::settling_symbols+
        eof_schedule.preamble_symbols()+eof_schedule.group_symbols(0)+2);
    std::uint64_t eof_samples=0;
    bool eof_checked=false;
    std::array<float,4093> block{};
    constexpr std::array<std::size_t,7> chunks{4093,127,997,2048,31,811,1};
    std::size_t next_chunk=0;
    std::mt19937_64 random(0x46534b524f554e44ULL+index);
    // The explicit later noise gate has stationary AWGN throughout ON, OFF and
    // trailing observations. It does not change signal power only at EOF.
    std::normal_distribution<float> gaussian(0.F,static_cast<float>(sigma));
    std::optional<BandNoiseFilter> radio_noise;
    if(tail==Tail::ssb_band)radio_noise.emplace(p.sample_rate,p.carrier_hz,expected_snr_reference_band(p.channel));
    const auto add_noise=[&](std::span<float> samples) {
        if(tail==Tail::zero)return;
        for(auto& value:samples) {
            const auto innovation=gaussian(random);
            value+=radio_noise?radio_noise->push(innovation):innovation;
        }
    };
    // Start between coarse FFT hops. Prime the filter before recording and
    // advance the white reference's identical innovation sequence as well.
    std::array<float,137> leading{};
    if(matched_ssb) {
        std::array<float,256> prime{};
        add_noise(prime);add_noise(leading);
    }
    for(auto* receiver:{&plain,&typed,eof.get()})
        check(receiver->consume(leading)==leading.size(),"FSK receiver rejected leading idle samples");
    const auto data_end=leading.size()+data_samples;
    const auto waveform_end=leading.size()+emitted;
    const auto quiet_minimum_tick=(fsk::uses_terminal_noise(p)?data_end:waveform_end)+
        std::uint64_t{6}*p.sample_rate;
    std::uint64_t plain_observed=leading.size(),typed_observed=leading.size();
    const auto feed=[&](Receiver& receiver,std::span<const float> samples,std::uint64_t& observed,
                        std::string_view label) {
        if(receiver.progress().physical_complete)return;
        const auto consumed=receiver.consume(samples);
        observed+=consumed;
        check(consumed<=samples.size()&&(consumed==samples.size()||receiver.progress().physical_complete),
            "FSK receiver stalled without completing observed quiet");
        if(receiver.progress().physical_complete) {
            const auto tick=receiver.physical_completion_input_tick();
            if(!tick||*tick<quiet_minimum_tick||*tick>observed) {
                quiet_diagnostics(label,receiver);
                throw Error("FSK receiver completed before six seconds of observed post-DATA absence");
            }
        }
    };
    const auto start=std::chrono::steady_clock::now();
    const auto deadline=[&] {
        if(std::chrono::steady_clock::now()-start>std::chrono::seconds(180))
            throw Error("FSK contract exceeded its bounded 180-second local wall budget");
    };
    std::uint64_t delivered=0;
    while(const auto count=tx.read(std::span(block).first(chunks[next_chunk++%chunks.size()]))) {
        deadline();
        auto samples=std::span(block).first(count);add_noise(samples);
        feed(plain,samples,plain_observed,"plain-transmitted");
        feed(typed,samples,typed_observed,"typed-transmitted");
        if(eof) {
            const auto part=static_cast<std::size_t>(std::min<std::uint64_t>(eof_limit-eof_samples,count));
            check(eof->consume(samples.first(part))==part,"FSK prefix receiver stopped before its input EOF");
            eof_samples+=part;
            if(eof_samples==eof_limit) {
                check(eof->progress().acquired,"FSK clean prefix did not acquire its public preamble and independent sync");
                eof->finish();
                check(!eof->progress().physical_complete&&!eof->physical_completion_input_tick(),
                    "FSK input EOF fabricated physical quiet completion");
                eof_checked=true;eof.reset();
            }
        }
        delivered+=count;
        check(delivered<=emitted,"FSK transmitter exceeded its fixed public sample estimate");
    }
    check(source_calls==2&&tx.finished()&&tx.samples_generated()==emitted&&delivered==emitted,
        "FSK transmitter source or exact sample count changed");
    check(eof_checked,"The truncated FSK prefix did not exercise receiver EOF");

    std::uint64_t quiet_delivered=0;
    std::array<fsk::QuietProgress,5> tail_snapshots{};std::size_t snapshot_count=0;
    const auto capture_quiet=[&] {
        const auto* native=detail::ReceiverDiagnostics::fsk(plain);if(!native)return;
        const auto snapshot=native->quiet_progress();
        if(!snapshot_count||snapshot.groups!=tail_snapshots[snapshot_count-1].groups) {
            if(snapshot_count<tail_snapshots.size())tail_snapshots[snapshot_count++]=snapshot;
            else tail_snapshots.back()=snapshot;
        }
    };
    capture_quiet();
    while(quiet_delivered<quiet&&(!plain.progress().physical_complete||!typed.progress().physical_complete)) {
        deadline();
        const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(quiet-quiet_delivered,block.size()));
        auto samples=std::span(block).first(count);std::ranges::fill(samples,0.F);add_noise(samples);
        feed(plain,samples,plain_observed,"plain-appended");
        feed(typed,samples,typed_observed,"typed-appended");
        quiet_delivered+=count;
        capture_quiet();
    }
    plain.finish();typed.finish();
    if(decoder) {
        const auto* native=detail::ReceiverDiagnostics::fsk(plain);
        check(native!=nullptr,"Missing native SSB receiver diagnostics");
        const auto receipt=native->quiet_progress();
        const auto true_epoch=leading.size()+fsk::symbol_tick(p.sample_rate,fsk::settling_symbols);
        check(!decoder->result(),"Matched SSB source became available before the physical quiet gate");
        decoder->finish(typed.progress().physical_complete);
        const auto decode=decoder->snapshot();
        const auto received=decoder->result();
        std::cout<<"ssb_band_noise="<<(tail==Tail::ssb_band)<<" expected_snr_2400_db="<<snr_db
            <<" epoch_tick="<<true_epoch<<" lower_relative_to_true="<<receipt.timing_relative_lower_max-true_epoch
            <<" upper_relative_to_true="<<receipt.timing_relative_upper_min-true_epoch<<" timing_conflicts="<<receipt.timing_conflicts
            <<" stale_groups="<<receipt.stale_timing<<" payload_erasures="<<plain_result.erasures
            <<" payload_sign_errors="<<plain_result.sign_errors<<" physical_complete="<<plain.progress().physical_complete
            <<" authenticated="<<decode.authenticated<<" decoded_bytes="<<decode.source_bytes<<'\n';
        check(receipt.timing_qualified_publications&&receipt.timing_relative_lower_max<=true_epoch&&
              receipt.timing_relative_upper_min>=true_epoch&&receipt.timing_conflicts==0,
              "FSK SSB timing discarded the actual epoch or encountered a conflicting observation");
        check(decode.complete&&decode.authenticated&&received&&std::ranges::equal(received->bytes(),source),
              "Matched SSB fixture failed to receive exact authenticated bytes after physical quiet");
    }
    check(plain_result.count==1&&typed_result.count==1&&plain_result.values==typed_result.values,
        "Canonical FSK receiver APIs disagree on their fixed payload evidence");
    if(!plain.progress().physical_complete||!typed.progress().physical_complete) {
        for(std::size_t i=0;i<snapshot_count;++i)quiet_diagnostics("plain-tail-"+std::to_string(i),tail_snapshots[i]);
        quiet_diagnostics("plain",plain);quiet_diagnostics("typed",typed);
    }
    check(plain.progress().acquired&&typed.progress().acquired&&
          plain.progress().physical_complete&&typed.progress().physical_complete,
          tail==Tail::zero?"FSK zero-tail physical completion failed":"FSK stationary-noise physical completion gate failed");
    const auto plain_tick=plain.physical_completion_input_tick(),typed_tick=typed.physical_completion_input_tick();
    check(plain_tick&&plain_tick==typed_tick&&*plain_tick>=quiet_minimum_tick&&
          *plain_tick<=std::min(plain_observed,typed_observed),
          "FSK completion tick escaped actual observed post-DATA absence or differs by API");
    check(plain.progress().intervals==1&&typed.progress().intervals==1&&
          plain.progress().erased_intervals==0&&typed.progress().erased_intervals==0,
          "FSK clean interval callback or erasure accounting changed");
    const auto* plain_native=detail::ReceiverDiagnostics::fsk(plain);
    const auto* typed_native=detail::ReceiverDiagnostics::fsk(typed);
    check(plain_native&&typed_native&&plain_native->started_helpers()<plain_native->worker_budget()&&
          typed_native->started_helpers()<typed_native->worker_budget(),
          "FSK operating helpers exceeded their caller-inclusive budget");
    check(plain_native->quiet_progress().longest_ledger_ticks>=std::uint64_t{6}*p.sample_rate&&
          typed_native->quiet_progress().longest_ledger_ticks>=std::uint64_t{6}*p.sample_rate,
          "FSK APIs completed without a contiguous six-second scored quiet ledger");
    std::cout<<"fsk_case="<<index<<" mode="<<fsk_modes()[index].id<<" channel="<<channel_name(p.channel)
        <<" tail="<<(tail==Tail::zero?"zero":tail==Tail::ssb_band?"ssb-band":
            tail==Tail::ssb_white?"ssb-white":"stationary-noise")
        <<" source_bits="<<expected.size()<<" tx_samples="<<emitted
        <<" observed_quiet_samples="<<*plain_tick-data_end<<" appended_quiet_samples="<<quiet_delivered
        <<" ideal_reference_model_assumed=0"
        <<" completion_tick="<<*plain_tick<<" plain_workspace="<<plain.workspace_bytes()
        <<" typed_workspace="<<typed.workspace_bytes()<<" wall_seconds="
        <<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()
        <<" plain_worker_budget="<<plain_native->worker_budget()<<" plain_started_helpers="<<plain_native->started_helpers()
        <<" typed_worker_budget="<<typed_native->worker_budget()<<" typed_started_helpers="<<typed_native->started_helpers()<<'\n';
}
}

int main(int argc,char** argv) try {
    std::size_t selected=0;Tail tail=Tail::zero;
    std::optional<double> snr_db;
    std::optional<AcousticPath> acoustic;
    unsigned native_rate=48000;
    int clock_ppm=-75;
    bool add_noise=true;
    bool long_acoustic_payload=false;
    bool broadband_tail=false;
    bool common_gain_step=false;
    for(int i=1;i<argc;++i) {
        const std::string_view argument(argv[i]);
        if(argument=="--list") {
            for(std::size_t index=0;index<fsk_modes().size();++index)
                std::cout<<index<<' '<<fsk_modes()[index].id<<' '<<channel_name(case_channel(index))<<'\n';
            return 0;
        }
        if(argument.starts_with("--case="))selected=case_index(argument.substr(7));
        else if(argument=="--tail=zero")tail=Tail::zero;
        else if(argument=="--tail=noise")tail=Tail::noise;
        else if(argument=="--tail=ssb-white")tail=Tail::ssb_white;
        else if(argument=="--tail=ssb-band")tail=Tail::ssb_band;
        else if(argument=="--acoustic-path=room")acoustic=AcousticPath::room;
        else if(argument=="--acoustic-path=weak-echo")acoustic=AcousticPath::weak_echo;
        else if(argument=="--acoustic-path=weak-echo-10ms")acoustic=AcousticPath::weak_echo_10ms;
        else if(argument=="--acoustic-path=late-echo")acoustic=AcousticPath::late_echo;
        else if(argument=="--acoustic-path=late-echo-10ms")acoustic=AcousticPath::late_echo_10ms;
        else if(argument=="--acoustic-path=direct")acoustic=AcousticPath::direct;
        else if(argument=="--acoustic-path=extended")acoustic=AcousticPath::extended;
        else if(argument=="--acoustic-path=short-reference")acoustic=AcousticPath::short_reference;
        else if(argument=="--acoustic-path=ordinary-reference")acoustic=AcousticPath::ordinary_reference;
        else if(argument=="--acoustic-path=short-echo-16ms")acoustic=AcousticPath::short_echo_16ms;
        else if(argument=="--acoustic-path=short-echo-16ms-band")acoustic=AcousticPath::short_echo_16ms_band;
        else if(argument=="--acoustic-path=short-echo-16ms-fade")acoustic=AcousticPath::short_echo_16ms_fade;
        else if(argument=="--acoustic-path=short-terminal-44100")acoustic=AcousticPath::short_terminal_44100;
        else if(argument=="--acoustic-path=short-terminal-48000")acoustic=AcousticPath::short_terminal_48000;
        else if(argument=="--acoustic-path=short-cold-echo-16ms-negative-7ms")
            acoustic=AcousticPath::short_cold_echo_16ms_negative_7ms;
        else if(argument=="--acoustic-path=short-clock-holdover")acoustic=AcousticPath::short_clock_holdover;
        else if(argument=="--no-added-noise")add_noise=false;
        else if(argument=="--long-acoustic-payload")long_acoustic_payload=true;
        else if(argument=="--broadband-postamble")broadband_tail=true;
        else if(argument=="--common-gain-step")common_gain_step=true;
        else if(argument=="--native-rate=44100")native_rate=44100;
        else if(argument=="--native-rate=48000")native_rate=48000;
        else if(argument=="--clock-ppm=75")clock_ppm=75;
        else if(argument=="--clock-ppm=-75")clock_ppm=-75;
        else if(argument=="--clock-ppm=450")clock_ppm=450;
        else if(argument=="--clock-ppm=-360")clock_ppm=-360;
        else if(argument.starts_with("--snr-db=")) {
            const auto value=argument.substr(9);
            auto& reference=snr_db.emplace();
            const auto parsed=std::from_chars(value.data(),value.data()+value.size(),reference);
            if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||!std::isfinite(reference))
                throw Error("FSK reference SNR must be a finite number");
        }
        else if(argument=="--ideal-timing-reference")
            throw Error("Operating ideal timing references are unsupported; use the common synchronous receiver");
        else throw Error("Use --case=0..1 or a catalog ID, --tail=zero|noise|ssb-white|ssb-band, --snr-db=dB, "
            "--acoustic-path=room|weak-echo|weak-echo-10ms|late-echo|late-echo-10ms|direct|extended|"
            "short-reference|ordinary-reference|short-echo-16ms|short-echo-16ms-band|short-echo-16ms-fade|"
            "short-terminal-44100|short-terminal-48000|short-cold-echo-16ms-negative-7ms|short-clock-holdover, "
            "--native-rate=44100|48000, --clock-ppm=-360|-75|75|450, --no-added-noise, --long-acoustic-payload, "
            "--broadband-postamble, --common-gain-step, or --list");
    }
    if((long_acoustic_payload||broadband_tail)&&!acoustic)throw Error("Acoustic payload and postamble controls require an acoustic path");
    if(acoustic)run_acoustic_capture(selected,*acoustic,native_rate,clock_ppm,add_noise,snr_db,long_acoustic_payload,
        broadband_tail,common_gain_step);
    else run(selected,tail,snr_db.value_or(20.));
    std::cout<<"Fast FSK canonical roundtrip and physical-completion contract passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
