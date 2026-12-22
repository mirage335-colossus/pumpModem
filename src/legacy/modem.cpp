#include "datapump/legacy/modem.hpp"
#include <cmath>
#include <stdexcept>
namespace datapump::legacy {
namespace {
double lower_margin(Mode mode) {
    switch(mode) {
    case Mode::bpsk31:case Mode::qpsk31:return 62.5;
    case Mode::bpsk63:case Mode::qpsk63:return 125;
    case Mode::bpsk125:case Mode::qpsk125:return 250;
    case Mode::morse:return 150;
    case Mode::ft8:case Mode::ft4:return 50;
    default:if(is_mfsk(mode))return mfsk_bandwidth(mode)/2.;
    }
    throw std::invalid_argument("Unknown Legacy modulation");
}
}
double upper_edge_hz(const Config& c) {
    // FT frequencies denote the lowest tone, unlike the centered chat modes.
    return c.carrier_hz+(c.mode==Mode::ft8?50.:c.mode==Mode::ft4?84.:lower_margin(c.mode));
}
void validate(const Config& c) {
    if(c.squelch>2)throw std::invalid_argument("Unknown Legacy squelch level");
    if(!std::isfinite(c.carrier_hz)||c.carrier_hz<lower_margin(c.mode)||upper_edge_hz(c)>3900)
        throw std::invalid_argument("Carrier must keep the Legacy signal between 0 and 3900 Hz");
}
void validate_ft_tones(Config c,std::span<const double> tones) {
    if(tones.empty())return;
    if(!is_ft(c.mode)||tones.size()<2||tones.size()>513)
        throw std::invalid_argument("FT tone path needs 2 to 513 frequencies for FT4 or FT8");
    for(const auto hz:tones) {
        c.carrier_hz=hz;
        validate(c);
    }
}
std::string_view mode_name(Mode mode) {
    switch(mode) {
    case Mode::olivia4_2000:return "Olivia-4/2k";
    case Mode::olivia8_250:return "Olivia 8/250";
    case Mode::olivia16_1000:return "Olivia 16/1000";
    case Mode::olivia32_1000:return "Olivia 32/1000";
    case Mode::contestia4_125:return "Contestia 125/4";
    case Mode::contestia8_250:return "Contestia 250/8";
    case Mode::contestia16_500:return "Contestia 500/16";
    case Mode::contestia32_1000:return "Contestia 1000/32";
    case Mode::contestia64_2000:return "Contestia 2000/64";
    case Mode::bpsk31:return "BPSK31";
    case Mode::qpsk31:return "QPSK31";
    case Mode::qpsk63:return "QPSK63";
    case Mode::qpsk125:return "QPSK125";
    case Mode::bpsk125:return "BPSK125";
    case Mode::bpsk63:return "BPSK63";
    case Mode::morse:return "Morse";
    case Mode::ft8:return "FT8";
    case Mode::ft4:return "FT4";
    }
    throw std::invalid_argument("Unknown Legacy modulation");
}
struct Transmitter::Impl {std::unique_ptr<detail::WaveTransmitter> wave;};
Transmitter::Transmitter(Config c,std::string text,TextCallback sent,std::span<const double> ft_tone_hz)
    :impl_(std::make_unique<Impl>()) {
    validate(c);
    validate_ft_tones(c,ft_tone_hz);
    if(text.empty()||text.size()>encoded_text_byte_limit)
        throw std::invalid_argument("Legacy codec text must contain 1 to 32772 bytes including session line breaks");
    // The supported wire alphabets are byte oriented. NUL is the idle symbol,
    // not printable text, and cannot be submitted as a hidden binary payload.
    if(text.find('\0')!=std::string::npos)throw std::invalid_argument("Legacy text cannot contain NUL");
    if(is_olivia(c.mode))for(unsigned char byte:text)
        if(byte<8||byte==127)throw std::invalid_argument("Olivia reserves ASCII 0..7 and 127 for idle/control signaling");
    impl_->wave=is_ft(c.mode)?detail::ftx_transmitter(c,std::move(text),std::move(sent),ft_tone_hz):
        c.mode==Mode::morse?detail::morse_transmitter(c,std::move(text),std::move(sent)):
        is_mfsk(c.mode)?detail::olivia_transmitter(c,std::move(text),std::move(sent)):
        detail::psk_transmitter(c,std::move(text),std::move(sent));
}
Transmitter::~Transmitter()=default;
std::size_t Transmitter::read(std::span<float> out) {return impl_->wave->read(out);}
struct Receiver::Impl {Config config;Acquisition acquisition;TextCallback text;std::unique_ptr<detail::WaveReceiver> wave;
    void reset() {
        wave=is_ft(config.mode)?detail::ftx_receiver(config,text):
             config.mode==Mode::morse?detail::morse_receiver(config,text):
             is_mfsk(config.mode)?detail::olivia_receiver(config,text,acquisition):detail::psk_receiver(config,text);}
};
Receiver::Receiver(Config c,TextCallback text,Acquisition acquisition):impl_(std::make_unique<Impl>()) {
    validate(c);impl_->config=c;impl_->acquisition=acquisition;impl_->text=std::move(text);impl_->reset();
}
Receiver::~Receiver()=default;
void Receiver::push(std::span<const float> samples){impl_->wave->push(samples);}
MorseObservation Receiver::morse_observation() const {return impl_->wave->morse_observation();}
void Receiver::reset(){impl_->reset();}
}
