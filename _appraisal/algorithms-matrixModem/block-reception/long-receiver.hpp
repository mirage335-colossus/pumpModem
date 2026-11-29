#pragma once

#include <complex>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace matrix_detector_mockup {

inline constexpr std::size_t long_block_samples = 32768;
inline constexpr std::size_t long_guard_samples = 64;
inline constexpr std::size_t long_tones = 64;
inline constexpr std::size_t long_full_positions = 352;
inline constexpr int long_words = 1024;
inline constexpr std::uint64_t long_default_key = 0xaa6218f2;

enum class LongEvidence { Energy, Covariance, Coherent, SegmentedCoherent };
enum class LongOutcome { Present, Absent, Unavailable };

struct LongReceiverConfig {
    std::uint64_t first_ordinal{};
    std::uint64_t blocks_per_word{1};
    std::uint64_t key{long_default_key};
    double tone_seconds{.16};
    double doppler_width_hz{.5};
    double excess_delay_seconds{.001};
    double cutoff{6.5};
    std::size_t covariance_lags{}; // Zero selects support for the configured spread.
    LongEvidence evidence{LongEvidence::Covariance};
    bool row_reference{true};
    bool search_apertures{true};
    std::size_t tone_positions{long_full_positions};
    bool cross_block_covariance{true};
    bool whiten_reference{};
    std::uint64_t coherent_segment_blocks{1};
    std::optional<double> partial_cutoff{}; // A separately calibrated positive-only rule for incomplete words.
};

struct LongReceipt {
    std::uint64_t first_ordinal{};
    std::uint64_t blocks{};
    std::uint64_t observed_blocks{};
    std::uint64_t completions{};
    std::uint64_t erasures{};
    LongOutcome outcome{LongOutcome::Unavailable};
    int candidate_word{-1};
    int aperture_samples{};
    double score{};
    bool completed{};
};

struct LongIngest {
    std::size_t consumed{};
    std::optional<LongReceipt> receipt;
};

// Input is carrier-aligned complex baseband on the configured public sample cadence.
// Begin 64 real samples before first_ordinal. Supply actual right guard
// samples after the last full block. Calls stop at the first word receipt.
// Known transport gaps advance the calendar as unavailable observations.
class LongReceiver {
public:
    explicit LongReceiver(const LongReceiverConfig& config);
    ~LongReceiver();
    LongReceiver(const LongReceiver&) = delete;
    LongReceiver& operator=(const LongReceiver&) = delete;

    LongIngest push(std::span<const std::complex<float>> samples);
    LongIngest push_missing(std::size_t samples);
    std::size_t buffered_samples() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

void render_long_fsk_block(std::uint64_t ordinal, std::uint64_t key, int word,
                           std::span<std::complex<float>> output, std::size_t tone_positions = long_full_positions);
bool check_long_fsk_oracles();

} // namespace matrix_detector_mockup
