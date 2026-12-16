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
    // A weak reversal estimate integrates this capture interval. Zero
    // denotes the ordinary individually resolved metadata record.
    std::uint64_t integration_samples = 0;
    // A decoded time-only record has an empty callsign. An unresolved
    // measurement carries no text and must not be labeled a blank transmission.
    bool callsign_decoded = false;
};

// Immutable analytic source data for a native channel renderer. Only a
// handful of metadata records need staging for each bounded input slab.
struct CarrierGeometry {
    double rate, duration;
    std::array<double, 3> frequencies, amplitudes; // low, high, Auxiliary
};
struct CarrierRecord {
    std::array<std::complex<double>, helper::metadata_symbol_count> symbols;
    double scale = 1;
};

// Additive, unit-DATA IQ. Random access permits concurrent simulation lanes,
// fractional source times, and 48 kHz playback without a per-word phase reset.
class CarrierWaveform {
public:
    // A missing length streams until stopped, without a per-word end ramp.
    CarrierWaveform(const Profile&, const CarrierSettings&, std::uint64_t first_ordinal,
                    std::optional<std::uint64_t> total_iq_samples, std::optional<UtcTime> opening = {},
                    const Crypto* key = nullptr);
    std::complex<double> sample(double iq_index) const;
    double peak_amplitude() const { return low_ + high_ + 1.8 * auxiliary_; }
    double high_audio_hz() const;
    double pilot_watts() const { return pilot_watts_; }
    double auxiliary_watts() const { return auxiliary_watts_; }
    std::optional<CarrierGeometry> renderer_geometry() const;
    CarrierRecord renderer_record(std::uint64_t record) const;

private:
    std::uint64_t id_;
    std::uint64_t start_ns_ = 0;
    std::uint64_t epoch_at(std::uint64_t offset_ns) const {
        return (start_ns_ + offset_ns + 200'000'000ULL) / 400'000'000ULL;
    }
    Crypto key_;
    std::string callsign_;
    CarrierFrequencies frequencies_;
    double center_, rate_, duration_, dwell_ = 0, phase_ = 0, rolling_word_ = 0;
    double low_ = 0, high_ = 0, auxiliary_ = 0, pilot_watts_ = 0, auxiliary_watts_ = 0;
};
} // namespace datapump::matrix
