#include "unassisted-link-check.hpp"

#include "replay.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace matrix_detector_mockup {
namespace {

constexpr double block_seconds = sample_count / double(sample_rate_hz);
constexpr int left_guard_samples = 64;
constexpr double left_guard_seconds = double(left_guard_samples) / sample_rate_hz;
constexpr double loss_db = 150.;
constexpr int expected_word = 173;
constexpr int word_count = 1024;
constexpr double absent_score = -std::numeric_limits<double>::infinity();

struct Seeds {
    std::uint64_t calibration, data, blank;
};

constexpr Seeds short_seeds{0x303c497b1e85d200ULL, 0x6bea18a352cf2780ULL, 0xc5e84322ad6fae00ULL};
constexpr Seeds long_seeds{0x15b0a96472ddc8a0ULL, 0x7a418eeb94c13860ULL, 0xbc250f632d502d80ULL};
constexpr Seeds quiet_seeds{0x261a0ae78bda4100ULL, 0x85351f02cc846940ULL, 0xd41ef70829a36b00ULL};
constexpr Seeds arrival_seeds{0x46af2e863b194880ULL, 0x990cbd57ed14a340ULL, 0xe10679fbc8b21540ULL};
constexpr Seeds qualify_seeds{0x57fa2815c94067c0ULL, 0x1f242ac9dfe37ac0ULL, 0xbb87ba8385c5ade0ULL};
constexpr Seeds clock_seeds{0x711a34f52e11cd00ULL, 0x596a7d12c7d4d7c0ULL, 0xd351a399ac17bb60ULL};
constexpr Seeds wide_clock_seeds{0x333c59b7de8297c0ULL, 0x864fd2908c3115e0ULL, 0xefa0b815c96d5700ULL};
constexpr std::uint64_t wide_clock_screen_seed = 0x09d35ba17a62b8c0ULL;
constexpr unsigned qualification_calibration = 63, qualification_blank = 64, qualification_data = 12;

struct Draws {
    unsigned calibration, data, blank;
};

constexpr Draws clock_draws{15, 8, 8};
constexpr Draws wide_clock_draws{31, 8, 32};
constexpr int wide_clock_maximum_ppm = 32;
constexpr int wide_clock_step_ppm = 4;
constexpr int wide_clock_rate_count = (2 * wide_clock_maximum_ppm) / wide_clock_step_ppm + 1;

struct DiffuseChannel {
    double width_hz, delay_seconds;
};

enum class Mismatch { None, Compound, Carrier, Arrival, Clock, Delay };

struct Case {
    const char* name;
    SimulationProfile profile;
    double tx_mw;
    double noise_dbm_hz;
    unsigned copies;
    Draws draws{15, 8, 8};
    SimulationEvidence evidence{SimulationEvidence::Receiver};
    Mismatch mismatch{Mismatch::None};
    std::optional<DiffuseChannel> diffuse{};
    std::optional<unsigned> covariance_lag{};
    std::optional<double> search_arrival_offset_samples{};
    std::optional<double> frozen_cutoff{};
    std::optional<double> search_clock_offset_ppm{};
    bool wide_sample_clock{};

    double received_dbm() const { return 10. * std::log10(tx_mw) - loss_db; }
    double carrier_noise() const { return received_dbm() - noise_dbm_hz; }
    double block_energy() const { return carrier_noise() + 10. * std::log10(block_seconds); }
    double active_word_seconds() const { return (copies / 2) * block_seconds; }
};

constexpr auto flat = SimulationProfile::Flat;
constexpr auto moderate = SimulationProfile::DiffuseModerate;
constexpr auto disturbed = SimulationProfile::DiffuseDisturbed;
constexpr std::array cases{
    Case{"Moderate", moderate, 100., -140., 2},
    Case{"Disturbed", disturbed, 100., -130., 8},
    Case{"Moderate", moderate, 10., -140., 8},
    Case{"Flat", flat, 2., -140., 32},
    Case{"Moderate", moderate, 2., -140., 16},
    Case{"Moderate", moderate, 2., -140., 32},
    Case{"Moderate", moderate, 2., -140., 64, {7, 6, 6}},
    Case{"Disturbed", disturbed, 2., -140., 64, {7, 6, 6}},
};
constexpr std::array smoke_cases{
    Case{"Moderate", moderate, 100., -140., 2, {1, 1, 1}},
    Case{"Flat", flat, 2., -140., 16, {1, 1, 1}},
};
constexpr auto word_receipts = SimulationEvidence::WordReceipts;
constexpr std::array long_cases{
    Case{"Moderate", moderate, 2., -140., 256, {7, 6, 6}, word_receipts},
    Case{"Moderate", moderate, 10., -140., 32, {15, 8, 8}, word_receipts},
    Case{"Disturbed", disturbed, 100., -130., 32, {15, 8, 8}, word_receipts},
    Case{"Moderate offset/clock/delay mismatch", moderate, 10., -140., 32, {15, 8, 8}, word_receipts,
         Mismatch::Compound},
};
constexpr DiffuseChannel quiet_channel{.1, .0005};
constexpr std::array quiet_cases{
    Case{.name = "Quiet diffuse", .profile = moderate, .tx_mw = 2., .noise_dbm_hz = -140.,
         .copies = 64, .evidence = word_receipts, .diffuse = quiet_channel},
    Case{.name = "Quiet diffuse", .profile = moderate, .tx_mw = 2., .noise_dbm_hz = -140.,
         .copies = 128, .evidence = word_receipts, .diffuse = quiet_channel},
    Case{.name = "Quiet diffuse", .profile = moderate, .tx_mw = 2., .noise_dbm_hz = -140.,
         .copies = 128, .evidence = word_receipts, .diffuse = quiet_channel, .covariance_lag = 8},
};
constexpr Draws sync_draws{7, 8, 6};
constexpr std::array sync_cases{
    Case{"Moderate nominal", moderate, 10., -140., 32, sync_draws, word_receipts},
    Case{"Moderate carrier offset +0.15 Hz", moderate, 10., -140., 32, sync_draws, word_receipts, Mismatch::Carrier},
    Case{"Moderate arrival +24 samples", moderate, 10., -140., 32, sync_draws, word_receipts, Mismatch::Arrival},
    Case{"Moderate receive clock +30 ppm", moderate, 10., -140., 32, sync_draws, word_receipts, Mismatch::Clock},
    Case{"Moderate delay template 0 ms", moderate, 10., -140., 32, sync_draws, word_receipts, Mismatch::Delay},
};
constexpr std::array arrival_cases{
    Case{.name = "Moderate arrival +24.375 samples", .profile = moderate, .tx_mw = 10., .noise_dbm_hz = -140.,
         .copies = 32, .evidence = word_receipts, .search_arrival_offset_samples = 24.375},
    Case{.name = "Moderate arrival -47.625 samples", .profile = moderate, .tx_mw = 10., .noise_dbm_hz = -140.,
         .copies = 32, .evidence = word_receipts, .search_arrival_offset_samples = -47.625},
};
constexpr std::array qualify_cases{
    Case{.name = "Moderate nominal arrival", .profile = moderate, .tx_mw = 10., .noise_dbm_hz = -140.,
         .copies = 32, .evidence = word_receipts, .search_arrival_offset_samples = 0.},
    Case{.name = "Moderate arrival +18.625 samples", .profile = moderate, .tx_mw = 10., .noise_dbm_hz = -140.,
         .copies = 32, .evidence = word_receipts, .search_arrival_offset_samples = 18.625},
    Case{.name = "Moderate arrival -35.125 samples", .profile = moderate, .tx_mw = 10., .noise_dbm_hz = -140.,
         .copies = 32, .evidence = word_receipts, .search_arrival_offset_samples = -35.125},
};
constexpr Case clock_null{
    .name = "Moderate clock, common silent geometry", .profile = moderate, .tx_mw = 10., .noise_dbm_hz = -140.,
    .copies = 32, .draws = clock_draws, .evidence = word_receipts,
    .search_arrival_offset_samples = 0., .search_clock_offset_ppm = 0.
};
constexpr std::array clock_cases{
    Case{.name = "Moderate sample clock +30 ppm", .profile = moderate, .tx_mw = 10., .noise_dbm_hz = -140.,
         .copies = 32, .draws = clock_draws, .evidence = word_receipts,
         .search_arrival_offset_samples = 0., .search_clock_offset_ppm = 30.},
    Case{.name = "Moderate sample clock -29.4 ppm, arrival +12.875 samples", .profile = moderate,
         .tx_mw = 10., .noise_dbm_hz = -140., .copies = 32, .draws = clock_draws, .evidence = word_receipts,
         .search_arrival_offset_samples = 12.875, .search_clock_offset_ppm = -29.4},
};
constexpr std::array wide_clock_cases{
    Case{.name = "Moderate wide clock nominal", .profile = moderate, .tx_mw = 10., .noise_dbm_hz = -140.,
         .copies = 32, .draws = wide_clock_draws, .evidence = word_receipts,
         .search_arrival_offset_samples = 0., .search_clock_offset_ppm = 0., .wide_sample_clock = true},
    Case{.name = "Moderate wide clock +15 ppm, arrival +12.875 samples", .profile = moderate,
         .tx_mw = 10., .noise_dbm_hz = -140., .copies = 32, .draws = wide_clock_draws, .evidence = word_receipts,
         .search_arrival_offset_samples = 12.875, .search_clock_offset_ppm = 15., .wide_sample_clock = true},
    Case{.name = "Moderate wide clock +14 ppm, arrival -18.625 samples", .profile = moderate,
         .tx_mw = 10., .noise_dbm_hz = -140., .copies = 32, .draws = wide_clock_draws, .evidence = word_receipts,
         .search_arrival_offset_samples = -18.625, .search_clock_offset_ppm = 14., .wide_sample_clock = true},
    Case{.name = "Moderate wide clock -30 ppm, arrival +7.375 samples", .profile = moderate,
         .tx_mw = 10., .noise_dbm_hz = -140., .copies = 32, .draws = wide_clock_draws, .evidence = word_receipts,
         .search_arrival_offset_samples = 7.375, .search_clock_offset_ppm = -30., .wide_sample_clock = true},
};

enum class Method { Energy, Covariance, Flat, Selected, Arrival, ClockArrival, Combined, WideCombined,
                    NominalAdmission, Native };
constexpr std::array method_names{"Energy", "Covariance", "Flat coherent", "Selected score", "Arrival covariance",
                                  "Clock and arrival covariance", "Combined rule", "Wide clock rule",
                                  "Nominal admission", "Native policy"};
constexpr auto arrival = static_cast<std::size_t>(Method::Arrival);
constexpr auto clock_arrival = static_cast<std::size_t>(Method::ClockArrival);
constexpr auto combined = static_cast<std::size_t>(Method::Combined);
constexpr auto wide_combined = static_cast<std::size_t>(Method::WideCombined);
constexpr auto nominal_admission = static_cast<std::size_t>(Method::NominalAdmission);
constexpr auto native = static_cast<std::size_t>(Method::Native);

struct Candidate {
    double score{absent_score};
    int word{-1};
};

Candidate candidate(const Snapshot& snapshot, Method method) {
    if (method == Method::Arrival) return {snapshot.soft_arrival_score, snapshot.soft_arrival_word};
    if (method == Method::ClockArrival) return {snapshot.soft_clock_arrival_score, snapshot.soft_clock_arrival_word};
    if (method == Method::WideCombined) {
        const auto static_best = candidate(snapshot, Method::Combined);
        auto clock_best = candidate(snapshot, Method::ClockArrival);
        clock_best.score /= soft_clock_scale;
        return clock_best.score > static_best.score ? clock_best : static_best;
    }
    if (method == Method::Combined || method == Method::NominalAdmission) {
        auto energy = candidate(snapshot, Method::Energy);
        auto covariance = candidate(snapshot, Method::Covariance);
        energy.score /= soft_energy_cutoff;
        covariance.score /= soft_covariance_cutoff;
        if (method == Method::NominalAdmission) return covariance.score > 1. ? covariance : energy;
        auto delayed = candidate(snapshot, Method::Arrival);
        delayed.score /= soft_static_arrival_scale;
        return std::max({energy, covariance, delayed}, [](Candidate a, Candidate b) { return a.score < b.score; });
    }
    if (method == Method::Selected) {
        if (!snapshot.soft_available || !(snapshot.soft_cutoff > 0.)) return {};
        const auto branch = static_cast<unsigned>(snapshot.soft_detector);
        int word = -1;
        if (snapshot.soft_detector == SoftDetector::ArrivalCovariance) word = snapshot.soft_arrival_word;
        else if (snapshot.soft_detector == SoftDetector::ClockArrivalCovariance) word = snapshot.soft_clock_arrival_word;
        else if (branch < snapshot.soft_branch_words.size()) word = snapshot.soft_branch_words[branch];
        return {snapshot.soft_score / snapshot.soft_cutoff, word};
    }
    const auto branch = static_cast<unsigned>(method);
    if (branch >= snapshot.soft_branch_words.size()) return {};
    return {snapshot.soft_branch_scores[branch], snapshot.soft_branch_words[branch]};
}

bool valid(Candidate value) {
    return std::isfinite(value.score) && value.word >= 0 && value.word < word_count;
}

bool check_selected_timing_words() {
    Snapshot snapshot;
    snapshot.soft_available = true;
    snapshot.soft_score = 9.;
    snapshot.soft_cutoff = 6.;
    snapshot.soft_arrival_word = 17;
    snapshot.soft_clock_arrival_word = 23;
    snapshot.soft_detector = SoftDetector::ArrivalCovariance;
    const auto static_word = candidate(snapshot, Method::Selected);
    snapshot.soft_detector = SoftDetector::ClockArrivalCovariance;
    const auto clock_word = candidate(snapshot, Method::Selected);
    return static_word.word == 17 && clock_word.word == 23 && static_word.score == 1.5 && clock_word.score == 1.5;
}

struct Counts {
    unsigned correct{}, wrong{}, missed{}, completed{};
    unsigned blank_records{}, tail_hits{}, quiet_hits{};
};

struct Result {
    std::array<double, native> cutoff{};
    std::array<Counts, method_names.size()> counts{};
    unsigned active_words{}, tail_words{}, quiet_words{};
    std::size_t blocks{}, stored_rows{}, trace_bytes{};
    double max_sampled_peak_mw{}, max_record_seconds{}, max_processing_seconds{};
    double sum_arrival_error_samples{}, max_arrival_error_samples{};
    double max_clock_error_ppm{};
    std::string error;
};

bool fully_quiet(const TraceBlock& receipt, const Trace& trace) {
    const auto earlier_blocks = trace.settings.label_copies / 2 - 1;
    const double start = receipt.row_start_seconds - earlier_blocks * block_seconds;
    return start - left_guard_seconds + 1e-9 >= trace.modeled_source_end_seconds;
}

bool simulate_record(const Case& scenario, bool with_data, std::uint64_t seed,
                     Trace& trace, std::string& error) {
    auto settings = settings_for(scenario.profile);
    settings.label_copies = scenario.copies;
    settings.block_energy_over_noise_db = scenario.block_energy();
    if (scenario.diffuse) {
        settings.diffuse_doppler_width_hz = scenario.diffuse->width_hz;
        settings.delayed_path_seconds = scenario.diffuse->delay_seconds;
    }
    const bool compound = scenario.mismatch == Mismatch::Compound;
    if (compound || scenario.mismatch == Mismatch::Carrier) settings.oscillator_offset_hz = .15;
    if (compound || scenario.mismatch == Mismatch::Arrival) settings.arrival_offset_samples = 24.;
    if (compound || scenario.mismatch == Mismatch::Clock) settings.sample_clock_error_ppm = 30.;
    RadioPowerSettings radio;
    radio.fsk_mw = scenario.tx_mw;
    radio.full_output_mw = scenario.tx_mw;
    radio.beacon = BeaconMode::Off;
    radio.cover_mode = CoverPowerMode::Off;
    settings.radio_power = radio;
    CoverRecoveryFixture fixture{.seed = seed, .evidence = scenario.evidence, .suppress_fsk = !with_data};
    fixture.use_nominal_soft_admission = !scenario.frozen_cutoff && !scenario.wide_sample_clock;
    if (scenario.wide_sample_clock) {
        fixture.static_arrival_cutoff_multiple = moderate_static_arrival_cutoff;
        fixture.wide_clock_cutoff_multiple = scenario.frozen_cutoff;
        fixture.search_wide_sample_clock = true;
    } else {
        fixture.static_arrival_cutoff_multiple = scenario.frozen_cutoff;
    }
    if (compound || scenario.mismatch == Mismatch::Delay) fixture.receiver_delay_seconds = 0.;
    if (scenario.covariance_lag) fixture.receiver_covariance_lag = *scenario.covariance_lag;
    if (scenario.search_arrival_offset_samples) {
        settings.arrival_offset_samples = *scenario.search_arrival_offset_samples;
        fixture.search_static_arrival = true;
    }
    if (scenario.search_clock_offset_ppm) {
        settings.sample_clock_error_ppm = *scenario.search_clock_offset_ppm;
        fixture.search_sample_clock = !scenario.wide_sample_clock;
    }
    if (!simulate(TransmissionSource::ModeledReceiver, scenario.profile, settings, trace, &error, &fixture)) {
        if (error.empty()) error = "Simulation failed.";
        return false;
    }
    const double expected_power = with_data ? scenario.tx_mw : 0.;
    if (!trace.radio_power || !trace.radio_power->soft_decision || trace.radio_power->fsk_positions != 352 ||
        trace.radio_power->pilot_admitted || trace.radio_power->plan.pilot_reference_mw != 0. ||
        trace.radio_power->plan.cover_mw != 0. || trace.radio_power->plan.auxiliary_straight_mw != 0. ||
        std::abs(trace.radio_power->mean_mw - expected_power) > scenario.tx_mw * 1e-6 ||
        std::abs(trace.radio_power->peak_mw - expected_power) > scenario.tx_mw * 1e-6 ||
        trace.settings.receiver_strategy != ReceiverStrategy::Automatic ||
        trace.settings.label_copies != scenario.copies ||
        trace.settings.diffuse_doppler_width_hz != settings.diffuse_doppler_width_hz ||
        trace.settings.delayed_path_seconds != settings.delayed_path_seconds ||
        trace.settings.block_energy_over_noise_db != settings.block_energy_over_noise_db) {
        error = "Automatic did not retain the unassisted power, full DATA band, channel or soft combining.";
        return false;
    }

    const auto blocks_per_word = scenario.copies / 2;
    const auto active_words = blocks_per_word == 1 ? 2U : 1U;
    const bool receipt_rows = scenario.evidence == word_receipts;
    unsigned scheduled = 0, quiet = 0;
    for (std::size_t k = 0; k < trace.blocks.size(); ++k) {
        const auto& row = trace.blocks[k];
        const auto& detector = row.detector;
        const auto constituent = receipt_rows ? (k + 1) * blocks_per_word - 1 : k;
        if (detector.public_ordinal != constituent ||
            std::abs(row.row_start_seconds - constituent * block_seconds) > 1e-9) {
            error = "The retained receipt moved from its configured constituent time.";
            return false;
        }
        const bool pending = (constituent + 1) % blocks_per_word != 0;
        if (detector.word_pending != pending || (pending &&
            (row.completed_message || detector.winning_word >= 0))) {
            error = "An incomplete repetition committed a receiver event.";
            return false;
        }
        if (pending) continue;
        auto policy = Method::Selected;
        if (scenario.frozen_cutoff || scenario.wide_sample_clock) policy = Method::Combined;
        if (scenario.wide_sample_clock && scenario.frozen_cutoff) policy = Method::WideCombined;
        const auto score = candidate(detector, policy);
        const auto cutoff = scenario.frozen_cutoff.value_or(scenario.wide_sample_clock ? moderate_static_arrival_cutoff : 1.);
        if (!valid(score) || detector.soft_detector == SoftDetector::Helper ||
            detector.winning_word != (score.score > cutoff ? score.word : -1)) {
            error = "An unassisted logical receipt was unavailable or inconsistent with the native policy.";
            return false;
        }
        if (fixture.search_static_arrival && (!valid(candidate(detector, Method::Arrival)) ||
            std::abs(detector.soft_arrival_quarters) > 4 * left_guard_samples)) {
            error = "The logical receipt lacks a candidate inside the arrival-search aperture.";
            return false;
        }
        if (fixture.search_sample_clock && (!valid(candidate(detector, Method::ClockArrival)) ||
            (detector.soft_clock_ppm != 0. && std::abs(detector.soft_clock_ppm) != 30.))) {
            error = "The logical receipt lacks a candidate in the three-rate clock search.";
            return false;
        }
        if (fixture.search_wide_sample_clock && (!valid(candidate(detector, Method::ClockArrival)) ||
            std::abs(detector.soft_clock_ppm) > wide_clock_maximum_ppm ||
            std::fmod(detector.soft_clock_ppm, wide_clock_step_ppm) != 0.)) {
            error = "The logical receipt lacks a candidate in the declared 17-rate clock grid.";
            return false;
        }
        scheduled += row.transmitted;
        quiet += fully_quiet(row, trace);
    }
    if (scheduled != active_words || quiet < 2) {
        error = "Expected configured active opportunities and two wholly quiet logical search windows.";
        return false;
    }
    return true;
}

void calibrate(Result& result, const Trace& trace) {
    for (const auto& row : trace.blocks) {
        if (row.detector.word_pending) continue;
        for (std::size_t k = 0; k <= clock_arrival; ++k) {
            const auto score = candidate(row.detector, static_cast<Method>(k));
            if (valid(score)) result.cutoff[k] = std::max(result.cutoff[k], score.score);
        }
    }
}

void count(Result& result, const Trace& trace, bool with_data, bool qualification = false) {
    if (with_data) {
        result.max_sampled_peak_mw = std::max(result.max_sampled_peak_mw, trace.radio_power->peak_mw);
        for (const auto& row : trace.blocks) {
            if (row.detector.word_pending) continue;
            if (row.transmitted) ++result.active_words;
            else if (fully_quiet(row, trace)) ++result.quiet_words;
            else ++result.tail_words;
        }
    }
    result.blocks = std::max(result.blocks, std::size_t{trace.blocks.back().detector.public_ordinal} + 1);
    result.stored_rows = std::max(result.stored_rows, trace.blocks.size());
    result.trace_bytes = std::max(result.trace_bytes, trace.blocks.capacity() * sizeof(TraceBlock));
    result.max_record_seconds = std::max(result.max_record_seconds, trace.duration_seconds);
    result.max_processing_seconds = std::max(result.max_processing_seconds, trace.compute_seconds);
    for (std::size_t k = 0; k < method_names.size(); ++k) {
        if (qualification ? k < combined : (k >= combined && k != native)) continue;
        if (qualification && k != native && !std::isfinite(result.cutoff[k])) continue;
        auto& counts = result.counts[k];
        bool all_correct = true, extra_word = false;
        bool admitted = false, complete = false, open = false;
        unsigned absences = 0;
        for (const auto& row : trace.blocks) {
            if (row.detector.word_pending) continue;
            int word = row.detector.winning_word;
            if (k != native) {
                const auto score = candidate(row.detector, static_cast<Method>(k));
                word = valid(score) && score.score > result.cutoff[k] ? score.word : -1;
            }
            admitted |= word >= 0;
            if (with_data && row.transmitted) {
                counts.correct += word == expected_word;
                counts.wrong += word >= 0 && word != expected_word;
                counts.missed += word < 0;
                all_correct &= word == expected_word;
                if (k == arrival && word == expected_word) {
                    const double error = std::abs(row.detector.soft_arrival_quarters / 4.
                        - trace.settings.arrival_offset_samples);
                    result.sum_arrival_error_samples += error;
                    result.max_arrival_error_samples = std::max(result.max_arrival_error_samples, error);
                }
                if (k == clock_arrival && word == expected_word) {
                    result.max_clock_error_ppm = std::max(result.max_clock_error_ppm,
                        std::abs(row.detector.soft_clock_ppm - trace.settings.sample_clock_error_ppm));
                }
            }
            if (with_data && !row.transmitted && word >= 0) {
                extra_word = true;
                if (fully_quiet(row, trace)) ++counts.quiet_hits;
                else ++counts.tail_hits;
            }
            if (k == native) {
                complete |= row.completed_message;
            } else if (word >= 0) {
                open = true;
                absences = 0;
            } else if (open && ++absences == 2) {
                open = false;
                complete = true;
            }
        }
        if (with_data) counts.completed += all_correct && complete && !extra_word;
        else counts.blank_records += admitted;
    }
}

void measure(const Case& scenario, const Seeds& seeds, Result& result) {
    result.cutoff.fill(absent_score);
    Trace trace;
    for (unsigned i = 0; i < scenario.draws.calibration; ++i) {
        if (!simulate_record(scenario, false, seeds.calibration + i, trace, result.error)) return;
        calibrate(result, trace);
    }
    for (unsigned i = 0; i < scenario.draws.data; ++i) {
        if (!simulate_record(scenario, true, seeds.data + i, trace, result.error)) return;
        count(result, trace, true);
    }
    for (unsigned i = 0; i < scenario.draws.blank; ++i) {
        if (!simulate_record(scenario, false, seeds.blank + i, trace, result.error)) return;
        count(result, trace, false);
    }
}

void print(const Case& scenario, const Result& result) {
    const auto& draws = scenario.draws;
    std::printf("\n%s, %.0f mW (+%.1f dBm), N0 %.0f dBm/Hz, C/N0 %+.2f dB-Hz, E/N0 %+.2f dB/64,"
                " %u copies, %.2f s/word\n"
                "Sampled peak %.3f mW; %zu constituent blocks, %zu stored rows; %.2f s receive record; %.1f MiB trace;"
                " %.3f s max simulation wall time\n"
                "Calibration %u blank records; nominal 1/%u per matched record and score.\n",
                scenario.name, scenario.tx_mw, 10. * std::log10(scenario.tx_mw), scenario.noise_dbm_hz,
                scenario.carrier_noise(), scenario.block_energy(), scenario.copies, scenario.active_word_seconds(),
                result.max_sampled_peak_mw, result.blocks, result.stored_rows, result.max_record_seconds,
                result.trace_bytes / 1048576., result.max_processing_seconds,
                draws.calibration, draws.calibration + 1);
    if (scenario.diffuse) {
        std::printf("Diffuse channel: %.2f Hz full width, %.2f ms differential delay.\n",
            scenario.diffuse->width_hz, scenario.diffuse->delay_seconds * 1000.);
    }
    if (scenario.covariance_lag) std::printf("Receiver covariance lag limited to %u tones.\n", *scenario.covariance_lag);
    std::puts("Receiver | Correct/wrong/absent | Complete | Blank records | Tail hits | Quiet hits | Cutoff");
    for (std::size_t k = 0; k < method_names.size(); ++k) {
        if ((k >= combined && k != native) || (k == arrival && !scenario.search_arrival_offset_samples) ||
            (k == clock_arrival && !scenario.search_clock_offset_ppm)) continue;
        const auto& c = result.counts[k];
        std::printf("%s | %u/%u/%u | %u/%u | %u/%u | %u/%u | %u/%u",
            method_names[k], c.correct, c.wrong, c.missed, c.completed, draws.data,
            c.blank_records, draws.blank, c.tail_hits, result.tail_words, c.quiet_hits, result.quiet_words);
        if (k != native) std::printf(" | %.5f", result.cutoff[k]);
        std::puts("");
    }
    const auto arrival_correct = result.counts[arrival].correct;
    if (scenario.search_arrival_offset_samples && arrival_correct) {
        std::printf("Arrival error on %u correctly admitted words was %.3f samples mean, %.3f samples maximum.\n",
            arrival_correct, result.sum_arrival_error_samples / arrival_correct, result.max_arrival_error_samples);
    }
    if (scenario.search_clock_offset_ppm && result.counts[clock_arrival].correct) {
        std::printf("Clock error on correctly admitted words was %.3f ppm maximum.\n", result.max_clock_error_ppm);
    }
}

bool run_cases(std::span<const Case> selected, const Seeds& seeds) {
    const auto started = std::chrono::steady_clock::now();
    std::vector<Result> results(selected.size());
    // The few longest traces retain the native replay structs for every
    // constituent. Bound the simultaneous allocation of those traces.
    const auto workers = std::min({selected.size(), std::size_t{3},
        static_cast<std::size_t>(std::max(1U, std::thread::hardware_concurrency()))});
    std::atomic<std::size_t> next{};
    const auto work = [&] {
        for (auto i = next.fetch_add(1); i < selected.size(); i = next.fetch_add(1)) {
            try {
                measure(selected[i], seeds, results[i]);
            } catch (const std::exception& error) {
                results[i].error = error.what();
            }
        }
    };
    {
        std::vector<std::jthread> pool;
        for (std::size_t i = 1; i < workers; ++i) pool.emplace_back(work);
        work();
    }
    for (std::size_t i = 0; i < results.size(); ++i) {
        if (!results[i].error.empty()) {
            std::fprintf(stderr, "Unassisted %s, %u copies, %.0f mW: %s\n",
                selected[i].name, selected[i].copies, selected[i].tx_mw, results[i].error.c_str());
            return false;
        }
    }
    std::printf("Unassisted native Automatic. %.0f dB net loss, 352 positions, Helper and cover off.\n"
                "Scheduled absent RF and DATA are independent holdouts. Epoch and nominal carrier are configured.\n", loss_db);
    for (std::size_t i = 0; i < results.size(); ++i) print(selected[i], results[i]);
    std::printf("Unassisted check elapsed %.2f s with %zu independent workers.\n",
        std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count(), workers);
    std::fflush(stdout);
    return true;
}

struct QualificationBatch {
    double maximum{absent_score};
    Counts earlier, qualified;
};

void add_counts(Counts& total, const Counts& record) {
    total.correct += record.correct;
    total.wrong += record.wrong;
    total.missed += record.missed;
    total.completed += record.completed;
    total.blank_records += record.blank_records;
    total.tail_hits += record.tail_hits;
    total.quiet_hits += record.quiet_hits;
}

template<class Inspect>
bool run_record_batch(const Case& scenario, std::uint64_t first_seed, std::span<Result> records,
                      bool with_data, Inspect inspect, std::size_t max_workers = 4) {
    const auto started = std::chrono::steady_clock::now();
    std::atomic<std::size_t> next{};
    const auto workers = std::min({records.size(), max_workers,
        static_cast<std::size_t>(std::max(1U, std::thread::hardware_concurrency()))});
    const auto work = [&] {
        Trace trace;
        for (auto i = next.fetch_add(1); i < records.size(); i = next.fetch_add(1)) {
            auto& record = records[i];
            try {
                if (!simulate_record(scenario, with_data, first_seed + i, trace, record.error)) continue;
                if (trace.blocks.size() != 4) {
                    record.error = "Expected four complete scored words per record.";
                    continue;
                }
                record.max_processing_seconds = trace.compute_seconds;
                inspect(record, trace);
            } catch (const std::exception& error) {
                record.error = error.what();
            }
        }
    };
    {
        std::vector<std::jthread> pool;
        for (std::size_t i = 1; i < workers; ++i) pool.emplace_back(work);
        work();
    }
    double max_record_wall_seconds = 0.;
    for (std::size_t i = 0; i < records.size(); ++i) {
        const auto& record = records[i];
        if (!record.error.empty()) {
            std::fprintf(stderr, "%s, trial %zu: %s\n", scenario.name, i, record.error.c_str());
            return false;
        }
        max_record_wall_seconds = std::max(max_record_wall_seconds, record.max_processing_seconds);
    }
    std::printf("%s, %zu independent records in %.2f s, up to %.3f s per record with %zu workers.\n",
        scenario.name, records.size(), std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count(),
        max_record_wall_seconds, workers);
    return true;
}

bool run_qualification_batch(const Case& scenario, std::uint64_t first_seed, unsigned draws,
                             bool with_data, QualificationBatch& batch, std::size_t max_workers = 4) {
    std::vector<Result> records(draws);
    const auto baseline = scenario.wide_sample_clock ? combined : nominal_admission;
    const auto challenger = scenario.wide_sample_clock ? wide_combined : combined;
    const auto baseline_cutoff = scenario.wide_sample_clock ? moderate_static_arrival_cutoff : 1.;
    const auto inspect = [&](Result& record, const Trace& trace) {
        record.cutoff.fill(absent_score);
        if (scenario.frozen_cutoff) {
            record.cutoff[baseline] = baseline_cutoff;
            record.cutoff[challenger] = *scenario.frozen_cutoff;
            count(record, trace, with_data, true);
            if (record.counts[challenger].completed != record.counts[native].completed) {
                record.error = "Combined-score closure did not match the native completion event.";
            }
            return;
        }
        for (const auto& row : trace.blocks) {
            const auto score = candidate(row.detector, static_cast<Method>(challenger));
            if (!valid(score)) {
                record.error = "The combined null statistic was unavailable.";
                break;
            }
            record.cutoff[challenger] = std::max(record.cutoff[challenger], score.score);
        }
    };
    if (!run_record_batch(scenario, first_seed, records, with_data, inspect, max_workers)) return false;
    for (const auto& record : records) {
        batch.maximum = std::max(batch.maximum, record.cutoff[challenger]);
        add_counts(batch.earlier, record.counts[baseline]);
        add_counts(batch.qualified, record.counts[native]);
    }
    return true;
}

void print_qualification_counts(const char* label, const Counts& counts, unsigned draws, bool with_data) {
    if (with_data) {
        std::printf("%s %u/%u/%u correct/wrong/absent, %u/%u completions, %u transition and %u quiet hits.\n",
            label, counts.correct, counts.wrong, counts.missed, counts.completed, draws, counts.tail_hits, counts.quiet_hits);
    } else {
        std::printf("%s %u/%u silent records admitted.\n", label, counts.blank_records, draws);
    }
}

bool check_clock_pair() {
    auto without_clock_search = clock_cases.front();
    without_clock_search.mismatch = Mismatch::Clock;
    without_clock_search.search_clock_offset_ppm.reset();
    Trace static_only, three_rates;
    std::string error;
    const auto seed = clock_seeds.data + 128;
    if (!simulate_record(without_clock_search, true, seed, static_only, error) ||
        !simulate_record(clock_cases.front(), true, seed, three_rates, error)) {
        std::fprintf(stderr, "Clock timing pair failed: %s\n", error.c_str());
        return false;
    }
    if (static_only.blocks.size() != three_rates.blocks.size()) return false;
    for (std::size_t i = 0; i < static_only.blocks.size(); ++i) {
        const auto& a = static_only.blocks[i];
        const auto& b = three_rates.blocks[i];
        if (a.detector.soft_arrival_score != b.detector.soft_arrival_score ||
            a.detector.soft_arrival_word != b.detector.soft_arrival_word ||
            a.detector.winning_word != b.detector.winning_word || a.completed_message != b.completed_message) {
            std::fputs("Clock hypotheses changed the paired static or native receipts.\n", stderr);
            return false;
        }
    }
    constexpr auto clock_coefficient_bytes = 9 * word_count * (2 * position_count - 1) * sizeof(std::complex<float>);
    std::printf("One paired record, static search %.3f s, three-rate clock search %.3f s, difference %+.3f s.\n"
                "Nine banks hold %zu bytes (%.2f MiB) of coefficients before other receiver workspace.\n",
        static_only.compute_seconds, three_rates.compute_seconds, three_rates.compute_seconds - static_only.compute_seconds,
        clock_coefficient_bytes, clock_coefficient_bytes / 1048576.);
    std::fflush(stdout);
    return true;
}

bool measure_clock_partition(const Case& scenario, std::uint64_t seed, bool with_data, unsigned draws,
                             const Result& thresholds, Result& summary) {
    std::vector<Result> records(draws);
    const auto inspect = [&](Result& record, const Trace& trace) {
        record.cutoff = thresholds.cutoff;
        count(record, trace, with_data);
    };
    if (!run_record_batch(scenario, seed, records, with_data, inspect)) return false;
    summary.cutoff = thresholds.cutoff;
    for (const auto& record : records) {
        for (std::size_t m = 0; m < method_names.size(); ++m) add_counts(summary.counts[m], record.counts[m]);
        summary.tail_words += record.tail_words;
        summary.quiet_words += record.quiet_words;
        summary.blocks = std::max(summary.blocks, record.blocks);
        summary.stored_rows = std::max(summary.stored_rows, record.stored_rows);
        summary.trace_bytes = std::max(summary.trace_bytes, record.trace_bytes);
        summary.max_sampled_peak_mw = std::max(summary.max_sampled_peak_mw, record.max_sampled_peak_mw);
        summary.max_record_seconds = std::max(summary.max_record_seconds, record.max_record_seconds);
        summary.max_processing_seconds = std::max(summary.max_processing_seconds, record.max_processing_seconds);
        summary.sum_arrival_error_samples += record.sum_arrival_error_samples;
        summary.max_arrival_error_samples = std::max(summary.max_arrival_error_samples, record.max_arrival_error_samples);
        summary.max_clock_error_ppm = std::max(summary.max_clock_error_ppm, record.max_clock_error_ppm);
    }
    return true;
}

} // namespace

bool check_unassisted_link(bool smoke) {
    if (smoke && !check_selected_timing_words()) {
        std::fputs("The selected-score view did not retain the selected timing detector's word.\n", stderr);
        return false;
    }
    const std::span<const Case> selected = smoke ? std::span<const Case>(smoke_cases) : std::span<const Case>(cases);
    return run_cases(selected, short_seeds);
}

bool measure_long_unassisted_link() {
    return run_cases(long_cases, long_seeds);
}

bool measure_quiet_unassisted_link() {
    return run_cases(quiet_cases, quiet_seeds);
}

bool measure_unassisted_sync_link() {
    return run_cases(sync_cases, long_seeds);
}

bool measure_unassisted_arrival_link() {
    auto smoke = arrival_cases.front();
    smoke.draws = {1, 1, 1};
    const Seeds smoke_seeds{arrival_seeds.calibration + 128, arrival_seeds.data + 128, arrival_seeds.blank + 128};
    std::puts("One-record-per-partition native arrival-search smoke");
    if (!run_cases(std::span<const Case>(&smoke, 1), smoke_seeds)) return false;
    std::puts("Held-out native arrival-search measurement");
    return run_cases(arrival_cases, arrival_seeds);
}

bool calibrate_unassisted_arrival() {
    QualificationBatch training;
    if (!run_qualification_batch(qualify_cases.front(), qualify_seeds.calibration, qualification_calibration,
                                 false, training)) return false;
    std::printf("Observed combined calibration maximum %.17g\n"
                "Frozen combined arrival cutoff multiplier %.17g\n", training.maximum, std::max(1., training.maximum));
    std::fflush(stdout);
    return true;
}

bool qualify_unassisted_arrival(double frozen_cutoff) {
    if (!std::isfinite(frozen_cutoff) || frozen_cutoff < 1.) {
        std::fputs("The frozen arrival multiplier must be finite and at least one.\n", stderr);
        return false;
    }
    std::printf("Qualifying the native combined arrival rule at frozen multiplier %.17g.\n", frozen_cutoff);
    Case silent = qualify_cases.front();
    silent.frozen_cutoff = frozen_cutoff;
    QualificationBatch holdouts;
    if (!run_qualification_batch(silent, qualify_seeds.blank, qualification_blank, false, holdouts)) return false;
    print_qualification_counts("Nominal admission", holdouts.earlier, qualification_blank, false);
    print_qualification_counts("Combined native", holdouts.qualified, qualification_blank, false);
    std::fflush(stdout);

    for (auto scenario : qualify_cases) {
        scenario.frozen_cutoff = frozen_cutoff;
        QualificationBatch data;
        if (!run_qualification_batch(scenario, qualify_seeds.data, qualification_data, true, data)) return false;
        print_qualification_counts("Nominal admission", data.earlier, qualification_data, true);
        print_qualification_counts("Combined native", data.qualified, qualification_data, true);
        std::fflush(stdout);
    }
    return true;
}

bool measure_unassisted_clock_link() {
    if (!check_clock_pair()) return false;
    std::vector<Result> training(clock_draws.calibration);
    const auto fit = [](Result& record, const Trace& trace) {
        record.cutoff.fill(absent_score);
        calibrate(record, trace);
    };
    if (!run_record_batch(clock_null, clock_seeds.calibration, training, false, fit)) return false;
    Result thresholds;
    thresholds.cutoff.fill(absent_score);
    for (const auto& record : training)
        for (std::size_t m = 0; m <= clock_arrival; ++m)
            thresholds.cutoff[m] = std::max(thresholds.cutoff[m], record.cutoff[m]);

    Result blank;
    if (!measure_clock_partition(clock_null, clock_seeds.blank, false, clock_draws.blank, thresholds, blank)) return false;
    std::puts("Both DATA cells use the same completed calibration and the same eight silent holdouts.");
    for (const auto& scenario : clock_cases) {
        Result data;
        if (!measure_clock_partition(scenario, clock_seeds.data, true, clock_draws.data, thresholds, data)) return false;
        for (std::size_t m = 0; m < method_names.size(); ++m)
            data.counts[m].blank_records = blank.counts[m].blank_records;
        print(scenario, data);
        std::fflush(stdout);
    }
    return true;
}

bool screen_unassisted_clock() {
    const auto& scenario = wide_clock_cases[1];
    Trace trace;
    std::string error;
    if (!simulate_record(scenario, true, wide_clock_screen_seed, trace, error) || trace.blocks.size() != 4) {
        if (error.empty()) error = "Expected four complete scored words.";
        std::fprintf(stderr, "Wide clock resource screen failed: %s\n", error.c_str());
        return false;
    }
    constexpr auto coefficient_bytes = 3 * wide_clock_rate_count * word_count * (2 * position_count - 1)
        * sizeof(std::complex<float>);
    std::printf("%s, %.3f s processing, %.2f s through the last replay receipt, %zu retained rows.\n"
                "%d clock rates, %zu coefficient bytes (%.2f MiB), before other receiver workspace.\n",
        scenario.name, trace.compute_seconds, trace.duration_seconds, trace.blocks.size(),
        wide_clock_rate_count, coefficient_bytes, coefficient_bytes / 1048576.);
    for (const auto& row : trace.blocks) {
        const auto rate = candidate(row.detector, Method::ClockArrival);
        std::printf("%s receipt: clock %.0f ppm, candidate %d, score %.6f, static admission %d.\n",
            row.transmitted ? "Scheduled DATA" : "Unscheduled", row.detector.soft_clock_ppm,
            rate.word, rate.score, row.detector.winning_word);
    }
    std::fflush(stdout);
    return true;
}

bool calibrate_wide_unassisted_clock() {
    QualificationBatch training;
    if (!run_qualification_batch(wide_clock_cases.front(), wide_clock_seeds.calibration, wide_clock_draws.calibration,
                                 false, training)) return false;
    std::printf("Observed wide clock calibration maximum %.17g\n"
                "Frozen wide clock cutoff multiplier %.17g\n",
        training.maximum, std::max(moderate_static_arrival_cutoff, training.maximum));
    std::fflush(stdout);
    return true;
}

bool qualify_wide_unassisted_clock(double frozen_cutoff) {
    if (!std::isfinite(frozen_cutoff) || frozen_cutoff < moderate_static_arrival_cutoff) {
        std::fputs("The frozen wide clock multiplier must be finite and at least the static arrival cutoff.\n", stderr);
        return false;
    }
    std::printf("Qualifying the native wide clock rule at frozen multiplier %.17g.\n", frozen_cutoff);
    Case silent = wide_clock_cases.front();
    silent.frozen_cutoff = frozen_cutoff;
    QualificationBatch holdouts;
    if (!run_qualification_batch(silent, wide_clock_seeds.blank, wide_clock_draws.blank, false, holdouts)) return false;
    print_qualification_counts("Frozen static arrival", holdouts.earlier, wide_clock_draws.blank, false);
    print_qualification_counts("Wide clock native", holdouts.qualified, wide_clock_draws.blank, false);
    std::fflush(stdout);

    for (auto scenario : wide_clock_cases) {
        scenario.frozen_cutoff = frozen_cutoff;
        QualificationBatch data;
        if (!run_qualification_batch(scenario, wide_clock_seeds.data, wide_clock_draws.data, true, data)) return false;
        print_qualification_counts("Frozen static arrival", data.earlier, wide_clock_draws.data, true);
        print_qualification_counts("Wide clock native", data.qualified, wide_clock_draws.data, true);
        std::fflush(stdout);
    }
    return true;
}

} // namespace matrix_detector_mockup
