#include "triad_stream_backend.hpp"
#include "triad_stream_resources.hpp"
#include "triad_receiver_bulk.hpp"
#include "triad_receiver_driver.hpp"
#include "triad_receiver_executor.hpp"
#include "datapump/triad_shaping.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

namespace {
using namespace datapump;
using namespace datapump::triad::v3;
using namespace datapump::triad::v3::detail;
using namespace std::chrono_literals;

void check(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

PublicProfile profile(bool overlap = false) {
    PublicProfileConfig c;
    c.format.sample_rate = 96;
    c.format.inner_rate_hz = 36;
    c.format.added_symbols = 1;
    c.format.added_interleave = false;
    c.format.bit_seconds = 2;
    c.format.encrypt = false;
    c.format.epoch = 1800000000;
    c.format.symbol_ordinal = 91;
    c.data_if_hz = 24;
    c.capture_lead_seconds = overlap ? 64 : 0;
    return PublicProfile(c);
}

ReceiverConfig receiver(const PublicProfile& p) {
    ReceiverConfig c;
    c.sample_rate_hz = p.effective_sample_rate();
    c.data_if_hz = p.data_if_hz();
    c.noise_variance = 1;
    return c;
}

void dated_capture_keeps_canonical_calendar() {
    auto config = profile().config();
    config.format.epoch = 1767225600;
    config.format.bit_seconds = 2.125;
    config.capture_lead_seconds = .25;
    config.receiver_filter_halo_samples = 4;
    constexpr std::uint64_t index = 30001;
    for (const auto cadence : {0, 1, 2}) {
        config.random_extra_bits = cadence == 0 ? 3 : 0;
        config.continuous_data = cadence == 1;
        config.scheduled_gap_fill = cadence == 2;
        const auto key = Crypto::amateur();
        const PublicProfile canonical(config, key);
        auto local_config = canonical.config();
        local_config.receive_origin = canonical.transmit_slot(index - 1).helper_begin;
        const PublicProfile local(local_config, key);
        const auto tx = canonical.transmit_slot(index);
        check(local.transmit_slot(index) == tx &&
              local.first_slot_not_before(tx.helper_begin) == index &&
              local.last_slot() == canonical.last_slot() &&
              local.maximum_slot_opportunities_per_day() == canonical.maximum_slot_opportunities_per_day(),
              "dated capture moved the canonical recurrence");
        const auto absolute = canonical.slot(index);
        const auto observation = local.slot(index);
        const auto plan = make_receiver_slot_plan(local, receiver(local), index);
        const auto offset = local.calendar().distance(local.origin(), local.receive_origin());
        const auto aligned = [offset](std::uint64_t rebased, std::uint64_t original) {
            return original + 1 >= rebased + offset && rebased + offset + 1 >= original;
        };
        check(plan.format.epoch == absolute.pattern_epoch && plan.format.symbol_ordinal == absolute.symbol_ordinal &&
              aligned(plan.first_sample, absolute.observation.first) && aligned(plan.stop_sample, absolute.observation.stop) &&
              aligned(observation.previous_signal_stop, absolute.previous_signal_stop) &&
              aligned(observation.next_signal_first, absolute.next_signal_first),
              "dated capture moved waveform addressing or neighboring signal bounds");
        check(plan.source_start_seconds == local.calendar().relative_seconds(local.receive_origin(), tx.support_begin),
              "scorer did not use the dated capture origin");
        if (config.continuous_data)
            check(local.receive_origin().phase != 0, "fixture missed a fractional capture origin");
        if (config.scheduled_gap_fill) {
            const auto gap = canonical.gap_fill_after(index);
            const auto rebased_gap = local.gap_fill_after(index);
            check(gap && rebased_gap && gap->first == rebased_gap->first && gap->stop == rebased_gap->stop,
                  "dated capture moved the frozen transmit gap fill");
        }
    }
}

void packed_data_aperture() {
    PublicProfileConfig config;
    config.format.sample_rate = 6000;
    config.format.inner_rate_hz = 3.6;
    config.format.added_symbols = 1;
    config.format.bit_seconds = 160.4;
    config.format.epoch = 1793850000;
    config.format.symbol_ordinal = std::numeric_limits<std::uint64_t>::max() - 2;
    config.arrival_low_seconds = -7;
    config.arrival_high_seconds = 7.07;
    config.capture_lead_seconds = 7.25;
    config.capture_trail_seconds = .25;
    config.clock_bound_ppm = 40;
    config.spread_delay_ms = 21;
    config.receiver_filter_halo_samples = 97;
    const PublicProfile scheduled(config);
    auto rx = receiver(scheduled);
    rx.clock_bound_ppm = config.clock_bound_ppm;
    const auto ordinary = make_receiver_slot_plan(scheduled, rx, 1);
    check(ordinary.protected_data_first_sample == 0 && ordinary.protected_data_stop_sample == 0,
          "scheduled receiver unexpectedly acquired packed DATA geometry");

    config.continuous_data = true;
    const PublicProfile packed(config);
    check(packed.last_slot() == 2, "fixture requires three configured slots");
    for (std::uint64_t index = 0; index <= packed.last_slot(); ++index) {
        const auto slot = packed.slot(index);
        const auto plan = make_receiver_slot_plan(packed, rx, index);
        const auto aperture = slot.protected_data_aperture;
        check(slot.observation.first <= aperture.first && aperture.first < aperture.stop &&
              aperture.stop <= slot.observation.stop &&
              plan.protected_data_first_sample == aperture.first && plan.protected_data_stop_sample == aperture.stop,
              "packed scorer lost its neighbor-free public capture bounds");
        check(plan.quiet_first_sample == slot.quiet_aperture.first &&
              plan.quiet_stop_sample == slot.quiet_aperture.stop &&
              aperture.first <= slot.quiet_aperture.first && slot.quiet_aperture.stop <= aperture.stop,
              "packed DATA geometry altered physical quiet support");
        if (index == 0) {
            check(aperture.first > slot.observation.first && aperture.first < slot.quiet_aperture.first,
                  "first slot missed safe leading DATA support");
        } else {
            check(aperture.first == slot.previous_signal_stop, "packed DATA includes a possible preceding tail");
        }
        if (index == packed.last_slot()) {
            check(aperture.stop < slot.observation.stop && aperture.stop > slot.quiet_aperture.stop,
                  "last slot missed safe trailing DATA support");
        } else {
            check(aperture.stop == slot.next_signal_first, "packed DATA includes a possible following signal");
        }
    }

    config.arrival_low_seconds = -100;
    config.arrival_high_seconds = 100;
    config.capture_lead_seconds = 100.25;
    const auto crowded = PublicProfile(config).slot(1);
    check(crowded.next_signal_first < crowded.previous_signal_stop && crowded.protected_data_aperture.size() == 0,
          "overlapping possible neighboring signals must leave the packed DATA aperture empty");
}

void packed_data_aperture_retains_delayed_energy() {
    PublicProfileConfig config;
    config.format.sample_rate = 1500;
    config.format.inner_rate_hz = 120;
    config.format.bit_seconds = 8;
    config.format.epoch = 1793850000;
    config.format.symbol_ordinal = std::numeric_limits<std::uint64_t>::max() - 1;
    config.data_if_hz = 375;
    config.continuous_data = true;
    config.capture_lead_seconds = .25;
    config.capture_trail_seconds = .25;
    config.clock_bound_ppm = 5000;
    const PublicProfile packed(config);
    const auto terminal = packed.slot(1);
    check(packed.last_slot() == 1 && terminal.protected_data_aperture.stop > terminal.quiet_aperture.stop,
          "delayed energy fixture needs a wider terminal DATA aperture");

    StreamChannelConfig physical;
    physical.effects.sample_rate = config.format.sample_rate;
    physical.effects.occupied_bandwidth_hz = packed.geometry().occupied_bandwidth_hz;
    physical.effects.capture_lead_seconds = config.capture_lead_seconds;
    physical.effects.capture_trail_seconds = config.capture_trail_seconds;
    physical.effects.tx.audio_ppm = -2500;
    physical.effects.rx.audio_ppm = 2500;
    physical.effects.noise_enabled = false;
    physical.minimum_capture_samples = terminal.observation.stop;
    const auto key = Crypto::amateur();
    const auto end_energy = [&](std::span<const std::uint8_t> bits) {
        Emission emission(packed, key, EmissionOptions{.bits = bits});
        StreamingChannel channel(emission.source(), physical);
        std::array<Complex, 2048> block;
        double energy = 0;
        for (std::uint64_t first = 0; first < terminal.protected_data_aperture.stop;) {
            const auto rows = std::min<std::uint64_t>(block.size(), terminal.protected_data_aperture.stop - first);
            check(channel.read(std::span(block).first(rows)) == rows, "delayed energy fixture truncated capture");
            for (auto sample = std::max(first, terminal.quiet_aperture.stop); sample < first + rows; ++sample)
                energy += std::norm(block[sample - first]);
            first += rows;
        }
        return energy;
    };
    const std::array<std::uint8_t, 2> bits{0, 1};
    check(end_energy(bits) > 1e-12, "wider packed DATA support retained no delayed wanted energy");
    check(end_energy(std::span(bits).first(1)) == 0, "wider packed DATA support retained neighboring DATA");
}

void scheduled_carrier_beat_aperture() {
    PublicProfileConfig config;
    config.format.sample_rate = 6000;
    config.format.inner_rate_hz = 3.6;
    config.format.added_symbols = 1;
    config.format.added_interleave = false;
    config.format.minimum_carrier_spacing_hz = 265;
    config.format.bit_seconds = 160.4;
    config.format.epoch = 1793850000;
    config.format.symbol_ordinal = std::numeric_limits<std::uint64_t>::max() - 2;
    config.capture_lead_seconds = 7.25;
    config.capture_trail_seconds = .25;
    config.arrival_low_seconds = -7;
    config.arrival_high_seconds = 7.07;
    config.clock_bound_ppm = 1200;
    config.audio_pair_ppm = 1200;
    config.spread_delay_ms = 21;
    config.delay_excursion_seconds = .003;
    config.receiver_filter_halo_samples = 97;
    config.gap_fill_transport_halo_samples = 23;
    config.selective_signal_tail = true;
    const PublicProfile ordinary(config);
    config.scheduled_gap_bridge = true;
    const PublicProfile bridge(config);
    check(bridge.last_slot() == 2, "carrier beat aperture fixture needs a first, interior and terminal slot");

    auto rx = receiver(bridge);
    rx.clock_bound_ppm = config.clock_bound_ppm;
    rx.time_varying_channel = true;
    rx.selective_modulation_rate_hz = 90;
    const auto rate = static_cast<long double>(config.format.sample_rate);
    const auto& shape = bridge.geometry();
    const auto ramp = std::ceil(rate * std::max(config.format.ramp_seconds, 8 / shape.fine_chip_rate_hz));
    const auto width = static_cast<long double>(shape.nominal_carrier_bandwidth_hz);
    const auto tail = .001L * config.spread_delay_ms + config.delay_excursion_seconds + 2 / (3 * width);
    const auto halo = config.receiver_filter_halo_samples + config.gap_fill_transport_halo_samples;
    const auto endpoint = .0006L;
    for (std::uint64_t index = 0; index <= bridge.last_slot(); ++index) {
        const auto scheduled = ordinary.slot(index);
        const auto bridged = bridge.slot(index);
        const auto aperture = bridged.carrier_beat_aperture;
        const auto scheduled_plan = make_receiver_slot_plan(ordinary, rx, index);
        const auto plan = make_receiver_slot_plan(bridge, rx, index);
        check(scheduled.tx == bridged.tx && scheduled.observation.first == bridged.observation.first &&
              scheduled.observation.stop == bridged.observation.stop &&
              scheduled.quiet_aperture.first == bridged.quiet_aperture.first &&
              scheduled.quiet_aperture.stop == bridged.quiet_aperture.stop &&
              plan.quiet_first_sample == bridged.quiet_aperture.first &&
              plan.quiet_stop_sample == bridged.quiet_aperture.stop &&
              plan.protected_data_first_sample == 0 && plan.protected_data_stop_sample == 0,
              "scheduled carrier beat proposal must preserve observation and physical quiet");
        check(bridged.quiet_aperture.first <= aperture.first && aperture.first < aperture.stop &&
              aperture.stop <= bridged.quiet_aperture.stop &&
              scheduled.carrier_beat_aperture.first <= aperture.first &&
              aperture.stop <= scheduled.carrier_beat_aperture.stop &&
              scheduled_plan.carrier_beat_first_sample == scheduled.carrier_beat_aperture.first &&
              scheduled_plan.carrier_beat_stop_sample == scheduled.carrier_beat_aperture.stop &&
              plan.carrier_beat_first_sample == aperture.first && plan.carrier_beat_stop_sample == aperture.stop,
              "bridge transport must only narrow the independent scheduled proposal aperture");

        const auto gate = bridge.calendar().distance(bridge.origin(), bridged.tx.pattern_begin);
        const auto source_start = (gate + ramp) / rate;
        const auto source_stop = (gate + std::ceil(shape.bit_seconds * rate) - ramp) / rate;
        const auto latest = ((source_start / (1 - endpoint)) + config.capture_lead_seconds +
            config.arrival_high_seconds + tail) * (1 + endpoint);
        const auto earliest = ((source_stop / (1 + endpoint)) + config.capture_lead_seconds +
            config.arrival_low_seconds) * (1 - endpoint);
        check(aperture.first >= std::ceil(latest * rate) + halo &&
              aperture.stop + halo <= std::floor(earliest * rate) &&
              scheduled.carrier_beat_aperture.first >= std::ceil(latest * rate) + config.receiver_filter_halo_samples &&
              scheduled.carrier_beat_aperture.stop + config.receiver_filter_halo_samples <= std::floor(earliest * rate),
              "carrier beat proposal can contain bridge edges, channel tails or filter support");
    }

    auto stationary = rx;
    stationary.time_varying_channel = false;
    const auto declined = make_receiver_slot_plan(bridge, stationary, 1);
    check(declined.carrier_beat_first_sample == 0 && declined.carrier_beat_stop_sample == 0,
          "stationary receiver enabled the selective-channel carrier beat proposal");
    auto retuned = rx;
    retuned.physical_rf_retuning = true;
    const auto retuned_plan = make_receiver_slot_plan(bridge, retuned, 1);
    check(retuned_plan.carrier_beat_first_sample == 0 && retuned_plan.carrier_beat_stop_sample == 0,
          "physical RF retuning must decline the fixed-band carrier beat proposal");

    auto compact = config;
    compact.format.inner_rate_hz = 360;
    compact.format.bit_seconds = 8.8;
    const PublicProfile compact_bridge(compact);
    const auto empty = make_receiver_slot_plan(compact_bridge, rx, 1);
    check(compact_bridge.slot(1).carrier_beat_aperture.size() == 0 &&
          empty.carrier_beat_first_sample == 0 && empty.carrier_beat_stop_sample == 0,
          "short DATA with wide arrival bounds must decline an empty carrier beat aperture");

    config.scheduled_gap_bridge = false;
    for (const bool packed : {false, true}) {
        config.continuous_data = packed;
        config.scheduled_gap_fill = !packed;
        const PublicProfile protected_cadence(config);
        const auto slot = protected_cadence.slot(1);
        const auto plan = make_receiver_slot_plan(protected_cadence, rx, 1);
        check((!packed || slot.protected_data_aperture.size() > 0) && slot.carrier_beat_aperture.size() == 0 &&
              plan.protected_data_first_sample == slot.protected_data_aperture.first &&
              plan.protected_data_stop_sample == slot.protected_data_aperture.stop &&
              plan.carrier_beat_first_sample == 0 && plan.carrier_beat_stop_sample == 0,
              "protected cadences must keep their original aperture instead of the scheduled proposal aperture");
    }
}

void scheduled_gap_fill_emission() {
    const auto scheduled = profile();
    auto config = scheduled.config();
    config.scheduled_gap_fill = true;
    const PublicProfile filled(config);
    const std::array<std::uint8_t, 3> bits{0, 0, 1};
    const auto data_key = Crypto::amateur();
    std::array<std::uint8_t, 64> serpent{}, aes{};
    serpent.fill(0x67);
    aes.fill(0x82);
    const auto fill_key = Crypto::from_independent_roots(serpent, aes);
    aes.fill(0x48);
    const auto different_key = Crypto::from_independent_roots(serpent, aes);

    const auto emit = [&](const PublicProfile& mode, const Crypto& key, bool staged,
                          std::span<const std::uint8_t> draft) {
        Emission emission(mode, data_key, EmissionOptions{.bits = draft, .qualification_gap_fill_key = key});
        auto source = emission.source();
        constexpr std::size_t chunk = 257;
        check(source.geometry.source_samples < 100'000, "scheduled fill fixture exceeded its sample budget");
        std::vector<Complex> samples(source.geometry.source_samples);
        if (staged) source.readers->open(2, chunk);
        for (std::size_t first = 0; first < samples.size();) {
            const auto count = std::min(chunk, samples.size() - first);
            if (staged) {
                source.readers->plan(first, count);
                for (std::size_t row = 0; row < count; ++row)
                    samples[first + row] = source.readers->evaluate(row % 2, first + row);
                std::exception_ptr error;
                check(source.readers->accept(count, false, error) == count && !error,
                      "staged fill did not accept its complete range");
            } else {
                check(emission.read(std::span(samples).subspan(first, count)) == count,
                      "serial fill did not render its complete range");
            }
            first += count;
        }
        return std::pair{std::move(samples), emission.report()};
    };

    const auto [ordinary, ordinary_report] = emit(scheduled, fill_key, false, bits);
    const auto [with_fill, fill_report] = emit(filled, fill_key, false, bits);
    const auto [parallel, parallel_report] = emit(filled, fill_key, true, bits);
    const auto [changed_key, changed_report] = emit(filled, different_key, false, bits);
    check(with_fill.size() == ordinary.size() && with_fill == parallel &&
          fill_report.data_energy == ordinary_report.data_energy &&
          fill_report.gap_fill_samples == parallel_report.gap_fill_samples &&
          fill_report.gap_fill_energy == parallel_report.gap_fill_energy,
          "scheduled fill changed DATA energy, endpoint, or staging agreement");
    for (std::size_t slot = 0; slot < bits.size(); ++slot)
        check(filled.transmit_slot(slot) == scheduled.transmit_slot(slot), "scheduled fill changed a public address");
    const auto first_gap = filled.gap_fill_after(0);
    const auto second_gap = filled.gap_fill_after(1);
    check(first_gap && second_gap && fill_report.gap_fill_samples == first_gap->size() + second_gap->size() &&
          fill_report.gap_fill_energy > 0 && changed_report.gap_fill_energy > 0 &&
          !ordinary_report.gap_fill_samples, "scheduled fill did not render both in-message gaps");
    bool different_fill = false;
    for (std::size_t sample = 0; sample < ordinary.size(); ++sample) {
        const bool gap = (first_gap->first <= sample && sample < first_gap->stop) ||
                         (second_gap->first <= sample && sample < second_gap->stop);
        if (gap) {
            check(ordinary[sample] == Complex{}, "scheduled fill overlapped an active wanted sample");
            different_fill |= with_fill[sample] != changed_key[sample];
        } else {
            check(ordinary[sample] == with_fill[sample] && ordinary[sample] == changed_key[sample],
                  "scheduled fill changed an out-of-gap sample or added a final tail");
        }
    }
    check(different_fill, "scheduled fill ignored its independent temporary key");

    config.scheduled_gap_fill = false;
    config.scheduled_gap_bridge = true;
    const PublicProfile bridged(config);
    const auto [bridge, bridge_report] = emit(bridged, fill_key, false, bits);
    const auto [bridge_staged, bridge_staged_report] = emit(bridged, fill_key, true, bits);
    const auto [bridge_alternate, alternate_report] = emit(bridged, different_key, false, bits);
    const std::array<std::uint8_t, 3> flipped{1, 1, 0};
    const auto [ordinary_flipped, ordinary_flipped_report] = emit(scheduled, fill_key, false, flipped);
    const auto [bridge_flipped, bridge_flipped_report] = emit(bridged, fill_key, false, flipped);
    check(bridged.emission_source_workspace_bytes() == 2 * scheduled.emission_source_workspace_bytes() &&
          bridge.size() == ordinary.size() && ordinary_flipped.size() == ordinary.size() &&
          bridge_flipped.size() == ordinary.size() && bridge == bridge_staged &&
          bridge_report.gap_fill_samples == bridge_staged_report.gap_fill_samples &&
          bridge_report.data_energy == ordinary_report.data_energy &&
          bridge_flipped_report.data_energy == ordinary_flipped_report.data_energy &&
          bridge_report.gap_fill_energy == bridge_staged_report.gap_fill_energy &&
          bridge_report.gap_fill_energy == bridge_flipped_report.gap_fill_energy &&
          bridge_report.gap_bridge_cross_energy == bridge_staged_report.gap_bridge_cross_energy &&
          bridge_report.gap_fill_energy > 0 && alternate_report.gap_fill_energy > 0,
          "scheduled bridge changed DATA energy or staged samples, or failed to render");
    for (std::size_t slot = 0; slot < bits.size(); ++slot) {
        const auto ordinary_slot = scheduled.slot(slot);
        const auto bridge_slot = bridged.slot(slot);
        check(ordinary_slot.tx == bridge_slot.tx &&
              ordinary_slot.observation.first == bridge_slot.observation.first &&
              ordinary_slot.observation.stop == bridge_slot.observation.stop &&
              ordinary_slot.quiet_aperture.first == bridge_slot.quiet_aperture.first &&
              ordinary_slot.quiet_aperture.stop == bridge_slot.quiet_aperture.stop &&
              bridge_slot.protected_data_aperture.size() == 0,
              "scheduled bridge changed public DATA or physical quiet geometry");
    }
    std::array<std::uint64_t, bits.size()> begin{};
    for (std::size_t slot = 0; slot < begin.size(); ++slot)
        begin[slot] = bridged.calendar().distance(bridged.origin(), bridged.transmit_slot(slot).pattern_begin);
    const auto& shape = bridged.geometry();
    const auto ramp = static_cast<std::uint64_t>(std::ceil(config.format.sample_rate *
        std::max(config.format.ramp_seconds, 8 / shape.fine_chip_rate_hz)));
    const auto ideal_active = config.format.sample_rate * shape.bit_seconds;
    check(std::abs(ideal_active - std::round(ideal_active)) > .1,
          "scheduled bridge fixture needs a fractional DATA ending before sample rounding");
    const auto active = static_cast<std::uint64_t>(std::ceil(ideal_active));
    long double bridge_energy = 0;
    bool overlaps_wanted = false, different_bridge = false, reaches_gap_core = false, flips_wanted_core = false;
    for (std::size_t sample = 0; sample < ordinary.size(); ++sample) {
        bridge_energy += std::norm(bridge[sample]);
        const bool inter_data = (begin[0] + active - ramp <= sample && sample < begin[1] + ramp) ||
                                (begin[1] + active - ramp <= sample && sample < begin[2] + ramp);
        if (inter_data) {
            overlaps_wanted |= ordinary[sample] != Complex{} && ordinary[sample] != bridge[sample];
            different_bridge |= bridge[sample] != bridge_alternate[sample];
            reaches_gap_core |= begin[0] + active < sample && sample < begin[1] && bridge[sample] != Complex{};
            if (ordinary[sample] != bridge[sample])
                check(ordinary[sample] == ordinary_flipped[sample],
                      "scheduled bridge overlapped bit-dependent DATA");
            const auto component = bridge[sample] - ordinary[sample];
            const auto flipped_component = bridge_flipped[sample] - ordinary_flipped[sample];
            const auto scale = std::max({1., std::abs(bridge[sample]), std::abs(bridge_flipped[sample]),
                                          std::abs(ordinary[sample]), std::abs(ordinary_flipped[sample])});
            check(std::abs(component - flipped_component) <= 8 * std::numeric_limits<double>::epsilon() * scale,
                  "scheduled bridge component depended on the transmitted DATA bits");
        } else {
            flips_wanted_core |= ordinary[sample] != ordinary_flipped[sample];
            check(ordinary[sample] == bridge[sample] && ordinary[sample] == bridge_alternate[sample] &&
                  ordinary_flipped[sample] == bridge_flipped[sample],
                  "scheduled bridge changed a DATA core sample or added terminal filler");
        }
    }
    const auto accounted = bridge_report.data_energy + bridge_report.gap_fill_energy + bridge_report.gap_bridge_cross_energy;
    check(overlaps_wanted && different_bridge && reaches_gap_core && flips_wanted_core &&
          std::abs(accounted - bridge_energy) < 1e-10L * bridge_energy,
          "scheduled bridge lost its crossfade, temporary key, or component energy accounting");
}

void scheduled_bridge_preserves_helper_and_fhss() {
    const auto key = Crypto::amateur();
    std::array<std::uint8_t, 64> serpent{}, aes{};
    serpent.fill(0x87);
    aes.fill(0x62);
    const auto fill_key = Crypto::from_independent_roots(serpent, aes);
    constexpr std::array<std::uint8_t, 2> bits{0, 1};
    constexpr unsigned rate = 6000, dwell_rows = 2400;
    for (bool fhss : {false, true}) for (bool helper_enabled : {false, true}) {
        PublicProfileConfig config;
        config.format.sample_rate = rate;
        config.format.inner_rate_hz = 120;
        config.format.added_symbols = 10;
        config.format.bit_seconds = 9.2;
        config.format.fhss = fhss;
        config.format.quiet_seconds = fhss ? .055 : 0;
        config.helper_enabled = helper_enabled;
        config.helper.power_w = helper_enabled ? .2 : 0;
        config.helper.data_power_w = .1;
        config.helper.callsign = "BRIDGE";
        config.data_if_hz = 1775;
        config.selective_signal_tail = true;
        const PublicProfile ordinary(config);
        config.scheduled_gap_bridge = true;
        const PublicProfile bridged(config);
        const auto& calendar = ordinary.calendar();
        const auto origin = ordinary.origin();
        const auto first_slot = ordinary.transmit_slot(0), next_slot = ordinary.transmit_slot(1);
        check((bridged.slot(1).carrier_beat_aperture.size() == 0) == (helper_enabled || fhss),
              "scheduled beat geometry must decline Helper and FHSS without changing their public slots");
        const auto source_first = calendar.distance(origin, first_slot.helper_begin);
        const auto local = [&](HelperBurstCoordinate coordinate) { return calendar.distance(origin, coordinate) - source_first; };
        const auto first = local(first_slot.pattern_begin), next = local(next_slot.pattern_begin);
        const auto& shape = ordinary.geometry();
        const auto extent = static_cast<std::uint64_t>(std::ceil(static_cast<long double>(shape.bit_seconds) * rate));
        const auto ramp = static_cast<std::uint64_t>(std::ceil(static_cast<long double>(rate) *
            std::max(config.format.ramp_seconds, 8 / shape.fine_chip_rate_hz)));
        const auto start = first + extent - ramp, stop = next + ramp;
        Emission baseline(ordinary, key, {.bits = bits, .source_first_sample = source_first});
        Emission serial(bridged, key, {.bits = bits, .source_first_sample = source_first,
            .qualification_gap_fill_key = fill_key});
        Emission staged(bridged, key, {.bits = bits, .source_first_sample = source_first,
            .qualification_gap_fill_key = fill_key});
        constexpr std::size_t chunk = 4093;
        auto emitted = staged.source();
        const auto count = emitted.geometry.source_samples;
        check(count == baseline.source().geometry.source_samples && count < 850'000 &&
              bridged.transmit_slot(0) == first_slot && bridged.transmit_slot(1) == next_slot &&
              bridged.slot(2).quiet_aperture.first == ordinary.slot(2).quiet_aperture.first &&
              bridged.slot(2).quiet_aperture.stop == ordinary.slot(2).quiet_aperture.stop,
              "combined bridge changed the public schedule or terminal quiet support");
        emitted.readers->open(2, chunk);
        auto reference_format = ordinary.basis_format(ordinary.slot(0));
        auto filler_offset = 2 * ramp;
        if (fhss) {
            while (filler_offset % dwell_rows != (start - first) % dwell_rows) ++filler_offset;
        }
        reference_format.bit_seconds = std::max({config.format.bit_seconds, 100.,
            static_cast<double>((stop - start + filler_offset + 3.L * ramp) / rate)});
        PatternSource raw_filler(reference_format, fill_key, 0);
        std::array<Complex, chunk> base_block, new_block;
        long double fill_energy = 0;
        std::size_t active_samples = 0, helper_lead_samples = 0, guarded_samples = 0, ramp_samples = 0;
        for (std::uint64_t offset = 0; offset < count;) {
            const auto rows = std::min<std::uint64_t>(chunk, count - offset);
            check(baseline.read(std::span(base_block).first(rows)) == rows &&
                  serial.read(std::span(new_block).first(rows)) == rows,
                  "combined bridge did not emit the complete scheduled range");
            emitted.readers->plan(offset, rows);
            for (std::size_t row = 0; row < rows; ++row) {
                const auto sample = offset + row;
                check(emitted.readers->evaluate(row % 2, sample) == new_block[row],
                      "combined bridge changed across staged reader boundaries");
                if (sample < start || sample >= stop) {
                    check(base_block[row] == new_block[row], "combined bridge changed a DATA core or terminal sample");
                    continue;
                }
                const auto filler = new_block[row] - base_block[row];
                fill_energy += std::norm(filler);
                const auto phase = (sample - first) % dwell_rows;
                const bool whole_gap = first + extent <= sample && sample < next;
                // Interior guard rows stay completely unchanged, even when
                // Helper is active there. Avoid ambiguous floating endpoints.
                if (fhss && (phase < 329 || phase > 2071)) {
                    check(filler == Complex{}, "combined bridge emitted into an FHSS mute");
                    ++guarded_samples;
                }
                if (whole_gap && phase == 600 && filler != Complex{}) {
                    ++active_samples;
                    if (helper_enabled && sample > local(next_slot.helper_begin) && base_block[row] != Complex{})
                        ++helper_lead_samples;
                }
                if (whole_gap && (phase == 390 || phase == 600 || phase == 2010)) {
                    const auto gate = fhss ? shaping_fhss_envelope(config.format,
                        static_cast<long double>(phase) / rate) : 1.;
                    const auto expected = raw_filler.sample_at_without_fhss_gate(
                        static_cast<long double>(sample - start) + filler_offset + raw_filler.geometry().calendar_origin_sample) *
                        (baseline.report().data_gain * gate);
                    check(std::abs(filler - expected) <= 8 * std::numeric_limits<double>::epsilon() *
                          std::max({1., std::abs(expected), std::abs(base_block[row])}),
                          "combined bridge changed the periodic FHSS ramp or the existing Helper component");
                    if (fhss && gate > 0 && gate < 1) ++ramp_samples;
                }
            }
            std::exception_ptr error;
            check(emitted.readers->accept(rows, false, error) == rows && !error,
                  "combined bridge did not account for its staged samples");
            offset += rows;
        }
        const auto& stream = serial.report();
        const auto& reference = baseline.report();
        const auto& parallel = staged.report();
        check(active_samples > 0 && (!helper_enabled || (helper_lead_samples > 0 && reference.helper_energy > 0)) &&
              (!fhss || (guarded_samples > 0 && ramp_samples > 0)) && stream.gap_fill_samples == stop - start &&
              stream.data_energy == reference.data_energy && stream.helper_energy == reference.helper_energy &&
              stream.gap_fill_samples == parallel.gap_fill_samples &&
              stream.gap_fill_energy == parallel.gap_fill_energy && stream.helper_energy == parallel.helper_energy &&
              stream.gap_bridge_cross_energy == parallel.gap_bridge_cross_energy &&
              std::abs(stream.gap_fill_energy - fill_energy) < 1e-10L * fill_energy,
              "combined bridge lost its Helper, FHSS, or staged power contract");
    }
}

StreamReceiverOptions options() {
    StreamReceiverOptions o;
    o.workers = 4;
    o.slot_owners = 2;
    o.memory_limit_bytes = 256*1024*1024;
    o.affine_continuation = false;
    return o;
}

std::size_t workspace(const ReceiverConfig&, const ReceiverSlotPlan& p, unsigned) {
    return (p.stop_sample-p.first_sample)*(sizeof(Complex)+1)+4096;
}

ReceiverSlotScore row(const ReceiverConfig& c, const ReceiverSlotPlan& p,
                      SlotDecision decision, std::uint8_t bit = 0) {
    ReceiverSlotScore r;
    r.index = p.index;
    r.first_sample = p.first_sample;
    r.stop_sample = p.stop_sample;
    r.quiet_first_sample = p.quiet_first_sample;
    r.quiet_stop_sample = p.quiet_stop_sample;
    r.sample_rate_hz = c.sample_rate_hz;
    r.consumed_samples = p.stop_sample-p.first_sample;
    r.decision = decision;
    r.complete = r.all_valid = r.zero_h0_verified = r.noise_statistics_valid = true;
    r.quiet_energy = 1;
    r.quiet_threshold = 2;
    r.quiet_modes = 20;
    r.operational_log_e = 30;
    r.operational_threshold = 20;
    r.workspace_peak_bytes = workspace(c, p, 1);
    if (decision==SlotDecision::data) {
        r.bit = bit;
        r.operational_passes_conditional_bound = true;
        if (bit<2) r.operational_bit_evidence[bit]=30;
        r.operational_bit_log_separation=30;
    }
    return r;
}

ReceiverSlotScore single_e(const ReceiverConfig& c, const ReceiverSlotPlan& p, const Crypto&,
    std::span<const Complex>, std::span<const std::uint8_t>, unsigned, std::size_t, std::stop_token) {
    return p.index<3 ? row(c, p, SlotDecision::data, p.index==2) : row(c, p, SlotDecision::quiet);
}

void feed(CompleteStreamReceiver& r, std::uint64_t stop, std::uint64_t skip = 0) {
    std::vector<Complex> samples(16384, {1, -2});
    auto first = r.report().input_stop+skip;
    while (first<stop) {
        const auto count = std::min<std::uint64_t>(stop-first, samples.size());
        if (r.push(first, std::span(samples).first(count))==StreamPushResult::backpressured) {
            const auto report = r.resume(true);
            check(report.state==StreamReceiverState::receiving && !report.output_backpressured,
                  "fixture input unexpectedly could not advance");
        } else first += count;
    }
}

void order_and_backpressure() {
    const auto p = profile(true);
    auto o = options();
    o.maximum_pending_messages = 1;
    constexpr std::size_t mib = 1024*1024;
    o.memory_limit_bytes = 96*mib + *o.workers*stream_worker_stack_bytes();
    std::atomic<bool> later_finished = false, third_finished = false, release_first = false;
    std::array<std::atomic<unsigned>, 2> shares{};
    auto score = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, const Crypto& key,
        std::span<const Complex> iq, std::span<const std::uint8_t> valid, unsigned workers,
        std::size_t memory, std::stop_token stop) {
        check(iq.size()==valid.size() && iq.size()==plan.stop_sample-plan.first_sample,
            "incorrect complete window extent");
        check(std::all_of(valid.begin(), valid.end(), [](auto v) { return v==1; }) &&
            std::all_of(iq.begin(), iq.end(), [](auto v) { return v==Complex(1,-2); }),
            "overlap window lost or changed actual samples");
        if (plan.index<shares.size()) shares[plan.index] = workers;
        if (!plan.index) {
            while (!release_first && !stop.stop_requested()) std::this_thread::sleep_for(1ms);
        } else if (plan.index==1) later_finished = true;
        else if (plan.index==2) third_finished = true;
        return single_e(c, plan, key, iq, valid, workers, memory, stop);
    };
    const auto quoted = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, unsigned workers) {
        return workspace(c, plan, workers) + (workers==*o.workers ? 64*mib : 8*mib);
    };
    auto stream = StreamReceiverFixture::make(p, receiver(p), Crypto::amateur(), o, quoted, score,
        decode_short_message, {}, [] { return 8*mib; });
    const auto two = p.slot(1).observation.stop;
    check(two<=o.maximum_input_chunk_samples, "fixture does not admit both windows at once");
    feed(stream, two);
    const auto deadline = std::chrono::steady_clock::now()+2s;
    while ((!later_finished || !shares[0]) && std::chrono::steady_clock::now()<deadline)
        std::this_thread::sleep_for(1ms);
    check(later_finished && shares[0]==2 && shares[1]==2,
          "a wider ready group did not fall back to balanced scratch shapes under RAM pressure");
    check(stream.resume().next_public_slot==0, "out-of-order slot was committed early");
    feed(stream, p.slot(2).observation.stop);
    const auto third_deadline = std::chrono::steady_clock::now()+2s;
    while (!third_finished && std::chrono::steady_clock::now()<third_deadline) {
        stream.resume();
        std::this_thread::sleep_for(1ms);
    }
    check(third_finished && stream.report().next_public_slot==0,
          "completed later owner did not release its permits before ordered commit");
    release_first = true;

    feed(stream, p.slot(4).observation.stop);
    auto state = stream.resume(true);
    check(state.state==StreamReceiverState::receiving && state.output_backpressured && state.next_public_slot==5,
          "scored completion did not apply output backpressure");
    const std::array extra{Complex{1,-2}};
    check(stream.push(state.input_stop, extra)==StreamPushResult::backpressured &&
          stream.report().input_stop==state.input_stop, "backpressure consumed captured input");
    const auto rejected = stream.report();
    check(rejected.output_backpressured && rejected.active_owners==0,
          "fixture did not reach output-only backpressure");
    const auto messages = stream.drain_messages();
    check(messages.size()==1 && messages.front().first_public_slot==0 && messages.front().stop_public_slot==5 &&
          messages.front().message.physical_complete && messages.front().message.filtered_text=="e",
          "ordered native scheduler did not emit the completed short message");
    check(messages.front().message.wrong_key_evidence.available &&
          messages.front().message.wrong_key_evidence.data_bits==3 &&
          messages.front().message.wrong_key_evidence.passing_bits.back()==3,
          "ordered completion lost whole-message browser evidence");
    check(!stream.report().output_backpressured && stream.report().next_public_slot==rejected.next_public_slot,
          "draining output did not free ingress independently of slot progress");
    check(stream.push(state.input_stop, extra)==StreamPushResult::accepted, "unchanged retry after drain was rejected");
    feed(stream, p.slot(5).observation.stop);
    state = stream.resume(true);
    check(state.next_public_slot==6 && state.pending_messages==0 && state.state==StreamReceiverState::receiving,
          "continuous receiver did not keep listening");
    auto slots = stream.drain_recent_slots();
    check(slots.size()==6 && stream.drain_recent_slots().empty(), "slot receipt drain lost ordered results");
    for (std::size_t i=0; i<slots.size(); ++i)
        check(slots[i].score.index==i && slots[i].symbol_ordinal==91+i && slots[i].pattern_epoch==p.slot(i).pattern_epoch,
              "codec reset changed global waveform coordinates");
}

// The ready group keeps its width. Overlap leases use memory left after
// quoting the actual next windows that can use vacant owners.
void overlap_lease_uses_only_spare_memory() {
    constexpr std::size_t mib = 1024*1024, extra = 24*mib, overhead = 4096;
    const auto p = profile(true);
    const auto sequential = [](const ReceiverConfig& c, const ReceiverSlotPlan& plan, unsigned workers) {
        return workspace(c, plan, workers) + 8*mib;
    };
    struct Admitted { std::array<std::size_t, 2> lease; std::array<unsigned, 2> workers; std::size_t reserved; };
    const auto admit = [&](std::size_t limit, unsigned owners, const StreamWorkspace& quote,
                           bool together = true, bool affine_continuation = false) {
        auto o = options();
        o.memory_limit_bytes = limit;
        o.slot_owners = owners;
        o.affine_continuation = affine_continuation;
        std::array<std::atomic<std::size_t>, 2> lease{};
        std::array<std::atomic<unsigned>, 2> share{};
        std::atomic<bool> release = false;
        const auto wider = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, unsigned workers) {
            return quote(c, plan, workers) + extra;
        };
        auto score = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, const Crypto&,
            auto, auto, unsigned workers, std::size_t memory, std::stop_token stop) {
            if (plan.index<lease.size()) {
                share[plan.index] = workers;
                lease[plan.index] = memory;
            }
            while (!release && !stop.stop_requested()) std::this_thread::sleep_for(1ms);
            return row(c, plan, SlotDecision::quiet);
        };
        auto stream = StreamReceiverFixture::make(p, receiver(p), Crypto::amateur(), o, quote, score,
            decode_short_message, {}, [] { return 8*mib; }, wider);
        const auto expected = std::min(owners, 2U);
        const auto end = p.slot(expected-1).observation.stop;
        check(end<=o.maximum_input_chunk_samples, "overlap lease fixture does not fit one input chunk");
        const auto deadline = std::chrono::steady_clock::now()+5s;
        if (!together) {
            // The second window becomes ready while the first owner runs.
            feed(stream, p.slot(0).observation.stop);
            while (!lease[0] && std::chrono::steady_clock::now()<deadline) std::this_thread::sleep_for(1ms);
            check(lease[0] && !lease[1], "overlap lease fixture did not admit its first window alone");
        }
        feed(stream, end);
        const auto started = [&] { return lease[0] && (expected==1 || lease[1]); };
        while (!started() && std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_for(1ms);
        const auto report = stream.report();
        check(started() && report.active_owners==expected,
              "an overlap lease narrowed the ready group or delayed an owner");
        const Admitted admitted{{lease[0].load(), lease[1].load()}, {share[0].load(), share[1].load()},
                                report.peak_reserved_bytes};
        release = true;
        check(stream.resume(true).state==StreamReceiverState::receiving, "overlap lease fixture did not drain");
        return admitted;
    };
    const auto config = receiver(p);
    const std::array plans{make_receiver_slot_plan(p, config, 0), make_receiver_slot_plan(p, config, 1)};
    const std::array narrow{sequential(config, plans[0], 4), sequential(config, plans[1], 4)};

    // Ample memory: both ready slots overlap, with both owners of the cap used.
    const auto spare = admit(256*mib, 2, sequential);
    check(spare.lease==std::array{narrow[0]+extra, narrow[1]+extra} && spare.workers==std::array{4U, 4U},
          "spare memory did not grant every ready slot its overlap lease");
    // Everything the controller reserves beside the two leases.
    const auto fixed = spare.reserved - (spare.lease[0]+spare.lease[1]+2*overhead);
    const auto group = fixed + narrow[0] + narrow[1] + 2*overhead;

    // Both owner positions are occupied, so there is no third lease to protect.
    const auto both = admit(group + 2*extra + 2*mib, 2, sequential);
    check(both.lease==std::array{narrow[0]+extra, narrow[1]+extra},
          "a full owner group reserved a nonexistent extra owner");
    const auto one = admit(group + extra + 2*mib, 2, sequential);
    check(one.lease==std::array{narrow[0]+extra, narrow[1]},
          "memory for one overlap lease was not given to the oldest ready slot alone");
    const auto none = admit(group + extra - 2*mib, 2, sequential);
    check(none.lease==narrow, "an overlap lease exceeded the memory available to the ready group");
    const auto tracked = admit(group + 1, 2, sequential, true, true);
    check(tracked.lease==narrow && tracked.workers==std::array{4U, 4U},
          "optional affine state narrowed an ordinary ready group at the memory cap");

    const auto single = admit(256*mib, 1, sequential);
    const auto tight_single = admit(single.reserved + 2*mib, 1, sequential);
    check(tight_single.lease==std::array<std::size_t, 2>{narrow[0]+extra, 0},
          "a single-owner receiver reserved a nonexistent extra owner");

    // Two more owners under the cap need two further leases first.
    const auto future = sequential(config, make_receiver_slot_plan(p, config, 2), 4) +
                        sequential(config, make_receiver_slot_plan(p, config, 3), 4) + 2*overhead;
    const auto capped = admit(group + future + extra - 2*mib, 4, sequential);
    check(capped.lease==narrow, "an overlap lease took memory that the owner cap could still use");
    const auto uncapped = admit(group + future + extra + 2*mib, 4, sequential);
    check(uncapped.lease==std::array{narrow[0]+extra, narrow[1]},
          "memory beyond every remaining owner's lease did not grant an overlap lease");

    // Protect the full quote for the next window before it is ready.
    const auto held = admit(group + extra - 2*mib, 2, sequential, false);
    check(held.lease==narrow && held.workers==std::array{4U, 4U},
          "an overlap lease took the memory of a window that became ready later");
    const auto later = admit(group + extra + 4*mib, 2, sequential, false);
    check(later.lease==std::array{narrow[0]+extra, narrow[1]} && later.workers==std::array{4U, 4U},
          "a later window was narrowed or its predecessor denied spare memory");
    constexpr auto larger = 12*mib;
    const auto variable = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, unsigned workers) {
        return sequential(c, plan, workers) + (plan.index==1 ? larger : 0);
    };
    const auto later_larger = admit(group + larger + extra - 2*mib, 2, variable, false);
    check(later_larger.lease==std::array{narrow[0], narrow[1]+larger} &&
          later_larger.workers==std::array{4U, 4U},
          "a widened predecessor consumed the larger next window's sequential lease");

    // A group that fits only at balanced shares has no memory to spare.
    const auto shaped = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, unsigned workers) {
        return workspace(c, plan, workers) + (workers==4 ? 64*mib : 8*mib);
    };
    const auto balanced = admit(fixed + 2*(8*mib + overhead) + 2*workspace(config, plans[1], 2) + 80*mib, 2, shaped);
    check(balanced.workers==std::array{2U, 2U} &&
          balanced.lease==std::array{shaped(config, plans[0], 2), shaped(config, plans[1], 2)},
          "a balanced group was granted an overlap lease");
}

// A stage that is still open when its executor closes keeps its owner's
// lane. No worker is added behind the join.
void closed_executor_adds_no_worker() {
    receiver_detail::ReceiverExecutor executor(4);
    std::atomic<unsigned> ran = 0;
    receiver_detail::ReceiverExecutor::Stage stage(executor, 0, 4, {},
        [&](unsigned lane, std::size_t, std::stop_token) {
            check(lane==0, "a closed executor ran a leaf away from its owner");
            ++ran;
        });
    executor.close();
    stage.post(3);
    stage.wait_urgent();
    check(ran==3 && executor.started_workers()==0 && executor.peak_workers()==0,
          "a closed executor added a worker for an open stage");
}

void retry_after_one_completion() {
    constexpr std::size_t mib = 1024*1024;
    constexpr auto dsp = 32*mib;
    const auto p = profile(true);
    auto o = options();
    std::size_t footprint = 8*mib;
    o.memory_limit_bytes = footprint + 2*(dsp + 2*stream_worker_stack_bytes()) + 8*mib;
    std::array<std::atomic<bool>, 2> release{};
    auto scorer = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, const Crypto&,
        auto, auto, unsigned, std::size_t, std::stop_token stop) {
        const auto deadline = std::chrono::steady_clock::now()+5s;
        while (!release.at(plan.index) && !stop.stop_requested()) {
            check(std::chrono::steady_clock::now()<deadline, "ingress retry waited for the blocked owner");
            std::this_thread::sleep_for(1ms);
        }
        return row(c, plan, SlotDecision::quiet);
    };
    auto stream = StreamReceiverFixture::make(p, receiver(p), Crypto::amateur(), o,
        [](const ReceiverConfig&, const ReceiverSlotPlan&, unsigned) { return dsp; },
        scorer, decode_short_message, {}, [&] { return footprint; });
    check(stream.wait_for_slot_completion().active_owners==0, "idle ingress wait required a live owner");
    const auto first = p.slot(1).observation.stop;
    check(first<=o.maximum_input_chunk_samples && first+1<p.slot(2).observation.stop,
          "ingress retry fixture requires exactly two ready slots");
    feed(stream, first);
    check(stream.report().active_owners==2, "ingress retry fixture did not admit both owners");
    footprint += 16*mib;
    const std::array extra{Complex{1,-2}};
    check(stream.push(first, extra)==StreamPushResult::backpressured && stream.report().input_stop==first,
          "workspace backpressure accepted the fixture's pending chunk");
    release[1] = true;
    const auto progress = stream.wait_for_slot_completion();
    check(progress.state==StreamReceiverState::receiving && progress.active_owners==1 &&
          progress.next_public_slot==0 && progress.uncommitted_slots==2 && progress.input_stop==first,
          "ingress wait did not return when the later owner released its workspace");
    check(stream.push(first, extra)==StreamPushResult::accepted && stream.report().input_stop==first+1,
          "unchanged ingress retry did not use released workspace");
    const auto closing = stream.finish_input(false);
    check(closing.input_closed && closing.state==StreamReceiverState::receiving &&
          closing.next_public_slot==0 && closing.active_owners==1,
          "nonblocking EOF did not preserve pending work and ordered commits");
    release[0] = true;
    const auto eof = stream.wait_for_slot_completion();
    check(eof.state==StreamReceiverState::input_ended && eof.next_public_slot==2,
          "EOF did not drain both accepted slots in order");
}

void staggered_windows_share_workers() {
    const auto p = profile();
    const auto o = options();
    std::array<std::atomic<bool>, 4> lanes{};
    std::atomic<unsigned> leaf_starts = 0;
    std::atomic<bool> first_serial = false, release_first = false, second_started = false;
    auto scorer = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, const Crypto&,
        auto, auto, unsigned workers, std::size_t, std::stop_token stop,
        receiver_detail::ReceiverExecutor* executor) {
        const auto deadline = std::chrono::steady_clock::now()+5s;
        if (!plan.index) {
            check(workers==lanes.size(), "a lone slot did not retain the full worker allowance");
            executor->parallel(plan.index, workers, workers, stop, [&](unsigned lane, std::size_t, std::stop_token task_stop) {
                check(!lanes.at(lane).exchange(true), "concurrent leaf scratch lane was reused");
                ++leaf_starts;
                while (leaf_starts<workers && !task_stop.stop_requested()) {
                    check(std::chrono::steady_clock::now()<deadline, "a lone slot did not activate every worker");
                    std::this_thread::sleep_for(1ms);
                }
            });
            first_serial = true;
            while (!release_first && !stop.stop_requested()) {
                check(std::chrono::steady_clock::now()<deadline, "later-ready slot waited for the serial owner");
                std::this_thread::sleep_for(1ms);
            }
        } else {
            check(plan.index==1 && workers==*o.workers,
                  "later owner did not retain full scratch shape within the memory cap");
            second_started = true;
        }
        return row(c, plan, SlotDecision::quiet);
    };
    auto stream = StreamReceiverFixture::make_with_executor(p, receiver(p), Crypto::amateur(), o, workspace, scorer);
    feed(stream, p.slot(0).observation.stop);
    const auto deadline = std::chrono::steady_clock::now()+5s;
    while (!first_serial && std::chrono::steady_clock::now()<deadline) std::this_thread::sleep_for(1ms);
    check(first_serial && leaf_starts==lanes.size(), "the first slot did not complete its parallel phase");
    feed(stream, p.slot(1).observation.stop);
    const auto second = stream.wait_for_slot_completion();
    check(second_started && second.state==StreamReceiverState::receiving && second.active_owners==1 &&
          second.uncommitted_slots==2 && second.next_public_slot==0,
          "later-ready slot did not complete while its predecessor was still serial");
    check(second.peak_running_owners==2 && second.peak_executor_workers==*o.workers,
          "receiver did not report actual overlapping roots and its bounded workers");
    release_first = true;
    const auto eof = stream.finish_input();
    check(eof.state==StreamReceiverState::input_ended && eof.next_public_slot==2,
          "pooled owners did not commit in public order");
}

void publication_releases_root_demand() {
    const auto deadline = std::chrono::steady_clock::now()+5s;
    std::atomic<bool> publishing = false, release = false, second = false;
    receiver_detail::ReceiverExecutor executor(2);
    executor.submit([&] {
        executor.parallel(0, 2, 2, {}, [](unsigned, std::size_t, std::stop_token) {});
    }, [&] {
        publishing = true;
        while (!release && std::chrono::steady_clock::now()<deadline) std::this_thread::sleep_for(1ms);
        publishing = false;
    });
    while (!publishing && std::chrono::steady_clock::now()<deadline) std::this_thread::sleep_for(1ms);
    check(publishing && executor.started_workers()==2, "root publication fixture did not start both workers");
    executor.submit([&] { second = true; }, [] {});
    while (!second && std::chrono::steady_clock::now()<deadline) std::this_thread::sleep_for(1ms);
    check(second && publishing && executor.peak_running_roots()==1,
          "completed root still counted as scoring while publishing its result");
    release = true;
}

void runnable_leaf_precedes_new_root() {
    const auto deadline = std::chrono::steady_clock::now()+5s;
    std::atomic<bool> helper_entered = false, release_helper = false, release_owner = false;
    std::atomic<bool> next_root = false, leaf_first = false, root_done = false;
    const auto await = [&](const std::atomic<bool>& flag) {
        while (!flag && std::chrono::steady_clock::now()<deadline) std::this_thread::sleep_for(1ms);
        return flag.load();
    };
    receiver_detail::ReceiverExecutor executor(2);
    executor.submit([&] {
        executor.parallel(0, 3, 2, {}, [&](unsigned, std::size_t index, std::stop_token) {
            if (index==0) (void)await(release_owner);
            else if (index==1) {
                helper_entered = true;
                (void)await(release_helper);
            } else {
                leaf_first = !next_root;
                release_owner = true;
            }
        });
    }, [] {});
    check(await(helper_entered), "fixture did not fill the shared worker pool");
    executor.submit([&] { next_root = true; }, [&] { root_done = true; });
    release_helper = true;
    check(await(root_done) && leaf_first, "later root displaced eligible leaf work from a free helper");
}

void oldest_eligible_batch_precedes_later_batch() {
    const auto deadline = std::chrono::steady_clock::now()+5s;
    std::atomic<bool> later_helper = false, older_batch = false, older_helper = false;
    std::atomic<bool> later_claimed = false, older_first = false, older_done = false, later_done = false;
    const auto await = [&](const std::atomic<bool>& flag) {
        while (!flag && std::chrono::steady_clock::now()<deadline) std::this_thread::sleep_for(1ms);
        return flag.load();
    };
    receiver_detail::ReceiverExecutor executor(3);
    executor.submit([&] {
        // Register the older batch after the later one is already running.
        if (!await(later_helper)) return;
        executor.parallel(7, 2, 2, {}, [&](unsigned lane, std::size_t, std::stop_token) {
            if (!lane) {
                older_batch = true;
                (void)await(older_helper);
            } else {
                older_first = !later_claimed;
                older_helper = true;
            }
        });
    }, [&] { older_done = true; });
    executor.submit([&] {
        executor.parallel(8, 3, 2, {}, [&](unsigned, std::size_t index, std::stop_token) {
            if (index==0) (void)await(older_helper);
            else if (index==1) {
                later_helper = true;
                (void)await(older_batch);
            } else later_claimed = true;
        });
    }, [&] { later_done = true; });
    check(await(older_done) && await(later_done) && older_first && later_claimed && executor.peak_workers()==3,
          "free helper did not advance the oldest eligible public slot before the later batch");
}

void simultaneous_batches_isolate_leaf_failure() {
    const auto deadline = std::chrono::steady_clock::now()+5s;
    constexpr auto planned_failure = "planned receiver leaf failure";
    std::atomic<bool> first_root = false, second_root = false;
    std::atomic<bool> first_entered = false, second_entered = false, failed = false;
    std::atomic<bool> first_done = false, second_done = false, healthy_failed = false;
    std::atomic<unsigned> healthy_work = 0;
    const auto await = [&](const std::atomic<bool>& flag) {
        while (!flag && std::chrono::steady_clock::now()<deadline) std::this_thread::sleep_for(1ms);
        return flag.load();
    };
    receiver_detail::ReceiverExecutor executor(4);
    executor.submit([&] {
        try {
            first_root = true;
            if (!await(second_root)) return;
            executor.parallel(0, 8, 4, {}, [&](unsigned lane, std::size_t, std::stop_token stop) {
                if (lane) {
                    if (await(first_entered) && await(second_entered)) throw Error(planned_failure);
                    return;
                }
                first_entered = true;
                while (!stop.stop_requested() && std::chrono::steady_clock::now()<deadline)
                    std::this_thread::sleep_for(1ms);
            });
        } catch (const std::exception& error) {
            failed = std::string_view(error.what())==planned_failure;
        }
    }, [&] { first_done = true; });
    // Start both roots before permitting either batch to occupy the pool.
    check(await(first_root), "first concurrent root did not start");
    executor.submit([&] {
        try {
            second_root = true;
            executor.parallel(1, 8, 4, {}, [&](unsigned lane, std::size_t, std::stop_token) {
                if (!lane) {
                    second_entered = true;
                    if (!await(first_entered)) throw Error("first concurrent batch did not start");
                }
                ++healthy_work;
            });
        } catch (...) {
            healthy_failed = true;
        }
    }, [&] { second_done = true; });
    check(await(first_done) && await(second_done) && failed && !healthy_failed && healthy_work==8 &&
          executor.peak_running_roots()==2 && executor.peak_workers()==4,
          "one concurrent batch failure leaked, stalled or cancelled unrelated work");
}

// A standalone stage's caller is lane zero of a private pool. Background
// leaves occupy the lanes a running urgent leaf cannot use, each exactly
// once, and a leaf can release more of them.
void stage_background_overlaps_urgent_leaf() {
    const auto deadline = std::chrono::steady_clock::now()+5s;
    const auto await = [&](auto ready, std::stop_token stop = {}) {
        while (!ready() && !stop.stop_requested() && std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_for(1ms);
        return ready();
    };
    receiver_detail::ReceiverExecutor executor(3);
    std::array<std::atomic<unsigned>, 6> runs{};
    std::atomic<bool> urgent_entered = false, urgent_saw_overlap = false;
    std::atomic<bool> release_held = false, held_started = false, owner_passed_limit = false;
    std::atomic<unsigned> started = 0, early_completed = 0, completed = 0;
    receiver_detail::ReceiverExecutor::Stage* handle = nullptr;
    receiver_detail::ReceiverExecutor::Stage stage(executor, 0, 3, {},
        [&](unsigned lane, std::size_t, std::stop_token stop) {
            check(lane==0, "the owner did not run its own urgent leaf on lane zero");
            urgent_entered = true;
            urgent_saw_overlap = await([&] { return early_completed==4; }, stop);
        },
        [&](unsigned lane, std::size_t index, std::stop_token stop) {
            check(lane<3, "background leaf received a lane outside its stage");
            ++runs.at(index);
            if (index<2) {
                // Occupy the two helper lanes until the owner enters its leaf.
                ++started;
                check(await([&] { return urgent_entered.load(); }, stop), "the owner did not enter its urgent leaf");
            }
            if (index==4) {
                if (!lane) owner_passed_limit = true;
                held_started = true;
                (void)await([&] { return release_held.load(); }, stop);
            }
            if (index==3) handle->release(6);
            ++completed;
            if (index<4) ++early_completed;
        });
    handle = &stage;
    check(stage.lanes()==3, "stage did not report its admitted lane bound");
    stage.release(4);
    check(await([&] { return started==2; }), "the fixture did not occupy both helper lanes");
    stage.post(1);
    stage.wait_urgent();
    check(urgent_saw_overlap, "released background leaves did not overlap the running urgent leaf");
    // The owner does not start a released leaf past its limit. A helper does.
    stage.wait_background(4);
    check(await([&] { return held_started.load(); }) && !owner_passed_limit,
          "the owner, not a free helper, started the leaf past its limit");
    // Nor does it wait for that running leaf, which precedes this range.
    stage.wait_background(6, 5);
    check(runs[5]==1 && completed==5 && !release_held,
          "owner waited for a running background leaf before its range");
    release_held = true;
    stage.wait_background(6);
    for (const auto& count : runs) check(count==1, "a background leaf was skipped or repeated");
    check(completed==6, "stage returned before every background leaf completed");
    bool rejected = false;
    try {
        stage.wait_background(7);
    } catch (const Error&) {
        rejected = true;
    }
    check(rejected, "stage waited for background work that was never released");
}

// Urgent leaves gate the owner, so no lane starts background work while an
// urgent leaf is unclaimed. A background failure reaches the owner's next
// wait, and leaves not yet started are abandoned.
void stage_urgent_priority_and_failure() {
    constexpr auto planned_failure = "planned background leaf failure";
    receiver_detail::ReceiverExecutor executor(2);
    std::atomic<unsigned> urgent_started = 0, late_background = 0, early_background = 0;
    {
        receiver_detail::ReceiverExecutor::Stage stage(executor, 0, 2, {},
            [&](unsigned, std::size_t index, std::stop_token stop) {
                ++urgent_started;
                // Leave one lane in its urgent leaf until the other lane
                // has entered the last one. This makes entry order visible
                // without assuming a claimed leaf is already executing.
                if (index==2) return;
                const auto need = index==0 ? 2U : 3U;
                const auto deadline = std::chrono::steady_clock::now()+5s;
                while (urgent_started<need && !stop.stop_requested() && std::chrono::steady_clock::now()<deadline)
                    std::this_thread::sleep_for(1ms);
                check(urgent_started>=need, "the urgent-priority fixture did not start its next leaf");
            },
            [&](unsigned, std::size_t, std::stop_token) {
                if (urgent_started<3) ++early_background;
                else ++late_background;
            });
        stage.post(3);
        stage.release(3);
        stage.wait_urgent();
        stage.wait_background(3);
        check(urgent_started==3 && !early_background && late_background==3,
              "a lane started background work before every urgent leaf was claimed");
    }
    std::atomic<unsigned> after_failure = 0;
    bool failed = false;
    std::stop_source external_stop;
    std::stop_token owner_stop;
    {
        receiver_detail::ReceiverExecutor::Stage stage(executor, 0, 2, external_stop.get_token(),
            [](unsigned, std::size_t, std::stop_token) {},
            [&](unsigned, std::size_t index, std::stop_token stop) {
                check(stop==owner_stop, "owner and leaves received different stage stop tokens");
                if (!index) throw Error(planned_failure);
                // Leaves already running observe the stage's cancellation.
                const auto deadline = std::chrono::steady_clock::now()+5s;
                while (!stop.stop_requested() && std::chrono::steady_clock::now()<deadline)
                    std::this_thread::sleep_for(1ms);
                if (!stop.stop_requested()) ++after_failure;
            });
        owner_stop = stage.stop_token();
        check(owner_stop.stop_possible() && !owner_stop.stop_requested(), "a live stage lacked its own stop token");
        stage.release(64);
        try {
            stage.wait_background(64);
        } catch (const Error& error) {
            failed = std::string_view(error.what())==planned_failure;
        }
        check(owner_stop.stop_requested() && !external_stop.stop_requested(),
              "a leaf failure did not stop owner work independently of the receiver");
    }
    check(failed && !after_failure, "background leaf failure did not stop its stage and reach the owner");
}

void idle_pool_stacks_remain_reserved() {
    constexpr std::size_t mib = 1024*1024;
    const auto p = profile();
    const auto o = options();
    std::size_t footprint = 8*mib;
    auto score = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, const Crypto&,
        auto, auto, unsigned workers, std::size_t, std::stop_token stop,
        receiver_detail::ReceiverExecutor* executor) {
        executor->parallel(plan.index, workers, workers, stop, [](unsigned, std::size_t, std::stop_token) {});
        return row(c, plan, SlotDecision::quiet);
    };
    auto stream = StreamReceiverFixture::make_with_executor(p, receiver(p), Crypto::amateur(), o, workspace, score,
        decode_short_message, {}, [&] { return footprint; });
    const auto controller_bytes = stream.report().peak_reserved_bytes-footprint;
    const auto captured = p.slot(0).observation.stop;
    const auto next = p.slot(1).observation.first;
    check(captured<=next && next-captured<=o.maximum_gap_samples, "idle stack fixture retains a prior input window");
    feed(stream, captured);
    const auto idle = stream.resume(true);
    check(idle.active_owners==0 && idle.next_public_slot==1 && idle.peak_executor_workers==*o.workers,
          "fixture did not leave all started workers idle");
    const auto half_stacks = *o.workers*stream_worker_stack_bytes()/2;
    footprint = *o.memory_limit_bytes-controller_bytes-half_stacks;
    const std::array extra{Complex{1,-2}};
    bool rejected = false;
    try {
        (void)stream.push(next, extra);
    } catch (const ReceiverWorkspaceError&) {
        rejected = true;
    }
    check(rejected && stream.report().input_stop==captured,
          "idle started workers' stack leases were released before shutdown");
    footprint = 8*mib;
    check(stream.push(next, extra)==StreamPushResult::accepted, "restored memory did not admit the unchanged input");
}

void simulation_borrows_only_idle_helpers() {
    constexpr std::size_t mib = 1024*1024;
    const auto p = profile();
    const auto o = options();
    std::size_t footprint = 8*mib;
    std::atomic<bool> release = false;
    std::atomic<unsigned> jobs = 0, scorer_lanes = 0;
    auto score = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, const Crypto&,
        auto, auto, unsigned workers, std::size_t, std::stop_token stop,
        receiver_detail::ReceiverExecutor* executor) {
        scorer_lanes = workers;
        while (!release && !stop.stop_requested()) std::this_thread::sleep_for(1ms);
        executor->parallel(plan.index, workers, workers, stop, [](unsigned, std::size_t, std::stop_token) {});
        return row(c, plan, SlotDecision::quiet);
    };
    auto stream = StreamReceiverFixture::make_with_executor(p, receiver(p), Crypto::amateur(), o, workspace, score,
        decode_short_message, {}, [&] { return footprint; });
    const auto initial = stream.report().peak_reserved_bytes;
    const auto stack = stream_worker_stack_bytes()+1024;
    footprint = *o.memory_limit_bytes-(initial-footprint)-stack;
    const auto job = [&](std::size_t) { ++jobs; };
    check(!stream.try_simulation_jobs(*o.workers, job) && !jobs && !stream.report().peak_executor_workers,
          "simulation started unadmitted helper stacks");
    footprint = 8*mib;
    check(stream.try_simulation_jobs(*o.workers, job) && jobs==*o.workers,
          "idle simulation wave did not finish every job");
    const auto lent = stream.report();
    check(lent.peak_executor_workers==*o.workers-1 && lent.peak_reserved_bytes==initial+(*o.workers-1)*stack,
          "simulation helpers did not share the receiver's bound or reserve their stacks");

    feed(stream, p.slot(0).observation.stop);
    check(stream.report().active_owners==1 && !stream.try_simulation_jobs(*o.workers, job) && jobs==*o.workers,
          "simulation borrowed workers while a slot owned DSP work");
    release = true;
    const auto scored = stream.resume(true);
    check(scored.next_public_slot==1 && scorer_lanes==*o.workers && scored.peak_executor_workers==*o.workers,
          "simulation borrowing reduced the receiver's full worker budget");
}

void simulation_workspace_checks_all_windows() {
    auto config = profile().config();
    config.clock_bound_ppm = 5'000;
    config.capture_lead_seconds = .25;
    config.capture_trail_seconds = .5;
    const PublicProfile p(config);
    auto c = receiver(p);
    c.clock_bound_ppm = config.clock_bound_ppm;
    auto o = options();
    o.memory_limit_bytes = 512U * 1024 * 1024;
    o.maximum_pending_messages = 1;
    const auto growth = StreamingChannel::maximum_working_bytes;
    check(stream_simulation_workspace_fits(p, c, o, NativeMessageProfile{}, 0, growth),
          "simulation workspace fixture's first public window was not admitted");
    check(!stream_simulation_workspace_fits(p, c, o, NativeMessageProfile{}, 10'000'000, growth),
          "simulation workspace ignored late-calendar observation growth");
    check(!stream_simulation_workspace_fits(p, c, o, NativeMessageProfile{}, 0, growth,
              std::chrono::steady_clock::time_point::min()),
          "simulation workspace ignored an expired optional planning budget");
    check(stream_simulation_workspace_fits(p, c, o, NativeMessageProfile{}, 2, growth),
          "simulation workspace fixture's three public windows did not fit");

    class InteriorWorkspaceBackend final : public receiver_detail::ReceiverBulkBackend {
    public:
        std::unique_ptr<receiver_detail::FineBulk> make_fine(double, double) override { return {}; }
        std::unique_ptr<receiver_detail::CoarseBulk> make_coarse(double, double) override { return {}; }
        std::size_t fine_host_bytes(std::size_t, std::size_t) const override { return 0; }
        std::size_t coarse_host_bytes(std::size_t, std::size_t, std::size_t) const override {
            // The preflight checks the endpoints, then the interior window.
            return ++quotes == 3 ? std::size_t{1} << 30 : 0;
        }
        receiver_detail::BulkReceipt receipt() const override { return {}; }
        mutable unsigned quotes = 0;
    };
    auto backend = std::make_shared<InteriorWorkspaceBackend>();
    c.bulk_backend = backend;
    check(!stream_simulation_workspace_fits(p, c, o, NativeMessageProfile{}, 2, growth) && backend->quotes == 3,
          "simulation workspace ignored an interior peak above the endpoint quotes");
}

void inter_window_gap_and_rearm() {
    const auto p = profile();
    const auto score = [](const ReceiverConfig& c, const ReceiverSlotPlan& plan, const Crypto&,
        auto, auto, unsigned, std::size_t, std::stop_token) {
        const auto i = plan.index;
        return (i<3 || (i>=5 && i<8)) ? row(c, plan, SlotDecision::data, i==2 || i==7) :
            row(c, plan, SlotDecision::quiet);
    };
    auto stream = StreamReceiverFixture::make(p, receiver(p), Crypto::amateur(), options(), workspace, score);
    const auto first_stop = p.slot(0).observation.stop;
    check(first_stop+1<p.slot(1).observation.first, "fixture does not place the gap outside either window");
    feed(stream, first_stop);
    const auto pending=stream.resume(true);
    check(pending.observed_bits==1, "first DATA slot did not reach the codec");
    check(pending.wrong_key_evidence.available && pending.wrong_key_evidence.data_bits==1 &&
          pending.wrong_key_evidence.passing_bits.back()==1,
          "pending stream report omitted baseline browser evidence");
    feed(stream, p.slot(4).observation.stop, 1);
    const auto recovered = stream.resume(true);
    check(recovered.state==StreamReceiverState::receiving && !recovered.recovering &&
          recovered.next_public_slot==5 && stream.drain_messages().empty(),
          "loss between observations decoded a suffix or failed quiet rearm");
    check(recovered.wrong_key_evidence.data_bits==0 && !recovered.wrong_key_evidence.available,
          "capture-gap rearm retained stale admission counts");
    feed(stream, p.slot(9).observation.stop);
    stream.resume(true);
    const auto messages = stream.drain_messages();
    check(messages.size()==1 && messages.front().first_public_slot==5 && messages.front().stop_public_slot==10 &&
          messages.front().message.filtered_text=="e", "rearmed receiver did not accept the next complete episode");
}

void rejected_episode_requires_two_contiguous_quiet_slots() {
    const auto p = profile();
    constexpr std::uint64_t first = 41;
    auto o = options();
    o.first_slot = first;
    o.first_input_sample = p.slot(first).observation.first;
    o.require_quiet_rearm = true;
    const std::array decisions{
        SlotDecision::ambiguous, SlotDecision::data, SlotDecision::quiet,
        SlotDecision::ambiguous, SlotDecision::quiet, SlotDecision::quiet,
        SlotDecision::data, SlotDecision::quiet, SlotDecision::quiet};
    const auto score = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, const Crypto&,
        auto, auto, unsigned, std::size_t, std::stop_token) {
        const auto offset = static_cast<std::size_t>(plan.index-first);
        return row(c, plan, decisions.at(offset), offset==6 ? 1 : 0);
    };
    auto stream = StreamReceiverFixture::make(p, receiver(p), Crypto::amateur(), o, workspace, score);
    std::vector<StreamSlotReceipt> receipts;
    for (std::size_t i=0; i<decisions.size(); ++i) {
        const auto index = first+i;
        feed(stream, p.slot(index).observation.stop);
        (void)stream.resume(true);
        auto ready = stream.drain_recent_slots();
        receipts.insert(receipts.end(), std::make_move_iterator(ready.begin()), std::make_move_iterator(ready.end()));
        if (i<5)
            check(stream.report().recovering,
                  "a single quiet slot or interrupted quiet sequence rearmed the receiver");
        if (i==5)
            check(!stream.report().recovering && !stream.report().episode_first_public_slot,
                  "two contiguous quiet slots did not rearm the receiver cleanly");
        if (i==6)
            check(stream.report().episode_first_public_slot==first+6,
                  "post-rearm DATA did not start a fresh episode at its public slot");
    }
    check(receipts.size()==decisions.size(), "recovery sequence did not preserve all nine slot receipts");
    for (std::size_t i=0; i<receipts.size(); ++i) {
        const auto expected=p.slot(first+i).symbol_ordinal;
        check(receipts[i].score.index==first+i && receipts[i].symbol_ordinal==expected &&
              receipts[i].score.decision==decisions[i],
              "recovery failed to preserve addressed raw slot decisions");
    }
    check(receipts[1].score.bit==0 && receipts[6].score.bit==1,
          "recovery suppressed or altered a prearranged raw alarm bit");
    const auto messages=stream.drain_messages();
    check(messages.size()==1 && messages.front().first_public_slot==first+6 &&
          messages.front().stop_public_slot==first+9 && messages.front().message.physical_complete &&
          messages.front().message.raw_bits_complete() && messages.front().message.observed_bits==1 &&
          messages.front().message.received_bits==Bytes({1}) &&
          !messages.front().message.decoded_content,
          "rejected prefix decoded as a suffix or the rearmed complete episode failed");
}

void application_growth_keeps_live_dsp_reservations() {
    constexpr std::size_t mib = 1024 * 1024;
    constexpr std::size_t dsp = 48*mib;
    const auto stack = stream_worker_stack_bytes();
    const auto slot_charge = dsp+2*stack;
    auto footprint = 8*mib;
    auto o = options();
    o.memory_limit_bytes = footprint+2*slot_charge+2*stack+8*mib;
    const auto p = profile(true);
    std::atomic<bool> release_first = false;
    auto scorer = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, const Crypto& key,
        std::span<const Complex> iq, std::span<const std::uint8_t> valid, unsigned workers,
        std::size_t memory, std::stop_token stop) {
        // Slot zero's large DSP allocation is still ahead. Free the second
        // owner while slot zero remains admitted at its full bound.
        if (!plan.index) while (!release_first && !stop.stop_requested()) std::this_thread::sleep_for(1ms);
        return single_e(c, plan, key, iq, valid, workers, memory, stop);
    };
    auto stream = StreamReceiverFixture::make(p, receiver(p), Crypto::amateur(), o,
        [](const ReceiverConfig&, const ReceiverSlotPlan&, unsigned) { return dsp; },
        scorer, decode_short_message, {}, [&] { return footprint; });
    feed(stream, p.slot(1).observation.stop);
    const auto deadline = std::chrono::steady_clock::now()+2s;
    auto state = stream.resume();
    while (state.active_owners!=1 && std::chrono::steady_clock::now()<deadline) {
        std::this_thread::sleep_for(1ms);
        state = stream.resume();
    }
    check(state.active_owners==1 && state.uncommitted_slots==2 && state.next_public_slot==0,
          "memory fixture did not leave one deferred slot and one completed receipt");
    // An unrelated footprint increase can exceed the original in-flight
    // accounting without allocating any of that slot's deferred DSP.
    footprint += slot_charge+4*mib;
    feed(stream, p.slot(2).observation.stop);
    state = stream.resume();
    check(state.state==StreamReceiverState::receiving && state.active_owners==1 && state.uncommitted_slots==2,
          "external process growth concealed a live slot's unmaterialized workspace");
    release_first = true;
    state = stream.resume(true);
    check(state.state==StreamReceiverState::receiving && state.next_public_slot==3,
          "ready slot did not run after the deferred workspace lease was released");
}

void eof_cancel_and_workspace() {
    const auto p = profile();
    auto o = options();
    auto eof = StreamReceiverFixture::make(p, receiver(p), Crypto::amateur(), o, workspace, single_e);
    feed(eof, p.slot(3).observation.stop);
    const auto eof_report = eof.finish_input();
    check(eof_report.state==StreamReceiverState::input_ended && eof_report.next_public_slot==4 &&
          eof.drain_messages().empty(), "EOF produced physical completion without two quiet slots");

    std::atomic<unsigned> observed_stop = 0, started = 0;
    auto blocking = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, const Crypto&,
        auto, auto, unsigned workers, std::size_t, std::stop_token stop, receiver_detail::ReceiverExecutor* executor) {
        executor->parallel(plan.index, workers, workers, stop, [&](unsigned, std::size_t, std::stop_token task_stop) {
            ++started;
            while (!task_stop.stop_requested()) std::this_thread::sleep_for(1ms);
            ++observed_stop;
        });
        return row(c, plan, SlotDecision::quiet);
    };
    auto cancelled = StreamReceiverFixture::make_with_executor(p, receiver(p), Crypto::amateur(), o, workspace, blocking);
    feed(cancelled, p.slot(0).observation.stop);
    const auto deadline = std::chrono::steady_clock::now()+2s;
    while (started!=*o.workers && std::chrono::steady_clock::now()<deadline) std::this_thread::sleep_for(1ms);
    check(started==*o.workers, "cancellation fixture did not start all live leaves");
    std::jthread request([&] {
        std::this_thread::sleep_for(2ms);
        cancelled.request_cancel();
    });
    const auto stop = cancelled.wait_for_slot_completion();
    check(observed_stop==*o.workers && stop.state==StreamReceiverState::cancelled && stop.next_public_slot==0 &&
          cancelled.drain_messages().empty() && cancelled.drain_recent_slots().empty(),
          "cancel released live work without draining it or committed a stale result");

    std::atomic<bool> unexpected_score = false;
    auto rejected = StreamReceiverFixture::make(p, receiver(p), Crypto::amateur(), o,
        [](const ReceiverConfig&, const ReceiverSlotPlan&, unsigned) { return 512*1024*1024; },
        [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, const Crypto&,
            auto, auto, unsigned, std::size_t, std::stop_token) {
            unexpected_score = true;
            return row(c, plan, SlotDecision::quiet);
        });
    feed(rejected, p.slot(0).observation.stop);
    check(!unexpected_score && rejected.report().state==StreamReceiverState::resource_limit &&
          rejected.drain_messages().empty(), "workspace rejection allocated or completed a slot");
}

void resource_resolution() {
    StreamReceiverOptions automatic;
    automatic.memory_limit_bytes = 1;
    const auto resolved = resolve_stream_receiver_resources(automatic);
    check(resolved.hardware_threads>0 && resolved.workers==2*resolved.hardware_threads &&
          resolved.slot_owners==resolved.workers && resolved.memory_limit_bytes==1,
          "automatic software capacity lost hardware threads or altered an explicit memory limit");
    automatic.workers = resolved.workers+3;
    const auto worker_only = resolve_stream_receiver_resources(automatic);
    check(worker_only.workers==*automatic.workers && worker_only.slot_owners==*automatic.workers,
          "automatic owner limit ignored an explicit worker-only allocation");
    automatic.slot_owners = *automatic.workers-1;
    const auto explicit_limits = resolve_stream_receiver_resources(automatic);
    check(explicit_limits.workers==*automatic.workers && explicit_limits.slot_owners==*automatic.slot_owners,
          "explicit intentional overcommit was changed");
}

void grouped_first_window_admission() {
    PublicProfileConfig declared;
    declared.format.sample_rate = 600;
    declared.format.inner_rate_hz = 3.6;
    declared.format.added_symbols = 1;
    declared.format.added_interleave = false;
    declared.format.minimum_carrier_spacing_hz = 125;
    declared.format.bit_seconds = .1;
    declared.data_if_hz = 150;
    declared.capture_lead_seconds = .8;
    declared.capture_trail_seconds = .75;
    declared.arrival_low_seconds = -.5;
    declared.arrival_high_seconds = .5;
    declared.cfo_bound_hz = .0005;
    declared.clock_bound_ppm = 400;
    const PublicProfile profile(declared);
    auto rx = receiver(profile);
    rx.frequency_bound_hz = declared.cfo_bound_hz;
    rx.clock_bound_ppm = declared.clock_bound_ppm;
    rx.native_coarse_precision = NativeCoarsePrecision::fp64;
    const auto slot = make_receiver_slot_plan(profile, rx, 0);
    auto limited = options();
    limited.workers = 2;
    limited.slot_owners = 1;
    const auto full = receiver_slot_workspace(rx, slot, *limited.workers);
    const auto grouped = receiver_detail::grouped_receiver_slot_workspace(rx, slot, *limited.workers);
    check(grouped && *grouped < full, "first-window fixture requires a reduced full-receiver grouped lease");
    limited.memory_limit_bytes = *grouped;
    check_simulation_first_window_workspace(profile, rx, limited);
    --*limited.memory_limit_bytes;
    bool rejected = false;
    try { check_simulation_first_window_workspace(profile, rx, limited); }
    catch (const ReceiverWorkspaceError&) { rejected = true; }
    check(rejected, "simulation must reject even grouped admission below its complete first-window lease");

    // Keep a generous gap between the DSP leases so process footprint and
    // worker stacks fit without relying on allocator or host timing details.
    constexpr std::size_t headroom = 128 * 1024 * 1024;
    check(slot.stop_sample < 120'000 && full - *grouped > headroom,
          "forced grouped dispatch fixture needs a bounded capture with room for controller memory");
    const auto key = Crypto::amateur();
    const auto receive = [&](std::span<const Complex> iq, std::size_t ceiling) {
        auto options = limited;
        options.memory_limit_bytes = ceiling;
        CompleteStreamReceiver receiver(profile, rx, key, options);
        for (std::size_t first = 0; first < iq.size();) {
            const auto count = std::min(iq.size() - first, options.maximum_input_chunk_samples);
            check(receiver.push(first, iq.subspan(first, count)) == StreamPushResult::accepted,
                  "dispatch fixture unexpectedly backpressured before one complete slot");
            first += count;
        }
        const auto report = receiver.finish_input();
        auto receipts = receiver.drain_recent_slots();
        check(report.state == StreamReceiverState::input_ended && report.next_public_slot == 1 &&
              report.resources.workers == *options.workers && report.peak_reserved_bytes <= ceiling &&
              receiver.drain_messages().empty() && receipts.size() == 1 && receipts.front().workers == *options.workers &&
              receipts.front().pattern_epoch == slot.format.epoch && receipts.front().symbol_ordinal == slot.format.symbol_ordinal,
              "native dispatch must score one addressed slot within its lease without emitting a message at EOF");
        return std::move(receipts.front().score);
    };
    const std::vector<Complex> quiet(slot.stop_sample);
    std::vector<Complex> wanted(slot.stop_sample);
    const auto rate = static_cast<long double>(rx.sample_rate_hz);
    const auto source_begin = slot.first_sample + (slot.window_capture_lead_seconds + slot.source_start_seconds) * rate;
    PatternSource source(slot.format, key, 1);
    for (std::size_t row = 0; row < wanted.size(); ++row)
        wanted[row] = source.sample_at(static_cast<long double>(row) - source_begin);

    // Run both reduced shapes before allowing the allocator to retain any
    // pages from a roomy bank. Each invocation closes its executor on return.
    const std::array bounded{receive(quiet, full - 1), receive(wanted, full - 1)};
    const std::array ordinary{receive(quiet, full + headroom), receive(wanted, full + headroom)};
    for (std::size_t i = 0; i < bounded.size(); ++i) {
        const auto& actual = bounded[i];
        const auto& expected = ordinary[i];
        const auto decision = i ? SlotDecision::data : SlotDecision::quiet;
        const auto bit = i ? std::optional<std::uint8_t>{1} : std::nullopt;
        check(actual.coarse_precision_reason == "memory-bounded-epoch-fp64" &&
              expected.coarse_precision_reason == "explicit-fp64" &&
              actual.complete && actual.all_valid && actual.zero_h0_verified && actual.decision == decision &&
              expected.complete && expected.decision == decision && actual.bit == bit && expected.bit == bit &&
              actual.coarse_workspaces == expected.coarse_workspaces && actual.coarse_arrival_points == expected.coarse_arrival_points &&
              actual.coarse_frequency_points == expected.coarse_frequency_points && actual.consumed_samples == expected.consumed_samples &&
              actual.fine_candidates == expected.fine_candidates && actual.basis_rows == expected.basis_rows &&
              actual.selected_prior_mass == expected.selected_prior_mass && actual.bit_evidence == expected.bit_evidence &&
              actual.operational_log_e == expected.operational_log_e && actual.operational_bit_evidence == expected.operational_bit_evidence &&
              actual.quiet_energy == expected.quiet_energy && actual.quiet_modes == expected.quiet_modes &&
              actual.quiet_threshold == expected.quiet_threshold,
              "grouped execution at a forced cap must preserve wanted DATA, physical quiet and complete public work");
    }
}

void public_observation_input_bound_diagnostic() {
    const auto p = profile();
    const auto rx = receiver(p);
    const auto plan = make_receiver_slot_plan(p, rx, 0);
    const auto requested_samples = plan.stop_sample - plan.first_sample;
    auto limited = options();
    limited.maximum_buffer_samples = 1;
    limited.maximum_gap_samples = 0;

    bool rejected_with_bound_details = false;
    try {
        (void)StreamReceiverFixture::make(p, rx, Crypto::amateur(), limited, workspace,
            [](const ReceiverConfig& config, const ReceiverSlotPlan& slot, const Crypto&,
               auto, auto, unsigned, std::size_t, std::stop_token) {
                return row(config, slot, SlotDecision::quiet);
            });
    } catch (const ReceiverWorkspaceError& error) {
        const std::string message = error.what();
        std::ostringstream requested;
        requested << "requested " << requested_samples << " samples (";
        rejected_with_bound_details = message.find("Robust public observation exceeds the local input bound") != std::string::npos &&
            message.find(requested.str()) != std::string::npos &&
            message.find("Maximum admitted 1 samples (") != std::string::npos &&
            message.find("explicit maximum_buffer_samples") != std::string::npos &&
            message.find("total receiver memory limit") != std::string::npos &&
            message.find("DSP search needs additional workspace") != std::string::npos;
    }
    check(rejected_with_bound_details,
          "public input-bound rejection must preserve its error class and report requested/admitted geometry and memory context");
}

void long_addressed_episode_and_decode_reservation(bool private_key, bool grow_before_decode) {
    const auto p = profile();
    constexpr std::uint64_t first = 11;
    constexpr std::array<std::uint8_t,64> serpent_root{0x87}, aes_root{0x62};
    const auto key = private_key ? Crypto::from_independent_roots(serpent_root,aes_root) : Crypto::amateur();
    const NativeMessageProfile message{FecMode::rs60, true, 512, key};
    const Bytes text(17, 'e');
    const auto draft = prepare_text_message(text, message);
    check(draft.wire_bits()==message_interval_bits, "bounded long scheduler fixture changed geometry");
    auto generate = draft.bit_source(first, [&](std::uint64_t index) { return message_address(p, index); });
    Bytes bits(draft.wire_bits());
    for (std::size_t i=0; i<bits.size(); ++i) bits[i] = generate(i);
    auto o = options();
    o.first_slot = first;
    o.first_input_sample = p.slot(first).observation.first;
    o.maximum_pending_messages = 1;
    std::atomic<std::size_t> footprint = 8*1024*1024;
    auto score = [&](const ReceiverConfig& c, const ReceiverSlotPlan& plan, const Crypto&,
                    auto, auto, unsigned, std::size_t, std::stop_token) {
        const auto relative = plan.index-first;
        if (relative<bits.size()) return row(c, plan, SlotDecision::data, bits[relative]);
        if (grow_before_decode && relative==bits.size()+1) footprint = *o.memory_limit_bytes;
        return row(c, plan, SlotDecision::quiet);
    };
    auto stream = StreamReceiverFixture::make(p, receiver(p), key, o, workspace, score,
        message_decoder(message.fec), message_receiver_options(message), [&] { return footprint.load(); });
    const auto endpoint = p.slot(first+bits.size()+1).observation.stop;
    check(endpoint-*o.first_input_sample<8'000'000, "long scheduler fixture exceeded sample budget");
    feed(stream, endpoint);
    const auto report = stream.resume(true);
    const auto messages = stream.drain_messages();
    if (grow_before_decode) {
        check(report.state==StreamReceiverState::resource_limit && messages.empty(),
              "application growth spent the reserved native source decoder workspace");
    } else {
        check(messages.size()==1 && messages.front().first_public_slot==first &&
              messages.front().stop_public_slot==first+bits.size()+2 &&
              messages.front().message.decoded_content &&
              messages.front().message.decoded_content->authenticated==private_key &&
              messages.front().message.decoded_content->message.data==text,
              "native stream did not commit the addressed long content in slot order");
    }
}
} // namespace

int main() {
    try {
        resource_resolution();
        grouped_first_window_admission();
        dated_capture_keeps_canonical_calendar();
        packed_data_aperture();
        packed_data_aperture_retains_delayed_energy();
        scheduled_carrier_beat_aperture();
        scheduled_gap_fill_emission();
        scheduled_bridge_preserves_helper_and_fhss();
        order_and_backpressure();
        overlap_lease_uses_only_spare_memory();
        closed_executor_adds_no_worker();
        retry_after_one_completion();
        staggered_windows_share_workers();
        publication_releases_root_demand();
        runnable_leaf_precedes_new_root();
        oldest_eligible_batch_precedes_later_batch();
        simultaneous_batches_isolate_leaf_failure();
        stage_background_overlaps_urgent_leaf();
        stage_urgent_priority_and_failure();
        idle_pool_stacks_remain_reserved();
        simulation_borrows_only_idle_helpers();
        simulation_workspace_checks_all_windows();
        public_observation_input_bound_diagnostic();
        inter_window_gap_and_rearm();
        rejected_episode_requires_two_contiguous_quiet_slots();
        application_growth_keeps_live_dsp_reservations();
        eof_cancel_and_workspace();
        long_addressed_episode_and_decode_reservation(false, false);
        long_addressed_episode_and_decode_reservation(false, true);
        long_addressed_episode_and_decode_reservation(true, false);
        std::cout << "Native Robust stream scheduler checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
