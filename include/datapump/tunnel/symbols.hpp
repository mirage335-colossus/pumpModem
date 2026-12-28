#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <complex>
#include <span>
#include <vector>

namespace datapump::tunnel {

inline constexpr unsigned sample_rate=48000;
// Leave the regenerated FM carrier inside the USB passband for acquisition.
inline constexpr double ssb_carrier_hz=550;
constexpr bool sideband_reception(unsigned divider) {return divider>=5;}
inline constexpr unsigned native_baud=1200;
inline constexpr unsigned samples_per_bit=sample_rate/native_baud;
inline constexpr unsigned samples_per_character=8*samples_per_bit;
inline constexpr unsigned fixed_record_bytes=600;
// A page sweep always spans 160 bytes. At 50x the second sweep
// continues the codeword with a disjoint set of protected identities.
inline constexpr unsigned page_record_bytes=160;
inline constexpr unsigned page_coded_bytes=2*page_record_bytes;
constexpr unsigned identity_extent(unsigned divider,bool page) noexcept {
    return page?(divider==50?page_coded_bytes:page_record_bytes):fixed_record_bytes;
}
// Shortest prefix of the 100x page emission permutation. Its missing
// ordinals are ordinary erasures, with no in-band length or rate change.
inline constexpr unsigned minimum_slow_page_exchanges=60;
inline constexpr unsigned maximum_payload_bytes=256;
inline constexpr std::array<unsigned,8> rate_dividers{1,2,3,5,10,25,50,100};
inline constexpr unsigned sync_characters=16;
inline constexpr unsigned ordinal_characters=40;
constexpr unsigned identity_length(unsigned divider,bool page=false) {return divider==100?(page?52:80):(divider==1&&!page?8:ordinal_characters);}
// 100x reserves the spare information characters for acquisition.
constexpr unsigned sync_length(unsigned divider,bool page=false) {
    if(page&&divider==100)return 60;
    if(page&&divider==50)return 40;
    return divider==100?48:(divider==25||divider==50?24:(divider==1&&!page?8:sync_characters));
}
constexpr unsigned payload_header_characters(unsigned divider,bool page=false) {return sync_length(divider,page)+identity_length(divider,page);}
inline constexpr unsigned maximum_ordinal=599;

// Every information size and receive extent follows this locally selected
// divider. Received headers and frame lengths cannot change the geometry.
std::size_t stripe_bytes(unsigned divider,bool page=false);
constexpr bool coded_page(unsigned divider,bool page) {return page&&(divider==50||divider==100);}
std::size_t payload_bytes(unsigned divider,bool page=false);
std::size_t data_characters(unsigned divider,bool page=false);
unsigned data_repetitions(unsigned divider,bool page=false);
std::span<const std::uint8_t,2> binary_alphabet();
std::span<const std::uint8_t,32> payload_alphabet();
std::span<const std::uint8_t> payload_sync(unsigned divider=5,bool page=false);
std::array<std::uint8_t,identity_length(100)> ordinal_symbols(unsigned ordinal,unsigned record_slot=0,
                                                              unsigned page_divider=0);
std::vector<std::uint8_t> encode_payload(unsigned divider,unsigned ordinal,
                                       std::span<const std::uint8_t> data,unsigned record_slot=0,bool half_shift=false,bool page=false);

// Fixed Bell 202 byte templates for native payload reception and simulations.
// The state is the incoming NRZI line state. Each admissible character has
// even zero parity and returns the line to that same state after eight bits.
std::array<std::complex<float>,samples_per_character> character_baseband(std::uint8_t character,
                                                                       bool initial_mark=true);
std::array<float,samples_per_character> character_audio(std::uint8_t character,
                                                       bool initial_mark=true);
std::vector<float> synthesize_payload(std::span<const std::uint8_t> payload,
                                      bool initial_mark=true,float amplitude=.7f);

} // namespace datapump::tunnel
