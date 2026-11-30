#include "fast/coherent_quiet.hpp"
#include "fast_coherent_quiet_cost_fixture.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstddef>
#include <ctime>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace datapump::fast::detail;
using namespace datapump::fast::test;
using C = std::complex<double>;
using Presence = CoherentQuietPresence;
unsigned assertions = 0;
void require(bool condition, const char* message) {
    ++assertions;
    if (!condition) throw std::runtime_error(message);
}
void not_absent(const CoherentQuietEvidence& result, const char* message) {
    require(result.presence != Presence::absent, message);
}

void require_identity_projection_reuse(const CoherentQuietEvidence& result) {
    require(result.filter_macs == 0,
        "Raw-equivalent identity projection performed unnecessary filter MACs");
    require(result.identity_projection_reuses == result.prepared_geometries * coherent_quiet_words,
        "Identity projections were not reused for every prepared public word");
    require(result.interpolation_samples == result.prepared_geometries *
        coherent_quiet_words * coherent_quiet_word_symbols,
        "Identity projection repeated or omitted public-sample interpolation");
}

const char* presence_name(Presence value) {
    switch (value) {
    case Presence::pending: return "pending";
    case Presence::present: return "present";
    case Presence::absent: return "absent";
    case Presence::unscored: return "unscored";
    }
    return "invalid";
}

void nonzero_high_rate_cost_probe() {
    // Predeclared single-case diagnostic: seed431, 1024 cells, depth24.
    // This exercises the actual helper without native waveform generation or
    // matched filtering. Independent complex Gaussian filtered-ring values
    // are a synthetic component control, not native matched-filtered noise.
    // Exhaustion/nonabsence is a recorded outcome, never a liveness pass.
    const auto f = datapump::fast::appraisal::make_fast_coherent_quiet_cost_fixture();
    datapump::fast::appraisal::print_fast_coherent_quiet_cost_input(std::cout, f);
    const auto result = coherent_quiet_family(f.history(), f.words, f.reference, f.cell, f.limits);
    std::cout << "Fast coherent quiet cost result: presence=" << presence_name(result.presence)
        << " certified_absence=" << (result.presence == Presence::absent)
        << " liveness_qualified=0 fully_observed=" << result.fully_observed
        << " exact_zero=" << result.exact_zero
        << " evaluated_cells=" << result.evaluated_cells
        << " prepared_geometries=" << result.prepared_geometries
        << " interpolation_samples=" << result.interpolation_samples
        << " filter_macs=" << result.filter_macs
        << " carrier_tables=" << result.carrier_tables
        << " identity_projection_reuses=" << result.identity_projection_reuses
        << " workspace_bytes=" << result.workspace_bytes
        << " negative_leaf_cells=" << result.negative_leaf_cells
        << " negative_parameter_fraction=" << result.negative_parameter_fraction
        << " negative_parameter_fraction_kind=normalized_T_P_CFO_volume"
        << " largest_negative_leaf_mean_upper=" << result.largest_negative_leaf_mean_upper
        << " smallest_negative_center_width=" << result.smallest_negative_center_width
        << " largest_negative_center_width=" << result.largest_negative_center_width
        << " maximum_sampled_mean=" << result.maximum_sampled_mean
        << " maximum_mean_upper=" << result.maximum_mean_upper
        << " maximum_fragment_upper=" << result.maximum_fragment_upper
        << " reason=\"" << result.reason << "\"\n";
    require(result.fully_observed && !result.exact_zero && result.evaluated_cells > 0,
        "Cost probe did not score its complete nonzero history");
    require(result.evaluated_cells <= f.limits.maximum_cells,
        "Cost probe exceeded its predeclared numerical-cell budget");
    require(result.prepared_geometries > 0 && result.prepared_geometries <= result.evaluated_cells &&
        result.interpolation_samples > 0 &&
        result.carrier_tables == result.evaluated_cells,
        "Cost probe numerical-work accounting is inconsistent");
    require_identity_projection_reuse(result);
    std::cout << "Fast coherent quiet cost probe completed; absence/liveness outcome is diagnostic only\n";
}

void ambiguous_work_probe() {
    // Three fixed actual-helper controls. This measures the existing common-cell
    // traversal, not a modem waveform, GUI service or communication trial.
    auto fringe=off_center_signal();
    Fixture plateau;plateau.cell.center_high=7.;
    for(std::size_t w=0;w<plateau.words.size();++w)
        for(std::size_t k=0;k<plateau.words[w].count;++k)
            for(int phase=-4;phase<=12;++phase)
                plateau.put(plateau.tick(w,k,phase),C(std::sqrt(2./3.)+alternating(k)));
    // Predeclared near-threshold continuation: same plateau coordinates and
    // a+alternating(k) input formula, with q=a*a/(a*a+1). This remains below
    // the strong .64 label; bounded unscored is a valid V1 outcome here.
    constexpr double near_threshold_q=.64-1024*std::numeric_limits<double>::epsilon();
    static_assert(near_threshold_q>.30&&near_threshold_q<.64);
    Fixture near_threshold;near_threshold.cell.center_high=7.;
    for(std::size_t w=0;w<near_threshold.words.size();++w)
        for(std::size_t k=0;k<near_threshold.words[w].count;++k)
            for(int phase=-4;phase<=12;++phase)
                near_threshold.put(near_threshold.tick(w,k,phase),
                    C(std::sqrt(near_threshold_q/(1.-near_threshold_q))+alternating(k)));
    for(const auto& [label,fixture]:std::array<std::pair<const char*,const Fixture*>,3>{{
            {"existing_positive_fringe",&fringe},{"moderate_plateau",&plateau},
            {"below_strong_threshold_plateau",&near_threshold}}}) {
        datapump::fast::appraisal::FastCoherentQuietCostFixture observations;
        observations.ring=fixture->ring;
        const auto ring_hash=datapump::fast::appraisal::fast_coherent_quiet_cost_hashes(observations).ring_sha256;
        const auto start=std::chrono::steady_clock::now();const auto cpu=std::clock();
        const auto result=fixture->score();
        const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        const auto process=double(std::clock()-cpu)/CLOCKS_PER_SEC;
        std::cout<<std::setprecision(17)<<"coherent_ambiguous_work label="<<label<<" component_only=1 modulation_trial=0"
            <<" ring_sha256="<<ring_hash<<" reference="<<fixture->reference<<" past_last="<<fixture->past_last
            <<" word_count=8 actual_symbols_per_word=16 first_word_offset=-128 word_stride=32 identity_filter=1"
            <<" center_low="<<fixture->cell.center_low<<" center_high="<<fixture->cell.center_high
            <<" period_low="<<fixture->cell.period_low<<" period_high="<<fixture->cell.period_high<<" CFO=0"
            <<" presence="<<presence_name(result.presence)<<" evaluated_cells="<<result.evaluated_cells
            <<" maximum_cells="<<CoherentQuietLimits{}.maximum_cells
            <<" maximum_depth="<<CoherentQuietLimits{}.maximum_depth
            <<" sampled_mean="<<result.maximum_sampled_mean<<" upper_mean="<<result.maximum_mean_upper
            <<" compatible_hull="<<result.has_compatible_cell_hull
            <<" required_first="<<result.required_first_tick<<" required_past_last="<<result.required_past_last_tick
            <<" hull_center_low="<<result.compatible_cell_hull.center_low
            <<" hull_center_high="<<result.compatible_cell_hull.center_high
            <<" hull_period_low="<<result.compatible_cell_hull.period_low
            <<" hull_period_high="<<result.compatible_cell_hull.period_high
            <<" hull_frequency_low="<<result.compatible_cell_hull.frequency_low
            <<" hull_frequency_high="<<result.compatible_cell_hull.frequency_high
            <<" fully_observed="<<result.fully_observed<<" exact_zero="<<result.exact_zero
            <<" prepared_geometries="<<result.prepared_geometries
            <<" interpolation_samples="<<result.interpolation_samples<<" filter_macs="<<result.filter_macs
            <<" carrier_tables="<<result.carrier_tables
            <<" identity_projection_reuses="<<result.identity_projection_reuses
            <<" negative_leaf_cells="<<result.negative_leaf_cells
            <<" negative_parameter_fraction="<<result.negative_parameter_fraction
            <<" workspace_bytes="<<result.workspace_bytes
            <<" elapsed_seconds="<<elapsed<<" process_cpu_seconds="<<process
            <<" reason=\""<<result.reason<<'"';
        if(fixture==&near_threshold)
            std::cout<<" predeclared_q="<<near_threshold_q<<" strong_threshold=0.64"
                <<" threshold_distance_epsilon_units=1024"
                <<" sampled_to_strong_gap="<<(.64-result.maximum_sampled_mean)
                <<" sampled_below_strong_with_upper_straddling="
                <<(result.maximum_sampled_mean<.64&&result.maximum_mean_upper>=.64)
                <<" strong_label_equivalence_required=0";
        std::cout<<'\n';
        not_absent(result,"Observed compatible public evidence became absence");
        require(result.evaluated_cells<=CoherentQuietLimits{}.maximum_cells,"Ambiguous work exceeded its unchanged bound");
    }
}
}

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--cost-probe")
            nonzero_high_rate_cost_probe();
        else if (argc == 2 && std::string_view(argv[1]) == "--ambiguous-work")
            ambiguous_work_probe();
        else {
            std::cerr << "Usage: fast_coherent_quiet_contract --cost-probe|--ambiguous-work\n";
            return 2;
        }
    } catch (const std::exception& error) {
        std::cerr << "Fast coherent quiet appraisal failed after " << assertions
                  << " assertions: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
