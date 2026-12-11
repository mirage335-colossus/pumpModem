#include "datapump/execution_resources.hpp"

#include "datapump/execution.hpp"
#include "datapump/types.hpp"

#include <algorithm>
#include <bit>
#include <cerrno>
#include <charconv>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <limits>
#include <new>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#if defined(__linux__) && !defined(DATAPUMP_EXECUTION_FIBERS)
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <pthread.h>
#endif

namespace datapump::execution {
namespace {
constexpr std::uint64_t mib = 1024 * 1024;

std::size_t as_size(std::uint64_t value) {
    return static_cast<std::size_t>(std::min<std::uint64_t>(value,
        std::numeric_limits<std::size_t>::max()));
}

#if defined(__linux__) && !defined(DATAPUMP_EXECUTION_FIBERS)
std::uint64_t positive_or_zero(std::string_view text) {
    std::uint64_t number = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data()+text.size(), number);
    if (error != std::errc{} || end != text.data()+text.size())
        throw Error("Invalid visible execution resource limit");
    return number;
}

std::string read_limit(const std::filesystem::path& file) {
    errno = 0;
    std::ifstream input(file);
    if (!input) {
        if (errno == ENOENT || errno == ENOTDIR) return {};
        throw Error("Unable to read a visible execution resource limit");
    }
    std::string line;
    if (!std::getline(input, line) || line.empty() || line.size()>256)
        throw Error("Invalid visible execution resource limit");
    return line;
}

std::string mount_path(std::string_view text) {
    std::string decoded;
    for (std::size_t i=0; i<text.size(); ++i) {
        if (text[i]=='\\' && i+3<text.size() &&
            std::all_of(text.begin()+i+1, text.begin()+i+4, [](char c) { return c>='0' && c<='7'; })) {
            decoded.push_back(static_cast<char>(64*(text[i+1]-'0')+8*(text[i+2]-'0')+text[i+3]-'0'));
            i+=3;
        } else decoded.push_back(text[i]);
    }
    return decoded;
}

bool includes(std::string_view list, std::string_view word) {
    while (!list.empty()) {
        const auto comma = list.find(',');
        if (list.substr(0, comma) == word) return true;
        if (comma == list.npos) break;
        list.remove_prefix(comma+1);
    }
    return false;
}

struct LinuxCapacity {
    unsigned cpus;
    std::optional<std::uint64_t> available;
    std::optional<double> cpu_cgroup_quota;
    std::optional<MemoryUsage> usage;
    std::vector<std::filesystem::path> quota_statistics; // Of each group with a CPU quota.
};

LinuxCapacity linux_capacity(unsigned cpus, bool automatic_memory, bool diagnostics = false,
                             bool quota_statistics = false) {
    LinuxCapacity result{cpus, {}, {}, {}, {}};
    if (automatic_memory) {
        std::uint64_t total = 0;
        std::ifstream meminfo("/proc/meminfo");
        for (std::string line; std::getline(meminfo, line);) {
            const bool available = line.starts_with("MemAvailable:");
            if (!available && !(diagnostics && line.starts_with("MemTotal:"))) continue;
            std::uint64_t kib = 0;
            std::istringstream entry(line.substr(line.find(':') + 1));
            if (!(entry >> kib) || kib > std::numeric_limits<std::uint64_t>::max()/1024) continue;
            if (available) result.available = kib*1024;
            else total = kib*1024;
            if (result.available && (!diagnostics || total)) break;
        }
        if (diagnostics && total && result.available)
            result.usage = MemoryUsage{total-std::min(total,*result.available),total};
    }

    std::ifstream memberships("/proc/self/cgroup"), mounts("/proc/self/mountinfo");
    if (!memberships || !mounts) throw Error("Execution cgroup resource limits are unavailable");
    struct Member { std::string controllers; std::filesystem::path path; };
    std::vector<Member> groups;
    for (std::string line; std::getline(memberships, line);) {
        const auto first = line.find(':'), second = line.find(':', first == line.npos ? first : first+1);
        if (second == line.npos || second+1>=line.size())
            throw Error("Invalid Execution cgroup membership");
        groups.push_back({line.substr(first+1, second-first-1), line.substr(second+1)});
    }

    bool visible = false, unreadable_usage = false;
    for (std::string line; std::getline(mounts, line);) {
        const auto separator = line.find(" - ");
        if (separator == line.npos) continue;
        std::istringstream suffix(line.substr(separator+3));
        std::string type, source, controls;
        if (!(suffix >> type >> source >> controls) || (type!="cgroup" && type!="cgroup2")) continue;
        std::istringstream prefix(line.substr(0, separator));
        std::string unused, root_name, mount_name;
        if (!(prefix >> unused >> unused >> unused >> root_name >> mount_name)) continue;
        const std::filesystem::path root(mount_path(root_name)), mount(mount_path(mount_name));
        const bool v2 = type=="cgroup2";
        for (const auto& member : groups) {
            const bool cpu = v2 ? member.controllers.empty() :
                includes(controls,"cpu") && includes(member.controllers,"cpu");
            const bool memory = v2 ? member.controllers.empty() :
                includes(controls,"memory") && includes(member.controllers,"memory");
            if (!cpu && !memory) continue;
            const auto relative = member.path.lexically_relative(root);
            if (relative.empty() || relative.is_absolute() ||
                std::any_of(relative.begin(), relative.end(), [](const auto& part) { return part==".."; })) continue;
            auto directory = relative=="." ? mount : (mount/relative);
            if (!std::filesystem::is_directory(directory)) continue;
            visible = true;
            for (;;) {
                if (cpu) {
                    std::string amount, period;
                    if (v2) {
                        const auto limits = read_limit(directory/"cpu.max");
                        if (!limits.empty()) {
                            std::istringstream entry(limits);
                            std::string unexpected;
                            if (!(entry >> amount >> period) || (entry >> unexpected))
                                throw Error("Invalid Execution cgroup CPU limit");
                        }
                    } else {
                        amount = read_limit(directory/"cpu.cfs_quota_us");
                        period = read_limit(directory/"cpu.cfs_period_us");
                    }
                    if (!amount.empty() && amount!="max" && amount!="-1") {
                        if (quota_statistics) result.quota_statistics.push_back(directory/"cpu.stat");
                        const auto divisor = positive_or_zero(period);
                        if (!divisor) throw Error("Invalid Execution cgroup CPU period");
                        const auto quota = positive_or_zero(amount);
                        const auto limit = std::max<std::uint64_t>(1, quota/divisor);
                        result.cpus = static_cast<unsigned>(std::min<std::uint64_t>(result.cpus, limit));
                        if (quota && diagnostics) {
                            const auto cores = static_cast<double>(quota)/static_cast<double>(divisor);
                            result.cpu_cgroup_quota = std::min(result.cpu_cgroup_quota.value_or(cores), cores);
                        }
                    }
                }
                if (memory && (result.available || diagnostics)) {
                    const auto apply = [&](const char* name, const char* current, bool hard_cap) {
                        if (diagnostics && !hard_cap) return;
                        const auto text = read_limit(directory/name);
                        if (text.empty() || text=="max" || text=="-1") return;
                        const auto limit = positive_or_zero(text);
                        if (limit >= (std::uint64_t{1}<<60)) return;
                        if (diagnostics && result.usage && limit>=result.usage->capacity_bytes) return;
                        const auto used = positive_or_zero(read_limit(directory/current));
                        if (!diagnostics && result.available)
                            *result.available = std::min(*result.available, used>=limit ? 0 : limit-used);
                        if (diagnostics && limit)
                            result.usage = MemoryUsage{used,limit,true};
                    };
                    try {
                        if (v2) {
                            apply("memory.high", "memory.current", false);
                            apply("memory.max", "memory.current", true);
                        } else apply("memory.limit_in_bytes", "memory.usage_in_bytes", true);
                    } catch (const Error&) {
                        if (!diagnostics) throw;
                        unreadable_usage = true;
                    }
                }
                if (directory==mount) break;
                directory = directory.parent_path();
            }
        }
    }
    if (!visible && !groups.empty()) throw Error("Execution cgroup resource limits are not visible");
    if (unreadable_usage) result.usage.reset();
    return result;
}

std::optional<unsigned> affinity_threads() {
    // Linux may expose CPU IDs beyond a fixed cpu_set_t even if relatively few
    // CPUs are available. Grow until sched_getaffinity accepts the buffer.
    for (std::size_t count=CPU_SETSIZE; count<=1<<20; count*=2) {
        auto* mask = CPU_ALLOC(count);
        if (!mask) throw std::bad_alloc();
        const auto size = CPU_ALLOC_SIZE(count);
        CPU_ZERO_S(size, mask);
        const auto status = sched_getaffinity(0, size, mask);
        const auto error = errno;
        const auto available = CPU_COUNT_S(size, mask);
        CPU_FREE(mask);
        if (!status && available>0) return static_cast<unsigned>(available);
        if (error!=EINVAL) break;
    }
    return {};
}
#endif

} // namespace

HostResources host_resources(bool include_memory) {
    auto cpus = std::max(1U, concurrency());
    unsigned concurrent = 0;
    std::optional<std::uint64_t> available;
#if defined(__linux__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    concurrent = affinity_threads().value_or(cpus);
    const auto capacity = linux_capacity(concurrent, include_memory);
    cpus = capacity.cpus;
    available = capacity.available;
#elif defined(_WIN32)
    auto group_count = GetActiveProcessorGroupCount();
    std::vector<USHORT> groups(group_count);
    if (group_count && GetProcessGroupAffinity(GetCurrentProcess(), &group_count, groups.data())) {
        unsigned group_cpus = 0;
        for (USHORT group : std::span(groups).first(group_count)) group_cpus += GetActiveProcessorCount(group);
        if (group_cpus) cpus = std::min(cpus, group_cpus);
    }
    DWORD_PTR process_mask = 0, system_mask = 0;
    if (group_count==1 &&
        GetProcessAffinityMask(GetCurrentProcess(), &process_mask, &system_mask) && process_mask)
        cpus = static_cast<unsigned>(std::popcount(process_mask));
    concurrent = cpus;
    JOBOBJECT_CPU_RATE_CONTROL_INFORMATION quota{};
    if (QueryInformationJobObject(nullptr, JobObjectCpuRateControlInformation, &quota, sizeof(quota), nullptr) &&
        (quota.ControlFlags & JOB_OBJECT_CPU_RATE_CONTROL_ENABLE)) {
        const auto rate = (quota.ControlFlags & JOB_OBJECT_CPU_RATE_CONTROL_HARD_CAP) ? quota.CpuRate :
            ((quota.ControlFlags & JOB_OBJECT_CPU_RATE_CONTROL_MIN_MAX_RATE) ? quota.MaxRate : 0);
        if (rate) cpus = std::min(cpus, static_cast<unsigned>(std::max<std::uint64_t>(1,
            std::uint64_t{GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)}*rate/10000)));
    }
    if (include_memory) {
        MEMORYSTATUSEX physical{};
        physical.dwLength = sizeof(physical);
        if (GlobalMemoryStatusEx(&physical))
            available = std::min({physical.ullAvailPhys, physical.ullAvailPageFile, physical.ullAvailVirtual});
    }
#elif defined(__APPLE__)
    if (include_memory) {
        vm_statistics64_data_t vm{};
        mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
        const auto host = mach_host_self();
        vm_size_t page = 0;
        if (host_page_size(host, &page)==KERN_SUCCESS &&
            host_statistics64(host, HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &count)==KERN_SUCCESS)
            available = (std::uint64_t{vm.free_count}+vm.inactive_count+vm.speculative_count)*page;
        mach_port_deallocate(mach_task_self(), host);
    }
#endif
    return {cpus, available, concurrent ? concurrent : cpus};
}

std::optional<std::uint64_t> quota_throttle_count() {
#if defined(__linux__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    // The groups whose quota applies are found once. Their counters are then
    // read in place, which costs a few microseconds.
    struct QuotaFiles {
        std::vector<int> descriptors;

        QuotaFiles() {
            try {
                auto files = linux_capacity(1, false, false, true).quota_statistics;
                std::ranges::sort(files);
                const auto unique = std::ranges::unique(files);
                files.erase(unique.begin(), unique.end());
                descriptors.reserve(files.size());
                for (const auto& file : files) {
                    const int descriptor = ::open(file.c_str(), O_RDONLY | O_CLOEXEC);
                    if (descriptor < 0) {
                        close_all();
                        return;
                    }
                    descriptors.push_back(descriptor);
                }
            } catch (const std::exception&) {
                close_all();
            }
        }
        ~QuotaFiles() { close_all(); }

        void close_all() noexcept {
            for (const auto descriptor : descriptors) ::close(descriptor);
            descriptors.clear();
        }
    };
    static const QuotaFiles files;
    if (files.descriptors.empty()) return {};
    constexpr std::string_view name = "nr_throttled ";
    std::uint64_t total = 0;
    for (const int descriptor : files.descriptors) {
        char text[1024];
        const auto size = ::pread(descriptor, text, sizeof(text), 0);
        if (size <= 0) return {};
        const std::string_view view(text, static_cast<std::size_t>(size));
        const bool first_line = view.starts_with(name);
        const auto at = first_line ? 0 : view.find("\nnr_throttled ");
        if (at == view.npos) return {};
        const auto start = at + name.size() + (first_line ? 0 : 1);
        const auto end = view.find('\n', start);
        if (end == view.npos) return {};
        std::uint64_t count = 0;
        const auto last = text + end;
        const auto parsed = std::from_chars(text + start, last, count);
        if (parsed.ec != std::errc{} || parsed.ptr != last || count > std::numeric_limits<std::uint64_t>::max() - total)
            return {};
        total += count;
    }
    return total;
#else
    return {};
#endif
}

ResourceUsage resource_usage() {
#if defined(__linux__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    const auto affinity = affinity_threads();
    const auto available_threads = affinity.value_or(std::max(1U,concurrency()));
    const auto capacity = linux_capacity(available_threads,true,true);
    const auto cores = static_cast<double>(available_threads);
    return {std::min(cores,capacity.cpu_cgroup_quota.value_or(cores)),capacity.usage,
        affinity,capacity.cpu_cgroup_quota};
#elif defined(_WIN32)
    ResourceUsage sample;
    sample.cpu_capacity = host_resources(false).hardware_threads;
    MEMORYSTATUSEX physical{};
    physical.dwLength = sizeof(physical);
    if (GlobalMemoryStatusEx(&physical) && physical.ullTotalPhys)
        sample.ram = MemoryUsage{physical.ullTotalPhys-physical.ullAvailPhys,physical.ullTotalPhys};
    return sample;
#elif defined(__APPLE__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    const auto resources = host_resources();
    ResourceUsage sample;
    sample.cpu_capacity = resources.hardware_threads;
    const auto host = mach_host_self();
    host_basic_info_data_t info{};
    mach_msg_type_number_t count = HOST_BASIC_INFO_COUNT;
    if (resources.available_memory_bytes &&
        host_info(host, HOST_BASIC_INFO, reinterpret_cast<host_info_t>(&info), &count)==KERN_SUCCESS &&
        info.max_mem)
        sample.ram = MemoryUsage{info.max_mem-std::min<std::uint64_t>(info.max_mem,*resources.available_memory_bytes),info.max_mem};
    mach_port_deallocate(mach_task_self(), host);
    return sample;
#else
    return {};
#endif
}

std::optional<double> process_cpu_seconds() {
#ifdef _WIN32
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return {};
    const auto ticks = [](FILETIME time) {
        return (std::uint64_t{time.dwHighDateTime} << 32) | time.dwLowDateTime;
    };
    return (static_cast<double>(ticks(kernel)) + static_cast<double>(ticks(user))) * 1e-7;
#else
    const auto time = std::clock();
    if (time == static_cast<std::clock_t>(-1)) return {};
    return static_cast<double>(time) / CLOCKS_PER_SEC;
#endif
}

namespace {
std::optional<std::uint64_t> measured_process_memory(bool include_nonresident) {
#if defined(__linux__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    std::ifstream status("/proc/self/status");
    std::optional<std::uint64_t> resident, swapped;
    for (std::string line; std::getline(status, line);) {
        const bool rss = line.starts_with("VmRSS:");
        if (!rss && (!include_nonresident || !line.starts_with("VmSwap:"))) continue;
        const auto colon = line.find(':');
        std::istringstream entry(line.substr(colon+1));
        std::uint64_t kib = 0;
        if (!(entry >> kib)) break;
        (rss ? resident : swapped) = kib;
        if (resident && (!include_nonresident || swapped)) break;
    }
    // Heap pages displaced to swap still belong to this process. They do not
    // increase available physical RAM or make an owned buffer cheaper.
    constexpr auto maximum_kib = std::numeric_limits<std::uint64_t>::max()/1024;
    if (resident && *resident<=maximum_kib && swapped.value_or(0)<=maximum_kib-*resident)
        return (*resident+swapped.value_or(0))*1024;
#elif defined(_WIN32)
    PROCESS_MEMORY_COUNTERS_EX report{};
    report.cb = sizeof(report);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&report), sizeof(report)))
        return include_nonresident ? std::max(report.WorkingSetSize, report.PrivateUsage) : report.WorkingSetSize;
#elif defined(__APPLE__)
    (void)include_nonresident;
    mach_task_basic_info_data_t info{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count)==KERN_SUCCESS)
        return info.resident_size;
#elif defined(DATAPUMP_EXECUTION_FIBERS)
    // Cooperative tasks are charged by their explicit bounded stacks below.
    if (include_nonresident) return 0;
#else
    (void)include_nonresident;
#endif
    return {};
}
} // namespace

std::optional<std::uint64_t> process_resident_bytes() { return measured_process_memory(false); }

std::size_t process_footprint_bytes() {
    if (const auto bytes = measured_process_memory(true)) return as_size(*bytes);
    throw Error("Process memory footprint is unavailable");
}

std::size_t worker_stack_bytes() {
#if defined(__linux__) && defined(__GLIBC__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    pthread_attr_t attributes;
    if (!pthread_getattr_default_np(&attributes)) {
        std::size_t bytes = 0, guard = 0;
        const auto status = pthread_attr_getstacksize(&attributes, &bytes) ||
                            pthread_attr_getguardsize(&attributes, &guard);
        pthread_attr_destroy(&attributes);
        if (!status && bytes && bytes<=std::numeric_limits<std::size_t>::max()-guard) return bytes+guard;
    }
#endif
    // Includes the normal native default and the smaller cooperative stacks.
    return 8*mib;
}

} // namespace datapump::execution
