#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace datapump::matrix::detail {

enum class Strategy { cpu, vulkan, tensor, sliding, mixed };

// A receiver-local history. Work must have equivalent geometry and include
// preparation and final results in the measured time. Fixed storage bounds
// profiling even when acquisition keeps changing the shape of ready work.
class StrategyCosts {
public:
    using Shape = std::array<std::size_t, 4>;
    struct Selection {
        Strategy strategy{};
        bool probe{};
    };

    Selection choose(const Shape& shape, bool vulkan, bool tensor, bool under_pressure,
                     bool sliding = false, bool allow_split = false) {
        auto& entry = find(shape);
        const auto cpu_seconds = entry.routes[static_cast<std::size_t>(Strategy::cpu)].seconds;
        const auto device = tensor ? Strategy::tensor : Strategy::vulkan;
        const auto device_seconds = entry.routes[static_cast<std::size_t>(device)].seconds;
        const bool split = allow_split && (vulkan || tensor) && cpu_seconds > 0. && device_seconds > 0. &&
                           std::max(cpu_seconds, device_seconds) <= 10. * std::min(cpu_seconds, device_seconds);
        const std::array available{true, vulkan, tensor, sliding, split};
        std::size_t best = 0;
        double best_seconds = std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < available.size(); ++i) {
            if (available[i] && entry.routes[i].seconds > 0 && entry.routes[i].seconds < best_seconds) {
                best = i;
                best_seconds = entry.routes[i].seconds;
            }
        }
        // Establish a CPU reference and allow early useful alternatives. Avoid
        // revisiting a slower known route when the stream is already behind.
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

    double device_share(const Shape& shape, Strategy device) {
        const auto& routes = find(shape).routes;
        const auto cpu = routes[static_cast<std::size_t>(Strategy::cpu)].seconds;
        const auto accelerator = routes[static_cast<std::size_t>(device)].seconds;
        return cpu / (cpu + accelerator);
    }

    void record(const Shape& shape, Strategy strategy, double seconds) {
        if (!(seconds > 0.) || !std::isfinite(seconds)) return;
        auto& entry = find(shape);
        auto& route = entry.routes[static_cast<std::size_t>(strategy)];
        route.seconds = route.seconds > 0. ? .75 * route.seconds + .25 * seconds : seconds;
        route.last_sample = ++entry.visits;
    }

private:
    struct Measurement {
        double seconds{};
        std::size_t last_sample{};
    };
    struct Entry {
        Shape shape{};
        std::array<Measurement, 5> routes{};
        std::size_t touched{}, visits{};
    };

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
