// Self-contained HF sample-domain research driver using the native modem FFT.
#include "../calc/mm_common.hpp"
#include "../detector-ui/replay.hpp"
#ifdef MATRIX_DETECTOR_MOCKUP
#include "../detector-ui/blind-data-search.hpp"
#include "../detector-ui/blind-reception.hpp"
#include "../detector-ui/word-search.hpp"
#include "../detector-ui/blind-source.hpp"
#include "../detector-ui/processing-telemetry.hpp"
#include "../detector-ui/diffuse-channel.hpp"
#include "../detector-ui/helper-beacon.hpp"
#include "../detector-ui/noise-cover.hpp"
#endif
#include "../../../src/channel_spread.hpp"
#include "search_fft.hpp"
#include <array>
#include <bit>
#include <complex>
#include <chrono>
#include <optional>
#include <iomanip>
#include <limits>
#include <iostream>
#include <numeric>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <thread>

#ifdef _WIN32
#include <cstdio>
#include <fcntl.h>
#include <io.h>
#endif

namespace {
using Sample = std::complex<float>;
using datapump::modem::detail::search_fft::FloatPlan;
using datapump::modem::detail::search_fft::fft;

constexpr int nfft = 512, positions = 352, tones = 64, symbols = 32, words = 1024;
constexpr int nsamples = nfft * tones, pad = 64, delay = 8, nfixtures = 8;
constexpr int first = (nfft - positions) / 2;
constexpr std::array offsets = {-64, 0, 64};
constexpr double tau = 2 * mm::kPi;
constexpr std::array<Sample, 4> inverse_quarter_turn = {{{1, 0}, {0, -1}, {-1, 0}, {0, 1}}};

template <class T>
void shuffle(std::span<T> items, mm::Rng& rng) {
    for (size_t n = items.size(); n > 1; --n) {
        // Unbiased bounded draw from the reproducible fixture stream.
        const auto reject = (uint64_t{0} - n) % n;
        uint64_t x;
        do { x = rng.next(); } while (x < reject);
        std::swap(items[n - 1], items[x % n]);
    }
}

struct Schedule {
    std::array<std::array<uint16_t, words>, tones> position{};
    std::array<int, tones> quarter_phase{};
    std::array<int, tones> symbol_order{};
    int first_position{}, position_count{};
    explicit Schedule(uint64_t ordinal, uint64_t key, int held_cells = 1,
                      int start_position = 0, int available_positions = positions)
        : first_position(start_position), position_count(available_positions) {
        mm::Rng rng(key, ordinal);
        const unsigned label_mask = std::min(available_positions - 1, 255);
        std::array<std::array<uint8_t, words>, symbols> values{};
        for (auto& table : values) {
            unsigned mask = rng.next() & 255;
            std::array<unsigned, 8> rows{};
            for (auto& row : rows) row = rng.next() % words;
            for (unsigned m = 0; m < words; ++m) {
                unsigned v = mask;
                for (int i = 0; i < 8; ++i) v ^= (std::popcount(rows[i] & m) % 2) << i;
                table[m] = static_cast<uint8_t>(v & label_mask);
            }
        }
        const int active_tones = tones / held_cells;
        for (int t = 0; t < active_tones; ++t) symbol_order[t] = t % symbols;
        shuffle<int>(std::span(symbol_order).first(active_tones), rng);
        for (int t = 0; t < active_tones; ++t) {
            std::array<int, positions> map{};
            std::iota(map.begin(), map.end(), first_position);
            shuffle<int>(std::span(map).first(available_positions), rng);
            const int start = t * held_cells;
            quarter_phase[start] = rng.next() % 4;
            for (int m = 0; m < words; ++m) position[start][m] = map[values[symbol_order[t]][m]];
            for (int j = 1; j < held_cells; ++j) {
                quarter_phase[start + j] = quarter_phase[start];
                position[start + j] = position[start];
            }
        }
    }
};

std::vector<Sample> noise(size_t count, mm::Rng& rng) {
    std::vector<Sample> samples(count);
    for (auto& v : samples) {
        double radius = std::sqrt(rng.exp1());
        v = static_cast<Sample>(std::polar(radius, tau * rng.uniform()));
    }
    return samples;
}

int fft_bin(int position) {
    // Shift positions to signed baseband around zero.
    return (position + first + nfft / 2) % nfft;
}

void transmit(std::span<Sample> samples, int start, const Schedule& schedule, int word,
              double db_energy, bool two_ray, double phase, double echo_phase, double echo_bins = 2.,
              double carrier_cycles = 0., mm::Rng* phase_resets = nullptr) {
    const double amplitude = std::sqrt(mm::undb(db_energy) / (nsamples * (two_ray ? 2 : 1)));
    const auto doppler = std::polar(1., tau * echo_bins / nfft);
    auto echo = std::polar(1., echo_phase);
    for (int t = 0; t < tones; ++t) {
        double initial = phase + tau * schedule.quarter_phase[t] / 4;
        if (carrier_cycles != 0.) initial += tau * carrier_cycles * t / tones;
        if (phase_resets) initial += tau * phase_resets->uniform();
        auto v = std::polar(amplitude, initial);
        double angular = tau * fft_bin(schedule.position[t][word]) / nfft;
        auto rotation = std::polar(1., angular + tau * carrier_cycles / nsamples);
        for (int j = 0; j < nfft; ++j) {
            int n = start + t * nfft + j;
            samples[n] += static_cast<Sample>(v);
            if (two_ray) {
                samples[n + delay] += static_cast<Sample>(v * echo);
                echo *= doppler;
            }
            v *= rotation;
        }
    }
}

bool transmit_fractional(std::span<Sample> samples, double start, const Schedule& schedule, int word,
                         double db_energy, bool two_ray, double phase, double echo_phase,
                         double carrier_cycles, mm::Rng* phase_resets = nullptr) {
    const double end = start + nsamples;
    const int last = int(std::ceil(end)) - 1 + (two_ray ? delay : 0);
    if (start < 0. || last >= int(samples.size())) return false;
    const double amplitude = std::sqrt(mm::undb(db_energy) / (nsamples * (two_ray ? 2 : 1)));
    for (int t = 0; t < tones; ++t) {
        const double boundary = start + t * nfft;
        double initial = phase + tau * schedule.quarter_phase[t] / 4
            + tau * carrier_cycles * t / tones;
        if (phase_resets) initial += tau * phase_resets->uniform();
        const double hz = double(schedule.position[t][word] - 176) / nfft;
        for (int n = int(std::floor(boundary)); n < int(std::ceil(boundary + nfft)); ++n) {
            if (n < boundary || n >= boundary + nfft) continue;
            const double rel = n - boundary;
            const double carrier = carrier_cycles * rel / nsamples;
            const Sample direct = static_cast<Sample>(std::polar(amplitude,
                initial + tau * (hz * rel + carrier)));
            samples[n] += direct;
            if (two_ray) {
                const Sample echo = direct * static_cast<Sample>(std::polar(1., echo_phase
                    + tau * 2. * (n - start) / nfft));
                samples[n + delay] += echo;
            }
        }
    }
    return true;
}

float quantile(std::span<float> scratch, size_t rank) {
    std::nth_element(scratch.begin(), scratch.begin() + rank, scratch.end());
    return scratch[rank];
}

std::vector<Sample> sample_codes(std::span<const Sample> samples,
                                 std::vector<std::uint8_t>* erased = nullptr,
                                 double* quantizer_step = nullptr) {
    std::vector<float> power;
    if (samples.size() != nsamples + 2 * pad) return {};
    for (size_t i = 0; i < samples.size(); i += 16) {
        float value = std::norm(samples[i]);
        if (std::isfinite(value)) power.push_back(value);
    }
    if (power.empty()) return {};
    double sigma = std::sqrt(quantile(power, power.size() / 4) / (-2 * std::log(.75)));
    if (quantizer_step) *quantizer_step = .45 * sigma;
    std::vector<Sample> codes(samples.size());
    if (erased) erased->assign(samples.size(), 0);
    if (!(sigma > 0)) return {};
    bool observed = false;
    for (size_t i = 0; i < samples.size(); ++i) {
        float re = std::round(samples[i].real() / (.45 * sigma));
        float im = std::round(samples[i].imag() / (.45 * sigma));
        if (std::isfinite(re) && std::isfinite(im) && std::max(std::abs(re), std::abs(im)) <= 7) {
            codes[i] = {re, im};
            observed |= i >= pad && i < pad + nsamples;
        } else if (erased) (*erased)[i] = 1;
    }
    return observed ? std::move(codes) : std::vector<Sample>{};
}

struct Best {
    double score = -INFINITY;
    int word = -1;
    int coarse_time{};
    int fine_time{};
    double cycles{};
    unsigned width{};
    unsigned aperture_width{};
};

struct BankResult {
    Best original, expanded, coherent;
};

using Projection = std::array<Sample, positions>;
using ProjectionBlock = std::array<Projection, tones>;
using WordRow = std::array<Sample, words>;

// The order and tie break are shared by all families. Scores need only be
// comparable within this particular calibrated search, not Gaussian.
template <class T>
Best standardized_best(const std::array<T, words>& scores) {
    double mean = std::accumulate(scores.begin(), scores.end(), 0.) / words;
    double ss = 0.;
    for (auto s : scores) ss += (s - mean) * (s - mean);
    auto winner = std::max_element(scores.begin(), scores.end());
    double z = ss > 0 ? (*winner - mean) / std::sqrt(ss / words) : 0.;
    return {z, int(winner - scores.begin())};
}

struct CoherentTelemetry {
    std::array<matrix_detector_mockup::Complex, tones> raw{};
    std::array<matrix_detector_mockup::Complex, tones> corrected{};
    std::array<matrix_detector_mockup::Complex, tones> window_sum{};
};

struct ReplayTelemetry {
    matrix_detector_mockup::Snapshot* snapshot{};
    CoherentTelemetry coherent{};
    std::vector<std::uint8_t> erased;
    std::array<float, matrix_detector_mockup::grid_size>* receiver_power_above_noise_db{};
    double noise_bin_power{};
};

#ifdef MATRIX_DETECTOR_MOCKUP
void fill_tx_monitor_power(std::span<const Sample> noise, std::span<const Sample> emitted,
                           const Schedule* schedule, int word, const FloatPlan& plan,
                           double noise_variance,
                           std::array<float, matrix_detector_mockup::grid_size>& output) {
    std::array<Sample, nfft> aperture{};
    const double noise_gain = std::sqrt(noise_variance);
    const double noise_bin_power = nfft * noise_variance;
    for (int tone = 0; tone < tones; ++tone) {
        const int start = pad + tone * nfft;
        std::copy_n(noise.begin() + start, nfft, aperture.begin());
        fft(aperture, false, plan);
        // A nominal rectangular tone has one exact DFT bin. Form the noisy
        // monitor with that coefficient and the same seeded receiver noise so
        // full-scale float roundoff cannot bury a small configured floor.
        const int mark = schedule ? schedule->position[tone][word] : -1;
        const auto carrier = double(nfft) * std::complex<double>(emitted[start]);
        for (int position = 0; position < positions; ++position) {
            auto value = noise_gain * std::complex<double>(aperture[fft_bin(position)]);
            if (position == mark) value += carrier;
            output[tone * positions + position] = static_cast<float>(
                10. * std::log10(std::max(std::norm(value), std::numeric_limits<double>::min()) / noise_bin_power));
        }
    }
}
#endif

void coherent_search(const ProjectionBlock& bins, const Schedule& schedule,
                     int coarse_time, int fine_time, Best& best,
                     CoherentTelemetry* telemetry = nullptr) {
    std::array<Sample, positions> timing;
    for (int p = 0; p < positions; ++p)
        timing[p] = static_cast<Sample>(std::polar(1., tau * fft_bin(p) * (fine_time - coarse_time) / nfft));
    std::vector<WordRow> gathered(tones), tree(tones);
    for (int t = 0; t < tones; ++t) {
        Projection corrected{};
        for (int p = 0; p < positions; ++p)
            corrected[p] = bins[t][p] * timing[p] * inverse_quarter_turn[schedule.quarter_phase[t]];
        for (int m = 0; m < words; ++m) gathered[t][m] = corrected[schedule.position[t][m]];
    }
    for (double cycles : {-.5, 0., .5}) {
        for (int t = 0; t < tones; ++t) {
            auto rot = static_cast<Sample>(std::polar(1., -tau * cycles * (t + .5) / tones));
            for (int m = 0; m < words; ++m) tree[t][m] = gathered[t][m] * rot;
        }
        for (int width = 2; width <= tones; width *= 2) {
            std::array<float, words> sums{};
            for (int t = 0; t < tones; t += width) {
                auto& left = tree[t];
                const auto& right = tree[t + width / 2];
                for (int m = 0; m < words; ++m) {
                    left[m] += right[m];
                    sums[m] += std::norm(left[m]);
                }
            }
            auto winner = standardized_best(sums);
            if (winner.score > best.score) {
                best = {winner.score, winner.word, coarse_time, fine_time, cycles,
                        static_cast<unsigned>(width)};
                if (telemetry) {
                    for (int t = 0; t < tones; ++t) {
                        const int position = schedule.position[t][winner.word];
                        const Sample value = bins[t][position];
                        const Sample phase_corrected = value * timing[position]
                            * inverse_quarter_turn[schedule.quarter_phase[t]];
                        const Sample frequency_corrected = phase_corrected * static_cast<Sample>(
                            std::polar(1., -tau * cycles * (t + .5) / tones));
                        telemetry->raw[t] = {value.real(), value.imag()};
                        telemetry->corrected[t] = {frequency_corrected.real(), frequency_corrected.imag()};
                    }
                    for (int start = 0; start < tones; start += width) {
                        const Sample sum = tree[start][winner.word];
                        const int end = std::min(tones, start + int(width));
                        for (int t = start; t < end; ++t)
                            telemetry->window_sum[t] = {sum.real(), sum.imag()};
                    }
                }
            }
        }
    }
}

#include "timing_trial.hpp"

template <int held_cells, size_t rows, size_t bins>
void score_energy(std::array<std::array<float, bins>, rows>& energy, const Schedule& schedule,
                  bool include_pairs, BankResult& result,
                  std::array<std::uint8_t, tones * positions>* saved_one_bin = nullptr,
                  std::array<std::uint8_t, tones * positions>* saved_five_bin = nullptr) {
    constexpr int radius = 2 * held_cells;
    static_assert(rows * held_cells == tones);
    static_assert(bins == (positions - 1) * held_cells + 2 * radius + 1);
    const int routes = include_pairs ? 4 : 2;
    for (int p = 0; p < int(bins); ++p) {
        std::array<float, rows> column{};
        for (int t = 0; t < int(rows); ++t) column[t] = energy[t][p];
        float median = quantile(column, rows / 2);
        for (auto& row : energy) row[p] = median > 0 ? row[p] / median : 0;
    }
    std::array<std::array<int, words>, 4> sums{};
    for (int t = 0; t < int(rows); ++t) {
        const auto& row = energy[t];
        auto scratch = row;
        float median = quantile(scratch, bins / 2);
        float scale = median > 0 ? float(std::log(2.) / median * 15. / 6.) : 0;
        std::array<std::array<int, positions>, 4> evidence{};
        const auto code = [scale](float value) {
            return std::clamp(int(std::round(value * scale)), 0, 15);
        };
        for (int p = 0; p < positions; ++p) {
            const int i = p * held_cells;
            float smear = std::accumulate(row.begin() + i, row.begin() + i + 2 * radius + 1, 0.f) / (2 * radius + 1);
            evidence[0][p] = code(row[i + radius]);
            evidence[1][p] = code(smear);
            if (include_pairs) {
                evidence[2][p] = code((row[i + radius] + row[i + 2 * radius]) * .5f);
                evidence[3][p] = code((row[i + radius] + row[i]) * .5f);
            }
            if (saved_one_bin)
                (*saved_one_bin)[t * positions + p] = static_cast<std::uint8_t>(evidence[0][p]);
            if (saved_five_bin)
                (*saved_five_bin)[t * positions + p] = static_cast<std::uint8_t>(evidence[1][p]);
        }
        for (int h = 0; h < routes; ++h)
            for (int m = 0; m < words; ++m)
                sums[h][m] += evidence[h][schedule.position[t * held_cells][m]];
    }
    for (int h = 0; h < routes; ++h) {
        const auto& scores = sums[h];
        Best candidate = standardized_best(scores);
        candidate.aperture_width = h == 0 ? 1U : 5U;
        if (h < 2 && candidate.score > result.original.score) result.original = candidate;
        if (candidate.score > result.expanded.score) result.expanded = candidate;
    }
}

// Retain the half-spaced bins of the two-cell transform for the broad aperture.
void held_energy(std::span<const Sample> codes, const Schedule& schedule, const FloatPlan& held_plan,
                 int offset, BankResult& result) {
    constexpr int length = 2 * nfft, bins = 2 * (positions - 1) + 9;
    std::array<std::array<float, bins>, tones / 2> energy{};
    std::array<Sample, length> spectrum{};
    for (int t = 0; t < tones / 2; ++t) {
        std::copy_n(codes.begin() + pad + offset + t * length, length, spectrum.begin());
        fft(spectrum, false, held_plan);
        for (int p = 0; p < bins; ++p)
            energy[t][p] = std::norm(spectrum[(2 * fft_bin(0) - 4 + p) % length]);
    }
    score_energy<2>(energy, schedule, false, result);
}

struct RidgeRow {
    int signed_bin{};
    double peak_over_median = -INFINITY;
};
using Ridge = std::array<RidgeRow, tones>;
constexpr int ridge_edge = 230;
using RidgeEnergyRow = std::array<uint8_t, 2 * ridge_edge + 1>;
using RidgeEnergy = std::array<RidgeEnergyRow, tones>;

// Both observers use the same unnormalized, nominal-time FFT. The waterfall
// covers the union of the two guarded orientation banks. The wider ridge
// extractor also includes positions reached by the trial's affine frequency faults.
void observe_row(const std::array<Sample, nfft>& spectrum, double* waterfall_sum, RidgeRow* ridge,
                 RidgeEnergyRow* evidence = nullptr) {
    constexpr int waterfall_edge = positions / 2 + 2;
    const int edge = (ridge || evidence) ? ridge_edge : waterfall_edge;
    std::array<float, 2 * ridge_edge + 1> power;
    std::array<float, 2 * ridge_edge + 1> frequency_order;
    float waterfall_peak = 0.f, ridge_peak = -1.f;
    int peak_bin = 0;
    for (int k = -edge; k <= edge; ++k) {
        float value = std::norm(spectrum[(nfft + k) % nfft]);
        power[k + edge] = value;
        if (waterfall_sum && std::abs(k) <= waterfall_edge)
            waterfall_peak = std::max(waterfall_peak, value);
        if (ridge && value > ridge_peak) {
            ridge_peak = value;
            peak_bin = k;
        }
    }
    if (evidence) frequency_order = power;
    if (waterfall_sum) {
        auto inner = std::span(power).subspan(edge - waterfall_edge, 2 * waterfall_edge + 1);
        float median = quantile(inner, waterfall_edge);
        *waterfall_sum += median > 0 ? double(waterfall_peak) / median : -INFINITY;
    }
    if (ridge || evidence) {
        // Rearranging the inner entries above preserves the full order statistic.
        float median = quantile(power, ridge_edge);
        if (ridge)
            *ridge = median > 0 ? RidgeRow{peak_bin, double(ridge_peak) / median} : RidgeRow{};
        if (evidence) {
            double step = median > 0 ? std::log(2.) * 15. / (6. * median) : 0.;
            for (size_t i = 0; i < evidence->size(); ++i)
                (*evidence)[i] = static_cast<uint8_t>(std::min(15., std::round(step * frequency_order[i])));
        }
    }
}

template <size_t orientations>
std::array<BankResult, orientations> search_banks(std::span<const Sample> samples,
        const Schedule& schedule, const FloatPlan& plan, bool include_pairs, bool include_coherent,
        const FloatPlan* held_plan, double* waterfall, Ridge* ridge, RidgeEnergy* ridge_energy,
        TimingCapture* timing_capture = nullptr, ReplayTelemetry* replay = nullptr) {
    static_assert(orientations == 1 || orientations == 2);
    // Include both guard bins on each side in each normalization.
    constexpr int bins = positions + 4;
    if (waterfall) *waterfall = -INFINITY;
    if (ridge) ridge->fill({});
    double quantizer_step = 0.;
    const auto codes = sample_codes(samples, replay ? &replay->erased : nullptr,
                                    replay ? &quantizer_step : nullptr);
    std::array<BankResult, orientations> result{};
    if (codes.empty()) {
        if (ridge_energy) ridge_energy->fill({});
        return result;
    }
    if (timing_capture) timing_capture->valid = true;
    std::optional<std::array<ProjectionBlock, orientations>> coherent_bins;
    if (include_coherent) coherent_bins.emplace();
    using Energy = std::array<std::array<float, bins>, tones>;
    std::array<Energy, orientations> energy{};
    std::array<Sample, nfft> spectrum{};
    std::vector<float> offset_spectrum;
    if (replay) offset_spectrum.resize(matrix_detector_mockup::grid_size);
    std::unique_ptr<std::array<std::uint8_t, tones * positions>> energy_one_bin;
    std::unique_ptr<std::array<std::uint8_t, tones * positions>> energy_five_bin;
    if (replay) {
        energy_one_bin = std::make_unique<std::array<std::uint8_t, tones * positions>>();
        energy_five_bin = std::make_unique<std::array<std::uint8_t, tones * positions>>();
    }
    if (replay) {
        for (int i = 0; i < nfft; ++i) {
            replay->snapshot->input_i_code[i] = static_cast<std::int8_t>(
                std::lround(codes[pad + i].real()));
            replay->snapshot->input_erased[i] = replay->erased[pad + i];
        }
        replay->snapshot->has_input = true;
    }
    for (int offset : offsets) {
        double waterfall_sum = 0.;
        for (int t = 0; t < tones; ++t) {
            std::copy_n(codes.begin() + pad + offset + t * nfft, nfft, spectrum.begin());
            float component_step = 0;
            if (include_coherent) {
                double squared = 0;
                for (auto x : spectrum) squared += std::norm(x);
                component_step = float(.45 * std::sqrt(squared / 2.));
            }
            fft(spectrum, false, plan);
            if (replay) {
                std::array<float, positions> power{};
                for (int p = 0; p < positions; ++p)
                    power[p] = std::norm(spectrum[fft_bin(p)]);
                if (replay->receiver_power_above_noise_db && replay->noise_bin_power > 0 && offset == 0) {
                    const double scale_power = quantizer_step * quantizer_step;
                    for (int p = 0; p < positions; ++p)
                        (*replay->receiver_power_above_noise_db)[t * positions + p] = static_cast<float>(
                            10. * std::log10(std::max(double(power[p]) * scale_power,
                                                       std::numeric_limits<double>::min()) /
                                             replay->noise_bin_power));
                }
                auto median_values = power;
                const float reference = std::max(quantile(median_values, positions / 2), 1e-20f);
                for (int p = 0; p < positions; ++p)
                    offset_spectrum[t * positions + p] = 10.f * std::log10(
                        std::max(power[p], 1e-20f) / reference);
            }
            if ((waterfall || ridge || ridge_energy) && offset == 0)
                observe_row(spectrum, waterfall ? &waterfall_sum : nullptr, ridge ? &(*ridge)[t] : nullptr,
                            ridge_energy ? &(*ridge_energy)[t] : nullptr);
            for (size_t orientation = 0; orientation < orientations; ++orientation) {
                // DFT(conj(x))[k] = conj(DFT(x)[-k]). A reversal of the
                // 352 placement indices alone would instead reflect about -1/2 bin.
                auto bin_at = [orientation](int position) {
                    int k = fft_bin(position);
                    return orientation == 0 ? k : (nfft - k) % nfft;
                };
                if (include_coherent) {
                    auto quant = [component_step](float x) {
                        return component_step > 0 ? std::clamp(std::round(x / component_step), -7.f, 7.f) : 0.f;
                    };
                    for (int p = 0; p < positions; ++p) {
                        Sample z = spectrum[bin_at(p)];
                        if (orientation != 0) z = std::conj(z);
                        (*coherent_bins)[orientation][t][p] = {quant(z.real()), quant(z.imag())};
                    }
                    if (timing_capture && orientation == 0)
                        timing_capture->projection[offset_index(offset)][t] =
                            (*coherent_bins)[orientation][t];
                }
                if (!held_plan)
                    for (int p = 0; p < bins; ++p)
                        energy[orientation][t][p] = std::norm(spectrum[bin_at(p - 2)]);
            }
        }
        if (replay && offset == 0)
            std::copy(offset_spectrum.begin(), offset_spectrum.end(),
                      replay->snapshot->nominal_spectrum_db.begin());
        if (waterfall && offset == 0) *waterfall = waterfall_sum / tones;
        for (size_t orientation = 0; orientation < orientations; ++orientation) {
            auto& bank = result[orientation];
            if (include_coherent) {
                const auto& projections = (*coherent_bins)[orientation];
                CoherentTelemetry* telemetry = replay && orientation == 0 ? &replay->coherent : nullptr;
                double coherent_before = bank.coherent.score;
                coherent_search(projections, schedule, offset, offset, bank.coherent, telemetry);
                if (replay && orientation == 0 && bank.coherent.score > coherent_before) {
                    std::copy(offset_spectrum.begin(), offset_spectrum.end(),
                              replay->snapshot->coherent_spectrum_db.begin());
                    replay->snapshot->coherent_coarse_time_samples = bank.coherent.coarse_time;
                    replay->snapshot->coherent_fine_time_samples = bank.coherent.fine_time;
                    replay->snapshot->frequency_cycles_per_block = bank.coherent.cycles;
                    replay->snapshot->window_width_tones = bank.coherent.width;
                }
                if (offset == 0)
                    for (int fine : {-32, 32}) {
                        coherent_before = bank.coherent.score;
                        coherent_search(projections, schedule, 0, fine, bank.coherent, telemetry);
                        if (replay && orientation == 0 && bank.coherent.score > coherent_before) {
                            std::copy(offset_spectrum.begin(), offset_spectrum.end(),
                                      replay->snapshot->coherent_spectrum_db.begin());
                            replay->snapshot->coherent_coarse_time_samples = bank.coherent.coarse_time;
                            replay->snapshot->coherent_fine_time_samples = bank.coherent.fine_time;
                            replay->snapshot->frequency_cycles_per_block = bank.coherent.cycles;
                            replay->snapshot->window_width_tones = bank.coherent.width;
                        }
                    }
            }
            const double before = bank.original.score;
            if (held_plan) held_energy(codes, schedule, *held_plan, offset, bank);
            else score_energy<1>(energy[orientation], schedule, include_pairs, bank,
                replay && orientation == 0 ? energy_one_bin.get() : nullptr,
                replay && orientation == 0 ? energy_five_bin.get() : nullptr);
            if (replay && orientation == 0 && bank.original.score > before) {
                std::copy(offset_spectrum.begin(), offset_spectrum.end(),
                          replay->snapshot->energy_spectrum_db.begin());
                replay->snapshot->energy_aperture_width_bins = bank.original.aperture_width;
                replay->snapshot->energy_evidence_1bin = *energy_one_bin;
                replay->snapshot->energy_evidence_5bin = *energy_five_bin;
                replay->snapshot->energy_evidence = bank.original.aperture_width == 1
                    ? *energy_one_bin : *energy_five_bin;
                replay->snapshot->energy_time_samples = offset;
                replay->snapshot->per_tone_word = bank.original.word;
            }
        }
    }
    return result;
}

BankResult score_banks(std::span<const Sample> samples, const Schedule& schedule,
                       const FloatPlan& plan, bool include_pairs, bool include_coherent = false,
                       const FloatPlan* held_plan = nullptr, TimingResults* timing = nullptr, bool audit = false) {
    std::unique_ptr<TimingCapture> capture;
    if (timing) capture = std::make_unique<TimingCapture>();
    auto result = search_banks<1>(samples, schedule, plan, include_pairs,
                           include_coherent || timing, held_plan, nullptr, nullptr, nullptr,
                           capture.get())[0];
    if (timing) *timing = capture->valid ? score_timing(*capture, schedule, audit) : TimingResults{};
    return result;
}

std::array<BankResult, 2> score_orientations(std::span<const Sample> samples,
        const Schedule& schedule, const FloatPlan& plan, double* waterfall = nullptr,
        Ridge* ridge = nullptr, RidgeEnergy* ridge_energy = nullptr) {
    return search_banks<2>(samples, schedule, plan, false, true, nullptr, waterfall, ridge, ridge_energy);
}

Best decode(std::span<const Sample> samples, const Schedule& schedule, const FloatPlan& plan) {
    return score_banks(samples, schedule, plan, false).original;
}

struct Trial {
    std::vector<Sample> samples;
    unsigned ordinal, word;
    int alignment;
    double phase, echo_phase;
    Trial(uint64_t seed, int trial) {
        mm::Rng rng(seed, trial);
        ordinal = rng.next() % nfixtures;
        word = rng.next() % words;
        alignment = rng.next() % 2 ? 32 : -32;
        phase = tau * rng.uniform();
        echo_phase = tau * rng.uniform();
        samples = noise(nsamples + 2 * pad, rng);
    }
};

struct Outcomes {
    int correct{}, wrong{}, absent{};
    void observe(Best result, int truth, double threshold) {
        if (result.score <= threshold) ++absent;
        else if (result.word == truth) ++correct;
        else ++wrong;
    }
};

void proportion(int count, int total) {
    constexpr double z = 1.959963984540054;
    double p = double(count) / total, zz = z * z, den = 1 + zz / total;
    double mid = (p + zz / (2 * total)) / den;
    double delta = z * std::sqrt((p * (1 - p) + zz / (4 * total)) / total) / den;
    std::cout << count << " [" << std::max(0., (mid - delta) * 100.) << ", "
              << std::min(100., (mid + delta) * 100.) << "]";
}

void print(std::string_view label, const Outcomes& out) {
    int n = out.correct + out.wrong + out.absent;
    std::cout << label << " | " << n << " | ";
    proportion(out.correct, n); std::cout << " | ";
    proportion(out.wrong, n); std::cout << " | ";
    proportion(out.absent, n); std::cout << '\n';
}

// Keep a pending absence as an interior erasure when another payload arrives.
// A new accepted payload after a completed pair opens another episode.
struct Calendar {
    bool active{};
    int pending{};
    std::uint64_t gap{}, completions{}, erasures{};
    void unscored() {
        if (active) ++gap;
        pending = 0;
    }
    void accept(bool present) {
        if (present) {
            erasures += gap;
            gap = 0;
            active = true;
            pending = 0;
        } else if (active) {
            ++gap;
            if (++pending == 2) {
                ++completions;
                active = false;
                pending = gap = 0;
            }
        }
    }
};

bool stream_check(bool two_extinguished, const std::vector<Schedule>& fixtures,
                  const FloatPlan& plan, double threshold) {
    // -1 is physical transmitter quiet. -2 is a transmitted word under zero channel gain.
    std::vector<int> truth{113, -2};
    if (two_extinguished) truth.push_back(-2);
    truth.insert(truth.end(), {889, -1, -1});
    mm::Rng rng(0x63616c656e646172ULL, two_extinguished);
    auto samples = noise(truth.size() * nsamples + 2 * pad, rng);
    for (size_t i = 0; i < truth.size(); ++i)
        if (truth[i] >= 0)
            transmit(samples, int(i * nsamples) + pad + 32, fixtures[i], truth[i],
                     29., false, 0., 0.);
    Calendar calendar;
    bool matches = true;
    for (size_t i = 0; i < truth.size(); ++i) {
        auto r = decode(std::span(samples).subspan(i * nsamples, nsamples + 2 * pad),
                        fixtures[i], plan);
        if (r.word < 0) {
            calendar.unscored();
            matches = false;
            continue;
        }
        bool present = r.score > threshold;
        matches &= present ? truth[i] == r.word : truth[i] < 0;
        const auto previous = calendar.completions;
        calendar.accept(present);
        std::cout << (two_extinguished ? "two" : "one") << " | " << i << " | "
                  << truth[i] << " | " << r.score << " | " << (present ? r.word : -1)
                  << " | " << (calendar.completions > previous ? "closed" : ".") << '\n';
        const bool expected_completion = i + 1 == truth.size() || (two_extinguished && i == 2);
        matches &= (calendar.completions > previous) == expected_completion;
    }
    return matches && calendar.completions == (two_extinguished ? 2U : 1U)
        && calendar.erasures == (two_extinguished ? 0U : 1U);
}
struct Comparison {
    Outcomes original, expanded;
    int gained{}, lost{};
    void observe(const BankResult& r, int truth, double old_threshold, double new_threshold) {
        original.observe(r.original, truth, old_threshold);
        expanded.observe(r.expanded, truth, new_threshold);
        if (truth < 0) return;
        bool before = r.original.score > old_threshold && r.original.word == truth;
        bool after = r.expanded.score > new_threshold && r.expanded.word == truth;
        gained += !before && after;
        lost += before && !after;
    }
};

// Exact two-sided sign test for the primary matched binary outcome.
double paired_p(int gained, int lost) {
    int n = gained + lost, k = std::min(gained, lost);
    double term = std::ldexp(1., -n), tail = term;
    for (int i = 1; i <= k; ++i) {
        term *= double(n - i + 1) / i;
        tail += term;
    }
    return std::min(1., 2 * tail);
}

void compare_apertures(const FloatPlan& plan, const std::vector<Schedule>& fixtures) {
    std::array<double, 399> cal_before{}, cal_after{};
    for (int i = 0; i < 399; ++i) {
        Trial trial(0x941, i);
        auto r = score_banks(trial.samples, fixtures[trial.ordinal], plan, true);
        cal_before[i] = r.original.score;
        cal_after[i] = r.expanded.score;
    }
    std::sort(cal_before.begin(), cal_before.end());
    std::sort(cal_after.begin(), cal_after.end());
    double old_threshold = cal_before[395], new_threshold = cal_after[395];
    std::cout << "aperture calibration thresholds " << old_threshold << " / " << new_threshold << '\n';
    Comparison null;
    for (int i = 0; i < 400; ++i) {
        Trial trial(0xab3, i);
        auto r = score_banks(trial.samples, fixtures[trial.ordinal], plan, true);
        null.observe(r, -1, old_threshold, new_threshold);
    }
    print("noise, original", null.original);
    print("noise, expanded", null.expanded);
    constexpr std::array<const char*, 4> labels = {"single", "+2 bins", "-2 bins", "+1.5 bins"};
    constexpr std::array echo_bins = {0., 2., -2., 1.5};
    std::array<Comparison, 4> rows{};
    for (int i = 0; i < 160; ++i) {
        Trial trial(0xd01, i);
        for (size_t j = 0; j < rows.size(); ++j) {
            auto samples = trial.samples;
            transmit(samples, pad + trial.alignment, fixtures[trial.ordinal], trial.word,
                     18., j != 0, trial.phase, trial.echo_phase, echo_bins[j]);
            auto r = score_banks(samples, fixtures[trial.ordinal], plan, true);
            rows[j].observe(r, trial.word, old_threshold, new_threshold);
        }
    }
    for (size_t j = 0; j < rows.size(); ++j) {
        print(std::string(labels[j]) + ", original", rows[j].original);
        print(std::string(labels[j]) + ", expanded", rows[j].expanded);
        std::cout << "paired gains / losses " << rows[j].gained << " / " << rows[j].lost << '\n';
    }
    std::cout << "primary two-sided p=" << std::scientific << paired_p(rows[1].gained, rows[1].lost) << '\n';
}
struct Cutoffs {
    double baseline, per_tone, coherent;
};

std::optional<int> joint_word(const BankResult& scores, const Cutoffs& cut) {
    if (scores.original.word < 0 || scores.coherent.word < 0) return std::nullopt;
    if (scores.original.score > cut.per_tone) return scores.original.word;
    if (scores.coherent.score > cut.coherent) return scores.coherent.word;
    return -1; // scored quiet
}

struct JointOutcomes {
    Outcomes baseline, allocated_per_tone, allocated_coherent, joint;
    void observe(const BankResult& scores, int truth, const Cutoffs& cut) {
        baseline.observe(scores.original, truth, cut.baseline);
        allocated_per_tone.observe(scores.original, truth, cut.per_tone);
        allocated_coherent.observe(scores.coherent, truth, cut.coherent);
        auto word = joint_word(scores, cut);
        if (!word) throw std::runtime_error("unscored Monte Carlo input");
        if (*word < 0) ++joint.absent;
        else if (*word == truth) ++joint.correct;
        else ++joint.wrong;
    }
    void report(const std::string& label) const {
        print(label + " baseline", baseline);
        print(label + " reserved per-tone", allocated_per_tone);
        print(label + " reserved coherent", allocated_coherent);
        print(label + " joint", joint);
    }
};

bool joint_calendar(const FloatPlan& plan, const std::vector<Schedule>& fixtures, const Cutoffs& cut) {
    constexpr std::array<int, 5> truth = {113, -2, 889, -1, -1};
    mm::Rng rng(0xbe614698);
    auto samples = noise(truth.size() * nsamples + 2 * pad, rng);
    for (size_t t = 0; t < truth.size(); ++t)
        if (truth[t] >= 0)
            transmit(samples, t * nsamples + pad + 32, fixtures[t], truth[t], 25.,
                     false, .82, 0., 2., .25);
    Calendar calendar;
    bool pass = true;
    for (size_t t = 0; t < truth.size(); ++t) {
        auto scores = score_banks(std::span(samples).subspan(t * nsamples, nsamples + 2 * pad),
                                  fixtures[t], plan, false, true);
        auto word = joint_word(scores, cut);
        if (!word) {
            calendar.unscored();
            pass = false;
            continue;
        }
        calendar.accept(*word >= 0);
        std::cout << "joint calendar " << t << " " << *word << " completions " << calendar.completions << '\n';
        pass &= *word == std::max(-1, truth[t]) && calendar.completions == (t + 1 == truth.size());
    }
    pass &= calendar.erasures == 1;
    // Explicit missing data, zero scale and wholly unusable numerical samples
    // between quiet observations. None can complete a message.
    std::vector<Sample> zero(nsamples + 2 * pad);
    std::vector<Sample> missing(zero.size(), {NAN, NAN});
    // Numeric scale can come from the guards while every interior IQ is missing.
    for (int t = 0; t < pad; ++t) missing[t] = missing[missing.size()-1-t] = {1, 1};
    for (auto lost : {std::span<const Sample>{}, std::span<const Sample>(zero), std::span<const Sample>(missing)}) {
        Calendar c;
        c.accept(true);
        c.accept(false);
        auto scored = joint_word(score_banks(lost, fixtures[1], plan, false, true), cut);
        if (scored) return false;
        c.unscored();
        c.accept(false);
        if (c.completions != 0) return false;
        auto resumed = c;
        resumed.accept(true);
        if (resumed.erasures != 3) return false;
        c.accept(false);
        if (c.completions != 1) return false;
    }
    return pass;
}

bool compare_coherent(const FloatPlan& plan, const std::vector<Schedule>& fixtures) {
    const auto start = std::chrono::steady_clock::now();
    std::array<double, 399> per_tone{}, coherent{};
    for (int i = 0; i < 399; ++i) {
        Trial trial(0x962ec1, i);
        auto scores = score_banks(trial.samples, fixtures[trial.ordinal], plan, false, true);
        per_tone[i] = scores.original.score;
        coherent[i] = scores.coherent.score;
    }
    std::sort(per_tone.begin(), per_tone.end());
    std::sort(coherent.begin(), coherent.end());
    Cutoffs cut{per_tone[395], per_tone[397], coherent[397]};
    std::cout << "coherent-branch cutoffs (baseline per-tone, allocated per-tone, allocated coherent) "
              << cut.baseline << " " << cut.per_tone << " " << cut.coherent << '\n';
    JointOutcomes null;
    for (int i = 0; i < 400; ++i) {
        Trial trial(0x129e1f, i);
        null.observe(score_banks(trial.samples, fixtures[trial.ordinal], plan, false, true), -1, cut);
    }
    null.report("noise");
    constexpr std::array<const char*, 6> label = {"single 15", "single 18", "two ray 15",
                                                 "two ray 18", "phase reset 18", "phase reset 22"};
    constexpr std::array energy = {15., 18., 15., 18., 18., 22.};
    std::array<JointOutcomes, 6> rows{};
    for (int i = 0; i < 120; ++i) {
        Trial trial(0x3ab067, i);
        auto& schedule = fixtures[trial.ordinal];
        mm::Rng rf(0x2ee71, i);
        const double cycles = rf.next() % 2 ? -.25 : .25;
        for (int j = 0; j < 6; ++j) {
            auto samples = trial.samples;
            mm::Rng reset(0x29f14, i);
            transmit(samples, pad + trial.alignment, schedule, trial.word, energy[j],
                     j == 2 || j == 3, trial.phase, trial.echo_phase, 2., cycles, j >= 4 ? &reset : nullptr);
            auto scores = score_banks(samples, schedule, plan, false, true);
            rows[j].observe(scores, trial.word, cut);
        }
    }
    for (int j = 0; j < 6; ++j) rows[j].report(label[j]);
    bool pass = joint_calendar(plan, fixtures, cut);
    std::cout << "joint calendar and unscored controls " << (pass ? "pass" : "FAIL")
              << ", experiment seconds "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << '\n';
    return pass;
}
#include "held_tones.hpp"
#include "orientation_trial.hpp"
#include "affine_trial.hpp"
#include "fault_admission.hpp"
#include "pointing_trial.hpp"

#include "timing_experiment.hpp"

constexpr int format_word = 173;
constexpr double format_phase = .73;

// Export the tone positions and keyed phases after verifying each native projection.
bool format_schedule(std::span<const Schedule> schedules, const FloatPlan& plan) {
    constexpr double energy_db = 18.;
    const auto expected = std::polar(nfft * std::sqrt(mm::undb(energy_db) / nsamples), format_phase);
    std::cout << "tone,symbol,position,phase_deg\n";
    int row = 0;
    for (const auto& schedule : schedules) {
        std::vector<Sample> samples(nsamples);
        transmit(samples, 0, schedule, format_word, energy_db, false, format_phase, 0.);
        for (int tone = 0; tone < tones; ++tone) {
            std::array<Sample, nfft> spectrum;
            std::copy_n(samples.begin() + tone * nfft, nfft, spectrum.begin());
            fft(spectrum, false, plan);
            const int p = schedule.position[tone][format_word], q = schedule.quarter_phase[tone];
            const auto peak = std::max_element(spectrum.begin(), spectrum.end(),
                [](Sample a, Sample b) { return std::norm(a) < std::norm(b); });
            const Sample corrected = *peak * inverse_quarter_turn[q];
            if (peak != spectrum.begin() + fft_bin(p) ||
                !(std::abs(std::complex<double>(corrected) - expected) <= 1e-5 * std::abs(expected)))
                return false;
            std::cout << row++ << ',' << schedule.symbol_order[tone] << ',' << p << ',' << 90 * q << '\n';
        }
    }
    return true;
}

// An affine byte map followed by an injective placement makes equality at a
// tone depend only on the input XOR difference, even after interleaving.
bool coding_distance(std::span<const Schedule> schedules) {
    std::cout << "ordinal,differing_tones,count\n";
    for (size_t ordinal = 0; ordinal < schedules.size(); ++ordinal) {
        std::array<int, tones + 1> counts{};
        for (int difference = 1; difference < words; ++difference) {
            int distance = 0;
            for (const auto& position : schedules[ordinal].position)
                distance += position[0] != position[difference];
            ++counts[distance];
        }
        if (counts[0] != 0) {
            std::cerr << "Non-injective codebook at ordinal " << ordinal << '\n';
            return false;
        }
        for (int distance = 1; distance <= tones; ++distance) {
            if (counts[distance] != 0)
                std::cout << ordinal << ',' << distance << ',' << counts[distance] << '\n';
        }
    }
    return bool(std::cout);
}

bool format_waterfall_spectrum(std::span<const Schedule, 2> schedules, const FloatPlan& plan) {
    constexpr int quiet_rows = 8;
    constexpr int quiet_samples = quiet_rows * nfft;
    constexpr int rows = 2 * quiet_rows + 2 * tones;
    constexpr int signal_start = pad + quiet_samples;
    constexpr int signal_end = signal_start + 2 * nsamples;
    constexpr double energy_db = 40.;  // Per-block E/N0 for this display fixture.
    constexpr double min_db = -12., max_db = 28.;
    mm::Rng rng(0x776174657266616c);
    auto samples = noise(rows * nfft + 2 * pad, rng);
    transmit(samples, signal_start, schedules[0], format_word, energy_db, false, format_phase, 0.);
    transmit(samples, signal_start + nsamples, schedules[1], format_word, energy_db, false, format_phase, 0.);

    // Calibrate the two displayed quiet segments using a full quiet conditioning window.
    auto quiet = noise(nsamples + 2 * pad, rng);
    std::copy_n(samples.begin() + pad, quiet_samples, quiet.begin() + pad);
    std::copy_n(samples.begin() + signal_end, quiet_samples, quiet.begin() + pad + quiet_samples);
    const auto quiet_codes = sample_codes(quiet);
    const auto input = std::span<const Sample>(samples);
    const auto first_codes = sample_codes(input.subspan(signal_start - pad, nsamples + 2 * pad));
    const auto second_codes = sample_codes(input.subspan(signal_start + nsamples - pad, nsamples + 2 * pad));
    if (quiet_codes.empty() || first_codes.empty() || second_codes.empty()) return false;

    const auto quiet_view = std::span(quiet_codes).subspan(pad, nsamples);
    const double quiet_power = std::accumulate(quiet_view.begin(), quiet_view.end(), 0.,
        [](double sum, Sample x) { return sum + std::norm(x); }) / nsamples;
    if (!(quiet_power > 0.)) return false;
    const double bin_noise_mean = nfft * quiet_power;

#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1) return false;
#endif
    std::cout << "P5\n" << positions << ' ' << rows << "\n255\n";
    const double min_power = bin_noise_mean * mm::undb(min_db);
    const auto write_rows = [&](std::span<const Sample> codes) {
        // Match the receiver's rectangular, nominal-time aperture before bin scoring.
        for (size_t begin = 0; begin < codes.size(); begin += nfft) {
            std::array<Sample, nfft> spectrum;
            std::copy_n(codes.begin() + begin, nfft, spectrum.begin());
            fft(spectrum, false, plan);
            std::array<unsigned char, positions> pixels;
            for (int p = 0; p < positions; ++p) {
                const double power = std::max<double>(std::norm(spectrum[fft_bin(p)]), min_power);
                const double db = 10. * std::log10(power / bin_noise_mean);
                const double level = std::clamp((db - min_db) / (max_db - min_db), 0., 1.);
                pixels[p] = static_cast<unsigned char>(std::lround(255. * level));
            }
            std::cout.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
        }
    };
    write_rows(quiet_view.first(quiet_samples));
    write_rows(std::span(first_codes).subspan(pad, nsamples));
    write_rows(std::span(second_codes).subspan(pad, nsamples));
    write_rows(quiet_view.subspan(quiet_samples, quiet_samples));
    std::cout.flush();
    return bool(std::cout);
}
} // namespace

#include "soft-receiver.hpp"
#include "long-receiver.hpp"

namespace {

std::size_t diffuse_covariance_lags(double width, double tone_seconds) {
    using Covariance = matrix_fsk::CovarianceModel;
    if (width == 0.) return Covariance::default_lag;
    // The Gaussian tap correlation is exp(-2) at this separation.
    const double support = std::ceil(2. / (std::numbers::pi * width * tone_seconds));
    return static_cast<std::size_t>(std::clamp(support, double(Covariance::default_lag),
                                              double(Covariance::maximum_supported_lag)));
}

SoftRoute long_soft_route(matrix_detector_mockup::LongEvidence evidence) {
    using matrix_detector_mockup::LongEvidence;
    switch (evidence) {
    case LongEvidence::Energy: return SoftRoute::Energy;
    case LongEvidence::Covariance: return SoftRoute::Correlated;
    case LongEvidence::Coherent: return SoftRoute::Flat;
    case LongEvidence::SegmentedCoherent: return SoftRoute::Flat;
    }
    throw std::invalid_argument("Invalid Matrix FSK long receiver evidence.");
}

bool long_tone_count_supported(std::size_t count) {
    return count == positions || (count >= 32 && count <= 256 && std::has_single_bit(count));
}

Schedule long_schedule(std::uint64_t ordinal, std::uint64_t key, std::size_t count) {
    const auto bandwidth = static_cast<int>(count);
    return Schedule(ordinal, key, 1, (positions - bandwidth) / 2, bandwidth);
}

} // namespace

namespace matrix_detector_mockup {

static_assert(long_block_samples == nsamples && long_guard_samples == pad && long_tones == tones &&
              long_words == words && long_full_positions == positions);

#if defined(__GNUC__) && !defined(__clang__)
// The audit executables also include this driver directly. The opaque
// implementation and its internal scorer types stay in one translation unit.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsubobject-linkage"
#endif
struct LongReceiver::State {
    using SegmentScores = std::array<std::array<matrix_fsk::CandidateEvidence, words>, offsets.size()>;

    explicit State(const LongReceiverConfig& input)
        : config(input), route(long_soft_route(config.evidence)), plan(nfft),
          model(config.tone_seconds, 1. / config.tone_seconds, config.doppler_width_hz,
                config.excess_delay_seconds, positions,
                route == SoftRoute::Correlated ? (config.covariance_lags ? config.covariance_lags :
                    diffuse_covariance_lags(config.doppler_width_hz, config.tone_seconds)) : 0),
          histories(config.cross_block_covariance && route == SoftRoute::Correlated
              ? (config.search_apertures ? offsets.size() : 1) : 0),
          segments(config.evidence == LongEvidence::SegmentedCoherent ? std::make_unique<SegmentScores>() : nullptr),
          ordinal(config.first_ordinal), first(config.first_ordinal) {}

    LongReceiverConfig config;
    SoftRoute route;
    FloatPlan plan;
    matrix_fsk::CovarianceModel model;
    std::array<SoftWordBank, offsets.size()> banks{};
    std::array<std::uint64_t, offsets.size()> observed{};
    std::vector<SoftCovarianceHistory> histories;
    std::unique_ptr<SegmentScores> segments;
    std::array<Sample, nsamples + 2 * pad> window{};
    std::size_t fill{};
    std::optional<std::size_t> last_invalid;
    std::uint64_t ordinal{}, first{}, blocks{};
    bool exhausted{};
    Calendar calendar;

    void add_coherent_segment() {
        // For N independent circular projections with unit power, the
        // white row reference gives Var(|sum|²) = N² - 2N/(M+1).
        // Preserve both the excess and its variance across segments.
        const double fourth_moment_correction = config.row_reference && !config.whiten_reference
            ? 2. / (config.tone_positions + 1.) : 0.;
        for (std::size_t i = 0; i < offsets.size(); ++i) {
            const double rows = static_cast<double>(banks[i].tone_count);
            const double variance = rows * (rows - fourth_moment_correction);
            for (int word = 0; word < words; ++word) {
                auto& evidence = (*segments)[i][word];
                evidence.excess += std::norm(banks[i].flat[word]) - rows;
                evidence.variance += variance;
            }
        }
        banks = {};
    }

    Best best_at(std::size_t aperture) const {
        if (!segments) return best_soft_word(banks[aperture], route);
        Best best;
        for (int word = 0; word < words; ++word) {
            const double value = (*segments)[aperture][word].standardized();
            if (value > best.score) best = {value, word};
        }
        return best;
    }

    std::optional<LongReceipt> score_window() {
        if (last_invalid) {
            for (auto& history : histories) history.clear();
        } else {
            const auto schedule = long_schedule(ordinal, config.key, config.tone_positions);
            for (std::size_t i = 0; i < offsets.size(); ++i) {
                if (!config.search_apertures && offsets[i] != 0) continue;
                auto* history = histories.empty() ? nullptr : &histories[config.search_apertures ? i : 0];
                const bool scored = accumulate_soft_words(window, schedule, plan, model, offsets[i], banks[i],
                    nullptr, 0, 0., nullptr, nullptr, {}, 0., config.row_reference, history, config.whiten_reference);
                if (scored) ++observed[i];
                else if (history) history->clear();
            }
        }

        const auto scored = ordinal;
        exhausted = ordinal == std::numeric_limits<std::uint64_t>::max();
        if (!exhausted) ++ordinal;
        ++blocks;
        const bool word_end = blocks == config.blocks_per_word;
        if (segments && (word_end || blocks % config.coherent_segment_blocks == 0))
            add_coherent_segment();
        if (!word_end) return {};

        LongReceipt receipt;
        receipt.first_ordinal = first;
        receipt.blocks = blocks;
        const auto old_completions = calendar.completions;
        Best diagnostic, accepted;
        std::uint64_t diagnostic_observed{}, accepted_observed{};
        double accepted_ratio = 1.;
        bool fully_observed = true;
        for (std::size_t i = 0; i < offsets.size(); ++i) {
            if (!config.search_apertures && offsets[i] != 0) continue;
            const bool full = observed[i] == blocks;
            fully_observed &= full;
            if (observed[i] == 0) continue;
            auto candidate = best_at(i);
            candidate.coarse_time = offsets[i];
            if (candidate.score > diagnostic.score) {
                diagnostic = candidate;
                diagnostic_observed = observed[i];
            }
            const auto cutoff = full ? std::optional<double>{config.cutoff} : config.partial_cutoff;
            if (!cutoff || candidate.word < 0 || !(candidate.score > *cutoff)) continue;
            const double ratio = candidate.score / *cutoff;
            if (accepted.word >= 0 && ratio <= accepted_ratio) continue;
            accepted = candidate;
            accepted_observed = observed[i];
            accepted_ratio = ratio;
        }
        const bool present = accepted.word >= 0;
        const auto winner = present ? accepted : diagnostic;
        receipt.observed_blocks = present ? accepted_observed : diagnostic_observed;
        receipt.candidate_word = winner.word;
        receipt.aperture_samples = winner.coarse_time;
        receipt.score = winner.score;
        if (present) receipt.outcome = LongOutcome::Present;
        else if (fully_observed && winner.word >= 0) receipt.outcome = LongOutcome::Absent;
        if (receipt.outcome == LongOutcome::Unavailable) calendar.unscored();
        else calendar.accept(present);
        receipt.completions = calendar.completions;
        receipt.erasures = calendar.erasures;
        receipt.completed = calendar.completions > old_completions;
        banks = {};
        observed = {};
        for (auto& history : histories) history.clear();
        if (segments) *segments = {};
        blocks = 0;
        first = exhausted ? scored : ordinal;
        return receipt;
    }

    LongIngest ingest(std::span<const Sample> samples, std::size_t count, bool missing) {
        LongIngest result;
        if (exhausted && count) throw std::overflow_error("Matrix FSK public block ordinal exhausted.");
        while (result.consumed < count && !exhausted) {
            const auto take = std::min(count - result.consumed, window.size() - fill);
            auto destination = std::span(window).subspan(fill, take);
            if (missing) {
                std::fill(destination.begin(), destination.end(), Sample{});
                last_invalid = fill + take - 1;
            } else {
                const auto source = samples.subspan(result.consumed, take);
                std::copy(source.begin(), source.end(), destination.begin());
                const auto invalid = std::find_if(source.rbegin(), source.rend(), [](Sample sample) {
                    return !std::isfinite(sample.real()) || !std::isfinite(sample.imag());
                });
                if (invalid != source.rend()) last_invalid = fill + (invalid.base() - source.begin()) - 1;
            }
            fill += take;
            result.consumed += take;
            if (fill < window.size()) continue;
            result.receipt = score_window();
            std::copy(window.begin() + nsamples, window.end(), window.begin());
            fill = 2 * pad;
            if (last_invalid && *last_invalid >= nsamples) *last_invalid -= nsamples;
            else last_invalid.reset();
            if (result.receipt) break;
        }
        return result;
    }
};
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

LongReceiver::LongReceiver(const LongReceiverConfig& config) {
    if (config.blocks_per_word == 0 || config.blocks_per_word > std::numeric_limits<std::uint64_t>::max() / tones ||
        config.blocks_per_word - 1 > std::numeric_limits<std::uint64_t>::max() - config.first_ordinal ||
        !(config.tone_seconds > 0.) || !std::isfinite(config.tone_seconds) ||
        !(config.doppler_width_hz >= 0.) || !std::isfinite(config.doppler_width_hz) ||
        !(config.excess_delay_seconds >= 0.) || !std::isfinite(config.excess_delay_seconds) ||
        !(config.cutoff > 0.) || !std::isfinite(config.cutoff) ||
        !long_tone_count_supported(config.tone_positions) ||
        (config.whiten_reference && !config.row_reference) ||
        (config.partial_cutoff && (!std::isfinite(*config.partial_cutoff) || !(*config.partial_cutoff > 0.))) ||
        config.coherent_segment_blocks == 0 ||
        config.covariance_lags > matrix_fsk::CovarianceModel::maximum_supported_lag)
        throw std::invalid_argument("Invalid Matrix FSK long receiver geometry or cutoff.");
    state_ = std::make_unique<State>(config);
}

LongReceiver::~LongReceiver() = default;

LongIngest LongReceiver::push(std::span<const Sample> samples) {
    return state_->ingest(samples, samples.size(), false);
}

LongIngest LongReceiver::push_missing(std::size_t samples) { return state_->ingest({}, samples, true); }

std::size_t LongReceiver::buffered_samples() const { return state_->fill; }

void render_long_fsk_block(std::uint64_t ordinal, std::uint64_t key, int word,
                          std::span<Sample> output, std::size_t tone_positions) {
    if (output.size() != nsamples || word < -1 || word >= words || !long_tone_count_supported(tone_positions))
        throw std::invalid_argument("Invalid Matrix FSK waveform block.");
    std::fill(output.begin(), output.end(), Sample{});
    if (word >= 0) transmit(output, 0, long_schedule(ordinal, key, tone_positions), word,
                            mm::db(nsamples), false, format_phase, 0.);
}

bool check_long_fsk_oracles() {
    if (!check_soft_row_reference() || !check_soft_covariance_history() || !check_soft_robust_row_reference()) return false;
    LongReceiverConfig config;
    config.first_ordinal = (std::uint64_t{1} << 32) + 37;
    config.row_reference = false;
    const Schedule schedule(config.first_ordinal, config.key);
    mm::Rng rng(0x9766a37403fb5fd9ULL);
    auto samples = noise(nsamples + 2 * pad, rng);
    transmit(samples, pad + 42, schedule, format_word, 32., false, format_phase, 0.);
    const FloatPlan plan(nfft);
    const matrix_fsk::CovarianceModel model(config.tone_seconds, 1. / config.tone_seconds,
        config.doppler_width_hz, config.excess_delay_seconds, positions,
        diffuse_covariance_lags(config.doppler_width_hz, config.tone_seconds));
    Best expected;
    for (int offset : offsets) {
        SoftWordBank bank;
        if (!accumulate_soft_words(samples, schedule, plan, model, offset, bank)) return false;
        auto result = best_soft_word(bank, SoftRoute::Correlated);
        if (result.score > expected.score) {
            result.coarse_time = offset;
            expected = result;
        }
    }
    LongReceiver receiver(config);
    const auto actual = receiver.push(samples);
    if (!(actual.consumed == samples.size() && actual.receipt &&
        actual.receipt->first_ordinal == config.first_ordinal && actual.receipt->candidate_word == expected.word &&
        actual.receipt->aperture_samples == expected.coarse_time && actual.receipt->score == expected.score &&
        receiver.buffered_samples() == 2 * pad)) return false;

    config.blocks_per_word = 2;
    config.search_apertures = false;
    config.row_reference = true;
    auto phase_reset = noise(2 * nsamples + 2 * pad, rng);
    std::array<Sample, nsamples> signal;
    for (int block = 0; block < 2; ++block) {
        render_long_fsk_block(config.first_ordinal + block, config.key, format_word, signal);
        const float amplitude = block == 0 ? .6f : -.6f;
        for (int i = 0; i < nsamples; ++i)
            phase_reset[pad + block * nsamples + i] += amplitude * signal[i];
    }
    config.evidence = LongEvidence::Coherent;
    config.cutoff = 14.;
    LongReceiver whole_phase(config);
    const auto whole = whole_phase.push(phase_reset);
    config.evidence = LongEvidence::SegmentedCoherent;
    config.cutoff = 6.5;
    LongReceiver segmented(config);
    const auto partial = segmented.push(std::span(phase_reset).first(nsamples + 2 * pad));
    const auto combined = segmented.push(std::span(phase_reset).subspan(partial.consumed));
    if (!(whole.receipt && (whole.receipt->outcome != LongOutcome::Present || whole.receipt->candidate_word != format_word) &&
        !partial.receipt && combined.receipt && combined.receipt->outcome == LongOutcome::Present &&
        combined.receipt->candidate_word == format_word)) return false;

    // Only one block in each two-block coherent segment has valid input.
    // Compare the resulting variance and excess against the two measured sums.
    config.blocks_per_word = 4;
    config.coherent_segment_blocks = 2;
    config.partial_cutoff = config.cutoff;
    auto interrupted = noise(4 * nsamples + 2 * pad, rng);
    matrix_fsk::CandidateEvidence reference;
    const matrix_fsk::CovarianceModel diagonal(config.tone_seconds, 1. / config.tone_seconds,
        config.doppler_width_hz, config.excess_delay_seconds, positions, 0);
    for (int block : {0, 2}) {
        const Schedule valid(config.first_ordinal + block, config.key);
        transmit(interrupted, pad + block * nsamples, valid, format_word, 42., false, format_phase, 0.);
        SoftWordBank bank;
        if (!accumulate_soft_words(std::span(interrupted).subspan(block * nsamples, nsamples + 2 * pad),
                valid, plan, diagonal, 0, bank, nullptr, 0, 0., nullptr, nullptr, {}, 0., true)) return false;
        reference.excess += std::norm(bank.flat[format_word]) - tones;
        reference.variance += tones * (tones - 2. / (positions + 1.));
    }
    LongReceiver with_gaps(config);
    std::size_t consumed = 0;
    for (const std::size_t gap : {pad + nsamples + 256, pad + 3 * nsamples + 256}) {
        const auto prefix = with_gaps.push(std::span(interrupted).subspan(consumed, gap - consumed));
        const auto missing = with_gaps.push_missing(1);
        if (prefix.consumed != gap - consumed || prefix.receipt || missing.consumed != 1 || missing.receipt) return false;
        consumed = gap + 1;
    }
    const auto resumed = with_gaps.push(std::span(interrupted).subspan(consumed));
    return resumed.receipt && resumed.receipt->observed_blocks == 2 && resumed.receipt->candidate_word == format_word &&
        resumed.receipt->outcome == LongOutcome::Present && resumed.receipt->score == reference.standardized();
}

} // namespace matrix_detector_mockup

#ifdef MATRIX_DETECTOR_MOCKUP
namespace matrix_detector_mockup {

bool check_unassisted_arrival() { return check_soft_arrival(); }
bool check_unassisted_clock() { return check_soft_clock_arrival(); }

namespace {
constexpr double per_tone_cutoff = 5.4825679756065577;
constexpr double coherent_cutoff = 12.971312488796894;
constexpr int cover_interpolation_radius = 24;
constexpr int data_filter_radius = 64;

constexpr std::array soft_routes{SoftRoute::Energy, SoftRoute::Correlated, SoftRoute::Flat, SoftRoute::Pilot};
using SoftBanks = std::array<SoftWordBank, offsets.size()>;
using SoftCaptures = std::array<SoftProjectionCapture, offsets.size()>;
using SoftArrivalBanks = std::array<SoftArrivalBank, offsets.size()>;
using SoftClockBanks = std::array<std::vector<SoftClockArrivalBank>, offsets.size()>;
// The 31 complete wide-clock calibration draws stayed below the static floor.
constexpr double automatic_wide_clock_cutoff = moderate_static_arrival_cutoff;

struct SoftClockDecision {
    SoftArrivalDecision arrival;
    double ppm{};
};

struct SoftDecision {
    Best candidate;
    SoftRoute route{SoftRoute::Energy};
    double cutoff{};
    std::optional<int> arrival_quarters{};
    std::optional<double> clock_ppm{};
};

SoftDecision select_soft_word(const SoftBanks& banks, bool flat, Snapshot* telemetry = nullptr,
                             const SoftArrivalDecision* arrival = nullptr, double cutoff_multiple = 1.,
                             const SoftClockDecision* clock = nullptr) {
    // The tone-energy and covariance scores are normalized quadratics.
    // Pilot and fixed-phase-model scores are coherent projection powers.
    // These prototype cutoffs are provisional outside the reported fixtures.
    constexpr std::array cutoffs{soft_energy_cutoff, soft_covariance_cutoff, 14., 14.};
    std::array<Best, soft_routes.size()> maxima{};
    for (std::size_t offset = 0; offset < offsets.size(); ++offset) {
        for (std::size_t i = 0; i < soft_routes.size(); ++i) {
            auto best = best_soft_word(banks[offset], soft_routes[i]);
            if (best.score > maxima[i].score) {
                best.coarse_time = offsets[offset];
                maxima[i] = best;
            }
        }
    }
    if (telemetry) {
        for (std::size_t i = 0; i < maxima.size(); ++i) {
            telemetry->soft_branch_words[i] = maxima[i].word;
            telemetry->soft_branch_scores[i] = maxima[i].score;
        }
    }
    const auto index = [](SoftRoute route) { return static_cast<std::size_t>(route); };
    if (arrival) {
        SoftDecision result;
        double best_ratio = -INFINITY;
        const auto consider = [&](Best candidate, SoftRoute route, double scale, std::optional<int> phase = {},
                                  std::optional<double> rate = {}) {
            const double ratio = candidate.score / scale;
            if (candidate.word >= 0 && ratio > best_ratio) {
                best_ratio = ratio;
                result = {candidate, route, cutoff_multiple * scale, phase, rate};
            }
        };
        consider(maxima[index(SoftRoute::Energy)], SoftRoute::Energy, soft_energy_cutoff);
        consider(maxima[index(SoftRoute::Correlated)], SoftRoute::Correlated, soft_covariance_cutoff);
        consider(arrival->candidate, SoftRoute::Correlated, soft_static_arrival_scale, arrival->arrival_quarters);
        if (clock) consider(clock->arrival.candidate, SoftRoute::Correlated, soft_clock_scale,
                            clock->arrival.arrival_quarters, clock->ppm);
        return result;
    }
    const std::array order{SoftRoute::Pilot, flat ? SoftRoute::Flat : SoftRoute::Correlated, SoftRoute::Energy};
    SoftDecision result;
    for (auto route : order) {
        auto& best = maxima[index(route)];
        const auto cutoff = cutoffs[index(route)];
        if (best.word < 0) continue;
        if (best.score > cutoff) return {best, route, cutoff};
        if (result.candidate.word < 0 || best.score / cutoff > result.candidate.score / result.cutoff)
            result = {best, route, cutoff};
    }
    return result;
}

bool accumulate_soft_block(std::span<const Sample> input, const Schedule& schedule, const FloatPlan& plan,
                           const matrix_fsk::CovarianceModel& model, SoftBanks& banks,
                           const HelperPilotChannel* helper, std::size_t input_origin,
                           SoftCaptures* captures = nullptr, SoftArrivalBanks* arrivals = nullptr,
                           SoftClockBanks* clocks = nullptr, double word_midpoint = 0.) {
    for (std::size_t offset = 0; offset < offsets.size(); ++offset)
        if (!accumulate_soft_words(input, schedule, plan, model, offsets[offset], banks[offset], helper, input_origin,
                                   0., captures ? &(*captures)[offset] : nullptr,
                                   arrivals ? &(*arrivals)[offset] : nullptr,
                                   clocks ? std::span((*clocks)[offset]) : std::span<SoftClockArrivalBank>{}, word_midpoint))
            return false;
    return true;
}

SoftArrivalDecision record_soft_arrival(Snapshot& snapshot, const SoftBanks& banks,
                                       SoftArrivalBanks& arrivals, const FloatPlan& plan) {
    SoftArrivalDecision best;
    for (std::size_t offset = 0; offset < offsets.size(); ++offset) {
        auto candidate = best_soft_arrival(banks[offset], arrivals[offset], plan);
        candidate.candidate.coarse_time = offsets[offset];
        if (candidate.candidate.score > best.candidate.score) best = candidate;
        arrivals[offset].clear();
    }
    if (best.candidate.word < 0) return best;
    snapshot.soft_arrival_score = best.candidate.score;
    snapshot.soft_arrival_word = best.candidate.word;
    snapshot.soft_arrival_quarters = best.arrival_quarters;
    return best;
}

SoftClockDecision record_soft_clock(Snapshot& snapshot, const SoftBanks& banks, SoftClockBanks& clocks,
                                    const FloatPlan& plan, SoftArrivalDecision static_arrival) {
    SoftClockDecision best{static_arrival, 0.};
    for (std::size_t offset = 0; offset < offsets.size(); ++offset) {
        for (auto& hypothesis : clocks[offset]) {
            auto candidate = best_soft_arrival(banks[offset], hypothesis.arrival, plan);
            candidate.candidate.coarse_time = offsets[offset];
            if (candidate.candidate.score > best.arrival.candidate.score)
                best = {candidate, hypothesis.ppm};
            hypothesis.clear();
        }
    }
    if (best.arrival.candidate.word < 0) return best;
    snapshot.soft_clock_arrival_score = best.arrival.candidate.score;
    snapshot.soft_clock_arrival_word = best.arrival.candidate.word;
    snapshot.soft_clock_arrival_quarters = best.arrival.arrival_quarters;
    snapshot.soft_clock_ppm = best.ppm;
    return best;
}

void record_soft_projection(TraceBlock& row, const Schedule& schedule, const SoftDecision& decision,
                            const SoftBanks& banks, const SoftCaptures& captures, double block_from_midpoint) {
    const auto index = std::find(offsets.begin(), offsets.end(), decision.candidate.coarse_time) - offsets.begin();
    const auto& capture = captures[index];
    const auto& bank = banks[index];
    const int word = decision.candidate.word;
    const bool pilot = decision.route == SoftRoute::Pilot;
    const double clock = decision.clock_ppm.value_or(0.) * 1e-6;
    row.detector.has_soft_phase = pilot || decision.route == SoftRoute::Flat || decision.arrival_quarters.has_value();
    row.detector.has_soft_spectrum = true;
    if (!decision.arrival_quarters) {
        const auto sum = pilot ? bank.pilot[word] : bank.flat[word];
        row.detector.soft_sum = {float(sum.real()), float(sum.imag())};
    }
    for (int t = 0; t < tones; ++t) {
        for (int p = 0; p < positions; ++p) {
            const double power = capture.fft_power[t][p];
            row.receiver_power_above_noise_db[t * positions + p] = power > 0. ? float(mm::db(power)) : -INFINITY;
        }
        const auto p = schedule.position[t][word];
        auto sample = pilot ? capture.bins[t][p] * capture.pilot_weights[t][p] : capture.bins[t][p];
        if (decision.arrival_quarters) {
            const double sample_from_midpoint = block_from_midpoint + decision.candidate.coarse_time + (t + .5) * nfft;
            const double arrival = static_cast<double>(*decision.arrival_quarters) / soft_arrival_oversampling
                + clock / (1. + clock) * sample_from_midpoint;
            sample *= static_cast<Sample>(std::polar(1., tau * (int(p) - positions / 2) * arrival / nfft));
        }
        row.detector.soft_phase[t] = {sample.real(), sample.imag()};
    }
}

std::complex<double> emitted_at(std::span<const Sample> samples,
                                std::span<const Schedule> schedules, double position,
                                double amplitude = 1.) {
    const double relative = position - pad;
    if (!(relative >= 0. && relative < schedules.size() * nsamples)) return {};
    const int whole = static_cast<int>(position);
    if (position == whole) return samples[whole];
    // Rectangular FSK has an analytic carrier within each cell. Sample that
    // carrier at the displaced coordinate rather than mix adjacent IQ values.
    const int block = static_cast<int>(relative) / nsamples;
    const int cell = (static_cast<int>(relative) - block * nsamples) / nfft;
    const double within = relative - block * nsamples - cell * nfft;
    const auto& schedule = schedules[block];
    const int bin = int(schedule.position[cell][format_word]) - positions / 2;
    const double keyed_phase = format_phase + tau * schedule.quarter_phase[cell] / 4.;
    return std::polar(amplitude, keyed_phase + tau * bin * within / nfft);
}

std::complex<double> shaped_at(std::span<const Sample> samples, double relative) {
    const int size = static_cast<int>(samples.size());
    const int radius = cover_interpolation_radius;
    if (relative <= -radius || relative >= size + radius) return {};
    const int center = static_cast<int>(std::floor(relative));
    if (relative == center) return center >= 0 && center < size ? std::complex<double>(samples[center]) : std::complex<double>{};

    std::complex<double> value{};
    // Windowed sinc evaluates the same sampled waveform for both channel rays.
    // The finite source is extended by zeros at its outer edges.
    for (int i = std::max(0, center - radius + 1); i < std::min(size, center + radius + 1); ++i) {
        const double x = relative - i;
        const double angle = mm::kPi * x / radius;
        const double window = .42 + .5 * std::cos(angle) + .08 * std::cos(2. * angle);
        value += std::complex<double>(samples[i]) * (window * std::sin(mm::kPi * x) / (mm::kPi * x));
    }
    return value;
}

void record_cover_word(CoverRecovery& recovery, int word, bool expects_data = true) {
    if (word == format_word && expects_data) ++recovery.correct;
    else if (word < 0) ++recovery.absent;
    else ++recovery.wrong;
}

double matched_cover_db(const CoverWaveforms& cover, std::span<const Schedule> schedules,
                        const FloatPlan& plan) {
    double tone_power = 0.;
    double noise_power = 0.;
    for (std::size_t block = 0; block < schedules.size(); ++block) {
        for (int cell = 0; cell < tones; ++cell) {
            const auto begin = block * nsamples + cell * nfft;
            const auto bin = fft_bin(schedules[block].position[cell][format_word]);
            std::array<Sample, nfft> aperture;
            std::copy_n(cover.reference.begin() + begin, nfft, aperture.begin());
            fft(aperture, false, plan);
            tone_power += std::norm(aperture[bin]);
            std::copy_n(cover.cover.begin() + begin, nfft, aperture.begin());
            fft(aperture, false, plan);
            noise_power += std::norm(aperture[bin]);
        }
    }
    return 10. * std::log10(noise_power / tone_power);
}

double residual_at_scheduled_bins(std::span<const Sample> received, std::span<const Sample> exact,
                                  const Schedule& schedule, const FloatPlan& plan) {
    double residual_power = 0., exact_power = 0.;
    std::array<Sample, nfft> residual_fft, exact_fft;
    for (int cell = 0; cell < tones; ++cell) {
        const int begin = cell * nfft;
        for (int i = 0; i < nfft; ++i) {
            exact_fft[i] = exact[begin + i];
            residual_fft[i] = received[begin + i] - exact_fft[i];
        }
        fft(residual_fft, false, plan);
        fft(exact_fft, false, plan);
        const auto bin = fft_bin(schedule.position[cell][format_word]);
        residual_power += std::norm(residual_fft[bin]);
        exact_power += std::norm(exact_fft[bin]);
    }
    return 10. * (std::log10(residual_power) - std::log10(exact_power));
}

void isolate_radio_data(std::span<Sample> received, std::array<std::vector<Sample>, 3>& comparisons,
                        const RadioCoverBand& band, std::span<Sample> received_helper = {},
                        std::span<Sample> cover_reference = {}) {
    const auto length = std::bit_ceil(received.size() + 2 * data_filter_radius);
    const FloatPlan plan(length);
    std::vector<Sample> kernel(length), scratch(length);
    const double center = (band.flat_lower_hz + band.flat_upper_hz) / 2. - 1550.;
    const double low_pass = ((band.flat_upper_hz - band.flat_lower_hz) / 2. + 60.) / sample_rate_hz;
    double normalization = 0.;
    for (int tap = -data_filter_radius; tap <= data_filter_radius; ++tap) {
        const double window_phase = mm::kPi * tap / data_filter_radius;
        const double window = .42 + .5 * std::cos(window_phase) + .08 * std::cos(2. * window_phase);
        const double sinc = tap ? std::sin(tau * low_pass * tap) / (mm::kPi * tap) : 2. * low_pass;
        const double weight = window * sinc;
        normalization += weight;
        const auto i = tap >= 0 ? std::size_t(tap) : length - std::size_t(-tap);
        kernel[i] = static_cast<Sample>(weight * std::polar(1., tau * center * tap / sample_rate_hz));
    }
    for (auto& bin : kernel) bin /= static_cast<float>(normalization);
    fft(kernel, false, plan);

    const auto apply = [&](std::span<Sample> stream) {
        if (stream.empty()) return;
        std::copy(stream.begin(), stream.end(), scratch.begin());
        std::fill(scratch.begin() + stream.size(), scratch.end(), Sample{});
        fft(scratch, false, plan);
        for (std::size_t i = 0; i < length; ++i) scratch[i] *= kernel[i];
        fft(scratch, true, plan);
        std::copy_n(scratch.begin(), stream.size(), stream.begin());
    };
    apply(received);
    for (auto& branch : comparisons) apply(branch);
    apply(received_helper);
    apply(cover_reference);
}

struct BlindBand {
    int first{};
    int count{};
};

std::optional<BlindBand> blind_band(const RadioCoverBand& band) {
    // A known DATA allocation is a local input, independent of the waveform epoch.
    if (!std::isfinite(band.flat_lower_hz) || !std::isfinite(band.flat_upper_hz) ||
        !std::isfinite(band.transition_hz) || band.transition_hz < 0. ||
        band.flat_lower_hz < first_frequency_hz || band.flat_upper_hz > wide_radio_cover_band.flat_upper_hz ||
        band.flat_upper_hz <= band.flat_lower_hz) return std::nullopt;
    const double first = (band.flat_lower_hz - first_frequency_hz) / frequency_step_hz;
    const double count = (band.flat_upper_hz - band.flat_lower_hz) / frequency_step_hz;
    if (first != std::floor(first) || count != std::floor(count) || count < 16. ||
        first + count > positions) return std::nullopt;
    return BlindBand{static_cast<int>(first), static_cast<int>(count)};
}

constexpr int blind_left_guard = pad + data_filter_radius;
constexpr auto blind_grid = blind_data_timing_step;
constexpr std::size_t blind_search_group = 2048;
constexpr double blind_coarse_cutoff = 8.5;

std::size_t blind_filtered_ready(std::size_t end) {
    return ((end + blind_search_group - 1) / blind_search_group) * blind_search_group + data_filter_radius;
}

void append_blind_filtered(std::span<const Sample> observed, const RadioCoverBand& band, std::size_t required,
                           std::vector<Sample>& output, ProcessingTelemetry* processing) {
    const auto size = blind_filtered_ready(required) - data_filter_radius;
    const auto prior_size = output.size();
    if (size <= prior_size) return;
    ProcessingAssignment assignment(processing, ProcessingStage::Filter, size - prior_size);
    output.resize(size);
    std::vector<Sample> aperture(blind_search_group + 2 * data_filter_radius);
    std::array<std::vector<Sample>, 3> none;
    for (std::size_t start = prior_size; start < size; start += blind_search_group) {
        const auto left = std::min<std::size_t>(start, data_filter_radius);
        std::copy_n(observed.begin() + start - left, blind_search_group + left + data_filter_radius,
                    aperture.begin() + data_filter_radius - left);
        isolate_radio_data(aperture, none, band);
        std::copy_n(aperture.begin() + data_filter_radius, blind_search_group, output.begin() + start);
    }
}

BlindToneMap blind_tone_map(const Schedule& schedule) {
    BlindToneMap map;
    for (int t = 0; t < tones; ++t)
        for (int word = 0; word < words; ++word)
            map.bins[t][word] = static_cast<std::uint16_t>(fft_bin(schedule.position[t][word]));
    return map;
}

struct BlindDataFit { std::size_t start{}; double frequency_hz{}; };

BlindDataFit refine_blind_data(std::span<const Sample> input, const BlindToneMap& map, const BlindDataPeak& peak,
                              ProcessingTelemetry* processing) {
    ProcessingAssignment assignment(processing, ProcessingStage::Fine);
    const auto left = std::min(blind_grid, peak.start - blind_left_guard);
    const auto first = peak.start - left;
    const auto last = peak.start + blind_grid;
    const auto choices = last - first + 1;
    std::array<std::complex<double>, nfft + 2 * blind_grid + 1> prefix{};
    std::array<double, 2 * blind_grid + 1> evidence{};
    BlindDataFit best{peak.start, peak.frequency_hz};
    double best_energy = -INFINITY;
    for (int cell = -7; cell <= 7; ++cell) {
        const double frequency = peak.frequency_hz + .25 * cell;
        evidence.fill(0.);
        for (int tone = 0; tone < tones; ++tone) {
            const auto step = std::polar(1., -tau * (double(map.bins[tone][peak.word]) / nfft +
                                                    frequency / sample_rate_hz));
            auto phase = std::complex<double>(1.);
            const auto begin = input.begin() + first + tone * nfft;
            for (std::size_t i = 0; i < nfft + choices - 1; ++i) {
                prefix[i + 1] = prefix[i] + std::complex<double>(begin[i]) * phase;
                phase *= step;
            }
            for (std::size_t i = 0; i < choices; ++i) evidence[i] += std::norm(prefix[i + nfft] - prefix[i]);
        }
        const auto best_time = std::max_element(evidence.begin(), evidence.begin() + choices);
        if (*best_time > best_energy) {
            best_energy = *best_time;
            best = {first + static_cast<std::size_t>(best_time - evidence.begin()), frequency};
        }
    }
    return best;
}

SoftDecision best_blind_word(const SoftBanks& banks, bool flat, double cutoff_multiple) {
    SoftDecision result;
    double best_ratio = -INFINITY;
    for (std::size_t aperture = 0; aperture < offsets.size(); ++aperture) {
        for (const auto& [route, scale] : {
                std::pair{SoftRoute::Energy, soft_energy_cutoff},
                flat ? std::pair{SoftRoute::Flat, 14.} : std::pair{SoftRoute::Correlated, soft_covariance_cutoff},
                std::pair{SoftRoute::Pilot, 14.}}) {
            auto candidate = best_soft_word(banks[aperture], route);
            const double ratio = candidate.score / scale;
            if (candidate.word < 0 || !(ratio > best_ratio)) continue;
            candidate.coarse_time = offsets[aperture];
            result = {candidate, route, scale * cutoff_multiple};
            best_ratio = ratio;
        }
    }
    return result;
}

double observe_blind_spectrum(std::span<const Sample> input, const FloatPlan& plan, TraceBlock& row,
                              BlindBand band = {0, positions}) {
    if (input.size() < nsamples) return 0.;
    std::array<double, tones> floors{};
    std::array<Sample, nfft> spectrum;
    std::array<float, positions> power;
    for (int t = 0; t < tones; ++t) {
        std::copy_n(input.begin() + t * nfft, nfft, spectrum.begin());
        fft(spectrum, false, plan);
        for (int p = 0; p < positions; ++p) power[p] = std::norm(spectrum[fft_bin(p)]);
        auto ordered = power;
        floors[t] = quantile(std::span(ordered).subspan(band.first, band.count), band.count / 2) / std::log(2.);
        const auto floor = std::max(floors[t], std::numeric_limits<double>::min());
        for (int p = 0; p < positions; ++p)
            row.receiver_power_above_noise_db[t * positions + p] = power[p] > 0. ? float(mm::db(power[p] / floor)) : -INFINITY;
    }
    const double floor = std::accumulate(floors.begin(), floors.end(), 0.) / tones;
    const double scale = std::sqrt(std::max(floor, std::numeric_limits<double>::min()) / nfft);
    for (int i = 0; i < nfft; ++i)
        row.detector.input_i_code[i] = static_cast<std::int8_t>(
            std::clamp(std::round(double(input[i].real()) / (.45 * scale)), -7., 7.));
    row.detector.has_input = row.detector.has_spectrum = true;
    return floor;
}

void show_blind_preview(std::span<const Sample> input, Trace& trace, const FloatPlan& plan) {
    for (std::size_t begin = 0; begin + nsamples <= input.size(); begin += nsamples) {
        auto& row = trace.blocks.emplace_back();
        row.row_start_seconds = double(begin) / sample_rate_hz;
        row.score_ready_seconds = trace.duration_seconds;
        const auto floor = observe_blind_spectrum(input.subspan(begin, nsamples), plan, row);
        if (begin == 0 && floor > 0.) trace.noise_floor_bin_dbfs = mm::db(floor / (nfft * nfft));
    }
    if (trace.blocks.empty()) trace.blocks.emplace_back();
}

bool check_data_isolation() {
    constexpr std::array audio_hz{550., 950., 1475., 2268.75, 2800.};
    std::array<Sample, 2 * nfft> samples{};
    const auto tone = [](double f, int i) {
        return std::polar(1., tau * (f - 1550.) * i / sample_rate_hz);
    };
    for (int i = 0; i < 2 * nfft; ++i)
        for (const double f : audio_hz) samples[i] += static_cast<Sample>(tone(f, i));
    std::array<std::vector<Sample>, 3> no_comparisons;
    isolate_radio_data(samples, no_comparisons, shared_radio_cover_band);

    bool accepted = true;
    for (const double f : audio_hz) {
        std::complex<double> projection{};
        for (int i = nfft / 2; i < 3 * nfft / 2; ++i)
            projection += std::complex<double>(samples[i]) * std::conj(tone(f, i));
        const double magnitude = std::abs(projection) / nfft;
        const bool data = f >= shared_radio_cover_band.flat_lower_hz && f < shared_radio_cover_band.flat_upper_hz;
        accepted &= data ? std::abs(magnitude - 1.) < .02 : magnitude < 1e-4;
    }
    return accepted;
}
}

bool check_analytic_sampling() {
    std::array schedules{Schedule(0, 0xaa6218f2), Schedule(1, 0xaa6218f2)};
    constexpr std::array<int, 3> bins{0, -176, 175};
    for (std::size_t cell = 0; cell < bins.size(); ++cell) {
        schedules[0].position[cell][format_word] = bins[cell] + positions / 2;
        schedules[0].quarter_phase[cell] = static_cast<int>(cell);
    }
    schedules[1].position[0][format_word] = positions / 2;
    schedules[1].quarter_phase[0] = 3;
    std::vector<Sample> emitted(2 * nsamples + 2 * pad);
    for (int block = 0; block < 2; ++block)
        transmit(emitted, pad + block * nsamples, schedules[block], format_word,
                 10. * std::log10(double(nsamples)), false, format_phase, 0.);

    bool valid = true;
    for (std::size_t cell = 0; cell < bins.size(); ++cell) {
        const auto cell_start = pad + cell * nfft;
        const double phase_start = format_phase + tau * double(cell) / 4.;
        const double angular = tau * bins[cell] / nfft;
        valid &= emitted_at(emitted, schedules, cell_start + 5.) == std::complex<double>(emitted[cell_start + 5]);
        for (const auto& [offset, rate] : {std::pair{.5, 1.}, std::pair{0., 1. / 1.0001}}) {
            std::complex<double> projection{};
            for (int n = 1; n < nfft; ++n) {
                const double within = n * rate - offset;
                projection += emitted_at(emitted, schedules, cell_start + within)
                    * std::polar(1., -angular * n * rate);
            }
            valid &= std::abs(projection / double(nfft - 1)
                - std::polar(1., phase_start - angular * offset)) < 1e-10;
        }
    }
    const double transition = pad + nfft;
    valid &= std::abs(emitted_at(emitted, schedules, transition - .25) - std::polar(1., format_phase)) < 1e-10;
    valid &= std::abs(emitted_at(emitted, schedules, transition + .25)
        - std::polar(1., format_phase + tau / 4. - tau * 176 * .25 / nfft)) < 1e-10;
    valid &= std::abs(emitted_at(emitted, schedules, pad + nsamples + .25)
        - std::polar(1., format_phase + 3. * tau / 4.)) < 1e-10;
    valid &= emitted_at(emitted, schedules, pad - .25) == std::complex<double>{}
        && std::abs(emitted_at(emitted, schedules, pad + 2 * nsamples - .25)) > .99999
        && emitted_at(emitted, schedules, pad + 2 * nsamples) == std::complex<double>{};
    return valid && check_data_isolation();
}

bool capture(Scenario scenario, Snapshot& snapshot, std::string* error, ProcessingTelemetry* processing) {
    snapshot = {};
    snapshot.scenario = scenario;
    if (scenario == Scenario::Missing) {
        snapshot.decision = Decision::Unscored;
        return true;
    }

    std::optional<ProcessingAssignment> waveform(std::in_place, processing, ProcessingStage::Waveform);
    constexpr Cutoffs cut{per_tone_cutoff, per_tone_cutoff, coherent_cutoff};
    const int trial_index = scenario == Scenario::CoherentWeak ? 14 : 2;
    Trial trial(0x3ab067, trial_index);
    const unsigned ordinal =
        scenario == Scenario::Quiet || scenario == Scenario::TxLoopback
            ? 0U
            : trial.ordinal;
    const Schedule schedule(ordinal, 0xaa6218f2);
    std::vector<Sample> samples;
    if (scenario == Scenario::Quiet) {
        mm::Rng rng(0x129e1f, 0);
        samples = noise(nsamples + 2 * pad, rng);
    } else if (scenario == Scenario::TxLoopback) {
        mm::Rng rng(0x4d4154524958ULL, 0);
        samples = noise(nsamples + 2 * pad, rng);
        transmit(samples, pad, schedule, format_word, 40., false, format_phase, 0.);
        snapshot.source_block_energy_db = 40.;
    } else {
        samples = trial.samples;
        snapshot.source_block_energy_db = 18.;
        mm::Rng rf(0x2ee71, trial_index);
        const double cycles = rf.next() % 2 ? -.25 : .25;
        if (scenario == Scenario::CoherentWeak) {
            transmit(samples, pad + trial.alignment, schedule, trial.word, 18., false,
                     trial.phase, trial.echo_phase, 2., cycles);
        } else {
            mm::Rng reset(0x29f14, trial_index);
            transmit(samples, pad + trial.alignment, schedule, trial.word, 18., false,
                     trial.phase, trial.echo_phase, 2., cycles, &reset);
        }
    }

    waveform.reset();
    ProcessingAssignment assignment(processing, ProcessingStage::Fine);
    const FloatPlan plan(nfft);
    ReplayTelemetry replay{&snapshot, {}, {}};
    const auto start = std::chrono::steady_clock::now();
    const auto scores = search_banks<1>(samples, schedule, plan, false, true, nullptr,
        nullptr, nullptr, nullptr, nullptr, &replay)[0];
    snapshot.search_seconds = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - start).count();
    snapshot.per_tone_score = scores.original.score;
    snapshot.coherent_score = scores.coherent.score;
    snapshot.per_tone_word = scores.original.word;
    snapshot.coherent_word = scores.coherent.word;
    snapshot.cutoff_per_tone = per_tone_cutoff;
    snapshot.cutoff_coherent = coherent_cutoff;
    snapshot.source_seed = scenario == Scenario::Quiet ? 0x129e1fULL :
                           scenario == Scenario::TxLoopback ? 0x4d4154524958ULL : 0x3ab067ULL;
    snapshot.public_ordinal = ordinal;
    snapshot.per_tone_available = scores.original.word >= 0;
    snapshot.coherent_available = scores.coherent.word >= 0;
    snapshot.has_energy = snapshot.per_tone_available;
    snapshot.has_energy_spectrum = snapshot.per_tone_available;
    snapshot.has_coherent = snapshot.coherent_available;
    snapshot.has_coherent_spectrum = snapshot.coherent_available;
    snapshot.has_spectrum = snapshot.has_energy_spectrum || snapshot.has_coherent_spectrum;
    snapshot.energy_position.fill(-1);
    snapshot.coherent_position.fill(-1);
    if (snapshot.per_tone_available)
        for (int t = 0; t < tones; ++t)
            snapshot.energy_position[t] = schedule.position[t][scores.original.word];
    if (snapshot.coherent_available)
        for (int t = 0; t < tones; ++t)
            snapshot.coherent_position[t] = schedule.position[t][scores.coherent.word];

    const auto joint = joint_word(scores, cut);
    if (!joint) {
        snapshot.decision = Decision::Unscored;
        if (error) *error = "Native reference detector could not score the deterministic input.";
        return false;
    }
    snapshot.winning_word = *joint;
    if (scenario == Scenario::CoherentWeak &&
        (*joint != int(trial.word) || scores.original.score > cut.per_tone ||
         scores.coherent.score <= cut.coherent || scores.coherent.word != int(trial.word))) {
        if (error) *error = "The fixed coherent scenario no longer exercises coherent-only correct admission.";
        return false;
    }
    if (scenario == Scenario::PhaseResetWeak &&
        (*joint != int(trial.word) || scores.original.score <= cut.per_tone ||
         scores.coherent.score > cut.coherent || scores.original.word != int(trial.word))) {
        if (error) *error = "The fixed phase-reset scenario no longer exercises the per-tone fallback.";
        return false;
    }
    if (scenario == Scenario::TxLoopback) {
        snapshot.loopback_word = *joint;
        snapshot.loopback_decision = *joint >= 0
            ? (scores.original.score > cut.per_tone ? Decision::PerToneAccepted : Decision::CoherentAccepted)
            : Decision::ScoredAbsent;
    }
    if (*joint >= 0) {
        if (snapshot.per_tone_available && scores.original.score > cut.per_tone) {
            snapshot.decision = Decision::PerToneAccepted;
            snapshot.display_track = TrackKind::PerToneWinner;
        } else {
            snapshot.decision = Decision::CoherentAccepted;
            snapshot.display_track = TrackKind::CoherentWinner;
        }
    } else {
        snapshot.decision = Decision::ScoredAbsent;
        snapshot.display_track = TrackKind::None;
    }

    if (scenario == Scenario::TxLoopback) {
        if (*joint != format_word) {
            if (error) *error = "The local transmit reference did not pass its native loopback search.";
            return false;
        }
        snapshot.decision = Decision::TransmitExpectation;
        snapshot.display_track = TrackKind::TransmitTruth;
        for (int t = 0; t < tones; ++t) {
            snapshot.tx_position[t] = schedule.position[t][format_word];
            snapshot.tx_phase_quarter_turn[t] = schedule.quarter_phase[t];
        }
        snapshot.has_tx = true;
    }
    snapshot.has_spectrum = true;
    snapshot.has_energy_spectrum = snapshot.per_tone_available;
    snapshot.has_coherent_spectrum = snapshot.coherent_available;
    snapshot.has_energy = snapshot.per_tone_available;
    snapshot.has_coherent = snapshot.coherent_available;
    snapshot.coherent_raw = replay.coherent.raw;
    snapshot.coherent_corrected = replay.coherent.corrected;
    snapshot.coherent_window_sum = replay.coherent.window_sum;
    return true;
}

void render_blind_fsk_block(std::uint64_t ordinal, std::uint64_t key, int word,
                            std::span<IqSample> output, const RadioCoverBand& band) {
    const auto geometry = blind_band(band);
    if (!geometry || output.size() != nsamples || word < -1 || word >= words)
        throw std::invalid_argument("Invalid blind Matrix FSK waveform geometry.");
    std::fill(output.begin(), output.end(), Sample{});
    if (word >= 0) {
        const Schedule schedule(ordinal, key, 1, geometry->first, geometry->count);
        transmit(output, 0, schedule, word, mm::db(nsamples), false, format_phase, 0.);
    }
}

std::complex<double> sample_blind_waveform(std::span<const IqSample> input, double position) {
    return shaped_at(input, position);
}

bool receive_blind_fsk(std::span<const IqSample> observed, const BlindReceiverConfig& config,
                       BlindReception& result, Trace* display, std::string* error, ProcessingTelemetry* processing) {
    const auto started = std::chrono::steady_clock::now();
    result = {};
    if (error) error->clear();
    const auto geometry = blind_band(config.band);
    // Bound the unscaled FFT power before squaring it in float.
    const double max_iq = std::sqrt(double(std::numeric_limits<float>::max())) / (4. * nfft);
    const auto valid_input = [max_iq](Sample sample) {
        return std::abs(sample.real()) <= max_iq && std::abs(sample.imag()) <= max_iq;
    };
    if (!geometry || observed.size() > 8 * nsamples || config.first_ordinal_hypotheses < 1 ||
        config.first_ordinal_hypotheses > 32 || config.lowest_first_ordinal >
            std::numeric_limits<std::uint64_t>::max() - config.first_ordinal_hypotheses - 8 ||
        !std::isfinite(config.maximum_data_start_seconds) || config.maximum_data_start_seconds < .1 ||
        config.maximum_data_start_seconds > 40. || !std::isfinite(config.maximum_data_carrier_hz) ||
        config.maximum_data_carrier_hz < 0. || config.maximum_data_carrier_hz > 30. ||
        !std::isfinite(config.assumed_delay_seconds) || config.assumed_delay_seconds < 0. ||
        config.assumed_delay_seconds > tone_duration_seconds || !std::isfinite(config.assumed_diffuse_width_hz) ||
        config.assumed_diffuse_width_hz < 0. || config.assumed_diffuse_width_hz > 100. ||
        !std::isfinite(config.cutoff_multiple) || config.cutoff_multiple < 1. || config.cutoff_multiple > 1e6 ||
        !std::all_of(observed.begin(), observed.end(), valid_input)) {
        if (error) *error = "Blind reception requires a bounded capture, safe finite IQ and a valid public search profile.";
        return false;
    }

    BlindWordSearch word_search(config.compute, processing);
    const auto search_failed = [&] {
        if (word_search.failure().empty()) return false;
        if (error) *error = word_search.failure();
        return true;
    };
    if (search_failed()) return false;

    {
        ProcessingAssignment assignment(processing, ProcessingStage::Helper);
        result.helper = acquire_blind_helper(observed, config.helper);
    }
    const double helper_work = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    const FloatPlan plan(nfft);
    if (display) {
        display->blocks.clear();
        display->source = TransmissionSource::ModeledReceiver;
        display->duration_seconds = double(observed.size()) / sample_rate_hz;
        display->row_origin_seconds = 0.;
        display->blind.emplace();
        if (const auto& lock = result.helper) {
            auto& summary = *display->blind;
            summary.helper_detected = true;
            summary.acquisition_seconds = double(lock->ready_sample) / sample_rate_hz + helper_work;
            summary.carrier_hz = lock->carrier_hz;
            summary.clock_ppm = lock->clock_ppm;
            summary.clock_reliable = lock->clock_reliable;
        }
    }

    // Search and refine DATA independently in a declared chronological interval.
    // Neither the Helper edge nor its differential sample-clock fit enters this path.
    std::vector<Sample> filtered;
    filtered.reserve(observed.size());
    const auto acquisition_bank = [&] {
        std::vector<BlindToneMap> maps;
        maps.reserve(config.first_ordinal_hypotheses);
        for (unsigned i = 0; i < config.first_ordinal_hypotheses; ++i)
            maps.push_back(blind_tone_map(Schedule(config.lowest_first_ordinal + i, config.key, 1,
                                                   geometry->first, geometry->count)));
        return std::make_shared<const BlindToneBank>(std::move(maps));
    }();
    const auto maps = acquisition_bank->maps();

    const bool flat = config.assumed_delay_seconds == 0. && config.assumed_diffuse_width_hz == 0.;
    const auto pilot_guard = static_cast<std::size_t>(helper_pilot_lookahead_samples(config.assumed_diffuse_width_hz));
    const matrix_fsk::CovarianceModel covariance(tone_duration_seconds, frequency_step_hz, config.assumed_diffuse_width_hz,
        config.assumed_delay_seconds, positions, diffuse_covariance_lags(config.assumed_diffuse_width_hz, tone_duration_seconds));
    struct ScoreWorkspace {
        explicit ScoreWorkspace(bool display)
            : banks(std::make_unique<SoftBanks>()),
              projections(display ? std::make_unique<SoftCaptures>() : nullptr),
              data(nsamples + 2 * blind_left_guard) {}

        std::unique_ptr<SoftBanks> banks;
        std::unique_ptr<SoftCaptures> projections;
        std::vector<Sample> data;
    };
    ScoreWorkspace unaided(display);
    std::optional<ScoreWorkspace> aiding;
    std::array<std::vector<Sample>, 3> no_comparisons;
    std::vector<Sample> pilot_input;
    Calendar calendar;
    double last_display_time = 0.;
    double pending_search_time = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    const auto charge_search = [&](std::size_t samples, auto work_started) {
        if (display) {
            const double work = std::chrono::duration<double>(std::chrono::steady_clock::now() - work_started).count();
            last_display_time = std::max(last_display_time, double(samples) / sample_rate_hz) + work;
            pending_search_time += work;
        }
    };
    if (display) last_display_time = pending_search_time;

    const auto score_slot = [&](std::size_t slot, std::uint64_t ordinal, BlindDataFit fit, std::size_t ready,
                                std::optional<int> acquire_word) {
        const auto score_started = std::chrono::steady_clock::now();
        const auto begin = fit.start - blind_left_guard;
        const auto end = begin + unaided.data.size();
        if (end > observed.size()) return false;
        ready = std::max(ready, end);
        const auto& lock = result.helper;
        const double center = fit.start + nsamples / 2.;
        const bool helper_causal = config.enable_helper_assistance && lock && lock->ready_sample <= ready;
        const double center_frequency = helper_causal ?
            lock->carrier_hz + lock->drift_hz_per_s * (center - lock->onset_samples) / sample_rate_hz :
            fit.frequency_hz;
        const bool can_assist = helper_causal && std::abs(center_frequency - fit.frequency_hz) <= 1.5;
        const auto pilot_end = std::min(ready, fit.start + nsamples + pilot_guard);
        const Schedule schedule(ordinal, config.key, 1, geometry->first, geometry->count);
        const auto score = [&](ScoreWorkspace& workspace, bool with_helper) {
            ProcessingAssignment assignment(processing, ProcessingStage::Fine);
            const auto corrected = [&](std::size_t i) {
                double t = (double(i) - center) / sample_rate_hz;
                double frequency = fit.frequency_hz;
                if (with_helper) {
                    t = (double(i) - lock->onset_samples) / sample_rate_hz;
                    frequency = lock->carrier_hz + .5 * lock->drift_hz_per_s * t;
                }
                return static_cast<Sample>(std::complex<double>(observed[i]) * std::polar(1., -tau * t * frequency));
            };
            std::optional<HelperPilotChannel> pilot;
            if (with_helper && (lock->onset_observed || config.assumed_delay_seconds == 0.)) {
                const auto pilot_begin = fit.start - pad;
                pilot_input.resize(pilot_end - pilot_begin);
                for (std::size_t i = 0; i < pilot_input.size(); ++i) pilot_input[i] = corrected(pilot_begin + i);
                const HelperPilotReference reference{double(fit.start) - lock->onset_samples,
                    1. + (lock->clock_reliable ? lock->clock_ppm * 1e-6 : 0.), true};
                pilot = estimate_helper_pilot_channel(pilot_input, pad, config.assumed_delay_seconds,
                                                     config.assumed_diffuse_width_hz, reference);
                if (pilot) result.pilot_apertures += pilot->accepted_apertures() + pilot->accepted_long_apertures();
            }
            for (std::size_t i = 0; i < workspace.data.size(); ++i) workspace.data[i] = corrected(begin + i);
            isolate_radio_data(workspace.data, no_comparisons, config.band);
            const auto input = std::span(workspace.data).subspan(data_filter_radius, nsamples + 2 * pad);
            *workspace.banks = {};
            const bool scored = accumulate_soft_block(input, schedule, plan, covariance, *workspace.banks,
                pilot ? &*pilot : nullptr, 0, workspace.projections.get());
            return scored ? best_blind_word(*workspace.banks, flat, config.cutoff_multiple) : SoftDecision{};
        };

        const auto admitted = [&](const SoftDecision& candidate) {
            return candidate.candidate.word >= 0 && candidate.candidate.score > candidate.cutoff &&
                   (!acquire_word || candidate.candidate.word == *acquire_word);
        };
        const auto relative_score = [](const SoftDecision& candidate) {
            return candidate.candidate.word >= 0 ? candidate.candidate.score / candidate.cutoff : 0.;
        };
        auto best = score(unaided, false);
        auto* winner = &unaided;
        if (can_assist) {
            if (!aiding) aiding.emplace(display);
            ++result.assisted_trials;
            const auto assisted = score(*aiding, true);
            // Keep a valid independent DATA decision when an optional pair recommends another word.
            const bool compatible = !admitted(best) || assisted.candidate.word == best.candidate.word;
            const bool preferable = admitted(assisted) != admitted(best) ? admitted(assisted) :
                                    relative_score(assisted) > relative_score(best);
            if (compatible && preferable) {
                best = assisted;
                winner = &*aiding;
            }
        }
        const bool accepted = admitted(best);
        const double ratio = relative_score(best) * config.cutoff_multiple;
        result.maximum_score_ratio = std::max(result.maximum_score_ratio, ratio);
        if (acquire_word && !accepted) {
            charge_search(ready, score_started);
            return false;
        }

        BlindReceipt receipt;
        receipt.slot = slot;
        receipt.ordinal = ordinal;
        receipt.sample_ready = ready;
        receipt.score_ratio = ratio;
        const auto previous_completions = calendar.completions;
        if (best.candidate.word < 0) {
            calendar.unscored();
        } else {
            receipt.decision = accepted ? Decision::SoftAccepted : Decision::ScoredAbsent;
            receipt.word = accepted ? best.candidate.word : -1;
            calendar.accept(accepted);
        }
        receipt.completed = calendar.completions > previous_completions;
        result.receipts.push_back(receipt);

        if (display) {
            ProcessingAssignment assignment(processing, ProcessingStage::Readout);
            auto& row = display->blocks.emplace_back();
            row.row_start_seconds = double(fit.start) / sample_rate_hz;
            row.completed_message = receipt.completed;
            auto& detector = row.detector;
            detector.decision = detector.loopback_decision = receipt.decision;
            detector.winning_word = detector.loopback_word = receipt.word;
            detector.public_ordinal = ordinal;
            const auto window = std::span(winner->data).subspan(blind_left_guard, nsamples);
            const auto floor = observe_blind_spectrum(window, plan, row, *geometry);
            if (slot == 0 && floor > 0.) display->noise_floor_bin_dbfs = mm::db(floor / (nfft * nfft));
            if (best.candidate.word >= 0) {
                detector.soft_available = true;
                detector.soft_detector = static_cast<SoftDetector>(best.route);
                detector.soft_score = best.candidate.score;
                detector.soft_cutoff = best.cutoff;
                detector.soft_timing_samples = best.candidate.coarse_time;
                record_soft_projection(row, schedule, best, *winner->banks, *winner->projections, 0.);
                for (int tone = 0; tone < tones; ++tone)
                    detector.soft_position[tone] = schedule.position[tone][best.candidate.word];
                if (accepted) detector.display_track = TrackKind::SoftWinner;
            }
            charge_search(ready, score_started);
            detector.search_seconds = std::exchange(pending_search_time, 0.);
            row.score_ready_seconds = last_display_time;
        }
        return true;
    };

    const auto maximum_start = static_cast<std::size_t>(config.maximum_data_start_seconds * sample_rate_hz);
    BlindDataFit track;
    for (std::size_t first = blind_grid; first <= maximum_start; first += blind_search_group) {
        const auto last = std::min(maximum_start, first + blind_search_group - blind_grid);
        const auto end = last + nsamples + blind_grid;
        const auto ready = blind_filtered_ready(end);
        if (ready > observed.size()) break;
        const auto work_started = std::chrono::steady_clock::now();
        append_blind_filtered(observed, config.band, end, filtered, processing);
        result.ordinal_trials += maps.size();
        const auto peak = search_blind_data(filtered, maps, first, last, config.maximum_data_carrier_hz,
                                            processing, &word_search, acquisition_bank);
        if (search_failed()) return false;
        if (peak && (!result.maximum_acquisition_score || peak->score > *result.maximum_acquisition_score))
            result.maximum_acquisition_score = peak->score;
        if (!peak || peak->score < blind_coarse_cutoff) {
            charge_search(ready, work_started);
            continue;
        }
        const auto& map = maps[peak->ordinal_index];
        const auto fit = refine_blind_data(filtered, map, *peak, processing);
        const auto ordinal = config.lowest_first_ordinal + peak->ordinal_index;
        charge_search(ready, work_started);
        if (!score_slot(0, ordinal, fit, ready, peak->word)) continue;
        result.data_onset_samples = double(fit.start);
        result.data_ready_sample = result.receipts.front().sample_ready;
        result.first_ordinal = ordinal;
        track = fit;
        if (display) {
            display->row_origin_seconds = double(fit.start) / sample_rate_hz;
            auto& report = *display->blind;
            report.data_onset_seconds = display->row_origin_seconds;
            report.data_acquisition_seconds = last_display_time;
        }
        break;
    }

    if (result.first_ordinal) {
        for (std::size_t slot = 1; !calendar.completions; ++slot) {
            const auto ordinal = *result.first_ordinal + slot;
            const auto expected = track.start + nsamples;
            const auto end = expected + nsamples + blind_grid;
            const auto ready = blind_filtered_ready(end);
            if (ready > observed.size()) break;
            const auto work_started = std::chrono::steady_clock::now();
            append_blind_filtered(observed, config.band, end, filtered, processing);
            auto fit = BlindDataFit{expected, track.frequency_hz};
            const auto map = blind_tone_map(Schedule(ordinal, config.key, 1, geometry->first, geometry->count));
            ++result.ordinal_trials;
            const auto candidate = search_blind_data(filtered, std::span(&map, 1), expected, expected,
                                                     config.maximum_data_carrier_hz, processing, &word_search);
            if (search_failed()) return false;
            if (candidate && candidate->score >= blind_coarse_cutoff)
                fit = refine_blind_data(filtered, map, *candidate, processing);
            charge_search(ready, work_started);
            if (!score_slot(slot, ordinal, fit, ready, {})) break;
            track.start = result.receipts.back().word < 0 ? expected : fit.start;
            if (result.receipts.back().word >= 0) track.frequency_hz = fit.frequency_hz;
        }
    }

    if (display) {
        display->blind->first_ordinal = result.first_ordinal;
        display->duration_seconds = std::max(display->duration_seconds, last_display_time);
        if (display->blocks.empty()) {
            ProcessingAssignment assignment(processing, ProcessingStage::Readout);
            show_blind_preview(observed, *display, plan);
        }
    }
    result.processing_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    return true;
}

bool simulate_blind_fsk(SimulationProfile profile, const SimulationSettings& settings, Trace& trace, std::string* error,
                        ProcessingTelemetry* processing) {
    if (!settings.radio_power || settings.label_copies != 2) {
        if (error) *error = "Blind FSK simulation uses a radio power setting and two label copies.";
        return false;
    }
    const auto started = std::chrono::steady_clock::now();
    const auto layout = radio_layout(*settings.radio_power);
    const auto reference = settings_for(profile);
    BlindReceiverConfig receiver;
    receiver.compute = settings.blind_compute;
    receiver.band = layout.cover_band;
    receiver.assumed_delay_seconds = reference.delayed_path_seconds;
    receiver.assumed_diffuse_width_hz = reference.diffuse_doppler_width_hz;

    BlindScenario scenario;
    scenario.channel = settings;
    scenario.radio = *settings.radio_power;
    scenario.seed = 0xcbb772a6587d3750ULL;
    mm::Rng draw(scenario.seed, 2);
    scenario.helper_lead_seconds = settings.helper_lead_seconds;
    const double lead = scenario.radio.beacon == BeaconMode::Off ? 0. : settings.helper_lead_seconds;
    scenario.onset_samples = sample_rate_hz * (std::max(2., lead + 1.) + 7. * draw.uniform());
    scenario.first_ordinal = draw.next() % receiver.first_ordinal_hypotheses;
    scenario.key = receiver.key;
    scenario.words[0] = static_cast<int>(draw.next() % words);
    scenario.words[1] = (scenario.words[0] + 1 + static_cast<int>(draw.next() % (words - 1))) % words;
    if (scenario.radio.beacon == BeaconMode::BeaconOnly) scenario.emission = BlindEmission::BeaconOnly;
    if (scenario.radio.beacon == BeaconMode::Off) scenario.emission = BlindEmission::DataWithoutHelper;
    if (scenario.radio.beacon == BeaconMode::WithIdleFsk) scenario.key ^= 0x2bb04336db70f8e3ULL;

    BlindCapture capture;
    {
        ProcessingAssignment assignment(processing, ProcessingStage::Waveform);
        if (!render_blind_capture(scenario, capture, error)) return false;
    }
    Trace rendered;
    rendered.profile = profile;
    rendered.settings = settings;
    BlindReception reception;
    if (!receive_blind_fsk(capture.iq, receiver, reception, &rendered, error, processing)) return false;
    rendered.radio_drive = capture.radio_drive;
    rendered.blind->clipped_samples = capture.clip_count;
    rendered.compute_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    trace = std::move(rendered);
    return true;
}

SimulationSettings settings_for(SimulationProfile profile) {
    // Named, bounded exploratory settings. The delayed path is an illustrative
    // equal-gain two-ray model; its Doppler value is ray separation, not RMS spread.
    switch (profile) {
    case SimulationProfile::Flat:
        return {26., .02, 0., 0., 0., 0., 0., 0.};
    case SimulationProfile::Moderate:
        return {26., .05, .015, .0002, 24., 30., .0025, 1.5625};
    case SimulationProfile::Stressed:
        return {20., .1, .04, .001, -40., -100., .006, 6.25};
    case SimulationProfile::DiffuseModerate:
        return {26., .02, 0., 0., 0., 0., .001, 0., 0., .5};
    case SimulationProfile::DiffuseDisturbed:
        return {26., .02, 0., 0., 0., 0., .002, 0., 0., 1.};
    }
    return {};
}

bool simulate(TransmissionSource source, SimulationProfile profile, Trace& trace,
              std::string* error) {
    return simulate(source, profile, settings_for(profile), trace, error);
}

bool simulate(TransmissionSource source, SimulationProfile profile,
              const SimulationSettings& settings, Trace& trace, std::string* error,
              const CoverRecoveryFixture* fixture, ProcessingTelemetry* processing) {
    trace = {};
    trace.source = source;
    trace.profile = profile;
    trace.settings = settings;
    const bool full_evidence = !fixture || fixture->evidence == SimulationEvidence::Full;
    const bool calibration = fixture && fixture->evidence == SimulationEvidence::Calibration;
    const bool receipts_only = fixture && fixture->evidence == SimulationEvidence::WordReceipts;
    const double cover_fraction = settings.cover_fraction;
    const auto* radio = settings.radio_power ? &*settings.radio_power : nullptr;
    if (!(cover_fraction >= 0. && cover_fraction < 1.) ||
        ((radio || cover_fraction > 0.) && source != TransmissionSource::ModeledReceiver) ||
        (radio && cover_fraction != 0.)) {
        if (error) *error = "Use one power model at a time with the modeled receiver.";
        return false;
    }
    RadioPowerPlan power_plan;
    const auto layout = radio ? radio_layout(*radio) : RadioLayout{};
    const auto& band = layout.cover_band;
    if (radio && !resolve_radio_power(*radio, power_plan, error, band.observer_bins())) return false;
    const bool cover_enabled = radio && power_plan.cover_mw > 0.;
    const bool shared_band = radio && power_plan.pilot_reference_mw > 0.;
    const bool shaped_source = cover_fraction > 0. || cover_enabled || shared_band;
    const bool suppress_fsk = fixture && fixture->suppress_fsk;
    if (suppress_fsk && (shaped_source || source != TransmissionSource::ModeledReceiver)) {
        if (error) *error = "The matched unassisted null requires Helper and cover off.";
        return false;
    }
    if (suppress_fsk) power_plan.fsk_mw = 0.;
    const bool keyed_cover = cover_enabled && full_evidence && fixture && fixture->estimate_cover && settings.diffuse_doppler_width_hz == 0.;
    const bool expects_data = !suppress_fsk && (!radio || radio_sends_data(radio->beacon));
    const bool emits_fsk = !suppress_fsk && (!radio || radio_sends_fsk(radio->beacon));
    const int first_position = shared_band ? static_cast<int>((band.flat_lower_hz - first_frequency_hz) / frequency_step_hz) : 0;
    const int available_positions = static_cast<int>((band.flat_upper_hz - band.flat_lower_hz) / frequency_step_hz);
    if (!(std::isfinite(trace.settings.noise_variance_per_complex_sample) &&
          trace.settings.noise_variance_per_complex_sample >= minimum_simulation_noise_variance &&
          trace.settings.noise_variance_per_complex_sample <= 1.)) {
        if (error) *error = "Simulation noise variance must be in [1e-30, 1] complex sample-power units.";
        return false;
    }

    // FullOutput models the ideal direct receiver reference for the generated
    // full-amplitude waveform. Its receiver has reference AWGN, but never the
    // selected profile's path impairments. ModeledReceiver applies the profile.
    SimulationSettings channel = trace.settings;
    if (source == TransmissionSource::FullOutput) {
        channel.block_energy_over_noise_db = 10. * (std::log10(double(nsamples)) -
            std::log10(channel.noise_variance_per_complex_sample));
        channel.oscillator_offset_hz = 0.;
        channel.oscillator_drift_hz_per_second = 0.;
        channel.arrival_offset_samples = 0.;
        channel.sample_clock_error_ppm = 0.;
        channel.delayed_path_seconds = 0.;
        channel.doppler_separation_hz = 0.;
        channel.diffuse_doppler_width_hz = 0.;
        channel.receiver_strategy = ReceiverStrategy::Automatic;
    }
    if (!(std::isfinite(channel.block_energy_over_noise_db) &&
          std::isfinite(channel.oscillator_offset_hz) &&
          std::isfinite(channel.oscillator_drift_hz_per_second) &&
          std::isfinite(channel.arrival_offset_samples) &&
          std::isfinite(channel.sample_clock_error_ppm) &&
          std::isfinite(channel.delayed_path_seconds) &&
          std::isfinite(channel.doppler_separation_hz) &&
          std::isfinite(channel.diffuse_doppler_width_hz) && channel.diffuse_doppler_width_hz >= 0. &&
          (channel.diffuse_doppler_width_hz == 0. || channel.doppler_separation_hz == 0.) &&
          channel.delayed_path_seconds >= 0. && channel.doppler_separation_hz >= 0.)) {
        if (error) *error = "Simulation channel settings must be finite and physically bounded.";
        return false;
    }
    trace.settings = channel;

    constexpr unsigned maximum_bench_copies = 256;
    const unsigned maximum_copies = shaped_source ? 8U :
        (receipts_only ? maximum_bench_copies : maximum_unassisted_label_copies);
    if (!std::has_single_bit(channel.label_copies) || channel.label_copies < 2 ||
        channel.label_copies > maximum_copies ||
        (channel.label_copies != 2 &&
         (channel.receiver_strategy == ReceiverStrategy::ToneEnergy ||
          channel.receiver_strategy == ReceiverStrategy::Joint || keyed_cover || calibration))) {
        if (error) *error = "Use 2, 4, or 8 label copies, or 16, 32, or 64 with Helper and cover off. Repeated words require soft combining.";
        return false;
    }
    const std::size_t word_blocks = channel.label_copies / 2;
    const std::size_t active_blocks = std::max<std::size_t>(2, word_blocks);
    const std::size_t active_samples = active_blocks * nsamples;
    const bool diffuse_calibration_geometry =
        (channel.diffuse_doppler_width_hz == .5 && channel.delayed_path_seconds == .001) ||
        (channel.diffuse_doppler_width_hz == 1. && channel.delayed_path_seconds == .002);
    const bool nominal_pilot_grid = channel.arrival_offset_samples == 0. &&
        channel.sample_clock_error_ppm == 0. && channel.oscillator_offset_hz == 0. &&
        channel.oscillator_drift_hz_per_second == 0.;
    const bool tested_receiver_profile = diffuse_calibration_geometry &&
        nominal_pilot_grid && ((shared_band && available_positions == 128) ||
                              (!shaped_source && available_positions == positions));
    const bool soft_enabled = word_blocks > 1 ||
        (source == TransmissionSource::ModeledReceiver &&
         (channel.receiver_strategy == ReceiverStrategy::Soft ||
          (channel.receiver_strategy == ReceiverStrategy::Automatic && tested_receiver_profile && !keyed_cover)));
    const bool estimate_pilots = soft_enabled && shared_band && nominal_pilot_grid;
    const double receiver_delay = fixture && fixture->receiver_delay_seconds
        ? *fixture->receiver_delay_seconds : channel.delayed_path_seconds;
    if (!(receiver_delay >= 0. && receiver_delay <= nsamples / double(sample_rate_hz))) {
        if (error) *error = "The declared DATA receiver delay exceeds its bounded aperture.";
        return false;
    }
    auto arrival_cutoff = fixture ? fixture->static_arrival_cutoff_multiple : std::nullopt;
    auto clock_cutoff = fixture ? fixture->wide_clock_cutoff_multiple : std::nullopt;
    if (!arrival_cutoff && !(fixture && fixture->use_nominal_soft_admission) &&
        source == TransmissionSource::ModeledReceiver && !shaped_source && channel.label_copies == 32 &&
        channel.receiver_strategy == ReceiverStrategy::Automatic &&
        channel.diffuse_doppler_width_hz == .5 && receiver_delay == .001) {
        arrival_cutoff = moderate_static_arrival_cutoff;
        if (!fixture) clock_cutoff = automatic_wide_clock_cutoff;
    }
    if (clock_cutoff) arrival_cutoff = clock_cutoff;
    const bool search_wide_clock = clock_cutoff || (fixture && fixture->search_wide_sample_clock);
    const bool search_sample_clock = search_wide_clock || (fixture && fixture->search_sample_clock);
    const bool search_static_arrival = arrival_cutoff || search_sample_clock || (fixture && fixture->search_static_arrival);
    if (search_static_arrival && (shaped_source || !soft_enabled || calibration ||
                                  source != TransmissionSource::ModeledReceiver)) {
        if (error) *error = "Arrival-phase search requires a complete clean modeled soft word.";
        return false;
    }
    if (arrival_cutoff && (!std::isfinite(*arrival_cutoff) || *arrival_cutoff < 1.)) {
        if (error) *error = "The arrival-phase cutoff multiplier must be finite and at least one.";
        return false;
    }

    const int filter_guard = shared_band ? data_filter_radius : 0;
    const int fit_guard = keyed_cover ? static_cast<int>(cover_cancellation_lookahead_samples) : 0;
    const int pilot_guard = estimate_pilots ? helper_pilot_lookahead_samples(channel.diffuse_doppler_width_hz) : 0;
    const int right_guard = pad + filter_guard + fit_guard + pilot_guard;
    constexpr double block_seconds = nsamples / double(matrix_detector_mockup::sample_rate_hz);
    const double delay_samples = channel.delayed_path_seconds * matrix_detector_mockup::sample_rate_hz;
    const double clock_fraction = channel.sample_clock_error_ppm * 1e-6;
    if ((source == TransmissionSource::ModeledReceiver &&
         std::abs(channel.block_energy_over_noise_db) > 80.) ||
        std::abs(channel.oscillator_offset_hz) > matrix_detector_mockup::sample_rate_hz / 2. ||
        std::abs(channel.oscillator_drift_hz_per_second) > 100. ||
        std::abs(clock_fraction) > .01 || delay_samples > nsamples ||
        channel.doppler_separation_hz > matrix_detector_mockup::sample_rate_hz / 2. ||
        channel.diffuse_doppler_width_hz > 100. ||
        std::abs(channel.arrival_offset_samples) > nsamples) {
        if (error) *error = "Simulation timing effects exceed the bounded experimental profile.";
        return false;
    }
    const double receiver_sample_rate = matrix_detector_mockup::sample_rate_hz * (1. + clock_fraction);
    const double source_step = 1. / (1. + clock_fraction);
    const bool interpolate_cover = shaped_source && (clock_fraction != 0. ||
        std::floor(channel.arrival_offset_samples) != channel.arrival_offset_samples ||
        std::floor(delay_samples) != delay_samples);
    double modeled_endpoint = active_samples;
    if (source == TransmissionSource::ModeledReceiver) {
        const double support = interpolate_cover ? cover_interpolation_radius : 0.;
        modeled_endpoint = (active_samples + channel.arrival_offset_samples + delay_samples + support) / source_step
            + filter_guard;
        modeled_endpoint = std::max(double(active_samples), modeled_endpoint);
    }
    // A search aperture may begin 64 samples before a public boundary.
    // Allow two fully quiet complete words after that left support.
    const double quiet_horizon = modeled_endpoint +
        (source == TransmissionSource::ModeledReceiver && soft_enabled && !shaped_source ? pad : 0);
    const auto blocks = (static_cast<std::size_t>(std::ceil(quiet_horizon / (word_blocks * nsamples))) + 2)
        * word_blocks;
    if (blocks < 4 || blocks > 4 * word_blocks + 3) {
        if (error) *error = "Simulation channel tail exceeds the bounded public-word trace.";
        return false;
    }
    trace.modeled_source_end_seconds = modeled_endpoint / matrix_detector_mockup::sample_rate_hz;
    const auto wall_start = std::chrono::steady_clock::now();
    std::optional<ProcessingAssignment> waveform(std::in_place, processing, ProcessingStage::Waveform);

    // Keep the whole continuous source and receive stream, including enough
    // delayed-path tail and guard for the final score aperture.
    const size_t count = blocks * nsamples + pad + right_guard + 2;
    const size_t receive_count = calibration ? nsamples + pad + right_guard + 2 : count;
    const size_t comparison_count = active_samples + pad + right_guard;
    std::vector<Sample> emitted(source == TransmissionSource::FullOutput ? count : active_samples + pad);
    const FloatPlan plan(nfft);
    const double energy_db = channel.block_energy_over_noise_db;
    constexpr std::uint64_t receiver_key = 0xaa6218f2;
    const std::uint64_t waveform_key = radio && radio->beacon == BeaconMode::WithIdleFsk
        ? 0x69646c652d66736bULL : receiver_key;
    std::vector<Schedule> emitted_schedules;
    emitted_schedules.reserve(active_blocks);
    const double fsk_scale = radio && !shaped_source ? std::sqrt(power_plan.fsk_reference_mw) : 1.;
    const double source_energy_db = 10. * std::log10(double(nsamples) * fsk_scale * fsk_scale);
    for (std::size_t block = 0; block < active_blocks; ++block) {
        emitted_schedules.emplace_back(block, waveform_key, 1, first_position, available_positions);
        if (emits_fsk || shaped_source)
            transmit(emitted, pad + block * nsamples, emitted_schedules.back(), format_word, source_energy_db,
                     false, format_phase, 0.);
    }
    auto active = std::span(emitted).subspan(pad, active_samples);
    CoverWaveforms cover;
    std::vector<Sample> local_cover;
    HelperBeacon helper;
    std::vector<Sample> beacon_background;
    std::array<std::vector<Sample>, 3> comparison;
    double tone_gain = 1.;
    if (radio && shaped_source) {
        const NoiseCoverBand cover_band{(band.flat_lower_hz + band.flat_upper_hz) / 2. - 1550.,
                                       (band.flat_upper_hz - band.flat_lower_hz) / 2., band.transition_hz};
        CoverSession session;
        CoverKey fixture_key{};
        CoverNonce fixture_nonce{};
        if (cover_enabled) {
            if (fixture) {
                mm::Rng bytes(fixture->seed, 0x636f7665722d6b65ULL);
                for (auto& byte : fixture_key) byte = static_cast<unsigned char>(bytes.next());
                for (auto& byte : fixture_nonce) byte = static_cast<unsigned char>(bytes.next());
                if (!new_cover_session(session, fixture_key, fixture_nonce, error)) return false;
            } else if (!new_cover_session(session, error)) return false;
        }
        if (!make_calibrated_noise_cover(active, power_plan.fsk_reference_mw, power_plan.cover_mw,
                                         cover, error, cover_enabled ? &session : nullptr, cover_band)) return false;
        if (keyed_cover) {
            CoverSession wrong_session;
            const CoverSession* receive_session = &session;
            if (fixture && (fixture->fault == CoverFixtureFault::WrongKey || fixture->fault == CoverFixtureFault::WrongNonce)) {
                if (fixture->fault == CoverFixtureFault::WrongKey) fixture_key[0] ^= 1U;
                else fixture_nonce[0] ^= 1U;
                if (!new_cover_session(wrong_session, fixture_key, fixture_nonce, error)) return false;
                receive_session = &wrong_session;
            }
            std::vector<Sample> reference;
            if (!regenerate_cover_reference(active.size(), cover_band, *receive_session, reference, error)) return false;
            const auto reference_start = pad + (fixture && fixture->fault == CoverFixtureFault::WrongCalendar ? 1024 : 0);
            local_cover.resize(count);
            std::copy(reference.begin(), reference.end(), local_cover.begin() + reference_start);
        }
        const auto& base = emits_fsk ? cover.combined : cover.cover;
        if (!make_helper_beacon(base, power_plan, helper, error)) return false;
        beacon_background.resize(active.size());
        for (std::size_t i = 0; i < active.size(); ++i) {
            cover.combined[i] += helper.samples[i];
            beacon_background[i] = helper.samples[i] + cover.cover[i];
            active[i] = emits_fsk ? cover.combined[i] : beacon_background[i];
        }
        if (full_evidence) {
            comparison[0].resize(comparison_count);
            if (keyed_cover) {
                comparison[1].resize(comparison_count);
                comparison[2].resize(comparison_count);
            }
        }
        auto& report = trace.radio_power.emplace();
        report.active_words = static_cast<unsigned>(active_blocks / word_blocks);
        report.plan = power_plan;
        report.high_pilot_mw = helper.high_pilot_mw;
        report.low_pilot_mw = helper.low_pilot_mw;
        report.auxiliary_mean_mw = helper.auxiliary_mean_mw;
        report.auxiliary_peak_mw = helper.auxiliary_peak_mw;
        report.pilot_peak_mw = helper.pilot_peak_mw;
        report.pilot_admitted = helper.pilot_admitted;
        report.first_fsk_hz = first_frequency_hz + first_position * frequency_step_hz;
        report.fsk_positions = available_positions;
        report.helper_placement_ok = layout.helper_placement_ok;
        if (shared_band && full_evidence) {
            report.placement_stray_db = layout.sampled_stray_db;
            const auto stray = measure_helper_stray(helper, band, power_plan.fsk_reference_mw);
            report.emitted_stray_db = stray.actual_db;
            report.legacy_aux_stray_db = stray.legacy_mix_db;
        }
        report.mean_mw = std::accumulate(active.begin(), active.end(), 0.,
            [](double sum, Sample sample) { return sum + std::norm(std::complex<double>(sample)); }) / active.size();
        if (power_plan.cover_mw > 0.) report.matched_cover_db = matched_cover_db(cover, emitted_schedules, plan);
    } else if (radio) {
        auto& report = trace.radio_power.emplace();
        report.plan = power_plan;
        report.active_words = static_cast<unsigned>(active_blocks / word_blocks);
        report.first_fsk_hz = first_frequency_hz;
        report.fsk_positions = available_positions;
        report.helper_placement_ok = true;
        report.mean_mw = std::accumulate(active.begin(), active.end(), 0.,
            [](double sum, Sample sample) { return sum + std::norm(std::complex<double>(sample)); }) / active.size();
    } else if (cover_fraction > 0.) {
        if (!make_noise_cover(active, cover_fraction, cover, error)) return false;
        std::copy(cover.combined.begin(), cover.combined.end(), active.begin());
        auto& report = trace.noise_cover.emplace();
        report.reference_power = cover.reference_mean_power;
        report.combined_power = cover.combined_mean_power;
        report.tone_power = cover.tone_mean_power;
        report.cover_power = cover.cover_mean_power;
        report.peak_to_mean_db = 10. * std::log10(cover.peak_magnitude * cover.peak_magnitude / cover.combined_mean_power);
        tone_gain = std::sqrt(cover.tone_mean_power / cover.reference_mean_power);
        for (auto& branch : comparison) branch.resize(comparison_count);
    }
    double peak_power = 0.;
    for (auto sample : emitted) peak_power = std::max(peak_power, std::norm(std::complex<double>(sample)));
    trace.tx_peak = std::sqrt(peak_power);
    if (trace.radio_power) trace.radio_power->peak_mw = peak_power;
    if (radio && !shared_band && emits_fsk && full_evidence) {
        trace.radio_drive = estimate_radio_drive(active, power_plan,
            shaped_source ? RadioPeakModel::ShapedBurst : RadioPeakModel::Sampled);
        if (!trace.radio_drive) {
            if (error) *error = "The emitted FSK and cover exceed the modeled radio power range.";
            return false;
        }
    }

    const double variance = channel.noise_variance_per_complex_sample;
    const auto noise_seed = fixture ? fixture->seed : 0x6d61747269785458ULL;
    mm::Rng noise_rng(noise_seed, 0);
    auto received = noise(receive_count, noise_rng);
    const auto awgn = source == TransmissionSource::FullOutput ? received : std::vector<Sample>{};
    datapump::modem::detail::SpreadRay spread(
        receiver_sample_rate, channel.doppler_separation_hz, 0x7261792d74726163ULL);
    auto cover_spread = spread;
    auto helper_spread = spread;
    std::vector<Sample> received_helper(shared_band && full_evidence ? receive_count : 0);
    std::optional<DiffuseChannel> diffuse;
    if (channel.diffuse_doppler_width_hz > 0.)
        diffuse.emplace(channel.diffuse_doppler_width_hz, noise_seed ^ 0x646966667573652dULL);
    const bool two_rays = delay_samples > 0. || channel.doppler_separation_hz > 0.;
    const auto cancellation_mismatch = std::polar(1., mm::kPi / 18.);
    const double noise_gain = std::sqrt(variance);
    const double receive_gain = source == TransmissionSource::FullOutput ? 1. :
        std::sqrt(variance * mm::undb(channel.block_energy_over_noise_db) /
                  (nsamples * (radio ? power_plan.fsk_reference_mw : 1.)));
    for (size_t i = 0; i < receive_count; ++i) {
        const double elapsed = (double(i) - pad) / receiver_sample_rate;
        std::complex<double> value;
        const auto thermal = noise_gain * std::complex<double>(received[i]);
        if (source == TransmissionSource::FullOutput) {
            value = emitted[i];
        } else if (emits_fsk || shaped_source) {
            const double position = pad + source_step * (double(i) - pad) - channel.arrival_offset_samples;
            if (!shaped_source && diffuse &&
                (position < pad || position >= pad + active_samples + delay_samples)) {
                received[i] = static_cast<Sample>(thermal);
                continue;
            }
            const double phase = tau * (channel.oscillator_offset_hz * elapsed +
                .5 * channel.oscillator_drift_hz_per_second * elapsed * elapsed);
            const auto rotation = std::polar(1., phase);
            const auto gains = diffuse ? diffuse->at(elapsed) : std::array<std::complex<double>, 2>{};
            const auto propagate = [&](datapump::modem::detail::SpreadRay& ray, std::complex<double> direct,
                                       std::complex<double> delayed) {
                if (diffuse) return rotation * (.7071067811865475244 * (gains[0] * direct + gains[1] * delayed));
                return rotation * (two_rays ? ray.process(direct, delayed) : direct);
            };
            if (shaped_source) {
                const double relative = position - pad;
                const auto direct = shaped_at(active, relative);
                const auto delayed = delay_samples > 0. ? shaped_at(active, relative - delay_samples) : direct;
                value = propagate(spread, direct, delayed);
                if (!received_helper.empty()) {
                    const auto helper_direct = shaped_at(helper.samples, relative);
                    const auto helper_delayed = delay_samples > 0. ? shaped_at(helper.samples, relative - delay_samples) : helper_direct;
                    const auto component = propagate(helper_spread, helper_direct, helper_delayed);
                    received_helper[i] = static_cast<Sample>(receive_gain * component);
                }
                if (i < comparison[0].size()) {
                    const auto direct_cover = shaped_at(cover.cover, relative);
                    const auto delayed_cover = delay_samples > 0. ? shaped_at(cover.cover, relative - delay_samples) : direct_cover;
                    const auto known_cover = propagate(cover_spread, direct_cover, delayed_cover);
                    const auto tone = value - known_cover;
                    comparison[0][i] = static_cast<Sample>(receive_gain * tone / tone_gain + thermal);
                    if (!comparison[1].empty()) {
                        comparison[1][i] = static_cast<Sample>(receive_gain * tone + thermal);
                        comparison[2][i] = static_cast<Sample>(receive_gain * (value - known_cover * cancellation_mismatch) + thermal);
                    }
                }
            } else {
                const auto direct = emitted_at(emitted, emitted_schedules, position, fsk_scale);
                const auto delayed = delay_samples > 0.
                    ? emitted_at(emitted, emitted_schedules, position - delay_samples, fsk_scale) : direct;
                value = propagate(spread, direct, delayed);
            }
        }
        received[i] = static_cast<Sample>(receive_gain * value + thermal);
    }

    waveform.reset();
    trace.noise_floor_bin_dbfs = 10. * (std::log10(variance) - std::log10(double(nfft)));

    constexpr Cutoffs cut{per_tone_cutoff, per_tone_cutoff, coherent_cutoff};
    const bool energy_decision = channel.receiver_strategy == ReceiverStrategy::ToneEnergy;
    const bool flat_soft = channel.delayed_path_seconds == 0. && channel.diffuse_doppler_width_hz == 0. &&
        channel.doppler_separation_hz == 0. && channel.oscillator_offset_hz == 0. &&
        channel.oscillator_drift_hz_per_second == 0. && channel.sample_clock_error_ppm == 0.;
    std::optional<matrix_fsk::CovarianceModel> covariance;
    std::optional<HelperPilotChannel> pilot;
    double pilot_seconds = 0.;
    if (soft_enabled) {
        const double width = channel.diffuse_doppler_width_hz > 0.
            ? channel.diffuse_doppler_width_hz : channel.doppler_separation_hz;
        using Covariance = matrix_fsk::CovarianceModel;
        std::size_t lags = Covariance::default_lag;
        if (!shaped_source && source == TransmissionSource::ModeledReceiver && channel.diffuse_doppler_width_hz > 0.) {
            lags = diffuse_covariance_lags(width, tone_duration_seconds);
        }
        if (fixture && fixture->receiver_covariance_lag) {
            lags = *fixture->receiver_covariance_lag;
            if (lags > Covariance::maximum_supported_lag) {
                if (error) *error = "The experimental covariance lag exceeds its bounded support.";
                return false;
            }
        }
        covariance.emplace(tone_duration_seconds, frequency_step_hz, width,
                           receiver_delay, positions, lags);
        if (estimate_pilots) {
            ProcessingAssignment assignment(processing, ProcessingStage::Helper);
            const auto start = std::chrono::steady_clock::now();
            pilot = estimate_helper_pilot_channel(received, pad, receiver_delay, channel.diffuse_doppler_width_hz);
            pilot_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        }
    }
    const auto* helper_channel = pilot ? &*pilot : nullptr;
    if (trace.radio_power) {
        trace.radio_power->energy_decision = energy_decision && !soft_enabled;
        trace.radio_power->soft_decision = soft_enabled;
    }
    const auto admitted_word = [energy_decision, &cut](const BankResult& scores) -> std::optional<int> {
        if (!energy_decision) return joint_word(scores, cut);
        if (scores.original.word < 0) return std::nullopt;
        return scores.original.score > cut.per_tone ? scores.original.word : -1;
    };
    if (shared_band) {
        for (std::size_t block = 0; full_evidence && !soft_enabled && block < active_blocks; ++block) {
            ProcessingAssignment assignment(processing, ProcessingStage::Readout);
            const Schedule schedule(block, receiver_key, 1, first_position, available_positions);
            const auto input = std::span(received).subspan(block * nsamples, nsamples + 2 * pad);
            const auto unfiltered = admitted_word(score_banks(input, schedule, plan, false, true));
            if (!unfiltered) {
                if (error) *error = "Native detector did not score the whole-band DATA comparison.";
                return false;
            }
            record_cover_word(trace.radio_power->wideband_input, *unfiltered, expects_data);
        }
        // Center the finite filter on these recorded samples. Account for its
        // right support before exposing a receiver receipt in replay time.
        {
            ProcessingAssignment assignment(processing, ProcessingStage::Filter, received.size());
            isolate_radio_data(received, comparison, band, received_helper, local_cover);
        }
        const double helper_energy = std::accumulate(received_helper.begin(), received_helper.end(), 0.,
            [](double sum, Sample sample) { return sum + std::norm(std::complex<double>(sample)); });
        const double nominal_data_energy = receive_gain * receive_gain * power_plan.fsk_reference_mw * active_samples;
        trace.radio_power->received_stray_db = helper_energy > 0. ? 10. * std::log10(helper_energy / nominal_data_energy)
                                                                 : -std::numeric_limits<double>::infinity();
    }
    if (keyed_cover) {
        ProcessingAssignment assignment(processing, ProcessingStage::Readout);
        auto& report = *trace.radio_power;
        for (int block = 0; block < 2; ++block) {
            const Schedule schedule(block, receiver_key, 1, first_position, available_positions);
            const auto input = std::span(received).subspan(block * nsamples, nsamples + 2 * pad);
            const auto raw_word = joint_word(score_banks(input, schedule, plan, false, true), cut);
            if (!raw_word) {
                if (error) *error = "Native detector did not score the uncancelled IQ comparison.";
                return false;
            }
            record_cover_word(report.uncancelled, *raw_word, expects_data);
        }
        const auto difference_energy = [&] {
            double energy = 0.;
            for (int i = pad; i < pad + 2 * nsamples; ++i)
                energy += std::norm(std::complex<double>(received[i]) - std::complex<double>(comparison[1][i]));
            return energy;
        };
        const double raw_cover_energy = difference_energy();
        const auto fit_start = std::chrono::steady_clock::now();
        auto& fit = report.cancellation.emplace();
        if (!cancel_received_cover(received, local_cover, fit)) {
            if (error) *error = "Keyed cover fit received invalid IQ or reference samples.";
            return false;
        }
        report.cancellation_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - fit_start).count();
        const double residual = difference_energy();
        if (raw_cover_energy > 0.) report.measured_cancellation_db = 10. * (std::log10(raw_cover_energy) - std::log10(residual));
    }
    Calendar calendar;
    std::unique_ptr<SoftBanks> soft_banks;
    std::unique_ptr<SoftCaptures> soft_captures;
    if (soft_enabled) soft_banks = std::make_unique<SoftBanks>();
    if (soft_enabled && full_evidence) soft_captures = std::make_unique<SoftCaptures>();
    std::optional<FloatPlan> arrival_plan;
    std::unique_ptr<SoftArrivalBanks> arrival_banks;
    std::unique_ptr<SoftClockBanks> clock_banks;
    if (search_static_arrival) {
        arrival_plan.emplace(soft_arrival_fft_size);
        arrival_banks = std::make_unique<SoftArrivalBanks>();
    }
    if (search_sample_clock) {
        clock_banks = std::make_unique<SoftClockBanks>();
        for (auto& aperture : *clock_banks) {
            if (search_wide_clock) {
                aperture.resize(wide_clock_hypotheses - 1);
                std::size_t index = 0;
                for (int ppm = -wide_clock_limit_ppm; ppm <= wide_clock_limit_ppm; ppm += wide_clock_step_ppm)
                    if (ppm != 0) aperture[index++].ppm = ppm;
            } else {
                aperture.resize(2);
                aperture[0].ppm = -30.;
                aperture[1].ppm = 30.;
            }
        }
    }
    bool complete_observation = true;
    const auto scored_blocks = calibration ? std::size_t{1} : blocks;
    trace.blocks.reserve(receipts_only ? scored_blocks / word_blocks : scored_blocks);
    auto pending_row = receipts_only ? std::make_unique<TraceBlock>() : nullptr;
    double last_receipt = 0.;
    for (std::size_t block = 0; block < scored_blocks; ++block) {
        ProcessingAssignment assignment(processing, ProcessingStage::Fine);
        const bool word_pending = (block + 1) % word_blocks != 0;
        auto& row = receipts_only && word_pending ? *pending_row : trace.blocks.emplace_back();
        row.transmitted = block < active_blocks;
        row.row_start_seconds = block * block_seconds;
        row.detector.scenario = row.transmitted ? Scenario::TxLoopback : Scenario::Quiet;
        row.detector.public_ordinal = static_cast<std::uint32_t>(block);
        row.detector.source_seed = noise_seed;
        row.detector.source_block_energy_db = row.transmitted ? energy_db : 0.;
        row.detector.received_noise_variance = variance;
        const Schedule schedule(block, receiver_key, 1, first_position, available_positions);
        const auto input = std::span(received).subspan(block * nsamples, nsamples + 2 * pad);
        if (source == TransmissionSource::FullOutput) {
            const auto span_size = nsamples + 2 * pad;
            fill_tx_monitor_power(std::span(awgn).subspan(block * nsamples, span_size),
                                  std::span(emitted).subspan(block * nsamples, span_size),
                                  row.transmitted ? &schedule : nullptr, format_word, plan,
                                  variance, row.tx_monitor_power_above_noise_db);
        }
        ReplayTelemetry replay{&row.detector, {}, {}};
        replay.receiver_power_above_noise_db = &row.receiver_power_above_noise_db;
        replay.noise_bin_power = nfft * variance;
        const auto score_start = std::chrono::steady_clock::now();
        const bool compare_legacy = full_evidence || !soft_enabled || (shaped_source && word_blocks == 1);
        const auto scores = compare_legacy
            ? search_banks<1>(input, schedule, plan, false, true, nullptr, nullptr, nullptr,
                nullptr, nullptr, full_evidence ? &replay : nullptr)[0]
            : BankResult{};
        row.detector.search_seconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - score_start).count();
        row.detector.per_tone_score = scores.original.score;
        row.detector.coherent_score = scores.coherent.score;
        row.detector.per_tone_word = scores.original.word;
        row.detector.coherent_word = scores.coherent.word;
        row.detector.cutoff_per_tone = per_tone_cutoff;
        row.detector.cutoff_coherent = coherent_cutoff;
        row.detector.per_tone_available = scores.original.word >= 0;
        row.detector.coherent_available = scores.coherent.word >= 0;
        row.detector.has_energy = full_evidence && row.detector.per_tone_available;
        row.detector.has_energy_spectrum = row.detector.has_energy;
        row.detector.has_coherent = full_evidence && row.detector.coherent_available;
        row.detector.has_coherent_spectrum = row.detector.has_coherent;
        row.detector.has_spectrum = full_evidence;
        row.detector.has_input = full_evidence;
        row.detector.energy_position.fill(-1);
        row.detector.coherent_position.fill(-1);
        if (row.detector.per_tone_available)
            for (int t = 0; t < tones; ++t)
                row.detector.energy_position[t] = schedule.position[t][scores.original.word];
        if (row.detector.coherent_available)
            for (int t = 0; t < tones; ++t)
                row.detector.coherent_position[t] = schedule.position[t][scores.coherent.word];
        row.detector.coherent_raw = replay.coherent.raw;
        row.detector.coherent_corrected = replay.coherent.corrected;
        row.detector.coherent_window_sum = replay.coherent.window_sum;
        row.detector.word_pending = word_pending;
        std::optional<int> word;
        if (soft_banks) {
            const double midpoint = (block - block % word_blocks + .5 * word_blocks) * nsamples;
            complete_observation &= accumulate_soft_block(input, schedule, plan, *covariance, *soft_banks,
                helper_channel, block * nsamples, row.detector.word_pending ? nullptr : soft_captures.get(),
                arrival_banks.get(), clock_banks.get(), midpoint);
            if (!row.detector.word_pending) {
                if (complete_observation) {
                    SoftArrivalDecision arrival;
                    if (arrival_banks) arrival = record_soft_arrival(row.detector, *soft_banks, *arrival_banks, *arrival_plan);
                    SoftClockDecision clock;
                    if (clock_banks) clock = record_soft_clock(row.detector, *soft_banks, *clock_banks, *arrival_plan, arrival);
                    const auto soft = select_soft_word(*soft_banks, flat_soft, &row.detector,
                        arrival_cutoff ? &arrival : nullptr, arrival_cutoff.value_or(1.), clock_cutoff ? &clock : nullptr);
                    if (soft.candidate.word >= 0) {
                        row.detector.soft_available = true;
                        row.detector.soft_detector = soft.clock_ppm ? SoftDetector::ClockArrivalCovariance
                            : soft.arrival_quarters ? SoftDetector::ArrivalCovariance : static_cast<SoftDetector>(soft.route);
                        row.detector.soft_score = soft.candidate.score;
                        row.detector.soft_cutoff = soft.cutoff;
                        row.detector.soft_timing_samples = soft.candidate.coarse_time;
                        word = soft.candidate.score > soft.cutoff ? soft.candidate.word : -1;
                        if (soft_captures) record_soft_projection(row, schedule, soft, *soft_banks, *soft_captures,
                                                                 block * nsamples - midpoint);
                        for (int t = 0; t < tones; ++t)
                            row.detector.soft_position[t] = schedule.position[t][soft.candidate.word];
                    }
                } else {
                    if (arrival_banks) for (auto& arrival : *arrival_banks) arrival.clear();
                    if (clock_banks) for (auto& aperture : *clock_banks)
                        for (auto& hypothesis : aperture) hypothesis.clear();
                }
                *soft_banks = {};
                complete_observation = true;
            }
        } else {
            word = admitted_word(scores);
        }
        if (!word && !soft_enabled) {
            if (error) *error = "Native detector did not produce a score for a simulated block.";
            return false;
        }
        row.detector.search_seconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - score_start).count();
        row.detector.winning_word = word.value_or(-1);
        row.detector.loopback_word = word.value_or(-1);
        if (trace.noise_cover && row.transmitted && word) record_cover_word(trace.noise_cover->received, *word);
        if (trace.radio_power && row.transmitted && word) {
            auto& report = *trace.radio_power;
            record_cover_word(report.received, *word, expects_data);
            if (word_blocks == 1 && compare_legacy) {
                record_cover_word(report.energy_only, scores.original.score > cut.per_tone ? scores.original.word : -1, expects_data);
                record_cover_word(report.coherent_only, scores.coherent.score > cut.coherent ? scores.coherent.word : -1, expects_data);
            }
        }
        const auto prior_completions = calendar.completions;
        if (!word) {
            if (!row.detector.word_pending) calendar.unscored();
        } else if (*word >= 0) {
            row.detector.loopback_decision = soft_enabled ? Decision::SoftAccepted : scores.original.score > cut.per_tone
                ? Decision::PerToneAccepted : Decision::CoherentAccepted;
            row.detector.decision = row.detector.loopback_decision;
            row.detector.display_track = soft_enabled ? TrackKind::SoftWinner : scores.original.score > cut.per_tone
                ? TrackKind::PerToneWinner : TrackKind::CoherentWinner;
            calendar.accept(true);
        } else {
            row.detector.loopback_decision = Decision::ScoredAbsent;
            row.detector.decision = Decision::ScoredAbsent;
            row.detector.display_track = TrackKind::None;
            calendar.accept(false);
        }
        row.completed_message = calendar.completions > prior_completions;
        if (source == TransmissionSource::FullOutput && row.transmitted) {
            row.detector.decision = Decision::TransmitExpectation;
            row.detector.display_track = TrackKind::TransmitTruth;
            row.detector.has_tx = true;
            for (int t = 0; t < tones; ++t) {
                row.detector.tx_position[t] = schedule.position[t][format_word];
                row.detector.tx_phase_quarter_turn[t] = schedule.quarter_phase[t];
            }
        }
        const double support_ready = (block + 1) * block_seconds +
            double(right_guard) / matrix_detector_mockup::sample_rate_hz;
        const double search_elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - score_start).count();
        // This is a burst experiment. Charge the measured full fit once, at
        // the first receipt, so precomputation cannot hide receiver work.
        const double fit_elapsed = block == 0 ? pilot_seconds +
            (keyed_cover ? trace.radio_power->cancellation_seconds : 0.) : 0.;
        row.score_ready_seconds = std::max(last_receipt, support_ready) + search_elapsed + fit_elapsed;
        last_receipt = row.score_ready_seconds;
    }
    ProcessingAssignment diagnostics(full_evidence && (radio || shaped_source) ? processing : nullptr,
                                     ProcessingStage::Readout);
    if (radio && !shaped_source) {
        auto& report = *trace.radio_power;
        report.no_cover = report.received;
        if (full_evidence) {
            // Observer exposures remain 10.24 s. Limit the spectral snapshot
            // for long clean transmissions to the first two 64-tone blocks.
            const std::vector<Sample> background(std::min(active.size(), 2 * std::size_t(nsamples)));
            report.initial_spectrum_only = active.size() > background.size();
            if (!measure_radio_observers(background, active.first(background.size()), emits_fsk, power_plan.fsk_reference_mw,
                                          energy_db, band.flat_lower_hz - 1550., band.flat_upper_hz - 1550.,
                                          report.observers, error)) return false;
        }
    } else if (shaped_source && full_evidence) {
        const auto results = trace.radio_power ? std::array{&trace.radio_power->no_cover,
            &trace.radio_power->exact_subtraction, &trace.radio_power->phase_error}
            : std::array{&trace.noise_cover->reference, &trace.noise_cover->exact_subtraction, &trace.noise_cover->phase_error};
        auto comparison_bank = soft_enabled ? std::make_unique<SoftBanks>() : nullptr;
        for (std::size_t block = 0; block < active_blocks; ++block) {
            const Schedule schedule(block, receiver_key, 1, first_position, available_positions);
            for (std::size_t branch = 0; branch < comparison.size(); ++branch) {
                if (comparison[branch].empty()) continue;
                const auto input = std::span(comparison[branch]).subspan(block * nsamples, nsamples + 2 * pad);
                if (comparison_bank && branch == 0) {
                    if (!accumulate_soft_block(input, schedule, plan, *covariance, *comparison_bank,
                                               helper_channel, block * nsamples)) {
                        if (error) *error = "Soft detector could not score the cover-off samples.";
                        return false;
                    }
                    if ((block + 1) % word_blocks == 0) {
                        const auto decision = select_soft_word(*comparison_bank, flat_soft);
                        record_cover_word(*results[branch],
                            decision.candidate.score > decision.cutoff ? decision.candidate.word : -1, expects_data);
                        *comparison_bank = {};
                    }
                    continue;
                }
                const auto scores = score_banks(input, schedule, plan, false, true);
                const auto word = admitted_word(scores);
                if (!word) {
                    if (error) *error = "Native detector did not score a noise-cover comparison.";
                    return false;
                }
                record_cover_word(*results[branch], *word, expects_data);
                if (fixture && keyed_cover && expects_data && branch == 1) {
                    auto& diagnostic = trace.radio_power->fixture_slots[block];
                    diagnostic.exact_recovered = *word == format_word;
                    diagnostic.exact_energy_score = scores.original.score;
                    diagnostic.exact_coherent_score = scores.coherent.score;
                    const auto fitted = std::span(received).subspan(block * nsamples + pad, nsamples);
                    diagnostic.bin_residual_db = residual_at_scheduled_bins(fitted, input.subspan(pad, nsamples), schedule, plan);
                }
            }
        }
        if (trace.radio_power) {
            if (!measure_radio_observers(beacon_background, cover.combined, emits_fsk, power_plan.fsk_reference_mw,
                                          energy_db, band.flat_lower_hz - 1550., band.flat_upper_hz - 1550.,
                                          trace.radio_power->observers, error)) return false;
        } else if (!measure_cover_observers(cover.reference, cover.combined, energy_db,
                                            trace.noise_cover->observers, error)) return false;
    }
    trace.compute_seconds = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - wall_start).count();
    trace.duration_seconds = std::max(blocks * block_seconds, last_receipt);
    return true;
}
} // namespace matrix_detector_mockup
#endif

#ifndef MATRIX_DETECTOR_MOCKUP
int main(int argc, char** argv) {
    const FloatPlan plan(nfft);
    std::vector<Schedule> fixtures, other;
    for (int ordinal = 0; ordinal < nfixtures; ++ordinal) {
        fixtures.emplace_back(ordinal, 0xaa6218f2);
        other.emplace_back(ordinal, 0xd3d65011);
    }
    if (argc == 2 && std::string_view(argv[1]) == "--format-example")
        return format_schedule(std::span(fixtures).first(1), plan) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--format-waterfall-schedule")
        return format_schedule(std::span(fixtures).first<2>(), plan) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--format-waterfall-spectrum")
        return format_waterfall_spectrum(std::span(fixtures).first<2>(), plan) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--coding-distance")
        return coding_distance(fixtures) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--timing-checks")
        return timing_checks(plan, fixtures) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--soft-arrival-checks")
        return check_soft_arrival() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--soft-clock-checks")
        return check_soft_clock_arrival() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--long-fsk-oracles")
        return matrix_detector_mockup::check_long_fsk_oracles() ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--timing-unrelated")
        return timing_unrelated(plan, fixtures, other);
    if ((argc == 2 || argc == 3) && std::string_view(argv[1]) == "--timing-pilot") {
        int trials = 1;
        if (argc == 3) {
            try { trials = std::stoi(argv[2]); } catch (...) { return 2; }
            if (trials < 1 || trials > 3) return 2;
        }
        return timing_pilot(plan, fixtures, trials);
    }
    if ((argc == 2 || argc == 3) && std::string_view(argv[1]) == "--timing-coverage") {
        int workers = std::max(1u, std::thread::hardware_concurrency());
        if (argc == 3) {
            try {
                size_t used = 0;
                workers = std::stoi(argv[2], &used);
                if (used != std::string_view(argv[2]).size()) return 2;
            } catch (...) { return 2; }
        }
        if (workers < 1 || workers > 256) return 2;
        return timing_coverage(plan, fixtures, workers);
    }
    if (argc == 2 && std::string_view(argv[1]) == "--pointing-loss") {
        check_pointing_loss(plan, fixtures);
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--orientation")
        return check_orientation(plan, fixtures, other) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--orientation-waterfall") {
        dump_orientation_waterfall(plan, fixtures);
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--affine")
        return check_affine(plan, fixtures, other) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--affine-all-pairs")
        return check_affine_all_pairs(plan, fixtures, other) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--affine-contamination")
        return check_affine_contamination(plan, fixtures, other) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--affine-refine")
        return check_affine_refinement(plan, fixtures, other) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--fault-admission")
        return check_fault_admission(plan, fixtures, other) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--fault-refinement")
        return check_fault_refinement(plan, fixtures, other) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--rare") {
        check_rare_admission(plan, fixtures, other);
        return 0;
    }
    if (argc == 2 && (std::string_view(argv[1]) == "--held" || std::string_view(argv[1]) == "--thresholds")) {
        compare_held_tones(plan, fixtures, std::string_view(argv[1]) == "--thresholds");
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--coherent")
        return compare_coherent(plan, fixtures) ? 0 : 1;
    if (argc == 2 && std::string_view(argv[1]) == "--apertures") {
        compare_apertures(plan, fixtures);
        return 0;
    }
    if (argc != 1) return 2;
    std::vector<double> cal;
    for (int i = 0; i < 399; ++i) {
        Trial trial(0x181, i);
        cal.push_back(decode(trial.samples, fixtures[trial.ordinal], plan).score);
    }
    std::sort(cal.begin(), cal.end());
    double threshold = cal[395];
    std::cout << std::fixed << std::setprecision(4) << "calibration threshold " << threshold << '\n';
    std::array<Outcomes, 6> signal{};
    Outcomes null, wrong_schedule;
    constexpr std::array levels = {18., 22., 24.};
    for (int i = 0; i < 400; ++i) {
        Trial trial(0x195, i);
        null.observe(decode(trial.samples, fixtures[trial.ordinal], plan), -1, threshold);
    }
    for (int i = 0; i < 160; ++i) {
        Trial trial(0x211, i);
        auto mismatch = trial.samples;
        transmit(mismatch, pad + trial.alignment, other[trial.ordinal], trial.word,
                 24., false, trial.phase, trial.echo_phase);
        wrong_schedule.observe(decode(mismatch, fixtures[trial.ordinal], plan), -1, threshold);
        for (int ray = 0; ray <= 1; ++ray) {
            for (size_t j = 0; j < levels.size(); ++j) {
                auto observed = trial.samples;
                auto& fixture = fixtures[trial.ordinal];
                transmit(observed, pad + trial.alignment, fixture, trial.word,
                         levels[j], ray, trial.phase, trial.echo_phase);
                auto r = decode(observed, fixture, plan);
                signal[ray * levels.size() + j].observe(r, trial.word, threshold);
            }
        }
    }
    std::cout << std::setprecision(2) << "case | trials | correct [95%] | wrong/false [95%] | absent [95%]\n";
    print("noise", null);
    print("wrong-schedule 24 dB", wrong_schedule);
    for (int r = 0; r < 2; ++r)
        for (size_t j = 0; j < levels.size(); ++j)
            print(std::string(r ? "two-ray " : "single-path ") + std::to_string(int(levels[j]))
                  + " dB", signal[r * levels.size() + j]);
    std::cout << "extinguished | ordinal | emitted word/quiet/outage | score | accepted word or -1 | event\n";
    bool one = stream_check(false, fixtures, plan, threshold);
    bool two = stream_check(true, fixtures, plan, threshold);
    std::cout << "calendar assertions: " << (one && two ? "pass" : "fail") << '\n';
    return one && two ? 0 : 1;
}
#endif
