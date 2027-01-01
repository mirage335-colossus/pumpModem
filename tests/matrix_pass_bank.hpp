#pragma once

#include "datapump/crypto.hpp"
#include "datapump/execution_resources.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/matrix/workspace.hpp"
#include "../src/matrix/tone_observation.hpp"
#include "../src/matrix/fm_relay.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <random>
#include <span>
#include <vector>

namespace {
void check_shared_capture() {
    using namespace datapump::matrix;
    using namespace std::chrono_literals;
    const Profile p{.copies=1,.address_mode=AddressMode::utc,
                    .waveform=Waveform::mid_15_62,.audio_carrier_hz=1850.,
                    .rf_shift_hz=14'074'000.,.absolute_carrier_hz=14'075'850.,
                    .coded_mfsk=true,.mfsk_looks=1};
    Search s{.quiet_slots=satellite_quiet_slots,.carrier_radius_hz=0,.workers=2,
             .compute=Compute::cpu,.keep_detector=false,.spread=false,.acquisition_window_samples=800};
    auto slower=p;
    slower.mfsk_looks=20;
    auto key=datapump::Crypto::amateur();
    std::vector<Sample> iq(16000,Sample{1.f,0.f});
    for(bool primary_floor:{false,true}) {
        auto floor=s;
        floor.satellite_carrier_tracking=true;
        floor.spread=true;
        floor.spread_bins=14;
        floor.mfsk_offset_windows=true;
        floor.carrier_slew_hz_per_second=.5f;
        floor.carrier_radius_hz=floor.spread_bins*slower.mfsk_frequency_bin_hz();
        floor.wide_offset_guard_hz=50.f;
        const ReceiveAlternative short_plan{p,s}, long_plan{slower,floor};
        const auto& first=primary_floor?long_plan:short_plan;
        const std::array options{primary_floor?short_plan:long_plan};
        ReceiveBank bank(first.profile,key,first.search,options);
        bank.set_capture_utc(UtcTime{1'800'000'000s});
        bank.push(std::span(iq).first(4096));
        require(bank.processing().interference.conditioned_samples>0,
                "Lost short-calendar protection beside a long satellite floor");
        ReceiveBank delayed(first.profile,key,first.search,options);
        delayed.set_capture_utc(UtcTime{1'800'000'000s});
        delayed.push_stream_batches(iq,true,{},0,[](auto){});
        const auto report=delayed.processing();
        require(report.interference.retrospective_samples>0 && !report.interference.pending_samples &&
                delayed.calendar_processing(0).received==iq.size() &&
                delayed.calendar_processing(1).received==iq.size(),
                "Mixed calendars did not share a single delayed conditioner and raw history");
        // Exactly one replay ring fits. Keep both calendars and their
        // physical samples without spending an extra ring for filtering.
        const WorkspaceUse use{.workers=s.workers,
            .worker_stack_bytes=datapump::execution::worker_stack_bytes()};
        auto tight=first.search;
        tight.workspace_bytes=estimate_workspace_bytes(p,s,use)+estimate_workspace_bytes(slower,floor,use)+
            ReceiveBank::replay_workspace_bytes(first.profile,options);
        ReceiveBank limited(first.profile,key,tight,options);
        limited.set_capture_utc(UtcTime{1'800'000'000s});
        limited.push(std::span(iq).first(4096));
        require(!limited.processing().interference.frames &&
                limited.calendar_processing(0).received==4096 && limited.calendar_processing(1).received==4096,
                "A constrained mixed bank lost a calendar or exceeded its replay allowance");
    }
    for(bool enabled:{true,false}) {
        auto second=s;
        second.suppress_interference=enabled;
        const std::array options{ReceiveAlternative{slower,second}};
        ReceiveBank bank(p,key,s,options);
        bank.set_capture_utc(UtcTime{1'800'000'000s});
        bank.push(std::span(iq).first(4096));
        require(!bank.processing().interference.conditioned_samples,
                "Ignored the longest possible wanted hold");
        bank.push(std::span(iq).subspan(4096));
        auto before=bank.processing().interference;
        require((before.conditioned_samples>0)==enabled&&
                !bank.calendar_processing(0).interference.frames&&
                !bank.calendar_processing(1).interference.frames,
                "Satellite replay applied multiple or incompatible filters");
        bank.discontinuity();
        bank.set_capture_utc(UtcTime{1'800'000'040s});
        bank.push(std::span(iq).first(4096));
        require(bank.processing().interference.conditioned_samples==before.conditioned_samples,
                "Shared line history survived a physical gap");
    }
}

void check_matrix_pass_bank() {
    check_shared_capture();
    using namespace std::chrono_literals;
    using namespace datapump;
    const auto key = Crypto::amateur();
    const matrix::Profile primary{.copies = 1, .address_mode = matrix::AddressMode::utc,
                                  .waveform = matrix::Waveform::mid_15_62,
                                  .satellite_channel = matrix::SatelliteChannel::scheduled(44909),
                                  .coded_mfsk = true, .mfsk_looks = 1};
    auto secondary = primary;
    secondary.copies = 2;
    matrix::Search search{.quiet_slots = matrix::satellite_quiet_slots, .carrier_radius_hz = 0,
                          .workers = 2, .compute = matrix::Compute::cpu, .keep_detector = false,
                          .spread = false, .acquisition_window_samples = 800};
    const matrix::WorkspaceUse use{.workers = search.workers,
                                    .worker_stack_bytes = execution::worker_stack_bytes()};
    constexpr std::uint64_t monitor = 4096;
    const auto total = matrix::estimate_workspace_bytes(primary, search, use) +
                       matrix::estimate_workspace_bytes(secondary, search, use) + monitor +
                       matrix::ReceiveBank::replay_workspace_bytes(primary, std::array{matrix::ReceiveAlternative{secondary, search}});
    // Both candidates fit individually. Their simultaneous history and
    // shared monitor must be admitted together, even before the first push.
    search.workspace_bytes = total;
    const std::array alternatives{matrix::ReceiveAlternative{secondary, search}};
    for (const auto other : {matrix::SatelliteChannel::scheduled(43803), matrix::SatelliteChannel::console(44909)}) {
        auto mixed = alternatives;
        mixed.front().profile.satellite_channel = other;
        bool refused = false;
        try { matrix::ReceiveBank mismatch(primary, key, search, mixed, monitor); }
        catch (const Error&) { refused = true; }
        require(refused, "Satellite RX bank mixed logical channels in one calendar search");
    }
    auto tight = search;
    tight.workspace_bytes = total - 1;
    bool rejected = false;
    try { matrix::ReceiveBank over_budget(primary, key, tight, alternatives, monitor); }
    catch (const Error&) { rejected = true; }
    require(rejected, "Satellite RX bank admitted more than the aggregate workspace budget");
    matrix::ReceiveBank bank(primary, key, search, alternatives, monitor);

    // Give every receiver the same dated IQ. The shorter calendar can
    // finish a blind search before the interleaved pair is even observable.
    const auto run = [&](const matrix::Profile& send, std::size_t winner, int seconds, bool gap) {
        const auto opening = matrix::utc_data_start_at_or_after(
            matrix::UtcTime{1798078283776ms} + std::chrono::seconds(seconds), send);
        constexpr std::array<std::uint16_t, 2> words{173, 841};
        matrix::detail::TransmissionWordContext tx(send, key,
            matrix::utc_transmit_word_address(send, opening, 0), matrix::utc_opening_address(opening, send), words);
        const auto block = send.block_samples();
        const auto prefix = send.iq_rate() / 50;
        std::vector<matrix::Sample> iq(prefix + block * (words.size() + send.receive_tail_slots(words.size(), matrix::satellite_quiet_slots) + 2));
        for (std::size_t i = 0; i < words.size(); ++i) {
            const auto word = tx.prepare(i);
            matrix::modulate_into(send, word.schedule, word.payload,
                std::span(iq).subspan(prefix + i * block, block), 1.f, word.adjacent);
        }
        std::mt19937 random(44909 + seconds);
        std::normal_distribution<float> noise(0, .001f);
        for (auto& z : iq) z += matrix::Sample{noise(random), noise(random)};
        bank.set_capture_utc(opening - 20ms);
        require(!bank.active_index(), "Satellite RX selected a profile before hearing DATA");
        std::size_t decoded = 0, quiet = 0, completed = 0;
        const auto feed = [&](std::span<const matrix::Sample> samples) {
            for (const auto& r : bank.push(samples)) {
                if (r.decision == matrix::Decision::data) {
                    require(!quiet && !completed && decoded < words.size() && r.payload == words[decoded] &&
                            r.ordinal == matrix::utc_transmit_word_address(send, opening, decoded) &&
                            r.mfsk_depth == send.mfsk_group(words.size(), decoded).depth,
                            "Wrong calendar, duplicate DATA or lost interleaver lane in satellite RX bank");
                    ++decoded;
                } else if (r.decision == matrix::Decision::quiet) {
                    require(decoded == words.size() && !completed, "A competing calendar supplied physical quiet");
                    ++quiet;
                } else if (r.decision == matrix::Decision::complete) {
                    require(decoded == words.size() && quiet + 1 == matrix::satellite_quiet_slots &&
                            !r.satellite_pass_end && !r.satellite_pass_no_room,
                            "Satellite RX bank closed before five physical quiet slots");
                    ++completed;
                }
            }
        };
        if (winner == 1 && gap) {
            // The longer calendar owns these two interleaved words. A
            // shorter Auto alternative would still fit before the setting.
            const auto next_end = opening + 3 * send.utc_slot();
            for (const int delta : {-int(block/4), -1, 0, 1, int(block/2)}) {
                matrix::ReceiveBank dated(primary, key, search, alternatives, monitor);
                dated.set_capture_utc(opening - 20ms);
                const auto count = prefix + 3 * block + delta;
                const auto observations = dated.push(std::span(iq).first(count));
                require(dated.active_index() == winner &&
                        std::ranges::count(observations, matrix::Decision::data, &matrix::Receipt::decision) == 2,
                        "Pass-end fixture did not recover both interleaved words on the longer calendar");
                const auto end = next_end + std::chrono::nanoseconds(std::int64_t(delta) * send.iq_sample_period_ns());
                const auto boundary = dated.finish_satellite_pass(
                    std::chrono::duration<double>(end.time_since_epoch()).count());
                require(boundary && boundary->satellite_pass_end && boundary->satellite_pass_no_room == (delta < 0) &&
                        boundary->scored_through == count && !dated.active_index() && !dated.finish_satellite_pass(),
                        "Pass end used the wrong continuation interval or invented a quiet observation");
            }
        }
        const auto partial = prefix + (words.size() + matrix::satellite_quiet_slots - 1) * block + block / 2;
        feed(std::span(iq).first(prefix + block / 2));
        require(!bank.active_index() && !decoded, "Partial opening selected a satellite calendar");
        feed(std::span(iq).subspan(prefix + block / 2, partial - prefix - block / 2));
        require(bank.active_index() == winner && decoded == words.size() && !completed,
                "Satellite RX bank lost the admitted calendar before the last quiet slot");
        if (gap) {
            bank.discontinuity();
            require(!bank.active_index(), "Capture gap retained a stale satellite RX lock");
        } else {
            feed(std::span(iq).subspan(partial));
            require(completed == 1 && !bank.active_index(), "Satellite RX bank missed closure or retained its lock");
        }
    };
    run(secondary, 1, 0, true);
    run(primary, 0, 20, false);
    bank.discontinuity();
    run(secondary, 1, 40, false);

    // The live stream path holds the same physical samples until the shared
    // line guard has enough future evidence. Draining a file or stopped pass
    // must release those real samples without appending quiet slots.
    {
        matrix::ReceiveBank stream(primary,key,search,alternatives);
        const auto opening=matrix::utc_data_start_at_or_after(
            matrix::UtcTime{1798078283776ms}+std::chrono::seconds(80),primary);
        constexpr std::array<std::uint16_t,2> payload{307,941};
        matrix::detail::TransmissionWordContext tx(primary,key,
            matrix::utc_transmit_word_address(primary,opening,0),
            matrix::utc_opening_address(opening,primary),payload);
        const auto block=primary.block_samples();
        const auto prefix=primary.iq_rate()/50;
        // Four complete physical quiet blocks and one sample of the fifth.
        // A synthetic tail during drain would incorrectly complete this page.
        const auto end=prefix+(payload.size()+matrix::satellite_quiet_slots-1)*block+1;
        std::vector<matrix::Sample> iq(end);
        for(std::size_t i=0;i<payload.size();++i) {
            const auto word=tx.prepare(i);
            matrix::modulate_into(primary,word.schedule,word.payload,
                std::span(iq).subspan(prefix+i*block,block),1.f,word.adjacent);
        }
        std::mt19937 random(44980);
        std::normal_distribution<float> noise(0,.001f);
        for(auto& z:iq) z+=matrix::Sample{noise(random),noise(random)};
        // A refreshed clock at the end of a held prefix is already in
        // force when the caller switches to synchronous scoring.
        {
            matrix::Receiver dated(primary,key,search);
            dated.set_capture_utc(opening-80s-20ms);
            dated.push_stream(std::span(iq).first(prefix));
            dated.set_capture_utc(opening);
            dated.push_stream({},true);
            const auto result=dated.push(std::span(iq).subspan(prefix));
            require(std::ranges::count(result,matrix::Decision::data,&matrix::Receipt::decision)==2 &&
                    !std::ranges::count(result,matrix::Decision::complete,&matrix::Receipt::decision),
                    "End-of-drain UTC refresh went missing on synchronous input");
        }
        stream.set_capture_utc(opening-20ms);
        unsigned decoded=0,completed=0;
        const auto take=[&](std::vector<matrix::Receipt> receipts) {
            for(const auto& r:receipts) {
                if(r.decision==matrix::Decision::data) {
                    require(decoded<payload.size() && r.payload==payload[decoded] &&
                            r.ordinal==matrix::utc_transmit_word_address(primary,opening,decoded),
                            "Delayed input changed the satellite payload or UTC address");
                    ++decoded;
                }
                if(r.decision==matrix::Decision::complete) ++completed;
            }
        };
        for(std::size_t at=0;at<iq.size();at+=733) {
            const auto n=std::min<std::size_t>(733,iq.size()-at);
            stream.push_stream_batches(std::span(iq).subspan(at,n),false,{},
                0,take);
            if(at==0) {
                const auto elapsed=std::chrono::nanoseconds(
                    static_cast<std::int64_t>(n)*primary.iq_sample_period_ns());
                // Refresh while the first raw prefix is still being held.
                // The next scored aperture must retain this source time.
                stream.set_capture_utc(opening-20ms+elapsed);
            }
        }
        require(completed==0,"Streaming receiver completed before physical quiet was observed");
        stream.push_stream_batches({},true,{},0,take);
        require(decoded==payload.size() && completed==0,
                "Draining held IQ invented quiet or lost a complete streamed message");
        const auto streamed=stream.processing();
        require(streamed.interference.lookahead_samples>0 &&
                streamed.interference.pending_samples==0,
                "Shared satellite calendars did not report and drain delayed IQ");
        require(stream.active_index()==0 && streamed.received==iq.size() &&
                stream.calendar_processing(0).received==iq.size() &&
                stream.calendar_processing(1).received>0 &&
                stream.calendar_processing(1).received<iq.size(),
                "Delayed IQ changed the sample count or advanced a suspended calendar");
        const auto boundary=stream.finish_satellite_pass();
        require(boundary&&boundary->decision==matrix::Decision::complete&&boundary->satellite_pass_end&&
                !boundary->satellite_pass_no_room&&
                boundary->address_mode==matrix::AddressMode::utc&&
                boundary->scored_through==iq.size()&&stream.processing().received==iq.size(),
                "Explicit satellite boundary lost the admitted message or synthesized input");
        require(!stream.finish_satellite_pass(),"One pass produced more than one boundary");

        matrix::ReceiveBank interrupted(primary,key,search,alternatives);
        interrupted.set_capture_utc(opening-20ms);
        interrupted.push_stream_batches(iq,false,{},0,[](auto){});
        interrupted.discontinuity();
        require(!interrupted.finish_satellite_pass(),"A physical gap became satellite completion");
    }

    // A cold receiver joins in the middle of a five-word, independently
    // interleaved message, then sees the full five scored quiet slots and a
    // second message continuously. The two messages use different public
    // calendars so the bank must arbitrate twice without reusing stale state.
    auto primary_page = primary;
    auto secondary_page = secondary;
    primary_page.mfsk_blind_limit = secondary_page.mfsk_blind_limit = 5;
    auto page_search = search;
    page_search.acquisition_window_samples.reset();
    page_search.workspace_bytes = matrix::workspace_budget_bytes();
    const std::array page_alternatives{matrix::ReceiveAlternative{secondary_page, page_search}};
    matrix::ReceiveBank page_bank(primary_page, key, page_search, page_alternatives);
    // The dedicated ab3pi token is now too short for this five-word fixture.
    const Bytes text{'a', 'b', '3', 'p', 'j', ' ', '1', ' ', 'g', 'o'};
    const auto first_page = matrix::encode_message(matrix::MessageKind::text, text);
    require(first_page.size() == 5, "Expected a 50-bit callsign page");
    std::vector<std::uint16_t> delivered;
    constexpr std::array<std::uint16_t, 5> next_page{91, 1007, 352, 619, 208};
    const auto first_open = matrix::utc_data_start_at_or_after(
        matrix::UtcTime{1798078283776ms}, secondary_page);
    const auto make_page = [&](const matrix::Profile& send, std::span<const std::uint16_t> words,
                               matrix::UtcTime opening) {
        matrix::detail::TransmissionWordContext source(send, key,
            matrix::utc_transmit_word_address(send, opening, 0),
            matrix::utc_opening_address(opening, send), words);
        std::vector<matrix::Sample> iq(words.size() * send.block_samples());
        for (std::size_t i = 0; i < words.size(); ++i) {
            const auto word = source.prepare(i);
            matrix::modulate_into(send, word.schedule, word.payload,
                std::span(iq).subspan(i * send.block_samples(), send.block_samples()), 1.f,
                word.adjacent);
        }
        return iq;
    };
    const auto first_iq = make_page(secondary_page, first_page, first_open);
    const auto quiet_samples = matrix::satellite_quiet_slots * secondary_page.block_samples();
    const auto sample_period_ns = secondary_page.iq_sample_period_ns();
    const auto earliest_second_open = first_open + std::chrono::nanoseconds(
        sample_period_ns * static_cast<std::int64_t>(first_iq.size() + quiet_samples));
    const auto second_open = matrix::utc_data_start_at_or_after(earliest_second_open, primary_page);
    const auto second_delta_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
        second_open - first_open).count();
    require(second_delta_ns >= 0 && second_delta_ns % sample_period_ns == 0,
            "Follow-up pass opening is not on the sample-time grid");
    const auto second_offset_samples = static_cast<std::size_t>(second_delta_ns / sample_period_ns);
    require(second_offset_samples >= first_iq.size() + quiet_samples,
            "Follow-up message overlaps the required quiet period");
    const auto second_iq = make_page(primary_page, next_page, second_open);
    const auto late_cut = first_iq.size() / 2;
    const auto quiet_tail = primary_page.receive_tail_slots(next_page.size(),
        matrix::satellite_quiet_slots) * primary_page.block_samples();
    const auto guard = 2 * (secondary_page.tone_samples() +
        page_search.tracking_radius_steps(secondary_page) * secondary_page.acquisition_step_samples());
    const auto observed_quiet = second_offset_samples - first_iq.size();
    std::vector<matrix::Sample> joined(first_iq.size() - late_cut + observed_quiet +
                                       second_iq.size() + quiet_tail + guard);
    std::mt19937 page_rng(510177);
    std::normal_distribution<float> page_noise(0, .001f);
    for (auto& z : joined) z = {page_noise(page_rng), page_noise(page_rng)};
    std::copy(first_iq.begin() + std::ptrdiff_t(late_cut), first_iq.end(), joined.begin());
    std::copy(second_iq.begin(), second_iq.end(),
              joined.begin() + std::ptrdiff_t(first_iq.size() - late_cut + observed_quiet));
    page_bank.set_capture_utc(first_open + std::chrono::nanoseconds(
        sample_period_ns * static_cast<std::int64_t>(late_cut)));
    std::size_t page_words = 0, words_in_message = 0, quiet = 0, completions = 0;
    std::size_t supplied = 0;
    constexpr std::array<std::size_t, 6> page_chunks{4093, 8192, 511, 3071, 6553, 1021};
    for (std::size_t pos = 0, chunk_index = 0; pos < joined.size(); ++chunk_index) {
        const auto count = std::min(page_chunks[chunk_index % page_chunks.size()], joined.size() - pos);
        const auto chunk = std::span(joined).subspan(pos, count);
        pos += count;
        supplied += count;
        page_bank.push_stream_batches(chunk, pos==joined.size(), {}, 0, [&](std::vector<matrix::Receipt> batch) {
            for (const auto& r : batch) {
                if (r.decision == matrix::Decision::data) {
                    const bool first_message = completions == 0;
                    const auto local_index = words_in_message;
                    const std::span<const std::uint16_t> expected_words = first_message ?
                        std::span<const std::uint16_t>(first_page) : std::span<const std::uint16_t>(next_page);
                    const auto& send = first_message ? secondary_page : primary_page;
                    const auto expected_calendar = first_message ? 1u : 0u;
                    require(page_bank.update_index() == expected_calendar &&
                            page_bank.active_index() == expected_calendar,
                            "Late-page bank arbitrated the wrong calendar");
                    require(local_index < expected_words.size() && r.payload == expected_words[local_index] &&
                            r.ordinal == matrix::utc_transmit_word_address(send,
                                first_message ? first_open : second_open, local_index) &&
                            r.mfsk_depth == send.mfsk_group(expected_words.size(), local_index).depth,
                            "Late-page bank lost order, UTC, or layout on the follow-up message");
                    require(r.first_sample <= supplied && r.score_first_sample <= supplied &&
                            r.word_end_sample <= supplied && r.scored_through <= supplied,
                            "Late-page bank published a sample coordinate beyond captured IQ");
                    if (first_message && local_index == 0)
                        require(r.missing_prefix_samples > 0,
                                "Cold late-page DATA omitted its missing-prefix evidence");
                    if (first_message) delivered.push_back(*r.payload);
                    ++words_in_message;
                    ++page_words;
                } else if (r.decision == matrix::Decision::quiet && words_in_message == 5) {
                    require(completions < 2, "Satellite bank reported quiet after message completion");
                    ++quiet;
                } else if (r.decision == matrix::Decision::complete) {
                    require(words_in_message == 5 && quiet + 1 == matrix::satellite_quiet_slots &&
                            page_bank.update_index() == (completions == 0 ? 1u : 0u),
                            "Satellite bank closed the cold page early or used the wrong source");
                    ++completions;
                    words_in_message = 0;
                    quiet = 0;
                }
            }
        });
    }
    require(matrix::decode_message(matrix::MessageKind::text, delivered).text == text,
            "Recovered late callsign page did not match its text");
    require(page_words == 10 && completions == 2 && !page_bank.active_index() &&
            !page_bank.processing().input_gaps,
            "Cold five-word suffix did not close and admit the uninterrupted second message");
}

void check_pass_durations() {
    SatelliteSettings budget{40,12,13};
    budget.fill_pass=true;
    auto distant=budget;
    distant.watts=.03;
    distant.gain_db=-9;
    distant.indoor_loss_db=25;
    distant.margin_db=5;
    distant.automatic_power=true;
    for(const auto& mode:catalog()) {
        const auto carrier=mode.uplink_hz+matrix_channel(mode).offset_hz;
        const auto rx=pass_receive_plans(mode,carrier,distant);
        if(mode.matrix_receive_only()||mode.geostationary()) {
            require(rx.empty()&&pass_data_target(mode)==0,"Pass extension leaked into GEO or receive-only traffic");
            continue;
        }
        const auto options=pass_word_options(mode,carrier,budget);
        const auto tx=pass_receive_plans(mode,carrier,budget);
        require(options.size()>=2&&options.size()<=7&&rx.size()==options.size(),"No common public LEO calendars");
        double total=0;
        for(std::size_t i=0;i<rx.size();++i) {
            const auto& plan=rx[i];
            const auto& sent=tx.at(i);
            require(sent.profile.satellite_channel==matrix::SatelliteChannel::scheduled(mode.norad)&&
                    sent.profile.channel_address()==plan.profile.channel_address(),
                    "Independent pass calendars disagree on the scheduled spacecraft address");
            require(sent.profile.mfsk_sparse_utc==plan.profile.mfsk_sparse_utc&&
                    sent.profile.waveform==plan.profile.waveform&&sent.profile.copies==plan.profile.copies&&
                    sent.profile.mfsk_looks==plan.profile.mfsk_looks&&sent.word_seconds==plan.word_seconds&&
                    sent.profile.mfsk_interleave_depth()==plan.profile.mfsk_interleave_depth(),
                    "Independent reserve changed the Auto calendar");
            const auto depth=plan.profile.mfsk_interleave_depth();
            const bool fell_back=plan.preferred_rate_note.find("Satellite interleave minimum 5 words unavailable")!=
                std::string::npos;
            require((depth>=5&&!fell_back)||(depth<5&&fell_back),
                    "Satellite plan silently missed its five-word interleave floor");
            require(plan.profile.receive_quiet_span(matrix::satellite_quiet_slots)>=matrix::satellite_quiet_slots,
                    "Satellite interleave plan shortened the scored quiet tail");
            auto single=plan.search;
            single.acquisition_energy_cutoff.reset();
            const auto base=single.energy_cutoff_for(plan.profile,true);
            const auto charged=plan.search.energy_cutoff_for(plan.profile,true);
            single.reserve_satellite_calendars();
            single.reserve_satellite_calendars();
            require(std::abs(charged*charged-base*base-2.*std::log(matrix::satellite_calendar_limit))<.0001&&
                    single.energy_cutoff_for(plan.profile,true)==charged&&
                    sent.search.energy_cutoff_for(sent.profile,true)==charged,
                    "Bank acquisition hypotheses were lost or charged twice");
            total+=plan.estimated_receiver_work;
            require(plan.fits&&plan.profile.coded_mfsk&&plan.word_seconds>=options[i]&&
                    plan.profile.address_mode==matrix::AddressMode::utc&&
                    plan.search.quiet_slots==matrix::satellite_quiet_slots&&
                    plan.profile.receive_audio_center_hz()==rx.front().profile.receive_audio_center_hz()&&
                    !plan.search.configured_start,"Peer calendar lost physical capture or blind UTC geometry");
        }
        require(total<=1.000001,"Public pass calendars collectively exceed the search budget");
        require(std::ranges::all_of(rx,[&](const matrix::LinkPlan& plan) {
            return plan.profile.mfsk_interleave_depth()>=5||
                plan.preferred_rate_note.find("5 words unavailable")!=std::string::npos;
        }),"Default pass calendar omitted the five-word interleave preference without a fallback note");
        if(mode.norad==43803) {
            // The 18-byte attachment in the GUI regression takes 93 words.
            // One long placement per symbol would leave it unprotected.
            auto long_message=budget;
            long_message.margin_db=8;
            const auto choices=pass_receive_plans(mode,carrier,long_message);
            require(std::ranges::any_of(choices,[&](const matrix::LinkPlan& plan) {
                return plan.word_seconds*93<1.25*pass_data_target(mode)&&
                       (plan.profile.mfsk_interleave_depth()>=5||
                        plan.preferred_rate_note.find("5 words unavailable")!=std::string::npos);
            }),"Long JO-97 attachment lacks an interleaved half-pass waveform");
        }
    }
    const auto& mode=catalog().front();
    const auto elements=builtin_elements().at(mode.norad);
    const Orbit orbit(elements.line1,elements.line2);
    const Site station{30.2672,-97.7431},peer{33,-97.7};
    const double now=orbit.epoch_utc();
    const auto high=next_excellent_pass(predict_common_passes(orbit,station,peer,now),now,40);
    require(high.has_value(),"Missing common pass for duration test");
    SatelliteOpportunity op{0,*high,matrix_channel(mode).offset_hz,{}};
    op.launch_slack_seconds=15;
    const auto carrier=mode.uplink_hz+op.offset;
    const auto receive=pass_receive_plans(mode,carrier,distant);
    // The short FO-29 calendar would choose four lanes without the
    // satellite preference. Verify the last preflight uses the same
    // five-lane layout as the independent listening station.
    {
        const auto target=std::ranges::find(catalog(),24278,&Mode::norad);
        require(target!=catalog().end(),"Missing FO-29 calendar");
        const auto el=builtin_elements().at(target->norad);
        const Orbit fo(el.line1,el.line2);
        const auto t=fo.epoch_utc();
        const auto window=next_excellent_pass(predict_common_passes(fo,station,peer,t),t,40);
        require(window.has_value(),"Missing FO-29 common pass");
        const double offset=matrix_channel(*target).offset_hz;
        SatelliteOpportunity sat{std::size_t(target-catalog().begin()),*window,offset,{}};
        sat.launch_slack_seconds=15;
        const auto fit=plan_transfer(fo,sat,station,peer,budget,t,126,matrix::satellite_quiet_slots,
                                     {},SatelliteSchedule::conditional);
        require(fit&&fit->link.plan.profile.mfsk_interleave_depth()==5&&
                live_path_fits(fo,*fit,{},station,peer,0,budget,fit->start_utc),
                "FO-29 five-lane calendar rejected by launch preflight");
        const auto four=pass_word_plan(matrix::SatelliteChannel::scheduled(target->norad),
                                       target->uplink_hz+offset,fit->link.inputs.interruption);
        require(four.fits&&four.profile.mfsk_interleave_depth()==4&&
                four.word_seconds==fit->link.plan.word_seconds,"Missing four-lane FO-29 comparison");
        auto stale=*fit;
        stale.link.plan.profile=four.profile;
        require(!live_path_fits(fo,stale,{},station,peer,0,budget,stale.start_utc),
                "FO-29 admitted the shorter interleaver at launch");
    }
    for(auto n:{1u,3u,7u,13u}) {
        auto fit=plan_transfer(orbit,op,station,peer,budget,now,n,matrix::satellite_quiet_slots,{},SatelliteSchedule::conditional);
        require(fit&&fit->pass_target_seconds==480&&fit->payload_words==n&&fit->min_margin_db>=budget.margin_db&&
                fit->start_utc>=high->start_utc&&fit->latest_end_utc<=high->end_utc&&
                fit->end_utc-fit->start_utc>=.75*fit->pass_target_seconds&&
                (n!=1||fit->link.plan.word_seconds>=480),"Short DATA did not use the nominal RS-44 pass");
        require(std::ranges::any_of(receive,[&](const matrix::LinkPlan& plan) {
            const auto& p=fit->link.plan.profile;
            return plan.profile.copies==p.copies&&plan.profile.mfsk_looks==p.mfsk_looks&&
                plan.profile.waveform==p.waveform&&plan.profile.address_step()==p.address_step()&&
                plan.profile.mfsk_interleave_depth()==p.mfsk_interleave_depth()&&
                plan.search.carrier_radius_hz==fit->link.plan.search.carrier_radius_hz;
        }),"Scheduled DATA has no independent peer search");
        require(live_path_fits(orbit,*fit,{},station,peer,0,budget,fit->start_utc),"Automatic profile failed final live check");
        if(n==13) {
            require(fit->link.plan.profile.mfsk_group(n,0).depth==n,
                    "RS-44 split a thirteen-word message across the pass");
            auto stale=*fit;
            stale.link.plan.profile.mfsk_blind_limit=7;
            require(!live_path_fits(orbit,stale,{},station,peer,0,budget,stale.start_utc),
                    "Final pass check ignored a stale width at the same cadence");
        }
        auto changed=budget;
        changed.fill_pass=false;
        require(!live_path_fits(orbit,*fit,{},station,peer,0,changed,fit->start_utc),"Changed calendar allowed a stale launch");
    }
    const auto late=high->end_utc-160;
    auto shorter=plan_transfer(orbit,op,station,peer,budget,late,1,matrix::satellite_quiet_slots,{},SatelliteSchedule::conditional);
    require(shorter&&shorter->pass_target_seconds==480&&shorter->start_utc>=late&&
            shorter->latest_end_utc<high->end_utc&&shorter->link.plan.word_seconds<150,
            "Late pass did not fall back to a shorter public calendar");
    budget.fill_pass=false;
    budget.minimum_word_seconds=480;
    require(!plan_transfer(orbit,op,station,peer,budget,late,1,matrix::satellite_quiet_slots,{},SatelliteSchedule::conditional),
            "Explicit peer calendar was silently shortened");
}

// One complete blind contact. Each side knows the public radio controls.
// The receiver gets neither the chosen calendar nor any TX timestamps.
void replay_pass(int norad,bool short_page=false) {
    using namespace std::chrono_literals;
    const auto matches=std::ranges::find(catalog(),norad,&Mode::norad);
    require(matches!=catalog().end(),"Missing replay target");
    const auto& mode=*matches;
    const auto elements=builtin_elements().at(norad);
    const Orbit orbit(elements.line1,elements.line2);
    const Site station{30.2672,-97.7431},peer{33,-97.7};
    const auto utc=orbit.epoch_utc();
    auto high=next_excellent_pass(predict_common_passes(orbit,station,peer,utc),utc,40);
    require(high.has_value(),"Missing replay pass");
    const double offset=matrix_channel(mode).offset_hz;
    SatelliteOpportunity op{std::size_t(matches-catalog().begin()),*high,offset,{}};
    op.launch_slack_seconds=15;
    if(short_page) {
        // Simulate a partial common pass. The receiver has no knowledge
        // of this restriction and must still search every public profile.
        op.window.start_utc=std::max(op.window.start_utc,op.window.peak_utc-100.);
        op.window.end_utc=std::min(op.window.end_utc,op.window.peak_utc+100.);
    }
    SatelliteSettings tx{40,12,13};
    tx.fill_pass=true;
    auto transfer=plan_transfer(orbit,op,station,peer,tx,utc,1,matrix::satellite_quiet_slots,{},SatelliteSchedule::conditional);
    require(transfer&&transfer->pass_target_seconds>0,"Missing one-word replay calendar");
    const auto& p=transfer->link.plan.profile;
    const auto key=Crypto::amateur();
    const std::array<std::uint16_t,1> words{173};
    if(short_page)require(p.mfsk_sparse_utc,"Short pass did not use the additional TO-108 grid");
    const auto start=transfer->opening+(short_page?p.utc_opening_period():0ns);
    matrix::detail::TransmissionWordContext source(p,key,matrix::utc_transmit_word_address(p,start,0),
        matrix::utc_opening_address(start,p),words);
    const auto word=source.prepare(0);
    const auto iq=matrix::modulate(p,word.schedule,word.payload,1.f,word.adjacent);
    SatelliteSettings rx{2,0,5};
    rx.fill_pass=true;
    auto plans=pass_receive_plans(mode,mode.uplink_hz+offset,rx);
    require(plans.size()>1,"Blind multi-calendar replay needs alternatives");
    std::vector<matrix::ReceiveAlternative> alternatives;
    for(auto& plan:plans) {
        plan.search.compute=matrix::Compute::cpu;
        plan.search.workers=4;
        plan.search.satellite_carrier_tracking=true;
        if(&plan!=&plans.front())alternatives.push_back({plan.profile,plan.search});
    }
    matrix::ReceiveBank bank(plans.front().profile,key,plans.front().search,alternatives);
    constexpr std::size_t prefix=8000+731;
    bank.set_capture_utc(start-std::chrono::nanoseconds(prefix*p.iq_sample_period_ns())+230ms);
    const auto rate=static_cast<std::size_t>(p.iq_rate());
    std::mt19937 rng(norad);
    // Fixed 37 dB-Hz while the signal is on. Keep receiver noise through
    // both the periodic outage and the final, physically scored silence.
    std::normal_distribution<float> noise(0.f,float(std::sqrt(rate*.5*std::pow(10.,-3.7))));
    std::array<matrix::Sample,8192> block;
    // Keep sampling real receiver noise past the last quiet window.
    // As in simulate(), allow for the tracked fit and a late opening.
    // A 160-look tone alone now exceeds the old two-second allowance.
    const auto guard=2*(p.tone_samples()+plans.front().search.tracking_radius_steps(p)*
                        p.acquisition_step_samples());
    const auto limit=prefix+iq.size()+p.block_samples()*p.receive_tail_slots(1,matrix::satellite_quiet_slots)
        +std::max<std::size_t>(rate*2,guard);
    unsigned decoded=0,quiet=0,completed=0;
    std::cout<<mode.name<<" blind calendars="<<plans.size()<<" DATA_s="<<transfer->link.plan.word_seconds<<std::endl;
    for(std::size_t sent=0;sent<limit&&!completed;sent+=block.size()) {
        auto chunk=std::span(block).first(std::min(limit-sent,block.size()));
        for(std::size_t k=0;k<chunk.size();++k) {
            auto& sample=chunk[k];
            sample={noise(rng),noise(rng)};
            const auto n=sent+k-prefix;
            if(n>=iq.size())continue;
            if(norad==44881 ? n%(7*rate)<5*rate : n>=iq.size()/2-30*rate&&n<iq.size()/2+30*rate)continue;
            sample+=iq[n]*std::polar(1.f,float(std::remainder(2*std::numbers::pi*97.*n/rate,2*std::numbers::pi)));
        }
        for(const auto& r:bank.push(chunk)) {
            if(r.decision==matrix::Decision::data) {
                require(r.payload==words[0]&&!decoded&&!quiet,"Wrong or repeated blind pass DATA");
                ++decoded;
            } else if(r.decision==matrix::Decision::quiet)++quiet;
            else if(r.decision==matrix::Decision::complete) {
                require(decoded==1&&quiet+1==matrix::satellite_quiet_slots,"Premature pass closure");
                ++completed;
            }
        }
    }
    require(decoded==1&&completed==1&&!bank.processing().input_gaps,"Blind pass lost DATA or quiet");
    std::cout<<mode.name<<" payload=173 five quiet slots, zero gaps"<<std::endl;
}

// Receive a complete FM or direct limiter page through the ordinary blind CPU bank.
// The relay trace in sim, when present, is rendered by the same exciter and
// repeater as the scheduled transfer simulation. DATA start, carrier, and
// the uplink/downlink traces remain independent of the receiver's calendar.
bool blind_fm_page(const Mode& mode,const matrix::LinkPlan& plan,matrix::UtcTime start,
                   matrix::Simulation sim,double cn0,std::size_t missed,
                   std::uint32_t noise_seed,bool verbose=false,unsigned word_count=5,
                   std::chrono::milliseconds skew=std::chrono::milliseconds(230)) {
    using namespace std::chrono_literals;
    constexpr std::array<std::uint16_t,5> payload{173,841,39,388,415};
    require(word_count&&word_count<=payload.size(),"Invalid FM page length");
    const auto short_page=matrix::encode_message(matrix::MessageKind::text,Bytes{'a','b','3','p','i'});
    require(short_page.size()==1,"10-bit callsign no longer fits one word");
    const auto words=word_count==1?std::span<const std::uint16_t>(short_page):
                                  std::span(payload).first(word_count);
    const auto& p=plan.profile;
    require(mode.matrix_fm()&&p.fm_compact==mode.matrix_fm_audio()&&p.coded_mfsk,
            "Blind replay needs the satellite's coded MFSK calendar");
    require(sim.fm_relay&&sim.fm_relay->path==(mode.matrix_fm_audio()?
                matrix::FmPath::audio:matrix::FmPath::limiter),"Wrong repeater for this calendar");
    const auto rate=p.iq_rate();
    const auto first=matrix::utc_transmit_word_address(p,start,0);
    const auto key=Crypto::amateur();
    sim.fm_relay->loss_db=0.;
    const auto data=p.word_offset(first,words.size());
    std::vector<matrix::Sample> iq(data+120*rate/1000);
    if(!mode.matrix_fm_audio()) {
        matrix::detail::TransmissionWordContext tx(p,key,first,matrix::utc_opening_address(start,p),words);
        for(unsigned i=0;i<words.size();++i) {
            const auto word=tx.prepare(i);
            const auto offset=p.word_offset(first,i);
            matrix::modulate_into(p,word.schedule,word.payload,
                std::span(iq).subspan(offset,p.word_offset(first,i+1)-offset),1.f,word.adjacent);
        }
    }
    matrix::detail::render_fm_relay(iq,p,key,first,matrix::utc_opening_address(start,p),words,sim,{});

    SatelliteSettings rx{2,0,5};
    rx.fill_pass=true;
    auto plans=pass_receive_plans(mode,mode.uplink_hz,rx);
    require(plans.size()>1,"Blind FM-D replay needs alternative calendars");
    std::vector<matrix::ReceiveAlternative> others;
    for(auto& plan:plans) {
        plan.search.compute=matrix::Compute::cpu;
        plan.search.keep_detector=plan.search.keep_tone_scope=plan.search.satellite_carrier_tracking=true;
        if(&plan!=&plans.front())others.push_back({plan.profile,plan.search});
    }
    matrix::ReceiveBank bank(plans.front().profile,key,plans.front().search,others);
    constexpr std::size_t prefix=8731;
    bank.set_capture_utc(start-std::chrono::nanoseconds(prefix*p.iq_sample_period_ns())+skew);
    std::mt19937 rng(noise_seed);
    std::normal_distribution<float> noise(0.f,float(std::sqrt(.5*rate*std::pow(10.,-.1*cn0))));
    std::array<matrix::Sample,2048> block;
    const auto tail=p.receive_tail_slots(words.size(),matrix::satellite_quiet_slots);
    const auto limit=prefix+data+tail*p.block_samples()+2*rate;
    unsigned decoded=0,quiet=0,completed=0;
    if(verbose)std::cout<<mode.name<<" blind calendars="<<plans.size()<<" DATA_s="<<double(data)/rate
             <<" positions="<<p.position_count()<<" spacing_hz="<<p.tone_spacing_hz()
             <<" offset_hz="<<sim.carrier_hz<<" cn0_db_hz="<<cn0<<" missed_samples="<<missed<<std::endl;
    bool valid=true;
    for(std::size_t sent=0;sent<limit&&!completed;sent+=block.size()) {
        auto chunk=std::span(block).first(std::min<std::size_t>(limit-sent,block.size()));
        for(std::size_t k=0;k<chunk.size();++k) {
            auto& sample=chunk[k];
            sample={noise(rng),noise(rng)};
            if(sent+k<prefix+missed)continue;
            const auto n=sent+k-prefix;
            if(n<iq.size())sample+=iq[n]*std::polar(1.f,float(std::remainder(
                2*std::numbers::pi*sim.carrier_hz*n/rate,2*std::numbers::pi)));
        }
        for(const auto& r:bank.push(chunk)) {
            if(r.decision==matrix::Decision::data) {
                if(quiet||completed||decoded>=words.size()||!r.payload||r.payload!=words[decoded]||
                   r.ordinal!=matrix::utc_transmit_word_address(p,start,decoded))valid=false;
                else ++decoded;
            } else if(r.decision==matrix::Decision::quiet)++quiet;
            else if(r.decision==matrix::Decision::complete) {
                if(decoded!=words.size()||quiet+1!=matrix::satellite_quiet_slots)valid=false;
                ++completed;
            }
        }
    }
    const auto stats=bank.processing();
    require(!stats.input_gaps&&!stats.acquisition_exhausted&&!stats.total_gpu_assignments(),
            "Blind FM-D bank had gaps, exhausted acquisition, or used a GPU");
    valid=valid&&completed==1;
    if(verbose)std::cout<<mode.name<<(valid?" exact words, five quiet slots, zero gaps":" blind FM-D page failed")<<std::endl;
    return valid;
}

// Exercise the actual FM exciter, repeater and SSB front end. Unlike the
// individual-calendar simulations, the receiver must find the page among
// all public calendars, with no instruction about when DATA begins.
void replay_fm_pass(int norad,bool weak) {
    const auto mode=std::ranges::find(catalog(),norad,&Mode::norad);
    require(mode!=catalog().end()&&mode->matrix_fm_audio(),"Missing FM-D replay target");
    const auto el=builtin_elements().at(norad);
    const Orbit orbit(el.line1,el.line2);
    constexpr double now=1797742800.;
    const auto position=orbit.at(now,{});
    require(position.has_value(),"Missing FM-D subpoint");
    const Site site{position->latitude_deg,position->longitude_deg,0};
    const auto pass=next_excellent_pass(predict_common_passes(orbit,site,site,now-420.,1500.),now-420.,25);
    require(pass.has_value(),"Missing FM-D overhead pass");
    SatelliteOpportunity op{std::size_t(mode-catalog().begin()),*pass,0.,{}};
    op.prefer_current=true;
    SatelliteSettings tx;
    tx.watts=0;
    tx.automatic_power=tx.fill_pass=true;
    tx.orbit_scenario=OrbitScenario::exact;
    const auto transfer=plan_transfer(orbit,op,site,site,tx,now,5,
        matrix::satellite_quiet_slots,{},SatelliteSchedule::simulated);
    require(transfer&&transfer->link.plan.profile.fm_half_khz(),"No scheduled 500 Hz FM-D page");
    matrix::Simulation sim;
    apply_transfer(sim,*transfer);
    const double cn0=weak?25.:37.;
    const std::size_t missed=weak?std::size_t(8000):0; // One second of noise in place of the opening.
    sim.seed=norad;
    sim.carrier_hz=(norad==25544?.5:-.5)*matrix::Search::mfsk_center(
        transfer->link.plan.search.spread_bins,3)*transfer->link.plan.profile.mfsk_frequency_bin_hz();
    require(blind_fm_page(*mode,transfer->link.plan,transfer->opening,sim,cn0,missed,
                          static_cast<std::uint32_t>(norad+1),true),
            "Blind FM-D bank failed to complete one page on CPU");
}

// By default exercise the highest quoted public bank. The FM check times
// each radio path separately on the CPU, with the same dated noise stream.
void measure_pass_bank(int fm_norad=0) {
    using namespace std::chrono_literals;
    using namespace datapump;
    SatelliteSettings budget;
    budget.fill_pass=true;
    double highest_work=0.;
    std::vector<matrix::LinkPlan> selected;
    std::string name;
    for(const auto& m:catalog()) {
        if(fm_norad&&(!m.matrix_fm_audio()||m.norad!=fm_norad))continue;
        auto plans=pass_receive_plans(m,m.uplink_hz+matrix_channel(m).offset_hz,budget);
        double work=0.;
        for(const auto& p:plans)work+=p.estimated_receiver_work;
        if(work<=highest_work)continue;
        highest_work=work;
        selected=std::move(plans);
        name=m.name;
    }
    require(selected.size()>1,"No automatic bank selected");
    require(highest_work<=1.,"Pass bank exceeds the public search budget");
    std::vector<matrix::ReceiveAlternative> others;
    std::size_t fill=0;
    for(auto& p:selected) {
        if(fm_norad) {
            require(p.profile.fm_compact&&(p.profile.mfsk_interleave_depth()>=satellite_page_depth||
                    (fm_norad==27607&&p.profile.mfsk_sparse_utc&&p.profile.mfsk_interleave_depth()==1)),
                    "FM timing lost its public calendar geometry");
            p.search.compute=matrix::Compute::cpu;
        }
        p.search.keep_detector=p.search.keep_tone_scope=true;
        p.search.satellite_carrier_tracking=true;
        fill=std::max(fill,p.profile.mfsk_history_span());
        if(&p!=&selected.front())others.push_back({p.profile,p.search});
    }
    auto key=Crypto::amateur();
    matrix::ReceiveBank bank(selected.front().profile,key,selected.front().search,others);
    bank.set_capture_utc(matrix::UtcTime{1798078283776ms});
    std::mt19937 rng(471103);
    std::normal_distribution<float> noise(0,.70710678f);
    std::array<matrix::Sample,2048> block;
    std::cout<<"Auto pass "<<name<<" work="<<highest_work<<" calendars="<<selected.size()<<" fill="<<fill<<std::endl;
    if(fm_norad)for(const auto& p:selected)
        std::cout<<"word_s="<<p.word_seconds<<" positions="<<p.profile.position_count()
                 <<" spacing_hz="<<p.profile.tone_spacing_hz()<<" windows="<<p.search.mfsk_windows()
                 <<" search_hz="<<p.search.carrier_radius_hz<<std::endl;
    std::array<std::uint64_t,1+matrix::ReceiveBank::max_alternatives> last{},baseline{};
    const double rate=selected.front().profile.iq_rate_hz();
    double post_fill_seconds=0.;
    std::size_t post_fill_samples=0;
    for(unsigned window=0;window<=5;++window) {
        const auto count=window?8192u:fill+16384;
        double elapsed=0.;
        const auto before=bank.processing();
        for(std::size_t sent=0;sent<count;sent+=block.size()) {
            auto chunk=std::span(block).first(std::min(count-sent,block.size()));
            for(auto& s:chunk)s={noise(rng),noise(rng)};
            auto start=std::chrono::steady_clock::now();
            const auto receipts=bank.push(chunk);
            elapsed+=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
            require(receipts.empty(),"Pass timing admitted a noise message");
        }
        const auto after=bank.processing();
        require(!after.input_gaps&&!after.acquisition_exhausted&&!after.scoring_audit_failures&&
                after.received-before.received==count,
                "Incomplete public calendar service");
        if(fm_norad)require(after.total_gpu_assignments()==0,"FM CPU timing dispatched accelerator work");
        if(window) {
            post_fill_seconds+=elapsed;
            post_fill_samples+=count;
        }
        std::cout<<"interval="<<window<<" samples="<<count<<" s/s="<<elapsed*rate/count
                 <<" elapsed_s="<<elapsed<<" workers="<<after.workers
                 <<" cpu="<<after.cpu.units-before.cpu.units<<" gpu="<<after.gpu.units-before.gpu.units
                 <<" audits="<<after.scoring_audits-before.scoring_audits<<" scored=";
        for(std::size_t i=0;i<selected.size();++i) {
            const auto p=bank.calendar_processing(i);
            require(p.received==after.received&&!p.input_gaps&&!p.acquisition_exhausted&&p.scored_through>=last[i],
                    "Secondary pass calendar dropped input or lost its search");
            std::cout<<(i?",":"")<<p.scored_through-last[i];
            last[i]=p.scored_through;
            if(!window)baseline[i]=last[i];
            if(window==5)require(last[i]>baseline[i],"Pass calendar did not advance after fill");
        }
        std::cout<<std::endl;
    }
    std::cout<<"post_fill_samples="<<post_fill_samples<<" elapsed_s="<<post_fill_seconds
             <<" s/s="<<post_fill_seconds*rate/post_fill_samples<<" scored=";
    for(std::size_t i=0;i<selected.size();++i)
        std::cout<<(i?",":"")<<last[i]-baseline[i];
    std::cout<<std::endl;
}
} // namespace
