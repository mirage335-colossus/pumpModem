#pragma once

#include "datapump/execution_resources.hpp"
#include "datapump/matrix/modem.hpp"

#include <memory>
#include <optional>
#include <span>
#include <string>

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
};

// The receiver replaces this token before mutating its prepared position or
// phase spans. Other callers leave it empty and use exact content comparison.
struct MapBankStamp {};

struct ScoreBatch {
    std::span<const float> rows;
    std::span<const std::uint32_t> positions;
    std::span<const Hypothesis> hypotheses;
    unsigned tone_count;
    // Optional quarter-turn phase for each 1024-entry tone map. An absent
    // span means every tone has phase zero.
    std::span<const std::uint32_t> phases{};
    std::shared_ptr<const MapBankStamp> map_bank;
};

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
};

struct CoherentScoreBatch {
    std::span<const Sample> rows;
    std::span<const std::uint32_t> positions;
    std::span<const std::uint32_t> phases;
    std::span<const Hypothesis> hypotheses;
    unsigned tone_count;
    unsigned cells_per_tone;
    std::shared_ptr<const MapBankStamp> map_bank;
};

// Ascending slot order for each FP32 sum; use ascending word to break ties.
Maximum score_cpu(const ScoreBatch&, const Hypothesis&);

struct DeviceScore {
    std::uint64_t row_bytes{}, map_bytes{}, result_bytes{};
    double upload_seconds{}, command_seconds{}, readback_seconds{}, refine_seconds{};
};

class DeviceScorer {
public:
    virtual ~DeviceScorer() = default;
    virtual bool score(const ScoreBatch&, std::span<Maximum>, DeviceScore&, std::string& error) = 0;
    virtual bool score_coherent(const CoherentScoreBatch&, std::span<CoherentMaximum>,
                                DeviceScore&, std::string& error) {
        error = "Matrix device scorer does not implement coherent batches";
        return false;
    }
    virtual std::string name() const = 0;
    virtual std::optional<std::array<std::uint8_t, 16>> uuid() const { return {}; }
    virtual std::optional<execution::PciAddress> pci_address() const { return {}; }
};

// An absent physical device or unavailable build yields a reason and no scorer.
std::unique_ptr<DeviceScorer> make_device_scorer(std::string& error);

} // namespace datapump::matrix::detail
