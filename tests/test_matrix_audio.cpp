#include "datapump/audio.hpp"
#include "datapump/audio_output.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/preview.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/matrix/radio.hpp"
#include "datapump/resampler.hpp"
#include "datapump/station_clock.hpp"
#include "datapump/satellite/monitor.hpp"
#include "datapump/satellite/so50.hpp"
#include "fixture_satellite_radio.hpp"
#include "../src/matrix/tone_observation.hpp"
#include "../src/matrix/fm_exciter.hpp"
#include "../src/matrix/fm_relay.hpp"
#include "../src/search_fft.hpp"
#include "../src/gui/matrix/satellite_if_plan.hpp"
#include "../src/gui/matrix/satellite_link.hpp"
#include "datapump/matrix/console_if.hpp"
#include "../src/matrix/satellite_if.hpp"
#include "../src/matrix/capture_dating.hpp"

#include <algorithm>
#include <ranges>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <exception>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <numbers>
#include <numeric>
#include <optional>
#include <random>
#include <span>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {
std::vector<std::vector<float>> transmitted;
std::vector<float> interrupted_opening_pcm;
// At 62.5 Bd the second interleaved lane starts at PCM frame 24,576.
constexpr std::size_t coded_opening_frames = 32'768;
std::vector<double> playback_epochs;
bool reject_utc_playback = false;
double playback_schedule_lead = .5;
std::vector<float> captured;
struct StreamingCaptureFixture {
    std::size_t frames;
    std::function<void(std::span<float>, std::size_t)> fill;
};
std::optional<StreamingCaptureFixture> streaming_capture;
struct NoisePlaybackFixture {
    std::size_t remaining_frames;
    std::stop_source stop;
};
std::optional<NoisePlaybackFixture> noise_playback;
std::function<void(std::size_t)> playback_power_update;
struct CaptureFixtureSegment {
    std::size_t first_frame;
    std::optional<datapump::matrix::UtcTime> utc;
    bool discontinuity = false;
    double source_step = 1.;
};
std::vector<CaptureFixtureSegment> capture_segments;
std::function<void(std::size_t)> capture_fixture_step;
double playback_passband = 24000;
double capture_passband = 4000;
std::atomic<unsigned> captures_started{0};
std::atomic<unsigned> playback_calls{0};
float playback_peak = 0;
std::atomic<std::uint64_t> processed_iq_samples{0};
std::atomic<std::uint64_t> monitored_iq_samples{0};
std::atomic<bool> held_tx_observer_entered{false};
std::atomic<bool> held_tx_rendered{false};
constexpr std::uint32_t rate = 48000;
constexpr std::uint32_t vhf_hardware_rate = 44100;
constexpr double vhf_capture_passband = 19'845.;
auto fixture_iq_rate = std::uint32_t(datapump::matrix::sample_rate);

void append_quiet(std::vector<float>& pcm, std::size_t samples) {
    pcm.resize(pcm.size() + samples, 0.f);
}

datapump::matrix::UtcTime scheduled_data_time(const datapump::matrix::Profile& profile,
                                               std::size_t helper_lead = 0) {
    using namespace std::chrono;
    using namespace datapump::matrix;
    const auto data_seconds = playback_epochs.back() + double(helper_lead) / profile.iq_rate();
    const auto period = profile.utc_opening_period();
    const auto tick = std::llround(data_seconds / duration<double>(period).count());
    const UtcTime opening(period * tick);
    if (std::abs(data_seconds - duration<double>(opening.time_since_epoch()).count()) > 1e-6)
        throw std::runtime_error("Matrix playback did not schedule DATA on the waveform's UTC opening grid");
    return opening;
}

datapump::matrix::Schedule expected_utc_schedule(const datapump::matrix::Profile& profile,
                                                 const datapump::Crypto& key, datapump::matrix::UtcTime data_start,
                                                 std::size_t word) {
    using namespace datapump::matrix;
    if (!word) return make_utc_opening_schedule(profile, key, utc_opening_address(data_start, profile));
    return make_schedule(profile, key, utc_transmit_word_address(profile, data_start, word));
}

template<class ScheduleAt, class PayloadAt>
datapump::matrix::DataNeighbors expected_neighbors(std::size_t word, bool previous, bool next,
                                                   const ScheduleAt& schedule_at, const PayloadAt& payload_at) {
    using namespace datapump::matrix;
    DataNeighbors adjacent{previous, next};
    const auto endpoint = [&](std::size_t index, bool first) {
        const auto schedule = schedule_at(index);
        const auto& tone = first ? schedule.tones.front() : schedule.tones.back();
        return DataTone{tone.position[payload_at(index) ^ schedule.word_mask], tone.phase_quarters};
    };
    if (previous) adjacent.previous_tone = endpoint(word - 1, false);
    if (next) adjacent.next_tone = endpoint(word + 1, true);
    return adjacent;
}

datapump::matrix::DataNeighbors expected_train_neighbors(const datapump::matrix::Profile& profile,
        const datapump::Crypto& key, std::span<const std::uint16_t> payloads, std::size_t word,
        std::uint64_t first_ordinal = 0, std::optional<datapump::matrix::UtcTime> opening = {}) {
    using namespace datapump::matrix;
    return expected_neighbors(word, word && payloads[word - 1] != quiet_transmit_slot,
        word + 1 < payloads.size() && payloads[word + 1] != quiet_transmit_slot,
        [&](std::size_t index) {
            return opening ? expected_utc_schedule(profile, key, *opening, index) :
                make_schedule(profile, key, first_ordinal + index * profile.address_step());
        }, [&](std::size_t index) { return payloads[index]; });
}

void request_playback_data_time(datapump::matrix::UtcTime start, double advance_seconds = 1.5) {
    using namespace std::chrono;
    const auto now = time_point_cast<nanoseconds>(system_clock::now());
    playback_schedule_lead = duration<double>(start - now).count() - advance_seconds;
}

std::vector<float> make_capture() {
    if (transmitted.size() != 2) throw std::runtime_error("expected two Matrix transmit calls");
    const std::size_t block_audio = datapump::matrix::Profile{.copies = 1}.block_samples() * 15;
    std::vector<float> result;
    // 137 audio samples is 9 + 2/15 Matrix input samples. The second episode
    // follows closure after a 713-sample extra gap, which is not a slot multiple.
    append_quiet(result, 137);
    result.insert(result.end(), transmitted[0].begin(), transmitted[0].end());
    append_quiet(result, 2 * block_audio + 713);
    result.insert(result.end(), transmitted[1].begin(), transmitted[1].end());
    // Finish observing both quiet blocks, the receiver's latest tracking
    // aperture and the audio converter's right-hand support.
    append_quiet(result, 2 * block_audio + rate / 3);

    std::mt19937 generator(0x4d617472);
    std::normal_distribution<float> noise(0.f, 0.0012f);
    for (auto& sample : result) sample += noise(generator);
    return result;
}

void require_full_tx_monitor(std::span<const datapump::matrix::CaptureRow> rows,
                             std::size_t produced_pcm) {
    using namespace datapump::matrix;
    const auto expected = (produced_pcm * fixture_iq_rate + audio_rate - 1) / audio_rate;
    std::size_t observed = 0;
    for (const auto& row : rows) {
        if (row.gap_before || row.first_sample != observed || observed >= expected ||
            row.sample_count != std::min<std::size_t>(cell_samples, expected - observed))
            throw std::runtime_error("Matrix TX observation lost its logical PCM coordinates");
        observed += row.sample_count;
    }
    if (observed != expected)
        throw std::runtime_error("Matrix TX observation did not finish at the produced PCM endpoint");
}

void require_tx_progress(std::span<const std::pair<std::uint64_t, std::uint64_t>> progress,
                         std::uint64_t produced_pcm) {
    if (progress.size() < 2 || progress.front().first != 0 || progress.back().first != produced_pcm)
        throw std::runtime_error("Matrix TX progress missed the actual playback endpoints");
    for (std::size_t i = 0; i < progress.size(); ++i) {
        if (progress[i].second != produced_pcm || (i && progress[i].first <= progress[i - 1].first))
            throw std::runtime_error("Matrix TX progress did not count monotonically against the actual PCM length");
    }
}

void require_playback_gain(float unity_peak, double gain) {
    if (unity_peak <= 0 || std::abs(playback_peak - unity_peak * gain) > 2. / 32767 ||
        transmitted.back() != transmitted[transmitted.size() - 2])
        throw std::runtime_error("Matrix TX volume did not scale device PCM independently of logical PCM");
}
}

namespace datapump::audio {
double minimum_lead_seconds() { return playback_schedule_lead; }

void schedule_output(double epoch, std::stop_token stop) {
    if (stop.stop_requested() || reject_utc_playback)
        throw datapump::Error("fixture UTC playback rejected");
    const auto now = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    if (epoch < now + minimum_lead_seconds())
        throw datapump::Error("fixture UTC playback missed its deadline");
    playback_epochs.push_back(epoch);
}

void playback(std::uint32_t logical_rate, const std::string& device,
              const PlaybackCallback& next, std::stop_token stop,
              StreamFormatCallback on_format, double gain, ChannelMode channels) {
    if (logical_rate != rate) throw datapump::Error("unexpected Matrix playback rate");
    StreamFormat format;
    format.logical_rate = logical_rate;
    format.hardware_rate = logical_rate;
    format.usable_passband_hz = playback_passband;
    if (on_format) on_format(format);
    ++playback_calls;
    std::vector<float> samples(4096);
    std::array<std::int16_t, 4096> pcm{};
    PlaybackOutput output(rate, {}, gain);
    std::vector<float> rendered;
    for (;;) {
        if (stop.stop_requested()) throw datapump::Error("fixture playback cancelled");
        if (playback_power_update) playback_power_update(rendered.size());
        const auto count = next(samples);
        if (!count) break;
        output.pack_s16(std::span(samples).first(count), pcm, 1, channels);
        for (const auto sample : std::span(pcm).first(count))
            playback_peak = std::max(playback_peak, std::abs(sample) / 32767.f);
        rendered.insert(rendered.end(), samples.begin(), samples.begin() + count);
        if (noise_playback) {
            if (count >= noise_playback->remaining_frames) {
                noise_playback->stop.request_stop();
                break;
            }
            noise_playback->remaining_frames -= count;
        }
        if (device == "interrupted-opening-fixture" ||
            (device == "interrupted-coded-fixture" && rendered.size() >= coded_opening_frames)) {
            interrupted_opening_pcm = std::move(rendered);
            throw datapump::Error("fixture interrupted UTC playback during the opening word");
        }
        const auto rendered_iq = rendered.size() * fixture_iq_rate / rate;
        constexpr std::size_t ahead = 4 * datapump::matrix::cell_samples;
        if (device == "monitored-fixture") {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            while (rendered_iq > monitored_iq_samples.load() + ahead) {
                if (std::chrono::steady_clock::now() >= deadline)
                    throw datapump::Error("Matrix TX scope did not keep up with the paced fixture");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        if (device == "held-monitor-fixture" && rendered_iq >= ahead) {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            while (!held_tx_observer_entered.load()) {
                if (std::chrono::steady_clock::now() >= deadline)
                    throw datapump::Error("Matrix TX did not publish an observation before playback ended");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
    }
    if (device == "held-monitor-fixture") held_tx_rendered.store(true);
    transmitted.push_back(std::move(rendered));
}

void capture(std::uint32_t logical_rate, const std::string& device,
             const CaptureCallback& on_chunk, std::stop_token stop,
             StreamFormatCallback on_format, Options options) {
    ++captures_started;
    // Each capture starts a new receiver sample calendar and may use a
    // different IQ rate from the preceding fixture.
    processed_iq_samples.store(0, std::memory_order_relaxed);
    if (logical_rate != rate) throw datapump::Error("unexpected Matrix capture rate");
    StreamFormat format;
    format.logical_rate = logical_rate;
    format.hardware_rate = device == "low-nyquist-fixture" ? 32000 :
        device == "vhf-cb-44100-fixture" ? vhf_hardware_rate : logical_rate;
    format.usable_passband_hz = capture_passband;
    format.capture_callback_may_block = device == "sub9-buffered-fixture" || device == "satellite-if-fixture";
    if (device == "satellite-if-fixture" && options.resampling_band != ResamplingBand::wide_audio)
        throw datapump::Error("Matrix IF capture did not request the wide audio converter");
    if (device == "vhf-cb-44100-fixture" && options.resampling_band != ResamplingBand::wide_audio)
        throw datapump::Error("Matrix VHF CB capture did not request the wide audio converter");
    if (on_format) on_format(format);
    const bool dated_fixture = !capture_segments.empty();
    if (options.request_capture_timing != dated_fixture || options.request_host_capture_timing != dated_fixture)
        throw datapump::Error("Matrix requested capture dates for the wrong waveform mode");
    if (device == "oversized-capture-packet-fixture") {
        // A double-length callback exceeds the Matrix packet limit even
        // when the converter thread has already drained the queue.
        const std::array<float, rate / 10> pcm{};
        if (on_chunk(pcm)) throw datapump::Error("Matrix accepted an oversized capture packet");
        return;
    }
    if (device == "provider-overrun-fixture") throw datapump::Error("audio capture overrun");
    const auto total_frames = streaming_capture ? streaming_capture->frames : captured.size();
    std::size_t cursor = 0;
    std::size_t segment_index = 0;
    constexpr std::size_t chunk_size = rate / 20;
    std::array<float, chunk_size> storage;
    while (cursor < total_frames) {
        if (stop.stop_requested()) throw datapump::Error("fixture capture cancelled");
        if (capture_fixture_step) capture_fixture_step(cursor);
        auto count = std::min(chunk_size, total_frames - cursor);
        const CaptureFixtureSegment* segment = nullptr;
        if (!capture_segments.empty()) {
            if (segment_index + 1 < capture_segments.size() &&
                cursor == capture_segments[segment_index + 1].first_frame)
                ++segment_index;
            segment = &capture_segments[segment_index];
            if (segment_index + 1 < capture_segments.size())
                count = std::min(count, capture_segments[segment_index + 1].first_frame - cursor);
            // The first chunk alone cannot produce any filtered IQ yet.
            if (cursor == segment->first_frame && segment->utc) count = std::min<std::size_t>(count, 7);
        }
        const auto capture_end_iq = (cursor + count) * fixture_iq_rate / rate;
        const auto pacing_deadline = std::chrono::steady_clock::now() + std::chrono::minutes(3);
        while (capture_end_iq > processed_iq_samples.load(std::memory_order_relaxed) + fixture_iq_rate) {
            if (stop.stop_requested()) throw datapump::Error("fixture capture cancelled");
            if (std::chrono::steady_clock::now() >= pacing_deadline)
                throw datapump::Error("Matrix receiver did not keep up with the bounded fixture source");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (segment) {
            if (segment->utc) {
                const auto seconds = std::chrono::duration<long double>(segment->utc->time_since_epoch()).count() +
                    static_cast<long double>(cursor - segment->first_frame) / (rate * segment->source_step);
                options.capture_timing({seconds, .0005, 1. / (rate * segment->source_step), TimingQuality::bounded});
            } else if (segment->discontinuity && cursor == segment->first_frame) {
                // A notification must clear even an unconsumed prior stamp.
                options.capture_timing({8756.L, .0005, 1. / rate, TimingQuality::bounded});
                options.capture_discontinuity();
            }
        }
        if (streaming_capture) {
            const auto pcm = std::span(storage).first(count);
            streaming_capture->fill(pcm, cursor);
            if(options.capture_monitor)options.capture_monitor(pcm,format.hardware_rate);
            if (!on_chunk(pcm)) return;
        } else {
            const auto pcm=std::span(captured).subspan(cursor, count);
            if(device=="observer-gap-fixture"&&cursor==chunk_size)options.capture_discontinuity();
            if(options.capture_monitor)options.capture_monitor(pcm,format.hardware_rate);
            if (!on_chunk(pcm)) return;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        cursor += count;
    }
    if (device == "disconnected-capture-fixture")
        throw datapump::Error("audio capture read failed: No such device");
}
}

namespace {
void require_passive_capture_observer() {
    using namespace datapump;
    using namespace datapump::matrix;
    const auto key=Crypto::amateur();
    Search search;search.compute=Compute::cpu;search.workers=1;
    search.keep_detector=false;search.spread=false;
    captured.assign(rate/5,.0125f);
    for(const bool gap:{false,true}) {
        std::vector<std::pair<std::size_t,std::uint32_t>> events;
        std::vector<float> pcm;
        listen(Profile{},key,search,gap?"observer-gap-fixture":"fixture",{}, {}, {}, {},
            [&](std::span<const float> block,std::uint32_t hz) {
                events.emplace_back(block.size(),hz);pcm.insert(pcm.end(),block.begin(),block.end());
                if(!block.empty())throw Error("passive observer fixture failure");
            });
        if(events.empty()||events.front()!=std::pair<std::size_t,std::uint32_t>{0,rate}||
            events.back()!=std::pair<std::size_t,std::uint32_t>{0,0}||pcm!=captured||
            std::count(events.begin(),events.end(),std::pair<std::size_t,std::uint32_t>{0,rate})!=(gap?2:1))
            throw Error("Matrix passive capture observer lost PCM, a gap, or a stream boundary");
    }
    std::vector<std::uint32_t> boundaries;
    bool overflow=false;
    try {
        listen(Profile{},key,search,"provider-overrun-fixture",{}, {}, {}, {},
            [&](std::span<const float> block,std::uint32_t hz){if(block.empty())boundaries.push_back(hz);});
    }catch(const CaptureOverflow&){overflow=true;}
    if(!overflow||boundaries!=std::vector<std::uint32_t>{rate,0})
        throw Error("Matrix passive observer changed capture-overflow failure or missed closure");
    captured.clear();
}
void require_calibrated_capture() {
    using namespace datapump;
    using namespace datapump::matrix;
    const Profile profile;
    const auto key = Crypto::amateur();
    Search search;
    search.compute = Compute::cpu;
    search.workers = 1;
    search.keep_detector = search.spread = false;
    const auto listen_to = [&](ReceiveCalibration calibration, const audio::ReceiveTuning& tuning,
                               const Observe& observe, const audio::CaptureMonitor& raw) {
        listen(profile, key, search, "fixture", {}, {}, {}, observe, raw, false, tuning,
               audio::ChannelMode::left_mono, calibration);
    };
    const auto before = captures_started.load();
    for (const auto invalid : {ReceiveCalibration{201, 0}, ReceiveCalibration{0, -2001},
                               ReceiveCalibration{0, std::numeric_limits<double>::quiet_NaN()}}) {
        try {
            listen_to(invalid, {}, {}, {});
            throw std::runtime_error("Matrix accepted an invalid calibration");
        } catch (const Error& error) {
            if (std::string_view(error.what()) != "Invalid Matrix receive calibration") throw;
        }
    }
    if (captures_started.load() != before) throw std::runtime_error("Invalid calibration opened audio");
    try {
        listen_to({0, 1500}, {}, {}, {});
        throw std::runtime_error("Matrix accepted a calibration shifting the input through DC");
    } catch (const Error& error) {
        if (!std::string_view(error.what()).starts_with("Selected audio device cannot pass")) throw;
    }
    // Independent physical-time tone, first at a fixed dial, then with a
    // dated Doppler ramp and a generation change that resets both resamplers.
    constexpr double offset = 347.25, amplitude = .2, tau = 2 * std::numbers::pi;
    constexpr auto epoch = 12345;
    for (const bool tracked : {false, true}) {
        const double ppm = tracked ? -180. : 200., shift = tracked ? -67. : 53.;
        const double step = 1. + ppm / 1.e6, slope = tracked ? 125. : 0.;
        audio::ReceiveTuning tuning;
        if (tracked) {
            capture_segments = {{0, UtcTime{std::chrono::seconds{epoch}}, false, step}};
            tuning = [=](double utc) -> std::optional<audio::TuningSegment> {
                const double elapsed = utc - epoch;
                const bool early = elapsed < .39;
                return audio::TuningSegment{slope * elapsed, slope, epoch + (early ? .39 : 1.), early ? 1u : 2u};
            };
        }
        captured.resize(4 * rate / 5);
        for (std::size_t i = 0; i < captured.size(); ++i) {
            const double t = i / (rate * step);
            const double cycles = t * (profile.receive_audio_center_hz() + offset - shift + .5 * slope * t);
            captured[i] = static_cast<float>(amplitude * std::cos(tau * cycles));
        }
        std::vector<float> raw;
        std::vector<CaptureRow> rows;
        listen_to({ppm, shift}, tuning, [&](CaptureRow row) { rows.push_back(std::move(row)); },
            [&](std::span<const float> samples, std::uint32_t) { raw.insert(raw.end(), samples.begin(), samples.end()); });
        if (raw != captured || rows.size() < 4 ||
            std::ranges::count(rows, true, &CaptureRow::gap_before) != (tracked ? 1 : 0))
            throw std::runtime_error("Matrix calibration altered native PCM or lost its IQ segment boundary");
        for (const auto& row : rows) {
            // Relative phase is observable even after the retune reset.
            const auto first = row.iq[64];
            if (std::abs(std::abs(first) - amplitude) > .001)
                throw std::runtime_error("Matrix calibration lost the received tone");
            for (std::size_t i = 65; i < row.sample_count; ++i) {
                const double phase = tau * offset * (i - 64) / profile.iq_rate_hz();
                if (std::abs(row.iq[i] - first * Sample(std::polar(1., phase))) > .001f)
                    throw std::runtime_error("Matrix did not recover the calibrated frequency and IQ clock");
            }
        }
        captured.clear();
        capture_segments.clear();
    }
}
void require_capture_overflow_report() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    Search search;
    search.compute = Compute::cpu;
    search.workers = 1;
    for (const auto device : {"oversized-capture-packet-fixture", "provider-overrun-fixture"}) {
        bool ready = false;
        bool overflowed = false;
        try {
            listen(Profile{}, key, search, device, {}, [&] { ready = true; });
        } catch (const CaptureOverflow&) {
            overflowed = true;
        }
        if (!ready || !overflowed)
            throw std::runtime_error(std::string("Matrix did not report a typed receive overflow for ") + device);
    }
}

void require_sub9_audio() {
    using namespace datapump;
    using namespace datapump::matrix;
    constexpr double center = 8125.15;
    const Profile profile{.copies = 1, .cells_per_tone = 20, .waveform = Waveform::sub9,
        .audio_carrier_hz = center};
    auto key = Crypto::amateur();

    // Both fixed and shortened Sub9 playback start in one bounded PCM
    // callback. The fixture interrupts after the first chunk.
    for (const auto cells : {sub9_tone_holds.front(), sub9_cells_per_tone}) {
        auto playback = profile;
        playback.cells_per_tone = cells;
        std::uint64_t total_pcm = 0;
        bool interrupted = false;
        try {
            transmit(playback, key, 0, std::uint16_t{173}, "interrupted-opening-fixture", .25f,
                {}, {}, {}, [&](std::uint64_t, std::uint64_t total) { total_pcm = total; });
        } catch (const Error& failure) {
            interrupted = std::string_view(failure.what()) == "fixture interrupted UTC playback during the opening word";
        }
        const auto expected_pcm = std::uint64_t{6400} * cells * rate;
        if (!interrupted || interrupted_opening_pcm.size() != 4096 || total_pcm != expected_pcm)
            throw std::runtime_error("Matrix Sub9 direct PCM waveform lost exact duration or bounded playback");
        interrupted_opening_pcm.clear();
    }

    // Observe a physical FFT cell without synthesizing a full 35-hour word.
    // The raised carrier and a fractional tune offset expose phase resets
    // across both misaligned PCM chunks and whole audio seconds.
    constexpr auto tau = 2 * std::numbers::pi;
    constexpr double offset = .010, amplitude = .2;
    streaming_capture = StreamingCaptureFixture{profile.audio_samples(cell_samples) + 35 * rate,
        [=](std::span<float> pcm, std::size_t first) {
            for (std::size_t i = 0; i < pcm.size(); ++i)
                pcm[i] = static_cast<float>(amplitude * std::cos(tau * ((center + offset) * (first + i)) / rate));
        }};
    const auto prior_iq_rate = fixture_iq_rate;
    const auto prior_band = capture_passband;
    fixture_iq_rate = 0; // The bounded PCM queue paces this buffered provider.
    capture_passband = 9000.;
    Search search;
    search.ordinal_count = 1;
    search.carrier_radius_hz = .05f;
    search.workers = 1;
    search.compute = Compute::cpu;
    search.keep_detector = false;
    std::vector<CaptureRow> rows;
    listen(profile, key, search, "sub9-buffered-fixture", {}, {}, {}, [&](CaptureRow row) {
        rows.push_back(std::move(row));
    });
    capture_passband = prior_band;
    fixture_iq_rate = prior_iq_rate;
    streaming_capture.reset();
    if (rows.size() != 1 || rows[0].first_sample != 0 || rows[0].sample_count != cell_samples ||
        rows[0].wide_power_db.size() != cell_samples)
        throw std::runtime_error("Matrix Sub9 did not capture one 200-second 512-point FFT cell");
    const auto& row = rows[0];
    const auto peak = std::ranges::max_element(row.power_db) - row.power_db.begin();
    if (peak != grid_positions / 2 + 2)
        throw std::runtime_error("Matrix Sub9 did not preserve 5 mHz FFT spacing on captured PCM");
    for (std::size_t i = 128; i < row.sample_count; ++i) {
        const auto cycles = (offset / profile.iq_rate_hz()) * i;
        if (std::abs(row.iq[i] - Sample(std::polar(amplitude, tau * cycles))) > 1.e-3f)
            throw std::runtime_error("Matrix Sub9 IQ rate, passband or fractional carrier phase is inaccurate");
    }
}

void require_utc_capture() {
    using namespace std::chrono;
    using namespace datapump;
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .address_mode = AddressMode::utc};
    const auto key = Crypto::amateur();
    // Even starts inside their word buckets, with a distinct phase from the
    // bucket boundary. The sample loop must not reconstruct that boundary.
    const UtcTime first_data(seconds(1'700'000'002));
    const auto second_data = first_data + seconds(400);
    const auto first_address = utc_transmit_word_address(profile, first_data, 0);
    const auto first_suffix = utc_transmit_word_address(profile, first_data, 1);
    const auto second_address = utc_transmit_word_address(profile, second_data, 0);
    constexpr auto left_pcm = 137;
    constexpr std::array payloads{std::uint16_t(0x016a), std::uint16_t(0x00a7), std::uint16_t(0x028e)};
    captured.clear();
    const auto append_episode = [&](UtcTime data_start, std::span<const std::uint16_t> words, milliseconds clock_offset) {
        const auto capture_start = data_start + clock_offset -
            duration_cast<nanoseconds>(duration<long double>(static_cast<long double>(left_pcm) / rate));
        capture_segments.push_back({captured.size(), capture_start});
        append_quiet(captured, left_pcm);
        for (std::size_t word = 0; word < words.size(); ++word) {
            const auto pcm = modulate_audio(profile, expected_utc_schedule(profile, key, data_start, word),
                words[word], .22f, profile.audio_samples(profile.word_offset(first_address, word)),
                expected_train_neighbors(profile, key, words, word, 0, data_start));
            captured.insert(captured.end(), pcm.begin(), pcm.end());
        }
        append_quiet(captured, profile.block_samples() * (audio_rate / sample_rate) + rate);
        return capture_start;
    };
    const auto first_start = append_episode(first_data, std::span(payloads).first(2), milliseconds(5980));
    const auto capture_time = [&](std::size_t frame) {
        return first_start + duration_cast<nanoseconds>(duration<long double>(static_cast<long double>(frame) / rate));
    };
    const auto second_word_start = left_pcm + profile.block_samples() * (audio_rate / sample_rate);
    const auto short_fade = second_word_start + rate / 2;
    const auto short_recovery = short_fade + rate / 2;
    const auto sustained_fade = short_recovery + rate / 4;
    const auto sustained_recovery = 2 * second_word_start - left_pcm + rate / 2;
    capture_segments.push_back({short_fade, {}});
    capture_segments.push_back({short_recovery, capture_time(short_recovery)});
    capture_segments.push_back({sustained_fade, {}});
    capture_segments.push_back({sustained_recovery, capture_time(sustained_recovery)});
    // No provider gap notification here. A large dated clock change must
    // invalidate the old anchor before interpreting this new audio segment.
    append_episode(second_data, std::span(payloads).last(1), milliseconds(-5980));
    capture_segments.push_back({captured.size(), {}, true});
    append_quiet(captured, rate / 3);

    Search search;
    search.compute = Compute::cpu;
    search.carrier_radius_hz = 1.5625f;
    search.keep_detector = false;
    search.spread = false;
    search.workers = 2;
    std::vector<std::uint16_t> words;
    std::vector<std::uint64_t> addresses;
    std::vector<CaptureUtcSource> timing_sources;
    bool tracked_during_fade = false;
    unsigned closures = 0;
    listen(profile, key, search, "fixture", [&](SessionUpdate result) {
        processed_iq_samples.store(result.processing.received);
        const auto source = result.processing.capture_utc_source;
        if (timing_sources.empty() || timing_sources.back() != source) timing_sources.push_back(source);
        for (const auto& receipt : result.receipts) {
            if (receipt.decision == Decision::data && receipt.payload) {
                words.push_back(*receipt.payload);
                addresses.push_back(receipt.ordinal);
                if (receipt.ordinal == first_suffix)
                    tracked_during_fade = source == CaptureUtcSource::ingress_estimate && !receipt.acquired;
            }
            if (receipt.decision == Decision::complete) ++closures;
        }
    });
    capture_segments.clear();
    if (words != std::vector(payloads.begin(), payloads.end()) ||
        addresses != std::vector{first_address, first_suffix, second_address} || closures != 2)
        throw std::runtime_error("Matrix live UTC capture did not independently acquire both dated episodes");
    if (!tracked_during_fade)
        throw std::runtime_error("Matrix live UTC capture lost DATA lock when provider dates expired");
    if (timing_sources != std::vector{CaptureUtcSource::provider_timestamp, CaptureUtcSource::ingress_estimate,
                                     CaptureUtcSource::provider_timestamp, CaptureUtcSource::unavailable,
                                     CaptureUtcSource::ingress_estimate})
        throw std::runtime_error("Matrix live UTC capture mishandled muted, renewed, or discontinuous provider dates");
}

void require_quiet_preset_audio() {
    using namespace datapump;
    using namespace datapump::matrix;
    const auto key = Crypto::amateur();
    for (bool eme : {false, true}) {
        const LinkInputs inputs = eme ?
            LinkInputs{.transmit_dbm = 30 + 10 * std::log10(1500.), .path_loss_db = 186., .noise_dbm_hz = -178.,
                       .shift_hz = 5.8e9, .shift_oscillator = "gpsdo-xo", .spread = "eme-focused",
                       .oscillator_environment = OscillatorEnvironment::verified_lock} :
            LinkInputs{.transmit_dbm = 30., .path_loss_db = 4.21, .noise_dbm_hz = -73.5, .reserve_db = 60.,
                       .shift_oscillator = "crystal", .spread = "none"};
        // This fixture exercises the ordinary phase-coherent opening gate.
        // Keep it on the existing 62.5 Hz one-cell modem while Auto also
        // tests the independent-symbol MFSK receiver elsewhere.
        const auto plan = plan_link(inputs, Profile{.address_mode = AddressMode::utc}, Waveform::fast_62);
        if (!plan.fits) throw std::runtime_error("Matrix quiet PCM preset failed planning");
        auto search = plan.search;
        search.compute = Compute::cpu;
        search.workers = 2;
        // Exercise the second gate frequently through live downmix, filtering
        // and interpolation. Only the provisional nomination cutoff is relaxed.
        search.coherent_cutoff = 9.f;
        fixture_iq_rate = plan.profile.iq_rate();
        const auto frames = plan.profile.audio_samples(plan.profile.block_samples()) + rate;
        for (bool colored : {false, true}) {
            std::mt19937 random(1543 + 2 * eme + colored);
            std::normal_distribution<float> noise(0.f, .01f);
            float previous = 0.f;
            streaming_capture = StreamingCaptureFixture{frames, [&](std::span<float> pcm, std::size_t first) {
                for (auto& sample : pcm) {
                    const float innovation = noise(random);
                    sample = colored ? innovation + .5f * previous : innovation;
                    if (colored && first % 19313 == 431) sample += .4f;
                    previous = innovation;
                    ++first;
                }
            }};
            capture_segments = {{0, UtcTime{std::chrono::seconds{1'800'000'000}}}};
            Processing stats;
            unsigned admissions = 0;
            listen(plan.profile, key, search, "fixture", [&](SessionUpdate update) {
                processed_iq_samples.store(update.processing.received);
                stats = std::move(update.processing);
                for (const auto& receipt : update.receipts)
                    if (receipt.decision == Decision::data || receipt.decision == Decision::complete) ++admissions;
            });
            streaming_capture.reset();
            capture_segments.clear();
            const auto checked = stats.coherent_opening_verification.assignments;
            if (admissions || stats.input_gaps || stats.acquisition_exhausted ||
                stats.scored_through < stats.acquisition_fill_samples + fixture_iq_rate / 2 ||
                !checked || checked != stats.coherent_opening_rejections)
                throw std::runtime_error("Matrix PCM noise opened DATA or did not exercise coherent verification");
            std::cout << (eme ? "EME" : "Acoustic") << (colored ? " colored/impulsive" : " white")
                      << " PCM rejected " << checked << " coherent nominees in "
                      << double(stats.scored_through - stats.acquisition_fill_samples) / fixture_iq_rate << " s\n";
        }
    }
    fixture_iq_rate = sample_rate;
}

void require_continuous_carrier_noise() {
    using namespace datapump;
    using namespace datapump::matrix;
    Profile profile{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                    .rf_shift_hz = 14e6, .coded_mfsk = true, .mfsk_looks = 1};
    configure_fhss(profile, Fhss{.mode = FhssMode::list, .dwell_ms = 4000,
                                 .shifts_hz = {14e6, 14.1e6, 14.2e6}});
    for (bool calibrated : {false, true}) {
        CarrierSettings carrier{.data_watts = .002, .helper_watts = .1, .callsign = "N0TEST",
                                .aux_only = calibrated ? "4W" : "Off"};
        const auto beacon_key = Crypto::amateur();
        std::optional<RadioPower> power;
        if (calibrated) {
            power.emplace();
            power->fsk_watts = carrier.data_watts;
            power->carrier = carrier;
        }
        RadioDriveReport report;
        const auto calls = playback_calls.load();
        const auto epochs = playback_epochs.size();
        std::optional<Crypto> disposable;
        PlaybackFhssSchedule schedule;
        noise_playback.emplace(6 * rate);
        transmit_noise(profile, "fixture", .7f, power, report, noise_playback->stop.get_token(),
            {}, {}, [](auto, auto total) {
                if (total) throw std::runtime_error("Matrix noise exposed an artificial ending");
            }, 1., [&](const Crypto& key, const PlaybackFhssSchedule& value) {
                if (disposable || value.words || !value.utc_opening)
                    throw std::runtime_error("Matrix noise reset its hopping schedule");
                disposable = key;
                schedule = value;
            }, calibrated ? std::nullopt : std::optional{carrier});
        if (playback_calls.load() != calls+1 || playback_epochs.size() != epochs+1 || !disposable ||
            (calibrated && (!report.supported || !report.helper_mean_watts)))
            throw std::runtime_error("Matrix noise did not retain the configured carrier for one playback");
        const auto start = utc_opening_time(*schedule.utc_opening, profile);
        const CarrierWaveform expected(profile, carrier, schedule.ordinal, std::nullopt, start, &beacon_key);
        const double gain = calibrated ? double(float(std::sqrt(power->fsk_watts / power->calibrated_pep_watts))) :
            .7f / (1 + expected.peak_amplitude());
        const auto& pcm = transmitted.back();
        std::size_t first = 0;
        for (std::size_t word = 0; first < pcm.size(); ++word) {
            const auto bytes = disposable->stream(StreamPurpose::Scrambler, word, 0, 2);
            const auto data = std::uint16_t((bytes[0] | (unsigned(bytes[1]) << 8)) & 1023u);
            const auto plan = expected_utc_schedule(profile, *disposable, start, word);
            const auto adjacent = expected_neighbors(word, word > 0, true,
                [&](std::size_t index) { return expected_utc_schedule(profile, *disposable, start, index); },
                [&](std::size_t index) {
                    const auto bytes = disposable->stream(StreamPurpose::Scrambler, index, 0, 2);
                    return std::uint16_t((bytes[0] | (unsigned(bytes[1]) << 8)) & 1023);
                });
            AudioWaveform random(profile, plan, data, float(gain), first, adjacent);
            std::vector<float> fsk(std::min(random.size_samples(), pcm.size()-first));
            if (random.render(fsk, 0) != fsk.size() || fsk.empty())
                throw std::runtime_error("Matrix noise reference word did not advance");
            // Sample both within a shared dwell and across a real retune.
            for (std::size_t i = 0; i < fsk.size(); i += 29) {
                const auto frame = first+i;
                const auto value = expected.sample(double(frame)*profile.iq_rate_hz()/rate);
                const auto phase = 2*std::numbers::pi*profile.transmit_audio_center_hz()*frame/rate;
                const auto composite = fsk[i] + gain*(value*std::polar(1.,phase)).real();
                if (std::abs(composite - pcm[frame]) > 1.e-5)
                    throw std::runtime_error("Matrix noise altered DATA gain, word phase or Helper/Aux timing");
            }
            first += fsk.size();
        }
        noise_playback.reset();
    }
}

void require_noise_playback() {
    using namespace datapump;
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62,
                          .rf_shift_hz = 14e6, .fec_channel = 7};
    const auto frames = profile.audio_samples(profile.block_samples());
    fixture_iq_rate = profile.iq_rate();
    RadioDriveReport report;
    std::vector<float> previous;
    for (unsigned run = 0; run < 2; ++run) {
        const auto calls = playback_calls.load();
        const auto epochs = playback_epochs.size();
        noise_playback.emplace(3 * frames);
        std::vector<CaptureRow> rows;
        std::vector<ScopeTone> tones;
        std::uint64_t progress = 0;
        monitored_iq_samples.store(0);
        playback_peak = 0;
        transmit_noise(profile, "monitored-fixture", .7f, {}, report, noise_playback->stop.get_token(),
            [&](CaptureRow row) {
                monitored_iq_samples.store(row.first_sample + row.sample_count);
                rows.push_back(std::move(row));
            }, [&](ScopeTone tone) { tones.push_back(std::move(tone)); },
            [&](auto supplied, auto total) {
                if (total || supplied < progress) throw std::runtime_error("Invalid Matrix noise progress");
                progress = supplied;
            }, .5);
        if (!noise_playback->stop.stop_requested() || playback_calls.load() != calls + 1 ||
            playback_epochs.size() != epochs + 1 || !progress ||
            transmitted.back().size() != 3 * frames || transmitted.back() == previous ||
            playback_peak < .34 || playback_peak > .36)
            throw std::runtime_error("Matrix noise lost its fresh stream, UTC start, cancellation or TX gain");
        previous = transmitted.back();
        // The monitor may drop its pending tail on stop. Verify two complete
        // words against measured output and the public schedule at this UTC.
        if (tones.size() < 2 * profile.tone_count() || rows.size() < 2 * profile.tone_count())
            throw std::runtime_error("Missing Matrix noise scope history");
        for (unsigned word = 0; word < 2; ++word) {
            const auto amateur = expected_utc_schedule(profile, Crypto::amateur(), scheduled_data_time(profile), word);
            bool different_phase = false;
            for (std::size_t slot = 0; slot < profile.tone_count(); ++slot) {
                const auto i = word * profile.tone_count() + slot;
                const auto& spectrum = rows[i].power_db;
                if (tones[i].first_sample != i * cell_samples ||
                    tones[i].position != std::ranges::max_element(spectrum) - spectrum.begin())
                    throw std::runtime_error("Matrix noise scope disagrees with emitted tones");
                different_phase |= std::abs(tones[i].expected_phase -
                    amateur.tones[slot].phase_quarters * std::numbers::pi_v<float> / 2) > .01f;
            }
            if (!different_phase) throw std::runtime_error("Matrix noise used the public Amateur phase sequence");
        }
    }
    require_continuous_carrier_noise();
    fixture_iq_rate = sample_rate;
    const Profile guarded{.position_pool = PositionPool::hf_guarded_128};
    RadioPower power;
    power.helper.emplace();
    power.cover_watts = .0005;
    const auto guarded_calls = playback_calls.load();
    // More than one minute crosses both the former restart and a new
    // preflight boundary, with only one initial Helper lead.
    noise_playback.emplace(62 * rate);
    transmit_noise(guarded, "fixture", .7f, power, report, noise_playback->stop.get_token());
    if (!report.supported || !report.helper_stray_db || *report.helper_stray_db > power.helper_stray_limit_db ||
        !report.helper_mean_watts || report.full_scale_peak_fraction > 1 || !noise_playback->stop.stop_requested() ||
        playback_calls.load() != guarded_calls + 1 || transmitted.back().size() < 62 * rate)
        throw std::runtime_error("Matrix calibrated noise omitted the configured Helper or its drive checks");
    noise_playback.emplace(4096);
    power.calibrated_pep_watts = .00001;
    const auto calls = playback_calls.load();
    bool rejected = false;
    try { transmit_noise(guarded, "fixture", .7f, power, report, noise_playback->stop.get_token()); }
    catch (const Error&) { rejected = report.status.find("PEP") != std::string::npos; }
    noise_playback.reset();
    if (!rejected || playback_calls.load() != calls)
        throw std::runtime_error("Matrix noise bypassed its calibrated PEP limit");

    // More disposable starts than the UTC guard retains. Cancelling a long
    // noise word must not block the next ordinary key until that word ends.
    const Profile slow{.copies = 1, .cells_per_tone = 20, .address_mode = AddressMode::utc,
                       .waveform = Waveform::sub9, .audio_carrier_hz = 8125.15};
    const auto openings = playback_epochs.size();
    for (unsigned i = 0; i < 66; ++i) {
        noise_playback.emplace(4096);
        transmit_noise(slow, "fixture", .7f, i % 2 ? std::optional{RadioPower{}} : std::nullopt,
                       report, noise_playback->stop.get_token());
    }
    noise_playback.reset();
    transmit(profile, Crypto::temporary(), 0, std::uint16_t{173}, "fixture", .7f);
    if (playback_epochs.size() != openings + 67 || transmitted.back().size() != frames)
        throw std::runtime_error("Matrix disposable keys interfered with ordinary UTC scheduling");
}

void require_scheduled_transmit_window() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    const auto saved_lead = std::exchange(playback_schedule_lead, .5);
    enum Trial { raw, calibrated, early, expired, short_window, ordinal, noise, late_ready };
    for (const auto trial : {raw, calibrated, early, expired, short_window, ordinal, noise, late_ready}) {
        Profile profile{.copies = 1, .address_mode = trial == ordinal ? AddressMode::ordinal : AddressMode::utc,
                        .waveform = Waveform::fast_62};
        fixture_iq_rate = profile.iq_rate();
        const auto now = time_point_cast<nanoseconds>(system_clock::now());
        const auto before = transmitted.size(), epochs = playback_epochs.size();
        unsigned ready = 0, finishes = 0, beats = 0;
        std::vector<UtcTime> committed;
        TransmitPower tx;
        tx.window = TransmitWindow{now - seconds(10), now + seconds(600), 2};
        tx.observe_data_start=[&](UtcTime when) {committed.push_back(when);};
        if (trial == early) tx.window->earliest = now + seconds(60);
        if (trial == expired) tx.window->latest_end = now - seconds(1);
        if (trial == short_window) tx.window->latest_end = now + milliseconds(1);
        tx.ready = [&](std::stop_token) {
            ++ready;
            // The provider's required lead can change while manual PTT waits.
            // The committed opening must still fit the original window.
            if (trial == late_ready) playback_schedule_lead = 900;
            return true;
        };
        tx.heartbeat = [&] { ++beats; return true; };
        tx.finish = [&] { ++finishes; };
        constexpr std::array<std::uint16_t, 1> words{713};
        RadioDriveReport report;
        std::stop_source stop;
        bool failed = false;
        try {
            if (trial == noise)
                transmit_noise(profile, "fixture", .22f, {}, report, stop.get_token(), {}, {}, {}, 1., {}, {}, tx);
            else if (trial == calibrated)
                transmit(profile, Crypto::temporary(), 0, words, "fixture", RadioPower{}, report,
                         stop.get_token(), {}, {}, {}, 1., 0, {}, tx);
            else
                transmit(profile, Crypto::temporary(), 0, words, "fixture", .22f, stop.get_token(),
                         {}, {}, {}, 1., 0, {}, {}, tx);
        } catch (const Error&) { failed = true; }
        const bool succeeds = trial == raw || trial == calibrated;
        if (failed == succeeds || finishes != 1 || ready != unsigned(succeeds || trial == late_ready) ||
            (succeeds ? !beats : beats != 0) || transmitted.size() != before + succeeds ||
            playback_epochs.size() != epochs + succeeds || committed.size()!=unsigned(succeeds) ||
            (succeeds&&committed.front()!=scheduled_data_time(profile)))
            throw std::runtime_error("Matrix scheduled window failed on trial " + std::to_string(trial));
        transmitted.resize(before);
        playback_schedule_lead = .5;
    }
    playback_schedule_lead = saved_lead;
}

void require_scheduled_preparation() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    const auto saved_lead=std::exchange(playback_schedule_lead,.5);
    const auto saved_rate=fixture_iq_rate;
    const Profile profile{.copies=1,.address_mode=AddressMode::utc,.waveform=Waveform::fast_62};
    fixture_iq_rate=profile.iq_rate();
    enum Trial { authorized, cancelled, revoked_clock, missed_window, no_permission };
    for(const auto trial:{authorized,cancelled,revoked_clock,missed_window,no_permission}) {
        const auto before=transmitted.size(),epochs=playback_epochs.size();
        auto permit=std::make_shared<std::atomic<bool>>(false);
        struct Clock final:station_clock::Source {
            std::atomic<std::uint64_t> generation{0};
            double utc() const noexcept override {
                return duration<double>(system_clock::now().time_since_epoch()).count();
            }
            std::uint64_t epoch() const noexcept override {return generation.load();}
        };
        const auto clock=std::make_shared<Clock>();
        const auto saved_clock=station_clock::station.exchange(trial==revoked_clock?clock:nullptr);
        const auto now=time_point_cast<nanoseconds>(system_clock::now());
        TransmitPower tx;
        tx.window=TransmitWindow{now+milliseconds(80),now+seconds(30),0,{},permit};
        if(trial==missed_window)tx.window->latest_end=now+milliseconds(100);
        unsigned ready=0,finished=0;
        std::vector<UtcTime> committed;
        bool timely=true;
        std::stop_source stop;
        tx.ready=[&](std::stop_token) {
            ++ready;
            timely&=station_clock::now()>=tx.window->earliest&&permit->load();
            return true;
        };
        tx.heartbeat=[] {return true;};
        tx.finish=[&] {++finished;};
        tx.observe_data_start=[&](UtcTime when) {committed.push_back(when);};
        std::jthread owner([&,trial](std::stop_token) {
            std::this_thread::sleep_for(milliseconds(30));
            if(trial==cancelled)stop.request_stop();
            else if(trial==revoked_clock)++clock->generation;
            else if(trial==authorized) {
                // Authorization alone cannot key before the opening.
                permit->store(true,std::memory_order_release);
            } else if(trial==no_permission) {
                std::this_thread::sleep_for(milliseconds(100));
                stop.request_stop();
            }
        });
        bool failed=false;
        try {
            constexpr std::array<std::uint16_t,1> data{713};
            transmit(profile,Crypto::temporary(),0,data,"fixture",.22f,stop.get_token(),
                {},{},{},1.,0,{},{},tx);
        } catch(const Error&) {failed=true;}
        owner.join();
        station_clock::station.store(saved_clock);
        const bool succeeds=trial==authorized;
        if(failed==succeeds||!timely||ready!=unsigned(succeeds)||finished!=1||
           transmitted.size()!=before+unsigned(succeeds)||playback_epochs.size()!=epochs+unsigned(succeeds)||
           committed.size()!=unsigned(succeeds)||(succeeds&&committed.front()!=scheduled_data_time(profile)))
            throw std::runtime_error("Matrix unkeyed scheduled preparation failed on trial "+std::to_string(trial));
        transmitted.resize(before);
        playback_epochs.resize(epochs);
    }
    playback_schedule_lead=saved_lead;
    fixture_iq_rate=saved_rate;
}

void require_prepared_sparse_opening() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    const Profile sparse_profile{.copies=6,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_62,
        .audio_carrier_hz=1775.,.absolute_carrier_hz=435275000.,.coded_mfsk=true,.mfsk_looks=4,
        .mfsk_blind_limit=2,.mfsk_sparse_utc=true};
    if(sparse_profile.utc_opening_period()!=milliseconds(12288))
        throw std::runtime_error("Sparse prepared opening lost its TO-108 calendar");
    const auto saved_lead=playback_schedule_lead;
    const auto saved_rate=std::exchange(fixture_iq_rate,sparse_profile.iq_rate());
    const auto saved_clock=station_clock::endpoint();
    struct Restore {
        double lead;
        std::uint32_t rate;
        std::shared_ptr<station_clock::Source> clock;
        ~Restore() {playback_schedule_lead=lead;fixture_iq_rate=rate;station_clock::station.store(clock);}
    } restore{saved_lead,saved_rate,saved_clock};
    enum Trial { buffered,raw,raw_long,cancelled,revoked,clock_changed,jumped,expired };
    for(const auto trial:{buffered,raw,raw_long,cancelled,revoked,clock_changed,jumped,expired}) {
        auto profile=sparse_profile;
        if(trial==raw_long) {
            profile.copies=3;profile.mfsk_looks=2;profile.mfsk_sparse_utc=false;
            if(profile.utc_opening_period()!=milliseconds(3072))
                throw std::runtime_error("Prepared raw output lost its long ordinary UTC calendar");
        }
        playback_schedule_lead=trial==raw||trial==raw_long?0.:.5;
        const auto before=transmitted.size(),epochs=playback_epochs.size();
        const auto origin=utc_data_start_at_or_after(time_point_cast<nanoseconds>(system_clock::now())+
            seconds(1),profile)+milliseconds(100);
        auto permission=std::make_shared<std::atomic<bool>>(true);
        std::stop_source stop;
        struct Clock final:station_clock::Source {
            UtcTime origin;
            Trial trial;
            std::shared_ptr<std::atomic<bool>> permission;
            std::stop_source stop;
            mutable std::atomic<std::int64_t> elapsed{0};
            mutable std::atomic<std::uint64_t> generation{0};
            mutable bool injected=false;
            std::atomic<bool> keyed=false;
            Clock(UtcTime at,Trial which,std::shared_ptr<std::atomic<bool>> allow,std::stop_source cancel)
                :origin(at),trial(which),permission(std::move(allow)),stop(std::move(cancel)) {}
            double utc() const noexcept override {
                auto at=elapsed.load();
                if(!keyed.load()) {
                    // Advance by observed clock reads, making the test
                    // independent of host timing and concurrent compilation.
                    at+=50'000'000;
                    if(!injected&&at>=2'000'000'000) {
                        injected=true;
                        if(trial==cancelled)stop.request_stop();
                        if(trial==revoked)permission->store(false);
                        if(trial==clock_changed)++generation;
                        if(trial==jumped)at+=25'000'000'000;
                        if(trial==expired)at+=40'000'000'000;
                    }
                    elapsed.store(at);
                }
                return (origin.time_since_epoch().count()+at)/1.e9;
            }
            std::uint64_t epoch() const noexcept override {return generation.load();}
        };
        const auto clock=std::make_shared<Clock>(origin,trial,permission,stop);
        station_clock::station.store(clock);
        std::optional<UtcTime> keyed_at,committed;
        unsigned ready=0,finishes=0;
        TransmitPower tx;
        tx.window=TransmitWindow{origin,origin+seconds(trial==expired?30:80),0,{},permission};
        tx.ready=[&](std::stop_token) {
            ++ready;
            keyed_at=time_point_cast<nanoseconds>(station_clock::now());
            clock->keyed=true;
            return true;
        };
        tx.observe_data_start=[&](UtcTime when) {committed=when;};
        tx.heartbeat=[&] {
            // A raw provider waits until the committed grid before its
            // first PCM heartbeat. The radio's PTT lease is three seconds.
            return keyed_at&&committed&&*committed-*keyed_at<seconds(3);
        };
        tx.finish=[&] {++finishes;};
        bool failed=false;
        try {
            constexpr std::array<std::uint16_t,1> data{713};
            transmit(profile,Crypto::temporary(),0,data,"fixture",.22f,stop.get_token(),
                {},{},{},1.,0,{},{},tx);
        } catch(const Error&) {failed=true;}
        station_clock::station.store(saved_clock);
        const bool success=trial==buffered||trial==raw||trial==raw_long||trial==jumped;
        if(failed==success||ready!=unsigned(success)||finishes!=1||committed.has_value()!=success||
           transmitted.size()!=before+unsigned(success)||playback_epochs.size()!=epochs+unsigned(success)||
           (success&&(!keyed_at||*keyed_at<origin||*committed-*keyed_at>=seconds(3)||
               *committed!=scheduled_data_time(profile)||*keyed_at-origin<seconds(trial==jumped?25:trial==raw_long?2:8))))
            throw std::runtime_error("Prepared sparse UTC approach failed on trial "+std::to_string(trial));
        transmitted.resize(before);playback_epochs.resize(epochs);
    }
}

void require_short_page_launch() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    const Profile profile{.copies=48,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_62,
        .audio_carrier_hz=1775.,.absolute_carrier_hz=435275000.,.coded_mfsk=true,.mfsk_looks=4,
        .mfsk_blind_limit=2,.mfsk_sparse_utc=true};
    const auto old_rate=std::exchange(fixture_iq_rate,profile.iq_rate());
    const auto old_lead=playback_schedule_lead;
    const auto before=transmitted.size(),epochs=playback_epochs.size();
    const auto now=time_point_cast<nanoseconds>(system_clock::now());
    const auto opening=utc_data_start_at_or_after(now+seconds(3),profile);
    request_playback_data_time(opening);
    TransmitPower tx;
    // The fixture buffers until the requested grid. No other opening can
    // carry the complete word within the reservation. Quiet follows off air.
    tx.window=TransmitWindow{now,opening+profile.utc_slot()+seconds(2),0};
    unsigned ready=0,finishes=0;
    tx.ready=[&](std::stop_token){++ready;return true;};
    tx.heartbeat=[] {return true;};
    tx.finish=[&]{++finishes;};
    constexpr std::array<std::uint16_t,1> data{713};
    transmit(profile,Crypto::temporary(),0,data,"fixture",.22f,std::stop_token{}, {}, {}, {},1.,0,{}, {},tx);
    if(ready!=1||finishes!=1||transmitted.size()!=before+1||playback_epochs.size()!=epochs+1||
       scheduled_data_time(profile)!=opening||profile.utc_slot()!=milliseconds(98304)||
       transmitted.back().size()!=profile.audio_samples(profile.block_samples()))
        throw std::runtime_error("TO-108 short page missed its buffered UTC launch");
    transmitted.resize(before);
    playback_epochs.resize(epochs);
    playback_schedule_lead=old_lead;
    fixture_iq_rate=old_rate;
}

void require_scheduled_audio_translation(bool ao7 = false, unsigned looks = 1, double volume = 1.) {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    const Profile profile{.copies=1,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_62,
        .audio_carrier_hz=1775.,.absolute_carrier_hz=ao7?432135000.:435104000.,
        .satellite_channel=SatelliteChannel::scheduled(ao7?7530:43803),.coded_mfsk=true,
        .mfsk_looks=looks};
    const float amplitude=.4f;
    const auto old_rate=std::exchange(fixture_iq_rate,profile.iq_rate());
    const auto old_lead=std::exchange(playback_schedule_lead,.5);
    const auto before=transmitted.size(), epochs=playback_epochs.size();
    const auto now=time_point_cast<nanoseconds>(system_clock::now());
    const auto key=Crypto::temporary();
    constexpr std::array<std::uint16_t,2> words{713,81};
    TransmitPower tx;
    tx.edge_ramp_seconds=ao7?.1:0.;
    tx.window=TransmitWindow{now-seconds(10),now+seconds(60),2,{-280.,-245.,-210.}};
    unsigned ready=0,finished=0;
    tx.ready=[&](std::stop_token){++ready;return true;};
    tx.heartbeat=[] {return true;};
    tx.finish=[&]{++finished;};
    const auto send=[&] {
        transmit(profile,key,0,words,"fixture",amplitude,std::stop_token{}, {}, {}, {},volume,0,{}, {},tx);
    };
    send();
    const auto start=scheduled_data_time(profile);
    const double delay=duration<double>(start-tx.window->earliest).count();
    const auto frames=profile.audio_samples(profile.block_samples());
    if(ready!=1||finished!=1||transmitted.size()!=before+1||transmitted.back().size()!=2*frames)
        throw std::runtime_error("Matrix scheduled tuning missed a word or the PTT interlock");
    std::vector<double> phase(frames);
    std::vector<float> expected(frames);
    matrix::detail::TransmissionWordContext reference(profile,key,utc_transmit_word_address(profile,start,0),
        utc_opening_address(start,profile),words);
    for(unsigned i=0;i<2;++i) {
        const auto word=reference.prepare(i);
        const AudioWaveform wave(profile,word.schedule,word.payload,amplitude,profile.smooth_tones()?i*frames:0,
                                 word.adjacent);
        for(std::size_t j=0;j<frames;++j) {
            const double t=delay+double(i*frames+j)/audio_rate;
            phase[j]=2*std::numbers::pi*t*(-280.+.5*t);
        }
        wave.render(expected,0,phase);
        for(std::size_t j=0;j<frames;++j) {
            const auto edge=i?frames-j-1:j;
            const auto factor=ao7&&edge<audio_rate/10?
                .5-.5*std::cos(std::numbers::pi*double(edge)/(audio_rate/10)):1.;
            if(std::abs(factor*expected[j]-transmitted.back()[i*frames+j])>3.e-6)
                throw std::runtime_error("Matrix Doppler phase or train-edge ramp lost UTC or word continuity");
        }
    }
    for(auto path : {std::vector<double>{0.}, {-1800.,0.}, {-900.,-900.}, {0.,NAN}}) {
        tx.window->audio_offsets_hz=path;
        bool rejected=false;
        try {send();} catch(const Error&) {rejected=true;}
        if(!rejected||ready!=1||transmitted.size()!=before+1||playback_epochs.size()!=epochs+1)
            throw std::runtime_error("Invalid or out-of-band Matrix TX path reached keying");
    }
    transmitted.resize(before);
    playback_epochs.resize(epochs);
    fixture_iq_rate=old_rate;
    playback_schedule_lead=old_lead;
}

void require_scheduled_adaptive_transitions() {
    require_scheduled_audio_translation(false,4);
    require_scheduled_audio_translation(false,1);
    require_scheduled_audio_translation(false,4,.5);
    require_scheduled_audio_translation(true,4);
}

void require_so131_command_band() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    enum Trial { full_band, target_only, positive_doppler, negative_doppler, low_center };
    const auto saved_rate=fixture_iq_rate;
    const auto saved_lead=std::exchange(playback_schedule_lead,.5);
    const auto saved_band=playback_passband;
    for (const auto waveform : {Waveform::mid_15_31,Waveform::mid_15_62}) {
        for (const auto trial : {full_band,target_only,positive_doppler,negative_doppler,low_center}) {
            Profile profile;
            profile.copies=1;
            profile.address_mode=AddressMode::utc;
            profile.waveform=waveform;
            profile.satellite_channel=SatelliteChannel::scheduled(101101);
            profile.coded_mfsk=true;
            profile.mfsk_looks=waveform==Waveform::mid_15_31?5:10;
            profile.so131_narrow=true;
            profile.audio_carrier_hz=trial==low_center?1000.:1531.25;
            fixture_iq_rate=profile.iq_rate();
            playback_passband=trial==target_only?2100.:2600.;
            const auto before=transmitted.size(),epochs=playback_epochs.size();
            const auto now=time_point_cast<nanoseconds>(system_clock::now());
            unsigned ready=0,beats=0,finished=0;
            TransmitPower tx;
            tx.so131_compensation=true;
            tx.window=TransmitWindow{now-seconds(10),now+seconds(60),2};
            if (trial==positive_doppler) tx.window->audio_offsets_hz={200.,200.};
            if (trial==negative_doppler) tx.window->audio_offsets_hz={-400.,-400.};
            tx.ready=[&](std::stop_token){++ready;return true;};
            tx.heartbeat=[&]{++beats;return true;};
            tx.finish=[&]{++finished;};
            constexpr std::array<std::uint16_t,1> word{1004};
            std::string error;
            try {
                transmit(profile,Crypto::temporary(),0,word,"fixture",.22f,std::stop_token{},
                         {},{},{},1.,0,{},{},tx);
            } catch (const std::exception& e) {error=e.what();}
            const bool success=trial==full_band;
            if (finished!=1 || ready!=unsigned(success) || error.empty()!=success ||
                (beats>0)!=success || transmitted.size()!=before+success ||
                playback_epochs.size()!=epochs+success ||
                (!success && error.find(trial==low_center?"SO-131 USB-D command band":
                                       "Selected audio device cannot pass")==std::string::npos))
                throw std::runtime_error("SO-131 did not validate its full compensated USB-D band before keying");
            transmitted.resize(before);
            playback_epochs.resize(epochs);
        }
    }
    fixture_iq_rate=saved_rate;
    playback_schedule_lead=saved_lead;
    playback_passband=saved_band;
}

void require_playback_interlock() {
    using namespace datapump;
    using namespace datapump::matrix;
    enum Trial { normal, bad_format, denied, cancelled, lost, interrupted, noise, stopped, incomplete };
    const auto saved_lead = std::exchange(playback_schedule_lead, 0.);
    for (const auto trial : {normal, bad_format, denied, cancelled, lost, interrupted, noise, stopped, incomplete}) {
        const Profile profile{.copies = 1, .address_mode = trial == normal ? AddressMode::utc : AddressMode::ordinal,
                              .waveform = Waveform::fast_62};
        fixture_iq_rate = profile.iq_rate();
        const auto start = transmitted.size(), epochs = playback_epochs.size();
        std::stop_source stop;
        if (trial == noise || trial == stopped) noise_playback.emplace(4200, stop);
        if (trial == stopped) stop.request_stop();
        if (trial == bad_format) playback_passband = 100;
        unsigned ready = 0, beats = 0, finishes = 0;
        bool ordered = true;
        TransmitPower tx;
        tx.ready = [&](std::stop_token token) {
            ordered &= !beats && !finishes && token == stop.get_token() && playback_epochs.size() == epochs;
            ++ready;
            if (trial == cancelled) stop.request_stop();
            return trial != denied;
        };
        if (trial != incomplete) tx.heartbeat = [&] {
            ordered &= ready == 1 && !finishes && (trial != normal || playback_epochs.size() == epochs + 1);
            ++beats;
            return trial != lost;
        };
        tx.finish = [&] {
            ordered &= transmitted.size() == start + (trial == normal || trial == noise);
            ++finishes;
        };
        constexpr std::array<std::uint16_t, 1> words{713};
        RadioDriveReport report;
        playback_peak = 0;
        bool failed = false;
        try {
            if (noise_playback)
                transmit_noise(profile, "fixture", .7f, RadioPower{}, report, stop.get_token(),
                               {}, {}, {}, 1., {}, {}, tx);
            else if (trial == lost)
                transmit(profile, Crypto::temporary(), 0, words, "fixture", RadioPower{}, report,
                         stop.get_token(), {}, {}, {}, 1., 0, {}, tx);
            else
                transmit(profile, Crypto::temporary(), 0, words,
                         trial == interrupted ? "interrupted-opening-fixture" : "fixture",
                         .22f, stop.get_token(), {}, {}, {}, 1., 0, {}, {}, tx);
        } catch (const Error&) { failed = true; }
        const auto rendered = trial == normal || trial == interrupted || trial == noise;
        if (!ordered || finishes != 1 || ready != unsigned(trial != bad_format && trial != stopped && trial != incomplete) ||
            failed != (trial != normal && trial != noise && trial != stopped) ||
            (playback_peak > 0) != rendered ||
            (rendered ? !beats : beats != unsigned(trial == lost)) ||
            (trial == noise && (!stop.stop_requested() || beats < 2)))
            throw std::runtime_error("Matrix output interlock failed on trial " + std::to_string(trial));
        playback_passband = 24000;
        transmitted.resize(start);
        noise_playback.reset();
    }
    playback_schedule_lead = saved_lead;
    fixture_iq_rate = sample_rate;
}

void require_average_power_courtesy() {
    using namespace datapump;
    using namespace datapump::matrix;
    const auto key = Crypto::amateur();
    constexpr std::array<std::uint16_t, 2> words{713, 714};
    const Profile ordinary{.copies = 1, .waveform = Waveform::fast_62};
    Profile coded{.copies = 1, .waveform = Waveform::mid_15_62, .coded_mfsk = true, .mfsk_looks = 1};
    coded.validate();
    const auto take = [&] {
        auto pcm = std::move(transmitted.back());
        transmitted.pop_back();
        return pcm;
    };
    const auto energy = [](std::span<const float> pcm) {
        double sum = 0;
        for (float x : pcm) sum += double(x) * x;
        return sum;
    };
    const auto peak = [](std::span<const float> pcm) {
        float p = 0;
        for (float x : pcm) p = std::max(p, std::abs(x));
        return p;
    };
    const auto check = [&](bool ok, const char* message) {
        if (!ok) throw std::runtime_error(message);
    };
    // Exercise uncalibrated direct PCM, calibrated interpolated IQ, and
    // calibrated coded-MFSK direct PCM through the same fake device.
    for (unsigned path = 0; path < 3; ++path) {
        const auto& profile = path == 2 ? coded : ordinary;
        fixture_iq_rate = profile.iq_rate();
        const auto render = [&](std::optional<AveragePower> courtesy) {
            RadioDriveReport report;
            const RadioPower power;
            if (path == 0) {
                if (courtesy)
                    transmit(profile, key, 0, words, "fixture", .22f, {}, {}, {}, {}, 1., 0, {}, {}, *courtesy);
                else transmit(profile, key, 0, words, "fixture", .22f);
            } else {
                if (courtesy)
                    transmit(profile, key, 0, words, "fixture", power, report, {}, {}, {}, {}, 1., 0, {}, *courtesy);
                else transmit(profile, key, 0, words, "fixture", power, report);
                check(report.supported && report.reconstructed_pep_watts > 0 &&
                      report.reconstructed_pep_watts <= power.calibrated_pep_watts,
                      "Courtesy playback lost the calibrated PEP check");
            }
            return take();
        };
        const auto full = render({});
        check(!full.empty() && energy(full) > 0 && full == render(AveragePower::full),
              "Explicit full courtesy changed ordinary PCM");
        for (const auto [setting, fraction] : std::array{
                std::pair{AveragePower::tenth, .1}, std::pair{AveragePower::voice, .2},
                std::pair{AveragePower::half, .5}}) {
            const auto reduced = render(setting);
            check(reduced.size() == full.size(), "Courtesy changed the physical word calendar");
            const double ratio = energy(reduced) / energy(full);
            check(std::abs(ratio - fraction) < .008 * fraction + .0002,
                  "Courtesy PCM mean power missed its requested fraction");
            // The sampled carrier and envelope maxima need not share a
            // frame. Check both undershoot and overshoot against the
            // planner's settled crest at the output of each renderer.
            const double crest = double(peak(reduced)) / peak(full);
            check(std::abs(crest*crest / peak_fraction(setting) - 1.) < .0005,
                  "Courtesy PCM peak differs from the planned crest");
            bool varies = false;
            // Compare two well-separated parts of the same keyed word.
            // The envelope varies smoothly with its scheduled phase.
            const auto word = full.size() / words.size();
            for (unsigned w = 0; w < words.size(); ++w) {
                const auto a = w * word + word / 5;
                const auto b = w * word + 3 * word / 5;
                const auto n = word / 5;
                const auto ea = energy(std::span(full).subspan(a, n));
                const auto eb = energy(std::span(full).subspan(b, n));
                if (ea > 0 && eb > 0) {
                    const auto ra = energy(std::span(reduced).subspan(a, n)) / ea;
                    const auto rb = energy(std::span(reduced).subspan(b, n)) / eb;
                    varies |= std::abs(ra - rb) > fraction * .02;
                }
            }
            check(varies, "Courtesy did not follow the scheduled waveform envelope");
        }
        check(full == render({}), "Courtesy persisted into subsequent ordinary playback");
    }
    {
        // A lower average must not bypass the existing peak-drive preflight.
        RadioPower power;
        power.fsk_watts = 1.;
        power.calibrated_pep_watts = .01;
        RadioDriveReport report;
        const auto calls = playback_calls.load();
        bool rejected = false;
        try {
            transmit(coded, key, 0, words, "fixture", power, report, {}, {}, {}, {}, 1., 0, {},
                     AveragePower::tenth);
        } catch (const Error&) {
            rejected = true;
        }
        check(rejected && !report.supported && playback_calls.load() == calls,
              "Courtesy bypassed calibrated peak-drive limits");
    }
    // Scheduled quiet slots must remain physically quiet. Muting whole
    // additional slots to reduce average power would end a message early.
    {
        const Profile profile{.copies = 1, .cells_per_tone = short_wide_offset_hold,
            .position_pool = PositionPool::hf_wide_offset, .address_mode = AddressMode::utc,
            .waveform = Waveform::fast_62, .wide_eme_capture = true};
        constexpr std::array<std::uint16_t, 3> train{713, quiet_transmit_slot, 714};
        const auto frames = profile.audio_samples(profile.block_samples());
        fixture_iq_rate = profile.iq_rate();
        // Other UTC fixtures deliberately reserve future public-key slots.
        // Use an independent test key for this separate quiet-slot train.
        transmit(profile, Crypto::temporary(), 0, train, "fixture", .22f, {}, {}, {}, {}, 1., 1, {}, {},
                 AveragePower::tenth);
        const auto pcm = take();
        check(pcm.size() == 3 * frames && energy(std::span(pcm).first(frames)) > 0 &&
              energy(std::span(pcm).subspan(frames, frames)) == 0 &&
              energy(std::span(pcm).last(frames)) > 0,
              "Courtesy changed the physical quiet-slot calendar");
    }
    // Random noise has different keys on every run, so compare integrated
    // energy over several complete words instead of matching samples.
    for (bool calibrated : {false, true}) {
        const Profile profile{.copies = 1, .waveform = Waveform::fast_62};
        fixture_iq_rate = profile.iq_rate();
        const auto frames = profile.audio_samples(profile.block_samples());
        const auto noise = [&](AveragePower setting) {
            RadioDriveReport report;
            noise_playback.emplace(3 * frames);
            const std::optional<RadioPower> power = calibrated ? std::optional{RadioPower{}} : std::nullopt;
            transmit_noise(profile, "fixture", .7f, power, report, noise_playback->stop.get_token(),
                           {}, {}, {}, 1., {}, {}, setting);
            check(noise_playback->stop.stop_requested(), "Courtesy noise ignored stop");
            if (calibrated) check(report.supported, "Courtesy noise bypassed calibration");
            noise_playback.reset();
            return take();
        };
        const auto full = noise(AveragePower::full);
        const auto reduced = noise(AveragePower::half);
        check(full.size() == reduced.size() && energy(full) > 0 &&
              std::abs(energy(reduced) / energy(full) - .5) < .015,
              "Courtesy noise average power missed its target");
    }
    fixture_iq_rate = sample_rate;
}

void require_live_average_power() {
    using namespace datapump;
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .waveform = Waveform::fast_62};
    const auto key = Crypto::amateur();
    constexpr std::array<std::uint16_t, 4> words{713, 714, 715, 716};
    constexpr std::size_t lower = 3 * 4096, restore = 12 * 4096;
    constexpr std::size_t fade = rate / 20;
    fixture_iq_rate = profile.iq_rate();
    struct ClearUpdate {
        ~ClearUpdate() { playback_power_update = {}; }
    } clear;
    const auto take = [] {
        auto result = std::move(transmitted.back());
        transmitted.pop_back();
        return result;
    };
    const auto power_ratio = [](std::span<const float> actual, std::span<const float> reference) {
        double a = 0, b = 0;
        for (std::size_t i = 0; i < actual.size(); ++i) {
            a += double(actual[i]) * actual[i];
            b += double(reference[i]) * reference[i];
        }
        if (!(b > 0)) throw std::runtime_error("Missing Matrix reference audio");
        return a / b;
    };
    for (bool calibrated : {false, true}) {
        const auto control = std::make_shared<std::atomic<AveragePower>>(AveragePower::full);
        const auto render = [&](bool live) {
            RadioDriveReport report;
            const auto setting = live ? TransmitPower{control} : TransmitPower{};
            if (calibrated) {
                transmit(profile, key, 0, words, "fixture", RadioPower{}, report,
                         {}, {}, {}, {}, 1., 0, {}, setting);
                if (!report.supported) throw std::runtime_error("Live courtesy calibration failed");
            } else {
                transmit(profile, key, 0, words, "fixture", .22f,
                         {}, {}, {}, {}, 1., 0, {}, {}, setting);
            }
            return take();
        };
        const auto reference = render(false);
        control->store(AveragePower::full);
        playback_power_update = [control](std::size_t frames) {
            if (frames >= restore) control->store(AveragePower::full);
            else if (frames >= lower) control->store(AveragePower::voice);
        };
        const auto actual = render(true);
        playback_power_update = {};
        if (actual.size() != reference.size() || actual.size() <= restore + 2 * fade)
            throw std::runtime_error("Live courtesy changed the word calendar");
        const auto ratio = [&](std::size_t first, std::size_t count) {
            return power_ratio(std::span(actual).subspan(first, count),
                               std::span(reference).subspan(first, count));
        };
        // Check both settled levels and the middle of each 50 ms fade.
        // The calibrated path also includes the reconstruction filter delay.
        const auto early_down = ratio(lower, rate / 200);
        const auto mid_down = ratio(lower + fade * 2 / 5, fade / 5);
        const auto low = ratio(lower + 2 * fade, restore - lower - 3 * fade);
        const auto early_up = ratio(restore, rate / 200);
        const auto mid_up = ratio(restore + fade * 2 / 5, fade / 5);
        const auto high = ratio(restore + 2 * fade, fade);
        if (!(early_down > .85 && mid_down > .40 && mid_down < .68 &&
              low > .195 && low < .205 && early_up > .19 && early_up < .22 &&
              mid_up > .40 && mid_up < .68 && std::abs(high - 1.) < .02))
            throw std::runtime_error("Live Matrix courtesy did not fade down and back up");
        if (reference != render(false))
            throw std::runtime_error("Live Matrix courtesy leaked into ordinary playback");

        // Continuous noise uses disposable keys, so compare mean energy in
        // settled time windows within the same stream.
        control->store(AveragePower::full);
        playback_power_update = [control](std::size_t frames) {
            if (frames >= restore) control->store(AveragePower::full);
            else if (frames >= lower) control->store(AveragePower::voice);
        };
        const auto frames = profile.audio_samples(profile.block_samples());
        noise_playback.emplace(4 * frames);
        RadioDriveReport report;
        const std::optional<RadioPower> power = calibrated ? std::optional{RadioPower{}} : std::nullopt;
        transmit_noise(profile, "fixture", .7f, power, report, noise_playback->stop.get_token(),
                       {}, {}, {}, 1., {}, {}, TransmitPower{control});
        const bool stopped = noise_playback->stop.stop_requested();
        noise_playback.reset();
        playback_power_update = {};
        const auto noise = take();
        if (!stopped || noise.size() < restore + rate / 3 || (calibrated && !report.supported))
            throw std::runtime_error("Live Matrix noise did not complete its bounded playback");
        const auto mean = [&](std::size_t first, std::size_t count) {
            double sum = 0;
            for (float sample : std::span(noise).subspan(first, count)) sum += double(sample) * sample;
            return sum / count;
        };
        const auto initial = mean(rate / 12, rate / 12);
        const auto reduced = mean(lower + 3 * fade, rate / 3);
        const auto final = mean(restore + 2 * fade, rate / 3);
        if (!(initial > 0 && reduced / initial > .16 && reduced / initial < .24 &&
              final / initial > .85 && final / initial < 1.15))
            throw std::runtime_error("Live Matrix noise did not track its power setting");
    }
    fixture_iq_rate = sample_rate;
}

void require_private_streamed_playback() {
    using namespace datapump;
    using namespace datapump::matrix;
    const Profile profile{.copies = 1};
    const auto key = Crypto::temporary();
    constexpr std::uint64_t ordinal = 19;
    constexpr float amplitude = .2f;
    std::vector<std::uint16_t> words(513);
    for (std::size_t i = 0; i < words.size(); ++i) words[i] = (173 + 97 * i) % 1024;
    const auto before = transmitted.size();
    bool public_rejected = false;
    try { transmit(profile, Crypto::amateur(), ordinal, words, "fixture", amplitude); }
    catch (const Error&) { public_rejected = true; }
    if (!public_rejected || transmitted.size() != before)
        throw std::runtime_error("Matrix public playback accepted a long private train");

    // Stop the fixture after two complete words and a portion of the third.
    // The declared train crosses the streaming threshold without playing it all.
    const auto frames = profile.audio_samples(profile.block_samples());
    noise_playback.emplace(2 * frames + 4096);
    transmit(profile, key, ordinal, words, "fixture", amplitude, noise_playback->stop.get_token());
    noise_playback.reset();
    if (transmitted.size() != before + 1 || transmitted.back().size() < 2 * frames + 4096)
        throw std::runtime_error("Matrix private playback did not stream successive words");
    const auto pcm = std::span(transmitted.back());
    const auto same = [](float a, float b) { return std::abs(a - b) < 1.e-6f; };
    for (std::size_t word = 0; word < 3; ++word) {
        const auto schedule = make_schedule(profile, key, ordinal + word * profile.address_step());
        const auto expected = modulate_audio(profile, schedule, words[word], amplitude,
            profile.audio_samples(profile.word_offset(ordinal, word)),
            expected_train_neighbors(profile, key, words, word, ordinal));
        const auto count = std::min(expected.size(), pcm.size() - word * frames);
        if (!std::equal(expected.begin(), expected.begin() + count, pcm.begin() + word * frames, same))
            throw std::runtime_error("Matrix streamed private playback changed keyed word samples");
    }
    transmitted.resize(before);

    // FM-D playback must match the simulator's unit-envelope exciter
    // even when new words are prepared inside the device callback.
    const auto old_rate=fixture_iq_rate;
    TransmitPower tx;
    tx.fm_audio=true;
    const auto compare_fm=[&](const Profile& fm_profile,std::size_t n) {
        const auto fm_frames=fm_profile.audio_samples(fm_profile.block_samples());
        fixture_iq_rate=fm_profile.iq_rate();
        const auto message=std::span(words).first(n);
        noise_playback.emplace(2*fm_frames+4096);
        transmit(fm_profile,key,0,message,"fixture",fm::playback_amplitude,
                 noise_playback->stop.get_token(),{}, {}, {},1.,0,{}, {},tx);
        noise_playback.reset();
        if(transmitted.size()!=before+1 || transmitted.back().size()<2*fm_frames)
            throw std::runtime_error("Matrix FM-D playback missed a test word");
        matrix::detail::TransmissionWordContext reference(fm_profile,key,0,{},message);
        matrix::detail::FmExciter exciter;
        std::vector<float> expected(fm_frames);
        for(std::size_t i=0;i<2;++i) {
            const auto word=reference.prepare(i);
            const AudioWaveform wave(fm_profile,word.schedule,word.payload,1.f,i*fm_frames,word.adjacent);
            if(exciter.render(wave,expected,0,fm::playback_amplitude)!=fm_frames ||
               !std::equal(expected.begin(),expected.end(),transmitted.back().begin()+i*fm_frames,same))
                throw std::runtime_error("Matrix FM-D live and relay deviation differ");
        }
        transmitted.resize(before);
    };
    for(const auto& fm_profile : {Profile{.copies=1,.waveform=Waveform::mid_15_62,
            .audio_carrier_hz=fm::audio_center_hz,.coded_mfsk=true,.mfsk_looks=4,.fm_compact=true},
        Profile{.copies=5,.waveform=Waveform::mid_15_31,
            .audio_carrier_hz=fm::audio_center_hz,.coded_mfsk=true,.mfsk_looks=1,.fm_compact=true}}) {
        compare_fm(fm_profile,5);
        compare_fm(fm_profile,words.size());
    }
    fixture_iq_rate=old_rate;
}

void require_private_streamed_utc_reservation() {
    using namespace std::chrono;
    using namespace datapump;
    using namespace datapump::matrix;
    // Every word boundary must also be a legal opening for this retry test.
    constexpr Profile profile{.copies = 4, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    static_assert(profile.utc_slot() == profile.utc_opening_period());
    const auto key = Crypto::temporary();
    const std::vector<std::uint16_t> words(513, 173);
    const auto frames = profile.audio_samples(profile.max_word_samples());
    const auto before = transmitted.size();
    playback_schedule_lead = 60;
    noise_playback.emplace(2 * frames + 4096);
    transmit(profile, key, 0, words, "fixture", .2f, noise_playback->stop.get_token());
    noise_playback.reset();
    const auto start = scheduled_data_time(profile);
    if (transmitted.size() != before + 1 || transmitted.back().size() <= 2 * frames ||
        transmitted.back().size() >= 3 * frames)
        throw std::runtime_error("Matrix UTC reservation fixture did not stop within the third word");
    const auto third = start + 2 * profile.utc_slot();
    const auto later = start + 4 * profile.utc_slot();
    const auto lead = duration<double>(profile.utc_opening_period()).count() / 2;
    request_playback_data_time(third, lead);
    const auto openings = playback_epochs.size();
    bool rejected = false;
    try { transmit(profile, key, 0, words.front(), "fixture", .2f); }
    catch (const Error& error) { rejected = std::string_view(error.what()).starts_with("Matrix UTC DATA time is already reserved"); }
    if (!rejected || playback_epochs.size() != openings)
        throw std::runtime_error("Matrix UTC reservation allowed reuse of a partially offered word");
    request_playback_data_time(later, lead);
    bool accepted = false;
    try { transmit(profile, key, 0, words.front(), "interrupted-opening-fixture", .2f); }
    catch (const Error& error) { accepted = std::string_view(error.what()) == "fixture interrupted UTC playback during the opening word"; }
    playback_schedule_lead = .5;
    if (!accepted || playback_epochs.size() != openings + 1)
        throw std::runtime_error("Matrix UTC reservation unnecessarily blocked the unused tail");
    transmitted.resize(before);
}

void check_interleaved_stream_reservation(unsigned limit, unsigned first_lane) {
    using namespace std::chrono;
    using namespace datapump;
    using namespace datapump::matrix;
    const Profile profile{.copies = 8, .address_mode = AddressMode::utc,
        .waveform = Waveform::mid_15_62, .audio_carrier_hz = 1650.,
        .coded_mfsk = true, .mfsk_looks = 1, .mfsk_blind_limit = limit};
    const auto depth = profile.mfsk_interleave_depth();
    if (depth != limit || profile.utc_slot() % profile.utc_opening_period() != 0ns ||
        std::ranges::none_of(std::views::iota(0, symbols), [&](int i) {
            return profile.mfsk_interleaved_tone(first_lane, i, depth) == 0;
        }))
        throw std::runtime_error("Interleaved UTC fixture lost its rotated opening lane");
    const auto frames = profile.audio_samples(profile.block_samples());
    const std::vector<std::uint16_t> payloads(513, 173);
    const auto before = transmitted.size();
    // Cancel inside the first word, then exactly at the first group edge.
    // In the latter case the final PCM already includes the next glide.
    for (const auto boundary : {false, true}) {
        const auto key = Crypto::temporary();
        playback_schedule_lead = 60;
        const auto stop_at = boundary ? depth * frames : 4096u;
        noise_playback.emplace(stop_at);
        transmit(profile, key, 0, payloads, "fixture", .2f, noise_playback->stop.get_token());
        noise_playback.reset();
        if (transmitted.size() != before + 1 || transmitted.back().size() != stop_at)
            throw std::runtime_error("Interleaved playback did not stop at the requested PCM boundary");
        const auto start = scheduled_data_time(profile);
        const auto reserved_words = depth + (boundary ? first_lane + 1 : 0);
        const auto lead = duration<double>(profile.utc_opening_period()).count() / 2;
        const auto openings = playback_epochs.size();
        request_playback_data_time(start + (reserved_words - 1) * profile.utc_slot(), lead);
        bool rejected = false;
        try { transmit(profile, key, 0, payloads.front(), "interrupted-opening-fixture", .2f); }
        catch (const Error& error) {
            rejected = std::string_view(error.what()).starts_with("Matrix UTC DATA time is already reserved");
        }
        if (!rejected || playback_epochs.size() != openings)
            throw std::runtime_error("Interleaved playback reused a group or boundary-glide address");
        request_playback_data_time(start + reserved_words * profile.utc_slot(), lead);
        bool accepted = false;
        try { transmit(profile, key, 0, payloads.front(), "interrupted-opening-fixture", .2f); }
        catch (const Error& error) {
            accepted = std::string_view(error.what()) == "fixture interrupted UTC playback during the opening word";
        }
        if (!accepted || playback_epochs.size() != openings + 1)
            throw std::runtime_error("Interleaved playback reserved the untouched following group");
        transmitted.resize(before);
    }
    playback_schedule_lead = .5;
}

void require_interleaved_stream_reservation() {
    check_interleaved_stream_reservation(16, 4);
    check_interleaved_stream_reservation(5, 2);
}

void require_fast_utc_audio() {
    using namespace std::chrono;
    using namespace datapump;
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    fixture_iq_rate = profile.iq_rate();
    const auto key = Crypto::amateur();
    constexpr std::array words{std::uint16_t(0x12e), std::uint16_t(0x2d1)};
    constexpr float amplitude = .22f;
    std::vector<CaptureRow> rows;
    std::vector<ScopeTone> tones;
    std::vector<std::pair<std::uint64_t, std::uint64_t>> progress;
    monitored_iq_samples.store(0);
    const auto before_epochs = playback_epochs.size();
    transmit(profile, key, 0, words, "monitored-fixture", amplitude, {}, [&](CaptureRow row) {
        monitored_iq_samples.store(row.first_sample + row.sample_count);
        rows.push_back(std::move(row));
    }, [&](ScopeTone tone) { tones.push_back(std::move(tone)); }, [&](auto supplied, auto total) {
        progress.emplace_back(supplied, total);
    });
    if (playback_epochs.size() != before_epochs + 1)
        throw std::runtime_error("Fast Matrix playback did not commit one UTC start");
    const auto data_start = scheduled_data_time(profile);
    const auto& pcm = transmitted.back();
    const auto word_pcm = profile.audio_samples(profile.block_samples());
    if (pcm.size() != words.size() * word_pcm)
        throw std::runtime_error("Fast Matrix playback lost its exact fractional PCM/IQ ratio");
    require_full_tx_monitor(rows, pcm.size());
    require_tx_progress(progress, pcm.size());
    if (tones.size() != words.size() * profile.tone_count() ||
        tones.front().if_timebase.frequency_hz() != 2 * profile.tone_spacing_hz() ||
        tones.back().end_sample != words.size() * profile.block_samples())
        throw std::runtime_error("Fast Matrix playback observation lost its physical tone cadence");
    for (std::size_t word = 0; word < words.size(); ++word) {
        const auto schedule = expected_utc_schedule(profile, key, data_start, word);
        const auto expected = modulate_audio(profile, schedule, words[word], amplitude, word * word_pcm,
            expected_train_neighbors(profile, key, words, word, 0, data_start));
        if (!std::equal(expected.begin(), expected.end(), pcm.begin() + word * word_pcm,
                [](float a, float b) { return std::abs(a - b) < 1e-6f; }))
            throw std::runtime_error("Fast Matrix PCM did not use its physical UTC word addresses");
    }

    const auto lead_pcm = profile.audio_samples(2 * cell_samples) + 11;
    captured.assign(lead_pcm, 0.f);
    captured.insert(captured.end(), pcm.begin(), pcm.end());
    append_quiet(captured, word_pcm + rate / 8);
    capture_segments = {{0, data_start + milliseconds(5750) -
        duration_cast<nanoseconds>(duration<double>(double(lead_pcm) / rate))}};
    Search search;
    search.compute = Compute::cpu;
    search.workers = 2;
    search.carrier_radius_hz = 0;
    search.spread = false;
    search.keep_detector = false;
    std::vector<std::uint16_t> received;
    unsigned closures = 0;
    const auto receive_fast = [&](SessionUpdate result) {
        processed_iq_samples.store(result.processing.received);
        for (const auto& receipt : result.receipts) {
            if (receipt.decision == Decision::data && receipt.payload) {
                if (receipt.address_mode != AddressMode::utc ||
                    receipt.ordinal != utc_transmit_word_address(profile, data_start, received.size()))
                    throw std::runtime_error("Fast Matrix capture chose a different UTC address than playback");
                received.push_back(*receipt.payload);
            }
            if (receipt.decision == Decision::complete) ++closures;
        }
    };
    listen(profile, key, search, "fixture", receive_fast);
    if (received != std::vector(words.begin(), words.end()) || closures != 1)
        throw std::runtime_error("Fast Matrix PCM round trip did not decode both UTC words and scored quiet");

    // The exact same PCM and key should work with a tight arrival prior on
    // the provider's sample timestamps, including a nonzero path delay.
    received.clear();
    closures = 0;
    *capture_segments.front().utc += milliseconds(2564 - 5750);
    search.clock_sync = ClockSync{{.010, .010, 2.564}, .070};
    listen(profile, key, search, "fixture", receive_fast);
    capture_segments.clear();
    if (received != std::vector(words.begin(), words.end()) || closures != 1)
        throw std::runtime_error("Matrix clock guidance lost dated PCM DATA or scored quiet");

    auto aurora = profile;
    aurora.waveform = Waveform::wide_125;
    RadioPower power{.fsk_watts = .025, .cover_watts = .003, .calibrated_pep_watts = 1.};
    RadioDriveReport report;
    const auto before_calibrated = playback_epochs.size();
    transmit(aurora, key, 0, words.front(), "fixture", power, report);
    if (playback_epochs.size() != before_calibrated + 1 ||
        !report.supported || !std::isfinite(report.reconstructed_pep_watts) ||
        std::abs(report.composite_mean_watts - (.025 + .003)) > .002 ||
        transmitted.back().size() != aurora.audio_samples(aurora.block_samples()))
        throw std::runtime_error("125 Hz Matrix cover did not preserve calibrated PCM power or timing");
    (void)scheduled_data_time(aurora);
    fixture_iq_rate = sample_rate;
}

void require_eme_train_playback(bool calibrated) {
    using namespace datapump;
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .cells_per_tone = calibrated ? wide_eme_coarse_hold : short_wide_offset_hold,
        .position_pool = PositionPool::hf_wide_offset, .address_mode = AddressMode::utc,
        .waveform = Waveform::fast_62, .wide_eme_capture = true};
    const auto key = Crypto::amateur();
    constexpr std::array<std::uint16_t, 2> words{0x12e, 0x2d1};
    constexpr float amplitude = .2f;
    const unsigned quiet_slots = calibrated ? 2 : 1;
    std::vector<std::uint16_t> train(quiet_slots + words.size(), quiet_transmit_slot);
    train.front() = words.front();
    train.back() = words.back();
    const auto before_epochs = playback_epochs.size();
    const auto before_playback = playback_calls.load();
    bool rejected = false;
    try {
        transmit(profile, key, 0, train, "fixture", amplitude);
    } catch (const Error& error) {
        rejected = std::string_view(error.what()).starts_with("Matrix payload words must be 10-bit");
    }
    if (!rejected || playback_calls.load() != before_playback || playback_epochs.size() != before_epochs)
        throw std::runtime_error("Ordinary Matrix playback accepted a non-DATA word");

    fixture_iq_rate = profile.iq_rate();
    monitored_iq_samples.store(0);
    std::vector<ScopeTone> tones;
    std::vector<std::pair<std::uint64_t, std::uint64_t>> progress;
    bool contiguous = true;
    const Observe observe = [&](CaptureRow row) {
        contiguous &= !row.gap_before && row.first_sample == monitored_iq_samples.load();
        monitored_iq_samples.store(row.first_sample + row.sample_count);
    };
    const ObserveTone observe_tone = [&](ScopeTone tone) { tones.push_back(std::move(tone)); };
    const PlaybackProgress observe_progress = [&](auto supplied, auto total) { progress.emplace_back(supplied, total); };
    if (calibrated) {
        const RadioPower power{.fsk_watts = amplitude * amplitude, .calibrated_pep_watts = 1.};
        RadioDriveReport report;
        transmit(profile, key, 0, train, "monitored-fixture", power, report,
            {}, observe, observe_tone, observe_progress, 1., quiet_slots);
        const auto expected_mean = power.fsk_watts * words.size() / train.size();
        if (!report.supported || std::abs(report.composite_mean_watts - expected_mean) > .001)
            throw std::runtime_error("Matrix calibrated EME train did not measure power including scheduled quiet");
    } else {
        transmit(profile, key, 0, train, "monitored-fixture", amplitude,
            {}, observe, observe_tone, observe_progress, 1., quiet_slots);
    }
    fixture_iq_rate = sample_rate;
    const auto block = profile.block_samples();
    const auto frames = profile.audio_samples(block);
    const auto cell_frames = profile.audio_samples(cell_samples);
    const auto pcm = std::span(transmitted.back());
    if (playback_calls.load() != before_playback + 1 || playback_epochs.size() != before_epochs + 1 ||
        pcm.size() != train.size() * frames || !contiguous || monitored_iq_samples.load() != train.size() * block)
        throw std::runtime_error("Matrix EME train did not play one continuous PCM timeline");
    require_tx_progress(progress, pcm.size());
    // Only calibrated playback has a reconstruction filter across the two
    // edges. Check that it leaves the quiet interval itself at exact zero.
    const auto edge = calibrated ? cell_frames : 0;
    if (std::ranges::any_of(pcm.subspan(frames + edge, quiet_slots * frames - 2 * edge),
                           [](float sample) { return sample != 0.f; }))
        throw std::runtime_error("Matrix EME train played nonzero PCM during a scheduled quiet interval");
    if (tones.size() != words.size() * profile.tone_count())
        throw std::runtime_error("Matrix EME transmit scope showed quiet as DATA or omitted a DATA tone");

    const auto data_start = scheduled_data_time(profile);
    for (std::size_t episode = 0; episode < words.size(); ++episode) {
        const std::size_t word = episode ? train.size() - 1 : 0;
        const auto episode_start = data_start + profile.utc_slot() * word;
        const auto opening = utc_opening_address(episode_start, profile.utc_opening_period());
        const auto schedule = make_utc_opening_schedule(profile, key, opening);
        if (schedule.ordinal != utc_transmit_word_address(profile, data_start, word))
            throw std::runtime_error("Matrix EME train word cannot be acquired at its own UTC opening");
        for (std::size_t slot = 0; slot < profile.tone_count(); ++slot) {
            const auto position = schedule.tones[slot].position[words[episode] ^ schedule.word_mask];
            const auto first = word * block + profile.tone_offset(slot);
            const auto& tone = tones[episode * profile.tone_count() + slot];
            if (tone.first_sample != first || tone.position != position || tone.slot != slot)
                throw std::runtime_error("Matrix EME transmit scope did not use the physical UTC address");

            // Verify the actual PCM at the expected frequency halfway through
            // the tone, independently of the display's scheduled frequency.
            const auto flat = pcm.subspan(profile.audio_samples(first + profile.tone_samples() / 2), cell_frames);
            const auto frequency = profile.transmit_audio_center_hz() + profile.position_hz(position);
            const auto step = std::polar(1., -2 * std::numbers::pi * frequency / rate);
            std::complex<double> phase{1}, sum{};
            for (const auto sample : flat) {
                sum += double(sample) * phase;
                phase *= step;
            }
            if (!(2 * std::abs(sum) / flat.size() > .85 * amplitude))
                throw std::runtime_error("Matrix EME train PCM did not carry the DATA for its own UTC opening");
        }
    }
    transmitted.pop_back();
}

void require_utc_same_bucket_restart() {
    using namespace std::chrono;
    using namespace datapump;
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .cells_per_tone = 2, .address_mode = AddressMode::utc};
    const auto key = Crypto::amateur();
    constexpr std::array words{std::uint16_t(0x315), std::uint16_t(0x1d5)};
    constexpr float amplitude = .22f;
    const auto period = profile.utc_opening_period();
    const auto clock = [] { return time_point_cast<nanoseconds>(system_clock::now()); };
    const auto bucket = [&](UtcTime time) { return utc_address_for(time, profile.utc_slot()); };
    // The mock provider accepts future dates without wall-clock waits. Keep
    // three distinct even starts inside the same word-duration bucket.
    auto first = utc_data_start_at_or_after(clock() + seconds(8), period);
    while (bucket(first) != bucket(first + 2 * period)) first += period;
    const auto pcm_matches = [](float a, float b) { return std::abs(a - b) < 1e-6f; };
    const auto before = transmitted.size();
    const auto before_opening = playback_epochs.size();
    request_playback_data_time(first);
    bool interrupted = false;
    try {
        transmit(profile, key, 0, words.front(), "interrupted-opening-fixture", amplitude);
    } catch (const Error& error) {
        interrupted = std::string_view(error.what()) == "fixture interrupted UTC playback during the opening word";
    }
    if (!interrupted || playback_epochs.size() != before_opening + 1 || scheduled_data_time(profile) != first ||
        transmitted.size() != before || interrupted_opening_pcm.empty())
        throw std::runtime_error("Matrix restart fixture did not interrupt the expected UTC opening");
    const auto original = modulate_audio(profile, expected_utc_schedule(profile, key, first, 0),
                                         words.front(), amplitude);
    if (!std::equal(interrupted_opening_pcm.begin(), interrupted_opening_pcm.end(), original.begin(), pcm_matches))
        throw std::runtime_error("Matrix interrupted opening used a different UTC waveform");

    const auto second = first + period;
    request_playback_data_time(second);
    transmit(profile, key, 0, words, "fixture", amplitude);
    const auto pcm_word = profile.audio_samples(profile.block_samples());
    const auto& completed = transmitted.back();
    if (playback_epochs.size() != before_opening + 2 || scheduled_data_time(profile) != second ||
        completed.size() != words.size() * pcm_word ||
        std::equal(interrupted_opening_pcm.begin(), interrupted_opening_pcm.end(), completed.begin(), pcm_matches))
        throw std::runtime_error("Matrix same-bucket restart did not use a distinct physical opening and waveform");
    for (std::size_t word = 0; word < words.size(); ++word) {
        const auto expected = modulate_audio(profile, expected_utc_schedule(profile, key, second, word),
            words[word], amplitude, word * pcm_word, expected_train_neighbors(profile, key, words, word, 0, second));
        if (!std::equal(expected.begin(), expected.end(), completed.begin() + word * pcm_word, pcm_matches))
            throw std::runtime_error("Matrix same-bucket restart did not preserve opening and suffix keying");
    }

    request_playback_data_time(second + period);
    bool suffix_rejected = false;
    try {
        transmit(profile, key, 0, words, "fixture", amplitude);
    } catch (const Error& error) {
        suffix_rejected = std::string_view(error.what()).starts_with("Matrix UTC DATA time is already reserved");
    }
    playback_schedule_lead = .5;
    interrupted_opening_pcm.clear();
    if (!suffix_rejected || transmitted.size() != before + 1 || playback_epochs.size() != before_opening + 2)
        throw std::runtime_error("Matrix same-bucket retry reused a committed suffix schedule");
}

void require_compact_utc_skipped_key() {
    using namespace std::chrono;
    using namespace datapump;
    using namespace datapump::matrix;
    const Profile profile{.copies = 8, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    const auto key = Crypto::amateur();
    constexpr std::array payloads{std::uint16_t(0x315), std::uint16_t(0x1d5)};
    constexpr float amplitude = .22f;
    const auto period = profile.utc_opening_period();
    if (period != milliseconds(2048) || profile.utc_slot() != milliseconds(4096))
        throw std::runtime_error("Matrix compact profile lost the exact 2.048-second opening or 4.096-second DATA grid");
    const auto now = time_point_cast<nanoseconds>(system_clock::now());
    const auto opening = utc_data_start_at_or_after(now + seconds(8), period);
    request_playback_data_time(opening);
    const auto before = playback_epochs.size();
    transmit(profile, key, 0, payloads, "fixture", amplitude);
    const auto start = scheduled_data_time(profile);
    const auto first = utc_transmit_word_address(profile, start, 0);
    const auto second = utc_transmit_word_address(profile, start, 1);
    const auto word_pcm = profile.audio_samples(profile.block_samples());
    const auto& pcm = transmitted.back();
    if (start != opening || playback_epochs.size() != before + 1 ||
        second != first + 2 || pcm.size() != payloads.size() * word_pcm)
        throw std::runtime_error("Matrix compact transmission did not retain its 4.096-second word timing and skipped key");
    const std::array addresses{first, second};
    for (std::size_t word = 0; word < addresses.size(); ++word) {
        const auto expected = modulate_audio(profile, make_schedule(profile, key, addresses[word]),
            payloads[word], amplitude, word * word_pcm, expected_train_neighbors(profile, key, payloads, word, 0, start));
        if (!std::equal(expected.begin(), expected.end(), pcm.begin() + word * word_pcm,
                [](float a, float b) { return std::abs(a - b) < 1e-6f; }))
            throw std::runtime_error("Matrix compact playback keyed a different UTC slot than its physical word");
    }

    // The restart at the previous second word's onset reuses its key slot.
    // A compact opening shares the same key family and must be refused.
    request_playback_data_time(opening + 2 * period);
    bool reuse_rejected = false;
    try {
        transmit(profile, key, 0, payloads.front(), "fixture", amplitude);
    } catch (const Error& error) {
        reuse_rejected = std::string_view(error.what()).starts_with("Matrix UTC DATA time is already reserved");
    }
    if (!reuse_rejected || playback_epochs.size() != before + 1)
        throw std::runtime_error("Matrix compact opening reused a committed suffix key slot");

    // The next noncolliding opening uses the same grid and physical key rule.
    const auto following = start + 4 * period;
    request_playback_data_time(following);
    transmit(profile, key, 0, payloads.front(), "fixture", amplitude);
    playback_schedule_lead = .5;
    const auto expected = modulate_audio(profile, make_schedule(profile, key, first + 4),
                                        payloads.front(), amplitude);
    const auto& next_pcm = transmitted.back();
    if (scheduled_data_time(profile) != following || playback_epochs.size() != before + 2 ||
        next_pcm.size() != word_pcm || !std::equal(expected.begin(), expected.end(), next_pcm.begin(),
            [](float a, float b) { return std::abs(a - b) < 1e-6f; }))
        throw std::runtime_error("Matrix later compact opening drifted off its UTC grid or used the wrong physical key");
}

void require_playback_fhss_diagnostic() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    Profile profile{.copies = 1, .address_mode = AddressMode::utc,
        .fhss = {.mode = FhssMode::list, .dwell_ms = 400, .shifts_hz = {14e6, 14.01e6, 14.02e6}}};
    const auto key = Crypto::amateur();
    const auto start = utc_data_start_at_or_after(UtcTime{seconds{1'800'000'000}}, profile);
    const auto opening = utc_opening_address(start, profile);
    const PlaybackFhssSchedule schedule{utc_transmit_word_address(profile, start, 0), opening, 17, 23, 3};
    const std::array<std::uint16_t, 3> words{713, quiet_transmit_slot, 714};
    const auto quiet_start = profile.audio_samples(profile.word_offset(schedule.ordinal, 1));
    const auto train_end = profile.audio_samples(profile.word_offset(schedule.ordinal, words.size()));
    if (playback_fhss_position(profile, schedule, words, 16) ||
        playback_fhss_position(profile, schedule, words, 39) ||
        playback_fhss_position(profile, schedule, words, 40 + quiet_start) ||
        playback_fhss_position(profile, schedule, words, 40 + train_end))
        throw std::runtime_error("FHSS diagnostic displayed a shift in a silent or absent slot");
    for (const std::size_t word : {std::size_t{0}, std::size_t{2}}) {
        const auto expected = expected_utc_schedule(profile, key, start, word);
        const auto dwell = profile.dwell_samples();
        const auto phase = profile.dwell_phase(expected.ordinal);
        const auto length = profile.word_samples(expected.ordinal);
        const auto word_start = 40 + profile.audio_samples(profile.word_offset(schedule.ordinal, word));
        for (std::size_t hop = 0; hop <= (phase + length - 1) / dwell; ++hop) {
            const auto begin = hop ? hop * dwell - phase : 0;
            const auto frame = word_start + profile.audio_samples(begin);
            const auto position = playback_fhss_position(profile, schedule, words, frame);
            if (!position || *position != PlaybackFhssPosition{word, hop} ||
                playback_fhss_shift(profile, key, schedule, *position) !=
                    fhss_shifts(profile, key, expected.ordinal, expected.utc_opening, hop, 1).front())
                throw std::runtime_error("FHSS diagnostic disagreed with the transmitted UTC hop");
            if (hop) {
                const auto previous = playback_fhss_position(profile, schedule, words, frame - 1);
                if (!previous || *previous != PlaybackFhssPosition{word, hop - 1})
                    throw std::runtime_error("FHSS diagnostic changed before the physical dwell boundary");
            }
        }
    }

    auto rolling = profile;
    rolling.cells_per_tone = 400;
    const auto dwell = std::size_t(audio_rate) * rolling.fhss.dwell_ms / 1000;
    const auto first = playback_fhss_position(rolling, schedule, words, 40 + dwell / 2);
    const auto second = playback_fhss_position(rolling, schedule, words, 40 + dwell + dwell / 2);
    const auto leading_guard = playback_fhss_position(rolling, schedule, words, 40);
    const auto next_guard = playback_fhss_position(rolling, schedule, words, 40 + dwell);
    if (!leading_guard || *leading_guard != PlaybackFhssPosition{0, 0} ||
        !next_guard || *next_guard != PlaybackFhssPosition{0, 1} ||
        !first || *first != PlaybackFhssPosition{0, 0} ||
        !second || *second != PlaybackFhssPosition{0, 1})
        throw std::runtime_error("FHSS diagnostic lost the rolling dwell or its quiet interval");
}

// Independent calendar for compact FHSS. Each physical dwell contains Q
// complete useful tones between its two edge intervals. DATA word boundaries
// can fall inside a dwell, at a tone boundary.
struct DenseFhssCalendar {
    std::uint64_t dwell, edge, tone, count, capacity, stride;
    explicit DenseFhssCalendar(const datapump::matrix::Profile& p)
        : dwell(p.dwell_samples()), edge(p.flat_offset()), tone(p.tone_samples()),
          count(p.tone_count()), capacity((dwell - 2 * edge) / tone), stride(p.address_step()) {}
    std::uint64_t tone_number(std::uint64_t ordinal, std::uint64_t slot) const {
        return ordinal / stride * count + slot;
    }
    std::uint64_t word_start(std::uint64_t ordinal) const {
        const auto t = tone_number(ordinal, 0);
        const auto local = t % capacity;
        return t / capacity * dwell + (local ? edge + local * tone : 0);
    }
    std::uint64_t tone_start(std::uint64_t ordinal, std::uint64_t slot) const {
        const auto t = tone_number(ordinal, slot);
        return t / capacity * dwell + edge + t % capacity * tone;
    }
};

void require_packed_fhss_diagnostic() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    const auto key = Crypto::amateur();
    const std::array<std::uint16_t, 10> words{713, 714, 715, 716, quiet_transmit_slot, 718, 719, 720, 721, 722};
    for (const auto [dwell_ms, capacity] : std::array<std::pair<unsigned, unsigned>, 5>{{
             {400, 10}, {1000, 26}, {2000, 57}, {4000, 120}, {40000, 1245}}}) {
        Profile profile{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_31,
            .fhss = {.mode = FhssMode::list, .dwell_ms = dwell_ms, .shifts_hz = {14e6, 14.01e6, 14.02e6}}};
        profile.validate();
        const DenseFhssCalendar cal(profile);
        const auto q = std::gcd(cal.count, cal.capacity);
        if (cal.capacity != capacity || !profile.packed() ||
            profile.groups_per_word() != cal.count / q ||
            profile.groups_per_dwell() != cal.capacity / q ||
            profile.fractional_dwell() != (cal.count / q > 1) || cal.count != 32)
            throw std::runtime_error("Matrix packed FHSS fixture lost its dense geometry");
        // Launch late enough to cross a physical boundary even when
        // ten words occupy only a small fraction of a 40 s dwell.
        const auto epoch = utc_data_start_at_or_after(UtcTime{seconds{1'800'000'000}}, profile);
        const auto cycle = profile.groups_per_dwell() * cal.stride;
        const auto opening = utc_opening_address(epoch, profile) / cycle * cycle +
            (capacity / cal.count) * cal.stride;
        const auto start = utc_opening_time(opening, profile);
        const auto first = utc_transmit_word_address(profile, start, 0);
        const PlaybackFhssSchedule playback{first, opening, 17, 23, words.size()};
        constexpr std::uint64_t lead = 40;
        const auto origin = cal.word_start(first);
        if (playback_fhss_position(profile, playback, words, 16) ||
            playback_fhss_position(profile, playback, words, lead) != PlaybackFhssPosition{0, 0})
            throw std::runtime_error("Matrix packed FHSS did not start tuning at the first guard");

        std::optional<std::uint64_t> last_dwell;
        double last_shift = 0.;
        unsigned transitions = 0;
        for (std::size_t word = 0; word < words.size(); ++word) {
            const auto ordinal = utc_transmit_word_address(profile, start, word);
            const auto offset = cal.word_start(ordinal) - origin;
            const auto length = cal.word_start(ordinal + cal.stride) - cal.word_start(ordinal);
            if (ordinal != first + word * cal.stride || profile.word_offset(first, word) != offset ||
                profile.word_samples(ordinal) != length || profile.word_index(first, offset) != word ||
                profile.word_index(first, offset + length - 1) != word ||
                profile.word_index(first, offset + length) != word + 1)
                throw std::runtime_error("Matrix packed FHSS inverse word calendar failed");
            const auto frame = lead + profile.audio_samples(offset);
            if (words[word] == quiet_transmit_slot) {
                if (playback_fhss_position(profile, playback, words, frame) ||
                    playback_fhss_position(profile, playback, words, frame + profile.audio_samples(length) - 1))
                    throw std::runtime_error("Matrix packed FHSS displayed a shift in a quiet word");
                continue;
            }
            const auto expected = word ? make_schedule(profile, key, ordinal) :
                make_utc_opening_schedule(profile, key, opening);
            const auto phase = cal.word_start(ordinal) % cal.dwell;
            const auto check_tuned = [&](std::uint64_t pcm, std::size_t hop) {
                const auto position = playback_fhss_position(profile, playback, words, pcm);
                if (!position || *position != PlaybackFhssPosition{word, hop} ||
                    playback_fhss_shift(profile, key, playback, *position) !=
                        fhss_shifts(profile, key, expected.ordinal, expected.utc_opening, hop, 1).front())
                    throw std::runtime_error("Matrix packed FHSS lost its tuned guard or dwell");
            };
            check_tuned(frame, 0);
            check_tuned(frame + profile.audio_samples(length) - 1, (phase + length - 1) / cal.dwell);
            for (std::size_t hop = 1; hop * cal.dwell - phase < length; ++hop) {
                const auto boundary = frame + profile.audio_samples(hop * cal.dwell - phase);
                check_tuned(boundary - 1, hop - 1);
                check_tuned(boundary, hop);
            }
            for (std::size_t tone = 0; tone < cal.count; ++tone) {
                const auto onset = cal.tone_start(ordinal, tone) - cal.word_start(ordinal);
                if (profile.tone_offset(tone, ordinal) != onset)
                    throw std::runtime_error("Matrix packed FHSS moved a useful tone");
                const auto midpoint = onset + cal.tone / 2;
                const auto hop = (phase + midpoint) / cal.dwell;
                const auto physical_dwell = (cal.tone_start(ordinal, tone)) / cal.dwell;
                const auto shift = profile.fhss.shifts_hz[expected.tones[tone].fhss_channel];
                if (last_dwell && *last_dwell == physical_dwell && shift != last_shift)
                    throw std::runtime_error("Matrix packed FHSS changed frequency inside a physical dwell");
                if (last_dwell && *last_dwell != physical_dwell && shift != last_shift) ++transitions;
                last_dwell = physical_dwell;
                last_shift = shift;
                check_tuned(frame + profile.audio_samples(midpoint), hop);
            }
        }
        if (!transitions ||
            playback_fhss_position(profile, playback, words, lead + profile.audio_samples(cal.word_start(first + words.size() * cal.stride) - origin)))
            throw std::runtime_error("Matrix packed FHSS missed a dwell transition or exceeded the schedule");

        profile.address_mode = AddressMode::ordinal;
        constexpr std::array<std::uint16_t, 4> data{31, 32, 33, 34};
        const auto before = transmitted.size();
        transmit(profile, key, 0, data, "fixture", .22f);
        const auto& direct = transmitted.back();
        if (transmitted.size() != before + 1 ||
            direct.size() != profile.audio_samples(profile.word_offset(0, data.size())))
            throw std::runtime_error("Matrix packed FHSS direct playback lost its exact duration");
        const auto direct_size = direct.size();
        for (std::size_t word = 0; word < data.size(); ++word) {
            const auto at = profile.audio_samples(profile.word_offset(0, word));
            const auto schedule = make_schedule(profile, key, word);
            const auto adjacent = expected_train_neighbors(profile, key, data, word);
            const auto expected = modulate_audio(profile, schedule, data[word], .22f, at, adjacent);
            if (!std::equal(expected.begin(), expected.end(), direct.begin() + at,
                            [](float a, float b) { return std::abs(a - b) < 1.e-6f; }))
                throw std::runtime_error("Matrix packed FHSS direct playback changed a word");
            const AudioWaveform audio(profile, schedule, data[word], .22f, at, adjacent);
            std::array<float, 128> chunk{};
            const auto seek = expected.size() - 97;
            if (audio.render(chunk, seek) != 97 ||
                !std::equal(chunk.begin(), chunk.begin() + 97, expected.begin() + seek,
                            [](float a, float b) { return std::abs(a - b) < 1.e-6f; }))
                throw std::runtime_error("Matrix packed FHSS PCM seek changed the final subslot");
        }
        RadioDriveReport report;
        transmit(profile, key, 0, data, "fixture", RadioPower{}, report);
        if (!report.supported || transmitted.size() != before + 2 ||
            transmitted.back().size() != direct_size)
            throw std::runtime_error("Matrix packed FHSS calibrated playback lost its exact duration");
        transmitted.resize(before);
    }
}

void require_packed_utc_playback_substeps() {
    using namespace std::chrono;
    using namespace datapump;
    using namespace datapump::matrix;
    const Profile profile{.copies = 4, .address_mode = AddressMode::utc, .waveform = Waveform::fast_31,
        .fhss = {.mode = FhssMode::list, .dwell_ms = 40000, .shifts_hz = {14e6, 14.01e6, 14.02e6}}};
    const auto stride = profile.address_step();
    if (!profile.packed() || profile.max_word_samples() <= 2 * profile.iq_rate() || stride <= 1)
        throw std::runtime_error("Matrix packed UTC fixture lost its long-word substeps");
    constexpr std::array<std::uint16_t, 3> words{317, 411, 901};
    bool exercised = false;
    for (unsigned attempt = 0; attempt < 4 && !exercised; ++attempt) {
        // Pick a legal opening inside both the address stride and the RF dwell.
        // A separate key per attempt avoids a previous UTC reservation.
        const auto now = time_point_cast<nanoseconds>(system_clock::now());
        auto target = utc_opening_address(utc_data_start_at_or_after(now + seconds(8), profile), profile);
        for (std::uint64_t i = 0; i < stride * profile.groups_per_dwell() &&
             (target % stride == 0 || !profile.dwell_phase(target)); ++i) ++target;
        if (target % stride == 0 || !profile.dwell_phase(target))
            throw std::runtime_error("Matrix packed UTC fixture could not find a nonzero substep");
        const auto requested = utc_opening_time(target, profile);
        const auto key = Crypto::temporary();
        // The packed launch interval may be shorter than the usual
        // fixture lead. Aim halfway between the two legal starts so
        // rounding up cannot select the preceding substep.
        const auto previous = utc_opening_time(target - 1, profile);
        request_playback_data_time(requested, duration<double>(requested - previous).count() / 2.);
        const auto before = transmitted.size();
        const auto epochs = playback_epochs.size();
        std::optional<PlaybackFhssSchedule> published;
        std::vector<std::pair<std::uint64_t, std::uint64_t>> progress;
        transmit(profile, key, 0, words, "fixture", .22f, {}, {}, {},
            [&](auto supplied, auto total) { progress.emplace_back(supplied, total); }, 1., 0,
            [&](const Crypto&, const PlaybackFhssSchedule& schedule) { published = schedule; });
        playback_schedule_lead = .5;
        if (transmitted.size() != before + 1 || playback_epochs.size() != epochs + 1 ||
            !published || !published->utc_opening || published->words != words.size())
            throw std::runtime_error("Matrix packed UTC playback did not publish its negotiated schedule");
        const auto start = utc_opening_time(*published->utc_opening, profile);
        const auto first = utc_transmit_word_address(profile, start, 0);
        const auto scheduled_seconds = duration<double>(start.time_since_epoch()).count();
        if (first != published->ordinal || std::abs(playback_epochs.back() - scheduled_seconds) > 1.e-6)
            throw std::runtime_error("Matrix packed UTC playback used a different physical start");
        const auto& pcm = transmitted.back();
        if (pcm.size() != profile.audio_samples(profile.word_offset(first, words.size())))
            throw std::runtime_error("Matrix packed UTC playback lost its exact duration");
        require_tx_progress(progress, pcm.size());
        for (std::size_t word = 0; word < words.size(); ++word) {
            const auto ordinal = utc_transmit_word_address(profile, start, word);
            if (ordinal != first + word * stride)
                throw std::runtime_error("Matrix packed UTC continuation skipped the wrong substep");
            const auto at = profile.audio_samples(profile.word_offset(first, word));
            const auto expected = modulate_audio(profile, make_schedule(profile, key, ordinal), words[word], .22f, at,
                expected_train_neighbors(profile, key, words, word, 0, start));
            if (at > pcm.size() || expected.size() > pcm.size() - at ||
                !std::equal(expected.begin(), expected.end(), pcm.begin() + at,
                            [](float a, float b) { return std::abs(a - b) < 1.e-6f; }))
                throw std::runtime_error("Matrix packed UTC continuation emitted the wrong keyed PCM");
        }
        exercised = first % stride != 0 && profile.dwell_phase(first) != 0;
        transmitted.resize(before);
    }
    if (!exercised)
        throw std::runtime_error("Matrix packed UTC playback did not exercise a nonzero substep and dwell phase");
}

void require_fhss_adjacent_data() {
    using namespace datapump;
    using namespace datapump::matrix;
    constexpr double center = 1550.137;
    constexpr float amplitude = .22f;
    constexpr std::array<std::uint16_t, 5> words{173, 991, 42, 317, 721};
    const auto key = Crypto::amateur();
    unsigned word_joins = 0, tone_joins = 0, retunes = 0;
    for (const unsigned dwell_ms : {400u, 1000u, 2000u, 4000u}) {
        const Profile profile{.copies = 1, .address_mode = AddressMode::ordinal, .waveform = Waveform::fast_31,
            .audio_carrier_hz = center,
            .fhss = {.mode = FhssMode::list, .dwell_ms = dwell_ms, .shifts_hz = {14e6, 14.01e6, 14.02e6}}};
        if (!profile.packed())
            throw std::runtime_error("Matrix adjacent DATA fixture did not select packed FHSS");
        const DenseFhssCalendar cal(profile);
        std::vector<Schedule> schedules;
        for (std::size_t word = 0; word < words.size(); ++word)
            schedules.push_back(make_schedule(profile, key, word));
        const auto before = transmitted.size();
        transmit(profile, key, 0, words, "fixture", amplitude);
        const auto& pcm = transmitted.back();
        if (transmitted.size() != before + 1 ||
            pcm.size() != profile.audio_samples(cal.word_start(words.size()) - cal.word_start(0)))
            throw std::runtime_error("Matrix adjacent DATA playback lost its exact duration");

        const auto onset = [&](std::size_t word, std::size_t tone) {
            return profile.audio_samples(cal.tone_start(word, tone) - cal.word_start(0));
        };
        for (std::size_t word = 0; word < words.size(); ++word) {
            for (std::size_t tone = 0; tone < cal.count; ++tone) {
                if (!word && !tone) continue;
                const auto prev_word = tone ? word : word - 1;
                const auto prev_tone = tone ? tone - 1 : cal.count - 1;
                const auto current = cal.tone_start(word, tone);
                const auto previous = cal.tone_start(prev_word, prev_tone);
                const bool same_dwell = current / cal.dwell == previous / cal.dwell;
                if (!same_dwell) {
                    ++retunes;
                    const auto boundary = profile.audio_samples(current / cal.dwell * cal.dwell - cal.word_start(0));
                    for (std::size_t i = boundary - 32; i < boundary + 32; ++i)
                        if (pcm[i] != 0.f)
                            throw std::runtime_error("Matrix adjacent DATA crossed a physical retune");
                    continue;
                }
                if (tone) ++tone_joins;
                else ++word_joins;
                const auto frame = onset(word, tone);
                const auto& older = schedules[prev_word].tones[prev_tone];
                const auto& newer = schedules[word].tones[tone];
                const auto old_bin = first_bin + int(older.position[words[prev_word] ^ schedules[prev_word].word_mask]);
                const auto new_bin = first_bin + int(newer.position[words[word] ^ schedules[word].word_mask]);
                const auto quarters = std::remainder(double(int(newer.phase_quarters) - int(older.phase_quarters)), 4.);
                const auto middle = .5 * (old_bin + new_bin) * profile.bin_spacing_hz();
                double width = quarters ? (1. + std::abs(quarters) / 2.) * audio_rate /
                    (1400. - (quarters > 0. ? middle : -middle)) : .0015 * audio_rate;
                const auto jump = std::abs(new_bin - old_bin) * profile.bin_spacing_hz();
                const auto edge = std::max(std::abs(old_bin), std::abs(new_bin)) * profile.bin_spacing_hz();
                if (profile.fsk_rate_hz() <= 15.625 && (jump >= 1000. || (jump >= 500. && edge >= 750.)))
                    width = std::max(width, .006 * audio_rate);
                else if (profile.fsk_rate_hz() <= 31.25 && jump >= 250.)
                    width = std::max(width, .003 * audio_rate);
                for (std::size_t i = frame - 32; i < frame + 32; ++i) {
                    // Integrate the smooth frequency law across the entire
                    // transition, independently of either rendering half.
                    const double t = double(i) - double(frame);
                    const double u = std::clamp(.5 + t / width, 0., 1.);
                    const double frequency_integral = std::pow(u, 6) - 3 * std::pow(u, 5) + 2.5 * std::pow(u, 4);
                    const double phase_fraction = 6 * std::pow(u, 5) - 15 * std::pow(u, 4) + 10 * std::pow(u, 3);
                    const auto phase = 2 * std::numbers::pi *
                        ((center * i + profile.bin_spacing_hz() * (old_bin * t +
                            (new_bin - old_bin) * (width * frequency_integral + std::max(0., t - width / 2.)))) / audio_rate +
                         older.phase_quarters / 4. + quarters / 4. * phase_fraction);
                    const auto expected = amplitude * std::cos(phase);
                    if (std::abs(pcm[i] - expected) > 2.e-5)
                        throw std::runtime_error("Matrix adjacent DATA left a pause or changed the integrated transition phase");
                }
                // Render across the join using separate requests, including
                // the case where they belong to different DATA words.
                std::array<float, 64> split{};
                const auto render = [&](std::size_t w, std::size_t at, std::span<float> out) {
                    const auto origin = profile.audio_samples(cal.word_start(w) - cal.word_start(0));
                    const AudioWaveform audio(profile, schedules[w], words[w], amplitude, origin,
                        expected_train_neighbors(profile, key, words, w));
                    if (audio.render(out, at - origin) != out.size())
                        throw std::runtime_error("Matrix adjacent DATA chunk ended early");
                };
                render(prev_word, frame - 32, std::span(split).first(32));
                render(word, frame, std::span(split).subspan(32));
                for (std::size_t i = 0; i < split.size(); ++i)
                    if (std::abs(split[i] - pcm[frame - 32 + i]) > 1.e-6f)
                        throw std::runtime_error("Matrix adjacent DATA changed at a chunk boundary");
            }
        }
        if (pcm.front() != 0.f || std::abs(pcm.back()) > 1.e-6f)
            throw std::runtime_error("Matrix adjacent DATA extended beyond the train");
        const auto isolated = modulate_audio(profile, schedules[1], words[1], amplitude,
            profile.audio_samples(cal.word_start(1) - cal.word_start(0)), DataNeighbors{});
        if (isolated.front() != 0.f || std::abs(isolated.back()) > 1.e-6f)
            throw std::runtime_error("Matrix adjacent DATA extended across a quiet marker");
        const auto pcm_size = pcm.size();
        RadioDriveReport report;
        transmit(profile, key, 0, words, "fixture", RadioPower{}, report);
        const auto& calibrated = transmitted.back();
        if (!report.supported || calibrated.size() != pcm_size)
            throw std::runtime_error("Matrix calibrated adjacent DATA lost its duration");
        const auto energy = [&](std::size_t at) {
            double sum = 0.;
            for (std::size_t i = at; i < at + 128; ++i) sum += double(calibrated[i]) * calibrated[i];
            return sum / 128;
        };
        const auto boundary = onset(1, 0);
        if (cal.tone_start(0, cal.count - 1) / cal.dwell == cal.tone_start(1, 0) / cal.dwell) {
            const auto reference = energy(onset(0, 0) + 256);
            if (energy(boundary - 128) < .2 * reference || energy(boundary) < .2 * reference)
                throw std::runtime_error("Matrix calibrated adjacent DATA inserted a pause");
        }
        transmitted.resize(before);
    }
    if (!word_joins || !tone_joins || !retunes)
        throw std::runtime_error("Matrix adjacent DATA fixture missed a join or retune");
}

void require_fhss_continuous_audio_center() {
    using namespace datapump;
    using namespace datapump::matrix;
    constexpr double center = 1550.137;
    constexpr float amplitude = .22f;
    const Profile profile{.copies = 1, .address_mode = AddressMode::ordinal, .waveform = Waveform::fast_31,
        .audio_carrier_hz = center,
        .fhss = {.mode = FhssMode::list, .dwell_ms = 4000, .shifts_hz = {14e6, 14.01e6, 14.02e6}}};
    const auto key = Crypto::amateur();
    constexpr std::array<std::uint16_t, 3> words{173, 991, 42};
    if (!profile.packed() || profile.groups_per_dwell() != 15)
        throw std::runtime_error("Matrix continuous-carrier fixture lost its shared dwell");
    fixture_iq_rate = profile.iq_rate();
    monitored_iq_samples.store(0);
    std::vector<ScopeTone> tones;
    const auto before = transmitted.size();
    transmit(profile, key, 0, words, "monitored-fixture", amplitude, {},
        [&](CaptureRow row) { monitored_iq_samples.store(row.first_sample + row.sample_count); },
        [&](ScopeTone tone) { tones.push_back(std::move(tone)); });
    if (transmitted.size() != before + 1 || tones.size() != words.size() * profile.tone_count())
        throw std::runtime_error("Matrix continuous-carrier playback lost its PCM or tone monitor");
    const auto& pcm = transmitted.back();
    if (pcm.size() != profile.audio_samples(profile.word_offset(0, words.size())))
        throw std::runtime_error("Matrix continuous-carrier playback changed length");
    bool distinguishes_reset = false;
    double first_shift = 0.;
    for (std::size_t word = 0; word < words.size(); ++word) {
        const auto schedule = make_schedule(profile, key, word);
        const auto& tone = schedule.tones.front();
        const double shift = profile.fhss.shifts_hz[tone.fhss_channel];
        if (!word) first_shift = shift;
        else if (shift != first_shift)
            throw std::runtime_error("Matrix continuous-carrier fixture changed RF within the dwell");
        const auto origin = profile.audio_samples(profile.word_offset(0, word));
        const auto onset = profile.audio_samples(profile.tone_offset(0, word));
        const auto bin = first_bin + int(tone.position[words[word] ^ schedule.word_mask]);
        const auto phase = tone.phase_quarters * std::numbers::pi / 2;
        const auto expected = modulate_audio(profile, schedule, words[word], amplitude, origin,
            expected_train_neighbors(profile, key, words, word));
        if (!std::equal(expected.begin(), expected.end(), pcm.begin() + origin,
                        [](float a, float b) { return std::abs(a - b) < 1.e-6f; }))
            throw std::runtime_error("Matrix continuous-carrier playback reset the keyed PCM origin");
        for (std::size_t i = 256; i < 272; ++i) {
            const auto local = onset + i;
            const auto angle = 2 * std::numbers::pi *
                (center * (origin + local) + bin * profile.bin_spacing_hz() * i) / audio_rate + phase;
            const auto reset = 2 * std::numbers::pi *
                (center * local + bin * profile.bin_spacing_hz() * i) / audio_rate + phase;
            const auto actual = pcm[origin + local];
            if (std::abs(actual - amplitude * std::cos(angle)) > 2.e-5)
                throw std::runtime_error("Matrix continuous-carrier PCM disagreed with the analytic phase");
            if (word && std::abs(amplitude * (std::cos(angle) - std::cos(reset))) > .05)
                distinguishes_reset = true;
        }
        const auto& observed = tones[word * profile.tone_count()];
        constexpr std::array<Sample, 4> quarters{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
        if (!observed.phase_alignment_verified || std::abs(observed.phase_correction) > 1.e-6 ||
            observed.hop_shift_hz != shift || observed.position != tone.position[words[word] ^ schedule.word_mask] ||
            std::abs(observed.iq[3] - amplitude * quarters[tone.phase_quarters]) > .035f)
            throw std::runtime_error("Matrix continuous-carrier monitor retained a word-local phase reset");
    }
    if (!distinguishes_reset)
        throw std::runtime_error("Matrix continuous-carrier fixture did not distinguish a word-local reset");
    transmitted.resize(before);

    // Fractional audio tuning also retains its carrier phase without FHSS.
    auto fixed = profile;
    configure_fhss(fixed, {});
    transmit(fixed, key, 0, words, "fixture", amplitude);
    const auto& fixed_pcm = transmitted.back();
    const auto second_start = fixed.audio_samples(fixed.word_offset(0, 1));
    const auto second = modulate_audio(fixed, make_schedule(fixed, key, 1), words[1], amplitude, second_start,
        expected_train_neighbors(fixed, key, words, 1));
    if (second_start > fixed_pcm.size() || second.size() > fixed_pcm.size() - second_start ||
        !std::equal(second.begin(), second.end(), fixed_pcm.begin() + second_start,
                    [](float a, float b) { return std::abs(a - b) < 1.e-6f; }))
        throw std::runtime_error("Matrix non-FHSS playback reset its fractional carrier phase");
    transmitted.resize(before);
}

void require_carrier_audio() {
    using namespace datapump;
    using namespace datapump::matrix;
    Profile profile;
    profile.copies = 1;
    profile.fhss = {.mode = FhssMode::list, .dwell_ms = 400,
                    .shifts_hz = {14'000'000., 14'010'000.}};
    const auto key = Crypto::amateur();
    const std::array words{std::uint16_t{713}, std::uint16_t{42}};
    CarrierSettings settings;
    settings.data_watts = .01;
    settings.helper_watts = .1;
    settings.ratio_limit_db = 20;
    settings.callsign = "W1TEST";
    transmit(profile, key, 17, words, "fixture", .2f);
    const auto baseline = transmitted.back();
    transmit(profile, key, 17, words, "fixture", .2f, {}, {}, {}, {}, 1., 0, {}, settings);
    const auto& mixed = transmitted.back();
    if (mixed.size() != baseline.size()) throw std::runtime_error("Helper changed DATA duration");
    double difference = 0;
    for (std::size_t frame = 0; frame < mixed.size(); ++frame) {
        if (!std::isfinite(mixed[frame]) || std::abs(mixed[frame]) > .20001)
            throw std::runtime_error("Helper exceeded uncalibrated peak bound");
        difference += std::abs(mixed[frame] - baseline[frame]);
    }
    if (difference < 1) throw std::runtime_error("Helper was absent from live PCM");

    RadioPower power{.fsk_watts = .01, .calibrated_pep_watts = 10., .carrier = settings};
    RadioDriveReport report;
    transmit(profile, key, 17, words, "fixture", power, report);
    if (!report.supported || !report.helper_mean_watts || *report.helper_mean_watts <= 0 ||
        report.reconstructed_pep_watts > power.calibrated_pep_watts)
        throw std::runtime_error("Helper calibrated playback was not reported");
    const auto calls = playback_calls.load();
    power.calibrated_pep_watts = .001;
    bool rejected = false;
    try { transmit(profile, key, 17, words, "fixture", power, report); }
    catch (const Error&) { rejected = true; }
    if (!rejected || report.supported || playback_calls.load() != calls)
        throw std::runtime_error("Helper calibrated playback exceeded peak budget");
    playback_passband = 2000;
    rejected = false;
    try { transmit(profile, key, 17, words, "fixture", .2f, {}, {}, {}, {}, 1., 0, {}, settings); }
    catch (const Error&) { rejected = true; }
    playback_passband = 24000;
    if (!rejected) throw std::runtime_error("Helper accepted insufficient output passband");
}

void require_fhss_audio() {
    using namespace datapump;
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .fhss = {.mode = FhssMode::list, .dwell_ms = 400,
        .shifts_hz = {14'000'000., 14'010'000.}}};
    const auto key = Crypto::amateur();
    const RadioPower power;
    RadioDriveReport report;
    transmit(profile, key, 17, std::uint16_t{713}, "fixture", power, report);
    if (!report.supported || report.reconstructed_pep_watts > power.calibrated_pep_watts ||
        !(report.composite_mean_watts > .75 * power.fsk_watts &&
          report.composite_mean_watts < .90 * power.fsk_watts) ||
        transmitted.back().size() != profile.audio_samples(profile.block_samples()))
        throw std::runtime_error("Matrix short FHSS lost its guarded calibrated envelope");

    auto rolling = profile;
    rolling.cells_per_tone = 400;
    const auto before = playback_calls.load();
    bool rejected = false;
    try { transmit(rolling, key, 17, std::uint16_t{713}, "fixture", power, report); }
    catch (const Error&) { rejected = report.status.find("gated power") != std::string::npos; }
    if (!rejected || report.supported || playback_calls.load() != before)
        throw std::runtime_error("Matrix used an ungated calibration for rolling FHSS playback");
}

// Compare the bounded, cell-reusing calibrated generator and its shortened
// power measurement with a fully materialized, continuously interpolated
// timeline. Include both a word join and a scheduled physical absence.
void require_rolling_calibrated_joins() {
    using namespace datapump;
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .cells_per_tone = wide_eme_coarse_hold,
        .position_pool = PositionPool::hf_wide_offset, .address_mode = AddressMode::utc,
        .waveform = Waveform::fast_62, .wide_eme_capture = true};
    // The EME train fixture can still own this UTC interval. Its mock
    // provider finishes immediately, so use an independent key domain.
    const auto key = Crypto::temporary();
    const std::array<std::uint16_t, 4> train{0x12e, 0x2d1, quiet_transmit_slot, 0x221};
    const RadioPower power{.fsk_watts = .04, .calibrated_pep_watts = 1.};
    RadioDriveReport report;
    transmit(profile, key, 0, train, "fixture", power, report, {}, {}, {}, {}, 1., 1);
    const auto opening = scheduled_data_time(profile);
    const auto block = profile.block_samples();
    std::vector<Sample> iq(block * train.size());
    for (std::size_t word = 0; word < train.size(); ++word) {
        if (train[word] == quiet_transmit_slot) continue;
        const auto schedule = expected_utc_schedule(profile, key, opening, word);
        const auto adjacent = expected_train_neighbors(profile, key, train, word, 0, opening);
        modulate_into(profile, schedule, train[word], std::span(iq).subspan(block * word, block), 1.f, adjacent);
    }
    const auto scale = static_cast<float>(std::sqrt(2.) * std::sqrt(power.fsk_watts));
    std::vector<float> input_i(iq.size()), input_q(iq.size());
    for (std::size_t i = 0; i < iq.size(); ++i) {
        input_i[i] = iq[i].real() * scale;
        input_q[i] = iq[i].imag() * scale;
    }
    std::vector<float> real(profile.audio_samples(iq.size())), imag(real.size());
    audio::Resampler ref_i(profile.iq_rate(), rate), ref_q(profile.iq_rate(), rate);
    const auto& pcm = transmitted.back();
    if (!report.supported || !profile.smooth_tones() || !profile.long_tone_energy() ||
        pcm.size() != real.size() || ref_i.process(input_i, real, true).produced != real.size() ||
        ref_q.process(input_q, imag, true).produced != imag.size())
        throw std::runtime_error("Matrix rolling calibration fixture lost its PCM timeline");
    const auto step = 2 * std::numbers::pi * profile.transmit_audio_center_hz() / rate;
    const auto drive = std::sqrt(.5) / std::sqrt(power.calibrated_pep_watts);
    double peak = 0, energy = 0;
    for (std::size_t i = 0; i < real.size(); ++i) {
        const auto expected = (real[i] * std::cos(step * i) - imag[i] * std::sin(step * i)) * drive;
        if (std::abs(pcm[i] - expected) > 1.e-6)
            throw std::runtime_error("Matrix calibrated rolling join differs at PCM frame " + std::to_string(i));
        const auto watts = .5 * (double(real[i]) * real[i] + double(imag[i]) * imag[i]);
        energy += watts;
        peak = std::max(peak, watts);
    }
    if (std::abs(report.sampled_peak_watts - power.fsk_watts) > 1.e-6 ||
        std::abs(report.reconstructed_pep_watts - peak) > 1.e-6 ||
        std::abs(report.composite_mean_watts - energy / pcm.size()) > 1.e-6)
        throw std::runtime_error("Matrix bounded rolling preflight disagrees with full reconstructed IQ");
    transmitted.pop_back();
}

void require_extended_calibrated_transmit() {
    using namespace datapump;
    using namespace datapump::matrix;
    require_rolling_calibrated_joins();
    const Profile profile{.copies = 1, .cells_per_tone = 16000};
    const auto key = Crypto::amateur();
    constexpr std::uint64_t ordinal = 17;
    constexpr std::uint16_t payload = 713;
    const RadioPower power;
    RadioDriveReport report;
    std::uint64_t total_frames = 0;
    bool interrupted = false;
    try {
        transmit(profile, key, ordinal, payload, "interrupted-opening-fixture", power, report, {}, {}, {},
            [&](std::uint64_t, std::uint64_t total) { total_frames = total; });
    } catch (const Error& error) {
        interrupted = std::string_view(error.what()) == "fixture interrupted UTC playback during the opening word";
    }
    if (!interrupted || !report.supported || interrupted_opening_pcm.size() != 4096 ||
        total_frames != std::uint64_t(profile.block_samples()) * rate / profile.iq_rate() ||
        std::abs(report.composite_mean_watts / power.fsk_watts - 1.) > .01 ||
        report.reconstructed_pep_watts < .99 * report.sampled_peak_watts ||
        report.reconstructed_pep_watts > report.calibrated_pep_watts)
        throw std::runtime_error("Extended Matrix calibrated TX did not prepare bounded PEP and full playback time.");

    const auto schedule = make_schedule(profile, key, ordinal);
    std::array<Sample, cell_samples> iq;
    datapump::matrix::detail::long_tone_cell(schedule, payload, 0, iq);
    std::array<float, cell_samples> input_i{}, input_q{};
    const auto scale = static_cast<float>(std::sqrt(2.) * std::sqrt(power.fsk_watts));
    for (std::size_t i = 0; i < iq.size(); ++i) {
        input_i[i] = iq[i].real() * scale;
        input_q[i] = iq[i].imag() * scale;
    }
    std::vector<float> real(interrupted_opening_pcm.size()), imag(real.size());
    audio::Resampler ref_i(profile.iq_rate(), rate), ref_q(profile.iq_rate(), rate);
    if (ref_i.process(input_i, real, false).produced != real.size() ||
        ref_q.process(input_q, imag, false).produced != imag.size())
        throw std::runtime_error("Extended Matrix TX fixture did not generate its reference PCM.");
    const auto step = 2 * std::numbers::pi * grid_center_hz / rate;
    const auto drive = std::sqrt(.5) / std::sqrt(power.calibrated_pep_watts);
    for (std::size_t i = 0; i < real.size(); ++i) {
        const auto expected = (real[i] * std::cos(step * i) - imag[i] * std::sin(step * i)) * drive;
        if (std::abs(interrupted_opening_pcm[i] - expected) > 1.e-7)
            throw std::runtime_error("Extended Matrix calibrated TX changed the keyed opening waveform.");
    }
    interrupted_opening_pcm.clear();

    Profile coded{.copies = 2, .address_mode = AddressMode::utc,
        .waveform = Waveform::mid_15_62};
    coded.coded_mfsk = true;
    coded.validate();
    std::array<std::uint16_t, 64> words{};
    for (std::size_t i = 0; i < words.size(); ++i) words[i] = static_cast<std::uint16_t>((713 + 37 * i) & 0x3ff);
    const auto check_coded_playback = [&](const Profile& selected) {
        total_frames = 0;
        interrupted = false;
        try {
            transmit(selected, key, ordinal, words, "interrupted-coded-fixture", power, report, {}, {}, {},
                [&](std::uint64_t, std::uint64_t total) { total_frames = total; });
        } catch (const Error& error) {
            interrupted = std::string_view(error.what()) == "fixture interrupted UTC playback during the opening word";
        }
        const auto expected_frames = std::uint64_t(selected.block_samples()) * words.size() * rate / selected.iq_rate();
        if (!interrupted || !report.supported || interrupted_opening_pcm.size() != coded_opening_frames ||
            total_frames != expected_frames ||
            std::abs(report.composite_mean_watts / power.fsk_watts - 1.) > .01 ||
            report.reconstructed_pep_watts < .99 * report.sampled_peak_watts ||
            report.reconstructed_pep_watts > report.calibrated_pep_watts)
            throw std::runtime_error("Coded Matrix MFSK calibrated TX failed: interrupted=" + std::to_string(interrupted) +
                " supported=" + std::to_string(report.supported) + " pcm=" + std::to_string(interrupted_opening_pcm.size()) +
                " frames=" + std::to_string(total_frames) + "/" + std::to_string(expected_frames) +
                " mean=" + std::to_string(report.composite_mean_watts) + " sampled=" +
                std::to_string(report.sampled_peak_watts) + " pep=" + std::to_string(report.reconstructed_pep_watts) +
                " limit=" + std::to_string(report.calibrated_pep_watts));
        const auto coded_data_start = scheduled_data_time(selected);
        auto coded_schedule = expected_utc_schedule(selected, key, coded_data_start, 0);
        // Walk the first physical word independently from the compact
        // placement cache. It contains contributions from every lane.
        const auto depth = selected.mfsk_group(words.size(), 0).depth;
        if (selected.copies != 2 || depth != 32u)
            throw std::runtime_error("Calibrated PCM check lost its tone-level interleaving");
        const auto destination = words.front() ^ coded_schedule.word_mask;
        for (unsigned lane = 0; lane < depth; ++lane) {
            const auto source = expected_utc_schedule(selected, key, coded_data_start, lane);
            const auto masked = words[lane] ^ source.word_mask;
            for (unsigned i = 0; i < symbols; ++i) {
                constexpr unsigned bases[] = {0,0,6,7,9,12,16,21};
                const auto stride = depth > 7 ? 0u : lane ? bases[depth] + lane : depth;
                const auto visit = depth > 7 ? Profile::mfsk_visit(depth, i, lane) :
                    depth == 7 && !lane ? symbols - 1 - i : i == 31 ? i : stride * i % 31;
                auto step = depth > 7 ? 1 + Profile::mfsk_rotation(visit ^ 0x9e3779b9u, depth - 1) : 1;
                while (std::gcd(step, depth) != 1) ++step;
                const auto index = depth * visit + (step * lane + Profile::mfsk_rotation(visit, depth)) % depth;
                if (index >= coded_schedule.tones.size()) continue;
                auto& placed = coded_schedule.tones[index];
                placed.position[destination] = source.tones[i].position[masked];
                placed.phase_quarters = source.tones[i].phase_quarters;
                placed.symbol = source.tones[i].symbol;
            }
        }
        const auto coded_pcm_reference = modulate_audio(selected, coded_schedule, words.front(),
            static_cast<float>(std::sqrt(power.fsk_watts / power.calibrated_pep_watts)));
        double measured_audio_peak = 0;
        for (const auto sample : coded_pcm_reference)
            measured_audio_peak = std::max(measured_audio_peak, std::abs(double(sample)));
        if (measured_audio_peak > std::sqrt(power.fsk_watts / power.calibrated_pep_watts) * (1. + 1.e-6) ||
            report.sampled_peak_watts != power.fsk_watts || report.reconstructed_pep_watts != power.fsk_watts ||
            std::abs(report.full_scale_peak_fraction - std::sqrt(power.fsk_watts / power.calibrated_pep_watts)) > 1.e-12)
            throw std::runtime_error("Coded Matrix MFSK calibrated PEP exceeded its constant-envelope power reference: audio=" +
                std::to_string(measured_audio_peak) + " expected=" + std::to_string(std::sqrt(power.fsk_watts / power.calibrated_pep_watts)) +
                " reported=" + std::to_string(report.full_scale_peak_fraction) + " sampled=" +
                std::to_string(report.sampled_peak_watts) + " pep=" + std::to_string(report.reconstructed_pep_watts));
        for (std::size_t i = 0; i < interrupted_opening_pcm.size(); ++i) {
            const auto expected = coded_pcm_reference[i];
            if (std::abs(interrupted_opening_pcm[i] - expected) > 1.e-7)
                throw std::runtime_error("Coded Matrix MFSK calibrated TX did not transmit the selected tone.");
        }
        interrupted_opening_pcm.clear();
        return coded_data_start;
    };
    const auto coded_data_start = check_coded_playback(coded);
    const auto coded_opening = utc_opening_address(coded_data_start, coded);
    const auto coded_schedule = expected_utc_schedule(coded, key, coded_data_start, 0);
    const auto coded_iq = modulate(coded, coded_schedule, payload);
    const auto coded_word = static_cast<std::uint16_t>(payload ^ coded_schedule.word_mask);
    if (coded.tone_samples() != 1280 || coded.fsk_rate_hz() != 6.25 ||
        coded_schedule.tones.size() != coded.tone_count() || coded_iq.size() != coded.block_samples())
        throw std::runtime_error("Coded Matrix MFSK lost its 6.25-symbol/s word geometry.");
    for (std::size_t tone = 0; tone < coded.tone_count(); ++tone) {
        const auto bin = static_cast<int>(coded_schedule.tones[tone].position[coded_word]) + first_bin;
        const auto phase = coded_schedule.tones[tone].phase_quarters * std::numbers::pi / 2.;
        for (std::size_t local = 32; local + 32 < coded.tone_samples(); ++local) {
            const auto cycles = std::remainder(double(bin) * local / cell_samples, 1.);
            const auto expected = Sample(std::polar(1., phase + 2 * std::numbers::pi * cycles));
            if (std::abs(coded_iq[tone * coded.tone_samples() + local] - expected) > 1.e-6f)
                throw std::runtime_error("Coded Matrix MFSK changed a selected flat tone's phase.");
        }
        for (std::size_t local = 0; local < coded.tone_samples(); ++local) {
            const auto index = tone * coded.tone_samples() + local;
            if (index >= 32 && index + 32 < coded_iq.size() && std::abs(std::abs(coded_iq[index]) - 1.f) > 1.e-6f)
                throw std::runtime_error("Coded Matrix MFSK lost constant envelope during a tone transition.");
        }
    }
    const auto preview = preview_transmission(profile, key, ordinal, payload, {.block_en0_db = 90});
    if (preview.rows.size() != 512 || preview.rows.front().first_sample != 0 ||
        preview.rows.back().first_sample < profile.block_samples() - profile.tone_samples())
        throw std::runtime_error("Extended Matrix preview did not span the physical word in bounded rows.");
    const auto peak = std::ranges::max_element(preview.rows.back().power_db) - preview.rows.back().power_db.begin();
    const auto last_position = schedule.tones.back().position[payload ^ schedule.word_mask];
    if (preview.first_hz + peak * preview.bin_spacing_hz != grid_center_hz + profile.position_hz(last_position))
        throw std::runtime_error("Extended Matrix preview lost the scheduled frequency of the final tone.");
    const auto coded_preview = preview_transmission(coded, key, coded_schedule.ordinal, payload,
        {.block_en0_db = 90, .utc_opening = coded_opening});
    const auto coded_row = std::ranges::max_element(coded_preview.rows[4].power_db) -
        coded_preview.rows[4].power_db.begin();
    const auto next_position = coded_schedule.tones[1].position[coded_word];
    const auto coded_peak_hz = coded_preview.first_hz + coded_row * coded_preview.bin_spacing_hz;
    if (std::abs(coded_peak_hz - (grid_center_hz + coded.position_hz(next_position))) >
        coded_preview.bin_spacing_hz / 2)
        throw std::runtime_error("Coded Matrix MFSK preview did not show the next selected tone.");

    // Use a separate channel for the second reservation at this UTC opening.
    auto fast_coded = coded;
    fast_coded.mfsk_looks = 1;
    fast_coded.fec_channel = 1;
    fast_coded.validate();
    check_coded_playback(fast_coded);

    auto maximum_coded = coded;
    maximum_coded.copies = 256;
    maximum_coded.validate();
    const auto maximum_preview = preview_transmission(maximum_coded, key, ordinal, payload,
        {.block_en0_db = 90});
    if (maximum_preview.rows.size() != 512 ||
        maximum_preview.rows.back().first_sample >= maximum_coded.block_samples())
        throw std::runtime_error("Maximum-size coded Matrix MFSK preview did not stay within bounded FFT rows.");
}

constexpr datapump::matrix::Profile crystal_audio_profile() {
    using namespace datapump::matrix;
    return {.copies = 1, .cells_per_tone = 96, .nominal_shift_hz = wide_offset_nominal_shift_hz,
        .position_pool = PositionPool::hf_wide_offset, .address_mode = AddressMode::utc,
        .waveform = Waveform::mid_15, .wide_if_capture = true};
}

void require_live_pilot_tuning() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    const auto profile = crystal_audio_profile();
    const auto key = Crypto::amateur();
    auto search = plan_search_for_profile({.path_loss_db = 130., .shift_hz = 30.e6,
        .baseband_oscillator = "crystal", .shift_oscillator = "crystal", .experimental_daily_carrier = true}, profile);
    search.compute = Compute::cpu;
    search.keep_detector = false;
    search.workers = 2;
    // The public guarded capture supports this deliberately off-center pair.
    search.carrier_radius_hz = 565;
    search.long_carrier_wander_hz = std::min(search.long_carrier_wander_hz, 565.f);
    constexpr double error_hz = 460.;
    const double center = profile.receive_audio_center_hz();
    captured.assign(7 * rate / 2, 0.f);
    // Two steady pilots with the specified -3 dB relative power, followed
    // by a dropout longer than the tracking hold time.
    for (std::size_t n = 0; n < rate; ++n) {
        const double t = double(n) / rate;
        captured[n] = float(.2 * std::cos(2 * std::numbers::pi * (center + 1250 + error_hz) * t) +
                            .2 * std::sqrt(.5) * std::cos(2 * std::numbers::pi * (center - 1250 + error_hz) * t));
    }
    fixture_iq_rate = profile.iq_rate();
    capture_segments = {{0, UtcTime{seconds{1'800'000'000}}}};
    const auto old_passband = capture_passband;
    capture_passband = profile.capture_audio_high_hz();
    std::optional<HelperTuningReport> locked, final;
    for (bool enabled : {true, false}) {
        search.track_helper = enabled;
        processed_iq_samples.store(0);
        listen(profile, key, search, "fixture", [&](SessionUpdate update) {
            processed_iq_samples.store(update.processing.received);
            const auto& report = update.processing.helper_tuning;
            if (report && report->tracking && std::abs(report->offset_hz - error_hz) < 3.) locked = report;
            final = report;
        });
        if (enabled && (!locked || !locked->scans || !locked->recenters || !final || final->tracking))
            throw std::runtime_error("Matrix live pilot pair did not acquire the positive dial error and release on dropout");
        if (!enabled && final)
            throw std::runtime_error("Matrix live receive reported pilot tuning with tracking disabled");
    }
    capture_passband = old_passband;
    capture_segments.clear();
    captured.clear();
    fixture_iq_rate = sample_rate;
}

void require_satellite_calendar_capture(bool grouped) {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    const Profile primary{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                          .satellite_channel = SatelliteChannel::scheduled(44909),
                          .coded_mfsk = true, .mfsk_looks = 1};
    auto secondary = primary;
    if (grouped) secondary.copies = 7;
    else secondary.mfsk_looks = 2;
    const Search search{.quiet_slots = satellite_quiet_slots, .carrier_radius_hz = 0, .workers = 2,
                        .compute = Compute::cpu, .keep_detector = false, .spread = false,
                        .acquisition_window_samples = 800};
    const std::array alternatives{ReceiveAlternative{secondary, search}};
    const auto key = Crypto::amateur();
    constexpr std::array<std::uint16_t, 7> words{0x152, 41, 15, 731, 421, 824, 87};
    const auto first = std::span(words).first(grouped ? 7 : 1);
    constexpr std::uint16_t second = 0x327;
    // After the grouped calendar's five physical quiet slots, four more
    // slots of evidence are still required before it releases the dial.
    // The entire second message occurs during that lookahead.
    const auto start = utc_data_start_at_or_after(UtcTime{seconds{1800000000}}, secondary);
    const auto block = nanoseconds(secondary.block_samples() * secondary.iq_sample_period_ns());
    const auto next = utc_data_start_at_or_after(start + block * (first.size() + satellite_quiet_slots), primary);
    const auto lead = rate / 20;
    fixture_iq_rate = primary.iq_rate();
    captured.assign(lead, 0.f);
    capture_segments = {{0, start - milliseconds(50)}};
    matrix::detail::TransmissionWordContext tx(secondary, key, utc_transmit_word_address(secondary, start, 0),
                                                utc_opening_address(start, secondary), first);
    for (std::size_t i = 0; i < first.size(); ++i) {
        const auto word = tx.prepare(i);
        const auto pcm = modulate_audio(secondary, word.schedule, word.payload, .25f,
                                        captured.size() - lead, word.adjacent);
        captured.insert(captured.end(), pcm.begin(), pcm.end());
    }
    const auto next_pcm = modulate_audio(primary, expected_utc_schedule(primary, key, next, 0), second, .25f);
    captured.resize(lead + std::llround(duration<double>(next - start).count() * rate), 0.f);
    captured.insert(captured.end(), next_pcm.begin(), next_pcm.end());
    const auto extra = secondary.receive_quiet_span(satellite_quiet_slots) - satellite_quiet_slots;
    append_quiet(captured, std::max(7 * primary.audio_samples(primary.block_samples()),
                                  extra * secondary.audio_samples(secondary.block_samples())) + rate);
    const auto before = captures_started.load();
    unsigned completed = 0, decoded = 0, quiet = 0;
    listen(primary, key, search, "fixture", [&](SessionUpdate update) {
        processed_iq_samples.store(update.processing.received);
        if (update.processing.input_gaps) throw std::runtime_error("Calendar resume caused a false capture gap");
        for (const auto& receipt : update.receipts) {
            if (completed >= 2 || update.receive_calendar != 1 - completed)
                throw std::runtime_error("Matrix PCM receipt came from the wrong satellite calendar");
            if (receipt.decision == Decision::data) {
                if (decoded >= (completed ? 1 : first.size()) || receipt.payload != (completed ? second : first[decoded]))
                    throw std::runtime_error("Matrix PCM mixed competing calendar DATA");
                ++decoded;
            } else if (receipt.decision == Decision::quiet) ++quiet;
            else if (receipt.decision == Decision::complete) {
                if (decoded != (completed ? 1 : first.size()) || quiet + 1 != satellite_quiet_slots)
                    throw std::runtime_error("Matrix PCM calendar closed without five physical quiet slots");
                quiet = decoded = 0;
                ++completed;
            }
        }
    }, {}, {}, {}, {}, false, {}, audio::ChannelMode::left_mono, {}, alternatives);
    if (captures_started.load() != before + 1 || completed != 2)
        throw std::runtime_error("Matrix PCM did not recover both calendars on a single capture");
    capture_segments.clear();
    captured.clear();
    fixture_iq_rate = sample_rate;
}

#include "matrix_if_held.hpp"
#include "matrix_if_so131.hpp"

// Optional, bounded acquisition contrast. The narrowest public Auto
// bank is AO-7 A. Check its actual fine radius on two different grids.
// This counts centre estimates only, separately from DATA acceptance.
void satellite_if_contrast() {
    using namespace datapump;
    const auto sweep=[](double cn0,int positions,int dwell,int blocks,double radius,int minimum) {
        const bool slow=dwell>3072;
        const double edge=slow?2500.:6000.;
        const float amplitude=cn0<0?0.f:float(std::sqrt(2*std::pow(10.,.1*cn0)/rate));
        int early=0,final=0,wrong=0;
        for(int seed=0;seed<12;++seed) {
            auto rx=std::make_unique<matrix::detail::SatelliteIf>();
            std::mt19937 random(5600+seed);
            std::normal_distribution<float> white;
            const double off=cn0<0?0.:(seed&1?1:-1)*(slow?620+160*seed:1950+307*seed);
            constexpr double tau=2*std::numbers::pi;
            double phase=.2;
            int tone=0;
            std::array<float,1024> re,im;
            for(int k=0;k<blocks;++k) {
                for(int j=0;j<1024;++j) {
                    const int n=j+1024*k;
                    if(n%dwell==0)tone=int(random()%positions)-positions/2;
                    phase+=tau*(off+tone*(2000./positions))/rate;
                    const auto z=std::polar(amplitude,float(std::remainder(phase,tau)))+
                                 std::polar(4.f,float(std::remainder(tau*1127*n/rate,tau)));
                    re[j]=z.real()+white(random);
                    im[j]=z.imag()+white(random);
                }
                rx->process(re,im,{-edge,edge,0});
                if(k==(slow?2303:95))early+=std::abs(rx->offset_hz()-off)<=radius;
            }
            final+=std::abs(rx->offset_hz()-off)<=radius;
            wrong+=rx->offset_hz()!=0&&std::abs(rx->offset_hz()-off)>radius;
        }
        std::cout<<positions<<" tones, "<<double(dwell)/rate<<" s, ";
        if(cn0<0)std::cout<<"line and noise only";
        else std::cout<<cn0<<" dB-Hz";
        std::cout<<", early "<<early<<"/12, final "<<final<<"/12, wrong "<<wrong<<'\n';
        if(final<minimum)throw std::runtime_error("Satellite IF centre acquisition regression");
    };
    for(double level:{-1.,20.,23.,26.,29.,32.,35.,38.})
        sweep(level,32,3072,192,level<0?0:291,level<0?12:level>=29?9:0);
    sweep(-1,64,61440,3072,0,12);
    sweep(23.106,32,122880,3072,146.14,9);
    sweep(24.505,64,61440,3072,146.14,9);
    sweep(26.651,32,122880,3072,291.15,9);
}

// Coarse acquisition only. Both centres lie far from the starting
// prior, but the displaced grids still overlap by nearly three quarters.
void require_if_continuous_shift() {
    using namespace datapump;
    for(double hold:{.0426666666667,.160,.320,.640,1.280,2.560}) {
        auto scout=std::make_unique<matrix::detail::SatelliteIf>();
        std::array<float,1024> re,im;
        std::mt19937 rng(1701);
        std::uint64_t sample=0;
        for(double target:{-2120.,-1604.}) {
            for(int frame=0;frame<768;++frame) {
                for(std::size_t i=0;i<re.size();++i,++sample) {
                    const double t=double(sample)/rate;
                    const double hz=-1000+(std::uint64_t(t/hold)*7%32)*62.5;
                    const auto phase=2*std::numbers::pi*t;
                    auto z=std::polar(.08,phase*(target+hz))+std::polar(.02,phase*4217)+
                           std::polar(.0005,2*std::numbers::pi*rng()/rng.max());
                    re[i]=z.real(); im[i]=z.imag();
                }
                scout->process(re,im,{-6000,6000,0});
            }
            if(std::abs(scout->offset_hz()-target)>290)
                throw std::runtime_error("IF failed continuous displacement at "+std::to_string(hold)+" s");
        }
    }
}

datapump::audio::ReceiveTuning console_dial(const datapump::matrix::Profile& p,bool lsb) {
    using namespace datapump;
    // No DATA carrier or residual in this callback, only the offset of
    // the requested SSB dial from the actual FM receive VFO.
    return matrix::console_if_tuning([lsb](double utc)->std::optional<audio::TuningSegment> {
        if(utc<0)return {};
        return audio::TuningSegment{lsb?900.:-2800.,0,utc+.1,1,0,utc>0,{},lsb};
    },p);
}

void require_console_if_calibration() {
    using namespace datapump;
    using namespace datapump::matrix;
    // A single stationary line must stay put. Test an ordinal Console
    // receiver without a satellite calendar or a satellite tracking prior.
    const Profile p;
    const auto key=Crypto::amateur();
    Search search;
    search.workers=1;
    search.compute=Compute::cpu;
    search.keep_detector=search.spread=false;
    constexpr double offset=347.25,tau=2*std::numbers::pi;
    const auto audio_center=p.receive_audio_center_hz();
    for(const bool lsb:{false,true}) {
        const auto tuning=console_dial(p,lsb);
        const auto segment=tuning(1);
        const auto center=lsb?900.-audio_center:-2800.+audio_center;
        if(tuning(-1)||tuning(0)||!segment||!segment->satellite_if||segment->if_lsb!=lsb||
           segment->offset_hz!=center)
            throw std::runtime_error("Matrix Console IF accepted an unassigned dial or misplaced its sideband");
        const ReceiveCalibration calibration{lsb?-173.:187.,lsb?53.:-67.};
        const double step=calibration.source_step();
        capture_segments={{0,UtcTime{std::chrono::seconds{12345}},false,step}};
        captured.resize(4*rate/5);
        // The physical RF oscillator moves both IFs in the same sense.
        const auto hz=12000+center+(lsb?-offset:offset)-calibration.shift_hz;
        for(std::size_t i=0;i<captured.size();++i)
            captured[i]=float(.2*std::cos(tau*hz*i/(rate*step)));
        std::vector<CaptureRow> rows;
        std::vector<float> monitor;
        bool wrong_rate=false;
        listen(p,key,search,"satellite-if-fixture",{},{},{},
            [&](CaptureRow row){rows.push_back(std::move(row));},{},false,tuning,
            audio::ChannelMode::left_mono,calibration,{},[&](std::span<const float> block,unsigned hz) {
                if(!block.empty()&&hz!=8000)wrong_rate=true;
                monitor.insert(monitor.end(),block.begin(),block.end());
            });
        if(rows.size()<4||wrong_rate||monitor.size()!=captured.size()/6)
            throw std::runtime_error("Matrix Console IF lost calibrated IQ or its Legacy monitor");
        for(const auto& row:rows) {
            const auto first=row.iq[64];
            if(std::abs(std::abs(first)-.2)>.001)throw std::runtime_error("Matrix Console IF lost tone");
            for(std::size_t i=65;i<row.sample_count;++i)
                if(std::abs(row.iq[i]-first*Sample(std::polar(1.,tau*offset*(i-64)/p.iq_rate_hz())))>.001f)
                    throw std::runtime_error("Matrix Console IF lost oscillator correction or mirrored DATA");
        }
        std::complex<double> peak{};
        for(std::size_t i=0;i<monitor.size();++i)
            peak+=std::polar(1.,-tau*(audio_center+offset)*i/8000)*double(monitor[i]);
        if(std::abs(peak)<.09*monitor.size())
            throw std::runtime_error("Legacy monitor did not receive the requested Console sideband");
    }
}

datapump::matrix::Search satellite_if_search() {
    using namespace datapump::matrix;
    Search search;
    search.carrier_radius_hz=290.f;
    search.quiet_slots=satellite_quiet_slots;
    search.workers=2;
    search.compute=Compute::cpu;
    search.wide_offset_guard_hz=85;
    search.spread=true;
    search.spread_bins=10;
    search.mfsk_offset_windows=true;
    search.carrier_slew_hz_per_second=.05f;
    search.keep_detector=false;
    search.satellite_carrier_tracking=true;
    return search;
}

// Let the real UTC scheduler select the opening *after* the monitor's
// activation. Both the serial transport and audio device are in memory.
datapump::matrix::UtcTime scheduled_so50_pcm(const datapump::matrix::Profile& profile,
                                           const datapump::Crypto& key,std::uint16_t word) {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    using satellite::fixture::FakeRadio;
    const auto modes=satellite::catalog();
    const auto found=std::ranges::find(modes,27607,&satellite::Mode::norad);
    const auto index=std::size_t(found-modes.begin());
    auto radio=std::make_shared<FakeRadio>();
    satellite::Monitor monitor([radio]{return std::make_unique<satellite::fixture::LocalRadio>(radio);});
    monitor.tune(index,{436795000,145850000,false,false,50.,satellite::RigProfile::matrix_fm_data,670,true},
                 0,true,0,"fake-local");
    if(!monitor.begin_transmit(index,50.))throw std::runtime_error("SO-50 fake split preflight failed");
    const auto now=time_point_cast<nanoseconds>(system_clock::now());
    const bool sparse=profile.mfsk_sparse_utc;
    const auto grid=profile.utc_opening_period();
    const auto opening=sparse?utc_data_start_at_or_after(now-seconds(1),profile):now;
    if(sparse)std::this_thread::sleep_until(opening);
    const auto epoch=duration<double>(opening.time_since_epoch()).count();
    const auto before=playback_epochs.size();
    TransmitPower tx;
    tx.fm_audio=true;
    tx.so50_activation=true;
    const auto slack=duration_cast<nanoseconds>(duration<double>(satellite::so50_launch_slack_seconds));
    const auto end=opening+(sparse?slack+profile.utc_slot():seconds(31));
    tx.window=TransmitWindow{opening,end};
    const auto deadline=sparse?epoch+duration<double>(grid*(slack/grid)).count()-audio::minimum_lead_seconds()-.05:
                               epoch+24.;
    double keyed=0.;
    tx.ready=[&](std::stop_token stop) {
        if(sparse&&system_clock::now()-opening>seconds(3))
            throw std::runtime_error("SO-50 delayed wake setup until the next DATA opening");
        const bool ok=monitor.key_transmit(satellite::TransmitKeying::civ,stop,{},
            satellite::So50Activation{epoch,deadline,duration<double>(end.time_since_epoch()).count(),
                                      sparse?duration<double>(grid).count():0.});
        keyed=duration<double>(system_clock::now().time_since_epoch()).count();
        return ok;
    };
    unsigned blocks=0;
    tx.heartbeat=[&] {
        if(sparse&&!blocks) {
            // Emulate the raw provider's blocking UTC handoff. No heartbeat
            // renews the three-second watchdog between DATA key and PCM.
            if(playback_epochs.size()!=before+1||playback_epochs.back()-keyed>2.9||
               scheduled_data_time(profile)!=opening+grid)return false;
            std::this_thread::sleep_until(opening+grid);
        }
        if(!monitor.transmit_heartbeat())return false;
        std::lock_guard lock(radio->mutex);
        ++blocks;
        return radio->keyed&&radio->tones[1].encode&&
            radio->tones[1].frequencies[0]==FakeRadio::Bytes{0,6,0x70};
    };
    tx.finish=[&]{monitor.transmitting(false);};
    transmit(profile,key,0,std::span(&word,1),"fixture",fm::playback_amplitude,{},{},{},{},1.,0,{},{},tx);
    monitor.stop();
    const auto keys=std::ranges::count(radio->commands,FakeRadio::Bytes{0x1c,0,1});
    if(keys!=2||radio->keyed||!blocks||playback_epochs.size()!=before+1||
       playback_epochs.back()<epoch+2.||transmitted.back().size()!=profile.audio_samples(profile.max_word_samples()))
        throw std::runtime_error("SO-50 activation, DATA key or scheduled playback length incorrect");
    return scheduled_data_time(profile);
}

void require_so50_sparse_activation() {
    using namespace datapump;
    using namespace datapump::gui::matrix_ui;
    const auto modes=satellite::catalog();
    const auto mode=std::ranges::find(modes,27607,&satellite::Mode::norad);
    if(mode==modes.end())throw std::runtime_error("Missing SO-50 activation target");
    SatelliteSettings settings;
    settings.fill_pass=true;
    const auto bank=pass_receive_plans(*mode,mode->uplink_hz,settings);
    const auto previous=std::exchange(playback_schedule_lead,0.);
    for(double seconds:{12.288,24.576,147.456}) {
        const auto plan=std::ranges::find_if(bank,[&](const auto& link) {
            return link.profile.mfsk_sparse_utc&&link.word_seconds==seconds;
        });
        if(plan==bank.end())throw std::runtime_error("Missing SO-50 activation calendar");
        const auto& p=plan->profile;
        const auto key=Crypto::temporary();
        const auto opening=scheduled_so50_pcm(p,key,1004);
        // Check the complete waveform delivered to the device against
        // the same exciter that drives the blind IF replay. In particular
        // DATA must be addressed to the opening after activation.
        const matrix::AudioWaveform reference(p,expected_utc_schedule(p,key,opening,0),1004);
        matrix::detail::FmExciter exciter;
        std::array<float,4096> expected;
        const auto actual=std::span(transmitted.back());
        for(std::size_t i=0;i<actual.size();i+=expected.size()) {
            auto block=std::span(expected).first(std::min(expected.size(),actual.size()-i));
            if(exciter.render(reference,block,i,matrix::fm::playback_amplitude)!=block.size()||
               !std::equal(block.begin(),block.end(),actual.begin()+i,
                           [](float a,float b){return std::abs(a-b)<1.e-6f;}))
                throw std::runtime_error("SO-50 DATA did not match the post-activation UTC waveform");
        }
        transmitted.pop_back();
        playback_epochs.pop_back();
    }
    playback_schedule_lead=previous;
}

void require_so50_wideif_reacquisition(const datapump::satellite::Mode& mode,bool scheduled=false) {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    const auto plan=gui::matrix_ui::matrix_if_plan(mode,0,0,false);

    // A public SO-50 compact FM-D profile and dated UTC words. Place the
    // emitted USB sideband at its physical RF residual, then let the real
    // 48 kHz WideIF controller acquire it from the plan's dial placement.
    const Profile profile{.copies=5,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_31,
                          .audio_carrier_hz=fm::audio_center_hz,.satellite_channel=SatelliteChannel::scheduled(mode.norad),
                          .coded_mfsk=true,.mfsk_looks=1,.fm_compact=true,.mfsk_blind_limit=5};
    const auto key=Crypto::amateur();
    constexpr std::array<std::uint16_t,2> words{0x12d,0x2a5};
    const auto first=scheduled?scheduled_so50_pcm(profile,key,words.front()):
        utc_data_start_at_or_after(UtcTime{seconds{1'800'000'000}},profile);
    auto search=satellite_if_search();
    search.spread_bins=19; // 15.625 Hz bins on the public 5.12 s calendar.
    const auto second=utc_data_start_at_or_after(first+(1+search.quiet_slots)*profile.utc_slot(),profile);
    const std::array starts{first,second};
    const auto word_samples=profile.audio_samples(profile.max_word_samples());
    const auto carrier=mode.downlink_hz;
    const auto dial=plan.tune(carrier+fm::sideband_center_hz,{},{},{});
    const double dial_delta=dial.radio_hz-carrier;
    const double rx_offset=dial.model_hz-dial.radio_hz;
    constexpr double tau=2*std::numbers::pi;
    constexpr std::array<double,2> residuals{-3250.,5000.};

    capture_segments.clear();
    capture_segments.push_back({0,first-milliseconds(250)});
    const auto frames_to=[&](UtcTime when) {
        return static_cast<std::size_t>(std::llround(duration<double>(when-(first-milliseconds(250))).count()*rate));
    };
    const auto tail=profile.receive_tail_slots(1,search.quiet_slots)*profile.block_samples();
    captured.assign(frames_to(second)+word_samples+profile.audio_samples(tail)+rate/4,0.f);
    for(std::size_t episode=0;episode<words.size();++episode) {
        const auto begin=frames_to(starts[episode]);
        const double base=12000.+residuals[episode]-dial_delta;
        if(scheduled&&!episode) {
            // Only the PCM that reached the playback device may enter
            // this relay. Mix its sampled SSB projection to real IF.
            matrix::detail::FmRepeater relay(FmRelay{.uplink_cn0_db_hz=68.,.uplink_error_hz=100.},profile,27607);
            for(std::size_t i=0;i<word_samples;++i) {
                relay.push(transmitted.back()[i]);
                const auto phase=tau*(base+fm::sideband_center_hz)*i/rate;
                captured[begin+i]=.2f*std::real(relay.sample()*std::polar(1.f,float(std::remainder(phase,tau))));
            }
            transmitted.pop_back();
            continue;
        }
        auto schedule=expected_utc_schedule(profile,key,starts[episode],0);
        const auto data=modulate_audio(profile,schedule,words[episode],.18f);
        for(auto& tone:schedule.tones)tone.phase_quarters=(tone.phase_quarters+1)%4;
        const auto quadrature=modulate_audio(profile,schedule,words[episode],.18f);
        if(data.size()!=word_samples||quadrature.size()!=word_samples||begin+word_samples>captured.size())
            throw std::runtime_error("SO-50 compact FM-D episode exceeded its dated capture");
        const double occupied=base+fm::translation_hz;
        for(std::size_t i=0;i<word_samples;++i) {
            const double t=double(begin+i)/rate;
            const double phase=tau*occupied*t;
            const double carrier_phase=tau*base*t;
            // Model the wanted upper sideband and a residual FM carrier.
            captured[begin+i]+=data[i]*std::cos(phase)+quadrature[i]*std::sin(phase);
            captured[begin+i]+=.045f*std::cos(carrier_phase);
        }
    }

    std::vector<std::uint16_t> decoded;
    std::vector<std::uint64_t> ordinals;
    unsigned completed=0,quiet=0;
    audio::ReceiveTuning tuning=[&](double utc) {
        return audio::TuningSegment{rx_offset,0,utc+.1,1,0,true,plan.band};
    };
    fixture_iq_rate=0;
    capture_passband=22000;
    listen(profile,key,search,"satellite-if-fixture",[&](SessionUpdate update) {
        processed_iq_samples.store(update.processing.received);
        if(update.processing.input_gaps)throw std::runtime_error("Gap in continuous SO-50 IF capture");
        for(const auto& receipt:update.receipts) {
            if(receipt.decision==Decision::data&&receipt.payload) {
                decoded.push_back(*receipt.payload);
                ordinals.push_back(receipt.ordinal);
            }
            if(receipt.decision==Decision::quiet)++quiet;
            if(receipt.decision==Decision::complete) {
                if(quiet+1!=search.quiet_slots||decoded.size()!=completed+1)
                    throw std::runtime_error("SO-50 IF closed without the required quiet slots");
                ++completed;
                quiet=0;
            }
        }
    },{},{},{},{},false,tuning,audio::ChannelMode::left_mono);
    const auto first_ordinal=utc_transmit_word_address(profile,first,0);
    const auto second_ordinal=utc_transmit_word_address(profile,second,0);
    if(decoded!=std::vector(words.begin(),words.end())||ordinals!=std::vector{first_ordinal,second_ordinal}||completed!=2)
        throw std::runtime_error("SO-50 WideIF reacquisition failed, decoded "+std::to_string(decoded.size())+
                                 " completed "+std::to_string(completed));
    capture_segments.clear();
    captured.clear();
    capture_passband=4000;
    fixture_iq_rate=sample_rate;
}

// Optional full-duration sensitivity check. The 12 kHz real IF observes
// only the relay's USB projection. All calendars receive the same noisy
// stream and the nominal orbit, without a hint about the DATA offset.
void require_so50_sparse_if(double word_seconds,double residual,double cn0,
                            bool one_second_fade=false,bool signal_present=true) {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace datapump::gui::matrix_ui;
    using namespace std::chrono;
    const auto modes=satellite::catalog();
    const auto mode=std::ranges::find(modes,27607,&satellite::Mode::norad);
    if(mode==modes.end())throw std::runtime_error("Missing SO-50");
    SatelliteSettings settings;
    settings.fill_pass=true;
    settings.watts=0.;
    settings.automatic_power=true;
    auto bank=pass_receive_plans(*mode,mode->uplink_hz,settings);
    auto target=std::ranges::find_if(bank,[&](const auto& link) {
        const auto& p=link.profile;
        return p.mfsk_sparse_utc&&std::abs(link.word_seconds-word_seconds)<.001;
    });
    if(target==bank.end()||bank.size()!=4||target->profile.mfsk_interleave_depth()!=1)
        throw std::runtime_error("Missing automatic SO-50 sparse calendar");
    for(auto& link:bank) {
        link.search.workers=2;
        link.search.compute=Compute::cpu;
        link.search.keep_detector=false;
        link.profile.fec_channel=FecChannel::parse("0");
    }
    std::vector<ReceiveAlternative> alternatives;
    for(std::size_t i=1;i<bank.size();++i)
        alternatives.push_back({bank[i].profile,bank[i].search});
    const auto& p=target->profile;
    const auto calendar=std::size_t(target-bank.begin());
    const auto key=Crypto::amateur();
    constexpr std::uint16_t word=1004; // ab3pi
    const auto start=utc_data_start_at_or_after(UtcTime{seconds{1'798'568'050}},p);
    constexpr auto lead=rate/4;
    const auto origin=start-milliseconds(250);
    const auto epoch=duration<double>(origin.time_since_epoch()).count();
    const AudioWaveform tx(p,expected_utc_schedule(p,key,start,0),word);
    const auto frames=tx.size_samples();
    const auto expected_frames=std::size_t(std::llround(word_seconds*rate));
    if(frames!=expected_frames)throw std::runtime_error("SO-50 sparse word duration changed");
    const auto count=lead+(1+satellite_quiet_slots)*frames+4*rate;
    const auto plan=matrix_if_plan(*mode,0,0,false);
    const double center=mode->downlink_hz+fm::sideband_center_hz;
    constexpr double slope=-23.5, tau=2*std::numbers::pi;
    constexpr std::size_t hold=rate/5;
    const auto dial=[&](std::size_t frame) {
        const auto held=frame/hold*hold;
        return plan.tune(center+slope*held/rate,{},{},{}).radio_hz;
    };
    audio::ReceiveTuning tuning=[&](double utc) {
        const auto frame=std::size_t(std::max(0LL,std::llround((utc-epoch)*rate)));
        const auto until=(frame/hold+1)*hold;
        const auto model=plan.tune(center+slope*frame/rate,{},{},{}).model_hz;
        // ceil() in the converter assigns the first sample at the
        // acknowledged radio step to the new segment.
        return audio::TuningSegment{model-dial(frame),slope,epoch+(until-.25)/rate,1,0,true,plan.band};
    };
    // Total RF level before the sampled repeater's sideband loss. A
    // real tone has power A²/2 and a white floor of 2 sigma²/Fs.
    constexpr double peak=.012;
    std::mt19937 rng(27607);
    std::normal_distribution<float> noise(0,peak*std::sqrt(rate/(4*std::pow(10.,cn0/10))));
    matrix::detail::FmRepeater relay(FmRelay{.uplink_cn0_db_hz=68.,.uplink_error_hz=100.},p,27607);
    matrix::detail::FmExciter exciter;
    const auto saved_rate=std::exchange(fixture_iq_rate,0u);
    const auto saved_passband=std::exchange(capture_passband,22000.);
    capture_segments={{0,origin}};
    double phase=0;
    streaming_capture=StreamingCaptureFixture{count,[&](std::span<float> out,std::size_t first) {
        std::fill(out.begin(),out.end(),0.f);
        const auto begin=std::max(first,std::size_t(lead)),end=std::min(first+out.size(),lead+frames);
        if(end>begin) {
            auto block=out.subspan(begin-first,end-begin);
            if(exciter.render(tx,block,begin-lead,fm::playback_amplitude)!=block.size())
                throw std::runtime_error("Truncated SO-50 DATA");
            for(std::size_t j=0;j<block.size();++j) {
                const auto frame=begin+j;
                relay.push(block[j]);
                const auto data_frame=frame-lead;
                const bool faded=one_second_fade&&data_frame>=frames/2&&data_frame<frames/2+rate;
                block[j]=signal_present&&!faded?
                    float(peak)*std::real(relay.sample()*std::polar(1.f,float(phase))):0.f;
                const double hz=12000.+center+residual+slope*(frame+.5)/rate-dial(frame);
                phase=std::remainder(phase+tau*hz/rate,tau);
            }
        }
        for(auto& sample:out)sample+=noise(rng);
    }};
    const auto wall=steady_clock::now();
    unsigned decoded=0,quiet=0,complete=0;
    listen(bank.front().profile,key,bank.front().search,"satellite-if-fixture",[&](SessionUpdate update) {
        if(update.processing.input_gaps)throw std::runtime_error("SO-50 sparse IF lost continuous capture");
        for(const auto& r:update.receipts) {
            if(r.decision==Decision::data) {
                if(decoded++||r.payload!=word||r.ordinal!=utc_transmit_word_address(p,start,0)||
                   update.receive_calendar!=calendar)
                    throw std::runtime_error("SO-50 sparse IF wrong payload, UTC address or calendar");
                std::cout<<"SO-50 IF calendar "<<calendar+1<<"/"<<bank.size()
                         <<" DATA score "<<r.score<<" cutoff "<<r.cutoff<<std::endl;
            } else if(r.decision==Decision::quiet||r.decision==Decision::complete) {
                ++quiet;
                if((signal_present&&!decoded)||complete||update.receive_calendar!=calendar||r.scored_through>count/6||
                   r.ordinal!=utc_transmit_word_address(p,start,quiet)||
                   (r.decision==Decision::complete)!=(quiet==satellite_quiet_slots))
                    throw std::runtime_error("SO-50 sparse IF quiet or closure error");
                complete+=r.decision==Decision::complete;
            }
        }
    },{},{},{},{},true,tuning,audio::ChannelMode::left_mono,{},alternatives);
    streaming_capture.reset();
    capture_segments.clear();
    capture_passband=saved_passband;
    fixture_iq_rate=saved_rate;
    std::cout<<"SO-50 IF "<<residual<<" Hz, "<<cn0<<" dB-Hz, "<<count/double(rate)<<" s input, "
             <<duration<double>(steady_clock::now()-wall).count()<<" s elapsed, DATA "<<decoded
             <<", quiet "<<quiet<<", complete "<<complete<<std::endl;
    if(signal_present) {
        if(decoded!=1||complete!=1||quiet!=satellite_quiet_slots)
            throw std::runtime_error("Incomplete SO-50 sparse IF reception");
    } else if(decoded||complete||quiet) {
        throw std::runtime_error("SO-50 silent control emitted DATA or opened a receive episode");
    }
}

// A synthetic compact train, with a weak mirror, a sweeping stronger
// carrier and a dropout. The carrier can outlast the buffered signal.
void require_short_fm_tracking() {
    using namespace datapump;
    using Tracker=matrix::detail::SatelliteIf;
    constexpr double tau=2*std::numbers::pi;
    const audio::IfBand band{-6500,6500,1000,500};
    // At 23 dB-Hz in the first sideband the ordinary peak tracker
    // can see only the stronger stationary line. The 64 ms grid must
    // move between both band edges without moving on the line alone.
    {
        auto scout=std::make_unique<Tracker>(1.,Tracker::Tracking::so50_64ms);
        scout->process({},{},band);
        std::array<float,1024> re{},im{};
        std::mt19937 rng(276072);
        std::normal_distribution<float> gaussian(0,std::sqrt(48000./(2*std::pow(10.,2.3))));
        for(double target:{0.,-6500.,6500.,-2187.5,0.}) {
            const auto prior=scout->offset_hz();
            for(unsigned block=0;block<576;++block) {
                const double tone=target-500.+62.5*(block/3*7%16);
                for(unsigned i=0;i<1024;++i) {
                    const double t=(block*1024.+i)/48000.;
                    std::complex<double> x{gaussian(rng),gaussian(rng)};
                    x+=std::polar(2.,tau*3547.*t);
                    if(target)x+=std::polar(1.,tau*tone*t);
                    re[i]=x.real(); im[i]=x.imag();
                }
                scout->process(re,im,band);
                if(!target&&scout->offset_hz()!=prior)
                    throw std::runtime_error("SO-50 weak scout moved on an isolated carrier");
            }
            if(target&&std::abs(scout->offset_hz()-target)>290)
                throw std::runtime_error("SO-50 weak long grid missed the fine aperture");
        }
    }
    for(auto tracking:{Tracker::Tracking::so50,Tracker::Tracking::so50_64ms})
    for(const auto spacing:{31.25,62.5}) {
        const double target=spacing==31.25?3980.:-5110.;
        for(const auto start:{0u,557u}) {
            auto scout=std::make_unique<Tracker>(1.,tracking);
            std::array<float,1024> re{},im{};
            std::mt19937 rng(91823);
            double phase=0;
            for(unsigned block=0;block<576;++block) {
                for(unsigned i=0;i<1024;++i) {
                    const auto sample=block*1024+i+start;
                    const double t=sample/48000.;
                    const auto hz=400.+spacing*((sample/1536*7)%16);
                    phase=std::remainder(phase+tau*hz/48000.,tau);
                    auto x=std::polar(.002,tau*rng()/rng.max())+
                           std::polar(.14,tau*t*(target-900.+18.*(t-8.)));
                    if(t<5.||t>=8.) {
                        const auto carrier=std::polar(1.,tau*t*(target-900.));
                        x+=carrier*(.035+std::polar(.08,phase)+std::polar(.035,-phase));
                    }
                    re[i]=x.real();im[i]=x.imag();
                }
                scout->process(re,im,band);
                // Allow the initial 2.048 s of input plus four updates.
                if(block>=112&&std::abs(scout->offset_hz()-target)>290)
                    throw std::runtime_error("SO-50 WideIF lost compact grid during crossing or fade at "+
                                             std::to_string(block)+" for "+std::to_string(spacing)+" Hz");
            }
        }
    }

    // No quiet between trains. All positions of the second, narrower
    // grid fit in the first grid, even with the 400 Hz step. Its mirror
    // can be outside the capture, so persistent one-sided evidence must
    // eventually move the LO.
    for(auto tracking:{Tracker::Tracking::so50,Tracker::Tracking::so50_64ms})
    for(const auto target:{-6290.,2120.}) {
        auto scout=std::make_unique<Tracker>(1.,tracking);
        std::array<float,1024> re{},im{};
        std::mt19937 rng(71823);
        double phase=0;
        for(unsigned block=0;block<512;++block) {
            for(unsigned i=0;i<1024;++i) {
                const auto sample=block*1024+i;
                const double t=sample/48000.;
                const auto hz=400.+(block<288?62.5:31.25)*((sample/1536*7)%16);
                phase=std::remainder(phase+tau*hz/48000.,tau);
                auto x=std::polar(.002,tau*rng()/rng.max());
                const auto carrier=std::polar(1.,tau*t*(target-900.+(block<288?0.:400.)));
                x+=carrier*(.055+std::polar(.08,phase));
                re[i]=x.real();im[i]=x.imag();
            }
            scout->process(re,im,band);
            if((block==287||block==511)&&std::abs(scout->offset_hz()-target-(block<288?0.:400.))>190)
                throw std::runtime_error("SO-50 missed an overlapping one-sided grid");
        }
    }
}

// Exercise the actual 48 kHz PCM converter and its SO-131 profile selection.
// A displacement larger than the old 1,925 Hz converter corner makes a
// tracker-only unit test insufficient to establish that the tones reach RX.
void require_so131_wideif() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    const auto saved_rate=std::exchange(fixture_iq_rate,0u);
    const auto saved_passband=std::exchange(capture_passband,22000.);
    for(const auto waveform:{Waveform::mid_15_62,Waveform::mid_15_31}) {
        Profile p{.copies=2,.address_mode=AddressMode::utc,.waveform=waveform,
                  .audio_carrier_hz=1650.,.satellite_channel=SatelliteChannel::scheduled(101101),
                  .coded_mfsk=true,.mfsk_looks=4,.so131_narrow=true,.mfsk_blind_limit=5};
        p.validate();
        const auto key=Crypto::amateur();
        const auto start=utc_data_start_at_or_after(UtcTime{seconds{1'800'000'000}},p);
        constexpr std::uint16_t word=0x16b;
        auto schedule=expected_utc_schedule(p,key,start,0);
        const auto data=modulate_audio(p,schedule,word,.12f);
        for(auto& tone:schedule.tones)tone.phase_quarters=(tone.phase_quarters+1)%4;
        const auto quadrature=modulate_audio(p,schedule,word,.12f);
        auto search=satellite_if_search();
        const double bin=p.mfsk_frequency_bin_hz();
        search.spread_bins=std::clamp(unsigned(std::ceil((search.carrier_radius_hz+satellite::so131_max_bias_hz)/bin)),
            Search::mfsk_local_bins(p),Profile::mfsk_max_side_bins);
        search.wide_offset_guard_hz=std::max<double>(search.wide_offset_guard_hz,
            search.mfsk_edge_bins(p)*bin+50.-search.carrier_radius_hz);
        search.so131_jump_recovery=true;
        constexpr unsigned lead=rate/4;
        capture_segments={{0,start-milliseconds(250)}};
        captured.assign(lead+data.size()+p.audio_samples((p.receive_tail_slots(1,search.quiet_slots)+1)*
                                                        p.max_word_samples()),0.f);
        std::mt19937 rng(20311);
        for(auto& x:captured)x=float((double(rng())/rng.max()-.5)*.0001);
        const double residual=waveform==Waveform::mid_15_62?-2610.:2440.;
        for(std::size_t i=0;i<data.size();++i) {
            const double phase=2*std::numbers::pi*(12000+residual-p.receive_audio_center_hz())*(lead+i)/rate;
            captured[lead+i]+=float(data[i]*std::cos(phase)+quadrature[i]*std::sin(phase));
        }
        unsigned decoded=0,quiet=0,complete=0;
        const audio::ReceiveTuning tuning=[](double utc) {
            return audio::TuningSegment{0,0,utc+.1,1,0,true,{-3000,3000,-500,1000}};
        };
        listen(p,key,search,"satellite-if-fixture",[&](SessionUpdate update) {
            processed_iq_samples.store(update.processing.received);
            if(update.processing.input_gaps)throw std::runtime_error("SO-131 IF dropped capture samples");
            for(const auto& r:update.receipts) {
                if(r.decision==Decision::data) {
                    if(decoded++||r.payload!=word||r.ordinal!=utc_transmit_word_address(p,start,0))
                        throw std::runtime_error("SO-131 IF delivered an incorrect word or UTC address");
                } else if(r.decision==Decision::quiet||r.decision==Decision::complete) {
                    if(!decoded||complete||r.scored_through>captured.size()/6)
                        throw std::runtime_error("SO-131 IF scored unobserved quiet");
                    ++quiet;
                    complete+=r.decision==Decision::complete;
                }
            }
        },{},{},{},{},false,tuning,audio::ChannelMode::left_mono);
        if(decoded!=1||complete!=1||quiet!=satellite_quiet_slots)
            throw std::runtime_error("SO-131 narrow IF did not complete its short transmission");
        std::cout<<"SO-131 IF "<<p.tone_spacing_hz()<<" Hz spacing, "<<residual
                 <<" Hz residual: one word and five quiet observations"<<std::endl;
    }
    captured.clear();capture_segments.clear();
    capture_passband=saved_passband;
    fixture_iq_rate=saved_rate;
}

void require_satellite_if() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    using gui::matrix_ui::matrix_if_plan;
    using satellite::if_acquisition;
    require_so131_if();
    require_so131_wideif();
    require_if_continuous_shift();
    require_satellite_if_held(1,{0,0});
    require_satellite_if_held(2,{-2120,-1604});
    for(const auto& m:satellite::catalog()) {
        if(m.matrix_receive_only())continue;
        for(const bool centered:{false,true})for(double uncertainty:{0.,65.,5300.,6000.}) {
            const auto plan=matrix_if_plan(m,1000,uncertainty,centered);
            const auto common=if_acquisition(m,1000,uncertainty,centered);
            const auto& [shift,band]=plan;
            if(shift!=common.shift_hz||band.low!=common.band.low||band.high!=common.band.high||
               band.prior!=common.band.prior||band.half_span!=common.band.half_span||
               band.intermittent!=common.band.intermittent)
                throw std::runtime_error("Matrix IF diverged from the common satellite lookup");
            const double bias=plan.dial_bias_hz();
            const double center=m.downlink_hz+shift+.375;
            double sampled=0;
            const auto tuned=plan.tune(m.downlink_hz+.375,{},[&](std::string_view,double hz) {
                sampled=hz;return 54.25;
            },{});
            // On a shoulder, rounding to the nearest Hz can place the
            // top of the 500 Hz guard just outside the usable IF.
            const double ideal=center+bias-54.25;
            const double nearest=std::round(ideal);
            const double upper=center-54.25+band.high+band.half_span+500.;
            const double expected=upper-nearest>6800.?nearest+1.:nearest;
            if(sampled!=center+bias||tuned.radio_hz!=expected||
               tuned.model_hz!=center-54.25||
               !satellite::IfAcquisition::covers(band,tuned.model_hz-tuned.radio_hz))
                throw std::runtime_error("IF dial bias leaked into the tracked RF center");
            const bool so50=m.norad==27607;
            if(bias<0||band.high+band.half_span+500-bias>6800||
               band.low-band.half_span-500-bias< -8500||
               (uncertainty==6000&&bias!=(m.matrix_fm_audio()&&!so50?200.:700.))||
               (band.high+band.half_span<=6300&&bias!=0))
                throw std::runtime_error("Matrix DATA outside the guarded IC-7100 IF response");
            if(!(band.low<=band.prior&&band.prior<=band.high&&
                 band.low+shift<=0&&band.high+shift>=0&&
                 band.high+band.half_span<=7500&&band.low-band.half_span>=-7500&&
                 band.intermittent==(m.norad==44881)&&(!centered||(!shift&&!band.prior))))
                throw std::runtime_error("IF acquisition omitted nominal or exceeded the passband");
            if(!centered&&m.norad==39444&&
               (shift+band.prior!=1000||shift+band.high<10900))
                throw std::runtime_error("Missing AO-73 warm or cooling search");
            if(so50) {
                // The predicted FM carrier already includes any explicit RX trim.
                const double carrier=m.downlink_hz+(centered?-3200.:0.);
                const auto placement=plan.tune(carrier+fm::sideband_center_hz,{},{},{});
                if(shift!=(centered?0.:-1000.)||shift+band.prior!=0||
                   band.low!=-6500||band.high!=6500||band.half_span!=500||bias!=700||
                   placement.radio_hz!=carrier+(centered?1600.:600.)||
                   placement.model_hz!=carrier+fm::sideband_center_hz+shift)
                    throw std::runtime_error("SO-50 WideIF lost the simultaneous downlink window");
            }
        }
        for(double uncertainty:{0.,65.,6000.}) {
            const auto beacon=if_acquisition(m,1000,uncertainty,false,true);
            const auto standard=if_acquisition(m,1000,uncertainty,false,false);
            if(beacon.shift_hz!=0||beacon.band.prior!=0||beacon.band.half_span!=1000||
               beacon.band.intermittent||beacon.band.low!=std::max(-6000.,standard.band.low)||
               beacon.band.high!=std::min(6000.,standard.band.high)||beacon.dial_bias_hz()<
                   std::max(0.,beacon.band.high+beacon.band.half_span-6300.))
                throw std::runtime_error("Independent beacon did not retain a shared centered acquisition range");
        }
    }
    const auto so50=std::ranges::find(satellite::catalog(),27607,&satellite::Mode::norad);
    if(so50==satellite::catalog().end())throw std::runtime_error("Missing SO-50 catalog entry");
    require_short_fm_tracking();
    require_so50_wideif_reacquisition(*so50);
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    require_so50_wideif_reacquisition(*so50,true);
#endif
    const auto plan=matrix_if_plan(*so50,0,0,false);
    for(const auto bad:{audio::IfBand{-6501,6500,0,500},audio::IfBand{-6500,6501,0,500},
                        audio::IfBand{-6500,6500,0,1000}}) {
        auto scout=std::make_unique<matrix::detail::SatelliteIf>();
        try {scout->process({},{},bad);}
        catch(const std::invalid_argument&) {continue;}
        throw std::runtime_error("Matrix IF accepted a search beyond the guarded spectrum");
    }
    // Crossing a quiet interval must allow a new offset even inside
    // the previous grid. Include the residual FM carrier and a weaker
    // reflected sideband. A single stationary line alone cannot steer.
    using Tracking=matrix::detail::SatelliteIf::Tracking;
    for(const auto width:{0,16,32})for(auto tracking:{Tracking::general,Tracking::so50,Tracking::so50_64ms}) {
        if(!width&&tracking!=Tracking::general)continue;
        auto scout=std::make_unique<matrix::detail::SatelliteIf>(1.,tracking);
        const auto band=width?plan.band:audio::IfBand{-6000,6000,0,1000};
        std::array<float,1024> real,imag;
        std::mt19937 rng(1701);
        auto run=[&](double target,bool present) {
            for(int frame=0;frame<192;++frame) {
                const double hz=width?-500+(frame/2*7%16)*(width==16?31.25:62.5):
                    -1000+(frame/2*7%32)*62.5;
                for(int i=0;i<1024;++i) {
                    const auto phase=2*std::numbers::pi*(frame*1024+i)/48000;
                    auto z=std::polar(.02,phase*4217)+std::polar(.0005,2*std::numbers::pi*rng()/rng.max());
                    if(present) {
                        z+=std::polar(.08,phase*(target+hz));
                        if(width)z+=std::polar(.10,phase*(target-900))+
                                    std::polar(.05,phase*(target-1800-hz));
                    }
                    real[i]=z.real();imag[i]=z.imag();
                }
                scout->process(real,imag,band);
            }
            if(std::abs(scout->offset_hz()-target)>190)
                throw std::runtime_error("Wrong IF centre for grid "+std::to_string(width)+" at "+
                    std::to_string(target)+" Hz, got "+std::to_string(scout->offset_hz()));
        };
        run(band.prior,false);
        run(-2120,true);
        const auto held=scout->offset_hz();
        run(held,false);
        run(-1604,true);
        if(width)for(double offset:{-7500.,5000.,-7000.,5500.,-3265.625,0.}) {
            run(scout->offset_hz(),false);
            run(offset-plan.shift_hz,true);
        }
    }
    // A dated, real USB IF stream, including the image at negative RF.
    // The IF controller gets neither the incoming offset nor the page.
    const Profile p{.copies=1,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_62,
                    .audio_carrier_hz=1650.,.coded_mfsk=true,.mfsk_looks=4};
    const auto key=Crypto::amateur();
    const auto start=utc_data_start_at_or_after(UtcTime{seconds{1'800'000'000}},p);
    constexpr std::uint16_t word=0x2a5;
    auto schedule=expected_utc_schedule(p,key,start,0);
    const auto data=modulate_audio(p,schedule,word,.02f);
    for(auto& t:schedule.tones)t.phase_quarters=(t.phase_quarters+1)%4;
    const auto quad=modulate_audio(p,schedule,word,.02f);
    constexpr unsigned lead=rate/4;
    const auto search=satellite_if_search();
    capture_segments={{0,start-milliseconds(250)}};
    captured.resize(lead+data.size()+p.audio_samples((p.receive_tail_slots(1,search.quiet_slots)+1)*p.block_samples()));
    enum class Input { satellite,console_usb,console_lsb };
    const auto test=[&](double residual,bool with_data,double dial_bias=0,double loss_db=0,
                        Input input=Input::satellite) {
        const bool console=input!=Input::satellite,lsb=input==Input::console_lsb;
        std::mt19937 rng(482);
        const double gain=std::pow(10.,-loss_db/20.);
        std::normal_distribution<float> noise(0,.02f*std::sqrt(rate/(4*std::pow(10.,3.5))));
        for(std::size_t i=0;i<captured.size();++i) {
            const double t=double(i)/rate;
            // CW 20 dB above DATA, in the IF but outside the selected grid.
            captured[i]=noise(rng)+float(.2*std::cos(2*std::numbers::pi*13233*t));
            if(!with_data||i<lead||i>=lead+data.size())continue;
            const double translation=console?(lsb?900.:-2800.):-dial_bias-p.receive_audio_center_hz()+81-2*t;
            const double phase=2*std::numbers::pi*(12000+residual+translation)*t;
            captured[i]+=float(gain*(data[i-lead]*std::cos(phase)+(lsb?-1:1)*quad[i-lead]*std::sin(phase)));
        }
        const auto epoch=duration<double>(capture_segments[0].utc->time_since_epoch()).count();
        std::vector<std::uint16_t> decoded;
        unsigned complete=0;
        std::size_t audio_samples=0;
        bool stopped=false,invalid_audio=false;
        audio::ReceiveTuning tuning=[&](double utc) {
            return audio::TuningSegment{81-dial_bias-4*(utc-epoch),-4,utc+.1,1,0,true,{-6000,6000,0}};
        };
        if(console)tuning=console_dial(p,lsb);
        auto rx=search;
        rx.satellite_carrier_tracking=!console;
        listen(p,key,rx,"satellite-if-fixture",[&](SessionUpdate update) {
            processed_iq_samples.store(update.processing.received);
            for(const auto& r:update.receipts) {
                if(r.decision==Decision::data&&r.payload)decoded.push_back(*r.payload);
                if(r.decision==Decision::complete)++complete;
            }
        },{},{},{},{},false,tuning,audio::ChannelMode::left_mono,{},{},[&](std::span<const float> pcm,unsigned hz) {
            if(!hz)stopped=true;
            if(!pcm.empty()&&(hz!=8000||stopped))invalid_audio=true;
            audio_samples+=pcm.size();
        });
        if(invalid_audio||!stopped||audio_samples!=captured.size()/6)
            throw std::runtime_error("Legacy observer exposed raw IF or missed the assigned audio");
        if(with_data ? decoded!=std::vector<std::uint16_t>{word}||complete!=1 : !decoded.empty()||complete)
            throw std::runtime_error("Matrix IF acquisition or physical quiet failed at "+std::to_string(residual));
    };
    // Allow real look-ahead, keeping the native queue bounded.
    fixture_iq_rate=0;
    capture_passband=22000;
    test(4800,true);
    test(-5160,true);
    // Both limits of the full search after raising the physical dial.
    // Stress every DATA tone with 3 dB loss, leaving CW and noise intact.
    test(-6000,true,700,3);
    test(6000,true,700,3);
    test(0,false);
    // Same waveform, receiver search radius and 20 dB birdie. The Console
    // has no knowledge of the displacement or even its sign.
    test(4800,true,0,0,Input::console_usb);
    test(-4400,true,0,0,Input::console_lsb);
    test(0,false,0,0,Input::console_lsb);
    capture_passband=4000;
    bool rejected=false;
    try {test(0,true);}catch(const datapump::Error& error) {
        rejected=std::string_view(error.what()).find("19.5 kHz")!=std::string_view::npos;
    }
    if(!rejected)throw std::runtime_error("Matrix IF accepted an AF-only capture format");
    capture_passband=22000;
    require_console_if_calibration();
    capture_passband=4000;
    captured.clear();
    capture_segments.clear();
    fixture_iq_rate=sample_rate;
}

// A dated, real-audio DATA fixture. The physical radio retunes in steps.
// Between steps the remaining frequency follows a curved LEO trajectory.
// The 120 Hz persistent offset represents a calibrated transponder offset.
void require_satellite_pass_boundary() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    const Profile profile{.copies=1,.address_mode=AddressMode::utc,
        .satellite_channel=SatelliteChannel::scheduled(44909)};
    const auto key=Crypto::amateur();
    const auto opening=utc_data_start_at_or_after(UtcTime{seconds{1'800'000'000}},profile);
    const auto start=opening-milliseconds(250);
    const double epoch=duration<double>(start.time_since_epoch()).count();
    constexpr std::uint16_t word=0x2a5;
    auto pcm=modulate_audio(profile,expected_utc_schedule(profile,key,opening,0),word,.22f);
    constexpr std::size_t prefix=rate/4;
    captured.assign(prefix+pcm.size()+2*profile.audio_samples(profile.block_samples())+rate,0.f);
    std::copy(pcm.begin(),pcm.end(),captured.begin()+prefix);
    std::mt19937 random(53219);
    std::normal_distribution<float> noise(0.f,.001f);
    for(auto& sample:captured)sample+=noise(random);
    capture_segments={{0,start}};
    fixture_iq_rate=profile.iq_rate();
    Search search;
    search.compute=Compute::cpu;search.workers=2;search.carrier_radius_hz=0;
    search.quiet_slots=satellite_quiet_slots;search.spread=false;search.keep_detector=false;
    for(unsigned mode=0;mode<4;++mode) {
        const double boundary=mode==3 ? epoch+(prefix+pcm.size()*1.5)/rate :
                                        epoch+(captured.size()-rate/2.)/rate;
        unsigned words=0,physical=0,ended=0,no_room=0;
        const audio::ReceiveTuning tune=[&](double utc)->std::optional<audio::TuningSegment> {
            audio::TuningSegment segment{0.,0.,utc+.1,1};
            if(mode)segment.satellite_pass_end_utc=boundary;
            if(mode==2&&utc>epoch+double(prefix+pcm.size()/2)/rate)segment.generation=2;
            return segment;
        };
        listen(profile,key,search,"fixture",[&](SessionUpdate update) {
            processed_iq_samples.store(update.processing.received);
            for(const auto& receipt:update.receipts) {
                if(receipt.decision==Decision::data&&receipt.payload==word)++words;
                if(receipt.decision==Decision::complete)
                    receipt.satellite_pass_end?++ended:++physical;
                if(receipt.satellite_pass_no_room)++no_room;
            }
        },{},{},{},{},false,tune);
        if(mode==0&&(words!=1||physical||ended))
            throw std::runtime_error("Finite satellite audio synthesized pass or quiet completion");
        if((mode==1||mode==3)&&(words!=1||physical||ended!=1||no_room!=(mode==3)))
            throw std::runtime_error("Dated boundary lost the distinction between a short and a full quiet interval");
        if(mode==2&&(words||physical||ended))
            throw std::runtime_error("Satellite boundary combined a discontinuous DATA word");
    }
    capture_segments.clear();captured.clear();fixture_iq_rate=sample_rate;
}

void require_interrupted_satellite_data() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace datapump::gui::matrix_ui;
    using namespace std::chrono;
    const auto modes=satellite::catalog();
    const auto mode=std::ranges::find(modes,39444,&satellite::Mode::norad);
    if(mode==modes.end())throw std::runtime_error("Missing AO-73");
    SatelliteSettings settings;
    settings.fill_pass=true;
    auto plans=pass_receive_plans(*mode,435142000.,settings);
    std::ranges::sort(plans,{},&LinkPlan::word_seconds);
    if(plans.size()<2||!plans[0].profile.coded_mfsk||plans[0].profile.copies<2)
        throw std::runtime_error("Missing short repeated AO-73 calendars");
    for(auto& plan:plans) {
        plan.search.compute=Compute::cpu;
        plan.search.workers=2;
        plan.search.keep_detector=false;
    }
    const auto& p=plans[0].profile;
    const auto key=Crypto::amateur();
    constexpr std::uint16_t word=1004; // ab3pi
    const auto opening=utc_data_start_at_or_after(UtcTime{seconds{1'800'000'000}},p);
    const auto start=opening-milliseconds(250);
    const auto tx=modulate(p,expected_utc_schedule(p,key,opening,0),word,.2f);
    const auto lead=p.iq_rate()/4;
    const auto lost=tx.size()/25; // Cut through a tone. No samples follow the cut.
    std::mt19937 random(7344);
    std::normal_distribution<float> noise(0.f,.005f);
    std::vector<Sample> background(lead+tx.size()-lost);
    for(auto& z:background)z={noise(random),noise(random)};
    auto iq=background;
    for(std::size_t i=lead;i<iq.size();++i)iq[i]+=tx[i-lead];
    const auto check=[&](std::span<const Sample> samples,UtcTime time,bool recover) {
        Receiver rx(p,key,plans[0].search);
        rx.set_capture_utc(time,.0005);
        for(const auto& r:rx.push_stream(samples,true))
            if(r.decision!=Decision::uncertain)
                throw std::runtime_error("Ordinary drain decided an interrupted satellite word");
        std::stop_source cancelled;
        cancelled.request_stop();
        if(rx.interrupted_data(cancelled.get_token()))
            throw std::runtime_error("Cancelled terminal search published satellite DATA");
        const auto r=rx.interrupted_data();
        if(bool(r)!=recover)
            throw std::runtime_error(recover?"Lost recoverable AO-73 prefix":
                time!=start?"AO-73 accepted the wrong UTC source":
                samples.size()<iq.size()?"AO-73 accepted an insufficient prefix":"AO-73 accepted noise");
        if(r&&(r->decision!=Decision::data||r->payload!=word||r->satellite_pass_end||
               r->ordinal!=utc_transmit_word_address(p,opening,0)||!(r->score>=r->cutoff)||
               r->word_end_sample!=samples.size()||r->scored_through>samples.size()||
               !r->missing_suffix_samples||std::abs(double(r->missing_suffix_samples)-lost)>p.tone_samples()||
               std::abs(double(r->first_sample)-lead)>p.tone_samples()))
            throw std::runtime_error("Interrupted AO-73 DATA lost its address, timing or physical support");
        const auto stats=rx.processing();
        const auto& search=stats.interrupted_search;
        if((samples.size()==iq.size() && time==start && !search) ||
           (samples.size()<iq.size() && search) ||
           (search&&(!search->candidates||!search->missing_suffix_samples||!std::isfinite(search->score)||
                    search->admitted!=recover||search->admitted!=(search->score>search->cutoff)||
                    (r&&(search->score!=r->score || search->cutoff!=r->cutoff ||
                         search->missing_suffix_samples!=r->missing_suffix_samples)))))
            throw std::runtime_error("Interrupted search diagnostics disagree with the evidence");
        if(stats.received!=samples.size()||stats.scored_through>stats.received||stats.input_gaps||
           rx.interrupted_data()||rx.finish_satellite_pass())
            throw std::runtime_error("Interrupted AO-73 DATA fabricated input, repetition or completion");
        bool rejected=false;
        try { rx.push_stream(samples.first(1)); }
        catch(const Error&) { rejected=true; }
        if(!rejected)throw std::runtime_error("AO-73 joined samples across a terminal interruption");
        rx.discontinuity();
        if(rx.processing().input_gaps!=1||rx.interrupted_data())
            throw std::runtime_error("Interrupted AO-73 DATA survived a gap");
    };
    check(iq,start,true);
    check(std::span(iq).first(lead+tx.size()/2),start,false);
    check(background,start,false);
    check(iq,start+seconds(90),false);

    // Use the live, dated PCM path with another public calendar first.
    // A retune interrupts one word, then the capture ends during a new
    // word at a different UTC opening. Neither interval contains quiet.
    const std::array openings{opening,utc_data_start_at_or_after(opening+seconds(30),p)};
    const std::array<std::uint16_t,2> words{word,0x2a5};
    captured.clear();
    capture_segments.clear();
    for(std::size_t i=0;i<openings.size();++i) {
        capture_segments.push_back({captured.size(),openings[i]-milliseconds(250)});
        const auto data=modulate_audio(p,expected_utc_schedule(p,key,openings[i],0),words[i],.2f);
        captured.resize(captured.size()+rate/4,0.f);
        captured.insert(captured.end(),data.begin(),data.end()-data.size()/25);
    }
    for(auto& x:captured)x+=noise(random);
    fixture_iq_rate=p.iq_rate();
    const auto change=duration<double>((opening+seconds(15)).time_since_epoch()).count();
    const audio::ReceiveTuning tune=[&](double utc) {
        return audio::TuningSegment{0.,0.,utc+.1,utc<change?1u:2u};
    };
    const std::array alternatives{ReceiveAlternative{p,plans[0].search}};
    std::size_t decoded=0;
    bool invalid=false;
    const auto observe=[&](SessionUpdate update) {
        processed_iq_samples.store(update.processing.received);
        for(const auto& r:update.receipts) {
            if(r.decision==Decision::uncertain)continue;
            const auto& search=update.processing.interrupted_search;
            if(!search||search->calendar!=1||!search->admitted||search->score!=r.score||
               decoded>=words.size()||update.receive_calendar!=1||r.decision!=Decision::data||
               r.payload!=words[decoded]||r.ordinal!=utc_transmit_word_address(p,openings[decoded],0)||
               !r.missing_suffix_samples||r.satellite_pass_end||r.scored_through>update.processing.received)
                invalid=true;
            else ++decoded;
        }
    };
    const auto receive=[&](const char* device) {
        listen(plans[1].profile,key,plans[1].search,device,observe,{},{},{},{},false,tune,
               audio::ChannelMode::left_mono,{},alternatives);
    };
    receive("fixture");
    if(invalid)throw std::runtime_error("Interrupted satellite capture mixed calendars or invented closure");
    if(decoded!=words.size())throw std::runtime_error(decoded?"Missing satellite DATA at EOF":
        "Missing satellite DATA at retune");

    // A failed read after the same first prefix must deliver that DATA
    // before surfacing the device failure. There is no subsequent interval.
    captured.resize(capture_segments[1].first_frame);
    capture_segments.resize(1);
    decoded=0;
    bool disconnected=false;
    try { receive("disconnected-capture-fixture"); }
    catch(const Error& error) {
        if(std::string_view(error.what())!="audio capture read failed: No such device")throw;
        disconnected=true;
    }
    if(!disconnected||invalid||decoded!=1)
        throw std::runtime_error("Satellite disconnect lost the read error, DATA or physical boundary");

    // A real geometric boundary closes the receiving pass while the
    // audio source continues. The unselected bank must check its prefix
    // before retiring all calendars. It cannot invent a completed stream.
    const auto pass_end=duration<double>(start.time_since_epoch()).count()+
        double(captured.size())/rate;
    const audio::ReceiveTuning at_set=[&](double utc) {
        audio::TuningSegment segment{0.,0.,utc+.1,1};
        segment.satellite_pass_end_utc=pass_end;
        return segment;
    };
    captured.insert(captured.end(),rate/4,0.f);
    decoded=0;
    listen(plans[1].profile,key,plans[1].search,"fixture",observe,{},{},{},{},false,at_set,
           audio::ChannelMode::left_mono,{},alternatives);
    if(invalid||decoded!=1)
        throw std::runtime_error("Pass boundary discarded interrupted DATA or treated the cut as completion");
    capture_segments.clear();captured.clear();fixture_iq_rate=sample_rate;
}

void require_capture_timing_continuity() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace datapump::matrix::detail;
    using namespace std::chrono;
    constexpr long double epoch = 1'800'000'000.L;
    const auto clock_at = [&](long double seconds, long double latency = 0.L) {
        return CaptureClockRead{
            system_clock::time_point(duration_cast<system_clock::duration>(duration<long double>(epoch + seconds + latency))),
            steady_clock::time_point(duration_cast<steady_clock::duration>(duration<long double>(seconds))), {}, 0};
    };
    CaptureDating ingress;
    std::optional<CaptureDate> previous;
    std::uint64_t previous_frame = 0;
    unsigned revisions = 0;
    // Two complete review windows, with a sustained 100 ms delivery change.
    // Both clocks advance deterministically. This does not wait 60 seconds.
    for (unsigned packet = 0; packet <= 1200; ++packet) {
        const auto frame = std::uint64_t(packet) * (rate / 20);
        const auto stamp = ingress.observe_at(rate / 20, {}, true, 1.,
            clock_at((packet + 1) / 20.L, packet ? .1L : 0.L));
        if (!stamp) continue;
        if (previous && !continuous_capture_date(*previous, *stamp, frame - previous_frame))
            throw std::runtime_error("A bounded ingress review interrupted continuous Matrix audio");
        if (stamp->change == CaptureDateChange::ingress_revision) {
            if (std::abs(stamp->ingress_adjustment_seconds - .1L) > 1.e-8L)
                throw std::runtime_error("Matrix ingress review lost its measured signed correction");
            ++revisions;
        }
        previous = stamp;
        previous_frame = frame;
    }
    if (revisions != 1 || !previous)
        throw std::runtime_error("Matrix did not expose the bounded ingress clock revision");
    const auto jump = ingress.observe_at(rate / 20, {}, true, 1., clock_at(60.1L, 1.L));
    if (!jump || jump->change != CaptureDateChange::discontinuity ||
        continuous_capture_date(*previous, *jump, rate / 20))
        throw std::runtime_error("Matrix treated a real host clock step as an ingress revision");

    CaptureDate anchor{epoch, 1. / rate, CaptureUtcSource::ingress_estimate};
    for (const long double adjustment : {-.25L, .1L, .25L}) {
        CaptureDate revised{epoch + 1 + adjustment, 1. / rate,
            CaptureUtcSource::ingress_estimate, {}, CaptureDateChange::ingress_revision, adjustment};
        if (!continuous_capture_date(anchor, revised, rate))
            throw std::runtime_error("Matrix rejected an explicitly bounded ingress correction");
        revised.utc_seconds += .1L;
        if (continuous_capture_date(anchor, revised, rate))
            throw std::runtime_error("Matrix ignored a residual beyond the declared ingress correction");
        revised.utc_seconds -= .1L;
        revised.ingress_adjustment_seconds = .3L;
        if (continuous_capture_date(anchor, revised, rate))
            throw std::runtime_error("Matrix accepted an oversized ingress correction");
    }
    CaptureDate provider{epoch + 1, 1. / rate, CaptureUtcSource::provider_timestamp, .0005};
    if (continuous_capture_date(anchor, provider, rate))
        throw std::runtime_error("Matrix tuning silently spliced a different capture date provider");
    provider.change = CaptureDateChange::discontinuity;
    if (continuous_capture_date(provider, provider, 0))
        throw std::runtime_error("An equal UTC stamp hid a Matrix capture clock restart");

    CaptureDating dated;
    const audio::TimePrediction provider_stamp{epoch, .0005, 1. / rate, audio::TimingQuality::bounded};
    if (!dated.observe_at(rate / 20, provider_stamp, true, 1., clock_at(.05L)))
        throw std::runtime_error("Matrix discarded the first bounded capture stamp");
    std::optional<CaptureDate> expired;
    for (unsigned packet = 1; packet <= 42; ++packet)
        if (const auto stamp = dated.observe_at(rate / 20, provider_stamp, true, 1., clock_at((packet + 1) / 20.L)))
            expired = stamp;
    if (!expired || expired->source != CaptureUtcSource::ingress_estimate ||
        expired->change == CaptureDateChange::discontinuity)
        throw std::runtime_error("Repeated provider metadata renewed a stale Matrix capture anchor");
    const auto provider_jump = dated.observe_at(rate / 20,
        audio::TimePrediction{epoch + 9, .0005, 1. / rate, audio::TimingQuality::bounded},
        true, 1., clock_at(2.2L));
    if (!provider_jump || provider_jump->change != CaptureDateChange::discontinuity)
        throw std::runtime_error("Matrix lost a measured provider clock step");

    struct Clock final : station_clock::Source {
        double seconds = 0;
        std::uint64_t generation = 0;
        double utc() const noexcept override { return seconds; }
        std::uint64_t epoch() const noexcept override { return generation; }
    };
    struct Restore {
        std::shared_ptr<station_clock::Source> source = station_clock::endpoint();
        std::uint32_t iq = fixture_iq_rate;
        std::vector<float> pcm = std::move(captured);
        std::vector<CaptureFixtureSegment> dates = std::move(capture_segments);
        std::function<void(std::size_t)> step = std::move(capture_fixture_step);
        ~Restore() {
            station_clock::station.store(source);
            fixture_iq_rate = iq;
            capture_fixture_step = std::move(step);
            capture_segments = std::move(dates);
            captured = std::move(pcm);
        }
    } restore;
    const Profile profile{.copies = 1, .address_mode = AddressMode::utc};
    Search search;
    search.compute = Compute::cpu;
    search.workers = 2;
    search.keep_detector = false;
    const auto key = Crypto::amateur();
    for (unsigned trial = 0; trial < 4; ++trial) {
        auto clock = std::make_shared<Clock>();
        clock->seconds = double(epoch);
        station_clock::station.store(clock);
        fixture_iq_rate = profile.iq_rate();
        captured.assign(rate / 2, .001f);
        capture_segments = {{0, UtcTime{seconds{std::int64_t(epoch)}}}};
        if (trial == 3)
            capture_segments.push_back({7, *capture_segments.front().utc + seconds(1) +
                duration_cast<nanoseconds>(duration<double>(7. / rate))});
        capture_fixture_step = [&, clock](std::size_t frame) {
            clock->seconds = double(epoch) + double(frame) / rate;
            if (frame != 7) return;
            // The initial seven-frame packet has not produced filtered IQ.
            // The next timestamp must still carry the hard source/epoch break.
            if (trial == 1) ++clock->generation;
            if (trial == 2) {
                auto replacement = std::make_shared<Clock>();
                replacement->seconds = clock->seconds;
                station_clock::station.store(replacement);
            }
        };
        std::uint64_t gaps = 0;
        const audio::ReceiveTuning tuning = [](double utc) -> std::optional<audio::TuningSegment> {
            return audio::TuningSegment{0., 0., utc + 1., 19};
        };
        listen(profile, key, search, "fixture", [&](SessionUpdate update) {
            processed_iq_samples.store(update.processing.received);
            gaps = update.processing.input_gaps;
        }, {}, {}, {}, {}, false, tuning);
        if (gaps != (trial ? 1u : 0u))
            throw std::runtime_error("Matrix capture hid a clock step or source change before the first converted IQ");
    }
}

void require_live_satellite_tuning() {
    require_satellite_pass_boundary();
    require_interrupted_satellite_data();
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    const Profile profile{.copies = 1, .address_mode = AddressMode::utc};
    const auto key = Crypto::amateur();
    const auto start = utc_data_start_at_or_after(UtcTime{seconds{1'800'000'000}}, profile);
    constexpr std::uint16_t word = 0x02a5;
    const auto schedule = expected_utc_schedule(profile, key, start, 0);
    auto quadrature_schedule = schedule;
    for (auto& tone : quadrature_schedule.tones) tone.phase_quarters = (tone.phase_quarters + 1) % 4;
    const auto in_phase = modulate_audio(profile, schedule, word, .22f);
    const auto quadrature = modulate_audio(profile, quadrature_schedule, word, .22f);
    constexpr std::size_t lead = rate / 4;
    const auto capture_start = start - milliseconds(250);
    const double epoch = duration<double>(capture_start.time_since_epoch()).count();
    const auto frequency = [](double t) { return 355. - 15. * t + .035 * t * t; };
    constexpr double step_seconds = .5;
    const auto dial = [&](std::size_t step) {
        const double mid = (double(step) + .5) * step_seconds;
        return 10. * std::round((frequency(mid) - 120.) / 10.);
    };
    captured.assign(lead + in_phase.size() + profile.audio_samples(profile.block_samples()) + rate, 0.f);
    auto discontinuous_phase = captured;
    // Integrate the residual frequency across physical dial steps.  Mixing
    // real quadrature renderings avoids adding a second, image-band signal.
    double cycles = 0.;
    std::size_t previous_step = 0;
    for (std::size_t n = 0; n < captured.size(); ++n) {
        const double t = double(n) / rate;
        const auto step = std::size_t(t / step_seconds);
        const double u = t - double(step) * step_seconds;
        if (step != previous_step) {
            const double a = double(previous_step) * step_seconds;
            const double b = double(step) * step_seconds;
            const auto integral = [](double x) { return 355. * x - 7.5 * x * x + (.035 / 3.) * x * x * x; };
            cycles += integral(b) - integral(a) - dial(previous_step) * (b - a);
            previous_step = step;
        }
        const double a = double(step) * step_seconds;
        const double local = (frequency(a) - dial(step)) * u + (-15. + .07 * a) * u * u / 2. +
                             .035 * u * u * u / 3.;
        if (n >= lead && n < lead + in_phase.size()) {
            const double phase = 2. * std::numbers::pi * (cycles + local);
            const auto i = n - lead;
            captured[n] = float(in_phase[i] * std::cos(phase) + quadrature[i] * std::sin(phase));
            const double disturbed = phase + 2.7 * std::sin(7.63 * step);
            discontinuous_phase[n] = float(in_phase[i] * std::cos(disturbed) + quadrature[i] * std::sin(disturbed));
        }
    }
    capture_segments = {{0, capture_start}};
    fixture_iq_rate = profile.iq_rate();
    Search search;
    search.compute = Compute::cpu;
    search.workers = 2;
    search.carrier_radius_hz = 18.75f;
    search.spread = false;
    search.keep_detector = false;
    const auto receive = [&](const audio::ReceiveTuning& tuning) {
        std::vector<std::uint16_t> data;
        listen(profile, key, search, "fixture", [&](SessionUpdate update) {
            processed_iq_samples.store(update.processing.received);
            for (const auto& receipt : update.receipts) {
                if (receipt.decision != Decision::data || !receipt.payload) continue;
                if (bool(tuning) != update.capture_tuning_generation.has_value())
                    throw std::runtime_error("Matrix lost the DATA capture generation");
                data.push_back(*receipt.payload);
            }
        }, {}, {}, {}, {}, false, tuning);
        return data;
    };
    const audio::ReceiveTuning correction = [&](double utc) -> std::optional<audio::TuningSegment> {
        const double t = std::max(0., utc - epoch);
        const auto step = std::size_t(t / step_seconds);
        return audio::TuningSegment{frequency(t) - dial(step), -15. + .07 * t,
                                    epoch + (double(step) + 1.) * step_seconds, 1};
    };
    // A noiseless off-bin sidelobe can itself be decoded. Use identical
    // finite receiver noise in the stationary, warped and disturbed cases.
    // A .22 peak sinusoid at 40 dB-Hz in a 24 kHz real Nyquist band.
    auto warped = captured;
    std::mt19937 rng(3181);
    std::normal_distribution<float> noise(0.f, .22f * std::sqrt(rate / 40000.f));
    for (std::size_t i = 0; i < captured.size(); ++i) {
        const auto sample = noise(rng);
        warped[i] += sample;
        discontinuous_phase[i] += sample;
        captured[i] = sample + (i >= lead && i < lead + in_phase.size() ? in_phase[i-lead] : 0.f);
    }
    const auto stationary = receive({});
    captured = warped;
    const auto corrected = receive(correction);
    // Start before control is acquired. The receiver must date IQ sample
    // zero at the first assigned PCM sample, not at capture start.
    const auto settling = receive([&](double utc) -> std::optional<audio::TuningSegment> {
        if (utc < epoch + .13) return {};
        return correction(utc);
    });
    const auto uncorrected = receive({});
    // A change of channel generation must discard the old receiver history.
    // The two halves alone cannot constitute a valid DATA word.
    const double split = epoch + (double(lead) + in_phase.size() / 2.) / rate;
    const audio::ReceiveTuning interrupted = [&](double utc) -> std::optional<audio::TuningSegment> {
        auto segment = correction(utc);
        if (utc < split) segment->until_utc = std::min(segment->until_utc, split);
        else segment->generation = 2;
        return segment;
    };
    const auto cross_channel = receive(interrupted);
    // The physical step can precede acknowledgement. The radio need
    // not preserve phase between retunes. Keep a small residual bias.
    captured = std::move(discontinuous_phase);
    const auto delayed = receive([&](double utc) -> std::optional<audio::TuningSegment> {
        const double t = std::max(0., utc - epoch);
        constexpr double delay = .015;
        const auto step = std::size_t(std::max(0., t - delay) / step_seconds);
        return audio::TuningSegment{frequency(t) - dial(step) + 3., -15. + .07 * t,
                                    epoch + (double(step) + 1.) * step_seconds + delay, 1};
    });
    capture_segments.clear();
    captured.clear();
    fixture_iq_rate = sample_rate;
    if (stationary != std::vector<std::uint16_t>{word})
        throw std::runtime_error("Matrix stationary dated DATA reference did not decode");
    if (corrected != stationary)
        throw std::runtime_error("Matrix dated curved satellite tuning did not recover DATA with a narrow search");
    if (settling != stationary)
        throw std::runtime_error("Matrix lost the UTC origin when CI-V became available during capture");
    if (delayed != stationary)
        throw std::runtime_error("Matrix failed the bounded retune-phase and delayed acknowledgement example");
    if (std::ranges::find(uncorrected, word) != uncorrected.end())
        throw std::runtime_error("Matrix uncorrected satellite fixture unexpectedly recovered the target");
    if (std::ranges::find(cross_channel, word) != cross_channel.end())
        throw std::runtime_error("Matrix combined DATA history across a tuning generation change");

    // Model two stations whose undisciplined clocks are four seconds to
    // opposite sides of UTC. A transmission scheduled by the other station
    // can then land eight seconds away from this capture's host timestamp.
    // The receiver's local correction removes only its own four seconds.
    // Keep physical tuning on host UTC and correct the capture's UTC label.
    const auto saved_iq_rate=fixture_iq_rate;
    enum class Handoff { none, new_generation, clock_step };
    const auto paging = [&](int tx_clock_ms, int rx_clock_ms, int correction_ms,
                            Handoff handoff=Handoff::none) {
        constexpr std::uint16_t page_word=0x2a5;
        constexpr std::size_t quiet_slots=5;
        // Match the common Satellite Auto rate and spacing with actual
        // ciphertext-derived MFSK. The other live-tuning fixture above
        // remains on its original profile.
        const Profile paging_profile{.copies=1,.address_mode=AddressMode::utc,
            .waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=4};
        fixture_iq_rate=paging_profile.iq_rate();
        const auto paging_start=utc_data_start_at_or_after(UtcTime{seconds{1'800'000'000}},paging_profile);
        const auto signal_schedule=expected_utc_schedule(paging_profile,key,paging_start,0);
        const auto signal=modulate_audio(paging_profile,signal_schedule,page_word,.22f);
        const double observed_offset=(rx_clock_ms-tx_clock_ms)/1000.;
        const auto host_capture=paging_start+duration_cast<UtcTime::duration>(
            duration<double>(observed_offset))-milliseconds(250);
        capture_segments={{0,host_capture}};
        captured.assign(lead+signal.size()+paging_profile.audio_samples(
            (paging_profile.receive_tail_slots(1,quiet_slots)+1)*paging_profile.block_samples()),0.f);
        std::copy(signal.begin(),signal.end(),captured.begin()+static_cast<std::ptrdiff_t>(lead));
        // Keep one PCM stream open for two independently scheduled pages.
        // The second sender runs four seconds slow. With a new generation
        // the receiver still runs four seconds fast and needs the new -4 s
        // estimate. With a host clock step it is now on UTC and must drop
        // the old +4 s estimate. Either stale mapping misses page two.
        std::optional<double> handoff_utc;
        if(handoff!=Handoff::none) {
            const auto next=utc_data_start_at_or_after(paging_start+seconds(1+captured.size()/rate),paging_profile);
            const auto step=handoff==Handoff::clock_step?seconds(4):seconds(0);
            const auto next_host=next+milliseconds(rx_clock_ms+4000)+step-milliseconds(250);
            const auto first=static_cast<std::size_t>(std::llround(duration<double>(next_host-host_capture-step).count()*rate));
            if(first<captured.size())throw std::runtime_error("Overlapping Matrix paging fixture");
            if(handoff==Handoff::clock_step)capture_segments.push_back({first,next_host});
            handoff_utc=duration<double>(next_host.time_since_epoch()).count();
            const auto next_signal=modulate_audio(paging_profile,expected_utc_schedule(paging_profile,key,next,0),0x135,.22f);
            captured.resize(first+captured.size(),0.f);
            std::copy(next_signal.begin(),next_signal.end(),captured.begin()+static_cast<std::ptrdiff_t>(first+lead));
        }
        // Use identical receiver noise before, during and after each page.
        // A stream of exact zeroes can also mean disconnected capture.
        std::mt19937 page_rng(8251);
        auto page_noise=noise;
        page_noise.reset();
        for(auto& value:captured)value+=page_noise(page_rng);
        Search page_search=search;
        page_search.quiet_slots=quiet_slots;
        std::vector<std::uint16_t> page_data;
        unsigned completed=0,quiet=0;
        std::uint64_t gaps=0;
        const audio::ReceiveTuning page_tuning=[&](double host_utc)->std::optional<audio::TuningSegment> {
            if(handoff_utc&&host_utc>=*handoff_utc) {
                if(handoff==Handoff::new_generation)return audio::TuningSegment{0.,0.,host_utc+1.,8,-4000};
                return audio::TuningSegment{0.,0.,host_utc+1.,7,0};
            }
            // This is the dial model. It receives the local host timestamp,
            // while capture correction is applied once by the audio path.
            // Changing the suggestion within one tuning generation must not
            // move the already established sample-to-UTC mapping.
            const int suggested=host_utc<duration<double>(host_capture.time_since_epoch()).count()+.35?
                correction_ms:correction_ms+(correction_ms>0?-2000:2000);
            return audio::TuningSegment{0.,0.,std::min(host_utc+1.,handoff_utc.value_or(host_utc+1.)),7,suggested};
        };
        const auto before=captures_started.load();
        listen(paging_profile,key,page_search,"fixture",[&](SessionUpdate update) {
            processed_iq_samples.store(update.processing.received);
            gaps=update.processing.input_gaps;
            for(const auto& receipt:update.receipts) {
                if(receipt.decision==Decision::data&&receipt.payload)page_data.push_back(*receipt.payload);
                if(receipt.decision==Decision::quiet)++quiet;
                if(receipt.decision==Decision::complete) {
                    const auto generation=completed&&handoff==Handoff::new_generation?8u:7u;
                    if(quiet+1!=quiet_slots||update.capture_tuning_generation!=generation||gaps!=completed)
                        throw std::runtime_error("Matrix paging changed timing across DATA and quiet slots");
                    ++completed;
                    quiet=0;
                }
            }
        },{},{},{},{},false,page_tuning);
        if(handoff!=Handoff::none&&(captures_started.load()!=before+1||gaps!=1||completed!=2||
                                   page_data!=std::vector<std::uint16_t>{page_word,0x135}))
            throw std::runtime_error(handoff==Handoff::new_generation?
                "Matrix paging did not adopt a fresh capture correction on a new generation":
                "Matrix paging did not return to host UTC after the clock step");
        return std::pair{page_data,completed};
    };
    const auto early= paging(+4000,-4000,+4000);
    const auto late = paging(-4000,+4000,-4000);
    // During a gap the receiving clock can pass the OS step ceiling.
    // A local drift projection still dates the next page in either direction.
    for(int sign:{-1,1}) {
        const auto coast=paging(sign*4000,-sign*5500,sign*5500);
        if(coast.first!=std::vector<std::uint16_t>{0x2a5}||!coast.second)
            throw std::runtime_error("Matrix lost a page during receive-only clock holdover");
    }
    const auto early_uncorrected=paging(+4000,-4000,0);
    const auto late_uncorrected=paging(-4000,+4000,0);
    // Restart on host time after rejecting a +4 s estimate. Reusing it
    // would put this page eight seconds from the receiver's UTC label.
    const auto stale_phase=paging(-4000,0,+4000);
    const auto restarted=paging(-4000,0,0);
    paging(+4000,+4000,0,Handoff::new_generation);
    paging(+4000,-4000,+4000,Handoff::clock_step);
    capture_segments.clear();
    captured.clear();
    fixture_iq_rate=saved_iq_rate;
    if(early.first!=std::vector<std::uint16_t>{0x2a5}||!early.second||
       late.first!=std::vector<std::uint16_t>{0x2a5}||!late.second)
        throw std::runtime_error("Matrix satellite paging missed a locally corrected eight-second peer-clock gap or five quiet slots");
    if(std::ranges::find(early_uncorrected.first,0x2a5)!=early_uncorrected.first.end()||
       std::ranges::find(late_uncorrected.first,0x2a5)!=late_uncorrected.first.end())
        throw std::runtime_error("Matrix satellite paging fixture unexpectedly acquired beyond its uncorrected UTC window");
    if(std::ranges::find(stale_phase.first,0x2a5)!=stale_phase.first.end()||
       restarted.first!=std::vector<std::uint16_t>{0x2a5}||!restarted.second)
        throw std::runtime_error("Matrix page did not recover on host time after an incorrect provisional phase");
}

void require_wide_if_conversion() {
    using namespace std::chrono;
    using namespace datapump;
    using namespace datapump::matrix;
    const auto profile = crystal_audio_profile();
    const auto key = Crypto::amateur();
    const auto center = profile.receive_audio_center_hz();
    const auto first = profile.position_begin();
    const auto last = first + profile.position_extent() - 1;
    const std::array frequencies{center - 2999.125 + profile.position_hz(first),
                                 center + 2999.375 + profile.position_hz(last)};
    auto search = plan_search_for_profile({.path_loss_db = 130., .shift_hz = 30.e6,
        .baseband_oscillator = "crystal", .shift_oscillator = "crystal", .experimental_daily_carrier = true}, profile);
    search.compute = Compute::cpu;
    search.keep_detector = false;
    search.workers = 2;

    constexpr std::size_t tone_pcm = rate / 2;
    constexpr double amplitude = .2, tau = 2 * std::numbers::pi;
    captured.resize(tone_pcm * frequencies.size());
    for (std::size_t frame = 0; frame < captured.size(); ++frame)
        captured[frame] = amplitude * std::cos(tau * frequencies[frame / tone_pcm] * frame / rate);
    fixture_iq_rate = profile.iq_rate();
    capture_segments = {{0, UtcTime{seconds{1'800'000'000}}}};

    const auto previous_capture_passband = capture_passband;
    const auto before = captures_started.load();
    auto constrained = search;
    constrained.workspace_bytes = 1;
    bool workspace_refused = false;
    try {
        listen(profile, key, constrained, "fixture", {});
    } catch (const std::exception& failure) {
        workspace_refused = std::string_view(failure.what()).find("DSP workspace") != std::string_view::npos;
    }
    if (!workspace_refused || captures_started.load() != before)
        throw std::runtime_error("Matrix live receive opened audio before workspace admission");
    bool rejected = false;
    bool ready = false;
    try {
        capture_passband = 3500;
        listen(profile, key, search, "fixture", {}, [&] { ready = true; });
    } catch (const Error& failure) {
        rejected = std::string_view(failure.what()).starts_with("Selected audio device cannot pass");
    }
    if (!rejected || ready || captures_started.load() != before + 1)
        throw std::runtime_error("Matrix wide IF accepted a narrow negotiated input band");

    std::vector<CaptureRow> rows;
    capture_passband = profile.capture_audio_high_hz();
    const auto observe_capture = [&] {
        rows.clear();
        ready = false;
        listen(profile, key, search, "fixture", [&](SessionUpdate update) {
            processed_iq_samples.store(update.processing.received);
        }, [&] { ready = true; }, {}, [&](CaptureRow row) { rows.push_back(std::move(row)); });
        if (!ready) throw std::runtime_error("Matrix wide IF failed to open the negotiated input band");
    };
    const auto steady_tone_row = [&](std::size_t tone) -> const CaptureRow& {
        const auto tone_iq = tone_pcm * profile.iq_rate() / rate;
        const auto first_sample = tone * tone_iq;
        const auto row = std::ranges::find_if(rows, [&](const auto& candidate) {
            return !candidate.gap_before && candidate.first_sample >= first_sample + cell_samples &&
                candidate.first_sample + candidate.sample_count <= first_sample + tone_iq - cell_samples;
        });
        if (row == rows.end()) throw std::runtime_error("Matrix wide IF lost a signed capture edge");
        return *row;
    };

    observe_capture();
    for (std::size_t tone = 0; tone < frequencies.size(); ++tone) {
        const auto& row = steady_tone_row(tone);
        const auto bin = std::lround((frequencies[tone] - center) / profile.bin_spacing_hz()) + cell_samples / 2;
        if (row.wide_power_db.size() != cell_samples ||
            std::ranges::max_element(row.wide_power_db) - row.wide_power_db.begin() != bin)
            throw std::runtime_error("Matrix wide IF spectrum misplaced a signed capture edge");
        for (std::size_t i = 0; i < row.sample_count; ++i) {
            const auto phase = tau * (frequencies[tone] - center) * (row.first_sample + i) / profile.iq_rate();
            if (std::abs(row.iq[i] - Sample(std::polar(amplitude, phase))) > 5.e-4f)
                throw std::runtime_error("Matrix wide IF distorted a signed capture edge or shifted its coordinates");
        }
    }

    // Model an upstream narrow filter on a device still reporting wide PCM.
    // The low edge survives the radio, while its high-edge counterpart is lost
    // before the converter receives any samples.
    constexpr auto narrow_rate = 8000u;
    std::vector<float> narrow(captured.size() * narrow_rate / rate);
    audio::Resampler limit_band(rate, narrow_rate), restore_rate(narrow_rate, rate);
    if (limit_band.process(captured, narrow, true).produced != narrow.size() ||
        restore_rate.process(narrow, captured, true).produced != captured.size())
        throw std::runtime_error("Matrix clipped IF fixture did not preserve the PCM calendar");
    observe_capture();
    if (std::ranges::any_of(steady_tone_row(0).iq, [](Sample value) { return std::abs(value) < .19f; }) ||
        std::ranges::any_of(steady_tone_row(1).iq, [](Sample value) { return std::abs(value) > 5.e-4f; }))
        throw std::runtime_error("Matrix clipped IF fixture did not distinguish physical loss from PCM bandwidth");

    capture_passband = previous_capture_passband;
    fixture_iq_rate = sample_rate;
    capture_segments.clear();
    captured.clear();
}

enum class LongAudioCapture { diffuse, wide_if, wide_eme, uhf, vhf_cb, vhf_cb_aurora };

void require_wide_long_audio_capture(LongAudioCapture capture = LongAudioCapture::diffuse, double carrier_hz = 0.) {
    using namespace std::chrono;
    using namespace datapump;
    using namespace datapump::matrix;
    const bool wide_if = capture == LongAudioCapture::wide_if;
    const bool wide_eme = capture == LongAudioCapture::wide_eme;
    const bool uhf = capture == LongAudioCapture::uhf;
    const bool vhf_aurora = capture == LongAudioCapture::vhf_cb_aurora;
    const bool vhf_cb = capture == LongAudioCapture::vhf_cb || vhf_aurora;
    const auto capture_device = vhf_cb ? "vhf-cb-44100-fixture" : "fixture";
    Profile profile = wide_if ? crystal_audio_profile() :
        Profile{.copies = 1, .cells_per_tone = 800, .address_mode = AddressMode::utc, .waveform = Waveform::wide_125};
    const auto key = Crypto::amateur();
    LinkInputs inputs = wide_if ? LinkInputs{.path_loss_db = 130., .shift_hz = 30.e6,
        .baseband_oscillator = "crystal", .shift_oscillator = "crystal", .experimental_daily_carrier = true} :
        LinkInputs{.shift_hz = 30.e6, .baseband_oscillator = "gpsdo-xo",
                   .shift_oscillator = "baseband-clock", .spread = "aurora-worst",
                   .oscillator_environment = OscillatorEnvironment::verified_lock};
    if (wide_eme) {
        inputs = {.transmit_dbm = 61.76091259, .path_loss_db = 186., .noise_dbm_hz = -178.,
            .shift_hz = 5.8e9, .baseband_oscillator = "crystal", .shift_oscillator = "ic-7100",
            .spread = "eme-focused", .wide_eme_capture = true};
        const auto plan = plan_link(inputs, {.address_mode = AddressMode::utc});
        if (!plan.fits || !plan.profile.wide_eme_capture || plan.profile.iq_rate() != 32000 ||
            plan.profile.waveform != Waveform::fast_62 || plan.profile.cells_per_tone != 32 ||
            plan.profile.copies != 1 || plan.uncompensated_rf_error_hz != 5800. ||
            plan.search.carrier_radius_hz < 5800. || plan.minimum_capture_audio_hz >= 6250. ||
            plan.maximum_capture_audio_hz <= 17750.)
            throw std::runtime_error("Matrix wide EME did not plan the full 5.8 GHz IC-7100 tolerance: " + plan.limit);
        profile = plan.profile;
    }
    double required_high_hz = 0.;
    if (uhf) {
        inputs = {.transmit_dbm = 46.020599913279625, .path_loss_db = 200., .noise_dbm_hz = -174.,
            .reserve_db = 3., .shift_hz = 450e6, .baseband_oscillator = "crystal", .shift_oscillator = "ic-7100",
            .spread = "hf-best"};
        const auto plan = plan_link(inputs, {.address_mode = AddressMode::utc});
        if (!plan.fits || !plan.profile.coded_mfsk || plan.profile.position_count() != 32 ||
            plan.profile.fsk_rate_hz() != 6.25 || plan.profile.tone_spacing_hz() != 62.5 ||
            plan.profile.transmit_audio_center_hz() != 1850. || plan.profile.wide_audio_capture() ||
            plan.search.carrier_radius_hz < 450. || plan.search.wide_offset_guard_hz <= 0. ||
            plan.minimum_capture_audio_hz > 400. || plan.maximum_capture_audio_hz < 3300.)
            throw std::runtime_error("Matrix UHF did not plan full-window MFSK through standard audio: " + plan.limit);
        profile = plan.profile;
        required_high_hz = plan.maximum_capture_audio_hz;
    }
    if (vhf_cb) {
        inputs = {.transmit_dbm = 46.020599913279625, .path_loss_db = 190., .noise_dbm_hz = -174.,
            .reserve_db = 3., .shift_hz = 144e6, .baseband_oscillator = "crystal", .shift_oscillator = "cb-ssb",
            .spread = vhf_aurora ? "aurora-worst" : "hf-midlatitude-moderate"};
        auto declaration = inputs;
        declaration.wide_eme_capture = !vhf_aurora;
        const auto plan = plan_link(declaration, {.address_mode = AddressMode::utc},
            vhf_aurora ? std::nullopt : std::optional{Waveform::fast_62});
        if (!plan.fits || !plan.profile.wide_eme_capture || plan.requires_automatic_tuning ||
            std::abs(plan.uncompensated_rf_error_hz - 5760.) > 1.e-8 || plan.search.carrier_radius_hz < 5760. ||
            plan.maximum_capture_audio_hz > vhf_capture_passband)
            throw std::runtime_error("Matrix VHF CB did not plan full untuned capture through 44.1 kHz hardware: " + plan.limit);
        if (vhf_aurora && (plan.profile.waveform != Waveform::fast_62_125 || plan.profile.tone_spacing_hz() != 125.))
            throw std::runtime_error("Matrix selected the wrong waveform for Aurora Worst at the VHF CB capture edges");
        profile = plan.profile;
        required_high_hz = plan.maximum_capture_audio_hz;
    }
    auto search = plan_search_for_profile(inputs, profile);
    search.compute = Compute::cpu;
    search.keep_detector = false;
    search.workers = 2;
    if (wide_eme || vhf_cb) search.quiet_slots = 1;
    if (vhf_cb || ((wide_eme || uhf) && carrier_hz < 0.)) {
        // Check the negotiated hardware, even when the backend presents
        // converted PCM at the correct logical rate.
        const auto previous_capture_passband = capture_passband;
        const auto reject_capture = [&](std::string_view device, double passband, std::string_view diagnostic) {
            capture_passband = passband;
            bool ready = false, refused = false;
            try {
                listen(profile, key, search, device, {}, [&] { ready = true; });
            } catch (const Error& error) {
                refused = std::string_view(error.what()).starts_with(diagnostic);
            }
            if (!refused || ready) throw std::runtime_error("Matrix opened an insufficient hardware receive band");
        };
        if (wide_eme) {
            reject_capture("low-nyquist-fixture", profile.capture_audio_high_hz(),
                "Selected audio device cannot pass");
            reject_capture("fixture", 8000., "Selected audio device cannot pass");
        } else {
            reject_capture(capture_device, required_high_hz - 10., "Selected audio device cannot pass");
        }
        capture_passband = previous_capture_passband;
    }
    if (capture == LongAudioCapture::diffuse && (!search.long_diffuse_projection || search.long_diffuse_doppler_hz != 55.f))
        throw std::runtime_error("Matrix wide audio fixture did not select the declared diffuse search");

    const auto data_start = utc_data_start_at_or_after(UtcTime{seconds{1'800'000'000}}, profile.utc_opening_period());
    const auto expected_address = utc_transmit_word_address(profile, data_start, 0);
    constexpr std::uint16_t payload = 713;
    const auto schedule = expected_utc_schedule(profile, key, data_start, 0);
    auto capture_profile = profile;
    if (wide_eme || uhf || vhf_cb) {
        capture_profile.audio_carrier_hz = profile.receive_audio_center_hz() + carrier_hz;
        capture_profile.wide_eme_capture = false;
    } else if (wide_if) {
        // Emulate the external USB receiver's nominal dial translation and
        // residual RF offset after generating the real keyed TX schedule.
        capture_profile.nominal_shift_hz = int(profile.receive_audio_center_hz() + carrier_hz - grid_center_hz);
        capture_profile.wide_if_capture = false;
    }
    const AudioWaveform tx(capture_profile, schedule, payload, .15f);
    constexpr std::size_t lead = 137;
    const auto lead_time = duration_cast<nanoseconds>(duration<long double>(static_cast<long double>(lead) / rate));
    const auto tail = profile.audio_samples(2 * (search.tracking_radius_steps(profile) + 1) *
        profile.acquisition_step_samples()) + rate;
    std::mt19937 random(846117);
    std::normal_distribution<float> noise(0.f, .015f);
    float previous_noise = 0.f;
    streaming_capture.emplace(StreamingCaptureFixture{lead + 2 * tx.size_samples() + tail,
        [&](std::span<float> pcm, std::size_t first_frame) {
            std::ranges::fill(pcm, 0.f);
            const auto begin = std::max(first_frame, lead);
            const auto end = std::min(first_frame + pcm.size(), lead + tx.size_samples());
            if (end > begin)
                tx.render(pcm.subspan(begin - first_frame, end - begin), begin - lead);
            // Real colored noise runs through the same downmix and bandpass
            // on both DATA and the physical quiet interval.
            for (auto& sample : pcm) {
                const auto innovation = noise(random);
                sample += innovation + .5f * previous_noise;
                previous_noise = innovation;
            }
        }});
    if (vhf_cb) {
        // Sample the real IF at the fixture's hardware rate, then present
        // the logical PCM using the same converter as the capture backend.
        captured.resize(streaming_capture->frames);
        streaming_capture->fill(captured, 0);
        streaming_capture.reset();
        std::vector<float> hardware_pcm((captured.size() * vhf_hardware_rate + rate - 1) / rate);
        audio::Resampler downsample(rate, vhf_hardware_rate, false, audio::ResamplingBand::wide_audio);
        audio::Resampler restore(vhf_hardware_rate, rate, false, audio::ResamplingBand::wide_audio);
        if (downsample.process(captured, hardware_pcm, true).produced != hardware_pcm.size() ||
            restore.process(hardware_pcm, captured, true).produced != captured.size() ||
            std::abs(restore.passband_hz() - vhf_capture_passband) > 1.e-6)
            throw std::runtime_error("Matrix VHF CB hardware fixture lost samples or the wide passband");
    }
    const auto capture_bias = milliseconds(wide_eme ? 2560 : carrier_hz < 0. ? -5750 : 5750);
    capture_segments = {{0, data_start + capture_bias - lead_time}};
    fixture_iq_rate = profile.iq_rate();
    std::vector<std::uint16_t> words;
    std::string acquisition_error;
    unsigned closures = 0;
    bool continuous = true, scored_quiet = true;
    const auto previous_capture_passband = capture_passband;
    if (capture != LongAudioCapture::diffuse)
        capture_passband = vhf_cb ? vhf_capture_passband : profile.capture_audio_high_hz();
    // Broad power apertures can place the reported carrier away from the
    // injected frequency even when the keyed word is correctly recovered.
    const auto carrier_tolerance_hz = (uhf ? 2. : 1.) * profile.bin_spacing_hz();
    listen(profile, key, search, capture_device, [&](SessionUpdate update) {
        processed_iq_samples.store(update.processing.received);
        continuous &= update.processing.input_gaps == 0;
        for (const auto& receipt : update.receipts) {
            if (receipt.decision == Decision::data && receipt.payload) {
                const bool expected = receipt.ordinal == expected_address && receipt.acquired &&
                    update.processing.capture_utc_source == CaptureUtcSource::provider_timestamp &&
                    (capture == LongAudioCapture::diffuse ||
                        std::abs(receipt.carrier_hz - carrier_hz) <= carrier_tolerance_hz);
                if (!expected && acquisition_error.empty()) {
                    acquisition_error = "Matrix wide audio reported unexpected DATA payload " +
                        std::to_string(*receipt.payload) + ", UTC address " + std::to_string(receipt.ordinal) +
                        ", acquired " + std::to_string(receipt.acquired) + ", carrier " +
                        std::to_string(receipt.carrier_hz) + " Hz at sample " + std::to_string(receipt.first_sample) +
                        ". Expected blind DATA at UTC address " + std::to_string(expected_address) +
                        " and carrier " + std::to_string(carrier_hz) + " Hz.";
                }
                words.push_back(*receipt.payload);
            }
            if (receipt.decision == Decision::complete) {
                scored_quiet &= receipt.ordinal == utc_transmit_word_address(profile, data_start, 1) &&
                    receipt.scored_through >= 2 * profile.block_samples();
                ++closures;
            }
        }
    });
    capture_passband = previous_capture_passband;
    streaming_capture.reset();
    if (vhf_cb) captured.clear();
    capture_segments.clear();
    fixture_iq_rate = sample_rate;
    if (!continuous) throw std::runtime_error("Matrix wide audio fixture lost capture continuity");
    if (!acquisition_error.empty()) throw std::runtime_error(acquisition_error);
    if (!scored_quiet) throw std::runtime_error("Matrix wide audio completed before scoring physical quiet");
    if (words != std::vector{payload} || closures != 1)
        throw std::runtime_error("Matrix wide long waveform did not round-trip over PCM and close on scored quiet");
}

}

namespace {
struct FskEmission {
    double outside_db, peak_outside_db, far_db;
};

FskEmission fsk_emission(std::span<const std::complex<double>> signal, unsigned sample_rate,
                         double center, bool real_audio) {
    namespace fft = datapump::modem::detail::search_fft;
    // A finite burst with one second of physical silence on either side.
    // No analysis taper can hide its keying edges. Count both tails for IQ
    // and only positive frequencies for real mono audio.
    const auto size = std::bit_ceil(signal.size() + 2 * sample_rate);
    std::vector<std::complex<double>> bins(size);
    std::copy(signal.begin(), signal.end(), bins.begin() + sample_rate);
    const fft::DoublePlan plan(size);
    fft::fft(bins, false, plan);
    double inside = 0, outside = 0, far = 0, peak_inside = 0, peak_outside = 0;
    std::map<int, double> power;
    for (std::size_t i = 0; i < size; ++i) {
        double frequency = double(i) * sample_rate / size;
        if (i > size / 2) frequency -= sample_rate;
        if (real_audio && frequency <= 0) continue;
        frequency -= center;
        const auto value = std::norm(bins[i]);
        if (std::abs(frequency) <= 1400.) inside += value;
        else outside += value;
        if (std::abs(frequency) >= 2000.) far += value;
        power[int(std::floor((frequency + sample_rate / 2.) / 6.25))] += value;
    }
    for (const auto [band, value] : power) {
        const auto frequency = (band + .5) * 6.25 - sample_rate / 2.;
        if (std::abs(frequency) <= 1400.) peak_inside = std::max(peak_inside, value);
        else peak_outside = std::max(peak_outside, value);
    }
    return {10 * std::log10(outside / inside), 10 * std::log10(peak_outside / peak_inside),
            10 * std::log10(far / inside)};
}

// The preview renders selected FFT rows without storing a whole long train.
// Compare those rows to the actual finite IQ burst, including joins and ramps.
void check_coded_preview(datapump::matrix::Profile p, const datapump::Crypto& key) {
    using namespace datapump::matrix;
    namespace fft = datapump::modem::detail::search_fft;
    constexpr std::uint16_t word = 173;
    const fft::FloatPlan plan(preview_columns);
    const auto iq = modulate(p, make_schedule(p, key, 0), word);
    const auto preview = preview_transmission(p, key, 0, word);
    if (preview.rows.empty()) throw std::runtime_error("Missing coded preview");
    const auto noise = std::pow(10., preview.noise_reference_db / 10.);
    for (const auto& row : preview.rows) {
        std::array<Sample, preview_columns> bins{};
        const auto first = std::size_t(row.first_sample);
        if (first >= iq.size()) throw std::runtime_error("Coded preview extends past the DATA word");
        std::copy_n(iq.begin() + first, std::min(iq.size() - first, bins.size()), bins.begin());
        fft::fft(bins, false, plan);
        for (unsigned j = 0; j < bins.size(); ++j) {
            const auto z = bins[(j + bins.size()/2) % bins.size()];
            const auto expected = 10. * std::log10(noise + std::norm(std::complex<double>(z)) /
                                                   (cell_samples * cell_samples));
            if (!(std::abs(row.power_db[j] - expected) < .001))
                throw std::runtime_error("Coded preview differs from shaped IQ at sample " + std::to_string(first));
        }
    }
}

void require_hf_fsk_spectrum() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    std::vector<Profile> profiles;
    for (const auto grid : {Waveform::mid_15_31, Waveform::mid_15_62, Waveform::wide_125})
        for (const auto looks : {1u, 2u, 4u, 10u})
            profiles.push_back({.copies = 1, .waveform = grid, .coded_mfsk = true, .mfsk_looks = looks});
    for (const auto grid : supported_waveforms)
        if (grid != Waveform::sub9) profiles.push_back({.copies = 1, .waveform = grid});
    for (const auto& base : profiles) for (unsigned pattern : {0u, 1u, 2u, 3u, 4u}) {
        // Keyed, outer alternating, hopped, constant-phase outer alternating,
        // and half-turn keying on a single edge frequency.
        if (base.coded_mfsk && base.waveform == Waveform::mid_15_31 && pattern == 2) continue; // fixed RF only
        auto profile = base;
        if (pattern == 2) {
            profile.rf_shift_hz = 14e6;
            configure_fhss(profile, Fhss{.mode = FhssMode::fcc, .dwell_ms = 400});
        }
        if (profile.coded_mfsk && pattern != 1) check_coded_preview(profile, key);
        std::vector<std::complex<double>> iq, pcm;
        std::array<Schedule, 2> schedules;
        for (unsigned word = 0; word < 2; ++word) {
            auto& schedule = schedules[word];
            schedule = make_schedule(profile, key, word * profile.address_step());
            if (pattern == 1 || pattern >= 3) for (unsigned tone = 0; tone < schedule.tones.size(); ++tone) {
                schedule.tones[tone].position.fill(std::uint16_t(profile.position_begin() +
                    (pattern != 4 && tone % 2 ? profile.position_extent() - 1 : 0)));
                schedule.tones[tone].phase_quarters = pattern != 3 && tone % 2 ? 2 : 0;
            }
        }
        for (unsigned word = 0; word < 2; ++word) {
            const auto& schedule = schedules[word];
            const auto payload = std::uint16_t(173 + word * 97);
            DataNeighbors neighbors{word != 0, word != 1};
            if (word) neighbors.previous_tone = selected_tone(schedules[word - 1].tones.back(),
                std::uint16_t(173 + (word - 1) * 97) ^ schedules[word - 1].word_mask);
            if (word + 1 < schedules.size()) neighbors.next_tone = selected_tone(schedules[word + 1].tones.front(),
                std::uint16_t(173 + (word + 1) * 97) ^ schedules[word + 1].word_mask);
            const auto waveform = modulate(profile, schedule, payload, 1.f, neighbors);
            if (word == 1 && pattern == 1 && profile.coded_mfsk && profile.tone_samples() == 512) {
                const auto previous_payload = std::uint16_t(173);
                const auto before = selected_tone(schedules[0].tones.back(),
                    std::uint16_t(previous_payload ^ schedules[0].word_mask));
                const auto after = selected_tone(schedule.tones.front(),
                    std::uint16_t(payload ^ schedule.word_mask));
                const auto step = std::abs(int(after.position) - int(before.position));
                const auto edge = std::max(std::abs(int(before.position) + first_bin),
                                           std::abs(int(after.position) + first_bin));
                if (step < 32 || edge < 48)
                    throw std::runtime_error("64 ms coded MFSK cross-word fixture missed the adaptive transition case");
                // The physically adjacent DATA words must glide without a
                // fade or amplitude dip at the interleaved word boundary.
                for (std::size_t d = 0; d < 24; ++d) {
                    if (std::abs(std::abs(iq[iq.size() - 1 - d]) - 1.f) > 1.e-6f ||
                        std::abs(std::abs(waveform[d]) - 1.f) > 1.e-6f)
                        throw std::runtime_error("64 ms coded MFSK cross-word glide lost its constant envelope");
                }
                const auto isolated = modulate(profile, schedule, payload, 1.f, {.previous=true, .previous_tone=after});
                bool shaped = false;
                for (std::size_t d = 0; d < 24; ++d)
                    shaped |= std::abs(waveform[d] - isolated[d]) > 1.e-3f;
                if (!shaped)
                    throw std::runtime_error("64 ms coded MFSK did not shape its physical cross-word transition");
            }
            for (const auto value : waveform) iq.emplace_back(value);
            AudioWaveform audio(profile, schedule, payload, 1.f, pcm.size(), neighbors);
            std::vector<float> whole(audio.size_samples()), chunks(whole.size());
            audio.render(whole, 0);
            for (std::size_t at = 0; at < chunks.size(); at += 113)
                audio.render(std::span(chunks).subspan(at, std::min<std::size_t>(113, chunks.size() - at)), at);
            for (std::size_t i = 0; i < whole.size(); ++i) {
                if (std::abs(whole[i] - chunks[i]) > 2.e-6)
                    throw std::runtime_error("Matrix FSK transition changed across a PCM render boundary");
                pcm.emplace_back(whole[i], 0.);
            }
        }
        for (bool audio : {false, true}) {
            const auto result = fsk_emission(audio ? std::span(pcm) : std::span(iq),
                audio ? audio_rate : profile.iq_rate(), audio ? profile.transmit_audio_center_hz() : 0., audio);
            // This is an engineering bound for generated DATA. It does not
            // certify a radio, or apply a mask to optional stronger carriers.
            if (!(result.outside_db <= -26. && result.peak_outside_db <= -26. && result.far_db <= -40.))
                throw std::runtime_error("Matrix HF FSK exceeds its generated 2.8 kHz / 26 dB bound at " +
                    std::to_string(profile.fsk_rate_hz()) + " Hz, grid " + std::string(waveform_id(profile.waveform)) +
                    (profile.coded_mfsk ? " coded" : " manual") +
                    ", pattern " + std::to_string(pattern) +
                    (audio ? " PCM" : " IQ") + ", integrated " + std::to_string(result.outside_db) +
                    " dB, peak 6.25 Hz band " + std::to_string(result.peak_outside_db) +
                    " dB, beyond 2 kHz " + std::to_string(result.far_db) + " dB");
        }
    }
}
}

void require_additive_carrier_phase() {
    using namespace datapump;
    using namespace datapump::matrix;
    Profile profile{.copies = 1, .waveform = Waveform::mid_15_62, .coded_mfsk = true, .mfsk_looks = 1};
    const auto schedule = make_schedule(profile, Crypto::amateur(), 7);
    const AudioWaveform original(profile, schedule, 713, .7f);
    const auto n = original.size_samples();
    std::vector<float> plain(n), zero(n), shifted(n), reference(n), chunks(n);
    std::vector<double> phase(n);
    original.render(plain, 0);
    original.render(zero, 0, phase);
    constexpr double delta = 37.25;
    auto translated = profile;
    translated.audio_carrier_hz = profile.transmit_audio_center_hz() + delta;
    AudioWaveform translated_wave(translated, schedule, 713, .7f);
    translated_wave.render(reference, 0);
    for (std::size_t i = 0; i < n; ++i)
        phase[i] = 2 * std::numbers::pi * delta * double(i) / audio_rate;
    original.render(shifted, 0, phase);
    for (std::size_t i = 0; i < n; ++i) {
        if (std::abs(plain[i] - zero[i]) > 2.e-6 || std::abs(shifted[i] - reference[i]) > 3.e-6)
            throw std::runtime_error("Matrix additive carrier phase disagrees with constant translation");
    }
    // Each phase slice starts at the requested output block, even when the
    // first frame lies inside a tone or a shaped transition.
    for (std::size_t first = 0; first < n;) {
        const auto count = std::min<std::size_t>(173, n - first);
        if (original.render(std::span(chunks).subspan(first, count), first,
                            std::span(phase).subspan(first, count)) != count)
            throw std::runtime_error("Matrix partial phase render stopped early");
        first += count;
    }
    for (std::size_t i = 0; i < n; ++i)
        if (std::abs(chunks[i] - shifted[i]) > 3.e-6)
            throw std::runtime_error("Matrix partial phase render lost continuity");
    const auto rejects = [&](const AudioWaveform& wave, std::span<const double> phases) {
        try { wave.render(std::span(chunks).first(4), 0, phases); }
        catch (const std::invalid_argument&) { return true; }
        return false;
    };
    if (!rejects(original, std::span(phase).first(3)))
        throw std::runtime_error("Matrix accepted a short phase span");
    phase[2] = std::numeric_limits<double>::quiet_NaN();
    if (!rejects(original, std::span(phase).first(4)))
        throw std::runtime_error("Matrix accepted nonfinite carrier phase");
    Profile ordinary{.copies = 1, .waveform = Waveform::fast_62};
    const AudioWaveform other(ordinary, make_schedule(ordinary, Crypto::amateur(), 7), 713);
    phase[2] = 0;
    if (!rejects(other, std::span(phase).first(4)))
        throw std::runtime_error("Matrix accepted carrier phase for an unsupported profile");
}

#include "matrix_ao73_capture.hpp"

int main(int argc, char* argv[]) {
    using namespace datapump;
    using namespace datapump::matrix;
    try {
        require_additive_carrier_phase();
        if ((argc == 2 || argc == 3) && std::string_view(argv[1]) == "--ao73-moving-if") {
            ao73_capture::run(argc == 3 ? std::string_view(argv[2]) : std::string_view("all"));
            std::cout << "AO-73 recorded dated IF controls passed.\n";
            return 0;
        }
        if (argc == 3 && (std::string_view(argv[1]) == "--ao73-af-cut" ||
                          std::string_view(argv[1]) == "--ao73-auto-af-cut")) {
            ao73_capture::run_af_cut(argv[2],std::string_view(argv[1]) == "--ao73-auto-af-cut");
            std::cout << "AO-73 recorded audio cutoff passed.\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--scheduled-start") {
            require_scheduled_transmit_window();
            require_scheduled_preparation();
            require_prepared_sparse_opening();
            require_playback_interlock();
            std::cout<<"Matrix scheduled preparation, opening and cancellation passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--satellite-if-contrast") {
            satellite_if_contrast();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--satellite-if-ao7a") {
            require_satellite_if_ao7a();
            std::cout << "AO-7 A long IF word and physical closure passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--so50-activation") {
            require_so50_sparse_activation();
            std::cout << "SO-50 sparse activation and scheduled PCM passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--so131-transmit-band") {
            require_so131_command_band();
            std::cout << "SO-131 full command band and Doppler preflight passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--so50-long-if") {
            // Original and deep sparse calendars retain their existing IF limits.
            require_so50_sparse_if(147.456,-3187.5,26.5);
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--so50-brief-if") {
            require_so50_sparse_if(12.288,5000.,29.7);
            require_so50_sparse_if(12.288,-3187.5,32.52);
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--so50-standard-if") {
            // 30.66 dB-Hz is four dB above the 24.576 s link requirement,
            // including the 6.5 dB half-grid projection allowance.
            require_so50_sparse_if(24.576,-3187.5,30.66,true);
            require_so50_sparse_if(24.576,-3187.5,30.66,false,false);
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--satellite-if") {
            require_satellite_if();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--average-power") {
            require_short_page_launch();
            require_scheduled_audio_translation();
            require_scheduled_audio_translation(true);
            require_scheduled_adaptive_transitions();
            require_average_power_courtesy();
            require_live_average_power();
            require_playback_interlock();
            require_so131_command_band();
            std::cout << "Matrix satellite courtesy PCM passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--capture-observer") {
            require_passive_capture_observer();
            require_calibrated_capture();
            std::cout << "Matrix passive capture observer passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--hf-fsk-spectrum") {
            require_hf_fsk_spectrum();
            std::cout << "Matrix HF FSK emitted spectrum and chunk transitions passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--noise") {
            require_noise_playback();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--private-long") {
            require_private_streamed_playback();
            require_private_streamed_utc_reservation();
            require_interleaved_stream_reservation();
            std::cout << "Matrix private streamed playback passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--helper-audio") {
            require_carrier_audio();
            std::cout << "Matrix Helper carrier PCM passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--capture-timing") {
            require_capture_timing_continuity();
            std::cout << "Matrix capture timing revisions and hard continuity breaks passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--utc-capture") {
            require_utc_capture();
            std::cout << "Dated capture and physical gap isolation passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--interrupted-satellite-data") {
            require_satellite_pass_boundary();
            require_interrupted_satellite_data();
            std::cout << "Matrix interrupted satellite DATA passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--live-satellite-tuning") {
            require_live_satellite_tuning();
            require_satellite_calendar_capture(false);
            require_satellite_calendar_capture(true);
            std::cout << "Matrix dated satellite tuning and generation isolation passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--live-pilot") {
            require_live_pilot_tuning();
            std::cout << "Matrix live pilot tuning passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--coded-audio") {
            require_extended_calibrated_transmit();
            std::cout << "Matrix coded MFSK calibrated PCM passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--quiet-presets") {
            require_quiet_preset_audio();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--wide-long") {
            require_wide_long_audio_capture();
            std::cout << "Matrix wide long audio round-trip and physical quiet completion passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--wide-if") {
            require_wide_if_conversion();
            require_wide_long_audio_capture(LongAudioCapture::wide_if, -3000.);
            require_wide_long_audio_capture(LongAudioCapture::wide_if, 3000.);
            std::cout << "Matrix wide IF recovered both signed RF edges and scored physical quiet.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--eme-wide") {
            require_wide_long_audio_capture(LongAudioCapture::wide_eme, -5750.);
            require_wide_long_audio_capture(LongAudioCapture::wide_eme, 5750.);
            std::cout << "Matrix wide EME recovered both signed RF edges through 48 kHz PCM and scored physical quiet.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--eme-train") {
            require_eme_train_playback(false);
            require_eme_train_playback(true);
            std::cout << "Matrix EME train PCM, UTC openings, progress and quiet-slot scope passed.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--uhf-audio") {
            require_wide_long_audio_capture(LongAudioCapture::uhf, -449.);
            require_wide_long_audio_capture(LongAudioCapture::uhf, 449.);
            std::cout << "Matrix UHF recovered both signed RF edges through ordinary PCM and scored physical quiet.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--vhf-cb-audio") {
            require_wide_long_audio_capture(LongAudioCapture::vhf_cb, -5750.);
            require_wide_long_audio_capture(LongAudioCapture::vhf_cb, 5750.);
            std::cout << "Matrix VHF CB recovered both signed RF edges through 44.1 kHz capture and scored physical quiet.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--vhf-aurora-audio") {
            require_wide_long_audio_capture(LongAudioCapture::vhf_cb_aurora, -5750.);
            require_wide_long_audio_capture(LongAudioCapture::vhf_cb_aurora, 5750.);
            std::cout << "Matrix VHF CB Aurora Worst waveform recovered both RF edges through 44.1 kHz PCM and scored physical quiet.\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--sub9-audio") {
            require_sub9_audio();
            std::cout << "Matrix Sub9 bounded PCM transmit and fractional capture passed.\n";
            return 0;
        }
        if (argc != 1) throw std::invalid_argument(
            "Usage: test_matrix_audio [--scheduled-start|--capture-timing|--utc-capture|--live-satellite-tuning|--interrupted-satellite-data|"
            "--hf-fsk-spectrum|--coded-audio|--wide-long|--wide-if|--eme-wide|--eme-train|--uhf-audio|--vhf-cb-audio|"
            "--vhf-aurora-audio|--sub9-audio|--satellite-if|--so50-activation|--so50-long-if|--so50-brief-if|--noise|"
            "--ao73-moving-if [all|fixed|stepped|late-ack|wrong-utc]|--ao73-af-cut FILE|--ao73-auto-af-cut FILE]");
        require_hf_fsk_spectrum();
        require_passive_capture_observer();
        require_calibrated_capture();
        require_capture_timing_continuity();
        require_capture_overflow_report();
        require_wide_if_conversion();
        require_wide_long_audio_capture(LongAudioCapture::uhf, -449.);
        require_wide_long_audio_capture(LongAudioCapture::vhf_cb, 5750.);
        require_wide_long_audio_capture(LongAudioCapture::vhf_cb_aurora, -5750.);
        transmitted.clear();
        Profile profile;
        profile.copies = 1;
        profile.nominal_shift_hz = 10;
        const auto key = Crypto::amateur();
        constexpr std::uint16_t first_word = 0x02a5;
        constexpr std::uint16_t second_word = 0x0319;
        transmit(profile, key, 0, first_word, "fixture", 0.22f);
        transmit(profile, key, 3, second_word, "fixture", 0.22f);
        captured = make_capture();
        playback_peak = 0;
        transmit(profile, key, 0, first_word, "fixture", .7f);
        const auto unity_peak = playback_peak;
        playback_peak = 0;
        transmit(profile, key, 0, first_word, "fixture", .7f, {}, {}, {}, {}, .3);
        require_playback_gain(unity_peak, .3);

        Search search;
        if (search.quiet_slots != default_quiet_slots || default_quiet_slots != 1)
            throw std::runtime_error("Matrix audio receiver did not use the one-slot default");
        search.first_ordinal = 0;
        search.ordinal_count = 4;
        search.carrier_radius_hz = 1.5625f;
        search.compute = Compute::cpu;
        search.keep_detector = false;
        search.spread = false;
        std::vector<std::uint16_t> words;
        std::vector<std::uint64_t> ordinals;
        unsigned closures = 0;
        bool checked_independent_observation = false;
        std::atomic<std::uint64_t> observed_samples{0};
        std::atomic<bool> observation_ordered{true};
        Update update = [&](SessionUpdate result) {
            if (!(result.live_capture_queue_load >= 0. && result.live_capture_queue_load <= 1.))
                throw std::runtime_error("Matrix reported a live capture queue load outside its bounds");
            processed_iq_samples.store(result.processing.received, std::memory_order_relaxed);
            if (!checked_independent_observation && result.processing.received >= sample_rate / 4) {
                // Hold the scorer on its first progress report. Capture must
                // keep publishing full cells while this receiver is held.
                const auto target = result.processing.received + 2 * cell_samples;
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
                while (observed_samples.load() < target && std::chrono::steady_clock::now() < deadline)
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                if (observed_samples.load() < target)
                    throw std::runtime_error("Matrix capture observations stalled behind the receiver");
                checked_independent_observation = true;
            }
            for (const auto& receipt : result.receipts) {
                if (receipt.decision == Decision::data && receipt.payload) {
                    words.push_back(*receipt.payload);
                    ordinals.push_back(receipt.ordinal);
                }
                if (receipt.decision == Decision::complete) ++closures;
            }
        };
        listen(profile, key, search, "fixture", update, {}, {}, [&](CaptureRow row) {
            if (row.gap_before || row.first_sample != observed_samples.load())
                observation_ordered.store(false);
            observed_samples.store(row.first_sample + row.iq.size());
        });
        if (!checked_independent_observation || !observation_ordered.load())
            throw std::runtime_error("Matrix capture observations did not preserve the receiver sample timeline");
        if (words != std::vector<std::uint16_t>{first_word, second_word})
            throw std::runtime_error("audio round-trip did not recover the two expected words");
        if (ordinals != std::vector<std::uint64_t>{0, 3})
            throw std::runtime_error("receiver did not resume at the next unspent public ordinal");
        if (closures != 2)
            throw std::runtime_error("receiver did not close both episodes after scored quiet blocks");
        require_utc_capture();
        require_live_pilot_tuning();
        require_live_satellite_tuning();
        require_satellite_calendar_capture(false);
        require_satellite_calendar_capture(true);

        const std::array message_words{first_word, second_word};
        const auto before_message_tx = playback_calls.load();
        std::vector<CaptureRow> tx_rows;
        std::vector<ScopeTone> tx_tones;
        std::vector<std::pair<std::uint64_t, std::uint64_t>> tx_progress;
        const PlaybackProgress observe_progress = [&](std::uint64_t supplied, std::uint64_t total) {
            tx_progress.emplace_back(supplied, total);
        };
        const Observe observe_tx = [&](CaptureRow row) {
            monitored_iq_samples.store(row.first_sample + row.sample_count);
            tx_rows.push_back(std::move(row));
        };
        const ObserveTone observe_tone = [&](ScopeTone tone) { tx_tones.push_back(std::move(tone)); };
        monitored_iq_samples.store(0);
        transmit(profile, key, 0, message_words, "monitored-fixture", 0.22f, {}, observe_tx, observe_tone, observe_progress);
        const auto first_pcm = modulate_audio(profile, make_schedule(profile, key, 0), first_word, 0.22f);
        const auto first_train_pcm = modulate_audio(profile, make_schedule(profile, key, 0), first_word, .22f, 0,
            expected_train_neighbors(profile, key, message_words, 0));
        const auto second_pcm = modulate_audio(profile, make_schedule(profile, key, 1), second_word, 0.22f,
            profile.audio_samples(profile.word_offset(0, 1)), expected_train_neighbors(profile, key, message_words, 1));
        const auto& episode = transmitted.back();
        const auto same_waveform = [](float reference,float actual) {return std::abs(reference-actual)<1e-6f;};
        if (playback_calls.load() != before_message_tx + 1 || episode.size() != first_pcm.size() + second_pcm.size() ||
            !std::equal(first_train_pcm.begin(), first_train_pcm.end(), episode.begin(),same_waveform) ||
            !std::equal(second_pcm.begin(), second_pcm.end(), episode.begin() + first_pcm.size(),same_waveform))
            throw std::runtime_error("Matrix message TX did not play consecutive ordinal waveforms in one uninterrupted session");
        require_full_tx_monitor(tx_rows, episode.size());
        require_tx_progress(tx_progress, episode.size());
        const auto require_tone = [&](std::size_t word, std::size_t tone) {
            const auto schedule = make_schedule(profile, key, word);
            const auto expected = schedule.tones[tone].position[message_words[word] ^ schedule.word_mask];
            const auto& spectrum = tx_rows[word * profile.tone_count() + tone].power_db;
            if (std::size_t(std::max_element(spectrum.begin(), spectrum.end()) - spectrum.begin()) != expected)
                throw std::runtime_error("Matrix TX scope did not show the emitted word and ordinal tone");
        };
        require_tone(0, profile.tone_count() - 1);
        require_tone(1, 0);
        require_tone(1, profile.tone_count() - 1);
        if (tx_tones.size() != message_words.size() * profile.tone_count())
            throw std::runtime_error("Matrix TX tone projection lost an emitted word or tone");
        constexpr std::array<Sample, 4> phase{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
        for (std::size_t word = 0; word < message_words.size(); ++word) {
            const auto schedule = make_schedule(profile, key, word);
            const auto word_start = word * profile.block_samples();
            // Playback and observation retain the same continuous center carrier.
            const auto carrier = Sample(.22f, 0.f);
            for (std::size_t slot = 0; slot < profile.tone_count(); ++slot) {
                const auto& tone = tx_tones[word * profile.tone_count() + slot];
                const auto& scheduled = schedule.tones[slot];
                const auto start = word_start + profile.tone_offset(slot);
                if (tone.slot != slot || tone.position != scheduled.position[message_words[word] ^ schedule.word_mask] ||
                    tone.first_sample != start || tone.end_sample != start + profile.tone_samples() ||
                    !(tone.coherence > .97f) || std::abs(tone.iq[3] - carrier * phase[scheduled.phase_quarters]) > .035f)
                    throw std::runtime_error("Matrix TX tone projection changed the emitted timing, phase or payload");
                const auto expected = std::polar(1.f, tone.expected_phase);
                const auto corrected = std::polar(1.f, tone.phase_correction) * tone.iq[3];
                if (!tone.phase_alignment_verified || std::abs(expected - phase[scheduled.phase_quarters]) > .001f ||
                    std::abs(corrected - .22f * expected) > .035f)
                    throw std::runtime_error("Matrix TX scope retained the word-local carrier in the keyed display frame");
                if (tone.if_timebase.spacing_samples != profile.spacing_interval_samples() ||
                    tone.if_timebase.frequency_hz() != 12.5 || tone.if_sample_stride != 16 ||
                    tone.if_samples.size() != profile.tone_samples() / 16)
                    throw std::runtime_error("Matrix TX scope did not retain samples at the expected physical intervals");
                constexpr auto period = cell_samples / 2;
                for (auto bin = tone.if_samples.size() / 4; bin < 3 * tone.if_samples.size() / 4; ++bin) {
                    const auto center = static_cast<double>(tone.first_sample % period) + tone.if_sample_offset(bin);
                    const auto if_phase = static_cast<float>(2 * std::numbers::pi * center / period);
                    const auto waveform = std::polar(.22f, if_phase) * expected;
                    const auto measured = std::polar(1.f, tone.phase_correction) * tone.if_samples[bin];
                    if (std::abs(measured - waveform) > .035f)
                        throw std::runtime_error("Matrix TX scope did not preserve the waveform in the common-IF keyed frame");
                }
            }
        }

        bool observer_failed = false;
        transmit(profile, key, 0, first_word, "fixture", 0.22f, {}, [&](CaptureRow) {
            observer_failed = true;
            throw std::runtime_error("fixture observer failure");
        });
        if (!observer_failed || transmitted.back().size() != first_pcm.size() ||
            !std::equal(first_pcm.begin(), first_pcm.end(), transmitted.back().begin(), same_waveform))
            throw std::runtime_error("Matrix TX observation failure changed playback");

        tx_rows.clear();
        tx_tones.clear();
        bool observer_stalled_playback = false;
        transmit(profile, key, 0, first_word, "held-monitor-fixture", 0.22f, {}, [&](CaptureRow row) {
            if (!held_tx_observer_entered.exchange(true)) {
                // Leave the observer blocked until the producer has supplied
                // a complete word, forcing the bounded diagnostic queue to drop old PCM.
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
                while (!held_tx_rendered.load() && std::chrono::steady_clock::now() < deadline)
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                observer_stalled_playback = !held_tx_rendered.load();
            }
            tx_rows.push_back(std::move(row));
        }, observe_tone);
        if (observer_stalled_playback || transmitted.back().size() != first_pcm.size() ||
            !std::equal(first_pcm.begin(), first_pcm.end(), transmitted.back().begin(), same_waveform))
            throw std::runtime_error("Matrix TX scope backpressure stalled or changed playback");
        const auto gap = std::find_if(tx_rows.begin(), tx_rows.end(), [](const auto& row) {return row.gap_before;});
        if (gap == tx_rows.end() || gap == tx_rows.begin() || gap->first_sample % cell_samples ||
            gap->first_sample <= (gap - 1)->first_sample + (gap - 1)->sample_count ||
            tx_rows.back().first_sample + tx_rows.back().sample_count != profile.block_samples())
            throw std::runtime_error("Matrix TX scope failed to report its dropped PCM interval on the original timeline");
        const auto gap_begin = (gap - 1)->first_sample + (gap - 1)->sample_count;
        if (tx_tones.empty() || tx_tones.front().first_sample != 0 ||
            tx_tones.back().end_sample != profile.block_samples() ||
            std::ranges::any_of(tx_tones, [&](const auto& tone) {
                return tone.end_sample > gap_begin && tone.first_sample < gap->first_sample;
            }))
            throw std::runtime_error("Matrix TX tone projection crossed a dropped PCM interval");

        const auto previous_captures = captures_started.load();
        capture_passband = 2000;
        bool rejected = false;
        try {
            listen(profile, key, search, "fixture", {});
        } catch (const Error&) {
            rejected = true;
        }
        capture_passband = 4000;
        if (!rejected || captures_started.load() != previous_captures + 1)
            throw std::runtime_error("unsupported negotiated Matrix passband was accepted");

        const auto previous_playbacks = playback_calls.load();
        RadioDriveReport insufficient;
        bool headroom_rejected = false;
        try {
            transmit(profile, key, 0, first_word, "fixture",
                     RadioPower{.fsk_watts = 0.001, .cover_watts = 0,
                                .calibrated_pep_watts = 1.e-7},
                     insufficient);
        } catch (const Error&) {
            headroom_rejected = true;
        }
        if (!headroom_rejected || insufficient.supported ||
            insufficient.reconstructed_pep_watts <= insufficient.calibrated_pep_watts ||
            playback_calls.load() != previous_playbacks)
            throw std::runtime_error("Matrix radio transmit failed to reject insufficient calibrated headroom");

        RadioDriveReport unsupported_cover;
        bool cover_rejected = false;
        try {
            transmit(profile, key, 0, first_word, "fixture",
                     RadioPower{.fsk_watts = 0.001, .cover_watts = 0.017,
                                .calibrated_pep_watts = 100},
                     unsupported_cover);
        } catch (const Error&) {
            cover_rejected = true;
        }
        if (!cover_rejected || unsupported_cover.supported ||
            unsupported_cover.status.empty() || playback_calls.load() != previous_playbacks)
            throw std::runtime_error("Matrix radio transmit did not report unsupported cover ratio");

        RadioDriveReport calibrated;
        playback_peak = 0;
        transmit(profile, key, 0, first_word, "fixture", RadioPower{}, calibrated);
        if (!calibrated.supported || calibrated.reconstructed_pep_watts <= 0 ||
            calibrated.sampled_peak_watts <= 0 || calibrated.composite_mean_watts <= 0 ||
            calibrated.full_scale_peak_fraction <= 0 ||
            calibrated.full_scale_peak_fraction > 1 ||
            std::ranges::any_of(transmitted.back(), [](float sample) { return std::abs(sample) > 1.f; }) ||
            playback_calls.load() != previous_playbacks + 1)
            throw std::runtime_error("calibrated Matrix radio transmit did not report or respect its drive");

        const auto calibrated_peak = playback_peak;
        playback_peak = 0;
        RadioDriveReport attenuated;
        transmit(profile, key, 0, first_word, "fixture", RadioPower{}, attenuated, {}, {}, {}, {}, .3);
        require_playback_gain(calibrated_peak, .3);
        if (!attenuated.supported || attenuated.reconstructed_pep_watts != calibrated.reconstructed_pep_watts)
            throw std::runtime_error("Matrix TX volume changed the nominal radio estimate");

        RadioPower near_limit;
        near_limit.calibrated_pep_watts = 2 * calibrated.reconstructed_pep_watts;
        RadioDriveReport boosted;
        bool tx_volume_rejected = false;
        const auto before_boost = playback_calls.load();
        try {
            transmit(profile, key, 0, first_word, "fixture", near_limit, boosted, {}, {}, {}, {}, 1.75);
        } catch (const Error&) {
            tx_volume_rejected = boosted.status.find("TX Volume") != std::string::npos;
        }
        if (!tx_volume_rejected || boosted.supported || playback_calls.load() != before_boost)
            throw std::runtime_error("Matrix opened audio when the selected TX volume exceeded calibrated headroom");

        Profile guarded;
        guarded.position_pool = PositionPool::hf_guarded_128;
        RadioPower guarded_power;
        guarded_power.cover_watts = .0005;
        guarded_power.helper.emplace();
        guarded_power.helper->tail_seconds = .4;
        RadioDriveReport guarded_report;
        tx_rows.clear();
        tx_tones.clear();
        tx_progress.clear();
        monitored_iq_samples.store(0);
        transmit(guarded, key, 0, first_word, "monitored-fixture", guarded_power, guarded_report, {},
                 observe_tx, observe_tone, observe_progress);
        require_full_tx_monitor(tx_rows, transmitted.back().size());
        require_tx_progress(tx_progress, transmitted.back().size());
        if (tx_rows.back().sample_count == cell_samples)
            throw std::runtime_error("Matrix TX scope did not exercise its final partial Helper cell");
        const auto helper_lead = guarded_power.helper->lead_samples();
        if (tx_tones.size() != guarded.tone_count() || tx_tones.front().first_sample != helper_lead ||
            tx_tones.back().end_sample != helper_lead + guarded.block_samples())
            throw std::runtime_error("Matrix calibrated TX tone intervals include Helper lead or tail outside DATA");
        if (!guarded_report.supported || !guarded_report.helper_mean_watts ||
            *guarded_report.helper_mean_watts <= guarded_power.fsk_watts || !guarded_report.helper_stray_db ||
            *guarded_report.helper_stray_db > guarded_power.helper_stray_limit_db)
            throw std::runtime_error("calibrated Matrix Helper did not respect the modeled protected band");

        const auto before_excess_stray = playback_calls.load();
        guarded_power.helper_stray_limit_db = -180;
        RadioDriveReport excess_stray;
        bool stray_rejected = false;
        try {
            transmit(guarded, key, 0, first_word, "fixture", guarded_power, excess_stray);
        } catch (const Error&) {
            stray_rejected = true;
        }
        if (!stray_rejected || !excess_stray.helper_stray_db || excess_stray.supported ||
            playback_calls.load() != before_excess_stray)
            throw std::runtime_error("Matrix opened playback before rejecting excess Helper stray power");

        // The fixture records the presentation commitment and independently
        // recovers the key address from the resulting DATA start.
        if (!playback_epochs.empty()) throw std::runtime_error("Matrix ordinal transmission scheduled UTC playback");
        Profile utc = profile;
        utc.hopping = true;
        utc.address_mode = AddressMode::utc;
        constexpr auto ignored_ordinal = std::numeric_limits<std::uint64_t>::max();
        transmit(utc, key, ignored_ordinal, message_words, "fixture", .22f);
        if (playback_epochs.size() != 1)
            throw std::runtime_error("Matrix UTC transmission did not commit one audio presentation time");
        const auto utc_start = scheduled_data_time(utc);
        const auto& utc_pcm = transmitted.back();
        const auto word_pcm_length = utc.block_samples() * (audio_rate / sample_rate);
        if (utc_pcm.size() != word_pcm_length * message_words.size())
            throw std::runtime_error("Matrix UTC transmission added or lost PCM frames");
        for (std::size_t word = 0; word < message_words.size(); ++word) {
            const auto schedule = expected_utc_schedule(utc, key, utc_start, word);
            const auto keyed_pcm = modulate_audio(utc, schedule, message_words[word], .22f, word * word_pcm_length,
                expected_train_neighbors(utc, key, message_words, word, 0, utc_start));
            if (!std::equal(keyed_pcm.begin(), keyed_pcm.end(), utc_pcm.begin() + word * word_pcm_length,
                            same_waveform))
                throw std::runtime_error("Matrix UTC waveform or payload was keyed to a different schedule than playback");
        }

        guarded.address_mode = AddressMode::utc;
        guarded_power.helper_stray_limit_db = -30;
        guarded_power.cover_watts = 0;
        tx_rows.clear();
        tx_tones.clear();
        tx_progress.clear();
        monitored_iq_samples.store(0);
        const auto before_utc_helper = playback_epochs.size();
        transmit(guarded, key, ignored_ordinal, message_words, "monitored-fixture", guarded_power,
                 guarded_report, {}, observe_tx, observe_tone, observe_progress);
        if (playback_epochs.size() != before_utc_helper + 1 || !guarded_report.supported)
            throw std::runtime_error("Matrix UTC Helper did not commit to valid calibrated playback");
        const auto guarded_start = scheduled_data_time(guarded, helper_lead);
        require_full_tx_monitor(tx_rows, transmitted.back().size());
        require_tx_progress(tx_progress, transmitted.back().size());
        if (tx_tones.size() != message_words.size() * guarded.tone_count())
            throw std::runtime_error("Matrix UTC Helper transmission did not expose the emitted DATA tones");
        for (std::size_t word = 0; word < message_words.size(); ++word) {
            const auto schedule = expected_utc_schedule(guarded, key, guarded_start, word);
            for (std::size_t slot = 0; slot < guarded.tone_count(); ++slot) {
                const auto& projected = tx_tones[word * guarded.tone_count() + slot];
                const auto& intended = schedule.tones[slot];
                const auto position = intended.position[message_words[word] ^ schedule.word_mask];
                const auto start = helper_lead + word * guarded.block_samples() + guarded.tone_offset(slot);
                const auto& spectrum = tx_rows[start / cell_samples].power_db;
                const auto data_band = std::span(spectrum).subspan(guarded.position_begin(), guarded.position_count());
                const auto emitted_position = guarded.position_begin() +
                    (std::ranges::max_element(data_band) - data_band.begin());
                if (projected.position != position || projected.first_sample != start || emitted_position != position)
                    throw std::runtime_error("Matrix UTC Helper DATA disagrees with scheduled PCM at word " +
                        std::to_string(word) + ", tone " + std::to_string(slot) + ", expected bin " +
                        std::to_string(position) + ", scope bin " + std::to_string(projected.position) +
                        ", measured bin " + std::to_string(emitted_position));
            }
        }

        const auto before_utc_refusal = transmitted.size();
        reject_utc_playback = true;
        bool utc_rejected = false;
        ++utc.epoch;
        try {
            transmit(utc, key, ignored_ordinal, first_word, "fixture", .22f);
        } catch (const Error& error) {
            utc_rejected = std::string_view(error.what()) == "fixture UTC playback rejected";
        }
        reject_utc_playback = false;
        if (!utc_rejected || before_utc_refusal != transmitted.size())
            throw std::runtime_error("Matrix emitted PCM after UTC presentation was rejected");

        Profile clock_fixture = profile;
        clock_fixture.address_mode = AddressMode::utc;
        // Move this commitment far ahead without waiting for a real clock
        // step. The next call sees an earlier eligible tick in the same domain.
        playback_schedule_lead = 60;
        transmit(clock_fixture, key, ignored_ordinal, message_words, "fixture", .22f);
        const auto occupied_start = scheduled_data_time(clock_fixture);
        playback_schedule_lead = .5;
        const auto before_rollback = transmitted.size();
        const auto before_rollback_epochs = playback_epochs.size();
        bool rollback_rejected = false;
        try {
            transmit(clock_fixture, Crypto::amateur(), 0, first_word, "fixture", .22f);
        } catch (const Error& error) {
            rollback_rejected = std::string_view(error.what()).starts_with("Matrix UTC DATA time is already reserved");
        }
        if (!rollback_rejected || transmitted.size() != before_rollback || playback_epochs.size() != before_rollback_epochs)
            throw std::runtime_error("Matrix emitted PCM using a previously reserved UTC clock range");
        auto equivalent = clock_fixture;
        equivalent.nominal_shift_hz = 0; // 1550 Hz and 1560 Hz share the same 25 Hz channel.
        bool alias_rejected = false;
        try {
            transmit(equivalent, key, 0, first_word, "fixture", .22f);
        } catch (const Error& error) {
            alias_rejected = std::string_view(error.what()).starts_with("Matrix UTC DATA time is already reserved");
        }
        if (!alias_rejected || transmitted.size() != before_rollback || playback_epochs.size() != before_rollback_epochs)
            throw std::runtime_error("Matrix same-channel retuning bypassed the UTC clock rollback guard");
        const auto independent_key = Crypto::from_independent_roots(std::array<std::uint8_t, 64>{1},
                                                                  std::array<std::uint8_t, 64>{2});
        transmit(clock_fixture, independent_key, 0, first_word, "fixture", .22f);
        if (transmitted.size() != before_rollback + 1 || playback_epochs.size() != before_rollback_epochs + 1 ||
            scheduled_data_time(clock_fixture) >= occupied_start)
            throw std::runtime_error("Matrix UTC reservation incorrectly restricted an independently keyed transmission");
        auto adjacent = clock_fixture;
        adjacent.rf_shift_hz = 25.;
        transmit(adjacent, key, 0, first_word, "fixture", .22f);
        auto different_code = clock_fixture;
        different_code.fec_channel = 10;
        transmit(different_code, key, 0, first_word, "fixture", .22f);
        if (transmitted.size() != before_rollback + 3 || playback_epochs.size() != before_rollback_epochs + 3)
            throw std::runtime_error("Matrix UTC reservation conflated independent FDMA or FEC channels");

        // Changing RF cannot authorize a fresh use of a satellite slot,
        // even on AO-7's other transponder. Context and FEC remain distinct.
        auto relay = clock_fixture;
        relay.satellite_channel = SatelliteChannel::console(7530);
        relay.rf_shift_hz = 145'887'000.;
        playback_schedule_lead = 60;
        transmit(relay, key, 0, first_word, "fixture", .22f);
        playback_schedule_lead = .5;
        relay.rf_shift_hz = 432'135'000.;
        bool relay_rejected = false;
        try {
            transmit(relay, key, 0, first_word, "fixture", .22f);
        } catch (const Error& error) {
            relay_rejected = std::string_view(error.what()).starts_with("Matrix UTC DATA time is already reserved");
        }
        if (!relay_rejected || playback_epochs.size() != before_rollback_epochs + 4)
            throw std::runtime_error("Matrix allowed UTC address reuse after changing AO-7 transponders");
        relay.satellite_channel = SatelliteChannel::scheduled(7530);
        transmit(relay, key, 0, first_word, "fixture", .22f);
        relay.fec_channel = 1;
        transmit(relay, key, 0, first_word, "fixture", .22f);
        if (transmitted.size() != before_rollback + 6 || playback_epochs.size() != before_rollback_epochs + 6)
            throw std::runtime_error("Matrix conflated independent satellite reservations");

        require_fast_utc_audio();
        require_private_streamed_playback();
        require_private_streamed_utc_reservation();
        require_interleaved_stream_reservation();
        require_quiet_preset_audio();
        require_eme_train_playback(false);
        require_eme_train_playback(true);
        require_utc_same_bucket_restart();
        require_compact_utc_skipped_key();
        require_extended_calibrated_transmit();
        require_playback_fhss_diagnostic();
        require_packed_fhss_diagnostic();
        require_packed_utc_playback_substeps();
        require_fhss_adjacent_data();
        require_fhss_continuous_audio_center();
        require_fhss_audio();
        require_carrier_audio();
        require_noise_playback();
        require_average_power_courtesy();
        require_live_average_power();
        require_playback_interlock();
        require_so131_command_band();
        require_scheduled_transmit_window();
        require_scheduled_preparation();
        require_prepared_sparse_opening();
        require_short_page_launch();
        require_scheduled_audio_translation();
        require_scheduled_audio_translation(true);
        require_scheduled_adaptive_transitions();
        std::cout << "Matrix audio round-trip and RX passband admission passed on fixture provider.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Matrix audio fixture failed: " << error.what() << '\n';
        return 1;
    }
}
