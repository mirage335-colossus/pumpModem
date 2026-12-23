#pragma once

#include "datapump/audio.hpp"
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::legacy {
struct MorseAlphabetWindow {
    unsigned wpm;
    std::uint64_t begin,end;
};
struct MorseAlphabet {
    std::vector<float> pcm;
    std::vector<MorseAlphabetWindow> windows;
};
// Character boundaries are measured in 8 kHz samples from the first mark.
// A space spans the word gap between its neighboring characters.
struct MorsePassage {
    struct Span { std::uint64_t begin,end; };
    std::string text;
    std::vector<Span> spans;
    std::uint64_t samples=0,dot_samples=0;
};
struct MorseSendingReport {
    bool active=false,passed=false,interrupted=false;
    unsigned target_wpm=0,errors=0;
    double wpm=0;
    std::uint64_t elapsed_samples=0,clean_samples=0;
    std::size_t next=0; // Next non-space character of the normalized passage.
};
// Render the same 8 kHz sidetone sequence used by start_alphabet, including
// its leading, inter-rate and trailing quiet. Zero WPM selects all rates.
// Cancellation returns an empty result.
MorseAlphabet render_morse_alphabet(unsigned wpm,double tone_hz,std::stop_token stop={});
inline constexpr std::array<unsigned,15> morse_practice_rates{5,8,10,12,15,18,20,22,25,30,35,40,45,50,60};
enum class MorseKeyer { classic, single, iambic_a, iambic_b, ultimatic, bug, sideswiper };
// Local Morse practice. Call the control methods from one UI owner.
// Audio output is local sidetone. No radio control is performed.
class MorsePractice {
public:
    using Clock=std::chrono::steady_clock;
    // A single producer supplies 8 kHz PCM and the time just past its last
    // sample. Empty PCM with rate 8000 starts a segment, and rate 0 ends it.
    // The callback must be nonblocking and safe on the playback thread.
    using Observer=std::function<void(std::span<const float>,std::uint32_t,Clock::time_point)>;
    MorsePractice();
    ~MorsePractice();
    MorsePractice(const MorsePractice&)=delete;
    MorsePractice& operator=(const MorsePractice&)=delete;
    // 5–60 WPM and 300–1200 Hz. Changing settings releases an active key.
    void configure(unsigned wpm,double tone_hz);
    // Learn straight-key timing from the operator. Generated elements start
    // at 15 WPM until a speed has been learned.
    void configure_auto(double tone_hz);
    // Returns zero while acquiring timing or when a fixed speed is selected.
    double estimated_wpm() const;
    // Classic sends one element per tap. In other modes pass both edges of
    // each paddle. The renderer times repeats independently of UI polling.
    void select_keyer(MorseKeyer keyer);
    void paddle(bool dash,bool down,Clock::time_point now=Clock::now());
    bool paddles_active() const;
    void key(bool down,Clock::time_point now=Clock::now());
    // Begin a continuous inverted-key mark. Release it with key(false), or
    // cancel it. Regular tick calls renew its stuck-key watchdog.
    void begin_inverted_mark(Clock::time_point now=Clock::now());
    void tick(Clock::time_point now=Clock::now());
    // Enter one explicit element, useful for dot/dash keyboard buttons.
    void element(bool dash,Clock::time_point now=Clock::now());
    // Local examples use the same marks for the as-you-type preview and the
    // timed keyer. A space divides letters and " / " divides words.
    static constexpr std::size_t example_limit=4096;
    static std::string preview(std::string_view text);
    // Uses the current effective speed, including Auto's learned/fallback WPM.
    MorsePassage passage(std::string_view text) const;
    // Uses a fixed 5–60 WPM speed.
    static MorsePassage passage_at(std::string_view text,unsigned wpm);
    // Local sending exercise. Score the emitted key envelope, including
    // automatic paddle timing and manually spaced letters and words.
    void start_sending_check(std::string_view text,Clock::time_point now=Clock::now());
    void stop_sending_check();
    MorseSendingReport sending_check() const;
    void play_example(std::string_view text,Clock::time_point now=Clock::now());
    bool example_active() const;
    void stop_example();
    // Cancel an unfinished character without erasing completed practice text.
    void cancel_key();
    void clear();
    // Set or remove the observer while playback is stopped. Silent practice
    // advances on key/element/tick calls, and includes the gaps between marks.
    // Changing the observer ends any preceding segment.
    void observe(Observer observer,Clock::time_point now=Clock::now());
    std::string text() const;
    std::string marks() const;
    bool down() const;
    void start_audio(std::string device,audio::ChannelMode channels=audio::ChannelMode::left_mono);
    // Play A–Z through the pulse renderer and local sidetone. Zero runs all
    // rates in order. The configured pitch is retained. Stop with stop_audio.
    void start_alphabet(std::string device,unsigned wpm,audio::ChannelMode channels=audio::ChannelMode::left_mono);
    // Sample offsets at 8 kHz, from the start of the rendered alphabet.
    // The span remains valid until the next start_alphabet call.
    std::span<const MorseAlphabetWindow> alphabet_windows() const;
    // Nominal steady-clock time of sample zero on the playback callback.
    // Empty until playback starts, and retained after playback stops.
    std::optional<Clock::time_point> alphabet_origin() const;
    // Safe to read while playback is running or after it has stopped.
    std::string alphabet_status() const;
    void stop_audio();
    bool audio_active() const;
    std::string error() const;
private:
    friend MorseAlphabet render_morse_alphabet(unsigned,double,std::stop_token);
    void start_playback(std::string device,bool alphabet,audio::ChannelMode channels);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
