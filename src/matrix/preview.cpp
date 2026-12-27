#include "datapump/matrix/preview.hpp"

#include "datapump/crypto.hpp"
#include "datapump/execution.hpp"
#include "datapump/types.hpp"

#include "matrix/cover.hpp"
#include "matrix/tone_transition.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>

namespace datapump::matrix {
namespace {
using modem::detail::search_fft::FloatPlan;
using modem::detail::search_fft::fft;

constexpr std::size_t maximum_preview_samples = 32ULL * 1024 * 1024 / sizeof(Sample);
constexpr std::size_t maximum_preview_rows = 512;

}

TransmitPreview preview_transmission(const Profile& profile, const Crypto& key,
                                     std::uint64_t ordinal, std::uint16_t word,
                                     const TransmitPreviewOptions& options,
                                     std::stop_token stop) {
    profile.validate();
    if (word >= words) throw Error("Matrix preview word must fit the configured 10-bit word.");
    if (!std::isfinite(options.cover_ratio) || options.cover_ratio < 0 || options.cover_ratio > 16)
        throw Error("Matrix preview cover ratio must be finite and between 0 and 16.");
    if (!std::isfinite(options.block_en0_db) || options.block_en0_db < -40 ||
        options.block_en0_db > 100)
        throw Error("Matrix preview block E/N0 must be between -40 and 100 dB.");
    if (options.carrier && options.helper)
        throw Error("Matrix preview cannot combine the Console carrier with experimental Helper.");
    const bool long_hold = profile.long_tone_energy()||profile.sub9();
    if (long_hold && (options.helper || options.cover_ratio > 0))
        throw Error("Extended weak-signal Matrix preview supports DATA-only waveforms.");
    if (profile.coded_mfsk && (options.helper || options.cover_ratio > 0))
        throw Error("Coded Matrix MFSK preview supports DATA-only waveforms.");
    if (profile.fhss.enabled() && (options.helper || options.cover_ratio > 0))
        throw Error("FHSS Matrix preview supports DATA-only waveforms.");
    if (options.helper) {
        options.helper->validate();
        if (profile.position_pool != PositionPool::hf_guarded_128 ||
            profile.nominal_shift_hz != 0 || profile.hopping)
            throw Error("Matrix preview Helper requires the unshifted, non-hopping guarded pool.");
    }

    const std::size_t lead = options.helper ? options.helper->lead_samples() : 0;
    const std::size_t tail = options.helper ? options.helper->tail_samples() : 0;
    const auto data_samples = profile.word_samples(ordinal);
    std::optional<CarrierWaveform> carrier;
    if (options.carrier) carrier.emplace(profile, *options.carrier, ordinal, data_samples,
        options.utc_opening ? std::optional{utc_opening_time(*options.utc_opening, profile)} : std::nullopt, &key);
    const bool coded_mfsk = profile.coded_mfsk;
    if (!long_hold && !coded_mfsk && (data_samples > maximum_preview_samples ||
        lead > maximum_preview_samples - data_samples ||
        tail > maximum_preview_samples - data_samples - lead))
        throw Error("Matrix transmit preview exceeds its bounded source capacity.");
    const auto schedule = options.utc_opening ? make_utc_opening_schedule(profile, key, *options.utc_opening) :
        make_schedule(profile, key, ordinal);
    if (schedule.ordinal != ordinal) throw Error("Matrix preview UTC opening does not match the DATA word address.");
    std::vector<Sample> waveform;
    if (long_hold) {
        // Retain one keyed cell per frequency in the repeating long hold.
        waveform.resize(profile.tone_count() * cell_samples);
        for (std::size_t tone = 0; tone < profile.tone_count(); ++tone)
            detail::long_tone_cell(schedule, word, tone,
                std::span(waveform).subspan(tone * cell_samples).first<cell_samples>());
    } else if (!coded_mfsk) {
        waveform = modulate(profile, schedule, word);
    }
    if (options.cover_ratio > 0) {
        // The preview repeats the same private shaped-cover realization. This
        // deterministic fixture is only a display aid, not a transmit key.
        constexpr std::uint64_t preview_cover_seed = 0x4d41545249585056ULL;
        detail::cover::add(waveform, profile, options.cover_ratio, preview_cover_seed);
    }
    const auto data_start = lead;
    const auto data_end = data_start + waveform.size();
    std::vector<Sample> composite;
    // Coded MFSK renders just the requested FFT rows below, with no
    // full-word allocation or ancillary signals.
    if (!lead && !tail) {
        composite = std::move(waveform);
    } else {
        composite.reserve(data_end + tail);
        composite.resize(lead);
        composite.insert(composite.end(), waveform.begin(), waveform.end());
        composite.resize(data_end + tail);
    }
    if (options.helper)
        mix_helper(composite, profile, data_start, data_end, *options.helper, stop);

    const auto total_rows = ((long_hold || coded_mfsk ? data_samples : composite.size()) + cell_samples - 1) / cell_samples;
    const auto row_count = std::min(maximum_preview_rows, total_rows);
    const double noise_power = profile.data_energy_samples() /
        (std::pow(10.0, options.block_en0_db / 10.0) * cell_samples);
    TransmitPreview result;
    result.rows.resize(row_count);
    result.first_hz = profile.transmit_audio_center_hz() - profile.iq_rate_hz() / 2.0;
    result.iq_rate = profile.iq_rate_hz();
    if (coded_mfsk)
        result.coded_glide_limit_ms = 2000. * detail::transition_support(profile) / result.iq_rate;
    result.bin_spacing_hz = profile.bin_spacing_hz();
    result.noise_reference_db = 10 * std::log10(noise_power);
    const FloatPlan plan(preview_columns, stop);
    std::array<std::complex<float>, preview_columns> spectrum{};
    const auto layout = profile.dwell_layout();
    const auto fades = profile.train_fades(ordinal, {});
    const auto position = [&](std::size_t slot) { return schedule.tones[slot].position[word ^ schedule.word_mask]; };
    const auto coded_sample = [&](std::size_t sample) -> Sample {
        auto slot = sample / profile.tone_samples();
        float gain = 1.f;
        bool up = false, down = false;
        if (profile.guarded_hops()) {
            const auto group = layout.locate(ordinal, sample).group;
            const auto edge = profile.group_envelope(group, ordinal);
            if (sample < edge.begin || sample >= edge.end) return {};
            const auto first = group * layout.tones;
            const auto onset = profile.tone_offset(first, ordinal);
            const auto last = std::min<std::size_t>(first + layout.tones, profile.tone_count()) - 1;
            slot = sample < onset ? first : std::min<std::size_t>(
                last, first + (sample - onset) / profile.tone_samples());
            up = slot == first && edge.ramp_up;
            down = slot == last && edge.ramp_down;
            const auto ramp = profile.ramp_samples();
            const auto fade = [ramp](std::size_t i) {
                return float(.5 - .5 * std::cos(std::numbers::pi * double(i) / (ramp - 1)));
            };
            if (edge.ramp_up && sample < onset) gain = fade(sample - edge.begin);
            if (edge.ramp_down && edge.end - sample <= ramp) gain = fade(edge.end - 1 - sample);
            if (fades.previous && sample < ramp) gain *= fade(sample);
            if (fades.next && data_samples - sample <= ramp) gain *= fade(data_samples - 1 - sample);
        } else if (sample < detail::mfsk_edge_samples || data_samples - sample <= detail::mfsk_edge_samples)
            gain = float(detail::mfsk_edge_gain(unsigned(std::min(sample, data_samples - 1 - sample))));
        const auto& tone = schedule.tones[slot];
        const auto bin = int(position(slot)) + first_bin;
        const auto onset = profile.tone_offset(slot, ordinal);
        const auto phase = tone.phase_quarters * (cell_samples / 4u) +
            unsigned(bin) * unsigned(sample - onset);
        auto value = Sample(detail::iq_grid_phases()[phase & (cell_samples - 1u)]) * gain;
        // Use the simulator's bounded phase lookup at the physical join.
        // Samples on guarded hop ramps have no adjacent DATA tone.
        const auto end = onset + profile.tone_samples();
        if (sample >= onset && sample < end) {
            const auto turn = [&](std::size_t a) {
                return int(schedule.tones[a + 1].phase_quarters) - int(schedule.tones[a].phase_quarters);
            };
            const auto n = profile.tone_samples();
            if (slot && !up && sample - onset < detail::mfsk_max_transition_samples)
                value *= Sample(detail::mfsk_rotation(position(slot - 1), position(slot), n, turn(slot - 1),
                                                      true, unsigned(sample - onset)));
            if (slot + 1 < profile.tone_count() && !down && end - sample < detail::mfsk_max_transition_samples)
                value *= Sample(detail::mfsk_rotation(position(slot), position(slot + 1), n, turn(slot),
                                                      false, unsigned(end - sample)));
        }
        return value;
    };
    const double row_stride = row_count == total_rows ? 1.0 :
        static_cast<double>(total_rows) / row_count;
    for (std::size_t row_index = 0; row_index < row_count; ++row_index) {
        if ((row_index & 15U) == 0) {
            if (stop.stop_requested()) throw Error("Matrix transmit preview stopped.");
            execution::checkpoint();
        }
        const auto source_row = std::min(total_rows - 1,
            static_cast<std::size_t>(std::floor(row_index * row_stride)));
        const auto first_sample = source_row * cell_samples;
        const auto stored_sample = long_hold ?
            (source_row / profile.cells_per_tone) * cell_samples : first_sample;
        const auto available = coded_mfsk ? std::min<std::size_t>(cell_samples, data_samples - first_sample) :
            std::min<std::size_t>(cell_samples, composite.size() - stored_sample);
        spectrum.fill({});
        if (coded_mfsk) {
            for (std::size_t i = 0; i < available; ++i) spectrum[i] = coded_sample(first_sample + i);
        } else {
            std::copy_n(composite.begin() + static_cast<std::ptrdiff_t>(stored_sample),
                        available, spectrum.begin());
        }
        if (long_hold && profile.smooth_tones()) {
            const auto slot = source_row / profile.cells_per_tone;
            const auto cell = source_row % profile.cells_per_tone;
            const auto at = [&](std::size_t i) {
                return selected_tone(schedule.tones[i], word ^ schedule.word_mask);
            };
            const auto radius = detail::transition_support(profile);
            if (slot && cell == 0)
                for (unsigned i = 0; i < radius; ++i)
                    spectrum[i] *= Sample(detail::rolling_rotation(profile, at(slot - 1), at(slot), true, i));
            if (slot + 1 < profile.tone_count() && cell + 1 == profile.cells_per_tone)
                for (unsigned i = 1; i < radius; ++i)
                    spectrum[cell_samples - i] *= Sample(detail::rolling_rotation(profile, at(slot), at(slot + 1), false, i));
        }
        if (long_hold && profile.fhss.enabled()) {
            for (std::size_t i = 0; i < available; ++i)
                spectrum[i] *= profile.fhss_gain(first_sample + i);
        }
        if (carrier) {
            for (std::size_t i = 0; i < available; ++i)
                spectrum[i] += static_cast<Sample>(carrier->sample(double(first_sample + i)));
        }
        fft(spectrum, false, plan, stop);
        auto& output = result.rows[row_index];
        output.first_sample = first_sample;
        constexpr double normalization = 1.0 / (cell_samples * cell_samples);
        for (unsigned column = 0; column < preview_columns; ++column) {
            const auto bin = (column + preview_columns / 2) % preview_columns;
            const double tone_power = std::norm(std::complex<double>(spectrum[bin])) * normalization;
            output.power_db[column] = static_cast<float>(10 * std::log10(
                std::max(noise_power + tone_power, 1.e-30)));
        }
    }
    return result;
}

} // namespace datapump::matrix
