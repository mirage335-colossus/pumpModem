#pragma once

#include <optional>
#include <string>

namespace datapump::gui::matrix_ui {
struct SatelliteCalibration {
    std::string context, audio_device, gain, power_limit;
    double pep_watts;
    bool operator==(const SatelliteCalibration&) const = default;
};

// A confirmation binds a measured PEP to the already verified RF setting.
// Applying a changed or invalid setting cannot confirm its new calibration.
class SatelliteCalibrationBinding {
    std::optional<SatelliteCalibration> confirmed_;
public:
    void confirm(bool applied,const std::optional<SatelliteCalibration>& verified_before,
                 const std::optional<SatelliteCalibration>& configured_after) {
        if(applied&&verified_before&&configured_after&&*verified_before==*configured_after)
            confirmed_=configured_after;
        else confirmed_.reset();
    }
    bool matches(const std::optional<SatelliteCalibration>& current) const {
        return current&&confirmed_&&*current==*confirmed_;
    }
};
}
