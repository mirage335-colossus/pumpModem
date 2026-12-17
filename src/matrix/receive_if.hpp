#pragma once

#include "datapump/matrix/modem.hpp"
#include "datapump/matrix/ssb_filter.hpp"
#include "../search_fft.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <iterator>
#include <numbers>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <vector>

namespace datapump::matrix::detail {

inline double ssb_width_hz(SsbFilter filter) {
    switch (filter) {
    case SsbFilter::off: return 0.;
    case SsbFilter::soft_2400:
    case SsbFilter::sharp_2400: return 2400.;
    case SsbFilter::wide_soft_3000:
    case SsbFilter::wide_sharp_3000: return 3000.;
    }
    throw std::invalid_argument("Invalid Matrix SSB filter");
}

// IC-7100 receive simulation. A complex FIR retains the different upper
// and lower USB flanks. Overlap-add keeps the causal response continuous
// across arbitrary renderer, pilot-observation and radio dial boundaries.
class ReceiveIf {
    using Plan = modem::detail::search_fft::FloatPlan;
    Plan plan_;
    std::vector<Sample> response_, work_, overlap_;
    double low_hz_ = 0., high_hz_ = 0.;

    static double gain(double hz, bool wide, bool soft) {
        // A. Farson, IC-7100 User Evaluation & Test Report, issue 3,
        // Tables 6–7. Anchor the measured 250–2800 Hz sweep at 1500 Hz
        // in the tuned IF. The outer skirts interpolate the approximate
        // -60 dB width. See docs/matrix-modem.md for the measurement limits.
        struct Point { double audio, sharp_db, soft_db; };
        static constexpr Point points[]{
            {-550, -120, -120}, {-250, -60, -60}, {0, -43, -43}, {200, -22, -23}, {225, -9, -12},
            {250, -3, -7.7}, {300, .2, -5.3}, {400, 0, -4.5}, {500, 0, -3.1},
            {750, -.1, -1.2}, {1000, 0, 0}, {2000, -.8, -.6}, {2500, -1.4, -4.7},
            {2700, -2, -7.5}, {2750, -7, -11}, {2800, -22, -23},
            {3000, -43, -43}, {3250, -60, -60}, {3550, -120, -120}
        };
        // For FIL1 expand the inner passband, retaining the transition
        // widths in Hz of the measured FIL2 rather than scaling the skirts.
        if (wide) hz = std::abs(hz) <= 1500. ? hz * .8 : hz - std::copysign(300., hz);
        const double audio = 1500. + hz;
        const auto next = std::ranges::lower_bound(points, audio, {}, &Point::audio);
        if (next == std::begin(points) || next == std::end(points)) return 0.;
        const auto& before = next[-1];
        const double t = (audio - before.audio) / (next->audio - before.audio);
        const auto db = soft ? std::lerp(before.soft_db, next->soft_db, t) :
                               std::lerp(before.sharp_db, next->sharp_db, t);
        return std::pow(10., db / 20.);
    }

    static std::size_t fft_size(int rate) {
        if (rate != 3200 && rate != 8000 && rate != 16000 && rate != 32000)
            throw std::invalid_argument("Invalid Matrix SSB filter sample rate");
        return std::bit_ceil(2 * tail_samples(rate));
    }

public:
    static constexpr std::size_t tail_samples(int rate) { return 2 * ((rate * 16 + 500) / 1000); }
    static std::size_t workspace_bytes(int rate) {
        // Two FFT buffers, the plan's N-1 twiddles and the complete tail.
        return sizeof(ReceiveIf) + (3 * fft_size(rate) - 1 + tail_samples(rate)) * sizeof(Sample);
    }

    ReceiveIf(int rate, SsbFilter filter)
        : plan_(fft_size(rate)), response_(plan_.maximum), work_(plan_.maximum), overlap_(tail_samples(rate)) {
        namespace transform = modem::detail::search_fft;
        const auto width = ssb_width_hz(filter);
        if (!width) throw std::invalid_argument("An enabled Matrix SSB filter is required");
        const bool soft = filter == SsbFilter::soft_2400 || filter == SsbFilter::wide_soft_3000;
        const int n = int(plan_.maximum), half = int(overlap_.size() / 2);
        const double step = double(rate) / n;
        for (int k = 0; k < n; ++k)
            work_[k] = float(gain((k <= n/2 ? k : k-n) * step, width == 3000., soft));
        transform::fft(work_, true, plan_);
        // Center for constant delay, then taper the outer half to control
        // truncation ripple without flattening the steep measured shoulders.
        for (int i = -half; i <= half; ++i) {
            const double edge = std::max(0., 2. * std::abs(i) / half - 1.);
            response_[i + half] = work_[(i+n)%n] * float(.5 + .5 * std::cos(std::numbers::pi * edge));
        }
        transform::fft(response_, false, plan_);
        // Find the realized -6 dB edges for wrong-key exposure, including
        // the finite extent of the sampled IF at 3.2 ksample/s.
        const auto edge = [&](int direction) {
            const double cutoff = std::pow(10., -6./20.);
            double previous = std::abs(response_[0]);
            for (int k = 1; k <= n/2; ++k) {
                const double current = std::abs(response_[direction > 0 ? k : n-k]);
                if (current <= cutoff)
                    return direction * step * (k-1 + (previous-cutoff)/(previous-current));
                previous = current;
            }
            return direction * rate * .5;
        };
        low_hz_ = edge(-1);
        high_hz_ = edge(1);
    }

    double low_hz() const { return low_hz_; }
    double high_hz() const { return high_hz_; }

    void process(std::span<Sample> samples, std::stop_token stop) {
        namespace transform = modem::detail::search_fft;
        while (!samples.empty() && !stop.stop_requested()) {
            const auto count = std::min(work_.size() - overlap_.size(), samples.size());
            std::copy_n(samples.begin(), count, work_.begin());
            std::fill(work_.begin() + count, work_.end(), Sample{});
            transform::fft(work_, false, plan_, stop);
            transform::multiply_spectra(work_, work_, response_, stop);
            transform::fft(work_, true, plan_, stop);
            for (std::size_t i = 0; i < overlap_.size(); ++i) work_[i] += overlap_[i];
            std::copy_n(work_.begin(), count, samples.begin());
            std::copy_n(work_.begin() + count, overlap_.size(), overlap_.begin());
            samples = samples.subspan(count);
        }
    }
};

} // namespace datapump::matrix::detail
