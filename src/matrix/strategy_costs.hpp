#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace datapump::matrix::detail {

enum class Strategy {
    cpu, vulkan, tensor, sliding, mixed, cuda_fft, matrix_dft,
    projection_split_vulkan, projection_split_cuda, projection_cpu_shared, matrix_bounded,
    coarse_parallel_shifts, count
};

// The first device projection can include loader, context, and plan setup.
// Spend that fixed cost after recurring CPU projection has shown that it is
// material, independently of whether the input queue is already behind.
inline bool projection_can_probe(Strategy device, bool warm, std::size_t apertures,
                                 double cpu_projection_seconds) {
    constexpr std::size_t cold_minimum_apertures = 128;
    constexpr double cold_cuda_cpu_seconds = .10;
    constexpr double cold_vulkan_cpu_seconds = .35;
    const auto required_cpu_seconds = device == Strategy::cuda_fft ? cold_cuda_cpu_seconds : cold_vulkan_cpu_seconds;
    return warm || (apertures >= cold_minimum_apertures && cpu_projection_seconds >= required_cpu_seconds);
}

// A receiver-local history. Work must have equivalent geometry and include
// preparation and final results in the measured time. Fixed storage bounds
// profiling even when acquisition keeps changing the shape of ready work.
class StrategyCosts {
public:
    using Shape = std::array<std::size_t, 4>;
    struct Selection {
        Strategy strategy{};
        bool probe{};
        Strategy accelerator{};
        double device_share{};
    };

    Selection choose(const Shape& shape, bool vulkan, bool tensor, bool under_pressure,
                     bool sliding = false, bool allow_split = false) {
        auto& entry = find(shape);
        const auto cpu_seconds = entry.routes[static_cast<std::size_t>(Strategy::cpu)].seconds;
        const auto device = tensor ? Strategy::tensor : Strategy::vulkan;
        const auto device_seconds = entry.routes[static_cast<std::size_t>(device)].seconds;
        const bool split = allow_split && (vulkan || tensor) && cpu_seconds > 0. && device_seconds > 0. &&
                           shape[0] * std::min(cpu_seconds, device_seconds) / (cpu_seconds + device_seconds) >= 8.;
        return select(entry, {true, vulkan, tensor, sliding, split, false, false}, under_pressure);
    }

    Selection choose_projection(const Shape& shape, bool vulkan, bool sliding,
                                bool cuda_fft, bool under_pressure, bool allow_split = false,
                                bool bounded_matrix = false, bool gpu_only = false) {
        const auto& entry = find(shape);
        std::array<bool, route_count> available{!gpu_only, vulkan, false, sliding && !gpu_only, false, cuda_fft};
        allow_split &= !gpu_only;
        available[static_cast<std::size_t>(Strategy::matrix_bounded)] = bounded_matrix;
        const auto best = best_projection_seconds(entry, available, allow_split);
        for (const auto route : {Strategy::vulkan, Strategy::cuda_fft, Strategy::matrix_bounded}) {
            const auto index = static_cast<std::size_t>(route);
            available[index] = available[index] && !deferred(entry, route, best);
        }
        const auto solo = select(entry, available, under_pressure);
        if (solo.probe || !allow_split) return solo;
        const auto split = choose_projection_split(shape, available[static_cast<std::size_t>(Strategy::vulkan)],
            available[static_cast<std::size_t>(Strategy::cuda_fft)], sliding, under_pressure);
        if (split.strategy != Strategy::mixed) return solo;
        if (solo.strategy == Strategy::matrix_bounded && !split.probe &&
            measured_seconds(shape, projection_split_strategy(split.accelerator)) >=
                measured_seconds(shape, Strategy::matrix_bounded))
            return solo;
        return split;
    }

    Selection choose_projection_split(const Shape& shape, bool vulkan, bool cuda_fft, bool sliding,
                                      bool under_pressure) {
        auto& entry = find(shape);
        const auto cpu_seconds = entry.routes[static_cast<std::size_t>(Strategy::cpu)].seconds;
        const auto vulkan_seconds = vulkan ? entry.routes[static_cast<std::size_t>(Strategy::vulkan)].seconds : 0.;
        const auto cuda_seconds = cuda_fft ? entry.routes[static_cast<std::size_t>(Strategy::cuda_fft)].seconds : 0.;
        const auto sliding_seconds = sliding ? entry.routes[static_cast<std::size_t>(Strategy::sliding)].seconds : 0.;
        if ((vulkan && !vulkan_seconds) || (cuda_fft && !cuda_seconds) || (sliding && !sliding_seconds))
            return {Strategy::cpu, false};
        const auto accelerator = fastest_projection_device(vulkan_seconds, cuda_seconds);
        if (!(cpu_seconds > 0.) || accelerator == Strategy::cpu)
            return {Strategy::cpu, false};

        const auto selected_split = [&](Strategy device, bool probe) {
            const auto accelerator_seconds = entry.routes[static_cast<std::size_t>(device)].seconds;
            return Selection{Strategy::mixed, probe, device, cpu_seconds / (cpu_seconds + accelerator_seconds)};
        };
        // Start a fresh split trial only for the fastest measured solo device.
        // Keep both measured splits eligible when their solo ranking changes.
        if (!entry.routes[static_cast<std::size_t>(projection_split_strategy(accelerator))].seconds)
            return selected_split(accelerator, true);

        const auto accelerator_seconds = entry.routes[static_cast<std::size_t>(accelerator)].seconds;
        auto best_solo = std::min(cpu_seconds, accelerator_seconds);
        Strategy best_solo_route = cpu_seconds <= accelerator_seconds ? Strategy::cpu : accelerator;
        if (sliding_seconds > 0. && sliding_seconds < best_solo) {
            best_solo = sliding_seconds;
            best_solo_route = Strategy::sliding;
        }

        const auto& vulkan_split = entry.routes[static_cast<std::size_t>(Strategy::projection_split_vulkan)];
        const auto& cuda_split = entry.routes[static_cast<std::size_t>(Strategy::projection_split_cuda)];
        const auto best = fastest_projection_device(vulkan ? vulkan_split.seconds : 0.,
                                                    cuda_fft ? cuda_split.seconds : 0.);
        const auto best_seconds = entry.routes[static_cast<std::size_t>(projection_split_strategy(best))].seconds;
        if (!under_pressure) {
            const auto best_current = std::min(best_solo, best_seconds);
            if (vulkan && vulkan_split.seconds > 0. &&
                entry.visits - vulkan_split.last_sample >= repeat_interval(vulkan_split, best_current))
                return selected_split(Strategy::vulkan, true);
            if (cuda_fft && cuda_split.seconds > 0. &&
                entry.visits - cuda_split.last_sample >= repeat_interval(cuda_split, best_current))
                return selected_split(Strategy::cuda_fft, true);
        }
        if (best_seconds < best_solo) return selected_split(best, false);
        return {best_solo_route, false};
    }

    void record_projection_split(const Shape& shape, Strategy accelerator, double seconds) {
        record(shape, projection_split_strategy(accelerator), seconds);
    }

    Strategy choose_held_projection(const Shape& shape, bool under_pressure, bool prefer_reuse = false) {
        if (prefer_reuse && !measured(shape, Strategy::cpu))
            return measured(shape, Strategy::projection_cpu_shared) ? Strategy::cpu : Strategy::projection_cpu_shared;
        std::array<bool, route_count> available{};
        available[static_cast<std::size_t>(Strategy::cpu)] = true;
        available[static_cast<std::size_t>(Strategy::projection_cpu_shared)] = true;
        return select(find(shape), available, under_pressure).strategy;
    }

    Strategy choose_rolling_projection(const Shape& shape, bool fft, bool tensor, bool under_pressure,
                                       bool gpu_only = false) {
        std::array<bool, route_count> available{};
        available[static_cast<std::size_t>(Strategy::cpu)] = !gpu_only;
        available[static_cast<std::size_t>(Strategy::vulkan)] = fft;
        available[static_cast<std::size_t>(Strategy::tensor)] = tensor;
        return select(find(shape), available, under_pressure).strategy;
    }

    Strategy choose_coarse_shifts(const Shape& shape, bool under_pressure) {
        std::array<bool, route_count> available{};
        available[static_cast<std::size_t>(Strategy::cpu)] = true;
        available[static_cast<std::size_t>(Strategy::coarse_parallel_shifts)] = true;
        return select(find(shape), available, under_pressure).strategy;
    }

    double device_share(const Shape& shape, Strategy device) {
        const auto& routes = find(shape).routes;
        const auto cpu = routes[static_cast<std::size_t>(Strategy::cpu)].seconds;
        const auto accelerator = routes[static_cast<std::size_t>(device)].seconds;
        return cpu / (cpu + accelerator);
    }

    bool measured(const Shape& shape, Strategy strategy) {
        return measured_seconds(shape, strategy) > 0.;
    }

    double measured_seconds(const Shape& shape, Strategy strategy) {
        return find(shape).routes[static_cast<std::size_t>(strategy)].seconds;
    }

    void record(const Shape& shape, Strategy strategy, double seconds) {
        if (!(seconds > 0.) || !std::isfinite(seconds)) return;
        auto& entry = find(shape);
        auto& route = entry.routes[static_cast<std::size_t>(strategy)];
        // A route's first use can include setup that no later use repeats,
        // so its second measurement replaces a longer first one.
        route.seconds = route.samples == 0 ? seconds :
                        route.samples == 1 ? std::min(route.seconds, seconds) : .75 * route.seconds + .25 * seconds;
        if (route.samples < 2) ++route.samples;
        route.last_sample = ++entry.visits;
    }

private:
    static Strategy projection_split_strategy(Strategy accelerator) {
        return accelerator == Strategy::cuda_fft ? Strategy::projection_split_cuda :
                                                  Strategy::projection_split_vulkan;
    }

    static constexpr std::size_t route_count = static_cast<std::size_t>(Strategy::count);
    struct Measurement {
        double seconds{};
        std::size_t last_sample{};
        unsigned samples{}; // Measurements taken, counted up to two.
    };
    // Visits between repeat measurements of a route that is not the best one.
    // A repeat costs the difference between the two routes. Spread over the
    // visits between repeats it stays below 2% of the best route's time, so a
    // route measured at fifty times the best one is tried again after 2,450
    // visits and not after 24. The interval never grows without a
    // measurement behind it, and it is never infinite: costs drift, and a
    // route that lost can win later. A first measurement may have held the
    // route's setup. It says what a second trial could cost and not how
    // the route compares, so the second trial waits until the best route
    // has taken as long as the first trial did. Trying sooner could cost
    // many times what the wait can, and waiting longer could lose more
    // than the trial costs.
    static constexpr double trial_budget = .02;
    static constexpr std::size_t least_interval = 24;
    static std::size_t spaced(double visits) {
        return visits <= double(least_interval) ? least_interval : visits >= 1e9 ? std::size_t(1e9) : std::size_t(visits);
    }
    static std::size_t repeat_interval(const Measurement& route, double best_seconds) {
        if (!(best_seconds > 0.) || !std::isfinite(best_seconds) || !(route.seconds > best_seconds))
            return least_interval;
        return spaced(route.samples < 2 ? std::ceil(route.seconds / best_seconds)
                                        : std::ceil((route.seconds / best_seconds - 1.) / trial_budget));
    }
    struct Entry {
        Shape shape{};
        std::array<Measurement, route_count> routes{};
        std::size_t touched{}, visits{};
    };
    static Strategy fastest_projection_device(double vulkan_seconds, double cuda_seconds) {
        if (vulkan_seconds > 0. && (cuda_seconds == 0. || vulkan_seconds <= cuda_seconds))
            return Strategy::vulkan;
        return cuda_seconds > 0. ? Strategy::cuda_fft : Strategy::cpu;
    }
    static double best_projection_seconds(const Entry& entry, const std::array<bool, route_count>& available,
                                          bool allow_split) {
        double best = std::numeric_limits<double>::infinity();
        const auto consider = [&](std::size_t index) {
            if (entry.routes[index].seconds > 0.) best = std::min(best, entry.routes[index].seconds);
        };
        for (std::size_t i = 0; i < available.size(); ++i)
            if (available[i]) consider(i);
        if (allow_split) {
            for (const auto route : {Strategy::vulkan, Strategy::cuda_fft})
                if (available[static_cast<std::size_t>(route)])
                    consider(static_cast<std::size_t>(projection_split_strategy(route)));
        }
        return best;
    }
    static Selection select(const Entry& entry, const std::array<bool, route_count>& available, bool under_pressure) {
        std::size_t best = 0;
        double best_seconds = std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < available.size(); ++i) {
            if (available[i] && entry.routes[i].seconds > 0 && entry.routes[i].seconds < best_seconds) {
                best = i;
                best_seconds = entry.routes[i].seconds;
            }
        }
        // Establish a CPU timing when it can compete, then sample each
        // eligible alternative once. Defer repeat probes until caught up.
        if (!available[0] || entry.routes[0].seconds > 0) {
            for (std::size_t i = 1; i < available.size(); ++i) {
                const auto& route = entry.routes[i];
                if (available[i] && !route.seconds)
                    return {static_cast<Strategy>(i), true};
            }
            if (!under_pressure) {
                for (std::size_t i = 0; i < available.size(); ++i) {
                    const auto& route = entry.routes[i];
                    if (i != best && available[i] &&
                        entry.visits - route.last_sample >= repeat_interval(route, best_seconds))
                        return {static_cast<Strategy>(i), true};
                }
            }
        }
        return {static_cast<Strategy>(best), false};
    }

    // Whether a device projection route waits for its first trial in this
    // shape. Every new shape used to try every route at once, so a route a
    // hundred times slower than the processor cost a hundred assignments
    // each time the ready rows changed. Shapes of one kind of work, however
    // their rows group into starts, share a route's costs: one for the
    // call and one for each row, neither negative. A route's time in
    // another such shape therefore says what a trial here would cost at
    // least, in full where this shape has no fewer rows and in proportion
    // where it has fewer. Where that is above the best route measured
    // here, the first trial waits. A settled time bounds the route from
    // below, and the trial is spaced as a repeat trial would be. A single
    // measurement may have held setup, so it only says what the trial
    // could cost, and the trial waits until the best route has taken that
    // long here. It still comes either way, because the other shape may no
    // longer say anything about this one.
    bool deferred(const Entry& entry, Strategy strategy, double best) const {
        const auto index = static_cast<std::size_t>(strategy);
        if (entry.routes[index].seconds > 0. || !std::isfinite(best)) return false;
        double expected = 0.;
        bool settled = false;
        std::size_t newest = 0;
        const auto rows = static_cast<double>(entry.shape[2]);
        for (const auto& other : entries_) {
            if (!other.touched || &other == &entry || other.touched <= newest || !other.routes[index].samples ||
                other.shape[0] != entry.shape[0] || other.shape[3] != entry.shape[3] || !other.shape[2])
                continue;
            newest = other.touched;
            expected = other.routes[index].seconds * std::min(1., rows / static_cast<double>(other.shape[2]));
            settled = other.routes[index].samples >= 2;
        }
        if (!(expected > best)) return false;
        const double wait = settled ? std::ceil((expected / best - 1.) / trial_budget) : std::ceil(expected / best);
        return static_cast<double>(entry.visits) < wait;
    }
    Entry& find(const Shape& shape) {
        ++clock_;
        for (auto& entry : entries_) {
            if (entry.touched && entry.shape == shape) {
                entry.touched = clock_;
                return entry;
            }
        }
        auto oldest = std::min_element(entries_.begin(), entries_.end(),
            [](const auto& a, const auto& b) { return a.touched < b.touched; });
        *oldest = Entry{};
        oldest->shape = shape;
        oldest->touched = clock_;
        return *oldest;
    }

    std::array<Entry, 32> entries_{};
    std::size_t clock_{};
};

} // namespace datapump::matrix::detail
