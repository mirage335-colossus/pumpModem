#pragma once

#include "datapump/tuning.hpp"
#include <span>
#include <vector>

namespace datapump::gui {
// Full Fast dropdown order. Individual Fast profiles can restrict the list.
inline std::span<const tuning::SpreadPreset> fast_spread_presets() {
    static const auto presets=[] {
        const auto base=tuning::spread_presets();
        std::vector<tuning::SpreadPreset> result;
        result.reserve(base.size()+2);
        for(const auto& preset:base) {
            result.push_back(preset);
            if(preset.id=="none")result.push_back(tuning::fast_acoustic_worst_spread);
            if(preset.id=="hf-midlatitude-moderate")result.push_back(tuning::fast_hf_common_spread);
        }
        return result;
    }();
    return presets;
}
}
