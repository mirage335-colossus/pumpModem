#include "blind-fsk-check.hpp"

#include "blind-reception.hpp"
#include "blind-source.hpp"
#include "helper-beacon.hpp"
#include "processing-telemetry.hpp"
#include "word-search.hpp"
#include "../block-reception/long-receiver.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace matrix_detector_mockup {
namespace {

constexpr std::uint64_t public_key = 0x5e43c18bd341ULL;
constexpr std::uint64_t first_public_ordinal = 40;
constexpr unsigned ordinal_hypotheses = 8;
constexpr double onset_tolerance_samples = .1 * sample_rate_hz;
constexpr RadioPowerSettings public_radio{.full_output_mw = 10000., .fsk_mw = 20., .beacon = BeaconMode::WithFsk};

struct BlindDraw {
    std::uint64_t seed, ordinal;
    std::array<int, 2> words;
    double leading_seconds, arrival_samples, carrier_hz, drift_hz_per_s, clock_ppm;
};

constexpr BlindDraw flat_draw{0xc501d931ad4b7e6eULL, 45, {721, 58}, 6.401, 39.375, -7.8, .064, 112.};
constexpr BlindDraw off_draw{0x0d5c73b692e5417fULL, 43, {452, 859}, 9.147, -22.875, .29, .006, 34.};
constexpr std::array moderate_draws{
    BlindDraw{0xdf4b5375f25b8393ULL, 41, {817, 43}, 2.821, -57.125, 6.6, -.082, -167.},
    BlindDraw{0x82a8f5f6120490c1ULL, 47, {312, 1003}, 7.392, 93.75, -12.1, .053, 128.},
    BlindDraw{0x720435967668e4b8ULL, 44, {2, 835}, 16.207, 187.375, 3.9, .109, 252.},
};
constexpr std::array adverse_draws{
    BlindDraw{0xb82393242b7a0d03ULL, 42, {659, 108}, 3.851, 15.625, -5.7, -.133, -135.},
    BlindDraw{0x36fdb40482637741ULL, 46, {74, 772}, 10.419, -129.75, 11.8, .073, 196.},
    BlindDraw{0x4103f3b34716bb8bULL, 40, {518, 317}, 14.713, 62.125, 9.5, -.114, -241.},
};
constexpr std::array<std::uint64_t, 4> smoke_null_seeds{
    0x5822533746991c36ULL, 0xc0439915ca53f628ULL, 0x974de6d035a1dab4ULL, 0x7a629464dd86201fULL,
};
constexpr std::array<std::uint64_t, 4> measured_null_seeds{
    0x41283b8d9d9880edULL, 0x3dcbc6d15bec4d5dULL, 0xd01b2274836a74d5ULL, 0x3405e8d618e512a1ULL,
};
constexpr auto covered_null_seed = 0x5484b9d3e58e1b1eULL;
constexpr auto linear_adverse_null_seed = 0x74a2c5e1d9347f6bULL;

BlindReceiverConfig receiver_config(double width_hz, double delay_seconds, BeaconMode mode = BeaconMode::WithFsk) {
    BlindReceiverConfig config;
    config.key = public_key;
    config.lowest_first_ordinal = first_public_ordinal;
    config.first_ordinal_hypotheses = ordinal_hypotheses;
    auto radio = public_radio;
    radio.beacon = mode;
    config.band = radio_layout(radio).cover_band;
    config.assumed_diffuse_width_hz = width_hz;
    config.assumed_delay_seconds = delay_seconds;
    return config;
}

BlindScenario source_scenario(const BlindDraw& draw, double energy_db, double width_hz, double delay_seconds) {
    BlindScenario source;
    source.seed = draw.seed;
    source.key = public_key;
    source.first_ordinal = draw.ordinal;
    source.words = draw.words;
    source.onset_samples = draw.leading_seconds * sample_rate_hz;
    source.radio = public_radio;
    source.channel.block_energy_over_noise_db = energy_db;
    source.channel.arrival_offset_samples = draw.arrival_samples;
    source.channel.oscillator_offset_hz = draw.carrier_hz;
    source.channel.oscillator_drift_hz_per_second = draw.drift_hz_per_s;
    source.channel.sample_clock_error_ppm = draw.clock_ppm;
    source.channel.diffuse_doppler_width_hz = width_hz;
    source.channel.delayed_path_seconds = delay_seconds;
    return source;
}

bool expectation(bool condition, std::string_view name, const char* description) {
    if (!condition)
        std::fprintf(stderr, "%.*s: %s\n", static_cast<int>(name.size()), name.data(), description);
    return condition;
}

bool render(std::string_view name, const BlindScenario& scenario, BlindCapture& capture) {
    std::string error;
    if (!render_blind_capture(scenario, capture, &error)) return expectation(false, name, error.c_str());
    return expectation(capture.iq.size() == blind_record_samples, name, "raw capture length changed with source activity");
}

bool accepted(Decision decision) {
    return decision == Decision::PerToneAccepted || decision == Decision::CoherentAccepted ||
           decision == Decision::SoftAccepted;
}

const char* decision_name(Decision decision) {
    if (accepted(decision)) return "data";
    if (decision == Decision::ScoredAbsent) return "quiet";
    if (decision == Decision::TransmitExpectation) return "tx";
    return "unscored";
}

bool has_closure(const BlindReception& result) {
    return std::any_of(result.receipts.begin(), result.receipts.end(),
                       [](const auto& receipt) { return receipt.completed; });
}

bool has_word(const BlindReception& result, std::size_t slot, std::uint64_t ordinal, int word) {
    return std::any_of(result.receipts.begin(), result.receipts.end(), [&](const auto& receipt) {
        return receipt.slot == slot && receipt.ordinal == ordinal && accepted(receipt.decision) && receipt.word == word;
    });
}

bool check_support(std::string_view name, const BlindReception& result, std::size_t sample_size) {
    bool passed = true;
    if (result.helper) {
        passed &= expectation(result.helper->ready_sample <= sample_size && result.helper->track_end_sample <= sample_size,
                              name, "Helper fit or track used samples outside the capture");
    }
    std::size_t ready = 0;
    if (result.data_onset_samples) {
        ready = result.data_ready_sample;
        passed &= expectation(*result.data_onset_samples >= 0. && *result.data_onset_samples < ready &&
                              ready <= sample_size,
                              name, "DATA acquisition used samples outside the capture");
    }
    std::optional<std::size_t> previous_slot;
    unsigned quiet = 0;
    bool completed = false;
    for (const auto& receipt : result.receipts) {
        passed &= expectation(receipt.sample_ready >= ready && receipt.sample_ready <= sample_size,
                              name, "receipt is out of order or exceeds capture support");
        if (previous_slot) {
            passed &= expectation(receipt.slot > *previous_slot, name, "slot receipts are not strictly ordered");
            if (receipt.slot != *previous_slot + 1) quiet = 0;
        }
        quiet = receipt.decision == Decision::ScoredAbsent ? quiet + 1 : 0;
        if (accepted(receipt.decision)) {
            passed &= expectation(result.data_onset_samples && result.first_ordinal && receipt.ordinal &&
                                  receipt.word >= 0 && receipt.word < 1024,
                                  name, "word was accepted without DATA timing, ordinal, or valid ten-bit output");
        }
        if (receipt.completed) {
            passed &= expectation(!completed && quiet >= 2, name, "completion lacks two adjacent physical absences");
            completed = true;
        }
        previous_slot = receipt.slot;
        ready = receipt.sample_ready;
    }
    return passed;
}

struct Outcome {
    bool helper{}, helper_timed{}, data{}, data_timed{}, ordinal{}, words{}, closure{}, full{};
    unsigned accepted_slots{};
    double helper_error_samples{}, helper_seconds{}, data_error_samples{}, data_seconds{}, closure_seconds{};
    double receiver_cpu_seconds{std::numeric_limits<double>::quiet_NaN()};
};

// The receiver call has ended by the time any source identity or support is evaluated.
Outcome evaluate(const BlindScenario& scenario, const BlindCapture& capture, double input_offset,
                 const BlindReception& result) {
    Outcome outcome;
    outcome.helper = result.helper.has_value();
    if (result.helper && capture.helper_onset_samples) {
        if (result.helper->onset_observed) {
            outcome.helper_error_samples = result.helper->onset_samples + input_offset - *capture.helper_onset_samples;
            outcome.helper_timed = std::abs(outcome.helper_error_samples) <= onset_tolerance_samples;
        }
        outcome.helper_seconds = (result.helper->ready_sample + input_offset - *capture.helper_onset_samples) /
                                 sample_rate_hz;
    }
    outcome.data = result.data_onset_samples.has_value();
    if (result.data_onset_samples) {
        outcome.data_error_samples = *result.data_onset_samples + input_offset - capture.actual_onset_samples;
        outcome.data_timed = std::abs(outcome.data_error_samples) <= onset_tolerance_samples;
        outcome.data_seconds = (result.data_ready_sample + input_offset - capture.actual_onset_samples) / sample_rate_hz;
    }
    const auto first = scenario.first_ordinal;
    outcome.ordinal = result.first_ordinal == first;
    outcome.words = has_word(result, 0, first, scenario.words[0]) && has_word(result, 1, first + 1, scenario.words[1]);
    outcome.accepted_slots = std::count_if(result.receipts.begin(), result.receipts.end(),
                                           [](const auto& receipt) { return accepted(receipt.decision); });
    const auto closed = std::find_if(result.receipts.begin(), result.receipts.end(),
                                    [](const auto& receipt) { return receipt.completed; });
    if (closed != result.receipts.end()) {
        outcome.closure = true;
        outcome.closure_seconds = (closed->sample_ready + input_offset - capture.actual_onset_samples) / sample_rate_hz;
        const double rate_scale = 1. + scenario.channel.sample_clock_error_ppm * 1e-6;
        const double earliest = capture.signal_end_samples + 2. * sample_count * rate_scale - onset_tolerance_samples;
        outcome.full = outcome.data_timed && outcome.ordinal && outcome.words && outcome.accepted_slots == 2 &&
            closed->slot == 3 && closed->sample_ready + input_offset >= earliest;
    }
    return outcome;
}

struct HelperTruth {
    const SimulationSettings& channel;
    double carrier_reference_samples;
};

bool run(std::string_view name, const BlindScenario& scenario, const BlindCapture& capture, std::size_t input_offset,
         std::size_t input_count, const BlindReceiverConfig& config, BlindReception& result, Outcome& outcome,
         std::optional<HelperTruth> independent_helper = {}) {
    std::string error;
    if (!expectation(input_offset <= capture.iq.size() && input_count <= capture.iq.size() - input_offset,
                     name, "test crop extends outside real IQ")) return false;
    const auto input = std::span<const IqSample>(capture.iq).subspan(input_offset, input_count);
    const auto started = std::clock();
    if (!receive_blind_fsk(input, config, result, nullptr, &error)) return expectation(false, name, error.c_str());
    const auto stopped = std::clock();
    outcome = evaluate(scenario, capture, input_offset, result);
    if (started != std::clock_t{-1} && stopped != std::clock_t{-1})
        outcome.receiver_cpu_seconds = double(stopped - started) / CLOCKS_PER_SEC;
    std::printf("%.*s helper=%d helper_timed=%d data=%d data_timed=%d ordinal=%d words=%d close=%d full=%d data_slots=%u "
                "trials=%zu assisted=%zu apertures=%zu max=%.3f wall=%.3fs cpu=%.3fs clip=%zu/%zu",
                static_cast<int>(name.size()), name.data(), outcome.helper, outcome.helper_timed, outcome.data,
                outcome.data_timed, outcome.ordinal, outcome.words, outcome.closure, outcome.full,
                outcome.accepted_slots, result.ordinal_trials, result.assisted_trials, result.pilot_apertures,
                result.maximum_score_ratio, result.processing_seconds,
                outcome.receiver_cpu_seconds, capture.clip_count, capture.iq.size());
    if (result.maximum_acquisition_score) std::printf(" max_acquisition=%.3f", *result.maximum_acquisition_score);
    if (result.helper && capture.helper_onset_samples) {
        const auto& helper = *result.helper;
        const auto truth = independent_helper.value_or(HelperTruth{scenario.channel, capture.actual_onset_samples});
        const double rate_scale = 1. + truth.channel.sample_clock_error_ppm * 1e-6;
        const double elapsed = (helper.onset_samples + input_offset - truth.carrier_reference_samples) /
                               (sample_rate_hz * rate_scale);
        const double actual_carrier = (truth.channel.oscillator_offset_hz +
                                       elapsed * truth.channel.oscillator_drift_hz_per_second) / rate_scale;
        const double actual_drift = truth.channel.oscillator_drift_hz_per_second / (rate_scale * rate_scale);
        if (helper.onset_observed) std::printf(" helper_error=%+.2f samples", outcome.helper_error_samples);
        std::printf(" helper_edge=%d acquired=%.3fs cfo_error=%+.3f Hz drift_error=%+.3f Hz/s "
                    "clock=%+.1f/%+.1f ppm reliable=%d tracks_to=%.3fs",
                    helper.onset_observed, outcome.helper_seconds,
                    helper.carrier_hz - actual_carrier, helper.drift_hz_per_s - actual_drift,
                    helper.clock_ppm, truth.channel.sample_clock_error_ppm, helper.clock_reliable,
                    (helper.track_end_sample + double(input_offset) - *capture.helper_onset_samples) / sample_rate_hz);
    }
    if (outcome.data)
        std::printf(" data_error=%+.2f samples acquired=%.3fs", outcome.data_error_samples, outcome.data_seconds);
    if (result.first_ordinal) std::printf(" chosen_ordinal=%" PRIu64, *result.first_ordinal);
    if (scenario.emission == BlindEmission::Data || scenario.emission == BlindEmission::DataWithoutHelper)
        std::printf(" known_data=[%" PRIu64 ":%d,%d]", scenario.first_ordinal, scenario.words[0], scenario.words[1]);
    if (outcome.closure) std::printf(" closed=%.3fs", outcome.closure_seconds);
    for (const auto& receipt : result.receipts) {
        std::printf(" [%zu %s %d %.2f @%zu%s]", receipt.slot, decision_name(receipt.decision), receipt.word,
                    receipt.score_ratio, receipt.sample_ready, receipt.completed ? " done" : "");
    }
    std::putchar('\n');
    return check_support(name, result, input.size());
}

bool run(std::string_view name, const BlindScenario& scenario, const BlindCapture& capture,
         const BlindReceiverConfig& config, BlindReception& result, Outcome& outcome,
         std::optional<HelperTruth> independent_helper = {}) {
    return run(name, scenario, capture, 0, capture.iq.size(), config, result, outcome, independent_helper);
}

bool prefix_receipts_match(const BlindReception& whole, const BlindReception& truncated, std::size_t limit) {
    const auto supported = std::count_if(whole.receipts.begin(), whole.receipts.end(),
                                         [=](const auto& receipt) { return receipt.sample_ready <= limit; });
    if (static_cast<std::size_t>(supported) > truncated.receipts.size()) return false;
    const auto boundary = truncated.receipts.begin() + supported;
    return std::equal(whole.receipts.begin(), whole.receipts.begin() + supported,
                      truncated.receipts.begin(), boundary, [](const auto& a, const auto& b) {
        return a.slot == b.slot && a.ordinal == b.ordinal && a.decision == b.decision && a.word == b.word &&
               a.score_ratio == b.score_ratio && a.sample_ready == b.sample_ready && a.completed == b.completed;
    }) && std::all_of(boundary, truncated.receipts.end(), [](const auto& receipt) {
        return receipt.decision == Decision::Unscored && !receipt.completed;
    });
}

bool check_processing_assignments(const BlindCapture& capture, const BlindReceiverConfig& config,
                                  const BlindReception& unmonitored) {
    ProcessingTelemetry processing;
    BlindReception measured;
    auto cpu = config;
    cpu.compute = BlindCompute::Cpu;
    if (!receive_blind_fsk(capture.iq, cpu, measured, nullptr, nullptr, &processing)) return false;
    processing.finish();
    const auto snapshot = processing.snapshot();
    const auto row = [&](ProcessingStage stage) -> const auto& {
        return snapshot.rows[static_cast<std::size_t>(stage)];
    };
    double assigned_seconds = 0.;
    for (const auto& item : snapshot.rows) assigned_seconds += item.total_seconds;
    const auto& fft = row(ProcessingStage::Transform);
    const auto& search = row(ProcessingStage::WordSearch);
    const bool ok = snapshot.finished && !snapshot.any_active() && assigned_seconds > 0.
        && assigned_seconds <= snapshot.elapsed_seconds && row(ProcessingStage::Helper).assignments == 1
        && row(ProcessingStage::Filter).work_units > 0 && fft.assignments > 0 && fft.work_units > 0
        && search.assignments == fft.assignments && search.work_units > 0 && search.work_units % 1024 == 0
        && row(ProcessingStage::WordSearchGpu).assignments == 0
        && row(ProcessingStage::Fine).assignments >= measured.receipts.size()
        && row(ProcessingStage::Readout).assignments == 0
        && measured.first_ordinal == unmonitored.first_ordinal
        && measured.data_ready_sample == unmonitored.data_ready_sample
        && measured.data_onset_samples == unmonitored.data_onset_samples
        && measured.receipts.size() == unmonitored.receipts.size()
        && prefix_receipts_match(unmonitored, measured, capture.iq.size());
    return expectation(ok, "processing telemetry", "assignment accounting or same-IQ receipt parity failed");
}

bool check_eof(const BlindScenario& scenario, const BlindCapture& capture, const BlindReceiverConfig& config,
               const BlindReception& complete, std::string_view name, double quiet_prefix) {
    const auto cut = static_cast<std::size_t>(capture.nominal_end_samples + quiet_prefix * sample_count);
    BlindReception cropped;
    Outcome outcome;
    return run(name, scenario, capture, 0, cut, config, cropped, outcome) &&
        expectation(outcome.words && !outcome.closure && prefix_receipts_match(complete, cropped, cut),
                    name, "same supported DATA prefix changed or a partial quiet suffix closed the message");
}

bool check_late_start(const BlindScenario& scenario, const BlindCapture& capture, const BlindReceiverConfig& config) {
    constexpr std::string_view name = "recording begins mid-burst";
    const auto start = static_cast<std::size_t>(capture.actual_onset_samples + 4. * sample_rate_hz);
    BlindReception result;
    Outcome outcome;
    if (!run(name, scenario, capture, start, capture.iq.size() - start, config, result, outcome)) return false;
    if (!outcome.data) {
        return expectation(!outcome.closure && outcome.accepted_slots == 0, name,
                           "late recording admitted DATA without acquiring a supported word boundary");
    }
    const double rate_scale = 1. + scenario.channel.sample_clock_error_ppm * 1e-6;
    const double expected = capture.actual_onset_samples + sample_count * rate_scale;
    const auto ordinal = scenario.first_ordinal + 1;
    const auto closed = std::find_if(result.receipts.begin(), result.receipts.end(),
                                    [](const auto& receipt) { return receipt.completed; });
    const double earliest = capture.signal_end_samples + 2. * sample_count * rate_scale - onset_tolerance_samples;
    return expectation(std::abs(*result.data_onset_samples + start - expected) <= onset_tolerance_samples &&
                       result.first_ordinal == ordinal && has_word(result, 0, ordinal, scenario.words[1]) &&
                       outcome.accepted_slots == 1 &&
                       (closed == result.receipts.end() || (closed->slot == 2 && closed->sample_ready + start >= earliest)),
                       name, "late receiver invented more than the supported second word or its physical quiet suffix");
}

bool check_independent_helper(const BlindReceiverConfig& config) {
    constexpr std::string_view name = "DATA with independent carrier pair";
    auto data = source_scenario(off_draw, 24., 0., 0.);
    data.emission = BlindEmission::DataWithoutHelper;
    constexpr BlindDraw pilot_draw{0xb23912d1c1b788fdULL, 40, {0, 1}, 4.681, .137, 1.49, 0., off_draw.clock_ppm};
    auto pilot = source_scenario(pilot_draw, 24., 0., 0.);
    pilot.emission = BlindEmission::PairOnly;
    auto silent = pilot;
    silent.emission = BlindEmission::Silent;
    BlindCapture capture, separate_pilots, separate_noise;
    if (!render(name, data, capture) || !render(name, pilot, separate_pilots) || !render(name, silent, separate_noise))
        return false;
    if (!expectation(separate_pilots.helper_onset_samples && separate_pilots.signal_end_samples < capture.signal_end_samples,
                     name, "the independent pilot fixture must end before the DATA")) return false;
    for (std::size_t i = 0; i < capture.iq.size(); ++i)
        capture.iq[i] += separate_pilots.iq[i] - separate_noise.iq[i];
    capture.helper_onset_samples = separate_pilots.helper_onset_samples;
    const HelperTruth helper_truth{pilot.channel, separate_pilots.actual_onset_samples};
    auto unaided_config = config;
    unaided_config.enable_helper_assistance = false;
    BlindReception assisted, unaided;
    Outcome x, y;
    if (!run(name, data, capture, config, assisted, x, helper_truth) ||
        !run("same IQ, assistance disabled", data, capture, unaided_config, unaided, y, helper_truth)) return false;
    return expectation(x.helper && x.full && y.full && assisted.assisted_trials > 0 && unaided.assisted_trials == 0 &&
                       assisted.data_onset_samples == unaided.data_onset_samples &&
                       assisted.data_ready_sample == unaided.data_ready_sample,
                       name, "a wrong-frequency Helper changed independently observed DATA timing or completion");
}

bool check_edge_fade(const BlindReceiverConfig& config) {
    constexpr std::string_view name = "DATA with erased leading quarter";
    constexpr BlindDraw draw{0x0a7e1039652df843ULL, 44, {170, 841}, 8.75, 0., 0., 0., 0.};
    auto data = source_scenario(draw, 28., 0., 0.);
    data.emission = BlindEmission::DataWithoutHelper;
    data.radio.beacon = BeaconMode::Off;
    auto silent = data;
    silent.emission = BlindEmission::Silent;
    BlindCapture capture, noise;
    if (!render(name, data, capture) || !render(name, silent, noise)) return false;

    const auto start = static_cast<std::size_t>(capture.actual_onset_samples);
    constexpr auto faded = sample_count / 4;
    constexpr auto transition = fft_size;
    constexpr double depth = 1.e-4;
    for (std::size_t k = 0; k < faded + transition; ++k) {
        const double phase = std::numbers::pi * (k > faded ? k - faded : 0) / transition;
        const auto gain = static_cast<float>(depth + (1. - depth) * .5 * (1. - std::cos(phase)));
        const auto i = start + k;
        capture.iq[i] = noise.iq[i] + gain * (capture.iq[i] - noise.iq[i]);
    }

    BlindReception blind;
    Outcome outcome;
    const bool blind_returned = run(name, data, capture, config, blind, outcome);

    LongReceiver configured({.first_ordinal = data.first_ordinal, .key = data.key,
                             .doppler_width_hz = 0., .excess_delay_seconds = 0., .cutoff = 22.,
                             .evidence = LongEvidence::Coherent, .search_apertures = false});
    auto available = std::span<const IqSample>(capture.iq).subspan(start - long_guard_samples);
    bool reference_passed = true;
    for (unsigned slot = 0; slot < 4; ++slot) {
        const auto step = configured.push(available);
        if (!expectation(step.receipt.has_value() && step.consumed <= available.size(), name,
                         "known-calendar comparator lacked a complete supported slot")) return false;
        available = available.subspan(step.consumed);
        const auto& receipt = *step.receipt;
        const bool expected_data = slot < data.words.size();
        std::printf("edge-fade same-IQ known calendar slot=%u candidate=%d score=%.3f completion=%d\n",
                    slot, receipt.candidate_word, receipt.score, receipt.completed);
        reference_passed &= receipt.first_ordinal == data.first_ordinal + slot &&
            receipt.outcome == (expected_data ? LongOutcome::Present : LongOutcome::Absent) &&
            (!expected_data || receipt.candidate_word == data.words[slot]) && receipt.completed == (slot == 3);
    }
    const bool baseline = expectation(reference_passed, name, "same-IQ known-calendar comparator failed");
    const bool independent = expectation(blind_returned && outcome.full, name,
                                         "blind DATA lost a word or closure after an edge fade");
    return baseline && independent;
}

struct NullControl {
    const char* name;
    BlindEmission emission;
    bool helper;
};

constexpr std::array null_controls{
    NullControl{"noise only", BlindEmission::Silent, false},
    NullControl{"single pilot", BlindEmission::SinglePilot, false},
    NullControl{"pilot pair only", BlindEmission::PairOnly, true},
    NullControl{"full beacon only", BlindEmission::BeaconOnly, true},
};

struct NullSummary {
    unsigned checked{}, false_closures{};
    double maximum_score{};
};

bool check_control(const NullControl& control, BlindScenario scenario, const BlindReceiverConfig& config,
                   NullSummary* measured = nullptr) {
    scenario.emission = control.emission;
    BlindCapture capture;
    BlindReception result;
    Outcome outcome;
    if (!render(control.name, scenario, capture) || !run(control.name, scenario, capture, config, result, outcome))
        return false;
    bool passed = expectation(!outcome.closure, control.name, "control was reported as a completed message");
    if (measured) {
        ++measured->checked;
        measured->false_closures += outcome.closure;
        measured->maximum_score = std::max(measured->maximum_score, result.maximum_score_ratio);
    } else {
        passed &= expectation(outcome.helper == control.helper, control.name, "unexpected Helper detection");
        passed &= expectation(!outcome.data && outcome.accepted_slots == 0 && !result.first_ordinal.has_value(),
                              control.name, "no-DATA control acquired timing, an ordinal, or a word");
    }
    return passed;
}

void add_impairments(BlindScenario& scenario) {
    scenario.noise_correlation = .58;
    scenario.adc_clip = .32;
    scenario.interferer = BlindInterferer{103., .1};
}

struct Group {
    const char* name;
    unsigned trials{}, helper{}, helper_timed{}, data{}, data_timed{}, ordinal{}, words{}, full{}, false_closure{};
    double receiver_cpu_seconds{};

    void add(const Outcome& outcome) {
        ++trials;
        helper += outcome.helper;
        helper_timed += outcome.helper_timed;
        data += outcome.data;
        data_timed += outcome.data_timed;
        ordinal += outcome.ordinal;
        words += outcome.words;
        full += outcome.full;
        false_closure += outcome.closure && !outcome.full;
        receiver_cpu_seconds += outcome.receiver_cpu_seconds;
    }

    void report() const {
        std::printf("%s: helper %u/%u, helper timed %u/%u, data %u/%u, data timed %u/%u, ordinal %u/%u, "
                    "both words %u/%u, full %u/%u, false closures %u/%u, CPU %.3fs\n",
                    name, helper, trials, helper_timed, trials, data, trials, data_timed, trials, ordinal, trials,
                    words, trials, full, trials, false_closure, trials, receiver_cpu_seconds);
    }
};

bool measured_pair(const BlindScenario& baseline, const BlindScenario& altered, const BlindReceiverConfig& config,
                   bool preserve_noise_prefix, Group& original, Group& changed) {
    BlindCapture a, b;
    BlindReception first, second;
    Outcome x, y;
    if (!render(original.name, baseline, a) || !render(changed.name, altered, b)) return false;
    bool passed = expectation(a.iq.size() == b.iq.size() && a.actual_onset_samples == b.actual_onset_samples &&
                              a.signal_end_samples == b.signal_end_samples && a.iq != b.iq,
                              changed.name, "paired capture support or IQ did not change as expected");
    if (preserve_noise_prefix) {
        const auto prefix = static_cast<std::size_t>(a.actual_onset_samples - 2. * sample_rate_hz);
        passed &= expectation(std::equal(a.iq.begin(), a.iq.begin() + prefix, b.iq.begin()) && b.power.cover_mw > 0.,
                              changed.name, "cover altered leading background or was not transmitted");
    } else {
        passed &= expectation(a.clip_count == 0 && b.clip_count > 0, changed.name, "ADC stress did not clip samples");
    }
    if (!run(original.name, baseline, a, config, first, x)) return false;
    if (!run(changed.name, altered, b, config, second, y)) return false;
    original.add(x);
    changed.add(y);
    passed &= expectation(!(x.closure && !x.full) && !(y.closure && !y.full), changed.name,
                          "a completed receipt did not match the transmitted pair and physical quiet support");
    return passed;
}

} // namespace

bool check_blind_fsk() {
    const auto config = receiver_config(0., 0.);
    auto scenario = source_scenario(flat_draw, 42., 0., 0.);
    scenario.helper_lead_seconds = 1.913;
    BlindCapture capture;
    BlindReception complete, wrong_key;
    Outcome full, unkeyed;
    if (!render("flat", scenario, capture) || !run("flat", scenario, capture, config, complete, full)) return false;
    bool passed = expectation(full.helper_timed && full.full, "flat",
                              "cold acquisition did not find the independent Helper, both words, and quiet slots");
    passed &= expectation(complete.assisted_trials > 0 && complete.pilot_apertures > 0, "flat",
                          "known-good Helper did not produce any received phase observations");
    passed &= check_processing_assignments(capture, config, complete);

    auto changed_lead = scenario;
    changed_lead.helper_lead_seconds = .271;
    BlindCapture changed_capture;
    BlindReception changed_result;
    Outcome changed;
    if (!render("flat with shifted Helper", changed_lead, changed_capture)) return false;
    passed &= run("flat with shifted Helper", changed_lead, changed_capture, config, changed_result, changed);
    passed &= expectation(changed.helper_timed && changed.full,
                          "flat with shifted Helper", "shifting only the Helper onset changed the DATA verdict");

    auto off_source = source_scenario(off_draw, 42., 0., 0.);
    off_source.radio.beacon = BeaconMode::Off;
    off_source.emission = BlindEmission::DataWithoutHelper;
    const auto off_config = receiver_config(0., 0., BeaconMode::Off);
    BlindCapture off_capture;
    BlindReception off_result;
    Outcome off;
    if (!render("flat DATA alone", off_source, off_capture)) return false;
    passed &= run("flat DATA alone", off_source, off_capture, off_config, off_result, off);
    passed &= expectation(off.full && !off.helper, "flat DATA alone", "cold FSK without Helper did not complete");
    passed &= check_independent_helper(config);
    passed &= check_edge_fade(off_config);

    passed &= check_eof(scenario, capture, config, complete, "EOF before first quiet slot ends", .6);
    passed &= check_eof(scenario, capture, config, complete, "EOF before second quiet slot ends", 1.4);
    passed &= check_late_start(scenario, capture, config);
    const auto no_full_word_start = static_cast<std::size_t>(capture.actual_onset_samples + 13. * sample_rate_hz);
    BlindReception tail;
    Outcome incomplete;
    passed &= run("recording begins inside last word", scenario, capture, no_full_word_start,
                  capture.iq.size() - no_full_word_start, config, tail, incomplete);
    passed &= expectation(!incomplete.data && !incomplete.closure && incomplete.accepted_slots == 0,
                          "recording begins inside last word", "one partial word acquired DATA or closed the message");

    auto unkeyed_config = config;
    unkeyed_config.key ^= 0xe27cba393938ULL;
    passed &= run("wrong key", scenario, capture, unkeyed_config, wrong_key, unkeyed);
    const bool same_helper = wrong_key.helper && complete.helper &&
        wrong_key.helper->onset_samples == complete.helper->onset_samples &&
        wrong_key.helper->ready_sample == complete.helper->ready_sample;
    passed &= expectation(same_helper && !unkeyed.data && !unkeyed.closure && !wrong_key.first_ordinal.has_value() &&
                          unkeyed.accepted_slots == 0, "wrong key", "wrong key admitted keyed DATA or affected Helper detection");

    auto outside = scenario;
    outside.first_ordinal = first_public_ordinal + ordinal_hypotheses + 5;
    BlindCapture outside_capture;
    BlindReception outside_result;
    Outcome unprovisioned;
    if (!render("outside ordinal menu", outside, outside_capture)) return false;
    passed &= run("outside ordinal menu", outside, outside_capture, config, outside_result, unprovisioned);
    passed &= expectation(unprovisioned.helper && !unprovisioned.data && !unprovisioned.closure &&
                          !outside_result.first_ordinal.has_value() &&
                          unprovisioned.accepted_slots == 0, "outside ordinal menu", "receiver invented DATA in the declared menu");

    for (std::size_t i = 0; i < null_controls.size(); ++i) {
        auto no_data = scenario;
        no_data.seed = smoke_null_seeds[i];
        passed &= check_control(null_controls[i], no_data, config);
    }
    return passed;
}

bool measure_blind_fsk() {
    const auto moderate = receiver_config(.5, .001);
    const auto adverse = receiver_config(.8, .002);
    NullSummary nulls;
    bool passed = true;
    for (std::size_t i = 0; i < null_controls.size(); ++i) {
        auto no_data = source_scenario(adverse_draws[i % adverse_draws.size()], 26., .8, .0025);
        no_data.seed = measured_null_seeds[i];
        add_impairments(no_data);
        passed &= check_control(null_controls[i], no_data, adverse, &nulls);
    }

    auto no_data_covered = source_scenario(moderate_draws[0], 26., .5, .001);
    no_data_covered.seed = covered_null_seed;
    no_data_covered.radio.cover_mode = CoverPowerMode::RelativeToFsk;
    no_data_covered.radio.cover_value = 10.;
    auto no_data_linear = source_scenario(adverse_draws[0], 26., .8, .0025);
    no_data_linear.seed = linear_adverse_null_seed;
    passed &= check_control({"moderate covered beacon only", BlindEmission::BeaconOnly, true},
                            no_data_covered, moderate, &nulls);
    passed &= check_control({"adverse linear beacon only", BlindEmission::BeaconOnly, true},
                            no_data_linear, adverse, &nulls);
    std::printf("Held-out no-DATA controls: false closures %u/%u, largest fine score ratio %.3f, fixed cutoff %.3f\n",
                nulls.false_closures, nulls.checked, nulls.maximum_score, adverse.cutoff_multiple);

    Group baseline{"moderate"}, cover{"moderate + integrated 10 dB cover"};
    for (std::size_t i = 0; i < moderate_draws.size(); ++i) {
        auto source = source_scenario(moderate_draws[i], 26., .5, .001);
        source.helper_lead_seconds = .51 + .31 * i;
        auto covered = source;
        covered.radio.cover_mode = CoverPowerMode::RelativeToFsk;
        covered.radio.cover_value = 10.;
        passed &= measured_pair(source, covered, moderate, true, baseline, cover);
    }
    baseline.report();
    cover.report();

    auto unaided = source_scenario(moderate_draws.front(), 26., .5, .001);
    unaided.emission = BlindEmission::DataWithoutHelper;
    BlindCapture unaided_capture;
    BlindReception unaided_result;
    Outcome unaided_outcome;
    Group helper_removed{"first moderate seed with Helper removed"};
    if (render(helper_removed.name, unaided, unaided_capture) &&
        run(helper_removed.name, unaided, unaided_capture, moderate, unaided_result, unaided_outcome)) {
        passed &= expectation(unaided_capture.band.flat_lower_hz == moderate.band.flat_lower_hz &&
                              unaided_capture.band.flat_upper_hz == moderate.band.flat_upper_hz &&
                              unaided_capture.high_pilot_mw == 0. && unaided_capture.low_pilot_mw == 0. &&
                              unaided_capture.auxiliary_mean_mw == 0.,
                              helper_removed.name, "matched band changed or Helper energy remained in the source");
        passed &= expectation(!unaided_outcome.closure || unaided_outcome.full, helper_removed.name,
                              "a completed receipt did not match the transmitted pair and physical quiet support");
        helper_removed.add(unaided_outcome);
    } else {
        passed = false;
    }
    helper_removed.report();

    Group linear{"adverse linear and white"}, nonlinear{"adverse colored/clipped + interferer"};
    for (std::size_t i = 0; i < adverse_draws.size(); ++i) {
        auto source = source_scenario(adverse_draws[i], 26., .8, .0025);
        source.helper_lead_seconds = .68 + .37 * i;
        auto impaired = source;
        add_impairments(impaired);
        passed &= measured_pair(source, impaired, adverse, false, linear, nonlinear);
    }
    linear.report();
    nonlinear.report();
    return passed;
}


namespace {

struct RouteReceipt {
    BlindReception reception;
    ProcessingSnapshot processing;
};

bool receive_word_search_route(std::string_view fixture, const char* route, const BlindCapture& capture,
                               const BlindReceiverConfig& config, BlindCompute compute, RouteReceipt& result) {
    auto selected = config;
    selected.compute = compute;
    ProcessingTelemetry monitor;
    std::string error;
    const auto started = std::chrono::steady_clock::now();
    if (!receive_blind_fsk(capture.iq, selected, result.reception, nullptr, &error, &monitor))
        return expectation(false, fixture, error.c_str());
    const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    monitor.finish();
    result.processing = monitor.snapshot();
    const auto stage = [&](ProcessingStage value) -> const ProcessingRow& {
        return result.processing.rows[static_cast<std::size_t>(value)];
    };
    const auto& fft = stage(ProcessingStage::Transform);
    const auto& cpu = stage(ProcessingStage::WordSearch);
    const auto& gpu = stage(ProcessingStage::WordSearchGpu);
    const auto& fine = stage(ProcessingStage::Fine);
    std::printf("Matrix word-search receiver %.*s %s ordinals=%u samples=%zu wall=%.6fs "
                "cpu-fft=%" PRIu64 "/%" PRIu64 "/%.6fs cpu-words=%" PRIu64 "/%" PRIu64 "/%.6fs "
                "gpu-words=%" PRIu64 "/%" PRIu64 "/%.6fs fine=%" PRIu64 "/%" PRIu64 "/%.6fs",
                static_cast<int>(fixture.size()), fixture.data(), route, config.first_ordinal_hypotheses,
                capture.iq.size(), elapsed, fft.assignments, fft.work_units, fft.total_seconds,
                cpu.assignments, cpu.work_units, cpu.total_seconds, gpu.assignments, gpu.work_units,
                gpu.total_seconds, fine.assignments, fine.work_units, fine.total_seconds);
    if (result.processing.process_cpu_seconds)
        std::printf(" process-cpu=%.6fs", *result.processing.process_cpu_seconds);
    if (result.processing.word_search_gpu_setup_seconds)
        std::printf(" gpu-setup=%.6fs", *result.processing.word_search_gpu_setup_seconds);
    if (result.processing.word_search_gpu_command_seconds)
        std::printf(" gpu-command=%.6fs", *result.processing.word_search_gpu_command_seconds);
    const auto& io = result.processing.word_search_gpu_io;
    if (io.row_bytes)
        std::printf(" gpu-rows=%" PRIu64 " gpu-maps=%" PRIu64 " gpu-results=%" PRIu64
                    " gpu-upload=%.6fs gpu-readback=%.6fs gpu-refine=%.6fs",
                    io.row_bytes, io.map_bytes, io.result_bytes, io.upload_seconds, io.readback_seconds, io.refine_seconds);
    if (!result.processing.word_search_gpu_memory.empty())
        std::printf(" placement=%s", result.processing.word_search_gpu_memory.c_str());
    if (!result.processing.word_search_device.empty())
        std::printf(" device=%s", result.processing.word_search_device.c_str());
    if (!result.processing.word_search_detail.empty())
        std::printf(" detail=%s", result.processing.word_search_detail.c_str());
    std::putchar('\n');

    return expectation(check_support(fixture, result.reception, capture.iq.size())
        && result.processing.finished && !result.processing.any_active()
        && fft.work_units > 0 && cpu.work_units + gpu.work_units > 0
        && (compute != BlindCompute::Cpu || (cpu.work_units > 0 && gpu.work_units == 0))
        && (compute != BlindCompute::Vulkan || (gpu.work_units > 0 && cpu.work_units == 0))
        && (std::string_view(route) != "auto-warm" || (cpu.work_units > 0 && gpu.work_units > 0)),
        fixture, "receive counters did not match the requested CPU/GPU route");
}

bool equal_route_receipts(const RouteReceipt& baseline, const RouteReceipt& changed, std::size_t limit) {
    const auto& a = baseline.reception;
    const auto& b = changed.reception;
    const auto words = [](const ProcessingSnapshot& processing) {
        return processing.rows[static_cast<std::size_t>(ProcessingStage::WordSearch)].work_units
            + processing.rows[static_cast<std::size_t>(ProcessingStage::WordSearchGpu)].work_units;
    };
    return a.data_onset_samples == b.data_onset_samples && a.data_ready_sample == b.data_ready_sample
        && a.first_ordinal == b.first_ordinal && a.maximum_acquisition_score == b.maximum_acquisition_score
        && a.maximum_score_ratio == b.maximum_score_ratio && a.ordinal_trials == b.ordinal_trials
        && a.receipts.size() == b.receipts.size() && prefix_receipts_match(a, b, limit)
        && words(baseline.processing) == words(changed.processing);
}

bool receive_word_search_fixture(std::string_view fixture, const BlindScenario& scenario,
                                const BlindReceiverConfig& config, bool active) {
    BlindCapture capture;
    RouteReceipt cpu;
    if (!render(fixture, scenario, capture) ||
        !receive_word_search_route(fixture, "cpu", capture, config, BlindCompute::Cpu, cpu)) return false;
    const auto actual = evaluate(scenario, capture, 0, cpu.reception);
    if (active) {
        const auto quiet = [&](std::size_t slot, bool completed) {
            return std::any_of(cpu.reception.receipts.begin(), cpu.reception.receipts.end(), [&](const auto& receipt) {
                return receipt.slot == slot && receipt.decision == Decision::ScoredAbsent && receipt.completed == completed;
            });
        };
        if (!expectation(actual.full && !actual.helper && quiet(2, false) && quiet(3, true),
                         fixture, "CPU baseline did not recover both known words and both physical quiet slots")) return false;
    } else if (!expectation(!actual.helper && !actual.data && !has_closure(cpu.reception) && actual.accepted_slots == 0
                         && !cpu.reception.first_ordinal, fixture, "CPU baseline admitted DATA in the noise-only capture")) {
        return false;
    }
    RouteReceipt automatic_first, forced, automatic_warm, cpu_repeat;
    if (!receive_word_search_route(fixture, "auto-first", capture, config, BlindCompute::Automatic, automatic_first)
        || !receive_word_search_route(fixture, "vulkan-warm", capture, config, BlindCompute::Vulkan, forced)
        || !receive_word_search_route(fixture, "auto-warm", capture, config, BlindCompute::Automatic, automatic_warm)
        || !receive_word_search_route(fixture, "cpu-repeat", capture, config, BlindCompute::Cpu, cpu_repeat)) return false;
    return expectation(equal_route_receipts(cpu, automatic_first, capture.iq.size())
        && equal_route_receipts(cpu, forced, capture.iq.size())
        && equal_route_receipts(cpu, automatic_warm, capture.iq.size())
        && equal_route_receipts(cpu, cpu_repeat, capture.iq.size()), fixture,
        "same-IQ CPU, Vulkan and automatic routes disagreed on receiver receipts or total search work");
}

} // namespace

int check_word_search_reception() {
    auto config = receiver_config(0., 0., BeaconMode::Off);
    config.first_ordinal_hypotheses = 32;
    config.enable_helper_assistance = false;
    auto active = source_scenario(off_draw, 42., 0., 0.);
    active.radio.beacon = BeaconMode::Off;
    active.emission = BlindEmission::DataWithoutHelper;
    auto noise = active;
    noise.seed = smoke_null_seeds.front();
    noise.emission = BlindEmission::Silent;
    const bool active_passed = receive_word_search_fixture("unassisted DATA", active, config, true);
    const bool noise_passed = receive_word_search_fixture("noise-only broad miss", noise, config, false);
    return active_passed && noise_passed ? 0 : 1;
}

} // namespace matrix_detector_mockup
