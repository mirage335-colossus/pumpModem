#pragma once
#include "ui_contract.hpp"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <optional>

namespace datapump::gui {
// The scrollbar measures seconds. The receiver owns the live pivot.
// Released previews use wall time, or the actual virtual station clock.
class SatelliteTimeline {
    struct Range {
        double now=0,first=0;
        int past() const {return static_cast<int>(std::ceil(now-first));}
    } range_;
    // Keep both ends still during a drag, even at 1000x simulation speed.
    std::optional<Range> drag_;
    std::optional<double> selected_;
    using Clock=std::chrono::steady_clock;
    Clock::time_point resumed_{};
    bool virtual_clock_=false;
public:
    static constexpr int ahead=24*60*60;
    bool playing() const {return selected_.has_value()&&!drag_;}
    // Physical-radio previews advance in whole wall seconds, carrying the
    // fraction across polls. Virtual previews advance only in update().
    bool advance(Clock::time_point wall=Clock::now()) {
        if(virtual_clock_||!playing()||wall<=resumed_)return false;
        const auto elapsed=std::chrono::duration_cast<std::chrono::seconds>(wall-resumed_);
        if(!elapsed.count())return false;
        resumed_+=elapsed;
        *selected_+=double(elapsed.count());
        return true;
    }
    void update(double now,double earliest,Clock::time_point wall=Clock::now(),bool virtual_clock=false) {
        if(virtual_clock_!=virtual_clock) {
            virtual_clock_=virtual_clock;
            resumed_=wall;
        }
        if(virtual_clock&&playing()&&now>=range_.now)*selected_+=now-range_.now;
        else advance(wall);
        if(now<range_.now)follow();
        range_={now,std::min(earliest,now)};
        if(drag_&&earliest<now&&drag_->now<earliest)drag_=range_;
        if(selected_&&*selected_<range_.first) {
            if(range_.first==now)selected_.reset();
            else if(drag_)selected_=range_.first;
            // During playback, retain the selected time even when the
            // receiver evicts old observations. Only geometry remains.
        }
    }
    void follow() {drag_.reset();selected_.reset();}
    std::optional<double> selection() const {return selected_;}
    double utc() const {return selected_.value_or(range_.now);}
    ui::ScrollPosition scroll() const {
        const auto axis=drag_.value_or(range_);
        const int pivot=axis.past(),maximum=pivot+ahead;
        // Quantize once from the same origin as the live marker. Rounding
        // the past and future separately makes a held cursor jitter by 1 s.
        const double position=selected_?std::ceil(*selected_-axis.first):pivot;
        return {static_cast<int>(std::clamp(position,0.,double(maximum))),maximum,maximum/32};
    }
    void seek(int position,bool dragging,Clock::time_point wall=Clock::now()) {
        if(dragging&&!drag_)drag_=range_;
        const auto axis=drag_.value_or(range_);
        const int pivot=axis.past();
        position=std::clamp(position,0,pivot+ahead);
        // Only an explicit seek to the receiver marker resumes following.
        // The receiver passing a playing preview never captures it.
        if(position==pivot)selected_.reset();
        else selected_=std::max(range_.first,position<pivot?
            axis.first+position:axis.now+(position-pivot));
        if(!dragging) {
            drag_.reset();
            resumed_=wall;
        }
    }
};
}
