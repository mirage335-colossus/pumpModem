#include "datapump/legacy/modem.hpp"

#include <stdexcept>

namespace datapump::legacy {
namespace detail {
std::uint64_t morse_samples(Config,std::string_view);
std::uint64_t olivia_samples(Config,std::string_view);
std::uint64_t ftx_samples(Config,std::string_view);
}

std::uint64_t transmit_samples(Config config,std::string_view text) {
    // The caller supplies the exact session-framed text, including any
    // leading and trailing line breaks or signed attachment.
    validate(config);
    if(text.empty()||text.size()>encoded_text_byte_limit)
        throw std::invalid_argument("Legacy codec text must contain 1 to 32772 bytes including session line breaks");
    if(text.find('\0')!=std::string_view::npos)
        throw std::invalid_argument("Legacy text cannot contain NUL");
    if(is_ft(config.mode))return detail::ftx_samples(config,text);
    if(config.mode==Mode::morse)return detail::morse_samples(config,text);
    if(is_mfsk(config.mode))return detail::olivia_samples(config,text);
    if(is_psk(config.mode))return detail::psk_samples(config,text);
    throw std::invalid_argument("Unknown Legacy modulation");
}
}
