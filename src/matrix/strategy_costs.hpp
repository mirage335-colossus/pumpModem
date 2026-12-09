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
    scoring_device_energy, scoring_device_serial, count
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
                                bool bounded_matrix = false) {
        std::array<bool, route_count> available{true, vulkan, false, sliding, false, cuda_fft};
        available[static_cast<std::size_t>(Strategy::matrix_bounded)] = bounded_matrix;
        const auto solo = select(find(shape), available, under_pressure);
        if (solo.probe || !allow_split) return solo;
        const auto split = choose_projection_split(shape, vulkan, cuda_fft, sliding, under_pressure);
        if (solo.strategy == Strategy::matrix_bounded && !split.probe &&
            measured_seconds(shape, projection_split_strategy(split.accelerator)) >=
                measured_seconds(shape, Strategy::matrix_bounded))
            return solo;
        return split.strategy == Strategy::mixed ? split : solo;
    }

    Selection choose_projection_split(const Shape& shape, bool vulkan, bool cuda_fft, bool sliding,
                                      bool under_pressure) {
        auto& entry = find(shape);
        const auto cpu_seconds = entry.routes[static_cast<std::size_t>(Strategy::cpu)].seconds;
        Strategy accelerator = Strategy::cpu;
        double accelerator_seconds = 0.;
        for (const auto route : {Strategy::vulkan, Strategy::cuda_fft}) {
            const auto index = static_cast<std::size_t>(route);
            const bool available = route == Strategy::vulkan ? vulkan : cuda_fft;
            if (available && entry.routes[index].seconds > 0. &&
                (!accelerator_seconds || entry.routes[index].seconds < accelerator_seconds)) {
                accelerator = route;
                accelerator_seconds = entry.routes[index].seconds;
            }
        }
        if ((vulkan && !entry.routes[static_cast<std::size_t>(Strategy::vulkan)].seconds) ||
            (cuda_fft && !entry.routes[static_cast<std::size_t>(Strategy::cuda_fft)].seconds) ||
            (sliding && !entry.routes[static_cast<std::size_t>(Strategy::sliding)].seconds))
            return {Strategy::cpu, false};
        if (!(cpu_seconds > 0.) || !(accelerator_seconds > 0.))
            return {Strategy::cpu, false};

        const auto sliding_seconds = sliding ?
            entry.routes[static_cast<std::size_t>(Strategy::sliding)].seconds : 0.;
        const double device_share = cpu_seconds / (cpu_seconds + accelerator_seconds);
        const auto& mixed = entry.routes[static_cast<std::size_t>(projection_split_strategy(accelerator))];
        auto best_solo = std::min(cpu_seconds, accelerator_seconds);
        Strategy best_solo_route = cpu_seconds <= accelerator_seconds ? Strategy::cpu : accelerator;
        if (sliding && sliding_seconds > 0. && sliding_seconds < best_solo) {
            best_solo = sliding_seconds;
            best_solo_route = Strategy::sliding;
        }
        if (mixed.seconds > 0.) {
            if (!under_pressure && entry.visits - mixed.last_sample >= 24)
                return {Strategy::mixed, true, accelerator, device_share};
            if (mixed.seconds < best_solo)
                return {Strategy::mixed, false, accelerator, device_share};
            return {best_solo_route, false, accelerator, device_share};
        }

        // Sample the combined route once after both solo costs are known. It
        // may improve completion time when its two disjoint assignments overlap.
        return {Strategy::mixed, true, accelerator, device_share};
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

    Strategy choose_scoring(const Shape& shape, bool device_coherent, bool device_energy,
                            bool under_pressure, double cpu_coherent_seconds) {
        auto& entry = find(shape);
        const auto& serial = entry.routes[static_cast<std::size_t>(Strategy::cpu)];
        const auto& device_serial = entry.routes[static_cast<std::size_t>(Strategy::scoring_device_serial)];
        const bool device_qualified = device_coherent && device_energy;
        if (under_pressure && serial.seconds && device_qualified && !device_serial.seconds)
            return Strategy::scoring_device_serial;
        // The CPU coherent portion already costs more than a complete device
        // assignment even with all workers. Revisit this overlap off backlog.
        const bool try_cpu_coherent = device_energy && (!under_pressure || !device_serial.seconds ||
            cpu_coherent_seconds <= 2. * device_serial.seconds);
        // The sequential route also tunes its energy and coherent placement.
        // Refresh it even under backlog so early CPU-only measurements cannot
        // permanently favor overlap after fast GPU scoring becomes ready.
        if (entry.visits - serial.last_sample >= 8) return Strategy::cpu;
        std::array<bool, route_count> available{true, device_coherent};
        available[static_cast<std::size_t>(Strategy::scoring_device_energy)] = try_cpu_coherent;
        available[static_cast<std::size_t>(Strategy::scoring_device_serial)] = device_qualified;
        return select(entry, available, under_pressure).strategy;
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
        route.seconds = route.seconds > 0. ? .75 * route.seconds + .25 * seconds : seconds;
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
    };
    struct Entry {
        Shape shape{};
        std::array<Measurement, route_count> routes{};
        std::size_t touched{}, visits{};
    };
    static Selection select(const Entry& entry, const std::array<bool, route_count>& available, bool under_pressure) {
        std::size_t best = 0;
        double best_seconds = std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < available.size(); ++i) {
            if (available[i] && entry.routes[i].seconds > 0 && entry.routes[i].seconds < best_seconds) {
                best = i;
                best_seconds = entry.routes[i].seconds;
            }
        }
        // Establish a CPU reference and sample each eligible alternative once,
        // even when the stream is already behind. Defer repeat probes until
        // the receiver catches up.
        if (entry.routes[0].seconds > 0) {
            for (std::size_t i = 1; i < available.size(); ++i) {
                const auto& route = entry.routes[i];
                if (available[i] && !route.seconds)
                    return {static_cast<Strategy>(i), true};
            }
            if (!under_pressure) {
                for (std::size_t i = 0; i < available.size(); ++i) {
                    const auto& route = entry.routes[i];
                    if (i != best && available[i] && entry.visits - route.last_sample >= 24)
                        return {static_cast<Strategy>(i), true};
                }
            }
        }
        return {static_cast<Strategy>(best), false};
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
