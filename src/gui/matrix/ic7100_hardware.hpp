#pragma once
#include "ic7100_mixer.hpp"
#include "datapump/satellite/monitor.hpp"

namespace datapump::gui::matrix_ui {
// All three endpoints belong to the same station. Empty hooks select the
// native local devices. Tests supply an in-memory radio and paired audio.
struct SatelliteHardware {
    std::shared_ptr<satellite::Monitor> monitor;
    std::function<Ic7100Usb(std::string_view,std::string_view)> discover;
    std::function<Ic7100Playback(const Ic7100Usb&)> playback;

    bool native_mixer=false;
    // Tests may supply the observation clock along with the paired endpoints.
    std::function<double()> satellite_clock;
    // Independent of simulated UTC and system clock adjustments.
    std::function<std::chrono::steady_clock::time_point()> elapsed_clock;

    void use_local_defaults() {
        if(!discover)discover=[](std::string_view port,std::string_view serial) {
            if(virtual_radio::active())return virtual_ic7100_usb();
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
            return ic7100_usb(port,serial);
#else
            (void)port;(void)serial;
            return Ic7100Usb{{},{},{},{},"Direct USB control requires native Linux."};
#endif
        };
        if(!playback) {
            playback=ic7100_playback;
            native_mixer=true;
        }
    }
};
}
