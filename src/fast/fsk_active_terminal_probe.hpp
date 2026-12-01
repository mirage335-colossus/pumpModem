#pragma once

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace datapump::fast::fsk::active {

inline constexpr double terminal_probe_broadband_gain = .25;
// The four-tone real product has analytic peak 16/(3*sqrt(3)). At the
// allowed profile amplitude of .8, .32 per tone and .25 broadband peak
// stay below .989 full scale.
inline constexpr double terminal_probe_tone_gain = .32;
inline constexpr double terminal_probe_gain(unsigned tone_count) noexcept {
    return tone_count==2?.37:terminal_probe_tone_gain;
}
inline constexpr unsigned terminal_probe_coded_symbols = 4;
inline constexpr unsigned quaternary_terminal_transition_slot = 24;
inline constexpr std::array<double,4> terminal_probe_nominal_hz{3953.125,3984.375,4015.625,4046.875};
inline constexpr std::array<unsigned,4> guard_triple_last{4,9,21,15};

struct TerminalSignRun {
    std::uint64_t first,past;
    int polarity;
};

// The four-tone transition sits between the mandatory legal guard tones
// and the possible DATA. Binary uses an independently calibrated causal
// response to its existing transition.
TerminalSignRun terminal_sign_run(std::uint64_t terminal_symbol,unsigned tone_count=4) noexcept;
int terminal_probe_sign(std::uint64_t terminal_symbol,unsigned tone_count=4) noexcept;

// Terminal-only calibrated probe. The real PCM is continuous at every
// symbol boundary. Both signs persist in the remaining terminal. The complex result already has the
// per-tone gain applied. Add it to the scaled broadband marker before the
// existing transmitter amplitude and transition envelope.
std::complex<double> terminal_probe_sample(std::uint32_t sample_rate,std::uint64_t absolute_symbol,
    std::uint64_t terminal_symbol,std::uint64_t sample_offset,unsigned tone_count=4) noexcept;

struct TerminalProbeRun {
    std::uint64_t latest_first,latest_second,earliest_past,causal_delay_ticks;
};

struct TerminalProbeWindow {
    std::uint64_t first,past_last;
};

// Every emitted slot in the run must have the same steady carrier coefficients
// for all admissible epoch and clock cells. Charge any noncausal observation halo
// on both sides. The remaining half-open span is pure for a causal response
// within the declared support, including dense multipath.
std::optional<TerminalProbeWindow> steady_tone_run_window(const TerminalProbeRun&,
    std::size_t filter_halo) noexcept;

struct TerminalToneGrid {
    std::uint64_t phase_reference_tick{};
    std::array<double,4> hertz{terminal_probe_nominal_hz};
    unsigned tone_count=4;
};

struct TerminalToneObservation {
    // Real PCM is Re(amplitude[k] * exp(i*phase[k])) in the supplied grid.
    std::array<std::complex<long double>,4> amplitude{};
    long double coefficient_l2_radius{};
    long double gram_lower{};
    long double observed_residual_l2{};
    // Certified two-coordinate row norms of the nominal pseudoinverse.
    std::array<long double,4> nominal_tone_operator_upper{};
    std::array<long double,4> tone_coefficient_l2_radius{};
};

using TerminalToneBasisRow=std::array<double,8>;

// Prepare a single measured native grid shared by all overlapping timing
// cells. Cells slice the same samples and corresponding basis rows.
bool prepare_terminal_tone_basis(std::span<TerminalToneBasisRow>,std::uint64_t first_tick,
    std::uint32_t sample_rate,const TerminalToneGrid& grid);

// The input has already passed the centered native FSK-band filter. Supply
// an independent L2 upper bound in these same samples for leakage, noise,
// model or carrier variation, filtering and clock uncertainty. A small fit
// residual or a missing transmission cannot supply this bound.
std::optional<TerminalToneObservation> project_terminal_tone_basis(std::span<const float> filtered,
    std::span<const TerminalToneBasisRow>,long double disturbance_l2_upper,unsigned tone_count=4);

struct TerminalProbeChannel {
    // Response in the actual filtered receive coordinates. Absolute phase
    // includes the supplied grid convention and the probe's arrival.
    std::array<std::complex<long double>,4> transfer{};
    std::array<long double,4> magnitude_lower{};
    long double transfer_l2_radius{};
    bool sign_consistent{};
};

// Compare two fully observed opposite-sign steady doublets in the same
// receiver phase grid. `transfer_variation` bounds L2 change of the four
// unit-emission transfer coefficients to the target time of use. This
// signature requires both sign consistency and a positive magnitude lower
// bound. It does not establish which source generated a signal.
std::optional<TerminalProbeChannel> fit_terminal_probe(const TerminalToneObservation& positive,
    const TerminalToneObservation& negative,long double probe_tone_amplitude,
    long double transfer_variation,unsigned tone_count=4);

} // namespace datapump::fast::fsk::active
