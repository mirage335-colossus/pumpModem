#pragma once

#include "datapump/crypto.hpp"
#include "datapump/fast/amateur_key.hpp"
#include <array>
#include <cstdint>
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
using Record=std::array<std::uint8_t,600>;
// Best possible erasure geometry needs one observed byte per initialization
// coordinate plus the systematic inner bytes. This is only an admission bound.
inline constexpr std::size_t record_parity_symbols=64;
inline constexpr std::size_t record_plain_bytes=sizeof(Record)-64-2*record_parity_symbols;
inline constexpr std::size_t minimum_record_observation_bytes=16+record_plain_bytes;
inline constexpr std::size_t max_message_bytes=65536;
inline constexpr std::size_t source_cell_bytes=record_plain_bytes-88-32;
inline constexpr std::size_t max_message_records=(max_message_bytes+200+source_cell_bytes-1)/source_cell_bytes;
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
    std::span<const std::uint8_t> source,bool file,std::int64_t utc);

// Takes fixed inner ciphertext records, never a packet or packet header.
// Four fixed assembly slots bound memory before any received fields are read.
class Assembler final {
public:
    Assembler(Keys,std::string channel);
    ~Assembler();
    Assembler(Assembler&&) noexcept;
    Assembler& operator=(Assembler&&) noexcept;
    Assembler(const Assembler&)=delete;
    Assembler& operator=(const Assembler&)=delete;
    // Erasures are byte positions in Record, supplied by the local demodulator.
    // Invalid input, wrong channels and corruption return no message.
    std::optional<Message> push(const Record&,
        std::span<const std::size_t> erased_byte_offsets={});
    void reset();
    // Pending source cells only. Delivery or reset clears their storage.
    std::size_t blocks_received() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::tunnel
