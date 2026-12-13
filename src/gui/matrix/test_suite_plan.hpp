#pragma once

#include "datapump/execution.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/tuning.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <optional>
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

enum class SpreadTestSuite {
    hf, hf_gpsdo, hf_mediocre, hf_crystal, all, sub9_tcxo, sub9_ocxo, hf_all, sub9_all,
    eme_ocxo, acoustic, eme_xo, eme_all, acoustic_all, eme_ic7100_if, eme_cb_lead_in, eme_ic_lead_in
};

inline constexpr double hf_suite_loss_ceiling_db = 210.;
inline constexpr double sub9_suite_loss_db = 109.;
inline constexpr double eme_suite_loss_db = 186.;
inline constexpr double eme_suite_power_watts = 1500.;
inline constexpr double acoustic_suite_loss_db = 4.21;
inline constexpr double acoustic_suite_margin_ceiling_db = 96.;
inline constexpr std::string_view eme_suite_spread = "eme-focused";
inline constexpr std::array spread_test_suites{SpreadTestSuite::hf, SpreadTestSuite::hf_gpsdo,
    SpreadTestSuite::hf_mediocre, SpreadTestSuite::hf_crystal, SpreadTestSuite::sub9_tcxo,
    SpreadTestSuite::sub9_ocxo, SpreadTestSuite::eme_ocxo, SpreadTestSuite::eme_xo,
    SpreadTestSuite::eme_ic7100_if, SpreadTestSuite::eme_cb_lead_in, SpreadTestSuite::eme_ic_lead_in,
    SpreadTestSuite::acoustic};

inline constexpr bool is_sub9_spread_test_suite(SpreadTestSuite suite) {
    return suite == SpreadTestSuite::sub9_tcxo || suite == SpreadTestSuite::sub9_ocxo;
}

inline constexpr bool is_hf_spread_test_suite(SpreadTestSuite suite) {
    return suite == SpreadTestSuite::hf || suite == SpreadTestSuite::hf_gpsdo ||
        suite == SpreadTestSuite::hf_mediocre || suite == SpreadTestSuite::hf_crystal;
}

inline constexpr bool is_eme_acquisition_spread_test_suite(SpreadTestSuite suite) {
    return suite == SpreadTestSuite::eme_cb_lead_in || suite == SpreadTestSuite::eme_ic_lead_in;
}

inline constexpr bool is_eme_extended_spread_test_suite(SpreadTestSuite suite) {
    return suite == SpreadTestSuite::eme_ic7100_if || is_eme_acquisition_spread_test_suite(suite);
}

inline constexpr bool is_eme_spread_test_suite(SpreadTestSuite suite) {
    return suite == SpreadTestSuite::eme_ocxo || suite == SpreadTestSuite::eme_xo ||
        is_eme_extended_spread_test_suite(suite);
}

inline constexpr bool includes_spread_test_suite(SpreadTestSuite requested, SpreadTestSuite individual) {
    if (std::ranges::find(spread_test_suites, individual) == spread_test_suites.end()) return false;
    if (requested == individual || requested == SpreadTestSuite::all) return true;
    if (requested == SpreadTestSuite::sub9_all) return is_sub9_spread_test_suite(individual);
    if (requested == SpreadTestSuite::hf_all) return is_hf_spread_test_suite(individual);
    if (requested == SpreadTestSuite::eme_all) return is_eme_spread_test_suite(individual);
    if (requested == SpreadTestSuite::acoustic_all) return individual == SpreadTestSuite::acoustic;
    return false;
}

struct SpreadTestSettings {
    std::string_view name, baseband_oscillator, shift_oscillator;
};

inline constexpr SpreadTestSettings spread_test_settings(SpreadTestSuite suite) {
    switch (suite) {
    case SpreadTestSuite::hf: return {"HF IC-7100", "crystal", "ic-7100"};
    case SpreadTestSuite::hf_gpsdo: return {"HF GPSDO", "gpsdo-xo", "baseband-clock"};
    case SpreadTestSuite::hf_mediocre: return {"HF Mediocre", "crystal", "cb-ssb"};
    case SpreadTestSuite::hf_crystal: return {"HF Free-Running Crystal", "crystal", "crystal"};
    case SpreadTestSuite::sub9_tcxo: return {"Sub9kHz GPSDO TCXO", "gpsdo-tcxo", "baseband-clock"};
    case SpreadTestSuite::sub9_ocxo: return {"Sub9kHz GPSDO OCXO", "gpsdo-ocxo", "baseband-clock"};
    case SpreadTestSuite::eme_ocxo: return {"EME GPSDO OCXO", "gpsdo-ocxo", "baseband-clock"};
    case SpreadTestSuite::acoustic: return {"Acoustic", "crystal", "crystal"};
    case SpreadTestSuite::eme_xo: return {"EME GPSDO hobbyist XO", "gpsdo-xo", "baseband-clock"};
    case SpreadTestSuite::eme_ic7100_if: return {"EME IC-7100-class Wide IF", "crystal", "ic-7100"};
    case SpreadTestSuite::eme_cb_lead_in: return {"EME CB-class Lead-in", "crystal", "cb-ssb"};
    case SpreadTestSuite::eme_ic_lead_in: return {"EME IC-class Lead-in", "crystal", "ic-7100"};
    case SpreadTestSuite::hf_all:
    case SpreadTestSuite::sub9_all:
    case SpreadTestSuite::eme_all:
    case SpreadTestSuite::acoustic_all:
    case SpreadTestSuite::all: break;
    }
    throw std::invalid_argument("Select an individual Matrix test suite");
}

inline constexpr std::string_view spread_test_suite_name(SpreadTestSuite suite) {
    switch (suite) {
    case SpreadTestSuite::all: return "All Test Suites";
    case SpreadTestSuite::hf_all: return "HF - All Test Suites";
    case SpreadTestSuite::sub9_all: return "Sub9kHz - All Test Suites";
    case SpreadTestSuite::eme_all: return "EME - All Test Suites";
    case SpreadTestSuite::acoustic_all: return "Acoustic - All Test Suites";
    default: return spread_test_settings(suite).name;
    }
}

inline matrix::LinkInputs spread_test_suite_link_inputs(SpreadTestSuite suite, std::string_view spread,
                                                      double path_loss_db) {
    const auto settings = spread_test_settings(suite);
    if (suite == SpreadTestSuite::acoustic)
        return {.transmit_dbm = 30., .path_loss_db = path_loss_db, .noise_dbm_hz = -73.5,
            .reserve_db = acoustic_suite_margin_ceiling_db, .shift_hz = 0.,
            .baseband_oscillator = settings.baseband_oscillator, .shift_oscillator = settings.shift_oscillator,
            .spread = spread, .oscillator_environment = matrix::OscillatorEnvironment::verified_lock};
    const bool sub9 = is_sub9_spread_test_suite(suite);
    const bool eme = is_eme_spread_test_suite(suite);
    const bool wide_eme = is_eme_extended_spread_test_suite(suite);
    const auto environment = eme && !wide_eme ? matrix::OscillatorEnvironment::verified_lock :
        matrix::OscillatorEnvironment::automatic;
    return {.transmit_dbm = eme ? 10. * std::log10(eme_suite_power_watts * 1000.) :
            (sub9 ? 10. * std::log10(50.) : 0.), .path_loss_db = path_loss_db,
        .noise_dbm_hz = eme ? -178. : (sub9 ? -89. : -174.), .reserve_db = 3.,
        .shift_hz = eme ? 5.8e9 : (sub9 ? 0. : 30.e6), .baseband_oscillator = settings.baseband_oscillator,
        .shift_oscillator = settings.shift_oscillator, .spread = spread,
        .oscillator_environment = environment,
        .carrier_hz = sub9 ? std::optional{matrix::sub9_default_carrier_hz} : std::nullopt,
        .wide_eme_capture = wide_eme, .wide_eme_coarse = suite == SpreadTestSuite::eme_cb_lead_in};
}

struct SuiteCase {
    std::string_view spread_id, label;
    double path_loss_db;
    matrix::LinkPlan plan;
    SpreadTestSuite suite;
    double attenuation_db = 0.;
};

inline std::vector<SuiteCase> plan_spread_test_suite(SpreadTestSuite selected, std::stop_token stop = {}) {
    constexpr int tenths_per_db = 10;
    const matrix::Profile geometry{.address_mode = matrix::AddressMode::utc};
    const auto spreads = matrix_spread_options();
    std::vector<SuiteCase> cases;
    for (const auto suite : spread_test_suites) {
        if (!includes_spread_test_suite(selected, suite)) continue;
        const bool sub9 = is_sub9_spread_test_suite(suite);
        const bool eme = is_eme_spread_test_suite(suite);
        const bool acoustic = suite == SpreadTestSuite::acoustic;
        std::optional<double> fixed_loss;
        if (acoustic) fixed_loss = acoustic_suite_loss_db;
        else if (sub9) fixed_loss = sub9_suite_loss_db;
        else if (eme) fixed_loss = eme_suite_loss_db;
        for (const auto& spread : spreads) {
            if (sub9 && spread.id != "none" && spread.id != "sub9-best" && spread.id != "sub9-moderate") continue;
            if (eme && spread.id != eme_suite_spread) continue;
            if (acoustic && spread.id != "none" && spread.id != "acoustic-worst") continue;
            int loss = static_cast<int>(hf_suite_loss_ceiling_db * tenths_per_db);
            for (;;) {
                execution::checkpoint();
                if (stop.stop_requested()) return {};
                const auto path_loss_db = fixed_loss.value_or(double(loss) / tenths_per_db);
                auto plan = matrix::plan_link(spread_test_suite_link_inputs(suite, spread.id, path_loss_db), geometry);
                if (fixed_loss || plan.fits || !loss || plan.word_seconds == 0.) {
                    cases.push_back({spread.id, spread.name, path_loss_db, std::move(plan), suite,
                        acoustic ? acoustic_suite_margin_ceiling_db : 0.});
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
