#pragma once

#include "matrix_interference_hf.hpp"
#include "datapump/matrix/link_plan.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <numbers>
#include <random>

namespace hf_trials {

struct ScheduledReceipt {
    unsigned words = 0;
    unsigned lanes = 0;
    unsigned completed = 0;
};

inline std::vector<Sample> scheduled_input(const Profile& profile, const datapump::Crypto& key,
                                           UtcTime start, std::span<const std::uint16_t> words,
                                           unsigned seed, double cn0, int motion, bool present) {
    const auto ordinal = utc_transmit_word_address(profile, start, 0);
    detail::TransmissionWordContext tx(profile, key, ordinal,
                                       utc_opening_address(start, profile), words);
    const auto block = profile.block_samples();
    std::vector<Sample> wanted(words.size() * block);
    for (std::size_t w = 0; w < words.size(); ++w) {
        const auto word = tx.prepare(w);
        modulate_into(profile, word.schedule, word.payload,
                      std::span(wanted).subspan(w * block, block), 1.f, word.adjacent);
    }
    double power = 0.;
    for (const auto z : wanted) power += std::norm(z);
    if (!(power > 0.)) throw std::runtime_error("Scheduled MFSK fixture has no signal power.");
    const double gain = std::sqrt(double(wanted.size()) / power);
    const auto tail = profile.receive_tail_slots(words.size(), 1) * block;
    std::vector<Sample> input(wanted.size() + tail + 90000);
    std::mt19937 random(473159u + seed);
    std::normal_distribution<float> noise(
        0.f, float(std::sqrt(.5 * profile.iq_rate() * std::pow(10., -cn0 / 10.))));
    for (auto& z : input) z = {noise(random), noise(random)};
    constexpr std::size_t arrival = 3000;
    if (present) {
        for (std::size_t i = 0; i < wanted.size(); ++i) {
            const double t = double(i) / profile.iq_rate();
            double phase = 0.;
            if (motion == 1) {
                const double initial_hz = -4.5 + .9 * (seed % 11);
                phase = 2. * std::numbers::pi *
                    (initial_hz * t + 50. * (1. - std::cos(.03 * t)));
            } else {
                const double hz = seed % 2 ? -10.8 : 10.8;
                phase = 2. * std::numbers::pi * hz * t;
            }
            input[arrival + i] += wanted[i] * Sample(std::polar(gain, phase));
        }
    }
    return input;
}

inline ScheduledReceipt receive_scheduled(const Profile& profile, const Search& search,
                                          UtcTime start, std::span<const std::uint16_t> words,
                                          std::span<const Sample> input, bool require_complete) {
    auto configured = search;
    configured.compute = Compute::cpu;
    configured.workers = 2;
    configured.keep_detector = false;
    configured.quiet_slots = 1;
    configured.acquisition_window_samples = 10000;
    Receiver receiver(profile, datapump::Crypto::amateur(), configured);
    receiver.set_capture_utc(start - std::chrono::milliseconds(375));
    ScheduledReceipt result;
    bool closed = false;
    constexpr std::size_t chunk = 4096;
    for (std::size_t i = 0; i < input.size(); i += chunk) {
        const auto part = input.subspan(i, std::min(chunk, input.size() - i));
        for (const auto& receipt : receiver.push(part)) {
            if (receipt.decision == Decision::data) {
                const auto lane = receipt.mfsk_lane.value_or(0);
                check(!closed && receipt.mfsk_depth == words.size() &&
                      receipt.mfsk_lane.has_value() == (words.size() > 1) &&
                      lane < words.size() && !(result.lanes & (1u << lane)) &&
                      receipt.payload == words[lane] &&
                      receipt.ordinal == utc_transmit_word_address(profile, start, lane) &&
                      receipt.score >= receipt.cutoff,
                      "Scheduled HF receiver admitted an invalid word, lane or score.");
                ++result.words;
                result.lanes |= 1u << lane;
            } else if (receipt.decision == Decision::complete) {
                check(!closed && result.words == words.size() &&
                      i + part.size() >= 3000 + (words.size() + 1) * profile.block_samples(),
                      "Scheduled HF page did not complete after its physical quiet.");
                ++result.completed;
                closed = true;
            }
        }
    }
    check((!require_complete || result.completed == 1u) && !receiver.processing().input_gaps,
          "Scheduled HF receiver missed required completion or had an input gap.");
    return result;
}

// Native scheduled UTC checks for guarded sections and the actual frequency-grid
// boundary. Paired arms share the planned search and IQ, with only section
// Doppler changed to select the bounded control route.
inline void section_schedule() {
    using namespace std::chrono_literals;
    const datapump::Crypto key = datapump::Crypto::amateur();
    constexpr auto opening_epoch = UtcTime{1798078283776ms};
    constexpr std::array<std::uint16_t, 5> page{713, 82, 1001, 419, 267};
    constexpr std::array<std::uint16_t, 1> grid_word{(371 * 1501 + 239) % 1024};

    for (const int motion : {1, 2}) {
        LinkInputs link{.transmit_dbm=0., .path_loss_db=164., .shift_hz=
                            motion == 1 ? 10'131'200. : 14'085'000.,
                        .baseband_oscillator="crystal", .shift_oscillator="ic-7100",
                        .spread="hf-best"};
        if (motion == 1) link.carrier_slew_hz_per_second = .05;
        else link.receive_tuned_rf_error_hz = 10.9;
        const auto plan = plan_link(link, Profile{.address_mode=AddressMode::utc});
        const auto peer = plan_link(link, Profile{.address_mode=AddressMode::utc});
        const auto& profile = plan.profile;
        const auto& search = peer.search;
        const unsigned seed = motion == 1 ? 1701u : 1501u;
        const std::span<const std::uint16_t> words = motion == 1 ?
            std::span<const std::uint16_t>(page) : std::span<const std::uint16_t>(grid_word);
        check(plan.fits && peer.fits && profile.coded_mfsk && profile.mfsk_looks == 40 &&
              profile.tone_spacing_hz() == 62.5 &&
              profile.mfsk_group(unsigned(words.size()), 0).depth == words.size() &&
              search.clock_trial_ppm == 100.f &&
              profile.copies == (motion == 1 ? 34u : 16u) && search.mfsk_section_looks(profile) == 40,
              "Auto UTC MFSK plan did not select the expected HF section route.");

        const auto start = utc_data_start_at_or_after(opening_epoch + seed * 60s, profile);
        const double cn0 = motion == 1 ? 4. : 10.;
        const auto input = scheduled_input(profile, key, start, words, seed, cn0, motion, true);
        auto control = search;
        control.mfsk_section_doppler_hz = motion == 1 ? 10.f : 1.5f;
        const unsigned expected_control_section = motion == 1 ? 0u : 20u;
        check(control.mfsk_section_looks(profile) == expected_control_section,
              "MFSK section control selected an unexpected coherent window.");
        const auto before = receive_scheduled(peer.profile, control, start, words, input, false);
        const auto after = receive_scheduled(peer.profile, search, start, words, input, true);
        std::cout << "HF scheduled sections mode=" << motion << " seed=" << seed
                  << " control_words=" << before.words << " control_complete=" << before.completed
                  << " sections_words=" << after.words << " sections_complete=" << after.completed << '\n';
        check(after.words == words.size() && after.completed == 1,
              "Section integration lost a scheduled UTC message.");
        const auto empty_start = utc_data_start_at_or_after(opening_epoch + 1601 * 60s, profile);
        const auto noise = scheduled_input(profile, key, empty_start, grid_word, 1601, cn0, motion, false);
        const auto absent = receive_scheduled(peer.profile, search, empty_start, grid_word, noise, false);
        check(!absent.words && !absent.completed, "Scheduled UTC receiver accepted noise");
    }
}

} // namespace hf_trials
