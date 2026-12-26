#pragma once

#include "datapump/legacy/monitor.hpp"
#include "datapump/satellite/orbit.hpp"

#include <optional>
#include <span>
#include <string>
#include <memory>

namespace datapump::gui::tunnel_ui {

// A full, verified terrestrial time code. `utc` is whole Unix UTC seconds at
// the decoder's observation instant; `ms` is the signed correction to add to
// the host clock at that same instant. No clock adjustment is performed here.
struct TimeFix {
    double utc=0;
    int ms=0;
    // Stable transmitter/service ID, shared by aliases and frequencies:
    // 1 WWV/WWVH, 2 WWVB, 3 DCF77, 4 MSF, 5 JJY, 6 MIKES, 7 BPC,
    // 8 ALS162, 9 RBU/RTZ, 10 PCSK225.
    unsigned source=0;
    unsigned frequency_hz=0; // Original RF, before audio offset or conversion.
};

// Phase-only VLF observation. This never claims an absolute UTC second. The
// marker must be repeated consistently and `phase_ms` is modulo one second.
struct VlfTick {
    unsigned converter_id=0; // 1 = 10 MHz, 2 = 125 MHz; 0 means disabled.
    unsigned frequency_hz=0; // Original VLF transmitter frequency.
    int phase_ms=0;          // Signed correction to add, [-500, 500] ms.
    double host_utc=0;       // Host Unix UTC at the detected marker edge.
};

// Small inter-pass scheduler around the same bounded native Legacy calendar
// decoder used by Legacy Modem. It consumes USB-D audio only; it has no radio,
// filesystem, network, or system-clock side effects.
class TimeScan {
public:
    TimeScan();
    ~TimeScan();
    TimeScan(const TimeScan&)=delete;
    TimeScan& operator=(const TimeScan&)=delete;

    // Return a USB dial only when the supplied idle interval can fit the
    // remaining visit. Frequencies below 30 kHz are excluded for IC-7100-class
    // USB-D reception. No value means yield to the protected satellite window.
    std::optional<double> dial(double host_utc,double idle_seconds,
                               satellite::Site station);
    // `first_host_utc` is Unix UTC seconds at pcm[0]. PCM is 48 kHz mono USB-D.
    // discontinuity discards incomplete code state before consuming this block.
    std::optional<TimeFix> consume(double first_host_utc,std::span<const float> pcm,
                                   bool discontinuity);
    // Select an explicit external converter. Zero disables VLF scans.
    void vlf_converter(unsigned offset_hz);
    std::optional<VlfTick> take_vlf_tick();
    void pause();
    void reset();
    std::string status() const;
    // Decoder progress for pacing recorded (accelerated) input.
    double processed_seconds() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::gui::tunnel_ui
