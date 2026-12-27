#pragma once

#include "datapump/matrix/message.hpp"
#include "datapump/matrix/session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

namespace datapump::matrix::detail {

inline DataNeighbors data_neighbors(std::span<const std::uint16_t> payloads, std::size_t word,
                                    bool noise = false) {
    return {word > 0 && (noise || payloads[word - 1] != quiet_transmit_slot),
            noise || (word + 1 < payloads.size() && payloads[word + 1] != quiet_transmit_slot)};
}

// Convert absolute timeline offsets without narrowing to size_t. Word
// boundaries in a packed calendar are aligned to whole PCM frames.
inline std::uint64_t pcm_frame_at_iq(const Profile& profile, std::uint64_t sample) {
    if (profile.sub9()) return sample * sub9_pcm_frames_per_iq_sample;
    const auto rate = static_cast<std::uint64_t>(profile.iq_rate());
    return sample / rate * audio_rate + sample % rate * audio_rate / rate;
}

inline std::uint64_t iq_sample_at_pcm_frame(const Profile& profile, std::uint64_t frame) {
    if (profile.sub9()) return frame / sub9_pcm_frames_per_iq_sample;
    const auto rate = static_cast<std::uint64_t>(profile.iq_rate());
    return frame / audio_rate * rate + frame % audio_rate * rate / audio_rate;
}

// Keep whole-second fractional-carrier phase across PCM chunks and words.
// Reducing the two terms separately avoids a large RF phase argument on
// multi-day captures.
inline double audio_carrier_phase(double frequency, std::uint64_t frame) {
    constexpr auto tau = 2 * std::numbers::pi;
    const auto fraction = std::remainder(frequency, 1.);
    if (fraction == 0.)
        return tau * frequency * (frame % audio_rate) / audio_rate;
    const long double seconds = frame / audio_rate;
    const auto whole = std::remainder(seconds * fraction, 1.L);
    const auto partial = static_cast<long double>(frame % audio_rate) * frequency / audio_rate;
    return tau * static_cast<double>(std::remainder(whole + partial, 1.L));
}

struct ToneReference {
    double samples_after_onset = 0;
    double samples_since_word = 0;
    double clock_scale = 1;
    double carrier_hz = 0;
    double drift_hz_per_second = 0;
    double carrier_phase_offset_cycles = 0;
    bool mfsk_excerpt = false;
};

constexpr float keyed_phase_radians(std::uint8_t quarters) {
    return quarters * (std::numbers::pi_v<float> / 2);
}

inline Schedule transmission_word_schedule(const Profile& profile, const Crypto& key,
                                            std::uint64_t first_ordinal, std::size_t word,
                                            std::optional<std::uint64_t> opening_address) {
    if (opening_address) {
        if (word == 0) return make_utc_opening_schedule(profile, key, *opening_address);
        const auto opening = utc_opening_time(*opening_address, profile);
        const auto address = utc_transmit_word_address(profile, opening, word);
        return make_schedule(profile, key, address);
    }
    return make_schedule(profile, key, first_ordinal + word * profile.address_step());
}

// Random access lets a delayed scope recover its word even after dropped PCM
// packets. Use a separate stream on the disposable key. The Matrix waveform
// and whitening streams all use addressed child keys.
inline std::uint16_t noise_word(const Crypto& temporary_key, std::uint64_t word) {
    const auto bytes = temporary_key.stream(StreamPurpose::Scrambler, word, 0, 2);
    return static_cast<std::uint16_t>((bytes[0] | (unsigned(bytes[1]) << 8)) & 0x03ffU);
}

struct TransmissionWord {
    Schedule schedule;
    std::uint16_t payload;
    DataNeighbors adjacent;
};

// The transmitter knows its own DATA count and balances the final groups
// without padding. Never transpose through an explicit quiet slot.
inline std::optional<MfskGroup> interleaved_group(const Profile& p,
        std::span<const std::uint16_t> payloads, std::size_t word) {
    if (word >= payloads.size()) return {};
    const auto group = p.mfsk_group(payloads.size(), word);
    if (group.depth <= 1) return {};
    const auto data = payloads.subspan(group.first, group.depth);
    if (std::ranges::find(data, quiet_transmit_slot) != data.end()) return {};
    return group;
}

// Retain one future schedule for the selected endpoints either side of a
// DATA word boundary. Noise uses this same addressed path with its disposable
// key and generated words.
class TransmissionWordContext {
    struct Placement {
        std::uint16_t position;
        std::uint8_t phase, symbol;
    };

public:
    static constexpr std::size_t interleave_cache_bytes(const Profile& p, std::size_t payload_count) {
        const auto depth = std::min<std::size_t>(payload_count, p.mfsk_interleave_depth());
        return depth > 1 ? p.tone_count() * depth * sizeof(Placement) : 0;
    }

    TransmissionWordContext(const Profile& profile, const Crypto& key, std::uint64_t first_ordinal,
                            std::optional<std::uint64_t> opening_address,
                            std::span<const std::uint16_t> payloads, bool noise = false)
        : profile_(profile), key_(key), first_ordinal_(first_ordinal), opening_(opening_address),
          payloads_(payloads), noise_(noise) {
        if (profile.mfsk_message_words &&
            (noise || payloads.size() < profile.mfsk_message_words ||
             std::ranges::find(payloads, quiet_transmit_slot) != payloads.end()))
            throw std::invalid_argument("Matrix DATA must fill the first interleaving span and contain no internal quiet.");
    }

    TransmissionWord prepare(std::size_t word) {
        if (!noise_ && (word >= payloads_.size() || payloads_[word] == quiet_transmit_slot))
            throw std::invalid_argument("Matrix tone context requires a transmitted DATA word");
        auto adjacent = data_neighbors(payloads_, word, noise_);
        Schedule schedule;
        if (cached_word_ && *cached_word_ == word) schedule = std::move(cached_schedule_);
        else schedule = schedule_at(word);
        cached_word_.reset();
        const auto payload = payload_at(word);
        if (profile_.smooth_tones()) {
            if (adjacent.previous) {
                if (previous_word_ && *previous_word_ == word - 1) adjacent.previous_tone = previous_tone_;
                else {
                    const auto previous = schedule_at(word - 1);
                    adjacent.previous_tone = selected_tone(previous.tones.back(),
                        payload_at(word - 1) ^ previous.word_mask);
                }
            }
            if (adjacent.next) {
                if (word == std::numeric_limits<std::size_t>::max())
                    throw std::length_error("Matrix transmission word index overflow");
                cached_schedule_ = schedule_at(word + 1);
                cached_word_ = word + 1;
                adjacent.next_tone = selected_tone(cached_schedule_.tones.front(),
                    payload_at(word + 1) ^ cached_schedule_.word_mask);
            }
            previous_word_ = word;
            previous_tone_ = selected_tone(schedule.tones.back(), payload ^ schedule.word_mask);
        }
        return {std::move(schedule), payload, adjacent};
    }

    // A physical word's tone choices can come from several logical words.
    // Retain only the already-selected ciphertext placements for this group.
    // Apply them before computing either side of a boundary glide. The live
    // monitor uses the same lookup, including for an out-of-order scope row.
    Schedule schedule_at(std::size_t word) {
        const auto addressed = [&](std::size_t i) {
            return transmission_word_schedule(profile_, key_, first_ordinal_, i, opening_);
        };
        const auto group = noise_ ? std::nullopt : interleaved_group(profile_, payloads_, word);
        if (!group) return addressed(word);
        Schedule schedule;
        const auto count = profile_.tone_count();
        if (group != cached_group_) {
            cached_group_.reset();
            const auto [first, depth] = *group;
            // Allocate the quoted bound once. A scope seek or a balanced
            // tail may visit a small group before a larger one.
            if (placements_.empty())
                placements_.resize(interleave_cache_bytes(profile_, payloads_.size()) / sizeof(Placement));
            // Generate the requested schedule last and reuse its storage.
            // Only one full codebook is needed to fill the compact cache.
            for (std::size_t step = 1; step <= depth; ++step) {
                const auto lane = (word - first + step) % depth;
                const auto logical = first + lane;
                if (payloads_[logical] >= words)
                    throw std::invalid_argument("Matrix payload must fit the configured 10-bit word");
                auto source = addressed(logical);
                const auto masked = payloads_[logical] ^ source.word_mask;
                for (std::size_t i = 0; i < count; ++i) {
                    const auto& tone = source.tones[i];
                    placements_[profile_.mfsk_interleaved_tone(lane, i, depth)] =
                        {tone.position[masked], tone.phase_quarters, tone.symbol};
                }
                if (logical == word) schedule = std::move(source);
            }
            cached_group_ = group;
        } else schedule = addressed(word);
        const auto masked = payloads_[word] ^ schedule.word_mask;
        const auto first = (word - group->first) * count;
        for (std::size_t i = 0; i < count; ++i) {
            auto& tone = schedule.tones[i];
            const auto& placed = placements_[first + i];
            tone.position[masked] = placed.position;
            tone.phase_quarters = placed.phase;
            tone.symbol = placed.symbol;
        }
        return schedule;
    }

private:
    std::uint16_t payload_at(std::size_t word) const {
        return noise_ ? noise_word(key_, word) : payloads_[word];
    }
    const Profile& profile_;
    const Crypto& key_;
    std::uint64_t first_ordinal_;
    std::optional<std::uint64_t> opening_;
    std::span<const std::uint16_t> payloads_;
    bool noise_;
    std::optional<MfskGroup> cached_group_;
    std::vector<Placement> placements_;
    std::optional<std::size_t> cached_word_, previous_word_;
    Schedule cached_schedule_;
    DataTone previous_tone_;
};

inline std::complex<double> project_scope_tone(ScopeTone& tone, std::span<const Sample> data,
                                               const ToneReference& reference = {}) {
    constexpr auto points = std::tuple_size_v<decltype(ScopeTone::iq)>;
    static_assert(points == std::tuple_size_v<decltype(ScopeTone::impulses)>);
    if (data.size() < points) return {};

    constexpr double tau = 2 * std::numbers::pi;
    const auto iq_rate = tone.if_timebase.iq_rate;
    const double sample_seconds = 1. / iq_rate;
    const auto aperture_samples = static_cast<std::size_t>(std::lround(cell_samples / reference.clock_scale));
    const auto tone_hz = (first_bin + tone.position) * (double(iq_rate) / cell_samples);
    const auto elapsed = reference.samples_since_word / iq_rate;
    const auto drift = reference.drift_hz_per_second;
    // Start the tone oscillator at its onset and keep one carrier and drift
    // reference across the word. The observed keyed phase is left intact.
    auto rotation = std::polar(1., -tau * (tone_hz * reference.samples_after_onset * reference.clock_scale / iq_rate +
        reference.carrier_hz * elapsed * reference.clock_scale + .5 * drift * elapsed * elapsed +
        reference.carrier_phase_offset_cycles));
    auto step = std::polar(1., -tau * ((tone_hz + reference.carrier_hz) * reference.clock_scale +
        drift * (elapsed + .5 * sample_seconds)) * sample_seconds);
    const auto step_change = std::polar(1., -tau * drift * sample_seconds * sample_seconds);

    // Translate the observed tone to a common IF on the capture clock.
    // A triangular antialias filter (two cascaded stride-length boxcars)
    // reduces out-of-band energy before decimation.
    constexpr std::size_t samples_per_cycle = 16, maximum_trace_points = 512;
    const auto nominal_trace_stride = std::max<std::size_t>(1,
        static_cast<std::size_t>(tone.if_timebase.period_samples() / samples_per_cycle));
    const auto trace_stride = std::max(nominal_trace_stride, 1 + (data.size() - 1) / maximum_trace_points);
    const auto first_trace_center = std::min(trace_stride / 2, data.size() - 1);
    const auto look = data.size() == 256 ? 256u : Profile::mfsk_look_samples;
    const bool filter_excerpt = reference.mfsk_excerpt && data.size() == look;
    std::array<Sample, 256> baseband;
    tone.if_filter_radius = filter_excerpt ? look / 2 : 0;
    tone.if_sample_stride = static_cast<std::uint32_t>(trace_stride);
    tone.if_samples.resize(1 + (data.size() - 1 - first_trace_center) / trace_stride);
    const auto if_phase_step = tau / tone.if_timebase.period_samples();
    const auto if_step = std::polar(1., if_phase_step);
    const auto start_phase = tau * tone.if_timebase.cycles_at(tone.first_sample);
    auto if_rotation = std::polar(1., start_phase);
    std::complex<double> current_if_sum{}, next_if_sum{};
    double current_if_weight = 0, next_if_weight = 0;
    std::size_t trace_index = 0, next_trace_center = first_trace_center;

    std::array<std::size_t, points> starts{}, stops{};
    std::array<std::complex<double>, points> window_start{};
    for (std::size_t i = 0; i < points; ++i) {
        const auto center = (2 * i + 1) * data.size() / (2 * points);
        const auto half_aperture = aperture_samples / 2;
        starts[i] = center - std::min(center, half_aperture);
        stops[i] = std::min(data.size(), center + aperture_samples - half_aperture);
    }

    // Retain the prefix values at the measured window endpoints. The display
    // windows stop at the tone edges even when the center aperture is wider.
    std::complex<double> prefix{}, slice_start{};
    std::size_t begun = 0, ended = 0, slice = 1, slice_offset = 0;
    double slice_power = 0, raw_power = 0, peak_power = 0;
    std::uint32_t peak_offset = 0;
    std::array<double, points> mean_powers{}, peak_powers{};
    std::array<std::uint32_t, points> peak_offsets{};
    for (std::size_t i = 0; i <= data.size(); ++i) {
        while (begun < points && starts[begun] == i) window_start[begun++] = prefix;
        while (ended < points && stops[ended] == i) {
            tone.iq[ended] = Sample((prefix - window_start[ended]) / double(stops[ended] - starts[ended]));
            ++ended;
        }
        if (i == slice * data.size() / points) {
            const auto count = double(i - slice_offset);
            slice_power += std::norm(prefix - slice_start) / count;
            mean_powers[slice - 1] = raw_power / count;
            peak_powers[slice - 1] = peak_power;
            peak_offsets[slice - 1] = peak_offset;
            raw_power = peak_power = 0;
            slice_start = prefix;
            slice_offset = i;
            ++slice;
        }
        if (i == data.size()) break;
        const auto sample = std::complex<double>(data[i]);
        const auto power = std::norm(sample);
        raw_power += power;
        if (power > peak_power) {
            peak_power = power;
            peak_offset = static_cast<std::uint32_t>(i);
        }
        const auto translated = sample * rotation;
        prefix += translated;
        if (filter_excerpt) baseband[i] = Sample(translated);
        if (i == next_trace_center) {
            if (trace_index)
                tone.if_samples[trace_index - 1] = Sample(current_if_sum / current_if_weight);
            current_if_sum = std::exchange(next_if_sum, {});
            current_if_weight = std::exchange(next_if_weight, 0);
            next_trace_center += trace_stride;
            ++trace_index;
        }
        // At most two adjacent output centers have nonzero weights here.
        // Normalize the truncated support at both edges of the tone.
        const auto current_weight = static_cast<double>(next_trace_center - i);
        const auto next_weight = static_cast<double>(trace_stride) - current_weight;
        const auto observed_if = translated * if_rotation;
        current_if_sum += observed_if * current_weight;
        next_if_sum += observed_if * next_weight;
        current_if_weight += current_weight;
        next_if_weight += next_weight;
        if_rotation *= if_step;
        rotation *= step;
        step *= step_change;
    }
    tone.if_samples.back() = Sample(current_if_sum / current_if_weight);
    if (filter_excerpt) {
        // The four-sample decimator alone passes pilots into a short
        // MFSK trace. Smooth the measured complex envelope before placing
        // it at the display IF. Taper the edges of the observation too,
        // so truncating the moving window does not admit strong sidelobes.
        static const auto all_weights = [] {
            std::array<std::array<float, 256>, 2> result{};
            for (unsigned variant = 0; variant < 2; ++variant) {
                const auto n = variant ? 256u : Profile::mfsk_look_samples;
                for (unsigned i = 0; i < n / 2; ++i) {
                    const double angle = 2 * std::numbers::pi * i / n;
                    result[variant][i] = float(.42 + .5 * std::cos(angle) + .08 * std::cos(2 * angle));
                }
            }
            return result;
        }();
        const auto& weights = all_weights[look == 256];
        for (std::size_t bin=0; bin<tone.if_samples.size(); ++bin) {
            const auto center = tone.if_sample_center(bin);
            Sample sum{};
            float total=0;
            for (std::size_t i=0; i<look; ++i) {
                const auto taper = weights[look/2 - std::min(i,look-1-i)];
                const auto weight = weights[i<center ? center-i : i-center] * taper;
                sum += weight * baseband[i];
                total += weight;
            }
            tone.if_samples[bin] = (sum / total) * std::polar(1.f,float(start_phase + center * if_phase_step));
        }
    }
    // Length-weighted coherent power relative to the mean projected power
    // of the eight disjoint short subapertures.
    if (slice_power > 0)
        tone.coherence = static_cast<float>(std::clamp(std::norm(prefix) / (data.size() * slice_power), 0., 1.));

    // Use a robust tone-wide level so a short burst cannot mask itself by
    // raising its slice's RMS. Check occupancy around each peak, across slice
    // boundaries, to exclude sustained changes in level.
    auto ordered_powers = mean_powers;
    const auto median = ordered_powers.begin() + points / 2;
    std::nth_element(ordered_powers.begin(), median, ordered_powers.end());
    constexpr double minimum_crest = 3.5;
    constexpr double maximum_crest = 16;
    const std::size_t burst_samples = iq_rate * 8 / 1000;
    for (std::size_t i = 0; i < points; ++i) {
        const auto peak = peak_powers[i];
        const auto reference_power = std::max(*median, peak / (maximum_crest * maximum_crest));
        const auto elevated_power = peak / (minimum_crest * minimum_crest);
        if (!(peak > 0 && elevated_power >= reference_power)) continue;
        const std::size_t offset = peak_offsets[i];
        const auto begin = offset - std::min(offset, burst_samples);
        const auto end = std::min(data.size(), offset + burst_samples + 1);
        const auto neighborhood = data.subspan(begin, end - begin);
        const auto occupied = std::ranges::count_if(neighborhood, [elevated_power](Sample sample) {
            return std::norm(std::complex<double>(sample)) >= elevated_power;
        });
        if (static_cast<std::size_t>(occupied) <= burst_samples)
            tone.impulses[i] = {peak_offsets[i], static_cast<float>(std::sqrt(peak / reference_power))};
    }
    return prefix;
}

// Resolve only the keyed plan for the current word. Feed consecutive measured
// samples from a flat tone to the same projection used for RX tone display.
// Long tones repeat on the cell grid. A guarded RF change can mute the
// onset cell completely. Choose a complete flat cell without changing the
// keyed phase or retaining IQ across a long hold.
inline std::size_t transmit_scope_offset(const Profile& profile, std::size_t slot, std::uint64_t ordinal = 0) {
    const auto onset = profile.tone_offset(slot, ordinal);
    if (!profile.fhss.enabled() || !profile.long_tone_energy()) return onset;
    const auto dwell = profile.dwell_samples();
    const auto edge = profile.flat_offset();
    const auto first = onset / dwell * dwell;
    for (const auto start : {first, first + dwell}) {
        const auto offset = std::max(onset, (start + edge + cell_samples - 1) / cell_samples * cell_samples);
        if (offset + cell_samples + edge <= std::min(start + dwell, profile.block_samples()) &&
            offset + cell_samples <= onset + profile.tone_samples()) return offset;
    }
    return onset;
}

class TransmitToneObserver {
public:
    TransmitToneObserver(const Profile& profile, const Crypto& key, std::uint64_t first_ordinal,
                         std::span<const std::uint16_t> payloads, std::uint64_t data_start,
                         const ObserveTone& observe, bool word_local_carrier = false,
                         std::optional<std::uint64_t> opening_address = {}, bool noise = false)
        : profile_(profile), key_(key), first_ordinal_(first_ordinal), payloads_(payloads),
          data_start_(data_start), observe_(observe), word_local_carrier_(word_local_carrier),
          context_(profile, key, first_ordinal, opening_address, payloads, noise), noise_(noise) {}

    void append(const CaptureRow& row) {
        if (!observe_) return;
        if (row.gap_before) samples_.clear();
        const auto row_size = std::min(row.sample_count, row.iq.size());
        const auto tone_length = profile_.tone_samples();
        // Show a measured onset cell for an extended hold. Retaining its
        // entire duration would delay the scope and allocate up to 100 MiB.
        const auto scope_length = profile_.long_tone_energy() || profile_.sub9() ||
                                  (profile_.coded_mfsk && tone_length > profile_.spacing_interval_samples())
            ? profile_.spacing_interval_samples() : tone_length;
        const auto slots = std::views::iota(std::size_t{0}, profile_.tone_count());
        auto used = row.first_sample < data_start_ ?
            static_cast<std::size_t>(std::min<std::uint64_t>(row_size, data_start_ - row.first_sample)) : 0;
        while (used < row_size) {
            const auto sample = row.first_sample + used;
            const auto offset = sample - data_start_;
            const auto word = profile_.word_index(first_ordinal_, offset);
            if (!noise_ && word >= payloads_.size()) return;
            const auto word_start = profile_.word_offset(first_ordinal_, word);
            const auto ordinal = first_ordinal_ + word * profile_.address_step();
            const auto block = profile_.word_samples(ordinal);
            const auto in_word = static_cast<std::size_t>(offset - word_start);
            if (!noise_ && payloads_[word] == quiet_transmit_slot) {
                samples_.clear();
                used += std::min(row_size - used, block - in_word);
                continue;
            }
            const auto slot = std::ranges::upper_bound(slots, in_word, {}, [&](std::size_t i) {
                return profile_.tone_offset(i, ordinal) + tone_length;
            });
            if (slot == slots.end()) {
                used += std::min(row_size - used, block - in_word);
                continue;
            }
            const auto in_word_first = transmit_scope_offset(profile_, *slot, ordinal);
            if (in_word < in_word_first) {
                used += std::min(row_size - used, in_word_first - in_word);
                continue;
            }
            const auto tone_offset = in_word - in_word_first;
            if (tone_offset >= scope_length) {
                used += std::min(row_size - used, profile_.tone_offset(*slot, ordinal) + tone_length - in_word);
                continue;
            }
            const auto first = sample - tone_offset;
            const auto count = std::min(row_size - used, scope_length - tone_offset);
            if (!tone_offset) {
                samples_.clear();
                tone_first_ = first;
            }
            if (first == tone_first_ && samples_.size() == tone_offset) {
                samples_.insert(samples_.end(), row.iq.begin() + used, row.iq.begin() + used + count);
                if (samples_.size() == scope_length) {
                    emit(static_cast<std::size_t>(word), *slot, first);
                    samples_.clear();
                }
            } else {
                // An observer gap cannot close a partially measured tone.
                samples_.clear();
            }
            used += count;
        }
    }

private:
    void emit(std::size_t word, std::size_t slot, std::uint64_t first) {
        if (schedule_word_ != word) {
            schedule_ = {};
            schedule_ = context_.schedule_at(word);
            schedule_word_ = word;
            const auto data = noise_ ? noise_word(key_, word) : payloads_[word];
            masked_word_ = (data & 0x03ffU) ^ schedule_.word_mask;
            if (word_local_carrier_ && !profile_.fhss.enabled() && !profile_.smooth_tones()) {
                // Long held tones retain their word-local audio origin.
                // Smooth DATA and FHSS share the continuous monitor carrier.
                // A running noise stream can exceed the 32-bit PCM frame
                // range even when every individual word fits on the host.
                const auto frame = pcm_frame_at_iq(profile_, data_start_) +
                    pcm_frame_at_iq(profile_, profile_.word_offset(first_ordinal_, word));
                constexpr auto tau = 2 * std::numbers::pi;
                const auto phase = audio_carrier_phase(profile_.transmit_audio_center_hz(), frame);
                phase_correction_ = static_cast<float>(std::remainder(phase, tau));
            }
        }
        const auto& planned = schedule_.tones[slot];
        ScopeTone tone{.first_sample = first, .end_sample = first + samples_.size(),
            .slot = static_cast<unsigned>(slot), .position = planned.position[masked_word_],
            .if_timebase = ScopeTimebase::from_profile(profile_)};
        if (profile_.fhss.enabled()) {
            const auto dwell = profile_.dwell_samples();
            const auto phase = profile_.dwell_phase(schedule_.ordinal);
            const auto hop = (phase + transmit_scope_offset(profile_, slot, schedule_.ordinal)) / dwell;
            tone.hop_shift_hz = hop == (phase + profile_.tone_offset(slot, schedule_.ordinal)) / dwell ?
                profile_.fhss.shifts_hz[planned.fhss_channel] :
                fhss_shifts(profile_, key_, schedule_.ordinal, schedule_.utc_opening, hop, 1).front();
        }
        project_scope_tone(tone, samples_, {.mfsk_excerpt = profile_.coded_mfsk});
        tone.expected_phase = keyed_phase_radians(planned.phase_quarters);
        tone.phase_correction = phase_correction_;
        tone.phase_alignment_verified = true;
        tone.sampled_excerpt = samples_.size() < profile_.tone_samples();
        observe_(std::move(tone));
    }

    const Profile& profile_;
    const Crypto& key_;
    std::uint64_t first_ordinal_;
    std::span<const std::uint16_t> payloads_;
    std::uint64_t data_start_;
    const ObserveTone& observe_;
    bool word_local_carrier_;
    TransmissionWordContext context_;
    bool noise_;
    std::uint16_t masked_word_ = 0;
    std::vector<Sample> samples_;
    std::uint64_t tone_first_ = 0;
    Schedule schedule_;
    std::size_t schedule_word_ = std::numeric_limits<std::size_t>::max();
    float phase_correction_ = 0;
};

} // namespace datapump::matrix::detail
