#include "cover-observers.hpp"

#include "search_fft.hpp"
#include "../calc/mm_common.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <numeric>
#include <stdexcept>
#include <utility>
#include <vector>

namespace matrix_detector_mockup {
namespace {

using datapump::modem::detail::search_fft::FloatPlan;
using datapump::modem::detail::search_fft::Kernel;
using datapump::modem::detail::search_fft::fft;

constexpr std::size_t fft_size = 512;
constexpr std::size_t spectrum_size = 2048;
constexpr std::size_t slots = 64;
constexpr std::size_t exposure_samples = fft_size * slots;
constexpr double sample_rate_hz = 3200.0;
constexpr double in_band_edge_hz = 1100.0;
constexpr double out_of_band_edge_hz = 1400.0;
constexpr std::uint64_t rng_seed = 0x6d61747269782d6eULL;
constexpr double kPi = std::numbers::pi_v<double>;

void fail(std::string* error, const char* message) {
    if (error) *error = message;
}

double energy_stat(std::span<const std::complex<float>> x) {
    double energy = 0.0;
    for (const auto sample : x) energy += std::norm(sample);
    return energy / static_cast<double>(x.size());
}

std::vector<std::complex<float>> complex_noise(mm::Rng& rng, std::size_t count) {
    std::vector<std::complex<float>> out(count);
    constexpr double scale = 0.7071067811865475244; // E|n|^2 = 1.
    for (auto& sample : out) {
        sample = {static_cast<float>(scale * rng.normal()),
                  static_cast<float>(scale * rng.normal())};
    }
    return out;
}

struct ToneFeatures {
    double blind_statistic{};
    double mean_prominence_db{};
    double floor{};
    double energy{};
};

struct FrequencyBins {
    std::array<unsigned, fft_size> indexes{};
    unsigned count{};
};

FrequencyBins frequency_bins(double lower_hz, double upper_hz) {
    FrequencyBins selected;
    for (unsigned bin = 0; bin < fft_size; ++bin) {
        const int signed_bin = bin < fft_size / 2 ? static_cast<int>(bin)
                                                  : static_cast<int>(bin) - static_cast<int>(fft_size);
        const double frequency = static_cast<double>(signed_bin) * sample_rate_hz / fft_size;
        if (frequency >= lower_hz && frequency < upper_hz) selected.indexes[selected.count++] = bin;
    }
    return selected;
}

template<std::size_t N>
std::array<ToneFeatures, N> tone_features(std::span<const std::complex<float>> x, const FloatPlan& plan,
                                          const std::array<FrequencyBins, N>& bands) {
    std::array<ToneFeatures, N> features{};
    constexpr double min_power = std::numeric_limits<double>::min();
    for (std::size_t slot = 0; slot < slots; ++slot) {
        std::array<std::complex<float>, fft_size> spectrum{};
        std::copy_n(x.begin() + static_cast<std::ptrdiff_t>(slot * fft_size), fft_size, spectrum.begin());
        fft(spectrum, false, plan, {}, Kernel::automatic);
        for (std::size_t band = 0; band < N; ++band) {
            const auto& bins = bands[band];
            auto& feature = features[band];
            double sum = 0.0;
            double peak = 0.0;
            for (unsigned i = 0; i < bins.count; ++i) {
                const double power = std::norm(spectrum[bins.indexes[i]]) / fft_size;
                sum += power;
                peak = std::max(peak, power);
            }
            const double mean = sum / bins.count;
            const double floor = std::max((sum - peak) / (bins.count - 1), min_power);
            feature.blind_statistic += peak / std::max(mean, min_power);
            feature.mean_prominence_db += 10.0 * (std::log10(std::max(peak, min_power)) - std::log10(floor));
            feature.floor += floor;
            feature.energy += sum / fft_size;
        }
    }
    for (auto& feature : features) {
        feature.blind_statistic /= slots;
        feature.mean_prominence_db /= slots;
        feature.floor /= slots;
        feature.energy /= slots;
    }
    return features;
}

struct DetectionStatistics {
    double energy{};
    double tone{};
    ToneFeatures features{};
};

struct ObserverScores {
    double energy{};
    double tone{};
};

struct RadioScores {
    ObserverScores emission;
    ObserverScores activity;
};

ObserverScores score_shift(const ObserverScores& observation, const ObserverScores& center) {
    return {std::abs(observation.energy - center.energy), std::abs(observation.tone - center.tone)};
}

DetectionStatistics score(std::span<const std::complex<float>> x, const FloatPlan& plan) {
    static const std::array bands{frequency_bins(-in_band_edge_hz,
        std::nextafter(in_band_edge_hz, std::numeric_limits<double>::infinity()))};
    const auto f = tone_features(x, plan, bands).front();
    return {energy_stat(x), f.blind_statistic, f};
}

std::vector<std::complex<float>> add_signal(std::span<const std::complex<float>> source,
                                            std::span<const std::complex<float>> noise,
                                            double block_e_over_n0_db) {
    const double target_energy = std::pow(10.0, block_e_over_n0_db / 10.0);
    const double source_energy = std::accumulate(source.begin(), source.end(), 0.0,
        [](double sum, const std::complex<float> sample) { return sum + std::norm(sample); });
    if (!(source_energy > 0.0) || !std::isfinite(source_energy))
        throw std::runtime_error("observer source has zero or non-finite energy");
    const float gain = static_cast<float>(std::sqrt(target_energy / source_energy));
    std::vector<std::complex<float>> received(noise.size());
    for (std::size_t i = 0; i < received.size(); ++i) received[i] = noise[i] + gain * source[i];
    return received;
}

CoverSpectrum spectrum_measure(std::span<const std::complex<float>> x, const FloatPlan& plan) {
    constexpr std::size_t hop = spectrum_size / 2;
    constexpr double window_power = 768.0; // periodic Hann, sum(w^2) for N=2048.
    std::array<double, spectrum_size> window{};
    for (std::size_t i = 0; i < spectrum_size; ++i)
        window[i] = 0.5 - 0.5 * std::cos(2.0 * kPi * i / spectrum_size);

    std::vector<double> average_power(spectrum_size, 0.0);
    unsigned frame_count = 0;
    // Centered zero-padded frames include the waveform's start and end.
    for (std::ptrdiff_t start = -static_cast<std::ptrdiff_t>(spectrum_size / 2);
         start < static_cast<std::ptrdiff_t>(x.size()); start += static_cast<std::ptrdiff_t>(hop)) {
        std::array<std::complex<float>, spectrum_size> transformed{};
        for (std::size_t i = 0; i < spectrum_size; ++i) {
            const std::ptrdiff_t sample = start + static_cast<std::ptrdiff_t>(i);
            if (sample >= 0 && sample < static_cast<std::ptrdiff_t>(x.size()))
                transformed[i] = x[static_cast<std::size_t>(sample)] * static_cast<float>(window[i]);
        }
        fft(transformed, false, plan, {}, Kernel::automatic);
        for (std::size_t bin = 0; bin < spectrum_size; ++bin)
            average_power[bin] += std::norm(transformed[bin]) / window_power;
        ++frame_count;
    }
    for (double& power : average_power) power /= frame_count;

    struct FrequencyPower { double hz; double power; };
    std::vector<FrequencyPower> sorted;
    sorted.reserve(spectrum_size);
    double total_power = 0.0;
    double in_band_sum = 0.0;
    std::size_t in_band_count = 0;
    double peak_oob = 0.0;
    for (std::size_t bin = 0; bin < spectrum_size; ++bin) {
        const int signed_bin = bin <= spectrum_size / 2 ? static_cast<int>(bin)
            : static_cast<int>(bin) - static_cast<int>(spectrum_size);
        const double hz = static_cast<double>(signed_bin) * sample_rate_hz / spectrum_size;
        const double power = average_power[bin];
        sorted.push_back({hz, power});
        total_power += power;
        if (std::abs(hz) <= in_band_edge_hz) {
            in_band_sum += power;
            ++in_band_count;
        }
        if (std::abs(hz) > out_of_band_edge_hz) peak_oob = std::max(peak_oob, power);
    }
    if (!(total_power > 0.0) || in_band_count == 0 || !(in_band_sum > 0.0))
        return {std::numeric_limits<double>::quiet_NaN(),
                std::numeric_limits<double>::quiet_NaN(), false};

    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.hz < b.hz; });
    const double lower_target = total_power * 0.005;
    const double upper_target = total_power * 0.995;
    double cumulative = 0.0;
    double lower = sorted.front().hz;
    double upper = sorted.back().hz;
    bool got_lower = false;
    for (const auto& value : sorted) {
        cumulative += value.power;
        if (!got_lower && cumulative >= lower_target) {
            lower = value.hz;
            got_lower = true;
        }
        if (cumulative >= upper_target) {
            upper = value.hz;
            break;
        }
    }
    const double occupied = upper - lower;
    const double oob_db = 10.0 * std::log10(std::max(peak_oob, std::numeric_limits<double>::min()) /
                                             (in_band_sum / in_band_count));
    return {occupied, oob_db, occupied <= 2800.0 && oob_db <= -26.0};
}

bool valid_observer_inputs(std::size_t a, std::size_t b, double block_e_over_n0_db,
                           std::string* error) {
    if (a != b) {
        fail(error, "paired observer waveforms must have equal sample counts");
        return false;
    }
    if (a < exposure_samples || a > 2 * exposure_samples) {
        fail(error, "observer waveforms must contain 10.24 to 20.48 seconds at 3200 Hz");
        return false;
    }
    if (a % fft_size != 0) {
        fail(error, "observer waveform length must be an integer number of 160 ms slots");
        return false;
    }
    if (!std::isfinite(block_e_over_n0_db) || block_e_over_n0_db < -80.0 || block_e_over_n0_db > 80.0) {
        fail(error, "configured block E/N0 must be finite and within -80 to 80 dB");
        return false;
    }
    return true;
}

} // namespace

bool measure_cover_observers(std::span<const std::complex<float>> reference,
                             std::span<const std::complex<float>> cover_combined,
                             double configured_block_e_over_n0_db,
                             CoverObservers& result,
                             std::string* error) {
    try {
        if (!valid_observer_inputs(reference.size(), cover_combined.size(), configured_block_e_over_n0_db, error))
            return false;
        const auto reference_exposure = reference.first(exposure_samples);
        const auto cover_exposure = cover_combined.first(exposure_samples);
        const FloatPlan tone_plan(fft_size);
        const FloatPlan spectrum_plan(spectrum_size);

        CoverObservers output;
        output.configured_block_e_over_n0_db = configured_block_e_over_n0_db;
        output.reference_spectrum = spectrum_measure(reference, spectrum_plan);
        output.covered_spectrum = spectrum_measure(cover_combined, spectrum_plan);
        output.energy_threshold = 0.0;
        output.tone_threshold = 0.0;

        std::array<double, 127> calibration_energy{};
        std::array<double, 127> calibration_tone{};
        for (unsigned i = 0; i < calibration_energy.size(); ++i) {
            mm::Rng rng(rng_seed, 0x43414c0000000000ULL + i);
            const auto quiet = complex_noise(rng, exposure_samples);
            const auto stats = score(quiet, tone_plan);
            calibration_energy[i] = stats.energy;
            calibration_tone[i] = stats.tone;
        }
        output.energy_threshold = *std::max_element(calibration_energy.begin(), calibration_energy.end());
        output.tone_threshold = *std::max_element(calibration_tone.begin(), calibration_tone.end());

        for (unsigned i = 0; i < 128; ++i) {
            mm::Rng rng(rng_seed, 0x484f4c4400000000ULL + i);
            const auto quiet = complex_noise(rng, exposure_samples);
            const auto stats = score(quiet, tone_plan);
            output.energy_null_hits += stats.energy > output.energy_threshold;
            output.tone_null_hits += stats.tone > output.tone_threshold;
        }

        auto active_point = [&](double level_db, std::uint64_t salt) {
            CoverObserverPoint point;
            point.block_e_over_n0_db = level_db;
            point.trials = 32;
            double floor_change_db = 0.0;
            double ref_prominence_db = 0.0;
            double cover_prominence_db = 0.0;
            for (unsigned i = 0; i < point.trials; ++i) {
                mm::Rng rng(rng_seed, salt + i);
                const auto noise = complex_noise(rng, exposure_samples);
                const auto received_ref = add_signal(reference_exposure, noise, level_db);
                const auto received_cover = add_signal(cover_exposure, noise, level_db);
                const auto stats_ref = score(received_ref, tone_plan);
                const auto stats_cover = score(received_cover, tone_plan);
                point.energy_reference_hits += stats_ref.energy > output.energy_threshold;
                point.energy_cover_hits += stats_cover.energy > output.energy_threshold;
                point.tone_reference_hits += stats_ref.tone > output.tone_threshold;
                point.tone_cover_hits += stats_cover.tone > output.tone_threshold;
                floor_change_db += 10.0 * std::log10(stats_cover.features.floor / stats_ref.features.floor);
                ref_prominence_db += stats_ref.features.mean_prominence_db;
                cover_prominence_db += stats_cover.features.mean_prominence_db;
            }
            point.mean_floor_rise_db = floor_change_db / point.trials;
            point.tone_prominence_reference_db = ref_prominence_db / point.trials;
            point.tone_prominence_cover_db = cover_prominence_db / point.trials;
            return point;
        };
        output.configured = active_point(configured_block_e_over_n0_db, 0x4143540000000000ULL);
        output.strong = active_point(62.0, 0x5354520000000000ULL);
        output.method =
            "Deterministic complex AWGN; unit mean complex noise power; independent 127-stream "
            "maximum-statistic calibration and 128-stream quiet holdout; 32 paired active trials "
            "per level; energy statistic is whole-band mean power; blind tone statistic is mean "
            "per-slot in-band FFT peak/mean over 64 nominal 160 ms slots. Displayed tone visibility "
            "is mean per-slot dB ratio of the strongest in-band bin to mean power of other bins. "
            "Waveforms are separately "
            "normalized to equal requested integrated E/N0 for each comparison. This laboratory "
            "model has no key search, receiver nuisance uncertainty, human-perception model, "
            "channel, audio path, or field observer. Welch uses full spans, Hann N=2048, 50% "
            "overlap, centered zero padding at both boundaries, equal-tail 99% width, and a "
            "single-bin OOB comparison outside +/-1400 Hz versus mean bins inside +/-1100 Hz. "
            "The 2800 Hz / -26 dB flag is only this configured baseband diagnostic.";
        result = std::move(output);
        if (error) error->clear();
        return true;
    } catch (const std::exception& exception) {
        fail(error, exception.what());
        return false;
    }
}

bool measure_radio_observers(std::span<const std::complex<float>> beacon_background,
                             std::span<const std::complex<float>> with_fsk,
                             bool sends_fsk, double fsk_reference_mw, double block_e_over_n0_db,
                             double fsk_lower_baseband_hz, double fsk_upper_baseband_hz,
                             RadioObservers& result, std::string* error) {
    try {
        if (!valid_observer_inputs(beacon_background.size(), with_fsk.size(), block_e_over_n0_db, error))
            return false;
        if (!std::isfinite(fsk_reference_mw) || fsk_reference_mw <= 0.0) {
            fail(error, "observer FSK reference power must be finite and positive");
            return false;
        }
        constexpr double nyquist_hz = sample_rate_hz / 2.0;
        const auto activity_bins = frequency_bins(fsk_lower_baseband_hz, fsk_upper_baseband_hz);
        if (!(fsk_lower_baseband_hz >= -nyquist_hz && fsk_upper_baseband_hz <= nyquist_hz) || activity_bins.count < 2) {
            fail(error, "observer FSK band must be within the sampled baseband and include at least two bins");
            return false;
        }

        using Sample = std::complex<float>;
        const double gain = std::sqrt(std::pow(10.0, block_e_over_n0_db / 10.0) / exposure_samples)
                          / std::sqrt(fsk_reference_mw);
        // Leave room for coherent summation into one FFT bin and its float norm.
        const double max_amplitude = std::sqrt(std::numeric_limits<float>::max()) / (2.0 * fft_size);
        const auto receive = [gain, max_amplitude](std::span<const Sample> source) {
            std::vector<Sample> received;
            received.reserve(exposure_samples);
            for (const auto sample : source) {
                const auto value = gain * std::complex<double>(sample);
                if (!(std::abs(value) <= max_amplitude))
                    throw std::runtime_error("radio observer samples exceed the floating-point measurement range");
                if (received.size() < exposure_samples) received.push_back(static_cast<Sample>(value));
            }
            return received;
        };
        const auto received_beacon = receive(beacon_background);
        const auto received_with_fsk = receive(with_fsk);
        const FloatPlan tone_plan(fft_size);
        const FloatPlan spectrum_plan(spectrum_size);
        const std::array bands{frequency_bins(-nyquist_hz, nyquist_hz), activity_bins};
        std::vector<Sample> observed(exposure_samples);
        const auto score_radio = [&](std::span<const Sample> input) {
            const auto features = tone_features(input, tone_plan, bands);
            return RadioScores{{features[0].energy, features[0].blind_statistic},
                               {features[1].energy, features[1].blind_statistic}};
        };
        const auto superposed_score = [&](const std::vector<Sample>& signal, const std::vector<Sample>& noise) {
            for (std::size_t n = 0; n < exposure_samples; ++n) observed[n] = signal[n] + noise[n];
            return score_radio(observed);
        };

        RadioObservers output;
        output.fsk_block_e_over_n0_db = block_e_over_n0_db;
        output.observer_exposure_samples = exposure_samples;
        const auto emitted = sends_fsk ? with_fsk : beacon_background;
        // The Welch outputs are ratios and energy quantiles. Scaling the peak
        // to one first preserves both and covers even a very small emission.
        double emitted_peak = 0.0;
        for (const auto sample : emitted) emitted_peak = std::max(emitted_peak, std::abs(std::complex<double>(sample)));
        std::vector<Sample> spectrum_input(emitted.size());
        if (emitted_peak > 0.0) {
            for (std::size_t n = 0; n < emitted.size(); ++n)
                spectrum_input[n] = static_cast<Sample>(std::complex<double>(emitted[n]) / emitted_peak);
        }
        output.emitted_spectrum = spectrum_measure(spectrum_input, spectrum_plan);

        // An observer can test how much the features change in either direction
        // when there is already a carrier or shaped cover. Train the center
        // independently so the maximum-calibration rank retains its meaning.
        ObserverScores activity_center;
        constexpr unsigned center_trials = 16;
        for (unsigned i = 0; i < center_trials; ++i) {
            mm::Rng rng(rng_seed, 0x52414443454e0000ULL + i);
            const auto baseline = superposed_score(received_beacon, complex_noise(rng, exposure_samples)).activity;
            activity_center.energy += baseline.energy / center_trials;
            activity_center.tone += baseline.tone / center_trials;
        }

        ObserverScores emission_threshold;
        ObserverScores activity_threshold;
        constexpr unsigned calibration_trials = 127;
        for (unsigned i = 0; i < calibration_trials; ++i) {
            mm::Rng rng(rng_seed, 0x52414443414c0000ULL + i);
            const auto noise = complex_noise(rng, exposure_samples);
            const auto quiet = score_radio(noise).emission;
            const auto activity = score_shift(superposed_score(received_beacon, noise).activity, activity_center);
            emission_threshold.energy = std::max(emission_threshold.energy, quiet.energy);
            emission_threshold.tone = std::max(emission_threshold.tone, quiet.tone);
            activity_threshold.energy = std::max(activity_threshold.energy, activity.energy);
            activity_threshold.tone = std::max(activity_threshold.tone, activity.tone);
        }

        constexpr unsigned null_trials = 128;
        constexpr unsigned active_trials = 32;
        for (auto* contrast : {&output.emission, &output.fsk_activity}) {
            contrast->calibration_streams = calibration_trials;
            contrast->null_trials = null_trials;
            contrast->active_trials = active_trials;
        }
        for (unsigned i = 0; i < null_trials; ++i) {
            mm::Rng rng(rng_seed, 0x5241445445530000ULL + i);
            const auto noise = complex_noise(rng, exposure_samples);
            const auto quiet = score_radio(noise).emission;
            const auto baseline = superposed_score(received_beacon, noise);
            const auto baseline_shift = score_shift(baseline.activity, activity_center);
            output.emission.energy_null_hits += quiet.energy > emission_threshold.energy;
            output.emission.tone_null_hits += quiet.tone > emission_threshold.tone;
            output.fsk_activity.energy_null_hits += baseline_shift.energy > activity_threshold.energy;
            output.fsk_activity.tone_null_hits += baseline_shift.tone > activity_threshold.tone;
            if (i < active_trials) {
                const auto fsk = superposed_score(received_with_fsk, noise);
                const auto& active_emission = sends_fsk ? fsk.emission : baseline.emission;
                const auto activity_shift = score_shift(fsk.activity, activity_center);
                output.emission.energy_active_hits += active_emission.energy > emission_threshold.energy;
                output.emission.tone_active_hits += active_emission.tone > emission_threshold.tone;
                output.fsk_activity.energy_active_hits += activity_shift.energy > activity_threshold.energy;
                output.fsk_activity.tone_active_hits += activity_shift.tone > activity_threshold.tone;
            }
        }
        output.method =
            "Direct complex AWGN with one FSK-referenced gain shared by the complete waveforms. "
            "Observers use the first 10.24 seconds and the known nominal slot grid. Both statistics "
            "use the complete sampled band for emission and the resolved FSK bins for activity. "
            "They measure energy and mean per-slot peak/mean. Emission tests upper-tail values "
            "against quiet. FSK activity tests two-sided deviations from a fixed beacon/cover "
            "background whose score center uses 16 independent draws. Each "
            "threshold is a maximum from 127 calibration draws. The first 32 of 128 independent "
            "null holdouts share their ambient noise draws with the corresponding active trials. "
            "Active trials repeat the same sampled transmit waveforms. Welch diagnostics use "
            "the complete selected emission and the experiment's baseband spectrum definition.";
        result = std::move(output);
        if (error) error->clear();
        return true;
    } catch (const std::exception& exception) {
        fail(error, exception.what());
        return false;
    }
}

} // namespace matrix_detector_mockup
