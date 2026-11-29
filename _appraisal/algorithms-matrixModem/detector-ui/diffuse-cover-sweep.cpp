#include "diffuse-cover-sweep.hpp"

#include "replay.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <limits>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace matrix_detector_mockup {
namespace {

constexpr int expected_word = 173;
constexpr unsigned active_slots = 2;
constexpr unsigned quiet_slots = 2;
constexpr double left_support_seconds = 64. / sample_rate_hz;

struct CoverLevel {
    const char* label;
    CoverPowerMode mode;
    double db;
};

constexpr std::array levels{CoverLevel{"Off", CoverPowerMode::Off, 0.},
    CoverLevel{"-10", CoverPowerMode::ObserverGoal, -10.},
    CoverLevel{"-5", CoverPowerMode::ObserverGoal, -5.},
    CoverLevel{"0", CoverPowerMode::ObserverGoal, 0.},
    CoverLevel{"+5", CoverPowerMode::ObserverGoal, 5.},
    CoverLevel{"+10", CoverPowerMode::ObserverGoal, 10.}};

constexpr std::array confirmation_levels{levels[1],
    CoverLevel{"-7.5", CoverPowerMode::ObserverGoal, -7.5}, levels[2]};

struct Profile {
    const char* label;
    SimulationProfile id;
    double width_hz;
    double excess_delay_seconds;
};

constexpr std::array profiles{Profile{"Diffuse moderate", SimulationProfile::DiffuseModerate, .5, .001},
    Profile{"Diffuse disturbed", SimulationProfile::DiffuseDisturbed, 1., .002}};

struct Draws {
    unsigned calibration;
    unsigned data;
    unsigned no_data;
    unsigned observer;
};

struct BurstSeeds {
    std::uint64_t calibration;
    std::uint64_t data;
    std::uint64_t no_data;
    std::uint64_t observer;
};

struct Experiment {
    const char* name;
    std::span<const CoverLevel> levels;
    Draws draws;
    BurstSeeds seeds;
    bool whole_burst_cutoff;
    unsigned worker_limit;
};

constexpr BurstSeeds sweep_seeds{0x5b982e02c76ddb01ULL, 0x4d91a73f2e5c3100ULL,
    0xe2f1425a31d6b507ULL, 0x4d91a73f2e5c3100ULL};
constexpr std::array smoke_levels{levels.front(), levels.back()};
constexpr Experiment smoke_experiment{"structural smoke", smoke_levels, {3, 1, 1, 0}, sweep_seeds, false, 4};
constexpr Experiment sweep_experiment{"paired sweep", levels, {39, 12, 12, 2}, sweep_seeds, false, 4};
constexpr Experiment confirmation_experiment{"whole-burst confirmation", confirmation_levels, {79, 16, 16, 3},
    {0x15721ec5673e918aULL, 0x6106f5ec41deba26ULL, 0x29fe4b370d7b714bULL, 0x8a963b0293dc7115ULL}, true, 6};

struct Cutoffs {
    double energy{-std::numeric_limits<double>::infinity()};
    double coherent{-std::numeric_limits<double>::infinity()};
};

enum class Method : unsigned { Energy, Coherent, Joint };
constexpr std::array methods{Method::Energy, Method::Coherent, Method::Joint};
constexpr std::array method_labels{"Energy", "Coherent", "Joint"};

struct Counts {
    unsigned correct{}, wrong{}, missed{}, both{}, complete{}, no_data_hits{}, tail_hits{}, quiet_hits{};
    unsigned no_data_burst_hits{};
};

struct Cell {
    Profile profile;
    CoverLevel level;
    Cutoffs cutoffs;
    std::array<Counts, methods.size()> counts{};
    RadioObserverContrast activity, beacon;
    std::string error;
    double cover_mw{};
    double pilot_min_w{std::numeric_limits<double>::infinity()};
    double pilot_max_w{};
    double auxiliary_min_mw{std::numeric_limits<double>::infinity()};
    double auxiliary_max_mw{};
    double peak_max_w{};
    unsigned tail_slots{};
};

bool score_available(const Snapshot& snapshot) {
    return snapshot.per_tone_available && snapshot.coherent_available &&
        snapshot.per_tone_word >= 0 && snapshot.coherent_word >= 0 &&
        std::isfinite(snapshot.per_tone_score) && std::isfinite(snapshot.coherent_score);
}

int decide(const Snapshot& snapshot, const Cutoffs& cutoffs, Method method) {
    if (method != Method::Coherent && snapshot.per_tone_score > cutoffs.energy)
        return snapshot.per_tone_word;
    if (method != Method::Energy && snapshot.coherent_score > cutoffs.coherent)
        return snapshot.coherent_word;
    return -1;
}

bool run_fixture(const Cell& cell, BeaconMode beacon, std::uint64_t seed,
                 SimulationEvidence evidence, Trace& trace, std::string& error) {
    RadioPowerSettings radio;
    radio.beacon = beacon;
    radio.cover_mode = cell.level.mode;
    radio.cover_value = cell.level.db;
    auto settings = settings_for(cell.profile.id);
    // Preserve the original sweep's receiver and calibration as a reference.
    settings.receiver_strategy = ReceiverStrategy::ToneEnergy;
    settings.radio_power = radio;
    CoverRecoveryFixture fixture{seed};
    fixture.evidence = evidence;
    if (!simulate(TransmissionSource::ModeledReceiver, cell.profile.id, settings, trace, &error, &fixture)) {
        if (error.empty()) error = "Simulation failed.";
        return false;
    }
    if (!trace.radio_power || trace.radio_power->cancellation || trace.blocks.empty() ||
        !std::all_of(trace.blocks.begin(), trace.blocks.end(), [](const TraceBlock& block) {
            return score_available(block.detector);
        })) {
        error = "The direct native receiver did not return both score banks.";
        return false;
    }
    const auto& power = *trace.radio_power;
    const double expected_fsk_mw = beacon == BeaconMode::WithFsk ? 1. : 0.;
    if (power.fsk_positions != 128 || power.plan.fsk_mw != expected_fsk_mw ||
        power.plan.full_output_mw != 100000. || !power.helper_placement_ok || !power.pilot_admitted ||
        trace.settings.block_energy_over_noise_db != 26. ||
        trace.settings.diffuse_doppler_width_hz != cell.profile.width_hz ||
        trace.settings.delayed_path_seconds != cell.profile.excess_delay_seconds) {
        error = "The declared 128-position radio or diffuse channel geometry changed.";
        return false;
    }
    if (!power.energy_decision || !std::all_of(trace.blocks.begin(), trace.blocks.end(), [](const TraceBlock& block) {
            const auto& snapshot = block.detector;
            const bool admitted = snapshot.per_tone_score > snapshot.cutoff_per_tone;
            const int word = admitted ? snapshot.per_tone_word : -1;
            const auto decision = admitted ? Decision::PerToneAccepted : Decision::ScoredAbsent;
            const auto track = admitted ? TrackKind::PerToneWinner : TrackKind::None;
            return std::isfinite(snapshot.cutoff_per_tone) && snapshot.winning_word == word &&
                snapshot.loopback_word == word && snapshot.decision == decision &&
                snapshot.loopback_decision == decision && snapshot.display_track == track;
        })) {
        error = "Diffuse replay decisions must follow the current per-tone cutoff and retain both raw scores.";
        return false;
    }
    return true;
}

std::size_t first_quiet_slot(const Trace& trace) {
    if (trace.blocks.size() < active_slots + quiet_slots || !std::isfinite(trace.modeled_source_end_seconds))
        return trace.blocks.size();
    const auto quiet = std::find_if(trace.blocks.begin() + active_slots, trace.blocks.end(),
        [&trace](const TraceBlock& block) {
            return block.row_start_seconds - left_support_seconds >= trace.modeled_source_end_seconds;
        });
    return static_cast<std::size_t>(quiet - trace.blocks.begin());
}

bool count_burst(Cell& cell, const Trace& trace, bool data) {
    const auto first_quiet = first_quiet_slot(trace);
    if (first_quiet + quiet_slots > trace.blocks.size()) {
        cell.error = "Missing two physically quiet score apertures.";
        return false;
    }
    cell.tail_slots += static_cast<unsigned>(first_quiet - active_slots);
    for (const auto method : methods) {
        auto& counts = cell.counts[static_cast<unsigned>(method)];
        unsigned correct = 0, pending = 0;
        bool active = false, closed = false, extra_word = false;
        for (std::size_t slot = 0; slot < first_quiet + quiet_slots; ++slot) {
            const int word = decide(trace.blocks[slot].detector, cell.cutoffs, method);
            if (slot < active_slots && data) {
                counts.missed += word < 0;
                counts.wrong += word >= 0 && word != expected_word;
                correct += word == expected_word;
            }
            if (slot < active_slots && !data) counts.no_data_hits += word >= 0;
            if (slot >= active_slots && word >= 0) {
                extra_word = true;
                if (slot < first_quiet) ++counts.tail_hits;
                else ++counts.quiet_hits;
            }

            // Same ordered presence rule as the replay receiver. A partial
            // trailing aperture remains a scored slot for this state machine.
            if (word >= 0) {
                active = true;
                pending = 0;
            } else if (active && ++pending == quiet_slots) {
                closed = true;
                active = false;
                pending = 0;
            }
        }
        counts.correct += correct;
        counts.both += correct == active_slots;
        counts.complete += correct == active_slots && closed && !extra_word;
        if (!data) {
            const bool admitted = std::any_of(trace.blocks.begin(), trace.blocks.end(), [&](const TraceBlock& block) {
                return decide(block.detector, cell.cutoffs, method) >= 0;
            });
            counts.no_data_burst_hits += admitted;
        }
    }
    return true;
}

void add_observer(RadioObserverContrast& accumulated, const RadioObserverContrast& measured) {
    accumulated.null_trials += measured.null_trials;
    accumulated.active_trials += measured.active_trials;
    accumulated.energy_null_hits += measured.energy_null_hits;
    accumulated.tone_null_hits += measured.tone_null_hits;
    accumulated.energy_active_hits += measured.energy_active_hits;
    accumulated.tone_active_hits += measured.tone_active_hits;
}

bool record_observer(Cell& cell, const RadioPowerReport& radio) {
    if (radio.observers.fsk_activity.active_trials == 0 || radio.observers.emission.active_trials == 0) {
        cell.error = "The unkeyed direct-path observer did not return its exposures.";
        return false;
    }
    add_observer(cell.activity, radio.observers.fsk_activity);
    add_observer(cell.beacon, radio.observers.emission);
    return true;
}

void measure_cell(Cell& cell, const Experiment& experiment) {
    const auto& [calibration_seed, data_seed, no_data_seed, observer_seed] = experiment.seeds;
    const auto& draws = experiment.draws;
    const auto calibration_evidence = experiment.whole_burst_cutoff ? SimulationEvidence::Receiver :
        SimulationEvidence::Calibration;
    Trace trace;
    for (unsigned draw = 0; draw < draws.calibration; ++draw) {
        if (!run_fixture(cell, BeaconMode::BeaconOnly, calibration_seed + draw,
                         calibration_evidence, trace, cell.error)) return;
        if (experiment.whole_burst_cutoff && first_quiet_slot(trace) + quiet_slots > trace.blocks.size()) {
            cell.error = "The whole-burst cutoff requires two physically quiet score apertures.";
            return;
        }
        for (const auto& block : trace.blocks) {
            cell.cutoffs.energy = std::max(cell.cutoffs.energy, block.detector.per_tone_score);
            cell.cutoffs.coherent = std::max(cell.cutoffs.coherent, block.detector.coherent_score);
        }
    }
    const bool measure_observer = cell.profile.id == SimulationProfile::DiffuseModerate;
    const bool observer_reuses_data = observer_seed == data_seed;
    for (unsigned draw = 0; draw < draws.data; ++draw) {
        const bool observe = measure_observer && observer_reuses_data && draw < draws.observer;
        const auto evidence = observe ? SimulationEvidence::Full : SimulationEvidence::Receiver;
        if (!run_fixture(cell, BeaconMode::WithFsk, data_seed + draw, evidence, trace, cell.error) ||
            !count_burst(cell, trace, true)) return;
        const auto& radio = *trace.radio_power;
        cell.cover_mw = radio.plan.cover_mw;
        const double pilot_w = (radio.low_pilot_mw + radio.high_pilot_mw) / 1000.;
        cell.pilot_min_w = std::min(cell.pilot_min_w, pilot_w);
        cell.pilot_max_w = std::max(cell.pilot_max_w, pilot_w);
        cell.auxiliary_min_mw = std::min(cell.auxiliary_min_mw, radio.auxiliary_mean_mw);
        cell.auxiliary_max_mw = std::max(cell.auxiliary_max_mw, radio.auxiliary_mean_mw);
        cell.peak_max_w = std::max(cell.peak_max_w, radio.peak_mw / 1000.);
        if (observe && !record_observer(cell, radio)) return;
    }
    for (unsigned draw = 0; draw < draws.no_data; ++draw) {
        if (!run_fixture(cell, BeaconMode::BeaconOnly, no_data_seed + draw, SimulationEvidence::Receiver,
                         trace, cell.error) || !count_burst(cell, trace, false)) return;
    }
    if (measure_observer && !observer_reuses_data) {
        for (unsigned draw = 0; draw < draws.observer; ++draw) {
            if (!run_fixture(cell, BeaconMode::WithFsk, observer_seed + draw, SimulationEvidence::Full,
                             trace, cell.error) || !record_observer(cell, *trace.radio_power)) return;
        }
    }
}

void show_cells(const std::vector<Cell>& cells, const Experiment& experiment) {
    const auto& draws = experiment.draws;
    std::printf("\nDiffuse cover %s. Direct reception, 128 positions, 1 mW FSK, 100 W radio peak reference.\n",
        experiment.name);
    std::printf("Cover dB is cover relative to FSK in a 6.25 Hz matched tone bin. Cover mW is integrated.\n");
    std::printf("Receiver input uses 26 dB nominal block E/N0 before cover and diffuse fading. "
                "Equal-mean diffuse paths use 0.5 Hz 2-sigma/1 ms separation in Moderate and 1 Hz/2 ms in Disturbed.\n");
    std::printf("Each cutoff is the largest of %u matched BeaconOnly %s scores. Strict exceedance has "
                "nominal predictive budget <=1/%u per branch and <=2/%u for the joint search on that null distribution. "
                "Joint uses energy priority.\n", draws.calibration,
                experiment.whole_burst_cutoff ? "whole-burst maximum" : "first-slot",
                draws.calibration + 1, draws.calibration + 1);
    std::printf("Each cell has %u fresh DATA and %u fresh BeaconOnly bursts. Two active and two fully quiet "
                "slots per burst enter the reported counts.\n\n", draws.data, draws.no_data);
    std::printf("| Profile | Cover dB | Cover mW | Pilot mean W range | Aux mean mW range | Peak max W | Energy cutoff | Coherent cutoff |\n"
                "| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |\n");
    for (const auto& cell : cells) {
        std::printf("| %s | %s | %.3f | %.2f–%.2f | %.3f–%.3f | %.3f | %.4f | %.4f |\n",
            cell.profile.label, cell.level.label, cell.cover_mw, cell.pilot_min_w, cell.pilot_max_w,
            cell.auxiliary_min_mw, cell.auxiliary_max_mw, cell.peak_max_w, cell.cutoffs.energy, cell.cutoffs.coherent);
    }
    std::printf("\n| Profile | Cover dB | Receiver | DATA correct/wrong/absent | Both words | Correct closure by second quiet | "
                "BeaconOnly false words | BeaconOnly bursts with any false word | Partial-tail false words | Physically quiet false words |\n"
                "| --- | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |\n");
    for (const auto& cell : cells) {
        for (const auto method : methods) {
            const auto i = static_cast<unsigned>(method);
            const auto& counts = cell.counts[i];
            std::printf("| %s | %s | %s | %u/%u/%u | %u/%u | %u/%u | %u/%u | %u/%u | %u/%u | %u/%u |\n",
                cell.profile.label, cell.level.label, method_labels[i], counts.correct, counts.wrong, counts.missed,
                counts.both, draws.data, counts.complete, draws.data, counts.no_data_hits, active_slots * draws.no_data,
                counts.no_data_burst_hits, draws.no_data, counts.tail_hits, cell.tail_slots,
                counts.quiet_hits, quiet_slots * (draws.data + draws.no_data));
        }
    }
    if (draws.observer == 0) return;
    std::printf("\nUnkeyed fixed-grid direct AWGN observer at 26 dB nominal block E/N0 for the shared transmitter. "
                "%u source draws per cover level. Exposure counts share noise draws across waveforms.\n\n"
                "| Cover dB | FSK activity energy | FSK activity tone | No-FSK energy false hits | No-FSK tone false hits | "
                "Whole beacon energy | Whole beacon tone |\n"
                "| ---: | ---: | ---: | ---: | ---: | ---: | ---: |\n", draws.observer);
    for (const auto& cell : cells) {
        if (cell.profile.id != SimulationProfile::DiffuseModerate) continue;
        const auto& a = cell.activity;
        const auto& b = cell.beacon;
        std::printf("| %s | %u/%u | %u/%u | %u/%u | %u/%u | %u/%u | %u/%u |\n", cell.level.label,
            a.energy_active_hits, a.active_trials, a.tone_active_hits, a.active_trials, a.energy_null_hits, a.null_trials,
            a.tone_null_hits, a.null_trials, b.energy_active_hits, b.active_trials, b.tone_active_hits, b.active_trials);
    }
}

bool run_experiment(const Experiment& experiment) {
    const auto start = std::chrono::steady_clock::now();
    std::vector<Cell> cells;
    for (const auto& profile : profiles) {
        for (const auto& level : experiment.levels) {
            Cell cell{};
            cell.profile = profile;
            cell.level = level;
            cells.push_back(std::move(cell));
        }
    }
    const auto workers = std::min(experiment.worker_limit, std::max(1U, std::thread::hardware_concurrency()));
    std::atomic<std::size_t> next{};
    const auto work = [&] {
        for (auto index = next.fetch_add(1); index < cells.size(); index = next.fetch_add(1)) {
            try {
                measure_cell(cells[index], experiment);
            } catch (const std::exception& error) {
                cells[index].error = error.what();
            }
        }
    };
    {
        std::vector<std::jthread> running;
        for (unsigned i = 1; i < workers; ++i) running.emplace_back(work);
        work();
    }
    bool passed = true;
    for (const auto& cell : cells) {
        if (cell.error.empty()) continue;
        std::fprintf(stderr, "%s, cover %s: %s\n", cell.profile.label, cell.level.label, cell.error.c_str());
        passed = false;
    }
    if (passed) show_cells(cells, experiment);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("Diffuse cover %s in %.2f s with %u workers.\n", passed ? "completed" : "failed", seconds, workers);
    return passed;
}

bool check_slow_fading_strategy() {
    constexpr auto profile = SimulationProfile::DiffuseModerate;
    auto settings = settings_for(profile);
    settings.diffuse_doppler_width_hz = .001;
    settings.delayed_path_seconds = 0.;
    settings.block_energy_over_noise_db = 14.;
    auto& radio = settings.radio_power.emplace();
    radio.beacon = BeaconMode::WithFsk;
    radio.cover_mode = CoverPowerMode::ObserverGoal;
    radio.cover_value = -10.;
    const CoverRecoveryFixture fixture{0x6106f5ec41deba26ULL, CoverFixtureFault::None, SimulationEvidence::Receiver};
    Trace trace;
    std::string error;
    for (const auto strategy : {ReceiverStrategy::Automatic, ReceiverStrategy::ToneEnergy, ReceiverStrategy::Joint}) {
        settings.receiver_strategy = strategy;
        if (!simulate(TransmissionSource::ModeledReceiver, profile, settings, trace, &error, &fixture)
            || trace.blocks.empty() || !trace.radio_power) {
            std::fprintf(stderr, "Slow-fading strategy fixture failed: %s\n", error.c_str());
            return false;
        }
        const auto& detector = trace.blocks.front().detector;
        const bool energy_only = strategy == ReceiverStrategy::ToneEnergy;
        if (trace.radio_power->energy_decision != energy_only ||
            detector.per_tone_score > detector.cutoff_per_tone ||
            detector.coherent_score <= detector.cutoff_coherent ||
            detector.winning_word != (energy_only ? -1 : expected_word) ||
            detector.decision != (energy_only ? Decision::ScoredAbsent : Decision::CoherentAccepted)) {
            std::fprintf(stderr, "Slow-fading strategy must preserve coherent-only recovery in Automatic and Joint.\n");
            return false;
        }
    }
    return true;
}

} // namespace

bool run_diffuse_cover_sweep(bool smoke) {
    return run_experiment(smoke ? smoke_experiment : sweep_experiment) && (!smoke || check_slow_fading_strategy());
}

bool run_diffuse_cover_confirmation() {
    return run_experiment(confirmation_experiment);
}

} // namespace matrix_detector_mockup
