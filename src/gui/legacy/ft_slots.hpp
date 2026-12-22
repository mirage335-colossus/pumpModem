#pragma once
#include "datapump/legacy/session.hpp"
#include <string>
#include <string_view>

namespace datapump::gui::legacy_ui {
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
                               std::chrono::system_clock::time_point now=std::chrono::system_clock::now()) {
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
