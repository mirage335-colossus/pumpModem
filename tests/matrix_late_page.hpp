#pragma once

// Check exposure for every contiguous blackout, independently of the
// decoder. For each word the cumulative deviation from a fifth of
// elapsed time is linear inside a tone. Its extrema occur at boundaries.
// Subtracting two such prefixes bounds any interval, even off the grid.
void check_page_exposure(const Profile& p) {
    const auto n = p.tone_count();
    std::vector<unsigned char> owner(5 * n, 5);
    for (unsigned lane = 0; lane < 5; ++lane)
        for (std::size_t t = 0; t < n; ++t) {
            const auto pos = p.mfsk_interleaved_tone(lane, t, 5);
            check(pos < owner.size() && owner[pos] == 5, "Overlapping page placements");
            owner[pos] = static_cast<unsigned char>(lane);
        }
    for (unsigned lane = 0; lane < 5; ++lane) {
        int deviation = 0, half = 0;
        for (std::size_t i = 0; i < owner.size(); ++i) {
            deviation += owner[i] == lane ? 4 : -1;
            check(std::abs(deviation) <= 4, "Page exposure differs by over 4/5 tone at a prefix");
            half += owner[i] == lane;
            if (i >= owner.size() / 2) half -= owner[i - owner.size() / 2] == lane;
            if (i + 1 >= owner.size() / 2)
                check(std::abs(half - int(n / 2)) <= 1, "Half-page outage cost over one extra tone");
        }
    }
}

// The sole prior is the date of the first retained sample. No skip_input,
// local start window, guessed word count in Auto or synthetic prefix.
void late_page_checks(bool sweep = false, Compute compute = Compute::cpu, bool guarded = false) {
    constexpr std::array<std::uint16_t, 5> words{713, 82, 1001, 419, 267};
    constexpr auto quiet_slots = satellite_quiet_slots;
    const auto key = Crypto::amateur();
    enum Loss { intact, early, middle, late, join, shallow, deep, reset, noise_only };

    for (bool agreed : {false, true}) {
        Profile p{.copies = 3, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                  .audio_carrier_hz = 1650., .rf_shift_hz = 145979350., .absolute_carrier_hz = 145981000.,
                  .coded_mfsk = true, .mfsk_looks = 1};
        if (guarded) p.copies = 8;
        if (agreed) p.mfsk_message_words = words.size();
        else p.mfsk_blind_limit = 7;
        check_page_exposure(p);
        const auto initial = utc_data_start_at_or_after(opening, p);
        const auto tx = transmit(p, key, words, initial);
        double power = 0.;
        for (const auto z : tx) power += std::norm(z);
        power /= double(tx.size());
        check(std::isfinite(power) && power > 0., "No page energy");
        Search search{.quiet_slots = quiet_slots, .carrier_radius_hz = 0.f,
                      .workers = 4, .compute = compute,
                      .keep_detector = !sweep, .spread = false, .keep_tone_scope = !sweep};
        if (guarded) {
            guarded_search(p, search);
            search.clock_trial_ppm = 100;
        }
        const auto tail = p.receive_tail_slots(words.size(), quiet_slots) * p.block_samples();
        const auto guard = (search.tracking_radius_steps(p) + 3) * p.acquisition_step_samples() + p.tone_samples();
        const auto quiet_end = tx.size() + quiet_slots * p.block_samples();
        const auto half = tx.size() / 2;
        const auto trial = [&](unsigned seed, double energy, Loss loss) {
            const auto cut = loss == join ? half : loss == shallow ? half / 8 + 13 :
                             loss == deep ? 3 * half / 2 - 7 : loss == reset ? half + 11 : 0;
            const auto gap = loss == early ? 0 : loss == middle ? half / 2 : loss == late ? half : tx.size();
            const auto period = std::chrono::nanoseconds(p.iq_sample_period_ns());
            std::mt19937 random(seed);
            std::normal_distribution<float> normal(0.f, .70710678f);
            // Identical noise at each physical instant and fixed on-state
            // energy per look. A cut is a true suffix of this waveform.
            std::vector<Sample> iq(tx.size() + tail + guard);
            for (auto& z : iq) z = {normal(random), normal(random)};
            const float gain = float(std::sqrt(energy / (p.tone_samples() * power)));
            const double offset = guarded ? (agreed ? -232. : 232.) : 0.;
            if (loss != noise_only)
                for (std::size_t i = 0; i < tx.size(); ++i)
                    if (i < gap || i >= gap + half)
                        iq[i] += tx[i] * gain * Sample(std::polar(1., 2. * std::numbers::pi * offset * i / p.iq_rate_hz()));

            Receiver rx(p, key, search);
            std::size_t prior = 0;
            if (loss == reset) {
                prior = 4093;
                rx.set_capture_utc(initial - 2s);
                check(rx.push(std::span(iq).last(prior)).empty(), "Acquired noise before discontinuity");
                rx.discontinuity();
            }
            const auto stamp = initial + period * std::int64_t(cut) + (guarded ? (agreed ? -5750ms : 5750ms) : 0ms);
            rx.set_capture_utc(stamp);
            unsigned data = 0, uncertain = 0, quiet = 0, completions = 0;
            constexpr std::array<std::size_t, 7> chunks{137, 1021, 4093, 8192, 511, 3071, 6553};
            for (std::size_t pos = cut, chunk = 0; pos < iq.size(); ++chunk) {
                const auto part = std::span(iq).subspan(pos, std::min(chunks[chunk % chunks.size()], iq.size() - pos));
                if (chunk % 4 == 3) rx.set_capture_utc(stamp + period * (pos - cut));
                pos += part.size();
                for (const auto& r : rx.push(part)) {
                    check(r.scored_through <= prior + pos - cut && r.first_sample <= r.scored_through &&
                          r.word_end_sample <= r.scored_through, "Late page leaked virtual samples");
                    if (r.decision == Decision::data) {
                        const auto i = data + uncertain;
                        check(!completions && i < words.size() && r.payload == words[i] &&
                              r.ordinal == utc_transmit_word_address(p, initial, i),
                              "Late page emitted wrong or reordered DATA");
                        check_layout(p, r, words.size(), i);
                        if (!i && cut) {
                            check(r.acquired && r.score_first_sample == prior &&
                                  std::abs(double(r.missing_prefix_samples) - cut) <= p.acquisition_step_samples(),
                                  "Missing opening not dated to the first retained sample");
                            if (guarded)
                                check(std::abs(r.carrier_hz - offset) <= p.mfsk_frequency_bin_hz(),
                                      "Surviving tones did not recover the satellite offset");
                            for (const auto& tone : r.scope_tones)
                                check(tone.first_sample >= prior && tone.end_sample <= r.scored_through,
                                      "Missing samples reached tone diagnostics");
                        }
                        ++data;
                    } else if (r.decision == Decision::uncertain) {
                        ++uncertain;
                    } else if (r.decision == Decision::quiet && !completions) {
                        ++quiet;
                    } else if (r.decision == Decision::complete) {
                        check(!completions && quiet + 1 == quiet_slots && pos >= quiet_end,
                              "Late page closed before observed quiet");
                        ++completions;
                    }
                }
            }
            const auto stats = rx.processing();
            check(stats.received == prior + iq.size() - cut && stats.scored_through <= stats.received &&
                  stats.input_gaps == (loss == reset), "Wrong physical coverage after late acquisition");
            if (compute == Compute::gpu)
                check(stats.gpu.units && !stats.scoring_audit_failures, "Late page missed device scoring");
            const bool ok = data == words.size() && !uncertain && completions == 1;
            std::cout << "late_page agreed=" << agreed << " seed=" << seed << " energy=" << energy
                      << " loss=" << loss << " data=" << data << " uncertain=" << uncertain
                      << " completions=" << completions << " delivered=" << ok << std::endl;
            if (loss == noise_only)
                check(!data && !uncertain && !quiet && !completions, "Noise-only page produced a decision");
            else if (!sweep || energy >= 8.)
                check(ok, "Five-word page did not survive late acquisition or an outage");
        };
        if (guarded) {
            trial(20907, 32., join);
        } else if (sweep) {
            // Resolve the transition in 0.75 dB steps, keeping the same
            // four layout/seed combinations and the 8-unit control.
            for (unsigned seed : {20903u, 20904u})
                for (int quarter : {0, 1, 2, 3, 4, 5, 6, 7, 8, 12})
                    for (auto loss : {intact, early, middle, late, join})
                        trial(seed, std::exp2(quarter / 4.), loss);
        } else if (compute == Compute::gpu) {
            trial(20905, 8., join);
            trial(20906, 8., reset);
        } else {
            for (auto loss : {early, middle, late, join, shallow, deep, reset, noise_only}) trial(20903, 8., loss);
        }
    }
}

// One Console quiet slot is enough. The shorter next page can have
// finished before all longer continuation layouts have been ruled out.
void late_reopening_check() {
    Profile p{.copies = 6, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
              .coded_mfsk = true, .mfsk_looks = 1, .mfsk_blind_limit = 7};
    const auto key = Crypto::amateur();
    const auto initial = utc_data_start_at_or_after(opening, p);
    const auto period = std::chrono::nanoseconds(p.iq_sample_period_ns());
    const std::array<std::uint16_t, 5> page{71, 82, 91, 38, 3};
    const std::array<std::uint16_t, 1> other{755};
    auto iq = transmit(p, key, page, initial);
    const auto cut = iq.size() / 2 + 3;
    const auto later = utc_data_start_at_or_after(initial + period * (iq.size() + p.block_samples()), p);
    const auto fresh = transmit(p, key, other, later);
    const auto offset = std::size_t((later - initial) / period);
    check(offset + fresh.size() < iq.size() + p.mfsk_history_span(),
          "Fresh message must fall inside the old continuation search");
    iq.resize(iq.size() + p.mfsk_history_span() + p.iq_rate());
    std::ranges::copy(fresh, iq.begin() + offset);
    std::mt19937 seed(8677);
    std::normal_distribution<float> noise(0, .03f);
    for (auto& z : iq) z += Sample{noise(seed), noise(seed)};
    Search search{.quiet_slots = 1, .carrier_radius_hz = 0, .workers = 4,
                  .compute = Compute::cpu, .keep_detector = true, .spread = false};
    Receiver rx(p, key, search);
    unsigned data = 0, closed = 0;
    for (auto pos = cut; pos < iq.size(); pos += 3072) {
        rx.set_capture_utc(initial + period * pos);
        for (auto& r : rx.push(std::span(iq).subspan(pos, std::min<std::size_t>(3072, iq.size() - pos)))) {
            if (r.decision == Decision::complete) {
                check((closed == 0 && data == 5) || (closed == 1 && data == 6), "Wrong closure order");
                ++closed;
            } else {
                check(r.decision == Decision::data && data < 6 &&
                      ((!closed && data < 5 && r.payload == page[data]) ||
                       (closed == 1 && data == 5 && r.payload == other[0] && r.acquired &&
                        r.ordinal == utc_transmit_word_address(p, later, 0))),
                      "A provisional search displaced or lost a fresh opening");
                ++data;
            }
        }
    }
    check(closed == 2 && data == 6 && !rx.processing().input_gaps, "Lost the immediate next message");
}

// The old round/history ceilings split this 50-bit page at 203 dB,
// then fell back to unstriped words. Include the awkward 205 dB case
// where the complete quote costs a little more than 10% extra airtime.
void late_page_plans() {
    LinkInputs in{.transmit_dbm = 40., .shift_hz = 14074000.,
                  .baseband_oscillator = "crystal", .shift_oscillator = "ic-7100", .spread = "hf-best"};
    Profile p{.address_mode = AddressMode::utc};
    for (unsigned loss = 202; loss <= 210; ++loss) {
        in.path_loss_db = loss;
        const auto plan = plan_link(in, p);
        const auto& page = plan.profile;
        const auto ppm = plan.search.clock_trial_ppm;
        check(plan.fits && plan.margin_db >= in.reserve_db && plan.estimated_receiver_work <= 1. &&
              !page.mfsk_message_words && page.mfsk_layout_count() == 5 &&
              page.mfsk_group(5, 0).depth == 5 && page.mfsk_group(1, 0).depth == 1 &&
              page.mfsk_group(6, 0).depth == 3 && page.mfsk_clock_grid_fits(ppm),
              "Auto missed an affordable blind page or forced a five-word message");
        check_page_exposure(page);
        check(page.mfsk_page_search == (loss > 202), "Unexpected extended page search");
        unsigned slopes = 0;
        for (unsigned d = 1; d <= 5; ++d) slopes += page.mfsk_slopes_for(ppm, d);
        check(page.mfsk_search_count(ppm) == slopes, "Missing a blind width or clock trial");
        if (loss == 210) {
            const auto allowance = Profile::mfsk_single_clock_trials;
            check(page.mfsk_slopes(ppm, false) > allowance && plan.search.energy_cutoff_for(page, true) >=
                  detail::carrier_trajectory_cutoff(compact_acquisition_energy_cutoff, (slopes - 1) / allowance),
                  "Extended clock trials diluted the blind acquisition cutoff");
        }
        p = page; // Replanning a live profile must reset the extended search.
    }
    // Formerly the last ten viable survey cases lost five-word coverage
    // when the long clock aperture exceeded the 129-slope grid. Full span
    // search must retain the whole declared oscillator interval at 100 ppm.
    for (auto [spread, loss] : {std::tuple{"hf-moderate", 210.},
                                std::tuple{"hf-moderate", 211.},
                                std::tuple{"hf-moderate", 212.},
                                std::tuple{"hf-worst", 210.},
                                std::tuple{"hf-worst", 211.},
                                std::tuple{"hf-worst", 212.},
                                std::tuple{"hf-best", 211.},
                                std::tuple{"hf-best", 212.},
                                std::tuple{"hf-midlatitude-moderate", 211.},
                                std::tuple{"hf-midlatitude-moderate", 212.}}) {
        in.spread = spread;
        in.path_loss_db = loss;
        const auto full = plan_link(in, p);
        const auto& page = full.profile;
        if constexpr (sizeof(std::size_t) < 8) {
            // The 111-copy 320-look page at this endpoint exceeds
            // 2^32 audio frames. Never truncate it or hide a fallback.
            if (loss == 212. && in.spread == "hf-worst" && page.mfsk_interleave_depth() < 5) {
                check(full.fits && page.mfsk_interleave_depth() == 4 &&
                      page.audio_samples_fit(page.mfsk_history_span()) && !full.preferred_rate_note.empty(),
                      "32-bit playback limit silently lost HF protection");
                continue;
            }
        }
        check(full.fits && page.coded_mfsk && page.mfsk_page_search && !page.mfsk_message_words &&
              page.mfsk_interleave_depth() == 5 && page.mfsk_layout_count() == 5 &&
              full.margin_db >= in.reserve_db && full.estimated_receiver_work <= 1. &&
              page.max_word_samples() <= page.mfsk_span_limit() / 5 &&
              page.mfsk_clock_grid_fits(100.) && page.mfsk_slopes_for(100., 5) > 1,
              "Auto failed to keep all five blind HF lanes inside the declared 100 ppm clock range");
        check_page_exposure(page);
        unsigned trials = 0;
        for (unsigned d = 1; d <= 5; ++d) {
            trials += page.mfsk_slopes_for(100., d);
            check(page.mfsk_tail_width(d), "Full HF page omitted a partial interleave width");
        }
        check(page.mfsk_search_count(100.) == trials,
              "Full HF page dropped a width or declared clock hypothesis");
        const auto slopes = page.mfsk_slopes_for(100., 5);
        const auto residual = slopes > 1 ? 100. / (slopes - 1.) : 100.;
        const auto half_span_slip = .5 * page.max_word_samples() * 5 * residual /
                                    (1.e6 - 100.);
        check(half_span_slip <= .025 * page.tone_samples(),
              "Full HF page clock spacing leaves excessive per-tone residual slip");

        // One through five words share one bounded group. Longer trains keep
        // every balanced group between two and five words, including tails.
        for (std::size_t count = 1; count <= 12; ++count) {
            std::size_t first = 0;
            while (first < count) {
                const auto group = page.mfsk_group(count, first);
                check(group.first == first && group.depth >= (count <= 5 ? count : 2) &&
                      group.depth <= 5 && first + group.depth <= count,
                      "Full HF interleaving produced an uncovered or underfilled balanced group");
                for (std::size_t word = first; word < first + group.depth; ++word)
                    check(page.mfsk_group(count, word) == group,
                          "Full HF interleaving split words within a balanced group");
                first += group.depth;
            }
        }
    }
    in.spread = "hf-best";
    in.path_loss_db = 210.;
    in.mfsk_min_depth = 5;
    const auto required = plan_link(in, p);
    check(required.fits && required.profile.mfsk_page_search && !required.profile.mfsk_message_words,
          "A declared five-word minimum missed an extended blind layout");
    in.mfsk_min_depth = 1;
    in.mfsk_message_words = 5;
    const auto fixed = plan_link(in, p);
    check(fixed.fits && fixed.profile.mfsk_message_words == 5 && !fixed.profile.mfsk_page_search,
          "Agreed span must remain independent of Auto");
    // A quote only, no allocation. The ring alone must exceed 4 GiB
    // even on a 32-bit host if all six windows are requested.
    Profile wide{.copies = 256, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                 .coded_mfsk = true, .mfsk_looks = 160, .mfsk_page_search = true};
    Search s{.spread_bins = Profile::mfsk_max_side_bins};
    check(wide.mfsk_clock_grid_fits(100.) && !wide.mfsk_clock_grid_fits(200.) && s.mfsk_windows() == 6 &&
          detail::MfskBank::workspace(wide, s) > (std::uint64_t{1} << 32),
          "A deep page truncated its clock search or overflowed its spectral ring quote");
}

// A complete planned HF receiver, including the clock search and all
// alternative widths. Keep the physical noise gain fixed when cropping.
void late_link_check(bool train = false, bool extended = false, double loss_db = 0.,
                     std::string_view spread = "hf-best") {
    const LinkInputs in{.transmit_dbm = 40., .path_loss_db = loss_db ? loss_db : extended ? 203. : 202.,
                        .shift_hz = 14074000., .baseband_oscillator = "crystal",
                        .shift_oscillator = "ic-7100", .spread = spread};
    const auto plan = plan_link(in, Profile{.address_mode = AddressMode::utc});
    const auto p = plan.profile;
    check(plan.fits && p.mfsk_interleave_depth() >= 5 && !p.mfsk_message_words &&
          plan.margin_db >= in.reserve_db && plan.estimated_receiver_work <= 1.,
          "Auto did not price five accessible lanes");
    if (!loss_db)
        check(p.copies >= 25 && p.mfsk_looks == (extended ? 20u : 10u), "Expected long HF link");
    check(p.mfsk_page_search == extended &&
          (!extended || p.mfsk_slopes(plan.search.clock_trial_ppm) >= (loss_db ? 13u : 7u)),
          "Long-link replay missed its planned clock search");
    auto search = plan.search;
    check(!search.configured_start && !search.acquisition_window_samples, "Long link needs a blind search");
    search.compute = Compute::cpu;
    search.keep_detector = search.keep_tone_scope = true;
    const auto key = Crypto::amateur();
    constexpr std::array<std::uint16_t, 15> pages{1000, 0, 1, 1023, 37, 3, 194, 950, 851, 12, 277, 39, 841, 441, 5};
    const auto words = std::span(pages).first(train ? 15 : 5);
    const auto initial = utc_data_start_at_or_after(opening, p);
    const auto tx = transmit(p, key, words, initial);
    const auto period = std::chrono::nanoseconds(p.iq_sample_period_ns());
    constexpr double clock_ppm = 73.;
    const auto scale = 1. + clock_ppm * 1.e-6;
    const auto size = std::size_t(std::ceil(tx.size() / scale));
    const auto cut = std::size_t(std::ceil(5 * p.block_samples() / scale)) / 2 + 17;
    const auto tail = p.receive_tail_slots(words.size(), search.quiet_slots) * p.block_samples();
    // Match the blind simulator's timing and clock lookahead. A fixed
    // extra second cuts off the 40-look 205 dB quiet aperture. Record
    // continuing channel noise throughout, with no synthetic EOF decision.
    const auto fit = p.tone_samples() + search.tracking_radius_steps(p) * p.acquisition_step_samples();
    const auto slip = clock_ppm + std::max(search.clock_trial_ppm, search.clock_tolerance_ppm);
    const auto guard = 2 * fit + 2 * detail::fractional_support_samples + std::size_t(std::ceil(
        std::max(4u, p.mfsk_interleave_depth() + 1u) * p.max_word_samples() * slip * 1.001e-6));
    const auto end = size + tail + std::max<std::size_t>(guard, p.iq_rate());
    std::mt19937 random(616173);
    std::normal_distribution<float> noise(0.f, .70710678f);
    double total_power = 0.;
    for (auto z : tx) total_power += std::norm(z);
    const auto gain = float(std::sqrt(words.size() * std::pow(10., plan.block_en0_db / 10.) / total_power));
    Receiver receiver(p, key, search);
    std::cout << "late_hf " << spread << " loss=" << in.path_loss_db << " depth=" << p.mfsk_interleave_depth()
              << " word_s=" << plan.word_seconds << " work=" << plan.estimated_receiver_work
              << " margin_dB=" << plan.margin_db << " missing_s=" << double(cut) / p.iq_rate_hz()
              << " clock_slopes=" << p.mfsk_slopes(search.clock_trial_ppm) << std::endl;
    unsigned data = 0, quiet = 0, complete = 0;
    double processing = 0., debt = 0., peak = 0., last_group = 0.;
    std::uint64_t last_units = 0;
    std::array<Sample, 4096> samples{};
    for (auto pos = cut; pos < end; pos += samples.size()) {
        auto slice = std::span(samples).first(std::min(end - pos, samples.size()));
        std::ranges::fill(slice, Sample{});
        if (pos < size)
            detail::sample_bandlimited_clock(tx, 0, pos, scale, slice.first(std::min(size - pos, slice.size())));
        for (std::size_t j = 0; j < slice.size(); ++j) {
            const auto phase = 2. * std::numbers::pi * 7. * (pos + j) / p.iq_rate_hz();
            slice[j] = gain * slice[j] * Sample{float(std::cos(phase)), float(std::sin(phase))} +
                       Sample{noise(random), noise(random)};
        }
        const auto began = std::chrono::steady_clock::now();
        receiver.set_capture_utc(initial + period * std::int64_t(std::llround(pos * scale)));
        const auto result = receiver.push(slice);
        const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        processing += elapsed;
        debt = std::max(0., debt + elapsed - slice.size() / p.iq_rate_hz());
        peak = std::max(peak, debt);
        for (const auto& r : result) {
            if (r.decision == Decision::data) {
                check(data < words.size() && !complete && r.payload == words[data] &&
                      r.ordinal == utc_transmit_word_address(p, initial, data), "Wrong long-page DATA");
                check_layout(p, r, words.size(), data++);
                if (train && data % 5 == 0) {
                    const auto units = receiver.processing().cpu.units;
                    std::cout << "late_train group=" << data / 5 << " work_s=" << processing - last_group
                              << " cpu_units=" << units - last_units << " debt_s=" << debt << std::endl;
                    last_group = processing;
                    last_units = units;
                }
            } else if (r.decision == Decision::quiet) ++quiet;
            else if (r.decision == Decision::complete) {
                check(quiet + 1 == search.quiet_slots && data == words.size() &&
                      pos + slice.size() >= size + search.quiet_slots * p.block_samples() / scale,
                      "Premature long-page closure");
                ++complete;
            } else throw std::runtime_error("Long-page lane did not clear its threshold");
        }
    }
    const auto stats = receiver.processing();
    std::cout << "late_hf data=" << data << " closures=" << complete << " threads=" << stats.workers
              << " received_s=" << stats.received / p.iq_rate_hz() << " receiver_s=" << processing
              << " peak_debt_s=" << peak << " final_debt_s=" << debt << std::endl;
    check(stats.received == end - cut && !stats.input_gaps && complete == 1 && data == words.size(),
          "Planned HF late join failed");
}
