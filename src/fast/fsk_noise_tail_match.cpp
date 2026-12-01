#include "fsk_noise_tail_match.hpp"

#include "fsk_noise_tail_wave.hpp"
#include "fsk_schedule.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

namespace datapump::fast::fsk {
namespace {

namespace fft = modem::detail::search_fft;
using Complex = std::complex<double>;
constexpr double minimum_fit = .18;
constexpr double minimum_half_fit = .055;
constexpr double signed_tone_center = 4000.;
constexpr double signed_tone_half_bandwidth = 190.;

std::uint32_t checked_rate(std::uint32_t rate) {
    if (rate < 44100 || rate > 192000)
        throw Error("Fast FSK terminal noise requires a 44.1–192 kHz native grid");
    return rate;
}

struct Gram {
    double real = 0., cross = 0., imag = 0.;

    void add(Complex sample) {
        real += sample.real() * sample.real();
        cross += sample.real() * sample.imag();
        imag += sample.imag() * sample.imag();
    }

    Complex coefficients(Complex correlation) const {
        const auto determinant = real * imag - cross * cross;
        if (!(determinant > 0.)) return {};
        return {(imag * correlation.real() - cross * correlation.imag()) / determinant,
                (real * correlation.imag() - cross * correlation.real()) / determinant};
    }

    double energy(Complex correlation) const {
        return std::max(0., (coefficients(correlation) * std::conj(correlation)).real());
    }
};

double lowpass_impulse(double frequency, std::uint32_t rate, std::ptrdiff_t offset) {
    if (offset == 0) return 2. * frequency / rate;
    const auto phase = std::numbers::pi * static_cast<double>(offset);
    return std::sin(phase * (2. * frequency / rate)) / phase;
}

double blackman(std::ptrdiff_t offset, std::size_t half) {
    const auto phase = std::numbers::pi * static_cast<double>(offset) / static_cast<double>(half);
    return .42 + .5 * std::cos(phase) + .08 * std::cos(2. * phase);
}

Complex interpolate(std::span<const Complex> samples, std::ptrdiff_t i, double phase) {
    const auto at = [&](std::ptrdiff_t index) {
        if (index < 0 || static_cast<std::size_t>(index) >= samples.size()) return Complex{};
        return samples[static_cast<std::size_t>(index)];
    };
    const auto a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
    return b + .5 * phase * (c - a + phase * (2. * a - 5. * b + 4. * c - d +
                                               phase * (3. * b - 3. * c + d - a)));
}

struct Candidate {
    std::size_t offset;
    double displacement;
};

} // namespace

struct TerminalNoiseMatcher::Impl {
    const std::uint32_t rate;
    const std::size_t word_samples, guard_half, data_half, maximum_span, transform_size;
    const fft::DoublePlan fft_plan;
    std::vector<Complex> guard_filter, data_filter, signed_filter, transformed, correlation;
    std::vector<Complex> reference, spectrum_conjugated;
    std::vector<double> bandpassed, energy_prefix, scores;
    Gram reference_gram;
    long double signed_filter_l1{}, signed_filter_roundoff{};

    explicit Impl(std::uint32_t sample_rate)
        : rate(checked_rate(sample_rate)),
          word_samples(symbol_samples_ceil(rate)),
          guard_half((rate * 3U + 999U) / 1000U),
          data_half(std::max(192U, (rate * 4U + 999U) / 1000U)),
          maximum_span((rate * 64U + 999U) / 1000U),
          transform_size(std::bit_ceil(maximum_span + word_samples + 4 * guard_half)),
          fft_plan(transform_size), guard_filter(transform_size), data_filter(transform_size),
          transformed(transform_size), correlation(transform_size),
          reference(word_samples + 2 * guard_half), spectrum_conjugated(transform_size),
          bandpassed(transform_size), energy_prefix(transform_size + 1),
          scores(maximum_span + 1) {
        for (auto n = -static_cast<std::ptrdiff_t>(guard_half);
             n <= static_cast<std::ptrdiff_t>(guard_half); ++n) {
            const auto index = n < 0 ? transform_size - static_cast<std::size_t>(-n)
                                     : static_cast<std::size_t>(n);
            guard_filter[index] = blackman(n, guard_half) *
                (lowpass_impulse(7775., rate, n) - lowpass_impulse(4550., rate, n));
        }
        fft::fft(guard_filter, false, fft_plan);

        double dc_gain = 0.;
        for (auto n = -static_cast<std::ptrdiff_t>(data_half);
             n <= static_cast<std::ptrdiff_t>(data_half); ++n) {
            const auto index = n < 0 ? transform_size - static_cast<std::size_t>(-n)
                                     : static_cast<std::size_t>(n);
            const auto weight = blackman(n, data_half) * lowpass_impulse(4500., rate, n);
            data_filter[index] = weight;
            dc_gain += weight;
        }
        for (auto& bin : data_filter) bin /= dc_gain;
        fft::fft(data_filter, false, fft_plan);

        const auto wave = terminal_noise_template(rate);
        if (wave.size() != word_samples)
            throw Error("Fast FSK terminal noise template differs from the public word");
        for (std::size_t i = 0; i < wave.size(); ++i)
            spectrum_conjugated[guard_half + i] = wave[i];
        fft::fft(spectrum_conjugated, false, fft_plan);
        for (std::size_t i = 0; i < transform_size; ++i) {
            correlation[i] = spectrum_conjugated[i] * guard_filter[i];
            spectrum_conjugated[i] = std::conj(correlation[i]);
        }
        fft::fft(correlation, true, fft_plan);
        std::copy_n(correlation.begin(), reference.size(), reference.begin());
        for (auto sample : reference) reference_gram.add(sample);
    }

    void filter(std::span<const float> input, std::span<const Complex> kernel, std::stop_token stop) {
        std::ranges::fill(transformed, Complex{});
        for (std::size_t i = 0; i < input.size(); ++i) {
            if (!std::isfinite(input[i]))
                throw Error("Non-finite Fast FSK terminal noise input sample");
            transformed[i] = input[i];
        }
        fft::fft(transformed, false, fft_plan, stop);
        for (std::size_t i = 0; i < transform_size; ++i) transformed[i] *= kernel[i];
        fft::fft(transformed, true, fft_plan, stop);
    }

    void prepare_signed_filter(std::stop_token stop) {
        if (!signed_filter.empty()) return;
        std::vector<Complex> spectrum(transform_size);
        long double center_gain = 0.L;
        const auto half = static_cast<std::ptrdiff_t>(data_half);
        for (auto n = -half; n <= half; ++n) {
            const auto index = n < 0 ? transform_size - static_cast<std::size_t>(-n)
                                     : static_cast<std::size_t>(n);
            const auto rotation = std::cos(2. * std::numbers::pi * signed_tone_center * n / rate);
            const auto tap = 2. * rotation * blackman(n, data_half) *
                lowpass_impulse(signed_tone_half_bandwidth, rate, n);
            spectrum[index] = tap;
            center_gain += static_cast<long double>(tap) * rotation;
        }
        long double l1 = 0.L;
        for (auto& bin : spectrum) {
            bin = static_cast<double>(bin.real() / center_gain);
            l1 += std::abs(static_cast<long double>(bin.real()));
        }
        const auto infinity = std::numeric_limits<long double>::infinity();
        const auto sum_error = (2 * data_half + 1) * std::numeric_limits<long double>::epsilon();
        l1 = std::nextafter(l1 / (1.L - sum_error), infinity);

        // The shared radix-2 plan forms twiddles by unit complex recurrence.
        // Recurrence length and butterfly error sum geometrically with stage
        // size. Charge 256*N double eps for the two forwards, complex product
        // and inverse combined, allowing each recurrence up to N/2. The
        // inverse's pointwise error uses the block L2 bound sqrt(N)*peak.
        const auto transform_error = 256.L * transform_size * std::numeric_limits<double>::epsilon();
        const auto fft_error = transform_error / (1.L - transform_error) *
            std::sqrt(static_cast<long double>(transform_size));
        const auto float_error = std::numeric_limits<float>::epsilon();
        const auto roundoff = std::nextafter(l1 * (fft_error + float_error * (1.L + fft_error)), infinity);
        fft::fft(spectrum, false, fft_plan, stop);
        signed_filter_l1 = l1;
        signed_filter_roundoff = roundoff;
        signed_filter = std::move(spectrum);
    }

    bool filter_centered(std::span<const float> input, std::span<float> output, bool signed_band,
                         std::stop_token stop) {
        const auto padding = 2 * data_half;
        if (input.size() < padding || input.size() - padding != output.size() ||
            output.size() > (maximum_group_symbols + 1) * word_samples || stop.stop_requested())
            return false;
        // Overlap adjacent transform blocks by the full FIR halo. Only
        // copy outputs whose entire finite support is present in the block.
        const auto stride = transform_size - padding;
        try {
            if (signed_band) prepare_signed_filter(stop);
            const auto& kernel = signed_band ? signed_filter : data_filter;
            for (std::size_t first = 0; first < output.size(); first += stride) {
                const auto count = std::min(stride, output.size() - first);
                filter(input.subspan(first, count + padding), kernel, stop);
                for (std::size_t i = 0; i < count; ++i) {
                    const auto sample = transformed[data_half + i].real();
                    if (signed_band && !(std::abs(sample) <= std::numeric_limits<float>::max())) return false;
                    output[first + i] = static_cast<float>(sample);
                }
            }
        } catch (const Error&) {
            if (stop.stop_requested()) return false;
            throw;
        }
        return !stop.stop_requested();
    }

    std::optional<Candidate> nominate(std::size_t span, std::stop_token stop) {
        energy_prefix[0] = 0.;
        for (std::size_t i = 0; i < transform_size; ++i) {
            transformed[i] = bandpassed[i];
            energy_prefix[i + 1] = energy_prefix[i] + bandpassed[i] * bandpassed[i];
        }
        fft::fft(transformed, false, fft_plan, stop);
        for (std::size_t i = 0; i < transform_size; ++i)
            correlation[i] = transformed[i] * spectrum_conjugated[i];
        fft::fft(correlation, true, fft_plan, stop);

        double best = 0.;
        std::size_t position = 0;
        for (std::size_t i = 0; i <= span; ++i) {
            const auto begin = guard_half + i;
            const auto energy = reference_gram.energy(std::conj(correlation[begin]));
            scores[i] = energy;
            if (!(energy > best)) continue;
            const auto total = energy_prefix[begin + reference.size()] - energy_prefix[begin];
            if (!(total > 0.) || energy < minimum_fit * total) continue;
            best = energy;
            position = i;
        }

        if (!(best > 0.)) return {};
        double displacement = 0.;
        if (position != 0 && position < span) {
            const auto lo = scores[position - 1], mid = scores[position], hi = scores[position + 1];
            const auto curvature = lo + hi - 2. * mid;
            if (curvature < 0.) displacement = std::clamp(.5 * (lo - hi) / curvature, -.5, .5);
        }
        return Candidate{position, displacement};
    }

    bool qualify(Candidate candidate) const {
        const auto begin = guard_half + candidate.offset;
        const auto phase = -candidate.displacement;
        std::array<Gram, 2> gram;
        std::array<Complex, 2> dots{};
        std::array<double, 2> powers{};
        Gram all;
        for (std::size_t i = 0; i < reference.size(); ++i) {
            const auto index = static_cast<std::ptrdiff_t>(i);
            const auto b = phase < 0. ? interpolate(reference, index - 1, 1. + phase)
                                      : interpolate(reference, index, phase);
            const auto half = i >= reference.size() / 2;
            const auto x = bandpassed[begin + i];
            gram[half].add(b);
            all.add(b);
            dots[half] += x * b;
            powers[half] += x * x;
        }
        if (!(powers[0] > 0. && powers[1] > 0.)) return false;
        const auto dot = dots[0] + dots[1];
        if (all.energy(dot) < minimum_fit * (powers[0] + powers[1])) return false;

        // Require matching quadrature phase and a positive fit in both
        // halves. One impulse or a short correlated fragment is insufficient.
        const auto first = gram[0].coefficients(dots[0]);
        const auto last = gram[1].coefficients(dots[1]);
        return (first * std::conj(last)).real() > .45 * std::abs(first) * std::abs(last) &&
               gram[0].energy(dots[0]) >= minimum_half_fit * powers[0] &&
               gram[1].energy(dots[1]) >= minimum_half_fit * powers[1];
    }

    bool match(std::span<const float> input, std::size_t first, std::size_t last,
               std::stop_token stop) {
        const auto padding = 2 * guard_half;
        if (stop.stop_requested() || first > last || last - first > maximum_span ||
            first < padding || last > input.size() || word_samples + padding > input.size() - last)
            return false;
        try {
            const auto raw = input.subspan(first - padding, last - first + word_samples + 2 * padding);
            filter(raw, guard_filter, stop);
            std::ranges::fill(bandpassed, 0.);
            // No wrapped samples reach this complete-support interval.
            for (std::size_t i = guard_half; i < raw.size() - guard_half; ++i)
                bandpassed[i] = transformed[i].real();

            const auto candidate = nominate(last - first, stop);
            return candidate && qualify(*candidate) && !stop.stop_requested();
        } catch (const Error&) {
            if (stop.stop_requested()) return false;
            throw;
        }
    }

    std::size_t workspace_bytes() const noexcept {
        auto bytes = sizeof(*this) + fft_plan.working_bytes();
        for (const auto* vector : {&guard_filter, &data_filter, &signed_filter, &transformed, &correlation,
                                   &reference, &spectrum_conjugated})
            bytes += vector->capacity() * sizeof(Complex);
        for (const auto* vector : {&bandpassed, &energy_prefix, &scores})
            bytes += vector->capacity() * sizeof(double);
        return bytes;
    }
};

TerminalNoiseMatcher::TerminalNoiseMatcher(std::uint32_t rate) : impl_(std::make_unique<Impl>(rate)) {}
TerminalNoiseMatcher::~TerminalNoiseMatcher() = default;
TerminalNoiseMatcher::TerminalNoiseMatcher(TerminalNoiseMatcher&&) noexcept = default;
TerminalNoiseMatcher& TerminalNoiseMatcher::operator=(TerminalNoiseMatcher&&) noexcept = default;

bool TerminalNoiseMatcher::match(std::span<const float> input, std::size_t first,
                                  std::size_t last, std::stop_token stop) {
    return impl_->match(input, first, last, stop);
}

std::size_t TerminalNoiseMatcher::template_samples() const noexcept { return impl_->word_samples; }
std::size_t TerminalNoiseMatcher::support_padding() const noexcept { return 2 * impl_->guard_half; }
std::size_t TerminalNoiseMatcher::maximum_start_span() const noexcept { return impl_->maximum_span; }
std::size_t TerminalNoiseMatcher::fsk_filter_padding() const noexcept { return impl_->data_half; }
std::size_t TerminalNoiseMatcher::workspace_bytes() const noexcept { return sizeof(*this) + impl_->workspace_bytes(); }

bool TerminalNoiseMatcher::filter_fsk(std::span<const float> input, std::span<float> output,
                                       std::stop_token stop) {
    return impl_->filter_centered(input, output, false, stop);
}

bool TerminalNoiseMatcher::filter_signed_tones(std::span<const float> input, std::span<float> output,
                                               std::stop_token stop) {
    return impl_->filter_centered(input, output, true, stop);
}

long double TerminalNoiseMatcher::signed_tone_filter_l1_upper() {
    impl_->prepare_signed_filter({});
    return impl_->signed_filter_l1;
}

long double TerminalNoiseMatcher::signed_tone_filter_roundoff_upper(long double input_peak) {
    if (!(input_peak >= 0.L) || !std::isfinite(input_peak))
        throw Error("Invalid Fast FSK signed-tone filter input peak");
    impl_->prepare_signed_filter({});
    return std::nextafter(impl_->signed_filter_roundoff * input_peak + std::numeric_limits<float>::min(),
        std::numeric_limits<long double>::infinity());
}

} // namespace datapump::fast::fsk
