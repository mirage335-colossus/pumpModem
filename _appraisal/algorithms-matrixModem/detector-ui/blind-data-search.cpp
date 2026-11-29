#include "blind-data-search.hpp"

#include "processing-telemetry.hpp"
#include "replay.hpp"
#include "search_fft.hpp"
#include "word-search.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace matrix_detector_mockup {
namespace {

using datapump::modem::detail::search_fft::FloatPlan;
using datapump::modem::detail::search_fft::fft;

constexpr std::size_t timing_step = blind_data_timing_step;
constexpr std::size_t transform_size = 2 * fft_size;
constexpr double carrier_step = double(sample_rate_hz) / transform_size;
constexpr std::size_t rows_per_tone = fft_size / timing_step;
constexpr std::size_t word_count = 1024;
constexpr float ln_two = 0.69314718055994530942f;
static_assert(fft_size == 512 && fft_size % timing_step == 0 && tone_count * fft_size == sample_count);

bool collect_native_bins(std::span<const BlindToneMap> maps, std::array<bool, fft_size>& native_bins) {
    if (maps.empty()) return false;
    for (const auto& map : maps) {
        for (const auto& row : map.bins) {
            for (auto bin : row) {
                if (bin >= native_bins.size()) return false;
                native_bins[bin] = true;
            }
        }
    }
    return true;
}

BlindPowerRow data_row_power(std::span<const IqSample, fft_size> iq, const FloatPlan& plan,
                             std::span<const std::size_t> native_data_bins) {
    std::array<IqSample, transform_size> aperture{};
    float component_peak = 0.f;
    for (const auto sample : iq) {
        component_peak = std::max({component_peak, std::abs(sample.real()), std::abs(sample.imag())});
    }
    if (component_peak == 0.f || !std::isfinite(component_peak)) return {};
    const double aperture_gain = 1. / component_peak;
    for (std::size_t i = 0; i < iq.size(); ++i) {
        aperture[i] = {static_cast<float>(iq[i].real() * aperture_gain),
                       static_cast<float>(iq[i].imag() * aperture_gain)};
    }
    fft(aperture, false, plan);

    BlindPowerRow power;
    for (std::size_t i = 0; i < aperture.size(); ++i) power.raw[i] = std::norm(aperture[i]);
    std::array<float, fft_size> floor_samples;
    for (std::size_t i = 0; i < native_data_bins.size(); ++i) {
        floor_samples[i] = power.raw[2 * native_data_bins[i]];
    }
    // Estimate the mean power of an exponential noise bin from the median on
    // the orthogonal, native FFT grid. Sparse pilot and DATA lines do not set it.
    const auto midpoint = floor_samples.begin() + native_data_bins.size() / 2;
    std::nth_element(floor_samples.begin(), midpoint, floor_samples.begin() + native_data_bins.size());
    if (!(*midpoint > 0.f)) return {};
    const double gain = double(ln_two) / *midpoint;
    for (auto& value : power.raw) value = static_cast<float>(std::min(gain * value, 1.e6));
    return power;
}

void compensate_persistent_energy(std::span<BlindPowerRow> power, std::span<const std::size_t> data_bins) {
    std::vector<float> column(power.size());
    const auto midpoint = column.begin() + column.size() / 2;
    for (auto bin : data_bins) {
        for (std::size_t row = 0; row < power.size(); ++row) column[row] = power[row].raw[bin];
        std::nth_element(column.begin(), midpoint, column.end());
        // Persistent interference and colored noise can raise many bins in
        // the same columns over time. A hopping word occupies only a small
        // fraction of any column. Never raise a low-power column's score.
        const float gain = ln_two / std::max(ln_two, *midpoint);
        for (auto& row : power) row.raw[bin] *= gain;
    }
}

void bound_row_energy(std::span<BlindPowerRow> power, std::span<const std::size_t> data_bins) {
    for (auto& row : power) {
        // Reduce the leverage of leakage from an exceptional peak. Use only
        // searched DATA bins so the out-of-band Helper cannot set the scale.
        float peak = 12.f;
        for (auto bin : data_bins) peak = std::max(peak, row.raw[bin]);
        const float gain = 12.f / peak;
        for (auto bin : data_bins) row.capped[bin] = std::min(row.raw[bin] * gain, 8.f);
    }
}

} // namespace

BlindToneBank::BlindToneBank(std::vector<BlindToneMap> maps)
    : maps_(std::move(maps)), valid_(collect_native_bins(maps_, native_bins_)) {}

std::optional<BlindDataPeak> search_blind_data(std::span<const IqSample> iq,
                                               std::span<const BlindToneMap> maps,
                                               std::size_t first, std::size_t last,
                                               double maximum_cfo_hz, ProcessingTelemetry* processing,
                                               BlindWordSearch* word_search,
                                               std::shared_ptr<const BlindToneBank> bank) {
    if (maps.empty() || maps.size() > std::numeric_limits<unsigned>::max() || iq.size() < sample_count ||
        first > last || last > iq.size() - sample_count || !std::isfinite(maximum_cfo_hz) ||
        maximum_cfo_hz < 0. || maximum_cfo_hz >= sample_rate_hz / 2.) return {};
    const auto radius = static_cast<int>(std::ceil(maximum_cfo_hz / carrier_step));
    const int highest_shift = std::min(radius, int(transform_size / 2) - 1);
    if (bank && !bank->covers(maps)) bank.reset();
    std::array<bool, fft_size> transient_bins{};
    if (bank ? !bank->valid() : !collect_native_bins(maps, transient_bins)) return {};
    const auto& native_bins = bank ? bank->native_bins() : transient_bins;
    std::array<bool, transform_size> used_bins{};
    std::vector<std::size_t> native_data_bins;
    for (std::size_t bin = 0; bin < native_bins.size(); ++bin) {
        if (!native_bins[bin]) continue;
        native_data_bins.push_back(bin);
        for (int shift = -radius; shift <= highest_shift; ++shift) {
            const auto wrapped_shift = static_cast<unsigned>(shift + int(transform_size));
            used_bins[(2 * bin + wrapped_shift) % transform_size] = true;
        }
    }
    std::vector<std::size_t> data_bins;
    for (std::size_t bin = 0; bin < used_bins.size(); ++bin) {
        if (used_bins[bin]) data_bins.push_back(bin);
    }

    const auto start_count = (last - first) / timing_step + 1;
    const auto row_count = start_count + (tone_count - 1) * rows_per_tone;
    std::vector<BlindPowerRow> power;
    {
        ProcessingAssignment assignment(processing, ProcessingStage::Transform, row_count);
        const FloatPlan plan(transform_size);
        power.resize(row_count);
        for (std::size_t row = 0; row < row_count; ++row) {
            power[row] = data_row_power(iq.subspan(first + row * timing_step).first<fft_size>(), plan, native_data_bins);
        }
        compensate_persistent_energy(power, data_bins);
        bound_row_energy(power, data_bins);
    }

    const auto task_count = start_count * maps.size() * (radius + highest_shift + 1);
    const BlindWordBatch batch{power, maps, start_count, -radius, highest_shift, std::move(bank)};
    std::vector<BlindWordMaximum> maxima(task_count);
    if (word_search) {
        if (!word_search->score(batch, maxima)) return {};
    } else {
        ProcessingAssignment assignment(processing, ProcessingStage::WordSearch, task_count * word_count);
        score_blind_words_cpu(batch, 0, maxima);
    }
    BlindDataPeak best{.score = -std::numeric_limits<double>::infinity()};
    double best_uncapped = 0.;
    std::size_t task = 0;
    for (std::size_t start = 0; start < start_count; ++start) {
        for (unsigned ordinal_index = 0; ordinal_index < maps.size(); ++ordinal_index) {
            const auto& map = maps[ordinal_index];
            for (int shift = -radius; shift <= highest_shift; ++shift) {
                const auto& maximum = maxima[task++];
                const auto wrapped_shift = static_cast<unsigned>(shift + int(transform_size));
                const double score = (maximum.capped - double(tone_count)) / std::sqrt(double(tone_count));
                if (score < best.score || (score == best.score && maximum.capped == 0.f)) continue;
                for (std::size_t chunk = 0; chunk < maximum.ties.size(); ++chunk) {
                    for (auto bits = maximum.ties[chunk]; bits; bits &= bits - 1) {
                        if (score == best.score && maximum.capped == 0.f) break;
                        const auto word = chunk * 32 + std::countr_zero(bits);
                        // Both scoring routes use this raw FP64 tie-break in
                        // the same chronological and word order.
                        double uncapped = 0.;
                        for (std::size_t tone = 0; tone < tone_count; ++tone) {
                            const auto bin = (2 * map.bins[tone][word] + wrapped_shift) % transform_size;
                            uncapped += power[start + tone * rows_per_tone].raw[bin];
                        }
                        if (score > best.score || uncapped > best_uncapped) {
                            best = {first + start * timing_step, ordinal_index, static_cast<int>(word), shift * carrier_step, score};
                            best_uncapped = uncapped;
                        }
                    }
                }
            }
        }
    }
    return std::isfinite(best.score) ? std::optional{best} : std::nullopt;
}

} // namespace matrix_detector_mockup
