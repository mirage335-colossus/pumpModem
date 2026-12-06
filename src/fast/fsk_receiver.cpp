#include "fsk_receiver.hpp"

#include "fsk_active_receiver.hpp"
#include "fsk_parallel.hpp"
#include "ssb_quiet.hpp"

#include <cmath>
#include <limits>

namespace datapump::fast::fsk {

std::uint32_t validate_input_format(const Profile& wire,const ChannelAssumptions& assumptions,
    const std::optional<NativeReceiverInput>& native,std::stop_token stop,ReceiverInputModel model) {
    if(model!=ReceiverInputModel::unknown)
        throw Error("Fast uses one synchronous receiver; ideal timing reference opt-ins are unsupported");
    if(stop.stop_requested())throw Error("Fast FSK preparation cancelled");
    validate(wire);
    auto rate=wire.sample_rate;
    if(native) {
        const auto& transport=native->transport;
        if(wire.modulation!=ModulationFamily::fsk||transport.kind!=audio::CaptureTransportKind::fixed_nominal_audio||
           transport.raw_rate!=transport.logical_rate||transport.raw_rate<44100||transport.raw_rate>192000||
           transport.raw_zero!=0||transport.logical_zero!=0)
            throw Error("Fast native input requires fixed unconverted FSK capture at 44100..192000 Hz");
        rate=transport.raw_rate;
        auto local=wire;
        local.sample_rate=rate;
        validate(local);
        if(rate<wire.fsk_minimum_hardware_rate)
            throw Error("Fast FSK native input is below the selected hardware rate floor");
    }
    validate_receiver_assumptions(wire,assumptions);
    return rate;
}

Receiver::Receiver(Profile p,IntervalSink sink,ChannelAssumptions a,SymbolObserver observer,SymbolObserver raw,
                   std::stop_token stop,std::optional<NativeReceiverInput> native,ReceiverInputModel model,
                   WaveformSettings waveform,SymbolObserver preamble,SymbolObserver scatter) {
    const auto rate=validate_input_format(p,a,native,stop,model);
    if(parallel::uses_bank(p))
        parallel_=std::make_unique<parallel::Receiver>(p,std::move(sink),std::move(observer),std::move(raw),
            a,std::move(waveform),stop,std::move(preamble),std::move(scatter));
    else active_=std::make_unique<active::AcousticReceiver>(p,rate,native.has_value(),a,std::move(sink),
            std::move(observer),std::move(raw),stop,std::move(waveform),std::move(preamble),std::move(scatter));
}
Receiver::~Receiver()=default;
Receiver::Receiver(Receiver&&) noexcept=default;
Receiver& Receiver::operator=(Receiver&&) noexcept=default;
std::size_t Receiver::consume(std::span<const float> input){return parallel_?parallel_->consume(input):active_->consume(input);}
void Receiver::finish() noexcept {if(parallel_)parallel_->finish();else active_->finish();}
const ModemProgress& Receiver::progress() const noexcept{return parallel_?parallel_->progress():active_->progress();}
std::size_t Receiver::workspace_bytes() const noexcept{return parallel_?parallel_->workspace_bytes():active_->workspace_bytes();}
std::uint32_t Receiver::input_sample_rate() const noexcept{return parallel_?parallel::audio_rate:active_->input_sample_rate();}
std::string_view Receiver::backend_name() const noexcept{return parallel_?"parallel-fsk":"noncoherent-fsk";}
std::optional<std::uint64_t> Receiver::physical_completion_input_tick() const noexcept {
    return parallel_?parallel_->physical_completion_input_tick():active_->completion();
}
std::int64_t Receiver::timing_origin_input_tick() const noexcept {
    if(parallel_)return 0;
    const auto& first=active_->observations().first_public_timing;
    if(!first)return 0;
    const auto coordinate=(first->lo+first->hi)*active_->input_sample_rate()/(2.L*active::acquisition_analysis_rate);
    return coordinate<std::numeric_limits<std::int64_t>::max()?static_cast<std::int64_t>(std::round(coordinate)):0;
}
unsigned Receiver::worker_budget() const noexcept{return parallel_?1:active_->worker_budget();}
unsigned Receiver::started_helpers() const{return parallel_?0:active_->started_helpers();}

QuietProgress Receiver::quiet_progress() const {
    if(parallel_)return {};
    const auto& active=active_->observations();
    QuietProgress result;
    result.received_tick=active.input_ticks;
    result.groups=active.pilot_attempts;
    result.sync_present=active.positive_pilots;
    result.ledger_ticks=active.terminal_ticks;
    result.longest_ledger_ticks=active.terminal_ticks;
    result.active_terminal_margin=static_cast<double>(active.terminal_margin);
    result.erased_data_groups=active.erased_data_groups;
    const auto scale=static_cast<long double>(input_sample_rate())/active::acquisition_analysis_rate;
    result.timing_qualified_publications=active.timing_publications;
    result.timing_relative_lower_max=active.timing_relative_lower_max*scale;
    result.timing_relative_upper_min=active.timing_relative_upper_min*scale;
    result.timing_width_min=active.timing_width_min*scale;
    result.timing_width_max=active.timing_width_max*scale;
    result.timing_anchor_epoch=timing_origin_input_tick();
    if(active.last_public_timing) {
        const auto& last=*active.last_public_timing;
        result.timing_interval_lo=last.lo*scale;
        result.timing_interval_hi=last.hi*scale;
        result.timing_reference_nominal_tick=static_cast<std::uint64_t>(std::round(last.reference_tick*scale));
        result.timing_uncertainty_seconds=static_cast<double>((last.hi-last.lo)/(2.L*active::acquisition_analysis_rate));
        result.timing_reference_qualified=true;
    }
    return result;
}

std::uint64_t end_silence_samples(const Profile& p) {
    validate(p);
    if(parallel::matches_single(p))return std::uint64_t(p.sample_rate)*parallel::single_quiet_source_seconds;
    if(parallel::matches_ssb(p)) {
        const auto cadence=parallel::Schedule(p).cadence_size()*parallel::cell_samples;
        return std::uint64_t(p.sample_rate)*(1U+(cadence+p.sample_rate-1U)/p.sample_rate);
    }
    // A standalone WAV or simulated channel supplies actual post-marker
    // observations. The extra second covers path, clock and block support.
    return std::uint64_t(p.sample_rate)*(detail::physical_quiet_seconds+1);
}

} // namespace datapump::fast::fsk
