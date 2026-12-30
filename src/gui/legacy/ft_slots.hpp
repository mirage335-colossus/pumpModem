#pragma once
#include "datapump/legacy/session.hpp"
#include "datapump/legacy/monitor.hpp"
#include "datapump/virtual_radio/device.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace datapump::gui::legacy_ui {
// FT8 transmission starts can suggest a fractional clock correction. This
// relative estimate carries no date and requires explicit operator selection.
class Ft8Cue {
    using Clock=std::chrono::system_clock;
    struct Slot {
        Clock::time_point boundary;
        int correction_us;
    };
    std::array<Slot,5> slots_{};
    std::size_t size_=0;
    std::uint64_t segment_=0, samples_=0;
public:
    void reset() noexcept {size_=0;segment_=samples_=0;}
    std::optional<int> update(const legacy::MonitorSnapshot& snapshot,
                             Clock::time_point now=virtual_radio::now()) {
        using namespace std::chrono;
        if(!snapshot.active||snapshot.loss||snapshot.segment!=snapshot.capture_segment) {
            reset();return {};
        }
        if(segment_!=snapshot.segment||snapshot.sample_end<samples_)reset();
        segment_=snapshot.segment;samples_=snapshot.sample_end;
        // Order a bounded set of slots independently of the order in which
        // decoder workers delivered their detections. Multiple callers in
        // the same slot contribute only one estimate.
        std::array<Slot,5> incoming{};
        std::size_t n=0;
        for(const auto& hit:snapshot.detections) {
            if(hit.config.mode!=legacy::Mode::ft8||hit.config.historical_search||
               hit.observation||!hit.ft_start_utc)continue;
            const auto start=*hit.ft_start_utc;
            if(start>now||now-start>seconds(60))continue;
            const auto estimate=start-legacy::FtSlot::offset(legacy::Mode::ft8);
            const auto boundary=legacy::FtSlot::boundary_at(legacy::Mode::ft8,estimate+seconds(7)+milliseconds(500));
            const auto correction=duration_cast<microseconds>(boundary-estimate).count();
            if(correction < -1000000 || correction > 1000000)continue;
            bool duplicate=false;
            for(std::size_t i=0;i<size_;++i)duplicate|=slots_[i].boundary==boundary;
            for(std::size_t i=0;i<n;++i)duplicate|=incoming[i].boundary==boundary;
            if(duplicate)continue;
            if(n==incoming.size()) {
                auto oldest=std::min_element(incoming.begin(),incoming.end(),
                    [](const Slot& a,const Slot& b){return a.boundary<b.boundary;});
                if(boundary<=oldest->boundary)continue;
                *oldest={boundary,static_cast<int>(correction)};
            } else incoming[n++]={boundary,static_cast<int>(correction)};
        }
        std::sort(incoming.begin(),incoming.begin()+n,
            [](const Slot& a,const Slot& b){return a.boundary<b.boundary;});
        bool added=false;
        for(std::size_t i=0;i<n;++i) {
            if(size_&&incoming[i].boundary<=slots_[size_-1].boundary)continue;
            if(size_==slots_.size()) {
                std::move(slots_.begin()+1,slots_.end(),slots_.begin());--size_;
            }
            slots_[size_++]=incoming[i];added=true;
        }
        if(!added)return {};
        // Expire stale evidence before aggregating. At least three
        // independent slots are required, and their spread must be small.
        std::size_t first=0;
        while(first<size_&&now-slots_[first].boundary>seconds(75))++first;
        if(first) {
            std::move(slots_.begin()+first,slots_.begin()+size_,slots_.begin());
            size_-=first;
        }
        if(size_<3)return {};
        std::array<int,5> values{};
        for(std::size_t i=0;i<size_;++i)values[i]=slots_[i].correction_us;
        std::sort(values.begin(),values.begin()+size_);
        if(values[size_-1]-values[0]>250000)return {};
        return values[size_/2];
    }
};

// Display the UTC period boundary, never the ramp, decode or GUI poll time.
inline std::string ft_slot_label(legacy::Mode mode,std::chrono::system_clock::time_point boundary,
                                 std::string_view separator=":") {
    using namespace std::chrono;
    const auto time=hh_mm_ss{floor<milliseconds>(boundary-floor<days>(boundary))};
    const auto two=[](auto n){return (n<10?"0":"")+std::to_string(n);};
    const std::string sep(separator);
    return two(time.hours().count())+sep+two(time.minutes().count())+sep+two(time.seconds().count())+
        (time.subseconds().count()?".5Z ":"Z ")+
        (legacy::FtSlot::parity(mode,boundary)==legacy::FtParity::even?"even":"odd");
}

inline std::string ft_rx_label(const legacy::Detection& detection,bool current,
                               std::chrono::system_clock::time_point now=virtual_radio::now()) {
    using namespace std::chrono;
    using legacy::FtSlot;
    const auto mode=detection.config.mode;
    if(!detection.ft_start_utc)return "RX slot unknown  ";
    const auto estimate=*detection.ft_start_utc-FtSlot::offset(mode);
    // A small negative timing error belongs to the nearest period, not the
    // previous one. Leave ambiguous decodes visible without suggesting a slot.
    const auto boundary=FtSlot::boundary_at(mode,estimate+FtSlot::period(mode)/2);
    if(abs(estimate-boundary)>seconds(1))return "RX slot unknown  ";
    // The entire RX row passes through the restricted ASCII display filter.
    auto label="RX "+ft_slot_label(mode,boundary,"");
    if(current&&!detection.config.historical_search&&now>=*detection.ft_start_utc&&
       now<boundary+2*FtSlot::period(mode))
        label+=FtSlot::parity(mode,boundary)==legacy::FtParity::even?" / reply odd":" / reply even";
    return label+"  ";
}
}
