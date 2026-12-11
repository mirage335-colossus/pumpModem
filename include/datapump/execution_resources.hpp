#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace datapump::execution {

// Observed host limits, without a receiver's worker or memory-admission policy.
// The hardware count includes visible affinity and CPU quota restrictions.
struct HostResources {
    unsigned hardware_threads;
    std::optional<std::uint64_t> available_memory_bytes;
    // Threads that can run at the same instant. It follows affinity and not
    // a CPU time quota, which pauses a group's threads together and leaves
    // each its own processor while they run.
    unsigned concurrent_threads = 0;
};

// False omits memory detection; CPU limits are always inspected. A malformed
// or inaccessible visible resource limit fails rather than silently widening
// the allocation. Unknown available memory remains absent.
HostResources host_resources(bool include_memory = true);

// Periods in which the kernel has stopped this process's threads for having
// spent its CPU time quota, where the host counts them. Two readings that
// differ mean the threads stood still for a time in between. Absent where
// no quota applies or the count cannot be read.
std::optional<std::uint64_t> quota_throttle_count();

struct MemoryUsage {
    std::uint64_t used_bytes, capacity_bytes;
    bool limited_group = false;
};

// Physical device identity shared across native compute and telemetry APIs.
struct PciAddress {
    std::uint32_t domain, bus, device, function;
    bool operator==(const PciAddress&) const = default;
};

struct ResourceUsage {
    std::optional<double> cpu_capacity;
    std::optional<MemoryUsage> ram;
    std::optional<unsigned> cpu_affinity_threads;
    std::optional<double> cpu_cgroup_quota;
};

// Diagnostic observations only. CPU capacity may include fractional quota.
// Linux also exposes the observed affinity count and narrowest finite quota.
// RAM reflects the narrowest visible hard cap, or physical host RAM.
ResourceUsage resource_usage();
std::optional<double> process_cpu_seconds();
// Working-set bytes currently resident in RAM, when the OS exposes them.
std::optional<std::uint64_t> process_resident_bytes();

// Current owned process memory and the native default stack plus its guard.
// The footprint includes swapped heap pages where the OS exposes them.
// Cooperative execution reports zero footprint and retains its conservative
// stack charge. These observations do not reserve memory.
std::size_t process_footprint_bytes();
std::size_t worker_stack_bytes();

} // namespace datapump::execution
