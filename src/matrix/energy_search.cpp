#include "matrix/energy_search.hpp"
#include "../dsp_cancelled.hpp"

#include "matrix/lanes.hpp"
#include "matrix/vulkan_placement.hpp"
#include "datapump/execution.hpp"
#include "datapump/execution_resources.hpp"
#include "datapump/types.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <chrono>
#include <exception>
#include <limits>
#include <mutex>
#include <stdexcept>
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
            !valid_bin_offsets(batch, hypothesis) ||
            hypothesis.first_tone > batch.positions.size() / words ||
            batch.tone_count > batch.positions.size() / words - hypothesis.first_tone ||
            hypothesis.first_row >= row_count ||
            batch.tone_count - 1 > (row_count - 1 - hypothesis.first_row) / hypothesis.row_stride)
            throw Error("Matrix hypothesis exceeds its admitted projection or map tile.");
    }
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
        const auto offset = _mm256_set1_epi32(2 * first_bin + hypothesis.shift + int(bin_offset(batch, hypothesis, tone)));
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

// One pass over the keyed maps serves every adjacent carrier shift of one
// start and address: the shifted bins of a tone and word are neighbours in
// the same power row. Each word accumulator still receives its tones in
// ascending order, so every sum equals the per-hypothesis scorer bit for bit.
// The moments keep that scorer's sequential word order within each lane.
constexpr unsigned shift_lane_limit = 32;
constexpr unsigned shift_word_tile = 128;

template <unsigned Lanes>
DATAPUMP_MATRIX_LANE_INLINE void score_cpu_shifts_body(const ScoreBatch& batch, std::span<const Hypothesis> run,
                                                       std::span<Maximum> output, float* scores) {
    const auto count = static_cast<unsigned>(run.size());
    const auto& first = run.front();
    const auto* rows = batch.rows.data() + std::size_t(first.first_row) * projection_bins;
    const auto row_step = std::size_t(first.row_stride) * projection_bins;
    const auto* maps = batch.positions.data() + std::size_t(first.first_tone) * words;
    const auto base = unsigned(2 * first_bin + first.shift);
    std::fill(scores, scores + std::size_t(words) * Lanes, 0.f);
    for (unsigned first_word = 0; first_word < words; first_word += shift_word_tile) {
        for (std::size_t tone = 0; tone < batch.tone_count; ++tone) {
            const auto* row = rows + tone * row_step;
            const auto* map = maps + tone * words + first_word;
            auto* tile = scores + std::size_t(first_word) * Lanes;
            const auto shifted = base + bin_offset(batch, first, tone);
            for (unsigned word = 0; word < shift_word_tile; ++word, tile += Lanes) {
                // The lanes are consecutive bins from the first shift's bin.
                // Only a window that crosses zero frequency leaves the row.
                const auto bin = (shifted + 2 * map[word]) & (projection_bins - 1);
                if (bin + Lanes <= projection_bins) [[likely]] {
                    lanes::add<Lanes>(tile, row + bin);
                } else {
                    float wrapped[Lanes];
                    for (unsigned lane = 0; lane < Lanes; ++lane)
                        wrapped[lane] = row[(bin + lane) & (projection_bins - 1)];
                    lanes::add<Lanes>(tile, wrapped);
                }
            }
        }
    }

    float best[Lanes], finite[Lanes];
    std::uint32_t best_word[Lanes];
    double mean[Lanes], squared[Lanes];
    lanes::word_moments<Lanes>(scores, best, best_word, mean, squared, finite);
    // Padding lanes read neighbouring bins that are not hypotheses.
    for (unsigned lane = 0; lane < count; ++lane)
        if (!(finite[lane] == 0.f)) throw Error("Matrix word score overflowed FP32");
    for (unsigned lane = 0; lane < count; ++lane) {
        Maximum result{best[lane], best_word[lane]};
        result.mean = static_cast<float>(mean[lane]);
        result.deviation = static_cast<float>(std::sqrt(squared[lane] / static_cast<double>(words)));
        output[lane] = result;
    }
}

template <bool>
DATAPUMP_MATRIX_LANE_INLINE void score_cpu_shifts_lanes(const ScoreBatch& batch, std::span<const Hypothesis> run,
                                                        std::span<Maximum> output, float* scores) {
    if (run.size() <= 4) {
        score_cpu_shifts_body<4>(batch, run, output, scores);
        return;
    }
    switch ((run.size() + 7) / 8) {
    case 1: score_cpu_shifts_body<8>(batch, run, output, scores); break;
    case 2: score_cpu_shifts_body<16>(batch, run, output, scores); break;
    case 3: score_cpu_shifts_body<24>(batch, run, output, scores); break;
    default: score_cpu_shifts_body<32>(batch, run, output, scores); break;
    }
}

#if defined(DATAPUMP_MATRIX_HAS_TARGET_AVX2)
__attribute__((target("avx2")))
void score_cpu_shifts_avx2(const ScoreBatch& batch, std::span<const Hypothesis> run,
                           std::span<Maximum> output, float* scores) {
    score_cpu_shifts_lanes<true>(batch, run, output, scores);
}
#endif

void score_cpu_shifts_portable(const ScoreBatch& batch, std::span<const Hypothesis> run,
                               std::span<Maximum> output, float* scores) {
    score_cpu_shifts_lanes<false>(batch, run, output, scores);
}

using Scorers = std::vector<std::shared_ptr<DeviceScorer>>;

// Receivers in one process share the adapters. Each adapter runs one
// session at a time; a waiting session holds no work.
class ExclusiveScorer final : public DeviceScorer {
public:
    explicit ExclusiveScorer(std::unique_ptr<DeviceScorer> scorer) : scorer_(std::move(scorer)) {}
    bool score(const ScoreBatch& batch, std::span<Maximum> output, DeviceScore& receipt, std::string& error,
               const HypothesisClaim& claim = {}) override {
        std::lock_guard lock(session_);
        return scorer_->score(batch, output, receipt, error, claim);
    }
    bool score_coherent(const CoherentScoreBatch& batch, std::span<CoherentMaximum> output, DeviceScore& receipt,
                        std::string& error, const HypothesisClaim& claim = {}) override {
        std::lock_guard lock(session_);
        return scorer_->score_coherent(batch, output, receipt, error, claim);
    }
    std::optional<bool> try_score(const ScoreBatch& batch, std::span<Maximum> output, DeviceScore& receipt,
                                  std::string& error, const HypothesisClaim& claim) override {
        std::unique_lock lock(session_, std::try_to_lock);
        if (!lock) return std::nullopt;
        return scorer_->score(batch, output, receipt, error, claim);
    }
    std::optional<bool> try_score_coherent(const CoherentScoreBatch& batch, std::span<CoherentMaximum> output,
                                           DeviceScore& receipt, std::string& error,
                                           const HypothesisClaim& claim) override {
        std::unique_lock lock(session_, std::try_to_lock);
        if (!lock) return std::nullopt;
        return scorer_->score_coherent(batch, output, receipt, error, claim);
    }
    std::optional<bool> energy_session(bool wait, const std::function<bool(DeviceScorer&)>& work) override {
        std::unique_lock lock(session_, std::defer_lock);
        if (wait) lock.lock();
        else if (!lock.try_lock()) return std::nullopt;
        return work(*scorer_);
    }
    std::string name() const override { return scorer_->name(); }
    std::optional<std::array<std::uint8_t, 16>> uuid() const override { return scorer_->uuid(); }
    std::optional<execution::PciAddress> pci_address() const override { return scorer_->pci_address(); }

private:
    std::unique_ptr<DeviceScorer> scorer_;
    execution::Mutex session_;
};

// Opens the preferred physical adapters, one scorer each. Every adapter
// later takes its own share of a scoring round.
struct AdapterScorer {
    MatrixVulkanAdapter adapter;
    std::shared_ptr<DeviceScorer> scorer;
};

std::vector<AdapterScorer> make_adapter_scorers(std::string& error, unsigned limit, unsigned rotation = 0) {
    std::vector<AdapterScorer> scorers;
    auto adapters = matrix_vulkan_adapters(error);
    rotate_vulkan_adapters(adapters, rotation);
    for (auto& adapter : adapters) {
        if (scorers.size() >= limit) break;
        if (auto device = make_device_scorer(error, adapter.index))
            scorers.push_back({std::move(adapter), std::make_shared<ExclusiveScorer>(std::move(device))});
    }
    if (!scorers.empty()) error.clear();
    return scorers;
}

struct SharedDeviceState {
    execution::Mutex mutex;
    execution::StopCondition settled;
#ifdef DATAPUMP_MATRIX_VULKAN
    std::thread worker;
#endif
    std::vector<AdapterScorer> devices;
    std::string error;
    std::chrono::steady_clock::time_point requested;
    bool started = false;
    bool finished = false;
};

// Setup of one adapter takes well under a second on the tested devices. For
// this long per requested adapter, the scoring lanes leave it a processor.
constexpr std::chrono::seconds initializer_processor_time{2};

SharedDeviceState& shared_device_state(unsigned adapter_limit) {
    // A later search in this process reuses the devices, so the lease and
    // its completion state stay until process exit.
    static auto* states = new std::array<SharedDeviceState, 4>;
    return (*states)[adapter_limit - 1];
}

struct DeviceSnapshot {
    std::vector<AdapterScorer> devices;
    std::string error;
    bool started = false;
    bool finished = false;
};

DeviceSnapshot device_snapshot(unsigned adapter_limit) {
    auto& state = shared_device_state(adapter_limit);
    std::lock_guard lock(state.mutex);
    return {state.devices, state.error, state.started, state.finished};
}

bool request_device_initialization(unsigned adapter_limit) {
    auto& state = shared_device_state(adapter_limit);
    std::lock_guard lock(state.mutex);
    if (state.started) return false;
    state.started = true;
    state.requested = std::chrono::steady_clock::now();
#ifdef DATAPUMP_MATRIX_VULKAN
    try {
        state.worker = std::thread([&state, adapter_limit] {
            std::string error;
            std::vector<AdapterScorer> devices;
            try {
                devices = make_adapter_scorers(error, adapter_limit);
            } catch (const std::exception& exception) {
                error = exception.what();
            } catch (...) {
                error = "Unknown failure during Matrix GPU initialization.";
            }
            {
                std::lock_guard completed_lock(state.mutex);
                state.devices = std::move(devices);
                state.error = std::move(error);
                state.finished = true;
            }
            state.settled.notify_all();
        });
        return true;
    } catch (const std::exception& exception) {
        state.error = exception.what();
        state.finished = true;
    }
#else
    // A CPU-only or cooperative build has no device to initialize.
    make_adapter_scorers(state.error, adapter_limit);
    state.finished = true;
#endif
    return false;
}

// A process that ends while a driver is still creating its device has
// crashed and has hung inside that driver's finalizers. The receiver that
// starts initialization joins it before ending. Other receivers may share
// the finished devices without owning or waiting for the setup thread.
void await_device_initialization(unsigned adapter_limit) {
    auto& state = shared_device_state(adapter_limit);
    std::unique_lock lock(state.mutex);
    state.settled.wait(lock, [&] { return !state.started || state.finished; });
#ifdef DATAPUMP_MATRIX_VULKAN
    // The initializer takes no lock after it reports completion.
    if (state.worker.joinable()) state.worker.join();
#endif
}
} // namespace

Maximum score_cpu(const ScoreBatch& batch, const Hypothesis& hypothesis) {
    if (batch.tone_count == 0) throw Error("Matrix score has no tones.");
    const auto row_count = batch.rows.size() / projection_bins;
    if (batch.rows.size() % projection_bins || !hypothesis.row_stride ||
        !valid_bin_offsets(batch, hypothesis) ||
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
        const auto shift = hypothesis.shift + int(bin_offset(batch, hypothesis, tone));
        for (std::size_t word = 0; word < words; ++word) {
            const auto signed_bin = 2 * (first_bin + std::int64_t(batch.positions[map + word])) +
                                    shift;
            const auto index = static_cast<std::size_t>((signed_bin % projection_bins +
                                                         projection_bins) % projection_bins);
            scores[word] += batch.rows[base + index];
        }
    }
    return summarize_scores(scores);
}

static std::size_t shift_run_length(std::span<const Hypothesis> hypotheses, std::size_t first, std::size_t limit) {
    const auto& head = hypotheses[first];
    std::size_t length = 1;
    limit = std::min(limit, hypotheses.size() - first);
    while (length < limit) {
        const auto& next = hypotheses[first + length];
        if (next.first_row != head.first_row || next.first_tone != head.first_tone ||
            next.row_stride != head.row_stride ||
            next.first_bin_offset != head.first_bin_offset ||
            std::int64_t(next.shift) != std::int64_t(head.shift) + std::int64_t(length))
            break;
        ++length;
    }
    return length;
}

std::vector<ShiftRun> shift_runs(std::span<const Hypothesis> hypotheses, std::size_t limit) {
    std::vector<ShiftRun> runs;
    for (std::size_t first = 0; first < hypotheses.size();) {
        const auto length = shift_run_length(hypotheses, first, std::max<std::size_t>(1, limit));
        runs.push_back({first, length});
        first += length;
    }
    return runs;
}

void score_cpu_shifts(const ScoreBatch& batch, std::span<const Hypothesis> run, std::span<Maximum> output) {
    if (run.size() != output.size()) throw Error("Matrix shift run and output differ in size.");
    if (run.empty()) return;
    const auto& first = run.front();
    const auto row_count = batch.rows.size() / projection_bins;
    if (batch.tone_count == 0 || batch.rows.size() % projection_bins || !first.row_stride ||
        !valid_bin_offsets(batch, first) ||
        first.first_row >= row_count ||
        batch.tone_count - 1 > (row_count - 1 - first.first_row) / first.row_stride ||
        first.first_tone > batch.positions.size() / words ||
        batch.tone_count > batch.positions.size() / words - first.first_tone)
        throw Error("Matrix scoring hypothesis exceeds its admitted batch.");
    // Two lanes do not repay the wider accumulators. A shift outside the
    // projection takes the per-hypothesis route and its bounds report.
    const bool adjacent = shift_run_length(run, 0, run.size()) == run.size();
    constexpr std::int64_t radius = projection_bins / 2;
    if (!adjacent || run.size() < shift_batch_minimum || run.size() > shift_lane_limit ||
        first.shift < -radius || std::int64_t(first.shift) + std::int64_t(run.size()) - 1 > radius) {
        for (std::size_t index = 0; index < run.size(); ++index) output[index] = score_cpu(batch, run[index]);
        return;
    }
    thread_local std::vector<float> scratch;
    const std::size_t lanes = run.size() <= 4 ? 4 : (run.size() + 7u) & ~std::size_t(7);
    if (scratch.size() < std::size_t(words) * lanes) scratch.resize(std::size_t(words) * lanes);
#if defined(DATAPUMP_MATRIX_HAS_TARGET_AVX2)
    if (cpu_has_avx2()) {
        score_cpu_shifts_avx2(batch, run, output, scratch.data());
        return;
    }
#endif
    score_cpu_shifts_portable(batch, run, output, scratch.data());
}

struct EnergySearch::Impl {
    explicit Impl(Compute requested, unsigned count, bool require_coherent, unsigned limit, unsigned rotation)
        : compute(requested), lanes(count), adapter_limit(limit), adapter_rotation(rotation) {
        if (lanes == 0 || lanes > 4096) throw Error("Matrix worker budget is outside the supported range.");
        if (adapter_limit == 0 || adapter_limit > 4) throw Error("Matrix Vulkan scoring supports one to four adapters.");
        if (requested == Compute::gpu || require_coherent) {
            adopt_scorers(make_adapter_scorers(device_status, adapter_limit, adapter_rotation));
            if (devices.empty())
                throw Error("Matrix GPU scoring was required but is unavailable: " + device_status);
        }
#ifndef DATAPUMP_MATRIX_VULKAN
        if (requested == Compute::automatic) request_device_initialization(adapter_limit);
#endif
        threads.reserve(lanes - 1);
        parking.reserve(lanes - 1);
    }

    ~Impl() {
        for (auto& parked : parking) {
            {
                std::lock_guard lock(parked->mutex);
                parked->stopping = true;
            }
            parked->ready.notify_one();
        }
        for (auto& thread : threads) thread.request_stop();
        threads.clear();
        if (initializes_devices) await_device_initialization(adapter_limit);
    }

    // Where one lane waits between batches. A batch wakes its lanes as a
    // tree: the caller wakes the first few, and each lane wakes its own few
    // before it takes work. Lanes woken through one shared condition return
    // through one mutex, one after another, so the start of a batch grew
    // with the number of lanes. A tree starts them in a time that grows
    // with its depth.
    struct alignas(64) Parked {
        execution::Mutex mutex;
        execution::Condition ready;
        std::size_t signal = 0; // The batch this lane was last woken for.
        bool stopping = false;
    };
    static constexpr std::size_t wake_fanout = 4;

    // The caller is position 0 and helper lane i is position i + 1. A lane
    // is woken at most once in a batch. One that finds every job taken
    // wakes no other, so a small batch does not start the whole pool.
    void wake_from(std::size_t position) {
        for (std::size_t child = wake_fanout * position + 1; child <= wake_fanout * position + wake_fanout; ++child) {
            const auto lane = child - 1;
            if (lane >= batch_helpers || next.load(std::memory_order_relaxed) >= count) return;
            auto& parked = *parking[lane];
            pending.fetch_add(1, std::memory_order_acq_rel);
            {
                std::lock_guard lock(parked.mutex);
                parked.signal = generation;
            }
            parked.ready.notify_one();
        }
    }

    // A lane that leaves a batch. The caller waits until every lane it or
    // another lane woke has left.
    void leave() {
        if (pending.fetch_sub(1, std::memory_order_acq_rel) != 1) return;
        std::lock_guard lock(mutex);
        finished.notify_one();
    }

    void worker(unsigned lane) {
        auto& parked = *parking[lane];
        std::size_t seen = 0;
        for (;;) {
            {
                std::unique_lock lock(parked.mutex);
                parked.ready.wait(lock, [&] { return parked.stopping || parked.signal != seen; });
                if (parked.signal == seen) return;
                seen = parked.signal;
            }
            wake_from(lane + 1);
            run_jobs();
            leave();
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
                return;
            }
        }
    }

    void parallel(std::size_t job_count, std::stop_token stop,
                  const std::function<void(std::size_t)>& job,
                  unsigned helper_limit = std::numeric_limits<unsigned>::max()) {
        if (job_count == 0) return;
        if (stop.stop_requested()) throw DspCancelled("Matrix scoring was cancelled.");
        std::unique_lock lock(mutex);
        if (pending.load(std::memory_order_acquire) || action)
            throw Error("Matrix worker pool does not allow nested batches.");
        const auto desired_helpers = std::min<unsigned>(
            static_cast<unsigned>(std::min<std::size_t>(lanes - 1, job_count - 1)),
            helper_limit);
        while (threads.size() < desired_helpers) {
            const auto lane = static_cast<unsigned>(threads.size());
            parking.push_back(std::make_unique<Parked>());
            try {
                threads.emplace_back([this, lane] { worker(lane); });
            } catch (...) {
                parking.pop_back();
                throw;
            }
        }
        action = job;
        count = job_count;
        next.store(0, std::memory_order_relaxed);
        failure = {};
        batch_stop = stop;
        batch_helpers = desired_helpers;
        ++generation;
        pending.store(1, std::memory_order_release);
        lock.unlock();

        wake_from(0);
        run_jobs();

        lock.lock();
        if (pending.fetch_sub(1, std::memory_order_acq_rel) != 1)
            finished.wait(lock, [&] { return pending.load(std::memory_order_acquire) == 0; });
        const auto thrown = failure;
        const bool cancelled = stop.stop_requested();
        action = {};
        count = 0;
        batch_stop = {};
        lock.unlock();
        if (thrown) std::rethrow_exception(thrown);
        if (cancelled) throw DspCancelled("Matrix scoring was cancelled.");
    }

    void adopt_scorers(std::vector<AdapterScorer> ready) {
        devices.reserve(ready.size());
        for (auto& entry : ready) devices.push_back(std::move(entry.scorer));
    }

    // Adopt the adapters once background initialization has finished.
    const Scorers& scorers() {
        if (compute != Compute::cpu && devices.empty()) {
            auto snapshot = device_snapshot(adapter_limit);
            if (snapshot.finished) {
                rotate_vulkan_adapters(snapshot.devices, adapter_rotation, &AdapterScorer::adapter);
                adopt_scorers(std::move(snapshot.devices));
                if (devices.empty()) device_status = std::move(snapshot.error);
            } else if (snapshot.started) {
                device_status = "Matrix GPU initialization is running in the background.";
            } else {
                device_status = "GPU setup deferred until recurring CPU work warrants initialization.";
            }
        }
        return devices;
    }

    // Lanes kept idle while devices initialize in the background. The
    // initializing thread needs a processor. With twice as many lanes as
    // processors it would get half of one, and setup would take twice as
    // long while the host alone scores every round. For a bounded time the
    // lanes that run therefore leave one processor free. After that one lane
    // stays back as before, so setup that never settles keeps no processor.
    unsigned held_for_initializer() const {
        if (!initializes_devices) return 0;
        auto& state = shared_device_state(adapter_limit);
        std::lock_guard lock(state.mutex);
        if (state.finished) return 0;
        const auto recent = std::chrono::steady_clock::now() - state.requested <
                            initializer_processor_time * adapter_limit;
        if (recent && processors > 1 && lanes >= processors) return lanes - (processors - 1);
        return 1;
    }

    Compute compute;
    unsigned lanes, adapter_limit, adapter_rotation;
    // Processors the lanes can keep busy, within affinity and any time quota.
    // Lanes beyond a quota would spend it and stop the initializer with them.
    unsigned processors = execution::host_resources(false).hardware_threads;
    bool initializes_devices = false;
    Scorers devices;
    std::string device_status;
    execution::Mutex mutex;
    execution::StopCondition finished;
    std::vector<std::unique_ptr<Parked>> parking;
    std::vector<execution::Task> threads;
    std::function<void(std::size_t)> action;
    std::stop_token batch_stop;
    std::atomic<std::size_t> next{0};
    // The caller and the lanes woken for the batch that have not left it.
    std::atomic<std::size_t> pending{0};
    std::size_t count = 0, batch_helpers = 0, generation = 0;
    std::exception_ptr failure;
};

EnergySearch::EnergySearch(Compute compute, unsigned workers, bool require_coherent, unsigned adapter_limit,
                           unsigned adapter_rotation)
    : impl_(std::make_unique<Impl>(compute, workers, require_coherent, adapter_limit, adapter_rotation)) {}
EnergySearch::~EnergySearch() = default;
void EnergySearch::parallel(std::size_t count, std::stop_token stop,
                            const std::function<void(std::size_t)>& action) {
    impl_->parallel(count, stop, action, impl_->lanes - 1 - impl_->held_for_initializer());
}
void EnergySearch::parallel_admitted(unsigned lanes, std::stop_token stop,
                                     const std::function<void(std::size_t)>& action) {
    if (!lanes || lanes > impl_->lanes) throw Error("Matrix scoring round exceeds its worker budget.");
    impl_->parallel(lanes, stop, action, lanes - 1);
}
void EnergySearch::parallel_during(std::size_t count, std::stop_token stop,
                                  const std::function<void(std::size_t)>& cpu,
                                  const std::function<void()>& device, unsigned device_lanes) {
    const unsigned admitted = impl_->lanes - impl_->held_for_initializer();
    if (count == 0 || admitted <= device_lanes) {
        device();
        parallel(count, stop, cpu);
        return;
    }
    const unsigned spare = admitted - 1 - device_lanes;
    std::exception_ptr cpu_failure;
    execution::Task cpu_thread([&] {
        try {
            impl_->parallel(count, stop, cpu, spare);
        } catch (...) {
            cpu_failure = std::current_exception();
        }
    });
    device();
    cpu_thread.join();
    if (cpu_failure) std::rethrow_exception(cpu_failure);
}
void EnergySearch::request_accelerator() {
    if (impl_->compute == Compute::automatic && impl_->lanes > 1 && impl_->devices.empty() &&
        !impl_->initializes_devices)
        impl_->initializes_devices = request_device_initialization(impl_->adapter_limit);
}
std::span<const std::shared_ptr<DeviceScorer>> EnergySearch::scorers() { return impl_->scorers(); }
const std::string& EnergySearch::device_status() const noexcept { return impl_->device_status; }
void EnergySearch::validate(const ScoreBatch& batch) { validate_batch(batch); }
unsigned EnergySearch::available_coordinators() const {
    return impl_->lanes - impl_->held_for_initializer();
}

} // namespace datapump::matrix::detail
