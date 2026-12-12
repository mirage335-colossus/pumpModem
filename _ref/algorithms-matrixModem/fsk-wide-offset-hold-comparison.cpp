// Include a scratch copy of the native planner. See fsk-long-duration.md.
#include "link_plan_comparison.cpp"

#include <iomanip>
#include <iostream>
#include <span>
#include <string_view>

namespace {
void print_motion_coverage(const datapump::matrix::Profile& profile, const datapump::matrix::Search& search,
                           const datapump::matrix::detail::WideOffsetTrajectory& geometry) {
    using namespace datapump::matrix;
    const auto bank = detail::wide_offset_carrier_trajectories(profile, search);
    const auto bounds = detail::wide_offset_trajectory_section_bounds_hz(profile, geometry);
    for (const double hours : {24., 30.}) {
        std::vector<double> actual;
        for (unsigned tone = 0; tone < profile.tone_count(); ++tone) {
            for (unsigned part = 0; part < bank.sections_per_tone; ++part) {
                const auto midpoint = profile.tone_offset(tone) +
                    .5 * cell_samples * (bank.cell_edges[part] + bank.cell_edges[part + 1]);
                const auto time = (midpoint - .5 * profile.block_samples()) / profile.iq_rate();
                const auto angle = 2. * std::numbers::pi * time / (hours * 3600.);
                actual.push_back(detail::declared_wander_fraction * search.carrier_radius_hz * std::sin(angle + .4));
            }
        }
        const auto covered = [&](double scale) {
            for (const auto& path : bank.paths) {
                int first = path.first_shift;
                int last = path.last_shift;
                for (std::size_t row = 0; row < actual.size() && first <= last; ++row) {
                    const auto radius = scale * bounds[row].residual_hz;
                    first = std::max(first, int(std::ceil((actual[row] - radius) / geometry.bin_hz - path.offsets[row])));
                    last = std::min(last, int(std::floor((actual[row] + radius) / geometry.bin_hz - path.offsets[row])));
                }
                if (first <= last) return true;
            }
            return false;
        };
        double lower = 0., upper = 100.;
        for (unsigned step = 0; step < 35; ++step) {
            const auto midpoint = .5 * (lower + upper);
            if (covered(midpoint)) upper = midpoint;
            else lower = midpoint;
        }
        std::cout << "period_hours=" << hours << " best_residual_bound_multiple=" << upper << '\n';
    }
}
}

int main(int argc, char** argv) {
    using namespace datapump::matrix;
    const bool days10 = argc == 2 && std::string_view(argv[1]) == "--days10";
    const bool daily = days10 || (argc == 2 && std::string_view(argv[1]) == "--daily");
    if (argc != 1 && !daily) return 3;
    constexpr std::array quadratic_holds{6400u, 7680u, 7936u, 8192u, 8448u, 8960u, 12800u};
    constexpr std::array daily_holds{10240u, 12800u, 16384u, 43008u, 78336u, 102400u, 204800u, 409600u};
    const auto holds = daily ? std::span<const unsigned>(daily_holds) : std::span<const unsigned>(quadratic_holds);
    const auto channel = datapump::tuning::parse_fast_spread_preset("hf-midlatitude-moderate");
    const LinkInputs inputs{.path_loss_db = 190., .shift_hz = 30.e6,
        .baseband_oscillator = "crystal", .shift_oscillator = "cb-ssb"};
    const auto base = plan_link(inputs, {.address_mode = AddressMode::utc});
    const WideOffsetPowerResponse power(channel.doppler_hz, base.declared_oscillators.phase_rad_sqrt_s);
    auto profile = base.profile;
    profile.copies = 1;
    profile.waveform = Waveform::mid_15;
    const auto clock_ppm = base.declared_clock_error_ppm;
    const auto carrier_error = 1.e-6 * (base.declared_oscillators.rf_bound_ppm * inputs.shift_hz +
        clock_ppm * maximum_audio_frequency(profile));
    std::cout << std::fixed << std::setprecision(3);
    for (const auto cells : holds) {
        if (cells == 409600 && !days10) continue;
        profile.cells_per_tone = cells;
        const auto search = wide_offset_search(profile, channel, carrier_error, clock_ppm, 0.);
        const auto geometry = detail::wide_offset_trajectory(profile, search);
        if (!geometry) return 1;
        const auto quote = quote_deep_wide_offset(profile, channel, search, *geometry,
            trajectory_work(profile, search), power, daily);
        if (!quote) return 2;
        const auto duration = double(profile.block_samples()) / profile.iq_rate();
        const auto maximum_loss = inputs.transmit_dbm - inputs.noise_dbm_hz + 10. * std::log10(duration) -
            inputs.reserve_db - quote->required_en0_db;
        std::cout << cells << ' ' << maximum_loss << ' ' << quote->work.relative << '\n';
        if (daily && cells == 204800) print_motion_coverage(profile, search, *geometry);
    }
}
