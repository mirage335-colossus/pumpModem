#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace datapump::legacy {
enum class Mode { olivia4_2000, bpsk31, bpsk125, bpsk63, morse, ft8, ft4, qpsk31 };
struct Config { Mode mode=Mode::bpsk31; double carrier_hz=1500; unsigned squelch=1; bool historical_search=false; };
inline constexpr std::uint32_t sample_rate=8000;
inline constexpr std::size_t text_byte_limit=32768;
// The session adds three leading LF bytes and one trailing LF to a full draft.
// This codec-only allowance does not increase the submitted draft limit.
inline constexpr std::size_t encoded_text_byte_limit=text_byte_limit+4;
constexpr bool is_ft(Mode mode) {return mode==Mode::ft8||mode==Mode::ft4;}
constexpr bool carries_signed_text(Mode mode) {
    return mode==Mode::olivia4_2000||mode==Mode::bpsk31||mode==Mode::qpsk31||mode==Mode::bpsk63||mode==Mode::bpsk125;
}
double upper_edge_hz(const Config&);
void validate(const Config&);
std::string_view mode_name(Mode);
// Character callback fires only when that character's waveform has been emitted.
using TextCallback=std::function<void(std::string_view)>;
class Transmitter {
public:
    Transmitter(Config,std::string,TextCallback sent={});
    ~Transmitter();
    Transmitter(const Transmitter&)=delete;
    Transmitter& operator=(const Transmitter&)=delete;
    std::size_t read(std::span<float>);
private: struct Impl;std::unique_ptr<Impl> impl_;
};
class Receiver {
public:
    Receiver(Config,TextCallback);
    ~Receiver();
    Receiver(const Receiver&)=delete;
    Receiver& operator=(const Receiver&)=delete;
    void push(std::span<const float>);
    void reset();
private: struct Impl;std::unique_ptr<Impl> impl_;
};
namespace detail {
class WaveTransmitter {public:virtual ~WaveTransmitter()=default;virtual std::size_t read(std::span<float>)=0;};
class WaveReceiver {public:virtual ~WaveReceiver()=default;virtual void push(std::span<const float>)=0;};
std::unique_ptr<WaveTransmitter> morse_transmitter(Config,std::string,TextCallback);
std::unique_ptr<WaveReceiver> morse_receiver(Config,TextCallback);
std::unique_ptr<WaveTransmitter> ftx_transmitter(Config,std::string,TextCallback);
std::unique_ptr<WaveReceiver> ftx_receiver(Config,TextCallback);
std::unique_ptr<WaveTransmitter> psk_transmitter(Config,std::string,TextCallback);
std::unique_ptr<WaveReceiver> psk_receiver(Config,TextCallback);
std::unique_ptr<WaveTransmitter> olivia_transmitter(Config,std::string,TextCallback);
std::unique_ptr<WaveReceiver> olivia_receiver(Config,TextCallback);
}
}
