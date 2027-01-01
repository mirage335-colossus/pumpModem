#pragma once

// Small finite-state model for printable AX.25 payloads regenerated as
// continuous-phase Bell 202. This is a test/research primitive, not an
// application transmitter or protocol setting.
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <span>
#include <stdexcept>
#include <vector>

namespace datapump::tunnel::inverse_test {

using Z = std::complex<double>;
inline constexpr unsigned states = 12;
inline constexpr unsigned rf_rate = 48000;
inline constexpr unsigned baud = 1200;
inline constexpr unsigned samples_per_bit = rf_rate / baud;

struct Edge {
    unsigned next{};
    std::uint8_t letter{};
    // 2 * audio phase state + tone (zero = Mark, one = Space),
    // sampled before each of the eight NRZI bits is emitted.
    std::array<unsigned, 8> bits{};
};

constexpr bool allowed(std::uint8_t c) {
    if (c < 32 || c > 126) return false;
    unsigned ones = 0;
    for (unsigned bit = 0; bit < 8; ++bit) {
        if ((c >> bit) & 1u) {
            if (++ones == 5) return false;
        } else {
            ones = 0;
        }
    }
    return true;
}

// State low bit is !mark. Audio phase counts Space intervals modulo six.
// A complemented tone history has (bits_elapsed - spaces) Space intervals
// and the opposite current tone.
inline constexpr unsigned complement(unsigned state, unsigned bits_elapsed) {
    const unsigned phase = state / 2;
    const unsigned inverse_phase = (bits_elapsed + 6 - phase) % 6;
    return 2 * inverse_phase + ((state & 1u) ^ 1u);
}

inline const std::array<std::vector<Edge>, states>& edges() {
    static const auto result = [] {
        std::array<std::vector<Edge>, states> table;
        for (unsigned state = 0; state < states; ++state) {
            for (unsigned value = 32; value <= 126; ++value) {
                const auto letter = static_cast<std::uint8_t>(value);
                if (!allowed(letter)) continue;
                unsigned phase = state / 2;
                bool mark = (state & 1u) == 0;
                Edge edge;
                edge.letter = letter;
                for (unsigned bit = 0; bit < 8; ++bit) {
                    const bool one = ((letter >> bit) & 1u) != 0;
                    if (!one) mark = !mark;
                    const bool space = !mark;
                    edge.bits[bit] = 2 * phase + unsigned(space);
                    if (space) phase = (phase + 1) % 6;
                }
                edge.next = 2 * phase + unsigned(!mark);
                table[state].push_back(edge);
            }
        }
        return table;
    }();
    return result;
}

using Tones = std::array<Z, states>;

// Complex Fourier sum of one 40-sample FM bit at hz relative to the bit
// start. The index is 2 * audio phase + Space flag. A unit sine Bell input
// drives FM deviation directly. Bell202's actual audio amplitude cancels
// when deviation is specified in Hz per unit input.
inline Tones project_bits(double hz, double deviation, double initial) {
    constexpr double tau = 2 * std::numbers::pi;
    constexpr double omega_space = tau * 2200.0 / rf_rate;
    constexpr double omega_mark = tau * 1200.0 / rf_rate;
    const Z b0 = 1.0 / (std::polar(1.0, omega_space) - 1.0);
    const double beta = tau * deviation / rf_rate;
    Tones out{};
    for (unsigned phase = 0; phase < 6; ++phase) {
        for (unsigned space = 0; space < 2; ++space) {
            const double start = initial - tau * phase / 6.0;
            const double tone = space ? omega_space : omega_mark;
            Z integral = b0 * std::polar(1.0, start);
            Z line{};
            for (unsigned n = 0; n < samples_per_bit; ++n) {
                // The analytic integral has a phase-state boundary term plus
                // the tone accumulated since this bit began.
                const Z rf = std::polar(1.0, beta * integral.imag());
                line += rf * std::polar(1.0, -tau * hz * n / rf_rate);
                integral += std::polar(1.0, start + tone * n);
            }
            out[2 * phase + space] = line;
        }
    }
    return out;
}

// Average the fixed-frequency complex coefficient over a complete printable
// word. Every emitted Bell interval retains its phase.
inline Z project(std::span<const std::uint8_t> text, bool mark, double hz,
                 double deviation, double initial) {
    const auto tones = project_bits(hz, deviation, initial);
    if (text.empty()) return {};
    constexpr double tau = 2 * std::numbers::pi;
    unsigned phase = 0;
    Z line{};
    std::size_t count = 0;
    for (const auto letter : text) {
        if (!allowed(letter)) throw std::invalid_argument("invalid inverse Bell character");
        for (unsigned bit = 0; bit < 8; ++bit) {
            const bool one = ((letter >> bit) & 1u) != 0;
            if (!one) mark = !mark;
            const bool space = !mark;
            const Z frequency = std::polar(1.0, -tau * hz * static_cast<double>(count) / rf_rate);
            line += tones[2 * phase + unsigned(space)] * frequency;
            count += samples_per_bit;
            if (space) phase = (phase + 1) % 6;
        }
    }
    return line / static_cast<double>(count);
}

} // namespace datapump::tunnel::inverse_test
