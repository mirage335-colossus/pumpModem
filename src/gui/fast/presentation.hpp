#pragma once
#include "datapump/fast/session.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/received_text.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <optional>
#include <iomanip>
#include <sstream>
#include <span>
#include <string>
#include <string_view>

namespace datapump::gui::fast_ui {
inline std::string noise_bit_count_label(std::uint64_t bits,bool first_block_complete=true) {
    constexpr std::array<std::uint64_t,4> scales{1,1000,1000000,1000000000};
    constexpr std::array<std::string_view,4> units{"bit","kbit","mbit","gbit"};
    std::size_t unit=0;
    while(unit+1<scales.size()&&bits>=scales[unit+1])++unit;
    const auto scale=scales[unit];
    std::string label;
    if(!first_block_complete&&bits)label='0';
    label+=std::to_string(bits/scale);
    if(unit) {
        const auto tenth=(bits%scale)*10/scale;
        if(tenth)label+='.'+std::to_string(tenth);
    }
    label+=units[unit];
    return label;
}
inline std::string received_signal_preview(std::span<const std::uint8_t> bytes,
                                           bool authenticated,bool shellcode_mode) {
    const std::size_t preview_limit=authenticated?160:unauthenticated_export_limit;
    auto preview=received_row_text(bytes.first(std::min(bytes.size(),preview_limit)),shellcode_mode);
    if(bytes.size()>preview_limit)preview+="…";
    return preview;
}
// Steady modem payload rate: local fixed source geometry divided by physical
// coding-cycle time. Includes FEC, integrity, recurring markers, pilots and OFDM
// guards, but excludes source compression, startup and the final absence wait.
inline double expected_modem_bitrate(const fast::Profile& p,bool encrypted) {
    const auto intervals=fast::cycle_intervals(p);
    const auto period=std::lcm(intervals,static_cast<std::size_t>(p.marker_spacing_intervals));
    const auto cycles=period/intervals;
    const double bytes=fast::capacity_source_bytes_per_cycle(p,encrypted);
    const auto samples=fast::transmission_samples(p,period*2)-fast::transmission_samples(p,period);
    const double repair_rate=p.burst_parity_cycles?
        double(p.burst_data_cycles)/(p.burst_data_cycles+p.burst_parity_cycles):1.;
    return samples?repair_rate*bytes*8.*cycles*p.sample_rate/samples:0.;
}
inline std::string expected_modem_rate_label(double bits_per_second) {
    std::ostringstream out;
    out<<std::fixed<<std::setprecision(bits_per_second<10.?2:1);
    if(bits_per_second<1000.)out<<bits_per_second<<" bit/s";
    else out<<std::setprecision(2)<<bits_per_second/1000.<<" kbit/s";
    return out.str();
}
inline bool fresh_input(const fast::Diagnostics& d,fast::Telemetry::Clock::time_point now) {
    return !d.transmitting && d.waveform_count && d.captured_at!=fast::Telemetry::Clock::time_point{} &&
        now>=d.captured_at && now-d.captured_at<=std::chrono::seconds(2);
}
inline std::optional<fast::LoopbackSnrEstimate> loopback_signal_snr(const fast::Snapshot& snapshot,
    fast::Telemetry::Clock::time_point now=fast::Telemetry::Clock::now()) {
    const auto& d=snapshot.diagnostics;
    if(!snapshot.loopback_test || snapshot.cancelled || snapshot.capture_gain_adjustments ||
       !snapshot.capture_gain_startup_status.empty() ||
       !d || d->transmitting || !d->acquired ||
       !d->sample_rate || !d->last_loopback_snr || d->last_loopback_snr->observation_sample>d->samples ||
       (snapshot.active && !fresh_input(*d,now)))return std::nullopt;
    return d->last_loopback_snr;
}
// Reception labels describe the captured result, never a later settings edit.
inline std::string transfer_stage(const fast::Snapshot& snapshot) {
    const auto completed_label=[&] {
        return std::string(snapshot.loopback_test?"LOOPBACK TEST":snapshot.simulated?"SIMULATED":"RECEIVED")+
            (snapshot.authenticated?" · authenticated":" · checksum verified, unauthenticated");
    };
    // Content completion is already gated on observed physical absence. The
    // session worker can still be unwinding after it publishes that result.
    if(snapshot.complete)return completed_label();
    if(snapshot.active) {
        if(snapshot.loopback_test) {
            if(snapshot.decoding_stopped)return "LOOPBACK TEST / DECODING STOPPED";
            if(snapshot.failed_cycles)return "LOOPBACK TEST / MISSING DATA";
            return "LOOPBACK TEST / CAPTURING AND CHECKING";
        }
        if(snapshot.transmitting&&!snapshot.simulated) {
            if(snapshot.force_stopping_noise)return "STOPPING NOISE";
            if(snapshot.finishing_noise)return "FINISHING NOISE";
            return snapshot.noise?"TRANSMITTING NOISE":"TRANSMITTING";
        }
        const auto operation=std::string(snapshot.simulated?"SIMULATING":"RECEIVING");
        if(snapshot.decoding_stopped)return operation+" / DECODING STOPPED";
        if(snapshot.failed_cycles)return operation+" / MISSING DATA";
        return operation+" / PENDING";
    }
    if(snapshot.cancelled)
        return snapshot.loopback_test?"LOOPBACK TEST · CANCELLED · no completion implied":"CANCELLED · no completion implied";
    if(snapshot.loopback_test)return "LOOPBACK TEST · INCOMPLETE";
    if(snapshot.failed_cycles||snapshot.decoding_stopped||!snapshot.error.empty())return "INCOMPLETE";
    return snapshot.source_bytes?"TRANSMISSION FINISHED":"READY";
}
inline std::string integrity_label(const fast::Snapshot& snapshot) {
    if(!snapshot.revision&&!snapshot.active&&!snapshot.complete&&!snapshot.physical_complete)
        return "Receive integrity · no received stream yet";
    const auto protection=snapshot.encrypted?
        (snapshot.authenticated?"Private keyfile · complete source authenticated":
            "Private keyfile · "+std::to_string(snapshot.checksum_groups)+" checksum-verified groups"):
        snapshot.authenticated?"AMATEUR · complete source authenticated":
        "Public data · "+std::to_string(snapshot.checksum_groups)+" checksum-verified groups";
    const auto damage=snapshot.failed_cycles?
        " · "+std::to_string(snapshot.failed_cycles)+(snapshot.failed_cycles==1?" damaged cycle":" damaged cycles"):std::string{};
    return (snapshot.loopback_test?"LOOPBACK TEST · ":"")+protection+damage+"\n"+(snapshot.encrypted||snapshot.authenticated?"":"Unauthenticated · ")+(snapshot.complete?
        (snapshot.loopback_test?"test validated":"received bytes available"):snapshot.physical_complete?
        "physical end; validation pending/failed":snapshot.decoding_stopped?"decoding stopped; awaiting physical end":
        snapshot.failed_cycles?"decoding continues; awaiting physical end":"awaiting physical end");
}
}
