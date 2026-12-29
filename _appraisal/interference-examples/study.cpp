// C++20. Run in a scratch directory with the archived FLAC as the only argument.
#include "hf_worst.hpp"
#include <numbers>
#include <random>

namespace study {
constexpr double alpha = 0.01, z99 = 2.326347874040841, z90 = 1.281551565544601;
constexpr int trials = 100000, phases = 256;
constexpr std::uint64_t seed = 710010136;
constexpr double tx_mw = 2, loss_db = 150;
static_assert(phases % paths == 0);

double known_phase(double energy) {
    return 0.5 * std::erfc(z99/std::sqrt(2.) - std::sqrt(energy));
}

// Independent check of the coherent detector. Conditional on J ~ Poisson(E),
// its power is Gamma(J+1,1), with integer-shape survival at -log(alpha).
double unknown_phase(double energy) {
    require(energy >= 0 && energy <= 32, "Outside series check range");
    double weight = std::exp(-energy), term = alpha, survival = alpha, result = 0;
    for (int j = 0; j < 128; ++j) {
        result += weight * survival;
        weight *= energy/(j+1);
        term *= -std::log(alpha)/(j+1);
        survival += term;
    }
    return result;
}

void timescales(double period, double rx, double psd) {
    double lo = 0, hi = 32;
    for (int i = 0; i < 50; ++i) {
        const double mid = (lo+hi)/2;
        if (unknown_phase(mid) < .9) lo = mid;
        else hi = mid;
    }
    std::cout << "unknown_phase_p90_E_N0 " << hi << '\n';
    for (bool avg : {false, true}) {
        const double e = linear(rx-psd)*(avg ? period : tau);
        // Known epoch, known noise, no search. Weak-signal normal approximation
        // for the radiometer. Its null SD in noise-energy units is sqrt(N*B*tau).
        const double cycles = bandwidth*tau*std::pow((z99+z90)/e, 2);
        std::cout << (avg ? "cycle" : "burst") << " power at " << psd
                  << " dBm/Hz, coherent_p90_s " << std::ceil(hi/e)*period
                  << " ideal_energy_p90_days_approx " << cycles*period/86400 << '\n';
    }
}

// For K orthogonal complex measurements in white CN(0,1) noise, rotate
// all deterministic signal energy into the first coordinate. The rest
// is central Gamma(K-1,1). Use common noise for paired power comparisons.
struct Draw {
    double real, remainder;
    double score(double energy) const {
        const double r = real + std::sqrt(energy);
        return r*r + remainder;
    }
};
struct Noise {
    std::mt19937_64 rng;
    std::normal_distribution<double> normal{0, std::sqrt(0.5)};
    Draw draw(int k) {
        const double x = normal(rng), y = normal(rng);
        const double tail = k == 1 ? 0. : std::gamma_distribution<double>(k-1.)(rng);
        return {x, y*y + tail};
    }
};

using Samples = std::array<Draw, cells>;
struct Trial {
    Draw coherent, per_burst;
    Samples energy;
    int phase;
};
Trial generate(Noise& noise, int n, int m) {
    Trial t{};
    t.coherent = noise.draw(1);
    t.per_burst = noise.draw(n);
    for (Draw& d : t.energy) d = noise.draw(m);
    t.phase = std::uniform_int_distribution<int>(0, phases-1)(noise.rng);
    return t;
}

// Fold one period into disjoint cells. Test the strongest against the
// rest. This is one maximum per observation, including the epoch search.
double fold(const Samples& samples, const Bank& fractions, double energy) {
    double largest = 0, sum = 0;
    for (int j = 0; j < cells; ++j) {
        double p = samples[j].score(energy*fractions[j]);
        largest = std::max(largest, p);
        sum += p;
    }
    return (cells-1)*largest/(sum-largest);
}
struct Scores { double coherent, per_burst, fold; };
Scores null_scores(const Trial& t) {
    return {t.coherent.score(0), t.per_burst.score(0), fold(t.energy, {}, 0)};
}
Scores calibrate(Noise& noise, int n, int m) {
    Vec individual, folded;
    for (int i = 0; i < trials; ++i) {
        const auto s = null_scores(generate(noise, n, m));
        individual.push_back(s.per_burst);
        folded.push_back(s.fold);
    }
    auto cutoff = [](Vec& v) {
        auto it = v.end()-int(alpha*trials);
        std::nth_element(v.begin(), it, v.end());
        return *it;
    };
    return {-std::log(alpha), cutoff(individual), cutoff(folded)};
}

// A rectangular burst of fixed in-band energy straddles at most two
// bins. Its position is unknown, uniform modulo one bin by symmetry.
// For extended observations tile the measured clock residuals. This
// deliberately assumes that the clock never drifts further from the fit.
using Epochs = std::array<Bank, phases>;
Epochs timing(const Geometry& g, int n, double slip) {
    Epochs fractions{};
    const double cell = g.period/cells;
    require(tau <= cell, "Pulse wider than a fold cell");
    for (int p = 0; p < phases; ++p) {
        auto& f = fractions[p];
        for (int k = 0; k < n; ++k) {
            const double start = (p+.5)/phases +
                (g.errors[k % g.errors.size()] + k*slip)/cell;
            const int bin = int(std::floor(start));
            const int j = (bin%cells + cells)%cells;
            const double in = std::min(1., (1-(start-bin))*cell/tau);
            f[j] += in/n;
            f[(j+1)%cells] += (1.-in)/n;
        }
        require(std::abs(std::accumulate(f.begin(), f.end(), 0.)-1) < 1e-10,
                "Fold lost signal energy");
    }
    return fractions;
}

double sinc(double x) {
    return x == 0 ? 1. : std::sin(std::numbers::pi*x)/(std::numbers::pi*x);
}
// Exact rectangular-gate loss for a constant frequency error. The
// wideband timing example is a separate idealized flat-spectrum model.
double frequency_gain(double period, int n, double hz) {
    std::complex<double> sum{};
    for (int k = 0; k < n; ++k)
        sum += std::polar(1., 2*std::numbers::pi*hz*k*period);
    return std::norm(sum*(sinc(tau*hz)/n));
}
double timing_gain(const Geometry& g, int n) {
    double sum = 0;
    for (int k = 0; k < n; ++k) sum += sinc(bandwidth*g.errors[k % g.errors.size()]);
    return (sum/n)*(sum/n);
}

struct Scenario {
    double psd;
    bool average;
    double admitted;
    double energy;
    int coherent = 0, power = 0, mistimed = 0, offset = 0, folded = 0, slipped = 0;
    int hf_coherent = 0, hf_power = 0, hf_segments = 0, hf_folded = 0, hf_oracle = 0;
    int off_segments = 0;
};

void summarize(std::ostream& out, const Ensemble& ensemble, int index) {
    double energy = 0, tail = 0, fresh = 0, coherent = 0, powers = 0, segments = 0;
    Vec values;
    for (const auto& history : ensemble) {
        const auto& h = history[index];
        values.push_back(h.total);
        energy += h.total;
        tail += h.tail;
        fresh += std::accumulate(h.folded.begin(), h.folded.end(), 0.);
        coherent += h.coherent;
        powers += h.powers;
        segments += h.segments;
    }
    const auto [lo, hi] = std::minmax_element(values.begin(), values.end());
    require(std::abs(energy/paths-1) < .05 && std::abs(fresh/paths-1) < .05
            && std::abs(tail/paths-.035) < .005, "Unexpected HF Worst gain or echo tail");
    out << durations[index] << '\t' << energy/paths << '\t' << *lo << '\t' << *hi
        << '\t' << tail/paths << '\t' << fresh/paths << '\t' << coherent/paths
        << '\t' << powers/paths << '\t' << segments/paths;
}

void run(const Geometry& g) {
    std::ofstream table("sensitivity.tsv"), checks("controls.tsv");
    std::ofstream hf("hf-worst.tsv"), gains("channel.tsv");
    hf << "seconds\tcycles\tnoise_dBm_Hz\tpower_basis\tfraction\tcoherent\tburst_powers"
          "\tsegments\tfold_15\tchannel_known\toff_segments\n" << std::fixed << std::setprecision(7);
    gains << "seconds\tmean_gain\tmin_gain\tmax_gain\tmean_tail\tfresh_gain\tcoherent_gain"
             "\tburst_gain\tsegment_gain\tsegment_cut\tsegment_pfa\tstrong_fold_pd\n"
          << std::setprecision(10);
    table << "seconds\tcycles\tnoise_dBm_Hz\tpower_basis\tfraction\ttotal_E_N0"
             "\tknown_phase_bound\tcoherent\tburst_powers\tclock_error\tresidual_10mHz"
             "\tfold_15\tfold_15_slip_1ms\n" << std::fixed << std::setprecision(7);
    checks << "seconds\tcycles\tcomplex_per_cell\tcoherent_cut\tburst_cut\tfold_cut"
              "\tcoherent_pfa\tburst_pfa\tfold_pfa\tclock_gain\t10mHz_gain"
              "\tstrong_fold_pd\tstrong_slip_pd\n"
           << std::setprecision(10);
    require(std::abs(known_phase(0)-alpha) < 1e-12 &&
            std::abs(known_phase(std::pow(z99+z90,2)/2)-.9) < 1e-12,
            "Known-phase bound normalization");
    const double rx = db(tx_mw)-loss_db;
    std::cout << std::setprecision(6) << "received_dBm " << rx
              << " duty " << tau/g.period << " p90_required_E_N0 " << std::pow(z99+z90,2)/2 << '\n';
    timescales(g.period, rx, -132.);
    const auto ensemble = channel(g);
    for (int index = 0; index < int(durations.size()); ++index) {
        const int seconds = durations[index];
        const int n = int(seconds/g.period);
        const int m = int(std::lround(bandwidth*g.period*n/cells));
        const auto physical = timing(g, n, 0.), slipping = timing(g, n, .001);
        const double clock_gain = timing_gain(g, n), freq_gain = frequency_gain(g.period, n, .010);
        require(std::abs(frequency_gain(g.period, n, 0)-1) < 1e-12 &&
                clock_gain <= 1 && freq_gain <= 1, "Coherent gain outside bounds");
        Noise cal{std::mt19937_64(seed+seconds)}, null{std::mt19937_64(seed+seconds+1)},
              signal{std::mt19937_64(seed+seconds+2)};
        const auto cut = calibrate(cal, n, m);
        Noise blocks{std::mt19937_64(seed+seconds+3)};
        Vec scores(trials);
        for (auto& v : scores) v = blocks.draw(n*modes).score(0);
        auto q = scores.end()-int(alpha*trials);
        std::nth_element(scores.begin(), q, scores.end());
        const double segment_cut = *q;
        int segment_fa = 0, hf_strong = 0;
        std::vector<Scenario> cases;
        for (double psd : {-140., -134.5, -132., -129.2}) {
            for (bool avg : {false, true}) {
                for (double admitted : {1., .01}) {
                    if (admitted < 1 && psd != -132.) continue;
                    cases.push_back({psd, avg, admitted, linear(rx-psd)*n*(avg ? g.period : tau)*admitted});
                }
            }
        }
        int cfa = 0, pfa = 0, efa = 0, strong = 0, shifted = 0;
        const double control_energy = 16*std::sqrt(double(m));
        for (int i = 0; i < trials; ++i) {
            const auto s = null_scores(generate(null, n, m));
            cfa += s.coherent > cut.coherent;
            pfa += s.per_burst > cut.per_burst;
            efa += s.fold > cut.fold;
            const auto t = generate(signal, n, m);
            const Gains& h = ensemble[t.phase*paths/phases][index];
            segment_fa += blocks.draw(n*modes).score(0) > segment_cut;
            const auto segment = blocks.draw(n*modes);
            hf_strong += fold(t.energy, h.folded, control_energy) > cut.fold;
            strong += fold(t.energy, physical[t.phase], control_energy) > cut.fold;
            shifted += fold(t.energy, slipping[t.phase], control_energy) > cut.fold;
            for (auto& row : cases) {
                const double e = row.energy;
                row.coherent += t.coherent.score(e) > cut.coherent;
                row.power += t.per_burst.score(e) > cut.per_burst;
                row.mistimed += t.coherent.score(e*clock_gain) > cut.coherent;
                row.offset += t.coherent.score(e*freq_gain) > cut.coherent;
                row.folded += fold(t.energy, physical[t.phase], e) > cut.fold;
                row.slipped += fold(t.energy, slipping[t.phase], e) > cut.fold;
                row.hf_coherent += t.coherent.score(e*h.coherent) > cut.coherent;
                row.hf_power += t.per_burst.score(e*h.powers) > cut.per_burst;
                row.hf_segments += segment.score(e*h.segments) > segment_cut;
                row.hf_folded += fold(t.energy, h.folded, e) > cut.fold;
                row.hf_oracle += t.coherent.score(e*h.total) > cut.coherent;
                row.off_segments += segment.score(e) > segment_cut;
            }
        }
        auto prob = [](int hits) { return double(hits)/trials; };
        for (int fa : {cfa, pfa, efa, segment_fa})
            require(std::abs(prob(fa)-alpha) < .0025, "Noise-only calibration failed");
        require(prob(strong) > .99 && prob(hf_strong) > .99, "Strong folded signal missed");
        summarize(gains, ensemble, index);
        gains << '\t' << segment_cut << '\t' << prob(segment_fa) << '\t' << prob(hf_strong) << '\n';
        checks << seconds << '\t' << n << '\t' << m << '\t' << cut.coherent << '\t'
               << cut.per_burst << '\t' << cut.fold << '\t' << prob(cfa) << '\t' << prob(pfa)
               << '\t' << prob(efa) << '\t' << clock_gain << '\t' << freq_gain
               << '\t' << prob(strong) << '\t' << prob(shifted) << '\n';
        for (const auto& row : cases) {
            if (row.energy <= 32)
                require(std::abs(unknown_phase(row.energy)-prob(row.coherent)) < .007,
                        "Coherent simulation disagrees with exact probability");
            table << seconds << '\t' << n << '\t' << row.psd << '\t'
                  << (row.average ? "cycle" : "burst") << '\t' << row.admitted << '\t'
                  << row.energy << '\t' << known_phase(row.energy) << '\t' << prob(row.coherent)
                  << '\t' << prob(row.power) << '\t' << prob(row.mistimed) << '\t' << prob(row.offset)
                  << '\t' << prob(row.folded) << '\t' << prob(row.slipped) << '\n';
            hf << seconds << '\t' << n << '\t' << row.psd << '\t'
               << (row.average ? "cycle" : "burst") << '\t' << row.admitted << '\t'
               << prob(row.hf_coherent) << '\t' << prob(row.hf_power) << '\t' << prob(row.hf_segments)
               << '\t' << prob(row.hf_folded) << '\t' << prob(row.hf_oracle) << '\t'
               << prob(row.off_segments) << '\n';
        }
    }
    table.close();
    checks.close();
    hf.close();
    gains.close();
    require(table.good() && checks.good() && hf.good() && gains.good(), "Could not save simulation outputs");
}
} // namespace study

int main(int argc, char** argv) try {
    study::require(argc == 2, "Usage: study recording.flac");
    study::run(study::measure(argv[1]));
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
