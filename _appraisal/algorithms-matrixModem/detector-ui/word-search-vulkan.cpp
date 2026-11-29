#include "word-search.hpp"

#if defined(MATRIX_HAVE_VULKAN)
#include "triad_vulkan_core.hpp"
#include "matrix-word-search-spirv.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstring>
#include <iterator>
#include <limits>
#include <type_traits>
#endif

namespace matrix_detector_mockup {

#if defined(MATRIX_HAVE_VULKAN)
namespace {

namespace vk = datapump::triad::v3::receiver_detail::vulkan;
using datapump::triad::v3::VulkanCoarsePrecision;
using datapump::triad::v3::VulkanReceiverOptions;

constexpr std::size_t bins_per_row = 1024;
constexpr std::size_t rows_per_tone = 4;
constexpr std::size_t tones = 64;
constexpr std::size_t tone_rows = rows_per_tone * (tones - 1);
constexpr std::size_t bytes_per_row = bins_per_row * sizeof(float);
constexpr std::size_t dispatch_tasks = 4096;
constexpr std::size_t workspace_limit = 64 * vk::mib;
static_assert(rows_per_tone == fft_size / blind_data_timing_step && tones == tone_count);

struct Dispatch {
    std::uint32_t first;
    std::uint32_t count;
    std::uint32_t ordinals;
    std::uint32_t shifts;
    std::int32_t lowest_shift;
    std::uint32_t first_start;
    std::uint32_t row_stride;
};
static_assert(sizeof(Dispatch) == 28);
static_assert(sizeof(BlindWordMaximum) == sizeof(std::uint32_t) * 33);
static_assert(offsetof(BlindWordMaximum, ties) == sizeof(float));
static_assert(std::is_trivially_copyable_v<BlindWordMaximum>);
static_assert(sizeof(BlindToneMap) == 64 * 1024 * sizeof(std::uint16_t));
static_assert(std::numeric_limits<float>::is_iec559 && sizeof(float) == sizeof(std::uint32_t));

std::shared_ptr<vk::Shared> open_device() {
    VulkanReceiverOptions options;
    options.workspace_bytes = workspace_limit;
    options.coarse_precision = VulkanCoarsePrecision::fp32;
    options.force_host_scoring = true;
    return std::make_shared<vk::Shared>(options, true);
}

double seconds_since(vk::Clock::time_point started) {
    return std::chrono::duration<double>(vk::Clock::now() - started).count();
}

class VulkanWordGpu final : public BlindWordGpu {
public:
    VulkanWordGpu()
        : context_(open_device(), vk::DescriptorPoolShape{1, 3}),
          pipeline_(context_, vk::Spirv(std::begin(matrix_gather_spirv),
                                       std::end(matrix_gather_spirv)), 3, sizeof(Dispatch)) {}

    std::string device_name() const override { return context_.shared->properties.deviceName; }
    std::optional<double> last_device_command_seconds() const override { return last_device_seconds_; }
    BlindWordGpuIo last_io() const override { return last_io_; }
    std::string memory_placement() const override { return memory_placement_; }

    bool score(const BlindWordBatch& batch, std::size_t first, std::span<BlindWordMaximum> result,
               std::string& error) override {
        error.clear();
        last_device_seconds_.reset();
        last_io_ = {};
        if (result.empty()) return true;
        try {
            vk::require(batch.lowest_shift >= -512 && batch.highest_shift <= 511 &&
                        batch.lowest_shift <= batch.highest_shift && !batch.maps.empty(),
                        "Vulkan FSK word-search shift or ordinal range is invalid");
            const auto shifts = static_cast<std::size_t>(batch.highest_shift - batch.lowest_shift + 1);
            const auto tasks_per_start = vk::mul(batch.maps.size(), shifts);
            const auto tasks = vk::mul(batch.start_count, tasks_per_start);
            const auto rows = vk::add(batch.start_count, tone_rows);
            vk::require(tasks <= UINT32_MAX && first <= tasks && result.size() <= tasks - first &&
                        rows <= batch.power.size(), "Vulkan FSK word-search extent is invalid");
            const auto first_start = first / tasks_per_start;
            const auto last_start = (first + result.size() - 1) / tasks_per_start;
            const auto starts = last_start - first_start + 1;
            const auto row_stride = std::min(starts, rows_per_tone);
            const auto power_rows = vk::add(starts, (tones - 1) * row_stride);
            const auto power_bytes = vk::mul(power_rows, bytes_per_row);
            const auto result_bytes = std::min(result.size(), dispatch_tasks) * sizeof(BlindWordMaximum);
            prepare_buffers({power_bytes, batch.maps.size_bytes(), result_bytes});

            BlindWordGpuIo io;
            const auto upload_started = vk::Clock::now();
            upload_power(batch.power.subspan(first_start), power_rows, row_stride);
            io.row_bytes = power_bytes;
            io.map_bytes = upload_maps(batch);
            io.upload_seconds = seconds_since(upload_started);

            const auto initial_submissions = context_.local.vulkan_timed_submissions;
            const auto initial_seconds = context_.local.vulkan_device_command_seconds;
            for (std::size_t done = 0; done < result.size();) {
                const auto count = std::min(result.size() - done, dispatch_tasks);
                const Dispatch push{vk::narrow(first + done), vk::narrow(count),
                                    vk::narrow(batch.maps.size()), vk::narrow(shifts), batch.lowest_shift,
                                    vk::narrow(first_start), vk::narrow(row_stride)};
                context_.run({}, [&](auto& receipt) { context_.dispatch(pipeline_, push, count, receipt); });
                const auto readback_started = vk::Clock::now();
                const auto bytes = count * sizeof(BlindWordMaximum);
                std::memcpy(result.data() + done, buffers_[2]->mapped, bytes);
                io.readback_seconds += seconds_since(readback_started);
                io.result_bytes += bytes;
                const auto refine_started = vk::Clock::now();
                for (std::size_t i = 0; i < count; ++i) {
                    auto& maximum = result[done + i];
                    vk::require(maximum.capped >= 0.f && maximum.capped <= 512.f &&
                                std::ranges::any_of(maximum.ties, [](auto bits) { return bits != 0; }),
                                "Vulkan FSK word search returned an invalid candidate mask");
                    refine_blind_word_maximum(batch, first + done + i, maximum);
                }
                io.refine_seconds += seconds_since(refine_started);
                done += count;
            }
            if (context_.local.vulkan_timed_submissions > initial_submissions)
                last_device_seconds_ = context_.local.vulkan_device_command_seconds - initial_seconds;
            last_io_ = io;
            return true;
        } catch (const std::exception& failure) {
            error = failure.what();
            return false;
        }
    }

private:
    void prepare_buffers(std::array<std::size_t, 3> bytes) {
        bool fits = true;
        for (std::size_t i = 0; i < bytes.size(); ++i)
            fits &= buffers_[i] && buffers_[i]->bytes >= bytes[i];
        if (fits) return;
        for (std::size_t i = 0; i < bytes.size(); ++i)
            if (buffers_[i]) bytes[i] = std::max(bytes[i], buffers_[i]->bytes);

        std::size_t reserved = 0;
        for (std::size_t i = 0; i < bytes.size(); ++i) {
            const auto quote = context_.shared->quote_buffer(bytes[i], i == 2);
            vk::require(quote.has_value(), "Vulkan FSK word-search buffer exceeds device limits");
            reserved = vk::add(reserved, *quote);
        }
        resident_bank_.reset();
        memory_placement_.clear();
        for (auto& buffer : buffers_) buffer.reset();
        context_.release_admission();
        vk::require(context_.try_admit(reserved), "Vulkan FSK word-search workspace unavailable");
        try {
            for (std::size_t i = 0; i < bytes.size(); ++i)
                buffers_[i] = std::make_unique<vk::Buffer>(context_, bytes[i], i == 2);
            const std::array bound{buffers_[0].get(), buffers_[1].get(), buffers_[2].get()};
            context_.bind(pipeline_, bound);
            memory_placement_ = describe_buffer("rows", *buffers_[0], false) + " | " +
                                describe_buffer("maps", *buffers_[1], false) + " | " +
                                describe_buffer("results", *buffers_[2], true);
        } catch (...) {
            for (auto& buffer : buffers_) buffer.reset();
            context_.release_admission();
            throw;
        }
    }

    std::string describe_buffer(const char* name, const vk::Buffer& buffer, bool host_reads) const {
        const auto& shared = *context_.shared;
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements(shared.device, buffer.handle, &requirements);
        const auto index = shared.memory_type(requirements.memoryTypeBits, host_reads);
        const auto& type = shared.memory.memoryTypes[index];
        const auto heap_flags = shared.memory.memoryHeaps[type.heapIndex].flags;
        return std::string(name) + " type=" + std::to_string(index) + " heap=" + std::to_string(type.heapIndex) +
            ((heap_flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) ? " device-local" : " host-local") +
            " memory-flags=" + std::to_string(type.propertyFlags);
    }

    void upload_power(std::span<const BlindPowerRow> power, std::size_t count, std::size_t row_stride) {
        auto* output = static_cast<float*>(buffers_[0]->mapped);
        const auto append = [&](const BlindPowerRow& row) {
            std::memcpy(output, row.capped.data(), bytes_per_row);
            output += bins_per_row;
        };
        if (row_stride == rows_per_tone) {
            for (const auto& row : power.first(count)) append(row);
        } else {
            // A narrow assignment touches just one group of consecutive rows
            // per tone. The other aperture phases cannot enter its scores.
            for (std::size_t tone = 0; tone < tones; ++tone)
                for (const auto& row : power.subspan(tone * rows_per_tone, row_stride)) append(row);
        }
    }

    std::size_t upload_maps(const BlindWordBatch& batch) {
        const auto maps = batch.maps;
        auto bank = batch.map_bank;
        if (bank && !bank->covers(maps)) bank.reset();
        if (bank && resident_bank_.lock() == bank) return 0;

        if constexpr (std::endian::native == std::endian::little) {
            std::memcpy(buffers_[1]->mapped, maps.data(), maps.size_bytes());
        } else {
            auto* packed = static_cast<std::uint32_t*>(buffers_[1]->mapped);
            for (const auto& map : maps)
                for (const auto& tone : map.bins)
                    for (std::size_t i = 0; i < tone.size(); i += 2)
                        *packed++ = std::uint32_t(tone[i]) | (std::uint32_t(tone[i + 1]) << 16);
        }
        resident_bank_ = bank;
        return maps.size_bytes();
    }

    vk::Context context_;
    vk::Pipeline pipeline_;
    std::array<std::unique_ptr<vk::Buffer>, 3> buffers_;
    std::weak_ptr<const BlindToneBank> resident_bank_;
    std::string memory_placement_;
    std::optional<double> last_device_seconds_;
    BlindWordGpuIo last_io_;
};

} // namespace
#endif

std::unique_ptr<BlindWordGpu> make_blind_word_gpu(std::string& error) {
    error.clear();
#if defined(MATRIX_HAVE_VULKAN)
    try {
        return std::make_unique<VulkanWordGpu>();
    } catch (const std::exception& failure) {
        error = failure.what();
    }
#else
    error = "Matrix was built without Vulkan word search";
#endif
    return {};
}

} // namespace matrix_detector_mockup
