#include "matrix/energy_search.hpp"

#include "datapump/execution.hpp"
#include "datapump/types.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <chrono>
#include <exception>
#include <limits>
#include <map>
#include <mutex>
#include <numeric>
#include <stdexcept>
#include <tuple>
#include <utility>

#if (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
#include <immintrin.h>
#define DATAPUMP_MATRIX_HAS_TARGET_AVX2 1
#endif

namespace datapump::matrix::detail {
namespace {
using Clock = std::chrono::steady_clock;

void validate_batch(const ScoreBatch& batch) {
    if (batch.tone_count == 0 || batch.hypotheses.empty()) {
        if (batch.hypotheses.empty() && batch.tone_count > 0) return;
        throw Error("Matrix scoring requires a nonempty tone schedule.");
    }
    if (batch.tone_count > std::numeric_limits<std::size_t>::max() / words ||
        batch.tone_count * words > batch.positions.size())
        throw Error("Matrix position map is shorter than its public tone schedule.");
    if (batch.rows.size() % projection_bins != 0)
        throw Error("Matrix projection rows have an invalid extent.");
    const std::size_t row_count = batch.rows.size() / projection_bins;
    if (!std::all_of(batch.positions.begin(), batch.positions.end(), [](std::uint32_t position) {
            return position < grid_positions;
        }))
        throw Error("Matrix position map exceeds its configured tone grid.");
    for (const auto& hypothesis : batch.hypotheses) {
        if (!hypothesis.row_stride || std::abs(std::int64_t(hypothesis.shift)) > projection_bins / 2 ||
            hypothesis.first_tone > batch.positions.size() / words ||
            batch.tone_count > batch.positions.size() / words - hypothesis.first_tone ||
            hypothesis.first_row >= row_count ||
            batch.tone_count - 1 > (row_count - 1 - hypothesis.first_row) / hypothesis.row_stride)
            throw Error("Matrix hypothesis exceeds its admitted projection or map tile.");
    }
}

double seconds(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

Maximum summarize_scores(const std::array<float, words>& scores) {
    Maximum best{-std::numeric_limits<float>::infinity(), 0};
    double sum = 0.0;
    for (std::uint32_t word = 0; word < words; ++word) {
        const float score = scores[word];
        if (!std::isfinite(score)) throw Error("Matrix word score overflowed FP32");
        sum += static_cast<double>(score);
        if (score > best.score) best = {score, word};
    }
    const double mean = sum / static_cast<double>(words);
    double squared_deviation = 0.0;
    for (const float score : scores) {
        const double delta = static_cast<double>(score) - mean;
        squared_deviation += delta * delta;
    }
    best.mean = static_cast<float>(mean);
    best.deviation = static_cast<float>(std::sqrt(squared_deviation / static_cast<double>(words)));
    return best;
}

#if defined(DATAPUMP_MATRIX_HAS_TARGET_AVX2)
__attribute__((target("avx2")))
Maximum score_cpu_avx2(const ScoreBatch& batch, const Hypothesis& hypothesis) {
    alignas(32) std::array<float, words> scores{};
    const auto rows = batch.rows.data();
    const auto positions = batch.positions.data();
    for (std::size_t tone = 0; tone < batch.tone_count; ++tone) {
        const auto row_index = std::size_t(hypothesis.first_row) + tone * hypothesis.row_stride;
        const auto map_index = (std::size_t(hypothesis.first_tone) + tone) * words;
        const auto* row = rows + row_index * projection_bins;
        const auto* map = positions + map_index;
        const auto offset = _mm256_set1_epi32(2 * first_bin + hypothesis.shift);
        for (std::size_t word = 0; word < words; word += 8) {
            const auto position = _mm256_loadu_si256(
                reinterpret_cast<const __m256i*>(map + word));
            const auto bin = _mm256_and_si256(
                _mm256_add_epi32(_mm256_slli_epi32(position, 1), offset),
                _mm256_set1_epi32(projection_bins - 1));
            const auto evidence = _mm256_i32gather_ps(row, bin, sizeof(float));
            const auto prior = _mm256_load_ps(scores.data() + word);
            _mm256_store_ps(scores.data() + word, _mm256_add_ps(prior, evidence));
        }
    }
    return summarize_scores(scores);
}

bool cpu_has_avx2() {
    static const bool supported = [] {
        __builtin_cpu_init();
        return __builtin_cpu_supports("avx2");
    }();
    return supported;
}
#endif

void add_work(Work& work, std::size_t units, double elapsed) {
    ++work.assignments;
    work.units += units;
    work.last_seconds = elapsed;
    work.total_seconds += elapsed;
}

struct SharedDeviceState {
    execution::Mutex mutex;
    std::shared_ptr<DeviceScorer> device;
    std::string error;
    bool started = false;
    bool finished = false;
};

SharedDeviceState& shared_device_state(unsigned adapter_limit) {
    // The asynchronous initializer may outlive a short receiver session.
    // Keep the device lease and its completion state until process exit.
    static auto* states = new std::array<SharedDeviceState, 4>;
    return (*states)[adapter_limit - 1];
}

struct DeviceSnapshot {
    std::shared_ptr<DeviceScorer> device;
    std::string error;
    bool started = false;
    bool finished = false;
    bool pending = false;
};

DeviceSnapshot device_snapshot(unsigned adapter_limit) {
    auto& state = shared_device_state(adapter_limit);
    std::lock_guard lock(state.mutex);
    return {state.device, state.error, state.started, state.finished,
            state.started && !state.finished};
}

void request_device_initialization(unsigned adapter_limit) {
    auto& state = shared_device_state(adapter_limit);
    std::lock_guard lock(state.mutex);
    if (state.started) return;
    state.started = true;
#ifdef DATAPUMP_MATRIX_VULKAN
    try {
        std::thread([&state, adapter_limit] {
            std::string error;
            std::shared_ptr<DeviceScorer> device;
            try {
                auto created = make_adapter_scorer(error, adapter_limit);
                if (created) device = std::shared_ptr<DeviceScorer>(std::move(created));
            } catch (const std::exception& exception) {
                error = exception.what();
            } catch (...) {
                error = "Unknown failure during Matrix GPU initialization.";
            }
            std::lock_guard completed_lock(state.mutex);
            state.device = std::move(device);
            state.error = std::move(error);
            state.finished = true;
        }).detach();
    } catch (const std::exception& exception) {
        state.error = exception.what();
        state.finished = true;
    }
#else
    // A CPU-only or cooperative build has no device to initialize.
    make_adapter_scorer(state.error, adapter_limit);
    state.finished = true;
#endif
}
} // namespace

Maximum score_cpu(const ScoreBatch& batch, const Hypothesis& hypothesis) {
    if (batch.tone_count == 0) throw Error("Matrix score has no tones.");
    const auto row_count = batch.rows.size() / projection_bins;
    if (batch.rows.size() % projection_bins || !hypothesis.row_stride ||
        std::abs(std::int64_t(hypothesis.shift)) > projection_bins / 2 ||
        hypothesis.first_row >= row_count ||
        batch.tone_count - 1 > (row_count - 1 - hypothesis.first_row) / hypothesis.row_stride ||
        hypothesis.first_tone > batch.positions.size() / words ||
        batch.tone_count > batch.positions.size() / words - hypothesis.first_tone)
        throw Error("Matrix scoring hypothesis exceeds its admitted batch.");

#if defined(DATAPUMP_MATRIX_HAS_TARGET_AVX2)
    if (cpu_has_avx2()) return score_cpu_avx2(batch, hypothesis);
#endif

    // Keep one accumulator per public word and visit the public tones in order.
    // The keyed maps are word-contiguous, so this avoids a separate random
    // schedule walk per word while preserving the exact FP32 addition order.
    std::array<float, words> scores{};
    for (std::size_t tone = 0; tone < batch.tone_count; ++tone) {
        const auto row = std::size_t(hypothesis.first_row) + tone * hypothesis.row_stride;
        const auto map = (std::size_t(hypothesis.first_tone) + tone) * words;
        const auto base = row * projection_bins;
        for (std::size_t word = 0; word < words; ++word) {
            const auto signed_bin = 2 * (first_bin + std::int64_t(batch.positions[map + word])) +
                                    hypothesis.shift;
            const auto index = static_cast<std::size_t>((signed_bin % projection_bins +
                                                         projection_bins) % projection_bins);
            scores[word] += batch.rows[base + index];
        }
    }
    return summarize_scores(scores);
}

struct EnergySearch::Impl {
    explicit Impl(Compute requested, unsigned count, bool require_coherent, unsigned limit)
        : compute(requested), lanes(count), adapter_limit(limit) {
        if (lanes == 0 || lanes > 4096) throw Error("Matrix worker budget is outside the supported range.");
        if (adapter_limit == 0 || adapter_limit > 4) throw Error("Matrix Vulkan scoring supports one to four adapters.");
        if (requested == Compute::gpu || require_coherent) {
            auto created = make_adapter_scorer(device_status, adapter_limit);
            if (!created)
                throw Error("Matrix GPU scoring was required but is unavailable: " + device_status);
            device = std::shared_ptr<DeviceScorer>(std::move(created));
        }
#ifndef DATAPUMP_MATRIX_VULKAN
        if (requested == Compute::automatic) request_device_initialization(adapter_limit);
#endif
        threads.reserve(lanes - 1);
    }

    ~Impl() {
        {
            std::lock_guard lock(mutex);
            stopping = true;
            ++generation;
        }
        ready.notify_all();
        for (auto& thread : threads) thread.request_stop();
        batch_stop_callback.reset();
        threads.clear();
    }

    void worker(unsigned lane, std::stop_token stop) {
        std::size_t seen = 0;
        std::unique_lock lock(mutex);
        while (!stop.stop_requested()) {
            ready.wait(lock, stop, [&] { return stopping || generation != seen; });
            if (stop.stop_requested() || stopping) return;
            seen = generation;
            if (lane >= batch_helpers) continue;
            lock.unlock();
            run_jobs();
            lock.lock();
            if (active_helpers > 0 && --active_helpers == 0) finished.notify_one();
        }
    }

    void run_jobs() {
        for (;;) {
            execution::checkpoint();
            if (batch_stop.stop_requested()) return;
            const auto index = next.fetch_add(1, std::memory_order_relaxed);
            if (index >= count) return;
            try {
                action(index);
            } catch (...) {
                std::lock_guard lock(mutex);
                if (!failure) failure = std::current_exception();
                batch_stop_callback.reset();
                return;
            }
        }
    }

    void parallel(std::size_t job_count, std::stop_token stop,
                  const std::function<void(std::size_t)>& job,
                  unsigned helper_limit = std::numeric_limits<unsigned>::max()) {
        if (job_count == 0) return;
        if (stop.stop_requested()) throw Error("Matrix scoring was cancelled.");
        std::unique_lock lock(mutex);
        if (active_helpers || action) throw Error("Matrix worker pool does not allow nested batches.");
        const auto desired_helpers = std::min<unsigned>(
            static_cast<unsigned>(std::min<std::size_t>(lanes - 1, job_count - 1)),
            helper_limit);
        while (threads.size() < desired_helpers) {
            const auto lane = static_cast<unsigned>(threads.size());
            threads.emplace_back([this, lane](std::stop_token worker_stop) {
                worker(lane, worker_stop);
            });
        }
        action = job;
        count = job_count;
        next.store(0, std::memory_order_relaxed);
        failure = {};
        batch_stop = stop;
        batch_stop_callback = std::make_unique<std::stop_callback<std::function<void()>>>(
            stop, [this] { ready.notify_all(); finished.notify_all(); });
        active_helpers = desired_helpers;
        batch_helpers = desired_helpers;
        ++generation;
        ready.notify_all();
        lock.unlock();

        run_jobs();

        lock.lock();
        finished.wait(lock, [&] { return active_helpers == 0; });
        const auto thrown = failure;
        const bool cancelled = stop.stop_requested();
        action = {};
        count = 0;
        batch_stop = {};
        batch_stop_callback.reset();
        lock.unlock();
        if (thrown) std::rethrow_exception(thrown);
        if (cancelled) throw Error("Matrix scoring was cancelled.");
    }

    unsigned device_lanes(bool concurrent) const noexcept {
        return std::min({adapter_limit, device ? device->adapter_count() : 1u,
                         concurrent && lanes > 1 ? lanes - 1 : lanes});
    }

    void score(const ScoreBatch& batch, std::span<Maximum> output,
               Processing& processing, std::stop_token stop, bool under_pressure) {
        validate_batch(batch);
        if (output.size() != batch.hypotheses.size())
            throw Error("Matrix output count must match the public hypothesis batch.");
        if (stop.stop_requested()) throw Error("Matrix scoring was cancelled.");
        if (output.empty()) return;
        if (compute == Compute::automatic && !device) {
            const auto snapshot = device_snapshot(adapter_limit);
            if (snapshot.finished) {
                device = snapshot.device;
                if (!device) device_status = snapshot.error;
            } else if (snapshot.started) {
                device_status = "Matrix GPU initialization is running in the background.";
            }
        }
        const auto key = shape_key(batch, output.size());
        auto& rates = shape_rates[key];
        enum class Route { cpu, gpu, mixed };
        Route selected = Route::gpu;
        if (compute == Compute::automatic) {
            if (!device || !device_usable || lanes == 1) {
                selected = Route::cpu;
            } else if (rates.cpu_observations == 0) {
                selected = Route::cpu;
            } else if (rates.gpu_observations == 0) {
                selected = Route::gpu;
            } else if (!under_pressure && rates.calls % 16 == 15) {
                selected = rates.cpu_seconds_per_hypothesis <= rates.gpu_seconds_per_hypothesis
                    ? Route::gpu : Route::cpu;
            } else {
                const double faster = std::min(rates.cpu_seconds_per_hypothesis,
                                               rates.gpu_seconds_per_hypothesis);
                const double occupied_cpu = rates.cpu_seconds_per_hypothesis *
                    double(lanes) / (lanes - device_lanes(true));
                const double device_time = rates.gpu_seconds_per_hypothesis;
                const double share = occupied_cpu / (occupied_cpu + device_time);
                const bool useful_shards = output.size() * std::min(share, 1. - share) >= 8;
                const bool plausible = useful_shards && share * device_time < faster;
                const bool measured_mixed_winner = rates.mixed_observations > 0 &&
                    rates.mixed_seconds_per_hypothesis < faster * .98;
                const bool probe_mixed = plausible &&
                    (rates.mixed_observations == 0 || (!under_pressure && rates.calls - rates.last_mixed >= 32));
                selected = measured_mixed_winner || probe_mixed ? Route::mixed :
                    (rates.cpu_seconds_per_hypothesis <= rates.gpu_seconds_per_hypothesis
                         ? Route::cpu : Route::gpu);
            }
        }

        if (compute == Compute::cpu ||
            (compute == Compute::automatic && selected == Route::cpu)) {
            const auto start = Clock::now();
            const auto snapshot = compute == Compute::automatic
                ? device_snapshot(adapter_limit) : DeviceSnapshot{};
            const auto helper_limit = compute == Compute::automatic && snapshot.pending && lanes > 1
                ? lanes - 2 : lanes - 1;
            parallel(output.size(), stop, [&](std::size_t i) {
                output[i] = score_cpu(batch, batch.hypotheses[i]);
            }, helper_limit);
            const double elapsed = seconds(start);
            processing.route = compute == Compute::automatic && !device_usable
                ? "CPU fallback" : "CPU";
            update_device_identity(processing);
            if (!device_usable || !device) {
                processing.device_status = device_status;
                if (compute == Compute::automatic && !device && snapshot.started == false)
                    processing.device_status = "GPU setup deferred until recurring CPU work warrants initialization.";
            }
            add_work(processing.cpu, output.size(), elapsed);
            rates.cpu_seconds_per_hypothesis = update_rate(
                rates.cpu_seconds_per_hypothesis, elapsed / output.size());
            ++rates.cpu_observations;
            rates.cpu_total_seconds += elapsed;
            ++rates.calls;
            if (compute == Compute::automatic && device_usable && !device &&
                lanes > 1 && rates.cpu_observations >= 4 &&
                rates.cpu_total_seconds >= .8) {
                request_device_initialization(adapter_limit);
                processing.device_status = "Matrix GPU initialization started after sustained CPU work.";
            }
            return;
        }

        const auto device_start = Clock::now();
        DeviceScore device_cost;
        std::string error;
        if (compute == Compute::gpu || (compute == Compute::automatic && selected == Route::gpu)) {
            if (!device_usable) throw Error("Matrix GPU scoring is unavailable: " + device_status);
            if (!score_energy_device(batch, output, processing, stop, device_lanes(false), under_pressure)) {
                if (compute == Compute::gpu)
                    throw Error("Matrix GPU scoring failed: " + device_status);
                const auto fallback_start = Clock::now();
                parallel(output.size(), stop, [&](std::size_t i) {
                    output[i] = score_cpu(batch, batch.hypotheses[i]);
                });
                const double fallback = seconds(fallback_start);
                add_work(processing.cpu, output.size(), fallback);
                processing.route = "CPU fallback";
                update_device_identity(processing);
                processing.device_status = device_status;
                return;
            }
            rates.gpu_seconds_per_hypothesis = update_rate(
                rates.gpu_seconds_per_hypothesis, processing.gpu.last_seconds / output.size());
            ++rates.gpu_observations;
            ++rates.calls;
            processing.route = "GPU";
            return;
        }

        const double device_rate = rates.mixed_gpu_seconds_per_hypothesis > 0.
            ? rates.mixed_gpu_seconds_per_hypothesis : rates.gpu_seconds_per_hypothesis;
        const double cpu_rate = rates.mixed_cpu_seconds_per_hypothesis > 0.
            ? rates.mixed_cpu_seconds_per_hypothesis : rates.cpu_seconds_per_hypothesis;
        std::size_t gpu_count = (device_rate > 0. && cpu_rate > 0.)
            ? static_cast<std::size_t>(std::llround(output.size() * cpu_rate /
                                                    (cpu_rate + device_rate)))
            : (output.size() + 1) / 2;
        gpu_count = std::clamp<std::size_t>(gpu_count, 1, output.size() - 1);
        const auto cpu_hypotheses = batch.hypotheses.subspan(gpu_count);
        const auto gpu_hypotheses = batch.hypotheses.first(gpu_count);
        const auto coordinators = device_lanes(true);
        double cpu_elapsed = 0.;
        std::exception_ptr cpu_failure;
        execution::Task cpu_thread([&] {
            const auto cpu_started = Clock::now();
            try {
                const ScoreBatch cpu_batch{batch.rows, batch.positions, cpu_hypotheses, batch.tone_count,
                                           batch.phases, batch.map_bank};
                parallel(cpu_hypotheses.size(), stop, [&](std::size_t i) {
                    output[gpu_count + i] = score_cpu(cpu_batch, cpu_batch.hypotheses[i]);
                }, lanes - 1 - coordinators);
            } catch (...) { cpu_failure = std::current_exception(); }
            cpu_elapsed = seconds(cpu_started);
        });
        const ScoreBatch gpu_batch{batch.rows, batch.positions, gpu_hypotheses, batch.tone_count,
                                   batch.phases, batch.map_bank};
        const bool gpu_success = device->score_assigned(gpu_batch, output.first(gpu_count), device_cost, error,
                                                       coordinators, under_pressure);
        const double gpu_elapsed = seconds(device_start);
        if (cpu_thread.joinable()) cpu_thread.join();
        const double mixed_elapsed = seconds(device_start);
        if (cpu_failure) std::rethrow_exception(cpu_failure);
        if (stop.stop_requested()) throw Error("Matrix scoring was cancelled.");

        if (!gpu_success) {
            device_usable = false;
            device_status = error.empty() ? "Matrix GPU assignment failed." : error;
            if (!cpu_hypotheses.empty())
                add_work(processing.cpu, cpu_hypotheses.size(), cpu_elapsed);
            // Default mode completes the same public hypotheses on CPU before
            // returning. It never commits a partial accelerator result.
            const auto fallback_start = Clock::now();
            ScoreBatch full{batch.rows, batch.positions, batch.hypotheses, batch.tone_count,
                            batch.phases, batch.map_bank};
            parallel(output.size(), stop, [&](std::size_t i) {
                output[i] = score_cpu(full, full.hypotheses[i]);
            });
            const double fallback = seconds(fallback_start);
            add_work(processing.cpu, output.size(), fallback);
            processing.route = "CPU fallback";
            update_device_identity(processing);
            processing.device_status = device_status;
            return;
        }
        if (stop.stop_requested()) throw Error("Matrix scoring was cancelled.");
        update_device(processing, device_cost, gpu_count, gpu_elapsed);
        if (!cpu_hypotheses.empty()) add_work(processing.cpu, cpu_hypotheses.size(), cpu_elapsed);
        rates.mixed_gpu_seconds_per_hypothesis = update_rate(
            rates.mixed_gpu_seconds_per_hypothesis,
            gpu_elapsed / std::max<std::size_t>(1, gpu_count));
        if (!cpu_hypotheses.empty())
            rates.mixed_cpu_seconds_per_hypothesis = update_rate(
                rates.mixed_cpu_seconds_per_hypothesis, cpu_elapsed / cpu_hypotheses.size());
        rates.mixed_seconds_per_hypothesis = update_rate(
            rates.mixed_seconds_per_hypothesis, mixed_elapsed / output.size());
        ++rates.mixed_observations;
        rates.last_mixed = ++rates.calls;
        processing.route = cpu_hypotheses.empty() ? "GPU" : "CPU + GPU";
    }

    bool coherent_ready() {
        if (compute == Compute::cpu) return false;
        if (!device) {
            auto snapshot = device_snapshot(adapter_limit);
            if (snapshot.finished) {
                device = std::move(snapshot.device);
                if (!device) device_status = std::move(snapshot.error);
            }
        }
        return bool(device);
    }

    bool energy_comparison_ready(const ScoreBatch& batch) const {
        if (!device || !device_usable) return false;
        const auto found = shape_rates.find(shape_key(batch, batch.hypotheses.size()));
        return found != shape_rates.end() && found->second.cpu_observations && found->second.gpu_observations;
    }

    bool score_energy_device(const ScoreBatch& batch, std::span<Maximum> output,
                             Processing& processing, std::stop_token stop,
                             unsigned coordinators, bool under_pressure) {
        if (!device || !device_usable) return false;
        if (stop.stop_requested()) throw Error("Matrix scoring was cancelled.");
        const auto start = Clock::now();
        DeviceScore cost;
        std::string error;
        const bool success = device->score_assigned(batch, output, cost, error,
                                                    coordinators, under_pressure);
        if (stop.stop_requested()) throw Error("Matrix scoring was cancelled.");
        if (success) {
            update_device(processing, cost, output.size(), seconds(start));
        } else {
            device_usable = false;
            device_status = error.empty() ? "Matrix GPU assignment failed." : std::move(error);
            processing.device_status = device_status;
        }
        return success;
    }

    bool score_coherent(const CoherentScoreBatch& batch, std::span<CoherentMaximum> output,
                        Processing& processing, std::stop_token stop, std::string& error,
                        unsigned coordinators, bool under_pressure) {
        if (stop.stop_requested()) throw Error("Matrix scoring was cancelled.");
        if (!coherent_ready()) {
            error = device_status.empty() ? "The Matrix Vulkan device is unavailable." : device_status;
            return false;
        }
        DeviceScore cost;
        const auto start = Clock::now();
        const bool success = device->score_coherent_assigned(batch, output, cost, error,
                                                            coordinators, under_pressure);
        if (stop.stop_requested()) throw Error("Matrix scoring was cancelled.");
        if (success) {
            update_device_identity(processing, &cost);
            processing.gpu_map_bytes_total += cost.map_bytes;
            update_adapters(processing, cost, true);
            add_work(processing.coherent_vulkan, output.size() * words, seconds(start));
        }
        return success;
    }

    struct Rates {
        double cpu_seconds_per_hypothesis = 0.;
        double gpu_seconds_per_hypothesis = 0.;
        double mixed_seconds_per_hypothesis = 0.;
        double mixed_cpu_seconds_per_hypothesis = 0.;
        double mixed_gpu_seconds_per_hypothesis = 0.;
        double cpu_total_seconds = 0.;
        unsigned cpu_observations = 0, gpu_observations = 0, mixed_observations = 0, calls = 0, last_mixed = 0;
    };

    using ShapeKey = std::tuple<unsigned, std::uint32_t, std::size_t, std::size_t, std::size_t>;

    static ShapeKey shape_key(const ScoreBatch& batch, std::size_t hypothesis_count) {
        const auto row_stride = batch.hypotheses.empty() ? 0U : batch.hypotheses.front().row_stride;
        return std::tuple{batch.tone_count, row_stride, hypothesis_count,
                          batch.rows.size() / projection_bins,
                          batch.positions.size() / words};
    }

    static double update_rate(double previous, double current) {
        if (!(current > 0.) || !std::isfinite(current)) return previous;
        return previous == 0. ? current : .75 * previous + .25 * current;
    }

    void update_device_identity(Processing& processing, const DeviceScore* completed = nullptr) const {
        if (completed && !completed->assignments.empty()) {
            const auto& assignments = completed->assignments;
            const auto current = std::ranges::find(assignments, processing.device_uuid,
                [](const auto& work) { return std::optional{work.uuid}; });
            const auto active = current != assignments.end()
                ? current : std::ranges::max_element(assignments, {}, &DeviceScore::Assignment::hypotheses);
            processing.device = active->name;
            processing.device_uuid = active->uuid;
            processing.device_pci_address = active->pci;
            return;
        }
        if (!processing.adapters.empty()) return;
        processing.device = device ? device->name() : std::string{};
        processing.device_uuid = device ? device->uuid() : std::nullopt;
        processing.device_pci_address = device ? device->pci_address() : std::nullopt;
    }

    static void update_adapters(Processing& processing, const DeviceScore& cost, bool coherent) {
        for (const auto& done : cost.assignments) {
            auto found = std::ranges::find(processing.adapters, done.uuid, &AdapterWork::uuid);
            if (found == processing.adapters.end()) {
                processing.adapters.push_back({.uuid = done.uuid, .name = done.name,
                                                .energy = {}, .coherent = {}, .projection = {}, .tensor = {}});
                found = processing.adapters.end() - 1;
            }
            add_work(coherent ? found->coherent : found->energy,
                     done.hypotheses * (coherent ? words : 1), done.seconds);
        }
    }

    void update_device(Processing& processing, const DeviceScore& cost,
                       std::size_t count, double elapsed) {
        update_device_identity(processing, &cost);
        processing.device_status.clear();
        processing.row_bytes = cost.row_bytes;
        processing.map_bytes = cost.map_bytes;
        processing.gpu_map_bytes_total += cost.map_bytes;
        processing.result_bytes = cost.result_bytes;
        processing.upload_seconds = cost.upload_seconds;
        processing.command_seconds = cost.command_seconds;
        processing.readback_seconds = cost.readback_seconds;
        processing.refine_seconds = cost.refine_seconds;
        add_work(processing.gpu, count, elapsed);
        update_adapters(processing, cost, false);
    }

    Compute compute;
    unsigned lanes, adapter_limit;
    std::shared_ptr<DeviceScorer> device;
    std::string device_status;
    std::map<ShapeKey, Rates> shape_rates;
    bool device_usable = true;
    execution::Mutex mutex;
    execution::StopCondition ready, finished;
    std::vector<execution::Task> threads;
    std::function<void(std::size_t)> action;
    std::unique_ptr<std::stop_callback<std::function<void()>>> batch_stop_callback;
    std::stop_token batch_stop;
    std::atomic<std::size_t> next{0};
    std::size_t count = 0, active_helpers = 0, batch_helpers = 0, generation = 0;
    std::exception_ptr failure;
    bool stopping = false;
};

EnergySearch::EnergySearch(Compute compute, unsigned workers, bool require_coherent, unsigned adapter_limit)
    : impl_(std::make_unique<Impl>(compute, workers, require_coherent, adapter_limit)) {}
EnergySearch::~EnergySearch() = default;
void EnergySearch::score(const ScoreBatch& batch, std::span<Maximum> output,
                         Processing& processing, std::stop_token stop, bool under_pressure) {
    impl_->score(batch, output, processing, stop, under_pressure);
}
void EnergySearch::parallel(std::size_t count, std::stop_token stop,
                            const std::function<void(std::size_t)>& action) {
    const bool reserve_initializer = impl_->compute == Compute::automatic &&
                                     impl_->lanes > 1 && device_snapshot(impl_->adapter_limit).pending;
    impl_->parallel(count, stop, action, impl_->lanes - 1 - reserve_initializer);
}
void EnergySearch::parallel_during(std::size_t count, std::stop_token stop,
                                  const std::function<void(std::size_t)>& cpu,
                                  const std::function<void()>& device, unsigned device_lanes) {
    const bool reserve_initializer = impl_->compute == Compute::automatic &&
                                     impl_->lanes > 1 && device_snapshot(impl_->adapter_limit).pending;
    if (count == 0 || impl_->lanes <= device_lanes + reserve_initializer) {
        device();
        parallel(count, stop, cpu);
        return;
    }
    std::exception_ptr cpu_failure;
    execution::Task cpu_thread([&] {
        try {
            impl_->parallel(count, stop, cpu, impl_->lanes - 1 - device_lanes - reserve_initializer);
        } catch (...) {
            cpu_failure = std::current_exception();
        }
    });
    device();
    cpu_thread.join();
    if (cpu_failure) std::rethrow_exception(cpu_failure);
}
void EnergySearch::request_accelerator() {
    if (impl_->compute == Compute::automatic && impl_->lanes > 1 && !impl_->device)
        request_device_initialization(impl_->adapter_limit);
}
bool EnergySearch::coherent_ready() { return impl_->coherent_ready(); }
bool EnergySearch::energy_comparison_ready(const ScoreBatch& batch) const {
    return impl_->energy_comparison_ready(batch);
}
bool EnergySearch::score_energy_device(const ScoreBatch& batch, std::span<Maximum> output,
                                      Processing& processing, std::stop_token stop,
                                      unsigned device_lanes, bool under_pressure) {
    validate_batch(batch);
    if (output.size() != batch.hypotheses.size())
        throw Error("Matrix output count must match the public hypothesis batch.");
    return impl_->score_energy_device(batch, output, processing, stop, device_lanes, under_pressure);
}
unsigned EnergySearch::device_lanes(bool cpu_concurrent) const noexcept {
    return impl_->device_lanes(cpu_concurrent);
}
unsigned EnergySearch::available_coordinators() const {
    const bool initializing = impl_->compute == Compute::automatic && impl_->lanes > 1 &&
                              device_snapshot(impl_->adapter_limit).pending;
    return impl_->lanes - initializing;
}
bool EnergySearch::score_coherent(const CoherentScoreBatch& batch, std::span<CoherentMaximum> output,
                                  Processing& processing, std::stop_token stop, std::string& error,
                                  unsigned device_lanes, bool under_pressure) {
    return impl_->score_coherent(batch, output, processing, stop, error, device_lanes, under_pressure);
}

} // namespace datapump::matrix::detail
