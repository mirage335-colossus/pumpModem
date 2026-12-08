#include "datapump/audio.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/matrix/radio.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <exception>
#include <iostream>
#include <random>
#include <span>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace {
std::vector<std::vector<float>> transmitted;
std::vector<float> captured;
double playback_passband = 24000;
double capture_passband = 4000;
std::atomic<unsigned> captures_started{0};
std::atomic<unsigned> playback_calls{0};
float playback_peak = 0;
std::atomic<std::uint64_t> processed_iq_samples{0};
constexpr std::uint32_t rate = 48000;

void append_quiet(std::vector<float>& pcm, std::size_t samples) {
    pcm.resize(pcm.size() + samples, 0.f);
}

std::vector<float> make_capture() {
    if (transmitted.size() != 2) throw std::runtime_error("expected two Matrix transmit calls");
    const std::size_t block_audio = datapump::matrix::Profile{.copies = 1}.block_samples() * 15;
    std::vector<float> result;
    // 137 audio samples is 9 + 2/15 Matrix input samples. The second episode
    // follows closure after a 713-sample extra gap, which is not a slot multiple.
    append_quiet(result, 137);
    result.insert(result.end(), transmitted[0].begin(), transmitted[0].end());
    append_quiet(result, 2 * block_audio + 713);
    result.insert(result.end(), transmitted[1].begin(), transmitted[1].end());
    // Finish observing both quiet blocks, the receiver's latest tracking
    // aperture and the audio converter's right-hand support.
    append_quiet(result, 2 * block_audio + rate / 3);

    std::mt19937 generator(0x4d617472);
    std::normal_distribution<float> noise(0.f, 0.0012f);
    for (auto& sample : result) sample += noise(generator);
    return result;
}
}

namespace datapump::audio {
void playback(std::uint32_t logical_rate, const std::string&,
              const PlaybackCallback& next, std::stop_token stop,
              StreamFormatCallback on_format, ChannelMode) {
    if (logical_rate != rate) throw datapump::Error("unexpected Matrix playback rate");
    StreamFormat format;
    format.logical_rate = logical_rate;
    format.hardware_rate = logical_rate;
    format.usable_passband_hz = playback_passband;
    if (on_format) on_format(format);
    ++playback_calls;
    std::vector<float> samples(4096);
    std::vector<float> rendered;
    for (;;) {
        if (stop.stop_requested()) throw datapump::Error("fixture playback cancelled");
        const auto count = next(samples);
        if (!count) break;
        rendered.insert(rendered.end(), samples.begin(), samples.begin() + count);
    }
    for (const auto sample : rendered) playback_peak = std::max(playback_peak, std::abs(sample));
    transmitted.push_back(std::move(rendered));
}

void capture(std::uint32_t logical_rate, const std::string&,
             const CaptureCallback& on_chunk, std::stop_token stop,
             StreamFormatCallback on_format, Options) {
    ++captures_started;
    if (logical_rate != rate) throw datapump::Error("unexpected Matrix capture rate");
    StreamFormat format;
    format.logical_rate = logical_rate;
    format.hardware_rate = logical_rate;
    format.usable_passband_hz = capture_passband;
    if (on_format) on_format(format);
    std::size_t cursor = 0;
    constexpr std::size_t chunk_size = rate / 20;
    while (cursor < captured.size()) {
        if (stop.stop_requested()) throw datapump::Error("fixture capture cancelled");
        const auto count = std::min(chunk_size, captured.size() - cursor);
        const auto capture_end_iq = (cursor + count) / 15;
        const auto pacing_deadline = std::chrono::steady_clock::now() + std::chrono::minutes(3);
        while (capture_end_iq > processed_iq_samples.load(std::memory_order_relaxed) + 3200) {
            if (stop.stop_requested()) throw datapump::Error("fixture capture cancelled");
            if (std::chrono::steady_clock::now() >= pacing_deadline)
                throw datapump::Error("Matrix receiver did not keep up with the bounded fixture source");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (!on_chunk(std::span(captured).subspan(cursor, count))) return;
        cursor += count;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
}

int main() {
    using namespace datapump;
    using namespace datapump::matrix;
    try {
        transmitted.clear();
        Profile profile;
        profile.copies = 1;
        profile.nominal_shift_hz = 10;
        const auto key = Crypto::amateur();
        constexpr std::uint16_t first_word = 0x02a5;
        constexpr std::uint16_t second_word = 0x0319;
        transmit(profile, key, 0, first_word, "fixture", 0.22f);
        transmit(profile, key, 3, second_word, "fixture", 0.22f);
        captured = make_capture();

        Search search;
        search.first_ordinal = 0;
        search.ordinal_count = 4;
        search.carrier_radius_hz = 1.5625f;
        search.compute = Compute::cpu;
        search.keep_detector = false;
        search.spread = false;
        std::vector<std::uint16_t> words;
        std::vector<std::uint64_t> ordinals;
        unsigned closures = 0;
        Update update = [&](SessionUpdate result) {
            processed_iq_samples.store(result.processing.received, std::memory_order_relaxed);
            for (const auto& receipt : result.receipts) {
                if (receipt.decision == Decision::data && receipt.payload) {
                    words.push_back(*receipt.payload);
                    ordinals.push_back(receipt.ordinal);
                }
                if (receipt.decision == Decision::complete) ++closures;
            }
        };
        listen(profile, key, search, "fixture", update);
        if (words != std::vector<std::uint16_t>{first_word, second_word})
            throw std::runtime_error("audio round-trip did not recover the two expected words");
        if (ordinals != std::vector<std::uint64_t>{0, 3})
            throw std::runtime_error("receiver did not resume at the next unspent public ordinal");
        if (closures != 2)
            throw std::runtime_error("receiver did not close both episodes after scored quiet blocks");

        const auto previous_captures = captures_started.load();
        capture_passband = 2000;
        bool rejected = false;
        try {
            listen(profile, key, search, "fixture", {});
        } catch (const Error&) {
            rejected = true;
        }
        capture_passband = 4000;
        if (!rejected || captures_started.load() != previous_captures + 1)
            throw std::runtime_error("unsupported negotiated Matrix passband was accepted");

        const auto previous_playbacks = playback_calls.load();
        RadioDriveReport insufficient;
        bool headroom_rejected = false;
        try {
            transmit(profile, key, 0, first_word, "fixture",
                     RadioPower{.fsk_watts = 0.001, .cover_watts = 0,
                                .calibrated_pep_watts = 1.e-7},
                     insufficient);
        } catch (const Error&) {
            headroom_rejected = true;
        }
        if (!headroom_rejected || insufficient.supported ||
            insufficient.reconstructed_pep_watts <= insufficient.calibrated_pep_watts ||
            playback_calls.load() != previous_playbacks)
            throw std::runtime_error("Matrix radio transmit failed to reject insufficient calibrated headroom");

        RadioDriveReport unsupported_cover;
        bool cover_rejected = false;
        try {
            transmit(profile, key, 0, first_word, "fixture",
                     RadioPower{.fsk_watts = 0.001, .cover_watts = 0.017,
                                .calibrated_pep_watts = 100},
                     unsupported_cover);
        } catch (const Error&) {
            cover_rejected = true;
        }
        if (!cover_rejected || unsupported_cover.supported ||
            unsupported_cover.status.empty() || playback_calls.load() != previous_playbacks)
            throw std::runtime_error("Matrix radio transmit did not report unsupported cover ratio");

        RadioDriveReport calibrated;
        playback_peak = 0;
        transmit(profile, key, 0, first_word, "fixture", RadioPower{}, calibrated);
        if (!calibrated.supported || calibrated.reconstructed_pep_watts <= 0 ||
            calibrated.sampled_peak_watts <= 0 || calibrated.composite_mean_watts <= 0 ||
            calibrated.full_scale_peak_fraction <= 0 ||
            calibrated.full_scale_peak_fraction > 1 || playback_peak > 1.f ||
            playback_calls.load() != previous_playbacks + 1)
            throw std::runtime_error("calibrated Matrix radio transmit did not report or respect its drive");

        Profile guarded;
        guarded.position_pool = PositionPool::hf_guarded_128;
        RadioPower guarded_power;
        guarded_power.cover_watts = .0005;
        guarded_power.helper.emplace();
        guarded_power.helper->tail_seconds = .4;
        RadioDriveReport guarded_report;
        transmit(guarded, key, 0, first_word, "fixture", guarded_power, guarded_report);
        if (!guarded_report.supported || !guarded_report.helper_mean_watts ||
            *guarded_report.helper_mean_watts <= guarded_power.fsk_watts || !guarded_report.helper_stray_db ||
            *guarded_report.helper_stray_db > guarded_power.helper_stray_limit_db)
            throw std::runtime_error("calibrated Matrix Helper did not respect the modeled protected band");

        const auto before_excess_stray = playback_calls.load();
        guarded_power.helper_stray_limit_db = -180;
        RadioDriveReport excess_stray;
        bool stray_rejected = false;
        try {
            transmit(guarded, key, 0, first_word, "fixture", guarded_power, excess_stray);
        } catch (const Error&) {
            stray_rejected = true;
        }
        if (!stray_rejected || !excess_stray.helper_stray_db || excess_stray.supported ||
            playback_calls.load() != before_excess_stray)
            throw std::runtime_error("Matrix opened playback before rejecting excess Helper stray power");

        std::cout << "Matrix audio round-trip and RX passband admission passed on fixture provider.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Matrix audio fixture failed: " << error.what() << '\n';
        return 1;
    }
}
