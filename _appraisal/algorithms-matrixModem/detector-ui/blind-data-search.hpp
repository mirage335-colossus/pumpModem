#pragma once

#include "noise-cover.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace matrix_detector_mockup {

class ProcessingTelemetry;
class BlindWordSearch;

inline constexpr std::size_t blind_data_timing_step = 128;

struct BlindToneMap {
    std::array<std::array<std::uint16_t, 1024>, 64> bins;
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
                                               BlindWordSearch* word_search = nullptr);

} // namespace matrix_detector_mockup
