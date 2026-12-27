#pragma once

// Bounded end-to-end coded-MFSK message fades. This header is included from
// test_matrix_interleave.cpp after its transmit(), check(), and initial helpers.
inline void check_message_fades(bool agreed = false) {
    Profile p{.copies = 3, .address_mode = AddressMode::utc,
                    .waveform = Waveform::mid_15_62, .audio_carrier_hz = 1650.,
                    .rf_shift_hz = 145979350., .absolute_carrier_hz = 145981000.,
                    .coded_mfsk = true, .mfsk_looks = 1};
    const auto key = Crypto::amateur();
    auto initial = utc_data_start_at_or_after(opening, p);
    const auto lengths = agreed ? std::array{8u, 33u, 89u, 358u} : std::array{8u, 9u, 16u, 28u};
    constexpr unsigned quiet_slots = satellite_quiet_slots;
    constexpr std::size_t arrival_offset = 173;
    constexpr std::size_t acquisition_slack = 240;
    unsigned cases = 0;
    std::size_t decoded_total = 0;

    const auto run = [&](std::span<const std::uint16_t> words, unsigned pattern, unsigned seed) {
        const auto tx = transmit(p, key, words, initial);
        check(!tx.empty() && p.iq_rate() == 8000, "Message fade fixture has invalid coded-MFSK geometry");
        double power = 0.;
        for (const auto sample : tx) power += std::norm(sample);
        power /= double(tx.size());
        check(std::isfinite(power) && power > 0., "Message fade fixture has no transmitted energy");

        const auto half = tx.size() / 2;
        const auto blanked = [&](std::size_t i) {
            if (pattern == 0) return i < half;                         // prefix
            if (pattern == 1) return i >= tx.size() / 4 && i < tx.size() / 4 + half; // interior
            if (pattern == 2) return i >= tx.size() - half;           // suffix
            // Four separated outages, each one eighth of the stream.
            const auto span = tx.size() / 8;
            for (unsigned k = 0; k < 4; ++k)
                if (i >= (2 * k + 1) * span && i < (2 * k + 2) * span) return true;
            return false;
        };

        // The start is blind in both modes. The first DATA sample is
        // 173 samples into capture, 227 samples before nominal UTC.
        Search search{.quiet_slots = quiet_slots,
                      .carrier_radius_hz = 0.f, .workers = 2, .compute = Compute::cpu,
                      .keep_detector = false, .spread = false};
        search.acquisition_window_samples = unsigned(acquisition_slack);
        Receiver rx(p, key, search);
        rx.set_capture_utc(initial - 50ms);
        const auto tail = p.receive_tail_slots(words.size(), quiet_slots) * p.block_samples();
        // The final continuation hypothesis needs its full timing aperture,
        // including the trailing tracking/fit samples even at ten looks.
        const auto guard = (search.tracking_radius_steps(p) + 2) * p.acquisition_step_samples() + p.tone_samples();
        std::vector<Sample> capture(arrival_offset + tx.size() + tail + guard);
        std::mt19937 random(seed);
        std::normal_distribution<float> gaussian(0.f, .70710678f);
        const float signal_gain = float(std::sqrt(1. / (16. * power)));
        for (auto& z : capture) z = {gaussian(random), gaussian(random)};
        for (std::size_t i = 0; i < tx.size(); ++i)
            if (!blanked(i)) capture[arrival_offset + i] += tx[i] * signal_gain;

        std::size_t next_word = 0;
        unsigned completions = 0, quiet = 0;
        for (std::size_t pos = 0; pos < capture.size();) {
            const auto part = std::span(capture).subspan(pos, std::min<std::size_t>(8192, capture.size() - pos));
            pos += part.size();
            for (const auto& r : rx.push(part)) {
                if (r.decision == Decision::data) {
                    check(completions == 0 && next_word < words.size() && r.payload == words[next_word],
                          "Blind faded MFSK reception lost or reordered DATA");
                    check_layout(p, r, words.size(), next_word);
                    check(r.ordinal == utc_transmit_word_address(p, initial, next_word),
                          "Blind faded MFSK reception lost its UTC ordinal");
                    ++next_word;
                } else if (r.decision == Decision::quiet && completions == 0) {
                    ++quiet;
                    check(next_word == words.size() && pos >= arrival_offset + tx.size() + quiet * p.block_samples(),
                          "Blind faded reception treated missing DATA as physical quiet");
                } else if (r.decision == Decision::complete) {
                    check(next_word == words.size() && quiet + 1 == quiet_slots &&
                          pos >= arrival_offset + tx.size() + quiet_slots * p.block_samples(),
                          "Blind faded reception completed before all DATA and physical quiet");
                    ++completions;
                } else {
                    check(r.decision != Decision::uncertain,
                          "Blind faded reception emitted an uncertain word instead of recovering the message");
                }
            }
        }
        if (next_word != words.size() || completions != 1)
            std::cerr << "looks=" << p.mfsk_looks << " received=" << next_word << '/' << words.size()
                      << " quiet=" << quiet << " completions=" << completions << '\n';
        check(next_word == words.size() && completions == 1 && !rx.processing().input_gaps,
              "Blind faded message did not complete exactly once");
        if (agreed && words.size() == 8 && pattern == 0) for (auto lost : {half, half + half / 2}) {
            const auto cut = arrival_offset + lost;
            auto cropped = search;
            cropped.keep_detector = cropped.keep_tone_scope = true;
            Receiver late(p, key, cropped);
            const auto missing = late.skip_input(cut);
            check(missing && missing->decision == Decision::uncertain, "Cropped prefix became physical quiet");
            late.set_capture_utc(initial - 50ms + std::chrono::nanoseconds(cut * 125000));
            unsigned good = 0, closed = 0, physical_quiet = 0;
            for (std::size_t i = cut; i < capture.size(); i += 8192) {
                const auto part = std::span(capture).subspan(i, std::min<std::size_t>(8192, capture.size() - i));
                for (const auto& r : late.push(part)) {
                    if (r.decision == Decision::data) {
                        check(good < words.size() && r.payload == words[good], "Late capture emitted wrong DATA");
                        check(r.ordinal == utc_transmit_word_address(p, initial, good) && !closed && !physical_quiet,
                              "Late capture changed the DATA calendar");
                        ++good;
                    } else if (r.decision == Decision::quiet && !closed) {
                        ++physical_quiet;
                    } else if (r.decision == Decision::complete) {
                        check(good == words.size() && !closed && physical_quiet + 1 == quiet_slots &&
                              i + part.size() >= arrival_offset + tx.size() + quiet_slots * p.block_samples(),
                              "Late capture closed a partial message");
                        ++closed;
                    }
                }
            }
            check(good == words.size() && closed == 1 && late.processing().input_gaps == 1,
                  "Agreed layout lost the surviving half of a late capture");
            Receiver noise_late(p, key, cropped);
            noise_late.skip_input(cut);
            noise_late.set_capture_utc(initial - 50ms + std::chrono::nanoseconds(cut * 125000));
            std::vector<Sample> noise_suffix(capture.size() - cut);
            for (auto& z : noise_suffix) z = {gaussian(random), gaussian(random)};
            check(noise_late.push(noise_suffix).empty(),
                  "Cropped noise admitted DATA or counted unobserved quiet");
            std::cout << "cropped samples=" << cut << " looks=" << p.mfsk_looks << " received=" << good << " completions=" << closed << std::endl;
        }
        ++cases;
        decoded_total += words.size();
        std::cout << "message_fade words=" << words.size() << " pattern=" << pattern
                  << " received=" << next_word << " completions=" << completions
                  << " quiet_slots=" << quiet_slots << " signal_energy_per_look=8"
                  << " arrival_offset_samples=" << arrival_offset << std::endl;
    };

    for (const auto n : lengths) {
        if (agreed) p.mfsk_message_words = n;
        check(p.mfsk_group(n, 0).depth == n, "Message was not spread across its full airtime");
        std::vector<std::uint16_t> words(n);
        for (std::size_t i = 0; i < words.size(); ++i)
            words[i] = std::uint16_t((173u + 137u * unsigned(i) + 19u * n) & 1023u);
        for (unsigned pattern = 0; pattern < 4; ++pattern)
            run(words, pattern, 912731u + 31u * n + pattern);
    }

    if (agreed) {
        const std::array<std::uint16_t,8> late{502, 615, 347, 328, 1014, 5, 957, 232};
        p.mfsk_message_words = late.size();
        p.mfsk_looks = 10;
        initial = utc_data_start_at_or_after(opening, p);
        run(late, 0, 918017);
    }
    // A separate noise-only stream must not open a message or report DATA.
    Search noise_search{.quiet_slots = quiet_slots,
                        .carrier_radius_hz = 0.f, .workers = 2, .compute = Compute::cpu,
                        .keep_detector = false, .spread = false};
    noise_search.acquisition_window_samples = unsigned(acquisition_slack);
    Receiver noise_rx(p, key, noise_search);
    noise_rx.set_capture_utc(initial - 50ms);
    std::vector<Sample> noise_only(arrival_offset + p.mfsk_history_span() + 512);
    std::mt19937 noise_random(912999u);
    std::normal_distribution<float> noise(0.f, .70710678f);
    for (auto& z : noise_only) z = {noise(noise_random), noise(noise_random)};
    unsigned false_data = 0, false_complete = 0;
    for (std::size_t pos = 0; pos < noise_only.size(); pos += 8192) {
        const auto part = std::span(noise_only).subspan(pos, std::min<std::size_t>(8192, noise_only.size() - pos));
        for (const auto& r : noise_rx.push(part)) {
            false_data += r.decision == Decision::data;
            false_complete += r.decision == Decision::complete;
        }
    }
    check(false_data == 0 && false_complete == 0,
          "Noise-only blind acquisition produced false DATA or message completion");
    check(cases == (agreed ? 17 : 16) && decoded_total == (agreed ? 1960 : 244), "Message fade matrix omitted a scheduled case");
    std::cout << "agreed=" << agreed << " message_fade passed=" << cases << " decoded=" << decoded_total
              << " false_data=" << false_data << " false_complete=" << false_complete
              << " blind_start_bound_samples=" << acquisition_slack << std::endl;
}

// A translated later lane must not masquerade as the opening, even
// where the same address is in both UTC menus. Compare exact integer
// displacements, independently of channel strength or the decoder.
inline void check_wide_layouts() {
    const Profile p{.copies=1,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=1};
    constexpr auto largest = Profile::mfsk_max_message_words;
    constexpr int center = largest * symbols;
    std::vector<unsigned char> matches(2 * center);
    using Row = std::array<int,symbols>;
    for (unsigned round = 0; round < 16; ++round) {
        std::vector<Row> layouts;
        for (unsigned d = 1; d <= largest; ++d) {
            const bool agreed = d > Profile::mfsk_max_depth;
            const bool probe = d == 33 || d == 89 || d == 358 || d == 512 || d == largest;
            if (agreed && round >= (probe ? 4u : 1u)) continue;
            if (agreed) layouts.clear();
            std::vector<bool> occupied(d * symbols);
            for (unsigned lane = 0; lane < d; ++lane) {
                Row row;
                for (unsigned i = 0; i < symbols; ++i) {
                    const auto slot = p.mfsk_interleaved_tone(lane, round*symbols+i, d) - round*symbols*d;
                    check(slot < occupied.size() && !occupied[slot], "MFSK round has overlapping placements");
                    occupied[slot] = true;
                    row[i] = int(slot);
                }
                // Every interval of k whole stripe durations can touch
                // at most k+1 tones of this lane. Check independently of
                // any particular dropout grid, including fractional starts.
                auto ordered = row;
                std::ranges::sort(ordered);
                for (unsigned i=0; i<symbols; ++i)
                    check(unsigned(ordered[i])/d == i, "Missing lane in a physical stripe");
                for (unsigned k : {8u, 16u, 24u})
                    for (unsigned i=0; i+k+1<symbols; ++i)
                        check(ordered[i+k+1]-ordered[i] > int(k*d),
                              "Contiguous outage can erase too many visits");
                if (d > 7 && (!agreed || probe)) for (const auto& other : layouts) {
                    Row shifts;
                    for (unsigned i=0;i<symbols;++i) {
                        shifts[i] = center + row[i] - other[i];
                        check(++matches.at(shifts[i]) <= (agreed ? 3 : 5), "Wide MFSK lane translation ambiguity");
                    }
                    for (const auto shift : shifts) matches[shift] = 0;
                }
                if (!agreed || !lane) layouts.push_back(row);
            }
        }
    }
}

inline void check_mfsk_scope_bins() {
    Profile p{.copies=3, .address_mode=AddressMode::utc, .waveform=Waveform::mid_15_62,
              .coded_mfsk=true, .mfsk_looks=1, .mfsk_message_words=16};
    Search s{.workers=2, .compute=Compute::cpu, .keep_detector=true};
    detail::MfskBank bank(p, s);
    const auto capacity = bank.input_capacity(p, s);
    std::vector<Sample> iq(2 * capacity);
    std::mt19937 random(511);
    std::normal_distribution<float> gaussian;
    for (auto& z : iq) z = {gaussian(random), gaussian(random)};
    const auto stream = std::span(iq);
    // Exercise unaligned first samples, splits inside tiles and wrap.
    constexpr std::uint64_t start = (1ull << 34) + 313;
    for (std::size_t i = 0; i < iq.size(); i += 397) {
        bank.observe_scope(start + i, stream.subspan(i, std::min<std::size_t>(397, iq.size() - i)));
    }
    for (const auto width : {1u, 255u, 256u, 257u, 12293u}) {
        for (unsigned j = 0; j < 256; ++j) {
            const auto first = capacity + j;
            const auto range = stream.subspan(first, width);
            Receipt::ScopeBin expected;
            for (const auto z : range) {
                expected.i_min = std::min(expected.i_min, z.real());
                expected.i_max = std::max(expected.i_max, z.real());
                expected.q_min = std::min(expected.q_min, z.imag());
                expected.q_max = std::max(expected.q_max, z.imag());
            }
            check(bank.scope_bin(start + first, range) == expected, "MFSK scope changed a physical IQ extremum");
        }
    }
}

inline void check_agreed_span() {
    Profile p{.copies=3,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_62,
              .coded_mfsk=true,.mfsk_looks=1};
    p.mfsk_message_words = Profile::mfsk_max_message_words;
    p.validate();
    Search s{.workers=2,.compute=Compute::cpu,.keep_detector=false,.clock_trial_ppm=100};
    const auto huge = estimate_workspace_bytes(p, s, {.workers=2});
    check(p.mfsk_interleave_depth() == 1024 && p.mfsk_layout_count() == 1 &&
          p.mfsk_clock_grid_fits(100) && p.mfsk_search_count(100) == p.mfsk_slopes(100) &&
          p.mfsk_history_span() == 1024*p.block_samples() && p.receive_tail_slots(1024,5)==1024,
          "Maximum agreed span lost its clock, history or quiet-slot bound");
    check(p.mfsk_tail_trials(0) > 1024 && p.mfsk_tail_trials(0) < 5 * 1024 &&
          s.energy_cutoff_for(p, false) > s.energy_cutoff_for(p, false, true),
          "Tracked tail trials were omitted or scaled quadratically");
    p.copies=40;
    check(!p.mfsk_clock_grid_fits(100), "Clock slope truncation on long MFSK agreement");
    const auto key=Crypto::amateur();
    bool rejected=false;
    try {Receiver invalid(p,key,s);} catch (const datapump::Error&) {rejected=true;}
    check(rejected,"Receiver silently truncated the agreed clock grid");
    p.copies=3;
    p.mfsk_message_words=8;
    check(estimate_workspace_bytes(p,s,{.workers=2}) < huge,"Workspace did not charge the agreed span");
    for (unsigned n : {7u,8u,9u}) {
        std::vector<std::uint16_t> payloads(n,1000);
        if(n==8)payloads[5]=quiet_transmit_slot;
        rejected=false;
        try {detail::TransmissionWordContext bad(p,key,0,{},payloads);}
        catch(const std::invalid_argument&){rejected=true;}
        check(rejected == (n != 9),"Agreed span failed short, extended or interior quiet check");
    }
    // A declared opening is reusable. Only the first group must fit.
    p.copies = 4;
    // Every remainder can itself occur after an earlier tail segment.
    // Verify the transmitter never uses a terminal width before the end.
    for (unsigned span = 2; span <= Profile::mfsk_max_message_words; ++span) {
        p.mfsk_message_words = span;
        for (unsigned left = 1; left <= span; ++left) {
            const auto d = p.mfsk_group(span + left, span).depth;
            check(d && d <= left && p.mfsk_tail_width(d) &&
                  (d == left || (!p.mfsk_terminal_width(d) && left - d != 1)),
                  "Agreed tail used an unsearchable or premature terminal layout");
        }
    }
    for (const auto span : {5u, 18u, 23u, 37u}) {
        p.mfsk_message_words = span;
        for (unsigned n : {span, span + 1, 2 * span - 1, 2 * span, 2 * span + 1}) {
            std::vector<std::uint16_t> data(n);
            for (unsigned i=0; i<n; ++i) data[i] = (17 + 31 * i) % 1024;
            auto tx = transmit(p, key, data);
            receive(p, key, tx, data, 91521 + n, 5);
            if (n == 2 * span) {
                for (unsigned i=0; i<p.tone_count(); ++i) {
                    const auto start = span * p.block_samples() +
                        p.mfsk_interleaved_tone(0, i, span) * p.tone_samples();
                    std::fill_n(tx.begin() + start, p.tone_samples(), Sample{});
                }
                receive(p, key, tx, data, 91561 + n, 5, Trial::erased_lane);
            }
        }
    }
    LinkInputs link{.transmit_dbm=40,.path_loss_db=160,.shift_hz=14074000,
        .baseband_oscillator="crystal",.shift_oscillator="ic-7100",.spread="hf-best"};
    for (unsigned n : {8u,89u,358u}) {
        link.mfsk_message_words=n;
        const auto plan=plan_link(link,Profile{.address_mode=AddressMode::utc});
        check(plan.fits && plan.profile.coded_mfsk && plan.profile.mfsk_message_words==n &&
              plan.profile.mfsk_clock_grid_fits(plan.search.clock_trial_ppm),
              "Link planner lost agreed whole-message MFSK geometry");
    }
}

// Explicit, bounded long-span check. Keep it outside the regular suite.
// This is an onset-limited reception test, not steady blind throughput.
inline void check_message_hours() {
    constexpr unsigned count = 358;
    const Profile p{.copies=40,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_62,
                    .coded_mfsk=true,.mfsk_looks=1,.mfsk_message_words=count};
    const auto duration=p.mean_word_seconds()*count;
    Search s{.quiet_slots=satellite_quiet_slots,.carrier_radius_hz=0,.workers=4,
             .compute=Compute::cpu,.keep_detector=false,.spread=false};
    s.acquisition_window_samples=800;
    s.clock_trial_ppm=100;
    check(p.mfsk_search_count(s.clock_trial_ppm)==125 && duration>7200.,
          "Two-hour fixture lost its dense clock search");
    Simulation sim{.channel=Channel::flat,.block_en0_db=36.,.seed=73128,
                   .carrier_hz=0.,.drift_hz_per_second=0.,.clock_ppm=75.,.arrival_seconds=.04,
                   .delay_ms=0.,.spread_hz=0.,.scheduled_data_utc=opening};
    sim.path_gains={{{duration/4,duration/2},std::nullopt}};
    sim.path_gains_from_data=true;
    std::array<std::uint16_t,count> words{};
    for(unsigned i=0;i<count;++i) words[i]=(137u*i+173u)&1023u;
    unsigned received=0,quiet=0,complete=0;
    // Synthetic roots exercise the larger private DATA limit without
    // changing the 64-byte Public Amateur limit for simulations.
    std::array<std::uint8_t,64> serpent{},aes{};
    serpent.fill(0x5a);
    aes.fill(0xa5);
    const auto key=Crypto::from_independent_roots(serpent,aes);
    const auto stats=simulate(p,key,s,words,sim,[&](SessionUpdate update) {
        for(const auto& r:update.receipts) {
            if(r.decision==Decision::data) {
                check(!quiet && !complete && received<count && r.payload==words[received],
                      "Wrong DATA across two-hour blackout test");
                check_layout(p,r,count,received++);
            } else if(r.decision==Decision::quiet) {
                check(received==count,"Quiet inside long DATA");
                ++quiet;
            } else if(r.decision==Decision::complete) {
                check(received==count && quiet+1==s.quiet_slots,"Long DATA closed early");
                ++complete;
            }
        }
    });
    std::cout<<"duration_s="<<duration<<" blackout_s="<<duration/2<<" DATA="<<received
             <<" completions="<<complete<<" input_gaps="<<stats.input_gaps<<std::endl;
    check(received==count && complete==1 && !stats.input_gaps,"Long Matrix train did not close");
}

// Time a bounded opening, a full repeated span and then a whole span
// of actual noise. The last interval exercises every legal tail width
// and every later-lane guard. Time only the operating receiver pushes.
inline void time_repeated_span(const Profile& p, Search s, unsigned workers) {
    using Clock = std::chrono::steady_clock;
    const auto key = Crypto::amateur();
    const auto start = utc_data_start_at_or_after(opening, p);
    std::vector<std::uint16_t> words(2 * p.mfsk_message_words);
    for (unsigned i = 0; i < words.size(); ++i) words[i] = (17 + 31 * i) % 1024;
    const auto tx = transmit(p, key, words, start);
    const auto span = p.mfsk_history_span();
    check(span * 2 == tx.size(), "Repeated span timing lost a complete group");
    s.quiet_slots = 2;
    s.acquisition_window_samples = 800;
    Receiver rx(p, key, s);
    rx.set_capture_utc(start);
    std::mt19937 rng(471105);
    std::normal_distribution<float> noise(0.f, .70710678f);
    std::array<Sample,4096> input;
    double power = 0.;
    for (const auto z : tx) power += std::norm(z);
    const float scale = float(std::sqrt(tx.size() / (power * 16.)));
    std::array<double,3> elapsed{};
    double debt = 0., peak = 0.;
    unsigned data = 0, quiet = 0, closed = 0;
    const auto end = 3 * span + p.iq_rate();
    for (std::size_t i = 0; i < end; i += input.size()) {
        const auto part = std::span(input).first(std::min(input.size(), end - i));
        for (std::size_t j = 0; j < part.size(); ++j) {
            part[j] = {noise(rng), noise(rng)};
            if (i+j < tx.size()) part[j] += tx[i+j] * scale;
        }
        const auto before = Clock::now();
        const auto results = rx.push(part);
        const auto cost = std::chrono::duration<double>(Clock::now()-before).count();
        const auto phase = std::min(data / p.mfsk_message_words, 2u);
        elapsed[phase] += cost;
        debt = std::max(0., debt + cost - double(part.size()) / p.iq_rate_hz());
        peak = std::max(peak, debt);
        for (const auto& r : results) {
            if (r.decision == Decision::data) {
                check(!closed && !quiet && data < words.size() && r.payload == words[data],
                      "Boundary timing lost or misordered DATA");
                check_layout(p, r, words.size(), data++);
            } else if (r.decision == Decision::quiet) {
                check(data == words.size() && i + part.size() >= 3*span && !closed && !quiet,
                      "Boundary timing accepted quiet before the full continuation check");
                ++quiet;
            } else {
                check(r.decision == Decision::complete && quiet == 1 && !closed,
                      "Boundary timing did not close exactly once");
                ++closed;
            }
        }
    }
    const auto stats = rx.processing();
    check(closed == 1 && stats.received == end && !stats.input_gaps, "Incomplete timed boundary replay");
    std::cout << "workers=" << workers << " span_words=" << p.mfsk_message_words
              << " span_s=" << span/p.iq_rate_hz() << " input_s=" << end/p.iq_rate_hz()
              << " tail_lane_slopes=" << p.mfsk_tail_trials(s.clock_trial_ppm)
              << " data=" << data << " completions=" << closed << " gaps=" << stats.input_gaps
              << " opening_s=" << elapsed[0] << " continuation_s=" << elapsed[1]
              << " closing_s=" << elapsed[2] << " peak_debt_s=" << peak << " end_debt_s=" << debt
              << " cpu_units=" << stats.cpu.units << " gpu_units=" << stats.gpu.units << std::endl;
}

// Paired low-energy probe. Use identical noise and on-air symbols for
// the control and each interruption. Log misses as well as deliveries.
inline void check_message_margin() {
    Profile p{.copies=40,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_62,
              .coded_mfsk=true,.mfsk_looks=1};
    p.mfsk_message_words=8;
    const auto key=Crypto::amateur();
    constexpr std::array<std::uint16_t,8> data{1000,253,47,615,980,250,319,792};
    const auto tx=transmit(p,key,data,opening);
    double power=0;
    for (const auto z:tx) power+=std::norm(z);
    power/=tx.size();
    const auto block=p.block_samples();
    const auto half=tx.size()/2;
    for (const unsigned seed : {471121u,471122u}) {
        std::mt19937 rng(seed);
        std::normal_distribution<float> normal(0.f,.70710678f);
        std::vector<Sample> noise(173+tx.size()+p.receive_tail_slots(data.size(),satellite_quiet_slots)*block+512);
        for (auto& z:noise) z={normal(rng),normal(rng)};
        for (const double energy : {.25,.5,1.,2.}) for (unsigned pattern=0;pattern<4;++pattern) {
            Search s{.quiet_slots=satellite_quiet_slots,.carrier_radius_hz=0,.workers=2,
                     .compute=Compute::cpu,.keep_detector=false,.spread=false,
                     .acquisition_window_samples=240};
            Receiver receiver(p,key,s);
            receiver.set_capture_utc(opening-50ms);
            auto capture=noise;
            const auto gain=float(std::sqrt(energy/(128.*power)));
            const auto gap=pattern ? (pattern-1)*half/2 : tx.size();
            for (std::size_t i=0;i<tx.size();++i)
                if (i<gap || i>=gap+half) capture[i+173]+=tx[i]*gain;
            unsigned correct=0,wrong=0,missed=0,quiet=0,closures=0;
            for (std::size_t i=0;i<capture.size();i+=8192) {
                const auto part=std::span(capture).subspan(i,std::min<std::size_t>(8192,capture.size()-i));
                for (const auto& r:receiver.push(part)) {
                    if (r.decision==Decision::data) {
                        const auto word=correct+wrong+missed;
                        if (word<data.size() && r.payload==data[word] &&
                            r.ordinal==utc_transmit_word_address(p,opening,word)) ++correct;
                        else ++wrong;
                    } else if (r.decision==Decision::uncertain) ++missed;
                    else if (r.decision==Decision::quiet) ++quiet;
                    else if (r.decision==Decision::complete) {
                        check(quiet+1==satellite_quiet_slots && i+part.size()>=173+tx.size()+satellite_quiet_slots*block,
                              "Weak MFSK closed without sufficient quiet");
                        ++closures;
                    }
                }
            }
            const bool ok=correct==data.size() && !wrong && !missed && closures==1;
            std::cout<<"margin seed="<<seed<<" energy="<<energy<<" fade="<<pattern<<" correct="<<correct
                     <<" wrong="<<wrong<<" uncertain="<<missed<<" closures="<<closures<<" delivered="<<ok<<std::endl;
            check(!receiver.processing().input_gaps && (energy<2. || ok), "Strong control failed in margin sweep");
        }
    }
}
