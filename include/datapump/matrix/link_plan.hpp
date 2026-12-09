#pragma once

#include "datapump/matrix/receiver.hpp"

#include <string>
#include <string_view>

namespace datapump::matrix {

struct LinkInputs {
    double transmit_dbm = 0;
    double path_loss_db = 154;
    double noise_dbm_hz = -174;
    double reserve_db = 3;
    double shift_hz = 0; // Physical RF translation, independent of Profile::nominal_shift_hz.
    double drift_hz_per_second = 0;
    std::string_view baseband_oscillator = "crystal";
    std::string_view shift_oscillator = "baseband-clock";
    std::string_view spread = "hf-midlatitude-moderate";
};

struct LinkPlan {
    Profile profile;
    Search search;
    bool fits = false;
    std::string limit;
    double received_dbm = 0;
    double cn0_db_hz = 0;
    double word_seconds = 0;
    double block_en0_db = 0;
    double required_en0_db = 0;
    double margin_db = 0;
    double tx_joules_per_bit = 0; // DATA energy divided by the ten on-air word bits.
    double doppler_hz = 0;
    double delay_ms = 0;
    double carrier_error_hz = 0;
};

// Returns a theoretical energy estimate and a receiver search proposal.
// `fits` means the estimate has the requested reserve within this profile and
// search configuration. It does not claim a measured delivery probability.
LinkPlan plan_link(const LinkInputs& inputs, Profile profile = {});

} // namespace datapump::matrix
