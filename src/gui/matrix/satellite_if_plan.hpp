#pragma once

#include "datapump/receive_tuning.hpp"
#include "datapump/satellite/catalog.hpp"
#include "satellite_acquisition.hpp"

#include <algorithm>

namespace datapump::gui::matrix_ui {

struct MatrixIfPlan {
    double shift_hz=0; // Digital search centre relative to the predicted RF centre.
    audio::IfBand band; // Relative to that search centre, independent of the VFO.

    // The Cedar Park FM FIL1 sweep reaches about -3 dB at +6.8 kHz.
    // Raising the VFO lowers the signal in the real 12 kHz IF. Move only
    // the part of the guarded grid that would cross the upper shoulder.
    // At full width the lower edge is still inside the observed -8.5 kHz.
    double dial_bias_hz() const {
        constexpr double tracking_guard=500., upper_shoulder=6800.;
        return std::max(0.,band.high+band.half_span+tracking_guard-upper_shoulder);
    }

    struct Tuning { double radio_hz, model_hz; };
    Tuning tune(double predicted_rf,std::optional<double> learned,
                const MatrixReceiveReference::ReceiverShift& correction,std::string_view serial) const {
        const double bias=dial_bias_hz();
        const auto dial=MatrixReceiveReference::tune(predicted_rf+shift_hz+bias,learned,true,correction,serial);
        // Model minus acknowledged dial drives the first mixer. Undo the
        // placement bias there, keeping the original search grid and prior.
        return {dial.radio,dial.continuous-bias};
    }
};

// Residual downlink after Doppler, operator trim and local receiver calibration.
// Offsets are capture priors, never changes to the public channel or uplink.
// Keep a whole DATA grid and tuning reserve inside the guarded ±7.5 kHz IF.
inline MatrixIfPlan matrix_if_plan(const satellite::Mode& m,double thermal_hz,
                                   double prediction_hz,bool centered) {
    double shift=0, radius=3000, prior=0;
    switch(m.norad) {
    case 44909: break; // RS-44 already has a separate measured RX correction.
    case 43803: radius=3500;prior=-1700;break;
    case 39444: shift=5300;radius=5800;prior=thermal_hz;break;
    case 7530: radius=m.inverting?3600:2500;break;
    case 44881: radius=2500;break; // No confirmed TO-108 carrier offset.
    case 43700: radius=1500;break; // Local converter error remains possible.
    case 24278: shift=2000;radius=4000;break;
    case 101101: radius=3000;prior=-500;break;
    case 25544: radius=2500;break;
    case 27607: shift=-4000;radius=6000;prior=-4000;break;
    }
    if(centered) {shift=0;prior=0;}
    radius=std::min(6000.,radius+std::max(0.,prediction_hz));
    return {shift,{-radius,radius,prior-shift,m.matrix_fm_audio()?500.:1000.,m.norad==44881}};
}

} // namespace datapump::gui::matrix_ui
