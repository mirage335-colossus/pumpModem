#pragma once

#include "datapump/matrix/carrier.hpp"
#include <memory>

namespace datapump::matrix {

// Bounded receive-only monitor. A discontinuity discards the partial packet.
// Strong records are checked individually. Weak records accumulate the
// fixed reversal over bounded receive intervals, independent of ciphertext.
// A call containing several observations prefers resolved callsign text.
class AuxiliaryMonitor {
public:
    // The optional UTC anchor dates stream sample zero in Unix Q16 ticks.
    // Both public and private callsigns require a dated capture. A null
    // key selects the public amateur key. Undated signals remain visible.
    explicit AuxiliaryMonitor(const Profile&, const Crypto* receive_key = nullptr,
                              std::optional<std::uint64_t> first_sample_unix_q16 = {});
    ~AuxiliaryMonitor();
    AuxiliaryMonitor(AuxiliaryMonitor&&) noexcept;
    AuxiliaryMonitor& operator=(AuxiliaryMonitor&&) noexcept;
    static std::size_t working_bytes() noexcept;
    void set_capture_clock(std::optional<std::uint64_t> first_sample_unix_q16, bool discontinuity);
    std::optional<AuxiliaryObservation> append(std::span<const Sample>, std::uint64_t first_sample);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::matrix
