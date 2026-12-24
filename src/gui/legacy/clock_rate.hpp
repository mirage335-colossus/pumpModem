#pragma once

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>

#if defined(__linux__)
#include <time.h>
#endif

namespace datapump::gui::legacy_ui {

// A display-only comparison between the disciplined monotonic clock and
// Linux's raw oscillator clock. This never changes either clock.
class ClockRate {
public:
    using Clock=std::chrono::steady_clock;

    // Positive values mean steady_clock advances faster than MONOTONIC_RAW.
    // Reject invalid intervals and implausible discontinuities.
    static std::optional<double> estimate_ppm(std::int64_t raw_ns,
                                               std::int64_t steady_ns) noexcept {
        if(raw_ns<=0||steady_ns<=0)return {};
        const double ppm=(static_cast<double>(steady_ns)/static_cast<double>(raw_ns)-1.)*1e6;
        if(!std::isfinite(ppm)||std::abs(ppm)>2000.)return {};
        return ppm;
    }

    static std::string label(double ppm) {
        if(!std::isfinite(ppm)||std::abs(ppm)<100.)return {};
        char text[96];
        std::snprintf(text,sizeof text,"Host vs raw %+.0f ppm · recheck time after sync",ppm);
        return text;
    }

    // Call from an existing UI refresh. The comparison needs at least five
    // seconds to suppress read and scheduling jitter, and is restarted after
    // thirty seconds to remain responsive to changes in clock discipline.
    std::string update() {
#if defined(__linux__) && defined(CLOCK_MONOTONIC_RAW)
        const auto sample=read();
        if(!sample) {reset();return {};}
        if(!anchor_) {anchor_=sample;return {};}
        const auto steady=std::chrono::duration_cast<std::chrono::nanoseconds>(
            sample->steady-anchor_->steady).count();
        const auto raw=sample->raw_ns-anchor_->raw_ns;
        if(steady<=0||raw<=0||steady>35'000'000'000LL) {
            anchor_=sample;
            return {};
        }
        if(steady<5'000'000'000LL)return {};
        if(const auto ppm=estimate_ppm(raw,steady)) {
            if(steady>=30'000'000'000LL)anchor_=sample;
            return label(*ppm);
        }
        anchor_=sample;
#endif
        return {};
    }

    void reset() noexcept {anchor_.reset();}

private:
    struct Sample {
        std::int64_t raw_ns=0;
        Clock::time_point steady{};
    };

    static std::optional<Sample> read() noexcept {
#if defined(__linux__) && defined(CLOCK_MONOTONIC_RAW)
        const auto before=Clock::now();
        timespec raw{};
        if(clock_gettime(CLOCK_MONOTONIC_RAW,&raw)!=0||raw.tv_sec<0||
           raw.tv_nsec<0||raw.tv_nsec>=1'000'000'000L||
           raw.tv_sec>(INT64_MAX-raw.tv_nsec)/1'000'000'000LL)return {};
        const auto after=Clock::now();
        if(after<before||after-before>std::chrono::microseconds(50))return {};
        const auto sec=static_cast<std::int64_t>(raw.tv_sec);
        return Sample{sec*1'000'000'000LL+raw.tv_nsec,before+(after-before)/2};
#else
        return {};
#endif
    }

    std::optional<Sample> anchor_;
};

} // namespace datapump::gui::legacy_ui
