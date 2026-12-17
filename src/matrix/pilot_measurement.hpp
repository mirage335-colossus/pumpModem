#pragma once

#include "datapump/matrix/modem.hpp"
#include "../search_fft.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace datapump::matrix::detail {

// Measure a pair of Matrix pilots in one continuous 32 ms observation.
// The caller supplies the residual interval in the current receiver frame.
class PilotMeasurement {
    static unsigned size(unsigned rate) {
        if (rate != 8000 && rate != 16000 && rate != 32000)
            throw std::invalid_argument("Unsupported Matrix pilot sample rate");
        return rate * 32 / 1000;
    }
    unsigned rate_, count_;
    modem::detail::search_fft::FloatPlan plan_;
    std::vector<Sample> fft_;
    std::vector<float> window_, power_;
public:
    explicit PilotMeasurement(unsigned rate)
        : rate_(rate), count_(size(rate)), plan_(2 * count_),
          fft_(2 * count_), window_(count_), power_(2 * count_) {
        for (unsigned i = 0; i < count_; ++i)
            window_[i] = float(.5 - .5 * std::cos(2 * std::numbers::pi * i / count_));
    }
    std::size_t look_samples() const { return count_; }
    std::size_t working_bytes() const {
        return sizeof(*this) + plan_.working_bytes() +
            fft_.capacity() * sizeof(Sample) +
            (window_.capacity() + power_.capacity()) * sizeof(float);
    }

    std::optional<double> measure(std::span<const Sample> input, double min_hz, double max_hz,
                                  std::stop_token stop = {}) {
        if (input.size() != count_ || !std::isfinite(min_hz) || !std::isfinite(max_hz) || min_hz > max_hz)
            return {};
        // Both pilots must lie within the sampled Nyquist interval.
        min_hz = std::max(min_hz, -double(rate_) / 2. + 1250.);
        max_hz = std::min(max_hz, rate_ / 2. - 1250.);
        if (min_hz > max_hz) return {};
        double energy = 0;
        for (unsigned i = 0; i < count_; ++i) {
            energy += std::norm(input[i]);
            fft_[i] = input[i] * window_[i];
        }
        if (!(energy > 0.) || !std::isfinite(energy)) return {};
        std::fill(fft_.begin() + count_, fft_.end(), Sample{});
        modem::detail::search_fft::fft(fft_, false, plan_, stop);
        const int n = int(fft_.size());
        const double bin = double(rate_) / n;
        for (int i = 0; i < n; ++i) {
            power_[i] = std::norm(fft_[i]);
            if (!std::isfinite(power_[i])) return {};
        }
        const auto power = [&](int i) { return double(power_[(i % n + n) % n]); };
        // Search peaks of the stronger high pilot, then verify the low
        // pilot at the measured separation. The Hann main lobe spans bins.
        const int first = int(std::ceil((min_hz + 1250.) / bin));
        const int last = int(std::floor((max_hz + 1250.) / bin));
        double best = 0., center = 0.;
        const auto frequency = [&](int i) {
            const double a = std::log(std::max(power(i-1), 1.e-30));
            const double b = std::log(std::max(power(i), 1.e-30));
            const double c = std::log(std::max(power(i+1), 1.e-30));
            const double den = a - 2*b + c;
            return (i + (den < -1.e-9 ? std::clamp(.5 * (a-c) / den, -.5, .5) : 0.)) * bin;
        };
        for (int i = first - 1; i <= last + 1; ++i) {
            const double high = power(i);
            if (high < power(i-1) || high <= power(i+1)) continue;
            const double high_hz = frequency(i);
            const double target = high_hz - 2500.;
            const int near = int(std::lround(target / bin));
            for (int j = near-1; j <= near+1; ++j) {
                const double low = power(j);
                if (low < power(j-1) || low <= power(j+1)) continue;
                const double low_hz = frequency(j);
                const double estimate = (high_hz + low_hz) / 2.;
                if (estimate < min_hz || estimate > max_hz || std::abs(high_hz-low_hz-2500.) > 20.)
                    continue;
                // Require both lines to explain a substantial fraction of
                // the observed energy, with their expected power ratio.
                const double ratio = low / high;
                const double expected_peak = .25 * count_ * energy;
                if (ratio < .25 || ratio > .85 || low < .10 * expected_peak || high < .25 * expected_peak)
                    continue;
                const double score = std::sqrt(low * high);
                if (score > best) { best = score; center = estimate; }
            }
        }
        if (!best) return {};
        return center;
    }
};
} // namespace datapump::matrix::detail
