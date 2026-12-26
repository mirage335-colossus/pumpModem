#pragma once

#include "datapump/crypto.hpp"
#include "datapump/tunnel/symbols.hpp"
#include "datapump/fast/amateur_key.hpp"
#include <array>
#include <cstdint>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::tunnel {

// Fixed inner transport. The first 64 bytes repeat a fresh random 16-byte
// initialization four times. Use the unique leading byte vote after erasures.
// It carries no user data, UTC, signatures or RS parity. The remaining 536
// bytes encrypt all inner fields, integrity and RS with the existing cascade.
// Ambiguous initialization votes fail closed, even within an RS error budget.
using Record=std::array<std::uint8_t,fixed_record_bytes>;
// Best possible erasure geometry needs one observed byte per initialization
// coordinate plus the systematic inner bytes. This is only an admission bound.
inline constexpr std::size_t record_parity_symbols=64;
inline constexpr std::size_t record_plain_bytes=sizeof(Record)-64-2*record_parity_symbols;
inline constexpr std::size_t minimum_record_observation_bytes=16+record_plain_bytes;
inline constexpr std::size_t max_message_bytes=65536;
inline constexpr std::size_t source_cell_bytes=record_plain_bytes-88-32;
inline constexpr std::size_t max_message_records=(max_message_bytes+200+source_cell_bytes-1)/source_cell_bytes;
// Compact single-record page: the same four-copy public nonce, a 56-byte
// authenticated plaintext and 20 GF(2^16) parity symbols (40 wire bytes).
inline constexpr std::size_t page_source_bytes=16;
inline constexpr std::size_t page_parity_symbols=20;
inline constexpr std::size_t page_minimum_observation_bytes=72;
static_assert(page_record_bytes==64+(8+page_source_bytes+32)+2*page_parity_symbols);
static_assert(page_minimum_observation_bytes==16+(8+page_source_bytes+32));
// Fast 1x file profile trades burst repair for useful native throughput.
inline constexpr std::size_t fast_record_parity_symbols=16;
inline constexpr std::size_t fast_source_cell_bytes=384;
static_assert(fast_source_cell_bytes==record_plain_bytes-88-32+
    2*(record_parity_symbols-fast_record_parity_symbols));
inline constexpr std::size_t source_cell_size(unsigned divider) noexcept {
    return divider==1?fast_source_cell_bytes:source_cell_bytes;
}
inline constexpr std::size_t parity_symbols(unsigned divider) noexcept {
    return divider==1?fast_record_parity_symbols:record_parity_symbols;
}
inline constexpr std::string_view authentication_scheme="SQIsign-I--v3.0_2026";

struct Keys {
    Crypto encryption=Crypto::amateur();
    std::optional<fast::AmateurKey> signing;
};
// Existing Fast confidential keyring, private signing bundle or public .pub.
// A name selects a group inside a keyring, or its first group when empty.
struct KeyChoice {std::string name;Keys keys;};
std::vector<KeyChoice> load_groups(const std::filesystem::path&,
    const std::optional<std::filesystem::path>& pad={});
Keys load_keys(const std::filesystem::path&,std::string_view name={},
    const std::optional<std::filesystem::path>& pad={});
KeyfileGenerationResult create_keys(const std::filesystem::path&,
    const std::vector<std::string>& names,const std::optional<std::filesystem::path>& pad={},
    const KeyfileGenerationOptions& generation={});
struct Message {
    Bytes bytes;
    bool file=false,authenticated=false;
    std::int64_t utc=0;
    // No symmetric credential, channel title or coding check grants this.
    bool save_allowed() const noexcept {return authenticated;}
};

bool valid_channel(std::string_view) noexcept;
std::string suggest_channel();
// Local source only. An unsigned source stays unauthenticated on reception.
// The timestamp is encrypted content and never addresses a keystream.
std::vector<Record> seal_message(const Keys&,std::string_view channel,
    std::span<const std::uint8_t> source,bool file,std::int64_t utc,unsigned divider=5);

// A compact unsigned single-record page. The fixed 600-byte return type keeps
// the radio/stream interface uniform; bytes after page_record_bytes are zero.
Record seal_page(const Keys&,std::string_view channel,std::span<const std::uint8_t> source,
    std::int64_t utc);
std::optional<Message> open_page(const Keys&,std::string_view channel,const Record&,
    std::span<const std::size_t> erased_byte_offsets={});

// Takes fixed inner ciphertext records, never a packet or packet header.
// Four fixed assembly slots bound memory before any received fields are read.
class Assembler final {
public:
    Assembler(Keys,std::string channel,unsigned divider=5);
    ~Assembler();
    Assembler(Assembler&&) noexcept;
    Assembler& operator=(Assembler&&) noexcept;
    Assembler(const Assembler&)=delete;
    Assembler& operator=(const Assembler&)=delete;
    // Erasures are byte positions in Record, supplied by the local demodulator.
    // Invalid input, wrong channels and corruption return no message.
    std::optional<Message> push(const Record&,
        std::span<const std::size_t> erased_byte_offsets={});
    std::optional<Message> push_page(const Record&,std::span<const std::size_t> erased_byte_offsets={});
    void reset();
    // Pending source cells only. Delivery or reset clears their storage.
    std::size_t blocks_received() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::tunnel
