#pragma once

#include "datapump/matrix/modem.hpp"
#include "datapump/helper_metadata.hpp"

#include <string>

namespace datapump::matrix {

// Transmit-only Console configuration. No part of this record is an input
// to the DATA scorer or the receive-side Auxiliary monitor.
struct CarrierSettings {
    double data_watts = 1, helper_watts = 0, ratio_limit_db = 90;
    std::string callsign, aux_only = "Off";
};

struct CarrierFrequencies {
    double low_hz, high_hz, auxiliary_hz; // audio, before RF translation
};
CarrierFrequencies carrier_frequencies(const Profile&);

struct AuxiliaryObservation {
    std::uint64_t first_sample = 0;
    double frequency_hz = 0, power_db = 0;
    std::string callsign;
};

// Additive, unit-DATA IQ. Random access permits concurrent simulation lanes,
// fractional source times, and 48 kHz playback without a per-word phase reset.
class CarrierWaveform {
public:
    CarrierWaveform(const Profile&, const CarrierSettings&, std::uint64_t first_ordinal,
                    std::uint64_t total_iq_samples, std::optional<UtcTime> opening = {},
                    const Crypto* key = nullptr);
    std::complex<double> sample(double iq_index) const;
    double peak_amplitude() const { return low_ + high_ + 1.8 * auxiliary_; }
    double high_audio_hz() const;
    double pilot_watts() const { return pilot_watts_; }
    double auxiliary_watts() const { return auxiliary_watts_; }

private:
    std::uint64_t id_;
    long double start_;
    std::optional<Crypto> key_;
    std::string callsign_;
    CarrierFrequencies frequencies_;
    double center_, rate_, duration_, dwell_ = 0, phase_ = 0, rolling_word_ = 0;
    double low_ = 0, high_ = 0, auxiliary_ = 0, pilot_watts_ = 0, auxiliary_watts_ = 0;
};
} // namespace datapump::matrix
