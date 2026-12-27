#pragma once

// Long held tones keep every 16 ms FFT in the rolling sum while storing fewer
// completed sums. Exercise the 4/8/16-look history stride, ring wrap, and the
// unobserved-prefix/reset boundaries with an exact-bin, unit-amplitude tone.
void deep_history_check() {
    constexpr unsigned base_look = 128;
    constexpr double expected_look_power = double(base_look) * base_look;
    for (const unsigned looks : {320u, 640u, 1280u}) {
        Profile p{.copies = 1, .waveform = Waveform::mid_15_62, .coded_mfsk = true,
                  .mfsk_looks = looks, .mfsk_page_search = true};
        p.validate();
        const auto stride = looks / 80;
        check(p.mfsk_history_step() == stride * p.mfsk_projection_step(),
              "Long MFSK history step is not on the projection grid");

        Search search{.keep_detector = false, .spread = false};
        detail::MfskBank bank(p, search);
        const auto rows = detail::MfskBank::history_samples(p) / p.mfsk_history_step() + 1;
        check(bank.batch().history.size() == rows * (bank.batch().capacity + 2) * sizeof(float),
              "Long MFSK history did not reduce stored rows");

        // Constant complex DC is exactly the center grid position. Each
        // 128-sample FFT contributes 128^2 power to that position. Use a
        // reusable chunk to force a genuine wrap without retaining a huge IQ
        // vector or skipping any production projection.
        const std::vector<Sample> center_chunk(64 * 1024, Sample{1.f, 0.f});
        const auto feed_center = [&](std::uint64_t first, std::size_t look_count) {
            const auto sample_count = look_count * base_look;
            std::size_t sent = 0;
            while (sent < sample_count) {
                const auto count = std::min(center_chunk.size(), sample_count - sent);
                const auto aligned = count / base_look * base_look;
                check(aligned != 0, "Long MFSK history chunk lost projection alignment");
                bank.update(first + sent, std::span(center_chunk).first(aligned), std::stop_token{});
                sent += aligned;
            }
        };

        // The FFT count is stride-aligned so the final row is a complete sum
        // of all raw 16 ms looks, including after more than one ring turn.
        const auto raw_looks = stride * (rows + 2) + looks;
        feed_center(0, raw_looks);
        auto batch = bank.batch();
        check(batch.next_row == raw_looks / stride,
              "Long MFSK history skipped or duplicated a published row");
        const auto row_stride = batch.capacity + 2;
        const auto latest = std::size_t((batch.next_row - 1) % rows);
        const auto power = [&](std::size_t row, unsigned bin) {
            float value;
            std::memcpy(&value, batch.history.data() + (row * row_stride + bin) * sizeof(float), sizeof(float));
            return double(value);
        };
        const auto center = power(latest, batch.positions / 2);
        check(std::abs(double(center) - looks * expected_look_power) < .01 * looks * expected_look_power,
              "Long MFSK sum dropped raw looks or mapped the wrapped row incorrectly");

        // Begin with two unavailable looks. The first published rows are
        // incomplete and neutral, while the full tone sum becomes available
        // exactly after the final look of the aperture arrives.
        detail::MfskBank prefixed(p, search);
        constexpr std::uint64_t missing = 2 * base_look;
        prefixed.omit_prefix(missing, 0);
        const std::vector<Sample> prefix_signal((looks + stride - 2) * base_look, Sample{1.f, 0.f});
        prefixed.update(missing, prefix_signal, std::stop_token{});
        batch = prefixed.batch();
        const auto prefix_row = std::size_t((batch.next_row - 1) % rows);
        check(batch.next_row == looks / stride + 1 &&
              power(prefix_row - 1, batch.positions / 2) == 0. &&
              std::abs(power(prefix_row, batch.positions / 2) -
                       looks * expected_look_power) < .01 * looks * expected_look_power,
              "Long MFSK omitted-prefix warmup did not retain the complete aperture");

        // A discontinuity starts a fresh ring and clock origin. Move the
        // constant tone to the next exact grid position to catch stale rows.
        bank.reset(1'000'000);
        std::vector<Sample> shifted(looks * base_look);
        constexpr double tau = 2. * std::numbers::pi;
        for (std::size_t n = 0; n < shifted.size(); ++n)
            shifted[n] = std::polar(1.f, float(tau * 62.5 * double(n) / 8000.));
        bank.update(1'000'000, shifted, std::stop_token{});
        batch = bank.batch();
        const auto reset_row = std::size_t((batch.next_row - 1) % rows);
        check(batch.next_row == looks / stride &&
              std::abs(power(reset_row, batch.positions / 2 + 1) - looks * expected_look_power) <
                  .01 * looks * expected_look_power &&
              std::abs(power(reset_row, batch.positions / 2)) < .01 * looks * expected_look_power,
              "Long MFSK reset retained stale sums or lost the replacement tone");
    }
    std::cout << "Long MFSK decimated history · complete sums, wrap, prefix and reset\n";
}

// Exercise the multi-day address space without generating weeks of samples.
// Only the last physical tone reaches the bank. Check the actual row table
// handed to the GPU and the CPU's index math against the exact bin boundary.
void deep_offset_check() {
    if constexpr (sizeof(std::size_t) < 8) {
        Profile limited{.copies = 128, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                        .coded_mfsk = true, .mfsk_looks = 320, .mfsk_page_search = true};
        bool rejected = false;
        try { limited.validate(); } catch (const std::invalid_argument&) { rejected = true; }
        check(rejected && !limited.audio_samples_fit(limited.mfsk_history_span()),
              "32-bit HF page overflowed the live PCM cursor");
        limited.copies = 100;
        limited.validate();
        check(limited.audio_samples_fit(limited.mfsk_history_span()), "A representable HF page failed admission");
        return;
    }
    const Profile p{.copies = 224, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                    .coded_mfsk = true, .mfsk_looks = Profile::mfsk_lengths.back(), .mfsk_page_search = true};
    p.validate();
    const auto span = p.mfsk_history_span();
    const auto step = p.mfsk_history_step();
    for (const double ppm : {-100., 100.}) {
        const auto nominal = span / 4;
        const auto first = 3 * nominal;
        const auto actual = detail::mfsk_prefix_start(nominal, first, 0, ppm, step);
        check(std::abs((first - actual) * (1. + ppm * 1.e-6) - (first - nominal)) <= .501 * step &&
              actual % step == nominal % step && detail::mfsk_prefix_start(0, first, 0, -100., step) == 0,
              "Missing HF opening was dated at nominal speed or fell outside the spectral ring");
    }
    const auto start = utc_data_start_at_or_after(opening, p);
    check(p.max_word_samples() > UINT32_MAX && p.mfsk_clock_grid_fits(100.) &&
          p.utc_candidate_limit() == max_mfsk_utc_candidates,
          "Multi-day HF profile did not reach the wide placement or extended UTC menu");
    const auto tick = std::chrono::nanoseconds(p.iq_sample_period_ns() * p.acquisition_step_samples());
    const auto starts = p.tone_samples() / p.acquisition_step_samples();
    const auto first = start + utc_search_radius;
    const auto range = utc_candidate_word_points(first, first + (starts + 1) * tick,
                                                  p.utc_key_slot(), p.utc_candidate_limit());
    check(range.count == max_mfsk_utc_candidates, "Multi-day HF onset group lost UTC hypotheses");
    std::uint16_t mask = 0;
    auto code = make_mfsk_code(p, Crypto::amateur(), utc_transmit_word_address(p, start, 0), mask);
    check(code.tones.back().offset == p.block_samples() - p.tone_samples(),
          "Multi-day HF placement wrapped inside a single DATA word");
    for (std::size_t i = 0; i < code.tones.size(); ++i)
        code.tones[i].offset = p.mfsk_interleaved_tone(4, i, 5) * p.tone_samples();
    const Search search{.keep_detector = false, .spread = false};
    check(detail::MfskBank::workspace(p, search) < (1ULL << 30), "Long HF quote retained raw sample history");
    detail::MfskBank bank(p, search);
    const auto cut = span - p.tone_samples();
    bank.omit_prefix(cut);
    const std::vector<Sample> chunk(p.tone_samples(), Sample{1.f, 0.f});
    bank.update(cut, chunk, {});
    std::vector<std::uint32_t> rows(p.tone_count());
    bank.indices(code, 0, 0.f, rows);
    for (std::size_t i = 0; i < rows.size(); ++i)
        check(rows[i] == (p.mfsk_interleaved_tone(4, i, 5) + 1) * (p.tone_samples() / step) - 1,
              "Multi-day GPU row table truncated a physical placement");
}

// A half-tone lead previously split the two strongest arrivals across
// UTC menus. Committing the earlier candidate shifted timing by 8.192 s.
void deep_onset_check() {
    const Profile p{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                    .coded_mfsk = true, .mfsk_looks = 5120, .mfsk_blind_limit = 5, .mfsk_page_search = true};
    const auto key = Crypto::amateur();
    const auto initial = utc_data_start_at_or_after(opening, p);
    const auto ordinal = utc_transmit_word_address(p, initial, 0);
    const auto offset = 5 * p.acquisition_step_samples();
    check(p.utc_candidate_limit() == 50 && 2 * offset == p.tone_samples(), "Expected a whole-tone UTC menu");
    Search search{.quiet_slots = 2, .carrier_radius_hz = 0.f, .workers = 2, .compute = Compute::cpu,
                  .keep_detector = true, .spread = false, .clock_trial_ppm = 0.};
    std::vector<Sample> iq(p.block_samples() + 4 * p.tone_samples());
    modulate_into(p, make_schedule(p, key, ordinal), 713, std::span(iq).subspan(offset, p.block_samples()), 1.f);
    const auto acquire = [&](std::size_t crop) {
        Receiver receiver(p, key, search);
        const auto period = std::chrono::nanoseconds(p.iq_sample_period_ns());
        receiver.set_capture_utc(initial + (std::int64_t(crop) - std::int64_t(offset)) * period);
        for (std::size_t i = crop; i < iq.size(); i += 8192) {
            const auto receipts = receiver.push(std::span(iq).subspan(i, std::min<std::size_t>(8192, iq.size() - i)));
            if (receipts.empty()) continue;
            const auto& r = receipts.front();
            check(r.payload == 713 && r.ordinal == ordinal &&
                  (crop ? r.missing_prefix_samples == crop - offset : r.first_sample == offset),
                  "A partial-overlap crossing beat the true long HF onset");
            return;
        }
        throw std::runtime_error("Long HF onset did not acquire");
    };
    acquire(0);
    acquire(9 * p.tone_samples()); // Start listening 8½ tones into DATA.
}
