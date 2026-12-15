#include "datapump/matrix/link_plan.hpp"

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
// with Poisson weights. Even 352 positions x 200 shifts need E/N0 below 32.
double flat_target(double threshold) {
    const auto detects = [threshold](double energy) {
        double poisson = std::exp(-energy), term = std::exp(-threshold);
        double tail = term, probability = poisson * tail;
        for (unsigned k = 1; k <= 128; ++k) {
            poisson *= energy / k;
            term *= threshold / k;
            tail += term;
            probability += poisson * tail;
        }
        return probability >= detection;
    };
    double low = 0., high = 32.;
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

    // One preselected endpoint and statistic. A complex Gaussian noise
    // quadratic form with trace <= n and norm <= 1 has upper deviation
    // sqrt(2nx)+x at tail exp(-x). Center on its actual noise mean.
    // Use the same bound on the true path, with a Laplace bound on misses.
    bool sufficient(double exposure, double n, double log_trials, double captured = 1.) const {
        const double x = log_trials - std::log(false_alarm);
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
    std::size_t packed = 1;
    double remainder = 0.;
    const Profile* fractional = nullptr;
    double delay = 0.;

    double endpoint(double words, std::size_t tone, double after_flat_start) const {
        if (!std::isfinite(words)) return std::numeric_limits<double>::infinity();
        const auto& p = *fractional;
        const auto phases = p.groups_per_dwell();
        const auto cycles = std::floor(words / phases);
        const auto remaining = static_cast<std::uint64_t>(std::fmod(words, double(phases)));
        // Every group phase repeats after k words.
        // Use a double number of complete cycles, then exact native offsets
        // for the bounded suffix. This also avoids integer overflow for very
        // weak theoretical links that need many repeated words.
        const auto cycle_samples = p.word_offset(0, phases);
        double worst = 0.;
        for (std::uint64_t phase = 0; phase < phases; ++phase) {
            const double samples = cycles * cycle_samples + p.word_offset(phase * p.address_step(), remaining) +
                p.tone_offset(tone, (phase + remaining) * p.address_step());
            worst = std::max(worst, samples / p.iq_rate_hz() + after_flat_start);
        }
        return worst;
    }

    double preceding_time(double words) const {
        // Bound the elapsed time for any opening phase. Only one subslot
        // per physical dwell includes the sampling-grid remainder.
        return words * word + std::ceil(words / packed) * remainder;
    }

    double elapsed(double exposure) const {
        const double per_word = (count - 1) * full + last;
        if (!(per_word > 0.) || !(full > 0.) || !std::isfinite(exposure))
            return std::numeric_limits<double>::infinity();
        const double words = std::max(0., std::ceil(exposure / per_word) - 1.);
        if (!std::isfinite(words)) return std::numeric_limits<double>::infinity();
        const double rest = exposure - words * per_word;
        const double before = std::clamp(std::ceil(rest / full) - 1., 0., double(count - 1));
        if (fractional)
            return endpoint(words, static_cast<std::size_t>(before) * fractional->tones_per_hop(),
                delay + rest - before * full);
        return preceding_time(words) + before * dwell + start + (rest - before * full);
    }
};

FlatWindows flat_windows(const Profile& p, double delay) {
    const double rate = p.iq_rate_hz(), word = p.block_samples() / rate;
    const auto dwell = p.dwell_samples();
    const bool fractional = p.packed() && p.groups_per_word() > 1;
    const auto count = fractional ? p.groups_per_word() : 1 + (p.block_samples() - 1) / dwell;
    const double offset = p.flat_offset() / rate;
    const auto flat = [&](std::size_t index) {
        if (p.guarded_hops())
            return std::min(p.tones_per_hop(), p.tone_count() - index * p.tones_per_hop()) / p.fsk_rate_hz();
        return std::min(dwell, p.block_samples() - index * dwell) / rate - 2. * offset;
    };
    auto windows = FlatWindows{word, dwell / rate, offset + delay, flat(0) - delay,
            std::max(0., flat(count - 1) - delay), count, p.words_per_dwell(),
            (p.max_word_samples() - p.block_samples()) / rate};
    if (fractional) {
        windows.fractional = &p;
        windows.delay = delay;
        windows.start = 0.;
        for (std::uint64_t phase = 0; phase < p.groups_per_dwell(); ++phase)
            windows.start = std::max(windows.start, p.tone_offset(0, phase * p.address_step()) / rate + delay);
    }
    return windows;
}

double union_bandwidth(const Profile& p, double band) {
    auto shifts = p.fhss.shifts_hz;
    std::ranges::sort(shifts);
    double width = band;
    for (std::size_t i = 1; i < shifts.size(); ++i)
        width += std::min(band, shifts[i] - shifts[i - 1]);
    return width;
}

// The bank can also sum powers of short projections instead of trying to
// keep phase through a fade. Search the unknown frequency once per stable
// piece, not once per Doppler look. No access to the keyed schedule is needed.
double tone_power_time(const Profile& p, const Observer& observer, const FlatWindows& windows,
                       double log_frequencies) {
    const double tone = 1. / p.fsk_rate_hz();
    const bool rolling = p.fhss.enabled() && !p.guarded_hops();
    const double first = rolling ? std::min(tone - windows.start, windows.full) : tone - observer.delay;
    if (!(first > 0.)) return std::numeric_limits<double>::infinity();
    const double log_positions = std::log(double(p.position_count()));
    const double log_channels = log_frequencies - log_positions;
    // For a fixed group shape, the threshold per group decreases with
    // count, as does the bound on normalized fading variance.
    const auto search = [](double groups, const auto& detects) {
        if (!(groups >= 1.) || !std::isfinite(groups) || !detects(groups))
            return std::numeric_limits<double>::infinity();
        double low = 0., high = groups;
        while (high - low > 1.) {
            const double mid = std::floor(.5 * (low + high));
            if (mid == low || mid == high) break;
            if (detects(mid)) high = mid;
            else low = mid;
        }
        return high;
    };
    const auto capture = [&](double duration) {
        return covariance_average(std::numbers::pi * observer.doppler * duration / std::numbers::sqrt2);
    };
    const auto looks = [&](double duration) { return std::max(1., std::ceil(2. * observer.doppler * duration)); };

    // A long opening tone can span many Doppler looks with one common
    // frequency. Find a sufficient integer prefix without sampling a signal.
    const double count = looks(first), step = first / count;
    const double fraction = capture(step);
    const double opening = search(count, [&](double n) {
        return observer.sufficient(n * step, n, log_frequencies, fraction);
    });
    double best = windows.start + opening * step;
    // Continue observation across words without expanding a repeated waveform.
    const auto repeated = [&](double groups_per_word, const auto& detects, const auto& finish) {
        double groups = groups_per_word;
        while (groups < 0x1p52 && !detects(groups)) groups *= 2.;
        const double n = search(groups, detects);
        if (!std::isfinite(n)) return;
        const double words = std::floor((n - 1.) / groups_per_word);
        const auto last = static_cast<std::size_t>(n - 1. - words * groups_per_word);
        const double elapsed = windows.fractional ? windows.endpoint(words, last, tone) :
            windows.preceding_time(words) + finish(last);
        best = std::min(best, elapsed);
    };
    if (std::isfinite(best)) return best;
    if (!rolling) {
        // One position per tone, one RF choice per dwell. If the last
        // dwell is short, this affine upper bound still covers its reset.
        const double hops_per_tone = double(windows.count) / p.tone_count();
        repeated(p.tone_count(), [&](double n) {
            double changes;
            if (windows.fractional) {
                const double words = std::floor((n - 1.) / p.tone_count());
                const double last = n - 1. - words * p.tone_count();
                const double groups = words * p.groups_per_word() + std::floor(last / p.tones_per_hop());
                // Start in the last possible group of a physical dwell.
                // A new RF choice occurs only after all k groups, even
                // when the same dwell contains the next DATA word.
                changes = std::ceil(groups / p.groups_per_dwell());
            } else {
                const double crossings = (n - 1.) * hops_per_tone;
                // The first word could be the last in a shared dwell. Every
                // later RF choice then requires a full dwell of queued words.
                changes = std::min(crossings, (windows.packed - 1. + crossings) / windows.packed);
            }
            const double trials = n * log_positions + (1. + changes) * log_channels;
            return observer.sufficient(n * first, n * count, trials, fraction);
        }, [&](std::size_t last) { return p.tone_offset(last) / p.iq_rate_hz() + tone; });
    } else {
        // A rolling tone can cross RF boundaries. Use complete dwells,
        // omitting a shortened tail unless the entire word fits one dwell.
        // Within each word, a prefix of d dwells contains at most d*D/T
        // tone changes. Trim the delay after each split, then truncate to
        // the common guaranteed exposure. D is dwell time, T is tone time.
        const double groups = std::max<std::size_t>(1, p.block_samples() / p.dwell_samples());
        const double splits = std::min(windows.dwell, windows.word) / tone;
        const double length = windows.full - splits * observer.delay;
        if (length > 0.) {
            const double max_piece = std::min(tone, windows.full);
            const double max_look = observer.doppler > 0. ? std::min(max_piece, .5 / observer.doppler) : max_piece;
            const double fraction_bound = capture(max_look);
            const double looks_bound = 1. + splits +
                (max_look < max_piece ? 2. * observer.doppler * length : 0.);
            repeated(groups, [&](double n) {
                const double positions = 1. + n * splits + (n - 1.) / groups;
                const double trials = positions * log_positions + n * log_channels;
                return observer.sufficient(n * length, n * looks_bound, trials, fraction_bound);
            }, [&](std::size_t last) { return last * windows.dwell + windows.start + windows.full; });
        }
    }
    return best;
}

} // namespace

std::optional<DataObserverEstimate> estimate_data_observer(const LinkPlan& plan, std::optional<double> cn0_db_hz) {
    const auto& p = plan.profile;
    const bool diffuse = plan.simulation_channel == Channel::diffuse;
    const Observer observer{std::pow(10., cn0_db_hz.value_or(plan.cn0_db_hz) / 10.), plan.doppler_hz,
                            .001 * plan.delay_ms, diffuse};
    if (!plan.fits || !(plan.word_seconds > 0.) || !std::isfinite(plan.word_seconds) ||
        !(observer.power > 0.) || !std::isfinite(observer.power) ||
        !(observer.doppler >= 0.) || !std::isfinite(observer.doppler) ||
        !(observer.delay >= 0.) || !std::isfinite(observer.delay) ||
        (!diffuse && plan.simulation_channel != Channel::flat) ||
        !p.tone_samples() || !p.tone_count() || !p.position_count()) return {};

    const bool gated = p.fhss.enabled() || p.hopping;
    const auto channels = p.fhss.enabled() ? p.fhss.shifts_hz.size() : 1;
    if (!channels || (gated && (!p.dwell_samples() || (p.guarded_hops() && !p.tones_per_hop())))) return {};
    const double tone = 1. / p.fsk_rate_hz();
    const double ramp = gated ? p.ramp_samples() / p.iq_rate_hz() : 0.;
    const auto windows = gated ? flat_windows(p, observer.delay) :
        FlatWindows{plan.word_seconds, plan.word_seconds, observer.delay,
                    plan.word_seconds - observer.delay, plan.word_seconds - observer.delay, 1};
    const double quiet = windows.fractional ? std::max(0., windows.start - observer.delay - ramp) :
        gated ? p.flat_offset() / p.iq_rate_hz() - ramp : 0.;
    if (!(windows.full > 0.)) return {};

    // One endpoint, chosen before seeing the recording. Bonferroni controls
    // the entire frequency bank, including overlapping or correlated trials.
    const double log_frequencies = std::log(double(channels * p.position_count()));
    const double threshold = log_frequencies - std::log(false_alarm);
    const double needed = (diffuse ? threshold / -std::log(detection) - 1. : flat_target(threshold)) / observer.power;
    double horizon = p.guarded_hops() ? ramp + tone : tone - quiet;
    if (gated) horizon = std::min(horizon, ramp + windows.full + observer.delay);
    if (observer.doppler > 0.) horizon = std::min(horizon, 1. / observer.doppler);
    const auto detects = [&](double t) {
        return first_tone_response(t, ramp, observer.delay, observer.doppler) >= needed;
    };
    // The per-channel aperture floor does not shrink when more channels
    // are monitored. It avoids displaying sub-sample acoustic precision.
    const double period = 1. / p.iq_rate_hz();
    if (horizon >= period && needed <= horizon && detects(horizon)) {
        double low = 0., high = horizon;
        const bool limited = detects(period);
        if (limited) high = period;
        else for (unsigned i = 0; i < 44; ++i) {
            const double mid = .5 * (low + high);
            if (detects(mid)) high = mid;
            else low = mid;
        }
        return DataObserverEstimate{(quiet + high) / plan.word_seconds, high, ObserverMethod::first_tone, limited};
    }

    double elapsed = tone_power_time(p, observer, windows, log_frequencies);
    auto method = ObserverMethod::tone_power;
    const double band = p.position_count() * p.tone_spacing_hz();
    if (p.fhss.enabled()) {
        const double single = radiometer_time(observer, band, std::log(double(channels)));
        if (single <= windows.full && windows.start + single < elapsed) {
            elapsed = windows.start + single;
            method = ObserverMethod::channel_power;
        }
    }
    const double all = radiometer_time(observer, union_bandwidth(p, band), 0.);
    const double wide = gated ? windows.elapsed(all) : observer.delay + all;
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
