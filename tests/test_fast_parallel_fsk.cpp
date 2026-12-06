#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include "channel_random_process.hpp"
#include "fast/fsk_parallel.hpp"
#include "fast/completion.hpp"
#include "fast_test_key.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <numbers>
#include <numeric>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace datapump;
using namespace datapump::fast;
namespace bank = datapump::fast::fsk::parallel;

constexpr std::array<std::uint8_t, 3> plaintext{'f','o','x'};
constexpr std::uint64_t waveform_epoch = 4148214;
constexpr std::size_t preroll_samples = 2 * bank::audio_rate / 5;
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
    const bank::Schedule schedule(profile);
    const auto cells = schedule.first_data() + estimate.intervals * schedule.interval_size() + schedule.marker_size();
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

// Filter the analytic source, before propagation and receiver noise. Every
// tone has an integer number of periods in a 32 ms half-cell. Estimate the
// removed tones from its untapered half and retain the normal burst ramps.
void remove_tone_groups(TransmittedBurst& burst, std::span<const unsigned> groups) {
    using Complex = std::complex<double>;
    using Tone = std::array<Complex, bank::observation_samples>;
    std::vector<Tone> removed_tones;
    removed_tones.reserve(2 * groups.size());
    for (const auto group : groups) {
        require(group < bank::group_count, "parallel FSK notch selected an invalid group");
        for (unsigned label = 0; label < 2; ++label) {
            auto& tone = removed_tones.emplace_back();
            const auto bin = bank::tone_bin(group, label);
            for (unsigned i = 0; i < tone.size(); ++i)
                tone[i] = std::polar(1., 2. * std::numbers::pi * bin * i / tone.size());
        }
    }
    const auto active = std::span(burst.pcm).subspan(bank::leading_samples);
    require(active.size() % bank::cell_samples == 0, "parallel FSK notch lost its cell boundary");
    double full_power = 0., surviving_power = 0.;
    std::vector<Complex> coefficients(removed_tones.size());
    for (std::size_t first = 0; first < active.size(); first += bank::cell_samples) {
        auto cell = active.subspan(first, bank::cell_samples);
        const auto intact = cell.subspan(first == 0 ? bank::observation_samples : 0, bank::observation_samples);
        for (std::size_t k = 0; k < removed_tones.size(); ++k) {
            auto& coefficient = coefficients[k];
            coefficient = {};
            for (std::size_t i = 0; i < intact.size(); ++i)
                coefficient += static_cast<Complex>(intact[i]) * std::conj(removed_tones[k][i]);
            coefficient /= intact.size();
        }
        for (std::size_t i = 0; i < cell.size(); ++i) {
            Complex subtraction{};
            for (std::size_t k = 0; k < removed_tones.size(); ++k)
                subtraction += coefficients[k] * removed_tones[k][i % bank::observation_samples];
            const auto index = first + i;
            const auto edge = std::min(index, active.size() - 1 - index);
            constexpr auto ramp = bank::edge_ramp_seconds * bank::audio_rate;
            const auto gain = edge >= ramp ? 1. : .5 - .5 * std::cos(std::numbers::pi * edge / ramp);
            full_power += std::norm(cell[i]);
            cell[i] -= static_cast<std::complex<float>>(gain * subtraction);
            surviving_power += std::norm(cell[i]);
        }
    }
    const auto retained = 1. - static_cast<double>(groups.size()) / bank::group_count;
    require(std::abs(surviving_power / full_power - retained) < .001,
        "parallel FSK notch changed power outside its selected groups");
}

class DiffusePath {
    static constexpr unsigned paths = 8;
    std::array<std::size_t, paths> lags_{};
    std::array<double, paths> gains_{};
    std::vector<channel_model::detail::FixedGaussianRay> rays_;
    std::vector<std::complex<float>> history_;
    std::size_t tick_ = 0;
public:
    DiffusePath(const SimulationSettings& effects, bool unequal_power)
        : history_(static_cast<std::size_t>(std::round(effects.delay_ms * effects.margin * bank::audio_rate / 1000)) + 1) {
        constexpr std::array lag_fractions{0., .09, .17, .42, .60, .71, .85, 1.};
        constexpr std::array powers{1., 2., 4., 3., 5., 2., 3., 1.};
        constexpr auto total = std::accumulate(powers.begin(), powers.end(), 0.);
        for (unsigned i = 0; i < paths; ++i) {
            lags_[i] = unequal_power ? std::lround(lag_fractions[i] * tail()) : i * tail() / (paths - 1);
            gains_[i] = std::sqrt(unequal_power ? powers[i] / total : 1. / paths);
            rays_.emplace_back(effects.doppler_hz * effects.margin, *effects.seed ^ ((i + 1) * 0x9e3779b97f4a7c15ULL));
        }
    }
    std::size_t tail() const { return history_.size() - 1; }
    void apply(std::span<std::complex<float>> samples) {
        for (auto& sample : samples) {
            const auto position = tick_ % history_.size();
            history_[position] = sample;
            const auto time = static_cast<long double>(tick_) / bank::audio_rate;
            std::complex<double> mixed{};
            for (unsigned i = 0; i < paths; ++i) {
                const auto past = (position + history_.size() - lags_[i]) % history_.size();
                mixed += gains_[i] * rays_[i].value(time) * static_cast<std::complex<double>>(history_[past]);
            }
            sample = static_cast<std::complex<float>>(mixed);
            ++tick_;
        }
    }
};

enum class PathModel { native, equal_eight, unequal_eight };

ModeledCapture simulate(const Profile& profile, const SimulationSettings& effects,
    const TransmittedBurst& burst, bool omit_terminal, double intact_snr = expected_snr,
    PathModel path_model = PathModel::native, std::size_t observed_preroll = preroll_samples) {
    const auto waveform = std::span(burst.pcm);
    const auto terminal_start = waveform.size() - bank::Schedule(profile).marker_size() * bank::cell_samples;
    auto modeled = effects;
    std::optional<DiffusePath> path;
    if (path_model != PathModel::native) {
        path.emplace(effects, path_model == PathModel::unequal_eight);
        // The input path below supplies the complete delayed tail. Use the
        // standard simulator for its oscillator, sample clock and AWGN.
        modeled.delay_ms = modeled.doppler_hz = 0.;
        modeled.spread_evolution = SpreadEvolution::fixed;
    }
    const auto source_size = observed_preroll + waveform.size() + (path ? path->tail() : 0);
    std::size_t position = 0;
    SimulationChannel channel(profile, modeled, [&](std::span<std::complex<float>> output) {
        const auto count = std::min(output.size(), source_size - position);
        auto block = output.first(count);
        std::ranges::fill(block, std::complex<float>{});
        if (position < observed_preroll) {
            block = block.first(std::min(block.size(), observed_preroll - position));
        } else {
            const auto start = position - observed_preroll;
            const auto past = omit_terminal ? terminal_start : waveform.size();
            if (start < past)
                std::ranges::copy(waveform.subspan(start, std::min(count, past - start)), block.begin());
        }
        if (path) path->apply(block);
        position += block.size();
        return block.size();
    });

    ModeledCapture capture;
    std::array<float, 4079> block;
    const auto preamble_extension=bank::Schedule(profile).preamble_extension*bank::cell_samples;
    const auto sample_budget=(profile.fsk_groups==1?1200U:profile.fsk_observations==1?180U:240U)*bank::audio_rate+
        preamble_extension;
    while (const auto count = channel.read(block)) {
        require(capture.pcm.size() + count <= sample_budget,
            "parallel FSK simulator exceeded its local public-geometry fixture bound");
        capture.pcm.insert(capture.pcm.end(), block.begin(), block.begin() + count);
    }
    const auto& report = channel.report();
    require(report.quiet_start_sample && *report.quiet_start_sample <= capture.pcm.size() &&
        report.source_samples == source_size,
        "parallel FSK fixture did not render the entire modeled channel tail");
    require(!effects.noise_dbm_hz || (report.cn0_db_hz &&
        std::abs(*report.cn0_db_hz - 10. * std::log10(reference_bandwidth) - intact_snr) < 1e-9),
        "parallel FSK fixture used the wrong reference-band SNR");
    capture.quiet_start = *report.quiet_start_sample;
    capture.clock_ppm = report.sample_clock_error_ppm;
    capture.delay_ms = effects.delay_ms * effects.margin;
    capture.doppler_hz = effects.doppler_hz * effects.margin;
    require(capture.clock_ppm != 0., "parallel FSK fixture lost its unknown sample clock offset");
    return capture;
}

enum class Case {
    complete, truncated_payload, fallback, omitted_terminal, busy_lane, quiet_retry, busy_until_timeout, early_eof, continued,
    foreign_signal, weak_foreign_holdover, late_foreign_signal, wrong_key, cold_start, bulk_timing_gap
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
    case Case::wrong_key: return "wrong_key";
    case Case::cold_start: return "cold_start";
    case Case::bulk_timing_gap: return "bulk_timing_gap";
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
    std::size_t erased_bits = 0;
    const auto expected_cycles = expected_intervals / cycle_intervals(profile);
    std::size_t preamble_points = 0;
    bool raw_points=false,unsliced_preamble=false,saw_preamble_before_acquisition=false;
    bool saw_timing_candidate=false,saw_clock_fit=false,legacy_data_points=false,unsliced_data_points=false;
    Receiver receiver(profile, ValidatedIntervalSink([&](std::span<const float> interval, bool) {
        require(interval.size() == physical_interval_bits, "parallel FSK reported variable codec geometry");
        if(test == Case::bulk_timing_gap)erased_bits += std::ranges::count(interval, 0.F);
        auto result = decoder.push_interval_with_feedback(interval);
        if (result) ++verified;
        return result;
    }), [&](std::complex<float> point) {
        legacy_data_points |= std::abs(point.real())==1.F && point.imag()==0.F;
    }, [&](std::complex<float> score) {
        raw_points |= std::abs(score.real())<=1.F && score.real()!=0.F && score.imag()==0.F;
    }, {}, assumptions, {}, ReceiverInputModel::unknown, receiving, [&](std::complex<float> point) {
        if(std::abs(point.real())<=1.F && point.imag()>=0.F && point.imag()<=1.F) {
            ++preamble_points;
            unsliced_preamble |= std::abs(point.real())<.99F || point.imag()>.01F;
        }
    }, [&](std::complex<float> point) {
        unsliced_data_points |= std::abs(point.real())<=1.F && point.imag()>=0.F && point.imag()<=1.F &&
            (std::abs(point.real())<1.F || point.imag()>0.F);
    });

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
    const double omega = 2. * std::numbers::pi * (bank::Schedule(profile).single ?
        bank::single_carrier_bin+2 : bank::tone_bin(14, 1)) *
        bank::bin_hz / bank::audio_rate;
    const auto tone_amplitude = profile.amplitude / (2 * std::sqrt(bank::group_count));
    std::array<float, 1973> mixed;
    std::size_t consumed = 0, busy_samples = 0;
    std::optional<std::uint64_t> resumed_at;
    const auto started = std::chrono::steady_clock::now();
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
        saw_timing_candidate |= !receiver.progress().acquired &&
            receiver.progress().opening.stage==OpeningStage::timing_candidate;
        saw_clock_fit |= !receiver.progress().acquired && receiver.progress().opening.clock_error_ppm.has_value();
        require(n <= block.size(), "parallel FSK consumed input it never observed");
        consumed += n;
        if(continuation_deadline && !resumed_at) {
            const auto last_present = receiver.progress().last_present_signal;
            if(last_present && last_present->first > continuation_start)resumed_at = last_present->first;
        }
        if (n != block.size()) break;
    }

    const auto progress = receiver.progress();
    const auto decode_time = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    const auto completion = receiver.physical_completion_input_tick();
    const auto payload = decoder.snapshot();
    std::cout << "case=" << case_name(test) << " clock_ppm=" << capture.clock_ppm
        << " delay_ms=" << capture.delay_ms << " doppler_hz=" << capture.doppler_hz
        << " acquired=" << progress.acquired << " verified_cycles=" << verified
        << " received_intervals=" << progress.intervals
        << " erased_bits=" << erased_bits
        << " ldpc_failed=" << payload.ldpc_failed_frames
        << " consumed=" << consumed << " offered=" << observed.size()
        << " quiet_start=" << capture.quiet_start << " completion=" << completion.value_or(0)
        << " busy_samples=" << busy_samples
        << " receiver_seconds=" << decode_time
        << " last_data=" << (progress.last_present_signal ? progress.last_present_signal->past_last : 0)
        << " failure=" << progress.failure << std::endl;
    if (test != Case::wrong_key && test != Case::cold_start)
        require(raw_points && saw_preamble_before_acquisition && unsliced_preamble && saw_timing_candidate &&
                saw_clock_fit && legacy_data_points && unsliced_data_points,
            "parallel FSK did not show pre-verified timing and measured scatter alongside legacy points");
    require(!decoder.result() && !payload.physical_end,
        "parallel FSK exposed authenticated content before independent physical completion");
    require(consumed == observed.size() || progress.physical_complete,
        "parallel FSK stopped consuming an actual PCM prefix without physical completion");
    if (test == Case::wrong_key || test == Case::cold_start) {
        require(!progress.acquired && !verified && !progress.intervals,
            "parallel FSK acquired an unrelated waveform address");
    } else if (test == Case::continued) {
        require(progress.acquired && verified >= expected_cycles &&
            progress.intervals > expected_intervals && progress.last_present_signal &&
            progress.last_present_signal->first > continuation_start,
            "parallel FSK did not resume addressed DATA beyond the missed marker");
        if(continuation_deadline)
            require(resumed_at && *resumed_at < *continuation_deadline,
                "parallel FSK missed the first continuing cadence with biased tones");
    } else {
        require(progress.acquired && verified == expected_cycles && !payload.ldpc_failed_frames,
            "parallel FSK did not verify all native coding cycles through actual 48 kHz PCM");
    }
    if(test == Case::bulk_timing_gap)
        require(progress.intervals == expected_intervals && erased_bits >= 2*bank::group_count*bank::data_cells,
            "Bulk parallel FSK did not retain both erased timing groups at their original DATA positions");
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
    const bool marker = test == Case::complete || test == Case::truncated_payload || test == Case::busy_lane ||
        test == Case::bulk_timing_gap;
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

void check_coding_layout(const Profile& profile) {
    const bank::Schedule schedule(profile);
    std::array<unsigned, detail::waveform_nonce_bits> observations{};
    unsigned fills = 0;
    for (unsigned group = 0; group < schedule.groups(); ++group) {
        std::array<bool, detail::waveform_nonce_bits / 8> bytes{};
        for (unsigned cell = 0; cell < schedule.nonce_size(); ++cell) {
            const auto bit = schedule.nonce_bit(cell, group);
            if (bit == observations.size()) {
                ++fills;
            } else {
                require(bit < observations.size(), "parallel FSK nonce mapped outside its fixed codeword");
                ++observations[bit];
                bytes[bit / 8] = true;
            }
        }
        require(std::ranges::count(bytes, true) <= 2 * schedule.nonce_observations(),
            "parallel FSK nonce mapped one missing group across more than two codeword bytes per observation");
    }
    require(fills == schedule.groups() * schedule.nonce_size() - schedule.nonce_observations() * observations.size() &&
        std::ranges::all_of(observations, [&](unsigned count) { return count == schedule.nonce_observations(); }),
        "parallel FSK nonce did not map all codeword bits to independent coordinates");

    std::array<unsigned, physical_interval_bits> data_positions{};
    for (std::size_t cell = 0; cell < schedule.interval_cadences() * schedule.data_size(); cell += 2) {
        for (unsigned group = 0; group < schedule.groups(); ++group) {
            const auto first = schedule.data_bit(cell, group);
            const auto second = schedule.data_bit(cell + 1, group);
            require(first < data_positions.size() && first % 2 == 1 && second == (first + 1) % data_positions.size(),
                "parallel FSK separated the two differential labels of one lane");
            ++data_positions[first];
            ++data_positions[second];
        }
    }
    require(std::ranges::all_of(data_positions, [&](unsigned count) { return count == schedule.observations; }),
        "parallel FSK did not map every DATA bit to an independent physical coordinate");
}

void check_diversity_loss_geometry(const Profile& profile) {
    const bank::Schedule schedule(profile);
    require(schedule.diverse()&&schedule.observations==8&&schedule.nonce_size()==128&&
        schedule.marker_size()==48&&schedule.data_size()==128,
        "parallel FSK diversity changed its public observation calendar");
    const auto counts=[&](const std::array<bool,bank::group_count>& missing) {
        std::array<unsigned,bank::group_count> received{};
        for(unsigned copy=0;copy<schedule.observations;++copy)
            for(unsigned physical=0;physical<bank::group_count;++physical)
                received[(physical+bank::diversity_lane_step*copy)%bank::group_count]+=!missing[physical];
        require(std::accumulate(received.begin(),received.end(),0U)==
            schedule.observations*(bank::group_count-13),
            "parallel FSK diversity counted erased observations as combining gain");
        return received;
    };
    std::array<bool,bank::group_count> missing{};
    for(unsigned i=0;i<13;++i)missing[i]=true;
    const auto contiguous=counts(missing);
    require(std::ranges::count(contiguous,4U)==14&&std::ranges::count(contiguous,5U)==12&&
        std::ranges::count(contiguous,6U)==6,
        "parallel FSK contiguous loss no longer has its four-observation minimum");
    missing.fill(false);
    for(unsigned i=0;i<13;++i)missing[bank::diversity_lane_step*i%bank::group_count]=true;
    const auto worst=counts(missing);
    require(std::ranges::count(worst,0U)==6,
        "parallel FSK correlated loss no longer has six completely erased logical lanes");
    // Eight consecutive positions in a 32-cycle are completely lost only
    // inside a missing run of length at least eight. Thirteen missing
    // physical pairs can form at most 13-8+1=6 such logical lanes. These
    // erase at most 12 RS bytes, leaving 28 of the 40 parity bytes for noise.
    require(2*std::ranges::count(worst,0U)<=12,
        "parallel FSK nonce exceeded its finite-code erasure reserve");
}

void bulk_nonce_through_loss() {
    SimulationSettings effects;
    effects.seed=929;
    effects.delay_ms=6.;
    effects.doppler_hz=10.;
    effects.baseband_ppm=100.;
    effects.spread_evolution=SpreadEvolution::gaussian;
    const auto received_power=30.+10.*std::log10(effects.transmit_watts)-effects.path_loss_db;
    effects.noise_dbm_hz=received_power-expected_snr-10.*std::log10(reference_bandwidth);
    const auto profile=resolve_snr_preset(Channel::acoustic,25.,channel_assumptions(effects)).profile;
    const bank::Schedule schedule(profile);
    auto short_profile=profile;
    short_profile.channel=Channel::acoustic_short;
    short_profile.short_acoustic_waveform=false;
    short_profile.interleave_depth=1;
    const bank::Schedule short_schedule(short_profile);
    auto native_profile=profile;
    native_profile.short_acoustic_waveform=false;
    apply_fsk_mode(native_profile,bank::mode_id);
    native_profile.interleave_depth=profile.interleave_depth;
    const bank::Schedule native_schedule(native_profile);
    constexpr std::string_view bulk_identity="datapump/fast/fsk/parallel/v4";
    constexpr std::string_view native_identity="datapump/fast/fsk/parallel/v2";
    require(schedule.nonce_diversity&&schedule.nonce_size()==2*bank::nonce_cells&&short_schedule.nonce_size()==bank::nonce_cells&&
        native_schedule.nonce_size()==bank::nonce_cells&&
        schedule.interval_size()==short_schedule.interval_size()&&schedule.marker_size()==short_schedule.marker_size()&&
        std::ranges::equal(bulk_identity,std::span<const std::uint8_t>(profile_id(profile)).first(bulk_identity.size()))&&
        std::ranges::equal(native_identity,std::span<const std::uint8_t>(profile_id(native_profile)).first(native_identity.size()))&&
        transmission_samples(profile,1)-transmission_samples(short_profile,1)==bank::nonce_cells*bank::cell_samples&&
        transmission_samples(profile,1)-transmission_samples(native_profile,1)==bank::nonce_cells*bank::cell_samples,
        "Bulk nonce diversity must have its own opening identity without adding DATA or terminal cells");
    check_coding_layout(profile);

    // Seven losses along the 15-step rotation form its longest erased run.
    // With two observations only its six adjacent pairs are lost twice.
    constexpr std::array missing{6U,21U,4U,19U,2U,17U,0U};
    std::array<bool,detail::waveform_nonce_bits> seen{};
    for(unsigned cell=0;cell<schedule.nonce_size();++cell)for(unsigned lane=0;lane<schedule.groups();++lane) {
        const auto bit=schedule.nonce_bit(cell,lane);
        if(bit<seen.size()&&std::ranges::find(missing,lane)==missing.end())seen[bit]=true;
    }
    unsigned lost_bytes=0;
    for(std::size_t bit=0;bit<seen.size();bit+=bank::nonce_bits_per_byte)
        lost_bytes+=!seen[bit];
    require(lost_bytes==12,"Bulk nonce fixture did not erase the worst-case 12 of 60 RS bytes");

    const std::optional<Crypto> key=fast_test::sequence_key();
    auto burst=transmit(profile,key,*effects.seed,plaintext);
    WaveformSettings settings{key,waveform_epoch};
    settings.nonce.emplace();
    std::mt19937_64 generator(*effects.seed ^ 0x46534b4e4f4e4345ULL);
    for(auto& byte:*settings.nonce)byte=static_cast<std::uint8_t>(generator());
    const auto opening=detail::transmit_waveform(profile,settings);
    const auto codeword=detail::encode_waveform_nonce(*settings.nonce);
    const auto nonce_start=bank::leading_samples+bank::training_cells*bank::cell_samples;
    for(unsigned lane=0;lane<schedule.groups();++lane) {
        using Complex=std::complex<double>;
        std::array<std::array<Complex,bank::observation_samples>,2> tones{};
        for(unsigned label=0;label<2;++label)for(unsigned i=0;i<bank::observation_samples;++i)
            tones[label][i]=std::polar(1.,-2.*std::numbers::pi*schedule.tone(lane,label)*i/bank::observation_samples);
        for(unsigned cell=0;cell<schedule.nonce_size();++cell) {
            const auto bit=schedule.nonce_bit(cell,lane);
            auto label=opening.label(detail::WaveformDomain::nonce,bank::training_cells+cell,lane,1);
            if(bit<codeword.size())label^=codeword[bit];
            std::array<Complex,2> tones_received{};
            const auto first=nonce_start+cell*bank::cell_samples;
            for(unsigned i=0;i<bank::observation_samples;++i)for(unsigned j=0;j<2;++j)
                tones_received[j]+=static_cast<Complex>(burst.pcm[first+i])*tones[j][i];
            require(std::norm(tones_received[label])>1.&&
                std::norm(tones_received[1U-label])<1.e-6*std::norm(tones_received[label]),
                "Bulk nonce carrier did not transmit its separately masked legal tone");
        }
    }

    remove_tone_groups(burst,missing);
    std::ranges::fill(std::span(burst.pcm).subspan(nonce_start,8*bank::cell_samples),std::complex<float>{});
    const auto capture=simulate(profile,effects,burst,false,expected_snr,PathModel::unequal_eight);
    const auto assumptions=receiver_assumptions_for_effects(profile,effects);
    check_receive(profile,assumptions,key,burst.intervals,capture,Case::complete);
    check_receive(profile,assumptions,std::optional<Crypto>(fast_test::sequence_key(19)),
        burst.intervals,capture,Case::wrong_key);
}

void diffuse_aurora(std::string_view variant, double snr, bool diverse=false) {
    constexpr std::array central_groups{12U, 13U, 14U, 15U, 16U, 17U, 18U};
    constexpr std::array dispersed_groups{2U, 6U, 10U, 17U, 22U, 25U, 30U};
    // A spread across one parity stresses neighboring differential labels.
    constexpr std::array odd_groups{1U, 3U, 5U, 7U, 9U, 11U, 13U};
    constexpr std::array severe_groups{1U, 3U, 5U, 7U, 9U, 11U, 13U, 15U, 17U, 19U, 23U, 27U, 31U};
    const bool holdout = variant == "holdout";
    const bool moderate = variant == "moderate";
    const bool clustered = variant == "clustered";
    constexpr std::array clustered_groups{0U,15U,30U,13U,28U,11U,26U,9U,24U,7U,22U,5U,20U};
    const bool eight_paths = variant == "wide" || variant == "severe" || holdout || moderate || clustered;
    std::span<const unsigned> groups;
    if (variant == "nominal") groups = central_groups;
    else if (variant == "wide") groups = dispersed_groups;
    else if (holdout) groups = odd_groups;
    else if (variant == "severe" || moderate) groups = severe_groups;
    else if (clustered) groups = clustered_groups;
    else require(variant == "clean", "unknown parallel FSK Aurora fixture");

    auto profile = capacity_profile(Channel::acoustic_short);
    apply_fsk_mode(profile, bank::mode_id);
    if(diverse)profile.fsk_observations=bank::diversity_observations;
    check_coding_layout(profile);
    if(diverse)check_diversity_loss_geometry(profile);
    SimulationSettings effects;
    effects.seed = moderate ? 20261211 : clustered ? 20261217 : holdout ? 20261207 : variant == "severe" ? 20261205 : eight_paths ? 20261204 : 20261203;
    effects.delay_ms = moderate ? 7.2 : eight_paths ? bank::max_delay_ms : 11.;
    effects.doppler_hz = moderate ? 12. : eight_paths ? bank::max_doppler_hz : 55.;
    effects.baseband_ppm = 100.;
    effects.baseband_phase_rad_sqrt_s = .5 * std::numbers::pi / 180.;
    effects.spread_evolution = SpreadEvolution::gaussian;
    const auto fraction = 1. - static_cast<double>(groups.size()) / bank::group_count;
    const auto intact_snr = snr - 10. * std::log10(fraction);
    const auto received_dbm = 30. + 10. * std::log10(effects.transmit_watts) - effects.path_loss_db;
    effects.noise_dbm_hz = received_dbm - intact_snr - 10. * std::log10(reference_bandwidth);
    const auto assumptions = receiver_assumptions_for_effects(profile, effects);
    const std::optional<Crypto> key = fast_test::sequence_key();
    std::vector<std::uint8_t> source(plaintext.begin(), plaintext.end());
    if (holdout) {
        source.resize(source.size() + 2 * capacity_source_bytes_per_cycle(profile, true));
        std::mt19937_64 bytes(*effects.seed ^ 0x46534b5041594c44ULL);
        std::ranges::generate(source, [&] { return static_cast<std::uint8_t>(bytes()); });
    }
    auto burst = transmit(profile, key, *effects.seed, source);
    if (!groups.empty()) remove_tone_groups(burst, groups);
    const auto path_model = (holdout || clustered) ? PathModel::unequal_eight : eight_paths ? PathModel::equal_eight : PathModel::native;
    const auto capture = simulate(profile, effects, burst, false, intact_snr, path_model);
    std::cout << "observations=" << profile.fsk_observations << " aurora=" << variant << " taps=" << (eight_paths ? 8 : 2) << " seed=" << *effects.seed
        << " lost_groups=" << groups.size() << " snr_after_loss=" << snr << " snr_intact=" << intact_snr
        << " source_bytes=" << source.size() << std::endl;
    check_receive(profile, assumptions, key, burst.intervals, capture, Case::complete, source);
    check_receive(profile, assumptions, std::optional<Crypto>(fast_test::sequence_key(19)),
        burst.intervals, capture, Case::wrong_key);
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
    const TransmittedBurst& burst, bool stress_reference = false) {
    const bank::Schedule schedule(profile);
    const std::optional<Crypto> foreign_key = fast_test::sequence_key(19);
    const std::vector<std::uint8_t> foreign_source((schedule.diverse()||schedule.single?2U:9U) * capacity_source_bytes_per_cycle(profile, true), 'b');
    const auto foreign_burst = transmit(profile, foreign_key, 417, foreign_source);
    SimulationSettings effects;
    effects.seed = 1781;
    effects.baseband_ppm = 100.;
    if(stress_reference) {
        effects.delay_ms = 11.;
        effects.doppler_hz = 55.;
        effects.spread_evolution = SpreadEvolution::gaussian;
    }
    effects.noise_dbm_hz.reset();
    const auto assumptions = receiver_assumptions_for_effects(profile, effects);
    auto first = simulate(profile, effects, burst, true);
    const auto foreign = simulate(profile, effects, foreign_burst, false);
    if(stress_reference) {
        // The reference and the first ten seconds of the opening contain a
        // different keyed signal. It is distinct from the later, matched
        // physically lockable signal in the tail below.
        const auto end=preroll_samples+10*bank::audio_rate;
        for(std::size_t i=0;i<end;++i)
            first.pcm[i]+=.25F*foreign.pcm[preroll_samples+i];
    }

    constexpr auto overlap = 7 * bank::audio_rate;
    constexpr auto sustained = degraded_samples + 10 * bank::audio_rate;
    // Put genuinely lockable DATA across the clear channel's fallback tick.
    const auto insert_at = first.quiet_start - schedule.marker_size() * bank::cell_samples +
        fallback_samples - overlap / 2;
    const auto sustained_start = first.quiet_start + bank::audio_rate / 4;
    const auto end = insert_at + overlap;
    const auto foreign_data = static_cast<std::size_t>(std::ceil(
        (preroll_samples + bank::leading_samples + schedule.first_data() * bank::cell_samples) /
        (1. + foreign.clock_ppm * 1.e-6)));
    require(foreign_data + sustained < foreign.quiet_start - schedule.marker_size() * bank::cell_samples,
        "parallel FSK foreign excerpt must exceed 90 seconds and end before its terminal");

    // Render signal and noise separately to give the foreign excerpt identical
    // noise samples in its standalone lock control and during the first tail.
    const auto signal_power = .5 * profile.amplitude * profile.amplitude;
    const auto noise_power = signal_power * (.5 * bank::audio_rate / reference_bandwidth) *
        std::pow(10., -expected_snr / 10.);
    std::mt19937_64 ambient(982435);
    std::normal_distribution<float> noise(0.F, std::sqrt(noise_power));
    std::vector<float> ambient_pcm(std::max(foreign.pcm.size(), sustained_start + sustained));
    float previous=0.F;
    std::ranges::generate(ambient_pcm, [&] {
        if(!stress_reference)return noise(ambient);
        previous=.85F*previous+std::sqrt(1.F-.85F*.85F)*noise(ambient);
        return previous;
    });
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

void check_diversity_noise(const Profile& profile,const std::optional<Crypto>& key) {
    const WaveformSettings receiving{key,waveform_epoch};
    Receiver receiver(profile,IntervalSink([](std::span<const float>) {
        throw Error("parallel FSK noise emitted an addressed DATA interval");
    }),{}, {}, {}, ReceiverInputModel::unknown,receiving);
    std::mt19937 random(20261219);
    std::normal_distribution<float> noise(0.F,.001F);
    std::array<float,1973> block;
    std::uint64_t observed=0;
    constexpr auto duration=128*bank::audio_rate;
    const auto started=std::chrono::steady_clock::now();
    while(observed<duration) {
        const auto count=std::min<std::uint64_t>(block.size(),duration-observed);
        for(unsigned i=0;i<count;++i) {
            // Repeated 6dB ambient steps exercise the lower onset proposer
            // and retry path without any addressed opening or history scan.
            const auto gain=((observed+i)/(2*bank::audio_rate))%2?2.F:1.F;
            block[i]=gain*noise(random);
        }
        require(receiver.consume(std::span(block).first(count))==count,
            "parallel FSK noise filled the bounded capture or stopped consuming");
        observed+=count;
    }
    const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
    require(!receiver.progress().acquired&&!receiver.progress().intervals&&
        !receiver.progress().physical_complete&&receiver.progress().failure.empty(),
        "parallel FSK mistook changing ambient noise for an addressed transmission");
    const auto single_pcm_bytes=bank::Schedule(profile).single ?
        (bank::single_marker_cells+bank::single_data_cells+3)*bank::cell_samples*sizeof(float) : 0U;
    require(receiver.workspace_bytes()<4U*1024*1024+single_pcm_bytes,
        "parallel FSK exceeded its bounded geometry-specific fixture workspace");
    std::cout<<"case=noise observed_seconds=128 receiver_seconds="<<elapsed
        <<" workspace_bytes="<<receiver.workspace_bytes()<<std::endl;
}

void diversity_physical_completion(unsigned mode=2) {
    auto profile=capacity_profile(Channel::acoustic_short);
    apply_fsk_mode(profile,bank::mode_id);
    if(mode==2)profile.fsk_observations=bank::diversity_observations;
    if(mode==0) {profile.fsk_groups=1;profile.carrier_hz=bank::single_carrier_hz;}
    if(mode==2) {check_coding_layout(profile);check_diversity_loss_geometry(profile);}
    SimulationSettings effects;
    effects.seed=1781;
    effects.delay_ms=mode==0?6.:bank::max_delay_ms;
    effects.doppler_hz=mode==0?10.:bank::max_doppler_hz;
    effects.baseband_ppm=bank::max_clock_ppm;
    effects.spread_evolution=SpreadEvolution::gaussian;
    const auto received_power=30.+10.*std::log10(effects.transmit_watts)-effects.path_loss_db;
    effects.noise_dbm_hz=received_power-expected_snr-10.*std::log10(reference_bandwidth);
    const auto assumptions=receiver_assumptions_for_effects(profile,effects);
    const std::optional<Crypto> key=fast_test::sequence_key();
    const auto burst=transmit(profile,key,*effects.seed,plaintext);
    const auto complete=simulate(profile,effects,burst,false);
    check_receive(profile,assumptions,key,burst.intervals,complete,Case::complete);
    check_receive(profile,assumptions,key,burst.intervals,complete,Case::early_eof);
    auto omitted=simulate(profile,effects,burst,true);
    check_receive(profile,assumptions,key,burst.intervals,omitted,Case::omitted_terminal);
    const auto existing=omitted.pcm.size();
    double noise_power=0.;
    for(auto value:std::span(omitted.pcm).last(bank::audio_rate))noise_power+=double(value)*value;
    std::mt19937 random(25);
    std::normal_distribution<float> noise(0.F,std::sqrt(noise_power/bank::audio_rate));
    omitted.pcm.resize(omitted.quiet_start+degraded_samples+bank::audio_rate);
    std::ranges::generate(std::span(omitted.pcm).subspan(existing),[&]{return noise(random);});
    check_receive(profile,assumptions,key,burst.intervals,omitted,Case::fallback);
    check_receive(profile,assumptions,key,burst.intervals,omitted,Case::busy_until_timeout);
    check_foreign_signal(profile,key,burst);
    check_diversity_noise(profile,key);
}

void reference_recovery() {
    auto profile=capacity_profile(Channel::acoustic_short);
    apply_fsk_mode(profile,bank::mode_id);
    profile.fsk_observations=bank::diversity_observations;
    const std::optional<Crypto> key=fast_test::sequence_key();
    const auto burst=transmit(profile,key,1781,plaintext);
    check_foreign_signal(profile,key,burst,true);
}

void bulk_bank_timing_gap() {
    SimulationSettings effects;
    effects.seed = 929;
    effects.delay_ms = 6.;
    effects.doppler_hz = 10.;
    effects.baseband_ppm = 100.;
    effects.spread_evolution = SpreadEvolution::gaussian;
    const auto received_power = 30. + 10. * std::log10(effects.transmit_watts) - effects.path_loss_db;
    effects.noise_dbm_hz = received_power - expected_snr - 10. * std::log10(reference_bandwidth);
    const auto profile = resolve_snr_preset(Channel::acoustic, 25., channel_assumptions(effects)).profile;
    require(profile.channel == Channel::acoustic && bank::matches(profile) &&
        profile.fsk_observations == 1 && profile.interleave_depth == 4,
        "Bulk Tested HF moderate did not select its one-observation FSK bank with four-frame interleaving");
    const auto assumptions = receiver_assumptions_for_effects(profile, effects);
    const std::optional<Crypto> key = fast_test::sequence_key();
    Bytes source(250);
    std::mt19937_64 random(419);
    for(auto& byte : source)byte = static_cast<std::uint8_t>(random());
    auto burst = transmit(profile, key, *effects.seed, source);

    // Damage two adjacent timing words in the first DATA cycle, after the
    // private bootstrap. The transmitter clock and source length stay fixed.
    const bank::Schedule schedule(profile);
    const auto data_first = bank::leading_samples + bank::cell_samples *
        (schedule.first_data() + cycle_intervals(profile) * schedule.interval_size());
    const auto gap_first = data_first + 14 * bank::cell_samples;
    constexpr auto gap_length = 3 * bank::audio_rate;
    require(gap_first + gap_length < burst.pcm.size() - schedule.marker_size() * bank::cell_samples,
        "Bulk parallel FSK fixture lost the DATA after its three-second timing gap");
    std::ranges::fill(std::span(burst.pcm).subspan(gap_first, gap_length), std::complex<float>{});
    const auto capture = simulate(profile, effects, burst, false);
    check_receive(profile, assumptions, key, burst.intervals, capture, Case::bulk_timing_gap, source);

    // With ambient noise already measured, a short broadband transient can
    // trigger the energy gate well before the real addressed opening. The
    // second offset puts the opening after the first search aperture but
    // before the last observations needed to rule out that candidate.
    const auto noise = std::span(capture.pcm).first(preroll_samples);
    const auto ambient_rms = std::sqrt(std::inner_product(noise.begin(), noise.end(), noise.begin(), 0.) / noise.size());
    constexpr auto transient_samples = 45 * bank::audio_rate / 1000;
    constexpr std::array transient_offsets{std::pair{1U, 850U}, std::pair{3U, 1400U}};
    for(const auto& [preroll_seconds, transient_lead_ms] : transient_offsets) {
        auto with_transient = capture;
        const auto extra_preroll = preroll_seconds * bank::audio_rate;
        const auto transient_lead = transient_lead_ms * bank::audio_rate / 1000;
        const auto transient_first = extra_preroll + preroll_samples + bank::leading_samples - transient_lead;
        with_transient.pcm.insert(with_transient.pcm.begin(), extra_preroll, 0.F);
        with_transient.quiet_start += extra_preroll;
        std::mt19937 ambient_random(29);
        std::normal_distribution<float> ambient(0.F, ambient_rms);
        std::ranges::generate(std::span(with_transient.pcm).first(extra_preroll), [&] {return ambient(ambient_random);});
        std::normal_distribution<float> impulse(0.F, 4. * ambient_rms);
        for (std::size_t i = 0; i < transient_samples; ++i) {
            const auto envelope = .5 - .5 * std::cos(2. * std::numbers::pi * i / transient_samples);
            with_transient.pcm[transient_first+i] += static_cast<float>(envelope * impulse(ambient_random));
        }
        check_receive(profile, assumptions, key, burst.intervals, with_transient, Case::bulk_timing_gap, source);
    }
}

void onset_acoustic_transient(bool single) {
    SimulationSettings effects;
    effects.seed = 929;
    effects.delay_ms = 6.;
    effects.doppler_hz = 10.;
    effects.baseband_ppm = 100.;
    effects.spread_evolution = SpreadEvolution::gaussian;
    const auto received_power = 30. + 10. * std::log10(effects.transmit_watts) - effects.path_loss_db;
    effects.noise_dbm_hz = received_power - expected_snr - 10. * std::log10(reference_bandwidth);
    auto profile = capacity_profile(Channel::acoustic_short);
    apply_fsk_mode(profile, bank::mode_id);
    if(single) {
        profile.fsk_groups=1;
        profile.carrier_hz=bank::single_carrier_hz;
    } else profile.fsk_observations=bank::diversity_observations;
    const auto assumptions = receiver_assumptions_for_effects(profile, effects);
    const std::optional<Crypto> key = fast_test::sequence_key();
    Bytes source(3);
    std::mt19937_64 random(419);
    for(auto& byte : source)byte = static_cast<std::uint8_t>(random());
    auto burst = transmit(profile, key, *effects.seed, source);

    const auto capture = simulate(profile, effects, burst, false);
    check_receive(profile, assumptions, key, burst.intervals, capture, Case::complete, source);

    // With ambient noise already measured, a short broadband transient can
    // trigger the energy gate well before the real addressed opening. The
    // onset puts the opening after the first search aperture but
    // before the last observations needed to rule out that candidate.
    const auto noise = std::span(capture.pcm).first(preroll_samples);
    const auto ambient_rms = std::sqrt(std::inner_product(noise.begin(), noise.end(), noise.begin(), 0.) / noise.size());
    constexpr auto transient_samples = 45 * bank::audio_rate / 1000;
    constexpr std::array transient_offsets{std::pair{3U, 1400U}};
    for(const auto& [preroll_seconds, transient_lead_ms] : transient_offsets) {
        auto with_transient = capture;
        const auto extra_preroll = preroll_seconds * bank::audio_rate;
        const auto transient_lead = transient_lead_ms * bank::audio_rate / 1000;
        const auto transient_first = extra_preroll + preroll_samples + bank::leading_samples - transient_lead;
        with_transient.pcm.insert(with_transient.pcm.begin(), extra_preroll, 0.F);
        with_transient.quiet_start += extra_preroll;
        std::mt19937 ambient_random(29);
        std::normal_distribution<float> ambient(0.F, ambient_rms);
        std::ranges::generate(std::span(with_transient.pcm).first(extra_preroll), [&] {return ambient(ambient_random);});
        std::normal_distribution<float> impulse(0.F, (single?40.:4.) * ambient_rms);
        for (std::size_t i = 0; i < transient_samples; ++i) {
            const auto envelope = .5 - .5 * std::cos(2. * std::numbers::pi * i / transient_samples);
            with_transient.pcm[transient_first+i] += static_cast<float>(envelope * impulse(ambient_random));
        }
        check_receive(profile, assumptions, key, burst.intervals, with_transient, Case::complete, source);
    }
}

void cold_start_fails_closed() {
    SimulationSettings effects;
    effects.seed=929;
    effects.delay_ms=6.;
    effects.doppler_hz=10.;
    effects.baseband_ppm=100.;
    effects.spread_evolution=SpreadEvolution::gaussian;
    const auto received_power=30.+10.*std::log10(effects.transmit_watts)-effects.path_loss_db;
    effects.noise_dbm_hz=received_power-expected_snr-10.*std::log10(reference_bandwidth);
    const std::optional<Crypto> key=fast_test::sequence_key();
    for(unsigned mode=0;mode<3;++mode) {
        auto profile=capacity_profile(Channel::acoustic_short);
        apply_fsk_mode(profile,bank::mode_id);
        if(mode==0) {profile.fsk_groups=1;profile.carrier_hz=bank::single_carrier_hz;}
        if(mode==2)profile.fsk_observations=bank::diversity_observations;
        const auto assumptions=receiver_assumptions_for_effects(profile,effects);
        const auto burst=transmit(profile,key,*effects.seed,plaintext);
        const auto capture=simulate(profile,effects,burst,false,expected_snr,PathModel::native,0);
        check_receive(profile,assumptions,key,burst.intervals,capture,Case::cold_start);
    }
}

void generous_preamble() {
    const std::array cases{std::pair{Channel::acoustic_short,true},std::pair{Channel::acoustic_short,false},
        std::pair{Channel::acoustic,false},std::pair{Channel::ssb,false}};
    for(const auto [channel,single]:cases) {
        SimulationSettings effects;
        effects.seed=929;
        effects.baseband_ppm=100.;
        effects.delay_ms=channel==Channel::ssb?1.:6.;
        effects.doppler_hz=channel==Channel::ssb?.5:10.;
        effects.spread_evolution=SpreadEvolution::gaussian;
        const auto received_power=30.+10.*std::log10(effects.transmit_watts)-effects.path_loss_db;
        effects.noise_dbm_hz=received_power-expected_snr-10.*std::log10(reference_bandwidth);
        auto profile=capacity_profile(channel);
        apply_fsk_mode(profile,single?"2-125spacing_15.625rate-FSK":
            channel==Channel::ssb?bank::ssb_mode_id:bank::mode_id);
        if(channel==Channel::acoustic_short&&!single)profile.fsk_observations=bank::diversity_observations;
        // Use the shared Short geometry under the full-length policy as
        // one real 1.4x case, including its special nonce diversity.
        if(channel==Channel::acoustic)profile.short_acoustic_waveform=true;
        const bank::Schedule base(profile);
        profile.generous_preamble=true;
        const bank::Schedule extended(profile);
        require(extended.first_data()==(base.first_data()*(channel==Channel::acoustic_short?6:7)+4)/5&&
            extended.interval_size()==base.interval_size()&&extended.nonce_size()==base.nonce_size(),
            "parallel FSK reserve changed a fixed nonce or payload interval");
        const auto assumptions=receiver_assumptions_for_effects(profile,effects);
        const std::optional<Crypto> key=fast_test::sequence_key();
        const Bytes source{'F','S','K'};
        const auto burst=transmit(profile,key,*effects.seed,source);
        const auto capture=simulate(profile,effects,burst,false);
        check_receive(profile,assumptions,key,burst.intervals,capture,Case::complete,source);
    }
}

void scenarios() {
    auto profile = capacity_profile(Channel::acoustic_short);
    apply_fsk_mode(profile, bank::mode_id);
    require(bank::matches(profile) && profile.sample_rate == bank::audio_rate,
        "parallel FSK fixture selected the wrong native profile");
    check_coding_layout(profile);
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

    effects.delay_ms = 6.;
    effects.doppler_hz = 10.;
    const auto moderate = receiver_assumptions_for_effects(profile, effects);
    auto nonce_capture = simulate(profile, effects, transient_burst, false);
    const auto nonce_sample = [&](unsigned cell) {
        const auto tx_sample = preroll_samples + bank::leading_samples + cell * bank::cell_samples;
        return static_cast<std::size_t>(std::llround(tx_sample / (1. + nonce_capture.clock_ppm * 1.e-6)));
    };
    const auto first_nonce = nonce_sample(bank::training_cells);
    const auto past_nonce = nonce_sample(bank::first_data_cell);
    // Receiver-side interference only during the nonce. Twenty-two
    // affected lanes can disturb more bytes than its 40 parity bytes can
    // erase. The spurs lie in the broad tone bands and outside the cores.
    constexpr unsigned disturbed_lanes = 22;
    std::array<double, disturbed_lanes> spur_frequencies{};
    for(unsigned i = 0; i < disturbed_lanes; ++i) {
        const auto lane = i * 13 % bank::group_count;
        const auto spur_bin = bank::center_bin(lane) + (lane % 2 ? 5 : -5);
        spur_frequencies[i] = spur_bin * bank::bin_hz;
    }
    for(auto tick = first_nonce; tick < past_nonce; ++tick) {
        const auto seconds = (tick - first_nonce) / double(bank::audio_rate);
        double spurs = 0.;
        for(unsigned i = 0; i < disturbed_lanes; ++i)
            spurs += std::sin(2. * std::numbers::pi * (spur_frequencies[i] * seconds + .37 * i * i));
        const auto edge = std::min({1., (tick - first_nonce) / 240., (past_nonce - tick - 1) / 240.});
        nonce_capture.pcm[tick] += static_cast<float>(.09 * edge * spurs);
    }
    for(auto& sample : nonce_capture.pcm)sample *= .5F;
    require(std::ranges::all_of(nonce_capture.pcm, [](float x) { return std::abs(x) < 1.F; }),
        "parallel FSK nonce fixture must leave input headroom");
    check_receive(profile, moderate, key, transient_burst.intervals, nonce_capture, Case::complete);
    check_receive(profile, moderate, key, transient_burst.intervals, nonce_capture, Case::early_eof);
    check_receive(profile, moderate, std::optional<Crypto>(fast_test::sequence_key(19)),
        transient_burst.intervals, nonce_capture, Case::wrong_key);

    // Fully losing one of the six initial held observations gives 24
    // erasures by itself. Use the extra forward opening observations to
    // qualify this capture before its independently impaired nonce.
    const auto erased_held = bank::held_cells.front();
    std::ranges::fill(std::span(nonce_capture.pcm).subspan(nonce_sample(erased_held),
        nonce_sample(erased_held+1)-nonce_sample(erased_held)),0.F);
    check_receive(profile, moderate, key, transient_burst.intervals, nonce_capture, Case::complete);
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc == 1) {
            bulk_bank_timing_gap();
            scenarios();
        } else if(argc==2&&std::string_view(argv[1])=="--acoustic-onset-transient") {
            onset_acoustic_transient(false);
            onset_acoustic_transient(true);
        } else if(argc==2&&std::string_view(argv[1])=="--bulk-timing-gap") {
            bulk_bank_timing_gap();
        } else if(argc==2&&std::string_view(argv[1])=="--bulk-nonce") {
            bulk_nonce_through_loss();
        } else if(argc==2&&std::string_view(argv[1])=="--diversity-physical") {
            diversity_physical_completion();
        } else if(argc==2&&std::string_view(argv[1])=="--single-physical") {
            diversity_physical_completion(0);
        } else if(argc==2&&std::string_view(argv[1])=="--bank-physical") {
            diversity_physical_completion(1);
        } else if(argc==2&&std::string_view(argv[1])=="--reference-recovery") {
            reference_recovery();
        } else if(argc==2&&std::string_view(argv[1])=="--cold-start") {
            cold_start_fails_closed();
        } else if(argc==2&&std::string_view(argv[1])=="--preamble-reserve") {
            generous_preamble();
        } else {
            require((argc == 3 || argc == 4) &&
                (std::string_view(argv[1]) == "--aurora"||std::string_view(argv[1]) == "--diversity"),
                "use --aurora|--diversity clean|nominal|wide|holdout|severe|moderate|clustered [SNR after carrier loss]");
            const bool diverse=std::string_view(argv[1]) == "--diversity";
            const auto snr = argc == 4 ? std::stod(argv[3]) : diverse?.55:12.;
            require(std::isfinite(snr), "parallel FSK fixture needs a finite SNR");
            diffuse_aurora(argv[2], snr, diverse);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "parallel Fast FSK contract: " << error.what() << '\n';
        return 1;
    }
}
