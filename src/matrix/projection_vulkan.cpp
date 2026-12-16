#include "projection_device.hpp"

#if defined(DATAPUMP_MATRIX_VULKAN)
#include "datapump/execution.hpp"
#include "long_diffuse.hpp"
#include "long_diffuse_shader.hpp"
#include "long_power_shader.hpp"
#include "long_power_tensor_shader.hpp"
#include "scoring.hpp"
#include "triad_vulkan_core.hpp"
#include "vulkan_placement.hpp"
#include "vulkan_shader.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <exception>
#include <map>
#include <memory>
#include <mutex>
#include <numbers>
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
constexpr unsigned mfsk_bins = 2 * Profile::mfsk_look_samples;
static_assert(mfsk_bins == 256);
constexpr std::size_t workspace_bytes = 16 * vk::mib;
constexpr std::size_t checkpoint_cells = 16;
constexpr std::size_t checkpoint_samples = checkpoint_cells * cell_samples;
constexpr std::size_t batch_checkpoints = batch_capacity / checkpoint_cells;
static_assert(rows == 1024 && cell_samples == 512 && grid_positions == 352 && first_bin == -176);
static_assert(sizeof(Sample) == sizeof(vk::FloatComplex));
static_assert(checkpoint_cells == LongDiffuse::cells_per_checkpoint && long_diffuse_side_bins == 8);

enum LongRoute { rolling_fft, rolling_tensor, rolling_diffuse, rolling_route_count };
constexpr std::array long_route_names{"Vulkan long rolling FFT", "Vulkan long Tensor Core FFT", "Vulkan long diffuse FFT"};

struct LongPowerSession {
    struct TensorPlan {
        vk::Buffer roots;
        vk::Pipeline fft;

        TensorPlan(vk::Context& context, vk::Buffer& samples, vk::Buffer& spectrum)
            : roots(context, rows / 2 * sizeof(vk::FloatComplex)),
              fft(context, binary(), 3, sizeof(std::uint32_t)) {
            auto* coefficients = static_cast<vk::FloatComplex*>(roots.mapped);
            for (std::size_t i = 0; i < rows / 2; ++i) {
                const double angle = -2 * std::numbers::pi * static_cast<double>(i) / rows;
                coefficients[i] = {static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))};
            }
            const std::array buffers{&samples, &spectrum, &roots};
            context.bind(fft, buffers);
        }

    private:
        static const vk::Spirv& binary() {
            static const auto binary = compile_vulkan_shader(long_power_tensor_shader);
            return binary;
        }
    };

    vk::Buffer raw, power, means, increments, guard;
    vk::Pipeline pad, quantize;
    std::unique_ptr<vk::Pipeline> normalize;
    std::array<std::unique_ptr<vk::FftPlan>, std::bit_width(batch_checkpoints) - 1> short_plans;
    std::unique_ptr<TensorPlan> tensor_plan;

    LongPowerSession(vk::Context& context, vk::Buffer& spectrum)
        : raw(context, batch_capacity * cell_samples * sizeof(vk::FloatComplex)),
          power(context, batch_capacity * rows * sizeof(float)),
          means(context, batch_capacity * sizeof(vk::DoubleComplex)),
          increments(context, batch_checkpoints * rows * sizeof(std::uint32_t), true),
          guard(context, sizeof(std::uint32_t), true),
          pad(context, pad_binary(), 2, sizeof(std::uint32_t)),
          quantize(context, quantize_binary(), 4, sizeof(std::uint32_t)),
          normalize(make_normalizer(context)) {
        const std::array pad_buffers{&raw, &spectrum};
        const std::array normalize_buffers{&spectrum, &power, &means, &guard};
        const std::array quantize_buffers{&power, &means, &increments, &guard};
        context.bind(pad, pad_buffers);
        context.bind(*normalize, normalize_buffers);
        context.bind(quantize, quantize_buffers);
    }

    vk::FftPlan& plan(vk::Context& context, vk::Buffer& spectrum, vk::Buffer& temporary,
                     vk::FftPlan& full, std::size_t padded_cells) {
        if (padded_cells == batch_capacity) return full;
        const auto index = std::bit_width(padded_cells / checkpoint_cells) - 1;
        auto& short_plan = short_plans[index];
        if (!short_plan) short_plan = context.make_plan(rows, padded_cells, false, spectrum, temporary, {}, true);
        return *short_plan;
    }

private:
    static const vk::Spirv& pad_binary() {
        static const auto binary = compile_vulkan_shader(long_power_pad_shader);
        return binary;
    }
    static bool supports_subgroup_median(const vk::Context& context) {
        VkPhysicalDeviceSubgroupProperties subgroup{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
        VkPhysicalDeviceProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        properties.pNext = &subgroup;
        vkGetPhysicalDeviceProperties2(context.shared->physical, &properties);
        constexpr VkSubgroupFeatureFlags used = VK_SUBGROUP_FEATURE_BASIC_BIT | VK_SUBGROUP_FEATURE_SHUFFLE_BIT;
        return (subgroup.supportedStages & VK_SHADER_STAGE_COMPUTE_BIT) != 0 &&
            (subgroup.supportedOperations & used) == used &&
            std::has_single_bit(subgroup.subgroupSize) && subgroup.subgroupSize >= 16 && subgroup.subgroupSize <= 256;
    }

    static std::unique_ptr<vk::Pipeline> make_normalizer(vk::Context& context) {
        if (supports_subgroup_median(context)) {
            try {
                static const auto subgroup_binary = compile_vulkan_shader(
                    "#version 450\n#define MATRIX_ROLLING_SUBGROUP 1\n" +
                    std::string(long_power_normalize_shader.substr(long_power_normalize_shader.find('\n') + 1)));
                return std::make_unique<vk::Pipeline>(context, subgroup_binary, 4, sizeof(std::uint32_t));
            } catch (const Error&) {
                // Keep the portable FFT route on a driver that declines the
                // optional subgroup shader despite advertising its features.
            }
        }
        static const auto binary = compile_vulkan_shader(long_power_normalize_shader);
        return std::make_unique<vk::Pipeline>(context, binary, 4, sizeof(std::uint32_t));
    }
    static const vk::Spirv& quantize_binary() {
        static const auto binary = compile_vulkan_shader(long_power_checkpoint_shader);
        return binary;
    }
};

// Reuse the main spectral and temporary allocations. Every diffuse shape
// fits in the same slot count as the 256 zero-padded one-cell transforms.
struct LongDiffuseSession {
    struct Pad {
        std::uint32_t look_samples, fft_samples, looks;
    };
    struct Normalize {
        std::uint32_t fft_samples, look_samples, reference_begin, reference_count, side_bins, sort_size;
        std::array<double, long_diffuse_side_bins + 1> weights;
    };
    struct Finish {
        std::uint32_t looks_per_checkpoint, padding;
        double noise_scale;
    };
    static_assert(offsetof(Normalize, weights) == 24 && sizeof(Finish) == 16);

    vk::Buffer raw, weighted, means, increments, guard;
    vk::Pipeline pad, normalize, finish;
    using Plan = std::unique_ptr<vk::FftPlan>;
    static constexpr auto minimum_checkpoint_cells = wide_eme_coarse_checkpoint_cells;
    std::array<std::array<Plan, std::bit_width(batch_capacity / minimum_checkpoint_cells)>,
        std::bit_width(checkpoint_cells)> plans;

    LongDiffuseSession(vk::Context& context, vk::Buffer& spectrum)
        : raw(context, batch_capacity * cell_samples * sizeof(Sample)),
          weighted(context, batch_capacity * rows * sizeof(double)),
          means(context, batch_capacity * sizeof(vk::DoubleComplex)),
          increments(context, batch_checkpoints * rows * sizeof(std::uint32_t), true),
          guard(context, sizeof(std::uint32_t), true),
          pad(context, pad_binary(), 2, sizeof(Pad)),
          normalize(context, normalize_binary(), 4, sizeof(Normalize)),
          finish(context, finish_binary(), 4, sizeof(Finish)) {
        const std::array pad_buffers{&raw, &spectrum};
        const std::array normalize_buffers{&spectrum, &weighted, &means, &guard};
        const std::array finish_buffers{&weighted, &means, &increments, &guard};
        context.bind(pad, pad_buffers);
        context.bind(normalize, normalize_buffers);
        context.bind(finish, finish_buffers);
    }

    bool project(vk::Context& context, vk::Buffer& spectrum, vk::Buffer& temporary,
                 std::span<const Sample> samples, std::span<std::uint32_t> deltas,
                 const LongDiffuseDevicePlan& diffuse) {
        const auto checkpoint = diffuse.checkpoint_cells * cell_samples;
        const auto checkpoints = samples.size() / checkpoint;
        const auto padded_checkpoints = std::bit_ceil(checkpoints);
        const auto& config = diffuse.config;
        const auto looks_per_checkpoint = vk::narrow(diffuse.checkpoint_cells / config.cells_per_look);
        const auto look_samples = vk::narrow(config.cells_per_look * cell_samples);
        const auto fft_samples = std::max(look_samples, vk::narrow(rows));
        const auto looks = vk::narrow(checkpoints * looks_per_checkpoint);
        const auto padded_looks = padded_checkpoints * looks_per_checkpoint;
        const auto padded_cell_groups = padded_checkpoints * diffuse.checkpoint_cells / minimum_checkpoint_cells;
        auto& plan = plans[std::countr_zero(config.cells_per_look)][std::countr_zero(padded_cell_groups)];
        if (!plan) plan = context.make_plan(fft_samples, padded_looks, false, spectrum, temporary, {}, true);

        const bool pad_looks = look_samples != fft_samples;
        auto* input = static_cast<std::byte*>(pad_looks ? raw.mapped : spectrum.mapped);
        std::memcpy(input, samples.data(), samples.size_bytes());
        if (!pad_looks && checkpoints != padded_checkpoints)
            std::memset(input + samples.size_bytes(), 0, (padded_checkpoints - checkpoints) * checkpoint * sizeof(Sample));
        auto& reference = *static_cast<std::uint32_t*>(guard.mapped);
        reference = 0;
        triad::receiver_detail::StageDeviceWork work;
        context.run({}, [&](triad::receiver_detail::BulkReceipt& receipt) {
            if (pad_looks) context.dispatch(pad, Pad{look_samples, fft_samples, looks}, padded_looks, receipt);
            context.append(*plan, fft_samples, padded_looks, false, work);
            context.dispatch(normalize, Normalize{fft_samples, look_samples, diffuse.reference_begin,
                diffuse.reference_count, config.side_bins, std::bit_ceil(diffuse.reference_count), config.weights}, looks, receipt);
            context.dispatch(finish, Finish{looks_per_checkpoint, 0, config.noise_scale}, checkpoints, receipt);
        });
        if (reference) return false;
        std::memcpy(deltas.data(), increments.mapped, deltas.size_bytes());
        return true;
    }

private:
    static const vk::Spirv& pad_binary() {
        static const auto binary = compile_vulkan_shader(long_diffuse_pad_shader);
        return binary;
    }
    static const vk::Spirv& normalize_binary() {
        static const auto binary = compile_vulkan_shader(long_diffuse_normalize_shader);
        return binary;
    }
    static const vk::Spirv& finish_binary() {
        static const auto binary = compile_vulkan_shader(long_diffuse_checkpoint_shader);
        return binary;
    }
};

struct ProjectionSession {
    std::shared_ptr<vk::Shared> shared;
    vk::Context context;
    std::unique_ptr<vk::Buffer> input;
    std::unique_ptr<vk::Buffer> temporary;
    std::unique_ptr<vk::FftPlan> plan;
    std::array<std::unique_ptr<vk::FftPlan>,11> mfsk_plans;
    std::unique_ptr<LongPowerSession> long_power;
    std::unique_ptr<LongDiffuseSession> long_diffuse;
    std::size_t maximum_charged_bytes = 0;

    explicit ProjectionSession(std::optional<unsigned> physical_index)
        : shared(std::make_shared<vk::Shared>(triad::VulkanReceiverOptions{
              .device_index = physical_index.value_or(0),
              .workspace_bytes = workspace_bytes,
              .coarse_precision = triad::VulkanCoarsePrecision::fp32}, !physical_index, true)),
          context(shared, {}, triad::receiver_detail::StageFamily::varying),
          input(), temporary() {
        if (!context.try_admit(workspace_bytes))
            throw triad::ReceiverWorkspaceError("Matrix Vulkan projection workspace is busy");
        try {
            input = std::make_unique<vk::Buffer>(context, rows * batch_capacity * sizeof(vk::FloatComplex));
            temporary = std::make_unique<vk::Buffer>(context, rows * batch_capacity * sizeof(vk::FloatComplex));
            maximum_charged_bytes = context.peak_allocated;
        } catch (...) {
            context.release_admission();
            throw;
        }
    }

    void project(std::span<Sample> apertures, unsigned fft_bins) {
        auto* mapped = static_cast<Sample*>(input->mapped);
        const auto count = apertures.size() / fft_bins;
        const auto capacity = rows * batch_capacity / fft_bins;
        for (std::size_t first = 0; first < count; first += capacity) {
            const auto active = std::min(capacity, count - first);
            const auto padded = fft_bins == mfsk_bins ? std::bit_ceil(active) : capacity;
            if (!plan && fft_bins == rows)
                plan = context.make_plan(rows,batch_capacity,false,*input,*temporary,{},true);
            auto* fft = plan.get();
            if (fft_bins == mfsk_bins) {
                auto& selected = mfsk_plans[std::countr_zero(padded)];
                if (!selected) selected = context.make_plan(mfsk_bins,padded,false,*input,*temporary,{},true);
                fft = selected.get();
            }
            std::copy_n(apertures.data() + first * fft_bins, active * fft_bins, mapped);
            // Padding batches are defined zero transforms, so they cannot
            // affect the active outputs and do not require a second plan.
            std::fill(mapped + active * fft_bins, mapped + padded * fft_bins, Sample{});
            triad::receiver_detail::StageDeviceWork work;
            context.run({}, [&](triad::receiver_detail::BulkReceipt&) {
                context.append(*fft, fft_bins, padded, false, work);
            });
            std::copy_n(mapped, active * fft_bins, apertures.data() + first * fft_bins);
        }
        maximum_charged_bytes = context.peak_allocated;
    }

    bool project_long(std::span<const Sample> samples, std::span<std::uint32_t> deltas, bool tensor) {
        if (tensor && !shared->tensor_matrix)
            throw triad::VulkanBackendUnavailable("Matrix Vulkan long Tensor Core FFT needs a compatible cooperative matrix");
        if (shared->host_scoring)
            throw triad::VulkanBackendUnavailable("Matrix Vulkan long power needs FP64 parity accumulation");
        if (!long_power) long_power = std::make_unique<LongPowerSession>(context, *input);
        auto& backend = *long_power;
        const auto cells = vk::narrow(samples.size() / cell_samples);
        const auto padded_cells = std::bit_ceil(cells);
        vk::FftPlan* long_plan = nullptr;
        if (tensor) {
            if (!backend.tensor_plan)
                backend.tensor_plan = std::make_unique<LongPowerSession::TensorPlan>(context, backend.raw, *input);
        } else {
            if (!plan) plan = context.make_plan(rows,batch_capacity,false,*input,*temporary,{},true);
            long_plan = &backend.plan(context, *input, *temporary, *plan, padded_cells);
        }
        std::memcpy(backend.raw.mapped, samples.data(), samples.size_bytes());
        auto& guard = *static_cast<std::uint32_t*>(backend.guard.mapped);
        guard = 0;
        triad::receiver_detail::StageDeviceWork work;
        context.run({}, [&](triad::receiver_detail::BulkReceipt& delta) {
            if (tensor) {
                context.dispatch(backend.tensor_plan->fft, cells, cells, delta);
            } else {
                context.dispatch(backend.pad, cells, padded_cells, delta);
                context.append(*long_plan, rows, padded_cells, false, work);
            }
            context.dispatch(*backend.normalize, cells, cells, delta);
            context.dispatch(backend.quantize, cells, cells / checkpoint_cells, delta);
        });
        maximum_charged_bytes = context.peak_allocated;
        if (guard) return false;
        std::memcpy(deltas.data(), backend.increments.mapped, deltas.size_bytes());
        return true;
    }

    bool project_diffuse(std::span<const Sample> samples, std::span<std::uint32_t> deltas,
                         const LongDiffuseDevicePlan& diffuse) {
        if (shared->host_scoring)
            throw triad::VulkanBackendUnavailable("Matrix Vulkan long diffuse power needs FP64 weighted accumulation");
        if (!long_diffuse) long_diffuse = std::make_unique<LongDiffuseSession>(context, *input);
        const auto accepted = long_diffuse->project(context, *input, *temporary, samples, deltas, diffuse);
        maximum_charged_bytes = context.peak_allocated;
        return accepted;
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

bool ProjectionDevice::supports_long_tensor() const noexcept {
    return impl_->session.shared->tensor_matrix && !impl_->session.shared->host_scoring;
}

bool ProjectionDevice::supports_long_diffuse() const noexcept {
    return !impl_->session.shared->host_scoring;
}

bool ProjectionDevice::project_long(std::span<const Sample> samples, std::span<std::uint32_t> increments,
                                    bool tensor, std::string& route_device, std::string& error,
                                    bool* requires_reference, const LongDiffuseDevicePlan* diffuse) {
    route_device.clear();
    error.clear();
    if (requires_reference) *requires_reference = false;
    const auto cells = diffuse ? diffuse->checkpoint_cells : checkpoint_cells;
    if (cells != checkpoint_cells && cells != wide_eme_coarse_checkpoint_cells) {
        error = "Matrix Vulkan long power has unsupported checkpoint geometry";
        return false;
    }
    const auto checkpoint = cells * cell_samples;
    const auto count = samples.size() / checkpoint;
    if (samples.empty() || samples.size() % checkpoint != 0 ||
        count > batch_checkpoints || increments.size() != count * rows) {
        error = "Matrix Vulkan long power requires matching complete input and output checkpoints";
        return false;
    }
    if (diffuse && (tensor || !std::has_single_bit(diffuse->config.cells_per_look) ||
        diffuse->config.cells_per_look > cells || diffuse->config.side_bins > long_diffuse_side_bins ||
        diffuse->reference_begin >= grid_positions || !diffuse->reference_count ||
        diffuse->reference_count > grid_positions - diffuse->reference_begin)) {
        error = "Matrix Vulkan long diffuse projection has unsupported checkpoint geometry";
        return false;
    }
    std::lock_guard lock(impl_->project_mutex);
    try {
        const auto strategy = diffuse ? rolling_diffuse : tensor ? rolling_tensor : rolling_fft;
        auto name = std::string(long_route_names[strategy]) + " on " +
            impl_->session.shared->properties.deviceName;
        const bool accepted = diffuse ? impl_->session.project_diffuse(samples, increments, *diffuse) :
            impl_->session.project_long(samples, increments, tensor);
        if (!accepted) {
            error = "Matrix Vulkan long power needs a CPU reference for a strongly concentrated spectrum";
            if (requires_reference) *requires_reference = true;
            return false;
        }
        route_device = std::move(name);
        return true;
    } catch (const std::exception& failure) {
        error = failure.what();
    } catch (...) {
        error = "Matrix Vulkan long power failed with an unknown backend error";
    }
    return false;
}

bool ProjectionDevice::project(std::span<Sample> apertures, std::string& route_device, std::string& error,
                               unsigned fft_bins) {
    route_device.clear();
    error.clear();
    if ((fft_bins != rows && fft_bins != mfsk_bins) || apertures.empty() || apertures.size() % fft_bins != 0) {
        error = "Matrix Vulkan projection requires nonempty whole 1024-bin or 256-bin apertures";
        return false;
    }
    std::lock_guard lock(impl_->project_mutex);
    try {
        impl_->session.project(apertures, fft_bins);
        route_device = std::string(impl_->session.shared->properties.deviceName) + " (projection peak " +
            std::to_string(impl_->session.maximum_charged_bytes) + " bytes; 16 MiB cap)";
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
        std::optional<execution::PciAddress> pci_address;
        double seconds_per_batch = 0., mfsk_seconds_per_batch = 0.;
        std::array<double, rolling_route_count> long_seconds_per_checkpoint{};
        std::array<bool, rolling_route_count> long_failed{};
    };
    struct Measurement {
        double seconds = 0.;
        unsigned last_sample = 0;
    };
    struct Shape {
        std::size_t apertures = 0;
        unsigned fft_bins = rows;
        std::size_t touched = 0;
        unsigned samples = 0;
        // Compare whole assignments by physical-device mask. Probe the
        // individual devices and prefixes of their measured ranking only.
        std::array<Measurement, 1u << max_devices> routes;
    };

    Impl(unsigned adapter_limit, unsigned adapter_rotation)
        : limit(std::min(adapter_limit, max_devices)), rotation(adapter_rotation) {}

    void prepare(unsigned width, std::string& error) {
        while (active < width && next_candidate < candidates.size()) {
            const auto& candidate = candidates[next_candidate++];
            auto device = make_projection_device(error, candidate.index);
            if (!device) continue;
            if (device->device_uuid() != candidate.uuid) {
                error = "Matrix Vulkan projection adapter identity changed during setup";
                continue;
            }
            adapters[active++] = {std::move(device), candidate.uuid, candidate.name, candidate.pci};
        }
    }

    Shape& compare_shape(std::size_t apertures, unsigned fft_bins) {
        auto found = std::ranges::find_if(shapes, [&](const auto& shape) {
            return shape.apertures == apertures && shape.fft_bins == fft_bins;
        });
        if (found == shapes.end()) {
            found = std::ranges::min_element(shapes, {}, &Shape::touched);
            *found = Shape{};
            found->apertures = apertures;
            found->fft_bins = fft_bins;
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

    unsigned choose_route(const Shape& shape, unsigned max_width, unsigned eligible) const {
        std::array<unsigned, 2 * max_devices - 1> options{};
        std::array<unsigned, max_devices> ranking{};
        unsigned usable = 0;
        for (unsigned i = 0; i < active; ++i) {
            const auto solo = 1u << i;
            if (!(eligible & solo)) continue;
            if (!shape.routes[solo].seconds) return solo;
            options[usable] = solo;
            ranking[usable++] = solo;
        }
        const auto elapsed = [&](unsigned mask) { return shape.routes[mask].seconds; };
        const auto width = std::min(usable, max_width);
        std::ranges::stable_sort(std::span(ranking).first(usable), [&](unsigned a, unsigned b) {
            return elapsed(a) != elapsed(b) ? elapsed(a) < elapsed(b) : a < b;
        });
        unsigned mask = ranking[0];
        for (unsigned i = 1; i < width; ++i) {
            mask |= ranking[i];
            options[usable + i - 1] = mask;
        }
        const auto measured_options = std::span(options).first(usable + width - 1);
        for (const auto route : measured_options)
            if (!elapsed(route)) return route;
        for (const auto route : measured_options)
            if (shape.samples - shape.routes[route].last_sample >= 32) return route;
        return *std::ranges::min_element(measured_options, {}, elapsed);
    }

    void enumerate(std::string& error) {
        if (!enumerated) {
            candidates = matrix_vulkan_adapters(error);
            rotate_vulkan_adapters(candidates, rotation);
            enumerated = true;
        }
    }

    unsigned long_adapters(LongRoute strategy) const noexcept {
        unsigned eligible = 0;
        for (unsigned i = 0; i < active; ++i) {
            const auto& adapter = adapters[i];
            if (!adapter.long_failed[strategy] &&
                (strategy != rolling_tensor || adapter.device->supports_long_tensor()) &&
                (strategy != rolling_diffuse || adapter.device->supports_long_diffuse()))
                eligible |= 1u << i;
        }
        return eligible;
    }

    void retire_long(LongRoute strategy, const std::array<std::uint8_t, 16>& uuid) {
        const auto in_use = std::span(adapters).first(active);
        if (auto found = std::ranges::find(in_use, uuid, &Adapter::uuid); found != in_use.end()) {
            found->long_failed[strategy] = true;
            long_shapes[strategy] = {};
        }
    }

    unsigned limit, rotation;
    unsigned active = 0;
    bool enumerated = false;
    std::vector<MatrixVulkanAdapter> candidates;
    std::size_t next_candidate = 0, clock = 0;
    std::array<Adapter, max_devices> adapters{};
    std::array<Shape, 16> shapes{};
    std::array<std::array<Shape, batch_checkpoints>, rolling_route_count> long_shapes{};
};

ProjectionPool::ProjectionPool(unsigned adapter_limit, unsigned adapter_rotation)
    : impl_(std::make_unique<Impl>(adapter_limit, adapter_rotation)) {}
ProjectionPool::~ProjectionPool() = default;

bool ProjectionPool::ready() const noexcept { return impl_->active != 0; }

bool ProjectionPool::has_rolling_fft_adapter() const noexcept { return impl_->long_adapters(rolling_fft) != 0; }

bool ProjectionPool::has_rolling_tensor_adapter() const noexcept { return impl_->long_adapters(rolling_tensor) != 0; }

void ProjectionPool::retire_rolling_tensor(const std::array<std::uint8_t, 16>& uuid) {
    impl_->retire_long(rolling_tensor, uuid);
}

void ProjectionPool::retire_rolling_diffuse(const std::array<std::uint8_t, 16>& uuid) {
    impl_->retire_long(rolling_diffuse, uuid);
}

bool ProjectionPool::project(std::span<Sample> apertures, std::string& route_device, std::string& error,
                             std::vector<ProjectionAssignment>& assignments, unsigned coordinators, unsigned fft_bins) {
    assignments.clear();
    route_device.clear();
    error.clear();
    if (!coordinators || (fft_bins != rows && fft_bins != mfsk_bins) || apertures.empty() || apertures.size() % fft_bins != 0) {
        error = "Matrix Vulkan projection needs a coordinator and whole 1024-bin or 256-bin apertures";
        return false;
    }
    auto& state = *impl_;
    state.enumerate(error);
    // Resource pressure can prevent opening the first context. A later
    // caller may retry after its backoff, using the same physical list.
    if (!state.active && state.next_candidate == state.candidates.size()) state.next_candidate = 0;
    const auto row_count = apertures.size() / fft_bins;
    const auto capacity = rows * batch_capacity / fft_bins;
    const auto batches = (row_count - 1) / capacity + 1;
    const auto max_width = static_cast<unsigned>(std::min<std::size_t>({state.limit, coordinators, batches}));
    auto& shape = state.compare_shape(row_count, fft_bins);
    state.prepare(state.desired_device_count(shape, max_width), error);
    if (!state.active || !max_width) {
        if (error.empty()) error = "No usable Matrix Vulkan projection adapter";
        return false;
    }
    error.clear();

    const auto route = state.choose_route(shape, max_width, (1u << state.active) - 1);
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
        const auto measured = fft_bins == mfsk_bins ? state.adapters[shards[i].adapter].mfsk_seconds_per_batch :
            state.adapters[shards[i].adapter].seconds_per_batch;
        if (measured > 0.) return measured;
        const auto first = fft_bins == mfsk_bins ? state.adapters[0].mfsk_seconds_per_batch : state.adapters[0].seconds_per_batch;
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
        const auto count = i + 1 == width ? apertures.size() : shard.batches * capacity * fft_bins;
        shard.apertures = apertures.first(count);
        apertures = apertures.subspan(count);
    }

    const auto start = execution::Clock::now();
    const auto execute = [&](unsigned i) {
        auto& shard = shards[i];
        const auto submitted = execution::Clock::now();
        try {
            shard.success = state.adapters[shard.adapter].device->project(shard.apertures, shard.device, shard.error, fft_bins);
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
        state.long_shapes = {};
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
        auto& seconds = fft_bins == mfsk_bins ? adapter.mfsk_seconds_per_batch : adapter.seconds_per_batch;
        seconds = update(seconds, shard.seconds / shard.batches);
        assignments.push_back({adapter.uuid, adapter.name, shard.apertures.size() / fft_bins, shard.seconds,
                               adapter.pci_address});
    }
    route_device = width == 1 ? std::move(shards[0].device) : std::to_string(width) + " Vulkan projection adapters";
    return true;
}

bool ProjectionPool::project_long(std::span<const Sample> input, std::span<std::uint32_t> increments,
                                  bool tensor, std::string& route_device, std::string& error,
                                  std::vector<ProjectionAssignment>& assignments, unsigned coordinators,
                                  bool* requires_reference, const LongDiffuseDevicePlan* diffuse) {
    assignments.clear();
    route_device.clear();
    error.clear();
    if (requires_reference) *requires_reference = false;
    const auto cells = diffuse ? diffuse->checkpoint_cells : checkpoint_cells;
    if (cells != checkpoint_cells && cells != wide_eme_coarse_checkpoint_cells) {
        error = "Matrix Vulkan long projection has unsupported checkpoint geometry";
        return false;
    }
    const auto checkpoint = cells * cell_samples;
    const auto count = input.size() / checkpoint;
    if ((tensor && diffuse) || !coordinators || !count || input.size() % checkpoint != 0 ||
        count > batch_checkpoints || increments.size() != count * rows) {
        error = "Matrix Vulkan long projection requires a coordinator and complete checkpoints";
        return false;
    }
    auto& state = *impl_;
    state.enumerate(error);
    constexpr unsigned minimum_shard_checkpoints = 4;
    const auto max_width = std::min({state.limit, coordinators,
        std::max(1u, static_cast<unsigned>(count) / minimum_shard_checkpoints)});
    const auto strategy = diffuse ? rolling_diffuse : tensor ? rolling_tensor : rolling_fft;
    auto& shape = state.long_shapes[strategy][count - 1];
    auto eligible = state.long_adapters(strategy);
    const auto eligible_count = static_cast<unsigned>(std::popcount(eligible));
    if (max_width && !eligible) {
        // Keep each arithmetic route independent. Continue discovery across
        // adapters when an already prepared one cannot supply this route.
        while (!eligible && state.active < state.limit && state.next_candidate < state.candidates.size()) {
            state.prepare(state.active + 1, error);
            eligible = state.long_adapters(strategy);
        }
    } else if (eligible_count < max_width && state.active < state.limit && state.next_candidate < state.candidates.size() &&
               shape.samples >= 4 * eligible_count) {
        // An open adapter can be incompatible with this route or retired for
        // it after a failure. Give a remaining adapter the chance to fill it.
        state.prepare(state.active + 1, error);
        eligible = state.long_adapters(strategy);
    }
    if (!eligible || !max_width) {
        if (error.empty()) error = std::string("No usable ") + long_route_names[strategy] + " adapter";
        return false;
    }
    error.clear();

    const auto route = state.choose_route(shape, max_width, eligible);
    struct Shard {
        unsigned adapter = 0, checkpoints = 0;
        std::span<const Sample> input;
        std::span<std::uint32_t> increments;
        std::string device, error;
        double seconds = 0.;
        bool success = false, needs_reference = false;
    };
    std::array<Shard, Impl::max_devices> shards{};
    unsigned width = 0;
    for (unsigned i = 0; i < state.active; ++i)
        if (route & (1u << i)) shards[width++].adapter = i;
    const auto work = std::span(shards).first(width);
    const auto minimum = width == 1 ? static_cast<unsigned>(count) : minimum_shard_checkpoints;
    for (auto& shard : work) shard.checkpoints = minimum;
    const auto rate = [&](const Shard& shard) {
        const auto recent = state.adapters[shard.adapter].long_seconds_per_checkpoint[strategy];
        if (recent > 0.) return recent;
        const auto first = state.adapters[work.front().adapter].long_seconds_per_checkpoint[strategy];
        return first > 0. ? first : 1.;
    };
    for (auto remaining = count - width * minimum; remaining; --remaining) {
        const auto completion = [&](const Shard& shard) { return (shard.checkpoints + 1) * rate(shard); };
        ++std::ranges::min_element(work, {}, completion)->checkpoints;
    }
    for (auto& shard : work) {
        const auto samples = shard.checkpoints * checkpoint;
        const auto deltas = shard.checkpoints * rows;
        shard.input = input.first(samples);
        shard.increments = increments.first(deltas);
        input = input.subspan(samples);
        increments = increments.subspan(deltas);
    }

    const auto started = execution::Clock::now();
    const auto execute = [&](unsigned index) {
        auto& shard = shards[index];
        const auto submitted = execution::Clock::now();
        try {
            shard.success = state.adapters[shard.adapter].device->project_long(
                shard.input, shard.increments, tensor, shard.device, shard.error, &shard.needs_reference, diffuse);
        } catch (const std::exception& failure) {
            shard.error = failure.what();
        } catch (...) {
            shard.error = "Matrix Vulkan long projection shard failed with an unknown backend error";
        }
        shard.seconds = std::chrono::duration<double>(execution::Clock::now() - submitted).count();
    };
    try {
        std::array<execution::Task, Impl::max_devices - 1> helpers;
        for (unsigned i = 1; i < width; ++i) helpers[i - 1] = execution::Task([&, i] { execute(i); });
        execute(0);
        for (unsigned i = 1; i < width; ++i) helpers[i - 1].join();
    } catch (const std::exception& failure) {
        error = failure.what();
        return false;
    } catch (...) {
        error = "Matrix Vulkan long projection could not coordinate its adapters";
        return false;
    }
    if (!std::ranges::all_of(work, &Shard::success)) {
        const bool device_failure = std::ranges::any_of(work, [](const auto& shard) {
            return !shard.success && !shard.needs_reference;
        });
        for (auto& shard : work) {
            if (shard.success || (device_failure && shard.needs_reference)) continue;
            if (device_failure) state.adapters[shard.adapter].long_failed[strategy] = true;
            if (error.empty()) error = std::move(shard.error);
        }
        if (device_failure) state.long_shapes[strategy] = {};
        if (requires_reference) *requires_reference = !device_failure;
        return false;
    }
    const auto update = [](double previous, double sample) {
        return previous > 0. ? .75 * previous + .25 * sample : sample;
    };
    auto& measurement = shape.routes[route];
    measurement.seconds = update(measurement.seconds,
        std::chrono::duration<double>(execution::Clock::now() - started).count());
    measurement.last_sample = ++shape.samples;
    for (const auto& shard : work) {
        auto& adapter = state.adapters[shard.adapter];
        auto& recent = adapter.long_seconds_per_checkpoint[strategy];
        recent = update(recent, shard.seconds / shard.checkpoints);
        assignments.push_back({adapter.uuid, adapter.name, shard.checkpoints * cells, shard.seconds,
                               adapter.pci_address});
    }
    route_device = width == 1 ? std::move(shards[0].device) :
        std::to_string(width) + " " + long_route_names[strategy] + " adapters";
    return true;
}

} // namespace datapump::matrix::detail

#else

namespace datapump::matrix::detail {

struct ProjectionDevice::Impl {};

ProjectionDevice::ProjectionDevice(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
ProjectionDevice::~ProjectionDevice() = default;

std::optional<std::array<std::uint8_t, 16>> ProjectionDevice::device_uuid() const { return {}; }
bool ProjectionDevice::supports_long_tensor() const noexcept { return false; }
bool ProjectionDevice::supports_long_diffuse() const noexcept { return false; }

bool ProjectionDevice::project(std::span<Sample> apertures, std::string& route_device, std::string& error,
                               unsigned fft_bins) {
    (void)apertures;
    (void)fft_bins;
    route_device.clear();
    error = "Matrix Vulkan projection is unavailable in this CPU-only build";
    return false;
}

bool ProjectionDevice::project_long(std::span<const Sample>, std::span<std::uint32_t>, bool,
                                    std::string& route_device, std::string& error, bool* requires_reference,
                                    const LongDiffuseDevicePlan*) {
    route_device.clear();
    if (requires_reference) *requires_reference = false;
    error = "Matrix Vulkan long projection is unavailable in this CPU-only build";
    return false;
}

std::shared_ptr<ProjectionDevice> make_projection_device(std::string& error, std::optional<unsigned>) {
    error = "Matrix Vulkan projection is unavailable in this CPU-only build";
    return {};
}

struct ProjectionPool::Impl {};

ProjectionPool::ProjectionPool(unsigned, unsigned) {}
ProjectionPool::~ProjectionPool() = default;
bool ProjectionPool::ready() const noexcept { return false; }
bool ProjectionPool::has_rolling_fft_adapter() const noexcept { return false; }
bool ProjectionPool::has_rolling_tensor_adapter() const noexcept { return false; }
void ProjectionPool::retire_rolling_tensor(const std::array<std::uint8_t, 16>&) {}
void ProjectionPool::retire_rolling_diffuse(const std::array<std::uint8_t, 16>&) {}

bool ProjectionPool::project(std::span<Sample>, std::string& route_device, std::string& error,
                             std::vector<ProjectionAssignment>& assignments, unsigned, unsigned) {
    assignments.clear();
    route_device.clear();
    error = "Matrix Vulkan projection is unavailable in this CPU-only build";
    return false;
}

bool ProjectionPool::project_long(std::span<const Sample>, std::span<std::uint32_t>, bool,
                                  std::string& route_device, std::string& error,
                                  std::vector<ProjectionAssignment>& assignments, unsigned,
                                  bool* requires_reference, const LongDiffuseDevicePlan*) {
    assignments.clear();
    route_device.clear();
    if (requires_reference) *requires_reference = false;
    error = "Matrix Vulkan long projection is unavailable in this CPU-only build";
    return false;
}

} // namespace datapump::matrix::detail

#endif
