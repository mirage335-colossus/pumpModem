#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace datapump::legacy {
enum class Mode {
    olivia4_2000, bpsk31, bpsk125, bpsk63, morse, ft8, ft4, qpsk31,
    olivia8_250, olivia16_1000, olivia32_1000,
    contestia4_125, contestia8_250, contestia16_500, contestia32_1000, contestia64_2000,
    qpsk63, qpsk125
};
// Inspect the operator's draft before framing or signing it.
enum class DistressCall { none, sos, mayday, prosign };
DistressCall distress_call(std::string_view text,Mode mode);
struct Config { Mode mode=Mode::bpsk31; double carrier_hz=1500; unsigned squelch=1; bool historical_search=false; };

// Bounded numeric measurements made only after a successful live FT decode.
// Zero uncertainty marks an unavailable estimate. This structure contains
// no received text or variable-length input.
struct FtxCalibration {
    std::uint32_t station_id=0;
    double start_samples=0,timing_error_samples=0;
    double sample_ppm=0,sample_error_ppm=0;
    double carrier_hz=0,drift_hz_s=0;
    // One-based FT Maidenhead 4-character index (1..32400). Zero means the
    // standard message did not carry a grid. No decoded text is stored.
    std::uint16_t grid4=0;
    // Refined midpoint carrier uncertainty in Hz. Zero means unavailable.
    double carrier_error_hz=0;
    // The decoded sender used an extended callsign or non-standard message
    // type. The numeric station ID remains useful to existing calibration,
    // but must not receive compiled-catalog location preference.
    bool catalog_ineligible=false;
    // Same opaque diversity hint as a fitted satellite burst. Zero when
    // no explicit standard sender is available. Not authentication.
    std::uint32_t satellite_caller=0;
};
inline constexpr std::uint32_t sample_rate=8000;
inline constexpr std::size_t text_byte_limit=32768;
// The session adds three leading LF bytes and one trailing LF to a full draft.
// This codec-only allowance does not increase the submitted draft limit.
inline constexpr std::size_t encoded_text_byte_limit=text_byte_limit+4;
constexpr bool is_ft(Mode mode) {return mode==Mode::ft8||mode==Mode::ft4;}
constexpr bool is_qpsk(Mode mode) {
    return mode==Mode::qpsk31||mode==Mode::qpsk63||mode==Mode::qpsk125;
}
constexpr bool is_psk(Mode mode) {
    return is_qpsk(mode)||mode==Mode::bpsk31||mode==Mode::bpsk63||mode==Mode::bpsk125;
}
constexpr double psk_baud(Mode mode) {
    if(mode==Mode::bpsk31||mode==Mode::qpsk31)return 31.25;
    if(mode==Mode::bpsk63||mode==Mode::qpsk63)return 62.5;
    return mode==Mode::bpsk125||mode==Mode::qpsk125?125.:0.;
}
constexpr bool is_olivia(Mode mode) {
    return mode==Mode::olivia4_2000||mode==Mode::olivia8_250||
           mode==Mode::olivia16_1000||mode==Mode::olivia32_1000;
}
constexpr bool is_contestia(Mode mode) {
    return mode==Mode::contestia4_125||mode==Mode::contestia8_250||
           mode==Mode::contestia16_500||mode==Mode::contestia32_1000||mode==Mode::contestia64_2000;
}
constexpr bool is_mfsk(Mode mode) {return is_olivia(mode)||is_contestia(mode);}
constexpr unsigned mfsk_tones(Mode mode) {
    switch(mode) {
    case Mode::olivia4_2000:case Mode::contestia4_125:return 4;
    case Mode::olivia8_250:case Mode::contestia8_250:return 8;
    case Mode::olivia16_1000:case Mode::contestia16_500:return 16;
    case Mode::olivia32_1000:case Mode::contestia32_1000:return 32;
    case Mode::contestia64_2000:return 64;
    default:return 0;
    }
}
constexpr unsigned mfsk_bandwidth(Mode mode) {
    if(is_contestia(mode))return mfsk_tones(mode)*125/4;
    if(mode==Mode::olivia4_2000)return 2000;
    if(mode==Mode::olivia8_250)return 250;
    return is_olivia(mode)?1000:0;
}
constexpr bool carries_signed_text(Mode mode) {
    return is_olivia(mode)||is_psk(mode);
}
// Duration of a prepared, on-air message (including any session separators).
std::uint64_t transmit_samples(Config,std::string_view);
double upper_edge_hz(const Config&);
void validate(const Config&);
// Optional absolute FT tone-zero frequencies at uniform times spanning the
// complete waveform, including its exclusive end. Empty uses the fixed dial.
void validate_ft_tones(Config,std::span<const double>);
std::string_view mode_name(Mode);
// Character callback fires only when that character's waveform has been emitted.
using TextCallback=std::function<void(std::string_view)>;
class Transmitter {
public:
    Transmitter(Config,std::string,TextCallback sent={},std::span<const double> ft_tone_hz={});
    ~Transmitter();
    Transmitter(const Transmitter&)=delete;
    Transmitter& operator=(const Transmitter&)=delete;
    std::size_t read(std::span<float>);
private: struct Impl;std::unique_ptr<Impl> impl_;
};
// Blind MFSK discovery confirms a second consecutive Walsh block before
// publishing the first. Shorter Contestia blocks need this even when tuned.
enum class Acquisition { tuned, discovery };
struct MorseObservation {
    // Original end of the mark, in input samples since construction/reset.
    // Supported indicates corroborated mark and gap timing. An
    // isolated tone cannot establish dot versus dash without a speed prior.
    std::uint64_t sample_end=0;
    bool supported=false;
    // After push(), the selected clock has measured an uninterrupted
    // word gap after this character. No subsequent mark is required.
    bool word_gap=false;
};
class Receiver {
public:
    Receiver(Config,TextCallback,Acquisition=Acquisition::tuned);
    ~Receiver();
    Receiver(const Receiver&)=delete;
    Receiver& operator=(const Receiver&)=delete;
    void push(std::span<const float>);
    // Available during a Morse text callback and after push(). Empty for other modes.
    MorseObservation morse_observation() const;
    void reset();
private: struct Impl;std::unique_ptr<Impl> impl_;
};
namespace detail {
char morse_letter(std::string_view);
std::string_view morse_code(char letter);
std::uint64_t psk_samples(Config,std::string_view);
class WaveTransmitter {public:virtual ~WaveTransmitter()=default;virtual std::size_t read(std::span<float>)=0;};
class WaveReceiver {
public:
    virtual ~WaveReceiver()=default;
    virtual void push(std::span<const float>)=0;
    virtual MorseObservation morse_observation() const {return {};}
};
std::unique_ptr<WaveTransmitter> morse_transmitter(Config,std::string,TextCallback);
std::unique_ptr<WaveReceiver> morse_receiver(Config,TextCallback);
std::unique_ptr<WaveTransmitter> ftx_transmitter(Config,std::string,TextCallback,std::span<const double> ft_tone_hz={});
std::unique_ptr<WaveReceiver> ftx_receiver(Config,TextCallback);
std::unique_ptr<WaveTransmitter> psk_transmitter(Config,std::string,TextCallback);
std::unique_ptr<WaveReceiver> psk_receiver(Config,TextCallback);
std::unique_ptr<WaveTransmitter> olivia_transmitter(Config,std::string,TextCallback);
std::unique_ptr<WaveReceiver> olivia_receiver(Config,TextCallback,Acquisition=Acquisition::tuned);
}
}
