#include "pass_recording.hpp"

#include "datapump/matrix/recorded_capture.hpp"
#include "datapump/satellite/storage.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <iomanip>
#include <limits>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <variant>
#include <vector>
#if defined(__linux__)
#include <cerrno>
#include <sys/stat.h>
#endif

namespace datapump::gui::matrix_ui {
namespace {
constexpr std::size_t queue_audio_limit=32, event_limit=4096, block_limit=48'000;
constexpr auto sample_limit=matrix::recorded_capture_sample_limit;
static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);

std::filesystem::path reserve_directory(std::filesystem::path path,bool transmit) {
    const auto create=[](const std::filesystem::path& directory) {
#if defined(__linux__)
        if(::mkdir(directory.c_str(),0700)==0)return true;
        if(errno==EEXIST)return false;
        throw std::runtime_error("Cannot create private Matrix recording directory");
#else
        return std::filesystem::create_directory(directory);
#endif
    };
    if(!path.empty()) {
        if(!create(path))
            throw std::runtime_error("Matrix recording directory already exists");
        return path;
    }
    auto parent=satellite::prediction_directory().parent_path()/"matrix-passes";
    std::filesystem::create_directories(parent);
    const auto prefix=transmit?"tx-pass-":"pass-";
    const auto now=std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    static std::atomic_uint64_t sequence{};
    for(unsigned i=0;i<100;++i) {
        path=parent/(std::string(prefix)+std::to_string(now)+"-"+std::to_string(sequence.fetch_add(1)));
        if(create(path))return path;
    }
    throw std::runtime_error("Cannot reserve a Matrix recording directory");
}

void optional(std::ostream& out,const std::optional<double>& value) {
    if(value)out<<*value;else out<<'-';
}
std::string_view end_reason_name(ReceiveEndReason reason) noexcept {
    switch(reason) {
        case ReceiveEndReason::completed:return "completed";
        case ReceiveEndReason::cancelled:return "cancelled";
        case ReceiveEndReason::receive_error:return "receive_error";
        case ReceiveEndReason::capture_overflow:return "capture_overflow";
        case ReceiveEndReason::cancelled_with_receive_error:return "cancelled_with_receive_error";
        case ReceiveEndReason::cancelled_with_capture_overflow:return "cancelled_with_capture_overflow";
    }
    return "unknown";
}
std::string_view receive_stage_name(matrix::ReceiveStage stage) noexcept {
    switch(stage) {
        case matrix::ReceiveStage::unknown:return "unknown";
        case matrix::ReceiveStage::setup:return "setup";
        case matrix::ReceiveStage::input:return "input";
        case matrix::ReceiveStage::conversion:return "conversion";
        case matrix::ReceiveStage::scoring:return "scoring";
        case matrix::ReceiveStage::stopped:return "stopped";
        case matrix::ReceiveStage::finished:return "finished";
    }
    return "unknown";
}
}

std::filesystem::path reserve_recording_directory(std::filesystem::path path,bool transmit) {
    return reserve_directory(std::move(path),transmit);
}

struct PassRecording::Impl {
    struct Audio {
        matrix::RecordedCapture info;
        std::vector<float> samples;
        std::uint64_t sequence{};
    };
    struct Event { std::uint64_t sequence{}; std::string detail; };
    using Item=std::variant<Audio,Event>;
    const std::filesystem::path directory;
    mutable std::mutex mutex;
    std::condition_variable ready;
    std::deque<Item> queue;
    std::thread writer;
    std::uint64_t sequence{},submitted{},queued_audio{},events{},lost_audio{},lost_samples{},lost_events{};
    std::atomic_uint64_t written{};
    bool gap{},closing{},finished{},failed{},limit_reached{};
    bool session_ended{};
    std::string session_end_reason="not_reported";
    std::string session_end_stage="unknown";
    std::string failure;
    std::string last_carrier,last_interruption;
    std::uint64_t last_input_gaps{};

    Impl(const matrix::Profile& profile,const matrix::Search& search,std::filesystem::path path,
         const RecordingConfiguration& configuration)
        :directory(reserve_recording_directory(std::move(path))) {
        std::ofstream manifest(directory/"session.txt",std::ios::binary);
        std::ofstream map(directory/"capture.tsv",std::ios::binary);
        std::ofstream audio(directory/"capture.f32le",std::ios::binary);
        std::ofstream log(directory/"events.tsv",std::ios::binary);
        if(!manifest||!map||!audio||!log)throw std::runtime_error("Cannot open Matrix recording files");
        manifest<<"DATAPUMP-MATRIX-CAPTURE 1\nrate=48000\nchannels=1\nformat=f32le\n"
            <<"maximum_samples="<<sample_limit<<"\nmaximum_queued_audio_blocks="<<queue_audio_limit
            <<"\niq_rate="<<profile.iq_rate()<<"\nwaveform="<<unsigned(profile.waveform)
            <<"\nlooks="<<profile.mfsk_looks<<"\ncopies="<<profile.copies
            <<"\ntone_seconds="<<std::setprecision(17)<<double(profile.tone_samples())/profile.iq_rate_hz()
            <<"\nword_seconds="<<profile.mean_word_seconds()<<"\nfec_channel="<<profile.fec_channel.text()
            <<"\ncarrier_radius_hz="<<search.carrier_radius_hz<<"\nquiet_slots="<<search.quiet_slots
            <<"\nkey_material=excluded\nreceiver_payloads=excluded\n";
        if(profile.satellite_channel)manifest<<"satellite_channel="<<profile.satellite_channel->text()<<'\n';
        manifest<<"sample_correction_ppm="<<configuration.calibration.sample_ppm
            <<"\nfrequency_correction_hz="<<configuration.calibration.shift_hz
            <<"\naudio_channels="<<unsigned(configuration.channels)
            <<"\nexclusive_audio="<<configuration.exclusive_audio
            <<"\ncalendar_count="<<1+configuration.alternatives.size()<<'\n';
        const auto calendar=[&](std::size_t index,const matrix::Profile& p,const matrix::Search& s) {
            manifest<<"calendar="<<index<<" waveform="<<unsigned(p.waveform)
                <<" coded_mfsk="<<p.coded_mfsk<<" copies="<<p.copies<<" looks="<<p.mfsk_looks
                <<" cells_per_tone="<<p.cells_per_tone<<" iq_rate="<<p.iq_rate()
                <<" word_seconds="<<p.mean_word_seconds()<<" audio_center_hz="<<p.receive_audio_center_hz()
                <<" nominal_shift_hz="<<p.nominal_shift_hz<<" position_pool="<<unsigned(p.position_pool)
                <<" wide_if="<<p.wide_if_capture<<" wide_eme="<<p.wide_eme_capture
                <<" fm_compact="<<p.fm_compact<<" so131_narrow="<<p.so131_narrow
                <<" address_mode="<<unsigned(p.address_mode)<<" fec_channel="<<p.fec_channel.text()
                <<" epoch="<<p.epoch<<" hopping="<<p.hopping<<" rf_shift_hz="<<p.rf_shift_hz
                <<" mfsk_message_words="<<p.mfsk_message_words<<" mfsk_blind_limit="<<p.mfsk_blind_limit
                <<" mfsk_page_search="<<p.mfsk_page_search<<" mfsk_sparse_utc="<<p.mfsk_sparse_utc
                <<" carrier_radius_hz="<<s.carrier_radius_hz<<" clock_trial_ppm="<<s.clock_trial_ppm
                <<" spread="<<s.spread<<" spread_bins="<<s.spread_bins
                <<" satellite_carrier_tracking="<<s.satellite_carrier_tracking
                <<" quiet_slots="<<s.quiet_slots<<'\n';
            const auto setting=[&](std::string_view name,const auto& value) {
                manifest<<' '<<name<<'=';
                if(value)manifest<<*value;else manifest<<'-';
            };
            manifest<<"calendar_search="<<index
                <<" first_ordinal="<<s.first_ordinal<<" ordinal_count="<<s.ordinal_count
                <<" configured_start="<<s.configured_start;
            setting("configured_utc_opening",s.configured_utc_opening);
            setting("acquisition_window_samples",s.acquisition_window_samples);
            manifest<<" energy_cutoff="<<s.energy_cutoff<<" coherent_cutoff="<<s.coherent_cutoff;
            setting("acquisition_energy_cutoff",s.acquisition_energy_cutoff);
            manifest<<" stationary_acquisition_cutoff="<<s.energy_cutoff_for(p,true)
                <<" clock_tolerance_ppm="<<s.clock_tolerance_ppm
                <<" drift_trial_hz_per_second="<<s.drift_trial_hz_per_second
                <<" wide_offset_guard_hz="<<s.wide_offset_guard_hz
                <<" wide_offset_flat_spread="<<s.wide_offset_flat_spread
                <<" suppress_interference="<<s.suppress_interference
                <<" helper_assistance="<<s.helper_assistance<<" track_helper="<<s.track_helper
                <<" fine_phase_search="<<s.fine_phase_search
                <<" mfsk_coherent_symbol="<<s.mfsk_coherent_symbol
                <<" mfsk_offset_windows="<<s.mfsk_offset_windows
                <<" so131_jump_recovery="<<s.so131_jump_recovery
                <<" mfsk_section_doppler_hz="<<s.mfsk_section_doppler_hz
                <<" mfsk_section_slew_hz_per_second="<<s.mfsk_section_slew_hz_per_second;
            setting("mfsk_section_phase_rad_sqrt_s",s.mfsk_section_phase_rad_sqrt_s);
            setting("mfsk_fhss_doppler_hz",s.mfsk_fhss_doppler_hz);
            setting("diffuse_covariance_hz",s.diffuse_covariance_hz);
            manifest<<" covariance_delay_ms="<<s.covariance_delay_ms
                <<" long_carrier_wander_hz="<<s.long_carrier_wander_hz
                <<" long_diffuse_projection="<<s.long_diffuse_projection
                <<" long_diffuse_doppler_hz="<<s.long_diffuse_doppler_hz
                <<" long_diffuse_phase_rad_sqrt_s="<<s.long_diffuse_phase_rad_sqrt_s
                <<" long_diffuse_translations="<<s.long_diffuse_translations
                <<" grouped_carrier_corrections="<<s.grouped_carrier_corrections;
            setting("carrier_slew_hz_per_second",s.carrier_slew_hz_per_second);
            setting("carrier_restart_bins",s.carrier_restart_bins);
            manifest<<" wide_eme_carrier_bank="<<s.wide_eme_carrier_bank
                <<" compute="<<unsigned(s.compute)<<" workers="<<s.workers;
            setting("workspace_bytes",s.workspace_bytes);
            manifest<<" projection_compute="<<unsigned(s.projection_compute)
                <<" coherent_compute="<<unsigned(s.coherent_compute)
                <<" tensor_compute="<<unsigned(s.tensor_compute)
                <<" projection_lookahead="<<s.projection_lookahead
                <<" coarse_group_batching="<<s.coarse_group_batching
                <<" keep_detector="<<s.keep_detector<<" keep_tone_scope="<<s.keep_tone_scope
                <<" wide_offset_section_bins=";
            if(s.wide_offset_section_bins.empty())manifest<<'-';
            else for(std::size_t i=0;i<s.wide_offset_section_bins.size();++i)
                manifest<<(i?",":"")<<unsigned(s.wide_offset_section_bins[i]);
            manifest<<'\n';
            const auto arrival=s.clock_sync?s.clock_sync->window():matrix::UtcArrivalWindow{};
            manifest<<"calendar_clock="<<index<<" guidance="<<bool(s.clock_sync)
                <<" arrival_no_provider_earliest_ns="<<arrival.earliest.count()
                <<" arrival_no_provider_latest_ns="<<arrival.latest.count();
            if(s.clock_sync) {
                const auto& clock=*s.clock_sync;
                manifest<<" accuracy_seconds="<<clock.policy.accuracy_seconds
                    <<" region_seconds="<<clock.policy.region_seconds
                    <<" offset_seconds="<<clock.policy.offset_seconds
                    <<" audio_error_seconds="<<clock.audio_error_seconds;
            }
            manifest<<'\n';
        };
        calendar(0,profile,search);
        for(std::size_t i=0;i<configuration.alternatives.size();++i)
            calendar(i+1,configuration.alternatives[i].profile,configuration.alternatives[i].search);
        map<<"seq\tfirst_frame\tutc\tseconds_per_frame\tutc_source\tuncertainty_seconds"
            "\tdiscontinuity\tended\tsample_offset\tsamples\ttuning_generation\toffset_hz\trate_hz_s"
            "\tuntil_utc\tcapture_correction_ms\tsatellite_if\tif_lsb\tif_low_hz\tif_high_hz"
            "\tif_prior_hz\tif_half_span_hz\tif_intermittent\tpass_end_utc"
            "\ttiming_revision\tclock_discontinuity\tingress_adjustment_seconds\tapplied_audio_center_hz\n";
        log<<"seq\tdetail\n";
        manifest.close();map.close();audio.close();log.close();
        if(!manifest||!map||!audio||!log)throw std::runtime_error("Cannot initialize Matrix recording files");
        writer=std::thread([this]{run();});
    }

    void lost(std::size_t samples) noexcept {++lost_audio;lost_samples+=samples;gap=true;}
    void audio_block(const matrix::RecordedCapture& source) noexcept {
        try {
            bool valid=source.pcm.size()<=block_limit &&
                (!source.utc_seconds||std::isfinite(*source.utc_seconds)) &&
                std::isfinite(source.seconds_per_frame)&&source.seconds_per_frame>0 &&
                (!source.uncertainty_seconds||(std::isfinite(*source.uncertainty_seconds)&&*source.uncertainty_seconds>=0))&&
                std::isfinite(source.ingress_adjustment_seconds)&&
                (!source.applied_audio_center_hz||std::isfinite(*source.applied_audio_center_hz));
            for(float value:source.pcm)valid&=std::isfinite(value)&&std::abs(value)<=1.e6f;
            std::unique_lock lock(mutex);
            if(closing)return;
            if(source.pcm.size()>sample_limit-submitted) {
                lost(source.pcm.size());limit_reached=closing=true;
                lock.unlock();ready.notify_all();return;
            }
            if(!valid||failed||queued_audio>=queue_audio_limit) {lost(source.pcm.size());return;}
            Audio item;
            item.samples.assign(source.pcm.begin(),source.pcm.end());
            item.info=source;
            item.info.pcm={};
            item.info.discontinuity|=std::exchange(gap,false);
            item.sequence=sequence++;
            submitted+=item.samples.size();++queued_audio;
            queue.emplace_back(std::move(item));
            lock.unlock();ready.notify_one();
        } catch(...) {std::lock_guard lock(mutex);lost(source.pcm.size());}
    }

    void event(std::string detail) noexcept {
        try {
            std::unique_lock lock(mutex);
            if(closing)return;
            if(failed||events>=event_limit) {++lost_events;return;}
            queue.emplace_back(Event{sequence++,std::move(detail)});
            ++events;lock.unlock();ready.notify_one();
        } catch(...) {std::lock_guard lock(mutex);++lost_events;}
    }

    void run() noexcept {
        try {
            std::ofstream audio(directory/"capture.f32le",std::ios::binary|std::ios::app);
            std::ofstream map(directory/"capture.tsv",std::ios::binary|std::ios::app);
            std::ofstream log(directory/"events.tsv",std::ios::binary|std::ios::app);
            map<<std::setprecision(17);
            if(!audio||!map||!log)throw std::runtime_error("Cannot reopen Matrix recording files");
            for(;;) {
                Item item;
                {
                    std::unique_lock lock(mutex);
                    ready.wait(lock,[&]{return closing||!queue.empty();});
                    if(queue.empty()&&closing) {
                        log<<sequence++<<"\tcapture_summary samples="<<written.load()
                            <<" missing_blocks="<<lost_audio<<" missing_samples="<<lost_samples
                            <<" missing_events="<<lost_events<<" audio_limit_reached="<<limit_reached
                            <<" session_end_reason="<<session_end_reason
                            <<" session_end_stage="<<session_end_stage<<'\n';
                        break;
                    }
                    item=std::move(queue.front());queue.pop_front();
                    if(std::holds_alternative<Audio>(item))--queued_audio;
                }
                if(auto* block=std::get_if<Audio>(&item)) {
                    const auto& info=block->info;
                    const auto offset=written.load();
                    if constexpr(std::endian::native==std::endian::little)
                        audio.write(reinterpret_cast<const char*>(block->samples.data()),
                            std::streamsize(block->samples.size()*sizeof(float)));
                    else for(float value:block->samples) {
                        const auto bits=std::bit_cast<std::uint32_t>(value);
                        for(unsigned b=0;b<4;++b)audio.put(char((bits>>(8*b))&255));
                    }
                    map<<block->sequence<<'\t'<<info.first_frame<<'\t';optional(map,info.utc_seconds);
                    map<<'\t'<<info.seconds_per_frame<<'\t'<<unsigned(info.utc_source)<<'\t';
                    optional(map,info.uncertainty_seconds);
                    map<<'\t'<<info.discontinuity<<'\t'<<info.ended<<'\t'<<offset<<'\t'<<block->samples.size();
                    if(info.tuning) {
                        const auto& t=*info.tuning;
                        map<<'\t'<<t.generation<<'\t'<<t.offset_hz<<'\t'<<t.rate_hz_s<<'\t'<<t.until_utc
                            <<'\t'<<t.capture_correction_ms<<'\t'<<t.satellite_if<<'\t'<<t.if_lsb
                            <<'\t'<<t.if_band.low<<'\t'<<t.if_band.high<<'\t'<<t.if_band.prior
                            <<'\t'<<t.if_band.half_span<<'\t'<<t.if_band.intermittent<<'\t';
                        optional(map,t.satellite_pass_end_utc);
                    } else map<<"\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-";
                    map<<'\t'<<info.timing_revision<<'\t'<<info.clock_discontinuity
                        <<'\t'<<info.ingress_adjustment_seconds<<'\t';
                    optional(map,info.applied_audio_center_hz);map<<'\n';
                    written.fetch_add(block->samples.size());
                } else {
                    const auto& event=std::get<Event>(item);
                    log<<event.sequence<<'\t'<<event.detail<<'\n';
                }
                if(!audio||!map||!log)throw std::runtime_error("Matrix recording write failed");
            }
            audio.flush();map.flush();log.flush();
            if(!audio||!map||!log)throw std::runtime_error("Matrix recording flush failed");
            audio.close();map.close();log.close();
            if(!audio||!map||!log)throw std::runtime_error("Matrix recording close failed");
            {std::lock_guard lock(mutex);finished=true;}
        } catch(const std::exception& error) {
            std::lock_guard lock(mutex);failed=closing=true;failure=error.what();queue.clear();
        } catch(...) {
            std::lock_guard lock(mutex);failed=closing=true;failure="Unknown Matrix recording failure";queue.clear();
        }
    }

    std::string summary() const {
        std::lock_guard lock(mutex);
        std::ostringstream out;
        out<<"Pass recording "<<(failed?"failed":finished?"saved":"active")<<" · "<<directory.string()
            <<" · "<<written.load()<<" samples";
        if(lost_audio)out<<" · "<<lost_audio<<" audio blocks missing ("<<lost_samples<<" samples)";
        if(lost_events)out<<" · "<<lost_events<<" event rows missing";
        if(limit_reached)out<<" · "<<sample_limit/48'000<<" second audio limit reached";
        if(session_ended)out<<" · receiver "<<session_end_reason;
        if(session_ended&&session_end_stage!="unknown")out<<" · receive stage "<<session_end_stage;
        if(failed)out<<" · "<<failure;
        return out.str();
    }
    std::string close() {
        {std::lock_guard lock(mutex);closing=true;}
        ready.notify_all();
        if(writer.joinable())writer.join();
        {std::lock_guard lock(mutex);finished=true;}
        return summary();
    }
};

PassRecording::PassRecording(const matrix::Profile& p,const matrix::Search& s,std::filesystem::path directory,
                             RecordingConfiguration configuration)
    :impl_(std::make_unique<Impl>(p,s,std::move(directory),configuration)) {}
PassRecording::~PassRecording() {if(impl_)try{(void)impl_->close();}catch(...) {}}
void PassRecording::audio(const matrix::RecordedCapture& block) noexcept {impl_->audio_block(block);}
void PassRecording::update(const matrix::SessionUpdate& update) noexcept {
    try {
        for(const auto& receipt:update.receipts) {
            std::ostringstream row;
            row<<std::setprecision(17)<<"decision="<<unsigned(receipt.decision)
                <<" first_sample="<<receipt.first_sample<<" word_end_sample="<<receipt.word_end_sample
                <<" scored_through="<<receipt.scored_through<<" ordinal="<<receipt.ordinal
                <<" score="<<receipt.score<<" cutoff="<<receipt.cutoff
                <<" missing_suffix_samples="<<receipt.missing_suffix_samples
                <<" pass_end="<<receipt.satellite_pass_end
                <<" pass_end_no_room="<<receipt.satellite_pass_no_room;
            if(update.capture_tuning_generation)row<<" tuning_generation="<<*update.capture_tuning_generation;
            if(update.receive_calendar)row<<" calendar="<<*update.receive_calendar;
            impl_->event(row.str());
        }
        if(update.processing.input_gaps!=impl_->last_input_gaps) {
            impl_->last_input_gaps=update.processing.input_gaps;
            impl_->event("input_gaps="+std::to_string(update.processing.input_gaps)+
                " through_sample="+std::to_string(update.processing.received));
        }
        if(const auto& state=update.processing.carrier_acquisition) {
            std::ostringstream row;
            row<<std::setprecision(17)<<"carrier_prior_hz="<<state->prior_hz
                <<" carrier_offset_hz="<<state->offset_hz<<" supported="<<state->supported;
            auto text=row.str();
            if(text!=impl_->last_carrier) {
                impl_->last_carrier=text;
                impl_->event(text+" through_sample="+std::to_string(update.processing.received));
            }
        }
        if(const auto& state=update.processing.interrupted_search) {
            std::ostringstream row;
            row<<std::setprecision(17)<<"interrupted_candidates="<<state->candidates
                <<" score="<<state->score<<" cutoff="<<state->cutoff
                <<" missing_suffix_samples="<<state->missing_suffix_samples
                <<" calendar="<<state->calendar<<" admitted="<<state->admitted;
            auto text=row.str();
            if(text!=impl_->last_interruption) {
                impl_->last_interruption=text;
                impl_->event(text+" through_sample="+std::to_string(update.processing.received));
            }
        }
    } catch(...) {impl_->event("receiver_event_unavailable=1");}
}
void PassRecording::ending(ReceiveEndReason reason,matrix::ReceiveStage stage) noexcept {
    try {
        std::unique_lock lock(impl_->mutex);
        if(impl_->session_ended)return;
        impl_->session_ended=true;
        impl_->session_end_reason=end_reason_name(reason);
        impl_->session_end_stage=receive_stage_name(stage);
        if(impl_->closing)return;
        if(impl_->failed||impl_->events>=event_limit) {++impl_->lost_events;return;}
        impl_->queue.emplace_back(Impl::Event{impl_->sequence++,
            "session_end reason="+impl_->session_end_reason+" stage="+impl_->session_end_stage});
        ++impl_->events;
        lock.unlock();impl_->ready.notify_one();
    } catch(...) {
        std::lock_guard lock(impl_->mutex);
        impl_->session_ended=true;
        impl_->session_end_reason="event_unavailable";
        impl_->session_end_stage="unknown";
        ++impl_->lost_events;
    }
}
void PassRecording::request_finish() noexcept {
    {std::lock_guard lock(impl_->mutex);impl_->closing=true;}
    impl_->ready.notify_all();
}
std::uint64_t PassRecording::written_samples() const noexcept {return impl_->written.load();}
std::string PassRecording::status() const {return impl_->summary();}
std::string PassRecording::finish() {return impl_->close();}
const std::filesystem::path& PassRecording::directory() const noexcept {return impl_->directory;}

struct ReceiveRecording::Impl {
    const matrix::Profile profile;
    const matrix::Search search;
    const std::filesystem::path test_directory;
    const RecordingConfiguration configuration;
    std::atomic<std::shared_ptr<PassRecording>> active;
    mutable std::mutex mutex;
    std::condition_variable ready;
    std::thread worker;
    bool requested{},closing{},started{};
    std::atomic_bool completed{};
    std::uint64_t revision{},generation{};
    std::string last_status;
    std::string saving_directory;
    Impl(const matrix::Profile& p,const matrix::Search& s,std::filesystem::path path,RecordingConfiguration settings)
        :profile(p),search(s),test_directory(std::move(path)),configuration(std::move(settings)) {
        worker=std::thread([this]{run();});
    }
    void run() noexcept {
        std::shared_ptr<PassRecording> recording;
        std::uint64_t seen=0,recording_generation=0;
        for(;;) {
            bool wanted,done;
            std::uint64_t requested_generation;
            {
                std::unique_lock lock(mutex);
                ready.wait(lock,[&]{return closing||revision!=seen;});
                seen=revision;wanted=requested;done=closing;requested_generation=generation;
            }
            if(recording&&(!wanted||done||recording_generation!=requested_generation)) {
                active.store({},std::memory_order_release);
                std::string status;
                try{status=recording->finish();}
                catch(const std::exception& error){status=std::string("Pass recording failed · ")+error.what();}
                catch(...){status="Pass recording failed · writer finalization unavailable";}
                {std::lock_guard lock(mutex);last_status=std::move(status);}
                recording.reset();
            }
            if(done)break;
            if(wanted&&!recording) {
                try {
                    {std::lock_guard lock(mutex);started=true;}
                    recording=std::make_shared<PassRecording>(profile,search,
                        test_directory.empty()?std::filesystem::path{}:
                            test_directory/("part-"+std::to_string(requested_generation)),configuration);
                    recording_generation=requested_generation;
                    // A quick uncheck while storage was opening still closes
                    // the file on this worker and never attaches it to audio.
                    std::lock_guard lock(mutex);
                    saving_directory=recording->directory().string();
                    if(requested&&!closing&&generation==recording_generation)
                        active.store(recording,std::memory_order_release);
                } catch(const std::exception& error) {
                    std::lock_guard lock(mutex);
                    last_status=std::string("Pass recording unavailable · ")+error.what();
                    if(generation==requested_generation)requested=false;
                } catch(...) {
                    std::lock_guard lock(mutex);
                    last_status="Pass recording unavailable · writer creation failed";
                    if(generation==requested_generation)requested=false;
                }
            }
        }
        completed.store(true,std::memory_order_release);
    }
    std::string status() const {
        if(const auto writer=active.load(std::memory_order_acquire))return writer->status();
        std::lock_guard lock(mutex);
        if(closing&&started&&!completed.load(std::memory_order_acquire))
            return "Pass recording saving · "+saving_directory;
        return requested&&!closing?"Pass recording starting":last_status;
    }
    void request_finish() noexcept {
        {std::lock_guard lock(mutex);closing=true;requested=false;++revision;}
        active.store({},std::memory_order_release);ready.notify_all();
    }
    std::string finish() {
        request_finish();
        if(worker.joinable())worker.join();
        return status();
    }
};
ReceiveRecording::ReceiveRecording(const matrix::Profile& p,const matrix::Search& s,std::filesystem::path directory,
                                   RecordingConfiguration configuration)
    :impl_(std::make_unique<Impl>(p,s,std::move(directory),std::move(configuration))) {}
ReceiveRecording::~ReceiveRecording(){try{(void)impl_->finish();}catch(...) {}}
bool ReceiveRecording::request(bool enabled) noexcept {
    {std::lock_guard lock(impl_->mutex);if(impl_->closing)return false;
        if(impl_->requested==enabled)return true;
        impl_->requested=enabled;++impl_->revision;
        if(enabled)++impl_->generation;
        else impl_->active.store({},std::memory_order_release);}
    impl_->ready.notify_one();
    return true;
}
void ReceiveRecording::audio(const matrix::RecordedCapture& block) noexcept {
    if(const auto writer=impl_->active.load(std::memory_order_acquire))writer->audio(block);
}
void ReceiveRecording::update(const matrix::SessionUpdate& update) noexcept {
    if(const auto writer=impl_->active.load(std::memory_order_acquire))writer->update(update);
}
void ReceiveRecording::ending(ReceiveEndReason reason,matrix::ReceiveStage stage) noexcept {
    if(const auto writer=impl_->active.load(std::memory_order_acquire))writer->ending(reason,stage);
}
std::string ReceiveRecording::status() const {return impl_->status();}
void ReceiveRecording::request_finish() noexcept {impl_->request_finish();}
bool ReceiveRecording::finished() const noexcept {return impl_->completed.load(std::memory_order_acquire);}
std::string ReceiveRecording::finish(){return impl_->finish();}

} // namespace datapump::gui::matrix_ui
