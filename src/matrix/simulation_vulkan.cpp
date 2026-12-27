#include "simulation_vulkan.hpp"

#if defined(DATAPUMP_MATRIX_VULKAN)
#include "scoring.hpp"
#include "simulation_vulkan_shader.hpp"
#include "tone_transition.hpp"
#include "vulkan_core.hpp"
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
namespace vk = datapump::gpu::vulkan;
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
    auto device = std::make_shared<vk::Shared>(vk::DeviceOptions{
        .device_index = adapter.index, .workspace_bytes = static_cast<std::size_t>(budget)}, false);
    if (device->total.device_uuid != adapter.uuid)
        throw vk::VulkanBackendUnavailable("Vulkan simulation adapter identity changed during setup");
    if (device->host_scoring)
        throw vk::VulkanBackendUnavailable("Matrix Vulkan simulation requires FP64 coordinates");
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
    double transition_limit;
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
// Match the std430 Models layout. The optional carrier records follow
// the full block array, including on a short final submission.
static_assert(maximum_blocks == 256 && ray_count == 4);
constexpr auto carrier_offset = ray_count * sizeof(Ray) + maximum_blocks * sizeof(SimulationVulkanBlock);
static_assert(sizeof(Push) == 88 && offsetof(Push, count) == 48 && offsetof(Push, static_direct) == 72);
static_assert(sizeof(WidePush) == 112 && offsetof(WidePush, source_extent) == 88);
static_assert(sizeof(RestartPush<Push>) == 104 && offsetof(RestartPush<Push>, source_phase_first) == 88);
static_assert(sizeof(RestartPush<WidePush>) == 128 && offsetof(RestartPush<WidePush>, source_phase_first) == 112);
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
    result.insert(result.end(), source.tones.begin(), source.tones.end());
    return result;
}

double rolling_transition_limit(const SimulationVulkanSource& source, double rate) {
    if (!source.rolling_glides) return 0.;
    const double scale = rate / 8000.;
    double limit = 0.;
    for (std::size_t i = 1; i < source.tones.size(); ++i) {
        const auto before = source.tones[i - 1], after = source.tones[i];
        if (before == simulation_muted_tone || after == simulation_muted_tone) continue;
        const int a = int(before & 511u), b = int(after & 511u);
        const double edge = std::max(std::abs(a + first_bin), std::abs(b + first_bin)) * scale;
        const double step = std::abs(a - b) * scale;
        const double half = frequency_half(step, edge, double(source.tone_samples) / scale);
        double width = 2. * half * scale;
        const int quarters = shortest_turn(int((after >> 9) & 3u) - int((before >> 9) & 3u));
        if (quarters) {
            const double midpoint = (.5 * (a + b) + first_bin) * rate / cell_samples;
            const double guard = 1400. - (quarters > 0 ? midpoint : -midpoint);
            const double rotation = (std::abs(quarters) == 1 ? 1.5 : 2.) * rate / guard;
            width = half == mfsk_transition_samples ? rotation : std::max(rotation, width);
        }
        limit = std::max(limit, .5 * width);
    }
    return limit;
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

const vk::Spirv& data_shader_binary(bool wide_source, bool source_outages, bool restart_phase, bool carrier,
                                   bool smooth_tones, bool rolling_glides) {
    if (carrier || smooth_tones || rolling_glides) {
        // Compile each source combination once, with the beacon evaluated
        // before delayed-path and oscillator effects.
        static std::mutex mutex;
        static std::map<unsigned,vk::Spirv> binaries;
        const unsigned mode=unsigned(wide_source)+2*unsigned(source_outages)+4*unsigned(restart_phase)+
            8*unsigned(carrier)+16*unsigned(smooth_tones)+32*unsigned(rolling_glides);
        std::lock_guard lock(mutex);
        if (auto it=binaries.find(mode);it!=binaries.end()) return it->second;
        std::string defines="#version 450\n";
        if(carrier)defines+="#define MATRIX_SOURCE_CARRIER\n";
        if(rolling_glides)defines+="#define MATRIX_ROLLING_GLIDES\n";
        if(smooth_tones) {
            defines+="#define MATRIX_SMOOTH_TONES\n#define MATRIX_TRANSITION_SAMPLES "+
                std::to_string(mfsk_transition_samples)+"\n#define MATRIX_MAX_TRANSITION_SAMPLES "+
                std::to_string(mfsk_max_transition_samples)+"\n#define MATRIX_EDGE_SAMPLES "+
                std::to_string(mfsk_edge_samples)+"\n";
            defines+="#define MATRIX_GLIDE_LONG_SAMPLES "+
                    std::to_string(mfsk_glide::long_samples)+"\n#define MATRIX_GLIDE_MEDIUM_SAMPLES "+
                    std::to_string(mfsk_glide::medium_samples)+"\n#define MATRIX_GLIDE_LARGE_STEP "+
                    std::to_string(mfsk_glide::large_step)+"\n#define MATRIX_GLIDE_EDGE_STEP "+
                    std::to_string(mfsk_glide::edge_step)+"\n#define MATRIX_GLIDE_MEDIUM_STEP "+
                    std::to_string(mfsk_glide::medium_step)+"\n#define MATRIX_GLIDE_EDGE_BIN "+
                    std::to_string(mfsk_glide::edge_bin)+"\n";
        }
        if(wide_source)defines+="#define MATRIX_WIDE_SOURCE\n";
        if(source_outages)defines+="#define MATRIX_SOURCE_OUTAGES\n";
        if(restart_phase)defines+="#define MATRIX_SOURCE_RESTART_PHASE\n";
        return binaries.emplace(mode,compile_vulkan_shader(defines+
            std::string(simulation_vulkan_shader.substr(simulation_vulkan_shader.find('\n')+1)))).first->second;
    }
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
    std::optional<CarrierWaveform> carrier;
    std::optional<CarrierGeometry> carrier_geometry;
    std::uint64_t carrier_first = 0;
    std::vector<std::pair<std::uint64_t,std::uint64_t>> carrier_quiet;
    std::vector<std::uint32_t> carrier_staging;
    const SimulationVulkanChannel channel;
    const std::uint64_t extent, tone_samples;
    const bool wide_source, restart_phase;
    const double transition_limit;
    SimulationAdapterWork::Memory memory;

    Impl(const MatrixVulkanAdapter& adapter, const SimulationVulkanSource& source,
         const SimulationVulkanChannel& settings, bool source_outages)
        : shared(renderer_device(adapter)), context(shared, vk::DescriptorPoolShape{2, 12}), channel(settings),
          extent(source.extent), tone_samples(source.tone_samples),
          wide_source(extent > UINT32_MAX - fractional_support_samples), restart_phase(source.restart_phase),
          transition_limit(rolling_transition_limit(source, settings.iq_rate)) {
        if (!context.try_admit(workspace))
            throw vk::MappedMemoryPressure("Matrix Vulkan simulation workspace is busy");
        const auto push_bytes = wide_source
            ? (restart_phase ? sizeof(RestartPush<WidePush>) : sizeof(WidePush))
            : (restart_phase ? sizeof(RestartPush<Push>) : sizeof(Push));
        if (source.carrier) {
            carrier.emplace(*source.carrier);
            carrier_geometry=carrier->renderer_geometry();
            if (!carrier_geometry) throw Error("Matrix Vulkan carrier requires a continuous non-hopping source");
            carrier_first=source.carrier_first_sample;
            carrier_quiet.assign(source.carrier_quiet.begin(),source.carrier_quiet.end());
            carrier_staging.reserve(20+20*simulation_vulkan_maximum_carrier_records+4*carrier_quiet.size());
        }
        pipeline = std::make_unique<vk::Pipeline>(context,
            data_shader_binary(wide_source, source_outages, restart_phase, bool(carrier), source.smooth_tones,
                               source.rolling_glides),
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
        models = mapped_buffer(carrier_offset + carrier_staging.capacity() * sizeof(std::uint32_t));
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

        if (carrier && !quiet) {
            // The declared clock is monotone. Stage metadata covering both
            // rays' emission times with a record halo at either boundary.
            double first=std::numeric_limits<double>::infinity(),after=-first;
            for(std::size_t b=0;b<batch.blocks.size();++b) {
                if(batch.blocks[b].source_finished)continue;
                const auto& c=batch.blocks[b].clock;
                const double n=double(std::min<std::size_t>(simulation_vulkan_block_samples,
                    count-b*simulation_vulkan_block_samples)-1);
                const double origin=double(batch.first_sample+b*simulation_vulkan_block_samples)-channel.arrival;
                first=std::min(first,origin+c[0]-channel.delay_samples);
                after=std::max(after,origin+n+c[0]+n*(c[1]+n*(c[2]+n*c[3])));
            }
            const auto& g=*carrier_geometry;
            const auto record_at=[&](double coordinate) {
                const auto seconds=std::clamp((coordinate-double(carrier_first))/g.rate,0.,g.duration);
                return static_cast<std::uint64_t>(std::floor(seconds/.4));
            };
            const auto first_record=record_at(first)>0 ? record_at(first)-1 : 0;
            const auto last_record=record_at(after)+1;
            const auto records=last_record-first_record+1;
            if(records>simulation_vulkan_maximum_carrier_records)
                throw Error("Matrix Vulkan carrier exceeded its bounded metadata window");
            carrier_staging.clear();
            const auto real=[&](double v) { carrier_staging.push_back(std::bit_cast<std::uint32_t>(float(v))); };
            const auto wide=[&](double v) {
                const auto bits=std::bit_cast<std::uint64_t>(v);
                carrier_staging.push_back(std::uint32_t(bits));
                carrier_staging.push_back(std::uint32_t(bits>>32));
            };
            wide(double(carrier_first));wide(g.rate);wide(g.duration);
            for(auto frequency:g.frequencies)wide(frequency);
            for(auto amplitude:g.amplitudes)real(amplitude);
            carrier_staging.push_back(std::uint32_t(records));
            wide(double(first_record));
            carrier_staging.push_back(std::uint32_t(carrier_quiet.size()));carrier_staging.push_back(0);
            for(auto index=first_record;index<=last_record;++index) {
                const auto record=carrier->renderer_record(index);
                real(record.scale);real(0);
                for(auto point:record.symbols) { real(point.real());real(point.imag()); }
            }
            for(const auto& interval:carrier_quiet) {wide(double(interval.first));wide(double(interval.second));}
            const auto bytes=carrier_staging.size()*sizeof(std::uint32_t);
            std::memcpy(static_cast<std::byte*>(models->mapped) + carrier_offset, carrier_staging.data(), bytes);
            stages.mapped_input_bytes+=bytes;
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
            .transition_limit = transition_limit,
            .count = static_cast<std::uint32_t>(count),
            .source_extent = wide_source ? 0 : static_cast<std::uint32_t>(extent),
            .tone_samples = wide_source ? 0 : static_cast<std::uint32_t>(tone_samples),
            .phase_enabled = !batch.phase.empty(), .noise_scale = static_cast<float>(std::sqrt(channel.noise_variance)),
            .model = channel.model, .static_direct = Sample(channel.static_direct), .static_delayed = Sample(channel.static_delayed)};
        const auto& local = context.local;
        const auto dispatches_before = local.vulkan_dispatches;
        const auto submissions_before = local.synchronizations;
        const auto timed_before = local.vulkan_timed_submissions;
        const auto fence_before = local.wall_seconds;
        const auto command_before = local.vulkan_device_command_seconds;
        context.run(stop, [&](vk::Receipt& receipt) {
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
            if (status & 8u)
                throw Error("Matrix Vulkan simulation accessed an unstaged carrier record");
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
std::size_t SimulationVulkanDevice::host_staging_bytes() const {
    return impl_->carrier_staging.capacity()*sizeof(std::uint32_t) +
        impl_->carrier_quiet.capacity()*sizeof(std::pair<std::uint64_t,std::uint64_t>);
}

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
            (source.rolling_glides && !source.smooth_tones) ||
            source.extent % source.tone_samples || source.tones.size() != source.extent / source.tone_samples ||
            source.tones.size() > (1u << 20) || source.phases.size() != cell_samples ||
            source.response.size() != grid_positions || std::ranges::any_of(source.tones, [&](auto tone) {
                if (tone == simulation_muted_tone) {
                    source_outages = true;
                    return false;
                }
                if (tone & simulation_outage_flag) {
                    if (!source.smooth_tones) return true;
                    source_outages = true;
                    tone &= ~simulation_outage_flag;
                }
                return (tone & 511u) >= grid_positions || (tone >> 9) > 3;
            }))
            throw Error("Matrix Vulkan simulation source exceeds its bounded geometry");
        if (source.carrier) {
            const auto geometry=source.carrier->renderer_geometry();
            if(!geometry || geometry->rate<3200 || source.carrier_first_sample>source.extent ||
                source.carrier_quiet.size()>simulation_vulkan_maximum_carrier_quiet)
                throw Error("Matrix Vulkan carrier exceeds its source geometry");
            std::uint64_t previous=0;
            for(const auto& interval:source.carrier_quiet) {
                if(interval.first<previous || interval.second<interval.first || interval.second>source.extent)
                    throw Error("Matrix Vulkan carrier quiet intervals are invalid");
                previous=interval.second;
            }
        }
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
std::size_t SimulationVulkanDevice::host_staging_bytes() const { return 0; }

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
