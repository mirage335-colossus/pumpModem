#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include "fast/fsk_parallel.hpp"
#include "fast/completion.hpp"
#include "fast_test_key.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <numbers>
#include <optional>
#include <random>
#include <span>
#include <string_view>
#include <vector>

namespace {

using namespace datapump;
using namespace datapump::fast;
namespace bank = datapump::fast::fsk::parallel;

constexpr std::array<std::uint8_t, 3> plaintext{'f','o','x'};
constexpr std::uint64_t waveform_epoch = 4148214;
constexpr std::size_t preroll_samples = bank::audio_rate / 12 + 47;
constexpr auto fallback_samples = detail::completion_unlock_seconds * bank::audio_rate;
constexpr auto degraded_samples = detail::completion_degraded_seconds * bank::audio_rate;
constexpr double expected_snr = 22.;
constexpr double reference_bandwidth = 17500.;

void require(bool condition, const char* message) {
    if (!condition) throw Error(message);
}

struct TransmittedBurst {
    std::vector<std::complex<float>> pcm;
    std::size_t intervals;
};

TransmittedBurst transmit(const Profile& profile, const std::optional<Crypto>& key, std::uint64_t seed,
    std::span<const std::uint8_t> source) {
    const auto estimate = estimate_transmission(profile, true, source.size());
    const auto cells = bank::first_data_cell + estimate.intervals * bank::interval_cells + bank::terminal_cells;
    const auto expected_samples = bank::leading_samples + cells * bank::cell_samples;
    require(estimate.samples == expected_samples + end_silence_samples(profile) &&
        transmission_samples(profile, estimate.intervals) == expected_samples,
        "parallel FSK airtime estimate disagrees with the public calendar");

    std::size_t position = 0;
    auto encoder = datapump::fast::testing::deterministic_encoder(profile, key, [&](std::span<std::uint8_t> output) {
        const auto input = source.subspan(position).first(std::min(output.size(), source.size() - position));
        std::ranges::copy(input, output.begin());
        position += input.size();
        return input.size();
    }, seed, SourceEncoding::raw);

    WaveformSettings sending{key, waveform_epoch};
    sending.nonce.emplace();
    std::mt19937_64 generator(seed ^ 0x46534b4e4f4e4345ULL);
    for (auto& byte : *sending.nonce) byte = static_cast<std::uint8_t>(generator());
    Transmitter transmitter(profile, [&](std::span<std::uint8_t> interval) {
        require(interval.size() == physical_interval_bits, "parallel FSK requested variable codec geometry");
        return encoder.next_interval(interval);
    }, {}, sending);

    TransmittedBurst burst;
    burst.intervals = estimate.intervals;
    burst.pcm.reserve(expected_samples);
    std::array<std::complex<float>, 3041> block;
    while (const auto count = transmitter.read_analytic(block)) {
        require(count <= block.size() && burst.pcm.size() + count <= expected_samples,
            "parallel FSK transmitter exceeded its public airtime");
        const auto sent = std::span(block).first(count);
        for (const auto value : sent) {
            require(std::isfinite(value.real()) && std::isfinite(value.imag()) &&
                std::abs(value.real()) <= 1.F, "parallel FSK analytic projection would clip real PCM");
        }
        burst.pcm.insert(burst.pcm.end(), sent.begin(), sent.end());
    }
    require(transmitter.finished() && transmitter.samples_generated() == expected_samples &&
        burst.pcm.size() == expected_samples && encoder.intervals_emitted() == estimate.intervals &&
        position == source.size(), "parallel FSK transmitter ended before its fixed terminal");
    return burst;
}

struct ModeledCapture {
    std::vector<float> pcm;
    std::size_t quiet_start;
    double clock_ppm;
    double delay_ms;
    double doppler_hz;
};

ModeledCapture simulate(const Profile& profile, const SimulationSettings& effects,
    const TransmittedBurst& burst, bool omit_terminal) {
    const auto waveform = std::span(burst.pcm);
    const auto terminal_start = waveform.size() - bank::terminal_cells * bank::cell_samples;
    std::size_t position = 0;
    SimulationChannel channel(profile, effects, [&](std::span<std::complex<float>> output) {
        if (position < preroll_samples) {
            const auto count = std::min(output.size(), preroll_samples - position);
            std::ranges::fill(output.first(count), std::complex<float>{});
            position += count;
            return count;
        }
        const auto waveform_position = position - preroll_samples;
        const auto count = std::min(output.size(), waveform.size() - waveform_position);
        const auto copy = omit_terminal && waveform_position < terminal_start ?
            std::min(count, terminal_start - waveform_position) :
            (omit_terminal ? std::size_t{0} : count);
        std::ranges::copy(waveform.subspan(waveform_position, copy), output.begin());
        std::ranges::fill(output.first(count).subspan(copy), std::complex<float>{});
        position += count;
        return count;
    });

    ModeledCapture capture;
    std::array<float, 4079> block;
    while (const auto count = channel.read(block)) {
        require(capture.pcm.size() + count <= 180 * bank::audio_rate,
            "parallel FSK simulator exceeded its local 180-second fixture bound");
        capture.pcm.insert(capture.pcm.end(), block.begin(), block.begin() + count);
    }
    const auto& report = channel.report();
    require(report.quiet_start_sample && *report.quiet_start_sample <= capture.pcm.size() &&
        report.source_samples == waveform.size() + preroll_samples,
        "parallel FSK fixture did not render the entire modeled channel tail");
    require(!effects.noise_dbm_hz || (report.cn0_db_hz &&
        std::abs(*report.cn0_db_hz - 10. * std::log10(reference_bandwidth) - expected_snr) < 1e-9),
        "parallel FSK fixture used the wrong reference-band SNR");
    capture.quiet_start = *report.quiet_start_sample;
    capture.clock_ppm = report.sample_clock_error_ppm;
    capture.delay_ms = report.spread_delay_ms;
    capture.doppler_hz = report.spread_doppler_hz;
    require(capture.clock_ppm != 0., "parallel FSK fixture lost its unknown sample clock offset");
    return capture;
}

enum class Case {
    complete, truncated_payload, fallback, omitted_terminal, busy_lane, quiet_retry, busy_until_timeout, early_eof, continued,
    foreign_signal, weak_foreign_holdover, late_foreign_signal
};

std::string_view case_name(Case test) {
    switch (test) {
    case Case::complete: return "complete";
    case Case::truncated_payload: return "truncated_payload";
    case Case::fallback: return "fallback";
    case Case::omitted_terminal: return "omitted_terminal";
    case Case::busy_lane: return "busy_lane";
    case Case::quiet_retry: return "quiet_retry";
    case Case::busy_until_timeout: return "busy_until_timeout";
    case Case::early_eof: return "early_eof";
    case Case::continued: return "continued";
    case Case::foreign_signal: return "foreign_signal";
    case Case::weak_foreign_holdover: return "weak_foreign_holdover";
    case Case::late_foreign_signal: return "late_foreign_signal";
    }
    return {};
}

std::optional<std::uint64_t> check_receive(const Profile& profile, const ChannelAssumptions& assumptions,
    const std::optional<Crypto>& key, std::size_t expected_intervals, const ModeledCapture& capture, Case test,
    std::span<const std::uint8_t> source = plaintext, std::size_t continuation_start = 0,
    std::optional<std::uint64_t> continuation_deadline = {}) {
    const WaveformSettings receiving{key, waveform_epoch};
    StreamDecoder decoder(profile, key, 1U << 20, SourceEncoding::raw);
    std::size_t verified = 0;
    std::size_t preamble_points = 0;
    bool unsliced_preamble = false, saw_preamble_before_acquisition = false;
    Receiver receiver(profile, ValidatedIntervalSink([&](std::span<const float> interval, bool) {
        require(interval.size() == physical_interval_bits, "parallel FSK reported variable codec geometry");
        auto result = decoder.push_interval_with_feedback(interval);
        if (result) ++verified;
        return result;
    }), {}, [&](std::complex<float> score) {
        if(std::isfinite(score.real()) && std::abs(score.real())<=1.F && score.imag()==0.F) {
            ++preamble_points;
            unsliced_preamble |= std::abs(score.real())<1.F && score.real()!=0.F;
        }
    }, {}, assumptions, {}, ReceiverInputModel::unknown, receiving);

    require(receiver.input_sample_rate() == bank::audio_rate &&
        receiver.input_model() == ReceiverInputModel::unknown,
        "parallel FSK fixture granted a supplied sample timing or capture model");
    const auto cutoff = test == Case::early_eof ? capture.quiet_start - 2 * bank::cell_samples :
        test == Case::continued ? capture.quiet_start - bank::audio_rate : capture.pcm.size();
    if (test == Case::continued)
        require(cutoff >= continuation_start + 6 * bank::audio_rate && cutoff < capture.quiet_start,
            "continuation fixture must span six seconds beyond the missed marker and stop before the real end");
    const auto observed = std::span(capture.pcm).first(cutoff);
    const auto busy_start = capture.quiet_start + 3 * bank::audio_rate;
    const auto busy_length = test == Case::busy_until_timeout ? observed.size() - busy_start : 4 * bank::cell_samples;
    const bool inject_tone = test == Case::busy_lane || test == Case::quiet_retry || test == Case::busy_until_timeout;
    constexpr std::size_t ramp = bank::audio_rate / 500;
    constexpr double omega = 2. * std::numbers::pi * bank::tone_bin(14, 1) *
        bank::bin_hz / bank::audio_rate;
    const auto tone_amplitude = profile.amplitude / (2 * std::sqrt(bank::group_count));
    std::array<float, 1973> mixed;
    std::size_t consumed = 0, busy_samples = 0;
    std::optional<std::uint64_t> resumed_at;
    while (consumed < observed.size() && !receiver.progress().physical_complete) {
        auto block = observed.subspan(consumed).first(std::min(mixed.size(), observed.size() - consumed));
        if (inject_tone && consumed < busy_start + busy_length &&
            consumed + block.size() > busy_start) {
            std::ranges::copy(block, mixed.begin());
            const auto first = std::max(busy_start, consumed);
            const auto past = std::min(busy_start + busy_length, consumed + block.size());
            for (auto tick = first; tick < past; ++tick) {
                const auto time = tick - busy_start;
                const auto edge = std::min({time, busy_length - time, ramp});
                const auto envelope = .5 - .5 * std::cos(std::numbers::pi * edge / ramp);
                mixed[tick - consumed] += static_cast<float>(tone_amplitude * envelope * std::cos(omega * time));
                ++busy_samples;
            }
            block = std::span<const float>(mixed).first(block.size());
        }
        const auto n = receiver.consume(block);
        saw_preamble_before_acquisition |= preamble_points>0 && !receiver.progress().acquired;
        require(n <= block.size(), "parallel FSK consumed input it never observed");
        consumed += n;
        if(continuation_deadline && !resumed_at) {
            const auto last_present = receiver.progress().last_present_signal;
            if(last_present && last_present->first > continuation_start)resumed_at = last_present->first;
        }
        if (n != block.size()) break;
    }

    const auto progress = receiver.progress();
    require(saw_preamble_before_acquisition && unsliced_preamble,
        "parallel FSK did not expose unsliced tone scores during preamble acquisition");
    const auto completion = receiver.physical_completion_input_tick();
    const auto payload = decoder.snapshot();
    std::cout << "case=" << case_name(test) << " clock_ppm=" << capture.clock_ppm
        << " delay_ms=" << capture.delay_ms << " doppler_hz=" << capture.doppler_hz
        << " acquired=" << progress.acquired << " verified_intervals=" << verified
        << " received_intervals=" << progress.intervals
        << " ldpc_failed=" << payload.ldpc_failed_frames
        << " consumed=" << consumed << " offered=" << observed.size()
        << " quiet_start=" << capture.quiet_start << " completion=" << completion.value_or(0)
        << " busy_samples=" << busy_samples
        << " last_data=" << (progress.last_present_signal ? progress.last_present_signal->past_last : 0)
        << " failure=" << progress.failure << std::endl;
    require(!decoder.result() && !payload.physical_end,
        "parallel FSK exposed authenticated content before independent physical completion");
    require(consumed == observed.size() || progress.physical_complete,
        "parallel FSK stopped consuming an actual PCM prefix without physical completion");
    if (test == Case::continued) {
        require(progress.acquired && verified >= expected_intervals &&
            progress.intervals > expected_intervals && progress.last_present_signal &&
            progress.last_present_signal->first > continuation_start,
            "parallel FSK did not resume addressed DATA beyond the missed marker");
        if(continuation_deadline)
            require(resumed_at && *resumed_at < *continuation_deadline,
                "parallel FSK missed the first continuing cadence with biased tones");
    } else {
        require(progress.acquired && verified == expected_intervals && !payload.ldpc_failed_frames,
            "parallel FSK did not verify all native LDPC intervals through actual 48 kHz PCM");
    }
    if (test == Case::busy_lane)
        require(busy_samples == 0, "parallel FSK needed the post-terminal interference samples");
    if (test == Case::quiet_retry)
        require(busy_samples == busy_length, "parallel FSK fixture dropped the single interfering lane");

    receiver.finish();
    require(receiver.progress().physical_complete == progress.physical_complete &&
        receiver.physical_completion_input_tick() == completion,
        "parallel FSK EOF changed the actual physical completion");
    decoder.finish(progress.physical_complete);
    const auto result = decoder.result();
    const bool marker = test == Case::complete || test == Case::truncated_payload || test == Case::busy_lane;
    const bool timeout = test == Case::fallback || test == Case::quiet_retry || test == Case::busy_until_timeout;
    if (marker || timeout) {
        require(progress.physical_complete && completion && *completion <= consumed,
            "parallel FSK did not complete from actual PCM");
        constexpr auto marker_tolerance = 2 * bank::cell_samples;
        if (marker)
            require(*completion + marker_tolerance >= capture.quiet_start &&
                *completion <= capture.quiet_start + marker_tolerance,
                "parallel FSK did not complete at verified terminal support");
        if (test == Case::fallback)
            require(progress.last_present_signal &&
                *completion + marker_tolerance >= progress.last_present_signal->past_last + fallback_samples &&
                *completion <= capture.quiet_start + fallback_samples + bank::audio_rate,
                "parallel FSK did not use 45 seconds of observed unlocked input");
        if (test == Case::quiet_retry)
            require(*completion >= busy_start + busy_length + fallback_samples - marker_tolerance,
                "parallel FSK counted unlocked time observed before the interfering tone");
        if (test == Case::busy_until_timeout)
            require(progress.last_present_signal &&
                *completion + marker_tolerance >= progress.last_present_signal->past_last + degraded_samples &&
                *completion <= busy_start + degraded_samples + bank::audio_rate,
                "parallel FSK did not apply its 90-second mostly-unlocked completion");
        if (test == Case::truncated_payload)
            require(!result, "parallel FSK released a truncated payload after a verified terminal");
        else
            require(result && result->authenticated() && decoder.snapshot().authenticated &&
                std::ranges::equal(source, result->bytes()),
                "parallel FSK failed exact authenticated recovery of its source");
    } else {
        require(!progress.physical_complete && !completion && !result && !decoder.snapshot().physical_end,
            "parallel FSK released content before physical completion");
    }
    return completion;
}

void bias_tone_labels(ModeledCapture& capture, std::size_t transmit_first, std::size_t transmit_past,
    double interference) {
    const auto period = 1. / (1. + capture.clock_ppm * 1.e-6);
    const auto begin = static_cast<std::size_t>(std::ceil(transmit_first * period));
    const auto end = static_cast<std::size_t>(std::floor(transmit_past * period));
    require(begin < end && end <= capture.quiet_start, "parallel FSK interference extends beyond DATA");
    for(unsigned lane = 16; lane < 23; ++lane) {
        const auto frequency = bank::tone_bin(lane, lane % 2) * bank::bin_hz;
        const auto radians_per_sample = 2. * std::numbers::pi * frequency / bank::audio_rate;
        const auto phase = .23 * lane;
        for(auto i = begin; i < end; ++i)
            capture.pcm[i] += static_cast<float>(interference * std::sin(radians_per_sample * i + phase));
    }
}

void check_foreign_signal(const Profile& profile, const std::optional<Crypto>& key,
    const TransmittedBurst& burst) {
    const std::optional<Crypto> foreign_key = fast_test::sequence_key(19);
    const std::vector<std::uint8_t> foreign_source(9 * capacity_source_bytes_per_cycle(profile, true), 'b');
    const auto foreign_burst = transmit(profile, foreign_key, 417, foreign_source);
    SimulationSettings effects;
    effects.seed = 1781;
    effects.baseband_ppm = 100.;
    effects.noise_dbm_hz.reset();
    const auto assumptions = receiver_assumptions_for_effects(profile, effects);
    const auto first = simulate(profile, effects, burst, true);
    const auto foreign = simulate(profile, effects, foreign_burst, false);

    constexpr auto overlap = 7 * bank::audio_rate;
    constexpr auto sustained = degraded_samples + 10 * bank::audio_rate;
    // Put genuinely lockable DATA across the clear channel's fallback tick.
    const auto insert_at = first.quiet_start - bank::terminal_cells * bank::cell_samples +
        fallback_samples - overlap / 2;
    const auto sustained_start = first.quiet_start + bank::audio_rate / 4;
    const auto end = insert_at + overlap;
    const auto foreign_data = static_cast<std::size_t>(std::ceil(
        (preroll_samples + bank::leading_samples + bank::first_data_cell * bank::cell_samples) /
        (1. + foreign.clock_ppm * 1.e-6)));
    require(foreign_data + sustained < foreign.quiet_start - bank::terminal_cells * bank::cell_samples,
        "parallel FSK foreign excerpt must exceed 90 seconds and end before its terminal");

    // Render signal and noise separately to give the foreign excerpt identical
    // noise samples in its standalone lock control and during the first tail.
    const auto signal_power = .5 * profile.amplitude * profile.amplitude;
    const auto noise_power = signal_power * (.5 * bank::audio_rate / reference_bandwidth) *
        std::pow(10., -expected_snr / 10.);
    std::mt19937_64 ambient(982435);
    std::normal_distribution<float> noise(0.F, std::sqrt(noise_power));
    std::vector<float> ambient_pcm(std::max(foreign.pcm.size(), sustained_start + sustained));
    std::ranges::generate(ambient_pcm, [&] { return noise(ambient); });
    ModeledCapture mixed{ambient_pcm, first.quiet_start, first.clock_ppm, first.delay_ms, first.doppler_hz};
    for (std::size_t i = 0; i < first.pcm.size(); ++i)
        mixed.pcm[i] += first.pcm[i];
    auto clear = mixed;
    clear.pcm.resize(end);
    const auto clear_tick = check_receive(profile, assumptions, key, burst.intervals, clear, Case::fallback).value();

    // Start B 3 ms before the end of the preceding disjoint aperture. Its
    // Hann taper leaves that aperture clear. The final overlapping aperture
    // sees 19 ms of B and must block the first 45-second decision.
    {
        constexpr auto late_samples = bank::observation_samples / 2 + 3 * bank::audio_rate / 1000;
        constexpr float late_gain = .49F;
        auto late = mixed;
        late.pcm.resize(clear_tick);
        for (std::size_t i = 0; i < late_samples; ++i)
            late.pcm[clear_tick - late_samples + i] += late_gain * foreign.pcm[foreign_data + i];
        check_receive(profile, assumptions, key, burst.intervals, late, Case::late_foreign_signal);
    }

    const auto check_overlap = [&](float opening_gain, float data_gain, Case test, std::size_t insert,
        std::size_t duration) {
        ModeledCapture solo{ambient_pcm, foreign.quiet_start, foreign.clock_ppm, foreign.delay_ms, foreign.doppler_hz};
        for (std::size_t i = 0; i < foreign.pcm.size(); ++i)
            solo.pcm[i] += (i < foreign_data ? opening_gain : data_gain) * foreign.pcm[i];
        auto overlapping = mixed;
        overlapping.pcm.resize(insert + duration);
        for (std::size_t i = 0; i < duration; ++i) {
            const auto active = data_gain * foreign.pcm[foreign_data + i];
            solo.pcm[foreign_data + i] = ambient_pcm[insert + i] + active;
            overlapping.pcm[insert + i] = solo.pcm[foreign_data + i];
        }
        check_receive(profile, assumptions, foreign_key, foreign_burst.intervals, solo, Case::complete, foreign_source);
        require(std::ranges::equal(std::span(overlapping.pcm).subspan(insert, duration),
            std::span(solo.pcm).subspan(foreign_data, duration)),
            "parallel FSK foreign controls used different samples in the overlap");
        check_receive(profile, assumptions, key, burst.intervals, overlapping, test);
    };
    check_overlap(.25F, .25F, Case::foreign_signal, sustained_start, sustained);
    // The second receiver acquires at full amplitude and authenticates
    // the same one-eighth-amplitude DATA used in the mixed capture.
    check_overlap(1.F, .125F, Case::weak_foreign_holdover, insert_at, overlap);
}

void scenarios() {
    auto profile = capacity_profile(Channel::acoustic_short);
    apply_fsk_mode(profile, bank::mode_id);
    require(bank::matches(profile) && profile.sample_rate == bank::audio_rate,
        "parallel FSK fixture selected the wrong native profile");
    const std::optional<Crypto> key = fast_test::sequence_key();

    SimulationSettings effects;
    effects.seed = 1781;
    effects.delay_ms = bank::max_delay_ms;
    effects.doppler_hz = bank::max_doppler_hz;
    effects.baseband_ppm = bank::max_clock_ppm;
    effects.baseband_phase_rad_sqrt_s = .5 * std::numbers::pi / 180.;
    effects.spread_evolution = SpreadEvolution::gaussian;
    const auto received_power = 30. + 10. * std::log10(effects.transmit_watts) - effects.path_loss_db;
    effects.noise_dbm_hz = received_power - expected_snr - 10. * std::log10(reference_bandwidth);
    validate_fast_expected_snr(profile, expected_snr, channel_assumptions(effects));
    const auto assumptions = receiver_assumptions_for_effects(profile, effects);

    const auto burst = transmit(profile, key, *effects.seed, plaintext);
    require(burst.intervals == 2, "parallel FSK private fox must occupy two fixed native intervals");
    check_foreign_signal(profile, key, burst);
    const auto complete = simulate(profile, effects, burst, false);
    require(complete.clock_ppm > 0., "parallel FSK wide-spread fixture lost its positive clock draw");
    check_receive(profile, assumptions, key, burst.intervals, complete, Case::complete);
    check_receive(profile, assumptions, key, burst.intervals, complete, Case::busy_lane);
    check_receive(profile, assumptions, key, burst.intervals, complete, Case::early_eof);
    const auto omitted = simulate(profile, effects, burst, true);
    require(omitted.quiet_start == complete.quiet_start && omitted.pcm.size() == complete.pcm.size(),
        "parallel FSK terminal controls changed the offered capture length or clock");
    check_receive(profile, assumptions, key, burst.intervals, omitted, Case::omitted_terminal);
    {
        auto extended = omitted;
        const auto last_second = std::span(complete.pcm).last(bank::audio_rate);
        double noise_power = 0.;
        for(auto sample:last_second)noise_power+=double(sample)*sample;
        std::mt19937 ambient(25);
        std::normal_distribution<float> noise(0.F,std::sqrt(noise_power/bank::audio_rate));
        extended.pcm.resize(extended.quiet_start+degraded_samples+bank::audio_rate);
        std::ranges::generate(std::span(extended.pcm).subspan(complete.pcm.size()),[&]{return noise(ambient);});
        check_receive(profile, assumptions, key, burst.intervals, extended, Case::quiet_retry);
        check_receive(profile, assumptions, key, burst.intervals, extended, Case::busy_until_timeout);
    }

    std::vector<std::uint8_t> longer_source(plaintext.size() + capacity_source_bytes_per_cycle(profile, true), 'x');
    std::ranges::copy(plaintext, longer_source.begin());
    auto longer = transmit(profile, key, *effects.seed, longer_source);
    require(longer.intervals == burst.intervals + 1,
        "continuation fixture needs one additional fixed native interval");
    const auto longer_capture = simulate(profile, effects, longer, false);
    check_receive(profile, assumptions, key, longer.intervals, longer_capture, Case::complete, longer_source);

    // A valid terminal at this addressed boundary is decisive. A matched
    // capture with the marker removed must instead recover the later cadence.
    static_assert(bank::terminal_cells == bank::timing_cells);
    constexpr std::size_t terminal_samples = bank::terminal_cells * bank::cell_samples;
    const auto inserted_terminal = std::span(burst.pcm).last(terminal_samples);
    const auto terminal_start = burst.pcm.size() - inserted_terminal.size();
    std::ranges::copy(inserted_terminal, longer.pcm.begin() + terminal_start);
    auto marked = simulate(profile, effects, longer, false);
    marked.quiet_start = complete.quiet_start;
    check_receive(profile, assumptions, key, burst.intervals, marked, Case::truncated_payload);
    std::fill_n(longer.pcm.begin()+terminal_start,terminal_samples,std::complex<float>{});
    const auto continued = simulate(profile, effects, longer, false);
    require(continued.quiet_start == longer_capture.quiet_start && continued.pcm.size() == longer_capture.pcm.size(),
        "parallel FSK continuation changed the real endpoint or capture length");
    check_receive(profile, assumptions, key, burst.intervals, continued, Case::continued, {}, complete.quiet_start);

    effects.seed = 417;
    effects.delay_ms = 11.;
    effects.doppler_hz = 55.;
    const auto nominal = simulate(profile, effects, burst, false);
    require(nominal.clock_ppm < 0., "parallel FSK nominal fixture lost its negative clock draw");
    check_receive(profile, assumptions, key, burst.intervals, nominal, Case::complete);

    effects.delay_ms = 3.;
    effects.doppler_hz = 10.;
    effects.seed = 88122;
    auto colored = simulate(profile, effects, burst, false);
    // Bias one label on seven lanes during DATA and its timing cells.
    // Opening, terminal and the independent quiet interval remain intact.
    constexpr auto first_data = preroll_samples + bank::leading_samples + bank::first_data_cell * bank::cell_samples;
    constexpr auto interval_samples = bank::interval_cells * bank::cell_samples;
    bias_tone_labels(colored,first_data,first_data + burst.intervals * interval_samples,.095);
    check_receive(profile, assumptions, key, burst.intervals, colored, Case::complete);

    auto colored_continued = simulate(profile, effects, longer, false);
    constexpr auto cadence_samples = bank::cadence_cells * bank::cell_samples;
    const auto resumed = first_data + burst.intervals * interval_samples + cadence_samples;
    bias_tone_labels(colored_continued, resumed, resumed + cadence_samples,.075);
    const auto period = 1. / (1. + colored_continued.clock_ppm * 1.e-6);
    const auto next_cadence = static_cast<std::uint64_t>((resumed + cadence_samples) * period);
    check_receive(profile, assumptions, key, burst.intervals, colored_continued, Case::continued,
        {}, colored.quiet_start, next_cadence);

    effects.delay_ms = .5;
    effects.doppler_hz = 6.;
    effects.seed = 1781;
    const auto mild = receiver_assumptions_for_effects(profile, effects);
    auto colored_terminal = simulate(profile, effects, burst, false);
    const auto terminal_begin = preroll_samples + terminal_start;
    // The full terminal carries known labels. Add interference only there
    // to exercise the independent marker correction before raw quiet.
    bias_tone_labels(colored_terminal, terminal_begin, terminal_begin + terminal_samples, .075);
    check_receive(profile, mild, key, burst.intervals, colored_terminal, Case::complete);
    check_receive(profile, mild, key, burst.intervals, colored_terminal, Case::busy_lane);
    // The same held terminal must work when the wider nonce aperture is
    // unavailable. The declared envelope and the injected effects differ here.
    check_receive(profile, assumptions, key, burst.intervals, colored_terminal, Case::complete);
    check_receive(profile, assumptions, key, burst.intervals, colored_terminal, Case::busy_lane);

    auto colored_false_terminal = simulate(profile, effects, longer, false);
    bias_tone_labels(colored_false_terminal, terminal_begin, terminal_begin + terminal_samples, .075);
    check_receive(profile, mild, key, burst.intervals, colored_false_terminal, Case::continued,
        {}, colored_terminal.quiet_start);
    check_receive(profile, assumptions, key, burst.intervals, colored_false_terminal, Case::continued,
        {}, colored_terminal.quiet_start);

    effects.seed = 417;
    effects.baseband_ppm = 100.;
    const auto transient_assumptions = receiver_assumptions_for_effects(profile, effects);
    const auto transient_burst = transmit(profile, key, *effects.seed, plaintext);
    auto transient_capture = simulate(profile, effects, transient_burst, false);
    // A finite, unaddressed transient arrives before the true opening near
    // 606 ms. The same modeled noise precedes playback and follows the tail.
    constexpr auto additional_preroll = 272 * bank::audio_rate / 1000;
    constexpr auto transient_start = 151 * bank::audio_rate / 1000;
    constexpr auto transient_length = 20 * bank::audio_rate / 1000;
    constexpr auto frequency = bank::tone_bin(12, 1) * bank::bin_hz;
    std::vector<float> leading(transient_capture.pcm.end() - additional_preroll, transient_capture.pcm.end());
    for(unsigned i = 0; i < transient_length; ++i)
        leading[transient_start+i] += .2F * std::sin(2. * std::numbers::pi * frequency * i / bank::audio_rate);
    transient_capture.pcm.insert(transient_capture.pcm.begin(), leading.begin(), leading.end());
    transient_capture.quiet_start += additional_preroll;
    check_receive(profile, transient_assumptions, key, transient_burst.intervals, transient_capture, Case::complete);
    check_receive(profile, transient_assumptions, key, transient_burst.intervals, transient_capture, Case::busy_lane);
}

} // namespace

int main() {
    try {
        scenarios();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "parallel Fast FSK contract: " << error.what() << '\n';
        return 1;
    }
}
