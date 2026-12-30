#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace datapump::tunnel { class Mission; }

namespace datapump::gui::tunnel_ui {

// Single DSP owner for passive numeric references. The caller owns the radio
// and must supply mono 48 kHz USB-D or IF audio only after the returned physical
// dial is acknowledged and old capture samples have been flushed. Suspend
// this owner during a protected Tunnel window or transmission.
class Observation {
public:
    Observation();
    ~Observation();
    Observation(const Observation&) = delete;
    Observation& operator=(const Observation&) = delete;

    // A fixed receive dial for one bounded visit. Outside-center direct
    // references and supported FM packet carriers are eligible; a nonzero
    // preferred NORAD ID constrains the visit to that spacecraft. The caller
    // protects Tunnel data windows. A missing result disables observation.
    std::optional<double> dial(tunnel::Mission&, double utc, int preferred_norad = 0,
                               std::string_view already_listening = {});
    // start_utc dates the first physical sample. Each block is at most five
    // seconds. A gap resets DSP; stale/replayed or invalid input is discarded.
    // No packet fields or headers are decoded. Both paths submit numeric
    // carrier measurements only.
    void consume(tunnel::Mission&, double start_utc, std::span<const float>,
                 bool discontinuity = false);
    // Physical mode of the current visit. CW, packet, and auxiliary FM
    // references can all use a selected wide IF.
    void wide_if(bool enabled,bool inverted=false);
    bool using_if() const;
    void reset();
    // End an interrupted survey visit while retaining rotation history so
    // subsequent opportunities are shared fairly between visible references.
    void pause();
    std::string_view target_id() const;
    std::string status() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::gui::tunnel_ui
