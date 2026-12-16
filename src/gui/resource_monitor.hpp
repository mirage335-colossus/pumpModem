#pragma once
#include "datapump/execution_resources.hpp"
#include <array>
#include <chrono>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace datapump::gui {

constexpr std::size_t resource_sample_limit = 120;
constexpr unsigned resource_gpu_limit = 8;

enum class GpuVendor { nvidia, amd };

struct GpuIdentity {
    std::optional<std::array<std::uint8_t, 16>> uuid;
    std::optional<execution::PciAddress> pci_address;
};

struct GpuUsage {
    unsigned index;
    std::optional<std::array<std::uint8_t, 16>> uuid;
    std::optional<unsigned> busy_percent;
    std::optional<execution::MemoryUsage> vram;
    GpuVendor vendor = GpuVendor::nvidia;
    std::optional<execution::PciAddress> pci_address;
};

// Driver APIs may expose different UUIDs for the same physical adapter.
// Accept a unique PCI match when UUID matching is unavailable.
inline const GpuUsage* find_gpu_usage(const GpuIdentity& identity,const std::vector<GpuUsage>& devices) {
    const auto unique_match=[&](auto matches) -> const GpuUsage* {
        const GpuUsage* found=nullptr;
        for(const auto& device:devices)if(matches(device)) {
            if(found)return nullptr;
            found=&device;
        }
        return found;
    };
    if(identity.uuid) {
        if(const auto* device=unique_match([&](const auto& entry){return entry.uuid==identity.uuid;})) {
            if(identity.pci_address && device->pci_address && identity.pci_address!=device->pci_address)return nullptr;
            return device;
        }
    }
    if(identity.pci_address)
        return unique_match([&](const auto& entry){return entry.pci_address==identity.pci_address;});
    return nullptr;
}

struct ResourceSample {
    std::optional<double> cpu_busy_percent, cpu_capacity;
    std::optional<execution::MemoryUsage> ram;
    std::vector<GpuUsage> gpus;
    std::optional<unsigned> cpu_affinity_threads;
    std::optional<double> cpu_cgroup_quota;
    std::chrono::steady_clock::time_point observed_at{};
    std::optional<std::uint64_t> resident_memory_bytes;
};

struct ResourceHistory {
    std::uint64_t revision = 0;
    std::deque<ResourceSample> samples;
};
enum class ResourceMetric { cpu, ram, gpu, vram };

// Owns diagnostic sampling separately from the GUI event loop and receiver.
class ResourceMonitor {
public:
    void start();
    void stop();
    std::shared_ptr<const ResourceHistory> history() const;
private:
    mutable std::mutex mutex_;
    std::shared_ptr<const ResourceHistory> history_;
#ifndef DATAPUMP_EXECUTION_FIBERS
    bool attempted_ = false;
    std::jthread sampler_;
#endif
};
}
