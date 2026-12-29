// Sample the in-tree diffuse channel on a discrete 15 kHz complex baseband.
// Noise is added in the corresponding orthonormal detector coordinates.
#pragma once
#include "measure.hpp"
#include "channel_random_process.hpp"
#include "datapump/tuning.hpp"
#include <future>
#include <random>

namespace study {
constexpr int cells = 15, paths = 64, chips = bandwidth/10, block = bandwidth/50;
constexpr int modes = 2*(chips/block)+1; // direct and echo in five blocks, then echo only
constexpr std::array<int,3> durations{120, 600, 3600};
using Bank = std::array<double, cells>;
using Complex = std::complex<double>;
using Pulse = std::array<Complex, chips>;

Pulse burst(std::mt19937_64& rng) {
    constexpr Complex alphabet[] = {{1,0}, {0,1}, {-1,0}, {0,-1}};
    Pulse p;
    for (auto& x : p) x = alphabet[rng() & 3];
    return p;
}

// Least-squares projection onto the direct and delayed copies in one
// disjoint block. Orthogonalize the echo so that noise is counted once.
struct Projections {
    Complex a{}, b{}, cross{};
    double direct = 0, echo = 0;
    void add(Complex x, Complex y, Complex received) {
        a += std::conj(x)*received;
        b += std::conj(y)*received;
        cross += std::conj(x)*y;
        direct += std::norm(x);
        echo += std::norm(y);
    }
    double energy() const {
        if (direct == 0) return std::norm(b)/echo;
        const double residual = echo - std::norm(cross)/direct;
        require(residual > 0, "Dependent path templates");
        return std::norm(a)/direct + std::norm(b-std::conj(cross)*a/direct)/residual;
    }
};

struct Gains {
    double total, tail, coherent, powers, segments;
    Bank folded;
};
using History = std::array<Gains, durations.size()>;
using Ensemble = std::array<History, paths>;

History propagate(const Geometry& g, int realization, bool off) {
    using datapump::channel_model::detail::FixedGaussianRay;
    const auto hf = datapump::tuning::parse_spread_preset("hf-worst");
    const int delay = int(std::lround(hf.delay_ms*bandwidth/1000.));
    require(hf.delay_ms == 7 && hf.doppler_hz == 30 && delay == 105, "Changed HF Worst preset");
    const std::uint64_t id = 710000 + realization;
    // Same tap seed domains and mean powers as src/matrix/simulation.cpp.
    FixedGaussianRay direct(hf.doppler_hz, id ^ 0x4d41545249584431ULL);
    FixedGaussianRay echo(hf.doppler_hz, id ^ 0x4d41545249584432ULL);
    std::mt19937_64 source(10136000), random(808000 + realization);
    const Pulse reference = burst(source);
    History steps{};
    Bank bank{};
    Complex sum{};
    double total = 0, tail = 0, powers = 0, segments = 0;
    std::size_t step = 0;
    const double cell = g.period/cells;
    const double phase = (realization+.5)/paths;
    for (int k = 0; step < durations.size(); ++k) {
        const double residual = g.errors[k % g.errors.size()];
        const double start = .5 + k*g.period + residual;
        const Pulse fresh = burst(random);
        Complex matched{};
        for (int begin = 0; begin < chips+delay; begin += block) {
            Projections proj;
            for (int i = begin; i < std::min(begin+block, chips+delay); ++i) {
                // Absolute time advances through silent gaps without resetting
                // either random field. Render the entire delayed tail.
                const double t = double(i)/bandwidth;
                const Complex h0 = off ? 1. : direct.value(start+t)*std::sqrt(.5);
                const Complex h1 = off ? 0. : echo.value(start+t)*std::sqrt(.5);
                const Complex x = i < chips ? reference[i] : 0.;
                const Complex y = i >= delay ? reference[i-delay] : 0.;
                const Complex r = h0*x + h1*y;
                proj.add(x, y, r);
                total += std::norm(r);
                if (i >= chips) tail += std::norm(r);

                // The envelope-only detector sees new chips every time.
                const Complex v = h0*(i < chips ? fresh[i] : 0.)
                                + h1*(i >= delay ? fresh[i-delay] : 0.);
                const int j = int(std::floor(phase+(residual+t)/cell));
                bank[(j+cells)%cells] += std::norm(v);
            }
            matched += proj.a;
            segments += proj.energy();
        }
        sum += matched;
        powers += std::norm(matched)/chips;
        if (k+1 == int(durations[step]/g.period)) {
            const double length = double(k+1)*chips;
            auto& out = steps[step++];
            out = {total/length, tail/length, std::norm(sum/length), powers/length, segments/length, bank};
            for (double& v : out.folded) v /= length;
            require(out.coherent <= out.powers+1e-9 && out.powers <= out.segments+1e-9
                    && out.segments <= out.total+1e-9, "Projection gains inconsistent");
            if (off) require(std::abs(out.coherent-1) < 1e-10 && out.tail == 0 &&
                    std::abs(std::accumulate(out.folded.begin(), out.folded.end(), 0.)-1) < 1e-10,
                    "Spread off did not preserve the input");
        }
    }
    return steps;
}

Ensemble channel(const Geometry& g) {
    propagate(g, 0, true);
    Ensemble histories{};
    std::array<std::future<void>,4> jobs;
    for (int j = 0; j < int(jobs.size()); ++j)
        jobs[j] = std::async(std::launch::async, [&,j] {
            for (int i = j; i < paths; i += jobs.size()) histories[i] = propagate(g, i, false);
        });
    for (auto& job : jobs) job.get();
    return histories;
}
} // namespace study
