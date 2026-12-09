#include "matrix/scoring.hpp"

#include "datapump/execution.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <mutex>
#include <numeric>
#include <vector>

namespace datapump::matrix::detail {
namespace {

using Clock = std::chrono::steady_clock;
constexpr unsigned adapter_limit = 4;
constexpr std::size_t minimum_pool_batch = 64;
constexpr std::size_t minimum_shard = 8;
constexpr unsigned route_count = 1u << adapter_limit;

struct Adapter {
    std::unique_ptr<DeviceScorer> scorer;
    std::mutex submission;
};

struct Shape {
    std::size_t hypotheses, rows, maps;
    unsigned tones;
    bool coherent;
    unsigned coherent_hop_width;
    bool operator==(const Shape&) const = default;
};

struct Estimate {
    Shape shape{};
    // Timings are indexed by a physical-adapter bit mask. Only singleton
    // routes and selected greedy pools are ever sampled; this is not a 2^N
    // route search.
    std::array<double, route_count> seconds{};
    std::array<std::size_t, route_count> measured_at{};
    std::array<double, adapter_limit> seconds_per_hypothesis{};
    std::array<std::array<float, adapter_limit>, route_count> shares{};
    std::array<bool, adapter_limit> declined{};
    std::array<unsigned, adapter_limit> greedy_order{};
    std::array<std::size_t, adapter_limit> greedy_singleton_baseline{};
    unsigned greedy_count{};
    bool greedy_initialized{};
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
    Estimate& find(const Shape& shape) {
        for (auto& estimate : estimates_) {
            if (estimate.touched && estimate.shape == shape) {
                estimate.touched = ++clock_;
                return estimate;
            }
        }
        auto& oldest = *std::ranges::min_element(estimates_, {}, &Estimate::touched);
        oldest = Estimate{.shape = shape, .touched = ++clock_};
        return oldest;
    }

    std::vector<unsigned> ranked(const Estimate& estimate, unsigned count) const {
        std::vector<unsigned> order;
        for (unsigned i = 0; i < size_; ++i)
            if (!estimate.declined[i]) order.push_back(i);
        std::stable_sort(order.begin(), order.end(), [&](unsigned a, unsigned b) {
            const auto ra = estimate.seconds_per_hypothesis[a];
            const auto rb = estimate.seconds_per_hypothesis[b];
            if ((ra > 0.) != (rb > 0.)) return ra > 0.;
            return ra > 0. ? ra < rb : a < b;
        });
        if (order.size() > count) order.resize(count);
        return order;
    }

    unsigned choose_route(Estimate& estimate, unsigned max_active,
                          std::size_t batch_size, bool pressure) const {
        bool all_singletons_measured = true;
        bool all_singletons_refreshed = true;
        for (unsigned i = 0; i < size_; ++i) {
            all_singletons_measured &= estimate.declined[i] || estimate.seconds[1u << i] > 0.;
            all_singletons_refreshed &= estimate.declined[i] ||
                estimate.measured_at[1u << i] > estimate.greedy_singleton_baseline[i];
        }
        // Keep each greedy ranking stable until every eligible singleton has
        // received a newer solo measurement. This bounds subset exploration
        // while still admitting changed device rankings under changing load.
        if (all_singletons_measured && (!estimate.greedy_initialized || all_singletons_refreshed)) {
            const auto order = ranked(estimate, size_);
            estimate.greedy_count = static_cast<unsigned>(order.size());
            std::ranges::copy(order, estimate.greedy_order.begin());
            for (unsigned i = 0; i < size_; ++i)
                estimate.greedy_singleton_baseline[i] = estimate.measured_at[1u << i];
            estimate.greedy_initialized = true;
        }
        std::vector<unsigned> candidates;
        for (unsigned i = 0; i < size_; ++i)
            if (!estimate.declined[i]) candidates.push_back(1u << i);

        // Hold each greedy order stable for an epoch. Timing noise may rebalance
        // shares, but cannot churn through alternate subsets; after all solo
        // routes refresh, the next epoch may rank a changed pool. Failed
        // adapters are skipped immediately.
        if (batch_size >= minimum_pool_batch && max_active >= 2 && estimate.greedy_count) {
            std::vector<unsigned> order;
            for (unsigned i = 0; i < estimate.greedy_count; ++i) {
                const auto adapter = estimate.greedy_order[i];
                if (!estimate.declined[adapter]) order.push_back(adapter);
            }
            unsigned mask = 0;
            for (unsigned i = 0; i < std::min<std::size_t>(max_active, order.size()); ++i) {
                mask |= 1u << order[i];
                if (i && batch_size >= (i + 1) * minimum_shard) candidates.push_back(mask);
            }
        }
        if (candidates.empty()) return 1;
        for (auto route : candidates)
            if (!estimate.seconds[route]) return route;
        const auto refresh = pressure ? 64u : 32u;
        for (auto route : candidates)
            if (estimate.visits - estimate.measured_at[route] >= refresh) return route;
        return *std::ranges::min_element(candidates, [&](unsigned a, unsigned b) {
            return estimate.seconds[a] < estimate.seconds[b];
        });
    }

    template <class Batch, class Result, class Score>
    bool dispatch(const Batch& batch, std::span<Result> out, DeviceScore& receipt,
                  std::string& error, unsigned coordinators, bool pressure, bool coherent, Score score) {
        receipt = {};
        error.clear();
        if (out.empty()) return true;
        const auto hop_width = [&] {
            if constexpr (requires { batch.tones_per_hop; }) return batch.tones_per_hop;
            else return 0u;
        }();
        const Shape shape{out.size(), batch.rows.size(), batch.positions.size(), batch.tone_count, coherent, hop_width};
        const auto max_active = std::min({size_, std::max(1u, coordinators),
            std::max(1u, static_cast<unsigned>(out.size() / minimum_shard))});
        unsigned route = 0;
        std::array<double, adapter_limit> rates{};
        std::array<float, adapter_limit> shares{};
        std::array<bool, adapter_limit> failed{};
        {
            std::lock_guard lock(estimates_mutex_);
            auto& estimate = find(shape);
            route = choose_route(estimate, max_active, out.size(), pressure);
            rates = estimate.seconds_per_hypothesis;
            shares = estimate.shares[route];
            failed = estimate.declined;
        }
        if (!route) return false;

        std::vector<Shard> shards;
        for (unsigned i = 0; i < size_; ++i)
            if (route & (1u << i)) {
                Shard shard;
                shard.adapter = i;
                shards.push_back(std::move(shard));
            }
        // Allocate proportional to measured useful rates. Unmeasured devices
        // receive equal provisional weight; each admitted shard has a viable
        // minimum and the final sizes cover the public span exactly.
        std::array<double, adapter_limit> weights{};
        double total_weight = 0.;
        for (auto& shard : shards) {
            const auto rate = rates[shard.adapter];
            weights[shard.adapter] = shares[shard.adapter] > 0.f ? shares[shard.adapter] : rate > 0. ? 1. / rate : 1.;
            total_weight += weights[shard.adapter];
        }
        std::size_t remaining = out.size();
        std::size_t begin = 0;
        for (std::size_t i = 0; i < shards.size(); ++i) {
            auto& shard = shards[i];
            shard.begin = begin;
            if (i + 1 == shards.size()) shard.size = remaining;
            else {
                const auto desired = std::size_t(std::llround(out.size() * weights[shard.adapter] / total_weight));
                const auto reserve = (shards.size() - i - 1) * minimum_shard;
                shard.size = std::clamp(desired, minimum_shard, remaining - reserve);
            }
            begin += shard.size;
            remaining -= shard.size;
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
            } catch (...) {
                shard.error = "Unknown failure in a Matrix Vulkan scorer.";
            }
            shard.seconds = std::chrono::duration<double>(Clock::now() - queued).count();
        };
        std::vector<execution::Task> workers;
        workers.reserve(shards.size() > 0 ? shards.size() - 1 : 0);
        try {
            for (std::size_t i = 1; i < shards.size(); ++i)
                workers.emplace_back([&, i] { execute(shards[i]); });
            execute(shards.front());
        } catch (const std::exception& failure) {
            for (auto& worker : workers) worker.join();
            error = failure.what();
            return false;
        }
        for (auto& worker : workers) worker.join();
        const bool comparable = std::ranges::all_of(shards, [](const Shard& shard) { return shard.complete; });

        const auto note_failure = [&](const Shard& shard) {
            if (shard.complete) return;
            failed[shard.adapter] = true;
            std::lock_guard lock(estimates_mutex_);
            find(shape).declined[shard.adapter] = true;
        };
        for (const auto& shard : shards) note_failure(shard);

        // Retry failed, disjoint slices on surviving adapters in index order.
        // Unresolved work is returned to the caller for complete CPU fallback.
        for (auto& shard : shards) {
            if (shard.complete) continue;
            bool recovered = false;
            for (unsigned i = 0; i < size_; ++i) {
                if (failed[i]) continue;
                shard.adapter = i;
                shard.receipt = {};
                shard.error.clear();
                execute(shard);
                if (shard.complete) { recovered = true; break; }
                note_failure(shard);
            }
            if (!recovered) {
                error = shard.error.empty() ? "Matrix Vulkan shard could not be recovered." : shard.error;
                return false;
            }
        }

        if (comparable) {
            const auto elapsed = std::chrono::duration<double>(Clock::now() - start).count();
            std::lock_guard lock(estimates_mutex_);
            auto& estimate = find(shape);
            auto& previous = estimate.seconds[route];
            previous = previous > 0. ? .75 * previous + .25 * elapsed : elapsed;
            estimate.measured_at[route] = ++estimate.visits;
            if (shards.size() == 1) {
                const auto& shard = shards.front();
                const auto sample = shard.seconds / shard.size;
                auto& rate = estimate.seconds_per_hypothesis[shard.adapter];
                rate = rate > 0. ? .75 * rate + .25 * sample : sample;
            } else {
                const auto sum = std::accumulate(shards.begin(), shards.end(), 0., [](double value, const Shard& shard) {
                    return value + shard.seconds;
                });
                const auto target = sum / shards.size();
                if (target > 0.) {
                    for (const auto& shard : shards) {
                        const auto correction = std::clamp((target - shard.seconds) / target, -1., 1.);
                        estimate.shares[route][shard.adapter] = float(double(shard.size) / out.size() * (1. + .2 * correction));
                    }
                }
            }
        }

        for (const auto& shard : shards) {
            const auto& work = shard.receipt;
            receipt.row_bytes += work.row_bytes;
            receipt.map_bytes += work.map_bytes;
            receipt.result_bytes += work.result_bytes;
            receipt.upload_seconds += work.upload_seconds;
            receipt.command_seconds += work.command_seconds;
            receipt.readback_seconds += work.readback_seconds;
            receipt.refine_seconds += work.refine_seconds;
            const auto& adapter = *adapters_[shard.adapter].scorer;
            if (const auto id = adapter.uuid())
                receipt.assignments.push_back({*id, adapter.name(), adapter.pci_address(),
                                               shard.size, shard.seconds});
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
