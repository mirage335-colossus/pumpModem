#include "wasapi_timing.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace datapump::audio;
using namespace datapump::audio::detail::wasapi;

void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}

constexpr auto filetime=134'444'736'001'250'000ULL; // Unix UTC 1,800,000,000.125
constexpr auto qpc_frequency=24'000'000;
constexpr auto qpc_before=1'800'000'000;
constexpr auto qpc_after=qpc_before+480; // 20 microseconds
constexpr auto packet_qpc=749'980'000ULL; // 74.998 seconds in 100 ns units
constexpr double start_limit=.12;

void frame_timestamps() {
    const auto stamp=qpc_frame_timestamp(1234.5L,filetime,qpc_before,qpc_after,qpc_frequency,packet_qpc,.001);
    check(stamp.has_value(),"valid QPC observation was rejected");
    check(stamp->frame==1234.5L&&stamp->quality==TimingQuality::bounded,
        "QPC sample position or quality changed");
    check(std::abs(stamp->steady_seconds-74.998L)<1e-10L&&
          std::abs(stamp->utc_seconds-1'800'000'000.12299L)<5e-7L,
        "FILETIME or QPC units are incorrect");
    check(std::abs(stamp->uncertainty_seconds-13.11e-6)<1e-12&&
          stamp->clock_read_uncertainty_seconds>=stamp->uncertainty_seconds+10e-6,
        "QPC uncertainty omitted the UTC bracket or clock slew");

    check(!qpc_frame_timestamp(0,filetime,qpc_after,qpc_before,qpc_frequency,packet_qpc,.001)&&
          !qpc_frame_timestamp(0,filetime,qpc_before,qpc_after,0,packet_qpc,.001)&&
          !qpc_frame_timestamp(0,filetime,qpc_before,qpc_after,qpc_frequency,0,.001)&&
          !qpc_frame_timestamp(0,0,qpc_before,qpc_after,qpc_frequency,packet_qpc,.001),
        "invalid clock observation produced a timestamp");
}

void render_timing(std::uint32_t rate) {
    const auto stamp=qpc_frame_timestamp(rate,filetime,qpc_before,qpc_after,qpc_frequency,packet_qpc,.001);
    check(stamp.has_value(),"render observation was rejected");
    constexpr double endpoint_radius=.05;
    const auto period=rate/20;
    const auto frontier=predict_render_frame(*stamp,rate,rate+period,endpoint_radius);
    check(frontier.has_value(),"queued frame projection was rejected");
    check(std::abs(frontier->utc_seconds-(stamp->utc_seconds+.05L))<5e-7L&&
          std::abs(frontier->seconds_per_frame-1./rate)<1e-13,
        "queued frame projection used the wrong hardware rate");
    const auto expected_radius=stamp->uncertainty_seconds+endpoint_radius+1./rate+.00005;
    check(std::abs(frontier->uncertainty_seconds-expected_radius)<1e-12,
        "queued frame projection dropped endpoint or extrapolation uncertainty");
    const auto post_start_projection=predict_render_frame(*stamp,rate,rate-period,endpoint_radius);
    check(post_start_projection&&
          std::abs(post_start_projection->utc_seconds-(stamp->utc_seconds-.05L))<5e-7L&&
          std::abs(post_start_projection->uncertainty_seconds-expected_radius)<1e-12,
        "post-start projection could not verify an already presented frame");

    const auto at_offset=[&](long double offset) {
        return scheduled_render_offset(*frontier,frontier->utc_seconds+offset/rate,rate,period,start_limit);
    };
    check(at_offset(0)==0&&at_offset(17)==17,
        "exact scheduled frame boundaries picked the wrong sample");
    check(at_offset(16.75L)==17&&at_offset(17.25L)==18,
        "fractional scheduled start did not choose the first eligible sample");
    check(at_offset(period-.25L)==period&&at_offset(period)==period&&at_offset(period+1.L)==period,
        "start outside the current period did not preserve a silence-only buffer");
    check(at_offset(-.5L)==0&&!at_offset(-2),
        "render scheduler did not reject a missed start beyond the one-frame tolerance");

    auto over_budget=*frontier;
    over_budget.uncertainty_seconds=start_limit-.5/rate;
    check(!scheduled_render_offset(over_budget,frontier->utc_seconds+.25L/rate,rate,period,start_limit),
        "render scheduler omitted the sub-frame rounding error from its budget");
    over_budget.uncertainty_seconds=start_limit+.001;
    check(!scheduled_render_offset(over_budget,frontier->utc_seconds,rate,period,start_limit),
        "over-budget device projection was accepted");
    check(!predict_render_frame(*stamp,0,rate,endpoint_radius)&&
          !predict_render_frame(*stamp,rate,rate,std::numeric_limits<double>::infinity())&&
          !scheduled_render_offset(*frontier,frontier->utc_seconds,rate,0,start_limit),
        "invalid render geometry was accepted");
}
} // namespace

int main() {
    try {
        frame_timestamps();
        render_timing(44100);
        render_timing(48000);
        std::cout<<"WASAPI clock mapping and scheduled rendering checks passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
