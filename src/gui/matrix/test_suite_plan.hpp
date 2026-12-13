#pragma once

#include "datapump/execution.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/tuning.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <stop_token>
#include <stdexcept>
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

enum class SpreadTestSuite { hf, hf_gpsdo, hf_mediocre, hf_crystal, all };

inline constexpr double hf_suite_loss_ceiling_db = 210.;
inline constexpr std::array hf_spread_test_suites{SpreadTestSuite::hf, SpreadTestSuite::hf_gpsdo,
    SpreadTestSuite::hf_mediocre, SpreadTestSuite::hf_crystal};

struct HfSpreadTestSettings {
    std::string_view name, baseband_oscillator, shift_oscillator;
};

inline constexpr HfSpreadTestSettings hf_spread_test_settings(SpreadTestSuite suite) {
    switch (suite) {
    case SpreadTestSuite::hf: return {"HF IC-7100", "crystal", "ic-7100"};
    case SpreadTestSuite::hf_gpsdo: return {"HF GPSDO", "gpsdo-xo", "baseband-clock"};
    case SpreadTestSuite::hf_mediocre: return {"HF Mediocre", "crystal", "cb-ssb"};
    case SpreadTestSuite::hf_crystal: return {"HF Free-Running Crystal", "crystal", "crystal"};
    case SpreadTestSuite::all: break;
    }
    throw std::invalid_argument("Select an individual Matrix HF test suite");
}

inline constexpr std::string_view spread_test_suite_name(SpreadTestSuite suite) {
    return suite == SpreadTestSuite::all ? "All Test Suites" : hf_spread_test_settings(suite).name;
}

inline matrix::LinkInputs spread_test_suite_link_inputs(SpreadTestSuite suite, std::string_view spread,
                                                      double path_loss_db) {
    const auto settings = hf_spread_test_settings(suite);
    // Reproduce today's ordinary operating assumptions for each named radio.
    return {.transmit_dbm = 0., .path_loss_db = path_loss_db, .noise_dbm_hz = -174., .reserve_db = 3.,
        .shift_hz = 30.e6, .baseband_oscillator = settings.baseband_oscillator,
        .shift_oscillator = settings.shift_oscillator, .spread = spread,
        .oscillator_environment = matrix::OscillatorEnvironment::automatic};
}

struct SuiteCase {
    std::string_view spread_id, label;
    double path_loss_db;
    matrix::LinkPlan plan;
    SpreadTestSuite suite;
};

inline std::vector<SuiteCase> plan_spread_test_suite(SpreadTestSuite selected, std::stop_token stop = {}) {
    constexpr int tenths_per_db = 10;
    const matrix::Profile geometry{.address_mode = matrix::AddressMode::utc};
    const auto spreads = matrix_spread_options();
    std::vector<SuiteCase> cases;
    cases.reserve(spreads.size() * (selected == SpreadTestSuite::all ? hf_spread_test_suites.size() : 1));
    for (const auto suite : hf_spread_test_suites) {
        if (selected != suite && selected != SpreadTestSuite::all) continue;
        for (const auto& spread : spreads) {
            int loss = static_cast<int>(hf_suite_loss_ceiling_db * tenths_per_db);
            for (;;) {
                execution::checkpoint();
                if (stop.stop_requested()) return {};
                const auto path_loss_db = double(loss) / tenths_per_db;
                auto plan = matrix::plan_link(spread_test_suite_link_inputs(suite, spread.id, path_loss_db), geometry);
                if (plan.fits || !loss || plan.word_seconds == 0.) {
                    cases.push_back({spread.id, spread.name, path_loss_db, std::move(plan), suite});
                    break;
                }
                // A rejection considers all eligible profiles. Lowering loss
                // adds that relief to their margins. Keep a tenth on the
                // boundary when roundoff makes its status ambiguous.
                const auto shortfall = std::clamp(tenths_per_db * plan.margin_shortfall_db, 0., double(loss));
                constexpr double roundoff_tenths = 1.e-8;
                loss -= std::max(1, static_cast<int>(std::ceil(shortfall - roundoff_tenths)));
            }
        }
    }
    return cases;
}

} // namespace datapump::gui::matrix_ui
