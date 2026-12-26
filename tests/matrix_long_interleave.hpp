#pragma once

// Long-word satellite qualification. Included after the common wire and
// timing helpers in test_matrix_interleave.cpp.
void check_long_interleave() {
    using namespace datapump::matrix;

    const auto run = [](Profile profile, std::span<const std::uint16_t> payloads,
                        unsigned group_depth, const char* name, unsigned seed, double clock_ppm = 0.) {
        const auto key = Crypto::amateur();
        const auto start = utc_data_start_at_or_after(opening, profile);
        const auto tx = transmit(profile, key, payloads, start);
        const auto depth = profile.mfsk_interleave_depth();
        check(depth >= group_depth && profile.mfsk_group(payloads.size(), 0).depth == group_depth,
              "Long satellite case did not select the requested full-message interleaving");

        // A receive-side sample/frequency error and several severe fades.
        // These are bounded engineering holdouts, not a claim about a
        // satellite's exact fade distribution. The receiver sees no message
        // length and must confirm all five physical quiet opportunities.
        const auto prefix = std::size_t(profile.iq_rate()) * 3 / 20;
        const auto tail_slots = profile.receive_tail_slots(payloads.size(), satellite_quiet_slots);
        std::vector<Sample> capture(prefix + tx.size() +
                                   std::size_t(tail_slots) * profile.block_samples() + 2 * profile.iq_rate());
        const double rate_scale = 1. + clock_ppm * 1.e-6;
        const auto received_data = std::size_t(std::ceil(double(tx.size()) / rate_scale));
        if (clock_ppm != 0.) {
            // Change the waveform itself, including tone timing, rather
            // than injecting the correct slope as receiver side information.
            detail::sample_bandlimited_clock(tx, 0, 0, rate_scale,
                                              std::span(capture).subspan(prefix, received_data));
        }
        std::mt19937 random(seed);
        std::normal_distribution<float> normal(0.f, .70710678f);
        double mean_power = 0.;
        for (const auto sample : tx) mean_power += std::norm(sample);
        mean_power /= tx.size();
        check(std::isfinite(mean_power) && mean_power > 0., "Long satellite waveform has no energy");
        // 17.96 dB-Hz at 8 kHz. Also erase more than a whole
        // chronological word, then impose the three deep fades.
        const float gain = float(std::sqrt(1. / (128. * mean_power)));
        constexpr std::array<std::pair<double, double>, 3> fades{{
            {42., 57.}, {173., 197.}, {347., 371.}
        }};
        for (std::size_t i = 0; i < capture.size(); ++i) {
            auto sample = capture[i];
            capture[i] = {normal(random), normal(random)};
            if (i < prefix || i - prefix >= received_data) continue;
            if (clock_ppm == 0.) sample = tx[i - prefix];
            const double seconds = double(i - prefix) / profile.iq_rate_hz();
            if (seconds >= 205. && seconds < 205. + 1.05 * profile.mean_word_seconds()) continue;
            float fade = 1.f;
            for (const auto [begin, end] : fades)
                if (seconds >= begin && seconds < end) fade = .0251189f; // -32 dB power
            // A small in-model carrier displacement. Its accumulated phase
            // is deterministic and bounded over the complete long message.
            const double phase = 2. * std::numbers::pi * (21. * seconds + .5 * .012 * seconds * seconds);
            capture[i] += sample * (gain * fade) *
                          Sample{float(std::cos(phase)), float(std::sin(phase))};
        }

        Search search{.first_ordinal = utc_transmit_word_address(profile, start, 0),
                      .ordinal_count = 1, .quiet_slots = satellite_quiet_slots,
                      .carrier_radius_hz = 48.f, .workers = 2, .compute = Compute::cpu,
                      .keep_detector = false, .spread = true, .spread_bins = 4,
                      .acquisition_window_samples = unsigned(prefix + profile.iq_rate_hz() / 10),
                      .clock_trial_ppm = clock_ppm == 0. ? 25.f : 100.f};
        search.wide_offset_guard_hz = 51.f + search.spread_bins * profile.mfsk_frequency_bin_hz() -
                                      search.carrier_radius_hz;
        search.carrier_slew_hz_per_second = .02f;
        Receiver receiver(profile, key, search);
        receiver.set_capture_utc(start - std::chrono::milliseconds(150));
        std::size_t next = 0;
        unsigned quiet = 0, complete = 0;
        for (std::size_t at = 0; at < capture.size();) {
            const auto n = std::min<std::size_t>(16000, capture.size() - at);
            for (const auto& receipt : receiver.push(std::span(capture).subspan(at, n))) {
                if (receipt.decision == Decision::data) {
                    check(!complete && next < payloads.size() && receipt.payload == payloads[next],
                          "Long satellite interleaver lost, forged or reordered a DATA word");
                    check(receipt.ordinal == utc_transmit_word_address(profile, start, next),
                          "Long satellite interleaver changed the UTC word address");
                    check_layout(profile, receipt, payloads.size(), next);
                    ++next;
                    quiet = 0;
                } else if (receipt.decision == Decision::quiet) {
                    if (next == payloads.size()) ++quiet;
                } else if (receipt.decision == Decision::uncertain) {
                    quiet = 0;
                } else if (receipt.decision == Decision::complete) {
                    check(next == payloads.size() && quiet + 1 == satellite_quiet_slots,
                          "Long satellite message closed before data and scored quiet");
                    ++complete;
                }
            }
            at += n;
        }
        const auto stats = receiver.processing();
        check(next == payloads.size() && complete == 1 && quiet + 1 == satellite_quiet_slots &&
              stats.received == capture.size() && !stats.input_gaps,
              "Long satellite blind replay did not finish on five physical quiet slots");
        std::cout << "long_interleave=" << name << " depth=" << group_depth << " seconds="
                  << double(tx.size()) / profile.iq_rate_hz() << " data=" << next
                  << " clock_ppm=" << clock_ppm << " quiet=" << quiet + 1 << " input_gaps=" << stats.input_gaps << std::endl;
    };

    // RS-44's recent 31.25 Hz plan is 3 × 40 looks, 122.88 seconds per
    // word. AO-7 A/B use separate 25/50-copy, 10-look receive geometries.
    const Profile rs44{.copies = 3, .address_mode = AddressMode::utc,
                       .waveform = Waveform::mid_15_31, .audio_carrier_hz = 1650.,
                       .rf_shift_hz = 145979350., .absolute_carrier_hz = 145981000.,
                       .coded_mfsk = true, .mfsk_looks = 40};
    check(std::abs(double(rs44.block_samples()) / rs44.iq_rate_hz() - 122.88) < .01,
          "RS-44 stress geometry is not 122.88 seconds per word");
    constexpr std::array<std::uint16_t, 4> four{173, 841, 337, 602};
    constexpr std::array<std::uint16_t, 7> seven{173, 841, 337, 602, 914, 55, 700};
    run(rs44, four, 4, "RS-44-4x122.88", 730044);
    run(rs44, seven, 7, "RS-44-7x122.88", 730047);
    run(rs44, seven, 7, "RS-44-7x122.88", 730048, 93.);

    auto ao7 = rs44;
    ao7.waveform = Waveform::mid_15_62;
    ao7.mfsk_looks = 10;
    // As in the live receiver, address each waveform by nominal uplink.
    // The simulated paths are independent, with only one mode available.
    ao7.copies = 25;
    ao7.absolute_carrier_hz = 145'887'000.;
    ao7.rf_shift_hz = *ao7.absolute_carrier_hz - *ao7.audio_carrier_hz;
    check(std::abs(double(ao7.block_samples()) / ao7.iq_rate_hz() - 128.) < .01,
          "AO-7 stress geometry is not 128 seconds per word");
    run(ao7, four, 4, "AO-7-A", 753001);

    ao7.copies = 50;
    ao7.absolute_carrier_hz = 432'162'000.;
    ao7.rf_shift_hz = *ao7.absolute_carrier_hz - *ao7.audio_carrier_hz;
    check(std::abs(double(ao7.block_samples()) / ao7.iq_rate_hz() - 256.) < .01,
          "AO-7 stress geometry is not 256 seconds per word");
    run(ao7, four, 4, "AO-7-B", 753002);
    check(ao7.mfsk_slopes_for(100.,4) == 11, "Long holdout lost the expanded clock grid");
    for (double ppm : {-93.,93.}) run(ao7, four, 4, "AO-7-B", 753003, ppm);
}
