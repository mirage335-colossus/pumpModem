#include "fast/completion.hpp"

#include <iostream>
#include <stdexcept>

namespace {
using datapump::fast::detail::CompletionWatch;
using Lock = CompletionWatch::Lock;
constexpr std::uint32_t rate = 48000;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void continuous_absence() {
    CompletionWatch watch(rate);
    require(!watch.observe(200ULL * rate, Lock::unlocked), "Unlocked idle receiver ended a nonexistent transfer");
    constexpr std::uint64_t edge = 997;
    watch.arm(edge);
    require(!watch.observe(edge + 45ULL * rate - 1, Lock::unlocked), "Fallback ended one sample early");
    require(watch.observe(edge + 45ULL * rate, Lock::unlocked), "45 seconds of observed absence did not end reception");
}

void activity_breaks_absence() {
    CompletionWatch watch(rate);
    watch.arm(0);
    require(!watch.observe(44ULL * rate, Lock::unlocked), "Ended before a plausible continuation");
    require(!watch.observe(45ULL * rate, Lock::possible), "Plausible address-independent activity ended reception");
    require(!watch.observe(90ULL * rate - 1, Lock::unlocked), "Earlier absence carried across physical activity");
    require(watch.observe(90ULL * rate, Lock::unlocked), "Long degraded episode failed to end");
}

void recurrent_loss() {
    CompletionWatch watch(rate);
    watch.arm(0);
    std::uint64_t tick = 0;
    for (unsigned i = 0; i < 89; ++i) {
        tick += 3 * rate / 4;
        require(!watch.observe(tick, Lock::possible), "Degraded reception ended before 90 seconds");
        tick += rate / 4;
        require(!watch.observe(tick, Lock::locked), "A brief confirmation ended reception early");
    }
    require(!watch.observe(90ULL * rate - 1, Lock::possible), "90-second policy ended one sample early");
    require(watch.observe(90ULL * rate, Lock::possible), "Predominantly unlocked reception did not end at 90 seconds");

    watch.arm(0);
    for (unsigned i = 0; i < 9; ++i) {
        require(!watch.observe((10ULL * i + 8) * rate, Lock::possible), "Intermittent reception ended before 90 seconds");
        require(!watch.observe((10ULL * i + 10) * rate, Lock::locked),
                "The degraded deadline ended reception during a confirmed lock");
    }
    require(watch.observe(90ULL * rate + 1, Lock::possible),
            "Two-second locks reset the mostly-unlocked deadline");
}

void recovery_and_rolling_majority() {
    CompletionWatch watch(rate);
    watch.arm(0);
    std::uint64_t tick = 0;
    const auto second = [&](std::uint32_t unconfirmed) {
        tick += unconfirmed;
        if (watch.observe(tick, Lock::possible)) return true;
        tick += rate - unconfirmed;
        return watch.observe(tick, Lock::locked);
    };
    for (unsigned i = 0; i < 100; ++i)
        require(!second(rate / 2), "An exactly half-locked window ended reception");
    require(!second(3 * rate / 4), "A short lock did not defer the degraded deadline");
    require(watch.observe(++tick, Lock::possible), "Early lock history hid a new predominantly unlocked 90 seconds");

    watch.arm(tick);
    for (unsigned i = 0; i < 120; ++i)
        require(!second(rate / 4), "Mostly locked reception ended");
    require(!watch.observe(tick + 45ULL * rate - 1, Lock::unlocked),
            "Uncertain apertures from healthy reception shortened a later absence");
    require(watch.observe(tick + 45ULL * rate, Lock::unlocked), "Full loss of lock did not complete after recovery");

    watch.arm(0);
    require(!watch.observe(89ULL * rate, Lock::possible), "Ended before sustained recovery");
    require(!watch.observe(90ULL * rate, Lock::locked), "A deadline ended reception during a confirmed lock");
    require(watch.observe(90ULL * rate + 1, Lock::possible), "One second of lock erased a predominantly unlocked window");
    watch.arm(0);
    require(!watch.observe(80ULL * rate, Lock::possible), "Unconfirmed activity ended before 90 seconds");
    require(!watch.observe(125ULL * rate, Lock::locked), "A large block of renewed lock ended reception");
    require(!watch.observe(169ULL * rate, Lock::unlocked), "Sustained recovery kept old loss-of-lock evidence");
    watch.arm(0);
    require(!watch.observe(40ULL * rate, Lock::possible), "Ended before a recovered transmission");
    require(!watch.observe(85ULL * rate, Lock::locked), "Sustained recovery failed to clear the degraded window");
    require(!watch.observe(160ULL * rate, Lock::possible), "A previous loss episode expired after a fresh lock");
    watch.interrupt();
    require(!watch.observe(300ULL * rate, Lock::unlocked), "An input discontinuity supplied completion evidence");

    watch.arm(0);
    require(!watch.observe(1ULL * rate, Lock::possible), "Short uncertainty ended reception");
    require(!watch.observe(44ULL * rate, Lock::locked), "Confirmed lock ended reception");
    require(!watch.observe(45ULL * rate, Lock::possible), "New uncertainty ended reception too soon");
    require(!watch.observe(90ULL * rate - 1, Lock::possible), "90-second deadline ended one sample early");
    require(watch.observe(90ULL * rate, Lock::possible), "Earlier lock cleared a current loss-of-lock episode");
}
} // namespace

int main() try {
    continuous_absence();
    activity_breaks_absence();
    recurrent_loss();
    recovery_and_rolling_majority();
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
