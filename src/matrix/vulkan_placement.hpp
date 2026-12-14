#pragma once

#include "matrix/scoring.hpp"

#include <algorithm>
#include <functional>
#include <iterator>

namespace datapump::matrix::detail {

// Shift the starting device for concurrent receivers while preserving the
// discovery order between hardware classes. Measured routing can still
// choose any adapter each receiver opens.
template<class Adapters, class Projection = std::identity>
void rotate_vulkan_adapters(Adapters& adapters, unsigned rotation, Projection adapter = {}) {
    if (!rotation) return;
    const auto end = std::end(adapters);
    for (auto first = std::begin(adapters); first != end;) {
        const MatrixVulkanAdapter& preferred = std::invoke(adapter, *first);
        const auto last = std::find_if_not(first + 1, end, [&](const auto& entry) {
            const MatrixVulkanAdapter& candidate = std::invoke(adapter, entry);
            return preferred.integrated == candidate.integrated && preferred.local_bytes == candidate.local_bytes &&
                   preferred.name == candidate.name;
        });
        std::rotate(first, first + rotation % (last - first), last);
        first = last;
    }
}

} // namespace datapump::matrix::detail
