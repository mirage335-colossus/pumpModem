#pragma once

#include "../spread_presets.hpp"
#include "datapump/execution.hpp"
#include "datapump/matrix/carrier.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/ssb_filter.hpp"
#include "datapump/tuning.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <span>
#include <stop_token>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace datapump::gui::matrix_ui {

enum class SpreadTestSuite {
    hf, hf_gpsdo, hf_mediocre, hf_crystal, all, sub9_tcxo, sub9_ocxo, hf_all, sub9_all,
    eme_ocxo, acoustic, eme_xo, eme_all, acoustic_all, eme_ic7100_if, eme_cb_lead_in, eme_ic_lead_in,
    vhf_cb, vhf_ic, vhf_gpsdo, uhf_ic, uhf_gpsdo, vhf_uhf_all
};

inline constexpr double hf_suite_loss_ceiling_db = 210.;
inline constexpr double vhf_uhf_suite_loss_ceiling_db = 250.;
inline constexpr double vhf_uhf_suite_power_watts = 40.;
inline constexpr double sub9_suite_loss_db = 109.;
inline constexpr double eme_suite_loss_db = 186.;
inline constexpr double eme_suite_power_watts = 1500.;
inline constexpr double acoustic_suite_loss_db = 4.21;
inline constexpr double acoustic_suite_margin_ceiling_db = 96.;
inline constexpr double false_admission_hf_loss_db = 154.;
inline constexpr double false_admission_vhf_uhf_loss_db = 200.;
inline constexpr double false_admission_acoustic_reserve_db = 60.;
inline constexpr std::string_view eme_suite_spread = "eme-focused";
inline constexpr std::array spread_test_suites{SpreadTestSuite::hf, SpreadTestSuite::hf_gpsdo,
    SpreadTestSuite::hf_mediocre, SpreadTestSuite::hf_crystal, SpreadTestSuite::sub9_tcxo,
    SpreadTestSuite::sub9_ocxo, SpreadTestSuite::eme_ocxo, SpreadTestSuite::eme_xo,
    SpreadTestSuite::eme_ic7100_if, SpreadTestSuite::eme_cb_lead_in, SpreadTestSuite::eme_ic_lead_in,
    SpreadTestSuite::acoustic, SpreadTestSuite::vhf_cb, SpreadTestSuite::vhf_ic, SpreadTestSuite::vhf_gpsdo,
    SpreadTestSuite::uhf_ic, SpreadTestSuite::uhf_gpsdo};

inline constexpr bool is_sub9_spread_test_suite(SpreadTestSuite suite) {
    return suite == SpreadTestSuite::sub9_tcxo || suite == SpreadTestSuite::sub9_ocxo;
}

inline constexpr bool is_hf_spread_test_suite(SpreadTestSuite suite) {
    return suite == SpreadTestSuite::hf || suite == SpreadTestSuite::hf_gpsdo ||
        suite == SpreadTestSuite::hf_mediocre || suite == SpreadTestSuite::hf_crystal;
}

inline constexpr bool is_vhf_uhf_spread_test_suite(SpreadTestSuite suite) {
    return suite == SpreadTestSuite::vhf_cb || suite == SpreadTestSuite::vhf_ic ||
        suite == SpreadTestSuite::vhf_gpsdo || suite == SpreadTestSuite::uhf_ic || suite == SpreadTestSuite::uhf_gpsdo;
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
    if (requested == SpreadTestSuite::vhf_uhf_all) return is_vhf_uhf_spread_test_suite(individual);
    if (requested == SpreadTestSuite::eme_all) return is_eme_spread_test_suite(individual);
    if (requested == SpreadTestSuite::acoustic_all) return individual == SpreadTestSuite::acoustic;
    return false;
}

struct SpreadTestSettings {
    std::string_view name, baseband_oscillator, shift_oscillator;
    double shift_hz = 30.e6;
};

inline constexpr SpreadTestSettings spread_test_settings(SpreadTestSuite suite) {
    switch (suite) {
    case SpreadTestSuite::hf: return {"HF IC-7100", "crystal", "ic-7100"};
    case SpreadTestSuite::hf_gpsdo: return {"HF GPSDO", "gpsdo-xo", "baseband-clock"};
    case SpreadTestSuite::hf_mediocre: return {"HF Mediocre", "crystal", "cb-ssb"};
    case SpreadTestSuite::hf_crystal: return {"HF Free-Running Crystal", "crystal", "crystal"};
    case SpreadTestSuite::sub9_tcxo: return {"Sub9kHz GPSDO TCXO", "gpsdo-tcxo", "baseband-clock", 0.};
    case SpreadTestSuite::sub9_ocxo: return {"Sub9kHz GPSDO OCXO", "gpsdo-ocxo", "baseband-clock", 0.};
    case SpreadTestSuite::eme_ocxo: return {"EME GPSDO OCXO", "gpsdo-ocxo", "baseband-clock", 5.8e9};
    case SpreadTestSuite::acoustic: return {"Acoustic", "crystal", "crystal", 0.};
    case SpreadTestSuite::eme_xo: return {"EME GPSDO hobbyist XO", "gpsdo-xo", "baseband-clock", 5.8e9};
    case SpreadTestSuite::eme_ic7100_if: return {"EME IC-7100 Wide IF", "crystal", "ic-7100", 5.8e9};
    case SpreadTestSuite::eme_cb_lead_in: return {"EME Mediocre Lead-in", "crystal", "cb-ssb", 5.8e9};
    case SpreadTestSuite::eme_ic_lead_in: return {"EME IC-7100 Lead-in", "crystal", "ic-7100", 5.8e9};
    case SpreadTestSuite::vhf_cb: return {"VHF Mediocre", "crystal", "cb-ssb", 144.e6};
    case SpreadTestSuite::vhf_ic: return {"VHF IC-7100", "crystal", "ic-7100", 144.e6};
    case SpreadTestSuite::vhf_gpsdo: return {"VHF GPSDO", "gpsdo-xo", "baseband-clock", 144.e6};
    case SpreadTestSuite::uhf_ic: return {"UHF IC-7100", "crystal", "ic-7100", 450.e6};
    case SpreadTestSuite::uhf_gpsdo: return {"UHF GPSDO", "gpsdo-xo", "baseband-clock", 450.e6};
    case SpreadTestSuite::hf_all:
    case SpreadTestSuite::sub9_all:
    case SpreadTestSuite::eme_all:
    case SpreadTestSuite::acoustic_all:
    case SpreadTestSuite::vhf_uhf_all:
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
    case SpreadTestSuite::vhf_uhf_all: return "VHF and UHF All Test Suites";
    default: return spread_test_settings(suite).name;
    }
}

inline constexpr std::string_view false_admission_suite_name(SpreadTestSuite suite) {
    switch (suite) {
    case SpreadTestSuite::all: return "False Admissions All Test Suites";
    case SpreadTestSuite::eme_ic7100_if: return "EME Wide IF";
    default: return spread_test_suite_name(suite);
    }
}

inline constexpr double suite_data_watts(SpreadTestSuite suite) {
    if (suite == SpreadTestSuite::acoustic) return 1.;
    if (is_eme_spread_test_suite(suite)) return eme_suite_power_watts;
    if (is_vhf_uhf_spread_test_suite(suite)) return vhf_uhf_suite_power_watts;
    return is_sub9_spread_test_suite(suite) ? .05 : .001;
}

inline matrix::LinkInputs spread_test_suite_link_inputs(SpreadTestSuite suite, std::string_view spread,
                                                      double path_loss_db, bool false_admissions = false) {
    const auto settings = spread_test_settings(suite);
    const auto transmit_dbm = 10. * std::log10(suite_data_watts(suite) * 1000.);
    if (suite == SpreadTestSuite::acoustic)
        return {.transmit_dbm = transmit_dbm, .path_loss_db = path_loss_db, .noise_dbm_hz = -73.5,
            .reserve_db = false_admissions ? false_admission_acoustic_reserve_db : acoustic_suite_margin_ceiling_db,
            .shift_hz = settings.shift_hz,
            .baseband_oscillator = settings.baseband_oscillator, .shift_oscillator = settings.shift_oscillator,
            .spread = spread, .oscillator_environment = matrix::OscillatorEnvironment::verified_lock};
    const bool sub9 = is_sub9_spread_test_suite(suite);
    const bool eme = is_eme_spread_test_suite(suite);
    const bool wide_eme = is_eme_extended_spread_test_suite(suite);
    const auto environment = eme && !wide_eme ? matrix::OscillatorEnvironment::verified_lock :
        matrix::OscillatorEnvironment::automatic;
    return {.transmit_dbm = transmit_dbm, .path_loss_db = path_loss_db,
        .noise_dbm_hz = eme ? -178. : (sub9 ? -89. : -174.), .reserve_db = 3.,
        .shift_hz = settings.shift_hz, .baseband_oscillator = settings.baseband_oscillator,
        .shift_oscillator = settings.shift_oscillator, .spread = spread,
        .oscillator_environment = environment,
        .carrier_hz = sub9 ? std::optional{matrix::sub9_default_carrier_hz} : std::nullopt,
        .wide_eme_capture = wide_eme, .wide_eme_coarse = suite == SpreadTestSuite::eme_cb_lead_in};
}

enum class AdmissionTest { background, wrong_key };

struct WrongKeyOverlapChoice {
    std::string_view name;
    std::optional<double> relative_received_power_db;
};
inline constexpr std::array wrong_key_overlap_choices{
    WrongKeyOverlapChoice{"skip",{}}, WrongKeyOverlapChoice{"no overlap",{}},
    WrongKeyOverlapChoice{"+3dB",3.}, WrongKeyOverlapChoice{"-3dB",-3.},
    WrongKeyOverlapChoice{"-10dB",-10.}, WrongKeyOverlapChoice{"-20dB",-20.}};
inline constexpr std::array<std::string_view,3> default_wrong_key_overlap_choices{
    "-20dB","-3dB","no overlap"};

// Helper power includes DATA. Resolve relative settings against each
// individual suite's transmitter, even in a multi-band batch.
struct SuiteCarrierChoice {
    std::string_view name;
    double watts = 0.;
    double relative_db = 0.;
    std::string_view aux_only{};
};
inline constexpr std::array suite_carrier_choices{
    SuiteCarrierChoice{.name="None"},
    SuiteCarrierChoice{.name="Helper Carrier 2mW", .watts=.002},
    SuiteCarrierChoice{.name="Helper Carrier 100mW", .watts=.1},
    SuiteCarrierChoice{.name="Helper Carrier 4W", .watts=4.},
    SuiteCarrierChoice{.name="Helper Carrier 40W", .watts=40.},
    SuiteCarrierChoice{.name="Helper Carrier 1.5kW", .watts=1500.},
    SuiteCarrierChoice{.name="Helper Carrier +3dB", .relative_db=3.},
    SuiteCarrierChoice{.name="Helper Carrier +13dB", .relative_db=13.},
    SuiteCarrierChoice{.name="Helper Carrier +16dB", .relative_db=16.},
    SuiteCarrierChoice{.name="Helper Carrier +17dB", .relative_db=17.},
    SuiteCarrierChoice{.name="Helper Carrier +26dB", .relative_db=26.},
    SuiteCarrierChoice{.name="Helper Carrier +42dB", .relative_db=42.},
    SuiteCarrierChoice{.name="Aux only +3dB", .aux_only="+3dB"},
    SuiteCarrierChoice{.name="Aux only -3dB", .aux_only="-3dB"},
    SuiteCarrierChoice{.name="Aux only -10dB", .aux_only="-10dB"}};
using SuiteCarrierRuns = std::array<std::string,7>;
inline const SuiteCarrierRuns default_suite_carriers{
    "None","None","None","None","None","None","Helper Carrier +13dB"};
using SuiteInterferenceRuns = std::array<std::string,2>;
inline const SuiteInterferenceRuns default_suite_interference{"skip","skip"};
inline constexpr std::array<std::string_view,6> suite_interference_choices{
    "skip","3dB","10dB","20dB","30dB","40dB"};
inline constexpr std::array<std::string_view,6> suite_interference_family_choices{
    "mixed","whistle","am_harmonics","comb","lightning","ignition"};

inline std::optional<matrix::SimulationInterference> suite_interference_from_choice(
        std::string_view choice, std::size_t run, std::string_view family="mixed") {
    const auto found=std::ranges::find(suite_interference_choices,choice);
    const auto selected_family=std::ranges::find(suite_interference_family_choices,family);
    if(found==suite_interference_choices.end()||run<8||run>9||selected_family==suite_interference_family_choices.end())
        throw std::invalid_argument("Unknown Matrix suite interference choice");
    if(choice=="skip")return {};
    const auto db=std::stoi(std::string(choice.substr(0,choice.size()-2)));
    auto kind=matrix::InterferenceKind::carriers;
    if(run==9) {
        if(family=="whistle")kind=matrix::InterferenceKind::whistle;
        else if(family=="am_harmonics")kind=matrix::InterferenceKind::am_harmonics;
        else if(family=="comb")kind=matrix::InterferenceKind::comb;
        else if(family=="lightning")kind=matrix::InterferenceKind::lightning;
        else if(family=="ignition")kind=matrix::InterferenceKind::ignition;
        else kind=matrix::InterferenceKind::mixed;
    }
    return matrix::SimulationInterference{
        .kind=kind,
        .power_db=double(db)};
}

// An off entry omits the run. A list is a snapshot of the last validated
// Shift list, independent of the Console's current hopping mode.
struct SuiteFhssRun {
    matrix::Fhss channels{};
    unsigned loss_percent = 30;
};
using SuiteFhssRuns = std::array<SuiteFhssRun,4>;
inline constexpr std::array suite_loss_percentages{1u,5u,10u,20u,30u,40u,50u,60u,70u,80u,90u,95u,99u};
inline SuiteFhssRuns default_suite_fhss_runs() {
    SuiteFhssRuns result{};
    constexpr std::array dwells{400u,20000u,40000u,400u};
    for(std::size_t i=0;i<result.size();++i)
        result[i].channels={.mode=matrix::FhssMode::fcc,.dwell_ms=dwells[i]};
    return result;
}

inline constexpr auto default_suite_ssb_filter = matrix::SsbFilter::soft_2400;

struct SuiteCase {
    std::string_view spread_id, label;
    double path_loss_db;
    matrix::LinkPlan plan;
    SpreadTestSuite suite;
    double attenuation_db = 0.;
    std::optional<matrix::DataObserverEstimate> observer{};
    std::optional<AdmissionTest> admission_test{};
    unsigned run = 0;
    std::optional<double> overlap_db{};
    SuiteFhssRun fhss{};
    std::string_view carrier_label{};
    std::optional<matrix::CarrierSettings> carrier{};
    matrix::SsbFilter ssb_filter = default_suite_ssb_filter;
    std::optional<matrix::SimulationInterference> interference{};

    double replay_block_en0_db() const { return std::min(100., plan.block_en0_db - attenuation_db); }
    double replay_cn0_db_hz() const {
        return plan.cn0_db_hz + (replay_block_en0_db() - plan.block_en0_db);
    }
};

struct SuiteSsbFilterChoice {
    std::string_view id, label;
    matrix::SsbFilter filter;
};
inline constexpr std::array suite_ssb_filter_choices{
    SuiteSsbFilterChoice{"off", "Off", matrix::SsbFilter::off},
    SuiteSsbFilterChoice{"wide-sharp-3000", "IC-7100 Wide Sharp · 3.0 kHz", matrix::SsbFilter::wide_sharp_3000},
    SuiteSsbFilterChoice{"sharp-2400", "IC-7100 Sharp · 2.4 kHz", matrix::SsbFilter::sharp_2400},
    SuiteSsbFilterChoice{"wide-soft-3000", "IC-7100 Wide Soft · 3.0 kHz", matrix::SsbFilter::wide_soft_3000},
    SuiteSsbFilterChoice{"soft-2400", "IC-7100 Soft · 2.4 kHz", matrix::SsbFilter::soft_2400}};

inline matrix::SsbFilter suite_ssb_filter_from_id(std::string_view id) {
    const auto choice=std::ranges::find(suite_ssb_filter_choices,id,&SuiteSsbFilterChoice::id);
    if(choice==suite_ssb_filter_choices.end())throw std::invalid_argument("Unknown Matrix suite SSB filter");
    return choice->filter;
}

inline constexpr bool suite_uses_ssb_filter(const SuiteCase& test) {
    return test.suite!=SpreadTestSuite::acoustic&&!is_sub9_spread_test_suite(test.suite);
}

inline void apply_suite_carrier(SuiteCase& test, std::string_view name) {
    const auto choice=std::ranges::find(suite_carrier_choices,name,&SuiteCarrierChoice::name);
    if(choice==suite_carrier_choices.end())
        throw std::invalid_argument("Unknown Matrix suite carrier choice");
    test.carrier_label={};
    test.carrier.reset();
    test.plan.search.track_helper=false;
    if(test.admission_test || choice==suite_carrier_choices.begin())return;
    test.carrier_label=choice->name;
    if(!test.plan.fits)return;
    const auto data=suite_data_watts(test.suite);
    const auto total=choice->relative_db ? data*std::pow(10.,choice->relative_db/10.) : choice->watts;
    const bool pilots=choice->aux_only.empty();
    if(test.plan.profile.sub9() || (pilots && total<=data)) {
        test.plan.fits=false;
        test.plan.limit=test.plan.profile.sub9() ? "Sub9 IQ cannot carry the Matrix Auxiliary waveform" :
            "Helper Carrier total power must exceed this suite's DATA power";
        test.observer.reset();
        return;
    }
    test.carrier=matrix::CarrierSettings{.data_watts=data,.helper_watts=total,
        .aux_only=pilots ? "Off" : std::string(choice->aux_only)};
    test.plan.search.track_helper=pilots;
}

// Applied to the per-run copies only. The cached link plans also serve the
// ordinary HF Mediocre and aggregate suites.
inline void apply_suite_clock_sync(std::span<SuiteCase> cases) {
    const matrix::ClockSync clock{
        .policy = {.accuracy_seconds = .010, .region_seconds = .010, .offset_seconds = 0},
        .audio_error_seconds = .070};
    for (auto& test : cases) test.plan.search.clock_sync = clock;
}

inline matrix::LinkInputs suite_case_link_inputs(const SuiteCase& test) {
    auto inputs=spread_test_suite_link_inputs(test.suite,test.spread_id,test.path_loss_db,test.admission_test.has_value());
    if(!test.admission_test)inputs.fhss=test.fhss.channels;
    return inputs;
}

inline std::optional<SuiteCase> plan_suite_case(SpreadTestSuite suite, std::string_view spread,
                                               std::string_view label, std::stop_token stop,
                                               std::optional<AdmissionTest> admission_test = {},
                                               const SuiteFhssRun& hopping = {}) {
    constexpr int tenths_per_db = 10;
    const matrix::Profile geometry{.address_mode = matrix::AddressMode::utc};
    const bool acoustic = suite == SpreadTestSuite::acoustic;
    const bool vhf_uhf = is_vhf_uhf_spread_test_suite(suite);
    const auto ceiling = admission_test ?
        (vhf_uhf ? false_admission_vhf_uhf_loss_db : false_admission_hf_loss_db) :
        (vhf_uhf ? vhf_uhf_suite_loss_ceiling_db : hf_suite_loss_ceiling_db);
    std::optional<double> fixed_loss;
    if (acoustic) fixed_loss = acoustic_suite_loss_db;
    else if (is_sub9_spread_test_suite(suite)) fixed_loss = sub9_suite_loss_db;
    else if (is_eme_spread_test_suite(suite)) fixed_loss = eme_suite_loss_db;
    int loss = static_cast<int>(ceiling * tenths_per_db);
    int rejected_loss = loss + 1;
    const auto quote = [&](double path_loss_db) {
        auto inputs = spread_test_suite_link_inputs(suite, spread, path_loss_db, admission_test.has_value());
        if (!admission_test) inputs.fhss = hopping.channels;
        return matrix::plan_link(inputs, geometry);
    };
    for (;;) {
        execution::checkpoint();
        if (stop.stop_requested()) return {};
        auto path_loss_db = fixed_loss.value_or(double(loss) / tenths_per_db);
        auto plan = quote(path_loss_db);
        if (!fixed_loss && plan.fits && !plan.requires_automatic_tuning) {
            // A rejected quote can price the compact waveform or coarse
            // tuning. An extended HF page or direct capture can still fit
            // above the implied boundary. Check the next tenth, then
            // bisect the remaining interval up to the last rejection.
            auto trial = loss + 1;
            while (rejected_loss - loss > 1) {
                execution::checkpoint();
                if (stop.stop_requested()) return {};
                const auto trial_loss_db = double(trial) / tenths_per_db;
                auto candidate = quote(trial_loss_db);
                if (candidate.fits && !candidate.requires_automatic_tuning) {
                    loss = trial;
                    path_loss_db = trial_loss_db;
                    plan = std::move(candidate);
                } else rejected_loss = trial;
                trial = loss + (rejected_loss - loss) / 2;
            }
        }
        // A structurally incompatible dwell or list has no link-budget
        // shortfall to recover by searching lower losses.
        if (fixed_loss || plan.fits || !loss || plan.word_seconds == 0. ||
            (hopping.channels.enabled() && plan.margin_shortfall_db <= 0.)) {
            SuiteCase test{.spread_id = spread, .label = label, .path_loss_db = path_loss_db,
                .plan = std::move(plan), .suite = suite,
                .attenuation_db = acoustic && !admission_test ? acoustic_suite_margin_ceiling_db : 0.,
                .admission_test = admission_test, .fhss = admission_test ? SuiteFhssRun{} : hopping};
            test.observer = matrix::estimate_data_observer(test.plan, test.replay_cn0_db_hz());
            return test;
        }
        // Use the quoted shortfall to find a feasible lower bound.
        // Recheck the interval above it before accepting the result.
        const auto shortfall = std::clamp(tenths_per_db * plan.margin_shortfall_db, 0., double(loss));
        constexpr double roundoff_tenths = 1.e-8;
        rejected_loss = loss;
        loss -= std::max(1, static_cast<int>(std::ceil(shortfall - roundoff_tenths)));
    }
}

template<class Choice>
inline std::vector<SuiteCase> expand_suite_runs(std::span<const SuiteCase> planned,
        const std::array<Choice,3>& choices,const SuiteFhssRuns& hopping={},
        const SuiteCarrierRuns& carriers=default_suite_carriers,std::stop_token stop={},
        const SuiteInterferenceRuns& interference=default_suite_interference,
        std::string_view interference_family="mixed") {
    std::vector<SuiteCase> expanded;
    for(const auto& base:planned) {
        if(base.admission_test) {
            expanded.push_back(base);
            continue;
        }
        for(std::size_t index=0;index<choices.size();++index) {
            const auto& choice=choices[index];
            const auto selected=std::ranges::find(wrong_key_overlap_choices,choice,&WrongKeyOverlapChoice::name);
            if(selected==wrong_key_overlap_choices.end())
                throw std::invalid_argument("Unknown Matrix wrong-key overlap choice");
            if(selected->name=="skip")continue;
            auto test=base;
            test.run=unsigned(index+1);
            test.overlap_db=selected->relative_received_power_db;
            apply_suite_carrier(test,carriers[test.run-1]);
            expanded.push_back(std::move(test));
        }
        for(std::size_t index=0;index<hopping.size();++index) {
            const auto& run=hopping[index];
            if(!run.channels.enabled())continue;
            execution::checkpoint();
            if(stop.stop_requested())return {};
            // Repeat the suite's own loss search with hopping active. The
            // non-hopping ceiling may leave no reserve for the dwell guards.
            SuiteCase test;
            if(run.channels.mode==matrix::FhssMode::list&&run.channels.shifts_hz.empty()) {
                test=base;
                test.fhss=run;
                test.plan.fits=false;
                test.plan.limit="Apply a list on Matrix FHSS before running Fake: List.";
                test.observer.reset();
            } else {
                auto quote=plan_suite_case(base.suite,base.spread_id,base.label,stop,{},run);
                if(!quote)return {};
                test=std::move(*quote);
                if(test.plan.fits&&test.plan.requires_automatic_tuning&&test.suite!=SpreadTestSuite::eme_cb_lead_in) {
                    test.plan.fits=false;
                    test.plan.limit="This suite has no automatic tuning lead-in.";
                    test.observer.reset();
                }
            }
            test.run=unsigned(4+index);
            apply_suite_carrier(test,carriers[test.run-1]);
            expanded.push_back(std::move(test));
        }
        for(std::size_t index=0;index<interference.size();++index) {
            const auto run=std::size_t{8}+index;
            auto effect=suite_interference_from_choice(interference[index],run,interference_family);
            if(!effect)continue;
            execution::checkpoint();
            if(stop.stop_requested())return {};
            auto test=base;
            test.run=static_cast<unsigned>(run);
            test.interference=*effect;
            test.fhss={};
            test.carrier.reset();
            test.carrier_label={};
            test.overlap_db.reset();
            expanded.push_back(std::move(test));
        }
    }
    return expanded;
}

inline std::vector<SuiteCase> plan_spread_test_suite(SpreadTestSuite selected, std::stop_token stop = {}) {
    const auto spreads = fast_spread_presets();
    std::vector<SuiteCase> cases;
    for (const auto suite : spread_test_suites) {
        if (!includes_spread_test_suite(selected, suite)) continue;
        const bool sub9 = is_sub9_spread_test_suite(suite);
        const bool eme = is_eme_spread_test_suite(suite);
        const bool acoustic = suite == SpreadTestSuite::acoustic;
        for (const auto& spread : spreads) {
            if (sub9 && spread.id != "none" && spread.id != "sub9-best" && spread.id != "sub9-moderate") continue;
            if (eme && spread.id != eme_suite_spread) continue;
            if (acoustic && spread.id != "none" && spread.id != "acoustic-worst") continue;
            auto test = plan_suite_case(suite, spread.id, spread.name, stop);
            if (!test) return {};
            auto& plan = test->plan;
            if (plan.fits && plan.requires_automatic_tuning && suite != SpreadTestSuite::eme_cb_lead_in) {
                plan.fits = false;
                plan.limit = "This suite cannot replay automatic receiver tuning with its scheduled RF restarts.";
                test->observer.reset();
            }
            cases.push_back(std::move(*test));
        }
    }
    return cases;
}

inline std::vector<SuiteCase> plan_false_admission_suite(SpreadTestSuite selected, std::stop_token stop = {}) {
    std::vector<SuiteCase> cases;
    for (const auto suite : spread_test_suites) {
        if (!includes_spread_test_suite(selected, suite)) continue;
        auto test = plan_suite_case(suite, "none", "Background noise", stop, AdmissionTest::background);
        if (!test) return {};
        cases.push_back(*test);
        test->label = "Wrong-key transmission";
        test->admission_test = AdmissionTest::wrong_key;
        cases.push_back(std::move(*test));
    }
    return cases;
}

} // namespace datapump::gui::matrix_ui
