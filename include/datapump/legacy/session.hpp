#pragma once
#include "datapump/audio.hpp"
#include "datapump/legacy/modem.hpp"
#include "datapump/legacy/monitor.hpp"
#include "datapump/receive_tuning.hpp"
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>
#include <stdexcept>
#include "datapump/legacy/auth.hpp"
namespace datapump::legacy {
struct SignedTransmission {
    std::shared_ptr<auth::Keyring> ring;
    std::string signer;
    // Empty for chat, otherwise one independently signed announcement per key.
    std::vector<std::string> public_keys;
};
enum class FtParity { any, even, odd };
// One operator-requested send. Pair the first audio sample's UTC with a monotonic
// deadline at the operator's click, before stopping simplex reception.
struct FtSlot {
    std::chrono::system_clock::time_point utc;
    std::chrono::steady_clock::time_point start;
    static constexpr auto radio_lead=std::chrono::milliseconds(2100);
    // Manual audio needs time to open the output, without the CI-V checks.
    static constexpr auto audio_lead=std::chrono::milliseconds(250);
    static constexpr auto capture_release=std::chrono::milliseconds(150);
    static constexpr auto tolerance=std::chrono::milliseconds(50);
    static std::chrono::milliseconds period(Mode mode) {
        using namespace std::chrono;
        if(!is_ft(mode))throw std::invalid_argument("Expected an FT4 or FT8 slot");
        return mode==Mode::ft8?milliseconds(15000):milliseconds(7500);
    }
    static std::chrono::milliseconds offset(Mode mode) {
        using namespace std::chrono;
        if(!is_ft(mode))throw std::invalid_argument("Expected an FT4 or FT8 slot");
        // FT4's leading ramp occupies a full 48 ms before the first sync symbol.
        return mode==Mode::ft4?milliseconds(452):milliseconds(500);
    }
    static std::chrono::system_clock::time_point boundary_at(Mode mode,std::chrono::system_clock::time_point time) {
        using namespace std::chrono;
        const auto width=period(mode);
        const auto elapsed=floor<milliseconds>(time.time_since_epoch());
        auto index=elapsed/width;
        if(elapsed%width<milliseconds::zero())--index;
        return system_clock::time_point{index*width};
    }
    std::chrono::system_clock::time_point boundary(Mode mode) const {return utc-offset(mode);}
    static FtParity parity(Mode mode,std::chrono::system_clock::time_point boundary) {
        const auto index=boundary_at(mode,boundary).time_since_epoch()/period(mode);
        return index%2==0?FtParity::even:FtParity::odd;
    }
    static std::chrono::system_clock::time_point audio_start(Mode mode,std::chrono::system_clock::time_point earliest) {
        const auto due=boundary_at(mode,earliest)+offset(mode);
        return due<earliest?due+period(mode):due;
    }
    static FtSlot next(Mode mode,std::chrono::system_clock::time_point utc,std::chrono::steady_clock::time_point tick,
                       FtParity wanted=FtParity::any,std::chrono::milliseconds lead=radio_lead) {
        auto start=audio_start(mode,utc+lead+capture_release);
        if(wanted!=FtParity::any&&parity(mode,start-offset(mode))!=wanted)start+=period(mode);
        return {start,tick+std::chrono::duration_cast<std::chrono::steady_clock::duration>(start-utc)};
    }
    bool clock_valid(std::chrono::system_clock::time_point now,std::chrono::steady_clock::time_point tick) const {
        return std::chrono::abs((utc-now)-(start-tick))<=tolerance;
    }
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
    // Optional output interlock, supplied as a complete set. Only an explicit
    // send uses it. Ready follows source validation and opening the device.
    // Finish releases each part on drain, cancellation or failure, including
    // setup failures before ready. An exception prevents draft commitment.
    std::function<bool(std::stop_token)> playback_ready;
    std::function<bool()> playback_heartbeat;
    std::function<void()> playback_finish;
    std::uint32_t minimum_hardware_rate=0;
    std::optional<FtSlot> ft_slot={};
    // Absolute FT tone-zero audio frequencies, uniformly spaced over the
    // waveform from first sample to exclusive end. Direct-radio FT only.
    std::vector<double> ft_tone_hz{};
    // Receive-only calibration. Positive ppm consumes ADC samples faster;
    // positive shift raises audio frequencies. Zero is an exact bypass.
    double rx_sample_ppm=0;
    double rx_shift_hz=0;
    // Extended alternative for time review. With both callbacks installed
    // the caller receives PCM just once, via this more detailed observer.
    Monitor::CaptureObserver capture_observer{};
    // One timestamped 48 kHz input. The selected sideband is the ordinary
    // 8 kHz decoder/waterfall stream. Other channels are receive-only.
    audio::ReceiveTuning satellite_if{};
    std::vector<int> if_offsets{};
    Monitor::IfObserver if_observer{};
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
    // Local decoder time, independent of GUI polling and verification delay.
    std::chrono::sys_seconds received_utc=auth::utc_now();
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
