#pragma once

#include "datapump/crypto.hpp"
#include "datapump/matrix/receiver.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string_view>

namespace datapump::matrix::test {

inline std::optional<Compute> timing_compute(int argc, char** argv) {
    if (argc != 2) return {};
    const std::string_view option(argv[1]);
    if (option == "--timing") return Compute::cpu;
    if (option == "--timing-auto") return Compute::automatic;
    if (option == "--timing-gpu") return Compute::gpu;
    return {};
}

inline const char* compute_label(Compute compute) {
    return compute == Compute::cpu ? "cpu" : compute == Compute::gpu ? "gpu" : "auto";
}

// Optional complete-receiver timing, never a CPU-specific CI threshold.
// Use short continuous pushes and let both blind searches fill before
// measuring. A timing result without corresponding progress is invalid.
inline void measure_blind(const Profile& p, Search s, Compute compute, unsigned periods = 2) {
    using namespace std::chrono_literals;
    s.compute = compute;
    s.keep_detector = s.keep_tone_scope = true;
    const auto check = [](bool ok, const char* why) {
        if (!ok) throw std::runtime_error(why);
    };
    const auto key = Crypto::amateur();
    Receiver rx(p, key, s);
    rx.set_capture_utc(UtcTime{1798078283776ms});
    std::mt19937 rng(471103);
    std::normal_distribution<float> noise(0, .70710678f);
    const auto feed = [&](std::size_t samples, unsigned window) {
        const auto before = rx.processing();
        std::array<Sample, 4096> buffer;
        double elapsed = 0.;
        for (std::size_t sent = 0; sent < samples; sent += buffer.size()) {
            auto chunk = std::span(buffer).first(std::min(samples - sent, buffer.size()));
            for (auto& sample : chunk) sample = {noise(rng), noise(rng)};
            const auto start = std::chrono::steady_clock::now();
            const auto receipts = rx.push(chunk);
            elapsed += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            check(receipts.empty(), "Blind timing check received unexpected DATA or closure");
        }
        const auto after = rx.processing();
        const auto scored = after.scored_through - before.scored_through;
        const auto cpu = after.cpu.units - before.cpu.units;
        const auto gpu = after.gpu.units - before.gpu.units;
        const auto& prev = before.scoring_contention;
        const auto& now = after.scoring_contention;
        if (after.acquisition_exhausted || after.input_gaps || after.received - before.received != samples ||
            (window && scored != samples) || !(cpu || gpu))
            std::cerr << "Blind progress interval=" << window << " in=" << after.received
                      << " scored=" << after.scored_through << " advanced=" << scored << " cpu=" << cpu
                      << " gpu=" << gpu << " gaps=" << after.input_gaps << " exhausted=" << after.acquisition_exhausted
                      << std::endl;
        check(!after.acquisition_exhausted && !after.input_gaps && after.received - before.received == samples &&
              (!window || scored == samples) && (cpu || gpu),
              "Blind timing did not exercise complete continuous scoring");
        check(compute != Compute::cpu || (cpu && !after.gpu_assignments()), "CPU timing used a device");
        check(compute != Compute::gpu || (gpu && !after.device.empty()),
              "Required GPU scoring did not execute");
        check(!after.scoring_audit_failures, "Device scoring failed a host comparison");
        std::cout << "copies=" << p.copies << " positions=" << p.position_count()
                  << " looks=" << p.mfsk_looks << " radius_hz=" << s.carrier_radius_hz
                  << " max_width=" << p.mfsk_interleave_depth() << " layouts=" << p.mfsk_layout_count()
                  << " layout_clock_trials=" << p.mfsk_search_count(s.clock_trial_ppm)
                  << " workers=" << after.workers << " windows=" << s.mfsk_windows()
                  << " interval=" << window << " samples=" << samples << " scored=" << scored
                  << " compute=" << compute_label(compute)
                  << " cpu_units=" << cpu << " gpu_units=" << gpu
                  << " cpu_s=" << after.cpu.total_seconds - before.cpu.total_seconds
                  << " gpu_s=" << after.gpu.total_seconds - before.gpu.total_seconds
                  << " audits=" << after.scoring_audits - before.scoring_audits
                  << " audit_failures=" << after.scoring_audit_failures - before.scoring_audit_failures
                  << " rounds=" << now.rounds - prev.rounds
                  << " busy_sessions=" << now.gpu_busy_sessions - prev.gpu_busy_sessions
                  << " throttled=" << now.quota_throttled_rounds - prev.quota_throttled_rounds
                  << " host_pause_s=" << now.host_pause_seconds - prev.host_pause_seconds
                  << " overlap_rounds=" << after.scoring_overlap.assignments - before.scoring_overlap.assignments
                  << " overlap_s=" << after.scoring_overlap.total_seconds - before.scoring_overlap.total_seconds
                  << " projection_s=" << after.projection.total_seconds - before.projection.total_seconds
                  << " vulkan_fft_rows=" << after.projection_vulkan.units - before.projection_vulkan.units
                  << " projection_bytes=" << after.projection_input_bytes - before.projection_input_bytes +
                                               after.projection_output_bytes - before.projection_output_bytes
                  << " gpu_map_bytes=" << after.gpu_map_bytes_total - before.gpu_map_bytes_total
                  << " last_row_bytes=" << after.row_bytes << " last_result_bytes=" << after.result_bytes
                  << " device=" << std::quoted(after.device) << " status=" << std::quoted(after.device_status)
                  << " push_s=" << elapsed
                  << " seconds_per_input_second=" << elapsed * p.iq_rate_hz() / samples << std::endl;
        return elapsed;
    };
    // Score groups advance by one whole tone. A partial group at an
    // interval boundary must not look like (or conceal) receiver debt.
    const auto tone = p.tone_samples();
    const auto interval = ((8192 + tone - 1) / tone) * tone;
    const auto slip = std::size_t(std::ceil(p.mfsk_history_span() * s.clock_trial_ppm /
                                           (1.e6 - s.clock_trial_ppm)));
    feed(p.mfsk_history_span() + std::max(interval, slip + 3 * tone), 0);
    const double period = double(interval) / p.iq_rate_hz();
    double total = 0., backlog = 0., peak = 0.;
    for (unsigned i = 1; i <= periods; ++i) {
        const double elapsed = feed(interval, i);
        total += elapsed;
        backlog = std::max(0., backlog + elapsed - period);
        peak = std::max(peak, backlog);
    }
    std::cout << "steady_intervals=" << periods << " push_s_per_s=" << total / (periods * period)
              << " peak_debt_s=" << peak << " end_debt_s=" << backlog << std::endl;
}

} // namespace datapump::matrix::test
