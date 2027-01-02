#include "datapump/matrix/session.hpp"
#include "datapump/matrix/auxiliary_monitor.hpp"

#include "matrix/cover.hpp"
#include "matrix/capture_dating.hpp"
#include "../dsp_cancelled.hpp"
#include "matrix/interference.hpp"
#include "datapump/matrix/fm.hpp"
#include "matrix/fm_exciter.hpp"
#include "matrix/so131_exciter.hpp"
#include "matrix/satellite_if.hpp"
#include "datapump/audio.hpp"
#include "datapump/station_clock.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/execution.hpp"
#include "datapump/helper_carrier.hpp"
#include "datapump/matrix/helper.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/workspace.hpp"
#include "datapump/resampler.hpp"
#include "datapump/types.hpp"
#include "message_train.hpp"
#include "observation.hpp"
#include "pilot_tuner.hpp"
#include "playback_tuning.hpp"
#include "power_envelope.hpp"
#include "search_fft.hpp"
#include "tone_observation.hpp"
#include "tone_transition.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <complex>
#include <deque>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <numbers>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace datapump::matrix {

std::optional<PlaybackFhssPosition> playback_fhss_position(const Profile& profile,
        const PlaybackFhssSchedule& schedule, std::span<const std::uint16_t> payloads,
        std::uint64_t supplied_frame) {
    if (!profile.fhss.enabled() || supplied_frame < schedule.first_frame) return {};
    const auto relative = supplied_frame - schedule.first_frame;
    if (relative < schedule.leading_frames) return {};
    const auto frame = relative - schedule.leading_frames;
    const auto dwell = profile.dwell_samples();
    if (!dwell) return {};
    const auto word64 = profile.word_index(schedule.ordinal, detail::iq_sample_at_pcm_frame(profile, frame));
    if (word64 > std::numeric_limits<std::size_t>::max()) return {};
    const auto word = static_cast<std::size_t>(word64);
    if (word64 > (std::numeric_limits<std::uint64_t>::max() - schedule.ordinal) / profile.address_step()) return {};
    const auto ordinal = schedule.ordinal + word64 * profile.address_step();
    if ((schedule.words && word >= schedule.words) ||
        (!payloads.empty() && (word >= payloads.size() || payloads[word] == quiet_transmit_slot))) return {};
    const auto word_start = detail::pcm_frame_at_iq(profile, profile.word_offset(schedule.ordinal, word));
    if (frame < word_start) return {};
    // The tuner holds its channel throughout the dwell, including muted
    // guards and padding. Packed words can share a physical dwell.
    const auto within = detail::iq_sample_at_pcm_frame(profile, frame - word_start);
    const auto hop = (profile.dwell_phase(ordinal) + within) / dwell;
    if (hop > std::numeric_limits<std::size_t>::max()) return {};
    return PlaybackFhssPosition{word, static_cast<std::size_t>(hop)};
}

double playback_fhss_shift(const Profile& profile, const Crypto& key, const PlaybackFhssSchedule& schedule,
                           PlaybackFhssPosition position) {
    auto address = schedule.ordinal;
    auto opening = schedule.utc_opening;
    if (position.word) {
        if (opening) {
            address = utc_transmit_word_address(profile, utc_opening_time(*opening, profile),
                                                position.word);
            opening.reset();
        } else {
            address += position.word * profile.address_step();
        }
    }
    return fhss_shifts(profile, key, address, opening, position.hop, 1).front();
}
namespace {
constexpr std::size_t queue_limit = 48;
constexpr std::uint32_t audio_sample_rate = 48000;
constexpr std::size_t max_packet_samples = audio_sample_rate / 20;
constexpr std::size_t queue_sample_limit = audio_sample_rate * 12 / 10;
constexpr double guarded_cover_transition_hz = 50;
constexpr double helper_output_guard_hz = 250;
constexpr std::size_t helper_live_sample_limit = std::size_t{1} << 20;
constexpr std::size_t max_transmit_words = 512;
// Calibrated DATA workspace is bounded independently of the stricter legacy
// Helper tape budget. At the default profile this admits all 512 TX words.
constexpr std::size_t calibrated_iq_sample_limit = std::size_t{1} << 23;

// Project the independently generated carrier at the physical PCM clock.
// Keeping the clock train-wide preserves carrier phase across DATA words.
class PlaybackCarrier {
    const Profile& profile_;
    std::optional<CarrierWaveform> waveform_;
    double center_;
public:
    PlaybackCarrier(const Profile& profile, const std::optional<CarrierSettings>& settings,
                    std::uint64_t ordinal, std::optional<std::uint64_t> samples, UtcTime opening, const Crypto& key)
        : profile_(profile), center_(profile.transmit_audio_center_hz()) {
        if (settings) waveform_.emplace(profile, *settings, ordinal, samples, opening, &key);
    }
    bool active() const { return waveform_.has_value(); }
    double peak() const { return waveform_ ? waveform_->peak_amplitude() : 0.; }
    double high_hz() const { return waveform_ ? waveform_->high_audio_hz() : 0.; }
    double sample(std::uint64_t frame) const {
        if (!waveform_) return 0.;
        const auto iq = waveform_->sample(static_cast<double>(frame) * profile_.iq_rate_hz() / audio_sample_rate);
        const auto phase = detail::audio_carrier_phase(center_, frame);
        return iq.real() * std::cos(phase) - iq.imag() * std::sin(phase);
    }
};

void validate_transmit_address(const Profile& profile, std::uint64_t ordinal, std::size_t word_count) {
    const auto step = profile.address_step();
    if (word_count - 1 > (std::numeric_limits<std::uint64_t>::max() - ordinal) / step)
        throw Error("Matrix transmission ordinal range overflows.");
}

void validate_transmit_words(const Profile& profile, std::span<const std::uint16_t> payloads,
                             unsigned inter_message_quiet_slots, bool allow_private) {
    const auto word_limit = allow_private ? (inter_message_quiet_slots ? private_train_limit : private_word_limit) : max_transmit_words;
    if (payloads.empty() || payloads.size() > word_limit)
        throw Error(allow_private ? "Matrix transmission exceeds the configured private word limit." :
                                    "Matrix transmission must contain between 1 and 512 words.");
    if (inter_message_quiet_slots) {
        detail::validate_message_train(profile, payloads, inter_message_quiet_slots, allow_private);
    } else {
        for (const auto payload : payloads)
            if (payload > 0x03ffU) throw Error("Matrix payload words must be 10-bit values.");
    }
    const auto block = profile.max_word_samples();
    if (!block || payloads.size() > std::numeric_limits<std::size_t>::max() / block)
        throw Error("Matrix transmission sample count overflows.");
    if (!profile.audio_samples_fit(block * payloads.size()))
        throw Error("Matrix audio transmission sample count overflows.");
}

struct StreamReservationOwner {
    std::size_t initial_words;
};

// A physical block can expose all the logical addresses in its group.
// A smooth boundary also uses the next DATA tone in the last samples of
// this block, even if playback is cancelled before the next callback. At
// a group edge stripe rotation can put a later lane on air first.
std::size_t streamed_reservation_words(const Profile& profile,
        std::span<const std::uint16_t> payloads, std::size_t word) {
    const auto group = detail::interleaved_group(profile, payloads, word);
    const auto end = group ? group->first + group->depth : word + 1;
    const bool glide = profile.smooth_tones() && payloads[word] != quiet_transmit_slot &&
        word + 1 < payloads.size() && payloads[word + 1] != quiet_transmit_slot;
    if (!glide || word + 1 < end) return end;
    const auto next = detail::interleaved_group(profile, payloads, end);
    if (!next) return end + 1;
    // Only the first round can contain the first physical placement.
    // Use the actual mapper for small, deep and rebalanced tail groups.
    for (unsigned lane = 0; lane < next->depth; ++lane)
        for (int visit = 0; visit < symbols; ++visit)
            if (!profile.mfsk_interleaved_tone(lane, visit, next->depth))
                return next->first + lane + 1;
    throw Error("Matrix interleaved group has no initial tone");
}

Bytes transmit_reservation_fingerprint(const Crypto& key) {
    constexpr std::string_view label = "DataPump Matrix in-process UTC transmit domain";
    return key.confidentiality_mac({reinterpret_cast<const std::uint8_t*>(label.data()), label.size()});
}

// A provider can throw after accepting a presentation commitment. Retain its
// physical opening and any shared-calendar keys even when playback fails.
void reserve_utc_transmit_address(const Profile& profile, const Bytes& fingerprint, std::size_t word_count,
                                  UtcTime data_start, UtcTime data_end,
                                  const std::shared_ptr<const StreamReservationOwner>& owner = {}, bool extend = false) {
    constexpr std::size_t context_limit = 64;
    auto domain = std::tuple{fingerprint, profile.epoch, profile.copies, profile.cells_per_tone,
        profile.channel_address(), profile.hopping, profile.position_pool, profile.waveform,
        profile.fhss.mode, profile.fhss.dwell_ms};
    struct Reservation {
        decltype(domain) identity;
        UtcTime opened;
        std::optional<std::uint64_t> last_word_address;
        UtcTime data_end;
        std::shared_ptr<const StreamReservationOwner> owner;
    };
    static execution::Mutex mutex;
    static std::vector<Reservation> reservations;
    // The stream addresses are profile-specific. Across evicted domains
    // compare actual presentation times, so the next profile's bucket
    // width cannot extend the restriction.
    static UtcTime forgotten_data_end{};
    // Standard mode's first word has its own key family. Compact openings
    // and suffix words share the same calendar and guard.
    const auto first_shared_word = profile.utc_uniform_calendar() ? 0u : 1u;
    std::optional<std::uint64_t> first_address, last_address;
    if (first_shared_word < word_count) {
        first_address = utc_transmit_word_address(profile, data_start, first_shared_word);
        last_address = utc_transmit_word_address(profile, data_start, word_count - 1);
    }
    std::lock_guard lock(mutex);
    const auto found = std::ranges::find(reservations, domain, &Reservation::identity);
    if (extend) {
        // A newer operation may have claimed this domain or evicted its
        // reservation. Never let an old stream extend a replacement's guard.
        if (!owner || found == reservations.end() || found->owner != owner || found->opened != data_start)
            throw Error("Matrix UTC DATA reservation was replaced during playback.");
        found->last_word_address = std::max(found->last_word_address, last_address);
        found->data_end = std::max(found->data_end, data_end);
        return;
    }
    const bool collides = found == reservations.end() ? data_start < forgotten_data_end :
        data_start <= found->opened ||
            (first_address && found->last_word_address && *first_address <= *found->last_word_address);
    if (collides)
        throw Error("Matrix UTC DATA time is already reserved. Check the system clock or wait for the preceding transmission to finish.");
    if (found != reservations.end()) {
        found->opened = data_start;
        found->last_word_address = std::max(found->last_word_address, last_address);
        found->data_end = std::max(found->data_end, data_end);
        found->owner = owner;
        return;
    }
    if (reservations.size() < context_limit) {
        reservations.push_back({std::move(domain), data_start, last_address, data_end, owner});
        return;
    }
    const auto oldest = std::ranges::min_element(reservations, {}, &Reservation::data_end);
    forgotten_data_end = std::max(forgotten_data_end, oldest->data_end);
    *oldest = {std::move(domain), data_start, last_address, data_end, owner};
}

// The provider's lead starts at the first PCM frame. DATA starts on its
// profile's UTC opening grid after any Helper lead. Its physical time
// supplies the key address for each contiguous word.
UtcTime transmit_window_end(const Profile& profile, UtcTime data_start, std::uint64_t address,
                            std::size_t words, unsigned quiet, std::size_t helper_tail) {
    using namespace std::chrono;
    if ((quiet && !valid_quiet_slots(quiet)) || words > std::numeric_limits<std::size_t>::max() - quiet)
        throw Error("Invalid Matrix scheduled quiet interval.");
    const auto samples = profile.word_offset(address, words + quiet);
    const auto period = profile.iq_sample_period_ns();
    if (data_start < UtcTime{} || !period)
        throw Error("Invalid Matrix scheduled UTC opening.");
    const auto available = static_cast<std::uint64_t>((UtcTime::max() - data_start).count() / period);
    if (samples > available || helper_tail > available - samples)
        throw Error("Matrix scheduled transmission exceeds the UTC address range.");
    return data_start + nanoseconds(static_cast<nanoseconds::rep>(samples + helper_tail) * period);
}

void check_transmit_window(const TransmitWindow& window, const Profile& profile, UtcTime first_pcm,
                           UtcTime data_start, std::uint64_t address, std::size_t words, std::size_t tail) {
    if (window.earliest < UtcTime{} || window.latest_end <= window.earliest ||
        first_pcm < window.earliest || first_pcm > data_start ||
        transmit_window_end(profile, data_start, address, words, window.quiet_slots, tail) > window.latest_end)
        throw Error("Matrix transmission no longer fits its scheduled satellite window.");
}

template<class Prepare>
UtcTime schedule_utc_transmission(const Profile& profile, const Crypto* reusable_key, std::size_t word_count,
                               std::size_t helper_lead, std::stop_token stop, Prepare&& prepare,
                               const std::shared_ptr<const StreamReservationOwner>& owner = {},
                               const TransmitWindow* window = nullptr, std::size_t helper_tail = 0) {
    using namespace std::chrono;
    constexpr auto handoff_slack = milliseconds(50);
    // A fresh, private key per noise playback can never be scheduled again.
    // Retaining those domains would evict ordinary messages and could impose
    // a cancelled multi-day word's end time on an unrelated key.
    const auto fingerprint = reusable_key ? transmit_reservation_fingerprint(*reusable_key) : Bytes{};
    const auto lead = ceil<nanoseconds>(duration<double>(audio::minimum_lead_seconds())) + handoff_slack;
    const auto helper_duration = nanoseconds(helper_lead * profile.iq_sample_period_ns());
    const auto period = profile.utc_opening_period();
    const auto source=station_clock::endpoint();
    const auto epoch=source?source->epoch():0;
    const auto clock = [&] {
        if (station_clock::endpoint()!=source||(source&&source->epoch()!=epoch))
            throw Error("Matrix station clock changed before the UTC opening");
        return time_point_cast<nanoseconds>(station_clock::now());
    };
    const auto check_stop = [&] {
        if (stop.stop_requested()) throw Error("Matrix transmission stopped");
    };
    nanoseconds preparation{};
    UtcTime first_unused_start{};
    for (int attempt = 0; attempt < 4; ++attempt) {
        check_stop();
        const auto start = clock();
        const auto reserve = lead + helper_duration + preparation;
        if (start < UtcTime{} || reserve > UtcTime::max() - start)
            throw Error("Matrix transmit clock is outside the UTC address range");
        const auto data_start = utc_data_start_at_or_after(std::max(first_unused_start, start + reserve), profile);
        const auto address = utc_transmit_word_address(profile, data_start, 0);
        const auto samples = profile.word_offset(address, word_count);
        if (samples > static_cast<std::uint64_t>((UtcTime::max() - data_start).count() /
                                                 profile.iq_sample_period_ns()))
            throw Error("Matrix transmission end exceeds the UTC address range");
        const auto first_pcm = data_start - helper_duration;
        const auto data_end = data_start + nanoseconds(static_cast<nanoseconds::rep>(samples) *
                                                       profile.iq_sample_period_ns());
        if (window)
            check_transmit_window(*window, profile, first_pcm, data_start, address, word_count, helper_tail);
        const auto began = steady_clock::now();
        prepare(address, utc_opening_address(data_start, profile));
        preparation = std::max(preparation, ceil<nanoseconds>(steady_clock::now() - began) + handoff_slack);
        auto now = clock();
        if (now < start) throw Error("Matrix transmit clock moved backwards during preparation");
        // Avoid handing a far-future start to a buffered provider. This can
        // happen when a retry's preparation is faster than a previous attempt.
        while (first_pcm - now > lead + period) {
            check_stop();
            const auto poll=source?microseconds(100):milliseconds(20);
            execution::sleep_for(std::min(first_pcm - now - lead - period,duration_cast<nanoseconds>(poll)));
            const auto next = clock();
            if (next < now) throw Error("Matrix transmit clock moved backwards while scheduling output");
            now = next;
        }
        if (first_pcm - now >= lead) {
            check_stop();
            if (reusable_key) {
                // Standard UTC openings use a separate key family. Reserve
                // the first shared suffix too, so its address is checked
                // against the preceding operation before ownership changes.
                const auto reserved_words = owner ? std::min(word_count, std::max<std::size_t>(
                    profile.utc_uniform_calendar() ? 1 : 2, owner->initial_words)) : word_count;
                const auto reserved_end = owner ? data_start + nanoseconds(static_cast<nanoseconds::rep>(
                    profile.word_offset(address, reserved_words)) * profile.iq_sample_period_ns()) : data_end;
                reserve_utc_transmit_address(profile, fingerprint, reserved_words, data_start, reserved_end, owner);
            }
            audio::schedule_output(duration<double>(first_pcm.time_since_epoch()).count(), stop);
            return data_start;
        }
        if (data_start > UtcTime::max() - period)
            throw Error("Matrix transmission has no later opening in the UTC address range");
        first_unused_start = data_start + nanoseconds(1);
    }
    throw Error("Matrix could not prepare its waveform before the scheduled UTC audio start");
}

class PlaybackProgressReporter {
    using Clock = std::chrono::steady_clock;
    static constexpr auto interval = std::chrono::milliseconds(250);
    const PlaybackProgress& observe_;
    Clock::duration interval_;
    std::uint64_t total_, supplied_ = 0;
    Clock::time_point next_{};

public:
    PlaybackProgressReporter(const PlaybackProgress& observe, std::uint64_t total, bool fine = false)
        : observe_(observe), interval_(fine ? std::chrono::milliseconds(20) : interval), total_(total) {
        if (!observe_) return;
        observe_(supplied_, total_);
        next_ = Clock::now() + interval_;
    }

    void append(std::size_t produced) {
        if (!observe_ || !produced) return;
        supplied_ += produced;
        const auto now = Clock::now();
        // A cancellation before the periodic update still owes quiet time
        // once any part of a DATA word was handed to the output.
        if (supplied_ == total_ || supplied_ == produced || now >= next_) {
            observe_(supplied_, total_);
            next_ = now + interval_;
        }
    }
};

constexpr std::size_t observation_queue_limit = 8; // 1.28 s of 160 ms rows (~45 KiB).
constexpr std::size_t iq_queue_seconds = 30;
constexpr std::size_t iq_queue_packet_limit = 768;

std::pair<double, double> audio_band_edges(const Profile& profile, double center_hz, double extra_hz = 0) {
    if (profile.hopping) extra_hz += 6 * profile.bin_spacing_hz();
    if (profile.sub9()) extra_hz += profile.tone_spacing_hz() / 2.;
    const double low = center_hz + profile.position_hz(profile.position_begin());
    const double high = center_hz + profile.position_hz(profile.position_begin() + profile.position_extent() - 1);
    return {low - extra_hz, high + extra_hz};
}

std::pair<double, double> transmit_audio_band(const Profile& profile, bool cover, bool with_helper) {
    auto [low, high] = audio_band_edges(profile, profile.transmit_audio_center_hz());
    if (cover) {
        const auto band = detail::cover::band(profile);
        const double center = profile.transmit_audio_center_hz() + band.center_hz;
        low = std::min(low, center - band.edge_hz - band.transition_hz);
        high = std::max(high, center + band.edge_hz + band.transition_hz);
    }
    if (with_helper) {
        low = std::min(low, helper::low_pilot_frequency_hz - helper_output_guard_hz);
        high = std::max(high, helper_high_audio_hz + helper_output_guard_hz);
    }
    return {low, high};
}

struct HelperMeasures {
    double stray_db = 0;
    double mean_power_ratio = 0;
};

HelperMeasures measure_helper(std::span<const Sample> waveform, const Profile& profile,
                              std::size_t data_samples, std::stop_token stop) {
    namespace fft = modem::detail::search_fft;
    const auto size = std::bit_ceil(waveform.size());
    std::vector<std::complex<double>> spectrum(size);
    double power_sum = 0;
    for (std::size_t i = 0; i < waveform.size(); ++i) {
        spectrum[i] = std::complex<double>(waveform[i]);
        power_sum += std::norm(spectrum[i]);
    }
    const fft::DoublePlan plan(size, stop);
    fft::fft(spectrum, false, plan, stop);
    const auto [low, high] = audio_band_edges(profile, profile.transmit_audio_center_hz(),
                                              guarded_cover_transition_hz);
    const double base = profile.transmit_audio_center_hz();
    const double bins_per_hz = double(size) / profile.iq_rate();
    // Include the two partially intersecting edge bins. With no added taper,
    // this Parseval measurement includes the Helper's actual ramps and full
    // Auxiliary program. Counting all energy against DATA duration prevents
    // extending the lead or tail from diluting the modeled interference.
    const auto first = static_cast<std::ptrdiff_t>(std::floor((low - base) * bins_per_hz));
    const auto last = static_cast<std::ptrdiff_t>(std::ceil((high - base) * bins_per_hz));
    double protected_energy = 0;
    for (auto bin = first; bin <= last; ++bin)
        protected_energy += std::norm(spectrum[std::size_t(bin) & (size - 1)]);
    const double ratio = protected_energy / (double(size) * double(data_samples));
    const double db = ratio > 0 ? 10 * std::log10(ratio) : -std::numeric_limits<double>::infinity();
    return {db, power_sum / double(waveform.size())};
}

using detail::CaptureDate;
using detail::CaptureDateChange;
using detail::CaptureDating;
using detail::capture_utc_time;
using detail::capture_refresh_frames;

class AudioQueue {
public:
    struct Item {
        std::vector<float> samples;
        bool discontinuity = false;
        std::optional<CaptureDate> date;
        std::optional<std::uint64_t> source_frame;
        std::optional<audio::TuningSegment> replay_tuning;
    };

    bool put(std::span<const float> samples, std::optional<CaptureDate> date,
             bool may_block, std::stop_token stop) {
        return enqueue(samples, false, date, may_block, stop);
    }

    bool discontinuity(bool may_block, std::stop_token stop) {
        return enqueue({}, true, {}, may_block, stop);
    }

    bool replay(const RecordedCapture& block, std::optional<CaptureDate> date,
                std::stop_token stop) {
        // A recording row can hold one second. Live queue packets are
        // limited to 50 ms. Preserve the row's sole clock observation and
        // evaluate its linear dial model at each new packet origin.
        for (std::size_t first = 0; first < block.pcm.size(); first += max_packet_samples) {
            const auto count = std::min(max_packet_samples, block.pcm.size() - first);
            auto segment = block.tuning;
            if (segment) segment->offset_hz += first * block.seconds_per_frame * segment->rate_hz_s;
            if (!enqueue(block.pcm.subspan(first, count), false, date, true, stop,
                         block.first_frame + first, segment)) return false;
            date.reset();
        }
        return true;
    }

    std::optional<Item> take() {
        std::unique_lock lock(mutex_);
        ready_.wait(lock, [&] { return closed_ || !queue_.empty(); });
        if (queue_.empty()) return {};
        auto result = std::move(queue_.front());
        queued_samples_ -= result.samples.size();
        queue_.pop_front();
        space_.notify_one();
        return result;
    }

    void close() {
        std::lock_guard lock(mutex_);
        closed_ = true;
        ready_.notify_all();
        space_.notify_all();
    }

    bool overflowed() const {
        std::lock_guard lock(mutex_);
        return overflow_;
    }
    double load() const {
        std::lock_guard lock(mutex_);
        return std::max(double(queue_.size()) / queue_limit, double(queued_samples_) / queue_sample_limit);
    }

private:
    bool enqueue(std::span<const float> samples, bool gap, std::optional<CaptureDate> date,
                 bool may_block, std::stop_token stop,
                 std::optional<std::uint64_t> source_frame = {},
                 std::optional<audio::TuningSegment> replay_tuning = {}) {
        std::unique_lock lock(mutex_);
        const auto room = [&] { return queue_.size() < queue_limit &&
            samples.size() <= queue_sample_limit - queued_samples_; };
        const bool valid = (gap || !samples.empty()) && samples.size() <= max_packet_samples;
        if (may_block && valid)
            while (!closed_ && !stop.stop_requested() && !room())
                space_.wait_for(lock, std::chrono::milliseconds(50));
        if (closed_ || stop.stop_requested()) return false;
        if (!valid || !room()) {
            overflow_ = true;
            closed_ = true;
            ready_.notify_all();
            space_.notify_all();
            return false;
        }
        queue_.push_back({std::vector<float>(samples.begin(), samples.end()), gap, date,
                          source_frame, std::move(replay_tuning)});
        queued_samples_ += samples.size();
        ready_.notify_one();
        return true;
    }

    mutable execution::Mutex mutex_;
    execution::Condition ready_, space_;
    std::deque<Item> queue_;
    std::size_t queued_samples_ = 0;
    bool closed_ = false;
    bool overflow_ = false;
};

class ObservationQueue {
public:
    struct Item {
        CaptureRow row;
        std::optional<std::uint64_t> utc_zero_q16;
    };
    explicit ObservationQueue(double iq_rate)
        : limit_(std::max<std::size_t>(2, std::ceil(observation_queue_limit * iq_rate / sample_rate))) {}
    bool put(CaptureRow row, std::optional<std::uint64_t> utc_zero_q16) {
        std::lock_guard lock(mutex_);
        if (closed_) return false;
        if (rows_.size() == limit_) {
            rows_.pop_front();
            rows_.front().row.gap_before = true;
        }
        rows_.push_back({std::move(row), utc_zero_q16});
        ready_.notify_one();
        return true;
    }
    std::optional<Item> take() {
        std::unique_lock lock(mutex_);
        ready_.wait(lock, [&] { return closed_ || !rows_.empty(); });
        if (rows_.empty()) return {};
        auto row = std::move(rows_.front());
        rows_.pop_front();
        return row;
    }
    void close() {
        std::lock_guard lock(mutex_);
        closed_ = true;
        ready_.notify_all();
    }
private:
    const std::size_t limit_;
    execution::Mutex mutex_;
    execution::Condition ready_;
    std::deque<Item> rows_;
    bool closed_ = false;
};

class IqQueue {
    static constexpr std::size_t push_chunk_samples = 16384;
public:
    struct Item {
        std::vector<Sample> iq;
        bool discontinuity = false;
        std::optional<double> satellite_pass_end_utc;
        std::optional<UtcTime> utc;
        CaptureUtcSource utc_source = CaptureUtcSource::unavailable;
        std::optional<double> uncertainty_seconds{};
        std::optional<HelperTuningReport> helper_tuning{};
        std::optional<CarrierAcquisition> carrier_acquisition{};
        std::optional<std::uint64_t> tuning_generation{};
    };
    // Reserve packet metadata as well as samples. The additional queue
    // can hold one packet per 16 ms at the 8 kHz satellite IQ rate.
    static std::size_t extra_packets(std::size_t samples) {
        return samples / 128 + (samples % 128 != 0);
    }
    static std::uint64_t extra_bytes(std::size_t samples) {
        constexpr auto metadata = 2 * sizeof(Item) + 64;
        if (samples > std::numeric_limits<std::size_t>::max() / (sizeof(Sample) + metadata))
            throw Error("Matrix satellite handoff queue size overflow.");
        return samples * sizeof(Sample) + extra_packets(samples) * metadata;
    }
    explicit IqQueue(double iq_rate, std::size_t extra = 0, bool pace_satellite = false)
        : sample_limit_(std::size_t(std::ceil(iq_rate * iq_queue_seconds)) + extra),
          packet_limit_(iq_queue_packet_limit + extra_packets(extra)), pace_satellite_(pace_satellite) {}
    bool put(Item item, bool may_block, std::stop_token stop) {
        std::unique_lock lock(mutex_);
        const auto room = [&] { return items_.size() < packet_limit_ &&
            item.iq.size() <= sample_limit_ - queued_samples_; };
        if (may_block && item.iq.size() <= sample_limit_) {
            // A virtual pass can advance by minutes while an Auto calendar
            // is busy. Pace the source at one ready scorer batch. Never
            // count the receiver's own acquisition history as queued work.
            const auto ahead = [&] { return pace_satellite_ && queued_samples_ >= push_chunk_samples; };
            while (!closed_ && !stop.stop_requested() && (ahead() || !room()))
                space_.wait_for(lock, std::chrono::milliseconds(50));
        }
        if (closed_ || stop.stop_requested()) return false;
        if (!room()) {
            overflow_ = true;
            closed_ = true;
            ready_.notify_all();
            space_.notify_all();
            return false;
        }
        queued_samples_ += item.iq.size();
        items_.push_back(std::move(item));
        ready_.notify_one();
        return true;
    }
    std::optional<Item> take(std::stop_token stop) {
        std::unique_lock lock(mutex_);
        ready_.wait(lock, [&] { return closed_ || !items_.empty(); });
        if (items_.empty()) return {};
        auto item = std::move(items_.front());
        queued_samples_ -= item.iq.size();
        items_.pop_front();

        // Receiver::push already processes at most 16,384 samples per chunk.
        // Expose a ready contiguous prefix to its lookahead without waiting for
        // more input. Leave gaps and renewed UTC anchors for the next take so
        // the receiver applies each at its corresponding sample boundary.
        if (!item.discontinuity && !item.satellite_pass_end_utc && item.iq.size() < push_chunk_samples &&
            !stop.stop_requested() && !items_.empty() && !items_.front().discontinuity && !items_.front().satellite_pass_end_utc && !items_.front().utc &&
            items_.front().iq.size() <= push_chunk_samples - item.iq.size()) {
            lock.unlock();
            item.iq.reserve(push_chunk_samples);
            lock.lock();

            std::size_t taken_packets = 1;
            while (!stop.stop_requested() && taken_packets < iq_queue_packet_limit &&
                   !items_.empty() && !items_.front().discontinuity && !items_.front().satellite_pass_end_utc && !items_.front().utc) {
                const auto next_size = items_.front().iq.size();
                if (next_size > push_chunk_samples - item.iq.size()) break;
                item.iq.insert(item.iq.end(), items_.front().iq.begin(), items_.front().iq.end());
                if (items_.front().helper_tuning)
                    item.helper_tuning = items_.front().helper_tuning;
                item.carrier_acquisition = items_.front().carrier_acquisition;
                queued_samples_ -= next_size;
                items_.pop_front();
                ++taken_packets;
            }
        }
        space_.notify_one();
        return item;
    }
    void close() {
        std::lock_guard lock(mutex_);
        closed_ = true;
        ready_.notify_all();
        space_.notify_all();
    }
    bool overflowed() const {
        std::lock_guard lock(mutex_);
        return overflow_;
    }
    std::size_t pending_samples() const {
        std::lock_guard lock(mutex_);
        return queued_samples_;
    }
    double load() const {
        std::lock_guard lock(mutex_);
        return std::max(double(items_.size()) / packet_limit_, double(queued_samples_) / sample_limit_);
    }
private:
    const std::size_t sample_limit_, packet_limit_;
    const bool pace_satellite_;
    mutable execution::Mutex mutex_;
    execution::Condition ready_, space_;
    std::deque<Item> items_;
    std::size_t queued_samples_ = 0;
    bool closed_ = false, overflow_ = false;
};

class CaptureAssembler {
public:
    using Publish = std::function<bool(CaptureRow)>;
    explicit CaptureAssembler(Publish publish, bool measure_power = true, bool wide_if = false)
        : publish_(std::move(publish)), wide_if_(wide_if) {
        if (measure_power) plan_.emplace(cell_samples);
    }
    void gap() { row_ = {}; used_ = 0; gap_before_ = true; }
    void gap(std::uint64_t first_sample) { gap(); next_sample_ = first_sample; }
    void append(std::span<const Sample> iq) {
        if (disabled_) return;
        for (const auto sample : iq) {
            if (used_ == 0) row_.first_sample = next_sample_;
            row_.iq[used_++] = sample;
            ++next_sample_;
            if (used_ == cell_samples && !publish_row()) return;
        }
    }
    void finish() {
        if (!disabled_ && used_) publish_row();
    }
    std::uint64_t next_sample() const { return next_sample_; }
    bool disabled() const {return disabled_;}
private:
    bool publish_row() {
        row_.sample_count = used_;
        row_.gap_before = gap_before_;
        if (plan_) detail::measure_capture_row(row_, *plan_, wide_if_);
        disabled_ = !publish_(std::move(row_));
        gap_before_ = false;
        row_ = {};
        used_ = 0;
        return !disabled_;
    }
    Publish publish_;
    const bool wide_if_;
    std::optional<modem::detail::search_fft::FloatPlan> plan_;
    CaptureRow row_{};
    std::size_t used_ = 0;
    std::uint64_t next_sample_ = 0;
    bool gap_before_ = false, disabled_ = false;
};

class IqResamplers {
public:
    IqResamplers(std::uint32_t from, std::uint32_t to, audio::ResamplingBand band = audio::ResamplingBand::standard,
                 double sample_ppm = 0)
        : real_(from, to, sample_ppm != 0, band), imag_(from, to, sample_ppm != 0, band) {
        if (sample_ppm != 0) {
            real_.initialize_timing(0, sample_ppm * 1.e-6);
            imag_.initialize_timing(0, sample_ppm * 1.e-6);
        }
    }

    double passband_hz() const noexcept { return real_.passband_hz(); }

    template<class Consume>
    void process(std::span<const float> real, std::span<const float> imag, const Consume& consume,
                 std::stop_token stop, bool end) {
        std::size_t consumed = 0;
        while ((consumed < real.size() || (end && !real_.finished())) && !stop.stop_requested()) {
            std::array<float, 2048> out_real{}, out_imag{};
            const auto rp = real_.process(real.subspan(consumed), out_real, end);
            const auto ip = imag_.process(imag.subspan(consumed), out_imag, end);
            if (rp.consumed != ip.consumed || rp.produced != ip.produced)
                throw Error("Matrix audio converters lost I/Q alignment");
            consumed += rp.consumed;
            if (rp.produced)
                consume(std::span<const float>(out_real).first(rp.produced),
                        std::span<const float>(out_imag).first(rp.produced));
            if (!rp.consumed && !rp.produced) break;
        }
        if (consumed != real.size() && !stop.stop_requested())
            throw Error("Matrix audio converter did not consume a complete capture chunk");
    }

private:
    audio::Resampler real_, imag_;
};

class CaptureConverter {
    static constexpr std::uint32_t baseband_rate = 4000;
    static constexpr std::uint32_t sub9_intermediate_rate = 192;
    static constexpr std::uint32_t sub9_clock_scale = 25;
    static constexpr std::uint32_t sub9_scaled_rate = 64;
    IqResamplers input_;
    std::optional<IqResamplers> interpolation_;
    std::uint32_t interpolation_clock_scale_;
    std::optional<double> mix_phase_;
    ReceiveCalibration calibration_;
    detail::SatelliteIf::Tracking tracking_;
    double tone_seconds_;
    bool mixed_short_tones_;
    std::unique_ptr<detail::SatelliteIf> scout_;
    double prior_hz_ = 0.;
    std::optional<detail::IfSideband> sideband_;

public:
    std::optional<CarrierAcquisition> carrier_acquisition() const {
        if (!scout_) return {};
        return CarrierAcquisition{prior_hz_, scout_->offset_hz(), scout_->supported()};
    }
    explicit CaptureConverter(const Profile& profile, ReceiveCalibration calibration = {},
                              detail::SatelliteIf::Tracking tracking = detail::SatelliteIf::Tracking::general,
                              double longest_tone_seconds = -1, bool mixed_short_tones = false)
        : input_(audio_sample_rate, profile.sub9() ? sub9_intermediate_rate :
                 tracking != detail::SatelliteIf::Tracking::general ||
                         profile.wide_audio_capture() || profile.iq_rate() == sample_rate ?
                     profile.iq_rate() : baseband_rate,
                 profile.wide_audio_capture() ? audio::ResamplingBand::wide_audio : audio::ResamplingBand::standard,
                 calibration.sample_ppm),
          interpolation_clock_scale_(profile.sub9() ? sub9_clock_scale : 1), calibration_(calibration),
          tracking_(tracking), tone_seconds_(longest_tone_seconds>=0?longest_tone_seconds:
              double(profile.tone_samples())/profile.iq_rate_hz()),mixed_short_tones_(mixed_short_tones) {
        // The second stage selects the exact 1:75 ratio. Express both of its
        // rates in units of 1/25 Hz to reuse the integer-rate kernel.
        if (profile.sub9())
            interpolation_.emplace(sub9_intermediate_rate * sub9_clock_scale, sub9_scaled_rate);
        // A wide IF has enough separation from the conjugate image to use
        // the full complex capture band. Ordinary audio still needs the
        // narrow image filter before interpolation to its FFT clock.
        else if (tracking == detail::SatelliteIf::Tracking::general &&
                 !profile.wide_audio_capture() && profile.iq_rate() != sample_rate)
            interpolation_.emplace(baseband_rate, profile.iq_rate());
    }

    double passband_hz() const noexcept {
        const auto first_band = input_.passband_hz() * std::min(1., calibration_.source_step());
        return interpolation_ ? std::min(first_band,
            interpolation_->passband_hz() / interpolation_clock_scale_) : first_band;
    }

    template<class Consume>
    void process(std::span<const float> input, std::uint64_t& input_frame, double center_hz,
                 const Consume& consume, std::stop_token stop, bool end = false, bool continuous_phase = false,
                 double rate_hz_s = 0, const audio::TuningSegment* if_segment = nullptr,
                 const audio::CaptureMonitor& observer = {}, double audio_hz = 0, bool allow_scout = true) {
        std::vector<float> real(input.size()), imag(input.size());
        // The mixer precedes the clock correction. Express the requested
        // audio center and the quadratic phase term in raw input frames.
        center_hz = calibration_.raw_hz(center_hz);
        rate_hz_s /= calibration_.source_step() * calibration_.source_step();
        double phase = continuous_phase && mix_phase_ ? *mix_phase_ :
            detail::audio_carrier_phase(center_hz, input_frame);
        const double phase_step = 2 * std::numbers::pi * center_hz / audio_sample_rate;
        const double step_change = 2 * std::numbers::pi * rate_hz_s /
            (double(audio_sample_rate) * audio_sample_rate);
        double step = phase_step + .5 * step_change;
        // IF samples follow RF frequency, unlike demodulated LSB audio.
        // Conjugate once, before the scout, pilot tracker and observer tap.
        const float imag_scale = if_segment && if_segment->if_lsb ? 2.f : -2.f;
        for (std::size_t i = 0; i < input.size(); ++i) {
            real[i] = 2 * input[i] * static_cast<float>(std::cos(phase));
            imag[i] = imag_scale * input[i] * static_cast<float>(std::sin(phase));
            phase += step;
            step += step_change;
            if (phase > std::numbers::pi) phase -= 2 * std::numbers::pi;
            if (continuous_phase && phase < -std::numbers::pi) phase += 2 * std::numbers::pi;
        }
        if (continuous_phase) mix_phase_ = phase;
        input_frame += input.size();
        if (if_segment) {
            const auto& band = if_segment->if_band;
            const bool steer = allow_scout && band.low != band.high;
            if (observer) {
                const auto offset = scout_ ? scout_->offset_hz() : steer ? band.prior : 0.;
                if (!sideband_) sideband_.emplace();
                sideband_->observe(real,imag,offset/calibration_.source_step(),audio_hz,observer);
            }
            if (steer) {
                prior_hz_ = band.prior;
                if (!scout_) scout_=std::make_unique<detail::SatelliteIf>(1./calibration_.source_step(),tracking_,
                                                                      tone_seconds_,mixed_short_tones_);
                const auto ready=scout_->process(real,imag,band,stop);
                real.resize(ready);
                imag.resize(ready);
                if (!ready) return;
            }
        }
        convert(real,imag,consume,stop,end);
    }

    template<class Consume>
    void drain_if(const Consume& consume, std::stop_token stop) {
        if (!scout_) return;
        std::array<float,4096> real,imag;
        while (!stop.stop_requested()) {
            const auto count=scout_->flush(real,imag);
            if (!count) break;
            convert(std::span(real).first(count),std::span(imag).first(count),consume,stop,false);
        }
        scout_.reset();
    }

private:
    template<class Consume>
    void convert(std::span<const float> real,std::span<const float> imag,
                 const Consume& consume,std::stop_token stop,bool end) {
        const auto assemble = [&](std::span<const float> r, std::span<const float> i) {
            std::vector<Sample> iq(r.size());
            for (std::size_t n = 0; n < iq.size(); ++n) iq[n] = {r[n], i[n]};
            consume(std::move(iq));
        };
        if (interpolation_) {
            input_.process(real, imag, [&](auto r, auto i) {
                interpolation_->process(r, i, assemble, stop, false);
            }, stop, end);
            if (end) interpolation_->process({}, {}, assemble, stop, true);
        } else {
            input_.process(real, imag, assemble, stop, end);
        }
    }
};

// Optional scope input at the logical PCM producer. Queue storage is allocated
// once and the producer never executes the signal processing or observer.
class PlaybackMonitor {
    struct Packet {
        std::array<float, max_packet_samples> pcm;
        std::uint64_t first_frame = 0;
        std::size_t count = 0;
    };
    struct Queue {
        execution::Mutex mutex;
        execution::Condition ready;
        std::array<Packet, queue_limit> packets;
        std::size_t head = 0, size = 0;
        bool closed = false, complete = false;

        bool put(std::span<const float> pcm, std::uint64_t first_frame) {
            std::lock_guard lock(mutex);
            if (closed) return false;
            if (size == packets.size()) {
                head = (head + 1) % packets.size();
                --size;
            }
            auto& tail = packets[(head + size) % packets.size()];
            std::copy(pcm.begin(), pcm.end(), tail.pcm.begin());
            tail.first_frame = first_frame;
            tail.count = pcm.size();
            ++size;
            ready.notify_one();
            return true;
        }

        bool take(Packet& packet) {
            std::unique_lock lock(mutex);
            ready.wait(lock, [&] {return closed || size;});
            if (!size) return false;
            const auto& front = packets[head];
            std::copy_n(front.pcm.begin(), front.count, packet.pcm.begin());
            packet.first_frame = front.first_frame;
            packet.count = front.count;
            head = (head + 1) % packets.size();
            --size;
            return true;
        }

        void close(bool finished) {
            std::lock_guard lock(mutex);
            if (!closed) {
                complete = finished;
                closed = true;
            }
            ready.notify_all();
        }

        bool finished() {
            std::lock_guard lock(mutex);
            return complete;
        }
    };

public:
    PlaybackMonitor(const Profile& profile, const Crypto& key, std::uint64_t first_ordinal,
                    std::span<const std::uint16_t> payloads, std::uint64_t data_start,
                    std::stop_token stop, const Observe& observe, const ObserveTone& observe_tone,
                    bool word_local_carrier = false, std::optional<std::uint64_t> opening_address = {},
                    bool noise = false) : stop_(stop) {
        if (!observe && !observe_tone) return;
        try {
            queue_ = std::make_unique<Queue>();
            worker_ = execution::Thread([this, &profile, &key, first_ordinal, payloads, data_start, word_local_carrier,
                                        opening_address, noise, &observe, &observe_tone] {
                try { consume(profile, key, first_ordinal, payloads, data_start, observe, observe_tone,
                              word_local_carrier, opening_address, noise); }
                catch (...) { queue_->close(false); }
            });
        } catch (...) {
            queue_.reset();
        }
    }

    ~PlaybackMonitor() {
        if (queue_) queue_->close(false);
        if (worker_.joinable()) worker_.join();
    }

    void append(std::span<const float> pcm) {
        if (!queue_ || stop_.stop_requested()) return;
        while (!pcm.empty()) {
            const auto size = std::min(pcm.size(), max_packet_samples);
            if (!queue_->put(pcm.first(size), next_frame_)) return;
            next_frame_ += size;
            pcm = pcm.subspan(size);
        }
    }

    void finish() {
        if (queue_) queue_->close(!stop_.stop_requested());
    }

private:
    void consume(const Profile& profile, const Crypto& key, std::uint64_t first_ordinal,
                 std::span<const std::uint16_t> payloads, std::uint64_t data_start,
                 const Observe& observe, const ObserveTone& observe_tone, bool word_local_carrier,
                 std::optional<std::uint64_t> opening_address, bool noise) {
        const auto pcm_per_cell = profile.audio_samples(cell_samples);
        const double center = profile.transmit_audio_center_hz();
        detail::TransmitToneObserver tones(profile, key, first_ordinal, payloads, data_start,
                                           observe_tone, word_local_carrier, opening_address, noise);
        CaptureAssembler assembler([&](CaptureRow row) {
            if (stop_.stop_requested()) return false;
            tones.append(row);
            if (observe && !stop_.stop_requested()) observe(std::move(row));
            return true;
        }, bool(observe), profile.sub9());
        const auto append_iq = [&](std::vector<Sample> iq) { assembler.append(iq); };
        // The playback monitor sees narrow TX audio. Its mixer center lacks
        // the wide EME receive IF's separation from the conjugate image.
        auto monitor_profile = profile;
        monitor_profile.wide_eme_capture = false;
        CaptureConverter converter(monitor_profile);
        std::uint64_t frame = 0;
        bool continuous_end = false;
        Packet packet;
        while (!stop_.stop_requested() && !assembler.disabled() && queue_->take(packet)) {
            auto pcm = std::span<const float>(packet.pcm).first(packet.count);
            if (packet.first_frame != frame) {
                // Dropping a packet skips its interval rather than compressing
                // the timeline. Resume on an actual IQ FFT cell boundary.
                continuous_end = false;
                const auto skip = (pcm_per_cell - packet.first_frame % pcm_per_cell) % pcm_per_cell;
                if (skip >= pcm.size()) continue;
                pcm = pcm.subspan(skip);
                frame = packet.first_frame + skip;
                assembler.gap(frame / pcm_per_cell * cell_samples);
                converter = CaptureConverter(monitor_profile);
            }
            converter.process(pcm, frame, center, append_iq, stop_);
            continuous_end = true;
        }
        if (continuous_end && queue_->finished() && !stop_.stop_requested() && !assembler.disabled()) {
            converter.process({}, frame, center, append_iq, stop_, true);
            assembler.finish();
        }
    }

    const std::stop_token stop_;
    std::unique_ptr<Queue> queue_;
    execution::Thread worker_;
    std::uint64_t next_frame_ = 0;
};
}

struct ReceiveBank::Impl {
    std::unique_ptr<detail::LineGuard> line_guard;
    std::vector<std::unique_ptr<Receiver>> receivers;
    std::optional<std::size_t> active, source;
    std::chrono::nanoseconds period{};
    // received is the accepted source coordinate. emitted can lag while the
    // live interference conditioner gathers enough future evidence.
    std::uint64_t input_gaps = 0, received = 0, emitted = 0, first = 0;
    bool streaming = false, needs_date = false, interruption_checked = false;
    std::optional<InterruptedSearch> last_search;
    static constexpr std::size_t chunk = 16384;
    struct Anchor {
        std::uint64_t sample;
        UtcTime time;
        std::optional<double> uncertainty;
    };
    // CaptureDating normally refreshes every 30 seconds. Also bound bursts
    // of clock steps and provider changes independently of message length.
    static constexpr std::size_t date_limit = 1024;
    std::vector<Anchor> dates;
    std::vector<Sample> history, raw_history;
    std::array<bool, max_alternatives + 1> raw_calendar{};
    std::size_t preroll = 0;

    void prune_dates() {
        const auto after = std::ranges::upper_bound(dates, first, {}, &Anchor::sample);
        if (after != dates.begin()) dates.erase(dates.begin(), std::prev(after));
    }
    void date(UtcTime time, std::optional<double> uncertainty) {
        if (active) receivers[*active]->set_capture_utc(time, uncertainty);
        else for (auto& receiver : receivers) receiver->set_capture_utc(time, uncertainty);
    }
};

std::uint64_t ReceiveBank::replay_workspace_bytes(const Profile& profile,
                                                std::span<const ReceiveAlternative> alternatives) {
    if (alternatives.empty()) return 0;
    if (alternatives.size() > max_alternatives)
        throw Error("Matrix satellite reception supports at most seven calendars.");
    // A quiet decision can require up to depth-1 further words. Allow a
    // whole extra word for tracking/FFT support plus one final live chunk.
    auto span = profile.mfsk_history_span();
    for (const auto& alt : alternatives) span = std::max(span, alt.profile.mfsk_history_span());
    constexpr auto anchors = Impl::date_limit * sizeof(Impl::Anchor);
    if (span > (std::numeric_limits<std::size_t>::max() - anchors) / sizeof(Sample) - Impl::chunk)
        throw Error("Matrix satellite replay workspace size overflow.");
    return anchors + (span + Impl::chunk) * sizeof(Sample);
}

ReceiveBank::ReceiveBank(const Profile& profile, const Crypto& key, const Search& requested,
                         std::span<const ReceiveAlternative> alternatives, std::uint64_t monitor_bytes)
    : impl_(std::make_unique<Impl>()) {
    if (alternatives.size() > max_alternatives)
        throw Error("Matrix satellite reception supports at most seven calendars.");
    if (alternatives.empty()) {
        auto search = requested;
        check_operation_workspace(profile, search, monitor_bytes);
        impl_->receivers.emplace_back(std::make_unique<Receiver>(profile, key, search));
        return;
    }

    std::vector<ReceiveAlternative> plans{{profile, requested}};
    plans.insert(plans.end(), alternatives.begin(), alternatives.end());
    auto budget = requested.workspace_bytes;
    const auto workers = requested.workers ? requested.workers : 2 * execution::host_resources(false).hardware_threads;
    bool uses_devices = false;
    for (auto& [p, s] : plans) {
        p.validate();
        if (!p.coded_mfsk || p.address_mode != AddressMode::utc || p.fhss.enabled() || p.hopping ||
            p.receive_audio_center_hz() != profile.receive_audio_center_hz() ||
            p.iq_rate() != profile.iq_rate() || p.wide_audio_capture() != profile.wide_audio_capture() ||
            p.fec_channel != profile.fec_channel || p.satellite_channel != profile.satellite_channel ||
            s.quiet_slots != satellite_quiet_slots ||
            s.track_helper || s.helper_assistance || s.configured_start)
            throw Error("Matrix satellite calendars need blind UTC coded MFSK, the same capture, channel and FEC, and five quiet slots.");
        if (!s.workers) s.workers = workers;
        if (s.workers > workers) throw Error("Matrix satellite alternative exceeds the primary worker limit.");
        s.validate(p.iq_rate());
        s.reserve_satellite_calendars();
        if (s.workspace_bytes && (!budget || *s.workspace_bytes < *budget)) budget = s.workspace_bytes;
        uses_devices |= s.compute != Compute::cpu;
    }
    if (!budget) budget = workspace_budget_bytes();
    const auto devices = uses_devices ? static_cast<unsigned>(simulation_adapters().size()) : 0u;
    // Only one synchronous scorer runs at a time. Idle projection history,
    // device staging and started worker stacks still live for every calendar.
    const auto replay = replay_workspace_bytes(profile, alternatives);
    if (replay > std::numeric_limits<std::uint64_t>::max() - monitor_bytes)
        throw Error("Matrix satellite replay workspace size overflow.");
    std::uint64_t total = monitor_bytes + replay;
    // Pick one conditioner for every calendar before admitting their
    // individual receiver workspaces. The wide raw replay view is required
    // only when a satellite-floor calendar shares the input.
    const Profile* narrowest = nullptr;
    std::size_t longest = 0;
    Search common = requested;
    bool mixed = false;
    for (std::size_t i = 0; i < plans.size(); ++i) {
        const auto& [p, s] = plans[i];
        if (!detail::LineGuard::eligible(p, s)) {
            if (!detail::uses_satellite_floor(p, s)) {
                narrowest = nullptr;
                break;
            }
            mixed = impl_->raw_calendar[i] = true;
            continue;
        }
        if (!narrowest || p.tone_spacing_hz() * p.position_count() <
                           narrowest->tone_spacing_hz() * narrowest->position_count())
            narrowest = &p;
        longest = std::max(longest, p.tone_samples());
        common.carrier_radius_hz = std::max(common.carrier_radius_hz, s.carrier_radius_hz);
        common.satellite_carrier_tracking |= s.satellite_carrier_tracking;
        if (s.carrier_slew_hz_per_second)
            common.carrier_slew_hz_per_second = std::max(common.carrier_slew_hz_per_second.value_or(0.f),
                                                        *s.carrier_slew_hz_per_second);
    }
    std::uint64_t guard_allowance = 0;
    for (auto& [p, s] : plans) {
        // A resampled acquisition requires real IQ on the left of onset.
        if (s.clock_trial_ppm) impl_->preroll = 64;
        const WorkspaceUse use{.workers = s.workers, .scoring_adapters = devices,
                               .worker_stack_bytes = execution::worker_stack_bytes()};
        const auto bytes = fit_workspace_bytes(p, s, use, *budget);
        if (bytes > std::numeric_limits<std::uint64_t>::max() - total)
            throw Error("Matrix satellite calendar workspace size overflow.");
        total += bytes;
        guard_allowance += detail::LineGuard::workspace(p,s);
    }
    // Individual calendar estimates already reserve their own line
    // filters. Keep that aggregate admission contract, charging only
    // any excess for the actual shared history and a second raw view.
    if (narrowest) {
        const auto guard = detail::LineGuard::workspace(*narrowest, common, longest, mixed);
        const auto extra = guard - std::min<std::uint64_t>(guard,guard_allowance);
        const auto raw = mixed ? replay - Impl::date_limit * sizeof(Impl::Anchor) : 0;
        if (mixed && (total > *budget || extra > *budget-total || raw > *budget-total-extra)) {
            narrowest = nullptr;
        } else {
            if (extra > std::numeric_limits<std::uint64_t>::max()-total)
                throw Error("Matrix satellite interference workspace size overflow.");
            total += extra + raw;
        }
    }
    require_workspace_bytes(*budget, total);
    impl_->dates.reserve(Impl::date_limit);
    impl_->history.resize((replay - Impl::date_limit * sizeof(Impl::Anchor)) / sizeof(Sample));
    impl_->period = std::chrono::nanoseconds(profile.iq_sample_period_ns());
    // Condition once, before committing the replay ring. Reopening the
    // bank must never apply today's filter to yesterday's samples.
    // Multi-window satellite floor estimators need untouched input. Keep
    // both views only if the extra replay storage fits the same budget.
    if (narrowest) {
        if (mixed) impl_->raw_history.resize(impl_->history.size());
        impl_->line_guard = std::make_unique<detail::LineGuard>(*narrowest, common, longest, mixed);
    }
    for (const auto& [p, s] : plans)
        impl_->receivers.push_back(std::unique_ptr<Receiver>(new Receiver(p, key, s, true)));
}

ReceiveBank::~ReceiveBank() = default;

void ReceiveBank::set_capture_utc(UtcTime time, std::optional<double> uncertainty) {
    auto& b = *impl_;
    // With delayed conditioning, receivers are dated when each retained IQ
    // interval reaches the scorer, at its original source coordinate.
    if (b.receivers.size() == 1) {
        b.date(time, uncertainty);
        return;
    }
    if (!b.streaming) b.date(time, uncertainty);
    if (!b.dates.empty() && b.dates.back().sample == b.received) b.dates.pop_back();
    if (b.dates.size() == Impl::date_limit)
        throw CaptureOverflow("Matrix satellite capture clock changed too often for bounded replay.");
    b.dates.push_back({b.received, time, uncertainty});
}

std::optional<Receipt> ReceiveBank::interrupted_data(std::stop_token stop) {
    auto& b = *impl_;
    // A winning calendar already owns the episode. Inactive calendars
    // stopped ingesting at that decision and cannot claim its tail.
    if (b.active || b.interruption_checked || stop.stop_requested()) return {};
    if (b.receivers.size() > 1 && b.received != b.emitted)
        throw Error("Drain observed satellite input before checking an interrupted word.");
    b.interruption_checked = true;
    std::optional<InterruptedSearch> closest;
    for (std::size_t i = 0; i < b.receivers.size(); ++i) {
        auto receipt = b.receivers[i]->interrupted_data(stop);
        if (stop.stop_requested()) return {};
        // Compare margins for display only. The first admitted calendar
        // still wins, independent of any other calendar's score.
        if (auto search = b.receivers[i]->processing().interrupted_search;
            search && (receipt || !closest || search->score-search->cutoff > closest->score-closest->cutoff)) {
            search->calendar = i;
            closest = search;
        }
        if (receipt) {
            b.last_search = closest;
            // Preserve the same public priority as a full DATA search.
            // Never assign active: no later IQ can complete this interval.
            if (b.receivers.size() > 1) b.source = i;
            return receipt;
        }
    }
    if (closest) b.last_search = closest;
    return {};
}

void ReceiveBank::discontinuity() {
    auto& b = *impl_;
    b.interruption_checked = false;
    if (b.receivers.size() == 1) return b.receivers.front()->discontinuity();
    if (b.line_guard) b.line_guard->reset();
    for (auto& receiver : b.receivers) receiver->restart_at(b.received);
    b.emitted = b.received;
    b.first = b.emitted;
    b.dates.clear();
    b.active.reset();
    b.source.reset();
    ++b.input_gaps;
}

std::optional<Receipt> ReceiveBank::finish_satellite_pass(std::optional<double> end_utc) {
    auto& b=*impl_;
    if(b.receivers.size()==1)return b.receivers.front()->finish_satellite_pass(end_utc);
    auto source=b.active;
    auto result=source?b.receivers[*source]->finish_satellite_pass(end_utc):std::optional<Receipt>{};
    // The pass boundary cannot let another calendar append DATA to it.
    const auto gaps=b.input_gaps;
    discontinuity();
    b.input_gaps=gaps;
    b.source=source;
    return result;
}

std::vector<Receipt> ReceiveBank::push(std::span<const Sample> samples, std::stop_token stop,
                                       std::size_t pending_capture_samples) {
    if (impl_->receivers.size() == 1)
        return impl_->receivers.front()->push(samples, stop, pending_capture_samples);
    std::vector<Receipt> result;
    push_batches(samples, stop, pending_capture_samples, [&](std::vector<Receipt> batch) {
        if (result.empty()) result = std::move(batch);
        else result.insert(result.end(), std::make_move_iterator(batch.begin()), std::make_move_iterator(batch.end()));
    });
    return result;
}

void ReceiveBank::push_batches(std::span<const Sample> samples, std::stop_token stop,
                               std::size_t pending_capture_samples,
                               const std::function<void(std::vector<Receipt>)>& emit) {
    push_batches_impl(samples, false, false, stop, pending_capture_samples, emit);
}

void ReceiveBank::push_stream_batches(std::span<const Sample> samples, bool drain,
                                      std::stop_token stop,
                                      std::size_t pending_capture_samples,
                                      const std::function<void(std::vector<Receipt>)>& emit) {
    push_batches_impl(samples, true, drain, stop, pending_capture_samples, emit);
}

void ReceiveBank::push_batches_impl(std::span<const Sample> samples, bool stream, bool drain,
                                    std::stop_token stop, std::size_t pending_capture_samples,
                                    const std::function<void(std::vector<Receipt>)>& emit) {
    auto& b = *impl_;
    if (b.interruption_checked && !samples.empty())
        throw Error("Restart satellite reception after an input cut.");
    if (stream) b.streaming = true;
    else if (b.streaming)
        throw Error("Matrix satellite capture cannot return to synchronous replay after live streaming.");
    if (b.receivers.size() == 1) {
        auto receipts = stream ?
            b.receivers.front()->push_stream(samples, drain, stop, pending_capture_samples) :
            b.receivers.front()->push(samples, stop, pending_capture_samples);
        if (!receipts.empty()) emit(std::move(receipts));
        return;
    }
    if (samples.size() > std::numeric_limits<std::uint64_t>::max() - b.received)
        throw Error("Matrix satellite input sample counter exhausted.");
    if (!samples.empty() && b.dates.empty())
        throw Error("Matrix satellite reception needs a capture date.");
    b.source = b.active;
    const auto process = [&](std::span<const Sample> clean, std::span<const Sample> original) {
      while (!clean.empty()) {
        if (stop.stop_requested()) throw DspCancelled("Matrix reception stopped.");
        auto cursor = b.emitted;
        const auto write = cursor % b.history.size();
        const auto n = std::min({clean.size(), Impl::chunk, b.history.size() - std::size_t(write)});
        std::copy_n(clean.begin(), n, b.history.begin() + write);
        if (!b.raw_history.empty()) {
            if (original.size() < n)
                throw Error("Matrix satellite raw replay lost its source interval.");
            std::copy_n(original.begin(), n, b.raw_history.begin() + write);
            original = original.subspan(n);
        }
        if (!stream && b.line_guard) {
            auto raw = std::span(b.history).subspan(write, n);
            while (!raw.empty()) {
                const auto valid = std::ranges::find_if_not(raw, detail::valid_matrix_iq) - raw.begin();
                b.line_guard->condition(raw.first(valid), stop);
                raw = raw.subspan(valid);
                if (!raw.empty()) {
                    b.line_guard->reset();
                    raw = raw.subspan(1);
                }
            }
        }
        clean = clean.subspan(n);
        b.emitted += n;
        if (b.emitted > b.history.size()) b.first = std::max(b.first, b.emitted - b.history.size());
        b.prune_dates();
        bool replay = false;
        while (cursor < b.emitted) {
            if (stop.stop_requested()) throw DspCancelled("Matrix reception stopped.");
            const auto read = cursor % b.history.size();
            auto end = cursor + std::min<std::uint64_t>({Impl::chunk, b.history.size() - read, b.emitted - cursor});
            if (stream || replay) {
                const auto next = std::ranges::upper_bound(b.dates, cursor, {}, &Impl::Anchor::sample);
                if (next == b.dates.begin()) throw CaptureOverflow("Matrix satellite replay lost its UTC anchor.");
                const auto& date = *std::prev(next);
                const auto offset = cursor - date.sample;
                if (offset > static_cast<std::uint64_t>((UtcTime::max() - date.time) / b.period))
                    throw Error("Matrix satellite capture date overflow.");
                if (replay || !offset || b.needs_date) {
                    b.date(date.time + b.period * static_cast<std::int64_t>(offset), date.uncertainty);
                    b.needs_date = false;
                }
                if (next != b.dates.end()) end = std::min(end, next->sample);
            }
            const auto iq = [&](std::size_t calendar) {
                const auto& ring = !b.raw_history.empty() && b.raw_calendar[calendar] ?
                    b.raw_history : b.history;
                return std::span<const Sample>(ring).subspan(read, end - cursor);
            };
            // Only one synchronous scorer uses the CPU/GPU rebalancer.
            // The first DATA in public priority order owns the episode.
            std::vector<Receipt> result;
            if (b.active) result = b.receivers[*b.active]->push(iq(*b.active), stop, pending_capture_samples);
            else {
                for (std::size_t i = 0; i < b.receivers.size(); ++i) {
                    auto receipts = b.receivers[i]->push(iq(i), stop, pending_capture_samples);
                    if (std::ranges::any_of(receipts, [](const Receipt& r) { return r.decision == Decision::data; })) {
                        b.source = b.active = i;
                        result = std::move(receipts);
                        break;
                    }
                    if (!i) result = std::move(receipts);
                }
            }
            cursor = end;
            if (result.empty()) continue;
            const auto closed = std::ranges::find(result, Decision::complete, &Receipt::decision);
            const bool complete = closed != result.end();
            if (complete) {
                // A delayed closing decision can share one push with a
                // whole following message. Discard any speculative later
                // receipts and re-arbitrate the retained IQ synchronously.
                cursor = closed->word_end_sample - std::min<std::uint64_t>(closed->word_end_sample, b.preroll);
                if (cursor <= b.first || cursor > end)
                    throw CaptureOverflow("Matrix satellite quiet boundary is stale or outside retained IQ.");
                result.erase(std::next(closed), result.end());
                b.active.reset();
            }
            bool gap = false;
            for (const auto& r : result) {
                if (r.decision == Decision::uncertain && !r.word_end_sample && !r.mfsk_lane) {
                    ++b.input_gaps;
                    gap = true;
                } else if (r.decision == Decision::data) gap = false;
            }
            if (gap) b.active.reset();
            emit(std::move(result));
            if (!complete && !gap) continue;
            for (auto& receiver : b.receivers) receiver->restart_at(cursor, complete);
            b.first = cursor;
            replay = true;
            if (stream) b.needs_date = true;
            else if (cursor == b.emitted) {
                const auto& date = b.dates.back();
                const auto offset = cursor - date.sample;
                if (offset > static_cast<std::uint64_t>((UtcTime::max() - date.time) / b.period))
                    throw Error("Matrix satellite capture date overflow.");
                b.date(date.time + b.period * static_cast<std::int64_t>(offset), date.uncertainty);
            }
        }
      }
    };
    while (!samples.empty()) {
        const auto n = std::min<std::size_t>(samples.size(), Impl::chunk);
        const auto input = samples.first(n);
        b.received += n;
        samples = samples.subspan(n);
        if (stream && b.line_guard) b.line_guard->stream(input, false, stop, process);
        else process(input, input);
    }
    if (stream && drain && b.line_guard) b.line_guard->stream({}, true, stop, process);
}

std::optional<std::size_t> ReceiveBank::active_index() const { return impl_->active; }
std::optional<std::size_t> ReceiveBank::update_index() const { return impl_->source; }

Processing ReceiveBank::calendar_processing(std::size_t index) const {
    return impl_->receivers.at(index)->processing();
}

Processing ReceiveBank::processing() const {
    const auto& b = *impl_;
    auto result = b.receivers[b.source.value_or(0)]->processing();
    result.interrupted_search = b.last_search;
    if (b.line_guard) result.interference = b.line_guard->report();
    if (b.receivers.size() > 1) {
        // A calendar change must not move cumulative job counts backwards.
        // Keep the displayed decision, geometry and last-call times with
        // their source. All calendars use only the coded MFSK stages.
        const auto add = [](Work& total, const Work& part) {
            total.assignments += part.assignments;
            total.units += part.units;
            total.total_seconds += part.total_seconds;
        };
        for (std::size_t i = 0; i < b.receivers.size(); ++i) {
            if (i == b.source.value_or(0)) continue;
            const auto other = b.receivers[i]->processing();
            for (auto field : {&Processing::schedule, &Processing::projection, &Processing::cpu,
                               &Processing::gpu, &Processing::timing, &Processing::scoring_overlap,
                               &Processing::projection_vulkan, &Processing::opening_verification})
                add(result.*field, other.*field);
            result.host_projection_assignments += other.host_projection_assignments;
            result.gpu_map_bytes_total += other.gpu_map_bytes_total;
            result.projection_input_bytes += other.projection_input_bytes;
            result.projection_output_bytes += other.projection_output_bytes;
            result.scoring_audits += other.scoring_audits;
            result.scoring_audit_failures += other.scoring_audit_failures;
            result.scoring_audit_energy_difference = std::max(result.scoring_audit_energy_difference,
                                                               other.scoring_audit_energy_difference);
            result.coarse_groups_batched += other.coarse_groups_batched;
            result.coarse_groups_discarded += other.coarse_groups_discarded;
            for (const auto& adapter : other.adapters) {
                auto found = std::ranges::find(result.adapters, adapter.uuid, &AdapterWork::uuid);
                if (found == result.adapters.end()) result.adapters.push_back(adapter);
                else {
                    add(found->energy, adapter.energy);
                    add(found->projection, adapter.projection);
                }
            }
        }
        result.received = b.received;
        // A suspended calendar's timeline reset is not a capture fault.
        result.input_gaps = b.input_gaps;
        if (!result.device_status.empty()) result.device_status += " · ";
        result.device_status += b.source ? "Satellite calendar " + std::to_string(1 + *b.source) + " of " :
                                          "Searching satellite calendars · ";
        result.device_status += std::to_string(b.receivers.size());
    }
    return result;
}

void listen(const Profile& profile, const Crypto& key, const Search& requested,
            std::string_view device, const Update& update, const AudioReady& ready,
            std::stop_token stop, const Observe& observe, const audio::CaptureMonitor& capture_observer,
            bool exclusive_audio, const audio::ReceiveTuning& tuning, audio::ChannelMode channels,
            ReceiveCalibration calibration, std::span<const ReceiveAlternative> alternatives,
            const audio::CaptureMonitor& tuned_observer, const RecordCapture& record_capture,
            const CaptureReplay* replay, ReceiveStage* receive_stage) {
    if (receive_stage) *receive_stage = ReceiveStage::setup;
    profile.validate();
    if (replay && !replay->read) throw Error("Matrix replay has no capture source");
    if (replay && tuning) throw Error("Matrix replay cannot use live radio tuning");
    const bool has_tuning = bool(tuning) || (replay && replay->tuned);
    if (!std::isfinite(calibration.sample_ppm) || std::abs(calibration.sample_ppm) > 200 ||
        !std::isfinite(calibration.shift_hz) || std::abs(calibration.shift_hz) > 2000)
        throw Error("Invalid Matrix receive calibration");
    auto search = requested;
    search.validate(profile.iq_rate());
    if (search.helper_assistance && profile.receive_audio_center_hz() != grid_center_hz)
        throw Error("Matrix Helper assistance requires the unshifted audio carrier");
    auto auxiliary_radius = detail::PilotTuner::eligible(profile, search) ? 0. : search.carrier_radius_hz;
    if (alternatives.size() > ReceiveBank::max_alternatives)
        throw Error("Matrix satellite reception supports at most seven calendars.");
    std::size_t handoff = 0;
    if (!alternatives.empty()) {
        // While the scorer catches up, ingress can continue for the full
        // longest lookahead beyond physical closure plus one IQ batch.
        const auto postroll = [](const Profile& p) {
            p.validate();
            const auto extra = p.receive_quiet_span(satellite_quiet_slots) - satellite_quiet_slots;
            return extra * p.max_word_samples();
        };
        handoff = postroll(profile);
        for (const auto& alt : alternatives) {
            handoff = std::max(handoff, postroll(alt.profile));
            auxiliary_radius = std::max(auxiliary_radius, double(alt.search.carrier_radius_hz));
        }
        handoff += 16384;
    }
    // A bank shares one coarse IF owner. Use the widest SO-131 target
    // grid present, retaining the full RF uncertainty independently.
    using Tracking = detail::SatelliteIf::Tracking;
    bool so131 = profile.so131_narrow;
    double so131_spacing = profile.tone_spacing_hz();
    for (const auto& alt : alternatives) {
        so131 &= alt.profile.so131_narrow;
        so131_spacing = std::max(so131_spacing,alt.profile.tone_spacing_hz());
    }
    Tracking tracking = Tracking::so50;
    const auto inspect_profile = [&](const Profile& p) {
        const auto samples = p.audio_samples(p.tone_samples());
        if (!p.fm_compact || p.satellite_channel != SatelliteChannel::scheduled(27607) || samples > 3072)
            tracking = Tracking::general;
        else if (tracking != Tracking::general && samples == 3072)
            tracking = Tracking::so50_64ms;
    };
    inspect_profile(profile);
    for (const auto& alt : alternatives) inspect_profile(alt.profile);
    if (so131) tracking = so131_spacing<=31.25 ? Tracking::so131_31 : Tracking::so131;
    double longest_tone_seconds=double(profile.tone_samples())/profile.iq_rate_hz();
    double shortest_tone_seconds=longest_tone_seconds;
    bool held_slew_supported=detail::SatelliteIf::held_slew_supported(search.carrier_slew_hz_per_second);
    for(const auto& alt:alternatives) {
        const auto seconds=double(alt.profile.tone_samples())/alt.profile.iq_rate_hz();
        longest_tone_seconds=std::max(longest_tone_seconds,seconds);
        shortest_tone_seconds=std::min(shortest_tone_seconds,seconds);
        held_slew_supported&=detail::SatelliteIf::held_slew_supported(alt.search.carrier_slew_hz_per_second);
    }
    if(!held_slew_supported)longest_tone_seconds=0;
    constexpr double short_if_seconds=double(detail::SatelliteIf::lookahead_samples())/audio_sample_rate;
    const bool mixed_short_tones=shortest_tone_seconds<=short_if_seconds&&longest_tone_seconds>short_if_seconds;
    const auto monitor = observe ? AuxiliaryMonitor::working_bytes(auxiliary_radius) : 0;
    ReceiveBank receiver(profile, key, search, alternatives, monitor + IqQueue::extra_bytes(handoff) +
                         (has_tuning ? detail::SatelliteIf::workspace_for(tracking) : 0));
    bool if_capable=false, af_capable=true;
    double required_below=0, required_above=0, capture_limit=0;
    constexpr auto unsupported_band =
        "Selected audio device cannot pass both Matrix band edges and the configured search guard";
    // Single producer on the converter worker. The raw observer remains
    // entirely independent on the native capture thread.
    audio::CaptureMonitor tuned;
    if (has_tuning && tuned_observer) tuned=[&](std::span<const float> pcm,std::uint32_t rate) noexcept {
        try {tuned_observer(pcm,rate);} catch (...) {}
    };
    const auto iq_rate = profile.iq_rate_hz();
    AudioQueue queue;
    const bool virtual_satellite = !replay && profile.satellite_channel && device == virtual_radio::device_id;
    IqQueue iq_queue(iq_rate, handoff, virtual_satellite);
    ObservationQueue observation_queue(iq_rate);
    std::exception_ptr converter_failure, scorer_failure;
    // Called from a worker catch block. Explicit stop checks (including
    // a converter FFT) can exit during teardown. A concurrent real fault
    // must still reach the caller even if both workers observe the stop.
    const auto worker_error = [&]() noexcept -> std::exception_ptr {
        try { throw; }
        catch (const DspCancelled&) {
            return stop.stop_requested() ? std::exception_ptr{} : std::current_exception();
        }
        catch (...) { return std::current_exception(); }
    };
    // Called only after joining both workers. A closed input queue can be
    // secondary to their errors. Retain the receiver's exception precedence.
    const auto check_workers = [&] {
        if (scorer_failure) {
            if (receive_stage) *receive_stage = ReceiveStage::scoring;
            std::rethrow_exception(scorer_failure);
        }
        if (converter_failure) {
            if (receive_stage) *receive_stage = ReceiveStage::conversion;
            std::rethrow_exception(converter_failure);
        }
    };
    std::atomic<bool> configured{false};
    // Set before closing the PCM queue at finite EOF or a terminal
    // satellite device error. Never treat a queue overflow as a clean cut.
    std::atomic<bool> input_terminated{false};
    std::atomic<bool> converted{false};
    std::atomic<bool> capture_may_block{false};
    const double center_frequency = profile.receive_audio_center_hz();
    // Begin with the AF image filter. A confirmed IF segment below
    // installs the specialized converter, including after a discontinuity.
    CaptureConverter converter(profile, calibration,Tracking::general,longest_tone_seconds,mixed_short_tones);
    std::optional<detail::PilotTuner> pilot_tuner;
    if (detail::PilotTuner::eligible(profile, search))
        pilot_tuner.emplace(profile, search.carrier_radius_hz, true);
    const auto iq_passband_hz = converter.passband_hz();
    std::uint64_t input_frame = 0;
    std::uint64_t samples_since_update = 0;
    CaptureUtcSource capture_utc_source = CaptureUtcSource::unavailable;
    std::optional<std::uint64_t> capture_generation;
    std::optional<HelperTuningReport> helper_tuning;
    std::optional<CarrierAcquisition> carrier_acquisition;
    const auto processing = [&] {
        auto state = receiver.processing();
        state.capture_utc_source = capture_utc_source;
        state.helper_tuning = helper_tuning;
        state.carrier_acquisition = carrier_acquisition;
        return state;
    };
    const auto publish = [&](std::vector<Receipt> receipts = {}) {
        if(update) update({.receipts = std::move(receipts), .processing = processing(),
                           .live_capture_queue_load = std::max(queue.load(), iq_queue.load()),
                           .capture_tuning_generation = capture_generation,
                           .receive_calendar = receiver.update_index()});
    };

    // Only the converter writes this anchor. Each observation keeps the
    // matching capture clock, even if the display falls behind.
    std::optional<std::uint64_t> observation_utc_zero;
    std::unique_ptr<CaptureAssembler> capture_assembler;
    execution::Thread observation_worker;
    if (observe) {
        capture_assembler = std::make_unique<CaptureAssembler>([&](CaptureRow row) {
            return observation_queue.put(std::move(row), observation_utc_zero);
        }, true, profile.wide_audio_capture() || profile.sub9());
        observation_worker = execution::Thread([&] {
            try {
                // This optional monitor runs outside both audio ingress and
                // DATA scoring. Dropped observation rows break packet history.
                AuxiliaryMonitor auxiliary(profile, &key, {}, auxiliary_radius);
                while (auto item = observation_queue.take()) {
                    auto& row = item->row;
                    auxiliary.set_capture_clock(item->utc_zero_q16, row.gap_before);
                    row.auxiliary = auxiliary.append(std::span(row.iq).first(row.sample_count), row.first_sample);
                    observe(std::move(row));
                }
            } catch (...) { observation_queue.close(); }
        });
    }

    execution::Thread scorer_worker([&] {
        try {
            const auto close_interval = [&](bool interrupted = false) {
                if (stop.stop_requested() || queue.overflowed() || iq_queue.overflowed()) return;
                receiver.push_stream_batches({}, true, stop, iq_queue.pending_samples(),
                    [&](std::vector<Receipt> receipts) {
                        publish(std::move(receipts));
                        samples_since_update = 0;
                    });
                // A change of clock provider can drain lookahead without
                // ending the stream. Only a real cut permits tail erasures.
                if (interrupted && profile.satellite_channel && !stop.stop_requested() &&
                    !queue.overflowed() && !iq_queue.overflowed()) {
                    auto receipt = receiver.interrupted_data(stop);
                    if (!stop.stop_requested() && !queue.overflowed() && !iq_queue.overflowed()) {
                        if (receipt) publish({std::move(*receipt)});
                        else if (receiver.processing().interrupted_search) publish();
                    }
                }
            };
            while (auto item = iq_queue.take(stop)) {
                if (stop.stop_requested()) break;
                if(item->satellite_pass_end_utc) {
                    // Score the final observed prefix before a multi-calendar
                    // bank discards it. Only an already open stream can close.
                    close_interval(true);
                    if(stop.stop_requested()||queue.overflowed()||iq_queue.overflowed())continue;
                    if(auto receipt=receiver.finish_satellite_pass(item->satellite_pass_end_utc))publish({std::move(*receipt)});
                    capture_generation.reset();
                    samples_since_update=0;
                    continue;
                }
                if (item->discontinuity) {
                    // Score the real pre-gap tail under its original date
                    // and tuning generation. Never insert missing quiet.
                    close_interval(true);
                    receiver.discontinuity();
                    capture_generation.reset();
                    capture_utc_source = CaptureUtcSource::unavailable;
                    helper_tuning.reset();
                    carrier_acquisition.reset();
                    samples_since_update = 0;
                    publish();
                    continue;
                }
                if (item->utc) {
                    if (capture_utc_source != CaptureUtcSource::unavailable &&
                        capture_utc_source != item->utc_source)
                        close_interval();
                    if (profile.address_mode == AddressMode::utc)
                        receiver.set_capture_utc(*item->utc, item->uncertainty_seconds);
                    capture_utc_source = item->utc_source;
                }
                capture_generation = item->tuning_generation;
                if (item->helper_tuning) helper_tuning = item->helper_tuning;
                carrier_acquisition = item->carrier_acquisition;
                samples_since_update += item->iq.size();
                receiver.push_stream_batches(item->iq, false, stop, iq_queue.pending_samples(), [&](std::vector<Receipt> receipts) {
                    publish(std::move(receipts));
                    samples_since_update = 0;
                });
                if (update && samples_since_update >= iq_rate / 4) {
                    publish();
                    samples_since_update = 0;
                }
            }
            if (converted.load(std::memory_order_acquire) && input_terminated.load(std::memory_order_acquire))
                close_interval(true);
        } catch (...) {
            scorer_failure = worker_error();
            iq_queue.close();
        }
    });

    execution::Thread converter_worker([&] {
        // Optional evidence is copied only on this worker. Callback failures
        // cannot interrupt capture or turn missing samples into observations.
        const auto record=[&](const RecordedCapture& block) noexcept {
            if(record_capture)try{record_capture(block);}catch(...) {}
        };
        const auto record_boundary=[&](bool ended) {
            RecordedCapture boundary{};
            boundary.first_frame=input_frame;
            boundary.discontinuity=!ended;
            boundary.ended=ended;
            record(boundary);
        };
        try {
            const auto pcm_per_iq = static_cast<long double>(audio_sample_rate) * profile.iq_sample_period_ns() /
                1'000'000'000 * calibration.source_step();
            std::uint64_t next_iq = 0;
            std::uint64_t dated_pcm = 0;
            std::optional<CaptureDate> date;
            std::optional<CaptureDate> recording_clock;
            std::uint64_t recording_clock_frame=0;
            const auto raw_record=[&](std::span<const float> pcm,
                                      std::optional<audio::TuningSegment> segment={},
                                      std::optional<double> applied_center={}) {
                if(!record_capture)return;
                RecordedCapture block{};
                block.pcm=pcm;
                block.first_frame=input_frame;
                block.tuning=std::move(segment);
                block.applied_audio_center_hz=applied_center;
                if(recording_clock) {
                    block.utc_seconds=double(recording_clock->utc_seconds+
                        static_cast<long double>(input_frame-recording_clock_frame)*recording_clock->seconds_per_frame);
                    block.seconds_per_frame=recording_clock->seconds_per_frame;
                    block.utc_source=recording_clock->source;
                    block.uncertainty_seconds=recording_clock->uncertainty_seconds;
                    if(input_frame==recording_clock_frame) {
                        block.timing_revision=recording_clock->change==CaptureDateChange::ingress_revision;
                        block.clock_discontinuity=recording_clock->change==CaptureDateChange::discontinuity;
                        block.ingress_adjustment_seconds=double(recording_clock->ingress_adjustment_seconds);
                    }
                }
                record(block);
            };
            // Keep the capture clock independently of the one-shot IQ timestamp.
            // Frames skipped during an unassigned tuning interval still advance it.
            std::optional<CaptureDate> tuning_clock;
            std::uint64_t tuning_clock_frame = 0;
            std::uint64_t stream_origin = 0;
            bool stream_begun = false;
            std::optional<std::uint64_t> tuning_generation;
            bool short_fm_if = false;
            int capture_correction_ms = 0;
            bool tuning_gap = false;
            std::optional<double> pass_end;
            double closed_pass_end=0;
            std::optional<std::uint64_t> closed_pass_generation;
            const auto deliver_iq = [&](std::vector<Sample> iq) {
                IqQueue::Item packet;
                packet.tuning_generation = tuning_generation;
                packet.carrier_acquisition = converter.carrier_acquisition();
                if (pilot_tuner) {
                    pilot_tuner->observe(iq, stop);
                    packet.helper_tuning = pilot_tuner->report();
                }
                if (date) {
                    // An output may need future PCM for filter support. Its
                    // timestamp is the source coordinate, not that future PCM.
                    const auto frame_delta = static_cast<long double>(next_iq) * pcm_per_iq - dated_pcm;
                    packet.utc = capture_utc_time(date->utc_seconds + frame_delta * date->seconds_per_frame);
                    packet.utc_source = date->source;
                    packet.uncertainty_seconds = date->uncertainty_seconds;
                    date.reset();
                }
                next_iq += iq.size();
                if (capture_assembler) {
                    if (packet.utc) {
                        const auto seconds = std::chrono::duration<long double>(packet.utc->time_since_epoch()).count();
                        const auto zero = seconds - capture_assembler->next_sample() / profile.iq_rate_hz();
                        observation_utc_zero = zero >= 0 ? std::optional{static_cast<std::uint64_t>(zero * 65536)}
                                                         : std::nullopt;
                    }
                    capture_assembler->append(iq);
                }
                packet.iq = std::move(iq);
                if (!iq_queue.put(std::move(packet), capture_may_block.load(), stop) && !stop.stop_requested())
                    throw CaptureOverflow("Matrix converted-IQ queue overflowed; input continuity was lost");
            };
            const auto reset_stream = [&] {
                converter.drain_if(deliver_iq,stop);
                if (tuned) tuned({},0);
                observation_utc_zero.reset();
                if (capture_assembler) capture_assembler->gap();
                IqQueue::Item gap;
                gap.discontinuity = true;
                if (!iq_queue.put(std::move(gap), capture_may_block.load(), stop) && !stop.stop_requested())
                    throw CaptureOverflow("Matrix converted-IQ queue overflowed at capture discontinuity");
                converter = CaptureConverter(profile, calibration,Tracking::general,longest_tone_seconds,mixed_short_tones);
                short_fm_if = false;
                if (pilot_tuner) pilot_tuner.emplace(profile, search.carrier_radius_hz, true);
                next_iq = 0;
                stream_begun = false;
                date.reset();
            };
            const auto break_tuning = [&] {
                if (!tuning_gap) reset_stream();
                tuning_gap = true;
                tuning_generation.reset();
                pass_end.reset();
            };
            while (!stop.stop_requested()) {
                auto item = queue.take();
                if (!item) break;
                if (item->discontinuity) {
                    record_boundary(false);
                    recording_clock.reset();recording_clock_frame=0;
                    if (has_tuning) {
                        break_tuning();
                        tuning_clock.reset();
                    } else reset_stream();
                    input_frame = 0;
                    continue;
                }
                if (item->source_frame) input_frame = *item->source_frame;
                if (!has_tuning && !stream_begun) {
                    stream_origin = input_frame;
                    stream_begun = true;
                }
                if(item->date) {recording_clock=item->date;recording_clock_frame=input_frame;}
                if (has_tuning) {
                    if (item->date) {
                        if (tuning_clock && !detail::continuous_capture_date(
                                *tuning_clock, *item->date, input_frame - tuning_clock_frame)) {
                            if(recording_clock)recording_clock->change=CaptureDateChange::discontinuity;
                            break_tuning();
                        }
                        tuning_clock = item->date;
                        tuning_clock_frame = input_frame;
                    }
                    // The callback describes the frequency of the first sample
                    // and the next boundary. Limit chunk size to bound latency;
                    // never pass samples across a boundary under the old dial.
                    const std::size_t tuning_chunk = audio_sample_rate / (pilot_tuner ? 100 : 10);
                    for (std::size_t first = 0; first < item->samples.size() && !stop.stop_requested();) {
                        auto count = std::min(tuning_chunk, item->samples.size() - first);
                        std::optional<audio::TuningSegment> segment;
                        long double utc = 0;
                        double step = 0;
                        if (tuning_clock && input_frame - tuning_clock_frame < 2 * capture_refresh_frames) {
                            step = tuning_clock->seconds_per_frame;
                            utc = tuning_clock->utc_seconds +
                                static_cast<long double>(input_frame - tuning_clock_frame) * step;
                            if (capture_utc_time(utc)) {
                                if (replay) {
                                    segment = item->replay_tuning;
                                    if (segment) segment->offset_hz += first * step * segment->rate_hz_s;
                                }
                                else segment = tuning(static_cast<double>(utc));
                            }
                        }
                        // The scorer can identify a pass after converter
                        // ingress has already reached its end. The same
                        // uninterrupted tuning generation still owns it.
                        if(segment&&tuning_generation&&segment->generation==*tuning_generation&&
                           segment->satellite_pass_end_utc&&std::isfinite(*segment->satellite_pass_end_utc))
                            pass_end=segment->satellite_pass_end_utc;
                        if(pass_end&&utc>=*pass_end&&segment&&tuning_generation&&
                           segment->generation==*tuning_generation&&
                           (closed_pass_generation!=tuning_generation||*pass_end>closed_pass_end+.1)) {
                            // This is ordered behind every real pre-set IQ
                            // packet, distinct from cancellation or a gap.
                            converter.drain_if(deliver_iq,stop);
                            IqQueue::Item end;
                            end.satellite_pass_end_utc=pass_end;
                            if(!iq_queue.put(std::move(end),capture_may_block.load(),stop)&&!stop.stop_requested())
                                throw CaptureOverflow("Matrix pass-end queue overflowed");
                            closed_pass_end=*pass_end;
                            closed_pass_generation=tuning_generation;
                            break_tuning();
                        }
                        bool valid = segment && std::isfinite(segment->offset_hz) &&
                            std::isfinite(segment->rate_hz_s) && std::isfinite(segment->until_utc) &&
                            segment->until_utc > static_cast<double>(utc);
                        if (valid) {
                            if(segment->satellite_pass_end_utc&&std::isfinite(*segment->satellite_pass_end_utc)&&
                               *segment->satellite_pass_end_utc>utc) {
                                pass_end=segment->satellite_pass_end_utc;
                                const auto frames=std::ceil((*pass_end-utc)/step);
                                count=static_cast<std::size_t>(std::min<long double>(count,std::max(1.L,frames)));
                            }
                            const auto frames = std::ceil((static_cast<long double>(segment->until_utc) - utc) / step);
                            count = static_cast<std::size_t>(std::min<long double>(count, std::max(1.L, frames)));
                            if (segment->satellite_if && !if_capable)
                                throw Error("Matrix IF requires 48 kHz USB capture through 19.5 kHz");
                            if (!segment->satellite_if && !af_capable) throw Error(unsupported_band);
                            const double center = (segment->satellite_if?detail::SatelliteIf::center_hz:center_frequency)
                                                  + segment->offset_hz;
                            const double last_center = center + segment->rate_hz_s * (count - 1) * step;
                            const double raw = calibration.raw_hz(center), last_raw = calibration.raw_hz(last_center);
                            valid = raw > 0 && raw < audio_sample_rate / 2. &&
                                last_raw > 0 && last_raw < audio_sample_rate / 2.;
                            if (valid && segment->satellite_if) {
                                // Test the actual translated RF edges, including all
                                // fine carrier hypotheses, in the digitizer's frame.
                                const auto below = segment->if_lsb ? required_above : required_below;
                                const auto above = segment->if_lsb ? required_below : required_above;
                                if (calibration.raw_hz(std::min(center, last_center) - below) < 175 ||
                                    calibration.raw_hz(std::max(center, last_center) + above) > capture_limit)
                                    throw Error(unsupported_band);
                            }
                        }
                        auto recorded_segment=segment;
                        if(recorded_segment) {
                            const auto requested=recorded_segment->capture_correction_ms;
                            const auto limit=audio::max_capture_correction_ms;
                            recorded_segment->capture_correction_ms=tuning_generation==
                                std::optional{recorded_segment->generation}&&!tuning_gap?capture_correction_ms:
                                requested>=-limit&&requested<=limit?requested:0;
                        }
                        if (!valid) {
                            raw_record(std::span(item->samples).subspan(first,count),recorded_segment);
                            break_tuning();
                            input_frame += count;
                        } else {
                            const bool use_fm_if = tracking != Tracking::general && segment->satellite_if;
                            if (tuning_generation && (*tuning_generation != segment->generation ||
                                                      use_fm_if != short_fm_if)) break_tuning();
                            const bool new_stream = tuning_gap || !tuning_generation;
                            if (new_stream) {
                                // Only an acknowledged IF can bypass the narrow
                                // AF image filter. Never splice filter histories.
                                if (use_fm_if) {
                                    converter = CaptureConverter(profile, calibration, tracking,longest_tone_seconds,mixed_short_tones);
                                    short_fm_if = true;
                                }
                                stream_origin = input_frame;
                                // Freeze the date mapping through DATA and quiet. Never
                                // move a dial boundary or change the PCM sample clock.
                                const int ms = segment->capture_correction_ms;
                                constexpr int limit = audio::max_capture_correction_ms;
                                capture_correction_ms = ms >= -limit && ms <= limit ? ms : 0;
                            }
                            if (new_stream || (first == 0 && item->date)) {
                                // After a skipped interval IQ sample zero is
                                // the first *assigned* PCM frame. Keep absolute
                                // frame indices for the dial clock only.
                                date = CaptureDate{utc + .001L * capture_correction_ms, step,
                                                   tuning_clock->source, tuning_clock->uncertainty_seconds};
                                dated_pcm = input_frame - stream_origin;
                            }
                            tuning_generation = segment->generation;
                            tuning_gap = false;
                            const double pilot_offset = pilot_tuner ? pilot_tuner->offset_hz() : 0.;
                            const bool lsb = segment->satellite_if && segment->if_lsb;
                            const auto chunk=std::span(item->samples).subspan(first,count);
                            if(recorded_segment)recorded_segment->capture_correction_ms=capture_correction_ms;
                            const auto applied_center=(segment->satellite_if?detail::SatelliteIf::center_hz:center_frequency)+
                                segment->offset_hz+(lsb?-pilot_offset:pilot_offset);
                            raw_record(chunk,recorded_segment,applied_center);
                            if (tuned && !segment->satellite_if) tuned(chunk,audio_sample_rate);
                            converter.process(chunk, input_frame,
                                (segment->satellite_if?detail::SatelliteIf::center_hz:center_frequency) +
                                    segment->offset_hz + (lsb ? -pilot_offset : pilot_offset), deliver_iq, stop,
                                false, true, segment->rate_hz_s, segment->satellite_if ? &*segment : nullptr,
                                tuned,profile.transmit_audio_center_hz(),!search.track_helper && !search.helper_assistance);
                        }
                        first += count;
                    }
                    continue;
                }
                if (item->date) {
                    date = item->date;
                    dated_pcm = input_frame - stream_origin;
                }
                if (!pilot_tuner) {
                    raw_record(item->samples,{},center_frequency);
                    converter.process(item->samples, input_frame, center_frequency, deliver_iq, stop);
                } else {
                    // Apply a measured correction only to subsequent PCM. Small
                    // chunks bound feedback latency even with a large host packet.
                    constexpr std::size_t tuning_chunk = audio_sample_rate / 100;
                    for (std::size_t first = 0; first < item->samples.size() && !stop.stop_requested();) {
                        const auto count = std::min(tuning_chunk, item->samples.size() - first);
                        raw_record(std::span(item->samples).subspan(first,count),{},
                            center_frequency+pilot_tuner->offset_hz());
                        converter.process(std::span(item->samples).subspan(first, count), input_frame,
                            center_frequency + pilot_tuner->offset_hz(), deliver_iq, stop, false, true);
                        first += count;
                    }
                }
            }
            converter.drain_if(deliver_iq,stop);
            record_boundary(true);
            converted.store(true,std::memory_order_release);
        } catch (...) {
            record_boundary(true);
            converter_failure = worker_error();
            queue.close();
            iq_queue.close();
        }
        iq_queue.close();
    });
    // The OS callback copies only bounded PCM chunks. Translation/resampling,
    // live observation and receiver scoring run on separate native workers.
    std::uint32_t observer_rate=0;
    const auto observe_capture=[&](std::span<const float> pcm,std::uint32_t rate) noexcept {
        if(capture_observer)try {capture_observer(pcm,rate);}catch(...) {}
    };
    if (receive_stage) *receive_stage = ReceiveStage::input;
    try {
        audio::Options capture_options;
        capture_options.capture_channels = channels;
        capture_options.exclusive=exclusive_audio;
        capture_options.capture_monitor=observe_capture;
        if (profile.wide_eme_capture || has_tuning) capture_options.resampling_band = audio::ResamplingBand::wide_audio;
        const bool use_utc = profile.address_mode == AddressMode::utc;
        std::optional<audio::TimePrediction> next_timing;
        CaptureDating dating;
        if (use_utc || has_tuning) {
            capture_options.request_capture_timing = true;
            capture_options.request_host_capture_timing = true;
            // The shared provider publishes timing directly before the
            // corresponding logical PCM callback on this producer thread.
            capture_options.capture_timing = [&](const auto& timing) { next_timing = timing; };
        }
        capture_options.capture_discontinuity = [&] {
            observe_capture({},observer_rate);
            next_timing.reset();
            dating.reset();
            queue.discontinuity(capture_may_block.load(), stop);
        };
        const auto configure_capture = [&](const audio::StreamFormat& format) {
                if (format.logical_rate != audio_sample_rate)
                    throw Error("Matrix requires 48 kHz logical audio capture");
                const auto check_band = [&](const Profile& profile, const Search& search) {
                    const auto guard_hz = double(search.carrier_radius_hz) + search.wide_offset_guard_hz +
                        (profile.sub9() ? 2 * profile.tone_spacing_hz() : 0.);
                    const auto [low_edge, high_edge] = audio_band_edges(profile, center_frequency, guard_hz);
                    if (profile.sub9() && std::max(center_frequency - low_edge, high_edge - center_frequency) > iq_passband_hz)
                        throw Error("Matrix Sub9 carrier search exceeds the qualified ±1.0752 Hz IQ band");
                    if (search.wide_offset_guard_hz > 0 &&
                        (low_edge < profile.capture_audio_low_hz() || high_edge > profile.capture_audio_high_hz() ||
                         std::max(center_frequency - low_edge, high_edge - center_frequency) >
                             std::min(iq_passband_hz, double(profile.capture_iq_edge_hz()))))
                        throw Error("Matrix wide-offset search exceeds the qualified audio conversion band");
                    const auto required_low = search.helper_assistance
                        ? std::min(low_edge, helper::low_pilot_frequency_hz - search.carrier_radius_hz) : low_edge;
                    const auto required_high = search.helper_assistance
                        ? std::max(high_edge, helper_high_audio_hz + search.carrier_radius_hz) : high_edge;
                    required_below = std::max(required_below, center_frequency - required_low);
                    required_above = std::max(required_above, required_high - center_frequency);
                    const auto raw_high = calibration.raw_hz(required_high);
                    if (calibration.raw_hz(required_low) < 175 || !(format.usable_passband_hz >= raw_high) ||
                        (profile.wide_eme_capture && !(raw_high < format.hardware_rate / 2.))) {
                        // A tracked IF has a different physical centre, known only
                        // once the corresponding dial segment has been acknowledged.
                        if (!has_tuning) throw Error(unsupported_band);
                        af_capable=false;
                    }
                };
                check_band(profile, search);
                for (const auto& alt : alternatives) check_band(alt.profile, alt.search);
                if_capable=format.hardware_rate>=audio_sample_rate && format.usable_passband_hz>=19500;
                capture_limit=std::min<double>(format.usable_passband_hz,audio_sample_rate/2.);
                capture_may_block.store(format.capture_callback_may_block);
                configured.store(true, std::memory_order_release);
                observer_rate=format.hardware_rate;
                observe_capture({},observer_rate);
                if (ready) ready();
            };
        if (replay) {
            auto format = replay->format;
            format.capture_callback_may_block = true;
            configure_capture(format);
            bool ended = false;
            std::optional<std::uint64_t> next_frame;
            std::optional<CaptureDate> replay_date;
            std::uint64_t replay_date_frame = 0;
            replay->read([&](const RecordedCapture& block) {
                if (stop.stop_requested()) return;
                if (ended) throw Error("Matrix replay supplied samples after its capture end");
                if (!(block.seconds_per_frame > 0) || !std::isfinite(block.seconds_per_frame) ||
                    std::abs(block.seconds_per_frame * audio_sample_rate - 1.) > .001 ||
                    (block.uncertainty_seconds && (!std::isfinite(*block.uncertainty_seconds) ||
                                                  *block.uncertainty_seconds < 0)) ||
                    (block.timing_revision && block.clock_discontinuity) ||
                    !std::isfinite(block.ingress_adjustment_seconds))
                    throw Error("Invalid Matrix replay capture timing");
                if (std::ranges::any_of(block.pcm, [](float x) { return !std::isfinite(x); }))
                    throw Error("Invalid Matrix replay PCM");
                if (block.discontinuity || block.clock_discontinuity) {
                    observe_capture({}, observer_rate);
                    next_frame.reset();
                    replay_date.reset();
                    if (!queue.discontinuity(true, stop) && !stop.stop_requested())
                        throw CaptureOverflow("Matrix replay discontinuity queue closed");
                }
                if (block.ended) {
                    if (!block.pcm.empty()) throw Error("Matrix replay end contains PCM");
                    ended = true;
                    return;
                }
                if (block.pcm.empty()) return;
                if ((next_frame && *next_frame != block.first_frame) ||
                    block.pcm.size() > std::numeric_limits<std::uint64_t>::max() - block.first_frame)
                    throw Error("Matrix replay sample coordinates are discontinuous");
                next_frame = block.first_frame + block.pcm.size();
                std::optional<CaptureDate> date;
                if (block.utc_seconds) {
                    if (!capture_utc_time(*block.utc_seconds) ||
                        (block.utc_source != CaptureUtcSource::provider_timestamp &&
                         block.utc_source != CaptureUtcSource::ingress_estimate))
                        throw Error("Invalid Matrix replay UTC source");
                    date = CaptureDate{*block.utc_seconds, block.seconds_per_frame,
                        block.utc_source, block.uncertainty_seconds,
                        block.clock_discontinuity ? CaptureDateChange::discontinuity :
                        block.timing_revision ? CaptureDateChange::ingress_revision : CaptureDateChange::observation,
                        block.ingress_adjustment_seconds};
                    // The journal dates every writer row. Repeated points on
                    // one affine clock are the same observation, not thousands
                    // of independent clock changes held by a calendar bank.
                    if (replay_date && !block.timing_revision && !block.clock_discontinuity &&
                        date->source == replay_date->source &&
                        date->seconds_per_frame == replay_date->seconds_per_frame &&
                        date->uncertainty_seconds == replay_date->uncertainty_seconds &&
                        block.first_frame >= replay_date_frame &&
                        block.first_frame - replay_date_frame < capture_refresh_frames &&
                        std::abs(date->utc_seconds - replay_date->utc_seconds -
                            static_cast<long double>(block.first_frame - replay_date_frame) *
                                date->seconds_per_frame) < .000001L)
                        date.reset();
                    else {
                        replay_date = date;
                        replay_date_frame = block.first_frame;
                    }
                } else {
                    if (block.utc_source != CaptureUtcSource::unavailable || block.timing_revision)
                        throw Error("Undated Matrix replay contains clock metadata");
                    if (replay_date) {
                        // An explicitly undated journal interval revokes the
                        // previous clock. It cannot inherit that old UTC just
                        // because a normal live source would extrapolate it.
                        replay_date.reset();
                        observe_capture({}, observer_rate);
                        if (!queue.discontinuity(true, stop) && !stop.stop_requested())
                            throw CaptureOverflow("Matrix replay clock-loss queue closed");
                    }
                }
                observe_capture(block.pcm, observer_rate);
                if (!queue.replay(block, date, stop) && !stop.stop_requested())
                    throw CaptureOverflow("Matrix replay capture queue closed");
            }, stop);
        } else {
            audio::capture(audio_sample_rate, std::string(device),
                [&](std::span<const float> samples) {
                    if (stop.stop_requested()) return false;
                    const auto date = (use_utc || has_tuning) ?
                        dating.observe(samples.size(), std::exchange(next_timing, std::nullopt), has_tuning,
                                       calibration.source_step()) : std::nullopt;
                    return queue.put(samples, date, capture_may_block.load(), stop);
                }, stop, configure_capture, capture_options);
        }
        if(observer_rate)observe_capture({},0);
        observer_rate=0;
        input_terminated.store(true, std::memory_order_release);
        queue.close();
    } catch (...) {
        const char* overrun = nullptr;
        bool provider_stopped = false;
        try {
            throw;
        } catch (const CaptureOverflow&) {
            // Already classified. Preserve the original exception below.
        } catch (const Error& error) {
            const std::string_view message = error.what();
            // Native, host and virtual audio use this exact Error on a
            // cooperative stop. A concurrent stop alone cannot excuse a
            // device fault. A worker error still takes precedence below.
            provider_stopped = !replay && stop.stop_requested() && message == "audio operation cancelled";
            if (message == "audio capture overrun" || message == "host capture overrun")
                overrun = error.what();
            // The device may disappear without issuing a discontinuity.
            // Drain only the continuous prefix it already delivered, then
            // surface its error even if a word was recovered.
            if (!overrun && profile.satellite_channel && !stop.stop_requested())
                input_terminated.store(true, std::memory_order_release);
        } catch (...) {}
        if(observer_rate)observe_capture({},0);
        queue.close();
        if (converter_worker.joinable()) converter_worker.join();
        if (tuned) tuned({},0);
        iq_queue.close();
        if (scorer_worker.joinable()) scorer_worker.join();
        observation_queue.close();
        if (observation_worker.joinable()) observation_worker.join();
        check_workers();
        if (overrun) throw CaptureOverflow(overrun);
        if (provider_stopped && receive_stage) *receive_stage = ReceiveStage::stopped;
        throw;
    }
    if (converter_worker.joinable()) converter_worker.join();
    if (tuned) tuned({},0);
    iq_queue.close();
    if (scorer_worker.joinable()) scorer_worker.join();
    observation_queue.close();
    if (observation_worker.joinable()) observation_worker.join();
    check_workers();
    if (!configured.load(std::memory_order_acquire))
        throw Error("Matrix audio capture did not report its negotiated format");
    if (queue.overflowed()) {
        throw CaptureOverflow("Matrix capture queue overflowed; input continuity was lost");
    }
    if (iq_queue.overflowed()) {
        if (receive_stage) *receive_stage = ReceiveStage::conversion;
        throw CaptureOverflow("Matrix converted-IQ queue overflowed; input continuity was lost");
    }
    if (stop.stop_requested() || !input_terminated.load(std::memory_order_acquire)) {
        if (receive_stage && stop.stop_requested()) *receive_stage = ReceiveStage::stopped;
        throw Error("Matrix capture stopped before completion");
    }
    if (receive_stage) *receive_stage = ReceiveStage::scoring;
    publish();
    if (receive_stage) *receive_stage = ReceiveStage::finished;
}

void transmit(const Profile& profile, const Crypto& key, std::uint64_t ordinal,
              std::uint16_t payload, std::string_view device, float amplitude,
              std::stop_token stop, const Observe& observe, const ObserveTone& observe_tone,
              const PlaybackProgress& observe_progress, double playback_gain) {
    const std::array payloads{payload};
    transmit(profile, key, ordinal, payloads, device, amplitude, stop, observe, observe_tone, observe_progress, playback_gain);
}

namespace {
// One owner per public transmission, including calibrated routes which
// delegate to direct playback. Release immediately after drain or abort,
// before a scope observer or lookahead worker can delay shutdown.
class PlaybackGate {
    const audio::ChannelMode channels_;
    bool armed_ = false, finished_ = false;
    std::optional<UtcTime> wall_anchor_;
    std::chrono::steady_clock::time_point steady_anchor_{}, last_block_{};
    bool have_block_ = false;
    bool simulated_clock_=false;
    std::uint64_t clock_epoch_=0;
    const station_clock::Source* clock_source_=nullptr;
    static UtcTime wall_now() {
        return std::chrono::time_point_cast<std::chrono::nanoseconds>(station_clock::now());
    }
    void check_clock(bool block) {
        if (!power.window || !wall_anchor_) return;
        using namespace std::chrono;
        const auto wall = wall_now();
        const auto steady = steady_clock::now();
        const auto drift = (wall - *wall_anchor_) - duration_cast<nanoseconds>(steady - steady_anchor_);
        const auto source=station_clock::endpoint();
        if (bool(source)!=simulated_clock_||source.get()!=clock_source_||(source&&source->epoch()!=clock_epoch_)||
            (!simulated_clock_&&abs(drift)>seconds(1)) || wall >= power.window->latest_end ||
            (block && have_block_ && steady - last_block_ > seconds(3)))
            throw Error("Matrix scheduled playback lost its UTC window or audio clock.");
        if (block) { have_block_ = true; last_block_ = steady; }
    }
    void finish() {
        if (!std::exchange(finished_, true) && power.finish) power.finish();
    }
    void cleanup() noexcept {
        try { finish(); } catch (...) { /* Preserve the initiating failure. */ }
    }
public:
    const TransmitPower& power;
    PlaybackGate(const TransmitPower& setting, audio::ChannelMode channels) : channels_(channels), power(setting) {}
    PlaybackGate(const PlaybackGate&) = delete;
    ~PlaybackGate() { cleanup(); }

    void ready(const Profile& profile, std::size_t helper_lead, std::stop_token stop,
               std::size_t words, bool noise, std::size_t helper_tail = 0) {
        using namespace std::chrono;
        if (power.window && (noise || profile.address_mode != AddressMode::utc || !words))
            throw Error("Matrix scheduled transmission requires a finite UTC message.");
        if (!power.ready && !power.window) return;
        if (armed_) throw Error("Matrix audio output was reopened during transmission.");
        // The SO-50 serial worker must wake the relay first. It approaches
        // a sparse DATA opening in verified RX, before taking the PTT lease.
        const bool serial_approach = power.so50_activation && power.window && profile.mfsk_sparse_utc;
        const bool prepared_window = power.window && bool(power.window->launch_authorized);
        const auto preflight = [&](bool preparing = false) {
            if (!power.window) return;
            const auto actual = wall_now();
            const auto& window = *power.window;
            const auto now = preparing ? std::max(actual, window.earliest) : actual;
            if (now < window.earliest)
                throw Error("Matrix scheduled transmission has not reached its satellite window.");
            const auto helper = nanoseconds(helper_lead * profile.iq_sample_period_ns());
            const auto lead = ceil<nanoseconds>(duration<double>(audio::minimum_lead_seconds())) + milliseconds(50);
            if (now < UtcTime{} || lead < nanoseconds::zero() || helper < nanoseconds::zero() ||
                lead + helper > UtcTime::max() - now)
                throw Error("Invalid Matrix scheduled UTC window.");
            const auto data_start = utc_data_start_at_or_after(now + lead + helper, profile);
            check_transmit_window(window, profile, data_start - helper, data_start,
                                  utc_transmit_word_address(profile, data_start, 0), words, helper_tail);
        };
        preflight(prepared_window);
        if (power.window) {
            wall_anchor_ = wall_now();
            steady_anchor_ = steady_clock::now();
            if(auto source=station_clock::endpoint()) {
                simulated_clock_=true;clock_epoch_=source->epoch();
                clock_source_=source.get();
            } else {simulated_clock_=false;clock_epoch_=0;clock_source_=nullptr;}
        }
        if (prepared_window) {
            // Opening the PCM device can take seconds on a physical rig.
            // Do that ahead of the reservation and wait here without PTT.
            // The GUI publishes permission only after its opening-time
            // geometry check. Keep checking UTC while waiting for it.
            while (!stop.stop_requested()) {
                check_clock(false);
                preflight(true);
                if (wall_now() >= power.window->earliest &&
                    power.window->launch_authorized->load(std::memory_order_acquire))break;
                execution::sleep_for(simulated_clock_ ? microseconds(100) : milliseconds(10));
            }
            if (stop.stop_requested())throw Error("Matrix scheduled preparation cancelled before PTT.");
            preflight();
        }
        const bool raw_long_opening=audio::minimum_lead_seconds()==0.&&
            profile.utc_opening_period()>seconds(3);
        if (power.ready && !serial_approach && profile.address_mode == AddressMode::utc &&
            ((!prepared_window&&audio::minimum_lead_seconds()==0.) || raw_long_opening || profile.mfsk_sparse_utc)) {
            // Output negotiation and GUI permission can finish just after a
            // sparse opening. Approach its next grid in RX, keeping the PTT
            // lease for readiness and PCM delivery. SO-50 does this in its
            // serial activation sequence instead.
            const auto source=station_clock::endpoint();
            const auto epoch=source?source->epoch():0;
            const auto lead=nanoseconds(helper_lead*profile.iq_sample_period_ns())+
                ceil<nanoseconds>(duration<double>(audio::minimum_lead_seconds()));
            const auto allowance=milliseconds(profile.mfsk_sparse_utc?1000:500);
            const auto target_for=[&](UtcTime now) {
                return utc_data_start_at_or_after(now+lead+allowance,profile);
            };
            auto opening=target_for(wall_now());
            while (!stop.stop_requested()) {
                if(station_clock::endpoint()!=source||(source&&source->epoch()!=epoch))
                    throw Error("Matrix clock changed while approaching UTC opening.");
                check_clock(false);
                preflight();
                if(prepared_window&&!power.window->launch_authorized->load(std::memory_order_acquire))
                    throw Error("Matrix scheduled launch authorization was withdrawn before PTT.");
                const auto now=wall_now();
                const auto delay=opening-lead-allowance-now;
                if(delay<=nanoseconds::zero()) {
                    // A delayed host or accelerated clock may have crossed
                    // this grid. Approach the fresh opening before keying.
                    if(utc_data_start_at_or_after(now+lead+milliseconds(50),profile)>opening) {
                        opening=target_for(now);
                        continue;
                    }
                    break;
                }
                const auto poll=source?microseconds(100):milliseconds(20);
                execution::sleep_for(std::min(delay,duration_cast<nanoseconds>(poll)));
            }
            if(stop.stop_requested())throw Error("Matrix playback cancelled while approaching UTC opening.");
            preflight();
        }
        if(prepared_window&&!power.window->launch_authorized->load(std::memory_order_acquire))
            throw Error("Matrix scheduled launch authorization was withdrawn before PTT.");
        if (!power.ready) { armed_ = true; return; }
        if (stop.stop_requested() || !power.ready(stop) || stop.stop_requested())
            throw Error("Matrix transmitter did not confirm readiness.");
        armed_ = true;
        check_clock(false);
        preflight();
    }

    template<class Render, class Format>
    void play(std::string_view device, Render&& render, std::stop_token stop, Format&& format, double gain) {
        if ((power.ready || power.heartbeat || power.finish) &&
            !(power.ready && power.heartbeat && power.finish))
            throw Error("Matrix playback interlock is incomplete.");
        std::optional<virtual_radio::ScopedOperatorPtt> virtual_ptt;
        try {
            auto on_format=[&](const audio::StreamFormat& info) {
                std::forward<Format>(format)(info);
                if(stop.stop_requested())throw Error("Matrix playback cancelled before virtual PTT.");
                if(device==virtual_radio::device_id)virtual_ptt.emplace(true);
            };
            audio::playback(audio_sample_rate, std::string(device), [&](std::span<float> output) {
                if (power.ready && !armed_) throw Error("Matrix audio output is not ready.");
                const auto count = render(output);
                // Check just before returning PCM. A stalled renderer or
                // observer must not send a stale block after losing control.
                if (count && power.heartbeat && (stop.stop_requested() || !power.heartbeat()))
                    throw Error("Matrix transmitter lost readiness during playback.");
                if (count) check_clock(true);
                return count;
            }, stop, std::move(on_format), gain, channels_);
        } catch (...) {
            cleanup();
            throw;
        }
        finish();
    }
};

void transmit_direct(Profile profile, const Crypto& key, std::uint64_t ordinal,
                     std::span<const std::uint16_t> payloads, std::string_view device,
                     float amplitude, std::stop_token stop, const Observe& observe, const ObserveTone& observe_tone,
                     const PlaybackProgress& observe_progress, double playback_gain,
                     unsigned inter_message_quiet_slots, bool noise, const ObservePlaybackFhss& observe_fhss,
                     const std::optional<CarrierSettings>& carrier, bool calibrated,
                     PlaybackGate& gate) {
    const auto& courtesy = gate.power;
    profile.validate();
    const bool use_utc = profile.address_mode == AddressMode::utc;
    if (!noise) {
        validate_transmit_words(profile, payloads, inter_message_quiet_slots, key.has_private_confidentiality());
        if (!use_utc) validate_transmit_address(profile, ordinal, payloads.size());
    }
    audio::Options options;
    options.transmit_gain = playback_gain;
    audio::validate_option_values(options);
    if (!std::isfinite(amplitude) || amplitude <= 0 || amplitude > 1)
        throw Error("Matrix transmit amplitude must be in (0, 1]");
    if (profile.fm_compact != courtesy.fm_audio)
        throw Error("Compact Matrix FM-D and its FM exciter must be used together.");
    if (profile.so131_narrow && !noise && !courtesy.so131_compensation)
        throw Error("SO-131 narrow DATA requires the direct USB-D precompensator.");
    std::optional<satellite::So131Precompensation> so131;
    if (courtesy.so131_compensation) {
        if (noise || carrier || courtesy.fm_audio)
            throw Error("SO-131 compensation requires direct Matrix DATA without Helper.");
        so131.emplace(detail::so131_precompensation(profile,true));
    }
    if (courtesy.fm_audio &&
        (noise || calibrated || carrier || !profile.coded_mfsk || profile.hopping ||
         profile.fhss.enabled() || profile.guarded_hops() || profile.transmit_audio_center_hz() != fm::audio_center_hz ||
         (courtesy.window && !courtesy.window->audio_offsets_hz.empty())))
        throw Error("FM-D Matrix transmit requires uncalibrated coded MFSK without Helper, carrier, FHSS, or audio tuning.");
    if (!std::isfinite(courtesy.edge_ramp_seconds) || courtesy.edge_ramp_seconds < 0 ||
        courtesy.edge_ramp_seconds > .1)
        throw Error("Matrix transmission edge ramp is outside its supported range.");
    std::vector<std::optional<AudioWaveform>> waveforms;
    std::vector<std::uint8_t> phases;
    // Only the current word is retained for unbounded playback. Its single-use
    // key cannot be reused by a later session, even if the clock rolls back.
    const bool streamed = !noise && payloads.size() > max_transmit_words;
    const auto reservation_owner = use_utc && streamed ? std::make_shared<const StreamReservationOwner>(
        streamed_reservation_words(profile, payloads, 0)) : nullptr;
    const auto reservation_fingerprint = reservation_owner ? transmit_reservation_fingerprint(key) : Bytes{};
    const auto prepared_words = noise || streamed ? std::size_t{1} : payloads.size();
    waveforms.reserve(prepared_words);
    if (courtesy.enabled()) phases.reserve(prepared_words);
    std::optional<std::uint64_t> opening;
    std::uint64_t prepared_address = ordinal;
    std::uint64_t active_first_frame = 0, active_after_frame = 0;
    std::vector<float> edge_ramp;
    std::size_t first_active_word = 0, after_active_word = 0;
    if (!noise && courtesy.edge_ramp_seconds > 0) {
        const auto first = std::ranges::find_if(payloads, [](auto word) { return word != quiet_transmit_slot; });
        const auto last = std::find_if(payloads.rbegin(), payloads.rend(),
                                       [](auto word) { return word != quiet_transmit_slot; });
        if (first != payloads.end()) {
            first_active_word = static_cast<std::size_t>(first - payloads.begin());
            const auto last_active_word = payloads.size() - static_cast<std::size_t>(last - payloads.rbegin()) - 1;
            after_active_word = last_active_word + 1;
            const auto count = static_cast<std::size_t>(std::llround(courtesy.edge_ramp_seconds * audio_sample_rate));
            edge_ramp.resize(count);
            for (std::size_t i = 0; i < count; ++i)
                edge_ramp[i] = static_cast<float>(.5 - .5 * std::cos(std::numbers::pi * double(i) / count));
        }
    }
    const auto update_edge_bounds = [&] {
        if (edge_ramp.empty()) return;
        active_first_frame = detail::pcm_frame_at_iq(profile, profile.word_offset(prepared_address, first_active_word));
        active_after_frame = detail::pcm_frame_at_iq(profile, profile.word_offset(prepared_address, after_active_word));
    };
    std::optional<PlaybackMonitor> monitor;
    std::optional<PlaybackProgressReporter> progress;
    std::optional<PlaybackCarrier> playback_carrier;
    std::optional<detail::TransmissionWordContext> tone_context;
    std::optional<detail::PlaybackTuning> tuning;
    std::optional<detail::FmExciter> fm_exciter;
    if (courtesy.fm_audio) fm_exciter.emplace();
    double tuning_start=0.;
    std::array<double,1024> correction;
    if(courtesy.window&&!courtesy.window->audio_offsets_hz.empty()) {
        if(!use_utc||noise||calibrated||carrier||!profile.coded_mfsk||profile.hopping||profile.fhss.enabled())
            throw Error("Unsupported Matrix TX tuning configuration.");
        tuning.emplace(*courtesy.window);
    }
    double data_gain = amplitude;
    const auto prepare = [&](std::uint64_t address, std::optional<std::uint64_t> opening_address = {}) {
        if (so131) so131->reset();
        prepared_address = address;
        update_edge_bounds();
        opening = opening_address;
        if(tuning) {
            if(!opening)throw Error("Missing Matrix TX tuning time.");
            tuning_start=std::chrono::duration<double>(
                utc_opening_time(*opening,profile)-courtesy.window->earliest).count();
        }
        playback_carrier.reset();
        // For FM, amplitude controls the deviation at the exciter output.
        // Keep a unit analytic envelope for both prepared and streamed words.
        data_gain = courtesy.fm_audio ? 1. : amplitude;
        if (carrier) {
            const auto when = opening_address ? utc_opening_time(*opening_address, profile) :
                std::chrono::time_point_cast<std::chrono::nanoseconds>(station_clock::now());
            const auto samples = noise ? std::nullopt : std::optional{profile.word_offset(address, payloads.size())};
            playback_carrier.emplace(profile, carrier, address, samples, when, noise ? Crypto::amateur() : key);
            const auto required = amplitude * (1 + playback_carrier->peak());
            if (!std::isfinite(required)) throw Error("Invalid Matrix carrier peak.");
            if (calibrated && required > 1.)
                throw Error("Matrix DATA and Helper exceed the calibrated peak drive limit.");
            if (calibrated && required * playback_gain > 1.)
                throw Error("Selected TX Volume exceeds the calibrated Matrix peak drive limit. Lower TX Volume.");
            if (!calibrated) data_gain = amplitude / (1 + playback_carrier->peak());
        }
        waveforms.clear();
        phases.clear();
        tone_context.emplace(profile, key, address, opening_address, payloads, noise);
        for (std::size_t i = 0; i < prepared_words; ++i) {
            if (stop.stop_requested()) throw Error("Matrix transmission stopped");
            if (!noise && payloads[i] == quiet_transmit_slot) {
                waveforms.emplace_back(std::nullopt);
                if (courtesy.enabled()) phases.push_back(0);
                continue;
            }
            const auto word = tone_context->prepare(i);
            if (courtesy.enabled()) phases.push_back(word.schedule.tones.front().phase_quarters);
            const auto carrier_frame = profile.fhss.enabled() || profile.smooth_tones()
                ? detail::pcm_frame_at_iq(profile, profile.word_offset(address, i)) : 0;
            waveforms.emplace_back(std::in_place, profile, word.schedule, word.payload,
                                   static_cast<float>(data_gain), carrier_frame, word.adjacent);
        }
        monitor.emplace(profile, key, address, payloads, 0, stop, observe, observe_tone, true, opening_address, noise);
    };
    const auto publish_schedule = [&] {
        // UTC preparation can retry with a different opening phase. Only
        // publish progress for the schedule actually committed to playback.
        progress.emplace(observe_progress, detail::pcm_frame_at_iq(profile, profile.word_offset(prepared_address, payloads.size())),
                         bool(observe_fhss) && profile.fhss.enabled());
        if (observe_fhss && profile.fhss.enabled())
            observe_fhss(key, {prepared_address, opening, 0, 0, noise ? 0 : payloads.size()});
    };
    if (!use_utc) { prepare(ordinal); publish_schedule(); }
    std::size_t word_index = 0;
    std::size_t word_cursor = 0;
    detail::PlaybackPower playback(courtesy, audio_sample_rate);
    gate.play(device,
        [&](std::span<float> output) {
            if (stop.stop_requested()) return std::size_t{0};
            if (!monitor) throw Error("Matrix audio playback did not report its negotiated format");
            std::size_t produced = 0;
            while (produced < output.size() && (noise || word_index < payloads.size())) {
                if (word_index > (std::numeric_limits<std::uint64_t>::max() - prepared_address) / profile.address_step())
                    throw Error("Matrix transmission word address overflow.");
                const auto word_address = prepared_address + word_index * profile.address_step();
                const auto word_frames = profile.audio_samples(profile.word_samples(word_address));
                if ((noise || streamed) && !word_cursor && word_index) {
                    if (stop.stop_requested()) break;
                    if (reservation_owner) {
                        if (!opening) throw Error("Matrix UTC DATA reservation has no opening.");
                        const auto start = utc_opening_time(*opening, profile);
                        const auto reserved = streamed_reservation_words(profile, payloads, word_index);
                        const auto samples = profile.word_offset(prepared_address, reserved);
                        const auto end = start + std::chrono::nanoseconds(static_cast<std::chrono::nanoseconds::rep>(samples) *
                                                                          profile.iq_sample_period_ns());
                        reserve_utc_transmit_address(profile, reservation_fingerprint, reserved,
                                                     start, end, reservation_owner, true);
                    }
                    if (streamed && payloads[word_index] == quiet_transmit_slot) {
                        waveforms.front().reset();
                    } else {
                        const auto word = tone_context->prepare(word_index);
                        if (courtesy.enabled()) phases.front() = word.schedule.tones.front().phase_quarters;
                        const auto carrier_frame = profile.fhss.enabled() || profile.smooth_tones()
                            ? detail::pcm_frame_at_iq(profile, profile.word_offset(prepared_address, word_index)) : 0;
                        waveforms.front().emplace(profile, word.schedule, word.payload, static_cast<float>(data_gain),
                                                  carrier_frame, word.adjacent);
                    }
                }
                auto destination = output.subspan(produced);
                const auto& waveform = waveforms[noise || streamed ? 0 : word_index];
                std::span<const double> phase;
                if(tuning&&waveform) {
                    const auto first=detail::pcm_frame_at_iq(profile,profile.word_offset(prepared_address,word_index));
                    const auto n=std::min({destination.size(),correction.size(),word_frames-word_cursor});
                    for(std::size_t j=0;j<n;++j)
                        correction[j]=tuning->phase(tuning_start+double(first+word_cursor+j)/audio_sample_rate);
                    phase=std::span(correction).first(n);
                    destination=destination.first(n);
                }
                if (!waveform && so131) so131->reset();
                const auto count = waveform ? (so131
                    ? detail::render_so131(*so131,*waveform,destination,word_cursor,phase)
                    : fm_exciter
                    ? fm_exciter->render(*waveform, destination, word_cursor, amplitude)
                    : waveform->render(destination, word_cursor, phase)) :
                    std::min(destination.size(), word_frames - word_cursor);
                if (!waveform) std::ranges::fill(destination.first(count), 0.f);
                if (waveform && playback_carrier) {
                    const auto first = detail::pcm_frame_at_iq(profile, profile.word_offset(prepared_address, word_index));
                    constexpr double taper_frames = .004 * audio_sample_rate;
                    for (std::size_t i = 0; i < count; ++i) {
                        double gain = data_gain;
                        const auto position = word_cursor + i;
                        if (!noise && word_index && payloads[word_index - 1] == quiet_transmit_slot && position < taper_frames)
                            gain *= .5 - .5 * std::cos(std::numbers::pi * position / taper_frames);
                        const auto remaining = word_frames - 1 - position;
                        if (word_index + 1 < payloads.size() && payloads[word_index + 1] == quiet_transmit_slot &&
                            remaining < taper_frames)
                            gain *= .5 - .5 * std::cos(std::numbers::pi * remaining / taper_frames);
                        destination[i] += static_cast<float>(gain * playback_carrier->sample(first + position));
                    }
                }
                playback.refresh();
                // FM-D carries information in instantaneous deviation, so a
                // Matrix RF courtesy envelope would change modulation depth,
                // not the FM transmitter's RF output power. Leave the
                // canonical DATA deviation intact in this mode.
                if (waveform && playback.active() && !fm_exciter) {
                    const detail::PowerEnvelope envelope(courtesy.envelope(), phases[noise || streamed ? 0 : word_index]);
                    for (std::size_t i = 0; i < count; ++i)
                        destination[i] *= static_cast<float>(playback.mix(envelope.gain(word_cursor + i, word_frames), i));
                }
                if (!edge_ramp.empty() && waveform) {
                    const auto word_first = detail::pcm_frame_at_iq(profile, profile.word_offset(prepared_address, word_index));
                    const auto first_frame = word_first + word_cursor;
                    const auto after_frame = first_frame + count;
                    const bool rising = first_frame < active_first_frame + edge_ramp.size() &&
                                        after_frame > active_first_frame;
                    const auto falling_first = active_after_frame > edge_ramp.size() ?
                        active_after_frame - edge_ramp.size() : active_first_frame;
                    const bool falling = after_frame > falling_first &&
                                         first_frame < active_after_frame;
                    if (rising || falling) {
                        for (std::size_t i = 0; i < count; ++i) {
                            const auto frame = first_frame + i;
                            float gain = 1.f;
                            if (rising && frame >= active_first_frame && frame - active_first_frame < edge_ramp.size())
                                gain = edge_ramp[static_cast<std::size_t>(frame - active_first_frame)];
                            if (falling && frame < active_after_frame && active_after_frame - frame <= edge_ramp.size())
                                gain = std::min(gain, edge_ramp[static_cast<std::size_t>(active_after_frame - frame - 1)]);
                            destination[i] *= gain;
                        }
                    }
                }
                playback.advance(count);
                produced += count;
                word_cursor += count;
                if (word_cursor == word_frames) {
                    if (word_index == std::numeric_limits<std::size_t>::max())
                        throw Error("Matrix transmission word index overflow");
                    ++word_index;
                    word_cursor = 0;
                } else if (!count) {
                    throw Error("Matrix audio waveform made no progress.");
                }
            }
            monitor->append(output.first(produced));
            progress->append(produced);
            return produced;
        }, stop,
        [&](const audio::StreamFormat& format) {
            auto [low_edge, high_edge] = audio_band_edges(profile, profile.transmit_audio_center_hz());
            if (so131) {
                const auto [low,high]=detail::so131_command_band(profile);
                low_edge=profile.transmit_audio_center_hz()+low;
                high_edge=profile.transmit_audio_center_hz()+high;
            }
            if(tuning) {
                const auto [lo,hi]=std::ranges::minmax(courtesy.window->audio_offsets_hz);
                low_edge+=lo;
                high_edge+=hi;
            }
            if (format.logical_rate != audio_sample_rate ||
                low_edge < 175 || format.usable_passband_hz < high_edge)
                throw Error("Selected audio device cannot pass the configured Matrix transmit band");
            gate.ready(profile, 0, stop, payloads.size(), noise);
            // Adaptive coded-FSK transitions are part of the waveform for
            // every transmitter. Do not condition them on radio identity,
            // drive setting or a margin-dependent callback.
            std::optional<UtcTime> committed;
            if (use_utc)
                committed=schedule_utc_transmission(profile, noise ? nullptr : &key, noise ? 1 : payloads.size(), 0, stop,
                                          prepare, reservation_owner, courtesy.window ? &*courtesy.window : nullptr,
                                          0);
            if (playback_carrier && format.usable_passband_hz < playback_carrier->high_hz())
                throw Error("Selected audio device cannot pass the configured Matrix carrier band");
            if (use_utc) {
                publish_schedule();
                if(courtesy.observe_data_start)courtesy.observe_data_start(*committed);
            }
        }, playback_gain);
    if (monitor) monitor->finish();
}
}

void transmit(const Profile& profile, const Crypto& key, std::uint64_t ordinal,
              std::span<const std::uint16_t> payloads, std::string_view device,
              float amplitude, std::stop_token stop, const Observe& observe, const ObserveTone& observe_tone,
              const PlaybackProgress& observe_progress, double playback_gain, unsigned inter_message_quiet_slots,
              const ObservePlaybackFhss& observe_fhss, const std::optional<CarrierSettings>& carrier,
              TransmitPower courtesy, audio::ChannelMode channels) {
    PlaybackGate gate(courtesy, channels);
    transmit_direct(profile, key, ordinal, payloads, device, amplitude, stop, observe,
                    observe_tone, observe_progress, playback_gain, inter_message_quiet_slots, false, observe_fhss,
                    carrier, false, gate);
}

namespace {
struct RadioMeasures {
    double mean_watts = 0;
    double sampled_peak_watts = 0;
    double reconstructed_pep_watts = 0;
};

// Reuse one flat cell per (position, phase) and rotate only the
// samples near physical tone joins. Measurement uses exactly the same
// lookup as playback with the stationary interior shortened.
struct RollingCells {
    std::vector<std::uint16_t> ids;
    std::vector<DataTone> tones;
    DataTone previous{}, next{};
    unsigned support = 0;

    Sample sample(const Profile& profile, std::span<const Sample> iq, std::size_t index,
                  std::size_t duration) const {
        const auto slot = index / duration;
        const auto id = ids[slot];
        if (!id) return {};
        const auto flat = iq[std::size_t(id) * cell_samples + index % cell_samples];
        const auto local = index % duration;
        if (local >= support && duration - local >= support) return flat;
        const bool following = local < support;
        const auto other = following ? (slot ? tones[ids[slot - 1]] : previous) :
            (slot + 1 < ids.size() ? tones[ids[slot + 1]] : next);
        if (other.position == grid_positions) return flat; // quiet or a finite train edge
        const auto here = tones[id];
        return flat * Sample(detail::rolling_rotation(profile, following ? other : here, following ? here : other,
                                                      following, unsigned(following ? local : duration - local)));
    }
};

template<class Read, class Visit>
void for_each_upsampled(std::size_t source_size, std::uint32_t iq_rate, std::stop_token stop, Read&& read, Visit&& visit) {
    audio::Resampler real(iq_rate, audio_sample_rate);
    audio::Resampler imag(iq_rate, audio_sample_rate);
    std::size_t consumed = 0;
    std::uint64_t output_index = 0;
    std::array<float, 4096> real_input{}, imag_input{};
    std::array<float, 4096> real_output{}, imag_output{};
    bool real_finished = false, imag_finished = false;
    while (!real_finished || !imag_finished) {
        if (stop.stop_requested()) throw Error("Matrix calibrated measurement stopped");
        execution::checkpoint();
        // Complex interpolation is performed by the shared streaming audio
        // converter, separately on I and Q, with identical finite boundaries.
        const auto count = std::min(real_input.size(), source_size - consumed);
        for (std::size_t i = 0; i < count; ++i) {
            const auto value = read(consumed + i);
            real_input[i] = value.real();
            imag_input[i] = value.imag();
        }
        const bool end = consumed + count == source_size;
        const auto rp = real.process(std::span(real_input).first(count), real_output, end);
        const auto ip = imag.process(std::span(imag_input).first(count), imag_output, end);
        if (rp.consumed != ip.consumed || rp.produced != ip.produced)
            throw Error("Matrix radio interpolation lost I/Q alignment");
        consumed += rp.consumed;
        real_finished = real.finished();
        imag_finished = imag.finished();
        for (std::size_t i = 0; i < rp.produced; ++i)
            visit(Sample{real_output[i], imag_output[i]}, output_index++);
        if (!rp.consumed && !rp.produced && !real_finished)
            throw Error("Matrix radio interpolation made no progress");
    }
}

RadioMeasures measure_radio_waveform(std::span<const Sample> source, const Profile& profile, std::stop_token stop,
                                     std::size_t measured_tone_cells, const RollingCells& cells) {
    if (source.empty()) throw Error("Matrix radio waveform is empty");
    RadioMeasures measures;
    long double power_sum = 0;
    const bool long_hold = profile.long_tone_energy();
    const auto measured_samples = long_hold ? cells.ids.size() * measured_tone_cells * cell_samples : source.size();
    const auto total_samples = long_hold ? cells.ids.size() * profile.cells_per_tone * cell_samples : source.size();
    const auto cell_frames = profile.audio_samples(cell_samples);
    const auto tone_frames = measured_tone_cells * cell_frames;
    const auto stationary_cell_start = (measured_tone_cells / 2) * cell_frames;
    const auto read = [&](std::size_t index) {
        const auto sample = long_hold ? cells.sample(profile, source, index, measured_tone_cells * cell_samples)
                                      : source[index];
        const auto power = std::norm(std::complex<double>(sample)) / 2;
        if (!std::isfinite(power)) throw Error("Matrix radio waveform contains a nonfinite sample");
        measures.sampled_peak_watts = std::max(measures.sampled_peak_watts, power);
        return sample;
    };
    for_each_upsampled(measured_samples, profile.iq_rate(), stop, read, [&](Sample sample, std::uint64_t frame) {
        const auto power = std::norm(std::complex<double>(sample)) / 2;
        if (!std::isfinite(power)) throw Error("Matrix reconstructed radio waveform is nonfinite");
        power_sum += power;
        if (long_hold) {
            const auto in_tone = frame % tone_frames;
            if (in_tone >= stationary_cell_start && in_tone < stationary_cell_start + cell_frames)
                power_sum += static_cast<long double>(power) * (profile.cells_per_tone - measured_tone_cells);
        }
        measures.reconstructed_pep_watts = std::max(measures.reconstructed_pep_watts, power);
    });
    measures.mean_watts = static_cast<double>(power_sum / profile.audio_samples(total_samples));
    return measures;
}
}

void transmit(const Profile& profile, const Crypto& key, std::uint64_t ordinal,
              std::uint16_t payload, std::string_view device, const RadioPower& power,
              RadioDriveReport& report, std::stop_token stop, const Observe& observe, const ObserveTone& observe_tone,
              const PlaybackProgress& observe_progress, double playback_gain) {
    const std::array payloads{payload};
    transmit(profile, key, ordinal, payloads, device, power, report, stop, observe, observe_tone, observe_progress, playback_gain);
}

namespace {
void transmit_calibrated(const Profile& profile, const Crypto& key, std::uint64_t ordinal,
                         std::span<const std::uint16_t> payloads, std::string_view device,
                         const RadioPower& power, RadioDriveReport& report, std::stop_token stop,
                         const Observe& observe, const ObserveTone& observe_tone, const PlaybackProgress& observe_progress,
                         double playback_gain, unsigned inter_message_quiet_slots, bool noise,
                         const ObservePlaybackFhss& observe_fhss, PlaybackGate& gate) {
    const auto& courtesy = gate.power;
    profile.validate();
    report = {};
    report.calibrated_pep_watts = power.calibrated_pep_watts;
    const bool use_utc = profile.address_mode == AddressMode::utc;
    validate_transmit_words(profile, payloads, inter_message_quiet_slots, key.has_private_confidentiality());
    if (!use_utc) validate_transmit_address(profile, ordinal, payloads.size());
    audio::Options options;
    options.transmit_gain = playback_gain;
    audio::validate_option_values(options);
    auto data_sample_count = static_cast<std::size_t>(profile.word_offset(ordinal, payloads.size()));
    if (!std::isfinite(power.fsk_watts) || power.fsk_watts <= 0 ||
        !std::isfinite(power.cover_watts) || power.cover_watts < 0 ||
        !std::isfinite(power.calibrated_pep_watts) || power.calibrated_pep_watts <= 0)
        throw Error("Matrix FSK and calibrated PEP powers must be finite and positive, with nonnegative cover power.");
    if (power.carrier) {
        if (power.helper || power.cover_watts > 0)
            throw Error("Console Helper Carrier cannot be combined with experimental Helper or cover.");
        auto settings = *power.carrier;
        settings.data_watts = power.fsk_watts;
        const std::optional<CarrierSettings> carrier{std::move(settings)};
        const auto samples = profile.word_offset(ordinal, payloads.size());
        const CarrierWaveform waveform(profile, *carrier, ordinal, samples, {}, noise ? nullptr : &key);
        const auto bound = std::sqrt(power.fsk_watts) * (1 + waveform.peak_amplitude());
        const auto peak_power = bound * bound;
        report.reconstructed_pep_watts = peak_power;
        report.full_scale_peak_fraction = bound / std::sqrt(power.calibrated_pep_watts);
        // Estimate the independently shaped carrier energy at bounded,
        // stratified positions. Explicit quiet words have no carrier.
        long double carrier_energy = 0;
        constexpr std::uint64_t probes = 4096;
        for (std::uint64_t i = 0; samples && i < probes; ++i) {
            const auto index = static_cast<std::uint64_t>(
                (static_cast<long double>(i) + .5L) * samples / probes);
            const auto word = profile.word_index(ordinal, index);
            if (word < payloads.size() && payloads[word] != quiet_transmit_slot)
                carrier_energy += std::norm(waveform.sample(static_cast<double>(index)));
        }
        report.helper_mean_watts = power.fsk_watts * static_cast<double>(carrier_energy / probes);
        long double data_energy = 0;
        for (std::size_t i = 0; i < payloads.size(); ++i)
            if (payloads[i] != quiet_transmit_slot)
                data_energy += profile.word_samples(ordinal + i * profile.address_step());
        const auto mean_gate = profile.mean_tx_energy_samples() / (profile.mean_word_seconds() * profile.iq_rate_hz());
        report.composite_mean_watts = (samples ? power.fsk_watts * static_cast<double>(data_energy / samples) * mean_gate : 0.) +
            *report.helper_mean_watts;
        if (!std::isfinite(report.full_scale_peak_fraction) || report.full_scale_peak_fraction > 1. ||
            report.full_scale_peak_fraction * playback_gain > 1.) {
            report.status = "Matrix DATA and Helper exceed the calibrated peak drive limit.";
            throw Error(report.status);
        }
        report.status = "Matrix DATA and Helper fit the conservative calibrated peak bound. Mean power is estimated.";
        transmit_direct(profile, key, ordinal, noise ? std::span<const std::uint16_t>{} : payloads, device,
                        static_cast<float>(std::sqrt(power.fsk_watts / power.calibrated_pep_watts)),
                        stop, observe, observe_tone, observe_progress, playback_gain, inter_message_quiet_slots,
                        noise, observe_fhss, carrier, true, gate);
        report.supported = true;
        return;
    }
    if (profile.fhss.enabled() && profile.long_tone_energy()) {
        // The bounded long-hold measurement repeats stationary cells. The
        // playback dwell gate changes both energy and reconstructed peaks, so
        // that measurement cannot qualify this combination.
        report.status = "Calibrated Matrix rolling long-hold RF hopping requires a gated power measurement.";
        throw Error(report.status);
    }
    if (profile.sub9()) {
        if (power.helper || power.cover_watts > 0) {
            report.status = "Matrix Sub9 calibrated transmission supports DATA without Helper or cover.";
            throw Error(report.status);
        }
        // The direct Sub9 waveform uses a constant magnitude over all DATA
        // tones. Evaluate the configured radio power against that electrical
        // model without expanding the multi-day PCM sequence or resampling
        // it with the ordinary HF interpolator.
        const auto peak = std::sqrt(power.fsk_watts) / std::sqrt(power.calibrated_pep_watts);
        report.composite_mean_watts = report.sampled_peak_watts = report.reconstructed_pep_watts = power.fsk_watts;
        report.full_scale_peak_fraction = peak;
        if (!(peak >= std::numeric_limits<float>::min() && peak <= 1.)) {
            report.status = "The requested Matrix Sub9 tone amplitude is outside its calibrated PEP reference.";
            throw Error(report.status);
        }
        if (peak * playback_gain > 1.) {
            report.status = "Selected TX Volume exceeds the calibrated Matrix peak drive limit. Lower TX Volume.";
            throw Error(report.status);
        }
        report.status = "Modeled constant-envelope Matrix Sub9 FSK fits the calibrated PEP reference.";
        transmit_direct(profile, key, ordinal, noise ? std::span<const std::uint16_t>{} : payloads,
                        device, static_cast<float>(peak), stop, observe, observe_tone,
                        observe_progress, playback_gain, inter_message_quiet_slots, noise, observe_fhss, {}, false, gate);
        report.supported = true;
        return;
    }
    if (profile.coded_mfsk) {
        if (power.helper || power.cover_watts > 0) {
            report.status = "Coded Matrix MFSK calibrated transmission supports DATA without Helper or cover.";
            throw Error(report.status);
        }
        // Each coded symbol is a constant-envelope tone. The supported grid
        // spacing makes an integer number of baseband cycles in each symbol.
        // The keyed glide rotates phase without changing that envelope.
        // Count real RF gate ramps in mean power while the known envelope
        // bounds PEP at the configured FSK power.
        const auto active = profile.block_samples();
        const auto energy = profile.mean_tx_energy_samples();
        std::uint64_t total_samples = noise ? active : profile.word_offset(ordinal, payloads.size());
        std::uint64_t active_samples = noise ? active : 0;
        if (!noise) {
            for (std::size_t i = 0; i < payloads.size(); ++i) {
                if (payloads[i] == quiet_transmit_slot) continue;
                const auto address = ordinal + i * profile.address_step();
                active_samples += profile.word_samples(address);
            }
        }
        const auto peak = std::sqrt(power.fsk_watts) / std::sqrt(power.calibrated_pep_watts);
        const auto gated_ratio = total_samples && active_samples ?
            static_cast<double>(active_samples) *
                (energy / (profile.mean_word_seconds() * profile.iq_rate_hz())) / total_samples : 0.;
        report.composite_mean_watts = power.fsk_watts * gated_ratio;
        report.sampled_peak_watts = report.reconstructed_pep_watts = active_samples ? power.fsk_watts : 0.;
        report.full_scale_peak_fraction = active_samples ? peak : 0.;
        if (!(peak >= std::numeric_limits<float>::min() && peak <= 1.)) {
            report.status = "The requested coded Matrix MFSK power exceeds its calibrated PEP reference.";
            throw Error(report.status);
        }
        if (peak * playback_gain > 1.) {
            report.status = "Selected TX Volume exceeds the calibrated Matrix peak drive limit. Lower TX Volume.";
            throw Error(report.status);
        }
        report.status = "Constant-envelope coded Matrix MFSK fits the calibrated PEP reference.";
        report.supported = true;
        transmit_direct(profile, key, ordinal, noise ? std::span<const std::uint16_t>{} : payloads,
                        device, static_cast<float>(peak), stop, observe, observe_tone,
                        observe_progress, playback_gain, inter_message_quiet_slots, noise, observe_fhss, {}, false, gate);
        return;
    }
    const double cover_ratio = power.cover_watts / power.fsk_watts;
    if (power.cover_watts > 0 && cover_ratio == 0)
        throw Error("The requested Matrix cover-to-FSK ratio is below the supported numeric range.");
    if (cover_ratio > 16) {
        report.status = "Requested Matrix cover-to-FSK ratio " +
            std::to_string(cover_ratio) + " exceeds the supported maximum of 16.";
        throw Error("Requested Matrix cover-to-FSK ratio exceeds the supported shaped-cover range of 16.");
    }
    if (profile.fhss.enabled() && (power.helper || cover_ratio > 0))
        throw Error("Matrix RF hopping requires Helper and cover off.");
    if (profile.hopping && cover_ratio > 0)
        throw Error("Matrix radio cover with FHSS requires a separately qualified retune and ramp spectrum.");
    const bool long_hold = profile.long_tone_energy();
    if (long_hold && (power.helper || cover_ratio > 0))
        throw Error("Extended weak-signal calibrated Matrix transmission supports DATA without Helper or cover.");

    const auto physical_scale = static_cast<float>(std::sqrt(2.) * std::sqrt(power.fsk_watts));
    if (!std::isfinite(physical_scale) || physical_scale < std::numeric_limits<float>::min())
        throw Error("The requested Matrix FSK power exceeds the supported numeric range.");

    // The extended waveform repeats a native IQ cell. Keep enough cells on
    // both sides of a stationary cell to cover the reconstruction filter.
    // Each transition sees its real neighbors and the fixed-ratio filter
    // phase repeats at cell boundaries. All deleted cells match the center.
    std::size_t measured_tone_cells = 1;
    if (long_hold) {
        const auto support = audio::Resampler::source_support_seconds(profile.iq_rate(), audio_sample_rate, false);
        const auto halo_cells = static_cast<std::size_t>(std::ceil(
            (support * profile.iq_rate() + detail::transition_support(profile)) / cell_samples));
        if ((std::size_t(audio_sample_rate) * cell_samples) % profile.iq_rate() ||
            halo_cells >= profile.cells_per_tone / 2)
            throw Error("Extended Matrix DATA cannot use bounded reconstruction at this IQ rate.");
        measured_tone_cells = 2 * halo_cells + 1;
    }
    // One cell per occupied (position, quarter phase), plus cell zero
    // for physical silence. Charge every tone's index, even on repeats.
    const auto long_cell_count = long_hold ? payloads.size() * profile.tone_count() : 0;
    constexpr std::size_t max_cells = 1 + 4 * grid_positions;
    static_assert(max_cells <= std::numeric_limits<std::uint16_t>::max());
    const auto stored_data_samples = long_hold ? std::min(max_cells, 1 + long_cell_count) * cell_samples : data_sample_count;
    if (long_hold ? stored_data_samples * sizeof(Sample) + long_cell_count * sizeof(std::uint16_t) +
                        stored_data_samples / cell_samples * sizeof(DataTone) >
                        calibrated_iq_sample_limit * sizeof(Sample)
                  : stored_data_samples > std::max(calibrated_iq_sample_limit, profile.max_word_samples()))
        throw Error("Calibrated Matrix transmission exceeds its 8388608-sample DATA workspace bound.");

    std::vector<Sample> helper_iq;
    std::size_t helper_lead = 0;
    if (power.helper) {
        if (profile.waveform != Waveform::standard || profile.transmit_audio_center_hz() != grid_center_hz)
            throw Error("Calibrated Matrix Helper requires the unshifted 6.25 Hz rate and spacing waveform.");
        if (!std::isfinite(power.helper_stray_limit_db))
            throw Error("The declared Matrix Helper stray-power limit must be finite.");
        power.helper->validate();
        helper_lead = power.helper->lead_samples();
    }
    // Playback owns the current slab while a single bounded worker prepares
    // the next. The disposable key, address calendar and cover filter all
    // belong to the stream, never to a slab.
    struct Slab {
        struct EnvelopeWord {
            std::size_t start, size;
            std::uint8_t phase;
        };
        std::vector<Sample> iq;
        RollingCells cells;
        std::vector<EnvelopeWord> envelopes;
        std::uint64_t samples = 0;
    };
    Slab current, next;
    std::optional<detail::cover::Stream> streamed_cover;
    std::uint64_t prepared_address = ordinal;
    std::optional<std::uint64_t> prepared_opening;
    std::size_t first_word = 0, lead = helper_lead;
    std::uint64_t first_sample = 0;
    const auto prepare_helper = [&](RadioDriveReport& result) {
        if (lead > helper_live_sample_limit ||
            data_sample_count > helper_live_sample_limit - lead)
            throw Error("Calibrated Matrix Helper transmission exceeds its 1048576-sample aggregate tape budget.");
        const auto data_end = lead + data_sample_count;
        const auto tail = noise ? 0 : power.helper->tail_samples();
        if (tail > helper_live_sample_limit - data_end)
            throw Error("Calibrated Matrix Helper transmission exceeds its 1048576-sample aggregate tape budget.");
        const auto total = data_end + tail;
        if (total > helper_live_sample_limit)
            throw Error("Calibrated Matrix Helper transmission is limited to 327.68 seconds including lead and tail.");
        helper_iq.assign(total, Sample{});
        if (noise) mix_streaming_helper(helper_iq, profile, first_sample, *power.helper, stop);
        else mix_helper(helper_iq, profile, lead, data_end, *power.helper, stop);
        const auto measured_helper = measure_helper(helper_iq, profile, data_sample_count, stop);
        result.helper_stray_db = measured_helper.stray_db;
        result.helper_mean_watts = measured_helper.mean_power_ratio * power.fsk_watts;
        if (measured_helper.stray_db > power.helper_stray_limit_db) {
            result.status = "Modeled Helper power in the guarded DATA band is " +
                std::to_string(measured_helper.stray_db) + " dB relative to DATA, above the declared " +
                std::to_string(power.helper_stray_limit_db) + " dB limit.";
            throw Error(result.status);
        }
    };
    const auto remember_envelope = [&](std::size_t i, std::uint64_t address, const Schedule& schedule) {
        if (courtesy.enabled()) {
            next.envelopes.push_back({lead + static_cast<std::size_t>(profile.word_offset(address, i)),
                profile.word_samples(address + i * profile.address_step()), schedule.tones.front().phase_quarters});
        }
    };
    auto& iq = next.iq;
    const auto fill_regular = [&](std::uint64_t address) {
        auto data = std::span(iq).subspan(lead, data_sample_count);
        detail::TransmissionWordContext tone_context(profile, key, prepared_address, prepared_opening, payloads, noise);
        for (std::size_t i = 0; i < payloads.size(); ++i) {
            if (stop.stop_requested()) throw Error("Matrix calibrated transmission stopped");
            if (payloads[i] == quiet_transmit_slot) continue;
            const auto word = tone_context.prepare(first_word + i);
            remember_envelope(i, address, word.schedule);
            const auto offset = static_cast<std::size_t>(profile.word_offset(address, i));
            modulate_into(profile, word.schedule, word.payload, data.subspan(offset, profile.word_samples(word.schedule.ordinal)),
                          1.f, word.adjacent);
        }
        long double data_power = 0;
        std::uint64_t data_samples = 0;
        for (std::size_t word = 0; word < payloads.size(); ++word) {
            if (payloads[word] == quiet_transmit_slot) continue;
            const auto word_offset = static_cast<std::size_t>(profile.word_offset(address, word));
            const auto word_ordinal = address + word * profile.address_step();
            const auto word_size = profile.word_samples(word_ordinal);
            // Measure unit DATA power away from finite train tapers. Raising
            // the flat level to compensate for those edges would increase
            // calibrated peaks and partly undo the intended taper.
            const auto margin = profile.guarded_hops() ? profile.ramp_samples() : profile.smooth_tones() ?
                detail::train_edge_samples(profile, profile.iq_rate()) : std::size_t{0};
            for (std::size_t tone = 0; tone < profile.tone_count(); ++tone) {
                const auto tone_start = profile.tone_offset(tone, word_ordinal);
                const auto begin = std::max(tone_start, margin);
                const auto end = std::min(tone_start + profile.tone_samples(), word_size - margin);
                if (end <= begin) continue;
                const auto flat = data.subspan(word_offset + begin, end - begin);
                for (const auto sample : flat) data_power += std::norm(std::complex<double>(sample));
                data_samples += flat.size();
            }
        }
        if (!data_samples || !(data_power > 0))
            throw Error("Matrix waveform has no active DATA samples.");
        const auto data_scale = static_cast<float>(std::sqrt(static_cast<double>(data_samples / data_power)));
        for (auto& sample : data) sample *= data_scale;
        if (streamed_cover) streamed_cover->add(data);
        else if (cover_ratio > 0) detail::cover::add(data, profile, cover_ratio);
        if (power.helper) {
            const auto data_end = lead + data_sample_count;
            std::copy_n(helper_iq.begin(), lead, iq.begin());
            for (std::size_t i = lead; i < data_end; ++i) iq[i] += helper_iq[i];
            std::copy(helper_iq.begin() + data_end, helper_iq.end(), iq.begin() + data_end);
        }
        for (auto& sample : iq) sample *= physical_scale;
    };
    const auto fill_long = [&]() {
        auto& cells = next.cells;
        cells.ids.assign(long_cell_count, 0);
        cells.tones.assign(stored_data_samples / cell_samples, DataTone{});
        cells.previous = cells.next = DataTone{};
        cells.support = detail::transition_support(profile);
        detail::TransmissionWordContext tone_context(profile, key, prepared_address, prepared_opening, payloads, noise);
        std::array<std::uint16_t, max_cells> ids{};
        std::uint16_t next_id = 1;
        for (std::size_t word = 0; word < payloads.size(); ++word) {
            if (stop.stop_requested()) throw Error("Matrix calibrated transmission stopped");
            // The zero-initialized cells leave both the RF envelope and the
            // radio reconstruction measurement quiet at this address.
            if (payloads[word] == quiet_transmit_slot) continue;
            const auto placed = tone_context.prepare(first_word + word);
            const auto& schedule = placed.schedule;
            if (!word) cells.previous = placed.adjacent.previous_tone;
            if (word + 1 == payloads.size()) cells.next = placed.adjacent.next_tone;
            remember_envelope(word, prepared_address + first_word * profile.address_step(), schedule);
            const auto data = placed.payload;
            for (std::size_t tone = 0; tone < profile.tone_count(); ++tone) {
                const auto& scheduled_tone = schedule.tones[tone];
                const auto position = scheduled_tone.position[data ^ schedule.word_mask];
                auto& id = ids[4 * position + scheduled_tone.phase_quarters];
                if (!id) {
                    id = next_id++;
                    cells.tones[id] = {position, scheduled_tone.phase_quarters};
                    auto cell = std::span(iq).subspan(std::size_t(id) * cell_samples).first<cell_samples>();
                    detail::long_tone_cell(schedule, data, tone, cell);
                    for (auto& sample : cell) sample *= physical_scale;
                }
                cells.ids[word * profile.tone_count() + tone] = id;
            }
        }
    };
    std::optional<PlaybackMonitor> monitor;
    std::optional<PlaybackProgressReporter> progress;
    const auto prepare_slab = [&](RadioDriveReport& result) {
        if (first_word > (std::numeric_limits<std::uint64_t>::max() - prepared_address) / profile.address_step())
            throw Error("Matrix calibrated noise exhausted its word address range.");
        const auto address = prepared_address + first_word * profile.address_step();
        if (profile.packed()) {
            const auto samples = profile.word_offset(address, payloads.size());
            if (samples > std::numeric_limits<std::size_t>::max() ||
                samples > std::max(calibrated_iq_sample_limit, profile.max_word_samples()))
                throw Error("Calibrated Matrix transmission exceeds its DATA workspace bound.");
            data_sample_count = static_cast<std::size_t>(samples);
        }
        if (power.helper) prepare_helper(result);
        next.envelopes.clear();
        if (courtesy.enabled()) next.envelopes.reserve(payloads.size());
        iq.assign(power.helper ? helper_iq.size() : long_hold ? stored_data_samples : data_sample_count, Sample{});
        if (long_hold) fill_long();
        else fill_regular(address);
        next.samples = long_hold ? data_sample_count : iq.size();

        const auto measured = measure_radio_waveform(iq, profile, stop, measured_tone_cells, next.cells);
        result.composite_mean_watts = measured.mean_watts;
        result.sampled_peak_watts = measured.sampled_peak_watts;
        result.reconstructed_pep_watts = measured.reconstructed_pep_watts;
        result.full_scale_peak_fraction =
            std::sqrt(measured.reconstructed_pep_watts / power.calibrated_pep_watts);
        if (!std::isfinite(result.full_scale_peak_fraction) || result.full_scale_peak_fraction > 1) {
            result.status = "The requested Matrix waveform needs " +
                std::to_string(measured.reconstructed_pep_watts) +
                " W reconstructed PEP, above the calibrated " +
                std::to_string(power.calibrated_pep_watts) + " W reference.";
            throw Error(result.status);
        }
        if (result.full_scale_peak_fraction * playback_gain > 1) {
            result.status = "Selected TX Volume exceeds the calibrated Matrix peak drive limit. Lower TX Volume.";
            throw Error(result.status);
        }

        if (power.helper)
            result.status = "Matrix FSK, cover and Helper fit the modeled stray-power and calibrated PEP limits.";
        else if (cover_ratio > 0)
            result.status = "Matrix FSK and cover fit the calibrated PEP reference.";
        else
            result.status = "Matrix FSK fits the calibrated PEP reference.";
    };
    const auto prepare = [&](std::uint64_t address, std::optional<std::uint64_t> opening_address = {}) {
        prepared_address = address;
        prepared_opening = opening_address;
        if (noise && cover_ratio > 0) streamed_cover.emplace(profile, cover_ratio);
        prepare_slab(report);
        monitor.emplace(profile, key, address, payloads, helper_lead, stop, observe, observe_tone,
                        false, opening_address, noise);
    };
    std::exception_ptr preparation_failure;
    RadioDriveReport upcoming_report;
    execution::Task lookahead;
    const auto take_slab = [&] {
        if (lookahead.joinable()) {
            lookahead.join();
            if (preparation_failure) {
                report = upcoming_report;
                report.supported = false;
                std::rethrow_exception(preparation_failure);
            }
            report = upcoming_report;
            report.supported = true;
        }
        std::swap(current, next);
        if (!noise || stop.stop_requested()) return;
        if (first_word > std::numeric_limits<std::size_t>::max() - payloads.size() ||
            first_sample > std::numeric_limits<std::uint64_t>::max() - current.samples)
            throw Error("Matrix calibrated noise exhausted its playback timeline.");
        first_word += payloads.size();
        first_sample += current.samples;
        lead = 0;
        upcoming_report = report;
        lookahead = execution::Task([&] {
            try { prepare_slab(upcoming_report); }
            catch (...) { preparation_failure = std::current_exception(); }
        });
    };
    const auto publish_schedule = [&] {
        take_slab();
        progress.emplace(observe_progress, noise ? 0 : profile.audio_samples(current.samples),
                         bool(observe_fhss) && profile.fhss.enabled());
        if (observe_fhss && profile.fhss.enabled())
            observe_fhss(key, {prepared_address, prepared_opening, 0, profile.audio_samples(helper_lead),
                               noise ? 0 : payloads.size()});
        if (!noise) std::vector<Sample>{}.swap(helper_iq);
    };
    if (!use_utc) {
        prepare(ordinal);
        publish_schedule();
    }

    std::uint64_t source_index = 0;
    std::uint64_t output_frame = 0;
    audio::Resampler real(profile.iq_rate(), audio_sample_rate);
    audio::Resampler imag(profile.iq_rate(), audio_sample_rate);
    const double phase_step = 2 * std::numbers::pi * profile.transmit_audio_center_hz() / audio_sample_rate;
    const double drive = std::sqrt(.5) / std::sqrt(power.calibrated_pep_watts);
    detail::PlaybackPower playback(courtesy, profile.iq_rate_hz());
    gate.play(device,
        [&](std::span<float> output) {
            if (!monitor) throw Error("Matrix audio playback did not report its negotiated format");
            std::size_t produced = 0;
            std::array<float, 4096> real_input{}, imag_input{};
            std::array<float, 4096> real_output{}, imag_output{};
            while (produced < output.size() && !real.finished()) {
                if (stop.stop_requested()) return std::size_t{0};
                if (noise && source_index == current.samples) {
                    take_slab();
                    source_index = 0;
                }
                const auto count = std::min<std::size_t>(4096, current.samples - source_index);
                // Each slab carries the schedule used to create it. The
                // lookahead worker may be preparing the following slab.
                auto entry = current.envelopes.end();
                if (courtesy.enabled()) {
                    entry = std::upper_bound(current.envelopes.begin(), current.envelopes.end(), source_index,
                        [](std::uint64_t index, const auto& word) { return index < word.start; });
                    if (entry != current.envelopes.begin()) --entry;
                }
                for (std::size_t i = 0; i < count; ++i) {
                    const auto index = source_index + i;
                    const auto value = long_hold ? current.cells.sample(profile, current.iq, index, profile.tone_samples())
                                                 : current.iq[index];
                    real_input[i] = value.real();
                    imag_input[i] = value.imag();
                }
                playback.refresh();
                if (playback.active()) {
                    for (std::size_t i = 0; i < count;) {
                        const auto index = source_index + i;
                        while (entry != current.envelopes.end() && index >= entry->start + entry->size)
                            ++entry;
                        const bool in_word = entry != current.envelopes.end() && index >= entry->start;
                        const auto limit = entry == current.envelopes.end() ? source_index + count :
                            in_word ? entry->start + entry->size : entry->start;
                        const auto n = static_cast<std::size_t>(std::min<std::uint64_t>(count - i, limit - index));
                        const detail::PowerEnvelope envelope(courtesy.envelope(), in_word ? entry->phase : 0);
                        for (std::size_t j = 0; j < n; ++j) {
                            const auto gain = static_cast<float>(in_word ?
                                envelope.gain(double(index - entry->start + j), double(entry->size)) :
                                envelope.gain(0, 1));
                            const auto mixed = static_cast<float>(playback.mix(gain, i+j));
                            real_input[i+j] *= mixed;
                            imag_input[i+j] *= mixed;
                        }
                        i += n;
                    }
                }
                const bool end = !noise && source_index + count == current.samples;
                const auto rp = real.process(std::span(real_input).first(count), std::span(real_output).first(
                    std::min(real_output.size(), output.size() - produced)), end);
                const auto ip = imag.process(std::span(imag_input).first(count), std::span(imag_output).first(
                    std::min(imag_output.size(), output.size() - produced)), end);
                if (rp.consumed != ip.consumed || rp.produced != ip.produced)
                    throw Error("Matrix transmit interpolator lost I/Q alignment");
                playback.advance(rp.consumed);
                source_index += rp.consumed;
                for (std::size_t i = 0; i < rp.produced; ++i) {
                    // Independent finite preflights cannot see a slab join.
                    // Check every actual interpolated sample before publishing
                    // the callback buffer, keeping both resamplers continuous.
                    if (noise) {
                        const auto pep = .5 * (double(real_output[i]) * real_output[i] +
                                               double(imag_output[i]) * imag_output[i]);
                        if (!(pep <= power.calibrated_pep_watts &&
                              pep * playback_gain * playback_gain <= power.calibrated_pep_watts)) {
                            report.supported = false;
                            report.status = "Matrix continuous playback exceeded the calibrated PEP limit.";
                            throw Error(report.status);
                        }
                    }
                    const auto phase = phase_step * output_frame++;
                    output[produced++] = static_cast<float>(
                        (real_output[i] * std::cos(phase) - imag_output[i] * std::sin(phase)) * drive);
                }
                if (!rp.consumed && !rp.produced && !real.finished())
                    throw Error("Matrix transmit interpolator made no progress");
            }
            if (stop.stop_requested()) return std::size_t{0};
            monitor->append(output.first(produced));
            progress->append(produced);
            return produced;
        }, stop,
        [&](const audio::StreamFormat& format) {
            const auto [low_edge, high_edge] = transmit_audio_band(profile, cover_ratio > 0, bool(power.helper));
            if (format.logical_rate != audio_sample_rate || low_edge < 175 ||
                format.usable_passband_hz < high_edge) {
                report.status = "Selected audio output cannot pass the configured Matrix transmit band.";
                throw Error(report.status);
            }
            const auto helper_tail = power.helper ? power.helper->tail_samples() : 0;
            gate.ready(profile, helper_lead, stop, payloads.size(), noise, helper_tail);
            if (use_utc) {
                const auto committed=schedule_utc_transmission(profile, noise ? nullptr : &key, payloads.size(), helper_lead, stop, prepare,
                                          {}, courtesy.window ? &*courtesy.window : nullptr, helper_tail);
                publish_schedule();
                if(courtesy.observe_data_start)courtesy.observe_data_start(committed);
            }
            report.supported = true;
        }, playback_gain);
    if (monitor) monitor->finish();
}

}

void transmit(const Profile& profile, const Crypto& key, std::uint64_t ordinal,
              std::span<const std::uint16_t> payloads, std::string_view device,
              const RadioPower& power, RadioDriveReport& report, std::stop_token stop,
              const Observe& observe, const ObserveTone& observe_tone, const PlaybackProgress& observe_progress,
              double playback_gain, unsigned inter_message_quiet_slots, const ObservePlaybackFhss& observe_fhss,
              TransmitPower courtesy, audio::ChannelMode channels) {
    PlaybackGate gate(courtesy, channels);
    transmit_calibrated(profile, key, ordinal, payloads, device, power, report, stop, observe,
                        observe_tone, observe_progress, playback_gain, inter_message_quiet_slots, false, observe_fhss,
                        gate);
}

void transmit_noise(const Profile& profile, std::string_view device, float amplitude,
                    const std::optional<RadioPower>& power, RadioDriveReport& report, std::stop_token stop,
                    const Observe& observe, const ObserveTone& observe_tone,
                    const PlaybackProgress& observe_progress, double playback_gain,
                    const ObservePlaybackFhss& observe_fhss, const std::optional<CarrierSettings>& carrier,
                    TransmitPower courtesy, audio::ChannelMode channels) {
    PlaybackGate gate(courtesy, channels);
    if (!stop.stop_possible()) throw Error("Matrix noise transmission needs a stop control");
    if (stop.stop_requested()) return;
    profile.validate();
    if (!power) {
        transmit_direct(profile, Crypto::temporary(), 0, {}, device, amplitude, stop, observe, observe_tone,
                        observe_progress, playback_gain, 0, true, observe_fhss, carrier, false, gate);
        return;
    }
    auto calibrated = *power;
    if (carrier) calibrated.carrier = carrier;
    if (calibrated.carrier || profile.sub9() || profile.coded_mfsk) {
        // The analytic peak bound applies to every random word. Use the
        // regular calibrated preflight once and play one continuous stream.
        const auto key = Crypto::temporary();
        const std::array first{detail::noise_word(key, 0)};
        transmit_calibrated(profile, key, 0, first, device, calibrated, report, stop, observe, observe_tone,
                            observe_progress, playback_gain, 0, true, observe_fhss, gate);
        return;
    }

    // Fit the playing slab and a bounded lookahead into the tape budget.
    // The protected-band check benefits from a long aperture and a power
    // of two complete DATA words when possible.
    const auto block = profile.max_word_samples();
    const auto lead = calibrated.helper ? calibrated.helper->lead_samples() : 0;
    const auto limit = calibrated.helper ? helper_live_sample_limit : calibrated_iq_sample_limit;
    const auto available = (limit - std::min(limit, lead)) / 2;
    const auto target = static_cast<std::size_t>(60 * profile.iq_rate_hz());
    auto count = std::clamp(std::min(target, available) / block, std::size_t{1}, max_transmit_words);
    if (calibrated.helper) count = std::bit_floor(count);
    const auto key = Crypto::temporary();
    // Zero placeholders declare only the bounded slab length. Both the
    // source and monitor derive random words from the absolute index.
    const std::vector<std::uint16_t> words(count);
    transmit_calibrated(profile, key, 0, words, device, calibrated, report, stop, observe, observe_tone,
                        observe_progress, playback_gain, 0, true, observe_fhss, gate);
}

} // namespace datapump::matrix
