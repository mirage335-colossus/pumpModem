#include "word-search.hpp"

#if defined(MATRIX_HAVE_VULKAN)
#include "triad_vulkan_core.hpp"
#include "matrix-word-search-spirv.hpp"

#include <algorithm>
#include <array>
#include <bit>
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
constexpr std::size_t tone_rows = 4 * (64 - 1);
constexpr std::size_t dispatch_tasks = 4096;
constexpr std::size_t workspace_limit = 64 * vk::mib;

struct Dispatch {
    std::uint32_t first;
    std::uint32_t count;
    std::uint32_t ordinals;
    std::uint32_t shifts;
    std::int32_t lowest_shift;
};
static_assert(sizeof(Dispatch) == 20);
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

class VulkanWordGpu final : public BlindWordGpu {
public:
    VulkanWordGpu()
        : context_(open_device(), vk::DescriptorPoolShape{1, 3}),
          pipeline_(context_, vk::Spirv(std::begin(matrix_gather_spirv),
                                       std::end(matrix_gather_spirv)), 3, sizeof(Dispatch)) {}

    std::string device_name() const override { return context_.shared->properties.deviceName; }
    std::optional<double> last_device_command_seconds() const override { return last_device_seconds_; }

    bool score(const BlindWordBatch& batch, std::size_t first, std::span<BlindWordMaximum> result,
               std::string& error) override {
        error.clear();
        last_device_seconds_.reset();
        if (result.empty()) return true;
        try {
            vk::require(batch.lowest_shift >= -512 && batch.highest_shift <= 511 &&
                        batch.lowest_shift <= batch.highest_shift && !batch.maps.empty(),
                        "Vulkan FSK word-search shift or ordinal range is invalid");
            const auto shifts = static_cast<std::size_t>(batch.highest_shift - batch.lowest_shift + 1);
            const auto tasks = vk::mul(vk::mul(batch.start_count, batch.maps.size()), shifts);
            const auto rows = vk::add(batch.start_count, tone_rows);
            vk::require(tasks <= UINT32_MAX && first <= tasks && result.size() <= tasks - first &&
                        rows <= batch.power.size(), "Vulkan FSK word-search extent is invalid");
            const auto power_bytes = vk::mul(rows, bins_per_row * sizeof(float));
            const auto result_bytes = std::min(result.size(), dispatch_tasks) * sizeof(BlindWordMaximum);
            prepare_buffers({power_bytes, batch.maps.size_bytes(), result_bytes});

            auto* power = static_cast<float*>(buffers_[0]->mapped);
            for (const auto& row : batch.power.first(rows)) {
                std::memcpy(power, row.capped.data(), bins_per_row * sizeof(float));
                power += bins_per_row;
            }
            upload_maps(batch.maps);

            const auto initial_submissions = context_.local.vulkan_timed_submissions;
            const auto initial_seconds = context_.local.vulkan_device_command_seconds;
            for (std::size_t done = 0; done < result.size();) {
                const auto count = std::min(result.size() - done, dispatch_tasks);
                const Dispatch push{vk::narrow(first + done), vk::narrow(count),
                                    vk::narrow(batch.maps.size()), vk::narrow(shifts), batch.lowest_shift};
                context_.run({}, [&](auto& receipt) { context_.dispatch(pipeline_, push, count, receipt); });
                std::memcpy(result.data() + done, buffers_[2]->mapped, count * sizeof(BlindWordMaximum));
                for (std::size_t i = 0; i < count; ++i) {
                    auto& maximum = result[done + i];
                    vk::require(maximum.capped >= 0.f && maximum.capped <= 512.f &&
                                std::ranges::any_of(maximum.ties, [](auto bits) { return bits != 0; }),
                                "Vulkan FSK word search returned an invalid candidate mask");
                    refine_blind_word_maximum(batch, first + done + i, maximum);
                }
                done += count;
            }
            if (context_.local.vulkan_timed_submissions > initial_submissions)
                last_device_seconds_ = context_.local.vulkan_device_command_seconds - initial_seconds;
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
        for (auto& buffer : buffers_) buffer.reset();
        context_.release_admission();
        vk::require(context_.try_admit(reserved), "Vulkan FSK word-search workspace unavailable");
        try {
            for (std::size_t i = 0; i < bytes.size(); ++i)
                buffers_[i] = std::make_unique<vk::Buffer>(context_, bytes[i], i == 2);
            const std::array bound{buffers_[0].get(), buffers_[1].get(), buffers_[2].get()};
            context_.bind(pipeline_, bound);
        } catch (...) {
            for (auto& buffer : buffers_) buffer.reset();
            context_.release_admission();
            throw;
        }
    }

    void upload_maps(std::span<const BlindToneMap> maps) {
        if constexpr (std::endian::native == std::endian::little) {
            std::memcpy(buffers_[1]->mapped, maps.data(), maps.size_bytes());
        } else {
            auto* packed = static_cast<std::uint32_t*>(buffers_[1]->mapped);
            for (const auto& map : maps)
                for (const auto& tone : map.bins)
                    for (std::size_t i = 0; i < tone.size(); i += 2)
                        *packed++ = std::uint32_t(tone[i]) | (std::uint32_t(tone[i + 1]) << 16);
        }
    }

    vk::Context context_;
    vk::Pipeline pipeline_;
    std::array<std::unique_ptr<vk::Buffer>, 3> buffers_;
    std::optional<double> last_device_seconds_;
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
