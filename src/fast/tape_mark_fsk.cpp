#include "tape_mark.hpp"

#include "fsk_active_acquisition.hpp"
#include "fsk_parallel.hpp"
#include "fsk_schedule.hpp"
#include "short_tile_transform.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <utility>

namespace datapump::fast::detail::tape_mark {
namespace {

namespace active = fsk::active;
namespace bank = fsk::parallel;
using Complex = std::complex<double>;
constexpr double tau = 2. * std::numbers::pi;
constexpr std::size_t word_bytes = 32;
constexpr std::size_t word_bits = 8 * word_bytes;
constexpr unsigned analysis_rate = active::acquisition_analysis_rate;
constexpr unsigned active_cell_ticks = analysis_rate * fsk::symbol_period_numerator /
    fsk::symbol_period_denominator;
constexpr unsigned bank_cell_ticks = 2 * active_cell_ticks;
constexpr unsigned maximum_origins = 129;
constexpr double fine_timing_seconds = .002;
constexpr double carrier_step_hz = 1.6;
// Half a wide active step loses about 0.13 dB in a 24 ms aperture.
// The wider 125 Hz pair already combines three spectral projections per tone.
constexpr double wide_active_step_hz = 7.8125;
constexpr double wide_single_step_hz = bank::bin_hz / 2.;
constexpr int wide_bank_shift_bins = 2;
constexpr double wide_carrier_bound_hz = wide_bank_shift_bins * bank::bin_hz;
constexpr double energy_floor = 1.e-24;
using SoftWord = std::array<float, word_bits>;
constexpr unsigned bank_look_samples = bank::audio_rate * 4 / 1000;

struct Geometry {
    explicit Geometry(const Profile& p) :
        parallel(bank::uses_bank(p)), schedule(p), groups(parallel ? schedule.groups() : 1),
        tones(parallel ? 2 : p.fsk_tones), width(active::tone_bits(tones)),
        // Active binary Short also admits a 55 Hz diffuse width. Time
        // diversity in the public mark preserves the selected tone geometry.
        observations(!parallel && tones == 2 && uses_short_acoustic_waveform(p) ? 3 : 1) {}

    unsigned word_cells() const noexcept { return word_bits / (groups * width); }
    unsigned cells() const noexcept { return word_cells() * observations; }

    unsigned bit(unsigned cell, unsigned group) const noexcept {
        cell %= word_cells();
        // Each binary bank lane carries whole RS bytes, so loss of a lane
        // erases only its share of the codeword.
        return parallel ? 8 * ((cell / 8) * groups + group) + cell % 8 : cell * width;
    }

    unsigned label(std::span<const std::uint8_t> bits, unsigned cell, unsigned group) const {
        const auto i = bit(cell, group);
        return width == 1 ? bits[i] : (bits[i] << 1) | bits[i + 1];
    }

    const bool parallel;
    const bank::Schedule schedule;
    const unsigned groups, tones, width, observations;
};

double leading_gain(std::size_t sample, unsigned rate) {
    const double ramp = rate * fsk::ramp_seconds;
    return sample < ramp ? .5 - .5 * std::cos(std::numbers::pi * sample / ramp) : 1.;
}

void synthesize_active(const Profile& p, const Geometry& geometry, std::span<const std::uint8_t> bits,
                       std::span<std::complex<float>> output) {
    const fsk::Schedule schedule(p);
    for (unsigned cell = 0; cell < geometry.cells(); ++cell) {
        const auto start = fsk::symbol_tick(p.sample_rate, cell);
        const auto end = fsk::symbol_tick(p.sample_rate, cell + 1);
        const auto tone = fsk::label_to_tone(geometry.label(bits, cell, 0));
        const auto omega = tau * schedule.tone_frequency(tone) / p.sample_rate;
        const auto phase = tau * p.carrier_hz * fsk::symbol_period * cell +
            (active::alternates_phase(geometry.tones) ? cell * std::numbers::pi : 0.);
        auto oscillator = std::polar(p.amplitude, phase + omega * fsk::symbol_rounding_samples(p.sample_rate, cell));
        const auto step = std::polar(1., omega);
        for (auto i = start; i < end; ++i) {
            output[i] = static_cast<std::complex<float>>(oscillator * leading_gain(i, p.sample_rate));
            oscillator *= step;
        }
    }
}

void synthesize_bank(const Profile& p, const Geometry& geometry, std::span<const std::uint8_t> bits,
                     std::span<std::complex<float>> output) {
    // The fixed quadratic lane phases keep the bank's crest factor down.
    // Both labels have the same boundary phase. Only the legal tone is data.
    std::vector<std::array<std::complex<float>, 2>> tones(geometry.groups * bank::observation_samples);
    for (unsigned lane = 0; lane < geometry.groups; ++lane) {
        const auto phase = std::numbers::pi * lane * (lane + 1.) / geometry.groups;
        for (unsigned label = 0; label < 2; ++label) {
            const auto frequency = tau * geometry.schedule.tone(lane, label) / bank::observation_samples;
            for (unsigned i = 0; i < bank::observation_samples; ++i)
                tones[lane * bank::observation_samples + i][label] =
                    static_cast<std::complex<float>>(std::polar(1., phase + frequency * i));
        }
    }
    double peak = 0.;
    for (unsigned i = 0; i < bank::observation_samples; ++i) {
        double low = 0., high = 0.;
        for (unsigned lane = 0; lane < geometry.groups; ++lane) {
            const auto& pair = tones[lane * bank::observation_samples + i];
            low += std::min(pair[0].real(), pair[1].real());
            high += std::max(pair[0].real(), pair[1].real());
        }
        peak = std::max({peak, -low, high});
    }
    const auto gain = std::min(p.amplitude / std::sqrt(geometry.groups),
        (1. - std::numeric_limits<float>::epsilon()) / peak);
    for (unsigned cell = 0; cell < geometry.cells(); ++cell) {
        std::array<Complex, bank::observation_samples> carrier_sum{};
        for (unsigned lane = 0; lane < geometry.groups; ++lane) {
            const auto label = geometry.label(bits, cell, lane);
            for (unsigned i = 0; i < bank::observation_samples; ++i)
                carrier_sum[i] += static_cast<Complex>(tones[lane * bank::observation_samples + i][label]);
        }
        for (unsigned i = 0; i < bank::cell_samples; ++i) {
            const auto sample = cell * bank::cell_samples + i;
            output[sample] = static_cast<std::complex<float>>(gain * leading_gain(sample, p.sample_rate) *
                carrier_sum[i % bank::observation_samples]);
        }
    }
}

std::vector<std::size_t> origin_grid(const Search& search, unsigned sample_rate) {
    const auto distance = search.last_origin - search.first_origin;
    const auto natural_stride = static_cast<std::size_t>(std::round(sample_rate * fine_timing_seconds));
    const auto bounded_stride = distance / (maximum_origins - 1) +
        (distance % (maximum_origins - 1) != 0);
    const auto stride = std::max(natural_stride, bounded_stride);
    std::vector<std::size_t> result;
    for (auto i = search.first_origin; search.last_origin - i >= stride; i += stride)
        result.push_back(i);
    result.push_back(search.last_origin);
    return result;
}

class Candidate {
public:
    void consider(const SoftWord& soft, std::size_t origin, std::stop_token stop) {
        const auto decoded = timestamp_from_soft(soft, stop);
        if (!decoded) return;
        if (best_ && best_->epoch != *decoded) {
            ambiguous_ = true;
            return;
        }
        const auto reference = timestamp_bits(*decoded, word_bytes);
        double score = 0.;
        for (unsigned i = 0; i < word_bits; ++i)
            score += reference[i] ? soft[i] : -soft[i];
        score /= word_bits;
        if (!best_ || score > best_->score)
            best_ = Detection{*decoded, origin, score};
    }
    std::optional<Detection> result(std::stop_token stop) const {
        return ambiguous_ || stop.stop_requested() ? std::nullopt : best_;
    }

private:
    std::optional<Detection> best_;
    bool ambiguous_ = false;
};

void tone_integral(std::span<const Complex> samples, double frequency, std::stop_token stop,
                   std::vector<Complex>& prefix) {
    prefix.resize(samples.size() + 1);
    const auto step = std::polar(1., -tau * frequency / analysis_rate);
    Complex phase = 1.;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        if (i % 256 == 0 && stop.stop_requested()) break;
        prefix[i + 1] = prefix[i] + samples[i] * phase;
        phase *= step;
    }
}

double tone_power(const std::vector<Complex>& prefix, std::size_t first, unsigned aperture) {
    return std::norm(prefix[first + aperture] - prefix[first]);
}

void soft_symbol(SoftWord& soft, const Geometry& geometry, unsigned cell, std::span<const double> powers) {
    const auto total = std::accumulate(powers.begin(), powers.end(), energy_floor);
    for (unsigned bit = 0; bit < geometry.width; ++bit) {
        double alternatives[2]{};
        for (unsigned tone = 0; tone < powers.size(); ++tone) {
            const auto value = (fsk::tone_to_label(tone) >> (geometry.width - 1 - bit)) & 1U;
            alternatives[value] = std::max(alternatives[value], powers[tone]);
        }
        soft[geometry.bit(cell, 0) + bit] += static_cast<float>(
            (alternatives[1] - alternatives[0]) / (total * geometry.observations));
    }
}

std::optional<Detection> decode_single(const Profile& p, const Geometry& geometry, const Search& search,
                                       std::span<const std::size_t> origins) {
    std::vector<Complex> samples;
    const auto input = search.pcm.subspan(search.first_origin);
    samples.reserve(input.size() / p.sample_rate * analysis_rate +
        (input.size() % p.sample_rate) * analysis_rate / p.sample_rate);
    active::FskAnalysisStream mixer(p.sample_rate, p.carrier_hz);
    mixer.consume(input, [&](std::uint64_t, Complex value) {
        samples.push_back(value);
        return true;
    }, search.stop);
    if (search.stop.stop_requested()) return {};
    auto aperture = active::tone_observation_samples;
    auto cell_ticks = active_cell_ticks;
    if (geometry.parallel) {
        aperture = bank_cell_ticks / 2;
        cell_ticks = bank_cell_ticks;
    }
    const auto first_core = (cell_ticks - aperture) / 2;
    constexpr unsigned bank_look_ticks = analysis_rate * 4 / 1000;
    const auto look = geometry.parallel ? bank_look_ticks : 0U;
    const auto spacing = p.fsk_spacing_hz;
    const auto wide = search.frequency_bound_hz > 4.;
    const auto step = wide ? (geometry.parallel ? wide_single_step_hz : wide_active_step_hz) : carrier_step_hz;
    const auto carrier_steps = geometry.parallel && !wide ? 0 :
        static_cast<int>(std::ceil(search.frequency_bound_hz / step));
    Candidate candidate;
    std::array<std::array<std::vector<Complex>, 3>, 4> projections;
    for (int shift = -carrier_steps; shift <= carrier_steps && !search.stop.stop_requested(); ++shift) {
        const auto cfo = std::clamp(shift * step, -search.frequency_bound_hz, search.frequency_bound_hz);
        const auto bins = geometry.parallel ? 3U : 1U;
        for (unsigned tone = 0; tone < geometry.tones; ++tone) {
            const auto frequency = (tone - (geometry.tones - 1) * .5) * spacing + cfo;
            for (unsigned bin = 0; bin < bins; ++bin) {
                const auto diffuse_offset = geometry.parallel ? (static_cast<int>(bin) - 1) * bank::bin_hz : 0.;
                tone_integral(samples, frequency + diffuse_offset, search.stop, projections[tone][bin]);
            }
        }
        for (const auto origin : origins) {
            if (search.stop.stop_requested()) return {};
            const auto start = static_cast<std::size_t>(std::llround(
                double(origin - search.first_origin) * analysis_rate / p.sample_rate));
            const auto final = start + (geometry.cells() - 1) * cell_ticks + first_core + aperture + look;
            if (final > samples.size()) continue;
            SoftWord soft{};
            for (unsigned cell = 0; cell < geometry.cells(); ++cell) {
                const auto begin = start + cell * cell_ticks + first_core;
                std::array<double, 4> energies{};
                for (unsigned tone = 0; tone < geometry.tones; ++tone) {
                    for (unsigned bin = 0; bin < bins; ++bin) {
                        const auto& integral = projections[tone][bin];
                        energies[tone] += tone_power(integral, begin - look, aperture);
                        if (look) energies[tone] += tone_power(integral, begin + look, aperture);
                    }
                }
                soft_symbol(soft, geometry, cell, std::span(energies).first(geometry.tones));
            }
            candidate.consider(soft, origin, search.stop);
        }
    }
    return candidate.result(search.stop);
}

struct BankPower {
    double low = 0., high = 0., reference = 0.;
};

template<int MaxShift, unsigned MaxGroups>
class BankSpectrum {
public:
    using LanePowers = std::array<BankPower, MaxGroups>;
    using Window = std::array<LanePowers, 2 * MaxShift + 1>;

    BankSpectrum(const Geometry& geometry, int shifts) : geometry_(geometry), shifts_(shifts) {
        for (unsigned i = 0; i < window_.size(); ++i)
            window_[i] = .5 - .5 * std::cos(tau * i / (window_.size() - 1));
    }

    void observe(std::span<const float, bank::observation_samples> pcm, Window& result) const {
        std::array<Complex, bank::observation_samples> spectrum;
        for (unsigned i = 0; i < pcm.size(); ++i)
            spectrum[i] = window_[i] * pcm[i];
        transform_.apply(spectrum, false);
        for (int shift = -shifts_; shift <= shifts_; ++shift) {
            auto& powers = result[shift + MaxShift];
            for (unsigned lane = 0; lane < geometry_.groups; ++lane) {
                const auto center = geometry_.schedule.center(lane) + shift;
                powers[lane] = {.reference = std::norm(spectrum[center])};
                for (int distance = 1; distance <= 4; ++distance) {
                    powers[lane].high += std::norm(spectrum[center + distance]);
                    powers[lane].low += std::norm(spectrum[center - distance]);
                }
            }
        }
    }

private:
    const Geometry& geometry_;
    int shifts_;
    acoustic_ofdm::ThreePlaneTileTransform<512> transform_;
    std::array<double, bank::observation_samples> window_{};
};

template<int MaxShift, unsigned MaxGroups>
std::optional<Detection> decode_bank(const Geometry& geometry, const Search& search,
                                    std::span<const std::size_t> origins) {
    const auto shifts = std::min(MaxShift, static_cast<int>(std::ceil(search.frequency_bound_hz / bank::bin_hz)));
    const BankSpectrum<MaxShift, MaxGroups> detector(geometry, shifts);
    using BankWindow = typename BankSpectrum<MaxShift, MaxGroups>::Window;
    constexpr unsigned first_core = (bank::cell_samples - bank::observation_samples) / 2;
    // A symbol-overlapping timing grid reuses most FFT apertures. Cache only
    // the small set of tone-band powers, never the raw spectra. Off-grid
    // endpoints use a pair of local windows.
    const auto stride = origins.size() > 1 ? origins[1] - origins[0] : 1;
    const auto cacheable = origins.size() > 2 && bank::cell_samples % stride == 0 &&
        2 * bank_look_samples % stride == 0;
    const auto first_window = origins.front() + first_core - bank_look_samples;
    const auto window_range = origins.back() - origins.front() +
        (geometry.cells() - 1) * bank::cell_samples + 2 * bank_look_samples;
    const auto cache_size = cacheable ? window_range / stride + 1 : 0;
    std::vector<BankWindow> windows(cache_size);
    std::vector<bool> measured(cache_size);
    const auto observe = [&](std::size_t first, BankWindow& fallback) -> const BankWindow& {
        const auto offset = first - first_window;
        if (!cacheable || offset % stride != 0) {
            detector.observe(std::span<const float, bank::observation_samples>(
                search.pcm.data() + first, bank::observation_samples), fallback);
            return fallback;
        }
        const auto index = offset / stride;
        if (!measured[index]) {
            detector.observe(std::span<const float, bank::observation_samples>(
                search.pcm.data() + first, bank::observation_samples), windows[index]);
            measured[index] = true;
        }
        return windows[index];
    };
    Candidate candidate;
    for (const auto origin : origins) {
        std::array<SoftWord, 2 * MaxShift + 1> soft{};
        for (unsigned cell = 0; cell < geometry.cells(); ++cell) {
            if (search.stop.stop_requested()) return {};
            const auto first = origin + cell * bank::cell_samples + first_core;
            BankWindow early{}, late{};
            const auto& a = observe(first - bank_look_samples, early);
            const auto& b = observe(first + bank_look_samples, late);
            for (int shift = -shifts; shift <= shifts; ++shift) {
                const auto index = shift + MaxShift;
                for (unsigned lane = 0; lane < geometry.groups; ++lane) {
                    const auto& early_power = a[index][lane];
                    const auto& late_power = b[index][lane];
                    const auto high = early_power.high + late_power.high;
                    const auto low = early_power.low + late_power.low;
                    const auto reference = early_power.reference + late_power.reference;
                    soft[index][geometry.bit(cell, lane)] =
                        static_cast<float>((high - low) / (high + low + reference + energy_floor));
                }
            }
        }
        for (int shift = -shifts; shift <= shifts; ++shift)
            candidate.consider(soft[shift + MaxShift], origin, search.stop);
    }
    return candidate.result(search.stop);
}

} // namespace

std::size_t fsk_samples(const Profile& p) {
    const Geometry geometry(p);
    return geometry.parallel ? geometry.cells() * bank::cell_samples :
        fsk::symbol_tick(p.sample_rate, geometry.cells());
}

std::vector<std::complex<float>> encode_fsk(const Profile& p, std::uint64_t epoch) {
    const Geometry geometry(p);
    const auto bits = timestamp_bits(epoch, word_bytes);
    std::vector<std::complex<float>> samples(fsk_samples(p));
    if (geometry.parallel) synthesize_bank(p, geometry, bits, samples);
    else synthesize_active(p, geometry, bits, samples);
    return samples;
}

std::optional<Detection> decode_fsk(const Profile& p, const Search& search) {
    const auto needed = fsk_samples(p);
    const auto wide = p.channel == Channel::ssb && search.frequency_bound_hz > 4.;
    if (search.first_origin > search.last_origin || search.last_origin > search.pcm.size() ||
        needed > search.pcm.size() - search.last_origin ||
        search.last_origin - search.first_origin > 2 * p.sample_rate ||
        !std::isfinite(search.frequency_bound_hz) || search.frequency_bound_hz < 0. ||
        search.frequency_bound_hz > (wide ? wide_carrier_bound_hz : 4.) || search.stop.stop_requested())
        return {};
    const Geometry geometry(p);
    const auto origins = origin_grid(search, p.sample_rate);
    if (geometry.groups > 1) {
        if (wide) return decode_bank<wide_bank_shift_bins, bank::ssb_dense_group_count>(geometry, search, origins);
        return decode_bank<0, bank::group_count>(geometry, search, origins);
    }
    // The local mark decoder reads at most one prefix and its requested
    // uncertainty span, regardless of how much newer PCM the caller has.
    auto bounded = search;
    bounded.pcm = bounded.pcm.first(search.last_origin + needed);
    return decode_single(p, geometry, bounded, origins);
}

} // namespace datapump::fast::detail::tape_mark
