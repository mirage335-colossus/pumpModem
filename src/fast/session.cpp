#include "datapump/fast/session.hpp"
#include "datapump/capture_observer.hpp"
#include "cable_loopback.hpp"
#include "capture_gain.hpp"
#include "datapump/execution.hpp"
#include "receive_pcm_queue.hpp"
#include "playback_buffer.hpp"
#include "session_state.hpp"
#include "session_time.hpp"
#include "satellite_if.hpp"
#include "fsk_compatibility.hpp"
#include "fsk_receiver.hpp"
#include "fsk_parallel.hpp"
#include "fsk_schedule.hpp"
#include "moving_ofdm_schedule.hpp"
#include "simulation_details.hpp"
#include "ssb_receiver.hpp"
#include "sync_keystream.hpp"
#include "tape_mark.hpp"
#include "telemetry.hpp"
#include "../audio_rates.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/channel_assumptions.hpp"
#include "datapump/fast/attachment.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/audio.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/resampler.hpp"
#include "datapump/received_text.hpp"
#include "datapump/serpent.hpp"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <sstream>
#include <thread>

namespace datapump::fast {
namespace {
using Clock=std::chrono::steady_clock;
using SourceHash=std::array<std::uint8_t,32>;
class SourceDigest {
public:
    SourceDigest() {
        if(!context_ || EVP_DigestInit_ex(context_.get(),EVP_sha256(),nullptr)!=1)
            throw Error("Cannot initialize Fast loopback test source verification");
    }
    void append(std::span<const std::uint8_t> bytes) {
        if(EVP_DigestUpdate(context_.get(),bytes.data(),bytes.size())!=1)
            throw Error("Cannot verify Fast loopback test source");
    }
    SourceHash finish() {
        SourceHash hash{};
        unsigned count=0;
        if(EVP_DigestFinal_ex(context_.get(),hash.data(),&count)!=1 || count!=hash.size())
            throw Error("Cannot verify Fast loopback test source");
        return hash;
    }
private:
    std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> context_{EVP_MD_CTX_new(),EVP_MD_CTX_free};
};
constexpr std::string_view generated_filename="message.bin";
bool authenticated_transmission(const Settings& settings) {
    return settings.key.has_value()||settings.amateur_key.has_value();
}
std::optional<WaveformTimeAnchor> schedule_time_anchor(const Settings& settings,SourceDescription source,std::stop_token stop) {
    // A fallback or an ordinary audio provider has no verified presentation
    // schedule. Such a transfer still authenticates content as usual.
    const auto lead=audio::minimum_lead_seconds();
    if(lead<=0.)return {};
    const auto tape=settings.mark_tape?
        static_cast<double>(tape_mark_samples(settings.profile))/settings.profile.sample_rate:0.;
    // Only public-key signatures must digest and sign the prepared source
    // after choosing its time commitment. Retain their setup allowance.
    const bool signing=settings.amateur_key&&(source.attachment||source.bytes>unauthenticated_export_limit);
    const auto start=detail::waveform_start(detail::waveform_clock_seconds(),signing?std::max(lead,5.):lead,tape);
    audio::schedule_output(start.playback,stop);
    return WaveformTimeAnchor{start.epoch,detail::new_waveform_nonce(),start.milliseconds};
}
std::size_t generated_chunk_bytes(const Settings& settings) {
    return std::min<std::size_t>(16384,capacity_source_bytes_per_cycle(settings.profile,settings.key.has_value()));
}
class NoiseTransmitProgress {
public:
    explicit NoiseTransmitProgress(const Settings& settings)
        :profile_(settings.profile),block_intervals_(cycle_intervals(profile_)),
         tape_samples_(settings.mark_tape?tape_mark_samples(profile_):0) {}

    void record_interval(const StreamEncoder& encoder) {
        const auto bytes=encoder.source_bytes();
        const auto intervals=encoder.intervals_emitted();
        if(bytes==scheduled_bytes_)return;
        // The encoder consumes a block's source bytes when it fills the
        // first interval. Record its full extent before passing on that PCM.
        const auto preceding=intervals-1;
        if(preceding>std::numeric_limits<std::size_t>::max()-block_intervals_)return;
        const auto before=static_cast<std::size_t>(preceding);
        const auto past=before+block_intervals_;
        pending_.push_back({block_start(before)+tape_samples_,
            simulation_source_data_end_sample(profile_,past)+tape_samples_,bytes});
        scheduled_bytes_=bytes;
    }

    std::uint64_t source_bits(std::uint64_t samples) {
        while(!pending_.empty()&&samples>=pending_.front().past_last) {
            completed_bytes_=pending_.front().bytes;
            pending_.pop_front();
        }
        constexpr auto max_bytes=std::numeric_limits<std::uint64_t>::max()/8;
        const auto complete_bits=8*std::min(completed_bytes_,max_bytes);
        if(pending_.empty()||samples<=pending_.front().first)return complete_bits;
        // A coded block distributes its source information across the
        // waveform. Estimate the fraction sent inside the block and use the
        // exact source byte count at the block end.
        const auto& block=pending_.front();
        const auto fraction=static_cast<double>(samples-block.first)/(block.past_last-block.first);
        const auto remaining_bits=8*(std::min(block.bytes,max_bytes)-std::min(completed_bytes_,max_bytes));
        return complete_bits+static_cast<std::uint64_t>(fraction*remaining_bits);
    }
    bool first_block_complete() const {return completed_bytes_!=0;}

private:
    std::uint64_t block_start(std::size_t preceding_intervals) const {
        if(preceding_intervals) {
            // Stationary acoustic OFDM sends one refresh tile between blocks.
            const auto refresh=profile_.acoustic_ofdm&&!acoustic_ofdm::MovingOfdmSchedule::matches(profile_)?
                profile_.ofdm_fft_size:0;
            return simulation_source_data_end_sample(profile_,preceding_intervals)+refresh;
        }
        if(fsk::parallel::uses_bank(profile_))
            return fsk::parallel::leading_samples+fsk::preamble_symbols(profile_)*fsk::parallel::cell_samples;
        if(profile_.modulation==ModulationFamily::fsk)
            return fsk::symbol_tick(profile_.sample_rate,fsk::preamble_symbols(profile_));
        if(profile_.acoustic_ofdm)return preamble_symbols(profile_)*profile_.ofdm_fft_size;
        return transmission_samples(profile_,0);
    }
    struct Endpoint {std::uint64_t first,past_last,bytes;};
    const Profile& profile_;
    const std::size_t block_intervals_;
    const std::uint64_t tape_samples_;
    std::deque<Endpoint> pending_;
    std::uint64_t scheduled_bytes_=0,completed_bytes_=0;
};
class NoiseSource {
public:
    NoiseSource(std::stop_token finish,const Settings& settings,std::optional<std::uint64_t> loopback_limit={})
        :cipher_(fresh_cipher()),finish_(finish),loopback_limit_(loopback_limit),
         retention_limit_(settings.quota_bytes) {
        if(loopback_limit_)digest_.emplace();
    }
    std::size_t read(std::span<std::uint8_t> output) {
        if(finish_.stop_requested())return 0;
        const auto count=loopback_limit_?
            static_cast<std::size_t>(std::min<std::uint64_t>(*loopback_limit_-bytes_,output.size())):output.size();
        if(count>std::numeric_limits<std::uint64_t>::max()-bytes_)
            throw Error("Fast noise source counter exhausted");
        for(auto& byte:output.first(count)) {
            if(offset_==block_.size()) {
                cipher_.encrypt_blocks(counter_.data(),block_.data(),1);
                for(auto i=counter_.rbegin();i!=counter_.rend();++i)if(++*i)break;
                offset_=0;
            }
            byte=block_[offset_++];
        }
        if(count&&digest_)digest_->append(output.first(count));
        if(retention_limit_&&count) {
            if(count<=retention_limit_-bytes_) {
                try {
                    const auto needed=retained_.size()+count;
                    if(needed>retained_.capacity())retained_.reserve(static_cast<std::size_t>(
                        std::min<std::uint64_t>(retention_limit_,std::max(needed,retained_.capacity()*2))));
                    retained_.insert(retained_.end(),output.begin(),output.begin()+static_cast<std::ptrdiff_t>(count));
                }catch(const std::bad_alloc&){discard_retention();}
            } else discard_retention();
        }
        bytes_+=count;
        return count;
    }
    std::uint64_t size() const {return bytes_;}
    bool at_limit() const {return loopback_limit_==bytes_;}
    SourceHash digest() {return digest_->finish();}
    SourceDescription description() const {return {bytes_,true};}
    std::shared_ptr<const ReceivedFile> sent_file() {
        if(!retention_limit_)return {};
        return ReceivedFile::local_attachment(generated_filename,std::move(retained_));
    }
private:
    void discard_retention() {
        Bytes{}.swap(retained_);
        retention_limit_=0;
    }
    static Serpent256 fresh_cipher() {
        struct Key {
            std::array<std::uint8_t,32> bytes{};
            ~Key(){OPENSSL_cleanse(bytes.data(),bytes.size());}
        } key;
        if(RAND_priv_bytes(key.bytes.data(),key.bytes.size())!=1)
            throw Error("Cannot generate a temporary Fast noise key");
        return Serpent256(key.bytes);
    }
    Serpent256 cipher_;
    std::stop_token finish_;
    std::optional<std::uint64_t> loopback_limit_;
    std::uint64_t retention_limit_;
    std::uint64_t bytes_=0;
    std::array<std::uint8_t,16> counter_{},block_{};
    std::size_t offset_=block_.size();
    std::optional<SourceDigest> digest_;
    Bytes retained_;
};
SourceReader checked_file_source(const std::filesystem::path& path,std::uint64_t quota) {
    std::error_code error;
    const auto size=std::filesystem::file_size(path,error);
    if(error||!std::filesystem::is_regular_file(path))throw Error("Fast source must be a readable regular file");
    if(size>quota)throw Error("Fast source exceeds local storage quota");
    return file_source(path);
}
std::uint32_t fsk_audio_rate_floor(const Profile& profile) {
    if(fsk::parallel::uses_bank(profile))return fsk::parallel::audio_rate;
    const auto floor=std::max(fsk_public_minimum_hardware_rate,profile.fsk_minimum_hardware_rate);
    if(floor>192000)throw Error("Fast FSK native capture rate hint exceeds the supported 192000 Hz maximum");
    return floor;
}
void check_settings(const Settings& s) {
    if(s.shared_playback&&(!s.exclusive||s.device!="default"))
        throw Error("Shared Fast output with exclusive input requires System default");
    if(s.key&&s.amateur_key)throw Error("Fast confidentiality keys and AMATEUR authentication keys are separate modes");
    if(s.key&&!s.key->has_private_confidentiality())
        throw Error("Fast file confidentiality requires a private non-AMATEUR keyfile");
    if(s.private_signing_key&&(!s.key||!s.private_signing_key->can_sign()))
        throw Error("Fast private source authentication requires a confidential keyring with its signing secret");
    if(s.receive_epoch&&!*s.receive_epoch)throw Error("Fast replay epoch must be nonzero");
    if(s.receive_time&&(s.receive_epoch||s.simulation))
        throw Error("Receive time requires live audio with automatic waveform acquisition");
#ifdef _WIN32
    if(s.receive_time&&(!s.exclusive||!audio::exclusive_supported()))
        throw Error("Receive time on Windows requires WASAPI Exclusive audio on the system default input");
#endif
    if(s.simulation_decode_threads&&(!s.simulation||!*s.simulation_decode_threads))
        throw Error("Fast simulation decode thread limit requires simulation and a positive value");
    if(s.simulation_file_max_bytes&&(!s.simulation||*s.simulation_file_max_bytes>s.quota_bytes))
        throw Error("Fast simulation file size limit requires simulation and must fit the local storage quota");
    if(uses_cable_apsk(s.profile)&&!s.expected_snr_db)
        throw Error("Fast cable APSK requires an Expected SNR declaration in 17.45 kHz");
    if(s.expected_snr_db) {
        const auto assumptions=s.receiver_assumptions.value_or(s.simulation?channel_assumptions(*s.simulation):ChannelAssumptions{});
        validate_fast_expected_snr(s.profile,*s.expected_snr_db,assumptions);
    }
    if(s.profile.modulation==ModulationFamily::fsk)(void)fsk_audio_rate_floor(s.profile);
    if(s.simulation)(void)receiver_assumptions_for_effects(s.profile,*s.simulation,s.receiver_assumptions);
    else {
        validate_receiver_assumptions(s.profile,s.receiver_assumptions.value_or(ChannelAssumptions{}));
        audio::Options options;
        options.transmit_gain=s.transmit_gain;
        options.exclusive=s.exclusive;
        options.maximum_hardware_rate=s.maximum_hardware_rate;
        audio::validate_options(options);
        if(s.device.empty())throw Error("Select a fast audio device");
    }
    if(s.quota_bytes<65536||s.quota_bytes>256ULL*1024*1024)
        throw Error("Fast storage quota must be 64 KiB..256 MiB");
}
void check_format(const Settings& s,const audio::StreamFormat& f,bool native_capture=false) {
    const auto high=occupied_upper_hz(s.profile);
    if(high>f.usable_passband_hz)throw Error("Fast waveform exceeds this audio device's usable passband");
    if(native_capture&&fsk::parallel::uses_bank(s.profile)&&f.hardware_rate!=fsk::parallel::audio_rate)
        throw Error("Fast 125 Hz binary FSK requires native 48 kHz capture");
    if(s.profile.modulation==ModulationFamily::fsk) {
        const auto floor=fsk_audio_rate_floor(s.profile);
        const auto rates=audio::detail::rate_candidates(s.profile.sample_rate,floor);
        const bool rate_ok=std::ranges::find(rates,f.hardware_rate)!=rates.end()&&
            (!native_capture||f.hardware_rate<=192000);
        if(!rate_ok || (native_capture?(f.logical_rate!=f.hardware_rate):(f.logical_rate!=s.profile.sample_rate)))
            throw Error("Fast FSK audio endpoint format is unavailable under the 44100 Hz public minimum and qualified input-filter requirement");
    }
}
std::optional<double> idle_noise_target_dbfs(Channel channel) {
    // Representative quiet PCM levels are roughly −80 dBFS on the measured
    // cable and −60 dBFS in the acoustic checks. Allow 26 dB above them.
    switch(channel) {
    case Channel::wire:return -54.;
    case Channel::acoustic:
    case Channel::acoustic_short:return -34.;
    default:return {};
    }
}
Receiver make_receiver(const Settings& settings,StreamDecoder& decoder,Telemetry& telemetry,std::stop_token stop,
                       std::optional<NativeReceiverInput> native_input={},std::optional<std::uint64_t> epoch={},
                       std::shared_ptr<const std::atomic<double>> capture_clock={},bool preamble_gain_feedback=false,
                       double satellite_if_radius_hz=0.) {
    const SymbolObserver measure_symbol=[&telemetry](std::complex<float> symbol) noexcept {
        telemetry.record_symbol(symbol);
    };
    const bool fsk=settings.profile.modulation==ModulationFamily::fsk;
    return Receiver(settings.profile,[&decoder](std::span<const float> interval,bool feedback) {
            return decoder.push_interval(interval,feedback);
        },fsk?SymbolObserver{}:measure_symbol,
        [&telemetry](std::complex<float> input) noexcept {telemetry.record_input(input);},stop,settings.receiver_assumptions,
        std::move(native_input),ReceiverInputModel::unknown,
        {settings.key,epoch,std::move(capture_clock),{},settings.mark_tape},
        [&telemetry](std::complex<float> point) noexcept {telemetry.record_preamble(point);},
        fsk?measure_symbol:SymbolObserver{},preamble_gain_feedback,satellite_if_radius_hz);
}
std::string first_cycle_timing_diagnostic(const fsk::Receiver& receiver,const Settings& settings,bool native_audio) {
    const auto timing=receiver.quiet_progress();
    if(receiver.active_training()) {
        std::string message="Positive FSK pilots observed "+std::to_string(timing.sync_present)+" of "+
            std::to_string(timing.groups)+".";
        if(native_audio)message+=" Native input "+std::to_string(receiver.input_sample_rate())+" Hz.";
        return message;
    }
    const auto erased=timing.stale_timing+timing.history_lost_groups;
    if(!erased)return {};
    std::ostringstream message;
    message.imbue(std::locale::classic());
    message<<"FSK timing erased "<<erased<<" groups while receiving the first coding cycle ("
        <<timing.timing_conflicts<<" timing conflicts). Timing uncertainty "<<std::fixed<<std::setprecision(3);
    if(std::isfinite(timing.timing_uncertainty_seconds))message<<timing.timing_uncertainty_seconds*1000.<<" ms";
    else message<<"unknown";
    message<<" with a "<<timing.timing_budget_seconds*1000.<<" ms budget";
    if(!timing.timing_reference_qualified)message<<" and an unqualified timing reference";
    message<<".";
    if(native_audio)message<<" Native input "<<receiver.input_sample_rate()<<" Hz.";
    if(const auto& declared=settings.receiver_assumptions;declared&&(declared->delay_ms>0.||declared->doppler_hz>0.)) {
        message<<std::defaultfloat<<" Declared delay support "<<declared->delay_ms<<" ms, Doppler width "
            <<declared->doppler_hz<<" Hz.";
    }
    return message.str();
}
std::string_view cable_failure(detail::CableEnd end) noexcept {
    switch(end) {
    case detail::CableEnd::capture_eof:return "capture ended before reception completed";
    case detail::CableEnd::capture_timeout:return "audio input supplied no usable capture before the startup limit";
    case detail::CableEnd::playback_eof:return "playback ended before supplying the selected source";
    case detail::CableEnd::no_completion:return "receiver did not establish completion during post-playback observation";
    case detail::CableEnd::audio_limit:return "source-derived audio limit reached";
    case detail::CableEnd::wall_limit:return "source-derived time limit reached";
    case detail::CableEnd::cancelled:return "cancelled";
    default:return "the receiver did not establish completion";
    }
}
}
bool detail::received_text_matches(const ReceivedFile& file,std::string_view text) {
    // The native decoder interprets an attachment prefix in raw source bytes,
    // even when those bytes came from the Console. Compare that prefix too.
    if(file.is_attachment()) {
        if(text.size()<file.size())return false;
        const auto length=text.size()-file.size();
        if(!file.matches_attachment_prefix(text.substr(0,length)))return false;
        text.remove_prefix(length);
    }
    return std::ranges::equal(std::as_bytes(file.bytes()),std::as_bytes(std::span(text)));
}
LoopbackBudget loopback_budget(const Profile& p,const SimulationSettings& effects,const TransmitEstimate& estimate,bool mark_tape) {
    auto effective_profile=p;
    const auto assumptions=channel_assumptions(effects);
    if(requires_extended_training(assumptions)||detail::selective_am_active(effects))
        effective_profile.extended_training=true;
    validate(effective_profile,effects,ChannelPurpose::live_playback);
    const auto preroll=detail::cable_capture_preroll(effective_profile.sample_rate);
    auto source_samples=estimate.samples;
    if(effective_profile.extended_training!=p.extended_training) {
        const auto extended_waveform=transmission_samples(effective_profile,estimate.intervals)+
            (mark_tape?tape_mark_samples(effective_profile):0);
        const auto extended_quiet=end_silence_samples(effective_profile);
        if(extended_waveform>std::numeric_limits<std::uint64_t>::max()-extended_quiet)
            throw Error("Fast loopback extended-training estimate overflow");
        const auto extended_estimate=extended_waveform+extended_quiet;
        source_samples=std::max(source_samples,extended_estimate);
    }
    const auto seconds=static_cast<double>(source_samples)/effective_profile.sample_rate;
    const auto requested=receiver_assumption_bounds(effective_profile,assumptions).requested;
    const auto clock=requested.clock_ppm*1e-6L;
    if(!(clock>=0.&&clock<1.))throw Error("Invalid Fast loopback clock bound");
    const auto selective_tail=detail::selective_am_active(effects)?
        detail::selective_am_tail_samples(effective_profile.sample_rate*(1.+static_cast<double>(clock)),
            detail::selective_am_spacing_hz(effective_profile)):0;
    const auto hard_limit=std::uint64_t{max_loopback_audio_seconds}*effective_profile.sample_rate;
    const auto too_long=[fsk=p.modulation==ModulationFamily::fsk] {
        throw Error(std::string("The selected Fast ")+(fsk?"FSK ":"")+"source and profile exceed the 1200-second loopback audio limit");
    };
    if(source_samples>hard_limit)too_long();
    const auto quiet=end_silence_samples(effective_profile);
    if(source_samples<quiet)throw Error("Invalid local Fast source estimate");
    // Match the native channel's finite support, without rendering samples.
    // The estimate includes the nominal drain. Scale only its waveform.
    const auto resampling_band=detail::wire_resampling_band(effective_profile);
    const auto minimum_audio_rate=resampling_band==audio::ResamplingBand::wide_audio?
        detail::wide_cable_minimum_audio_rate:0U;
    const auto padding=effects.baseband_ppm>0.?
        std::ceil(audio::Resampler::source_support_seconds(effective_profile.sample_rate,
            effective_profile.sample_rate,true,resampling_band)*effective_profile.sample_rate)+1.:0.;
    const auto channel_tail=(effects.delay_ms>0.?std::ceil(requested.delay_ms*.001L*effective_profile.sample_rate)+3.:0.)+
        selective_tail;
    const auto waveform=std::ceil((source_samples-quiet+padding)/(1.-clock));
    // Keep the minimum transport drain for a valid terminal. Fallback uses
    // remaining capacity up to the existing deadline and audio hard limit.
    const auto source_and_transport=waveform+channel_tail+quiet+preroll+5ULL*effective_profile.sample_rate+
        audio::native_roundtrip_filter_halo_samples(effective_profile.sample_rate,minimum_audio_rate,resampling_band);
    if(!std::isfinite(source_and_transport)||source_and_transport+2ULL*effective_profile.sample_rate>hard_limit)
        too_long();
    const auto samples=std::min<long double>(hard_limit,
        source_and_transport+detail::cable_completion_grace_samples(effective_profile));
    const auto audio_limit=static_cast<std::uint64_t>(std::ceil(samples));
    const auto wall=std::min(1200.,std::ceil(20.+1.25*static_cast<double>(audio_limit)/effective_profile.sample_rate));
    return {audio_limit,wall,seconds};
}
struct Session::Impl {
    mutable execution::Mutex mutex;
    audio::CaptureObserver capture_observer;
    Settings settings;
    Snapshot current;
    execution::Task worker;
    std::stop_source finish_noise;
    bool closing=false;
    Clock::time_point started{};

    ~Impl() {worker.request_stop();if(worker.joinable())worker.join();}
    template<class F> void update(F action) {
        std::lock_guard lock(mutex);action(current);
        current.elapsed_seconds=std::chrono::duration<double>(Clock::now()-started).count();
        current.goodput_bps=current.elapsed_seconds>0?8.0*static_cast<double>(current.source_bytes)/current.elapsed_seconds:0;
        ++current.revision;
    }
    void publish_capture(detail::CaptureTelemetry& capture_display) {
        if(auto diagnostics=capture_display.publish())
            update([&](auto& out){out.diagnostics=std::move(diagnostics);});
    }
    void publish_capture_gain(detail::CaptureGainFeedback& feedback,const std::atomic<bool>* closing=nullptr) {
        const auto gain=feedback.check();
        update([&](auto& out) {
            if(closing&&closing->load())return;
            out.capture_gain_active=gain.has_value();
            if(gain)out.capture_gain_db=gain;
            out.capture_gain_start_db=feedback.initial_db();
            out.capture_gain_adjustments=feedback.adjustments();
            out.capture_gain_trial_status=feedback.trial_status();
            out.capture_preamble_gain_trial_status=feedback.preamble_trial_status();
            out.capture_gain_startup_status=feedback.startup_status();
            out.capture_gain_review=feedback.review();
        });
    }
    static void record_decode_metrics(Snapshot& out,const DecodeSnapshot& coding) {
        out.intervals=coding.intervals;out.authenticated_groups=coding.authenticated_groups;
        out.checksum_groups=coding.checksum_groups;
        out.corrected_bytes=coding.corrected_bytes;out.erased_bytes=coding.erased_bytes;
        out.ldpc_frames=coding.ldpc_frames;out.ldpc_failed_frames=coding.ldpc_failed_frames;
        out.ldpc_iterations=coding.ldpc_iterations;out.ldpc_changed_bits=coding.ldpc_changed_bits;
        out.decoding_stopped=coding.decoding_stopped;out.coding_cycles=coding.coding_cycles;
        out.failed_cycles=coding.failed_cycles;out.verified_bytes=coding.verified_bytes;
    }
    void observe_receive(const Settings& s,std::span<const float> samples, const Receiver& receiver,
                         const StreamDecoder& decoder, Telemetry& telemetry,
                         const SimulationReport* simulation = nullptr, std::uint64_t estimated_samples = 0,
                         detail::CaptureTelemetry* capture_display = nullptr,
                         detail::CaptureGainFeedback* capture_gain = nullptr) {
        const auto dsp=receiver.progress();const auto coding=decoder.snapshot();
        if(capture_gain)capture_gain->record_receiver(samples.size(),dsp,coding,samples);
        telemetry.record_opening(dsp.opening);
        std::shared_ptr<const Diagnostics> diagnostics;
        if(capture_display)capture_display->record_receiver(telemetry,samples.size(),dsp.acquired,dsp.last_present_signal);
        else {
            telemetry.record_samples(samples);
            diagnostics=telemetry.publish(dsp.acquired);
        }
        update([&](auto& out) {
            if(diagnostics)out.diagnostics=diagnostics;
            if(s.satellite_if&&capture_display)out.captured_samples+=samples.size();
            out.receiver_acquired=out.receiver_acquired||dsp.acquired;
            if(!out.decoding_stopped&&coding.decoding_stopped&&coding.coding_cycles==1)
                if(const auto* fsk=detail::ReceiverDiagnostics::fsk(receiver))
                    out.timing_diagnostic=first_cycle_timing_diagnostic(*fsk,s,capture_display!=nullptr);
            record_decode_metrics(out,coding);
            out.evm=dsp.evm;out.carrier_error_hz=dsp.carrier_error_hz;out.clock_error_ppm=dsp.clock_error_ppm;
            auto status=coding.decoding_stopped?"File decoding stopped: "+coding.status:
                coding.failed_cycles?"Receiving fast stream with missing data; continuing decoding":
                dsp.acquired?"Receiving fast stream; content pending":
                dsp.opening.stage!=OpeningStage::searching?std::string(opening_status(dsp.opening.stage)):
                "Listening for Fast modem training";
            if(!out.timing_diagnostic.empty())status+=". "+out.timing_diagnostic;
            out.status=out.loopback_test?"Loopback test · "+status:simulation?"Simulation · "+status:status;
            out.receiver_backend=receiver.backend_name();
            if(simulation) {
                out.simulation=*simulation;
                if(estimated_samples&&!out.loopback_test)
                    out.transmit_fraction=std::min(.999,static_cast<double>(simulation->output_samples)/estimated_samples);
            }
        });
    }
    void finish_receive(std::stop_token stop, Receiver& receiver, StreamDecoder& decoder,
                        std::string_view simulation_completion_error = {},
                        const detail::ReceiveTimeCapture* capture_time=nullptr,
                        const Settings* time_settings=nullptr) {
        receiver.finish();
        const auto failure=simulation_completion_error.empty()?receiver.progress().failure:simulation_completion_error;
        const bool end=!stop.stop_requested()&&receiver.progress().physical_complete&&failure.empty();
        decoder.finish(end);
        const auto result=decoder.snapshot();
        update([&](auto& out) {
            out.physical_complete=end;out.complete=result.complete;out.source_bytes=result.source_bytes;
            out.receiver_backend=receiver.backend_name();
            out.physical_completion_input_tick=end?receiver.physical_completion_input_tick():std::nullopt;
            if(end&&result.complete)out.marked_tape_epoch=receiver.progress().marked_tape_epoch;
            out.encrypted=result.encrypted;out.authenticated=result.authenticated;
            record_decode_metrics(out,result);
            out.file=decoder.result();out.status=result.status;
            if(capture_time&&time_settings&&end)
                detail::evaluate_receive_time(out,decoder,receiver.progress(),*capture_time,
                    receiver.input_sample_rate(),*time_settings);
            if(result.decoding_stopped&&!out.timing_diagnostic.empty())
                out.status+=". "+out.timing_diagnostic;
            if(!failure.empty()&&!stop.stop_requested())out.status=failure;
            if(out.simulated) {
                out.status="Simulation · "+out.status;
                if(!stop.stop_requested())out.transmit_fraction=1;
            }
            if((end||out.simulated||!failure.empty())&&!result.complete&&!stop.stop_requested())out.error=out.status;
        });
    }
    void receive(std::stop_token stop,const Settings& s,std::uint64_t stream_id) {
        StreamDecoder decoder(s.profile,s.key,s.quota_bytes,SourceEncoding::xz,s.source_signing_key(),s.shellcode_mode);
        std::unique_ptr<Telemetry> telemetry;
        std::unique_ptr<detail::CaptureTelemetry> capture_display;
        std::unique_ptr<detail::CaptureGainFeedback> capture_gain;
        std::unique_ptr<Receiver> receiver;
        std::shared_ptr<detail::ReceivePcmQueue> queue;
        const auto capture_clock=std::make_shared<std::atomic<double>>(0.);
        detail::ReceiveTimeCapture capture_time;
        std::atomic<double> capture_origin{};
        detail::CaptureClockAnchor capture_anchor;
        std::uint32_t capture_rate=0;
        std::atomic<bool> capture_callback_may_block=false;
        execution::Mutex setup_mutex;
        execution::StopCondition setup_ready;
        bool capture_finished=false;
        std::string setup_error;
        execution::Task capture([&](std::stop_token capture_stop) {
            const auto observe_capture=capture_observer.stream();
            struct EndObservation {
                const decltype(observe_capture)& observe;
                ~EndObservation(){observe({},0);}
            } end_observation{observe_capture};
            std::uint32_t native_rate=0;
            try {
                audio::Options options;
                options.transmit_gain=s.transmit_gain;
                options.capture_channels=audio::output_channels(s.mono,s.channel_mode);
                options.exclusive=s.exclusive;
                options.maximum_hardware_rate=s.maximum_hardware_rate;
                std::optional<detail::SatelliteIfCapture> wide;
                std::optional<audio::TimePrediction> stamp;
                std::uint64_t submitted=0;
                if(s.satellite_if)wide.emplace(s.profile);
                if(s.receive_time||wide) {
                    options.request_capture_timing=true;
                    options.capture_timing=[&](const audio::TimePrediction& value) {
                        if(wide)stamp=value;
                        else capture_time.stamp(value);
                    };
                }
                if(s.exclusive) {
                    options.request_capture_gain=true;
                }
                options.capture_monitor=[&](std::span<const float> samples,std::uint32_t hardware_rate) {
                    if(capture_gain)capture_gain->record_input(samples,hardware_rate);
                    if(!wide)observe_capture(samples,hardware_rate);
                };
                options.resampling_band=detail::wire_resampling_band(s.profile);
                if(options.resampling_band==audio::ResamplingBand::wide_audio)
                    options.minimum_hardware_rate=detail::wide_cable_minimum_audio_rate;
                const bool native=s.profile.modulation==ModulationFamily::fsk;
                if(native) {
                    options.minimum_hardware_rate=fsk_audio_rate_floor(s.profile);
                    const auto ceiling=fsk::parallel::uses_bank(s.profile)?fsk::parallel::audio_rate:192000U;
                    if(!options.maximum_hardware_rate||options.maximum_hardware_rate>ceiling)
                        options.maximum_hardware_rate=ceiling;
                    options.capture_rate_mode=audio::CaptureRateMode::native;
                }
                if(wide) {
                    if(options.minimum_hardware_rate>48000||
                       (options.maximum_hardware_rate&&options.maximum_hardware_rate<48000))
                        throw Error("Fast satellite IF requires a 48 kHz device");
                    options.resampling_band=audio::ResamplingBand::wide_audio;
                    options.minimum_hardware_rate=options.maximum_hardware_rate=48000;
                }
                options.capture_discontinuity=[&] {
                    observe_capture({},wide?8000:native_rate);
                    constexpr auto reason="Fast capture discontinuity: missing sample time; transfer incomplete";
                    if(queue)queue->close(reason);
                    throw Error(reason);
                };
                const auto enqueue=[&](std::span<const float> samples) {
                    capture_display->record_pcm(samples);
                    if(capture_gain)capture_gain->record_queued(samples.size());
                    return capture_callback_may_block.load(std::memory_order_acquire)?
                        queue->push_wait(samples,capture_stop):queue->push(samples);
                };
                audio::capture(s.profile.sample_rate,s.device,[&](std::span<const float> samples) {
                    if(capture_stop.stop_requested() || stop.stop_requested())return false;
                    if(!queue)return false;
                    if(wide) {
                        const auto date=std::exchange(stamp,std::nullopt);
                        return wide->push(samples,detail::waveform_clock_seconds(),date,s.satellite_if,
                            observe_capture,[&](std::span<const float> block,double first,double dt,bool dated) {
                                if(s.receive_time) {
                                    if(dated) {
                                        auto timing=*date;
                                        timing.utc_seconds=first;
                                        capture_time.stamp(timing);
                                    }
                                    capture_time.pcm(block.size());
                                }
                                capture_origin.store(first-submitted*dt,std::memory_order_release);
                                submitted+=block.size();
                                return enqueue(block);
                            });
                    }
                    if(!samples.empty()) {
                        if(s.receive_time)capture_time.pcm(samples.size());
                        const auto steady_seconds=std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
                        capture_origin.store(capture_anchor.observe(samples.size(),capture_rate,
                            detail::waveform_clock_seconds(),steady_seconds),std::memory_order_release);
                    }
                    return enqueue(samples);
                },capture_stop,[&](const auto& format) {
                    try {
                        if(receiver||capture_finished)
                            throw Error("Fast audio provider reported capture format more than once");
                        if(wide&&(format.logical_rate!=48000||format.hardware_rate!=48000||
                                  !(format.usable_passband_hz>=19500.)||!(s.satellite_if_radius_hz>0.)))
                            throw Error("Fast satellite IF requires 48 kHz input usable through 19.5 kHz");
                        check_format(s,format,native);
                        if(native&&
                           (format.capture_transport.kind!=audio::CaptureTransportKind::fixed_nominal_audio||
                            format.capture_transport.raw_rate!=format.hardware_rate||
                            format.capture_transport.logical_rate!=format.hardware_rate||
                            format.capture_transport.raw_zero!=0||format.capture_transport.logical_zero!=0))
                            throw Error("Fast FSK capture requires qualified native-rate fixed input filtering");
                        auto input_profile=s.profile;
                        input_profile.sample_rate=format.logical_rate;
                        auto prepared_telemetry=std::make_unique<Telemetry>(input_profile,false,stream_id);
                        auto prepared_display=std::make_unique<detail::CaptureTelemetry>(input_profile,stream_id);
                        std::optional<NativeReceiverInput> native_input;
                        if(native)native_input=NativeReceiverInput{format.capture_transport};
                        const bool tune_capture=s.exclusive&&!format.capture_gain.expired();
                        auto prepared_receiver=std::make_unique<Receiver>(make_receiver(s,decoder,*prepared_telemetry,stop,
                            std::move(native_input),s.receive_epoch,capture_clock,
                            tune_capture&&format.capture_gain_buffer_seconds.has_value(),
                            wide?s.satellite_if_radius_hz:0.));
                        auto prepared_queue=std::make_shared<detail::ReceivePcmQueue>(detail::receive_pcm_capacity(input_profile));
                        auto prepared_gain=tune_capture?
                            std::make_unique<detail::CaptureGainFeedback>(format.capture_gain,format.logical_rate,
                                s.profile.modulation==ModulationFamily::qam,
                                detail::uses_dense_cable_qam(s.profile)?.40:.75,
                                idle_noise_target_dbfs(s.profile.channel),format.capture_gain_buffer_seconds,
                                s.profile.ofdm_long_delay):nullptr;
                        capture_callback_may_block.store(format.capture_callback_may_block,std::memory_order_release);
                        {
                            std::lock_guard lock(setup_mutex);
                            telemetry=std::move(prepared_telemetry);
                            capture_display=std::move(prepared_display);
                            receiver=std::move(prepared_receiver);
                            capture_rate=format.logical_rate;
                            capture_gain=std::move(prepared_gain);
                            queue=std::move(prepared_queue);
                        }
                        update([&](auto& out) {
                            out.receiver_backend=receiver->backend_name();
                            out.capture_queue_capacity_samples=queue->capacity();
                            out.capture_queue_workspace_bytes=queue->workspace_bytes();
                            out.capture_sample_rate=format.logical_rate;
                            out.satellite_if_radius_hz=wide?s.satellite_if_radius_hz:0.;
                            out.capture_hardware_sample_rate=format.hardware_rate;
                        });
                        native_rate=format.hardware_rate;
                        observe_capture({},wide?8000:native_rate);
                        setup_ready.notify_all();
                    } catch(const std::exception& error) {
                        if(queue)queue->close(error.what());
                        throw;
                    }
                },std::move(options));
            } catch(const std::exception& e) {
                if(queue&&!detail::expected_audio_cancellation(e,capture_stop))queue->close(e.what());
                else if(!queue&&!detail::expected_audio_cancellation(e,capture_stop))setup_error=e.what();
            }
            if(queue)queue->close();
            {
                std::lock_guard lock(setup_mutex);
                capture_finished=true;
            }
            setup_ready.notify_all();
        });
        std::stop_callback cancel_capture(stop,[&]{capture.request_stop();setup_ready.notify_all();});
        {
            std::unique_lock lock(setup_mutex);
            setup_ready.wait(lock,stop,[&]{return receiver||capture_finished;});
        }
        if(!receiver) {
            capture.request_stop();capture.join();
            if(!stop.stop_requested())throw Error(setup_error.empty()?"Fast audio capture ended before a usable format was available":setup_error);
            return;
        }
        execution::Task display([&](std::stop_token display_stop) {
            execution::Mutex wait_mutex;
            execution::StopCondition condition;
            std::unique_lock lock(wait_mutex);
            while(!display_stop.stop_requested()) {
                publish_capture(*capture_display);
                if(capture_gain)publish_capture_gain(*capture_gain);
                condition.wait_for(lock,display_stop,std::chrono::milliseconds(100),[]{return false;});
            }
        });
        std::array<float,4096> block{};
        std::uint64_t received_samples=0;
        while(!stop.stop_requested()) {
            execution::checkpoint();
            const auto count=queue->pop(block,stop);
            if(!count)break;
            const auto samples=std::span<const float>(block).first(count);
            received_samples+=count;
            capture_clock->store(capture_origin.load(std::memory_order_acquire)+
                static_cast<double>(received_samples)/capture_rate,std::memory_order_relaxed);
            const auto consumed=receiver->consume(samples);
            if(const auto& timing=receiver->progress().waveform_timing;s.receive_time&&timing)
                capture_time.retain_origin(*timing);
            observe_receive(s,samples.first(consumed),*receiver,decoder,*telemetry,nullptr,0,
                capture_display.get(),capture_gain.get());
            if(receiver->progress().physical_complete||!receiver->progress().failure.empty())break;
        }
        display.request_stop();
        capture.request_stop();capture.join();display.join();
        publish_capture(*capture_display);
        const auto captured=queue->status();
        update([&](auto& out){out.peak_capture_backlog_samples=captured.peak_samples;});
        if(!stop.stop_requested()) {
            if(captured.overflow)throw Error("Fast capture overrun: missing sample time; transfer incomplete");
            if(!captured.error.empty())throw Error(captured.error);
        }
        finish_receive(stop,*receiver,decoder,{},&capture_time,s.receive_time?&s:nullptr);
    }
    void simulate(std::stop_token stop, const Settings& s, Transmitter& transmitter,
                  Telemetry& telemetry, const TransmitEstimate& estimate) {
        StreamDecoder decoder(s.profile,s.key,s.quota_bytes,SourceEncoding::xz,s.source_signing_key(),s.shellcode_mode,
            s.simulation_decode_threads);
        const auto epoch=s.mark_tape?std::nullopt:std::optional{transmitter.waveform_epoch()};
        auto receiver=make_receiver(s,decoder,telemetry,stop,{},epoch);
        const auto preroll=fsk::parallel::uses_bank(s.profile)?detail::cable_capture_preroll(s.profile.sample_rate):0U;
        auto preroll_remaining=preroll;
        const auto data_end=simulation_source_data_end_sample(s.profile,estimate.intervals)+preroll+
            (s.mark_tape?tape_mark_samples(s.profile):0);
        SimulationChannel channel(s.profile,*s.simulation,[&](std::span<std::complex<float>> output) {
            if(stop.stop_requested())return std::size_t{0};
            if(preroll_remaining) {
                const auto count=std::min<std::size_t>(output.size(),preroll_remaining);
                std::ranges::fill(output.first(count),std::complex<float>{});
                preroll_remaining-=static_cast<std::uint32_t>(count);
                return count;
            }
            return transmitter.read_analytic(output);
        },ChannelPurpose::receiver_simulation,data_end);
        update([&](auto& out) {
            out.waveform_epoch=transmitter.waveform_epoch();
            out.simulation=channel.report();
        });
        std::array<float,1024> block{};
        bool early_completion=false;
        bool reserved_observation=false;
        while(!stop.stop_requested()) {
            execution::checkpoint();
            const auto count=channel.read(block);
            if(!count||stop.stop_requested())break;
            const auto samples=std::span<const float>(block).first(count);
            const auto consumed=receiver.consume(samples);
            observe_receive(s,samples.first(consumed),receiver,decoder,telemetry,&channel.report(),estimate.samples+preroll);
            if(!receiver.progress().failure.empty())break;
            if(receiver.progress().physical_complete) {
                // The receiver decides completion. The known local source
                // rejects a result that predates the final DATA support.
                const auto end=receiver.physical_completion_input_tick();
                const auto first=simulation_completion_guard_sample(s.profile,channel.report());
                early_completion=!end||!first||*end<*first||*end>channel.report().output_samples-count+consumed;
                break;
            }
            if(!reserved_observation&&channel.report().quiet_start_sample&&receiver.progress().acquired) {
                channel.reserve_quiet_observation(detail::cable_completion_grace_samples(s.profile));
                reserved_observation=true;
            }
        }
        finish_receive(stop,receiver,decoder,early_completion?
            "Receiver completion fell outside the observed simulated DATA boundary":"");
    }
    StreamEncoder noise_encoder(const Settings& s,NoiseSource& source,std::stop_token stop,
                                std::optional<WaveformTimeAnchor> anchor={}) {
        SourceReader raw=[this,&source](std::span<std::uint8_t> output) {
            const auto count=source.read(output);
            if(!count)update([](auto& out){out.finishing_noise=true;});
            return count;
        };
        raw=attachment::source(std::move(raw),generated_filename,std::numeric_limits<std::uint64_t>::max());
        auto encoded=live_xz_source(std::move(raw),generated_chunk_bytes(s),stop);
        return StreamEncoder::stream_xz(s.profile,s.key,std::move(encoded),[&source]{return source.description();},
            s.source_signing_key(),s.mark_tape,std::move(anchor));
    }
    void loopback(std::stop_token stop,const Settings& s,const SimulationSettings& effects,std::uint64_t stream_id,
                  const std::filesystem::path& path,const std::optional<std::string>& text,
                  const std::optional<LoopbackBudget>& requested_budget,std::optional<std::stop_token> noise) {
        const bool fsk=s.profile.modulation==ModulationFamily::fsk;
        const auto operation_start=started;
        const auto hard_wall_seconds=1200;
        const auto requested_wall=requested_budget?
            std::min(static_cast<double>(hard_wall_seconds),requested_budget->wall_limit_seconds):hard_wall_seconds;
        auto preparation_deadline=operation_start+
            std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(requested_wall));
        if(requested_budget&&requested_budget->deadline!=Clock::time_point{})
            preparation_deadline=std::min(preparation_deadline,requested_budget->deadline);
        const auto preparation_wall=std::chrono::duration<double>(preparation_deadline-operation_start).count();
        if(Clock::now()>=preparation_deadline)
            throw Error("The Fast loopback preflight budget expired before source preparation");
        std::stop_source receiver_stop;
        std::stop_callback cancel_receiver(stop,[&]{receiver_stop.request_stop();});
        const auto token=receiver_stop.get_token();
        // Preparation and receiver construction precede the audio watchdog.
        // Cover them with the same transaction deadline and cancellation token.
        const auto start_preparation_guard=[&](Clock::time_point limit) {
            return execution::Task([&,limit](std::stop_token guard_stop) {
                execution::Mutex wait_mutex;execution::StopCondition condition;
                std::unique_lock lock(wait_mutex);
                while(!guard_stop.stop_requested()&&Clock::now()<limit) {
                    condition.wait_until(lock,guard_stop,std::min(limit,Clock::now()+std::chrono::milliseconds(100)),[]{return false;});
                    if(!guard_stop.stop_requested())update([](auto&){});
                }
                if(!guard_stop.stop_requested())receiver_stop.request_stop();
            });
        };
        auto preparation_guard=start_preparation_guard(preparation_deadline);
        std::string filename;
        SourceHash expected_hash{};
        PreparedXzSource input;
        if(text) input=prepare_xz_text(*text,s.quota_bytes,token);
        else if(!noise) {
            filename=attachment::filename_from_path(path);
            auto source=checked_file_source(path,s.quota_bytes);
            SourceDigest digest;
            input=prepare_xz_attachment([&](std::span<std::uint8_t> output) {
                if(Clock::now()>=preparation_deadline)
                    throw Error(std::to_string(static_cast<unsigned>(preparation_wall))+"-second loopback test time limit reached during source preparation");
                const auto count=source(output);
                digest.append(output.first(count));
                return count;
            },filename,s.quota_bytes,token);
            expected_hash=digest.finish();
        }
        if(!noise&&(text?text->empty():!input.source_bytes))throw Error("Choose nonempty Fast loopback test text or file content");
        const auto source=input.source_description();
        TransmitEstimate estimate;
        LoopbackBudget budget;
        std::optional<NoiseSource> filler;
        if(noise) {
            // The existing hard cable-test deadline also covers a graceful
            // source ending, worst-case signature suffix and receive tail.
            const auto prefix_bytes=attachment::prefix(generated_filename).size();
            const auto budget_for=[&](std::uint64_t bytes) {
                const auto encoded=live_xz_size_bound(bytes+prefix_bytes,generated_chunk_bytes(s));
                const auto upper=estimate_transmission_upper_bound(s.profile,s.key.has_value(),encoded,
                    s.amateur_key.has_value(),s.mark_tape,{bytes,true});
                return loopback_budget(s.profile,effects,upper,s.mark_tape);
            };
            budget=budget_for(0);
            // Each physical interval occupies at least one sample and can
            // contribute no more source bits than its fixed width.
            std::uint64_t low=0,high=std::uint64_t{max_loopback_audio_seconds}*s.profile.sample_rate*
                physical_interval_bits/8;
            while(low<high) {
                const auto middle=low+(high-low+1)/2;
                try {budget=budget_for(middle);low=middle;}
                catch(const Error&) {high=middle-1;}
            }
            if(!low)throw Error("No Fast noise payload fits the local loopback budget");
            filler.emplace(*noise,s,low);
        } else {
            estimate=estimate_transmission(s.profile,s.key.has_value(),input.encoded.size(),
                s.amateur_key.has_value(),s.mark_tape,source);
            budget=loopback_budget(s.profile,effects,estimate,s.mark_tape);
        }
        if(requested_budget) {
            if(budget.audio_limit_samples>requested_budget->audio_limit_samples)
                throw Error("The selected Fast source exceeds its preflight loopback audio budget");
            budget.audio_limit_samples=std::min(budget.audio_limit_samples,requested_budget->audio_limit_samples);
            budget.wall_limit_seconds=std::min(budget.wall_limit_seconds,requested_budget->wall_limit_seconds);
        }
        const auto audio_limit=budget.audio_limit_samples;
        auto deadline=operation_start+
            std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(budget.wall_limit_seconds));
        if(requested_budget&&requested_budget->deadline!=Clock::time_point{})
            deadline=std::min(deadline,requested_budget->deadline);
        budget.wall_limit_seconds=std::chrono::duration<double>(deadline-operation_start).count();
        update([&](auto& out) {
            out.loopback_audio_limit_seconds=static_cast<double>(audio_limit)/s.profile.sample_rate;
            out.loopback_wall_limit_seconds=budget.wall_limit_seconds;
        });
        preparation_guard.request_stop();preparation_guard.join();
        if(Clock::now()>=deadline)
            throw Error("Fast loopback time limit reached during source preparation");
        preparation_guard=start_preparation_guard(deadline);
        if(token.stop_requested()||Clock::now()>=deadline)
            throw Error("Fast loopback ended during source preparation");
        const bool public_time=s.shellcode_mode&&!authenticated_transmission(s);
        const bool date_audio=s.receive_time&&(authenticated_transmission(s)||public_time)&&
            audio::utc_playback_start_supported(s.exclusive_playback());
        std::uint64_t epoch=0;
        std::optional<WaveformTimeAnchor> transmitted_anchor;
        std::optional<StreamEncoder> encoder;
        std::optional<Transmitter> transmitter;
        std::optional<NoiseTransmitProgress> noise_progress;
        if(filler)noise_progress.emplace(s);
        bool all_intervals=false;
        const auto prepare_source=[&](const std::optional<WaveformTimeAnchor>& anchor) {
            transmitted_anchor=anchor;
            encoder.emplace(filler?noise_encoder(s,*filler,token,anchor):
                StreamEncoder(s.profile,s.key,std::move(input.encoded),source,SourceEncoding::xz,
                    s.source_signing_key(),s.mark_tape,anchor));
            epoch=anchor?anchor->epoch:(date_audio||s.mark_tape)?detail::tape_mark::current_epoch():
                detail::random_waveform_epoch();
            WaveformSettings waveform{s.key,epoch,{},{},s.mark_tape};
            if(anchor)waveform.nonce=anchor->nonce;
            transmitter.emplace(s.profile,[&](std::span<std::uint8_t> bits) {
                if(token.stop_requested())return false;
                const auto available=encoder->next_interval(bits);
                if(available&&noise_progress)noise_progress->record_interval(*encoder);
                all_intervals=!available;
                return available;
            },SymbolObserver{},std::move(waveform));
        };
        if(!date_audio)prepare_source({});
        const auto tape_samples=s.mark_tape?tape_mark_samples(s.profile):0;
        const auto data_end=simulation_source_data_end_sample(s.profile,estimate.intervals)+tape_samples;
        bool declared_end=false;
        SimulationChannel channel(s.profile,effects,[&](std::span<std::complex<float>> output) {
            if(token.stop_requested())return std::size_t{0};
            const auto count=transmitter->read_analytic(output);
            if(filler&&all_intervals&&!declared_end) {
                channel.set_source_data_end(simulation_source_data_end_sample(s.profile,encoder->intervals_emitted())+tape_samples);
                declared_end=true;
            }
            return count;
        },ChannelPurpose::live_playback,filler?std::nullopt:std::optional{data_end},s.transmit_gain);
        StreamDecoder decoder(s.profile,s.key,s.quota_bytes,SourceEncoding::xz,s.source_signing_key(),s.shellcode_mode);
        std::unique_ptr<Telemetry> telemetry;
        std::unique_ptr<detail::CaptureTelemetry> capture_display;
        std::atomic<detail::CaptureTelemetry*> capture_display_ptr=nullptr;
        std::unique_ptr<detail::CaptureGainFeedback> capture_gain;
        std::atomic<detail::CaptureGainFeedback*> capture_gain_ptr=nullptr;
        std::atomic<bool> capture_closing=false;
        std::unique_ptr<Receiver> receiver;
        execution::Mutex report_mutex;
        auto published=channel.report();
        update([&](auto& out) {
            out.estimated_seconds=estimate.seconds;
            out.loopback_stage="Opening audio input";
            out.waveform_epoch=epoch;
            out.simulation=published;
        });
        detail::CableOptions options{s.profile,s.device,s.device,audio::output_channels(s.mono,s.channel_mode),
            s.transmit_gain,detail::cable_upper_hz(s.profile,published),s.exclusive,audio_limit,deadline};
        options.date_audio=date_audio;
        options.shared_playback=s.shared_playback;
        options.maximum_hardware_rate=s.maximum_hardware_rate;
        if(s.exclusive&&(s.device.empty()||s.device=="default"))
            options.capture_start_timeout=std::chrono::seconds(8);
        detail::CableCallbacks callbacks;
        detail::ReceiveTimeCapture capture_time;
        detail::CaptureClockAnchor capture_anchor;
        const auto capture_clock=std::make_shared<std::atomic<double>>(0.);
        std::atomic<double> capture_origin=0;
        std::uint64_t receiver_samples=0;
        if(date_audio) {
            callbacks.capture_timing=[&](const audio::TimePrediction& value){capture_time.stamp(value);};
            callbacks.playback_ready=[&] {
                prepare_source(schedule_time_anchor(s,source,token));
                update([&](auto& out){out.waveform_epoch=epoch;});
            };
        }
        bool early_completion=false;
        bool acquired=false;
        callbacks.has_acquired=[&]{return acquired;};
        callbacks.capture_observer=[&](std::span<const float> pcm) {
            if(date_audio&&!pcm.empty()) {
                capture_time.pcm(pcm.size());
                const auto steady=std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
                capture_origin.store(capture_anchor.observe(pcm.size(),receiver->input_sample_rate(),
                    detail::waveform_clock_seconds(),steady),std::memory_order_release);
            }
            if(auto* display=capture_display_ptr.load(std::memory_order_acquire))display->record_pcm(pcm);
            if(capture_gain)capture_gain->record_queued(pcm.size());
            return true;
        };
        if(s.exclusive)callbacks.capture_monitor=[&](std::span<const float> pcm,std::uint32_t hardware_rate) {
            if(capture_gain)capture_gain->record_input(pcm,hardware_rate);
        };
        callbacks.publish_display=[&] {
            if(auto* display=capture_display_ptr.load(std::memory_order_acquire))publish_capture(*display);
        };
        callbacks.publish_progress=[&](const detail::CableProgress& progress) {
            if(progress.phase==detail::CablePhase::closing)capture_closing.store(true);
            update([&](auto& out) {
                switch(progress.phase) {
                case detail::CablePhase::opening_capture:out.loopback_stage="Opening audio input";break;
                case detail::CablePhase::opening_playback:out.loopback_stage="Opening audio output";break;
                case detail::CablePhase::sending:out.loopback_stage="Sending";break;
                case detail::CablePhase::waiting_completion:out.loopback_stage="Waiting for physical completion";break;
                case detail::CablePhase::closing:out.loopback_stage="Closing audio";break;
                }
                out.transmitted_samples=progress.transmitted_samples;
                out.noise_transmitted_bits=progress.transmitted_source_bits;
                out.noise_first_block_complete=progress.first_source_block_complete;
                if(estimate.samples)
                    out.transmit_fraction=std::min(.999,static_cast<double>(progress.transmitted_samples)/estimate.samples);
                out.captured_samples=progress.captured_samples;
                if(progress.capture_sample_rate)out.capture_sample_rate=progress.capture_sample_rate;
            });
        };
        callbacks.capture_ready=[&](const audio::StreamFormat& format) {
            auto input_profile=s.profile;
            input_profile.sample_rate=format.logical_rate;
            auto prepared_telemetry=std::make_unique<Telemetry>(input_profile,false,stream_id);
            auto prepared_display=std::make_unique<detail::CaptureTelemetry>(input_profile,stream_id,
                detail::cable_capture_preroll(format.logical_rate));
            std::optional<NativeReceiverInput> native_input;
            if(fsk)native_input=NativeReceiverInput{format.capture_transport};
            const bool tune_capture=s.exclusive&&!format.capture_gain.expired();
            auto prepared_receiver=std::make_unique<Receiver>(make_receiver(s,decoder,*prepared_telemetry,token,
                std::move(native_input),(s.mark_tape||date_audio)?std::nullopt:std::optional{epoch},
                date_audio?capture_clock:nullptr,
                tune_capture&&format.capture_gain_buffer_seconds.has_value()));
            if(tune_capture)
                capture_gain=std::make_unique<detail::CaptureGainFeedback>(format.capture_gain,format.logical_rate,
                    s.profile.modulation==ModulationFamily::qam,detail::uses_dense_cable_qam(s.profile)?.40:.75,
                    idle_noise_target_dbfs(s.profile.channel),format.capture_gain_buffer_seconds,
                    s.profile.ofdm_long_delay);
            telemetry=std::move(prepared_telemetry);
            capture_display=std::move(prepared_display);
            receiver=std::move(prepared_receiver);
            capture_display_ptr.store(capture_display.get(),std::memory_order_release);
            capture_gain_ptr.store(capture_gain.get(),std::memory_order_release);
            update([&](auto& out) {
                out.receiver_backend=receiver->backend_name();
                out.capture_queue_capacity_samples=detail::receive_pcm_capacity(input_profile);
                out.capture_sample_rate=format.logical_rate;
                out.capture_hardware_sample_rate=format.hardware_rate;
                if(s.exclusive&&!tune_capture)
                    out.capture_gain_review={CaptureGainSeverity::failure,"Automatic input gain control unavailable"};
            });
        };
        callbacks.produce=[&](std::span<float> pcm) {
            const auto count=channel.read(pcm);
            const auto report=channel.report();
            {
                const std::lock_guard lock(report_mutex);
                published=report;
            }
            const auto source_bits=noise_progress?noise_progress->source_bits(channel.completed_source_samples()):0;
            return detail::CableProduced{count,report.quiet_start_sample.has_value(),source_bits,
                noise_progress&&noise_progress->first_block_complete()};
        };
        callbacks.consume=[&](std::span<const float> pcm,bool) {
            if(!receiver||!telemetry)throw Error("Fast receiver was not prepared before captured PCM");
            if(date_audio) {
                receiver_samples+=pcm.size();
                capture_clock->store(capture_origin.load(std::memory_order_acquire)+
                    static_cast<double>(receiver_samples)/receiver->input_sample_rate(),std::memory_order_relaxed);
            }
            const auto consumed=receiver->consume(pcm);
            if(const auto& timing=receiver->progress().waveform_timing;date_audio&&timing)
                capture_time.retain_origin(*timing);
            SimulationReport report;
            {
                const std::lock_guard lock(report_mutex);
                report=published;
            }
            observe_receive(s,pcm.first(consumed),*receiver,decoder,*telemetry,&report,estimate.samples,
                capture_display.get(),capture_gain.get());
            const auto ended=receiver->progress().physical_complete;
            acquired=acquired||receiver->progress().acquired;
            return detail::CableConsumed{consumed,ended,receiver->progress().failure};
        };
        preparation_guard.request_stop();preparation_guard.join();
        if(Clock::now()>=deadline)
            throw Error(std::to_string(static_cast<unsigned>(budget.wall_limit_seconds))+"-second loopback test time limit reached during preparation");
        // Device volume calls may wait in a driver. Keep the loopback
        // deadline watchdog independent of that control API.
        std::optional<execution::Task> gain_control;
        if(s.exclusive)gain_control.emplace([&](std::stop_token gain_stop) {
            execution::Mutex wait_mutex;
            execution::StopCondition condition;
            std::unique_lock lock(wait_mutex);
            while(!gain_stop.stop_requested()) {
                condition.wait_for(lock,gain_stop,std::chrono::milliseconds(100),[]{return false;});
                if(gain_stop.stop_requested()||capture_closing.load())break;
                // Closing audio can release the provider while a check is in flight.
                if(auto* gain=capture_gain_ptr.load(std::memory_order_acquire))publish_capture_gain(*gain,&capture_closing);
            }
        });
        const auto transport=detail::run_cable_loopback(options,callbacks,receiver_stop);
        if(gain_control) {gain_control->request_stop();gain_control->join();}
        callbacks.publish_display();
        if(!receiver||!telemetry)throw Error(transport.error.empty()?"Fast audio capture ended before receiver setup":transport.error);
        update([&](auto& out){out.loopback_stage="Verifying received source";});
        receiver->finish();
        if(transport.end==detail::CableEnd::receiver) {
            const auto minimum=detail::cable_terminal_completion_minimum(s.profile,channel.report(),
                s.receiver_assumptions.value_or(ChannelAssumptions{}),transport);
            const auto completed=receiver->physical_completion_input_tick();
            early_completion=!minimum||!completed||*completed<*minimum||*completed>transport.consumed_samples;
        }
        const bool end=!stop.stop_requested() && transport.end==detail::CableEnd::receiver &&
            transport.error.empty() && receiver->progress().physical_complete && !early_completion;
        decoder.finish(end);
        const auto decoded=decoder.snapshot();
        const auto file=decoder.result();
        bool passed=false;
        if(end && decoded.complete && file && (!authenticated_transmission(s) || decoded.authenticated) &&
           (!s.mark_tape||receiver->progress().marked_tape_epoch==epoch)) {
            if(filler) {
                if(file->matches_attachment_prefix(attachment::prefix(generated_filename))&&file->size()==filler->size()) {
                    SourceDigest digest;
                    if(file->size())digest.append(file->bytes());
                    passed=digest.finish()==filler->digest();
                }
            } else if(text)passed=detail::received_text_matches(*file,*text);
            else if(file->matches_attachment_prefix(attachment::prefix(filename)) && file->size()==source.bytes) {
                SourceDigest digest;
                digest.append(file->bytes());
                passed=digest.finish()==expected_hash;
            }
        }
        update([&](auto& out) {
            const bool publish=!stop.stop_requested();
            const bool timed_out=Clock::now()>=deadline;
            const bool physical=end&&publish&&!timed_out;
            const bool complete=passed&&physical;
            out.simulation=channel.report();
            record_decode_metrics(out,decoded);
            out.capture_queue_capacity_samples=transport.capacity_samples;
            out.capture_queue_workspace_bytes=transport.workspace_bytes-transport.playback_workspace_bytes;
            out.peak_capture_backlog_samples=transport.peak_samples;
            out.transmitted_samples=transport.transmitted_samples;
            out.noise_transmitted_bits=transport.transmitted_source_bits;
            out.noise_first_block_complete=transport.first_source_block_complete;
            if(estimate.samples)
                out.transmit_fraction=std::min(.999,static_cast<double>(transport.transmitted_samples)/estimate.samples);
            out.captured_samples=transport.captured_samples;
            out.capture_sample_rate=transport.capture_sample_rate;
            if(transport.capture_format)out.capture_hardware_sample_rate=transport.capture_format->hardware_rate;
            if(transport.playback_format)out.playback_hardware_sample_rate=transport.playback_format->hardware_rate;
            out.physical_complete=physical;
            out.physical_completion_input_tick=physical?receiver->physical_completion_input_tick():std::nullopt;
            if(complete)out.marked_tape_epoch=receiver->progress().marked_tape_epoch;
            out.complete=complete;
            out.authenticated=complete&&decoded.authenticated;
            out.source_bytes=complete?decoded.source_bytes:0;
            // Publish the actual decoded receive only after the bounded cable
            // test has proved physical completion, integrity and exact source
            // equality. Failed, cancelled and mismatched tests expose no file.
            out.file=complete?file:nullptr;
            // Restricted public content can be withheld without hiding the
            // clock result. Require this loopback's own dated waveform in that case.
            const auto& timing=receiver->progress().waveform_timing;
            const bool public_loopback_time=public_time&&transmitted_anchor&&timing&&
                timing->epoch==transmitted_anchor->epoch&&timing->nonce==transmitted_anchor->nonce&&
                (!decoded.complete||passed);
            if(s.receive_time&&physical&&((complete&&decoded.authenticated)||public_loopback_time))
                detail::evaluate_receive_time(out,decoder,receiver->progress(),capture_time,receiver->input_sample_rate(),s);
            const auto quiet=channel.report().quiet_start_sample;
            const bool sent=complete||(quiet&&transport.transmitted_samples>=*quiet&&transport.error.empty());
            if(filler&&publish&&sent)
                out.sent_file=complete?file:filler->sent_file();
            out.loopback_stage=complete?"Complete":!publish?"Cancelled":"Incomplete";
            if(!publish)out.status="Loopback test cancelled; transfer incomplete";
            else if(complete) {
                out.transmit_fraction=1.;
                out.status=std::string("Loopback test passed · exact ")+(filler?"generated source":text?"selected text":"selected file")+
                    " received ("+std::to_string(out.source_bytes)+" bytes)";
                if(filler&&filler->at_limit())out.status+=" · local test limit reached";
            } else {
                const auto reason=!transport.error.empty()?transport.error:
                    timed_out?std::string(cable_failure(detail::CableEnd::wall_limit)):
                    early_completion?std::string("receiver completion fell outside the observed playback DATA boundary"):
                    end?(decoded.complete?std::string("received source differed from the selected input"):decoded.status):
                        transport.end==detail::CableEnd::no_completion&&!acquired?
                            std::string("no Fast training acquired before playback and the receive tail ended"):
                            std::string(cable_failure(transport.end));
                out.status="Loopback test incomplete · "+reason;
                if(decoded.decoding_stopped&&!out.timing_diagnostic.empty())
                    out.status+=". "+out.timing_diagnostic;
            }
            if(!complete&&publish)out.error=out.status;
        });
    }
    void send(std::stop_token stop,const Settings& s,PreparedXzSource input,bool text,std::uint64_t stream_id,
              std::optional<std::stop_token> noise={}) {
        const auto source=input.source_description();
        std::optional<NoiseSource> filler;
        TransmitEstimate estimate;
        if(noise)filler.emplace(*noise,s);
        else estimate=estimate_transmission(s.profile,s.key.has_value(),input.encoded.size(),
            s.amateur_key.has_value(),s.mark_tape,source);
        update([&](auto& out){out.estimated_seconds=estimate.seconds;});
        Telemetry telemetry(s.profile,!s.simulation,stream_id);
        if(stop.stop_requested())return;
        std::optional<StreamEncoder> encoder;
        std::optional<Transmitter> transmitter;
        std::optional<NoiseTransmitProgress> noise_progress;
        if(filler)noise_progress.emplace(s);
        const auto prepare_source=[&](const std::optional<WaveformTimeAnchor>& anchor) {
            encoder.emplace(filler?noise_encoder(s,*filler,stop,anchor):
                StreamEncoder(s.profile,s.key,std::move(input.encoded),source,SourceEncoding::xz,
                    s.source_signing_key(),s.mark_tape,anchor));
            WaveformSettings waveform{s.key,{},{},{},s.mark_tape};
            if(anchor) {
                waveform.epoch=anchor->epoch;
                waveform.nonce=anchor->nonce;
            } else if(s.simulation)waveform.epoch=s.mark_tape?detail::tape_mark::simulated_epoch():detail::random_waveform_epoch();
            transmitter.emplace(s.profile,[&](std::span<std::uint8_t> bits) {
                if(stop.stop_requested())return false;
                const auto available=encoder->next_interval(bits);
                if(available&&noise_progress)noise_progress->record_interval(*encoder);
                return available;
            },[&](std::complex<float> symbol) noexcept {if(!s.simulation)telemetry.record_symbol(symbol);},std::move(waveform));
        };
        const bool date_audio=!s.simulation&&audio::utc_playback_start_supported(s.exclusive_playback());
        if(!date_audio)prepare_source({});
        if(s.simulation) {
            simulate(stop,s,*transmitter,telemetry,estimate);
            return;
        }
        // XZ bytes are prepared in bounded RAM before audio opens. Bulk acoustic
        // playback also keeps a short PCM reserve ahead of the device.
        auto silence=end_silence_samples(s.profile);
        struct Produced {
            std::size_t samples=0;
            std::uint64_t intervals=0,epoch=0,source_bytes=0;
            std::shared_ptr<const Diagnostics> diagnostics;
            std::uint64_t noise_transmitted_bits=0;
            bool noise_first_block_complete=false;
        };
        using Buffer=detail::PlaybackBuffer<Produced>;
        const auto produce=[&](std::span<float> output) {
            if(stop.stop_requested())return Produced{};
            auto count=transmitter->read(output);
            if(!count&&silence) {
                count=static_cast<std::size_t>(std::min<std::uint64_t>(output.size(),silence));
                std::fill_n(output.begin(),count,0);silence-=count;
            }
            telemetry.record_samples(output.first(count));
            return Produced{count,encoder->intervals_emitted(),transmitter->waveform_epoch(),
                filler?filler->size():source.bytes,telemetry.publish(false),
                noise_progress?noise_progress->source_bits(transmitter->samples_generated()):0,
                noise_progress&&noise_progress->first_block_complete()};
        };
        auto buffer=detail::needs_playback_buffer(s.profile)?std::make_unique<Buffer>(
            stop,produce,detail::playback_buffer_block_count(s.profile)):nullptr;
        std::uint64_t posted=0;
        std::optional<virtual_radio::ScopedOperatorPtt> virtual_ptt;
        audio::Options audio_options;
        audio_options.transmit_gain=s.transmit_gain;
        audio_options.exclusive=s.exclusive_playback();
        audio_options.maximum_hardware_rate=s.maximum_hardware_rate;
        if(date_audio) {
            audio_options.follow_system_clock=true;
            audio_options.allow_timed_44100_playback=true;
            audio_options.allow_start_only_timing=true;
            audio_options.maximum_utc_error_seconds=detail::time_playback_allowance;
            audio_options.allow_timing_fallback=true;
            audio_options.timing_status=[](const audio::TimingStatus&) {};
        }
        audio_options.resampling_band=detail::wire_resampling_band(s.profile);
        if(audio_options.resampling_band==audio::ResamplingBand::wide_audio)
            audio_options.minimum_hardware_rate=detail::wide_cable_minimum_audio_rate;
        if(s.profile.modulation==ModulationFamily::fsk)
            audio_options.minimum_hardware_rate=fsk_audio_rate_floor(s.profile);
        update([&](auto& out) {
            if(!out.finishing_noise)out.status=audio_options.exclusive?"Opening exclusive audio output":"Opening shared audio output";
        });
        audio::playback(s.profile.sample_rate,s.device,[&](std::span<float> output) {
            if(stop.stop_requested())return std::size_t{0};
            const auto next=[&] {
                if(buffer)return buffer->read(output);
                auto block=produce(output);
                return Buffer::Read{block.samples,std::move(block)};
            }();
            if(stop.stop_requested())return std::size_t{0};
            posted+=next.samples;
            update([&](auto& out) {
                // Live transmitters choose the epoch on their first PCM read.
                if(next.delivered) {
                    const auto& block=*next.delivered;
                    if(!out.waveform_epoch&&block.epoch)out.waveform_epoch=block.epoch;
                    if(block.diagnostics)out.diagnostics=block.diagnostics;
                    out.intervals=block.intervals;
                    out.source_bytes=block.source_bytes;
                    out.noise_transmitted_bits=block.noise_transmitted_bits;
                    out.noise_first_block_complete=block.noise_first_block_complete;
                }
                out.transmitted_samples=posted;
                if(estimate.samples)
                    out.transmit_fraction=std::min(.999,static_cast<double>(posted)/static_cast<double>(estimate.samples));
                out.status=out.finishing_noise?"Finishing Fast noise transmission":
                    std::string("Transmitting fast ")+(s.key?"confidential ":s.amateur_key?"authenticated ":"public-zero ")+
                    (filler?"noise":text?"text":"file");
            });
            return next.samples;
        },stop,[&](const auto& format){
            check_format(s,format);
            if(stop.stop_requested())throw Error("Fast playback cancelled before virtual PTT");
            if(s.device==virtual_radio::device_id)
                virtual_ptt.emplace(true);
            update([&](auto& out){out.playback_hardware_sample_rate=format.hardware_rate;});
            if(!transmitter) {
                const auto anchor=schedule_time_anchor(s,source,stop);
                if(anchor)update([](auto& out) {
                    if(!out.finishing_noise)out.status="Starting timed Fast playback";
                });
                prepare_source(anchor);
            }
        },audio::output_channels(s.mono,s.channel_mode),std::move(audio_options));
        const bool played=!stop.stop_requested()&&posted!=0;
        buffer.reset();
        update([&](auto& out) {
            out.playback_complete=played&&transmitter&&transmitter->finished();
            out.status=!out.playback_complete?"Transmission cancelled":
                filler?"Fast noise sent with a termination marker":"Transmission sent with a termination marker";
            if(out.playback_complete) {
                out.transmit_fraction=1;
                if(filler) {
                    if(transmitter&&transmitter->finished())out.sent_file=filler->sent_file();
                    if(!out.sent_file)out.status+=". Generated file unavailable for local saving.";
                }
            }
            // A sender cannot claim remote reception or authentication.
            out.complete=false;
        });
    }
    void launch(bool tx,const std::filesystem::path& path={},std::optional<std::string> text={},
                std::optional<SimulationSettings> cable={},std::optional<LoopbackBudget> budget={},bool noise=false) {
        Settings s;
        std::uint64_t stream_id=0;
        std::optional<std::stop_token> noise_token;
        {
            std::lock_guard lock(mutex);
            if(closing)throw Error("Fast session is closing");
            if(current.active)throw Error("Fast audio is already active");
            check_settings(settings);
            std::optional<ChannelAssumptions> applied_effects;
            if(cable) {
                if(settings.simulation)throw Error("Choose live audio before starting a Fast loopback test");
                applied_effects=receiver_assumptions_for_effects(settings.profile,*cable,
                    settings.receiver_assumptions,ChannelPurpose::live_playback);
                if(settings.expected_snr_db)
                    validate_fast_expected_snr(settings.profile,*settings.expected_snr_db,*applied_effects);
                if(!noise&&(text?text->empty():path.empty()))throw Error("Choose nonempty Fast loopback test text or a source file");
                const auto max_audio=std::uint64_t{max_loopback_audio_seconds};
                const auto max_wall=1200.;
                if(budget&&(!budget->audio_limit_samples||budget->audio_limit_samples>max_audio*settings.profile.sample_rate||
                   !std::isfinite(budget->wall_limit_seconds)||budget->wall_limit_seconds<=0.||
                   budget->wall_limit_seconds>max_wall||!std::isfinite(budget->estimated_seconds)||
                   budget->estimated_seconds<0.))
                    throw Error("Invalid local Fast loopback budget");
                if(budget&&budget->deadline!=Clock::time_point{}&&budget->deadline<=Clock::now())
                    throw Error("The Fast loopback preflight budget expired before audio handoff");
            }
            if(!tx&&settings.simulation)throw Error("Fast simulation starts from a local transmission");
            if(noise&&settings.simulation)throw Error("Fast noise transmission requires live audio");
            if(text&&(text->size()>text_byte_limit||text->size()>settings.quota_bytes))
                throw Error("Fast text exceeds the local 32768-byte limit");
            if(text&&!settings.key&&!settings.amateur_key&&!settings.permits_public_attachments()&&
               attachment::inspect({reinterpret_cast<const std::uint8_t*>(text->data()),text->size()}).prefix_bytes)
                throw Error("Fast attachment text requires authentication or Shellcode mode on a local audio profile");
            if(tx&&settings.amateur_key&&!settings.amateur_key->can_sign())
                throw Error("Fast transmission requires the signing half of the selected AMATEUR keyfile");
            // A generated probe may use AMATEUR zeros. Receiver admission
            // and file export still follow the ordinary attachment policy.
            if(tx&&!text&&!noise&&!authenticated_transmission(settings)&&!settings.permits_public_attachments())
                throw Error("Fast file transfer requires authentication or Shellcode mode on a local audio profile");
            s=settings;
            if((applied_effects&&requires_extended_training(*applied_effects))||
               (cable&&detail::selective_am_active(*cable)))s.profile.extended_training=true;
            if(applied_effects)s.receiver_assumptions=*applied_effects;
            else if(s.simulation&&!s.receiver_assumptions)
                s.receiver_assumptions=channel_assumptions(*s.simulation);
            started=Clock::now();
            if(budget&&budget->deadline!=Clock::time_point{}&&budget->deadline<=started)
                throw Error("The Fast loopback preflight budget expired before audio handoff");
            const auto revision=current.revision+1;current={};current.revision=revision;
            current.active=true;current.transmitting=tx;current.listening=!tx||cable.has_value();
            if(noise) {
                finish_noise=std::stop_source{};
                noise_token=finish_noise.get_token();
                current.noise=true;
            }
            if(!tx)current.waveform_epoch=s.receive_epoch;
            current.encrypted=s.key.has_value();current.simulated=s.simulation.has_value();
            current.loopback_test=cable.has_value();
            current.capture_gain_requested=s.exclusive&&(cable||!tx);
            if(cable) {
                current.loopback_stage="Preparing source";
                current.loopback_audio_limit_seconds=budget?
                    static_cast<double>(budget->audio_limit_samples)/s.profile.sample_rate:
                    1200.;
                current.loopback_wall_limit_seconds=budget?budget->wall_limit_seconds:
                    1200.;
                if(budget&&budget->deadline!=Clock::time_point{})
                    current.loopback_wall_limit_seconds=std::min(current.loopback_wall_limit_seconds,
                        std::chrono::duration<double>(budget->deadline-started).count());
            }
            stream_id=next_diagnostics_stream_id();
            current.diagnostics=initial_diagnostics(s.profile,tx&&!s.simulation&&!cable,stream_id);
            current.status=noise?"Preparing Fast noise transmission":cable?"Preparing Fast loopback test":s.simulation?"Preparing Fast simulation":
                tx?"Preparing fast transmission":"Opening fast audio input";
        }
        if(worker.joinable())worker.join();
        worker=execution::Task([this,s=std::move(s),tx,path,text=std::move(text),cable=std::move(cable),budget=std::move(budget),stream_id,noise_token](std::stop_token stop) {
            try {
                if(cable)loopback(stop,s,*cable,stream_id,path,text,budget,noise_token);
                else if(!tx)receive(stop,s,stream_id);
                else if(noise_token)send(stop,s,{},false,stream_id,noise_token);
                else if(text)send(stop,s,prepare_xz_text(*text,s.quota_bytes,stop),true,stream_id);
                else {
                    const auto file_limit=s.simulation_file_max_bytes.value_or(s.quota_bytes);
                    auto source=checked_file_source(path,file_limit);
                    send(stop,s,prepare_xz_attachment(std::move(source),attachment::filename_from_path(path),file_limit,stop),false,stream_id);
                }
            }
            catch(const std::exception& e) {update([&](auto& out) {
                if(!stop.stop_requested())out.error=out.loopback_test&&
                    std::chrono::duration<double>(Clock::now()-started).count()>=out.loopback_wall_limit_seconds?
                    std::to_string(static_cast<unsigned>(out.loopback_wall_limit_seconds))+"-second loopback test time limit reached":e.what();
                out.status=out.loopback_test?"Loopback test incomplete":"Fast transfer incomplete";
                if(out.loopback_test)out.loopback_stage=stop.stop_requested()?"Cancelled":"Incomplete";
            });}
            update([&](auto& out) {
                out.capture_gain_active=false;
                detail::finish_worker(out,stop.stop_requested());
            });
        });
    }
};
Session::Session():impl_(std::make_unique<Impl>()){}
Session::~Session()=default;
void Session::set_capture_observer(audio::CaptureMonitor observer) {
    impl_->capture_observer.set(std::move(observer));
}
void Session::configure(const Settings& s) {
    auto configured=s;
    if(configured.exclusive) {
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
        // The native provider validates the full hardware coordinates and
        // opens that exact PCM. Never interpret a shared plugin as hardware.
        if(!configured.device.starts_with("hw:")&&!configured.device.starts_with("plughw:"))
#endif
            configured.device="default";
    }
    if(configured.receiver_assumptions&&requires_extended_training(*configured.receiver_assumptions))
        configured.profile.extended_training=true;
    if(configured.simulation&&(requires_extended_training(channel_assumptions(*configured.simulation))||
       detail::selective_am_active(*configured.simulation)))
        configured.profile.extended_training=true;
    check_settings(configured);std::lock_guard lock(impl_->mutex);
    if(impl_->current.active)throw Error("Stop fast audio before changing its settings");
    impl_->settings=std::move(configured);
}
void Session::transmit(const std::filesystem::path& source){impl_->launch(true,source);}
void Session::transmit_text(const std::string& text) {
    if(text.size()>text_byte_limit)throw Error("Fast text exceeds the local 32768-byte limit");
    impl_->launch(true,{},text);
}
void Session::transmit_noise(){impl_->launch(true,{},{},{},{},true);}
void Session::listen(){impl_->launch(false);}
void Session::test_loopback_text(const SimulationSettings& channel,const std::string& text,
    std::optional<LoopbackBudget> budget){impl_->launch(true,{},text,channel,std::move(budget));}
void Session::test_loopback_file(const SimulationSettings& channel,const std::filesystem::path& source,
    std::optional<LoopbackBudget> budget){impl_->launch(true,source,{},channel,std::move(budget));}
void Session::test_loopback_noise(const SimulationSettings& channel){impl_->launch(true,{},{},channel,{},true);}
void Session::cancel() {
    {
        std::lock_guard lock(impl_->mutex);
        auto& current=impl_->current;
        if(current.active&&current.transmitting&&current.noise) {
            if(current.finishing_noise)return;
            impl_->finish_noise.request_stop();
            current.finishing_noise=true;
            current.status="Finishing Fast noise transmission";
            ++current.revision;
            return;
        }
    }
    impl_->worker.request_stop();
}
void Session::force_stop_noise() {
    {
        std::lock_guard lock(impl_->mutex);
        auto& current=impl_->current;
        if(!current.active||!current.transmitting||!current.noise||!current.finishing_noise||current.force_stopping_noise)return;
        current.force_stopping_noise=true;
        current.status="Stopping Fast noise transmission";
        ++current.revision;
    }
    impl_->worker.request_stop();
}
Snapshot Session::poll() const {std::lock_guard lock(impl_->mutex);return impl_->current;}
void Session::save(const std::filesystem::path& destination) const {
    std::shared_ptr<const ReceivedFile> file;
    bool shellcode_mode;
    {
        std::lock_guard lock(impl_->mutex);
        file=impl_->current.complete?impl_->current.file:impl_->current.sent_file;
        if(!file)throw Error("No complete Fast file is available");
        shellcode_mode=impl_->settings.shellcode_mode;
    }
    file->save(destination,shellcode_mode);
}
void Session::clear_received(){std::lock_guard lock(impl_->mutex);impl_->current.file.reset();impl_->current.sent_file.reset();}
bool Session::active() const {std::lock_guard lock(impl_->mutex);return impl_->current.active;}
bool Session::using_device() const {
    std::lock_guard lock(impl_->mutex);return impl_->current.active&&!impl_->current.simulated;
}
void Session::close(){std::lock_guard lock(impl_->mutex);impl_->closing=true;impl_->worker.request_stop();}
bool Session::ready_to_close() const{return !active();}
}
