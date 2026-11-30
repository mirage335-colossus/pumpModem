#include "fast_test_key.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "fast/fsk_schedule.hpp"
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

// Filter only the Gaussian innovations. Both SSB cases add the same
// noise density at the carrier to the same unfiltered desired waveform.
class SsbNoiseFilter {
public:
    SsbNoiseFilter(std::uint32_t sample_rate,double carrier_hz) {
        constexpr double pi=std::numbers::pi;
        constexpr int half=static_cast<int>(tap_count/2);
        const double lower=300./sample_rate,upper=2700./sample_rate;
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
    std::optional<SsbNoiseFilter> radio_noise;
    if(tail==Tail::ssb_band)radio_noise.emplace(p.sample_rate,p.carrier_hz);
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
    const auto start=std::chrono::steady_clock::now();
    const auto deadline=[&] {
        if(std::chrono::steady_clock::now()-start>std::chrono::seconds(180))
            throw Error("FSK contract exceeded its bounded 180-second local wall budget");
    };
    std::uint64_t delivered=0;
    while(const auto count=tx.read(std::span(block).first(chunks[next_chunk++%chunks.size()]))) {
        deadline();
        auto samples=std::span(block).first(count);add_noise(samples);
        check(plain.consume(samples)==count&&typed.consume(samples)==count,
            "FSK receiver stopped consuming a continuing transmission");
        if(plain.progress().physical_complete||typed.progress().physical_complete) {
            std::cerr<<"unexpected_continuing_completion mode="<<fsk_modes()[index].id
                <<" transmitted_tick="<<delivered+count
                <<" tx_samples_generated="<<tx.samples_generated()
                <<" eof_acquired="<<(eof?eof->progress().acquired:0)
                <<" plain_acquired="<<plain.progress().acquired
                <<" typed_acquired="<<typed.progress().acquired
                <<" plain_symbols="<<plain.progress().symbols
                <<" typed_symbols="<<typed.progress().symbols
                <<" plain_intervals="<<plain.progress().intervals
                <<" typed_intervals="<<typed.progress().intervals
                <<" plain_completion_tick="<<plain.physical_completion_input_tick().value_or(0)
                <<" typed_completion_tick="<<typed.physical_completion_input_tick().value_or(0)<<'\n';
            quiet_diagnostics("plain-unexpected",plain);
            quiet_diagnostics("typed-unexpected",typed);
            throw std::runtime_error("FSK receiver completed during continuing fixed-interval data");
        }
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
    check(eof_checked&&!plain.progress().physical_complete&&!typed.progress().physical_complete,
        "FSK source endpoint was confused with scored physical completion");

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
        for(auto* receiver:{&plain,&typed})if(!receiver->progress().physical_complete) {
            const auto consumed=receiver->consume(samples);
            check(consumed<=count&&(consumed==count||receiver->progress().physical_complete),
                "FSK receiver stalled without completing observed quiet");
        }
        quiet_delivered+=count;
        capture_quiet();
        if(quiet_delivered<std::uint64_t{6}*p.sample_rate)
            check(!plain.progress().physical_complete&&!typed.progress().physical_complete,
                "FSK receiver completed before six seconds of observed post-source quiet");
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
    const auto waveform_end=leading.size()+emitted;
    check(plain_tick&&plain_tick==typed_tick&&*plain_tick>=waveform_end+std::uint64_t{6}*p.sample_rate&&
          *plain_tick<=waveform_end+quiet_delivered,"FSK completion tick escaped actual observed quiet or differs by API");
    check(plain.progress().intervals==1&&typed.progress().intervals==1&&
          plain.progress().erased_intervals==0&&typed.progress().erased_intervals==0,
          "FSK clean interval callback or erasure accounting changed");
    const auto* plain_native=detail::ReceiverDiagnostics::fsk(plain);
    const auto* typed_native=detail::ReceiverDiagnostics::fsk(typed);
    check(plain_native&&typed_native&&plain_native->started_helpers()<plain_native->worker_budget()&&
          typed_native->started_helpers()<typed_native->worker_budget(),
          "FSK operating helpers exceeded their caller-inclusive budget");
    std::cout<<"fsk_case="<<index<<" mode="<<fsk_modes()[index].id<<" channel="<<channel_name(p.channel)
        <<" tail="<<(tail==Tail::zero?"zero":tail==Tail::ssb_band?"ssb-band":
            tail==Tail::ssb_white?"ssb-white":"stationary-noise")
        <<" source_bits="<<expected.size()<<" tx_samples="<<emitted<<" observed_quiet_samples="<<quiet_delivered
        <<" ideal_reference_model_assumed=0"
        <<" completion_tick="<<*plain_tick<<" plain_workspace="<<plain.workspace_bytes()
        <<" typed_workspace="<<typed.workspace_bytes()<<" wall_seconds="
        <<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()
        <<" plain_worker_budget="<<plain_native->worker_budget()<<" plain_started_helpers="<<plain_native->started_helpers()
        <<" typed_worker_budget="<<typed_native->worker_budget()<<" typed_started_helpers="<<typed_native->started_helpers()<<'\n';
}
}

int main(int argc,char** argv) try {
    std::size_t selected=0;Tail tail=Tail::zero;double snr_db=20.;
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
        else if(argument.starts_with("--snr-db=")) {
            const auto value=argument.substr(9);
            const auto parsed=std::from_chars(value.data(),value.data()+value.size(),snr_db);
            if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||!std::isfinite(snr_db))
                throw Error("FSK reference SNR must be a finite number");
        }
        else if(argument=="--ideal-timing-reference")
            throw Error("Operating ideal timing references are unsupported; use the common synchronous receiver");
        else throw Error("Use --case=0..1 or a catalog ID, --tail=zero|noise|ssb-white|ssb-band, --snr-db=dB, or --list");
    }
    run(selected,tail,snr_db);
    std::cout<<"Fast FSK canonical roundtrip and physical-completion contract passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
