#pragma once
#include "theme.hpp"
#include <chrono>
#include <optional>

namespace datapump::gui {
// A capture can report its stop more than once before real samples resume.
// Keep the earliest report and store only the final pixel height in history.
class WaterfallBreak {
public:
    using Clock=std::chrono::steady_clock;
    static constexpr unsigned height(Clock::duration gap) {
        return gap>=Clock::duration::zero()&&gap<std::chrono::seconds(1)
            ?1U:theme::waterfall_break_height;
    }
    static constexpr unsigned sample_gap(std::uint64_t missing,double rate_hz) {
        return missing>0&&missing<rate_hz?1U:theme::waterfall_break_height;
    }
    bool pending() const {return stopped_.has_value();}
    void start(Clock::time_point now) {if(!stopped_)stopped_=now;}
    void reset() {stopped_.reset();}
    unsigned finish(Clock::time_point now) {
        if(!stopped_)return 0;
        const auto pixels=height(now-*stopped_);
        reset();
        return pixels;
    }
private:
    std::optional<Clock::time_point> stopped_;
};
}
