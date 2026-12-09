#include "matrix/scoring.hpp"

#include "datapump/execution.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <mutex>

namespace datapump::matrix::detail {
namespace {

using Clock = std::chrono::steady_clock;
constexpr unsigned adapter_limit = 2;
constexpr std::size_t minimum_dual_batch = 64;

struct Adapter {
    std::unique_ptr<DeviceScorer> scorer;
    std::mutex submission;
};

struct Shape {
    std::size_t hypotheses, rows, maps;
    unsigned tones;
    bool coherent;
    bool operator==(const Shape&) const = default;
};

struct Estimate {
    Shape shape{};
    // Complete wall time for each adapter alone, then for the pair.
    std::array<double, adapter_limit + 1> seconds{};
    std::array<std::size_t, adapter_limit + 1> measured_at{};
    std::array<bool, adapter_limit> declined{};
    double primary_share{};
    std::size_t visits{}, touched{};
};

struct Shard {
    unsigned adapter{};
    std::size_t begin{}, size{};
    double seconds{};
    bool complete{};
    DeviceScore receipt;
    std::string error;
};

class AdapterScorers final : public DeviceScorer {
public:
    unsigned adapter_count() const noexcept override { return size_; }
    std::string name() const override { return adapters_[0].scorer->name(); }
    std::optional<std::array<std::uint8_t, 16>> uuid() const override { return adapters_[0].scorer->uuid(); }
    std::optional<execution::PciAddress> pci_address() const override { return adapters_[0].scorer->pci_address(); }

    void add(std::unique_ptr<DeviceScorer> scorer) {
        if (size_ < adapter_limit) adapters_[size_++].scorer = std::move(scorer);
    }

    bool score(const ScoreBatch& batch, std::span<Maximum> out, DeviceScore& receipt, std::string& error) override {
        return score_assigned(batch, out, receipt, error, 1, false);
    }

    bool score_coherent(const CoherentScoreBatch& batch, std::span<CoherentMaximum> out,
                        DeviceScore& receipt, std::string& error) override {
        return score_coherent_assigned(batch, out, receipt, error, 1, false);
    }

    bool score_assigned(const ScoreBatch& batch, std::span<Maximum> out,
                        DeviceScore& receipt, std::string& error, unsigned coordinators,
                        bool pressure) override {
        return dispatch(batch, out, receipt, error, coordinators, pressure, false,
            [](DeviceScorer& scorer, const auto& portion, auto result, auto& work, auto& why) {
                return scorer.score(portion, result, work, why);
            });
    }

    bool score_coherent_assigned(const CoherentScoreBatch& batch, std::span<CoherentMaximum> out,
                                 DeviceScore& receipt, std::string& error, unsigned coordinators,
                                 bool pressure) override {
        return dispatch(batch, out, receipt, error, coordinators, pressure, true,
            [](DeviceScorer& scorer, const auto& portion, auto result, auto& work, auto& why) {
                return scorer.score_coherent(portion, result, work, why);
            });
    }

private:
    static constexpr unsigned pair = adapter_limit;

    Estimate& find(const Shape& shape) {
        auto& entry = estimates_;
        for (auto& estimate : entry) {
            if (estimate.touched && estimate.shape == shape) {
                estimate.touched = ++clock_;
                return estimate;
            }
        }
        auto& oldest = *std::ranges::min_element(entry, {}, &Estimate::touched);
        oldest = Estimate{.shape = shape, .touched = ++clock_};
        return oldest;
    }

    unsigned select(const Estimate& estimate, bool can_pair, bool pressure) const {
        if (size_ == 1 || estimate.declined[1]) return 0;
        if (estimate.declined[0]) return 1;
        const unsigned routes = can_pair ? adapter_limit + 1 : adapter_limit;
        auto best = 0u;
        for (unsigned route = 0; route < routes; ++route) {
            if (!estimate.seconds[route]) return route;
            if (estimate.seconds[route] < estimate.seconds[best]) best = route;
        }
        const auto refresh = pressure ? 64u : 32u;
        for (unsigned route = 0; route < routes; ++route)
            if (estimate.visits - estimate.measured_at[route] >= refresh) return route;
        return best;
    }

    template <class Batch, class Result, class Score>
    bool dispatch(const Batch& batch, std::span<Result> out, DeviceScore& receipt,
                  std::string& error, unsigned coordinators, bool pressure, bool coherent, Score score) {
        receipt = {};
        error.clear();
        if (out.empty()) return true;
        const Shape shape{out.size(), batch.rows.size(), batch.positions.size(), batch.tone_count, coherent};
        const bool comparably_large = out.size() >= minimum_dual_batch && coordinators >= 2;
        unsigned route = 0;
        double primary_share = .5;
        {
            std::lock_guard lock(estimates_mutex_);
            const auto& estimate = find(shape);
            // One device slot per adapter prevents pretending that two queues
            // on one physical GPU offer twice the available compute.
            route = select(estimate, comparably_large, pressure);
            if (route == pair) {
                const auto a = estimate.seconds[0], b = estimate.seconds[1];
                if (estimate.primary_share > 0.) primary_share = estimate.primary_share;
                else if (a > 0. && b > 0.) primary_share = b / (a + b);
            }
        }

        const auto start = Clock::now();
        const auto execute = [&](Shard& shard) {
            auto portion = batch;
            portion.hypotheses = batch.hypotheses.subspan(shard.begin, shard.size);
            auto& adapter = adapters_[shard.adapter];
            const auto queued = Clock::now();
            std::lock_guard lock(adapter.submission);
            try {
                shard.complete = score(*adapter.scorer, portion, out.subspan(shard.begin, shard.size),
                                       shard.receipt, shard.error);
            } catch (const std::exception& failure) {
                shard.error = failure.what();
            }
            shard.seconds = std::chrono::duration<double>(Clock::now() - queued).count();
        };
        const auto primary = route == pair ? std::clamp<std::size_t>(
            std::size_t(std::llround(primary_share * out.size())), 8, out.size() - 8) : out.size();
        Shard first;
        first.adapter = route == pair ? 0 : route;
        first.size = primary;
        Shard second;
        second.adapter = 1;
        second.begin = primary;
        second.size = out.size() - primary;
        if (second.size) {
            execution::Task worker([&] { execute(second); });
            execute(first);
            worker.join();
        } else {
            execute(first);
        }

        const auto note_failure = [&](const Shard& shard) {
            if (!shard.size || shard.complete) return;
            std::lock_guard lock(estimates_mutex_);
            find(shape).declined[shard.adapter] = true;
        };
        note_failure(first);
        note_failure(second);

        // A failed result is never consumed. First retry its disjoint portion
        // on the surviving physical adapter. The caller still owns exact CPU
        // fallback if the available accelerator work cannot finish.
        const bool comparable = first.complete && (!second.size || second.complete);
        const auto recover = [&](Shard& shard) {
            if (!shard.size || shard.complete || size_ < 2) return;
            shard.adapter = 1u - shard.adapter;
            shard.receipt = {};
            shard.error.clear();
            execute(shard);
            note_failure(shard);
        };
        recover(first);
        recover(second);
        if (!first.complete || (second.size && !second.complete)) {
            error = !first.complete ? first.error : second.error;
            return false;
        }
        if (comparable) {
            const auto elapsed = std::chrono::duration<double>(Clock::now() - start).count();
            std::lock_guard lock(estimates_mutex_);
            auto& estimate = find(shape);
            auto& previous = estimate.seconds[route];
            previous = previous > 0. ? .75 * previous + .25 * elapsed : elapsed;
            estimate.measured_at[route] = ++estimate.visits;
            if (route == pair && first.seconds + second.seconds > 0.) {
                // Adjust the next split in the direction of the earlier
                // finisher. Measure queueing and staging as well as kernels.
                const auto assigned = double(first.size) / out.size();
                const auto imbalance = (second.seconds - first.seconds) / (second.seconds + first.seconds);
                estimate.primary_share = std::clamp(assigned + .20 * imbalance, .05, .95);
            }
        }

        for (const auto* shard : {&first, &second}) {
            if (!shard->size) continue;
            const auto& work = shard->receipt;
            receipt.row_bytes += work.row_bytes;
            receipt.map_bytes += work.map_bytes;
            receipt.result_bytes += work.result_bytes;
            receipt.upload_seconds += work.upload_seconds;
            receipt.command_seconds += work.command_seconds;
            receipt.readback_seconds += work.readback_seconds;
            receipt.refine_seconds += work.refine_seconds;
            const auto& adapter = *adapters_[shard->adapter].scorer;
            if (const auto id = adapter.uuid())
                receipt.assignments.push_back({*id, adapter.name(), adapter.pci_address(),
                                               shard->size, shard->seconds});
        }
        return true;
    }

    std::array<Adapter, adapter_limit> adapters_;
    unsigned size_{};
    std::mutex estimates_mutex_;
    std::array<Estimate, 32> estimates_{};
    std::size_t clock_{};
};

} // namespace

std::unique_ptr<DeviceScorer> make_adapter_scorer(std::string& error, unsigned limit) {
    const auto adapters = matrix_vulkan_adapters(error);
    auto scorer = std::make_unique<AdapterScorers>();
    for (const auto& adapter : adapters) {
        if (auto device = make_device_scorer(error, adapter.index))
            scorer->add(std::move(device));
        if (scorer->adapter_count() >= std::min(limit, adapter_limit)) break;
    }
    if (scorer->adapter_count()) {
        error.clear();
        return scorer;
    }
    return {};
}
} // namespace datapump::matrix::detail
