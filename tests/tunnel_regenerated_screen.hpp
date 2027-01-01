#pragma once

// Bounded offline research helper for regenerated Rapid AX.25 waveforms.
// It is called only by the explicit regenerated-field test, never by the GUI.
#include "datapump/tunnel/sonate_signal.hpp"
#include "datapump/tunnel/symbols.hpp"
#include "search_fft.hpp"
#include "tunnel/search_tasks.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <span>
#include <stdexcept>
#include <vector>

namespace datapump::tunnel::regenerated_test {

// Character order is previous code sign, then current code sign.
using Map = std::array<std::uint8_t, 4>;

struct Metrics {
    // Fractions of unit-power RF signal energy after subtracting the best
    // common complex phase between two byte hypotheses.
    double narrow_peak = 0; // Largest three-bin line on either side
    double strong_band = 0;
    double weak_band = 0;
    double separation = 0;  // Full phase-invariant complex waveform distance
    double abs_imbalance = 0;
    double separation_p10 = 0; // Equal to separation for one measured pair
};

struct Scored {
    Map map{};
    Metrics metrics{};
};

// Measure one pair of equal-length complex RF waveforms. Input length must be
// at most 22 regenerated characters at 48 kHz (7,040 samples).
inline void measure(Metrics& out, std::span<const std::complex<float>> x,
                    std::span<const std::complex<float>> y) {
    using C = std::complex<float>;
    namespace fft = datapump::modem::detail::search_fft;
    constexpr std::size_t transform_size = 8192;
    if (x.empty() || x.size() != y.size() || x.size() > 22 * 320)
        throw std::invalid_argument("regenerated RF comparison extent");

    C alignment{};
    for (std::size_t i = 0; i < x.size(); ++i) alignment += x[i] * std::conj(y[i]);
    out.separation = 1. - double(std::abs(alignment)) / double(x.size());
    if (std::abs(alignment) < 1.e-8f) alignment = C{1, 0};
    else alignment /= std::abs(alignment);

    std::array<C, transform_size> spectrum{};
    for (std::size_t i = 0; i < x.size(); ++i) spectrum[i] = x[i] - alignment * y[i];
    static const fft::FloatPlan plan(transform_size);
    fft::fft(spectrum, false, plan);

    const double scale = .5 / (double(x.size()) * transform_size);
    constexpr int first = (500 * transform_size + sample_rate - 1) / sample_rate;
    constexpr int last = 2800 * transform_size / sample_rate;
    std::array<double, 2> bands{};
    std::array<double, 2> lines{};
    for (int bin = first; bin <= last; ++bin) {
        const double upper = std::norm(spectrum[bin]);
        const double lower = std::norm(spectrum[transform_size - bin]);
        bands[0] += upper;
        bands[1] += lower;
        // All three bins must remain inside the stated 500–2,800 Hz band.
        if (bin > first && bin < last) {
            lines[0] = std::max(lines[0], upper + std::norm(spectrum[bin - 1]) +
                                             std::norm(spectrum[bin + 1]));
            lines[1] = std::max(lines[1], lower +
                std::norm(spectrum[transform_size - bin + 1]) +
                std::norm(spectrum[transform_size - bin - 1]));
        }
    }
    bands[0] *= scale;
    bands[1] *= scale;
    lines[0] *= scale;
    lines[1] *= scale;
    out.narrow_peak = std::max(lines[0], lines[1]);
    out.strong_band = std::max(bands[0], bands[1]);
    out.weak_band = std::min(bands[0], bands[1]);
    out.abs_imbalance = std::abs(bands[0] - bands[1]);
    out.separation_p10 = out.separation;
}

// Average independently measured holdout comparisons and report the tenth
// percentile of their per-comparison phase-invariant separation.
inline Metrics summarize(std::span<const Metrics> observations) {
    if (observations.empty()) throw std::invalid_argument("empty RF metric summary");
    Metrics out;
    std::vector<double> separation;
    separation.reserve(observations.size());
    for (const auto& sample : observations) {
        out.narrow_peak += sample.narrow_peak;
        out.strong_band += sample.strong_band;
        out.weak_band += sample.weak_band;
        out.separation += sample.separation;
        out.abs_imbalance += sample.abs_imbalance;
        separation.push_back(sample.separation);
    }
    const double count = double(observations.size());
    out.narrow_peak /= count;
    out.strong_band /= count;
    out.weak_band /= count;
    out.separation /= count;
    out.abs_imbalance /= count;
    std::sort(separation.begin(), separation.end());
    const auto index = std::min(separation.size() - 1,
                                std::size_t(std::floor(.1 * separation.size())));
    out.separation_p10 = separation[index];
    return out;
}

// false evaluates three fixed maps. true evaluates the complete 7,744-map
// phase-preserving character family against the bounded 96-case screen.
inline std::vector<Scored> screen(bool full) {
    using C = std::complex<float>;
    namespace sn = datapump::tunnel::sonate;
    constexpr float tau = 2.f * std::numbers::pi_v<float>;
    const auto alphabet = binary_alphabet();

    // Cache the inexpensive Bell 202 characters used by each case. Only the
    // fixed printable range is visited. Keep the lookup off the stack.
    std::vector<std::array<std::array<C,samples_per_character>,127>> baseband(2);
    std::array<std::array<bool, 127>, 2> available{};
    for (unsigned state = 0; state < 2; ++state)
        for (unsigned character = 33; character <= 126; ++character) {
            try {
                baseband[state][character] = character_baseband(
                    static_cast<std::uint8_t>(character), state != 0);
                available[state][character] = true;
            } catch (const std::invalid_argument&) {
                // The public alphabet has a fixed, smaller admissible subset.
            }
        }

    auto endpoint = [](const std::array<C, 320>& z) {
        return z.back() * z.back() * std::conj(z[z.size() - 2]);
    };
    auto lane_rf = [&](std::span<const std::uint8_t> field, Map map,
                       bool mark, float initial_phase, float deviation) {
        std::vector<C> signal;
        signal.reserve(field.size() * 320);
        unsigned previous = 0;
        C bell = std::polar(1.f, initial_phase);
        float rf_phase = 0;
        C carrier{1, 0};
        for (const auto symbol : field) {
            if (symbol != alphabet[0] && symbol != alphabet[1])
                throw std::logic_error("unexpected Rapid pilot/data symbol");
            const unsigned current = previous ^ unsigned(symbol == alphabet[1]);
            const auto character = map[2 * previous + current];
            if (character > 126 || !available[mark][character])
                throw std::logic_error("candidate Rapid character is inadmissible");
            const auto& z = baseband[mark][character];
            for (const auto tone : z) {
                signal.push_back(carrier);
                const float increment = deviation * tau / 48000.f * (bell * tone).real();
                rf_phase += increment;
                carrier = std::polar(1.f, rf_phase);
            }
            bell *= endpoint(z);
            previous = current;
        }
        return signal;
    };

    auto evaluate = [&](Map map) {
        std::array<Metrics,96> observations{};
        constexpr std::array<unsigned, 4> pilots{3, 61, 88, 29};
        constexpr std::array<std::array<unsigned, 4>, 2> bytes{{
            {{5, 27, 255, 0}}, {{169, 54, 6, 219}}
        }};
        constexpr std::array<unsigned, 5> boundaries{10, 32, 53, 75, 96};
        std::size_t sample = 0;
        for (unsigned k = 0; k < pilots.size(); ++k) {
            const auto first = sn::rapid_field(pilots[k], bytes[0]);
            const auto second = sn::rapid_field(pilots[k], bytes[1]);
            for (unsigned mark = 0; mark < 2; ++mark)
                for (const float deviation : {1100.f, 1500.f, 2000.f})
                    for (unsigned phase_index = 0; phase_index < 4; ++phase_index) {
                        const float phase = tau * float(phase_index) / 8.f;
                        const auto begin = boundaries[k];
                        const auto count = boundaries[k + 1] - begin;
                        const auto x = lane_rf(std::span(first).subspan(begin, count), map,
                                               mark != 0, phase, deviation);
                        const auto y = lane_rf(std::span(second).subspan(begin, count), map,
                                               mark != 0, phase, deviation);
                        measure(observations.at(sample++), x, y);
                    }
        }
        if(sample!=observations.size())throw std::logic_error("incomplete RF screen");
        return summarize(observations);
    };

    std::vector<Map> maps;
    if (!full) {
        maps = {{{'<', '{', '{', '<'}}, {{'3', 'B', 'B', '3'}},
                 {{'\'', 'j', 'V', '3'}}};
    } else {
        std::array<std::vector<std::uint8_t>, 7> groups;
        for (unsigned character = 33; character <= 126; ++character) {
            if (!available[true][character]) continue;
            bool state = true;
            unsigned spaces = 0;
            for (unsigned bit = 0; bit < 8; ++bit) {
                if (((character >> bit) & 1u) == 0) state = !state;
                spaces += !state;
            }
            if (spaces < groups.size()) groups[spaces].push_back(std::uint8_t(character));
        }
        for (const unsigned same : {2u, 3u, 5u, 6u}) {
            const unsigned transition = same < 4 ? same + 3 : same - 3;
            for (const auto a : groups[same]) for (const auto b : groups[transition])
                for (const auto c : groups[transition]) for (const auto d : groups[same])
                    maps.push_back({a, b, c, d});
        }
        if (maps.size() != 7744) throw std::logic_error("Rapid transition map census changed");
    }

    std::vector<Scored> result(maps.size());
    datapump::tunnel::detail::search_tasks<12>(unsigned(maps.size()),
        [&](unsigned worker, unsigned stride) {
            for (unsigned i = worker; i < maps.size(); i += stride)
                result[i] = {maps[i], evaluate(maps[i])};
        });
    return result;
}

} // namespace datapump::tunnel::regenerated_test
