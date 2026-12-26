#include "scoring.hpp"

#if defined(DATAPUMP_MATRIX_VULKAN)
#include "vulkan_core.hpp"
#include "score_words_shader.hpp"
#include "score_mfsk_shader.hpp"
#include "score_coherent_shader.hpp"

#include "vulkan_shader.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <new>
#include <string>
#include <string_view>
#include <set>
#include <vector>

namespace datapump::matrix::detail {
namespace {
namespace vk = datapump::gpu::vulkan;

constexpr std::size_t workspace_limit = 64 * vk::mib;
constexpr std::size_t workspace_headroom = vk::mib;
constexpr std::size_t resident_map_shadow_limit = 16 * vk::mib;
constexpr std::size_t maximum_hypothesis_batch = 4096;
// Bound the amount of serial tone work resident in one dispatch as well as
// workspace. At the public maximum tone count this still admits 2048 groups;
// shorter schedules amortize command submission with batches up to 4096.
constexpr std::size_t maximum_tone_hypothesis_work = 4 * 1024 * 1024;
constexpr std::size_t words_per_hypothesis = words;
static_assert(words_per_hypothesis % 2 == 0,
              "Two-entry packed Matrix maps must align to each 1024-word codebook");

constexpr std::size_t packed_map_bytes(std::size_t logical_entries) noexcept {
    return (logical_entries / 2) * sizeof(std::uint32_t);
}

std::uint32_t packed_map_entry(std::uint32_t position, std::uint32_t phase) noexcept {
    return position | (phase << 9u);
}

std::uint32_t phase_for(const std::span<const std::uint32_t> phases, std::size_t entry) noexcept {
    return phases.empty() ? 0u : phases[entry / words_per_hypothesis];
}

std::uint32_t pack_map_pair(std::uint32_t position0, std::uint32_t phase0,
                            std::uint32_t position1, std::uint32_t phase1) noexcept {
    return packed_map_entry(position0, phase0) | (packed_map_entry(position1, phase1) << 11u);
}

template<class Batch>
std::uint32_t pack_map_pair(const Batch& batch, std::size_t first_entry) noexcept {
    return pack_map_pair(batch.positions[first_entry], phase_for(batch.phases, first_entry),
                         batch.positions[first_entry + 1], phase_for(batch.phases, first_entry + 1));
}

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
struct CoherentPushConstants {
    std::uint32_t tone_count, cells_per_tone;
    float matrix_error_norm;
    std::uint32_t tones_per_hop;
    float confirmation_cutoff;
};
struct CoherentDescriptor {
    std::uint32_t row_offset, map_offset;
    std::int32_t shift;
    std::uint32_t row_stride;
};
struct CoherentResult {
    float score;
    std::uint32_t word, window;
    float matrix_support_upper;
    std::uint32_t flags;
};
static_assert(sizeof(CoherentDescriptor) == 16 && sizeof(CoherentResult) == sizeof(CoherentMaximum));
static_assert(sizeof(CoherentPushConstants) == 20);
static_assert(sizeof(PushConstants) == 4);

const vk::Spirv& energy_shader_binary() {
    static const auto binary = compile_vulkan_shader(score_words_shader);
    return binary;
}

const vk::Spirv& shifted_energy_shader_binary() {
    static const auto binary = compile_vulkan_shader("#version 450\n#define MATRIX_SHIFTED_ROWS 1\n" +
        std::string(score_words_shader.substr(score_words_shader.find('\n') + 1)));
    return binary;
}

const vk::Spirv& coherent_shader_binary(bool hopping) {
    if (hopping) {
        static const auto binary = compile_vulkan_shader("#version 450\n#define MATRIX_HOPPING 1\n" +
            std::string(score_coherent_shader.substr(score_coherent_shader.find('\n') + 1)));
        return binary;
    }
    static const auto binary = compile_vulkan_shader(score_coherent_shader);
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

std::vector<MatrixVulkanAdapter> enumerate_matrix_adapters(std::string& error) {
    error.clear();
    vk::loader::initialize();
    VkApplicationInfo application{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    application.pApplicationName = "datapump-matrix-modem";
    application.apiVersion = VK_API_VERSION_1_2;
    VkInstanceCreateInfo create{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    create.pApplicationInfo = &application;
    VkInstance instance = VK_NULL_HANDLE;
    const auto status = vkCreateInstance(&create, nullptr, &instance);
    if (status != VK_SUCCESS)
        throw vk::VulkanBackendUnavailable("Matrix Vulkan enumeration instance failed (" + std::to_string(status) + ")");
    struct InstanceGuard {
        VkInstance value;
        ~InstanceGuard() { if (value) vkDestroyInstance(value, nullptr); }
    } guard{instance};
    std::uint32_t count = 0;
    auto result = vkEnumeratePhysicalDevices(instance, &count, nullptr);
    if (result != VK_SUCCESS)
        throw vk::VulkanBackendUnavailable("Matrix Vulkan physical-device enumeration failed (" + std::to_string(result) + ")");
    std::vector<VkPhysicalDevice> physical(count);
    if (count) {
        result = vkEnumeratePhysicalDevices(instance, &count, physical.data());
        if (result != VK_SUCCESS)
            throw vk::VulkanBackendUnavailable("Matrix Vulkan physical-device enumeration failed (" + std::to_string(result) + ")");
        physical.resize(count);
    }
    std::vector<MatrixVulkanAdapter> adapters;
    for (std::uint32_t i = 0; i < physical.size(); ++i) {
        VkPhysicalDeviceIDProperties identity{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
        VkPhysicalDeviceProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        properties.pNext = &identity;
        vkGetPhysicalDeviceProperties2(physical[i], &properties);
        const auto& p = properties.properties;
        const bool integrated = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
        if ((!integrated && p.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) || p.apiVersion < VK_API_VERSION_1_2 ||
            p.limits.maxComputeWorkGroupInvocations < 256 || p.limits.maxComputeWorkGroupSize[0] < 256)
            continue;
        if (std::ranges::all_of(identity.deviceUUID, [](std::uint8_t b) { return b == 0; })) continue;
        std::uint32_t queue_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physical[i], &queue_count, nullptr);
        if (!queue_count) continue;
        std::vector<VkQueueFamilyProperties> queues(queue_count);
        vkGetPhysicalDeviceQueueFamilyProperties(physical[i], &queue_count, queues.data());
        if (!std::ranges::any_of(std::span(queues).first(queue_count), [](const auto& q) {
                return q.queueCount && (q.queueFlags & VK_QUEUE_COMPUTE_BIT);
            })) continue;
        VkPhysicalDeviceMemoryProperties memory{};
        vkGetPhysicalDeviceMemoryProperties(physical[i], &memory);
        VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        vkGetPhysicalDeviceFeatures2(physical[i], &features);
        constexpr auto coherent = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        MatrixVulkanAdapter adapter;
        adapter.index = i;
        std::copy_n(identity.deviceUUID, adapter.uuid.size(), adapter.uuid.begin());
        adapter.name = p.deviceName;
        adapter.pci = physical_pci_address(physical[i]);
        adapter.integrated = integrated;
        adapter.local_bytes = vk::device_local_bytes(memory);
        // Match the simulation context's wide coordinate arithmetic and
        // host-visible coherent memory requirements without making a device.
        adapter.renderer_capable = features.features.shaderFloat64 && features.features.shaderInt64 &&
            std::ranges::any_of(std::span(memory.memoryTypes).first(memory.memoryTypeCount), [](const auto& type) {
                return (type.propertyFlags & coherent) == coherent;
            });
        adapters.push_back(std::move(adapter));
    }
    // Collapse aliases by stable device identity before ordering. Keep the
    // first physical index supplied by the Vulkan implementation.
    std::set<std::array<std::uint8_t, 16>> seen;
    std::erase_if(adapters, [&](const auto& adapter) { return !seen.insert(adapter.uuid).second; });
    std::stable_sort(adapters.begin(), adapters.end(), [](const auto& a, const auto& b) {
        if (a.integrated != b.integrated) return !a.integrated;
        if (a.local_bytes != b.local_bytes) return a.local_bytes > b.local_bytes;
        return a.uuid < b.uuid;
    });
    if (adapters.empty()) error = "No compatible physical Matrix Vulkan adapter with a stable UUID is available";
    return adapters;
}

struct VulkanScorer final : DeviceScorer {
    std::shared_ptr<vk::Shared> shared;
    const std::optional<execution::PciAddress> physical_address;
    vk::Context context;
    vk::Pipeline pipeline;
    std::optional<vk::Pipeline> shifted_pipeline;
    std::optional<vk::Pipeline> mfsk_pipeline;
    // Ordinary and transposed cursors can alternate on different address
    // menus. Use spare space for their maps without shrinking the issue tile.
    struct MfskResident {
        std::weak_ptr<const MfskHistoryStamp> stamp;
        std::uint64_t next_row{};
        std::size_t history_bytes{}, row_bytes{}, bank_bytes{};
        std::array<std::weak_ptr<const MapBankStamp>, Profile::mfsk_max_depth> maps;
        unsigned replace{};
    } mfsk_resident;
    vk::Pipeline coherent_pipeline;
    std::optional<vk::Pipeline> coherent_hop_pipeline;
    std::array<std::unique_ptr<vk::Buffer>, 4> buffers;
    // Compare against ordinary host memory: mapped Vulkan host-visible memory
    // may be write-combined or BAR-backed and expensive to read sequentially.
    // This shadow is capped independently of the device workspace.
    std::vector<std::uint32_t> resident_full_map_shadow;
    std::weak_ptr<const MapBankStamp> resident_bank;
    std::weak_ptr<const RollingPowerStamp> resident_power;
    std::span<const std::uint32_t> resident_positions, resident_phases;
    bool resident_coherent_map = false;
    // All claimed ranges and schedule banks of one score call view the same
    // immutable projection table. A new call must upload its own rows even
    // when the receiver happens to reuse the same host address.
    struct SessionInputs {
        bool validated = false;
        bool rows_resident = false;
    };
    // Recent costs of energy scoring on this adapter, zero until measured:
    // host seconds to resolve one tone of one hypothesis, device seconds to
    // run it, and the seconds a submission takes beyond the device's run.
    // The last is the smallest of three samples, because a paused host can
    // only lengthen one.
    double energy_host_seconds = 0, energy_device_seconds = 0, energy_submission_seconds = 0;
    std::array<double, 3> energy_submissions{};
    std::uint8_t energy_submission_count = 0;
    static void recent(double& mean, double sample) { mean = mean > 0 ? mean + .25 * (sample - mean) : sample; }
    void submission_took(double seconds) {
        energy_submissions = {seconds, energy_submissions[0], energy_submissions[1]};
        energy_submission_count = std::uint8_t(std::min<unsigned>(3, energy_submission_count + 1u));
        energy_submission_seconds =
            *std::min_element(energy_submissions.begin(), energy_submissions.begin() + energy_submission_count);
    }

    template<class Batch>
    bool same_bank(const Batch& batch) const {
        return batch.map_bank && resident_bank.lock() == batch.map_bank &&
            resident_positions.data() == batch.positions.data() && resident_positions.size() == batch.positions.size() &&
            resident_phases.data() == batch.phases.data() && resident_phases.size() == batch.phases.size();
    }

    void invalidate_map() {
        resident_bank.reset();
        resident_positions = {};
        resident_phases = {};
        resident_coherent_map = false;
        resident_full_map_shadow.clear();
    }

    void reset_buffers(SessionInputs& inputs, std::size_t retain_rows = 0) {
        const bool keep_rows = inputs.rows_resident && buffers[0] &&
                               buffers[0]->bytes == retain_rows;
        for (std::size_t i = keep_rows ? 1 : 0; i < buffers.size(); ++i) buffers[i].reset();
        inputs.rows_resident = keep_rows;
        mfsk_resident = {};
        invalidate_map();
        resident_power.reset();
    }

    template<class Row>
    void upload_rows(std::span<const Row> rows, SessionInputs& inputs, DeviceScore& receipt) {
        if (inputs.rows_resident) return;
        resident_power.reset();
        if (!rows.empty()) std::memcpy(buffers[0]->mapped, rows.data(), rows.size_bytes());
        receipt.row_bytes += rows.size_bytes();
        inputs.rows_resident = true;
    }

    void upload_energy_rows(const ScoreBatch& batch, SessionInputs& inputs, DeviceScore& receipt) {
        if (batch.bin_offsets.empty()) {
            upload_rows(batch.rows, inputs, receipt);
            return;
        }
        if (inputs.rows_resident || (batch.rolling_power && resident_power.lock() == batch.rolling_power)) {
            inputs.rows_resident = true;
            return;
        }
        upload_rows(batch.rows, inputs, receipt);
        auto* offset_storage = static_cast<std::byte*>(buffers[0]->mapped) + batch.rows.size_bytes();
        std::memcpy(offset_storage, batch.bin_offsets.data(), batch.bin_offsets.size_bytes());
        receipt.row_bytes += batch.bin_offsets.size_bytes();
        resident_power = batch.rolling_power;
    }

    template<class Batch>
    std::size_t upload_full_map(const Batch& batch, std::uint32_t* destination, bool coherent = false) {
        if (same_bank(batch)) {
            resident_coherent_map |= coherent;
            return 0;
        }
        const auto bytes = packed_map_bytes(batch.positions.size());
        const bool shadowable = !batch.map_bank && batch.positions.size_bytes() <= resident_map_shadow_limit;
        if (shadowable && resident_full_map_shadow.size() == batch.positions.size()) {
            bool equal = true;
            for (std::size_t i = 0; equal && i < batch.positions.size(); ++i)
                equal = resident_full_map_shadow[i] == packed_map_entry(batch.positions[i], phase_for(batch.phases, i));
            if (equal) return 0;
        }
        invalidate_map();
        for (std::size_t i = 0; i < batch.positions.size(); i += 2)
            destination[i / 2] = pack_map_pair(batch, i);
        if (batch.map_bank) {
            resident_bank = batch.map_bank;
            resident_positions = batch.positions;
            resident_phases = batch.phases;
            resident_coherent_map = coherent;
        } else if (shadowable) {
            // Keep the exact comparison shadow in ordinary host memory. Never
            // read the mapped device allocation, which may be write-combined.
            resident_full_map_shadow.resize(batch.positions.size());
            for (std::size_t i = 0; i < batch.positions.size(); ++i)
                resident_full_map_shadow[i] = packed_map_entry(batch.positions[i], phase_for(batch.phases, i));
        }
        return bytes;
    }

    explicit VulkanScorer(std::optional<unsigned> physical_index)
        : shared(std::make_shared<vk::Shared>(
              vk::DeviceOptions{.device_index = physical_index.value_or(0),
                                           .workspace_bytes = workspace_limit}, !physical_index)),
          physical_address(physical_pci_address(shared->physical)),
          context(shared, vk::DescriptorPoolShape{5, 20}),
          pipeline(context, energy_shader_binary(), 4, sizeof(PushConstants)),
          coherent_pipeline(context, coherent_shader_binary(false), 4, sizeof(CoherentPushConstants)) {}

    std::string name() const override { return shared->properties.deviceName; }
    std::optional<std::array<std::uint8_t, 16>> uuid() const override { return shared->total.device_uuid; }
    std::optional<execution::PciAddress> pci_address() const override { return physical_address; }

    std::array<std::size_t, 4> required_sizes(std::size_t row_bytes, std::size_t map_bytes,
                                              std::size_t count) const {
        return {row_bytes, map_bytes, vk::mul(count, sizeof(HypothesisDescriptor)),
                vk::mul(count, sizeof(CandidateSummary))};
    }

    std::size_t quoted_total(const std::array<std::size_t, 4>& capacities) const {
        std::size_t total = 0;
        for (std::size_t i = 0; i < capacities.size(); ++i) {
            if (buffers[i] && buffers[i]->bytes == capacities[i]) {
                total = vk::add(total, buffers[i]->charged);
                continue;
            }
            const auto quote = shared->quote_buffer(capacities[i], i == 3);
            if (!quote) throw vk::ReceiverWorkspaceError("Matrix Vulkan buffer exceeds device limits");
            total = vk::add(total, *quote);
        }
        return total;
    }

    void ensure_buffers(const std::array<std::size_t, 4>& required, vk::Pipeline& target,
                        SessionInputs& inputs) {
        bool fits = true;
        for (std::size_t i = 0; i < buffers.size(); ++i)
            fits = fits && buffers[i] && buffers[i]->bytes >= required[i];
        if (fits) {
            if (!context.try_admit(context.allocated))
                throw vk::ReceiverWorkspaceError("Matrix Vulkan device workspace is busy");
        } else {
            reset_buffers(inputs, required[0]);
            const auto reserved = quoted_total(required);
            if (!context.try_admit(reserved))
                throw vk::ReceiverWorkspaceError("Matrix Vulkan device workspace is busy");
            try {
                for (std::size_t i = 0; i < buffers.size(); ++i)
                    if (!buffers[i]) buffers[i] = std::make_unique<vk::Buffer>(context, required[i], i == 3);
            } catch (...) {
                reset_buffers(inputs);
                context.release_admission();
                throw;
            }
        }
        const std::array bindings{buffers[0].get(), buffers[1].get(), buffers[2].get(), buffers[3].get()};
        context.bind(target, bindings);
    }

    // If every source schedule cannot be resident beside the complete row
    // table, score contiguous groups of whole schedules against that same row
    // upload. Map spans stay views into the caller's prepared bank; only the
    // bounded hypothesis/result lists are copied for each bank.
    template<class Batch, class Maximum, class Score>
    bool score_banked(const Batch& batch, std::span<Maximum> output,
                      DeviceScore& receipt, std::string& error,
                      std::size_t full_row_bytes, std::size_t tile_budget,
                      std::size_t one_map_bytes, std::size_t per_hypothesis_result, Score score_bank) {
        if (batch.hypotheses.empty() || batch.positions.empty() ||
            batch.positions.size() % words_per_hypothesis ||
            batch.positions.size() / words_per_hypothesis % batch.tone_count)
            return false;

        const auto schedule_count = batch.positions.size() /
            (words_per_hypothesis * std::size_t(batch.tone_count));
        const auto schedule_map_bytes = vk::mul(batch.tone_count, one_map_bytes);
        if (full_row_bytes > tile_budget || schedule_map_bytes > tile_budget - full_row_bytes ||
            per_hypothesis_result > tile_budget - full_row_bytes - schedule_map_bytes)
            return false;
        const auto bank_schedule_capacity = (tile_budget - full_row_bytes - per_hypothesis_result) /
                                           schedule_map_bytes;
        if (!bank_schedule_capacity || bank_schedule_capacity >= schedule_count) return false;

        for (const auto& hypothesis : batch.hypotheses) {
            const auto end = vk::add(hypothesis.first_tone, batch.tone_count);
            if (hypothesis.first_tone % batch.tone_count || end > schedule_count * batch.tone_count)
                return false;
            const auto row = vk::mul(hypothesis.first_row, projection_bins);
            const auto row_span = vk::mul(vk::add(vk::mul(batch.tone_count - 1,
                hypothesis.row_stride), 1), projection_bins);
            if (!hypothesis.row_stride || vk::add(row, row_span) > batch.rows.size()) return false;
        }

        for (std::size_t first_schedule = 0; first_schedule < schedule_count;
             first_schedule += bank_schedule_capacity) {
            const auto count_schedules = std::min(bank_schedule_capacity, schedule_count - first_schedule);
            const auto first_tone = vk::mul(first_schedule, batch.tone_count);
            const auto tone_count = vk::mul(count_schedules, batch.tone_count);
            const auto first_map = vk::mul(first_tone, words_per_hypothesis);
            const auto map_count = vk::mul(tone_count, words_per_hypothesis);

            std::vector<Hypothesis> bank_hypotheses;
            std::vector<std::size_t> output_indices;
            bank_hypotheses.reserve(batch.hypotheses.size());
            output_indices.reserve(batch.hypotheses.size());
            for (std::size_t i = 0; i < batch.hypotheses.size(); ++i) {
                const auto schedule = batch.hypotheses[i].first_tone / batch.tone_count;
                if (schedule < first_schedule || schedule >= first_schedule + count_schedules) continue;
                auto local = batch.hypotheses[i];
                local.first_tone = vk::narrow(local.first_tone - first_tone);
                bank_hypotheses.push_back(local);
                output_indices.push_back(i);
            }
            if (bank_hypotheses.empty()) continue;

            const auto positions = batch.positions.subspan(first_map, map_count);
            const auto phases = batch.phases.empty() ? std::span<const std::uint32_t>{} :
                batch.phases.subspan(first_tone, tone_count);
            auto subbatch = batch;
            subbatch.positions = positions;
            subbatch.phases = phases;
            subbatch.hypotheses = bank_hypotheses;
            std::vector<Maximum> bank_output(bank_hypotheses.size());
            DeviceScore bank_receipt{};
            std::string bank_error;
            if (!score_bank(subbatch, bank_output, bank_receipt, bank_error))
                throw Error("Matrix Vulkan schedule-bank scoring failed: " + bank_error);
            for (std::size_t i = 0; i < output_indices.size(); ++i)
                output[output_indices[i]] = bank_output[i];
            receipt.row_bytes += bank_receipt.row_bytes;
            receipt.map_bytes += bank_receipt.map_bytes;
            receipt.result_bytes += bank_receipt.result_bytes;
            receipt.upload_seconds += bank_receipt.upload_seconds;
            receipt.command_seconds += bank_receipt.command_seconds;
            receipt.readback_seconds += bank_receipt.readback_seconds;
            receipt.refine_seconds += bank_receipt.refine_seconds;
        }
        error.clear();
        return true;
    }

    // Ranges of a session over inputs that cannot stay resident are scored
    // as bounded calls of their own, each staging what it needs.
    template<class Batch, class Result, class Score>
    void score_ranges(const Batch& batch, std::span<Result> output, DeviceScore& receipt,
                      const HypothesisClaim& claim, Score score_part) {
        for (auto range = claim(maximum_hypothesis_batch); range.count; range = claim(maximum_hypothesis_batch)) {
            if (range.count > batch.hypotheses.size() || range.first > batch.hypotheses.size() - range.count)
                throw Error("Matrix Vulkan session received hypotheses outside its batch");
            auto part = batch;
            part.hypotheses = batch.hypotheses.subspan(range.first, range.count);
            DeviceScore work;
            std::string failure;
            if (!score_part(part, output.subspan(range.first, range.count), work, failure))
                throw Error("Matrix Vulkan session range failed: " + failure);
            receipt.row_bytes += work.row_bytes;
            receipt.map_bytes += work.map_bytes;
            receipt.result_bytes += work.result_bytes;
            receipt.upload_seconds += work.upload_seconds;
            receipt.command_seconds += work.command_seconds;
            receipt.readback_seconds += work.readback_seconds;
            receipt.refine_seconds += work.refine_seconds;
        }
    }

    // The next hypotheses of a session: from its claim, or in batch order.
    template<class Batch>
    static HypothesisRange next_range(const Batch& batch, const HypothesisClaim& claim,
                                      std::size_t& cursor, std::size_t capacity) {
        if (claim) {
            const auto range = claim(capacity);
            if (range.count > batch.hypotheses.size() || range.first > batch.hypotheses.size() - range.count)
                throw Error("Matrix Vulkan session received hypotheses outside its batch");
            return range;
        }
        const HypothesisRange range{cursor, std::min(capacity, batch.hypotheses.size() - cursor)};
        cursor += range.count;
        return range;
    }

    bool score(const ScoreBatch& batch, std::span<Maximum> output, DeviceScore& receipt,
               std::string& error, const HypothesisClaim& claim = {}) override {
        SessionInputs inputs;
        mfsk_resident = {};
        return score_energy(batch, output, receipt, error, inputs, claim);
    }

    bool score_energy(const ScoreBatch& batch, std::span<Maximum> output, DeviceScore& receipt,
                      std::string& error, SessionInputs& inputs, const HypothesisClaim& claim = {}) {
        receipt = {};
        error.clear();
        try {
            if (batch.tone_count == 0 || batch.tone_count > 2048)
                throw Error("Matrix Vulkan scoring tone count is outside the configured bound");
            if (output.size() != batch.hypotheses.size())
                throw Error("Matrix Vulkan output count does not match the hypothesis count");
            const auto one_row_bytes = vk::mul(projection_bins, sizeof(float));
            const auto one_map_bytes = packed_map_bytes(words_per_hypothesis);
            const auto packed_per_hypothesis = vk::add(
                vk::mul(batch.tone_count, vk::add(one_row_bytes, one_map_bytes)),
                sizeof(HypothesisDescriptor) + sizeof(CandidateSummary));
            const auto tile_budget = workspace_limit - workspace_headroom;
            if (packed_per_hypothesis > tile_budget)
                throw vk::ReceiverWorkspaceError("A Matrix score hypothesis exceeds the Vulkan workspace bound");

            if (batch.positions.size() % words_per_hypothesis ||
                (!batch.phases.empty() && batch.phases.size() !=
                    batch.positions.size() / words_per_hypothesis))
                throw Error("Matrix tone map phase count does not match the position maps");
            const auto validate_inputs = [&] {
                if (inputs.validated) return;
                for (const auto value : batch.rows)
                    if (!std::isfinite(value) || value < 0)
                        throw Error("Matrix Vulkan power rows must be finite and nonnegative");
                if (!same_bank(batch))
                    for (const auto position : batch.positions)
                        if (position >= 512)
                            throw Error("Matrix tone map position exceeds the FFT grid");
                for (const auto phase : batch.phases)
                    if (phase > 3)
                        throw Error("Matrix tone map phase is outside the quarter-turn table");
                inputs.validated = true;
            };

            const bool shifted_rows = !batch.bin_offsets.empty();
            const auto full_row_bytes = vk::add(batch.rows.size_bytes(), batch.bin_offsets.size_bytes());
            const auto full_map_bytes = packed_map_bytes(batch.positions.size());
            const auto shared_bytes = vk::add(full_row_bytes, full_map_bytes);
            const bool share_full_inputs = vk::add(shared_bytes, sizeof(HypothesisDescriptor) +
                sizeof(CandidateSummary)) <= tile_budget;
            if (!share_full_inputs && claim) {
                score_ranges(batch, output, receipt, claim,
                    [&](const auto& part, auto results, auto& work, auto& failure) {
                        validate_inputs();
                        return score_energy(part, results, work, failure, inputs);
                    });
                return true;
            }
            if (!claim) validate_inputs();
            if (!share_full_inputs && score_banked(batch, output, receipt, error, full_row_bytes,
                    tile_budget, one_map_bytes, sizeof(HypothesisDescriptor) + sizeof(CandidateSummary),
                    [&](const auto& bank, auto& results, auto& work, auto& failure) {
                        return score_energy(bank, results, work, failure, inputs);
                    }))
                return true;
            if (shifted_rows && !share_full_inputs)
                throw vk::ReceiverWorkspaceError("Matrix shared rolling-power table exceeds the Vulkan workspace bound");
            if (shifted_rows && !shifted_pipeline)
                shifted_pipeline.emplace(context, shifted_energy_shader_binary(), 4, sizeof(PushConstants));
            auto& score_pipeline = shifted_rows ? *shifted_pipeline : pipeline;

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
                throw vk::ReceiverWorkspaceError("Matrix Vulkan has no admissible hypothesis tile");
            const auto rows_bytes = share_full_inputs ? full_row_bytes :
                vk::mul(vk::mul(tile_capacity, batch.tone_count), one_row_bytes);
            const auto maps_bytes = share_full_inputs ? full_map_bytes :
                vk::mul(vk::mul(tile_capacity, batch.tone_count), one_map_bytes);
            std::vector<CandidateSummary> host_results;
            std::size_t cursor = 0;
            bool uploaded = false;
            // The device runs one tile while this lane rescores the one before
            // it. A claimed range is run in pieces, so that most of its own
            // rescoring overlaps as well.
            HypothesisRange range{}, flying{}, landed{};
            std::size_t taken = 0, piece = tile_capacity;
            auto submission_started = vk::Clock::now();
            double device_before = 0;
            bool overlapped = false;
            const auto next_tile = [&]() -> HypothesisRange {
                if (taken == range.count) {
                    range = next_range(batch, claim, cursor, tile_capacity);
                    taken = 0;
                    if (!range.count) return {};
                    const auto pieces = overlap_pieces(range.count, energy_host_seconds * batch.tone_count,
                        energy_device_seconds * batch.tone_count, energy_submission_seconds);
                    piece = std::min(tile_capacity, (range.count + pieces - 1) / pieces);
                }
                const HypothesisRange tile{range.first + taken, std::min(piece, range.count - taken)};
                taken += tile.count;
                return tile;
            };
            for (;;) {
                if (flying.count) {
                    context.finish({});
                    const double wall = std::chrono::duration<double>(vk::Clock::now() - submission_started).count();
                    submission_wall_seconds += wall;
                    // The device's own time comes from its timestamps. Without
                    // them nothing is learned and ranges stay whole.
                    const double device = context.local.vulkan_device_command_seconds - device_before;
                    if (device > 0) {
                        recent(energy_device_seconds, device / (double(flying.count) * batch.tone_count));
                        // A submission that no rescoring overlapped shows what
                        // it takes beyond the device's run.
                        if (!overlapped) submission_took(std::max(1e-9, wall - device));
                    }
                    const auto readback_started = vk::Clock::now();
                    std::memcpy(host_results.data(), buffers[3]->mapped, flying.count * sizeof(CandidateSummary));
                    // A summary the device got wrong fails its tile here, before
                    // the next claim reports the tile as run.
                    for (std::size_t index = 0; index < flying.count; ++index) {
                        const auto& mask = host_results[index];
                        if (!std::isfinite(mask.maximum) || mask.maximum < 0 ||
                            !mask.candidate_count || mask.candidate_count > words_per_hypothesis ||
                            mask.candidate_index >= words_per_hypothesis)
                            throw Error("Matrix Vulkan returned an invalid candidate summary");
                    }
                    receipt.readback_seconds +=
                        std::chrono::duration<double>(vk::Clock::now() - readback_started).count();
                    receipt.result_bytes += flying.count * sizeof(CandidateSummary);
                    landed = flying;
                    flying = {};
                }
                if (const auto tile = next_tile(); tile.count) {
                    if (host_results.empty()) {
                        validate_inputs();
                        ensure_buffers(required_sizes(rows_bytes, maps_bytes, tile_capacity), score_pipeline, inputs);
                        host_results.resize(tile_capacity);
                    }
                    const auto first = tile.first, count = tile.count;
                    auto* device_rows = static_cast<float*>(buffers[0]->mapped);
                    auto* device_maps = static_cast<std::uint32_t*>(buffers[1]->mapped);
                    auto* descriptors = static_cast<HypothesisDescriptor*>(buffers[2]->mapped);

                    const auto upload_started = vk::Clock::now();
                    if (share_full_inputs && !uploaded) {
                        upload_energy_rows(batch, inputs, receipt);
                        receipt.map_bytes += upload_full_map(batch, device_maps);
                        uploaded = true;
                    }
                    if (!share_full_inputs) {
                        inputs.rows_resident = false;
                        resident_power.reset();
                        invalidate_map();
                    }
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto& hypothesis = batch.hypotheses[first + index];
                        const auto row_offset = vk::mul(hypothesis.first_row, projection_bins);
                        const auto map_offset = vk::mul(hypothesis.first_tone, words_per_hypothesis);
                        const auto row_end = vk::add(row_offset,
                            vk::mul(vk::add(vk::mul(batch.tone_count - 1, hypothesis.row_stride), 1), projection_bins));
                        const auto map_end = vk::add(map_offset, vk::mul(batch.tone_count, words_per_hypothesis));
                        if (!hypothesis.row_stride || row_end > batch.rows.size() || map_end > batch.positions.size() ||
                            !valid_bin_offsets(batch, hypothesis) || (shifted_rows && hypothesis.row_stride != 1))
                            throw Error("Matrix Vulkan hypothesis exceeds the supplied row or position table");
                        if (share_full_inputs) {
                            descriptors[index] = {vk::narrow(row_offset), vk::narrow(map_offset),
                                hypothesis.shift, shifted_rows
                                    ? vk::narrow(batch.rows.size() + hypothesis.first_bin_offset)
                                    : hypothesis.row_stride};
                        } else {
                            auto* packed_maps = device_maps + index * batch.tone_count *
                                (words_per_hypothesis / 2);
                            auto* packed_rows = device_rows + index * batch.tone_count * projection_bins;
                            for (unsigned tone = 0; tone < batch.tone_count; ++tone) {
                                const auto source_map = tone * std::size_t(words_per_hypothesis);
                                const auto* maps = batch.positions.data() + map_offset + source_map;
                                for (std::size_t word = 0; word < words_per_hypothesis; word += 2) {
                                    const auto entry = map_offset + source_map + word;
                                    packed_maps[(source_map + word) / 2] = pack_map_pair(
                                        maps[word], phase_for(batch.phases, entry), maps[word + 1],
                                        phase_for(batch.phases, entry + 1));
                                }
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
                        receipt.row_bytes += count * batch.tone_count * one_row_bytes;
                        receipt.map_bytes += count * batch.tone_count * one_map_bytes;
                    }

                    const auto push = PushConstants{batch.tone_count};
                    submission_started = vk::Clock::now();
                    device_before = context.local.vulkan_device_command_seconds;
                    overlapped = false;
                    context.submit({}, [&](auto& delta) {
                        context.dispatch_rows(score_pipeline, push, 1, count, delta);
                    });
                    flying = tile;
                }
                if (!landed.count) {
                    if (!flying.count) break;
                    continue;
                }
                {
                    const auto first = landed.first, count = landed.count;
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
                        if (mask.candidate_count != 1 || !std::isfinite(mask.mean) ||
                            !std::isfinite(mask.deviation) || mask.deviation < spread_floor) {
                            output[first + index] = score_cpu(batch, hypothesis);
                        } else {
                            const auto word = mask.candidate_index;
                            float exact = 0;
                            for (unsigned tone = 0; tone < batch.tone_count; ++tone) {
                                const auto position = batch.positions[map_offset + tone * words_per_hypothesis + word];
                                const auto bin = (unsigned(2 * (int(position) - 176) + hypothesis.shift) +
                                    bin_offset(batch, hypothesis, tone)) & (projection_bins - 1);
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
                    const double refined = std::chrono::duration<double>(vk::Clock::now() - refinement_started).count();
                    receipt.refine_seconds += refined;
                    recent(energy_host_seconds, refined / (double(count) * batch.tone_count));
                    overlapped = true;
                    landed = {};
                }
                if (!flying.count) break;
            }
            receipt.command_seconds = context.local.vulkan_device_command_seconds - initial_device_seconds;
            if (receipt.command_seconds == 0) receipt.command_seconds = submission_wall_seconds;
            context.release_admission();
            return true;
        } catch (const std::exception& failure) {
            // A tile may still be on the device, with buffers it reads.
            context.settle();
            invalidate_map();
            context.release_admission();
            error = failure.what();
            return false;
        }
    }

    // The history stamp names one capture, never a host memory address.
    // Publish only complete rows, splitting an incremental upload at wrap.
    void upload_mfsk_history(const MfskBatch& batch, std::size_t row_bytes, DeviceScore& receipt) {
        const auto rows = batch.history.size() / row_bytes;
        auto& state = mfsk_resident;
        const bool reuse = batch.stamp && state.stamp.lock() == batch.stamp &&
            state.row_bytes == row_bytes && state.history_bytes == batch.history.size() &&
            state.next_row <= batch.next_row;
        const auto pending = std::min<std::uint64_t>(rows, batch.next_row - (reuse ? state.next_row : 0));
        const auto begin = (batch.next_row - pending) % rows;
        const auto upload = [&](std::size_t first, std::size_t count) {
            if (!count) return;
            const auto offset = first * row_bytes;
            const auto bytes = count * row_bytes;
            std::memcpy(static_cast<std::byte*>(buffers[0]->mapped) + offset,
                        batch.history.data() + offset, bytes);
            receipt.row_bytes += bytes;
        };
        const auto front = std::min<std::size_t>(pending, rows - begin);
        upload(begin, front);
        upload(0, pending - front);
        state.stamp = batch.stamp;
        state.next_row = batch.next_row;
        state.row_bytes = row_bytes;
        state.history_bytes = batch.history.size();
    }

    std::size_t upload_mfsk_maps(const MfskBatch& batch, std::size_t tones,
                                 std::size_t bank_bytes, unsigned banks, DeviceScore& receipt) {
        auto& state = mfsk_resident;
        if (state.bank_bytes != bank_bytes) {
            state.maps = {};
            state.bank_bytes = bank_bytes;
        }
        if (batch.map_bank)
            for (unsigned i = 0; i < banks; ++i)
                if (state.maps[i].lock() == batch.map_bank) return i * bank_bytes / 4;
        const auto slot = state.replace % banks;
        state.replace = (slot + 1) % banks;
        state.maps[slot].reset();
        auto* dest = static_cast<std::uint32_t*>(buffers[1]->mapped) + slot * bank_bytes / 4;
        // Layout per code is 32x1024 one-byte labels, 32-bit visit
        // numbers by occurrence and symbol, then packed positions.
        for (const auto& code : batch.codes) {
            if (code.tones.size() != tones) throw Error("Inconsistent Matrix MFSK map sizes");
            for (const auto& labels : code.labels) {
                if (*std::max_element(labels.begin(), labels.end()) >= batch.positions)
                    throw Error("Matrix MFSK label outside position table");
                std::memcpy(dest, labels.data(), labels.size());
                dest += words / 4;
            }
            auto* order = dest;
            dest += tones;
            std::array<std::size_t, symbols> count{};
            for (std::size_t i = 0; i < tones; ++i) {
                const auto& tone = code.tones[i];
                if (tone.symbol >= symbols || count[tone.symbol] >= tones / symbols ||
                    *std::max_element(tone.position.begin(), tone.position.begin() + batch.positions) >= batch.positions)
                    throw Error("Invalid Matrix MFSK visit or frequency position");
                order[count[tone.symbol]++ * symbols + tone.symbol] = vk::narrow(i);
                std::memcpy(dest, tone.position.data(), batch.positions);
                dest += batch.positions / 4;
            }
        }
        state.maps[slot] = batch.map_bank;
        receipt.map_bytes += bank_bytes;
        return slot * bank_bytes / 4;
    }

    bool score_mfsk(const MfskBatch& batch, std::span<MfskPeak> output, DeviceScore& receipt,
                    std::string& error, const HypothesisClaim& claim = {}) override {
        receipt = {};
        error.clear();
        struct Shape { std::uint32_t tones, positions, capacity, windows, rows; };
        static_assert(sizeof(MfskPeak) == 12 && symbols == 32 && words == 1024);
        try {
            if (std::endian::native != std::endian::little || batch.codes.empty() || !batch.indices ||
                (batch.windows != 1 && batch.windows != 6) ||
                (batch.positions != 16 && batch.positions != 32 && batch.positions != 64) ||
                batch.capacity < batch.positions || batch.capacity > 64 ||
                output.size() != vk::mul(batch.addresses.size(), batch.windows))
                throw Error("Unsupported Matrix Vulkan MFSK batch");
            const auto tones = batch.codes.front().tones.size();
            const auto row_bytes = (batch.capacity + 2) * batch.windows * sizeof(float);
            if (!tones || tones % symbols || tones > 256 * symbols ||
                batch.history.empty() || batch.history.size() % row_bytes)
                throw Error("Inconsistent Matrix Vulkan MFSK geometry");
            const auto valid_rows = std::min<std::uint64_t>(batch.next_row, batch.history.size() / row_bytes);
            const auto code_bytes = symbols * words + tones * (sizeof(std::uint32_t) + batch.positions);
            const auto bank_bytes = vk::mul(code_bytes, batch.codes.size());
            // Reserve for distinct address-dependent layouts. Ordinary
            // batches reuse a single row-index vector per clock trial.
            const auto descriptor = (3 + tones) * sizeof(std::uint32_t);
            const auto result = batch.windows * sizeof(MfskPeak);
            constexpr auto budget = workspace_limit - workspace_headroom;
            // Very long striped groups can have more projected history
            // than the device lease. In that case gather the actual rows
            // for each claimed start, keeping all its windows together.
            // Charge the worst case without assuming overlap across starts.
            const bool gather = vk::add(vk::add(batch.history.size(), bank_bytes), descriptor + result) > budget;
            const auto per_trial = descriptor + result + (gather ? tones * row_bytes : 0);
            const auto remaining = budget - (gather ? 0 : batch.history.size());
            if (vk::add(bank_bytes, per_trial) > remaining)
                throw vk::ReceiverWorkspaceError("Matrix MFSK trial and code bank exceed Vulkan workspace");
            const auto base_banks = remaining >= 2 * bank_bytes + 32 * per_trial ? 2u : 1u;
            const auto limit = std::min<std::size_t>({maximum_hypothesis_batch,
                maximum_tone_hypothesis_work / (tones * batch.windows),
                shared->properties.limits.maxComputeWorkGroupCount[1], (remaining - base_banks * bank_bytes) / per_trial});
            const auto banks = unsigned(std::min<std::size_t>(Profile::mfsk_max_depth,
                (remaining - limit * per_trial) / bank_bytes));
            const auto maps = banks * bank_bytes;
            auto next = [&, cursor = std::size_t{}]() mutable {
                if (claim) {
                    const auto range = claim(limit);
                    if (range.count > limit || range.count > batch.addresses.size() ||
                        range.first > batch.addresses.size() - range.count)
                        throw Error("Matrix MFSK claim exceeds scoring tile");
                    return range;
                }
                const HypothesisRange range{cursor, std::min(limit, batch.addresses.size() - cursor)};
                cursor += range.count;
                return range;
            };
            auto range = next();
            if (!range.count) return true;
            if (!mfsk_pipeline) {
                static const auto binary = compile_vulkan_shader(score_mfsk_shader);
                mfsk_pipeline.emplace(context, binary, 4, sizeof(Shape));
            }
            // Share the same 64 MiB storage and adapter lease as ordinary
            // energy and coherent scoring. No private device pool is created.
            SessionInputs inputs;
            const auto history_bytes = gather ? limit * tones * row_bytes : batch.history.size();
            ensure_buffers({history_bytes, maps, limit * descriptor, limit * result}, *mfsk_pipeline, inputs);
            resident_power.reset();
            invalidate_map();
            auto started = vk::Clock::now();
            if (gather) mfsk_resident.stamp.reset(); // A tile cannot satisfy a later ring cache hit.
            else upload_mfsk_history(batch, row_bytes, receipt);
            const auto base = upload_mfsk_maps(batch, tones, bank_bytes, banks, receipt);
            receipt.upload_seconds += std::chrono::duration<double>(vk::Clock::now() - started).count();
            const Shape push{vk::narrow(tones), batch.positions, batch.capacity, batch.windows,
                             vk::narrow(history_bytes / row_bytes)};
            std::vector<std::uint32_t> indices(tones);
            for (; range.count; range = next()) {
                started = vk::Clock::now();
                auto* dest = static_cast<std::uint32_t*>(buffers[2]->mapped);
                struct Table { std::uint64_t first; std::uint32_t offset, slack; };
                std::array<Table, Profile::mfsk_clock_trials> tables{};
                auto cursor = vk::narrow(3 * range.count);
                const auto linear = cursor;
                if (gather)
                    for (std::uint32_t j = 0; j < push.tones; ++j) dest[cursor++] = j;
                const auto last = (batch.next_row + push.rows - 1) % push.rows;
                for (auto i = range.first; i < range.first + range.count; ++i) {
                    const auto [address, clock, row] = batch.addresses[i];
                    if (address >= batch.codes.size()) throw Error("Matrix MFSK address outside code bank");
                    auto* view = dest + (i - range.first) * 3;
                    view[0] = vk::narrow(base + address * (code_bytes / 4));
                    if (gather) {
                        // Recompute physical indices at this exact start and
                        // clock, then use a common linear index table over
                        // the packed rows. No host copy of the ring is needed.
                        batch.indices(i, indices);
                        view[1] = linear;
                        view[2] = vk::narrow((i - range.first) * tones);
                        auto* rows = static_cast<std::byte*>(buffers[0]->mapped) + view[2] * row_bytes;
                        for (const auto index : indices) {
                            if (index >= valid_rows) throw Error("Matrix MFSK index outside projected history");
                            std::memcpy(rows, batch.history.data() + index * row_bytes, row_bytes);
                            rows += row_bytes;
                        }
                        receipt.row_bytes += tones * row_bytes;
                        continue;
                    }
                    Table independent{};
                    auto& table = clock < tables.size() ? tables[clock] : independent;
                    if (!table.offset) {
                        batch.indices(i, indices);
                        table = {row, cursor, push.rows - 1};
                        for (const auto index : indices) {
                            if (index >= valid_rows) throw Error("Matrix MFSK index outside projected history");
                            const auto slack = index <= last ? last - index : last + push.rows - index;
                            table.slack = std::min(table.slack, std::uint32_t(slack));
                        }
                        std::memcpy(dest + cursor, indices.data(), tones * sizeof(std::uint32_t));
                        cursor += push.tones;
                    }
                    if (row < table.first || row - table.first > table.slack)
                        throw Error("Matrix MFSK shift outside projected history");
                    view[1] = table.offset;
                    view[2] = vk::narrow(row - table.first);
                }
                receipt.map_bytes += cursor * sizeof(std::uint32_t);
                receipt.upload_seconds += std::chrono::duration<double>(vk::Clock::now() - started).count();
                started = vk::Clock::now();
                context.run({}, [&](auto& delta) {
                    context.dispatch_rows(*mfsk_pipeline, push, batch.windows, range.count, delta);
                });
                receipt.command_seconds += std::chrono::duration<double>(vk::Clock::now() - started).count();
                started = vk::Clock::now();
                const auto peaks = output.subspan(range.first * batch.windows, range.count * batch.windows);
                std::memcpy(peaks.data(), buffers[3]->mapped, peaks.size_bytes());
                for (const auto& peak : peaks)
                    if (!std::isfinite(peak.score) || peak.word >= words ||
                        !std::isfinite(peak.variance) || peak.variance < 0.f)
                        throw Error("Invalid Matrix Vulkan MFSK peak");
                receipt.result_bytes += peaks.size_bytes();
                receipt.readback_seconds += std::chrono::duration<double>(vk::Clock::now() - started).count();
            }
            context.release_admission();
            return true;
        } catch (const std::exception& failure) {
            context.settle();
            mfsk_resident = {};
            context.release_admission();
            error = failure.what();
            return false;
        }
    }

    bool score_coherent(const CoherentScoreBatch& batch, std::span<CoherentMaximum> output,
                        DeviceScore& receipt, std::string& error, const HypothesisClaim& claim = {}) override {
        SessionInputs inputs;
        mfsk_resident = {};
        return score_coherent_impl(batch, output, receipt, error, inputs, claim);
    }

    bool score_coherent_impl(const CoherentScoreBatch& batch, std::span<CoherentMaximum> output,
                             DeviceScore& receipt, std::string& error, SessionInputs& inputs,
                             const HypothesisClaim& claim = {}) {
        receipt = {};
        error.clear();
        try {
            // This entry point deliberately covers only the ordinary, bounded
            // coarse geometry. Unsupported requests remain a clean CPU fallback.
            if (batch.tone_count < 2 || batch.tone_count > coherent_device_tone_limit || !batch.cells_per_tone ||
                (batch.tones_per_hop != 0 && batch.tones_per_hop != 2) ||
                batch.tones_per_hop > batch.tone_count ||
                !std::isfinite(batch.matrix_error_norm) || batch.matrix_error_norm < 0 ||
                !(batch.confirmation_cutoff > 0) ||
                output.size() != batch.hypotheses.size() || batch.rows.size() % projection_bins ||
                batch.positions.size() % words_per_hypothesis ||
                batch.phases.size() * words_per_hypothesis != batch.positions.size())
                throw Error("Matrix Vulkan coherent request has unsupported geometry");
            const auto validate_inputs = [&] {
                if (inputs.validated) return;
                if (!resident_coherent_map || !same_bank(batch)) {
                    for (const auto position : batch.positions)
                        if (position >= 352) throw Error("Matrix coherent position exceeds the public tone grid");
                    for (const auto phase : batch.phases)
                        if (phase > 3) throw Error("Matrix coherent phase is outside the quarter-turn table");
                }
                // Validate all original hypotheses before writing any results.
                // A derived bank only reindexes those already validated here.
                for (const auto& hyp : batch.hypotheses) {
                    if (!hyp.row_stride || hyp.shift < -512 || hyp.shift > 512)
                        throw Error("Matrix coherent Vulkan accepts only ordinary coarse hypotheses");
                    const auto row = vk::mul(hyp.first_row, projection_bins);
                    const auto row_span = vk::mul(vk::add(vk::mul(batch.tone_count - 1, hyp.row_stride), 1),
                                                  projection_bins);
                    const auto map = vk::mul(hyp.first_tone, words_per_hypothesis);
                    if (vk::add(row, row_span) > batch.rows.size() ||
                        vk::add(map, vk::mul(batch.tone_count, words_per_hypothesis)) > batch.positions.size() ||
                        std::size_t(hyp.first_tone) + batch.tone_count > batch.phases.size())
                        throw Error("Matrix coherent Vulkan hypothesis exceeds its input span");
                }
                inputs.validated = true;
            };
            if (!claim) validate_inputs();
            if (batch.hypotheses.empty()) return true;
            const std::size_t row_h = vk::mul(batch.tone_count, projection_bins);
            const std::size_t map_h = vk::mul(batch.tone_count, words_per_hypothesis);
            const std::array<std::size_t, 4> each{
                vk::mul(row_h, sizeof(Sample)), packed_map_bytes(map_h),
                sizeof(CoherentDescriptor), sizeof(CoherentResult)};
            const auto tile_budget = workspace_limit - workspace_headroom;
            std::array<std::size_t, 4> required{};
            std::array<std::size_t, 4> capacities{};
            std::size_t reserved = 0;
            const auto quote_capacities = [&](std::array<std::size_t, 4>& needed,
                                               std::array<std::size_t, 4>& capacity,
                                               std::size_t& total) {
                for (unsigned attempt = 0; attempt < 2; ++attempt) {
                    total = context.allocated;
                    bool fits = true;
                    for (std::size_t i = 0; i < capacity.size(); ++i) {
                        capacity[i] = buffers[i] ? std::max(needed[i], buffers[i]->bytes) : needed[i];
                        // Existing capacity is already included in context.allocated;
                        // only a replacement/growth allocation needs extra lease.
                        if (!buffers[i] || buffers[i]->bytes < needed[i]) {
                            const auto q = shared->quote_buffer(needed[i], i == 3);
                            if (!q) return false;
                            total = vk::add(total, *q);
                        }
                    }
                    if (total <= tile_budget) return true;
                    if (attempt || context.allocated == 0) break;
                    // The energy scorer can retain most of the per-owner
                    // workspace. When coherent geometry cannot coexist, use
                    // the same one-set lifecycle as ensure_buffers: recycle
                    // those capacities before admitting this route.
                    reset_buffers(inputs, needed[0]);
                }
                return false;
            };
            const auto group_limit = static_cast<std::size_t>(shared->properties.limits.maxComputeWorkGroupCount[1]);
            const std::array<std::size_t, 2> full_inputs{
                batch.rows.size_bytes(), packed_map_bytes(batch.positions.size())};
            bool shared_inputs = false;
            std::size_t tile = 0;
            // Prefer one upload of the complete receiver spectra and keyed
            // maps when those shared inputs fit with the bounded result tile.
            // This avoids multiplying identical rows/maps by the number of
            // overlapping hypotheses in ordinary broad coarse calls.
            const auto shared_bytes = vk::add(full_inputs[0], full_inputs[1]);
            constexpr auto per_result = sizeof(CoherentDescriptor) + sizeof(CoherentResult);
            if (vk::add(shared_bytes, per_result) > tile_budget && claim) {
                score_ranges(batch, output, receipt, claim,
                    [&](const auto& part, auto results, auto& work, auto& failure) {
                        validate_inputs();
                        return score_coherent_impl(part, results, work, failure, inputs);
                    });
                return true;
            }
            if (vk::add(shared_bytes, per_result) > tile_budget &&
                score_banked(batch, output, receipt, error, full_inputs[0], tile_budget,
                    packed_map_bytes(words_per_hypothesis), per_result,
                    [&](const auto& bank, auto& results, auto& work, auto& failure) {
                        return score_coherent_impl(bank, results, work, failure, inputs);
                    }))
                return true;
            if (shared_bytes < tile_budget) {
                const auto max_shared_tile = std::min<std::size_t>({4096, group_limit,
                    batch.hypotheses.size(), (tile_budget - shared_bytes) /
                        (sizeof(CoherentDescriptor) + sizeof(CoherentResult))});
                for (std::size_t candidate = max_shared_tile; candidate != 0; --candidate) {
                    required = {full_inputs[0], full_inputs[1],
                                vk::mul(candidate, sizeof(CoherentDescriptor)),
                                vk::mul(candidate, sizeof(CoherentResult))};
                    if (quote_capacities(required, capacities, reserved)) {
                        tile = candidate;
                        shared_inputs = true;
                        break;
                    }
                }
            }
            if (!shared_inputs) {
                std::size_t packed_per = 0;
                for (auto bytes : each) packed_per = vk::add(packed_per, bytes);
                if (packed_per > tile_budget)
                    throw vk::ReceiverWorkspaceError("Matrix coherent hypothesis exceeds Vulkan workspace");
                tile = std::min<std::size_t>({32, tile_budget / packed_per, group_limit});
                for (;;) {
                    for (std::size_t i = 0; i < required.size(); ++i)
                        required[i] = vk::mul(each[i], tile);
                    if (quote_capacities(required, capacities, reserved)) break;
                    if (tile == 1)
                        throw vk::ReceiverWorkspaceError("Matrix coherent Vulkan buffers exceed the shared workspace bound");
                    tile = std::max<std::size_t>(1, tile / 2);
                }
            }
            std::size_t cursor = 0;
            auto range = next_range(batch, claim, cursor, tile);
            if (!range.count) return true;
            validate_inputs();
            if (!context.try_admit(reserved))
                throw vk::ReceiverWorkspaceError("Matrix coherent Vulkan workspace is busy");
            try {
                for (std::size_t i = 0; i < buffers.size(); ++i) {
                    if (!buffers[i] || buffers[i]->bytes < required[i]) {
                        if (i == 0) {
                            inputs.rows_resident = false;
                            resident_power.reset();
                        }
                        if (i == 1) invalidate_map();
                        buffers[i] = std::make_unique<vk::Buffer>(context, required[i], i == 3);
                    }
                }
            } catch (...) { context.release_admission(); throw; }
            std::array<vk::Buffer*, 4> bindings{};
            for (std::size_t i = 0; i < bindings.size(); ++i) bindings[i] = buffers[i].get();
            if (batch.tones_per_hop && !coherent_hop_pipeline)
                coherent_hop_pipeline.emplace(context, coherent_shader_binary(true), 4, sizeof(CoherentPushConstants));
            auto& selected_pipeline = batch.tones_per_hop ? *coherent_hop_pipeline : coherent_pipeline;
            context.bind(selected_pipeline, bindings);
            bool uploaded = false;
            for (; range.count; range = next_range(batch, claim, cursor, tile))
            for (std::size_t first = range.first, range_end = range.first + range.count; first < range_end;
                 first += tile) {
                const auto count = std::min(tile, range_end - first);
                auto* rows = static_cast<Sample*>(buffers[0]->mapped);
                auto* maps = static_cast<std::uint32_t*>(buffers[1]->mapped);
                auto* descriptors = static_cast<CoherentDescriptor*>(buffers[2]->mapped);
                auto* results = static_cast<CoherentResult*>(buffers[3]->mapped);
                auto started = vk::Clock::now();
                if (shared_inputs && !uploaded) {
                    upload_rows(batch.rows, inputs, receipt);
                    receipt.map_bytes += upload_full_map(batch, maps, true);
                    uploaded = true;
                }
                if (!shared_inputs) {
                    inputs.rows_resident = false;
                    resident_power.reset();
                    invalidate_map();
                }
                for (std::size_t i = 0; i < count; ++i) {
                    const auto& hyp = batch.hypotheses[first + i];
                    const auto row = vk::mul(hyp.first_row, projection_bins);
                    const auto map = vk::mul(hyp.first_tone, words_per_hypothesis);
                    const auto row_end = vk::add(row, vk::mul(vk::add(
                        vk::mul(batch.tone_count - 1, hyp.row_stride), 1), projection_bins));
                    const auto map_end = vk::add(map, map_h);
                    if (row_end > batch.rows.size() || map_end > batch.positions.size() ||
                        std::size_t(hyp.first_tone) + batch.tone_count > batch.phases.size())
                        throw Error("Matrix coherent Vulkan hypothesis exceeds its input span");
                    if (shared_inputs) {
                        descriptors[i] = {vk::narrow(row), vk::narrow(map), hyp.shift, hyp.row_stride};
                    } else {
                        for (unsigned tone = 0; tone < batch.tone_count; ++tone)
                            std::copy_n(batch.rows.data() + row + std::size_t(tone) * hyp.row_stride * projection_bins,
                                        projection_bins, rows + i * row_h + std::size_t(tone) * projection_bins);
                        for (unsigned tone = 0; tone < batch.tone_count; ++tone) {
                            const auto phase = batch.phases[hyp.first_tone + tone];
                            const auto source = batch.positions.data() + map + tone * words_per_hypothesis;
                            auto* destination = maps + i * (map_h / 2) +
                                tone * (words_per_hypothesis / 2);
                            for (unsigned word = 0; word < words_per_hypothesis; word += 2)
                                destination[word / 2] = pack_map_pair(
                                    source[word], phase, source[word + 1], phase);
                        }
                        descriptors[i] = {vk::narrow(i * row_h), vk::narrow(i * map_h), hyp.shift, 1};
                    }
                }
                receipt.upload_seconds += std::chrono::duration<double>(vk::Clock::now() - started).count();
                if (!shared_inputs) {
                    receipt.row_bytes += count * each[0]; receipt.map_bytes += count * each[1];
                }
                const CoherentPushConstants push{batch.tone_count, batch.cells_per_tone,
                                                 batch.matrix_error_norm, batch.tones_per_hop,
                                                 batch.confirmation_cutoff};
                started = vk::Clock::now();
                context.run({}, [&](auto& delta) { context.dispatch_rows(selected_pipeline, push, 1, count, delta); });
                const auto submission_wall = std::chrono::duration<double>(vk::Clock::now() - started).count();
                receipt.command_seconds += submission_wall;
                started = vk::Clock::now();
                std::vector<CoherentResult> host(count);
                std::memcpy(host.data(), results, count * sizeof(CoherentResult));
                receipt.readback_seconds += std::chrono::duration<double>(vk::Clock::now() - started).count();
                for (std::size_t i = 0; i < count; ++i) {
                    if (!std::isfinite(host[i].score) || host[i].word >= words_per_hypothesis ||
                        host[i].window > batch.tone_count || host[i].flags > 3u ||
                        std::isnan(host[i].matrix_support_upper))
                        throw Error("Matrix coherent Vulkan returned an invalid result");
                    output[first + i] = {host[i].score, host[i].word, host[i].window,
                                         host[i].matrix_support_upper, std::uint16_t(host[i].flags & 1u),
                                         std::uint16_t(host[i].flags >> 1u)};
                }
                receipt.result_bytes += count * sizeof(CoherentResult);
            }
            context.release_admission();
            return true;
        } catch (const std::exception& failure) {
            invalidate_map();
            context.release_admission(); error = failure.what(); return false;
        }
    }
};
} // namespace

std::vector<MatrixVulkanAdapter> matrix_vulkan_adapters(std::string& error) {
    try { return enumerate_matrix_adapters(error); }
    catch (const std::exception& failure) { error = failure.what(); return {}; }
    catch (...) { error = "Matrix Vulkan adapter enumeration failed with an unknown backend error"; return {}; }
}

std::unique_ptr<DeviceScorer> make_device_scorer(std::string& error, std::optional<unsigned> physical_index) {
    error.clear();
    try {
        return std::make_unique<VulkanScorer>(physical_index);
    } catch (const std::exception& failure) {
        error = failure.what();
        return {};
    }
}
} // namespace datapump::matrix::detail

#else

namespace datapump::matrix::detail {
std::vector<MatrixVulkanAdapter> matrix_vulkan_adapters(std::string& error) {
    error = "Matrix was built without Vulkan scoring";
    return {};
}
std::unique_ptr<DeviceScorer> make_device_scorer(std::string& error, std::optional<unsigned>) {
    error = "Matrix was built without Vulkan scoring";
    return {};
}
} // namespace datapump::matrix::detail

#endif
