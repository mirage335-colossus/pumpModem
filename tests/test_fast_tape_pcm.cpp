#include "fast_test_key.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace datapump;
using namespace datapump::fast;

namespace {
constexpr std::uint64_t recorded_utc = 1577836951;
const Bytes source{'A','u','t','h','e','n','t','i','c','a','t','e','d',' ','t','a','p','e',' ','P','C','M'};

void check(bool pass, std::string_view reason) {
    if (!pass) throw std::runtime_error(std::string(reason));
}

struct Recording {
    std::vector<float> pcm;
    std::uint64_t first_sample;
    std::uint64_t waveform_end;
};

Recording record(const Profile& profile, const Crypto& key) {
    auto codec = fast::testing::deterministic_encoder(profile, key, byte_source(source), 41);
    WaveformSettings mark;
    mark.key = key;
    mark.epoch = recorded_utc;
    mark.mark_tape = true;
    Transmitter transmitter(profile, [&](auto out) { return codec.next_interval(out); }, {}, mark);
    const auto first = profile.sample_rate / 5 + 79;
    Recording result{std::vector<float>(first), first, 0};
    std::array<float, 4096> block;
    while (const auto count = transmitter.read(block))
        result.pcm.insert(result.pcm.end(), block.begin(), block.begin() + count);
    result.waveform_end = result.pcm.size();
    check(transmitter.finished() && transmitter.waveform_epoch() == recorded_utc &&
          transmitter.samples_generated() == result.waveform_end - first &&
          transmitter.samples_generated() ==
              tape_mark_samples(profile) + transmission_samples(profile, codec.intervals_emitted()),
          "Marked transmitter emitted the wrong nominal sample count");
    result.pcm.resize(result.pcm.size() + end_silence_samples(profile));
    return result;
}

void play(const Recording& recording, std::uint32_t wire_rate, std::uint32_t capture_rate,
          Receiver& receiver) {
    const auto total = (recording.pcm.size() * std::uint64_t{capture_rate} + wire_rate - 1) / wire_rate;
    std::array<float, 3901> block;
    for (std::uint64_t delivered = 0; delivered < total;) {
        const auto count = std::min<std::uint64_t>(total - delivered, block.size());
        for (std::size_t i = 0; i < count; ++i) {
            // Sample the recorded signal on the synthetic capture clock before
            // it reaches the receiver's raw-PCM input.
            const auto coordinate = (delivered + i) * wire_rate;
            const auto index = coordinate / capture_rate;
            const auto next = index + 1 < recording.pcm.size() ? recording.pcm[index + 1] : 0.F;
            block[i] = std::lerp(recording.pcm[index], next,
                                 static_cast<float>(coordinate % capture_rate) / capture_rate);
        }
        const auto consumed = receiver.consume(std::span(block).first(count));
        delivered += consumed;
        if (receiver.progress().physical_complete || !receiver.progress().failure.empty()) break;
        check(consumed > 0, "Marked receiver stalled before physical completion");
    }
    receiver.finish();
}

void receive(const Profile& profile, const Crypto& key, const Recording& recording,
             std::optional<NativeReceiverInput> native, std::optional<std::uint64_t> remembered = {}) {
    const auto capture_rate = native ? native->transport.raw_rate : profile.sample_rate;
    StreamDecoder codec(profile, key);
    WaveformSettings mark;
    mark.key = key;
    mark.epoch = remembered;
    mark.mark_tape = true;
    Receiver receiver(profile, IntervalSink([&](auto soft) { codec.push_interval(soft); }),
                      {}, {}, native, ReceiverInputModel::unknown, mark);
    check(receiver.input_sample_rate() == capture_rate, "Tape wrapper changed the active capture rate");
    play(recording, profile.sample_rate, capture_rate, receiver);
    const auto progress = receiver.progress();
    codec.finish(progress.physical_complete);
    const auto decoded = codec.snapshot();
    const auto result = codec.result();
    if (remembered && *remembered != recorded_utc) {
        check(!progress.marked_tape_epoch && !progress.acquired && !progress.physical_complete &&
              progress.intervals == 0 && !decoded.complete && !decoded.authenticated && !result,
              "Marked receiver accepted a recording with a mismatched remembered UTC");
        return;
    }
    if (progress.marked_tape_epoch != recorded_utc || !progress.acquired || !progress.physical_complete ||
        !decoded.complete || !decoded.authenticated || !result || !result->authenticated() ||
        !std::ranges::equal(result->bytes(), source))
        throw std::runtime_error("Marked PCM failed at " + std::to_string(capture_rate) + " Hz: marked " +
            std::to_string(progress.marked_tape_epoch.value_or(0)) + ", intervals " +
            std::to_string(progress.intervals) + ", " + std::string(progress.failure) + ", " + decoded.status);
    const auto tick = receiver.physical_completion_input_tick();
    const auto waveform_end = recording.waveform_end * capture_rate / profile.sample_rate;
    const auto mark_end = (recording.first_sample + tape_mark_samples(profile)) * capture_rate / profile.sample_rate;
    check(tick && *tick > mark_end && *tick <= waveform_end + 2ULL * capture_rate,
          "Marked receiver reported terminal completion outside its capture clock");
}
}

int main() try {
    const auto key = fast_test::sequence_key();
    auto active_fsk = capacity_profile(Channel::acoustic_short);
    apply_fsk_mode(active_fsk, "4-31.25spacing_31.25rate-FSK");
    check(active_fsk.sample_rate == 48000, "FSK tape fixture requires a 48 kHz nominal waveform");
    const auto recording = record(active_fsk, key);
    for (const auto rate : {44100U, 96000U}) {
        receive(active_fsk, key, recording,
                NativeReceiverInput{{audio::CaptureTransportKind::fixed_nominal_audio, rate, rate}});
        std::cout << "Authenticated marked active FSK at " << rate << " Hz native capture\n";
    }

    const auto cable = capacity_profile(Channel::wire);
    check(cable.modulation == ModulationFamily::qam && !cable.acoustic_ofdm, "Expected a single-carrier QAM fixture");
    receive(cable, key, record(cable, key), {});

    const auto ofdm = resolve_snr_preset(Channel::acoustic_short, 22.).profile;
    check(ofdm.acoustic_ofdm, "Expected an OFDM fixture");
    const auto ofdm_recording = record(ofdm, key);
    receive(ofdm, key, ofdm_recording, {});
    receive(ofdm, key, ofdm_recording, {}, recorded_utc + 1);
    std::cout << "Authenticated nominal QAM and OFDM tape handoffs, and rejected a wrong remembered UTC\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
