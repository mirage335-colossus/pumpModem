#pragma once

#include "test_suite_plan.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/session.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <iomanip>
#include <locale>
#include <optional>
#include <random>
#include <span>
#include <sstream>
#include <stop_token>
#include <stdexcept>
#include <string>
#include <vector>

namespace datapump::gui::matrix_ui {

inline constexpr std::uint16_t suite_payload = 0x155;
inline constexpr std::array suite_words{suite_payload};
inline constexpr auto eme_suite_lunar_delay = std::chrono::milliseconds(2560);
inline constexpr std::size_t eme_suite_lead_in_suffix_words = 3;

inline std::size_t eme_suite_late_entry_word_count(const SuiteCase& test) {
    if (!test.plan.fits) return 0;
    if (test.suite != SpreadTestSuite::eme_cb_lead_in)
        return is_eme_acquisition_spread_test_suite(test.suite) ? eme_suite_lead_in_suffix_words : 0;
    const auto& plan = test.plan;
    if (!(plan.word_seconds > 0. && plan.estimated_tuning_sweep_seconds > 0.))
        throw std::logic_error("Matrix EME automatic tuning needs a planned sweep");
    // The first pass may cross the signal during a scheduled RF outage.
    const auto seconds = plan.estimated_tuning_seconds + plan.estimated_tuning_sweep_seconds;
    return static_cast<std::size_t>(std::min(static_cast<double>(matrix::acquisition_words().size()),
                                            std::ceil(seconds / plan.word_seconds)));
}

inline std::span<const std::uint16_t> suite_case_payloads(const SuiteCase& test) {
    const auto suffix_words = eme_suite_late_entry_word_count(test);
    if (!suffix_words) return suite_words;
    const auto late_entry_slots = suffix_words + 1 + suite_words.size();
    static const auto repetition = matrix::acquisition_train(suite_words, 1, 1);
    if (repetition.size() < late_entry_slots)
        throw std::logic_error("Matrix EME suite exceeds the scheduled lead-in");
    return std::span{repetition}.last(late_entry_slots);
}

inline matrix::UtcTime suite_opening(const matrix::Profile& profile, matrix::UtcTime requested_start,
                                     std::size_t suffix_words) {
    using namespace matrix;
    const auto opening = utc_data_start_at_or_after(requested_start, profile);
    if (!suffix_words) return opening;
    // Keep every suffix word, the gap, and the payload at its original UTC
    // address. Only omit the unobserved prefix of the final repetition.
    const auto omitted = acquisition_words().size() - suffix_words;
    const auto suffix_opening = opening + profile.utc_slot() * std::chrono::nanoseconds::rep(omitted);
    for (std::size_t slot = 0; slot <= suffix_words + 1 + suite_words.size(); ++slot) {
        if (utc_transmit_word_address(profile, suffix_opening, slot) !=
            utc_transmit_word_address(profile, opening, omitted + slot))
            throw std::logic_error("Matrix EME suite re-anchoring changed a scheduled UTC address");
    }
    return suffix_opening;
}

inline bool suite_has_independent_rf_reference(const matrix::SimulationOscillators& oscillator) {
    return !oscillator.shared_reference && oscillator.rf_bound_ppm > 0. && oscillator.shift_hz != 0.;
}

inline double suite_outage_energy_limit(const matrix::LinkPlan& plan, double attenuation_db = 0.) {
    const auto remaining_margin = plan.uninterrupted_margin_db.value_or(plan.margin_db) - attenuation_db;
    return matrix::interruption_energy_limit(remaining_margin);
}

inline std::vector<matrix::SimulationDataOutage> suite_data_outages(const matrix::LinkPlan& plan,
        std::size_t word_count, std::uint64_t case_seed, double attenuation_db = 0., bool phase_only = false) {
    const auto& profile = plan.profile;
    const auto tones = static_cast<unsigned>(profile.tone_count());
    if (profile.hopping || tones < 3)
        throw std::invalid_argument("Matrix suite interruptions require nonhopping DATA tones");
    if (!word_count) return {};
    const auto max_muted = static_cast<unsigned>(suite_outage_energy_limit(plan, attenuation_db) * tones);
    if (!max_muted)
        throw std::invalid_argument("Matrix suite interruption budget cannot mute one DATA tone");

    // Keep the outage and return streams independent of each other and of
    // the modeled channel and oscillator motion.
    std::mt19937_64 random(case_seed ^ 0x27b074fe732f8b33ULL);
    std::mt19937_64 rf_random(case_seed ^ 0x8fc327137be4d769ULL);
    std::uniform_int_distribution<unsigned> duration(1, max_muted);
    std::uniform_real_distribution<double> rf_fraction(-1., 1.);
    const auto independent = suite_has_independent_rf_reference(plan.declared_oscillators);
    std::vector<matrix::SimulationDataOutage> outages;
    outages.reserve(word_count);
    for (std::size_t word = 0; word < word_count; ++word) {
        const auto muted = duration(random);
        // Preserve energy before and after the interruption.
        std::uniform_int_distribution<unsigned> start(1, tones - muted - 1);
        outages.push_back({.word_index = word, .first_tone = start(random), .tone_count = muted,
            .return_rf_fraction = phase_only ? std::nullopt : std::optional{independent ? rf_fraction(rf_random) : 0.},
            .reset_rf_phase = phase_only});
    }
    return outages;
}

inline std::vector<matrix::SimulationDataOutage> suite_data_outages(const SuiteCase& test,
        std::size_t word_count, std::uint64_t case_seed) {
    if(test.admission_test || test.fhss.channels.enabled())return {};
    return suite_data_outages(test.plan, word_count, case_seed, test.attenuation_db,
        is_eme_extended_spread_test_suite(test.suite));
}

inline std::vector<matrix::SimulationDataOutage> suite_data_outages(const SuiteCase& test,
        std::span<const std::uint16_t> slots, std::uint64_t case_seed) {
    const auto quiet = std::size_t(std::ranges::count(slots, matrix::quiet_transmit_slot));
    auto outages = suite_data_outages(test, slots.size() - quiet, case_seed);
    if(outages.empty())return {};
    std::size_t data = 0;
    for (std::size_t slot = 0; slot < slots.size(); ++slot)
        if (slots[slot] != matrix::quiet_transmit_slot)
            outages[data++].word_index = slot;
    return outages;
}

struct SuiteOutageEnergy {
    double start_seconds, duration_seconds, lost_fraction, lost_joules, penalty_db;
};

inline SuiteOutageEnergy suite_outage_energy(const matrix::LinkPlan& plan,
                                             const matrix::SimulationDataOutage& outage) {
    const auto& profile = plan.profile;
    const auto tone_seconds = double(profile.tone_samples()) / profile.iq_rate_hz();
    const auto lost_fraction = double(outage.tone_count) / profile.tone_count();
    return {outage.first_tone * tone_seconds, outage.tone_count * tone_seconds,
        lost_fraction, 10. * plan.tx_joules_per_bit * lost_fraction, -10. * std::log10(1. - lost_fraction)};
}

struct SuiteDataEvidence {
    std::uint64_t address;
    float score, cutoff;
    bool keyed_placement = false;
    bool statistical = false;
    unsigned coherent_window = 0, carrier_restart_tone = 0;
};

struct SuiteReceiverService {
    double capture_seconds = 0, service_seconds = 0, setup_seconds = 0;
    std::uint64_t input_gaps = 0;
    unsigned tuning_gaps = 0;
    bool acquisition_exhausted = false, partial = false;
    double projection_prefetch_wait_seconds = 0;
    matrix::ScoringContention scoring_contention;

private:
    std::optional<double> measured_rate() const {
        if (!(capture_seconds > 0.) || !std::isfinite(capture_seconds) ||
            !(service_seconds > 0.) || !std::isfinite(service_seconds)) return {};
        const auto rate = capture_seconds / service_seconds;
        return std::isfinite(rate) ? std::optional{rate} : std::nullopt;
    }

public:
    // Diagnostic only. A nonzero searched prefix is useful for explaining an
    // early false admission or incomplete exposure, but cannot qualify capacity.
    std::optional<double> observed_partial_rate() const {
        return partial && !input_gaps && !acquisition_exhausted ? measured_rate() : std::nullopt;
    }

    std::optional<double> estimated_ceiling() const {
        if (partial || input_gaps || acquisition_exhausted) return {};
        return measured_rate();
    }
};

struct SuiteResult {
    bool passed = false;
    std::string detail;
    std::optional<SuiteDataEvidence> data;
    std::optional<matrix::UtcTime> scheduled_data_utc;
    std::optional<SuiteReceiverService> receive_service{};
    std::optional<matrix::SimulationOscillatorReport> oscillators{};
    std::vector<matrix::AdapterWork> receiver_adapters{};
    std::vector<matrix::SimulationAdapterWork> render_adapters{};
    std::optional<matrix::SimulationInterference> interference{};
};

inline constexpr auto false_admission_compute_limit = std::chrono::minutes{15};

inline constexpr double false_admission_duration(const matrix::Profile& profile) {
    return std::max(20. * 60, 5. * profile.mean_word_seconds());
}

inline SuiteResult simulate_false_admission_case(const SuiteCase& test, matrix::Search search,
        std::uint64_t seed, matrix::UtcTime requested_start,
        const std::function<void(double, const matrix::Processing&)>& progress, std::stop_token stop) {
    using namespace matrix;
    const auto& profile = test.plan.profile;
    const auto stimulus = test.admission_test == AdmissionTest::wrong_key ?
        FalseAdmissionStimulus::wrong_key : FalseAdmissionStimulus::background;
    const auto duration = false_admission_duration(profile);
    const auto rate = profile.iq_rate_hz();
    Simulation channel;
    apply_declared_simulation(channel, test.plan);
    if (suite_uses_ssb_filter(test)) channel.ssb_filter = test.ssb_filter;
    channel.channel = Channel::flat;
    channel.block_en0_db = test.replay_block_en0_db();
    channel.seed = seed;
    channel.interference = test.interference;
    channel.automatic_tuning = test.plan.requires_automatic_tuning;
    if (is_eme_extended_spread_test_suite(test.suite))
        channel.capture_clock_offset = eme_suite_lunar_delay;
    channel.scheduled_data_utc = suite_opening(profile, requested_start, 0);
    channel.false_admission = FalseAdmissionSimulation{
        stimulus, duration, is_eme_acquisition_spread_test_suite(test.suite), false_admission_compute_limit};
    search.acquisition_window_samples.reset();

    std::optional<Receipt> admission;
    std::optional<FalseAdmissionReport> coverage;
    std::optional<SimulationTuningReport> tuning;
    std::optional<SimulationOscillatorReport> oscillators;
    auto processing = simulate(profile, Crypto::amateur(), search, {}, channel,
        [&](SessionUpdate update) {
            if (update.tuning) tuning = update.tuning;
            if (update.oscillators && update.oscillators->observed_samples) oscillators = update.oscillators;
            if (update.false_admission) coverage = update.false_admission;
            for (auto& receipt : update.receipts) {
                if (receipt.decision != Decision::data && receipt.decision != Decision::complete) continue;
                if (!admission) admission = std::move(receipt);
            }
            const auto monitored = coverage ? coverage->scored_samples + coverage->scanned_samples : 0;
            progress(coverage && coverage->required_samples ?
                std::min(100., 100. * monitored / coverage->required_samples) : 0., update.processing);
        }, stop);

    const auto tuning_gaps = tuning ? tuning->input_gaps : 0u;
    const auto watched = coverage ? coverage->scored_samples + coverage->scanned_samples : 0;
    const bool covered = coverage && coverage->completed && watched >= coverage->required_samples;
    const bool sent = stimulus == FalseAdmissionStimulus::background || (coverage && coverage->transmitted_words);
    const bool continuous = !processing.acquisition_exhausted && processing.input_gaps == tuning_gaps;
    const bool passed = !stop.stop_requested() && !admission && covered && sent && continuous;

    std::ostringstream detail;
    detail.imbue(std::locale::classic());
    detail << (passed ? "Passed" : "Failed");
    if (admission) {
        detail << " · False " << (admission->decision == Decision::data ? "DATA" : "closure")
            << " at +" << std::fixed << std::setprecision(3) << double(admission->score_first_sample) / rate << " s";
        if (admission->payload) detail << " · decoded word " << *admission->payload;
        if (admission->coherent_window)
            detail << " · coherent window " << admission->coherent_window << " tones";
        if (const auto& e = admission->coherent_opening) {
            detail << " · log evidence noise " << e->noise << " · " << e->strong_rows << " strong rows"
                << " · " << e->concentrated_rows << " concentrated rows · placement " << e->placement
                << (e->placement_checked ? " (checked)" : " (inactive)") << " · required " << e->required;
        }
    } else if (coverage && coverage->compute_limit_reached)
        detail << " · incomplete exposure at " << false_admission_compute_limit.count() << " min compute limit";
    else if (!covered) detail << " · insufficient searched exposure";
    if (!sent) detail << " · no wrong-key DATA transmitted";
    else if (!admission && stimulus == FalseAdmissionStimulus::wrong_key && !coverage->in_band_words) {
        detail << " · no full wrong-key word reached the active receiver search";
        if (channel.ssb_filter != SsbFilter::off) detail << " inside the SSB passband";
    }
    if (!continuous) detail << " · receiver lost input or exhausted acquisition";
    if (processing.coherent_placement_checks)
        detail << " · coherent placement rejected " << processing.coherent_placement_rejections
            << '/' << processing.coherent_placement_checks;
    if (coverage) {
        const auto density = coverage->interference == FalseAdmissionInterference::none ? "none" :
            coverage->interference == FalseAdmissionInterference::few ? "few" : "many";
        detail << " · " << std::fixed << std::setprecision(3) << double(coverage->scored_samples) / rate << " s scored"
            << " · impulses " << density << " (" << coverage->impulses << ')';
        if (tuning) detail << " · " << double(coverage->scanned_samples) / rate << " s tuning scan · "
            << double(coverage->settling_samples) / rate << " s settling";
        if (stimulus == FalseAdmissionStimulus::wrong_key)
            detail << " · " << coverage->transmitted_words << " wrong-key DATA words · "
                << coverage->in_band_words << " within keyed search"
                << (channel.ssb_filter == SsbFilter::off ? " · " : " and SSB passband · ")
                << std::setprecision(2) << test.replay_cn0_db_hz() << " dB-Hz C/N₀";
    }
    SuiteResult result{.passed = passed, .detail = detail.str(), .data = std::nullopt,
        .scheduled_data_utc = channel.scheduled_data_utc, .oscillators = oscillators,
        .receiver_adapters = std::move(processing.adapters)};
    result.interference = channel.interference;
    if (admission)
        result.data = SuiteDataEvidence{.address = admission->ordinal, .score = admission->score,
            .cutoff = admission->cutoff, .keyed_placement = admission->keyed_placement,
            .statistical = admission->statistical, .coherent_window = admission->coherent_window,
            .carrier_restart_tone = admission->carrier_restart_tone};
    if (auto& work = processing.simulation_work) {
        result.receive_service = SuiteReceiverService{
            .capture_seconds = coverage ? double(coverage->scored_samples) / rate : 0.,
            .service_seconds = work->receiver_seconds + work->receiver_setup_seconds,
            .setup_seconds = work->receiver_setup_seconds, .input_gaps = processing.input_gaps, .tuning_gaps = tuning_gaps,
            .acquisition_exhausted = processing.acquisition_exhausted, .partial = !covered,
            .projection_prefetch_wait_seconds = processing.projection_queue_wait_seconds,
            .scoring_contention = processing.scoring_contention};
        result.render_adapters = std::move(work->render_adapters);
    }
    return result;
}

inline SuiteResult simulate_suite_case(const SuiteCase& test, matrix::Compute compute, std::uint64_t seed,
                                     matrix::UtcTime requested_start,
                                     const std::function<void(double, const matrix::Processing&)>& progress,
                                     std::stop_token stop, unsigned workers = 0,
                                     std::size_t workspace_bytes = 0, bool grouped_carrier_corrections = true,
                                     std::span<const matrix::SimulationDataOutage> outages = {},
                                     std::span<const std::uint16_t> payloads = {}, unsigned adapter_rotation = 0) {
    using namespace matrix;
    const auto& plan = test.plan;
    const auto& profile = plan.profile;
    auto search = plan.search;
    search.compute = compute;
    search.vulkan_adapter_rotation = adapter_rotation;
    search.grouped_carrier_corrections = grouped_carrier_corrections;
    if (workers) search.workers = workers;
    if (workspace_bytes) search.workspace_bytes = workspace_bytes;
    search.keep_detector = false;
    search.keep_tone_scope = false;
    search.quiet_slots = 1;
    if (test.admission_test)
        return simulate_false_admission_case(test, std::move(search), seed, requested_start, progress, stop);

    const auto suffix_words = payloads.empty() ? eme_suite_late_entry_word_count(test) : 0;
    if (payloads.empty()) payloads = suite_case_payloads(test);
    const auto quiet_count = std::size_t(std::ranges::count(payloads, quiet_transmit_slot));
    const auto expected_data = payloads.size() - quiet_count;
    const auto expected_completions = quiet_count + 1;
    if (profile.sub9()) {
        // The suite injects one DATA opening near the start of capture. Keep
        // blind UTC acquisition around it without searching for new openings
        // hours into the trailing quiet interval if that word is missed.
        search.acquisition_window_samples = static_cast<unsigned>(20. * profile.iq_rate_hz());
    }

    Simulation channel;
    apply_declared_simulation(channel, plan);
    if (suite_uses_ssb_filter(test)) channel.ssb_filter = test.ssb_filter;
    // Keep the planned link quote intact for reports; attenuation models the
    // test's stated sensitivity endpoint on the generated receive signal.
    channel.block_en0_db = test.replay_block_en0_db();
    channel.seed = seed;
    channel.interference = test.interference;
    channel.wrong_key_overlap_db = test.overlap_db;
    channel.carrier = test.carrier;
    channel.automatic_tuning = suffix_words && test.suite == SpreadTestSuite::eme_cb_lead_in;
    if (is_eme_extended_spread_test_suite(test.suite))
        channel.capture_clock_offset = eme_suite_lunar_delay;
    if (search.clock_sync)
        channel.capture_clock_offset = search.clock_sync->simulated_offset(seed);
    if (quiet_count) channel.inter_message_quiet_slots = search.quiet_slots;
    if (test.fhss.channels.enabled()) {
        if (!outages.empty()) throw std::invalid_argument("Matrix FHSS runs replace scheduled tone outages");
        channel.fhss_loss_percent = test.fhss.loss_percent;
    } else if (outages.empty()) {
        channel.data_outages = suite_data_outages(test, payloads, seed);
    } else {
        if (outages.size() != expected_data)
            throw std::invalid_argument("Matrix suite requires one interruption per DATA word");
        channel.data_outages.assign(outages.begin(), outages.end());
    }
    channel.scheduled_data_utc = suite_opening(profile, requested_start, suffix_words);
    const auto address = [&](std::size_t index) {
        return utc_transmit_word_address(profile, *channel.scheduled_data_utc, index);
    };
    const auto quiet_tolerance = profile.utc_uniform_calendar() && !profile.utc_exact_calendar() ? 1u : 0u;
    std::optional<SuiteDataEvidence> data;
    std::optional<SimulationTuningReport> tuning;
    std::optional<SimulationOscillatorReport> oscillators;
    std::size_t next_slot = 0, received = 0, received_lead_in = 0, completions = 0;
    unsigned unexpected_data = 0, unexpected_closures = 0;
    const auto matching_slot = [&](const Receipt& receipt, bool data_decision) -> std::optional<std::size_t> {
        const auto tolerance = data_decision ? 0u : quiet_tolerance;
        for (auto slot = next_slot; slot <= payloads.size(); ++slot) {
            const auto expected_address = address(slot);
            if (expected_address > receipt.ordinal && expected_address - receipt.ordinal > tolerance) break;
            if (expected_address < receipt.ordinal && receipt.ordinal - expected_address > tolerance) continue;
            const bool expected_data_slot = slot < payloads.size() && payloads[slot] != quiet_transmit_slot;
            if (expected_data_slot == data_decision && (!data_decision || receipt.payload == payloads[slot]))
                return slot;
        }
        return std::nullopt;
    };
    std::optional<SimulationFhssLossReport> obstruction;
    auto processing = simulate(profile, Crypto::amateur(), search, payloads, channel,
        [&](SessionUpdate update) {
            if (update.fhss_loss) obstruction = update.fhss_loss;
            if (update.tuning) tuning = update.tuning;
            if (update.oscillators && update.oscillators->observed_samples) oscillators = update.oscillators;
            for (const auto& receipt : update.receipts) {
                const bool data_decision = receipt.decision == Decision::data;
                if (!data_decision && receipt.decision != Decision::complete) continue;
                const auto slot = matching_slot(receipt, data_decision);
                if (!slot) {
                    if (data_decision) ++unexpected_data;
                    else ++unexpected_closures;
                    continue;
                }
                next_slot = *slot + 1;
                if (data_decision) {
                    if (*slot < suffix_words) ++received_lead_in;
                    if (suffix_words ? *slot == payloads.size() - 1 : !data)
                        data = SuiteDataEvidence{.address = receipt.ordinal, .score = receipt.score,
                            .cutoff = receipt.cutoff, .keyed_placement = receipt.keyed_placement,
                            .statistical = receipt.statistical, .coherent_window = receipt.coherent_window,
                            .carrier_restart_tone = receipt.carrier_restart_tone};
                    ++received;
                } else {
                    ++completions;
                }
            }
            if (!update.input_frames_total) return;
            const auto percent = unsigned(std::clamp(100. * double(update.input_frames_processed) /
                double(update.input_frames_total), 0., 100.));
            progress(percent, update.processing);
        }, stop);
    if (stop.stop_requested()) return {false, "Cancelled", std::nullopt, std::nullopt};

    const bool closed = completions == expected_completions && !unexpected_closures;
    const bool tuned = tuning && tuning->commands && tuning->confirmed_sample;
    const bool delivered = channel.automatic_tuning ? tuned && received_lead_in && data.has_value() :
        received == expected_data;
    const auto planned_gaps = tuning ? tuning->input_gaps : 0u;
    const bool gaps_match = processing.input_gaps == planned_gaps;
    const bool passed = delivered && closed && !unexpected_data && gaps_match;
    std::ostringstream detail;
    detail.imbue(std::locale::classic());
    detail << (passed ? "Passed" : "Failed") << " · DATA " << received << '/' << expected_data;
    if (obstruction)
        detail << " · " << obstruction->transmitted_dwells << " transmitted dwells · "
               << obstruction->attenuated_dwells << " fully attenuated · "
               << obstruction->noisy_dwells << " with +90 dB noise";
    if (!closed) detail << " · closure missing or unexpected";
    else if (expected_completions == 1) detail << " · scored quiet";
    else detail << " · " << completions << " scored quiet slots";
    if (suffix_words && !closed) detail << " · scored quiet " << completions << '/' << expected_completions;
    if (suffix_words)
        detail << " · lead-in DATA " << received_lead_in << '/' << suffix_words
               << " · payload " << (data ? "received" : "missing");
    if (tuning) {
        detail << " · Auto tuning " << (tuning->confirmed ? "confirmed" : "unconfirmed") << " · "
               << tuning->commands << " commands · final RX correction " << std::fixed << std::setprecision(0)
               << std::showpos << tuning->offset_hz << std::noshowpos << " Hz";
        if (tuning->recenter_commands) detail << " · " << tuning->recenter_commands << " tracking retunes";
        if (planned_gaps) detail << " · " << planned_gaps << " tuning gaps";
        if (tuned && received_lead_in) detail << " · opens during lead-in";
    }
    if ((!delivered || !closed) && processing.energy_maximum) {
        detail << " · peak RX energy score " << std::fixed << std::setprecision(3) << *processing.energy_maximum;
        if (processing.energy_maximum_cutoff) detail << " / cutoff " << *processing.energy_maximum_cutoff;
    }
    if (unexpected_data) detail << " · " << unexpected_data << " unexpected DATA";
    if (unexpected_closures) detail << " · " << unexpected_closures << " unexpected closures";
    if (!gaps_match) detail << " · " << processing.input_gaps << " input gaps";
    SuiteResult result{passed, detail.str(), data, channel.scheduled_data_utc};
    result.interference = channel.interference;
    result.oscillators = oscillators;
    result.receiver_adapters = std::move(processing.adapters);
    if (auto& work = processing.simulation_work) {
        result.receive_service = SuiteReceiverService{
            .capture_seconds = double(processing.received) / profile.iq_rate_hz(),
            .service_seconds = work->receiver_seconds + work->receiver_setup_seconds,
            .setup_seconds = work->receiver_setup_seconds, .input_gaps = processing.input_gaps,
            .tuning_gaps = planned_gaps,
            .acquisition_exhausted = processing.acquisition_exhausted,
            .projection_prefetch_wait_seconds = processing.projection_queue_wait_seconds,
            .scoring_contention = processing.scoring_contention};
        result.render_adapters = std::move(work->render_adapters);
    }
    return result;
}

} // namespace datapump::gui::matrix_ui
