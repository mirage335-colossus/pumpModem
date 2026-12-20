#pragma once
#include "datapump/audio.hpp"
#include "datapump/legacy/modem.hpp"
#include "datapump/legacy/monitor.hpp"
#include <memory>
#include <optional>
#include "datapump/legacy/auth.hpp"
namespace datapump::legacy {
struct SignedTransmission {
    std::shared_ptr<auth::Keyring> ring;
    std::string signer;
    // Empty for chat, otherwise one independently signed announcement per key.
    std::vector<std::string> public_keys;
};
struct Settings {
    Config config;
    std::string device="default";
    bool mono=true;
    audio::ChannelMode channel_mode=audio::ChannelMode::left_mono;
    double transmit_gain=1.0;
    bool exclusive=false;
    // Configured only by the interactive host. The observer borrows logical
    // PCM, including capture segment boundaries, never TX or entropy audio.
    audio::CaptureMonitor observer;
    SignedTransmission signing;
    // Optional dated alternative for PCM, preserving observer for boundaries.
    Monitor::TimedObserver timed_observer;
};
struct TextEvent {
    std::uint64_t serial=0;
    bool transmitted=false;
    std::string text,key;
    // A local receive record can be observed incrementally while other
    // carriers are also active. Zero denotes ordinary chronological text.
    std::uint64_t record=0;
    // End of the block supplied to the tuned decoder, on the same
    // continuous 8 kHz clock as the spectrum. Zero denotes no sample date.
    std::uint64_t sample_end=0;
    // Locally measured pattern, supplied by the monitor for presentation.
    // No received text or key contributes to a distress label.
    std::optional<SosMatch> sos={};
};
struct Snapshot {
    bool active=false,listening=false,transmitting=false;
    // TX echoes and genuine RX records can share one continuous input segment.
    bool live_loopback=false;
    std::uint64_t revision=0,transmission=0,audio_revision=0;
    // Only original draft bytes count toward removal, never framing or FEC.
    // Committed after successful playback/drain.
    // The hardware API does not acknowledge individual characters; failures
    // retain the entire draft.
    std::size_t sent_bytes=0;
    std::uint64_t tx_samples=0,generated_samples=0;
    std::size_t tx_part=0,tx_parts=0;
    std::string status="Legacy modem ready",error;
    // Chronological, independently numbered events; oldest text is dropped at
    // 64 KiB. A serial gap also indicates interrupted input. All TX echoes
    // generated characters. Only a drained signed send adds a keyed summary.
    std::vector<TextEvent> events;
    std::vector<float> recent_samples;
    std::uint64_t audio_segment=0,sample_end=0;
};
// Simplex direction changes require a stopped session. Only an explicit live
// loopback can play over an existing capture, which remains the sole RX source.
// Signed chat and key announcements remain public. There is no encryption.
class Session {
public:
    Session();~Session();
    Session(const Session&)=delete;Session& operator=(const Session&)=delete;
    void configure(const Settings&);
    void listen();
    void transmit_text(const std::string&);
    void test_loopback_text(const Settings& output,const std::string& text);
    void cancel();
    Snapshot poll() const;
    // Single interactive consumer. Transfer accumulated text events once,
    // preserving the current status, audio samples and event serial sequence.
    Snapshot take_snapshot();
    bool active() const;
    void close();
    bool ready_to_close() const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
