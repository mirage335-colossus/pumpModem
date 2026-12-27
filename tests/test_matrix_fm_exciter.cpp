#include "datapump/crypto.hpp"
#include "datapump/matrix/modem.hpp"
#include "matrix/fm_exciter.hpp"
#include "matrix/fm_relay.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

std::vector<double> relay_sideband_powers(const datapump::matrix::Profile& profile,
                                          const datapump::Crypto& key, std::uint16_t position,
                                          bool asymmetric) {
    using namespace datapump::matrix;
    auto schedule = make_schedule(profile, key, 0);
    for (auto& tone : schedule.tones) tone.position[0] = position;
    const auto payload = schedule.word_mask; // select the patched word-zero lane
    const AudioWaveform waveform(profile, schedule, payload, 1.f);
    const auto frames = waveform.size_samples();
    require(frames % 6 == 0, "FM relay fixture does not align to its 8 kHz capture clock");
    std::vector<Sample> received(frames / 6);
    FmRelay relay_config;
    relay_config.uplink_cn0_db_hz = 140.; // negligible noise; retain the real RF/discriminator/filter path
    relay_config.asymmetric = asymmetric;
    detail::FmRepeater relay(relay_config, profile.transmit_audio_center_hz(), 0x51f15eULL);
    detail::FmExciter exciter(asymmetric);
    std::array<float, 1536> audio{};
    std::size_t output = 0;
    for (std::size_t first = 0; first < frames;) {
        const auto n = std::min(audio.size(), frames - first);
        auto chunk = std::span(audio).first(n);
        require(exciter.render(waveform, chunk, first, .7f) == n,
                "FM relay fixture could not render canonical audio");
        for (std::size_t i = 0; i < n; i += 6) {
            for (std::size_t j = 0; j < 6; ++j) relay.push(chunk[i + j]);
            received[output++] = relay.sample();
        }
        first += n;
    }
    require(output == received.size(), "FM relay fixture produced the wrong sample count");

    // Project only the settled middle of keyed tones onto the expected
    // positive first sideband. The relay's actual Blackman extraction and
    // discriminator are already in received[]. Normalize against unit RF
    // envelope, so this is first-sideband efficiency rather than passband
    // share after dropping the other sidebands.
    const auto tone_frames = profile.audio_samples(profile.tone_samples()) / 6;
    const auto guard = std::min<std::size_t>(96, tone_frames / 4);
    const auto begin = guard;
    const auto end = tone_frames - guard;
    const double target_hz = profile.position_hz(position);
    std::vector<double> powers;
    powers.reserve(schedule.tones.size());
    for (std::size_t tone = 0; tone < schedule.tones.size(); ++tone) {
        const auto tone_start = profile.audio_samples(profile.tone_offset(tone, schedule.ordinal)) / 6;
        std::complex<double> average{};
        std::size_t samples = 0;
        for (std::size_t n = begin; n < end; ++n) {
            const double phase = 2.0 * std::numbers::pi_v<double> * target_hz * n / 8000.0;
            average += static_cast<std::complex<double>>(received[tone_start + n]) *
                       std::polar(1.0, -phase);
            ++samples;
        }
        require(samples != 0, "FM relay fixture has no steady tone interval");
        average /= static_cast<double>(samples);
        powers.push_back(std::norm(average));
    }
    return powers;
}

}

int main() {
    using namespace datapump::matrix;
    try {
        Profile profile;
        profile.waveform = Waveform::mid_15_62;
        profile.copies = 1;
        profile.nominal_shift_hz = 100;
        profile.coded_mfsk = true;
        profile.mfsk_looks = 4;
        const auto key = datapump::Crypto::amateur();
        const auto schedule = make_schedule(profile, key, 0);
        const AudioWaveform waveform(profile, schedule, 0x2a5, 1.f);
        std::vector<float> whole(waveform.size_samples());
        detail::FmExciter exciter;
        const auto rendered = exciter.render(waveform, whole, 0, .6f);
        require(rendered == whole.size(), "FM-D did not render the complete word");
        require(std::ranges::all_of(whole, [](float value) {
            return std::isfinite(value) && std::abs(value) <= .60001f;
        }), "FM-D exceeded its normalized amplitude bound");
        require(std::ranges::any_of(whole, [](float value) { return std::abs(value) > .02f; }),
                "FM-D output was unexpectedly silent");

        detail::FmExciter chunked;
        std::vector<float> chunks(whole.size());
        constexpr std::size_t chunk_size = 113;
        for (std::size_t first = 0; first < chunks.size(); first += chunk_size) {
            const auto count = chunked.render(waveform, std::span(chunks).subspan(first,
                std::min(chunk_size, chunks.size() - first)), first, .6f);
            require(count == std::min(chunk_size, chunks.size() - first),
                    "FM-D chunk render made incomplete progress");
        }
        for (std::size_t i = 0; i < whole.size(); ++i)
            require(std::abs(whole[i] - chunks[i]) < 2e-6f,
                    "FM-D result changed at an audio callback boundary");

        detail::FmExciter symmetric(false);
        std::vector<float> control(whole.size());
        require(symmetric.render(waveform, control, 0, .6f) == control.size(),
                "symmetric FM-D control did not render the complete word");
        double difference = 0.0;
        for (std::size_t i = 0; i < whole.size(); ++i)
            difference += std::abs(static_cast<double>(whole[i] - control[i]));
        require(difference > 1.0, "asymmetric FM-D control had no observable harmonic effect");

        // A derivative of a frequency-dependent phase map must telescope
        // across both symbol and callback boundaries. This catches stale
        // coefficient use at glides, which otherwise creates cumulative RF
        // phase rotation even when individual output samples look bounded.
        std::vector<float> source(whole.size()), quadrature(whole.size());
        std::vector<double> phase_shift(whole.size(), -std::numbers::pi_v<double> / 2.0);
        require(waveform.render(source, 0) == source.size() &&
                waveform.render(quadrature, 0, phase_shift) == quadrature.size(),
                "could not inspect canonical analytic waveform for phase conservation");
        const auto wrap = [](double value) {
            return std::remainder(value, 2.0 * std::numbers::pi_v<double>);
        };
        std::vector<double> theta(source.size()), frequency(source.size()), warped(source.size());
        for (std::size_t i = 0; i < source.size(); ++i)
            theta[i] = std::atan2(static_cast<double>(quadrature[i]), static_cast<double>(source[i]));
        for (std::size_t i = 0; i < source.size(); ++i) {
            double step = 0.0;
            if (i && i + 1 < source.size()) step = .5 * wrap(theta[i + 1] - theta[i - 1]);
            else if (i + 1 < source.size()) step = wrap(theta[i + 1] - theta[i]);
            else if (i) step = wrap(theta[i] - theta[i - 1]);
            frequency[i] = std::abs(step) * 48000.0 / (2.0 * std::numbers::pi_v<double>);
            const double second = std::clamp((1350.0 - frequency[i]) / 200.0, 0.0, 1.0) * -.20;
            const double first = std::min(1.30, 2300.0 /
                std::max(1.0, frequency[i] * (1.0 + 2.0 * std::abs(second))));
            warped[i] = first * std::sin(theta[i]) + second * std::sin(2.0 * theta[i]);
        }
        double expected_phase = 0.0, emitted_phase = 0.0, stale_coeff_phase = 0.0;
        std::vector<float> phase_output(whole.size());
        detail::FmExciter phase_exciter;
        require(phase_exciter.render(waveform, phase_output, 0, 1.f) == phase_output.size(),
                "could not render unit-amplitude phase closure fixture");
        std::size_t capped_steps = 0;
        double maximum_step_error = 0.0;
        for (std::size_t i = 0; i + 1 < whole.size(); ++i) {
            const double expected_step = wrap(warped[i + 1] - warped[i]);
            expected_phase += expected_step;
            const double step = phase_output[i] * 2500.0 * (2.0 * std::numbers::pi_v<double>) / 48000.0;
            emitted_phase += step;
            maximum_step_error = std::max(maximum_step_error, std::abs(step - expected_step));
            if (std::abs(phase_output[i]) >= .9199f) ++capped_steps;
            const double tone_frequency = std::abs(wrap(theta[i + 1] - theta[i])) *
                                          48000.0 / (2.0 * std::numbers::pi_v<double>);
            const double second = std::clamp((1350.0 - tone_frequency) / 200.0, 0.0, 1.0) * -.20;
            const double first = std::min(1.30, 2300.0 /
                std::max(1.0, tone_frequency * (1.0 + 2.0 * std::abs(second))));
            stale_coeff_phase += wrap((first * std::sin(theta[i + 1]) + second * std::sin(2.0 * theta[i + 1])) -
                                      (first * std::sin(theta[i]) + second * std::sin(2.0 * theta[i])));
        }
        std::cout << "FM-D multi-tone phase closure: error " << std::abs(emitted_phase - expected_phase)
                  << " rad, stale-coefficient reference error " << std::abs(stale_coeff_phase - expected_phase)
                  << " rad, max step error " << maximum_step_error << " rad, capped samples " << capped_steps << '\n';
        require(std::abs(emitted_phase - expected_phase) < .7 &&
                std::abs(emitted_phase - expected_phase) < std::abs(stale_coeff_phase - expected_phase),
                "FM-D accumulated phase drifted across keyed frequency changes");

        detail::FmExciter muted;
        std::vector<float> silence(whole.size(), 1.f);
        require(muted.render(waveform, silence, 0, 0.f) == silence.size(),
                "zero-amplitude FM-D did not preserve render progress");
        require(std::ranges::all_of(silence, [](float value) { return value == 0.f; }),
                "zero-amplitude FM-D emitted nonzero audio");

        // Measure the modulation through the same conditional limiter,
        // discriminator, voice filtering and downlink channelizer used by
        // the FM satellite simulator. Sweep every 62.5 Hz tone in the
        // ordinary ~2 kHz Matrix channel at the live 1650 Hz audio center
        // and 70% nominal amplitude. Project and average each known-key
        // keyed tone independently, since arbitrary keyed phase makes a
        // coherent sum across symbols invalid.
        double minimum_gain_db = std::numeric_limits<double>::infinity();
        double total_gain_db = 0.0;
        double total_asymmetric_power = 0.0, total_symmetric_power = 0.0;
        double minimum_asymmetric_power = std::numeric_limits<double>::infinity();
        double minimum_symmetric_power = std::numeric_limits<double>::infinity();
        unsigned measured = 0;
        const auto first_position = profile.position_begin();
        for (std::size_t lane = 0; lane < profile.position_count(); ++lane) {
            const auto position = static_cast<std::uint16_t>(first_position + lane * profile.position_stride());
            const auto asymmetric_powers = relay_sideband_powers(profile, key, position, true);
            const auto symmetric_powers = relay_sideband_powers(profile, key, position, false);
            require(asymmetric_powers.size() == symmetric_powers.size(),
                    "FM relay asymmetric and symmetric tone counts differ");
            double asymmetric_mean = 0.0, symmetric_mean = 0.0;
            for (std::size_t tone = 0; tone < asymmetric_powers.size(); ++tone) {
                const double a = asymmetric_powers[tone], s = symmetric_powers[tone];
                require(a > 0.0 && s > 0.0,
                        "FM relay first-sideband projection was not measurable");
                const double gain_db = 10.0 * std::log10(a / s);
                minimum_gain_db = std::min(minimum_gain_db, gain_db);
                total_gain_db += gain_db;
                asymmetric_mean += a;
                symmetric_mean += s;
                minimum_asymmetric_power = std::min(minimum_asymmetric_power, a);
                minimum_symmetric_power = std::min(minimum_symmetric_power, s);
                ++measured;
            }
            total_asymmetric_power += asymmetric_mean / asymmetric_powers.size();
            total_symmetric_power += symmetric_mean / symmetric_powers.size();
        }
        const double mean_gain_db = total_gain_db / measured;
        const double mean_asymmetric_power = total_asymmetric_power / profile.position_count();
        const double mean_symmetric_power = total_symmetric_power / profile.position_count();
        std::cout << "FM-D relay upper first-sideband: mean power " << mean_asymmetric_power
                  << " vs symmetric " << mean_symmetric_power << ", minimum per-tone power "
                  << minimum_asymmetric_power << " vs symmetric " << minimum_symmetric_power
                  << "; asymmetry gain min " << minimum_gain_db << " dB, mean " << mean_gain_db
                  << " dB over " << measured << " keyed tone projections\n";
        require(-10.*std::log10(mean_asymmetric_power) <= datapump::matrix::fm::sideband_loss_db &&
                minimum_asymmetric_power > 0.03,
                "FM-D absolute usable energy no longer supports the planning allowance or edge tones");
        require(minimum_gain_db > -0.15,
                "asymmetric FM-D materially reduced positive first-sideband efficiency");
        require(mean_gain_db > 0.05,
                "asymmetric FM-D did not improve positive first-sideband efficiency on average");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
