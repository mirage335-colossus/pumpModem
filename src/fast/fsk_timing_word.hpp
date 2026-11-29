#pragma once

#include "datapump/fast/profile.hpp"
#include "fsk_compatibility.hpp"
#include "fsk_timing_interval.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace datapump::fast::detail {
class SsbWorkPool;

struct FskTimingKnownSymbol {
    std::uint64_t nominal_tick=0;
    std::size_t sample_count=0;
    unsigned tone=0;
    bool ramp_up=false,ramp_down=false;
};
struct FskTimingWordWorkspace {
    bool qualified=false;
    std::string reason;
    std::size_t retained_bytes=0,common_bytes=0,per_lane_bytes=0,active_lanes=0,peak_bytes=0;
};
struct FskTimingWordResult {
    bool qualified=false;
    std::string reason;
    // One cell per inclusive integer origin, in increasing origin order.
    // score_lower bounds its representative POINT; score_upper bounds every
    // continuous origin in the cell. They are not uniform two-sided bounds.
    std::vector<FskTimingScoreCell> cells;
    std::vector<double> point_scores;
    unsigned rank=0;
    std::size_t known_symbol_count=0;
    std::uint64_t common_first_input_tick=0,common_past_input_tick=0;
    std::size_t workspace_bytes=0;
};

// Immutable known-word geometry. Measurement borrows actual input and the
// existing numerical worker pool; it owns neither receiver state nor stacks.
// Full ramp/count shapes remain owned by this word. Every clipped projector
// shares those weights explicitly, independent of the global weak shape cache.
// The numerical enclosure covers ORIGIN at one fixed supplied CFO. The outer
// caller retains complete CFO coverage, physical model-gap receipts and the
// finite-family/decision budget; this class cannot narrow those declarations.
class FskTimingWord {
public:
    FskTimingWord(const Profile&,const FskCompatibility&,
        std::span<const FskTimingKnownSymbol>,double common_offset_hz);
    ~FskTimingWord();
    FskTimingWord(FskTimingWord&&) noexcept;
    FskTimingWord& operator=(FskTimingWord&&) noexcept;
    FskTimingWord(const FskTimingWord&)=delete;
    FskTimingWord& operator=(const FskTimingWord&)=delete;
    FskTimingWordResult measure(std::span<const float> immutable_input,std::uint64_t input_first,
        std::int64_t origin_first,std::int64_t origin_last,std::uint64_t reference_nominal_tick,
        std::optional<std::uint64_t> common_past_input_tick={},std::stop_token stop={},SsbWorkPool* workers=nullptr) const;
    std::size_t workspace_bytes() const noexcept;
    static FskTimingWordWorkspace workspace_bound(const Profile&,const FskCompatibility&,
        std::size_t known_symbol_count,std::size_t origin_count,std::size_t common_sample_count,unsigned total_lanes);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::fast::detail
