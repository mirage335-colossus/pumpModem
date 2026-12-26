#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace datapump::tunnel { class Mission; }

namespace datapump::gui::tunnel_ui {

// Single DSP owner for passive numeric references. The caller owns the radio
// and must supply mono 48 kHz USB-D audio only after the returned physical
// dial is acknowledged and old capture samples have been flushed. Suspend
// this owner during a protected Tunnel window or transmission.
class Observation {
public:
    Observation();
    ~Observation();
    Observation(const Observation&) = delete;
    Observation& operator=(const Observation&) = delete;

    // A fixed receive dial for one bounded visit. Only outside-center direct
    // references are eligible; the caller protects all Tunnel data windows. A missing
    // result disables observation; it never authorizes transmission.
    std::optional<double> dial(tunnel::Mission&, double utc);
    // start_utc dates the first physical sample. Each block is at most five
    // seconds. A gap resets DSP; stale/replayed or invalid input is discarded.
    // This path has no packet or header decoder and submits numeric peaks only.
    void consume(tunnel::Mission&, double start_utc, std::span<const float>,
                 bool discontinuity = false);
    void reset();
    std::string_view target_id() const;
    std::string status() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::gui::tunnel_ui
