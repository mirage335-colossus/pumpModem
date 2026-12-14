// Stratified white-noise calculation for the full-window coherent nominee.
// See README.md for the precise event, integration weights and exclusions.
#include "datapump/crypto.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "matrix/coherent.hpp"
#include "matrix/coherent_opening.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace datapump::matrix;
using Complex = std::complex<double>;
constexpr std::array<Complex, 4> phase{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
constexpr UtcTime origin{std::chrono::seconds(1800000000)};
constexpr std::array edges{0., 12., 16., 18., 20., 22., 24., 26., 28., 30., 32., 34., 36., 38., 42., 50.,
                           std::numeric_limits<double>::infinity()};
constexpr std::array thousands{1, 1, 2, 2, 20, 30, 15, 10, 10, 7, 4, 2, 1, 1, 1, 1};
static_assert(edges.size() == thousands.size() + 1);

// Same charge as Receiver::opening_cutoff for these exact, uniform UTC
// calendars, one-cell profiles and two families (energy and coherent).
double charge(const Profile& p, const Search& search) {
    const auto step = p.acquisition_step_samples();
    const double starts = std::ceil(86400. * p.iq_rate_hz() / step) + 2 * search.tracking_radius_steps(p) + 3;
    const double pad = std::chrono::nanoseconds(utc_search_radius).count() + step * p.iq_sample_period_ns();
    const double addresses = 1 + std::ceil(2 * pad / p.utc_key_slot().count());
    const double centers = 1 + 2 * std::ceil(search.carrier_radius_hz * detail::projection_bins / p.iq_rate_hz());
    const unsigned clocks = search.clock_trial_ppm ? 3 : 1;
    return std::log(starts * addresses * words * centers * std::bit_width(symbols - 1u) * 2 * clocks);
}

// Average the actual menu on an aligned grid over one key slot. Do not
// multiply this rate by noncentral carriers, other clocks or other rungs.
double word_trials_per_day(const Profile& p) {
    const std::chrono::nanoseconds step(p.acquisition_step_samples() * p.iq_sample_period_ns());
    unsigned total = 0;
    for (auto t = origin; t < origin + p.utc_key_slot(); t += step)
        total += utc_candidate_word_points(t - step, t + step, p.utc_key_slot()).count;
    return 86400. * words * total / std::chrono::duration<double>(p.utc_key_slot()).count();
}

// Conservative simultaneous lower limits on the old event across both
// presets. Zero-hit strata add zero to this bound, regardless of their mass.
double lower_probability(int hits, int n) {
    if (!hits) return 0.;
    const double x = double(hits) / n;
    double lo = 0., hi = x;
    for (int i = 0; i < 64; ++i) {
        const auto p = (lo + hi) / 2;
        const auto divergence = x * std::log(x / p) + (x < 1 ? (1 - x) * std::log((1 - x) / (1 - p)) : 0);
        if (n * divergence >= std::log(2 * thousands.size() / .05)) lo = p;
        else hi = p;
    }
    return lo;
}

unsigned bin(int position) {
    return unsigned(2 * (first_bin + position)) & (detail::projection_bins - 1);
}

// A receive cell begins 'offset' samples into an unrelated tone. The
// remaining samples come from the next tone. Tabulate the two normalized
// rectangular-window DFTs over the possible differences of 64 bins.
struct Overlap {
    int offset;
    double relative;
    std::array<Complex, 127> left{}, right{};

    Overlap(int samples, double amplitude) : offset(samples), relative(amplitude) {
        if (!offset) return;
        for (int d = -63; d <= 63; ++d)
            for (int n = 0; n < cell_samples; ++n)
                (n < cell_samples - offset ? left : right)[63 + d] +=
                    std::polar(1. / cell_samples, 2 * std::numbers::pi * d * n / cell_samples);
    }

    void add(std::span<Complex> row, int first, const Tone& a, const Tone& b, int word, double amplitude) const {
        const int i = a.position[word] - first, j = b.position[word] - first;
        if (!offset) {
            row[i] += relative * amplitude * phase[a.phase_quarters];
            return;
        }
        const auto shifted = [&](const Tone& tone) {
            const int k = first_bin + int(tone.position[word]);
            return relative * amplitude * phase[tone.phase_quarters] *
                std::polar(1., 2 * std::numbers::pi * k * offset / cell_samples);
        };
        const auto x = shifted(a), y = shifted(b);
        for (int k = 0; k < int(row.size()); ++k)
            row[k] += x * left[63 + i - k] + y * right[63 + j - k];
    }
};

struct Draw {
    const Profile& p;
    std::mt19937_64 rng;
    std::normal_distribution<double> normal{0., std::sqrt(.5)};
    std::uniform_real_distribution<double> uniform{};
    std::array<std::array<Complex, 64>, symbols> raw{};
    std::vector<Sample> rows = std::vector<Sample>(symbols * detail::projection_bins);

    // Replace just the normalized matched component of this isotropic
    // Gaussian vector. The perpendicular residual is independent of it.
    void generate(std::span<const Tone> tones, unsigned target, double a, double b, double signal = 0.,
                  std::span<const Tone> other = {}, unsigned other_word = 0, const Overlap& overlap = {0, 0.}) {
        const auto first = p.position_begin(), count = p.position_count();
        const double x = a - std::log1p(uniform(rng) * std::expm1(a - b));
        const auto desired = std::polar(std::sqrt(x), 2 * std::numbers::pi * uniform(rng)) + signal;
        Complex matched{};
        for (int t = 0; t < symbols; ++t) {
            for (auto& z : std::span(raw[t]).first(count)) {
                const double imag = normal(rng);
                z = {normal(rng), imag};
            }
            matched += raw[t][tones[t].position[target] - first] * std::conj(phase[tones[t].phase_quarters]);
        }
        const auto root = std::sqrt(double(symbols));
        const auto correction = (desired - matched / root) / root;
        Complex check{};
        for (int t = 0; t < symbols; ++t) {
            const auto rotation = phase[tones[t].phase_quarters];
            auto& selected = raw[t][tones[t].position[target] - first];
            selected += correction * rotation;
            check += selected * std::conj(rotation);
            if (!other.empty())
                overlap.add(std::span(raw[t]).first(count), first, other[t], other[(t + 1) % symbols],
                            other_word, signal / root);
            // Match the receiver's FP32 upper-median normalization.
            std::array<float, 64> power;
            for (unsigned k = 0; k < count; ++k) power[k] = std::norm(Sample(raw[t][k]));
            auto mid = power.begin() + count / 2;
            std::nth_element(power.begin(), mid, power.begin() + count);
            const float scale = 1 / std::sqrt(std::max(*mid / std::numbers::ln2_v<float>, 1.e-24f));
            for (unsigned k = 0; k < count; ++k)
                rows[t * detail::projection_bins + bin(first + k)] = scale * Sample(raw[t][k]);
        }
        if (std::abs(check / root - desired) > 1.e-12) throw std::logic_error("Conditional amplitude mismatch");
    }

    double evidence(std::span<const Tone> tones, unsigned target) const {
        detail::CoherentOpeningTail tail;
        std::array<double, 64> others;
        for (int t = 0; t < symbols; ++t) {
            const auto* row = rows.data() + t * detail::projection_bins;
            const auto chosen = tones[t].position[target];
            unsigned n = 0;
            for (auto k = p.position_begin(); k < p.position_begin() + p.position_extent(); ++k)
                if (k != chosen) others[n++] = std::norm(Complex(row[bin(k)]));
            const auto keyed = Complex(row[bin(chosen)]) * std::conj(phase[tones[t].phase_quarters]);
            if (!tail.add(keyed, std::span(others).first(n), t + 1 == symbols))
                throw std::logic_error("Invalid tone");
        }
        return tail.negative_log_bound();
    }

    detail::CoherentPlacement placement(std::span<const Tone> tones, unsigned target, double cutoff) const {
        detail::CoherentPlacement result(cutoff, symbols);
        std::array<Sample, 64> row;
        std::array<double, 64> scratch;
        for (int t = 0; t < symbols; ++t) {
            for (std::size_t k = 0; k < p.position_count(); ++k)
                row[k] = rows[t * detail::projection_bins + bin(p.position_begin() + k)];
            if (!result.add(std::span(row).first(p.position_count()), tones[t].position[target] - p.position_begin(),
                            Sample(std::conj(phase[tones[t].phase_quarters])), scratch, t + 1 == symbols))
                throw std::logic_error("Invalid placement row");
        }
        return result;
    }
};

void estimate(std::string_view name, const LinkInputs& inputs, unsigned seed, Waveform expected,
              bool wanted, bool staggered) {
    const auto plan = plan_link(inputs, Profile{.address_mode = AddressMode::utc});
    const auto& p = plan.profile;
    const auto& search = plan.search;
    if (!plan.fits || p.waveform != expected || p.copies != 1 || p.cells_per_tone != 1 || p.hopping ||
        p.position_count() > 64 || p.position_stride() != 1 || !p.utc_exact_calendar() || !p.utc_uniform_calendar() ||
        p.nominal_shift_hz || search.drift_trial_hz_per_second || search.carrier_restart_bins || search.fine_phase_search)
        throw std::logic_error("Preset geometry changed");
    std::array<Schedule, 16> schedules;
    const auto key = datapump::Crypto::amateur();
    const auto opening = utc_opening_address(origin, p.utc_opening_period());
    for (unsigned i = 0; i < schedules.size(); ++i)
        schedules[i] = make_utc_opening_schedule(p, key, opening + i);
    Draw draw{p, std::mt19937_64(seed)};
    const auto cutoff = charge(p, search);
    if (wanted || staggered) {
        std::array<std::uint8_t, 64> a{}, b{};
        a.fill(0x5a);
        b.fill(0x93);
        const auto other_key = datapump::Crypto::from_independent_roots(a, b);
        std::array<Schedule, 16> other;
        for (unsigned i = 0; i < other.size(); ++i)
            other[i] = make_utc_opening_schedule(p, other_key, opening + i);
        // Matched, unfaded template. Count only correct, full-rung wins.
        // The receiver's separate energy fallback is deliberately excluded.
        const auto compare = [&](int offset, int excess_db) {
            const Overlap overlap(offset, std::pow(10., excess_db / 20.));
            draw.rng.seed(seed);
            draw.normal.reset();
            for (const auto db : {16., 18., 20.}) {
                unsigned before = 0, after = 0, checked = 0, previous = 0, retained = 0;
                for (unsigned i = 0; i < 512; ++i) {
                    const auto index = draw.rng() % schedules.size();
                    const auto& tones = schedules[index].tones;
                    const unsigned target = draw.rng() % words;
                    draw.generate(tones, target, 0., edges.back(), std::pow(10., db / 20.),
                                  excess_db ? std::span<const Tone>(other[index].tones) : std::span<const Tone>{},
                                  i, overlap);
                    const auto winner = detail::score_coherent(draw.rows, {0, 0, 0}, tones, cell_samples);
                    if (winner.word != target || winner.window != symbols || winner.score <= search.coherent_cutoff) continue;
                    ++before;
                    if (draw.evidence(tones, target) <= cutoff) continue;
                    ++after;
                    const auto placement = draw.placement(tones, target, cutoff);
                    const bool active = placement.requires_check(symbols);
                    checked += active;
                    previous += 8 * placement.strong_rows() < symbols || placement.log_evidence() > cutoff;
                    retained += !active || placement.log_evidence() > cutoff;
                }
                std::cout << name << " interferer_db=" << excess_db << " offset=" << offset << " en0_db=" << db
                          << " draws=512 before=" << before << " after_noise=" << after << " checked=" << checked
                          << " previous=" << previous << " retained=" << retained << '\n';
            }
        };
        if (staggered) {
            for (int offset : {cell_samples / 2, 5 * cell_samples / 8})
                for (int excess : {10, 13, 16, 20}) compare(offset, excess);
        } else {
            compare(0, 0);
            compare(0, 20);
        }
        return;
    }
    const auto rate = word_trials_per_day(p);
    std::cout << name << " seed=" << seed << " positions=" << p.position_count() << " trials/day=" << rate
              << " score_cutoff=" << search.coherent_cutoff << " log_charge=" << cutoff
              << "\nlow high draws before after\n";
    double before = 0, after = 0, lower = 0;
    for (unsigned i = 0; i < thousands.size(); ++i) {
        const int n = thousands[i] * 1000;
        const double a = edges[i], b = edges[i + 1];
        int old_hits = 0, new_hits = 0;
        for (int j = 0; j < n; ++j) {
            const auto& tones = schedules[draw.rng() % schedules.size()].tones;
            const unsigned target = draw.rng() % words;
            draw.generate(tones, target, a, b);
            const auto winner = detail::score_coherent(draw.rows, {0, 0, 0}, tones, cell_samples);
            if (winner.word != target || winner.window != symbols || winner.score <= search.coherent_cutoff) continue;
            ++old_hits;
            new_hits += draw.evidence(tones, target) > cutoff;
        }
        std::cout << a << ' ' << b << ' ' << n << ' ' << old_hits << ' ' << new_hits << std::endl;
        const double mass = std::exp(-a) - std::exp(-b);
        before += mass * old_hits / n;
        after += mass * new_hits / n;
        lower += mass * lower_probability(old_hits, n);
    }
    std::cout << "per word before=" << before << " after=" << after << "\nnominees/day before=" << rate * before
              << " after=" << rate * after << " before_lower95=" << rate * lower << std::endl;
}
} // namespace

int main(int argc, char** argv) {
    using namespace datapump::matrix;
    const bool wanted = argc == 2 && std::string_view(argv[1]) == "--wanted";
    const bool staggered = argc == 2 && std::string_view(argv[1]) == "--staggered";
    if (argc > 1 && !wanted && !staggered) return 2;
    std::cout << std::setprecision(12);
    LinkInputs acoustic;
    acoustic.transmit_dbm = 30;
    acoustic.path_loss_db = 4.21;
    acoustic.noise_dbm_hz = -73.5;
    acoustic.reserve_db = 60;
    acoustic.shift_oscillator = "crystal";
    acoustic.spread = "none";
    estimate("Acoustic", acoustic, 963251, Waveform::fast_62, wanted, staggered);

    LinkInputs eme;
    eme.transmit_dbm = 30 + 10 * std::log10(1500.);
    eme.path_loss_db = 186;
    eme.noise_dbm_hz = -178;
    eme.shift_hz = 5.8e9;
    eme.shift_oscillator = "gpsdo-xo";
    eme.spread = "eme-focused";
    eme.oscillator_environment = OscillatorEnvironment::verified_lock;
    estimate("EME", eme, 780372, Waveform::fast_31, wanted, staggered);
}
