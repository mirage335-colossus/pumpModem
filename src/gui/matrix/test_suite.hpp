#pragma once

#include "test_suite_plan.hpp"
#include "datapump/matrix/session.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <locale>
#include <optional>
#include <sstream>
#include <stop_token>
#include <string>

namespace datapump::gui::matrix_ui {

inline constexpr std::uint16_t suite_payload = 0x155;

struct SuiteDataEvidence {
    std::uint64_t address;
    float score, cutoff;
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
                                     std::size_t workspace_bytes = 0, bool grouped_carrier_corrections = true) {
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

    Simulation channel;
    apply_declared_simulation(channel, plan);
    channel.block_en0_db = std::min(100., plan.block_en0_db);
    channel.seed = seed;
    channel.scheduled_data_utc = utc_data_start_at_or_after(requested_start, profile.utc_opening_period());
    const auto data_address = utc_transmit_word_address(profile, *channel.scheduled_data_utc, 0);
    const auto quiet_address = utc_transmit_word_address(profile, *channel.scheduled_data_utc, 1);
    const auto quiet_tolerance = profile.utc_uniform_calendar() && !profile.utc_exact_calendar() ? 1u : 0u;
    std::optional<SuiteDataEvidence> data;
    bool closed = false;
    unsigned unexpected = 0, completions = 0;
    const auto processing = simulate(profile, Crypto::amateur(), search, std::array{suite_payload}, channel,
        [&](SessionUpdate update) {
            for (const auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data) {
                    if (!data && receipt.ordinal == data_address && receipt.payload == suite_payload)
                        data = SuiteDataEvidence{receipt.ordinal, receipt.score, receipt.cutoff};
                    else ++unexpected;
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

    const bool passed = data && closed && completions == 1 && !unexpected && !processing.input_gaps;
    std::ostringstream detail;
    detail.imbue(std::locale::classic());
    detail << (passed ? "Passed" : "Failed") << " · DATA " << (data ? "1/1" : "0/1")
           << " · " << (closed && completions == 1 ? "scored quiet" : "closure missing or unexpected");
    if (unexpected) detail << " · " << unexpected << " unexpected DATA";
    if (processing.input_gaps) detail << " · " << processing.input_gaps << " input gaps";
    return {passed, detail.str(), data, channel.scheduled_data_utc};
}

} // namespace datapump::gui::matrix_ui
