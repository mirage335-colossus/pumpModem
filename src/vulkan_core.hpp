#pragma once

#include "vulkan_loader.hpp"
#include "dsp_cancelled.hpp"

// Shared native Vulkan device, bounded allocations, command ownership and VkFFT plans.
#include "vulkan_error.hpp"

#include <vkFFT.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace datapump::gpu::vulkan {
using Clock = std::chrono::steady_clock;
inline constexpr std::size_t mib = 1024 * 1024;
inline constexpr std::size_t plan_cache_limit = 4;
// The serialized VkFFT cache retains the same entry and payload bounds used
// by Matrix before its runtime was extracted from Robust.
struct CacheBounds {
    std::size_t serialized_entries, serialized_bytes;
};
inline constexpr CacheBounds fft_cache_bounds{16, 8 * mib};
inline void require(bool ok, const char* message) { if (!ok) throw Error(message); }
inline void check(VkResult status, const char* operation) {
    if (status != VK_SUCCESS) throw Error(std::string("Vulkan ") + operation + " failed (" + std::to_string(status) + ")");
}
inline void cancelled(std::stop_token stop) {
    if (stop.stop_requested()) throw DspCancelled("Vulkan operation cancelled");
}
inline std::size_t add(std::size_t a, std::size_t b) {
    if (b > SIZE_MAX - a) throw ReceiverWorkspaceError("Vulkan workspace extent overflow");
    return a + b;
}
inline std::size_t mul(std::size_t a, std::size_t b) {
    if (a && b > SIZE_MAX / a) throw ReceiverWorkspaceError("Vulkan workspace extent overflow");
    return a * b;
}
inline std::uint32_t narrow(std::size_t value) {
    require(value <= UINT32_MAX, "Vulkan index extent exceeds uint32");
    return static_cast<std::uint32_t>(value);
}
inline void count(std::uint64_t& into, std::uint64_t value) { into += std::min(value, UINT64_MAX - into); }
inline std::size_t ceil_div(std::size_t a, std::size_t b) { return a / b + (a % b != 0); }
// Transform rows of one submission. It bounds the command a cancellation or
// device watchdog waits for.
inline constexpr std::size_t submission_row_limit = std::size_t{1} << 28;

struct FloatComplex { float real, imag; };
static_assert(sizeof(FloatComplex) == 8);
struct DoubleComplex { double real, imag; };
static_assert(sizeof(DoubleComplex) == 16);
inline VkDeviceSize device_local_bytes(const VkPhysicalDeviceMemoryProperties& memory) {
    VkDeviceSize bytes = 0;
    for (std::uint32_t i = 0; i < memory.memoryHeapCount; ++i)
        if (memory.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
            bytes += std::min(memory.memoryHeaps[i].size, UINT64_MAX - bytes);
    return bytes;
}

// FFT row count, batch count, inverse, FP16 storage, lookup tables and FP64 arithmetic.
using FftKey = std::tuple<std::size_t, std::size_t, bool, bool, bool, bool>;
using Spirv = std::vector<unsigned int>;

struct DeviceOptions {
    unsigned device_index = 0;
    std::size_t workspace_bytes = 0;
    bool force_host_scoring = false;
};
struct FftWork {
    std::uint64_t forward_ffts = 0, inverse_ffts = 0, fft_rows = 0, fft_row_stages = 0;
};
struct Receipt {
    std::string device, device_name, library_version, selection_reason;
    std::optional<std::array<std::uint8_t, 16>> device_uuid;
    bool unified_memory = false, executed = false;
    std::uint64_t initial_free_device_bytes = 0, runtime_headroom_bytes = 0;
    std::uint64_t vulkan_shared_workspace_limit_bytes = 0, vulkan_leased_bytes = 0;
    std::uint64_t vulkan_peak_leased_bytes = 0, vulkan_peak_owner_lease_bytes = 0;
    std::uint64_t vulkan_waiting_sessions = 0, vulkan_active_sessions = 0;
    std::uint64_t reserved_bytes = 0, peak_reserved_bytes = 0;
    std::uint64_t allocator_live_bytes = 0, allocator_reserved_bytes = 0;
    std::uint64_t allocator_peak_live_bytes = 0, allocator_peak_reserved_bytes = 0;
    std::uint64_t vulkan_peak_owner_bytes = 0, total_device_bytes = 0;
    std::uint64_t host_cache_limit_bytes = 0, host_cache_bytes = 0, host_cache_entries = 0;
    std::uint64_t vulkan_dispatches = 0, synchronizations = 0, vulkan_timed_submissions = 0;
    std::uint64_t vulkan_fft_cache_hits = 0, vulkan_fft_cache_misses = 0;
    double wall_seconds = 0, vulkan_fft_plan_seconds = 0, vulkan_device_command_seconds = 0;
};
inline void accumulate_work(Receipt& into, const Receipt& delta) {
    count(into.vulkan_dispatches, delta.vulkan_dispatches);
    count(into.synchronizations, delta.synchronizations);
    count(into.vulkan_timed_submissions, delta.vulkan_timed_submissions);
    count(into.vulkan_fft_cache_hits, delta.vulkan_fft_cache_hits);
    count(into.vulkan_fft_cache_misses, delta.vulkan_fft_cache_misses);
    into.executed |= delta.executed;
    into.wall_seconds += delta.wall_seconds;
    into.vulkan_fft_plan_seconds += delta.vulkan_fft_plan_seconds;
    into.vulkan_device_command_seconds += delta.vulkan_device_command_seconds;
}

inline VkBufferCreateInfo storage_buffer(std::size_t bytes) {
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = bytes;
    info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    return info;
}

struct SerializedFft {
    std::unique_ptr<unsigned char[]> bytes;
    std::size_t size;
    SerializedFft(const void* source, std::size_t length)
        : bytes(std::make_unique<unsigned char[]>(length)), size(length) {
        std::memcpy(bytes.get(), source, size);
    }
};
struct CachedFft {
    std::shared_ptr<const SerializedFft> binary;
    std::uint64_t age;
};

struct Shared {
    DeviceOptions options;
    const bool automatic_workspace;
    const bool request_tensor_matrix;
    bool host_scoring = false;
    bool tensor_matrix = false;
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    std::uint32_t family = 0, timestamp_bits = 0;
    VkPhysicalDeviceProperties properties{};
    VkPhysicalDeviceMemoryProperties memory{};
    VkDeviceSize maximum_allocation_size = 0;
    std::array<bool, VK_MAX_MEMORY_HEAPS> allowed_heaps{};
    mutable std::mutex receipt_mutex;
    std::condition_variable_any memory_ready;
    struct PendingLease { PendingLease* previous = nullptr; PendingLease* next = nullptr; };
    PendingLease* first_waiter = nullptr;
    PendingLease* last_waiter = nullptr;
    std::mutex queue_mutex;
    std::mutex fft_cache_mutex, fft_compile_mutex;
    std::map<FftKey, CachedFft> fft_cache;
    std::size_t fft_cache_bytes = 0;
    std::uint64_t fft_cache_age = 0;
    // Set once by size_caches(), before any session; read without a lock.
    CacheBounds cache = fft_cache_bounds;
    Receipt total;

    explicit Shared(const DeviceOptions& requested, bool automatic_device = false,
                    bool request_tensor = false)
        : options(requested), automatic_workspace(automatic_device), request_tensor_matrix(request_tensor) {
        require(options.workspace_bytes >= mib || (automatic_workspace && !options.workspace_bytes),
                "Vulkan requires an explicit workspace of at least 1 MiB");
        try { initialize(automatic_device); } catch (...) { release(); throw; }
    }
    ~Shared() { release(); }
    Shared(const Shared&) = delete;
    void release() noexcept {
        if (device) vkDestroyDevice(device, nullptr);
        if (instance) vkDestroyInstance(instance, nullptr);
        device = VK_NULL_HANDLE; instance = VK_NULL_HANDLE;
    }
    void initialize(bool automatic_device);
    void initialize_device(VkPhysicalDevice selected);
    std::uint32_t memory_type(std::uint32_t compatible, bool host_reads, bool restrict_heaps = true) const {
        constexpr auto required = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        auto selected = memory.memoryTypeCount;
        int best_rank = -1;
        for (std::uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
            const auto& type = memory.memoryTypes[i];
            const auto flags = type.propertyFlags;
            if (!(compatible & (1u << i)) || (flags & required) != required ||
                (automatic_workspace && restrict_heaps && !allowed_heaps[type.heapIndex])) continue;
            const auto rank = ((host_reads && (flags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT)) ? 2 : 0) +
                ((flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) ? 1 : 0);
            if (rank > best_rank || (!host_reads && rank == 0 && best_rank == 0)) {
                selected = i; best_rank = rank;
            }
        }
        return selected;
    }
    // Whether buffers the host reads use host RAM: the type they prefer is
    // not device-local, as with a discrete GPU's cached system-memory heap.
    bool host_reads_in_host_ram() const noexcept {
        const auto type = memory_type(UINT32_MAX, true);
        return type != memory.memoryTypeCount &&
               !(memory.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    }
    void initialize_workspace() {
        // Preserve the regular device-local and host-read cached preferences.
        // An aggregate lease bounded by the smallest reachable heap protects
        // each such heap even if actual buffer requirements restrict its type.
        allowed_heaps.fill(false);
        allowed_heaps[memory.memoryTypes[memory_type(UINT32_MAX, false, false)].heapIndex] = true;
        if (host_scoring)
            allowed_heaps[memory.memoryTypes[memory_type(UINT32_MAX, true, false)].heapIndex] = true;
        std::uint32_t count = 0;
        check(vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, nullptr), "memory extension enumeration");
        std::vector<VkExtensionProperties> extensions(count);
        if (count)
            check(vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, extensions.data()),
                  "memory extension enumeration");
        const bool reports_budget = std::ranges::any_of(std::span(extensions).first(count), [](const auto& entry) {
            return std::string_view(entry.extensionName) == VK_EXT_MEMORY_BUDGET_EXTENSION_NAME;
        });
        VkPhysicalDeviceMemoryBudgetPropertiesEXT budget{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
        if (reports_budget) {
            VkPhysicalDeviceMemoryProperties2 details{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2};
            details.pNext = &budget;
            vkGetPhysicalDeviceMemoryProperties2(physical, &details);
        }
        auto usable = VkDeviceSize{SIZE_MAX};
        auto accessible_min = VkDeviceSize{SIZE_MAX};
        for (std::uint32_t heap = 0; heap < memory.memoryHeapCount; ++heap) {
            if (!allowed_heaps[heap]) continue;
            const auto size = memory.memoryHeaps[heap].size;
            const auto reported = reports_budget ? std::min(size, budget.heapBudget[heap]) : size;
            const auto accessible = reported - std::min(reported, budget.heapUsage[heap]);
            const auto headroom = std::min(accessible / 8,
                std::clamp(size / 20, VkDeviceSize{64 * mib}, VkDeviceSize{1024 * mib}));
            usable = std::min(usable, accessible - headroom);
            accessible_min = std::min(accessible_min, accessible);
        }
        total.initial_free_device_bytes = static_cast<std::size_t>(accessible_min);
        total.runtime_headroom_bytes = static_cast<std::size_t>(accessible_min - usable);
        total.vulkan_shared_workspace_limit_bytes = static_cast<std::size_t>(
            options.workspace_bytes ? std::min<VkDeviceSize>(usable, options.workspace_bytes) : usable);
    }
    std::optional<std::size_t> quote_buffer(std::size_t bytes, bool host_reads) const {
        if (!bytes) return 0;
        if (bytes > properties.limits.maxStorageBufferRange || bytes > maximum_allocation_size) return {};
        const auto info = storage_buffer(bytes);
        VkBuffer handle = VK_NULL_HANDLE;
        check(vkCreateBuffer(device, &info, nullptr, &handle), "workspace buffer requirements");
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements(device, handle, &requirements);
        vkDestroyBuffer(device, handle, nullptr);
        if (requirements.size > maximum_allocation_size || requirements.size > SIZE_MAX ||
            memory_type(requirements.memoryTypeBits, host_reads) == memory.memoryTypeCount) return {};
        return static_cast<std::size_t>(requirements.size);
    }
    void acquire(std::size_t bytes, std::stop_token stop) {
        const auto limit = total.vulkan_shared_workspace_limit_bytes;
        if (!bytes || bytes > limit) throw ReceiverWorkspaceError("Vulkan geometry exceeds its shared device workspace");
        std::unique_lock lock(receipt_mutex);
        const auto fits = [&] { return bytes <= limit - total.vulkan_leased_bytes; };
        if (first_waiter || !fits()) {
            // Queue only blocked owners, using each waiting thread's stack.
            // A later small lease cannot continually delay a larger request.
            PendingLease pending{last_waiter};
            if (last_waiter) last_waiter->next = &pending;
            else first_waiter = &pending;
            last_waiter = &pending;
            ++total.vulkan_waiting_sessions;
            const auto remove = [&] {
                if (pending.previous) pending.previous->next = pending.next;
                else first_waiter = pending.next;
                if (pending.next) pending.next->previous = pending.previous;
                else last_waiter = pending.previous;
                --total.vulkan_waiting_sessions;
                memory_ready.notify_all();
            };
            try { memory_ready.wait(lock, stop, [&] { return first_waiter == &pending && fits(); }); }
            catch (...) { remove(); throw; }
            remove();
        }
        cancelled(stop);
        total.vulkan_leased_bytes += bytes;
        total.vulkan_peak_leased_bytes = std::max(total.vulkan_peak_leased_bytes, total.vulkan_leased_bytes);
        total.vulkan_peak_owner_lease_bytes = std::max(total.vulkan_peak_owner_lease_bytes, bytes);
    }
    void release_lease(std::size_t bytes) noexcept {
        {
            std::lock_guard lock(receipt_mutex);
            total.vulkan_leased_bytes -= bytes;
        }
        memory_ready.notify_all();
    }
    // An optional lease that never waits. It declines while any owner is
    // queued, so it never passes one. An explicit workspace has no shared
    // device workspace: its optional leases share the explicit ceiling, as
    // the OpenCL fine lease does. Coarse sessions take optional leases only
    // in an automatic workspace.
    bool try_acquire(std::size_t bytes) {
        const auto limit = automatic_workspace ? total.vulkan_shared_workspace_limit_bytes : options.workspace_bytes;
        if (!bytes || bytes > limit) return false;
        std::lock_guard lock(receipt_mutex);
        if (first_waiter || total.vulkan_leased_bytes > limit || bytes > limit - total.vulkan_leased_bytes) return false;
        total.vulkan_leased_bytes += bytes;
        total.vulkan_peak_leased_bytes = std::max(total.vulkan_peak_leased_bytes, total.vulkan_leased_bytes);
        total.vulkan_peak_owner_lease_bytes = std::max(total.vulkan_peak_owner_lease_bytes, bytes);
        return true;
    }
    Receipt receipt() const {
        std::lock_guard lock(receipt_mutex);
        return total;
    }
    std::shared_ptr<const SerializedFft> cached_fft(const FftKey& key) {
        std::lock_guard lock(fft_cache_mutex);
        const auto found = fft_cache.find(key);
        if (found == fft_cache.end()) return {};
        found->second.age = ++fft_cache_age;
        return found->second.binary;
    }
    void cache_fft(const FftKey& key, const void* source, std::size_t size) {
        if (!source || !size || size > cache.serialized_bytes) return;
        std::lock_guard lock(fft_cache_mutex);
        if (fft_cache.contains(key)) return;
        while (fft_cache.size() >= cache.serialized_entries || size > cache.serialized_bytes - fft_cache_bytes) {
            auto oldest = fft_cache.end();
            for (auto entry = fft_cache.begin(); entry != fft_cache.end(); ++entry)
                if (entry->second.binary.use_count() == 1 &&
                    (oldest == fft_cache.end() || entry->second.age < oldest->second.age)) oldest = entry;
            // Pins are counted within the cache's bound. Never evict a pinned
            // entry and hide its still-live bytes outside the payload receipt.
            if (oldest == fft_cache.end()) return;
            fft_cache_bytes -= oldest->second.binary->size;
            fft_cache.erase(oldest);
            std::lock_guard receipt_lock(receipt_mutex);
            total.host_cache_bytes = fft_cache_bytes;
            total.host_cache_entries = fft_cache.size();
        }
        try {
            auto binary = std::make_shared<const SerializedFft>(source, size);
            fft_cache.emplace(key, CachedFft{std::move(binary), ++fft_cache_age});
        } catch (const std::bad_alloc&) {
            // The already constructed private plan remains usable without an
            // optional cache insertion; no public work is dropped.
            return;
        }
        fft_cache_bytes += size;
        std::lock_guard receipt_lock(receipt_mutex);
        total.host_cache_bytes = fft_cache_bytes;
        total.host_cache_entries = fft_cache.size();
    }
    void charge(std::size_t bytes, std::size_t owner_peak) {
        std::lock_guard lock(receipt_mutex);
        total.reserved_bytes = add(total.reserved_bytes, bytes);
        total.peak_reserved_bytes = std::max(total.peak_reserved_bytes, total.reserved_bytes);
        total.allocator_live_bytes = total.allocator_reserved_bytes = total.reserved_bytes;
        total.allocator_peak_live_bytes = total.allocator_peak_reserved_bytes = total.peak_reserved_bytes;
        total.vulkan_peak_owner_bytes = std::max<std::uint64_t>(total.vulkan_peak_owner_bytes, owner_peak);
    }
    void uncharge(std::size_t bytes) noexcept {
        std::lock_guard lock(receipt_mutex);
        total.reserved_bytes -= bytes;
        total.allocator_live_bytes = total.allocator_reserved_bytes = total.reserved_bytes;
    }
    void accumulate(const Receipt& delta) {
        std::lock_guard lock(receipt_mutex);
        accumulate_work(total, delta);
    }
};

struct Context;
// A driver allocation or mapping refused otherwise admissible memory. Geometry and
// explicit workspace errors remain permanent for the requesting shape.
struct MappedMemoryPressure : ReceiverWorkspaceError {
    using ReceiverWorkspaceError::ReceiverWorkspaceError;
};
enum class MappedAllocation { preferred_only, retry_compatible };
struct MappedMemoryRejections {
    unsigned count = 0;
    std::uint32_t type_mask = 0, heap_mask = 0, device_local_type_mask = 0, result_mask = 0;
};
struct Buffer {
    Context* owner = nullptr;
    VkBuffer handle = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void* mapped = nullptr;
    // Usable capacity; each dispatch/readback supplies its active extent.
    std::size_t bytes = 0, charged = 0;
    std::uint32_t memory_type_index = 0, memory_heap_index = 0;
    VkMemoryPropertyFlags memory_type_flags = 0;
    MappedMemoryRejections allocation_rejected, mapping_rejected;
    Buffer(Context&, std::size_t, bool host_reads = false,
           MappedAllocation = MappedAllocation::preferred_only);
    ~Buffer();
    Buffer(const Buffer&) = delete;
};

// Storage-buffer bindings of one pipeline and the default descriptor pool.
inline constexpr std::uint32_t maximum_bindings = 6;
struct DescriptorPoolShape { std::uint32_t sets = 8, descriptors = 32; };

struct Pipeline {
    VkDevice device = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptors = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    std::uint32_t bindings = 0, push_bytes = 0;
    Pipeline(Context&, const Spirv&, std::uint32_t, std::uint32_t);
    ~Pipeline() {
        if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
        if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
        if (descriptors) vkDestroyDescriptorSetLayout(device, descriptors, nullptr);
    }
};
struct Context;
struct FftPlan {
    VkFFTApplication app{};
    // VkFFT retains these addresses, including the handle-array addresses.
    pfUINT data_bytes = 0, temporary_bytes = 0;
    std::array<VkBuffer, 2> data_handles{}, temporary_handles{};
    unsigned handle_slot = 0;
    bool initialized = false;
    std::uint64_t age = 0;
    // The session reservation for VkFFT's own twiddle tables, held until
    // the plan has freed them.
    Context* lut_owner = nullptr;
    std::size_t lut_charge = 0;
    FftPlan() = default;
    FftPlan(const FftPlan&) = delete;
    ~FftPlan();
};

// A VkFFT status reporting that it does not implement this transform
// configuration, before it records or allocates anything for it.
class VkFftUnsupported : public Error {
public:
    using Error::Error;
};

// VkFFT's twiddle tables for one power-of-two plan of these rows, FP32 or,
// for an FP64 plan, FP64 entries. Each of at most four axis uploads holds
// fewer than 2*rows complex entries: its stage table is shorter than the
// upload's own length, and its four-step table at most the whole transform.
// One same-size host-visible staging copy is live while a table uploads.
// VkFFT places the tables on the first device-local memory type, which need
// not be the heap this quote leases; an allocation failure there becomes a
// workspace fallback (make_plan).
inline constexpr std::size_t max_lut_uploads = 4;
inline std::size_t lut_upload_bytes(std::size_t rows, bool fp64 = false) {
    return mul(2 * rows, fp64 ? sizeof(DoubleComplex) : sizeof(FloatComplex));
}
// The staging copy of one table upload, a host-visible buffer.
inline std::optional<std::size_t> lut_staging_quote(const Shared& shared, std::size_t rows, bool fp64 = false) {
    return shared.quote_buffer(lut_upload_bytes(rows, fp64), true);
}
inline std::optional<std::size_t> lut_quote(const Shared& shared, std::size_t rows, bool fp64 = false) {
    const auto table = shared.quote_buffer(lut_upload_bytes(rows, fp64), false);
    const auto staging = lut_staging_quote(shared, rows, fp64);
    if (!table || !staging) return {};
    return add(mul(max_lut_uploads, *table), *staging);
}
// Each owner holds its own command pool, fence, descriptors and FFT plans.
// Shared immutable FFT binaries and backend-wide allocations retain their bounds.
struct Context {
    enum TimingQuery : std::uint32_t {
        command_start_query, command_end_query, timing_query_count
    };

    std::shared_ptr<Shared> shared;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer command = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkDescriptorPool descriptors = VK_NULL_HANDLE;
    VkQueryPool timestamps = VK_NULL_HANDLE;
    std::size_t allocated = 0, peak_allocated = 0;
    std::size_t allocation_limit, lease = 0;
    bool active = false;
    static constexpr bool half_storage = false;
    // A submission made by submit and not yet waited for by finish.
    bool submitted = false;
    Receipt submitted_receipt;
    Clock::time_point submitted_at{};
    std::uint64_t age = 0;
    Receipt local;
    std::map<FftKey, std::unique_ptr<FftPlan>> plans;
    std::size_t fft_element_bytes() const { return half_storage ? sizeof(std::uint32_t) : sizeof(FloatComplex); }

    explicit Context(std::shared_ptr<Shared> owner, DescriptorPoolShape pool_shape = {})
        : shared(std::move(owner)), allocation_limit(shared->options.workspace_bytes) {
        try {
            VkCommandPoolCreateInfo p{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
            p.queueFamilyIndex = shared->family; p.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
            check(vkCreateCommandPool(shared->device, &p, nullptr, &pool), "command pool creation");
            VkCommandBufferAllocateInfo c{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            c.commandPool = pool; c.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; c.commandBufferCount = 1;
            check(vkAllocateCommandBuffers(shared->device, &c, &command), "command buffer allocation");
            VkFenceCreateInfo f{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            check(vkCreateFence(shared->device, &f, nullptr, &fence), "fence creation");
            // One descriptor set per pipeline.
            VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, pool_shape.descriptors};
            VkDescriptorPoolCreateInfo d{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            d.maxSets = pool_shape.sets; d.poolSizeCount = 1; d.pPoolSizes = &size;
            check(vkCreateDescriptorPool(shared->device, &d, nullptr, &descriptors), "descriptor pool creation");
            if (shared->timestamp_bits && shared->properties.limits.timestampPeriod > 0) {
                VkQueryPoolCreateInfo q{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
                q.queryType = VK_QUERY_TYPE_TIMESTAMP; q.queryCount = timing_query_count;
                VkQueryPool created = VK_NULL_HANDLE;
                if (vkCreateQueryPool(shared->device, &q, nullptr, &created) == VK_SUCCESS)
                    timestamps = created;
            }
            std::lock_guard lock(shared->receipt_mutex);
            require(shared->total.vulkan_active_sessions < UINT64_MAX, "Vulkan active-session count overflow");
            ++shared->total.vulkan_active_sessions;
            active = true;
        } catch (...) { release(); throw; }
    }
    ~Context() { release(); }
    void release() noexcept {
        settle();
        plans.clear();
        if (timestamps) vkDestroyQueryPool(shared->device, timestamps, nullptr);
        timestamps = VK_NULL_HANDLE;
        if (descriptors) vkDestroyDescriptorPool(shared->device, descriptors, nullptr);
        if (fence) vkDestroyFence(shared->device, fence, nullptr);
        if (pool) vkDestroyCommandPool(shared->device, pool, nullptr);
        descriptors = VK_NULL_HANDLE; fence = VK_NULL_HANDLE; pool = VK_NULL_HANDLE;
        if (active) {
            std::lock_guard lock(shared->receipt_mutex);
            --shared->total.vulkan_active_sessions;
            active = false;
        }
        if (lease) {
            shared->release_lease(lease);
            lease = 0;
        }
    }
    void admit(std::size_t bytes, std::stop_token stop) {
        require(!lease, "Vulkan session already holds a device lease");
        shared->acquire(bytes, stop);
        allocation_limit = lease = bytes;
    }
    // Admits without waiting or queueing. False holds nothing.
    bool try_admit(std::size_t bytes) {
        require(!lease, "Vulkan session already holds a device lease");
        if (!shared->try_acquire(bytes)) return false;
        allocation_limit = lease = bytes;
        return true;
    }
    // Reserves memory that a library allocates itself, against this
    // session's ceiling and the shared receipt, before it is allocated.
    void charge_external(std::size_t bytes) {
        if (bytes > shared->maximum_allocation_size ||
            bytes > allocation_limit - std::min(allocated, allocation_limit))
            throw ReceiverWorkspaceError("Vulkan operation exceeds its session allocation ceiling");
        const auto next_allocated = add(allocated, bytes);
        const auto next_peak = std::max(peak_allocated, next_allocated);
        shared->charge(bytes, next_peak);
        allocated = next_allocated; peak_allocated = next_peak;
    }
    void uncharge_external(std::size_t bytes) noexcept {
        allocated -= bytes;
        shared->uncharge(bytes);
    }
    // Returns a lease whose buffers are all released, so the session can
    // admit its next stage without holding two.
    void release_admission() noexcept {
        if (lease) shared->release_lease(std::exchange(lease, 0));
        allocation_limit = shared->options.workspace_bytes;
    }
    void account(const Receipt& delta) {
        accumulate_work(local, delta);
        shared->accumulate(delta);
    }
    Receipt receipt() const { return local; }
    void barrier(VkPipelineStageFlags source_stage, VkAccessFlags source,
                 VkPipelineStageFlags destination_stage, VkAccessFlags destination) {
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask = source; barrier.dstAccessMask = destination;
        vkCmdPipelineBarrier(command, source_stage, destination_stage, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    }
    void compute_barrier() {
        barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    }
    void account_timestamps(Receipt& delta) const {
        if (!timestamps) return;
        struct QueryResult { std::uint64_t tick, available; };
        std::array<QueryResult, timing_query_count> results{};
        const auto status = vkGetQueryPoolResults(shared->device, timestamps, 0, timing_query_count,
            sizeof(results), results.data(), sizeof(results[0]),
            VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
        if (status != VK_SUCCESS && status != VK_NOT_READY) return;
        const auto bits = shared->timestamp_bits;
        const auto mask = bits >= 64 ? UINT64_MAX : (std::uint64_t{1} << bits) - 1;
        if (results[command_start_query].available && results[command_end_query].available) {
            delta.vulkan_timed_submissions = 1;
            delta.vulkan_device_command_seconds =
                ((results[command_end_query].tick - results[command_start_query].tick) & mask) *
                static_cast<double>(shared->properties.limits.timestampPeriod) * 1e-9;
        }
    }
    void drain_submission() {
        // An OOM/unknown wait error says nothing about pending GPU work. Keep
        // its owner and allocations alive until completion or device loss is
        // established; a timeout or cancellation cannot authorize release.
        for (;;) {
            VkResult drained;
            {
                std::lock_guard lock(shared->queue_mutex);
                drained = vkQueueWaitIdle(shared->queue);
            }
            if (drained == VK_SUCCESS || drained == VK_ERROR_DEVICE_LOST) return;
            const auto waited = vkWaitForFences(shared->device, 1, &fence, VK_TRUE, 100'000'000);
            if (waited == VK_SUCCESS || waited == VK_ERROR_DEVICE_LOST) return;
            // Do not spin if the driver returns an immediate ambiguous error.
            if (waited != VK_TIMEOUT) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    template<class Record> void run(std::stop_token stop, Record record) {
        submit(stop, record);
        finish(stop);
    }
    // The two halves of run, for a caller with host work to do while the
    // device executes. Between them the caller records and submits nothing
    // else here, and leaves alone every buffer the commands read or write.
    template<class Record> void submit(std::stop_token stop, Record record) {
        require(!submitted, "Vulkan submission is still pending");
        cancelled(stop);
        check(vkResetFences(shared->device, 1, &fence), "fence reset");
        check(vkResetCommandBuffer(command, 0), "command reset");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(command, &begin), "command begin");
        if (timestamps) {
            vkCmdResetQueryPool(command, timestamps, 0, timing_query_count);
            vkCmdWriteTimestamp(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, timestamps, command_start_query);
        }
        barrier(VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_WRITE_BIT,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
        Receipt delta;
        record(delta);
        barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);
        if (timestamps)
            vkCmdWriteTimestamp(command, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, timestamps, command_end_query);
        check(vkEndCommandBuffer(command), "command end");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1; submit.pCommandBuffers = &command;
        const auto began = Clock::now();
        {
            // Vulkan requires external synchronization of the queue, not of
            // independent CPU preparation or the full fence-wait lifetime.
            std::lock_guard lock(shared->queue_mutex);
            cancelled(stop);
            check(vkQueueSubmit(shared->queue, 1, &submit, fence), "queue submit");
        }
        submitted = true;
        submitted_receipt = std::move(delta);
        submitted_at = began;
    }
    void finish(std::stop_token stop) {
        require(submitted, "Vulkan has no submission to finish");
        VkResult waited;
        do { waited = vkWaitForFences(shared->device, 1, &fence, VK_TRUE, 100'000'000); }
        while (waited == VK_TIMEOUT);
        if (waited != VK_SUCCESS && waited != VK_ERROR_DEVICE_LOST) drain_submission();
        submitted = false;
        check(waited, "fence wait");
        Receipt delta = std::move(submitted_receipt);
        const auto began = submitted_at;
        delta.synchronizations = 1; delta.executed = true;
        delta.wall_seconds = std::chrono::duration<double>(Clock::now() - began).count();
        account_timestamps(delta);
        account(delta);
        // Cancellation never releases buffers still referenced by a submission.
        cancelled(stop);
    }
    // Waits out a submission whose results are no longer wanted, so that
    // its buffers can be released or reused.
    void settle() noexcept {
        if (!submitted) return;
        try {
            VkResult waited;
            do { waited = vkWaitForFences(shared->device, 1, &fence, VK_TRUE, 100'000'000); }
            while (waited == VK_TIMEOUT);
            if (waited != VK_SUCCESS && waited != VK_ERROR_DEVICE_LOST) drain_submission();
        } catch (...) {
        }
        submitted = false;
    }
    void bind(Pipeline& p, std::span<Buffer* const> buffers) {
        require(buffers.size() == p.bindings, "Vulkan descriptor binding count mismatch");
        std::array<VkDescriptorBufferInfo, maximum_bindings> infos{};
        std::array<VkWriteDescriptorSet, maximum_bindings> writes{};
        for (std::size_t i = 0; i < buffers.size(); ++i) {
            infos[i] = {buffers[i]->handle, 0, buffers[i]->bytes};
            writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            writes[i].dstSet = p.set; writes[i].dstBinding = narrow(i);
            writes[i].descriptorCount = 1; writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            writes[i].pBufferInfo = &infos[i];
        }
        vkUpdateDescriptorSets(shared->device, narrow(buffers.size()), writes.data(), 0, nullptr);
    }
    template<class Push> void dispatch(Pipeline& p, const Push& push, std::size_t groups, Receipt& delta) {
        require(sizeof(Push) == p.push_bytes && groups, "invalid Vulkan dispatch geometry");
        const auto x = std::min<std::size_t>(groups, shared->properties.limits.maxComputeWorkGroupCount[0]);
        const auto y = (groups + x - 1) / x;
        require(y <= shared->properties.limits.maxComputeWorkGroupCount[1] && (p.bindings != 2 || y == 1),
                "Vulkan dispatch exceeds public geometry or device bounds");
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, p.pipeline);
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, p.layout, 0, 1, &p.set, 0, nullptr);
        vkCmdPushConstants(command, p.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push), &push);
        vkCmdDispatch(command, narrow(x), narrow(y), 1);
        count(delta.vulkan_dispatches, 1);
        compute_barrier();
    }
    // A shader that reads its workgroup row as a separate index.
    template<class Push> void dispatch_rows(Pipeline& p, const Push& push, std::size_t x, std::size_t y,
                                            Receipt& delta) {
        const auto& limits = shared->properties.limits.maxComputeWorkGroupCount;
        require(sizeof(Push) == p.push_bytes && x && y && x <= limits[0] && y <= limits[1],
                "Vulkan dispatch exceeds public geometry or device bounds");
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, p.pipeline);
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, p.layout, 0, 1, &p.set, 0, nullptr);
        vkCmdPushConstants(command, p.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push), &push);
        vkCmdDispatch(command, narrow(x), narrow(y), 1);
        count(delta.vulkan_dispatches, 1);
        compute_barrier();
    }
    FftPlan& plan(std::size_t rows, std::size_t batches, bool inverse, Buffer& data, Buffer& temporary,
                  std::stop_token stop) {
        cancelled(stop);
        require(rows && std::has_single_bit(rows) && batches, "Vulkan FFT requires bounded power-of-two rows");
        const auto key = std::tuple(rows, batches, inverse, half_storage, false, false);
        if (auto found = plans.find(key); found != plans.end()) {
            require(data.bytes >= found->second->data_bytes && temporary.bytes >= found->second->temporary_bytes,
                    "Vulkan cached FFT buffers are smaller than their plan extents");
            found->second->age = ++age; return *found->second;
        }
        if (plans.size() == plan_cache_limit) {
            const auto oldest = std::min_element(plans.begin(), plans.end(), [](const auto& a, const auto& b) {
                return a.second->age < b.second->age;
            });
            plans.erase(oldest);
        }
        auto result = make_plan(rows, batches, inverse, data, temporary, stop);
        result->age = ++age;
        auto& value = *result;
        plans.emplace(key, std::move(result));
        return value;
    }
    // A plan bound to these buffers, outside the session's LRU cache. Its
    // owner appends it only with the same buffers.
    // With lut, VkFFT allocates and uploads its own twiddle tables. Their
    // quoted extent is charged to this session before the plan exists.
    // An fp64 plan transforms complex doubles with FP64 tables (lut).
    std::unique_ptr<FftPlan> make_plan(std::size_t rows, std::size_t batches, bool inverse, Buffer& data,
                                       Buffer& temporary, std::stop_token stop, bool lut = false,
                                       bool fp64 = false);
    void append(FftPlan& p, std::size_t rows, std::size_t batches, bool inverse, FftWork& work);
private:
    void record_append(FftPlan& p, bool inverse);
};

} // namespace datapump::gpu::vulkan
