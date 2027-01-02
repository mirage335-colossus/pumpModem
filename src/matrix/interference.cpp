#include "interference.hpp"
#include "../dsp_cancelled.hpp"
#include "long_power.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>

namespace datapump::matrix::detail {

std::size_t receive_batch_samples(const Profile& p, bool grouped_calendar) {
    constexpr std::size_t ordinary=16384, fixed_limit=131072;
    if (p.long_tone_energy()) return LongPower::maximum_batch_samples;
    return grouped_calendar ? std::clamp(2*p.block_samples(),ordinary,fixed_limit) : ordinary;
}

namespace {
// A 64 ms view resolves an ordinary 8 kHz audio birdie to 15.625 Hz.
// Keep the RF notch narrow on finer grids and slow links.
unsigned frame_size(const Profile& p) {
    return p.iq_rate() == sample_rate ? (p.long_tone_energy() ? 2048 : 1024) :
        std::clamp(p.iq_rate() * 64u / 1000u, 512u, 2048u);
}
unsigned fine_size(const Profile& p) {
    return p.iq_rate() == sample_rate ? frame_size(p) : 4 * frame_size(p);
}
unsigned tile_size(const Profile& p) {
    return p.iq_rate() == sample_rate ? 32 : frame_size(p) / 8;
}
unsigned confirmation(std::size_t hold, unsigned size) {
    return unsigned(std::max<std::uint64_t>(5, 2 + (3ULL * hold + size - 1) / size));
}
unsigned dense_confirmation(std::size_t hold, unsigned fine) {
    return 2 + unsigned(3ULL * hold / fine);
}
std::size_t transfer_size(const Profile& p, const Search& s) {
    const auto frame=frame_size(p);
    const auto batch=receive_batch_samples(p,s.configured_start && s.coarse_group_batching);
    return (batch+frame-1)/frame*frame;
}
std::size_t ring_size(std::size_t delay, std::size_t transfer) {
    // A wrap in the analysis cursor must not break a full output batch.
    return ((delay+transfer-1)/transfer+1)*transfer;
}
std::size_t history_size(const Profile& p, std::size_t hold) {
    // On extreme multi-hour holds retain only the most recent prefix
    // evidence. Never shorten the actual confirmation test to fit RAM.
    const auto size = frame_size(p), fine = fine_size(p);
    return std::min<std::size_t>(4 * 1024 * 1024, std::max(
        std::size_t(confirmation(hold,size)) * size,
        std::size_t(dense_confirmation(hold,fine)) * fine));
}
bool raw_scope(const Profile& p, const Search& s) {
    return !p.coded_mfsk && s.keep_detector && s.keep_tone_scope;
}
constexpr float tau = 2 * std::numbers::pi_v<float>;

// Look for two separated sources. A single strong DATA tone can light
// many rectangular bins. Hann's main lobe and its immediate shoulders
// count only once. Use one independent bin per unpadded resolution cell.
bool competing_peaks(std::span<const Sample> fft, std::span<float> power, float reference) {
    const unsigned mask = unsigned(fft.size()) - 1, cells = unsigned(power.size());
    unsigned strongest = 0;
    for (unsigned i = 0; i < cells; ++i) {
        const auto k = 2*i - cells;
        const auto sides = fft[(k-2) & mask] + fft[(k+2) & mask];
        power[i] = std::norm(fft[k & mask] - .5f*sides);
        if (power[i] > power[strongest]) strongest = i;
    }
    // The cosine taper raises mean noise power by a factor of 1.5.
    for (unsigned i = 0; i < cells; ++i)
        if ((i+2 < strongest || i > strongest+2) && power[i] > 6.f*1.5f*reference) return true;
    return false;
}
}

MfskPassband::Update MfskPassband::observe(std::span<const Sample> fft, unsigned edge) {
    const auto size = unsigned(fft.size());
    if ((size != 256 && size != 512) || edge >= capacity / 2)
        throw Error("Invalid Matrix passband dimensions.");
    if (count == block) {
        power = {};
        count = 0;
    }
    // Each unit-RMS base look has mean noise power size/2 per FFT bin.
    // Bound a keyed tone's influence on the noise reference. In sparse
    // clean spectra round-off and sidelobes cannot establish a noise floor.
    const auto look = .5f * size;
    float peak = 0;
    std::array<float,capacity> current;
    // A strong tone outside this particular search window can also
    // dominate the normalization. Its sidelobes are not a passband.
    for (unsigned k = (edge + 2) & ~1u; k < size - edge; k += 2)
        peak = std::max(peak, std::norm(fft[k]));
    for (unsigned i = 0; i <= 2 * edge; ++i) {
        const auto k = i - edge;
        const auto p = std::norm(fft[k & (size - 1)]);
        peak = std::max(peak, p);
        current[i] = std::min(p, 6.f * look) / look;
    }
    if (!(peak > 0) || ++age >= lifetime) {
        *this = {};
        return Update::reset;
    }
    if (peak > .25f * look * look) return Update::pending;
    for (unsigned i = 0; i <= 2 * edge; ++i)
        power[(i-edge) & (capacity-1)] += current[i];
    if (++count < block) return Update::pending;
    age = 0;
    return Update::ready;
}

std::uint64_t MfskPassband::missing(unsigned positions, unsigned step, int first, unsigned side, Edge* edge) const {
    // Use the actual aperture, not just its nominal centre. A shifted
    // tone can still land in the surviving part of a broad search.
    if (!positions || positions > 64 || side >= capacity / 2)
        throw Error("Invalid Matrix passband aperture.");
    std::array<float, 64> level{};
    for (unsigned i = 0; i < positions; ++i) {
        const auto begin = unsigned(first) + i * step - side;
        for (unsigned j = 0; j <= 2 * side; ++j)
            level[i] += power[(begin + j) & (capacity - 1)];
    }
    auto sorted = level;
    const auto reference = sorted.begin() + positions * 3 / 4;
    std::nth_element(sorted.begin(), reference, sorted.begin() + positions);
    // The upper quartile still represents the passband when half the
    // spectrum is gone. A few bright lines cannot set it on their own.
    const auto width = 2 * side + 1;
    if (edge) *edge = {.width=width, .broad=width > positions * step / 2};
    if (*reference < .02f * block * width) return 0;
    std::uint64_t mask = 0;
    for (unsigned i = 0; i < positions; ++i) {
        if (level[i] * 8.f < *reference) mask |= std::uint64_t{1} << i;
        else if (edge) {
            const auto begin = unsigned(first) + i * step - side;
            for (unsigned j = 0; j < width; ++j)
                edge->lost[i] += power[(begin+j) & (capacity-1)] * (8.f * width) < *reference;
            edge->partial += edge->lost[i];
        }
    }
    // Scattered dips between voice or comb peaks are poor evidence for
    // a filter. Require four neighbouring lost positions, or that much
    // lost width inside the shoulders of overlapping apertures.
    const auto adjacent = mask & (mask >> 1);
    if (!(adjacent & (adjacent >> 2)) && !(edge && edge->partial >= 4 * width)) {
        if (edge) *edge = {};
        return 0;
    }
    return mask;
}

bool MfskPassband::neutralize(std::span<float> row, std::uint64_t mask, const Edge* edge) {
    if (!mask && !(edge && edge->partial)) return false;
    if (row.size() > 64 || (row.size() < 64 && mask >> row.size()) || (edge && !edge->width))
        throw Error("Invalid Matrix passband row.");
    double kept = 0., lost = 0.;
    for (unsigned i = 0; i < row.size(); ++i)
        ((mask >> i) & 1 ? lost : kept) += row[i];
    const auto n = unsigned(std::popcount(mask));
    if (n >= row.size()) return false;
    // In a search covering over half the alphabet, a single bright
    // tone can dominate even the mean of the overlapping apertures.
    // Do not extrapolate it into the missing shoulders. A fully
    // erased position still contributes zero after centering.
    if (n && edge && edge->broad && edge->partial &&
        *std::max_element(row.begin(), row.end()) * row.size() > 1.75 * (kept + lost))
        edge = nullptr;
    const double support = double(row.size() - n) - (edge ? double(edge->partial) / edge->width : 0.);
    if (!(support > 0.)) return false;
    const float mean = float(kept / support);
    // The channel may reopen or a hop may change the passband. Require
    // current suppression as well as history before discarding evidence.
    if (n && lost >= .5 * n * mean) return false;
    // A broad aperture that straddles a filter edge also has a smaller
    // noise expectation. Supply only the missing share of the common
    // mean, leaving the measured excess and the actual signal loss intact.
    if (edge && edge->partial) {
        const auto bin = mean / edge->width;
        for (unsigned i = 0; i < row.size(); ++i) row[i] += edge->lost[i] * bin;
    }
    while (mask) {
        row[std::countr_zero(mask)] = mean;
        mask &= mask - 1;
    }
    return true;
}

void SpectralGuard::set_missing(std::uint64_t mask) {
    // The old crash scale can be dominated by the stopband. Relearn
    // just that scale on a substantial change. Keep the independent
    // evidence for competing lines, even in a fluctuating comb.
    if (std::popcount(mask ^ missing) >= 4) {
        count = cursor = 0;
        typical = 0;
    }
    missing = mask;
}

void SpectralGuard::weight(std::span<Sample> fft, unsigned edge, unsigned looks,
                           float energy, bool learn) {
    const unsigned size = unsigned(fft.size()), mask = size - 1;
    if ((size != 256 && size != 512) || edge >= capacity / 2)
        throw Error("Invalid Matrix spectral guard dimensions.");
    if (!(energy > 1.e-20f)) return;

    // The input FFT is zero-padded by two and normalized to unit RMS.
    // Use independent bins across the central 2 kHz, including quiet
    // neighbours, so a single strong line cannot set its own noise floor.
    const unsigned cells = size / 8;
    const float samples = .5f * size;
    std::array<float, 64> powers;
    float peak = 0.f;
    unsigned available = 0;
    for (unsigned i = 0; i < cells; ++i) {
        const auto v = std::norm(fft[(2 * i - cells) & mask]);
        peak = std::max(peak, v);
        if (!((missing >> i) & 1)) powers[available++] = v;
    }
    // With just one or two looks, a strong keyed hold can have very
    // little diversity against the noise of a wide search. Preserve
    // its full contrast, including leakage into both neighbouring bins.
    // A shifted edge tone or an auxiliary carrier can fall outside
    // the central noise sample. Check the entire physical spectrum.
    if (looks <= 2) {
        for (unsigned k = 0; k < size; k += 2) {
            const float height = std::norm(fft[k]);
            if (height <= .25f * samples * samples) continue;
            const float lobe = height + std::norm(fft[(k - 2) & mask]) + std::norm(fft[(k + 2) & mask]);
            // A window crossing a keyed transition can still have a
            // clear majority lobe. A 65% gate intermittently suppressed
            // clean one-look RS-44 openings. Keep the separate 25%
            // centre test so a loose group of peaks cannot qualify.
            if (lobe > .58f * samples * samples) return;
        }
    }
    // Include every frequency in the actual interference check, but
    // estimate noise on the remaining passband. A median dominated by
    // stopband bins would otherwise classify usable DATA as a crash.
    if (!available) return;
    auto mid = powers.begin() + available / 2;
    std::nth_element(powers.begin(), mid, powers.begin() + available);
    float reference = *mid * std::numbers::log2e_v<float>; // exponential median to mean
    if (!(reference > peak * 1.e-5f && reference > 1.e-20f)) return;

    // A strong off-grid tone can spoil many bins of a rectangular
    // transform, including the median used for normalization. Wait for
    // repeated excess in the *untapered* independent bins. This keeps
    // the adaptive window from training its own trigger on clean noise.
    const bool excess = peak > 10.f * reference;
    const bool short_history = looks > 2 && looks < 20;
    if (short_history && learn) {
        const bool competing = excess && competing_peaks(fft, std::span(powers).first(cells), reference);
        competition += (float(competing) - competition) / 16.f;
    }
    const bool crowded = short_history && competition > .125f && occupancy > .25f;
    std::array<float, capacity> reduced;
    if (crowded) {
        // Spatially variant apodization in frequency. Each bin chooses
        // a cosine taper between rectangular and Hann by minimizing
        // |z-a*neighbors|^2. Neighbors are one unpadded bin away. Read
        // only the original transform. No second FFT or per-key pass.
        const auto power = [&](unsigned k) {
            const auto z = fft[k & mask];
            const auto sum = fft[(k-2) & mask] + fft[(k+2) & mask];
            const auto cross = z.real()*sum.real() + z.imag()*sum.imag();
            const float a = std::clamp(cross / (std::norm(sum)+1.e-20f),0.f,.5f);
            return std::norm(z-a*sum) / (1.f+2.f*a*a);
        };
        for (unsigned i = 0; i <= 2 * edge; ++i) reduced[i] = power(i-edge);
        available = 0;
        for (unsigned i = 0; i < cells; ++i) {
            if ((missing >> i) & 1) continue;
            const auto k = 2*i + edge - cells;
            powers[available++] = k <= 2*edge ? reduced[k] : power(2*i-cells);
        }
        std::nth_element(powers.begin(),mid,powers.begin()+available);
        auto low = powers.begin()+available/4;
        std::nth_element(powers.begin(),low,mid);
        // Blend two exponential-noise scale estimates if the upper
        // half is crowded. The taper is adaptive, so these are robust
        // scales, not an unbiased estimate of thermal noise.
        const float median = *mid * std::numbers::log2e_v<float>;
        constexpr float quartile = .28768207f; // -log(1 - 1/4)
        reference = std::min(median, .5f * (median + *low / quartile));
        if (!(reference > peak * 1.e-8f && reference > 1.e-20f)) return;
    }

    // Put the median back on the physical input scale. A broadband
    // crash can raise every bin together. Compare against the lower
    // quintile of preceding disjoint looks, limiting the memory of a
    // genuine gain change. Overlapping phases never train it twice.
    const float relative = energy / samples;
    const float level = reference * relative;
    if (!(level > 0.f)) return;
    const float ref = std::max(1.15f * (count ? typical : level), level / 128.f);
    const float reliability = std::min(1.f, 2.f * ref / level);
    const bool active = occupancy > .05f || peak > 12.f * reference;
    if (learn) {
        levels[cursor++ % levels.size()] = level;
        count = std::min(count + 1, unsigned(levels.size()));
        auto ordered = levels;
        auto low = ordered.begin() + count / 5;
        std::nth_element(ordered.begin(), low, ordered.begin() + count);
        typical = *low;
        occupancy += .125f * (float(excess) - occupancy);
    } else if (!active && reliability == 1.f) return;

    // A long hold already averages many independent looks. Applying the
    // short-burst rule to occasional clean extremes changes weak opening
    // scores. Require repeated peaks, an exceptional line or a broad
    // rise before intervening. Keep observing the disjoint noise floor.
    if (looks >= 20 && occupancy < .25f && level <= 5 * ref && peak <= 40 * reference) return;

    // One physical frequency estimate serves every placement, offset
    // window and keyed hypothesis. Keep a bright isolated DATA tone
    // visible even when it dominates the whole look. Otherwise excess
    // above four times the local floor tends continuously back to the
    // noise mean. Reduce contrast in chronically contaminated bins.
    const bool concentrated = peak > .25f * samples * samples;
    const float alpha = 1.f / std::max(32.f, 8.f * looks);
    const float broadband_gain = std::sqrt(reliability);
    for (unsigned i = 0; i <= 2 * edge; ++i) {
        auto& z = fft[(i - edge) & mask];
        const float original = std::norm(z) * relative / ref;
        const float v = crowded ? reduced[i] * relative / ref : original;
        const float floor = std::clamp(mean[i], 1.f, 32.f);
        if (learn) mean[i] += alpha * (std::min(32.f, v) - mean[i]);
        if (!active || original <= 0.f) {
            z *= broadband_gain;
            continue;
        }
        float weighted;
        if (crowded) {
            // A transient or moving line loses influence quickly. After
            // IQ notching, though, a wanted keyed tone can carry most
            // of this look. A flat low cap made such a tone less useful
            // than its sidelobes on real HF. Raise only the local cap,
            // using the tapered bin's fraction of the unit-RMS look.
            // Keep both the per-frequency history and the crash weight.
            const float r = v / 6.f, r2 = r*r;
            const float contrast = (v-1.f) / ((1.f + r2*r2)*std::sqrt(floor));
            const float fraction = reduced[i] / (samples * samples);
            const float cap = 1.25f + 2.75f * std::clamp((fraction - .10f) / .30f, 0.f, 1.f);
            const float strong = std::min(cap, v/floor - 1.f) / floor;
            weighted = 1.f + (v > 1.f ? std::max(contrast, strong) : contrast);
        } else {
            float x = v / floor;
            if (x > 4.f) x = concentrated ? 4.f : 1.f + 12.f / x;
            weighted = 1.f + (x - 1.f) / floor;
        }
        // A positive, phase-preserving scale. Bound the compensation
        // when a spectral null coincides with a high learned floor.
        z *= std::sqrt(std::min(256.f, reliability * (samples * relative / ref) * weighted / original));
    }
}

bool LongToneGuard::eligible(const Profile& p, const Search& s) {
    return p.coded_mfsk && p.mfsk_looks >= 20 && p.position_count() <= positions &&
           !s.satellite_carrier_tracking && !s.mfsk_coherent_symbol &&
           (!s.spread || s.spread_bins == 1) && s.mfsk_windows() == 1 && LineGuard::eligible(p, s);
}

std::size_t LongToneGuard::samples(const Profile& p) {
    const auto stride = p.mfsk_history_step() / p.mfsk_projection_step();
    // Sum only coherent groups wholly inside the current hold.
    // With four-look strides the eight-look groups overlap by half.
    // Longer strides consist of complete disjoint groups of eight.
    const unsigned rows = stride == 1 ? p.mfsk_looks - 3 : p.mfsk_looks / stride - (stride == 4);
    return rows * (stride == 1 ? 5 : 9) * p.position_count();
}

std::size_t LongToneGuard::workspace(const Profile& p, const Search& s) {
    return eligible(p, s) ? sizeof(LongToneGuard) + samples(p) * sizeof(float) : 0;
}

LongToneGuard::LongToneGuard(const Profile& p)
    : count_(unsigned(p.position_count())), looks_(p.mfsk_looks),
      stride_(p.mfsk_history_step() / p.mfsk_projection_step()),
      length_(p.mfsk_base_look_samples()), bands_(stride_ == 1 ? 5 : 9), history_(samples(p)) {}

void LongToneGuard::reset() {
    views_ = {};
    std::ranges::fill(history_, 0.f);
    sums_ = {};
    partial_ = mean_ = pending_ = inverse_ = {};
    observations_ = 0;
    active_ = false;
}

void LongToneGuard::observe(std::span<const Sample> fft, unsigned low, unsigned step,
                            std::uint64_t next, std::uint64_t first_complete) {
    const auto mask = unsigned(fft.size() - 1);
    auto& newest = views_[next % 8];
    for (unsigned i = 0; i < count_; ++i) {
        const unsigned center = i * step - low;
        newest[i] = {fft[(center-1)&mask], fft[center&mask], fft[(center+1)&mask]};
    }
    if ((next + 1) % std::min(stride_, 8u)) return;

    // Each centre makes a whole number of cycles per look. Its padded
    // neighbours advance by half a cycle. Use the nearest projection for
    // each residual, including the two edges shared by adjacent tones.
    // Sum powers across groups, never complex phase across the full hold.
    const auto& a = views_[(next+5)%8];
    const auto& b = views_[(next+6)%8];
    const auto& c = views_[(next+7)%8];
    constexpr Sample j{0,1};
    if (stride_ == 1) {
        for (unsigned i = 0; i < count_; ++i) {
            const auto u = a[i][1] - c[i][1];
            const auto v = j * (b[i][1] - newest[i][1]);
            auto* p = partial_.data() + 5*i;
            p[0] = std::norm(a[i][0] - b[i][0] + c[i][0] - newest[i][0]);
            p[1] = std::norm(u + v);
            p[2] = std::norm(a[i][1] + c[i][1] + (b[i][1] + newest[i][1]));
            p[3] = std::norm(u - v);
            p[4] = std::norm(a[i][2] - b[i][2] + c[i][2] - newest[i][2]);
        }
    } else {
        // Eight-look DFT. Fold the two halves together for even indices
        // and take their difference for odd indices. The ±3/8 samples
        // use the padded neighbours to avoid the centre bin's roll-off.
        const auto& e = views_[(next+1)%8];
        const auto& f = views_[(next+2)%8];
        const auto& g = views_[(next+3)%8];
        const auto& h = views_[(next+4)%8];
        constexpr float q = 1.f / std::numbers::sqrt2_v<float>;
        for (unsigned i = 0; i < count_; ++i) {
            auto* p = partial_.data() + 9*i;
            const auto even = [&](unsigned k) {
                return e[i][k]+a[i][k] - (f[i][k]+b[i][k]) +
                       g[i][k]+c[i][k] - (h[i][k]+newest[i][k]);
            };
            const auto odd = [&](unsigned k, Sample half, Sample eighth) {
                return e[i][k]-a[i][k] + half*(g[i][k]-c[i][k]) +
                       eighth*(f[i][k]-b[i][k] + half*(h[i][k]-newest[i][k]));
            };
            const auto x = e[i][1]+a[i][1], y = f[i][1]+b[i][1];
            const auto z = g[i][1]+c[i][1], w = h[i][1]+newest[i][1];
            p[0] += std::norm(even(0));
            p[1] += std::norm(odd(0, -j, {-q, q}));
            p[2] += std::norm(x-z + j*(y-w));
            p[3] += std::norm(odd(1,  j, { q, q}));
            p[4] += std::norm(x+z + (y+w));
            p[5] += std::norm(odd(1, -j, { q,-q}));
            p[6] += std::norm(x-z - j*(y-w));
            p[7] += std::norm(odd(2,  j, {-q,-q}));
            p[8] += std::norm(even(2));
        }
    }
    if ((next + 1) % stride_) return;
    const unsigned width = count_ * bands_;
    auto* outgoing = history_.data() + (next / stride_) % (history_.size()/width) * width;
    for (unsigned i = 0; i < width; ++i) {
        sums_[i] += double(partial_[i]) - outgoing[i];
        outgoing[i] = partial_[i];
        partial_[i] = 0.f;
    }
    if ((next+1) % looks_ == 0 && next >= first_complete) learn();
}

void LongToneGuard::learn() {
    // A one-hold delay keeps a symbol out of its own background, even
    // at the intervening start phases. Use physical frequency order.
    const unsigned width = count_ * bands_;
    if (observations_)
        for (unsigned i = 0; i < width; ++i)
            mean_[i] += (pending_[i] - mean_[i]) / observations_;
    for (unsigned i = 0; i < width; ++i) pending_[i] = float(sums_[i]);
    observations_ = std::min(8u, observations_ + 1);
    if (warming()) return;
    auto ordered = mean_;
    auto mid = ordered.begin() + width/2;
    std::nth_element(ordered.begin(), mid, ordered.begin()+width);
    const float floor = *mid;
    const float threshold = floor * (1.f + std::max(.7f, 8.f / std::sqrt(float(looks_))));
    unsigned bright = 0;
    for (unsigned i = 0; i < width; ++i) {
        inverse_[i] = 1.f / std::max({mean_[i], .08f * floor, 1.e-5f});
        bright += mean_[i] > threshold;
    }
    active_ = floor > 1.e-5f && bright >= 2;
}

bool LongToneGuard::refine(std::span<float> power, bool include_edges) const {
    if (!active_) return false;
    const float root = std::sqrt(float(looks_));
    const float noise_scale = root / std::sqrt(float(bands_-1));
    const unsigned skip = include_edges ? 0 : (bands_-1)/4;
    std::array<float, positions> refined;
    double sum = 0., squares = 0.;
    float highest = -8.f, second = -8.f;
    for (unsigned i = 0; i < count_; ++i) {
        float best = -8.f;
        for (unsigned j = skip; j < bands_-skip; ++j) {
            const unsigned k = bands_*i + j;
            const float contrast = (float(sums_[k]) * inverse_[k] - 1.f) * noise_scale;
            // An edge can also be the neighbouring tone's edge. Keep
            // both placements while limiting that ambiguous evidence.
            const auto edge = std::min(j,bands_-1-j);
            const float weight = edge == 0 ? .6f : (bands_ == 9 && edge == 1 ? .85f : 1.f);
            best = std::max(best, weight * std::clamp(contrast, -8.f, 8.f));
        }
        refined[i] = best;
        second = std::max(second, std::min(highest, best));
        highest = std::max(highest, best);
        sum += best;
        squares += double(best) * best;
    }
    // Limit a sudden change of background before its spectrum has
    // settled. The scorer recomputes the actual conditional moments.
    const double mean = sum/count_;
    const double variance = squares/count_ - mean*mean;
    // A broadband step can saturate the entire refined view. Preserve
    // the ordinary row, including its evidence that the slot is occupied.
    if (!(variance > 1.e-8)) return false;
    // Crowded or blocked holds often have several equally plausible
    // positions. Give them less leverage than a distinct single tone.
    // The gap is in background RMS units, measured across physical
    // positions before consulting any permutation. Keep at least 1/4
    // weight, including through fades and at ambiguous frequency edges.
    const float confidence = .25f + .75f * std::min(1.f, (highest - second) * .25f);
    const float gain = float(confidence * 3. * length_ * root / std::max(1., variance));
    for (unsigned i = 0; i < count_; ++i) power[i] = (refined[i] + 8.f) * gain;
    return true;
}

bool LineGuard::eligible(const Profile& p, const Search& s) {
    // A hop changes RF coordinates. Sub9 has just five DATA positions,
    // but the line detector sees the full decimated IQ band. Its width
    // budget follows the occupied span and confirmation spans >3 holds.
    return s.suppress_interference && !p.guarded_hops() && !p.fhss.enabled() &&
           (p.sub9() || p.position_count() >= 16) && !s.helper_assistance &&
           !uses_satellite_floor(p, s);
}

std::size_t LineGuard::lookahead_bytes(const Profile& p, const Search& s, std::size_t longest_tone,
                                       bool keep_original) {
    // An explicit hold is the already-selected shared bank geometry.
    // Its primary calendar can itself be an unfiltered floor estimator.
    if (!longest_tone && !eligible(p, s)) return 0;
    const auto buffered = ring_size(history_size(p, longest_tone ? longest_tone : p.tone_samples()),
                                    transfer_size(p,s));
    return buffered * sizeof(Sample) * (1 + (keep_original || raw_scope(p,s))) +
           (buffered / frame_size(p)) * sizeof(Aperture);
}

std::size_t LineGuard::workspace(const Profile& p, const Search& s, std::size_t longest_tone,
                                 bool keep_original) {
    const auto held = lookahead_bytes(p,s,longest_tone,keep_original);
    if (!held) return 0;
    return sizeof(LineGuard) + held +
           frame_size(p) * (sizeof(Sample) + 3 * sizeof(float)) +
           // Long FFT, twiddle plan, detector taper and peak-selection scratch.
           fine_size(p) * (2 * sizeof(Sample) + 2 * sizeof(float)) +
           tile_size(p) * (2 * sizeof(Sample) + sizeof(float)) +
           (p.long_tone_energy() ? LongPower::staging_bytes : 0);
}

LineGuard::LineGuard(const Profile& p, const Search& s, std::size_t longest_tone, bool keep_original)
    : size_(frame_size(p)), edge_(std::min(size_ / 2 - 4,
          unsigned(1100. * size_ / p.iq_rate_hz()))),
      confirm_(confirmation(longest_tone, size_)),
      fine_(fine_size(p)), tile_(tile_size(p)),
      dense_confirm_(dense_confirmation(longest_tone, fine_)),
      min_motion_(float(std::max(300.,1.5*s.carrier_slew_hz_per_second.value_or(0.f)) *
                        std::pow(tile_/p.iq_rate_hz(),2))),
      spacing_(float(p.iq_rate_hz() / size_)),
      max_step_(s.satellite_carrier_tracking ? 1.75f : 1.1f),
      width_budget_(float(std::min(165., .09 * p.tone_spacing_hz() * p.position_count())) / spacing_),
      min_travel_((2.f + 2.f * s.carrier_radius_hz / spacing_) * tile_ / size_),
      excursion_(s.satellite_carrier_tracking ? min_travel_ * size_ / tile_ :
                                               std::numeric_limits<float>::infinity()),
      plan_(fine_), frame_(size_), window_(size_), power_(size_), trend_(size_), sorted_(fine_),
      fine_frame_(fine_), short_frame_(tile_), previous_(tile_), hann_(fine_), magnitudes_(tile_),
      sub9_(p.sub9()), coded_mfsk_(p.coded_mfsk),
      delay_(history_size(p,longest_tone)), transfer_(transfer_size(p,s)),
      keep_original_(keep_original || raw_scope(p,s)) {
    for (unsigned i = 0; i < fine_; ++i) hann_[i] = .5f - .5f * std::cos(tau * i / fine_);
    for (unsigned i = 0; i < size_; ++i) window_[i] = .5f - .5f * std::cos(tau * i / size_);
}

void LineGuard::reset() {
    head_ = pending_ = current_ = 0;
    report_.pending_samples = 0;
    leading_ = {};
    used_ = 0;
    tracks_ = {};
    line_phase_ = {};
    teeth_ = {};
    sweep_ = {};
    fine_used_ = dense_count_ = credit_ = pulse_hold_ = 0;
    moving_group_ = false;
    pulse_level_ = 0;
    std::ranges::fill(previous_, Sample{});
    std::ranges::fill(trend_, 0.f);
}

void LineGuard::tune(Track& t, float width, bool moving_group) {
    const auto radius = std::exp(-tau * width / size_);
    // Satellite IQ is already Doppler-corrected. Once one continuous
    // ridge has travelled beyond *both* ends of the allowed residual
    // envelope (plus two detector bins), compensate the lag of the
    // smoothed spectrum. Never infer a terrestrial origin from slope
    // alone or extrapolate more than half a bin into a crossing.
    const float swept = std::clamp(std::abs(t.bin-t.first_bin) - excursion_, 0.f, 1.f);
    // Sub9's detector spans hundreds of seconds. Follow its fresh peak
    // through the next aperture instead of leaving a narrow notch behind
    // a slowly drifting line. Confirmation still protects keyed tones.
    const float lead = sub9_ ? std::clamp(1.5f*t.velocity, -.5f, .5f) :
                       moving_group ? std::clamp(t.velocity, -.5f, .5f) :
                                     swept * std::clamp(2.5f*t.velocity, -.5f, .5f);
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
    // Standard/long HF uses one aperture for both line detectors.
    // The dense analysis has just transformed that identical window.
    if (size_ == fine_) frame_.swap(fine_frame_);
    else modem::detail::search_fft::fft(frame_, false, plan_, stop);
    const auto mask = size_ - 1;
    for (unsigned i = 0; i < size_; ++i) power_[i] = std::norm(frame_[i]);
    float strongest = 0.f;
    for (unsigned i = 0; i <= 2 * edge_; ++i) {
        sorted_[i] = power_[(i - edge_) & mask];
        strongest = std::max(strongest, sorted_[i]);
    }
    auto middle = sorted_.begin() + edge_;
    std::nth_element(sorted_.begin(), middle, sorted_.begin() + 2 * edge_ + 1);
    auto floor = *middle;
    if (coded_mfsk_ && edge_ >= 2) {
        // A one-sided cutoff can put the median near the stopband.
        // Before the shared DATA bank sees the samples this can turn
        // ordinary noise peaks into confirmed lines. Require both an
        // unusually large quartile ratio and a strongly asymmetric
        // distribution of quiet bins. Keep the original floor for combs
        // spread across both sides and for ordinary broadband noise.
        auto upper = middle + edge_ / 2;
        std::nth_element(middle + 1, upper, sorted_.begin() + 2 * edge_ + 1);
        if (*upper > 4.f * floor) {
            const auto quiet = *upper / 16.f;
            int imbalance = 0;
            for (unsigned i = 1; i <= edge_; ++i)
                imbalance += (power_[i] < quiet) - (power_[size_ - i] < quiet);
            if (std::abs(imbalance) >= int(edge_ / 2)) floor = .25f * *upper;
        }
    }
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
    const auto covered = [&](float bin) {
        return dense_count_ && std::ranges::any_of(teeth_, [&](const Tooth& tooth) {
            return tooth.filter.seen >= dense_confirm_ &&
                   std::abs(bin - tooth.filter.bin * size_ / fine_) < 1.f;
        });
    };
    std::array<Peak, capacity> peaks{};
    unsigned count = 0;
    for (int bin = -int(edge_); bin <= int(edge_); ++bin) {
        const auto k = unsigned(bin) & mask;
        const float v = trend_[k];
        if (!(v > 10.f && v > peaks.back().power)) continue;
        const float a = trend_[(k - 1) & mask], b = trend_[(k + 1) & mask];
        if (v <= a || v < b) continue;
        // A keyed transition can lift sidelobes far above a very low
        // median. Demand local power relative to this frame's peak too.
        if (power_[k]+power_[(k-1) & mask]+power_[(k+1) & mask] <
            std::max(12*reference,.0035f*strongest)) continue;
        const auto left = std::sqrt(a), right = std::sqrt(b);
        const auto center = bin + 2 * (right - left) / (left + 2 * std::sqrt(v) + right);
        // A persistent line gets one notch. Resolve the closest teeth
        // first and keep the ordinary tracker for unrelated motion.
        if (covered(center)) continue;
        // Two noise bins have expected total 2 / log(2) in median
        // units. Do not mistake their floor for an oscillator skirt.
        const auto skirt = std::max(0.f, trend_[(k - 2) & mask] +
                                     trend_[(k + 2) & mask] - 2.88539f) / v;
        unsigned i = std::min(count, capacity - 1);
        while (i && v > peaks[i-1].power) {
            peaks[i] = peaks[i-1];
            --i;
        }
        const auto l = std::sqrt(power_[(k-1) & mask]), r = std::sqrt(power_[(k+1) & mask]);
        const auto fresh = bin + 2 * (r - l) / (l + 2 * std::sqrt(power_[k]) + r);
        peaks[i] = {center, v, skirt, fresh};
        count = std::min(capacity, count + 1);
    }

    // Several switchers can move too fast for phase agreement over the
    // long aperture. Use the smoothed peaks to decide which are credible,
    // then follow the current lobes over the next short frame. Keep the
    // satellite motion guard and the independent confirmation time.
    // Sub9 also needs the fresh location after that credibility check.
    // Its much slower sample clock makes smoothing lag significant even
    // for a gentle drift across one long held tone.
    moving_group_ = count > group_threshold && !std::isfinite(excursion_);
    if (moving_group_ || sub9_)
        for (unsigned i=0; i<count; ++i) peaks[i].bin = peaks[i].instantaneous;

    // Once per disjoint frame. A track may follow a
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
        if ((sub9_ || !held_.empty()) && t.seen < confirm_) {
            // On five closely spaced positions, consecutive keyed holds
            // can resemble a persistent line in power alone. Require
            // phase advance consistent with the measured frequency too.
            // Remove the Hann phase reversal between adjacent peak bins.
            // Once confirmed, use ordinary tracking through phase noise
            // and fades. Any miss before confirmation drops the track.
            const int k = int(std::round(p.instantaneous));
            const auto phase = frame_[unsigned(k) & mask] * ((k & 1) ? -1.f : 1.f);
            if (t.seen) {
                const float advance = std::arg(phase * std::conj(line_phase_[best])) / tau;
                const float cycles = .5f * (p.instantaneous + (sub9_ ? t.bin : t.measured));
                const auto error = std::abs(std::remainder(advance-cycles, 1.f));
                if (error <= .12f) ++t.coherent_pairs;
                else if (sub9_) {
                    t = {};
                    t.bin = t.first_bin = p.bin;
                }
            }
            line_phase_[best] = phase;
        }
        const float step = p.bin - t.bin;
        t.measured = p.instantaneous;
        t.velocity = std::clamp(.75f * t.velocity + .25f * step, -max_step_, max_step_);
        t.bin += moving_group_ ? .90f * step + .10f * t.velocity : .65f * step + .35f * t.velocity;
        t.skirt = .7f * t.skirt + .3f * p.skirt;
        t.seen = std::min(confirm_, t.seen + 1);
        t.misses = 0;
    }
    unsigned active = dense_count_;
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
        if (covered(t.bin)) { t={}; continue; }
        t.width = .35f + std::min(2.9f,
            5.f * std::sqrt(std::max(0.f, t.skirt-.02f)) + 4.f*std::abs(t.velocity));
        ++active;
    }
    report_.max_lines = std::max(report_.max_lines, active);
    share_bandwidth();
}

// Resolve close teeth with the longer aperture. A harmonic relationship
// alone is never evidence for a notch. Each tooth must have its own narrow
// peak and a phase advance consistent with its measured sub-bin frequency.
void LineGuard::analyze_dense(std::stop_token stop) {
    modem::detail::search_fft::fft(fine_frame_, false, plan_, stop);
    const unsigned edge = edge_ * fine_ / size_, mask = fine_ - 1;
    const auto at = [&](int k) { return fine_frame_[unsigned(k) & mask]; };
    float peak = 0;
    for (unsigned i=0; i<=2*edge; ++i) {
        sorted_[i] = std::norm(at(int(i)-int(edge)));
        peak = std::max(peak, sorted_[i]);
    }
    std::nth_element(sorted_.begin(),sorted_.begin()+edge,sorted_.begin()+2*edge+1);
    const float floor = std::max({sorted_[edge], peak*1.e-6f, 1.e-30f});
    std::array<Peak,dense_capacity> peaks{};
    unsigned count = 0;
    for (int k=-int(edge); k<=int(edge); ++k) {
        const float v = std::norm(at(k));
        if (v < 18*floor || v <= peaks.back().power) continue;
        const float a = std::norm(at(k-1)), b = std::norm(at(k+1));
        if (v <= a || v < b || a+b > 1.28f*v) continue;
        const float bin = k + 2*(std::sqrt(b)-std::sqrt(a)) /
                               (std::sqrt(a)+2*std::sqrt(v)+std::sqrt(b));
        unsigned i = std::min(count, dense_capacity-1);
        while (i && v>peaks[i-1].power) { peaks[i]=peaks[i-1]; --i; }
        peaks[i] = {bin,v};
        count = std::min(dense_capacity,count+1);
    }
    std::array<bool,dense_capacity> matched{};
    // Do not replace the ordinary moving-line path for isolated tones.
    if (count >= 6) for (unsigned i=0; i<count; ++i) {
        const auto bin = peaks[i].bin;
        const auto k = int(std::round(bin));
        unsigned best = dense_capacity;
        for (unsigned j=0; j<dense_capacity; ++j) {
            if (matched[j] || !teeth_[j].filter.seen) continue;
            if (std::abs(teeth_[j].filter.bin-bin)<.32f) { best=j; break; }
        }
        if (best == dense_capacity) {
            for (unsigned j=0; j<dense_capacity; ++j)
                if (!teeth_[j].filter.seen) { best=j; break; }
            if (best == dense_capacity) continue;
        }
        auto& tooth = teeth_[best];
        auto& t = tooth.filter;
        float center = bin;
        if (t.seen) {
            // A periodic Hann changes sign between adjacent peak bins.
            const Sample delta = at(k)*std::conj(tooth.phase)*(k == tooth.index ? 1.f : -1.f);
            const float cycles = std::arg(delta)/tau;
            const float measured = cycles + std::round(bin-cycles);
            if (std::abs(measured-bin)>.18f || std::abs(measured-t.bin)>.18f) continue;
            center = t.seen == 1 ? measured : .55f*t.bin+.45f*measured;
        }
        matched[best] = true;
        if(t.seen) t.skirt = std::max(.85f*t.skirt, std::abs(center-t.bin));
        t.bin = center;
        if (!t.seen) t.acquired = false;
        t.misses = 0;
        t.seen = std::min(t.seen+1,dense_confirm_);
        tooth.index = k;
        tooth.phase = at(k);
    }
    unsigned confirmed = 0;
    for (unsigned j=0; j<dense_capacity; ++j) {
        auto& t=teeth_[j].filter;
        // Two unresolved AM sidebands can temporarily cancel. Require
        // independent fresh neighbours and a local lobe before coasting.
        if (!matched[j] && t.seen) {
            const int k=teeth_[j].index;
            const float local=std::norm(at(k))+std::norm(at(k-1))+std::norm(at(k+1));
            if (count<6 || t.seen<dense_confirm_ || ++t.misses>2 || local<6*floor) {
                t.seen=0;
                t.skirt=0;
            } else {
                t.skirt=.2f;
                teeth_[j].phase=at(k);
            }
        }
        if (t.seen>=dense_confirm_) ++confirmed;
    }
    // Independent phase-confirmed teeth can sit far below one dominant
    // carrier. The short tracker now stays available for that carrier.
    dense_count_ = confirmed>group_threshold || (dense_count_ && confirmed>=6) ? confirmed : 0;
    for (auto& tooth : teeth_) {
        auto& t = tooth.filter;
        t.width = dense_count_ && t.seen >= dense_confirm_ ?
            (2.2f + std::min(6.f,40.f*t.skirt))/spacing_ : 0.f;
        if (!t.width && !t.mix) t.stages={};
    }
}

void LineGuard::share_bandwidth() {
    // The budget is for the union of the active detectors. Reserve
    // headroom for a moving notch only while actually following a ridge.
    float sum=0.f;
    for (const auto& tooth:teeth_) sum+=tooth.filter.width;
    for (const auto& t:tracks_) sum+=t.width;
    const float sweep=sweep_.coast ? std::min(65.f/spacing_,sum ? width_budget_*.5f : width_budget_) : 0.f;
    const float scale=sum>0.f ? std::min(1.f,(width_budget_-sweep)/sum) : 1.f;
    for (auto& tooth:teeth_) {
        auto& t=tooth.filter;
        if (!t.width) continue;
        const float bin=t.bin;
        t.bin *= float(size_)/fine_;
        tune(t,scale*t.width);
        t.bin=bin;
    }
    for (auto& t:tracks_) if(t.width) tune(t,scale*t.width,moving_group_);
    sweep_.filter.width=sweep;
}

// The FFT only finds a neighbourhood. Phase advance across short adjacent
// windows measures the continuous ridge between those windows. A strong
// fixed carrier or a single hop is insufficient to start this tracker.
void LineGuard::analyze_motion(std::stop_token stop) {
    modem::detail::search_fft::fft(short_frame_,false,plan_,stop);
    const int edge = int(edge_*tile_/size_);
    const auto at = [&](int k) { return short_frame_[unsigned(k)&(tile_-1)]; };
    float peak = 0, total = 0;
    int k = 0;
    for (int i=-edge; i<=edge; ++i) {
        const float power = std::norm(at(i));
        total += power;
        if (power>peak) { peak=power; k=i; }
    }
    auto& w = sweep_;
    const bool following=w.coast!=0;
    // Once acquired, prefer a coherent local peak over an unrelated
    // stronger neighbour. Never walk a long distance without fresh IQ.
    if (w.coast && peak<.40f*total) {
        const int expected = int(std::round(w.bin+1.5f*w.velocity));
        if (std::abs(expected)<=edge && std::norm(at(expected))>.4f*peak) {
            k=expected;
            peak=std::norm(at(k));
        }
    }
    const unsigned idx = unsigned(k)&(tile_-1);
    const bool strong = peak > (w.coast ? .08f : .145f)*total && peak>1.e-24f &&
                        std::norm(previous_[idx])>.06f*peak;
    bool supported = false;
    if (strong) {
        const float a=std::abs(at(k-1)), b=std::abs(at(k+1));
        const float center=k+2*(b-a)/(a+2*std::sqrt(peak)+b);
        const float phase=std::arg(at(k)*std::conj(previous_[idx]))/tau;
        const float bin=phase+std::round(center-phase);
        const float delta=bin-w.bin;
        const bool consistent = std::abs(center-bin)<.32f && (!w.coherent ||
            (std::abs(delta)<.48f && (w.coherent==1 || std::abs(delta-w.velocity)<.26f)));
        if (consistent) {
            supported=true;
            w.filter.misses=0;
            if (!w.coherent) {
                w.start=bin;
                w.velocity=0;
                w.moving=0;
            } else {
                const float correction=delta-w.velocity;
                w.velocity += (w.coherent==1 ? 1.f : w.coast && peak<.40f*total ? .19f : .50f)*correction;
                w.moving = delta*w.velocity>0 && std::abs(delta)>.008f &&
                           std::abs(w.velocity)>min_motion_ ? std::min(12u,w.moving+1) : 0;
            }
            w.coherent=std::min(w.coherent+1,16u);
            w.bin=w.coast && peak<.40f*total ? .65f*bin+.35f*(w.bin+w.velocity) : bin;
            // A noisy keyed transition can imitate a short coherent sweep.
            // Protect the entire configured interval before taking over,
            // irrespective of the receiver's later satellite retry policy.
            if (w.coherent>=6 && w.moving>=4 &&
                std::abs(w.bin-w.start)>std::max({.34f,5*min_motion_,min_travel_})) w.coast=24;
            else if (w.coast && w.moving>=3) w.coast=24;
            else if (w.coast) --w.coast;
        }
    }
    if (!supported) {
        if (w.coast && ++w.filter.misses<=2) {
            w.bin+=w.velocity;
            --w.coast;
        } else {
            w.coherent=0;
            w.coast=0;
        }
    }
    previous_.swap(short_frame_);
    if (following != bool(w.coast)) share_bandwidth();
    if (w.coast) {
        auto& t=w.filter;
        t.bin=(w.bin+w.velocity)*size_/tile_;
        t.first_bin=t.bin;
        tune(t,t.width);
        w.step=std::polar(1.f,tau*w.velocity/(tile_*tile_));
    }
}

Sample LineGuard::reject(Track& t, Sample input, float fade) {
    Sample z=input;
    for (auto& s:t.stages) {
        const auto out=t.gain*(z-t.zero*s.x)+t.pole*s.y;
        s.x=z;
        s.y=z=out;
    }
    t.mix=std::clamp(t.mix+fade,0.f,.999f);
    return input+t.mix*(z-input);
}

void LineGuard::remember() {
    const auto back = [&](std::size_t age) -> Aperture& {
        return apertures_[(current_ + apertures_.size() - age) % apertures_.size()];
    };
    // Both a track's lifetime and fresh matches bound a confirmation.
    // A phase-qualified dense tooth can coast before its group qualifies.
    // No filter state is copied back from the future.
    const auto record = [&](Track& t, unsigned slot, float bin, unsigned stride) {
        if (!t.seen || t.acquired || t.misses) return;
        const auto bit=std::uint64_t{1}<<slot;
        for (unsigned i = 0; i < stride; ++i) {
            auto& frame=back(i);
            frame.matched |= bit;
            frame.marks[slot].bin = bin;
        }
        if (!t.width) return;
        t.acquired = true;
        // A sequence of unrelated keyed holds or voice peaks can trace
        // a plausible power ridge. Demand consistent phase on at least
        // three quarters of the advances before rewriting its opening.
        // Each dense tooth already passed a per-pair phase check.
        if (slot < capacity && 4ULL*t.coherent_pairs < 3ULL*(t.seen-1)) return;
        const auto length = std::min(delay_/size_, std::size_t(t.seen)*stride);
        for (std::size_t i = 0; i < length; ++i) {
            auto& previous = back(i);
            if (!(previous.matched & bit)) break;
            // A fine detector can resolve a group after a coarse notch
            // already treated it. Never cascade the two on that history.
            if (slot >= capacity) {
                const float bin = previous.marks[slot].bin;
                const auto coarse = std::span(previous.marks).first(capacity);
                if (std::ranges::any_of(coarse, [&](const Mark& m) {
                    return m.width && std::abs(bin-m.bin)<1.f;
                })) continue;
            }
            previous.marks[slot].width = t.width;
            previous.ready = true;
        }
    };
    for (unsigned j=0; j<capacity; ++j) {
        auto& t = tracks_[j];
        record(t,j,t.measured,1);
    }
    for (unsigned j=0; j<dense_capacity; ++j) {
        auto& t = teeth_[j].filter;
        if (!fine_used_) record(t,capacity+j,t.bin*size_/fine_,fine_/size_);
    }
    current_ = (current_+1) % apertures_.size();
}

void LineGuard::filter_opening(std::span<Sample> iq, const Aperture& frame) {
    const auto available=frame.available-frame.max_sweep;
    if (!frame.ready || available <= 0.f) {
        for (auto& t:leading_) t.mix=0.f;
        return;
    }
    float sum=0;
    for (const auto& m:frame.marks) if (m.width>0.f) sum+=m.width;
    const auto scale=std::min(1.f,available/sum);
    for (unsigned i=0;i<slots;++i) {
        auto& t=leading_[i];
        const auto& m=frame.marks[i];
        if (m.width<=0.f) { t.mix=0.f; continue; }
        const bool onset = !t.mix || std::abs(t.bin-m.bin)>max_step_;
        t.bin=t.first_bin=m.bin;
        tune(t,m.width*scale);
        if (onset) {
            // Seed just the incident sinusoid, not the first noisy sample.
            // This avoids an IIR startup burst on a capture already mid-line.
            Sample carrier{}, phase{1,0};
            for (const auto z:iq) { carrier+=z*phase; phase*=std::conj(t.zero); }
            t.stages={};
            t.stages[0].x=carrier*std::conj(t.zero)/float(iq.size());
            t.mix=.999f;
        }
        for (auto& z:iq) z=reject(t,z,0.f);
    }
    report_.retrospective_samples+=iq.size();
    report_.conditioned_samples+=iq.size()-frame.treated;
}

void LineGuard::release(std::size_t n, std::stop_token stop, const Sink& emit) {
    while (n) {
        const auto count=std::min({n,held_.size()-head_,transfer_});
        auto iq=std::span(held_).subspan(head_,count);
        for (std::size_t i=0; i+size_<=count; i+=size_) {
            if (stop.stop_requested()) throw DspCancelled("Matrix reception stopped.");
            filter_opening(iq.subspan(i,size_),apertures_[(head_+i)/size_]);
        }
        // A legal full-scale input can transiently overshoot on an abrupt
        // phase reversal. Keep the downstream IQ bound without turning
        // a filter transient into a physical gap or resetting this FIFO.
        for (auto& z:iq) if (!valid_matrix_iq(z)) {
            if (!std::isfinite(z.real()) || !std::isfinite(z.imag()))
                throw Error("Non-finite Matrix line filter output.");
            const float peak=std::max(std::abs(z.real()),std::abs(z.imag()));
            z*=999999.f/peak;
        }
        const auto original=keep_original_ ? std::span<const Sample>(original_).subspan(head_,count) :
                                            std::span<const Sample>{};
        head_=(head_+count)%held_.size();
        pending_-=count;
        report_.pending_samples=pending_;
        emit(iq,original);
        n-=count;
    }
}

void LineGuard::stream(std::span<const Sample> input, bool drain, std::stop_token stop, const Sink& emit) {
    if (stop.stop_requested()) throw DspCancelled("Matrix reception stopped.");
    // A synchronous prefix may have ended partway through a detector
    // frame. It has already been scored and cannot share this ring's origin.
    if (!pending_ && !input.empty()) reset();
    if (held_.empty() && !input.empty()) {
        held_.resize(ring_size(delay_,transfer_));
        if (keep_original_) original_.resize(held_.size());
        apertures_.resize(held_.size()/size_);
        report_.lookahead_samples=delay_+size_-1;
    }
    while (!input.empty()) {
        if (stop.stop_requested()) throw DspCancelled("Matrix reception stopped.");
        if (!valid_matrix_iq(input.front())) {
            const auto end=std::ranges::find_if(input,valid_matrix_iq);
            const auto gap=input.first(end-input.begin());
            release(pending_,stop,emit);
            reset();
            emit(gap,gap);
            input=input.subspan(gap.size());
            continue;
        }
        const auto write=(head_+pending_)%held_.size();
        const auto part=input.first(std::min({input.size(),held_.size()-write,delay_+transfer_-pending_}));
        const auto n=std::size_t(std::ranges::find_if_not(part,valid_matrix_iq)-part.begin());
        auto block=std::span(held_).subspan(write,n);
        std::copy_n(input.begin(),n,block.begin());
        if (keep_original_) std::copy_n(input.begin(),n,original_.begin()+write);
        condition(block,stop);
        pending_+=n;
        report_.pending_samples=pending_;
        input=input.subspan(n);
        // Cross an internal write wrap if more IQ is already on hand.
        // Never wait for another input callback just to fill a batch.
        if (pending_==delay_+transfer_) release(transfer_,stop,emit);
        else if (input.empty() && !drain && pending_>delay_)
            release((pending_-delay_)/size_*size_,stop,emit);
    }
    if (drain) {
        release(pending_,stop,emit);
        reset();
    }
}

void LineGuard::condition(std::span<Sample> iq, std::stop_token stop) {
    while (!iq.empty()) {
        if (!used_ && !held_.empty()) {
            auto& frame=apertures_[current_];
            frame={};
            frame.available=width_budget_;
            for (unsigned j=0;j<capacity;++j) if (tracks_[j].width) {
                const auto& t=tracks_[j];
                frame.available-=t.width;
                frame.marks[j]={t.bin,-1.f}; // Already filtered on arrival.
            }
            for (const auto& tooth:teeth_) frame.available-=tooth.filter.width;
        }
        const auto previous_count=report_.conditioned_samples;
        const unsigned offset = used_%tile_;
        const auto n = std::min<std::size_t>(tile_-offset,iq.size());
        auto block = iq.first(n);
        iq = iq.subspan(n);
        for (unsigned i=0; i<n; ++i) {
            const auto z = block[i];
            fine_frame_[fine_used_+i] = z * hann_[fine_used_+i];
            if (size_!=fine_) frame_[used_+i] = z * window_[used_+i];
        }
        const float fade = 1.f/tile_;
        std::array<Track*,dense_capacity+capacity+1> active;
        unsigned count=0;
        for (auto& tooth:teeth_) {
            auto& t=tooth.filter;
            if(t.width || t.mix) active[count++]=&t;
        }
        for (auto& t:tracks_) if(t.width) active[count++]=&t;
        auto& moving=sweep_.filter;
        active[count]=&moving;
        // Limit isolated excess on the residual, after removing lines:
        // chopping a strong carrier would spread it across the DATA band.
        // No sample is dropped. Even a sustained level step exhausts the
        // small burst allowance, then gets at most one intervention in six.
        for (unsigned i=0; i<n; ++i) {
            bool affected=false;
            for (unsigned j=0;j<count;++j) {
                auto& t=*active[j];
                if (!t.width && !t.mix) continue;
                block[i]=reject(t,block[i],t.width?fade:-fade);
                affected=true;
                if (!t.mix) t.stages={};
            }
            // Search for motion on the residual of independently
            // confirmed lines, before the moving notch itself.
            const float taper=hann_[(offset+i)*(fine_/tile_)];
            short_frame_[offset+i]=block[i]*taper;
            const bool swept=sweep_.coast || moving.mix;
            if (swept) {
                block[i]=reject(moving,block[i],sweep_.coast?fade:-fade);
                moving.zero*=sweep_.step;
                moving.pole*=sweep_.step;
                ++report_.swept_samples;
                if (!moving.mix) moving={};
                affected=true;
            }
            const float v = std::norm(block[i]);
            magnitudes_[offset+i] = v;
            credit_ = std::min(credit_+1,2*tile_);
            // A confirmed high crest permits a softer trigger for ticks
            // in the following eight tiles. Only a fresh high crest can
            // extend the interval, never the lower trigger itself.
            if (pulse_level_ > 1.e-28f && v > 28.f * pulse_level_) pulse_hold_ = 8 * tile_;
            const float limit = (pulse_hold_ ? 8.f : 28.f) * pulse_level_;
            if (pulse_hold_) --pulse_hold_;
            if (limit>1.e-28f && v>limit && credit_>=6) {
                const float gain=std::max(.001f,limit/v);
                // Remove just the estimated impulsive residual from the
                // analysis views too. Otherwise a tick biases the next
                // phase update for every resolved carrier in a comb.
                Sample excess=(1.f-gain)*block[i];
                // Update the two histories as if the impulse had also
                // been reduced at input. Otherwise every narrow notch
                // adds its own damped tail after an ignition tick.
                // Back-project through the same ordered cascade, including
                // moving and ordinary lines, before the next input sample.
                for (unsigned j=count+unsigned(swept);j>0;--j) {
                    auto& t=*active[j-1];
                    if(!t.mix) continue;
                    excess/=1.f+t.mix*(t.gain*t.gain-1.f);
                    if(j>count) short_frame_[offset+i]-=excess*taper;
                    const auto first=t.gain*excess;
                    t.stages[0].x-=excess;
                    t.stages[0].y-=first;
                    t.stages[1].x-=first;
                    t.stages[1].y-=t.gain*first;
                }
                // The final sample of a fading sweep already has zero
                // mix, even though the stage was entered for that sample.
                if (!moving.mix) short_frame_[offset+i]-=(1.f-gain)*block[i]*taper;
                fine_frame_[fine_used_+i]-=excess*hann_[fine_used_+i];
                if (size_!=fine_) frame_[used_+i]-=excess*window_[used_+i];
                block[i]*=gain;
                credit_ -= 6;
                ++report_.transient_samples;
                affected=true;
            }
            if(affected) ++report_.conditioned_samples;
        }
        if (!held_.empty()) {
            auto& frame=apertures_[current_];
            frame.treated+=unsigned(report_.conditioned_samples-previous_count);
            frame.max_sweep=std::max(frame.max_sweep,sweep_.filter.width);
        }
        used_ += unsigned(n);
        fine_used_ += unsigned(n);
        if (offset+n == tile_) {
            auto middle=magnitudes_.begin()+tile_/2;
            std::nth_element(magnitudes_.begin(),middle,magnitudes_.end());
            // A muted tile gives no estimate of the receive floor. Let
            // the next real tone resume without being treated as a crash.
            if (*middle>0.f)
                pulse_level_ = pulse_level_>0.f ? .75f*pulse_level_+.25f*(*middle) : *middle;
            if (fine_used_ == fine_) {
                analyze_dense(stop);
                fine_used_ = 0;
            }
            if (used_ == size_) {
                analyze(stop);
                if (!held_.empty()) remember();
                used_ = 0;
            }
            analyze_motion(stop);
        }
    }
}

} // namespace datapump::matrix::detail
