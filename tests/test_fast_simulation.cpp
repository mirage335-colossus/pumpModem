#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/session.hpp"
#include "datapump/fast/simulation.hpp"
#include "fast_test_key.hpp"
#include "fast/ssb_receiver.hpp"
#include "fast/single_carrier_waveform.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <iostream>
#include <limits>
#include <numbers>
#include <numeric>
#include <random>
#include <string>
#include <thread>
#include <vector>

using namespace datapump;
using namespace datapump::fast;

namespace {

void require(bool value, const char* message) {
    if (!value) throw Error(message);
}

void rejects_spread_before_source(const Profile& profile, const SimulationSettings& settings) {
    bool declared_rejected = false;
    try { validate_receiver_assumptions(profile, channel_assumptions(settings)); }
    catch (const Error& error) {
        declared_rejected = std::string_view(error.what()).find("spread") != std::string_view::npos;
    }
    require(declared_rejected, "Fast accepted a QAM receiver with declared diffuse spread");
    for (const auto purpose : {ChannelPurpose::receiver_simulation, ChannelPurpose::live_playback}) {
        std::size_t source_calls = 0;
        bool rejected = false;
        try {
            SimulationChannel channel(profile, settings, [&](std::span<std::complex<float>>) {
                ++source_calls;
                return std::size_t{0};
            }, purpose);
            std::array<float, 1> output{};
            (void)channel.read(output);
        } catch (const Error& error) {
            rejected = std::string_view(error.what()).find("spread") != std::string_view::npos;
        }
        require(rejected && !source_calls,
            "Fast injected diffuse spread bypassed admission or consumed source samples before rejection");
    }
}

IntervalReader intervals(std::size_t count) {
    return [count, n=std::size_t{0}](std::span<std::uint8_t> bits) mutable {
        if (n == count) return false;
        for (std::size_t i = 0; i < bits.size(); ++i) bits[i] = ((i * 3 + n) ^ (i >> 2)) & 1;
        ++n;
        return true;
    };
}

void simulation_audio_bounds() {
    auto p = resolve_snr_preset(Channel::acoustic_short, -6).profile;
    SimulationSettings config;
    config.baseband_ppm = 100;
    config.shift_ppm = 1;
    config.shift_hz = 30e6;
    bool unsupported_common_offset=false;
    try {validate(p,config);}
    catch(const Error& e) {
        unsupported_common_offset=std::string_view(e.what()).find("coherent receiver")!=std::string_view::npos;
    }
    require(unsupported_common_offset,"Fast acoustic-short admitted a common RF offset outside coherent coverage");

    config.shift_hz = 30e6;
    config.shift_ppm = 100;
    const auto rejected = [&](const Profile& profile, std::string_view frequency) {
        try { validate(profile, config); }
        catch (const Error& error) {
            const std::string_view message = error.what();
            // Shared receiver admission now rejects before the simulator's
            // band check. Its Hz bound includes RF and audio-clock error.
            require(message.find("Fast receiver assumptions exceed the sampled audio band") != message.npos &&
                    message.find("±" + std::string(frequency)) != message.npos,
                    "Fast invalid channel did not explain its actual Hz and sampled-audio bounds");
            return;
        }
        throw Error("Fast accepted oscillator bounds crossing DC or Nyquist");
    };
    rejected(p, "3000.");
    config.shared_reference = true;
    config.shift_ppm = 1;
    rejected(p, "3000."); // A shared crystal remains a 100 ppm RF reference.
    config.shift_hz = 0;
    validate(p, config); // An unused shift oscillator contributes no offset.

    p.carrier_hz = 21000;
    config.shared_reference = false;
    config.shift_ppm = 100;
    config.shift_hz = 40e6;
    validate(p); // Nominal waveform fits; only the modeled upper bound aliases.
    rejected(p, "4002."); // 4 kHz RF uncertainty plus the 21 kHz audio-clock term.
}

void analytic_parity(Profile p) {
    const auto count = p.acoustic_ofdm ? cycle_intervals(p) : std::size_t{1};
    const WaveformSettings waveform{std::nullopt,702,{},fast::detail::WireNonce{0x70,0x02}};
    Transmitter pcm(p, intervals(count),{},waveform);
    Transmitter analytic(p, intervals(count),{},waveform);
    std::array<float, 509> a{};
    std::array<std::complex<float>, 509> b{};
    std::uint64_t samples = 0;
    while (!pcm.finished()) {
        const auto n = pcm.read(a);
        require(n == analytic.read_analytic(b), "Fast analytic projection changed the sample extent");
        for (std::size_t i = 0; i < n; ++i)
            require(std::abs(a[i] - b[i].real()) < 1e-7f, "Fast analytic projection changed real PCM");
        samples += n;
    }
    require(analytic.finished() && samples == transmission_samples(p, count),
            "Fast analytic and real sources must drain their pulse tails equally");
}

std::vector<float> collect(SimulationChannel& channel, std::size_t block_size) {
    std::vector<float> result;
    std::vector<float> buffer(block_size);
    for (;;) {
        const auto n = channel.read(buffer);
        if (!n) break;
        result.insert(result.end(), buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(n));
    }
    return result;
}

SimulationChannel::Source impulse() {
    return [done=false](std::span<std::complex<float>> output) mutable {
        if (done) return std::size_t{0};
        done = true;
        output.front() = {1, 0};
        return std::size_t{1};
    };
}

SimulationChannel::Source tone(std::size_t samples, double sample_rate, double frequency = 1200.,
                               double amplitude = 1.) {
    return [samples, sample_rate, frequency, amplitude, position = std::size_t{0}]
        (std::span<std::complex<float>> output) mutable {
        const auto count = std::min(output.size(), samples - position);
        for (std::size_t i = 0; i < count; ++i) {
            const auto phase = 2 * std::numbers::pi * frequency * static_cast<double>(position + i) / sample_rate;
            output[i] = {static_cast<float>(amplitude * std::cos(phase)),
                         static_cast<float>(amplitude * std::sin(phase))};
        }
        position += count;
        return count;
    };
}

void channel_tails() {
    const auto p = profile(Channel::ssb);
    SimulationSettings config;
    config.seed = 700;
    config.noise_dbm_hz.reset();
    SimulationChannel baseline(p, config, impulse());
    const auto bypass = collect(baseline, 701);
    require(bypass.front() == 1 && std::all_of(bypass.begin() + 1, bypass.end(), [](float x) { return x == 0; }),
            "Explicit Fast effects-Off baseline changed emitted PCM");
    require(baseline.report().quiet_start_sample == 1 && baseline.report().source_samples == 1,
            "Fast effects-Off baseline moved the quiet window");

    config.delay_ms = .5;
    config.doppler_hz = 6;
    rejects_spread_before_source(p, config);

    config.delay_ms = config.doppler_hz = 0;
    config.selective_slow_depth = config.selective_fast_depth = .65;
    // Selective-AM is an independent diagnostic impairment, not a declared
    // diffuse-spread condition for receiver admission.
    validate(p, config);
    const auto am_only = channel_assumptions(config);
    require(am_only.delay_ms == 0 && am_only.doppler_hz == 0,
        "Fast selective-AM settings changed the declared Doppler/delay spread");
}

void fsk_terminal_data_endpoint(const FskMode& mode) {
    auto p = profile(Channel::acoustic_short);
    apply_fsk_mode(p, mode.id);
    const std::size_t data_end = p.sample_rate / 8;
    const std::size_t waveform_end = data_end * 3;
    const auto source = [&](bool include_data) -> SimulationChannel::Source {
        return [=, pos=std::size_t{0}](std::span<std::complex<float>> pcm) mutable {
            const auto count = std::min(pcm.size(), waveform_end - pos);
            for (auto& value : pcm.first(count)) {
                value = pos >= data_end ? .2f : (include_data && pos + 1 == data_end ? 1.f : 0.f);
                ++pos;
            }
            return count;
        };
    };
    SimulationSettings effects;
    effects.seed = 7401;
    effects.noise_dbm_hz.reset();
    effects.baseband_ppm = 75;
    effects.delay_ms = .375;
    SimulationChannel measured(p, effects, source(true), ChannelPurpose::live_playback, data_end);
    SimulationChannel unmarked(p, effects, source(true), ChannelPurpose::live_playback);
    SimulationChannel without_data(p, effects, source(false), ChannelPurpose::live_playback);
    std::array<float, 4093> before{};
    require(measured.read(before) == before.size() && !measured.report().data_end_sample,
            "Fast channel announced the DATA endpoint before producing it");
    auto pcm = collect(measured, 509);
    pcm.insert(pcm.begin(), before.begin(), before.end());
    require(pcm == collect(unmarked, 701), "Fast DATA endpoint observation changed the modeled PCM");
    const auto terminal = collect(without_data, 997);
    const auto& report = measured.report();
    const auto quiet_samples = end_silence_samples(p);
    require(report.source_samples == waveform_end && report.output_samples == pcm.size() &&
            report.output_samples > quiet_samples && report.propagation_tail_samples > 0 &&
            report.sample_clock_error_ppm != 0,
            "Fast channel lost the modeled acoustic FSK source or its propagation tail");
    const auto terminal_end = report.output_samples - quiet_samples;
    require(quiet_samples >= 6ULL * p.sample_rate && report.quiet_start_sample == terminal_end,
            "Fast active FSK channel omitted scored quiet after terminal audio");
    const auto earliest_data_end=simulation_completion_guard_sample(p,report);
    require(earliest_data_end&&report.data_end_sample&&*earliest_data_end<*report.data_end_sample&&
            *report.data_end_sample<terminal_end,
            "Fast channel confused earliest DATA with delayed DATA or end of terminal audio");
    const auto split = static_cast<std::ptrdiff_t>(*report.data_end_sample);
    const auto past = static_cast<std::ptrdiff_t>(terminal_end);
    require(pcm.size() == terminal.size() &&
            !std::equal(pcm.begin(), pcm.begin() + split, terminal.begin()) &&
            std::equal(pcm.begin() + split, pcm.end(), terminal.begin() + split) &&
            std::any_of(pcm.begin() + split, pcm.begin() + past, [](float sample) { return sample != 0; }),
            "Fast channel allowed DATA influence past its modeled endpoint");
}

void selective_am_effects() {
    const auto p = profile(Channel::ssb);
    constexpr std::size_t signal_samples = 4 * 48000;
    SimulationSettings clean;
    clean.seed = 743;
    clean.noise_dbm_hz.reset();

    const auto render = [&](SimulationSettings settings, std::size_t block_size, double frequency = 1200.) {
        SimulationChannel channel(p, settings, tone(signal_samples, p.sample_rate, frequency));
        auto samples = collect(channel, block_size);
        const auto selective = settings.selective_slow_depth > 0 || settings.selective_fast_depth > 0;
        const auto expected_tail = selective ? channel.report().propagation_tail_samples : 0;
        const auto expected_quiet_start = signal_samples + expected_tail;
        require(channel.report().source_samples == signal_samples &&
                (selective ? expected_tail > 0 : expected_tail == 0) &&
                channel.report().quiet_start_sample == expected_quiet_start,
            "Fast selective-AM changed its finite source or propagation-tail boundary");
        require(samples.size() >= expected_quiet_start,
            "Fast selective-AM did not preserve its reported tail");
        require(std::all_of(samples.begin(), samples.end(), [](float value) { return std::isfinite(value); }),
            "Fast selective-AM emitted non-finite samples");
        const auto quiet = samples.begin() + static_cast<std::ptrdiff_t>(expected_quiet_start);
        require(std::all_of(quiet, samples.end(), [](float value) { return std::abs(value) < 1e-7f; }),
            "Fast selective-AM tail did not return to quiet");
        return samples;
    };

    const auto baseline = render(clean, 509);
    auto slow_settings = clean;
    slow_settings.selective_slow_depth = .65;
    const auto slow = render(slow_settings, 997);
    auto fast_settings = clean;
    fast_settings.selective_fast_depth = .65;
    const auto fast = render(fast_settings, 613);
    auto both_settings = slow_settings;
    both_settings.selective_fast_depth = .65;
    const auto both = render(both_settings, 4093);

    const ChannelAssumptions clean_receiver{};
    validate_receiver_assumptions(p, clean_receiver);
    require(receiver_assumptions_for_effects(p, both_settings, clean_receiver) == clean_receiver,
        "Fast selective-AM injection expanded clean receiver coverage");
    const auto declared = channel_assumptions(both_settings);
    require(declared.delay_ms == 0 && declared.doppler_hz == 0 &&
            declared.selective_slow_depth == 0 && declared.selective_fast_depth == 0,
        "Fast selective-AM injection leaked into receiver-declared channel assumptions");

    require(baseline != slow && baseline != fast && baseline != both,
        "Fast selective-AM controls did not independently alter simulated PCM");
    require(slow != fast && both != slow && both != fast,
        "Fast slow/fast selective-AM settings were not independent");

    const auto chunked = render(both_settings, 127);
    require(both == chunked, "Fast selective-AM changed across source read chunk boundaries");

    const auto low_clean = render(clean, 997, 700.);
    const auto high_clean = render(clean, 997, 2300.);
    const auto low_am = render(fast_settings, 997, 700.);
    const auto high_am = render(fast_settings, 997, 2300.);
    const auto projected_amplitude = [](const std::vector<float>& samples, double frequency) {
        constexpr std::size_t first = 48000, count = 24000;
        std::complex<double> sum{};
        for (std::size_t i = 0; i < count; ++i) {
            const auto phase = -2 * std::numbers::pi * frequency * static_cast<double>(first + i) / 48000.;
            sum += 2. * static_cast<double>(samples[first + i]) * std::polar(1., phase);
        }
        return std::abs(sum / static_cast<double>(count));
    };
    const auto low_gain = projected_amplitude(low_am, 700.) / projected_amplitude(low_clean, 700.);
    const auto high_gain = projected_amplitude(high_am, 2300.) / projected_amplitude(high_clean, 2300.);
    require(std::abs(low_gain - high_gain) > .01,
        "Fast selective-AM did not apply frequency-dependent gains to separated tones");
}

void gaussian_spread_continuity() {
    const auto p = profile(Channel::ssb);
    SimulationSettings config;
    config.seed = 712;
    config.noise_dbm_hz.reset();
    SimulationChannel off_fixed(p, config, impulse());
    config.spread_evolution = SpreadEvolution::gaussian;
    SimulationChannel off_gaussian(p, config, impulse());
    require(collect(off_fixed, 509) == collect(off_gaussian, 37),
        "Gaussian evolution changed the explicit spread-Off identity");

    config.delay_ms = 7;
    config.doppler_hz = 30;
    rejects_spread_before_source(p, config);
    config.spread_evolution = SpreadEvolution::fixed;
    rejects_spread_before_source(p, config);
}

void live_playback_excludes_synthetic_link_budget() {
    const auto p = profile(Channel::ssb);
    SimulationSettings config;
    config.seed = 711;

    auto varied = config;
    varied.transmit_watts = std::numeric_limits<double>::quiet_NaN();
    varied.path_loss_db = std::numeric_limits<double>::infinity();
    varied.noise_dbm_hz = std::numeric_limits<double>::infinity();
    validate(p, varied, ChannelPurpose::live_playback);

    SimulationChannel ordinary(p, config, impulse(), ChannelPurpose::live_playback);
    SimulationChannel ignored(p, varied, impulse(), ChannelPurpose::live_playback);
    const auto clean_playback = collect(ordinary, 73);
    require(clean_playback == collect(ignored, 127),
        "Live waveform depended on ignored transmit power, synthetic path loss or receiver noise");
    for (const auto* channel : {&ordinary, &ignored}) {
        const auto& report = channel->report();
        require(!report.link_budget_applied && !report.cn0_db_hz && report.noise_variance == 0 &&
                report.received_power_dbm == 0,
            "Live playback published a synthetic receiver link budget");
    }
    require(ordinary.report().propagation_tail_samples == 0 &&
            ordinary.report().quiet_start_sample == ignored.report().quiet_start_sample &&
            ordinary.report().spread_delay_ms == 0 && ordinary.report().spread_doppler_hz == 0,
        "Live playback changed the effects-Off tail or quiet timing");

    auto off = config;
    off.delay_ms = 0;
    off.doppler_hz = 0;
    auto physical = off;
    physical.transmit_watts = 1e12;
    physical.path_loss_db = -1000;
    physical.noise_dbm_hz.reset();
    SimulationChannel baseline(p, off, impulse(), ChannelPurpose::live_playback);
    SimulationChannel no_link_budget(p, physical, impulse(), ChannelPurpose::live_playback);
    require(collect(baseline, 89) == collect(no_link_budget, 89),
        "Live effects-Off PCM changed with irrelevant physical-link fields");

    SimulationChannel software_noise(p, config, impulse());
    require(software_noise.report().link_budget_applied && software_noise.report().cn0_db_hz &&
            software_noise.report().noise_variance > 0,
        "Receiver simulation stopped applying its declared receiver noise");
}

void expected_test_noise() {
    struct Case { Channel channel; double snr, playback_gain; ChannelPurpose purpose; };
    const std::array cases{
        Case{Channel::wire,36.,1.,ChannelPurpose::receiver_simulation},
        Case{Channel::ssb,-10.,1.75,ChannelPurpose::live_playback},
    };
    for (const auto& fixture : cases) {
        const auto p = profile(fixture.channel);
        const auto bandwidth = expected_snr_reference_band(fixture.channel).bandwidth_hz();
        SimulationSettings config;
        config.seed = 1729;
        config.noise_dbm_hz.reset();
        config.expected_noise_snr_db = fixture.snr;
        SimulationChannel first(p, config, impulse(), fixture.purpose, {}, fixture.playback_gain);
        SimulationChannel second(p, config, impulse(), fixture.purpose, {}, fixture.playback_gain);
        const auto samples = collect(first,137);
        const auto other_samples = collect(second,4096);
        const auto& report = first.report();
        require(report.expected_noise_snr_db == fixture.snr && report.noise_variance == 0 && !report.cn0_db_hz,
            "Fast Expected test noise changed the configured link-budget noise or its declared SNR");
        require(samples.size() == other_samples.size() && samples != other_samples && report.quiet_start_sample &&
                report.quiet_start_sample == second.report().quiet_start_sample,
            "Fast test noise reused a stream or changed the sampled source and quiet schedule");
        const auto output_signal_power = report.nominal_signal_power * report.expected_noise_mix_gain *
            report.expected_noise_mix_gain;
        const auto in_band_noise = report.expected_noise_variance * bandwidth / (.5 * p.sample_rate);
        require(std::abs(10. * std::log10(output_signal_power / in_band_noise) - fixture.snr) < 1.e-10,
            "Fast Expected test noise was not calibrated in the named reference bandwidth");
        if (fixture.purpose == ChannelPurpose::live_playback) {
            require(report.expected_noise_mix_gain < 1. && std::ranges::all_of(samples,[&](float sample) {
                return std::abs(sample) * fixture.playback_gain < 1.;
            }),"Fast low-SNR test mix overflowed PCM at the selected playback gain");
        } else require(report.expected_noise_mix_gain == 1.,"Fast software test mix applied physical headroom");

        // The delayed path is Off, leaving an independent uniform sequence
        // in this observed no-signal window. Tolerances are ample for > 250k
        // samples without revealing or fixing the cryptographic seed.
        const auto quiet = std::span(samples).subspan(*report.quiet_start_sample);
        const auto [mean, energy, lag] = [&] {
            double sum=0., power=0., adjacent=0.;
            float previous=0;
            for (const auto sample : quiet) {
                sum += sample;
                power += static_cast<double>(sample) * sample;
                adjacent += static_cast<double>(sample) * previous;
                previous = sample;
            }
            const auto count = static_cast<double>(quiet.size());
            return std::array{sum / count, power / count, adjacent / count};
        }();
        require(std::abs(mean) < .015 * std::sqrt(report.expected_noise_variance) &&
                std::abs(energy / report.expected_noise_variance - 1.) < .025 &&
                std::abs(lag) < .015 * report.expected_noise_variance,
            "Fast Expected test noise failed its measured mean, power or white lag-one check");
    }

    auto config = SimulationSettings{};
    config.noise_dbm_hz.reset();
    config.expected_noise_snr_db = std::numeric_limits<double>::quiet_NaN();
    bool rejected=false;
    try { SimulationChannel channel(profile(Channel::wire),config,impulse()); }
    catch(const Error& error) {
        rejected=std::string_view(error.what()).find("Expected test noise")!=std::string_view::npos;
    }
    require(rejected,"Fast Expected test noise accepted a nonfinite named SNR");
}

double low_to_high_noise_power(std::span<const float> samples) {
    // Both calibrated 48 kHz routes have low-frequency excess. Reject
    // drift far below the modem band with short, tapered projections.
    constexpr std::size_t width = 480;
    constexpr std::array bins{6, 8, 10, 60, 72, 90};
    std::array<double,2> power{};
    for (std::size_t band = 0; band < bins.size(); ++band) {
        std::array<std::complex<double>,width> basis;
        for (std::size_t i = 0; i < width; ++i) {
            const double phase = 2 * std::numbers::pi * static_cast<double>(i) / width;
            basis[i] = std::polar(.5 - .5 * std::cos(phase), phase * bins[band]);
        }
        for (std::size_t position = 0; position + width <= samples.size(); position += width) {
            const auto aperture = samples.subspan(position,width);
            std::complex<double> projection{};
            for (std::size_t i = 0; i < width; ++i)
                projection += static_cast<double>(aperture[i]) * basis[i];
            power[band / 3] += std::norm(projection);
        }
    }
    return power[0] / power[1];
}

void audio_cable_calibration_contract() {
    const auto p = profile(Channel::wire);
    const auto calibration = audio_cable_calibration();
    SimulationSettings cable;
    cable.seed = 11883;
    cable.transmit_watts = calibration.transmit_watts;
    cable.path_loss_db = calibration.path_loss_db;
    cable.noise_dbm_hz = calibration.noise_dbm_hz;
    cable.front_end = SimulationFrontEnd::measured_audio_cable;
    cable.noise_spectrum = NoiseSpectrum::audio_cable;
    const double signal_gain = std::sqrt(cable.transmit_watts) * std::pow(10., -cable.path_loss_db / 20.);
    const auto mean_square = [](std::span<const float> samples) {
        return std::accumulate(samples.begin(), samples.end(), 0., [](double power, float value) {
            return power + static_cast<double>(value) * value;
        }) / static_cast<double>(samples.size());
    };

    auto no_noise = cable;
    no_noise.noise_dbm_hz.reset();
    auto converted = p;
    converted.sample_rate = 44100;
    constexpr std::size_t tone_samples = 22050;
    constexpr double amplitude = .125;
    SimulationChannel whole(converted, no_noise, tone(tone_samples,converted.sample_rate,1200.,amplitude),
        ChannelPurpose::receiver_simulation, tone_samples / 2);
    SimulationChannel chunked(converted, no_noise, tone(tone_samples,converted.sample_rate,1200.,amplitude),
        ChannelPurpose::receiver_simulation, tone_samples / 2);
    const auto signal = collect(whole, 4096);
    require(signal == collect(chunked, 137), "Cable response changed with sample block boundaries");
    const auto& report = whole.report();
    require(report.link_budget_applied && report.front_end == cable.front_end &&
            report.noise_spectrum == cable.noise_spectrum &&
            std::abs(report.signal_gain - signal_gain) < 1e-12 && report.noise_variance == 0.,
            "Cable simulation did not use its calibrated receive gain and Noise Off");
    const auto measured_gain = std::sqrt(2 * mean_square(std::span(signal).subspan(8820,8820))) / amplitude;
    require(std::abs(measured_gain / signal_gain - 1.) < .02,
            "Cable mid-band tone did not match the measured front-end gain");
    require(report.data_end_sample && report.propagation_tail_samples > 0 &&
            *report.data_end_sample == tone_samples / 2 + report.propagation_tail_samples &&
            report.quiet_start_sample == tone_samples + report.propagation_tail_samples &&
            signal.size() == *report.quiet_start_sample + end_silence_samples(converted),
            "Cable response lost the finite DATA support or nominal receive tail");
    SimulationChannel upper_band(converted, no_noise, tone(tone_samples,converted.sample_rate,20000.,amplitude));
    const auto upper = collect(upper_band, 701);
    const auto upper_gain = std::sqrt(2 * mean_square(std::span(upper).subspan(8820,8820))) / amplitude;
    require(upper_gain < .25 * measured_gain, "Cable 44.1 kHz conversion did not reproduce the measured rolloff");

    auto ideal = cable;
    ideal.front_end = SimulationFrontEnd::ideal;
    ideal.noise_spectrum = NoiseSpectrum::flat;
    SimulationChannel live_cable(p, cable, impulse(), ChannelPurpose::live_playback);
    SimulationChannel live_ideal(p, ideal, impulse(), ChannelPurpose::live_playback);
    require(collect(live_cable, 37) == collect(live_ideal, 701) &&
            !live_cable.report().link_budget_applied && live_cable.report().noise_variance == 0. &&
            live_cable.report().signal_gain == 1.,
            "The calibrated receiver environment changed Live loopback playback");

    constexpr std::size_t variance_aperture = 1536000;
    constexpr std::size_t warmup = 9600;
    const auto silence = [](std::span<std::complex<float>>) { return std::size_t{0}; };
    const auto reference = [&](const Profile& profile, const SimulationSettings& settings, std::size_t block,
                               std::size_t aperture) {
        SimulationChannel channel(profile, settings, silence);
        channel.reserve_quiet_observation(aperture + warmup);
        auto samples = collect(channel, block);
        const auto& quiet_report = channel.report();
        require(quiet_report.quiet_start_sample && quiet_report.noise_variance > 0.,
                "Cable receiver did not produce its modeled quiet noise");
        require(samples.size() >= *quiet_report.quiet_start_sample + aperture + warmup,
                "Cable noise interrupted the observed quiet tail");
        return std::pair{std::move(samples), quiet_report};
    };
    const auto [noise, noise_report] = reference(p, cable, 137, variance_aperture);
    const auto [repeat, repeat_report] = reference(p, cable, 4096, variance_aperture);
    require(noise.size() == repeat.size() && noise != repeat &&
            noise_report.noise_variance == repeat_report.noise_variance &&
            noise_report.quiet_start_sample == repeat_report.quiet_start_sample,
            "Cable noise reused a stream or changed the quiet schedule on replay");
    auto narrow = profile(Channel::ssb);
    const auto [other, other_report] = reference(narrow, cable, 4096, 230400);
    require(noise_report.noise_variance == other_report.noise_variance,
            "Cable quiet noise depended on waveform amplitude");
    const auto noise_power = mean_square(std::span(noise).last(variance_aperture));
    const auto repeat_power = mean_square(std::span(repeat).last(variance_aperture));
    // Very low frequency noise dominates the unweighted RMS and supplies
    // far fewer independent observations than the PCM count suggests.
    require(std::abs((noise_power + repeat_power) / (2. * noise_report.noise_variance) - 1.) < .35,
            "Cable measured noise variance disagreed with its stationary PCM model");
    narrow.sample_rate = 44100;
    const auto [lower_rate, lower_report] = reference(narrow, cable, 701, variance_aperture);
    require(std::abs(mean_square(std::span(lower_rate).last(variance_aperture)) / lower_report.noise_variance - 1.) < .45,
            "Cable measured noise power at 44.1 kHz disagreed with its report");

    auto flat = cable;
    flat.noise_spectrum = NoiseSpectrum::flat;
    const auto [flat_noise, flat_report] = reference(p, flat, 701, 230400);
    const auto flat_density = std::pow(10., (calibration.noise_dbm_hz - 30.) / 10.);
    require(std::abs(flat_report.noise_variance / (flat_density * p.sample_rate / 2.) - 1.) < 1e-12 &&
            std::abs(low_to_high_noise_power(std::span(flat_noise).last(230400)) - 1.) < .17 &&
            low_to_high_noise_power(std::span(noise).last(230400)) > 1.3,
            "Cable noise shaping was absent or changed the flat PCM noise reference");

    auto expected = cable;
    const double bandwidth = expected_snr_reference_band(p.channel).bandwidth_hz();
    const double received_nominal = noise_report.nominal_signal_power * signal_gain * signal_gain;
    const double quiet_in_band_if_flat = noise_report.noise_variance * bandwidth / (.5 * p.sample_rate);
    // Give both noise sources similar power so replacing either one is observable.
    expected.expected_noise_snr_db = 10 * std::log10(received_nominal / quiet_in_band_if_flat);
    const auto [mixed, mixed_report] = reference(p, expected, 4096, variance_aperture);
    const double expected_in_band = mixed_report.expected_noise_variance * bandwidth / (.5 * p.sample_rate);
    const double mixed_power = mean_square(std::span(mixed).last(variance_aperture));
    require(mixed_report.noise_variance == noise_report.noise_variance &&
            mixed_report.expected_noise_snr_db == expected.expected_noise_snr_db &&
            std::abs(10 * std::log10(received_nominal / expected_in_band) - *expected.expected_noise_snr_db) < 1e-10 &&
            std::abs(mixed_power / (mixed_report.noise_variance + mixed_report.expected_noise_variance) - 1.) < .25,
            "Expected SNR did not remain a separate additive noise at the calibrated receive level");
}

void speakers_microphone_calibration_contract() {
    const auto p = profile(Channel::acoustic_short);
    const auto calibration = speakers_microphone_calibration();
    SimulationSettings room;
    room.seed = 11884;
    room.transmit_watts = calibration.transmit_watts;
    room.path_loss_db = calibration.path_loss_db;
    room.noise_dbm_hz = calibration.noise_dbm_hz;
    room.front_end = SimulationFrontEnd::measured_speakers_microphone;
    room.noise_spectrum = NoiseSpectrum::speakers_microphone;
    const double gain = std::sqrt(room.transmit_watts) * std::pow(10., -room.path_loss_db / 20.);

    auto clean = room;
    clean.noise_dbm_hz.reset();
    auto attenuated = clean;
    attenuated.transmit_watts /= 4.;
    constexpr std::size_t source_samples = 3067;
    constexpr std::size_t data_end = 1231;
    double duration_48k = 0;
    for (const auto rate : {48000U, 44100U}) {
        // The single-carrier profile also admits the 44.1 kHz frontend path.
        auto test_profile = rate == 48000 ? p : profile(Channel::wire);
        test_profile.sample_rate = rate;
        const auto source = [&] { return tone(source_samples, rate, 1200., .125); };
        SimulationChannel whole(test_profile, clean, source(), ChannelPurpose::receiver_simulation, data_end);
        SimulationChannel split(test_profile, clean, source(), ChannelPurpose::receiver_simulation, data_end);
        SimulationChannel lower(test_profile, attenuated, source());
        std::array<float, 251> prefix{};
        require(split.read(prefix) == prefix.size() && !split.report().data_end_sample &&
                !split.report().earliest_data_end_sample && !split.report().quiet_start_sample,
                "Room channel published a DATA or quiet endpoint before observing it");
        const auto signal = collect(whole, 4096);
        auto divided = collect(split, 317);
        divided.insert(divided.begin(), prefix.begin(), prefix.end());
        const auto quieter = collect(lower, 1024);
        const auto& report = whole.report();
        require(report.front_end == room.front_end && report.noise_spectrum == room.noise_spectrum &&
                std::abs(report.signal_gain / gain - 1.) < 1e-12 && report.noise_variance == 0. &&
                std::abs(report.received_power_dbm - (30. + 10. * std::log10(gain * gain * report.nominal_signal_power))) < 1e-10,
                "Room receiver did not use its calibrated PCM link budget and Noise Off");
        require(report.propagation_tail_samples > 0 && report.earliest_data_end_sample == data_end &&
                report.data_end_sample == data_end + report.propagation_tail_samples &&
                report.quiet_start_sample == source_samples + report.propagation_tail_samples &&
                signal.size() == *report.quiet_start_sample + end_silence_samples(test_profile) &&
                report.quiet_start_sample == split.report().quiet_start_sample &&
                report.data_end_sample == split.report().data_end_sample &&
                signal.size() == divided.size() && signal.size() == quieter.size(),
                "Room convolution lost bounded DATA support or changed the sampled quiet schedule");
        const auto tail = std::span(signal).subspan(source_samples, report.propagation_tail_samples);
        const auto quiet = std::span(signal).subspan(*report.quiet_start_sample);
        const double tolerance = 1.e-6 * gain;
        require(std::ranges::any_of(tail, [&](float sample) { return std::abs(sample) > tolerance; }) &&
                std::ranges::all_of(quiet, [&](float sample) { return std::abs(sample) < tolerance; }),
                "Room response omitted the acoustic tail or leaked past the quiet boundary");
        for (std::size_t i = 0; i < signal.size(); ++i)
            require(std::abs(signal[i] - divided[i]) < tolerance && std::abs(signal[i] / 2. - quieter[i]) < tolerance,
                    "Room response changed with PCM block size or ignored transmit power");
        if (rate == 48000) {
            duration_48k = static_cast<double>(report.propagation_tail_samples) / rate;
        } else {
            // The cable fixture supplies the shared conversion-filter support.
            // The room adds its rate-scaled acoustic response on top of it.
            auto conversion = clean;
            conversion.front_end = SimulationFrontEnd::measured_audio_cable;
            const SimulationChannel conversion_only(test_profile, conversion, impulse());
            const auto conversion_tail = conversion_only.report().propagation_tail_samples;
            require(conversion_tail > 0 && report.propagation_tail_samples > conversion_tail,
                    "Room frontend omitted the converter or acoustic support at 44.1 kHz");
            const auto duration = static_cast<double>(report.propagation_tail_samples - conversion_tail) / rate;
            require(std::abs(duration - duration_48k) < .00025,
                    "Room impulse support was not scaled for 44.1 kHz audio");
        }
    }

    SimulationChannel live_room(p, room, impulse(), ChannelPurpose::live_playback);
    SimulationChannel live_ideal(p, SimulationSettings{}, impulse(), ChannelPurpose::live_playback);
    require(collect(live_room, 509) == collect(live_ideal, 1024) &&
            !live_room.report().link_budget_applied && live_room.report().noise_variance == 0. &&
            live_room.report().signal_gain == 1., "Room calibration changed Live loopback playback");

    auto flat = room;
    flat.noise_spectrum = NoiseSpectrum::flat;
    const SimulationChannel flat_probe(p, flat, impulse());
    const double flat_variance = .5 * p.sample_rate * std::pow(10., (calibration.noise_dbm_hz - 30.) / 10.);
    require(std::abs(flat_probe.report().noise_variance / flat_variance - 1.) < 1e-12,
            "Room noise density was not anchored to absolute receiver PCM");

    constexpr std::size_t aperture = 192000;
    const auto capture_quiet = [&](const SimulationSettings& settings, std::size_t block) {
        auto silence = [](std::span<std::complex<float>>) { return std::size_t{0}; };
        SimulationChannel channel(p, settings, silence);
        channel.reserve_quiet_observation(aperture);
        auto samples = collect(channel, block);
        const auto& report = channel.report();
        require(report.quiet_start_sample && samples.size() >= *report.quiet_start_sample + aperture,
                "Room channel lost the sampled quiet observation");
        return std::pair{std::move(samples), report};
    };
    const auto [ambient, ambient_report] = capture_quiet(room, 1024);
    const auto [repeat, repeat_report] = capture_quiet(room, 701);
    require(ambient != repeat && ambient_report.quiet_start_sample == repeat_report.quiet_start_sample &&
            ambient_report.noise_variance > flat_variance && ambient_report.noise_variance == repeat_report.noise_variance &&
            ambient_report.cn0_db_hz && !ambient_report.expected_noise_snr_db,
            "Room noise reused its randomness or changed the quiet or Expected noise settings");
    require(low_to_high_noise_power(std::span(ambient).last(aperture)) > 6.,
            "Room calibration lost the measured in-band low-frequency noise excess");

    const double bandwidth = expected_snr_reference_band(p.channel).bandwidth_hz();
    const double nominal_received = ambient_report.nominal_signal_power * gain * gain;
    const auto mean_square = [](std::span<const float> samples) {
        const auto observed = samples.last(aperture);
        return std::inner_product(observed.begin(), observed.end(), observed.begin(), 0.) / observed.size();
    };
    auto with_expected = room;
    const double expected_variance = ambient_report.noise_variance;
    with_expected.expected_noise_snr_db = 10. * std::log10(nominal_received * .5 * p.sample_rate /
        (expected_variance * bandwidth));
    const auto [mixed, mixed_report] = capture_quiet(with_expected, 1024);
    require(mixed_report.expected_noise_snr_db == with_expected.expected_noise_snr_db &&
            mixed_report.noise_variance == ambient_report.noise_variance &&
            std::abs(mixed_report.expected_noise_variance / expected_variance - 1.) < 1e-10 &&
            std::abs(mean_square(mixed) / (mixed_report.noise_variance + expected_variance) - 1.) < .35,
            "Room ambient and Expected noise did not add independently at the calibrated receive level");
}

void continuous_noise_and_oscillators() {
    auto p = profile(Channel::ssb);
    SimulationSettings config;
    config.seed = 701;
    config.baseband_ppm = 100;
    // Nonzero channel-continuity stress inside the exercised receiver phase
    // envelope, even at margin three. This is not a phase-tolerance trial.
    config.baseband_phase_rad_sqrt_s = .1 * std::numbers::pi / 180.;
    config.shared_reference = true;
    config.shift_hz = 1e6;
    config.margin = 3;
    bool rejected=false;
    try { validate(p,config); }
    catch(const Error& error) {
        const std::string_view message(error.what());
        rejected=message.find("receiver assumptions exceed")!=std::string_view::npos&&
            message.find("300.")!=std::string_view::npos&&message.find(" Hz")!=std::string_view::npos;
    }
    require(rejected,"Fast simulation did not reject and report the oversized common oscillator bound");
    // Keep the SSB rejection above. Exercise the channel's continuity and
    // shared-reference physics on the existing tracked wire envelope instead;
    // fixed SSB no longer admits the historical broad common-CFO search.
    p=profile(Channel::wire);p.constellation=4;
    config.shift_hz = 50e3; // 15 Hz RF bound after the declared margin.
    SimulationChannel first(p, config, impulse());
    SimulationChannel second(p, config, impulse());
    const auto whole = collect(first, 4096);
    const auto fragments = collect(second, 137);
    require(whole == fragments, "Fast channel state changed across callback boundaries");
    const auto& report = first.report();
    require(report.cn0_db_hz && std::abs(*report.cn0_db_hz - 90.0205999132796) < 1e-10,
            "Fast link budget changed its watts/path loss/noise density convention");
    auto higher_loss = config;
    higher_loss.path_loss_db += 10;
    SimulationChannel receiver_noise(p, higher_loss, impulse());
    require(receiver_noise.report().cn0_db_hz &&
            std::abs(*receiver_noise.report().cn0_db_hz - (*report.cn0_db_hz - 10)) < 1e-10 &&
            std::abs(receiver_noise.report().noise_variance / report.noise_variance - 10) < 1e-10,
        "Simulation path loss did not raise normalized receiver noise independently at the receive boundary");
    require(report.shift_error_hz != 0 &&
            std::abs(report.shift_error_hz - config.shift_hz * report.sample_clock_error_ppm * 1e-6) < 1e-12,
            "Fast shared oscillator must use the same fractional reference at RF and baseband");
    require(std::abs(report.clock_bound_ppm-300.0150007500375)<1e-10 &&
            report.spread_delay_ms == 0 && report.spread_doppler_hz == 0,
            "Fast margin changed the clean oscillator or spread-Off envelope");
    require(report.quiet_start_sample && *report.quiet_start_sample > 1 + report.propagation_tail_samples,
            "Fast clock interpolation filter did not drain before quiet scoring");
    const auto quiet = std::span(whole).subspan(*report.quiet_start_sample);
    const auto energy = std::accumulate(quiet.begin(), quiet.end(), 0.,
        [](double sum, float sample) { return sum + static_cast<double>(sample) * sample; });
    require(quiet.size() == end_silence_samples(p) &&
            std::abs(energy / (quiet.size() * report.noise_variance) - 1) < .025,
            "Fast selected noise must continue at the modeled variance during physical silence");

    config.shift_ppm = 1;
    config.shift_phase_rad_sqrt_s = .5;
    config.shared_reference = false;
    config.shift_hz = 0;
    SimulationChannel off(p, config, impulse());
    const auto shift_disabled = collect(off, 1024);
    config.shift_ppm = config.shift_phase_rad_sqrt_s = 0;
    SimulationChannel unused(p, config, impulse());
    require(off.report().shift_error_hz == 0 && shift_disabled == collect(unused, 1024),
            "Zero shift frequency must disable both shift oscillator offset and phase diffusion");
}

void measured_clock_and_shift() {
    auto p = profile(Channel::wire);p.constellation=4;
    SimulationSettings config;
    config.noise_dbm_hz.reset();
    config.baseband_ppm = 100;
    config.shift_hz = 200e3; // 20 Hz RF bound inside the tracked wire envelope.
    config.shared_reference = true;
    config.seed = 702;
    const double step = 2 * std::numbers::pi * p.carrier_hz / p.sample_rate;
    SimulationChannel channel(p, config, [step, index=std::uint64_t{0}](std::span<std::complex<float>> output) mutable {
        for (auto& sample : output) sample = static_cast<std::complex<float>>(std::polar(.1, step * index++));
        return output.size();
    });
    std::vector<float> pcm(p.sample_rate);
    require(channel.read(pcm) == pcm.size(), "Fast clock and shift fixture lost samples");
    double first = 0, last = 0;
    unsigned crossings = 0;
    for (std::size_t i = 100; i < pcm.size(); ++i) {
        if (pcm[i-1] <= 0 && pcm[i] > 0) {
            const double index = i - 1 - static_cast<double>(pcm[i-1]) / (pcm[i] - pcm[i-1]);
            if (!crossings++) first = index;
            last = index;
        }
    }
    require(crossings > 100, "Fast clock and shift fixture did not emit an audio tone");
    const auto measured = (crossings - 1.) * p.sample_rate / (last - first);
    const auto& report = channel.report();
    const auto expected = p.carrier_hz * (1 + report.sample_clock_error_ppm * 1e-6) + report.shift_error_hz;
    require(report.shift_error_hz!=0 && std::abs(measured - expected) < .01 &&
            std::abs(measured - p.carrier_hz) > .1,
            "Fast clock/shift error was not realized at the predicted audio frequency");
}

SimulationSettings typical_ssb_effects() {
    SimulationSettings channel;
    channel.seed = 417;
    channel.delay_ms = 1.;
    channel.doppler_hz = .5;
    channel.baseband_ppm = 100.;
    channel.baseband_phase_rad_sqrt_s = .5 * std::numbers::pi / 180.;
    channel.transmit_watts = 1.;
    channel.path_loss_db = 149.99788758288;
    channel.noise_dbm_hz = -173.8;
    return channel;
}

void encrypted_session(bool spread = false) {
    Settings settings;
    settings.profile = profile(Channel::ssb);
    settings.device.clear();
    settings.key = fast_test::key(Bytes(32, 0x64));
    settings.simulation.emplace();
    settings.simulation->seed = 702;
    if (spread) {
        settings.simulation = typical_ssb_effects();
        settings.expected_snr_db = 20.;
        const auto selected = spread_qpsk_profile(Channel::ssb, channel_assumptions(*settings.simulation));
        require(selected && selected->symbol_rate == 250., "Fast simulation could not select tracked SSB QPSK");
        settings.profile = *selected;
        // Verify Session config adds actual training for injected spread.
        settings.profile.extended_training = false;
    }
    Session session;
    session.configure(settings);
    const std::string message = "Encrypted Fast simulation\nExact bytes";
    session.transmit_text(message);
    // The complete protected waveforms share the receiver budget with other
    // Fast CTest jobs. This deadline bounds the functional fixture.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
    Snapshot result;
    do {
        result = session.poll();
        if (result.active) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    } while (result.active && std::chrono::steady_clock::now() < deadline);
    if (!result.complete) std::cerr << result.status << ", spread=" << spread
        << ", intervals=" << result.intervals << ", active=" << result.active << '\n';
    require(!result.active && result.simulated && result.complete && result.physical_complete &&
            result.encrypted && result.authenticated && result.file,
            "Fast simulated receive did not complete and authenticate the protected source");
    require(result.receiver_backend=="standard-ssb"&&result.simulation&&
            result.simulation->earliest_data_end_sample&&result.physical_completion_input_tick&&
            *result.physical_completion_input_tick>=*result.simulation->earliest_data_end_sample&&
            *result.physical_completion_input_tick<*result.simulation->earliest_data_end_sample+2ULL*settings.profile.sample_rate,
            "Fast simulated receive failed to complete promptly after the terminal");
    require(std::ranges::equal(result.file->bytes(), message), "Fast simulation changed the authenticated text");
    if (spread) {
        auto effective = settings.profile;
        effective.extended_training = true;
        require(result.simulation->source_samples >= simulation_source_data_end_sample(effective,2*cycle_intervals(effective)),
            "Fast simulation omitted extended training for injected spread");
    }
}

void ssb_diffuse_terminal(SimulationSettings effects=typical_ssb_effects(),double rate=250.) {
    const auto assumptions=channel_assumptions(effects);
    const auto selected=spread_qpsk_profile(Channel::ssb,assumptions);
    require(selected&&selected->symbol_rate==rate,"Diffuse terminal fixture lost its tracked 4-QAM profile");
    auto p=*selected;
    p.extended_training=true;
    const WaveformSettings waveform{fast_test::sequence_key(),effects.seed,{},fast::detail::WireNonce{0x6c,0x74}};
    const auto terminal_tick=static_cast<std::uint64_t>(
        (preamble_symbols(p)+total_interval_symbols(p,1))*p.sample_rate/p.symbol_rate);
    for(const bool omit:{false,true}) {
        bool have_source=true;
        Transmitter tx(p,[&](std::span<std::uint8_t> bits) {
            if(!have_source)return false;
            have_source=false;
            for(std::size_t i=0;i<bits.size();++i)bits[i]=(i^(i>>7))&1;
            return true;
        },{},waveform);
        std::uint64_t emitted=0;
        SimulationChannel channel(p,effects,[&](std::span<std::complex<float>> output) {
            const auto n=tx.read_analytic(output);
            if(omit)for(std::size_t i=0;i<n;++i)
                if(emitted+i>=terminal_tick)output[i]={};
            emitted+=n;
            return n;
        },ChannelPurpose::receiver_simulation,simulation_source_data_end_sample(p,1));
        std::size_t received=0;
        Receiver rx(p,ValidatedIntervalSink([&](std::span<const float>,bool) {
            ++received;
            return std::optional<ValidatedCapacityCycle>{};
        }),{},{},{},assumptions,{},ReceiverInputModel::unknown,waveform);
        std::array<float,16381> block{};
        while(const auto n=channel.read(block)) {
            rx.push(std::span(block).first(n));
            if(rx.progress().physical_complete)break;
        }
        rx.finish();
        require(rx.progress().acquired&&received==1,"Diffuse terminal fixture lost its original DATA interval");
        require(rx.progress().physical_complete==!omit,
            omit?"Diffuse SSB completed without an addressed terminal":"Diffuse SSB withheld a valid terminal");
        if(!omit) {
            const auto data_end=simulation_completion_guard_sample(p,channel.report());
            const auto end=rx.physical_completion_input_tick();
            require(data_end&&end&&*end>=*data_end&&*end<*data_end+2ULL*p.sample_rate,
                "Diffuse SSB did not promptly complete from its verified terminal");
        }
    }
}

void ssb_common_first_marker() {
    SimulationSettings effects;
    effects.seed=821591;
    effects.doppler_hz=1.;
    effects.delay_ms=2.;
    effects.baseband_ppm=100.;
    effects.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
    effects.shift_hz=7.074e6;
    effects.transmit_watts=1.;
    effects.noise_dbm_hz=-173.8;
    effects.path_loss_db=30.-*effects.noise_dbm_hz-20.-10.*std::log10(2400.);
    const auto assumptions=channel_assumptions(effects);
    auto p=resolve_snr_preset(Channel::ssb,20.,assumptions).profile;
    require(p.symbol_rate==175.&&p.constellation==4U,"HF Common marker fixture lost its tracked geometry");
    const fast::detail::SingleCarrierSchedule schedule(p);
    const auto training=preamble_symbols(p);
    const auto radius=fast::detail::single_carrier_pulse_radius(p);
    const double samples_per_symbol=p.sample_rate/p.symbol_rate;
    const auto limit=static_cast<std::size_t>(std::ceil((training+schedule.marker_span+3.*radius)*samples_per_symbol));
    const fast::detail::RrcPulseTable pulse(p.rolloff,radius);
    const auto key=std::optional<Crypto>(fast_test::sequence_key());
    const fast::detail::WireNonce nonce{0x82,0x15,0x91};
    const WaveformSettings waveform{key,821591,{},nonce};
    const auto data_context=fast::detail::WaveformContext(p,waveform,*waveform.epoch).with_nonce(nonce);
    std::array<std::complex<double>,sync_symbols> delta{};
    // Retain the timing half of the marker and replace its two independent
    // verification words with a different legal QPSK sequence.
    for(std::size_t i=delta.size()/2;i<delta.size();++i) {
        std::uint32_t random=static_cast<std::uint32_t>(i)^0x231821U;
        random*=0x85ebca6bU;
        random^=random>>16;
        delta[i]=fast::detail::square_qam_point(4,(random>>19)&3)-schedule.position(0,i,&data_context).known_value;
    }
    Bytes source(1270);
    std::mt19937 source_rng(733521);
    for(auto& byte:source)byte=static_cast<std::uint8_t>(source_rng());
    for(const bool decoy:{false,true}) {
        auto encoder=fast::testing::deterministic_encoder(p,key,byte_source(source),417,SourceEncoding::raw);
        Transmitter tx(p,[&](auto bits){return encoder.next_interval(bits);},{},waveform);
        std::size_t emitted=0;
        SimulationChannel channel(p,effects,[&](std::span<std::complex<float>> samples) {
            const auto count=tx.read_analytic(samples);
            if(decoy)for(std::size_t i=0;i<count;++i) {
                const auto time=double(emitted+i)/samples_per_symbol-training-radius;
                if(time< -radius||time>=delta.size()+radius)continue;
                const auto first=static_cast<std::size_t>(std::max(0.,std::ceil(time-radius)));
                const auto past=static_cast<std::size_t>(std::min(double(delta.size()),std::floor(time+radius)+1.));
                std::complex<double> correction{};
                for(std::size_t k=first;k<past;++k)correction+=delta[k]*pulse(time-k);
                const auto phase=2.*std::numbers::pi*p.carrier_hz*(emitted+i)/p.sample_rate;
                samples[i]+=static_cast<std::complex<float>>(correction*std::polar(p.amplitude,phase));
            }
            emitted+=count;
            return count;
        });
        Receiver rx(p,ValidatedIntervalSink([](std::span<const float>,bool) {
            return std::optional<ValidatedCapacityCycle>{};
        }),{},{},{},assumptions,{},ReceiverInputModel::unknown,waveform);
        std::array<float,4031> pcm{};
        std::size_t consumed=0;
        while(consumed<limit) {
            const auto count=channel.read(std::span(pcm).first(std::min(pcm.size(),limit-consumed)));
            require(count!=0,"HF Common fell short of its first-marker fixture");
            rx.push(std::span(pcm).first(count));
            consumed+=count;
        }
        require(rx.progress().acquired!=decoy,decoy?
            "HF Common acquired a timing-only marker without its independent verification words":
            "HF Common missed the first dispersed marker in the 821591 reference");
        rx.finish();
        require(!rx.progress().physical_complete,"HF Common marker capture declared a physical finish");
    }
}

void cancel_simulation() {
    Settings settings;
    settings.profile = profile(Channel::ssb);
    settings.profile.ldpc_frame_bits = 64800;
    settings.profile.symbol_rate = 64;
    settings.profile.interleave_depth = 1;
    settings.device.clear();
    settings.simulation.emplace();
    settings.simulation->seed = 703;
    settings.simulation->noise_dbm_hz.reset();
    Session session;
    session.configure(settings);
    session.transmit_text("Cancelled Fast simulation");
    const auto start_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    Snapshot result;
    do {
        result = session.poll();
        if (!result.active || (result.simulation && result.simulation->output_samples != 0)) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    } while (std::chrono::steady_clock::now() < start_deadline);
    require(result.active && result.simulated && result.simulation && result.simulation->output_samples != 0,
            "Fast cancellation fixture did not start producing samples");
    session.cancel();
    session.close();
    const auto close_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!session.ready_to_close() && std::chrono::steady_clock::now() < close_deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    result = session.poll();
    require(session.ready_to_close() && result.cancelled && !result.physical_complete && !result.complete && !result.file,
            "Cancelling Fast simulation manufactured a physical or authenticated completion");
}

void public_receiver_dispatch() {
    auto p=profile(Channel::ssb);
    std::stop_source stop;
    std::size_t input_points=0;
    const ValidatedIntervalSink sink=[](std::span<const float>,bool) -> std::optional<ValidatedCapacityCycle> {
        throw std::runtime_error("Quiet or stopped Fast receiver emitted a coding interval");
    };
    Receiver modeled(p,sink,{},[&](std::complex<float>) {
        if(++input_points==1)throw std::runtime_error("Display observer failure");
    },stop.get_token());
    const std::array<float,4096> pcm{};
    require(modeled.backend_name()=="standard-ssb" &&
            modeled.consume(pcm)==pcm.size() && input_points>0,
        "Public typed SSB receiver did not consume actual PCM and report input I/Q");
    stop.request_stop();
    require(modeled.consume(pcm)==0,"Stopped standard SSB receiver reported additional consumed input");
    modeled.finish();
    require(!modeled.progress().physical_complete && !modeled.physical_completion_input_tick(),
        "Standard SSB EOF or cancellation fabricated an end");

    const IntervalSink ordinary_sink=[](std::span<const float>) {
        throw std::runtime_error("Quiet Fast receiver emitted a coding interval");
    };
    Receiver ordinary(p,ordinary_sink);
    require(ordinary.backend_name()==modeled.backend_name() &&
            ordinary.consume(pcm)==pcm.size(),
        "Plain interval sink bypassed the standard SSB receiver");
    ordinary.finish();
    require(!ordinary.progress().acquired && !ordinary.progress().physical_complete,
        "Plain interval sink manufactured acquisition or completion from quiet input");
    bool empty_rejected=false;
    try { Receiver empty(p,IntervalSink{}); }
    catch(const std::invalid_argument&) {empty_rejected=true;}
    require(empty_rejected,"Canonical interval adapter accepted an empty sink");

    ChannelAssumptions wider;wider.baseband_ppm=500.;
    bool wider_rejected=false;
    try {Receiver unsupported(p,sink,{},{},{},wider);}
    catch(const Error& e) {
        wider_rejected=std::string_view(e.what()).find("the coherent receiver")!=std::string_view::npos;
    }
    require(wider_rejected,"Fixed SSB clipped a wider request or entered historical sparse search");
    wider_rejected=false;
    try {validate_receiver_assumptions(p,wider);}
    catch(const Error& e) {
        wider_rejected=std::string_view(e.what()).find("the coherent receiver")!=std::string_view::npos;
    }
    require(wider_rejected,"Fixed SSB shared preflight accepted a wider coherent request");
    SimulationSettings wider_effects;wider_effects.baseband_ppm=500.;
    std::size_t unsupported_source_reads=0;wider_rejected=false;
    try {
        SimulationChannel unsupported(p,wider_effects,[&](std::span<std::complex<float>>) {
            ++unsupported_source_reads;
            throw std::runtime_error("Unsupported fixed SSB accessed its source");
            return std::size_t{0};
        });
    } catch(const Error& e) {
        wider_rejected=std::string_view(e.what()).find("the coherent receiver")!=std::string_view::npos;
    }
    require(wider_rejected&&unsupported_source_reads==0,
        "Fixed SSB Simulation did not reject a wider request before source access");

    p.sample_rate=44100;
    Receiver fallback(p,sink,{},{},{});
    require(fallback.backend_name()=="standard-ssb" && !fallback.physical_completion_input_tick(),
        "Unsupported native input rate did not report the standard SSB receiver");
    p.sample_rate=48000;p.constellation=4096;p.code_rate=CodeRate::eight_ninths;p.ldpc_frame_bits=64800;
    Receiver high_rate(p,sink,{},{},{});
    require(high_rate.backend_name()=="standard-ssb",
        "The exact high-rate SSB profile entered historical sparse search");
    p.pilot_spacing_symbols=64;
    Receiver custom(p,sink,{},{},{});
    require(custom.backend_name()=="standard-ssb","An unqualified high-rate variant inherited modeled dispatch");

    std::stop_source compact_stop;
    auto compact=capacity_profile(Channel::acoustic_short);
    compact.acoustic_ofdm=false;
    compact.ofdm_training_blocks=16;
    compact.ldpc_frame_bits=1944;
    compact.constellation=4;
    compact.symbol_rate=231.;
    compact.carrier_hz=1800.;
    compact.rolloff=.20;
    compact.marker_spacing_intervals=1;
    compact.pilot_spacing_symbols=32;
    Receiver compact_startup(compact,sink,{},[&](std::complex<float>) {compact_stop.request_stop();},
        compact_stop.get_token());
    require(compact_startup.backend_name()=="standard-fast",
        "Compact Fast reported an acquisition candidate as already selected");
    const auto consumed=compact_startup.consume(pcm);
    require(consumed>0 && consumed<pcm.size() && compact_startup.consume(pcm)==0,
        "Stopped coherent Fast startup reported unconsumed capture samples");
    compact_startup.finish();
    require(!compact_startup.progress().acquired && !compact_startup.progress().physical_complete &&
            !compact_startup.physical_completion_input_tick(),
        "Cancelled compact startup or EOF fabricated acquisition or physical end");

    for(const auto& candidate:{compact,capacity_profile(Channel::wire),capacity_profile(Channel::acoustic)}) {
        Receiver plain(candidate,ordinary_sink);
        Receiver typed(candidate,sink,{},{},{});
        require(plain.backend_name()==typed.backend_name(),
            "Fast receiver model selection depends on the callback signature");
        require(plain.consume(pcm)==typed.consume(pcm) &&
                plain.progress().acquired==typed.progress().acquired &&
                plain.progress().physical_complete==typed.progress().physical_complete,
            "Canonical receiver callbacks disagree on quiet PCM consumption");
    }
}

void compact_fading_rejection() {
    const auto p = resolve_snr_preset(Channel::acoustic_short, -6, ChannelAssumptions{}).profile;
    SimulationSettings config;
    config.seed = 418;
    config.baseband_ppm = 100;
    config.baseband_phase_rad_sqrt_s = .5 * std::numbers::pi / 180.;
    config.shift_ppm = 1;
    config.shift_phase_rad_sqrt_s = .05 * std::numbers::pi / 180.;
    config.shift_hz = 30e6;
    config.delay_ms = 7;
    config.doppler_hz = 30;
    config.selective_slow_depth = config.selective_fast_depth = .65;
    rejects_spread_before_source(p, config);
}

} // namespace

int main(int argc,char** argv) try {
    if(argc==2&&std::string_view(argv[1])=="--speakers-microphone-calibration") {
        speakers_microphone_calibration_contract();
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--audio-cable-calibration") {
        audio_cable_calibration_contract();
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--expected-test-noise") {
        expected_test_noise();
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--ssb-first-marker") {
        ssb_common_first_marker();
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--ssb-diffuse-terminal") {
        ssb_diffuse_terminal();
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--ssb-wider-diffuse-terminal") {
        auto effects=typical_ssb_effects();
        effects.seed=417;
        effects.delay_ms=3.;
        effects.doppler_hz=1.5;
        ssb_diffuse_terminal(effects,125.);
        return 0;
    }
    simulation_audio_bounds();
    analytic_parity(profile(Channel::ssb));
    auto low_rate = profile(Channel::ssb);
    low_rate.ldpc_frame_bits = 64800;
    low_rate.symbol_rate = 600;
    analytic_parity(low_rate);
    analytic_parity(profile(Channel::acoustic_short));
    channel_tails();
    for (const auto& mode : fsk_modes()) fsk_terminal_data_endpoint(mode);
    selective_am_effects();
    gaussian_spread_continuity();
    live_playback_excludes_synthetic_link_budget();
    expected_test_noise();
    audio_cable_calibration_contract();
    speakers_microphone_calibration_contract();
    continuous_noise_and_oscillators();
    measured_clock_and_shift();
    encrypted_session();
    encrypted_session(true);
    ssb_common_first_marker();
    cancel_simulation();
    compact_fading_rejection();
    public_receiver_dispatch();
    std::cout << "Fast simulation tests passed\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
