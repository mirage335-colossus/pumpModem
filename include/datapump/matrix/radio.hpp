#pragma once

#include "datapump/matrix/helper.hpp"
#include "datapump/matrix/carrier.hpp"

#include <optional>
#include <string>

namespace datapump::matrix {

struct RadioPower {
    double fsk_watts = 0.001;
    double cover_watts = 0;
    double calibrated_pep_watts = 100;
    std::optional<HelperTransmit> helper;
    double helper_stray_limit_db = -30;
    // Console carrier settings are independent of the experimental guarded
    // Helper controls. The two transmitters cannot be enabled together.
    std::optional<CarrierSettings> carrier{};
};

struct RadioDriveReport {
    double composite_mean_watts = 0;
    double sampled_peak_watts = 0;
    double reconstructed_pep_watts = 0;
    double full_scale_peak_fraction = 0;
    double calibrated_pep_watts = 0;
    bool supported = false;
    std::string status;
    // Electrical waveform model. Protected-band Helper energy across lead,
    // DATA, and tail is compared with nominal energy in the DATA interval.
    std::optional<double> helper_stray_db;
    std::optional<double> helper_mean_watts;
};

} // namespace datapump::matrix
