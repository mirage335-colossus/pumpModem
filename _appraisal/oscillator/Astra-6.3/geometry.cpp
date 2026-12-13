#include "matrix/carrier_trajectory.hpp"

#include <array>
#include <iomanip>
#include <iostream>

using namespace datapump::matrix;
using namespace datapump::matrix::detail;

namespace {
Search search_at(double rate) {
    Search search{};
    search.carrier_radius_hz = 1200.f;
    search.clock_tolerance_ppm = 100.f;
    search.long_carrier_wander_hz = 1200.f;
    search.carrier_slew_hz_per_second = static_cast<float>(rate);
    return search;
}
}

int main() {
    constexpr std::array holds{96u, 192u, 416u};
    constexpr std::array rates{0.0, 0.03, 0.08, 0.18, 0.4, 0.8, 1.6, 4.0};
    std::cout << "profile,cells,rate_hz_s,duration_s,bin_hz,sections,slope_steps,curvature_steps,residual_hz,work_paths,work_centers,work_rows,bank_paths,bank_centers,bank_rows,admitted\n";
    for (const auto cells : holds) {
        const Profile profile{.copies = 1, .cells_per_tone = cells,
            .nominal_shift_hz = wide_offset_nominal_shift_hz,
            .position_pool = PositionPool::hf_wide_offset,
            .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_31};
        for (const auto rate : rates) {
            const auto search = search_at(rate);
            const auto trajectory = wide_offset_trajectory(profile, search);
            if (!trajectory) {
                std::cout << "mid_15_31," << cells << ',' << rate << ','
                          << std::setprecision(9)
                          << double(profile.block_samples()) / profile.iq_rate() << ','
                          << double(profile.iq_rate()) / projection_bins << ",,,,,,,,,,,0\n";
                continue;
            }
            const auto work = wide_offset_polynomial_work(profile, search, *trajectory);
            const auto bank = wide_offset_carrier_trajectories(profile, search);
            std::size_t materialized_centers = 0;
            for (const auto& path : bank.paths)
                materialized_centers += static_cast<std::size_t>(path.last_shift - path.first_shift + 1);
            std::cout << "mid_15_31," << cells << ',' << rate << ',' << std::setprecision(9)
                      << double(profile.block_samples()) / profile.iq_rate() << ',' << trajectory->bin_hz << ','
                      << trajectory->sections_per_tone << ',' << trajectory->slope_steps << ','
                      << trajectory->curvature_steps << ',' << trajectory->residual_hz << ','
                      << work.paths << ',' << work.centers << ',' << work.rows << ','
                      << bank.paths.size() << ',' << materialized_centers << ','
                      << bank.rows() << ",1\n";
            if (work.paths != bank.paths.size() || work.centers != materialized_centers ||
                 work.rows != bank.rows()) return 4;
        }
    }

    // Check that the native implementation admits a stationary point, has
    // more slope hypotheses with motion, and rejects a rate
    // whose required section aperture exceeds its declared response extent.
    const Profile profile{.copies = 1, .cells_per_tone = 96,
        .nominal_shift_hz = wide_offset_nominal_shift_hz,
        .position_pool = PositionPool::hf_wide_offset,
        .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_31};
    auto search = search_at(0.);
    const auto stationary = wide_offset_trajectory(profile, search);
    if (!stationary || stationary->slope_steps != 0 || stationary->curvature_step_hz != 0. ||
        wide_offset_polynomial_work(profile, search, *stationary).paths != 1) return 1;
    search.carrier_slew_hz_per_second = 0.18f;
    const auto moving = wide_offset_trajectory(profile, search);
    if (!moving || !moving->rate_bounded || moving->slope_steps <= stationary->slope_steps) return 2;
    search.carrier_slew_hz_per_second = 4.f;
    if (wide_offset_trajectory(profile, search)) return 3;
    std::cerr << "Assertions passed: stationary work=1 path; moving rate-only geometry grows slope bank; 4 Hz/s rejected.\n";
}
