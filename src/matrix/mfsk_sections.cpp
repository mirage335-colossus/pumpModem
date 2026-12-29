#include "mfsk_sections.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

namespace datapump::matrix {

unsigned Search::mfsk_section_looks(const Profile& p) const {
    if (!p.coded_mfsk || p.mfsk_looks < 20 || p.fhss.enabled() || p.guarded_hops() ||
        p.position_count() < 16 || p.position_count() > 64 || p.wide_offset_pool() ||
        p.satellite_channel || satellite_carrier_tracking || p.so131_narrow ||
        helper_assistance || (spread && spread_bins != 1) || wide_offset_guard_hz > 0 ||
        !(carrier_radius_hz >= 0. && carrier_radius_hz <= p.mfsk_frequency_bin_hz()) || !suppress_interference)
        return 0;
    // Preserve very long coherent integrations on disciplined paths.
    // Split exactly at section boundaries and charge at most half a cycle
    // of propagation spread. A wide frequency envelope can shorten the
    // section again to keep the half-bin grid at most 29 coefficients wide.
    const unsigned base = p.mfsk_base_look_samples();
    if (mfsk_coherent_symbol && p.mfsk_looks > Profile::mfsk_regular_looks) return 0;
    constexpr unsigned max_samples = 640 * 8000 / 1000;
    for (unsigned n = std::min(p.mfsk_looks, max_samples / base); n >= 4; --n)
        if (p.mfsk_looks % n == 0 && carrier_radius_hz * (n * base) <= 7. * p.iq_rate() &&
            mfsk_section_doppler_hz * (n * base) <= .5 * p.iq_rate())
            return n;
    return 0;
}

namespace detail {

unsigned MfskSections::bands(const Profile& p, const Search& s, unsigned length) {
    if (!length) throw Error("Ineligible Matrix MFSK coherent section profile.");
    // Nearest centre is within a quarter cycle over a section. A small
    // bounded error can use just the original on-frequency coefficient.
    const auto cycles = s.carrier_radius_hz * (length * p.mfsk_base_look_samples()) / p.iq_rate();
    return 1 + 2 * unsigned(std::floor(2. * cycles + .5));
}

std::size_t MfskSections::workspace(const Profile& p, const Search& s) {
    const unsigned n = s.mfsk_section_looks(p);
    if (!n) return 0;
    const auto step = std::gcd(n, p.mfsk_history_step() / p.mfsk_projection_step());
    const auto b = bands(p, s, n);
    const auto width = p.position_count() * b;
    return sizeof(MfskSections) + 2 * b * sizeof(double) + 3 * n * p.position_count() * sizeof(Sample) +
           (2 * n * b + width) * sizeof(Phasor) +
           (p.mfsk_looks / step * sizeof(float) + n / step * sizeof(double)) * width;
}

MfskSections::MfskSections(const Profile& p, const Search& s)
    : positions_(unsigned(p.position_count())), looks_(p.mfsk_looks),
      length_(s.mfsk_section_looks(p)), bands_(bands(p, s, length_)),
      step_(std::gcd(length_, p.mfsk_history_step() / p.mfsk_projection_step())),
      width_(bands_ * positions_), coherent_(s.mfsk_coherent_symbol),
      scale_(3.f * p.mfsk_base_look_samples() * std::sqrt(float(looks_))),
      delayed_(3 * positions_ * length_), rotations_(2 * length_ * bands_), sums_(width_),
      history_(looks_ / step_ * width_), energy_(length_ / step_ * width_),
      excess_(bands_), gain_(bands_, 1.) {
    for (unsigned t = 0; t < 2 * length_; ++t)
        for (unsigned b = 0; b < bands_; ++b)
            rotations_[t * bands_ + b] = std::polar(1., -std::numbers::pi *
                (int(b) - int(bands_ / 2)) * t / length_);
}

void MfskSections::reset() {
    std::ranges::fill(delayed_, Sample{});
    std::ranges::fill(sums_, Phasor{});
    std::ranges::fill(history_, 0.f);
    std::ranges::fill(energy_, 0.);
    std::ranges::fill(excess_, 0.);
    std::ranges::fill(gain_, 1.);
}

void MfskSections::track() {
    // Different keyed positions share the same oscillator error. Estimate
    // which offsets keep showing excess energy. Use overlapping snapshots
    // with a time constant of 48 sections, regardless of the publish stride.
    // Limit each contribution, and retain at least a third of the strongest
    // weight everywhere so no offset becomes inaccessible after a fade.
    double total = 0.;
    for (auto value : sums_) total += std::norm(value);
    const double inverse = total > 1.e-8 ? width_ / total : 0.;
    double mean = 0.;
    for (unsigned b = 0; b < bands_; ++b) {
        double score = 0.;
        for (unsigned i = 0; i < positions_; ++i)
            score += std::clamp(inverse * std::norm(sums_[b * positions_ + i]) - 2.5, 0., 8.);
        excess_[b] += (score - excess_[b]) * step_ / (48. * length_);
        mean += excess_[b];
    }
    mean /= bands_;
    for (unsigned b = 0; b < bands_; ++b)
        gain_[b] = 1. + std::clamp(4. * (excess_[b] - mean - .25), 0., 2.);
}

void MfskSections::observe(std::span<const Sample> fft, unsigned low, unsigned spacing,
                           std::uint64_t next) {
    // Absolute look indices keep the rotation stable even after days.
    // A coefficient one section old has the same phase for even offsets
    // and the opposite phase for odd offsets on this half-bin grid.
    const auto phase = next % length_;
    auto* delayed = delayed_.data() + phase * 3 * positions_;
    const auto* rotation = rotations_.data() + next % (2 * length_) * bands_;
    for (unsigned b = 0; b < bands_; ++b) {
        auto* sum = sums_.data() + b * positions_;
        const int delta = int(b) - int(bands_ / 2);
        // The nearest padded FFT bin avoids the centre coefficient's
        // roll-off at large detuning. All three use the same look origin.
        const int edge = 2 * std::abs(delta) > int(length_) ? (delta > 0 ? 1 : -1) : 0;
        const bool odd = (b ^ (bands_ / 2)) & 1;
        for (unsigned i = 0; i < positions_; ++i) {
            const auto value = fft[(i * spacing - low + edge) & (fft.size() - 1)];
            const auto old = delayed[(edge + 1) * positions_ + i];
            sum[i] += rotation[b] * (Phasor(value) - Phasor(odd ? -old : old));
        }
    }
    for (unsigned j = 0; j < 3; ++j)
        for (unsigned i = 0; i < positions_; ++i)
            delayed[j * positions_ + i] = fft[(i * spacing - low + j - 1) & (fft.size() - 1)];
    // Accumulate *disjoint* sections for each possible ending phase.
    // The GCD also covers long histories that publish only every Nth look.
    if ((next + 1) % step_) return;
    auto* old = history_.data() + (next % looks_) / step_ * width_;
    auto* energy = energy_.data() + phase / step_ * width_;
    for (unsigned j = 0; j < width_; ++j) {
        const float value = float(std::norm(sums_[j]));
        energy[j] += double(value) - old[j];
        old[j] = value;
    }
    if (bands_ > 1) track();
}

void MfskSections::combine(std::span<float> power, std::uint64_t next) const {
    const auto* energy = energy_.data() + (next % length_) / step_ * width_;
    // A single section frequency can place a real tone in a phase null
    // even inside the short FFT's main lobe. Keep the original incoherent
    // power in that case. In white noise its standard deviation is lower
    // by sqrt(section length) for one independent bin.
    const double short_gain = bands_ == 1 && !coherent_ ? std::sqrt(double(length_)) : 0.;
    double total = 0.;
    for (unsigned i = 0; i < positions_; ++i) {
        double best = 0.;
        for (unsigned b = 0; b < bands_; ++b)
            best = std::max(best, gain_[b] * energy[b * positions_ + i]);
        // Before maximization each offset and the full hold have equal
        // expected power in white noise. Keep full-symbol phase evidence
        // if it was selected by the link planner.
        if (coherent_) best = .35 * power[i] + .65 * best;
        else if (short_gain) best += short_gain * power[i];
        power[i] = float(best);
        total += power[i];
    }
    if (!(total > 1.e-8)) {
        std::ranges::fill(power.first(positions_), 0.f);
        return;
    }
    // Bound individual lines, then the leverage of the entire row. This
    // transformation uses no placement, key, or nominated word. The normal
    // scorer still computes the exact conditional moments and bright-row tail.
    double mean = 0., second = 0.;
    for (float& v : power.first(positions_)) {
        v = float(std::min(5., v * positions_ / total));
        mean += v;
        second += v * v;
    }
    mean /= positions_;
    const auto scale = float(scale_ / std::sqrt(std::max(.45, second / positions_ - mean * mean)));
    for (float& v : power.first(positions_)) v *= scale;
}

} // namespace detail
} // namespace datapump::matrix
