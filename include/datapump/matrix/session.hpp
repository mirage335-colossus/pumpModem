#pragma once

#include "datapump/matrix/receiver.hpp"
#include "datapump/matrix/radio.hpp"
#include "datapump/matrix/helper.hpp"

#include <functional>
#include <optional>
#include <string_view>

namespace datapump::matrix {

enum class Channel { flat, two_ray, diffuse };

struct Simulation {
    Channel channel = Channel::diffuse;
    double block_en0_db = 32;
    std::uint64_t seed = 1;
    unsigned source_ordinal_offset = 0;
    double carrier_hz = 0.7;
    double drift_hz_per_second = 0.0002;
    double clock_ppm = 30;
    double arrival_seconds = 0.37;
    double delay_ms = 1;
    double spread_hz = 0.5;
    // Integrated shaped cover power relative to the unit-mean DATA waveform.
    // Zero preserves the baseline source exactly. Fixture seed is for repeatable
    // simulation tests only; normal simulations use an independent fresh root.
    double cover_power_ratio = 0;
    std::optional<std::uint64_t> cover_fixture_seed;
    // Optional independently transmitted Helper component. It does not grant
    // source timing, ordinal or payload truth to the receiver.
    std::optional<HelperTransmit> helper;
    // Headless calibration control: render with a fixed unrelated sender
    // fixture while the receiver continues to use its configured key.
    bool wrong_key_control = false;
};

struct SessionUpdate {
    std::vector<Receipt> receipts;
    Processing processing;
};

using Update = std::function<void(SessionUpdate)>;
using AudioReady = std::function<void()>;

// No source truth is passed into the receiver in an ordinary simulation.
Processing simulate(const Profile&, const Crypto&, const Search&, std::span<const std::uint16_t>,
                    const Simulation&, const Update&, std::stop_token = {});
// Blocking session calls, intended for a native background worker.
void listen(const Profile&, const Crypto&, const Search&, std::string_view device,
            const Update&, const AudioReady& = {}, std::stop_token = {});
void transmit(const Profile&, const Crypto&, std::uint64_t ordinal, std::uint16_t payload,
              std::string_view device, float amplitude, std::stop_token = {});
// Calibrated Helper-off transmission. The report describes the requested
// component powers and the generated finite waveform before audio playback.
void transmit(const Profile&, const Crypto&, std::uint64_t ordinal, std::uint16_t payload,
              std::string_view device, const RadioPower&, RadioDriveReport&,
              std::stop_token = {});

} // namespace datapump::matrix
