// Theoretical comparison only. See hf-tone-duration.md for assumptions and build.
// Use the native planning and observer equations without admitting any new profiles.
#include "matrix/link_plan.cpp"
#include "matrix/data_observer.cpp"

#include <iostream>

using namespace datapump::matrix;

namespace {

// Allow a partial final set of power looks in this nonhopping HF model.
// Choose a single endpoint from the model before observing any samples.
// Charge every possible position for each new tone, even a partial one.
double prefix_seconds(const LinkPlan& plan) {
    const auto& p = plan.profile;
    const Observer observer{std::pow(10., plan.cn0_db_hz / 10.), plan.doppler_hz,
                            .001 * plan.delay_ms, true};
    const double flat = 1. / p.fsk_rate_hz() - observer.delay;
    const auto looks = static_cast<unsigned>(std::ceil(2. * observer.doppler * flat));
    const double step = flat / looks;
    const auto captured = covariance_average(std::numbers::pi * observer.doppler * step / std::numbers::sqrt2);
    const auto band = p.position_count() * p.tone_spacing_hz();
    const auto wide = observer.delay + radiometer_time(observer, band, 0.);
    for (unsigned n = 1; n * step < wide; ++n) {
        const auto tones = 1 + (n - 1) / looks;
        const double elapsed = n * step + tones * observer.delay;
        if (elapsed >= wide) break;
        const double log_trials = tones * std::log(double(p.position_count()));
        if (observer.sufficient(n * step, n, log_trials, captured)) return elapsed;
    }
    return wide;
}

} // namespace

int main() {
    const LinkInputs hf{.transmit_dbm = 10. * std::log10(2.), .path_loss_db = 140.,
        .noise_dbm_hz = -146., .reserve_db = 3., .shift_hz = 30e6, .baseband_oscillator = "crystal",
        .shift_oscillator = "ic-7100", .spread = "hf-worst"};
    // Keep the original single-visit reference before Auto partitions it.
    const auto base = plan_link_impl(hf, Profile{.address_mode = AddressMode::utc}, {}, {});
    const auto& p = base.profile;
    if (!base.fits || p.position_pool != PositionPool::hf_full_rolling || p.copies != 1 ||
        p.cells_per_tone != 1600 || p.waveform != Waveform::mid_15_62 || p.fhss.enabled() ||
        base.simulation_channel != Channel::diffuse || !base.search.carrier_slew_hz_per_second)
        throw std::runtime_error("HF reference configuration changed");

    const auto& osc = base.declared_oscillators;
    const auto channel = spread(hf.spread);
    const auto search = wide_offset_search(p, channel, base.carrier_error_hz, base.declared_clock_error_ppm,
                                          hf, osc.carrier_slew_hz_per_second);
    const WideOffsetPowerResponse response(p.iq_rate_hz(), channel.doppler_hz, osc.phase_rad_sqrt_s);
    std::cout << std::fixed << std::setprecision(5)
              << "tones seconds_per_tone word_seconds margin_dB work_index observer_s prefix_s\n";
    for (const unsigned visits : {1, 2, 5, 10, 25, 50}) {
        auto trial = base;
        auto& a = trial.profile;
        a.copies = visits;
        a.cells_per_tone = p.cells_per_tone / visits;
        if (a.block_samples() != p.block_samples() || a.tone_samples() % a.acquisition_step_samples() ||
            a.acquisition_step_samples() != p.acquisition_step_samples())
            throw std::runtime_error("Unequal word duration or incompatible timing grid");

        // Retain the original clock, carrier envelope and restart work
        // assumption, including for visits outside the current catalogue.
        const auto shape = detail::bounded_slew_trajectory(a, search, a.iq_rate_hz() / detail::projection_bins);
        const auto work = trajectory_work(a, search, shape);
        const auto quote = quote_deep_wide_offset(a, channel, search, shape, work, response);
        const auto observer = estimate_data_observer(trial);
        if (!quote || !observer) throw std::runtime_error("Model no longer covers the comparison");
        const auto margin = base.block_en0_db - quote->required_en0_db;
        if (visits == 1 && std::abs(margin - base.margin_db) > 1.e-6)
            throw std::runtime_error("Model and production reference differ");
        std::cout << a.tone_count() << ' ' << 1. / a.fsk_rate_hz() << ' ' << a.mean_word_seconds()
                  << ' ' << margin << ' ' << estimate_receive_work(a, base.search, work).relative
                  << ' ' << observer->seconds_from_emission << ' ' << prefix_seconds(trial) << '\n';
    }

    // Control: halve the duration without adding visits, using a legal hold.
    auto half = p;
    half.cells_per_tone /= 2;
    half.validate();
    const auto shape = detail::wide_offset_trajectory(half, search).value();
    const auto quote = quote_deep_wide_offset(half, channel, search, shape,
                                             trajectory_work(half, search, shape), response).value();
    std::cout << "Half-time control margin_dB "
              << base.cn0_db_hz + 10. * std::log10(half.mean_word_seconds()) - quote.required_en0_db << '\n';
}
