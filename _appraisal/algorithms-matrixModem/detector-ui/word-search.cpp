#include "word-search.hpp"

#include "datapump/execution_resources.hpp"
#include "processing-telemetry.hpp"
#include "triad_receiver_executor.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <limits>
#include <map>
#include <system_error>
#include <tuple>
#include <utility>

namespace matrix_detector_mockup {
namespace {

constexpr std::size_t word_count = 1024;
constexpr auto rows_per_tone = fft_size / blind_data_timing_step;
using Clock = std::chrono::steady_clock;
using datapump::triad::v3::receiver_detail::ReceiverExecutor;

struct WordTask {
    std::size_t start;
    const BlindToneMap& map;
    unsigned wrapped_shift;
};

WordTask task_at(const BlindWordBatch& batch, std::size_t index) {
    const auto shifts = static_cast<std::size_t>(batch.highest_shift - batch.lowest_shift + 1);
    const auto start_ordinal = index / shifts;
    return {start_ordinal / batch.maps.size(), batch.maps[start_ordinal % batch.maps.size()],
            static_cast<unsigned>(int(index % shifts) + batch.lowest_shift + int(word_count))};
}

void keep_word(BlindWordMaximum& maximum, std::size_t word, float capped) {
    if (capped < maximum.capped) return;
    if (capped > maximum.capped) {
        maximum.capped = capped;
        maximum.ties.fill(0);
    }
    maximum.ties[word / 32] |= std::uint32_t{1} << (word % 32);
}

unsigned worker_budget() {
    const auto hardware = datapump::execution::host_resources(false).hardware_threads;
    return std::clamp(hardware, 1u, std::numeric_limits<unsigned>::max() / 2) * 2;
}

double seconds_since(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

// One prepared Vulkan session is shared by successive receives in this
// process. Moving the owner out of the cache keeps its queue and buffers
// exclusive to one receive. Automatic reception never waits for setup.
class GpuSessionCache {
public:
    struct Lease {
        std::unique_ptr<BlindWordGpu> device{};
        std::string detail;
        std::optional<double> preparation_seconds{};
        bool preparing{};
    };

    Lease acquire(bool wait) {
        std::unique_lock lock(mutex_);
        if (!leased_ && !idle_ && !preparing_ && error_.empty()) start();
        if (wait) ready_.wait(lock, [&] { return !preparing_; });
        if (preparing_) return {.detail = "Preparing Vulkan in background", .preparing = true};
        if (leased_) return {.detail = "Vulkan is in use by another receive"};
        if (!idle_) return {.detail = error_};
        Lease result;
        result.detail = preparation_seconds_ ? "Vulkan prepared" : "Vulkan session reused";
        result.preparation_seconds = std::exchange(preparation_seconds_, std::nullopt);
        result.device = std::move(idle_);
        leased_ = true;
        return result;
    }

    void release(std::unique_ptr<BlindWordGpu> device) {
        std::lock_guard lock(mutex_);
        idle_ = std::move(device);
        leased_ = false;
    }

    // The application has already joined its receive jobs. Drain preparation
    // and release the driver before runtime finalizers begin.
    void close() {
        if (preparation_.joinable()) preparation_.join();
        idle_.reset();
    }

private:
    void start() {
        // This is called with the cache mutex held. A failed thread launch
        // is reported without taking away automatic CPU service.
        try {
            preparation_ = datapump::execution::Task([this] {
                const auto started = Clock::now();
                std::string error;
                auto device = make_blind_word_gpu(error);
                const auto elapsed = seconds_since(started);
                {
                    std::lock_guard lock(mutex_);
                    idle_ = std::move(device);
                    if (idle_) preparation_seconds_ = elapsed;
                    else error_ = error.empty() ? "Vulkan setup failed" : std::move(error);
                    preparing_ = false;
                }
                ready_.notify_all();
            });
            preparing_ = true;
        } catch (const std::system_error& error) {
            error_ = error.what();
        }
    }

    std::mutex mutex_;
    std::condition_variable ready_;
    std::unique_ptr<BlindWordGpu> idle_;
    std::string error_;
    std::optional<double> preparation_seconds_;
    bool preparing_{}, leased_{};
    // Join before destroying fields used by the setup thread.
    datapump::execution::Task preparation_;
};

GpuSessionCache& gpu_cache() {
    static GpuSessionCache cache;
    return cache;
}

enum Route { Cpu, Gpu, Mixed, RouteCount };

struct ShapeTiming {
    struct Recent {
        std::array<double, 3> seconds{};
        std::size_t count{};

        void add(double elapsed) { seconds[count++ % seconds.size()] = elapsed; }

        double median() const {
            auto values = seconds;
            std::sort(values.begin(), values.end());
            return values[1];
        }
    };
    std::array<Recent, RouteCount> service{};
    std::size_t assignments{};
    double gpu_fraction{.75};

    Route route() const {
        // Every probe scores public work. Consecutive samples and the median
        // keep one cold submission or a short CPU deschedule from deciding
        // the route for the rest of an unsuccessful acquisition search.
        constexpr std::array initial{Mixed, Gpu, Gpu, Gpu, Cpu, Cpu, Cpu, Mixed, Mixed};
        if (assignments < initial.size()) return initial[assignments];
        if (assignments % 12 < 2) return static_cast<Route>((assignments / 12) % RouteCount);
        const auto fastest = std::min_element(service.begin(), service.end(), [](const auto& a, const auto& b) {
            return a.median() < b.median();
        });
        return static_cast<Route>(fastest - service.begin());
    }

    void observe(Route route, double elapsed) {
        service[route].add(elapsed);
        ++assignments;
    }
};

} // namespace

void score_blind_words_cpu(const BlindWordBatch& batch, std::size_t first, std::span<BlindWordMaximum> output) {
    for (std::size_t i = 0; i < output.size(); ++i) {
        const auto task = task_at(batch, first + i);
        std::array<float, word_count> totals{};
        for (std::size_t tone = 0; tone < tone_count; ++tone) {
            const auto& row = batch.power[task.start + tone * rows_per_tone].capped;
            const auto& bins = task.map.bins[tone];
            for (std::size_t word = 0; word < word_count; ++word)
                totals[word] += row[(2 * bins[word] + task.wrapped_shift) % word_count];
        }
        auto& result = output[i];
        result = {};
        result.capped = *std::max_element(totals.begin(), totals.end());
        for (std::size_t word = 0; word < word_count; ++word)
            if (totals[word] == result.capped) result.ties[word / 32] |= std::uint32_t{1} << (word % 32);
    }
}

void refine_blind_word_maximum(const BlindWordBatch& batch, std::size_t index, BlindWordMaximum& maximum) {
    // Highly saturated and completely silent batches can flag every word.
    // Retain the tone-major, vectorizable scorer for dense candidate sets.
    std::size_t candidates = 0;
    for (auto bits : maximum.ties) candidates += std::popcount(bits);
    if (candidates >= word_count / 8 || candidates == 0) {
        score_blind_words_cpu(batch, index, std::span(&maximum, 1));
        return;
    }
    const auto task = task_at(batch, index);
    BlindWordMaximum exact;
    for (std::size_t chunk = 0; chunk < maximum.ties.size(); ++chunk) {
        for (auto bits = maximum.ties[chunk]; bits; bits &= bits - 1) {
            const auto word = chunk * 32 + std::countr_zero(bits);
            float capped = 0.f;
            for (std::size_t tone = 0; tone < tone_count; ++tone) {
                const auto bin = (2 * task.map.bins[tone][word] + task.wrapped_shift) % word_count;
                capped += batch.power[task.start + tone * rows_per_tone].capped[bin];
            }
            keep_word(exact, word, capped);
        }
    }
    maximum = exact;
}

struct BlindWordSearch::State {
    explicit State(BlindCompute requested, ProcessingTelemetry* sink)
        : compute(requested), processing(sink), workers(worker_budget()), executor(workers) {}

    ~State() { if (gpu) gpu_cache().release(std::move(gpu)); }

    void acquire_gpu() {
        auto lease = gpu_cache().acquire(compute == BlindCompute::Vulkan);
        gpu = std::move(lease.device);
        preparing = lease.preparing;
        if (!gpu && compute == BlindCompute::Vulkan) failure = lease.detail;
        if (processing) {
            processing->set_word_search_device(gpu ? gpu->device_name() : std::string{}, std::move(lease.detail));
            if (lease.preparation_seconds) processing->set_word_search_gpu_setup(*lease.preparation_seconds);
        }
    }

    void cpu(const BlindWordBatch& batch, std::size_t first, std::span<BlindWordMaximum> output, unsigned lanes) {
        ProcessingAssignment assignment(processing, ProcessingStage::WordSearch, output.size() * word_count);
        constexpr std::size_t tasks_per_leaf = 4;
        const auto leaves = (output.size() + tasks_per_leaf - 1) / tasks_per_leaf;
        if (leaves <= 1) {
            score_blind_words_cpu(batch, first, output);
            return;
        }
        executor.parallel(0, leaves, lanes, {}, [&](unsigned, std::size_t leaf, std::stop_token) {
            const auto offset = leaf * tasks_per_leaf;
            score_blind_words_cpu(batch, first + offset, output.subspan(offset, std::min(tasks_per_leaf, output.size() - offset)));
        });
    }

    const BlindCompute compute;
    ProcessingTelemetry* const processing;
    const unsigned workers;
    ReceiverExecutor executor;
    std::unique_ptr<BlindWordGpu> gpu;
    std::string failure;
    bool preparing{};
    std::map<std::tuple<std::size_t, std::size_t, int, int>, ShapeTiming> timings;
};

BlindWordRuntime::~BlindWordRuntime() { gpu_cache().close(); }

BlindWordSearch::BlindWordSearch(BlindCompute mode, ProcessingTelemetry* processing)
    : state_(std::make_unique<State>(mode, processing)) {
    if (mode != BlindCompute::Cpu) state_->acquire_gpu();
    else if (processing) processing->set_word_search_device({}, "CPU selected");
}

BlindWordSearch::~BlindWordSearch() = default;

const std::string& BlindWordSearch::failure() const { return state_->failure; }

bool BlindWordSearch::score(const BlindWordBatch& batch, std::span<BlindWordMaximum> output) {
    auto& state = *state_;
    if (!state.failure.empty()) return false;
    if (output.empty()) return true;
    if (state.preparing) state.acquire_gpu();
    // Small tracked searches leave too little scoring work to hide a queue
    // submission and row transfer. Explicit Vulkan also exercises these shapes.
    if (!state.gpu || (state.compute == BlindCompute::Automatic && output.size() < 128)) {
        state.cpu(batch, 0, output, state.workers - unsigned(state.preparing));
        return true;
    }

    auto& timing = state.timings[{batch.start_count, batch.maps.size(), batch.lowest_shift, batch.highest_shift}];
    const auto route = state.compute == BlindCompute::Automatic ? timing.route() : Gpu;
    if (route == Cpu) {
        const auto start = Clock::now();
        state.cpu(batch, 0, output, state.workers);
        timing.observe(route, seconds_since(start));
        return true;
    }

    const auto gpu_count = route == Gpu ? output.size() :
        static_cast<std::size_t>(std::lround(timing.gpu_fraction * output.size()));
    const auto cpu_count = output.size() - gpu_count;
    double gpu_seconds = 0., cpu_seconds = 0.;
    std::string gpu_error;
    bool gpu_ok = false;
    const auto device_score = [&] {
        ProcessingAssignment assignment(state.processing, ProcessingStage::WordSearchGpu, 0);
        const auto start = Clock::now();
        try {
            gpu_ok = state.gpu->score(batch, cpu_count, output.subspan(cpu_count), gpu_error);
        } catch (const std::exception& ex) {
            gpu_error = ex.what();
        }
        gpu_seconds = seconds_since(start);
        if (gpu_ok) {
            assignment.set_work_units(gpu_count * word_count);
            if (state.processing) {
                if (const auto seconds = state.gpu->last_device_command_seconds())
                    state.processing->record_word_search_gpu_command(*seconds);
                state.processing->record_word_search_gpu_io(state.gpu->last_io(), state.gpu->memory_placement());
            }
        }
    };
    const auto start = Clock::now();
    if (cpu_count) {
        datapump::execution::Task device_worker(device_score);
        const auto cpu_started = Clock::now();
        state.cpu(batch, 0, output.first(cpu_count), state.workers - 1);
        cpu_seconds = seconds_since(cpu_started);
        device_worker.join();
    } else {
        device_score();
    }
    if (!gpu_ok) {
        if (gpu_error.empty()) gpu_error = "Vulkan word search failed";
        if (state.processing) state.processing->set_word_search_device(state.gpu->device_name(), gpu_error);
        state.gpu.reset();
        gpu_cache().release(nullptr);
        if (state.compute == BlindCompute::Vulkan) {
            state.failure = std::move(gpu_error);
            return false;
        }
        state.cpu(batch, cpu_count, output.subspan(cpu_count), state.workers);
        return true;
    }
    if (route == Mixed && gpu_seconds > 0. && cpu_seconds > 0.) {
        const double gpu_rate = gpu_count / gpu_seconds;
        const double cpu_rate = cpu_count / cpu_seconds;
        const auto balanced = std::clamp(gpu_rate / (gpu_rate + cpu_rate), .1, .9);
        timing.gpu_fraction = (timing.gpu_fraction + balanced) / 2;
    }
    timing.observe(route, seconds_since(start));
    return true;
}

} // namespace matrix_detector_mockup
