#include "datapump/matrix/session.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/background_noise.hpp"
#include "datapump/crypto.hpp"
#include "datapump/execution.hpp"

#include "channel_random_process.hpp"
#include "channel_spread.hpp"
#include "matrix/cover.hpp"
#include "matrix/fractional.hpp"
#include "matrix/observation.hpp"
#include "matrix/tone_observation.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>

namespace datapump::matrix {
namespace {

constexpr std::size_t input_chunk = 4096;
static_assert(input_chunk % cell_samples == 0);
constexpr double tau = 2 * std::numbers::pi;

Crypto wrong_key_fixture() {
    std::array<std::uint8_t, 64> serpent{}, aes{};
    serpent.fill(0x5a);
    aes.fill(0x93);
    return Crypto::from_independent_roots(serpent, aes);
}

struct RenderedSource {
    std::vector<Sample> samples;
    std::size_t data_start = 0;
    std::size_t horizon = 0; // Includes logical DATA quiet slots, not stored zeros.
};

struct SourceSchedule {
    std::uint64_t first_ordinal;
    std::optional<UtcTime> first_data_utc;
};

SourceSchedule simulation_source_schedule(const Profile& profile, const Search& search,
                                          const Simulation& settings, std::size_t slots) {
    if (profile.address_mode == AddressMode::utc) {
        if (settings.source_ordinal_offset != 0)
            throw std::invalid_argument("UTC Matrix simulation uses a scheduled DATA time instead of an ordinal offset");
        constexpr UtcTime synthetic_start{std::chrono::seconds{1'800'000'000}};
        const auto slot = profile.utc_slot();
        const auto start = utc_data_start_at_or_after(settings.scheduled_data_utc.value_or(synthetic_start),
                                                     profile.utc_opening_period());
        if (slots > static_cast<std::uint64_t>((UtcTime::max() - start) / slot))
            throw std::invalid_argument("Matrix simulation source schedule exceeds the supported UTC range");
        return {utc_transmit_word_address(profile, start, 0), start};
    }
    if (settings.scheduled_data_utc || settings.capture_clock_offset != std::chrono::nanoseconds::zero())
        throw std::invalid_argument("Matrix simulation UTC settings require the UTC address mode");
    if (settings.source_ordinal_offset >= search.ordinal_count)
        throw std::invalid_argument("Matrix source opening ordinal must be inside the configured acquisition menu");
    if (search.configured_start && settings.source_ordinal_offset != 0)
        throw std::invalid_argument("Configured-start Matrix comparison requires the selected ordinal");
    const auto remaining = std::numeric_limits<std::uint64_t>::max() - search.first_ordinal;
    if (settings.source_ordinal_offset > remaining || slots > remaining - settings.source_ordinal_offset)
        throw std::invalid_argument("Matrix simulation source ordinal range overflows");
    return {search.first_ordinal + settings.source_ordinal_offset, std::nullopt};
}

UtcTime simulation_capture_utc(const Profile& profile, const Simulation& settings, UtcTime scheduled_data,
                               std::size_t data_start, double clock_scale, std::size_t output_count) {
    using namespace std::chrono;
    // Invert the channel's affine sample mapping at the direct DATA arrival.
    const auto data_arrival = round<nanoseconds>(duration<double>{
        (double(data_start) / profile.iq_rate() + settings.arrival_seconds) / clock_scale});
    const auto scheduled = scheduled_data.time_since_epoch().count();
    const auto bias = settings.capture_clock_offset.count();
    constexpr auto maximum = nanoseconds::max().count();
    if (bias > maximum - scheduled || scheduled + bias < data_arrival.count())
        throw std::invalid_argument("Matrix simulation capture time lies outside the supported UTC range");
    const auto capture = scheduled + bias - data_arrival.count();
    const auto ns_per_sample = nanoseconds(seconds{1}).count() / profile.iq_rate();
    if (output_count - 1 > static_cast<std::uint64_t>((maximum - capture) / ns_per_sample))
        throw std::invalid_argument("Matrix simulation capture exceeds the supported UTC range");
    return UtcTime{nanoseconds{capture}};
}

void add_cover(std::vector<Sample>& source, std::size_t data_start, std::size_t active_samples,
               const Profile& profile, const Simulation& settings) {
    detail::cover::add(std::span(source).subspan(data_start, active_samples), profile,
                       settings.cover_power_ratio, settings.cover_fixture_seed);
}

void observe_transmitted_tail(std::span<const Sample> source, const Profile& profile, const Crypto& key,
                              std::uint64_t first_ordinal, std::optional<std::uint64_t> utc_opening,
                              std::span<const std::uint16_t> payloads,
                              std::uint64_t data_start, const Observe& observe,
                              const ObserveTone& observe_tone, std::stop_token stop) {
    if ((!observe && !observe_tone) || source.empty() || stop.stop_requested()) return;
    constexpr std::size_t max_rows = 512;
    const auto cells = 1 + (source.size() - 1) / cell_samples;
    try {
        std::optional<modem::detail::search_fft::FloatPlan> plan;
        if (observe) plan.emplace(cell_samples);
        detail::TransmitToneObserver tones(profile, key, first_ordinal, payloads, data_start, observe_tone,
                                           false, utc_opening);
        for (auto cell = cells - std::min(cells, max_rows); cell < cells; ++cell) {
            if (cell % 32 == 0) execution::checkpoint();
            if (stop.stop_requested()) return;
            CaptureRow row;
            row.first_sample = cell * cell_samples;
            row.sample_count = std::min<std::size_t>(cell_samples, source.size() - row.first_sample);
            std::ranges::copy(source.subspan(row.first_sample, row.sample_count), row.iq.begin());
            if (stop.stop_requested()) return;
            tones.append(row);
            if (observe && !stop.stop_requested()) {
                detail::measure_capture_row(row, *plan);
                observe(std::move(row));
            }
        }
    } catch (...) {
        // An optional display observer cannot fail the receiver simulation.
    }
}

RenderedSource render_source(const Profile& profile, const Crypto& key,
                             std::uint64_t first_ordinal, std::optional<std::uint64_t> utc_opening,
                             std::span<const std::uint16_t> payloads,
                             unsigned quiet_slots,
                             const Simulation& settings, std::stop_token stop,
                             const Observe& observe, const ObserveTone& observe_tone) {
    RenderedSource rendered;
    auto& source = rendered.samples;
    const auto block = profile.block_samples();
    constexpr std::size_t maximum_source_bytes = 512ULL * 1024 * 1024;
    const auto maximum_samples = maximum_source_bytes / sizeof(Sample);
    if (block > std::numeric_limits<std::size_t>::max() / 2 ||
        payloads.size() > std::numeric_limits<std::size_t>::max() / block)
        throw std::length_error("Matrix simulation source horizon overflows");
    std::size_t lead = 0, tail = 0;
    if (settings.helper) {
        settings.helper->validate();
        if (profile.position_pool != PositionPool::hf_guarded_128 ||
            profile.nominal_shift_hz != 0 || profile.hopping)
            throw std::invalid_argument("Experimental Helper requires the unshifted, non-hopping guarded pool");
        lead = settings.helper->lead_samples();
        tail = settings.helper->tail_samples();
    }
    const auto data_samples = payloads.size() * block;
    if (data_samples > std::numeric_limits<std::size_t>::max() - lead)
        throw std::length_error("Matrix simulation source horizon overflows");
    const auto trailing = std::max(std::size_t(quiet_slots) * block, tail);
    const auto data_start = lead;
    const auto data_end = data_start + data_samples;
    if (trailing > std::numeric_limits<std::size_t>::max() - data_end)
        throw std::length_error("Matrix simulation source horizon overflows");
    const auto physical_end = data_end + tail;
    constexpr auto sinc_padding = detail::fractional_support_samples;
    if (physical_end > maximum_samples || sinc_padding > maximum_samples - physical_end)
        throw std::length_error("Matrix simulation source samples exceed their 512 MiB bound");
    source.reserve(physical_end + sinc_padding);
    source.resize(data_start);
    for (std::size_t message = 0; message < payloads.size(); ++message) {
        if (stop.stop_requested()) throw std::runtime_error("Matrix simulation cancelled");
        execution::checkpoint();
        const auto schedule = detail::transmission_word_schedule(profile, key, first_ordinal, message, utc_opening);
        const auto first = source.size();
        source.resize(first + block);
        modulate_into(profile, schedule, payloads[message], std::span(source).subspan(first, block));
    }
    if (stop.stop_requested()) throw std::runtime_error("Matrix simulation cancelled");
    add_cover(source, data_start, data_samples, profile, settings);
    source.resize(physical_end);
    if (settings.helper)
        mix_helper(source, profile, data_start, data_end, *settings.helper, stop);
    observe_transmitted_tail(source, profile, key, first_ordinal, utc_opening, payloads, data_start,
                             observe, observe_tone, stop);
    source.resize(physical_end + sinc_padding);
    rendered.data_start = data_start;
    rendered.horizon = data_end + trailing;
    return rendered;
}

} // namespace

Processing simulate(const Profile& profile, const Crypto& key, const Search& requested,
                    std::span<const std::uint16_t> payloads, const Simulation& settings,
                    const Update& update, std::stop_token stop, const Observe& observe,
                    const ObserveTone& observe_tone, const Observe& observe_received) {
    profile.validate();
    requested.validate(profile.iq_rate());
    if (payloads.empty()) throw std::invalid_argument("Matrix simulation requires at least one word");
    if (settings.channel != Channel::flat && settings.channel != Channel::two_ray &&
        settings.channel != Channel::diffuse)
        throw std::invalid_argument("Unknown Matrix simulation channel");
    if (!std::isfinite(settings.block_en0_db) || settings.block_en0_db < -40 || settings.block_en0_db > 100 ||
        !std::isfinite(settings.carrier_hz) ||
        !std::isfinite(settings.drift_hz_per_second) || !std::isfinite(settings.clock_ppm) ||
        std::abs(settings.clock_ppm) > 1000 || !std::isfinite(settings.arrival_seconds) ||
        settings.arrival_seconds < 0 || settings.arrival_seconds > 20 ||
        !std::isfinite(settings.delay_ms) || settings.delay_ms < 0 || settings.delay_ms > 500 ||
        !std::isfinite(settings.spread_hz) || settings.spread_hz < 0 || settings.spread_hz > 100)
        throw std::invalid_argument("Invalid Matrix simulation channel settings");
    if (std::abs(settings.carrier_hz) > requested.carrier_radius_hz)
        throw std::invalid_argument("Carrier offset outside receiver search ("+std::to_string(settings.carrier_hz)+
            " Hz vs ±"+std::to_string(requested.carrier_radius_hz)+" Hz)");
    if (!std::isfinite(settings.cover_power_ratio) || settings.cover_power_ratio < 0 || settings.cover_power_ratio > 16)
        throw std::invalid_argument("Matrix cover power ratio must be finite and between 0 and 16");
    if (settings.channel == Channel::flat && (settings.delay_ms != 0 || settings.spread_hz != 0))
        throw std::invalid_argument("Flat Matrix simulation cannot add delay or Doppler spread");
    if (!update) throw std::invalid_argument("Matrix simulation needs a result observer");
    if (requested.configured_start &&
        (settings.arrival_seconds != 0 || settings.carrier_hz != 0 ||
         settings.drift_hz_per_second != 0 || settings.clock_ppm != 0 ||
         settings.capture_clock_offset != std::chrono::nanoseconds::zero() ||
         (settings.helper && settings.helper->lead_seconds != 0)))
        throw std::invalid_argument("Configured-start Matrix comparison requires aligned channel settings");
    if (payloads.size() > message_word_limit())
        throw std::invalid_argument("Matrix simulation exceeds the bounded DATA words per episode");

    const auto schedule = simulation_source_schedule(profile, requested, settings,
        payloads.size() + requested.quiet_slots);
    const auto utc_opening = schedule.first_data_utc
        ? std::optional(utc_opening_address(*schedule.first_data_utc, profile.utc_opening_period())) : std::nullopt;
    std::optional<Crypto> wrong_sender;
    if (settings.wrong_key_control) wrong_sender.emplace(wrong_key_fixture());
    const auto& tx_key = wrong_sender ? *wrong_sender : key;
    auto source = render_source(profile, tx_key, schedule.first_ordinal, utc_opening, payloads,
                                requested.quiet_slots, settings, stop, observe, observe_tone);
    if (stop.stop_requested()) throw std::runtime_error("Matrix simulation cancelled");
    const auto iq_rate = profile.iq_rate();
    const auto delay_samples = settings.delay_ms * iq_rate / 1000.0;
    const double clock_scale = 1.0 + settings.clock_ppm * 1e-6;
    // The final quiet aperture needs future fit and tracking support. Blind
    // DATA tracking can also place that aperture one local fit neighborhood
    // later than the nominal simulation schedule. Keep sampling the channel
    // past both neighborhoods so the receiver can score the physical quiet.
    const auto timing_support = profile.tone_samples() + 4 * (cell_samples / 8);
    const auto timing_guard = requested.configured_start ? timing_support : 2 * timing_support;
    const auto clock_margin_ppm = std::abs(settings.clock_ppm) + requested.clock_trial_ppm;
    const auto clock_margin = static_cast<std::size_t>(
        std::ceil(4 * profile.block_samples() * clock_margin_ppm * 1.001e-6));
    const auto tail_samples = timing_guard + clock_margin +
        static_cast<std::size_t>(std::ceil(delay_samples)) + 2 * detail::fractional_support_samples;
    const double arrival = settings.arrival_seconds * iq_rate;
    const double output_samples = std::ceil((arrival + source.horizon + tail_samples) / clock_scale);
    if (!std::isfinite(output_samples) || output_samples > std::numeric_limits<std::size_t>::max())
        throw std::length_error("Matrix simulation exceeds sample index range");
    const auto output_count = static_cast<std::size_t>(output_samples);
    update({{}, {}, 0, output_count});

    // Keep measured rows throughout the receive timeline, including the first
    // and last cell. Long profiles skip whole rows and preserve sample offsets.
    constexpr std::size_t replay_row_limit = 2048;
    const auto capture_cells = 1 + (output_count - 1) / cell_samples;
    const auto capture_stride = std::max<std::size_t>(1, (capture_cells + replay_row_limit - 3) / (replay_row_limit - 1));
    std::optional<modem::detail::search_fft::FloatPlan> capture_plan;
    if (observe_received) {
        try { capture_plan.emplace(cell_samples, stop); }
        catch (...) { /* Display preparation is optional. */ }
    }
    std::size_t last_capture_end = 0;

    auto search = requested;
    if (utc_opening && search.configured_start) {
        search.first_ordinal = schedule.first_ordinal;
        search.configured_utc_opening = utc_opening;
    }
    Receiver receiver(profile, key, search);
    if (schedule.first_data_utc)
        receiver.set_capture_utc(simulation_capture_utc(profile, settings, *schedule.first_data_utc, source.data_start,
            clock_scale, output_count));
    std::optional<channel_model::detail::FixedGaussianRay> direct, delayed;
    std::optional<modem::detail::SpreadRay> two_ray;
    if (settings.channel == Channel::diffuse && settings.spread_hz > 0) {
        direct.emplace(settings.spread_hz, settings.seed ^ 0x4d41545249584431ULL);
        delayed.emplace(settings.spread_hz, settings.seed ^ 0x4d41545249584432ULL);
    } else if (settings.channel == Channel::two_ray) {
        two_ray.emplace(iq_rate, settings.spread_hz, settings.seed ^ 0x4d41545249585452ULL);
    }

    std::complex<double> static_direct{}, static_delayed{};
    if (settings.channel == Channel::diffuse && settings.spread_hz == 0) {
        std::mt19937_64 propagation_random(settings.seed);
        std::normal_distribution<double> ray(0, .7071067811865475244);
        static_direct = {ray(propagation_random), ray(propagation_random)};
        static_delayed = {ray(propagation_random), ray(propagation_random)};
    }
    const auto noise_variance = static_cast<double>(profile.block_samples()) /
                                std::pow(10.0, settings.block_en0_db / 10.0);
    background_noise::Generator channel_noise({.mode = background_noise::Mode::RelativeWatts,
        .value = noise_variance, .reference_mean_square = 1., .reference_watts = 1.});
    double phase = 0;
    double previous_frequency = 0;
    using Clock = std::chrono::steady_clock;
    constexpr auto progress_interval = std::chrono::milliseconds(250);
    auto next_progress = Clock::now() + progress_interval;
    for (std::size_t offset = 0; offset < output_count; offset += input_chunk) {
        if (stop.stop_requested()) break;
        const auto count = std::min(input_chunk, output_count - offset);
        std::vector<Sample> chunk(count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto absolute = offset + i;
            const double tx_index = (static_cast<double>(absolute) * clock_scale) - arrival;
            const double tx_seconds = tx_index / iq_rate;
            auto value = detail::sample_bandlimited(source.samples, tx_index);
            if (tx_index >= 0 &&
                tx_index < source.horizon + delay_samples + detail::fractional_support_samples) {
                if (direct && delayed) {
                    const auto d = direct->value(tx_seconds);
                    const auto r = delayed->value(tx_seconds);
                    const auto echo = detail::sample_bandlimited(source.samples, tx_index - delay_samples);
                    value = (value * d + echo * r) * .7071067811865475244;
                } else if (settings.channel == Channel::diffuse) {
                    const auto echo = detail::sample_bandlimited(source.samples, tx_index - delay_samples);
                    value = (value * static_direct + echo * static_delayed) * .7071067811865475244;
                } else if (two_ray) {
                    const auto delayed_sample = detail::sample_bandlimited(source.samples, tx_index - delay_samples);
                    value = two_ray->process(value, delayed_sample);
                }
                const double frequency = settings.carrier_hz + settings.drift_hz_per_second * tx_seconds;
                phase += tau * (previous_frequency + frequency) * .5 / iq_rate;
                previous_frequency = frequency;
                value *= std::polar(1.0, phase);
            }
            value += channel_noise.gaussian_complex();
            chunk[i] = {static_cast<float>(value.real()), static_cast<float>(value.imag())};
        }
        if (capture_plan && !stop.stop_requested()) {
            try {
                for (std::size_t first = 0; first < count; first += cell_samples) {
                    const auto absolute = offset + first;
                    const auto samples = std::min<std::size_t>(cell_samples, count - first);
                    if ((absolute / cell_samples) % capture_stride != 0 && absolute + samples != output_count)
                        continue;
                    CaptureRow row;
                    row.first_sample = absolute;
                    row.sample_count = samples;
                    row.gap_before = absolute != last_capture_end;
                    std::copy_n(chunk.begin() + first, samples, row.iq.begin());
                    detail::measure_capture_row(row, *capture_plan);
                    observe_received(std::move(row));
                    last_capture_end = absolute + samples;
                }
            } catch (...) {
                // An optional observer must not stop post-channel scoring.
                capture_plan.reset();
            }
        }
        auto receipts = receiver.push(chunk, stop);
        const auto now = Clock::now();
        if (!receipts.empty() || now >= next_progress) {
            update({std::move(receipts), receiver.processing(), offset + count, output_count});
            next_progress = now + progress_interval;
        }
    }
    if (stop.stop_requested()) throw std::runtime_error("Matrix simulation cancelled");
    auto result = receiver.processing();
    update({{}, result, output_count, output_count});
    return result;
}

} // namespace datapump::matrix
