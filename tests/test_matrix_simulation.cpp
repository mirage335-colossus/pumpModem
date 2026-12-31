#include "datapump/background_noise.hpp"
#include "datapump/crypto.hpp"
#include "datapump/helper_carrier.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/preview.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/matrix/workspace.hpp"
#include "datapump/execution_resources.hpp"
#include "datapump/tuning.hpp"
#include "datapump/types.hpp"
#include "channel_random_process.hpp"
#include "matrix/automatic_tuner.hpp"
#include "../src/matrix/carrier_trajectory.hpp"
#include "matrix/coherent_opening.hpp"
#include "matrix/coded_mfsk.hpp"
#include "matrix/statistical.hpp"
#include "../src/matrix/cover.hpp"
#include "../src/matrix/fractional.hpp"
#include "../src/matrix/fhss_loss.hpp"
#include "../src/matrix/message_train.hpp"
#include "matrix/long_power.hpp"
#include "matrix/tone_transition.hpp"
#include "matrix/pilot_front_end.hpp"
#include "matrix/receive_if.hpp"
#include "matrix/restart_scoring.hpp"
#include "matrix/sub9_tail.hpp"
#include "matrix_sub9_interference.hpp"
#include "../src/matrix/strategy_costs.hpp"
#include "../src/matrix/tone_observation.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

void matrix_private_train_bounds() {
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .cells_per_tone = short_wide_offset_hold,
        .position_pool = PositionPool::hf_wide_offset, .address_mode = AddressMode::utc,
        .waveform = Waveform::fast_62, .wide_eme_capture = true};
    const auto rejects = [&](std::span<const std::uint16_t> slots, bool allow_private) {
        try { detail::validate_message_train(profile, slots, 2, allow_private); }
        catch (const datapump::Error&) { return true; }
        return false;
    };
    std::vector<std::uint16_t> data(message_word_limit(), 17);
    require(!rejects(data, false), "Matrix rejected the public episode boundary");
    data.push_back(17);
    require(rejects(data, false) && !rejects(data, true),
            "Matrix did not distinguish public and private episode bounds");
    data.resize(private_word_limit, 17);
    require(!rejects(data, true), "Matrix rejected the private episode boundary");
    data.push_back(17);
    require(rejects(data, true), "Matrix accepted an oversized private episode");
    data.resize(private_word_limit);
    data.insert(data.begin(), {17, quiet_transmit_slot, quiet_transmit_slot});
    require(!rejects(data, true) && rejects(data, false),
            "Matrix rejected a private train or accepted it in public mode");
    data[2] = 17;
    require(rejects(data, true), "Matrix accepted an incomplete quiet interval");
    data[2] = quiet_transmit_slot;
    data.back() = quiet_transmit_slot;
    require(rejects(data, true), "Matrix accepted a train ending in quiet");
    const auto one = simulation_source_workspace_bytes(profile, 1);
    const auto two = simulation_source_workspace_bytes(profile, 2);
    require(two - one == profile.tone_count() * sizeof(std::uint32_t),
            "Matrix did not charge streamed tone storage per word");
}

void matrix_private_simulation_admission() {
    using namespace datapump::matrix;
    const Profile profile{.copies = 1};
    const Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 0,
                        .workers = 1, .workspace_bytes = 1, .compute = Compute::cpu};
    const std::vector<std::uint16_t> data(513, 17);
    const auto fails_with = [&](const datapump::Crypto& key, std::string_view reason) {
        try {
            (void)simulate(profile, key, search, data, Simulation{.carrier_hz = 0}, [](SessionUpdate) {});
        } catch (const std::exception& error) {
            if (std::string_view(error.what()).find(reason) == std::string_view::npos) throw;
            return true;
        }
        return false;
    };
    require(fails_with(datapump::Crypto::amateur(), "bounded DATA words"),
            "Matrix simulation accepted a public long message");
    require(fails_with(datapump::Crypto::temporary(), "DSP workspace"),
            "Matrix private long simulation did not reach bounded workspace admission");
}

void ssb_filter_simulation() {
    using namespace datapump::matrix;
    using detail::ReceiveIf;
    for (const auto setting : {SsbFilter::sharp_2400, SsbFilter::wide_sharp_3000,
                               SsbFilter::soft_2400, SsbFilter::wide_soft_3000}) {
        const bool soft = setting == SsbFilter::soft_2400 || setting == SsbFilter::wide_soft_3000;
        const bool wide = setting == SsbFilter::wide_sharp_3000 || setting == SsbFilter::wide_soft_3000;
        for (const int rate : {3200, 8000, 16000, 32000}) {
            ReceiveIf filter(rate, setting);
            std::vector<Sample> impulse(ReceiveIf::tail_samples(rate) + 1);
            impulse.front() = 1.f;
            filter.process(impulse, {});
            const auto gain = [&](double hz) {
                std::complex<double> sum{};
                for (std::size_t i = 0; i < impulse.size(); ++i)
                    sum += std::complex<double>(impulse[i]) *
                        std::polar(1., -2 * std::numbers::pi * hz * i / rate);
                return std::abs(sum);
            };
            // Farson Table 7, audio offsets relative to 1500 Hz. Soft is
            // rounded inside the IF. Upper and lower edges are distinct.
            const auto check_db = [&](double hz, double sharp_db, double soft_db) {
                const auto offset = !wide ? hz : std::clamp(hz / 1200., -1., 1.) * 300. + hz;
                require(std::abs(20 * std::log10(gain(offset)) - (soft ? soft_db : sharp_db)) < 1.,
                        "Matrix SSB response departed from the measured USB flanks");
            };
            check_db(-1250, -3., -7.7);
            check_db(-1000, 0., -3.1);
            check_db(-750, -.1, -1.2);
            check_db(-500, 0., 0.);
            check_db(500, -.8, -.6);
            check_db(1000, -1.4, -4.7);
            check_db(1200, -2., -7.5);
            check_db(1250, -7., -11.);
            if (!wide || rate > 3200) check_db(1300, -22., -23.);
            const auto bandwidth = filter.high_hz() - filter.low_hz();
            require(bandwidth > (wide ? 2800 : 2200) && bandwidth < (wide ? 3200 : 2600) &&
                    std::abs(gain(filter.low_hz()) - .501) < .03 && std::abs(gain(filter.high_hz()) - .501) < .03,
                    "Matrix filter exposure bounds missed the realized -6 dB bandwidth");
            for (int sign : {-1, 1}) {
                const int shift = wide ? 300 : 0;
                if (rate > 3200)
                    require(std::abs(20 * std::log10(gain(sign * (1750 + shift))) + 60) < 4.,
                            "Matrix SSB outer skirt lost its approximate -60 dB width");
                for (int hz = 1525 + shift; hz <= rate / 2; hz += 25)
                    require(gain(sign * hz) < .01, "Matrix SSB stopband leakage exceeds -40 dB");
            }
            if (rate >= 8000) {
                const auto waveform = rate == 8000 ? Waveform::mid_15 :
                    (rate == 16000 ? Waveform::fast_31 : Waveform::fast_62);
                detail::PilotFrontEnd pilot(Profile{.waveform = waveform}, 2600., setting);
                std::vector<Sample> actual(impulse.size());
                actual.front() = 1.f;
                pilot.process(actual, {});
                require(pilot.working_bytes() <= 64 * 1024 + ReceiveIf::workspace_bytes(rate) &&
                        std::equal(actual.begin(), actual.end(), impulse.begin(),
                                   [](Sample a, Sample b) { return std::abs(a-b) < 1.e-5f; }),
                        "Matrix pilot frontend bypassed or cascaded the selected SSB response");
            }
            std::vector<Sample> whole(1025);
            for (std::size_t i = 0; i < whole.size(); ++i)
                whole[i] = {float(std::cos(.13 * i)), float(std::sin(.31 * i))};
            auto fragmented = whole;
            ReceiveIf(rate, setting).process(whole, {});
            ReceiveIf split(rate, setting);
            for (std::size_t pos = 0; pos < fragmented.size();) {
                const auto n = std::min(1 + pos % 113, fragmented.size() - pos);
                split.process(std::span{fragmented}.subspan(pos, n), {});
                pos += n;
            }
            for (std::size_t i = 0; i < whole.size(); ++i)
                require(std::abs(whole[i] - fragmented[i]) < 5e-6f, "Matrix SSB history changed at a packet boundary");
        }
    }

    const Profile profile{.copies = 1, .waveform = Waveform::mid_15};
    const auto setting = SsbFilter::soft_2400;
    const auto bytes = ReceiveIf::workspace_bytes(profile.iq_rate());
    require(simulation_source_workspace_bytes(profile, 1, {}, false, false, setting) ==
                simulation_source_workspace_bytes(profile, 1) + bytes &&
            simulation_false_admission_source_workspace_bytes(profile, setting) ==
                simulation_false_admission_source_workspace_bytes(profile) + bytes,
            "Matrix SSB workspace missing from a simulation path");
    bool refused = false;
    try {
        (void)simulation_false_admission_source_workspace_bytes(Profile{.waveform = Waveform::sub9}, setting);
    } catch (const std::invalid_argument&) { refused = true; }
    require(refused, "Matrix applied an audio SSB filter to the Sub9 IQ lattice");

    // Compare received IQ to a noise-free reference spanning the FIR tail.
    // The residual must contain only the admitted fraction of the thermal noise.
    const auto key = datapump::Crypto::amateur();
    const Search search{.ordinal_count = 1, .carrier_radius_hz = 0.f, .workers = 1, .compute = Compute::cpu,
        .keep_detector = false, .configured_start = true};
    const Simulation settings{.channel = Channel::flat, .block_en0_db = 100., .carrier_hz = 0.,
        .drift_hz_per_second = 0., .clock_ppm = 0., .arrival_seconds = 0., .delay_ms = 0.,
        .spread_hz = 0., .ssb_filter = setting};
    constexpr std::array<std::uint16_t, 1> payloads{173};
    auto expected = modulate(profile, make_schedule(profile, key, search.first_ordinal), payloads[0]);
    expected.resize(expected.size() + ReceiveIf::tail_samples(profile.iq_rate()));
    ReceiveIf(profile.iq_rate(), setting).process(expected, {});
    std::size_t samples = 0, decoded = 0;
    double error = 0.;
    simulate(profile, key, search, payloads, settings, [&](SessionUpdate update) {
        for (const auto& receipt : update.receipts)
            if (receipt.decision == Decision::data && receipt.payload == payloads[0]) ++decoded;
    }, {}, {}, {}, [&](CaptureRow row) {
        for (std::size_t i = 0; i < row.sample_count && row.first_sample + i < expected.size(); ++i) {
            error += std::norm(row.iq[i] - expected[row.first_sample + i]);
            ++samples;
        }
    });
    const double fraction = error / (expected.size() * profile.block_samples() * 1e-10);
    require(samples == expected.size() && fraction > .17 && fraction < .26 && decoded == 1,
            "Matrix SSB simulation failed to filter both DATA and background noise before reception");

    // A receiver searching a wide IF must not claim that a wrong-key
    // transmission removed by the narrower radio reached its decoder.
    auto wide = plan_link({.transmit_dbm = 30. + 10. * std::log10(1500.), .path_loss_db = 186.,
        .noise_dbm_hz = -178., .shift_hz = 5.8e9, .baseband_oscillator = "crystal",
        .shift_oscillator = "ic-7100", .spread = "none", .wide_eme_capture = true});
    require(wide.fits && wide.profile.wide_eme_capture, "Matrix SSB check needs a wide EME search");
    auto& rx = wide.search;
    rx.compute = Compute::cpu;
    rx.workers = 2;
    rx.acquisition_window_samples.reset();
    rx.acquisition_energy_cutoff = rx.coherent_cutoff = 1.e9f;
    Simulation wrong{.channel = Channel::flat, .seed = 1, .arrival_seconds = 0., .delay_ms = 0., .spread_hz = 0.,
        .scheduled_data_utc = UtcTime{std::chrono::seconds{1'800'000'000}},
        .oscillators = SimulationOscillators{.rf_bound_ppm = 1., .shift_hz = 5.8e9, .wander = false},
        .false_admission = FalseAdmissionSimulation{FalseAdmissionStimulus::wrong_key, wide.word_seconds}};
    for (const auto filter : {SsbFilter::off, SsbFilter::wide_sharp_3000}) {
        wrong.ssb_filter = filter;
        FalseAdmissionReport coverage;
        SimulationOscillatorReport clocks;
        simulate(wide.profile, key, rx, {}, wrong, [&](SessionUpdate update) {
            if (update.false_admission) coverage = *update.false_admission;
            if (update.oscillators) clocks = *update.oscillators;
        });
        require(clocks.minimum_rf_hz > 4000. && clocks.maximum_rf_hz < rx.carrier_radius_hz &&
                coverage.transmitted_words && (coverage.in_band_words > 0) == (filter == SsbFilter::off) &&
                coverage.completed == (filter == SsbFilter::off),
                "Matrix miscounted wrong-key exposure outside the selected SSB filter");
    }
}

void simulation_admits_workspace_before_rendering() {
    using namespace datapump::matrix;
    constexpr std::size_t mib = 1024 * 1024;
    static_assert(workspace_fraction(512 * mib) == 384 * mib);
    static_assert(workspace_fraction(512 * mib, 25) == 128 * mib);
    static_assert(workspace_fraction(std::numeric_limits<std::uint64_t>::max(), 100) ==
                  std::numeric_limits<std::uint64_t>::max());
    const Profile profile{};
    Search search;
    search.workers = 1;
    search.compute = Compute::cpu;
    search.workspace_bytes = mib;
    bool received_update = false, observed_source = false, refused = false;
    try {
        simulate(profile, datapump::Crypto::amateur(), search, std::array<std::uint16_t, 1>{341}, Simulation{},
                 [&](SessionUpdate) { received_update = true; }, {}, [&](CaptureRow) { observed_source = true; });
    } catch (const std::exception& error) {
        refused = std::string_view(error.what()).find("DSP workspace") != std::string_view::npos;
    }
    require(refused && !received_update && !observed_source,
            "Matrix simulation ran before its workspace admission check");
}

void declared_channel_simulation() {
    using namespace datapump::matrix;
    using datapump::tuning::SpreadPreset;
    LinkInputs inputs{.shift_hz = 30e6, .shift_oscillator = "ic-7100"};
    const auto typical = plan_link(inputs);
    Simulation simulation;
    apply_declared_simulation(simulation, typical);
    require(simulation.channel == Channel::diffuse && simulation.delay_ms == 1. && simulation.spread_hz == .5 &&
            simulation.oscillators && simulation.oscillators->clock_bound_ppm == 100. &&
            simulation.oscillators->rf_bound_ppm == 1. && simulation.oscillators->shift_hz == 30e6 &&
            !simulation.oscillators->shared_reference && simulation.oscillators->wander &&
            std::abs(simulation.oscillators->phase_rad_sqrt_s - std::hypot(.5, .05) * std::numbers::pi / 180.) < 1e-12,
            "Matrix did not apply the declared IC-7100, crystal and HF Typical simulation model");

    const auto verify_spread = [&](const SpreadPreset& preset) {
        inputs.spread = preset.id;
        apply_declared_simulation(simulation, plan_link(inputs));
        const auto expected = preset.delay_ms == 0. && preset.doppler_hz == 0. ? Channel::flat : Channel::diffuse;
        require(simulation.channel == expected && simulation.delay_ms == preset.delay_ms &&
                simulation.spread_hz == preset.doppler_hz,
                "Matrix did not preserve a declared spread's channel law and numeric parameters");
    };
    for (const auto& preset : datapump::tuning::spread_presets()) verify_spread(preset);
    verify_spread(datapump::tuning::fast_hf_common_spread);
    verify_spread(datapump::tuning::fast_acoustic_worst_spread);

    const Profile profile{.copies = 1};
    const auto key = datapump::Crypto::amateur();
    const std::array<std::uint16_t, 1> payloads{173};
    Search search{.ordinal_count = 1, .carrier_radius_hz = 1.f, .workers = 2, .compute = Compute::cpu,
                  .keep_detector = false, .acquisition_window_samples = 0};
    simulation.arrival_seconds = 0.;
    simulation.block_en0_db = 100.;
    const auto run_declared = [&] {
        std::optional<SimulationOscillatorReport> report;
        unsigned words_seen = 0, quiet_closures = 0;
        const auto processing = simulate(profile, key, search, payloads, simulation, [&](SessionUpdate update) {
            if (update.oscillators) report = update.oscillators;
            for (const auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data && receipt.payload == payloads.front()) ++words_seen;
                if (receipt.decision == Decision::complete) ++quiet_closures;
            }
        });
        require(report && report->observed_samples == processing.received && words_seen == 1 && quiet_closures == 1,
                "Matrix declared simulation lost DATA, physical quiet or final oscillator coverage");
        return *report;
    };
    inputs.spread = "none";
    inputs.baseband_oscillator = "gpsdo-ocxo";
    inputs.shift_oscillator = "baseband-clock";
    inputs.oscillator_environment = OscillatorEnvironment::verified_lock;
    apply_declared_simulation(simulation, plan_link(inputs), false);
    const auto shared = run_declared();
    require(simulation.channel == Channel::flat && shared.shared_reference && !shared.wander &&
            std::abs(shared.minimum_rf_hz - 30. * shared.minimum_clock_ppm) < 1e-9 &&
            std::abs(shared.maximum_rf_hz - 30. * shared.maximum_clock_ppm) < 1e-9 &&
            std::abs(shared.phase_rad_sqrt_s - .005 * std::numbers::pi / 180.) < 1e-12,
            "Matrix applied an independent RF error or double phase diffusion to a shared reference");

    inputs.baseband_oscillator = "off";
    inputs.shift_oscillator = "off";
    apply_declared_simulation(simulation, plan_link(inputs));
    const auto off = run_declared();
    require(off.phase_rad_sqrt_s == 0. && off.minimum_clock_ppm == 0. && off.maximum_clock_ppm == 0. &&
            off.minimum_carrier_hz == 0. && off.maximum_carrier_hz == 0.,
            "Matrix Off oscillator controls injected a clock or RF impairment");
}

void diffuse_channel_realization() {
    using namespace datapump::matrix;
    using datapump::channel_model::detail::FixedGaussianRay;
    constexpr std::uint64_t seed = 0x44b007381ULL;

    // Physically separated points have disjoint innovation neighborhoods.
    // Query after two million seconds and use a real IQ time lattice for
    // the pairs, rather than testing only the generator's exact knot times.
    constexpr unsigned trials = 4096;
    constexpr double rate = sample_rate;
    for (const double width : {.001, .005, .05, .1, .5, 1., 6., 10., 30., 55.}) {
        FixedGaussianRay ray(width, seed), echo(width, seed + 24), fresh_cache(width, seed);
        std::complex<double> mean{}, pseudo_covariance{}, lag_covariance{}, far_covariance{}, cross_covariance{};
        double mean_power = 0., fourth_moment = 0.;
        const auto lag_samples = std::llround(.4 * rate / width);
        const auto far_samples = std::llround(4. * rate / width);
        const auto normalized_lag = std::numbers::pi * lag_samples / rate * width;
        const auto expected_lag = std::exp(-normalized_lag * normalized_lag / 2.);
        for (unsigned trial = 0; trial < trials; ++trial) {
            const auto first = std::llround((2e6 + (trial * 5. + trial % 31 / 137.) / width) * rate);
            const auto seconds = first / static_cast<long double>(rate);
            const auto value = ray.value(seconds);
            const auto power = std::norm(value);
            mean += value;
            mean_power += power;
            fourth_moment += power * power;
            pseudo_covariance += value * value;
            lag_covariance += ray.value((first + lag_samples) / static_cast<long double>(rate)) * std::conj(value);
            far_covariance += ray.value((first + far_samples) / static_cast<long double>(rate)) * std::conj(value);
            cross_covariance += echo.value(seconds) * std::conj(value);
        }
        require(std::abs(mean / double(trials)) < .055 && std::abs(mean_power / trials - 1.) < .08 &&
                std::abs(fourth_moment / trials - 2.) < .19 &&
                std::abs(pseudo_covariance / double(trials)) < .085 &&
                std::abs(cross_covariance / double(trials)) < .055 &&
                std::abs(far_covariance / double(trials)) < .055 &&
                std::abs(lag_covariance / double(trials) - expected_lag) < .08,
            "Matrix diffuse paths lost their centered proper-Gaussian power or declared Doppler covariance");
        constexpr long double restart_time = 2179841.24125L;
        require(ray.value(restart_time) == fresh_cache.value(restart_time),
            "Matrix diffuse path changes when sampled from a new render lane at a long capture offset");
    }

    // Check the sampled Matrix route itself against two independent taps
    // on both the narrowest and widest declaration, including the echo tail.
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 1> payloads{173};
    const Search search{.ordinal_count = 1, .carrier_radius_hz = 0.f, .workers = 1, .compute = Compute::cpu,
        .keep_detector = false, .configured_start = true};
    for (const auto& [spread_id, waveform] : {std::pair{"sub9-best", Waveform::standard},
                                             std::pair{"aurora-worst", Waveform::wide_125}}) {
        const Profile profile{.copies = 1, .waveform = waveform};
        const auto plan = plan_link({.baseband_oscillator = "off", .shift_oscillator = "off", .spread = spread_id},
                                    profile, waveform);
        Simulation settings{.block_en0_db = 100., .seed = seed, .arrival_seconds = 0.};
        apply_declared_simulation(settings, plan);
        require(settings.channel == Channel::diffuse && settings.spread_hz > 0. && settings.delay_ms > 0.,
            "Matrix substituted a deterministic signal for a declared diffuse channel");
        const auto source = modulate(profile, make_schedule(profile, key, search.first_ordinal), payloads[0]);
        const auto delayed = settings.delay_ms * profile.iq_rate() / 1000.;
        const auto end = source.size() + std::size_t(std::ceil(delayed));
        FixedGaussianRay direct_ray(settings.spread_hz, seed ^ 0x4d41545249584431ULL);
        FixedGaussianRay delayed_ray(settings.spread_hz, seed ^ 0x4d41545249584432ULL);
        double squared_error = 0., tail_power = 0.;
        std::size_t samples = 0;
        (void)simulate(profile, key, search, payloads, settings, [](SessionUpdate) {}, {}, {}, {}, [&](CaptureRow row) {
            for (std::size_t sample = 0; sample < row.sample_count && row.first_sample + sample < end; ++sample) {
                const auto index = row.first_sample + sample;
                const auto time = double(index) / profile.iq_rate();
                const auto signal = detail::sample_bandlimited(source, double(index));
                const auto echo = detail::sample_bandlimited(source, double(index) - delayed);
                const auto expected = (signal * direct_ray.value(time) + echo * delayed_ray.value(time)) * std::numbers::sqrt2 / 2.;
                squared_error += std::norm(std::complex<double>(row.iq[sample]) - expected);
                if (index >= source.size()) tail_power += std::norm(row.iq[sample]);
                ++samples;
            }
        });
        const auto noise_power = profile.block_samples() * 1e-10;
        require(samples == end && squared_error / samples > .85 * noise_power &&
                squared_error / samples < 1.15 * noise_power && (delayed < 1. || tail_power > .001),
            "Matrix diffuse simulation changed path powers, delayed support, or independent thermal noise");
    }
}

void automatic_link_plan() {
    using namespace datapump::matrix;
    LinkInputs link;
    link.transmit_dbm = 10;
    link.path_loss_db = 150;
    link.noise_dbm_hz = -174;
    link.reserve_db = 0;
    const auto plan = plan_link(link, {}, Waveform::standard);
    require(plan.fits, "Matrix link estimate rejected a strong flat-link plan");
    require(std::abs(plan.received_dbm - (-140.)) < 1.e-9 &&
            std::abs(plan.cn0_db_hz - 34.) < 1.e-9,
            "Matrix link estimate did not convert transmit power, path loss, and noise density");
    require(plan.profile.cells_per_tone == 1 && plan.profile.copies == 1 &&
            std::abs(plan.word_seconds - 5.12) < 1.e-6,
            "Matrix link estimate did not choose the shortest supported profile");
    require(std::abs(plan.block_en0_db - (plan.cn0_db_hz + 10. * std::log10(plan.word_seconds))) < 1.e-6 &&
            std::abs(plan.margin_db - (plan.block_en0_db - plan.required_en0_db)) < 1.e-6,
            "Matrix link estimate did not report the time-integrated energy and margin consistently");
    const double transmit_watts = std::pow(10., (link.transmit_dbm - 30.) / 10.);
    require(std::abs(plan.tx_joules_per_bit - transmit_watts * plan.word_seconds / 10.) < 1.e-9,
            "Matrix link estimate did not calculate energy per ten-bit payload word");

    auto more_margin = link;
    more_margin.reserve_db = plan.margin_db + 1.;
    const auto longer = plan_link(more_margin, {}, Waveform::standard);
    require(longer.fits && longer.profile.copies > plan.profile.copies &&
            longer.word_seconds > plan.word_seconds,
            "Matrix link estimate did not spend additional airtime to meet a larger requested reserve");

    Profile guarded;
    guarded.position_pool = PositionPool::hf_guarded_128;
    guarded.epoch = 12345;
    link.reserve_db = 0;
    const auto guarded_plan = plan_link(link, guarded, Waveform::standard);
    require(guarded_plan.fits && guarded_plan.profile.position_pool == PositionPool::hf_guarded_128 &&
            guarded_plan.profile.epoch == guarded.epoch && guarded_plan.profile.copies >= 2,
            "Matrix guarded link planning lost its address epoch or one of the required copies");

    auto declared = link;
    declared.shift_hz = -1000.;
    declared.shift_oscillator = "crystal";
    declared.baseband_oscillator = "off";
    declared.spread = "hf-worst";
    declared.drift_hz_per_second = .35;
    Profile shifted_audio;
    shifted_audio.nominal_shift_hz = 20;
    shifted_audio.epoch = 12345;
    const auto declared_plan = plan_link(declared, shifted_audio, Waveform::wide_125);
    auto positive_rf_shift = declared;
    positive_rf_shift.shift_hz = 1000.;
    const auto positive_plan = plan_link(positive_rf_shift, shifted_audio, Waveform::wide_125);
    require(declared_plan.profile.nominal_shift_hz == shifted_audio.nominal_shift_hz &&
            declared_plan.profile.epoch == shifted_audio.epoch &&
            std::abs(declared_plan.carrier_error_hz - positive_plan.carrier_error_hz) < 1.e-9 &&
            std::abs(declared_plan.carrier_error_hz - .1) < 1.e-9 &&
            declared_plan.search.drift_trial_hz_per_second == .35f &&
            declared_plan.doppler_hz == 30. && declared_plan.delay_ms == 7. &&
            declared_plan.search.spread_bins == 2 &&
            !declared_plan.search.diffuse_covariance_hz &&
            declared_plan.search.covariance_delay_ms == 0.f,
            "Matrix link planning did not preserve shared oscillator, spread, shift, and independent drift declarations");

    auto unqualified = link;
    unqualified.reserve_db = 100.;
    const auto below_reserve = plan_link(unqualified, {}, Waveform::standard);
    require(!below_reserve.fits && below_reserve.profile.copies == 64 &&
            below_reserve.margin_shortfall_db == unqualified.reserve_db - below_reserve.margin_db &&
            below_reserve.limit.find("dB short") != std::string::npos,
            "Matrix link planning claimed an unsupported reserve or omitted its strongest supported profile");

    LinkInputs weak;
    weak.shift_oscillator = "ic-7100";
    weak.shift_hz = 30.e6;
    weak.experimental_daily_carrier = true;
    weak.path_loss_db = 160.;
    const auto accepted = plan_link(weak);
    weak.path_loss_db = 170.;
    const auto held = plan_link(weak);
    const auto one_cell = plan_link(weak, {}, Waveform::standard);
    require(accepted.fits && accepted.margin_shortfall_db == 0. && held.fits && held.cn0_db_hz == 4. &&
            held.profile.copies == 2 && held.profile.cells_per_tone == 64 &&
            held.profile.position_count() == grid_positions && !held.search.helper_assistance &&
            held.search.clock_tolerance_ppm == 100 && held.search.clock_trial_ppm == 0 &&
            held.search.carrier_radius_hz > 30 && held.margin_db >= weak.reserve_db &&
            held.oscillator_motion_loss_db > 0. && held.search.long_carrier_wander_hz == 0.f &&
            !one_cell.fits && held.estimated_receiver_work < one_cell.estimated_receiver_work,
            "Matrix did not automatically plan a bounded wide-pool held waveform at 170 dB loss");
    auto different_peer = held.profile;
    different_peer.waveform = Waveform::mid_15;
    different_peer.copies = 16;
    different_peer.cells_per_tone = 2;
    const auto peer = plan_link(weak, different_peer);
    require(peer.fits && peer.profile.waveform == held.profile.waveform && peer.profile.copies == held.profile.copies &&
            peer.profile.cells_per_tone == held.profile.cells_per_tone,
            "Matrix weak-link peers selected different automatic wire geometries");
    weak.path_loss_db = 171.;
    const auto extended = plan_link(weak);
    require(extended.fits && extended.profile.copies == 4 && extended.profile.cells_per_tone == 64 &&
            extended.search.clock_tolerance_ppm == held.search.clock_tolerance_ppm,
            "Matrix did not extend the weak link using more bounded held-tone evidence");
    extended.profile.validate();
    for (const auto unsupported : {Profile{.copies = 5, .cells_per_tone = 64},
                                   Profile{.copies = 4, .cells_per_tone = 64, .waveform = Waveform::mid_15}}) {
        bool rejected_hold = false;
        try { unsupported.validate(); }
        catch (const std::invalid_argument&) { rejected_hold = true; }
        require(rejected_hold, "Matrix extended the 64-cell hold outside its bounded standard waveform geometry");
    }
    weak.path_loss_db = 180.;
    const auto long_hold = plan_link(weak);
    const Profile longest{.copies = 1, .cells_per_tone = 25600};
    if (longest.audio_samples_fit(longest.block_samples())) {
        require(long_hold.fits && long_hold.cn0_db_hz == -6. &&
                long_hold.profile.long_tone_energy() && long_hold.profile.cells_per_tone == 6400 &&
                long_hold.profile.copies == 4 && long_hold.word_seconds == 131072. &&
                long_hold.profile.block_samples() == longest.block_samples() &&
                long_hold.profile.utc_key_slot() == longest.utc_key_slot() &&
                long_hold.profile.utc_opening_period() == longest.utc_opening_period() &&
                long_hold.profile.position_count() == grid_positions && !long_hold.search.helper_assistance &&
                long_hold.search.keep_tone_scope &&
                long_hold.search.clock_tolerance_ppm == 100 && long_hold.search.clock_trial_ppm == 0 &&
                long_hold.search.carrier_radius_hz > 30 &&
                long_hold.search.long_carrier_wander_hz == long_hold.search.carrier_radius_hz &&
                long_hold.oscillator_motion_loss_db > 1. && long_hold.margin_db >= weak.reserve_db,
                "Matrix did not plan the 180 dB link with the declared motion and trajectory receiver");
        const auto manual = plan_search_for_profile(weak, long_hold.profile);
        require(manual.carrier_radius_hz == long_hold.search.carrier_radius_hz &&
                manual.long_carrier_wander_hz == long_hold.search.long_carrier_wander_hz &&
                manual.clock_tolerance_ppm == long_hold.search.clock_tolerance_ppm && manual.keep_tone_scope,
                "Matrix lost the declared motion search or measured scope on the explicitly chosen long geometry");
    } else {
        require(!long_hold.fits && long_hold.limit.find("platform audio sample range") != std::string::npos,
                "Matrix accepted the insufficient shorter profile or omitted the platform size limit");
    }
    auto stable = weak;
    stable.baseband_oscillator = "off";
    stable.shift_oscillator = "off";
    stable.experimental_daily_carrier = false;
    const auto stationary = plan_link(stable);
    require(stationary.fits && stationary.margin_db >= stable.reserve_db && stationary.profile.coded_mfsk &&
            stationary.search.mfsk_coherent_symbol && stationary.profile.fsk_rate_hz() == .78125 &&
            stationary.word_seconds <= 9052.16 &&
            stationary.oscillator_motion_loss_db == 0. && stationary.search.long_carrier_wander_hz == 0.f &&
            stationary.estimated_receiver_work < long_hold.estimated_receiver_work,
            "Matrix charged unnecessary trajectory work or failed to distinguish declared oscillator quality");
    auto wider_spread = weak;
    wider_spread.spread = "hf-moderate";
    const auto spread_limited = plan_link(wider_spread);
    require(!spread_limited.fits && spread_limited.doppler_hz == 10. && spread_limited.delay_ms == 6. &&
            spread_limited.profile.position_pool == PositionPool::hf_full_rolling &&
            spread_compatible(spread_limited.profile, wider_spread.spread),
            "Matrix broadened the low-spread waveform without accounting for the declared channel");
    weak.path_loss_db = 184.;
    const Profile largest{.copies = 1, .cells_per_tone = legacy_max_long_tone_cells, .address_mode = AddressMode::utc};
    const auto deeper = plan_link(weak, largest);
    if (largest.audio_samples_fit(largest.block_samples())) {
        const auto& profile = deeper.profile;
        auto two_quiet = deeper.search;
        two_quiet.quiet_slots = 2;
        const auto geometry = detail::carrier_trajectories(profile, deeper.search);
        require(deeper.fits && deeper.cn0_db_hz == -10. && deeper.word_seconds == 1048576. &&
                profile.long_checkpoint_factor() == 8 && profile.position_count() == grid_positions &&
                profile.utc_opening_period() == largest.utc_opening_period() &&
                deeper.search.carrier_radius_hz > 30 && deeper.search.clock_tolerance_ppm == 100 &&
                deeper.search.energy_cutoff_for(profile, true) > deeper.search.energy_cutoff_for(profile, false) &&
                !deeper.search.helper_assistance && two_quiet.tracking_radius_steps(profile) == 12 &&
                geometry.rows() == 1024,
                "Matrix deep Auto plan lost its actual declared channel, UTC search or receiver geometry");
        for (unsigned part = 0; part < geometry.sections_per_tone; ++part)
            require(geometry.cell_edges[part + 1] - geometry.cell_edges[part] == 6400,
                    "Matrix deep plan reduced the physical resolution of its carrier search");
    } else {
        require(!deeper.fits && deeper.limit.find("platform audio sample range") != std::string::npos,
                "Matrix deep planning omitted the platform audio index limit");
    }
    weak.path_loss_db = 190.;
    const auto rejected = plan_link(weak);
    require(!rejected.fits && rejected.margin_shortfall_db > 0. && rejected.limit.find("dB short") != std::string::npos,
            "Matrix reported enough reserve outside its bounded weak-link envelope");

    auto drifting = link;
    drifting.path_loss_db = 167.;
    drifting.reserve_db = 3.;
    drifting.spread = "none";
    const auto stationary_plan = plan_link(drifting, {}, Waveform::standard);
    drifting.drift_hz_per_second = 1.;
    const auto drift_limited = plan_link(drifting, {}, Waveform::standard);
    require(stationary_plan.fits && stationary_plan.profile.copies == 8 &&
            !drift_limited.fits && drift_limited.profile.copies == 2 &&
            drift_limited.required_en0_db > 26. && drift_limited.limit.find("drift") != std::string::npos,
            "Matrix link plan counted energy from tones outside its provisional drift coverage");

    bool rejected_rf_oscillator_for_audio = false;
    try {
        auto invalid = link;
        invalid.baseband_oscillator = "ic-7100";
        (void)plan_link(invalid);
    } catch (const std::invalid_argument&) {
        rejected_rf_oscillator_for_audio = true;
    }
    require(rejected_rf_oscillator_for_audio,
            "Matrix link planning accepted an RF-only radio oscillator as an audio clock declaration");
}

void spread_selection_plan() {
    using namespace datapump::matrix;
    LinkInputs link;
    link.path_loss_db = 100;
    constexpr Profile automatic{.address_mode = AddressMode::utc};
    constexpr Profile peer_previous{.copies = 8, .address_mode = AddressMode::utc, .waveform = Waveform::wide_125};
    struct Expected {
        std::string_view spread;
        double doppler_hz, delay_ms;
    };
    constexpr std::array declarations{
        Expected{"none", 0, 0},
        Expected{"acoustic-worst", .5, 35},
        Expected{"sub9-best", .001, .005},
        Expected{"sub9-moderate", .005, .05},
        Expected{"sub9-worst", .05, 5},
        Expected{"hf-best", .1, .5},
        Expected{"hf-midlatitude-moderate", .5, 1},
        Expected{"ft8-disturbed", 1, 2},
        Expected{"hf-moderate", 10, 6},
        Expected{"hf-worst", 30, 7},
        Expected{"aurora-best", 10, 3},
        Expected{"aurora-worst", 55, 11},
        Expected{"eme-focused", 6, .5},
    };
    for (const auto& expected : declarations) {
        link.spread = expected.spread;
        const auto plan = plan_link(link, automatic);
        const auto& profile = plan.profile;
        const auto name = std::string(expected.spread);
        require(plan.fits && profile.address_mode == AddressMode::utc &&
                    plan.doppler_hz == expected.doppler_hz && plan.delay_ms == expected.delay_ms &&
                    profile.tone_spacing_hz() >= 2. * expected.doppler_hz &&
                    1000. / profile.fsk_rate_hz() >= 4. * expected.delay_ms &&
                    profile.utc_opening_period() <= std::chrono::milliseconds(2048),
                "Matrix selected incompatible automatic geometry for " + name);
        require(plan.declared_clock_error_ppm == 100. &&
                    (expected.spread == "none" || plan.search.clock_trial_ppm == 100.) &&
                    plan.estimated_receiver_work > 0. && plan.estimated_word_scores_per_second > 0. &&
                    std::abs(plan.block_en0_db - (plan.cn0_db_hz + 10. * std::log10(plan.word_seconds))) < 1.e-6 &&
                    std::abs(plan.margin_db - (plan.block_en0_db - plan.required_en0_db)) < 1.e-6 &&
                    plan.margin_db >= link.reserve_db,
                "Matrix lost clock coverage, work or energy accounting for " + name);
        const auto peer = plan_link(link, peer_previous);
        require(peer.fits && peer.profile.waveform == profile.waveform && peer.profile.copies == profile.copies &&
                    peer.profile.coded_mfsk == profile.coded_mfsk && peer.profile.mfsk_looks == profile.mfsk_looks &&
                    peer.profile.cells_per_tone == profile.cells_per_tone &&
                    peer.profile.utc_key_slot() == profile.utc_key_slot() &&
                    peer.search.clock_trial_ppm == plan.search.clock_trial_ppm &&
                    peer.estimated_receiver_work == plan.estimated_receiver_work,
                "Matrix endpoints disagreed on the automatic wire profile for " + name);
    }

    link.spread = "none";
    const auto flat_fast = plan_link(link, automatic, Waveform::fast_62);
    require(flat_fast.fits && flat_fast.profile.copies == 1 && flat_fast.search.clock_trial_ppm == 0. &&
                flat_fast.declared_clock_error_ppm == 100.,
            "Matrix flat fast profile lost its declared clock allowance or ran redundant clock trials");

    link.spread = "hf-midlatitude-moderate";
    const auto typical = plan_link(link, automatic);
    for (const auto waveform : {Waveform::fast_31, Waveform::fast_31_62, Waveform::fast_62}) {
        const auto explicit_fast = plan_link(link, automatic, waveform);
        require(explicit_fast.fits && explicit_fast.profile.waveform == waveform &&
                    explicit_fast.search.clock_trial_ppm == 100. &&
                    typical.estimated_receiver_work <= explicit_fast.estimated_receiver_work &&
                    (waveform != Waveform::fast_62 ||
                        typical.estimated_receiver_work < explicit_fast.estimated_receiver_work),
                "Matrix automatic service cost did not improve on explicit fast " + std::string(waveform_id(waveform)));
    }

    link.spread = "hf-worst";
    const auto hf = plan_link(link, automatic);
    require(hf.fits && hf.profile.coded_mfsk && hf.profile.waveform == Waveform::mid_15_62 &&
                hf.profile.tone_spacing_hz() == 62.5 && hf.profile.fsk_rate_hz() == 31.25,
            "Matrix did not choose the fastest compatible coded cadence for strong HF Worst");

    link.spread = "aurora-worst";
    const auto aurora = plan_link(link, automatic);
    require(aurora.fits && aurora.profile.waveform == Waveform::wide_125 &&
                aurora.profile.tone_spacing_hz() == 125. && aurora.profile.fsk_rate_hz() == 15.625 &&
                aurora.doppler_hz == 55. && aurora.delay_ms == 11.,
            "Matrix did not choose the wide-spaced waveform for the worst Aurora declaration");
    for (const auto waveform : {Waveform::standard, Waveform::mid_15_62}) {
        const auto incompatible = plan_link(link, automatic, waveform);
        require(!incompatible.fits && !incompatible.limit.empty(),
                "Matrix accepted a manually selected waveform incompatible with the declared spread");
    }
}

void automatic_plan_respects_work_and_workspace_bands() {
    using namespace datapump::matrix;
    LinkInputs link;
    link.path_loss_db = 100;
    link.spread = "hf-midlatitude-moderate";
    constexpr Profile automatic{.address_mode = AddressMode::utc};
    const auto coded = plan_link(link, automatic);
    require(coded.fits && coded.profile.coded_mfsk && coded.word_seconds == .512 &&
            coded.estimated_receiver_work <= 1., "Auto lost the compact HF receiver");
    // An explicit drift needs the affine receiver. Exercise the ordinary
    // ranking independently of the subsequent coded rate preference.
    link.drift_hz_per_second = .01;

    struct Candidate {
        LinkPlan plan;
        std::uint64_t one_lane_workspace = 0;
    };
    std::vector<Candidate> candidates;
    for (const auto waveform : supported_waveforms) {
        if (waveform == Waveform::sub9) continue;
        auto candidate = plan_link(link, automatic, waveform);
        if (!candidate.fits) continue;
        const WorkspaceCarrier carrier{candidate.estimated_carrier_paths, candidate.estimated_carrier_centers,
            candidate.estimated_carrier_projection_rows};
        candidates.push_back({std::move(candidate), 0});
        // The candidate's own profile and search are needed for a comparable
        // peer-independent workspace estimate. Store it after insertion so no
        // hardware-specific admission state enters this planner regression.
        auto& added = candidates.back();
        added.one_lane_workspace = estimate_workspace_bytes(added.plan.profile, added.plan.search,
            {.workers = 1}, carrier);
    }
    require(!candidates.empty(), "Matrix automatic rank fixture has no fitting explicit waveform");

    const auto selected = plan_link(link, automatic);
    require(selected.fits, "Matrix automatic rank fixture was rejected");
    const auto minimum_work = std::ranges::min_element(candidates, {}, [](const Candidate& item) {
        return item.plan.estimated_receiver_work;
    })->plan.estimated_receiver_work;
    constexpr double rank_band = 1.15;
    require(selected.estimated_receiver_work <= minimum_work * rank_band + 1.e-12,
            "Matrix Auto selected a waveform outside the comparable receiver-work band");

    std::vector<const Candidate*> work_comparable;
    for (const auto& candidate : candidates)
        if (candidate.plan.estimated_receiver_work <= minimum_work * rank_band + 1.e-12)
            work_comparable.push_back(&candidate);
    const auto minimum_workspace = std::ranges::min_element(work_comparable, {}, [](const Candidate* item) {
        return item->one_lane_workspace;
    });
    const WorkspaceCarrier selected_carrier{selected.estimated_carrier_paths, selected.estimated_carrier_centers,
        selected.estimated_carrier_projection_rows};
    const auto selected_workspace = estimate_workspace_bytes(selected.profile, selected.search, {.workers = 1},
        selected_carrier);
    require(selected_workspace <= static_cast<double>((*minimum_workspace)->one_lane_workspace) * rank_band,
            "Matrix Auto selected a geometry outside the comparable one-lane DSP-workspace band");

    const auto tone_seconds = [](const Profile& profile) {
        return static_cast<double>(profile.tone_samples()) / profile.iq_rate_hz();
    };
    for (const auto* candidate : work_comparable) {
        if (candidate->one_lane_workspace > static_cast<double>((*minimum_workspace)->one_lane_workspace) * rank_band)
            continue;
        require(candidate->plan.profile.position_count() < selected.profile.position_count() ||
                    (candidate->plan.profile.position_count() == selected.profile.position_count() &&
                     tone_seconds(candidate->plan.profile) >= tone_seconds(selected.profile)),
                "Matrix Auto ignored a higher-diversity geometry inside both priority bands");
    }
}

void automatic_compact_word_respects_reserve_and_search_work() {
    using namespace datapump::matrix;
    const LinkInputs eme{.transmit_dbm = 30. + 10. * std::log10(1500.), .path_loss_db = 186.,
        .noise_dbm_hz = -178., .shift_hz = 5.8e9, .shift_oscillator = "gpsdo-xo", .spread = "eme-focused",
        .oscillator_environment = OscillatorEnvironment::verified_lock};
    constexpr Profile utc{.address_mode = AddressMode::utc};
    const auto fast = plan_link(eme, utc);
    const auto slow = plan_link(eme, utc, Waveform::mid_15);
    require(fast.fits && slow.fits && fast.profile.coded_mfsk && fast.profile.fsk_rate_hz() == 62.5 &&
                fast.word_seconds * 4. == slow.word_seconds && fast.profile.tone_count() == slow.profile.tone_count() &&
                fast.search.clock_trial_ppm == 100. && fast.estimated_receiver_work <= 1.,
            "Matrix did not shorten the compact EME word within the ordinary receive work budget");

    auto weak = eme;
    weak.path_loss_db += fast.margin_db - weak.reserve_db + .1;
    const auto reserve_limited = plan_link(weak, utc);
    require(reserve_limited.fits && reserve_limited.margin_db >= weak.reserve_db &&
                reserve_limited.word_seconds > fast.word_seconds,
            "Matrix shortened the compact word without the requested energy reserve");

    auto drifting = eme;
    drifting.drift_hz_per_second = .1;
    const auto explicit_fast = plan_link(drifting, utc, Waveform::fast_31);
    const auto work_limited = plan_link(drifting, utc);
    require(explicit_fast.fits && explicit_fast.estimated_receiver_work > 1. && work_limited.fits &&
                work_limited.estimated_receiver_work < explicit_fast.estimated_receiver_work &&
                work_limited.word_seconds > fast.word_seconds,
            "Matrix shortened the compact word despite a broader and more expensive affine search");
}

void eme_rf_references_and_external_tuning() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    constexpr Profile utc{.address_mode = AddressMode::utc};
    LinkInputs link{.transmit_dbm = 30. + 10. * std::log10(1500.), .path_loss_db = 186.,
        .noise_dbm_hz = -178., .shift_hz = 5.8e9, .spread = "eme-focused"};
    struct RadioCase {
        std::string_view oscillator;
        double if_hz, pairwise_ppm, slew_ppm_per_second;
        std::optional<double> tuned_error{};
    };
    constexpr std::array radios{
        RadioCase{"ic-7100", 144.e6, 1., .004},
        RadioCase{"ic-7100", 432.e6, 1., .004, 15.},
        RadioCase{"cb-ssb", 27.e6, 40., 4. / 300.},
    };
    for (const auto& radio : radios) {
        link.shift_oscillator = radio.oscillator;
        auto ordinary = link;
        ordinary.allow_automatic_eme_capture = false;
        const auto raw = plan_link(ordinary, utc);
        require(!raw.fits && !raw.profile.wide_audio_capture() &&
                raw.limit.find("SSB passband") != std::string::npos &&
                std::abs(raw.uncompensated_rf_error_hz - link.shift_hz * 1.e-6 * radio.pairwise_ppm) < 1.e-8,
                "Matrix admitted the full microwave offset of an undisciplined RF reference");

        auto converted = link;
        converted.shift_oscillator = "gpsdo-ocxo";
        converted.if_radio = IfRadio{radio.if_hz, radio.oscillator};
        converted.receive_tuned_rf_error_hz = radio.tuned_error;
        const auto plan = plan_link(converted, utc);
        const auto motion = estimate_oscillator_motion(converted);
        const auto lo_hz = link.shift_hz - radio.if_hz;
        const auto rf_bound = lo_hz * 1.e-10 + radio.if_hz * 1.e-6 * radio.pairwise_ppm;
        const auto rf_slew = lo_hz * 1.e-11 + radio.if_hz * 1.e-6 * radio.slew_ppm_per_second;
        require(plan.fits && plan.simulation_channel == Channel::diffuse &&
                plan.doppler_hz == 6. && plan.delay_ms == .5 && plan.declared_oscillators.shift_hz == 5.8e9 &&
                motion.rf.environment == OscillatorEnvironment::verified_lock && motion.rf.ppm == .0001 &&
                motion.if_radio && motion.if_radio->environment == OscillatorEnvironment::automatic &&
                motion.if_radio->ppm == radio.pairwise_ppm &&
                !plan.declared_oscillators.shared_reference && plan.declared_oscillators.tuned_rf_error_hz == radio.tuned_error &&
                std::abs(plan.uncompensated_rf_error_hz - rf_bound) < 1.e-8 &&
                std::abs(plan.declared_oscillators.rf_bound_ppm * 5800. - rf_bound) < 1.e-8 &&
                plan.declared_oscillators.rf_slew_ppm_per_second &&
                std::abs(*plan.declared_oscillators.rf_slew_ppm_per_second * 5800. - rf_slew) < 1.e-8 &&
                plan.search.carrier_radius_hz >= radio.tuned_error.value_or(rf_bound),
                "Matrix did not combine the independent EME converter and IF-radio budgets in a usable capture");
        if (!radio.tuned_error) {
            const auto& p = plan.profile;
            const auto center = p.receive_audio_center_hz();
            const auto first = p.position_hz(p.position_begin());
            const auto last = p.position_hz(p.position_begin() + p.position_extent() - 1);
            const auto guard = double(plan.search.carrier_radius_hz) + plan.search.wide_offset_guard_hz;
            require((radio.if_hz == 144.e6 ? p.coded_mfsk && p.fsk_rate_hz() == 62.5 : p.wide_offset_pool()) &&
                    plan.search.wide_offset_guard_hz > 0 &&
                    plan.minimum_capture_audio_hz <= center + first - guard &&
                    plan.maximum_capture_audio_hz >= center + last + guard &&
                    plan.minimum_capture_audio_hz >= plan.profile.capture_audio_low_hz() &&
                    plan.maximum_capture_audio_hz <= plan.profile.capture_audio_high_hz(),
                    "Matrix promised an EME IF capture outside its guarded receiver band");
        }
        require(plan_search_for_profile(converted, plan.profile).carrier_radius_hz == plan.search.carrier_radius_hz,
                "Matrix replanned a different receive offset for the same EME waveform");
    }

    auto locked_if = link;
    locked_if.shift_oscillator = "ic-7100";
    locked_if.if_radio = IfRadio{144.e6, "gpsdo-tcxo"};
    const auto if_motion = estimate_oscillator_motion(locked_if);
    require(if_motion.rf.environment == OscillatorEnvironment::automatic && if_motion.rf.ppm == 1. &&
            if_motion.if_radio && if_motion.if_radio->environment == OscillatorEnvironment::verified_lock &&
            if_motion.if_radio->ppm == .0001,
            "Matrix Auto did not resolve an independent locked IF reference");

    link.receive_tuned_rf_error_hz = 15.;
    auto holdover = link;
    holdover.shift_oscillator = "gpsdo-ocxo";
    holdover.rf_oscillator_environment = OscillatorEnvironment::indoor_hvac;
    const auto ocxo = plan_link(holdover, utc);
    require(ocxo.fits && std::abs(ocxo.uncompensated_rf_error_hz - 580.) < 1.e-8 &&
            ocxo.declared_oscillators.rf_bound_ppm == .1 &&
            ocxo.declared_oscillators.tuned_rf_error_hz == 15. &&
            ocxo.declared_oscillators.carrier_slew_hz_per_second.value_or(0.) >= 11.6,
            "Externally tuned OCXO fallback borrowed the verified GPSDO envelope");

    const auto tuned = plan_link(link, utc);
    const auto& oscillator = tuned.declared_oscillators;
    require(tuned.fits && std::abs(tuned.uncompensated_rf_error_hz - 232000.) < 1.e-8 && oscillator.rf_bound_ppm == 40. &&
            oscillator.tuned_rf_error_hz == 15. && oscillator.carrier_slew_hz_per_second.value_or(0.) >= 77.3333 &&
            tuned.search.carrier_radius_hz >= 15. && tuned.search.carrier_radius_hz <= 31.25,
            "Matrix external tuning did not retain full CB RF tolerance and slew alongside its bounded receive residual");

    auto search = tuned.search;
    search.compute = Compute::cpu;
    search.workers = 4;
    search.quiet_slots = 1;
    search.keep_detector = false;
    search.keep_tone_scope = false;
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 1> payloads{341};
    Simulation channel{.block_en0_db = tuned.block_en0_db, .seed = 1, .arrival_seconds = .08};
    apply_declared_simulation(channel, tuned);
    channel.scheduled_data_utc = UtcTime{1'800'000'000s};
    channel.capture_clock_offset = 2560ms;
    channel.data_outages = {{.first_tone = 12, .tone_count = 1, .reset_rf_phase = true}};

    const auto reject_before_render = [&](const Simulation& settings, std::string_view reason) {
        bool rejected = false, started = false;
        try {
            (void)simulate(tuned.profile, key, search, payloads, settings,
                [&](SessionUpdate) { started = true; });
        } catch (const std::invalid_argument& error) {
            rejected = std::string_view(error.what()).find(reason) != std::string_view::npos;
        }
        require(rejected && !started, "Matrix rendered a tuned EME fixture with an invalid RF capture");
    };
    auto untuned = channel;
    untuned.oscillators->tuned_rf_error_hz.reset();
    reject_before_render(untuned, "sampled IQ band");
    auto rebooted = channel;
    rebooted.data_outages.clear();
    rebooted.radio_restart = SimulationRadioRestart{.start_seconds = tuned.word_seconds / 3.,
        .duration_seconds = tuned.word_seconds / 3.};
    reject_before_render(rebooted, "can invalidate external tuning");

    std::vector<Receipt> decisions;
    std::optional<SimulationOscillatorReport> report;
    const auto processing = simulate(tuned.profile, key, search, payloads, channel, [&](SessionUpdate update) {
        if (update.oscillators) report = std::move(update.oscillators);
        for (auto& receipt : update.receipts)
            if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                decisions.push_back(std::move(receipt));
    });
    const auto opening = utc_data_start_at_or_after(*channel.scheduled_data_utc, tuned.profile.utc_opening_period());
    require(!processing.input_gaps && decisions.size() == 2 && decisions[0].decision == Decision::data &&
            decisions[0].payload == payloads.front() && decisions[0].ordinal == utc_transmit_word_address(tuned.profile, opening, 0) &&
            decisions[1].decision == Decision::complete && decisions[1].ordinal == utc_transmit_word_address(tuned.profile, opening, 1),
            "Matrix externally tuned diffuse EME replay missed DATA or physical quiet after a phase-only outage");
    require(report && report->observed_samples == processing.received && report->rf_bound_ppm == 40. &&
            report->tuned_rf_error_hz == 15. && report->carrier_slew_hz_per_second == oscillator.carrier_slew_hz_per_second &&
            report->minimum_rf_hz >= -15. - 1.e-6 && report->maximum_rf_hz <= 15. + 1.e-6 &&
            report->maximum_rf_hz > report->minimum_rf_hz && !report->carrier_ranges_are_bounds,
            "Matrix phase-only outage changed the RF motion or lost the measured tuned capture envelope");
}

void coarse_wide_eme_half_tone_acquisition() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    LinkInputs link{.transmit_dbm = 30. + 10. * std::log10(1500.), .path_loss_db = 186.,
        .noise_dbm_hz = -178., .shift_hz = 5.8e9, .shift_oscillator = "cb-ssb", .spread = "eme-focused",
        .wide_eme_capture = true};
    const auto untuned = plan_link(link);
    require(!untuned.fits && std::abs(untuned.uncompensated_rf_error_hz - 232000.) < 1.e-8,
            "Matrix coarse EME claimed simultaneous coverage of the full CB-class RF error");
    link.wide_eme_coarse = true;
    const auto tuned = plan_link(link);
    require(tuned.fits && tuned.profile.cells_per_tone == 16 && tuned.word_seconds == 8.192 &&
            tuned.profile.acquisition_step_samples() * 2 == tuned.profile.tone_samples() &&
            tuned.uncompensated_rf_error_hz == untuned.uncompensated_rf_error_hz &&
            tuned.declared_oscillators.tuned_rf_error_hz == wide_eme_coarse_residual_hz &&
            tuned.declared_oscillators.carrier_slew_hz_per_second.value_or(0.) >= 77.3333 &&
            tuned.search.carrier_radius_hz >= wide_eme_coarse_residual_hz &&
            plan_search_for_profile(link, tuned.profile).carrier_radius_hz == tuned.search.carrier_radius_hz,
            "Matrix did not retain the full CB RF drift allowance on the half-tone acquisition grid");

    auto search = tuned.search;
    search.compute = Compute::cpu;
    search.workers = 4;
    search.quiet_slots = 1;
    search.keep_detector = false;
    search.keep_tone_scope = false;
    constexpr std::array<std::uint16_t, 2> payloads{341, 682};
    const auto key = datapump::Crypto::amateur();
    const auto replay = [&](const Simulation& settings, std::string_view label) {
        std::vector<Receipt> decisions;
        const auto processing = simulate(tuned.profile, key, search, payloads, settings, [&](SessionUpdate update) {
            for (auto& receipt : update.receipts)
                if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                    decisions.push_back(std::move(receipt));
        });
        const auto opening = utc_data_start_at_or_after(*settings.scheduled_data_utc, tuned.profile.utc_opening_period());
        const auto address = [&](std::size_t index) { return utc_transmit_word_address(tuned.profile, opening, index); };
        if (processing.input_gaps || decisions.size() != 3 || !decisions.front().acquired ||
            decisions[0].decision != Decision::data || decisions[0].payload != payloads[0] ||
            decisions[0].ordinal != address(0) || decisions[1].decision != Decision::data ||
            decisions[1].payload != payloads[1] || decisions[1].ordinal != address(1) ||
            decisions[2].decision != Decision::complete || decisions[2].ordinal != address(2))
            throw std::runtime_error("Matrix coarse EME missed exact DATA or physical quiet: " + std::string(label));
    };

    Simulation channel{.block_en0_db = tuned.block_en0_db, .seed = 1, .arrival_seconds = .128};
    apply_declared_simulation(channel, tuned);
    channel.scheduled_data_utc = UtcTime{1'800'000'000s};
    channel.capture_clock_offset = 2560ms;
    channel.data_outages = {{.first_tone = 12, .tone_count = 1, .reset_rf_phase = true}};
    // Halfway between the original whole-tone checkpoints was an acquisition miss.
    replay(channel, "whole-tone checkpoint midpoint");
    channel.arrival_seconds = .064;
    replay(channel, "half-tone checkpoint midpoint");

    channel.oscillators.reset();
    channel.data_outages.clear();
    channel.capture_clock_offset = -5750ms;
    for (int sign : {-1, 1}) {
        channel.carrier_hz = sign * 3470.;
        channel.drift_hz_per_second = -sign * 77.2;
        channel.clock_ppm = sign * 97.;
        replay(channel, sign < 0 ? "negative coarse-tuning limit" : "positive coarse-tuning limit");
    }
}

void automatic_tuner_recenters_from_keyed_data() {
    using namespace datapump::matrix;
    using detail::AutomaticTuner;
    constexpr double word_seconds = 8.192;
    const auto word_samples = static_cast<std::size_t>(word_seconds * AutomaticTuner::sample_rate);
    // A scan with one dial can revisit it, then find a centered candidate.
    // Neither operation should command the same LO or mute another look.
    {
        AutomaticTuner centered(0., word_samples, 3502., 100., {});
        std::array<Sample, AutomaticTuner::look_samples> look{};
        for (unsigned i = 1; i <= 3; ++i) centered.observe(look, i * look.size(), {}, {});
        require(!centered.settling() && centered.report().commands == 1 && !centered.dispatching_data(),
                "Matrix tuning restarted the oscillator while revisiting the same scan frequency");
        look.fill({1.f, 0.f});
        for (unsigned i = 4; i <= 5; ++i) centered.observe(look, i * look.size(), {}, {});
        require(centered.dispatching_data() && !centered.report().confirmed && centered.report().commands == 1,
                "Matrix tuning muted a centered DATA candidate or skipped keyed confirmation");
    }
    {
        AutomaticTuner pair(0., word_samples, 3502., 100., {});
        std::array<Sample, AutomaticTuner::look_samples> look{};
        for (std::size_t i = 0; i < look.size(); ++i) {
            const auto t = 2 * std::numbers::pi * i / AutomaticTuner::sample_rate;
            look[i] = Sample(std::polar(1., 2250 * t) + std::polar(.708, -250 * t));
        }
        for (unsigned i = 1; i <= 3; ++i) pair.observe(look, i * look.size(), {}, {});
        require(pair.report().offset_hz == 1000 && !pair.report().confirmed,
                "Matrix tuning did not center the pilot pair or bypassed keyed confirmation");
    }
    AutomaticTuner tuner(0., word_samples, 3502., 77.34 * word_seconds + 62.5, {});
    std::array<Sample, AutomaticTuner::look_samples> tone;
    for (std::size_t i = 0; i < tone.size(); ++i)
        tone[i] = std::polar(1.f, static_cast<float>(2 * std::numbers::pi * 128 * i / tone.size()));
    std::uint64_t through = 0;
    const auto observe = [&](std::span<const Receipt> receipts = {}) {
        through += tone.size();
        tuner.observe(tone, through, receipts, {});
    };
    const auto receive = [&](Decision decision, double carrier = 0.) {
        const auto payload = decision == Decision::data ? std::optional<std::uint16_t>{341} : std::nullopt;
        const Receipt receipt{.decision = decision, .payload = payload, .carrier_hz = carrier};
        through += tone.size();
        tuner.observe({}, through, std::span(&receipt, 1), {});
    };

    // One settling interval and two agreeing spectral looks propose 1 kHz.
    observe();
    observe();
    observe();
    require(tuner.settling() && !tuner.dispatching_data() && !tuner.report().confirmed && tuner.offset_hz() == 1000.,
            "Matrix automatic tuner granted keyed lock during spectral discovery");
    observe();
    require(tuner.dispatching_data(), "Matrix automatic tuner did not resume capture after settling");
    receive(Decision::data);
    require(tuner.report().confirmed && tuner.report().confirmed_sample == through,
            "Matrix automatic tuner did not confirm its spectral proposal with DATA");

    receive(Decision::data, 1150.);
    receive(Decision::data, 1725.);
    receive(Decision::data, 2400.);
    receive(Decision::quiet);
    require(tuner.report().recenter_commands == 0 && tuner.dispatching_data() && tuner.report().confirmed,
            "Matrix automatic tuner changed frequency before the scored quiet could establish closure");
    receive(Decision::complete);
    require(tuner.report().recenter_commands == 1 && tuner.offset_hz() == 3400. &&
            tuner.settling() && !tuner.dispatching_data() && !tuner.report().confirmed,
            "Matrix automatic tuner did not recenter and invalidate lock after physical closure");
    observe();
    require(tuner.dispatching_data() && !tuner.report().confirmed,
            "Matrix automatic tuner treated settling as fresh keyed confirmation");
    receive(Decision::data, 10.);
    require(tuner.report().confirmed && tuner.report().confirmed_sample == through,
            "Matrix automatic tuner did not require fresh keyed confirmation after a retune");

    receive(Decision::data, 1750.);
    receive(Decision::data, 2300.);
    require(tuner.report().recenter_commands == 1,
            "Matrix automatic tuner changed frequency while another word could still fit the receive band");
    receive(Decision::data, 2860.);
    require(tuner.report().recenter_commands == 2 && tuner.offset_hz() == 6260. &&
            tuner.settling() && !tuner.report().confirmed,
            "Matrix automatic tuner could not keep a continuing burst inside the tracked carrier envelope");
}

void automatic_eme_tuning_from_outside_capture() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const LinkInputs link{.transmit_dbm = 30. + 10. * std::log10(1500.), .path_loss_db = 186.,
        .noise_dbm_hz = -178., .shift_hz = 5.8e9, .shift_oscillator = "cb-ssb", .spread = "eme-focused"};
    constexpr Profile geometry{.address_mode = AddressMode::utc};
    const auto plan = plan_link(link, geometry);
    require(plan.fits && plan.requires_automatic_tuning && plan.recommended_lead_in_repeats == 1 &&
            plan.profile.wide_eme_capture && plan.profile.cells_per_tone == wide_eme_coarse_hold &&
            std::abs(plan.uncompensated_rf_error_hz - 232000.) < 1.e-8 &&
            plan_search_for_profile(link, plan.profile).carrier_radius_hz == plan.search.carrier_radius_hz,
            "Matrix did not select the bounded automatic tuning plan for the full CB-class uncertainty");
    auto search = plan.search;
    search.compute = Compute::cpu;
    search.workers = 4;
    search.quiet_slots = 1;
    search.keep_detector = search.keep_tone_scope = false;
    constexpr std::array<std::uint16_t, 2> payload{341, 659};
    const auto train = acquisition_train(payload, plan.recommended_lead_in_repeats, search.quiet_slots);
    constexpr std::size_t lead_in_words = 9;
    const auto omit = acquisition_words().size() - lead_in_words;
    const auto sequence = std::span(train).subspan(omit);
    require(plan.estimated_tuning_seconds + plan.word_seconds < lead_in_words * plan.word_seconds,
            "Matrix test clipped the lead-in before its quoted sweep and keyed confirmation could finish");
    const auto full_opening = utc_data_start_at_or_after(UtcTime{1'800'000'000s}, plan.profile.utc_opening_period());
    const auto suffix_opening = full_opening + static_cast<std::int64_t>(omit) * plan.profile.utc_slot();
    const auto address = [&](std::size_t index) {
        return utc_transmit_word_address(plan.profile, full_opening, omit + index);
    };
    const auto key = datapump::Crypto::amateur();
    const auto run = [&](std::uint64_t seed, int sign, bool wrong_key) {
        Simulation channel{.block_en0_db = plan.block_en0_db, .seed = seed, .arrival_seconds = .137};
        apply_declared_simulation(channel, plan);
        channel.scheduled_data_utc = suffix_opening;
        channel.capture_clock_offset = 2560ms;
        if (!wrong_key) channel.inter_message_quiet_slots = search.quiet_slots;
        channel.automatic_tuning = true;
        channel.wrong_key_control = wrong_key;
        // The negative offset is found early in the scan. Four words allow
        // keyed scoring and its watchdog without replaying a full lead-in.
        const auto words = wrong_key ? sequence.first(4) : sequence;
        std::optional<SimulationTuningReport> tuning;
        std::optional<SimulationOscillatorReport> oscillators;
        std::vector<Receipt> decisions;
        const auto processing = simulate(plan.profile, key, search, words, channel, [&](SessionUpdate update) {
            if (update.tuning) tuning = std::move(update.tuning);
            if (update.oscillators) oscillators = std::move(update.oscillators);
            for (auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                    decisions.push_back(std::move(receipt));
            }
        });
        if (!tuning || !oscillators)
            throw std::runtime_error("Matrix did not report both simulated tuning and the physical oscillator offset");
        std::cout << "Matrix EME tuning seed " << seed << (wrong_key ? " wrong key" : "")
                  << ": " << tuning->commands << " commands, dial " << tuning->offset_hz
                  << " Hz, RF " << oscillators->minimum_rf_hz << " to " << oscillators->maximum_rf_hz
                  << " Hz, confirmed at sample " << tuning->confirmed_sample << ", " << decisions.size()
                  << " DATA and closure receipts\n";
        require(oscillators->rf_bound_ppm == 40. && oscillators->observed_samples == processing.received &&
                (sign > 0 ? oscillators->minimum_rf_hz > 150000. : oscillators->maximum_rf_hz < -150000.) &&
                tuning->commands > 1 && tuning->skipped_samples > 0 && tuning->input_gaps > 0 &&
                tuning->input_gaps == processing.input_gaps,
                "Matrix simulated a centered oscillator or lost physical accounting for tuner gaps");
        if (wrong_key) {
            require(processing.cpu.assignments > 0 && !tuning->confirmed && decisions.empty(),
                    "Matrix confirmed an unrelated key or treated a settling gap as a quiet closure");
            return;
        }
        require(tuning->confirmed && tuning->confirmed_sample > tuning->skipped_samples &&
                tuning->confirmed_sample < lead_in_words * plan.profile.block_samples() &&
                std::max(std::abs(oscillators->minimum_rf_hz - tuning->offset_hz),
                         std::abs(oscillators->maximum_rf_hz - tuning->offset_hz)) < search.carrier_radius_hz,
                "Matrix did not center and confirm the detected RF carrier during the lead-in");
        const auto first_data = std::ranges::find_if(decisions, [](const Receipt& receipt) {
            return receipt.decision == Decision::data;
        });
        require(first_data != decisions.end() && first_data->ordinal >= address(0) &&
                first_data->ordinal < address(lead_in_words) &&
                std::ranges::count_if(decisions, [&](const Receipt& receipt) {
                    return receipt.decision == Decision::complete && receipt.ordinal == address(lead_in_words);
                }) == 1,
                "Matrix did not decode the lead-in and close it at its own physically quiet UTC address");
        for (const auto& receipt : decisions) {
            if (receipt.ordinal >= address(lead_in_words)) break;
            bool matched = false;
            for (std::size_t slot = 0; slot < lead_in_words; ++slot)
                matched |= receipt.ordinal == address(slot) && receipt.payload == sequence[slot];
            require(receipt.decision == Decision::data && matched,
                    "Matrix admitted an altered lead-in DATA word before the physical closure");
        }
        const auto first_payload = std::ranges::find_if(decisions, [&](const Receipt& receipt) {
            return receipt.ordinal >= address(lead_in_words + search.quiet_slots);
        });
        require(decisions.end() - first_payload == 3 &&
                first_payload[0].decision == Decision::data && first_payload[0].payload == payload[0] &&
                first_payload[0].ordinal == address(lead_in_words + search.quiet_slots) &&
                first_payload[1].decision == Decision::data && first_payload[1].payload == payload[1] &&
                first_payload[1].ordinal == address(lead_in_words + search.quiet_slots + 1) &&
                first_payload[2].decision == Decision::complete && first_payload[2].ordinal == address(sequence.size()),
                "Matrix tuned reception did not recover the independent payload and its exact physical UTC closure");
    };
    // Fixed oscillator/propagation draws exercise both sides of the initial IF.
    // Every invocation still gets fresh background noise from the simulator.
    run(58, -1, false);
    run(1, 1, false);
    run(58, -1, true);
}

void automatic_flat_word_respects_reserve_and_search_work() {
    using namespace datapump::matrix;
    const LinkInputs acoustic{.transmit_dbm = 30., .path_loss_db = 4.21, .noise_dbm_hz = -73.5,
        .reserve_db = 20., .shift_oscillator = "crystal", .spread = "none",
        .oscillator_environment = OscillatorEnvironment::verified_lock};
    constexpr Profile utc{.address_mode = AddressMode::utc};
    const auto ordinary = plan_link(acoustic, utc, Waveform::fast_62);
    require(ordinary.fits && ordinary.profile.waveform == Waveform::fast_62 && ordinary.profile.copies == 1 &&
                ordinary.profile.cells_per_tone == 1 && ordinary.word_seconds == .512 &&
                ordinary.margin_db >= acoustic.reserve_db && ordinary.search.clock_trial_ppm == 0. &&
                ordinary.declared_clock_error_ppm == 100. && ordinary.estimated_receiver_work <= 1.,
            "Matrix lost the ordinary half-second flat reference");
    const auto fast = plan_link(acoustic, utc);
    require(fast.fits && fast.profile.coded_mfsk && fast.profile.mfsk_interleave_depth() >= 5 &&
                fast.profile.copies == 1 && fast.profile.cells_per_tone == 1 &&
                fast.word_seconds == ordinary.word_seconds && fast.tx_joules_per_bit <= ordinary.tx_joules_per_bit &&
                fast.margin_db >= ordinary.margin_db && fast.search.clock_trial_ppm == 100. &&
                fast.declared_clock_error_ppm == 100. && fast.estimated_receiver_work <= ordinary.estimated_receiver_work,
            "Matrix missed equal-airtime flat page interleaving within the receive and energy budgets");

    constexpr Profile previous{.copies = 4, .address_mode = AddressMode::utc, .waveform = Waveform::wide_125};
    const auto peer = plan_link(acoustic, previous);
    require(peer.fits && peer.profile.coded_mfsk && peer.profile.waveform == fast.profile.waveform &&
                peer.profile.mfsk_interleave_depth() == fast.profile.mfsk_interleave_depth() &&
                peer.word_seconds == fast.word_seconds &&
                peer.profile.utc_opening_period() == fast.profile.utc_opening_period() &&
                peer.profile.utc_key_slot() == fast.profile.utc_key_slot(),
            "Matrix peers disagreed on the automatic fast flat waveform or its UTC calendar");

    auto boundary = acoustic;
    boundary.path_loss_db += ordinary.margin_db - acoustic.reserve_db + .1;
    const auto ordinary_limited = plan_link(boundary, utc, Waveform::fast_62);
    const auto alternate = plan_link(boundary, utc);
    require(ordinary_limited.word_seconds > ordinary.word_seconds &&
                alternate.fits && alternate.profile.coded_mfsk && alternate.margin_db >= acoustic.reserve_db &&
                alternate.word_seconds == fast.word_seconds,
            "Matrix lost the independent MFSK alternative when the ordinary half-second word ran out of reserve");
    boundary.path_loss_db += alternate.margin_db - acoustic.reserve_db + .1;
    const auto reserve_limited = plan_link(boundary, utc);
    require(reserve_limited.fits && reserve_limited.profile.waveform != Waveform::fast_62 &&
                reserve_limited.margin_db >= acoustic.reserve_db && reserve_limited.word_seconds > fast.word_seconds,
            "Matrix used the half-second flat word with too little energy reserve");

    boundary = acoustic;
    boundary.drift_hz_per_second = .1;
    const auto work_limited = plan_link(boundary, utc);
    require(work_limited.fits && work_limited.profile.waveform != Waveform::fast_62 &&
                work_limited.search.drift_trial_hz_per_second > 0.,
            "Matrix promoted the half-second waveform when it required affine drift trials");

    boundary = acoustic;
    boundary.spread = "hf-midlatitude-moderate";
    boundary.baseband_oscillator = "off";
    const auto spread_limited = plan_link(boundary, utc);
    require(spread_limited.fits && spread_limited.profile.coded_mfsk && spread_limited.word_seconds == .512 &&
                spread_limited.search.clock_trial_ppm == 0. && spread_limited.doppler_hz > 0.,
            "Matrix lost the short coded waveform on a dispersed link with a nominal clock trial");
}

void utc_calendar_reacquires_from_capture() {
    using namespace datapump::matrix;
    using namespace std::chrono;
    const auto key = datapump::Crypto::amateur();
    constexpr UtcTime fixture_epoch{seconds{1'700'000'000}};
    Search search;
    search.compute = Compute::cpu;
    search.workers = 2;
    search.carrier_radius_hz = 0;
    search.keep_detector = false;
    search.spread = false;
    const ClockSync stress{{.010, .010, 0}, .070};
    const auto ingress = stress.window(), physical = stress.window(.012);
    require(abs(ingress.earliest + 25ms) <= 1ns && abs(ingress.latest - 165ms) <= 1ns &&
            abs(physical.earliest + 37ms) <= 1ns && abs(physical.latest - 107ms) <= 1ns &&
            ClockSync{{0,0,0},0}.window() == UtcArrivalWindow{0ns,0ns} &&
            ClockSync{{10,0,0},0}.window() == UtcArrivalWindow{} &&
            ClockSync{{0,0,0},60}.window() == UtcArrivalWindow{54s,66s} &&
            ClockSync{{0,0,0},6}.window() == UtcArrivalWindow{0s,12s},
            "Matrix clock guidance lost the station, propagation or provider uncertainty bounds");
    require(stress.simulated_offset(8) != stress.simulated_offset(9) &&
            stress.simulated_offset(8) >= ingress.earliest && stress.simulated_offset(8) <= ingress.latest,
            "Matrix clock simulation did not vary the capture date inside its declared bounds");

    struct Fixture {
        Profile profile;
        nanoseconds opening_period;
        std::uint64_t step;
    };
    constexpr std::array fixtures{
        Fixture{Profile{.copies = 1, .address_mode = AddressMode::utc}, 2s, 1},
        Fixture{Profile{.copies = 1, .hopping = true, .address_mode = AddressMode::utc}, 2s, 1},
        Fixture{Profile{.copies = 4, .address_mode = AddressMode::utc, .waveform = Waveform::fast_31}, 2048ms, 2},
        Fixture{Profile{.copies = 3, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62}, 1536ms, 1},
    };
    for (const auto& fixture : fixtures) {
        const auto& profile = fixture.profile;
        const auto block = profile.block_samples();
        const auto slot = profile.utc_slot();
        const auto key_slot = profile.utc_key_slot();
        const auto opening_period = profile.utc_opening_period();
        const auto first_data_utc = utc_data_start_at_or_after(fixture_epoch + 1ns, opening_period);
        const bool uniform = profile.utc_uniform_calendar();
        const auto iq_duration = [&](std::size_t samples) {
            return nanoseconds(std::int64_t(samples) * (1'000'000'000 / profile.iq_rate()));
        };
        const auto start_address = utc_transmit_word_address(profile, first_data_utc, 0);
        require(opening_period == fixture.opening_period && profile.address_step() == fixture.step &&
                    (!uniform || profile.utc_exact_calendar()) &&
                    slot == iq_duration(block) && key_slot <= slot && slot % key_slot == 0ns &&
                    first_data_utc.time_since_epoch() % opening_period == 0ns &&
                    (first_data_utc.time_since_epoch() % key_slot == 0ns) == uniform &&
                    (!uniform || opening_period % key_slot == 0ns) &&
                    profile.address_step() == std::uint64_t(slot / key_slot) &&
                    start_address == std::uint64_t(first_data_utc.time_since_epoch() / key_slot),
                "UTC Matrix key cadence did not match its physical launch and word duration");
        // The physical arrival is off the timing lattice in a later ready
        // group. The capture date is unrelated to the test host clock.
        constexpr std::size_t lead = 16 * (cell_samples / 8) + 33;
        const auto make_input = [&](UtcTime opening, std::span<const std::uint16_t> payloads,
                                    bool with_quiet, std::size_t first_word = 0) {
            using namespace datapump::background_noise;
            std::vector<Sample> input(lead + (payloads.size() + with_quiet) * block + 2 * cell_samples);
            Generator noise({.mode = Mode::RelativeWatts, .value = .005,
                .reference_mean_square = 1., .reference_watts = 1.});
            for (auto& iq : input) {
                const auto draw = noise.gaussian_complex();
                iq = {float(draw.real()), float(draw.imag())};
            }
            for (std::size_t i = 0; i < payloads.size(); ++i) {
                const auto word = first_word + i;
                const auto schedule = word == 0 && !uniform
                    ? make_utc_opening_schedule(profile, key, utc_opening_address(opening, opening_period))
                    : make_schedule(profile, key, utc_transmit_word_address(profile, opening, word));
                const auto waveform = modulate(profile, schedule, payloads[i]);
                for (std::size_t n = 0; n < waveform.size(); ++n) input[lead + i * block + n] += waveform[n];
            }
            return input;
        };
        const auto accept = [&](const std::vector<Receipt>& receipts, UtcTime opening,
                                std::span<const std::uint16_t> words, std::size_t first_word = 0,
                                bool acquired = true) {
            const auto first = utc_transmit_word_address(profile, opening, first_word);
            if (receipts.size() != words.size() + 1) {
                std::string failure = std::string(profile.hopping ? "Hopping" : waveform_id(profile.waveform)) +
                    " UTC Matrix expected " + std::to_string(words.size()) + " DATA and one quiet at address " +
                    std::to_string(first) + ", received " + std::to_string(receipts.size()) + " decisions";
                for (const auto& receipt : receipts)
                    failure += " [" + std::to_string(int(receipt.decision)) + " at " +
                        std::to_string(receipt.ordinal) + ", sample " + std::to_string(receipt.first_sample) + "]";
                throw std::runtime_error(failure);
            }
            for (std::size_t i = 0; i < words.size(); ++i) {
                const auto address = utc_transmit_word_address(profile, opening, first_word + i);
                require(receipts[i].decision == Decision::data && receipts[i].payload == words[i] &&
                        receipts[i].ordinal == address && receipts[i].address_step == profile.address_step() &&
                        receipts[i].acquired == (i == 0 && acquired),
                        "UTC Matrix did not recover the independent DATA address and cadence");
            }
            const auto quiet = utc_transmit_word_address(profile, opening, first_word + words.size());
            require(receipts.back().decision == Decision::complete && receipts.back().ordinal == quiet &&
                    receipts.back().address_step == profile.address_step(),
                    "UTC Matrix did not complete on the next physical quiet opportunity");
        };

        const std::array<std::uint16_t, 2> words{323, 901};
        auto input = make_input(first_data_utc, words, true);
        auto configured = search;
        configured.configured_start = true;
        configured.first_ordinal = start_address;
        configured.configured_utc_opening = utc_opening_address(first_data_utc, opening_period);
        Receiver batched(profile, key, configured);
        batched.set_capture_utc(first_data_utc);
        accept(batched.push(std::span(input).subspan(lead)), first_data_utc, words, 0, false);
        require(batched.processing().coarse_groups_batched == 2,
                "Configured UTC Matrix did not batch its opening and first continuation together");

        const auto positive_clock = first_data_utc + utc_search_radius - iq_duration(lead);
        Receiver receiver(profile, key, search);
        receiver.set_capture_utc(positive_clock);
        constexpr std::size_t split = 6013;
        auto receipts = receiver.push(std::span(input).first(split));
        require(receipts.empty(), "UTC time alone established a DATA alignment");
        receiver.set_capture_utc(positive_clock + iq_duration(split));
        auto tail = receiver.push(std::span(input).subspan(split));
        receipts.insert(receipts.end(), std::make_move_iterator(tail.begin()), std::make_move_iterator(tail.end()));
        accept(receipts, first_data_utc, words);

        // A new process begins with the second word and an opposite clock
        // error. Its capture is the same transmitted suffix, with no history.
        const auto suffix_samples = std::span(input).subspan(block);
        const auto suffix_data_utc = first_data_utc + slot;
        require(utc_transmit_word_address(profile, first_data_utc, 1) == start_address + profile.address_step() &&
                    (slot % opening_period == 0ns) == (suffix_data_utc.time_since_epoch() % opening_period == 0ns),
                "UTC Matrix suffix did not follow the physical DATA cadence");
        const auto suffix_utc = suffix_data_utc - iq_duration(lead);
        Receiver restarted(profile, key, search);
        restarted.set_capture_utc(suffix_utc - utc_search_radius);
        const auto suffix_result = restarted.push(suffix_samples);
        Receiver centered(profile, key, search);
        centered.set_capture_utc(suffix_utc);
        const auto centered_result = centered.push(suffix_samples);
        accept(centered_result, first_data_utc, std::span(words).last(1), 1);
        accept(suffix_result, first_data_utc, std::span(words).last(1), 1);
        // Use the identical noisy IQ for a narrow, asymmetric EME search.
        // Its date must allow cold entry without manufacturing quiet on
        // the many apertures between legal start instants.
        auto guided = search;
        guided.clock_sync = ClockSync{{.010, .010, 2.564}, .070};
        Receiver timed(profile, key, guided);
        timed.set_capture_utc(suffix_utc + 2564ms + 165ms);
        accept(timed.push(suffix_samples), first_data_utc, std::span(words).last(1), 1);
        require(timed.processing().cpu.units < centered.processing().cpu.units,
                "Clock guidance did not reduce UTC scoring work on the matched capture");
        Receiver early(profile, key, guided);
        early.set_capture_utc(first_data_utc - iq_duration(lead) + 2564ms - 37ms, .012);
        accept(early.push(input), first_data_utc, words);
        if (uniform) {
            guided.clock_sync = ClockSync{{0,0,0},0};
            Receiver off_grid(profile, key, guided);
            off_grid.set_capture_utc(suffix_utc + key_slot / 2);
            require(off_grid.push(suffix_samples).empty(), "A precise but incompatible UTC date admitted the wrong launch");
        }
        const auto offset_fit = std::int64_t(suffix_result.front().first_sample);
        const auto centered_fit = std::int64_t(centered_result.front().first_sample);
        require(std::abs(offset_fit - centered_fit) <= 4,
                "UTC offset changed the arrival fit for identical captured samples");
        if (uniform) {
            // A receiver without the original opening time still follows the
            // exact wire increment, even when it skips multiple key buckets.
            constexpr std::size_t skipped = 5;
            const auto late_data_utc = first_data_utc + skipped * slot;
            const auto late = utc_transmit_word_address(profile, first_data_utc, skipped);
            require(utc_transmit_word_address(profile, first_data_utc, skipped + 1) == late + fixture.step,
                    "UTC Matrix late-join fixture lost its exact wire increment");
            const auto late_input = make_input(first_data_utc, words, true, skipped);
            Receiver cold(profile, key, search);
            cold.set_capture_utc(late_data_utc - utc_search_radius - iq_duration(lead));
            accept(cold.push(late_input), first_data_utc, words, skipped);

            // The exact increment also applies to a configured comparison
            // that knows q but lacks the opening index.
            auto known_suffix = search;
            known_suffix.configured_start = true;
            known_suffix.first_ordinal = late;
            Receiver fixed(profile, key, known_suffix);
            fixed.set_capture_utc(late_data_utc);
            accept(fixed.push(std::span(late_input).subspan(lead)), first_data_utc, words, skipped, false);
        }

        const auto later_data_utc = utc_data_start_at_or_after(first_data_utc + 400 * slot, opening_period);
        const std::array<std::uint16_t, 1> different{887};
        auto unrelated = make_input(later_data_utc, different, true);
        receiver.discontinuity();
        receiver.set_capture_utc(later_data_utc - iq_duration(lead));
        accept(receiver.push(unrelated), later_data_utc, different);

        if (!profile.hopping && profile.waveform == Waveform::standard) {
            Receiver interrupted(profile, key, search);
            interrupted.set_capture_utc(positive_clock);
            auto partial = make_input(first_data_utc, std::span(words).first(1), false);
            const auto open = interrupted.push(partial);
            require(open.size() == 1 && open.front().decision == Decision::data,
                    "UTC interruption fixture did not start an incomplete message");
            interrupted.discontinuity();
            interrupted.set_capture_utc(later_data_utc - iq_duration(lead));
            accept(interrupted.push(unrelated), later_data_utc, different);
        }
    }
}

void coarse_group_ordering() {
    using namespace datapump::matrix;
    namespace noise = datapump::background_noise;
    const auto key = datapump::Crypto::amateur();
    const auto make_capture = [](std::size_t samples) {
        std::vector<Sample> input(samples);
        noise::Generator background({.mode = noise::Mode::RelativeWatts, .value = .02,
            .reference_mean_square = 1., .reference_watts = 1.});
        for (auto& sample : input) {
            const auto value = background.gaussian_complex();
            sample = {float(value.real()), float(value.imag())};
        }
        return input;
    };
    const auto place_word = [&](const Profile& profile, std::span<Sample> input, std::size_t start,
                                std::uint64_t ordinal, std::uint16_t payload) {
        const auto signal = modulate(profile, make_schedule(profile, key, ordinal), payload);
        for (std::size_t i = 0; i < signal.size(); ++i) input[start + i] += signal[i];
    };
    struct Run {
        std::vector<Receipt> receipts;
        Processing stats;
    };
    const auto receive = [&](const Profile& profile, Search search, std::span<const Sample> input,
                             bool batching, std::size_t split = 0) {
        search.coarse_group_batching = batching;
        Receiver receiver(profile, key, search);
        auto receipts = receiver.push(input.first(split));
        for (auto& receipt : receiver.push(input.subspan(split))) receipts.push_back(std::move(receipt));
        return Run{std::move(receipts), receiver.processing()};
    };
    const auto same_row = [](const DetectorRow& a, const DetectorRow& b) {
        return std::tie(a.power_db, a.evidence, a.position, a.raw_phase, a.corrected_phase) ==
               std::tie(b.power_db, b.evidence, b.position, b.raw_phase, b.corrected_phase);
    };
    const auto same_receipt = [&](const Receipt& a, const Receipt& b) {
        const auto metadata = [](const Receipt& r) {
            return std::tie(r.decision, r.payload, r.ordinal, r.first_sample, r.score_first_sample,
                r.scored_through, r.carrier_hz, r.clock_ppm, r.drift_hz_per_second, r.score, r.cutoff,
                r.spread, r.coherent_window, r.statistical, r.helper_aided, r.nominal_shift_hz,
                r.scope_first_sample, r.scope_sample_count, r.scope_iq, r.scope_carrier_hz);
        };
        require(metadata(a) == metadata(b), "Matrix grouping changed a public receipt");
        require(std::ranges::equal(a.detector, b.detector, same_row) &&
                a.alternate.has_value() == b.alternate.has_value(),
                "Matrix grouping changed the scored detector grid");
        if (a.alternate) {
            const auto track = [](const DetectorTrack& r) {
                return std::tie(r.first_sample, r.carrier_hz, r.clock_ppm, r.drift_hz_per_second,
                    r.score, r.cutoff, r.coherent_window, r.statistical, r.helper_aided);
            };
            require(track(*a.alternate) == track(*b.alternate) &&
                    std::ranges::equal(a.alternate->rows, b.alternate->rows, same_row),
                    "Matrix grouping changed the independent detector track");
        }
        const auto same_tone = [](const ScopeTone& x, const ScopeTone& y) {
            const auto presentation = [](const ScopeTone& tone) {
                return std::tie(tone.first_sample, tone.end_sample, tone.slot, tone.position,
                    tone.iq, tone.phase_correction, tone.phase_alignment_verified,
                    tone.if_timebase.spacing_samples, tone.if_sample_stride, tone.if_samples);
            };
            const auto same_optional_float = [](float m, float n) { return m == n || (std::isnan(m) && std::isnan(n)); };
            return presentation(x) == presentation(y) && same_optional_float(x.coherence, y.coherence) &&
                same_optional_float(x.expected_phase, y.expected_phase) &&
                std::ranges::equal(x.impulses, y.impulses, [](const auto& m, const auto& n) {
                    return m.sample_offset == n.sample_offset && m.crest == n.crest;
                });
        };
        require(std::ranges::equal(a.scope_tones, b.scope_tones, same_tone),
                "Matrix grouping shifted or changed the decoded tone scope");
    };
    const auto same_run = [&](const Run& a, const Run& b) {
        require(a.receipts.size() == b.receipts.size(), "Matrix grouping changed the public receipt count");
        for (std::size_t i = 0; i < a.receipts.size(); ++i) same_receipt(a.receipts[i], b.receipts[i]);
        require(a.stats.scored_through == b.stats.scored_through &&
                a.stats.energy_maximum == b.stats.energy_maximum &&
                a.stats.coherent_maximum == b.stats.coherent_maximum &&
                a.stats.input_gaps == b.stats.input_gaps,
                "Matrix grouping changed committed receive coverage or evidence");
    };
    Search search;
    search.compute = Compute::cpu;
    search.workers = 2;
    search.first_ordinal = 23;
    search.ordinal_count = 1;
    search.carrier_radius_hz = 0;
    search.keep_tone_scope = true;
    search.energy_cutoff = 10;
    search.coherent_cutoff = 25;
    search.configured_start = true;
    Profile profile;
    profile.copies = 1;
    for (const unsigned quiet_slots : {1u, 2u}) {
        // The longer held profile exercises configured batching beyond two
        // shortest-profile blocks in one input chunk.
        profile.cells_per_tone = quiet_slots;
        const auto block = profile.block_samples();
        search.quiet_slots = quiet_slots;
        auto input = make_capture((2 + quiet_slots) * block);
        place_word(profile, input, 0, search.first_ordinal, 173);
        place_word(profile, input, block, search.first_ordinal + 1, 991);
        const auto serial = receive(profile, search, input, false);
        const auto pooled = receive(profile, search, input, true);
        const auto partitioned = receive(profile, search, input, true, block + cell_samples);
        require(pooled.stats.coarse_groups_batched >= 2 && pooled.stats.coarse_groups_discarded == 0 &&
                serial.stats.coarse_groups_batched == 0,
                "Matrix configured fixture did not score two distinct ordinals in a batch");
        require(pooled.receipts.size() == 2 + quiet_slots &&
                pooled.receipts[0].decision == Decision::data && pooled.receipts[0].payload == 173 &&
                pooled.receipts[1].decision == Decision::data && pooled.receipts[1].payload == 991 &&
                pooled.receipts.back().decision == Decision::complete &&
                pooled.receipts.back().ordinal == search.first_ordinal + 1 + quiet_slots &&
                pooled.receipts.back().scored_through == input.size(),
                "Matrix configured batch did not preserve ordered DATA and physical completion");
        if (quiet_slots == 2)
            require(pooled.receipts[2].decision == Decision::quiet,
                    "Matrix configured batch completed before the second quiet slot");
        require(!pooled.receipts[1].scope_tones.empty(), "Matrix configured fixture skipped tone diagnostics");
        same_run(serial, pooled);
        same_run(serial, partitioned);

        if (quiet_slots == 1) {
            input.resize(block + cell_samples + 1);
            input[block] = {std::numeric_limits<float>::quiet_NaN(), 0};
            const auto broken = receive(profile, search, input, true);
            same_run(receive(profile, search, input, false), broken);
            require(broken.stats.input_gaps == 1 && broken.stats.coarse_groups_batched == 0 &&
                    broken.receipts.size() == 2 && broken.receipts.back().decision == Decision::uncertain &&
                    broken.receipts.back().first_sample == block &&
                    broken.stats.scored_through == block,
                    "Matrix scored a configured group across a physical gap");
        }
    }

    profile.cells_per_tone = 1;
    search.configured_start = false;
    search.quiet_slots = 1;
    search.acquisition_window_samples = 4 * cell_samples;
    const auto block = profile.block_samples();
    constexpr auto onset = cell_samples;
    auto input = make_capture(onset + 2 * block + 2 * cell_samples);
    place_word(profile, input, onset, search.first_ordinal, 42);
    const auto serial = receive(profile, search, input, false);
    const auto pooled = receive(profile, search, input, true);
    require(pooled.stats.coarse_groups_batched == 2 && pooled.stats.coarse_groups_discarded == 1 &&
            pooled.receipts.size() == 2 && pooled.receipts.front().decision == Decision::data &&
            pooled.receipts.front().payload == 42 && pooled.receipts.back().decision == Decision::complete,
            "Matrix did not discard later blind scoring after earlier DATA changed the calendar");
    same_run(serial, pooled);
}

void receive_partition_invariance() {
    using namespace datapump::matrix;
    Profile profile;
    profile.copies = 1;
    Search search;
    require(Search{}.quiet_slots == default_quiet_slots && default_quiet_slots == 1,
            "Matrix default quiet-slot count is not one");
    search.ordinal_count = 1;
    search.quiet_slots = 2;
    search.carrier_radius_hz = 0;
    search.workers = 1;
    search.compute = Compute::cpu;
    search.spread = false;
    const auto key = datapump::Crypto::amateur();
    const auto signal = modulate(profile, make_schedule(profile, key, 0), 42);
    constexpr std::size_t onset = 980;
    const auto boundary = signal.size() + 15 * 64 + profile.tone_samples();

    const auto capture = [&](float sigma) {
        std::vector<Sample> input(onset + 3 * signal.size() + 1024);
        std::mt19937 engine(173);
        std::normal_distribution<float> noise(0, sigma);
        for (auto& sample : input) sample = {noise(engine), noise(engine)};
        for (std::size_t i = 0; i < signal.size(); ++i) input[onset + i] += signal[i];
        return input;
    };
    const auto run = [&](std::span<const Sample> input, std::size_t split) {
        Receiver receiver(profile, key, search);
        auto receipts = receiver.push(input.first(split));
        auto later = receiver.push(input.subspan(split));
        for (auto& receipt : later) receipts.push_back(std::move(receipt));
        return receipts;
    };
    const auto check_complete = [](const auto& receipts) {
        require(receipts.size() == 3, "Matrix produced an extra or missing public block");
        require(receipts[0].decision == Decision::data && receipts[0].payload == 42,
                "Matrix did not acquire the intended strong or noisy word");
        require(receipts[1].decision == Decision::quiet && receipts[2].decision == Decision::complete,
                "Matrix misinterpreted trailing quiet after DATA");
    };

    const auto strong = capture(.125f);
    check_complete(run(strong, strong.size()));
    auto one_quiet_search = search;
    one_quiet_search.quiet_slots = default_quiet_slots;
    Receiver one_quiet_receiver(profile, key, one_quiet_search);
    const auto one_quiet_receipts = one_quiet_receiver.push(strong);
    require(one_quiet_receipts.size() >= 2 &&
            one_quiet_receipts[0].decision == Decision::data &&
            one_quiet_receipts[1].decision == Decision::complete,
            "Matrix one-slot completion did not report immediately after the first scored quiet block");
    auto noisy = capture(3.f);
    const auto unified = run(noisy, noisy.size());
    const auto divided = run(noisy, boundary);
    check_complete(unified);
    check_complete(divided);
    for (std::size_t i = 0; i < unified.size(); ++i)
        require(unified[i].first_sample == divided[i].first_sample &&
                unified[i].scored_through == divided[i].scored_through &&
                unified[i].scope_iq == divided[i].scope_iq,
                "Matrix changed a scored aperture when input chunking changed");
    const auto& scope = unified[0];
    require(scope.scope_iq.size() == std::min<std::size_t>(512, profile.block_samples()) &&
            scope.scope_sample_count == profile.block_samples() && scope.scope_first_sample == scope.first_sample,
            "Matrix scope did not retain a bounded overview of the scored DATA word");
    const auto captured_word=std::span(noisy).subspan(scope.scope_first_sample,scope.scope_sample_count);
    for(std::size_t bin=0;bin<scope.scope_iq.size();++bin) {
        const auto first=bin*captured_word.size()/scope.scope_iq.size();
        const auto last=(bin+1)*captured_word.size()/scope.scope_iq.size();
        float imin=std::numeric_limits<float>::infinity(),imax=-imin;
        float qmin=std::numeric_limits<float>::infinity(),qmax=-qmin;
        for(const auto& sample:captured_word.subspan(first,last-first)) {
            imin=std::min(imin,sample.real());imax=std::max(imax,sample.real());
            qmin=std::min(qmin,sample.imag());qmax=std::max(qmax,sample.imag());
        }
        const auto& actual=scope.scope_iq[bin];
        require(actual.i_min==imin&&actual.i_max==imax&&actual.q_min==qmin&&actual.q_max==qmax,
                "Matrix scope overview lost an observed within-bin I/Q extremum");
    }

    std::array<std::uint8_t, 64> serpent{}, aes{};
    serpent.fill(0x5a);
    aes.fill(0x93);
    const auto wrong_key = datapump::Crypto::from_independent_roots(serpent, aes);
    const std::array<std::optional<float>, 3> covariance_widths{std::nullopt, .5f, 100.f};
    for (const auto width : covariance_widths) {
        auto wrong_search = search;
        wrong_search.diffuse_covariance_hz = width;
        wrong_search.acquisition_window_samples = 1280;
        if (width) {
            Receiver matched_receiver(profile, key, wrong_search);
            check_complete(matched_receiver.push(strong));
        }
        Receiver wrong_receiver(profile, wrong_key, wrong_search);
        for (const auto& receipt : wrong_receiver.push(strong)) {
            if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                throw std::runtime_error("Matrix admitted a high-power word with an unrelated key at " +
                    std::to_string(receipt.first_sample) + " samples, score " + std::to_string(receipt.score) +
                    ", covariance width " + std::to_string(width.value_or(-1)));
        }
    }

    noisy[boundary + 17] = {std::numeric_limits<float>::quiet_NaN(), 0};
    const auto broken = run(noisy, noisy.size());
    require(broken.size() >= 2 && broken[0].payload == 42 &&
            broken[1].decision == Decision::uncertain && broken[1].first_sample == boundary + 17,
            "Matrix lost an earlier decision when later input was invalid");
    for (const auto& receipt : broken)
        require(receipt.decision != Decision::complete, "Matrix counted across an unobserved interval");
}

void scope_timebase_scales_with_frequency_spacing() {
    using namespace datapump::matrix;
    // A pilot 40 times the wanted amplitude must not dominate the red
    // trace. The measured phase and amplitude are independent of blue.
    {
        constexpr auto n = Profile::mfsk_look_samples;
        ScopeTone tone{.first_sample=37, .end_sample=37+n, .position=-first_bin,
                       .if_timebase=ScopeTimebase{n,8000}};
        constexpr Sample signal{.3f,-.4f};
        std::array<Sample,n> samples;
        for (unsigned i=0; i<n; ++i)
            samples[i]=signal+Sample(std::polar(20.,2*std::numbers::pi*1250*i/8000));
        detail::project_scope_tone(tone,samples,{.mfsk_excerpt=true});
        require(tone.if_samples.size()==32 && tone.if_bin_end(0)==66,
                "Matrix MFSK trace omitted the physical filter support when scrubbing");
        for (std::size_t i=0; i<tone.if_samples.size(); ++i) {
            const auto cycles=tone.if_timebase.cycles_at(tone.first_sample+tone.if_sample_center(i));
            require(std::abs(tone.if_samples[i]-signal*Sample(std::polar(1.,2*std::numbers::pi*cycles)))<.005f,
                    "Matrix MFSK scope mixed the strong Helper pilot into the DATA trace");
        }
    }
    // Exercise different display timebases with the native projector without
    // creating new on-air profiles. The input is a flat tone at grid center.
    constexpr std::uint32_t nominal_intervals[] = {1024, 511};
    constexpr auto first_sample = std::numeric_limits<std::uint64_t>::max() - 65536;
    for (const auto spacing_samples : nominal_intervals) {
        const auto nominal_stride = spacing_samples == 1024 ? 32U : 15U;
        for (const auto held : {1U, 2U, 32U}) {
            const auto samples = spacing_samples * held;
            const auto expected_stride = held == 32 ? (spacing_samples == 1024 ? 64U : 32U) : nominal_stride;
            ScopeTone tone{.first_sample = first_sample, .end_sample = first_sample + samples,
                           .position = -first_bin, .if_timebase = ScopeTimebase{spacing_samples}};
            const std::vector<Sample> captured(samples, {1, 0});
            detail::project_scope_tone(tone, captured);
            const auto cycles = tone.if_timebase.frequency_hz() * samples / sample_rate;
            require(std::abs(cycles - 2. * held) < 1e-12 && tone.if_sample_stride == expected_stride,
                    "Matrix scope carrier or retained cadence did not scale with nominal tone spacing");
            const auto first_center = expected_stride / 2;
            require(tone.if_samples.size() == 1 + (samples - 1 - first_center) / expected_stride &&
                    tone.if_samples.size() <= 512,
                    "Matrix scope changed its retained point budget or capture timebase");

            // Independently demodulate the triangular filter at the start,
            // middle and end of this tone. Reduce the integer clock before
            // converting to double, including for odd nominal intervals.
            for (const auto bin : {std::size_t{0}, tone.if_samples.size() / 2, tone.if_samples.size() - 1}) {
                const auto center = first_center + bin * expected_stride;
                const auto begin = center - std::min(center, std::size_t(expected_stride - 1));
                const auto end = std::min<std::size_t>(samples, center + expected_stride);
                std::complex<double> expected{};
                double weight_sum = 0;
                for (auto offset = begin; offset < end; ++offset) {
                    const auto cycles_at_sample = 2. * ((first_sample + offset) % spacing_samples) / spacing_samples;
                    const auto weight = double(expected_stride - (offset < center ? center - offset : offset - center));
                    expected += std::polar(weight, 2 * std::numbers::pi * cycles_at_sample);
                    weight_sum += weight;
                }
                require(tone.if_sample_center(bin) == center && tone.if_bin_end(bin) == end &&
                        std::abs(std::complex<double>(tone.if_samples[bin]) - expected / weight_sum) < .0005,
                        "Matrix scope translation or filter support lost the capture-clock phase");
            }
        }
    }
}

// The coherent detector still projects onto a flat oscillator. Synthesize
// its basis independently of burst tapers and transmitter transitions to
// calibrate scope phase and reproduce conditioned noise at a known score.
std::vector<datapump::matrix::Sample> reference_cells(const datapump::matrix::Profile& profile,
                                                     const datapump::matrix::Schedule& schedule,
                                                     std::uint16_t payload) {
    using namespace datapump::matrix;
    std::vector<Sample> data(profile.word_samples(schedule.ordinal));
    for (std::size_t slot = 0; slot < profile.tone_count(); ++slot)
        for (std::size_t j = 0; j < profile.tone_samples(); j += cell_samples)
            detail::long_tone_cell(schedule, payload, slot,
                std::span(data).subspan(profile.tone_offset(slot, schedule.ordinal) + j).first<cell_samples>());
    return data;
}

void narrow_tone_scope() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    Search search;
    search.configured_start = true;
    search.ordinal_count = 1;
    search.carrier_radius_hz = 0;
    search.workers = 1;
    search.compute = Compute::cpu;
    search.spread = false;
    search.keep_tone_scope = true;
    constexpr std::uint16_t payload = 173;
    constexpr unsigned disturbed_slot = 3;
    constexpr unsigned blank_slot = 7;
    constexpr unsigned impulse_slot = 11;
    constexpr unsigned strong_slot = 13;
    constexpr unsigned pulse_slot = 15;
    constexpr unsigned pulse_samples = 8;
    constexpr std::array<Sample, 4> keyed_phases{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
    Profile single;
    single.copies = 1;
    auto held = single;
    held.cells_per_tone = 2;
    auto hopped = single;
    hopped.hopping = true;

    for (const auto& profile : {single, held, hopped}) {
        const auto schedule = make_schedule(profile, key, 0);
        auto samples = reference_cells(profile, schedule, payload);
        const auto channel_phase = std::polar(1.f, .87f);
        for (auto& sample : samples) sample *= channel_phase;
        const auto half = profile.tone_samples() / 2;
        for (auto& sample : std::span(samples).subspan(profile.tone_offset(disturbed_slot) + half, half))
            sample = -sample;
        for (auto& sample : std::span(samples).subspan(profile.tone_offset(blank_slot), profile.tone_samples()))
            sample = {};
        const auto impulse_offset = profile.tone_samples() / 5;
        samples[profile.tone_offset(impulse_slot) + impulse_offset] *= 9.f;
        // Exercise the complete pulse in one short slice and across a slice
        // boundary. The uncorrected in-slice RMS can hide the former.
        const auto pulse_offset = profile.tone_samples() / 4 -
            (profile.hopping ? pulse_samples / 2 : pulse_samples + 5);
        for (auto& sample : std::span(samples).subspan(profile.tone_offset(pulse_slot) + pulse_offset, pulse_samples))
            sample *= 9.f;
        const auto step_offset = 3 * profile.tone_samples() / 4 - 2;
        for (auto& sample : std::span(samples).subspan(profile.tone_offset(strong_slot) + step_offset,
                                                     profile.tone_samples() - step_offset))
            sample *= 8.f;
        samples.resize(2 * profile.block_samples());
        // Zeros leave the coherent branch without a score. Exercise actual
        // scored quiet with a finite noise reference, as reception does.
        std::mt19937 random(173);
        std::normal_distribution<float> noise(0.f, .02f);
        for (auto& sample : std::span(samples).subspan(profile.block_samples()))
            sample = {noise(random), noise(random)};
        Receiver receiver(profile, key, search);
        const auto receipts = receiver.push(samples);
        if (receipts.size() != 2 || receipts[0].payload != payload ||
            receipts[1].decision != Decision::complete || !receipts[1].scope_tones.empty()) {
            std::string actual;
            for (const auto& receipt : receipts)
                actual += " " + std::to_string(int(receipt.decision)) + "/" +
                    (receipt.payload ? std::to_string(*receipt.payload) : "-") + "@" +
                    std::to_string(receipt.first_sample) + " (" + std::to_string(receipt.scope_tones.size()) +
                    " tones; " + std::to_string(receipt.score) + ")";
            throw std::runtime_error("Matrix tone scope changed DATA or quiet closure (hold " +
                std::to_string(profile.cells_per_tone) + ", hop " + std::to_string(profile.hopping) + "):" + actual);
        }
        const auto& receipt = receipts.front();
        const auto word = payload ^ schedule.word_mask;
        require(receipt.scope_tones.size() == profile.tone_count() && receipt.scope_carrier_hz == 0,
                "Matrix did not keep the complete requested admitted tone scope");
        for (const auto& tone : receipt.scope_tones) {
            require(tone.slot < schedule.tones.size() && tone.position == schedule.tones[tone.slot].position[word] &&
                    tone.first_sample == profile.tone_offset(tone.slot) &&
                    tone.end_sample == tone.first_sample + profile.tone_samples(),
                    "Matrix tone scope does not match the selected flat tone geometry");
            const auto phase = keyed_phases[schedule.tones[tone.slot].phase_quarters];
            const auto expected = std::polar(1.f, tone.expected_phase);
            const auto corrected = std::polar(1.f, tone.phase_correction) * channel_phase;
            require(tone.phase_alignment_verified && std::abs(expected - phase) < .001f &&
                    std::abs(corrected - Sample{1, 0}) < .001f,
                    "Matrix scope fitted a per-tone phase or lost the keyed phase");
            unsigned impulsive_slices = 0;
            for (const auto& impulse : tone.impulses) {
                if (impulse.crest == 0) continue;
                ++impulsive_slices;
                const bool in_impulse = tone.slot == impulse_slot && impulse.sample_offset == impulse_offset;
                const bool in_pulse = tone.slot == pulse_slot && impulse.sample_offset >= pulse_offset &&
                    impulse.sample_offset < pulse_offset + pulse_samples;
                require((in_impulse || in_pulse) && impulse.crest > 5,
                        "Matrix tone scope moved or invented a sample peak");
            }
            const auto pulse_peaks = profile.hopping ? 2u : 1u;
            const auto expected_peaks = tone.slot == impulse_slot ? 1u : tone.slot == pulse_slot ? pulse_peaks : 0u;
            require(impulsive_slices == expected_peaks,
                    "Matrix tone scope hid a short burst or flagged a sustained level");
            const auto observed_phase = phase * channel_phase;
            if (tone.slot == blank_slot) {
                require(std::isnan(tone.coherence) && std::ranges::all_of(tone.iq, [](Sample z) { return z == Sample{}; }),
                        "Matrix tone scope invented evidence in a vanished tone");
            } else if (tone.slot == disturbed_slot) {
                require(tone.coherence < .001f && (tone.iq.front() * std::conj(observed_phase)).real() > .55f &&
                        (tone.iq.back() * std::conj(observed_phase)).real() < -.55f,
                        "Matrix tone scope hid a real phase reversal within one tone");
            } else if (tone.slot == strong_slot) {
                require(std::abs(tone.iq.front() - observed_phase) < .0005f && std::abs(tone.iq.back()) > 4.f,
                        "Matrix tone scope lost an observed sustained level change");
            } else if (tone.slot != impulse_slot && tone.slot != pulse_slot) {
                require(tone.coherence > .999f && std::ranges::all_of(tone.iq, [&](Sample measured) {
                            return std::abs(measured - observed_phase) < .0005f;
                        }), "Matrix tone scope removed keyed phase or lost coherent tone power");
            }

            // Check the translated samples against the captured signal
            // itself, including the phase reversal, level changes and peaks.
            // The independent reference keeps IF frequency and sample time
            // fixed when a tone spans two cells or is placed after a hop.
            require(tone.if_timebase.spacing_samples == profile.spacing_interval_samples() &&
                    tone.if_timebase.frequency_hz() == 12.5 && tone.if_sample_stride == 16 &&
                    tone.if_samples.size() == profile.tone_samples() / 16,
                    "Matrix receive scope did not retain samples at the expected physical intervals");
            constexpr auto tau = 2 * std::numbers::pi;
            constexpr auto period = cell_samples / 2;
            constexpr std::size_t stride = 16;
            for (std::size_t bin = 0; bin < tone.if_samples.size(); ++bin) {
                const auto center = bin * stride + stride / 2;
                const auto begin = center - std::min(center, stride - 1);
                const auto end = std::min(profile.tone_samples(), center + stride);
                std::complex<double> translated{};
                double weight_sum = 0;
                for (auto offset = begin; offset < end; ++offset) {
                    const auto sample = tone.first_sample + offset;
                    const auto if_cycles = static_cast<double>(sample % period) / period;
                    const auto tone_cycles = (first_bin + tone.position) * static_cast<double>(offset) /
                        cell_samples;
                    const auto distance = (offset < center ? center - offset : offset - center);
                    const auto weight = static_cast<double>(stride - distance);
                    translated += std::complex<double>(samples[sample]) * std::polar(weight, tau * (if_cycles - tone_cycles));
                    weight_sum += weight;
                }
                require(tone.if_sample_offset(bin) == static_cast<double>(center) && tone.if_bin_end(bin) == end,
                        "Matrix receive scope did not report the capture center and filter support");
                require(std::abs(std::complex<double>(tone.if_samples[bin]) - translated / weight_sum) < .0005,
                        "Matrix receive scope did not preserve the observed waveform at the common IF");
            }
        }
    }

    // The data diagnostic is opt-in and still subordinate to detector capture.
    const auto schedule = make_schedule(single, key, 0);
    const auto signal = reference_cells(single, schedule, payload);
    for (const auto keep_detector : {false, true}) {
        auto without_scope = search;
        without_scope.keep_detector = keep_detector;
        without_scope.keep_tone_scope = !keep_detector;
        Receiver receiver(single, key, without_scope);
        const auto receipts = receiver.push(signal);
        require(receipts.size() == 1 && receipts.front().payload == payload && receipts.front().scope_tones.empty(),
                "Matrix retained tone scope without the requested detector diagnostic");
    }

    // Strong energy at the keyed frequencies still admits this word even
    // when most tones have weak or uncorrelated phase. Keep the ideal keyed
    // phase without correcting the capture unless the word supports alignment.
    constexpr float mixed_channel_angle = .47f;
    for (const auto coherent_tones : {6u, 8u}) {
        auto mixed = signal;
        for (auto& sample : mixed) sample *= std::polar(1.f, mixed_channel_angle);
        for (std::size_t slot = coherent_tones; slot < single.tone_count(); ++slot) {
            auto tone = std::span(mixed).subspan(single.tone_offset(slot), single.tone_samples());
            const auto angle = static_cast<float>(slot % 16) * .33f;
            for (std::size_t i = 0; i < tone.size(); ++i)
                tone[i] *= std::polar(1.f, angle + (i < tone.size() / 2 ? .95f : -.95f));
        }
        Receiver receiver(single, key, search);
        const auto receipts = receiver.push(mixed);
        require(receipts.size() == 1 && receipts.front().payload == payload &&
                receipts.front().scope_tones.size() == single.tone_count(),
                "Matrix phase reference qualification altered the public receipt");
        const auto& tones = receipts.front().scope_tones;
        const bool aligned = coherent_tones >= 8;
        require(std::ranges::count_if(tones, [](const auto& tone) { return tone.coherence >= .5f; }) ==
                coherent_tones, "Matrix phase alignment fixture lost its representative tone count");
        for (const auto& tone : tones) {
            const auto keyed_phase = keyed_phases[schedule.tones[tone.slot].phase_quarters];
            require(std::abs(std::polar(1.f, tone.expected_phase) - keyed_phase) < .001f,
                    "Matrix scope lost the ideal keyed phase on a noisy decoded word");
            require(tone.phase_alignment_verified == aligned &&
                    (aligned ? std::abs(tone.phase_correction + mixed_channel_angle) < .001f :
                        tone.phase_correction == 0),
                    "Matrix scope corrected the capture phase without representative coherent support");
        }
    }

    // Retain the original diagnostic samples through history trimming and
    // reacquisition. A different impulse position identifies each word.
    Receiver stream(single, key, search);
    for (unsigned i = 0; i < 4; ++i) {
        if (i == 3) stream.discontinuity();
        const auto address = i * single.address_step();
        const auto plan = make_schedule(single, key, address);
        auto input = reference_cells(single, plan, payload);
        const auto first = i * input.size();
        const auto offset = single.tone_samples() / 5 + 7 * i;
        input[single.tone_offset(impulse_slot) + offset] *= 9.f;
        if (i == 3) input.resize(2 * input.size()); // support the blind timing fit
        unsigned data = 0;
        for (std::size_t pos = 0; pos < input.size();) {
            const auto part = std::span(input).subspan(pos, std::min<std::size_t>(
                317 + pos % 793, input.size() - pos));
            pos += part.size();
            for (const auto& r : stream.push(part)) {
                if (r.decision != Decision::data) continue;
                ++data;
                require(r.payload == payload && r.ordinal == address && r.first_sample == first &&
                        r.scope_tones.size() == single.tone_count(), "Scope lost a streamed word or its origin");
                const auto& pulse = r.scope_tones[impulse_slot];
                require(pulse.first_sample == first + single.tone_offset(impulse_slot) &&
                        std::ranges::any_of(pulse.impulses, [&](const auto& peak) {
                            return peak.crest > 5.f && peak.sample_offset == offset;
                        }), "Scope lost an original impulse after trimming or a gap");
                const auto phase = keyed_phases[plan.tones.front().phase_quarters];
                require(std::abs(r.scope_tones.front().iq.front() - phase) < .0005f,
                        "Scope reused a previous word's keyed phase");
            }
        }
        require(data == 1, "Scope did not recover a streamed word");
    }

    // A half-cell carrier cycle changes phase by pi between adjacent tones.
    // A scope carrier oscillator restarted at every onset would leave this
    // artificial phase alternation in the observed keyed phase transitions.
    auto carrier_search = search;
    carrier_search.carrier_radius_hz = 3.125f;
    for (const auto carrier_hz : {-3.125, 3.125}) {
        auto shifted = signal;
        for (std::size_t i = 0; i < shifted.size(); ++i)
            shifted[i] *= Sample(std::polar(1., 2 * std::numbers::pi * carrier_hz * i / sample_rate));
        Receiver receiver(single, key, carrier_search);
        const auto receipts = receiver.push(shifted);
        require(receipts.size() == 1 && receipts.front().payload == payload &&
                receipts.front().scope_carrier_hz == carrier_hz &&
                receipts.front().scope_tones.size() == single.tone_count(),
                "Matrix tone scope did not use the measured signed carrier");
        for (const auto& tone : receipts.front().scope_tones) {
            const auto phase = keyed_phases[schedule.tones[tone.slot].phase_quarters];
            require(tone.coherence > .999f && std::ranges::all_of(tone.iq, [&](Sample measured) {
                        return std::abs(measured - phase) < .0005f;
                    }), "Matrix tone scope restarted its carrier phase at a tone boundary");
        }
    }
}

template <class Action>
void require_rejected(Action&& action, std::string_view message) {
    try {
        action();
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error(std::string(message));
}

void cover_geometry() {
    using namespace datapump::matrix;
    Profile guarded;
    guarded.position_pool = PositionPool::hf_guarded_128;
    std::vector<Sample> cover(8192);
    detail::cover::add(cover, guarded, .5, 7);
    double mean = 0;
    for (const auto sample : cover) mean += std::norm(sample);
    require(std::abs(mean / cover.size() - .5) < 1.e-6,
            "Matrix cover mean does not equal the requested integrated power");
    const auto density = [&](double center) {
        double sum = 0;
        for (int k = -3; k <= 3; ++k) {
            const auto step = std::polar(1., -2 * std::numbers::pi * (center + k * 3.125) / sample_rate);
            std::complex<double> rotation{1}, projection{};
            for (const auto sample : cover) {
                projection += rotation * std::complex<double>(sample);
                rotation *= step;
            }
            sum += std::norm(projection);
        }
        return sum;
    };
    require(density(321.875) > 100 * (density(-500.) + density(1100.)),
            "Matrix guarded cover leaked energy outside the intended baseband pool");

    // Include both the native FIR and an interpolated cover. An arbitrary
    // preparation boundary must neither restart the stream nor change gain.
    for (const auto& profile : {guarded, Profile{.waveform=Waveform::fast_62}}) {
        constexpr auto count = 65537u;
        std::vector<Sample> once(count), split(count), finite(count);
        detail::cover::Stream whole(profile, .5, 17), pieces(profile, .5, 17);
        whole.add(once);
        for (std::size_t first = 0; first < count;) {
            const auto size = std::min<std::size_t>(count - first, first % 3137 + 1);
            pieces.add(std::span(split).subspan(first, size));
            first += size;
        }
        require(once == split, "Matrix streaming cover changed across an audio preparation boundary");
        detail::cover::add(finite, profile, .5, 17);
        double power = 0, reference = 0, projection = 0;
        for (std::size_t i = 0; i < count - 2048; ++i) {
            power += std::norm(once[i]);
            reference += std::norm(finite[i]);
            projection += (std::conj(once[i]) * finite[i]).real();
        }
        require(std::abs(power / (count - 2048) - .5) < .04 &&
                projection / std::sqrt(power * reference) > .999999,
                "Matrix streaming cover lost its power target or finite-message FIR continuity");
    }
}

void helper_is_independent() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    Profile profile;
    profile.position_pool = PositionPool::hf_guarded_128;
    HelperTransmit helper;
    helper.high_pilot_to_data_db = 20;
    helper.auxiliary_to_data_db = -10;
    const auto lead = helper.lead_samples();
    std::vector<Sample> beacon(lead + profile.block_samples() + 2048);
    mix_helper(beacon, profile, lead, lead + profile.block_samples(), helper);
    // Uneven slab boundaries cross the startup ramp, lead and APSK symbols.
    // Compare with one intact tape before its final ramp and punctuation.
    std::vector<Sample> stream(lead + 4096);
    for (std::size_t i = 0; i < stream.size(); i += 137)
        mix_streaming_helper(std::span(stream).subspan(i, std::min<std::size_t>(137, stream.size() - i)),
                             profile, i, helper);
    require(std::equal(stream.begin(), stream.end(), beacon.begin()),
            "Matrix continuous guarded Helper reset a pilot, ramp or time record at a slab boundary");
    // The last eight symbols encode the blank field. Pilot phase and legacy
    // clear padding would both repeat at this offset within the next dwell.
    constexpr auto start = 3 * sample_rate / 10;
    constexpr auto dwell = 2 * sample_rate / 5;
    require(!std::equal(stream.begin() + start, stream.begin() + start + 128, stream.begin() + start + dwell,
                        [](Sample a, Sample b) { return std::abs(a - b) < .01f; }),
            "Matrix guarded Helper repeated plain Auxiliary padding");
    const auto fit = estimate_helper(std::span(beacon).first(lead + 2048), 6.f);
    require(fit && std::abs(fit->carrier_hz) < .02, "Matrix did not measure the actual transmitted Helper pair");

    Search search;
    search.ordinal_count = 1;
    search.quiet_slots = 2;
    search.carrier_radius_hz = 6.25f;
    search.workers = 2;
    search.compute = Compute::cpu;
    search.keep_detector = false;
    search.helper_assistance = true;
    search.acquisition_window_samples = lead + 160;
    Receiver receiver(profile, key, search);
    require(receiver.push(beacon).empty() && receiver.processing().helper_carrier_hz.has_value(),
            "A Matrix beacon without DATA supplied a public word or completion");

    // A spectrally plausible foreign pair can have a different oscillator.
    // A passing keyed DATA decision must retain its independent carrier fit.
    const auto foreign = std::polar(1., 2 * std::numbers::pi * 5 / sample_rate);
    std::complex<double> rotation{1};
    for (auto& sample : beacon) {
        sample *= static_cast<Sample>(rotation);
        rotation *= foreign;
    }
    const auto word = modulate(profile, make_schedule(profile, key, 0), 173);
    beacon.resize(lead + 3 * profile.block_samples() + 2048);
    auto unassisted = search;
    unassisted.helper_assistance = false;
    const auto describes = [](std::span<const Receipt> receipts) {
        std::string result;
        for (const auto& receipt : receipts) {
            result += " " + std::to_string(static_cast<int>(receipt.decision)) + "/" +
                (receipt.payload ? std::to_string(*receipt.payload) : "-") + "@" +
                std::to_string(receipt.first_sample) + (receipt.helper_aided ? "a" : "");
        }
        return result;
    };
    const auto check_foreign = [&](std::vector<Sample>& capture) {
        std::mt19937 engine(319);
        std::normal_distribution<float> noise(0, .05f);
        for (auto& sample : capture) sample += Sample{noise(engine), noise(engine)};
        for (std::size_t i = 0; i < word.size(); ++i) capture[lead + i] += word[i];
        const auto baseline = Receiver(profile, key, unassisted).push(capture);
        const auto separate = Receiver(profile, key, search).push(capture);
        if (!(baseline.size() == 3 && baseline.front().payload == 173 && baseline.back().decision == Decision::complete &&
              describes(baseline) == describes(separate)))
            throw std::runtime_error("Unrelated-pair DATA or closure changed. Independent:" + describes(baseline) +
                                     " assisted:" + describes(separate));
    };
    check_foreign(beacon);

    std::fill(beacon.begin(), beacon.end(), Sample{});
    constexpr double low = 550 - grid_center_hz - 4;
    constexpr double high = helper_high_audio_hz - grid_center_hz + 5;
    for (std::size_t i = 0; i < lead + profile.block_samples(); ++i) {
        const double time = i / double(sample_rate);
        beacon[i] = static_cast<Sample>(std::polar(7., 2 * std::numbers::pi * low * time) +
                                        std::polar(10., 2 * std::numbers::pi * high * time));
    }
    require(!estimate_helper(std::span(beacon).first(lead + 2048), 6.25f),
            "Matrix accepted a pair with inconsistent pilot offsets");
    check_foreign(beacon);

    const auto plain = preview_transmission(profile, key, 0, 173);
    TransmitPreviewOptions options;
    options.helper = helper;
    const auto composite = preview_transmission(profile, key, 0, 173, options);
    const auto pilot_column = std::size_t(std::llround((helper_high_audio_hz - composite.first_hz) / spacing_hz));
    require(pilot_column < preview_columns && composite.rows.size() > 1 && composite.rows[1].first_sample == cell_samples &&
            composite.rows[1].power_db[pilot_column] > 19 &&
            composite.noise_reference_db == plain.noise_reference_db,
            "Matrix TX preview did not show the simulated Helper and fixed DATA noise reference");
}

void simulated_tx_scope_bound() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 1> payloads{173};
    Profile profile;
    profile.position_pool = PositionPool::hf_guarded_128;
    profile.cells_per_tone = 9;
    Search search;
    search.ordinal_count = 1;
    search.compute = Compute::cpu;
    Simulation channel;
    channel.helper = HelperTransmit{.lead_seconds = .2135, .tail_seconds = .3713};
    const auto lead = channel.helper->lead_samples();
    const auto data_end = lead + profile.block_samples();
    std::vector<Sample> expected(data_end + channel.helper->tail_samples());
    modulate_into(profile, make_schedule(profile, key, search.first_ordinal), payloads.front(),
                  std::span(expected).subspan(lead, profile.block_samples()));
    mix_helper(expected, profile, lead, data_end, *channel.helper);

    constexpr std::size_t retained_rows = 512;
    const auto cell_count = (expected.size() - 1) / cell_samples + 1;
    const auto retained_start = (cell_count - retained_rows) * cell_samples;
    std::size_t observations = 0, receiver_updates = 0;
    std::vector<ScopeTone> tx_tones;
    std::stop_source stop;
    bool exact = true;
    bool cancelled = false;
    try {
        (void)simulate(profile, key, search, payloads, channel,
            [&](SessionUpdate) { ++receiver_updates; }, stop.get_token(),
            [&](CaptureRow row) {
                const auto first = retained_start + observations++ * cell_samples;
                if (first >= expected.size()) {
                    exact = false;
                    stop.request_stop();
                    return;
                }
                const auto count = std::min<std::size_t>(cell_samples, expected.size() - first);
                exact &= row.first_sample == first && row.sample_count == count &&
                    std::ranges::equal(std::span(row.iq).first(count), std::span(expected).subspan(first, count));
                if (observations == retained_rows) stop.request_stop();
            }, [&](ScopeTone tone) { tx_tones.push_back(std::move(tone)); });
    } catch (const std::runtime_error& error) {
        cancelled = std::string_view(error.what()) == "Matrix simulation cancelled";
    }
    require(exact && observations == retained_rows && retained_start > 0 && expected.size() % cell_samples != 0 &&
            receiver_updates == 0 && cancelled,
            "Matrix simulated TX scope lost its bounded source coordinates, composite samples or cancellation");
    const auto first_complete_tone = (retained_start - lead + profile.tone_samples() - 1) / profile.tone_samples();
    require(tx_tones.size() == profile.tone_count() - first_complete_tone &&
            tx_tones.front().first_sample == lead + profile.tone_offset(first_complete_tone) &&
            tx_tones.back().end_sample == data_end,
            "Matrix simulated TX tone scope included a truncated tone or Helper outside DATA");
}

void console_carrier_simulation_and_preview() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    Profile profile{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    profile.rf_shift_hz = 145'000'000.;
    configure_fhss(profile, Fhss{.mode = FhssMode::list, .dwell_ms = 400,
                               .shifts_hz = {145'000'000., 146'000'000., 147'000'000.}});
    CarrierSettings carrier{.data_watts = .001, .helper_watts = .01, .ratio_limit_db = 20,
                            .callsign = "K1TEST"};
    const auto start = utc_data_start_at_or_after(UtcTime{std::chrono::seconds{1'800'000'000}}, profile);
    const auto key_address = utc_transmit_word_address(profile, start, 0);
    const CarrierWaveform expected(profile, carrier, key_address, profile.word_samples(key_address), start, &key);
    const auto plain_preview = preview_transmission(profile, key, key_address, 173);
    TransmitPreviewOptions preview_options;
    preview_options.carrier = carrier;
    const auto preview = preview_transmission(profile, key, key_address, 173, preview_options);
    require(preview.rows.size() == plain_preview.rows.size() && !preview.rows.empty(),
            "Matrix carrier changed preview timing");
    bool spectrum_changed = false;
    for (std::size_t row = 0; row < preview.rows.size(); ++row)
        for (std::size_t column = 0; column < preview_columns; ++column)
            spectrum_changed |= std::abs(preview.rows[row].power_db[column] -
                                         plain_preview.rows[row].power_db[column]) > .1f;
    require(spectrum_changed, "Matrix carrier missing from transmit preview");

    // Capture the same pre-channel source aperture with and without the
    // independently generated carrier. Stop before running receiver search.
    Search search{.first_ordinal = key_address, .ordinal_count = 1, .carrier_radius_hz = 0,
                  .workers = 1, .compute = Compute::cpu};
    Simulation simulation;
    simulation.channel = Channel::flat;
    simulation.carrier_hz = simulation.drift_hz_per_second = simulation.clock_ppm = 0;
    simulation.delay_ms = simulation.spread_hz = 0;
    const std::array<std::uint16_t, 1> payloads{173};
    const auto aperture = [&](bool enabled) {
        if (enabled) simulation.carrier = carrier;
        else simulation.carrier.reset();
        std::optional<CaptureRow> row;
        std::stop_source stop;
        try {
            (void)simulate(profile, key, search, payloads, simulation, [](SessionUpdate) {}, stop.get_token(),
                [&](CaptureRow value) {
                    if (value.first_sample < profile.flat_offset()) return;
                    row = std::move(value);
                    stop.request_stop();
                });
        } catch (const std::runtime_error& error) {
            if (std::string_view(error.what()) != "Matrix simulation cancelled") throw;
        }
        require(row.has_value(), "Matrix carrier simulation did not publish a transmit aperture");
        return *row;
    };
    const auto plain = aperture(false);
    const auto mixed = aperture(true);
    require(plain.first_sample == mixed.first_sample && plain.sample_count == mixed.sample_count,
            "Matrix carrier changed transmit aperture coordinates");
    for (std::size_t i = 0; i < std::min<std::size_t>(32, mixed.sample_count); ++i) {
        const auto additive = expected.sample(double(mixed.first_sample + i));
        require(std::abs(std::complex<double>(mixed.iq[i]) - std::complex<double>(plain.iq[i]) - additive) < 2.e-5,
                "Matrix simulated carrier differs from the independent source waveform");
    }
}

void console_carrier_observed_after_channel() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    Profile profile{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    profile.rf_shift_hz = 145e6;
    configure_fhss(profile, Fhss{.mode = FhssMode::list, .dwell_ms = 400,
                                 .shifts_hz = {145e6, 146e6, 147e6}});
    const std::array<std::uint16_t, 2> payloads{173, 991};
    Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 0, .workers = 2,
        .compute = Compute::cpu, .keep_detector = false, .spread = false, .acquisition_window_samples = 256};
    Simulation simulation{.channel = Channel::flat, .block_en0_db = 95., .carrier_hz = 0.,
        .drift_hz_per_second = 0., .clock_ppm = 0., .arrival_seconds = 0., .delay_ms = 0., .spread_hz = 0.};
    simulation.carrier = CarrierSettings{.data_watts = .002, .helper_watts = 40.,
                                          .callsign = "K1TEST", .aux_only = "40W"};
    for (bool blackout : {false, true}) {
        if (blackout) simulation.path_gains.push_back({{0., profile.word_offset(0, payloads.size()) / profile.iq_rate_hz()}, std::nullopt});
        std::vector<std::uint16_t> decoded;
        unsigned completions = 0, auxiliary = 0;
        simulate(profile, key, search, payloads, simulation, [&](SessionUpdate update) {
            for (const auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data) decoded.push_back(receipt.payload.value());
                if (receipt.decision == Decision::complete) ++completions;
            }
        }, {}, {}, {}, [&](CaptureRow row) {
            if (row.auxiliary) ++auxiliary;
        });
        if (!blackout) {
            require(std::ranges::equal(decoded, payloads) && completions == 1 && auxiliary >= 2,
                    "Matrix receiver lost FHSS Auxiliary, DATA, or scored quiet");
        } else {
            require(!auxiliary && decoded.empty() && !completions,
                    "Matrix displayed transmitted data or Auxiliary through a complete channel blackout");
        }
    }

    // Offset pilots are not orthogonal to a 16 ms DATA projection. A
    // 40 W combined beacon must not mask 2 mW DATA in this flat channel.
    for (unsigned dwell : {400u, 4000u}) {
        Profile mfsk{.copies = 2, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                     .coded_mfsk = true, .mfsk_looks = 4};
        mfsk.rf_shift_hz = 145e6;
        configure_fhss(mfsk, Fhss{.mode = FhssMode::list, .dwell_ms = dwell,
                                    .shifts_hz = {145e6, 146e6, 147e6}});
        search.carrier_radius_hz = 31.25;
        search.keep_detector = true;
        search.keep_tone_scope = true;
        Simulation offset{.channel = Channel::flat, .block_en0_db = 90., .carrier_hz = 17.,
            .drift_hz_per_second = 0., .clock_ppm = 18., .arrival_seconds = 0., .delay_ms = 0.,
            .spread_hz = 0., .scheduled_data_utc = utc_data_start_at_or_after(
                UtcTime{std::chrono::seconds{1'800'000'000}}, mfsk)};
        offset.carrier = CarrierSettings{.data_watts = .002, .helper_watts = 40., .callsign = "K1TEST"};
        std::vector<std::uint16_t> decoded;
        unsigned completions = 0, identified = 0;
        simulate(mfsk, key, search, payloads, offset, [&](SessionUpdate update) {
            for (const auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data) {
                    decoded.push_back(receipt.payload.value());
                    require(receipt.scope_tones.size() == mfsk.tone_count() &&
                            std::ranges::all_of(receipt.scope_tones, [](const ScopeTone& tone) {
                                return tone.sampled_excerpt && tone.end_sample - tone.first_sample ==
                                    tone.if_timebase.spacing_samples;
                            }), "Matrix held MFSK lost its measured two-cycle scope excerpts");
                }
                if (receipt.decision == Decision::complete) ++completions;
            }
        }, {}, {}, {}, [&](CaptureRow row) {
            if (!row.auxiliary || row.auxiliary->callsign.empty()) return;
            require(row.auxiliary->callsign == "K1TEST" &&
                    std::abs(row.auxiliary->frequency_hz - 3067.) < .5,
                    "Matrix Auxiliary misidentified a shifted beacon");
            ++identified;
        });
        require(identified >= 10, "Matrix Auxiliary lost repeated shifted callsigns");
        require(std::ranges::equal(decoded, payloads) && completions == 1,
                "Strong offset pilots masked Matrix MFSK DATA or physical closure");
    }
}

void console_beacon_simulation(bool pilots, std::int64_t unix_seconds, std::string_view text,
                               std::string_view hopping_oscillator={},
                               std::optional<datapump::matrix::Waveform> waveform={}) {
    using namespace datapump;
    using namespace datapump::matrix;
    const bool hopping_pilots=!hopping_oscillator.empty();
    const bool wide_search=hopping_oscillator=="cb-ssb";
    const CarrierSettings carrier=pilots ?
        CarrierSettings{.data_watts=.002, .helper_watts=hopping_pilots?40.:1500., .callsign="blah"} :
        CarrierSettings{.data_watts=4., .helper_watts=4., .callsign="blah", .aux_only="+3dB"};
    LinkInputs link{.transmit_dbm=10*std::log10(1000*carrier.data_watts), .path_loss_db=hopping_pilots?100.:20.,
        .noise_dbm_hz=-165, .reserve_db=3, .shift_hz=14e6,
        .baseband_oscillator="crystal", .shift_oscillator="ic-7100", .spread=pilots ? "none" : "ft8-disturbed"};
    if(!pilots)link.fhss.mode=FhssMode::fcc;
    if(hopping_pilots) {
        link.shift_oscillator=hopping_oscillator;
        link.fhss={.mode=FhssMode::fcc,.dwell_ms=400};
    }
    const auto plan=plan_link(link,Profile{.address_mode=AddressMode::utc},waveform);
    const auto& profile=plan.profile;
    auto search=plan.search;
    search.track_helper=pilots;
    require(plan.fits && profile.fhss.enabled()==(!pilots||hopping_pilots) && !search.configured_start &&
            !search.acquisition_window_samples,
            "Matrix beacon Console case bypassed automatic blind acquisition");
    search.compute=Compute::cpu;
    search.workers=2;
    search.keep_detector=search.keep_tone_scope=false;
    // Match the Console's documented cap for links above the simulator's
    // supported block E/N0 range, retaining its declared channel and clocks.
    Simulation simulation{.block_en0_db=std::min(plan.block_en0_db,100.)};
    apply_declared_simulation(simulation,plan);
    simulation.scheduled_data_utc=UtcTime{std::chrono::seconds{unix_seconds}};
    simulation.carrier=carrier;
    const bool blind_page=pilots && !hopping_pilots && !waveform;
    const bool coded=wide_search || blind_page;
    if(pilots)require(profile.iq_rate()==(coded?8000:32000) && profile.coded_mfsk==coded &&
            (!blind_page || (profile.mfsk_interleave_depth()>=5 && profile.mean_word_seconds()==.512)) &&
            simulation.channel==Channel::flat &&
            simulation.oscillators && simulation.oscillators->clock_bound_ppm>0 &&
            simulation.oscillators->phase_rad_sqrt_s>0 && simulation.oscillators->wander,
            "Matrix flat Helper fixture lost the short FSK grid or declared oscillators");
    const auto payloads=encode_message(MessageKind::text,
        std::span(reinterpret_cast<const std::uint8_t*>(text.data()),text.size()));
    std::vector<std::uint16_t> decoded;
    std::uint64_t last_data_end=0, completed_through=0;
    double group_clock_ppm=0.;
    unsigned completions=0, callsigns=0;
    const auto processing=simulate(profile,Crypto::amateur(),search,payloads,simulation,
        [&](SessionUpdate update) {
            for(const auto& receipt:update.receipts) {
                if(receipt.decision==Decision::data) {
                    // The receiver dates all lanes from the first lane's
                    // clock, rounding successive boundaries cumulatively.
                    const auto lane=decoded.size()-profile.mfsk_group(payloads.size(),decoded.size()).first;
                    if(!lane)group_clock_ppm=receipt.clock_ppm;
                    const auto boundary=[&](std::size_t i) {
                        return std::uint64_t(std::llround(i*profile.word_samples(receipt.ordinal)/
                            (1.+group_clock_ppm*1.e-6)));
                    };
                    const auto fitted=boundary(lane+1)-boundary(lane);
                    decoded.push_back(receipt.payload.value());
                    require(receipt.word_end_sample>receipt.first_sample &&
                            receipt.word_end_sample-receipt.first_sample==fitted,
                            "Matrix beacon DATA receipt lost its fitted physical word duration");
                    last_data_end=receipt.word_end_sample;
                } else if(receipt.decision==Decision::complete) {
                    ++completions;
                    completed_through=receipt.scored_through;
                    require(receipt.scored_through>last_data_end+profile.block_samples()/2,
                            "Matrix beacon completed without scoring the physical quiet slot");
                }
            }
        },{},{},{},[&](CaptureRow row) {
            if(!row.auxiliary || !row.auxiliary->callsign_decoded)return;
            require(row.auxiliary->callsign=="blah",
                    "Matrix beacon declared simulation decoded an incorrect callsign");
            ++callsigns;
        });
    require(!processing.input_gaps && std::ranges::equal(decoded,payloads) &&
            completions==1 && callsigns>0 && processing.received>=completed_through,
            "Matrix beacon declared simulation lost DATA, measured callsign or physical closure");
    const auto& tune=processing.helper_tuning;
    if(wide_search)
        require(tune && tune->locks && tune->scans && tune->predictions>1 &&
                std::abs(tune->offset_hz)>350 && std::abs(tune->last_residual_hz)<5.,
                "Matrix did not acquire and follow the off-frequency FHSS Helper");
    else require(!tune,"Matrix ran a wide pilot scan on a narrow or Aux-only link");
    if(wide_search) {
        // A shifted 1.5 kHz Auxiliary line would fold through Nyquist
        // before reaching the selected IF on this 8 kHz capture.
        simulation.oscillators->rf_bound_ppm=200.;
        bool rejected=false;
        try {
            simulate(profile,Crypto::amateur(),search,payloads,simulation,[](SessionUpdate){});
        } catch(const std::invalid_argument& e) {
            rejected=std::string_view(e.what()).find("exceeds the sampled RF band")!=std::string_view::npos;
        }
        require(rejected,"Matrix allowed an aliased Helper scene to steer a simulated receiver");
    } else if(hopping_pilots) {
        simulation.wrong_key_control=true;
        simulate(profile,Crypto::amateur(),search,payloads,simulation,[](SessionUpdate update) {
            for(const auto& receipt:update.receipts)
                require(receipt.decision!=Decision::data && receipt.decision!=Decision::complete,
                        "Matrix admitted wrong-key DATA while suppressing FHSS pilots");
        });
    }
}

void cb_ssb_without_pilots(bool hopping, bool beacon) {
    using namespace datapump;
    using namespace datapump::matrix;
    LinkInputs link{.transmit_dbm=10*std::log10(4000.), .path_loss_db=90., .noise_dbm_hz=-165.,
        .reserve_db=3., .shift_hz=14e6, .baseband_oscillator="crystal", .shift_oscillator="cb-ssb",
        .spread="none"};
    if(hopping)link.fhss.mode=FhssMode::fcc;
    link.fhss.dwell_ms=400;
    const auto plan=plan_link(link,Profile{.address_mode=AddressMode::utc});
    const auto& p=plan.profile;
    auto s=plan.search;
    // FHSS searches one layout. At fixed RF, the extra candidate widths
    // raise the six-window cutoff beyond the four-copy saturation bound.
    // Five copies at 62.5 Bd exceed the receiver's work budget. At
    // 31.25 Bd five copies need a 2.560 s launch grid, so use six.
    const auto fast=hopping ? p.fsk_rate_hz()==62.5 && p.mean_word_seconds()<=2.561 &&
                              p.mfsk_interleave_depth()==1 :
                              p.fsk_rate_hz()==31.25 && p.mean_word_seconds()<=6.144 &&
                              p.mfsk_interleave_depth()>=6 && p.utc_opening_period()<=max_automatic_utc_opening_period;
    require(plan.fits && p.coded_mfsk && fast && plan.estimated_receiver_work<=1. &&
            p.fhss.enabled()==hopping && s.carrier_radius_hz>=560. && s.carrier_radius_hz<=593.75 &&
            s.spread_bins*Profile::mfsk_bin_hz>=s.carrier_radius_hz && s.mfsk_windows()>1 &&
            !s.track_helper && !s.configured_start && !s.acquisition_window_samples &&
            plan.block_en0_db>100. && plan.margin_db>=link.reserve_db,
            "Matrix CB Auto lost fast full-width acquisition without pilots");
    s.compute=Compute::cpu;
    s.workers=2;
    s.keep_detector=s.keep_tone_scope=false;
    // Exercise both signs and the edge of the narrow metadata passband.
    // The shortest message has just a few complete 400 ms records.
    for(unsigned seed : {1u,213u,45u}) {
        const std::string_view text=seed==213 ? "fox" : "a";
        const auto words=encode_message(MessageKind::text,
            std::span(reinterpret_cast<const std::uint8_t*>(text.data()),text.size()));
        Simulation sim{.block_en0_db=100.,.seed=seed};
        apply_declared_simulation(sim,plan);
        sim.scheduled_data_utc=UtcTime{std::chrono::seconds{1'800'000'000}};
        if(beacon)sim.carrier=CarrierSettings{.data_watts=4.,.helper_watts=40.,.callsign="blah",.aux_only="+3dB"};
        unsigned decoded=0, closed=0, calls=0;
        const auto proc=simulate(p,Crypto::amateur(),s,words,sim,[&](SessionUpdate u) {
            for(const auto& r:u.receipts) {
                if(r.decision==Decision::data) {
                    require(!closed && decoded<words.size() && r.payload==words[decoded],
                            "Matrix CB MFSK decoded unexpected DATA");
                    ++decoded;
                }
                if(r.decision==Decision::complete)++closed;
            }
        },{},{},{},[&](CaptureRow row) {
            if(!row.auxiliary)return;
            require(beacon,"Matrix CB DATA alone produced a spurious Auxiliary");
            if(!row.auxiliary->callsign_decoded)return;
            require(row.auxiliary->callsign=="blah","Matrix CB Aux-only decoded the wrong callsign");
            ++calls;
        });
        require(!proc.input_gaps && !proc.helper_tuning && decoded==words.size() && closed==1 &&
                (calls>0)==beacon,"Matrix CB Auto missed DATA, closure or the independent Aux-only beacon");
        if(hopping && beacon && seed==1) {
            sim.wrong_key_control=true;
            simulate(p,Crypto::amateur(),s,words,sim,[](SessionUpdate u) {
                for(const auto& r:u.receipts)
                    require(r.decision!=Decision::data && r.decision!=Decision::complete,
                            "Matrix wide MFSK admitted wrong-key DATA or closure");
            });
        }
    }
}

void console_beacon_simulations() {
    constexpr std::string_view text="the quick brown fox jumps over the lazy dog";
    console_beacon_simulation(false,1'800'000'000,text);
    // Preserve the 32 kHz pilot-rich timing regression alongside the
    // equal-airtime 8 kHz interleaved profile now preferred by Auto.
    using Choice=std::optional<datapump::matrix::Waveform>;
    for(const auto waveform:{Choice{},Choice{datapump::matrix::Waveform::fast_62}}) {
        console_beacon_simulation(true,1'800'000'000,text,{},waveform);
        // Different UTC addresses change both the keyed DATA tones and the
        // APSK symbols. A raw arrival fit used to split this message in three.
        console_beacon_simulation(true,1'797'460'502,text,{},waveform);
        // Keep three DATA words for the three independent 400 ms
        // Auxiliary observations. With the new dictionary fox takes two.
        console_beacon_simulation(true,1'800'000'000,"foxy",{},waveform);
    }
    console_beacon_simulation(true,1'800'000'000,"fox","ic-7100");
    console_beacon_simulation(true,1'800'000'000,"a","cb-ssb");
    for(bool hopping:{false,true})
        for(bool beacon:{false,true})cb_ssb_without_pilots(hopping,beacon);
}

void denser_mfsk_carrier_boundaries() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    for (const auto waveform : {Waveform::mid_15_62, Waveform::mid_15_31}) {
        Profile p{.copies = 2, .nominal_shift_hz = wide_offset_nominal_shift_hz, .address_mode = AddressMode::utc, .waveform = waveform, .coded_mfsk = true, .mfsk_looks = 2};
        for (double radius : {8., 14., 16., 24., 31., 145., 290.})
        for (bool moving : {false, true}) {
            LinkInputs in{.transmit_dbm = 46., .path_loss_db = 185., .noise_dbm_hz = -174.,
                .shift_hz = 435e6, .shift_oscillator = "ic-7100", .spread = "hf-best"};
            in.receive_tuned_rf_error_hz = radius;
            if (moving) in.carrier_slew_hz_per_second = .5;
            auto search = plan_search_for_profile(in, p);
            search.workers = 1;
            search.compute = Compute::cpu;
            search.keep_tone_scope = search.keep_detector = false;
            const Receiver receiver(p, key, search);
            require(search.carrier_radius_hz >= radius &&
                    (search.carrier_radius_hz <= p.mfsk_frequency_bin_hz() ||
                        (search.wide_offset_guard_hz >= 50 && search.spread &&
                         search.spread_bins * p.mfsk_frequency_bin_hz() >= search.carrier_radius_hz)),
                    "Dense MFSK carrier boundary failed to cover the declared interval");
        }
    }
    LinkInputs narrow{.transmit_dbm = 46., .path_loss_db = 175., .noise_dbm_hz = -174.,
        .shift_hz = 145e6, .shift_oscillator = "ic-7100", .spread = "hf-best"};
    narrow.receive_tuned_rf_error_hz = 20.;
    narrow.allow_dense_mfsk = true;
    const auto plan = plan_link(narrow, {.address_mode = AddressMode::utc});
    require(plan.fits, "An optional dense candidate discarded a viable ordinary carrier interval");
    Receiver actual(plan.profile, key, plan.search);
}

void denser_mfsk_preserves_data_and_physical_quiet() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    // Match 64/160 ms symbols, power, DATA and receive noise at both spacings.
    for (const unsigned looks : {2u, 5u})
    for (const auto waveform : {Waveform::mid_15_62, Waveform::mid_15_31}) {
        const Profile p{.copies = 4, .waveform = waveform, .coded_mfsk = true,
            .mfsk_looks = waveform == Waveform::mid_15_31 ? looks : 2 * looks};
        require(p.tone_samples() == 256 * looks && p.fsk_rate_hz() == 31.25 / looks,
                "Denser MFSK changed the matched signaling rate");
        for (const double carrier : {0., 129.}) {
            Search search{.first_ordinal = 17, .ordinal_count = 1, .quiet_slots = 1,
                .carrier_radius_hz = float(carrier ? 150 : 0), .workers = 1, .compute = Compute::cpu};
            search.keep_detector = search.keep_tone_scope = false;
            search.spread = carrier != 0.;
            search.mfsk_coherent_symbol = !search.spread;
            if (search.spread) {
                search.spread_bins = unsigned(std::ceil(150 / p.mfsk_frequency_bin_hz())) + 1;
                search.carrier_slew_hz_per_second = .5f;
                search.wide_offset_guard_hz = search.spread_bins * p.mfsk_frequency_bin_hz() + 50 - 150;
            }
            const auto word = modulate(p, make_schedule(p, key, 17), 173);
            std::vector<Sample> samples(2 * word.size() + p.tone_samples() + 2048);
            std::mt19937 random(8917);
            std::normal_distribution<float> gaussian(0, .3f);
            for (auto& z : samples) z = {gaussian(random), gaussian(random)};
            const auto noise_only = samples;
            for (std::size_t i = 0; i < word.size(); ++i)
                samples[i] += word[i] * Sample(std::polar(1., 2 * std::numbers::pi * carrier * i / p.iq_rate()));
            Receiver receiver(p, key, search);
            const auto early = receiver.push(std::span(samples).first(word.size()));
            require(std::ranges::none_of(early, [](const Receipt& r) { return r.decision == Decision::complete; }),
                    "Denser MFSK completed before observing physical quiet");
            auto receipts = early;
            for (auto& r : receiver.push(std::span(samples).subspan(word.size()))) receipts.push_back(std::move(r));
            require(receipts.size() == 2 && receipts[0].decision == Decision::data &&
                    receipts[0].payload == 173 && receipts[0].ordinal == 17 &&
                    receipts[1].decision == Decision::complete && receipts[1].ordinal == 18 &&
                    receiver.processing().input_gaps == 0,
                    "Denser MFSK lost independently checked DATA or scored quiet completion");
            Receiver empty(p, key, search);
            const auto absent = empty.push(noise_only);
            require(std::ranges::none_of(absent, [](const Receipt& r) {
                    return r.decision == Decision::data || r.decision == Decision::complete;
                }), "Denser MFSK admitted a message from noise");
        }
    }
}

void mfsk_persistent_in_band_signals() {
    using namespace datapump;
    using namespace datapump::matrix;
    const auto key = Crypto::amateur();
    for (auto grid : {Waveform::mid_15_62, Waveform::mid_15_31}) {
        const Profile p{.copies = 2, .waveform = grid, .coded_mfsk = true,
                        .mfsk_looks = grid == Waveform::mid_15_62 ? 4u : 2u};
        Search search{.first_ordinal = 17, .ordinal_count = 1, .quiet_slots = 1,
                      .carrier_radius_hz = 7.5, .workers = 1, .compute = Compute::cpu};
        search.acquisition_window_samples = 4000;
        search.keep_detector = search.spread = false;
        search.mfsk_coherent_symbol = true;
        const auto word = modulate(p, make_schedule(p, key, 17), 173);
        // Three stationary neighbors continue through the physical quiet slot.
        // Each has eight times the wanted tone's voltage. Neither the receiver
        // nor its background estimate gets their frequencies or the DATA onset.
        std::vector<Sample> input(3 * word.size() + 5000);
        std::mt19937 engine(95384);
        std::normal_distribution<float> gaussian(0.f, 1.f);
        for (std::size_t i = 0; i < input.size(); ++i) {
            input[i] = {gaussian(engine), gaussian(engine)};
            for (double f : {-500.75, 186.5, 752.})
                input[i] += Sample(std::polar(2., 2 * std::numbers::pi * f * i / p.iq_rate()));
        }
        Receiver rx(p, key, search);
        const auto absent = rx.push(input);
        require(std::ranges::none_of(absent, [](const Receipt& r) {
            return r.decision == Decision::data || r.decision == Decision::complete;
        }), "Persistent carriers alone admitted a Matrix message");
        rx.discontinuity();
        for (std::size_t i = 0; i < word.size(); ++i)
            input[i + 3117] += word[i] * Sample(std::polar(.25, 2 * std::numbers::pi * 1.25 * i / p.iq_rate()));
        const auto recovered = [](const auto& events) {
            return events.size() == 2 && events.front().decision == Decision::data &&
                events.front().payload == 173 && events.front().ordinal == 17 &&
                events.back().decision == Decision::complete && events.back().ordinal == 18;
        };
        const auto full = rx.push(input);
        require(recovered(full), "Persistent in-band tones hid weak coherent MFSK or its physical quiet");
        Receiver fresh(p, key, search);
        for (auto& z : input) z *= .0001f;
        std::vector<Receipt> streamed;
        for (std::size_t i = 0; i < input.size(); i += 397)
            for (auto& r : fresh.push(std::span(input).subspan(i, std::min<std::size_t>(397, input.size() - i))))
                streamed.push_back(std::move(r));
        require(recovered(streamed) && std::abs(full.front().score - streamed.front().score) < .002f,
                "MFSK background depended on input gain, push boundaries or pre-gap history");
    }
}

void mfsk_strong_carrier_keeps_data_sensitivity() {
    using namespace datapump;
    using namespace datapump::matrix;
    // The reported 14 MHz, 2 mW, 130 dB, -137 dBm/Hz, 3 dB-reserve
    // Auto geometry. Keep the sampled channel identical across components.
    LinkInputs link{.transmit_dbm=10*std::log10(2.), .path_loss_db=130,
        .noise_dbm_hz=-137, .reserve_db=3, .shift_hz=14e6,
        .shift_oscillator="ic-7100", .spread="ft8-disturbed"};
    link.fhss.mode=FhssMode::fcc;
    const auto plan=plan_link(link);
    const auto& p=plan.profile;
    auto search=plan.search;
    search.keep_detector=search.keep_tone_scope=false;
    const auto key=Crypto::amateur(), wrong=Crypto::temporary();
    // The same scalar normalization must preserve a coherent no-guard
    // transmission, including a large common receive gain change.
    {
        const Profile coherent{.copies=8,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=4};
        Search request{.carrier_radius_hz=0,.spread=false,.mfsk_coherent_symbol=true};
        std::uint16_t coherent_mask=0;
        const auto c=make_mfsk_code(coherent,key,17,coherent_mask);
        auto samples=modulate(coherent,make_schedule(coherent,key,17),173);
        const auto run=[&] {
            detail::MfskBank bank(coherent,request);
            bank.update(0,samples,{});
            return bank.score(c,0,0,6.7f);
        };
        const auto original=run();
        for(auto& z:samples)z*=.0001f;
        const auto scaled=run();
        require(original.word==(173u^coherent_mask) && scaled.word==original.word &&
                original.score>6.7f && std::abs(original.score-scaled.score)<1.e-4f,
                "Matrix MFSK conditioning changed coherent DATA with a common receive gain");
        for(std::size_t i=0; i<samples.size(); ++i)
            samples[i]*=1+float((i/coherent.tone_samples())%4);
        const auto fading=run();
        require(fading.word==original.word && fading.score>6.7f,
                "Matrix MFSK normalization lost coherent DATA with varying tone levels");
        request.mfsk_coherent_symbol=false;
        for(auto& z:samples)z*=1.e4f;
        for(std::size_t i=0; i<samples.size(); ++i) {
            const auto envelope=.5*(1+std::cos(2*std::numbers::pi*i/samples.size()));
            samples[i]+=Sample(std::polar(100.*envelope,
                2*std::numbers::pi*1263*i/coherent.iq_rate()));
        }
        const auto changing_guard=run();
        for(auto& z:samples)z*=.0001f;
        const auto changing_gain=run();
        require(changing_guard.word==original.word && changing_guard.score>6.7f &&
                changing_gain.word==changing_guard.word &&
                std::abs(changing_guard.score-changing_gain.score)<.002f,
                "Matrix non-hopping guard conditioning depended on common receive gain");
    }
    constexpr unsigned ordinal=11, payload=173;
    std::uint16_t mask=0, wrong_mask=0;
    const auto code=make_mfsk_code(p,key,ordinal,mask);
    const auto wrong_code=make_mfsk_code(p,wrong,ordinal,wrong_mask);
    const auto clean=modulate(p,make_schedule(p,key,ordinal),payload);
    const auto n=clean.size();
    Simulation declared;
    apply_declared_simulation(declared,plan);
    const auto cutoff=search.energy_cutoff_for(p,false);
    // Seed 12 reproduced the original miss. The opposite-frequency seed is
    // a holdout at the reserve boundary and tenfold carrier power. The last
    // case uses the declared current spread, 1500 W combined Helper and an
    // explicit blank call. The historical cases keep their 10 Hz / 3 ms law.
    for(const unsigned seed : {12u,213u,421u}) {
        const auto cn0=plan.cn0_db_hz-(seed==213?3:0);
        const auto sigma=std::sqrt(p.iq_rate()/(2*std::pow(10.,cn0/10)));
        const auto offset=seed==12?13.:-11.;
        const auto spread=seed==421?declared.spread_hz:10.;
        const auto delay=std::size_t((seed==421?declared.delay_ms:3.)*.001*p.iq_rate());
        CarrierSettings settings{.data_watts=.002,
            .helper_watts=seed==12?40.:seed==213?400.:1500.,.callsign=seed==421?"":"blah"};
        const CarrierWaveform carrier(p,settings,ordinal,n);
        require(std::abs(carrier.pilot_watts()+carrier.auxiliary_watts()-(settings.helper_watts-.002))<1.e-9,
                "Matrix strong-carrier test clipped the requested Helper power");
        std::vector<Sample> plain(n), mixed(n), beacon(n), background(n), attenuated(n);
        std::mt19937_64 random(seed);
        std::normal_distribution<double> normal;
        channel_model::detail::FixedGaussianRay direct(spread,seed^22), echo(spread,seed^334);
        const auto attenuated_data_scale=std::pow(10.,-1.5);
        double phase=0;
        for(std::size_t i=0; i<n; ++i) {
            if((i+p.dwell_phase(ordinal))%p.dwell_samples()==0)
                phase=std::generate_canonical<double,53>(random)*2*std::numbers::pi;
            const auto rotation=std::polar(1.,phase+2*std::numbers::pi*offset*i/p.iq_rate());
            const auto time=double(i)/p.iq_rate();
            const auto d=std::sqrt(.5)*direct.value(time), e=std::sqrt(.5)*echo.value(time);
            const auto data=std::complex<double>(clean[i])*d+
                (i>=delay?std::complex<double>(clean[i-delay])*e:std::complex<double>{});
            const auto auxiliary=carrier.sample(i)*d+
                (i>=delay?carrier.sample(i-delay)*e:std::complex<double>{});
            const Sample noise{float(sigma*normal(random)),float(sigma*normal(random))};
            plain[i]=Sample(data*rotation)+noise;
            mixed[i]=Sample((data+auxiliary)*rotation)+noise;
            beacon[i]=Sample(auxiliary*rotation)+noise;
            background[i]=noise;
            attenuated[i]=Sample((attenuated_data_scale*data+auxiliary)*rotation)+noise;
        }
        std::array<float,5> scores{};
        unsigned component=0;
        for(const auto* input : {&plain,&mixed,&beacon,&background,&attenuated}) {
            detail::MfskBank bank(p,search);
            bank.update(0,*input,{});
            const auto result=bank.score(code,0,0,cutoff);
            scores[component++]=result.score;
            require(bank.score(wrong_code,0,0,cutoff).score<cutoff,
                    "Matrix strong carrier conditioning admitted an unrelated key");
            if(input==&plain || input==&mixed)
                require(result.word==(payload^mask) && result.score>cutoff,
                        "Matrix strong fading carrier masked otherwise decodable MFSK DATA");
            else require(result.score<cutoff,"Matrix carrier, noise or severely attenuated DATA was admitted as MFSK DATA");
        }
        require(scores[1]>=.9f*scores[0],
                "Matrix strong carrier conditioning lost excessive DATA evidence");
    }
}

void console_carrier_power_and_timing() {
    using namespace datapump::matrix;
    const Profile profile{};
    const double rate = profile.iq_rate_hz();
    const auto samples = static_cast<std::uint64_t>(rate * 2);
    CarrierSettings settings{.data_watts = .01, .helper_watts = 1, .ratio_limit_db = 10};
    const CarrierWaveform capped(profile, settings, 0, samples);
    require(std::abs(capped.pilot_watts() + capped.auxiliary_watts() - .1) < 1.e-12 &&
            std::abs(capped.auxiliary_watts() - .1 * datapump::helper::auxiliary_power_fraction) < 1.e-12,
            "Matrix shared Helper power did not respect the ratio ceiling");

    const CarrierSettings beacon{.data_watts = .002, .helper_watts = 40., .callsign = "K1TEST"};
    const CarrierWaveform paired(profile, beacon, 0, samples);
    const double high_watts = paired.pilot_watts() / (1 + std::pow(10., -.3));
    require(std::abs(high_watts * std::pow(10., -.9) - paired.auxiliary_watts()) < 1.e-10 &&
            std::abs(paired.auxiliary_watts() + paired.pilot_watts() - 39.998) < 1.e-10 &&
            paired.auxiliary_watts() > 3.,
            "Matrix beacon power did not follow both pilots above weak DATA");

    // Measure the emitted components over twenty complete metadata records.
    // The ordinary 8 kHz waveform has no FHSS or burst edges in this aperture.
    {
        Profile ordinary;
        ordinary.waveform = Waveform::mid_15;
        const auto iq_rate = ordinary.iq_rate_hz();
        require(iq_rate == 8000 && !ordinary.fhss.enabled(), "Unexpected Matrix power fixture geometry");
        const CarrierWaveform waveform(ordinary, beacon, 0, static_cast<std::uint64_t>(10 * iq_rate));
        const auto frequencies = carrier_frequencies(ordinary);
        constexpr std::size_t count = 64000;
        const auto first = static_cast<std::uint64_t>(.8 * iq_rate);
        std::vector<std::complex<double>> emitted(count);
        std::complex<double> high{}, low{};
        const auto reference = [&](double hz, double index) {
            return std::polar(1., 2 * std::numbers::pi *
                std::remainder((hz - ordinary.transmit_audio_center_hz()) * index / iq_rate, 1.));
        };
        for (std::size_t i = 0; i < count; ++i) {
            const auto index = double(first + i);
            emitted[i] = waveform.sample(index);
            high += emitted[i] * std::conj(reference(frequencies.high_hz, index));
            low += emitted[i] * std::conj(reference(frequencies.low_hz, index));
        }
        high /= double(count);
        low /= double(count);
        double residual = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const auto index = double(first + i);
            residual += std::norm(emitted[i] - high * reference(frequencies.high_hz, index) -
                                             low * reference(frequencies.low_hz, index));
        }
        const double expected_high = (beacon.helper_watts - beacon.data_watts) /
            (1 + std::pow(10., -.3) + std::pow(10., -.9));
        const double measured_high = std::norm(high) * beacon.data_watts;
        const double measured_low = std::norm(low) * beacon.data_watts;
        const double measured_aux = residual / count * beacon.data_watts;
        require(std::abs(measured_high / expected_high - 1) < .005 &&
                std::abs(measured_low / (expected_high * std::pow(10., -.3)) - 1) < .005 &&
                std::abs(measured_aux / (expected_high * std::pow(10., -.9)) - 1) < .015,
                "Matrix emitted high, low or Auxiliary power disagrees with the 0, -3, -9 dB split");
    }

    const std::array<std::pair<std::string_view, double>, 7> choices{{
        {"+3dB", .01 * std::pow(10., .3)}, {"-3dB", .01 * std::pow(10., -.3)},
        {"-20dB", .0001}, {"40W", 40}, {"4W", 4}, {"100mW", .1}, {"2mW", .002}}};
    for (const auto& [choice, watts] : choices) {
        settings.aux_only = choice;
        const CarrierWaveform auxiliary(profile, settings, 0, samples);
        require(auxiliary.pilot_watts() == 0 && std::abs(auxiliary.auxiliary_watts() - watts) < 1.e-12,
                "Matrix Aux-only selection emitted pilots or used the wrong power");
        // Measure one complete, ungated 400 ms record away from the burst edges.
        double mean = 0;
        constexpr unsigned count = 3200;
        for (unsigned i = 0; i < count; ++i)
            mean += std::norm(auxiliary.sample(rate * (.8 + .4 * (i + .5) / count)));
        mean /= count;
        require(std::abs(mean / (watts / settings.data_watts) - 1) < .003,
                "Matrix auxiliary waveform mean does not match the selected power");
    }

    settings.aux_only = "2mW";
    settings.callsign.clear();
    const CarrierWaveform blank(profile, settings, 0, samples);
    settings.callsign = "K1TEST";
    const CarrierWaveform named(profile, settings, 0, samples);
    double difference = 0, blank_energy = 0;
    for (unsigned i = 0; i < 512; ++i) {
        const auto t = rate * (.212 + .18 * (i + .5) / 512);
        blank_energy += std::norm(blank.sample(t));
        difference += std::norm(blank.sample(t) - named.sample(t));
    }
    require(blank_energy > 0 && difference > .01 * blank_energy,
            "Matrix blank callsign suppressed the auxiliary or named metadata was ignored");

    // Pilots remain phase coherent across a DATA word boundary, even when
    // the boundary falls inside a metadata record.
    settings.aux_only = "Off";
    settings.helper_watts = .03;
    settings.ratio_limit_db = 20;
    const auto boundary = profile.word_offset(0, 1);
    const CarrierWaveform continuous(profile, settings, 0, boundary * 2);
    const auto frequencies = carrier_frequencies(profile);
    const auto pilot_projection = [&](double first) {
        std::complex<double> sum{};
        constexpr unsigned count = 256;
        for (unsigned i = 0; i < count; ++i) {
            const double index = first + i;
            const double cycles = (frequencies.high_hz - profile.transmit_audio_center_hz()) * index / rate;
            sum += continuous.sample(index) * std::polar(1., -2 * std::numbers::pi * cycles);
        }
        return sum / double(count);
    };
    const auto before = pilot_projection(double(boundary) - 512);
    const auto after = pilot_projection(double(boundary) + 256);
    require(std::abs(before) > .1 && std::abs(after - before) < .03 * std::abs(before),
            "Matrix pilot phase or amplitude reset at a DATA word boundary");

    Profile short_hop{.copies = 1, .waveform = Waveform::fast_62};
    Profile long_hop = short_hop;
    configure_fhss(short_hop, Fhss{.mode = FhssMode::list, .dwell_ms = 400, .shifts_hz = {145e6, 146e6}});
    configure_fhss(long_hop, Fhss{.mode = FhssMode::list, .dwell_ms = 4000, .shifts_hz = {145e6, 146e6}});
    const CarrierWaveform short_carrier(short_hop, settings, 0, short_hop.iq_rate() * 9);
    const CarrierWaveform long_carrier(long_hop, settings, 0, long_hop.iq_rate() * 9);
    const auto at = [](const CarrierWaveform& carrier, const Profile& p, double t) {
        return std::abs(carrier.sample(t * p.iq_rate_hz()));
    };
    require(at(short_carrier, short_hop, .01) == 0 && at(long_carrier, long_hop, .01) == 0 &&
            at(short_carrier, short_hop, .05) > .1 && at(long_carrier, long_hop, .05) == 0 &&
            at(short_carrier, short_hop, .39) == 0 && at(long_carrier, long_hop, .39) > .1 &&
            at(long_carrier, long_hop, 4.01) == 0,
            "Matrix Helper did not follow the selected physical FHSS dwell gates");

    bool rejected = false;
    try {
        Profile sub9;
        sub9.waveform = Waveform::sub9;
        (void)CarrierWaveform(sub9, settings, 0, 100);
    } catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "Matrix accepted a carrier waveform outside the Sub9 IQ bandwidth");
}

void console_carrier_preserves_quiet_slots() {
    using namespace datapump::matrix;
    Profile profile{.copies = 1, .cells_per_tone = short_wide_offset_hold,
        .position_pool = PositionPool::hf_wide_offset, .address_mode = AddressMode::utc,
        .waveform = Waveform::fast_62, .wide_eme_capture = true};
    const auto key = datapump::Crypto::amateur();
    const std::array<std::uint16_t, 3> payloads{173, quiet_transmit_slot, 991};
    Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 0,
                  .workers = 1, .compute = Compute::cpu};
    Simulation simulation;
    simulation.channel = Channel::flat;
    simulation.carrier_hz = simulation.drift_hz_per_second = simulation.clock_ppm = 0;
    simulation.delay_ms = simulation.spread_hz = 0;
    simulation.inter_message_quiet_slots = 1;
    simulation.carrier = CarrierSettings{.data_watts = .01, .helper_watts = .02};
    bool quiet = false, resumed = false, silent = true;
    std::stop_source stop;
    try {
        (void)simulate(profile, key, search, payloads, simulation, [](SessionUpdate) {}, stop.get_token(),
            [&](CaptureRow row) {
                const auto word = profile.word_index(0, row.first_sample);
                if (word == 1) {
                    quiet = true;
                    silent &= std::ranges::all_of(std::span(row.iq).first(row.sample_count),
                        [](Sample sample) { return sample == Sample{}; });
                } else if (word == 2) {
                    resumed = std::ranges::any_of(std::span(row.iq).first(row.sample_count),
                        [](Sample sample) { return sample != Sample{}; });
                    stop.request_stop();
                }
            });
    } catch (const std::runtime_error& error) {
        if (std::string_view(error.what()) != "Matrix simulation cancelled") throw;
    }
    require(quiet && silent && resumed, "Matrix carrier crossed a scheduled quiet slot or failed to resume");
}

void simulation_uses_fresh_gaussian_background() {
    using namespace datapump::matrix;
    const Profile profile{.copies = 1};
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 1> payloads{173};
    constexpr std::size_t prefix_samples = 16 * cell_samples;
    const Simulation channel{.channel = Channel::flat, .block_en0_db = 30, .seed = 391,
        .carrier_hz = 0, .drift_hz_per_second = 0, .clock_ppm = 0, .arrival_seconds = 4,
        .delay_ms = 0, .spread_hz = 0};
    const Search search{.ordinal_count = 1, .carrier_radius_hz = 0, .workers = 1, .compute = Compute::cpu,
        .keep_detector = false, .spread = false, .acquisition_window_samples = 0};

    const auto capture_prefix = [&] {
        std::vector<Sample> prefix;
        prefix.reserve(prefix_samples);
        (void)simulate(profile, key, search, payloads, channel, [](SessionUpdate) {}, {}, {}, {},
            [&](CaptureRow row) {
                if (row.first_sample == prefix.size() && row.first_sample < prefix_samples)
                    prefix.insert(prefix.end(), row.iq.begin(), row.iq.begin() + row.sample_count);
            });
        require(prefix.size() == prefix_samples, "Matrix did not report the full noise-only capture prefix");
        return prefix;
    };
    const auto first = capture_prefix();
    const auto second = capture_prefix();
    require(first != second, "Matrix reused background noise when the propagation seed was unchanged");

    // Before the source arrives, I and Q should be independent N(0, 1) after
    // rescaling by the programmed per-component variance. Tolerances are
    // deliberately wider than six sampling standard deviations at this size.
    const double sigma = std::sqrt(static_cast<double>(profile.block_samples()) /
                                   (2 * std::pow(10., channel.block_en0_db / 10.)));
    for (const auto* prefix : {&first, &second}) {
        double sum_i = 0, sum_q = 0, power_i = 0, power_q = 0, cross = 0;
        std::size_t tails_i = 0, tails_q = 0;
        for (const auto sample : *prefix) {
            const double i = sample.real() / sigma;
            const double q = sample.imag() / sigma;
            sum_i += i;
            sum_q += q;
            power_i += i * i;
            power_q += q * q;
            cross += i * q;
            tails_i += std::abs(i) > 2;
            tails_q += std::abs(q) > 2;
        }
        constexpr double count = prefix_samples;
        require(std::abs(sum_i / count) < .075 && std::abs(sum_q / count) < .075 &&
                std::abs(cross / count) < .075,
                "Matrix background is biased or correlates its I and Q components");
        require(std::abs(power_i / count - 1) < .12 && std::abs(power_q / count - 1) < .12,
                "Matrix Gaussian background no longer matches the requested block E/N0");
        require(tails_i / count > .03 && tails_i / count < .06 &&
                tails_q / count > .03 && tails_q / count < .06,
                "Matrix background lost the expected Gaussian tails");
    }
}

void false_admission_simulation() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    const Profile profile{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    constexpr double short_seconds = 2.048;
    const auto short_samples = static_cast<std::uint64_t>(short_seconds * profile.iq_rate_hz());
    Search search;
    search.carrier_radius_hz = 0;
    search.workers = 2;
    search.compute = Compute::cpu;
    search.keep_detector = false;
    search.spread = false;
    // These controls exercise transport and coverage with fresh noise and a
    // fresh wrong key. Suppress DATA decisions so their result is repeatable.
    search.acquisition_energy_cutoff = 1.e9f;
    search.coherent_cutoff = 1.e9f;
    Simulation channel{.channel = Channel::flat, .block_en0_db = 30, .seed = 92318,
        .arrival_seconds = 0, .delay_ms = 0, .spread_hz = 0,
        .scheduled_data_utc = UtcTime{std::chrono::seconds{1'800'000'000}},
        .oscillators = SimulationOscillators{.wander = false}};

    const auto run = [&](FalseAdmissionStimulus stimulus) {
        channel.false_admission = FalseAdmissionSimulation{stimulus, short_seconds};
        FalseAdmissionReport report;
        std::uint64_t processed = 0, horizon = 0;
        unsigned updates = 0;
        const auto work = simulate(profile, key, search, {}, channel, [&](SessionUpdate update) {
            ++updates;
            require(update.false_admission.has_value(), "False-admission capture omitted coverage");
            if (!horizon) horizon = update.input_frames_total;
            require(horizon == update.input_frames_total && update.input_frames_processed >= processed &&
                    update.input_frames_processed <= horizon && update.receipts.empty(),
                    "False-admission capture changed its horizon, moved backward, or unexpectedly admitted DATA");
            require(update.false_admission->scored_samples >= report.scored_samples,
                    "False-admission searched exposure moved backward");
            processed = update.input_frames_processed;
            report = *update.false_admission;
        });
        require(updates >= 2 && !work.input_gaps && !work.acquisition_exhausted && processed == work.received &&
                horizon > processed && processed >= short_samples + profile.block_samples() &&
                work.scored_through > profile.block_samples() && report.required_samples == short_samples &&
                report.completed && report.scored_samples >= short_samples && report.scored_samples < processed &&
                !report.scanned_samples && !report.settling_samples &&
                (report.in_band_words > 0) == (stimulus == FalseAdmissionStimulus::wrong_key) &&
                report.transmitted_words == report.in_band_words,
                "False-admission capture did not cover the required searched time and source activity");
        return report;
    };
    const auto background = run(FalseAdmissionStimulus::background);
    const auto wrong_key = run(FalseAdmissionStimulus::wrong_key);
    require(background.interference == FalseAdmissionInterference::few && background.impulses > 0 &&
            background.interference == wrong_key.interference && background.impulses == wrong_key.impulses,
            "Matching false-admission seeds changed the impulse scenario between stimuli");

    channel.false_admission = FalseAdmissionSimulation{FalseAdmissionStimulus::background, 1200.,
        false, std::chrono::milliseconds{1}};
    FalseAdmissionReport limited;
    (void)simulate(profile, key, search, {}, channel, [&](SessionUpdate update) {
        limited = update.false_admission.value();
    });
    require(limited.compute_limit_reached && !limited.completed &&
            limited.scored_samples >= 2ULL * profile.block_samples() && limited.scored_samples < limited.required_samples,
            "False-admission compute limit stopped too early or passed incomplete exposure");

    // Retain coverage for large, explicitly requested direct simulations.
    // Plan a 60-hour 32 kHz Acoustic-class horizon, then cancel
    // cooperatively after the first nonempty capture update.
    channel.seed = 92319;
    channel.false_admission = FalseAdmissionSimulation{FalseAdmissionStimulus::background, 60. * 3600};
    std::stop_source cancellation;
    bool cancelled = false, progressed = false;
    try {
        (void)simulate(profile, key, search, {}, channel, [&](SessionUpdate update) {
            require(update.false_admission && update.false_admission->required_samples == 6'912'000'000ULL &&
                    update.input_frames_total >= update.false_admission->required_samples &&
                    update.false_admission->interference == FalseAdmissionInterference::none &&
                    !update.false_admission->impulses,
                    "False-admission capture truncated the 60-hour sample coordinates");
            if (update.input_frames_processed) {
                require(update.input_frames_processed < 30 * profile.iq_rate_hz(),
                        "False-admission simulation did not publish cancellable progress promptly");
                progressed = true;
                cancellation.request_stop();
            }
        }, cancellation.get_token());
    } catch (const std::runtime_error& error) {
        if (std::string_view(error.what()) != "Matrix simulation cancelled") throw;
        cancelled = true;
    }
    require(progressed && cancelled, "False-admission capture ignored cooperative cancellation");

    // The dated coded receiver can ingest a full minute in one push.
    // Require an early, cancellable update with actual scored exposure
    // for both stimuli on a five-word page. Bound exposure relative to
    // the actual history requirement, which can exceed 16 s at depth 32.
    const Profile coded{.copies=1,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_62,
                        .coded_mfsk=true,.mfsk_looks=1,.mfsk_page_search=true};
    for (auto stimulus : {FalseAdmissionStimulus::background, FalseAdmissionStimulus::wrong_key}) {
        auto trial = channel;
        trial.false_admission = FalseAdmissionSimulation{stimulus, 1200.};
        std::stop_source cancel;
        bool observed = false;
        try {
            (void)simulate(coded, key, search, {}, trial, [&](SessionUpdate u) {
                if (!u.false_admission || !u.false_admission->scored_samples) return;
                const auto fill = u.processing.acquisition_fill_samples;
                require(!u.false_admission->completed && fill >= coded.mfsk_history_span() &&
                        u.input_frames_processed <= fill + 3 * coded.block_samples(),
                        "Coded false-admission progress waited for a full slab");
                require(u.false_admission->scored_samples + fill <= u.input_frames_processed,
                        "Coded false-admission progress credited unsearched input");
                observed = true;
                cancel.request_stop();
            }, cancel.get_token());
            require(false, "Coded false-admission search ignored early cancellation");
        } catch (const std::runtime_error& error) {
            if (std::string_view(error.what()) != "Matrix simulation cancelled") throw;
        }
        require(observed, "Coded false-admission search never reported exposure");
    }

    // Bypass the ordinary keyed opening check through the existing manual
    // Helper-assisted search, with Helper TX off and permissive DATA
    // thresholds. Noise alone must stop the trial on a real DATA receipt.
    const Profile permissive{.copies = 2, .position_pool = PositionPool::hf_guarded_128,
        .address_mode = AddressMode::utc};
    search.helper_assistance = true;
    search.acquisition_energy_cutoff = .01f;
    search.coherent_cutoff = .01f;
    unsigned admissions = 0;
    FalseAdmissionReport stopped;
    const auto work = simulate(permissive, key, search, {}, channel, [&](SessionUpdate update) {
        require(update.false_admission.has_value(), "False-admission failure omitted coverage");
        admissions += static_cast<unsigned>(std::ranges::count(update.receipts, Decision::data, &Receipt::decision));
        stopped = *update.false_admission;
    });
    require(admissions && !stopped.completed && !stopped.transmitted_words &&
            stopped.scored_samples < stopped.required_samples &&
            work.received < 3 * permissive.block_samples(),
            "False-admission simulation continued after admitting background noise");
}

void simulation_interleaved_transmit_source() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    const Profile profile{.copies = 4, .cells_per_tone = 400};
    constexpr std::array<std::uint16_t, 2> payloads{173, 991};
    Search search{.first_ordinal = 25, .ordinal_count = 1, .carrier_radius_hz = 0, .workers = 1};
    const Simulation channel{.channel = Channel::flat, .carrier_hz = 0, .drift_hz_per_second = 0,
        .clock_ppm = 0, .arrival_seconds = 0, .delay_ms = 0, .spread_hz = 0};
    const std::array schedules{make_schedule(profile, key, search.first_ordinal),
                               make_schedule(profile, key, search.first_ordinal + 1)};
    const auto expected_rows = payloads.size() * profile.tone_count();
    std::size_t visits = 0;
    std::size_t excerpts = 0;
    std::stop_source stop;
    bool exact = true, cancelled = false;
    try {
        (void)simulate(profile, key, search, payloads, channel, [](SessionUpdate) {},
            stop.get_token(), [&](CaptureRow row) {
                const auto word = visits / profile.tone_count();
                const auto slot = visits % profile.tone_count();
                std::array<Sample, cell_samples> expected;
                detail::long_tone_cell(schedules[word], payloads[word], slot, expected);
                // The scope samples the first cell, including the real
                // preceding join even when it crosses a word boundary.
                const auto tone_at = [&](std::size_t visit) {
                    const auto w = visit / profile.tone_count();
                    return selected_tone(schedules[w].tones[visit % profile.tone_count()],
                                         payloads[w] ^ schedules[w].word_mask);
                };
                const auto support = visits ? detail::transition_support(profile) : 0u;
                for (unsigned i = 0; i < support; ++i) {
                    const auto rotation = detail::rolling_rotation(profile, tone_at(visits - 1),
                                                                   tone_at(visits), true, i);
                    exact &= std::abs(row.iq[i] - expected[i] * Sample(rotation)) < 2.e-6f;
                }
                exact &= row.first_sample == visits * profile.tone_samples() &&
                    row.sample_count == cell_samples &&
                    std::equal(expected.begin() + support, expected.end(), row.iq.begin() + support) &&
                    row.snapshot_step_samples == profile.tone_samples() && !row.gap_before && !row.noise_reference_db;
                if (++visits == expected_rows) stop.request_stop();
            }, [&](ScopeTone tone) {
                exact &= tone.sampled_excerpt && tone.phase_alignment_verified &&
                    tone.first_sample == excerpts * profile.tone_samples() &&
                    tone.end_sample - tone.first_sample == profile.spacing_interval_samples();
                ++excerpts;
            });
    } catch (const std::runtime_error& error) {
        cancelled = std::string_view(error.what()) == "Matrix simulation cancelled";
    }
    require(exact && cancelled && visits == expected_rows && excerpts == expected_rows,
            "Matrix simulated source lost an interleaved visit, used the wrong address or misdated a scope excerpt");
}

void parallel_long_simulation_preserves_channel() {
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .cells_per_tone = 400, .address_mode = AddressMode::utc};
    constexpr std::array<std::uint16_t, 1> payloads{173};
    auto key = datapump::Crypto::amateur();
    Simulation channel{.channel = Channel::diffuse, .block_en0_db = 100, .seed = 6719,
        .arrival_seconds = 3.17, .delay_ms = 1., .spread_hz = .5};
    channel.capture_clock_offset = std::chrono::milliseconds(-5750);
    channel.oscillators = SimulationOscillators{.clock_bound_ppm = 100, .rf_bound_ppm = 1,
        .shift_hz = 30e6, .phase_rad_sqrt_s = .04};
    channel.path_gains = {{{50., 36.}, -5.}, {{330., 41.}, std::nullopt}};
    struct Row {
        std::uint64_t offset;
        std::size_t samples;
        std::uint64_t step;
        std::array<Sample, 8> points;
    };
    const double variance = profile.block_samples() * 1e-10;
    const auto capture = [&](unsigned workers) {
        const Search search{.ordinal_count = 1, .carrier_radius_hz = 31.25f, .workers = workers,
            .compute = Compute::cpu, .keep_detector = false, .acquisition_window_samples = 0};
        std::vector<Row> saved;
        bool valid_metadata = true;
        bool valid_spectrum = true;
        std::size_t spectra = 0, bins_in_quiet = 0;
        std::uint64_t averaged_through = 0, capture_end = 0;
        double quiet_power = 0, largest_data_bin = 0;
        const auto result = simulate(profile, key, search, payloads, channel,
            [&](SessionUpdate update) { capture_end = update.input_frames_total; }, {}, {}, {},
            [&](CaptureRow row) {
                const auto expected_noise_db = 10 * std::log10(variance / double(row.sample_count));
                valid_metadata &= !row.gap_before && row.noise_reference_db &&
                    std::abs(*row.noise_reference_db - expected_noise_db) < 1e-4;
                if (const auto& spectrum = row.averaged_spectrum) {
                    ++spectra;
                    const auto end = row.first_sample + row.sample_count;
                    constexpr std::size_t fft_samples = 2048; // 0.5 Hz spread at 3,200 samples/s.
                    const auto measured = spectrum->fft_samples * spectrum->looks;
                    const auto span = end - averaged_through;
                    valid_spectrum &= (saved.size() % 4 == 0 || end == capture_end) &&
                        spectrum->first_sample == averaged_through &&
                        spectrum->fft_samples == fft_samples && spectrum->power_db.size() == fft_samples &&
                        spectrum->looks > 0 && spectrum->looks <= 256 && measured <= span &&
                        measured <= std::max<std::uint64_t>(span / 4, fft_samples) &&
                        spectrum->noise_reference_db &&
                        std::abs(*spectrum->noise_reference_db - 10 * std::log10(variance / fft_samples)) < 1e-4;
                    if (const auto reference = spectrum->noise_reference_db) {
                        if (spectrum->first_sample > profile.block_samples() + 5 * profile.iq_rate()) {
                            for (const auto db : spectrum->power_db)
                                quiet_power += std::pow(10., (db - *reference) / 10.);
                            bins_in_quiet += spectrum->power_db.size();
                        } else if (end < profile.block_samples() && !spectrum->power_db.empty()) {
                            const auto peak = *std::ranges::max_element(spectrum->power_db);
                            largest_data_bin = std::max(largest_data_bin, double(peak - *reference));
                        }
                    }
                    averaged_through = end;
                }
                Row values{row.first_sample, row.sample_count, row.snapshot_step_samples, {}};
                for (unsigned i = 0; i < values.points.size(); ++i)
                    values.points[i] = row.iq[std::min<std::size_t>(i * 64, row.sample_count - 1)];
                saved.push_back(values);
            });
        constexpr std::size_t mib = 1024 * 1024;
        const auto buffered_limit = workers == 1 ? 16 * mib : 25 * mib;
        require(result.simulation_work && result.simulation_work->render_lanes == workers &&
                result.simulation_work->peak_buffer_bytes <= buffered_limit && !result.input_gaps,
                "Matrix long replay did not use bounded render lanes or preserve capture continuity");
        if (workers > 1)
            require(result.simulation_work->peak_buffer_bytes > 16 * mib,
                    "Matrix parallel replay did not stage the next oscillator slab");
        require(valid_metadata && saved.size() > 1 && saved.size() <= simulation_capture_row_limit &&
                saved.front().offset == 0 && saved.front().step > cell_samples &&
                saved.back().offset + saved.back().samples == result.received,
                "Matrix sparse replay lost its fixed noise reference or capture endpoints");
        const auto regular_spectra = (saved.size() - 1) / 4;
        require(valid_spectrum && spectra >= regular_spectra && spectra <= regular_spectra + 1 &&
                bins_in_quiet > 10000 &&
                std::abs(quiet_power / bins_in_quiet - 1.) < .02 && largest_data_bin > 15.,
                "Matrix averaged replay lost its bounded cadence, actual tone power or calibrated quiet floor");
        for (std::size_t i = 1; i < saved.size(); ++i) {
            const auto distance = saved[i].offset - saved[i - 1].offset;
            require(saved[i].step == saved.front().step && distance > 0 &&
                    (i + 1 < saved.size() ? distance == saved[i].step : distance <= saved[i].step),
                    "Matrix replay presented sparse snapshots at the wrong cadence");
        }
        return saved;
    };
    const auto serial = capture(1);
    const auto parallel = capture(4);
    require(!serial.empty() && serial.size() == parallel.size(), "Matrix long replay lost captured rows");
    double error = 0.;
    for (std::size_t i = 0; i < serial.size(); ++i) {
        require(serial[i].offset == parallel[i].offset, "Matrix parallel capture reordered replay rows");
        for (std::size_t j = 0; j < serial[i].points.size(); ++j)
            error += std::norm(serial[i].points[j] - parallel[i].points[j]);
    }
    const double mean_error = error / (serial.size() * serial.front().points.size());
    require(mean_error > 1.5 * variance && mean_error < 2.5 * variance,
            "Matrix parallel replay changed the channel or lost independent background noise");
}

void simulated_path_gain_and_impulses() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    const Profile profile{.copies = 1};
    constexpr std::array<std::uint16_t, 1> payloads{173};
    const Search search{.ordinal_count = 1, .carrier_radius_hz = 0, .workers = 1, .compute = Compute::cpu,
        .keep_detector = false, .spread = false, .configured_start = true};
    Simulation channel{.channel = Channel::flat, .block_en0_db = 100, .carrier_hz = 0,
        .drift_hz_per_second = 0, .clock_ppm = 0, .arrival_seconds = 0, .delay_ms = 0, .spread_hz = 0};
    channel.path_gains = {{{1., .5}, std::nullopt}, {{.25, .5}, 20 * std::log10(2.)}};
    channel.impulses = {{{1.25, .125}, 30.}};
    constexpr std::array windows{
        SimulationInterval{0, .25}, SimulationInterval{.25, .5},
        SimulationInterval{1, .25}, SimulationInterval{1.25, .125}, SimulationInterval{1.5, .25}};
    std::array<double, windows.size()> power{};
    std::array<std::size_t, windows.size()> samples{};
    unsigned data_seen = 0, closures = 0;
    (void)simulate(profile, key, search, payloads, channel, [&](SessionUpdate update) {
        for (const auto& receipt : update.receipts) {
            if (receipt.decision == Decision::data && receipt.payload == payloads.front()) ++data_seen;
            if (receipt.decision == Decision::complete) ++closures;
        }
    }, {}, {}, {}, [&](CaptureRow row) {
        for (std::size_t i = 0; i < row.sample_count; ++i) {
            const auto time = double(row.first_sample + i) / profile.iq_rate();
            for (std::size_t w = 0; w < windows.size(); ++w) {
                const auto [start, duration] = windows[w];
                if (time >= start && time < start + duration) {
                    power[w] += std::norm(row.iq[i]);
                    ++samples[w];
                }
            }
        }
    });
    for (std::size_t w = 0; w < windows.size(); ++w) {
        require(samples[w] == std::size_t(windows[w].duration_seconds * profile.iq_rate()),
                "Matrix receive observer did not span a stress interval");
        power[w] /= samples[w];
    }
    const auto background = profile.block_samples() * 1e-10;
    // Only the first measurement window includes the DATA key-up taper.
    const auto ramp = std::lround(.004 * profile.iq_rate());
    double startup_energy = samples[0] - ramp;
    for (long i = 0; i < ramp; ++i)
        startup_energy += std::pow(.5 - .5 * std::cos(std::numbers::pi * i / (ramp - 1)), 2);
    require(std::abs(power[0] - startup_energy / samples[0]) < .01 && std::abs(power[1] - 4.) < .01 &&
            std::abs(power[4] - 1.) < .01,
            "Matrix timed path gain did not scale the signal or restore it on time");
    require(std::abs(power[2] / background - 1.) < .25 &&
            std::abs(power[3] / (1001. * background) - 1.) < .25,
            "Matrix blackout removed background noise or added the wrong broadband impulse power");
    require(data_seen == 1 && closures == 1,
            "Matrix timed capture stress interrupted DATA or scored quiet processing");

    const auto reject_settings = [&](std::string_view detail) {
        bool rejected = false;
        try {
            (void)simulate(profile, key, search, payloads, channel, [](SessionUpdate) {});
        } catch (const std::invalid_argument& error) {
            rejected = std::string_view(error.what()).find(detail) != std::string_view::npos;
        }
        require(rejected, "Matrix accepted an invalid capture stress setting");
    };
    channel.path_gains.push_back({{.5, .75}, std::nullopt});
    reject_settings("overlap");
    channel.path_gains.clear();
    channel.impulses[0].interval = {1000., .1};
    reject_settings("inside the capture");

    // A relay trajectory is timed from the first DATA arrival, even when the
    // capture starts early and a Helper leads DATA. Keep adjacent boundaries
    // exact despite the distinct double representations of .1 + .2 and .3.
    const Profile guarded{.copies = 2, .position_pool = PositionPool::hf_guarded_128};
    auto unaligned = search;
    unaligned.configured_start = false;
    channel.impulses.clear();
    channel.arrival_seconds = .125;
    channel.helper = HelperTransmit{.lead_seconds = .15, .high_pilot_to_data_db = -60,
                                    .auxiliary_to_data_db = std::nullopt};
    channel.path_gains_from_data = true;
    channel.path_gains = {{{.1, .2}, std::nullopt}, {{.3, .1}, 20 * std::log10(2.)}};
    const auto rate = guarded.iq_rate();
    const auto origin = rate / 8 + channel.helper->lead_samples();
    std::size_t checked = 0, mismatched = 0;
    (void)simulate(guarded, key, unaligned, payloads, channel, [](SessionUpdate) {}, {}, {}, {},
        [&](CaptureRow row) {
            for (std::size_t i = 0; i < row.sample_count; ++i) {
                const auto frame = row.first_sample + i;
                if (frame < origin + rate / 20 || frame >= origin + rate / 2) continue;
                const auto sample = frame - origin;
                const auto amplitude = sample < rate / 10 ? 1. : sample < 3 * rate / 10 ? 0. :
                    sample < 4 * rate / 10 ? 2. : 1.;
                ++checked;
                if (std::abs(std::abs(row.iq[i]) - amplitude) > .05) ++mismatched;
            }
        });
    require(checked == rate / 2 - rate / 20 && mismatched == 0,
            "Matrix DATA-relative path gain missed the Helper lead, arrival or a shared sample boundary");
}

void simulated_data_outages() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 2> payloads{173, 991};
    const auto check = [&](const Profile& profile) {
        const auto rolling = profile.long_tone_energy();
        const Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 0,
            .workers = 1, .compute = Compute::cpu, .keep_detector = false, .spread = false, .configured_start = true};
        Simulation channel{.channel = Channel::flat, .block_en0_db = 80, .carrier_hz = 0, .drift_hz_per_second = 0,
            .clock_ppm = 0, .arrival_seconds = 0, .delay_ms = 0, .spread_hz = 0};
        const auto tones = unsigned(profile.tone_count());
        channel.data_outages = {{0, 5, tones / 3}, {1, 16, 3}};
        const auto tone_samples = profile.tone_samples();
        const auto step = rolling ? tone_samples : std::size_t(cell_samples);
        const auto data_end = profile.block_samples() * payloads.size();
        const auto is_muted = [&](std::uint64_t sample) {
            if (sample >= data_end) return false;
            const auto& outage = channel.data_outages[sample / profile.block_samples()];
            const auto tone = (sample % profile.block_samples()) / tone_samples;
            return tone >= outage.first_tone && tone - outage.first_tone < outage.tone_count;
        };
        std::stop_source stop;
        std::size_t source_rows = 0, quiet = 0;
        bool contiguous_source = true, expected_source_power = true;
        std::vector<std::uint16_t> words_seen;
        std::array<std::size_t, 2> muted_capture_samples{};
        std::array<double, 2> muted_capture_energy{};
        bool cancelled = false;
        try {
            const auto result = simulate(profile, key, search, payloads, channel, [&](SessionUpdate update) {
                for (const auto& receipt : update.receipts) {
                    if (receipt.decision == Decision::data) words_seen.push_back(*receipt.payload);
                    if (receipt.decision == Decision::complete) ++quiet;
                }
            }, stop.get_token(), [&](CaptureRow row) {
                contiguous_source &= row.first_sample == source_rows * step;
                for (unsigned i = 0; i < row.sample_count; ++i) {
                    const auto power = std::norm(row.iq[i]);
                    const auto index = row.first_sample + i;
                    const auto edge = std::min(index, data_end - 1 - index);
                    const auto ramp = std::lround(.004 * profile.iq_rate());
                    const auto gain = !rolling && edge < static_cast<std::size_t>(ramp)
                        ? .5 - .5 * std::cos(std::numbers::pi * edge / (ramp - 1)) : 1.;
                    expected_source_power &= is_muted(index) ? power == 0.f : std::abs(power - gain * gain) < 1.e-4;
                }
                if (++source_rows == data_end / step && rolling) stop.request_stop();
            }, {}, [&](CaptureRow row) {
                require(!row.gap_before, "Matrix DATA outage created an artificial gap in capture");
                for (unsigned i = 0; i < row.sample_count; ++i) {
                    const auto sample = row.first_sample + i;
                    if (!is_muted(sample)) continue;
                    const auto word = sample / profile.block_samples();
                    ++muted_capture_samples[word];
                    muted_capture_energy[word] += std::norm(row.iq[i]);
                }
            });
            require(!result.input_gaps && result.simulation_work && result.simulation_work->render_cpu.units == result.received,
                    "Matrix DATA outage changed CPU rendering placement or capture continuity");
        } catch (const std::runtime_error& error) {
            if (!rolling || std::string_view(error.what()) != "Matrix simulation cancelled") throw;
            cancelled = true;
        }
        require(source_rows == data_end / step, "Matrix DATA outage changed source duration");
        require(contiguous_source, "Matrix outage removed or reordered transmitted samples");
        require(expected_source_power, "Matrix DATA outage muted the wrong transmitted tone or word");
        if (rolling) {
            require(cancelled, "Matrix rolling DATA outage fixture did not stop after validating source rows");
        } else {
            require(std::ranges::equal(words_seen, payloads) && quiet == 1,
                    "Matrix DATA outages broke ordered reception or physical completion");
            const auto noise = profile.block_samples() * 1.e-8;
            for (std::size_t word = 0; word < payloads.size(); ++word) {
                const auto count = channel.data_outages[word].tone_count * tone_samples;
                require(muted_capture_samples[word] == count &&
                        std::abs(muted_capture_energy[word] / (count * noise) - 1.) < .1,
                        "Matrix DATA outage failed to retain background noise over its exact duration");
            }
        }
        const auto invalid = [&](std::vector<SimulationDataOutage> outages) {
            channel.data_outages = std::move(outages);
            try {
                (void)simulate(profile, key, search, payloads, channel, [](SessionUpdate) {});
            } catch (const std::invalid_argument&) {
                return;
            }
            throw std::runtime_error("Matrix accepted an invalid DATA outage interval");
        };
        invalid({{0, 5, tones / 3 + 1}});
        invalid({{0, tones - 1, 2}});
        invalid({{0, 5, 2}, {0, 9, 2}});
        invalid({{payloads.size(), 5, 2}});
    };
    check(Profile{.copies = 2});
    check(Profile{.copies = 4, .cells_per_tone = 400});
}

std::vector<datapump::matrix::Schedule> reference_train(const datapump::matrix::Profile& p,
        const datapump::Crypto& key, std::size_t count, std::optional<datapump::matrix::UtcTime> opening = {}) {
    using namespace datapump::matrix;
    std::vector<Schedule> schedules(count);
    for (std::size_t i = 0; i < count; ++i) {
        if (!opening) schedules[i] = make_schedule(p, key, i * p.address_step());
        else if (!i) schedules[i] = make_utc_opening_schedule(p, key, utc_opening_address(*opening, p));
        else schedules[i] = make_schedule(p, key, utc_transmit_word_address(p, *opening, i));
    }
    return schedules;
}

datapump::matrix::DataNeighbors active_neighbors(std::span<const datapump::matrix::Schedule> schedules,
                                                 std::span<const std::uint16_t> payloads, std::size_t i) {
    using namespace datapump::matrix;
    DataNeighbors adjacent{i > 0, i + 1 < payloads.size()};
    if (adjacent.previous) {
        const auto& before = schedules[i - 1];
        adjacent.previous_tone = selected_tone(before.tones.back(), payloads[i - 1] ^ before.word_mask);
    }
    if (adjacent.next) {
        const auto& after = schedules[i + 1];
        adjacent.next_tone = selected_tone(after.tones.front(), payloads[i + 1] ^ after.word_mask);
    }
    return adjacent;
}

void simulated_wrong_key_overlap_levels() {
    using namespace datapump::matrix;
    using namespace std::chrono;
    const Profile profile{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 5> payloads{0x155, 0x2a3, 0x0c7, 0x31d, 0x188};
    Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 0,
        .workers = 2, .compute = Compute::cpu, .keep_detector = false, .spread = false,
        .configured_start = true};
    const auto opening = utc_data_start_at_or_after(UtcTime{seconds{1'800'000'000}}, profile.utc_opening_period());
    const auto tones = static_cast<unsigned>(profile.tone_count());
    const auto tone_samples = profile.tone_samples();
    const auto block = profile.block_samples();
    const auto data_samples = payloads.size() * block;
    const auto outage_count = tones / 16;
    Simulation base{.channel = Channel::flat, .block_en0_db = 100., .arrival_seconds = 0.,
        .delay_ms = 0., .spread_hz = 0., .scheduled_data_utc = opening,
        .oscillators = SimulationOscillators{.wander = false}};
    base.data_outages.reserve(payloads.size());
    for (std::size_t word = 0; word < payloads.size(); ++word)
        base.data_outages.push_back({word, unsigned(2 + word % (tones - outage_count - 4)), outage_count});

    std::vector<Sample> wanted;
    const auto schedules = reference_train(profile, key, payloads.size(), opening);
    for (std::size_t i = 0; i < payloads.size(); ++i) {
        const auto samples = modulate(profile, schedules[i], payloads[i], 1.f, active_neighbors(schedules, payloads, i));
        wanted.insert(wanted.end(), samples.begin(), samples.end());
    }
    struct Powers {
        double residual = 0.;
        double outage = 0., quiet = 0.;
        std::uint64_t outage_samples = 0, quiet_samples = 0;
    };
    constexpr std::array levels{std::optional<double>{}, std::optional<double>{-20.},
        std::optional<double>{-10.}, std::optional<double>{-3.}, std::optional<double>{3.}};
    for (const auto level : levels) {
        auto simulation = base;
        simulation.wrong_key_overlap_db = level;
        Powers measured;
        std::vector<std::uint16_t> received;
        unsigned quiet = 0, unexpected = 0;
        const auto result = simulate(profile, key, search, payloads, simulation, [&](SessionUpdate update) {
            for (const auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data) {
                    if (receipt.payload) received.push_back(*receipt.payload);
                    else ++unexpected;
                } else if (receipt.decision == Decision::complete) ++quiet;
            }
        }, {}, {}, {}, [&](CaptureRow row) {
            for (std::size_t i = 0; i < row.sample_count; ++i) {
                const auto sample = row.first_sample + i;
                const auto power = double(std::norm(row.iq[i]));
                if (sample < data_samples) {
                    const auto word = static_cast<std::size_t>(sample / block);
                    const auto within = static_cast<std::size_t>(sample % block);
                    const auto tone = static_cast<unsigned>(within / tone_samples);
                    const auto& outage = simulation.data_outages[word];
                    if (tone >= outage.first_tone && tone - outage.first_tone < outage.tone_count) {
                        measured.outage += power;
                        ++measured.outage_samples;
                    } else measured.residual += std::norm(row.iq[i] - wanted[sample]);
                } else if (sample < data_samples + block) {
                    measured.quiet += power;
                    ++measured.quiet_samples;
                }
            }
        });
        // Acquisition and fit support can extend the capture beyond closure.
        require(result.received >= data_samples + block && measured.outage_samples == payloads.size() * outage_count * tone_samples &&
                measured.quiet_samples == block,
                "Matrix overlap measurement did not cover DATA, its outage and the scored quiet slot");
        require(result.simulation_work && result.simulation_work->overlap_mix.units == (level ? result.received : 0),
                "Matrix overlap mixer accounting did not match the observed capture");
        const auto interference = level ? std::pow(10., *level / 10.) : 0.;
        const auto outage_power = measured.outage / measured.outage_samples;
        const auto quiet_power = measured.quiet / measured.quiet_samples;
        const auto close = [](double actual, double expected, double relative = .12) {
            return std::abs(actual - expected) <= std::max(.0015, relative * expected);
        };
        require(close(outage_power, interference) && close(quiet_power, interference) &&
                close(measured.residual / (data_samples - measured.outage_samples), interference),
                "Matrix wrong-key overlap changed the requested received power or stopped during an outage/quiet slot");
        if (!level)
            require(std::ranges::equal(received, payloads) && quiet == 1 && !unexpected,
                    "Matrix no-overlap control changed wanted DATA or physical completion");
    }

    const auto rejects = [&](Simulation simulation) {
        try {
            (void)simulate(profile, key, search, payloads, simulation, [](SessionUpdate) {});
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    auto invalid = base;
    invalid.wrong_key_overlap_db = std::numeric_limits<double>::quiet_NaN();
    require(rejects(invalid), "Matrix accepted NaN wrong-key overlap strength");
    invalid = base;
    invalid.wrong_key_overlap_db = 101.;
    require(rejects(invalid), "Matrix accepted an out-of-range wrong-key overlap strength");
    invalid = base;
    invalid.wrong_key_overlap_db = 0.;
    invalid.false_admission = FalseAdmissionSimulation{FalseAdmissionStimulus::background, 1., false, seconds{1}};
    require(rejects(invalid), "Matrix accepted simultaneous false-admission and wanted-overlap modes");
}

void simulated_data_outage_rf_returns() {
    using namespace datapump::matrix;
    const Profile profile{.copies = 1};
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 2> payloads{173, 991};
    const Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 31.25f,
        .workers = 1, .compute = Compute::cpu, .keep_detector = false, .spread = false, .acquisition_window_samples = 0};
    Simulation channel{.channel = Channel::flat, .block_en0_db = 100, .seed = 6719, .arrival_seconds = 0,
        .delay_ms = 0, .spread_hz = 0};
    channel.oscillators = SimulationOscillators{.rf_bound_ppm = 1, .shift_hz = 30.e6, .wander = false};
    const auto word_samples = profile.block_samples();
    constexpr auto start_first = 5u, start_second = 11u, muted = 3u;
    channel.data_outages = {{1, start_second, muted, -1.}, {0, start_first, muted, 1.}};
    const auto first_after = (start_first + muted) * profile.tone_samples();
    const auto second_after = word_samples + (start_second + muted) * profile.tone_samples();

    const auto check = [&](bool shared) {
        auto settings = channel;
        if (shared) {
            settings.oscillators->shared_reference = true;
            for (auto& outage : settings.data_outages) outage.return_rf_fraction = 0.;
        }
        std::vector<CaptureRow> source;
        std::array<std::optional<std::complex<double>>, 2> returned;
        std::array<unsigned, 2> counts{};
        std::optional<SimulationOscillatorReport> report;
        bool valid = true, verified_prior_phase = false;
        const auto processing = simulate(profile, key, search, payloads, settings, [&](SessionUpdate update) {
            if (update.oscillators) report = std::move(update.oscillators);
        }, {}, [&](CaptureRow row) { source.push_back(std::move(row)); }, {}, [&](CaptureRow row) {
            valid &= !row.gap_before;
            const auto frame = row.first_sample / cell_samples;
            if (frame >= source.size()) return;
            constexpr unsigned point = 128;
            const auto expected = source[frame].iq[point];
            if (expected == Sample{}) return;
            const auto sample = row.first_sample + point;
            const auto measured = std::complex<double>(row.iq[point]) / std::complex<double>(expected);
            if (sample < first_after) {
                if (shared) {
                    valid &= std::abs(measured - 1.) < .025;
                    verified_prior_phase = true;
                }
                return;
            }
            const auto index = unsigned(sample >= second_after);
            const auto anchor = index == 0 ? first_after : second_after;
            const auto hz = shared ? 0. : index == 0 ? 30. : -30.;
            const auto reset_phase = measured * std::polar(1., -2 * std::numbers::pi * hz *
                                                                double(sample - anchor) / profile.iq_rate());
            if (returned[index]) valid &= std::abs(reset_phase - *returned[index]) < .025;
            else returned[index] = reset_phase;
            ++counts[index];
        });
        require(valid && !processing.input_gaps && source.size() == 2 * word_samples / cell_samples &&
                returned[0] && returned[1] && counts[0] > 20 && counts[1] > 10 &&
                std::abs(*returned[0] - *returned[1]) > .05,
                "Matrix DATA outage RF returns lost source timing, independent phase, or a return offset across words");
        require(report && report->observed_samples == processing.received && report->carrier_ranges_are_bounds == !shared &&
                (shared ? verified_prior_phase && report->minimum_rf_hz == 0 && report->maximum_rf_hz == 0 :
                          std::abs(report->minimum_rf_hz + 30.) < 1.e-9 && std::abs(report->maximum_rf_hz - 30.) < 1.e-9),
                "Matrix DATA outage report lost the actual RF return range or changed the shared reference");
    };
    check(false);
    check(true);

    const auto rejects = [&](const Simulation& settings) {
        try {
            (void)simulate(profile, key, search, payloads, settings, [](SessionUpdate) {});
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    auto invalid = channel;
    invalid.data_outages.front().return_rf_fraction = 1.01;
    require(rejects(invalid), "Matrix accepted an RF return outside the declared tolerance");
    invalid = channel;
    invalid.oscillators->shared_reference = true;
    require(rejects(invalid), "Matrix accepted an independent RF return on a shared reference");
    invalid.oscillators.reset();
    require(rejects(invalid), "Matrix accepted an RF return without a declared oscillator");
}

void utc_simulation_clocks() {
    using namespace datapump::matrix;
    using namespace std::chrono;
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 2> payloads{173, 991};
    // Deliberately unrelated to the simulated sender's UTC grid address.
    Search search{.first_ordinal = 13, .ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 0,
        .workers = 2, .compute = Compute::cpu, .keep_detector = false, .spread = false,
        .acquisition_window_samples = 1280};
    Simulation channel{.channel = Channel::flat, .block_en0_db = 78,
        .carrier_hz = 0, .drift_hz_per_second = 0, .clock_ppm = 0, .arrival_seconds = .2,
        .delay_ms = 0, .spread_hz = 0};
    const auto check = [&](const Profile& profile) {
        // The fixture asks for an opening just after an even second. The
        // opening is two seconds later, while its address rounds down in W.
        const auto expected_start = floor<seconds>(*channel.scheduled_data_utc) + seconds{2};
        const auto slot = profile.utc_slot();
        require(expected_start.time_since_epoch() % slot != 0ns,
                "UTC Matrix simulation fixture must distinguish physical start from floor address");
        const auto first = utc_transmit_word_address(profile, expected_start, 0);
        std::vector<Receipt> events;
        std::array<Sample, cell_samples> emitted{};
        bool observed_start = false;
        simulate(profile, key, search, payloads, channel, [&](SessionUpdate update) {
            for (auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                    events.push_back(std::move(receipt));
            }
        }, {}, [&](CaptureRow row) {
            if (row.first_sample != 0) return;
            emitted = row.iq;
            observed_start = true;
        });
        const auto opening = make_utc_opening_schedule(profile, key,
            utc_opening_address(expected_start, profile.utc_opening_period()));
        const auto opening_iq = modulate(profile, opening, payloads.front());
        require(observed_start && std::ranges::equal(emitted, std::span(opening_iq).first(cell_samples)),
                "UTC Matrix simulation did not emit the exact even-second opening waveform");
        require(events.size() == 3, "UTC Matrix simulation did not receive two DATA words and a physical completion");
        const auto arrival = static_cast<std::uint64_t>(std::llround(channel.arrival_seconds * sample_rate));
        for (std::size_t i = 0; i < payloads.size(); ++i) {
            const auto& receipt = events[i];
            const auto expected_sample = arrival + i * profile.block_samples();
            require(receipt.decision == Decision::data && receipt.payload == payloads[i] &&
                    receipt.ordinal == utc_transmit_word_address(profile, expected_start, i) &&
                    receipt.address_step == 1 &&
                    receipt.acquired == (i == 0 && !search.configured_start),
                    "UTC Matrix simulation failed to recover and align to the scheduled DATA address");
            require(receipt.first_sample <= expected_sample + 32 && expected_sample <= receipt.first_sample + 32,
                    "UTC Matrix simulation confused the capture clock mismatch with the physical DATA onset");
        }
        require(events.back().decision == Decision::complete &&
                    events.back().ordinal == utc_transmit_word_address(profile, expected_start, payloads.size()),
                "UTC Matrix simulation marked completion at the wrong scheduled quiet slot");
        return std::pair{first, emitted};
    };

    channel.scheduled_data_utc = UtcTime{seconds{1'800'000'000}} + milliseconds{1};
    channel.capture_clock_offset = -utc_search_radius;
    check(Profile{.copies = 1, .address_mode = AddressMode::utc});
    channel.scheduled_data_utc = *channel.scheduled_data_utc + hours{3};
    channel.capture_clock_offset = utc_search_radius;
    check(Profile{.copies = 1, .hopping = true, .address_mode = AddressMode::utc});

    channel.capture_clock_offset = nanoseconds::zero();
    channel.arrival_seconds = 0;
    search.configured_start = true;
    channel.scheduled_data_utc = UtcTime{seconds{1'800'000'000}} + milliseconds{1};
    const Profile standard{.copies = 1, .address_mode = AddressMode::utc};
    const auto [before, first_opening] = check(standard);
    channel.scheduled_data_utc = *channel.scheduled_data_utc + seconds{2};
    const auto [after, second_opening] = check(standard);
    require(before == after && first_opening != second_opening,
            "UTC Matrix separate even-second openings reused an address bucket waveform");
}

void sub9_link_budget_shortfall() {
    using namespace datapump::matrix;
    LinkInputs inputs{.transmit_dbm = 10. * std::log10(50.), .path_loss_db = 165., .noise_dbm_hz = -80.,
        .reserve_db = 3., .baseband_oscillator = "gpsdo-ocxo", .shift_oscillator = "baseband-clock",
        .spread = "sub9-best", .oscillator_environment = OscillatorEnvironment::indoor_hvac,
        .carrier_hz = 8125.};
    const Profile automatic{.address_mode = AddressMode::utc};
    const auto quote = plan_link(inputs, automatic);
    require(!quote.fits && quote.profile.sub9() && std::abs(quote.margin_shortfall_db - 46.87) < .01 &&
            quote.limit.find("Sub9 link budget") != std::string::npos &&
            quote.limit.find("-126.87 dBm/Hz") != std::string::npos &&
            quote.limit.find("one word is 0.0292 bits") != std::string::npos,
            "Matrix Sub9 did not explain the link budget shortfall and ideal information bound");
    inputs.noise_dbm_hz = -127.;
    require(plan_link(inputs, automatic).fits, "Matrix Sub9 rejected a noise density below the quoted limit");
    inputs.noise_dbm_hz = -126.8;
    require(!plan_link(inputs, automatic).fits, "Matrix Sub9 accepted a noise density above the quoted limit");
}

void sub9_automatic_tone_hold() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    LinkInputs inputs{.transmit_dbm = 10. * std::log10(50.), .path_loss_db = 109., .noise_dbm_hz = -89.,
        .reserve_db = 3., .baseband_oscillator = "gpsdo-ocxo", .shift_oscillator = "baseband-clock",
        .spread = "sub9-best", .oscillator_environment = OscillatorEnvironment::indoor_hvac,
        .carrier_hz = 8125.};
    const Profile utc{.address_mode = AddressMode::utc};
    const auto legacy = plan_link(inputs, utc, Waveform::sub9);
    const auto best = plan_link(inputs, utc);
    for (const auto shift : {-8000., -100., 0., 100.}) {
        auto translated = inputs;
        translated.oscillator_environment = OscillatorEnvironment::verified_lock;
        translated.shift_hz = shift;
        translated.fec_channel = 6;
        constexpr double midpoint = 8125.015;
        for (const double carrier : {std::nextafter(midpoint, 0.), midpoint, std::nextafter(midpoint, 9000.)}) {
            translated.carrier_hz = carrier;
            const auto tuned = plan_link(translated, utc);
            const ChannelAddress expected{carrier < midpoint ? 8'125'010 : 8'125'020, 10, 6};
            require(tuned.fits && tuned.profile.channel_address() == expected &&
                    tuned.profile.transmit_audio_center_hz() == carrier - shift,
                    "Matrix Sub9 channel rounding changed across RF translations");
        }
    }
    require(legacy.fits && legacy.profile.copies == 1 && legacy.profile.cells_per_tone == sub9_cells_per_tone &&
            legacy.word_seconds == 128000. && best.fits && best.profile.copies == 1 &&
            best.profile.cells_per_tone == 2 && best.word_seconds == 12800. &&
            best.margin_db > 11. && best.estimated_receiver_work < legacy.estimated_receiver_work &&
            best.profile.utc_opening_period() == 2048ms && best.profile.address_step() == 6250,
            "Matrix Auto did not shorten the strong Sub9 link while preserving the spacing and calendar");
    require(plan_link(inputs, best.profile, Waveform::sub9).profile.cells_per_tone == sub9_cells_per_tone,
            "Matrix explicit Sub9 inherited a previous automatic hold");
    inputs.path_loss_db = 117.;
    const auto best_at_reserve = plan_link(inputs, utc);
    require(best_at_reserve.fits && best_at_reserve.profile.cells_per_tone == 2 &&
            best_at_reserve.margin_db >= inputs.reserve_db && best_at_reserve.margin_db < 3.2,
            "Matrix did not retain the fast Sub9 hold just above its reserve");
    inputs.path_loss_db = 117.2;
    require(plan_link(inputs, utc).profile.cells_per_tone == 4,
            "Matrix did not lengthen the Sub9 hold when its reserve ran out");
    inputs.path_loss_db = 109.;
    inputs.spread = "sub9-moderate";
    const auto moderate = plan_link(inputs, utc);
    const auto& profile = moderate.profile;
    require(moderate.fits && profile.copies == 2 && profile.cells_per_tone == 2 &&
            moderate.word_seconds == 25600. && profile.utc_opening_period() == 2048ms &&
            profile.address_step() == 12500,
            "Matrix Auto did not add independent Sub9 Moderate visits within the existing word airtime");
    const auto explicit_moderate = plan_link(inputs, profile, Waveform::sub9);
    require(explicit_moderate.fits && explicit_moderate.profile.copies == 1 &&
            explicit_moderate.profile.cells_per_tone == sub9_cells_per_tone,
            "Matrix explicit Sub9 inherited the two-round automatic geometry");
    const auto manual_search = plan_search_for_profile(inputs, profile);
    require(manual_search.carrier_radius_hz == moderate.search.carrier_radius_hz &&
            manual_search.clock_tolerance_ppm == moderate.search.clock_tolerance_ppm && manual_search.spread,
            "Matrix could not reconstruct a search for the two-round Sub9 Moderate geometry");
    auto weak_inputs = inputs;
    weak_inputs.path_loss_db = 119.;
    weak_inputs.baseband_oscillator = "gpsdo-tcxo";
    const auto weak = plan_link(weak_inputs, utc);
    require(weak.fits && weak.profile.copies == 2 && weak.uninterrupted_margin_db &&
            weak.modeled_outage_fraction > 0. && weak.modeled_outage_fraction < 1. / 3. &&
            weak.modeled_outage_fraction == interruption_energy_limit(*weak.uninterrupted_margin_db),
            "Matrix did not plan Sub9 Moderate at the interruption limit implied by the weaker link");

    const auto schedule = make_schedule(profile, datapump::Crypto::amateur(), 877520263);
    const auto label = [&](std::size_t position) {
        return (position - profile.position_begin()) / profile.position_stride();
    };
    for (std::size_t slot = 0; slot < symbols; ++slot) {
        const auto& first = schedule.tones.at(slot);
        const auto& second = schedule.tones.at(symbols + slot);
        std::array<bool, sub9_tone_positions * sub9_tone_positions> pairs{};
        for (std::size_t word = 0; word < words; ++word)
            pairs.at(label(first.position[word]) * sub9_tone_positions + label(second.position[word])) = true;
        require(first.symbol == second.symbol && std::ranges::count(pairs, true) > sub9_tone_positions,
                "Matrix repeated Sub9 label choices instead of distinguishing words in the second round");
    }

    const auto replay = [&](const LinkPlan& plan, std::chrono::milliseconds clock_offset, bool wrong_key) {
        auto search = plan.search;
        search.compute = Compute::cpu;
        search.workers = 2;
        search.keep_detector = false;
        search.acquisition_window_samples = 26;
        Simulation channel{.block_en0_db = plan.block_en0_db, .arrival_seconds = 2.2};
        channel.scheduled_data_utc = UtcTime{1'800'000'000s + 29ms};
        channel.capture_clock_offset = clock_offset;
        channel.wrong_key_control = wrong_key;
        apply_declared_simulation(channel, plan);
        constexpr std::array<std::uint16_t, 1> payloads{383};
        std::vector<Receipt> receipts;
        const auto result = simulate(plan.profile, datapump::Crypto::amateur(), search, payloads, channel,
            [&](SessionUpdate update) {
                for (auto& receipt : update.receipts)
                    if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                        receipts.push_back(std::move(receipt));
            });
        if (wrong_key) {
            require(receipts.empty(), "Matrix admitted wrong-key DATA on the fast Sub9 hold");
            return;
        }
        const auto opening = utc_data_start_at_or_after(*channel.scheduled_data_utc, plan.profile.utc_opening_period());
        require(!result.input_gaps && receipts.size() == 2 && receipts[0].decision == Decision::data &&
                receipts[0].payload == payloads.front() &&
                receipts[0].ordinal == utc_transmit_word_address(plan.profile, opening, 0) &&
                receipts[1].decision == Decision::complete &&
                receipts[1].ordinal == utc_transmit_word_address(plan.profile, opening, 1),
                "Matrix Auto Sub9 missed diffuse DATA or the physical quiet slot on a shortened hold");
    };
    replay(best, 5750ms, false);
    replay(best_at_reserve, -5750ms, false);
    replay(moderate, -5750ms, false);
    replay(best, 5750ms, true);
}

void sub9_placement_tail() {
    using datapump::matrix::detail::sub9_score_tail;
    constexpr unsigned live_visits = 23;
    std::array<std::array<float, 5>, 32> powers{};
    std::array<unsigned, 32> labels{};
    require(sub9_score_tail(powers, labels) == 1.,
            "Tied Sub9 placements supplied evidence in an uninformative capture");

    for (unsigned i = 0; i < live_visits; ++i) powers[i][0] = 7.;
    const auto exact = std::pow(.2, live_visits);
    const auto check_tail = [&](double expected) {
        const auto tail = sub9_score_tail(powers, labels);
        require(tail >= expected && tail < expected * 1.000001,
                "Sub9 placement tail did not bound the exact five-label binomial case tightly");
    };
    check_tail(exact);
    labels[0] = labels[1] = 1;
    check_tail(exact * (1. + 4. * live_visits + 8. * live_visits * (live_visits - 1)));
}

void sub9_best_interrupted_acquisition() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    constexpr UtcTime opening{1'797'163'235'328'000'000ns};
    constexpr std::array<std::uint16_t, 1> payloads{341};
    constexpr unsigned acquisition_samples = 51;
    const LinkInputs inputs{.transmit_dbm = 10. * std::log10(50.), .path_loss_db = 109.,
        .noise_dbm_hz = -89., .reserve_db = 3., .baseband_oscillator = "gpsdo-ocxo",
        .shift_oscillator = "baseband-clock", .spread = "sub9-best",
        .oscillator_environment = OscillatorEnvironment::indoor_hvac, .carrier_hz = 8125.};
    const auto plan = plan_link(inputs, Profile{.address_mode = AddressMode::utc});
    const auto& profile = plan.profile;
    require(plan.fits && profile.sub9() && profile.tone_count() == 32 && profile.cells_per_tone == 2 &&
            plan.simulation_channel == Channel::diffuse,
            "Matrix changed the nominal short Sub9 Best failure fixture");

    auto search = plan.search;
    search.compute = Compute::cpu;
    search.workers = 2;
    search.quiet_slots = 1;
    search.acquisition_window_samples = acquisition_samples;
    Simulation channel{.block_en0_db = plan.block_en0_db, .seed = 16610820567570022579ULL,
        .arrival_seconds = .37, .scheduled_data_utc = opening};
    channel.data_outages = {{0, 15, 9, 0.}};
    apply_declared_simulation(channel, plan);

    const auto key = datapump::Crypto::amateur();
    const auto replay = [&] {
        std::vector<Receipt> events;
        const auto processing = simulate(profile, key, search, payloads, channel, [&](SessionUpdate update) {
            for (auto& receipt : update.receipts)
                if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                    events.push_back(std::move(receipt));
        });
        require(!processing.input_gaps && processing.scored_through >= profile.block_samples(),
                "Matrix Sub9 Best replay failed to score a complete continuous capture");
        return events;
    };
    const auto events = replay();
    require(events.size() == 2 && events[0].decision == Decision::data && events[0].acquired &&
            events[0].payload == payloads.front() && events[0].score > events[0].cutoff &&
            events[0].ordinal == utc_transmit_word_address(profile, opening, 0) &&
            events[1].decision == Decision::complete && !events[1].payload &&
            events[1].ordinal == utc_transmit_word_address(profile, opening, 1) &&
            events[1].scored_through >= events[1].first_sample + profile.block_samples(),
            "Matrix Sub9 Best missed the reported interrupted DATA or its scored UTC quiet slot");
    channel.wrong_key_control = true;
    require(replay().empty(), "Matrix admitted the reported interrupted Sub9 Best word with the wrong key");

    Receiver interference(profile, key, search);
    interference.set_capture_utc(opening - 370ms);
    const double variance = double(profile.block_samples()) / std::pow(10., plan.block_en0_db / 10.);
    datapump::background_noise::Generator noise({.mode = datapump::background_noise::Mode::RelativeWatts,
        .value = variance, .reference_mean_square = 1., .reference_watts = 1.});
    const auto frequency = profile.position_hz(profile.position_begin() + 1);
    const auto step = std::polar(1., 2 * std::numbers::pi * frequency / profile.iq_rate_hz());
    std::complex<double> carrier{std::sqrt(5. * variance), 0.};
    std::array<Sample, 4096> buffer;
    auto remaining = profile.block_samples() + acquisition_samples + profile.acquisition_step_samples();
    while (remaining) {
        auto chunk = std::span(buffer).first(std::min(remaining, buffer.size()));
        for (auto& sample : chunk) {
            sample = static_cast<Sample>(noise.gaussian_complex() + carrier);
            carrier *= step;
        }
        require(std::ranges::none_of(interference.push(chunk), [](const Receipt& receipt) {
            return receipt.decision == Decision::data || receipt.decision == Decision::complete;
        }), "Matrix admitted Sub9 Best DATA or closure from a continuous unkeyed carrier");
        remaining -= chunk.size();
    }
    require(interference.processing().acquisition_exhausted && !interference.processing().input_gaps,
            "Matrix Sub9 Best carrier control did not score the full acquisition window");
}

void sub9_moderate_interrupted_acquisition() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    struct Case {
        std::string_view oscillator;
        UtcTime opening;
        std::uint64_t seed;
        SimulationDataOutage outage;
        unsigned copies, hold;
        bool check_controls = false;
    };
    // Preserve the channel, UTC address and interrupted tone visits of the
    // reported suite failures. Background noise remains fresh in every replay.
    constexpr std::array cases{
        Case{"gpsdo-tcxo", UtcTime{1'797'159'718'912'000'000ns}, 1032796772453691389ULL, {0, 7, 8, 0.}, 1, 8},
        Case{"gpsdo-tcxo", UtcTime{1'797'159'827'456'000'000ns}, 3198160463997451508ULL, {0, 11, 9, 0.}, 1, 8, true},
        Case{"gpsdo-ocxo", UtcTime{1'797'159'827'456'000'000ns}, 3488688028249586976ULL, {0, 4, 9, 0.}, 1, 4},
        // The two-round plan keeps the airtime and physical interruption
        // intervals from the new OCXO misses, with twice as many tone visits.
        Case{"gpsdo-ocxo", UtcTime{1'797'161'498'624'000'000ns}, 16120286856694336728ULL, {0, 14, 16, 0.}, 2, 2, true},
        Case{"gpsdo-ocxo", UtcTime{1'797'161'566'208'000'000ns}, 5859753262753348958ULL, {0, 2, 14, 0.}, 2, 2},
    };
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 1> payloads{341};
    constexpr unsigned acquisition_samples = 51; // The suite's 20-second window at 2.56 samples/s.
    for (const auto& test : cases) {
        const LinkInputs inputs{.transmit_dbm = 10. * std::log10(50.), .path_loss_db = 109.,
            .noise_dbm_hz = -89., .reserve_db = 3., .baseband_oscillator = test.oscillator,
            .shift_oscillator = "baseband-clock", .spread = "sub9-moderate",
            .oscillator_environment = OscillatorEnvironment::indoor_hvac, .carrier_hz = 8125.};
        const auto plan = plan_link(inputs, Profile{.address_mode = AddressMode::utc});
        auto profile = plan.profile;
        if (test.copies == 1) {
            profile.copies = test.copies;
            profile.cells_per_tone = test.hold;
        }
        require(plan.fits && profile.sub9() && profile.copies == test.copies && profile.cells_per_tone == test.hold &&
                plan.simulation_channel == Channel::diffuse,
                "Matrix Auto lost the nominal Sub9 Moderate suite link or diffuse channel");
        auto search = plan_search_for_profile(inputs, profile);
        search.quiet_slots = 1;
        search.compute = Compute::cpu;
        search.workers = 2;
        search.keep_detector = test.check_controls;
        search.acquisition_window_samples = acquisition_samples;
        const auto block_en0 = plan.cn0_db_hz + 10. * std::log10(std::chrono::duration<double>(profile.utc_slot()).count());
        Simulation channel{.block_en0_db = block_en0, .seed = test.seed,
            .arrival_seconds = .37, .scheduled_data_utc = test.opening};
        channel.data_outages = {test.outage};
        apply_declared_simulation(channel, plan);
        const auto is_message_event = [](const Receipt& receipt) {
            return receipt.decision == Decision::data || receipt.decision == Decision::complete;
        };
        const auto replay = [&] {
            std::vector<Receipt> messages;
            const auto processing = simulate(profile, key, search, payloads, channel, [&](SessionUpdate update) {
                for (auto& receipt : update.receipts)
                    if (is_message_event(receipt)) messages.push_back(std::move(receipt));
            });
            require(!processing.input_gaps && processing.scored_through >= profile.block_samples(),
                    "Matrix interrupted Sub9 Moderate replay failed to score a complete continuous capture");
            return messages;
        };
        const auto events = replay();
        require(events.size() == 2 && events[0].decision == Decision::data && events[0].acquired &&
                events[0].payload == payloads.front() &&
                events[0].ordinal == utc_transmit_word_address(profile, test.opening, 0) &&
                events[1].decision == Decision::complete && !events[1].payload &&
                events[1].ordinal == utc_transmit_word_address(profile, test.opening, 1) &&
                events[1].scored_through >= events[1].first_sample + profile.block_samples(),
                "Matrix Sub9 Moderate missed the exact interrupted DATA or its scored UTC quiet slot");

        if (!test.check_controls) continue;
        require(events[0].detector.size() == profile.tone_count(),
                "Matrix did not retain detector rows for an interrupted Sub9 word");
        channel.wrong_key_control = true;
        require(replay().empty(), "Matrix admitted an interrupted Sub9 Moderate word from the wrong key");

        search.keep_detector = false;
        const double variance = double(profile.block_samples()) / std::pow(10., block_en0 / 10.);
        for (bool interference : {false, true}) {
            Receiver receiver(profile, key, search);
            receiver.set_capture_utc(test.opening - 370ms);
            datapump::background_noise::Generator noise({.mode = datapump::background_noise::Mode::RelativeWatts,
                .value = variance, .reference_mean_square = 1., .reference_watts = 1.});
            const auto frequency = profile.position_hz(profile.position_begin() + 1);
            const auto step = std::polar(1., 2 * std::numbers::pi * frequency / profile.iq_rate_hz());
            std::complex<double> carrier{interference ? std::sqrt(5. * variance) : 0., 0.};
            std::array<Sample, 4096> buffer;
            auto remaining = profile.block_samples() + acquisition_samples + profile.acquisition_step_samples();
            while (remaining) {
                auto chunk = std::span(buffer).first(std::min(remaining, buffer.size()));
                for (auto& sample : chunk) {
                    sample = static_cast<Sample>(noise.gaussian_complex() + carrier);
                    carrier *= step;
                }
                require(std::ranges::none_of(receiver.push(chunk), is_message_event),
                        "Matrix admitted Sub9 DATA or closure from quiet or a continuous unkeyed carrier");
                remaining -= chunk.size();
            }
            require(receiver.processing().acquisition_exhausted && !receiver.processing().input_gaps,
                    "Matrix Sub9 controls did not score the full acquisition window");
        }
    }
}

void sub9_simulated_channel() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const Profile profile{.copies = 1, .cells_per_tone = 20, .address_mode = AddressMode::utc,
        .waveform = Waveform::sub9, .audio_carrier_hz = 8125.15};
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 1> payloads{341};
    const Search search{.carrier_radius_hz = .005f, .workers = 2, .compute = Compute::cpu,
        .keep_detector = false, .spread = true, .acquisition_window_samples = 16};
    for (bool moderate : {false, true}) {
        // Exercise contrast at high energy, including the roughly 71 dB
        // word E/N0 of the Console's nominal default link budget.
        Simulation channel{.channel = Channel::diffuse, .block_en0_db = moderate ? 71. : 58.,
            .carrier_hz = moderate ? .002 : -.002, .drift_hz_per_second = 0., .clock_ppm = 0.,
            .arrival_seconds = 2.2, .delay_ms = moderate ? .05 : .005,
            .spread_hz = moderate ? .005 : .001};
        channel.scheduled_data_utc = UtcTime{1'800'000'000s + 29ms};
        channel.capture_clock_offset = moderate ? -5990ms : 5990ms;
        if (moderate) channel.path_gains = {{{8000., 900.}, std::nullopt}};

        std::vector<Receipt> receipts;
        const auto record = [&](SessionUpdate update) {
            for (auto& receipt : update.receipts)
                if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                    receipts.push_back(std::move(receipt));
        };
        std::uint64_t last_capture_end = 0;
        unsigned received_rows = 0, averaged_rows = 0;
        std::size_t quiet_bins = 0;
        double quiet_power_ratio = 0.;
        const auto noise_variance = profile.block_samples() / std::pow(10., channel.block_en0_db / 10.);
        const auto observe = [&](CaptureRow row) {
            require(row.first_sample >= last_capture_end && row.noise_reference_db && !row.gap_before &&
                    row.wide_power_db.size() == cell_samples,
                    "Sub9 simulation misdated a post-channel capture row");
            ++received_rows;
            last_capture_end = row.first_sample + row.sample_count;
            if (const auto& spectrum = row.averaged_spectrum) {
                const auto expected_floor = 10 * std::log10(noise_variance / cell_samples);
                require(spectrum->fft_samples == 4 * cell_samples && spectrum->aperture_samples == cell_samples &&
                        spectrum->power_db.size() == spectrum->fft_samples && spectrum->looks > 0 &&
                        spectrum->looks * cell_samples <= last_capture_end - spectrum->first_sample &&
                        spectrum->noise_reference_db && std::abs(*spectrum->noise_reference_db - expected_floor) < 1.e-4,
                        "Sub9 receive spectrum changed its physical aperture or noise reference when padded");
                if (spectrum->first_sample > profile.block_samples() + 20 * cell_samples) {
                    for (const auto level : spectrum->power_db)
                        quiet_power_ratio += std::pow(10., (level - expected_floor) / 10.);
                    quiet_bins += spectrum->power_db.size();
                }
                ++averaged_rows;
            }
        };
        const auto processing = simulate(profile, key, search, payloads, channel, record, {}, {}, {}, observe);
        const auto opening = utc_data_start_at_or_after(*channel.scheduled_data_utc, profile.utc_opening_period());
        require(receipts.size() == 2 && receipts[0].decision == Decision::data && receipts[0].payload == payloads[0] &&
                receipts[0].ordinal == utc_transmit_word_address(profile, opening, 0) &&
                receipts[1].decision == Decision::complete &&
                receipts[1].ordinal == utc_transmit_word_address(profile, opening, 1),
                moderate ? "Sub9 Moderate diffuse simulation missed UTC DATA or quiet completion" :
                           "Sub9 Best diffuse simulation missed UTC DATA or quiet completion");
        require(last_capture_end == processing.received && received_rows > 1000 && averaged_rows > 200 &&
                processing.received >= 2 * profile.block_samples() && processing.received < 700000,
                "Sub9 simulation did not retain bounded low-rate IQ and measured receive spectra");
        require(quiet_bins > 10000 && std::abs(quiet_power_ratio / quiet_bins - 1.) < .04,
                "Sub9 padded replay spectrum did not preserve the physical quiet noise floor");
    }
}

void sub9_no_spread_simulation() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    LinkInputs inputs{.baseband_oscillator = "gpsdo-ocxo", .spread = "none", .carrier_hz = 8125.};
    const Profile utc{.address_mode = AddressMode::utc};
    const auto automatic = plan_link(inputs, utc);
    require(automatic.fits && automatic.profile.sub9() && spread_compatible(automatic.profile, "none"),
            "Matrix did not select Sub9 for a below-9 kHz carrier with the None declaration");

    inputs.carrier_hz.reset();
    const auto explicit_sub9 = plan_link(inputs, utc, Waveform::sub9);
    require(explicit_sub9.fits && explicit_sub9.profile.waveform == Waveform::sub9 &&
            explicit_sub9.profile.transmit_audio_center_hz() == sub9_default_carrier_hz,
            "Matrix did not accept an explicit Sub9 waveform with the None declaration");

    Simulation channel{.block_en0_db = automatic.block_en0_db, .arrival_seconds = 2.2};
    apply_declared_simulation(channel, automatic);
    require(channel.channel == Channel::flat && channel.spread_hz == 0. && channel.delay_ms == 0. &&
            channel.oscillators && channel.oscillators->clock_bound_ppm == .0001,
            "Matrix Sub9 None did not remove spread independently of the declared oscillator model");
    channel.scheduled_data_utc = UtcTime{1'800'000'000s + 29ms};
    channel.capture_clock_offset = 5750ms;
    auto search = plan_search_for_profile(inputs, automatic.profile);
    search.compute = Compute::cpu;
    search.workers = 2;
    search.keep_detector = false;
    search.acquisition_window_samples = 16;
    constexpr std::array<std::uint16_t, 1> payloads{341};
    std::vector<Receipt> receipts;
    simulate(automatic.profile, datapump::Crypto::amateur(), search, payloads, channel, [&](SessionUpdate update) {
        for (auto& receipt : update.receipts)
            if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                receipts.push_back(std::move(receipt));
    });
    const auto opening = utc_data_start_at_or_after(*channel.scheduled_data_utc, automatic.profile.utc_opening_period());
    require(receipts.size() == 2 && receipts[0].decision == Decision::data && receipts[0].payload == payloads[0] &&
            receipts[0].ordinal == utc_transmit_word_address(automatic.profile, opening, 0) &&
            receipts[1].decision == Decision::complete &&
            receipts[1].ordinal == utc_transmit_word_address(automatic.profile, opening, 1),
            "Matrix Sub9 None missed UTC DATA or quiet completion");
}

void waveform_spread_reception() {
    using namespace datapump::matrix;
    using namespace std::chrono;
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 3> words{173, 991, 735};
    struct Case {
        Waveform waveform;
        Channel channel;
        double doppler_hz, delay_ms;
        milliseconds capture_clock_offset;
        unsigned copies;
        milliseconds opening_period;
        bool exact;
        double block_en0_db = 83.;
        float clock_ppm = 0.f;
        bool check_wrong_key = false;
    };
    constexpr std::array cases{
        Case{Waveform::fast_31, Channel::two_ray, 10., 6., 5990ms, 1, 2048ms, true, 83., 100.f},
        Case{Waveform::fast_31_62, Channel::two_ray, 10., 6., 5990ms, 1, 2048ms, true, 44., 100.f},
        Case{Waveform::mid_15_62, Channel::diffuse, 30., 7., -5990ms, 1, 2048ms, true, 47., 100.f, true},
        Case{Waveform::fast_62, Channel::flat, 0., 0., -5990ms, 1, 2048ms, true},
        Case{Waveform::wide_125, Channel::diffuse, 55., 11., 5800ms, 2, 2048ms, true},
        Case{Waveform::fast_62, Channel::flat, 0., 0., -5990ms, 7, 2s, false},
    };
    for (const auto& fixture : cases) {
        const Profile profile{.copies = fixture.copies, .address_mode = AddressMode::utc,
                              .waveform = fixture.waveform};
        const auto payloads = std::span(words).first(fixture.exact ? 2 : 3);
        // Start off the aperture lattice. Acquisition knows neither the source
        // address nor its starting sample and must cover the clock window.
        constexpr double arrival = .003;
        const auto iq_rate = profile.iq_rate();
        const auto onset = std::uint64_t(std::llround(arrival * iq_rate));
        const float declared_clock_ppm = std::abs(fixture.clock_ppm);
        // A small declared drift also exercises reuse of the interpolation
        // bank, giving a deterministic counter for the clock work.
        const float declared_drift = declared_clock_ppm > 0 ? .05f : 0.f;
        const Search search{.carrier_radius_hz = 0, .workers = 2, .compute = Compute::cpu,
            .keep_detector = false, .spread = fixture.doppler_hz > 0,
            .spread_bins = std::max(1u, unsigned(std::ceil(fixture.doppler_hz / profile.bin_spacing_hz()))),
            .acquisition_window_samples = unsigned(onset + 256 +
                std::ceil(fixture.delay_ms * iq_rate / 1000.)),
            .clock_trial_ppm = declared_clock_ppm, .drift_trial_hz_per_second = declared_drift};
        Simulation channel{.channel = fixture.channel, .block_en0_db = fixture.block_en0_db,
            .carrier_hz = 0, .drift_hz_per_second = declared_drift,
            .clock_ppm = fixture.clock_ppm, .arrival_seconds = arrival,
            .delay_ms = fixture.delay_ms, .spread_hz = fixture.doppler_hz};
        channel.scheduled_data_utc = UtcTime{seconds{1'800'000'000}} + milliseconds{29};
        channel.capture_clock_offset = fixture.capture_clock_offset;
        const UtcTime first_data_utc{seconds{1'800'000'000} + fixture.opening_period};
        require(profile.utc_opening_period() == fixture.opening_period && profile.utc_exact_calendar() == fixture.exact,
                "Matrix compact waveform used the wrong opening period or key calendar");
        const auto first = utc_transmit_word_address(profile, first_data_utc, 0);
        std::vector<Receipt> events;
        const auto record_receipts = [&](SessionUpdate update) {
            for (auto& receipt : update.receipts)
                if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                    events.push_back(std::move(receipt));
        };
        const auto processing = simulate(profile, key, search, payloads, channel, record_receipts);
        const std::string name(waveform_id(profile.waveform));
        require(declared_clock_ppm == 0. || (processing.projection_clock.units > 0 &&
                    processing.projection_clock_reused_cells > 0),
                name + " Matrix UTC search did not execute the declared clock trials");
        require(events.size() == payloads.size() + 1,
                name + " Matrix waveform expected " + std::to_string(payloads.size() + 1) +
                " DATA and completion receipts, got " + std::to_string(events.size()));
        for (std::size_t i = 0; i < payloads.size(); ++i) {
            const auto& receipt = events[i];
            const auto address_step = i == 0 ? profile.address_step() : receipt.ordinal - events[i - 1].ordinal;
            require(receipt.decision == Decision::data && receipt.payload == payloads[i] &&
                        receipt.ordinal == utc_transmit_word_address(profile, first_data_utc, i) &&
                        receipt.address_step == address_step &&
                        receipt.address_mode == AddressMode::utc && receipt.acquired == (i == 0),
                    name + " Matrix waveform did not recover the scheduled UTC words");
            if (fixture.channel == Channel::flat) {
                const auto expected = onset + i * profile.block_samples();
                require(receipt.first_sample <= expected + 64 && expected <= receipt.first_sample + 64,
                        "Matrix confused clock mismatch with the physical onset of a fast symbol stream");
            }
        }
        if (!fixture.exact)
            require(events[1].address_step == 1 && events[2].address_step == 2,
                    "Matrix retained calendar did not follow its variable DATA address advance");
        const auto quiet = utc_transmit_word_address(profile, first_data_utc, payloads.size());
        const auto quiet_tolerance = std::uint64_t(!fixture.exact);
        require(events.back().decision == Decision::complete && events.back().ordinal <= quiet &&
                    events.back().ordinal + quiet_tolerance >= quiet,
                name + " Matrix waveform completed at the wrong quiet address");

        const auto opening = utc_opening_address(first_data_utc, profile.utc_opening_period());
        const auto schedule = make_schedule(profile, key, first);
        const auto position = schedule.tones.front().position[payloads.front() ^ schedule.word_mask];
        require(ScopeTimebase::from_profile(profile).frequency_hz() == 2. * profile.tone_spacing_hz(),
                name + " Matrix scope timebase did not scale with the declared tone spacing");
        const auto preview = preview_transmission(profile, key, first, payloads.front(), {.utc_opening = opening});
        require(preview.iq_rate == iq_rate && preview.bin_spacing_hz == profile.bin_spacing_hz() &&
                    !preview.rows.empty(), name + " Matrix preview lost its physical waveform scale");
        const auto& spectrum = preview.rows.front().power_db;
        const auto peak = std::ranges::max_element(spectrum) - spectrum.begin();
        const auto frequency = preview.first_hz + double(peak) * preview.bin_spacing_hz;
        require(std::abs(frequency - grid_center_hz - profile.position_hz(position)) < 1.e-9,
                name + " Matrix preview peak disagrees with the frequency of the scheduled first tone");

        if (fixture.check_wrong_key) {
            events.clear();
            channel.wrong_key_control = true;
            const auto wrong_key = simulate(profile, key, search, payloads, channel, record_receipts);
            require(wrong_key.acquisition_exhausted && events.empty(),
                    name + " Matrix acquired a wrong-key transmission or counted it as quiet completion");
        }
    }
}

void fast_waveform_affine_reception() {
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .waveform = Waveform::fast_62};
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 1> payloads{173};
    const Search search{.ordinal_count = 1, .carrier_radius_hz = 31.25f, .workers = 2,
        .compute = Compute::cpu, .keep_detector = false, .spread = false,
        .acquisition_window_samples = 256, .clock_trial_ppm = 900,
        .drift_trial_hz_per_second = .8f};
    const Simulation channel{.channel = Channel::flat, .block_en0_db = 42,
        .carrier_hz = 28, .drift_hz_per_second = .8, .clock_ppm = 900,
        .arrival_seconds = .002, .delay_ms = 0, .spread_hz = 0};
    std::vector<Receipt> events;
    const auto processing = simulate(profile, key, search, payloads, channel, [&](SessionUpdate update) {
        for (auto& receipt : update.receipts)
            if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                events.push_back(std::move(receipt));
    });
    require(events.size() == 2 && events.front().decision == Decision::data &&
                events.front().payload == payloads.front() && events.back().decision == Decision::complete,
            "Matrix 62.5 Hz waveform failed under physical carrier, clock, and drift errors");
    require(std::abs(events.front().carrier_hz - channel.carrier_hz) <= profile.bin_spacing_hz() / 4. &&
                processing.projection_clock.units > 0,
            "Matrix fast waveform used the wrong carrier units or did not execute the explicit clock trials");
}

void coherent_placement_scalar_check() {
    using namespace datapump::matrix;
    using Complex = std::complex<double>;
    using Row = std::array<Sample, 4>;
    const std::array rows{Row{{{1, 2}, {2, -1}, {0, 0}, {-18, 7}}},
                          Row{{{0, 1}, {-2, 3}, {1, 0}, {.5f, .5f}}},
                          Row{{{0, 0}, {1, -2}, {2, 2}, {0, 40}}}};
    const std::array selected{3u, 1u, 2u};
    const std::array<Sample, 3> undo{{{0, -1}, {-1, 0}, {0, 1}}};
    constexpr double cutoff = 7.;
    detail::CoherentPlacement placement(cutoff, rows.size());
    std::array<double, 4> scratch{};
    // The first outlier is selected, the final outlier is a reference.
    // Keep the two products separate until the whole-word mixture.
    std::array<std::array<double, 16>, 2> weights;
    for (auto& model : weights) model.fill(1.);
    std::array<double, 2> evidence{1., 1.};
    const auto expected = [&] { return std::log((evidence[0] + evidence[1]) / 2); };
    for (unsigned t = 0; t < rows.size(); ++t) {
        const bool end = t == 1 || t + 1 == rows.size();
        require(placement.add(rows[t], selected[t], undo[t], scratch, end),
                "Matrix rejected a valid coherent placement row");
        // Four positions give k=3. Cap the largest at the third order
        // statistic, then enumerate every direction and phase explicitly.
        std::array<double, 4> powers;
        std::ranges::transform(rows[t], powers.begin(), [](Sample z) { return std::norm(Complex(z)); });
        std::ranges::sort(powers);
        const double total = powers[0] + powers[1] + 2 * powers[2];
        const auto weight = [&](Complex z, unsigned direction, bool blank) {
            const double power = std::norm(z);
            if (!power || (blank && power > 32 * total / 3)) return 1.;
            const double bounded = -std::log(std::exp(-8.) + (1. - std::exp(-8.)) * std::pow(total / (total + power), 3));
            const double angle = std::arg(z) - 2 * std::numbers::pi * direction / weights.front().size();
            return std::exp(2 * std::sqrt(cutoff * bounded / rows.size()) * std::cos(angle));
        };
        for (unsigned m = 0; m < weights.size(); ++m) {
            auto& directions = weights[m];
            for (unsigned d = 0; d < directions.size(); ++d) {
                double sum = 0.;
                for (auto z : rows[t])
                    for (unsigned q = 0; q < 4; ++q)
                        sum += weight(Complex(z) * std::polar(1., q * std::numbers::pi / 2), d, m != 0);
                const auto keyed = Complex(rows[t][selected[t]]) * Complex(undo[t]);
                directions[d] *= weight(keyed, d, m != 0) * (4 * rows[t].size()) / sum;
            }
            if (end) {
                double sum = 0.;
                for (double value : directions) sum += value;
                evidence[m] *= sum / directions.size();
                directions.fill(1.);
            }
        }
        if (end)
            require(std::abs(placement.log_evidence() - expected()) < 1.e-10,
                    "Matrix coherent placement disagrees with direct phase and position enumeration");
    }
    Row blank{};
    require(placement.add(blank, 0, 1.f, scratch, true) && std::abs(placement.log_evidence() - expected()) < 1.e-10 &&
            placement.strong_rows() == 2, "Matrix zero-power row changed coherent evidence or strong-row count");
    blank.back() = std::numeric_limits<float>::infinity();
    require(!placement.add(blank, 0, 1.f, scratch, true), "Matrix accepted a nonfinite coherent reference bin");

    // No bin is individually loud. The four strongest bins carry 36/64
    // then 100/128 of the raw power, independent of the selected position.
    detail::CoherentPlacement split(31., 32);
    std::array<Sample, 32> paired;
    std::array<double, 32> powers;
    paired.fill(1.f);
    for (unsigned i = 0; i < 32; ++i) {
        paired[0] = paired[10] = paired[20] = paired[31] = (i < 8 ? 3.f : 5.f);
        require(split.add(paired, i, 1.f, powers, i == 31) && split.requires_check(32) == (i == 31),
                "Matrix changed the recurrent spectral concentration trigger");
    }
    require(!split.strong_rows() && split.concentrated_rows() == 24,
            "Matrix confused split spectral power with a single loud bin");
}

datapump::matrix::Sample coherent_fixture_noise(std::mt19937_64& random) {
    const double power = -std::log((.5 + double(random() >> 12)) * 0x1p-52);
    const double phase = 2 * std::numbers::pi * double(random() >> 12) * 0x1p-52;
    return datapump::matrix::Sample(std::polar(std::sqrt(power), phase));
}

void coherent_noise_finalist() {
    using namespace datapump::matrix;
    // A rare Gaussian draw conditioned on one template's complex projection.
    // Replace just that component, preserving the orthogonal noise. This is a
    // counterexample at the real trigger, not an unweighted rate measurement.
    const Profile profile{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    const auto opening = utc_data_start_at_or_after(UtcTime{std::chrono::seconds{1'800'000'000}},
                                                    profile.utc_opening_period());
    const auto key = datapump::Crypto::amateur();
    const auto schedule = make_utc_opening_schedule(profile, key, utc_opening_address(opening, profile.utc_opening_period()));
    const auto direction = reference_cells(profile, schedule, 173);
    const auto scale = std::sqrt(double(direction.size()));
    std::vector<Sample> iq(direction.size() + cell_samples);
    std::mt19937_64 random(4);
    for (auto& sample : iq) sample = coherent_fixture_noise(random);
    std::complex<double> projection{};
    for (std::size_t i = 0; i < direction.size(); ++i)
        projection += std::complex<double>(iq[i]) * std::conj(std::complex<double>(direction[i]));
    const auto correction = Sample((std::polar(std::sqrt(28.), .625) - projection / scale) / scale);
    for (std::size_t i = 0; i < direction.size(); ++i) iq[i] += correction * direction[i];

    const Search search{.ordinal_count = 1, .carrier_radius_hz = 15.625f, .workers = 2,
                        .compute = Compute::cpu, .acquisition_window_samples = 0};
    Receiver receiver(profile, key, search);
    receiver.set_capture_utc(opening);
    const auto receipts = receiver.push(iq);
    const auto processing = receiver.processing();
    require(processing.coherent_maximum > search.coherent_cutoff && processing.acquisition_exhausted &&
            processing.coherent_opening_rejections > 0 && receipts.empty(),
            "Matrix admitted an Acoustic noise finalist above the ordinary coherent cutoff");

    // Two independent groups, the last partial. An isolated bin with no
    // background is capped at eight, so the sum has power 16 + 8.
    detail::CoherentOpeningTail tail;
    std::array<double, 3> reference{};
    require(tail.add(1., reference, false) && tail.add(1., reference, true) && tail.add(1., reference, true) &&
            std::abs(tail.negative_log_bound() - (24. - std::log(25.) + 3 * std::log1p(-std::exp(-8.)))) < 1.e-10,
            "Matrix coherent opening tail used the wrong partial-window normalization");
}

void coherent_interference_finalists() {
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    const auto opening = utc_data_start_at_or_after(UtcTime{std::chrono::seconds{1'800'000'000}},
                                                    profile.utc_opening_period());
    const auto address = utc_opening_address(opening, profile.utc_opening_period());
    const auto key = datapump::Crypto::amateur();
    std::array<std::uint8_t, 64> a{}, b{};
    a.fill(0x5a);
    b.fill(0x93);
    const auto wanted = make_utc_opening_schedule(profile, key, address);
    const auto other_key = datapump::Crypto::from_independent_roots(a, b);
    const auto other = make_utc_opening_schedule(profile, other_key, address);
    const Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 15.625f, .workers = 1,
                        .compute = Compute::cpu, .acquisition_window_samples = 0};

    // Condition the unrelated waveform's quarter turns so leakage at a
    // quarter-bin offset adds towards word 173. Preserve its positions.
    // No wanted signal is transmitted. This tests a failure, not its rate.
    auto conditioned = other;
    for (unsigned t = 0; t < profile.tone_count(); ++t) {
        auto& tone = conditioned.tones[t];
        const auto& ref = wanted.tones[t];
        const bool below = tone.position[547 ^ other.word_mask] < ref.position[173 ^ wanted.word_mask];
        tone.phase_quarters = (ref.phase_quarters + 3 * t + 2 * below) & 3;
    }
    // Preserve the frozen above-cutoff interference projections. A shaped
    // transmission with the same symbols can already fail the first gate.
    for (bool shaped : {false, true}) {
        auto iq = shaped ? modulate(profile, conditioned, 547) : reference_cells(profile, conditioned, 547);
        iq.resize(iq.size() + cell_samples);
        std::mt19937_64 random(4);
        for (std::size_t i = 0; i < iq.size(); ++i)
            iq[i] = iq[i] * Sample(std::polar(1., std::numbers::pi * i / (2 * cell_samples))) +
                    .002f * coherent_fixture_noise(random);
        Receiver receiver(profile, key, search);
        receiver.set_capture_utc(opening);
        const auto receipts = receiver.push(iq);
        const auto& processing = receiver.processing();
        require(processing.acquisition_exhausted && receipts.empty() &&
                ((shaped && processing.coherent_maximum <= search.coherent_cutoff) ||
                 (processing.coherent_maximum > search.coherent_cutoff && processing.coherent_placement_rejections > 0)),
                "Matrix admitted coherent FSK leakage that passed the white-noise check");

        // Place the receive aperture across two successive unrelated tones.
        // Each string freezes quarter-turn corrections to the 33 source tones,
        // chosen to align their projections toward words 177, 178 and 174
        // under /channel/v1. Preserve the cases with 0, 2 and 3 loud rows.
        const auto asynchronous = [&](unsigned payload, unsigned slip, std::string_view turns,
                                      unsigned seed, float floor) {
            const auto waveform = shaped ? modulate(profile, other, payload) : reference_cells(profile, other, payload);
            constexpr std::array<Sample, 4> rotate{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
            std::mt19937_64 noise(seed);
            std::vector<Sample> capture(waveform.size() + cell_samples);
            for (auto& z : capture) z = floor * coherent_fixture_noise(noise);
            for (std::size_t i = 0; i < waveform.size(); ++i) {
                const auto j = i + slip;
                capture[i] += waveform[j % waveform.size()] * rotate[turns.at(j / cell_samples) - '0'];
            }
            Receiver rx(profile, key, search);
            rx.set_capture_utc(opening);
            const auto events = rx.push(capture);
            const auto& work = rx.processing();
            require(events.empty() && ((shaped && work.coherent_maximum <= search.coherent_cutoff) ||
                    (work.coherent_placement_rejections > 0 && work.coherent_maximum > search.coherent_cutoff)),
                    "Matrix admitted a coherent wrong-key finalist straddling FSK transitions");
        };
        asynchronous(97, cell_samples / 2, "310121000211321123012023331320113", 714, .55f);
        asynchronous(952, cell_samples / 2, "203330002231103303210111232222301", 123, .37f);
        asynchronous(364, 5 * cell_samples / 8, "331213311330322223221210332222032", 123, .37f);
    }

    // Unmodified schedules. A 20 dB stronger other-key word overlaps
    // the wanted signal throughout, including the missing wanted tones.
    const auto source = modulate(profile, wanted, 173);
    const auto interference = modulate(profile, other, 542);
    const auto overlap = [&](double db, unsigned erased, bool reverse_phase = false) {
        const auto amplitude = std::pow(10., db / 20.) / std::sqrt(profile.block_samples());
        std::vector<Sample> capture(2 * source.size() + 2048);
        std::mt19937_64 noise(8675309);
        for (auto& sample : capture) sample = coherent_fixture_noise(noise);
        for (std::size_t i = 0; i < source.size(); ++i) {
            capture[i] += float(10 * amplitude) * interference[i];
            if (i < 12 * cell_samples || i >= (12 + erased) * cell_samples) {
                const bool reversed = reverse_phase && i >= source.size() / 2;
                capture[i] += float(reversed ? -amplitude : amplitude) * source[i];
            }
        }
        Receiver rx(profile, key, search);
        rx.set_capture_utc(opening);
        const auto events = rx.push(capture);
        require(events.size() == 2 && events.front().decision == Decision::data &&
                events.front().payload == 173 && events.front().coherent_window == (reverse_phase ? 16u : 32u) &&
                events.back().decision == Decision::complete,
                "Matrix lost a wanted UTC word or its quiet closure under overlapping other-key FSK");
        const auto& evidence = events.front().coherent_opening;
        require(evidence && evidence->noise > evidence->required && evidence->placement_checked &&
                evidence->placement > evidence->required &&
                rx.processing().coherent_placement_checks > 0,
                "Matrix failed to check and report placement on a strong-interference coherent opening");
    };
    overlap(18., 4);
    overlap(20., 8);
    overlap(20., 4, true); // Half-turn on return needs independent 16-tone windows.

    // Nearby Acoustic. The +20 dB station straddles tone boundaries and
    // stays on throughout the wanted outage and the scored quiet slot.
    // A second unrelated key must not open a message with the same powers.
    const auto train = [&](const datapump::Crypto& station, unsigned payload, unsigned count) {
        auto signal = modulate(profile, make_utc_opening_schedule(profile, station, address), payload);
        for (unsigned n = 1; n < count; ++n) {
            const auto next = make_schedule(profile, station, utc_transmit_word_address(profile, opening, n));
            const auto continued = modulate(profile, next, payload + n);
            signal.insert(signal.end(), continued.begin(), continued.end());
        }
        return signal;
    };
    const auto loud = train(other_key, 542, 3);
    const auto unrelated = modulate(profile, make_utc_opening_schedule(profile,
        datapump::Crypto::from_independent_roots(b, a), address), 173);
    const auto nearby = [&](unsigned slip, bool intended, double offset_hz = 0.) {
        const auto& second = intended ? source : unrelated;
        std::vector<Sample> capture(2 * source.size() + 2048);
        std::mt19937_64 noise(2468);
        for (std::size_t i = 0; i < capture.size(); ++i) {
            capture[i] = .002f * coherent_fixture_noise(noise) + 10.f * loud[i + slip];
            if (!offset_hz || i / cell_samples % 8 != 0) {
                if (i < 12 * cell_samples) capture[i] += second[i];
                else if (i >= 16 * cell_samples && i < second.size()) capture[i] += Sample(0, 1) * second[i];
            }
            if (offset_hz) {
                // Near the search edge, omit every eighth tone as well.
                // Model brief interpolation ripple at the louder station's
                // transitions without telling the receiver which samples.
                if ((i + slip) % cell_samples < 12) capture[i] *= i % 2 ? 1.1f : .9f;
                capture[i] *= Sample(std::polar(1., 2 * std::numbers::pi * offset_hz * i / profile.iq_rate()));
            }
        }
        Receiver rx(profile, key, search);
        rx.set_capture_utc(opening);
        const auto events = rx.push(capture);
        if (!intended) {
            require(events.empty() && rx.processing().acquisition_exhausted,
                    "Matrix admitted two overlapping wrong-key Acoustic stations");
            return;
        }
        require(events.size() == 2 && events.front().decision == Decision::data &&
                events.front().ordinal == wanted.ordinal && events.front().payload == 173 &&
                events.back().decision == Decision::complete &&
                events.back().ordinal == utc_transmit_word_address(profile, opening, 1),
                "Matrix lost a nearby Acoustic word or quiet closure under +20 dB asynchronous FSK");
        auto strict = search;
        strict.acquisition_energy_cutoff = 1.e9f;
        strict.coherent_cutoff = 1.e9f;
        Receiver disabled(profile, key, strict);
        disabled.set_capture_utc(opening);
        require(disabled.push(capture).empty(), "Matrix overlap recovery bypassed explicit cutoffs");
    };
    for (unsigned slip : {cell_samples / 2, 5 * cell_samples / 8}) {
        nearby(slip, false);
        nearby(slip, true);
    }
    for (double offset : {-15.625, 15.625}) {
        nearby(cell_samples / 2, true, offset);
        nearby(cell_samples / 2, false, offset);
    }

    // Start beyond the first timing group and between grid points. A raw
    // timing fit on the louder station used to lose the third wanted word.
    constexpr unsigned leading = 1106, slip = 404;
    const auto strong = train(other_key, 613, 5);
    const auto message = train(key, 173, 3);
    std::vector<Sample> mixed(leading + 4 * source.size() + 2048);
    std::mt19937_64 noise(5714);
    for (std::size_t i = 0; i < mixed.size(); ++i) {
        mixed[i] = .002f * coherent_fixture_noise(noise) + 10.f * strong[i + slip];
        if (i < leading || i - leading >= message.size()) continue;
        const auto slot = (i - leading) % source.size() / cell_samples;
        if (slot < 12) mixed[i] += message[i - leading];
        if (slot >= 16) mixed[i] += Sample(0, 1) * message[i - leading];
    }
    auto blind = search;
    blind.acquisition_window_samples.reset();
    Receiver tracking(profile, key, blind);
    tracking.set_capture_utc(opening - std::chrono::nanoseconds(leading * profile.iq_sample_period_ns()));
    const auto received = tracking.push(mixed);
    require(received.size() == 4 && received.back().decision == Decision::complete &&
            received.back().ordinal == utc_transmit_word_address(profile, opening, 3),
            "Matrix lost closure tracking nearby Acoustic overlap");
    for (unsigned n = 0; n < 3; ++n) {
        const auto expected = leading + n * source.size();
        require(received[n].decision == Decision::data && received[n].payload == 173 + n &&
                received[n].ordinal == utc_transmit_word_address(profile, opening, n) &&
                received[n].first_sample + cell_samples / 8 >= expected &&
                received[n].first_sample <= expected + cell_samples / 8,
                "Matrix followed the louder wrong-key station during a nearby Acoustic message");
    }
}

void coherent_utc_openings() {
    using namespace datapump::matrix;
    coherent_placement_scalar_check();
    coherent_noise_finalist();
    coherent_interference_finalists();
    const Profile profile{.address_mode = AddressMode::utc};
    const UtcTime opening{std::chrono::seconds{1'797'235'474}};
    const auto key = datapump::Crypto::amateur();
    constexpr std::uint16_t payload = 173;
    const auto schedule = make_utc_opening_schedule(profile, key, utc_opening_address(opening, profile.utc_opening_period()));
    const auto source = modulate(profile, schedule, payload);

    const auto replay = [&](double block_en0_db, double clock_ppm, double blocker) {
        Search search{.ordinal_count = 1, .quiet_slots = 2, .workers = 2, .compute = Compute::cpu,
                      .acquisition_window_samples = 64, .clock_trial_ppm = float(std::abs(clock_ppm))};
        const double variance = profile.block_samples() / std::pow(10., block_en0_db / 10.);
        // Exercise coherent-only acquisition for both clock signs with this codebook.
        std::mt19937_64 rng(2);
        std::normal_distribution<double> noise(0, std::sqrt(variance / 2));
        const double arrival = clock_ppm ? detail::fractional_support_samples : 0.;
        const double carrier = clock_ppm ? 3.125 : 0.; // Half-bin shift reverses phase on odd slots.
        std::vector<Sample> capture(3 * profile.block_samples() + profile.tone_samples() + 1024);
        for (std::size_t i = 0; i < capture.size(); ++i) {
            const double time = (double(i) - arrival) * (1. + clock_ppm * 1.e-6);
            const auto signal = detail::sample_bandlimited(source, time);
            capture[i] = Sample(signal * std::polar(1., 2 * std::numbers::pi * carrier * time / sample_rate) +
                                blocker + std::complex<double>{noise(rng), noise(rng)});
        }
        Receiver receiver(profile, key, search);
        receiver.set_capture_utc(opening);
        const auto receipts = receiver.push(capture);
        const auto& processing = receiver.processing();
        require(processing.coherent_opening_verification.assignments > 0,
                "Matrix UTC coherent opening bypassed verification");
        require(receipts.size() == 3 && receipts[0].decision == Decision::data && receipts[0].acquired &&
                receipts[0].payload == payload && receipts[0].coherent_window == profile.tone_count() &&
                receipts[0].clock_ppm == clock_ppm && receipts[0].carrier_hz == carrier &&
                receipts[0].alternate && receipts[0].alternate->score < receipts[0].alternate->cutoff &&
                receipts[1].decision == Decision::quiet && receipts[2].decision == Decision::complete,
                "Matrix lost a coherent-only UTC word, its clock hypothesis or its physical quiet closure");
        const auto& evidence = receipts.front().coherent_opening;
        require(evidence && evidence->noise > evidence->required &&
                evidence->placement_checked == (blocker != 0.) && std::isfinite(evidence->placement),
                "Matrix incorrectly applied the strong-interference test to a coherent UTC opening");
    };
    replay(16., 0., 0.); // Near-threshold word with insufficient per-tone energy evidence.
    replay(18., 0., 20.); // Persistent narrow carrier, 26 dB above the wanted signal.
    replay(18., -100., 0.);
    replay(18., 100., 0.);
}

void fine_phase_acquisition() {
    using namespace datapump::matrix;
    const Profile profile;
    const auto key = datapump::Crypto::amateur();
    constexpr std::uint16_t payload = 173;
    constexpr double carrier_hz = 4.6875;
    constexpr double arrival = 3.75; // Samples.
    constexpr double block_en0_db = 18;
    Search search;
    search.first_ordinal = profile.epoch;
    search.ordinal_count = 1;
    search.carrier_radius_hz = carrier_hz;
    search.acquisition_window_samples = 13;
    search.workers = 2;
    search.compute = Compute::cpu;
    search.keep_detector = false;

    // Isolate the search modes by giving them the same controlled capture.
    // Ordinary simulations deliberately use fresh background noise.
    const auto source = modulate(profile, make_schedule(profile, key, search.first_ordinal), payload);
    std::vector<Sample> capture(3 * profile.block_samples() + profile.tone_samples() + 1024);
    std::mt19937_64 fixture_random(1);
    const double variance = static_cast<double>(profile.block_samples()) / std::pow(10., block_en0_db / 10);
    std::normal_distribution<double> noise(0, std::sqrt(variance / 2));
    const double phase_origin = std::ceil(arrival) - .5;
    for (std::size_t i = 0; i < capture.size(); ++i) {
        const auto signal = detail::sample_bandlimited(source, static_cast<double>(i) - arrival);
        const double phase = 2 * std::numbers::pi * carrier_hz * (static_cast<double>(i) - phase_origin) / sample_rate;
        capture[i] = Sample(signal * std::polar(1., phase) +
                            std::complex<double>{noise(fixture_random), noise(fixture_random)});
    }

    Receiver coarse(profile, key, search);
    require(coarse.push(capture).empty() && coarse.processing().acquisition_exhausted,
            "Matrix coarse control did not exhaust the declared acquisition window");

    search.fine_phase_search = true;
    search.quiet_slots = 2;
    Receiver fine(profile, key, search);
    const auto receipts = fine.push(capture);
    require(receipts.size() == 3 && receipts[0].decision == Decision::data &&
            receipts[0].payload == payload && receipts[0].coherent_window > 0 &&
            receipts[1].decision == Decision::quiet && receipts[2].decision == Decision::complete,
            "Matrix fine phase failed to recover DATA and score two quiet blocks");
}

void run() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    const std::array<std::uint16_t, 1> payload{173};
    const auto no_update = [](SessionUpdate) {};

    Simulation configured;
    configured.channel = Channel::flat;
    configured.spread_hz = 0;
    configured.arrival_seconds = 0.25;
    Search aligned;
    aligned.configured_start = true;
    aligned.ordinal_count = 3;
    require_rejected(
        [&] { (void)simulate(Profile{}, key, aligned, payload, configured, no_update); },
        "configured-start simulation accepted an arrival offset");

    configured.arrival_seconds = 0;
    Profile guarded_aligned;
    guarded_aligned.position_pool = PositionPool::hf_guarded_128;
    auto leading_helper = configured;
    leading_helper.carrier_hz = 0;
    leading_helper.drift_hz_per_second = 0;
    leading_helper.clock_ppm = 0;
    leading_helper.delay_ms = 0;
    leading_helper.helper.emplace();
    require_rejected(
        [&] { (void)simulate(guarded_aligned, key, aligned, payload, leading_helper, no_update); },
        "configured-start simulation accepted unmodeled Helper lead before DATA");
    Search incomplete_menu;
    incomplete_menu.ordinal_count = 2;
    configured.source_ordinal_offset = 2;
    require_rejected(
        [&] { (void)simulate(Profile{}, key, incomplete_menu, payload, configured, no_update); },
        "simulation opened outside the configured acquisition ordinal menu");

    configured.source_ordinal_offset = 0;
    configured.delay_ms = 1;
    require_rejected(
        [&] { (void)simulate(Profile{}, key, incomplete_menu, payload, configured, no_update); },
        "flat channel silently ignored its configured delay");

    const std::span<const std::uint16_t> no_payloads;
    configured.delay_ms = 0;
    require_rejected(
        [&] { (void)simulate(Profile{}, key, incomplete_menu, no_payloads, configured, no_update); },
        "simulation accepted an empty message list");

    Profile short_word;
    short_word.copies = 1;
    configured.block_en0_db = 60;
    configured.seed = 391;
    configured.carrier_hz = 0;
    configured.drift_hz_per_second = 0;
    configured.clock_ppm = 0;
    Search known_calendar;
    known_calendar.first_ordinal = short_word.epoch;
    known_calendar.ordinal_count = 3;
    known_calendar.carrier_radius_hz = 0;
    known_calendar.workers = 2;
    known_calendar.compute = Compute::cpu;
    known_calendar.configured_start = true;
    known_calendar.quiet_slots = 2;
    known_calendar.spread = false;
    const std::array<std::uint16_t, 2> payloads{173, 991};
    std::vector<std::uint16_t> recovered;
    bool physical_completion = false;
    bool complete_after_last_word = false;
    unsigned completion_count = 0;
    std::size_t observed_samples = 0;
    std::uint64_t progress_frames=0, progress_total=0;
    std::vector<CaptureRow> tx_rows, rx_rows;
    std::vector<ScopeTone> tx_tones;
    const auto result = simulate(short_word, key, known_calendar, payloads, configured,
        [&](SessionUpdate update) {
            if (!progress_total) {
                require(update.input_frames_processed==0 && update.input_frames_total>0,
                        "Matrix simulation progress did not declare its receive horizon");
                progress_total=update.input_frames_total;
            }
            require(update.input_frames_total==progress_total && update.input_frames_processed>=progress_frames &&
                    update.input_frames_processed<=progress_total,
                    "Matrix simulation progress moved backward or changed its receive horizon");
            progress_frames=update.input_frames_processed;
            observed_samples = static_cast<std::size_t>(update.processing.received);
            for (const auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data) {
                    if (receipt.payload) recovered.push_back(*receipt.payload);
                }
                if (receipt.decision == Decision::complete) {
                    physical_completion = true;
                    complete_after_last_word = recovered.size() == payloads.size();
                    ++completion_count;
                }
            }
        }, {}, [&](CaptureRow row) { tx_rows.push_back(std::move(row)); },
        [&](ScopeTone tone) { tx_tones.push_back(std::move(tone)); },
        [&](CaptureRow row) { rx_rows.push_back(std::move(row)); });
    require(recovered == std::vector<std::uint16_t>(payloads.begin(), payloads.end()),
            "known-calendar Matrix simulation did not recover consecutive words");
    require(physical_completion, "Matrix simulation did not score two quiet blocks to completion");
    require(completion_count == 1, "Matrix simulation closed before all DATA or more than once");
    require(complete_after_last_word, "Matrix simulation closed before the final DATA word");
    require(observed_samples >= short_word.block_samples() * 4,
            "Matrix simulation omitted the active word or physical quiet observations");
    require(result.received == observed_samples, "Matrix simulation processing report has stale sample count");
    std::uint64_t rx_end=0;
    const auto rx_noise_variance = double(short_word.block_samples()) / std::pow(10., configured.block_en0_db / 10.);
    for (const auto& row:rx_rows) {
        require(row.first_sample==rx_end && row.sample_count>0 && row.sample_count<=cell_samples && !row.gap_before,
                "Short Matrix simulation lost or reordered a measured capture row");
        const auto expected_noise_db = 10 * std::log10(rx_noise_variance / double(row.sample_count));
        require(!row.snapshot_step_samples && row.noise_reference_db &&
                    std::abs(*row.noise_reference_db - expected_noise_db) < 1e-4,
                "Short Matrix simulation reported sparse capture or inconsistent FFT noise");
        rx_end+=row.sample_count;
    }
    require(rx_end==progress_total && progress_frames==progress_total && rx_rows.size()>tx_rows.size() &&
            !tx_rows.empty() && rx_rows.front().iq!=tx_rows.front().iq &&
            std::ranges::all_of(rx_rows.front().power_db,[](float value) { return std::isfinite(value); }),
            "Matrix replay did not observe the post-channel spectrum throughout DATA and quiet");
    require(tx_rows.size() == payloads.size() * short_word.block_samples() / cell_samples,
            "Matrix simulated TX scope omitted DATA or included virtual receiver quiet or sinc padding");
    require(tx_tones.size() == payloads.size() * short_word.tone_count(),
            "Matrix simulated TX tone scope omitted the scheduled tones");
    const std::array schedules{make_schedule(short_word, key, known_calendar.first_ordinal),
                               make_schedule(short_word, key, known_calendar.first_ordinal + 1)};
    for (std::size_t i = 0; i < payloads.size(); ++i) {
        const auto& schedule = schedules[i];
        const auto expected = modulate(short_word, schedule, payloads[i], 1.f, active_neighbors(schedules, payloads, i));
        for (std::size_t offset = 0; offset < expected.size(); offset += cell_samples) {
            const auto absolute = i * expected.size() + offset;
            const auto& row = tx_rows[absolute / cell_samples];
            require(row.first_sample == absolute && row.sample_count == cell_samples &&
                    !row.snapshot_step_samples && !row.gap_before && !row.noise_reference_db &&
                    std::ranges::equal(row.iq, std::span(expected).subspan(offset, cell_samples)),
                    "Matrix simulated TX scope did not observe the consecutive pre-channel words");
        }
        for (std::size_t slot = 0; slot < short_word.tone_count(); ++slot) {
            const auto& tone = tx_tones[i * short_word.tone_count() + slot];
            const auto& scheduled = schedule.tones[slot];
            const auto start = i * short_word.block_samples() + short_word.tone_offset(slot);
            const auto position = scheduled.position[payloads[i] ^ schedule.word_mask];
            require(tone.slot == slot && tone.position == position &&
                    tone.first_sample == start && tone.end_sample == start + short_word.tone_samples(),
                    "Matrix simulated TX tone projection changed the scheduled timing or payload");
            // Compare the scope against the actual tapered, frequency-slewed
            // aperture. A constant phasor would conceal the shaped samples.
            std::array<std::complex<double>, cell_samples + 1> sums{};
            for (int j = 0; j < cell_samples; ++j)
                sums[j + 1] = sums[j] + std::complex<double>(expected[slot * cell_samples + j]) *
                    std::polar(1., -2 * std::numbers::pi * (first_bin + position) * j / cell_samples);
            const auto stride = cell_samples / tone.iq.size();
            double power = 0;
            for (std::size_t j = 0; j < tone.iq.size(); ++j) {
                const auto center = j * stride + stride / 2;
                const auto begin = center > cell_samples / 2 ? center - cell_samples / 2 : 0;
                const auto end = std::min<std::size_t>(center + cell_samples / 2, cell_samples);
                const auto desired = (sums[end] - sums[begin]) / double(end - begin);
                require(std::abs(std::complex<double>(tone.iq[j]) - desired) < 1.e-5,
                        "Matrix simulated TX scope lost the measured transition phase");
                power += std::norm(sums[(j + 1) * stride] - sums[j * stride]) / stride;
            }
            require(std::abs(tone.coherence - std::norm(sums.back()) / (cell_samples * power)) < 1.e-5,
                    "Matrix simulated TX scope coherence does not match measured DATA");
        }
    }

    // Blind acquisition also exercises the fractional sample-time interpolator
    // and off-bin carrier search. The source address is deliberately hidden
    // one position into the initial two-address public search menu.
    Search blind;
    blind.first_ordinal = short_word.epoch;
    blind.ordinal_count = 2;
    blind.carrier_radius_hz = 3.125f;
    blind.workers = 2;
    blind.compute = Compute::cpu;
    blind.spread = false;
    Simulation impaired;
    impaired.channel = Channel::flat;
    impaired.block_en0_db = 60;
    impaired.seed = 517;
    impaired.source_ordinal_offset = 1;
    impaired.carrier_hz = 1.5;
    impaired.drift_hz_per_second = 0;
    impaired.clock_ppm = 0;
    impaired.arrival_seconds = 0.37015625; // 1184.5 receiver samples
    impaired.delay_ms = 0;
    impaired.spread_hz = 0;
    std::vector<std::uint16_t> blind_recovered;
    bool blind_complete = false;
    unsigned tx_observer_attempts = 0, rx_observer_attempts = 0;
    (void)simulate(short_word, key, blind, std::span(payloads).first(1), impaired,
        [&](SessionUpdate update) {
            for (const auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data && receipt.payload)
                    blind_recovered.push_back(*receipt.payload);
                if (receipt.decision == Decision::complete) blind_complete = true;
            }
        }, {}, [&](CaptureRow) {
            ++tx_observer_attempts;
            throw std::runtime_error("Simulated scope observer closed");
        }, {}, [&](CaptureRow) {
            ++rx_observer_attempts;
            throw std::runtime_error("Simulated receive scope observer closed");
        });
    require(blind_recovered == std::vector<std::uint16_t>{payloads.front()},
            "blind Matrix simulation missed a fractional-start, off-bin DATA word");
    require(blind_complete, "blind Matrix simulation did not finish after physical quiet scoring");
    require(tx_observer_attempts == 1, "Matrix simulation kept publishing to a failing TX scope observer");
    require(rx_observer_attempts == 1, "Matrix simulation kept publishing to a failing receive scope observer");

    short_word.hopping = true;
    blind_recovered.clear();
    blind_complete = false;
    tx_tones.clear();
    (void)simulate(short_word, key, blind, std::span(payloads).first(1), impaired,
        [&](SessionUpdate update) {
            for (const auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data && receipt.payload)
                    blind_recovered.push_back(*receipt.payload);
                if (receipt.decision == Decision::complete) blind_complete = true;
            }
        }, {}, {}, [&](ScopeTone tone) { tx_tones.push_back(std::move(tone)); });
    require(blind_recovered == std::vector<std::uint16_t>{payloads.front()} && blind_complete,
            "hopped Matrix simulation did not recover DATA and finish on scored quiet");
    require(tx_tones.size() == short_word.tone_count() &&
            tx_tones.front().first_sample == short_word.tone_offset(0) &&
            tx_tones.back().end_sample == short_word.tone_offset(short_word.tone_count() - 1) + short_word.tone_samples() &&
            tx_tones[2].first_sample > tx_tones[1].end_sample,
            "Matrix simulated TX tone scope included a hopping guard interval");

    Profile guarded;
    guarded.position_pool = PositionPool::hf_guarded_128;
    impaired.cover_power_ratio = .5;
    impaired.cover_fixture_seed = 7;
    blind_recovered.clear();
    blind_complete = false;
    (void)simulate(guarded, key, blind, std::span(payloads).first(1), impaired,
        [&](SessionUpdate update) {
            for (const auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data && receipt.payload)
                    blind_recovered.push_back(*receipt.payload);
                if (receipt.decision == Decision::complete) blind_complete = true;
            }
        });
    require(blind_recovered == std::vector<std::uint16_t>{payloads.front()} && blind_complete,
            "Matrix guarded cover simulation lost DATA or physical quiet completion");
}

void held_clock_tolerance() {
    using namespace datapump::matrix;
    using namespace std::chrono;
    const auto key = datapump::Crypto::amateur();
    const Profile profile{.copies = 1, .cells_per_tone = 9, .address_mode = AddressMode::utc};
    Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 3.125f,
        .workers = 2, .compute = Compute::cpu, .keep_detector = false,
        .acquisition_window_samples = 256, .clock_tolerance_ppm = 1000};
    require(search.tracking_radius_steps(profile) == 4,
            "Matrix unnecessarily expanded the one-quiet held clock window");
    search.quiet_slots = 2;
    require(search.tracking_radius_steps(profile) == 6,
            "Matrix did not allow two words of held clock displacement");
    const Profile planned{.copies = 4, .cells_per_tone = 32};
    const Search planned_search{.quiet_slots = 2, .clock_tolerance_ppm = 100};
    require(planned_search.tracking_radius_steps(planned) == 8,
            "Matrix did not bound held clock tolerance for the long automatic candidate");

    const auto rejects = [&](const Profile& invalid_profile, const Search& invalid_search) {
        try {
            Receiver receiver(invalid_profile, key, invalid_search);
            return false;
        } catch (const datapump::Error&) {
            return true;
        }
    };
    require(rejects(Profile{.copies = 1}, search) && rejects(planned, search),
            "Matrix accepted held clock tolerance outside its tone or tracking bounds");
    auto invalid_search = search;
    invalid_search.clock_trial_ppm = 100;
    require(rejects(profile, invalid_search), "Matrix combined held tolerance with affine clock trials");
    invalid_search = search;
    invalid_search.drift_trial_hz_per_second = .1;
    require(rejects(profile, invalid_search), "Matrix combined static held tolerance with affine drift trials");
    invalid_search = search;
    invalid_search.configured_start = true;
    require(rejects(profile, invalid_search), "Matrix accepted held tolerance with fixed timing");
    invalid_search = search;
    invalid_search.fine_phase_search = true;
    require(rejects(profile, invalid_search), "Matrix accepted held tolerance with fine phase search");

    constexpr std::array<std::uint16_t, 2> payloads{173, 991};
    const UtcTime opening{seconds{1'800'000'000}};
    for (double clock_ppm : {-1000., 1000.}) {
        const Simulation channel{.channel = Channel::flat, .block_en0_db = 76,
            .carrier_hz = 0, .drift_hz_per_second = 0, .clock_ppm = clock_ppm, .arrival_seconds = .037,
            .delay_ms = 0, .spread_hz = 0, .scheduled_data_utc = opening, .capture_clock_offset = 875ms};
        std::vector<Receipt> receipts;
        std::vector<Sample> capture;
        const auto stats = simulate(profile, key, search, payloads, channel, [&](SessionUpdate update) {
            for (auto& receipt : update.receipts) receipts.push_back(std::move(receipt));
        }, {}, {}, {}, [&](const CaptureRow& row) {
            capture.insert(capture.end(),row.iq.begin(),row.iq.begin()+row.sample_count);
        });
        // A second simulation would add fresh noise. Compare the same real
        // tail drained separately, plus causal input when no opening changed.
        require(capture.size()==stats.received, "Held clock comparison needs the complete capture");
        for (bool causal : {false,true}) {
            if (causal && stats.interference.retrospective_samples) continue;
            Receiver rx(profile,key,search);
            rx.set_capture_utc(opening+channel.capture_clock_offset-round<nanoseconds>(duration<double>{channel.arrival_seconds}));
            std::vector<Receipt> replay;
            for (std::size_t at=0; at<capture.size(); at+=4096) {
                const auto part=std::span(capture).subspan(at,std::min<std::size_t>(4096,capture.size()-at));
                for (auto& r : causal ? rx.push(part) : rx.push_stream(part))
                    replay.push_back(std::move(r));
            }
            if (!causal)
                for (auto& r : rx.push_stream({},true)) replay.push_back(std::move(r));
            require(std::ranges::equal(receipts,replay,[](const Receipt& a,const Receipt& b) {
                return a.decision==b.decision && a.ordinal==b.ordinal && a.payload==b.payload &&
                       a.acquired==b.acquired && a.scored_through==b.scored_through;
            }), "Matrix held clock decisions changed with lookahead or drain partition");
        }
        const bool correct = receipts.size() == 4 && receipts[0].decision == Decision::data && receipts[0].payload == payloads[0] &&
                receipts[0].acquired && receipts[1].decision == Decision::data && receipts[1].payload == payloads[1] &&
                !receipts[1].acquired && receipts[2].decision == Decision::quiet &&
                receipts[3].decision == Decision::complete;
        if (!correct) {
            std::cerr << "Held clock " << clock_ppm << " ppm, opening treatment "
                      << stats.interference.retrospective_samples << " samples\n";
            for (const auto& r : receipts)
                std::cerr << "decision " << int(r.decision) << " payload " << r.payload.value_or(0)
                          << " acquired " << r.acquired << " score " << r.score << " cutoff " << r.cutoff
                          << " through " << r.scored_through << '\n';
        }
        require(correct, "Matrix held clock search missed DATA, reacquired inside the message, or closed early");
        for (std::size_t slot = 0; slot < receipts.size(); ++slot)
            require(receipts[slot].ordinal == utc_transmit_word_address(profile, opening, slot) &&
                    receipts[slot].clock_ppm == 0,
                    "Matrix held clock search changed the UTC sequence or claimed to fit a clock trial");
        const auto quiet_end = (channel.arrival_seconds * profile.iq_rate() + 4 * profile.block_samples()) /
                               (1 + clock_ppm * 1e-6);
        require(receipts.back().scored_through >= quiet_end && stats.input_gaps == 0,
                "Matrix completed held-clock reception before observing the second quiet word");
    }
}

void held_quiet_batch_parity() {
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .cells_per_tone = 16};
    Search search{.ordinal_count = 1, .carrier_radius_hz = 0., .workers = 2, .compute = Compute::cpu,
        .acquisition_window_samples = 4096};
    const auto key = datapump::Crypto::amateur();
    std::mt19937 random(572);
    std::normal_distribution<float> noise;
    std::vector<Sample> input(profile.block_samples() + profile.tone_samples() + 6144);
    for (auto& sample : input) sample = {noise(random), noise(random)};
    for (const auto clock_trial : {0.f, 30.f}) {
        search.clock_trial_ppm = clock_trial;
        search.coarse_group_batching = false;
        Receiver serial(profile, key, search);
        search.coarse_group_batching = true;
        Receiver batched(profile, key, search);
        require(serial.push(input).empty() && batched.push(input).empty(),
            "Matrix admitted a DATA word on the held quiet batching fixture");
        const auto reference = serial.processing();
        const auto actual = batched.processing();
        require(actual.coarse_groups_batched >= 4 && actual.coarse_groups_discarded == 0 &&
                actual.acquisition_exhausted && reference.acquisition_exhausted &&
                actual.scored_through == reference.scored_through && actual.coherent.units == reference.coherent.units,
            "Matrix held batching changed the completed public acquisition search");
        require(actual.energy_maximum && reference.energy_maximum && actual.coherent_maximum && reference.coherent_maximum &&
                std::abs(*actual.energy_maximum - *reference.energy_maximum) < 1.e-4f &&
                std::abs(*actual.coherent_maximum - *reference.coherent_maximum) < 1.e-4f && actual.acquisition_observation,
            "Matrix held batching changed evidence or lost its quiet observation");
    }
}

void deep_utc_acquisition() {
    using namespace datapump::matrix;
    using namespace std::chrono;
    constexpr UtcTime capture{seconds{1'800'000'000}};
    const Search search{.acquisition_energy_cutoff = 9.25f};
    constexpr std::array<unsigned, 5> factors{1, 2, 4, 8, max_long_checkpoint_factor};
    constexpr std::array<unsigned, 5> expected_maximum{9, 11, 16, 26, max_long_utc_candidates};
    for (std::size_t index = 0; index < factors.size(); ++index) {
        const auto factor = factors[index];
        Profile profile{.copies = 1, .cells_per_tone = max_unmerged_long_tone_cells * factor,
                        .address_mode = AddressMode::utc};
        if (factor == max_long_checkpoint_factor && !profile.long_waveform_samples_fit()) continue;
        const auto slot = profile.utc_key_slot();
        const auto step = nanoseconds{(1'000'000'000 / profile.iq_rate()) *
                                      std::int64_t(profile.acquisition_step_samples())};
        const auto allowance = step + utc_search_radius;
        const auto cutoff = search.energy_cutoff_for(profile, true);
        const auto expected_cutoff = std::sqrt(9.25 * 9.25 + 2. * std::log(double(factor)));
        require(std::abs(cutoff - expected_cutoff) < 1.e-5 &&
                search.energy_cutoff_for(profile, false) == long_acquisition_energy_cutoff,
                "Matrix deep UTC search did not charge the wider blind address family independently of tracking");
        unsigned maximum = 0;
        for (auto offset = milliseconds{0}; offset < slot; offset += milliseconds{1}) {
            const auto center = capture + offset;
            const auto candidates = utc_candidate_word_points(center - step, center + step, slot,
                factor == max_long_checkpoint_factor ? max_long_utc_candidates : max_utc_candidates);
            const auto legacy = utc_candidate_word_points(center - step / factor, center + step / factor, slot);
            const auto first = utc_address_for(center - allowance + slot - nanoseconds{1}, slot);
            const auto last = utc_address_for(center + allowance, slot);
            require(candidates.first == first && candidates.count == last - first + 1 &&
                    candidates.count <= legacy.count * factor,
                    "Matrix deep UTC search dropped a clock endpoint or exceeded its acquisition allowance");
            maximum = std::max(maximum, candidates.count);
        }
        require(maximum == expected_maximum[index], "Matrix deep UTC search altered the exact opening lattice");
        profile.address_mode = AddressMode::ordinal;
        require(search.energy_cutoff_for(profile, true) == *search.acquisition_energy_cutoff,
                "Matrix charged UTC candidates to an ordinal search");
    }
}

void gpsdo_diffuse_link_plan() {
    using namespace datapump::matrix;
    LinkInputs link{.path_loss_db = 190., .shift_hz = 30.e6,
        .baseband_oscillator = "gpsdo-ocxo", .shift_oscillator = "baseband-clock"};
    const Profile deepest{.copies = 1, .cells_per_tone = legacy_max_long_tone_cells, .address_mode = AddressMode::utc};
    const auto plan = plan_link(link, deepest);
    if (!deepest.audio_samples_fit(deepest.block_samples())) {
        require(!plan.fits && plan.limit.find("platform audio sample range") != std::string::npos,
            "Matrix GPSDO plan exceeded the platform's PCM range");
        return;
    }

    require(plan.fits && plan.cn0_db_hz == -16. && plan.margin_db >= link.reserve_db &&
            plan.profile.block_samples() == deepest.block_samples() && plan.profile.position_count() == grid_positions &&
            plan.profile.utc_opening_period() == std::chrono::milliseconds{2048} &&
            plan.search.long_diffuse_projection && !plan.search.spread && !plan.search.long_carrier_wander_hz &&
            !plan.search.helper_assistance && plan.search.carrier_radius_hz > .003f && plan.search.carrier_radius_hz < .00301f &&
            plan.declared_oscillators.shared_reference && plan.search.clock_tolerance_ppm == .0001f,
        "Matrix Auto did not select the precise-reference diffuse search at the requested reserve");
    const auto manual = plan_search_for_profile(link, plan.profile);
    require(manual.long_diffuse_projection && manual.carrier_radius_hz == plan.search.carrier_radius_hz,
        "Matrix manual receive geometry lost the declared GPSDO search");

    link.path_loss_db = 191.;
    const auto longer = plan_link(link, deepest);
    require(longer.fits && longer.search.long_diffuse_projection && longer.profile.long_checkpoint_factor() == 16 &&
            longer.profile.block_samples() > std::numeric_limits<std::uint32_t>::max() &&
            longer.profile.utc_opening_period() == plan.profile.utc_opening_period() &&
            longer.word_seconds == 1677721.6,
        "Matrix GPSDO plan did not fit the next path-loss tier within its UTC and history geometry");
    const auto key = datapump::Crypto::amateur();
    const AudioWaveform audio(longer.profile, make_schedule(longer.profile, key, 57314), 53);
    std::array<float, 257> before{}, after{};
    const auto cell_frames = longer.profile.audio_samples(cell_samples);
    const auto end = audio.size_samples();
    require(audio.render(before, end - 2 * cell_frames) == before.size() &&
            audio.render(after, end - cell_frames) == after.size() && before == after &&
            audio.render(after, end) == 0,
        "Matrix lost precise streaming audio coordinates in a native hold beyond 32-bit frame counts");

    link.path_loss_db = 180.;
    const auto shorter = plan_link(link, deepest);
    require(shorter.fits && shorter.word_seconds < plan.word_seconds,
        "Matrix GPSDO Auto inflated airtime on the previously accepted link");
    link.path_loss_db = 190.;
    link.shift_oscillator = "ic-7100";
    const auto independent_rf = plan_link(link, deepest);
    require(!independent_rf.fits && !independent_rf.search.long_diffuse_projection && independent_rf.carrier_error_hz >= 30.,
        "Matrix GPSDO search escaped the declared shift oscillator's carrier envelope");
}

void interleaved_weak_link_boundary() {
    using namespace datapump::matrix;
    const Profile visits{.copies = 32, .cells_per_tone = 12800, .address_mode = AddressMode::utc};
    if (!visits.long_waveform_samples_fit()) return;

    LinkInputs link{.path_loss_db = 193.9, .shift_hz = 30.e6,
        .baseband_oscillator = "gpsdo-xo", .shift_oscillator = "baseband-clock", .spread = "none"};
    // Exercise the extended coherent aperture on both sides of the
    // rolling reference's limit. At these holds the FFT window energy
    // denominator exceeds the unsigned 32-bit range.
    for (const auto loss : {193.9, 194., 194.08, 194.1, 195.5}) {
        auto input = link;
        input.path_loss_db = loss;
        const auto full = plan_link(input, {.address_mode = AddressMode::utc});
        require(full.fits && full.search.mfsk_coherent_symbol && full.profile.tone_samples() > 65535 &&
                full.profile.mfsk_group(5, 0).depth == 5 && full.margin_db >= input.reserve_db &&
                full.margin_db < input.reserve_db + .2 && full.estimated_receiver_work <= 1. &&
                full.word_seconds < visits.mean_word_seconds(),
                "Matrix lost a deep coherent page or mispriced the long aperture");
    }
    // Keep the original rolling-boundary test on the compact calendar
    // bank, which does not perform the extended Console page search.
    link.allow_dense_mfsk = true;
    const auto established = plan_link(link, {.address_mode = AddressMode::utc});
    link.path_loss_db = 194.;
    const auto boundary = plan_link(link, {.address_mode = AddressMode::utc});
    require(established.fits && boundary.fits && boundary.profile.copies == visits.copies &&
            boundary.profile.cells_per_tone == visits.cells_per_tone &&
            boundary.profile.block_samples() == established.profile.block_samples() &&
            boundary.profile.utc_opening_period() == established.profile.utc_opening_period() &&
            boundary.search.long_diffuse_projection && !boundary.search.long_diffuse_translations &&
            boundary.search.carrier_radius_hz == established.search.carrier_radius_hz &&
            boundary.estimated_receiver_work == established.estimated_receiver_work &&
            std::abs(boundary.margin_db - (established.margin_db - .1)) < 1.e-9,
        "Matrix discarded an eligible interleaving at its planned loss boundary");

    // Fewer boundaries recover just enough timing support on the last
    // tenth of a decibel. Quote the same best geometry across rejection.
    link.path_loss_db = 194.08;
    const auto last = plan_link(link, {.address_mode = AddressMode::utc});
    link.path_loss_db = 194.1;
    const auto rejected = plan_link(link, {.address_mode = AddressMode::utc});
    require(last.fits && last.margin_db >= link.reserve_db && last.profile.copies == 16 &&
            last.profile.block_samples() == visits.block_samples() &&
            !rejected.fits && rejected.profile.copies == last.profile.copies &&
            rejected.profile.cells_per_tone == last.profile.cells_per_tone &&
            std::abs(rejected.margin_shortfall_db - (.02 + link.reserve_db - last.margin_db)) < 1.e-9,
        "Matrix omitted the interleaved profile when quoting the remaining shortfall");

    const auto schedule = make_utc_opening_schedule(boundary.profile, datapump::Crypto::amateur(), 877480160);
    require(schedule.tones.size() == visits.tone_count() &&
            std::ranges::all_of(schedule.tones, [&](const Tone& tone) {
                return std::ranges::all_of(tone.position, [&](auto position) {
                    return boundary.profile.contains_position(position);
                });
            }),
        "Matrix changed keyed tone coverage for a boundary interleaving");

    // Compare the two explicit four-visit profiles at equal map and
    // tracking sizes to isolate growth in the rolling prefix.
    const Profile four_visits{.copies = 4, .cells_per_tone = 102400, .address_mode = AddressMode::utc};
    auto manual = four_visits;
    manual.cells_per_tone = extended_centered_visit_cells;
    if (!manual.long_waveform_samples_fit()) return;
    manual.validate();
    link.path_loss_db = 195.5;
    const auto deep_quote = plan_link(link, manual);
    require(deep_quote.fits && deep_quote.profile.copies == manual.copies &&
            deep_quote.profile.cells_per_tone == manual.cells_per_tone && deep_quote.margin_db >= link.reserve_db &&
            !plan_link(link, {.address_mode = AddressMode::utc}).fits,
        "The explicit deep Matrix hold did not extend the model while preserving the Auto boundary");
    const auto& search = deep_quote.search;
    const auto opening = utc_opening_time(877480160, manual.utc_opening_period());
    require(manual.block_samples() == 2 * visits.block_samples() &&
            manual.acquisition_step_samples() == visits.acquisition_step_samples() &&
            manual.utc_key_slot() == visits.utc_key_slot() &&
            utc_transmit_word_address(manual, opening, 1) - utc_transmit_word_address(manual, opening, 0) ==
                2 * visits.address_step() && search.long_diffuse_projection,
        "Explicit Matrix deep hold changed the acquisition lattice or continuation address");

    const WorkspaceUse use{.workers = 1};
    const auto short_bytes = estimate_workspace_bytes(four_visits, search, use);
    const auto long_bytes = estimate_workspace_bytes(manual, search, use);
    const auto prefix_growth = visits.block_samples() / visits.acquisition_step_samples() *
        2 * cell_samples * sizeof(std::uint32_t);
    require(long_bytes >= short_bytes + prefix_growth && prefix_growth == 200ULL * 1024 * 1024,
        "The explicit Matrix deep hold did not reserve its doubled rolling prefix");

    auto rejected_search = search;
    rejected_search.compute = Compute::cpu;
    rejected_search.workers = 1;
    rejected_search.workspace_bytes = static_cast<std::size_t>(short_bytes);
    bool bounded = false;
    try { check_operation_workspace(manual, rejected_search); }
    catch (const datapump::Error& error) { bounded = std::string_view(error.what()).find("DSP workspace") != std::string_view::npos; }
    require(bounded, "The longer Matrix profile ignored a DSP budget for the shorter profile");
    link.shift_oscillator = "ic-7100";
    require(!plan_link(link, manual).fits, "The explicit deep Matrix hold silently accepted an incompatible oscillator");
}

void diffuse_rolling_checkpoint() {
    using namespace datapump::matrix;
    using namespace datapump::matrix::detail;
    constexpr unsigned stride = LongPower::checkpoint_samples;
    constexpr unsigned cells = LongPower::cells_per_checkpoint;
    constexpr unsigned factor = 2;
    constexpr unsigned blocks = 8;
    constexpr unsigned tone_bin = projection_bins - 20;
    std::vector<Sample> input(blocks * stride);
    std::mt19937 random(1745);
    std::normal_distribution<float> noise(0.f, .1f);
    for (unsigned index = 0; index < input.size(); ++index)
        input[index] = std::polar(1.f, float(2. * std::numbers::pi * tone_bin * (index % projection_bins) / projection_bins)) +
            Sample{noise(random), noise(random)};

    LongPower contiguous(input.size(), false, factor, true);
    LongPower split(input.size(), false, factor, true);
    EnergySearch workers(Compute::cpu, 2);
    require(split.push(std::span(input).first(stride - 13), workers) == 0 && split.buffered_samples() == stride - 13,
        "Matrix diffuse projection published a partial checkpoint");
    for (auto remaining = std::span(input).subspan(stride - 13); !remaining.empty();) {
        const auto part = remaining.first(std::min<std::size_t>(remaining.size(), stride + 43));
        split.push(part, workers);
        remaining = remaining.subspan(part.size());
    }
    contiguous.push(input, workers);
    std::array<float, projection_bins> expected{}, actual{};
    contiguous.row(0, blocks * cells, expected);
    split.row(0, blocks * cells, actual);
    require(expected == actual && split.buffered_samples() == 0 &&
            std::ranges::max_element(actual) == actual.begin() + tone_bin && actual[tone_bin] > 2.f,
        "Matrix diffuse checkpoint lost its spectral peak or depended on capture chunking");
    split.reset(123);
    std::fill(input.begin(), input.end(), Sample{});
    split.push(input, workers);
    split.row(123, blocks * cells, actual);
    require(std::ranges::all_of(actual, [](auto value) { return value == 1.f; }),
        "Matrix diffuse checkpoint retained evidence across a capture discontinuity");

    // A strong fractional-bin carrier used to saturate the same-parity
    // reference on the compact 8 kHz rolling path before keyed scoring.
    const Profile p{.copies=1, .cells_per_tone=96, .position_pool=PositionPool::hf_wide_offset,
                    .waveform=Waveform::mid_15};
    LongDiffuse rolling(p,wide_offset_power_plan);
    std::array<double,projection_bins> power{};
    for (const double hz : {-517., -484., 484., 517.}) {
        for (unsigned i=0;i<stride;++i)
            input[i]=Sample(std::polar(1.,2.*std::numbers::pi*hz*i/p.iq_rate_hz())) +
                     .001f*Sample{noise(random),noise(random)};
        rolling.project(std::span(input).first(stride),power,{});
        const auto carrier=(projection_bins+std::lround(hz*projection_bins/p.iq_rate_hz()))%projection_bins;
        require(power[carrier]-power[carrier+20]>4.*cells,
                "Matrix wide rolling projection lost contrast on a bright off-grid tone");
    }
}

void declared_spread_weak_link_planning() {
    using namespace datapump::matrix;
    LinkInputs link{.path_loss_db = 190., .shift_hz = 30.e6,
        .baseband_oscillator = "gpsdo-xo", .shift_oscillator = "baseband-clock",
        .oscillator_environment = OscillatorEnvironment::verified_lock};
    const Profile geometry{.address_mode = AddressMode::utc};
    // Keep the rolling calendar and phase-model checks below, even
    // where the extended Console search can now protect a full page.
    link.allow_dense_mfsk = true;
    for (const auto label : {"sub9-best", "sub9-moderate", "sub9-worst", "hf-best",
                             "hf-midlatitude-moderate", "ft8-disturbed", "acoustic-worst"}) {
        link.spread = label;
        const auto plan = plan_link(link, geometry);
        require(plan.fits && plan.profile.waveform == Waveform::standard && plan.search.long_diffuse_projection &&
                plan.simulation_channel == Channel::diffuse && plan.search.long_diffuse_doppler_hz == float(plan.doppler_hz) &&
                std::abs(plan.search.long_diffuse_phase_rad_sqrt_s - .5 * std::numbers::pi / 180.) < 1.e-9,
                "Matrix lost a feasible narrow diffuse preset or its GPSDO XO phase declaration");
    }
    const std::array broad{
        std::pair{"eme-focused", Waveform::mid_15}, std::pair{"hf-moderate", Waveform::mid_15_31},
        std::pair{"aurora-best", Waveform::mid_15_31}, std::pair{"hf-worst", Waveform::mid_15_62},
        std::pair{"aurora-worst", Waveform::wide_125}};
    for (const auto& [label, waveform] : broad) {
        link.spread = label;
        link.path_loss_db = 190.;
        const auto below_reserve = plan_link(link, geometry);
        require(!below_reserve.fits && below_reserve.profile.long_tone_energy() &&
                below_reserve.profile.waveform == waveform && below_reserve.margin_shortfall_db > 0.,
                "Matrix omitted the compatible broad profile when estimating an infeasible 190 dB link");
        link.path_loss_db = 174.;
        auto blind = link;
        blind.allow_dense_mfsk = false;
        const auto full = plan_link(blind, geometry);
        require(full.fits && full.margin_db >= blind.reserve_db &&
                (full.profile.mfsk_interleave_depth() >= 5 ||
                 (full.search.long_diffuse_projection && !full.preferred_rate_note.empty())),
                "Auto lost the protected diffuse HF link or hid its reduced depth");
        const auto plan = plan_link(link, geometry);
        require(plan.fits && plan.profile.iq_rate() == 8000 && plan.profile.waveform == waveform &&
                plan.profile.long_tone_energy() && plan.search.long_diffuse_projection &&
                plan.profile.utc_opening_period() == std::chrono::milliseconds{2048} &&
                plan.simulation_channel == Channel::diffuse &&
                plan.search.energy_cutoff_for(plan.profile, true) >= compact_acquisition_energy_cutoff,
                "Matrix long diffuse search lost a compatible fast sample grid, UTC cadence or compact acquisition cutoff");
        const auto configured = plan_search_for_profile(link, plan.profile);
        require(configured.long_diffuse_projection && configured.long_diffuse_doppler_hz == float(plan.doppler_hz),
                "Matrix manual geometry discarded the declared Doppler model");
    }
    link.path_loss_db = 172.;
    link.baseband_oscillator = "crystal";
    link.shift_oscillator = "ic-7100";
    link.shift_hz = 10.e6;
    const auto independent_rf = plan_link(link, geometry);
    require(independent_rf.fits && independent_rf.profile.waveform == Waveform::wide_125 &&
            independent_rf.search.long_diffuse_projection && independent_rf.search.clock_tolerance_ppm == 100.f &&
            independent_rf.search.carrier_radius_hz > 10.f && independent_rf.search.carrier_radius_hz < 13.75f,
            "Matrix did not plan for bounded carrier motion and clock slip on a wide diffuse link without GPSDO");
    link.shift_hz = 30.e6;
    link.experimental_daily_carrier = true;
    const auto moving_carrier = plan_link(link, geometry);
    const auto& profile = moving_carrier.profile;
    const auto first = profile.position_begin();
    const auto last = first + profile.position_extent() - 1;
    const auto center = profile.receive_audio_center_hz();
    const auto required_radius = moving_carrier.carrier_error_hz;
    require(moving_carrier.fits && profile.position_pool == PositionPool::hf_full_rolling &&
            profile.position_count() == 16 && !profile.wide_if_capture && required_radius > 30. &&
            moving_carrier.search.carrier_radius_hz >= required_radius &&
            moving_carrier.search.long_carrier_wander_hz >= required_radius &&
            moving_carrier.minimum_capture_audio_hz <= center + profile.position_hz(first) - required_radius &&
            moving_carrier.maximum_capture_audio_hz >= center + profile.position_hz(last) + required_radius &&
            moving_carrier.minimum_capture_audio_hz >= profile.capture_audio_low_hz() &&
            moving_carrier.maximum_capture_audio_hz <= profile.capture_audio_high_hz(),
        "Matrix did not retain the broad link's declared carrier range in guarded SSB capture");
}

void compact_rolling_link_for_ic7100() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const Profile geometry{.address_mode = AddressMode::utc};
    LinkInputs link{.path_loss_db = 174., .shift_hz = 30.e6,
        .baseband_oscillator = "crystal", .shift_oscillator = "ic-7100", .experimental_daily_carrier = true};
    constexpr std::array cases{std::pair{"eme-focused", 128u}, std::pair{"hf-moderate", 64u},
        std::pair{"hf-worst", 32u}, std::pair{"aurora-best", 64u}, std::pair{"aurora-worst", 16u}};
    for (const auto& [spread, positions] : cases) {
        link.spread = spread;
        const auto plan = plan_link(link, geometry);
#if !defined(__EMSCRIPTEN__)
        require(plan.fits, "Matrix IC-7100 excluded a compatible long rolling plan: " + plan.limit);
#endif
        require(plan.profile.position_pool == PositionPool::hf_full_rolling &&
                plan.profile.position_count() == positions && plan.profile.copies == 1 &&
                plan.profile.utc_opening_period() == 2048ms && plan.profile.utc_key_slot() == 2048ms &&
                plan.carrier_error_hz > 30. && !plan.profile.wide_if_capture &&
                plan.minimum_capture_audio_hz >= wide_offset_audio_low_hz &&
                plan.maximum_capture_audio_hz <= wide_offset_audio_high_hz && plan.simulation_channel == Channel::diffuse,
                "Matrix IC-7100 long rolling plan lost tone positions, blind timing or diffuse capture");
    }
    link.spread = "aurora-worst";
    link.path_loss_db = 172.;
    for (double shift : {30.98e6, 31.e6, 31.05e6}) {
        link.shift_hz = shift;
        const auto plan = plan_link(link, geometry);
        require(plan.fits && plan.profile.position_pool == PositionPool::hf_full_rolling &&
                plan.profile.position_count() == 16 && !plan.profile.wide_if_capture,
                "Matrix narrowed or rejected the full pool near the ordinary carrier cutover");
    }
    link.shift_hz = 30.e6;
    link.spread = "hf-midlatitude-moderate";
    link.path_loss_db = 184.2;
    const auto typical = plan_link(link, geometry);
#if !defined(__EMSCRIPTEN__)
    require(typical.fits && typical.profile.waveform == Waveform::standard && !typical.profile.wide_offset_pool(),
            "Matrix replaced an established IC-7100 standard rolling plan");
#endif
    link.baseband_oscillator = "gpsdo-xo";
    link.shift_oscillator = "baseband-clock";
    link.experimental_daily_carrier = false;
    link.oscillator_environment = OscillatorEnvironment::verified_lock;
    link.spread = "aurora-worst";
    for (double loss : {158.9, 159., 159.9, 160., 160.1}) {
        link.path_loss_db = loss;
        const auto plan = plan_link(link, geometry);
        const auto held = plan_link(link, geometry, Waveform::wide_125);
        require(held.fits && held.profile.long_tone_energy() && held.simulation_channel == Channel::diffuse &&
                plan.fits && plan.profile.coded_mfsk && plan.profile.position_count() == 16 &&
                plan.profile.fsk_rate_hz() == 6.25 && plan.search.spread && !plan.search.mfsk_coherent_symbol &&
                plan.margin_db >= link.reserve_db,
                "Matrix lost the held diffuse control or the stronger Auto MFSK link");
    }
}

void wide_offset_link_planning() {
    using namespace datapump::matrix;
    const Profile geometry{.address_mode = AddressMode::utc};
    LinkInputs link{.path_loss_db = 154., .shift_hz = 30.e6,
        .baseband_oscillator = "crystal", .shift_oscillator = "cb-ssb", .experimental_daily_carrier = true};
    const auto verify = [&](const datapump::tuning::SpreadPreset& preset) {
        link.spread = preset.id;
        const auto plan = plan_link(link, geometry);
        const auto& profile = plan.profile;
        const auto label = std::string(preset.name);
        require(plan.fits && profile.wide_offset_pool() && profile.iq_rate() == 8000 &&
                profile.nominal_shift_hz == wide_offset_nominal_shift_hz &&
                spread_compatible(profile, preset.id) && plan.search.carrier_radius_hz >= 1200.f,
                label + " Matrix did not find a feasible protected 30 MHz Mediocre offset plan: " + plan.limit);
        const auto center = grid_center_hz + profile.nominal_shift_hz;
        const auto guard = double(plan.search.carrier_radius_hz) + plan.search.wide_offset_guard_hz;
        const auto lower = center + profile.position_hz(profile.position_begin()) - guard;
        const auto upper = center + profile.position_hz(profile.position_begin() + profile.position_extent() - 1) +
            guard;
        require(lower >= wide_offset_audio_low_hz && upper <= wide_offset_audio_high_hz &&
                plan.minimum_capture_audio_hz == lower && plan.maximum_capture_audio_hz == upper,
                label + " Matrix searched carrier offsets outside the protected audio band");
        require(plan.declared_oscillators.rf_bound_ppm == 40. &&
                plan.declared_oscillators.clock_bound_ppm == 100. &&
                !plan.declared_oscillators.shared_reference &&
                plan.doppler_hz == preset.doppler_hz && plan.delay_ms == preset.delay_ms &&
                plan.simulation_channel == (preset.doppler_hz || preset.delay_ms ? Channel::diffuse : Channel::flat),
                label + " Matrix altered an oscillator or diffuse channel declaration");
        const auto manual = plan_search_for_profile(link, profile);
        require(manual.carrier_radius_hz == plan.search.carrier_radius_hz &&
                manual.wide_offset_guard_hz == plan.search.wide_offset_guard_hz,
                label + " Matrix explicit geometry dropped the automatic wide-offset search");
    };
    for (const auto& preset : datapump::tuning::spread_presets()) verify(preset);
    verify(datapump::tuning::fast_hf_common_spread);
    verify(datapump::tuning::fast_acoustic_worst_spread);

    link.spread = "hf-midlatitude-moderate";
    link.path_loss_db = 165.5;
    const auto deeper = plan_link(link, geometry);
    require(deeper.fits && deeper.profile.cells_per_tone == 1600 && deeper.search.spread &&
            deeper.search.spread_bins >= 2 &&
            plan_search_for_profile(link, deeper.profile).spread_bins == deeper.search.spread_bins,
            "Matrix did not provision the same wider weighting for the deeper wide-offset link");
    link.path_loss_db = 164.;
    const auto easier = plan_link(link, geometry);
    require(easier.fits && easier.profile.cells_per_tone < deeper.profile.cells_per_tone &&
            easier.estimated_receiver_work < deeper.estimated_receiver_work,
            "Matrix used the deeper wide-offset search when the earlier tier already fit");

    link.path_loss_db = 168.3;
    const auto curved = plan_link(link, geometry);
    const auto& curved_profile = curved.profile;
    const auto manual_curved = plan_search_for_profile(link, curved_profile);
    require(curved.fits && curved_profile.cells_per_tone == 6400 && curved.search.wide_offset_flat_spread &&
            manual_curved.wide_offset_flat_spread && manual_curved.spread_bins == curved.search.spread_bins &&
            manual_curved.wide_offset_guard_hz == curved.search.wide_offset_guard_hz &&
            curved.search.carrier_radius_hz >= 1200.f && curved.search.clock_tolerance_ppm == 100.f &&
            curved_profile.utc_opening_period() == std::chrono::milliseconds(2048) &&
            curved_profile.utc_key_slot() == curved_profile.utc_opening_period() &&
            curved_profile.acquisition_step_samples() > deeper.profile.acquisition_step_samples(),
            "Matrix did not extend blind wide-offset reception without changing the public UTC cadence");
    auto narrow_guard = curved.search;
    narrow_guard.wide_offset_guard_hz = 50.f;
    bool rejected_guard = false;
    try {
        Receiver receiver(curved_profile, datapump::Crypto::amateur(), narrow_guard);
    } catch (const datapump::Error& error) {
        rejected_guard = std::string_view(error.what()).find("capture guard") != std::string_view::npos;
    }
    require(rejected_guard, "Matrix accepted a flat search outside the declared capture guard");

    link.path_loss_db = 168.7;
    const auto deepest = plan_link(link, geometry);
    require(deepest.fits && deepest.profile.cells_per_tone == 7936 &&
            deepest.profile.utc_key_slot() == curved_profile.utc_key_slot() &&
            deepest.estimated_receiver_work > curved.estimated_receiver_work,
            "Matrix lost the highest bounded wide-offset tier or changed its UTC grid");

    link.path_loss_db = 169.4;
    const auto adaptive = plan_link(link, geometry);
    const auto& apertures = adaptive.search.wide_offset_section_bins;
    require(adaptive.fits && adaptive.profile.cells_per_tone <= wide_offset_quadratic_max_hold &&
            !apertures.empty() && std::ranges::adjacent_find(apertures, std::not_equal_to<>{}) != apertures.end() &&
            plan_search_for_profile(link, adaptive.profile).wide_offset_section_bins == apertures,
            "Matrix did not provision the same section-dependent aperture for the extended quadratic plan");

    link.path_loss_db = 170.;
    const auto daily = plan_link(link, geometry);
    const auto motion = detail::wide_offset_trajectory(daily.profile, daily.search);
    require(daily.fits && daily.profile.cells_per_tone > wide_offset_quadratic_max_hold &&
            motion && motion->harmonic && daily.profile.utc_key_slot() == curved_profile.utc_key_slot() &&
            daily.search.wide_offset_section_bins.size() == daily.profile.tone_count() * motion->sections_per_tone &&
            daily.declared_oscillators.rf_bound_ppm == 40. && daily.search.clock_tolerance_ppm == 100.f &&
            daily.minimum_capture_audio_hz >= wide_offset_audio_low_hz &&
            daily.maximum_capture_audio_hz <= wide_offset_audio_high_hz && daily.simulation_channel == Channel::diffuse,
            "Matrix did not provision a blind daily-motion link with the declared clock and diffuse channel");
    const auto work = detail::wide_offset_harmonic_work(daily.profile, daily.search, *motion);
    const auto bank = detail::wide_offset_carrier_trajectories(daily.profile, daily.search);
    std::size_t counted_centers = 0;
    for (const auto& path : bank.paths) counted_centers += path.last_shift - path.first_shift + 1;
    require(work.paths == bank.paths.size() && work.rows == bank.rows() && work.centers == counted_centers,
            "Matrix planning and the receiver disagree on harmonic carrier work");
    auto bad_sections = daily.search;
    bad_sections.wide_offset_section_bins.pop_back();
    bool rejected_sections = false;
    try {
        Receiver receiver(daily.profile, datapump::Crypto::amateur(), bad_sections);
    } catch (const datapump::Error& error) {
        rejected_sections = std::string_view(error.what()).find("aperture count") != std::string_view::npos;
    }
    require(rejected_sections, "Matrix accepted mismatched adaptive apertures and carrier sections");

    if constexpr (sizeof(std::size_t) > sizeof(std::uint32_t)) {
        link.path_loss_db = 175.1;
        const auto native = plan_link(link, geometry);
        require(native.fits && native.profile.cells_per_tone == 204800 && native.profile.daily_carrier_model() &&
                native.profile.audio_samples(native.profile.block_samples()) > std::numeric_limits<std::uint32_t>::max(),
                "Matrix lost the native multiday plan or narrowed its PCM frame count");
        link.path_loss_db = 176.2;
        const auto longest = plan_link(link, geometry);
        require(longest.fits && longest.profile.cells_per_tone == 409600 && longest.profile.daily_carrier_model() &&
                longest.profile.block_samples() > std::numeric_limits<std::uint32_t>::max() &&
                longest.profile.utc_key_slot() == curved_profile.utc_key_slot(),
                "Matrix lost the longest native wide-offset plan or narrowed its IQ coordinates");
    }

    link.spread = "aurora-worst";
    link.path_loss_db = 166.4;
    const auto curved_aurora = plan_link(link, geometry);
    require(curved_aurora.fits && curved_aurora.profile.copies == 2 &&
            curved_aurora.profile.cells_per_tone == 2304 && curved_aurora.search.wide_offset_flat_spread &&
            curved_aurora.simulation_channel == Channel::diffuse && curved_aurora.doppler_hz == 55.,
            "Matrix did not extend the independently keyed Aurora visits under the full diffuse model");

    Profile unsupported{.copies = 1, .cells_per_tone = 1, .nominal_shift_hz = wide_offset_nominal_shift_hz,
        .position_pool = PositionPool::hf_wide_offset, .waveform = Waveform::mid_15};
    require_rejected([&] { unsupported.validate(); }, "Matrix admitted a wide-offset profile without rolling support");
    unsupported.waveform = Waveform::wide_125;
    unsupported.cells_per_tone = wide_offset_long_tone_holds.front();
    require_rejected([&] { unsupported.validate(); }, "Matrix admitted an unqualified one-visit four-tone code");
}

void aurora_two_visit_daily_link_planning() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    if constexpr (sizeof(std::size_t) <= sizeof(std::uint32_t)) {
        const Profile too_long{.copies = 2, .cells_per_tone = wide_offset_longer_two_visit_hold,
            .position_pool = PositionPool::hf_wide_offset, .waveform = Waveform::wide_125};
        require_rejected([&] { too_long.validate(); }, "Matrix admitted a native-only two-visit hold on a 32-bit target");
        return;
    }

    struct Case {
        std::string_view rf_oscillator;
        double incumbent_loss_db, ceiling_loss_db;
        double rf_bound_ppm;
        bool wide_if_capture;
        double work_limit;
    };
    constexpr std::array cases{Case{"cb-ssb", 170.4, 172.5, 40., false, 32.},
        Case{"crystal", 170.8, 172.8, 100., true, 450.}};
    const Profile geometry{.address_mode = AddressMode::utc};
    const auto key = datapump::Crypto::amateur();
    for (const auto& fixture : cases) {
        const LinkInputs link{.path_loss_db = fixture.incumbent_loss_db, .shift_hz = 30.e6, .baseband_oscillator = "crystal",
            .shift_oscillator = fixture.rf_oscillator, .spread = "aurora-worst", .experimental_daily_carrier = true};
        const auto plan = plan_link(link, geometry);
        const auto& profile = plan.profile;
        require(plan.fits && profile.wide_offset_pool() && profile.wide_if_capture == fixture.wide_if_capture &&
                profile.waveform == Waveform::wide_125 && profile.position_count() == 4 && profile.copies == 2 &&
                profile.cells_per_tone == wide_offset_extended_two_visit_hold && profile.daily_carrier_model() &&
                plan.search.carrier_radius_hz >= fixture.rf_bound_ppm * 1.e-6 * link.shift_hz &&
                plan.search.clock_tolerance_ppm == 100.f && !plan.search.configured_start &&
                plan.minimum_capture_audio_hz >= profile.capture_audio_low_hz() &&
                plan.maximum_capture_audio_hz <= profile.capture_audio_high_hz(),
                "Matrix excluded the longer guarded two-visit Aurora Worst geometry");

        const auto motion = detail::wide_offset_trajectory(profile, plan.search);
        const auto manual = plan_search_for_profile(link, profile);
        require(motion && motion->harmonic && plan.search.wide_offset_flat_spread &&
                plan.search.wide_offset_section_bins.size() == profile.tone_count() * motion->sections_per_tone &&
                plan.search.wide_offset_section_bins == manual.wide_offset_section_bins,
                "Matrix did not use the same bounded adaptive apertures for the two-visit daily plan");

        Simulation channel;
        apply_declared_simulation(channel, plan);
        require(channel.channel == Channel::diffuse && channel.spread_hz == 55. && channel.delay_ms == 11. &&
                channel.oscillators && channel.oscillators->clock_bound_ppm == 100. &&
                channel.oscillators->rf_bound_ppm == fixture.rf_bound_ppm &&
                channel.oscillators->shift_hz == link.shift_hz && channel.oscillators->wander &&
                !channel.oscillators->shared_reference,
                "Matrix altered the Aurora Worst diffuse or oscillator declarations");

        const auto opening = utc_data_start_at_or_after(UtcTime{1'800'000'000s}, profile.utc_opening_period());
        const auto address = utc_transmit_word_address(profile, opening, 0);
        const auto word_slots = static_cast<std::uint64_t>(profile.utc_slot() / 2048ms);
        require(profile.utc_opening_period() == 2048ms && profile.utc_key_slot() == 2048ms &&
                utc_transmit_word_address(profile, opening, 1) == address + word_slots,
                "Matrix changed the public UTC calendar for the longer Aurora word");

        const auto schedule = make_schedule(profile, key, address);
        const auto label = [&](std::size_t position) {
            return (position - profile.position_begin()) / profile.position_stride();
        };
        for (std::size_t slot = 0; slot < symbols; ++slot) {
            // Each joint pair of independently keyed labels occurs equally
            // often over the full payload alphabet.
            std::array<unsigned, 16> pairs{};
            for (std::size_t word = 0; word < words; ++word) {
                const auto first = label(schedule.tones[slot].position[word]);
                const auto second = label(schedule.tones[symbols + slot].position[word]);
                ++pairs.at(4 * first + second);
            }
            require(std::ranges::all_of(pairs, [](unsigned count) { return count == words / 16; }),
                    "Matrix lost independence between the two Aurora labels");
        }

        auto weaker = link;
        for (const auto& [loss, cells] : {std::pair{171.9, 102400u},
                                         std::pair{fixture.ceiling_loss_db, wide_offset_longer_two_visit_hold}}) {
            weaker.path_loss_db = loss;
            const auto deeper = plan_link(weaker, geometry);
            const auto& held = deeper.profile;
            require(deeper.fits && held.cells_per_tone == cells && held.waveform == profile.waveform &&
                    held.position_count() == 4 && held.copies == 2 && held.bounded_carrier_scoring() &&
                    held.wide_if_capture == fixture.wide_if_capture && held.utc_opening_period() == 2048ms &&
                    held.utc_key_slot() == 2048ms && deeper.search.carrier_radius_hz == plan.search.carrier_radius_hz &&
                    deeper.search.clock_tolerance_ppm == 100.f && deeper.doppler_hz == 55. && deeper.delay_ms == 11. &&
                    deeper.minimum_capture_audio_hz >= held.capture_audio_low_hz() &&
                    deeper.maximum_capture_audio_hz <= held.capture_audio_high_hz(),
                    "Matrix did not preserve the declared capture and timing in the deeper two-visit Aurora plan");
            require(deeper.estimated_carrier_paths == plan.estimated_carrier_paths &&
                    deeper.estimated_carrier_centers == plan.estimated_carrier_centers &&
                    deeper.estimated_receiver_work <= fixture.work_limit &&
                    deeper.estimated_carrier_projection_rows <= 4096 &&
                    deeper.search.wide_offset_section_bins.size() == deeper.estimated_carrier_projection_rows &&
                    deeper.search.energy_cutoff_for(held, true) == plan.search.energy_cutoff_for(profile, true) &&
                    plan_search_for_profile(weaker, held).wide_offset_section_bins == deeper.search.wide_offset_section_bins,
                    "Matrix deeper two-visit Aurora exceeded its qualified carrier menu or diverged from manual planning");
            if (cells == wide_offset_longer_two_visit_hold && !fixture.wide_if_capture) {
                auto receiver_search = deeper.search;
                receiver_search.compute = Compute::cpu;
                receiver_search.workers = 1;
                receiver_search.quiet_slots = 2;
                receiver_search.keep_detector = false;
                require(std::uint64_t{held.block_samples()} == (std::uint64_t{1} << 32) &&
                        held.long_checkpoint_factor() == max_long_checkpoint_factor &&
                        receiver_search.tracking_radius_steps(held) == 9,
                        "Matrix narrowed long IQ coordinates or lost the two-quiet timing reserve");
                Receiver receiver(held, key, receiver_search);
                require(receiver.processing().rolling_projection,
                        "Matrix could not allocate the deeper two-visit Aurora rolling workspace");
            }
        }
        weaker.path_loss_db = fixture.ceiling_loss_db + .1;
        const auto beyond = plan_link(weaker, geometry);
        require(!beyond.fits && beyond.margin_shortfall_db > 0.,
                "Matrix accepted a deeper two-visit Aurora plan below the requested reserve");
    }
    require(!valid_wide_offset_long_tone_hold(1, wide_offset_longer_two_visit_hold) &&
            !valid_wide_offset_long_tone_hold(2, legacy_max_long_tone_cells),
            "Matrix enabled unqualified holds outside the two-visit Aurora extension");

    const LinkInputs higher_work{.path_loss_db = 173.6, .shift_hz = 8.e6, .baseband_oscillator = "crystal",
        .shift_oscillator = "cb-ssb", .spread = "aurora-worst", .experimental_daily_carrier = true};
    auto full_pool = geometry;
    full_pool.position_pool = PositionPool::hf_full_rolling;
    const auto full = plan_link(higher_work, full_pool);
    const auto automatic = plan_link(higher_work, geometry);
    require(full.fits && automatic.fits && full.profile.position_count() == 16 &&
            full.estimated_receiver_work > 1. && automatic.estimated_receiver_work < full.estimated_receiver_work &&
            automatic.profile.cells_per_tone == wide_offset_longer_two_visit_hold &&
            automatic.profile.position_count() == 4 && automatic.word_seconds > full.word_seconds,
            "Matrix preferred the full Aurora pool when the shorter plan exceeded the nominal receiver-work reference");
}

void crystal_wide_if_planning() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const Profile geometry{.address_mode = AddressMode::utc};
    LinkInputs link{.path_loss_db = 154., .shift_hz = 30.e6,
        .baseband_oscillator = "crystal", .shift_oscillator = "crystal", .experimental_daily_carrier = true};
    const auto verify = [&](const datapump::tuning::SpreadPreset& preset) {
        link.spread = preset.id;
        const auto plan = plan_link(link, geometry);
        const auto& profile = plan.profile;
        const auto label = std::string(preset.name);
        require(plan.fits && profile.wide_offset_pool() && profile.wide_if_capture && profile.iq_rate() == 8000 &&
                profile.nominal_shift_hz == wide_offset_nominal_shift_hz &&
                profile.receive_audio_center_hz() == wide_if_audio_center_hz &&
                plan.search.carrier_radius_hz >= 3000.f && spread_compatible(profile, preset.id),
                label + " Matrix dropped the crystal uncertainty instead of choosing a wide receive IF: " + plan.limit);
        require(profile.utc_opening_period() == 2048ms && profile.utc_key_slot() == 2048ms,
                label + " Matrix changed the public UTC calendar for the wide receive IF");
        const auto center = profile.receive_audio_center_hz();
        const auto guard = double(plan.search.carrier_radius_hz) + plan.search.wide_offset_guard_hz;
        const auto lower = center + profile.position_hz(profile.position_begin()) - guard;
        const auto upper = center + profile.position_hz(profile.position_begin() + profile.position_extent() - 1) + guard;
        require(lower >= profile.capture_audio_low_hz() && upper <= profile.capture_audio_high_hz() &&
                plan.minimum_capture_audio_hz == lower && plan.maximum_capture_audio_hz == upper,
                label + " Matrix omitted guarded translated tones from the required wide IF span");
        const auto manual = plan_search_for_profile(link, profile);
        require(manual.carrier_radius_hz == plan.search.carrier_radius_hz &&
                manual.wide_offset_guard_hz == plan.search.wide_offset_guard_hz &&
                manual.clock_tolerance_ppm == 100.f && !manual.configured_start,
                label + " Matrix explicit receive geometry dropped the blind crystal search");

        Simulation channel;
        apply_declared_simulation(channel, plan);
        require(channel.oscillators && channel.oscillators->rf_bound_ppm == 100. &&
                channel.oscillators->clock_bound_ppm == 100. && channel.oscillators->shift_hz == 30.e6 &&
                channel.oscillators->wander && !channel.oscillators->shared_reference &&
                channel.delay_ms == preset.delay_ms && channel.spread_hz == preset.doppler_hz &&
                channel.channel == (preset.doppler_hz || preset.delay_ms ? Channel::diffuse : Channel::flat),
                label + " Matrix changed the declared oscillator or Gaussian diffuse channel in simulation");
    };
    for (const auto& preset : datapump::tuning::spread_presets()) verify(preset);
    verify(datapump::tuning::fast_hf_common_spread);
    verify(datapump::tuning::fast_acoustic_worst_spread);

    link.spread = "hf-midlatitude-moderate";
    const auto crystal_plan = plan_link(link, geometry);
    auto narrow = crystal_plan.profile;
    narrow.wide_if_capture = false;
    const auto key = datapump::Crypto::amateur();
    const auto wide_menu = make_schedule(crystal_plan.profile, key, 876543);
    const auto narrow_menu = make_schedule(narrow, key, 876543);
    const AudioWaveform wide_audio(crystal_plan.profile, wide_menu, 341);
    const AudioWaveform narrow_audio(narrow, narrow_menu, 341);
    require(wide_menu.word_mask == narrow_menu.word_mask && wide_audio.size_samples() == narrow_audio.size_samples() &&
            std::ranges::equal(wide_menu.tones, narrow_menu.tones, [](const Tone& a, const Tone& b) {
                return a.phase_quarters == b.phase_quarters && a.symbol == b.symbol && a.position == b.position;
            }), "Matrix receive-only IF changed the keyed transmitted schedule");
    std::array<float, 257> wide_output{}, narrow_output{};
    require(wide_audio.render(wide_output, 1234567) == wide_output.size() &&
            narrow_audio.render(narrow_output, 1234567) == narrow_output.size() && wide_output == narrow_output,
            "Matrix receive-only IF moved the real audio transmit frequency");
    require_rejected([&] { (void)plan_search_for_profile(link, narrow); },
                     "Matrix forced narrow IF accepted the full crystal uncertainty");

    link.shift_hz = 40.e6;
    const auto out_of_band = plan_link(link, geometry);
    require(!out_of_band.fits && out_of_band.limit.find("receive IF") != std::string::npos,
            "Matrix accepted carrier uncertainty outside the qualified wide IF");
}

void crystal_wide_if_diffuse_reception() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    struct Case {
        std::string_view spread;
        std::uint64_t seed;
        int sign;
        std::optional<double> strong_signal_en0;
    };
    constexpr std::array cases{Case{"hf-midlatitude-moderate", 12050, 1, 56.},
        Case{"aurora-worst", 15428, -1, std::nullopt}};
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 1> payloads{341};
    LinkInputs link{.path_loss_db = 154., .shift_hz = 30.e6,
        .baseband_oscillator = "crystal", .shift_oscillator = "crystal", .experimental_daily_carrier = true};
    for (const auto& test : cases) {
        link.spread = test.spread;
        const auto plan = plan_link(link, {.address_mode = AddressMode::utc});
        const auto& profile = plan.profile;
        require(plan.fits && profile.wide_if_capture, "Matrix crystal diffuse trial requires a wide IF plan");
        Simulation channel{.block_en0_db = test.strong_signal_en0.value_or(plan.block_en0_db),
            .seed = test.seed, .arrival_seconds = 2.23};
        apply_declared_simulation(channel, plan);
        channel.scheduled_data_utc = UtcTime{1'800'000'000s} + 29ms;
        channel.capture_clock_offset = -test.sign * 5750ms;
        auto search = plan.search;
        search.compute = Compute::cpu;
        search.workers = 4;
        search.quiet_slots = 1;
        search.keep_detector = false;
        search.keep_tone_scope = false;
        search.acquisition_window_samples = 3 * profile.acquisition_step_samples();
        std::vector<Receipt> events;
        bool saw_wide_capture = false;
        std::optional<SimulationOscillatorReport> oscillator;
        const auto processing = simulate(profile, key, search, payloads, channel, [&](SessionUpdate update) {
            if (update.oscillators) oscillator = update.oscillators;
            for (auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                    events.push_back(std::move(receipt));
            }
        }, {}, {}, {}, [&](CaptureRow row) {
            saw_wide_capture |= row.wide_power_db.size() == cell_samples &&
                std::ranges::all_of(row.wide_power_db, [](float db) { return std::isfinite(db); });
        });
        require(saw_wide_capture, "Matrix crystal simulation omitted the wide receive waterfall spectrum");
        require(oscillator && oscillator->observed_samples == processing.received &&
                test.sign * (test.sign > 0 ? oscillator->minimum_rf_hz : oscillator->maximum_rf_hz) > 2800. &&
                test.sign * (test.sign > 0 ? oscillator->minimum_clock_ppm : oscillator->maximum_clock_ppm) > 60.,
                "Matrix wide IF exposure did not exercise the declared signed RF and clock extremes");
        const auto minimum_if_shift = oscillator->minimum_clock_ppm * profile.receive_audio_center_hz() * 1e-6;
        const auto maximum_if_shift = oscillator->maximum_clock_ppm * profile.receive_audio_center_hz() * 1e-6;
        for (const auto difference : {oscillator->minimum_carrier_hz - oscillator->minimum_rf_hz,
                                      oscillator->maximum_carrier_hz - oscillator->maximum_rf_hz}) {
            // Extrema of the combined curves need not occur at the same time
            // as RF extrema. Their difference must fit the IF clock range.
            require(difference >= minimum_if_shift - 1e-9 && difference <= maximum_if_shift + 1e-9,
                    "Matrix applied sample-clock error at the transmit tone instead of the receive IF");
        }
        const auto opening = utc_data_start_at_or_after(*channel.scheduled_data_utc, profile.utc_opening_period());
        // The early HF tracking hypothesis contains the predecessor's strong
        // DATA tail and lies outside the next address's dated onset range.
        const auto quiet_tail_excluded = events.size() == 2 && (!test.strong_signal_en0 ||
            events.back().score_first_sample >= profile.block_samples() - profile.acquisition_step_samples());
        const auto recovered = quiet_tail_excluded && events.front().decision == Decision::data &&
                events.front().payload == payloads.front() && events.front().acquired &&
                events.front().ordinal == utc_transmit_word_address(profile, opening, 0) &&
                events.front().receive_audio_center_hz == wide_if_audio_center_hz &&
                test.sign * events.front().carrier_hz > 2800. &&
                events.back().decision == Decision::complete &&
                events.back().ordinal == utc_transmit_word_address(profile, opening, payloads.size()) &&
                events.back().scored_through > events.front().scored_through + profile.block_samples() / 2 &&
                processing.rolling_projection && !processing.input_gaps;
        if (!recovered) {
            std::string diagnostic = "Matrix " + std::string(test.spread) + " wide IF trial lost blind UTC DATA or "
                "physical quiet (expected address " + std::to_string(utc_transmit_word_address(profile, opening, 0)) +
                ", " + std::to_string(events.size()) + " decisions, " + std::to_string(processing.input_gaps) + " gaps)";
            for (const auto& event : events) {
                diagnostic += " [" + std::to_string(event.ordinal) + ", word " +
                    std::to_string(event.payload.value_or(words)) + ", carrier " + std::to_string(event.carrier_hz) +
                    " Hz, IF " + std::to_string(event.receive_audio_center_hz) + " Hz]";
            }
            throw std::runtime_error(diagnostic);
        }
    }
}

void wide_offset_diffuse_reception() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 1> payloads{341};
    const Profile typical{.copies = 1, .cells_per_tone = 192, .nominal_shift_hz = wide_offset_nominal_shift_hz,
        .position_pool = PositionPool::hf_wide_offset, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15};
    const LinkInputs link{.shift_hz = 30.e6, .baseband_oscillator = "crystal", .shift_oscillator = "cb-ssb",
        .experimental_daily_carrier = true};
    const Profile aurora{.copies = 2, .cells_per_tone = 96, .nominal_shift_hz = wide_offset_nominal_shift_hz,
        .position_pool = PositionPool::hf_wide_offset, .address_mode = AddressMode::utc, .waveform = Waveform::wide_125};
    auto aurora_link = link;
    aurora_link.spread = "aurora-worst";

    Simulation declared{.block_en0_db = 56., .seed = 12050, .arrival_seconds = 2.23};
    apply_declared_simulation(declared, plan_link(link, {.address_mode = AddressMode::utc}));
    declared.scheduled_data_utc = UtcTime{1'800'000'000s} + 29ms;
    declared.capture_clock_offset = -5750ms;
    auto opposite_edge = declared;
    opposite_edge.oscillators.reset();
    opposite_edge.capture_clock_offset = 5750ms;
    opposite_edge.carrier_hz = -1198.;
    opposite_edge.drift_hz_per_second = 0.;
    opposite_edge.clock_ppm = -95.;

    const auto simulate_one = [&](const Profile& profile, const LinkInputs& inputs, const Simulation& channel,
                                  bool modeled_oscillators) {
        auto search = plan_search_for_profile(inputs, profile);
        search.compute = Compute::cpu;
        search.workers = 4;
        search.quiet_slots = 1;
        search.keep_detector = false;
        search.keep_tone_scope = false;
        search.acquisition_window_samples = 3 * profile.acquisition_step_samples();
        require(search.wide_offset_guard_hz > 0 && search.carrier_radius_hz >= 1200.f && !search.configured_start,
                "Matrix long Mediocre profile did not search the complete declared carrier range blindly");
        std::vector<Receipt> events;
        std::optional<SimulationOscillatorReport> oscillators;
        const auto processing = simulate(profile, key, search, payloads, channel, [&](SessionUpdate update) {
            if (update.oscillators) oscillators = update.oscillators;
            for (auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                    events.push_back(std::move(receipt));
            }
        });
        if (modeled_oscillators) {
            require(oscillators && oscillators->observed_samples == processing.received &&
                    oscillators->maximum_rf_hz > 1150. &&
                    oscillators->maximum_rf_hz - oscillators->minimum_rf_hz > 6. &&
                    oscillators->minimum_clock_ppm > 60.,
                    "Matrix positive wide-offset trial did not exercise the declared daily carrier and sample-clock motion");
        }
        const auto opening = utc_data_start_at_or_after(*channel.scheduled_data_utc, profile.utc_opening_period());
        const bool recovered = events.size() == 2 && events.front().decision == Decision::data &&
            events.front().payload == payloads.front() && events.front().acquired &&
            events.front().ordinal == utc_transmit_word_address(profile, opening, 0) &&
            (modeled_oscillators ? events.front().carrier_hz > 1100. : events.front().carrier_hz < -1150.) &&
            events.back().decision == Decision::complete &&
            events.back().ordinal == utc_transmit_word_address(profile, opening, payloads.size()) &&
            events.back().scored_through > events.front().scored_through + profile.block_samples() / 2 &&
            processing.rolling_projection && !processing.input_gaps;
        if (!recovered) {
            // Background noise is fresh even with the same channel seed.
            // Preserve enough information to diagnose this particular draw.
            std::ostringstream report;
            report << (modeled_oscillators ? "Positive" : "Negative") << " Matrix wide-offset "
                   << inputs.spread << " trial failed to recover blind UTC DATA and one scored quiet slot"
                   << " (expected DATA " << payloads.front() << " at "
                   << utc_transmit_word_address(profile, opening, 0) << ", completion at "
                   << utc_transmit_word_address(profile, opening, payloads.size())
                   << ", rolling " << processing.rolling_projection << ", gaps " << processing.input_gaps << ')';
            for (const auto& event : events)
                report << " [" << (event.decision == Decision::data ? "DATA" : "complete")
                       << " ordinal " << event.ordinal << ", payload " << event.payload.value_or(words)
                       << ", acquired " << event.acquired << ", carrier " << event.carrier_hz
                       << " Hz, score " << event.score << '/' << event.cutoff << ", samples "
                       << event.score_first_sample << ".." << event.scored_through << ']';
            throw std::runtime_error(report.str());
        }
    };
    simulate_one(typical, link, declared, true);
    simulate_one(typical, link, opposite_edge, false);

    auto severe = opposite_edge;
    apply_declared_simulation(severe, plan_link(aurora_link, {.address_mode = AddressMode::utc}));
    severe.oscillators.reset();
    severe.drift_hz_per_second = .037;
    require(severe.channel == Channel::diffuse && severe.spread_hz == 55. && severe.delay_ms == 11.,
            "Matrix severe wide-offset test did not retain the Aurora Worst diffuse channel");
    const auto aurora_opening = utc_data_start_at_or_after(*severe.scheduled_data_utc, aurora.utc_opening_period());
    const auto menu = make_utc_opening_schedule(aurora, key, utc_opening_address(aurora_opening, aurora.utc_opening_period()));
    double matches_squared = 0.;
    for (unsigned word = 0; word < words; ++word) {
        const auto matches = std::ranges::count_if(menu.tones, [&](const Tone& tone) {
            return tone.position[word] == tone.position[payloads.front()];
        });
        const auto fluctuation = matches - double(menu.tones.size()) / aurora.position_count();
        matches_squared += fluctuation * fluctuation;
    }
    // Independent two-bit labels give unit-support matches variance 3/16
    // per tone over all 1024 payloads, including the correct word.
    require(matches_squared / words == 3. * menu.tones.size() / 16.,
            "Matrix four-tone visits reused label characters and lost keyed contrast");
    simulate_one(aurora, aurora_link, severe, false);
}

void held_common_doppler_acquisition() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const Profile profile{.copies = 1, .cells_per_tone = 400, .address_mode = AddressMode::utc};
    const LinkInputs inputs{.shift_hz = 30.e6, .baseband_oscillator = "gpsdo-xo",
        .shift_oscillator = "baseband-clock", .oscillator_environment = OscillatorEnvironment::verified_lock};
    auto search = plan_search_for_profile(inputs, profile);
    const auto ordinary_cutoff = search.energy_cutoff_for(profile, true);
    search.long_diffuse_translations = true;
    search.compute = Compute::cpu;
    search.workers = 2;
    search.keep_detector = false;
    search.acquisition_window_samples = 3 * profile.acquisition_step_samples();
    const auto translated_cutoff = search.energy_cutoff_for(profile, true);
    require(std::abs(translated_cutoff - std::sqrt(ordinary_cutoff * ordinary_cutoff + 2.f * std::log(3.f))) < 1.e-5,
        "Matrix carrier translations did not charge their extra blind hypotheses");

    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 1> payloads{173};
    Simulation channel;
    apply_declared_simulation(channel, plan_link(inputs, profile, profile.waveform));
    channel.block_en0_db = 10. * std::log10(double(profile.block_samples()) / profile.iq_rate());
    channel.seed = 69814197;
    channel.arrival_seconds = 2.23;
    for (const auto offset : {-.70, .70}) {
        channel.common_doppler_hz = offset;
        channel.capture_clock_offset = offset < 0. ? 5750ms : -5750ms;
        std::vector<Receipt> receipts;
        const auto stats = simulate(profile, key, search, payloads, channel, [&](SessionUpdate update) {
            std::ranges::move(update.receipts, std::back_inserter(receipts));
        });
        std::vector<std::uint16_t> received;
        unsigned completed = 0;
        double carrier = 0.;
        for (const auto& receipt : receipts) {
            if (receipt.decision == Decision::data && receipt.payload) {
                received.push_back(*receipt.payload);
                carrier = receipt.carrier_hz;
            }
            if (receipt.decision == Decision::complete) ++completed;
        }
        if (received != std::vector{payloads[0]} || completed != 1 || carrier * offset <= 0. || stats.input_gaps)
            throw std::runtime_error("Matrix common-Doppler trial failed at " + std::to_string(offset) +
                " Hz, DATA " + std::to_string(received.size()) + ", closure " + std::to_string(completed) +
                ", reported carrier " + std::to_string(carrier) + ", gaps " + std::to_string(stats.input_gaps));
    }
}

void merged_rolling_power() {
    using namespace datapump::matrix;
    using namespace datapump::matrix::detail;
    constexpr auto stride = LongPower::checkpoint_samples;
    constexpr auto cells = LongPower::cells_per_checkpoint;
    constexpr std::size_t count = 16;
    constexpr std::uint64_t origin = 107;
    std::vector<Sample> samples(stride * count);
    std::mt19937 random(487);
    std::normal_distribution<float> noise;
    for (auto& sample : samples) sample = {noise(random), noise(random)};
    EnergySearch workers(Compute::cpu, 2);
    LongPower reference(samples.size());
    reference.reset(origin);
    reference.push(samples, workers);
    for (const unsigned factor : {2u, 4u, 8u, max_long_checkpoint_factor}) {
        LongPower grouped(samples.size(), false, factor);
        LongPower buffered(samples.size(), true, factor);
        grouped.reset(origin);
        buffered.reset(origin);
        const auto first = std::span(samples).first(factor * stride - 23);
        grouped.push(first, workers);
        std::array<float, projection_bins> want{}, actual{}, contiguous{};
        bool premature = false;
        try { grouped.row(origin, cells * factor, actual); premature = true; }
        catch (const std::out_of_range&) {}
        require(!premature, "Matrix published rolling power before a merged checkpoint finished");
        grouped.push(std::span(samples).subspan(first.size()), workers);
        buffered.push(samples, workers);
        for (const auto start : {0u, factor}) {
            if (start == count) continue;
            const auto sample = origin + std::uint64_t(start) * stride;
            const auto length = (count - start) * cells;
            reference.row(sample, length, want);
            grouped.row(sample, length, actual);
            buffered.row(sample, length, contiguous);
            require(actual == contiguous && std::ranges::equal(actual, want, [](float a, float b) {
                return std::abs(a - b) <= 8.e-6f;
            }), "Matrix merged checkpoints changed rolling power beyond the fixed-point rounding bound");
        }
        buffered.reset(origin);
        const auto signed_increment = [factor](unsigned bin) { return int(bin % (2 * factor + 1)) - int(factor); };
        buffered.push(std::span(samples).first(factor * stride), workers, {}, [&](auto, auto deltas) {
            std::ranges::fill(deltas, 0u);
            for (unsigned bin = 0; bin < projection_bins; ++bin) deltas[bin] = signed_increment(bin);
            return true;
        });
        std::array<float, projection_bins> ties;
        buffered.row(origin, factor * cells, ties);
        for (unsigned bin = 0; bin < ties.size(); ++bin) {
            const auto total = signed_increment(bin);
            const auto half = int(factor / 2);
            const auto rounded = (total + (total < 0 ? -half : half)) / int(factor);
            require(ties[bin] == 1.f + rounded / (4096.f * cells),
                "Matrix merged checkpoint lost exact signed rounding at a half step");
        }
    }
}

void rolling_long_tone_utc_reception() {
    using namespace datapump::matrix;
    using namespace std::chrono;
    const auto key = datapump::Crypto::amateur();
    const Profile profile{.copies = 1, .cells_per_tone = 400, .address_mode = AddressMode::utc};
    const auto block = profile.block_samples();
    const auto step = profile.acquisition_step_samples();
    const auto period = profile.utc_opening_period();
    const auto opening = utc_opening_time(utc_opening_address(UtcTime{seconds{1'800'000'000}}, period), period);
    const auto first = utc_transmit_word_address(profile, opening, 0);
    require(profile.utc_exact_calendar() && period == milliseconds{2048} &&
            profile.utc_slot() == seconds{2048} && profile.address_step() == 1000 &&
            utc_transmit_word_address(profile, opening, 1) == first + 1000 &&
            utc_transmit_word_address(profile, opening, 2) == first + 2000,
            "Matrix extended hold did not use an exact UTC opening and continuation calendar");

    Search search{.carrier_radius_hz = 0.f, .workers = 2, .compute = Compute::cpu,
        .acquisition_window_samples = 4 * step, .clock_tolerance_ppm = 100};
    search.keep_tone_scope = true;
    const auto tail = (search.tracking_radius_steps(profile) + 2) * step;
    Receiver receiver(profile, key, search);
    const Sample interference{.5f, 0.f};
    constexpr std::array<std::uint16_t, 2> words{173, 991};
    constexpr unsigned impulse_slot = 11;
    const auto impulse_offset = profile.tone_offset(impulse_slot) + 3 * profile.tone_samples() / 4 + 123;
    std::vector<Sample> input(block);
    const auto transmit = [&](std::size_t index) {
        modulate_into(profile, make_schedule(profile, key, first + index * profile.address_step()),
                      words[index], input);
        for (auto& sample : input) sample += interference;
    };
    transmit(0);
    input[impulse_offset] *= 16.f;
    receiver.set_capture_utc(opening - hours{1});
    require(receiver.push(std::span(input).first(2 * step + 37)).empty(),
            "Matrix long hold made a receipt from an unscored prefix");
    receiver.discontinuity();
    receiver.set_capture_utc(opening + 1250ms);
    std::vector<Receipt> receipts;
    const auto push = [&](std::span<const Sample> samples) {
        // Exercise ingest boundaries that do not coincide with checkpoints.
        constexpr auto chunk = 12371u;
        while (!samples.empty()) {
            const auto part = samples.first(std::min(samples.size(), std::size_t(chunk)));
            auto fresh = receiver.push(part);
            std::ranges::move(fresh, std::back_inserter(receipts));
            samples = samples.subspan(part.size());
        }
    };
    push(input);
    require(receipts.empty(), "Matrix long hold scored before the acquisition support was observed");
    // A later clock correction must date new input without re-dating the
    // hours-old onset that is still waiting for a complete aperture.
    receiver.set_capture_utc(opening + profile.utc_slot() + 18s);
    transmit(1);
    push(input);
    require(receipts.size() == 1 && receipts[0].decision == Decision::data &&
            receipts[0].payload == words[0] && receipts[0].ordinal == first && receipts[0].acquired,
            "Matrix rolling power missed the first DATA after a discontinuity");
    const auto& data = receipts.front();
    const auto schedule = make_schedule(profile, key, data.ordinal);
    const auto masked = *data.payload ^ schedule.word_mask;
    const auto impulse_sample = 2 * step + 37 + impulse_offset;
    require(data.scope_tones.size() == profile.tone_count(), "Matrix rolling DATA lost its receive scope excerpts");
    for (std::size_t slot = 0; slot < data.scope_tones.size(); ++slot) {
        const auto& tone = data.scope_tones[slot];
        const auto start = data.first_sample + profile.tone_offset(slot);
        require(tone.slot == slot && tone.sampled_excerpt && tone.first_sample >= start &&
                tone.end_sample <= start + profile.tone_samples() && tone.end_sample <= data.scored_through &&
                tone.end_sample - tone.first_sample == profile.spacing_interval_samples() &&
                tone.position == schedule.tones[slot].position[masked] && !tone.phase_alignment_verified &&
                !tone.if_samples.empty() && tone.if_timebase.frequency_hz() == 12.5,
                "Matrix rolling scope lost scored geometry, tuned samples or capture time");
    }
    const auto& impulsive = data.scope_tones[impulse_slot];
    require(std::ranges::any_of(impulsive.impulses, [&](const auto& peak) {
                return peak.crest > 5.f && impulsive.first_sample + peak.sample_offset == impulse_sample;
            }), "Matrix rolling scope lost or moved an impulse from the received samples");
    // Feed a new episode just before the old local nominal quiet end.
    // The full-length geometry can accumulate this scale of timing error
    // across DATA and quiet even with a bounded sample clock.
    const auto early = 6 * period;
    const auto advance = std::size_t(early / nanoseconds(1'000'000'000 / profile.iq_rate()));
    const auto reopening = opening + 3 * profile.utc_slot() - early;
    const auto reopening_address = utc_transmit_word_address(profile, reopening, 0);
    std::ranges::fill(input, interference);
    push(std::span(input).first(block - advance));
    require(receipts.size() == 2 && receipts[1].decision == Decision::data &&
            receipts[1].payload == words[1] && receipts[1].ordinal == first + profile.address_step() &&
            !receipts[1].acquired,
            "Matrix rolling power missed the continuation or counted an incomplete quiet slot");
    receiver.set_capture_utc(reopening + 5750ms);
    constexpr std::uint16_t new_word = 361;
    modulate_into(profile, make_schedule(profile, key, reopening_address), new_word, input);
    for (auto& sample : input) sample += interference;
    push(std::span(input).first(tail + advance));
    require(receipts.size() == 3 && receipts[2].decision == Decision::complete &&
            receipts[2].ordinal == first + 2 * profile.address_step() &&
            receipts[2].scored_through >= 3 * block + 2 * step + 37 && receipts[2].scope_tones.empty(),
            "Matrix rolling power did not treat the persistent narrowband blocker as physical DATA absence");
    push(std::span(input).subspan(tail + advance));
    std::ranges::fill(input, interference);
    push(std::span(input).first(tail));
    require(receipts.size() == 4 && receipts[3].decision == Decision::data &&
            receipts[3].ordinal == reopening_address && receipts[3].payload == new_word && receipts[3].acquired,
            "Matrix rolling power skipped the new UTC opening before the previous nominal quiet end");
    const auto report = receiver.processing();
    require(report.input_gaps == 1 && report.projection_route == "CPU rolling power" &&
            report.gpu_assignments() == 0,
            "Matrix rolling power did not report its discontinuity and actual processing route");

    auto fixed_profile = profile;
    fixed_profile.address_mode = AddressMode::ordinal;
    const Search fixed{.ordinal_count = 1, .carrier_radius_hz = 0.f, .workers = 2,
        .compute = Compute::cpu, .keep_detector = false, .configured_start = true};
    std::ranges::fill(input, Sample{});
    Receiver configured(fixed_profile, key, fixed);
    constexpr std::size_t uneven_push = 120000;
    require(configured.push(std::span(input).first(uneven_push)).empty(),
            "Matrix configured long hold scored an incomplete aperture");
    const auto silence = configured.push(input);
    require(configured.processing().scored_through == block && silence.size() == 1 &&
            silence.front().decision == Decision::quiet,
            "Matrix configured long hold lost its oldest power history during a large push");
}

// Launched in a fresh process with no visible device. A machine that really
// has GPUs must exercise exactly the same fallback contract as a CPU host.
void no_accelerator_reception() {
    using namespace datapump::matrix;
    const Profile profile{.copies = 1};
    const auto key = datapump::Crypto::amateur();
    Search search{.ordinal_count = 1, .carrier_radius_hz = 9.375f, .workers = 2,
        .compute = Compute::gpu, .keep_detector = false, .configured_start = true};
    bool unavailable = false;
    try {
        Receiver required(profile, key, search);
    } catch (const datapump::Error& error) {
        unavailable = std::string_view(error.what()).find("GPU scoring was required but is unavailable")
            != std::string_view::npos;
    }
    require(unavailable, "GPU-only reception did not explicitly reject an unavailable accelerator");

    search.compute = Compute::automatic;
    Receiver receiver(profile, key, search);
    constexpr std::uint16_t payload = 173;
    std::vector<Sample> input(profile.block_samples());
    modulate_into(profile, make_schedule(profile, key, search.first_ordinal), payload, input);
    const auto data = receiver.push(input);
    require(data.size() == 1 && data.front().decision == Decision::data && data.front().payload == payload,
            "Automatic reception without an accelerator lost DATA");
    // All-zero IQ can leave the phase branch unscored. Supply a real
    // noise-only observation so the receiver must score physical absence.
    std::mt19937_64 noise(173);
    for (auto& sample : input) sample = .02f * coherent_fixture_noise(noise);
    const auto quiet = receiver.push(input);
    const auto stats = receiver.processing();
    require(quiet.size() == 1 && quiet.front().decision == Decision::complete &&
            quiet.front().scored_through > data.front().scored_through && !stats.input_gaps &&
            stats.cpu.units && !stats.gpu.assignments && !stats.gpu.units && stats.adapters.empty(),
            "CPU fallback lost physical closure or incorrectly reported GPU work");
}

void rolling_live_projection(bool require_device = false) {
    using namespace datapump::matrix;
    using detail::LongPower;
    const Profile profile{.copies = 1, .cells_per_tone = 1600};
    const auto key = datapump::Crypto::amateur();
    Search search{.ordinal_count = 1, .carrier_radius_hz = 9.375f, .workers = 2,
        .compute = Compute::automatic, .keep_detector = false, .configured_start = true};
    constexpr auto cells = LongPower::cells_per_checkpoint;
    std::vector<Sample> fragment(LongPower::checkpoint_samples / 2);
    std::mt19937 rng(69109);
    std::normal_distribution<float> noise;
    for (auto& sample : fragment) sample = {noise(rng), noise(rng)};
    const auto split = [&](Receiver& rx, bool staged) {
        require(rx.push(fragment).empty() &&
                rx.processing().rolling_pending_samples == (staged ? fragment.size() : 0) &&
                rx.processing().projection.units == (staged ? 0 : cells / 2),
                "Rolling projection mishandled the partial live checkpoint");
        require(rx.push(fragment).empty() && !rx.processing().rolling_pending_samples &&
                rx.processing().projection.units == cells,
                "Rolling projection did not commit exactly one complete live checkpoint");
    };
    search.projection_compute = StageCompute::cpu;
    const auto cpu_bytes = estimate_workspace_bytes(profile, search, {});
    Receiver host(profile, key, search);
    split(host, false);

    // A forced stage checks the build capability at construction. It must
    // not need an adapter before a complete checkpoint is available.
    search.projection_compute = StageCompute::accelerator;
    std::optional<Receiver> forced;
    try {
        forced.emplace(profile, key, search);
    } catch (const datapump::Error& error) {
        if (require_device || std::string_view(error.what()).find("CPU-only build") == std::string_view::npos)
            throw;
    }
    search.projection_compute = StageCompute::automatic;
    Receiver automatic(profile, key, search);
    split(automatic, forced.has_value());
    require(estimate_workspace_bytes(profile, search, {}) ==
                cpu_bytes + (forced ? LongPower::staging_bytes : 0),
            "Live rolling admission missed the retained capture staging buffer");
    require(automatic.push(fragment).empty(), "Incomplete rolling input supplied a decision");
    automatic.discontinuity();
    require(!automatic.processing().rolling_pending_samples, "Input gap preserved a partial checkpoint");
    if (!require_device) return;

    split(*forced, true);
    require(forced->processing().projection_vulkan.units == cells &&
            !forced->processing().host_projection_assignments,
            "Explicit Vulkan stage with Auto scoring did not project the assembled checkpoint");
    // Auto measures the CPU first. Feed many small pushes until the cost
    // comparison has actually sampled a compatible physical adapter.
    for (unsigned i = 0; i < 1024 && !automatic.processing().gpu_assignments(); ++i) {
        require(automatic.push(fragment).empty() && automatic.push(fragment).empty(),
                "A short live probe reached a complete word unexpectedly");
    }
    const auto stats = automatic.processing();
    require(stats.host_projection_assignments && !stats.rolling_pending_samples &&
            (stats.projection_vulkan.units || stats.projection_matrix_dft.units),
            "Automatic live rolling projection never sampled the GPU");
    std::cout << "Rolling live projection device " << stats.projection_device
              << ", Auto GPU cells " << stats.projection_vulkan.units + stats.projection_matrix_dft.units
              << ", all projected cells " << stats.projection.units << '\n';
}

void rolling_stationary_gpu_reception() {
    using namespace datapump::matrix;
    const Profile profile{.copies = 1, .cells_per_tone = 400};
    const auto key = datapump::Crypto::amateur();
    Search search{.ordinal_count = 1, .carrier_radius_hz = 9.375f, .workers = 2,
        .compute = Compute::gpu, .keep_detector = false, .configured_start = true};
    std::optional<Receiver> device;
    try {
        device.emplace(profile, key, search);
    } catch (const datapump::Error& error) {
        require(std::string_view(error.what()).find("GPU scoring was required but is unavailable") != std::string_view::npos,
                "Matrix long hold rejected GPU scoring for a reason other than device unavailability");
        return;
    }
    search.compute = Compute::cpu;
    Receiver host(profile, key, search);
    constexpr std::uint16_t payload = 173;
    std::vector<Sample> input(profile.block_samples());
    modulate_into(profile, make_schedule(profile, key, search.first_ordinal), payload, input);
    const auto host_data = host.push(input);
    const auto device_data = device->push(input);
    require(host_data.size() == 1 && device_data.size() == 1 &&
            host_data[0].decision == Decision::data && device_data[0].decision == Decision::data &&
            host_data[0].payload == payload && device_data[0].payload == payload &&
            host_data[0].score == device_data[0].score &&
            host_data[0].scored_through == device_data[0].scored_through,
            "Matrix Vulkan stationary long hold changed DATA or its scored support");
    std::ranges::fill(input, Sample{});
    const auto host_quiet = host.push(input);
    const auto gpu_cells = [](const Processing& stats) {
        return stats.projection_vulkan.units + stats.projection_matrix_dft.units;
    };
    const auto checkpoint = profile.acquisition_step_samples();
    const auto half_checkpoint = checkpoint / 2;
    const auto before_quiet = gpu_cells(device->processing());
    const auto quiet = std::span<const Sample>(input);
    require(device->push(quiet.first(half_checkpoint)).empty() &&
                device->processing().rolling_pending_samples == half_checkpoint &&
                gpu_cells(device->processing()) == before_quiet,
            "Matrix GPU only published an incomplete quiet checkpoint");
    require(device->push(quiet.subspan(half_checkpoint, half_checkpoint)).empty() &&
                device->processing().rolling_pending_samples == 0 &&
                gpu_cells(device->processing()) == before_quiet + checkpoint / cell_samples,
            "Matrix GPU only failed to project a completed checkpoint split across capture pushes");
    const auto device_quiet = device->push(quiet.subspan(checkpoint));
    const auto stats = device->processing();
    require(host_quiet.size() == 1 && device_quiet.size() == 1 &&
            host_quiet[0].decision == Decision::complete && device_quiet[0].decision == Decision::complete &&
            host_quiet[0].scored_through == device_quiet[0].scored_through && stats.gpu.units > 0 &&
            stats.coherent.units == 0 && stats.compute == Compute::gpu && stats.rolling_projection &&
            gpu_cells(stats) - before_quiet == input.size() / cell_samples,
            "Matrix Vulkan stationary long hold changed quiet closure or misreported its backend");
}

void rolling_interleaved_tone_reception() {
    using namespace datapump::matrix;
    const Profile profile{.copies = 4, .cells_per_tone = 400};
    const double seconds = double(profile.block_samples()) / profile.iq_rate();
    const auto key = datapump::Crypto::amateur();
    Search search{.ordinal_count = 1, .carrier_radius_hz = 12.5f, .workers = 2,
        .compute = Compute::cpu, .acquisition_window_samples = 0, .long_carrier_wander_hz = 12.5f};
    search.keep_tone_scope = true;
    const auto reference = detail::carrier_trajectories(Profile{.copies = 1, .cells_per_tone = 1600}, search);
    for (const auto copies : {2u, 4u}) {
        const auto bank = detail::carrier_trajectories(Profile{.copies = copies, .cells_per_tone = 1600 / copies}, search);
        require(bank.sections_per_tone == reference.sections_per_tone / copies &&
                !bank.paths.empty() && bank.paths.size() == reference.paths.size(),
                "Matrix interleaving changed the number of public carrier paths");
        for (std::size_t i = 0; i < bank.paths.size(); ++i) {
            const auto& path = bank.paths[i];
            const auto& original = reference.paths[i];
            require(path.offsets == original.offsets && path.first_shift == original.first_shift &&
                    path.last_shift == original.last_shift,
                    "Matrix interleaving changed the timing or coverage of a public carrier path");
        }
    }

    // The wanted ramp traverses eight receiver bins. Exercise the reshaped
    // trajectory scorer and its detector rows as well as the quiet decision.
    const Simulation settings{.channel = Channel::flat, .block_en0_db = 10 * std::log10(seconds) - 1.,
        .carrier_hz = -12.5, .drift_hz_per_second = 25. / seconds, .clock_ppm = 0.,
        .arrival_seconds = 0., .delay_ms = 0., .spread_hz = 0.};
    constexpr std::array<std::uint16_t, 1> payloads{173};
    std::vector<Receipt> receipts;
    const auto processing = simulate(profile, key, search, payloads, settings, [&](SessionUpdate update) {
        std::ranges::move(update.receipts, std::back_inserter(receipts));
    });
    require(receipts.size() == 2 && receipts[0].decision == Decision::data &&
            receipts[0].payload == payloads.front() && receipts[0].drift_hz_per_second > 0 &&
            receipts[0].detector.size() == profile.tone_count() &&
            receipts[1].decision == Decision::complete && receipts[1].scored_through >= 2 * profile.block_samples(),
            "Matrix interleaved rolling receiver missed its moving DATA, detector rows or physical quiet");
    // The narrow power plane and the scored evidence must use the same
    // trajectory. The spread aperture averages the adjacent narrow bins.
    const auto& data = receipts.front();
    require(data.scope_tones.size() == profile.tone_count() && receipts[1].scope_tones.empty() &&
            data.scope_tones.back().excerpt_carrier_hz > data.scope_tones.front().excerpt_carrier_hz,
            "Matrix rolling scope did not use the accepted carrier trajectory for each excerpt");
    constexpr float power_cap = 8.f;
    for (const auto& row : data.detector) {
        std::array<float, grid_positions> power;
        std::ranges::transform(row.power_db, power.begin(), [](float db) { return std::pow(10.f, db / 10.f); });
        for (std::size_t position = 1; position + 1 < power.size(); ++position) {
            const auto expected = data.spread ? .5f * power[position] +
                .25f * (power[position - 1] + power[position + 1]) : power[position];
            require(std::abs(expected - power_cap * row.evidence[position]) < 1.e-5f,
                    "Matrix rolling detector power and evidence used different carrier trajectories");
        }
    }
    require(processing.long_wander.units > 0 && processing.input_gaps == 0 && processing.gpu_assignments() == 0,
            "Matrix interleaved trajectory fixture did not execute its complete CPU search");
}

void affine_projection_reuse() {
    using namespace datapump::matrix;
    Profile profile;
    profile.copies = 1;
    Search search;
    search.compute = Compute::cpu;
    search.workers = 2;
    search.ordinal_count = 1;
    search.carrier_radius_hz = 0;
    search.keep_detector = false;
    search.spread = false;
    search.clock_trial_ppm = 50.f;
    search.drift_trial_hz_per_second = .075f;
    search.acquisition_window_samples = 160;
    Receiver receiver(profile, datapump::Crypto::amateur(), search);
    const std::vector<Sample> quiet(profile.block_samples() + 1024);
    const auto check_capture = [&](unsigned captures) {
        require(receiver.push(quiet).empty(), "Matrix affine quiet acquired a phantom DATA word");
        const auto stats = receiver.processing();
        const auto one_bank_cells = 3 * profile.tone_count();
        require(stats.acquisition_exhausted &&
                stats.projection_clock.units == captures * 2 * one_bank_cells &&
                stats.projection_clock_reused_cells == captures * 4 * one_bank_cells,
                "Matrix resampled a drift trial or retained a clock bank across a gap");
        require(stats.coherent.units == captures * 9 * 3 * words,
                "Matrix clock reuse changed the admitted affine trial bank");
    };
    check_capture(1);
    receiver.discontinuity();
    check_capture(2);
}

void shared_held_cell_projection() {
    using namespace datapump::matrix;
    for (const auto cells : {2u, 4u}) {
        Profile profile;
        profile.copies = 1;
        profile.cells_per_tone = cells;

        Search search;
        search.compute = Compute::cpu;
        search.workers = 2;
        search.ordinal_count = 1;
        search.quiet_slots = 1;
        search.carrier_radius_hz = 0;
        search.keep_detector = false;
        search.spread = false;
        search.acquisition_window_samples = cell_samples * 7;

        Receiver receiver(profile, datapump::Crypto::amateur(), search);
        const std::vector<Sample> quiet(profile.block_samples() + 4096);
        require(receiver.push(quiet).empty(), "Matrix held-cell quiet acquired a phantom DATA word");
        const auto stats = receiver.processing();
        require(stats.projection.units > 0, "Matrix held-cell projection did not process a CPU projection");
        require(stats.projection_shared_cells > 0,
                "Matrix held-cell projection did not reuse identical normalized apertures");
    }
}

void automatic_projection_discovery() {
    using datapump::matrix::detail::Strategy;
    using datapump::matrix::detail::StrategyCosts;
    using datapump::matrix::detail::projection_can_probe;
    require(!projection_can_probe(Strategy::cuda_fft, false, 1024, .01) &&
            !projection_can_probe(Strategy::vulkan, false, 1024, .1),
            "Matrix projection spent device setup on a short CPU workload");
    require(projection_can_probe(Strategy::cuda_fft, false, 1024, .2) &&
            projection_can_probe(Strategy::vulkan, false, 1024, .4) &&
            projection_can_probe(Strategy::cuda_fft, true, 16, 0),
            "Matrix projection let backlog or previous startup costs block a useful device comparison");
    StrategyCosts costs;
    const StrategyCosts::Shape shape{1, 64, 128, 0};
    const auto choose = [&](const StrategyCosts::Shape& current_shape, bool under_pressure) {
        return costs.choose_projection(current_shape, true, false, true, under_pressure);
    };
    require(choose(shape, true).strategy == Strategy::cpu,
            "Matrix projection didn't establish a CPU baseline under backlog");
    costs.record(shape, Strategy::cpu, .05);
    auto selection = choose(shape, true);
    require(selection.strategy == Strategy::vulkan && selection.probe,
            "Matrix projection skipped cold Vulkan discovery under backlog");
    costs.record(shape, Strategy::vulkan, .08);
    selection = choose(shape, true);
    require(selection.strategy == Strategy::cuda_fft && selection.probe,
            "Matrix projection skipped cold CUDA FFT discovery under backlog");
    costs.record(shape, Strategy::cuda_fft, .03);
    for (unsigned batch = 0; batch < 32; ++batch) {
        selection = choose(shape, true);
        require(selection.strategy == Strategy::cuda_fft && !selection.probe,
                "Matrix projection retried a slower known route under backlog");
        costs.record(shape, Strategy::cuda_fft, .03);
    }
    require(choose(shape, false).probe,
            "Matrix projection did not resume repeat probes once the receiver caught up");

    const StrategyCosts::Shape next_shape{1, 64, 256, 0};
    costs.record(next_shape, Strategy::cpu, .1);
    selection = choose(next_shape, true);
    require(selection.strategy == Strategy::vulkan && selection.probe,
            "Matrix projection skipped first discovery for a new shape under backlog");

    StrategyCosts split_costs;
    split_costs.record(shape, Strategy::cpu, .10);
    split_costs.record(shape, Strategy::vulkan, .04);
    selection = split_costs.choose_projection_split(shape, true, true, false, true);
    require(selection.strategy == Strategy::cpu,
            "Matrix projection started splitting before it measured every eligible accelerator route");
    split_costs.record(shape, Strategy::cuda_fft, .06);
    selection = split_costs.choose_projection_split(shape, true, true, true, true);
    require(selection.strategy == Strategy::cpu,
            "Matrix projection started splitting before it measured eligible sliding FFT work");
    split_costs.record(shape, Strategy::sliding, .20);
    selection = split_costs.choose_projection_split(shape, true, true, false, true);
    require(selection.strategy == Strategy::mixed && selection.probe &&
            selection.accelerator == Strategy::vulkan && selection.device_share > .70 &&
            selection.device_share < .72,
            "Matrix projection did not probe a measured CPU/Vulkan split using throughput share");
    split_costs.record_projection_split(shape, Strategy::vulkan, .03);
    selection = split_costs.choose_projection_split(shape, true, true, false, true);
    require(selection.strategy == Strategy::mixed && !selection.probe &&
            selection.accelerator == Strategy::vulkan,
            "Matrix projection did not keep the faster measured mixed assignment under backlog");
    for (unsigned batch = 0; batch < 32; ++batch)
        split_costs.record_projection_split(shape, Strategy::vulkan, .03);
    selection = split_costs.choose_projection(shape, true, false, true, true, true);
    require(selection.strategy == Strategy::mixed && !selection.probe,
            "Matrix projection displaced its measured winner while backlogged");
    selection = split_costs.choose_projection(shape, true, false, true, false, true);
    require(selection.strategy != Strategy::mixed && selection.probe,
            "Matrix projection displaced a needed solo probe with the old split winner");

    StrategyCosts losing_split;
    losing_split.record(shape, Strategy::cpu, .04);
    losing_split.record(shape, Strategy::vulkan, .20);
    losing_split.record(shape, Strategy::cuda_fft, .10);
    (void)losing_split.choose_projection_split(shape, true, true, false, false);
    losing_split.record_projection_split(shape, Strategy::cuda_fft, .08);
    selection = losing_split.choose_projection_split(shape, true, true, false, true);
    require(selection.strategy == Strategy::cpu && !selection.probe,
            "Matrix projection kept a measured split slower than the best solo route");
    for (unsigned batch = 0; batch < 32; ++batch)
        losing_split.record(shape, Strategy::cpu, .04);
    selection = losing_split.choose_projection_split(shape, true, true, false, true);
    require(selection.strategy == Strategy::cpu && !selection.probe,
            "Matrix projection retried a slower split while backlogged");
    selection = losing_split.choose_projection_split(shape, true, true, false, false);
    require(selection.strategy == Strategy::mixed && selection.probe &&
            selection.accelerator == Strategy::cuda_fft,
            "Matrix projection never rechecked a slower split after new solo measurements");

    // Trials of a route that keeps losing are spaced by what a trial costs.
    {
        StrategyCosts paced;
        using Shape = StrategyCosts::Shape;
        const auto pick = [&](const Shape& current) { return paced.choose_projection(current, true, false, false, false); };
        const auto visits_before_trial = [&](const Shape& current, double cpu_seconds, unsigned limit) {
            unsigned visits = 0;
            while (visits < limit && !pick(current).probe) {
                paced.record(current, Strategy::cpu, cpu_seconds);
                ++visits;
            }
            return visits;
        };
        const Shape steady{1, 64, 512, 0};
        paced.record(steady, Strategy::cpu, .004);
        require(pick(steady).strategy == Strategy::vulkan && pick(steady).probe,
                "Matrix projection skipped the first trial of a device route");
        paced.record(steady, Strategy::vulkan, .9);
        // The first measurement may have held the route's setup. The second
        // comes when the best route has taken as long as the first trial
        // did, and replaces it.
        require(visits_before_trial(steady, .004, 1000) == 225,
                "Matrix projection did not space the second trial of a route by what the first cost");
        paced.record(steady, Strategy::vulkan, .4);
        require(paced.measured_seconds(steady, Strategy::vulkan) == .4,
                "Matrix projection kept a first measurement that held the route's setup");
        // A hundred times the best route: a trial every 4,950 visits costs 2%.
        const auto spaced = visits_before_trial(steady, .004, 10000);
        require(spaced >= 4900 && spaced <= 5000,
                "Matrix projection did not space trials of a losing route by their cost");
        // The same route in shapes with other row counts. Its time there is
        // at least the measured one in proportion where rows are fewer, and
        // at least the measured one where they are more.
        const Shape fewer{1, 64, 256, 0}, more{1, 64, 2048, 0}, far_more{1, 64, 1u << 20, 0}, other_kind{2, 64, 256, 0};
        const Shape regrouped{1, 32, 256, 0};
        paced.record(fewer, Strategy::cpu, .002);
        paced.record(more, Strategy::cpu, .016);
        require(!pick(fewer).probe && paced.choose_projection(fewer, true, false, false, true).strategy == Strategy::cpu,
                "Matrix projection tried a far slower route at once in a shape with fewer rows");
        const auto waited = visits_before_trial(more, .016, 5000);
        require(waited >= 1150 && waited <= 1250 && pick(more).strategy == Strategy::vulkan,
                "Matrix projection did not space the first trial of a far slower route in a new shape");
        paced.record(far_more, Strategy::cpu, 8.);
        require(pick(far_more).probe && pick(far_more).strategy == Strategy::vulkan,
                "Matrix projection put off a route that may win in a much larger shape");
        paced.record(other_kind, Strategy::cpu, .002);
        require(pick(other_kind).probe && pick(other_kind).strategy == Strategy::vulkan,
                "Matrix projection judged a route by a shape of another kind");
        // Half as many rows, in starts of half the size.
        paced.record(regrouped, Strategy::cpu, .002);
        require(!pick(regrouped).probe,
                "Matrix projection tried a far slower route at once where the rows group into other starts");

        // A cheap first measurement is repeated at the least interval.
        StrategyCosts cheap;
        cheap.record(steady, Strategy::cpu, .004);
        cheap.record(steady, Strategy::vulkan, .05);
        unsigned visits = 0;
        while (visits < 1000 && !cheap.choose_projection(steady, true, false, false, false).probe) {
            cheap.record(steady, Strategy::cpu, .004);
            ++visits;
        }
        require(visits == 24, "Matrix projection did not repeat a cheap first measurement at the least interval");
        // One measurement elsewhere may have held setup. It says what a
        // trial here could cost, and the trial waits for that much time on
        // the best route: 0.45 s at 2 ms a visit.
        StrategyCosts once;
        once.record(steady, Strategy::cpu, .004);
        once.record(steady, Strategy::vulkan, .9);
        once.record(fewer, Strategy::cpu, .002);
        visits = 0;
        while (visits < 1000 && !once.choose_projection(fewer, true, false, false, false).probe) {
            once.record(fewer, Strategy::cpu, .002);
            ++visits;
        }
        require(visits >= 220 && visits <= 230 &&
                once.choose_projection(fewer, true, false, false, false).strategy == Strategy::vulkan,
                "Matrix projection did not space a first trial by what the route cost once elsewhere");
    }

    StrategyCosts sliding_wins;
    sliding_wins.record(shape, Strategy::cpu, .10);
    sliding_wins.record(shape, Strategy::vulkan, .04);
    sliding_wins.record(shape, Strategy::cuda_fft, .06);
    sliding_wins.record(shape, Strategy::sliding, .02);
    sliding_wins.record_projection_split(shape, Strategy::vulkan, .03);
    selection = sliding_wins.choose_projection_split(shape, true, true, true, true);
    require(selection.strategy == Strategy::sliding && !selection.probe,
            "Matrix projection selected a split slower than the sliding solo route");
}

void projection_discovery_uses_available_routes() {
    using datapump::matrix::detail::Strategy;
    using datapump::matrix::detail::StrategyCosts;
    StrategyCosts costs;
    const StrategyCosts::Shape earlier{1, 64, 256, 0}, current{1, 64, 512, 0};
    costs.record(earlier, Strategy::cuda_fft, .01);
    costs.record(earlier, Strategy::cuda_fft, .01);
    costs.record(current, Strategy::cpu, .1);
    costs.record(current, Strategy::vulkan, .05);
    costs.record_projection_split(current, Strategy::vulkan, .001);

    const auto with_split = costs.choose_projection(current, true, false, true, true, true);
    require(with_split.strategy == Strategy::mixed && !with_split.probe,
            "Matrix projection ignored a usable fast split while pacing another first trial");
    const auto without_split = costs.choose_projection(current, true, false, true, true, false);
    require(without_split.strategy == Strategy::cuda_fft && without_split.probe,
            "Matrix projection paced a first trial against a disabled split");

    costs.record(current, Strategy::vulkan, .0001);
    const auto after_withdrawal = costs.choose_projection(current, false, false, true, true, true);
    require(after_withdrawal.strategy == Strategy::cuda_fft && after_withdrawal.probe,
            "Matrix projection paced a viable CUDA trial against an unavailable Vulkan route");

    StrategyCosts reordered;
    reordered.record(current, Strategy::cpu, .08);
    reordered.record(current, Strategy::vulkan, .05);
    reordered.record(current, Strategy::cuda_fft, .04);
    reordered.record_projection_split(current, Strategy::vulkan, .02);
    reordered.record_projection_split(current, Strategy::cuda_fft, .06);
    const auto best_split = reordered.choose_projection(current, true, false, true, true, true);
    require(best_split.strategy == Strategy::mixed && best_split.accelerator == Strategy::vulkan &&
            !best_split.probe && std::abs(best_split.device_share - .08 / .13) < 1e-9,
            "Matrix projection dropped the faster measured split after the solo ranking changed");
    const auto remaining = reordered.choose_projection(current, false, false, true, true, true);
    require(remaining.strategy == Strategy::cuda_fft && !remaining.probe,
            "Matrix projection retained the faster split after its adapter was withdrawn");
}

void coarse_shift_layout_retains_faster_route() {
    using datapump::matrix::detail::Strategy;
    using datapump::matrix::detail::StrategyCosts;
    const StrategyCosts::Shape shape{21, 1, 24, 0};
    for (const double split : {.0002, .0008}) {
        StrategyCosts costs;
        require(costs.choose_coarse_shifts(shape, true) == Strategy::cpu,
                "Matrix bypassed the original shift layout on a new shape");
        costs.record(shape, Strategy::cpu, .0004);
        require(costs.choose_coarse_shifts(shape, true) == Strategy::coarse_parallel_shifts,
                "Matrix skipped the subdivided layout with idle host lanes");
        costs.record(shape, Strategy::coarse_parallel_shifts, split);
        const auto faster = split < .0004 ? Strategy::coarse_parallel_shifts : Strategy::cpu;
        require(costs.choose_coarse_shifts(shape, true) == faster,
                "Matrix did not preserve the faster measured layout");
    }
}

void rate_only_carrier_geometry() {
    using namespace datapump::matrix;
    using namespace datapump::matrix::detail;
    const Profile profile{.copies = 1, .cells_per_tone = 416, .nominal_shift_hz = wide_offset_nominal_shift_hz,
        .position_pool = PositionPool::hf_wide_offset, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_31};
    const double bin = profile.bin_spacing_hz() / 2.;
    Search search{.carrier_radius_hz = float(9.5 * bin), .long_carrier_wander_hz = float(9.5 * bin),
                  .carrier_slew_hz_per_second = .18f};
    const auto geometry = wide_offset_trajectory(profile, search);
    require(geometry && geometry->rate_bounded && geometry->sections_per_tone > 1 && !geometry->harmonic,
            "Matrix did not form a rate-only bank for the multi-section reversal fixture");
    const auto bank = wide_offset_carrier_trajectories(profile, search);
    const auto bounds = wide_offset_trajectory_section_bounds_hz(profile, *geometry);
    const auto work = wide_offset_polynomial_work(profile, search, *geometry);
    std::size_t centers = 0;
    for (const auto& path : bank.paths) centers += path.last_shift - path.first_shift + 1;
    require(work.paths == bank.paths.size() && work.rows == bank.rows() && work.centers == centers &&
            bounds.size() == bank.rows(), "Matrix rate-only planning and received geometry disagree");

    const auto duration = double(profile.block_samples()) / profile.iq_rate();
    for (unsigned shape = 0; shape < 4; ++shape) {
        const auto frequency = [&](double time) {
            const auto rate = double(*search.carrier_slew_hz_per_second);
            const auto radius = double(search.carrier_radius_hz);
            if (shape == 0) return radius;
            if (shape == 1) return -radius;
            // Equal endpoints reach the worst chord error at the midpoint.
            if (shape == 2) return -radius + rate * std::min(time, duration - time);
            // Different directions and rates, ending away from the starting bin.
            return std::clamp(radius - rate * std::min(time, .27 * duration) +
                .7 * rate * std::clamp(time - .27 * duration, 0., .44 * duration) -
                .3 * rate * std::max(0., time - .71 * duration), -radius, radius);
        };
        const auto first = int(std::floor(frequency(0.) / bin + .5));
        const auto last = int(std::floor(frequency(duration) / bin + .5));
        const auto center = int(std::floor(.5 * (first + last)));
        const auto path = std::ranges::find_if(bank.paths, [&](const auto& candidate) {
            return std::lround(candidate.drift_hz_per_second * duration / bin) == last - first &&
                   center >= candidate.first_shift && center <= candidate.last_shift;
        });
        require(path != bank.paths.end(), "Matrix omitted a legal rounded endpoint pair");
        for (unsigned tone = 0; tone < profile.tone_count(); ++tone) {
            for (unsigned section = 0; section < bank.sections_per_tone; ++section) {
                const auto row = tone * bank.sections_per_tone + section;
                const auto center_hz = (center + path->offsets[row]) * bin;
                for (unsigned point = 0; point <= 16; ++point) {
                    const auto cells = std::lerp(double(bank.cell_edges[section]), double(bank.cell_edges[section + 1]),
                                                 point / 16.);
                    const auto time = (profile.tone_offset(tone) + cells * cell_samples) / profile.iq_rate();
                    require(std::abs(frequency(time) - center_hz) <= bounds[row].residual_hz + 1.e-8,
                            "Matrix carrier envelope missed a bounded reversal inside a section");
                }
            }
        }
    }

    search.carrier_slew_hz_per_second = 0.f;
    const auto stationary = wide_offset_trajectory(profile, search);
    require(stationary && stationary->slope_steps == 0 && stationary->residual_hz == .5 * bin &&
            wide_offset_polynomial_work(profile, search, *stationary).paths == 1,
            "Matrix rate-only bank lost the stationary offset range");
}

void rate_only_carrier_reception() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const Profile opening_geometry{.address_mode = AddressMode::utc};
    LinkInputs narrow{.path_loss_db = 145., .shift_hz = 10.e6, .baseband_oscillator = "off", .shift_oscillator = "ic-7100",
                      .oscillator_environment = OscillatorEnvironment::offset_only};
    require(!plan_link(narrow, opening_geometry, Waveform::standard).fits,
            "Matrix silently inferred limited motion for a short waveform with a wider absolute offset");
    narrow.experimental_daily_carrier = true;
    require(plan_link(narrow, opening_geometry, Waveform::standard).fits,
            "Matrix dropped the historical short-link stress comparison");
    LinkInputs inputs{.path_loss_db = 154., .shift_hz = 30.e6, .shift_oscillator = "cb-ssb",
                      .oscillator_environment = OscillatorEnvironment::offset_only};
    const auto unknown = plan_link(inputs, opening_geometry);
    require(!unknown.fits && unknown.limit.find("measured carrier slew") != std::string::npos,
            "Matrix treated oscillator ppm as a wide-offset slew bound");
    inputs.carrier_slew_hz_per_second = .18;
    const auto plan = plan_link(inputs, opening_geometry);
    require(plan.fits && plan.profile.wide_offset_pool() && plan.search.carrier_slew_hz_per_second &&
            plan.declared_oscillators.carrier_slew_hz_per_second == inputs.carrier_slew_hz_per_second,
            "Matrix did not plan a short link using the declared oscillator slew");
    auto deep = inputs;
    deep.path_loss_db = 176.2;
    require(!plan_link(deep, opening_geometry).fits,
            "Matrix reused the historical 176.2 dB sinusoid quote for the bounded-rate oscillator");

    const auto& profile = plan.profile;
    auto search = plan_search_for_profile(inputs, profile);
    require(search.carrier_slew_hz_per_second == plan.search.carrier_slew_hz_per_second &&
            search.spread_bins == plan.search.spread_bins &&
            search.wide_offset_section_bins == plan.search.wide_offset_section_bins,
            "Matrix planned and manual rate-only receivers have different spectral apertures");
    search.compute = Compute::cpu;
    search.workers = 4;
    search.keep_detector = false;
    search.keep_tone_scope = false;
    search.quiet_slots = 1;
    search.acquisition_window_samples = 3 * profile.acquisition_step_samples();
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 1> payloads{341};
    Simulation channel{.block_en0_db = plan.block_en0_db, .seed = 12050, .arrival_seconds = 2.23};
    apply_declared_simulation(channel, plan);
    channel.scheduled_data_utc = UtcTime{1'800'000'000s};
    channel.capture_clock_offset = -5750ms;
    auto reserve_inputs = inputs;
    reserve_inputs.path_loss_db = 157.;
    const auto reserve = plan_link(reserve_inputs, opening_geometry);
    require(reserve.fits && reserve.profile.cells_per_tone == profile.cells_per_tone &&
            reserve.profile.waveform == profile.waveform && reserve.profile.copies == profile.copies,
            "Matrix changed the geometry of its rate-only wrong-key reserve control");
    const auto replay = [&](bool wrong_key, bool strong_tail = false) {
        auto settings = channel;
        settings.wrong_key_control = wrong_key;
        if (wrong_key) settings.block_en0_db = reserve.block_en0_db - reserve_inputs.reserve_db;
        if (strong_tail) {
            settings.block_en0_db = 56.;
            *settings.scheduled_data_utc += 2048ms;
        }
        const auto opening = utc_data_start_at_or_after(*settings.scheduled_data_utc, profile.utc_opening_period());
        std::vector<Receipt> events;
        std::optional<SimulationOscillatorReport> oscillators;
        const auto processing = simulate(profile, key, search, payloads, settings, [&](SessionUpdate update) {
            if (update.oscillators) oscillators = update.oscillators;
            for (auto& receipt : update.receipts)
                if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                    events.push_back(std::move(receipt));
        });
        require(oscillators && oscillators->observed_samples == processing.received &&
                oscillators->minimum_carrier_slew_hz_per_second < 0. &&
                oscillators->maximum_carrier_slew_hz_per_second > 0. &&
                std::abs(oscillators->minimum_carrier_slew_hz_per_second) <= .18 + 1.e-9 &&
                oscillators->maximum_carrier_slew_hz_per_second <= .18 + 1.e-9 &&
                oscillators->maximum_carrier_hz - oscillators->minimum_carrier_hz > 5. &&
                !processing.input_gaps && processing.rolling_projection,
                "Matrix did not exercise short and sustained bounded aperiodic carrier motion");
        if (wrong_key) {
            require(events.empty(), "Matrix rate-only search admitted the wrong-key DATA control");
        } else if (events.size() != 2 || events[0].decision != Decision::data ||
                   events[0].payload != payloads.front() ||
                   events[0].ordinal != utc_transmit_word_address(profile, opening, 0) ||
                   events[1].decision != Decision::complete ||
                   events[1].ordinal != utc_transmit_word_address(profile, opening, 1)) {
            std::string message = "Matrix rate-only diffuse replay did not score expected DATA and quiet:";
            for (const auto& event : events) {
                message += " [" + std::to_string(event.ordinal) + ", word " +
                    std::to_string(event.payload.value_or(words)) + ", score " + std::to_string(event.score) + "]";
            }
            throw std::runtime_error(message);
        }
    };
    replay(false);
    replay(true);
    // At this stronger level, a timing proposal outside the UTC envelope
    // can falsely reuse several seconds of the preceding DATA tone energy.
    replay(false, true);
}

void check_restart_centers(unsigned tones, int low, int high, bool flat) {
    using namespace datapump::matrix;
    using namespace datapump::matrix::detail;
    std::mt19937 random(90851);
    std::vector<std::uint32_t> positions(tones * words);
    std::vector<float> power(tones * projection_bins, 1.f);
    for (auto& position : positions) position = random() % grid_positions;
    const auto bin = [&](unsigned tone, unsigned word, int shift) {
        const int center = 2 * (first_bin + int(positions[tone * words + word]));
        return tone * projection_bins + unsigned(center + shift + int(projection_bins)) % projection_bins;
    };
    if (!flat) {
        for (auto& value : power) value = float(random() % 4096) / 997.f;
        // Cross bin zero and put the second fragment at the end of the
        // non-tile-aligned carrier range. Also force a competing peak.
        for (unsigned tone = 0; tone < tones; ++tone) {
            positions[tone * words + 341] = unsigned(-first_bin) + tone % 7;
            power[bin(tone, 341, tone < tones / 2 ? low : high)] += 100.f;
            power[bin(tone, 799, 0)] += 75.f;
        }
    }

    // For each possible left center, choose the strongest allowed right
    // center. Only the maximum's own index needs the runner-up. Enumerate
    // words and left centers in order so ties keep the first admissible pair.
    const auto width = unsigned(high - low + 1);
    std::vector<double> suffix(tones * width), prefix(width), best(tones - 1, -1.);
    std::vector<CarrierRestartCandidate> expected(tones - 1);
    for (unsigned word = 0; word < words; ++word) {
        for (unsigned tone = tones - 1; tone > 0; --tone)
            for (unsigned j = 0; j < width; ++j)
                suffix[(tone - 1) * width + j] = suffix[tone * width + j] + power[bin(tone, word, low + int(j))];
        std::ranges::fill(prefix, 0.);
        for (unsigned i = 0; i < tones - 1; ++i) {
            auto right = std::span(suffix).subspan(i * width, width);
            auto maximum = std::ranges::max_element(right);
            const auto saved = std::exchange(*maximum, -1.);
            const auto alternate = std::ranges::max_element(right);
            *maximum = saved;
            for (unsigned j = 0; j < width; ++j) {
                prefix[j] += power[bin(i, word, low + int(j))];
                const auto partner = maximum == right.begin() + j ? alternate : maximum;
                const auto sum = prefix[j] + *partner;
                if (sum > best[i]) {
                    best[i] = sum;
                    expected[i] = {i + 1, word, low + int(j), low + int(partner - right.begin()), float(sum)};
                }
            }
        }
    }
    const auto actual = nominate_carrier_restarts(power, positions, tones, low, high, 0.f, {});
    require(actual.size() == expected.size(), "Matrix carrier restart lost a split in a broad search");
    for (unsigned i = 0; i < expected.size(); ++i) {
        const auto& a = actual[i];
        const auto& e = expected[i];
        require(a.split == e.split && a.word == e.word && a.before_shift == e.before_shift &&
                a.after_shift == e.after_shift && a.before_shift != a.after_shift && a.power == e.power,
                "Matrix carrier restart disagreed with scalar distinct-center enumeration");
    }
}

void carrier_restart_nominates_both_fragments() {
    using namespace datapump::matrix;
    using namespace datapump::matrix::detail;
    constexpr auto tones = 32u;
    constexpr auto encoded = 341u;
    constexpr int before_shift = -8, after_shift = 8;
    constexpr float admission_power = 100.f;
    const auto schedule = make_schedule(Profile{.copies = 1}, datapump::Crypto::amateur(), 43);
    std::vector<std::uint32_t> positions;
    std::vector<float> before(tones * projection_bins, 1.f), after = before;
    for (unsigned tone = 0; tone < tones; ++tone) {
        const auto& choices = schedule.tones[tone].position;
        positions.insert(positions.end(), choices.begin(), choices.end());
        const auto shift = tone < tones / 2 ? before_shift : after_shift;
        const auto bin = unsigned(2 * (first_bin + choices[encoded]) + shift) & (projection_bins - 1);
        auto& row = tone < tones / 2 ? before : after;
        row[tone * projection_bins + bin] = 4.f;
    }
    const auto nominate = [&](std::span<const float> rows) {
        return nominate_carrier_restarts(rows, positions, tones, before_shift, after_shift, admission_power, {});
    };
    require(nominate(before).empty() && nominate(after).empty(),
            "A Matrix restart nomination counted enough power from a single fragment");
    for (std::size_t bin = before.size() / 2; bin < before.size(); ++bin) before[bin] = after[bin];
    const auto nominees = nominate(before);
    require(std::ranges::any_of(nominees, [](const auto& x) {
        return x.split == tones / 2 && x.word == encoded && x.before_shift == before_shift &&
               x.after_shift == after_shift && x.power == 128.f;
    }), "Matrix restart nomination did not combine the same keyed word at opposite carrier centers");
    check_restart_centers(32, -186, 186, false);
    check_restart_centers(5, -81, 98, true);
}

void environmental_carrier_planning() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    constexpr Profile geometry{.address_mode = AddressMode::utc};
    const LinkInputs ic7100{.path_loss_db = 154., .shift_hz = 30.e6, .shift_oscillator = "ic-7100"};
    const auto indoor = estimate_oscillator_motion(ic7100);
    require(!indoor.shared_reference && indoor.baseband.ppm == 100. && indoor.baseband.percent == 4. &&
            indoor.baseband.seconds == 300. && indoor.rf.ppm == 1. && indoor.rf.percent == 24. &&
            indoor.rf.seconds == 60., "Matrix Auto did not use the two named indoor oscillator allowances");
    const auto short_link = plan_link(ic7100, geometry);
    const auto& oscillator = short_link.declared_oscillators;
    require(short_link.fits && !short_link.profile.wide_offset_pool() && !short_link.search.carrier_slew_hz_per_second &&
            oscillator.carrier_slew_hz_per_second && *oscillator.carrier_slew_hz_per_second > .12 &&
            *oscillator.carrier_slew_hz_per_second < .1201 &&
            oscillator.clock_slew_ppm_per_second == indoor.baseband.ppm_per_second() &&
            oscillator.rf_slew_ppm_per_second == indoor.rf.ppm_per_second(),
            "Matrix Auto lost the bounded ordinary IC-7100 link or sent the wrong clock budgets to simulation");
    if constexpr (sizeof(std::size_t) > sizeof(std::uint32_t)) {
        auto deep = ic7100;
        deep.path_loss_db = 175.;
        const auto automatic = plan_link(deep, geometry);
        require(automatic.fits && automatic.profile.mfsk_interleave_depth() >= 5 &&
                automatic.margin_db >= deep.reserve_db && automatic.estimated_receiver_work <= 1.,
                "Matrix Auto missed the deep five-word IC-7100 schedule");
        // Auto now beats the rolling lattice on this link. Still exercise
        // the original rolling geometry and every carrier-trajectory check.
        const auto plan = plan_link(deep, geometry, Waveform::mid_15);
        const auto bank = detail::wide_offset_carrier_trajectories(plan.profile, plan.search);
        const auto zero_path = std::ranges::any_of(bank.paths, [](const auto& path) {
            return path.first_shift <= 0 && path.last_shift >= 0 &&
                std::ranges::all_of(path.offsets, [](int offset) { return offset == 0; });
        });
        const auto explicit_search = plan_search_for_profile(deep, plan.profile);
        require(plan.fits && plan.profile.position_pool == PositionPool::hf_full_rolling &&
                plan.profile.copies == 9 && plan.profile.cells_per_tone == 8704 &&
                plan.profile.rolling_hold_cells() == 78336 && plan.profile.long_checkpoint_factor() == 16 &&
                plan.margin_db >= deep.reserve_db &&
                plan.search.wide_offset_flat_spread && plan.search.wide_offset_section_bins.empty() && zero_path &&
                plan.estimated_carrier_paths == bank.paths.size() &&
                plan.search.carrier_restart_bins == explicit_search.carrier_restart_bins &&
                plan.search.wide_offset_section_bins == explicit_search.wide_offset_section_bins &&
                plan.search.spread_bins == explicit_search.spread_bins &&
                plan.search.wide_offset_guard_hz == explicit_search.wide_offset_guard_hz,
                "Matrix did not count the whole-word constant carrier path in the deep IC-7100 quote");
    }
    auto opposite = ic7100;
    opposite.shift_hz = -opposite.shift_hz;
    require(plan_link(opposite, geometry).declared_oscillators.carrier_slew_hz_per_second ==
                oscillator.carrier_slew_hz_per_second,
            "Matrix oscillator environment depended on the signed RF translation");
    opposite.shift_hz = 0.;
    const auto local = plan_link(opposite, geometry).declared_oscillators;
    require(local.rf_slew_ppm_per_second == 0. && local.carrier_slew_hz_per_second &&
            *local.carrier_slew_hz_per_second < .0001, "Matrix included RF motion in a sound-card-only link");

    auto separated = ic7100;
    separated.baseband_oscillator_environment = OscillatorEnvironment::rapid_thermal;
    separated.rf_oscillator_environment = OscillatorEnvironment::steady_room;
    const auto separated_plan = plan_link(separated, geometry);
    const auto separated_motion = estimate_oscillator_motion(separated);
    Simulation separated_channel;
    apply_declared_simulation(separated_channel, separated_plan);
    require(separated_plan.fits && separated_motion.baseband.percent == 20. && separated_motion.rf.percent == 30. &&
            separated_channel.oscillators && separated_channel.oscillators->clock_bound_ppm == 100. &&
            separated_channel.oscillators->rf_bound_ppm == 1. &&
            separated_channel.oscillators->clock_slew_ppm_per_second == separated_motion.baseband.ppm_per_second() &&
            separated_channel.oscillators->rf_slew_ppm_per_second == separated_motion.rf.ppm_per_second(),
            "Matrix did not apply the two independent oscillator environments to simulation");

    auto independent_gpsdo = ic7100;
    independent_gpsdo.shift_oscillator = "gpsdo-xo";
    const auto rf_auto = plan_link(independent_gpsdo, geometry);
    require(rf_auto.fits && rf_auto.declared_oscillators.clock_bound_ppm == 100. &&
            rf_auto.declared_oscillators.rf_bound_ppm == .0001,
            "Matrix Auto narrowed an ordinary audio clock alongside an independent locked RF reference");
    independent_gpsdo.shift_oscillator = "ic-7100";
    independent_gpsdo.baseband_oscillator = "gpsdo-xo";
    const auto clock_auto = plan_link(independent_gpsdo, geometry);
    require(clock_auto.fits && clock_auto.declared_oscillators.clock_bound_ppm == .0001 &&
            clock_auto.declared_oscillators.rf_bound_ppm == 1. &&
            clock_auto.carrier_error_hz >= 30.,
            "Matrix Auto narrowed an ordinary RF reference alongside an independent locked audio clock");
    independent_gpsdo.shift_oscillator = "gpsdo-xo";
    independent_gpsdo.oscillator_environment = OscillatorEnvironment::indoor_hvac;
    const auto both_practical = plan_search_for_profile(independent_gpsdo, geometry);
    independent_gpsdo.rf_oscillator_environment = OscillatorEnvironment::verified_lock;
    const auto independent_gpsdo_plan = plan_link(independent_gpsdo, geometry);
    const auto rf_verified = plan_search_for_profile(independent_gpsdo, geometry);
    require(independent_gpsdo_plan.fits && independent_gpsdo_plan.declared_oscillators.clock_bound_ppm == .5 &&
            independent_gpsdo_plan.declared_oscillators.rf_bound_ppm == .0001 &&
            rf_verified.clock_trial_ppm == both_practical.clock_trial_ppm &&
            rf_verified.carrier_radius_hz < both_practical.carrier_radius_hz,
            "Matrix RF-only verified lock changed the audio clock or failed to narrow the explicit RF search");
    independent_gpsdo.baseband_oscillator_environment = OscillatorEnvironment::verified_lock;
    independent_gpsdo.rf_oscillator_environment = OscillatorEnvironment::rapid_thermal;
    const auto clock_verified = plan_search_for_profile(independent_gpsdo, geometry);
    require(clock_verified.clock_trial_ppm == .0001f && clock_verified.carrier_radius_hz >= 15.f,
            "Matrix clock-only verified lock narrowed an independent RF reference");
    independent_gpsdo.shift_oscillator = "baseband-clock";
    const auto one_reference = estimate_oscillator_motion(independent_gpsdo);
    require(one_reference.shared_reference && one_reference.rf.ppm == .0001 &&
            one_reference.rf.ppm_per_second() == one_reference.baseband.ppm_per_second(),
            "Matrix applied separate motion to a reference shared by RF and baseband");

    constexpr std::array gpsdo_models{
        std::tuple{"gpsdo-xo", .5, .005, .0001},
        std::tuple{"gpsdo-tcxo", .2, .004, .00005},
        std::tuple{"gpsdo-ocxo", .1, .002, .00001}};
    for (const auto& [id, ppm, rate, verified_rate] : gpsdo_models) {
        auto gpsdo = ic7100;
        gpsdo.baseband_oscillator = id;
        gpsdo.shift_oscillator = "baseband-clock";
        const auto automatic = plan_link(gpsdo, geometry);
        const auto motion = estimate_oscillator_motion(gpsdo);
        require(automatic.fits && motion.baseband.environment == OscillatorEnvironment::verified_lock &&
                motion.shared_reference && motion.rf.environment == OscillatorEnvironment::verified_lock &&
                automatic.declared_clock_error_ppm == .0001 &&
                automatic.declared_oscillators.clock_bound_ppm == .0001 &&
                automatic.declared_oscillators.rf_bound_ppm == .0001 &&
                automatic.declared_oscillators.rf_slew_ppm_per_second &&
                std::abs(*automatic.declared_oscillators.rf_slew_ppm_per_second - verified_rate) < 1.e-14,
                "Matrix Auto did not use the verified GPSDO envelope for a shared reference");
        gpsdo.oscillator_environment = OscillatorEnvironment::verified_lock;
        const auto verified = plan_link(gpsdo, geometry);
        require(verified.fits && automatic.search.carrier_radius_hz == verified.search.carrier_radius_hz &&
                automatic.search.clock_tolerance_ppm == verified.search.clock_tolerance_ppm &&
                automatic.word_seconds == verified.word_seconds && automatic.margin_db == verified.margin_db,
                "Matrix Auto and explicit verified lock resolved different GPSDO waveforms or searches");
        gpsdo.oscillator_environment = OscillatorEnvironment::indoor_hvac;
        const auto practical = plan_link(gpsdo, geometry);
        require(practical.fits && practical.declared_clock_error_ppm == ppm &&
                practical.declared_oscillators.clock_bound_ppm == ppm &&
                practical.declared_oscillators.rf_bound_ppm == ppm &&
                practical.declared_oscillators.rf_slew_ppm_per_second &&
                std::abs(*practical.declared_oscillators.rf_slew_ppm_per_second - rate) < 1.e-14 &&
                practical.carrier_error_hz >= 30. * ppm &&
                plan_search_for_profile(gpsdo, practical.profile).carrier_radius_hz >= 30. * ppm,
                "Matrix did not retain the broader GPSDO envelope for explicit Indoor HVAC");
    }

    auto shared = ic7100;
    shared.shift_oscillator = "baseband-clock";
    const auto wide_if = plan_link(shared, geometry);
    require(wide_if.fits && wide_if.profile.wide_if_capture && wide_if.declared_oscillators.shared_reference &&
            wide_if.declared_oscillators.clock_slew_ppm_per_second == wide_if.declared_oscillators.rf_slew_ppm_per_second,
            "Matrix Auto lost shared-reference correlation or its wide IF receive profile");
    shared.oscillator_environment = OscillatorEnvironment::rapid_thermal;
    const auto rate = estimate_oscillator_motion(shared).rf.ppm_per_second() * 30.;
    require(rate > 1. && rate < maximum_declared_carrier_slew_hz_per_second &&
            plan_link(shared, geometry).limit.find("between 0 and 1 Hz/s") == std::string::npos,
            "Matrix did not evaluate the rapid-thermal envelope above one Hz/s");

    auto aurora = ic7100;
    aurora.shift_oscillator = "crystal";
    aurora.spread = "aurora-worst";
    aurora.path_loss_db = 153.6;
    const auto aurora_plan = plan_link(aurora, geometry);
    require(aurora_plan.fits && aurora_plan.profile.wide_if_capture && aurora_plan.profile.copies == 2 &&
            aurora_plan.profile.waveform == Waveform::wide_125 &&
            aurora_plan.profile.cells_per_tone == short_wide_offset_hold,
            "Matrix Auto omitted the short guarded crystal profile for Aurora Worst");
    const auto aurora_manual = plan_search_for_profile(aurora, aurora_plan.profile);
    require(aurora_manual.carrier_slew_hz_per_second == aurora_plan.search.carrier_slew_hz_per_second &&
            aurora_manual.carrier_radius_hz == aurora_plan.search.carrier_radius_hz &&
            aurora_manual.wide_offset_section_bins == aurora_plan.search.wide_offset_section_bins &&
            aurora_manual.wide_offset_guard_hz == aurora_plan.search.wide_offset_guard_hz,
            "Matrix short guarded profile cannot reconstruct its Auto receive geometry");

    auto cb = ic7100;
    cb.shift_oscillator = "cb-ssb";
    const auto wide = plan_link(cb, geometry);
    require(wide.fits && wide.profile.wide_offset_pool() && wide.search.carrier_slew_hz_per_second &&
            *wide.search.carrier_slew_hz_per_second > .4 && *wide.search.carrier_slew_hz_per_second < .4001,
            "Matrix did not send the model-specific CB Auto allowance to the wide carrier bank");
    cb.oscillator_environment = OscillatorEnvironment::steady_room;
    const auto settled = plan_link(cb, geometry);
    require(settled.fits && settled.search.carrier_slew_hz_per_second &&
            *settled.search.carrier_slew_hz_per_second < *wide.search.carrier_slew_hz_per_second,
            "Matrix environment selection did not reach the physical carrier bank");

    auto search = wide.search;
    search.compute = Compute::cpu;
    search.workers = 4;
    search.keep_detector = false;
    search.keep_tone_scope = false;
    search.quiet_slots = 1;
    search.acquisition_window_samples = 3 * wide.profile.acquisition_step_samples();
    Simulation channel{.block_en0_db = wide.block_en0_db, .seed = 12050, .arrival_seconds = 2.23};
    apply_declared_simulation(channel, wide);
    channel.scheduled_data_utc = UtcTime{1'800'000'000s};
    channel.capture_clock_offset = -5750ms;
    std::vector<Receipt> events;
    std::optional<SimulationOscillatorReport> oscillators;
    const auto processing = simulate(wide.profile, datapump::Crypto::amateur(), search,
        std::array<std::uint16_t, 1>{341}, channel, [&](SessionUpdate update) {
            if (update.oscillators) oscillators = update.oscillators;
            for (auto& event : update.receipts)
                if (event.decision == Decision::data || event.decision == Decision::complete)
                    events.push_back(std::move(event));
        });
    require(oscillators && oscillators->carrier_slew_hz_per_second == channel.oscillators->carrier_slew_hz_per_second &&
            oscillators->minimum_carrier_slew_hz_per_second < -.2 && oscillators->maximum_carrier_slew_hz_per_second > .2 &&
            std::max(-oscillators->minimum_carrier_slew_hz_per_second, oscillators->maximum_carrier_slew_hz_per_second) <=
                *oscillators->carrier_slew_hz_per_second && !processing.input_gaps,
            "Matrix simulation did not exercise the automatic per-reference carrier allowance");
    const auto opening = utc_data_start_at_or_after(*channel.scheduled_data_utc, wide.profile.utc_opening_period());
    require(events.size() == 2 && events[0].decision == Decision::data && events[0].payload == 341 &&
            events[0].ordinal == utc_transmit_word_address(wide.profile, opening, 0) &&
            events[1].decision == Decision::complete && events[1].ordinal == utc_transmit_word_address(wide.profile, opening, 1),
            "Matrix Auto oscillator-environment replay did not recover the UTC DATA word and scored quiet");
}

void matrix_channel_identity_reception() {
    using namespace datapump::matrix;
    Profile receiver_profile{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    receiver_profile.rf_shift_hz = 100'000'000.;
    receiver_profile.fec_channel = 0;
    const auto opening = utc_data_start_at_or_after(UtcTime{std::chrono::seconds{1'800'000'000}},
                                                    receiver_profile.utc_opening_period());
    const auto address = utc_opening_address(opening, receiver_profile.utc_opening_period());
    const auto key = datapump::Crypto::amateur();
    constexpr std::uint16_t payload = 173;
    constexpr unsigned lead = 73; // Between acquisition grid points.
    const Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 31.25f, .workers = 2,
                        .compute = Compute::cpu, .keep_detector = false, .acquisition_window_samples = 256};

    const auto replay = [&](const Profile& transmitter, double received_offset_hz) {
        const auto schedule = make_utc_opening_schedule(transmitter, key, address);
        const auto source = modulate(transmitter, schedule, payload);
        std::vector<Sample> capture(lead + 2 * source.size() + 2048);
        std::mt19937_64 random(8031);
        for (std::size_t i = 0; i < capture.size(); ++i) {
            capture[i] = .002f * coherent_fixture_noise(random);
            if (i < lead || i - lead >= source.size()) continue;
            const auto n = i - lead;
            const double phase = 2. * std::numbers::pi * received_offset_hz * n / receiver_profile.iq_rate_hz();
            capture[i] += source[n] * Sample(std::polar(1., phase));
        }
        Receiver receiver(receiver_profile, key, search);
        receiver.set_capture_utc(opening - std::chrono::nanoseconds(lead * receiver_profile.iq_sample_period_ns()));
        return receiver.push(capture);
    };

    for (const double offset : {-25., 25.}) {
        // Present exactly the same physical offset to each receiver. The
        // wanted dial differs by only 10 Hz and stays in the same bucket.
        auto same = receiver_profile;
        same.rf_shift_hz += std::copysign(10., offset);
        require(same.channel_address() == receiver_profile.channel_address(), "Matrix test selected different channel buckets");
        const auto wanted = replay(same, offset);
        require(wanted.size() == 2 && wanted[0].decision == Decision::data && wanted[0].acquired &&
                wanted[0].payload == payload && wanted[0].ordinal == utc_transmit_word_address(receiver_profile, opening, 0) &&
                wanted[1].decision == Decision::complete &&
                wanted[1].ordinal == utc_transmit_word_address(receiver_profile, opening, 1) &&
                wanted[1].scored_through > wanted[0].scored_through,
                "Matrix could not acquire the same nominal channel with physical carrier error and scored quiet");
        auto adjacent = receiver_profile;
        adjacent.rf_shift_hz += offset;
        require(replay(adjacent, offset).empty(), "Matrix admitted a neighboring nominal frequency on the Amateur key");
        auto code = receiver_profile;
        code.fec_channel = 1;
        require(replay(code, offset).empty(), "Matrix admitted a different FEC channel on the Amateur key");
    }
    receiver_profile.fec_channel = 10;
    const auto selected = replay(receiver_profile, 0.);
    require(selected.size() == 2 && selected.front().payload == payload && selected.back().decision == Decision::complete,
            "Matrix failed to receive on a matching nonzero FEC channel");

    receiver_profile.fec_channel = FecChannel::parse("01");
    const auto named = replay(receiver_profile, 0.);
    require(named.size() == 2 && named.front().decision == Decision::data && named.front().acquired &&
            named.front().payload == payload && named.back().decision == Decision::complete &&
            named.back().scored_through > named.front().scored_through,
            "Matrix failed to receive and close on a matching named FEC channel");
    auto other = receiver_profile;
    other.fec_channel = 1;
    require(replay(other, 0.).empty(), "Matrix admitted preset 1 on named channel 01");
    receiver_profile.fec_channel = FecChannel::parse("a");
    other.fec_channel = FecChannel::parse("b");
    require(replay(other, 0.).empty(), "Matrix admitted a different lowercase FEC channel");

    // The physical transmit and receive dials can be hundreds of MHz apart
    // through a satellite. Address their shared logical channel by
    // spacecraft and operating context while preserving FEC separation.
    auto uplink = receiver_profile;
    uplink.rf_shift_hz = 145'969'000.;
    receiver_profile.rf_shift_hz = 435'636'000.;
    receiver_profile.fec_channel = uplink.fec_channel = FecChannel::parse("sat");
    for (const auto channel : {SatelliteChannel::console(44909), SatelliteChannel::scheduled(44909)}) {
        receiver_profile.satellite_channel = uplink.satellite_channel = channel;
        require(std::abs(uplink.nominal_carrier_hz() - receiver_profile.nominal_carrier_hz()) > 200.e6 &&
                uplink.channel_address() == receiver_profile.channel_address(),
                "Satellite address still depends on uplink and downlink frequencies");
        const auto data = replay(uplink, 25.);
        require(data.size() == 2 && data.front().decision == Decision::data && data.front().payload == payload &&
                data.back().decision == Decision::complete && data.back().scored_through > data.front().scored_through,
                "Matrix failed to receive and close on matching satellite addresses");
    }
    auto wrong = uplink;
    wrong.satellite_channel = SatelliteChannel::console(44909);
    require(replay(wrong, 25.).empty(), "Scheduled Matrix accepted a satellite Console transmission");
    wrong.satellite_channel = SatelliteChannel::scheduled(43803);
    require(replay(wrong, 25.).empty(), "Matrix accepted a different spacecraft on this channel");
    wrong = uplink;
    wrong.fec_channel = FecChannel::parse("test");
    require(replay(wrong, 25.).empty(), "Matrix accepted a different FEC channel on this satellite");
}

void eme_fhss_blind_acquisition() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const LinkInputs inputs{.transmit_dbm = 10. * std::log10(1.5e6),
        .path_loss_db = 186., .noise_dbm_hz = -178., .reserve_db = 3., .shift_hz = 5.8e9,
        .baseband_oscillator = "crystal", .shift_oscillator = "gpsdo-xo", .spread = "eme-focused",
        .oscillator_environment = OscillatorEnvironment::verified_lock,
        .fhss = {.mode = FhssMode::fcc, .dwell_ms = 1000}};
    const auto plan = plan_link(inputs, Profile{.address_mode = AddressMode::utc}, Waveform::fast_31);
    const auto& p = plan.profile;
    require(plan.fits && p.waveform == Waveform::fast_31 && p.iq_rate() == 16000 &&
            p.groups_per_dwell() == 13 && p.tone_count() == 32 && plan.search.clock_trial_ppm == 100,
            "Matrix 1 s Fake FCC EME acquisition geometry changed");
    const auto key = datapump::Crypto::amateur();
    auto search = plan.search;
    search.compute = Compute::cpu;
    search.workers = 4;
    search.quiet_slots = 1;
    const auto fill = Receiver(p, key, search).processing().acquisition_fill_samples;
    std::vector<Sample> capture(fill + 4 * 16 * p.acquisition_step_samples());
    std::mt19937_64 random(4319);
    for (auto& sample : capture) sample = .01f * coherent_fixture_noise(random);

    // Compare the full phase-by-phase search with shared projections, both
    // for 20 ms packets and when several onset groups are already available.
    const auto run = [&](bool grouped, std::size_t chunk) {
        search.coarse_group_batching = grouped;
        Receiver receiver(p, key, search);
        receiver.set_capture_utc(UtcTime{1'800'000'000s});
        for (auto input = std::span<const Sample>(capture); !input.empty();) {
            const auto n = std::min(chunk, input.size());
            require(receiver.push(input.first(n)).empty(), "Matrix admitted EME noise as DATA");
            input = input.subspan(n);
        }
        return receiver.processing();
    };
    const auto packet = std::size_t(p.iq_rate() / 50);
    const auto reference = run(false, packet);
    require(reference.cpu.units && reference.coherent.units && !reference.input_gaps &&
            !reference.coarse_groups_batched, "Matrix EME reference missed the blind search");
    for (const auto chunk : {packet, capture.size()}) {
        const auto actual = run(true, chunk);
        require(actual.projection.units * 2 < reference.projection.units &&
                actual.projection_shared_cells && (chunk == packet || actual.coarse_groups_batched > 1),
                "Matrix EME acquisition did not reuse phase projections or batch ready groups");
        require(actual.cpu.units == reference.cpu.units && actual.coherent.units == reference.coherent.units &&
                actual.scored_through == reference.scored_through && !actual.input_gaps &&
                actual.energy_maximum == reference.energy_maximum &&
                actual.coherent_maximum == reference.coherent_maximum &&
                actual.statistical_maximum == reference.statistical_maximum,
                "Matrix EME acquisition changed search coverage, peaks or scored frontier");
    }

    // The first group now acquires DATA. Drop all speculative later
    // onsets and score physical quiet at the actual successor address.
    const auto opening = utc_data_start_at_or_after(UtcTime{1'800'000'000s}, p);
    const auto address = utc_opening_address(opening, p);
    constexpr std::size_t lead = 73;
    const auto iq = modulate(p, make_utc_opening_schedule(p, key, address), 173, .2f);
    capture.resize(lead + p.word_offset(address, 2) + 2048);
    for (auto& sample : capture) sample = .01f * coherent_fixture_noise(random);
    for (std::size_t i = 0; i < iq.size(); ++i) capture[i + lead] += iq[i];
    const auto receive = [&](bool grouped) {
        search.coarse_group_batching = grouped;
        Receiver receiver(p, key, search);
        receiver.set_capture_utc(opening - std::chrono::nanoseconds(lead * p.iq_sample_period_ns()));
        auto events = receiver.push(capture);
        require(!grouped || receiver.processing().coarse_groups_discarded,
                "Matrix EME acquisition kept speculative groups after DATA");
        require(events.size() == 2 && events[0].decision == Decision::data && events[0].payload == 173 &&
                events[0].ordinal == address && events[1].decision == Decision::complete &&
                events[1].ordinal == address + p.address_step(), "Matrix EME lost DATA or physical quiet");
        return events;
    };
    const auto serial = receive(false);
    const auto grouped = receive(true);
    for (std::size_t i = 0; i < serial.size(); ++i)
        require(serial[i].first_sample == grouped[i].first_sample && serial[i].score == grouped[i].score &&
                serial[i].scored_through == grouped[i].scored_through,
                "Matrix EME batching changed the admitted score or calendar");
}

void matrix_fhss_loss() {
    using namespace datapump::matrix;
    using detail::FhssLoss;
    Profile profile{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    profile.rf_shift_hz = 145.e6;
    const Fhss hopping{.mode = FhssMode::list, .dwell_ms = 400, .shifts_hz = {145.e6, 146.e6, 147.e6}};
    configure_fhss(profile, hopping);
    constexpr std::array<std::uint16_t, 3> words{173, quiet_transmit_slot, 991};
    const auto opening = utc_data_start_at_or_after(UtcTime{std::chrono::seconds{1'800'000'000}}, profile);
    const auto ordinal = utc_transmit_word_address(profile, opening, 0);
    // Count physical dwells containing DATA, including a dwell shared by
    // adjacent words and a dwell partly occupied by the quiet word.
    const auto dwell_at = [&](std::size_t word, std::size_t tone) {
        const auto address = ordinal + word * profile.address_step();
        return (profile.dwell_phase(ordinal) + profile.word_offset(ordinal, word) +
                profile.tone_offset(tone, address)) / profile.dwell_samples();
    };
    std::uint64_t hops = 0;
    std::optional<std::uint64_t> previous;
    for (std::size_t word = 0; word < words.size(); ++word) {
        if (words[word] == quiet_transmit_slot) continue;
        for (std::size_t tone = 0; tone < profile.tone_count(); ++tone) {
            const auto dwell = dwell_at(word, tone);
            if (previous != dwell) { ++hops; previous = dwell; }
        }
    }
    // A short capture has only a few physical dwells. Select a deterministic
    // fixture that exercises both impairment kinds and an unobstructed dwell.
    std::uint64_t seed = 218;
    for (; seed < 474; ++seed) {
        const detail::FhssLossPlan candidate(profile, words, 50, seed, ordinal);
        const auto r = candidate.report();
        if (r.attenuated_dwells && r.noisy_dwells &&
            r.attenuated_dwells + r.noisy_dwells < r.transmitted_dwells) break;
    }
    require(seed < 474, "Matrix FHSS loss could not select a mixed fixture");
    detail::FhssLossPlan plan(profile, words, 50, seed, ordinal);
    const auto report = plan.report();
    require(report.transmitted_dwells == hops && report.attenuated_dwells && report.noisy_dwells,
            "Matrix FHSS loss counted quiet or missed its fixture impairments");
    detail::FhssLossPlan::Reader first(plan), second(plan);
    for (std::size_t word = words.size(); word-- > 0;) {
        const auto address = ordinal + word * profile.address_step();
        const auto offset = profile.word_offset(ordinal, word);
        for (std::size_t tone = profile.tone_count(); tone-- > 0;) {
            const auto sample = double(offset + profile.tone_offset(tone, address));
            const auto expected = words[word] == quiet_transmit_slot ? FhssLoss::none :
                first.at_address(dwell_at(word, tone));
            require(second.at(sample) == expected && second.at(sample + .25) == expected &&
                    second.at(sample + profile.tone_samples() - 1) == expected,
                    "Matrix FHSS loss depends on render order or crosses a dwell boundary");
        }
    }
    require(first.at(-1.) == FhssLoss::none &&
            first.at(double(profile.word_offset(ordinal, words.size()))) == FhssLoss::none,
            "Matrix FHSS loss extended beyond DATA");
    // A large address range also covers long rolling words without an interval list.
    std::array<unsigned, 3> distribution{};
    for (std::uint64_t i = 0; i < 100000; ++i) {
        const auto loss = first.at_address(i);
        ++distribution[loss == FhssLoss::none ? 0 : loss == FhssLoss::attenuated ? 1 : 2];
    }
    require(distribution[0] > 49000 && distribution[0] < 51000 &&
            distribution[1] > 24000 && distribution[1] < 26000 &&
            distribution[2] > 24000 && distribution[2] < 26000,
            "Matrix FHSS loss did not use the requested probability and equal impairment split");
    Profile rolling{.copies = 1, .cells_per_tone = 400, .address_mode = AddressMode::utc};
    rolling.rf_shift_hz = 145.e6;
    configure_fhss(rolling, hopping);
    detail::FhssLossPlan rolling_plan(rolling, words, 99, 218);
    const auto rolling_schedule_counts = rolling_plan.report();
    require(rolling_schedule_counts.transmitted_dwells > 64 &&
            rolling_schedule_counts.attenuated_dwells + rolling_schedule_counts.noisy_dwells <= rolling_schedule_counts.transmitted_dwells,
            "Matrix FHSS loss imposed a short interval limit on rolling DATA");

    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 2> payloads{173, 991};
    Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 31.25f,
        .workers = 1, .compute = Compute::cpu, .keep_detector = false, .spread = false,
        .acquisition_window_samples = 256};
    Simulation settings{.channel = Channel::flat, .block_en0_db = 80, .carrier_hz = 0,
        .drift_hz_per_second = 0, .clock_ppm = 0, .arrival_seconds = 0, .delay_ms = 0, .spread_hz = 0};
    settings.fhss_loss_percent = 50;
    std::uint64_t capture_seed = 218;
    for (; capture_seed < 474; ++capture_seed) {
        const detail::FhssLossPlan candidate(profile, payloads, 50, capture_seed, ordinal);
        const auto r = candidate.report();
        if (r.attenuated_dwells && r.noisy_dwells &&
            r.attenuated_dwells + r.noisy_dwells < r.transmitted_dwells) break;
    }
    require(capture_seed < 474, "Matrix FHSS capture could not select a mixed fixture");
    settings.fhss_loss_fixture_seed = capture_seed;
    detail::FhssLossPlan capture_plan(profile, payloads, 50, capture_seed, ordinal);
    detail::FhssLossPlan::Reader capture_loss(capture_plan);
    std::vector<CaptureRow> transmitted;
    std::array<double, 3> energy{}, reference{};
    std::array<unsigned, 3> samples{};
    std::optional<SimulationFhssLossReport> actual_report;
    (void)simulate(profile, key, search, payloads, settings, [&](SessionUpdate update) {
        if (update.fhss_loss) actual_report = update.fhss_loss;
    }, {}, [&](CaptureRow row) { transmitted.push_back(std::move(row)); }, {}, [&](CaptureRow row) {
        const auto frame = row.first_sample / cell_samples;
        if (frame >= transmitted.size() || transmitted[frame].first_sample != row.first_sample) return;
        const auto overlap = std::min(row.sample_count, transmitted[frame].sample_count);
        for (std::size_t i = 0; i < overlap; ++i) {
            const auto x = std::complex<double>(transmitted[frame].iq[i]);
            if (std::norm(x) < .5) continue; // Exclude guards and ramps.
            const auto y = std::complex<double>(row.iq[i]);
            const auto loss = capture_loss.at(double(row.first_sample + i));
            const auto group = loss == FhssLoss::none ? 0u : loss == FhssLoss::attenuated ? 1u : 2u;
            // Retuning changes phase even on unobstructed dwells. Compare
            // magnitudes here so this check isolates the obstruction.
            energy[group] += group == 1 ? std::norm(y) : std::pow(std::abs(y) - std::abs(x), 2);
            reference[group] += std::norm(x);
            ++samples[group];
        }
    });
    require(actual_report && actual_report->transmitted_dwells == capture_plan.report().transmitted_dwells &&
            actual_report->attenuated_dwells == capture_plan.report().attenuated_dwells &&
            actual_report->noisy_dwells == capture_plan.report().noisy_dwells,
            "Matrix FHSS loss report differs from its fixture schedule");
    require(samples[0] > 100 && samples[1] > 100 && samples[2] > 100 &&
            energy[0] / reference[0] < .01 && energy[1] / reference[1] < .01 &&
            energy[2] / samples[2] > 1000.,
            "Matrix FHSS loss failed to suppress signal or raise receiver noise");

    // At low C/N0 the +90 dB dwell must stay inside the input guard
    // while preserving both noise contrast and the FFT calibration.
    auto weak = settings;
    weak.block_en0_db = 0.;
    detail::FhssLossPlan::Reader weak_loss(capture_plan);
    std::array<double, 2> power{};
    std::array<unsigned, 2> used{};
    bool reference_ok = true;
    const auto weak_result = simulate(profile, key, search, payloads, weak, [](SessionUpdate) {},
        {}, {}, {}, [&](CaptureRow row) {
            reference_ok &= row.noise_reference_db &&
                std::abs(*row.noise_reference_db + 10. * std::log10(row.sample_count)) < .001;
            for (std::size_t i = 0; i < row.sample_count; ++i) {
                const auto noisy = unsigned(weak_loss.at(double(row.first_sample + i)) == FhssLoss::noisy);
                power[noisy] += std::norm(row.iq[i]);
                ++used[noisy];
            }
        });
    require(!weak_result.input_gaps && reference_ok && used[0] > 100 && used[1] > 100 &&
            std::abs(10. * std::log10((power[1] / used[1]) / (power[0] / used[0])) - 90.) < 1.,
            "Matrix weak FHSS capture lost noise contrast, FFT calibration or IQ samples");

    // Probe a bounded prefix of the real streaming renderer. The observer
    // samples the full timeline at its normal stride, so classify each sample
    // by its physical dwell rather than its display row number.
    auto rolling_settings = settings;
    rolling_settings.block_en0_db = 100;
    rolling_settings.fhss_loss_fixture_seed = 218;
    auto rolling_search = search;
    rolling_search.configured_start = true;
    rolling_search.acquisition_window_samples = 0;
    detail::FhssLossPlan rolling_capture(rolling, payloads, 50, 218);
    detail::FhssLossPlan::Reader rolling_loss(rolling_capture);
    std::stop_source rolling_stop;
    std::array<double, 3> rolling_energy{};
    std::array<std::size_t, 3> rolling_samples{};
    std::size_t rows = 0;
    bool cancelled = false;
    std::optional<SimulationFhssLossReport> rolling_report;
    try {
        (void)simulate(rolling, key, rolling_search, payloads, rolling_settings, [&](SessionUpdate update) {
            if (update.fhss_loss) rolling_report = update.fhss_loss;
        }, rolling_stop.get_token(), {}, {}, [&](CaptureRow row) {
            for (std::size_t i = 0; i < row.sample_count; ++i) {
                const auto sample = row.first_sample + i;
                if (sample >= payloads.size() * rolling.block_samples() ||
                    rolling.fhss_gain(sample % rolling.block_samples()) != 1.f) continue;
                const auto loss = rolling_loss.at(double(sample));
                const auto group = loss == FhssLoss::none ? 0u : loss == FhssLoss::attenuated ? 1u : 2u;
                rolling_energy[group] += std::norm(row.iq[i]);
                ++rolling_samples[group];
            }
            if (++rows == 32) rolling_stop.request_stop();
        });
    } catch (const std::runtime_error& error) {
        // Depending on the chunk boundary the receiver may see the stop
        // before the simulator reaches its next checkpoint.
        const std::string_view message(error.what());
        if (!rolling_stop.stop_requested() ||
            (message != "Matrix simulation cancelled" && message != "Matrix reception stopped.")) throw;
        cancelled = true;
    }
    require(cancelled && rows == 32 && rolling_report &&
            rolling_report->transmitted_dwells == rolling_capture.report().transmitted_dwells,
            "Matrix rolling FHSS loss did not stop at the bounded capture prefix");
    require(rolling_samples[0] > 100 && rolling_samples[1] > 100 && rolling_samples[2] > 100 &&
            std::abs(rolling_energy[0] / rolling_samples[0] - 1.) < .02 &&
            rolling_energy[1] / rolling_samples[1] < .01 && rolling_energy[2] / rolling_samples[2] > 1000.,
            "Matrix rolling FHSS loss failed to suppress signal or raise receiver noise");

    const auto rejects = [&](const Profile& p, Simulation s) {
        try { (void)simulate(p, key, search, payloads, s, [](SessionUpdate) {}); }
        catch (const std::invalid_argument&) { return true; }
        return false;
    };
    auto invalid = settings;
    invalid.fhss_loss_percent = 100;
    auto off = profile;
    configure_fhss(off, {});
    require(rejects(profile, invalid) && rejects(off, settings), "Matrix accepted invalid FHSS loss settings");
    invalid = settings;
    invalid.data_outages = {{0, 1, 1}};
    require(rejects(profile, invalid), "Matrix combined FHSS loss with ordinary DATA outages");
    invalid = settings;
    invalid.false_admission = FalseAdmissionSimulation{FalseAdmissionStimulus::background, 1.};
    require(rejects(profile, invalid), "Matrix applied FHSS loss to false admissions");
}

void check_fhss_utc_reception(const datapump::matrix::Profile& profile) {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    const auto opening = utc_data_start_at_or_after(UtcTime{std::chrono::seconds{1'800'000'000}}, profile);
    const auto first = utc_transmit_word_address(profile, opening, 0);
    constexpr std::array<std::uint16_t, 2> payloads{173, 991};
    constexpr std::size_t lead = 73;
    Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 0.f, .workers = 2,
        .compute = Compute::cpu, .keep_detector = true, .spread = false, .acquisition_window_samples = 256};
    search.keep_tone_scope = true;
    std::vector<Sample> capture(lead + profile.word_offset(first, 3) + 2048);
    std::mt19937_64 random(8031);
    for (auto& sample : capture) sample = .002f * coherent_fixture_noise(random);
    std::array<Schedule, 2> schedules;
    for (std::size_t i = 0; i < payloads.size(); ++i) {
        schedules[i] = i ? make_schedule(profile, key, utc_transmit_word_address(profile, opening, i)) :
            make_utc_opening_schedule(profile, key, utc_opening_address(opening, profile));
    }
    for (std::size_t i = 0; i < payloads.size(); ++i) {
        const auto word = modulate(profile, schedules[i], payloads[i], 1.f, active_neighbors(schedules, payloads, i));
        const auto offset = profile.word_offset(first, i);
        for (std::size_t n = 0; n < word.size(); ++n) capture[lead + offset + n] += word[n];
    }
    const auto replay = [&](const Profile& receiver_profile) {
        Receiver receiver(receiver_profile, key, search);
        receiver.set_capture_utc(opening - std::chrono::nanoseconds(lead * profile.iq_sample_period_ns()));
        return receiver.push(capture);
    };
    const auto events = replay(profile);
    require(events.size() == 3, "Matrix FHSS did not receive two DATA words and physical quiet");
    for (std::size_t i = 0; i < payloads.size(); ++i) {
        const auto& event = events[i];
        require(event.decision == Decision::data && event.payload == payloads[i] &&
                event.ordinal == utc_transmit_word_address(profile, opening, i),
                "Matrix FHSS lost a scheduled UTC DATA word");
        require(event.scope_tones.size() == schedules[i].tones.size(), "Matrix FHSS scope omitted scored tones");
        bool changed = false;
        const auto first_shift = event.scope_tones.front().hop_shift_hz;
        for (const auto& tone : event.scope_tones) {
            require(tone.slot < schedules[i].tones.size() && tone.hop_shift_hz ==
                    profile.fhss.shifts_hz[schedules[i].tones[tone.slot].fhss_channel],
                    "Matrix FHSS scope reported the wrong RF shift");
            changed |= tone.hop_shift_hz != first_shift;
        }
        require(changed, "Matrix FHSS fixture did not exercise an RF hop");
    }
    require(events.back().decision == Decision::complete &&
            events.back().ordinal == utc_transmit_word_address(profile, opening, payloads.size()) &&
            events.back().scored_through > events[1].scored_through,
            "Matrix FHSS completion did not score the physical quiet slot");
    auto other = profile;
    // Keep the mismatched frequency off the generated channel grid.
    other.fhss.shifts_hz[1] += 250'001.;
    require(replay(other).empty(), "Matrix FHSS admitted a different RF shift list");
}

void matrix_fhss_short_dwell_reception() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const LinkInputs inputs{.transmit_dbm = 10. * std::log10(2.), .path_loss_db = 90.,
        .noise_dbm_hz = -137., .reserve_db = 10., .shift_hz = 14e6,
        .baseband_oscillator = "crystal", .shift_oscillator = "ic-7100",
        .spread = "ft8-disturbed", .fhss = {.mode = FhssMode::fcc, .dwell_ms = 400}};
    const auto plan = plan_link(inputs, Profile{.address_mode = AddressMode::utc}, Waveform::fast_31);
    const auto& profile = plan.profile;
    require(plan.fits && profile.fhss.dwell_ms == 400 && profile.tones_per_hop() == 2 &&
            profile.groups_per_word() == 16 && profile.groups_per_dwell() == 5 &&
            profile.tone_count() == 32 && std::abs(plan.word_seconds - 1.28) < 1.e-9,
            "Matrix 400 ms FHSS did not consume the available tones immediately");

    const auto opening = utc_data_start_at_or_after(UtcTime{1'800'000'000s}, profile);
    const auto schedule = make_utc_opening_schedule(profile, datapump::Crypto::amateur(),
        utc_opening_address(opening, profile));
    const auto pcm = modulate_audio(profile, schedule, 173);
    const auto first = schedule.ordinal;
    require(profile.word_offset(first, 5) == 16 * profile.dwell_samples() &&
            pcm.size() == profile.audio_samples(profile.word_samples(first)),
            "Matrix 400 ms FHSS lost its shared physical dwell calendar");
    for (std::size_t group = 0; group < profile.groups_per_word(); ++group) {
        const auto edge = profile.group_envelope(group, first);
        const auto begin = profile.audio_samples(edge.begin), end = profile.audio_samples(edge.end);
        const auto active = std::ranges::count_if(std::span(pcm).subspan(begin, end - begin),
                                                  [](float sample) { return sample != 0.f; });
        require(active > .99 * (end - begin), "Matrix 400 ms FHSS muted scheduled tones");
    }
    check_fhss_utc_reception(profile);
}

void check_fhss_joined_waveform(const datapump::matrix::Profile& p, const datapump::matrix::Schedule& schedule,
                                std::uint16_t payload, datapump::matrix::DataNeighbors neighbors,
                                std::span<const datapump::matrix::Sample> iq) {
    using namespace datapump::matrix;
    const auto stride = p.address_step();
    const bool join_before = neighbors.previous && p.dwell_phase(schedule.ordinal) != 0;
    const bool join_after = neighbors.next && p.dwell_phase(schedule.ordinal + stride) != 0;
    require(!iq.empty() && std::abs(std::abs(iq.front()) - (join_before ? 1.f : 0.f)) < 1.e-5f &&
            std::abs(std::abs(iq.back()) - (join_after ? 1.f : 0.f)) < 1.e-5f,
            "Matrix FHSS introduced silence at a shared DATA boundary or removed a dwell guard");
    const auto pcm = modulate_audio(p, schedule, payload, 1.f, 0, neighbors);
    AudioWaveform waveform(p, schedule, payload, 1.f, 0, neighbors);
    require(waveform.size_samples() == pcm.size() && pcm.size() == p.audio_samples(iq.size()),
            "Matrix joined FHSS audio length changed");
    for (std::size_t group = 0; group < p.groups_per_word(); ++group) {
        const auto edge = p.group_envelope(group, schedule.ordinal);
        const auto begin = p.audio_samples(edge.begin);
        const auto end = p.audio_samples(edge.end);
        const auto frames = std::span(pcm).subspan(begin, end - begin);
        const auto active = std::ranges::count_if(frames, [](float sample) { return sample != 0.f; });
        require(active > .99 * frames.size(), "Matrix packed word lost scheduled audio inside its envelope");
        const auto fades = p.train_fades(schedule.ordinal, neighbors);
        const auto first = edge.begin + ((edge.ramp_up || (group == 0 && fades.previous)) ? p.ramp_samples() : 0);
        const auto last = edge.end - ((edge.ramp_down || (group + 1 == p.groups_per_word() && fades.next)) ? p.ramp_samples() : 0);
        for (auto sample : iq.subspan(first, last - first))
            require(std::abs(std::norm(sample) - 1.f) < 5.e-5f,
                    "Matrix packed IQ lost full level between adjacent tones");
    }
    std::array<float, 257> chunk{};
    for (const auto offset : {std::size_t{0}, pcm.size() / 2, pcm.size() - chunk.size()}) {
        const auto n = waveform.render(chunk, offset);
        require(n == chunk.size(), "Matrix joined FHSS audio seek returned the wrong length");
        for (std::size_t i = 0; i < n; ++i)
            require(std::abs(chunk[i] - pcm[offset + i]) < 1.e-6f,
                    "Matrix joined FHSS audio changed after a random-access seek");
    }
}

void matrix_fhss_packed_reception() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const LinkInputs inputs{.transmit_dbm = 10. * std::log10(2.), .path_loss_db = 90.,
        .noise_dbm_hz = -137., .reserve_db = 10., .shift_hz = 14e6,
        .baseband_oscillator = "crystal", .shift_oscillator = "ic-7100",
        .spread = "ft8-disturbed", .fhss = {.mode = FhssMode::fcc, .dwell_ms = 4000}};
    const auto plan = plan_link(inputs, Profile{.address_mode = AddressMode::utc}, Waveform::fast_31);
    const auto& p = plan.profile;
    require(plan.fits && p.fhss.dwell_ms == 4000 && p.tones_per_hop() == 8 &&
            p.groups_per_word() == 4 && p.groups_per_dwell() == 15 &&
            p.tone_count() == 32 && p.tone_samples() / p.iq_rate_hz() == .032,
            "Matrix 4 s FHSS did not consume 120 tones per dwell");
    const auto key = datapump::Crypto::amateur();
    const auto opening = utc_data_start_at_or_after(UtcTime{1'800'000'000s}, p);
    const auto first = utc_transmit_word_address(p, opening, 0);
    require(p.dwell_phase(first) == 0 && p.word_offset(first, 15) == 4 * p.dwell_samples(),
            "Matrix packed test lost its 15-word, four-dwell calendar");
    constexpr std::array<std::uint16_t, 6> words{173, 991, 125, 444, 222, 333};
    constexpr std::size_t lead = 73;
    std::vector<Sample> capture(lead + p.word_offset(first, words.size() + 1) + 2048);
    std::vector<Sample> reference(p.word_offset(first, words.size()));
    std::mt19937_64 random(8031);
    for (auto& sample : capture) sample = .002f * coherent_fixture_noise(random);
    std::optional<std::uint64_t> last_dwell;
    std::optional<unsigned> last_channel;
    bool shared = false, hopped = false;
    const auto schedules = reference_train(p, key, words.size(), opening);
    for (std::size_t i = 0; i < words.size(); ++i) {
        const auto address = utc_transmit_word_address(p, opening, i);
        require(address == first + i, "Matrix packed UTC word address did not advance once per word");
        const auto& schedule = schedules[i];
        const auto offset = p.word_offset(first, i);
        for (std::size_t tone = 0; tone < p.tone_count(); ++tone) {
            const auto dwell = (p.dwell_phase(first) + offset + p.tone_offset(tone, address)) / p.dwell_samples();
            const auto channel = schedule.tones[tone].fhss_channel;
            if (last_dwell && *last_dwell == dwell) {
                require(channel == *last_channel, "Matrix packed FHSS changed RF inside a dwell");
                shared |= tone == 0 && i != 0;
            } else {
                hopped |= tone != 0 && last_channel && channel != *last_channel;
            }
            last_dwell = dwell;
            last_channel = channel;
        }
        const auto neighbors = active_neighbors(schedules, words, i);
        const auto word = modulate(p, schedule, words[i], 1.f, neighbors);
        check_fhss_joined_waveform(p, schedule, words[i], neighbors, word);
        require(word.size() == p.word_samples(address) &&
                p.word_index(first, offset) == i &&
                p.word_index(first, offset + word.size() - 1) == i,
                "Matrix packed word length or inverse calendar changed");
        std::copy(word.begin(), word.end(), reference.begin() + offset);
        for (std::size_t n = 0; n < word.size(); ++n) capture[lead + offset + n] += word[n];
    }
    require(shared && hopped, "Matrix packed fixture did not share and change physical dwells");
    Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 0.f, .workers = 2,
        .compute = Compute::cpu, .keep_detector = true, .spread = false, .acquisition_window_samples = 256};
    const auto replay = [&](const Profile& profile, const datapump::Crypto& rx_key, std::size_t skip) {
        const auto offset = p.word_offset(first, skip);
        Receiver receiver(profile, rx_key, search);
        receiver.set_capture_utc(opening + std::chrono::nanoseconds((std::int64_t(offset) - std::int64_t(lead)) *
                                                                   p.iq_sample_period_ns()));
        return receiver.push(std::span<const Sample>(capture).subspan(offset));
    };
    const auto events = replay(p, key, 0);
    require(events.size() == words.size() + 1, "Matrix packed replay lost DATA or quiet");
    for (std::size_t i = 0; i < words.size(); ++i)
        require(events[i].decision == Decision::data && events[i].payload == words[i] &&
                events[i].ordinal == utc_transmit_word_address(p, opening, i),
                "Matrix packed replay lost a keyed UTC word");
    require(events.back().decision == Decision::complete &&
            events.back().ordinal == utc_transmit_word_address(p, opening, words.size()) &&
            events.back().scored_through > events[words.size() - 1].scored_through,
            "Matrix packed replay did not score physical quiet");
    const auto joined = replay(p, key, 2);
    require(std::ranges::any_of(joined, [&](const Receipt& r) {
                return r.decision == Decision::data && r.payload == words[2] &&
                       r.ordinal == utc_transmit_word_address(p, opening, 2);
            }) && !joined.empty() && joined.back().decision == Decision::complete,
            "Matrix packed receiver could not join inside a dwell");
    auto mismatched = p;
    mismatched.fhss.shifts_hz[1] += 250'001.;
    require(replay(mismatched, key, 0).empty(), "Matrix packed receiver admitted a mismatched RF list");
    const auto wrong_key = datapump::Crypto::temporary();
    require(replay(p, wrong_key, 0).empty(), "Matrix packed receiver admitted a wrong key");

    // Exercise the real simulator with loss enabled. Select a deterministic
    // fixture whose first two physical dwells are unobstructed.
    std::uint64_t seed = 218;
    for (; seed < 234; ++seed) {
        detail::FhssLossPlan fixture(p, words, 1, seed, first);
        detail::FhssLossPlan::Reader loss(fixture);
        if (loss.at(0.) == detail::FhssLoss::none &&
            loss.at(double(p.dwell_samples())) == detail::FhssLoss::none) break;
    }
    require(seed < 234, "Matrix packed simulation could not select an unobstructed fixture");
    Simulation settings{.channel = Channel::flat, .block_en0_db = 80., .carrier_hz = 0.,
        .drift_hz_per_second = 0., .clock_ppm = 0., .arrival_seconds = 0., .delay_ms = 0.,
        .spread_hz = 0., .scheduled_data_utc = opening};
    settings.fhss_loss_percent = 1;
    settings.fhss_loss_fixture_seed = seed;
    std::vector<Receipt> received;
    std::optional<SimulationFhssLossReport> loss_report;
    std::size_t compared = 0;
    float max_error = 0.f;
    (void)simulate(p, key, search, words, settings, [&](SessionUpdate update) {
        if (update.fhss_loss) loss_report = update.fhss_loss;
        for (auto& receipt : update.receipts) received.push_back(std::move(receipt));
    }, {}, [&](CaptureRow row) {
        if (row.first_sample >= reference.size()) return;
        const auto count = std::min(row.sample_count, reference.size() - std::size_t(row.first_sample));
        for (std::size_t i = 0; i < count; ++i)
            max_error = std::max(max_error, std::abs(row.iq[i] - reference[row.first_sample + i]));
        compared += count;
    });
    require(compared == reference.size() && max_error < 1.e-5f,
            "Matrix packed simulator differs from joined native IQ at a word boundary");
    require(loss_report && loss_report->transmitted_dwells == 2 &&
            !loss_report->attenuated_dwells && !loss_report->noisy_dwells,
            "Matrix packed simulator counted words as transmitted dwells");
    require(received.size() == words.size() + 1, "Matrix packed simulator lost DATA or quiet");
    for (std::size_t i = 0; i < words.size(); ++i)
        require(received[i].decision == Decision::data && received[i].payload == words[i] &&
                received[i].ordinal == utc_transmit_word_address(p, opening, i),
                "Matrix packed simulator lost a keyed UTC word");
    require(received.back().decision == Decision::complete &&
            received.back().ordinal == utc_transmit_word_address(p, opening, words.size()) &&
            received.back().scored_through > received[words.size() - 1].scored_through,
            "Matrix packed simulator did not score physical quiet");

    // A delayed copy crosses the joined word boundary through the channel.
    auto delayed = settings;
    delayed.channel = Channel::two_ray;
    delayed.delay_ms = 1.5;
    delayed.fhss_loss_percent = 0;
    received.clear();
    const auto one_dwell = std::span<const std::uint16_t>(words).first(3);
    (void)simulate(p, key, search, one_dwell, delayed, [&](SessionUpdate update) {
        for (auto& receipt : update.receipts) received.push_back(std::move(receipt));
    });
    require(received.size() == one_dwell.size() + 1 && received.back().decision == Decision::complete,
            "Matrix delayed packed FHSS lost DATA or physical quiet");
    for (std::size_t i = 0; i < one_dwell.size(); ++i)
        require(received[i].decision == Decision::data && received[i].payload == one_dwell[i] &&
                received[i].ordinal == utc_transmit_word_address(p, opening, i),
                "Matrix delayed packed FHSS lost a joined UTC word");
}

void matrix_fhss_packed_loss() {
    using namespace datapump::matrix;
    using detail::FhssLoss;
    Profile p{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    configure_fhss(p, Fhss{.mode = FhssMode::list, .dwell_ms = 4000,
        .shifts_hz = {14e6, 14.01e6, 14.02e6}});
    require(p.packed() && p.fractional_dwell(), "Matrix packed loss fixture has no shared dwells");
    // A quiet interval longer than one physical dwell separates DATA trains.
    constexpr std::uint64_t first = 1001;
    std::vector<std::uint16_t> words(24, 173);
    std::fill(words.begin() + 4, words.begin() + 10, quiet_transmit_slot);
    detail::FhssLossPlan plan(p, words, 50, 218, first);
    detail::FhssLossPlan::Reader reader(plan);
    const auto report = plan.report();
    std::uint64_t count = 0, attenuated = 0, noisy = 0;
    std::optional<std::uint64_t> previous_dwell;
    FhssLoss previous_loss = FhssLoss::none;
    for (std::size_t i = 0; i < words.size(); ++i) {
        const auto offset = p.word_offset(first, i);
        for (std::size_t tone = 0; tone < p.tone_count(); ++tone) {
            const auto sample = offset + p.tone_offset(tone, first + i * p.address_step());
            const auto dwell = (p.dwell_phase(first) + sample) / p.dwell_samples();
            const auto obstruction = reader.at(double(sample));
            require(obstruction == reader.at(double(sample + p.tone_samples() - 1)),
                    "Matrix packed FHSS changed loss within a tone");
            if (words[i] == quiet_transmit_slot) {
                require(obstruction == FhssLoss::none, "Matrix packed FHSS applied loss to scored quiet");
            } else if (previous_dwell && *previous_dwell == dwell) {
                require(obstruction == previous_loss, "Matrix packed words received independent dwell loss");
            } else {
                ++count;
                attenuated += obstruction == FhssLoss::attenuated;
                noisy += obstruction == FhssLoss::noisy;
                previous_dwell = dwell;
                previous_loss = obstruction;
            }
        }
    }
    require(report.transmitted_dwells == count && report.attenuated_dwells == attenuated &&
            report.noisy_dwells == noisy && reader.at(double(p.word_offset(first, words.size()))) == FhssLoss::none,
            "Matrix packed FHSS loss counted words instead of transmitted dwells");

}

void matrix_fhss_fractional_dwell() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    constexpr std::array<std::uint16_t, 6> words{173, 991, 125, 444, 222, 333};
    const auto key = datapump::Crypto::amateur();
    for (const auto dwell : {1000u, 2000u}) {
        const LinkInputs inputs{.transmit_dbm = 10. * std::log10(2.), .path_loss_db = 90.,
            .noise_dbm_hz = -137., .reserve_db = 10., .shift_hz = 14e6,
            .baseband_oscillator = "crystal", .shift_oscillator = "ic-7100",
            .spread = "ft8-disturbed", .fhss = {.mode = FhssMode::fcc, .dwell_ms = dwell}};
        const auto plan = plan_link(inputs, Profile{.address_mode = AddressMode::utc}, Waveform::fast_31);
        const auto& p = plan.profile;
        require(plan.fits && p.packed() && p.tones_per_hop() == (dwell == 1000 ? 2u : 1u) &&
                p.groups_per_word() == (dwell == 1000 ? 16u : 32u) &&
                p.groups_per_dwell() == (dwell == 1000 ? 13u : 57u),
                "Matrix fractional FHSS geometry changed");
        const auto opening = utc_data_start_at_or_after(UtcTime{1'800'000'000s}, p);
        const auto first = utc_transmit_word_address(p, opening, 0);
        require(p.dwell_phase(first) == 0 && p.dwell_phase(first + 1) != 0,
                "Matrix fractional FHSS fixture did not start at a dwell boundary");
        constexpr std::size_t lead = 73;
        std::vector<Sample> capture(lead + p.word_offset(first, words.size() + 1) + 2048);
        std::mt19937_64 random(8031);
        for (auto& sample : capture) sample = .002f * coherent_fixture_noise(random);
        detail::FhssLossPlan loss_plan(p, words, 50, 218, first);
        detail::FhssLossPlan::Reader loss(loss_plan);
        const auto report = loss_plan.report();
        std::optional<std::uint64_t> last_dwell;
        std::optional<unsigned> last_channel;
        detail::FhssLoss last_loss = detail::FhssLoss::none;
        std::uint64_t dwells = 0, attenuated = 0, noisy = 0;
        bool shared_across_words = false, crossed_within_word = false;
        const auto schedules = reference_train(p, key, words.size(), opening);
        for (std::size_t i = 0; i < words.size(); ++i) {
            const auto address = utc_transmit_word_address(p, opening, i);
            require(address == first + i, "Matrix fractional FHSS UTC address skipped a word");
            const auto& schedule = schedules[i];
            const auto offset = p.word_offset(first, i);
            const auto neighbors = active_neighbors(schedules, words, i);
            const auto iq = modulate(p, schedule, words[i], 1.f, neighbors);
            check_fhss_joined_waveform(p, schedule, words[i], neighbors, iq);
            require(iq.size() == p.word_samples(address) && p.word_index(first, offset) == i &&
                    p.word_index(first, offset + iq.size() - 1) == i,
                    "Matrix fractional FHSS inverse word clock changed");
            std::optional<std::uint64_t> word_first_dwell;
            for (std::size_t tone = 0; tone < p.tone_count(); ++tone) {
                const auto local = p.tone_offset(tone, address);
                const auto physical = (p.dwell_phase(first) + offset + local) / p.dwell_samples();
                const auto channel = schedule.tones[tone].fhss_channel;
                const auto obstruction = loss.at(double(offset + local));
                if (!word_first_dwell) word_first_dwell = physical;
                crossed_within_word |= physical != *word_first_dwell;
                if (last_dwell && *last_dwell == physical) {
                    require(channel == *last_channel && obstruction == last_loss,
                            "Matrix fractional FHSS changed RF shift or loss inside a dwell");
                    shared_across_words |= tone == 0 && i != 0;
                } else {
                    ++dwells;
                    attenuated += obstruction == detail::FhssLoss::attenuated;
                    noisy += obstruction == detail::FhssLoss::noisy;
                }
                last_dwell = physical;
                last_channel = channel;
                last_loss = obstruction;
            }
            std::copy(iq.begin(), iq.end(), capture.begin() + lead + offset);
        }
        require(shared_across_words && crossed_within_word && report.transmitted_dwells == dwells &&
                report.attenuated_dwells == attenuated && report.noisy_dwells == noisy,
                "Matrix fractional FHSS did not share or count physical dwells");
        Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 0.f, .workers = 2,
            .compute = Compute::cpu, .keep_detector = false, .spread = false, .acquisition_window_samples = 256};
        const auto replay = [&](std::size_t skip) {
            const auto offset = p.word_offset(first, skip);
            Receiver receiver(p, key, search);
            receiver.set_capture_utc(opening + std::chrono::nanoseconds(
                (std::int64_t(offset) - std::int64_t(lead)) * p.iq_sample_period_ns()));
            return receiver.push(std::span<const Sample>(capture).subspan(offset));
        };
        const auto events = replay(0);
        require(events.size() == words.size() + 1, "Matrix fractional FHSS lost DATA or quiet");
        for (std::size_t i = 0; i < words.size(); ++i)
            require(events[i].decision == Decision::data && events[i].payload == words[i] &&
                    events[i].ordinal == utc_transmit_word_address(p, opening, i),
                    "Matrix fractional FHSS lost a keyed UTC word");
        require(events.back().decision == Decision::complete &&
                events.back().ordinal == utc_transmit_word_address(p, opening, words.size()) &&
                events.back().scored_through > events[words.size() - 1].scored_through,
                "Matrix fractional FHSS did not score physical quiet");
        const auto joined = replay(1);
        require(std::ranges::any_of(joined, [&](const Receipt& receipt) {
                    return receipt.decision == Decision::data && receipt.payload == words[1] &&
                           receipt.ordinal == utc_transmit_word_address(p, opening, 1);
                }) && !joined.empty() && joined.back().decision == Decision::complete,
                "Matrix fractional FHSS could not join inside a dwell");
    }
}

void matrix_fhss_sampled_oscillators() {
    using namespace datapump::matrix;
    constexpr double tau = 2 * std::numbers::pi;
    constexpr std::array<std::uint16_t, 8> words{173, 991, 125, 444, 222, 333, 19, 712};
    const auto key = datapump::Crypto::amateur();
    // Compare the actual post-channel samples with the keyed transmitted
    // waveform. The short IQ snapshots are sufficient to measure phase slope
    // and extrapolate phase to each physical dwell boundary.
    enum class Stress { independent, intermediate, shared, tuned, restart };
    const auto capture = [&](bool hopping, bool declared, std::uint64_t seed, Stress stress = Stress::independent) {
        Profile p{.copies = 1, .waveform = Waveform::fast_31};
        if (hopping) configure_fhss(p, Fhss{.mode = FhssMode::list, .dwell_ms = 1000,
                                           .shifts_hz = {14e6, 28e6}});
        Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 31.25f,
            .workers = 1, .compute = Compute::cpu, .keep_detector = false, .spread = false,
            .acquisition_window_samples = 0};
        Simulation sim{.channel = Channel::flat, .block_en0_db = 100., .seed = seed,
            .carrier_hz = 0., .drift_hz_per_second = 0., .clock_ppm = 0.,
            .arrival_seconds = 0., .delay_ms = 0., .spread_hz = 0.};
        if (declared) sim.oscillators = SimulationOscillators{
            .rf_bound_ppm = .8, .shift_hz = 28e6, .wander = false};
        if (stress == Stress::intermediate) {
            sim.oscillators->shift_hz = 29e6;
            sim.oscillators->fhss_correction_hz = 1e6;
            sim.oscillators->fhss_if_hz = 18e6;
            sim.oscillators->fhss_if_error_hz = 2.;
        } else if (stress == Stress::shared) {
            sim.oscillators->clock_bound_ppm = .8;
            sim.oscillators->shared_reference = true;
        } else if (stress == Stress::tuned) {
            sim.oscillators->tuned_rf_error_hz = 4.;
        } else if (stress == Stress::restart) {
            sim.radio_restart = SimulationRadioRestart{.start_seconds = .9, .duration_seconds = .2,
                .before_fraction = -.5, .after_fraction = .5};
        }
        const auto schedules = reference_train(p, key, words.size());
        std::vector<Sample> tx(p.word_offset(0, words.size()));
        for (std::size_t w = 0; w < words.size(); ++w) {
            const auto begin = p.word_offset(0, w);
            const auto length = p.word_samples(w * p.address_step());
            modulate_into(p, schedules[w], words[w],
                          std::span(tx).subspan(begin, length), 1.f, active_neighbors(schedules, words, w));
        }
        struct Dwell {
            double dial = 0., slope = 0.;
            std::uint64_t first = 0;
            std::complex<double> phase{}, differences{};
            std::size_t pairs = 0;
            std::vector<std::pair<std::uint64_t, std::complex<double>>> samples;
        };
        std::vector<Dwell> dwells(hopping ? 2 + tx.size() / p.dwell_samples() : 1);
        if (hopping) {
            for (std::size_t w = 0; w < words.size(); ++w) {
                const auto ordinal = w * p.address_step();
                const auto count = 1 + (p.dwell_phase(ordinal) + p.word_samples(ordinal) - 1) / p.dwell_samples();
                const auto shifts = fhss_shifts(p, key, ordinal, {}, 0, count);
                for (std::size_t h = 0; h < count; ++h) {
                    const auto dwell = (p.dwell_phase(0) + p.word_offset(0, w)) /
                                       p.dwell_samples() + h;
                    require(dwell < dwells.size(), "FHSS sample fixture exceeded its dwell table");
                    if (dwells[dwell].dial)
                        require(dwells[dwell].dial == shifts[h], "FHSS fixture changed dial inside a shared dwell");
                    dwells[dwell].dial = shifts[h];
                }
            }
        }
        std::optional<SimulationOscillatorReport> report;
        (void)simulate(p, key, search, words, sim, [&](SessionUpdate update) {
            if (update.oscillators) report = update.oscillators;
        }, {}, {}, {}, [&](CaptureRow row) {
            constexpr std::size_t lag = 128;
            std::array<std::complex<double>, cell_samples> phases{};
            std::array<std::optional<std::size_t>, cell_samples> indices{};
            for (std::size_t i = 0; i < row.sample_count; ++i) {
                const auto n = row.first_sample + i;
                if (n >= tx.size() || std::norm(tx[n]) < .8f) continue;
                // There is no phase to measure while the radio is muted.
                if (const auto& outage = sim.radio_restart; outage &&
                    n >= std::ceil(outage->start_seconds * p.iq_rate_hz()) &&
                    n < std::ceil((outage->start_seconds + outage->duration_seconds) * p.iq_rate_hz())) continue;
                const auto d = hopping ? (p.dwell_phase(0) + n) / p.dwell_samples() : 0;
                if (d >= dwells.size()) continue;
                auto& dwell = dwells[d];
                const auto phase = std::complex<double>(row.iq[i]) / std::complex<double>(tx[n]);
                if (i >= lag && indices[i - lag] && *indices[i - lag] == d) {
                    dwell.differences += phase * std::conj(phases[i - lag]);
                    ++dwell.pairs;
                }
                phases[i] = phase;
                indices[i] = d;
                dwell.samples.emplace_back(n, phase);
            }
        });
        if (declared) require(report.has_value(), "FHSS sample fixture lost its oscillator report");
        for (auto& dwell : dwells) {
            if (!dwell.pairs) continue;
            dwell.slope = std::arg(dwell.differences) * p.iq_rate_hz() / (tau * 128.);
            dwell.first = dwell.samples.front().first;
            // Use the lag estimate to unwrap, then fit all the samples.
            // A lag-only estimate is noisy for short partial dwells.
            double t_sum = 0., tt_sum = 0., r_sum = 0., tr_sum = 0.;
            const auto anchor = dwell.samples.front().second;
            for (const auto& [n, phase] : dwell.samples) {
                const double t = double(n - dwell.first) / p.iq_rate_hz();
                const double residual = std::arg(phase * std::conj(anchor) * std::polar(1., -tau * dwell.slope * t));
                t_sum += t;
                tt_sum += t * t;
                r_sum += residual;
                tr_sum += t * residual;
            }
            const double count = double(dwell.samples.size());
            const double delta = (count * tr_sum - t_sum * r_sum) / (count * tt_sum - t_sum * t_sum);
            dwell.slope += delta / tau;
            dwell.phase = anchor * std::polar(1., (r_sum - delta * t_sum) / count);
            dwell.samples.clear();
        }
        return std::tuple{std::move(dwells), report, p.dwell_samples(), p.dwell_phase(0), p.iq_rate_hz()};
    };
    const auto [fixed, fixed_report, dwell_samples, initial_phase, fixed_rate] = capture(false, false, 19);
    require(fixed[0].pairs > 100 && std::abs(fixed[0].slope) < .001 &&
            std::abs(std::arg(fixed[0].phase)) < .01,
            "Non-hopping simulation changed the fixed waveform");
    for (const bool declared : {false, true}) {
        const auto [dwells, report, length, start, rate] = capture(true, declared, 20);
        const auto [repeat, repeat_report, repeat_length, repeat_start, repeat_rate] = capture(true, declared, 20);
        require(length == repeat_length && start == repeat_start && dwells.size() == repeat.size(),
                "FHSS sample fixture changed its calendar");
        unsigned changed = 0, repeated = 0, jumps = 0, measured = 0;
        bool low_dial = false, high_dial = false;
        std::optional<double> fraction;
        for (std::size_t d = 0; d < dwells.size(); ++d) {
            const auto& now = dwells[d];
            if (now.pairs < 100) continue;
            ++measured;
            low_dial |= now.dial == 14e6;
            high_dial |= now.dial == 28e6;
            if (declared) {
                const double ratio = now.slope / now.dial;
                require(std::abs(ratio) > 1.e-9 && std::abs(ratio) <= .80001e-6,
                        "FHSS RF error was absent or exceeded its fractional bound");
                if (!fraction) fraction = ratio;
                require(std::abs(ratio - *fraction) < 1.e-10,
                        "FHSS RF error did not follow the actual dial");
            } else require(std::abs(now.slope) < .001, "Undeclared FHSS introduced a frequency error");
            require(std::abs(std::arg(now.phase * std::conj(repeat[d].phase))) < .01,
                    "FHSS phase was not reproducible from its seed");
            if (!d || dwells[d - 1].pairs < 100) continue;
            const auto& before = dwells[d - 1];
            const auto boundary = d * length - start;
            // Extrapolate both measured phases to the common boundary.
            const auto at_boundary = [&](const auto& x) {
                return x.phase * std::polar(1., tau * x.slope *
                    (double(boundary) - double(x.first)) / rate);
            };
            const auto jump = std::abs(std::arg(at_boundary(now) * std::conj(at_boundary(before))));
            if (now.dial == before.dial) {
                ++repeated;
                require(jump < .01, "FHSS reset phase on an unchanged dial");
            } else {
                ++changed;
                jumps += jump > .1;
            }
        }
        require(measured >= 5 && low_dial && high_dial && changed && repeated && jumps,
                "FHSS sample fixture did not exercise changes, repeats and phase resets");
        if (declared)
            require(report && report->carrier_ranges_are_bounds && report->fhss_retunes == changed,
                    "FHSS oscillator report omitted actual retunes");
    }

    // The IF remains fixed while the converter changes. Its independent
    // contribution and the dial correction must survive the hop scaling.
    bool positive = false, negative = false;
    for (std::uint64_t seed = 20; seed < 52 && !(positive && negative); ++seed) {
        const auto [dwells, report, length, start, rate] = capture(true, true, seed, Stress::intermediate);
        std::optional<double> scale;
        bool low = false, high = false;
        for (const auto& dwell : dwells) {
            if (dwell.pairs < 100) continue;
            low |= dwell.dial == 14e6;
            high |= dwell.dial == 28e6;
            // The low dial is below the IF. Its converter term changes sign.
            const double bound = (23.2 - 2.) * (dwell.dial + 1e6 - 18e6) / 11e6 + 2.;
            const double observed = dwell.slope / bound;
            require(std::abs(observed) <= 1.00001, "FHSS IF error exceeded its declared bound");
            if (!scale) scale = observed;
            require(std::abs(observed - *scale) < 5.e-5, "FHSS IF and converter scaled incorrectly");
        }
        require(scale && low && high && report && report->carrier_ranges_are_bounds,
                "FHSS IF sample fixture missed a dial");
        positive |= *scale > .01;
        negative |= *scale < -.01;
    }
    require(positive && negative, "FHSS IF fixture did not exercise both oscillator error signs");
    for (auto stress : {Stress::shared, Stress::tuned, Stress::restart}) {
        const auto [dwells, report, length, start, rate] = capture(true, true, 20, stress);
        require(report && !start && dwells.size() > 2, "FHSS oscillator stress lost its calendar");
        const auto full = std::abs(report->maximum_rf_hz) > std::abs(report->minimum_rf_hz) ?
            report->maximum_rf_hz : report->minimum_rf_hz;
        if (stress == Stress::tuned)
            require(std::abs(full) <= 4. && std::abs(full) > .01, "FHSS tuned residual left its envelope");
        if (stress == Stress::restart) {
            const auto& restart = report->radio_restart;
            require(restart && restart->rf_before_hz && restart->rf_after_hz &&
                    std::abs(*restart->rf_before_hz + .4e-6 * dwells[0].dial) < 1.e-7 &&
                    std::abs(*restart->rf_after_hz - .4e-6 * dwells[1].dial) < 1.e-7,
                    "Matrix radio restart reported envelope offsets instead of active dial errors");
        }
        for (const auto& dwell : dwells) {
            if (dwell.pairs < 100) continue;
            const double fraction = stress == Stress::shared ? report->maximum_clock_ppm * 1.e-6 :
                stress == Stress::restart ? (dwell.first < length ? -.4e-6 : .4e-6) : full / 28e6;
            // The shared reference also moves the individual audio tones.
            require(std::abs(dwell.slope - fraction * dwell.dial) < (stress == Stress::shared ? .02 : .001),
                    "Matrix shared, tuned or restarted RF offset lost its hop scaling");
        }
    }
}

void matrix_fhss_delayed_retune() {
    using namespace datapump::matrix;
    using Complex = std::complex<double>;
    const auto key = datapump::Crypto::amateur();
    Profile p{.copies = 1, .waveform = Waveform::fast_31};
    configure_fhss(p, Fhss{.mode = FhssMode::list, .dwell_ms = 1000, .shifts_hz = {14e6, 28e6}});
    constexpr std::array<std::uint16_t, 3> data{173, 991, 125};
    const auto edge = p.dwell_samples() - p.dwell_phase(0);
    const auto delay = p.dwell_samples() / 4;
    Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 31.25f,
        .workers = 1, .compute = Compute::cpu, .keep_detector = false, .spread = false,
        .acquisition_window_samples = 0};
    std::vector<Complex> tx(2 * edge), flat(tx.size()), rays(tx.size());
    const auto save = [](auto& buffer) {
        return [&buffer](CaptureRow row) {
            for (std::size_t i = 0; i < row.sample_count && row.first_sample + i < buffer.size(); ++i)
                buffer[row.first_sample + i] = row.iq[i];
        };
    };
    Simulation simulation{.channel = Channel::flat, .block_en0_db = 100., .seed = 19,
        .carrier_hz = 0., .drift_hz_per_second = 0., .clock_ppm = 0.,
        .arrival_seconds = 0., .delay_ms = 0., .spread_hz = 0.};
    (void)simulate(p, key, search, data, simulation, [](SessionUpdate) {}, {}, save(tx), {}, save(flat));
    simulation.channel = Channel::bounded_rays;
    simulation.delay_ms = 250.;
    (void)simulate(p, key, search, data, simulation, [](SessionUpdate) {}, {}, {}, {}, save(rays));

    // Subtract the direct path. Relative to the earlier flat capture,
    // the delayed ray contains just the new RX phase until the new TX
    // phase arrives. After the delay it again has its original phase.
    std::array<Complex, 3> echo{};
    std::array<Complex, 2> direct{};
    for (auto i = edge - delay; i < edge + 2 * delay; ++i) {
        if (std::norm(tx[i]) < .8 || std::norm(tx[i - delay]) < .8) continue;
        const unsigned region = i < edge ? 0 : i < edge + delay ? 1 : 2;
        echo[region] += (std::numbers::sqrt2 * rays[i] - flat[i]) / flat[i - delay];
        direct[i >= edge] += flat[i] / tx[i];
    }
    const auto rx = echo[1] * std::conj(echo[0]);
    const auto both = direct[1] * std::conj(direct[0]);
    require(std::ranges::all_of(echo, [](Complex z) { return std::abs(z) > 100.; }) &&
            std::abs(std::arg(echo[2] * std::conj(echo[0]))) < .01 &&
            std::abs(std::arg(rx)) > .1 && std::abs(std::arg(both * std::conj(rx))) > .1,
            "Matrix delayed FHSS path lost the separate TX and RX phase changes");
}

void matrix_fhss_carrier_phase() {
    using namespace datapump::matrix;
    using namespace datapump::matrix::detail;
    const auto key = datapump::Crypto::amateur();
    // Populate only the keyed projections. At the longest window the
    // correct word has one independently phased sum per RF run. Choose
    // the power so the active support bound is exactly 2.25 * 4.
    for (const auto ms : {400u, 1000u, 2000u}) {
        Profile p{.copies = 1, .waveform = ms == 400 ? Waveform::standard : Waveform::fast_31};
        configure_fhss(p, Fhss{.mode = FhssMode::list, .dwell_ms = ms,
                              .shifts_hz = {14e6, 14.01e6}});
        const auto q = unsigned(p.tones_per_hop());
        for (const unsigned ordinal : {0u, 1u, unsigned(p.groups_per_dwell() - 1)}) {
            const auto schedule = make_schedule(p, key, ordinal);
            const auto& tones = schedule.tones;
            const auto word = 173u ^ schedule.word_mask;
            unsigned runs = 0, longest = 0, first = 0;
            for (unsigned i = 0; i < tones.size(); ++i) {
                if (!i || tones[i].fhss_channel != tones[i - 1].fhss_channel) {
                    first = i;
                    ++runs;
                }
                longest = std::max(longest, i + 1 - first);
                require(tones[i].phase_group_offset + i % q * p.tone_samples() ==
                        p.tone_offset(i, ordinal) - p.tone_offset(first, ordinal),
                        "Matrix FHSS phase clock lost a gap or crossed a change in RF");
            }
            if (ms == 400)
                require(q == 2 && longest >= q, "Matrix fixture lost its coherent RF groups");
            const double power = (runs + 4. * std::sqrt(runs)) / tones.size();
            const std::vector<float> gains(tones.size() * projection_bins, 1.f);
            for (const auto [shift, residual] : {std::pair{1, 0.}, std::pair{-3, .173}}) {
                const Hypothesis h{0, 0, shift};
                const PhaseTrial trial{residual, 0., q};
                std::vector<Sample> spectra(gains.size());
                double excess = tones.size() * (power - (1. - std::exp(-8.)));
                double variance = tones.size();
                constexpr double doppler = .5;
                for (unsigned i = 0; i < tones.size(); ++i) {
                    const auto& tone = tones[i];
                    if (!i || tone.fhss_channel != tones[i - 1].fhss_channel) first = i;
                    const auto onset = p.tone_offset(i, ordinal);
                    const auto bin = unsigned(2 * (first_bin + tone.position[word]) + shift) % projection_bins;
                    const auto cycles = (shift / double(projection_bins) + residual / sample_rate) * onset +
                        tone.phase_quarters * .25 + first * .137;
                    spectra[i * projection_bins + bin] = Sample(std::polar(std::sqrt(power),
                        2 * std::numbers::pi * cycles));
                    for (unsigned lag = 1; lag <= std::min(8u, i - first); ++lag) {
                        const double dt = double(onset - p.tone_offset(i - lag, ordinal)) / p.iq_rate();
                        const double x = std::numbers::pi * doppler * dt;
                        const double weight = (1. - lag / 9.) * std::exp(-.5 * x * x);
                        excess += 2. * power * weight;
                        variance += 2. * weight * weight;
                    }
                }
                const auto direct = score_coherent(spectra, h, tones, p.tone_samples(), trial);
                const auto gathered = gather_coherent(spectra, h, tones, p.tone_samples(), q, gains);
                const auto reused = score_coherent(spectra, h, tones, p.tone_samples(), trial, gains, {}, &gathered);
                for (const auto& result : {direct, reused})
                    require(result.window == longest && result.word == word && std::abs(result.score - 9.) < 1.e-4,
                            "Matrix FHSS lost coherent support across a same-frequency gap");
                const StatisticalModel model(double(p.tone_samples()) / p.iq_rate(), 0., doppler);
                const auto evidence = model.score(spectra, h, tones, p.tone_samples(), trial);
                require(evidence.word == word && std::abs(evidence.score - excess / std::sqrt(variance)) < 1.e-4,
                        "Matrix FHSS covariance lost physical phase or gap timing");
                if (ms == 2000 && runs == 1) {
                    // A real phase disturbance can still occur on a fixed dial.
                    const auto half = unsigned(tones.size() / 2);
                    for (auto& z : std::span(spectra).subspan(half * projection_bins)) z = -z;
                    const auto interrupted = score_coherent(spectra, h, tones, p.tone_samples(), trial);
                    require(interrupted.word == word && interrupted.window == half &&
                            std::abs(interrupted.score - 2.25 * 3. / std::sqrt(2.)) < 1.e-4,
                            "Matrix FHSS lost its shorter coherent windows after a phase disturbance");
                }
            }
        }
    }

    // A near-threshold native replay. The first address stays on one
    // frequency. The second crosses a real RF change and receives a
    // half-turn on return. Both must close on the following quiet word.
    Profile p{.copies = 1, .waveform = Waveform::fast_31};
    configure_fhss(p, Fhss{.mode = FhssMode::fcc, .dwell_ms = 2000});
    for (unsigned ordinal : {0u, 1u}) {
        const auto schedule = make_schedule(p, key, ordinal);
        const auto source = modulate(p, schedule, 173);
        const float amplitude = std::sqrt(std::pow(10., 1.4) / p.data_energy_samples());
        std::size_t split = 0;
        for (std::size_t i = 1; i < schedule.tones.size(); ++i)
            if (schedule.tones[i].fhss_channel != schedule.tones[i - 1].fhss_channel) {
                split = i;
                break;
            }
        require(bool(split) == bool(ordinal), "Matrix FHSS phase replay did not exercise the expected RF runs");
        const auto boundary = split ? p.tone_offset(split, ordinal) : source.size();
        const auto longest = split ? std::max(split, schedule.tones.size() - split) : schedule.tones.size();
        // Use the full original Gaussian bank. The two calendars place
        // the keyed tones on different samples of the same noise draw.
        unsigned recovered = 0;
        for (unsigned seed = 8031; seed <= 8062; ++seed) {
            std::vector<Sample> capture(p.word_offset(ordinal, 2) + 16);
            std::mt19937_64 random(seed);
            for (auto& z : capture) z = coherent_fixture_noise(random);
            auto control = capture;
            for (std::size_t i = 0; i < source.size(); ++i) {
                const auto gain = ordinal && i >= boundary ? -amplitude : amplitude;
                capture[i] += gain * source[i] * Sample(std::polar(1., 2 * std::numbers::pi * i / projection_bins));
            }
            Search search{.first_ordinal = ordinal, .ordinal_count = 1, .quiet_slots = 1,
                .carrier_radius_hz = 3.125f, .workers = 1, .compute = Compute::cpu, .keep_detector = false,
                .spread = false, .configured_start = true};
            Receiver receiver(p, key, search);
            const auto events = receiver.push(capture);
            require(std::ranges::none_of(events, [](const Receipt& event) {
                return event.decision == Decision::data && event.payload != 173;
            }), "Matrix FHSS phase-aware replay admitted an incorrect word");
            if (!events.empty() && events.front().decision == Decision::data) {
                require(events.size() == 2 && events.front().coherent_window == longest &&
                        events.back().decision == Decision::complete,
                        "Matrix FHSS phase-aware replay lost its coherent window or physical quiet");
                ++recovered;
            }
            search.diffuse_covariance_hz = .5f;
            const auto wrong = key.confidentiality_child(std::array<std::uint8_t, 1>{1});
            const auto rejects = [&](const datapump::Crypto& receive_key) {
                Receiver rx(p, receive_key, search);
                return std::ranges::none_of(rx.push(control), [](const Receipt& r) {
                    return r.decision == Decision::data;
                });
            };
            require(rejects(key), "Matrix FHSS admitted noise on a shared frequency");
            for (std::size_t i = 0; i < source.size(); ++i)
                control[i] += 31.622777f * (capture[i] - control[i]); // 30 dB stronger
            require(rejects(wrong), "Matrix FHSS admitted strong wrong-key DATA on a shared frequency");
            Receiver matched(p, key, search);
            const auto strong = matched.push(control);
            require(strong.size() == 2 && strong.front().decision == Decision::data &&
                    strong.front().payload == 173 && strong.back().decision == Decision::complete,
                    "Matrix FHSS lost matched DATA in the strong wrong-key control");
        }
        require(recovered > 0, "Matrix FHSS phase-aware replay lost all weak DATA");
    }
}

void matrix_fhss_packed_utc_stride() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const LinkInputs inputs{.transmit_dbm = 10. * std::log10(2.), .path_loss_db = 110.,
        .noise_dbm_hz = -137., .reserve_db = 10., .shift_hz = 14e6,
        .baseband_oscillator = "crystal", .shift_oscillator = "ic-7100",
        .spread = "ft8-disturbed", .fhss = {.mode = FhssMode::fcc}};
    const auto plan = plan_link(inputs, Profile{.address_mode = AddressMode::utc}, Waveform::standard);
    require(plan.fits && plan.profile.fhss.dwell_ms == 40000 &&
            plan.profile.groups_per_dwell() == 249 && plan.profile.groups_per_word() == 32 &&
            plan.profile.address_step() == 3, "Matrix long packed UTC fixture changed");
    Profile fractional{.copies = 2, .address_mode = AddressMode::utc, .waveform = Waveform::fast_31};
    fractional.rf_shift_hz = 14e6;
    configure_fhss(fractional, Fhss{.mode = FhssMode::fcc, .dwell_ms = 4000});
    require(fractional.packed() && fractional.groups_per_dwell() == 15 &&
            fractional.groups_per_word() == 8 && fractional.address_step() == 2,
            "Matrix fractional packed UTC fixture changed");

    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 4> words{173, 991, 125, 444};
    constexpr std::size_t lead = 73;
    for (const auto& p : {plan.profile, fractional}) {
        const auto h = p.address_step();
        const auto k = p.groups_per_dwell();
        const auto near = utc_opening_address(utc_data_start_at_or_after(UtcTime{1'800'000'000s}, p), p);
        // Exercise a nonzero address substep and a nonzero dwell phase.
        const auto first = ((near / (h * k)) * k + 1) * h + 1;
        const auto opening = utc_opening_time(first, p);
        require(first % h == 1 && p.dwell_phase(first) != 0 && utc_opening_address(opening, p) == first,
                "Matrix packed UTC fixture did not select the requested phase");
        std::vector<Sample> capture(lead + p.word_offset(first, words.size() + 1) + 2048);
        std::mt19937_64 random(8031);
        for (auto& sample : capture) sample = .002f * coherent_fixture_noise(random);
        std::optional<std::uint64_t> last_dwell;
        std::optional<unsigned> last_channel;
        bool shared = false;
        const auto schedules = reference_train(p, key, words.size(), opening);
        for (std::size_t i = 0; i < words.size(); ++i) {
            const auto address = utc_transmit_word_address(p, opening, i);
            require(address == first + i * h, "Matrix packed UTC skipped its address stride");
            const auto& schedule = schedules[i];
            const auto offset = p.word_offset(first, i);
            const auto neighbors = active_neighbors(schedules, words, i);
            const auto iq = modulate(p, schedule, words[i], 1.f, neighbors);
            check_fhss_joined_waveform(p, schedule, words[i], neighbors, iq);
            require(iq.size() == p.word_samples(address) && p.word_index(first, offset) == i,
                    "Matrix packed UTC word clock changed");
            for (std::size_t tone = 0; tone < p.tone_count(); ++tone) {
                const auto dwell = (p.dwell_phase(first) + offset + p.tone_offset(tone, address)) / p.dwell_samples();
                const auto channel = schedule.tones[tone].fhss_channel;
                if (last_dwell && *last_dwell == dwell) {
                    require(channel == *last_channel, "Matrix packed UTC changed RF inside a dwell");
                    shared |= tone == 0 && i != 0;
                }
                last_dwell = dwell;
                last_channel = channel;
            }
            std::copy(iq.begin(), iq.end(), capture.begin() + lead + offset);
        }
        require(shared, "Matrix packed UTC fixture did not share a dwell between words");
        Search search{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 0.f, .workers = 2,
            .compute = Compute::cpu, .keep_detector = false, .spread = false, .acquisition_window_samples = 256};
        const auto replay = [&](std::size_t skip) {
            const auto offset = p.word_offset(first, skip);
            Receiver receiver(p, key, search);
            receiver.set_capture_utc(opening + std::chrono::nanoseconds(
                (std::int64_t(offset) - std::int64_t(lead)) * p.iq_sample_period_ns()), 0.);
            return receiver.push(std::span<const Sample>(capture).subspan(offset));
        };
        const auto events = replay(0);
        require(events.size() == words.size() + 1, "Matrix packed UTC stride replay lost DATA or quiet");
        for (std::size_t i = 0; i < words.size(); ++i)
            require(events[i].decision == Decision::data && events[i].payload == words[i] &&
                    events[i].ordinal == first + i * h, "Matrix packed UTC stride lost a keyed word");
        require(events.back().decision == Decision::complete && events.back().ordinal == first + words.size() * h &&
                events.back().scored_through > events[words.size() - 1].scored_through,
                "Matrix packed UTC stride did not score physical quiet");
        const auto joined = replay(1);
        require(std::ranges::any_of(joined, [&](const Receipt& receipt) {
                    return receipt.decision == Decision::data && receipt.payload == words[1] &&
                           receipt.ordinal == first + h;
                }) && !joined.empty() && joined.back().decision == Decision::complete,
                "Matrix packed UTC stride could not join inside a dwell");
    }
}

void fast_coded_mfsk_reception() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const LinkInputs vhf{.transmit_dbm = 10. * std::log10(4000.), .path_loss_db = 130.,
        .shift_hz = 144.e6, .shift_oscillator = "ic-7100", .spread = "hf-best", .fhss = {.mode = FhssMode::fcc}};
    const LinkInputs eme{.transmit_dbm = 10. * std::log10(1.5e6), .path_loss_db = 186.,
        .noise_dbm_hz = -178., .shift_hz = 5.8e9, .shift_oscillator = "gpsdo-xo", .spread = "eme-focused",
        .oscillator_environment = OscillatorEnvironment::verified_lock,
        .fhss = {.mode = FhssMode::fcc, .dwell_ms = 1000}};
    for (const auto& link : {vhf, eme}) {
        const auto plan = plan_link(link, Profile{.address_mode = AddressMode::utc});
        const auto& p = plan.profile;
        require(plan.fits && p.coded_mfsk && p.fsk_rate_hz() == 62.5 && p.copies == (link.shift_hz == 144.e6 ? 2 : 1)
                && plan.margin_db >= link.reserve_db, "Strong Auto link lost its fast coded geometry");
        auto search = plan_search_for_profile(link, p);
        search.compute = Compute::cpu;
        search.quiet_slots = 1;
        search.acquisition_window_samples = std::size_t(.48 * p.iq_rate());
        // The partial EME aperture previously admitted wrong words before
        // the true arrival, even with an unrelated key (17156).
        for (const bool wrong : {false, true}) {
            Simulation sim{.block_en0_db = plan.block_en0_db - link.reserve_db,
                .seed = wrong ? 17156u : 17155u, .arrival_seconds = wrong ? .173 : .1725};
            apply_declared_simulation(sim, plan);
            sim.wrong_key_control = wrong;
            sim.scheduled_data_utc = utc_data_start_at_or_after(UtcTime{1'800'000'000s}, p);
            sim.capture_clock_offset = -5750ms;
            std::vector<Receipt> results;
            const auto stats = simulate(p, datapump::Crypto::amateur(), search,
                std::array<std::uint16_t, 2>{341, 173}, sim, [&](SessionUpdate update) {
                    for (auto& receipt : update.receipts) results.push_back(std::move(receipt));
                });
            require(!stats.input_gaps && (wrong ? results.empty() :
                results.size() == 3 && results[0].payload == 341 && results[1].payload == 173 &&
                results[2].decision == Decision::complete),
                "Fast MFSK accepted a wrong key or lost DATA, continuation or physical quiet");
        }
    }
}

void check_dated_mfsk_word(const datapump::matrix::Profile& p, datapump::matrix::Search search,
                           datapump::matrix::Simulation sim) {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    search.compute = Compute::cpu;
    search.quiet_slots = 2;
    sim.scheduled_data_utc = utc_data_start_at_or_after(UtcTime{1'800'000'000s}, p);
    std::vector<Receipt> results;
    const auto stats = simulate(p, datapump::Crypto::amateur(), search, std::array<std::uint16_t, 1>{341}, sim,
        [&](SessionUpdate update) {
            for (auto& receipt : update.receipts) results.push_back(std::move(receipt));
        });
    require(!stats.input_gaps && (sim.wrong_key_control ? results.empty() :
            results.size() == 3 && results[0].payload == 341 && results[0].decision == Decision::data &&
            results[0].ordinal == utc_transmit_word_address(p, *sim.scheduled_data_utc, 0) &&
            results[1].decision == Decision::quiet && results[2].decision == Decision::complete),
            "UTC MFSK lost DATA, its opening address or physical quiet, or admitted a wrong key");
}

void coded_mfsk_clock_refresh() {
    using namespace datapump::matrix;
    // A timestamp refresh 60 s into this 76.8 s word is 6 ms off
    // when projected back at the nominal rate. The step is only 4 ms.
    const Profile p{.copies = 150, .address_mode = AddressMode::utc,
        .waveform = Waveform::mid_15_62, .coded_mfsk = true, .mfsk_looks = 1};
    Search search;
    search.clock_trial_ppm = 100.f;
    search.acquisition_window_samples = 32;
    search.carrier_radius_hz = 1.f;
    for (const auto sign : {-1, 1}) {
        Simulation sim{.channel = Channel::flat, .block_en0_db = 65., .seed = 501680, .carrier_hz = 0.,
            .drift_hz_per_second = 0., .clock_ppm = sign * search.clock_trial_ppm,
            .arrival_seconds = .003, .delay_ms = 0., .spread_hz = 0.};
        sim.capture_clock_offset = sign * utc_search_radius;
        check_dated_mfsk_word(p, search, sim);
    }
}

void guarded_mfsk_reception() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const LinkInputs link{.transmit_dbm = 10.3, .path_loss_db = 140., .noise_dbm_hz = -146.,
        .reserve_db = 3., .shift_hz = 49'998'150., .shift_oscillator = "ic-7100",
        .spread = "hf-worst", .carrier_hz = 50.e6};
    const auto plan = plan_link(link, Profile{.address_mode = AddressMode::utc});
    const auto& p = plan.profile;
    auto search = plan_search_for_profile(link, p);
    // Cover nine interleaving widths, charging acquisition trials and
    // the coherent projection cost of keyed adaptive transitions.
    require(plan.fits && p.coded_mfsk && search.spread_bins == 2 && p.fsk_rate_hz() == 6.25 &&
            p.copies == 14 && p.mfsk_interleave_depth() == 9 && plan.word_seconds == 71.68 &&
            plan.margin_db >= link.reserve_db && plan.estimated_receiver_work <= 1.,
            "50 MHz Auto lost the five-bin MFSK plan");
    search.acquisition_window_samples = unsigned(.48 * p.iq_rate());
    // Use both clock and RF error endpoints, with the declared diffuse
    // channel still active. The third case keeps the oscillator model.
    for (const int sign : {-1, 1, 0}) {
        Simulation sim{.block_en0_db = plan.block_en0_db, .seed = unsigned(502219 + sign), .arrival_seconds = .1715};
        apply_declared_simulation(sim, plan);
        sim.wrong_key_control = !sign;
        if (sign) {
            sim.oscillators.reset();
            sim.clock_ppm = sign * plan.declared_clock_error_ppm;
            sim.carrier_hz = sign * plan.uncompensated_rf_error_hz + 1.e-6 * sim.clock_ppm * p.transmit_audio_center_hz();
            sim.drift_hz_per_second = 0.;
        }
        sim.capture_clock_offset = -5750ms;
        check_dated_mfsk_word(p, search, sim);
    }
}

void coded_mfsk_hf_reception() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    LinkInputs hf{.transmit_dbm = 10. * std::log10(2.), .path_loss_db = 140., .noise_dbm_hz = -146.,
        .reserve_db = 3., .shift_hz = 30.e6, .baseband_oscillator = "crystal", .shift_oscillator = "ic-7100",
        .spread = "hf-worst", .oscillator_environment = OscillatorEnvironment::automatic,
        .fhss = {.mode = FhssMode::fcc}};
    const auto plan = plan_link(hf, Profile{.address_mode = AddressMode::utc});
    const auto& p = plan.profile;
    require(plan.fits && p.coded_mfsk && p.fsk_rate_hz() == 3.125 && p.copies == 113 &&
            p.fhss.dwell_ms == 20000 && plan.margin_db >= hf.reserve_db && plan.estimated_receiver_work <= 1.,
            "HF Auto lost independent symbols or the requested Fake FCC channel");
    auto search = plan_search_for_profile(hf, p);
    search.compute = Compute::cpu;
    search.quiet_slots = 1;
    search.acquisition_window_samples = std::size_t(.32 * p.iq_rate());
    // Half a projection step late, near the UTC uncertainty edge. Include
    // the declared 30 Hz / 7 ms paths, clock and radio wander at reserve.
    Simulation simulation{.block_en0_db = plan.block_en0_db - hf.reserve_db, .seed = 15771, .arrival_seconds = .168};
    apply_declared_simulation(simulation, plan);
    simulation.scheduled_data_utc = utc_data_start_at_or_after(UtcTime{1'800'000'000s}, p);
    simulation.capture_clock_offset = -5750ms;
    std::vector<Receipt> results;
    const auto stats = simulate(p, datapump::Crypto::amateur(), search, std::array<std::uint16_t, 1>{341}, simulation,
        [&](SessionUpdate update) {
            for (auto& receipt : update.receipts) results.push_back(std::move(receipt));
        });
    require(results.size() == 2 && results[0].decision == Decision::data && results[0].payload == 341 &&
            results[0].scope_tones.size() == p.tone_count() && results[0].detector.size() == p.tone_count() &&
            results[1].decision == Decision::complete && results[1].ordinal == results[0].ordinal + p.address_step() &&
            stats.input_gaps == 0, "Coded HF MFSK missed DATA, its tone display or physical quiet");

    // Same noise and loss budget near 160 m. The RF error exceeds 1 Hz
    // but stays below half a cycle across a full 160 ms keyed placement.
    const LinkInputs low{.transmit_dbm = 10. * std::log10(3.3), .path_loss_db = 140., .noise_dbm_hz = -146.,
        .reserve_db = 3., .shift_hz = 1.9e6, .shift_oscillator = "ic-7100", .spread = "ft8-disturbed"};
    const auto short_word = plan_link(low, Profile{.address_mode = AddressMode::utc});
    const auto& low_profile = short_word.profile;
    auto low_search = plan_search_for_profile(low, low_profile);
    low_search.compute = Compute::cpu;
    low_search.quiet_slots = 2;
    low_search.acquisition_window_samples = unsigned(.48 * low_profile.iq_rate());
    Simulation low_signal{.block_en0_db = short_word.block_en0_db,
        .seed = 20009, .arrival_seconds = .1715};
    apply_declared_simulation(low_signal, short_word);
    low_signal.scheduled_data_utc = utc_data_start_at_or_after(UtcTime{1'800'000'000s}, low_profile);
    low_signal.capture_clock_offset = -5750ms;
    results.clear();
    const auto decoded = simulate(low_profile, datapump::Crypto::amateur(), low_search,
        std::array<std::uint16_t, 1>{341}, low_signal, [&](SessionUpdate update) {
            for (auto& receipt : update.receipts) results.push_back(std::move(receipt));
        });
    require(short_word.fits && low_search.mfsk_coherent_symbol && low_profile.fsk_rate_hz() == 6.25 &&
            !decoded.input_gaps && results.size() == 3 && results[0].payload == 341 &&
            results[0].decision == Decision::data && results[1].decision == Decision::quiet &&
            results[2].decision == Decision::complete,
            "Low-band coherent MFSK lost DATA or the two scored quiet slots");

    // At 1 s, alternate RF boundaries split a 16 ms projection in half.
    // A fixed-calendar push ending at a word must need no future samples.
    Profile fixed{.copies = 8, .waveform = Waveform::mid_15_62, .coded_mfsk = true};
    hf.fhss.dwell_ms = 1000;
    configure_fhss(fixed, hf.fhss, plan.cn0_db_hz, hf.spread);
    const auto key = datapump::Crypto::amateur();
    Search aligned;
    aligned.compute = Compute::cpu;
    aligned.configured_start = true;
    aligned.keep_detector = false;
    Receiver receiver(fixed, key, aligned);
    for (unsigned i = 0; i < 3; ++i) {
        const auto samples = modulate(fixed, make_schedule(fixed, key, i), 341 + i);
        const auto receipts = receiver.push(samples);
        require(receipts.size() == 1 && receipts.front().payload == 341 + i &&
                receipts.front().ordinal == i, "A half-look RF boundary borrowed samples from the following word");
    }
}

void matrix_fhss_obstructed_mfsk() {
    using namespace datapump::matrix;
    const auto key = datapump::Crypto::amateur();
    std::array<std::uint8_t, 64> serpent{}, aes{};
    serpent.fill(0x5a);
    aes.fill(0x93);
    const auto other = datapump::Crypto::from_independent_roots(serpent, aes);

    for (bool coherent : {false, true}) {
        LinkInputs link{.shift_hz = coherent ? 1.9e6 : 450e6, .shift_oscillator = "ic-7100",
            .spread = "hf-best", .fhss = {.mode = FhssMode::fcc, .dwell_ms = 400}};
        Profile p{.copies = 4, .waveform = Waveform::mid_15_62, .coded_mfsk = true,
                  .mfsk_looks = coherent ? 10u : 4u};
        link.apply_channel(p);
        if (!coherent) p.nominal_shift_hz = 300;
        configure_fhss(p, link.fhss);
        auto search = plan_search_for_profile(link, p);
        require(search.mfsk_coherent_symbol == coherent, "Obstruction check lost its MFSK combining mode");
        search.acquisition_window_samples = 2560;
        search.workers = search.ordinal_count = search.quiet_slots = 1;
        search.compute = Compute::cpu;
        search.keep_detector = search.keep_tone_scope = false;

        // Unknown onset. The first dwell is noisy. Later dwells include
        // complete attenuation, followed by a clean continuation and quiet.
        constexpr std::size_t onset = 1372;
        const auto second = p.address_step();
        const auto start = onset + p.word_samples(0);
        std::vector<Sample> iq(start + p.word_samples(second) + p.word_samples(2 * second) + 4096);
        std::vector<Sample> noise_only(iq.size());
        const auto first_word = modulate(p, make_schedule(p, key, 0), 341);
        const auto next_word = modulate(p, make_schedule(p, key, second), 173);
        std::copy(first_word.begin(), first_word.end(), iq.begin() + onset);
        std::copy(next_word.begin(), next_word.end(), iq.begin() + start);
        std::mt19937_64 rng(12345);
        std::normal_distribution<float> normal;
        for (std::size_t i = 0; i < iq.size(); ++i) {
            const auto dwell = i < onset ? 0 : (i - onset) / p.dwell_samples();
            const bool opening = i >= onset && i < start;
            const bool noisy = opening && (dwell % 10 == 0 || dwell % 10 == 6);
            if (opening && dwell % 10 == 3) iq[i] = {};
            // The gain and the disturbance labels are private to the fixture.
            const float sigma = noisy ? 31622.777f : 1.f;
            noise_only[i] = Sample{normal(rng), normal(rng)} * sigma;
            iq[i] = iq[i] * std::polar(1.f, float(dwell) * 1.37f) + noise_only[i];
        }
        const auto replay = [&](const auto& receiver_key, std::span<const Sample> samples, std::size_t chunk) {
            Receiver receiver(p, receiver_key, search);
            std::vector<Receipt> receipts;
            for (std::size_t pos = 0; pos < samples.size(); pos += chunk)
                for (auto& r : receiver.push(samples.subspan(pos, std::min(chunk, samples.size() - pos))))
                    receipts.push_back(std::move(r));
            return receipts;
        };
        const auto recovered = replay(key, iq, 997);
        require(recovered.size() == 3 && recovered[0].payload == 341 && recovered[1].payload == 173 &&
                recovered[2].decision == Decision::complete && !recovered[2].payload,
                "Obstructed FHSS MFSK lost the opening, continuation or physical quiet");
        const auto noisy_start = replay(key, std::span(iq).subspan(onset - 64), 2048);
        require(noisy_start.size() == 3 && noisy_start[0].payload == 341 && noisy_start[1].payload == 173 &&
                noisy_start[2].decision == Decision::complete, "FHSS required a clean initial noise reference");
        for (auto& sample : iq) sample *= 1.f / 65536;
        const auto scaled = replay(key, iq, 4096);
        require(scaled.size() == 3 && scaled[0].payload == 341 && scaled[1].payload == 173 &&
                scaled[2].decision == Decision::complete && scaled[0].first_sample == recovered[0].first_sample &&
                scaled[0].score == recovered[0].score && scaled[1].score == recovered[1].score,
                "Obstructed FHSS MFSK changed with gain or input chunk boundaries");
        require(replay(other, iq, 997).empty() && replay(key, noise_only, 4096).empty(),
                "Obstructed FHSS MFSK accepted a different key or noise");

        // A large increase in level need not be interference. A strong
        // off-grid tone with an echo must survive even with a very quiet
        // prefix. Use a long dwell so the low reference covers the word.
        link.fhss.dwell_ms = 40000;
        configure_fhss(p, link.fhss);
        const auto strong = modulate(p, make_schedule(p, key, 0), 341);
        iq.resize(onset + strong.size() + p.max_word_samples() + 4096);
        const double hz = coherent ? 1.5 : 219.;
        for (std::size_t i = 0; i < iq.size(); ++i) {
            iq[i] = Sample{normal(rng), normal(rng)} * 1.e-5f;
            if (i < onset || i >= onset + strong.size()) continue;
            const auto j = i - onset;
            const auto echo = j >= 19 ? .25f * strong[j - 19] : Sample{};
            iq[i] += (strong[j] + echo) * std::polar(1.f, float(2 * std::numbers::pi * hz * j / p.iq_rate()));
        }
        const auto loud = replay(key, iq, 997);
        require(loud.size() == 2 && loud[0].payload == 341 && loud[1].decision == Decision::complete,
                "FHSS blanked a strong signal after quiet");
    }
}

void matrix_satellite_carrier_tracking() {
    using namespace datapump::matrix;
    for (const auto waveform : {Waveform::mid_15_62, Waveform::mid_15_31}) {
        const Profile profile{.copies = 1, .waveform = waveform, .coded_mfsk = true, .mfsk_looks = 10};
        profile.validate();
        Search search;
        search.spread_bins = 16;
        search.carrier_radius_hz = 180.f;
        search.wide_offset_guard_hz = 100.f;
        search.carrier_slew_hz_per_second = 0.f;
        require(!detail::MfskFrequency::eligible(profile, search), "Default enabled satellite tracking");
        search.satellite_carrier_tracking = true;
        require(detail::MfskFrequency::eligible(profile, search), "Satellite tracking omitted a supported look");
        detail::MfskFrequency tracking(profile, search);
        std::vector<Sample> spectrum(2 * profile.mfsk_base_look_samples(), Sample{1.f, 0.f});
        const auto observe = [&](int shift) {
            std::ranges::fill(spectrum, Sample{1.f, 0.f});
            spectrum[(spectrum.size() + shift) % spectrum.size()] = Sample{10.f, 0.f};
            for (unsigned i = 0; i < 32; ++i) tracking.observe(0., spectrum, 0);
            tracking.finish();
        };
        observe(3);
        require(!tracking.side(), "A single carrier estimate enabled a narrow retry");
        observe(3);
        require(tracking.side() > 0 && tracking.side() < int(search.spread_bins) && tracking.center(0.) == 3,
                "Consistent fixed-dial estimates did not enable a narrow retry");
        observe(-4);
        require(!tracking.side(), "A contradictory carrier estimate retained the old retry");
        observe(-4);
        require(tracking.side() && tracking.center(0.) == -4, "A changed carrier did not reacquire");
        tracking.reset();
        require(!tracking.side(), "A quiet interval did not retire the retry");
        observe(3);
        require(!tracking.side(), "A stale estimate crossed a quiet interval");
    }

    // Exercise the actual guarded receiver on identical IQ. Two strong DATA
    // words establish the prior; only the third word is attenuated. The
    // unassisted receiver keeps every ordinary broad timing and RF window.
    LinkInputs link{.transmit_dbm = 36., .path_loss_db = 190., .noise_dbm_hz = -174.,
        .reserve_db = 3., .shift_hz = 145965000.-1650., .shift_oscillator = "ic-7100", .spread = "hf-best"};
    link.carrier_hz = 145965000.;
    link.nominal_rf_shift_hz = link.shift_hz;
    link.rf_reference_hz = .5 * (145965000. + 435640000.);
    Profile profile{.copies = 4, .waveform = Waveform::mid_15_62, .coded_mfsk = true, .mfsk_looks = 4};
    link.apply_channel(profile);
    auto aided = plan_search_for_profile(link, profile);
    aided.configured_start = true;
    aided.clock_trial_ppm = 0;
    aided.workers = 1;
    aided.ordinal_count = 1;
    aided.quiet_slots = 1;
    aided.compute = Compute::cpu;
    aided.keep_detector = false;
    aided.keep_tone_scope = false;
    aided.satellite_carrier_tracking = true;
    require(aided.carrier_radius_hz > 290. && detail::MfskFrequency::eligible(profile, aided),
            "Guarded satellite fixture cannot track");
    auto ordinary = aided;
    ordinary.satellite_carrier_tracking = false;
    const auto key = datapump::Crypto::amateur();
    unsigned rescued = 0;
    for (const unsigned seed : {1u, 2u, 3u, 4u}) for (const int cn0 : {15, 18, 19, 20, 21, 24, 27}) {
        // A three-word group is terminal under the wider search, but
        // could be followed by four more words with a six-lane ceiling.
        // Check both physical stopping points on paired noise samples.
        profile.mfsk_blind_limit = seed <= 2 ? Profile::mfsk_max_depth : 6u;
        Receiver tracked(profile, key, aided), baseline(profile, key, ordinary);
        std::mt19937_64 random(seed);
        std::normal_distribution<double> noise;
        double phase = 0.;
        constexpr std::array<std::uint16_t, 3> data{341, 341, 173};
        constexpr auto depth = data.size();
        detail::TransmissionWordContext tx(profile, key, 0, std::nullopt, data);
        const auto block = profile.block_samples();
        // Leave enough real noise for the receiver to exclude all following
        // widths before deciding the first physical quiet slot.
        std::vector<Sample> iq(depth * block + profile.mfsk_history_span());
        for (unsigned word = 0; word < depth; ++word) {
            const auto frame = tx.prepare(word);
            modulate_into(profile, frame.schedule, frame.payload, std::span(iq).subspan(word * block, block),
                          1.f, frame.adjacent);
        }
        // Attenuate the last logical lane. Each physical word now
        // contains parts of all three lanes.
        const auto amplitude = float(std::pow(10., (cn0 - 38.) / 20.));
        for (std::size_t tone = 0; tone < profile.tone_count(); ++tone) {
            const auto index = profile.mfsk_interleaved_tone(depth - 1, tone, depth);
            for (auto& s : std::span(iq).subspan(index * profile.tone_samples(), profile.tone_samples()))
                s *= amplitude;
        }
        const double carrier = (seed == 1 ? 3.2 : -3.2) * profile.mfsk_frequency_bin_hz();
        const auto scale = std::sqrt(profile.iq_rate_hz() * .5 / std::pow(10., 38. / 10.));
        for (auto& sample : iq) {
            const auto signal = sample * std::polar(1.f, float(phase));
            phase = std::remainder(phase + 2 * std::numbers::pi * carrier / profile.iq_rate_hz(),
                2 * std::numbers::pi);
            sample = signal + Sample{float(noise(random) * scale), float(noise(random) * scale)};
        }
        const auto a = tracked.push(iq);
        const auto b = baseline.push(iq);
        require(a.size() == depth + 1 && b.size() == depth + 1, "Satellite retry lost the configured word calendar");
        for (unsigned word = 0; word <= depth; ++word) {
            const auto& x = a[word];
            const auto& y = b[word];
            require(x.ordinal == word * profile.address_step() && y.ordinal == x.ordinal &&
                    (word == depth || (x.mfsk_depth == depth && y.mfsk_depth == depth &&
                                       x.mfsk_lane == word && y.mfsk_lane == word)),
                    "Satellite retry changed the interleaved lane or address");
            require(!x.fhss_tracking_bins && !y.fhss_tracking_bins && !y.satellite_tracking_bins,
                    "Satellite retry was labeled as FHSS or enabled on the baseline");
            if (word < 2) {
                require(x.decision == Decision::data && x.payload == 341 && y.decision == Decision::data &&
                        y.payload == 341 && !x.satellite_tracking_bins && x.score == y.score,
                        "Satellite retry changed an ordinary opening");
            } else if (word == 2) {
                if (y.decision == Decision::data)
                    require(x.payload == y.payload && x.score == y.score && !x.satellite_tracking_bins,
                            "Satellite retry displaced a broad DATA decision");
                if (x.satellite_tracking_bins) {
                    require(x.decision == Decision::data && x.payload == 173 &&
                            x.satellite_tracking_bins < 2 * aided.spread_bins + 1,
                            "Satellite retry labeled an incorrect or non-narrow DATA decision");
                    if (y.decision != Decision::data) ++rescued;
                }
                require((x.decision == Decision::data && x.payload == 173) || x.decision == Decision::uncertain,
                        "Satellite retry admitted wrong DATA or treated an erased lane as quiet");
                require(y.decision == Decision::data || y.decision == Decision::uncertain,
                        "Broad search treated an erased lane as quiet");
            } else {
                const auto through = seed <= 2 ? (depth + 1) * block : iq.size();
                require(x.decision == Decision::complete && y.decision == Decision::complete &&
                        !x.satellite_tracking_bins && x.scored_through == through && y.scored_through == through,
                        "Satellite retry admitted noise or ignored the physical continuation bound");
            }
        }
    }
    require(rescued > 0, "Satellite frequency history did not rescue a paired weak DATA decision");
    std::cout << "Satellite carrier tracking recovered " << rescued << " additional words in 28 paired trials.\n";

    // Exercise the long RS-44-sized profile at the declared oscillator edge.
    // The same received samples go through the ordinary and satellite paths.
    // Neither path receives the transmitted payload as an acquisition hint.
    LinkInputs long_link{.transmit_dbm = 36., .path_loss_db = 190., .noise_dbm_hz = -174.,
        .reserve_db = 3., .shift_hz = 145981000. - 1650., .shift_oscillator = "ic-7100",
        .spread = "hf-best"};
    long_link.carrier_hz = 145981000.;
    long_link.nominal_rf_shift_hz = long_link.shift_hz;
    long_link.rf_reference_hz = .5 * (145981000. + 435624000.);
    Profile long_profile{.copies = 3, .address_mode = AddressMode::utc,
                         .waveform = Waveform::mid_15_31, .coded_mfsk = true, .mfsk_looks = 40};
    long_link.apply_channel(long_profile);
    long_profile.validate();
    auto long_search = plan_search_for_profile(long_link, long_profile);
    long_search.configured_start = true;
    long_search.first_ordinal = 0;
    long_search.ordinal_count = 1;
    long_search.clock_trial_ppm = 0;
    long_search.workers = 1;
    long_search.quiet_slots = 5;
    long_search.compute = Compute::cpu;
    long_search.keep_detector = false;
    long_search.keep_tone_scope = false;
    // Keep the planner's complete in-model aperture and guarded capture.
    // No extra-wide carrier hypotheses are introduced for this fixture.
    long_search.satellite_carrier_tracking = true;
    long_search.validate(long_profile.iq_rate());
    require(std::abs(long_profile.mean_word_seconds() - 122.88) < .001 &&
            long_profile.copies == 3 && long_profile.mfsk_looks == 40 &&
            long_search.carrier_radius_hz >= 280.f && long_search.carrier_radius_hz <= 291.2f &&
            long_search.spread_bins == 19 && long_search.mfsk_windows() > 1,
            "RS-44 long-profile fixture changed its wire rate, duration, or receive bound");

    struct Outcome {
        std::optional<std::uint16_t> payload;
        unsigned quiet = 0;
        bool complete = false;
        float score = 0;
    };
    const auto long_replay = [&](double residual_hz, int cn0_db_hz, double interferer_hz,
                                 bool signal, unsigned seed, bool satellite, unsigned quiet_slots = 1,
                                 bool relative_noise = false) {
        auto selected = long_search;
        selected.satellite_carrier_tracking = satellite;
        selected.quiet_slots = quiet_slots;
        require(selected.carrier_radius_hz == long_search.carrier_radius_hz &&
                selected.spread_bins == long_search.spread_bins &&
                selected.mfsk_windows() == long_search.mfsk_windows() &&
                selected.energy_cutoff == long_search.energy_cutoff,
                "Satellite tracking changed a public frequency or energy hypothesis");
        const auto block = long_profile.block_samples();
        // Until DATA establishes a singleton the idle receiver must
        // exclude every legal width at each successive starting word.
        const auto tail = signal ? long_profile.receive_tail_slots(1, selected.quiet_slots)
                                 : long_profile.mfsk_interleave_depth();
        const auto sample_count = (1 + tail) * block;
        std::vector<Sample> iq(sample_count);
        std::vector<unsigned> turns;
        if (signal) {
            constexpr std::uint16_t payload = 341;
            const std::array<std::uint16_t, 1> data{payload};
            const auto key = datapump::Crypto::amateur();
            detail::TransmissionWordContext tx(long_profile, key, selected.first_ordinal, std::nullopt, data);
            const auto frame = tx.prepare(0);
            if (relative_noise) {
                const auto first = frame.schedule.tones.front().phase_quarters;
                for (const auto& tone : frame.schedule.tones)
                    turns.push_back((4 + tone.phase_quarters - first) % 4);
            }
            modulate_into(long_profile, frame.schedule, frame.payload,
                          std::span(iq).first(block), 1.f, frame.adjacent);
        }
        std::mt19937_64 random(seed);
        std::normal_distribution<double> noise(0., std::sqrt(.5));
        double signal_power = 0.;
        for (std::size_t i = 0; i < block; ++i) signal_power += std::norm(iq[i]);
        signal_power /= block;
        require(!signal || signal_power > 0., "Long satellite transmitter produced no DATA energy");
        const auto signal_norm = signal ? float(1. / std::sqrt(signal_power)) : 0.f;
        const auto noise_scale = std::sqrt(long_profile.iq_rate_hz() /
                                           std::pow(10., 38. / 10.));
        const auto signal_scale = float(std::pow(10., (cn0_db_hz - 38.) / 20.));
        double phase = 0.;
        for (std::size_t i = 0; i < iq.size(); ++i) {
            const auto tx = signal ? iq[i] * (signal_scale * signal_norm) : Sample{};
            const auto carrier = std::polar(1.f, float(phase));
            phase = std::remainder(phase + 2 * std::numbers::pi * residual_hz /
                                   long_profile.iq_rate_hz(), 2 * std::numbers::pi);
            const auto line_phase = 2 * std::numbers::pi * (residual_hz + interferer_hz) *
                                    double(i) / long_profile.iq_rate_hz();
            const auto line = interferer_hz == 0. ? Sample{} :
                std::polar(float(noise_scale * 1.5), float(line_phase));
            Sample background{float(noise(random) * noise_scale), float(noise(random) * noise_scale)};
            if (relative_noise && i < block) {
                // Circular AWGN stays circular under fixed rotations. Keep
                // the seeded noise relative to the original first phase
                // throughout the flat portions of these keyed placements.
                constexpr Sample rotations[] = {{1,0}, {0,1}, {-1,0}, {0,-1}};
                background *= rotations[turns[i / long_profile.tone_samples()]];
            }
            iq[i] = tx * carrier + line + background;
        }
        Receiver receiver(long_profile, datapump::Crypto::amateur(), selected);
        receiver.set_capture_utc(utc_opening_time(selected.first_ordinal, long_profile.utc_opening_period()));
        Outcome outcome;
        for (std::size_t at = 0; at < iq.size(); at += 16000) {
            for (const auto& receipt : receiver.push(std::span<const Sample>(iq).subspan(
                    at, std::min<std::size_t>(16000, iq.size() - at)))) {
                if (receipt.decision == Decision::data && receipt.payload) {
                    require(signal && receipt.payload == 341 && !outcome.payload,
                            "Long satellite acquisition accepted unexpected DATA");
                    outcome.payload = receipt.payload;
                    outcome.score = receipt.score;
                } else if (receipt.decision == Decision::quiet) ++outcome.quiet;
                else if (receipt.decision == Decision::complete) {
                    outcome.complete = true;
                    ++outcome.quiet;
                }
            }
        }
        return outcome;
    };

    const auto compare_long = [&](double residual, int cn0, double interferer, unsigned seed,
                                  bool relative_noise = false) {
        const auto ordinary = long_replay(residual, cn0, interferer, true, seed, false, 1, relative_noise);
        const auto tracked = long_replay(residual, cn0, interferer, true, seed, true, 1, relative_noise);
        std::cout << "Long satellite residual " << residual << " Hz C/N0 " << cn0
                  << " dB-Hz interferer " << interferer << " Hz"
                  << " baseline=" << ordinary.score << " satellite=" << tracked.score << '\n';
        if (interferer == 0.)
            require(ordinary.payload == 341 && ordinary.complete && ordinary.quiet == 1,
                    "Long satellite control did not recover clean DATA");
        if (cn0 <= 12 && interferer == 0.)
            require(ordinary.score == tracked.score, "Clean long acquisition changed near threshold");
        require(tracked.payload == 341 && tracked.complete && tracked.quiet == 1,
                "Long satellite acquisition lost weak DATA or quiet completion");
    };
    compare_long(0., 24, 0., 73);
    compare_long(280., 24, 650., 74);
    compare_long(-280., 24, -650., 75);
    compare_long(-280., 12, 0., 81);
    compare_long(280., 12, 0., 82);
    // The +276 Hz control is just above the clean acquisition threshold
    // in the original signal-relative noise. Retain that paired check and
    // compare ordinary and conditioned results in fixed receiver noise too.
    compare_long(276., 8, 0., 84, true);
    const auto raw = long_replay(276., 8, 0., true, 84, false);
    const auto conditioned = long_replay(276., 8, 0., true, 84, true);
    require(raw.payload == conditioned.payload && raw.score == conditioned.score &&
            raw.complete == conditioned.complete && raw.quiet == conditioned.quiet,
            "Satellite conditioning changed the marginal fixed-noise result");
    const auto five_quiet = long_replay(0., 24, 0., true, 76, true, 5);
    require(five_quiet.payload == 341 && five_quiet.complete && five_quiet.quiet == 5,
            "Long satellite receiver did not retain its five quiet-slot completion rule");
    const auto noise_only = long_replay(280., 24, 650., false, 91, true);
    require(!noise_only.payload && !noise_only.complete && noise_only.quiet == 2,
            "Long satellite carrier conditioning accepted an unkeyed persistent tone");
}

void matrix_fhss_tracking() {
    using namespace datapump::matrix;
    constexpr double rf = 450e6;
    LinkInputs link{.transmit_dbm = 36., .path_loss_db = 190., .noise_dbm_hz = -174.,
        .reserve_db = 3., .shift_hz = rf, .shift_oscillator = "ic-7100", .spread = "hf-best"};
    link.fhss = {.mode = FhssMode::list, .dwell_ms = 400,
        .shifts_hz = {.31 * rf, .49 * rf, .73 * rf, .9 * rf, rf}};
    Profile profile{.copies = 4, .waveform = Waveform::mid_15_62, .coded_mfsk = true, .mfsk_looks = 4};
    link.apply_channel(profile);
    profile.nominal_shift_hz = 300;
    configure_fhss(profile, link.fhss);
    auto aided = plan_search_for_profile(link, profile);
    require(aided.mfsk_fhss_doppler_hz.has_value(), "Guarded FHSS plan omitted tracking bound");
    aided.configured_start = true;
    aided.clock_trial_ppm = 0;
    aided.workers = 1;
    aided.ordinal_count = 1;
    aided.quiet_slots = 1;
    aided.compute = Compute::cpu;
    aided.keep_detector = false;
    aided.keep_tone_scope = false;
    auto unaided = aided;
    unaided.mfsk_fhss_doppler_hz.reset();
    const auto key = datapump::Crypto::amateur();
    std::array<std::uint8_t, 64> serpent{}, aes{};
    serpent.fill(0x5a);
    aes.fill(0x93);
    const auto wrong_key = datapump::Crypto::from_independent_roots(serpent, aes);
    unsigned improved = 0, prior_matters = 0;

    // Feed identical, continuously phase-rotated IQ to both receivers. The RF
    // error scales with each hop's actual dial frequency and phase resets at retune.
    for (const unsigned seed : {1u, 2u}) for (const int cn0 : {18, 21, 24}) {
        Receiver tracked(profile, key, aided), baseline(profile, key, unaided), reversed(profile, key, aided);
        std::mt19937_64 random(seed);
        std::normal_distribution<double> noise;
        const double ppm = (seed % 2 ? 1. : -1.) * (.48 + .08 * (seed % 6));
        double phase = 0., previous = -1.;
        bool second_data = false;
        for (unsigned word = 0; word < 3; ++word) {
            const auto address = word * profile.address_step();
            auto iq = modulate(profile, make_schedule(profile, key, address), word == 0 ? 341 : 173);
            // Alter only the previous carrier trajectory. Replaying the same
            // second word then tests the fit independently of row weighting.
            std::vector<Sample> opposite(word == 0 ? iq.size() : 0);
            const auto dwell = profile.dwell_samples();
            const auto shifts = fhss_shifts(profile, key, address, {}, 0,
                1 + (iq.size() - 1 + profile.dwell_phase(address)) / dwell);
            const auto scale = std::sqrt(profile.iq_rate_hz() * .5 / std::pow(10., (word ? cn0 : 38) / 10.));
            for (std::size_t i = 0; i < iq.size(); ++i) {
                const auto dial = shifts[(i + profile.dwell_phase(address)) / dwell];
                if (dial != previous) {
                    phase = std::generate_canonical<double, 53>(random) * 2 * std::numbers::pi;
                    previous = dial;
                }
                const auto rotation = std::polar(1.f, float(phase));
                const auto value = word == 2 ? Sample{} : iq[i] * rotation;
                phase = std::remainder(phase + 2 * std::numbers::pi * dial * ppm * 1.e-6 / profile.iq_rate_hz(),
                    2 * std::numbers::pi);
                const Sample background{float(noise(random) * scale), float(noise(random) * scale)};
                if (!word) opposite[i] = iq[i] * std::conj(rotation) + background;
                iq[i] = value + background;
            }
            const auto a = tracked.push(iq);
            const auto b = baseline.push(iq);
            const auto c = reversed.push(word == 0 ? opposite : iq);
            require(a.size() == 1 && b.size() == 1 && c.size() == 1, "FHSS tracking lost the configured word calendar");
            const auto& x = a.front();
            const auto& y = b.front();
            require(y.fhss_tracking_bins == 0, "Disabled FHSS tracking assisted a decision");
            if (word == 0) {
                require(x.decision == Decision::data && x.payload == 341 &&
                        y.decision == Decision::data && y.payload == 341 &&
                        c.front().payload == 341 && x.fhss_tracking_bins == 0 && x.score == y.score,
                        "FHSS tracking changed the first DATA word");
            } else if (word == 1) {
                second_data = x.decision == Decision::data;
                if (y.decision == Decision::data)
                    require(x.payload == y.payload && x.score == y.score && c.front().payload == y.payload &&
                            c.front().score == y.score && !x.fhss_tracking_bins && !c.front().fhss_tracking_bins,
                            "A carrier prediction displaced an ordinary FHSS decision");
                if (x.fhss_tracking_bins) {
                    require(second_data && x.payload == 173 && x.fhss_tracking_bins < 2 * aided.spread_bins + 1 &&
                            x.cutoff >= compact_acquisition_energy_cutoff,
                        "FHSS tracking reported assistance without correct DATA");
                    ++improved;
                    if (!c.front().payload) ++prior_matters;
                }
                require((!second_data || x.payload == 173) && (!c.front().payload || c.front().payload == 173),
                        "FHSS tracking accepted incorrect DATA");
            } else {
                require(x.fhss_tracking_bins == 0 && x.decision != Decision::data,
                    "FHSS tracking accepted noise after DATA");
                if (second_data)
                    require(x.decision == Decision::complete && !x.payload, "FHSS tracked DATA did not close on quiet");
            }
        }
    }
    require(improved && prior_matters, "FHSS frequency history did not improve a paired weak DATA decision");

    // A different key must not turn a strong opening into a false tracked word.
    Receiver receiver(profile, key, aided);
    const auto opening = modulate(profile, make_schedule(profile, key, 0), 341);
    const auto wrong = modulate(profile, make_schedule(profile, wrong_key, profile.address_step()), 173);
    const auto first = receiver.push(opening);
    const auto second = receiver.push(wrong);
    require(first.size() == 1 && first.front().decision == Decision::data &&
            first.front().fhss_tracking_bins == 0 && second.size() == 1 &&
            second.front().decision != Decision::data && second.front().fhss_tracking_bins == 0,
            "FHSS tracking accepted a wrong-key word after opening");
}

void matrix_fhss_reception() {
    using namespace datapump::matrix;
    Profile profile{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    profile.rf_shift_hz = 145'000'000.;
    configure_fhss(profile, Fhss{.mode = FhssMode::list, .dwell_ms = 400,
        .shifts_hz = {145'000'000., 146'000'000., 147'000'000.}});
    check_fhss_utc_reception(profile);

    // Streaming holds span many dwells. Verify a real TX excerpt beyond
    // the initial quiet edge and recover a word from the gated IQ stream.
    Profile rolling{.copies = 1, .cells_per_tone = 400, .address_mode = AddressMode::utc};
    configure_fhss(rolling, profile.fhss);
    const auto key = datapump::Crypto::amateur();
    const auto opening = utc_data_start_at_or_after(UtcTime{std::chrono::seconds{1'800'000'000}},
                                                   rolling.utc_opening_period());
    constexpr std::array<std::uint16_t, 1> payloads{173};
    Search stream{.ordinal_count = 1, .quiet_slots = 1, .carrier_radius_hz = 0.f, .workers = 2,
        .compute = Compute::cpu, .keep_detector = false, .spread = false};
    const Simulation settings{.channel = Channel::flat, .block_en0_db = 72., .carrier_hz = 0.,
        .drift_hz_per_second = 0., .clock_ppm = 0., .arrival_seconds = 0., .delay_ms = 0.,
        .spread_hz = 0., .scheduled_data_utc = opening};
    // Exercise both the original hold and its five shorter visits through
    // the same UTC, gated-IQ and physical quiet calendar.
    const auto block = rolling.block_samples();
    const auto ordinal = utc_transmit_word_address(rolling, opening, 0);
    for (const auto visits : {1u, 5u}) {
        rolling.copies = visits;
        rolling.cells_per_tone = 400 / visits;
        require(rolling.long_tone_energy() && rolling.block_samples() == block &&
                utc_transmit_word_address(rolling, opening, 0) == ordinal,
                "Matrix shorter rolling visits changed the DATA calendar");
        std::vector<Receipt> received;
        std::vector<ScopeTone> tx;
        auto tracker = stream;
        auto signal = settings;
        if (visits > 1) {
            tracker.quiet_slots = 2;
            tracker.clock_tolerance_ppm = 100;
            signal.clock_ppm = -100;
        }
        const auto stats = simulate(rolling, key, tracker, payloads, signal, [&](SessionUpdate update) {
            for (auto& item : update.receipts) received.push_back(std::move(item));
        }, {}, {}, [&](ScopeTone tone) { tx.push_back(std::move(tone)); });
        require(tx.size() == rolling.tone_count() && tx.front().first_sample > 0 &&
                tx.front().hop_shift_hz && tx.front().coherence > .99,
                "Matrix rolling FHSS scope recorded a muted dwell edge");
        const auto schedule = make_schedule(rolling, key, ordinal);
        const auto masked = payloads.front() ^ schedule.word_mask;
        for (std::size_t slot = 0; slot < tx.size(); ++slot)
            require(tx[slot].slot == slot && tx[slot].position == schedule.tones[slot].position[masked] &&
                    tx[slot].first_sample >= rolling.tone_offset(slot) &&
                    tx[slot].end_sample <= rolling.tone_offset(slot) + rolling.tone_samples(),
                    "Matrix rolling FHSS lost a keyed visit or its timing");
        require(received.size() == 1 + tracker.quiet_slots && received.front().payload == payloads.front() &&
                received.front().ordinal == ordinal && received.front().decision == Decision::data &&
                (tracker.quiet_slots == 1 || received[1].decision == Decision::quiet) &&
                received.back().decision == Decision::complete &&
                received.back().scored_through >= (1 + tracker.quiet_slots) * block &&
                stats.rolling_projection && !stats.input_gaps,
                "Matrix rolling FHSS simulation lost DATA or scored quiet");
    }

    // A .32 s tone fills the entire flat part of a .4 s dwell. There
    // are no within-dwell phase pairs, even with covariance requested.
    Profile single{.copies = 1, .cells_per_tone = 2, .address_mode = AddressMode::utc};
    configure_fhss(single, profile.fhss);
    require(single.tones_per_hop() == 1, "Matrix single-tone dwell fixture changed");
    stream.diffuse_covariance_hz = .5f;
    std::vector<Receipt> received;
    simulate(single, key, stream, payloads, settings, [&](SessionUpdate update) {
        for (auto& item : update.receipts) received.push_back(std::move(item));
    });
    require(received.size() == 2 && received.front().payload == payloads.front() &&
            received.front().decision == Decision::data && received.back().decision == Decision::complete,
            "Matrix single-tone FHSS covariance lost DATA or scored quiet");
}

void sub9_blind_utc_capture() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const Profile profile{.copies = 1, .cells_per_tone = sub9_cells_per_tone,
        .address_mode = AddressMode::utc, .waveform = Waveform::sub9, .audio_carrier_hz = 8125.15};
    const auto opening = utc_data_start_at_or_after(UtcTime{1'800'000'000s}, profile.utc_opening_period());
    const auto ordinal = utc_transmit_word_address(profile, opening, 0);
    const auto key = datapump::Crypto::amateur();
    constexpr std::uint16_t word = 341;
    const auto source = modulate(profile, make_schedule(profile, key, ordinal), word);
    constexpr double carrier_hz = .0021;
    constexpr std::size_t arrival = 13; // Between the receiver's coarse starts.
    const auto interruption = std::int64_t(profile.tone_offset(3) + profile.tone_samples() / 2);
    const auto resume = interruption + std::int64_t(1200 * profile.iq_rate_hz());
    Search search{.quiet_slots = 1, .carrier_radius_hz = .0075f, .workers = 2,
        .compute = Compute::cpu, .acquisition_window_samples = 48, .clock_tolerance_ppm = 100.f,
        .keep_tone_scope = true};
    const auto capture = [&](auto clock_offset, double clock_ppm, float interferer_amplitude = 0.f) {
        Receiver receiver(profile, key, search);
        std::mt19937 random(7381);
        std::normal_distribution<float> noise(0.f, 5.f);
        const auto scale = 1. + clock_ppm * 1.e-6;
        const auto source_period = std::chrono::nanoseconds(profile.iq_sample_period_ns());
        const auto start = opening - std::int64_t(arrival) * source_period + clock_offset;
        const auto count = 2 * source.size() + 1024;
        std::array<Sample, 152> iq{};
        std::array<Sample, cell_samples> cw{};
        // A stable tone 15 mHz above the center is exactly on the
        // projection grid, inside the receiver's frequency search but
        // outside this waveform's five transmitted tone centers.
        for (std::size_t i = 0; i < cw.size(); ++i)
            cw[i] = std::polar(interferer_amplitude, float(6 * std::numbers::pi * i / cw.size()));
        const auto phase_step = 2. * std::numbers::pi * carrier_hz / profile.iq_rate_hz();
        std::vector<Receipt> receipts;
        for (std::size_t first = 0; first < count; first += iq.size()) {
            const auto samples = std::min(iq.size(), count - first);
            const auto elapsed = std::chrono::round<std::chrono::nanoseconds>(
                std::chrono::duration<double>(first * scale / profile.iq_rate_hz()));
            receiver.set_capture_utc(start + elapsed);
            for (std::size_t i = 0; i < samples; ++i) {
                const auto frame = first + i;
                const auto at = std::llround(frame * scale) - std::int64_t(arrival);
                iq[i] = Sample{noise(random), noise(random)};
                iq[i] += cw[frame % cell_samples];
                if (at >= 0 && static_cast<std::uint64_t>(at) < source.size() && (at < interruption || at >= resume))
                    iq[i] += source[at] * std::polar(1.f, float(phase_step * frame));
            }
            auto update = receiver.push(std::span(iq).first(samples));
            receipts.insert(receipts.end(), std::make_move_iterator(update.begin()), std::make_move_iterator(update.end()));
        }
        return receipts;
    };
    for (const auto sign : {-1, 1}) {
        const auto receipts = capture(sign * 5750ms, sign * 80.);
        require(receipts.size() == 2 && receipts[0].decision == Decision::data && receipts[0].acquired &&
                receipts[0].payload == word && receipts[0].ordinal == ordinal &&
                receipts[0].receive_audio_center_hz == 8125.15 && receipts[0].coherent_window == 0 &&
                !receipts[0].scope_tones.empty() && receipts[0].scope_tones.front().if_timebase.iq_rate == sub9_iq_rate_hz &&
                std::abs(receipts[0].carrier_hz - carrier_hz) < profile.tone_spacing_hz() / 2 &&
                receipts[1].decision == Decision::complete &&
                receipts[1].ordinal == utc_transmit_word_address(profile, opening, 1),
                "Matrix Sub9 lost blind UTC alignment, physical carrier or quiet closure");
    }
    const auto with_cw = capture(5750ms, 80., 100.f);
    require(with_cw.size() == 2 && with_cw[0].decision == Decision::data && with_cw[0].payload == word &&
            with_cw[0].ordinal == ordinal && with_cw[1].decision == Decision::complete,
            "Matrix Sub9 weak DATA was masked by a stronger independent CW inside the receive search");
    const auto wrong_address = capture(90s, 80.);
    require(std::ranges::none_of(wrong_address, [](const Receipt& receipt) {
            return receipt.decision == Decision::data || receipt.decision == Decision::complete;
        }), "Matrix Sub9 admitted a mismatched UTC address");
}

void ic7100_link_and_reception(double shift_hz) {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const Profile geometry{.address_mode = AddressMode::utc};
    const LinkInputs link{.transmit_dbm = 46.020599913279625, .path_loss_db = 200., .noise_dbm_hz = -174.,
        .reserve_db = 3., .shift_hz = shift_hz, .baseband_oscillator = "crystal", .shift_oscillator = "ic-7100",
        .spread = "hf-best"};
    const auto band = "Matrix " + std::to_string(static_cast<unsigned>(shift_hz / 1e6)) + " MHz";
    const bool uhf = shift_hz == 450e6;
    const double rf_tolerance = shift_hz / 1e6; // Two endpoints each within 0.5 ppm.
    const auto plan = plan_link(link, geometry);
    require(plan.fits, band + " rejected the IC-7100 link: " + plan.limit);

    const auto& profile = plan.profile;
    const auto center = profile.receive_audio_center_hz();
    const auto first = profile.position_begin();
    const auto last = first + profile.position_extent() - 1;
    require(profile.iq_rate() == 8000 && profile.coded_mfsk && profile.position_count() == 32 &&
            profile.fsk_rate_hz() >= 6.25 && profile.tone_spacing_hz() == 62.5 && !profile.wide_audio_capture() &&
            plan.search.spread && plan.search.spread_bins == (uhf ? 16u : 6u) &&
            plan.word_seconds <= (uhf ? 98.304 : 131.072) * std::pow(10., .6) &&
            !plan.requires_automatic_tuning && !plan.recommended_lead_in_repeats &&
            plan.uncompensated_rf_error_hz == rf_tolerance && plan.search.carrier_radius_hz > rf_tolerance &&
            plan.search.carrier_slew_hz_per_second && *plan.search.carrier_slew_hz_per_second >= .004 * rf_tolerance &&
            plan.search.clock_trial_ppm == 100.f && plan.margin_db >= link.reserve_db &&
            plan.minimum_capture_audio_hz <= center + profile.position_hz(first) - plan.carrier_error_hz &&
            plan.maximum_capture_audio_hz >= center + profile.position_hz(last) + plan.carrier_error_hz &&
            plan.minimum_capture_audio_hz >= wide_offset_audio_low_hz &&
            plan.maximum_capture_audio_hz <= wide_offset_audio_high_hz && spread_compatible(profile, link.spread),
            band + " plan lost independent SSB MFSK, declared oscillator allowances or link reserve");
    const auto explicit_search = plan_search_for_profile(link, profile);
    require(explicit_search.carrier_radius_hz == plan.search.carrier_radius_hz &&
            explicit_search.carrier_slew_hz_per_second == plan.search.carrier_slew_hz_per_second &&
            explicit_search.wide_offset_guard_hz == plan.search.wide_offset_guard_hz &&
            explicit_search.spread_bins == plan.search.spread_bins &&
            explicit_search.wide_offset_section_bins == plan.search.wide_offset_section_bins,
            band + " manual receive planning changed the Auto search");

    if (uhf) {
        auto outside_capture = link;
        outside_capture.shift_oscillator = "cb-ssb";
        const auto rejected = plan_link(outside_capture, geometry);
        require(!rejected.fits, "Matrix accepted ±18 kHz of RF uncertainty in its SSB receive capture");
        for (auto defect : {0, 1, 2}) {
            auto invalid = plan.search;
            if (defect == 0) invalid.spread_bins = 8;
            if (defect == 1) invalid.carrier_slew_hz_per_second.reset();
            if (defect == 2) invalid.wide_offset_guard_hz -= 1.f;
            try {
                Receiver rx(profile, datapump::Crypto::amateur(), invalid);
            } catch (const datapump::Error&) {
                continue;
            }
            throw std::runtime_error("Matrix MFSK accepted missing spectral, motion or filter coverage");
        }
    }

    constexpr std::array<std::uint16_t, 1> word_341{341}, word_173{173};
    constexpr std::array<std::uint16_t, 2> continued_words{341, 173};
    struct Case {
        unsigned seed;
        int sign;
        std::span<const std::uint16_t> payloads;
        std::chrono::milliseconds scheduled_offset;
        double arrival_seconds;
    };
    const Case late_cold_arrival{16176, -1, word_173, 0ms, 60.};
    const Case stronger_continuation{7633, 1, continued_words, 29ms, 2.23};
    const std::array vhf_cases{late_cold_arrival, stronger_continuation};
    const std::array uhf_cases{Case{16176, -1, word_173, 0ms, 2.23}, Case{16176, -1, word_173, 0ms, 10.1},
        late_cold_arrival, Case{16176, -1, word_341, 29ms, 2.23}, stronger_continuation};
    const auto cases = uhf ? std::span<const Case>(uhf_cases) : std::span<const Case>(vhf_cases);
    const auto key = datapump::Crypto::amateur();
    auto search = plan.search;
    search.compute = Compute::cpu;
    search.workers = 4;
    search.workspace_bytes = 192u * 1024 * 1024;
    search.quiet_slots = 1;
    search.keep_detector = false;
    search.keep_tone_scope = false;
    // Keep the old 192 MiB test as an admission check. More physical
    // interleaver history plus the simulator's two diffusion slabs need
    // up to 256 MiB here. Never override a live receiver's budget.
    const auto source = simulation_source_workspace_bytes(profile, 2);
    const auto required = estimate_workspace_bytes(profile, search,
        {.workers=search.workers, .simulation_source_bytes=source,
         .worker_stack_bytes=datapump::execution::worker_stack_bytes()});
    bool refused = false;
    try { check_operation_workspace(profile, search, source); }
    catch (const datapump::Error& error) {
        refused = std::string_view(error.what()).find("DSP workspace") != std::string_view::npos;
    }
    require(profile.mfsk_interleave_depth() >= 4 && refused == (required > *search.workspace_bytes),
            "IC-7100 stress geometry lost its multiword history or workspace guard");
    if (refused) search.workspace_bytes = 256u * 1024 * 1024;
    for (const auto& [seed, sign, payloads, scheduled_offset, arrival_seconds] : cases) {
        // These seeds place RF near each signed tolerance edge while the
        // declared crystal clock and aperiodic oscillator motion remain active.
        Simulation channel{.block_en0_db = plan.block_en0_db, .seed = seed, .arrival_seconds = arrival_seconds};
        apply_declared_simulation(channel, plan);
        channel.scheduled_data_utc = UtcTime{1'800'000'000s} + scheduled_offset;
        channel.capture_clock_offset = -sign * 5750ms;
        if (payloads.size() > 1) {
            const auto dwell = plan.word_seconds / profile.tone_count();
            channel.path_gains = {{{arrival_seconds + plan.word_seconds + dwell, plan.word_seconds - 2 * dwell}, 6.}};
        }
        require(channel.channel == Channel::diffuse && channel.oscillators && channel.oscillators->wander &&
                !channel.oscillators->tuned_rf_error_hz,
                "Matrix simulation omitted the diffuse channel or narrowed the declared oscillator range");
        std::optional<SimulationOscillatorReport> oscillator;
        std::vector<Receipt> events;
        const auto processing = simulate(profile, key, search, payloads, channel, [&](SessionUpdate update) {
            if (update.oscillators) oscillator = update.oscillators;
            for (auto& event : update.receipts)
                if (event.decision == Decision::data || event.decision == Decision::complete)
                    events.push_back(std::move(event));
        });
        require(oscillator && oscillator->observed_samples == processing.received &&
                sign * (sign > 0 ? oscillator->maximum_rf_hz : oscillator->minimum_rf_hz) > (430. / 450.) * rf_tolerance &&
                std::max(-oscillator->minimum_carrier_slew_hz_per_second,
                         oscillator->maximum_carrier_slew_hz_per_second) > (.1 / 450.) * rf_tolerance,
                band + " replay missed oscillator motion near the signed RF tolerance edge");
        const auto opening = utc_data_start_at_or_after(*channel.scheduled_data_utc, profile.utc_opening_period());
        const auto data_address = utc_transmit_word_address(profile, opening, 0);
        const auto quiet_address = utc_transmit_word_address(profile, opening, payloads.size());
        const auto recovered = [&] {
            if (events.size() != payloads.size() + 1 || processing.projection_route != "CPU MFSK short-look power" ||
                processing.input_gaps)
                return false;
            for (std::size_t word = 0; word < payloads.size(); ++word) {
                const auto& event = events[word];
                if (event.decision != Decision::data || event.acquired != (word == 0) || event.payload != payloads[word] ||
                    event.ordinal != utc_transmit_word_address(profile, opening, word)) return false;
            }
            return events.back().decision == Decision::complete && events.back().ordinal == quiet_address &&
                events.back().scored_through > events[payloads.size() - 1].scored_through + profile.block_samples() / 2;
        }();
        if (!recovered) {
            auto diagnostic = band + " replay lost DATA at address " + std::to_string(data_address) +
                " or quiet at address " + std::to_string(quiet_address) + " with seed " + std::to_string(seed) +
                ", arrival " + std::to_string(arrival_seconds) + " s and " + std::to_string(processing.input_gaps) +
                " gaps. Expected words";
            for (const auto word : payloads) diagnostic += " " + std::to_string(word);
            for (const auto& event : events) {
                diagnostic += " [address " + std::to_string(event.ordinal) + ", word " +
                    std::to_string(event.payload.value_or(words)) + ", carrier " + std::to_string(event.carrier_hz) +
                    " Hz, onset " + std::to_string(event.first_sample / profile.iq_rate_hz()) + " s, scored from " +
                    std::to_string(event.score_first_sample / profile.iq_rate_hz()) + " s, score " +
                    std::to_string(event.score) + "/" + std::to_string(event.cutoff) + "]";
            }
            throw std::runtime_error(diagnostic);
        }
    }

    auto hopping = link;
    hopping.fhss = {.mode = FhssMode::fcc, .dwell_ms = 400};
    const auto packed = plan_link(hopping, geometry);
    auto blind = packed.search;
    blind.acquisition_window_samples = 2560;
    blind.quiet_slots = 1;
    Simulation burst{.block_en0_db = packed.block_en0_db, .seed = 15965, .arrival_seconds = .168};
    apply_declared_simulation(burst, packed);
    burst.scheduled_data_utc = utc_data_start_at_or_after(UtcTime{1'800'000'000s}, packed.profile);
    burst.capture_clock_offset = -5750ms;
    std::vector<Receipt> received;
    const auto processing = simulate(packed.profile, key, blind, word_341, burst, [&](SessionUpdate update) {
        for (auto& event : update.receipts) received.push_back(std::move(event));
    });
    require(packed.fits && packed.profile.coded_mfsk && packed.profile.fhss.dwell_ms == 400 &&
            !processing.input_gaps && received.size() == 2 && received.front().payload == 341 &&
            received.back().decision == Decision::complete && received.back().scored_through > received.front().scored_through,
            band + " blind hopping MFSK failed to recover DATA and score the quiet slot");
}

void vhf_cb_wide_if_and_rf_restart(bool aurora_worst = false, bool check_wrong_key = false) {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const Profile geometry{.address_mode = AddressMode::utc};
    const LinkInputs link{.transmit_dbm = 46.020599913279625, .path_loss_db = 190., .noise_dbm_hz = -174.,
        .reserve_db = 3., .shift_hz = 144e6, .baseband_oscillator = "crystal", .shift_oscillator = "cb-ssb",
        .spread = aurora_worst ? "aurora-worst" : "hf-midlatitude-moderate"};
    auto legacy = link;
    legacy.wide_eme_capture = true;
    const auto legacy_plan = plan_link(legacy, geometry, Waveform::fast_62);
    const auto plan = aurora_worst ? plan_link(link, geometry) : legacy_plan;
    require(plan.fits, "Matrix VHF CB-class rejected " + std::string(link.spread) + ": " + plan.limit);
    const auto& profile = plan.profile;
    constexpr double rf_tolerance = 5760.; // Pairwise 40 ppm at 144 MHz.
    if (aurora_worst) {
        require(!legacy_plan.fits && profile.waveform == Waveform::fast_62_125 &&
                profile.tone_spacing_hz() == 125. && spread_compatible(profile, link.spread) &&
                (profile.cells_per_tone == 32 || profile.cells_per_tone == 64) &&
                plan.search.wide_offset_flat_spread && plan.doppler_hz == 55. && plan.delay_ms == 11.,
                "Matrix did not select a direct wide waveform with adequate Aurora Worst spacing and hold");
        auto beyond_audio_band = link;
        beyond_audio_band.shift_hz = 200e6;
        const auto out_of_band = plan_link(beyond_audio_band, geometry);
        require(!out_of_band.fits && out_of_band.limit.find("44.1 kHz") != std::string::npos,
                "Matrix reported a spread mismatch when the compatible waveform exceeds the 44.1 kHz passband");
    } else {
        require(profile.waveform == Waveform::fast_62 && plan.word_seconds == 16.384 &&
                plan.doppler_hz == .5 && plan.delay_ms == 1.,
                "Matrix changed the explicit VHF CB-class HF Typical waveform");
        auto outside_capture = link;
        outside_capture.shift_hz = 450e6;
        const auto uhf = plan_link(outside_capture, geometry);
        require(!uhf.fits && std::abs(uhf.uncompensated_rf_error_hz - 18'000.) < 1.e-8,
                "Matrix accepted the UHF CB-class envelope inside a narrower untuned capture");
        const auto automatic = plan_link(link, geometry);
        require(automatic.fits && automatic.profile.tone_spacing_hz() == 62.5 &&
                automatic.profile.position_count() == 32 && automatic.profile.cells_per_tone == 64 &&
                automatic.estimated_receiver_work < legacy_plan.estimated_receiver_work &&
                plan_search_for_profile(link, automatic.profile).carrier_restart_bins.has_value(),
                "Matrix did not preserve the larger keyed pool while gaining receiver headroom on HF Typical");
    }
    require(profile.wide_eme_capture && profile.iq_rate() == 32000 &&
            plan.margin_db >= link.reserve_db && plan.simulation_channel == Channel::diffuse &&
            !plan.requires_automatic_tuning &&
            !plan.recommended_lead_in_repeats && std::abs(plan.uncompensated_rf_error_hz - rf_tolerance) < 1.e-8 &&
            plan.search.carrier_radius_hz >= rf_tolerance && plan.search.carrier_slew_hz_per_second &&
            *plan.search.carrier_slew_hz_per_second >= 1.92f && !plan.declared_oscillators.tuned_rf_error_hz &&
            plan.search.carrier_restart_bins.has_value() &&
            plan.minimum_capture_audio_hz >= profile.capture_audio_low_hz() &&
            plan.maximum_capture_audio_hz <= 19'845.,
            "Matrix VHF CB-class plan lost its direct wide capture, diffuse spread or full oscillator allowance");
    const auto explicit_search = plan_search_for_profile(link, profile);
    require(explicit_search.wide_eme_carrier_bank && explicit_search.carrier_radius_hz == plan.search.carrier_radius_hz &&
            explicit_search.carrier_slew_hz_per_second == plan.search.carrier_slew_hz_per_second &&
            explicit_search.wide_offset_guard_hz == plan.search.wide_offset_guard_hz &&
            explicit_search.spread_bins == plan.search.spread_bins &&
            explicit_search.carrier_restart_bins == plan.search.carrier_restart_bins,
            "Matrix VHF CB-class manual receive planning changed the Auto search");

    auto search = plan.search;
    search.compute = Compute::cpu;
    search.workers = 4;
    search.quiet_slots = 1;
    search.keep_detector = false;
    search.keep_tone_scope = false;
    const auto key = datapump::Crypto::amateur();
    constexpr std::array<std::uint16_t, 1> payloads{341};
    constexpr auto opening = UtcTime{1'800'000'000s};
    const auto replay = [&](double direction, bool wrong_key) {
        Simulation channel{.block_en0_db = plan.block_en0_db, .seed = 151795, .arrival_seconds = .37};
        apply_declared_simulation(channel, plan);
        channel.scheduled_data_utc = opening;
        channel.wrong_key_control = wrong_key;
        channel.radio_restart = SimulationRadioRestart{
            5. / 16. * plan.word_seconds, 7. / 32. * plan.word_seconds, -.95 * direction, .95 * direction};
        std::vector<Receipt> events;
        std::optional<SimulationOscillatorReport> oscillator;
        const auto processing = simulate(profile, key, search, payloads, channel, [&](SessionUpdate update) {
            if (update.oscillators) oscillator = std::move(update.oscillators);
            for (auto& receipt : update.receipts)
                if (receipt.decision == Decision::data || receipt.decision == Decision::complete)
                    events.push_back(std::move(receipt));
        });
        require(oscillator && oscillator->observed_samples == processing.received && oscillator->rf_bound_ppm == 40. &&
                oscillator->wander && !oscillator->tuned_rf_error_hz && oscillator->radio_restart &&
                -direction * oscillator->radio_restart->rf_before_hz.value_or(0.) > .9 * rf_tolerance &&
                direction * oscillator->radio_restart->rf_after_hz.value_or(0.) > .9 * rf_tolerance,
                "Matrix VHF CB-class simulation did not restart near the opposite end of its RF tolerance");
        if (aurora_worst) {
            std::cout << "Matrix VHF CB-class Aurora Worst " << (wrong_key ? "wrong key, " : "")
                      << (direction > 0. ? "upward" : "downward") << " RF return: "
                      << events.size() << " DATA and closure receipts, " << processing.carrier_restart_words
                      << " split-restart words, " << processing.simulation_work->receiver_seconds << " s receiver time for "
                      << processing.received / profile.iq_rate_hz() << " s of input\n";
        }
        if (wrong_key) {
            require(!processing.input_gaps && events.empty() &&
                    (processing.carrier_restart.assignments > 0 || processing.carrier_restart_quiet_bounds > 0),
                    "Matrix VHF CB-class admitted wrong-key DATA or closure");
            return;
        }
        require(!processing.input_gaps && events.size() == 2 &&
                events[0].decision == Decision::data && events[0].acquired && events[0].payload == payloads.front() &&
                events[0].ordinal == utc_transmit_word_address(profile, opening, 0) &&
                events[1].decision == Decision::complete && events[1].ordinal == utc_transmit_word_address(profile, opening, 1) &&
                events[1].scored_through > events[0].scored_through + profile.block_samples() / 2,
                "Matrix VHF CB-class replay lost DATA or physical quiet after a frequency-changing restart");
    };
    replay(-1., false);
    replay(1., false);
    if (check_wrong_key) replay(1., true);
}

} // namespace

int main(int argc, const char* const* argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--held-clock") {
            held_clock_tolerance();
            std::cout << "Matrix held clock and matched drain validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--rolling-live-gpu") {
            rolling_live_projection(true);
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--no-accelerator") {
            no_accelerator_reception();
            rolling_live_projection();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--helper-carrier") {
            console_beacon_simulations();
            denser_mfsk_carrier_boundaries();
            denser_mfsk_preserves_data_and_physical_quiet();
            mfsk_persistent_in_band_signals();
            mfsk_strong_carrier_keeps_data_sensitivity();
            console_carrier_simulation_and_preview();
            console_carrier_observed_after_channel();
            console_carrier_power_and_timing();
            console_carrier_preserves_quiet_slots();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--clock-sync") {
            utc_calendar_reacquires_from_capture();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--fhss") {
            eme_fhss_blind_acquisition();
            matrix_fhss_loss();
            matrix_fhss_packed_loss();
            matrix_fhss_short_dwell_reception();
            matrix_fhss_packed_reception();
            matrix_fhss_fractional_dwell();
            matrix_fhss_sampled_oscillators();
            matrix_fhss_delayed_retune();
            matrix_fhss_carrier_phase();
            matrix_fhss_tracking();
            matrix_fhss_obstructed_mfsk();
            matrix_fhss_packed_utc_stride();
            matrix_fhss_reception();
            std::cout << "Matrix FHSS reception validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--tone-scope") {
            scope_timebase_scales_with_frequency_spacing();
            narrow_tone_scope();
            rolling_long_tone_utc_reception();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--satellite-carrier") {
            matrix_satellite_carrier_tracking();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--channel-identity") {
            matrix_private_train_bounds();
            matrix_private_simulation_admission();
            matrix_channel_identity_reception();
            std::cout << "Matrix channel identity reception validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--overlap") {
            simulated_wrong_key_overlap_levels();
            std::cout << "Matrix wrong-key overlap validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--carrier-restart") {
            carrier_restart_nominates_both_fragments();
            std::cout << "Matrix carrier restart validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--false-admissions") {
            false_admission_simulation();
            std::cout << "Matrix false-admission simulation validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--coherent-openings") {
            coherent_utc_openings();
            std::cout << "Matrix coherent UTC opening validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--oscillator-planning") {
            environmental_carrier_planning();
            std::cout << "Matrix oscillator planning validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--vhf") {
            ic7100_link_and_reception(144e6);
            vhf_cb_wide_if_and_rf_restart();
            std::cout << "Matrix VHF simulation validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--ssb-filter") {
            ssb_filter_simulation();
            std::cout << "Matrix SSB filter validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--vhf-aurora") {
            vhf_cb_wide_if_and_rf_restart(true, true);
            std::cout << "Matrix VHF CB-class Aurora Worst simulation validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--uhf") {
            ic7100_link_and_reception(450e6);
            std::cout << "Matrix UHF simulation validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--eme-tuning") {
            automatic_tuner_recenters_from_keyed_data();
            automatic_eme_tuning_from_outside_capture();
            std::cout << "Matrix automatic EME tuning validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--eme") {
            eme_rf_references_and_external_tuning();
            coarse_wide_eme_half_tone_acquisition();
            std::cout << "Matrix EME simulation validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--sub9-interference") {
            matrix_sub9_interference::run(true);
            std::cout << "Matrix Sub9 interference validation passed\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--sub9") {
            matrix_sub9_interference::run();
            sub9_link_budget_shortfall();
            sub9_automatic_tone_hold();
            sub9_placement_tail();
            sub9_best_interrupted_acquisition();
            sub9_moderate_interrupted_acquisition();
            sub9_blind_utc_capture();
            sub9_simulated_channel();
            sub9_no_spread_simulation();
            std::cout << "Matrix Sub9 simulation validation tests passed\n";
            return 0;
        }
        require(argc == 1, "Unsupported Matrix simulation test argument");
        matrix_sub9_interference::run();
        sub9_link_budget_shortfall();
        sub9_automatic_tone_hold();
        sub9_placement_tail();
        sub9_best_interrupted_acquisition();
        sub9_moderate_interrupted_acquisition();
        sub9_blind_utc_capture();
        matrix_private_train_bounds();
        matrix_private_simulation_admission();
        ssb_filter_simulation();
        simulation_admits_workspace_before_rendering();
        rate_only_carrier_geometry();
        rate_only_carrier_reception();
        carrier_restart_nominates_both_fragments();
        environmental_carrier_planning();
        ic7100_link_and_reception(144e6);
        ic7100_link_and_reception(450e6);
        vhf_cb_wide_if_and_rf_restart();
        vhf_cb_wide_if_and_rf_restart(true);
        automatic_tuner_recenters_from_keyed_data();
        eme_rf_references_and_external_tuning();
        coarse_wide_eme_half_tone_acquisition();
        automatic_link_plan();
        declared_channel_simulation();
        diffuse_channel_realization();
        deep_utc_acquisition();
        gpsdo_diffuse_link_plan();
        interleaved_weak_link_boundary();
        diffuse_rolling_checkpoint();
        declared_spread_weak_link_planning();
        compact_rolling_link_for_ic7100();
        wide_offset_link_planning();
        wide_offset_diffuse_reception();
        aurora_two_visit_daily_link_planning();
        crystal_wide_if_planning();
        crystal_wide_if_diffuse_reception();
        held_common_doppler_acquisition();
        merged_rolling_power();
        rolling_long_tone_utc_reception();
        rolling_live_projection();
        rolling_stationary_gpu_reception();
        rolling_interleaved_tone_reception();
        spread_selection_plan();
        automatic_plan_respects_work_and_workspace_bands();
        automatic_compact_word_respects_reserve_and_search_work();
        automatic_flat_word_respects_reserve_and_search_work();
        cover_geometry();
        helper_is_independent();
        console_beacon_simulations();
        console_carrier_simulation_and_preview();
        console_carrier_observed_after_channel();
        denser_mfsk_carrier_boundaries();
        denser_mfsk_preserves_data_and_physical_quiet();
        mfsk_persistent_in_band_signals();
        mfsk_strong_carrier_keeps_data_sensitivity();
        console_carrier_power_and_timing();
        console_carrier_preserves_quiet_slots();
        simulated_tx_scope_bound();
        simulation_uses_fresh_gaussian_background();
        false_admission_simulation();
        simulation_interleaved_transmit_source();
        parallel_long_simulation_preserves_channel();
        simulated_path_gain_and_impulses();
        simulated_data_outages();
        simulated_wrong_key_overlap_levels();
        simulated_data_outage_rf_returns();
        utc_simulation_clocks();
        sub9_simulated_channel();
        sub9_no_spread_simulation();
        waveform_spread_reception();
        fast_waveform_affine_reception();
        run();
        coherent_utc_openings();
        fine_phase_acquisition();
        utc_calendar_reacquires_from_capture();
        matrix_channel_identity_reception();
        eme_fhss_blind_acquisition();
        matrix_fhss_loss();
        matrix_fhss_packed_loss();
        matrix_fhss_short_dwell_reception();
        matrix_fhss_packed_reception();
        matrix_fhss_fractional_dwell();
        matrix_fhss_sampled_oscillators();
        matrix_fhss_delayed_retune();
        matrix_fhss_carrier_phase();
        matrix_fhss_tracking();
        matrix_satellite_carrier_tracking();
        matrix_fhss_obstructed_mfsk();
        matrix_fhss_packed_utc_stride();
        fast_coded_mfsk_reception();
        coded_mfsk_clock_refresh();
        guarded_mfsk_reception();
        coded_mfsk_hf_reception();
        matrix_fhss_reception();
        coarse_group_ordering();
        receive_partition_invariance();
        held_clock_tolerance();
        held_quiet_batch_parity();
        affine_projection_reuse();
        shared_held_cell_projection();
        automatic_projection_discovery();
        projection_discovery_uses_available_routes();
        coarse_shift_layout_retains_faster_route();
        scope_timebase_scales_with_frequency_spacing();
        narrow_tone_scope();
        std::cout << "Matrix simulation validation tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
