#pragma once

#include "datapump/tuning.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <optional>
#include <string_view>

namespace datapump::gui {

// Only connected-radio profiles are eligible for prior calibration. RF
// presets for other stations remain useful as wider peer allowances.
struct RadioClass {
    const char *control,*id,*name,*connection,*baseband,*shift;
    // Direct receive capability for automated scans. Zero means unspecified.
    unsigned direct_rx_floor_hz=0;
};
inline constexpr RadioClass ic7100{"usb","ic-7100","IC-7100","IC-7100 USB","crystal","ic-7100",30000};
// Operator-tuned SSB receiver with a separate host capture clock. This is
// not a CI-V device or an additional prior-calibration target.
inline constexpr RadioClass ats_mini{"ats","ats-mini-v4","ATS Mini V4","ATS Mini V4 (unsupported)","crystal","cb-ssb"};
inline constexpr std::array radio_classes{ic7100};

struct OscillatorAccess {
    using Time=std::chrono::steady_clock::time_point;
    static constexpr auto lifetime=std::chrono::minutes(30);
    static bool recent(std::optional<Time> measured,Time now) {
        return measured&&now>=*measured&&now-*measured<lifetime;
    }
    // The registry describes a pair of radios. Calibration describes this end.
    static double local_ppm(std::string_view model) {
        const auto models=tuning::oscillator_presets();
        const auto preset=std::ranges::find(models,model,&tuning::OscillatorPreset::id);
        return preset==models.end()?0.:preset->clock_error_ppm/2;
    }
    double baseband_ppm,shift_ppm;
    explicit OscillatorAccess(const RadioClass& radio=ic7100):
        baseband_ppm(local_ppm(radio.baseband)),shift_ppm(local_ppm(radio.shift)) {}

    void improve(bool baseband,double ppm) {
        if(!std::isfinite(ppm)||ppm<=0)return;
        auto& limit=baseband?baseband_ppm:shift_ppm;
        for(const auto& radio:radio_classes) {
            const auto bound=local_ppm(baseband?radio.baseband:radio.shift);
            if(ppm<=bound)limit=std::min(limit,bound);
        }
    }
    void declare(std::string_view prior) {
        for(const auto& radio:radio_classes)if(prior==radio.id) {
            baseband_ppm=std::min(baseband_ppm,local_ppm(radio.baseband));
            shift_ppm=std::min(shift_ppm,local_ppm(radio.shift));
        }
    }
    bool permits(bool baseband,std::string_view id) const {
        // Neither exact zero error nor a shared reference follows from a fit.
        const auto models=tuning::oscillator_presets();
        const auto preset=std::ranges::find(models,id,&tuning::OscillatorPreset::id);
        return preset!=models.end()&&(!baseband||preset->baseband_supported)&&
            preset->clock_error_ppm>=2*(baseband?baseband_ppm:shift_ppm);
    }
};

// Positive sample error means a fast capture clock. A high LO lowers the
// observed USB beat and raises the LSB beat. AM and FM have no such offset.
struct ReceiverCorrection {
    double sample_ppm=0,shift_ppm=0;
    // A nonzero interval restricts a manually calibrated ALL/USB profile.
    unsigned usb_low=0,usb_high=0;
    double translation(double dial,std::string_view mode) const {
        if(usb_low&&(mode!="USB"||dial<usb_low||dial>usb_high))return 0;
        const double hz=shift_ppm*1e-6*dial;
        if(!std::isfinite(hz)||std::abs(hz)>2000)return 0;
        if(mode=="USB"||mode=="USB-D")return hz;
        if(mode=="LSB"||mode=="LSB-D")return -hz;
        return 0;
    }
};
}
