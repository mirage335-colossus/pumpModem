#include "soft-cover-check.hpp"

#include "helper-pilot-channel.hpp"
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
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace matrix_detector_mockup {
namespace {

constexpr int expected_word = 173;
constexpr int word_count = 1024;
constexpr double two_copy_seconds = sample_count / double(sample_rate_hz);
constexpr double left_support_seconds = 64. / sample_rate_hz;
constexpr double singular_delay_seconds = 2. / 2250.;
constexpr double no_score = -std::numeric_limits<double>::infinity();
struct Seeds {
    std::uint64_t calibration, data, no_data;
};
constexpr Seeds initial_seeds{0x3574e78132fb4d40ULL, 0x801f9d526b4a2c80ULL, 0x91734ef8a52128c0ULL};
constexpr Seeds confirmation_seeds{0xd6712e8208c47c00ULL, 0xf4953ead78b9f280ULL, 0x235fea7bc03c2440ULL};
constexpr Seeds high_cover_seeds{0, 0xf2e476bd1605ad40ULL, 0x49683ae7b40e13c0ULL};
constexpr Seeds high_confirmation_seeds{0, 0x050c32aa68a87d00ULL, 0xd97f112b384a2600ULL};
constexpr Seeds disturbed_high_seeds{0, 0xb17c39d258ea0f80ULL, 0xc06b432a8d51e700ULL};

enum class Source { Energy, Covariance, Flat, Helper, Selected, LegacyEnergy, ActivePolicy };
constexpr std::array methods{Source::Energy, Source::Covariance, Source::Flat, Source::Helper,
    Source::Selected, Source::LegacyEnergy, Source::ActivePolicy};
constexpr std::array method_names{"Soft energy", "Covariance", "Flat coherent", "Helper",
    "Selected score", "Legacy energy", "Active cutoffs"};
constexpr auto selectable_scores = static_cast<unsigned>(Source::ActivePolicy);

struct Fixture {
    const char* name;
    SimulationProfile profile;
    unsigned label_copies{2};
    double fsk_e_over_n0_db{14.};
    double peak_mw{100000.};
    bool cover{true};
    std::optional<double> receiver_delay_seconds{};
    bool automatic{};
    double cover_db{-7.5};
    bool require_no_helper{};
};

constexpr auto moderate = SimulationProfile::DiffuseModerate;
constexpr auto disturbed = SimulationProfile::DiffuseDisturbed;
constexpr std::array fixtures{
    Fixture{"Moderate", moderate},
    Fixture{"Disturbed", disturbed},
    Fixture{"Moderate", moderate, 2, 8.},
    Fixture{"Moderate", moderate, 4, 8.},
    Fixture{"Moderate", moderate, 8, 8.},
    Fixture{"Moderate", moderate, 2, 14., 100000., false},
    Fixture{"Moderate", moderate, 2, 14., 100., false},
    Fixture{"Moderate", moderate, 2, 14., 100000., true, .0012}
};
constexpr std::array smoke_fixtures{Fixture{"Moderate", moderate, 2, 14., 100000., true, {}, true},
    fixtures[6], Fixture{"Moderate", moderate, 8},
    Fixture{.name = "Moderate", .profile = moderate, .receiver_delay_seconds = singular_delay_seconds,
        .require_no_helper = true}};
constexpr std::array confirmation_fixtures{fixtures[0], fixtures[1]};
constexpr std::array high_cover_fixtures{
    Fixture{.name = "Moderate", .profile = moderate, .fsk_e_over_n0_db = 26., .automatic = true, .cover_db = 10.},
    Fixture{.name = "Moderate", .profile = moderate, .label_copies = 8, .fsk_e_over_n0_db = 26.,
        .automatic = true, .cover_db = 10.}
};
constexpr std::array high_confirmation_fixtures{high_cover_fixtures[0], high_cover_fixtures[1],
    Fixture{.name = "Moderate", .profile = moderate, .label_copies = 8, .fsk_e_over_n0_db = 26.,
        .receiver_delay_seconds = singular_delay_seconds, .automatic = true, .cover_db = 10.,
        .require_no_helper = true},
    Fixture{.name = "Moderate", .profile = moderate, .cover = false, .automatic = true}};
constexpr std::array disturbed_high_fixtures{
    Fixture{.name = "Disturbed", .profile = disturbed, .label_copies = 8, .fsk_e_over_n0_db = 26.,
        .automatic = true, .cover_db = 10.}
};

struct Draws {
    unsigned calibration;
    unsigned data;
    unsigned no_data;
};
constexpr Draws smoke_draws{1, 1, 1};
constexpr Draws measured_draws{19, 12, 12};
constexpr Draws confirmation_draws{63, 24, 24};
constexpr Draws high_cover_draws{0, 8, 8};
constexpr Draws high_confirmation_draws{0, 12, 12};

bool pilot_gate_check() {
    constexpr auto aperture = HelperPilotChannel::aperture_samples;
    constexpr double tau = 2. * std::numbers::pi;
    constexpr double high_baseband = 1250., low_baseband = -1000.;
    std::array<IqSample, 4 * aperture + 1> capture{};
    const double ratio = std::sqrt(datapump::helper::low_pilot_relative_power);
    for (std::size_t i = 0; i < capture.size(); ++i) {
        const double time = i / double(sample_rate_hz);
        capture[i] = static_cast<IqSample>(std::polar(1., tau * high_baseband * time) +
                                          std::polar(ratio, tau * low_baseband * time));
    }
    const auto aligned = estimate_helper_pilot_channel(capture, 0, 0.);
    return aligned && aligned->accepted_apertures() == 4 &&
        !estimate_helper_pilot_channel(capture, 1, 0.) &&
        !estimate_helper_pilot_channel(capture, 0, 2. / (high_baseband - low_baseband));
}

struct Score {
    double value{no_score};
    int word{-1};
};

struct Counts {
    unsigned correct{}, wrong{}, absent{}, available{};
    unsigned no_data_bursts{}, tail_hits{}, quiet_hits{}, complete{};
};

struct Result {
    Fixture fixture;
    std::array<double, selectable_scores> cutoffs{};
    std::array<Counts, methods.size()> counts{};
    std::array<unsigned, 4> active_route{};
    unsigned wrong_helper{}, better_fallback{};
    unsigned active_words{}, quiet_words{}, tail_words{};
    double cover_mw{};
    double pilot_min_mw{std::numeric_limits<double>::infinity()};
    double pilot_max_mw{}, auxiliary_min_mw{std::numeric_limits<double>::infinity()};
    double auxiliary_max_mw{}, peak_max_mw{};
    double seconds{};
    std::string error;
};

Score raw_score(const Snapshot& snapshot, Source method) {
    const auto index = static_cast<unsigned>(method);
    if (index < snapshot.soft_branch_scores.size())
        return {snapshot.soft_branch_scores[index], snapshot.soft_branch_words[index]};
    if (method == Source::Selected && snapshot.soft_available && snapshot.soft_cutoff > 0.)
        return {snapshot.soft_score / snapshot.soft_cutoff,
            snapshot.soft_branch_words[static_cast<unsigned>(snapshot.soft_detector)]};
    if (method == Source::LegacyEnergy && snapshot.per_tone_available)
        return {snapshot.per_tone_score, snapshot.per_tone_word};
    return {};
}

bool usable(Score score) {
    return score.word >= 0 && score.word < word_count && std::isfinite(score.value);
}

bool receipt(const TraceBlock& row) {
    return !row.detector.word_pending;
}

double word_begin(const TraceBlock& receipt_row, unsigned label_copies) {
    return receipt_row.row_start_seconds - (label_copies / 2 - 1) * two_copy_seconds;
}

bool physically_quiet(const TraceBlock& row, const Trace& trace) {
    return word_begin(row, trace.settings.label_copies) - left_support_seconds >= trace.modeled_source_end_seconds;
}

bool check_layout(const Trace& trace, const Fixture& fixture, bool data, std::string& error) {
    const double width_hz = fixture.profile == moderate ? .5 : 1.;
    const double excess_delay_seconds = fixture.profile == moderate ? .001 : .002;
    if (!trace.radio_power || !trace.radio_power->soft_decision ||
        trace.settings.label_copies != fixture.label_copies ||
        trace.settings.block_energy_over_noise_db != fixture.fsk_e_over_n0_db ||
        trace.settings.diffuse_doppler_width_hz != width_hz ||
        trace.settings.delayed_path_seconds != excess_delay_seconds ||
        trace.radio_power->plan.fsk_mw != (data ? 1. : 0.) ||
        trace.radio_power->plan.full_output_mw != fixture.peak_mw ||
        trace.radio_power->fsk_positions != 128 || !trace.radio_power->helper_placement_ok ||
        !trace.radio_power->pilot_admitted || trace.radio_power->cancellation ||
        trace.radio_power->peak_mw > (1. + 1e-6) * fixture.peak_mw ||
        (trace.radio_power->plan.cover_mw > 0.) != fixture.cover) {
        error = "The declared soft receiver, transmit powers or DATA geometry changed.";
        return false;
    }
    const auto blocks_per_word = trace.settings.label_copies / 2;
    const auto expected_active_words = blocks_per_word == 1 ? 2U : 1U;
    unsigned active = 0, quiet = 0;
    for (std::size_t index = 0; index < trace.blocks.size(); ++index) {
        const auto& row = trace.blocks[index];
        const auto& snapshot = row.detector;
        if (receipt(row) != ((index + 1) % blocks_per_word == 0)) {
            error = "A repetition committed before a complete logical word.";
            return false;
        }
        if (!receipt(row)) {
            if (row.completed_message || snapshot.winning_word >= 0) {
                error = "Incomplete repetition altered message state.";
                return false;
            }
            continue;
        }
        if (!usable(raw_score(snapshot, Source::Selected)) || !std::isfinite(snapshot.soft_cutoff)) {
            error = "Native receiver did not score all complete logical words.";
            return false;
        }
        if (fixture.require_no_helper && usable(raw_score(snapshot, Source::Helper))) {
            error = "A singular declared delay exposed a Helper score instead of fallback.";
            return false;
        }
        const int selected = snapshot.soft_score > snapshot.soft_cutoff
            ? raw_score(snapshot, Source::Selected).word : -1;
        if (snapshot.winning_word != selected) {
            error = "Native soft admission is inconsistent with its displayed cutoff.";
            return false;
        }
        active += row.transmitted;
        quiet += physically_quiet(row, trace);
    }
    if (active != expected_active_words || active != trace.radio_power->active_words || quiet != 2U) {
        error = "The trace changed its configured DATA opportunities or physically quiet word count.";
        return false;
    }
    return true;
}

bool run_fixture(const Fixture& fixture, bool data, std::uint64_t seed, Trace& trace, std::string& error) {
    auto settings = settings_for(fixture.profile);
    settings.label_copies = fixture.label_copies;
    settings.block_energy_over_noise_db = fixture.fsk_e_over_n0_db;
    settings.receiver_strategy = fixture.automatic ? ReceiverStrategy::Automatic : ReceiverStrategy::Soft;
    RadioPowerSettings radio;
    radio.beacon = data ? BeaconMode::WithFsk : BeaconMode::BeaconOnly;
    radio.full_output_mw = fixture.peak_mw;
    radio.cover_mode = fixture.cover ? CoverPowerMode::ObserverGoal : CoverPowerMode::Off;
    radio.cover_value = fixture.cover ? fixture.cover_db : 0.;
    settings.radio_power = radio;
    const CoverRecoveryFixture generated{.seed = seed, .evidence = SimulationEvidence::Receiver,
        .receiver_delay_seconds = fixture.receiver_delay_seconds};
    if (!simulate(TransmissionSource::ModeledReceiver, fixture.profile, settings, trace, &error, &generated)) {
        if (error.empty()) error = "Simulation failed.";
        return false;
    }
    return check_layout(trace, fixture, data, error);
}

void calibrate(Result& result, const Trace& trace) {
    for (const auto& row : trace.blocks) {
        if (!receipt(row)) continue;
        for (unsigned index = 0; index < selectable_scores; ++index) {
            const auto method = methods[index];
            if (method == Source::LegacyEnergy && result.fixture.label_copies != 2) continue;
            const auto score = raw_score(row.detector, method);
            if (usable(score)) result.cutoffs[index] = std::max(result.cutoffs[index], score.value);
        }
    }
}

void count(Result& result, const Trace& trace, bool data, bool fitted_cutoffs) {
    for (const auto& row : trace.blocks) {
        if (!receipt(row)) continue;
        if (data && row.transmitted) {
            ++result.active_route[static_cast<unsigned>(row.detector.soft_detector)];
            ++result.active_words;
            if (row.detector.soft_detector == SoftDetector::Helper &&
                row.detector.winning_word >= 0 && row.detector.winning_word != expected_word) {
                ++result.wrong_helper;
                const auto energy = raw_score(row.detector, Source::Energy);
                const auto covariance = raw_score(row.detector, Source::Covariance);
                // Also test whether a competing route would have passed
                // the native provisional cutoff for the correct word.
                result.better_fallback += (energy.word == expected_word && energy.value > 5.65)
                    || (covariance.word == expected_word && covariance.value > 6.5);
            }
        }
        if (physically_quiet(row, trace)) ++result.quiet_words;
        else if (!row.transmitted) ++result.tail_words;
    }
    const auto& radio = *trace.radio_power;
    if (data) {
        result.cover_mw = radio.plan.cover_mw;
        const double pilot = radio.high_pilot_mw + radio.low_pilot_mw;
        result.pilot_min_mw = std::min(result.pilot_min_mw, pilot);
        result.pilot_max_mw = std::max(result.pilot_max_mw, pilot);
        result.auxiliary_min_mw = std::min(result.auxiliary_min_mw, radio.auxiliary_mean_mw);
        result.auxiliary_max_mw = std::max(result.auxiliary_max_mw, radio.auxiliary_mean_mw);
        result.peak_max_mw = std::max(result.peak_max_mw, radio.peak_mw);
    }
    for (unsigned index = fitted_cutoffs ? 0U : static_cast<unsigned>(Source::ActivePolicy);
            index < methods.size(); ++index) {
        const auto method = methods[index];
        if (method == Source::LegacyEnergy && result.fixture.label_copies != 2) continue;
        auto& totals = result.counts[index];
        bool any_admission = false, all_words = true, extra_word = false;
        bool assembling = false, closed = false;
        unsigned absences = 0;
        for (const auto& row : trace.blocks) {
            if (!receipt(row)) continue;
            const auto score = raw_score(row.detector, method);
            const bool available = method == Source::ActivePolicy || usable(score);
            const int word = method == Source::ActivePolicy ? row.detector.winning_word
                : available && score.value > result.cutoffs[index] ? score.word : -1;
            any_admission |= word >= 0;
            if (data && row.transmitted) {
                totals.available += available;
                totals.correct += word == expected_word;
                totals.wrong += word >= 0 && word != expected_word;
                totals.absent += word < 0;
                all_words &= word == expected_word;
            } else if (!row.transmitted && word >= 0) {
                extra_word = true;
                if (physically_quiet(row, trace)) ++totals.quiet_hits;
                else ++totals.tail_hits;
            }
            if (method == Source::ActivePolicy) {
                closed |= row.completed_message;
            } else if (word >= 0) {
                assembling = true;
                absences = 0;
            } else if (assembling && ++absences == 2) {
                assembling = false;
                closed = true;
                absences = 0;
            }
        }
        if (data) totals.complete += all_words && !extra_word && closed;
        else totals.no_data_bursts += any_admission;
    }
}

void measure(Result& result, Draws draws, Seeds seeds) {
    const auto start = std::chrono::steady_clock::now();
    result.cutoffs.fill(no_score);
    Trace trace;
    for (unsigned index = 0; index < draws.calibration; ++index) {
        if (!run_fixture(result.fixture, false, seeds.calibration + index, trace, result.error)) return;
        calibrate(result, trace);
    }
    for (unsigned index = 0; index < draws.data; ++index) {
        if (!run_fixture(result.fixture, true, seeds.data + index, trace, result.error)) return;
        count(result, trace, true, draws.calibration != 0);
    }
    for (unsigned index = 0; index < draws.no_data; ++index) {
        if (!run_fixture(result.fixture, false, seeds.no_data + index, trace, result.error)) return;
        count(result, trace, false, draws.calibration != 0);
    }
    result.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

void print_results(std::span<const Result> cells, Draws draws) {
    std::puts("Native soft cover. Fixed 1 mW DATA, 128 FSK positions, configured calendar and delay.\n"
              "E/N0 is nominal per 64 tones before fading and cover. Same seeds pair settings.");
    if (draws.calibration != 0) {
        std::printf("Calibrate each score by strict exceedance of %u whole BeaconOnly record maxima.\n"
                    "Nominal marginal 1/%u per score under matched exchangeability. Active cutoffs are the separate "
                    "mockup policy.\n", draws.calibration, draws.calibration + 1);
    } else {
        std::puts("Use the mockup's active cutoffs without fitting thresholds on these trials.");
    }
    std::printf("%u DATA and %u independent BeaconOnly holdout records per cell.\n\n", draws.data, draws.no_data);
    for (const auto& result : cells) {
        const auto& fixture = result.fixture;
        const auto& r = result.active_route;
        const double physical_delay = fixture.profile == moderate ? .001 : .002;
        char cover[32]{};
        if (fixture.cover) std::snprintf(cover, sizeof cover, "%+.1f dB/bin", fixture.cover_db);
        else std::snprintf(cover, sizeof cover, "off");
        std::printf("%s %u copies %.3f s/word | %.0f dB/64 | delay %.3f ms → receiver %.3f ms"
                    " | %.0f mW peak reference | %s cover %.3f mW"
                    " | actual peak ≤ %.3f mW, pilot %.3f..%.3f mW, auxiliary %.3f..%.3f mW"
                    " | active routes E/C/F/H %u/%u/%u/%u | wrong Helper %u, correct above-cutoff fallback %u | %.2f s\n",
            fixture.name, fixture.label_copies, fixture.label_copies * two_copy_seconds / 2.,
            fixture.fsk_e_over_n0_db, physical_delay * 1000.,
            fixture.receiver_delay_seconds.value_or(physical_delay) * 1000.,
            fixture.peak_mw, cover,
            result.cover_mw, result.peak_max_mw, result.pilot_min_mw, result.pilot_max_mw,
            result.auxiliary_min_mw, result.auxiliary_max_mw, r[0], r[1], r[2], r[3],
            result.wrong_helper, result.better_fallback, result.seconds);
        std::printf("Receiver | DATA correct/wrong/absent | Scored DATA | Complete | BeaconOnly burst hits "
                    "| Tail hits | Quiet hits | Cutoff\n");
        for (unsigned index = draws.calibration ? 0U : static_cast<unsigned>(Source::ActivePolicy);
                index < methods.size(); ++index) {
            if (methods[index] == Source::LegacyEnergy && fixture.label_copies != 2) continue;
            const auto& total = result.counts[index];
            std::printf("%s | %u/%u/%u | %u/%u | %u/%u | %u/%u | %u/%u | %u/%u",
                method_names[index], total.correct, total.wrong, total.absent, total.available, result.active_words,
                total.complete, draws.data, total.no_data_bursts, draws.no_data, total.tail_hits, result.tail_words,
                total.quiet_hits, result.quiet_words);
            if (index < selectable_scores) std::printf(" | %.5f", result.cutoffs[index]);
            std::puts("");
        }
        std::puts("");
    }
}

bool run_measurement(std::span<const Fixture> selected, Draws draws, Seeds seeds, bool smoke = false) {
    if (smoke && !pilot_gate_check()) {
        std::fprintf(stderr, "Helper pilot gate accepted a wrong flat epoch or a singular delay.\n");
        return false;
    }
    const auto start = std::chrono::steady_clock::now();
    std::vector<Result> results(selected.size());
    for (std::size_t index = 0; index < selected.size(); ++index) results[index].fixture = selected[index];
    std::atomic<std::size_t> next{};
    const auto workers = std::min({static_cast<unsigned>(selected.size()), 6U,
        std::max(1U, std::thread::hardware_concurrency())});
    const auto work = [&] {
        for (auto index = next.fetch_add(1); index < results.size(); index = next.fetch_add(1)) {
            try {
                measure(results[index], draws, seeds);
            } catch (const std::exception& error) {
                results[index].error = error.what();
            }
        }
    };
    {
        std::vector<std::jthread> pool;
        for (unsigned i = 1; i < workers; ++i) pool.emplace_back(work);
        work();
    }
    for (const auto& result : results) {
        if (!result.error.empty()) {
            std::fprintf(stderr, "Soft cover %s, %u copies, %.0f mW: %s\n",
                result.fixture.name, result.fixture.label_copies, result.fixture.peak_mw, result.error.c_str());
            return false;
        }
    }
    if (smoke) {
        const auto helper = static_cast<unsigned>(Source::Helper);
        const auto active = static_cast<unsigned>(Source::ActivePolicy);
        if (results[0].counts[helper].available == 0 || results[3].counts[helper].available != 0 ||
            results[3].counts[active].available != results[3].active_words ||
            results[1].counts[active].available == 0 || results[2].counts[active].correct != 1 ||
            results[2].counts[active].complete != 1) {
            std::fprintf(stderr, "Soft cover smoke did not exercise Helper, singular-delay fallback, and long-word recovery and quiet closure.\n");
            return false;
        }
    }
    print_results(results, draws);
    std::printf("Soft cover finished in %.2f s on %u workers.\n",
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), workers);
    return true;
}

} // namespace

bool check_soft_cover(bool smoke) {
    return smoke ? run_measurement(smoke_fixtures, smoke_draws, initial_seeds, true)
                 : run_measurement(fixtures, measured_draws, initial_seeds);
}

bool confirm_soft_cover() {
    return run_measurement(confirmation_fixtures, confirmation_draws, confirmation_seeds);
}

bool measure_high_cover() {
    return run_measurement(high_cover_fixtures, high_cover_draws, high_cover_seeds);
}

bool confirm_high_cover(bool disturbed_only) {
    return disturbed_only
        ? run_measurement(disturbed_high_fixtures, high_confirmation_draws, disturbed_high_seeds)
        : run_measurement(high_confirmation_fixtures, high_confirmation_draws, high_confirmation_seeds);
}

} // namespace matrix_detector_mockup
