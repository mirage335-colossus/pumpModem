#include "scoring.hpp"

#if defined(DATAPUMP_MATRIX_VULKAN)
#include "triad_vulkan_core.hpp"
#include "score_words_shader.hpp"

#include <glslang_c_interface.h>
#include <glslang/build_info.h>
#if __has_include(<glslang/Public/resource_limits_c.h>)
#include <glslang/Public/resource_limits_c.h>
#else
extern "C" const glslang_resource_t* glslang_default_resource();
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <new>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::matrix::detail {
namespace {
namespace vk = datapump::triad::v3::receiver_detail::vulkan;
namespace triad = datapump::triad::v3;

constexpr std::size_t workspace_limit = 64 * vk::mib;
constexpr std::size_t workspace_headroom = vk::mib;
constexpr std::size_t resident_map_shadow_limit = 16 * vk::mib;
constexpr std::size_t maximum_hypothesis_batch = 4096;
// Bound the amount of serial tone work resident in one dispatch as well as
// workspace. At the public maximum tone count this still admits 2048 groups;
// shorter schedules amortize command submission with batches up to 4096.
constexpr std::size_t maximum_tone_hypothesis_work = 4 * 1024 * 1024;
constexpr std::size_t words_per_hypothesis = words;

struct HypothesisDescriptor {
    std::uint32_t row_offset;
    std::uint32_t map_offset;
    std::int32_t shift;
    std::uint32_t row_stride;
};
static_assert(sizeof(HypothesisDescriptor) == 16);

struct CandidateSummary {
    float maximum;
    float mean;
    float deviation;
    std::uint32_t candidate_index;
    std::uint32_t candidate_count;
};
static_assert(sizeof(CandidateSummary) == 20);

struct PushConstants {
    std::uint32_t tone_count;
};
static_assert(sizeof(PushConstants) == 4);

vk::Spirv compile_shader(std::string_view source_view) {
    static const bool initialized = glslang_initialize_process() != 0;
    if (!initialized) throw triad::VulkanBackendUnavailable("Matrix Vulkan shader compiler initialization failed");
    const auto messages = static_cast<glslang_messages_t>(GLSLANG_MSG_SPV_RULES_BIT | GLSLANG_MSG_VULKAN_RULES_BIT);
    glslang_input_t input{};
    input.language = GLSLANG_SOURCE_GLSL;
    input.stage = GLSLANG_STAGE_COMPUTE;
    input.client = GLSLANG_CLIENT_VULKAN;
    input.client_version = GLSLANG_TARGET_VULKAN_1_2;
    input.target_language = GLSLANG_TARGET_SPV;
    input.target_language_version = GLSLANG_TARGET_SPV_1_5;
    const std::string source(source_view);
    input.code = source.c_str();
    input.default_version = 450;
    input.default_profile = GLSLANG_NO_PROFILE;
    input.messages = messages;
    input.resource = glslang_default_resource();
    std::unique_ptr<glslang_shader_t, decltype(&glslang_shader_delete)> shader(
        glslang_shader_create(&input), glslang_shader_delete);
    if (!shader) throw triad::VulkanBackendUnavailable("Matrix Vulkan shader object creation failed");
    if (!glslang_shader_preprocess(shader.get(), &input) || !glslang_shader_parse(shader.get(), &input))
        throw triad::VulkanBackendUnavailable(std::string("Matrix Vulkan shader compile failed: ") +
                                              glslang_shader_get_info_log(shader.get()));
    std::unique_ptr<glslang_program_t, decltype(&glslang_program_delete)> program(
        glslang_program_create(), glslang_program_delete);
    if (!program) throw triad::VulkanBackendUnavailable("Matrix Vulkan shader program creation failed");
    glslang_program_add_shader(program.get(), shader.get());
    if (!glslang_program_link(program.get(), messages))
        throw triad::VulkanBackendUnavailable(std::string("Matrix Vulkan shader link failed: ") +
                                              glslang_program_get_info_log(program.get()));
    glslang_program_SPIRV_generate(program.get(), GLSLANG_STAGE_COMPUTE);
    const auto count = glslang_program_SPIRV_get_size(program.get());
    if (!count || count > 1024 * 1024)
        throw triad::VulkanBackendUnavailable("Matrix Vulkan SPIR-V exceeds its bound");
    vk::Spirv binary(count);
    glslang_program_SPIRV_get(program.get(), binary.data());
    return binary;
}

std::optional<execution::PciAddress> physical_pci_address(VkPhysicalDevice physical) {
    try {
        std::uint32_t count = 0;
        if (vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, nullptr) != VK_SUCCESS || !count)
            return {};
        std::vector<VkExtensionProperties> extensions(count);
        if (vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, extensions.data()) != VK_SUCCESS)
            return {};
        if (!std::ranges::any_of(std::span(extensions).first(count), [](const auto& extension) {
                return std::string_view(extension.extensionName) == VK_EXT_PCI_BUS_INFO_EXTENSION_NAME;
            }))
            return {};
        VkPhysicalDevicePCIBusInfoPropertiesEXT pci{};
        pci.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PCI_BUS_INFO_PROPERTIES_EXT;
        VkPhysicalDeviceProperties2 properties{};
        properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        properties.pNext = &pci;
        vkGetPhysicalDeviceProperties2(physical, &properties);
        return execution::PciAddress{pci.pciDomain, pci.pciBus, pci.pciDevice, pci.pciFunction};
    } catch (const std::bad_alloc&) {
        // Optional diagnostic metadata must not prevent receiver work.
        return {};
    }
}

struct VulkanScorer final : DeviceScorer {
    std::shared_ptr<vk::Shared> shared;
    const std::optional<execution::PciAddress> physical_address;
    vk::Context context;
    vk::Pipeline pipeline;
    std::array<std::unique_ptr<vk::Buffer>, 4> buffers;
    // Compare against ordinary host memory: mapped Vulkan host-visible memory
    // may be write-combined or BAR-backed and expensive to read sequentially.
    // This shadow is capped independently of the device workspace.
    std::vector<std::uint32_t> resident_full_map_shadow;

    VulkanScorer()
        : shared(std::make_shared<vk::Shared>(
              triad::VulkanReceiverOptions{.workspace_bytes = workspace_limit,
                                           .coarse_precision = triad::VulkanCoarsePrecision::fp32}, true)),
          physical_address(physical_pci_address(shared->physical)),
          context(shared, vk::DescriptorPoolShape{1, 4}),
          pipeline(context, compile_shader(score_words_shader), 4, sizeof(PushConstants)) {}

    std::string name() const override { return shared->properties.deviceName; }
    std::optional<std::array<std::uint8_t, 16>> uuid() const override { return shared->total.device_uuid; }
    std::optional<execution::PciAddress> pci_address() const override { return physical_address; }

    std::array<std::size_t, 4> required_sizes(std::size_t row_bytes, std::size_t map_bytes,
                                              std::size_t count) const {
        return {row_bytes, map_bytes, vk::mul(count, sizeof(HypothesisDescriptor)),
                vk::mul(count, sizeof(CandidateSummary))};
    }

    std::array<std::size_t, 4> capacities_for(const std::array<std::size_t, 4>& required) const {
        std::array<std::size_t, 4> capacities{};
        for (std::size_t i = 0; i < buffers.size(); ++i)
            capacities[i] = buffers[i] ? std::max(required[i], buffers[i]->bytes) : required[i];
        return capacities;
    }

    std::size_t quoted_total(const std::array<std::size_t, 4>& capacities) const {
        std::size_t total = 0;
        for (std::size_t i = 0; i < capacities.size(); ++i) {
            const auto quote = shared->quote_buffer(capacities[i], i == 3);
            if (!quote) throw triad::ReceiverWorkspaceError("Matrix Vulkan buffer exceeds device limits");
            total = vk::add(total, *quote);
        }
        return total;
    }

    void ensure_buffers(const std::array<std::size_t, 4>& required) {
        auto capacities = capacities_for(required);
        bool fits = true;
        for (std::size_t i = 0; i < buffers.size(); ++i)
            fits = fits && buffers[i] && buffers[i]->bytes >= required[i];
        if (fits) {
            const auto reserved = quoted_total(capacities);
            if (!context.try_admit(reserved))
                throw triad::ReceiverWorkspaceError("Matrix Vulkan device workspace is busy");
        } else {
            for (auto& buffer : buffers) buffer.reset();
            resident_full_map_shadow.clear();
            capacities = required;
            const auto reserved = quoted_total(capacities);
            if (!context.try_admit(reserved))
                throw triad::ReceiverWorkspaceError("Matrix Vulkan device workspace is busy");
            try {
                for (std::size_t i = 0; i < buffers.size(); ++i)
                    buffers[i] = std::make_unique<vk::Buffer>(context, capacities[i], i == 3);
            } catch (...) {
                for (auto& buffer : buffers) buffer.reset();
                context.release_admission();
                throw;
            }
        }
        const std::array bindings{buffers[0].get(), buffers[1].get(), buffers[2].get(), buffers[3].get()};
        context.bind(pipeline, bindings);
    }

    bool score(const ScoreBatch& batch, std::span<Maximum> output, DeviceScore& receipt,
               std::string& error) override {
        receipt = {};
        error.clear();
        try {
            if (batch.tone_count == 0 || batch.tone_count > 2048)
                throw Error("Matrix Vulkan scoring tone count is outside the configured bound");
            if (output.size() != batch.hypotheses.size())
                throw Error("Matrix Vulkan output count does not match the hypothesis count");
            const auto one_row_bytes = vk::mul(projection_bins, sizeof(float));
            const auto one_map_bytes = vk::mul(words_per_hypothesis, sizeof(std::uint32_t));
            const auto packed_per_hypothesis = vk::add(
                vk::mul(batch.tone_count, vk::add(one_row_bytes, one_map_bytes)),
                sizeof(HypothesisDescriptor) + sizeof(CandidateSummary));
            const auto tile_budget = workspace_limit - workspace_headroom;
            if (packed_per_hypothesis > tile_budget)
                throw triad::ReceiverWorkspaceError("A Matrix score hypothesis exceeds the Vulkan workspace bound");

            // Validate each supplied projection and map once per scorer call,
            // not once for every overlapping timing or carrier hypothesis.
            for (const auto value : batch.rows)
                if (!std::isfinite(value) || value < 0)
                    throw Error("Matrix Vulkan power rows must be finite and nonnegative");
            for (const auto position : batch.positions)
                if (position >= 512)
                    throw Error("Matrix tone map position exceeds the FFT grid");

            const auto full_row_bytes = batch.rows.size_bytes();
            const auto full_map_bytes = batch.positions.size_bytes();
            const auto shared_bytes = vk::add(full_row_bytes, full_map_bytes);
            const bool share_full_inputs = vk::add(shared_bytes, sizeof(HypothesisDescriptor) +
                sizeof(CandidateSummary)) <= tile_budget;

            const auto initial_device_seconds = context.local.vulkan_device_command_seconds;
            double submission_wall_seconds = 0;
            const auto remaining_budget = tile_budget - (share_full_inputs ? shared_bytes : 0);
            const auto per_output = sizeof(HypothesisDescriptor) + sizeof(CandidateSummary);
            const auto per_hypothesis = share_full_inputs ? per_output : packed_per_hypothesis;
            const auto tone_work_limit = std::max<std::size_t>(1,
                maximum_tone_hypothesis_work / batch.tone_count);
            const auto tile_capacity = std::min({maximum_hypothesis_batch, tone_work_limit,
                remaining_budget / per_hypothesis,
                static_cast<std::size_t>(shared->properties.limits.maxComputeWorkGroupCount[1])});
            if (tile_capacity == 0)
                throw triad::ReceiverWorkspaceError("Matrix Vulkan has no admissible hypothesis tile");
            const auto rows_bytes = share_full_inputs ? full_row_bytes :
                vk::mul(vk::mul(tile_capacity, batch.tone_count), one_row_bytes);
            const auto maps_bytes = share_full_inputs ? full_map_bytes :
                vk::mul(vk::mul(tile_capacity, batch.tone_count), one_map_bytes);
            ensure_buffers(required_sizes(rows_bytes, maps_bytes, tile_capacity));
            std::vector<CandidateSummary> host_results(tile_capacity);
            std::size_t first = 0;
            while (first < batch.hypotheses.size()) {
                const auto count = std::min(tile_capacity, batch.hypotheses.size() - first);
                auto* device_rows = static_cast<float*>(buffers[0]->mapped);
                auto* device_maps = static_cast<std::uint32_t*>(buffers[1]->mapped);
                auto* descriptors = static_cast<HypothesisDescriptor*>(buffers[2]->mapped);
                auto* device_results = static_cast<CandidateSummary*>(buffers[3]->mapped);

                const auto upload_started = vk::Clock::now();
                if (share_full_inputs && first == 0) {
                    if (full_row_bytes) std::memcpy(device_rows, batch.rows.data(), full_row_bytes);
                    const bool shadowable_map = full_map_bytes <= resident_map_shadow_limit;
                    const bool map_matches = shadowable_map &&
                        resident_full_map_shadow.size() == batch.positions.size() &&
                        std::equal(resident_full_map_shadow.begin(), resident_full_map_shadow.end(),
                                   batch.positions.begin());
                    if (full_map_bytes && !map_matches) {
                        std::memcpy(device_maps, batch.positions.data(), full_map_bytes);
                        receipt.map_bytes += full_map_bytes;
                    }
                    if (shadowable_map) {
                        resident_full_map_shadow.assign(batch.positions.begin(), batch.positions.end());
                    } else {
                        resident_full_map_shadow.clear();
                    }
                    receipt.row_bytes += full_row_bytes;
                }
                for (std::size_t index = 0; index < count; ++index) {
                    const auto& hypothesis = batch.hypotheses[first + index];
                    const auto row_offset = vk::mul(hypothesis.first_row, projection_bins);
                    const auto map_offset = vk::mul(hypothesis.first_tone, words_per_hypothesis);
                    const auto row_end = vk::add(row_offset,
                        vk::mul(vk::add(vk::mul(batch.tone_count - 1, hypothesis.row_stride), 1), projection_bins));
                    const auto map_end = vk::add(map_offset, vk::mul(batch.tone_count, words_per_hypothesis));
                    if (row_end > batch.rows.size() || map_end > batch.positions.size())
                        throw Error("Matrix Vulkan hypothesis exceeds the supplied row or position table");
                    if (share_full_inputs) {
                        descriptors[index] = {vk::narrow(row_offset), vk::narrow(map_offset),
                                              hypothesis.shift, hypothesis.row_stride};
                    } else {
                        auto* packed_maps = device_maps + index * batch.tone_count * words_per_hypothesis;
                        auto* packed_rows = device_rows + index * batch.tone_count * projection_bins;
                        for (unsigned tone = 0; tone < batch.tone_count; ++tone) {
                            const auto source_map = tone * std::size_t(words_per_hypothesis);
                            const auto* maps = batch.positions.data() + map_offset + source_map;
                            std::memcpy(packed_maps + source_map, maps, one_map_bytes);
                            const auto* row = batch.rows.data() + row_offset +
                                vk::mul(vk::mul(tone, hypothesis.row_stride), projection_bins);
                            std::memcpy(packed_rows + tone * projection_bins, row, one_row_bytes);
                        }
                        descriptors[index] = {
                            vk::narrow(index * batch.tone_count * projection_bins),
                            vk::narrow(index * batch.tone_count * words_per_hypothesis),
                            hypothesis.shift, 1};
                    }
                }
                receipt.upload_seconds += std::chrono::duration<double>(vk::Clock::now() - upload_started).count();
                if (!share_full_inputs) {
                    resident_full_map_shadow.clear();
                    receipt.row_bytes += rows_bytes;
                    receipt.map_bytes += maps_bytes;
                }

                const auto push = PushConstants{batch.tone_count};
                const auto submission_started = vk::Clock::now();
                context.run({}, [&](auto& delta) {
                    context.dispatch_rows(pipeline, push, 1, count, delta);
                });
                submission_wall_seconds +=
                    std::chrono::duration<double>(vk::Clock::now() - submission_started).count();

                const auto readback_started = vk::Clock::now();
                std::memcpy(host_results.data(), device_results, count * sizeof(CandidateSummary));
                receipt.readback_seconds +=
                    std::chrono::duration<double>(vk::Clock::now() - readback_started).count();

                const auto refinement_started = vk::Clock::now();
                for (std::size_t index = 0; index < count; ++index) {
                    const auto& hypothesis = batch.hypotheses[first + index];
                    const auto row_offset = vk::mul(hypothesis.first_row, projection_bins);
                    const auto map_offset = vk::mul(hypothesis.first_tone, words_per_hypothesis);
                    const auto& mask = host_results[index];
                    // Welford's FP32 reduction is stable for ordinary spreads. Near a
                    // flat population, even a small moment error can materially change
                    // a z-score. Multiple near-max candidates are also ambiguous for
                    // exact public tie ordering; recompute all scores in either case.
                    const float spread_floor = 1.0e-4f * std::max(1.0f, std::abs(mask.mean));
                    if (!std::isfinite(mask.maximum) || mask.maximum < 0 ||
                        !mask.candidate_count || mask.candidate_count > words_per_hypothesis ||
                        mask.candidate_index >= words_per_hypothesis)
                        throw Error("Matrix Vulkan returned an invalid candidate summary");
                    if (mask.candidate_count != 1 || !std::isfinite(mask.mean) ||
                        !std::isfinite(mask.deviation) || mask.deviation < spread_floor) {
                        output[first + index] = score_cpu(batch, hypothesis);
                    } else {
                        const auto word = mask.candidate_index;
                        float exact = 0;
                        for (unsigned tone = 0; tone < batch.tone_count; ++tone) {
                            const auto position = batch.positions[map_offset + tone * words_per_hypothesis + word];
                            const auto bin = (2 * (static_cast<int>(position) - 176) + hypothesis.shift) & 1023;
                            const auto row = batch.rows.data() + row_offset +
                                vk::mul(vk::mul(tone, hypothesis.row_stride), projection_bins);
                            exact += row[bin];
                        }
                        if (!std::isfinite(exact))
                            throw Error("Matrix host-refined word score overflowed FP32");
                        Maximum best{exact, word};
                        best.mean = mask.mean;
                        best.deviation = mask.deviation;
                        output[first + index] = best;
                    }
                }
                receipt.refine_seconds +=
                    std::chrono::duration<double>(vk::Clock::now() - refinement_started).count();
                receipt.result_bytes += count * sizeof(CandidateSummary);
                first += count;
            }
            receipt.command_seconds = context.local.vulkan_device_command_seconds - initial_device_seconds;
            if (receipt.command_seconds == 0) receipt.command_seconds = submission_wall_seconds;
            context.release_admission();
            return true;
        } catch (const std::exception& failure) {
            context.release_admission();
            error = failure.what();
            return false;
        }
    }
};
} // namespace

std::unique_ptr<DeviceScorer> make_device_scorer(std::string& error) {
    error.clear();
    try {
        return std::make_unique<VulkanScorer>();
    } catch (const std::exception& failure) {
        error = failure.what();
        return {};
    }
}
} // namespace datapump::matrix::detail

#else

namespace datapump::matrix::detail {
std::unique_ptr<DeviceScorer> make_device_scorer(std::string& error) {
    error = "Matrix was built without Vulkan scoring";
    return {};
}
} // namespace datapump::matrix::detail

#endif
