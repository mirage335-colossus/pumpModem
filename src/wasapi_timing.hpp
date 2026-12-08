#pragma once

#include "datapump/utc_timing.hpp"
#include <cstdint>

namespace datapump::audio::detail::wasapi {

constexpr std::uint64_t ticks_per_second=10'000'000;
constexpr std::uint64_t unix_filetime_epoch=116'444'736'000'000'000;

inline std::optional<FrameTimestamp> qpc_frame_timestamp(long double frame,
    std::uint64_t filetime_ticks,std::int64_t qpc_before,std::int64_t qpc_after,
    std::int64_t qpc_frequency,std::uint64_t observation_qpc_100ns,double system_clock_slew) noexcept {
    if(!std::isfinite(frame)||frame<0||filetime_ticks<unix_filetime_epoch||
       qpc_before<0||qpc_after<qpc_before||qpc_frequency<=0||!observation_qpc_100ns||
       !std::isfinite(system_clock_slew)||system_clock_slew<0||system_clock_slew>.001)
        return {};
    const auto before=static_cast<long double>(qpc_before)/qpc_frequency;
    const auto bracket=static_cast<long double>(qpc_after-qpc_before)/qpc_frequency;
    const auto observed=static_cast<long double>(observation_qpc_100ns)/ticks_per_second;
    const auto delta=observed-(before+bracket/2);
    // Subtract the large FILETIME epoch before converting to floating point.
    // MSVC long double has the same precision as double.
    const auto utc=static_cast<long double>(filetime_ticks-unix_filetime_epoch)/ticks_per_second+delta;
    const auto radius=static_cast<double>(bracket/2)+1.1e-6+system_clock_slew*static_cast<double>(std::abs(delta));
    return FrameTimestamp{frame,utc,observed,radius,radius+static_cast<double>(bracket/2)+2e-6,
        TimingQuality::bounded,0};
}

inline std::optional<TimePrediction> predict_render_frame(const FrameTimestamp& timestamp,
    std::uint32_t rate,std::uint64_t frame,double endpoint_uncertainty_seconds) noexcept {
    if(timestamp.quality!=TimingQuality::bounded||!rate||!std::isfinite(timestamp.frame)||timestamp.frame<0||
       !std::isfinite(timestamp.utc_seconds)||!std::isfinite(timestamp.uncertainty_seconds)||
       timestamp.uncertainty_seconds<0||!std::isfinite(endpoint_uncertainty_seconds)||endpoint_uncertainty_seconds<0)
        return {};
    constexpr double nominal_rate_radius=.001;
    const auto difference=(static_cast<long double>(frame)-timestamp.frame)/rate;
    const auto radius=timestamp.uncertainty_seconds+endpoint_uncertainty_seconds+1./rate+
        nominal_rate_radius*static_cast<double>(std::abs(difference));
    return TimePrediction{timestamp.utc_seconds+difference,radius,1./rate,
        TimingQuality::bounded,nominal_rate_radius};
}

inline std::optional<std::size_t> scheduled_render_offset(const TimePrediction& frontier,
    long double epoch,std::uint32_t rate,std::size_t period,double limit) noexcept {
    if(frontier.quality!=TimingQuality::bounded||!rate||!period||!std::isfinite(epoch)||
       !std::isfinite(frontier.utc_seconds)||!std::isfinite(frontier.uncertainty_seconds)||
       frontier.uncertainty_seconds<0||!std::isfinite(limit)||frontier.uncertainty_seconds>limit)
        return {};
    auto distance=(epoch-frontier.utc_seconds)*rate;
    const auto rounding=4*std::numeric_limits<long double>::epsilon()*rate*
        std::max(std::abs(epoch),std::abs(frontier.utc_seconds));
    if(!std::isfinite(distance)||rounding>=1||distance<-(1+rounding))return {};
    if(std::abs(distance-std::round(distance))<=rounding)distance=std::round(distance);
    if(distance>=period)return period;
    const auto offset=static_cast<std::size_t>(std::ceil(std::max(0.L,distance)));
    if(offset==period)return period;
    if(std::abs(static_cast<long double>(offset)-distance)/rate+frontier.uncertainty_seconds>limit)
        return {};
    return offset;
}

} // namespace datapump::audio::detail::wasapi
