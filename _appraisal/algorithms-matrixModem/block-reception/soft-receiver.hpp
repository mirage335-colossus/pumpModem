#pragma once

#include "colored-noise-floor.hpp"
#include "statistical-combining.hpp"
#include "../detector-ui/helper-pilot-channel.hpp"

#include <cstdint>
#include <memory>

// Include after the native Schedule and FFT definitions.
namespace {

struct SoftWordBank {
    std::array<matrix_fsk::CandidateEvidence, words> energy{}, correlated{};
    std::array<std::complex<double>, words> flat{}, pilot{};
    std::array<double, words> pilot_weight{};
    std::uint64_t tone_count{}, pilot_tone_count{};
};

// Each aperture keeps only its latest usable rows from the current word.
struct SoftCovarianceHistory {
    static constexpr std::size_t capacity = matrix_fsk::CovarianceModel::maximum_supported_lag;
    using WordPositions = std::array<std::uint16_t, words>;
    std::array<Projection, capacity> projections;
    std::array<WordPositions, capacity> positions;
    std::size_t size{};

    void clear() { size = 0; }
};

constexpr int soft_arrival_oversampling = 4;
constexpr int soft_arrival_fft_size = nfft * soft_arrival_oversampling;
constexpr int soft_arrival_differences = 2 * positions - 1;
constexpr int soft_arrival_limit_quarters = pad * soft_arrival_oversampling;
static_assert(soft_arrival_differences <= soft_arrival_fft_size);

struct SoftArrivalBank {
    SoftArrivalBank() : coefficients(words * soft_arrival_differences) {}

    void clear() { std::fill(coefficients.begin(), coefficients.end(), Sample{}); }

    std::vector<Sample> coefficients;
};

struct SoftArrivalDecision {
    Best candidate;
    int arrival_quarters{};
};

struct SoftClockArrivalBank {
    double ppm{};
    SoftArrivalBank arrival;

    void clear() { arrival.clear(); }
};

using SoftArrivalTransform = std::array<Sample, soft_arrival_fft_size>;

void soft_arrival_transform(const SoftArrivalBank& arrival, int word, const FloatPlan& plan,
                            SoftArrivalTransform& spectrum) {
    constexpr int center = positions - 1;
    const auto coefficients = arrival.coefficients.begin() + word * soft_arrival_differences;
    spectrum.fill({});
    std::copy_n(coefficients + center, positions, spectrum.begin());
    std::copy_n(coefficients, center, spectrum.end() - center);
    // A late arrival contributes +2π delta_bin * arrival / nfft to a
    // conjugate-current cross product. The forward transform removes it.
    fft(spectrum, false, plan);
}

[[maybe_unused]] SoftArrivalDecision best_soft_arrival(const SoftWordBank& bank,
                                                       const SoftArrivalBank& arrival, const FloatPlan& plan) {
    SoftArrivalDecision result;
    SoftArrivalTransform spectrum;
    for (int word = 0; word < words; ++word) {
        const double variance = bank.correlated[word].variance;
        if (!(variance > 0.) || !std::isfinite(variance)) continue;
        const double inverse_deviation = 1. / std::sqrt(variance);
        soft_arrival_transform(arrival, word, plan, spectrum);
        const double diagonal = bank.energy[word].excess;
        const auto consider = [&](int quarters, int index) {
            const double score = (diagonal + 2. * spectrum[index].real()) * inverse_deviation;
            if (score > result.candidate.score) result = {{score, word}, quarters};
        };
        consider(0, 0);
        for (int q = 1; q <= soft_arrival_limit_quarters; ++q) {
            consider(q, q);
            consider(-q, soft_arrival_fft_size - q);
        }
    }
    return result;
}

[[maybe_unused]] bool check_soft_arrival() {
    constexpr int wanted = 173;
    constexpr std::array path{0, 351, 43, 276, 11, 175, 313, 92, 225, 67, 33, 212};
    constexpr int control_bin = 100;
    std::array<std::array<std::uint16_t, words>, path.size()> choice{};
    for (std::size_t row = 0; row < choice.size(); ++row) {
        choice[row].fill(control_bin);
        choice[row][wanted] = static_cast<std::uint16_t>(path[row]);
    }
    const FloatPlan plan(soft_arrival_fft_size);
    const matrix_fsk::CovarianceModel model(.16, 6.25, .5, 0., positions);
    SoftArrivalBank arrival;
    constexpr double tolerance = 2e-5;
    for (const int actual : {-47, 93}) {
        arrival.clear();
        SoftWordBank bank, reference;
        std::array<Projection, path.size()> observed{};
        for (std::size_t row = 0; row < observed.size(); ++row) {
            const double phase = -tau * (path[row] - positions / 2) * actual / soft_arrival_fft_size;
            observed[row][path[row]] = static_cast<Sample>(std::polar(1.25 + .04 * row, phase));
            observed[row][control_bin] = {0.2f, -0.1f};
        }
        for (int block = 0; block < 2; ++block) {
            if (!matrix_fsk::accumulate_covariance(observed, choice, model, bank.energy, bank.correlated,
                                                   arrival.coefficients) ||
                !matrix_fsk::accumulate_covariance(observed, choice, model, reference.energy,
                                                   reference.correlated)) return false;
        }
        const auto result = best_soft_arrival(bank, arrival, plan);
        if (result.candidate.word != wanted || result.arrival_quarters != actual) return false;

        SoftArrivalTransform spectrum;
        soft_arrival_transform(arrival, wanted, plan, spectrum);
        const double excess = bank.energy[wanted].excess;
        const double scale = std::sqrt(bank.correlated[wanted].variance);
        if (std::abs(bank.correlated[wanted].standardized()
                     - reference.correlated[wanted].standardized()) > 1e-12) return false;
        if (std::abs((excess + 2. * spectrum[0].real()) / scale
                     - bank.correlated[wanted].standardized()) > tolerance) return false;

        const auto coefficients = std::span(arrival.coefficients).subspan(wanted * soft_arrival_differences,
                                                                          soft_arrival_differences);
        for (int q = -soft_arrival_limit_quarters; q <= soft_arrival_limit_quarters; ++q) {
            std::complex<double> direct;
            for (int i = 0; i < soft_arrival_differences; ++i)
                direct += std::complex<double>(coefficients[i])
                    * std::polar(1., -tau * (i - positions + 1) * q / soft_arrival_fft_size);
            const int index = (q + soft_arrival_fft_size) % soft_arrival_fft_size;
            if (2. * std::abs(std::complex<double>(spectrum[index]) - direct) / scale > tolerance)
                return false;
        }
    }
    return true;
}

bool rephase_soft_clock(const ProjectionBlock& observations, ProjectionBlock& corrected,
                        int lower, int upper, double ppm, double first_sample_from_midpoint) {
    const double clock_fraction = ppm * 1e-6;
    if (!std::isfinite(clock_fraction) || clock_fraction <= -1. ||
        !std::isfinite(first_sample_from_midpoint)) return false;
    const double phase_slope = (tau / nfft) * clock_fraction / (1. + clock_fraction);
    for (int t = 0; t < tones; ++t) {
        // Evaluate the clock phase at the midpoint of each FFT aperture.
        // Keep the unknown delay at the word midpoint for the arrival search.
        const double phase_per_bin = phase_slope * (first_sample_from_midpoint + (t + .5) * nfft);
        const auto step = std::polar(1., phase_per_bin);
        auto rotation = std::polar(1., phase_per_bin * (lower - positions / 2));
        for (int p = lower; p < upper; ++p) {
            corrected[t][p] = static_cast<Sample>(std::complex<double>(observations[t][p]) * rotation);
            rotation *= step;
        }
    }
    return true;
}

[[maybe_unused]] bool check_soft_clock_arrival() {
    constexpr std::array bins{0, 1, 87, positions / 2, 298, 350, 351};
    constexpr double midpoint = 9.5 * nsamples;
    constexpr double arrival = -11.75;
    const auto actual_projection = [](int t, int p, double delay) {
        const double phase = -tau * (p - positions / 2) * delay / nfft;
        return std::polar(1. + .01 * t, phase);
    };
    const auto observed = std::make_unique<ProjectionBlock>();
    const auto corrected = std::make_unique<ProjectionBlock>();
    for (const double ppm : {-29.4, 30.}) {
        const double source_step = 1. / (1. + ppm * 1e-6);
        for (const auto offset : offsets) {
            const double origin = offset < 0 ? 4. * nsamples : 13. * nsamples;
            for (int t = 0; t < tones; ++t) {
                const double relative = origin + offset + (t + .5) * nfft - midpoint;
                const double physical_delay = arrival + relative - source_step * relative;
                for (const auto p : bins)
                    (*observed)[t][p] = static_cast<Sample>(actual_projection(t, p, physical_delay));
            }
            if (!rephase_soft_clock(*observed, *corrected, 0, positions, ppm, origin + offset - midpoint))
                return false;
            for (int t = 0; t < tones; ++t)
                for (const auto p : bins)
                    if (!(std::abs(std::complex<double>((*corrected)[t][p])
                                  - actual_projection(t, p, arrival)) <= 2e-6)) return false;
        }
    }
    constexpr std::size_t rows = 13;
    std::array<std::array<std::uint16_t, words>, rows> choice{};
    for (std::size_t row = 0; row < choice.size(); ++row)
        for (int word = 0; word < words; ++word)
            choice[row][word] = static_cast<std::uint16_t>(bins[(row + word) % bins.size()]);
    const matrix_fsk::CovarianceModel model(.16, 6.25, .5, .001, positions);
    const auto nominal = std::span(*observed).first(rows);
    const auto rotated = std::span(*corrected).first(rows);
    SoftWordBank base, duplicated;
    SoftArrivalBank duplicated_arrival;
    SoftClockArrivalBank bank{.ppm = 30., .arrival = {}};
    if (!matrix_fsk::accumulate_covariance(nominal, choice, model, base.energy, base.correlated) ||
        !matrix_fsk::accumulate_covariance(rotated, choice, model, duplicated.energy,
                                          duplicated.correlated, duplicated_arrival.coefficients) ||
        !matrix_fsk::accumulate_arrival_coefficients(rotated, choice, model, bank.arrival.coefficients) ||
        bank.arrival.coefficients != duplicated_arrival.coefficients) return false;
    for (int word = 0; word < words; ++word) {
        const double variance = base.correlated[word].variance;
        const double diagonal_error = std::abs(base.energy[word].excess - duplicated.energy[word].excess);
        if (variance != duplicated.correlated[word].variance || !(diagonal_error <= 2e-5 * std::sqrt(variance)))
            return false;
    }
    bank.clear();
    return bank.ppm == 30. && std::all_of(bank.arrival.coefficients.begin(), bank.arrival.coefficients.end(),
                                        [](Sample coefficient) { return coefficient == Sample{}; });
}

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
        double known_sample_variance = 0., SoftProjectionCapture* capture = nullptr,
        SoftArrivalBank* arrival = nullptr, std::span<SoftClockArrivalBank> clock = {},
        double word_midpoint_sample = 0., bool row_reference = false,
        SoftCovarianceHistory* history = nullptr, bool robust_row_reference = false) {
    const int aperture = pad + offset;
    if (aperture < 0 || static_cast<std::size_t>(aperture + nsamples) > input.size()) return false;
    const int lower = schedule.first_position;
    const int upper = lower + schedule.position_count;
    if (lower < 0 || upper > positions || upper <= lower) return false;
    if (row_reference && (schedule.position_count < 32 || helper || known_sample_variance != 0.))
        return false;
    if (robust_row_reference && !row_reference) return false;
    if (history && (helper || arrival || !clock.empty() || history->size > SoftCovarianceHistory::capacity))
        return false;
    const bool direct_reference = row_reference && !robust_row_reference;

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
        if (direct_reference) {
            // Under white noise the bin powers divided by their sum have a
            // Dirichlet(1, ..., 1) law. Conditioning on the row cancels a
            // common noise gain. Colored or contaminated bins can still bias
            // the reference. Clipping after normalization would break centering.
            double total = 0.;
            for (int p = lower; p < upper; ++p)
                total += std::norm(std::complex<double>(spectrum[fft_bin(p)]));
            if (!(total > 0.) || !std::isfinite(total)) return false;
            const double inverse_rms = std::sqrt(schedule.position_count / total);
            if (capture && schedule.position_count != positions) capture->fft_power[t].fill(0.f);
            for (int p = lower; p < upper; ++p) {
                const auto value = std::complex<double>(spectrum[fft_bin(p)]) * inverse_rms;
                observations[t][p] = static_cast<Sample>(value) * phase * correction[p];
                if (capture) capture->fft_power[t][p] = static_cast<float>(std::norm(value));
            }
            continue;
        }
        for (int p = lower; p < upper; ++p) {
            const auto value = spectrum[fft_bin(p)];
            power[p - lower] = std::norm(value);
            if (!std::isfinite(power[p - lower])) return false;
            observations[t][p] = value * phase * correction[p];
        }
        row_floor[t] = quantile(std::span(power).first(schedule.position_count), schedule.position_count / 2);
    }

    ProjectionBlock pilot_weights{};
    std::array<bool, tones> pilot_rows{};
    if (!direct_reference) {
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
    }
    if (robust_row_reference) {
        // Estimate the spectral shape and limit outlier influence before
        // centering each row. Adaptive whitening and clipping change the null
        // distribution; the white-reference variance is a nominal scale here.
        for (int t = 0; t < tones; ++t) {
            auto band = std::span(observations[t]).subspan(lower, schedule.position_count);
            double total = 0.;
            for (const auto value : band) total += std::norm(std::complex<double>(value));
            if (!(total > 0.) || !std::isfinite(total)) return false;
            const double inverse_rms = std::sqrt(schedule.position_count / total);
            if (capture && schedule.position_count != positions) {
                auto& power = capture->fft_power[t];
                std::fill(power.begin(), power.begin() + lower, 0.f);
                std::fill(power.begin() + upper, power.end(), 0.f);
            }
            for (int p = lower; p < upper; ++p) {
                const auto value = std::complex<double>(observations[t][p]) * inverse_rms;
                observations[t][p] = static_cast<Sample>(value);
                if (capture) capture->fft_power[t][p] = static_cast<float>(std::norm(value));
            }
        }
    }
    const auto coefficients = arrival ? std::span(arrival->coefficients) : std::span<Sample>{};
    const double diagonal_variance = row_reference
        ? (schedule.position_count - 1.) / (schedule.position_count + 1.) : 1.;
    const auto previous_projections = history ? std::span(history->projections).first(history->size)
        : std::span<Projection>{};
    const auto previous_positions = history ? std::span(history->positions).first(history->size)
        : std::span<SoftCovarianceHistory::WordPositions>{};
    if (!matrix_fsk::accumulate_covariance(observations, schedule.position, model,
                                         bank.energy, bank.correlated, coefficients, diagonal_variance,
                                         previous_projections, previous_positions)) return false;
    if (history) {
        static_assert(SoftCovarianceHistory::capacity <= tones);
        history->size = model.maximum_lag();
        std::copy(observations.end() - history->size, observations.end(), history->projections.begin());
        std::copy(schedule.position.end() - history->size, schedule.position.end(), history->positions.begin());
    }
    if (!clock.empty()) {
        const double first_sample_from_midpoint = static_cast<double>(input_origin) + offset - word_midpoint_sample;
        const auto corrected = std::make_unique<ProjectionBlock>();
        for (auto& hypothesis : clock) {
            if (!rephase_soft_clock(observations, *corrected, lower, upper, hypothesis.ppm,
                                   first_sample_from_midpoint) ||
                !matrix_fsk::accumulate_arrival_coefficients(*corrected, schedule.position, model,
                                                             hypothesis.arrival.coefficients))
                return false;
        }
    }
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

[[maybe_unused]] bool check_soft_row_reference() {
    constexpr int strong_bin = 56;
    constexpr double diagonal_variance = (positions - 1.) / (positions + 1.);
    const FloatPlan fft_plan(nfft);
    const matrix_fsk::CovarianceModel model(.16, 6.25, .5, .001, positions);
    const Schedule schedule(173, 0xc1ab27ULL);
    mm::Rng rng(0x2d77ab97fbc914fULL, 0);
    const auto background = noise(nsamples + 2 * pad, rng);
    const auto original_capture = std::make_unique<SoftProjectionCapture>();
    const auto scaled_capture = std::make_unique<SoftProjectionCapture>();
    for (const int offset : offsets) {
        auto original = background;
        const int aperture = pad + offset;
        for (int i = 0; i < nfft; ++i)
            original[aperture + i] += static_cast<Sample>(std::polar(8., tau * fft_bin(strong_bin) * i / nfft));
        auto scaled = original;
        for (int t = 0; t < tones; ++t) {
            const float gain = std::ldexp(1.f, (t % 7 - 3) * 8);
            for (auto& sample : std::span(scaled).subspan(aperture + t * nfft, nfft)) sample *= gain;
        }

        SoftWordBank original_scores, scaled_scores;
        if (!accumulate_soft_words(original, schedule, fft_plan, model, offset, original_scores,
                                   nullptr, 0, 0., original_capture.get(), nullptr, {}, 0., true) ||
            !accumulate_soft_words(scaled, schedule, fft_plan, model, offset, scaled_scores,
                                   nullptr, 0, 0., scaled_capture.get(), nullptr, {}, 0., true)) return false;
        if (original_capture->fft_power[0][strong_bin] < 16.f ||
            std::norm(original_capture->bins[0][strong_bin]) < 16.f) return false;
        for (int t = 0; t < tones; ++t) {
            double observed_power = 0.;
            for (int p = 0; p < positions; ++p) {
                observed_power += std::norm(std::complex<double>(original_capture->bins[t][p]));
                if (std::abs(original_capture->bins[t][p] - scaled_capture->bins[t][p]) > 2e-6)
                    return false;
            }
            if (std::abs(observed_power - positions) > 1e-4) return false;
        }
        for (int word = 0; word < words; ++word) {
            if (std::abs(original_scores.energy[word].variance - tones * diagonal_variance) > 1e-12 ||
                original_scores.correlated[word].variance != scaled_scores.correlated[word].variance)
                return false;
            for (const auto route : {SoftRoute::Energy, SoftRoute::Correlated, SoftRoute::Flat})
                if (std::abs(soft_word_score(original_scores, route, word) -
                             soft_word_score(scaled_scores, route, word)) > 2e-6) return false;
        }
    }
    constexpr int narrow_count = 32;
    constexpr int narrow_start = positions - narrow_count;
    const Schedule narrow_schedule(174, 0xc1ab27ULL, 1, narrow_start, narrow_count);
    SoftWordBank narrow_scores;
    if (!accumulate_soft_words(background, narrow_schedule, fft_plan, model, 0, narrow_scores,
                               nullptr, 0, 0., original_capture.get(), nullptr, {}, 0., true)) return false;
    for (int t = 0; t < tones; ++t) {
        double total = 0.;
        for (int p = 0; p < positions; ++p) {
            if (p < narrow_start && (original_capture->bins[t][p] != Sample{} ||
                                     original_capture->fft_power[t][p] != 0.f)) return false;
            total += std::norm(std::complex<double>(original_capture->bins[t][p]));
        }
        if (std::abs(total - narrow_count) > 1e-5) return false;
    }
    for (const auto& score : narrow_scores.energy)
        if (std::abs(score.variance - tones * (narrow_count - 1.) / (narrow_count + 1.)) > 1e-12) return false;
    const Schedule too_narrow(174, 0xc1ab27ULL, 1, narrow_start, narrow_count - 1);
    if (accumulate_soft_words(background, too_narrow, fft_plan, model, 0, narrow_scores,
                              nullptr, 0, 0., nullptr, nullptr, {}, 0., true) || narrow_scores.tone_count != tones)
        return false;
    const std::vector<Sample> zero(background.size());
    SoftWordBank zero_scores;
    return !accumulate_soft_words(zero, schedule, fft_plan, model, 0, zero_scores,
                                  nullptr, 0, 0., nullptr, nullptr, {}, 0., true) && zero_scores.tone_count == 0;
}

[[maybe_unused]] bool check_soft_covariance_history() {
    constexpr int band = 128;
    constexpr int blocks = 2;
    constexpr double variance = (band - 1.) / (band + 1.);
    const FloatPlan fft_plan(nfft);
    const matrix_fsk::CovarianceModel model(.16, 6.25, .2, .001, positions, SoftCovarianceHistory::capacity);
    const auto history = std::make_unique<SoftCovarianceHistory>();
    const auto capture = std::make_unique<SoftProjectionCapture>();
    const auto joined_projections = std::make_unique<std::array<Projection, blocks * tones>>();
    const auto joined_positions = std::make_unique<std::array<SoftCovarianceHistory::WordPositions, blocks * tones>>();
    mm::Rng rng(0xbb1094aa0d13b23ULL, 0);
    SoftWordBank streamed, tiled;
    for (int block = 0; block < blocks; ++block) {
        const Schedule schedule(77 + block, 0xc1ab27ULL, 1, 43, band);
        auto input = noise(nsamples + 2 * pad, rng);
        for (auto& sample : input) sample *= block == 0 ? 1.f : 8.f;
        if (!accumulate_soft_words(input, schedule, fft_plan, model, 0, streamed,
                                   nullptr, 0, 0., capture.get(), nullptr, {}, 0., true, history.get()) ||
            history->size != model.maximum_lag()) return false;
        const auto first_row = block * tones;
        std::copy(capture->bins.begin(), capture->bins.end(), joined_projections->begin() + first_row);
        std::copy(schedule.position.begin(), schedule.position.end(), joined_positions->begin() + first_row);
        if (!matrix_fsk::accumulate_covariance(capture->bins, schedule.position, model,
                                              tiled.energy, tiled.correlated, {}, variance)) return false;
    }
    SoftWordBank monolithic;
    if (!matrix_fsk::accumulate_covariance(*joined_projections, *joined_positions, model,
                                          monolithic.energy, monolithic.correlated, {}, variance)) return false;
    for (int word = 0; word < words; ++word) {
        const auto& streamed_energy = streamed.energy[word];
        const auto& monolithic_energy = monolithic.energy[word];
        const auto& streamed_cov = streamed.correlated[word];
        const auto& monolithic_cov = monolithic.correlated[word];
        if (streamed_energy.excess != monolithic_energy.excess || streamed_energy.variance != monolithic_energy.variance ||
            std::abs(streamed_cov.excess - monolithic_cov.excess) > 1e-9 ||
            std::abs(streamed_cov.variance - monolithic_cov.variance) > 1e-9 ||
            !(streamed_cov.variance > tiled.correlated[word].variance)) return false;
    }
    // A new word must match a fresh detector even though the old rows remain
    // allocated. Abrupt changes in the code schedule never join across it.
    history->clear();
    const Schedule next(79, 0xc1ab27ULL, 1, 43, band);
    const auto input = noise(nsamples + 2 * pad, rng);
    SoftWordBank reset, fresh;
    if (!accumulate_soft_words(input, next, fft_plan, model, 0, reset,
                               nullptr, 0, 0., nullptr, nullptr, {}, 0., true, history.get()) ||
        !accumulate_soft_words(input, next, fft_plan, model, 0, fresh,
                               nullptr, 0, 0., nullptr, nullptr, {}, 0., true)) return false;
    for (int word = 0; word < words; ++word)
        if (reset.correlated[word].excess != fresh.correlated[word].excess ||
            reset.correlated[word].variance != fresh.correlated[word].variance) return false;
    return true;
}

[[maybe_unused]] bool check_soft_robust_row_reference() {
    constexpr int band = 128, lower = 43, line = 54;
    const Schedule schedule(174, 0xc1ab27ULL, 1, lower, band);
    const FloatPlan fft_plan(nfft);
    const matrix_fsk::CovarianceModel model(.16, 6.25, .5, .001, positions);
    mm::Rng rng(0xcd77ab97fbc814fULL, 0);
    auto contaminated = noise(nsamples + 2 * pad, rng);
    for (std::size_t i = 0; i < contaminated.size(); ++i)
        contaminated[i] += static_cast<Sample>(std::polar(8., tau * fft_bin(line) * (i % nfft) / nfft));
    const auto capture = std::make_unique<SoftProjectionCapture>();
    SoftWordBank direct, robust;
    if (!accumulate_soft_words(contaminated, schedule, fft_plan, model, 0, direct,
                               nullptr, 0, 0., capture.get(), nullptr, {}, 0., true) ||
        capture->fft_power.front()[line] < .9 * band ||
        !accumulate_soft_words(contaminated, schedule, fft_plan, model, 0, robust,
                               nullptr, 0, 0., capture.get(), nullptr, {}, 0., true, nullptr, true)) return false;
    for (int t = 0; t < tones; ++t) {
        double total = 0.;
        for (int p = 0; p < positions; ++p) {
            if ((p < lower || p >= lower + band) && (capture->bins[t][p] != Sample{} ||
                                                     capture->fft_power[t][p] != 0.f)) return false;
            total += std::norm(std::complex<double>(capture->bins[t][p]));
        }
        if (std::abs(total - band) > 5e-5 || capture->fft_power[t][line] > 2.f) return false;
    }
    return true;
}

} // namespace
