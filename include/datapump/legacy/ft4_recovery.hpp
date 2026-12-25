#pragma once

#include <memory>
#include <span>
#include <string>
#include <vector>

namespace datapump::legacy {

// Independent of the scan's orbit prediction. rf_hz is the received RF of
// tone zero at the estimated beginning of the FT4 or FT8 waveform.
// symbols counts distinct DATA positions (87 in FT4, 58 in FT8).
// An empty message denotes an unverified hypothesis, never a station ID.
struct Ft4Evidence {
    double utc=0,rf_hz=0,drift_hz_s=0;
    unsigned symbols=0,observations=0;
    std::string message;
    // For a join only, the oldest raw burst and its measured tone-zero RF.
    // The ordinary fields refer to the newest burst. Never refresh the
    // oldest timestamp when appending a partial repeat.
    double first_utc=0,first_rf_hz=0;
    static constexpr double maximum_span=180.;
    // Content can be reconstructed across stations. That alone must
    // never create a range-rate measurement between different sites.
    bool ft8=false;
    bool path_consistent=true;
    double first_drift_hz_s=0;
    unsigned data_symbols() const {return ft8?58:87;}
    unsigned checked_symbols() const {return ft8?31:46;}
    double slot_seconds() const {return ft8?15.:7.5;}
};

// Merge an independently decoded frame from this capture only. Matching
// text cannot transfer its support to another site's RF trajectory.
void merge_ftx_frame(std::vector<Ft4Evidence>& hits,Ft4Evidence frame);

class Ft4Recovery {
public:
    Ft4Recovery();
    ~Ft4Recovery();
    Ft4Recovery(Ft4Recovery&&) noexcept;
    Ft4Recovery& operator=(Ft4Recovery&&) noexcept;
    void reset();
    // One uninterrupted 8 kHz real USB capture, up to 16 s. Keep a
    // single owner, off the audio callback. Reset on receiver/clock change.
    std::vector<Ft4Evidence> analyze(std::span<const float> pcm,double start_utc,
                                     double usb_dial_hz,unsigned target,bool include_ft8=false);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
