#pragma once

#include <bitset>
#include <cstdint>
#include <memory>
#include <string>

namespace datapump::virtual_radio {

// Fixed local vocabulary. Deliberately no argument for text, payloads, IDs
// supplied by a sender, keys, samples, paths, coordinates or driver messages.
enum class Modem { station, fast, matrix, matrix_satellite, tunnel, relay, legacy };
enum class Outcome {
    clock, scheduled, played, tx_failed, cancelled, partial, received, incomplete,
    rx_failed, pass_end, strong, weak, erasure, verified, refined, relayed,
    outside_capture, below_horizon, busy, greeting, weak_uplink, invalid_uplink,
    interrupted, collision, missed_key, overload, observation
};
enum class Backend { unknown, cpu, gpu, mixed };
struct Diagnostic {
    Modem modem;
    Outcome outcome;
    std::uint64_t bits=0; // rounded to ten-bit units before insertion
    Backend backend=Backend::unknown;
    std::uint64_t cpu_jobs=0,gpu_jobs=0;
    unsigned norad=0,required=0,fields=0;
    int position=-1;
    double utc=0; // optional public key or capture time
    double error_hz=0;
    std::bitset<150> correct{},wrong{}; // public SONATE-2 coordinates only
    unsigned workers=0;
    std::uint64_t backlog_samples=0,peak_backlog_samples=0;
};

// Bound to the current process's virtual station. No persistence, IPC,
// control feedback or automatic export. An absent station has no report.
void record(Diagnostic) noexcept;
struct Endpoint;
void record(const std::shared_ptr<Endpoint>& expected,Diagnostic) noexcept;
std::string bug_report();

}
