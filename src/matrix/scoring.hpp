#pragma once

#include "datapump/execution_resources.hpp"
#include "datapump/matrix/modem.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace datapump::matrix::detail {

// 1024 normalized nonnegative powers per shared FFT aperture. At a nominal
// position p the oversampled FFT index is (2*(first_bin+p)+shift) modulo 1024.
inline constexpr unsigned projection_bins = 1024;
// Direct coherent device scoring supports bounded ordinary schedules up to
// the public coherent-core maximum. Keep gather-only CPU limits separate.
inline constexpr unsigned coherent_device_tone_limit = 2048;
struct Hypothesis {
    std::uint32_t first_row;
    std::uint32_t first_tone;  // Consecutive tone_count maps, 1024 words each.
    std::int32_t shift;
    std::uint32_t row_stride = 1; // First row plus slot times this stride.
    std::uint32_t first_bin_offset = 0;
};

// The receiver replaces this token before mutating its prepared position or
// phase spans. Other callers leave it empty and use exact content comparison.
struct MapBankStamp {};
// One immutable rolling-power table and its bin offsets for an onset.
struct RollingPowerStamp {};
struct MfskHistoryStamp {};
struct MfskPeak {
    float score{};
    std::uint32_t word{};
    float variance{};
};
struct MfskAddress {
    std::uint32_t code;
    unsigned clock;
    std::uint64_t row;
};
// Borrowed for one rebalanced round. Only complete spectral rows are
// published. The generation changes on every capture reset, even at zero.
struct MfskBatch {
    std::span<const std::byte> history;
    std::shared_ptr<const MfskHistoryStamp> stamp;
    std::uint64_t next_row{};
    unsigned capacity{}, positions{}, windows{};
    std::span<const MfskCode> codes;
    std::span<const MfskAddress> addresses;
    std::function<void(std::size_t, std::span<std::uint32_t>)> indices;
    std::shared_ptr<const MapBankStamp> map_bank;
};

struct ScoreBatch {
    std::span<const float> rows;
    std::span<const std::uint32_t> positions;
    std::span<const Hypothesis> hypotheses;
    unsigned tone_count;
    // Optional quarter-turn phase for each 1024-entry tone map. An absent
    // span means every tone has phase zero.
    std::span<const std::uint32_t> phases{};
    std::shared_ptr<const MapBankStamp> map_bank;
    // Optional circular shifts of the shared power row at each tone. The
    // hypothesis chooses a contiguous tone_count span from this table.
    std::span<const std::uint32_t> bin_offsets{};
    std::shared_ptr<const RollingPowerStamp> rolling_power{};
};

inline bool valid_bin_offsets(const ScoreBatch& batch, const Hypothesis& hypothesis) noexcept {
    return batch.bin_offsets.empty() ||
        (hypothesis.first_bin_offset <= batch.bin_offsets.size() &&
         batch.tone_count <= batch.bin_offsets.size() - hypothesis.first_bin_offset);
}

inline unsigned bin_offset(const ScoreBatch& batch, const Hypothesis& hypothesis, std::size_t tone) noexcept {
    return batch.bin_offsets.empty() ? 0 :
        batch.bin_offsets[std::size_t(hypothesis.first_bin_offset) + tone] & (projection_bins - 1);
}

struct Maximum {
    float score = 0;
    std::uint32_t word = 0;
    float mean = 0;
    float deviation = 0; // Population standard deviation across all 1024 word scores.
};

struct CoherentMaximum {
    float score = 0;
    std::uint32_t word = 0;
    unsigned window = 0;
    // Optional perturbation certificate. Infinity/false means the caller did
    // not provide an amplitude-error bound. When requested, this is an
    // outward-rounded upper bound on the support term over every rung.
    float matrix_support_upper = std::numeric_limits<float>::infinity();
    std::uint16_t matrix_scored = 0;
    std::uint16_t confirm_on_host = 0;
};

struct CoherentScoreBatch {
    std::span<const Sample> rows;
    std::span<const std::uint32_t> positions;
    std::span<const std::uint32_t> phases;
    std::span<const Hypothesis> hypotheses;
    unsigned tone_count;
    unsigned cells_per_tone;
    std::shared_ptr<const MapBankStamp> map_bank;
    // Maximum normalized complex-amplitude perturbation for the matrix path.
    // Zero leaves the optional score metadata disabled.
    float matrix_error_norm = 0;
    // A nonzero value selects hop-local coherent windows. The production
    // Vulkan path currently specializes the supported two-tone hop.
    unsigned tones_per_hop = 0;
    // Positive cutoff for guarded Vulkan scoring. Infinity is used by
    // callers interested in the raw device score.
    float confirmation_cutoff = std::numeric_limits<float>::infinity();
};

// Ascending slot order for each FP32 sum; use ascending word to break ties.
Maximum score_cpu(const ScoreBatch&, const Hypothesis&);

// Consecutive hypotheses of one start and address whose carrier shifts rise
// by one. Their word sums share every keyed map read.
struct ShiftRun {
    std::size_t first = 0, count = 0;
};
inline constexpr std::size_t shift_batch_minimum = 3;
std::vector<ShiftRun> shift_runs(std::span<const Hypothesis>, std::size_t limit = 32);
// Scores one run with results identical to score_cpu on each hypothesis.
// Runs that are short, long or not adjacent use that scorer directly.
void score_cpu_shifts(const ScoreBatch&, std::span<const Hypothesis> run, std::span<Maximum>);

struct DeviceScore {
    struct Assignment {
        std::array<std::uint8_t, 16> uuid{};
        std::string name;
        std::optional<execution::PciAddress> pci;
        std::size_t hypotheses{};
        double seconds{};
    };
    std::uint64_t row_bytes{}, map_bytes{}, result_bytes{};
    double upload_seconds{}, command_seconds{}, readback_seconds{}, refine_seconds{};
    std::vector<Assignment> assignments;
};

// A device session shares its batch with other processors. Before each
// dispatch tile it asks for its next hypotheses: a contiguous range of the
// batch no longer than the capacity it offers. An empty range ends the
// session. Without a claim the session scores the whole batch in order.
// A session may claim while it still finishes the range before on the host,
// so that this work overlaps the device's run of the new range. The device
// result of that range is then already read back and checked. When a session
// fails, its last two ranges count as unscored.
struct HypothesisRange {
    std::size_t first = 0, count = 0;
};

// Pieces in which a session runs one claimed range, so that the host's work
// on a piece overlaps the device's run of the next. Only the last piece's
// host work is left over, and every further piece costs one submission.
// With host and device seconds per hypothesis and the seconds one
// submission takes beyond the device's run, the sum of both is least at the
// square root of the overlapping time over one submission. An unmeasured
// cost gives one piece. The limit is low because a device also runs small
// dispatches less efficiently, which the submission time does not show.
inline constexpr std::size_t overlap_piece_limit = 4;
inline std::size_t overlap_pieces(std::size_t hypotheses, double host_seconds, double device_seconds,
                                  double submission_seconds) noexcept {
    if (!(host_seconds > 0) || !(device_seconds > 0) || !(submission_seconds > 0)) return 1;
    const double pieces = std::sqrt(double(hypotheses) * std::min(host_seconds, device_seconds) / submission_seconds);
    if (!(pieces >= 1.5)) return 1;
    const auto rounded = std::size_t(std::min(pieces, double(overlap_piece_limit)) + .5);
    return std::min(std::min(overlap_piece_limit, hypotheses), rounded);
}
using HypothesisClaim = std::function<HypothesisRange(std::size_t capacity)>;

class DeviceScorer {
public:
    virtual ~DeviceScorer() = default;
    virtual bool score_mfsk(const MfskBatch&, std::span<MfskPeak>, DeviceScore&,
                            std::string& error, const HypothesisClaim& = {}) {
        error = "Matrix device scorer does not implement coded MFSK batches";
        return false;
    }
    // One session on one adapter. Rows and maps are staged once, and every
    // range obtained from the claim is scored before the next request.
    virtual bool score(const ScoreBatch&, std::span<Maximum>, DeviceScore&, std::string& error,
                       const HypothesisClaim& claim = {}) = 0;
    virtual bool score_coherent(const CoherentScoreBatch&, std::span<CoherentMaximum>,
                                DeviceScore&, std::string& error, const HypothesisClaim& = {}) {
        error = "Matrix device scorer does not implement coherent batches";
        return false;
    }
    // Shared work has a host fallback and can leave a busy adapter alone.
    // A missing result here means no claims were taken.
    virtual std::optional<bool> try_score(const ScoreBatch& batch, std::span<Maximum> out, DeviceScore& receipt,
                                          std::string& error, const HypothesisClaim& claim) {
        return score(batch, out, receipt, error, claim);
    }
    virtual std::optional<bool> try_score_coherent(const CoherentScoreBatch& batch, std::span<CoherentMaximum> out,
                                                   DeviceScore& receipt, std::string& error,
                                                   const HypothesisClaim& claim) {
        return score_coherent(batch, out, receipt, error, claim);
    }
    // A session with changing row inputs leases the adapter before claiming
    // work, then scores each bounded batch against the leased device.
    virtual std::optional<bool> energy_session(bool, const std::function<bool(DeviceScorer&)>& work) {
        return work(*this);
    }
    virtual std::string name() const = 0;
    virtual std::optional<std::array<std::uint8_t, 16>> uuid() const { return {}; }
    virtual std::optional<execution::PciAddress> pci_address() const { return {}; }
};

struct MatrixVulkanAdapter {
    // Raw VkPhysicalDevice enumeration index accepted by Matrix-only factories.
    unsigned index = 0;
    std::array<std::uint8_t, 16> uuid{};
    std::string name;
    std::optional<execution::PciAddress> pci;
    bool integrated = false;
    std::uint64_t local_bytes = 0;
    bool renderer_capable = false;
};

// Lists physically compatible Matrix Vulkan devices in preferred order.
// Stable nonzero UUIDs identify adapters; software Vulkan devices are omitted.
std::vector<MatrixVulkanAdapter> matrix_vulkan_adapters(std::string& error);

// An absent physical device or unavailable build yields a reason and no scorer.
std::unique_ptr<DeviceScorer> make_device_scorer(std::string& error,
                                                std::optional<unsigned> physical_index = {});

} // namespace datapump::matrix::detail
