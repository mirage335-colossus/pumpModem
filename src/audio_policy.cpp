#include "datapump/audio.hpp"
#include "datapump/station_clock.hpp"
#include <algorithm>
#include <chrono>
#include <thread>

namespace datapump::audio {
bool exclusive_supported() {
#if defined(_WIN32) && !defined(DATAPUMP_WINDOWS_WASAPI)
    return false;
#else
    return true;
#endif
}
bool utc_follow_supported() {
#if defined(DATAPUMP_TEST_UTC_CAPTURE_PROVIDER)
    // The profile fixture replaces native capture with a dated PCM provider.
    return true;
#elif defined(_WIN32)
    return false;
#else
    return true;
#endif
}
std::string default_device_description() {return "System default";}
double minimum_lead_seconds(){return detail::utc_playback_lead;}
void schedule_output(double epoch,std::stop_token stop) {
    if(detail::utc_playback_lead>0.) {
        if(stop.stop_requested())throw Error("transmission cancelled");
        if(!std::isfinite(epoch) || epoch<0)throw Error("invalid UTC output schedule");
        detail::utc_playback_epoch=static_cast<long double>(epoch);return;
    }
    const auto source=station_clock::endpoint();
    const auto epoch_id=source?source->epoch():0;
    const auto clock=[&] {
        if(station_clock::endpoint()!=source||(source&&source->epoch()!=epoch_id))
            throw Error("transmit clock changed while waiting");
        return station_clock::utc_now();
    };
    auto previous=clock();
    if(!std::isfinite(previous) || previous<0)throw Error("invalid transmit clock while waiting");
    for(;;) {
        if(stop.stop_requested())throw Error("transmission cancelled");
        const auto now=clock();if(now<previous)throw Error("transmit clock moved backwards while waiting");previous=now;
        const auto remaining=epoch-now;
        if(!std::isfinite(remaining) || remaining<-.25)throw Error("transmit clock missed the scheduled start");
        if(remaining<=0)return;
        std::this_thread::sleep_for(std::chrono::duration<double>(std::min(source?.0001:.01,remaining)));
    }
}
}
