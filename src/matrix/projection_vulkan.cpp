#include "projection_device.hpp"

#if defined(DATAPUMP_MATRIX_VULKAN)
#include "datapump/execution.hpp"
#include "scoring.hpp"
#include "triad_vulkan_core.hpp"

#include <algorithm>
#include <exception>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>

namespace datapump::matrix::detail {
namespace {
namespace vk = datapump::triad::v3::receiver_detail::vulkan;
namespace triad = datapump::triad::v3;

// Keep the Vulkan footprint independent of input length. At most this many
// 1024-point transforms are resident at once; a larger call is streamed in
// chunks through the same buffers and plan.
constexpr std::size_t rows = 1024;
constexpr std::size_t batch_capacity = 256;
constexpr std::size_t workspace_bytes = 16 * vk::mib;

struct ProjectionSession {
    std::shared_ptr<vk::Shared> shared;
    vk::Context context;
    std::unique_ptr<vk::Buffer> input;
    std::unique_ptr<vk::Buffer> temporary;
    std::unique_ptr<vk::FftPlan> plan;
    std::size_t maximum_charged_bytes = 0;

    explicit ProjectionSession(std::optional<unsigned> physical_index)
        : shared(std::make_shared<vk::Shared>(triad::VulkanReceiverOptions{
              .device_index = physical_index.value_or(0),
              .workspace_bytes = workspace_bytes,
              .coarse_precision = triad::VulkanCoarsePrecision::fp32}, !physical_index)),
          context(shared, {}, triad::receiver_detail::StageFamily::varying),
          input(), temporary() {
        if (!context.try_admit(workspace_bytes))
            throw triad::ReceiverWorkspaceError("Matrix Vulkan projection workspace is busy");
        try {
            input = std::make_unique<vk::Buffer>(context, rows * batch_capacity * sizeof(vk::FloatComplex));
            temporary = std::make_unique<vk::Buffer>(context, rows * batch_capacity * sizeof(vk::FloatComplex));
            plan = context.make_plan(rows, batch_capacity, false, *input, *temporary, {}, true);
            maximum_charged_bytes = context.peak_allocated;
        } catch (...) {
            context.release_admission();
            throw;
        }
    }

    void project(std::span<Sample> apertures) {
        auto* mapped = static_cast<Sample*>(input->mapped);
        const auto count = apertures.size() / rows;
        for (std::size_t first = 0; first < count; first += batch_capacity) {
            const auto active = std::min(batch_capacity, count - first);
            std::copy_n(apertures.data() + first * rows, active * rows, mapped);
            // Padding batches are defined zero transforms, so they cannot
            // affect the active outputs and do not require a second plan.
            std::fill(mapped + active * rows, mapped + batch_capacity * rows, Sample{});
            triad::receiver_detail::StageDeviceWork work;
            context.run({}, [&](triad::receiver_detail::BulkReceipt&) {
                context.append(*plan, rows, batch_capacity, false, work);
            });
            std::copy_n(mapped, active * rows, apertures.data() + first * rows);
        }
    }
};

} // namespace

struct ProjectionDevice::Impl {
    explicit Impl(std::optional<unsigned> physical_index) : session(physical_index) {}
    ProjectionSession session;
    std::mutex project_mutex;
};

ProjectionDevice::ProjectionDevice(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
ProjectionDevice::~ProjectionDevice() = default;

std::optional<std::array<std::uint8_t, 16>> ProjectionDevice::device_uuid() const {
    return impl_->session.shared->total.device_uuid;
}

bool ProjectionDevice::project(std::span<Sample> apertures, std::string& route_device, std::string& error) {
    route_device.clear();
    error.clear();
    if (apertures.empty() || apertures.size() % rows != 0) {
        error = "Matrix Vulkan projection requires a nonempty whole number of 1024-sample apertures";
        return false;
    }
    std::lock_guard lock(impl_->project_mutex);
    try {
        route_device = std::string(impl_->session.shared->properties.deviceName) + " (projection peak " +
            std::to_string(impl_->session.maximum_charged_bytes) + " bytes; 16 MiB cap)";
        impl_->session.project(apertures);
        return true;
    } catch (const std::exception& failure) {
        error = failure.what();
        route_device.clear();
        return false;
    } catch (...) {
        error = "Matrix Vulkan projection failed with an unknown backend error";
        route_device.clear();
        return false;
    }
}

std::shared_ptr<ProjectionDevice> make_projection_device(std::string& error,
                                                         std::optional<unsigned> physical_index) {
    error.clear();
    static std::mutex mutex;
    static std::map<std::optional<unsigned>, std::weak_ptr<ProjectionDevice>> reusable;
    std::lock_guard lock(mutex);
    std::erase_if(reusable, [](const auto& entry) { return entry.second.expired(); });
    if (const auto found = reusable.find(physical_index); found != reusable.end())
        if (auto active = found->second.lock()) return active;
    try {
        auto device = std::shared_ptr<ProjectionDevice>(new ProjectionDevice(
            std::make_unique<ProjectionDevice::Impl>(physical_index)));
        // Keep only live entries. A high adapter count must not make this
        // process-wide weak cache grow without bound.
        if (reusable.size() < 16 || reusable.contains(physical_index)) reusable[physical_index] = device;
        return device;
    } catch (const std::exception& failure) {
        error = failure.what();
        return {};
    } catch (...) {
        error = "Matrix Vulkan projection initialization failed with an unknown backend error";
        return {};
    }
}

struct ProjectionPool::Impl {
    // Each underlying VkFFT session retains at most 16 MiB.
    static constexpr unsigned max_devices = 4;

    struct Adapter {
        std::shared_ptr<ProjectionDevice> device;
        std::array<std::uint8_t, 16> uuid;
        std::string name;
        double seconds_per_batch = 0.;
    };
    struct Measurement {
        double seconds = 0.;
        unsigned last_sample = 0;
    };
    struct Shape {
        std::size_t apertures = 0;
        std::size_t touched = 0;
        unsigned samples = 0;
        // Compare whole assignments by physical-device mask. Probe the
        // individual devices and prefixes of their measured ranking only.
        std::array<Measurement, 1u << max_devices> routes;
    };

    explicit Impl(unsigned adapter_limit) : limit(std::min(adapter_limit, max_devices)) {}

    void prepare(unsigned width, std::string& error) {
        while (active < width && next_candidate < candidates.size()) {
            const auto& candidate = candidates[next_candidate++];
            auto device = make_projection_device(error, candidate.index);
            if (!device) continue;
            if (device->device_uuid() != candidate.uuid) {
                error = "Matrix Vulkan projection adapter identity changed during setup";
                continue;
            }
            adapters[active++] = {std::move(device), candidate.uuid, candidate.name};
        }
    }

    Shape& compare_shape(std::size_t apertures) {
        auto found = std::ranges::find(shapes, apertures, &Shape::apertures);
        if (found == shapes.end()) {
            found = std::ranges::min_element(shapes, {}, &Shape::touched);
            *found = Shape{};
            found->apertures = apertures;
        }
        found->touched = ++clock;
        return *found;
    }

    unsigned desired_device_count(const Shape& shape, unsigned max_width) const {
        if (!max_width || active >= limit || next_candidate >= candidates.size()) return active;
        if (!active) return 1;
        // A wider route can use an additional queue immediately. Single-queue
        // work can also benefit from a better solo adapter, but wait for more
        // comparable assignments before incurring another context setup.
        const auto observations_per_device = active < max_width ? 4u : 16u;
        return shape.samples >= observations_per_device * active ? active + 1 : active;
    }

    unsigned choose_route(const Shape& shape, unsigned max_width) const {
        std::array<unsigned, 2 * max_devices - 1> options{};
        std::array<unsigned, max_devices> ranking{};
        for (unsigned i = 0; i < active; ++i) {
            const auto solo = 1u << i;
            if (!shape.routes[solo].seconds) return solo;
            options[i] = solo;
            ranking[i] = solo;
        }
        const auto elapsed = [&](unsigned mask) { return shape.routes[mask].seconds; };
        const auto width = std::min(active, max_width);
        std::ranges::stable_sort(std::span(ranking).first(active), [&](unsigned a, unsigned b) {
            return elapsed(a) != elapsed(b) ? elapsed(a) < elapsed(b) : a < b;
        });
        unsigned mask = ranking[0];
        for (unsigned i = 1; i < width; ++i) {
            mask |= ranking[i];
            options[active + i - 1] = mask;
        }
        const auto measured_options = std::span(options).first(active + width - 1);
        for (const auto route : measured_options)
            if (!elapsed(route)) return route;
        for (const auto route : measured_options)
            if (shape.samples - shape.routes[route].last_sample >= 32) return route;
        return *std::ranges::min_element(measured_options, {}, elapsed);
    }

    unsigned limit;
    unsigned active = 0;
    bool enumerated = false;
    std::vector<MatrixVulkanAdapter> candidates;
    std::size_t next_candidate = 0, clock = 0;
    std::array<Adapter, max_devices> adapters{};
    std::array<Shape, 16> shapes{};
};

ProjectionPool::ProjectionPool(unsigned adapter_limit) : impl_(std::make_unique<Impl>(adapter_limit)) {}
ProjectionPool::~ProjectionPool() = default;

bool ProjectionPool::ready() const noexcept { return impl_->active != 0; }

bool ProjectionPool::project(std::span<Sample> apertures, std::string& route_device, std::string& error,
                             std::vector<ProjectionAssignment>& assignments, unsigned coordinators) {
    assignments.clear();
    route_device.clear();
    error.clear();
    if (!coordinators || apertures.empty() || apertures.size() % rows != 0) {
        error = "Matrix Vulkan projection needs a coordinator and whole 1024-sample apertures";
        return false;
    }
    auto& state = *impl_;
    if (!state.enumerated) {
        state.candidates = matrix_vulkan_adapters(error);
        state.enumerated = true;
    }
    const auto row_count = apertures.size() / rows;
    const auto batches = (row_count - 1) / batch_capacity + 1;
    const auto max_width = static_cast<unsigned>(std::min<std::size_t>({state.limit, coordinators, batches}));
    auto& shape = state.compare_shape(row_count);
    state.prepare(state.desired_device_count(shape, max_width), error);
    if (!state.active || !max_width) {
        if (error.empty()) error = "No usable Matrix Vulkan projection adapter";
        return false;
    }
    error.clear();

    const auto route = state.choose_route(shape, max_width);
    struct Shard {
        unsigned adapter = 0;
        std::size_t batches = 1;
        std::span<Sample> apertures;
        std::string device, error;
        double seconds = 0.;
        bool success = false;
    };
    std::array<Shard, Impl::max_devices> shards{};
    unsigned width = 0;
    for (unsigned i = 0; i < state.active; ++i)
        if (route & (1u << i)) shards[width++].adapter = i;
    const auto rate = [&](unsigned i) {
        const auto measured = state.adapters[shards[i].adapter].seconds_per_batch;
        if (measured > 0.) return measured;
        const auto first = state.adapters[0].seconds_per_batch;
        return first > 0. ? first : 1.;
    };
    // Keep whole VkFFT batches together to avoid padding additional FFT
    // launches. Give each further batch to the earliest predicted finisher.
    for (auto remaining = batches - width; remaining; --remaining) {
        unsigned best = 0;
        for (unsigned i = 1; i < width; ++i)
            if ((shards[i].batches + 1) * rate(i) < (shards[best].batches + 1) * rate(best)) best = i;
        ++shards[best].batches;
    }
    for (unsigned i = 0; i < width; ++i) {
        auto& shard = shards[i];
        const auto count = i + 1 == width ? apertures.size() : shard.batches * batch_capacity * rows;
        shard.apertures = apertures.first(count);
        apertures = apertures.subspan(count);
    }

    const auto start = execution::Clock::now();
    const auto execute = [&](unsigned i) {
        auto& shard = shards[i];
        const auto submitted = execution::Clock::now();
        try {
            shard.success = state.adapters[shard.adapter].device->project(shard.apertures, shard.device, shard.error);
        } catch (const std::exception& failure) {
            shard.error = failure.what();
        } catch (...) {
            shard.error = "Matrix Vulkan projection shard failed with an unknown backend error";
        }
        shard.seconds = std::chrono::duration<double>(execution::Clock::now() - submitted).count();
    };
    try {
        // Helpers are destroyed and joined before control can reach the
        // error handler. They never outlive the supplied aperture span.
        std::array<execution::Task, Impl::max_devices - 1> helpers;
        for (unsigned i = 1; i < width; ++i) helpers[i - 1] = execution::Task([&, i] { execute(i); });
        execute(0);
        for (unsigned i = 1; i < width; ++i) helpers[i - 1].join();
    } catch (const std::exception& failure) {
        error = failure.what();
        return false;
    } catch (...) {
        error = "Matrix Vulkan projection shard failed with an unknown backend error";
        return false;
    }
    const auto elapsed = std::chrono::duration<double>(execution::Clock::now() - start).count();
    const auto assigned = std::span(shards).first(width);
    if (!std::ranges::all_of(assigned, &Shard::success)) {
        unsigned failed = 0;
        for (auto& shard : assigned) {
            if (shard.success) continue;
            failed |= 1u << shard.adapter;
            if (error.empty()) error = std::move(shard.error);
        }
        unsigned retained = 0;
        for (unsigned i = 0; i < state.active; ++i) {
            if (failed & (1u << i)) {
                state.adapters[i] = {};
            } else {
                if (retained != i) state.adapters[retained] = std::move(state.adapters[i]);
                ++retained;
            }
        }
        state.active = retained;
        state.shapes = {};
        if (!state.active) {
            std::string setup_error;
            state.prepare(1, setup_error);
        }
        return false;
    }

    const auto update = [](double previous, double sample) {
        return previous > 0. ? .75 * previous + .25 * sample : sample;
    };
    auto& measured = shape.routes[route];
    measured.seconds = update(measured.seconds, elapsed);
    measured.last_sample = ++shape.samples;
    for (unsigned i = 0; i < width; ++i) {
        const auto& shard = shards[i];
        auto& adapter = state.adapters[shard.adapter];
        adapter.seconds_per_batch = update(adapter.seconds_per_batch, shard.seconds / shard.batches);
        assignments.push_back({adapter.uuid, adapter.name, shard.apertures.size() / rows, shard.seconds});
    }
    route_device = width == 1 ? std::move(shards[0].device) : std::to_string(width) + " Vulkan projection adapters";
    return true;
}

} // namespace datapump::matrix::detail

#else

namespace datapump::matrix::detail {

struct ProjectionDevice::Impl {};

ProjectionDevice::ProjectionDevice(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
ProjectionDevice::~ProjectionDevice() = default;

std::optional<std::array<std::uint8_t, 16>> ProjectionDevice::device_uuid() const { return {}; }

bool ProjectionDevice::project(std::span<Sample> apertures, std::string& route_device, std::string& error) {
    (void)apertures;
    route_device.clear();
    error = "Matrix Vulkan projection is unavailable in this CPU-only build";
    return false;
}

std::shared_ptr<ProjectionDevice> make_projection_device(std::string& error, std::optional<unsigned>) {
    error = "Matrix Vulkan projection is unavailable in this CPU-only build";
    return {};
}

struct ProjectionPool::Impl {};

ProjectionPool::ProjectionPool(unsigned) {}
ProjectionPool::~ProjectionPool() = default;
bool ProjectionPool::ready() const noexcept { return false; }

bool ProjectionPool::project(std::span<Sample>, std::string& route_device, std::string& error,
                             std::vector<ProjectionAssignment>& assignments, unsigned) {
    assignments.clear();
    route_device.clear();
    error = "Matrix Vulkan projection is unavailable in this CPU-only build";
    return false;
}

} // namespace datapump::matrix::detail

#endif
