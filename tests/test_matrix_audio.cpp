#include "datapump/audio.hpp"
#include "datapump/audio_output.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/matrix/radio.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <exception>
#include <iostream>
#include <numbers>
#include <random>
#include <span>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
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
std::atomic<std::uint64_t> monitored_iq_samples{0};
std::atomic<bool> held_tx_observer_entered{false};
std::atomic<bool> held_tx_rendered{false};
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

void require_full_tx_monitor(std::span<const datapump::matrix::CaptureRow> rows,
                             std::size_t produced_pcm) {
    using namespace datapump::matrix;
    constexpr std::size_t pcm_per_iq = audio_rate / sample_rate;
    const auto expected = (produced_pcm + pcm_per_iq - 1) / pcm_per_iq;
    std::size_t observed = 0;
    for (const auto& row : rows) {
        if (row.gap_before || row.first_sample != observed || observed >= expected ||
            row.sample_count != std::min<std::size_t>(cell_samples, expected - observed))
            throw std::runtime_error("Matrix TX observation lost its logical PCM coordinates");
        observed += row.sample_count;
    }
    if (observed != expected)
        throw std::runtime_error("Matrix TX observation did not finish at the produced PCM endpoint");
}

void require_tx_progress(std::span<const std::pair<std::uint64_t, std::uint64_t>> progress,
                         std::uint64_t produced_pcm) {
    if (progress.size() < 2 || progress.front().first != 0 || progress.back().first != produced_pcm)
        throw std::runtime_error("Matrix TX progress missed the actual playback endpoints");
    for (std::size_t i = 0; i < progress.size(); ++i) {
        if (progress[i].second != produced_pcm || (i && progress[i].first <= progress[i - 1].first))
            throw std::runtime_error("Matrix TX progress did not count monotonically against the actual PCM length");
    }
}

void require_playback_gain(float unity_peak, double gain) {
    if (unity_peak <= 0 || std::abs(playback_peak - unity_peak * gain) > 2. / 32767 ||
        transmitted.back() != transmitted[transmitted.size() - 2])
        throw std::runtime_error("Matrix TX volume did not scale device PCM independently of logical PCM");
}
}

namespace datapump::audio {
void playback(std::uint32_t logical_rate, const std::string& device,
              const PlaybackCallback& next, std::stop_token stop,
              StreamFormatCallback on_format, double gain, ChannelMode channels) {
    if (logical_rate != rate) throw datapump::Error("unexpected Matrix playback rate");
    StreamFormat format;
    format.logical_rate = logical_rate;
    format.hardware_rate = logical_rate;
    format.usable_passband_hz = playback_passband;
    if (on_format) on_format(format);
    ++playback_calls;
    std::vector<float> samples(4096);
    std::array<std::int16_t, 4096> pcm{};
    PlaybackOutput output(rate, {}, gain);
    std::vector<float> rendered;
    for (;;) {
        if (stop.stop_requested()) throw datapump::Error("fixture playback cancelled");
        const auto count = next(samples);
        if (!count) break;
        output.pack_s16(std::span(samples).first(count), pcm, 1, channels);
        for (const auto sample : std::span(pcm).first(count))
            playback_peak = std::max(playback_peak, std::abs(sample) / 32767.f);
        rendered.insert(rendered.end(), samples.begin(), samples.begin() + count);
        constexpr std::size_t pcm_per_iq = datapump::matrix::audio_rate / datapump::matrix::sample_rate;
        constexpr std::size_t ahead = 4 * datapump::matrix::cell_samples;
        if (device == "monitored-fixture") {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            while (rendered.size() / pcm_per_iq > monitored_iq_samples.load() + ahead) {
                if (std::chrono::steady_clock::now() >= deadline)
                    throw datapump::Error("Matrix TX scope did not keep up with the paced fixture");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        if (device == "held-monitor-fixture" && rendered.size() / pcm_per_iq >= ahead) {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            while (!held_tx_observer_entered.load()) {
                if (std::chrono::steady_clock::now() >= deadline)
                    throw datapump::Error("Matrix TX did not publish an observation before playback ended");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
    }
    if (device == "held-monitor-fixture") held_tx_rendered.store(true);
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
        playback_peak = 0;
        transmit(profile, key, 0, first_word, "fixture", .7f);
        const auto unity_peak = playback_peak;
        playback_peak = 0;
        transmit(profile, key, 0, first_word, "fixture", .7f, {}, {}, {}, {}, .3);
        require_playback_gain(unity_peak, .3);

        Search search;
        if (search.quiet_slots != default_quiet_slots || default_quiet_slots != 1)
            throw std::runtime_error("Matrix audio receiver did not use the one-slot default");
        search.first_ordinal = 0;
        search.ordinal_count = 4;
        search.carrier_radius_hz = 1.5625f;
        search.compute = Compute::cpu;
        search.keep_detector = false;
        search.spread = false;
        std::vector<std::uint16_t> words;
        std::vector<std::uint64_t> ordinals;
        unsigned closures = 0;
        bool checked_independent_observation = false;
        std::atomic<std::uint64_t> observed_samples{0};
        std::atomic<bool> observation_ordered{true};
        Update update = [&](SessionUpdate result) {
            processed_iq_samples.store(result.processing.received, std::memory_order_relaxed);
            if (!checked_independent_observation && result.processing.received >= sample_rate / 4) {
                // Hold the scorer on its first progress report. Capture must
                // keep publishing full cells while this receiver is held.
                const auto target = result.processing.received + 2 * cell_samples;
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
                while (observed_samples.load() < target && std::chrono::steady_clock::now() < deadline)
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                if (observed_samples.load() < target)
                    throw std::runtime_error("Matrix capture observations stalled behind the receiver");
                checked_independent_observation = true;
            }
            for (const auto& receipt : result.receipts) {
                if (receipt.decision == Decision::data && receipt.payload) {
                    words.push_back(*receipt.payload);
                    ordinals.push_back(receipt.ordinal);
                }
                if (receipt.decision == Decision::complete) ++closures;
            }
        };
        listen(profile, key, search, "fixture", update, {}, {}, [&](CaptureRow row) {
            if (row.gap_before || row.first_sample != observed_samples.load())
                observation_ordered.store(false);
            observed_samples.store(row.first_sample + row.iq.size());
        });
        if (!checked_independent_observation || !observation_ordered.load())
            throw std::runtime_error("Matrix capture observations did not preserve the receiver sample timeline");
        if (words != std::vector<std::uint16_t>{first_word, second_word})
            throw std::runtime_error("audio round-trip did not recover the two expected words");
        if (ordinals != std::vector<std::uint64_t>{0, 3})
            throw std::runtime_error("receiver did not resume at the next unspent public ordinal");
        if (closures != 2)
            throw std::runtime_error("receiver did not close both episodes after scored quiet blocks");

        const std::array message_words{first_word, second_word};
        const auto before_message_tx = playback_calls.load();
        std::vector<CaptureRow> tx_rows;
        std::vector<ScopeTone> tx_tones;
        std::vector<std::pair<std::uint64_t, std::uint64_t>> tx_progress;
        const PlaybackProgress observe_progress = [&](std::uint64_t supplied, std::uint64_t total) {
            tx_progress.emplace_back(supplied, total);
        };
        const Observe observe_tx = [&](CaptureRow row) {
            monitored_iq_samples.store(row.first_sample + row.sample_count);
            tx_rows.push_back(std::move(row));
        };
        const ObserveTone observe_tone = [&](ScopeTone tone) { tx_tones.push_back(std::move(tone)); };
        monitored_iq_samples.store(0);
        transmit(profile, key, 0, message_words, "monitored-fixture", 0.22f, {}, observe_tx, observe_tone, observe_progress);
        const auto first_pcm = modulate_audio(profile, make_schedule(profile, key, 0), first_word, 0.22f);
        const auto second_pcm = modulate_audio(profile, make_schedule(profile, key, 1), second_word, 0.22f);
        const auto& episode = transmitted.back();
        const auto same_waveform = [](float reference,float actual) {return std::abs(reference-actual)<1e-6f;};
        if (playback_calls.load() != before_message_tx + 1 || episode.size() != first_pcm.size() + second_pcm.size() ||
            !std::equal(first_pcm.begin(), first_pcm.end(), episode.begin(),same_waveform) ||
            !std::equal(second_pcm.begin(), second_pcm.end(), episode.begin() + first_pcm.size(),same_waveform))
            throw std::runtime_error("Matrix message TX did not play consecutive ordinal waveforms in one uninterrupted session");
        require_full_tx_monitor(tx_rows, episode.size());
        require_tx_progress(tx_progress, episode.size());
        const auto require_tone = [&](std::size_t word, std::size_t tone) {
            const auto schedule = make_schedule(profile, key, word);
            const auto expected = schedule.tones[tone].position[message_words[word] ^ schedule.word_mask];
            const auto& spectrum = tx_rows[word * profile.tone_count() + tone].power_db;
            if (std::size_t(std::max_element(spectrum.begin(), spectrum.end()) - spectrum.begin()) != expected)
                throw std::runtime_error("Matrix TX scope did not show the emitted word and ordinal tone");
        };
        require_tone(0, profile.tone_count() - 1);
        require_tone(1, 0);
        require_tone(1, profile.tone_count() - 1);
        if (tx_tones.size() != message_words.size() * profile.tone_count())
            throw std::runtime_error("Matrix TX tone projection lost an emitted word or tone");
        constexpr std::array<Sample, 4> phase{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
        for (std::size_t word = 0; word < message_words.size(); ++word) {
            const auto schedule = make_schedule(profile, key, word);
            const auto word_start = word * profile.block_samples();
            // AudioWaveform starts each word at its local carrier origin.
            // The playback monitor translates against a continuous oscillator.
            const double center = grid_center_hz + profile.nominal_shift_hz;
            const auto carrier = Sample(std::polar(.22, -2 * std::numbers::pi * center * word_start / sample_rate));
            for (std::size_t slot = 0; slot < profile.tone_count(); ++slot) {
                const auto& tone = tx_tones[word * profile.tone_count() + slot];
                const auto& scheduled = schedule.tones[slot];
                const auto start = word_start + profile.tone_offset(slot);
                if (tone.slot != slot || tone.position != scheduled.position[message_words[word] ^ schedule.word_mask] ||
                    tone.first_sample != start || tone.end_sample != start + profile.tone_samples() ||
                    !(tone.coherence > .97f) || std::abs(tone.iq[3] - carrier * phase[scheduled.phase_quarters]) > .035f)
                    throw std::runtime_error("Matrix TX tone projection changed the emitted timing, phase or payload");
                const auto expected = std::polar(1.f, tone.expected_phase);
                const auto corrected = std::polar(1.f, tone.phase_correction) * tone.iq[3];
                if (!tone.phase_alignment_verified || std::abs(expected - phase[scheduled.phase_quarters]) > .001f ||
                    std::abs(corrected - .22f * expected) > .035f)
                    throw std::runtime_error("Matrix TX scope retained the word-local carrier in the keyed display frame");
                if (tone.if_timebase.spacing_samples != profile.spacing_interval_samples() ||
                    tone.if_timebase.frequency_hz() != 12.5 || tone.if_sample_stride != 16 ||
                    tone.if_samples.size() != profile.tone_samples() / 16)
                    throw std::runtime_error("Matrix TX scope did not retain samples at the expected physical intervals");
                constexpr auto period = cell_samples / 2;
                for (auto bin = tone.if_samples.size() / 4; bin < 3 * tone.if_samples.size() / 4; ++bin) {
                    const auto center = static_cast<double>(tone.first_sample % period) + tone.if_sample_offset(bin);
                    const auto if_phase = static_cast<float>(2 * std::numbers::pi * center / period);
                    const auto waveform = std::polar(.22f, if_phase) * expected;
                    const auto measured = std::polar(1.f, tone.phase_correction) * tone.if_samples[bin];
                    if (std::abs(measured - waveform) > .035f)
                        throw std::runtime_error("Matrix TX scope did not preserve the waveform in the common-IF keyed frame");
                }
            }
        }

        bool observer_failed = false;
        transmit(profile, key, 0, first_word, "fixture", 0.22f, {}, [&](CaptureRow) {
            observer_failed = true;
            throw std::runtime_error("fixture observer failure");
        });
        if (!observer_failed || transmitted.back().size() != first_pcm.size() ||
            !std::equal(first_pcm.begin(), first_pcm.end(), transmitted.back().begin(), same_waveform))
            throw std::runtime_error("Matrix TX observation failure changed playback");

        tx_rows.clear();
        tx_tones.clear();
        bool observer_stalled_playback = false;
        transmit(profile, key, 0, first_word, "held-monitor-fixture", 0.22f, {}, [&](CaptureRow row) {
            if (!held_tx_observer_entered.exchange(true)) {
                // Leave the observer blocked until the producer has supplied
                // a complete word, forcing the bounded diagnostic queue to drop old PCM.
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
                while (!held_tx_rendered.load() && std::chrono::steady_clock::now() < deadline)
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                observer_stalled_playback = !held_tx_rendered.load();
            }
            tx_rows.push_back(std::move(row));
        }, observe_tone);
        if (observer_stalled_playback || transmitted.back().size() != first_pcm.size() ||
            !std::equal(first_pcm.begin(), first_pcm.end(), transmitted.back().begin(), same_waveform))
            throw std::runtime_error("Matrix TX scope backpressure stalled or changed playback");
        const auto gap = std::find_if(tx_rows.begin(), tx_rows.end(), [](const auto& row) {return row.gap_before;});
        if (gap == tx_rows.end() || gap == tx_rows.begin() || gap->first_sample % cell_samples ||
            gap->first_sample <= (gap - 1)->first_sample + (gap - 1)->sample_count ||
            tx_rows.back().first_sample + tx_rows.back().sample_count != profile.block_samples())
            throw std::runtime_error("Matrix TX scope failed to report its dropped PCM interval on the original timeline");
        const auto gap_begin = (gap - 1)->first_sample + (gap - 1)->sample_count;
        if (tx_tones.empty() || tx_tones.front().first_sample != 0 ||
            tx_tones.back().end_sample != profile.block_samples() ||
            std::ranges::any_of(tx_tones, [&](const auto& tone) {
                return tone.end_sample > gap_begin && tone.first_sample < gap->first_sample;
            }))
            throw std::runtime_error("Matrix TX tone projection crossed a dropped PCM interval");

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
            calibrated.full_scale_peak_fraction > 1 ||
            std::ranges::any_of(transmitted.back(), [](float sample) { return std::abs(sample) > 1.f; }) ||
            playback_calls.load() != previous_playbacks + 1)
            throw std::runtime_error("calibrated Matrix radio transmit did not report or respect its drive");

        const auto calibrated_peak = playback_peak;
        playback_peak = 0;
        RadioDriveReport attenuated;
        transmit(profile, key, 0, first_word, "fixture", RadioPower{}, attenuated, {}, {}, {}, {}, .3);
        require_playback_gain(calibrated_peak, .3);
        if (!attenuated.supported || attenuated.reconstructed_pep_watts != calibrated.reconstructed_pep_watts)
            throw std::runtime_error("Matrix TX volume changed the nominal radio estimate");

        RadioPower near_limit;
        near_limit.calibrated_pep_watts = 2 * calibrated.reconstructed_pep_watts;
        RadioDriveReport boosted;
        bool tx_volume_rejected = false;
        const auto before_boost = playback_calls.load();
        try {
            transmit(profile, key, 0, first_word, "fixture", near_limit, boosted, {}, {}, {}, {}, 1.75);
        } catch (const Error&) {
            tx_volume_rejected = boosted.status.find("TX Volume") != std::string::npos;
        }
        if (!tx_volume_rejected || boosted.supported || playback_calls.load() != before_boost)
            throw std::runtime_error("Matrix opened audio when the selected TX volume exceeded calibrated headroom");

        Profile guarded;
        guarded.position_pool = PositionPool::hf_guarded_128;
        RadioPower guarded_power;
        guarded_power.cover_watts = .0005;
        guarded_power.helper.emplace();
        guarded_power.helper->tail_seconds = .4;
        RadioDriveReport guarded_report;
        tx_rows.clear();
        tx_tones.clear();
        tx_progress.clear();
        monitored_iq_samples.store(0);
        transmit(guarded, key, 0, first_word, "monitored-fixture", guarded_power, guarded_report, {},
                 observe_tx, observe_tone, observe_progress);
        require_full_tx_monitor(tx_rows, transmitted.back().size());
        require_tx_progress(tx_progress, transmitted.back().size());
        if (tx_rows.back().sample_count == cell_samples)
            throw std::runtime_error("Matrix TX scope did not exercise its final partial Helper cell");
        const auto helper_lead = guarded_power.helper->lead_samples();
        if (tx_tones.size() != guarded.tone_count() || tx_tones.front().first_sample != helper_lead ||
            tx_tones.back().end_sample != helper_lead + guarded.block_samples())
            throw std::runtime_error("Matrix calibrated TX tone intervals include Helper lead or tail outside DATA");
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
