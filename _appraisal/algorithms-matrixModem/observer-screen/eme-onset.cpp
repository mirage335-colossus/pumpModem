// Idealized, single-endpoint EME observer calculation. No modem implementation.
// Compile with c++ -O2 -std=c++20 eme-onset.cpp -o /tmp/eme-onset
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace {
constexpr double pi = std::numbers::pi;
const double cn0_db_hz = 10. * std::log10(1.5e6) - 186. + 178.;
const double cn0 = std::pow(10., cn0_db_hz / 10.);
constexpr double pfa = .01, pd_target = .9, ramp = .020, quiet = .020, tone = .032;

double envelope(double t, bool gated) {
    if (t < 0.) return 0.;
    if (!gated || t >= ramp) return 1.;
    const double s = std::sin(.5 * pi * t / ramp);
    return s * s;
}

double variance_ratio(double t, bool gated, double delay, double width,
                      double density, unsigned n);

double detection(double t, bool gated, unsigned channels, unsigned n) {
    const double threshold = std::log(64. * channels / pfa);
    const double ratio = variance_ratio(t, gated, .0005, 6., cn0, n);
    return std::exp(-threshold / (1. + ratio));
}

double time_to_target(bool gated, unsigned channels, unsigned n) {
    double low = 0., high = tone + (gated ? ramp : 0.);
    if (detection(high, gated, channels, n) < pd_target)
        throw std::runtime_error("target not reached within first tone");
    for (unsigned i = 0; i < 45; ++i) {
        const double mid = (low + high) / 2.;
        if (detection(mid, gated, channels, n) < pd_target) low = mid;
        else high = mid;
    }
    return high;
}

// Independent quadrature for a deterministic complex displacement. Integrate
// the noise density over the disk that fails the energy threshold. The
// substitution x=R sin(theta) removes the square-root endpoint singularity.
double disk_miss(double energy, unsigned hypotheses, unsigned n) {
    const double radius = std::sqrt(std::log(hypotheses / pfa));
    const double displacement = std::sqrt(energy);
    const double step = pi / n;
    double integral = 0.;
    for (unsigned i = 0; i < n; ++i) {
        const double angle = -.5 * pi + (i + .5) * step;
        const double x = radius * std::sin(angle);
        const double y = radius * std::cos(angle);
        integral += std::exp(-(x - displacement) * (x - displacement)) *
                    std::erf(y) * y / std::sqrt(pi) * step;
    }
    return integral;
}

double deterministic_energy(unsigned hypotheses, unsigned n) {
    double low = 0., high = 1.;
    while (disk_miss(high, hypotheses, n) > 1. - pd_target) high *= 2.;
    for (unsigned i = 0; i < 60; ++i) {
        const double mid = (low + high) / 2.;
        if (disk_miss(mid, hypotheses, n) > 1. - pd_target) low = mid;
        else high = mid;
    }
    return high;
}

// Composite midpoint nodes split at envelope and delayed-ray boundaries.
// Splitting keeps the short RF ramp resolved for multi-second tones.
struct Node { double t, weight; };
std::vector<Node> nodes(double end, double delay, bool gated, unsigned n) {
    std::vector<double> cuts{0., end};
    for (double cut : {delay, gated ? ramp : 0., gated ? delay + ramp : 0.})
        if (cut > 0. && cut < end) cuts.push_back(cut);
    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
    std::vector<Node> result;
    for (unsigned k = 1; k < cuts.size(); ++k) {
        const double step = (cuts[k] - cuts[k - 1]) / n;
        for (unsigned i = 0; i < n; ++i)
            result.push_back({cuts[k - 1] + (i + .5) * step, step});
    }
    return result;
}

double variance_ratio(double t, bool gated, double delay, double width,
                      double density, unsigned n) {
    const auto grid = nodes(t, delay, gated, n);
    double norm = 0., total = 0.;
    for (const auto node : grid) {
        const double w = envelope(node.t, gated);
        norm += node.weight * w * w;
    }
    for (double d : {0., delay}) {
        std::vector<double> b;
        b.reserve(grid.size());
        for (auto node : grid)
            b.push_back(node.weight * envelope(node.t, gated) * envelope(node.t - d, gated));
        for (unsigned i = 0; i < grid.size(); ++i) {
            total += b[i] * b[i];
            for (unsigned j = 0; j < i; ++j) {
                const double x = pi * width * (grid[i].t - grid[j].t);
                total += 2. * b[i] * b[j] * std::exp(-.5 * x * x);
            }
        }
    }
    return density * total / (2. * norm);
}

struct Preset {
    const char* name;
    double density, delay, width, first_tone, guard, observation_limit;
    unsigned positions, channels;
    bool gated;
};

void report_preset(Preset p) {
    const double threshold = std::log(double(p.positions) * p.channels / pfa);
    const auto pd = [&](double t, unsigned n) {
        return std::exp(-threshold / (1. + variance_ratio(t, p.gated, p.delay, p.width, p.density, n)));
    };
    // This screen ends at the first tone or dwell boundary. A target outside
    // that interval is reported as unqualified.
    // These rolling profiles retain their tone clock. The first tone ends
    // 60 ms before its nominal boundary relative to RF emission. A dwell
    // also reserves the final 60 ms quiet and 20 ms ramp down.
    double high = std::min(p.first_tone - (p.gated ? .060 : 0.), p.observation_limit);
    if (pd(high, 256) < pd_target) {
        std::printf("%s,unavailable_within_first_tone_or_dwell,%.9f\n", p.name, pd(high, 256));
        return;
    }
    const auto solve = [&](unsigned n) {
        double low = 0., upper = high;
        for (unsigned i = 0; i < 40; ++i) {
            const double mid = (low + upper) / 2.;
            if (pd(mid, n) < pd_target) low = mid;
            else upper = mid;
        }
        return upper;
    };
    const double coarse = solve(128), fine = solve(256);
    if (std::abs(coarse - fine) / fine > 2e-4)
        throw std::runtime_error("preset midpoint convergence check failed");
    const double elapsed = fine + p.guard;
    std::printf("%s,%.9g,%.9g,%.9g,%.9g\n", p.name, fine, elapsed,
                pd(std::min(.001, high), 256), elapsed / (p.first_tone * 32.));
}

// Mean R(lag)^power over a square observation aperture. The triangular
// lag density is 2(T-lag)/T². The discarded Gaussian tail is negligible.
double mean_correlation(double duration, unsigned power, unsigned resolution) {
    constexpr double width = 30.;
    const double edge = std::min(duration, 10. / (pi * width));
    const double step = edge / resolution;
    double sum = 0.;
    for (unsigned i = 0; i < resolution; ++i) {
        const double lag = (i + .5) * step;
        const double z = pi * width * lag;
        sum += (duration - lag) * std::exp(-.5 * power * z * z);
    }
    return 2. * sum * step / (duration * duration);
}

// Minimize the stated exponential bound over the nonnegative parameter.
// The objective is convex in u. Bracket the minimum before golden search.
double best_bound(unsigned looks, double h, double x, unsigned resolution) {
    constexpr double density = 200.;
    const double energy = looks * density * h * mean_correlation(h, 1, resolution);
    const double total = looks * density * h;
    const double variance = std::min(energy * energy,
        total * total * mean_correlation(looks * h, 2, resolution));
    const double a = variance / energy;
    const double excess = std::sqrt(2. * looks * x) + x;
    const auto objective = [&](double u) {
        return looks * (u - std::log1p(u)) + u * excess -
            energy / a * std::log1p(a * u / (1. + u));
    };
    double upper = 1.;
    while (objective(2. * upper) < objective(upper)) upper *= 2.;
    upper *= 2.;
    double lower = 0.;
    constexpr double fraction = .38196601125010515;
    for (unsigned i = 0; i < 90; ++i) {
        const double left = lower + fraction * (upper - lower);
        const double right = upper - fraction * (upper - lower);
        if (objective(left) < objective(right)) upper = right;
        else lower = left;
    }
    return objective((lower + upper) / 2.);
}

void report_hf_bound(const char* name, double guard, unsigned channels) {
    constexpr double tone_seconds = 6.144, delay = .007;
    const double first = tone_seconds - delay - (channels > 1 ? .080 : 0.);
    const unsigned available = static_cast<unsigned>(std::ceil(2. * 30. * first));
    const double h = first / available;
    const double x = std::log(8. * channels / pfa);
    for (unsigned n = 1; n <= std::min(64u, available); ++n) {
        const double coarse = best_bound(n, h, x, 2048);
        const double fine = best_bound(n, h, x, 4096);
        if (std::abs(coarse - fine) > 1e-5)
            throw std::runtime_error("HF midpoint convergence check failed");
        if (fine <= std::log(1. - pd_target)) {
            std::printf("%s,%u,%.9g,%.9g,%.9g\n", name, n, h,
                        guard + n * h, fine);
            return;
        }
    }
    std::printf("%s,unavailable_in_64_looks\n", name);
}
}

int main() {
    // With no delay or Doppler and a flat envelope, E/N0 = (C/N0) T.
    const double flat = variance_ratio(.001, false, 0., 0., cn0, 128);
    if (std::abs(flat / (cn0 * .001) - 1.) > 1e-11)
        throw std::runtime_error("flat closed-form control failed");
    std::printf("C/N0 %.11f dB-Hz; flat zero-delay/zero-Doppler E/N0 %.9f\n",
                cn0_db_hz, flat);
    std::puts("envelope,M,Pd_at_1ms_emitted,Pd_at_32ms_scheduled,T90_emit_us,T90_elapsed_us,T90_over_word");
    struct Case { bool gated; unsigned channels; };
    for (const auto c : std::array{Case{false,1}, Case{true,1}, Case{true,20},
                                   Case{true,75}, Case{false,20}, Case{false,75}}) {
        const double coarse = time_to_target(c.gated, c.channels, 256);
        const double t = time_to_target(c.gated, c.channels, 512);
        if (std::abs(coarse - t) / t > 1e-4)
            throw std::runtime_error("midpoint convergence check failed");
        const double guard = c.gated ? quiet : 0.;
        const double elapsed = t + guard;
        std::printf("%s,%u,%.9f,%.9f,%.6f,%.6f,%.9g\n",
                    c.gated ? "gated" : "flat", c.channels,
                    detection(.001, c.gated, c.channels, 512),
                    detection(tone - guard, c.gated, c.channels, 512), t * 1e6,
                    elapsed * 1e6, elapsed / (c.gated ? 1.6 : 1.024));
    }

    std::puts("preset,T90_emit_s,T90_elapsed_s,Pd_at_1ms_emitted,T90_over_word");
    const double vhf = std::pow(10., 20.020599913 / 10.);
    for (const auto& p : std::array{
            Preset{"Sub9_off", .5, .000005, .001, 400., 0., 400., 5, 1, false},
            Preset{"VHF_off", vhf, .0005, .1, 4.096, 0., 4.096, 128, 1, false},
            Preset{"UHF_off", vhf, .0005, .1, 3.072, 0., 3.072, 128, 1, false},
            Preset{"VHF_200_manual_40s", vhf, .0005, .1, 4.096, .060, 40., 128, 200, true},
            Preset{"VHF_200_1s", vhf, .0005, .1, 4.096, .060, .860, 128, 200, true}}) {
        report_preset(p);
    }
    std::puts("deterministic_no_spread,K,E_over_N0_dB");
    for (unsigned k : {32u, 32u * 200u, 352u * 4u}) {
        const double coarse = deterministic_energy(k, 2048);
        const double fine = deterministic_energy(k, 4096);
        if (std::abs(coarse - fine) / fine > 1e-9)
            throw std::runtime_error("disk quadrature convergence check failed");
        std::printf("deterministic,%u,%.9f\n", k, 10. * std::log10(fine));
        if (k == 32)
            std::printf("Acoustic_99.29_dB_Hz_continuous_no_sample_floor,T90_s,%.12g\n",
                        fine / std::pow(10., 99.29 / 10.));
    }
    std::puts("HF_worst,looks,look_s,elapsed_s,log_miss_bound");
    report_hf_bound("off", .007, 1);
    report_hf_bound("200_channels", .087, 200);
}
