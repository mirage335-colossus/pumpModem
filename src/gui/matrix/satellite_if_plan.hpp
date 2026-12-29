#pragma once

#include "datapump/receive_tuning.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/if_acquisition.hpp"
#include "satellite_acquisition.hpp"

namespace datapump::gui::matrix_ui {

struct MatrixIfPlan {
    double shift_hz=0; // Digital search centre relative to the predicted RF centre.
    audio::IfBand band; // Relative to that search centre, independent of the VFO.

    double dial_bias_hz() const {
        return satellite::IfAcquisition{shift_hz,band}.dial_bias_hz();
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

// Matrix's public plan name and tuner geometry remain here. The satellite
// lookup and IC-7100 IF placement are shared with Legacy in the satellite API.
inline MatrixIfPlan matrix_if_plan(const satellite::Mode& m,double thermal_hz,
                                   double prediction_hz,bool centered,bool beacon=false) {
    const auto common=satellite::if_acquisition(m,thermal_hz,prediction_hz,centered,beacon);
    return {common.shift_hz,common.band};
}

} // namespace datapump::gui::matrix_ui
