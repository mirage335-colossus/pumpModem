#include "interference.hpp"
#include "long_power.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace datapump::matrix::detail {
namespace {
// A 64 ms view resolves an ordinary 8 kHz audio birdie to 15.625 Hz.
// Keep the RF notch narrow on finer grids and slow links.
unsigned frame_size(const Profile& p) {
    return p.iq_rate() == sample_rate ? (p.long_tone_energy() ? 2048 : 1024) :
        std::clamp(p.iq_rate() * 64u / 1000u, 512u, 2048u);
}
constexpr float tau = 2 * std::numbers::pi_v<float>;
}

bool LineGuard::eligible(const Profile& p, const Search& s) {
    // A hop changes RF coordinates. A five-position Sub9 capture has
    // insufficient independent reference spectrum for this detector.
    return s.suppress_interference && !p.guarded_hops() && !p.fhss.enabled() &&
           !p.sub9() && p.position_count() >= 16 && !s.helper_assistance &&
           !uses_satellite_floor(p, s);
}

std::size_t LineGuard::workspace(const Profile& p, const Search& s) {
    if (!eligible(p, s)) return 0;
    return sizeof(LineGuard) + frame_size(p) * (2 * sizeof(Sample) + 4 * sizeof(float)) +
           (p.long_tone_energy() ? LongPower::staging_bytes : 0);
}

LineGuard::LineGuard(const Profile& p, const Search& s, std::size_t longest_tone)
    : size_(frame_size(p)), edge_(std::min(size_ / 2 - 4,
          unsigned(1100. * size_ / p.iq_rate_hz()))),
      confirm_(unsigned(std::max<std::uint64_t>(5, 2 + (3ULL * longest_tone + size_ - 1) / size_))),
      spacing_(float(p.iq_rate_hz() / size_)),
      max_step_(s.satellite_carrier_tracking ? 1.75f : 1.1f),
      width_budget_(float(std::min(165., .09 * p.tone_spacing_hz() * p.position_count())) / spacing_),
      excursion_(s.satellite_carrier_tracking ? 2.f + 2.f * s.carrier_radius_hz / spacing_ :
                                               std::numeric_limits<float>::infinity()),
      plan_(size_), frame_(size_), window_(size_), power_(size_), trend_(size_), sorted_(2 * edge_ + 1) {
    for (unsigned i = 0; i < size_; ++i) window_[i] = .5f - .5f * std::cos(tau * i / size_);
}

void LineGuard::reset() {
    used_ = 0;
    tracks_ = {};
    std::ranges::fill(trend_, 0.f);
}

void LineGuard::tune(Track& t, float width) {
    const auto radius = std::exp(-tau * width / size_);
    // Satellite IQ is already Doppler-corrected. Once one continuous
    // ridge has travelled beyond *both* ends of the allowed residual
    // envelope (plus two detector bins), compensate the lag of the
    // smoothed spectrum. Never infer a terrestrial origin from slope
    // alone or extrapolate more than half a bin into a crossing.
    const float swept = std::clamp(std::abs(t.bin-t.first_bin) - excursion_, 0.f, 1.f);
    const float lead = swept * std::clamp(2.5f*t.velocity, -.5f, .5f);
    t.zero = std::polar(1.f, tau * (t.bin+lead) / size_);
    t.pole = radius * t.zero;
    t.gain = .5f * (1.f + radius);
}

// Measure only narrow local maxima. Normalizing to the in-band median
// avoids thresholds that depend on ADC units, link gain or off-band zeros.
// The Hann three-bin interpolator estimates sub-bin frequency without
// needing a longer transform. Retain distinct peaks in descending order.
void LineGuard::analyze(std::stop_token stop) {
    ++report_.frames;
    modem::detail::search_fft::fft(frame_, false, plan_, stop);
    const auto mask = size_ - 1;
    for (unsigned i = 0; i < size_; ++i) power_[i] = std::norm(frame_[i]);
    float strongest = 0.f;
    for (unsigned i = 0; i < sorted_.size(); ++i) {
        sorted_[i] = power_[(i - edge_) & mask];
        strongest = std::max(strongest, sorted_[i]);
    }
    auto middle = sorted_.begin() + edge_;
    std::nth_element(sorted_.begin(), middle, sorted_.end());
    const auto floor = *middle;
    // A phase-noisy line can move its instantaneous maximum to either
    // shoulder. Track the center of the short-term spectrum, requiring
    // fresh power too so one isolated impulse cannot confirm a track.
    // A noiseless test tone or band-limited source can have a zero
    // median. Keep the shape of its main lobe and ignore roundoff.
    const float reference = std::max({floor, strongest * 1.e-8f, 1.e-30f});
    for (unsigned i = 0; i < size_; ++i) {
        const float ratio = std::min(1.e8f, power_[i] / reference);
        trend_[i] += .30f * (ratio - trend_[i]);
    }
    std::array<Peak, capacity> peaks{};
    unsigned count = 0;
    for (int bin = -int(edge_); bin <= int(edge_); ++bin) {
        const auto k = unsigned(bin) & mask;
        const float v = trend_[k];
        if (!(v > 10.f && v > peaks.back().power)) continue;
        const float a = trend_[(k - 1) & mask], b = trend_[(k + 1) & mask];
        if (v <= a || v < b) continue;
        if (power_[k]+power_[(k-1) & mask]+power_[(k+1) & mask] < 12*reference) continue;
        const auto left = std::sqrt(a), right = std::sqrt(b);
        const auto center = bin + 2 * (right - left) / (left + 2 * std::sqrt(v) + right);
        // Two noise bins have expected total 2 / log(2) in median
        // units. Do not mistake their floor for an oscillator skirt.
        const auto skirt = std::max(0.f, trend_[(k - 2) & mask] +
                                     trend_[(k + 2) & mask] - 2.88539f) / v;
        unsigned i = std::min(count, capacity - 1);
        while (i && v > peaks[i-1].power) {
            peaks[i] = peaks[i-1];
            --i;
        }
        peaks[i] = {center, v, skirt};
        count = std::min(capacity, count + 1);
    }

    // Once per disjoint frame. No raw IQ retention or counter growth
    // proportional to the duration of a slow word. A track may follow a
    // sweeping carrier in the Doppler-corrected frame. A slope on its own
    // never classifies a line or changes the declared receiver search.
    std::array<bool, capacity> matched{};
    for (unsigned i = 0; i < count; ++i) {
        const auto& p = peaks[i];
        unsigned best = capacity;
        float distance = max_step_;
        for (unsigned j = 0; j < capacity; ++j) {
            const auto& t = tracks_[j];
            if (matched[j] || !t.seen) continue;
            const float d = std::abs(p.bin - t.bin - t.velocity);
            if (d < distance) { distance = d; best = j; }
        }
        if (best == capacity) {
            for (unsigned j = 0; j < capacity; ++j)
                if (!tracks_[j].seen) { best = j; break; }
            if (best == capacity) continue;
            tracks_[best].first_bin = tracks_[best].bin = p.bin;
        }
        auto& t = tracks_[best];
        matched[best] = true;
        const float step = p.bin - t.bin;
        t.velocity = std::clamp(.75f * t.velocity + .25f * step, -max_step_, max_step_);
        t.bin += .65f * step + .35f * t.velocity;
        t.skirt = .7f * t.skirt + .3f * p.skirt;
        t.seen = std::min(confirm_, t.seen + 1);
        t.misses = 0;
    }
    float budget = width_budget_;
    unsigned active = 0;
    for (unsigned j = 0; j < capacity; ++j) {
        auto& t = tracks_[j];
        if (!t.seen) continue;
        if (!matched[j]) {
            if (t.seen < confirm_ || ++t.misses > 2) { t = {}; continue; }
            t.bin += t.velocity;
        }
        if (t.seen < confirm_) continue;
        // Broaden for a decorrelated line or a moving track, never more
        // than a small fraction of the physical DATA band in aggregate.
        const auto width = std::min(budget, .35f + std::min(2.9f,
            5.f * std::sqrt(std::max(0.f, t.skirt-.02f)) + 4.f*std::abs(t.velocity)));
        if (width < .35f) { t = {}; continue; }
        budget -= width;
        tune(t, width);
        ++active;
    }
    report_.max_lines = std::max(report_.max_lines, active);
}

void LineGuard::condition(std::span<Sample> iq, std::stop_token stop) {
    while (!iq.empty()) {
        const auto n = std::min<std::size_t>(size_ - used_, iq.size());
        auto block = iq.first(n);
        iq = iq.subspan(n);
        for (unsigned i = 0; i < n; ++i) frame_[used_ + i] = block[i] * window_[used_ + i];
        bool active = false;
        for (auto& t : tracks_) {
            if (t.seen < confirm_) continue;
            active = true;
            // Two one-sided complex DC blockers translated to the measured
            // frequency. Unit opposite-band gain, no image notch. Fade in
            // instead of switching abruptly, retaining a small direct path.
            for (auto& z : block) {
                const Sample input = z;
                for (auto& s : t.stages) {
                    const auto out = t.gain * (z - t.zero * s.x) + t.pole * s.y;
                    s.x = z;
                    s.y = z = out;
                }
                t.mix = std::min(.999f, t.mix + 8.f / size_);
                z = input + t.mix * (z - input);
            }
        }
        if (active) report_.conditioned_samples += n;
        used_ += unsigned(n);
        if (used_ == size_) {
            analyze(stop);
            used_ = 0;
        }
    }
}

} // namespace datapump::matrix::detail
