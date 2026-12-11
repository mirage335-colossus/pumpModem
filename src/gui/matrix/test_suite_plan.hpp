#pragma once

#include "datapump/matrix/link_plan.hpp"
#include "datapump/tuning.hpp"

#include <algorithm>
#include <iterator>
#include <string_view>
#include <utility>
#include <vector>

namespace datapump::gui::matrix_ui {

inline std::vector<tuning::SpreadPreset> matrix_spread_options() {
    const auto registry = tuning::spread_presets();
    std::vector<tuning::SpreadPreset> spreads(registry.begin(), registry.end());
    spreads.reserve(registry.size() + 2);
    const auto add_fast = [&](std::string_view predecessor, const tuning::SpreadPreset& spread) {
        if (std::ranges::find(spreads, spread.id, &tuning::SpreadPreset::id) != spreads.end()) return;
        const auto previous = std::ranges::find(spreads, predecessor, &tuning::SpreadPreset::id);
        spreads.insert(previous == spreads.end() ? previous : std::next(previous), spread);
    };
    add_fast("none", tuning::fast_acoustic_worst_spread);
    add_fast("hf-midlatitude-moderate", tuning::fast_hf_common_spread);
    return spreads;
}

enum class SpreadTestSuite { hf, hf_gpsdo, all };

inline constexpr double gpsdo_suite_loss_ceiling_db = 190.;

inline std::string_view spread_test_suite_name(SpreadTestSuite suite) {
    switch (suite) {
    case SpreadTestSuite::hf: return "HF";
    case SpreadTestSuite::hf_gpsdo: return "HF GPSDO";
    case SpreadTestSuite::all: return "All Test Suites";
    }
    return {};
}

inline matrix::LinkInputs spread_test_suite_link_inputs(SpreadTestSuite suite, std::string_view spread,
                                                      double path_loss_db) {
    const bool gpsdo = suite == SpreadTestSuite::hf_gpsdo;
    return {.transmit_dbm = 0., .path_loss_db = path_loss_db, .noise_dbm_hz = -174., .reserve_db = 3.,
        .shift_hz = 30.e6, .baseband_oscillator = gpsdo ? "gpsdo-xo" : "crystal",
        .shift_oscillator = gpsdo ? "baseband-clock" : "ic-7100", .spread = spread};
}

struct SuiteCase {
    std::string_view spread_id, label;
    double path_loss_db;
    matrix::LinkPlan plan;
    SpreadTestSuite suite;
};

inline std::vector<SuiteCase> plan_spread_test_suite(SpreadTestSuite selected) {
    constexpr int tenths_per_db = 10;
    const matrix::Profile geometry{.address_mode = matrix::AddressMode::utc};
    const auto spreads = matrix_spread_options();
    std::vector<SuiteCase> cases;
    cases.reserve(spreads.size() * (selected == SpreadTestSuite::all ? 2 : 1));
    for (const auto suite : {SpreadTestSuite::hf, SpreadTestSuite::hf_gpsdo}) {
        if (selected != suite && selected != SpreadTestSuite::all) continue;
        const auto ceiling = suite == SpreadTestSuite::hf ? matrix::max_link_path_loss_db : gpsdo_suite_loss_ceiling_db;
        for (const auto& spread : spreads) {
            int loss = static_cast<int>(ceiling * tenths_per_db);
            for (;;) {
                const auto path_loss_db = double(loss) / tenths_per_db;
                auto plan = matrix::plan_link(spread_test_suite_link_inputs(suite, spread.id, path_loss_db), geometry);
                if (plan.fits || !loss || plan.word_seconds == 0.) {
                    cases.push_back({spread.id, spread.name, path_loss_db, std::move(plan), suite});
                    break;
                }
                // A rejection considers all eligible profiles. Lowering loss
                // adds precisely that relief to each profile's margin and can
                // only remove candidates at the rolling-mode C/N0 gate. Skip
                // proven rejections while keeping one tenth of rounding slack.
                const auto shortfall = std::clamp(tenths_per_db * plan.margin_shortfall_db, 0., double(loss));
                loss -= std::max(1, static_cast<int>(shortfall) - 1);
            }
        }
    }
    return cases;
}

} // namespace datapump::gui::matrix_ui
