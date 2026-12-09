#include "datapump/matrix/receiver.hpp"

#include "datapump/crypto.hpp"
#include "datapump/execution_resources.hpp"
#include "datapump/matrix/helper.hpp"
#include "matrix/coherent.hpp"
#include "matrix/coherent_tensor.hpp"
#include "matrix/energy_search.hpp"
#include "matrix/fractional.hpp"
#include "matrix/statistical.hpp"
#include "matrix/strategy_costs.hpp"
#include "matrix/tone_observation.hpp"
#include "search_fft.hpp"

#include "matrix/projection_device.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace datapump::matrix {
namespace {

using Clock = std::chrono::steady_clock;
using detail::Hypothesis;
using detail::projection_bins;
using modem::detail::search_fft::FloatPlan;
using modem::detail::search_fft::fft;

constexpr unsigned timing_step = cell_samples / 8;
constexpr unsigned max_starts = 16;
constexpr unsigned track_steps = 4;
constexpr float bin_hz = float(sample_rate) / projection_bins;
constexpr float energy_reference = 6.7f;
constexpr float energy_support_cutoff = 9.5f;
constexpr float aided_coherent_cutoff = 22.f;
constexpr float statistical_cutoff = 10.f;
constexpr float power_cap = 8.f;
constexpr double tau = 2 * std::numbers::pi;
constexpr std::array<Sample, 4> undo_phase{{{1,0}, {0,-1}, {-1,0}, {0,1}}};

unsigned fft_bin(unsigned position, int shift = 0) {
    return unsigned(2 * (first_bin + int(position)) + shift) & (projection_bins - 1);
}

double seconds(Clock::time_point time) {
    return std::chrono::duration<double>(Clock::now() - time).count();
}

void record(Work& work, Clock::time_point start, std::size_t units) {
    work.last_seconds = seconds(start);
    work.total_seconds += work.last_seconds;
    work.units += units;
    ++work.assignments;
}

void normalize(std::span<Sample, projection_bins> spectrum, const Profile& profile) {
    std::array<float, grid_positions> reference{};
    const auto count = profile.position_count();
    for (unsigned p = 0; p < count; ++p) reference[p] = std::norm(spectrum[fft_bin(profile.position_begin() + p)]);
    const auto median = reference.begin() + count / 2;
    std::nth_element(reference.begin(), median, reference.begin() + count);
    const float floor = std::max(*median / std::numbers::ln2_v<float>, 1.e-24f);
    float scale = 1 / std::sqrt(floor);
    // A nearly empty noise reference can occur alongside a large bin. Retain
    // amplitude ratios while keeping held-cell coherent sums squareable.
    if (scale > 1.e9f) {
        float component_peak = 1;
        for (const auto value : spectrum)
            component_peak = std::max({component_peak, std::abs(value.real()), std::abs(value.imag())});
        scale = std::min(scale, 1.e18f / component_peak);
    }
    for (auto& value : spectrum) value *= scale;
}

bool sane(Sample sample) {
    // Limit FFT/square/accumulator range before processing external samples.
    constexpr float bound = 1.e6f;
    return std::abs(sample.real()) <= bound && std::abs(sample.imag()) <= bound;
}

struct Tile {
    std::vector<Sample> complex;
    std::vector<float> energy, spread, observed, coherent_gain;
    unsigned stride = 0;
};

struct Affine {
    float clock_ppm = 0;
    float drift = 0;
    bool operator==(const Affine&) const = default;
};

struct Peak {
    std::uint64_t start = 0;
    unsigned schedule = 0;
    unsigned word = 0;
    unsigned window = 0;
    double frequency = 0;
    float score = -std::numeric_limits<float>::infinity();
    float cutoff = 1;
    bool spread = false;
    double fractional_arrival = 0;
    Affine affine;
    bool statistical = false;
    bool helper_aided = false;
};

struct SearchPeaks { Peak energy, coherent, statistical; };

float ratio(const Peak& peak) { return peak.score / peak.cutoff; }

} // namespace

void Search::validate() const {
    if (!ordinal_count || ordinal_count > 16 || (quiet_slots != 1 && quiet_slots != 2) ||
        (compute != Compute::automatic && compute != Compute::cpu && compute != Compute::gpu) || first_ordinal >
            std::numeric_limits<std::uint64_t>::max() - ordinal_count ||
        !(carrier_radius_hz >= 0 && carrier_radius_hz <= 31.25f) || workers > 1024)
        throw Error("Matrix search requires 1–16 consecutive ordinals, 1 or 2 quiet slots, 0–31.25 Hz carrier radius and at most 1024 workers.");
    for (const auto route : {projection_compute, coherent_compute, tensor_compute}) {
        if (route != StageCompute::automatic && route != StageCompute::cpu && route != StageCompute::accelerator)
            throw Error("Unsupported Matrix stage strategy.");
        if (compute == Compute::cpu && route == StageCompute::accelerator)
            throw Error("Matrix CPU-only operation cannot require an accelerator stage.");
    }
    if (tensor_compute == StageCompute::accelerator && !fine_phase_search)
        throw Error("Matrix Tensor scoring requires fine-phase search.");
    if (fine_phase_search && !configured_start && !acquisition_window_samples)
        throw Error("Matrix fine phase acquisition requires an explicit local start window.");
    if (acquisition_window_samples && *acquisition_window_samples > 20u * sample_rate)
        throw Error("Matrix acquisition start window exceeds 20 seconds.");
    if (spread_bins == 0 || spread_bins > 16)
        throw Error("Matrix spread aperture requires 1–16 bins on each side of the center.");
    if (!std::isfinite(energy_cutoff) || energy_cutoff <= 0 ||
        !std::isfinite(coherent_cutoff) || coherent_cutoff <= 0)
        throw Error("Matrix energy and coherent cutoffs must be finite and positive.");
    if (!(clock_trial_ppm >= 0 && clock_trial_ppm <= 1000 &&
          drift_trial_hz_per_second >= 0 && drift_trial_hz_per_second <= 1))
        throw Error("Matrix affine search supports discrete trials up to 1000 ppm and 1 Hz/s.");
    if (configured_start && clock_trial_ppm > 0)
        throw Error("Matrix clock search requires blind timing with interpolation input before DATA.");
    if ((diffuse_covariance_hz && !(*diffuse_covariance_hz >= 0 && *diffuse_covariance_hz <= 100)) ||
         !(covariance_delay_ms >= 0 && covariance_delay_ms <= 500))
        throw Error("Matrix diffuse covariance needs a width of 0–100 Hz and a delay of 0–500 ms.");
}

struct Receiver::Impl {
    Profile profile;
    Crypto key;
    Search search;
    const unsigned workers;
    const unsigned tones;
    const std::size_t block;
    const std::size_t fit_radius;
    const std::uint64_t clock_support;
    const std::uint64_t left_support;
    const unsigned group_starts;
    const unsigned aperture_step;
    const int shift_count;
    const float spread_support_gain;
    const Clock::time_point started = Clock::now();
    const std::optional<double> initial_cpu = execution::process_cpu_seconds();
    const std::optional<double> cpu_capacity = execution::resource_usage().cpu_capacity;
    detail::EnergySearch energy_search;
    FloatPlan fft_plan{projection_bins};
    detail::StrategyCosts projection_costs;
    std::shared_ptr<detail::ProjectionDevice> projection_device;
    bool projection_device_attempted = false;
    bool projection_device_usable = true;
    std::string projection_device_error;
    std::optional<detail::StatisticalModel> covariance;
    std::vector<Schedule> schedules;
    std::vector<std::uint32_t> maps;
    std::vector<std::uint32_t> phase_map;
    detail::StrategyCosts coarse_coherent_costs, fine_coherent_costs;
    detail::TensorCoherentDevice tensor_workspace;
    bool coherent_device_usable = true, tensor_device_usable = true;
    double coherent_cpu_time = 0;
    std::vector<Sample> input;
    Tile tile;
    std::optional<std::uint64_t> projection_start;
    Affine tile_affine;
    Processing stats;
    std::size_t pending_capture_samples = 0;

    std::uint64_t received = 0, origin = 0, next = 0, acquisition_origin = 0, ordinal;
    bool aligned = false, fixed_timing = false, open = false;
    double tracked_clock_ppm = 0;
    unsigned quiet = 0;

    Impl(Profile p, const Crypto& k, Search s)
        : profile(p), key(k), search(s),
          workers(s.workers ? s.workers : 2 * execution::host_resources(false).hardware_threads),
          tones(static_cast<unsigned>(p.tone_count())), block(p.block_samples()),
          fit_radius(p.tone_samples()),
          clock_support(s.clock_trial_ppm ? detail::fractional_support_samples + 1 +
              std::uint64_t(std::ceil(block * s.clock_trial_ppm / (1.e6 - s.clock_trial_ppm))) : 0),
          left_support(s.clock_trial_ppm ? detail::fractional_support_samples : 0),
          group_starts(std::min(max_starts, std::max(1u, 1024u / tones))),
          aperture_step(s.fine_phase_search ? 1u : timing_step),
          shift_count(int(std::ceil(s.carrier_radius_hz / bin_hz))),
          spread_support_gain([&] {
              const float n = s.spread_bins + 1.f;
              // Match the existing three-bin support reference and account
              // for the variance of the different weighted bin sums.
              return 1.4f * std::sqrt(3.f / 8 * (3 * n * n * n) / (2 * n * n + 1));
          }()),
          energy_search(s.compute, workers, s.coherent_compute == StageCompute::accelerator),
          next(left_support), ordinal(s.first_ordinal),
          aligned(s.configured_start), fixed_timing(s.configured_start) {
        stats.workers = workers;
        if (s.diffuse_covariance_hz)
            covariance.emplace(p.tone_samples() / double(sample_rate), s.covariance_delay_ms / 1000.,
                               *s.diffuse_covariance_hz);
        prepare(ordinal, aligned ? 1 : search.ordinal_count);
    }

    void prepare(std::uint64_t first, unsigned count) {
        if (!schedules.empty() && schedules.size() == count && schedules.front().ordinal == first) return;
        const auto started_schedule = Clock::now();
        if (count - 1 > std::numeric_limits<std::uint64_t>::max() - first)
            throw Error("Matrix receive address menu exceeds the ordinal limit.");
        schedules.clear();
        schedules.resize(count);
        maps.resize(std::size_t(count) * tones * words);
        phase_map.resize(std::size_t(count) * tones);
        energy_search.parallel(count, {}, [&](std::size_t address) {
            auto schedule = make_schedule(profile, key, first + address);
            auto* target = maps.data() + address * tones * words;
            auto* phases = phase_map.data() + address * tones;
            for (const auto& tone : schedule.tones) {
                target = std::copy(tone.position.begin(), tone.position.end(), target);
                *phases++ = tone.phase_quarters;
            }
            schedules[address] = std::move(schedule);
        });
        record(stats.schedule, started_schedule, count);
    }

    std::span<const Sample> aperture(std::uint64_t start, std::size_t count) const {
        return std::span(input).subspan(static_cast<std::size_t>(start - origin), count);
    }

    void prepare_cell(std::uint64_t start, std::size_t offset, std::span<Sample, projection_bins> scratch,
                      Affine affine) const {
        std::fill(scratch.begin() + cell_samples, scratch.end(), Sample{});
        if (affine == Affine{}) {
            const auto source = aperture(start + offset, cell_samples);
            std::copy(source.begin(), source.end(), scratch.begin());
        } else {
            const auto scale = 1. / (1. + affine.clock_ppm * 1.e-6);
            const auto time_step = scale / sample_rate;
            const auto elapsed = offset * time_step;
            const auto phase_scale = -std::numbers::pi * affine.drift;
            auto phase = std::polar(1., phase_scale * elapsed * elapsed);
            auto step = std::polar(1., phase_scale * time_step * (2 * elapsed + time_step));
            const auto change = std::polar(1., 2 * phase_scale * time_step * time_step);
            const auto input_origin = start - origin;
            for (unsigned i = 0; i < cell_samples; ++i) {
                const auto sample = affine.clock_ppm ?
                    detail::sample_bandlimited(input, input_origin + (offset + i) * scale) :
                    std::complex<double>(input[input_origin + offset + i]);
                scratch[i] = Sample(sample * phase);
                phase *= step;
                step *= change;
            }
        }
    }

    void project_cell(std::uint64_t start, std::size_t offset, std::span<Sample, projection_bins> scratch,
                      std::stop_token stop, Affine affine) const {
        prepare_cell(start, offset, scratch, affine);
        fft(scratch, false, fft_plan, stop);
        normalize(scratch, profile);
    }

    void project_cell_raw(std::uint64_t start, std::size_t offset, std::span<Sample, projection_bins> scratch,
                          std::stop_token stop) const {
        prepare_cell(start, offset, scratch, {});
        fft(scratch, false, fft_plan, stop);
    }

    // A rectangular cell gives unbiased energies at the native (even) bin
    // spacing in white noise. The oversampling adds half-bin carrier offsets.
    // Held tones keep every cell: average energies independently of phase and
    // retain an exposure-normalized coherent sum at each trial frequency.
    void project(std::uint64_t start, unsigned start_count, std::stop_token stop, Affine affine = {}) {
        const auto started_projection = Clock::now();
        const unsigned cells = profile.cells_per_tone;
        const unsigned grid_stride = cells * (cell_samples / aperture_step);
        const unsigned stride = profile.hopping || affine != Affine{} ? start_count :
            std::min(start_count, grid_stride);
        const std::size_t row_count = start_count + (tones - 1) * stride;
        // Reuse the overlap between consecutive acquisition groups when each
        // row still names exactly the same aperture and independent noise
        // normalization. A tracked fit, gap or different row lattice misses.
        const bool continuous_grid = affine == Affine{} && !profile.hopping && stride == grid_stride;
        const auto old_rows = tile.energy.size() / projection_bins;
        const auto overlap_offset = projection_start && continuous_grid &&
                                    start >= *projection_start && (start - *projection_start) % aperture_step == 0 ?
                                    (start - *projection_start) / aperture_step : old_rows;
        const auto reused = overlap_offset < old_rows ? std::min<std::uint64_t>(row_count, old_rows - overlap_offset) : 0;
        const auto retain_rows = [&](auto& values) {
            if (reused && overlap_offset) {
                const auto first = values.begin() + overlap_offset * projection_bins;
                std::move(first, first + reused * projection_bins, values.begin());
            }
            values.resize(row_count * projection_bins);
        };
        tile.stride = stride;
        tile_affine = affine;
        retain_rows(tile.complex);
        retain_rows(tile.energy);
        if (search.spread) retain_rows(tile.spread);
        if (search.keep_detector) retain_rows(tile.observed);
        if (search.fine_phase_search) retain_rows(tile.coherent_gain);
        projection_start.reset();
        const auto accumulate = [&](unsigned cell, std::span<const Sample> spectrum,
                                    std::span<Sample> complex, std::span<float> power) {
            if (cell == 0) {
                std::fill(complex.begin(), complex.end(), Sample{});
                std::fill(power.begin(), power.end(), 0.f);
            }
            const float gain = 1 / std::sqrt(float(cells));
            for (unsigned bin = 0; bin < projection_bins; ++bin) {
                power[bin] += std::norm(spectrum[bin]) / float(cells);
                complex[bin] += ((cell & bin & 1u) ? -gain : gain) * spectrum[bin];
            }
        };
        const auto finish_row = [&](std::size_t row) {
            auto complex = std::span(tile.complex).subspan(row * projection_bins, projection_bins);
            auto power = std::span(tile.energy).subspan(row * projection_bins, projection_bins);
            if (search.keep_detector)
                std::copy(power.begin(), power.end(), tile.observed.begin() + row * projection_bins);
            if (search.fine_phase_search) {
                auto gains = std::span(tile.coherent_gain).subspan(row * projection_bins, projection_bins);
                for (unsigned bin = 0; bin < projection_bins; ++bin) {
                    const auto coherent_power = std::norm(complex[bin]);
                    gains[bin] = coherent_power > power_cap ? std::sqrt(power_cap / coherent_power) : 1.f;
                }
            }
            for (auto& value : power) value = std::min(value, power_cap);
            if (!search.spread) return;
            auto wide = std::span(tile.spread).subspan(row * projection_bins, projection_bins);
            if (search.spread_bins == 1) {
                for (unsigned bin = 0; bin < projection_bins; ++bin)
                    wide[bin] = .5f * power[bin] + .25f * (power[(bin + 2) % projection_bins] +
                                                            power[(bin + projection_bins - 2) % projection_bins]);
            } else {
                const int n = int(search.spread_bins) + 1;
                const float gain = 1.f / (n * n);
                for (int parity = 0; parity < 2; ++parity) {
                    float box = 0, triangle = 0;
                    std::array<float, 17> boxes{};
                    const auto bin_at = [&](int offset) { return unsigned(parity + 2 * offset) & (projection_bins - 1); };
                    for (int i = 1 - n; i <= 0; ++i) box += power[bin_at(i)];
                    for (int i = 0; i < n; ++i) {
                        boxes[i] = box;
                        triangle += box;
                        box += power[bin_at(i + 1)] - power[bin_at(i + 1 - n)];
                    }
                    for (int i = 0; i < int(projection_bins / 2); ++i) {
                        wide[bin_at(i)] = std::max(0.f, triangle * gain);
                        auto& oldest = boxes[i % n];
                        triangle += box - oldest;
                        oldest = box;
                        box += power[bin_at(i + n + 1)] - power[bin_at(i + 1)];
                    }
                }
            }
        };
        const auto process_cpu = [&](std::size_t first_row, std::size_t end_row) {
          energy_search.parallel(end_row - first_row, stop, [&](std::size_t offset) {
            const auto row = first_row + offset;
            const auto slot = row / stride;
            const auto t = row % stride;
            const auto first = start_count <= stride ? start + t * aperture_step : start + row * aperture_step;
            const auto tone_offset = start_count <= stride ? profile.tone_offset(slot) : 0;
            auto complex = std::span(tile.complex).subspan(row * projection_bins, projection_bins);
            auto power = std::span(tile.energy).subspan(row * projection_bins, projection_bins);
            std::array<Sample, projection_bins> scratch{};
            for (unsigned cell = 0; cell < cells; ++cell) {
                project_cell(first, tone_offset + std::size_t(cell) * cell_samples, scratch, stop, affine);
                accumulate(cell, scratch, complex, power);
            }
            finish_row(row);
          });
        };

        const bool sliding_available = row_count > reused && reused == 0 && cells == 1 &&
            search.fine_phase_search && aperture_step == 1 && affine == Affine{} && !profile.hopping &&
            stride == start_count && start_count <= max_starts;
        const auto process_sliding = [&] {
            static const auto rotate = [] {
                std::array<Sample, projection_bins> factors{};
                for (unsigned bin = 0; bin < projection_bins; ++bin) {
                    const auto angle = 2 * std::numbers::pi * double(bin) / projection_bins;
                    factors[bin] = Sample(std::polar(1., angle));
                }
                return factors;
            }();
            energy_search.parallel(tones, stop, [&](std::size_t slot) {
                if (stop.stop_requested()) return;
                const auto row_base = slot * stride;
                const auto tone_offset = profile.tone_offset(slot);
                auto first = start + tone_offset;
                std::array<Sample, projection_bins> raw{};
                project_cell_raw(first, 0, raw, stop);
                for (std::size_t t = 0; t < stride; ++t) {
                    if (stop.stop_requested()) return;
                    if (t) {
                        const auto previous = first + t - 1;
                        const auto outgoing = aperture(previous, 1).front();
                        const auto incoming = aperture(previous + cell_samples, 1).front();
                        for (unsigned bin = 0; bin < projection_bins; ++bin) {
                            const auto edge = (bin & 1u) ? -incoming : incoming;
                            raw[bin] = rotate[bin] * (raw[bin] - outgoing + edge);
                        }
                    }
                    auto normalized = raw;
                    normalize(normalized, profile);
                    const auto row = row_base + t;
                    auto complex = std::span(tile.complex).subspan(row * projection_bins, projection_bins);
                    auto power = std::span(tile.energy).subspan(row * projection_bins, projection_bins);
                    accumulate(0, normalized, complex, power);
                    finish_row(row);
                }
            });
        };

        constexpr std::size_t projection_host_budget = 8u * 1024u * 1024u;
        constexpr std::size_t aperture_bytes = projection_bins * sizeof(Sample);
        constexpr std::size_t maximum_vulkan_apertures = projection_host_budget / aperture_bytes;
        const bool has_new_rows = row_count > reused;
        bool vulkan_available = has_new_rows && affine == Affine{} && cells && cells <= maximum_vulkan_apertures &&
                                search.compute != Compute::cpu && projection_device_usable;
#if !defined(DATAPUMP_MATRIX_VULKAN)
        vulkan_available = false;
#endif
        const std::size_t cost_flags = std::size_t(profile.hopping) | (std::size_t(search.spread) << 1) |
            (std::size_t(search.keep_detector) << 2) | (std::size_t(search.fine_phase_search) << 3);
        const detail::StrategyCosts::Shape shape{
            cells, stride, static_cast<std::size_t>(row_count - reused), cost_flags
        };
        const bool force_requested = search.projection_compute == StageCompute::accelerator;
        if (force_requested && has_new_rows && !vulkan_available) {
            const auto detail = projection_device_error.empty() ? std::string{} : ": " + projection_device_error;
            throw Error("Matrix Vulkan projection is unavailable for this build, compute mode, or affine aperture" + detail + ".");
        }
        const auto received_unscored = stats.received > stats.scored_through ?
            stats.received - stats.scored_through : 0;
        const bool under_pressure = received_unscored > block || stats.backlog_samples > block;
        bool use_vulkan = force_requested && has_new_rows;
        bool use_sliding = false;
        if (!force_requested && search.projection_compute == StageCompute::automatic && vulkan_available) {
            const auto selection = projection_costs.choose(shape, true, false, under_pressure, sliding_available);
            use_vulkan = selection.strategy == detail::Strategy::vulkan;
            use_sliding = selection.strategy == detail::Strategy::sliding;
        } else if (!force_requested && search.projection_compute == StageCompute::automatic && sliding_available) {
            const auto selection = projection_costs.choose(shape, false, false, under_pressure, true);
            use_sliding = selection.strategy == detail::Strategy::sliding;
        }
        bool projected_vulkan = false;
        std::string vulkan_error;
        std::string route_device;
        if (use_vulkan) {
#if defined(DATAPUMP_MATRIX_VULKAN)
            const auto started_vulkan = Clock::now();
            try {
                if (!projection_device_attempted) {
                    projection_device_attempted = true;
                    projection_device = detail::make_projection_device(projection_device_error);
                }
                if (!projection_device) {
                    projection_device_usable = false;
                    throw Error(projection_device_error.empty() ? "Matrix Vulkan projection could not initialize." :
                                                                 projection_device_error);
                }
                const auto rows_per_chunk = std::max<std::size_t>(1, maximum_vulkan_apertures / cells);
                for (std::size_t first_row = reused; first_row < row_count; first_row += rows_per_chunk) {
                    if (stop.stop_requested()) throw Error("Matrix Vulkan projection was cancelled.");
                    const auto active_rows = std::min(rows_per_chunk, row_count - first_row);
                    std::vector<Sample> apertures(active_rows * cells * projection_bins);
                    for (std::size_t offset = 0; offset < active_rows; ++offset) {
                        const auto row = first_row + offset;
                        const auto slot = row / stride;
                        const auto t = row % stride;
                        const auto first = start_count <= stride ? start + t * aperture_step : start + row * aperture_step;
                        const auto tone_offset = start_count <= stride ? profile.tone_offset(slot) : 0;
                        for (unsigned cell = 0; cell < cells; ++cell) {
                            auto aperture_scratch = std::span<Sample, projection_bins>(
                                apertures.data() + (offset * cells + cell) * projection_bins, projection_bins);
                            prepare_cell(first, tone_offset + std::size_t(cell) * cell_samples, aperture_scratch, affine);
                        }
                    }
                    if (!projection_device->project(apertures, route_device, vulkan_error))
                        throw Error(vulkan_error.empty() ? "Matrix Vulkan projection failed." : vulkan_error);
                    for (std::size_t offset = 0; offset < active_rows; ++offset) {
                        const auto row = first_row + offset;
                        auto complex = std::span(tile.complex).subspan(row * projection_bins, projection_bins);
                        auto power = std::span(tile.energy).subspan(row * projection_bins, projection_bins);
                        for (unsigned cell = 0; cell < cells; ++cell) {
                            auto spectrum = std::span<Sample, projection_bins>(
                                apertures.data() + (offset * cells + cell) * projection_bins, projection_bins);
                            normalize(spectrum, profile);
                            accumulate(cell, spectrum, complex, power);
                        }
                        finish_row(row);
                    }
                }
                projected_vulkan = true;
                stats.projection_device = route_device;
                stats.projection_status = "Vulkan projection completed";
                record(stats.projection_vulkan, started_vulkan, (row_count - reused) * cells);
                projection_costs.record(shape, detail::Strategy::vulkan, seconds(started_projection));
            } catch (const std::exception& failure) {
                vulkan_error = failure.what();
                projection_device_usable = false;
                if (force_requested) throw;
                stats.projection_status = "Vulkan projection unavailable; CPU fallback: " + vulkan_error;
            }
#endif
        }
        if (!projected_vulkan && use_sliding) {
            process_sliding();
            ++stats.host_projection_assignments;
            stats.projection_route = "CPU sliding recurrence";
            stats.projection_device.clear();
            stats.projection_status = "CPU sliding recurrence active";
            projection_costs.record(shape, detail::Strategy::sliding, seconds(started_projection));
        } else if (!projected_vulkan) {
            process_cpu(reused, row_count);
            if (row_count > reused) ++stats.host_projection_assignments;
            stats.projection_route = "CPU FFT";
            stats.projection_device.clear();
            if (vulkan_error.empty()) stats.projection_status = "CPU projection active";
            projection_costs.record(shape, detail::Strategy::cpu, seconds(started_projection));
        } else {
            stats.projection_route = "Vulkan";
        }
        if (continuous_grid) projection_start = start;
        record(stats.projection, started_projection, (row_count - reused) * cells);
    }

    bool routing_pressure() const {
        return stats.backlog_samples > block + fit_radius + clock_support + sample_rate;
    }

    void update_backlog() {
        const auto scored = std::max(stats.scored_through, origin);
        const auto unscored = received - std::min(received, scored);
        const auto queued = std::min<std::uint64_t>(pending_capture_samples,
                                                   std::numeric_limits<std::uint64_t>::max() - unscored);
        stats.backlog_samples = unscored + queued;
        stats.peak_backlog_samples = std::max(stats.peak_backlog_samples, stats.backlog_samples);
    }

    static constexpr float coherent_dispatch_guard = .25f;

    bool coherent_cpu_confirmation(const detail::CoherentMaximum& value) const {
        return !std::isfinite(value.score) || value.score >= search.coherent_cutoff - coherent_dispatch_guard;
    }

    bool coherent_comparison_matches(const detail::CoherentMaximum& cpu,
                                     const detail::CoherentMaximum& device) const {
        return std::isfinite(device.score) && std::abs(cpu.score - device.score) <= coherent_dispatch_guard &&
            (cpu.score <= search.coherent_cutoff || (cpu.word == device.word && cpu.window == device.window));
    }

    template<class ScoreWord, class ScoreAll>
    void finish_device_coherent(const detail::StrategyCosts::Shape& shape, detail::StrategyCosts::Selection selection,
                                std::span<detail::CoherentMaximum> results, std::size_t device_count,
                                const ScoreWord& cpu_result, const ScoreAll& cpu_all,
                                Clock::time_point started, std::stop_token stop) {
        // Retain the ordinary host arithmetic around physical admission.
        if (std::ranges::any_of(results.first(device_count), [&](const auto& value) {
                return coherent_cpu_confirmation(value);
            }))
            ++stats.host_coherent_assignments;
        energy_search.parallel(device_count, stop, [&](std::size_t index) {
            if (coherent_cpu_confirmation(results[index])) results[index] = cpu_result(index);
        });
        const auto device_seconds = seconds(started);
        const bool compare = selection.probe && selection.strategy == detail::Strategy::vulkan;
        if (compare) {
            const std::vector<detail::CoherentMaximum> device_results(results.begin(), results.end());
            const auto verification_started = Clock::now();
            cpu_all();
            coarse_coherent_costs.record(shape, detail::Strategy::cpu, seconds(verification_started));
            for (std::size_t i = 0; i < results.size(); ++i) {
                if (!coherent_comparison_matches(results[i], device_results[i])) {
                    coherent_device_usable = false;
                    stats.coherent_status = "Vulkan coherent comparison exceeded its dispatch guard";
                    record(stats.coherent, started, results.size() * words);
                    return;
                }
            }
        }
        if (selection.strategy == detail::Strategy::mixed)
            stats.coherent_route = "CPU direct + Vulkan FP32";
        else
            stats.coherent_route = compare ? "CPU direct + Vulkan comparison" : "Vulkan FP32 direct";
        stats.coherent_status.clear();
        coarse_coherent_costs.record(shape, selection.strategy, device_seconds);
        record(stats.coherent, started, results.size() * words);
    }

    void score_coarse_coherent(std::span<const Hypothesis> hypotheses,
                               std::span<detail::CoherentMaximum> results,
                               unsigned tones_per_hop, std::stop_token stop) {
        const auto started = Clock::now();
        const auto cpu_result = [&](std::size_t index) {
            const auto& hypothesis = hypotheses[index];
            return detail::score_coherent(tile.complex, hypothesis,
                schedules[hypothesis.first_tone / tones].tones, profile.tone_samples(), {0, 0, tones_per_hop});
        };
        const auto cpu_all = [&] {
            energy_search.parallel(hypotheses.size(), stop,
                                   [&](std::size_t index) { results[index] = cpu_result(index); });
            ++stats.host_coherent_assignments;
        };
        const bool forced = search.coherent_compute == StageCompute::accelerator;
        const bool eligible = !tones_per_hop && tones <= detail::coherent_device_tone_limit;
        if (forced && !eligible)
            throw Error("Matrix Vulkan coherent scoring needs a non-hopping schedule within its tone limit.");
        const bool automatic = search.compute != Compute::cpu && search.coherent_compute == StageCompute::automatic;
        const detail::StrategyCosts::Shape shape{hypotheses.size(), tones, profile.cells_per_tone, tile.stride};
        if (eligible && automatic && coherent_device_usable && coherent_cpu_time >= .15)
            energy_search.request_accelerator();
        const bool ready = automatic && eligible && coherent_device_usable && energy_search.coherent_ready();
        const auto route = forced ? detail::StrategyCosts::Selection{detail::Strategy::vulkan, false} :
            coarse_coherent_costs.choose(shape, ready, false, routing_pressure(), false,
                                         workers > 1 && hypotheses.size() >= 32);
        stats.coherent_route = "CPU direct";
        if (route.strategy == detail::Strategy::vulkan || route.strategy == detail::Strategy::mixed) {
            const auto device_count = route.strategy == detail::Strategy::mixed
                ? std::clamp<std::size_t>(std::llround(hypotheses.size() *
                    coarse_coherent_costs.device_share(shape, detail::Strategy::vulkan)), 1, hypotheses.size() - 1)
                : hypotheses.size();
            bool success = false;
            std::string error;
            energy_search.parallel_during(hypotheses.size() - device_count, stop, [&](std::size_t i) {
                results[device_count + i] = cpu_result(device_count + i);
            }, [&] {
                success = energy_search.score_coherent({tile.complex, maps, phase_map,
                    hypotheses.first(device_count), tones, profile.cells_per_tone},
                    results.first(device_count), stats, stop, error);
            });
            if (device_count < hypotheses.size()) ++stats.host_coherent_assignments;
            if (success) {
                finish_device_coherent(shape, route, results, device_count, cpu_result, cpu_all, started, stop);
                return;
            }
            if (forced) throw Error("Matrix Vulkan coherent scoring failed: " + error);
            coherent_device_usable = false;
            stats.coherent_status = error;
        }
        const auto cpu_started = Clock::now();
        cpu_all();
        const auto cpu_seconds = seconds(cpu_started);
        coherent_cpu_time += cpu_seconds;
        coarse_coherent_costs.record(shape, detail::Strategy::cpu, cpu_seconds);
        record(stats.coherent, started, hypotheses.size() * words);
    }

    SearchPeaks score_tile(std::uint64_t start, unsigned count, std::stop_token stop, Affine affine) {
        project(start, count, stop, affine);
        std::vector<Hypothesis> hypotheses;
        const unsigned shifts = 1 + 2 * shift_count;
        hypotheses.reserve(std::size_t(count) * schedules.size() * shifts);
        for (unsigned t = 0; t < count; ++t)
            for (unsigned address = 0; address < schedules.size(); ++address)
                for (int shift = -shift_count; shift <= shift_count; ++shift)
                    hypotheses.push_back({t, address * tones, shift, tile.stride});
        std::vector<detail::Maximum> results(hypotheses.size());
        Peak best;
        best.start = start;
        const auto score_energy = [&](std::span<const float> rows, bool spread) {
            energy_search.score({rows, maps, hypotheses, tones}, results, stats, stop, routing_pressure());
            for (std::size_t index = 0; index < hypotheses.size(); ++index) {
                const auto& hypothesis = hypotheses[index];
                const auto& result = results[index];
                const float scale = std::sqrt(float(profile.cells_per_tone) / float(tones));
                const float support = (result.score - float(tones)) * scale * (spread ? spread_support_gain : 1.f);
                const float relative = result.deviation > 0 ? (result.score - result.mean) / result.deviation : 0;
                // Strong unrelated signals can raise scores over an entire
                // hypothesis through leakage. Require keyed contrast as well
                // as observed energy above the nominal noise reference.
                const float z = std::min(relative, support * energy_reference / energy_support_cutoff);
                const Peak peak{start + hypothesis.first_row * aperture_step, hypothesis.first_tone / tones,
                    result.word, 0, hypothesis.shift * double(bin_hz), z, search.energy_cutoff, spread, 0, affine};
                if (ratio(peak) > ratio(best)) best = peak;
            }
        };
        score_energy(tile.energy, false);
        if (search.spread) score_energy(tile.spread, true);
        std::vector<detail::CoherentMaximum> coherent(hypotheses.size());
        const unsigned tones_per_hop = profile.hopping ? 2u : 0u;
        score_coarse_coherent(hypotheses, coherent, tones_per_hop, stop);
        Peak independent;
        Peak statistical;
        for (std::size_t index = 0; index < hypotheses.size(); ++index) {
            const auto& hypothesis = hypotheses[index];
            const auto& result = coherent[index];
            if (!result.window) continue;
            const Peak peak{start + hypothesis.first_row * aperture_step, hypothesis.first_tone / tones,
                            result.word, result.window, hypothesis.shift * double(bin_hz),
                            result.score, search.coherent_cutoff, false, 0, affine};
            if (ratio(peak) > ratio(independent)) independent = peak;
        }
        if (covariance) {
            const auto started_statistical = Clock::now();
            std::vector<detail::Maximum> likelihood(hypotheses.size());
            energy_search.parallel(hypotheses.size(), stop, [&](std::size_t index) {
                const auto& hypothesis = hypotheses[index];
                likelihood[index] = covariance->score(tile.complex, hypothesis,
                    schedules[hypothesis.first_tone / tones].tones, profile.tone_samples(), {0, 0, tones_per_hop});
            });
            record(stats.statistical, started_statistical, hypotheses.size() * words);
            for (std::size_t index = 0; index < hypotheses.size(); ++index) {
                const auto& hypothesis = hypotheses[index];
                const auto& result = likelihood[index];
                const Peak peak{start + hypothesis.first_row * aperture_step,
                    hypothesis.first_tone / tones, result.word, 0, hypothesis.shift * double(bin_hz),
                    result.score, statistical_cutoff, false, 0, affine, true};
                if (ratio(peak) > ratio(statistical)) statistical = peak;
            }
        }
        if (search.fine_phase_search) {
            // Coefficients stay in the carrier's nearest oversampled FFT bin.
            // At the declared radius a single rectangular cell loses at most
            // 0.92 dB from sinc mismatch. This bank corrects independent
            // phase across cells and never shortlists on per-tone energy.
            constexpr std::array arrival{-0.4375, -0.3125, -0.1875, -0.0625, 0.0625, 0.1875, 0.3125, 0.4375};
            static const auto arrival_tables = [&] {
                std::array<std::array<Sample, grid_positions>, arrival.size()> values{};
                for (std::size_t a = 0; a < arrival.size(); ++a)
                    for (int p = 0; p < grid_positions; ++p) {
                        const double signed_frequency = (first_bin + p) * spacing_hz;
                        values[a][p] = static_cast<Sample>(std::polar(1., tau * signed_frequency * arrival[a] / sample_rate));
                    }
                return values;
            }();
            const auto frequency_step = double(sample_rate) / (2 * block);
            const auto count_each_side = unsigned(std::ceil(search.carrier_radius_hz / frequency_step));
            const auto frequencies = 2 * count_each_side + 1;
            const auto frequency_at = [&](unsigned i) {
                return std::clamp((int(i) - int(count_each_side)) * frequency_step,
                                  -double(search.carrier_radius_hz), double(search.carrier_radius_hz));
            };
            const auto bin_at = [&](unsigned i) { return int(std::lround(frequency_at(i) / bin_hz)); };
            const auto starts = std::size_t(count) * schedules.size();
            const auto trials = starts * frequencies * arrival.size();
            // Reuse a bounded keyed gather across compatible residuals. Limit
            // each job to sixteen adjacent frequencies to keep worker lanes
            // available for narrow start windows and to bound job duration.
            constexpr unsigned frequency_job_limit = 16;
            std::vector<std::pair<unsigned, unsigned>> frequency_jobs;
            if (tones <= detail::coherent_gather_tone_limit) {
                for (unsigned begin = 0; begin < frequencies;) {
                    const int bin = bin_at(begin);
                    unsigned end = begin + 1;
                    while (end < frequencies && end - begin < frequency_job_limit && bin_at(end) == bin)
                        ++end;
                    frequency_jobs.emplace_back(begin, end);
                    begin = end;
                }
            }
            const auto jobs_per_start = frequency_jobs.empty() ? frequencies * arrival.size() : frequency_jobs.size();
            const auto jobs = starts * jobs_per_start;
            constexpr std::size_t result_limit = 8192;
            std::vector<Peak> fine(std::min(jobs, result_limit));
            const bool tensor_required = search.tensor_compute == StageCompute::accelerator;
            const bool tensor_geometry = !tones_per_hop && std::ranges::any_of(frequency_jobs, [](const auto& job) {
                return job.second - job.first >= 8;
            });
            if (tensor_required && !tensor_geometry)
                throw Error("Matrix Tensor scoring needs non-hopping fine search with grouped residual frequencies.");
#ifdef DATAPUMP_MATRIX_CUDA
            const bool tensor_available = search.compute != Compute::cpu &&
                search.tensor_compute != StageCompute::cpu && tensor_geometry;
#else
            constexpr bool tensor_available = false;
#endif
            stats.tensor_route = "CPU direct";
            const auto started_fine = Clock::now();
            for (std::size_t first = 0; first < jobs; first += fine.size()) {
                const auto tile_jobs = std::min(jobs - first, fine.size());
                const detail::StrategyCosts::Shape shape{tile_jobs, tones, frequencies, jobs_per_start};
                const auto choice = tensor_required ? detail::StrategyCosts::Selection{detail::Strategy::tensor, false} :
                    fine_coherent_costs.choose(shape, false, tensor_available && tensor_device_usable,
                                               routing_pressure(), false, workers > 1 && tile_jobs >= 8);
                const bool tensor_probe = choice.strategy == detail::Strategy::tensor && choice.probe;
                double tensor_seconds = 0;
                const auto run_job = [&](std::size_t i, bool use_tensor, bool verify) {
                    const auto index = first + i;
                    const auto start_address = index / jobs_per_start;
                    const unsigned address = unsigned(start_address % schedules.size());
                    const auto row = unsigned(start_address / schedules.size());
                    const auto local = index % jobs_per_start;
                    Peak best_fine;
                    const auto cpu_result = [&](const Hypothesis& hypothesis, unsigned frequency_index,
                                                std::size_t arrival_index, const detail::CoherentGather* gathered) {
                        const auto frequency = frequency_at(frequency_index);
                        return detail::score_coherent(tile.complex, hypothesis,
                            schedules[address].tones, profile.tone_samples(),
                            {frequency - hypothesis.shift * double(bin_hz), arrival[arrival_index], tones_per_hop},
                            tile.coherent_gain, arrival_tables[arrival_index], gathered);
                    };
                    const auto consider = [&](unsigned frequency_index, std::size_t arrival_index,
                                              const detail::CoherentMaximum& result) {
                        if (!result.window) return;
                        const Peak peak{start + row * aperture_step, address, result.word, result.window, frequency_at(frequency_index),
                            result.score, search.coherent_cutoff, false, arrival[arrival_index], affine};
                        if (ratio(peak) > ratio(best_fine)) best_fine = peak;
                    };
                    if (frequency_jobs.empty()) {
                        if (use_tensor) return false;
                        const auto frequency = unsigned(local / arrival.size());
                        const auto a = local % arrival.size();
                        consider(frequency, a, cpu_result({row, address * tones, bin_at(frequency), tile.stride},
                                                          frequency, a, nullptr));
                    } else {
                        const auto [begin, end] = frequency_jobs[local];
                        if (use_tensor && end - begin < 8) return false;
                        const auto job_started = Clock::now();
                        const Hypothesis hypothesis{row, address * tones, bin_at(begin), tile.stride};
                        const auto gathered = detail::gather_coherent(tile.complex, hypothesis, schedules[address].tones,
                            profile.tone_samples(), tones_per_hop, tile.coherent_gain);
                        if (use_tensor) {
                            std::vector<detail::PhaseTrial> bank;
                            bank.reserve((end - begin) * arrival.size());
                            for (unsigned frequency = begin; frequency < end; ++frequency)
                                for (double sample : arrival)
                                    bank.push_back({frequency_at(frequency) - hypothesis.shift * double(bin_hz), sample});
                            std::vector<detail::CoherentMaximum> device_results(bank.size());
                            const auto tensor_started = Clock::now();
                            if (!detail::score_coherent_tensor(tensor_workspace, gathered, schedules[address].tones,
                                profile.tone_samples(), bank, device_results, stats.tensor_device,
                                stats.tensor_status, stop)) {
                                if (tensor_required) throw Error("Matrix Tensor scoring failed: " + stats.tensor_status);
                                tensor_device_usable = false;
                                return false;
                            }
                            record(stats.coherent_tensor, tensor_started, bank.size() * words);
                            const auto scored_seconds = seconds(job_started);
                            double confirmation_seconds = 0.;
                            bool equivalent = true;
                            for (std::size_t trial = 0; trial < bank.size(); ++trial) {
                                const auto frequency = begin + unsigned(trial / arrival.size());
                                const auto a = trial % arrival.size();
                                auto value = device_results[trial];
                                const bool confirm = coherent_cpu_confirmation(value);
                                if (verify || confirm) {
                                    const auto confirmation_started = Clock::now();
                                    const auto cpu = cpu_result(hypothesis, frequency, a, &gathered);
                                    if (confirm) confirmation_seconds += seconds(confirmation_started);
                                    if (verify && !coherent_comparison_matches(cpu, value)) equivalent = false;
                                    value = cpu;
                                }
                                consider(frequency, a, value);
                            }
                            if (verify || confirmation_seconds > 0.) ++stats.host_coherent_assignments;
                            tensor_seconds += verify ? scored_seconds + confirmation_seconds : seconds(job_started);
                            if (!equivalent) {
                                stats.tensor_status = "Tensor coherent comparison exceeded its dispatch guard";
                                tensor_device_usable = false;
                            }
                            fine[i] = best_fine;
                            return true;
                        }
                        for (unsigned frequency = begin; frequency < end; ++frequency) {
                            if (stop.stop_requested()) return false;
                            for (std::size_t a = 0; a < arrival.size(); ++a)
                                consider(frequency, a, cpu_result(hypothesis, frequency, a, &gathered));
                        }
                    }
                    fine[i] = best_fine;
                    return false;
                };
                const auto tile_started = Clock::now();
                std::vector<unsigned char> done;
                std::size_t device_jobs = 0;
                if (choice.strategy == detail::Strategy::tensor || choice.strategy == detail::Strategy::mixed) {
                    done.resize(tile_jobs);
                    std::vector<std::size_t> tensor_jobs, cpu_jobs;
                    const auto tensor_limit = choice.strategy == detail::Strategy::mixed
                        ? std::clamp<std::size_t>(std::llround(tile_jobs *
                            fine_coherent_costs.device_share(shape, detail::Strategy::tensor)), 1, tile_jobs - 1)
                        : tile_jobs;
                    for (std::size_t i = 0; i < tile_jobs; ++i) {
                        const auto [begin, end] = frequency_jobs[(first + i) % jobs_per_start];
                        (end - begin >= 8 && tensor_jobs.size() < tensor_limit ? tensor_jobs : cpu_jobs).push_back(i);
                    }
                    const auto score_device_jobs = [&] {
                        for (auto i : tensor_jobs) {
                            if (!tensor_device_usable || stop.stop_requested()) break;
                            // Reuse the already initialized workspace for the rate sample.
                            if (tensor_probe) tensor_seconds = 0.;
                            if (run_job(i, true, tensor_probe)) {
                                ++device_jobs;
                                done[i] = 1;
                                if (tensor_probe && device_jobs == 2) break;
                            }
                        }
                    };
                    if (tensor_probe)
                        score_device_jobs();
                    else
                        energy_search.parallel_during(cpu_jobs.size(), stop, [&](std::size_t j) {
                            const auto i = cpu_jobs[j];
                            run_job(i, false, false);
                            done[i] = 1;
                        }, score_device_jobs);
                    if (!tensor_probe && !cpu_jobs.empty()) ++stats.host_coherent_assignments;
                    if (device_jobs && tensor_probe) {
                        const auto cpu_started = Clock::now();
                        energy_search.parallel(tile_jobs, stop, [&](std::size_t i) { run_job(i, false, false); });
                        ++stats.host_coherent_assignments;
                        const auto cpu_seconds = seconds(cpu_started);
                        fine_coherent_costs.record(shape, detail::Strategy::cpu, cpu_seconds);
                        if (tensor_device_usable) {
                            // Two paired jobs bound exploration and avoid projecting startup
                            // cost onto every group when the workspace is already warm.
                            const auto projected_seconds = tensor_seconds * tensor_jobs.size() +
                                cpu_seconds * cpu_jobs.size() / tile_jobs;
                            fine_coherent_costs.record(shape, detail::Strategy::tensor, projected_seconds);
                        }
                        stats.tensor_route = "CPU direct + Tensor comparison";
                    }
                }
                if (!(tensor_probe && device_jobs)) {
                    if (done.empty() || std::ranges::find(done, 0) != done.end()) {
                        energy_search.parallel(tile_jobs, stop, [&](std::size_t i) {
                            if (done.empty() || !done[i]) run_job(i, false, false);
                        });
                        ++stats.host_coherent_assignments;
                    }
                    if (device_jobs) {
                        stats.tensor_route = device_jobs == tile_jobs ? "CUDA FP16 Tensor" : "CUDA FP16 Tensor + CPU direct";
                        fine_coherent_costs.record(shape, choice.strategy, seconds(tile_started));
                    } else {
                        fine_coherent_costs.record(shape, detail::Strategy::cpu, seconds(tile_started));
                    }
                }
                for (const auto& peak : std::span(fine).first(tile_jobs))
                    if (ratio(peak) > ratio(independent)) independent = peak;
            }
            record(stats.coherent, started_fine, trials * words);
        }
        return {best, independent, statistical};
    }

    SearchPeaks score(std::uint64_t start, unsigned count, std::stop_token stop) {
        auto result = score_tile(start, count, stop, {});
        const std::array clocks{0.f, -search.clock_trial_ppm, search.clock_trial_ppm};
        const std::array drifts{0.f, -search.drift_trial_hz_per_second, search.drift_trial_hz_per_second};
        const auto clock_count = search.clock_trial_ppm ? clocks.size() : 1;
        const auto drift_count = search.drift_trial_hz_per_second ? drifts.size() : 1;
        for (std::size_t clock = 0; clock < clock_count; ++clock) {
            for (std::size_t drift = 0; drift < drift_count; ++drift) {
                if (!clock && !drift) continue;
                const auto trial = score_tile(start, count, stop, {clocks[clock], drifts[drift]});
                if (ratio(trial.energy) > ratio(result.energy)) result.energy = trial.energy;
                if (ratio(trial.coherent) > ratio(result.coherent)) result.coherent = trial.coherent;
                if (ratio(trial.statistical) > ratio(result.statistical)) result.statistical = trial.statistical;
            }
        }
        if (search.helper_assistance) {
            const auto measured = Clock::now();
            const auto samples = std::min<std::size_t>(block, 2 * sample_rate);
            const auto estimate = estimate_helper(aperture(start, samples), search.carrier_radius_hz, stop);
            stats.helper_carrier_hz = estimate ? std::optional(estimate->carrier_hz) : std::nullopt;
            stats.helper_observed_through = start + samples;
            std::size_t aided_units = 0;
            // The Helper can contribute an extra frequency hypothesis when
            // independent DATA evidence has not admitted the group. It never
            // supplies a time or an address, or overrides passing DATA.
            if (estimate && ratio(result.energy) <= 1 && ratio(result.coherent) <= 1 &&
                ratio(result.statistical) <= 1) {
                if (tile_affine != Affine{}) project(start, count, stop);
                const double carrier = estimate->carrier_hz;
                const int bin = int(std::lround(carrier / bin_hz));
                const auto residual = carrier - bin * double(bin_hz);
                std::vector<detail::CoherentMaximum> aided(std::size_t(count) * schedules.size());
                energy_search.parallel(aided.size(), stop, [&](std::size_t i) {
                    const auto row = unsigned(i / schedules.size());
                    const auto address = unsigned(i % schedules.size());
                    aided[i] = detail::score_coherent(tile.complex, {row, address * tones, bin, tile.stride},
                        schedules[address].tones, profile.tone_samples(), {residual, 0, 0});
                });
                aided_units = aided.size() * words;
                for (std::size_t i = 0; i < aided.size(); ++i) {
                    const auto& candidate = aided[i];
                    if (!candidate.window) continue;
                    const Peak peak{start + i / schedules.size() * aperture_step, unsigned(i % schedules.size()),
                        candidate.word, candidate.window, carrier, candidate.score, aided_coherent_cutoff,
                        false, 0, {}, false, true};
                    if (ratio(peak) > 1 && ratio(peak) > ratio(result.coherent)) result.coherent = peak;
                }
            }
            record(stats.helper, measured, aided_units);
        }
        return result;
    }

    Peak refine(Peak peak, std::stop_token stop) {
        // Keep the admitted word and branch. This fit uses nothing outside the
        // bounded local observed support. It adjusts display/tracking, not the
        // whole-search decision. Only DATA decisions can steer the calendar.
        if (fixed_timing || peak.affine != Affine{}) return peak;
        const auto started_timing = Clock::now();
        constexpr int frequency_steps = 6;
        const auto first = peak.start - std::min<std::uint64_t>(fit_radius, peak.start - origin);
        const auto last = peak.start + fit_radius;
        const auto n = std::size_t(last - first + 1);
        const auto& schedule = schedules[peak.schedule];
        std::array<float, 2 * frequency_steps + 1> energies{};
        std::array<unsigned, energies.size()> arrivals{};
        const auto tone_length = profile.tone_samples();
        energy_search.parallel(energies.size(), stop, [&](std::size_t fi) {
            const double f = peak.frequency + (int(fi) - frequency_steps) * .25;
            if (std::abs(f) > search.carrier_radius_hz + bin_hz / 2) return;
            std::vector<double> power(n);
            std::vector<std::complex<double>> prefix(tone_length + n);
            for (unsigned slot = 0; slot < tones; ++slot) {
                const auto position = schedule.tones[slot].position[peak.word];
                const auto step = std::polar(1., -tau * ((first_bin + int(position)) * double(spacing_hz) + f) /
                                                     sample_rate);
                std::complex<double> rotation = 1.;
                auto data = aperture(first + profile.tone_offset(slot), tone_length + n - 1);
                for (std::size_t i = 0; i < data.size(); ++i) {
                    prefix[i + 1] = prefix[i] + std::complex<double>(data[i]) * rotation;
                    rotation *= step;
                }
                for (std::size_t i = 0; i < n; ++i)
                    power[i] += std::norm(prefix[i + tone_length] - prefix[i]);
            }
            const auto best = std::max_element(power.begin(), power.begin() + n);
            energies[fi] = *best;
            arrivals[fi] = unsigned(best - power.begin());
        });
        const auto best = std::max_element(energies.begin(), energies.end());
        if (*best > 0) {
            const auto fi = std::size_t(best - energies.begin());
            peak.start = first + arrivals[fi];
            peak.frequency += (int(fi) - frequency_steps) * .25;
        }
        record(stats.timing, started_timing, energies.size() * n);
        return peak;
    }

    std::vector<DetectorRow> detector(std::uint64_t tile_start, const Peak& peak, std::stop_token stop) {
        std::vector<DetectorRow> rows(std::min(tones, 512u));
        const auto& schedule = schedules[peak.schedule];
        const auto start_row = (peak.start - tile_start) / aperture_step;
        const int shift = static_cast<int>(std::lround(peak.frequency / bin_hz));
        energy_search.parallel(rows.size(), stop, [&](std::size_t index) {
            const auto slot = index + tones - rows.size();
            const auto offset = (start_row + slot * tile.stride) * projection_bins;
            auto& display = rows[index];
            for (unsigned p = 0; p < grid_positions; ++p) {
                const auto bin = fft_bin(p, shift);
                const auto observed = tile.observed[offset + bin];
                display.power_db[p] = 10.f * std::log10(std::max(1.e-8f, observed));
                display.evidence[p] = (peak.spread ? tile.spread[offset + bin] : tile.energy[offset + bin]) / power_cap;
            }
            const auto& tone = schedule.tones[slot];
            display.position = tone.position[peak.word];
            const auto value = tile.complex[offset + fft_bin(unsigned(display.position), shift)];
            display.raw_phase = std::arg(value);
            const auto phase_slot = profile.hopping ? slot % 2 : slot;
            const auto correction = tau / sample_rate *
                ((first_bin + int(display.position)) * double(spacing_hz) * peak.fractional_arrival -
                 peak.frequency * double(phase_slot * profile.tone_samples()));
            display.corrected_phase = std::arg(value * undo_phase[tone.phase_quarters] * Sample(std::polar(1., correction)));
        });
        return rows;
    }

    unsigned acquisition_starts() const {
        if (!search.acquisition_window_samples) return group_starts;
        const auto age = next - acquisition_origin;
        if (age > *search.acquisition_window_samples) return 0;
        return unsigned(std::min<std::uint64_t>(group_starts,
            (*search.acquisition_window_samples - age) / aperture_step + 1));
    }

    bool ready() const {
        if (!aligned) {
            const auto starts = acquisition_starts();
            return starts && received >= next + block + std::uint64_t(starts - 1) * aperture_step + fit_radius + clock_support;
        }
        if (fixed_timing) return received >= next + block;
        return received >= next + block + track_steps * aperture_step + fit_radius + clock_support;
    }

    void trim() {
        const std::size_t retain = track_steps * aperture_step + fit_radius + left_support;
        if (next <= origin + retain) return;
        const auto remove = static_cast<std::size_t>(next - origin - retain);
        input.erase(input.begin(), input.begin() + remove);
        origin += remove;
    }

    void capture_tone_scope(Receipt& receipt, const Peak& peak, std::stop_token stop) {
        const auto& schedule = schedules[peak.schedule];
        const auto clock_scale = 1. + peak.affine.clock_ppm * 1.e-6;
        const auto available_end = std::min(receipt.scored_through, origin + input.size());
        const auto timebase = ScopeTimebase::from_profile(profile);
        receipt.scope_carrier_hz = peak.frequency;
        receipt.scope_tones.resize(schedule.tones.size());
        std::vector<std::complex<double>> projected(schedule.tones.size());
        energy_search.parallel(schedule.tones.size(), stop, [&](std::size_t slot) {
            const auto nominal_onset = profile.tone_offset(slot) + peak.fractional_arrival;
            const auto onset = nominal_onset / clock_scale;
            const auto end = (nominal_onset + profile.tone_samples()) / clock_scale;
            // An input sample belongs to this half-open aperture when its
            // actual integer sample coordinate lies inside the fitted tone.
            const auto offset = static_cast<std::uint64_t>(std::ceil(onset));
            auto& tone = receipt.scope_tones[slot];
            tone.first_sample = peak.start + offset;
            tone.end_sample = peak.start + static_cast<std::uint64_t>(std::ceil(end));
            if (tone.first_sample < origin || tone.end_sample > available_end) return;

            const auto& scheduled = schedule.tones[slot];
            tone.slot = static_cast<unsigned>(slot);
            tone.position = scheduled.position[peak.word];
            tone.expected_phase = detail::keyed_phase_radians(scheduled.phase_quarters);
            tone.if_timebase = timebase;
            const auto data = aperture(tone.first_sample, tone.end_sample - tone.first_sample);
            projected[slot] = detail::project_scope_tone(tone, data, {.samples_after_onset = offset - onset,
                .samples_since_word = static_cast<double>(offset), .clock_scale = clock_scale,
                .carrier_hz = peak.frequency, .drift_hz_per_second = peak.affine.drift});
        });
        std::erase_if(receipt.scope_tones, [](const ScopeTone& tone) { return tone.position < 0; });

        // RX has an unknown common angle even with carrier and drift removed.
        // Use one phase reference for the word, giving each sufficiently
        // coherent tone one vote regardless of its amplitude. Require
        // evidence from at least a quarter of the scheduled tones before
        // applying a correction to the entire word. The keyed hypothesis
        // stays available in the capture frame without that correction.
        constexpr float minimum_tone_coherence = .5f;
        const auto minimum_phase_tones = (schedule.tones.size() + 3) / 4;
        constexpr double minimum_phase_agreement = .65;
        std::complex<double> common_phase{};
        std::size_t support = 0;
        for (const auto& tone : receipt.scope_tones) {
            if (!(tone.coherence >= minimum_tone_coherence)) continue;
            const auto signal = projected[tone.slot];
            const auto magnitude = std::abs(signal);
            if (!(magnitude > 0)) continue;
            const auto unkey = std::complex<double>(undo_phase[schedule.tones[tone.slot].phase_quarters]);
            common_phase += (signal / magnitude) * unkey;
            ++support;
        }
        if (support >= minimum_phase_tones &&
            std::abs(common_phase) >= minimum_phase_agreement * static_cast<double>(support)) {
            const auto correction = static_cast<float>(-std::arg(common_phase));
            for (auto& tone : receipt.scope_tones) {
                tone.phase_correction = correction;
                tone.phase_alignment_verified = true;
            }
        }
    }

    void capture_detector(Receipt& receipt, const Peak& winner, const Peak& alternate,
                          std::uint64_t start, unsigned count, std::stop_token stop) {
        // Four float extrema per bin keep the optional per-receipt payload at
        // or below the former 1,024 complex-sample excerpt (8 KiB).
        constexpr std::size_t max_scope_bins = 512;
        const auto available_end=origin+input.size();
        const auto scope_start=std::max(receipt.first_sample,origin);
        const auto requested_end=receipt.first_sample+block;
        const auto scope_end=std::min({requested_end,receipt.scored_through,available_end});
        receipt.scope_first_sample = scope_start;
        receipt.scope_sample_count=scope_end>scope_start?scope_end-scope_start:0;
        receipt.scope_iq.clear();
        if(receipt.scope_sample_count) {
            const auto bin_count=static_cast<std::size_t>(std::min<std::uint64_t>(max_scope_bins,receipt.scope_sample_count));
            receipt.scope_iq.resize(bin_count);
            const auto* scope=input.data()+(scope_start-origin);
            for(std::size_t bin=0;bin<bin_count;++bin) {
                const auto first=bin*receipt.scope_sample_count/bin_count;
                const auto last=(bin+1)*receipt.scope_sample_count/bin_count;
                auto& envelope=receipt.scope_iq[bin];
                for(auto i=first;i<last;++i) {
                    const auto& sample=scope[i];
                    if(std::isfinite(sample.real())) {
                        envelope.i_min=std::min(envelope.i_min,sample.real());
                        envelope.i_max=std::max(envelope.i_max,sample.real());
                    }
                    if(std::isfinite(sample.imag())) {
                        envelope.q_min=std::min(envelope.q_min,sample.imag());
                        envelope.q_max=std::max(envelope.q_max,sample.imag());
                    }
                }
            }
        }
        if (tile_affine != winner.affine) project(start, count, stop, winner.affine);
        receipt.detector = detector(start, winner, stop);
        if (std::isfinite(alternate.score)) {
            if (tile_affine != alternate.affine) project(start, count, stop, alternate.affine);
            receipt.alternate = DetectorTrack{detector(start, alternate, stop), alternate.start,
                alternate.frequency, alternate.affine.clock_ppm, alternate.affine.drift,
                alternate.score, alternate.cutoff, alternate.window, alternate.statistical, alternate.helper_aided};
        }
    }

    void run(std::vector<Receipt>& receipts, std::stop_token stop) {
        while (ready()) {
            if (stop.stop_requested()) throw Error("Matrix reception stopped.");
            const auto left = aligned && !fixed_timing ?
                std::min<std::uint64_t>((next - origin - left_support) / aperture_step, track_steps) : 0;
            const auto start = next - left * aperture_step;
            const auto count = aligned ? (fixed_timing ? 1 : unsigned(left + track_steps + 1)) : acquisition_starts();
            const auto support_end = start + block + std::uint64_t(count - 1) * aperture_step +
                                     (fixed_timing ? 0 : fit_radius + clock_support);
            prepare(ordinal, aligned ? 1 : search.ordinal_count);
            update_backlog();
            const auto peaks = score(start, count, stop);
            const auto retain_maximum = [](std::optional<float>& maximum, float score) {
                if (std::isfinite(score) && (!maximum || score > *maximum)) maximum = score;
            };
            retain_maximum(stats.energy_maximum, peaks.energy.score);
            retain_maximum(stats.coherent_maximum, peaks.coherent.score);
            retain_maximum(stats.statistical_maximum, peaks.statistical.score);
            const auto& phase_best = ratio(peaks.statistical) > ratio(peaks.coherent) ? peaks.statistical : peaks.coherent;
            const bool phase_admission = ratio(peaks.energy) <= 1 && ratio(phase_best) > 1;
            const auto& winner = phase_admission ? phase_best : peaks.energy;
            const auto& alternate = phase_admission ? peaks.energy : phase_best;
            // Complete all configured branches before assigning either absence or DATA.
            const bool scored = peaks.coherent.window && std::isfinite(peaks.energy.score);
            const bool admitted = scored && ratio(winner) > 1.f;
            const auto peak = admitted ? refine(winner, stop) : winner;
            const auto& schedule = schedules[peak.schedule];
            Receipt receipt;
            receipt.ordinal = schedule.ordinal;
            // Quiet commits against the prediction. In acquisition, the
            // observed candidate is for inspection without a public slot.
            receipt.first_sample = admitted || !aligned ? peak.start : next;
            receipt.score_first_sample = winner.start;
            receipt.scored_through = support_end;
            receipt.carrier_hz = winner.frequency;
            receipt.clock_ppm = winner.affine.clock_ppm;
            receipt.drift_hz_per_second = winner.affine.drift;
            receipt.score = peak.score;
            receipt.cutoff = peak.cutoff;
            receipt.spread = peak.spread;
            receipt.coherent_window = peak.window;
            receipt.statistical = peak.statistical;
            receipt.helper_aided = peak.helper_aided;
            receipt.nominal_shift_hz = profile.nominal_shift_hz;
            if (!aligned && !admitted) {
                const auto& previous = stats.acquisition_observation;
                if (search.keep_detector && scored &&
                    (!previous || support_end >= previous->scored_through + sample_rate / 4)) {
                    receipt.decision = Decision::uncertain;
                    capture_detector(receipt, winner, alternate, start, count, stop);
                    stats.acquisition_observation = std::make_shared<Receipt>(std::move(receipt));
                }
                next += std::uint64_t(count) * aperture_step;
                stats.scored_through = support_end;
                trim();
                continue;
            }
            stats.acquisition_observation.reset();
            if (admitted) {
                receipt.decision = Decision::data;
                receipt.payload = static_cast<std::uint16_t>(peak.word ^ schedule.word_mask);
                aligned = open = true;
                tracked_clock_ppm = peak.affine.clock_ppm;
                quiet = 0;
            } else if (!scored) {
                receipt.decision = Decision::uncertain;
                quiet = 0;
            } else if (open && ++quiet == search.quiet_slots) {
                receipt.decision = Decision::complete;
                open = false;
                quiet = 0;
                // A fresh transmission may arrive out of phase with the old
                // episode. Keep the next public ordinal and reacquire DATA.
                if (!fixed_timing) aligned = false;
            }
            if (search.keep_detector) capture_detector(receipt, winner, alternate, start, count, stop);
            if (admitted && search.keep_detector && search.keep_tone_scope)
                capture_tone_scope(receipt, peak, stop);
            if (stop.stop_requested()) throw Error("Matrix reception stopped.");
            if (schedule.ordinal == std::numeric_limits<std::uint64_t>::max())
                throw Error("Matrix ordinal limit reached.");
            ordinal = schedule.ordinal + 1;
            next = receipt.first_sample + std::uint64_t(std::llround(block / (1. + tracked_clock_ppm * 1.e-6)));
            if (receipt.decision == Decision::complete && !fixed_timing) acquisition_origin = next;
            stats.scored_through = receipt.scored_through;
            receipts.push_back(std::move(receipt));
            trim();
        }
        stats.acquisition_exhausted = !aligned && !acquisition_starts();
        if (stats.acquisition_exhausted) {
            input.clear();
            origin = received;
            projection_start.reset();
        }
    }

    void gap() {
        // There is no reliable calendar extent across a physical discontinuity.
        // Resume with the next uncommitted key address and a fresh DATA search.
        input.clear();
        projection_start.reset();
        stats.acquisition_observation.reset();
        stats.helper_carrier_hz.reset();
        stats.helper_observed_through = 0;
        origin = acquisition_origin = received;
        next = received + left_support;
        aligned = false;
        fixed_timing = false;
        tracked_clock_ppm = 0;
        quiet = 0;
        ++stats.input_gaps;
        stats.acquisition_exhausted = false;
    }
};

Receiver::Receiver(Profile profile, const Crypto& key, Search search) {
    profile.validate();
    search.validate();
    if (search.fine_phase_search && profile.cells_per_tone != 1)
        throw Error("Matrix fine phase search currently requires one-cell tones.");
    if (search.helper_assistance && (profile.position_pool != PositionPool::hf_guarded_128 || profile.nominal_shift_hz != 0))
        throw Error("Matrix Helper assistance requires the guarded HF pool at zero nominal shift.");
    impl_ = std::make_unique<Impl>(profile, key, search);
}

Receiver::~Receiver() = default;

std::vector<Receipt> Receiver::push(std::span<const Sample> samples, std::stop_token stop,
                                    std::size_t pending_capture_samples) {
    std::vector<Receipt> receipts;
    impl_->pending_capture_samples = pending_capture_samples;
    while (!samples.empty()) {
        constexpr std::size_t chunk_size = 16384;
        const auto part = samples.first(std::min(samples.size(), chunk_size));
        samples = samples.subspan(part.size());
        if (stop.stop_requested()) throw Error("Matrix reception stopped.");
        if (impl_->received > std::numeric_limits<std::uint64_t>::max() - part.size() -
                impl_->block - impl_->fit_radius - impl_->clock_support - max_starts * timing_step)
            throw Error("Matrix input sample counter exhausted.");
        auto first = part.begin();
        while (first != part.end()) {
            const bool valid = sane(*first);
            auto last = std::find_if(first, part.end(), [valid](Sample value) { return sane(value) != valid; });
            const auto start = impl_->received;
            impl_->received += static_cast<std::uint64_t>(last - first);
            if (valid) {
                impl_->input.insert(impl_->input.end(), first, last);
                impl_->run(receipts, stop);
            } else {
                impl_->gap();
                Receipt lost;
                lost.decision = Decision::uncertain;
                lost.first_sample = start;
                lost.ordinal = impl_->ordinal;
                lost.scored_through = impl_->stats.scored_through;
                receipts.push_back(std::move(lost));
            }
            first = last;
        }
    }
    impl_->update_backlog();
    return receipts;
}

void Receiver::discontinuity() { impl_->gap(); }

Processing Receiver::processing() const {
    auto result = impl_->stats;
    result.received = impl_->received;
    result.elapsed_seconds = seconds(impl_->started);
    const auto now_cpu = execution::process_cpu_seconds();
    if (now_cpu && impl_->initial_cpu && impl_->cpu_capacity && *impl_->cpu_capacity > 0 && result.elapsed_seconds > 0)
        result.process_cpu_percent = 100 * (*now_cpu - *impl_->initial_cpu) /
                                     (result.elapsed_seconds * *impl_->cpu_capacity);
    return result;
}

} // namespace datapump::matrix
