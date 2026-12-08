#pragma once

#include "datapump/matrix/session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <ranges>
#include <tuple>
#include <utility>
#include <vector>

namespace datapump::matrix::detail {

struct ToneReference {
    double samples_after_onset = 0;
    double samples_since_word = 0;
    double clock_scale = 1;
    double carrier_hz = 0;
    double drift_hz_per_second = 0;
};

inline void project_scope_tone(ScopeTone& tone, std::span<const Sample> data,
                               const ToneReference& reference = {}) {
    constexpr auto points = std::tuple_size_v<decltype(ScopeTone::iq)>;
    if (data.size() < points) return;

    constexpr double tau = 2 * std::numbers::pi;
    constexpr double sample_seconds = 1. / sample_rate;
    const auto aperture_samples = static_cast<std::size_t>(std::lround(cell_samples / reference.clock_scale));
    const auto tone_hz = (first_bin + tone.position) * double(spacing_hz);
    const auto elapsed = reference.samples_since_word / sample_rate;
    const auto drift = reference.drift_hz_per_second;
    // Start the tone oscillator at its onset and keep one carrier and drift
    // reference across the word. The observed keyed phase is left intact.
    auto rotation = std::polar(1., -tau * (tone_hz * reference.samples_after_onset * reference.clock_scale / sample_rate +
        reference.carrier_hz * elapsed * reference.clock_scale + .5 * drift * elapsed * elapsed));
    auto step = std::polar(1., -tau * ((tone_hz + reference.carrier_hz) * reference.clock_scale +
        drift * (elapsed + .5 * sample_seconds)) * sample_seconds);
    const auto step_change = std::polar(1., -tau * drift * sample_seconds * sample_seconds);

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
    double slice_power = 0;
    for (std::size_t i = 0; i <= data.size(); ++i) {
        while (begun < points && starts[begun] == i) window_start[begun++] = prefix;
        while (ended < points && stops[ended] == i) {
            tone.iq[ended] = Sample((prefix - window_start[ended]) / double(stops[ended] - starts[ended]));
            ++ended;
        }
        if (i == slice * data.size() / points) {
            slice_power += std::norm(prefix - slice_start) / double(i - slice_offset);
            slice_start = prefix;
            slice_offset = i;
            ++slice;
        }
        if (i == data.size()) break;
        prefix += std::complex<double>(data[i]) * rotation;
        rotation *= step;
        step *= step_change;
    }
    // Length-weighted coherent power relative to the mean projected power
    // of the eight disjoint short subapertures.
    if (slice_power > 0)
        tone.coherence = static_cast<float>(std::clamp(std::norm(prefix) / (data.size() * slice_power), 0., 1.));
}

// Resolve only the keyed plan for the current word. Feed consecutive measured
// samples from a flat tone to the same projection used for RX tone display.
class TransmitToneObserver {
public:
    TransmitToneObserver(const Profile& profile, const Crypto& key, std::uint64_t first_ordinal,
                         std::span<const std::uint16_t> payloads, std::uint64_t data_start,
                         const ObserveTone& observe)
        : profile_(profile), key_(key), first_ordinal_(first_ordinal), payloads_(payloads),
          data_start_(data_start), observe_(observe) {}

    void append(const CaptureRow& row) {
        if (!observe_) return;
        if (row.gap_before) samples_.clear();
        const auto row_size = std::min(row.sample_count, row.iq.size());
        const auto block = profile_.block_samples();
        const auto tone_length = profile_.tone_samples();
        const auto slots = std::views::iota(std::size_t{0}, profile_.tone_count());
        auto used = row.first_sample < data_start_ ?
            static_cast<std::size_t>(std::min<std::uint64_t>(row_size, data_start_ - row.first_sample)) : 0;
        while (used < row_size) {
            const auto sample = row.first_sample + used;
            const auto offset = sample - data_start_;
            const auto word = offset / block;
            if (word >= payloads_.size()) return;
            const auto in_word = static_cast<std::size_t>(offset % block);
            const auto slot = std::ranges::upper_bound(slots, in_word, {}, [&](std::size_t i) {
                return profile_.tone_offset(i) + tone_length;
            });
            if (slot == slots.end()) {
                used += std::min(row_size - used, block - in_word);
                continue;
            }
            const auto in_word_first = profile_.tone_offset(*slot);
            if (in_word < in_word_first) {
                used += std::min(row_size - used, in_word_first - in_word);
                continue;
            }
            const auto tone_offset = in_word - in_word_first;
            const auto first = sample - tone_offset;
            const auto count = std::min(row_size - used, tone_length - tone_offset);
            if (!tone_offset) {
                samples_.clear();
                tone_first_ = first;
            }
            if (first == tone_first_ && samples_.size() == tone_offset) {
                samples_.insert(samples_.end(), row.iq.begin() + used, row.iq.begin() + used + count);
                if (samples_.size() == tone_length) {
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
            schedule_ = make_schedule(profile_, key_, first_ordinal_ + word);
            schedule_word_ = word;
        }
        const auto payload = static_cast<std::uint16_t>((payloads_[word] & 0x03ffU) ^ schedule_.word_mask);
        ScopeTone tone{.first_sample = first, .end_sample = first + samples_.size(),
            .slot = static_cast<unsigned>(slot), .position = schedule_.tones[slot].position[payload]};
        project_scope_tone(tone, samples_);
        observe_(std::move(tone));
    }

    const Profile& profile_;
    const Crypto& key_;
    std::uint64_t first_ordinal_;
    std::span<const std::uint16_t> payloads_;
    std::uint64_t data_start_;
    const ObserveTone& observe_;
    std::vector<Sample> samples_;
    std::uint64_t tone_first_ = 0;
    Schedule schedule_;
    std::size_t schedule_word_ = std::numeric_limits<std::size_t>::max();
};

} // namespace datapump::matrix::detail
