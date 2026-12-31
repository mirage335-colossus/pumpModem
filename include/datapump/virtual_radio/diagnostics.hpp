#pragma once

#include <bitset>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>

namespace datapump::tunnel::sonate {enum class Profile;}
namespace datapump::virtual_radio {

// Fixed local vocabulary. Deliberately no argument for text, payloads, IDs
// supplied by a sender, keys, samples, paths, coordinates or driver messages.
enum class Modem { station, fast, matrix, matrix_satellite, tunnel, relay, legacy };
enum class Outcome {
    clock, scheduled, played, tx_failed, cancelled, partial, received, incomplete,
    rx_failed, pass_end, strong, weak, erasure, verified, refined, relayed,
    outside_capture, below_horizon, busy, greeting, weak_uplink, invalid_uplink,
    interrupted, collision, missed_key, overload, observation, rf_window
};
enum class Backend { unknown, cpu, gpu, mixed };
enum class Missing { none, discontinuity, short_capture, retune, outside_search, empty_capture, timeline };
enum class Reason { none, site_unset, orbit_unavailable, setting_changed, discontinuity,
                    framing, clipped, tone_mismatch, absent_source, incomplete };
inline constexpr double unmeasured=std::numeric_limits<double>::quiet_NaN();
struct Diagnostic {
    Modem modem;
    Outcome outcome;
    std::uint64_t bits=0; // rounded to ten-bit units before insertion
    Backend backend=Backend::unknown;
    std::uint64_t cpu_jobs=0,gpu_jobs=0;
    unsigned norad=0,required=0,fields=0;
    int position=-1;
    double utc=0; // optional public key or capture time
    double error_hz=unmeasured;
    std::bitset<150> correct{},wrong{}; // public SONATE-2 coordinates only
    unsigned workers=0;
    std::uint64_t backlog_samples=0,peak_backlog_samples=0;
    double vote=0,ratio=0,timing_s=0,processing_s=0;
    int tracking=-1;
    Missing missing=Missing::none;
    unsigned samples=0;
    double uplink_dbm=unmeasured,elevation_deg=unmeasured;
    Reason reason=Reason::none;
    unsigned rf_blocks=0,rf_missing_site_blocks=0,rf_no_carrier_blocks=0,rf_flat_blocks=0,
             rf_archive_blocks=0,rf_generated_blocks=0,rf_invalid_blocks=0,rf_preset_blocks=0;
    double modeled_signal_dbfs=unmeasured,modeled_background_dbfs=unmeasured,modeled_offset_hz=unmeasured;
    unsigned screened=0;
    double reserve_db=unmeasured,planned_watts=unmeasured,age_days=unmeasured;
    int drive_percent=-1;
    std::uint64_t cleared_blocks=0,stream_breaks=0;
    std::optional<tunnel::sonate::Profile> field_profile{};
    // Local measurements only. No transmitted or detected symbol values.
    double marker_ratio=unmeasured;
    bool marker_accepted=false;
    int strong_positions=-1,candidate_positions=-1;
    double profiles_s=unmeasured;
    std::uint64_t after_profiles_samples=0;
};

// Bound to the current process's virtual station. No persistence, IPC,
// control feedback or automatic export. An absent station has no report.
void record(Diagnostic) noexcept;
struct Endpoint;
void record(const std::shared_ptr<Endpoint>& expected,Diagnostic) noexcept;
std::string bug_report();

}
