#include "datapump/matrix/link_plan.hpp"
#include "tone_transition.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

namespace datapump::matrix {
namespace {

constexpr double false_alarm = .01, detection = .9;

// A normalized projection on the actual first tone in Gaussian noise.
// The two independent diffuse paths have the same Gaussian Doppler law
// (full width = 2 sigma). Their *variances* add after projection. In
// particular, observing more empty RF channels cannot create extra fades.
double first_tone_response(double duration, double ramp, double delay, double doppler) {
    // Integrate separately across each envelope edge. Eight-point
    // Gauss-Legendre on each smooth interval, bounded to one Doppler time.
    constexpr std::array nodes{.1834346424956498, .5255324099163290, .7966664774136267, .9602898564975363};
    constexpr std::array weights{.3626837833783620, .3137066458778873, .2223810344533745, .1012285362903763};
    struct Point { double time, direct, echo; };
    std::array<Point, 4 * 2 * nodes.size()> points;
    std::size_t count = 0;
    const auto envelope = [ramp](double t) {
        if (t < 0.) return 0.;
        if (t >= ramp) return 1.;
        const auto s = std::sin(.5 * std::numbers::pi * t / ramp);
        return s * s;
    };
    double noise = 0., signal = 0., left = 0.;
    for (const double edge : {std::min(ramp, delay), std::max(ramp, delay), ramp + delay, duration}) {
        const double right = std::min(duration, edge);
        if (right <= left) continue;
        const double half = .5 * (right - left);
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            for (const double sign : {-1., 1.}) {
                const double t = left + half * (1. + sign * nodes[i]);
                const double w = envelope(t);
                const double weight = half * weights[i] * w;
                const Point p{t, weight * w, weight * envelope(t - delay)};
                noise += p.direct;
                signal += p.direct * p.direct + p.echo * p.echo;
                for (std::size_t j = 0; j < count; ++j) {
                    const auto& q = points[j];
                    const auto lag = std::numbers::pi * doppler * (t - q.time);
                    signal += 2. * (p.direct * q.direct + p.echo * q.echo) * std::exp(-.5 * lag * lag);
                }
                points[count++] = p;
            }
        }
        left = right;
    }
    return signal / (2. * noise);
}

// Unknown phase, deterministic amplitude. The normalized power is half a
// noncentral chi-square with two degrees of freedom. Mix integer gamma tails
// with Poisson weights. Allow for extra alignment trials, too.
double flat_target(double threshold) {
    const auto detects = [threshold](double energy) {
        double poisson = std::exp(-energy), term = std::exp(-threshold);
        double tail = term, probability = poisson * tail;
        for (unsigned k = 1; k <= 192; ++k) {
            poisson *= energy / k;
            term *= threshold / k;
            tail += term;
            probability += poisson * tail;
        }
        return probability >= detection;
    };
    double low = 0., high = 2. * threshold + 16.;
    for (unsigned i = 0; i < 40; ++i) {
        const double mid = .5 * (low + high);
        if (detects(mid)) high = mid;
        else low = mid;
    }
    return high;
}

// Average exp(-z²(t-u)²) over the unit square. Use R for the fraction
// captured in one rectangular projection, |R|² for the energy variance.
double covariance_average(double z) {
    if (z < .001) return 1. - z * z / 6. + z * z * z * z / 30.;
    return (std::sqrt(std::numbers::pi) * std::erf(z) + std::expm1(-z * z) / z) / z;
}

double log_remainder(double x) {
    return x < .0001 ? x * x * (.5 - x / 3. + x * x / 4.) : x - std::log1p(x);
}

struct Observer {
    double power, doppler, delay;
    bool diffuse;
    double log_cells;

    double threshold(double log_trials) const {
        return log_trials + log_cells - std::log(false_alarm);
    }

    double onset_exposure(double log_trials) const {
        const double x = threshold(log_trials);
        return (diffuse ? x / -std::log(detection) - 1. : flat_target(x)) / power;
    }

    // One preselected endpoint and statistic. A complex Gaussian noise
    // quadratic form with trace <= n and norm <= 1 has upper deviation
    // sqrt(2nx)+x at tail exp(-x). Center on its actual noise mean.
    // Use the same bound on the true path, with a Laplace bound on misses.
    bool sufficient(double exposure, double n, double log_trials, double captured = 1.) const {
        const double x = threshold(log_trials);
        const double excess = std::sqrt(2. * n * x) + x;
        const double input = power * exposure, energy = input * captured;
        if (!(energy > excess)) return false;

        // Gaps are compressed only for the covariance bound. The Gaussian
        // correlation increases, and projection cannot increase tr(S²).
        // a bounds tr(S²)/tr(S). It is independent of empty RF channels.
        const double a = diffuse ? std::min(energy, input / captured *
            covariance_average(std::numbers::pi * doppler * exposure)) : 0.;
        // Minimize u*excess + n*(u-log(1+u)) - E/a*log(1+a*u/(1+u)).
        // Jensen with eigenvalue weights bounds the log Laplace transform.
        // The continuous a=0 limit is the deterministic signal.
        const double b = n + (2. + a) * excess;
        const double c = (n + excess) * (1. + a);
        const double u = 2. * (energy - excess) / (b + std::hypot(b, 2. * std::sqrt(c * (energy - excess))));
        const double v = u / (1. + u);
        const double signal = a > 0. ? energy * (std::log1p(a * v) / a) : energy * v;
        return u * excess + n * log_remainder(u) - signal <= std::log1p(-detection);
    }
};

// Find a sufficient exposure for a single fixed band or a bank of channels.
// The observation contains a single occupied signal regardless of bandwidth.
double radiometer_time(const Observer& observer, double band, double log_trials) {
    const auto enough = [&](double t) { return observer.sufficient(t, band * t, log_trials); };
    double high = 1. / observer.power;
    while (std::isfinite(high) && !enough(high)) high *= 2.;
    if (!std::isfinite(high)) return high;
    double low = 0.;
    for (unsigned i = 0; i < 40; ++i) {
        const double mid = .5 * (low + high);
        if (enough(mid)) high = mid;
        else low = mid;
    }
    return high;
}

// Public timing, independent of the keyed tone and RF choices. Only collect
// flat samples once both rays have arrived. A shortened final rolling dwell
// can have no usable flat samples. Never turn its padding into energy.
struct FlatWindows {
    double word, dwell, start, full, last;
    std::size_t count;

    double preceding_time(double words) const {
        return words * word;
    }

    double elapsed(double exposure) const {
        const double per_word = (count - 1) * full + last;
        if (!(per_word > 0.) || !(full > 0.) || !std::isfinite(exposure))
            return std::numeric_limits<double>::infinity();
        const double words = std::max(0., std::ceil(exposure / per_word) - 1.);
        if (!std::isfinite(words)) return std::numeric_limits<double>::infinity();
        const double rest = exposure - words * per_word;
        const double before = std::clamp(std::ceil(rest / full) - 1., 0., double(count - 1));
        return preceding_time(words) + before * dwell + start + (rest - before * full);
    }
};

FlatWindows flat_windows(const Profile& p, double delay) {
    const double rate = p.iq_rate_hz(), word = p.block_samples() / rate;
    const auto dwell = p.dwell_samples();
    const auto count = 1 + (p.block_samples() - 1) / dwell;
    const double offset = p.flat_offset() / rate;
    const auto flat = [&](std::size_t index) {
        if (p.guarded_hops())
            return std::min(p.tones_per_hop(), p.tone_count() - index * p.tones_per_hop()) / p.fsk_rate_hz();
        return std::min(dwell, p.block_samples() - index * dwell) / rate - 2. * offset;
    };
    return FlatWindows{word, dwell / rate, offset + delay, flat(0) - delay,
            std::max(0., flat(count - 1) - delay), count};
}

double union_bandwidth(const Profile& p, double band) {
    auto shifts = p.fhss.shifts_hz;
    std::ranges::sort(shifts);
    double width = band;
    for (std::size_t i = 1; i < shifts.size(); ++i)
        width += std::min(band, shifts[i] - shifts[i - 1]);
    return width;
}

// Compact trains share physical RF dwells across DATA words. A word can
// begin inside a dwell, where the train taper lies inside its first tone.
// Work with the public calendar, independently of the keyed hop choices.
struct PackedWindows {
    const Profile& p;
    double delay;

    double rate() const { return p.iq_rate_hz(); }
    double tone() const { return p.tone_samples() / rate(); }
    double ramp() const { return p.ramp_samples() / rate(); }
    double quiet(std::size_t j) const { return j ? 0. : (p.flat_offset() - p.ramp_samples()) / rate(); }

    struct Time { double elapsed = 0., quiet = 0.; };

    // Slot zero pays the initial guard. Among interior openings the
    // last slot crosses the most physical boundaries for any tone prefix.
    Time tone_end(double tones) const {
        if (!std::isfinite(tones)) return {std::numeric_limits<double>::infinity(), 0.};
        const auto layout = p.dwell_layout();
        const double capacity = layout.tones * layout.slots;
        const double useful = tones * p.tone_samples();
        const auto crossings = std::floor((tones - 1.) / capacity);
        const double from_edge = (useful + crossings * layout.remainder + layout.edge) / rate();
        const auto interior_crossings = std::floor((tones - 1. + capacity - layout.tones) / capacity);
        const double inside = (useful + interior_crossings * layout.remainder) / rate();
        return from_edge >= inside ? Time{from_edge, quiet(0)} : Time{inside, 0.};
    }

    // Wideband power needs only one delay allowance per physical retune.
    // Conservatively discard the first taper when opening inside a dwell.
    Time wide_end(double exposure) const {
        if (!std::isfinite(exposure)) return {exposure, 0.};
        const auto k = p.groups_per_dwell();
        const double group = p.tones_per_hop() * tone();
        const double dwell = p.dwell_samples() / rate(), edge = p.flat_offset() / rate();
        const double full = k * group - delay;
        if (!(full > 0.)) return {std::numeric_limits<double>::infinity(), 0.};
        Time worst;
        // For interior slots with positive first exposure, boundary minus
        // exposure is constant. The last such slot maximizes retunes. If
        // the taper and delay consume the first slot, the first consumed
        // slot instead maximizes time to the next retune.
        const auto consumed = static_cast<std::size_t>(std::clamp(
            std::ceil(k - (delay + ramp()) / group), 1., double(k - 1)));
        for (const auto j : {std::size_t(0), consumed - 1, consumed, k - 1}) {
            const double start = (j ? ramp() : edge) + delay;
            const double first = std::max(0., (k - j) * group - delay - (j ? ramp() : 0.));
            const double boundary = j ? dwell - edge - j * group : dwell;
            double elapsed = start + exposure;
            if (exposure > first) {
                const double rest = exposure - first;
                const double repeats = std::max(0., std::ceil(rest / full) - 1.);
                elapsed = boundary + repeats * dwell + edge + delay + rest - repeats * full;
            }
            if (elapsed > worst.elapsed) worst = {elapsed, quiet(j)};
        }
        return worst;
    }
};

// A fixed-frequency train rises *inside* its first tone. In a guarded
// dwell the RF ramp is external, except for a packed interior opening.
// Sub9 has a different physical sample clock and no shaped edges.
double internal_rise(const Profile& p) {
    if (p.packed()) return p.ramp_samples() / p.iq_rate_hz();
    if (p.guarded_hops() || !p.smooth_tones()) return 0.;
    return detail::train_edge_samples(p, p.iq_rate()) / p.iq_rate_hz();
}

double join(const Profile& p) {
    return p.single_tone_dwell() ? 0. : detail::transition_support(p) / p.iq_rate_hz();
}

struct Onset { double seconds; bool limited; };

std::optional<Onset> first_aperture(const Profile& p, const Observer& observer,
                                    double horizon, double ramp, double needed) {
    const double rate = p.iq_rate_hz();
    if (observer.doppler > 0.) horizon = std::min(horizon, 1. / observer.doppler);
    if (needed > horizon) return {};
    if (!observer.diffuse) {
        // Matched flat-channel energy is the sum of squared sample gains.
        // The first sample of a rise is zero. Integrate only the short
        // edge explicitly, then count any remaining unit-power samples.
        const auto count = static_cast<unsigned>(std::lround(ramp * rate));
        const bool rolling = p.fhss.enabled() && !p.guarded_hops();
        const double target = needed * rate;
        double energy = 0.;
        for (unsigned i = 0; i < count; ++i) {
            if ((i + 1.) / rate > horizon) return {};
            const double gain = rolling ? p.fhss_gain(p.flat_offset() - p.ramp_samples() + i) :
                static_cast<float>(.5 - .5 * std::cos(std::numbers::pi * i / (count - 1.)));
            energy += gain * gain;
            if (energy >= target) return Onset{(i + 1.) / rate, i == 1};
        }
        const double samples = count + std::ceil(target - energy);
        if (samples / rate > horizon) return {};
        return Onset{samples / rate, samples == 1.};
    }

    // Continuous Gaussian covariance, including the fractionally delayed
    // path. Never quote an aperture containing only a zero onset sample.
    const double floor = (ramp > 0. ? 2. : 1.) / rate;
    const auto detects = [&](double t) {
        return first_tone_response(t, ramp, observer.delay, observer.doppler) >= needed;
    };
    if (horizon < floor || !detects(horizon)) return {};
    if (detects(floor)) return Onset{floor, true};
    double low = floor, high = horizon;
    for (unsigned i = 0; i < 44; ++i) {
        const double mid = .5 * (low + high);
        if (detects(mid)) high = mid; else low = mid;
    }
    return Onset{high, false};
}

// With fixed work per group, normalized noise thresholds and fade
// variance decrease with count. Search only integer, scored endpoints.
double first_count(double low, double high, const auto& enough) {
    if (!(high > low) || !std::isfinite(high) || !enough(high))
        return std::numeric_limits<double>::infinity();
    while (high - low > 1.) {
        const double mid = std::floor(.5 * (low + high));
        if (mid == low || mid == high) break;
        if (enough(mid)) high = mid;
        else low = mid;
    }
    return high;
}

double sufficient_tones(const Profile& p, const auto& enough) {
    // A packed RF-path search can lose power just after a retune.
    // Compare endpoints with the same position in the dwell first,
    // then search the winning interval at constant RF trial count.
    const auto layout = p.dwell_layout();
    const double initial = p.packed() ? layout.tones : 1.;
    const double span = p.packed() ? initial * layout.slots : 1.;
    if (enough(initial)) return first_count(0., initial, enough);
    const auto at_end = [&](double k) { return enough(initial + k * span); };
    double high = 1.;
    while (high * span < 0x1p52 && !at_end(high)) high *= 2.;
    const double k = first_count(0., high, at_end);
    if (!std::isfinite(k)) return k;
    return first_count(initial + (k - 1.) * span, initial + k * span, enough);
}

// No keyed phase, position or payload oracle. On the steady part of each
// tone project onto the *span* of the K public sinusoids and add energies
// across disjoint looks. Even on a truncated aperture the orthogonal
// projector has rank <= K and norm <= 1. Adding K overlapping periodogram
// bins as independent noise powers would not have this property. The true
// tone belongs to the span, so its one-bin mean capture is a lower bound.
// Compare a bank per RF path with one projector covering every RF channel.
// Unlike a search over unknown tone sequences, neither pays K^n trials.
double grid_tones(const Profile& p, const Observer& observer, std::size_t channels) {
    const double inf = std::numeric_limits<double>::infinity();
    const double trim = join(p);
    const double core = 1. / p.fsk_rate_hz() - 2. * trim - observer.delay;
    if (!(core > 0.)) return inf;
    const double opening = std::max(0., internal_rise(p) - trim);
    const double log_channels = std::log(double(channels));
    const auto layout = p.dwell_layout();
    double best = inf, previous = 0.;
    // Choose a look duration from public channel parameters before
    // listening. Bound the computation even for multi-day holds.
    for (double scale : {0., .5, 1., 2.}) {
        const double looks = std::max(1., std::ceil(scale * observer.doppler * core));
        if (looks == previous) continue;
        previous = looks;
        const double capture = covariance_average(std::numbers::pi * observer.doppler * core /
                                                   looks / std::numbers::sqrt2);
        const auto enough = [&](double n) {
            const double exposure = n * core - opening;
            const double rank = n * looks * p.position_count();
            if (observer.sufficient(exposure, rank * channels, 0., capture)) return true;
            if (channels == 1) return false;
            // Latest legal opening crosses the most retunes. For a
            // non-packed final short dwell also charge the word reset.
            const double changes = p.packed() ?
                std::ceil(std::floor((n - 1.) / layout.tones) / layout.slots) :
                (n - 1.) * layout.groups / p.tone_count();
            return observer.sufficient(exposure, rank, (1. + changes) * log_channels, capture);
        };
        best = std::min(best, sufficient_tones(p, enough));
    }
    return best;
}

std::optional<DataObserverEstimate> packed_observer(const LinkPlan& plan, const Observer& observer,
                                                   std::size_t channels) {
    const auto& p = plan.profile;
    const PackedWindows windows{p, observer.delay};
    const double tone = windows.tone(), ramp = windows.ramp();
    const double edge = p.flat_offset() / windows.rate();
    const double log_frequencies = std::log(double(channels) * p.position_count());
    const double needed = observer.onset_exposure(log_frequencies);

    // The two opening cases have different RF onset and scored durations.
    // An interior opening tapers inside the first tone.
    PackedWindows::Time first;
    bool limited = false, first_ok = true;
    for (const bool interior : {false, true}) {
        const double horizon = (interior ? tone : ramp + tone) - join(p);
        const auto aperture = first_aperture(p, observer, horizon, ramp, needed);
        if (!aperture) { first_ok = false; break; }
        const double quiet = interior ? 0. : edge - ramp;
        if (quiet + aperture->seconds > first.elapsed) {
            first = {quiet + aperture->seconds, quiet};
            limited = aperture->limited;
        }
    }
    if (first_ok)
        return DataObserverEstimate{first.elapsed / plan.word_seconds, first.elapsed - first.quiet,
                                    ObserverMethod::first_tone, limited};

    // Sum independent tone powers. Trim the initial taper once, and count
    // RF hypotheses only when crossing a physical dwell boundary.
    const double per_tone = tone - observer.delay - 2. * join(p);
    double best = std::numeric_limits<double>::infinity(), quiet = 0.;
    auto method = ObserverMethod::tone_power;
    if (per_tone > 0.) {
        const double looks = std::max(1., std::ceil(2. * observer.doppler * tone));
        const double fraction = covariance_average(std::numbers::pi * observer.doppler * tone / looks / std::numbers::sqrt2);
        const double log_positions = std::log(double(p.position_count())), log_channels = std::log(double(channels));
        const auto enough = [&](double n) {
            const double groups = std::floor((n - 1.) / p.tones_per_hop());
            const double changes = std::ceil(groups / p.groups_per_dwell());
            return observer.sufficient(std::max(0., n * per_tone - ramp), n * looks,
                                       n * log_positions + (1. + changes) * log_channels, fraction);
        };
        const auto time = windows.tone_end(sufficient_tones(p, enough));
        best = time.elapsed; quiet = time.quiet;
    }
    const auto grid = windows.tone_end(grid_tones(p, observer, channels));
    if (grid.elapsed < best) { best = grid.elapsed; quiet = grid.quiet; method = ObserverMethod::tone_grid; }
    const double band = p.position_count() * p.tone_spacing_hz();
    if (p.fhss.enabled()) {
        const double single = radiometer_time(observer, band, std::log(double(channels)));
        double latest = 0., latest_quiet = 0.;
        bool fits = true;
        const auto k = p.groups_per_dwell();
        for (const auto j : {std::size_t(0), k - 1}) {
            const double start = (j ? ramp : edge) + observer.delay;
            const double available = (p.groups_per_dwell() - j) * p.tones_per_hop() * tone -
                observer.delay - (j ? ramp : 0.);
            if (single > available) { fits = false; break; }
            if (start + single > latest) { latest = start + single; latest_quiet = windows.quiet(j); }
        }
        if (fits && latest < best) { best = latest; quiet = latest_quiet; method = ObserverMethod::channel_power; }
    }
    const auto wide = windows.wide_end(radiometer_time(observer, union_bandwidth(p, band), 0.));
    if (wide.elapsed < best) { best = wide.elapsed; quiet = wide.quiet; method = ObserverMethod::wideband; }
    const double ratio = best / plan.word_seconds;
    if (!(best > quiet) || !(ratio > 0.) || !std::isfinite(ratio)) return {};
    return DataObserverEstimate{ratio, best - quiet, method};
}

// The bank can also sum powers of short projections instead of trying to
// keep phase through a fade. Search the unknown frequency once per stable
// piece, not once per Doppler look. No access to the keyed schedule is needed.
double tone_power_time(const Profile& p, const Observer& observer, const FlatWindows& windows,
                       double log_frequencies, ObserverMethod& method) {
    const double tone = 1. / p.fsk_rate_hz();
    const bool rolling = p.fhss.enabled() && !p.guarded_hops();
    const double trim = join(p);
    const double first = rolling ? std::min(tone - trim - windows.start, windows.full) :
        tone - observer.delay - trim - internal_rise(p);
    if (!(first > 0.)) return std::numeric_limits<double>::infinity();
    const double log_positions = std::log(double(p.position_count()));
    const double log_channels = log_frequencies - log_positions;
    const auto capture = [&](double duration) {
        return covariance_average(std::numbers::pi * observer.doppler * duration / std::numbers::sqrt2);
    };
    const auto looks = [&](double duration) { return std::max(1., std::ceil(2. * observer.doppler * duration)); };

    // A long opening tone can span many Doppler looks with one common
    // frequency. Find a sufficient integer prefix without sampling a signal.
    const double count = looks(first), step = first / count;
    const double fraction = capture(step);
    const double opening = first_count(0., count, [&](double n) {
        return observer.sufficient(n * step, n, log_frequencies, fraction);
    });
    double best = windows.start + internal_rise(p) + opening * step;
    // Continue observation across words without expanding a repeated waveform.
    const auto repeated = [&](double groups_per_word, const auto& detects, const auto& finish) {
        double groups = groups_per_word;
        while (groups < 0x1p52 && !detects(groups)) groups *= 2.;
        const double n = first_count(0., groups, detects);
        if (!std::isfinite(n)) return;
        const double words = std::floor((n - 1.) / groups_per_word);
        const auto last = static_cast<std::size_t>(n - 1. - words * groups_per_word);
        const double elapsed = windows.preceding_time(words) + finish(last, n);
        best = std::min(best, elapsed);
    };
    if (std::isfinite(best)) return best;
    if (!rolling) {
        const double core = tone - observer.delay - 2. * trim;
        if (!(core > 0.)) return best;
        const double next_count = looks(core), next_step = core / next_count;
        const double retained = std::min(fraction, capture(next_step));
        // One position per tone, one RF choice per dwell. If the last
        // dwell is short, this affine upper bound still covers its reset.
        const double hops_per_tone = double(windows.count) / p.tone_count();
        repeated(p.tone_count(), [&](double n) {
            const double changes = (n - 1.) * hops_per_tone;
            const double trials = n * log_positions + (1. + changes) * log_channels;
            return observer.sufficient(first + (n - 1.) * core, count + (n - 1.) * next_count, trials, retained);
        }, [&](std::size_t last, double tones) {
            const auto tone_start = p.tone_offset(last) / p.iq_rate_hz();
            if (!p.long_tone_energy() || p.fhss.enabled() || p.hopping) return tone_start + tone;

            // The repeated search above finds the first sufficient whole-tone
            // endpoint. The final held tone may contribute only part of its
            // power-look sequence, with the same false-alarm charge for every
            // position touched so far.
            const auto prefix = first_count(0., next_count, [&](double n) {
                return observer.sufficient(first + (tones - 2.) * core + n * next_step,
                    count + (tones - 2.) * next_count + n, tones * log_positions, retained);
            });
            // tone_start already includes the delay of every preceding tone
            // in this word. The detector also keeps looks from earlier words.
            return tone_start + std::min(tone, trim + observer.delay + prefix * next_step);
        });
    } else {
        // A rolling tone can cross RF boundaries. Use complete dwells,
        // omitting a shortened tail unless the entire word fits one dwell.
        // Within each word, a prefix of d dwells contains at most d*D/T
        // tone changes. Trim the delay after each split, then truncate to
        // the common guaranteed exposure. D is dwell time, T is tone time.
        const double groups = std::max<std::size_t>(1, p.block_samples() / p.dwell_samples());
        const double splits = std::min(windows.dwell, windows.word) / tone;
        const double length = windows.full - splits * (observer.delay + 2. * trim);
        if (length > 0.) {
            const double max_piece = std::min(tone, windows.full);
            const double max_look = observer.doppler > 0. ? std::min(max_piece, .5 / observer.doppler) : max_piece;
            const double fraction_bound = capture(max_look);
            const double looks_bound = 1. + splits +
                (max_look < max_piece ? 2. * observer.doppler * length : 0.);
            const auto finish = [&](std::size_t last, double) {
                return last * windows.dwell + windows.start + windows.full;
            };
            repeated(groups, [&](double n) {
                const double positions = 1. + n * splits + (n - 1.) / groups;
                const double trials = positions * log_positions + n * log_channels;
                return observer.sufficient(n * length, n * looks_bound, trials, fraction_bound);
            }, finish);
            const double path = best;
            repeated(groups, [&](double n) {
                const double rank = n * looks_bound * p.position_count();
                return observer.sufficient(n * length, rank, n * log_channels, fraction_bound) ||
                       observer.sufficient(n * length, rank * p.fhss.shifts_hz.size(), 0., fraction_bound);
            }, finish);
            if (best < path) method = ObserverMethod::tone_grid;
        }
    }
    return best;
}

} // namespace

std::optional<DataObserverEstimate> estimate_data_observer(const LinkPlan& plan, std::optional<double> cn0_db_hz,
                                                           std::uint32_t search_cells) {
    if (!search_cells) return {};
    const auto& p = plan.profile;
    const bool diffuse = plan.simulation_channel == Channel::diffuse;
    const Observer observer{std::pow(10., cn0_db_hz.value_or(plan.cn0_db_hz) / 10.), plan.doppler_hz,
                            .001 * plan.delay_ms, diffuse, std::log(double(search_cells))};
    if (!plan.fits || !(plan.word_seconds > 0.) || !std::isfinite(plan.word_seconds) ||
        !(observer.power > 0.) || !std::isfinite(observer.power) ||
        !(observer.doppler >= 0.) || !std::isfinite(observer.doppler) ||
        !(observer.delay >= 0.) || !std::isfinite(observer.delay) ||
        (!diffuse && plan.simulation_channel != Channel::flat) ||
        !p.tone_samples() || !p.tone_count() || !p.position_count()) return {};

    const bool gated = p.fhss.enabled() || p.hopping;
    const auto channels = p.fhss.enabled() ? p.fhss.shifts_hz.size() : 1;
    if (!channels || (gated && (!p.dwell_samples() || (p.guarded_hops() && !p.tones_per_hop())))) return {};
    if (p.packed()) return packed_observer(plan, observer, channels);
    const double tone = 1. / p.fsk_rate_hz();
    const double ramp = gated ? p.ramp_samples() / p.iq_rate_hz() : internal_rise(p);
    const auto windows = gated ? flat_windows(p, observer.delay) :
        FlatWindows{plan.word_seconds, plan.word_seconds, observer.delay,
                    plan.word_seconds - observer.delay, plan.word_seconds - observer.delay, 1};
    const double quiet = gated ? p.flat_offset() / p.iq_rate_hz() - ramp : 0.;
    if (!(windows.full > 0.)) return {};

    // One endpoint, chosen before seeing the recording. Bonferroni controls
    // the entire frequency bank, including overlapping or correlated trials.
    const double log_frequencies = std::log(double(channels * p.position_count()));
    const double needed = observer.onset_exposure(log_frequencies);
    double horizon = (p.guarded_hops() ? ramp + tone : tone - quiet) - join(p);
    if (gated) horizon = std::min(horizon, ramp + windows.full + observer.delay);
    if (const auto first = first_aperture(p, observer, horizon, ramp, needed)) {
        return DataObserverEstimate{(quiet + first->seconds) / plan.word_seconds, first->seconds,
                                    ObserverMethod::first_tone, first->limited};
    }

    auto method = ObserverMethod::tone_power;
    double elapsed = tone_power_time(p, observer, windows, log_frequencies, method);
    // A rolling FHSS hold can change RF inside a tone. Its dwell-based
    // detectors above and below already split at those boundaries.
    if (!gated || p.guarded_hops()) {
        const double n = grid_tones(p, observer, channels);
        if (std::isfinite(n)) {
            const double words = std::floor((n - 1.) / p.tone_count());
            const auto last = static_cast<std::size_t>(n - 1. - words * p.tone_count());
            const double grid = words * plan.word_seconds + p.tone_offset(last) / p.iq_rate_hz() + tone;
            if (grid < elapsed) { elapsed = grid; method = ObserverMethod::tone_grid; }
        }
    }
    const double band = p.position_count() * p.tone_spacing_hz();
    if (p.fhss.enabled()) {
        const double single = radiometer_time(observer, band, std::log(double(channels)));
        if (single <= windows.full && windows.start + single < elapsed) {
            elapsed = windows.start + single;
            method = ObserverMethod::channel_power;
        }
    }
    const double all = radiometer_time(observer, union_bandwidth(p, band), 0.);
    const double wide = gated ? windows.elapsed(all) : ramp + observer.delay + all;
    if (wide < elapsed) {
        elapsed = wide;
        method = ObserverMethod::wideband;
    }
    const double ratio = elapsed / plan.word_seconds;
    if (!(elapsed > quiet) || !(ratio > 0.) || !std::isfinite(ratio)) return {};
    return DataObserverEstimate{ratio, elapsed - quiet, method};
}

std::optional<double> radiometer_data_time_ratio(const LinkPlan& plan, std::optional<double> cn0_db_hz) {
    const auto estimate = estimate_data_observer(plan, cn0_db_hz);
    return estimate ? std::optional{estimate->time_ratio} : std::nullopt;
}

} // namespace datapump::matrix
