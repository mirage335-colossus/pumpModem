#include "fast_test_key.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include "fast/fsk_active_word.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/fsk_receiver.hpp"
#include "fast/fsk_compatibility.hpp"
#include "fast/ssb_receiver.hpp"
#include "fast/sync_keystream.hpp"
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
enum class MissingTerminal { short_input, absent, ambiguous, foreign_lock, intermittent_pilots };
enum class AcousticPath {
    room,weak_echo,weak_echo_10ms,late_echo,late_echo_10ms,direct,extended,short_reference,ordinary_reference,
    short_echo_16ms,short_echo_16ms_band,short_echo_16ms_fade,
    short_terminal_44100,short_terminal_48000,short_cold_echo_16ms_negative_7ms,short_clock_holdover,
    short_clock_holdover_terminal,short_near_symbol_echo,short_late_reflection,short_late_reflection_holdout,
    short_terminal_overlap,short_terminal_last_slot_overlap,short_late_reflection_overlap,
    short_excessive_delay_withholding,short_interior_dropout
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
                         bool common_gain_step,double carrier_drift_hz,bool wired=false,bool busy_tail=false,
                         MissingTerminal missing=MissingTerminal::short_input) {
    const bool suppress_terminal=path==AcousticPath::short_clock_holdover;
    const bool clock_holdover=suppress_terminal||path==AcousticPath::short_clock_holdover_terminal;
    const bool last_slot_overlap=path==AcousticPath::short_terminal_last_slot_overlap;
    const bool late_overlap=path==AcousticPath::short_late_reflection_overlap;
    const bool near_overlap=path==AcousticPath::short_terminal_overlap||last_slot_overlap;
    const bool terminal_overlap=near_overlap||late_overlap;
    const bool near_symbol_echo=path==AcousticPath::short_near_symbol_echo||near_overlap;
    const bool later_holdout=path==AcousticPath::short_late_reflection_holdout;
    const bool excessive_delay=path==AcousticPath::short_excessive_delay_withholding;
    const bool late_reflection=path==AcousticPath::short_late_reflection||later_holdout||late_overlap||excessive_delay;
    const bool strict_echo=near_symbol_echo||late_reflection;
    const bool interior_dropout=path==AcousticPath::short_interior_dropout;
    const bool short_reference=path==AcousticPath::short_reference||clock_holdover||strict_echo||interior_dropout;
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
    auto channel=Channel::acoustic;
    if(short_reference||short_echo)channel=Channel::acoustic_short;
    if(wired)channel=Channel::wire;
    auto profile=fast::profile(channel);
    apply_fsk_mode(profile,fsk_modes()[index].id);
    if(excessive_delay)
        check(index==1&&!long_payload,"The excessive-delay control uses the two-interval binary source");
    const bool wide_clock=std::abs(clock_ppm)==900;
    if(near_overlap)
        check(add_noise&&(wide_clock?expected_snr==18.:
            std::abs(clock_ppm)==360&&expected_snr.value_or(0.)==0.),
            "The terminal overlap control requires the matching noise and clock fixture");
    ChannelAssumptions declared;
    declared.baseband_ppm=wide_clock?999:clock_holdover||strict_echo?(index==0?400:500):100;
    declared.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180;
    if(strict_echo)declared.delay_ms=30.;
    validate_receiver_assumptions(profile,declared);
    SimulationSettings effects;
    effects.noise_dbm_hz.reset();
    SimulationChannel off(profile,effects,[](std::span<std::complex<float>>){return std::size_t{0};},
        ChannelPurpose::live_playback);
    check(off.report().propagation_tail_samples==0&&off.report().spread_delay_ms==0&&
          off.report().spread_doppler_hz==0,"Acoustic FSK enabled simulated propagation in live playback");
    const auto echo_ms=later_holdout?156.7:late_reflection?123.4:near_symbol_echo?30.:short_echo?16.:longer_echo?10.:
        modeled_echo?5.:extended?(index==0?10.:22.):0.;
    const double echo_gain=later_holdout?.18:late_reflection?.12:near_symbol_echo?.22:short_cold_echo?.45:short_echo?.10:weak_echo?.05:.45;
    const auto echo_ticks=echo_ms*.001*profile.sample_rate;
    const auto negative_echo_ticks=short_cold_echo?7.e-3*profile.sample_rate:0.;
    const double negative_echo_gain=short_cold_echo?-.13:0.;
    const fsk::Schedule schedule(profile);
    const auto group_data_start=[&](std::size_t group) {
        return fsk::symbol_tick(profile.sample_rate,schedule.startup_symbols()+schedule.group_start(group)+
            fsk::active::pilot_word_size);
    };
    // Suppress three groups in the propagation path. The transmitter and
    // receiver input calendars both keep running, with noise at the input.
    const auto dropout_first=static_cast<double>(group_data_start(19));
    const auto dropout_past=static_cast<double>(group_data_start(22));
    const auto echo_onset=short_cold_echo?fsk::symbol_tick(profile.sample_rate,schedule.initial_settling_symbols()):
        short_echo?group_data_start(9):late_echo?group_data_start(1):0;
    constexpr double gain=.9;
    constexpr std::uint64_t head=19213;
    const auto wire_per_input=(1.+clock_ppm*1.e-6)*profile.sample_rate/rate;
    Bytes source{'F','S','K'};
    if(long_payload) {
        // Keep the original 14 physical intervals and 13 bytes in the final
        // source area with the separate private opening and 79-byte slots.
        source.resize(929);
        std::mt19937 source_bytes(0xae13db7U);
        for(auto& byte:source)byte=static_cast<std::uint8_t>(source_bytes());
    }
    const auto key=std::optional<Crypto>(fast_test::sequence_key());
    const auto estimate=estimate_transmission(profile,true,source.size());
    const auto data_samples=fsk::data_transmission_samples(profile,estimate.intervals);
    const auto terminal_start=fsk::symbol_tick(profile.sample_rate,
        schedule.total_symbols(estimate.intervals)+fsk::active::pilot_word_size);
    constexpr auto terminal_symbols=fsk::active_terminal_tone_symbols;
    constexpr auto group_period=fsk::active_group_symbols*fsk::symbol_period;
    const auto overlap_offset=terminal_overlap?std::copysign(.5/group_period,-clock_ppm):0.;
    const auto overlap_slot=last_slot_overlap?fsk::data_per_group-1:0;
    const auto overlap_start=overlap_slot*fsk::symbol_period;
    if(long_payload)
        check(estimate.intervals>1&&transmission_samples(profile,estimate.intervals)>180ULL*profile.sample_rate,
            "Long acoustic FSK must exercise at least three minutes of physical transmission");
    else
        check(estimate.intervals==2,"Acoustic FSK source and MAC changed their fixed bootstrap geometry");
    if(common_gain_step)
        check(short_echo_fade&&long_payload&&estimate.intervals==14,
            "The common-gain regression requires the 14-interval long terminal-fade fixture");
    auto encoder=fast::testing::deterministic_encoder(profile,key,byte_source(source),41,SourceEncoding::raw);
    std::vector<Bits> expected;
    expected.reserve(estimate.intervals);
    WaveformSettings waveform{key,4148201};
    waveform.nonce=std::array<std::uint8_t,16>{77,18,49,65,12};
    Transmitter transmitter(profile,[&](std::span<std::uint8_t> bits) {
        if(!encoder.next_interval(bits))return false;
        std::ranges::copy(bits,expected.emplace_back().begin());
        return true;
    },{},waveform);
    std::array<float,4093> block{};
    std::vector<float> pcm;
    pcm.reserve(transmission_samples(profile,estimate.intervals));
    constexpr double drift_ramp_seconds=12.;
    const auto drift_start=double(data_samples)/profile.sample_rate-drift_ramp_seconds;
    if(carrier_drift_hz==0.) {
        while(const auto count=transmitter.read(block))pcm.insert(pcm.end(),block.begin(),block.begin()+count);
    } else {
        std::array<std::complex<float>,4093> analytic{};
        while(const auto count=transmitter.read_analytic(analytic)) {
            for(auto value:std::span(analytic).first(count)) {
                const auto age=std::max(0.,double(pcm.size())/profile.sample_rate-drift_start);
                const auto ramp=std::min(age,drift_ramp_seconds);
                const auto cycles=carrier_drift_hz*(ramp*ramp/(2.*drift_ramp_seconds)+age-ramp);
                const auto phase=2.*std::numbers::pi*cycles;
                pcm.push_back(static_cast<float>(std::cos(phase)*value.real()-std::sin(phase)*value.imag()));
            }
        }
    }
    check(expected.size()==estimate.intervals,"Acoustic FSK emitted an unexpected physical interval count");
    const auto sample=[&](double tick) -> double {
        // Keep the closing training word when suppressing the active marker.
        if(tick<0||tick>=pcm.size()||(suppress_terminal&&tick>=terminal_start))return 0.;
        const auto first=static_cast<std::size_t>(tick);
        const bool beyond_active_cut=suppress_terminal&&first+1>=terminal_start;
        const auto next=first+1<pcm.size()&&!beyond_active_cut?pcm[first+1]:0.F;
        return std::lerp(double(pcm[first]),double(next),tick-first);
    };
    const auto direct_end=head+static_cast<std::uint64_t>(std::ceil(pcm.size()/wire_per_input));
    const auto data_end=head+static_cast<std::uint64_t>(std::ceil(data_samples/wire_per_input));
    const auto waveform_end=head+static_cast<std::uint64_t>(std::ceil((pcm.size()+echo_ticks)/wire_per_input));
    const auto echo_closing_end=head+static_cast<std::uint64_t>(std::ceil((terminal_start+echo_ticks)/wire_per_input));
    const auto normal_total=waveform_end+static_cast<std::uint64_t>(std::ceil(end_silence_samples(profile)/wire_per_input));
    const auto fallback_seconds=missing==MissingTerminal::short_input?0:
        missing==MissingTerminal::absent?47:92;
    const auto total=fallback_seconds?echo_closing_end+std::uint64_t(fallback_seconds)*rate:normal_total;
    const auto foreign=detail::transmit_waveform(profile,waveform).with_nonce({23,65});
    const auto foreign_symbols=fsk::active_terminal_word(foreign,1,profile.fsk_tones);
    constexpr std::array<std::size_t,6> resumed_groups{20,21,40,41,60,61};
    const auto closing_group=fsk::active_training_groups+schedule.nonce_groups()+
        schedule.groups_per_interval*estimate.intervals;
    const auto current=detail::transmit_waveform(profile,waveform).with_nonce(*waveform.nonce);
    std::array<std::array<unsigned,fsk::active::pilot_word_size>,resumed_groups.size()> resumed_pilots{};
    for(std::size_t i=0;i<resumed_groups.size();++i)
        resumed_pilots[i]=fsk::active_pilot_word(current,closing_group+resumed_groups[i],profile.fsk_tones);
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
    }),{},{},{},declared,NativeReceiverInput{{audio::CaptureTransportKind::fixed_nominal_audio,rate,rate}},
        ReceiverInputModel::unknown,waveform);
    const auto* native=detail::ReceiverDiagnostics::fsk(receiver);
    check(native!=nullptr,"Acoustic FSK fixture did not select the native receiver");
    check(native->active_training(),"Acoustic FSK did not select the active receive schedule");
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
    const auto noise_seed=strict_echo?(clock_ppm<0?58391U:194678U):122075U;
    std::mt19937 random(noise_seed);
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
        // Disturb both the legal terminal and the subsequent quiet tail.
        postamble_sigma=static_cast<float>(gain*profile.amplitude/(std::numbers::sqrt2*postamble->rms_gain()));
    }
    std::normal_distribution<float> postamble_noise(0.F,postamble_sigma);
    const auto postamble_start=data_end;
    const double terminal_overlay_length=short_echo_fade?
        static_cast<double>(terminal_symbols)*fsk::symbol_period*profile.sample_rate:0.;
    const auto started=std::chrono::steady_clock::now();
    const auto deadline=started+std::chrono::seconds(90);
    std::uint64_t supplied=0,overlapped_samples=0,peak_quiet_credit=0,busy_tail_samples=0;
    std::optional<std::uint64_t> before_resumed_pilots;
    while(supplied<total&&!receiver.progress().physical_complete) {
        check(std::chrono::steady_clock::now()<deadline,"Acoustic FSK fixture exceeded its local wall budget");
        const auto count=std::min<std::uint64_t>(total-supplied,block.size());
        for(std::uint64_t i=0;i<count;++i) {
            const auto tick=(static_cast<double>(supplied+i)-head)*wire_per_input;
            const auto transmitted_gain=[&](double tx_tick) {
                if(interior_dropout&&tx_tick>=dropout_first&&tx_tick<dropout_past)return 0.;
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
            const bool exact_zero_tail=suppress_terminal&&tick>=terminal_start;
            block[i]=static_cast<float>(gain*(transmitted_gain(tick)*sample(tick)+early+late+negative_late))+
                (add_noise&&!exact_zero_tail?innovation:0.F);
            if(supplied+i>=echo_closing_end) {
                const auto elapsed=static_cast<double>(supplied+i-echo_closing_end)/rate;
                if(missing==MissingTerminal::ambiguous) {
                    const auto tone=schedule.tone_frequency(schedule.tones()-1);
                    block[i]+=static_cast<float>(.2*std::cos(2.*std::numbers::pi*tone*elapsed));
                } else if(missing==MissingTerminal::foreign_lock&&elapsed>=43.) {
                    const auto symbol=static_cast<std::size_t>((elapsed-43.)/fsk::symbol_period);
                    const auto tone=schedule.tone_frequency(foreign_symbols[symbol%foreign_symbols.size()]);
                    block[i]+=static_cast<float>(.2*std::cos(2.*std::numbers::pi*tone*elapsed));
                } else if(missing==MissingTerminal::intermittent_pilots) {
                    // Restore pairs of genuine addressed pilots on their
                    // original transmit calendar while leaving DATA absent.
                    const auto seconds=(tick-terminal_start)/profile.sample_rate;
                    const auto slot=seconds/fsk::symbol_period+fsk::active::pilot_word_size;
                    const auto symbol=static_cast<std::size_t>(slot);
                    const auto at=symbol%fsk::active_group_symbols;
                    const auto found=std::ranges::find(resumed_groups,symbol/fsk::active_group_symbols);
                    if(found!=resumed_groups.end()&&at<fsk::active::pilot_word_size) {
                        const auto tone=schedule.tone_frequency(resumed_pilots[found-resumed_groups.begin()][at]);
                        block[i]+=static_cast<float>(.2*std::cos(2.*std::numbers::pi*tone*seconds));
                    }
                }
            }
            if(terminal_overlap&&tick<pcm.size()) {
                // One independently received upper-tone pulse in the first or last
                // possible DATA position. Its half-cadence offset can mimic a terminal
                // transient under a comparison that only sums the opposed phases.
                const auto after_terminal_start=(tick-terminal_start)/profile.sample_rate;
                if(after_terminal_start>=group_period+overlap_start) {
                    const auto in_group=std::fmod(after_terminal_start-overlap_start,group_period);
                    if(in_group<fsk::symbol_period) {
                        const auto ramp=std::min({1.,in_group/fsk::ramp_seconds,
                            (fsk::symbol_period-in_group)/fsk::ramp_seconds});
                        const auto carrier=schedule.tone_frequency(schedule.tones()-1)+overlap_offset;
                        const auto phase=2.*std::numbers::pi*carrier*after_terminal_start;
                        block[i]+=static_cast<float>(gain*profile.amplitude*ramp*std::cos(phase));
                        ++overlapped_samples;
                    }
                }
            }
            if(short_echo_fade) {
                const auto overlay_tick=tick-(static_cast<double>(data_samples)-terminal_overlay_length);
                if(overlay_tick>=0&&overlay_tick<terminal_overlay_length) {
                    const auto local=overlay_tick/profile.sample_rate;
                    const auto overlay=.5*(std::cos(2*std::numbers::pi*5000.*local)+
                        std::sin(2*std::numbers::pi*7375.*local));
                    block[i]+=static_cast<float>(profile.amplitude*overlay);
                }
            }
            if(postamble&&supplied+i>=postamble_start)
                block[i]+=postamble->push(postamble_noise(postamble_random));
            if(busy_tail&&supplied+i>=waveform_end+rate/2) {
                // Keep the independently verified marker intact. These later
                // bursts belong outside that marker's support. Their level is
                // about 40.7 dB-Hz in the 17.5 kHz acoustic reference band.
                const auto local=(supplied+i-waveform_end-rate/2)%rate;
                if(local<fsk::symbol_samples_ceil(rate)) {
                    const auto elapsed=static_cast<double>(local)/rate;
                    const auto tone=schedule.tone_frequency(schedule.tones()-1);
                    block[i]+=static_cast<float>(.82*gain*profile.amplitude*
                        std::cos(2.*std::numbers::pi*tone*elapsed));
                    ++busy_tail_samples;
                }
            }
            if(common_gain_step&&tick>=static_cast<double>(data_samples)-terminal_overlay_length&&
               tick<static_cast<double>(data_samples))
                block[i]*=.001F;
        }
        const auto count_consumed=receiver.consume(std::span(block).first(count));
        check(count_consumed==count||receiver.progress().physical_complete,"Acoustic FSK capture stopped before physical completion");
        supplied+=count_consumed;
        if(missing==MissingTerminal::intermittent_pilots&&!before_resumed_pilots&&supplied>echo_closing_end+rate)
            before_resumed_pilots=native->quiet_progress().sync_present;
        if(terminal_overlap||excessive_delay||busy_tail)
            peak_quiet_credit=std::max(peak_quiet_credit,native->quiet_progress().ledger_ticks);
    }
    const auto progress=native->quiet_progress();
    receiver.finish();
    check(!decoder.result(),"Acoustic FSK exposed bytes before physical completion");
    const auto completed=receiver.physical_completion_input_tick();
    const auto before_finish=decoder.snapshot();
    decoder.finish(completed.has_value());
    const auto result=decoder.snapshot();
    const auto file=decoder.result();
    const auto wall=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
    std::cout<<"continuous_fsk="<<profile.fsk_tones<<" carrier_hz="<<profile.carrier_hz
        <<" native_rate="<<rate<<" clock_ppm="<<clock_ppm
        <<" source_bytes="<<source.size()<<" tx_intervals="<<expected.size()<<" rx_intervals="<<received_intervals
        <<" echo_ms="<<echo_ms<<" echo_gain="<<(echo_ms>0?echo_gain:0.)
        <<" negative_echo_ms="<<(short_cold_echo?7.:0.)<<" negative_echo_gain="<<negative_echo_gain
        <<" echo_onset_s="<<double(echo_onset)/profile.sample_rate
        <<" noise_sigma="<<(add_noise?sigma:0.)
        <<" noise_seed="<<noise_seed
        <<" carrier_drift_hz="<<carrier_drift_hz<<" carrier_error_hz="<<receiver.progress().carrier_error_hz
        <<" common_gain_step="<<common_gain_step
        <<" broadband_tail="<<broadband_tail
        <<" busy_tail_samples="<<busy_tail_samples
        <<" active_training="<<native->active_training()<<" terminal_suppressed="<<suppress_terminal
        <<" excessive_delay_control="<<excessive_delay
        <<" terminal_overlap_samples="<<overlapped_samples<<" terminal_overlap_offset_hz="<<overlap_offset
        <<" terminal_overlap_slot="<<overlap_slot
        <<" peak_quiet_ticks="<<peak_quiet_credit
        <<" positive_pilots="<<progress.sync_present<<" ledger_ticks="<<progress.ledger_ticks
        <<" terminal_margin="<<progress.active_terminal_margin
        <<" worker_budget="<<native->worker_budget()<<" started_helpers="<<native->started_helpers()
        <<" timing_conflicts="<<progress.timing_conflicts<<" stale_groups="<<progress.stale_timing
        <<" payload_erasures="<<payload_erasures<<" payload_sign_errors="<<payload_sign_errors
        <<" receive_wall_s="<<wall<<" input_span_s="<<double(supplied)/rate
        <<" post_echo_observation_s="<<(completed&&*completed>=echo_closing_end?double(*completed-echo_closing_end)/rate:0.)
        <<" physical="<<completed.has_value()<<" authenticated="<<result.authenticated
        <<" checksummed_groups="<<before_finish.checksum_groups<<" failed_cycles="<<before_finish.failed_cycles<<'\n';
    check(!completed||(*completed>=echo_closing_end&&*completed<=supplied),
        "Acoustic FSK completion escaped observed native support");
    check(receiver.progress().acquired&&progress.sync_present>0,"Active FSK lacked observed positive synchronization");
    const auto source_cycles=expected.size()-1; // The authenticated opening carries no source.
    if(clock_holdover||strict_echo||carrier_drift_hz!=0.)
        check(payload_erasures==0&&payload_sign_errors==0,
            "Active FSK lost DATA evidence in the clock and delay fixture");
    if(busy_tail) {
        check(completed&&*completed<waveform_end+rate/2&&progress.active_terminal_margin>4.&&
              received_intervals==expected.size()&&before_finish.checksum_groups==source_cycles&&
              result.complete&&result.authenticated&&file&&std::ranges::equal(file->bytes(),source),
            "Verified terminal did not complete ahead of later legal tones");
        return;
    }
    if(fallback_seconds) {
        check(received_intervals==expected.size()&&before_finish.checksum_groups==source_cycles&&
              progress.active_terminal_margin==0.,"Missing-terminal test did not retain DATA without marker evidence");
        if(missing==MissingTerminal::foreign_lock) {
            check(supplied==total&&!completed&&!file&&progress.ledger_ticks<std::uint64_t(rate),
                "A physically lockable foreign nonce did not prevent fallback completion");
        } else {
            if(missing==MissingTerminal::intermittent_pilots)
                check(before_resumed_pilots&&progress.sync_present>=*before_resumed_pilots+resumed_groups.size(),
                    "Intermittent fixture did not verify all three pairs of addressed timing pilots");
            const auto policy=missing==MissingTerminal::absent?45:90;
            const auto threshold=echo_closing_end+std::uint64_t(policy)*rate;
            check(completed&&*completed>=threshold-rate/4&&*completed<=threshold+rate/2&&
                  result.complete&&result.authenticated&&file&&std::ranges::equal(file->bytes(),source),
                "Missing-terminal fallback violated its observed time or whole-source verification bound");
        }
        return;
    }
    if(suppress_terminal||terminal_overlap||excessive_delay) {
        check(received_intervals==expected.size()&&before_finish.checksum_groups==source_cycles&&
              !before_finish.authenticated_groups&&before_finish.failed_cycles==0,
            "Active FSK did not retain all checksummed DATA before the negative terminal check");
        if(terminal_overlap)
            check(supplied==total&&overlapped_samples>2*fsk::symbol_samples_ceil(rate),
                "An active terminal with recurring DATA overlaps earned physical completion credit");
        if(excessive_delay)
            check(supplied==total&&expected.size()==2&&progress.active_terminal_margin==0.,
                "The binary excessive-delay control did not withhold all physical credit");
        check(!completed&&!result.physical_end&&!result.complete&&!file,
            "Active FSK released DATA without an unambiguous constellation terminal");
        return;
    }
    if(extended&&!result.complete) {
        check(!file,"Undecoded acoustic FSK exposed bytes from an out-of-envelope echo");
        return;
    }
    check(completed.has_value(),"Acoustic FSK did not confirm physical completion");
    check(received_intervals==expected.size(),"Acoustic FSK changed the number of received data intervals");
    if(interior_dropout)
        check(payload_erasures>0&&payload_erasures<=4*fsk::data_per_group*modulation_bits_per_symbol(profile)&&
              payload_sign_errors==0,"Acoustic FSK failed to regain correct DATA after the interior dropout");
    check(result.complete&&result.authenticated&&file&&std::ranges::equal(file->bytes(),source),
        "Acoustic FSK failed to recover the exact authenticated source");
    check(progress.active_terminal_margin>4.&&*completed>=direct_end-fsk::symbol_samples_ceil(rate)&&
          *completed<=waveform_end+rate/2,"Acoustic FSK completion escaped the supported terminal interval");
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
    const Bytes source{'F','S','K'};
    const auto intervals=matched_ssb?estimate_transmission(p,true,source.size()).intervals:1U;
    check(intervals==(matched_ssb?2U:1U),"FSK modem fixture changed its fixed DATA interval count");
    const auto emitted=transmission_samples(p,intervals),quiet=end_silence_samples(p);
    const fsk::Schedule schedule(p);
    const auto active_training=schedule.active_training();
    const auto closing_end=active_training?fsk::symbol_tick(p.sample_rate,
        schedule.total_symbols(intervals)+fsk::active::pilot_word_size):emitted;
    check(emitted>=closing_end&&quiet>=p.sample_rate/2,
        "FSK fixed framing omitted the required physical completion audio");
    // Reserve whole groups for interrupted observations above the scoring minimum.
    // The longest input remains bounded by this explicit limit.
    check(emitted+quiet<=std::uint64_t{360}*p.sample_rate,
        "FSK appraisal exceeds its predeclared 360-second input budget");
    std::vector<Bits> expected;expected.reserve(intervals);
    if(!matched_ssb)expected.push_back(payload(index));
    std::optional<StreamEncoder> encoder;
    std::optional<StreamDecoder> decoder;
    WaveformSettings waveform{matched_ssb?std::optional<Crypto>(fast_test::sequence_key()):std::nullopt,4148202};
    waveform.nonce=std::array<std::uint8_t,16>{11,5,87,2,46};
    if(matched_ssb) {
        const auto& key=waveform.key;
        encoder.emplace(fast::testing::deterministic_encoder(p,key,byte_source(source),41,SourceEncoding::raw));
        decoder.emplace(p,key,1U<<20,SourceEncoding::raw);
    }
    std::size_t source_calls=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> output) {
        check(output.size()==physical_interval_bits,"FSK transmitter changed its fixed interval request");
        const auto call=source_calls++;
        if(encoder) {
            const auto available=encoder->next_interval(output);
            if(available)std::ranges::copy(output,expected.emplace_back().begin());
            return available;
        }
        if(call)return false;
        std::ranges::copy(expected.front(),output.begin());return true;
    },{},waveform);
    check(source_calls==0,"FSK transmitter pulled source during construction");
    std::vector<Captured> plain_result,typed_result;
    plain_result.reserve(intervals);typed_result.reserve(intervals);
    const auto capture=[&](std::vector<Captured>& result,std::span<const float> soft) {
        const auto ordinal=result.size();
        check(ordinal<expected.size()&&ordinal<intervals,"FSK manufactured an extra physical interval");
        result.emplace_back().accept(soft,expected[ordinal],matched_ssb);
    };
    // Synthetic input and recordings use the same synchronous receiver.
    constexpr auto reference_model=ReceiverInputModel::unknown;
    Receiver plain(p,IntervalSink([&](std::span<const float> soft){capture(plain_result,soft);}),{},{},{},reference_model,waveform);
    Receiver typed(p,ValidatedIntervalSink([&](std::span<const float> soft,bool) -> std::optional<ValidatedCapacityCycle> {
        capture(typed_result,soft);
        if(decoder)decoder->push_interval(soft);
        return {};
    }),{},{},{},clean,{},reference_model,waveform);
    check(plain.backend_name()=="noncoherent-fsk"&&typed.backend_name()==plain.backend_name(),
        "Canonical Fast receiver APIs selected different FSK operating paths");
    // An independent acquired prefix checks that transport EOF cannot
    // authorize physical completion. It reaches the acquisition word and
    // includes one public group without generating a complete source interval.
    auto eof=std::make_unique<Receiver>(p,IntervalSink([](std::span<const float>) {
        throw std::runtime_error("FSK prefix unexpectedly delivered a complete physical interval");
    }),SymbolObserver{},SymbolObserver{},std::optional<NativeReceiverInput>{},reference_model,waveform);
    const auto eof_limit=fsk::symbol_tick(p.sample_rate,schedule.startup_symbols()+schedule.group_symbols(0)+2);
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
    const auto waveform_end=leading.size()+emitted;
    const auto earliest_marker=waveform_end-fsk::symbol_samples_ceil(p.sample_rate);
    const auto latest_marker=waveform_end+p.sample_rate/2;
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
            if(!tick||*tick<earliest_marker||*tick>std::min(observed,latest_marker)) {
                quiet_diagnostics(label,receiver);
                throw Error("FSK receiver did not complete in the observed terminal interval");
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
    check(source_calls==intervals+1&&expected.size()==intervals&&tx.finished()&&tx.samples_generated()==emitted&&delivered==emitted,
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
        const auto true_epoch=leading.size()+fsk::symbol_tick(p.sample_rate,fsk::active_settling_symbols+fsk::active_opening_symbols);
        check(!decoder->result(),"Matched SSB source became available before the physical quiet gate");
        decoder->finish(typed.progress().physical_complete);
        const auto decode=decoder->snapshot();
        const auto received=decoder->result();
        std::size_t erasures=0,sign_errors=0;
        for(const auto& area:plain_result) {erasures+=area.erasures;sign_errors+=area.sign_errors;}
        std::cout<<"ssb_band_noise="<<(tail==Tail::ssb_band)<<" expected_snr_2400_db="<<snr_db
            <<" epoch_tick="<<true_epoch<<" lower_relative_to_true="<<receipt.timing_relative_lower_max-true_epoch
            <<" upper_relative_to_true="<<receipt.timing_relative_upper_min-true_epoch<<" timing_conflicts="<<receipt.timing_conflicts
            <<" stale_groups="<<receipt.stale_timing<<" payload_erasures="<<erasures
            <<" payload_sign_errors="<<sign_errors<<" physical_complete="<<plain.progress().physical_complete
            <<" authenticated="<<decode.authenticated<<" decoded_bytes="<<decode.source_bytes<<'\n';
        check(receipt.timing_qualified_publications&&receipt.timing_relative_lower_max<=true_epoch&&
              receipt.timing_relative_upper_min>=true_epoch&&receipt.timing_conflicts==0,
              "FSK SSB timing discarded the actual epoch or encountered a conflicting observation");
        check(decode.complete&&decode.authenticated&&received&&std::ranges::equal(received->bytes(),source),
              "Matched SSB fixture failed to receive exact authenticated bytes after physical quiet");
    }
    check(plain_result.size()==intervals&&typed_result.size()==intervals&&
          std::ranges::equal(plain_result,typed_result,{},&Captured::values,&Captured::values),
        "Canonical FSK receiver APIs disagree on their fixed payload evidence");
    if(!plain.progress().physical_complete||!typed.progress().physical_complete) {
        for(std::size_t i=0;i<snapshot_count;++i)quiet_diagnostics("plain-tail-"+std::to_string(i),tail_snapshots[i]);
        quiet_diagnostics("plain",plain);quiet_diagnostics("typed",typed);
    }
    check(plain.progress().acquired&&typed.progress().acquired&&
          plain.progress().physical_complete&&typed.progress().physical_complete,
          tail==Tail::zero?"FSK zero-tail physical completion failed":"FSK stationary-noise physical completion gate failed");
    const auto plain_tick=plain.physical_completion_input_tick(),typed_tick=typed.physical_completion_input_tick();
    check(plain_tick&&plain_tick==typed_tick&&*plain_tick>=earliest_marker&&*plain_tick<=latest_marker&&
          *plain_tick<=std::min(plain_observed,typed_observed),
          "FSK completion tick escaped actual observed post-waveform absence or differs by API");
    check(plain.progress().intervals==intervals&&typed.progress().intervals==intervals&&
          plain.progress().erased_intervals==0&&typed.progress().erased_intervals==0,
          "FSK clean interval callback or erasure accounting changed");
    const auto* plain_native=detail::ReceiverDiagnostics::fsk(plain);
    const auto* typed_native=detail::ReceiverDiagnostics::fsk(typed);
    check(plain_native&&typed_native&&plain_native->started_helpers()<plain_native->worker_budget()&&
          typed_native->started_helpers()<typed_native->worker_budget(),
          "FSK operating helpers exceeded their caller-inclusive budget");
    check(plain_native->quiet_progress().active_terminal_margin>4.&&
          typed_native->quiet_progress().active_terminal_margin>4.,
          "FSK APIs completed without independently verified terminal support");
    std::cout<<"fsk_case="<<index<<" mode="<<fsk_modes()[index].id<<" channel="<<channel_name(p.channel)
        <<" tail="<<(tail==Tail::zero?"zero":tail==Tail::ssb_band?"ssb-band":
            tail==Tail::ssb_white?"ssb-white":"stationary-noise")
        <<" source_bits="<<expected.size()*physical_interval_bits<<" tx_samples="<<emitted
        <<" observed_quiet_samples="<<(static_cast<std::int64_t>(*plain_tick)-static_cast<std::int64_t>(waveform_end))<<" appended_quiet_samples="<<quiet_delivered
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
    bool busy_tail=false;
    auto missing=MissingTerminal::short_input;
    bool common_gain_step=false;
    bool wired_reference=false;
    double carrier_drift_hz=0.;
    for(int i=1;i<argc;++i) {
        const std::string_view argument(argv[i]);
        if(argument=="--list") {
            for(std::size_t index=0;index<fsk_modes().size();++index)
                std::cout<<index<<' '<<fsk_modes()[index].id<<' '<<channel_name(case_channel(index))<<'\n';
            return 0;
        }
        if(argument.starts_with("--case="))selected=case_index(argument.substr(7));
        else if(argument=="--wired-reference")wired_reference=true;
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
        else if(argument=="--acoustic-path=short-clock-holdover-terminal")acoustic=AcousticPath::short_clock_holdover_terminal;
        else if(argument=="--acoustic-path=short-near-symbol-echo")acoustic=AcousticPath::short_near_symbol_echo;
        else if(argument=="--acoustic-path=short-late-reflection")acoustic=AcousticPath::short_late_reflection;
        else if(argument=="--acoustic-path=short-late-reflection-holdout")acoustic=AcousticPath::short_late_reflection_holdout;
        else if(argument=="--acoustic-path=short-late-reflection-overlap")acoustic=AcousticPath::short_late_reflection_overlap;
        else if(argument=="--acoustic-path=short-excessive-delay-withholding")
            acoustic=AcousticPath::short_excessive_delay_withholding;
        else if(argument=="--acoustic-path=short-interior-dropout")acoustic=AcousticPath::short_interior_dropout;
        else if(argument=="--acoustic-path=short-terminal-overlap")acoustic=AcousticPath::short_terminal_overlap;
        else if(argument=="--acoustic-path=short-terminal-last-slot-overlap")
            acoustic=AcousticPath::short_terminal_last_slot_overlap;
        else if(argument=="--no-added-noise")add_noise=false;
        else if(argument=="--long-acoustic-payload")long_acoustic_payload=true;
        else if(argument=="--broadband-postamble")broadband_tail=true;
        else if(argument=="--busy-broadband-postamble")broadband_tail=busy_tail=true;
        else if(argument=="--missing-terminal-absent")missing=MissingTerminal::absent;
        else if(argument=="--missing-terminal-ambiguous")missing=MissingTerminal::ambiguous;
        else if(argument=="--missing-terminal-foreign-lock")missing=MissingTerminal::foreign_lock;
        else if(argument=="--missing-terminal-intermittent-pilots")missing=MissingTerminal::intermittent_pilots;
        else if(argument=="--common-gain-step")common_gain_step=true;
        else if(argument=="--native-rate=44100")native_rate=44100;
        else if(argument=="--native-rate=48000")native_rate=48000;
        else if(argument=="--clock-ppm=75")clock_ppm=75;
        else if(argument=="--clock-ppm=-75")clock_ppm=-75;
        else if(argument=="--clock-ppm=450")clock_ppm=450;
        else if(argument=="--clock-ppm=-360")clock_ppm=-360;
        else if(argument=="--clock-ppm=360")clock_ppm=360;
        else if(argument=="--clock-ppm=-900")clock_ppm=-900;
        else if(argument=="--clock-ppm=900")clock_ppm=900;
        else if(argument.starts_with("--carrier-drift-hz=")) {
            const auto value=argument.substr(std::string_view("--carrier-drift-hz=").size());
            const auto parsed=std::from_chars(value.data(),value.data()+value.size(),carrier_drift_hz);
            if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||
               !std::isfinite(carrier_drift_hz)||std::abs(carrier_drift_hz)>=1.)
                throw Error("Acoustic FSK carrier drift must have magnitude below 1 Hz");
        }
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
            "short-terminal-44100|short-terminal-48000|short-cold-echo-16ms-negative-7ms|"
            "short-clock-holdover|short-clock-holdover-terminal|short-near-symbol-echo|short-late-reflection|"
            "short-late-reflection-holdout|short-late-reflection-overlap|short-interior-dropout|"
            "short-terminal-overlap|short-terminal-last-slot-overlap|short-excessive-delay-withholding, "
            "--native-rate=44100|48000, --clock-ppm=-900|-360|-75|75|360|450|900, --no-added-noise, --long-acoustic-payload, "
            "--broadband-postamble, --busy-broadband-postamble, --common-gain-step, --carrier-drift-hz=HZ, "
            "--wired-reference, or --list");
    }
    if((long_acoustic_payload||broadband_tail||carrier_drift_hz!=0.)&&!acoustic)
        throw Error("Acoustic payload, phase and postamble controls require an acoustic path");
    if(wired_reference&&acoustic)
        throw Error("The wired profile has its own stationary reference case");
    if(missing!=MissingTerminal::short_input&&acoustic!=AcousticPath::short_clock_holdover)
        throw Error("The missing-terminal fallback fixtures require short-clock-holdover");
    if(wired_reference)run_acoustic_capture(selected,AcousticPath::short_reference,native_rate,clock_ppm,add_noise,snr_db,
        false,false,false,0.,true);
    else if(acoustic)run_acoustic_capture(selected,*acoustic,native_rate,clock_ppm,add_noise,snr_db,long_acoustic_payload,
        broadband_tail,common_gain_step,carrier_drift_hz,false,busy_tail,missing);
    else run(selected,tail,snr_db.value_or(20.));
    if(acoustic==AcousticPath::short_excessive_delay_withholding)
        std::cout<<"Fast binary FSK excessive-delay withholding control passed\n";
    else
        std::cout<<"Fast FSK canonical roundtrip and physical-completion contract passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
