// One-pass paired wanted-signal runs with independently keyed co-channel FSK.
// This is a development measurement, not a statistical delivery estimate.
#include "gui/matrix/test_suite.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>

namespace {
using namespace datapump;
using namespace datapump::gui::matrix_ui;
using namespace datapump::matrix;

struct Scenario {
    std::string_view name;
    SpreadTestSuite suite;
    std::string_view spread;
    double loss_db;
    double reserve_db;
    bool console_acoustic = false;
};

constexpr std::array scenarios{
    Scenario{"Acoustic fast", SpreadTestSuite::acoustic, "none", 4.21, 3.},
    Scenario{"HF IC-7100", SpreadTestSuite::hf, "hf-midlatitude-moderate", 150., 3.},
    Scenario{"EME GPSDO OCXO", SpreadTestSuite::eme_ocxo, "eme-focused", 186., 3.},
    Scenario{"Acoustic sensitivity", SpreadTestSuite::acoustic, "none", 4.21, 96.},
    Scenario{"Acoustic echoes", SpreadTestSuite::acoustic, "acoustic-worst", 4.21, 96.},
    Scenario{"Acoustic nearby", SpreadTestSuite::acoustic, "none", 4.21, 60., true},
};
constexpr std::array levels{std::optional<double>{}, std::optional{-20.}, std::optional{-10.},
    std::optional{-3.}, std::optional{3.}, std::optional{10.}, std::optional{20.}};
constexpr std::array margins{.5, 3., 10.};

void run(unsigned workers, std::string_view selected) {
    std::cout << std::setprecision(4) << std::boolalpha;
    const UtcTime start{std::chrono::seconds{1800000000}};
    for (std::size_t si = 0; si < scenarios.size(); ++si) {
        const auto& scenario = scenarios[si];
        if (!selected.empty() && scenario.name != selected) continue;
        auto inputs = spread_test_suite_link_inputs(scenario.suite, scenario.spread, scenario.loss_db);
        // Keep each preset's planned geometry while testing received margins
        // around its operating threshold.
        inputs.reserve_db = scenario.reserve_db;
        if (scenario.console_acoustic) inputs.oscillator_environment = OscillatorEnvironment::automatic;
        auto plan = plan_link(inputs, Profile{.address_mode = AddressMode::utc});
        if (!plan.fits) throw std::runtime_error("Overlap comparison link plan does not fit");
        const auto base_margin = plan.margin_db;
        const auto targets = scenario.console_acoustic ? std::span(&base_margin, 1) :
            std::span<const double>(margins);
        // Keep the path and the outage matched across *all* levels.
        const auto seed = 0x4f5645524c415000ULL ^ (si * 0x9e3779b97f4a7c15ULL);
        const auto outages = suite_data_outages(plan, 1, seed, base_margin - targets.front());
        std::cout << "\n" << scenario.name << " spread=" << scenario.spread
                  << " rate_hz=" << plan.profile.fsk_rate_hz()
                  << " spacing_hz=" << plan.profile.tone_spacing_hz()
                  << " tone_s=" << double(plan.profile.tone_samples()) / plan.profile.iq_rate_hz()
                  << " base_loss_db=" << scenario.loss_db
                  << " plan_reserve_db=" << scenario.reserve_db
                  << " base_margin_db=" << base_margin << " outage_start_tone=" << outages.front().first_tone
                  << " muted_tones=" << outages.front().tone_count << " tones=" << plan.profile.tone_count()
                  << " word_s=" << plan.word_seconds << '\n';

        for (const auto margin : targets) {
            const auto extra_attenuation = base_margin - margin;
            auto test = SuiteCase{.spread_id = scenario.spread, .label = "Wanted DATA",
                .path_loss_db = scenario.loss_db + extra_attenuation, .plan = plan,
                .suite = scenario.suite, .attenuation_db = extra_attenuation};
            if (test.replay_block_en0_db() != plan.block_en0_db - extra_attenuation)
                throw std::runtime_error("Requested margin exceeds the simulator's energy range");
            for (const auto interference : levels) {
                test.overlap_db = interference;
                const auto begin = std::chrono::steady_clock::now();
                const auto result = simulate_suite_case(test, Compute::cpu, seed, start,
                    [](double, const Processing&) {}, {}, workers, 0, true, outages);
                const auto wall = std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - begin).count();
                std::cout << "  modeled_margin_db=" << margin
                          << " effective_loss_db=" << test.path_loss_db
                          << " attenuation_db=" << extra_attenuation
                          << " overlap_db=";
                if (interference) std::cout << *interference;
                else std::cout << "none";
                std::cout << " seed=" << seed
                          << " pass=" << result.passed
                          << " result=\"" << result.detail << '\"'
                          << " received_score=" << (result.data ? result.data->score : -1.)
                          << " received_cutoff=" << (result.data ? result.data->cutoff : -1.)
                          << " rx_service_s="
                          << (result.receive_service ? result.receive_service->service_seconds : -1.)
                          << " wall_s=" << wall << '\n';
            }
        }
    }
}
} // namespace

int main(int argc, char** argv) {
    unsigned workers = 2;
    std::string_view selected;
    if ((argc == 3 || argc == 4) && std::string_view(argv[1]) == "--workers") {
        const std::string_view arg(argv[2]);
        const auto parsed = std::from_chars(arg.data(), arg.data() + arg.size(), workers);
        if (parsed.ec != std::errc{} || parsed.ptr != arg.data() + arg.size() || !workers || workers > 32)
            return 2;
        if (argc == 4) {
            selected = argv[3];
            if (std::ranges::find(scenarios, selected, &Scenario::name) == scenarios.end()) return 2;
        }
    } else if (argc != 1) return 2;
    try {
        run(workers, selected);
    } catch (const std::exception& error) {
        std::cerr << "overlap measurement failed: " << error.what() << '\n';
        return 1;
    }
}
