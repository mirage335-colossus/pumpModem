#pragma once

// A bounded, five-word blind replay at a long symbol hold. It exercises the
// public UTC opening search and receiver on non-ideal sample timing, without
// allocating a second multi-minute IQ recording.
void deep_hf_interleave_replay(Compute compute = Compute::cpu, unsigned looks = 320,
                               unsigned copies = 1, double clock_ppm = 73., double energy = .25) {
    constexpr std::array<std::uint16_t, 5> words{713, 82, 1001, 419, 267};
    constexpr unsigned quiet_slots = 2;
    Profile p{.copies = copies, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
              .audio_carrier_hz = 1650., .coded_mfsk = true, .mfsk_looks = looks,
              .mfsk_blind_limit = 5, .mfsk_page_search = true};
    check(p.mfsk_interleave_depth() == 5 && p.mfsk_group(words.size(), 0).depth == 5,
          "Long HF replay did not use one five-word interleave span");
    check(p.mfsk_clock_grid_fits(100.) && p.mfsk_slopes(100.) > 1,
          "Long HF replay truncated the full oscillator search");

    const auto key = Crypto::amateur();
    const auto initial = utc_data_start_at_or_after(opening, p);
    const auto tx = transmit(p, key, words, initial);
    const auto period = std::chrono::nanoseconds(p.iq_sample_period_ns());
    const auto scale = 1. + clock_ppm * 1.e-6;
    const auto physical_samples = std::size_t(std::ceil(tx.size() / scale));
    // Lose 45% of the entire train. Find its UTC opening from the first
    // retained sample, without passing in a missing-sample count.
    const auto cut = std::size_t(std::ceil((0.45 * tx.size() + 0.125 * p.iq_rate_hz()) / scale));

    Search search{.quiet_slots = quiet_slots, .carrier_radius_hz = 0.f, .workers = 2,
                  .compute = compute, .keep_detector = true, .spread = false,
                  .clock_trial_ppm = 100.};
    const auto tail = p.receive_tail_slots(words.size(), quiet_slots) * p.block_samples();
    const auto fit = p.tone_samples() + search.tracking_radius_steps(p) * p.acquisition_step_samples();
    const auto slip = std::abs(clock_ppm) + std::max(search.clock_trial_ppm, search.clock_tolerance_ppm);
    const auto guard = 2 * fit + 2 * detail::fractional_support_samples + std::size_t(std::ceil(
        std::max(4u, p.mfsk_interleave_depth() + 1u) * p.max_word_samples() * slip * 1.001e-6));
    const auto end = physical_samples + tail + std::max<std::size_t>(guard, p.iq_rate());

    double average = 0.;
    for (const auto sample : tx) average += std::norm(sample);
    average /= tx.size();
    check(std::isfinite(average) && average > 0., "Long HF replay has no transmitted energy");
    // Unit mean complex noise power. Normalize the signal energy per
    // 16 ms look, independently of the number of copies and hold length.
    const float gain = float(std::sqrt(energy / (128. * average)));
    std::mt19937 random(616173);
    std::normal_distribution<float> noise(0.f, .70710678f);
    Receiver receiver(p, key, search);
    unsigned data = 0, quiet = 0, complete = 0;
    std::array<Sample, 4096> samples{};
    for (auto pos = cut; pos < end; pos += samples.size()) {
        auto slice = std::span(samples).first(std::min(end - pos, samples.size()));
        std::ranges::fill(slice, Sample{});
        if (pos < physical_samples)
            detail::sample_bandlimited_clock(tx, 0, pos, scale,
                slice.first(std::min(physical_samples - pos, slice.size())));
        for (std::size_t j = 0; j < slice.size(); ++j) {
            const auto phase = 2. * std::numbers::pi * 7. * (pos + j) / p.iq_rate_hz();
            slice[j] = gain * slice[j] * Sample{float(std::cos(phase)), float(std::sin(phase))} +
                       Sample{noise(random), noise(random)};
        }
        receiver.set_capture_utc(initial + period * std::int64_t(std::llround(pos * scale)));
        for (const auto& r : receiver.push(slice)) {
            if (r.decision == Decision::data) {
                check(data < words.size() && !complete && r.payload == words[data] &&
                      r.ordinal == utc_transmit_word_address(p, initial, data),
                      "Long HF replay lost or reordered ciphertext words");
                check_layout(p, r, words.size(), data);
                check(!r.detector.empty() && r.scope_iq.empty(), "Long HF detector lost its spectrum or used discarded IQ");
                if (!data)
                    check(r.acquired && std::abs(double(r.missing_prefix_samples) - cut) <=
                          p.acquisition_step_samples(),
                          "Long HF replay did not recover the missed transmission opening");
                ++data;
            } else if (r.decision == Decision::quiet && !complete) {
                ++quiet;
            } else if (r.decision == Decision::complete) {
                check(!complete && data == words.size() && quiet + 1 == quiet_slots,
                      "Long HF replay closed before the five-word message and observed quiet");
                ++complete;
            } else {
                throw std::runtime_error("Long HF blind replay did not resolve a word");
            }
        }
    }
    const auto stats = receiver.processing();
    if (compute == Compute::gpu)
        check(stats.gpu.units && !stats.scoring_audit_failures, "Deep HF replay missed GPU scoring");
    check(stats.received == end - cut && !stats.input_gaps && data == words.size() && complete == 1,
          "Long HF replay did not recover the complete page and physical quiet closure");
    std::cout << "deep_hf_interleave looks=" << p.mfsk_looks << " depth=5 copies=" << p.copies
              << " clock_ppm=" << clock_ppm << " look_energy=" << energy
              << " missing_s=" << double(cut) / p.iq_rate_hz()
              << " recovered=" << data << " quiet_slots=" << quiet + complete << " closures=" << complete
              << " gpu_units=" << stats.gpu.units << std::endl;
}
