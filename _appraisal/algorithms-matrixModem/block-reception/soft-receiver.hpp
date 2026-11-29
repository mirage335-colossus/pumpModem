#pragma once

#include "colored-noise-floor.hpp"
#include "statistical-combining.hpp"
#include "../detector-ui/helper-pilot-channel.hpp"

// Include after the native Schedule and FFT definitions.
namespace {

struct SoftWordBank {
    std::array<matrix_fsk::CandidateEvidence, words> energy{}, correlated{};
    std::array<std::complex<double>, words> flat{}, pilot{};
    std::array<double, words> pilot_weight{};
    unsigned tone_count{}, pilot_tone_count{};
};

enum class SoftRoute { Energy, Correlated, Flat, Pilot };

struct SoftProjectionCapture {
    std::array<std::array<float, positions>, tones> fft_power{};
    ProjectionBlock bins;
    ProjectionBlock pilot_weights;
};

double soft_word_score(const SoftWordBank& bank, SoftRoute route, int word) {
    switch (route) {
    case SoftRoute::Energy: return bank.energy[word].standardized();
    case SoftRoute::Correlated: return bank.correlated[word].standardized();
    case SoftRoute::Flat:
        return bank.tone_count ? std::norm(bank.flat[word]) / bank.tone_count : -INFINITY;
    case SoftRoute::Pilot:
        return bank.pilot_tone_count >= bank.tone_count / 2 && bank.pilot_weight[word] > 0.
            ? std::norm(bank.pilot[word]) / bank.pilot_weight[word] : -INFINITY;
    }
    return -INFINITY;
}

[[maybe_unused]] Best best_soft_word(const SoftWordBank& bank, SoftRoute route) {
    Best result;
    for (int word = 0; word < words; ++word) {
        const double score = soft_word_score(bank, route, word);
        if (score > result.score) result = {score, word};
    }
    return result;
}

[[maybe_unused]] bool accumulate_soft_words(std::span<const Sample> input, const Schedule& schedule,
        const FloatPlan& plan, const matrix_fsk::CovarianceModel& model, int offset, SoftWordBank& bank,
        const matrix_detector_mockup::HelperPilotChannel* helper = nullptr, std::size_t input_origin = 0,
        double known_sample_variance = 0., SoftProjectionCapture* capture = nullptr) {
    const int aperture = pad + offset;
    if (aperture < 0 || static_cast<std::size_t>(aperture + nsamples) > input.size()) return false;
    const int lower = schedule.first_position;
    const int upper = lower + schedule.position_count;
    if (lower < 0 || upper > positions || upper <= lower) return false;

    ProjectionBlock observations{};
    std::array<float, tones> row_floor{};
    Projection correction{};
    for (int p = lower; p < upper; ++p)
        correction[p] = static_cast<Sample>(std::polar(1., -tau * (p - positions / 2) * offset / nfft));
    for (int t = 0; t < tones; ++t) {
        std::array<Sample, nfft> spectrum{};
        std::copy_n(input.begin() + aperture + t * nfft, nfft, spectrum.begin());
        fft(spectrum, false, plan);
        std::array<float, positions> power{};
        const auto phase = inverse_quarter_turn[schedule.quarter_phase[t]];
        for (int p = lower; p < upper; ++p) {
            const auto value = spectrum[fft_bin(p)];
            power[p - lower] = std::norm(value);
            if (!std::isfinite(power[p - lower])) return false;
            observations[t][p] = value * phase * correction[p];
        }
        row_floor[t] = quantile(std::span(power).first(schedule.position_count), schedule.position_count / 2);
    }

    // Use a common floor for a sparsely occupied DATA band. Estimate local
    // scales for pronounced persistent lines and broadband impulsive rows.
    double floor = known_sample_variance * nfft;
    const bool estimate_floor = !(floor > 0.);
    if (estimate_floor) {
        auto scratch = row_floor;
        floor = quantile(scratch, tones / 2) / std::log(2.);
    }
    if (!(floor > 0.) || !std::isfinite(floor)) return false;
    std::array<float, positions> frequency_floor{};
    Projection delayed_gain{};
    for (int p = lower; p < upper; ++p) {
        if (estimate_floor) {
            std::array<float, tones> column{};
            for (int t = 0; t < tones; ++t) column[t] = std::norm(observations[t][p]);
            frequency_floor[p] = quantile(column, tones / 2) / std::log(2.f);
        }
        if (helper) {
            const double hz = (p - positions / 2) * matrix_detector_mockup::frequency_step_hz;
            delayed_gain[p] = static_cast<Sample>(std::polar(1., -tau * hz * helper->excess_delay_seconds()));
        }
    }
    ProjectionBlock pilot_weights{};
    std::array<bool, tones> pilot_rows{};
    std::vector<float> gain_power, received_power;
    if (helper && estimate_floor) {
        gain_power.reserve(tones * schedule.position_count);
        received_power.reserve(tones * schedule.position_count);
    }
    for (int t = 0; t < tones; ++t) {
        const auto paths = helper ? helper->paths_at(input_origin + aperture + (t + .5) * nfft) : std::nullopt;
        if (!paths) continue;
        pilot_rows[t] = true;
        for (int p = lower; p < upper; ++p) {
            const auto gain = (*paths)[0] + (*paths)[1] * std::complex<double>(delayed_gain[p]);
            pilot_weights[t][p] = static_cast<Sample>(std::conj(gain));
            if (estimate_floor) {
                gain_power.push_back(std::norm(pilot_weights[t][p]));
                received_power.push_back(std::norm(observations[t][p]));
            }
        }
    }
    const auto fading_floor = matrix_fsk::fit_fading_noise(gain_power, received_power, floor);
    // When pilot taps are unavailable, look for a resolved spectral shape
    // in the DATA-band noise itself. Overlapping 32-bin medians resist sparse
    // tones and resolve a broad fade. Keep the common estimate on white-like
    // input, where local estimates would add variance without information.
    constexpr int tile_bins = 16;
    std::array<std::array<float, (positions + tile_bins - 1) / tile_bins>, tones> local_noise{};
    const int groups = (schedule.position_count + tile_bins - 1) / tile_bins;
    bool local_shape = false;
    if (estimate_floor && (!fading_floor || std::find(pilot_rows.begin(), pilot_rows.end(), false) != pilot_rows.end())) {
        unsigned colored_rows = 0;
        for (int t = 0; t < tones; ++t) {
            auto& row = local_noise[t];
            for (int group = 0; group < groups; ++group) {
                std::array<float, 2 * tile_bins> power{};
                const int width = std::min(2 * tile_bins, schedule.position_count);
                const int begin = std::clamp(lower + group * tile_bins - tile_bins / 2, lower, upper - width);
                for (int j = 0; j < width; ++j)
                    power[j] = std::norm(observations[t][begin + j]);
                row[group] = quantile(std::span(power).first(width), width / 2) / std::log(2.f);
            }
            const auto [min_bin, max_bin] = std::minmax_element(row.begin(), row.begin() + groups);
            colored_rows += *max_bin > 4. * std::max<double>(*min_bin, floor / 16.);
        }
        local_shape = colored_rows >= tones / 4;
    }
    for (int t = 0; t < tones; ++t) {
        const double broadband = row_floor[t] / std::log(2.);
        for (int p = lower; p < upper; ++p) {
            double local_floor = floor;
            if (pilot_rows[t] && fading_floor) {
                local_floor = fading_floor->floor(std::norm(pilot_weights[t][p]));
            } else if (local_shape) {
                const double position = std::clamp((p - lower + .5) / tile_bins - .5, 0., double(groups - 1));
                const int first_group = static_cast<int>(position);
                const int next_group = std::min(first_group + 1, groups - 1);
                const auto& row = local_noise[t];
                const double projected = std::lerp<double>(row[first_group], row[next_group], position - first_group);
                local_floor = .875 * projected + .125 * floor;
            }
            double scale = local_floor;
            if (estimate_floor && frequency_floor[p] > 4. * std::max(floor, local_floor))
                scale = frequency_floor[p];
            if (estimate_floor && broadband > 4. * scale) scale = broadband;
            const float inverse_rms = static_cast<float>(1. / std::sqrt(scale));
            auto& observation = observations[t][p];
            observation *= inverse_rms;
            const float power = std::norm(observation);
            if (capture) capture->fft_power[t][p] = power;
            // An isolated bright tone crossing a searched aperture boundary
            // must not carry a new word by itself. Bound its influence while
            // preserving the unbounded FFT reading and the projection phase.
            constexpr float maximum_bin_evidence = 16.f;
            if (power > maximum_bin_evidence) observation *= std::sqrt(maximum_bin_evidence / power);
            pilot_weights[t][p] *= inverse_rms;
        }
    }
    if (!matrix_fsk::accumulate_covariance(observations, schedule.position, model,
                                         bank.energy, bank.correlated)) return false;
    for (int t = 0; t < tones; ++t) {
        const auto& row = observations[t];
        const auto& choice = schedule.position[t];
        for (int word = 0; word < words; ++word) {
            const int p = choice[word];
            bank.flat[word] += std::complex<double>(row[p]);
            if (pilot_rows[t]) {
                const auto weight = pilot_weights[t][p];
                bank.pilot[word] += std::complex<double>(row[p]) * std::complex<double>(weight);
                bank.pilot_weight[word] += std::norm(std::complex<double>(weight));
            }
        }
        bank.pilot_tone_count += pilot_rows[t];
    }
    bank.tone_count += tones;
    if (capture) {
        capture->bins = observations;
        capture->pilot_weights = pilot_weights;
    }
    return true;
}

} // namespace
