#include "simulation_vulkan.hpp"

#if defined(DATAPUMP_MATRIX_VULKAN)
#include "scoring.hpp"
#include "simulation_vulkan_shader.hpp"
#include "triad_vulkan_core.hpp"
#include "vulkan_shader.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstring>
#include <limits>
#include <map>
#include <mutex>

namespace datapump::matrix::detail {
namespace {
namespace triad = datapump::triad::v3;
namespace vk = triad::receiver_detail::vulkan;
using Clock = std::chrono::steady_clock;

double elapsed(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

constexpr auto workspace = 48u * vk::mib;
constexpr std::size_t sample_group = 128;
constexpr std::size_t entropy_bytes_per_sample = 16;
constexpr std::size_t ray_count = 4;
constexpr std::size_t output_header_bytes = sizeof(Sample);
constexpr std::size_t maximum_blocks = simulation_vulkan_maximum_samples / simulation_vulkan_block_samples;

std::shared_ptr<vk::Shared> renderer_device(const MatrixVulkanAdapter& adapter) {
    static std::mutex mutex;
    static std::map<std::array<std::uint8_t, 16>, std::weak_ptr<vk::Shared>> devices;
    std::lock_guard lock(mutex);
    std::erase_if(devices, [](const auto& entry) { return entry.second.expired(); });
    if (const auto found = devices.find(adapter.uuid); found != devices.end()) {
        if (auto active = found->second.lock()) return active;
    }
    // Render buffers coexist with receive search and can use either mapped
    // heap. Keep most device-local memory available to the receiver.
    const auto budget = std::clamp<std::uint64_t>(adapter.local_bytes / 8, workspace, SIZE_MAX);
    auto device = std::make_shared<vk::Shared>(triad::VulkanReceiverOptions{
        .device_index = adapter.index, .workspace_bytes = static_cast<std::size_t>(budget),
        .coarse_precision = triad::VulkanCoarsePrecision::fp32}, false);
    if (device->total.device_uuid != adapter.uuid)
        throw triad::VulkanBackendUnavailable("Vulkan simulation adapter identity changed during setup");
    if (device->host_scoring)
        throw triad::VulkanBackendUnavailable("Matrix Vulkan simulation requires FP64 coordinates");
    devices.insert_or_assign(adapter.uuid, device);
    return device;
}

// Keep the host data layout aligned with the shader's std430 inputs.
struct Ray {
    double first = 0, rate = 0, origin = 0;
    std::array<float, 4> covariance{};
    std::uint32_t offset = 0, count = 0;
};
struct Push {
    double first_sample, arrival, delay, support_end, inverse_rate;
    std::uint32_t count, source_extent, tone_samples, phase_enabled;
    float noise_scale;
    std::uint32_t model;
    Sample static_direct, static_delayed;
};
struct WidePush {
    Push normal;
    double source_extent, tone_samples, inverse_tone_samples;
};
template <class SourcePush>
struct RestartPush {
    SourcePush source;
    double source_phase_first;
    std::uint32_t source_phase_count;
    std::uint32_t padding = 0;
};
static_assert(sizeof(Ray) == 48 && offsetof(Ray, covariance) == 24 && offsetof(Ray, offset) == 40);
static_assert(sizeof(SimulationVulkanBlock) == 72 && offsetof(SimulationVulkanBlock, source_finished) == 64);
static_assert(sizeof(Push) == 80 && offsetof(Push, count) == 40 && offsetof(Push, static_direct) == 64);
static_assert(sizeof(WidePush) == 104 && offsetof(WidePush, source_extent) == 80);
static_assert(sizeof(RestartPush<Push>) == 96 && offsetof(RestartPush<Push>, source_phase_first) == 80);
static_assert(sizeof(RestartPush<WidePush>) == 120 && offsetof(RestartPush<WidePush>, source_phase_first) == 104);
static_assert(sizeof(SimulationSourcePhase) == 3 * sizeof(double));
static_assert(sizeof(Sample) == 8);
static_assert(cell_samples == 512 && grid_positions == 352 && first_bin == -176 &&
              interpolation_phases == 256 && interpolation_taps == 48 && interpolation_left == 23 &&
              fractional_support_samples == 24 && simulation_vulkan_block_samples == 4096);
static_assert(SimulationVulkanChannel::flat == 0 && SimulationVulkanChannel::diffuse_static == 1 &&
              SimulationVulkanChannel::diffuse == 2);

std::vector<std::uint32_t> pack_source(const SimulationVulkanSource& source) {
    std::vector<std::uint32_t> result;
    result.reserve(2 * source.phases.size() + 2 * source.response.size() * interpolation_phases +
                   interpolation_taps * interpolation_phases + source.tones.size());
    const auto real = [&](double value) { result.push_back(std::bit_cast<std::uint32_t>(static_cast<float>(value))); };
    const auto iq = [&](std::complex<double> value) { real(value.real()); real(value.imag()); };
    for (auto phase : source.phases) iq(phase);
    for (const auto& row : source.response)
        for (auto response : row) iq(response);
    for (const auto& row : interpolation_table())
        for (auto weight : row) real(weight);
    for (auto tone : source.tones) {
        if (source.pair_offset_bins && tone != simulation_muted_tone)
            tone |= source.pair_offset_bins << 11;
        result.push_back(tone);
    }
    return result;
}

const vk::Spirv& shader_binary() {
    static const auto binary = compile_vulkan_shader(simulation_vulkan_shader);
    return binary;
}

const vk::Spirv& wide_shader_binary() {
    static const auto binary = compile_vulkan_shader("#version 450\n#define MATRIX_WIDE_SOURCE\n" +
        std::string(simulation_vulkan_shader.substr(simulation_vulkan_shader.find('\n') + 1)));
    return binary;
}

const vk::Spirv& data_shader_binary(bool wide_source, bool source_outages, bool restart_phase) {
    if (!source_outages && !restart_phase) return wide_source ? wide_shader_binary() : shader_binary();
    const auto compile = [](bool wide, bool restart) {
        std::string defines = wide ? "#define MATRIX_WIDE_SOURCE\n" : "";
        if (restart) defines += "#define MATRIX_SOURCE_RESTART_PHASE\n";
        return compile_vulkan_shader("#version 450\n#define MATRIX_SOURCE_OUTAGES\n" + defines +
            std::string(simulation_vulkan_shader.substr(simulation_vulkan_shader.find('\n') + 1)));
    };
    if (restart_phase) {
        if (wide_source) {
            static const auto wide = compile(true, true);
            return wide;
        }
        static const auto normal = compile(false, true);
        return normal;
    }
    if (wide_source) {
        static const auto wide = compile(true, false);
        return wide;
    }
    static const auto normal = compile(false, false);
    return normal;
}

const vk::Spirv& noise_shader_binary() {
    static const auto binary = compile_vulkan_shader("#version 450\n#define MATRIX_NOISE_ONLY\n" +
        std::string(simulation_vulkan_shader.substr(simulation_vulkan_shader.find('\n') + 1)));
    return binary;
}
} // namespace

struct SimulationVulkanDevice::Impl {
    std::shared_ptr<vk::Shared> shared;
    vk::Context context;
    std::unique_ptr<vk::Pipeline> pipeline, quiet_pipeline;
    std::unique_ptr<vk::Buffer> entropy, models, phase, constants, knots, output;
    const SimulationVulkanChannel channel;
    const std::uint64_t extent, tone_samples;
    const bool wide_source, restart_phase;
    SimulationAdapterWork::Memory memory;

    Impl(const MatrixVulkanAdapter& adapter, const SimulationVulkanSource& source,
         const SimulationVulkanChannel& settings, bool source_outages)
        : shared(renderer_device(adapter)), context(shared, vk::DescriptorPoolShape{2, 12}), channel(settings),
          extent(source.extent), tone_samples(source.tone_samples),
          wide_source(extent > UINT32_MAX - fractional_support_samples), restart_phase(source.restart_phase) {
        if (!context.try_admit(workspace))
            throw vk::MappedMemoryPressure("Matrix Vulkan simulation workspace is busy");
        const auto push_bytes = wide_source
            ? (restart_phase ? sizeof(RestartPush<WidePush>) : sizeof(WidePush))
            : (restart_phase ? sizeof(RestartPush<Push>) : sizeof(Push));
        pipeline = std::make_unique<vk::Pipeline>(context, data_shader_binary(wide_source, source_outages, restart_phase),
                                                  6, push_bytes);
        quiet_pipeline = std::make_unique<vk::Pipeline>(context, noise_shader_binary(), 6, sizeof(Push));
        auto source_data = pack_source(source);
        const auto record_rejections = [](auto& receipt, const vk::MappedMemoryRejections& rejections) {
            receipt.type_mask |= rejections.type_mask;
            receipt.heap_mask |= rejections.heap_mask;
            receipt.device_local_type_mask |= rejections.device_local_type_mask;
            receipt.result_mask |= rejections.result_mask;
        };
        const auto mapped_buffer = [&](std::size_t bytes, bool host_reads = false) {
            auto buffer = std::make_unique<vk::Buffer>(context, bytes, host_reads, vk::MappedAllocation::retry_compatible);
            memory.buffer_bytes += buffer->charged;
            const auto device_local = (buffer->memory_type_flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) != 0;
            if (device_local) memory.device_local_bytes += buffer->charged;
            memory.mapped_type_mask |= std::uint32_t{1} << buffer->memory_type_index;
            memory.mapped_heap_mask |= std::uint32_t{1} << buffer->memory_heap_index;
            memory.allocation_retries += buffer->allocation_rejected.count;
            memory.mapping_retries += buffer->mapping_rejected.count;
            if (buffer->allocation_rejected.count || buffer->mapping_rejected.count)
                ++(device_local ? memory.device_local_fallback_buffers : memory.host_fallback_buffers);
            record_rejections(memory.allocation_rejected, buffer->allocation_rejected);
            record_rejections(memory.mapping_rejected, buffer->mapping_rejected);
            return buffer;
        };
        entropy = mapped_buffer(simulation_vulkan_maximum_samples * entropy_bytes_per_sample);
        models = mapped_buffer(ray_count * sizeof(Ray) + maximum_blocks * sizeof(SimulationVulkanBlock));
        const auto diffusion_bytes = channel.phase_staging ? simulation_vulkan_maximum_samples * sizeof(double) : 0;
        const auto source_phase_bytes = restart_phase ?
            simulation_vulkan_maximum_source_phase_cells * sizeof(SimulationSourcePhase) : 0;
        // Restart shaders read transmitter coefficients after the current
        // batch's receiver diffusion in the existing phase binding.
        if (diffusion_bytes + source_phase_bytes) phase = mapped_buffer(diffusion_bytes + source_phase_bytes);
        constants = mapped_buffer(source_data.size() * sizeof(std::uint32_t));
        if (channel.model == SimulationVulkanChannel::diffuse)
            knots = mapped_buffer(ray_count * simulation_vulkan_maximum_ray_knots * sizeof(float));
        output = mapped_buffer(output_header_bytes + simulation_vulkan_maximum_samples * sizeof(Sample), true);
        std::memcpy(constants->mapped, source_data.data(), constants->bytes);
        // The shader does not read these bindings when their effects are off.
        const std::array buffers{entropy.get(), models.get(), phase ? phase.get() : constants.get(),
            constants.get(), knots ? knots.get() : constants.get(), output.get()};
        context.bind(*pipeline, buffers);
        context.bind(*quiet_pipeline, buffers);
    }

    void render(const SimulationVulkanBatch& batch, std::span<Sample> samples, std::stop_token stop,
                SimulationWork::VulkanStages& stages) {
        const auto count = samples.size();
        const auto expect_blocks = vk::ceil_div(count, simulation_vulkan_block_samples);
        constexpr auto exact_coordinate_limit = simulation_vulkan_coordinate_limit;
        if (!count || count > simulation_vulkan_maximum_samples || batch.blocks.size() != expect_blocks ||
            (!batch.phase.empty() && (!channel.phase_staging || batch.phase.size() != count)) ||
            batch.first_sample > exact_coordinate_limit - count ||
            batch.entropy.size() != count * entropy_bytes_per_sample)
            throw Error("Matrix Vulkan simulation batch exceeds its bounded geometry");
        if (batch.source_phase.size() > simulation_vulkan_maximum_source_phase_cells ||
            (!batch.source_phase.empty() && (!restart_phase ||
             batch.source_phase_first % cell_samples != 0 || batch.source_phase_first > exact_coordinate_limit)))
            throw Error("Matrix Vulkan simulation transmitter phase exceeds its bounded geometry");
        vk::cancelled(stop);

        const auto mapped_input_started = Clock::now();
        const auto quiet = std::ranges::all_of(batch.blocks, [](const auto& block) { return block.source_finished; });
        const auto active_rays = !quiet && channel.model == SimulationVulkanChannel::diffuse;
        std::array<Ray, ray_count> input_rays{};
        std::uint32_t used_knots = 0;
        if (active_rays) {
            auto* device_knots = static_cast<float*>(knots->mapped);
            for (std::size_t i = 0; i < ray_count; ++i) {
                const auto& source = batch.rays[i];
                if (source.knots.size() < 4 || source.knots.size() > simulation_vulkan_maximum_ray_knots ||
                    !(std::isfinite(source.rate) && source.rate > 0 && std::isfinite(source.origin)) ||
                    !(source.covariance[0] > 0) || source.first <= -static_cast<std::int64_t>(exact_coordinate_limit) ||
                    source.first >= static_cast<std::int64_t>(exact_coordinate_limit))
                    throw Error("Matrix Vulkan simulation ray exceeds its bounded knot range");
                auto& model = input_rays[i];
                model.first = static_cast<double>(source.first);
                model.rate = source.rate;
                model.origin = source.origin;
                for (std::size_t k = 0; k < model.covariance.size(); ++k)
                    model.covariance[k] = static_cast<float>(source.covariance[k]);
                model.offset = used_knots;
                model.count = static_cast<std::uint32_t>(source.knots.size());
                std::ranges::transform(source.knots, device_knots + used_knots,
                    [](double value) { return static_cast<float>(value); });
                used_knots += model.count;
            }
        }

        stages.mapped_input_bytes += used_knots * sizeof(float) + batch.entropy.size_bytes();
        if (!quiet) {
            auto* model_bytes = static_cast<std::byte*>(models->mapped);
            std::memcpy(model_bytes, input_rays.data(), sizeof(input_rays));
            std::memcpy(model_bytes + sizeof(input_rays), batch.blocks.data(), batch.blocks.size_bytes());
            if (!batch.phase.empty()) std::memcpy(phase->mapped, batch.phase.data(), batch.phase.size_bytes());
            if (!batch.source_phase.empty())
                std::memcpy(static_cast<std::byte*>(phase->mapped) + batch.phase.size_bytes(),
                    batch.source_phase.data(), batch.source_phase.size_bytes());
            stages.mapped_input_bytes += sizeof(input_rays) + batch.blocks.size_bytes() + batch.phase.size_bytes() +
                batch.source_phase.size_bytes();
        }
        std::memcpy(entropy->mapped, batch.entropy.data(), batch.entropy.size_bytes());
        std::memset(output->mapped, 0, output_header_bytes);
        stages.mapped_input_seconds += elapsed(mapped_input_started);

        const Push push{.first_sample = static_cast<double>(batch.first_sample), .arrival = channel.arrival,
            .delay = channel.delay_samples, .support_end = channel.support_end, .inverse_rate = 1. / channel.iq_rate,
            .count = static_cast<std::uint32_t>(count),
            .source_extent = wide_source ? 0 : static_cast<std::uint32_t>(extent),
            .tone_samples = wide_source ? 0 : static_cast<std::uint32_t>(tone_samples),
            .phase_enabled = !batch.phase.empty(), .noise_scale = static_cast<float>(std::sqrt(channel.noise_variance)),
            .model = channel.model,
            .static_direct = Sample(channel.static_direct), .static_delayed = Sample(channel.static_delayed)};
        const auto& local = context.local;
        const auto dispatches_before = local.vulkan_dispatches;
        const auto submissions_before = local.synchronizations;
        const auto timed_before = local.vulkan_timed_submissions;
        const auto fence_before = local.wall_seconds;
        const auto command_before = local.vulkan_device_command_seconds;
        context.run(stop, [&](triad::receiver_detail::BulkReceipt& receipt) {
            const auto groups = vk::ceil_div(count, sample_group);
            if (quiet) context.dispatch(*quiet_pipeline, push, groups, receipt);
            else if (wide_source) {
                const WidePush wide_push{push, double(extent), double(tone_samples), 1. / double(tone_samples)};
                if (restart_phase)
                    context.dispatch(*pipeline, RestartPush{wide_push, double(batch.source_phase_first),
                        static_cast<std::uint32_t>(batch.source_phase.size())}, groups, receipt);
                else context.dispatch(*pipeline, wide_push, groups, receipt);
            } else if (restart_phase)
                context.dispatch(*pipeline, RestartPush{push, double(batch.source_phase_first),
                    static_cast<std::uint32_t>(batch.source_phase.size())}, groups, receipt);
            else context.dispatch(*pipeline, push, groups, receipt);
        });
        stages.dispatches += local.vulkan_dispatches - dispatches_before;
        stages.submissions += local.synchronizations - submissions_before;
        stages.timed_submissions += local.vulkan_timed_submissions - timed_before;
        stages.submit_fence_seconds += local.wall_seconds - fence_before;
        stages.device_command_seconds += local.vulkan_device_command_seconds - command_before;

        const auto mapped_output_started = Clock::now();
        std::uint32_t status;
        std::memcpy(&status, output->mapped, sizeof(status));
        stages.mapped_output_bytes += sizeof(status);
        if (status) {
            stages.mapped_output_seconds += elapsed(mapped_output_started);
            if (status & 4u)
                throw Error("Matrix Vulkan simulation accessed an unstaged transmitter-phase cell");
            throw Error(status & 1u ? "Matrix Vulkan simulation accessed an unstaged fading knot" :
                                     "Matrix Vulkan simulation produced a nonfinite sample");
        }
        std::memcpy(samples.data(), static_cast<const std::byte*>(output->mapped) + output_header_bytes, samples.size_bytes());
        stages.mapped_output_bytes += samples.size_bytes();
        stages.mapped_output_seconds += elapsed(mapped_output_started);
    }
};

SimulationVulkanDevice::SimulationVulkanDevice(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
SimulationVulkanDevice::~SimulationVulkanDevice() = default;

std::optional<std::array<std::uint8_t, 16>> SimulationVulkanDevice::device_uuid() const {
    return impl_->shared->total.device_uuid;
}

SimulationAdapterWork::Memory SimulationVulkanDevice::memory() const { return impl_->memory; }

bool SimulationVulkanDevice::render(const SimulationVulkanBatch& batch, std::span<Sample> output,
                                    std::stop_token stop, std::string& error, SimulationWork::VulkanStages* stages) {
    error.clear();
    try {
        SimulationWork::VulkanStages ignored;
        impl_->render(batch, output, stop, stages ? *stages : ignored);
        return true;
    } catch (const std::exception& failure) {
        error = failure.what();
        return false;
    }
}

std::unique_ptr<SimulationVulkanDevice> make_simulation_vulkan_device(
    const MatrixVulkanAdapter& adapter, const SimulationVulkanSource& source, const SimulationVulkanChannel& channel,
    std::string& error, bool* workspace_busy) {
    error.clear();
    if (workspace_busy) *workspace_busy = false;
    try {
        if (std::endian::native != std::endian::little || !std::numeric_limits<float>::is_iec559)
            throw Error("Matrix Vulkan simulation native layout is unavailable");
        bool source_outages = false;
        if (!source.extent || source.extent > simulation_vulkan_maximum_source_samples || !source.tone_samples ||
            (source.pair_offset_bins && (source.pair_offset_bins >= grid_positions ||
                source.tone_samples < 2 * cell_samples || source.tone_samples % (2 * cell_samples))) ||
            source.extent % source.tone_samples || source.tones.size() != source.extent / source.tone_samples ||
            source.tones.size() > (1u << 20) || source.phases.size() != cell_samples ||
            source.response.size() != grid_positions || std::ranges::any_of(source.tones, [&](auto tone) {
                if (tone == simulation_muted_tone) {
                    source_outages = true;
                    return false;
                }
                return (tone & 511u) >= grid_positions ||
                    (tone & 511u) + source.pair_offset_bins >= grid_positions || (tone >> 9) > 3;
            }))
            throw Error("Matrix Vulkan simulation source exceeds its bounded geometry");
        if (!(std::isfinite(channel.iq_rate) && channel.iq_rate > 0 &&
              std::isfinite(channel.arrival) && std::isfinite(channel.delay_samples) && channel.delay_samples >= 0 &&
              channel.support_end >= 0 && channel.support_end <= double(simulation_vulkan_coordinate_limit) &&
              std::isfinite(channel.noise_variance) && channel.noise_variance >= 0 &&
              std::sqrt(channel.noise_variance) <= std::numeric_limits<float>::max() / 8.) ||
            (channel.model != SimulationVulkanChannel::flat && channel.model != SimulationVulkanChannel::diffuse_static &&
             channel.model != SimulationVulkanChannel::diffuse))
            throw Error("Matrix Vulkan simulation channel exceeds its operating range");
        return std::unique_ptr<SimulationVulkanDevice>(new SimulationVulkanDevice(
            std::make_unique<SimulationVulkanDevice::Impl>(adapter, source, channel, source_outages)));
    } catch (const vk::MappedMemoryPressure& failure) {
        if (workspace_busy) *workspace_busy = true;
        error = failure.what();
    } catch (const std::exception& failure) {
        error = failure.what();
    }
    return {};
}

} // namespace datapump::matrix::detail

#else

namespace datapump::matrix::detail {

struct SimulationVulkanDevice::Impl {};
SimulationVulkanDevice::~SimulationVulkanDevice() = default;
std::optional<std::array<std::uint8_t, 16>> SimulationVulkanDevice::device_uuid() const { return {}; }
SimulationAdapterWork::Memory SimulationVulkanDevice::memory() const { return {}; }

bool SimulationVulkanDevice::render(const SimulationVulkanBatch&, std::span<Sample>,
                                    std::stop_token, std::string& error, SimulationWork::VulkanStages*) {
    error = "Matrix Vulkan simulation was not compiled";
    return false;
}

std::unique_ptr<SimulationVulkanDevice> make_simulation_vulkan_device(
    const MatrixVulkanAdapter&, const SimulationVulkanSource&, const SimulationVulkanChannel&,
    std::string& error, bool* workspace_busy) {
    if (workspace_busy) *workspace_busy = false;
    error = "Matrix Vulkan simulation was not compiled";
    return {};
}

} // namespace datapump::matrix::detail
#endif
