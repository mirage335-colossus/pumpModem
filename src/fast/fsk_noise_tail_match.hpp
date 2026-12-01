#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stop_token>

namespace datapump::fast::fsk {

// Bounded native identification of one scheduled 32 ms terminal word.
// A detection supplies positive evidence of the noise waveform. DATA timing
// and absence of valid symbols rely on independent physical observations.
// Each stream owns its scratch and calls the matcher sequentially.
class TerminalNoiseMatcher {
public:
    explicit TerminalNoiseMatcher(std::uint32_t sample_rate);
    ~TerminalNoiseMatcher();
    TerminalNoiseMatcher(TerminalNoiseMatcher&&) noexcept;
    TerminalNoiseMatcher& operator=(TerminalNoiseMatcher&&) noexcept;
    TerminalNoiseMatcher(const TerminalNoiseMatcher&) = delete;
    TerminalNoiseMatcher& operator=(const TerminalNoiseMatcher&) = delete;

    // Search inclusive, raw-span-relative starts for a single emission. The
    // raw span must include support_padding() on both sides of the search and
    // complete word.
    bool match(std::span<const float> input, std::size_t first_start,
               std::size_t last_start, std::stop_token stop = {});
    std::size_t template_samples() const noexcept;
    std::size_t support_padding() const noexcept;
    std::size_t maximum_start_span() const noexcept;

    // Centered FSK-band filter. Input includes real padding on both ends;
    // output[i] has the time coordinate of input[i + fsk_filter_padding()].
    // Input and output must not overlap. On failure discard all output.
    std::size_t fsk_filter_padding() const noexcept;
    bool filter_fsk(std::span<const float> input, std::span<float> output,
                    std::stop_token stop = {});

    // Signed-terminal evidence uses a narrower fixed band around the four
    // carriers, with the same centered support and absolute sample coordinates.
    bool filter_signed_tones(std::span<const float> input, std::span<float> output,
                             std::stop_token stop = {});
    long double signed_tone_filter_l1_upper();
    long double signed_tone_filter_roundoff_upper(long double input_peak);
    std::size_t workspace_bytes() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::fast::fsk
