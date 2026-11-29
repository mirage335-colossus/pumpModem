#pragma once

#include "noise-cover.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace matrix_detector_mockup {

class ProcessingTelemetry;
class BlindWordSearch;

inline constexpr std::size_t blind_data_timing_step = 128;

struct BlindToneMap {
    std::array<std::array<std::uint16_t, 1024>, 64> bins;
};

// The acquisition schedule owns one immutable bank. Group-dependent row
// normalization may change even when these map entries are identical.
class BlindToneBank {
public:
    explicit BlindToneBank(std::vector<BlindToneMap> maps);
    std::span<const BlindToneMap> maps() const { return maps_; }
    const std::array<bool, 512>& native_bins() const { return native_bins_; }
    bool valid() const { return valid_; }
    bool covers(std::span<const BlindToneMap> maps) const {
        return maps.data() == maps_.data() && maps.size() == maps_.size();
    }

private:
    const std::vector<BlindToneMap> maps_;
    std::array<bool, 512> native_bins_{};
    bool valid_;
};

struct BlindDataPeak {
    std::size_t start{};
    unsigned ordinal_index{};
    int word{};
    double frequency_hz{};
    double score{};
};

// Search starts at first, then advances in 128-sample increments through last.
// Score is (sum of normalized, capped tone powers - 64) / 8. The scale
// refers to nominal white noise. Admission must account for the complete search.
std::optional<BlindDataPeak> search_blind_data(std::span<const IqSample> iq,
                                               std::span<const BlindToneMap> maps,
                                               std::size_t first, std::size_t last,
                                               double maximum_cfo_hz, ProcessingTelemetry* processing = nullptr,
                                               BlindWordSearch* word_search = nullptr,
                                               std::shared_ptr<const BlindToneBank> bank = {});

} // namespace matrix_detector_mockup
