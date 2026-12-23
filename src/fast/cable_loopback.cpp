#include "cable_loopback.hpp"
#include "completion.hpp"
#include "datapump/resampler.hpp"
#include "fsk_parallel.hpp"
#include "playback_buffer.hpp"
#include "receive_pcm_queue.hpp"
#include "single_carrier_waveform.hpp"
#include "simulation_details.hpp"
#include "../audio_rates.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <memory>
#include <limits>

namespace datapump::fast::detail {

std::uint64_t cable_completion_grace_samples(const Profile& profile) noexcept {
    // Allow the loss policy to observe the full interval on actual capture
    // after playback, with headroom for receiver scoring windows.
    const auto base=std::uint64_t(completion_degraded_seconds+2)*profile.sample_rate;
    if(!uses_cabled_qam_eye(profile))return base;
    // A fresh eye classification can require replacing the previous
    // observation window. Reserve capture for it as well as the scored tail.
    const auto eye_symbols=qam_eye_observation_windows*qam_activity_window_symbols(profile);
    const auto eye=std::ceil(double(eye_symbols)*profile.sample_rate/profile.symbol_rate);
    return base+static_cast<std::uint64_t>(eye);
}

double cable_upper_hz(const Profile& profile,const SimulationReport& channel) {
    const auto upper=occupied_upper_hz(profile);
    // Preserve the existing two-Doppler-width capture convention. The report
    // allowance carries 3B for the simulator's ray model plus any independent
    // selective-AM sideband; recover only that AM addition here.
    const auto selective_sideband=channel.selective_spacing_hz>0.?
        std::max(0.,channel.propagation_frequency_allowance_hz-3*channel.spread_doppler_hz):0.;
    return upper+std::abs(channel.shift_error_hz)+upper*std::abs(channel.sample_clock_error_ppm)*1e-6+
        2*channel.spread_doppler_hz+selective_sideband;
}

std::string_view cable_end_name(CableEnd end) noexcept {
    switch(end) {
    case CableEnd::receiver:return "receiver_stopped";
    case CableEnd::receiver_failure:return "receiver_error";
    case CableEnd::capture_eof:return "capture_eof";
    case CableEnd::capture_timeout:return "capture_timeout";
    case CableEnd::playback_eof:return "playback_eof";
    case CableEnd::no_completion:return "no_completion";
    case CableEnd::audio_limit:return "audio_limit";
    case CableEnd::wall_limit:return "wall_limit";
    case CableEnd::cancelled:return "cancelled";
    case CableEnd::audio_error:return "audio_error";
    }
    return "audio_error";
}

std::uint64_t cable_rescale_samples_ceil(std::uint64_t samples,std::uint32_t from,std::uint32_t to) {
    if(!from||!to||from>192000||to>192000)
        throw Error("Fast cable sample-rate conversion requires rates in 1..192000 Hz");
    const auto whole=samples/from, remainder=samples%from;
    if(whole>std::numeric_limits<std::uint64_t>::max()/to)
        throw Error("Fast cable sample-rate bound overflow");
    const auto base=whole*to;
    const auto fraction=(remainder*static_cast<std::uint64_t>(to)+from-1)/from;
    if(base>std::numeric_limits<std::uint64_t>::max()-fraction)
        throw Error("Fast cable sample-rate bound overflow");
    return base+fraction;
}
std::uint64_t cable_rescale_samples_floor(std::uint64_t samples,std::uint32_t from,std::uint32_t to) {
    if(!from||!to||from>192000||to>192000)
        throw Error("Fast cable sample-rate conversion requires rates in 1..192000 Hz");
    const auto whole=samples/from, remainder=samples%from;
    if(whole>std::numeric_limits<std::uint64_t>::max()/to)
        throw Error("Fast cable sample-rate bound overflow");
    const auto base=whole*to;
    const auto fraction=remainder*static_cast<std::uint64_t>(to)/from;
    if(base>std::numeric_limits<std::uint64_t>::max()-fraction)
        throw Error("Fast cable sample-rate bound overflow");
    return base+fraction;
}

std::optional<std::uint64_t> cable_terminal_completion_minimum(const Profile& profile,
    const SimulationReport& channel,const ChannelAssumptions& assumptions,const CableResult& cable) {
    const auto capture_rate=cable.capture_sample_rate;
    const auto data_end=simulation_completion_guard_sample(profile,channel);
    if(!data_end||!capture_rate||!cable.playback_format)return {};
    const auto clock=receiver_assumption_bounds(profile,assumptions).requested.clock_ppm*1.e-6L;
    const auto nominal=cable_rescale_samples_floor(*data_end,profile.sample_rate,capture_rate);
    const auto earliest=std::floor(static_cast<long double>(nominal)/(1+clock));
    const auto hardware_rate=cable.playback_format->hardware_rate;
    const auto support=std::ceil(audio::Resampler::source_support_seconds(profile.sample_rate,hardware_rate,false,
        wire_resampling_band(profile))*
        capture_rate/(1+clock));
    // Only the consumed preroll is guaranteed. The symmetric playback FIR
    // and the direct acoustic path can expose terminal symbols before the
    // corresponding full end of DATA support in the modeled channel.
    const auto prefix=cable_capture_preroll(capture_rate);
    const auto after_preroll=std::max(0.L,earliest-support);
    if(after_preroll>=static_cast<long double>(std::numeric_limits<std::uint64_t>::max()-prefix))
        throw Error("Fast cable terminal completion sample bound overflow");
    return prefix+static_cast<std::uint64_t>(after_preroll);
}

CableResult run_cable_loopback(const CableOptions& options,const CableCallbacks& callbacks,
                              std::stop_source& receiver_stop) {
    if(!options.audio_limit_samples || !callbacks.produce || !callbacks.consume || options.capture_start_timeout.count()<=0)
        throw Error("Fast cable test requires a finite audio limit and both audio directions");
    using Clock=std::chrono::steady_clock;
    const auto rate=options.profile.sample_rate;
    CableResult result;
    const auto stop=receiver_stop.get_token();
    execution::Mutex queue_mutex;
    execution::StopCondition queue_ready;
    std::shared_ptr<ReceivePcmQueue> queue;
    std::string setup_error;
    bool capture_returned=false;
    std::atomic<std::uint32_t> capture_rate=0;
    std::atomic<bool> callback_may_block=false;
    std::atomic<bool> quiet_started=false,unexpected_playback_end=false,timed_out=false;
    std::atomic<bool> source_finished=false,output_limit=false;
    std::atomic<std::uint64_t> transmitted=0,transmitted_source_bits=0,captured_samples=0,consumed_samples=0,
        completion_limit=0,completion_start=0;
    std::atomic<bool> first_source_block_complete=false;
    std::atomic<CablePhase> phase=CablePhase::opening_capture;
    auto capture_deadline=std::min(options.deadline,Clock::now()+options.capture_start_timeout);
    const auto publish_progress=[&] {
        // Acquire the completion latch first. Its release publication follows
        // the matching source-bit count, so a true flag cannot pair with an
        // older count in the periodic snapshot.
        const auto first_block_complete=first_source_block_complete.load(std::memory_order_acquire);
        const auto source_bits=transmitted_source_bits.load(std::memory_order_acquire);
        if(callbacks.publish_progress)callbacks.publish_progress({phase.load(),transmitted.load(),
            captured_samples.load(),consumed_samples.load(),capture_rate.load(),source_bits,first_block_complete});
    };
    std::string playback_error;
    std::stop_source audio_stop;
    const auto audio_token=audio_stop.get_token();
    if(stop.stop_requested())return result;
    if(Clock::now()>=options.deadline) {
        result.end=CableEnd::wall_limit;
        receiver_stop.request_stop();
        return result;
    }
    std::stop_callback cancel_audio(stop,[&]{audio_stop.request_stop();});
    const bool bank=fsk::parallel::uses_bank(options.profile);
    const auto fsk_rate_floor=bank?fsk::parallel::audio_rate:options.profile.modulation==ModulationFamily::fsk?
        std::max(fsk_public_minimum_hardware_rate,options.profile.fsk_minimum_hardware_rate):0U;
    if(fsk_rate_floor>192000)throw Error("Fast FSK native capture rate hint exceeds the supported 192000 Hz maximum");
    const auto rates=audio::detail::rate_candidates(rate,fsk_rate_floor);
    const auto check_format=[&](const audio::StreamFormat& format,bool capture) {
        if(options.required_upper_hz>format.usable_passband_hz)
            throw Error("modeled Fast waveform exceeds the selected audio endpoint's passband");
        if(bank&&capture&&format.hardware_rate!=fsk::parallel::audio_rate)
            throw Error("Fast 125 Hz binary FSK requires native 48 kHz capture");
        if(options.profile.modulation==ModulationFamily::fsk) {
            const bool rate_allowed=std::ranges::find(rates,format.hardware_rate)!=rates.end()&&
                (!capture||format.hardware_rate<=192000);
            if(!rate_allowed || (capture?(format.logical_rate!=format.hardware_rate):(format.logical_rate!=rate)))
                throw Error("Fast FSK audio endpoint format is unavailable under the 44100 Hz public minimum and qualified input-filter requirement");
            if(capture&&(format.capture_transport.kind!=audio::CaptureTransportKind::fixed_nominal_audio||
               format.capture_transport.raw_rate!=format.hardware_rate||format.capture_transport.logical_rate!=format.hardware_rate||
               format.capture_transport.raw_zero!=0||format.capture_transport.logical_zero!=0))
                throw Error("Fast FSK capture requires qualified native-rate fixed input filtering");
        }
    };
    execution::Task watchdog([&](std::stop_token watchdog_stop) {
        execution::Mutex mutex;
        execution::StopCondition condition;
        std::unique_lock lock(mutex);
        while(!watchdog_stop.stop_requested() && Clock::now()<options.deadline) {
            const auto next=(callbacks.publish_display||callbacks.publish_progress)?
                std::min(options.deadline,Clock::now()+std::chrono::milliseconds(100)):options.deadline;
            condition.wait_until(lock,watchdog_stop,next,[]{return false;});
            if(!watchdog_stop.stop_requested() && Clock::now()<options.deadline) {
                try {if(callbacks.publish_display)callbacks.publish_display();publish_progress();} catch(...) {}
            }
        }
        if(!watchdog_stop.stop_requested()) {
            timed_out.store(true);
            receiver_stop.request_stop();
        }
    });
    execution::Task capture([&](std::stop_token task_stop) {
        std::stop_callback stop_audio(task_stop,[&]{audio_stop.request_stop();});
        try {
            audio::Options audio_options;
            audio_options.transmit_gain=options.gain;
            audio_options.capture_channels=options.channels;
            audio_options.exclusive=options.exclusive;
            audio_options.request_capture_gain=options.exclusive&&bool(callbacks.capture_monitor);
            audio_options.capture_monitor=callbacks.capture_monitor;
            if(options.date_audio) {
                audio_options.request_capture_timing=true;
                audio_options.capture_timing=callbacks.capture_timing;
            }
            audio_options.minimum_hardware_rate=fsk_rate_floor;
            audio_options.maximum_hardware_rate=options.maximum_hardware_rate;
            audio_options.resampling_band=wire_resampling_band(options.profile);
            if(audio_options.resampling_band==audio::ResamplingBand::wide_audio)
                audio_options.minimum_hardware_rate=wide_cable_minimum_audio_rate;
            if(options.profile.modulation==ModulationFamily::fsk) {
                audio_options.capture_rate_mode=audio::CaptureRateMode::native;
                const auto ceiling=bank?fsk::parallel::audio_rate:192000U;
                if(!audio_options.maximum_hardware_rate||audio_options.maximum_hardware_rate>ceiling)
                    audio_options.maximum_hardware_rate=ceiling;
            }
            audio_options.capture_discontinuity=[&] {
                constexpr auto reason="audio input discontinuity; received sample time was lost";
                result.capture_discontinuity=true;
                std::shared_ptr<ReceivePcmQueue> current;
                {std::lock_guard lock(queue_mutex);current=queue;}
                if(current)current->close(reason);
                throw Error(reason);
            };
            audio::capture(rate,options.capture_device,[&](std::span<const float> pcm) {
                captured_samples.fetch_add(pcm.size());
                std::shared_ptr<ReceivePcmQueue> current;
                {std::lock_guard lock(queue_mutex);current=queue;}
                if(!current||audio_token.stop_requested())return false;
                if(callbacks.capture_observer&&!callbacks.capture_observer(pcm))return false;
                return callback_may_block.load(std::memory_order_acquire)?
                    current->push_wait(pcm,audio_token):current->push(pcm);
            },audio_token,[&](const auto& format) {
                result.capture_format=format;
                try {
                    check_format(format,true);
                    {
                        std::lock_guard lock(queue_mutex);
                        if(queue||capture_returned)
                            throw Error("Fast audio provider reported capture format more than once");
                    }
                    if(callbacks.capture_ready)callbacks.capture_ready(format);
                    const auto input_limit=cable_rescale_samples_floor(options.audio_limit_samples,rate,format.logical_rate);
                    if(format.capture_stop_at)format.capture_stop_at(input_limit,audio_token);
                    auto input_profile=options.profile;
                    input_profile.sample_rate=format.logical_rate;
                    auto prepared=std::make_shared<ReceivePcmQueue>(receive_pcm_capacity(input_profile));
                    capture_rate.store(format.logical_rate);
                    callback_may_block.store(format.capture_callback_may_block,std::memory_order_release);
                    result.capture_sample_rate=format.logical_rate;
                    result.capacity_samples=prepared->capacity();
                    result.workspace_bytes=prepared->workspace_bytes();
                    {std::lock_guard lock(queue_mutex);queue=std::move(prepared);}
                    queue_ready.notify_all();
                } catch(const std::exception& error) {
                    {std::lock_guard lock(queue_mutex);setup_error=error.what();capture_returned=true;}
                    queue_ready.notify_all();
                    throw;
                }
            },std::move(audio_options));
        } catch(const std::exception& error) {
            std::shared_ptr<ReceivePcmQueue> current;
            {std::lock_guard lock(queue_mutex);current=queue;if(!current&&!expected_audio_cancellation(error,audio_token))setup_error=error.what();capture_returned=true;}
            if(current&&!expected_audio_cancellation(error,audio_token))current->close(error.what());
            queue_ready.notify_all();
        }
        std::shared_ptr<ReceivePcmQueue> current;
        {std::lock_guard lock(queue_mutex);current=queue;capture_returned=true;}
        if(current)current->close();
        queue_ready.notify_all();
    });
    std::shared_ptr<ReceivePcmQueue> receive_queue;
    {
        std::unique_lock lock(queue_mutex);
        queue_ready.wait_until(lock,stop,capture_deadline,[&]{return queue||capture_returned;});
        receive_queue=queue;
        if(!receive_queue) {
            result.error=setup_error.empty()?"audio input did not establish a capture format":setup_error;
            result.end=stop.stop_requested()?CableEnd::cancelled:
                Clock::now()>=capture_deadline?CableEnd::capture_timeout:CableEnd::audio_error;
        }
    }
    if(!receive_queue) {
        receiver_stop.request_stop();
        audio_stop.request_stop();capture.join();
        watchdog.request_stop();watchdog.join();
        return result;
    }
    capture_deadline=std::min(options.deadline,Clock::now()+options.capture_start_timeout);
    std::size_t playback_workspace=0;
    execution::Task playback;
    const auto start_playback=[&] {
        phase.store(CablePhase::opening_playback);
        const auto capture_start=captured_samples.load();
        playback=execution::Task([&,capture_start](std::stop_token task_stop) {
            std::stop_callback stop_audio(task_stop,[&]{audio_stop.request_stop();});
            std::uint64_t posted=0,posted_source_bits=0;
            bool posted_first_source_block_complete=false;
            try {
                using Buffer=PlaybackBuffer<CableProduced>;
                std::uint64_t generated=0;
                const auto produce=[&](std::span<float> pcm) {
                    const auto remaining=options.audio_limit_samples-generated;
                    const auto output=pcm.first(static_cast<std::size_t>(std::min<std::uint64_t>(pcm.size(),remaining)));
                    if(output.empty())return CableProduced{};
                    const auto block=callbacks.produce(output);
                    if(block.samples>output.size())throw Error("Fast cable test source exceeded its PCM block");
                    generated+=block.samples;
                    return block;
                };
                auto buffer=needs_playback_buffer(options.profile)?std::make_unique<Buffer>(
                    audio_token,produce,playback_buffer_block_count(options.profile)):nullptr;
                if(buffer)playback_workspace=buffer->workspace_bytes();
                audio::Options audio_options;
                audio_options.transmit_gain=options.gain;
                audio_options.exclusive=options.exclusive&&!options.shared_playback;
                if(options.date_audio) {
                    audio_options.follow_system_clock=audio::utc_playback_start_supported(audio_options.exclusive);
                    audio_options.allow_timed_44100_playback=audio_options.follow_system_clock;
                    audio_options.allow_start_only_timing=audio_options.follow_system_clock;
                    audio_options.maximum_utc_error_seconds=.12;
                    audio_options.allow_timing_fallback=true;
                    // playback_ready runs after the provider's UTC preflight;
                    // callers can omit their scheduled stamp when preflight
                    // fell back to ordinary audio.
                    audio_options.timing_status=[](const audio::TimingStatus&) {};
                }
                audio_options.minimum_hardware_rate=fsk_rate_floor;
                audio_options.maximum_hardware_rate=options.maximum_hardware_rate;
                audio_options.resampling_band=wire_resampling_band(options.profile);
                if(audio_options.resampling_band==audio::ResamplingBand::wide_audio)
                    audio_options.minimum_hardware_rate=wide_cable_minimum_audio_rate;
                audio_options.playback_discontinuity=[&](const std::string& reason) {
                    playback_error=reason;
                    throw Error(reason);
                };
                audio::playback(rate,options.playback_device,[&](std::span<float> pcm) {
                    if(audio_token.stop_requested())return std::size_t{0};
                    const auto remaining=options.audio_limit_samples-posted;
                    if(!remaining) {
                        output_limit.store(true);receiver_stop.request_stop();return std::size_t{0};
                    }
                    const auto output=pcm.first(static_cast<std::size_t>(std::min<std::uint64_t>(pcm.size(),remaining)));
                    std::size_t count=0;
                    if(!source_finished.load()) {
                        const auto next=[&] {
                            if(buffer)return buffer->read(output);
                            auto block=produce(output);
                            return Buffer::Read{block.samples,std::move(block)};
                        }();
                        if(audio_token.stop_requested())return std::size_t{0};
                        count=next.samples;
                        if(next.delivered&&next.delivered->quiet_started) {
                            quiet_started.store(true);phase.store(CablePhase::waiting_completion);
                        }
                        if(next.delivered) {
                            posted_source_bits=next.delivered->source_bits;
                            posted_first_source_block_complete=
                                next.delivered->first_source_block_complete;
                        }
                        if(!count) {
                            // Source EOF only bounds a failed local trial. It
                            // is never receiver completion. Include both the
                            // emitted timeline and capture's current position.
                            const auto input_rate=capture_rate.load();
                            const auto grace=cable_rescale_samples_ceil(options.completion_grace_samples?
                                options.completion_grace_samples:cable_completion_grace_samples(options.profile),rate,input_rate);
                            const auto posted_input=cable_rescale_samples_ceil(posted,rate,input_rate);
                            if(capture_start>std::numeric_limits<std::uint64_t>::max()-posted_input)
                                throw Error("Fast cable completion sample bound overflow");
                            const auto end=std::max(capture_start+posted_input,captured_samples.load());
                            if(end>std::numeric_limits<std::uint64_t>::max()-grace)
                                throw Error("Fast cable completion sample bound overflow");
                            completion_start.store(end);
                            completion_limit.store(end+grace);
                            source_finished.store(true);
                            phase.store(CablePhase::waiting_completion);
                        }
                    }
                    if(source_finished.load()) {
                        // Shared ALSA server plugins can block inside drain
                        // even in nonblocking mode. Keep sending physical
                        // silence until RX finishes or the bounded trial fails,
                        // then cancel playback with only silence queued.
                        std::fill(output.begin(),output.end(),0.f);count=output.size();
                    }
                    posted+=count;transmitted.store(posted);
                    transmitted_source_bits.store(posted_source_bits,std::memory_order_release);
                    if(posted_first_source_block_complete)
                        first_source_block_complete.store(true,std::memory_order_release);
                    return count;
                },audio_token,[&](const auto& format) {
                    result.playback_format=format;
                    check_format(format,false);
                    phase.store(CablePhase::sending);
                    if(callbacks.playback_ready)callbacks.playback_ready();
                },options.channels,std::move(audio_options));
            } catch(const std::exception& error) {
                if(!expected_audio_cancellation(error,audio_token) && playback_error.empty())
                    playback_error=error.what();
            }
            if(!audio_token.stop_requested())unexpected_playback_end.store(true);
        });
    };
    std::array<float,4096> pcm{};
    std::string receiver_error;
    const auto input_limit=[&] {
        const auto capture_cap=cable_rescale_samples_floor(options.audio_limit_samples,rate,capture_rate.load());
        return callbacks.input_limit?std::min(capture_cap,callbacks.input_limit()):capture_cap;
    };
    const auto input_preroll=cable_capture_preroll(capture_rate.load());
    while(!stop.stop_requested() && Clock::now()<options.deadline) {
        const auto limit=input_limit();
        if(result.consumed_samples>=limit) {result.end=CableEnd::audio_limit;break;}
        if(!playback.joinable()&&Clock::now()>=capture_deadline) {result.end=CableEnd::capture_timeout;break;}
        const bool source_ended=source_finished.load();
        auto completed_limit=source_ended?completion_limit.load():limit;
        if(source_ended&&callbacks.has_acquired&&!callbacks.has_acquired()) {
            const auto start=completion_start.load();
            completed_limit=start+std::min<std::uint64_t>(completed_limit-start,2ULL*capture_rate.load());
        }
        if(result.consumed_samples>=completed_limit) {result.end=CableEnd::no_completion;break;}
        const auto extent=static_cast<std::size_t>(std::min<std::uint64_t>(pcm.size(),
            std::min(limit,completed_limit)-result.consumed_samples));
        const bool quiet=quiet_started.load();
        const auto count=receive_queue->pop(std::span(pcm).first(extent),stop,
            std::min(options.deadline,Clock::now()+std::chrono::milliseconds(50)));
        bool receiver_finished=false;
        std::size_t receiver_consumed=0;
        if(count) {
            const auto read=callbacks.consume(std::span(pcm).first(count),quiet);
            if(read.samples>count)throw Error("Fast loopback receiver exceeded its PCM block");
            result.consumed_samples+=read.samples;
            consumed_samples.store(result.consumed_samples);
            receiver_finished=read.stop;
            receiver_consumed=read.samples;
            if(!read.receiver_failure.empty())receiver_error=read.receiver_failure;
        }
        // Cancellation can close capture while a previously popped block is
        // still being consumed. Preserve its exact count, then honor explicit
        // stop before classifying receiver completion or transport EOF.
        if(stop.stop_requested()) {result.end=CableEnd::cancelled;break;}
        if(!receiver_error.empty()) {result.end=CableEnd::receiver_failure;break;}
        if(receiver_finished) {result.end=CableEnd::receiver;break;}
        if(count&&receiver_consumed<count)
            throw Error("Fast loopback receiver left a gap in observed PCM");
        const auto captured=receive_queue->status();
        if(captured.overflow || !captured.error.empty()) {result.end=CableEnd::audio_error;break;}
        if(captured.closed && !captured.queued_samples) {result.end=CableEnd::capture_eof;break;}
        if(unexpected_playback_end.load()) {result.end=CableEnd::playback_eof;break;}
        if(!playback.joinable() && result.consumed_samples>=input_preroll &&
           result.consumed_samples<input_limit() && !stop.stop_requested() && Clock::now()<options.deadline)
            start_playback();
    }
    if(result.end==CableEnd::cancelled && (timed_out.load() || Clock::now()>=options.deadline))
        result.end=CableEnd::wall_limit;
    if(output_limit.load()&&result.end!=CableEnd::receiver)result.end=CableEnd::audio_limit;
    phase.store(CablePhase::closing);publish_progress();
    audio_stop.request_stop();
    if(playback.joinable())playback.join();
    capture.join();
    watchdog.request_stop();watchdog.join();
    const auto captured=receive_queue->status();
    result.peak_samples=captured.peak_samples;
    result.pending_samples=captured.queued_samples;
    result.playback_workspace_bytes=playback_workspace;
    result.workspace_bytes+=result.playback_workspace_bytes;
    result.transmitted_samples=transmitted.load();result.captured_samples=captured_samples.load();
    result.transmitted_source_bits=transmitted_source_bits.load();
    result.first_source_block_complete=first_source_block_complete.load();
    result.capture_sample_rate=capture_rate.load();
    if(captured.overflow)result.error="capture FIFO overflow; sample time was lost";
    else if(!captured.error.empty())result.error="capture: "+captured.error;
    else if(!playback_error.empty())result.error="playback: "+playback_error;
    if(!result.error.empty())result.end=CableEnd::audio_error;
    else if(timed_out.load())result.end=CableEnd::wall_limit;
    else if(unexpected_playback_end.load())result.end=CableEnd::playback_eof;
    else if(result.end==CableEnd::receiver_failure)result.error=std::move(receiver_error);
    // The transport watchdog has joined. Cancel pending receiver work on
    // unsuccessful transport ends before the caller closes its DSP stream.
    if(result.end!=CableEnd::receiver)receiver_stop.request_stop();
    return result;
}

} // namespace datapump::fast::detail
