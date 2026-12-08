#include "datapump/crypto.hpp"
#include "datapump/matrix/preview.hpp"
#include "datapump/matrix/session.hpp"
#include "../src/matrix/cover.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

void receive_partition_invariance() {
    using namespace datapump::matrix;
    Profile profile;
    profile.copies = 1;
    Search search;
    search.ordinal_count = 1;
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
    require(scope.scope_iq.size() == 2 * cell_samples && scope.scope_first_sample == scope.first_sample &&
            std::ranges::equal(scope.scope_iq, std::span(noisy).subspan(scope.scope_first_sample, scope.scope_iq.size())),
            "Matrix scope did not retain the original observed IQ at the DATA decision");

    std::array<std::uint8_t, 64> serpent{}, aes{};
    serpent.fill(0x5a);
    aes.fill(0x93);
    const auto wrong_key = datapump::Crypto::from_independent_roots(serpent, aes);
    const std::array<std::optional<float>, 3> covariance_widths{std::nullopt, .5f, 100.f};
    for (const auto width : covariance_widths) {
        auto wrong_search = search;
        wrong_search.diffuse_covariance_hz = width;
        wrong_search.acquisition_window_samples = 1280;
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
    const auto fit = estimate_helper(std::span(beacon).first(lead + 2048), 6.f);
    require(fit && std::abs(fit->carrier_hz) < .02, "Matrix did not measure the actual transmitted Helper pair");

    Search search;
    search.ordinal_count = 1;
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

void fine_phase_acquisition() {
    using namespace datapump::matrix;
    const Profile profile;
    const auto key = datapump::Crypto::amateur();
    const std::array<std::uint16_t, 1> payloads{173};
    Search search;
    search.first_ordinal = profile.epoch;
    search.ordinal_count = 1;
    search.carrier_radius_hz = 4.6875f;
    search.acquisition_window_samples = 13;
    search.workers = 2;
    search.compute = Compute::cpu;
    search.keep_detector = false;

    Simulation channel;
    channel.channel = Channel::flat;
    channel.block_en0_db = 18;
    channel.carrier_hz = 4.6875;
    channel.drift_hz_per_second = 0;
    channel.clock_ppm = 0;
    channel.arrival_seconds = 0.001171875;
    channel.delay_ms = 0;
    channel.spread_hz = 0;

    std::vector<Decision> decisions;
    const auto record = [&](SessionUpdate update) {
        for (const auto& receipt : update.receipts) {
            decisions.push_back(receipt.decision);
            if (receipt.decision == Decision::data) {
                require(receipt.payload == payloads.front(), "Matrix fine phase admitted the wrong word");
                require(receipt.coherent_window > 0, "Matrix fine phase fixture lost coherent acquisition");
            }
        }
    };
    const auto coarse = simulate(profile, key, search, payloads, channel, record);
    require(coarse.acquisition_exhausted && decisions.empty(),
            "Matrix coarse control did not exhaust the declared acquisition window");

    search.fine_phase_search = true;
    (void)simulate(profile, key, search, payloads, channel, record);
    require(decisions == std::vector{Decision::data, Decision::quiet, Decision::complete},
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
    known_calendar.spread = false;
    const std::array<std::uint16_t, 2> payloads{173, 991};
    std::vector<std::uint16_t> recovered;
    bool physical_completion = false;
    bool complete_after_last_word = false;
    unsigned completion_count = 0;
    std::size_t observed_samples = 0;
    const auto result = simulate(short_word, key, known_calendar, payloads, configured,
        [&](SessionUpdate update) {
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
        });
    require(recovered == std::vector<std::uint16_t>(payloads.begin(), payloads.end()),
            "known-calendar Matrix simulation did not recover consecutive words");
    require(physical_completion, "Matrix simulation did not score two quiet blocks to completion");
    require(completion_count == 1, "Matrix simulation closed before all DATA or more than once");
    require(complete_after_last_word, "Matrix simulation closed before the final DATA word");
    require(observed_samples >= short_word.block_samples() * 4,
            "Matrix simulation omitted the active word or physical quiet observations");
    require(result.received == observed_samples, "Matrix simulation processing report has stale sample count");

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
    (void)simulate(short_word, key, blind, std::span(payloads).first(1), impaired,
        [&](SessionUpdate update) {
            for (const auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data && receipt.payload)
                    blind_recovered.push_back(*receipt.payload);
                if (receipt.decision == Decision::complete) blind_complete = true;
            }
        });
    require(blind_recovered == std::vector<std::uint16_t>{payloads.front()},
            "blind Matrix simulation missed a fractional-start, off-bin DATA word");
    require(blind_complete, "blind Matrix simulation did not finish after physical quiet scoring");

    short_word.hopping = true;
    blind_recovered.clear();
    blind_complete = false;
    (void)simulate(short_word, key, blind, std::span(payloads).first(1), impaired,
        [&](SessionUpdate update) {
            for (const auto& receipt : update.receipts) {
                if (receipt.decision == Decision::data && receipt.payload)
                    blind_recovered.push_back(*receipt.payload);
                if (receipt.decision == Decision::complete) blind_complete = true;
            }
        });
    require(blind_recovered == std::vector<std::uint16_t>{payloads.front()} && blind_complete,
            "hopped Matrix simulation did not recover DATA and finish on scored quiet");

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

} // namespace

int main() {
    try {
        cover_geometry();
        helper_is_independent();
        run();
        fine_phase_acquisition();
        receive_partition_invariance();
        std::cout << "Matrix simulation validation tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
