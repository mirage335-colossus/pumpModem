#include "datapump/matrix/link_plan.hpp"

#include "datapump/crypto.hpp"
#include "datapump/matrix/modem.hpp"
#include "matrix/tone_observation.hpp"
#include "matrix/tone_transition.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace datapump::matrix;

struct Energy {
    double total = 0., comb = 0., local = 0.;
};

// Known onset, carrier and public lattice. No schedules or selected tones.
// Each basis repeats after 128 samples. Fold whole periods before projecting
// onto just the 32 admissible frequencies, excluding other symbol harmonics.
Energy measure(const Profile& p, std::span<const Sample> iq) {
    using Complex = std::complex<double>;
    const auto period = p.spacing_interval_samples();
    const auto tone = p.tone_samples();
    const auto skip = period / 2;
    if (period != 128 || tone <= period || tone % period || iq.size() % tone || p.position_count() != 32 ||
        p.position_hz(p.position_begin()) != -1000. || p.tone_spacing_hz() != 62.5 ||
        skip < std::max(detail::transition_support(p), detail::train_edge_samples(p, p.iq_rate())))
        throw std::runtime_error("Matrix observer IQ fixture lost its orthogonal flat apertures");

    std::vector<Complex> basis(period * p.position_count()), folded(period);
    for (std::size_t k = 0; k < p.position_count(); ++k) {
        const auto hz = p.position_hz(p.position_begin() + k * p.position_stride());
        for (unsigned j = 0; j < period; ++j)
            basis[k * period + j] = std::polar(1., -2. * std::numbers::pi * hz * j / p.iq_rate_hz());
    }
    const auto project = [&](std::span<const Sample> window) {
        std::ranges::fill(folded, Complex{});
        for (std::size_t i = 0; i < window.size(); ++i) folded[i % period] += Complex(window[i]);
        double sum = 0.;
        for (std::size_t k = 0; k < p.position_count(); ++k) {
            Complex bin{};
            for (unsigned j = 0; j < period; ++j) bin += folded[j] * basis[k * period + j];
            sum += std::norm(bin);
        }
        return sum / window.size(); // Unit-norm projections.
    };
    Energy result;
    for (const auto z : iq) result.total += std::norm(Complex(z));
    result.comb = project(iq);
    for (std::size_t at = 0; at < iq.size(); at += tone)
        result.local += project(iq.subspan(at + skip, tone - 2 * skip));
    return result;
}

// One preselected endpoint per detector. For unit complex white noise and
// n orthonormal projections, Gamma(n,1) has upper tail <= exp(-x) here.
// Under H1, rotational invariance puts all projected signal energy E in
// one coordinate in distribution. The other n-1 noise powers remain gamma.
// Only this simulation uses E. The decision is always total bank power.
void check_power(std::string_view label, unsigned n, double keyed, std::optional<double> common = {},
                 unsigned cells = 1) {
    const bool local = label != "comb";
    constexpr unsigned trials = 16384;
    const double x = std::log(cells / .01), threshold = n + std::sqrt(2. * n * x) + x;
    std::mt19937 rng(local ? 471107u : 471108u);
    std::gamma_distribution<double> rest(n - 1., 1.);
    std::gamma_distribution<double> empty(n, 1.);
    std::normal_distribution<double> component(0., std::sqrt(.5));
    unsigned alarms = 0, hits = 0, control = 0;
    for (unsigned i = 0; i < trials; ++i) {
        const double u = component(rng), v = component(rng), background = rest(rng) + v * v;
        const auto detect = [&](double amplitude) {
            return background + (u + amplitude) * (u + amplitude) > threshold;
        };
        // Test a whole independent noise bank. Under H1 count only
        // detections at the correct alignment, even if another fires.
        bool alarm = detect(0.);
        for (unsigned c = 1; c < cells; ++c) alarm |= empty(rng) > threshold;
        alarms += alarm;
        hits += detect(std::sqrt(keyed));
        if (common) control += detect(std::sqrt(*common));
    }
    std::cout << "observer " << label << " bins=" << n << " threshold=" << threshold
              << " trials=" << trials << " alarms=" << alarms << " keyed_hits=" << hits;
    if (common) std::cout << " common_hits=" << control;
    std::cout << '\n';
    const bool unexpected = local ? hits < .90 * trials || (common && control < .90 * trials)
                                  : hits >= .025 * trials || control < .10 * trials;
    if (alarms >= .01 * trials || unexpected)
        throw std::runtime_error("Unexpected Matrix public-grid detector power in complex AWGN");
}

// VHF Auto can open in the very last slot of a shared RF dwell. Check
// the actual public calendar at every opening and integrate the true-bin
// covariance across that retune. Different delayed-path phases must not
// create extra independent fades in the analytical bound.
void check_diffuse_hops() {
    const auto plan = plan_link({.transmit_dbm=10. * std::log10(4.e4), .path_loss_db=200., .noise_dbm_hz=-174.,
        .shift_hz=144.e6, .shift_oscillator="ic-7100", .spread="hf-best", .fhss={.mode=FhssMode::fcc}},
        Profile{.address_mode=AddressMode::utc});
    const auto& p = plan.profile;
    const auto q = estimate_data_observer(plan);
    if (!q || q->method != ObserverMethod::tone_grid || !p.packed() || p.tones_per_hop() != 1 ||
        plan.doppler_hz != .1 || plan.delay_ms != .5 || p.tone_samples() != 512)
        throw std::runtime_error("Expected the diffuse packed VHF observer fixture");
    std::uint64_t first = 0;
    double worst = 0.;
    for (std::size_t i = 0; i < p.groups_per_dwell(); ++i) {
        const auto ordinal = i * p.address_step();
        if (p.dwell_layout().phase(ordinal) + 1 == p.groups_per_dwell()) first = ordinal;
        constexpr unsigned last = 541 - 1;
        const auto words = last / p.tone_count();
        const auto sample = p.word_offset(ordinal, words) +
            p.tone_offset(last % p.tone_count(), ordinal + words * p.address_step()) + p.tone_samples();
        worst = std::max(worst, sample / p.iq_rate_hz());
    }
    if (std::abs(worst - q->time_ratio * plan.word_seconds) > 1.e-9 ||
        p.tone_offset(0, first) || p.tone_offset(1, first) <= p.tone_samples())
        throw std::runtime_error("Observer missed a packed opening or charged a fictitious retune");

    constexpr std::array frequencies{-1000., 187.5, 937.5, -125.};
    constexpr double delay = .0005, width = .1, pi = std::numbers::pi;
    constexpr unsigned points = 96;
    const auto length = [](unsigned i) { return .064 - (i ? .003 : .020) - delay - .003; };
    const auto at = [&](unsigned i, unsigned j) {
        return p.tone_offset(i, first) / 8000. + .064 - .003 - length(i) * (j + .5) / points;
    };
    double trace = 0., second = 0., exposure = 0.;
    for (unsigned i = 0; i < frequencies.size(); ++i) {
        exposure += length(i);
        for (unsigned j = 0; j < frequencies.size(); ++j) {
            double covariance = 0.;
            for (unsigned a = 0; a < points; ++a)
                for (unsigned b = 0; b < points; ++b) {
                    const double lag = pi * width * (at(i, a) - at(j, b));
                    covariance += std::exp(-.5 * lag * lag);
                }
            covariance *= std::sqrt(length(i) * length(j)) / (points * points);
            const auto rays = .5 * (1. + std::polar(1., 2. * pi * delay * (frequencies[i] - frequencies[j])));
            second += std::norm(covariance * rays);
            if (i == j) trace += covariance;
        }
    }
    const auto mean = [](double z) {
        return (std::sqrt(pi) * std::erf(z) * z + std::expm1(-z * z)) / (z * z);
    };
    const double credited = 4 * (.064 - .006 - delay) - (.020 - .003);
    if (std::abs(exposure - credited) > 1.e-12 ||
        trace < credited * mean(pi * width * length(1) / std::numbers::sqrt2) ||
        second > exposure * exposure * mean(pi * width * exposure))
        throw std::runtime_error("Diffuse grid covariance exceeded its exposure or fade allowance");
}

// Independent signal-space check at the actual quoted endpoint. Clipping
// 24 samples at each join leaves fractional periods. Explicitly orthonormalize
// the public basis, including the shorter first aperture, before summing.
void check_grid_bound(const Profile& p, std::span<const Sample> iq) {
    using Complex = std::complex<double>;
    const auto samples = p.tone_samples();
    const double tone = samples / 8000.;
    constexpr double en0 = 1.6;
    const double variance = samples / en0;
    const LinkPlan plan{.profile=p, .fits=true, .cn0_db_hz=10. * std::log10(en0 / tone),
                        .word_seconds=p.mean_word_seconds()};
    const auto quote = estimate_data_observer(plan);
    const auto bank = estimate_data_observer(plan, {}, 100);
    if (!quote || quote->method != ObserverMethod::tone_grid || !bank || bank->time_ratio <= quote->time_ratio ||
        estimate_data_observer(plan, {}, 0))
        throw std::runtime_error("Lost grid detector or alignment trial charge");
    const auto n = std::lround(quote->seconds_from_emission / tone);
    const auto m = std::lround(bank->seconds_from_emission / tone);
    if (n <= 0 || m <= n || m * samples >= iq.size() || std::abs(n * tone - quote->seconds_from_emission) > 1.e-10 ||
        std::abs(m * tone - bank->seconds_from_emission) > 1.e-10)
        throw std::runtime_error("Expected a whole-tone endpoint inside the page");
    double energy = 0., bank_energy = 0.;
    for (const unsigned skip : {32u, 24u}) {
        const auto length = samples - skip - 24;
        std::vector<std::vector<Complex>> basis;
        for (unsigned k = 0; k < 32; ++k) {
            std::vector<Complex> row(length);
            for (unsigned j = 0; j < length; ++j)
                row[j] = std::polar(1., 2. * std::numbers::pi * (k * 62.5 - 1000.) * j / 8000.);
            for (const auto& previous : basis) {
                Complex dot{};
                for (unsigned j = 0; j < length; ++j) dot += std::conj(previous[j]) * row[j];
                for (unsigned j = 0; j < length; ++j) row[j] -= dot * previous[j];
            }
            double power = 0.;
            for (const auto z : row) power += std::norm(z);
            for (auto& z : row) z /= std::sqrt(power);
            basis.push_back(std::move(row));
        }
        for (long i = skip == 32 ? 0 : 1; i < (skip == 32 ? 1 : m); ++i) {
            const auto segment = iq.subspan(i * samples + skip, length);
            for (const auto& row : basis) {
                Complex dot{};
                for (unsigned j = 0; j < length; ++j) dot += std::conj(row[j]) * Complex(segment[j]);
                bank_energy += std::norm(dot);
                if (i < n) energy += std::norm(dot);
            }
        }
    }
    if (bank->method != ObserverMethod::tone_grid || std::abs(energy / (n * (samples - 48) - 8) - 1.) > 1.e-6 ||
        std::abs(bank_energy / (m * (samples - 48) - 8) - 1.) > 1.e-6)
        throw std::runtime_error("Public projector credited energy outside the steady aperture");
    std::cout << "grid endpoint=" << quote->seconds_from_emission << " s, 100 cells="
              << bank->seconds_from_emission << " s, projected E/N0=" << energy / variance << '\n';
    check_power("quoted", n * 32, energy / variance);
    check_power("100-cell", m * 32, bank_energy / variance, {}, 100);
}

// The independent displaced-Gaussian disk integration gives 11.29155445 dB
// for 32 choices at 1% family false alarm and 90% detection. Verify that
// the actual samples cross that threshold for the first time at the quote.
void check_flat_onset(const Profile& p, std::span<const Sample> iq) {
    const LinkPlan plan{.profile=p, .fits=true, .word_seconds=p.mean_word_seconds()};
    for (const double level : {35., 54., 99.29, 120.}) {
        const auto quote = estimate_data_observer(plan, level);
        if (!quote || quote->method != ObserverMethod::first_tone)
            throw std::runtime_error("Flat onset quote missing");
        const double target = 8000. * std::pow(10., (11.29155445 - level) / 10.);
        double energy = 0.;
        std::size_t n = 0;
        while (energy < target && n < p.tone_samples())
            energy += std::norm(std::complex<double>(iq[n++]));
        if (quote->seconds_from_emission != n / 8000. || n < 2 || energy < target)
            throw std::runtime_error("Quoted onset disagrees with native IQ taper energy");
    }
}

// A separate uniform midpoint integral checks the two drifting, delayed
// paths during and after the rise. The estimated aperture should put the
// true tone at 90% power after charging the whole search under H0.
void check_diffuse_onset(const Profile& p) {
    const LinkPlan plan{.profile=p, .fits=true, .word_seconds=p.mean_word_seconds(),
        .doppler_hz=17., .delay_ms=.7, .simulation_channel=Channel::diffuse};
    constexpr unsigned points = 640;
    const auto gain = [](double t) {
        return .5 - .5 * std::cos(std::numbers::pi * std::clamp(t / .004, 0., 1.));
    };
    for (const double level : {44., 54.}) {
        double last = 0.;
        for (std::uint32_t cells : {1u, 100u, std::numeric_limits<std::uint32_t>::max()}) {
            const auto q = estimate_data_observer(plan, level, cells);
            if (!q || q->method != ObserverMethod::first_tone || q->seconds_from_emission <= last)
                throw std::runtime_error("Diffuse first-tone trial penalty missing");
            last = q->seconds_from_emission;
            const auto dt = last / points;
            double noise = 0., signal = 0.;
            for (unsigned i = 0; i < points; ++i) {
                const double t = (i + .5) * dt;
                noise += gain(t) * gain(t);
                for (unsigned j = 0; j < points; ++j) {
                    const double u = (j + .5) * dt;
                    const double lag = std::numbers::pi * 17. * (t - u);
                    signal += gain(t) * gain(u) * std::exp(-.5 * lag * lag) *
                        (gain(t) * gain(u) + gain(t - .0007) * gain(u - .0007));
                }
            }
            const auto rho = std::pow(10., level / 10.) * dt * signal / (2. * noise);
            const double pd = std::exp(-std::log(32. * cells / .01) / (1. + rho));
            if (std::abs(pd - .90) > 2.e-6)
                throw std::runtime_error("Diffuse aperture disagrees with independent integration");
        }
    }
}

void check_observer_iq(const Profile& p, UtcTime start, std::span<const std::uint16_t> data) {
    p.validate();
    if (p.mfsk_group(data.size(), 0).depth != data.size())
        throw std::runtime_error("Matrix observer IQ requires one interleaved page");
    const auto key = datapump::Crypto::amateur();
    detail::TransmissionWordContext tx(p, key, utc_transmit_word_address(p, start, 0),
                                       utc_opening_address(start, p), data);
    std::vector<Sample> keyed(data.size() * p.block_samples()), common(keyed.size());
    for (std::size_t i = 0; i < data.size(); ++i) {
        auto word = tx.prepare(i);
        const auto render = [&](std::span<Sample> iq) {
            modulate_into(p, word.schedule, word.payload, iq.subspan(i * p.block_samples(), p.block_samples()),
                          1.f, word.adjacent);
        };
        render(keyed);
        // Test-only counterfactual, including both sides of each physical word join.
        for (auto& tone : word.schedule.tones) tone.phase_quarters = 0;
        word.adjacent.previous_tone.phase_quarters = word.adjacent.next_tone.phase_quarters = 0;
        render(common);
    }
    const auto a = measure(p, keyed), b = measure(p, common);
    const auto tones = data.size() * p.tone_count();
    const double retained = 1. - double(p.spacing_interval_samples()) / p.tone_samples();
    std::cout << "observer IQ tones=" << tones << " keyed_comb=" << a.comb / a.total << " common_comb=" << b.comb / b.total
              << " keyed_local=" << a.local / a.total << " common_local=" << b.local / b.total << '\n';
    if (!(a.comb / a.total < .005 && b.comb / b.total > 10. * a.comb / a.total &&
          std::abs(a.local / a.total - retained) < .001 && std::abs(b.local / b.total - retained) < .001))
        throw std::runtime_error("Matrix keyed phase changed public-grid energy or lost spectral spreading");

    // Nominal unit amplitude, Es/N0 = 1.25 per tone. The noise
    // variance is fixed independently of either measured waveform.
    const double variance = p.tone_samples() / 1.25;
    check_power("comb", 32, a.comb / variance, b.comb / variance);
    check_power("local", tones * 32, a.local / variance, b.local / variance);
    check_grid_bound(p, keyed);
    check_flat_onset(p, keyed);
    check_diffuse_onset(p);
}

} // namespace

int main() try {
    using namespace std::chrono;
    const Profile p{.copies = 4, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                    .audio_carrier_hz = 1650., .rf_shift_hz = 435278350., .absolute_carrier_hz = 435280000.,
                    .coded_mfsk = true, .mfsk_looks = 10};
    check_observer_iq(p, UtcTime{1798078283776ms}, std::array<std::uint16_t, 5>{713, 82, 1001, 419, 267});
    // Render the documented TO-108 page geometry with the current TX.
    // The two recorded SDR receptions do not establish an active relay.
    const Profile to108{.copies = 16, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                        .audio_carrier_hz = 1850., .rf_shift_hz = 435273150., .absolute_carrier_hz = 435275000.,
                        .coded_mfsk = true, .mfsk_looks = 4};
    check_observer_iq(to108, sys_days{2026y/December/27} + 5h + 19min + 23136ms,
                      std::array<std::uint16_t, 4>{505, 972, 1006, 767});
    check_diffuse_hops();
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
