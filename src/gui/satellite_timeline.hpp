#pragma once
#include "ui_contract.hpp"
#include <algorithm>
#include <cmath>
#include <optional>

namespace datapump::gui {
// The map cursor is an absolute UTC instant. Only the owner of the radio
// or simulation clock can advance "now". The scrollbar measures seconds.
class SatelliteTimeline {
    struct Range {
        double now=0,first=0;
        int past() const {return static_cast<int>(std::ceil(now-first));}
    } range_;
    // Keep both ends still during a drag, even at 1000x simulation speed.
    std::optional<Range> drag_;
    std::optional<double> selected_;
public:
    static constexpr int ahead=24*60*60;
    void update(double now,double earliest) {
        if(now<range_.now)follow();
        range_={now,std::min(earliest,now)};
        if(drag_&&earliest<now&&drag_->now<earliest)drag_.reset();
        if(selected_&&*selected_<range_.first) {
            if(range_.first==now)selected_.reset();
            else selected_=range_.first;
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
        const int position=selected_?static_cast<int>(std::ceil(*selected_-axis.first)):pivot;
        return {std::clamp(position,0,maximum),maximum,maximum/32};
    }
    void seek(int position,bool dragging) {
        if(dragging&&!drag_)drag_=range_;
        const auto axis=drag_.value_or(range_);
        const int pivot=axis.past();
        position=std::clamp(position,0,pivot+ahead);
        if(position==pivot)selected_.reset();
        else selected_=std::max(range_.first,position<pivot?
            axis.first+position:axis.now+(position-pivot));
        if(!dragging)drag_.reset();
    }
};
}
