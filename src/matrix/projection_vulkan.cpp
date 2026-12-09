#include "projection_device.hpp"

#if defined(DATAPUMP_MATRIX_VULKAN)
#include "triad_vulkan_core.hpp"

#include <algorithm>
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

    ProjectionSession()
        : shared(std::make_shared<vk::Shared>(triad::VulkanReceiverOptions{
              .workspace_bytes = workspace_bytes,
              .coarse_precision = triad::VulkanCoarsePrecision::fp32}, true)),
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
    ProjectionSession session;
    std::mutex project_mutex;
};

ProjectionDevice::ProjectionDevice(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
ProjectionDevice::~ProjectionDevice() = default;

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

std::shared_ptr<ProjectionDevice> make_projection_device(std::string& error) {
    error.clear();
    static std::mutex mutex;
    static std::weak_ptr<ProjectionDevice> reusable;
    std::lock_guard lock(mutex);
    if (auto active = reusable.lock()) return active;
    try {
        auto device = std::shared_ptr<ProjectionDevice>(new ProjectionDevice(std::make_unique<ProjectionDevice::Impl>()));
        reusable = device;
        return device;
    } catch (const std::exception& failure) {
        error = failure.what();
        return {};
    } catch (...) {
        error = "Matrix Vulkan projection initialization failed with an unknown backend error";
        return {};
    }
}

} // namespace datapump::matrix::detail

#else

namespace datapump::matrix::detail {

struct ProjectionDevice::Impl {};

ProjectionDevice::ProjectionDevice(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
ProjectionDevice::~ProjectionDevice() = default;

bool ProjectionDevice::project(std::span<Sample> apertures, std::string& route_device, std::string& error) {
    (void)apertures;
    route_device.clear();
    error = "Matrix Vulkan projection is unavailable in this CPU-only build";
    return false;
}

std::shared_ptr<ProjectionDevice> make_projection_device(std::string& error) {
    error = "Matrix Vulkan projection is unavailable in this CPU-only build";
    return {};
}

} // namespace datapump::matrix::detail

#endif
