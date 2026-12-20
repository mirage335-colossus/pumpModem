#pragma once
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>

namespace datapump::legacy {
// An acoustic observation only. Sample offsets delimit a half-open interval
// on the current capture segment's 8 kHz clock.
struct SosMatch {
    std::uint64_t sample_begin=0,sample_end=0;
    double carrier_hz=0;
    int snr_db=0;
    std::optional<std::chrono::system_clock::time_point> received_at={};
};
std::string sos_snr_label(int db);

// Worker owned. Retain the same 8192 x 256 samples as the RX waterfall, even
// when search is off. Resume at the first unexamined samples on enable.
class SosSearch {
public:
    explicit SosSearch(std::function<void(const SosMatch&)> report);
    ~SosSearch();
    SosSearch(const SosSearch&)=delete;
    SosSearch& operator=(const SosSearch&)=delete;
    // Search incoming audio for clearly resolved calls. Historical search
    // additionally examines retained audio for weak and repeated calls.
    void live(bool enabled);
    void enable(bool enabled);
    void push(std::span<const float> pcm);
    // Perform one bounded slice. True means another slice is ready now.
    bool step();
    // Forget history and incomplete patterns, preserving the sample clock.
    void clear();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
