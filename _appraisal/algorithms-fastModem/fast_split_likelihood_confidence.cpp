// Finite-family, one-look component calculation for a six-second held
// constellation projection. This is a scientific discriminator, not an
// operating receiver or a calibration of the acoustic front end.
#include "datapump/fast/modem.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using C = std::complex<double>;
constexpr std::size_t sample_rate = 48'000;
constexpr double symbol_rate = 62.5;
constexpr std::size_t samples_per_symbol = 768;
constexpr std::size_t prefix_symbols = 256;
constexpr std::size_t held_symbols = 375; // exactly six seconds at 62.5 baud
constexpr double innovation_variance = 0.25; // E|complex Gaussian|^2
constexpr double log_threshold = 2.9957322735539909934; // log(20), one 5% look

struct Candidate { double gain; double phase; };
struct Score {
    double log_e = 0.;
    double prefix_variance = 0.;
    double log_g = 0.;
    double log_b = 0.;
    std::size_t projections = 0;
};

const std::vector<C>& qam4() {
    static const auto points = datapump::fast::square_qam_constellation(4);
    return points;
}

std::vector<C> gaussian_noise(std::size_t count, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::normal_distribution<double> normal(0., std::sqrt(innovation_variance / 2.));
    std::vector<C> out(count);
    for (auto& x : out) x = {normal(rng), normal(rng)};
    return out;
}

std::vector<C> with_symbols(const std::vector<unsigned>& labels, double amplitude,
                           std::uint64_t seed, bool conjugate = false) {
    auto noise = gaussian_noise(labels.size(), seed);
    for (std::size_t i = 0; i < labels.size(); ++i) {
        auto point = qam4().at(labels[i]);
        if (conjugate) point = std::conj(point);
        noise[i] += amplitude * point;
    }
    return noise;
}

std::vector<unsigned> labels(std::string_view pattern) {
    std::vector<unsigned> out(held_symbols);
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (pattern == "constant") out[i] = 0;
        else if (pattern == "same") out[i] = static_cast<unsigned>((i * 3 + 1) % 4);
        else if (pattern == "foreign") out[i] = static_cast<unsigned>((i * 3 + 2) % 4);
        else if (pattern == "weak") out[i] = static_cast<unsigned>((i * 3 + 1) % 4);
        else throw std::runtime_error("unknown predeclared label pattern");
    }
    return out;
}

// Candidate means share the same observed held coordinates. For each complete
// candidate, maximizing each observation over every legal QAM label makes a
// product upper bound on the density of every arbitrary label sequence.
// Taking the greatest such product over this finite covered gain/phase set
// gives the required B >= p_theta for every represented theta.
Score score(const std::vector<C>& prefix, const std::vector<C>& held,
            const std::vector<Candidate>& candidates, bool complete_support) {
    if (!complete_support || candidates.empty() || prefix.empty() || held.empty())
        return {};
    double energy = 0.;
    for (const auto x : prefix) energy += std::norm(x);
    const double sigma2 = energy / static_cast<double>(prefix.size());
    if (!(sigma2 > 0.) || !std::isfinite(sigma2)) return {};

    // g is a proper complex Gaussian predictive density frozen using only the
    // independent prefix. Its variance need not equal innovation_variance.
    double log_g = 0.;
    for (const auto x : held)
        log_g += -std::log(std::numbers::pi * sigma2) - std::norm(x) / sigma2;

    double log_b = -std::numeric_limits<double>::infinity();
    for (const auto candidate : candidates) {
        if (!(candidate.gain > 0.) || !std::isfinite(candidate.gain) ||
            !std::isfinite(candidate.phase)) return {};
        const C rotation = std::polar(candidate.gain, candidate.phase);
        double candidate_log = 0.;
        for (const auto x : held) {
            double best = -std::numeric_limits<double>::infinity();
            for (const auto point : qam4()) {
                const double residual = std::norm(x - rotation * point);
                best = std::max(best, -std::log(std::numbers::pi * innovation_variance)
                    - residual / innovation_variance);
            }
            candidate_log += best;
        }
        log_b = std::max(log_b, candidate_log);
    }
    return {log_g - log_b, sigma2, log_g, log_b, held.size()};
}

const std::vector<Candidate>& candidates() {
    // Declared finite set; every positive-gain physical control below uses
    // exactly one of these gains. The weak gain is fixed analytically before
    // seeing held data. Phase candidates share raw projections. Timing has one
    // declared center-sample hypothesis; no timing acquisition is inferred.
    static const std::vector<Candidate> values = [] {
        std::vector<Candidate> out;
        const double weak_gain = std::sqrt(log_threshold * innovation_variance /
            static_cast<double>(held_symbols));
        for (double gain : {weak_gain, 0.75, 1., 1.25})
            for (double phase : {0., std::numbers::pi / 8., std::numbers::pi / 4.,
                                 3. * std::numbers::pi / 8., std::numbers::pi / 2.,
                                 5. * std::numbers::pi / 8., 3. * std::numbers::pi / 4.,
                                 7. * std::numbers::pi / 8.})
                out.push_back({gain, phase});
        return out;
    }();
    return values;
}

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

double ideal_marker_pass(double gain_over_sigma) {
    // Short moving OFDM checks at least two of three banks, with 16
    // whole-symbol errors allowed in each bank of 128 4-QAM decisions.
    // Assume known timing/gain and independent circular Gaussian residuals.
    const auto bit_error=.5*std::erfc(gain_over_sigma/std::numbers::sqrt2);
    const auto symbol_error=bit_error*(2.-bit_error);
    auto term=std::pow(1.-symbol_error,128);
    auto bank=term;
    for(unsigned i=1;i<=16;++i) {
        term*=double(129-i)/i*symbol_error/(1.-symbol_error);
        bank+=term;
    }
    return bank*bank*(3.-2.*bank);
}

void report(std::string_view name, const Score& s, bool pending = false,
            std::size_t candidate_count = candidates().size()) {
    std::cout << "case=" << name << " decision="
              << (pending ? "pending" : s.log_e >= log_threshold ? "signal-rejected" : "pending")
              << " log_e=" << s.log_e << " threshold_log20=" << log_threshold
              << " prefix_sigma2=" << s.prefix_variance << " prefix_n=" << prefix_symbols
              << " held_n=" << s.projections << " held_seconds="
              << static_cast<double>(s.projections) / symbol_rate
              << " support_samples=" << s.projections * samples_per_symbol
              << " timing_candidates=1_center_sample"
              << " gain_phase_candidates=" << candidate_count << '\n';
}

} // namespace

int main() try {
    require(sample_rate / symbol_rate == samples_per_symbol,
        "support geometry is not integral at 48 kHz");
    require(static_cast<double>(held_symbols) / symbol_rate == 6.,
        "held interval is not exactly six seconds");
    require(qam4().size() == 4, "canonical native QAM helper did not return 4-QAM");
    for (const auto point : qam4())
        require(std::abs(std::norm(point) - 1.) < 1e-12,
            "canonical 4-QAM point does not have unit energy");

    const auto prefix = gaussian_noise(prefix_symbols, 0x51A6EEDULL);
    const auto ambient = gaussian_noise(held_symbols, 0xA11B1EULL);
    const auto ambient_result = score(prefix, ambient, candidates(), true);
    report("independent_ambient_CN", ambient_result);
    require(ambient_result.projections == held_symbols,
        "ambient control failed to preserve the full six-second support");

    const auto same = with_symbols(labels("same"), 1., 0x101ULL);
    const auto foreign = with_symbols(labels("foreign"), 1., 0x102ULL);
    const auto constant = with_symbols(labels("constant"), 1., 0x103ULL);
    const auto reflected = with_symbols(labels("same"), 1., 0x104ULL, true);
    for (const auto point : qam4())
        require(std::abs(std::norm(point) - 1.) < 1e-12,
            "same-power lockable controls do not have equal QAM symbol energy");
    for (const auto& [name, held] : std::array<std::pair<const char*, const std::vector<C>*>, 4>{{
            {"known_same_labels", &same}, {"unknown_foreign_labels", &foreign},
            {"constant_legal_label", &constant}, {"conjugated_reflection_legal_labels", &reflected}}}) {
        const auto result = score(prefix, *held, candidates(), true);
        report(name, result);
        require(result.log_e < log_threshold,
            "a covered synthetic symbol stream was incorrectly rejected");
    }

    // A physically weak but legal stream, selected analytically so the
    // single-known-label Gaussian noncentrality N*A^2/sigma^2 is log(20).
    // The larger unknown-label envelope may change its actual score; that gap
    // is part of the result, and no after-look amplitude tuning is done.
    const double weak_amplitude = std::sqrt(log_threshold * innovation_variance /
        static_cast<double>(held_symbols));
    const auto weak = with_symbols(labels("weak"), weak_amplitude, 0x1030ULL);
    const auto weak_result = score(prefix, weak, candidates(), true);
    report("weak_legal_nominal_ncp_log20", weak_result);
    require(weak_result.projections == held_symbols,
        "weak legal signal did not preserve its declared support");

    // With a perfectly known background variance sigma^2, the mean
    // log ratio for one gain A and phase is (A^2-2*A*sqrt(2/pi)*sigma)/sigma^2.
    // Use the existing finite gains at or above 2*sigma as a separate
    // observability-limited class. It explicitly excludes the weak signal.
    const auto strong_floor = 2.*std::sqrt(innovation_variance);
    auto strong_candidates = candidates();
    std::erase_if(strong_candidates, [=](const Candidate& c) {return c.gain < strong_floor;});
    const auto strong_ambient = score(prefix, ambient, strong_candidates, true);
    const auto strong_constant = score(prefix, constant, strong_candidates, true);
    report("ambient_against_high_gain_only", strong_ambient, false, strong_candidates.size());
    report("constant_high_gain_legal_label", strong_constant, false, strong_candidates.size());
    require(strong_ambient.log_e >= log_threshold && strong_constant.log_e < log_threshold,
        "the restricted high-observability class did not separate the fixed controls");

    // Translate the actual held-marker rule into an ideal known-synchrony
    // reference. This covers the marker decision stage alone. It supplies
    // neither a floor for real acquisition nor a sufficient lock criterion.
    double marker_low=1.,marker_high=2.;
    for(unsigned i=0;i<40;++i) {
        const auto middle=(marker_low+marker_high)*.5;
        if(ideal_marker_pass(middle)>=.9)marker_high=middle;
        else marker_low=middle;
    }
    const auto marker_gain=marker_high*std::sqrt(innovation_variance);
    auto marker_candidates=strong_candidates;
    for(auto candidate:candidates()) {
        if(candidate.gain!=strong_floor)continue;
        candidate.gain=marker_gain;
        marker_candidates.push_back(candidate);
    }
    std::cout<<"ideal_held_marker_pass="<<ideal_marker_pass(marker_high)
        <<" gain_over_sigma="<<marker_high<<'\n';
    report("ambient_against_ideal_marker_reference",score(prefix,ambient,marker_candidates,true),
        false,marker_candidates.size());
    const auto marker_legal=with_symbols(labels("foreign"),marker_gain,0x1040ULL);
    const auto marker_legal_result=score(prefix,marker_legal,marker_candidates,true);
    report("legal_labels_at_ideal_marker_reference",marker_legal_result,false,marker_candidates.size());
    require(marker_legal_result.log_e < log_threshold,
        "the ideal held-marker strength control was incorrectly rejected");

    // Coverage is checked before likelihood evaluation. These controls model
    // dropped held support, an unobservable zero-gain channel, and an omitted
    // reflected/ISI hypothesis. They must stay pending rather than being
    // relabelled as evidence of absence.
    const auto missing_support = score(prefix,
        std::vector<C>(same.begin(), same.end() - 1), candidates(), false);
    const auto unobservable_gain = score(prefix, same, {{0., 0.}}, true);
    const auto uncovered_channel = score(prefix, reflected, {}, true);
    for (const auto& [name, result] : std::array<std::pair<const char*, Score>, 3>{{
            {"missing_support", missing_support}, {"unobservable_gain", unobservable_gain},
            {"uncovered_channel_family", uncovered_channel}}}) {
        report(name, result, true);
        require(result.projections == 0 && result.log_e == 0.,
            "incomplete or unobservable case produced a decision statistic");
    }

    std::cout << "scope=synthetic independent complex matched projections; 48kHz raw-support ledger; "
        << "62.5 baud; disjoint 256-symbol training prefix and 375-symbol six-second hold; "
        << "canonical native 4-QAM; fixed CN innovation variance; one center-sample timing "
        << "candidate and 32 admitted positive gain/phase candidates; arbitrary legal per-symbol labels; no colored-noise, ISI, "
        << "Doppler, audio, or physical loopback qualification; one predeclared look only\n";
    std::cout << "interpretation=log(g/B)>=log(20) rejects every covered signal model with "
        << "one-look Markov error bound <=0.05; it does not establish the bound for omitted "
        << "waveforms, gains, timing, or correlated projections\n";
    std::cout << "finding=" << (ambient_result.log_e >= log_threshold
        ? "prescribed-envelope ambient control clears"
        : "unrestricted-envelope ambient control stays pending: per-observation symbol supremum explains noise")
        << "\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "six-second split-likelihood appraisal failed: " << e.what() << '\n';
    return 1;
}
