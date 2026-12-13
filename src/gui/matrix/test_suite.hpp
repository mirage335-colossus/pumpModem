#pragma once

#include "test_suite_plan.hpp"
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

inline bool suite_has_independent_rf_reference(const matrix::SimulationOscillators& oscillator) {
    return !oscillator.shared_reference && oscillator.rf_bound_ppm > 0. && oscillator.shift_hz != 0.;
}

inline double suite_outage_energy_limit(const matrix::LinkPlan& plan, double attenuation_db = 0.) {
    const auto remaining_margin = plan.uninterrupted_margin_db.value_or(plan.margin_db) - attenuation_db;
    return matrix::interruption_energy_limit(remaining_margin);
}

inline std::vector<matrix::SimulationDataOutage> suite_data_outages(const matrix::LinkPlan& plan,
        std::size_t word_count, std::uint64_t case_seed, double attenuation_db = 0.) {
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
        outages.push_back({word, start(random), muted, independent ? rf_fraction(rf_random) : 0.});
    }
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
};

struct SuiteResult {
    bool passed = false;
    std::string detail;
    std::optional<SuiteDataEvidence> data;
    std::optional<matrix::UtcTime> scheduled_data_utc;
};

inline SuiteResult simulate_suite_case(const SuiteCase& test, matrix::Compute compute, std::uint64_t seed,
                                     matrix::UtcTime requested_start,
                                     const std::function<void(unsigned, const matrix::Processing&)>& progress,
                                     std::stop_token stop, unsigned workers = 0,
                                     std::size_t workspace_bytes = 0, bool grouped_carrier_corrections = true,
                                     std::span<const matrix::SimulationDataOutage> outages = {},
                                     std::span<const std::uint16_t> payloads = suite_words) {
    using namespace matrix;
    const auto& plan = test.plan;
    const auto& profile = plan.profile;
    auto search = plan.search;
    search.compute = compute;
    search.grouped_carrier_corrections = grouped_carrier_corrections;
    if (workers) search.workers = workers;
    if (workspace_bytes) search.workspace_bytes = workspace_bytes;
    search.keep_detector = false;
    search.keep_tone_scope = false;
    search.quiet_slots = 1;
    if (profile.sub9()) {
        // The suite injects one DATA opening near the start of capture. Keep
        // blind UTC acquisition around it without searching for new openings
        // hours into the trailing quiet interval if that word is missed.
        search.acquisition_window_samples = static_cast<unsigned>(20. * profile.iq_rate_hz());
    }

    Simulation channel;
    apply_declared_simulation(channel, plan);
    // Keep the planned link quote intact for reports; attenuation models the
    // test's stated sensitivity endpoint on the generated receive signal.
    channel.block_en0_db = std::min(100., plan.block_en0_db - test.attenuation_db);
    channel.seed = seed;
    if (outages.empty()) {
        channel.data_outages = suite_data_outages(plan, payloads.size(), seed, test.attenuation_db);
    } else {
        if (outages.size() != payloads.size())
            throw std::invalid_argument("Matrix suite requires one interruption per DATA word");
        channel.data_outages.assign(outages.begin(), outages.end());
    }
    channel.scheduled_data_utc = utc_data_start_at_or_after(requested_start, profile.utc_opening_period());
    const auto address = [&](std::size_t index) {
        return utc_transmit_word_address(profile, *channel.scheduled_data_utc, index);
    };
    const auto quiet_address = address(payloads.size());
    const auto quiet_tolerance = profile.utc_uniform_calendar() && !profile.utc_exact_calendar() ? 1u : 0u;
    std::optional<SuiteDataEvidence> data;
    std::size_t received = 0;
    bool closed = false;
    unsigned unexpected = 0, completions = 0;
    const auto processing = simulate(profile, Crypto::amateur(), search, payloads, channel,
        [&](SessionUpdate update) {
            for (const auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data) {
                    if (received < payloads.size() && receipt.ordinal == address(received) &&
                        receipt.payload == payloads[received]) {
                        if (!data)
                            data = SuiteDataEvidence{receipt.ordinal, receipt.score, receipt.cutoff, receipt.keyed_placement};
                        ++received;
                    } else ++unexpected;
                } else if (receipt.decision == Decision::complete) {
                    ++completions;
                    const auto distance = std::max(receipt.ordinal, quiet_address) - std::min(receipt.ordinal, quiet_address);
                    closed |= distance <= quiet_tolerance;
                }
            }
            if (!update.input_frames_total) return;
            const auto percent = unsigned(std::clamp(100. * double(update.input_frames_processed) /
                double(update.input_frames_total), 0., 100.));
            progress(percent, update.processing);
        }, stop);
    if (stop.stop_requested()) return {false, "Cancelled", std::nullopt, std::nullopt};

    const bool passed = received == payloads.size() && closed && completions == 1 && !unexpected &&
        !processing.input_gaps;
    std::ostringstream detail;
    detail.imbue(std::locale::classic());
    detail << (passed ? "Passed" : "Failed") << " · DATA " << received << '/' << payloads.size()
           << " · " << (closed && completions == 1 ? "scored quiet" : "closure missing or unexpected");
    if (received < payloads.size() && processing.energy_maximum) {
        detail << " · peak RX energy score " << std::fixed << std::setprecision(3) << *processing.energy_maximum;
        if (processing.energy_maximum_cutoff) detail << " / cutoff " << *processing.energy_maximum_cutoff;
    }
    if (unexpected) detail << " · " << unexpected << " unexpected DATA";
    if (processing.input_gaps) detail << " · " << processing.input_gaps << " input gaps";
    return {passed, detail.str(), data, channel.scheduled_data_utc};
}

} // namespace datapump::gui::matrix_ui
