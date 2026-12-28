#pragma once

#include "matrix_interference_hf.hpp"

#include <numbers>

namespace hf_trials {
namespace composite_trials {

// Synthetic stress cases, independent of the Run 9 distribution. Keep
// each source running across the outage and both physical quiet slots.
enum class Scene { supplies, storm, voice_and_fsk };

inline std::vector<Sample> background(Scene scene, std::size_t count, double rate,
                                      double spacing, std::uint64_t seed) {
    constexpr double tau = 2. * std::numbers::pi;
    std::mt19937_64 rng(seed ^ 0x4327a1edULL);
    const auto phase = [&] { return tau * std::generate_canonical<double,53>(rng); };
    std::vector<Sample> out(count);
    if (scene == Scene::supplies) {
        // Two independent switchers. Both center and harmonic spacing
        // wander. Integrate instantaneous frequency for continuous phase.
        for (int sign : {-1,1}) {
            std::array<double,11> initial{};
            for (auto& x : initial) x = phase();
            double carrier = 0., step = 0.;
            const double bias = phase(), drift = phase();
            for (std::size_t i = 0; i < count; ++i) {
                const double t = double(i) / rate;
                carrier += tau / rate * (sign * 275. + 12. * std::sin(bias + (1.4 + sign * .4) * t));
                step += tau / rate * (84. + sign * 17. + .6 * std::sin(drift + (2. + sign * .8) * t));
                for (int j = -5; j <= 5; ++j)
                    out[i] += Sample(std::polar(1., initial[j+5] + carrier + j * step));
            }
        }
    } else if (scene == Scene::storm) {
        // Independent curved traces cross one another and clustered crashes.
        const auto source = [&](InterferenceKind kind) {
            return detail::SimulationInterferenceSource({kind,3.}, rng(), rate, spacing);
        };
        const auto a = source(InterferenceKind::whistle), b = source(InterferenceKind::whistle);
        const auto crashes = source(InterferenceKind::lightning);
        for (std::size_t i = 0; i < count; ++i)
            out[i] = Sample(a.sample(i) + b.sample(i) + crashes.sample(i));
    } else {
        // Analytic single-sideband voiced surrogate with pitch motion,
        // two formant peaks and syllable pauses. An unrelated continuous
        // phase four-tone emitter steps at 45.45 Bd through the same band.
        constexpr std::array weights{.2, .6, 1., .7, .3, .2, .15, .25, .45, .8, .5, .2, .1};
        double pitch = phase(), digital = phase(), frequency = 0.;
        const double origin = phase();
        std::size_t symbol = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const double t = double(i) / rate;
            pitch += tau / rate * (116. + 14. * std::sin(6.7 * t + origin));
            const double level = std::max(0., .32 + .68 * std::sin(21. * t + origin));
            std::complex<double> voiced{};
            for (unsigned k = 0; k < weights.size(); ++k)
                voiced += std::polar(weights[k], (k + 3) * pitch - tau * 1050. * t);
            const auto current = std::size_t(t * 45.45);
            if (!i || current != symbol) {
                frequency = -210. + 123. * double(rng() % 4);
                symbol = current;
            }
            digital += tau / rate * frequency;
            out[i] = Sample(level * voiced + std::polar(.8, digital));
        }
    }
    return out;
}

// Approximate front-end gain compression with fast attack and slow release
// on the entire input, including wanted DATA and receiver noise. Pair each
// run with the identical input at unity gain. No clipping or ADC model.
inline void compress(std::span<Sample> iq, double rate, double rms) {
    const double release = std::exp(-1. / (.080 * rate));
    double peak = 0.;
    for (auto& z : iq) {
        peak = std::max(peak * release, double(std::abs(z)));
        if (peak > 4. * rms) z *= float(4. * rms / peak);
    }
}

inline bool delivered(const Outcome& result, bool message) {
    unsigned words = 0, quiet = 0, closures = 0;
    for (const auto& r : result.receipts) {
        if (r.decision == Decision::data) {
            // receive() already checks payload and ordinal.
            check(message && !words && !closures, "Unexpected or duplicate composite DATA");
            ++words;
        } else if (r.decision == Decision::complete) {
            check(words == 1 && quiet == 1 && !closures, "False composite quiet closure");
            ++closures;
        } else if (words && !closures) {
            quiet = r.decision == Decision::quiet ? quiet + 1 : 0;
        }
    }
    return words == 1 && closures == 1;
}

// A bounded front-end stress model. The AGC reference and radial clip level
// are calibrated from wanted-plus-noise IQ before interference is added.
// Compression has fast attack and slow release; symmetric radial clipping
// then limits complex magnitude without favoring either I or Q. This is
// not a measured transfer curve or an independent I/Q ADC model.
inline std::uint64_t compress_and_clip(std::span<Sample> iq, double rate,
                                       double pre_interference_rms) {
    check(pre_interference_rms > 0. && std::isfinite(pre_interference_rms),
          "Invalid pre-interference front-end calibration");
    compress(iq, rate, pre_interference_rms);
    const float limit = float(3. * pre_interference_rms);
    std::uint64_t clipped = 0;
    for (auto& z : iq) {
        const float magnitude = std::abs(z);
        if (magnitude > limit) {
            z *= limit / magnitude;
            ++clipped;
        }
    }
    return clipped;
}
} // namespace composite_trials

enum class CompositeSet { original, replication, front_end, smoke };

inline void composite(CompositeSet which=CompositeSet::original) {
    const bool repeat = which==CompositeSet::replication;
    const bool clipped = which==CompositeSet::front_end;
    const bool smoke = which==CompositeSet::smoke;
    using namespace composite_trials;
    const Profile p{.copies=4,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=4};
    const auto block = p.block_samples();
    const auto mean_power = [block](std::span<const Sample> signal) {
        double sum = 0.;
        for (auto z : signal.first(block)) sum += std::norm(z);
        return sum / double(block);
    };
    std::vector<Sample> reference(block);
    modulate_into(p, make_schedule(p,datapump::Crypto::amateur(),1), 0x3ec, reference);
    const double power = mean_power(reference);
    constexpr double cn0 = 21.;
    for (const auto& [scene,name] : {std::pair{Scene::supplies,"two-combs"},
                                    std::pair{Scene::storm,"sweeps-crashes"},
                                    std::pair{Scene::voice_and_fsk,"voiced-fsk"}}) {
        for (unsigned trial = smoke ? 1 : 0; trial < (repeat ? 8u : 2u); ++trial) {
            // Separate seeds across scenes and include both kinds of opening.
            const auto seed = repeat ? 0x5b3e90d1ull + 0x10101ull*trial + 0x100000ull*unsigned(scene) :
                              clipped ? 0x7c41a20bull + 0x10019ull*trial + 0x100000ull*unsigned(scene) :
                                        0x6ce4a1ull + trial;
            const bool late = trial % 2;
            const auto wanted = fixture(true,0,InterferenceKind::carriers,late,seed,
                                         Pattern::randomized,false,cn0);
            const auto noise = fixture(false,0,InterferenceKind::carriers,false,seed,
                                        Pattern::randomized,false,cn0);
            const auto nuisance = background(scene,wanted.size(),p.iq_rate_hz(),p.tone_spacing_hz(),seed);
            const double measured = mean_power(nuisance);
            check(power > 0. && measured > 0. && std::isfinite(measured),"Invalid composite power");
            for (int db : {10,20,30}) for (bool agc : {false,true}) {
                if (agc && (which != CompositeSet::original || scene != Scene::storm)) continue;
                if ((clipped && db < 20) || (smoke && db != 30)) continue;
                // Calibrate the realized sum over the nominal DATA interval
                // against the transmitted word before its missing prefix.
                const float scale = float(std::sqrt(power * std::pow(10.,db / 10.) / measured));
                const double rms = std::sqrt(mean_power(wanted));
                const auto mix = [&](std::vector<Sample> iq) {
                    for (std::size_t i = 0; i < iq.size(); ++i) iq[i] += nuisance[i] * scale;
                    if (agc) compress(iq,p.iq_rate_hz(),std::sqrt(mean_power(iq)));
                    const auto clips = clipped ? compress_and_clip(iq,p.iq_rate_hz(),rms) : 0;
                    check(!clipped || clips, "Front-end stress did not reach the clip level");
                    return std::pair{std::move(iq),clips};
                };
                const auto [iq,clips] = mix(wanted);
                const auto a = receive(iq,false), b = receive(iq,true);
                const bool before = delivered(a,true), after = delivered(b,true);
                // Keep the initial regression set strict. Report the limits
                // reached on independent seeds and the overdriven front end.
                if (which==CompositeSet::original || smoke)
                    check(after, "Combined interference defeated DATA or quiet closure");
                if (!smoke && (db == 30 || clipped)) {
                    const auto absent = mix(noise).first;
                    for (bool guard : {false,true}) {
                        delivered(receive(absent,guard),false);
                        delivered(receive(iq,guard,false,true),false);
                    }
                }
                if (smoke) continue;
                std::cout << (repeat ? "composite-replication " : clipped ? "composite-front-end " : "composite ")
                          << name << " seed=" << seed << " clips=" << clips << " cn0=" << cn0 << " aggregate_db=" << db
                          << " missed=" << late << " agc=" << agc << " raw_data=" << a.exact_data
                          << " raw_closed=" << before << " filtered_data=" << b.exact_data
                          << " filtered_closed=" << after << " raw_s=" << a.seconds
                          << " filtered_s=" << b.seconds << std::endl;
            }
        }
    }
}

} // namespace hf_trials
